#include "nestalis/Config.hpp"
#include "nestalis/PartCheck.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>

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

TEST (PartCheck, RoundPartsAndPlainCornersAreFine)
{
   // A washer: two circles of 96 sides. The rounding leaves hair-thin slivers along them, which
   // are not material thinner than the beam.
   Part washer;
   for (int k = 0; k < 96; ++k) {
      const double a = 2.0 * 3.14159265358979 * k / 96;
      washer.shape.outer.push_back (Point {static_cast<i64> ((50 + 40 * std::cos (a)) * S), static_cast<i64> ((50 + 40 * std::sin (a)) * S)});
   }
   Ring hole;
   for (int k = 95; k >= 0; --k) {
      const double a = 2.0 * 3.14159265358979 * k / 96;
      hole.push_back (Point {static_cast<i64> ((50 + 20 * std::cos (a)) * S), static_cast<i64> ((50 + 20 * std::sin (a)) * S)});
   }
   washer.shape.holes.push_back (hole);
   EXPECT_TRUE (checkPart (washer, params ()).empty ());
   // A triangle and a five-pointed star: their tips are corners, not thin webs.
   Part triangle;
   triangle.shape.outer = ring ({{0, 0}, {100, 0}, {50, 86.6}});
   EXPECT_TRUE (checkPart (triangle, params ()).empty ());
   Part star;
   for (int k = 0; k < 10; ++k) {
      const double a = 3.14159265358979 / 2 + 3.14159265358979 * k / 5, rr = k % 2 == 0 ? 50.0 : 22.0;
      star.shape.outer.push_back (Point {static_cast<i64> ((60 + rr * std::cos (a)) * S), static_cast<i64> ((60 - rr * std::sin (a)) * S)});
   }
   EXPECT_TRUE (checkPart (star, params ()).empty ());
   // A long needle (a 6° spike) is worth a look.
   Part needle;
   needle.shape.outer = ring ({{0, 0}, {40, 0}, {40, 30}, {200, 15}});
   const auto issues = checkPart (needle, params ());
   EXPECT_NE (find (issues, PartIssue::ThinWebs), nullptr);
}

TEST (PartCheck, WhatThePressBrakeFindsHard)
{
   PartCheckParams params;
   params.thickness = 2.0; // holes 2t + r = 6 mm from a bend; flanges of 4t = 8 mm
   params.smallPart = 0.0;
   Part p = plate (120, 80);
   p.marks.push_back (ring ({{60, 0}, {60, 80}}));
   p.bendAngles.push_back (90.0);
   p.marks.push_back (ring ({{116, 0}, {116, 80}})); // a 4 mm flange
   p.bendAngles.push_back (-90.0);
   p.shape.holes.push_back (rect (63, 20, 8, 8)); // 3 mm from the first line
   p.shape.holes.push_back (rect (55, 50, 10, 10)); // across it
   const auto issues = checkPart (p, params);
   const PartIssue *near = find (issues, PartIssue::HoleNearBend);
   const PartIssue *through = find (issues, PartIssue::BendThroughHole);
   const PartIssue *flange = find (issues, PartIssue::ShortFlange);
   ASSERT_NE (near, nullptr);
   ASSERT_NE (through, nullptr);
   ASSERT_NE (flange, nullptr);
   EXPECT_EQ (near->count, 1);
   EXPECT_NEAR (near->size, 3.0, 1e-6);
   EXPECT_EQ (through->severity, PartIssue::Warning);
   EXPECT_EQ (flange->count, 1);
   EXPECT_FALSE (flange->areas.empty ());
   EXPECT_EQ (find (issues, PartIssue::BendsCross), nullptr);
   // Only marked: no bends to check. And the check can be left out.
   Part marked = p;
   marked.bendAngles = {0.0, 0.0};
   EXPECT_EQ (find (checkPart (marked, params), PartIssue::HoleNearBend), nullptr);
   params.bends = false;
   EXPECT_EQ (find (checkPart (p, params), PartIssue::ShortFlange), nullptr);
   // Crossing lines are an error.
   params.bends = true;
   Part cross = plate (100, 100);
   cross.marks = {ring ({{50, 0}, {50, 100}}), ring ({{0, 50}, {100, 50}})};
   cross.bendAngles = {90.0, 90.0};
   const auto crossing = checkPart (cross, params);
   ASSERT_FALSE (crossing.empty ());
   EXPECT_EQ (crossing.front ().kind, PartIssue::BendsCross);
   EXPECT_EQ (worstSeverity (crossing), PartIssue::Error);
}

TEST (PartCheck, BendsTooLongOrTooHeavyForThePressBrake)
{
   PartCheckParams params;
   params.thickness = 3.0;
   params.smallPart = 0.0;
   Part p = plate (200, 1500);
   p.marks.push_back (ring ({{100, 0}, {100, 1500}}));
   p.bendAngles.push_back (90.0);
   EXPECT_EQ (find (checkPart (p, params), PartIssue::BendTooLong), nullptr); // no press brake given
   params.usePress = true;
   params.press.length = 1250.0;
   params.press.maxForce = 30.0; // 1.5 m of 3 mm over a V18: about 54 t
   const auto issues = checkPart (p, params);
   const PartIssue *longer = find (issues, PartIssue::BendTooLong);
   const PartIssue *heavier = find (issues, PartIssue::BendTooHeavy);
   ASSERT_NE (longer, nullptr);
   ASSERT_NE (heavier, nullptr);
   EXPECT_NEAR (longer->size, 1500.0, 1e-6);
   EXPECT_NEAR (heavier->size, bendForce (1500.0, 3.0, 18.0, 420.0), 1e-6);
   EXPECT_EQ (heavier->severity, PartIssue::Error);
   params.press.length = 2000.0;
   params.press.maxForce = 100.0;
   EXPECT_TRUE (checkPart (p, params).empty ());
}
