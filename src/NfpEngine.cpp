// NfpEngine.cpp
//
// Convention (the standard one in the literature, the same SVGnest relies on):
//
//   outerNfp(A, B)  =  B (+) (-A)  =  { t : A + t overlaps B }
//   innerNfp(A, C)  =  { t : A + t is contained in C }
//
// t is the translation applied to A *as given* (its coordinate origin is its
// reference point). A position is valid when it is NOT in the interior of the
// outer NFP (touching the boundary is allowed) and it IS inside the inner NFP.
//
// Method. Clipper2::Minkowski* on closed contours returns the BAND swept by the
// boundary, not the filled region. The boundary of the true NFP always lies
// inside that band, and the complement of the band splits into cells that are
// either entirely "collision" or entirely "free". Each bounded cell is
// classified with one interior sample point and an exact boolean test
// (Intersect / Difference). This removes the phantom holes while keeping the
// legitimate ones (pockets where the part really fits).
//
// Convex pairs take a fast, exact path (edge-merge Minkowski sum).

#include "nestalis/NfpEngine.hpp"

#include "clipper2/clipper.h"
#include "nestalis/Geometry.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>

using namespace Clipper2Lib;

namespace nestalis
{

namespace
{
   // ----------------------------------------------------------------- helpers

   /// Ring (closed or open) -> open Path64 without duplicate points.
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
      StripDuplicates (p, true);
      return p;
   }

   /// Polygon -> oriented solid region: positive outer ring, negative holes.
   Paths64 solidOf (const Polygon &poly)
   {
      Paths64 solid;
      Path64 outer = ringToPath (poly.outer);
      if (outer.size () < 3 || Area (outer) == 0.0) {
         return solid;
      }
      if (Area (outer) < 0.0) {
         std::reverse (outer.begin (), outer.end ());
      }
      solid.push_back (std::move (outer));

      for (const auto &h : poly.holes) {
         Path64 hp = ringToPath (h);
         if (hp.size () < 3 || Area (hp) == 0.0) {
            continue;
         }
         if (Area (hp) > 0.0) {
            std::reverse (hp.begin (), hp.end ());
         }
         solid.push_back (std::move (hp));
      }
      return solid;
   }

   /// Grows a solid region (holes shrink automatically thanks to their orientation).
   Paths64 inflate (const Paths64 &solid, i64 delta)
   {
      if (delta <= 0) {
         return solid;
      }
      ClipperOffset off;
      off.AddPaths (solid, JoinType::Miter, EndType::Polygon);
      Paths64 out;
      off.Execute (static_cast<double> (delta), out);
      return out;
   }

   /// Reflection through the origin: (x, y) -> (-x, -y). Orientation is preserved.
   Paths64 reflect (const Paths64 &paths)
   {
      Paths64 out;
      out.reserve (paths.size ());
      for (const auto &p : paths) {
         Path64 r;
         r.reserve (p.size ());
         for (const auto &v : p) {
            r.emplace_back (-v.x, -v.y);
         }
         out.push_back (std::move (r));
      }
      return out;
   }

   Ring closeRing (const Path64 &p)
   {
      Ring r;
      r.reserve (p.size () + 1);
      for (const auto &v : p) {
         r.push_back (Point {v.x, v.y});
      }
      if (!r.empty () && r.front () != r.back ()) {
         r.push_back (r.front ());
      }
      return r;
   }

   /// Could a region with bounding box `inner` be placed inside one with bounding box `outer`?
   bool boxFitsIn (const Rect64 &inner, const Rect64 &outer)
   {
      return inner.Width () <= outer.Width () && inner.Height () <= outer.Height ();
   }

   /**
    * Drops the holes of `solid` (negative rings) that are too small to contain `other`.
    *
    * This is exact, not an approximation: a hole only matters when the other (connected) region
    * can lie entirely inside it; otherwise filling the hole changes no overlap test.
    * `solid[0]` must be the outer ring.
    */
   Paths64 dropUselessHoles (const Paths64 &solid, const Rect64 &other)
   {
      Paths64 out;
      out.reserve (solid.size ());
      for (const auto &ring : solid) {
         if (Area (ring) > 0.0 || boxFitsIn (other, GetBounds (ring))) {
            out.push_back (ring);
         }
      }
      return out;
   }

   /// Bounding box of the positive (outer) rings of a solid.
   Rect64 outerBounds (const Paths64 &solid)
   {
      Paths64 outers;
      for (const auto &ring : solid) {
         if (Area (ring) > 0.0) {
            outers.push_back (ring);
         }
      }
      return GetBounds (outers);
   }

   /// Number of positive (outer) rings: 1 means a single connected region.
   size_t outerCount (const Paths64 &solid)
   {
      return static_cast<size_t> (std::count_if (solid.begin (), solid.end (), [] (const Path64 &r) { return Area (r) > 0.0; }));
   }

   // ------------------------------------------------------- convex fast path

   inline i64 cross (i64 ax, i64 ay, i64 bx, i64 by)
   {
      return ax * by - ay * bx;
   }

   /// Upper half-plane index of a direction: 0 for angle in [0, pi), 1 for [pi, 2pi).
   inline int halfPlane (i64 dx, i64 dy)
   {
      return (dy > 0 || (dy == 0 && dx > 0)) ? 0 : 1;
   }

   /// True for a strictly simple convex polygon given as a positive (CCW) path.
   /// Collinear vertices are tolerated; polygons that wind more than once are rejected.
   bool isConvexPositive (const Path64 &p)
   {
      const size_t n = p.size ();
      if (n < 3) {
         return false;
      }
      int wraps = 0;
      int prevHalf = -1;
      int firstHalf = -1;
      for (size_t i = 0; i < n; ++i) {
         const Point64 &a = p[i];
         const Point64 &b = p[(i + 1) % n];
         const Point64 &c = p[(i + 2) % n];
         const i64 dx1 = b.x - a.x, dy1 = b.y - a.y;
         const i64 dx2 = c.x - b.x, dy2 = c.y - b.y;
         const i64 turn = cross (dx1, dy1, dx2, dy2);
         if (turn < 0 || (turn == 0 && dx1 * dx2 + dy1 * dy2 < 0)) {
            return false; // reflex vertex, or a spike that folds back on itself
         }
         const int h = halfPlane (dx1, dy1);
         if (prevHalf == -1) {
            firstHalf = h;
         } else if (h != prevHalf) {
            ++wraps;
         }
         prevHalf = h;
      }
      if (prevHalf != firstHalf) {
         ++wraps;
      }
      return wraps == 2; // exactly one full turn: one switch 0->1 and one 1->0
   }

   /// Rotates a convex CCW path so that it starts at its lowest (then leftmost) vertex.
   Path64 startAtLowest (const Path64 &p)
   {
      size_t best = 0;
      for (size_t i = 1; i < p.size (); ++i) {
         if (p[i].y < p[best].y || (p[i].y == p[best].y && p[i].x < p[best].x)) {
            best = i;
         }
      }
      Path64 out;
      out.reserve (p.size ());
      for (size_t i = 0; i < p.size (); ++i) {
         out.push_back (p[(best + i) % p.size ()]);
      }
      return out;
   }

   /// Minkowski sum of two convex CCW polygons (classic edge merge, exact in integers).
   Path64 convexMinkowskiSum (const Path64 &pIn, const Path64 &qIn)
   {
      const Path64 p = startAtLowest (pIn);
      const Path64 q = startAtLowest (qIn);
      const size_t n = p.size (), m = q.size ();
      if (n == 0 || m == 0) {
         return {}; // nothing to add up (never happens with real parts)
      }

      Path64 out;
      out.reserve (n + m);
      size_t i = 0, j = 0;
      while (i < n || j < m) {
         out.emplace_back (p[i % n].x + q[j % m].x, p[i % n].y + q[j % m].y);
         if (i >= n) {
            ++j;
            continue;
         }
         if (j >= m) {
            ++i;
            continue;
         }
         const i64 ex = p[(i + 1) % n].x - p[i % n].x, ey = p[(i + 1) % n].y - p[i % n].y;
         const i64 fx = q[(j + 1) % m].x - q[j % m].x, fy = q[(j + 1) % m].y - q[j % m].y;
         const i64 c = cross (ex, ey, fx, fy);
         if (c > 0) {
            ++i;
         } else if (c < 0) {
            ++j;
         } else {
            ++i;
            ++j;
         }
      }
      return out;
   }

   // ------------------------------------------------------- general (band) path

   /// Union of the bands (ring of A) (+) (ring of B) for every pair of rings.
   Paths64 boundaryBand (const Paths64 &patternRings, const Paths64 &pathRings)
   {
      Paths64 acc;
      for (const auto &pa : patternRings) {
         for (const auto &pb : pathRings) {
            Paths64 s = MinkowskiSum (pa, pb, /*isClosed=*/true);
            acc.insert (acc.end (), s.begin (), s.end ());
         }
      }
      return Union (acc, FillRule::NonZero);
   }

   void collectCells (const PolyPath64 &node, std::vector<Paths64> &out)
   {
      for (size_t i = 0; i < node.Count (); ++i) {
         const PolyPath64 *child = node.Child (i);
         // level 1 = enclosing box (the unbounded cell, always free) -> skipped
         if (!child->IsHole () && child->Level () > 1) {
            Paths64 cell;
            Path64 outer = child->Polygon ();
            if (Area (outer) < 0.0) {
               std::reverse (outer.begin (), outer.end ());
            }
            cell.push_back (std::move (outer));
            for (size_t j = 0; j < child->Count (); ++j) {
               Path64 hole = child->Child (j)->Polygon ();
               if (Area (hole) > 0.0) {
                  std::reverse (hole.begin (), hole.end ());
               }
               cell.push_back (std::move (hole));
            }
            out.push_back (std::move (cell));
         }
         collectCells (*child, out);
      }
   }

   /// Bounded cells of the complement of the band (each: outer ring + its holes).
   std::vector<Paths64> boundedCells (const Paths64 &band)
   {
      std::vector<Paths64> cells;
      if (band.empty ()) {
         return cells;
      }
      Rect64 b = GetBounds (band);
      const i64 m = std::max<i64> (b.Width (), b.Height ()) / 4 + 1000;
      Path64 box {Point64 (b.left - m, b.top - m), Point64 (b.right + m, b.top - m), Point64 (b.right + m, b.bottom + m),
                  Point64 (b.left - m, b.bottom + m)};
      if (Area (box) < 0.0) {
         std::reverse (box.begin (), box.end ());
      }

      Clipper64 c;
      c.AddSubject (Paths64 {box});
      c.AddClip (band);
      PolyTree64 tree;
      Paths64 open;
      c.Execute (ClipType::Difference, FillRule::NonZero, tree, open);
      collectCells (tree, cells);
      return cells;
   }

   /// A point strictly inside a cell (outer minus holes), found by horizontal scanlines.
   std::optional<Point64> interiorPoint (const Paths64 &rings)
   {
      std::vector<i64> ys;
      for (const auto &r : rings) {
         for (const auto &p : r) {
            ys.push_back (p.y);
         }
      }
      std::sort (ys.begin (), ys.end ());
      ys.erase (std::unique (ys.begin (), ys.end ()), ys.end ());
      if (ys.size () < 2) {
         return std::nullopt;
      }

      std::vector<std::pair<i64, size_t>> gaps;
      for (size_t i = 0; i + 1 < ys.size (); ++i) {
         gaps.emplace_back (ys[i + 1] - ys[i], i);
      }
      std::sort (gaps.begin (), gaps.end (), [] (const auto &a, const auto &b) { return a.first > b.first; });

      int tries = 0;
      for (const auto &g : gaps) {
         if (g.first < 2 || ++tries > 8) {
            break;
         }
         const i64 y = ys[g.second] + g.first / 2;

         std::vector<long double> xs;
         for (const auto &r : rings) {
            const size_t n = r.size ();
            for (size_t i = 0; i < n; ++i) {
               const Point64 &a = r[i];
               const Point64 &b = r[(i + 1) % n];
               if ((a.y <= y && b.y > y) || (b.y <= y && a.y > y)) {
                  const long double t = static_cast<long double> (y - a.y) / static_cast<long double> (b.y - a.y);
                  xs.push_back (static_cast<long double> (a.x) + t * static_cast<long double> (b.x - a.x));
               }
            }
         }
         std::sort (xs.begin (), xs.end ());

         long double bestW = 0, xl = 0, xr = 0;
         for (size_t k = 0; k + 1 < xs.size (); k += 2) {
            if (xs[k + 1] - xs[k] > bestW) {
               bestW = xs[k + 1] - xs[k];
               xl = xs[k];
               xr = xs[k + 1];
            }
         }
         if (bestW < 2) {
            continue;
         }

         const Point64 p (static_cast<i64> (std::llround ((xl + xr) / 2)), y);
         if (PointInPolygon (p, rings[0]) != PointInPolygonResult::IsInside) {
            continue;
         }
         bool ok = true;
         for (size_t k = 1; k < rings.size (); ++k) {
            if (PointInPolygon (p, rings[k]) != PointInPolygonResult::IsOutside) {
               ok = false;
               break;
            }
         }
         if (ok) {
            return p;
         }
      }
      return std::nullopt;
   }

   /// Does A + t overlap B (interiors)?
   bool collides (const Paths64 &A, const Paths64 &B, const Point64 &t)
   {
      const Paths64 At = TranslatePaths (A, t.x, t.y);
      return Area (Intersect (At, B, FillRule::NonZero)) > 0.0;
   }

   /// Is A + t contained in C?
   bool contained (const Paths64 &A, const Paths64 &C, const Point64 &t)
   {
      const Paths64 At = TranslatePaths (A, t.x, t.y);
      const Paths64 d = Difference (At, C, FillRule::NonZero);
      return d.empty () || std::abs (Area (d)) < 0.5;
   }

   void treeToPolygons (const PolyPath64 &node, std::vector<Polygon> &out)
   {
      for (size_t i = 0; i < node.Count (); ++i) {
         const PolyPath64 *child = node.Child (i);
         if (!child->IsHole ()) {
            Polygon poly;
            poly.outer = closeRing (child->Polygon ());
            for (size_t j = 0; j < child->Count (); ++j) {
               poly.holes.push_back (closeRing (child->Child (j)->Polygon ()));
            }
            if (!poly.IsPolygonEmpty ()) {
               out.push_back (std::move (poly));
            }
         }
         treeToPolygons (*child, out);
      }
   }

   std::vector<Polygon> unionToPolygons (const Paths64 &paths)
   {
      std::vector<Polygon> out;
      if (paths.empty ()) {
         return out;
      }
      Clipper64 c;
      c.AddSubject (paths);
      PolyTree64 tree;
      Paths64 open;
      c.Execute (ClipType::Union, FillRule::NonZero, tree, open);
      treeToPolygons (tree, out);
      return out;
   }

   // -------------------------------------------------------------- builders

   std::vector<Polygon> buildOuter (const Paths64 &Ain, const Paths64 &Bin)
   {
      // Holes too small to hold the other part are irrelevant (only valid for connected regions).
      const bool connected = outerCount (Ain) == 1 && outerCount (Bin) == 1;
      const Paths64 A = connected ? dropUselessHoles (Ain, outerBounds (Bin)) : Ain;
      const Paths64 B = connected ? dropUselessHoles (Bin, outerBounds (Ain)) : Bin;

      // Fast path: both solids are a single convex ring.
      if (A.size () == 1 && B.size () == 1 && isConvexPositive (A[0]) && isConvexPositive (B[0])) {
         const Path64 sum = convexMinkowskiSum (B[0], reflect (A)[0]);
         return unionToPolygons (Paths64 {sum});
      }

      const Paths64 band = boundaryBand (reflect (A), B);
      if (band.empty ()) {
         return {};
      }
      Paths64 fill = band;
      for (const auto &cell : boundedCells (band)) {
         const auto sample = interiorPoint (cell);
         // A cell that cannot be sampled (degenerate) is treated as collision: never allows overlap.
         const bool coll = sample ? collides (A, B, *sample) : true;
         if (coll) {
            fill.insert (fill.end (), cell.begin (), cell.end ());
         }
      }
      return unionToPolygons (fill);
   }

   std::vector<Polygon> buildInner (const Paths64 &A, const Paths64 &C)
   {
      const Paths64 band = boundaryBand (reflect (A), C);
      if (band.empty ()) {
         return {};
      }
      Paths64 valid;
      for (const auto &cell : boundedCells (band)) {
         const auto sample = interiorPoint (cell);
         // A cell that cannot be sampled is dropped: a doubtful position is never offered.
         if (sample && contained (A, C, *sample)) {
            valid.insert (valid.end (), cell.begin (), cell.end ());
         }
      }
      return unionToPolygons (valid);
   }

   const Polygon *largestByArea (const std::vector<Polygon> &v)
   {
      const Polygon *best = nullptr;
      long double bestA = -1.0L;
      for (const auto &p : v) {
         const long double a = std::fabs (Geometry::signedArea (p.outer));
         if (a > bestA) {
            bestA = a;
            best = &p;
         }
      }
      return best;
   }
} // anonymous namespace

// ------------------------------------------------------------------ public API

std::vector<Polygon> NfpEngine::outerNfp (const Polygon &movingA, const Polygon &fixedB, i64 spacing)
{
   Paths64 A = solidOf (movingA);
   const Paths64 B = solidOf (fixedB);
   if (A.empty () || B.empty ()) {
      return {};
   }
   A = inflate (A, spacing);
   if (A.empty ()) {
      return {};
   }
   return buildOuter (A, B);
}

std::vector<Polygon> NfpEngine::outerNfpSimple (const Polygon &movingA, const Polygon &fixedB)
{
   return outerNfp (movingA, fixedB, 0);
}

std::vector<Polygon> NfpEngine::innerNfp (const Polygon &part, const Polygon &container, const i64 spacing)
{
   Paths64 A = solidOf (part);
   const Paths64 C = solidOf (container);
   if (A.empty () || C.empty ()) {
      return {};
   }
   A = inflate (A, spacing);
   if (A.empty ()) {
      return {};
   }
   return buildInner (A, C);
}

std::vector<Polygon> NfpEngine::innerNfpSimple (const Polygon &part, const Polygon &container)
{
   return innerNfp (part, container, 0);
}

NfpEngine::NfpResults NfpEngine::GetNfps (const Polygon &part, const Polygon &container)
{
   NfpResults results;
   const auto inner = innerNfp (part, container, 0);
   const auto outer = outerNfp (part, container, 0);
   if (const Polygon *p = largestByArea (inner)) {
      results.innerNfp = *p;
   }
   if (const Polygon *p = largestByArea (outer)) {
      results.outerNfp = *p;
   }
   return results;
}

} // namespace nestalis
