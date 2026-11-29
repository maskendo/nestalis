#include "nestalis/Placement.hpp"

#include "clipper2/clipper.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

using namespace Clipper2Lib;

namespace nestalis
{

namespace
{
   /// One connected region: positive outer ring + negative holes.
   struct Region {
      Path64 outer;
      Paths64 holes;
   };

   Path64 ringToPath (const Ring &r)
   {
      Path64 p;
      p.reserve (r.size ());
      for (const auto &pt : r) {
         p.emplace_back (pt.x, pt.y);
      }
      if (p.size () > 1 && p.front () == p.back ()) {
         p.pop_back ();
      }
      return p;
   }

   /// Polygons -> oriented solid paths (positive outers, negative holes).
   Paths64 solidPaths (const std::vector<Polygon> &polys)
   {
      Paths64 out;
      for (const auto &poly : polys) {
         Path64 o = ringToPath (poly.outer);
         if (o.size () < 3 || Area (o) == 0.0) {
            continue;
         }
         if (Area (o) < 0.0) {
            std::reverse (o.begin (), o.end ());
         }
         out.push_back (std::move (o));
         for (const auto &h : poly.holes) {
            Path64 hp = ringToPath (h);
            if (hp.size () < 3 || Area (hp) == 0.0) {
               continue;
            }
            if (Area (hp) > 0.0) {
               std::reverse (hp.begin (), hp.end ());
            }
            out.push_back (std::move (hp));
         }
      }
      return out;
   }

   void collectRegions (const PolyPath64 &node, std::vector<Region> &out)
   {
      for (size_t i = 0; i < node.Count (); ++i) {
         const PolyPath64 *child = node.Child (i);
         if (!child->IsHole ()) {
            Region r;
            r.outer = child->Polygon ();
            for (size_t j = 0; j < child->Count (); ++j) {
               r.holes.push_back (child->Child (j)->Polygon ());
            }
            out.push_back (std::move (r));
         }
         collectRegions (*child, out);
      }
   }

   /// The output of Placement::unite() as regions again (it already is a union: no need to merge).
   std::vector<Region> asRegions (const std::vector<Polygon> &united)
   {
      std::vector<Region> out;
      out.reserve (united.size ());
      for (const auto &poly : united) {
         Region r;
         r.outer = ringToPath (poly.outer);
         for (const auto &h : poly.holes) {
            r.holes.push_back (ringToPath (h));
         }
         out.push_back (std::move (r));
      }
      return out;
   }

   /// Union of solid paths, as disjoint regions.
   std::vector<Region> unionRegions (const Paths64 &paths)
   {
      std::vector<Region> out;
      if (paths.empty ()) {
         return out;
      }
      Clipper64 c;
      c.AddSubject (paths);
      PolyTree64 tree;
      Paths64 open;
      c.Execute (ClipType::Union, FillRule::NonZero, tree, open);
      collectRegions (tree, out);
      return out;
   }

   Paths64 flatten (const std::vector<Region> &regions)
   {
      Paths64 out;
      for (const auto &r : regions) {
         out.push_back (r.outer);
         out.insert (out.end (), r.holes.begin (), r.holes.end ());
      }
      return out;
   }

   /// Strictly inside the union (boundary points are NOT inside: touching is allowed).
   bool strictlyInside (const std::vector<Region> &regions, const Point64 &p)
   {
      for (const auto &r : regions) {
         if (PointInPolygon (p, r.outer) != PointInPolygonResult::IsInside) {
            continue;
         }
         bool inHoleOrOnIt = false;
         for (const auto &h : r.holes) {
            if (PointInPolygon (p, h) != PointInPolygonResult::IsOutside) {
               inHoleOrOnIt = true;
               break;
            }
         }
         if (!inHoleOrOnIt) {
            return true;
         }
      }
      return false;
   }

   /// Inside or on the boundary of the union.
   bool insideOrOn (const std::vector<Region> &regions, const Point64 &p)
   {
      for (const auto &r : regions) {
         if (PointInPolygon (p, r.outer) == PointInPolygonResult::IsOutside) {
            continue;
         }
         bool strictlyInHole = false;
         for (const auto &h : r.holes) {
            if (PointInPolygon (p, h) == PointInPolygonResult::IsInside) {
               strictlyInHole = true;
               break;
            }
         }
         if (!strictlyInHole) {
            return true;
         }
      }
      return false;
   }

   std::vector<Point> finish (std::vector<Point> &pts)
   {
      std::sort (pts.begin (), pts.end (), [] (const Point &a, const Point &b) {
         return a.x != b.x ? a.x < b.x : a.y < b.y;
      });
      pts.erase (std::unique (pts.begin (), pts.end ()), pts.end ());
      return std::move (pts);
   }

   void addVertices (const Paths64 &paths, std::vector<Point> &out)
   {
      for (const auto &p : paths) {
         for (const auto &v : p) {
            out.push_back (Point {v.x, v.y});
         }
      }
   }

   /// Candidates on a degenerate inner-fit region: the segment a-b (a == b for a single point).
   std::vector<Point> candidatesOnSegment (const Point64 &a, const Point64 &b, const std::vector<Region> &forb)
   {
      std::vector<Point> out;
      if (a == b) {
         if (!strictlyInside (forb, a)) {
            out.push_back (Point {a.x, a.y});
         }
         return out;
      }

      // Pieces of the segment that are not covered by the forbidden union.
      Clipper64 c;
      c.AddOpenSubject (Paths64 {Path64 {a, b}});
      c.AddClip (flatten (forb));
      Paths64 closed, open;
      c.Execute (ClipType::Difference, FillRule::NonZero, closed, open);
      addVertices (open, out);

      // Vertices of the forbidden boundary lying on the segment are touching positions too.
      const i64 minx = std::min (a.x, b.x), maxx = std::max (a.x, b.x);
      const i64 miny = std::min (a.y, b.y), maxy = std::max (a.y, b.y);
      for (const auto &path : flatten (forb)) {
         for (const auto &v : path) {
            if (v.x >= minx && v.x <= maxx && v.y >= miny && v.y <= maxy) {
               out.push_back (Point {v.x, v.y});
            }
         }
      }
      // Segment ends, when free.
      for (const Point64 &e : {a, b}) {
         if (!strictlyInside (forb, e)) {
            out.push_back (Point {e.x, e.y});
         }
      }
      return finish (out);
   }

   std::vector<Point> candidatesInRegions (const std::vector<Region> &fit, const std::vector<Region> &forb)
   {
      std::vector<Point> out;
      const Paths64 fitPaths = flatten (fit);

      if (forb.empty ()) {
         addVertices (fitPaths, out);
         return finish (out);
      }

      const Paths64 forbPaths = flatten (forb);

      // 1) Corners of the free region (inner-fit minus forbidden).
      addVertices (Difference (fitPaths, forbPaths, FillRule::NonZero), out);

      // 2) Boundary vertices of the forbidden union inside the inner-fit region: touching
      //    positions, including exact-fit slots that have no area of their own.
      for (const auto &path : forbPaths) {
         for (const auto &v : path) {
            if (insideOrOn (fit, v)) {
               out.push_back (Point {v.x, v.y});
            }
         }
      }

      // 3) Inner-fit corners that are still free.
      for (const auto &path : fitPaths) {
         for (const auto &v : path) {
            if (!strictlyInside (forb, v)) {
               out.push_back (Point {v.x, v.y});
            }
         }
      }
      return finish (out);
   }
} // anonymous namespace

std::optional<PlacementResult> Placement::placeOnNfp (const std::vector<Polygon> &nfp)
{
   if (nfp.empty ()) {
      return std::nullopt;
   }
   const auto &poly = nfp.front ().outer;
   if (poly.empty ()) {
      return std::nullopt;
   }

   auto best = poly.front ();
   for (const auto &p : poly) {
      if (p.y < best.y || (p.y == best.y && p.x < best.x)) {
         best = p;
      }
   }
   PlacementResult r;
   r.placed = true;
   r.tx = best.x;
   r.ty = best.y;
   r.rotationIndex = 0;
   return r;
}

std::optional<Box> Placement::innerFitBox (const Box &partBounds, const Box &sheet)
{
   Box fit;
   fit.min_x = sheet.min_x - partBounds.min_x;
   fit.max_x = sheet.max_x - partBounds.max_x;
   fit.min_y = sheet.min_y - partBounds.min_y;
   fit.max_y = sheet.max_y - partBounds.max_y;
   if (fit.min_x > fit.max_x || fit.min_y > fit.max_y) {
      return std::nullopt;
   }
   return fit;
}

std::vector<Point> Placement::candidatePositions (const Box &innerFit, const std::vector<Polygon> &forbidden, bool united)
{
   if (innerFit.min_x > innerFit.max_x || innerFit.min_y > innerFit.max_y) {
      return {};
   }
   const std::vector<Region> forb = united ? asRegions (forbidden) : unionRegions (solidPaths (forbidden));

   const bool flatX = innerFit.min_x == innerFit.max_x;
   const bool flatY = innerFit.min_y == innerFit.max_y;
   if (flatX || flatY) {
      return candidatesOnSegment (Point64 (innerFit.min_x, innerFit.min_y), Point64 (innerFit.max_x, innerFit.max_y),
                                  forb);
   }

   Region box;
   box.outer = Path64 {Point64 (innerFit.min_x, innerFit.min_y), Point64 (innerFit.max_x, innerFit.min_y),
                       Point64 (innerFit.max_x, innerFit.max_y), Point64 (innerFit.min_x, innerFit.max_y)};
   return candidatesInRegions (std::vector<Region> {box}, forb);
}

std::vector<Polygon> Placement::unite (const std::vector<Polygon> &regions)
{
   auto toRing = [] (const Path64 &path) {
      Ring r;
      r.reserve (path.size () + 1);
      for (const auto &v : path) {
         r.push_back (Point {v.x, v.y});
      }
      if (!r.empty ()) {
         r.push_back (r.front ());
      }
      return r;
   };
   std::vector<Polygon> out;
   for (const Region &region : unionRegions (solidPaths (regions))) {
      Polygon poly;
      poly.outer = toRing (region.outer);
      for (const auto &hole : region.holes) {
         poly.holes.push_back (toRing (hole));
      }
      out.push_back (std::move (poly));
   }
   return out;
}

namespace
{
   bool inBox (const Box &b, const Point64 &p)
   {
      return p.x >= b.min_x && p.x <= b.max_x && p.y >= b.min_y && p.y <= b.max_y;
   }

   /// Closest point to `p` on segment a-b, in floating point.
   void closestOnSegment (const Point64 &a, const Point64 &b, const Point64 &p, double &qx, double &qy)
   {
      const double ax = static_cast<double> (a.x), ay = static_cast<double> (a.y);
      const double dx = static_cast<double> (b.x) - ax, dy = static_cast<double> (b.y) - ay;
      const double len2 = dx * dx + dy * dy;
      double t = len2 > 0.0 ? ((static_cast<double> (p.x) - ax) * dx + (static_cast<double> (p.y) - ay) * dy) / len2 : 0.0;
      t = std::clamp (t, 0.0, 1.0);
      qx = ax + t * dx;
      qy = ay + t * dy;
   }
} // anonymous namespace

bool Placement::isFree (const Box &innerFit, const std::vector<Polygon> &forbidden, const Point &pos)
{
   const Point64 p (pos.x, pos.y);
   if (!inBox (innerFit, p)) {
      return false;
   }
   // Each region on its own (see nearestFreePosition): a seam between two regions is free.
   for (const Polygon &f : forbidden) {
      if (strictlyInside (unionRegions (solidPaths ({f})), p)) {
         return false;
      }
   }
   return true;
}

std::optional<Point> Placement::nearestFreePosition (const Box &innerFit, const std::vector<Polygon> &forbidden,
                                                     const Point &desired)
{
   if (innerFit.min_x > innerFit.max_x || innerFit.min_y > innerFit.max_y) {
      return std::nullopt;
   }
   const std::vector<Region> forb = unionRegions (solidPaths (forbidden));

   // Validity is tested against every forbidden region on its own, not against their union:
   // two regions that only touch merge in the union, and the zero-width slot between them
   // (a part that fits exactly) would be lost.
   struct Single {
      Rect64 bounds;
      std::vector<Region> region;
   };
   std::vector<Single> singles;
   singles.reserve (forbidden.size ());
   for (const Polygon &p : forbidden) {
      Single s;
      s.region = unionRegions (solidPaths ({p}));
      if (s.region.empty ()) {
         continue;
      }
      s.bounds = GetBounds (flatten (s.region));
      singles.push_back (std::move (s));
   }
   const auto valid = [&] (const Point64 &p) {
      if (!inBox (innerFit, p)) {
         return false;
      }
      for (const Single &s : singles) {
         if (p.x > s.bounds.left && p.x < s.bounds.right && p.y > s.bounds.top && p.y < s.bounds.bottom
             && strictlyInside (s.region, p)) {
            return false;
         }
      }
      return true;
   };

   // The point of the inner-fit box closest to the target: if it is free, nothing is closer.
   const Point64 target (desired.x, desired.y);
   const Point64 clamped (std::clamp (desired.x, innerFit.min_x, innerFit.max_x),
                          std::clamp (desired.y, innerFit.min_y, innerFit.max_y));
   if (valid (clamped)) {
      return Point {clamped.x, clamped.y};
   }

   // Otherwise the answer lies on the boundary of the free region (inner-fit minus forbidden).
   // Candidates: the closest point of every boundary edge, plus every vertex that is a valid
   // position on its own (exact-fit slots have no area, so they have no edges either).
   struct Candidate {
      double d2;
      double x, y;
   };
   std::vector<Candidate> cands;
   const auto add = [&] (double x, double y) {
      const double dx = x - static_cast<double> (target.x), dy = y - static_cast<double> (target.y);
      cands.push_back (Candidate {dx * dx + dy * dy, x, y});
   };
   const auto addEdges = [&] (const Paths64 &paths, bool closed) {
      for (const auto &path : paths) {
         const size_t n = path.size ();
         for (size_t i = 0; i + (closed ? 0 : 1) < n; ++i) {
            double qx = 0, qy = 0;
            closestOnSegment (path[i], path[(i + 1) % n], target, qx, qy);
            add (qx, qy);
            add (static_cast<double> (path[i].x), static_cast<double> (path[i].y));
         }
         if (!closed && n > 0) {
            add (static_cast<double> (path.back ().x), static_cast<double> (path.back ().y));
         }
      }
   };

   const Point64 a (innerFit.min_x, innerFit.min_y), b (innerFit.max_x, innerFit.max_y);
   const Paths64 forbPaths = flatten (forb);
   if (innerFit.min_x == innerFit.max_x || innerFit.min_y == innerFit.max_y) {
      // Degenerate inner-fit (the part fits exactly in one direction): a segment or a point.
      Clipper64 c;
      c.AddOpenSubject (Paths64 {Path64 {a, b}});
      c.AddClip (forbPaths);
      Paths64 closedOut, openOut;
      c.Execute (ClipType::Difference, FillRule::NonZero, closedOut, openOut);
      addEdges (openOut, false);
      add (static_cast<double> (a.x), static_cast<double> (a.y));
      add (static_cast<double> (b.x), static_cast<double> (b.y));
   } else {
      const Path64 box {a, Point64 (b.x, a.y), b, Point64 (a.x, b.y)};
      addEdges (Difference (Paths64 {box}, forbPaths, FillRule::NonZero), true);
   }
   // Boundaries of each forbidden region (not of their union): where two regions touch, their
   // shared edge is a zero-width corridor of exact-fit positions with no free area around it.
   for (const Single &s : singles) {
      for (const auto &path : flatten (s.region)) {
         const size_t n = path.size ();
         for (size_t i = 0; i < n; ++i) {
            if (inBox (innerFit, path[i])) {
               add (static_cast<double> (path[i].x), static_cast<double> (path[i].y));
            }
            double qx = 0, qy = 0;
            closestOnSegment (path[i], path[(i + 1) % n], target, qx, qy);
            if (qx >= static_cast<double> (innerFit.min_x) && qx <= static_cast<double> (innerFit.max_x)
                && qy >= static_cast<double> (innerFit.min_y) && qy <= static_cast<double> (innerFit.max_y)) {
               add (qx, qy);
            }
         }
      }
   }

   std::sort (cands.begin (), cands.end (), [] (const Candidate &l, const Candidate &r) { return l.d2 < r.d2; });
   for (const Candidate &c : cands) {
      // A point on an edge is rounded to the integer grid and may end up a hair inside a
      // forbidden region: try it and its immediate neighbours.
      const i64 rx = static_cast<i64> (std::llround (c.x)), ry = static_cast<i64> (std::llround (c.y));
      for (int r = 0; r <= 2; ++r) {
         for (i64 dy = -r; dy <= r; ++dy) {
            for (i64 dx = -r; dx <= r; ++dx) {
               if (std::max (std::abs (dx), std::abs (dy)) != r) {
                  continue; // only the ring at distance r
               }
               const Point64 p (rx + dx, ry + dy);
               if (valid (p)) {
                  return Point {p.x, p.y};
               }
            }
         }
      }
   }
   return std::nullopt;
}

std::vector<Point> Placement::candidatePositions (const std::vector<Polygon> &innerFit,
                                                  const std::vector<Polygon> &forbidden, bool united)
{
   const std::vector<Region> fit = unionRegions (solidPaths (innerFit));
   if (fit.empty ()) {
      return {};
   }
   return candidatesInRegions (fit, united ? asRegions (forbidden) : unionRegions (solidPaths (forbidden)));
}

} // namespace nestalis
