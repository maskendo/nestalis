#include "nestalis/Config.hpp"
#include "nestalis/PartCheck.hpp"

#include <gtest/gtest.h>

#include <algorithm>

using namespace nestalis;

namespace
{
const double S = static_cast<double> (Config::SCALE);

/// Points in mm, as a ring.
Ring ring (std::initializer_list<std::pair<double, double>> points)
{
   Ring r;
   for (const auto &p : points) {
      r.push_back (Point {static_cast<i64> (p.first * S), static_cast<i64> (p.second * S)});
   }
   return r;
}

Ring rect (double x, double y, double w, double h)
{
   return ring ({{x, y}, {x + w, y}, {x + w, y + h}, {x, y + h}});
}

Part plate (double w, double h)
{
   Part p;
   p.id = "plate";
   p.shape.outer = rect (0, 0, w, h);
   return p;
}

const PartIssue *find (const std::vector<PartIssue> &issues, PartIssue::Kind kind)
{
   const auto it = std::find_if (issues.begin (), issues.end (), [kind] (const PartIssue &i) { return i.kind == kind; });
   return it == issues.end () ? nullptr : &*it;
}

PartCheckParams params ()
{
   PartCheckParams p;
   p.thickness = 2.0;
   p.kerf = 0.2;
   p.sheetWidth = 1000.0;
   p.sheetHeight = 600.0;
   return p;
}
} // namespace

TEST (PartCheck, AGoodPartHasNothingToSay)
{
   Part p = plate (100, 50);
   p.shape.holes.push_back (rect (20, 20, 10, 10));
   EXPECT_TRUE (checkPart (p, params ()).empty ());
   EXPECT_EQ (worstSeverity (checkPart (p, params ())), -1);
}

TEST (PartCheck, HolesSmallerThanTheThickness)
{
   Part p = plate (100, 50);
   p.shape.holes.push_back (rect (20, 20, 1.5, 1.5));
   p.shape.holes.push_back (rect (40, 20, 1.0, 1.0));
   p.shape.holes.push_back (rect (60, 20, 8, 8)); // fine
   const auto issues = checkPart (p, params ());
   const PartIssue *small = find (issues, PartIssue::SmallHoles);
   ASSERT_NE (small, nullptr);
   EXPECT_EQ (small->count, 2);
   EXPECT_NEAR (small->size, 1.0, 1e-6);
   EXPECT_EQ (small->severity, PartIssue::Warning);
   // smaller than the beam: it cannot be cut at all
   p.shape.holes.push_back (rect (80, 20, 0.1, 0.1));
   const auto again = checkPart (p, params ());
   const PartIssue *tiny = find (again, PartIssue::SmallHoles);
   ASSERT_NE (tiny, nullptr);
   EXPECT_EQ (tiny->severity, PartIssue::Error);
}

TEST (PartCheck, ThinWebBetweenTwoHoles)
{
   Part p = plate (100, 50);
   p.shape.holes.push_back (rect (20, 10, 20, 30));
   p.shape.holes.push_back (rect (41, 10, 20, 30)); // 1 mm of material between them
   const auto issues = checkPart (p, params ());
   const PartIssue *web = find (issues, PartIssue::ThinWebs);
   ASSERT_NE (web, nullptr);
   EXPECT_EQ (web->count, 1);
   ASSERT_EQ (web->areas.size (), 1u);
   // where: between x = 40 and 41
   i64 lo = web->areas[0][0].x, hi = lo;
   for (const Point &q : web->areas[0]) {
      lo = std::min (lo, q.x);
      hi = std::max (hi, q.x);
   }
   EXPECT_GE (lo, static_cast<i64> (39.5 * S));
   EXPECT_LE (hi, static_cast<i64> (41.5 * S));
   // 3 mm apart: fine
   p.shape.holes[1] = rect (43, 10, 20, 30);
   EXPECT_EQ (find (checkPart (p, params ()), PartIssue::ThinWebs), nullptr);
}

TEST (PartCheck, NarrowSlotAndNotch)
{
   Part p = plate (100, 50);
   // a square hole with a 1 mm slot coming out of it
   p.shape.holes.push_back (ring ({{20, 20}, {40, 20}, {40, 29.5}, {55, 29.5}, {55, 30.5}, {40, 30.5}, {40, 40}, {20, 40}}));
   // a 1 mm notch 15 mm deep into the outline
   p.shape.outer = ring ({{0, 0}, {70, 0}, {70, 15}, {71, 15}, {71, 0}, {100, 0}, {100, 50}, {0, 50}});
   const auto issues = checkPart (p, params ());
   const PartIssue *slot = find (issues, PartIssue::NarrowSlots);
   ASSERT_NE (slot, nullptr);
   EXPECT_EQ (slot->count, 1);
   const PartIssue *notch = find (issues, PartIssue::NarrowNotches);
   ASSERT_NE (notch, nullptr);
   EXPECT_EQ (notch->count, 1);
   EXPECT_EQ (find (issues, PartIssue::SmallHoles), nullptr);
}

TEST (PartCheck, ThinnerThanTheBeam)
{
   Part p = plate (100, 50);
   p.shape.holes.push_back (rect (20, 10, 20, 30));
   p.shape.holes.push_back (rect (40.1, 10, 20, 30)); // 0.1 mm: less than the 0.2 mm kerf
   const auto issues = checkPart (p, params ());
   const PartIssue *kerf = find (issues, PartIssue::BelowKerf);
   ASSERT_NE (kerf, nullptr);
   EXPECT_EQ (kerf->severity, PartIssue::Error);
   EXPECT_EQ (issues.front ().severity, PartIssue::Error); // the worst first
   EXPECT_EQ (worstSeverity (issues), static_cast<int> (PartIssue::Error));
}

TEST (PartCheck, BiggerThanTheSheetInEveryTurn)
{
   PartCheckParams pc = params ();
   EXPECT_NE (find (checkPart (plate (1200, 100), pc), PartIssue::TooBig), nullptr);
   // 500 × 800 fits turned
   EXPECT_EQ (find (checkPart (plate (500, 800), pc), PartIssue::TooBig), nullptr);
   pc.rotations = {0.0};
   EXPECT_NE (find (checkPart (plate (500, 800), pc), PartIssue::TooBig), nullptr);
   pc.sheetWidth = 0.0; // no sheet: not checked
   EXPECT_EQ (find (checkPart (plate (5000, 8000), pc), PartIssue::TooBig), nullptr);
}

TEST (PartCheck, SmallPartsMayFallBetweenTheSlats)
{
   const auto issues = checkPart (plate (12, 8), params ());
   const PartIssue *small = find (issues, PartIssue::SmallPart);
   ASSERT_NE (small, nullptr);
   EXPECT_EQ (small->severity, PartIssue::Info);
   EXPECT_NEAR (small->size, 12.0, 1e-6);
}

TEST (PartCheck, SquareCornersAreNotThinWebs)
{
   // An L with square corners, inside and outside: nothing narrow.
   Part p;
   p.shape.outer = ring ({{0, 0}, {60, 0}, {60, 20}, {20, 20}, {20, 60}, {0, 60}});
   EXPECT_TRUE (checkPart (p, params ()).empty ());
}
