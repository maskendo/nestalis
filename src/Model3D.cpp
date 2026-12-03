#include "nestalis/Model3D.hpp"
#include "nestalis/Config.hpp"

#include "clipper2/clipper.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <limits>
#include <map>
#include <numeric>
#include <ostream>
#include <sstream>

namespace nestalis
{

// ===================================================================================== basics

double Point3::length () const
{
   return std::sqrt (x * x + y * y + z * z);
}

Point3 Point3::normalized () const
{
   const double l = length ();
   return l > 0.0 ? Point3 {x / l, y / l, z / l} : Point3 {};
}

void Box3::add (const Point3 &p)
{
   min = {std::min (min.x, p.x), std::min (min.y, p.y), std::min (min.z, p.z)};
   max = {std::max (max.x, p.x), std::max (max.y, p.y), std::max (max.z, p.z)};
}

Box3 Mesh::bounds () const
{
   Box3 b;
   for (const auto &t : triangles) {
      for (int i : t) {
         b.add (vertices[static_cast<size_t> (i)]);
      }
   }
   return b;
}

Point3 Mesh::normal (size_t triangle) const
{
   const auto &t = triangles[triangle];
   const Point3 &a = vertices[static_cast<size_t> (t[0])], &b = vertices[static_cast<size_t> (t[1])], &c = vertices[static_cast<size_t> (t[2])];
   return (b - a).cross (c - a).normalized ();
}

double Mesh::area () const
{
   double s = 0.0;
   for (const auto &t : triangles) {
      const Point3 &a = vertices[static_cast<size_t> (t[0])], &b = vertices[static_cast<size_t> (t[1])], &c = vertices[static_cast<size_t> (t[2])];
      s += 0.5 * (b - a).cross (c - a).length ();
   }
   return s;
}

double Mesh::volume () const
{
   double s = 0.0;
   for (const auto &t : triangles) {
      const Point3 &a = vertices[static_cast<size_t> (t[0])], &b = vertices[static_cast<size_t> (t[1])], &c = vertices[static_cast<size_t> (t[2])];
      s += a.dot (b.cross (c));
   }
   return s / 6.0;
}

void Mesh::append (const Mesh &other)
{
   const int base = static_cast<int> (vertices.size ());
   vertices.insert (vertices.end (), other.vertices.begin (), other.vertices.end ());
   for (const auto &t : other.triangles) {
      triangles.push_back ({t[0] + base, t[1] + base, t[2] + base});
   }
}

// ============================================================================== triangulation

namespace
{
using P2 = std::array<double, 2>;

double cross (const P2 &o, const P2 &a, const P2 &b)
{
   return (a[0] - o[0]) * (b[1] - o[1]) - (a[1] - o[1]) * (b[0] - o[0]);
}

double signedArea (const std::vector<P2> &r)
{
   double s = 0.0;
   for (size_t i = 0, n = r.size (); i < n; ++i) {
      s += r[i][0] * r[(i + 1) % n][1] - r[(i + 1) % n][0] * r[i][1];
   }
   return s / 2.0;
}

/// A vertex of the polygon being clipped: its point and its number in the caller's list.
struct V {
   P2 p;
   int index;
};

bool inTriangle (const P2 &a, const P2 &b, const P2 &c, const P2 &p)
{
   // Inclusive of the edges: a vertex touching the ear spoils it (safe side).
   return cross (a, b, p) >= -1e-12 && cross (b, c, p) >= -1e-12 && cross (c, a, p) >= -1e-12;
}

/// Whether the direction from @p at to @p to lies inside the corner prev-at-next (anticlockwise polygon).
bool inCorner (const P2 &prev, const P2 &at, const P2 &next, const P2 &to)
{
   if (cross (prev, at, next) >= 0.0) { // convex corner: left of both sides
      return cross (prev, at, to) >= 0.0 && cross (at, next, to) >= 0.0;
   }
   return cross (prev, at, to) >= 0.0 || cross (at, next, to) >= 0.0; // reflex corner: left of either
}

/// Joins a hole (clockwise) into the polygon (anticlockwise) by a bridge from its rightmost point.
void bridge (std::vector<V> &poly, const std::vector<V> &hole)
{
   size_t mi = 0;
   for (size_t i = 1; i < hole.size (); ++i) {
      if (hole[i].p[0] > hole[mi].p[0] || (hole[i].p[0] == hole[mi].p[0] && hole[i].p[1] < hole[mi].p[1])) {
         mi = i;
      }
   }
   const P2 m = hole[mi].p;
   // Nearest edge to the right of m along the horizontal.
   double bestX = std::numeric_limits<double>::max ();
   long edge = -1;
   const size_t n = poly.size ();
   for (size_t i = 0; i < n; ++i) {
      const P2 &a = poly[i].p, &b = poly[(i + 1) % n].p;
      const bool straddles = (a[1] <= m[1] && b[1] >= m[1]) || (b[1] <= m[1] && a[1] >= m[1]);
      if (!straddles) {
         continue;
      }
      double x;
      if (a[1] == b[1]) {
         x = std::min (a[0], b[0]);
      } else {
         x = a[0] + (m[1] - a[1]) * (b[0] - a[0]) / (b[1] - a[1]);
      }
      if (x >= m[0] - 1e-12 && x < bestX) {
         bestX = x;
         edge = static_cast<long> (i);
      }
   }
   size_t pick = 0;
   if (edge < 0) { // should not happen: take the nearest vertex
      double best = std::numeric_limits<double>::max ();
      for (size_t i = 0; i < n; ++i) {
         const double d = std::hypot (poly[i].p[0] - m[0], poly[i].p[1] - m[1]);
         if (d < best) {
            best = d;
            pick = i;
         }
      }
   } else {
      const size_t e0 = static_cast<size_t> (edge), e1 = (e0 + 1) % n;
      pick = poly[e0].p[0] > poly[e1].p[0] ? e0 : e1;
      const P2 hit {bestX, m[1]};
      const P2 pp = poly[pick].p;
      // A reflex vertex inside the triangle m-hit-pick sees m better: the one at the smallest angle.
      double bestTan = std::numeric_limits<double>::max (), bestDist = std::numeric_limits<double>::max ();
      for (size_t i = 0; i < n; ++i) {
         const P2 &q = poly[i].p;
         if (i == pick || q[0] < m[0]) {
            continue;
         }
         const P2 &prev = poly[(i + n - 1) % n].p, &next = poly[(i + 1) % n].p;
         if (cross (prev, q, next) > 0.0) {
            continue; // convex: cannot hide anything
         }
         const bool inside = inTriangle (m, hit, pp, q) || inTriangle (m, pp, hit, q); // either way round
         if (!inside) {
            continue;
         }
         const double tanA = std::fabs (q[1] - m[1]) / std::max (1e-15, q[0] - m[0]);
         const double d = std::hypot (q[0] - m[0], q[1] - m[1]);
         if (tanA < bestTan || (tanA == bestTan && d < bestDist)) {
            bestTan = tanA;
            bestDist = d;
            pick = i;
         }
      }
   }
   // The same point may be in the polygon twice (an earlier bridge): take the copy whose corner the
   // bridge leaves through.
   for (size_t i = 0; i < n; ++i) {
      if (i != pick && poly[i].p == poly[pick].p) {
         const P2 &prev = poly[(i + n - 1) % n].p, &next = poly[(i + 1) % n].p;
         if (inCorner (prev, poly[i].p, next, m)) {
            pick = i;
            break;
         }
      }
   }
   std::vector<V> out;
   out.reserve (poly.size () + hole.size () + 2);
   out.insert (out.end (), poly.begin (), poly.begin () + static_cast<std::ptrdiff_t> (pick) + 1);
   for (size_t k = 0; k <= hole.size (); ++k) {
      out.push_back (hole[(mi + k) % hole.size ()]);
   }
   out.push_back (poly[pick]);
   out.insert (out.end (), poly.begin () + static_cast<std::ptrdiff_t> (pick) + 1, poly.end ());
   poly.swap (out);
}

/// Clips ears off an anticlockwise polygon (bridged holes allowed).
void clipEars (std::vector<V> poly, std::vector<std::array<int, 3>> &out)
{
   std::vector<size_t> prev (poly.size ()), next (poly.size ());
   for (size_t i = 0; i < poly.size (); ++i) {
      prev[i] = (i + poly.size () - 1) % poly.size ();
      next[i] = (i + 1) % poly.size ();
   }
   size_t left = poly.size ();
   size_t at = 0;
   size_t miss = 0;
   auto isEar = [&] (size_t i) {
      const P2 &a = poly[prev[i]].p, &b = poly[i].p, &c = poly[next[i]].p;
      if (cross (a, b, c) <= 1e-14) {
         return false;
      }
      for (size_t j = next[next[i]]; j != prev[i]; j = next[j]) {
         const P2 &q = poly[j].p;
         if (q == a || q == b || q == c) {
            continue;
         }
         if (inTriangle (a, b, c, q)) {
            return false;
         }
      }
      return true;
   };
   while (left > 3) {
      if (isEar (at)) {
         out.push_back ({poly[prev[at]].index, poly[at].index, poly[next[at]].index});
         next[prev[at]] = next[at];
         prev[next[at]] = prev[at];
         at = next[at];
         --left;
         miss = 0;
         continue;
      }
      at = next[at];
      if (++miss > left) {
         // No ear: a flat or doubled vertex (or rounding). Drop the flattest corner and go on.
         size_t worst = at;
         double flat = std::numeric_limits<double>::max ();
         size_t k = at;
         for (size_t c = 0; c < left; ++c, k = next[k]) {
            const double cr = cross (poly[prev[k]].p, poly[k].p, poly[next[k]].p);
            if (cr < flat) {
               flat = cr;
               worst = k;
            }
         }
         if (flat > 1e-14) {
            out.push_back ({poly[prev[worst]].index, poly[worst].index, poly[next[worst]].index});
         }
         next[prev[worst]] = next[worst];
         prev[next[worst]] = prev[worst];
         at = next[worst];
         --left;
         miss = 0;
      }
   }
   if (left == 3 && cross (poly[prev[at]].p, poly[at].p, poly[next[at]].p) > 1e-14) {
      out.push_back ({poly[prev[at]].index, poly[at].index, poly[next[at]].index});
   }
}
} // namespace

std::vector<std::array<int, 3>> Model3D::triangulate (const std::vector<std::vector<std::array<double, 2>>> &rings)
{
   std::vector<std::array<int, 3>> out;
   if (rings.empty ()) {
      return out;
   }
   std::vector<std::vector<V>> loops;
   int index = 0;
   for (const auto &ring : rings) {
      size_t n = ring.size ();
      if (n > 1 && ring.front () == ring.back ()) {
         --n; // closed: the last point repeats the first
      }
      std::vector<V> loop;
      for (size_t i = 0; i < n; ++i, ++index) {
         if (!loop.empty () && loop.back ().p == ring[i]) {
            continue; // doubled point
         }
         loop.push_back ({ring[i], index});
      }
      while (loop.size () > 1 && loop.front ().p == loop.back ().p) {
         loop.pop_back ();
      }
      loops.push_back (std::move (loop));
   }
   auto area = [] (const std::vector<V> &l) {
      std::vector<P2> pts;
      for (const V &v : l) {
         pts.push_back (v.p);
      }
      return signedArea (pts);
   };
   std::vector<V> poly = loops[0];
   if (poly.size () < 3) {
      return out;
   }
   if (area (poly) < 0.0) {
      std::reverse (poly.begin (), poly.end ());
   }
   std::vector<std::vector<V>> holes;
   for (size_t h = 1; h < loops.size (); ++h) {
      if (loops[h].size () < 3) {
         continue;
      }
      std::vector<V> hole = loops[h];
      if (area (hole) > 0.0) {
         std::reverse (hole.begin (), hole.end ());
      }
      holes.push_back (std::move (hole));
   }
   // Rightmost holes first, so a bridge never has to cross a hole not yet joined.
   std::sort (holes.begin (), holes.end (), [] (const std::vector<V> &a, const std::vector<V> &b) {
      auto maxX = [] (const std::vector<V> &l) {
         double m = -std::numeric_limits<double>::max ();
         for (const V &v : l) {
            m = std::max (m, v.p[0]);
         }
         return m;
      };
      return maxX (a) > maxX (b);
   });
   for (const auto &hole : holes) {
      bridge (poly, hole);
   }
   clipEars (std::move (poly), out);
   return out;
}

// ====================================================================================== solids

namespace
{
double toMm (std::int64_t v)
{
   return static_cast<double> (v) * Config::invSCALE ();
}

std::vector<P2> ringMm (const Ring &r)
{
   std::vector<P2> out;
   for (const Point &p : r) {
      out.push_back ({toMm (p.x), toMm (p.y)});
   }
   if (out.size () > 1 && out.front () == out.back ()) {
      out.pop_back ();
   }
   return out;
}

/// A flat piece of the pattern: its outline (anticlockwise) and holes (clockwise), mm.
struct Piece {
   std::vector<std::vector<P2>> rings;
};

/// A bend as geometry: line through a, along d; n across it (from the fixed side), mm.
struct Bend {
   Point3 a, d, n;
   double theta {0.0}; ///< radians, signed: + up
   double allowance {0.0}; ///< width of the strip on the flat pattern
   int steps {1};
   double fixedSide {0.0}; ///< distance of the base from the line (to order the bends)
};

/// Where a flat point (x, y, offset w from the middle of the sheet) ends up once bend @p b is
/// folded: unchanged on the fixed side, round the bend's axis in the strip, turned beyond.
Point3 foldPoint (const Bend &b, const Point3 &q, double midRadius, bool inStrip)
{
   const bool up = b.theta >= 0.0;
   const double th = std::fabs (b.theta);
   const Point3 z = up ? Point3 {0, 0, 1} : Point3 {0, 0, -1};
   const Point3 rel = q - b.a;
   const double s = rel.dot (b.n), u = rel.dot (b.d), w = q.dot (z);
   const double s0 = -b.allowance / 2.0;
   const Point3 base = b.a + b.d * u + b.n * s0 + z * midRadius; // on the bend's axis
   if (s <= s0) {
      return q;
   }
   if (inStrip && s < -s0 && b.allowance > 0.0) {
      const double phi = th * (s - s0) / b.allowance;
      const double rho = midRadius - w;
      return base + (b.n * std::sin (phi) - z * std::cos (phi)) * rho;
   }
   const Point3 end = base + (b.n * std::sin (th) - z * std::cos (th)) * midRadius;
   const Point3 e1 = b.n * std::cos (th) + z * std::sin (th);
   const Point3 e2 = b.n * (-std::sin (th)) + z * std::cos (th);
   return end + e1 * (s + s0) + e2 * w; // s + s0 = s - allowance / 2
}

/// Cuts every piece along the line where (p - a)·n = offset; keeps both sides.
std::vector<Piece> cut (const std::vector<Piece> &pieces, const Point3 &a, const Point3 &n, double offset, double reach)
{
   using namespace Clipper2Lib;
   const Point3 d {-n.y, n.x, 0.0};
   const Point3 o = a + n * offset;
   auto halfPlane = [&] (double sign) {
      const Point3 p0 = o + d * reach, p1 = o - d * reach, p2 = p1 + n * (sign * reach), p3 = p0 + n * (sign * reach);
      PathD r {{p0.x, p0.y}, {p1.x, p1.y}, {p2.x, p2.y}, {p3.x, p3.y}};
      if (Area (r) < 0.0) {
         std::reverse (r.begin (), r.end ());
      }
      return PathsD {r};
   };
   std::vector<Piece> out;
   for (const Piece &piece : pieces) {
      PathsD subject;
      for (const auto &ring : piece.rings) {
         PathD p;
         for (const P2 &q : ring) {
            p.push_back ({q[0], q[1]});
         }
         subject.push_back (std::move (p));
      }
      for (double sign : {-1.0, 1.0}) {
         ClipperD c (6);
         c.AddSubject (subject);
         c.AddClip (halfPlane (sign));
         PolyTreeD tree;
         c.Execute (ClipType::Intersection, FillRule::NonZero, tree);
         // Outlines with their holes; islands in holes are pieces of their own.
         std::vector<const PolyPathD *> stack;
         for (size_t i = 0; i < tree.Count (); ++i) {
            stack.push_back (tree.Child (i));
         }
         while (!stack.empty ()) {
            const PolyPathD *node = stack.back ();
            stack.pop_back ();
            Piece p;
            std::vector<P2> outline;
            for (const auto &q : node->Polygon ()) {
               outline.push_back ({q.x, q.y});
            }
            if (outline.size () < 3 || std::fabs (signedArea (outline)) < 1e-9) {
               continue;
            }
            if (signedArea (outline) < 0.0) {
               std::reverse (outline.begin (), outline.end ());
            }
            p.rings.push_back (std::move (outline));
            for (size_t h = 0; h < node->Count (); ++h) {
               const PolyPathD *hole = node->Child (h);
               std::vector<P2> hr;
               for (const auto &q : hole->Polygon ()) {
                  hr.push_back ({q.x, q.y});
               }
               if (hr.size () >= 3) {
                  if (signedArea (hr) > 0.0) {
                     std::reverse (hr.begin (), hr.end ());
                  }
                  p.rings.push_back (std::move (hr));
               }
               for (size_t k = 0; k < hole->Count (); ++k) {
                  stack.push_back (hole->Child (k));
               }
            }
            out.push_back (std::move (p));
         }
      }
   }
   return out;
}

double pieceArea (const Piece &p)
{
   double a = 0.0;
   for (const auto &r : p.rings) {
      a += signedArea (r);
   }
   return a;
}

/// A point well inside a piece: the middle of its biggest triangle.
P2 insidePoint (const Piece &p, const std::vector<std::array<int, 3>> &tris, const std::vector<P2> &pts)
{
   double best = -1.0;
   P2 at = p.rings[0][0];
   for (const auto &t : tris) {
      const P2 &a = pts[static_cast<size_t> (t[0])], &b = pts[static_cast<size_t> (t[1])], &c = pts[static_cast<size_t> (t[2])];
      const double ar = cross (a, b, c);
      if (ar > best) {
         best = ar;
         at = {(a[0] + b[0] + c[0]) / 3.0, (a[1] + b[1] + c[1]) / 3.0};
      }
   }
   return at;
}
} // namespace

Mesh Model3D::extrude (const Polygon &shape, double thickness)
{
   FoldSettings s;
   s.thickness = thickness;
   return fold (shape, {}, s).mesh;
}

Solid3D Model3D::fold (const Polygon &shape, const std::vector<BendLine> &lines, const FoldSettings &settings)
{
   Solid3D solid;
   const double t = std::max (1e-3, settings.thickness);
   const double r = settings.innerRadius >= 0.0 ? settings.innerRadius : t;
   const double k = std::clamp (settings.kFactor, 0.0, 0.5);
   const double midRadius = r + t / 2.0;

   Piece whole;
   whole.rings.push_back (ringMm (shape.outer));
   if (whole.rings[0].size () < 3) {
      return solid;
   }
   if (signedArea (whole.rings[0]) < 0.0) {
      std::reverse (whole.rings[0].begin (), whole.rings[0].end ());
   }
   for (const Ring &h : shape.holes) {
      std::vector<P2> hr = ringMm (h);
      if (hr.size () >= 3) {
         if (signedArea (hr) > 0.0) {
            std::reverse (hr.begin (), hr.end ());
         }
         whole.rings.push_back (std::move (hr));
      }
   }
   double minX = 1e300, minY = 1e300, maxX = -1e300, maxY = -1e300;
   for (const P2 &q : whole.rings[0]) {
      minX = std::min (minX, q[0]);
      maxX = std::max (maxX, q[0]);
      minY = std::min (minY, q[1]);
      maxY = std::max (maxY, q[1]);
   }
   const double reach = 4.0 * (std::hypot (maxX - minX, maxY - minY) + 1.0) + 1e4;

   // The bends that touch the part.
   std::vector<Bend> bends;
   for (const BendLine &l : lines) {
      const double len = std::hypot (l.x2 - l.x1, l.y2 - l.y1);
      if (len < 1e-9 || std::fabs (l.angle) < 1e-9) {
         continue;
      }
      Bend b;
      b.a = {l.x1, l.y1, 0.0};
      b.d = {(l.x2 - l.x1) / len, (l.y2 - l.y1) / len, 0.0};
      b.n = {-b.d.y, b.d.x, 0.0};
      b.theta = std::clamp (l.angle, -179.0, 179.0) * M_PI / 180.0;
      b.allowance = std::fabs (b.theta) * (r + k * t);
      b.steps = std::max (1, static_cast<int> (std::ceil (std::fabs (l.angle) / std::max (1.0, settings.maxStepDeg))));
      double lo = 1e300, hi = -1e300;
      for (const auto &ring : whole.rings) {
         for (const P2 &q : ring) {
            const double s = (q[0] - b.a.x) * b.n.x + (q[1] - b.a.y) * b.n.y;
            lo = std::min (lo, s);
            hi = std::max (hi, s);
         }
      }
      if (hi <= b.allowance / 2.0 + 1e-6 || lo >= -b.allowance / 2.0 - 1e-6) {
         continue; // misses the part (or only grazes it): nothing to fold
      }
      bends.push_back (b);
   }

   // Pieces: the pattern cut along the edges of every strip, and the strips into steps.
   std::vector<Piece> pieces {whole};
   struct CutLine {
      Point3 a, n;
      double offset;
   };
   std::vector<CutLine> cutLines;
   for (const Bend &b : bends) {
      for (int s = 0; s <= b.steps; ++s) {
         cutLines.push_back ({b.a, b.n, -b.allowance / 2.0 + b.allowance * s / b.steps});
         if (b.allowance <= 0.0) {
            break;
         }
      }
   }
   for (const CutLine &c : cutLines) {
      pieces = cut (pieces, c.a, c.n, c.offset, reach);
   }

   // Each piece: triangles, a point inside, and where it is for each bend.
   struct Info {
      std::vector<P2> pts;
      std::vector<std::array<int, 3>> tris;
      P2 inside;
      std::vector<int> side; // per bend: -1 before the strip, 0 in it, +1 beyond
   };
   std::vector<Info> info (pieces.size ());
   for (size_t i = 0; i < pieces.size (); ++i) {
      Info &in = info[i];
      std::vector<std::vector<std::array<double, 2>>> rings (pieces[i].rings.begin (), pieces[i].rings.end ());
      in.tris = triangulate (rings);
      for (const auto &ring : pieces[i].rings) {
         in.pts.insert (in.pts.end (), ring.begin (), ring.end ());
      }
      in.inside = insidePoint (pieces[i], in.tris, in.pts);
      for (const Bend &b : bends) {
         const double s = (in.inside[0] - b.a.x) * b.n.x + (in.inside[1] - b.a.y) * b.n.y;
         in.side.push_back (s < -b.allowance / 2.0 ? -1 : s > b.allowance / 2.0 ? 1 : 0);
      }
   }

   // The biggest piece outside every strip stays put; each bend turns the side away from it.
   size_t base = 0;
   double bestArea = -1.0;
   for (size_t i = 0; i < pieces.size (); ++i) {
      const bool flat = std::none_of (info[i].side.begin (), info[i].side.end (), [] (int s) { return s == 0; });
      const double a = pieceArea (pieces[i]) * (flat ? 1.0 : 1e-6);
      if (a > bestArea) {
         bestArea = a;
         base = i;
      }
   }
   for (size_t j = 0; j < bends.size (); ++j) {
      Bend &b = bends[j];
      const double s = (info[base].inside[0] - b.a.x) * b.n.x + (info[base].inside[1] - b.a.y) * b.n.y;
      if (s > 0.0) { // the base on the far side: look from it
         b.n = b.n * -1.0;
         b.d = b.d * -1.0;
         for (Info &in : info) {
            in.side[j] = -in.side[j];
         }
      }
      b.fixedSide = std::fabs (s);
   }
   // A piece in two strips at once: bend lines crossing on the part.
   for (const Info &in : info) {
      if (std::count (in.side.begin (), in.side.end (), 0) > 1) {
         solid.problem = "Bend lines cross on the part: it cannot be folded like that";
         bends.clear ();
         for (Info &i2 : info) {
            i2.side.clear ();
         }
         break;
      }
   }
   solid.bends = static_cast<int> (bends.size ());

   // Builds the solid: top and bottom faces of each piece, walls where the piece's edge is the
   // part's edge (not a cut).
   const double half = t / 2.0;
   auto onCut = [&] (const P2 &p, const P2 &q) {
      for (const CutLine &c : cutLines) {
         const double sp = (p[0] - c.a.x) * c.n.x + (p[1] - c.a.y) * c.n.y - c.offset;
         const double sq = (q[0] - c.a.x) * c.n.x + (q[1] - c.a.y) * c.n.y - c.offset;
         if (std::fabs (sp) < 1e-4 && std::fabs (sq) < 1e-4) {
            return true;
         }
      }
      return false;
   };
   for (size_t i = 0; i < pieces.size (); ++i) {
      const Info &in = info[i];
      // The bends this piece is past (or in), the nearest to the base applied last.
      std::vector<size_t> order;
      for (size_t j = 0; j < bends.size (); ++j) {
         if (in.side[j] >= 0) {
            order.push_back (j);
         }
      }
      std::sort (order.begin (), order.end (), [&] (size_t a, size_t b) {
         if ((in.side[a] == 0) != (in.side[b] == 0)) {
            return in.side[a] == 0; // the strip it is in first
         }
         return bends[a].fixedSide > bends[b].fixedSide;
      });
      auto place = [&] (const P2 &p, double w) {
         Point3 q {p[0], p[1], w};
         for (size_t j : order) {
            q = foldPoint (bends[j], q, midRadius, in.side[j] == 0);
         }
         return q + Point3 {0.0, 0.0, half}; // the flat part from Z = 0 up
      };
      Mesh m;
      const int n = static_cast<int> (in.pts.size ());
      for (const P2 &p : in.pts) {
         m.vertices.push_back (place (p, half));
      }
      for (const P2 &p : in.pts) {
         m.vertices.push_back (place (p, -half));
      }
      for (const auto &tri : in.tris) {
         m.triangles.push_back (tri); // top
         m.triangles.push_back ({tri[0] + n, tri[2] + n, tri[1] + n}); // bottom, facing down
      }
      int start = 0;
      for (const auto &ring : pieces[i].rings) {
         const int len = static_cast<int> (ring.size ());
         for (int e = 0; e < len; ++e) {
            const int a = start + e, b = start + (e + 1) % len;
            if (onCut (in.pts[static_cast<size_t> (a)], in.pts[static_cast<size_t> (b)])) {
               continue;
            }
            m.triangles.push_back ({a + n, b + n, b});
            m.triangles.push_back ({a + n, b, a});
         }
         start += len;
      }
      solid.mesh.append (m);
   }
   return solid;
}

// ======================================================================================= files

bool Model3D::writeStl (const std::string &path, const Mesh &mesh, const std::string &name)
{
   std::ofstream out (path, std::ios::binary);
   if (!out) {
      return false;
   }
   const std::string bytes = stl (mesh, name);
   out.write (bytes.data (), static_cast<std::streamsize> (bytes.size ()));
   return static_cast<bool> (out);
}

std::string Model3D::stl (const Mesh &mesh, const std::string &name)
{
   std::ostringstream out (std::ios::binary);
   char header[80] = {};
   const std::string h = "Nestalis " + name;
   std::memcpy (header, h.data (), std::min<size_t> (h.size (), 79));
   out.write (header, 80);
   const auto count = static_cast<std::uint32_t> (mesh.triangles.size ());
   out.write (reinterpret_cast<const char *> (&count), 4); // little-endian on every platform built for
   for (size_t i = 0; i < mesh.triangles.size (); ++i) {
      float f[12];
      const Point3 nrm = mesh.normal (i);
      f[0] = static_cast<float> (nrm.x);
      f[1] = static_cast<float> (nrm.y);
      f[2] = static_cast<float> (nrm.z);
      for (int v = 0; v < 3; ++v) {
         const Point3 &p = mesh.vertices[static_cast<size_t> (mesh.triangles[i][static_cast<size_t> (v)])];
         f[3 + 3 * v] = static_cast<float> (p.x);
         f[4 + 3 * v] = static_cast<float> (p.y);
         f[5 + 3 * v] = static_cast<float> (p.z);
      }
      out.write (reinterpret_cast<const char *> (f), sizeof (f));
      const std::uint16_t attr = 0;
      out.write (reinterpret_cast<const char *> (&attr), 2);
   }
   return out.str ();
}

void Model3D::writeObj (std::ostream &out, const Mesh &mesh, const std::string &name)
{
   // Shared vertices: the same point once.
   std::map<std::array<double, 3>, int> index;
   std::vector<int> remap (mesh.vertices.size ());
   std::vector<Point3> unique;
   for (size_t i = 0; i < mesh.vertices.size (); ++i) {
      const Point3 &p = mesh.vertices[i];
      const std::array<double, 3> key {std::round (p.x * 1e6) / 1e6, std::round (p.y * 1e6) / 1e6, std::round (p.z * 1e6) / 1e6};
      auto it = index.find (key);
      if (it == index.end ()) {
         it = index.emplace (key, static_cast<int> (unique.size ())).first;
         unique.push_back (p);
      }
      remap[i] = it->second;
   }
   out << "# Nestalis: " << name << " (mm)\n";
   out << "o " << name << "\n";
   out.precision (6);
   out << std::fixed;
   for (const Point3 &p : unique) {
      out << "v " << p.x << ' ' << p.y << ' ' << p.z << '\n';
   }
   for (const auto &t : mesh.triangles) {
      const int a = remap[static_cast<size_t> (t[0])], b = remap[static_cast<size_t> (t[1])], c = remap[static_cast<size_t> (t[2])];
      if (a != b && b != c && a != c) {
         out << "f " << a + 1 << ' ' << b + 1 << ' ' << c + 1 << '\n';
      }
   }
}

bool Model3D::writeObj (const std::string &path, const Mesh &mesh, const std::string &name)
{
   std::ofstream out (path);
   if (!out) {
      return false;
   }
   writeObj (out, mesh, name);
   return static_cast<bool> (out);
}

} // namespace nestalis
