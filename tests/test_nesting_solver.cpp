// NestingSolver tests. Every solution is verified independently with exact boolean operations:
// no two placed parts overlap, every part is inside the sheet, clearances are respected.

#include "nestalis/Config.hpp"
#include "nestalis/GaEngine.hpp"
#include "nestalis/Geometry.hpp"
#include "nestalis/NestingSolver.hpp"
#include "nestalis/Placement.hpp"

#include "clipper2/clipper.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <numeric>
#include <random>
#include <string>
#include <utility>
#include <set>
#include <vector>

using namespace nestalis;

namespace
{
constexpr i64 S = Config::SCALE;
constexpr double UNIT2 = static_cast<double> (S) * static_cast<double> (S);
// Intersection points are rounded to the integer grid (1e-4 user units), so slivers of
// (edge length) x (1 internal unit) are possible. 0.05 unit^2 is far below anything visible.
constexpr double AREA_TOL = 0.05 * UNIT2;

using Pts = std::initializer_list<std::pair<double, double>>;

Ring ring (Pts pts)
{
   Ring r;
   for (auto &q : pts) {
      r.push_back (Point {static_cast<i64> (std::llround (q.first * S)), static_cast<i64> (std::llround (q.second * S))});
   }
   r.push_back (r.front ());
   return r;
}

Part part (const std::string &id, Pts outer, int copies = 1)
{
   Part p;
   p.id = id;
   p.copies = copies;
   p.shape.outer = ring (outer);
   return p;
}

Part rectPart (const std::string &id, double w, double h, int copies = 1)
{
   return part (id, {{0, 0}, {w, 0}, {w, h}, {0, h}}, copies);
}

Bin rectBin (double w, double h)
{
   Bin b;
   b.id = "sheet";
   b.boundary.outer = ring ({{0, 0}, {w, 0}, {w, h}, {0, h}});
   return b;
}

Clipper2Lib::Paths64 solid (const Polygon &p)
{
   using namespace Clipper2Lib;
   auto conv = [] (const Ring &r, bool wantPositive) {
      Path64 path;
      for (const auto &q : r) {
         path.emplace_back (q.x, q.y);
      }
      if (path.size () > 1 && path.front () == path.back ()) {
         path.pop_back ();
      }
      if ((Area (path) > 0) != wantPositive) {
         std::reverse (path.begin (), path.end ());
      }
      return path;
   };
   Paths64 out {conv (p.outer, true)};
   for (const auto &h : p.holes) {
      out.push_back (conv (h, false));
   }
   return out;
}

int totalCopies (const std::vector<Part> &parts)
{
   int n = 0;
   for (const auto &p : parts) {
      n += p.copies;
   }
   return n;
}

/// Independent verification of a solution. Returns the number of placed copies checked.
int verify (const std::vector<Part> &parts, const Bin &bin, const NestConfig &cfg, const Solution &sol)
{
   using namespace Clipper2Lib;

   EXPECT_EQ (static_cast<int> (sol.placements.size () + sol.unplaced.size () + sol.fillersLeft.size ()), totalCopies (parts));

   Paths64 sheet = solid (bin.boundary);
   if (cfg.margin > 0) {
      sheet = InflatePaths (sheet, -static_cast<double> (cfg.margin) + 2.0, JoinType::Miter, EndType::Polygon);
   }

   struct Item {
      int bin;
      Paths64 shape;
      Paths64 grown;
      std::string id;
   };
   std::vector<Item> items;
   for (const auto &it : sol.placements) {
      EXPECT_GE (it.binIndex, 0);
      EXPECT_LT (it.binIndex, sol.binsUsed);
      Item item;
      item.bin = it.binIndex;
      item.id = parts[it.partIndex].id;
      item.shape = solid (NestingSolver::placedShape (parts[it.partIndex], it));
      item.grown = cfg.spacing > 0 ? InflatePaths (item.shape, static_cast<double> (cfg.spacing) - 2.0, JoinType::Round,
                                                   EndType::Polygon)
                                   : item.shape;

      // The placed copy has the area of the original part (rotation/translation only).
      EXPECT_NEAR (Area (item.shape), static_cast<double> (Geometry::area (parts[it.partIndex].shape)),
                   1e-6 * Area (item.shape) + 0.1 * UNIT2) // free angles are rounded to the grid
          << item.id;

      // Inside the sheet (shrunk by the margin).
      const double outside = std::abs (Area (Difference (item.shape, sheet, FillRule::NonZero)));
      EXPECT_LE (outside, AREA_TOL) << item.id << " sticks out of the sheet";
      items.push_back (std::move (item));
   }

   // No overlaps (with clearance) between parts on the same sheet.
   for (size_t i = 0; i < items.size (); ++i) {
      for (size_t j = i + 1; j < items.size (); ++j) {
         if (items[i].bin != items[j].bin) {
            continue;
         }
         const double ov = Area (Intersect (items[i].grown, items[j].shape, FillRule::NonZero));
         EXPECT_LE (ov, AREA_TOL) << items[i].id << " overlaps " << items[j].id << " on sheet " << items[i].bin;
      }
   }
   return static_cast<int> (items.size ());
}

std::vector<Part> mixedParts ()
{
   Part frame = rectPart ("frame", 100, 100, 2);
   frame.shape.holes.push_back (ring ({{20, 20}, {20, 80}, {80, 80}, {80, 20}}));
   return {
      rectPart ("rect_a", 120, 60, 3),
      rectPart ("rect_b", 40, 25, 8),
      part ("triangle", {{0, 0}, {60, 0}, {20, 50}}, 5),
      part ("L", {{0, 0}, {80, 0}, {80, 20}, {20, 20}, {20, 60}, {0, 60}}, 4),
      part ("U", {{0, 0}, {60, 0}, {60, 50}, {45, 50}, {45, 15}, {15, 15}, {15, 50}, {0, 50}}, 3),
      part ("star", {{30, 0}, {38, 22}, {60, 22}, {42, 36}, {50, 60}, {30, 45}, {10, 60}, {18, 36}, {0, 22}, {22, 22}}, 4),
      part ("hexagon", {{20, 0}, {50, 0}, {70, 30}, {50, 60}, {20, 60}, {0, 30}}, 4),
      frame,
   };
}
} // namespace

// ---------------------------------------------------------------------------- Placement

TEST (Placement, InnerFitBox)
{
   const Box sheet {0, 0, 200 * S, 120 * S};
   auto fit = Placement::innerFitBox (Box {10 * S, 10 * S, 30 * S, 50 * S}, sheet);
   ASSERT_TRUE (fit.has_value ());
   EXPECT_EQ (fit->min_x, -10 * S);
   EXPECT_EQ (fit->max_x, 170 * S);
   EXPECT_EQ (fit->min_y, -10 * S);
   EXPECT_EQ (fit->max_y, 70 * S);

   EXPECT_FALSE (Placement::innerFitBox (Box {0, 0, 201 * S, 10 * S}, sheet).has_value ());

   auto exact = Placement::innerFitBox (Box {0, 0, 200 * S, 120 * S}, sheet);
   ASSERT_TRUE (exact.has_value ());
   EXPECT_EQ (exact->min_x, exact->max_x);
   EXPECT_EQ (exact->min_y, exact->max_y);
}

TEST (Placement, CandidatesOnEmptySheetAreTheCorners)
{
   const auto c = Placement::candidatePositions (Box {0, 0, 100 * S, 50 * S}, {});
   EXPECT_EQ (c.size (), 4u);
}

TEST (Placement, DegenerateInnerFit_SegmentIsClippedByForbidden)
{
   // Inner-fit is the segment y = 0, x in [0, 100]; the forbidden square covers x in (20, 60).
   Polygon forb;
   forb.outer = ring ({{20, -10}, {60, -10}, {60, 10}, {20, 10}});
   const auto c = Placement::candidatePositions (Box {0, 0, 100 * S, 0}, {forb});
   ASSERT_FALSE (c.empty ());
   for (const auto &p : c) {
      EXPECT_EQ (p.y, 0);
      EXPECT_TRUE (p.x <= 20 * S || p.x >= 60 * S) << p.x;
   }
   auto has = [&] (i64 x) { return std::any_of (c.begin (), c.end (), [&] (const Point &p) { return p.x == x; }); };
   EXPECT_TRUE (has (0));
   EXPECT_TRUE (has (20 * S));
   EXPECT_TRUE (has (60 * S));
   EXPECT_TRUE (has (100 * S));
}

TEST (Placement, AlreadyUnitedForbiddenGivesTheSameCandidates)
{
   // The solver keeps the forbidden region merged and says so (saves merging it again): the
   // candidates must be exactly those of the separate regions, with holes and an exact-fit slot.
   Polygon a, b, c, ring1;
   a.outer = ring ({{10, 10}, {40, 10}, {40, 30}, {10, 30}});
   b.outer = ring ({{40, 10}, {70, 10}, {70, 25}, {40, 25}}); // shares an edge with a
   c.outer = ring ({{20, 35}, {50, 35}, {35, 48}});
   ring1.outer = ring ({{60, 30}, {95, 30}, {95, 49}, {60, 49}});
   ring1.holes.push_back (ring ({{70, 35}, {85, 35}, {85, 44}, {70, 44}}));
   const std::vector<Polygon> forb {a, b, c, ring1};
   const Box fit {0, 0, 100 * S, 50 * S};
   EXPECT_EQ (Placement::candidatePositions (fit, Placement::unite (forb), true), Placement::candidatePositions (fit, forb));
   const Box slot {0, 30 * S, 100 * S, 30 * S}; // a degenerate inner fit (a segment)
   EXPECT_EQ (Placement::candidatePositions (slot, Placement::unite (forb), true), Placement::candidatePositions (slot, forb));
   Polygon fitPoly;
   fitPoly.outer = ring ({{0, 0}, {100, 0}, {100, 50}, {50, 60}, {0, 50}});
   EXPECT_EQ (Placement::candidatePositions ({fitPoly}, Placement::unite (forb), true), Placement::candidatePositions ({fitPoly}, forb));
}

// ---------------------------------------------------------------------------- Solver

TEST (NestingSolver, EmptyInput)
{
   const Solution sol = NestingSolver::solve ({}, rectBin (100, 100));
   EXPECT_TRUE (sol.placements.empty ());
   EXPECT_EQ (sol.binsUsed, 0);
}

TEST (NestingSolver, ExactFitRectanglesFillTheSheet)
{
   // 10 rectangles of 100x50 tile a 200x250 sheet exactly: needs exact-fit positions.
   // (Rotation is fixed: a greedy choice of orientation is not expected to find the tiling.)
   const std::vector<Part> parts {rectPart ("r", 100, 50, 10)};
   const Bin bin = rectBin (200, 250);
   NestConfig cfg;
   cfg.rotations = RotationPolicy::discrete ({0.0});
   const Solution sol = NestingSolver::solve (parts, bin, cfg);

   EXPECT_EQ (verify (parts, bin, cfg, sol), 10);
   EXPECT_EQ (sol.binsUsed, 1);
   EXPECT_TRUE (sol.unplaced.empty ());
   EXPECT_NEAR (sol.utilization, 1.0, 1e-9);
   EXPECT_NEAR (sol.usedWidth, 200.0, 1e-9);
}

TEST (NestingSolver, MixedShapes_NoOverlapAndInsideSheet)
{
   const auto parts = mixedParts ();
   const Bin bin = rectBin (400, 300);
   NestConfig cfg;
   const Solution sol = NestingSolver::solve (parts, bin, cfg);

   EXPECT_EQ (verify (parts, bin, cfg, sol), totalCopies (parts));
   EXPECT_TRUE (sol.unplaced.empty ());
   EXPECT_GE (sol.binsUsed, 1);
   EXPECT_GT (sol.utilization, 0.3);
   EXPECT_LE (sol.utilization, 1.0);
}

TEST (NestingSolver, SpacingAndMarginAreRespected)
{
   const auto parts = mixedParts ();
   const Bin bin = rectBin (400, 300);
   NestConfig cfg;
   cfg.spacing = 5 * S;
   cfg.margin = 10 * S;
   const Solution sol = NestingSolver::solve (parts, bin, cfg);

   EXPECT_EQ (verify (parts, bin, cfg, sol), totalCopies (parts));
   EXPECT_TRUE (sol.unplaced.empty ());
}

TEST (NestingSolver, FreeAngles_NoOverlap)
{
   // Non-orthogonal rotations exercise the rounding paths.
   const auto parts = mixedParts ();
   const Bin bin = rectBin (400, 300);
   NestConfig cfg;
   cfg.rotations = RotationPolicy::discrete ({0.0, 30.0, 45.0, 135.0, 200.0});
   cfg.spacing = 2 * S;
   const Solution sol = NestingSolver::solve (parts, bin, cfg);

   EXPECT_EQ (verify (parts, bin, cfg, sol), totalCopies (parts));
}

TEST (NestingSolver, OpensNewSheetsAndHonoursMaxBins)
{
   const std::vector<Part> parts {rectPart ("sq", 60, 60, 5)};
   const Bin bin = rectBin (100, 100);

   NestConfig cfg;
   Solution sol = NestingSolver::solve (parts, bin, cfg);
   EXPECT_EQ (verify (parts, bin, cfg, sol), 5);
   EXPECT_EQ (sol.binsUsed, 5);

   cfg.maxBins = 2;
   sol = NestingSolver::solve (parts, bin, cfg);
   EXPECT_EQ (verify (parts, bin, cfg, sol), 2);
   EXPECT_EQ (sol.binsUsed, 2);
   EXPECT_EQ (sol.unplaced.size (), 3u);
}

TEST (NestingSolver, PartTooBigIsReportedUnplaced)
{
   const std::vector<Part> parts {rectPart ("huge", 500, 500, 2), rectPart ("ok", 50, 50, 1)};
   const Bin bin = rectBin (200, 100);
   NestConfig cfg;
   const Solution sol = NestingSolver::solve (parts, bin, cfg);

   EXPECT_EQ (verify (parts, bin, cfg, sol), 1);
   EXPECT_EQ (sol.unplaced.size (), 2u);
   EXPECT_EQ (sol.unplaced[0], 0);
   EXPECT_EQ (sol.binsUsed, 1);
}

TEST (NestingSolver, UsesRotationWhenNeeded)
{
   const std::vector<Part> parts {rectPart ("long", 150, 40, 1)};
   const Bin bin = rectBin (50, 200);

   NestConfig fixed;
   fixed.rotations = RotationPolicy::discrete ({0.0});
   EXPECT_EQ (NestingSolver::solve (parts, bin, fixed).unplaced.size (), 1u);

   NestConfig cfg;
   const Solution sol = NestingSolver::solve (parts, bin, cfg);
   ASSERT_EQ (verify (parts, bin, cfg, sol), 1);
   const double deg = sol.placements[0].rotationDeg;
   EXPECT_TRUE (deg == 90.0 || deg == 270.0) << deg;
}

TEST (NestingSolver, PartsKeepTheirGrainDirection)
{
   // A long part that only fits turned, on a sheet where the rest may turn freely.
   Part grain = rectPart ("veta", 150, 40, 1);
   grain.rotations = {0.0, 180.0}; // brushed sheet: along the grain only
   Part free = rectPart ("libre", 150, 40, 1);
   const Bin bin = rectBin (50, 400);
   NestConfig cfg;
   const Solution sol = NestingSolver::solve ({grain, free}, bin, cfg);
   ASSERT_EQ (sol.unplaced.size (), 1u); // the grain part cannot go across
   EXPECT_EQ (sol.placements.size (), 1u);
   EXPECT_TRUE (sol.placements[0].rotationDeg == 90.0 || sol.placements[0].rotationDeg == 270.0);

   // Many copies with mixed rules: none ends up turned the wrong way, and all fit.
   Part along = rectPart ("a", 60, 20, 12);
   along.rotations = {0.0, 180.0};
   Part asDrawn = part ("b", {{0, 0}, {40, 0}, {40, 10}, {10, 30}, {0, 30}}, 8);
   asDrawn.rotations = {0.0};
   const std::vector<Part> parts {along, asDrawn, rectPart ("c", 25, 25, 10)};
   const Bin big = rectBin (300, 200);
   NestConfig many;
   many.timeLimitSec = 0.5;
   const Solution s2 = NestingSolver::solve (parts, big, many);
   EXPECT_EQ (verify (parts, big, many, s2), totalCopies (parts));
   for (const auto &p : s2.placements) {
      const std::string &id = parts[static_cast<size_t> (p.partIndex)].id;
      if (id == "a") {
         EXPECT_TRUE (p.rotationDeg == 0.0 || p.rotationDeg == 180.0) << p.rotationDeg;
      } else if (id == "b") {
         EXPECT_EQ (p.rotationDeg, 0.0);
      }
   }
   // A rule the job does not allow (only 45°): 0° then.
   Part odd = rectPart ("d", 30, 10, 2);
   odd.rotations = {45.0};
   const Solution s3 = NestingSolver::solve ({odd}, big, cfg);
   ASSERT_EQ (s3.placements.size (), 2u);
   EXPECT_EQ (s3.placements[0].rotationDeg, 0.0);
}

TEST (NestingSolver, FirstLayoutAlsoTriesEveryPartTheSameWay)
{
   // Eight 400 × 250 plates on 1000 × 600 sheets: two rows lying down take four per sheet;
   // three stood upright side by side leave no room for a fourth (three sheets).
   const std::vector<Part> parts {rectPart ("placa", 400, 250, 8)};
   const Bin bin = rectBin (1000, 600);
   NestConfig cfg;
   cfg.spacing = 2 * Config::SCALE;
   cfg.margin = 5 * Config::SCALE;
   const Solution sol = NestingSolver::solve (parts, bin, cfg);
   EXPECT_EQ (verify (parts, bin, cfg, sol), 8);
   EXPECT_EQ (sol.binsUsed, 2);
   EXPECT_GE (sol.evaluations, 2);
}

TEST (NestingSolver, Every15Degrees_RightAnglesFirst)
{
   // Every 15° includes the right angles, so it must not do worse than every 90°: the plates of
   // the test above still go four to a sheet, and none of them tilted (a tilted plate leaves
   // wedges that nothing fills).
   const std::vector<Part> parts {rectPart ("placa", 400, 250, 8)};
   const Bin bin = rectBin (1000, 600);
   NestConfig cfg;
   cfg.spacing = 2 * Config::SCALE;
   cfg.margin = 5 * Config::SCALE;
   std::vector<double> every15;
   for (int a = 0; a < 360; a += 15) {
      every15.push_back (a);
   }
   cfg.rotations = RotationPolicy::discrete (every15);
   for (int generations : {0, 20}) {
      cfg.maxGenerations = generations;
      const Solution sol = NestingSolver::solve (parts, bin, cfg);
      EXPECT_EQ (verify (parts, bin, cfg, sol), 8) << generations;
      EXPECT_EQ (sol.binsUsed, 2) << generations;
      for (const auto &it : sol.placements) {
         EXPECT_NEAR (std::fmod (it.rotationDeg, 90.0), 0.0, 1e-9) << generations;
      }
   }
}

TEST (NestingSolver, Every15Degrees_PartThatFitsOnlyTilted)
{
   // A bar longer than the sheet goes across it, tilted; with right angles only it cannot go.
   const std::vector<Part> parts {rectPart ("bar", 1050, 20, 1), rectPart ("plate", 200, 100, 3)};
   const Bin bin = rectBin (1000, 600);
   NestConfig cfg;
   cfg.spacing = 2 * Config::SCALE;
   cfg.margin = 5 * Config::SCALE;
   const Solution square = NestingSolver::solve (parts, bin, cfg);
   EXPECT_EQ (square.unplaced.size (), 1u);

   std::vector<double> every15;
   for (int a = 0; a < 360; a += 15) {
      every15.push_back (a);
   }
   cfg.rotations = RotationPolicy::discrete (every15);
   for (int generations : {0, 20}) { // the first layout alone, and with the search
      cfg.maxGenerations = generations;
      const Solution sol = NestingSolver::solve (parts, bin, cfg);
      EXPECT_EQ (verify (parts, bin, cfg, sol), 4) << generations;
      EXPECT_TRUE (sol.unplaced.empty ()) << generations;
      EXPECT_EQ (sol.binsUsed, 1) << generations;
      for (const auto &it : sol.placements) {
         if (it.partIndex == 0) {
            EXPECT_GT (std::fmod (it.rotationDeg, 90.0), 1e-6) << generations;
         }
      }
   }
}

TEST (NestingSolver, UrgentParts_GoOnTheFirstSheet)
{
   // Biggest first, the 400 × 250 plates fill two sheets and leave no room for the 300 × 200
   // ones, which would open a third. Urgent, these go first: all on the first sheet.
   std::vector<Part> parts {rectPart ("plate", 400, 250, 8), rectPart ("urgent", 300, 200, 4)};
   const Bin bin = rectBin (1000, 600);
   NestConfig cfg;
   cfg.spacing = 2 * S;
   cfg.margin = 5 * S;
   const Solution plain = NestingSolver::solve (parts, bin, cfg);
   int lateUrgent = 0;
   for (const auto &it : plain.placements) {
      lateUrgent += it.partIndex == 1 && it.binIndex > 0 ? 1 : 0;
   }
   EXPECT_GT (lateUrgent, 0); // otherwise the test proves nothing

   parts[1].urgent = true;
   for (int generations : {0, 20}) {
      cfg.maxGenerations = generations;
      const Solution sol = NestingSolver::solve (parts, bin, cfg);
      EXPECT_EQ (verify (parts, bin, cfg, sol), 12) << generations;
      EXPECT_TRUE (sol.unplaced.empty ()) << generations;
      for (const auto &it : sol.placements) {
         if (it.partIndex == 1) {
            EXPECT_EQ (it.binIndex, 0) << generations;
         }
      }
   }
}

TEST (NestingSolver, NestsPartsInsideHolesOfOtherParts)
{
   Part frame = rectPart ("frame", 100, 100, 1);
   frame.shape.holes.push_back (ring ({{20, 20}, {20, 80}, {80, 80}, {80, 20}}));
   const std::vector<Part> parts {frame, rectPart ("inner", 50, 50, 1)};
   const Bin bin = rectBin (100, 100); // the frame fills the sheet: the square only fits in its hole

   NestConfig cfg;
   const Solution sol = NestingSolver::solve (parts, bin, cfg);
   EXPECT_EQ (verify (parts, bin, cfg, sol), 2);
   EXPECT_EQ (sol.binsUsed, 1);
}

TEST (NestingSolver, NonRectangularSheet)
{
   Bin bin;
   bin.boundary.outer = ring ({{0, 0}, {300, 0}, {300, 100}, {120, 100}, {120, 250}, {0, 250}}); // L-shaped remnant
   bin.boundary.holes.push_back (ring ({{40, 40}, {40, 70}, {80, 70}, {80, 40}})); // a defect to avoid
   const auto parts = mixedParts ();

   NestConfig cfg;
   cfg.spacing = 2 * S;
   cfg.margin = 3 * S;
   const Solution sol = NestingSolver::solve (parts, bin, cfg);
   EXPECT_EQ (verify (parts, bin, cfg, sol), static_cast<int> (sol.placements.size ()));
   EXPECT_FALSE (sol.placements.empty ());
}

TEST (NestingSolver, PartsFarFromTheOriginAreHandled)
{
   // Parts read from a drawing keep their original coordinates; the solver must not care.
   Part p = part ("offset", {{1000, 2000}, {1060, 2000}, {1060, 2030}, {1000, 2030}}, 6);
   const std::vector<Part> parts {p};
   const Bin bin = rectBin (200, 100);
   NestConfig cfg;
   const Solution sol = NestingSolver::solve (parts, bin, cfg);
   EXPECT_EQ (verify (parts, bin, cfg, sol), 6);
   EXPECT_EQ (sol.binsUsed, 1);
}

TEST (NestingSolver, IsDeterministic)
{
   const auto parts = mixedParts ();
   const Bin bin = rectBin (400, 300);
   const Solution a = NestingSolver::solve (parts, bin);
   const Solution b = NestingSolver::solve (parts, bin);
   ASSERT_EQ (a.placements.size (), b.placements.size ());
   for (size_t i = 0; i < a.placements.size (); ++i) {
      EXPECT_EQ (a.placements[i].partIndex, b.placements[i].partIndex);
      EXPECT_EQ (a.placements[i].binIndex, b.placements[i].binIndex);
      EXPECT_EQ (a.placements[i].tx, b.placements[i].tx);
      EXPECT_EQ (a.placements[i].ty, b.placements[i].ty);
      EXPECT_EQ (a.placements[i].rotationIndex, b.placements[i].rotationIndex);
   }
}

TEST (NestingSolver, CanBeCancelledThroughProgressCallback)
{
   const std::vector<Part> parts {rectPart ("r", 20, 20, 30)};
   const Bin bin = rectBin (200, 200);
   NestConfig cfg;
   int calls = 0, lastTotal = 0;
   cfg.onProgress = [&] (int done, int total) {
      ++calls;
      lastTotal = total;
      return done < 4;
   };
   const Solution sol = NestingSolver::solve (parts, bin, cfg);
   EXPECT_TRUE (sol.cancelled);
   EXPECT_EQ (calls, 4);
   EXPECT_EQ (lastTotal, 30);
   EXPECT_EQ (sol.placements.size (), 4u);
}

// ---------------------------------------------------------------------------- optimisation

TEST (NestingSolver, Optimisation_IsValidAndNeverWorseThanTheFirstLayout)
{
   const auto parts = mixedParts ();
   const Bin bin = rectBin (400, 300);
   NestConfig cfg;
   cfg.spacing = 2 * S;
   const Solution first = NestingSolver::solve (parts, bin, cfg);

   int improvements = 0, generations = 0;
   double lastReported = 1e300;
   cfg.maxGenerations = 12;
   cfg.threads = 2;
   cfg.onImproved = [&] (const Solution &sol, int) {
      ++improvements;
      EXPECT_LT (sol.fitness, lastReported); // strictly better every time
      lastReported = sol.fitness;
   };
   cfg.onGeneration = [&] (int generation, int) { generations = generation; };
   const Solution best = NestingSolver::solve (parts, bin, cfg);

   EXPECT_EQ (verify (parts, bin, cfg, best), totalCopies (parts));
   EXPECT_LE (best.fitness, first.fitness);
   EXPECT_GE (improvements, 1); // the first layout is always reported
   EXPECT_EQ (generations, 12);
   EXPECT_GT (best.evaluations, 12);
   EXPECT_DOUBLE_EQ (best.fitness, lastReported);
}

TEST (NestingSolver, Optimisation_IsDeterministicForASeed)
{
   const auto parts = mixedParts ();
   const Bin bin = rectBin (400, 300);
   NestConfig cfg;
   cfg.maxGenerations = 6;
   cfg.seed = 7;

   cfg.threads = 1;
   const Solution a = NestingSolver::solve (parts, bin, cfg);
   cfg.threads = 3; // the number of threads must not change the answer
   const Solution b = NestingSolver::solve (parts, bin, cfg);

   ASSERT_EQ (a.placements.size (), b.placements.size ());
   EXPECT_DOUBLE_EQ (a.fitness, b.fitness);
   for (size_t i = 0; i < a.placements.size (); ++i) {
      EXPECT_EQ (a.placements[i].partIndex, b.placements[i].partIndex);
      EXPECT_EQ (a.placements[i].tx, b.placements[i].tx);
      EXPECT_EQ (a.placements[i].ty, b.placements[i].ty);
      EXPECT_EQ (a.placements[i].rotationIndex, b.placements[i].rotationIndex);
   }
}

TEST (NestingSolver, Optimisation_SheetBySheet_IsValidDeterministicAndNeverWorse)
{
   // Small sheets: several of them, so the sheet-by-sheet search fixes sheets and fills the rest.
   const auto parts = mixedParts ();
   const Bin bin = rectBin (200, 150);
   NestConfig cfg;
   cfg.spacing = 2 * S;
   cfg.margin = 3 * S;
   const Solution first = NestingSolver::solve (parts, bin, cfg);
   ASSERT_GE (first.binsUsed, 3);

   cfg.maxGenerations = 40;
   cfg.seed = 3;
   int generations = 0;
   cfg.onGeneration = [&] (int generation, int) { generations = generation; };
   cfg.threads = 1;
   const Solution a = NestingSolver::solve (parts, bin, cfg);
   EXPECT_EQ (generations, 40);
   cfg.threads = 4;
   const Solution b = NestingSolver::solve (parts, bin, cfg);

   EXPECT_EQ (verify (parts, bin, cfg, a), totalCopies (parts));
   EXPECT_TRUE (a.unplaced.empty ());
   EXPECT_LE (a.fitness, first.fitness);
   ASSERT_EQ (a.placements.size (), b.placements.size ());
   EXPECT_DOUBLE_EQ (a.fitness, b.fitness);
   for (size_t i = 0; i < a.placements.size (); ++i) {
      EXPECT_EQ (a.placements[i].binIndex, b.placements[i].binIndex);
      EXPECT_EQ (a.placements[i].tx, b.placements[i].tx);
      EXPECT_EQ (a.placements[i].ty, b.placements[i].ty);
   }
   // Every copy appears exactly once.
   std::set<std::pair<int, int>> seen;
   for (const auto &it : a.placements) {
      EXPECT_TRUE (seen.emplace (it.partIndex, it.copyIndex).second);
   }
}

TEST (NestingSolver, Optimisation_PartsThatNeverFitStayUnplaced)
{
   std::vector<Part> parts = mixedParts ();
   parts.push_back (rectPart ("too_big", 500, 50, 2));
   const Bin bin = rectBin (200, 150);
   NestConfig cfg;
   cfg.maxGenerations = 10;
   const Solution sol = NestingSolver::solve (parts, bin, cfg);
   EXPECT_EQ (sol.unplaced.size (), 2u);
   EXPECT_EQ (verify (parts, bin, cfg, sol), totalCopies (parts) - 2);
}

TEST (NestingSolver, Optimisation_RespectsTheSheetLimit)
{
   const auto parts = mixedParts ();
   const Bin bin = rectBin (200, 150);
   NestConfig cfg;
   cfg.maxBins = 2;
   const Solution first = NestingSolver::solve (parts, bin, cfg);
   cfg.maxGenerations = 20;
   const Solution sol = NestingSolver::solve (parts, bin, cfg);
   EXPECT_LE (sol.binsUsed, 2);
   EXPECT_FALSE (sol.unplaced.empty ());
   EXPECT_LE (sol.fitness, first.fitness);
   EXPECT_EQ (verify (parts, bin, cfg, sol), totalCopies (parts) - static_cast<int> (sol.unplaced.size ()));
}

TEST (NestingSolver, Optimisation_StopsOnRequestAndKeepsAValidLayout)
{
   const auto parts = mixedParts ();
   const Bin bin = rectBin (400, 300);
   NestConfig cfg;
   cfg.timeLimitSec = 60.0; // would run for a minute...
   int generations = 0;
   cfg.onGeneration = [&] (int generation, int) { generations = generation; };
   cfg.shouldStop = [&] { return generations >= 2; }; // ...but is stopped after two generations
   const Solution sol = NestingSolver::solve (parts, bin, cfg);

   EXPECT_LE (generations, 3);
   EXPECT_FALSE (sol.cancelled);
   EXPECT_EQ (verify (parts, bin, cfg, sol), totalCopies (parts));
}

TEST (NestingSolver, DensityIsMeasuredOverTheUsedLength)
{
   // One 100x100 square on a 400x100 sheet: a quarter of the sheet, but all of the used length.
   const std::vector<Part> parts {rectPart ("sq", 100, 100, 1)};
   const Solution sol = NestingSolver::solve (parts, rectBin (400, 100));
   EXPECT_NEAR (sol.utilization, 0.25, 1e-9);
   EXPECT_NEAR (sol.density, 1.0, 1e-9);
   EXPECT_NEAR (sol.fitness, 0.25, 1e-9);
}

// ---------------------------------------------------------------------------- GaEngine

namespace
{
bool isPermutation (const std::vector<int> &v)
{
   std::vector<int> sorted = v;
   std::sort (sorted.begin (), sorted.end ());
   for (size_t i = 0; i < sorted.size (); ++i) {
      if (sorted[i] != static_cast<int> (i)) {
         return false;
      }
   }
   return true;
}
} // namespace

TEST (GaEngine, CrossoverAndMutationKeepPermutations)
{
   std::mt19937 rng (3);
   GaParams params;
   params.rotations = 4;
   auto pop = GaEngine::initialize (17, 6, 11);
   ASSERT_EQ (pop.size (), 6u);
   for (int round = 0; round < 200; ++round) {
      Individual child = GaEngine::crossover (pop[rng () % pop.size ()], pop[rng () % pop.size ()], rng);
      GaEngine::mutate (child, rng, params);
      ASSERT_TRUE (isPermutation (child.order));
      ASSERT_EQ (child.rotIndex.size (), 17u);
      for (int r : child.rotIndex) {
         ASSERT_GE (r, -1);
         ASSERT_LT (r, 4);
      }
      EXPECT_FALSE (child.evaluated);
      pop[rng () % pop.size ()] = child;
   }
}

TEST (GaEngine, EvaluateOnlyRunsUnevaluatedIndividuals)
{
   auto pop = GaEngine::initialize (5, 8, 1);
   pop[0].evaluated = true;
   pop[0].fitness = 42.0;
   const auto fitness = [] (const Individual &ind) { return static_cast<double> (ind.order[0]); };
   EXPECT_EQ (GaEngine::evaluate (pop, fitness, 3), 7);
   EXPECT_DOUBLE_EQ (pop[0].fitness, 42.0);
   for (const auto &ind : pop) {
      EXPECT_TRUE (ind.evaluated);
   }
   EXPECT_EQ (GaEngine::evaluate (pop, fitness, 3), 0);
}

TEST (GaEngine, EvolveKeepsTheBestAndFindsASortedOrder)
{
   // Toy problem: the fitness counts how far each gene is from its sorted position.
   const auto fitness = [] (const Individual &ind) {
      double f = 0.0;
      for (size_t i = 0; i < ind.order.size (); ++i) {
         f += std::abs (ind.order[i] - static_cast<int> (i));
      }
      return f;
   };
   std::mt19937 rng (5);
   GaParams params;
   auto pop = GaEngine::initialize (12, 30, 9);
   GaEngine::evaluate (pop, fitness, 1);
   double best = 1e300;
   for (const auto &ind : pop) {
      best = std::min (best, ind.fitness);
   }
   const double start = best;
   for (int g = 0; g < 150; ++g) {
      GaEngine::evolve (pop, rng, params);
      GaEngine::evaluate (pop, fitness, 1);
      double now = 1e300;
      for (const auto &ind : pop) {
         ASSERT_TRUE (isPermutation (ind.order));
         now = std::min (now, ind.fitness);
      }
      ASSERT_LE (now, best); // elitism: never loses the best individual
      best = now;
   }
   EXPECT_LT (best, start / 4.0);
}

TEST (Geometry, RotatePolyQuarterTurnsAreExact)
{
   Polygon p;
   p.outer = ring ({{0, 0}, {30, 0}, {30, 10}, {0, 10}});
   const Polygon r90 = Geometry::rotatePoly (p, 90.0);
   EXPECT_EQ (r90.outer[1].x, 0);
   EXPECT_EQ (r90.outer[1].y, 30 * S);
   const Polygon r360 = Geometry::rotatePoly (Geometry::rotatePoly (p, 270.0), 90.0);
   EXPECT_EQ (r360.outer, p.outer);
   EXPECT_NEAR (static_cast<double> (Geometry::area (Geometry::rotatePoly (p, 37.0))), 300.0 * UNIT2, 0.01 * UNIT2);
}


// Filler parts go only into the space the others leave, never on a sheet of their own.
TEST (NestingSolver, FillerPartsOnlyUseTheSpaceLeft)
{
   Part filler = rectPart ("washer", 90, 90, 200);
   filler.filler = true;
   const std::vector<Part> parts {rectPart ("plate", 400, 250, 3), filler};
   const Bin bin = rectBin (1000, 600);
   NestConfig cfg;
   cfg.spacing = 2 * S;
   const Solution sol = NestingSolver::solve (parts, bin, cfg);
   verify (parts, bin, cfg, sol);
   EXPECT_EQ (sol.binsUsed, 1);
   EXPECT_TRUE (sol.unplaced.empty ()); // the fillers that did not fit are not "unplaced"
   int plates = 0, washers = 0;
   for (const auto &it : sol.placements) {
      (it.partIndex == 0 ? plates : washers)++;
   }
   EXPECT_EQ (plates, 3);
   // 600 000 mm² of sheet, 300 000 of plates: room for a few dozen 90 × 90, far from 200.
   EXPECT_GT (washers, 20);
   EXPECT_LT (washers, 200);
   EXPECT_EQ (static_cast<int> (sol.fillersLeft.size ()), 200 - washers);
   for (int p : sol.fillersLeft) {
      EXPECT_EQ (p, 1);
   }
}

TEST (NestingSolver, FillerPartsNeverOpenASheet)
{
   // The required parts take two sheets: the fillers go on those two and no third one.
   Part filler = rectPart ("small", 30, 30, 500);
   filler.filler = true;
   const std::vector<Part> parts {rectPart ("big", 180, 90, 3), filler};
   const Bin bin = rectBin (200, 200);
   NestConfig cfg;
   const Solution sol = NestingSolver::solve (parts, bin, cfg);
   verify (parts, bin, cfg, sol);
   EXPECT_EQ (sol.binsUsed, 2);
   EXPECT_FALSE (sol.fillersLeft.empty ());
}

TEST (NestingSolver, OnlyFillerPartsFillOneSheet)
{
   Part filler = rectPart ("sq", 40, 40, 100);
   filler.filler = true;
   const std::vector<Part> parts {filler};
   const Bin bin = rectBin (200, 100);
   NestConfig cfg;
   int calls = 0;
   cfg.onImproved = [&] (const Solution &, int) { ++calls; };
   const Solution sol = NestingSolver::solve (parts, bin, cfg);
   EXPECT_EQ (verify (parts, bin, cfg, sol), 10); // 5 × 2 squares of 40 on 200 × 100
   EXPECT_EQ (sol.binsUsed, 1);
   EXPECT_EQ (sol.fillersLeft.size (), 90u);
   EXPECT_GE (calls, 1); // the final layout (with the fillers) is reported too
}
