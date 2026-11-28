#include "nestalis/Geometry.hpp"

#include "nestalis/Config.hpp"

#include <clipper2/clipper.h>

#include <algorithm>
#include <cassert>
#include <cmath>
#include <limits>

namespace nestalis
{

/**
 * @brief Computes the signed area of a polygonal contour.
 *
 * Uses the standard shoelace formula. The sign of the area indicates
 * the winding direction: positive for CCW, negative for CW.
 */
long double Geometry::signedArea (const std::vector<Point> &poly)
{
   const size_t n = poly.size ();
   if (n < 3) {
      return 0.0L;
   }

   long double a = 0.0L;
   for (size_t i = 0, j = n - 1; i < n; j = i++) {
      a += static_cast<long double> (poly[j].x) * static_cast<long double> (poly[i].y) -
           static_cast<long double> (poly[i].x) * static_cast<long double> (poly[j].y);
   }

   return a * 0.5L;
}

/**
 * @copydoc Geometry::signedArea()
 */
double Geometry::signedAreaAsDouble (const std::vector<Point> &poly)
{
   return static_cast<double> (signedArea (poly));
}

/**
 * @brief Computes the total (unsigned) area of a polygon with holes.
 *
 * The total area equals the absolute value of the outer contour’s area
 * minus the sum of the absolute areas of all holes.
 */
long double Geometry::area (const Polygon &p)
{
   long double A = std::fabs (signedArea (p.outer));

   for (const auto &h : p.holes) {
      A -= std::fabs (signedArea (h));
   }

   return (A < 0) ? 0.0L : A;
}

/**
 * @brief Determines the orientation (CW/CCW/COLINEAR) of a polygon.
 */
Orientation Geometry::orientation (const std::vector<Point> &poly)
{
   const auto a = signedAreaAsDouble (poly);

   return (a > 0) ? Orientation::CCW : (a < 0) ? Orientation::CW : Orientation::COLINEAR;
}

/**
 * @brief Computes an axis-aligned bounding box enclosing the polygon.
 */
Box Geometry::boundingBox (const std::vector<Point> &poly)
{
   Box b {std::numeric_limits<i64>::max (), std::numeric_limits<i64>::max (), std::numeric_limits<i64>::min (),
          std::numeric_limits<i64>::min ()};

   for (const auto &p : poly) {
      if (p.x < b.min_x) {
         b.min_x = p.x;
      }
      if (p.y < b.min_y) {
         b.min_y = p.y;
      }
      if (p.x > b.max_x) {
         b.max_x = p.x;
      }
      if (p.y > b.max_y) {
         b.max_y = p.y;
      }
   }

   if (poly.empty ()) {
      b = {0, 0, 0, 0};
   }

   return b;
}

/**
 * @brief Normalizes polygon orientation.
 *
 * Ensures that:
 * - Outer boundaries are counterclockwise (CCW)
 * - Holes are clockwise (CW)
 */
void Geometry::normalize (Polygon &p)
{
   // Ensure the outer contour is CCW
   if (orientation (p.outer) == Orientation::CW) {
      std::reverse (p.outer.begin (), p.outer.end ());
   }

   // Ensure all holes are CW
   for (auto &h : p.holes) {
      if (orientation (h) == Orientation::CCW) {
         std::reverse (h.begin (), h.end ());
      }
   }
}

/**
 * @brief Determines whether a polygon is convex.
 *
 * A polygon is convex if all internal angles are less than 180 degrees and
 * the cross product signs of consecutive edge pairs are consistent.
 *
 * This function works for both open and closed polygons, and it tolerates repeated endpoints.
 *
 * @param polygon The polygon as a list of points.
 * @return `true` if the polygon is convex; otherwise, `false`.
 */
bool Geometry::isConvex (const std::vector<Point> &polygon)
{
   size_t n = polygon.size ();
   if (n < 4) {
      return true; // triangle or less is convex
   }

   bool got_negative = false;
   bool got_positive = false;

   for (size_t i = 0; i < n; ++i) {
      const Point &a = polygon[i];
      const Point &b = polygon[(i + 1) % n];
      const Point &c = polygon[(i + 2) % n];

      i64 dx1 = b.x - a.x;
      i64 dy1 = b.y - a.y;
      i64 dx2 = c.x - b.x;
      i64 dy2 = c.y - b.y;

      i64 cross = dx1 * dy2 - dy1 * dx2;
      if (cross < 0) {
         got_negative = true;
      } else if (cross > 0) {
         got_positive = true;
      }

      if (got_negative && got_positive) {
         return false;
      }
   }

   return true;
}

/**
 * @brief Checks whether a point lies inside a polygon using the ray casting algorithm.
 *
 * This function performs an even–odd rule test to determine whether a point is inside a simple polygon.
 * It handles both convex and concave polygons. It assumes the polygon is closed or will wrap automatically.
 *
 * @param pt The point to test.
 * @param polygon The polygon represented as a sequence of vertices.
 * @return `true` if the point lies inside the polygon, `false` otherwise.
 */
bool Geometry::pointInPolygon (const Point &pt, const std::vector<Point> &polygon)
{
   bool inside = false;
   size_t count = polygon.size ();
   if (count < 3) {
      return false;
   }

   for (size_t i = 0, j = count - 1; i < count; j = i++) {
      const Point &pi = polygon[i];
      const Point &pj = polygon[j];

      if (((pi.y > pt.y) != (pj.y > pt.y)) && (pt.x < (pj.x - pi.x) * (pt.y - pi.y) / (pj.y - pi.y + 1e-10) + pi.x)) {
         inside = !inside;
      }
   }

   return inside;
}

/**
 * @brief Translate a polygon (outer + holes) by (dx, dy).
 *
 * Copies the input polygon and adds the offsets to every vertex.
 *
 * @param src Source polygon.
 * @param dx  X offset.
 * @param dy  Y offset.
 * @return Translated polygon.
 */
Polygon Geometry::translatePoly (const Polygon &src, int64_t dx, int64_t dy)
{
   Polygon dst;
   dst.outer.reserve (src.outer.size ());
   for (auto p : src.outer) {
      dst.outer.push_back ({p.x + dx, p.y + dy});
   }
   dst.holes.reserve (src.holes.size ());
   for (const auto &h : src.holes) {
      std::vector<Point> hh;
      hh.reserve (h.size ());
      for (auto p : h) {
         hh.push_back ({p.x + dx, p.y + dy});
      }
      dst.holes.push_back (std::move (hh));
   }
   return dst;
}

/**
 * @brief Rotate a polygon (outer + holes) around the origin. Multiples of 90 degrees are exact.
 */
Polygon Geometry::rotatePoly (const Polygon &src, double degrees)
{
   double deg = std::fmod (degrees, 360.0);
   if (deg < 0) {
      deg += 360.0;
   }

   // Exact quarter turns: 0 -> (x, y), 1 -> (-y, x), 2 -> (-x, -y), 3 -> (y, -x)
   int quarter = -1;
   for (int q = 0; q <= 4; ++q) {
      if (std::fabs (deg - 90.0 * q) < 1e-9) {
         quarter = q % 4;
         break;
      }
   }

   const double rad = deg * 3.14159265358979323846 / 180.0;
   const double c = std::cos (rad), s = std::sin (rad);

   auto rot = [&] (const Point &p) -> Point {
      switch (quarter) {
         case 0:
            return p;
         case 1:
            return Point {-p.y, p.x};
         case 2:
            return Point {-p.x, -p.y};
         case 3:
            return Point {p.y, -p.x};
         default:
            break;
      }
      const double x = static_cast<double> (p.x), y = static_cast<double> (p.y);
      return Point {static_cast<i64> (std::llround (x * c - y * s)), static_cast<i64> (std::llround (x * s + y * c))};
   };

   Polygon dst;
   dst.outer.reserve (src.outer.size ());
   for (const auto &p : src.outer) {
      dst.outer.push_back (rot (p));
   }
   dst.holes.reserve (src.holes.size ());
   for (const auto &h : src.holes) {
      Ring hh;
      hh.reserve (h.size ());
      for (const auto &p : h) {
         hh.push_back (rot (p));
      }
      dst.holes.push_back (std::move (hh));
   }
   return dst;
}

namespace
{
/// Oriented solid region for Clipper: positive outer ring, negative holes.
Clipper2Lib::Paths64 solidPaths (const Polygon &p)
{
   using namespace Clipper2Lib;
   const auto conv = [] (const Ring &r, bool positive) {
      Path64 path;
      path.reserve (r.size ());
      for (const auto &q : r) {
         path.emplace_back (q.x, q.y);
      }
      if (path.size () > 1 && path.front () == path.back ()) {
         path.pop_back ();
      }
      if ((Area (path) > 0.0) != positive) {
         std::reverse (path.begin (), path.end ());
      }
      return path;
   };
   Paths64 out;
   if (p.outer.size () < 3) {
      return out;
   }
   out.push_back (conv (p.outer, true));
   for (const auto &h : p.holes) {
      if (h.size () >= 3) {
         out.push_back (conv (h, false));
      }
   }
   return out;
}
} // namespace

long double Geometry::overlapArea (const Polygon &a, const Polygon &b)
{
   using namespace Clipper2Lib;
   const Paths64 pa = solidPaths (a), pb = solidPaths (b);
   if (pa.empty () || pb.empty ()) {
      return 0.0L;
   }
   const Paths64 shared = Intersect (pa, pb, FillRule::NonZero);
   long double total = 0.0L;
   for (const auto &path : shared) {
      total += static_cast<long double> (Area (path));
   }
   return total > 0.0L ? total : 0.0L;
}

/**
 * @brief Internal structure used for Clipper2 data conversion.
 */
struct Geometry::ClipperData {
   Clipper2Lib::Paths64 outers;
   Clipper2Lib::Paths64 holes;
};

/**
 * @brief Converts a Polygon into a Clipper2-compatible representation.
 */
Geometry::ClipperData Geometry::toClipper (const Polygon &p)
{
   ClipperData cd;

   // Convert outer boundary
   Clipper2Lib::Path64 outer;
   outer.reserve (static_cast<int> (p.outer.size ()));
   for (auto &q : p.outer) {
      outer.emplace_back (q.x, q.y);
   }
   cd.outers.push_back (std::move (outer));

   // Convert holes
   for (auto &h : p.holes) {
      Clipper2Lib::Path64 hole;
      hole.reserve (static_cast<int> (h.size ()));
      for (auto &q : h) {
         hole.emplace_back (q.x, q.y);
      }
      cd.holes.push_back (std::move (hole));
   }

   return cd;
}

/**
 * @brief Converts Clipper2 data back into a Polygon.
 *
 * @details Restores both outer boundaries and holes, then normalizes
 * the polygon orientation before returning it.
 */
Polygon Geometry::fromClipper (const ClipperData &cd)
{
   Polygon p;

   // Restore outer boundary
   if (!cd.outers.empty ()) {
      const auto &outer = cd.outers.front ();
      p.outer.reserve (static_cast<int> (outer.size ()));
      for (auto &v : outer) {
         p.outer.push_back (Point {v.x, v.y});
      }
   }

   // Restore holes
   for (auto &hole : cd.holes) {
      std::vector<Point> hh;
      hh.reserve (static_cast<int> (hole.size ()));
      for (auto &v : hole) {
         hh.push_back (Point {v.x, v.y});
      }
      p.holes.push_back (std::move (hh));
   }

   normalize (p);

   return p;
}

/**
 * @brief Tests whether a point lies inside a polygon (ray casting method).
 *
 * The test is first applied to the outer contour, then all holes are checked.
 * If the point lies inside any hole, the result is `false`.
 */
bool Geometry::contains (const Polygon &poly, const Point &p)
{
   bool inside = false;
   const auto &pts = poly.outer;
   const size_t n = pts.size ();

   if (n < 3) {
      return false;
   }

   // Ray-casting test for the outer polygon
   for (size_t i = 0, j = n - 1; i < n; j = i++) {
      const auto &pi = pts[i];
      const auto &pj = pts[j];
      bool intersect = ((pi.y > p.y) != (pj.y > p.y)) &&
                       (p.x < (pj.x - pi.x) * (p.y - pi.y) / double (pj.y - pi.y) + pi.x);
      if (intersect) {
         inside = !inside;
      }
   }

   // Subtract holes: if the point lies within any hole, it's not inside
   if (inside && !poly.holes.empty ()) {
      for (const auto &h : poly.holes) {
         bool inHole = false;
         const size_t hn = h.size ();
         for (size_t i = 0, j = hn - 1; i < hn; j = i++) {
            const auto &pi = h[i];
            const auto &pj = h[j];
            bool intersect = ((pi.y > p.y) != (pj.y > p.y)) &&
                             (p.x < (pj.x - pi.x) * (p.y - pi.y) / double (pj.y - pi.y) + pi.x);
            if (intersect) {
               inHole = !inHole;
            }
         }
         if (inHole) {
            return false;
         }
      }
   }

   return inside;
}

} // namespace nestalis