#include "nestalis/Config.hpp"
#include "nestalis/CutPlan.hpp"
#include "nestalis/Geometry.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

using namespace nestalis;

namespace
{
const i64 S = Config::SCALE;

Ring rect (double x, double y, double w, double h)
{
   return {{static_cast<i64> (x * S), static_cast<i64> (y * S)},
           {static_cast<i64> ((x + w) * S), static_cast<i64> (y * S)},
           {static_cast<i64> ((x + w) * S), static_cast<i64> ((y + h) * S)},
           {static_cast<i64> (x * S), static_cast<i64> ((y + h) * S)}};
}

Polygon square (double x, double y, double size)
{
   Polygon p;
   p.outer = rect (x, y, size, size);
   return p;
}

int position (const CutSheetPlan &plan, int item, int hole)
{
   for (size_t i = 0; i < plan.contours.size (); ++i) {
      if (plan.contours[i].item == item && plan.contours[i].hole == hole) {
         return static_cast<int> (i);
      }
   }
   return -1;
}

double signedArea (const std::vector<CutPoint> &r)
{
   double a = 0.0;
   for (size_t i = 0; i + 1 < r.size (); ++i) {
      a += r[i].x * r[i + 1].y - r[i + 1].x * r[i].y;
   }
   return 0.5 * a;
}

bool inRect (const CutPoint &p, double x, double y, double w, double h)
{
   return p.x > x && p.x < x + w && p.y > y && p.y < y + h;
}
} // namespace

TEST (CutPlanner, HolesBeforeOutlineAndNestedPartsBeforeTheirHole)
{
   // A frame with a square window, a small part inside the window, and a loose part.
   Polygon frame;
   frame.outer = rect (10, 10, 100, 100);
   frame.holes.push_back (rect (30, 30, 60, 60));
   const std::vector<Polygon> parts {frame, square (50, 50, 20), square (150, 10, 30)};

   const CutSheetPlan plan = CutPlanner::plan (parts, CutParams {}, CutPoint {0, 0});
   ASSERT_EQ (plan.contours.size (), 4u);
   EXPECT_EQ (plan.pierces, 4);
   EXPECT_LT (position (plan, 1, -1), position (plan, 0, 0)); // nested part before the window
   EXPECT_LT (position (plan, 0, 0), position (plan, 0, -1)); // window before the frame outline
}

TEST (CutPlanner, LeadInStartsInTheScrap)
{
   Polygon frame;
   frame.outer = rect (10, 10, 100, 100);
   frame.holes.push_back (rect (30, 30, 60, 60));
   CutParams params;
   params.leadIn = 3.0;
   const CutSheetPlan plan = CutPlanner::plan ({frame}, params, CutPoint {0, 0});
   for (const CutContour &c : plan.contours) {
      ASSERT_GE (c.path.size (), 3u);
      const CutPoint &pierce = c.path.front ();
      if (c.hole < 0) {
         EXPECT_FALSE (inRect (pierce, 10, 10, 100, 100)) << "outline lead-in must start outside the part";
      } else {
         EXPECT_TRUE (inRect (pierce, 30, 30, 60, 60)) << "hole lead-in must start inside the hole";
      }
      // Closed: the contour ends where it was entered.
      EXPECT_NEAR (c.path[1].x, c.path.back ().x, 1e-9);
      EXPECT_NEAR (c.path[1].y, c.path.back ().y, 1e-9);
   }
}

TEST (CutPlanner, DirectionsAndLengths)
{
   Polygon frame;
   frame.outer = rect (0, 0, 100, 50);
   frame.holes.push_back (rect (10, 10, 20, 20));
   CutParams params;
   params.leadIn = 0.0;
   params.feed = 6000.0; // 100 mm/s
   params.rapid = 60000.0; // 1000 mm/s
   params.pierceSeconds = 1.0;
   const CutSheetPlan plan = CutPlanner::plan ({frame}, params, CutPoint {0, 0});
   ASSERT_EQ (plan.contours.size (), 2u);
   // Layout coordinates have Y down: an outline clockwise on the machine has a positive area here.
   const CutContour &hole = plan.contours[0], &outline = plan.contours[1];
   EXPECT_LT (signedArea (hole.path), 0.0);
   EXPECT_GT (signedArea (outline.path), 0.0);
   EXPECT_NEAR (hole.length, 80.0, 1e-9);
   EXPECT_NEAR (outline.length, 300.0, 1e-9);
   EXPECT_NEAR (plan.cutLength, 380.0, 1e-9);
   // Time: 380 mm at 100 mm/s, 2 pierces of 1 s, plus the travel.
   EXPECT_NEAR (plan.seconds, 3.8 + 2.0 + plan.rapidLength / 1000.0, 1e-9);
   // The timeline is continuous and ends at the start point.
   for (size_t i = 1; i < plan.steps.size (); ++i) {
      EXPECT_NEAR (plan.steps[i].t0, plan.steps[i - 1].t1, 1e-9);
   }
   EXPECT_NEAR (plan.steps.back ().to.x, 0.0, 1e-9);
   EXPECT_NEAR (plan.steps.back ().to.y, 0.0, 1e-9);
}

TEST (CutPlanner, NearestFirstKeepsTravelShort)
{
   // A row of squares: nearest-first cuts them left to right.
   std::vector<Polygon> parts;
   for (int i = 9; i >= 0; --i) {
      parts.push_back (square (10 + i * 30, 10, 20));
   }
   CutParams params;
   params.leadIn = 0.0;
   const CutSheetPlan plan = CutPlanner::plan (parts, params, CutPoint {0, 0});
   ASSERT_EQ (plan.contours.size (), 10u);
   for (size_t i = 0; i < plan.contours.size (); ++i) {
      EXPECT_EQ (plan.contours[i].item, 9 - static_cast<int> (i));
   }
   // A contour ends where it was entered (its corner nearest to the head), so: about 14 mm to
   // the first corner, 30 mm from corner to corner, and 280 mm back home.
   EXPECT_LT (plan.rapidLength, 14.2 + 9 * 30.0 + 280.2);
}

TEST (CutPlanner, GCode)
{
   CutParams params;
   params.leadIn = 0.0;
   params.feed = 2500.0;
   const CutSheetPlan a = CutPlanner::plan ({square (10, 10, 20)}, params, CutPoint {0, 100});
   const CutSheetPlan b = CutPlanner::plan ({square (40, 40, 10)}, params, CutPoint {0, 100});
   const std::string g = CutPlanner::gcode ({a, b}, params, 100.0, "prueba");
   EXPECT_NE (g.find ("G21"), std::string::npos);
   EXPECT_NE (g.find ("G90"), std::string::npos);
   EXPECT_NE (g.find ("F2500"), std::string::npos);
   EXPECT_EQ (std::count (g.begin (), g.end (), '\n') > 10, true);
   // Two contours: two pierces; one stop between the sheets; one end of programme.
   auto count = [&] (const std::string &what) {
      size_t n = 0;
      for (size_t at = g.find (what); at != std::string::npos; at = g.find (what, at + 1)) {
         ++n;
      }
      return n;
   };
   EXPECT_EQ (count ("\nM3\n"), 2u);
   EXPECT_EQ (count ("\nM5\n"), 2u);
   EXPECT_EQ (count ("\nM0 "), 1u);
   EXPECT_EQ (count ("\nM30"), 1u);
   // Y is flipped: the square at y 10..30 (Y down) is at 70..90 on the machine.
   EXPECT_NE (g.find ("Y90"), std::string::npos);
   EXPECT_NE (g.find ("Y70"), std::string::npos);
}

TEST (CutPlanner, EmptySheet)
{
   const CutSheetPlan plan = CutPlanner::plan ({}, CutParams {}, CutPoint {0, 0});
   EXPECT_TRUE (plan.contours.empty ());
   EXPECT_EQ (plan.seconds, 0.0);
}

TEST (CutPlanner, KerfKeepsThePartsAtTheirSize)
{
   // 100 x 100 plate with a 40 x 40 window, kerf 2 mm: the tool runs 1 mm off the material.
   Polygon plate;
   plate.outer = rect (10, 10, 100, 100);
   plate.holes.push_back (rect (40, 40, 40, 40));
   CutParams params;
   params.leadIn = 0.0;
   params.kerf = 2.0;
   const CutSheetPlan plan = CutPlanner::plan ({plate}, params, CutPoint {0, 0});
   ASSERT_EQ (plan.contours.size (), 2u);
   auto extent = [] (const CutContour &c) {
      double minX = 1e9, maxX = -1e9;
      for (const auto &p : c.path) {
         minX = std::min (minX, p.x);
         maxX = std::max (maxX, p.x);
      }
      return std::make_pair (minX, maxX);
   };
   const auto hole = extent (plan.contours[0]), outline = extent (plan.contours[1]);
   EXPECT_NEAR (outline.first, 9.0, 0.02);
   EXPECT_NEAR (outline.second, 111.0, 0.02);
   EXPECT_NEAR (hole.first, 41.0, 0.02);
   EXPECT_NEAR (hole.second, 79.0, 0.02);
   // Outline: 4 sides of 100 plus the rounded corners (a circle of radius 1); hole: 4 x 38.
   EXPECT_NEAR (plan.contours[1].length, 400.0 + 2.0 * M_PI, 0.1);
   EXPECT_NEAR (plan.contours[0].length, 152.0, 0.1);
}

TEST (CutPlanner, MicroJointsLeaveTheOutlineUncutInPlaces)
{
   CutParams params;
   params.leadIn = 0.0;
   params.tabs = 4;
   params.tabWidth = 1.0;
   params.tabMinSize = 40.0;
   // A big square gets them, a small one does not; holes never do.
   Polygon big;
   big.outer = rect (10, 10, 100, 100);
   big.holes.push_back (rect (40, 40, 40, 40));
   const CutSheetPlan plan = CutPlanner::plan ({big, square (150, 10, 20)}, params, CutPoint {0, 0});
   int bridges = 0;
   double bridged = 0.0;
   for (const auto &step : plan.steps) {
      if (step.kind == CutStep::Bridge) {
         ++bridges;
         bridged += std::hypot (step.to.x - step.from.x, step.to.y - step.from.y);
      }
   }
   EXPECT_EQ (bridges, 4);
   EXPECT_NEAR (bridged, 4.0, 1e-6);
   for (const auto &c : plan.contours) {
      if (c.item == 0 && c.hole < 0) {
         EXPECT_EQ (c.tabs, 4);
         EXPECT_NEAR (c.length, 396.0, 1e-6);
         ASSERT_EQ (c.cutting.size (), c.path.size ());
      } else {
         EXPECT_EQ (c.tabs, 0);
      }
   }
   // On the machine: the beam goes off and on again at each micro-joint, without piercing.
   const std::string g = CutPlanner::gcode ({plan}, params, 200.0, "t");
   auto count = [&] (const std::string &what) {
      size_t n = 0;
      for (size_t at = g.find (what); at != std::string::npos; at = g.find (what, at + 1)) {
         ++n;
      }
      return n;
   };
   EXPECT_EQ (count ("\nM5 (micro-joint)"), 4u);
   EXPECT_EQ (count ("\nM3\n"), 3u + 4u); // 3 contours pierced + 4 restarts
   EXPECT_EQ (count ("\nG4 "), 3u);
}

TEST (CutPlanner, AppendedLineGoesLastAndTheHeadStillGoesHome)
{
   using namespace nestalis;
   const i64 k = Config::SCALE;
   std::vector<Polygon> parts {Polygon {Ring {{0, 0}, {100 * k, 0}, {100 * k, 50 * k}, {0, 50 * k}}, {}}};
   CutParams params;
   params.leadIn = 0.0;
   CutSheetPlan plan = CutPlanner::plan (parts, params);
   const double before = plan.seconds;
   const double cut = plan.cutLength;
   CutPlanner::appendLine (plan, CutPoint {150, 0}, CutPoint {150, 300}, params);
   ASSERT_EQ (plan.contours.size (), 2u);
   EXPECT_EQ (plan.contours.back ().item, -1);
   EXPECT_NEAR (plan.cutLength, cut + 300.0, 1e-9);
   EXPECT_EQ (plan.pierces, 2);
   EXPECT_GT (plan.seconds, before);
   // the timeline is continuous and ends at home
   for (size_t i = 1; i < plan.steps.size (); ++i) {
      EXPECT_NEAR (plan.steps[i].t0, plan.steps[i - 1].t1, 1e-9);
   }
   EXPECT_EQ (plan.steps.back ().contour, -1);
   EXPECT_NEAR (plan.steps.back ().to.x, 0.0, 1e-9);
   EXPECT_NEAR (plan.steps.back ().to.y, 0.0, 1e-9);
   EXPECT_NEAR (plan.steps.back ().t1, plan.seconds, 1e-9);
   // entered from the end nearer to the head (the part ends near the origin, so y = 0)
   EXPECT_NEAR (plan.contours.back ().path.front ().y, 0.0, 1e-9);
   const std::string code = CutPlanner::gcode ({plan}, params, 300.0, "t");
   EXPECT_NE (code.find ("(remnant line)"), std::string::npos);
}

TEST (CutPlanner, MarksGoFirstAndTheTimelineStaysContinuous)
{
   using namespace nestalis;
   const i64 k = Config::SCALE;
   std::vector<Polygon> parts {Polygon {Ring {{10 * k, 10 * k}, {110 * k, 10 * k}, {110 * k, 60 * k}, {10 * k, 60 * k}}, {}}};
   CutParams params;
   params.markFeed = 6000.0;
   CutSheetPlan plan = CutPlanner::plan (parts, params);
   const double before = plan.seconds;
   const int pierces = plan.pierces;
   // a closed square stroke (5 mm side) and an open line
   CutPlanner::prependMarks (plan, {{{50, 30}, {55, 30}, {55, 35}, {50, 35}, {50, 30}}, {{20, 20}, {30, 20}}}, params);
   ASSERT_EQ (plan.marks.size (), 2u);
   EXPECT_NEAR (plan.markLength, 30.0, 1e-9);
   EXPECT_EQ (plan.pierces, pierces);
   EXPECT_NEAR (plan.marks[0].front ().x, 20.0, 1e-9); // nearer to the origin first
   // all marking before the first pierce
   size_t firstPierce = 0;
   while (plan.steps[firstPierce].kind != CutStep::Pierce) {
      ++firstPierce;
   }
   for (size_t i = firstPierce; i < plan.steps.size (); ++i) {
      EXPECT_NE (plan.steps[i].kind, CutStep::Mark);
   }
   for (size_t i = 1; i < plan.steps.size (); ++i) {
      EXPECT_NEAR (plan.steps[i].t0, plan.steps[i - 1].t1, 1e-9);
      EXPECT_NEAR (plan.steps[i].from.x, plan.steps[i - 1].to.x, 1e-9); // the head never jumps
      EXPECT_NEAR (plan.steps[i].from.y, plan.steps[i - 1].to.y, 1e-9);
   }
   EXPECT_GT (plan.seconds, before + 30.0 * 60.0 / 6000.0 - 1e-9);
   EXPECT_NEAR (plan.steps.back ().t1, plan.seconds, 1e-9);
   const std::string code = CutPlanner::gcode ({plan}, params, 100.0, "t");
   EXPECT_NE (code.find ("(Engraving: 2 strokes"), std::string::npos);
   EXPECT_NE (code.find ("M3 S150"), std::string::npos);
   EXPECT_NE (code.find ("S1000"), std::string::npos);
   EXPECT_LT (code.find ("M3 S150"), code.find ("G4 P")); // engraving before the first pierce
}

namespace
{
std::vector<nestalis::Polygon> gridOfSquares (int cols, int rows)
{
   using namespace nestalis;
   const i64 k = Config::SCALE;
   std::vector<Polygon> parts;
   for (int c = 0; c < cols; ++c) {
      for (int r = 0; r < rows; ++r) {
         const i64 x = c * 60 * k, y = r * 60 * k;
         parts.push_back (Polygon {Ring {{x, y}, {x + 50 * k, y}, {x + 50 * k, y + 50 * k}, {x, y + 50 * k}}, {}});
      }
   }
   return parts;
}

double meanJump (const nestalis::CutSheetPlan &plan)
{
   double sum = 0.0;
   for (size_t i = 1; i < plan.contours.size (); ++i) {
      const auto &a = plan.contours[i - 1].path, &b = plan.contours[i].path;
      sum += std::hypot (a[1].x - b[1].x, a[1].y - b[1].y);
   }
   return sum / static_cast<double> (plan.contours.size () - 1);
}
} // namespace

TEST (CutPlanner, SmallHolesAreMarkedForTheDrill)
{
   // A plate with a 4 mm hole (to drill) and a 20 mm one (to cut).
   Polygon plate = square (10, 10, 100);
   plate.holes.push_back (rect (20, 20, 4, 4));
   plate.holes.push_back (rect (50, 50, 20, 20));
   CutParams params;
   params.markFeed = 6000.0;
   const CutSheetPlan all = CutPlanner::plan ({plate}, params);
   EXPECT_EQ (all.pierces, 3);
   EXPECT_EQ (all.markedHoles, 0);
   params.markHolesBelow = 6.0;
   CutSheetPlan plan = CutPlanner::plan ({plate}, params);
   EXPECT_EQ (plan.pierces, 2);
   EXPECT_EQ (plan.markedHoles, 1);
   EXPECT_EQ (position (plan, 0, 0), -1); // not cut
   EXPECT_GE (position (plan, 0, 1), 0);
   ASSERT_EQ (plan.marks.size (), 2u); // a cross on its centre (22, 22)
   EXPECT_NEAR (plan.markLength, 8.0, 1e-9);
   for (const auto &stroke : plan.marks) {
      EXPECT_NEAR ((stroke.front ().x + stroke.back ().x) / 2.0, 22.0, 1e-9);
      EXPECT_NEAR ((stroke.front ().y + stroke.back ().y) / 2.0, 22.0, 1e-9);
   }
   // Part numbers engraved later join the same marking pass.
   CutPlanner::prependMarks (plan, {{{80, 30}, {90, 30}}}, params);
   EXPECT_EQ (plan.marks.size (), 3u);
   EXPECT_NEAR (plan.markLength, 18.0, 1e-9);
   EXPECT_EQ (plan.markedHoles, 1);
   EXPECT_EQ (plan.pierces, 2);
   EXPECT_NEAR (plan.cutLength, CutPlanner::plan ({plate}, params).cutLength, 1e-9);
   EXPECT_NEAR (plan.steps.front ().from.x, 0.0, 1e-9);
   for (size_t i = 1; i < plan.steps.size (); ++i) {
      EXPECT_NEAR (plan.steps[i].t0, plan.steps[i - 1].t1, 1e-9);
      EXPECT_NEAR (plan.steps[i].from.x, plan.steps[i - 1].to.x, 1e-9);
      EXPECT_NEAR (plan.steps[i].from.y, plan.steps[i - 1].to.y, 1e-9);
   }
   EXPECT_NEAR (plan.steps.back ().t1, plan.seconds, 1e-9);
   double rapid = 0.0;
   for (const CutStep &st : plan.steps) {
      if (st.kind == CutStep::Rapid) {
         rapid += std::hypot (st.to.x - st.from.x, st.to.y - st.from.y);
      }
   }
   EXPECT_NEAR (rapid, plan.rapidLength, 1e-6);
}

TEST (CutPlanner, OvercutGoesPastTheEntryPoint)
{
   CutParams params;
   params.leadIn = 2.0;
   const CutSheetPlan plain = CutPlanner::plan ({square (10, 10, 50)}, params);
   params.overcut = 3.0;
   const CutSheetPlan over = CutPlanner::plan ({square (10, 10, 50)}, params);
   ASSERT_EQ (plain.contours.size (), 1u);
   ASSERT_EQ (over.contours.size (), 1u);
   const CutContour &a = plain.contours[0], &b = over.contours[0];
   EXPECT_NEAR (b.length, a.length + 3.0, 1e-9);
   EXPECT_EQ (b.path.size (), a.path.size () + 1);
   // the last point lies on the contour, 3 mm past the entry (the corner where it went in)
   const CutPoint entry = a.path[1], last = b.path.back ();
   EXPECT_NEAR (std::hypot (last.x - entry.x, last.y - entry.y), 3.0, 1e-9);
   EXPECT_TRUE (std::fabs (last.x - entry.x) < 1e-9 || std::fabs (last.y - entry.y) < 1e-9);
   EXPECT_GT (over.seconds, plain.seconds);
   // never more than a quarter of the contour
   params.overcut = 500.0;
   EXPECT_NEAR (CutPlanner::plan ({square (10, 10, 50)}, params).contours[0].length, a.length + 50.0, 1e-9);
}

TEST (CutPlanner, ArcLeadInMeetsTheContourTangentially)
{
   CutParams params;
   params.leadIn = 3.0;
   params.leadArc = true;
   params.entryOnEdges = true;
   const CutSheetPlan plan = CutPlanner::plan ({square (10, 10, 50)}, params);
   ASSERT_EQ (plan.contours.size (), 1u);
   const CutContour &c = plan.contours[0];
   // the arc: several points, all outside the part, ending on the side at its middle
   size_t entry = 0;
   for (size_t i = 0; i < c.path.size (); ++i) {
      const CutPoint &p = c.path[i];
      const bool onSide = (std::fabs (p.x - 35) < 1e-6 && (std::fabs (p.y - 10) < 1e-6 || std::fabs (p.y - 60) < 1e-6))
                          || (std::fabs (p.y - 35) < 1e-6 && (std::fabs (p.x - 10) < 1e-6 || std::fabs (p.x - 60) < 1e-6));
      if (onSide) {
         entry = i;
         break;
      }
   }
   ASSERT_GE (entry, 5u);
   for (size_t i = 0; i < entry; ++i) {
      const CutPoint &p = c.path[i];
      EXPECT_FALSE (p.x > 10 + 1e-9 && p.x < 60 - 1e-9 && p.y > 10 + 1e-9 && p.y < 60 - 1e-9) << i;
      // on a circle of radius 3 round the centre of the arc: at most 3·√2 from the entry
      EXPECT_LE (std::hypot (p.x - c.path[entry].x, p.y - c.path[entry].y), 3.0 * std::sqrt (2.0) + 1e-6);
   }
   EXPECT_NEAR (std::hypot (c.path[0].x - c.path[entry].x, c.path[0].y - c.path[entry].y), 3.0 * std::sqrt (2.0), 1e-6);
   // the last bit of the arc already goes along the side (tangent)
   const CutPoint &a = c.path[entry - 1], &e = c.path[entry], &b = c.path[entry + 1];
   const double cross = (e.x - a.x) * (b.y - e.y) - (e.y - a.y) * (b.x - e.x);
   EXPECT_LT (std::fabs (cross) / (std::hypot (e.x - a.x, e.y - a.y) * std::hypot (b.x - e.x, b.y - e.y)), 0.3);
   // a hole: the arc stays inside it
   Polygon plate = square (0, 0, 100);
   plate.holes.push_back (square (40, 40, 20).outer);
   const CutSheetPlan withHole = CutPlanner::plan ({plate}, params);
   ASSERT_EQ (withHole.contours.size (), 2u);
   const CutContour &h = withHole.contours[0];
   EXPECT_EQ (h.hole, 0);
   for (size_t i = 0; i + 1 < h.path.size (); ++i) {
      EXPECT_TRUE (h.path[i].x >= 40 - 1e-9 && h.path[i].x <= 60 + 1e-9 && h.path[i].y >= 40 - 1e-9 && h.path[i].y <= 60 + 1e-9);
   }
   EXPECT_GT (h.path.size (), 10u);
   // the same cut length as a straight lead-in, but for the lead-in itself
   params.leadArc = false;
   const CutSheetPlan straight = CutPlanner::plan ({square (10, 10, 50)}, params);
   EXPECT_NEAR (plan.contours[0].length - straight.contours[0].length, 3.0 * 3.14159265358979 / 2.0 - 3.0, 0.05);
}

TEST (CutPlanner, LeadOutLeavesThePartIntoTheScrap)
{
   CutParams params;
   params.leadIn = 2.0;
   params.entryOnEdges = true;
   const CutSheetPlan none = CutPlanner::plan ({square (10, 10, 50)}, params);
   params.leadOut = 2.0;
   const CutSheetPlan straight = CutPlanner::plan ({square (10, 10, 50)}, params);
   ASSERT_EQ (straight.contours.size (), 1u);
   const CutContour &c = straight.contours[0];
   EXPECT_EQ (c.path.size (), none.contours[0].path.size () + 1);
   EXPECT_NEAR (c.length - none.contours[0].length, 2.0, 1e-6);
   const CutPoint &end = c.path.back ();
   EXPECT_FALSE (end.x > 10 && end.x < 60 && end.y > 10 && end.y < 60); // outside the part
   EXPECT_NEAR (std::hypot (end.x - c.path[c.path.size () - 2].x, end.y - c.path[c.path.size () - 2].y), 2.0, 1e-6);
   // as an arc: several points, all outside, and a quarter circle long
   params.leadArc = true;
   const CutSheetPlan arc = CutPlanner::plan ({square (10, 10, 50)}, params);
   const CutContour &a = arc.contours[0];
   const CutSheetPlan arcOnly = [&] {
      CutParams q = params;
      q.leadOut = 0.0;
      return CutPlanner::plan ({square (10, 10, 50)}, q);
   } ();
   const size_t extra = a.path.size () - arcOnly.contours[0].path.size ();
   EXPECT_GE (extra, 6u);
   EXPECT_NEAR (a.length - arcOnly.contours[0].length, 2.0 * 3.14159265358979 / 2.0, 0.05);
   for (size_t i = a.path.size () - extra; i < a.path.size (); ++i) {
      EXPECT_FALSE (a.path[i].x > 10 + 1e-9 && a.path[i].x < 60 - 1e-9 && a.path[i].y > 10 + 1e-9 && a.path[i].y < 60 - 1e-9) << i;
   }
   // a hole: the way out stays inside it
   Polygon plate = square (0, 0, 100);
   plate.holes.push_back (square (40, 40, 20).outer);
   const CutSheetPlan withHole = CutPlanner::plan ({plate}, params);
   const CutContour &h = withHole.contours[0];
   ASSERT_EQ (h.hole, 0);
   for (const CutPoint &p : h.path) {
      EXPECT_TRUE (p.x >= 40 - 1e-9 && p.x <= 60 + 1e-9 && p.y >= 40 - 1e-9 && p.y <= 60 + 1e-9);
   }
}

TEST (CutPlanner, CornerLoopsGoRoundTheSharpCornersInTheScrap)
{
   CutParams params;
   params.leadIn = 2.0;
   params.entryOnEdges = true; // every corner is a corner of the path, not the entry
   const CutSheetPlan none = CutPlanner::plan ({square (10, 10, 50)}, params);
   params.cornerLoop = 2.0;
   const CutSheetPlan loops = CutPlanner::plan ({square (10, 10, 50)}, params);
   EXPECT_EQ (loops.cornerLoops, 4);
   EXPECT_EQ (loops.cornerLoopsSkipped, 0);
   const CutContour &c = loops.contours[0];
   EXPECT_EQ (c.path.size (), none.contours[0].path.size () + 4 * 4);
   EXPECT_NEAR (c.length - none.contours[0].length, 4 * 4 * 2.0, 1e-6); // each loop: four sides of 2 mm
   for (const CutPoint &p : c.path) {
      EXPECT_FALSE (p.x > 10 + 1e-9 && p.x < 60 - 1e-9 && p.y > 10 + 1e-9 && p.y < 60 - 1e-9) << p.x << " " << p.y; // never into the part
   }
   // With a kerf the compensated path rounds each corner with a little arc: still one loop per
   // corner, along the compensated sides, and the corner of the part is not touched.
   {
      CutParams k = params;
      k.kerf = 0.2;
      const CutSheetPlan kerfed = CutPlanner::plan ({square (10, 10, 50)}, k);
      EXPECT_EQ (kerfed.cornerLoops, 4);
      for (const CutPoint &p : kerfed.contours[0].path) {
         EXPECT_FALSE (p.x > 10 - 0.1 + 1e-6 && p.x < 60 + 0.1 - 1e-6 && p.y > 10 - 0.1 + 1e-6 && p.y < 60 + 0.1 - 1e-6) << p.x << " " << p.y;
      }
   }
   // Square corners only when asked: under 85° none of them is sharp.
   params.cornerLoopAngle = 85.0;
   EXPECT_EQ (CutPlanner::plan ({square (10, 10, 50)}, params).cornerLoops, 0);
   params.cornerLoopAngle = 95.0;

   // A square hole: its corners are not sharp for the material round it (270°): no loops there.
   Polygon plate = square (0, 0, 100);
   plate.holes.push_back (square (40, 40, 20).outer);
   const CutSheetPlan withHole = CutPlanner::plan ({plate}, params);
   EXPECT_EQ (withHole.cornerLoops, 4);
   for (const CutContour &k : withHole.contours) {
      if (k.hole == 0) {
         for (const CutPoint &p : k.path) {
            EXPECT_TRUE (p.x >= 40 - 1e-9 && p.x <= 60 + 1e-9 && p.y >= 40 - 1e-9 && p.y <= 60 + 1e-9);
         }
      }
   }

   // A 30° tip gets one; a tip 1 mm from another part has no room for it and is cut as usual.
   Polygon tri;
   tri.outer = {{0, 0}, {40 * S, 0}, {40 * S, 23094 * S / 1000}, {0, 0}}; // tan 30° · 40
   const CutSheetPlan tip = CutPlanner::plan ({tri}, params);
   EXPECT_EQ (tip.cornerLoops, 3); // 30°, 60° and the square corner
   const CutSheetPlan close = CutPlanner::plan ({square (0, 0, 20), square (21, 0, 20)}, params);
   EXPECT_GT (close.cornerLoopsSkipped, 0);
   EXPECT_EQ (close.cornerLoops + close.cornerLoopsSkipped, 8);
}

TEST (CutPlanner, EntryOnEdgesAvoidsTheCorners)
{
   CutParams params;
   params.leadIn = 2.0;
   const CutSheetPlan corner = CutPlanner::plan ({square (10, 10, 50)}, params);
   params.entryOnEdges = true;
   const CutSheetPlan edge = CutPlanner::plan ({square (10, 10, 50)}, params);
   ASSERT_EQ (corner.contours.size (), 1u);
   ASSERT_EQ (edge.contours.size (), 1u);
   const CutPoint at = corner.contours[0].path[1], mid = edge.contours[0].path[1];
   // as usual: a corner; now: the middle of a side
   EXPECT_TRUE ((std::fabs (at.x - 10) < 1e-6 || std::fabs (at.x - 60) < 1e-6) && (std::fabs (at.y - 10) < 1e-6 || std::fabs (at.y - 60) < 1e-6));
   const bool onSide = ((std::fabs (mid.x - 10) < 1e-6 || std::fabs (mid.x - 60) < 1e-6) && std::fabs (mid.y - 35) < 1e-6)
                       || ((std::fabs (mid.y - 10) < 1e-6 || std::fabs (mid.y - 60) < 1e-6) && std::fabs (mid.x - 35) < 1e-6);
   EXPECT_TRUE (onSide) << mid.x << ", " << mid.y;
   // the same contour, closed where it went in, and the lead-in square to the side
   EXPECT_NEAR (edge.contours[0].length, corner.contours[0].length, 1e-6);
   const CutPoint &last = edge.contours[0].path.back (), &pierce = edge.contours[0].path[0];
   EXPECT_NEAR (std::hypot (last.x - mid.x, last.y - mid.y), 0.0, 1e-9);
   EXPECT_NEAR (std::hypot (pierce.x - mid.x, pierce.y - mid.y), 2.0, 1e-6);
   EXPECT_TRUE (std::fabs (pierce.x - mid.x) < 1e-6 || std::fabs (pierce.y - mid.y) < 1e-6);
   // a small part with no side long enough is entered as usual
   const CutSheetPlan tiny = CutPlanner::plan ({square (10, 10, 3)}, params);
   ASSERT_EQ (tiny.contours.size (), 1u);
   EXPECT_EQ (tiny.contours[0].path.size (), corner.contours[0].path.size ());
}

TEST (CutPlanner, ColumnsGoFromLeftToRight)
{
   using namespace nestalis;
   CutParams params;
   params.leadIn = 0.0;
   params.order = CutOrder::Columns;
   const CutSheetPlan plan = CutPlanner::plan (gridOfSquares (10, 5), params);
   ASSERT_EQ (plan.contours.size (), 50u);
   double lastX = -1.0;
   for (const CutContour &c : plan.contours) {
      // band of 600/8 = 75 mm: the x of the part never goes back more than a band
      EXPECT_GE (c.item / 5 * 60.0 + 25.0, lastX - 75.0);
      lastX = std::max (lastX, c.item / 5 * 60.0 + 25.0);
   }
   EXPECT_LT (plan.contours.front ().item / 5, 2);
   EXPECT_GE (plan.contours.back ().item / 5, 8);
}

TEST (CutPlanner, SpreadingTheHeatJumpsFurtherAndKeepsHolesFirst)
{
   using namespace nestalis;
   CutParams params;
   params.leadIn = 0.0;
   auto parts = gridOfSquares (8, 6);
   // one part with a hole: it must still be cut before the outline
   const i64 k = Config::SCALE;
   parts[20].holes.push_back (Ring {{200 * k, 140 * k}, {200 * k, 150 * k}, {210 * k, 150 * k}, {210 * k, 140 * k}}); // part 20: x 180-230, y 120-170
   const CutSheetPlan nearest = CutPlanner::plan (parts, params);
   params.order = CutOrder::SpreadHeat;
   const CutSheetPlan spread = CutPlanner::plan (parts, params);
   ASSERT_EQ (spread.contours.size (), nearest.contours.size ());
   EXPECT_GT (meanJump (spread), 2.0 * meanJump (nearest));
   int holeAt = -1, outlineAt = -1;
   for (size_t i = 0; i < spread.contours.size (); ++i) {
      if (spread.contours[i].item == 20) {
         (spread.contours[i].hole >= 0 ? holeAt : outlineAt) = static_cast<int> (i);
      }
   }
   EXPECT_GE (holeAt, 0);
   EXPECT_EQ (outlineAt, holeAt + 1); // right after its hole, still warm
}

TEST (CutPlanner, CommonLinesAreCutOnce)
{
   using namespace nestalis;
   const i64 k = Config::SCALE;
   // Two 50 x 50 squares one kerf (0.2 mm) apart: their compensated paths share an edge.
   const i64 gap = static_cast<i64> (0.2 * k);
   std::vector<Polygon> parts {Polygon {Ring {{0, 0}, {50 * k, 0}, {50 * k, 50 * k}, {0, 50 * k}}, {}},
                               Polygon {Ring {{50 * k + gap, 0}, {100 * k + gap, 0}, {100 * k + gap, 50 * k}, {50 * k + gap, 50 * k}}, {}}};
   CutParams params;
   params.leadIn = 0.0;
   params.kerf = 0.2;
   const CutSheetPlan apart = CutPlanner::plan (parts, params);
   params.commonLine = true;
   const CutSheetPlan common = CutPlanner::plan (parts, params);
   EXPECT_NEAR (apart.cutLength - common.cutLength, 50.2, 0.3);
   EXPECT_NEAR (common.sharedLength, 50.2, 0.3);
   EXPECT_LT (common.seconds, apart.seconds);
   EXPECT_EQ (common.pierces, 2);
   for (size_t i = 1; i < common.steps.size (); ++i) {
      EXPECT_NEAR (common.steps[i].t0, common.steps[i - 1].t1, 1e-9);
      EXPECT_NEAR (common.steps[i].from.x, common.steps[i - 1].to.x, 1e-9);
   }
   const std::string code = CutPlanner::gcode ({common}, params, 60.0, "t");
   EXPECT_NE (code.find ("M5 (common line)"), std::string::npos);
   // Parts far apart: nothing shared.
   for (Point &p : parts[1].outer) {
      p.x += 20 * k;
   }
   EXPECT_NEAR (CutPlanner::plan (parts, params).sharedLength, 0.0, 1e-9);
}


// The skeleton chopped up: lines both ways that never touch a part, and pieces in between.
TEST (CutPlanner, SkeletonCutsKeepOffTheParts)
{
   const std::vector<Polygon> parts {square (20, 20, 60), square (120, 20, 60), square (220, 20, 60)};
   const i64 S = Config::SCALE;
   const Box area {0, 0, 300 * S, 100 * S};
   const double clearance = 1.0;
   const auto cuts = CutPlanner::skeletonCuts (parts, area, 50.0, clearance);
   ASSERT_FALSE (cuts.empty ());
   int vertical = 0, horizontal = 0;
   for (const auto &[a, b] : cuts) {
      const bool v = std::fabs (a.x - b.x) < 1e-9;
      (v ? vertical : horizontal)++;
      EXPECT_TRUE (v || std::fabs (a.y - b.y) < 1e-9); // straight across
      EXPECT_GE (std::hypot (b.x - a.x, b.y - a.y), 10.0);
      // No point of the cut comes within the clearance of a part.
      for (int k = 0; k <= 20; ++k) {
         const double x = a.x + (b.x - a.x) * k / 20.0, y = a.y + (b.y - a.y) * k / 20.0;
         for (const Polygon &p : parts) {
            const Box box = Geometry::boundingBox (p.outer);
            const double dx = std::max ({box.min_x / double (S) - x, 0.0, x - box.max_x / double (S)});
            const double dy = std::max ({box.min_y / double (S) - y, 0.0, y - box.max_y / double (S)});
            EXPECT_GE (std::hypot (dx, dy), clearance - 0.01);
         }
      }
   }
   // x = 50, 150, 250 cross the parts (two pieces each); x = 100, 200 run clear in the gaps.
   EXPECT_EQ (vertical, 3 * 2 + 2);
   // y = 50 crosses all three parts: pieces before, between and after them.
   EXPECT_EQ (horizontal, 4);
   // Appended to a plan, each piece is a cut of its own (item -2), after the parts.
   CutParams params;
   CutSheetPlan plan = CutPlanner::plan (parts, params);
   const size_t before = plan.contours.size ();
   for (const auto &[a, b] : cuts) {
      CutPlanner::appendLine (plan, a, b, params, {}, -2);
   }
   ASSERT_EQ (plan.contours.size (), before + cuts.size ());
   EXPECT_EQ (plan.contours.back ().item, -2);
   const std::string g = CutPlanner::gcode ({plan}, params, 100.0, "t");
   EXPECT_NE (g.find ("skeleton cut"), std::string::npos);
   // No step: nothing.
   EXPECT_TRUE (CutPlanner::skeletonCuts (parts, area, 0.0, clearance).empty ());
}
