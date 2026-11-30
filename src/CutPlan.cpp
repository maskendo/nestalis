#include "nestalis/CutPlan.hpp"
#include "nestalis/PostProcessor.hpp"

#include "nestalis/Config.hpp"
#include "nestalis/HeadShield.hpp"

#include "clipper2/clipper.h"

#include <algorithm>
#include <functional>
#include <unordered_map>
#include <cmath>
#include <cstdio>
#include <limits>

namespace nestalis
{

namespace
{
   struct Loop {
      int item;
      int hole;
      std::vector<CutPoint> ring; ///< Without the closing point.
      double minX, minY, maxX, maxY;
      double area; ///< Absolute.
      std::vector<char> entry {}; ///< The vertices where it may be entered (empty: any).
   };

   /// The middle of every straight edge at least @p shortest mm long, as a vertex of its own
   /// and the only places to enter. A loop without such an edge stays as it was.
   void entriesOnEdges (Loop &l, double shortest)
   {
      std::vector<CutPoint> ring;
      std::vector<char> entry;
      const size_t n = l.ring.size ();
      for (size_t k = 0; k < n; ++k) {
         const CutPoint &a = l.ring[k], &b = l.ring[(k + 1) % n];
         ring.push_back (a);
         entry.push_back (0);
         if (std::hypot (b.x - a.x, b.y - a.y) >= shortest) {
            ring.push_back (CutPoint {(a.x + b.x) / 2.0, (a.y + b.y) / 2.0});
            entry.push_back (1);
         }
      }
      if (std::find (entry.begin (), entry.end (), 1) != entry.end ()) {
         l.ring = std::move (ring);
         l.entry = std::move (entry);
      }
   }

   double signedArea (const std::vector<CutPoint> &r)
   {
      double a = 0.0;
      for (size_t i = 0, n = r.size (); i < n; ++i) {
         const CutPoint &p = r[i], &q = r[(i + 1) % n];
         a += p.x * q.y - q.x * p.y;
      }
      return 0.5 * a;
   }

   /// Strictly inside (even-odd); points on the boundary may go either way.
   bool inside (const CutPoint &p, const std::vector<CutPoint> &r)
   {
      bool in = false;
      for (size_t i = 0, j = r.size () - 1; i < r.size (); j = i++) {
         const CutPoint &a = r[i], &b = r[j];
         if ((a.y > p.y) != (b.y > p.y) && p.x < (b.x - a.x) * (p.y - a.y) / (b.y - a.y) + a.x) {
            in = !in;
         }
      }
      return in;
   }

   double dist (const CutPoint &a, const CutPoint &b) { return std::hypot (a.x - b.x, a.y - b.y); }

   /// The ring offset by `delta` (internal units): positive grows it, negative shrinks it.
   /// Empty if it vanishes; the biggest piece if it splits.
   Ring offsetRing (const Ring &ring, double delta)
   {
      using namespace Clipper2Lib;
      Path64 path;
      for (const Point &p : ring) {
         path.emplace_back (p.x, p.y);
      }
      if (Area (path) < 0.0) {
         std::reverse (path.begin (), path.end ());
      }
      const Paths64 out = InflatePaths ({path}, delta, JoinType::Round, EndType::Polygon, 2.0, std::max (1.0, 0.005 * Config::SCALE));
      const Path64 *best = nullptr;
      for (const Path64 &q : out) {
         if (!best || std::fabs (Area (q)) > std::fabs (Area (*best))) {
            best = &q;
         }
      }
      Ring r;
      if (best) {
         for (const Point64 &q : *best) {
            r.push_back (Point {q.x, q.y});
         }
      }
      return r;
   }

   Loop makeLoop (const Ring &drawn, int item, int hole, double kerf)
   {
      Loop l {item, hole, {}, 0, 0, 0, 0, 0};
      // The tool runs half the kerf off the part: out of an outline, into a hole.
      Ring ring = drawn;
      if (kerf > 0.0) {
         const Ring moved = offsetRing (drawn, (hole < 0 ? 0.5 : -0.5) * kerf * Config::SCALE);
         if (moved.size () >= 3) {
            ring = moved;
         }
      }
      for (const Point &p : ring) {
         const CutPoint c {static_cast<double> (p.x) * Config::invSCALE (), static_cast<double> (p.y) * Config::invSCALE ()};
         if (l.ring.empty () || dist (c, l.ring.back ()) > 1e-9) {
            l.ring.push_back (c);
         }
      }
      if (l.ring.size () > 1 && dist (l.ring.front (), l.ring.back ()) < 1e-9) {
         l.ring.pop_back ();
      }
      if (l.ring.size () < 3) {
         l.ring.clear ();
         return l;
      }
      // Outlines clockwise and holes anticlockwise on the machine (Y up). The layout has Y down,
      // which flips the sign of the area: here an outline wants a positive area.
      const double a = signedArea (l.ring);
      if ((hole < 0) != (a > 0.0)) {
         std::reverse (l.ring.begin (), l.ring.end ());
      }
      l.area = std::fabs (a);
      l.minX = l.maxX = l.ring[0].x;
      l.minY = l.maxY = l.ring[0].y;
      for (const CutPoint &p : l.ring) {
         l.minX = std::min (l.minX, p.x);
         l.maxX = std::max (l.maxX, p.x);
         l.minY = std::min (l.minY, p.y);
         l.maxY = std::max (l.maxY, p.y);
      }
      return l;
   }

   /// Is `a` inside `b`?
   bool contains (const Loop &b, const Loop &a)
   {
      if (a.area >= b.area || a.minX < b.minX || a.maxX > b.maxX || a.minY < b.minY || a.maxY > b.maxY) {
         return false;
      }
      // Two vertices, in case one of them lies on the boundary of `b`.
      return inside (a.ring[0], b.ring) || inside (a.ring[a.ring.size () / 2], b.ring);
   }

   /// Lower bound of the distance from `p` to the loop.
   double boxDistance (const CutPoint &p, const Loop &l)
   {
      const double dx = std::max ({l.minX - p.x, 0.0, p.x - l.maxX});
      const double dy = std::max ({l.minY - p.y, 0.0, p.y - l.maxY});
      return std::hypot (dx, dy);
   }

   /// Start of the lead-in that ends at vertex `k`: off the part, along the bisector of the corner.
   CutPoint leadStart (const Loop &l, size_t k, double length)
   {
      const size_t n = l.ring.size ();
      const CutPoint &p = l.ring[k], &prev = l.ring[(k + n - 1) % n], &next = l.ring[(k + 1) % n];
      // Inside a small hole, keep the lead-in well inside it.
      if (l.hole >= 0) {
         length = std::min (length, 0.25 * std::min (l.maxX - l.minX, l.maxY - l.minY));
      }
      if (length <= 1e-6) {
         return p;
      }
      auto unit = [] (double x, double y) {
         const double d = std::hypot (x, y);
         return d > 1e-12 ? CutPoint {x / d, y / d} : CutPoint {0.0, 0.0};
      };
      const CutPoint u = unit (prev.x - p.x, prev.y - p.y), w = unit (next.x - p.x, next.y - p.y);
      CutPoint dir = unit (u.x + w.x, u.y + w.y);
      if (dir.x == 0.0 && dir.y == 0.0) {
         dir = CutPoint {-w.y, w.x}; // straight edge: its normal
      }
      // The scrap side: outside an outline, inside a hole.
      const auto scrap = [&] (const CutPoint &q) { return inside (q, l.ring) == (l.hole >= 0); };
      const double probe = std::min (length, 0.05);
      CutPoint q {p.x + dir.x * probe, p.y + dir.y * probe};
      if (!scrap (q)) {
         dir = CutPoint {-dir.x, -dir.y};
      }
      return CutPoint {p.x + dir.x * length, p.y + dir.y * length};
   }

   /**
    * A quarter circle of radius @p radius that ends at vertex @p k going the way the contour goes
    * (to the next vertex), all of it on the scrap side. Points from the pierce to just before the
    * vertex; empty if there is no room for it (then the lead-in is straight).
    */
   std::vector<CutPoint> leadArc (const Loop &l, size_t k, double radius)
   {
      const size_t n = l.ring.size ();
      const CutPoint &e = l.ring[k], &next = l.ring[(k + 1) % n];
      if (l.hole >= 0) {
         radius = std::min (radius, 0.2 * std::min (l.maxX - l.minX, l.maxY - l.minY));
      }
      const double len = std::hypot (next.x - e.x, next.y - e.y);
      if (radius <= 1e-6 || len <= 1e-9) {
         return {};
      }
      const CutPoint t {(next.x - e.x) / len, (next.y - e.y) / len};
      CutPoint nrm {-t.y, t.x};
      const auto scrap = [&] (const CutPoint &q) { return inside (q, l.ring) == (l.hole >= 0); };
      const double probe = std::min (radius, 0.05);
      if (!scrap (CutPoint {e.x + nrm.x * probe + t.x * probe, e.y + nrm.y * probe + t.y * probe})) {
         nrm = CutPoint {-nrm.x, -nrm.y};
      }
      const CutPoint c {e.x + nrm.x * radius, e.y + nrm.y * radius};
      // θ = 90° is the pierce, θ = 0 the entry point; on the way the head turns into the contour.
      const int steps = std::clamp (static_cast<int> (std::ceil (radius * 2.0)), 6, 24);
      std::vector<CutPoint> arc;
      for (int i = steps; i >= 1; --i) {
         const double th = (3.14159265358979323846 / 2.0) * i / steps;
         const CutPoint q {c.x - nrm.x * radius * std::cos (th) - t.x * radius * std::sin (th),
                           c.y - nrm.y * radius * std::cos (th) - t.y * radius * std::sin (th)};
         if (!scrap (q)) {
            return {};
         }
         arc.push_back (q);
      }
      // Nothing of the contour may come between the arc and its chord.
      for (size_t i = 0; i < n; ++i) {
         const CutPoint &a = l.ring[i], &b = l.ring[(i + 1) % n];
         if (i == k || (i + 1) % n == k) {
            continue;
         }
         for (size_t j = 0; j + 1 < arc.size (); ++j) {
            const CutPoint &p = arc[j], &q = arc[j + 1];
            const double d1 = (b.x - a.x) * (p.y - a.y) - (b.y - a.y) * (p.x - a.x);
            const double d2 = (b.x - a.x) * (q.y - a.y) - (b.y - a.y) * (q.x - a.x);
            const double d3 = (q.x - p.x) * (a.y - p.y) - (q.y - p.y) * (a.x - p.x);
            const double d4 = (q.x - p.x) * (b.y - p.y) - (q.y - p.y) * (b.x - p.x);
            if (((d1 > 0) != (d2 > 0)) && ((d3 > 0) != (d4 > 0))) {
               return {};
            }
         }
      }
      return arc;
   }

   /// Whether the path from @p e through @p pts crosses the contour (touching it at @p e is fine).
   /// Shortest distance between the segments a-b and c-d (0 if they cross).
   double segSegDist (const CutPoint &a, const CutPoint &b, const CutPoint &c, const CutPoint &d)
   {
      auto cross = [] (const CutPoint &o, const CutPoint &p, const CutPoint &q) { return (p.x - o.x) * (q.y - o.y) - (p.y - o.y) * (q.x - o.x); };
      const double d1 = cross (c, d, a), d2 = cross (c, d, b), d3 = cross (a, b, c), d4 = cross (a, b, d);
      if (((d1 > 0) != (d2 > 0)) && ((d3 > 0) != (d4 > 0)) && d1 != 0 && d2 != 0 && d3 != 0 && d4 != 0) {
         return 0.0;
      }
      auto pointSeg = [] (const CutPoint &p, const CutPoint &s, const CutPoint &t) {
         const double dx = t.x - s.x, dy = t.y - s.y, len2 = dx * dx + dy * dy;
         const double u = len2 > 0.0 ? std::clamp (((p.x - s.x) * dx + (p.y - s.y) * dy) / len2, 0.0, 1.0) : 0.0;
         return std::hypot (p.x - s.x - u * dx, p.y - s.y - u * dy);
      };
      return std::min ({pointSeg (a, c, d), pointSeg (b, c, d), pointSeg (c, a, b), pointSeg (d, a, b)});
   }

   /**
    * Loops on the sharp corners of a contour's path (CutParams::cornerLoop). A corner is a vertex
    * of the path (from `from`, not the entry point nor the closing one), or a run of segments
    * shorter than `shortSide` (the little arc the kerf compensation rounds a corner with), between
    * two longer sides. Where the material's angle there is under `maxAngle`, the path goes on
    * straight `size` mm along the side it came by, turns round in the scrap and comes back into
    * the corner along the next side: Vin, Vin + a·size, Vin + (a − b)·size, Vout − b·size, Vout (a
    * the way in, b the way out). That lies in the angle opposite the material's, so in the scrap,
    * along the compensated sides: the corner of the part stays sharp. A loop that would come
    * within `keep` mm of any contour of the sheet (its own included, away from the corner) is left
    * out. Micro-joint gaps are never touched.
    *
    * @return The loops added and the sharp corners left without one.
    */
   std::pair<int, int> addCornerLoops (CutContour &c, const Loop &l, size_t from, double size, double maxAngle, double keep,
                                       double shortSide, const std::vector<Loop> &loops)
   {
      if (c.path.size () < from + 3 || size <= 0.0) {
         return {0, 0};
      }
      double area2 = 0.0; // twice the signed area of the ring
      for (size_t i = 0, n = l.ring.size (); i < n; ++i) {
         const CutPoint &p = l.ring[i], &q = l.ring[(i + 1) % n];
         area2 += p.x * q.y - q.x * p.y;
      }
      const bool materialLeft = (area2 > 0.0) == (l.hole < 0); // turning that way turns towards the material
      const std::vector<CutPoint> &in = c.path;
      const size_t last = in.size () - 1; // the closing point
      auto len = [&] (size_t k) { return std::hypot (in[k].x - in[k - 1].x, in[k].y - in[k - 1].y); }; // segment ending at k
      auto near = [] (const CutPoint &p, const CutPoint &q, double d) { return std::hypot (p.x - q.x, p.y - q.y) <= d; };
      int added = 0, skipped = 0;
      std::vector<CutPoint> path (in.begin (), in.begin () + static_cast<std::ptrdiff_t> (from) + 1);
      std::vector<char> on (c.cutting.begin (), c.cutting.begin () + static_cast<std::ptrdiff_t> (from) + 1);
      size_t k = from + 1;
      while (k <= last) {
         // A corner starts at k after a long side; it ends at j, before the next long side.
         size_t j = k;
         bool looped = false;
         if (k < last && len (k) >= shortSide && c.cutting[k] == 1) {
            while (j + 1 < last && len (j + 1) < shortSide && c.cutting[j + 1] == 1) {
               ++j;
            }
            if (j + 1 <= last && len (j + 1) >= shortSide && c.cutting[j + 1] == 1) {
               const CutPoint vin = in[k], vout = in[j];
               const double la = len (k), lb = len (j + 1);
               const CutPoint a {(vin.x - in[k - 1].x) / la, (vin.y - in[k - 1].y) / la};
               const CutPoint b {(in[j + 1].x - vout.x) / lb, (in[j + 1].y - vout.y) / lb};
               const double cr = a.x * b.y - a.y * b.x, dt = a.x * b.x + a.y * b.y;
               const double turn = std::atan2 (std::fabs (cr), dt) * 180.0 / M_PI; // 0 = straight on
               if (std::fabs (cr) > 1e-9 && (cr > 0.0) == materialLeft && 180.0 - turn < maxAngle) {
                  const CutPoint p1 {vin.x + a.x * size, vin.y + a.y * size};
                  const CutPoint cc {p1.x - b.x * size, p1.y - b.y * size};
                  const CutPoint p2 {vout.x - b.x * size, vout.y - b.y * size};
                  const CutPoint poly[5] = {vin, p1, cc, p2, vout};
                  double minX = vin.x, maxX = vin.x, minY = vin.y, maxY = vin.y;
                  for (const CutPoint &q : poly) {
                     minX = std::min (minX, q.x);
                     maxX = std::max (maxX, q.x);
                     minY = std::min (minY, q.y);
                     maxY = std::max (maxY, q.y);
                  }
                  minX -= keep;
                  maxX += keep;
                  minY -= keep;
                  maxY += keep;
                  const double atCorner = shortSide + 1e-6; // own sides this near the corner meet the loop there
                  bool clear = true;
                  for (const Loop &o : loops) {
                     if (!clear) {
                        break;
                     }
                     if (o.maxX < minX || o.minX > maxX || o.maxY < minY || o.minY > maxY) {
                        continue;
                     }
                     const size_t n = o.ring.size ();
                     for (size_t i = 0; i < n && clear; ++i) {
                        const CutPoint &s = o.ring[i], &t = o.ring[(i + 1) % n];
                        const bool own = &o == &l;
                        const bool atV = near (s, vin, atCorner) || near (t, vin, atCorner) || near (s, vout, atCorner) || near (t, vout, atCorner);
                        if (own && atV) {
                           continue; // the sides of this very corner
                        }
                        for (int e = 0; e < 4 && clear; ++e) {
                           const bool fromV = e == 0 || e == 3; // the sides of the loop that leave or reach the corner
                           if (atV && fromV) {
                              continue; // another contour through the same point: cannot tell, let it be
                           }
                           if (segSegDist (poly[e], poly[e + 1], s, t) < keep) {
                              clear = false;
                           }
                        }
                     }
                     // A small contour wholly inside the loop.
                     if (clear && &o != &l && n > 0) {
                        const CutPoint &r = o.ring[0];
                        bool inside = false;
                        for (int e = 0, f = 4; e < 5; f = e++) {
                           if (((poly[e].y > r.y) != (poly[f].y > r.y))
                               && (r.x < (poly[f].x - poly[e].x) * (r.y - poly[e].y) / (poly[f].y - poly[e].y) + poly[e].x)) {
                              inside = !inside;
                           }
                        }
                        clear = !inside;
                     }
                  }
                  if (clear) {
                     for (const CutPoint &w : poly) {
                        path.push_back (w);
                        on.push_back (1);
                     }
                     on[on.size () - 5] = c.cutting[k];
                     ++added;
                     looped = true;
                  } else {
                     ++skipped;
                  }
               }
            }
         }
         if (looped) {
            k = j + 1;
            continue;
         }
         path.push_back (in[k]);
         on.push_back (c.cutting[k]);
         ++k;
      }
      c.path = std::move (path);
      c.cutting = std::move (on);
      return {added, skipped};
   }

   bool crossesRing (const Loop &l, const CutPoint &e, const std::vector<CutPoint> &pts)
   {
      const size_t n = l.ring.size ();
      auto segDist = [] (const CutPoint &p, const CutPoint &a, const CutPoint &b) {
         const double dx = b.x - a.x, dy = b.y - a.y, len2 = dx * dx + dy * dy;
         double t = len2 > 0.0 ? ((p.x - a.x) * dx + (p.y - a.y) * dy) / len2 : 0.0;
         t = std::clamp (t, 0.0, 1.0);
         return std::hypot (p.x - a.x - t * dx, p.y - a.y - t * dy);
      };
      for (size_t i = 0; i < n; ++i) {
         const CutPoint &a = l.ring[i], &b = l.ring[(i + 1) % n];
         CutPoint p = e;
         for (const CutPoint &q : pts) {
            const bool fromE = p.x == e.x && p.y == e.y;
            if (!(fromE && segDist (e, a, b) < 1e-6)) {
               const double d1 = (b.x - a.x) * (p.y - a.y) - (b.y - a.y) * (p.x - a.x);
               const double d2 = (b.x - a.x) * (q.y - a.y) - (b.y - a.y) * (q.x - a.x);
               const double d3 = (q.x - p.x) * (a.y - p.y) - (q.y - p.y) * (a.x - p.x);
               const double d4 = (q.x - p.x) * (b.y - p.y) - (q.y - p.y) * (b.x - p.x);
               if (((d1 > 0) != (d2 > 0)) && ((d3 > 0) != (d4 > 0))) {
                  return true;
               }
            }
            p = q;
         }
      }
      return false;
   }

   /**
    * The way out of contour @p l after the cut ends at @p e going along @p t (a unit vector):
    * a quarter circle that leaves it tangentially (@p arc) or a straight line square to it, all
    * in the scrap. Empty if neither fits.
    */
   std::vector<CutPoint> leadOutPath (const Loop &l, const CutPoint &e, const CutPoint &t, double length, bool arc)
   {
      if (l.hole >= 0) {
         length = std::min (length, 0.2 * std::min (l.maxX - l.minX, l.maxY - l.minY));
      }
      if (length <= 1e-6) {
         return {};
      }
      const auto scrap = [&] (const CutPoint &q) { return inside (q, l.ring) == (l.hole >= 0); };
      CutPoint nrm {-t.y, t.x};
      const double probe = std::min (length, 0.05);
      if (!scrap (CutPoint {e.x + nrm.x * probe, e.y + nrm.y * probe})) {
         nrm = CutPoint {-nrm.x, -nrm.y};
      }
      auto fits = [&] (const std::vector<CutPoint> &pts) {
         return std::all_of (pts.begin (), pts.end (), scrap) && !crossesRing (l, e, pts);
      };
      if (arc) {
         const CutPoint c {e.x + nrm.x * length, e.y + nrm.y * length};
         const int steps = std::clamp (static_cast<int> (std::ceil (length * 2.0)), 6, 24);
         std::vector<CutPoint> pts;
         for (int i = 1; i <= steps; ++i) {
            const double th = (3.14159265358979323846 / 2.0) * i / steps;
            pts.push_back (CutPoint {c.x - nrm.x * length * std::cos (th) + t.x * length * std::sin (th),
                                     c.y - nrm.y * length * std::cos (th) + t.y * length * std::sin (th)});
         }
         if (fits (pts)) {
            return pts;
         }
      }
      const std::vector<CutPoint> straight {CutPoint {e.x + nrm.x * length, e.y + nrm.y * length}};
      return fits (straight) ? straight : std::vector<CutPoint> {};
   }
} // namespace

CutSheetPlan CutPlanner::plan (const std::vector<Polygon> &parts, const CutParams &params, CutPoint start)
{
   CutSheetPlan plan;
   std::vector<Loop> loops;
   std::vector<std::vector<CutPoint>> drillMarks; // small holes: a cross on the centre
   for (size_t i = 0; i < parts.size (); ++i) {
      for (size_t h = 0; h < parts[i].holes.size (); ++h) {
         const Ring &hole = parts[i].holes[h];
         if (params.markHolesBelow > 0.0 && !hole.empty ()) {
            double x0 = std::numeric_limits<double>::max (), y0 = x0, x1 = std::numeric_limits<double>::lowest (), y1 = x1;
            for (const Point &p : hole) {
               x0 = std::min (x0, static_cast<double> (p.x));
               x1 = std::max (x1, static_cast<double> (p.x));
               y0 = std::min (y0, static_cast<double> (p.y));
               y1 = std::max (y1, static_cast<double> (p.y));
            }
            const double w = (x1 - x0) * Config::invSCALE (), hgt = (y1 - y0) * Config::invSCALE ();
            if (std::max (w, hgt) < params.markHolesBelow) {
               const CutPoint c {(x0 + x1) / 2.0 * Config::invSCALE (), (y0 + y1) / 2.0 * Config::invSCALE ()};
               const double arm = std::clamp (std::max (w, hgt) / 2.0, 0.5, 2.0);
               drillMarks.push_back ({{c.x - arm, c.y}, {c.x + arm, c.y}});
               drillMarks.push_back ({{c.x, c.y - arm}, {c.x, c.y + arm}});
               ++plan.markedHoles;
               continue;
            }
         }
         loops.push_back (makeLoop (hole, static_cast<int> (i), static_cast<int> (h), params.kerf));
      }
      loops.push_back (makeLoop (parts[i].outer, static_cast<int> (i), -1, params.kerf));
   }
   loops.erase (std::remove_if (loops.begin (), loops.end (), [] (const Loop &l) { return l.ring.empty (); }), loops.end ());
   if (params.entryOnEdges) {
      // Long enough for the lead-in to meet it square, and never a tiny facet of an arc.
      const double shortest = std::max (5.0, 2.0 * params.leadIn);
      for (Loop &l : loops) {
         entriesOnEdges (l, shortest);
      }
   }
   const size_t n = loops.size ();

   // Which loops must wait: blocked[j] = number of loops inside j that are still to cut.
   std::vector<int> blocked (n, 0);
   std::vector<std::vector<int>> outerOf (n); // loops that contain i
   std::vector<size_t> byMinX (n);
   for (size_t i = 0; i < n; ++i) {
      byMinX[i] = i;
   }
   std::sort (byMinX.begin (), byMinX.end (), [&] (size_t a, size_t b) { return loops[a].minX < loops[b].minX; });
   for (size_t ai = 0; ai < n; ++ai) {
      const Loop &b = loops[byMinX[ai]];
      // Only loops starting right of b.minX and before b.maxX can be inside b.
      for (size_t bi = ai + 1; bi < n && loops[byMinX[bi]].minX <= b.maxX; ++bi) {
         const Loop &a = loops[byMinX[bi]];
         if (contains (b, a)) {
            outerOf[byMinX[bi]].push_back (static_cast<int> (byMinX[ai]));
            ++blocked[byMinX[ai]];
         }
      }
      // Equal minX: the sort order may put the inner loop first.
      for (size_t bi = ai; bi-- > 0 && loops[byMinX[bi]].minX >= b.minX;) {
         const Loop &a = loops[byMinX[bi]];
         if (contains (b, a)) {
            outerOf[byMinX[bi]].push_back (static_cast<int> (byMinX[ai]));
            ++blocked[byMinX[ai]];
         }
      }
   }

   // ---- head shield: which pieces may tip once free, and which contours to cut before them
   const bool shield = params.headShield && params.slatPitch > 0.0;
   std::vector<double> tip (n, 0.0);
   std::vector<char> risky (n, 0);
   std::vector<std::vector<int>> watchers (n); // the risky loops that wait for this one
   std::vector<int> waiting (n, 0); // loops near a risky one, still to cut
   std::vector<char> deferred (n, 0);
   TravelShield guard (params.shieldClearance);
   if (shield) {
      std::unordered_map<int, std::vector<size_t>> holesOf;
      for (size_t i = 0; i < n; ++i) {
         if (loops[i].hole >= 0) {
            holesOf[loops[i].item].push_back (i);
         }
      }
      for (size_t i = 0; i < n; ++i) {
         const Loop &l = loops[i];
         if (std::max (l.maxX - l.minX, l.maxY - l.minY) < params.shieldMinSize) {
            continue; // too small to hurt the head
         }
         // A part rests on its material (outline less holes); a slug on all of itself.
         std::vector<std::vector<CutPoint>> rings {l.ring};
         if (l.hole < 0) {
            for (size_t h : holesOf[l.item]) {
               rings.push_back (loops[h].ring);
            }
         }
         tip[i] = tipRisk (rings, params.slatPitch, params.slatsAlongX).tip;
         risky[i] = tip[i] >= params.shieldRisk ? 1 : 0;
      }
      // The contours near a risky piece are cut before it is freed: afterwards nothing has to
      // be cut next to it. (Its own holes come before it and its outline after it anyway.)
      for (size_t i = 0; i < n; ++i) {
         if (!risky[i]) {
            continue;
         }
         const Loop &a = loops[i];
         for (size_t j = 0; j < n; ++j) {
            const Loop &b = loops[j];
            if (i == j || (a.item == b.item && (a.hole < 0 || b.hole < 0))) {
               continue;
            }
            const double dx = std::max ({b.minX - a.maxX, a.minX - b.maxX, 0.0});
            const double dy = std::max ({b.minY - a.maxY, a.minY - b.maxY, 0.0});
            if (std::hypot (dx, dy) <= params.shieldRange) {
               watchers[j].push_back (static_cast<int> (i));
               ++waiting[i];
            }
         }
      }
   }

   // Nearest available loop next.
   std::vector<char> done (n, 0);
   CutPoint head = start;
   double t = 0.0;
   const double rapidPerMm = params.rapid > 0.0 ? 60.0 / params.rapid : 0.0;
   const double cutPerMm = params.feed > 0.0 ? 60.0 / params.feed : 0.0;
   auto addStep = [&] (CutStep::Kind kind, const CutPoint &a, const CutPoint &b, double seconds, int contour) {
      plan.steps.push_back (CutStep {kind, a, b, t, t + seconds, contour});
      t += seconds;
   };

   // For the other orders: bands of columns, and the centres of the last contours cut.
   double left = std::numeric_limits<double>::max (), right = std::numeric_limits<double>::lowest ();
   for (const Loop &l : loops) {
      left = std::min (left, l.minX);
      right = std::max (right, l.maxX);
   }
   const double band = std::max (50.0, (right - left) / 8.0);
   auto centre = [&] (const Loop &l) { return CutPoint {(l.minX + l.maxX) / 2.0, (l.minY + l.maxY) / 2.0}; };
   std::vector<CutPoint> recent;
   size_t recentItem = 0; ///< the loop cut last

   // Common lines: the stretches already cut, in a grid of cells for quick lookup.
   struct Segment {
      CutPoint a, b;
   };
   std::vector<Segment> cutSoFar;
   std::unordered_map<long long, std::vector<size_t>> cells;
   const double cell = 25.0;
   auto cellKey = [] (long long x, long long y) { return (x << 32) ^ (y & 0xffffffffLL); };
   auto forCells = [&] (const CutPoint &a, const CutPoint &b, double pad, const std::function<void (long long)> &f) {
      const long long x0 = static_cast<long long> (std::floor ((std::min (a.x, b.x) - pad) / cell));
      const long long x1 = static_cast<long long> (std::floor ((std::max (a.x, b.x) + pad) / cell));
      const long long y0 = static_cast<long long> (std::floor ((std::min (a.y, b.y) - pad) / cell));
      const long long y1 = static_cast<long long> (std::floor ((std::max (a.y, b.y) + pad) / cell));
      for (long long x = x0; x <= x1; ++x) {
         for (long long y = y0; y <= y1; ++y) {
            f (cellKey (x, y));
         }
      }
   };
   const double sharedTol = 0.05; // mm: both paths on the same line
   const double sharedMin = 0.5; // mm: shorter overlaps are not worth switching the beam

   for (size_t cut = 0; cut < n; ++cut) {
      size_t best = n;
      size_t bestVertex = 0;
      double bestDist = std::numeric_limits<double>::max ();
      // A risky piece waits for its neighbours, unless nothing else can go.
      bool someFree = false;
      for (size_t i = 0; shield && i < n && !someFree; ++i) {
         someFree = !done[i] && blocked[i] == 0 && !(risky[i] && waiting[i] > 0);
      }
      auto waits = [&] (size_t i) {
         if (someFree && risky[i] && waiting[i] > 0) {
            deferred[i] = 1;
            return true;
         }
         return false;
      };
      if (params.order != CutOrder::Nearest) {
         // Pick the loop by its score, then enter it at its vertex nearest the head.
         double bestScore = std::numeric_limits<double>::max ();
         for (size_t i = 0; i < n; ++i) {
            if (done[i] || blocked[i] > 0 || waits (i)) {
               continue;
            }
            const double travel = boxDistance (head, loops[i]);
            double score = travel;
            if (params.order == CutOrder::Columns) {
               // Leftmost band first (by the centre, so a long part does not jump the queue).
               score = std::floor ((centre (loops[i]).x - left) / band) * 1e9 + travel;
            } else if (!recent.empty ()) {
               // As far as possible from the last few contours, without crossing the sheet for nothing.
               double nearestHot = std::numeric_limits<double>::max ();
               for (const CutPoint &h : recent) {
                  nearestHot = std::min (nearestHot, dist (centre (loops[i]), h));
               }
               // 150 mm away is cool enough: beyond that, the nearest such contour wins.
               score = -std::min (nearestHot, 150.0) + 0.5 * travel;
               // A part's holes go together, while it is still warm, before its outline.
               if (loops[i].item == loops[recentItem].item) {
                  score -= 1e9;
               }
            }
            if (score < bestScore) {
               bestScore = score;
               best = i;
            }
         }
         if (best < n) {
            for (size_t k = 0; k < loops[best].ring.size (); ++k) {
               if (!loops[best].entry.empty () && !loops[best].entry[k]) {
                  continue;
               }
               const double d = dist (head, loops[best].ring[k]);
               if (d < bestDist) {
                  bestDist = d;
                  bestVertex = k;
               }
            }
         }
      } else {
         for (size_t i = 0; i < n; ++i) {
            if (done[i] || blocked[i] > 0 || waits (i) || boxDistance (head, loops[i]) >= bestDist) {
               continue;
            }
            for (size_t k = 0; k < loops[i].ring.size (); ++k) {
               if (!loops[i].entry.empty () && !loops[i].entry[k]) {
                  continue;
               }
               const double d = dist (head, loops[i].ring[k]);
               if (d < bestDist) {
                  bestDist = d;
                  best = i;
                  bestVertex = k;
               }
            }
         }
      }
      if (best < n && params.order == CutOrder::SpreadHeat) {
         recentItem = best;
         recent.push_back (centre (loops[best]));
         if (recent.size () > 4) {
            recent.erase (recent.begin ());
         }
      }
      if (best == n) {
         break; // cannot happen: containment has no cycles
      }
      const Loop &l = loops[best];
      done[best] = 1;
      for (int o : outerOf[best]) {
         --blocked[static_cast<size_t> (o)];
      }
      for (int w : watchers[best]) {
         --waiting[static_cast<size_t> (w)];
      }

      CutContour c;
      c.item = l.item;
      c.hole = l.hole;
      const CutPoint entry = l.ring[bestVertex];
      std::vector<CutPoint> arc;
      if (params.leadArc && params.leadIn > 0.0) {
         arc = leadArc (l, bestVertex, params.leadIn);
      }
      if (!arc.empty ()) {
         c.path = arc; // from the pierce, round to the entry point
         c.path.push_back (entry);
      } else {
         const CutPoint pierce = leadStart (l, bestVertex, params.leadIn);
         c.path.push_back (pierce);
         if (dist (pierce, entry) > 1e-9) {
            c.path.push_back (entry);
         }
      }
      for (size_t k = 1; k <= l.ring.size (); ++k) {
         c.path.push_back (l.ring[(bestVertex + k) % l.ring.size ()]);
      }
      c.cutting.assign (c.path.size (), 1);
      const size_t entryIndex = c.path.size () - l.ring.size () - 1; // where the lead-in meets the contour
      // Micro-joints: evenly round the outline, the first half a step after the entry point.
      const bool big = std::max (l.maxX - l.minX, l.maxY - l.minY) >= params.tabMinSize;
      int tabsHere = (l.hole < 0 && params.tabs > 0 && params.tabWidth > 0.0 && big) ? params.tabs : 0;
      const bool heldAnyway = tabsHere > 0;
      if (shield && risky[best] && l.hole < 0 && tabsHere == 0 && params.shieldJoints > 0 && params.tabWidth > 0.0) {
         tabsHere = params.shieldJoints; // it would tip: hold it, opposite the entry
         ++plan.shieldHeld;
      }
      c.tipRisk = tip[best];
      c.hazard = shield && risky[best] && tabsHere == 0 && !heldAnyway;
      if (tabsHere > 0) {
         const size_t first = c.path.size () - l.ring.size () - 1; // index of the entry point
         double perimeter = 0.0;
         for (size_t k = first + 1; k < c.path.size (); ++k) {
            perimeter += dist (c.path[k - 1], c.path[k]);
         }
         const double width = std::min (params.tabWidth, perimeter / (4.0 * tabsHere));
         std::vector<std::pair<double, double>> gaps; // along the contour, from the entry point
         for (int t = 0; t < tabsHere; ++t) {
            const double centre = perimeter * (t + 0.5) / tabsHere;
            gaps.emplace_back (centre - width / 2.0, centre + width / 2.0);
         }
         std::vector<CutPoint> path (c.path.begin (), c.path.begin () + static_cast<std::ptrdiff_t> (first) + 1);
         std::vector<char> on (path.size (), 1);
         double at = 0.0;
         for (size_t k = first + 1; k < c.path.size (); ++k) {
            const CutPoint a = c.path[k - 1], b = c.path[k];
            const double len = dist (a, b);
            // Split the segment at the gap ends that fall on it.
            std::vector<std::pair<double, char>> cuts; // (position along the segment, beam on after it)
            for (const auto &g : gaps) {
               if (g.first > at && g.first < at + len) {
                  cuts.emplace_back (g.first - at, 0);
               }
               if (g.second > at && g.second < at + len) {
                  cuts.emplace_back (g.second - at, 1);
               }
            }
            std::sort (cuts.begin (), cuts.end ());
            auto inGap = [&] (double s) {
               return std::any_of (gaps.begin (), gaps.end (), [&] (const auto &g) { return s > g.first && s < g.second; });
            };
            double from = 0.0;
            for (const auto &cut : cuts) {
               const double f = cut.first / len;
               path.push_back (CutPoint {a.x + (b.x - a.x) * f, a.y + (b.y - a.y) * f});
               on.push_back (inGap (at + (from + cut.first) / 2.0) ? 0 : 1);
               from = cut.first;
            }
            path.push_back (b);
            on.push_back (inGap (at + (from + len) / 2.0) ? 0 : 1);
            at += len;
         }
         c.path = std::move (path);
         c.cutting = std::move (on);
         c.tabs = tabsHere;
      }
      if (params.cornerLoop > 0.0) {
         const auto [added, skipped] = addCornerLoops (c, l, entryIndex, params.cornerLoop, params.cornerLoopAngle, 0.05,
                                                         std::max (0.02, 1.6 * params.kerf), loops);
         plan.cornerLoops += added;
         plan.cornerLoopsSkipped += skipped;
      }
      if (params.overcut > 0.0) {
         // Past the entry point along the contour, as far as asked (never more than a quarter of it).
         double perimeter = 0.0;
         const size_t m = l.ring.size ();
         for (size_t k = 0; k < m; ++k) {
            perimeter += dist (l.ring[k], l.ring[(k + 1) % m]);
         }
         double left = std::min (params.overcut, 0.25 * perimeter);
         size_t k = bestVertex;
         CutPoint at = l.ring[k];
         while (left > 1e-9) {
            const CutPoint &next = l.ring[(k + 1) % m];
            const double d = dist (at, next);
            if (d >= left) {
               c.path.push_back (CutPoint {at.x + (next.x - at.x) * left / d, at.y + (next.y - at.y) * left / d});
               c.cutting.push_back (1);
               break;
            }
            c.path.push_back (next);
            c.cutting.push_back (1);
            left -= d;
            at = next;
            k = (k + 1) % m;
         }
      }
      if (params.leadOut > 0.0 && c.path.size () >= 2) {
         // Away from the part before the beam goes off, along the way the cut was going.
         const CutPoint e = c.path.back (), before = c.path[c.path.size () - 2];
         const double d = dist (before, e);
         if (d > 1e-9) {
            for (const CutPoint &q : leadOutPath (l, e, CutPoint {(e.x - before.x) / d, (e.y - before.y) / d}, params.leadOut, params.leadArc)) {
               c.path.push_back (q);
               c.cutting.push_back (1);
            }
         }
      }
      if (params.commonLine && !cutSoFar.empty ()) {
         // Split each cut segment where it runs along a segment already cut.
         std::vector<CutPoint> path {c.path.front ()};
         std::vector<char> on {c.cutting.front ()};
         for (size_t k = 1; k < c.path.size (); ++k) {
            const CutPoint a = c.path[k - 1], b = c.path[k];
            const double len = dist (a, b);
            std::vector<std::pair<double, double>> shared; // along a-b, 0..1
            if (c.cutting[k] == 1 && len >= sharedMin) {
               const double ux = (b.x - a.x) / len, uy = (b.y - a.y) / len;
               std::vector<size_t> seen;
               forCells (a, b, sharedTol, [&] (long long key) {
                  const auto found = cells.find (key);
                  if (found == cells.end ()) {
                     return;
                  }
                  for (size_t i : found->second) {
                     if (std::find (seen.begin (), seen.end (), i) != seen.end ()) {
                        continue;
                     }
                     seen.push_back (i);
                     const Segment &f = cutSoFar[i];
                     // Both ends of f on the line of a-b?
                     const double da = (f.a.x - a.x) * uy - (f.a.y - a.y) * ux;
                     const double db = (f.b.x - a.x) * uy - (f.b.y - a.y) * ux;
                     if (std::abs (da) > sharedTol || std::abs (db) > sharedTol) {
                        continue;
                     }
                     double t0 = ((f.a.x - a.x) * ux + (f.a.y - a.y) * uy) / len;
                     double t1 = ((f.b.x - a.x) * ux + (f.b.y - a.y) * uy) / len;
                     if (t0 > t1) {
                        std::swap (t0, t1);
                     }
                     t0 = std::max (t0, 0.0);
                     t1 = std::min (t1, 1.0);
                     if ((t1 - t0) * len >= sharedMin) {
                        shared.emplace_back (t0, t1);
                     }
                  }
               });
            }
            if (shared.empty ()) {
               path.push_back (b);
               on.push_back (c.cutting[k]);
               continue;
            }
            std::sort (shared.begin (), shared.end ());
            std::vector<std::pair<double, double>> merged;
            for (const auto &iv : shared) {
               if (!merged.empty () && iv.first <= merged.back ().second + 1e-9) {
                  merged.back ().second = std::max (merged.back ().second, iv.second);
               } else {
                  merged.push_back (iv);
               }
            }
            double from = 0.0;
            auto point = [&] (double f) { return CutPoint {a.x + (b.x - a.x) * f, a.y + (b.y - a.y) * f}; };
            for (const auto &iv : merged) {
               if (iv.first > from + 1e-9) {
                  path.push_back (point (iv.first));
                  on.push_back (1);
               }
               path.push_back (point (iv.second));
               on.push_back (2);
               plan.sharedLength += (iv.second - iv.first) * len;
               from = iv.second;
            }
            if (from < 1.0 - 1e-9) {
               path.push_back (b);
               on.push_back (1);
            }
         }
         c.path = std::move (path);
         c.cutting = std::move (on);
      }
      for (size_t k = 1; k < c.path.size (); ++k) {
         if (c.cutting[k] == 1) {
            c.length += dist (c.path[k - 1], c.path[k]);
            if (params.commonLine) {
               const size_t id = cutSoFar.size ();
               cutSoFar.push_back (Segment {c.path[k - 1], c.path[k]});
               forCells (c.path[k - 1], c.path[k], sharedTol, [&] (long long key) { cells[key].push_back (id); });
            }
         }
      }

      const int index = static_cast<int> (plan.contours.size ());
      const CutPoint pierce = c.path.front ();
      double travel = 0.0;
      {
         // Round the pieces that may be up (head shield), else straight.
         std::vector<CutPoint> via;
         if (shield) {
            bool stuck = false;
            via = guard.route (head, pierce, &stuck);
            plan.shieldBlocked += stuck ? 1 : 0;
            plan.shieldDetours += via.empty () ? 0 : 1;
         }
         CutPoint from = head;
         via.push_back (pierce);
         for (const CutPoint &p : via) {
            const double d = dist (from, p);
            if (d > 1e-9) {
               addStep (CutStep::Rapid, from, p, d * rapidPerMm, index);
            }
            travel += d;
            from = p;
         }
         via.pop_back ();
         if (shield) {
            plan.shieldDetour += travel - dist (head, pierce);
         }
         c.approach = std::move (via);
      }
      addStep (CutStep::Pierce, pierce, pierce, params.pierceSeconds, index);
      for (size_t k = 1; k < c.path.size (); ++k) {
         const double d = dist (c.path[k - 1], c.path[k]);
         if (c.cutting[k] == 2) {
            addStep (CutStep::Rapid, c.path[k - 1], c.path[k], d * rapidPerMm, index); // over a common line: already cut
            plan.rapidLength += d;
         } else {
            addStep (c.cutting[k] ? CutStep::Cut : CutStep::Bridge, c.path[k - 1], c.path[k], d * cutPerMm, index);
         }
      }
      plan.rapidLength += travel;
      plan.cutLength += c.length;
      ++plan.pierces;
      head = c.path.back ();
      if (c.hazard) {
         guard.add (l.ring); // from now on the head goes round it
         plan.hazards.push_back (guard.cores ().back ());
      }
      plan.contours.push_back (std::move (c));
   }
   for (size_t i = 0; i < n; ++i) {
      plan.shieldDeferred += deferred[i] ? 1 : 0;
   }
   const double home = dist (head, start);
   if (home > 1e-9) {
      addStep (CutStep::Rapid, head, start, home * rapidPerMm, -1);
      plan.rapidLength += home;
   }
   plan.seconds = t;
   if (!drillMarks.empty ()) {
      const int marked = plan.markedHoles;
      prependMarks (plan, std::move (drillMarks), params, start);
      plan.markedHoles = marked;
   }
   return plan;
}

void CutPlanner::prependMarks (CutSheetPlan &plan, std::vector<std::vector<CutPoint>> strokes, const CutParams &params, CutPoint start)
{
   strokes.erase (std::remove_if (strokes.begin (), strokes.end (), [] (const std::vector<CutPoint> &s) { return s.size () < 2; }), strokes.end ());
   if (strokes.empty ()) {
      return;
   }
   const double rapidPerMm = params.rapid > 0.0 ? 60.0 / params.rapid : 0.0;
   const double markPerMm = params.markFeed > 0.0 ? 60.0 / params.markFeed : 0.0;
   if (!plan.marks.empty ()) {
      // Marked already: take the old marking off the timeline and mark everything in one pass.
      strokes.insert (strokes.begin (), plan.marks.begin (), plan.marks.end ());
      size_t k = 0;
      while (k < plan.steps.size () && plan.steps[k].contour == -1
             && (plan.steps[k].kind == CutStep::Rapid || plan.steps[k].kind == CutStep::Mark)) {
         if (plan.steps[k].kind == CutStep::Rapid) {
            plan.rapidLength -= dist (plan.steps[k].from, plan.steps[k].to);
         }
         ++k;
      }
      std::vector<CutStep> rest (plan.steps.begin () + static_cast<long> (k), plan.steps.end ());
      if (!rest.empty () && rest.front ().kind == CutStep::Rapid) {
         plan.rapidLength -= dist (rest.front ().from, rest.front ().to);
         rest.front ().from = start;
         const double d = dist (start, rest.front ().to);
         rest.front ().t1 = rest.front ().t0 + d * rapidPerMm;
         plan.rapidLength += d;
      }
      double at = 0.0;
      for (CutStep &step : rest) {
         const double duration = step.t1 - step.t0;
         step.t0 = at;
         step.t1 = at + duration;
         at += duration;
      }
      plan.steps = std::move (rest);
      plan.seconds = at;
      plan.marks.clear ();
      plan.markLength = 0.0;
   }
   std::vector<CutStep> steps;
   double t = 0.0;
   auto addStep = [&] (CutStep::Kind kind, const CutPoint &from, const CutPoint &to, double seconds) {
      steps.push_back (CutStep {kind, from, to, t, t + seconds, -1});
      t += seconds;
   };
   CutPoint head = start;
   std::vector<char> done (strokes.size (), 0);
   std::vector<std::vector<CutPoint>> ordered;
   for (size_t n = 0; n < strokes.size (); ++n) {
      // The nearest stroke; a closed one may start at any of its vertices.
      size_t best = 0, bestVertex = 0;
      double bestDist = std::numeric_limits<double>::max ();
      for (size_t i = 0; i < strokes.size (); ++i) {
         if (done[i]) {
            continue;
         }
         const auto &s = strokes[i];
         const bool closed = s.size () > 2 && dist (s.front (), s.back ()) < 1e-9;
         const size_t candidates = closed ? s.size () - 1 : 1;
         for (size_t v = 0; v < candidates; ++v) {
            const double d = dist (head, s[v]);
            if (d < bestDist) {
               bestDist = d;
               best = i;
               bestVertex = v;
            }
         }
      }
      done[best] = 1;
      std::vector<CutPoint> s = strokes[best];
      if (bestVertex > 0) {
         s.pop_back (); // closed: drop the repeated point, rotate, close again
         std::rotate (s.begin (), s.begin () + static_cast<long> (bestVertex), s.end ());
         s.push_back (s.front ());
      }
      if (bestDist > 1e-9) {
         addStep (CutStep::Rapid, head, s.front (), bestDist * rapidPerMm);
         plan.rapidLength += bestDist;
      }
      for (size_t k = 1; k < s.size (); ++k) {
         const double d = dist (s[k - 1], s[k]);
         addStep (CutStep::Mark, s[k - 1], s[k], d * markPerMm);
         plan.markLength += d;
      }
      head = s.back ();
      ordered.push_back (std::move (s));
   }
   // The old timeline follows; its first travel now leaves from the last stroke.
   std::vector<CutStep> old = std::move (plan.steps);
   size_t first = 0;
   if (!old.empty () && old.front ().kind == CutStep::Rapid) {
      plan.rapidLength -= dist (old.front ().from, old.front ().to);
      const CutPoint to = old.front ().to;
      const double d = dist (head, to);
      if (d > 1e-9) {
         steps.push_back (CutStep {CutStep::Rapid, head, to, t, t + d * rapidPerMm, old.front ().contour});
         t += d * rapidPerMm;
         plan.rapidLength += d;
      }
      first = 1;
   } else if (!old.empty ()) {
      const double d = dist (head, old.front ().from);
      if (d > 1e-9) {
         addStep (CutStep::Rapid, head, old.front ().from, d * rapidPerMm);
         plan.rapidLength += d;
      }
   }
   for (size_t i = first; i < old.size (); ++i) {
      CutStep step = old[i];
      const double duration = step.t1 - step.t0;
      step.t0 = t;
      step.t1 = t + duration;
      t += duration;
      steps.push_back (step);
   }
   if (old.empty ()) {
      const double home = dist (head, start);
      if (home > 1e-9) {
         addStep (CutStep::Rapid, head, start, home * rapidPerMm);
         plan.rapidLength += home;
      }
   }
   plan.steps = std::move (steps);
   plan.marks = std::move (ordered);
   plan.seconds = t;
}

std::vector<std::pair<CutPoint, CutPoint>> CutPlanner::skeletonCuts (const std::vector<Polygon> &parts, const Box &area, double step,
                                                                     double clearance)
{
   std::vector<std::pair<CutPoint, CutPoint>> out;
   if (!(step > 0.0) || area.max_x <= area.min_x || area.max_y <= area.min_y) {
      return out;
   }
   const double S = static_cast<double> (Config::SCALE);
   const i64 stepI = static_cast<i64> (std::llround (std::max (step, 20.0) * S));
   // What the lines must keep off: every outline, grown by the clearance.
   Clipper2Lib::Paths64 outlines;
   for (const Polygon &p : parts) {
      Clipper2Lib::Path64 ring;
      for (const Point &q : p.outer) {
         ring.emplace_back (q.x, q.y);
      }
      if (ring.size () >= 3) {
         outlines.push_back (std::move (ring));
      }
   }
   const Clipper2Lib::Paths64 keepOff = clearance > 0.0 ? Clipper2Lib::InflatePaths (outlines, clearance * S, Clipper2Lib::JoinType::Round, Clipper2Lib::EndType::Polygon)
                                                        : Clipper2Lib::Union (outlines, Clipper2Lib::FillRule::NonZero);
   const auto chop = [&] (bool vertical) {
      std::vector<Clipper2Lib::Path64> lines;
      if (vertical) {
         for (i64 x = area.min_x + stepI; x < area.max_x; x += stepI) {
            lines.push_back ({{x, area.min_y}, {x, area.max_y}});
         }
      } else {
         for (i64 y = area.min_y + stepI; y < area.max_y; y += stepI) {
            lines.push_back ({{area.min_x, y}, {area.max_x, y}});
         }
      }
      bool forward = true;
      for (const Clipper2Lib::Path64 &line : lines) {
         Clipper2Lib::Clipper64 c;
         c.AddOpenSubject ({line});
         c.AddClip (keepOff);
         Clipper2Lib::Paths64 closed, open;
         c.Execute (Clipper2Lib::ClipType::Difference, Clipper2Lib::FillRule::NonZero, closed, open);
         std::vector<std::pair<CutPoint, CutPoint>> pieces;
         for (const Clipper2Lib::Path64 &seg : open) {
            if (seg.size () < 2) {
               continue;
            }
            // The two ends of the piece (a clipped straight line stays straight).
            auto lo = seg.front (), hi = seg.front ();
            for (const auto &q : seg) {
               if (vertical ? q.y < lo.y : q.x < lo.x) lo = q;
               if (vertical ? q.y > hi.y : q.x > hi.x) hi = q;
            }
            const CutPoint a {static_cast<double> (lo.x) / S, static_cast<double> (lo.y) / S};
            const CutPoint b {static_cast<double> (hi.x) / S, static_cast<double> (hi.y) / S};
            if (std::hypot (b.x - a.x, b.y - a.y) >= 10.0) {
               pieces.emplace_back (a, b);
            }
         }
         std::sort (pieces.begin (), pieces.end (), [vertical] (const auto &p, const auto &q) {
            return vertical ? p.first.y < q.first.y : p.first.x < q.first.x;
         });
         if (!forward) {
            std::reverse (pieces.begin (), pieces.end ());
            for (auto &p : pieces) {
               std::swap (p.first, p.second);
            }
         }
         out.insert (out.end (), pieces.begin (), pieces.end ());
         forward = !forward; // back and forth: less travel
      }
   };
   chop (true);
   chop (false);
   return out;
}

void CutPlanner::appendLine (CutSheetPlan &plan, CutPoint a, CutPoint b, const CutParams &params, CutPoint start, int item)
{
   // The trip home comes off; it goes back on after the line.
   if (!plan.steps.empty () && plan.steps.back ().contour == -1 && plan.steps.back ().kind == CutStep::Rapid) {
      plan.rapidLength -= dist (plan.steps.back ().from, plan.steps.back ().to);
      plan.steps.pop_back ();
   }
   double t = plan.steps.empty () ? 0.0 : plan.steps.back ().t1;
   const CutPoint head = plan.steps.empty () ? start : plan.steps.back ().to;
   if (dist (head, b) < dist (head, a)) {
      std::swap (a, b);
   }
   const double rapidPerMm = params.rapid > 0.0 ? 60.0 / params.rapid : 0.0;
   const double cutPerMm = params.feed > 0.0 ? 60.0 / params.feed : 0.0;
   const int index = static_cast<int> (plan.contours.size ());
   auto addStep = [&] (CutStep::Kind kind, const CutPoint &from, const CutPoint &to, double seconds, int contour) {
      plan.steps.push_back (CutStep {kind, from, to, t, t + seconds, contour});
      t += seconds;
   };
   // Round the pieces that may be up (head shield), else straight.
   std::vector<CutPoint> via;
   if (params.headShield && !plan.hazards.empty ()) {
      TravelShield guard (params.shieldClearance);
      for (const auto &h : plan.hazards) {
         guard.addCore (h);
      }
      bool stuck = false;
      via = guard.route (head, a, &stuck);
      plan.shieldBlocked += stuck ? 1 : 0;
      plan.shieldDetours += via.empty () ? 0 : 1;
   }
   {
      CutPoint from = head;
      double travel = 0.0;
      via.push_back (a);
      for (const CutPoint &p : via) {
         const double d = dist (from, p);
         if (d > 1e-9) {
            addStep (CutStep::Rapid, from, p, d * rapidPerMm, index);
         }
         travel += d;
         from = p;
      }
      via.pop_back ();
      if (params.headShield) {
         plan.shieldDetour += travel - dist (head, a);
      }
      plan.rapidLength += travel;
   }
   addStep (CutStep::Pierce, a, a, params.pierceSeconds, index);
   const double length = dist (a, b);
   addStep (CutStep::Cut, a, b, length * cutPerMm, index);
   CutContour c;
   c.approach = via;
   c.item = item;
   c.path = {a, b};
   c.cutting = {0, 1};
   c.length = length;
   plan.contours.push_back (std::move (c));
   plan.cutLength += length;
   ++plan.pierces;
   const double home = dist (b, start);
   if (home > 1e-9) {
      addStep (CutStep::Rapid, b, start, home * rapidPerMm, -1);
      plan.rapidLength += home;
   }
   plan.seconds = t;
}

std::string CutPlanner::gcode (const std::vector<CutSheetPlan> &sheets, const CutParams &params, double sheetHeight,
                               const std::string &title, const std::vector<std::vector<std::string>> *names)
{
   // The generic ISO postprocessor: the same program as always (see PostProcessor for the others).
   return PostProcessor::byId ("iso").write (sheets, params, sheetHeight, title, names);
}

} // namespace nestalis
