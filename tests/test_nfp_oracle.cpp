// NfpEngine tests against a brute-force ORACLE.
//
// Instead of checking "the result is not empty", these tests check the property that matters:
// for many translations t, what the NFP says matches the real collision / containment computed
// with exact boolean operations (Clipper2).
//
// Convention: outerNfp(A,B) = { t : A+t overlaps B },  innerNfp(A,C) = { t : A+t inside C }.

#include "nestalis/Config.hpp"
#include "nestalis/Geometry.hpp"
#include "nestalis/NfpEngine.hpp"

#include "clipper2/clipper.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <random>
#include <string>
#include <utility>
#include <vector>

using namespace nestalis;

namespace
{
constexpr i64 S = Config::SCALE;
constexpr double UNIT2 = static_cast<double> (S) * static_cast<double> (S); // 1 user unit^2 in internal coords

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

Polygon moved (const Polygon &p, double dx, double dy)
{
   return Geometry::translatePoly (p, static_cast<i64> (std::llround (dx * S)), static_cast<i64> (std::llround (dy * S)));
}

// Oriented solid region for Clipper (outer +, holes -).
Clipper2Lib::Paths64 solid (const Polygon &p, i64 dx = 0, i64 dy = 0)
{
   using namespace Clipper2Lib;
   auto conv = [&] (const Ring &r, bool wantPositive) {
      Path64 path;
      for (size_t i = 0; i + 1 < r.size (); ++i) {
         path.emplace_back (r[i].x + dx, r[i].y + dy);
      }
      if ((Area (path) > 0) != wantPositive) {
         std::reverse (path.begin (), path.end ());
      }
      return path;
   };
   Paths64 out {conv (p.outer, true)};
   for (auto &h : p.holes) {
      out.push_back (conv (h, false));
   }
   return out;
}

double overlapArea (const Polygon &A, i64 tx, i64 ty, const Polygon &B)
{
   using namespace Clipper2Lib;
   return Area (Intersect (solid (A, tx, ty), solid (B), FillRule::NonZero));
}

double outsideArea (const Polygon &A, i64 tx, i64 ty, const Polygon &C)
{
   using namespace Clipper2Lib;
   return std::abs (Area (Difference (solid (A, tx, ty), solid (C), FillRule::NonZero)));
}

enum class State
{
   Inside,
   On,
   Outside
};

State stateIn (const std::vector<Polygon> &region, i64 x, i64 y)
{
   using namespace Clipper2Lib;
   const Point64 q (x, y);
   bool on = false;
   for (const auto &p : region) {
      auto toPath = [] (const Ring &r) {
         Path64 path;
         for (size_t i = 0; i + 1 < r.size (); ++i) {
            path.emplace_back (r[i].x, r[i].y);
         }
         return path;
      };
      const auto ro = PointInPolygon (q, toPath (p.outer));
      if (ro == PointInPolygonResult::IsOn) {
         on = true;
         continue;
      }
      if (ro == PointInPolygonResult::IsOutside) {
         continue;
      }
      bool inHole = false;
      for (const auto &h : p.holes) {
         const auto rh = PointInPolygon (q, toPath (h));
         if (rh == PointInPolygonResult::IsInside) {
            inHole = true;
         } else if (rh == PointInPolygonResult::IsOn) {
            on = true;
            inHole = true;
         }
      }
      if (!inHole) {
         return State::Inside;
      }
   }
   return on ? State::On : State::Outside;
}

struct Shape {
   std::string name;
   Polygon poly;
};

std::vector<Shape> shapeLibrary ()
{
   Polygon frame = rect (0, 0, 100, 100);
   frame.holes.push_back (ring ({{20, 20}, {20, 80}, {80, 80}, {80, 20}}));
   return {
      {"square10", rect (0, 0, 10, 10)},
      {"square100", rect (0, 0, 100, 100)},
      {"triangle", poly ({{0, 0}, {60, 0}, {20, 50}})},
      {"hexagon", poly ({{20, 0}, {50, 0}, {70, 30}, {50, 60}, {20, 60}, {0, 30}})},
      {"L", poly ({{0, 0}, {40, 0}, {40, 10}, {10, 10}, {10, 30}, {0, 30}})},
      {"U", poly ({{0, 0}, {60, 0}, {60, 50}, {45, 50}, {45, 15}, {15, 15}, {15, 50}, {0, 50}})},
      {"star", poly ({{30, 0}, {38, 22}, {60, 22}, {42, 36}, {50, 60}, {30, 45}, {10, 60}, {18, 36}, {0, 22}, {22, 22}})},
      {"frame_with_hole", frame},
   };
}

void bbox (const std::vector<Polygon> &v, i64 &x0, i64 &y0, i64 &x1, i64 &y1)
{
   x0 = y0 = std::numeric_limits<i64>::max ();
   x1 = y1 = std::numeric_limits<i64>::min ();
   for (auto &p : v) {
      for (auto &q : p.outer) {
         x0 = std::min (x0, q.x);
         y0 = std::min (y0, q.y);
         x1 = std::max (x1, q.x);
         y1 = std::max (y1, q.y);
      }
   }
}
} // namespace

// ---------------------------------------------------------------------------- convention

TEST (NfpOracle, Convention_IsBMinusA_NotReflected)
{
   // A at the origin, B elsewhere: with the standard convention NFP = B (+) (-A).
   // b in [100,120]x[50,70], a in [0,10]^2  ->  t = b - a in [90,120]x[40,70].
   auto nfp = NfpEngine::outerNfp (rect (0, 0, 10, 10), rect (100, 50, 20, 20), 0);
   ASSERT_EQ (nfp.size (), 1u);
   i64 x0, y0, x1, y1;
   bbox (nfp, x0, y0, x1, y1);
   EXPECT_EQ (x0, 90 * S);
   EXPECT_EQ (x1, 120 * S);
   EXPECT_EQ (y0, 40 * S);
   EXPECT_EQ (y1, 70 * S);
}

TEST (NfpOracle, InputOrientationAndClosureDoNotMatter)
{
   // The same geometry given open/closed and CW/CCW must produce the same NFP.
   Polygon a = poly ({{0, 0}, {40, 0}, {40, 10}, {10, 10}, {10, 30}, {0, 30}});
   Polygon b = poly ({{100, 50}, {160, 50}, {130, 100}});
   const auto ref = NfpEngine::outerNfp (a, b, 0);

   Polygon a2 = a, b2 = b;
   a2.outer.pop_back (); // open ring
   std::reverse (a2.outer.begin (), a2.outer.end ()); // clockwise
   std::reverse (b2.outer.begin (), b2.outer.end ());
   const auto alt = NfpEngine::outerNfp (a2, b2, 0);

   ASSERT_EQ (ref.size (), 1u);
   ASSERT_EQ (alt.size (), 1u);
   EXPECT_DOUBLE_EQ (static_cast<double> (std::fabs (Geometry::signedArea (ref[0].outer))),
                     static_cast<double> (std::fabs (Geometry::signedArea (alt[0].outer))));
}

// ---------------------------------------------------------------------------- outer

TEST (NfpOracle, Outer_MatchesBruteForceCollision)
{
   const auto shapes = shapeLibrary ();
   std::mt19937 rng (12345);
   std::uniform_real_distribution<double> ux (-140, 240), uy (-140, 240);

   int falseFree = 0, falseCollision = 0, samples = 0;
   std::string firstBad;

   for (const auto &a : shapes) {
      for (const auto &b : shapes) {
         const Polygon B = moved (b.poly, 50, 40); // B does not sit at the origin
         const auto nfp = NfpEngine::outerNfp (a.poly, B, 0);

         for (int i = 0; i < 2000; ++i) {
            const i64 tx = static_cast<i64> (ux (rng) * S), ty = static_cast<i64> (uy (rng) * S);
            const double ov = overlapArea (a.poly, tx, ty, B);
            const bool collide = ov > 3.0 * UNIT2;
            const bool free_ = ov == 0.0;
            if (!collide && !free_) {
               continue; // borderline case: not judged
            }
            ++samples;
            const State st = stateIn (nfp, tx, ty);
            if (collide && st != State::Inside) {
               ++falseFree; // DANGEROUS: the NFP allows a position that overlaps
               if (firstBad.empty ()) {
                  firstBad = a.name + " vs " + b.name + " (false free)";
               }
            }
            if (free_ && st == State::Inside) {
               ++falseCollision; // conservative, but wastes room
               if (firstBad.empty ()) {
                  firstBad = a.name + " vs " + b.name + " (false collision)";
               }
            }
         }
      }
   }
   EXPECT_GT (samples, 50000);
   EXPECT_EQ (falseFree, 0) << "first failure: " << firstBad;
   EXPECT_EQ (falseCollision, 0) << "first failure: " << firstBad;
}

TEST (NfpOracle, Outer_WithSpacing_KeepsClearance)
{
   // With spacing s, every position outside the NFP must leave A grown by (almost) s clear of B.
   const auto shapes = shapeLibrary ();
   const i64 s = 5 * S;
   std::mt19937 rng (99);
   std::uniform_real_distribution<double> ux (-160, 260), uy (-160, 260);

   int bad = 0, samples = 0;
   std::string firstBad;
   for (const auto &a : shapes) {
      using namespace Clipper2Lib;
      const Paths64 grown = InflatePaths (solid (a.poly), static_cast<double> (s) - 2.0, JoinType::Round, EndType::Polygon);
      for (const auto &b : shapes) {
         const Polygon B = moved (b.poly, 50, 40);
         const auto nfp = NfpEngine::outerNfp (a.poly, B, s);
         for (int i = 0; i < 600; ++i) {
            const i64 tx = static_cast<i64> (ux (rng) * S), ty = static_cast<i64> (uy (rng) * S);
            if (stateIn (nfp, tx, ty) != State::Outside) {
               continue;
            }
            ++samples;
            const double ov = Area (Intersect (TranslatePaths (grown, tx, ty), solid (B), FillRule::NonZero));
            if (ov > 0.01 * UNIT2) {
               ++bad;
               if (firstBad.empty ()) {
                  firstBad = a.name + " vs " + b.name;
               }
            }
         }
      }
   }
   EXPECT_GT (samples, 10000);
   EXPECT_EQ (bad, 0) << "first failure: " << firstBad;
}

TEST (NfpOracle, Outer_NoPhantomHoleWhenMovingIsSmall)
{
   // Before: a small part over a big solid one produced a phantom hole (a "valid" position on top).
   auto nfp = NfpEngine::outerNfp (rect (0, 0, 10, 10), rect (0, 0, 100, 100), 0);
   ASSERT_EQ (nfp.size (), 1u);
   EXPECT_TRUE (nfp[0].holes.empty ());
}

TEST (NfpOracle, Outer_KeepsLegitimatePocket)
{
   // Frame with a 60x60 hole: a part of 10 fits inside (valid position), one of 70 does not.
   Polygon frame = rect (0, 0, 100, 100);
   frame.holes.push_back (ring ({{20, 20}, {20, 80}, {80, 80}, {80, 20}}));

   auto small = NfpEngine::outerNfp (rect (0, 0, 10, 10), frame, 0);
   ASSERT_EQ (small.size (), 1u);
   EXPECT_EQ (small[0].holes.size (), 1u);
   EXPECT_NE (stateIn (small, 40 * S, 40 * S), State::Inside); // fits in the hole

   auto big = NfpEngine::outerNfp (rect (0, 0, 70, 70), frame, 0);
   ASSERT_EQ (big.size (), 1u);
   EXPECT_TRUE (big[0].holes.empty ()); // does not fit: no hole
}

TEST (NfpOracle, Outer_NfpVerticesAreTouchingPositions)
{
   // Placing A at any NFP vertex must leave it touching B, never overlapping.
   const auto shapes = shapeLibrary ();
   for (const auto &a : shapes) {
      for (const auto &b : shapes) {
         const Polygon B = moved (b.poly, 50, 40);
         for (const auto &p : NfpEngine::outerNfp (a.poly, B, 0)) {
            std::vector<const Ring *> rings {&p.outer};
            for (auto &h : p.holes) {
               rings.push_back (&h);
            }
            for (const Ring *r : rings) {
               for (const auto &v : *r) {
                  // tolerance: intersection points are rounded to the integer grid
                  EXPECT_LE (overlapArea (a.poly, v.x, v.y, B), 0.01 * UNIT2) << a.name << " vs " << b.name;
               }
            }
         }
      }
   }
}

// ---------------------------------------------------------------------------- inner

TEST (NfpOracle, Inner_SimpleRectangleNoObstacles)
{
   // Before: returned empty.
   auto ifp = NfpEngine::innerNfp (rect (0, 0, 20, 20), rect (0, 0, 200, 120), 0);
   ASSERT_EQ (ifp.size (), 1u);
   i64 x0, y0, x1, y1;
   bbox (ifp, x0, y0, x1, y1);
   EXPECT_EQ (x0, 0);
   EXPECT_EQ (y0, 0);
   EXPECT_EQ (x1, 180 * S);
   EXPECT_EQ (y1, 100 * S);
}

TEST (NfpOracle, Inner_EmptyWhenPartDoesNotFit)
{
   // Before: returned a "valid" region with negative coordinates.
   const Polygon C = rect (0, 0, 200, 120);
   EXPECT_TRUE (NfpEngine::innerNfp (rect (0, 0, 300, 300), C, 0).empty ());
   EXPECT_TRUE (NfpEngine::innerNfp (rect (0, 0, 250, 10), C, 0).empty ());
}

TEST (NfpOracle, Inner_ExactFitIsNotRepresentable)
{
   // A part equal to the container has ONE valid position (zero area): not a polygon.
   // Documented limitation of innerNfp(); Placement::innerFitBox() covers rectangular sheets.
   EXPECT_TRUE (NfpEngine::innerNfp (rect (0, 0, 200, 120), rect (0, 0, 200, 120), 0).empty ());
}

TEST (NfpOracle, Inner_MatchesBruteForceContainment)
{
   Polygon holed = rect (0, 0, 200, 150);
   holed.holes.push_back (ring ({{60, 60}, {60, 90}, {100, 90}, {100, 60}}));
   const Polygon lshape = poly ({{0, 0}, {200, 0}, {200, 60}, {80, 60}, {80, 160}, {0, 160}});
   const std::vector<std::pair<std::string, Polygon>> containers = {
      {"rect", rect (0, 0, 200, 120)}, {"rect_with_hole", holed}, {"L_container", lshape}};

   const auto shapes = shapeLibrary ();
   std::mt19937 rng (777);
   std::uniform_real_distribution<double> ux (-60, 260), uy (-60, 220);

   int bad = 0, samples = 0, withRegion = 0;
   std::string firstBad;
   for (const auto &c : containers) {
      for (const auto &a : shapes) {
         const auto ifp = NfpEngine::innerNfp (a.poly, c.second, 0);
         withRegion += ifp.empty () ? 0 : 1;
         for (int i = 0; i < 2000; ++i) {
            const i64 tx = static_cast<i64> (ux (rng) * S), ty = static_cast<i64> (uy (rng) * S);
            const double out = outsideArea (a.poly, tx, ty, c.second);
            const bool fits = out < 1.0;
            const bool clearlyNot = out > 3.0 * UNIT2;
            if (!fits && !clearlyNot) {
               continue;
            }
            ++samples;
            const State st = stateIn (ifp, tx, ty);
            if ((fits && st == State::Outside) || (clearlyNot && st != State::Outside)) {
               ++bad;
               if (firstBad.empty ()) {
                  firstBad = a.name + " in " + c.first + (fits ? " (fits, IFP says no)" : " (does not fit, IFP allows it)");
               }
            }
         }
      }
   }
   EXPECT_GT (samples, 40000);
   EXPECT_GT (withRegion, 8); // the test cannot pass vacuously
   EXPECT_EQ (bad, 0) << "first failure: " << firstBad;
}
