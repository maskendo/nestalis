#pragma once
#include <cstdint>
#include <vector>

namespace nestalis
{

/**
 * @brief 64-bit signed integer type alias.
 *
 * Used for internal fixed-point or scaled integer coordinates.
 * See ::nestalis::Config::SCALE for details on unit scaling.
 */
using i64 = std::int64_t;

/**
 * @brief Represents a 2D point in internal scaled integer coordinates.
 *
 * Coordinates are expressed in integer units derived from the
 * fixed scaling factor defined in Config::SCALE.
 */
struct Point {
   /**
    * @brief X-coordinate (scaled integer).
    */
   i64 x {};

   /**
    * @brief Y-coordinate (scaled integer).
    */
   i64 y {};

   /**
    * @brief Equality operator.
    *
    * Compares two points for equality by checking whether both
    * coordinates (x and y) are identical.
    *
    * @param other The point to compare with.
    * @return true if both points have identical coordinates.
    * @return false otherwise.
    */
   bool operator== (const Point &other) const noexcept { return x == other.x && y == other.y; }

   /**
    * @brief Inequality operator.
    *
    * Returns the opposite of operator==().
    *
    * @param other The point to compare with.
    * @return true if any coordinate differs.
    * @return false if both coordinates are equal.
    */
   bool operator!= (const Point &other) const noexcept { return !(*this == other); }
};

using Ring = std::vector<Point>;

/**
 * @brief Axis-aligned bounding box.
 *
 * Defined by minimum and maximum coordinates along X and Y axes.
 * Typically computed via Geometry::boundingBox().
 */
struct Box {
   /**
    * @brief Minimum X coordinate.
    */
   i64 min_x {};

   /**
    * @brief Minimum Y coordinate.
    */
   i64 min_y {};

   /**
    * @brief Maximum X coordinate.
    */
   i64 max_x {};

   /**
    * @brief Maximum Y coordinate.
    */
   i64 max_y {};
};

} // namespace nestalis