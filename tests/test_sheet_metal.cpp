#include "nestalis/Config.hpp"
#include "nestalis/Geometry.hpp"
#include "nestalis/Model3D.hpp"
#include "nestalis/SheetMetal.hpp"

#include <gtest/gtest.h>

#include <cmath>

using namespace nestalis;

namespace
{
const std::int64_t S = Config::SCALE;

Ring rect (double x, double y, double w, double h)
{
   auto u = [] (double v) { return static_cast<std::int64_t> (std::llround (v * S)); };
   return {{u (x), u (y)}, {u (x + w), u (y)}, {u (x + w), u (y + h)}, {u (x), u (y + h)}, {u (x), u (y)}};
}

Ring line (double x0, double y0, double x1, double y1)
{
   auto u = [] (double v) { return static_cast<std::int64_t> (std::llround (v * S)); };
   return {{u (x0), u (y0)}, {u (x1), u (y1)}};
}

// The flat pattern folded (Model3D), as a box: what the press brake would give.
Box3 folded (const FlatPattern &f, const BendSettings &s)
{
   std::vector<BendLine> bends;
   for (size_t i = 0; i < f.part.marks.size (); ++i) {
      const Ring &m = f.part.marks[i];
      bends.push_back ({m.front ().x * Config::invSCALE (), m.front ().y * Config::invSCALE (), m.back ().x * Config::invSCALE (),
                        m.back ().y * Config::invSCALE (), f.part.bendAngle (i)});
   }
   FoldSettings fs;
   fs.thickness = s.thickness;
   fs.innerRadius = s.innerRadius;
   fs.kFactor = s.kFactor;
   fs.maxStepDeg = 2.0;
   const Solid3D solid = Model3D::fold (f.part.shape, bends, fs);
   EXPECT_TRUE (solid.problem.empty ()) << solid.problem;
   EXPECT_EQ (solid.bends, static_cast<int> (bends.size ()));
   return solid.mesh.bounds ();
}

std::array<double, 3> sizes (const Box3 &b)
{
   return {b.max.x - b.min.x, b.max.y - b.min.y, b.max.z - b.min.z};
}
} // namespace

TEST (SheetMetal, BendAllowanceAndDeductionAreThePressBrakesFigures)
{
   BendSettings s;
   s.thickness = 2.0;
   s.innerRadius = 2.0;
   s.kFactor = 0.33;
   // 90°: BA = π/2 · (2 + 0.66) = 4.178; setback (outside) = r + t = 4; BD = 8 − 4.178.
   EXPECT_NEAR (bendAllowance (90.0, s), M_PI / 2.0 * 2.66, 1e-9);
   EXPECT_NEAR (bendAllowance (-90.0, s), M_PI / 2.0 * 2.66, 1e-9);
   EXPECT_NEAR (bendSetback (90.0, s), 4.0, 1e-9);
   EXPECT_NEAR (bendSetback (90.0, s, false), 2.0, 1e-9);
   EXPECT_NEAR (bendDeduction (90.0, s), 8.0 - M_PI / 2.0 * 2.66, 1e-9);
   // Radius defaults to the thickness.
   BendSettings d;
   d.thickness = 3.0;
   EXPECT_DOUBLE_EQ (d.radius (), 3.0);
}

TEST (SheetMetal, AnAngleFoldsBackToItsOutsideSizes)
{
   BendSettings s;
   s.thickness = 2.0;
   s.innerRadius = 2.0;
   Profile p;
   p.legs = {50.0, 30.0};
   p.angles = {90.0};
   p.depth = 120.0;
   const FlatPattern f = developProfile (p, s, "L");
   ASSERT_TRUE (f.problem.empty ()) << f.problem;
   EXPECT_NEAR (f.width, 80.0 - bendDeduction (90.0, s), 1e-6);
   EXPECT_NEAR (f.height, 120.0, 1e-9);
   ASSERT_EQ (f.part.marks.size (), 1u);
   EXPECT_DOUBLE_EQ (f.part.bendAngle (0), 90.0);
   EXPECT_EQ (f.part.id, "L");
   // Folded: 50 × 30 on the outside, 120 deep (the faceted bend makes it a hair smaller).
   const auto z = sizes (folded (f, s));
   EXPECT_NEAR (z[1], 120.0, 1e-6);
   const double a = std::max (z[0], z[2]), b = std::min (z[0], z[2]);
   EXPECT_NEAR (a, 50.0, 0.05);
   EXPECT_NEAR (b, 30.0, 0.05);
}

TEST (SheetMetal, AChannelAndAHatFoldToTheirSizes)
{
   BendSettings s;
   s.thickness = 1.5;
   s.innerRadius = 1.5;
   s.kFactor = 0.4;
   Profile u;
   u.legs = {25.0, 60.0, 25.0};
   u.angles = {90.0, 90.0};
   u.depth = 80.0;
   const FlatPattern fu = developProfile (u, s, "U");
   ASSERT_TRUE (fu.problem.empty ());
   EXPECT_NEAR (fu.width, 110.0 - 2.0 * bendDeduction (90.0, s), 1e-6);
   const auto zu = sizes (folded (fu, s));
   EXPECT_NEAR (zu[0], 60.0, 0.05);
   EXPECT_NEAR (zu[2], 25.0, 0.05);
   // Sizes on the inside: the channel's inside is 60 − 2t wide when given as 57 inside.
   Profile ui = u;
   ui.legs = {25.0 - 1.5, 57.0, 25.0 - 1.5};
   ui.outside = false;
   const FlatPattern fi = developProfile (ui, s, "U");
   EXPECT_NEAR (fi.width, fu.width, 1e-6);

   // A hat (omega): up, down, down, up.
   Profile hat;
   hat.legs = {20.0, 30.0, 40.0, 30.0, 20.0};
   hat.angles = {90.0, -90.0, -90.0, 90.0};
   hat.depth = 50.0;
   const FlatPattern fh = developProfile (hat, s, "Hat");
   ASSERT_TRUE (fh.problem.empty ());
   const auto zh = sizes (folded (fh, s));
   EXPECT_NEAR (zh[0], 20.0 + 40.0 + 20.0 - 2.0 * s.thickness, 0.1); // the outer legs end at the sharps
   EXPECT_NEAR (zh[2], 30.0, 0.1);
}

TEST (SheetMetal, ATrayFoldsToItsBoxAndItsCornersAreOpen)
{
   BendSettings s;
   s.thickness = 1.0;
   s.innerRadius = 1.0;
   const FlatPattern f = developTray (200.0, 120.0, 30.0, 0.5, true, s, "Tray");
   ASSERT_TRUE (f.problem.empty ()) << f.problem;
   EXPECT_EQ (f.part.marks.size (), 4u);
   EXPECT_EQ (f.part.shape.outer.size (), 13u);
   const auto z = sizes (folded (f, s));
   EXPECT_NEAR (z[0], 200.0, 0.05);
   EXPECT_NEAR (z[1], 120.0, 0.05);
   EXPECT_NEAR (z[2], 30.0, 0.05);
   // The tray is clean to bend.
   BendCheckParams c;
   c.bend = s;
   EXPECT_TRUE (bendIssues (f.part, c).empty ());
}

TEST (SheetMetal, SizesTooSmallForTheirBendsAreRefused)
{
   BendSettings s;
   s.thickness = 3.0;
   Profile p;
   p.legs = {5.0, 40.0};
   p.angles = {90.0};
   EXPECT_FALSE (developProfile (p, s).problem.empty ());
   p.legs = {40.0, 40.0};
   p.angles = {0.0};
   EXPECT_FALSE (developProfile (p, s).problem.empty ());
   p.angles = {};
   EXPECT_FALSE (developProfile (p, s).problem.empty ());
   EXPECT_FALSE (developTray (100.0, 100.0, 4.0, 0.0, true, s).problem.empty ());
}

TEST (SheetMetal, BendingChecksFindHolesFlangesAndCrossings)
{
   BendCheckParams c;
   c.bend.thickness = 2.0; // hole distance 2t + r = 6, flange 4t = 8
   Part part;
   part.shape.outer = rect (0, 0, 100, 60);
   part.marks.push_back (line (50, 0, 50, 60));
   part.bendAngles.push_back (90.0);
   EXPECT_TRUE (bendIssues (part, c).empty ());

   // A hole 3 mm from the line, another across it, one far away.
   part.shape.holes.push_back (rect (53, 10, 5, 5));
   part.shape.holes.push_back (rect (48, 30, 4, 4));
   part.shape.holes.push_back (rect (80, 40, 5, 5));
   auto issues = bendIssues (part, c);
   ASSERT_EQ (issues.size (), 2u);
   EXPECT_EQ (issues[0].kind, BendIssue::HoleNearBend);
   EXPECT_NEAR (issues[0].size, 3.0, 1e-6);
   EXPECT_NEAR (issues[0].limit, 6.0, 1e-9);
   EXPECT_EQ (issues[1].kind, BendIssue::BendThroughHole);

   // A flange of 5 mm (to the outside's sharp: 5 − BA/2 + setback).
   Part lip;
   lip.shape.outer = rect (0, 0, 100, 40);
   lip.marks.push_back (line (95, 0, 95, 40));
   lip.bendAngles.push_back (90.0);
   issues = bendIssues (lip, c);
   ASSERT_EQ (issues.size (), 1u);
   EXPECT_EQ (issues[0].kind, BendIssue::ShortFlange);
   EXPECT_NEAR (issues[0].size, 5.0 - bendAllowance (90.0, c.bend) / 2.0 + bendSetback (90.0, c.bend), 1e-6);
   EXPECT_EQ (issues[0].areas.size (), 1u);
   // A marked line that does not fold is not a bend.
   lip.bendAngles[0] = 0.0;
   EXPECT_TRUE (bendIssues (lip, c).empty ());

   // Two lines crossing in the middle of a plate.
   Part cross;
   cross.shape.outer = rect (0, 0, 100, 100);
   cross.marks = {line (50, 0, 50, 100), line (0, 50, 100, 50)};
   cross.bendAngles = {90.0, 90.0};
   issues = bendIssues (cross, c);
   ASSERT_EQ (issues.size (), 1u);
   EXPECT_EQ (issues[0].kind, BendIssue::BendsCross);
}

TEST (SheetMetal, ThePressBrakesFigures)
{
   PressBrake press;
   EXPECT_DOUBLE_EQ (press.vFor (2.0), 12.0);
   EXPECT_DOUBLE_EQ (press.vFor (5.0), 40.0);
   EXPECT_DOUBLE_EQ (press.vFor (12.0), 120.0);
   press.vOpening = 16.0;
   EXPECT_DOUBLE_EQ (press.vFor (2.0), 16.0);
   EXPECT_NEAR (airBendRadius (12.0), 2.0, 1e-12);
   EXPECT_NEAR (minFlangeFor (10.0), 7.0, 1e-12);
   // 1 m of 2 mm steel (420 MPa) over a V12: 1.42 · 420 · 4 · 1000 / 12 = 198.8 kN, about 20 t.
   EXPECT_NEAR (bendForce (1000.0, 2.0, 12.0, 420.0), 198.8 / 9.80665, 1e-6);
   EXPECT_DOUBLE_EQ (bendForce (1000.0, 2.0, 0.0, 420.0), 0.0);
}

TEST (SheetMetal, BendStepsGoFromTheEdgesInWithTheirLengthAndForce)
{
   BendSettings s;
   s.thickness = 2.0;
   s.innerRadius = 2.0;
   Profile hat;
   hat.legs = {20.0, 30.0, 40.0, 30.0, 20.0};
   hat.angles = {90.0, -90.0, -90.0, 90.0};
   hat.depth = 500.0;
   FlatPattern f = developProfile (hat, s, "Hat");
   ASSERT_TRUE (f.problem.empty ());
   // A hole on the middle line takes a piece out of its length.
   const double mid = f.bendAt[1];
   f.part.shape.holes.push_back (rect (mid - 5.0, 100.0, 10.0, 50.0));
   PressBrake press;
   const auto steps = bendSteps (f.part, s, press);
   ASSERT_EQ (steps.size (), 4u);
   // The flanges of 20 first (lines 0 and 3), then the others.
   EXPECT_EQ (steps[0].order, 1);
   EXPECT_TRUE ((steps[0].line == 0 && steps[1].line == 3) || (steps[0].line == 3 && steps[1].line == 0));
   EXPECT_NEAR (steps[0].flange, 20.0, 1e-3); // to the internal units
   EXPECT_NEAR (steps[0].length, 500.0, 1e-6);
   EXPECT_NEAR (steps[0].force, bendForce (500.0, 2.0, 12.0, 420.0), 1e-9);
   EXPECT_NEAR (steps[0].backgauge, 20.0 - bendSetback (90.0, s) + bendAllowance (90.0, s) / 2.0, 1e-3);
   bool sawHole = false;
   for (const BendStep &st : steps) {
      if (st.line == 1) {
         EXPECT_NEAR (st.length, 450.0, 1e-6);
         EXPECT_NEAR (st.flange, 30.0, 1e-3);
         sawHole = true;
      }
   }
   EXPECT_TRUE (sawHole);

   // A press brake too short and too weak.
   BendCheckParams c;
   c.bend = s;
   press.length = 400.0;
   press.maxForce = 5.0;
   c.press = &press;
   int tooLong = 0, tooHeavy = 0;
   for (const BendIssue &i : bendIssues (f.part, c)) {
      tooLong += i.kind == BendIssue::TooLong;
      tooHeavy += i.kind == BendIssue::TooHeavy;
   }
   EXPECT_EQ (tooLong, 4);
   EXPECT_EQ (tooHeavy, 4); // 500 mm at about 10 t
   press.length = 0.0;
   press.maxForce = 0.0;
   for (const BendIssue &i : bendIssues (f.part, c)) {
      EXPECT_NE (i.kind, BendIssue::TooLong);
      EXPECT_NE (i.kind, BendIssue::TooHeavy);
   }
}

TEST (SheetMetal, HolesGoInTheMiddleOfTheirLeg)
{
   BendSettings s;
   s.thickness = 2.0;
   s.innerRadius = 2.0;
   Profile u;
   u.legs = {30.0, 60.0, 30.0};
   u.angles = {90.0, 90.0};
   u.depth = 200.0;
   FlatPattern f = developProfile (u, s, "U");
   ASSERT_EQ (f.legSpans.size (), 3u);
   EXPECT_NEAR (f.legSpans[0].first, 0.0, 1e-9);
   EXPECT_NEAR (f.legSpans[0].second, 30.0 - bendSetback (90.0, s), 1e-9);
   EXPECT_NEAR (f.legSpans[2].second, f.width, 1e-9);
   std::string why;
   ASSERT_TRUE (addLegHoles (f, 1, 10.0, 4, 20.0, &why)) << why;
   ASSERT_EQ (f.part.shape.holes.size (), 4u);
   // The first one: centred on the base, 20 mm from the end.
   const Box b = Geometry::boundingBox (f.part.shape.holes[0]);
   const double mid = (f.legSpans[1].first + f.legSpans[1].second) / 2.0;
   EXPECT_NEAR ((b.min_x + b.max_x) / 2.0 / S, mid, 1e-3);
   EXPECT_NEAR ((b.min_y + b.max_y) / 2.0 / S, 20.0, 0.01);
   EXPECT_NEAR ((b.max_x - b.min_x) / static_cast<double> (S), 10.0, 0.01);
   // It still folds, and the holes are far from the bends.
   const auto z = sizes (folded (f, s));
   EXPECT_NEAR (z[0], 60.0, 0.05);
   BendCheckParams c;
   c.bend = s;
   EXPECT_TRUE (bendIssues (f.part, c).empty ());
   // What does not fit is refused.
   EXPECT_FALSE (addLegHoles (f, 0, 30.0, 1, 50.0, &why));
   EXPECT_FALSE (addLegHoles (f, 1, 10.0, 40, 20.0, &why));
   EXPECT_FALSE (addLegHoles (f, 1, 10.0, 2, 2.0, &why));
   EXPECT_FALSE (addLegHoles (f, 7, 10.0, 2, 20.0, &why));
   EXPECT_EQ (f.part.shape.holes.size (), 4u);
}

TEST (SheetMetal, TheKFactorOfATestPiece)
{
   // A strip developed with K = 0.42 gives K = 0.42 back from its legs, outside or inside.
   BendSettings s;
   s.thickness = 3.0;
   s.innerRadius = 4.0;
   s.kFactor = 0.42;
   Profile p;
   p.legs = {60.0, 40.0};
   p.angles = {90.0};
   const FlatPattern f = developProfile (p, s);
   EXPECT_NEAR (kFactorFromTest (f.width, 60.0, 40.0, 90.0, s), 0.42, 1e-9);
   p.outside = false;
   const FlatPattern g = developProfile (p, s);
   EXPECT_NEAR (kFactorFromTest (g.width, 60.0, 40.0, 90.0, s, false), 0.42, 1e-9);
   // At 120° too.
   p.outside = true;
   p.angles = {120.0};
   EXPECT_NEAR (kFactorFromTest (developProfile (p, s).width, 60.0, 40.0, 120.0, s), 0.42, 1e-9);
   // Time at the press brake: 2 set-ups of 10 min and 30 bends of 12 s.
   PressBrake press;
   EXPECT_DOUBLE_EQ (bendingSeconds (2, 30, press), 2 * 600.0 + 30 * 12.0);
}
