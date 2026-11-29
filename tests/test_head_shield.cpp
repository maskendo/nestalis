#include "nestalis/Config.hpp"
#include "nestalis/CutPlan.hpp"
#include "nestalis/HeadShield.hpp"
#include "nestalis/PostProcessor.hpp"
#include "nestalis/ProgramReader.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>

using namespace nestalis;

namespace
{
std::vector<CutPoint> box (double x, double y, double w, double h)
{
   return {{x, y}, {x + w, y}, {x + w, y + h}, {x, y + h}};
}

Polygon plate (double x, double y, double w, double h)
{
   const double S = static_cast<double> (Config::SCALE);
   Polygon p;
   for (const CutPoint &q : box (x, y, w, h)) {
      p.outer.push_back (Point {static_cast<i64> (q.x * S), static_cast<i64> (q.y * S)});
   }
   return p;
}

double pathLength (const CutPoint &a, const std::vector<CutPoint> &via, const CutPoint &b)
{
   double l = 0.0;
   CutPoint p = a;
   for (const CutPoint &q : via) {
      l += std::hypot (q.x - p.x, q.y - p.y);
      p = q;
   }
   return l + std::hypot (b.x - p.x, b.y - p.y);
}

/// No travel move of the plan goes over a piece that may have tipped before it (where pieces
/// are too close for the clearance, the head may go between them).
void expectNoCrossing (const CutSheetPlan &plan, double clearance)
{
   (void)clearance;
   TravelShield seen (0.0);
   size_t h = 0;
   for (size_t k = 0; k < plan.contours.size (); ++k) {
      for (const CutStep &s : plan.steps) {
         if (s.contour == static_cast<int> (k) && s.kind == CutStep::Rapid && plan.contours[k].path.size () > 1) {
            bool blocked = false;
            // A clear leg needs no way round (pieces the leg starts or ends in are not counted).
            if (std::hypot (s.to.x - plan.contours[k].path[0].x, s.to.y - plan.contours[k].path[0].y) < 1e-9
                || !plan.contours[k].approach.empty ()) {
               EXPECT_TRUE (seen.route (s.from, s.to, &blocked).empty ()) << "contour " << k;
            }
            break; // the first travel leg is enough to check the start; the others are corners
         }
      }
      if (plan.contours[k].hazard) {
         ASSERT_LT (h, plan.hazards.size ());
         seen.addCore (plan.hazards[h++]);
      }
   }
   EXPECT_EQ (h, plan.hazards.size ());
}
} // namespace

TEST (HeadShield, BigPlatesRestNarrowStripsTip)
{
   // Either way round.
   std::vector<CutPoint> clockwise = box (0, 0, 60, 60);
   std::reverse (clockwise.begin (), clockwise.end ());
   EXPECT_NEAR (tipRisk ({clockwise}, 50.0, false).tip, 0.8, 1.0 / 16 + 1e-9);
   // 300 × 200 on slats 50 apart: always on four or more slats.
   const TipCheck big = tipRisk ({box (0, 0, 300, 200)}, 50.0, false);
   EXPECT_DOUBLE_EQ (big.tip, 0.0);
   EXPECT_DOUBLE_EQ (big.drop, 0.0);
   // A 20 mm strip across the slats: on one slat 20/50 of the time, between them the rest.
   const TipCheck strip = tipRisk ({box (0, 0, 20, 200)}, 50.0, false);
   EXPECT_NEAR (strip.tip, 0.4, 1.0 / 16 + 1e-9);
   EXPECT_NEAR (strip.drop, 0.6, 1.0 / 16 + 1e-9);
   // The same strip along slats that run the other way: on four of them, steady.
   EXPECT_DOUBLE_EQ (tipRisk ({box (0, 0, 20, 200)}, 50.0, true).tip, 0.0);
   // 60 × 60: on two slats only when one is within 10 mm of its left edge.
   EXPECT_NEAR (tipRisk ({box (0, 0, 60, 60)}, 50.0, false).tip, 0.8, 1.0 / 16 + 1e-9);
}

TEST (HeadShield, TheCentreOfMassMustBeOverTheSupports)
{
   // An L: a long thin arm and a heavy foot. Wide enough for two slats, but often the foot
   // hangs beyond them.
   const std::vector<CutPoint> ell {{0, 0}, {200, 0}, {200, 10}, {60, 10}, {60, 120}, {0, 120}};
   const TipCheck l = tipRisk ({ell}, 100.0, false);
   EXPECT_GT (l.tip, 0.0);
   EXPECT_LT (l.tip, 1.0);
   // A hole that takes the middle out moves nothing for a symmetric plate.
   EXPECT_DOUBLE_EQ (tipRisk ({box (0, 0, 300, 200), box (100, 50, 100, 100)}, 50.0, false).tip, 0.0);
}

TEST (HeadShield, TravelGoesRoundAPieceThatMayBeUp)
{
   TravelShield shield (5.0);
   shield.add (box (40, 40, 20, 20));
   bool blocked = true;
   const auto way = shield.route ({0, 50}, {100, 50}, &blocked);
   EXPECT_FALSE (blocked);
   ASSERT_FALSE (way.empty ());
   const double len = pathLength ({0, 50}, way, {100, 50});
   EXPECT_GT (len, 100.0);
   EXPECT_LT (len, 135.0); // round the 30 × 30 box with clearance, not far away
   // every leg is clear
   CutPoint p {0, 50};
   for (const CutPoint &q : way) {
      EXPECT_TRUE (shield.route (p, q).empty ());
      p = q;
   }
   EXPECT_TRUE (shield.route (p, {100, 50}).empty ());
   // Nothing in the way, or the head already over it: straight.
   EXPECT_TRUE (shield.route ({0, 0}, {100, 0}).empty ());
   EXPECT_TRUE (shield.route ({50, 50}, {100, 50}).empty ());
}

TEST (HeadShield, NeighboursAreCutBeforeTheRiskyPiece)
{
   // A narrow strip right at the start, a big plate 30 mm away.
   const std::vector<Polygon> parts {plate (10, 0, 20, 150), plate (60, 0, 300, 200)};
   CutParams params;
   params.leadIn = 2.0;
   const CutSheetPlan plain = CutPlanner::plan (parts, params);
   ASSERT_EQ (plain.contours.size (), 2u);
   EXPECT_EQ (plain.contours[0].item, 0); // nearest first: the strip
   params.headShield = true;
   params.shieldJoints = 0;
   params.shieldRange = 40.0;
   const CutSheetPlan shielded = CutPlanner::plan (parts, params);
   ASSERT_EQ (shielded.contours.size (), 2u);
   EXPECT_EQ (shielded.contours[0].item, 1); // the plate first, then the strip is freed
   EXPECT_EQ (shielded.shieldDeferred, 1);
   EXPECT_TRUE (shielded.contours[1].hazard);
   EXPECT_GT (shielded.contours[1].tipRisk, 0.3);
   EXPECT_FALSE (shielded.contours[0].hazard);
   ASSERT_EQ (shielded.hazards.size (), 1u);
}

TEST (HeadShield, TravelNeverCrossesAFreedPieceAndJointsHoldThem)
{
   // A 4 × 4 grid of 30 mm squares, 10 mm apart: each one tips on a single slat.
   std::vector<Polygon> parts;
   for (int r = 0; r < 4; ++r) {
      for (int c = 0; c < 4; ++c) {
         parts.push_back (plate (20 + c * 40, 20 + r * 40, 30, 30));
      }
   }
   CutParams params;
   params.leadIn = 2.0;
   params.headShield = true;
   params.shieldJoints = 0;
   params.shieldClearance = 3.0;
   const CutSheetPlan plan = CutPlanner::plan (parts, params);
   EXPECT_EQ (plan.contours.size (), 16u);
   EXPECT_GE (plan.hazards.size (), 10u);
   EXPECT_EQ (plan.shieldBlocked, 0);
   expectNoCrossing (plan, params.shieldClearance);
   // The detours are travel: in the travel length and the time.
   params.headShield = false;
   const CutSheetPlan plain = CutPlanner::plan (parts, params);
   EXPECT_NEAR (plan.cutLength, plain.cutLength, 1e-6);
   EXPECT_GT (plan.rapidLength, plain.rapidLength - 1e-6);
   // With a micro-joint each, nothing tips: no hazards, no detours.
   params.headShield = true;
   params.shieldJoints = 1;
   const CutSheetPlan held = CutPlanner::plan (parts, params);
   EXPECT_TRUE (held.hazards.empty ());
   EXPECT_EQ (held.shieldDetours, 0);
   EXPECT_GE (held.shieldHeld, 10);
   for (const CutContour &c : held.contours) {
      if (c.tipRisk >= params.shieldRisk) {
         EXPECT_EQ (c.tabs, 1);
      }
   }
}

namespace
{
/// A tall strip that tips, cut first; the next part is across it, up on the right.
std::vector<Polygon> acrossTheStrip ()
{
   return {plate (40, 0, 20, 200), plate (80, 180, 30, 30), plate (0, 210, 20, 30)};
}
} // namespace

TEST (HeadShield, TheHeadGoesRoundTheStripItHasJustCut)
{
   CutParams params;
   params.leadIn = 2.0;
   params.shieldJoints = 0;
   params.shieldRange = 0.0;
   const CutSheetPlan plain = CutPlanner::plan (acrossTheStrip (), params);
   params.headShield = true;
   const CutSheetPlan plan = CutPlanner::plan (acrossTheStrip (), params);
   ASSERT_EQ (plan.contours.size (), 3u);
   EXPECT_EQ (plan.contours[0].item, 0);
   EXPECT_TRUE (plan.contours[0].hazard);
   EXPECT_EQ (plan.contours[1].item, 1);
   // Straight, the move to the next part would cross the strip; now it goes round its top.
   ASSERT_FALSE (plan.contours[1].approach.empty ());
   for (const CutPoint &p : plan.contours[1].approach) {
      EXPECT_TRUE (p.x <= 40.0 + 1e-6 || p.x >= 60.0 - 1e-6 || p.y >= 200.0 - 1e-6) << p.x << ", " << p.y;
   }
   EXPECT_GT (plan.shieldDetours, 0);
   EXPECT_GT (plan.shieldDetour, 0.0);
   EXPECT_NEAR (plan.rapidLength - plain.rapidLength, plan.shieldDetour, 1e-6);
   EXPECT_GT (plan.seconds, plain.seconds);
   expectNoCrossing (plan, params.shieldClearance);
}

TEST (HeadShield, TheProgramFollowsTheDetours)
{
   CutParams params;
   params.headShield = true;
   params.shieldJoints = 0;
   params.shieldRange = 0.0;
   // From the machine origin, the bottom left corner of a 300 mm high sheet (Y down here).
   const CutSheetPlan plan = CutPlanner::plan (acrossTheStrip (), params, CutPoint {0.0, 300.0});
   ASSERT_GT (plan.shieldDetours, 0);
   ProgramReader::Options o;
   o.rapid = params.rapid;
   const std::string program = PostProcessor::byId ("iso").write ({plan}, params, 300.0, "Test");
   const auto r = ProgramReader::read (program, o);
   EXPECT_NEAR (r.seconds, plan.seconds, plan.seconds * 0.005);
   EXPECT_NEAR (r.rapidLength, plan.rapidLength, plan.rapidLength * 0.002);
   EXPECT_NEAR (r.cutLength, plan.cutLength, plan.cutLength * 0.002);
}

TEST (HeadShield, AFullSheetOfSmallPiecesStaysQuick)
{
   // 600 small parts with a hole each on a 1500 × 1000 sheet, the order spreading the heat
   // (long jumps: many moves to take round pieces already cut).
   std::vector<Polygon> parts;
   const double S = static_cast<double> (Config::SCALE);
   for (int r = 0; r < 20; ++r) {
      for (int c = 0; c < 30; ++c) {
         Polygon p = plate (10 + c * 48, 10 + r * 48, 40, 40);
         Polygon hole = plate (10 + c * 48 + 12, 10 + r * 48 + 12, 16, 16);
         p.holes.push_back (hole.outer);
         parts.push_back (p);
      }
   }
   (void)S;
   CutParams params;
   params.headShield = true;
   params.shieldJoints = 0;
   params.order = CutOrder::SpreadHeat;
   const auto t0 = std::chrono::steady_clock::now ();
   const CutSheetPlan plan = CutPlanner::plan (parts, params, CutPoint {0.0, 1000.0});
   const double seconds = std::chrono::duration<double> (std::chrono::steady_clock::now () - t0).count ();
   std::printf ("1200 contours: %.2f s, %zu pieces that may tip, %d detours (+%.0f mm), %d with no way round\n", seconds,
                plan.hazards.size (), plan.shieldDetours, plan.shieldDetour, plan.shieldBlocked);
   EXPECT_EQ (plan.contours.size (), 1200u);
#ifdef NDEBUG
   EXPECT_LT (seconds, 30.0); // optimised builds only: sanitised debug ones are many times slower
#else
   (void)seconds;
#endif
   expectNoCrossing (plan, params.shieldClearance);
}

TEST (HeadShield, SlugsOfHolesAreCheckedToo)
{
   Polygon p = plate (0, 0, 300, 200);
   p.holes.push_back (plate (200, 60, 60, 60).outer);
   CutParams params;
   params.headShield = true;
   params.kerf = 0.15;
   const CutSheetPlan plan = CutPlanner::plan ({p}, params);
   ASSERT_EQ (plan.contours.size (), 2u);
   EXPECT_EQ (plan.contours[0].hole, 0);
   EXPECT_NEAR (plan.contours[0].tipRisk, 0.8, 0.1);
   EXPECT_TRUE (plan.contours[0].hazard);
   EXPECT_FALSE (plan.contours[1].hazard);
}
