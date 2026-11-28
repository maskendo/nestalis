#include "nestalis/Geometry.hpp"

#include <gtest/gtest.h>

using namespace nestalis;

/**
 * @test Verifies the signed area and orientation detection for simple polygons.
 * @details
 * - Confirms that a counter-clockwise (CCW) polygon has a positive area.
 * - Confirms that reversing vertex order (CW) produces a negative area.
 * @note This test validates both `Geometry::signedArea()` and `Geometry::orientation()`.
 */
TEST (Geometry, SignedAreaAndOrientation)
{
   std::vector<Point> ccw {{0, 0}, {10, 0}, {10, 10}, {0, 10}};
   auto A = Geometry::signedArea (ccw);
   EXPECT_GT (A, 0.0L);
   EXPECT_EQ (Geometry::orientation (ccw), Orientation::CCW);

   std::reverse (ccw.begin (), ccw.end ());
   EXPECT_LT (Geometry::signedArea (ccw), 0.0L);
   EXPECT_EQ (Geometry::orientation (ccw), Orientation::CW);
}

/**
 * @test Tests computation of the bounding box for a general polygon.
 * @details
 * Ensures `Geometry::boundingBox()` correctly identifies min/max coordinates
 * for arbitrary vertex sets, including negative coordinates.
 */
TEST (Geometry, BoundingBox)
{
   std::vector<Point> poly {{-5, 2}, {3, 10}, {7, -1}};
   auto b = Geometry::boundingBox (poly);
   EXPECT_EQ (b.min_x, -5);
   EXPECT_EQ (b.max_x, 7);
   EXPECT_EQ (b.min_y, -1);
   EXPECT_EQ (b.max_y, 10);
}

/**
 * @test Verifies total polygon area calculation when holes are present.
 * @details
 * - Outer square area = 400
 * - Inner hole area = 100
 * - Expected total area = 300
 * Confirms correct subtraction of hole regions in `Geometry::area()`.
 * @note Uses fixed integer coordinates to simplify area comparison.
 */
TEST (Geometry, PolygonAreaWithHoles)
{
   Polygon p;
   p.outer = {{0, 0}, {20, 0}, {20, 20}, {0, 20}}; // 400
   p.holes.push_back ({{5, 5}, {15, 5}, {15, 15}, {5, 15}}); // 100
   auto A = Geometry::area (p);
   EXPECT_DOUBLE_EQ (static_cast<double> (A), 300.0);
}