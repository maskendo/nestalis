#pragma once
#include "Export.hpp"
#include "Polygon.hpp"
#include "Types.hpp"

namespace nestalis
{

/**
 * @brief Polygon orientation states.
 *
 * Represents the winding direction of a polygonal contour:
 * - `CW` — Clockwise
 * - `CCW` — Counterclockwise
 * - `COLINEAR` — All points are colinear
 */
enum class Orientation
{
   CW, ///< Clockwise
   CCW, ///< Counterclockwise
   COLINEAR ///< All points are colinear
};

/**
 * @brief Collection of geometric utility functions.
 *
 * Provides polygon-related operations such as:
 * - Signed and unsigned area computation
 * - Orientation and containment tests
 * - Bounding box extraction
 * - Conversion utilities for external geometry libraries
 */
struct NESTALIS_API Geometry {

   /**
    * @brief Computes the signed area of a polygonal contour.
    *
    * The sign indicates the winding direction:
    * - Positive if the polygon is counterclockwise (CCW)
    * - Negative if clockwise (CW)
    *
    * @param poly Polygon vertices (outer boundary).
    * @return Signed area in long double precision.
    */
   static long double signedArea (const std::vector<Point> &poly);

   /**
    * @brief Computes the signed area using double precision.
    *
    * Convenience alias of ::signedArea() with a `double` return type.
    *
    * @param poly Polygon vertices.
    * @return Signed area as a double.
    */
   static double signedAreaAsDouble (const std::vector<Point> &poly);

   /**
    * @brief Computes the total area of a polygon (outer - sum(holes)).
    *
    * Always returns a non-negative value regardless of orientation.
    *
    * @param p Polygon (may contain holes).
    * @return Total area as a long double.
    */
   static long double area (const Polygon &p);

   /**
    * @brief Determines the orientation of a polygonal contour.
    *
    * @param poly Polygon vertices.
    * @return Orientation::CW, Orientation::CCW, or Orientation::COLINEAR.
    */
   static Orientation orientation (const std::vector<Point> &poly);

   /**
    * @brief Computes the axis-aligned bounding box of a polygon.
    *
    * @param poly Polygon vertices.
    * @return Bounding box enclosing the polygon.
    */
   static Box boundingBox (const std::vector<Point> &poly);

   /**
    * @brief Normalizes polygon orientation.
    *
    * Ensures:
    * - Outer boundaries are counterclockwise (CCW)
    * - Holes are clockwise (CW)
    *
    * @param p Polygon to normalize (modified in place).
    */
   static void normalize (Polygon &p);

   /**
    * @brief Point-in-polygon test using the ray casting method.
    *
    * @param poly Polygon to test against.
    * @param p Point to test.
    * @return `true` if the point lies inside the polygon, otherwise `false`.
    */
   static bool contains (const Polygon &poly, const Point &p);

   /**
    * @brief Checks if a polygon is convex (only outer ring).
    *
    * @param poly Polygon to test.
    * @return `true` if convex, otherwise `false`.
    */
   static bool isConvex (const std::vector<Point> &poly);

   /**
    * @brief Checks if a point lies within a polygonal contour.
    *
    * Uses ray casting (even-odd rule) for 2D inclusion.
    *
    * @param pt The point to test.
    * @param polygon The polygon contour (must be closed).
    * @return true if point lies inside.
    */
   static bool pointInPolygon (const Point &pt, const std::vector<Point> &polygon);

   /**
    * @brief Translates a polygon (outer and holes) by an integer offset.
    *
    * Adds (dx, dy) to every vertex in the outer contour and all holes.
    *
    * @param src Source polygon.
    * @param dx  X offset to add.
    * @param dy  Y offset to add.
    * @return A new polygon translated by (dx, dy).
    */
   static Polygon translatePoly (const Polygon &src, int64_t dx, int64_t dy);

   /**
    * @brief Rotate a polygon (outer + holes) around the coordinate origin.
    *
    * Multiples of 90 degrees are exact (pure integer arithmetic); any other angle is
    * rounded to the nearest internal unit.
    *
    * @param src     Source polygon.
    * @param degrees Rotation angle in degrees (positive = from +X towards +Y).
    * @return Rotated polygon.
    */
   static Polygon rotatePoly (const Polygon &src, double degrees);

   /**
    * @brief Area shared by the interiors of two polygons (holes respected), in internal units^2.
    *
    * Zero when they only touch. Rings may be open or closed and in any orientation.
    */
   static long double overlapArea (const Polygon &a, const Polygon &b);

   // --- Conversion utilities ---

   /**
    * @brief Opaque structure used for Clipper2 library data exchange.
    *
    * Defined in the implementation file to avoid exposing Clipper2 headers
    * in the public API.
    */
   struct ClipperData;

   /**
    * @brief Converts a Nestalis polygon into Clipper2-compatible data.
    *
    * @param p Polygon to convert.
    * @return A ClipperData structure representing the polygon.
    */
   static ClipperData toClipper (const Polygon &p);

   /**
    * @brief Converts Clipper2 data back into a Nestalis polygon.
    *
    * @param cd ClipperData to convert.
    * @return A Polygon reconstructed from the Clipper data.
    */
   static Polygon fromClipper (const ClipperData &cd);
};

} // namespace nestalis