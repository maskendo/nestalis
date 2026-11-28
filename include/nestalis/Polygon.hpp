#pragma once
#include "Export.hpp"
#include "Types.hpp"

#include <vector>

namespace nestalis
{

/**
 * @brief Represents a polygon with optional holes.
 *
 * The polygon is defined by:
 * - A single outer contour (`outer`), typically counterclockwise (CCW).
 * - Zero or more inner contours (`holes`), each represented as a ring of points.
 */
#if defined(_MSC_VER)
#pragma warning(push)
#pragma warning(disable : 4251)
#endif

struct NESTALIS_API Polygon {
   /**
    * @brief Outer boundary of the polygon.
    *
    * Must be a closed ring (first and last points may or may not be repeated).
    */
   Ring outer;

   /**
    * @brief Collection of holes inside the polygon.
    *
    * Each hole is defined as a closed ring of points.
    */
   std::vector<Ring> holes;

   bool IsPolygonEmpty () const { return IsRingEmpty (outer); }

private:
   bool IsRingEmpty (const Ring &r) const
   {
      // It needs at least 3 points
      if (r.size () < 3) {
         return true;
      }

      // Count distinct points, ignoring a repeated last point
      size_t n = r.size ();
      size_t end = n;

      // If the ring is closed (first and last points equal), ignore the last one
      if (r.front () == r.back ()) {
         end = n - 1;
         if (end < 3) {
            return true; // e.g. [A, B, A]
         }
      }

      // Count distinct points
      size_t countDistinct = 0;
      for (size_t i = 0; i < end; ++i) {
         if (i == 0 || r[i] != r[i - 1]) {
            ++countDistinct;
         }
      }

      return countDistinct < 3;
   }
};

#if defined(_MSC_VER)
#pragma warning(pop)
#endif

} // namespace nestalis