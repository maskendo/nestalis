// Tests of the functions behind manual placement: Placement::nearestFreePosition / isFree and
// Geometry::overlapArea. Results are checked against brute force with exact boolean operations.

#include "nestalis/Config.hpp"
#include "nestalis/Geometry.hpp"
#include "nestalis/NfpEngine.hpp"
#include "nestalis/Placement.hpp"

#include "clipper2/clipper.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <random>
#include <vector>

using namespace nestalis;

namespace
{
constexpr i64 S = Config::SCALE;
constexpr double UNIT2 = static_cast<double> (S) * static_cast<double> (S);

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

Polygon poly (Pts outer)
{
   Polygon p;
   p.outer = ring (outer);
   return p;
}

Polygon rect (double x, double y, double w, double h)
{
   return poly ({{x, y}, {x + w, y}, {x + w, y + h}, {x, y + h}});
}

Polygon frame (double x, double y, double size, double wall)
{
   Polygon f = rect (x, y, size, size);
   f.holes.push_back (ring ({{x + wall, y + wall}, {x + wall, y + size - wall}, {x + size - wall, y + size - wall}, {x + size - wall, y + wall}}));
   return f;
}

struct Scene {
   Box sheet;
   std::vector<Polygon> placed; // already translated
   i64 spacing;
};

/// Forbidden regions and inner-fit box of `moving` in `scene`, as the GUI computes them.
void prepare (const Scene &scene, const Polygon &moving, std::vector<Polygon> &forbidden, Box &fit, bool &fits)
{
   forbidden.clear ();
   for (const Polygon &p : scene.placed) {
      for (const Polygon &n : NfpEngine::outerNfp (moving, p, scene.spacing)) {
         forbidden.push_back (n);
      }
   }
   const auto box = Placement::innerFitBox (Geometry::boundingBox (moving.outer), scene.sheet);
   fits = box.has_value ();
   if (box) {
      fit = *box;
   }
}

/// Brute force: is `moving` at t clear of every placed part (with clearance) and inside the sheet?
bool clearlyValid (const Scene &scene, const Polygon &moving, i64 tx, i64 ty, double tolerance)
{
   const Polygon m = Geometry::translatePoly (moving, tx, ty);
   const Box b = Geometry::boundingBox (m.outer);
   if (b.min_x < scene.sheet.min_x || b.max_x > scene.sheet.max_x || b.min_y < scene.sheet.min_y || b.max_y > scene.sheet.max_y) {
      return false;
   }
   Polygon grown = m;
   if (scene.spacing > 0) {
      using namespace Clipper2Lib;
      Paths64 solid;
      Path64 o;
      for (size_t i = 0; i + 1 < m.outer.size (); ++i) {
         o.emplace_back (m.outer[i].x, m.outer[i].y);
      }
      if (Area (o) < 0) {
         std::reverse (o.begin (), o.end ());
      }
      solid.push_back (o);
      const Paths64 g = InflatePaths (solid, static_cast<double> (scene.spacing) - 2.0, JoinType::Round, EndType::Polygon);
      grown = Polygon {};
      for (const auto &v : g.front ()) {
         grown.outer.push_back (nestalis::Point {v.x, v.y});
      }
   }
   for (const Polygon &p : scene.placed) {
      if (static_cast<double> (Geometry::overlapArea (grown, p)) > tolerance) {
         return false;
      }
   }
   return true;
}
} // namespace

// ------------------------------------------------------------------------------- overlapArea

TEST (Geometry, OverlapArea)
{
   EXPECT_NEAR (static_cast<double> (Geometry::overlapArea (rect (0, 0, 10, 10), rect (5, 5, 10, 10))), 25.0 * UNIT2, 1.0);
   EXPECT_EQ (Geometry::overlapArea (rect (0, 0, 10, 10), rect (10, 0, 10, 10)), 0.0L); // touching only
   EXPECT_EQ (Geometry::overlapArea (rect (0, 0, 10, 10), rect (30, 0, 10, 10)), 0.0L);
   // A part inside the hole of a frame does not overlap it.
   EXPECT_EQ (Geometry::overlapArea (frame (0, 0, 100, 20), rect (30, 30, 40, 40)), 0.0L);
   // ...but one crossing the frame wall does.
   EXPECT_NEAR (static_cast<double> (Geometry::overlapArea (frame (0, 0, 100, 20), rect (70, 30, 20, 20))), 200.0 * UNIT2, 1.0);
   // Orientation and ring closure do not matter.
   Polygon cw = rect (5, 5, 10, 10);
   std::reverse (cw.outer.begin (), cw.outer.end ());
   cw.outer.pop_back ();
   EXPECT_NEAR (static_cast<double> (Geometry::overlapArea (rect (0, 0, 10, 10), cw)), 25.0 * UNIT2, 1.0);
}

// ------------------------------------------------------------------------------- nearestFree

TEST (Placement, NearestFree_KeepsAFreeDesiredPosition)
{
   const Box fit {0, 0, 100 * S, 100 * S};
   const Point p {37 * S, 12 * S};
   const auto q = Placement::nearestFreePosition (fit, {}, p);
   ASSERT_TRUE (q.has_value ());
   EXPECT_EQ (*q, p);
   EXPECT_TRUE (Placement::isFree (fit, {}, p));
}

TEST (Placement, NearestFree_ClampsIntoTheSheet)
{
   const Box fit {0, 0, 100 * S, 50 * S};
   const auto q = Placement::nearestFreePosition (fit, {}, Point {-30 * S, 70 * S});
   ASSERT_TRUE (q.has_value ());
   EXPECT_EQ (*q, (Point {0, 50 * S}));
   EXPECT_FALSE (Placement::isFree (fit, {}, Point {-1, 0}));
}

TEST (Placement, NearestFree_SlidesOutOfAnObstacleToTheClosestSide)
{
   // A 10x10 part dropped over a 40x40 square at [100,140]^2: forbidden translations (90,140)^2.
   const Polygon moving = rect (0, 0, 10, 10);
   const Polygon obstacle = rect (100, 100, 40, 40);
   const Box fit {0, 0, 290 * S, 290 * S};
   const std::vector<Polygon> forb = NfpEngine::outerNfp (moving, obstacle, 0);

   const auto q = Placement::nearestFreePosition (fit, forb, Point {135 * S, 120 * S}); // 5 from the right side
   ASSERT_TRUE (q.has_value ());
   EXPECT_EQ (*q, (Point {140 * S, 120 * S}));
   EXPECT_TRUE (Placement::isFree (fit, forb, *q)); // touching is allowed
   EXPECT_FALSE (Placement::isFree (fit, forb, Point {135 * S, 120 * S}));
}

TEST (Placement, NearestFree_AllowsDroppingInsideAHole)
{
   const Polygon moving = rect (0, 0, 20, 20);
   const Polygon f = frame (100, 100, 100, 20); // 60x60 window at [120,180]^2
   const Box fit {0, 0, 480 * S, 480 * S};
   const std::vector<Polygon> forb = NfpEngine::outerNfp (moving, f, 0);

   // Dropped in the middle of the window: valid as is.
   const Point centre {140 * S, 140 * S};
   const auto q = Placement::nearestFreePosition (fit, forb, centre);
   ASSERT_TRUE (q.has_value ());
   EXPECT_EQ (*q, centre);

   // Dropped half on the wall, closer to the inside: it slides into the window.
   const auto r = Placement::nearestFreePosition (fit, forb, Point {115 * S, 140 * S});
   ASSERT_TRUE (r.has_value ());
   EXPECT_EQ (*r, (Point {120 * S, 140 * S}));
}

TEST (Placement, NearestFree_NulloptWhenThereIsNoRoom)
{
   const Polygon moving = rect (0, 0, 60, 60);
   const Box sheet {0, 0, 100 * S, 100 * S};
   const auto fit = Placement::innerFitBox (Geometry::boundingBox (moving.outer), sheet);
   ASSERT_TRUE (fit.has_value ());
   const std::vector<Polygon> forb = NfpEngine::outerNfp (moving, rect (30, 30, 40, 40), 0);
   EXPECT_FALSE (Placement::nearestFreePosition (*fit, forb, Point {10 * S, 10 * S}).has_value ());
}

TEST (Placement, NearestFree_FindsExactFitSlots)
{
   // Two 40-wide parts leave exactly 20 mm between them in a 100x20 strip: the 20x20 part has a
   // single valid position (zero-area slot) and must still be found.
   const Polygon moving = rect (0, 0, 20, 20);
   const Box sheet {0, 0, 100 * S, 20 * S};
   const auto fit = Placement::innerFitBox (Geometry::boundingBox (moving.outer), sheet);
   ASSERT_TRUE (fit.has_value ());
   std::vector<Polygon> forb;
   for (const Polygon &p : {rect (0, 0, 40, 20), rect (60, 0, 40, 20)}) {
      for (const Polygon &n : NfpEngine::outerNfp (moving, p, 0)) {
         forb.push_back (n);
      }
   }
   const auto q = Placement::nearestFreePosition (*fit, forb, Point {5 * S, 0});
   ASSERT_TRUE (q.has_value ());
   EXPECT_EQ (*q, (Point {40 * S, 0}));
}

TEST (Placement, NearestFree_MatchesBruteForce)
{
   // Random scenes of mixed shapes, with clearance. The answer must be valid and no sampled
   // valid position may be closer to the target.
   std::mt19937 rng (2024);
   std::uniform_real_distribution<double> u (0.0, 1.0);
   const std::vector<Polygon> shapes = {
      rect (0, 0, 30, 18), poly ({{0, 0}, {40, 0}, {40, 10}, {10, 10}, {10, 30}, {0, 30}}), poly ({{0, 0}, {36, 0}, {12, 30}}),
      frame (0, 0, 50, 10), poly ({{0, 0}, {50, 0}, {50, 35}, {38, 35}, {38, 12}, {12, 12}, {12, 35}, {0, 35}})};

   int cases = 0, checkedSamples = 0;
   for (int scene_i = 0; scene_i < 12; ++scene_i) {
      Scene scene;
      scene.sheet = Box {0, 0, 200 * S, 140 * S};
      scene.spacing = (scene_i % 2) * 3 * S;
      for (int k = 0; k < 6; ++k) {
         const Polygon &s = shapes[rng () % shapes.size ()];
         const Polygon r = Geometry::rotatePoly (s, 90.0 * (rng () % 4));
         const Box b = Geometry::boundingBox (r.outer);
         const i64 tx = static_cast<i64> (u (rng) * 150 * S) - b.min_x, ty = static_cast<i64> (u (rng) * 100 * S) - b.min_y;
         scene.placed.push_back (Geometry::translatePoly (r, tx, ty)); // may overlap each other: irrelevant
      }
      for (int m = 0; m < 4; ++m) {
         const Polygon moving = Geometry::rotatePoly (shapes[rng () % shapes.size ()], 90.0 * (rng () % 4));
         std::vector<Polygon> forb;
         Box fit {};
         bool fits = false;
         prepare (scene, moving, forb, fit, fits);
         ASSERT_TRUE (fits);

         // Valid sample positions, used to check optimality.
         std::vector<Point> samples;
         for (int k = 0; k < 400; ++k) {
            const Point p {fit.min_x + static_cast<i64> (u (rng) * static_cast<double> (fit.max_x - fit.min_x)),
                           fit.min_y + static_cast<i64> (u (rng) * static_cast<double> (fit.max_y - fit.min_y))};
            if (clearlyValid (scene, moving, p.x, p.y, 0.0)) {
               samples.push_back (p);
            }
         }

         for (int t = 0; t < 6; ++t) {
            const Point target {static_cast<i64> ((u (rng) * 240 - 20) * S), static_cast<i64> ((u (rng) * 180 - 20) * S)};
            const auto q = Placement::nearestFreePosition (fit, forb, target);
            if (!q) {
               EXPECT_TRUE (samples.empty ());
               continue;
            }
            ++cases;
            EXPECT_TRUE (clearlyValid (scene, moving, q->x, q->y, 0.05 * UNIT2)) << "scene " << scene_i;
            const double d = std::hypot (static_cast<double> (q->x - target.x), static_cast<double> (q->y - target.y));
            for (const Point &s : samples) {
               ++checkedSamples;
               const double ds = std::hypot (static_cast<double> (s.x - target.x), static_cast<double> (s.y - target.y));
               ASSERT_LE (d, ds + 3.0) << "a valid position closer than the answer exists (scene " << scene_i << ")";
            }
         }
      }
   }
   EXPECT_GT (cases, 200);
   EXPECT_GT (checkedSamples, 20000);
}
