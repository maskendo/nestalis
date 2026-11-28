#include "nestalis/Config.hpp"
#include "nestalis/Geometry.hpp"
#include "nestalis/Outline.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>

using namespace nestalis;

namespace
{
const i64 k = Config::SCALE;

Ring square (i64 x, i64 y, i64 s, bool clockwise = false)
{
   Ring r {{x, y}, {x + s, y}, {x + s, y + s}, {x, y + s}};
   if (clockwise) {
      std::reverse (r.begin (), r.end ());
   }
   return r;
}
} // namespace

TEST (Outline, AnOWithADotIsTwoRegions)
{
   // outer 100, hole 60 (opposite orientation, as fonts draw them), dot 20 in the hole
   const auto regions = Outline::regions ({square (0, 0, 100 * k), square (20 * k, 20 * k, 60 * k, true), square (40 * k, 40 * k, 20 * k)});
   ASSERT_EQ (regions.size (), 2u);
   size_t withHole = regions[0].holes.size () == 1 ? 0 : 1;
   EXPECT_EQ (regions[withHole].holes.size (), 1u);
   EXPECT_TRUE (regions[1 - withHole].holes.empty ());
   EXPECT_NEAR (static_cast<double> (Geometry::area (regions[withHole])), (100.0 * 100 - 60.0 * 60) * k * k, 1.0 * k * k);
}

TEST (Outline, OverlappingContoursAreJoinedWithNonZero)
{
   const auto joined = Outline::regions ({square (0, 0, 10 * k), square (5 * k, 0, 10 * k)});
   ASSERT_EQ (joined.size (), 1u);
   EXPECT_NEAR (static_cast<double> (Geometry::area (joined[0])), 150.0 * k * k, 1.0 * k * k);
   OutlineOptions evenOdd;
   evenOdd.nonZero = false;
   EXPECT_EQ (Outline::regions ({square (0, 0, 10 * k), square (5 * k, 0, 10 * k)}, evenOdd).size (), 2u); // the overlap flips to empty
}

TEST (Outline, SpecksAreDroppedAndIdenticalRegionsMerged)
{
   OutlineOptions options;
   options.minArea = 4.0 * k * k;
   const auto regions = Outline::regions ({square (0, 0, 10 * k), square (50 * k, 0, 10 * k), square (100 * k, 0, 1 * k)}, options);
   ASSERT_EQ (regions.size (), 2u);
   const auto parts = Outline::toParts (regions, {"A", "A"}, "x");
   ASSERT_EQ (parts.size (), 1u);
   EXPECT_EQ (parts[0].copies, 2);
   EXPECT_EQ (parts[0].id, "A");
   const Box b = Geometry::boundingBox (parts[0].shape.outer);
   EXPECT_EQ (b.min_x, 0);
   EXPECT_EQ (b.min_y, 0);
   // different names stay apart, and names are unique
   const auto apart = Outline::toParts ({regions[0], regions[1], regions[0]}, {"A", "B", ""}, "A");
   ASSERT_EQ (apart.size (), 2u);
   EXPECT_EQ (apart[0].id, "A");
   EXPECT_EQ (apart[0].copies, 2); // the unnamed one is called "A" too: merged
   EXPECT_EQ (apart[1].id, "B");
}

TEST (Outline, SimplifyRemovesStaircases)
{
   // A diagonal edge drawn as 1-unit stairs (like a traced bitmap).
   Ring stairs {{0, 0}};
   for (int i = 1; i <= 50; ++i) {
      stairs.push_back ({i * 100, (i - 1) * 100});
      stairs.push_back ({i * 100, i * 100});
   }
   stairs.push_back ({0, 5000});
   OutlineOptions options;
   options.simplify = 150.0;
   const auto regions = Outline::regions ({stairs}, options);
   ASSERT_EQ (regions.size (), 1u);
   EXPECT_LE (regions[0].outer.size (), 6u);
}

TEST (Outline, SmoothingRoundsATracedCircle)
{
   // A pixel staircase of a circle of radius 50 pixels (100 units a pixel), as a bitmap gives it.
   std::vector<Ring> rows;
   for (int y = -50; y < 50; ++y) {
      const double yc = y + 0.5;
      const int half = static_cast<int> (std::floor (std::sqrt (2500.0 - yc * yc) + 0.5));
      rows.push_back (Ring {{-half * 100, y * 100}, {half * 100, y * 100}, {half * 100, (y + 1) * 100}, {-half * 100, (y + 1) * 100}});
   }
   OutlineOptions options;
   options.smooth = 2;
   options.smoothReach = 100.0;
   options.simplify = 60.0;
   const auto regions = Outline::regions (rows, options);
   ASSERT_EQ (regions.size (), 1u);
   double worst = 0.0;
   for (const Point &p : regions[0].outer) {
      worst = std::max (worst, std::abs (std::hypot (static_cast<double> (p.x), static_cast<double> (p.y)) / 100.0 - 50.0));
   }
   EXPECT_LT (worst, 1.0); // within a pixel of the true circle everywhere
}

TEST (Outline, SmoothingKeepsRealCornersSharp)
{
   OutlineOptions options;
   options.smooth = 2;
   options.smoothReach = 100.0; // one pixel
   options.simplify = 30.0;
   const auto regions = Outline::regions ({square (0, 0, 30000)}, options);
   ASSERT_EQ (regions.size (), 1u);
   // A 300-pixel square keeps its size, and loses no more than the simplification allows
   // (tolerance times perimeter); a quarter of each edge would have made it an octagon.
   const Box b = Geometry::boundingBox (regions[0].outer);
   EXPECT_EQ (b.min_x, 0);
   EXPECT_EQ (b.max_x, 30000);
   EXPECT_EQ (b.min_y, 0);
   EXPECT_EQ (b.max_y, 30000);
   EXPECT_GT (static_cast<double> (Geometry::area (regions[0])), 30000.0 * 30000.0 - 4 * 30000.0 * 30.0);
}

TEST (Outline, SimplifyingKeepsEveryRealCorner)
{
   OutlineOptions options;
   options.simplify = 0.01 * k;
   for (const Ring &r : {square (0, 0, 100 * k), Ring {{0, 0}, {100 * k, 0}, {100 * k, 50 * k}, {0, 50 * k}},
                         Ring {{0, 0}, {50 * k, 0}, {50 * k, 10 * k}, {10 * k, 10 * k}, {10 * k, 40 * k}, {0, 40 * k}}}) {
      const auto regions = Outline::regions ({r}, options);
      ASSERT_EQ (regions.size (), 1u);
      EXPECT_EQ (regions[0].outer.size (), r.size ());
      EXPECT_NEAR (static_cast<double> (Geometry::area (regions[0])), std::abs (static_cast<double> (Geometry::signedArea (r))), 1.0);
   }
}
