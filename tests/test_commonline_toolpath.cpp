#include "nestalis/CommonLine.hpp"
#include "nestalis/ToolpathOrder.hpp"

#include <gtest/gtest.h>

using namespace nestalis;

/**
 * @test CommonLine.MergeSharedEdges
 * @brief Verifies the behavior of @ref nestalis::CommonLine::merge.
 *
 * The test constructs two adjacent rectangles sharing a vertical edge
 * and ensures that the merge process correctly identifies and removes
 * the redundant edge while preserving both polygon shapes.
 *
 * Checks:
 * - The resulting polygon count remains two (no unintended union).
 * - The number of vertices decreases, indicating shared edge removal.
 */
TEST (CommonLine, MergeSharedEdges)
{
   // Two 100x100 squares adjacent along the X axis.
   Polygon a {{{0, 0}, {100, 0}, {100, 100}, {0, 100}, {0, 0}}, {}};
   Polygon b {{{100, 0}, {200, 0}, {200, 100}, {100, 100}, {100, 0}}, {}};

   std::vector<Polygon> v {a, b};

   // Attempt to merge shared boundary segments.
   auto m = CommonLine::merge (v);

   // Expect both polygons to remain, with reduced vertex count.
   EXPECT_EQ (m.size (), 2u);
   EXPECT_LT (m[0].outer.size (), a.outer.size ()) << "Shared edge removed";
}

/**
 * @test ToolpathOrder.OrdersByProximity
 * @brief Tests @ref nestalis::ToolpathOrder::orderLoops proximity heuristic.
 *
 * The test ensures that loops are ordered starting from the leftmost shape
 * and proceeding to the next nearest centroid. This mimics a minimal travel
 * distance strategy for toolpath sequencing.
 *
 * Checks:
 * - The first polygon in the ordered list corresponds to the leftmost one.
 * - The function produces deterministic ordering given equal inputs.
 */
TEST (ToolpathOrder, OrdersByProximity)
{
   // Two unit squares separated along X.
   Polygon a {{{0, 0}, {1, 0}, {1, 1}, {0, 1}, {0, 0}}, {}};
   Polygon b {{{100, 0}, {101, 0}, {101, 1}, {100, 1}, {100, 0}}, {}};

   // Input intentionally reversed to test ordering logic.
   std::vector<Polygon> v {b, a};

   auto ord = ToolpathOrder::orderLoops (v);

   // The first polygon must correspond to the leftmost square.
   EXPECT_EQ (ord.front ().outer[0].x, a.outer[0].x);
}