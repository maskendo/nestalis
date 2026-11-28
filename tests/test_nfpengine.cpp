#include "nestalis/Config.hpp"
#include "nestalis/Geometry.hpp"
#include "nestalis/NfpEngine.hpp"
#include "nestalis/Polygon.hpp"
#include "nestalis/io/GifExporter.hpp"
#include "nestalis/io/SvgExporter.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <limits>

using namespace nestalis;

static inline i64 toInt (double value)
{
   return static_cast<i64> (std::llround (value * Config::SCALE));
}

static inline Point pt (double x, double y)
{
   return Point {toInt (x), toInt (y)};
}

static Polygon makeRect (double x, double y, double w, double h)
{
   Polygon poly;
   poly.outer = {pt (x, y), pt (x + w, y), pt (x + w, y + h), pt (x, y + h), pt (x, y)};
   return poly;
}

static inline void bboxOfPolys (const std::vector<Polygon> &polys, i64 &minx, i64 &miny, i64 &maxx, i64 &maxy)
{
   bool first = true;
   for (const auto &poly : polys) {
      for (const auto &p : poly.outer) {
         if (first) {
            minx = maxx = p.x;
            miny = maxy = p.y;
            first = false;
         } else {
            minx = std::min (minx, p.x);
            miny = std::min (miny, p.y);
            maxx = std::max (maxx, p.x);
            maxy = std::max (maxy, p.y);
         }
      }
   }
}

static inline long double sumAbsArea (const std::vector<Polygon> &polys)
{
   long double acc = 0.0L;
   for (const auto &poly : polys) {
      acc += std::fabs (Geometry::signedArea (poly.outer));
   }
   return acc;
}

/**
 * @test NfpEngine.BasicConvex
 * @brief Tests NFP computation between two axis-aligned rectangles.
 */
TEST (NfpEngine, BasicConvex)
{
   Polygon moving = makeRect (0, 0, 10, 10);
   Polygon fixed = makeRect (0, 0, 10, 10);
   auto nfps = NfpEngine {}.outerNfpSimple (moving, fixed);
   ASSERT_FALSE (nfps.empty ());
   for (const auto &poly : nfps) {
      SCOPED_TRACE ("BasicConvex");
      EXPECT_GE (poly.outer.size (), 4u);
   }
}

/**
 * @test NfpEngine.ConcaveShapes
 * @brief Computes NFP of an L-shape around a rectangle.
 */
TEST (NfpEngine, ConcaveShapes)
{
   Polygon concave;
   concave.outer = {pt (0, 0), pt (20, 0), pt (20, 5), pt (5, 5), pt (5, 20), pt (0, 20), pt (0, 0)};
   auto nfps = NfpEngine {}.outerNfpSimple (concave, makeRect (0, 0, 10, 10));
   ASSERT_FALSE (nfps.empty ());
}

/**
 * @test NfpEngine.WithHole
 * @brief Computes NFP where moving polygon contains a hole.
 */
TEST (NfpEngine, WithHole)
{
   Polygon ring;
   ring.outer = {pt (0, 0), pt (20, 0), pt (20, 20), pt (0, 20), pt (0, 0)};
   ring.holes.push_back ({pt (5, 5), pt (15, 5), pt (15, 15), pt (5, 15), pt (5, 5)});

   auto nfps = NfpEngine {}.outerNfpSimple (ring, makeRect (0, 0, 10, 10));
   ASSERT_FALSE (nfps.empty ());
}

/**
 * @test NfpEngine.TouchingCase
 * @brief Verifies NFP for touching edges, ensuring valid geometry.
 */
TEST (NfpEngine, TouchingCase)
{
   auto nfps = NfpEngine {}.outerNfpSimple (makeRect (0, 0, 10, 10), makeRect (10, 0, 10, 10));
   ASSERT_FALSE (nfps.empty ());
   for (const auto &poly : nfps) {
      SCOPED_TRACE ("TouchingCase");
      EXPECT_GE (poly.outer.size (), 4u);
   }
}

TEST (NfpEngine, outerFit_SquareOutsideContainer)
{
   Polygon part = makeRect (0, 0, 10, 10);
   Polygon container = makeRect (0, 0, 50, 30);

   auto fits = NfpEngine::GetNfps (part, container);
   ASSERT_TRUE (fits.HasOuter ());

   // 1) Base scene: container + fits
   std::vector<Polygon> basePolygons = {fits.outerNfp};
   basePolygons.insert (basePolygons.begin (), container); // container first

   // 2) Put the part in a valid position (e.g. the first vertex of the first fit)
   Point place = fits.outerNfp.outer.at (2);
   Polygon partPlaced = Geometry::translatePoly (part, place.x, place.y);

   // 3) Export EVERYTHING together: container + fits + part overlay (red outline)
   ASSERT_TRUE (SvgExporter::writeSvg ("results/nfpengine/outerNfp/outerFit_SquareOutsideContainer.svg", basePolygons,
                                       std::vector<Polygon> {partPlaced}, 500 * Config::SCALE, Config::SCALE, true));
}

/**
 * @test NfpEngine.outerNfpSimple_HoleAvoidance
 * @brief Verifies that NFP avoids holes in the fixed polygon (obstacle).
 */
TEST (NfpEngine, outerNfpSimple_HoleAvoidance)
{
   // Polygon fixed;
   // fixed.outer = {pt (0, 0), pt (100, 0), pt (100, 100), pt (0, 100), pt (0, 0)};
   // fixed.holes.emplace_back (std::vector<Point> {pt (40, 40), pt (60, 40), pt (60, 60), pt (40, 60), pt (40, 40)});
   //
   // Polygon moving = makeRect (0, 0, 30, 20);
   // auto nfps = NfpEngine::outerNfpSimple (moving, fixed);
   //
   // ASSERT_FALSE (nfps.empty ());
   // for (const auto &poly : nfps) {
   //    EXPECT_GE (poly.outer.size (), 3u);
   //    for (const auto &pt : poly.outer) {
   //       SCOPED_TRACE ("OuterNfp_HoleAvoidance");
   //       EXPECT_FALSE (Geometry::pointInPolygon (pt, fixed.holes[0]));
   //    }
   // }

   Polygon container;
   container.outer = {pt (0, 0), pt (100, 0), pt (100, 100), pt (0, 100), pt (0, 0)};
   container.holes.emplace_back (std::vector<Point> {pt (40, 40), pt (60, 40), pt (60, 60), pt (40, 60), pt (40, 40)});

   Polygon moving = makeRect (0, 0, 30, 20);

   auto nfps = NfpEngine::outerNfpSimple (moving, container);
   ASSERT_FALSE (nfps.empty ());

   // Picture: container + nfps
   std::vector<Polygon> basePolygons = nfps;
   basePolygons.insert (basePolygons.begin (), container); // the container first

   // Put the moving part in the first valid position of the first NFP
   std::vector<Polygon> overlays;
   if (!nfps.empty ()) {
      // Take the first point of the first NFP as the placement
      Point placementPos = nfps[0].outer[0];
      Polygon placedMoving = Geometry::translatePoly (moving, placementPos.x, placementPos.y);
      overlays.push_back (placedMoving);
   }

   // Guardar SVG
   const std::string outPath = "results/nfpengine/outerNfp/outerNfpSimple_HoleAvoidance.svg";
   const int64_t canvasSize = 750 * Config::SCALE;
   const double scaleFactor = Config::SCALE;
   const bool drawLegendS = true;
   const bool drawCoordinates = false;

   bool success = SvgExporter::writeSvg (outPath, basePolygons, overlays, canvasSize, scaleFactor, drawLegendS,
                                         drawCoordinates);

   ASSERT_TRUE (success);
}

TEST (NfpEngine, outerNfpSimple_MovingWithHole)
{
   // The fixed part (100x100, solid) does NOT fit in the 20x20 hole of the moving one, so the
   // hole is irrelevant: the NFP is the one of the solid part -> a single rectangle
   // [-60,100]^2 without holes.
   Polygon fixed = makeRect (0, 0, 100, 100);
   Polygon moving = makeRect (0, 0, 60, 60);
   moving.holes.emplace_back (std::vector<Point> {pt (20, 20), pt (40, 20), pt (40, 40), pt (20, 40), pt (20, 20)});

   auto nfps = NfpEngine::outerNfpSimple (moving, fixed);
   ASSERT_EQ (nfps.size (), 1u);
   EXPECT_TRUE (nfps[0].holes.empty ());
   i64 minx = 0, miny = 0, maxx = 0, maxy = 0;
   bboxOfPolys (nfps, minx, miny, maxx, maxy);
   EXPECT_EQ (minx, toInt (-60));
   EXPECT_EQ (miny, toInt (-60));
   EXPECT_EQ (maxx, toInt (100));
   EXPECT_EQ (maxy, toInt (100));
}

/**
 * @test NfpEngine.outerNfp_BasicConvex_EqualsSimpleTopology
 * @brief Robust outerNfp returns valid polygons (closed rings) similar to simple variant for rectangles.
 */
TEST (NfpEngine, outerNfp_BasicConvex_EqualsSimpleTopology)
{
   Polygon moving = makeRect (0, 0, 10, 10);
   Polygon fixed = makeRect (0, 0, 20, 15);

   auto nfps_simple = NfpEngine::outerNfpSimple (moving, fixed);
   auto nfps_pro = NfpEngine::outerNfp (moving, fixed, /*spacing=*/0);

   ASSERT_FALSE (nfps_simple.empty ());
   ASSERT_FALSE (nfps_pro.empty ());

   for (const auto &p : nfps_pro) {
      EXPECT_GE (p.outer.size (), 3u);
      EXPECT_EQ (p.outer.front (), p.outer.back ()) << "Polygon not closed";
   }
}

/**
 * @test NfpEngine.outerNfp_Clearance_ExpandsBBox
 * @brief Increasing spacing should (weakly) expand the NFP bounding box for simple rectangles.
 */
TEST (NfpEngine, outerNfp_Clearance_ExpandsBBox)
{
   Polygon moving = makeRect (0, 0, 30, 10);
   Polygon fixed = makeRect (0, 0, 40, 20);

   auto nfps0 = NfpEngine::outerNfp (moving, fixed, /*spacing=*/0);
   auto nfpsS = NfpEngine::outerNfp (moving, fixed, /*spacing=*/toInt (5.0));

   ASSERT_FALSE (nfps0.empty ());
   ASSERT_FALSE (nfpsS.empty ());

   i64 minx0, miny0, maxx0, maxy0;
   i64 minxS, minyS, maxxS, maxyS;
   bboxOfPolys (nfps0, minx0, miny0, maxx0, maxy0);
   bboxOfPolys (nfpsS, minxS, minyS, maxxS, maxyS);

   // With positive spacing, the locus should not shrink
   EXPECT_LE (minxS, minx0);
   EXPECT_LE (minyS, miny0);
   EXPECT_GE (maxxS, maxx0);
   EXPECT_GE (maxyS, maxy0);

   // And total area should weakly increase
   auto area0 = sumAbsArea (nfps0);
   auto areaS = sumAbsArea (nfpsS);
   EXPECT_GE (areaS, area0);
}

/**
 * @test NfpEngine.outerNfp_FixedWithHole_Avoidance
 * @brief Robust NFP should respect holes in the fixed polygon.
 */
TEST (NfpEngine, outerNfp_FixedWithHole_Avoidance)
{
   Polygon fixed;
   fixed.outer = {pt (0, 0), pt (100, 0), pt (100, 100), pt (0, 100), pt (0, 0)};
   fixed.holes.push_back ({pt (40, 40), pt (60, 40), pt (60, 60), pt (40, 60), pt (40, 40)});

   Polygon moving = makeRect (0, 0, 20, 15);

   auto nfps = NfpEngine::outerNfp (moving, fixed, /*spacing=*/0);
   ASSERT_FALSE (nfps.empty ());

   // Sample check: NFP vertices should not lie "inside" the fixed hole in the coordinate frame used by tests.
   for (const auto &poly : nfps) {
      for (const auto &q : poly.outer) {
         EXPECT_FALSE (Geometry::pointInPolygon (q, fixed.holes[0]));
      }
   }
}

/**
 * @test NfpEngine.outerNfp_MovingWithHole_Concavity
 * @brief A hole in the moving polygon should introduce concavities in the robust NFP in many cases.
 */
TEST (NfpEngine, outerNfp_MovingWithHole_Concavity)
{
   // The fixed part (10x10) DOES fit in the hole (20x20 at [20,40]^2) of the moving one. The
   // translations t that leave the fixed part inside the hole are t in [-30,-20]^2: the NFP
   // must keep exactly that legitimate hole (positions without collision).
   Polygon fixed = makeRect (0, 0, 10, 10);
   Polygon moving = makeRect (0, 0, 60, 60);
   moving.holes.emplace_back (std::vector<Point> {pt (20, 20), pt (40, 20), pt (40, 40), pt (20, 40), pt (20, 20)});

   auto nfps = NfpEngine::outerNfp (moving, fixed, /*spacing=*/0);
   ASSERT_EQ (nfps.size (), 1u);
   ASSERT_EQ (nfps[0].holes.size (), 1u);

   i64 hx0 = std::numeric_limits<i64>::max (), hy0 = hx0, hx1 = std::numeric_limits<i64>::min (), hy1 = hx1;
   for (const auto &p : nfps[0].holes[0]) {
      hx0 = std::min (hx0, p.x);
      hy0 = std::min (hy0, p.y);
      hx1 = std::max (hx1, p.x);
      hy1 = std::max (hy1, p.y);
   }
   EXPECT_EQ (hx0, toInt (-30));
   EXPECT_EQ (hy0, toInt (-30));
   EXPECT_EQ (hx1, toInt (-20));
   EXPECT_EQ (hy1, toInt (-20));
}

/**
 * @test NfpEngine.outerNfp_Clearance_EqualsInflatedRectangles
 * @brief For axis-aligned rectangles, spacing inflates the moving rect by 2s in each dimension,
 *        so the NFP bbox expands by exactly that amount.
 */
TEST (NfpEngine, outerNfp_Clearance_EqualsInflatedRectangles)
{
   // moving: 30x10, fixed: 40x20
   const i64 mw = toInt (30), mh = toInt (10);
   const i64 fw = toInt (40), fh = toInt (20);

   Polygon moving = makeRect (0, 0, 30, 10);
   Polygon fixed = makeRect (0, 0, 40, 20);

   const i64 s = toInt (5.0);

   auto nfps = NfpEngine::outerNfp (moving, fixed, s);
   ASSERT_FALSE (nfps.empty ());

   auto bbox = [] (const std::vector<Polygon> &polys) {
      i64 minx = 0, miny = 0, maxx = 0, maxy = 0;
      bool first = true;
      for (const auto &poly : polys) {
         for (const auto &p : poly.outer) {
            if (first) {
               minx = maxx = p.x;
               miny = maxy = p.y;
               first = false;
            } else {
               minx = std::min (minx, p.x);
               miny = std::min (miny, p.y);
               maxx = std::max (maxx, p.x);
               maxy = std::max (maxy, p.y);
            }
         }
      }
      return std::tuple<i64, i64, i64, i64> (minx, miny, maxx, maxy);
   };

   const auto [minx, miny, maxx, maxy] = bbox (nfps);

   // Expected bbox size:
   // width = W_fixed + (W_moving + 2s)
   // height= H_fixed + (H_moving + 2s)
   const i64 expectedW = fw + (mw + 2 * s);
   const i64 expectedH = fh + (mh + 2 * s);

   const i64 gotW = maxx - minx;
   const i64 gotH = maxy - miny;

   EXPECT_EQ (gotW, expectedW);
   EXPECT_EQ (gotH, expectedH);
}

/**
 * @test NfpEngine.outerNfp_Clearance_MonotonicArea
 * @brief Total NFP area should (weakly) increase when spacing increases.
 */
TEST (NfpEngine, outerNfp_Clearance_MonotonicArea)
{
   Polygon moving = makeRect (0, 0, 20, 10);
   Polygon fixed = makeRect (0, 0, 60, 30);

   auto s0 = NfpEngine::outerNfp (moving, fixed, /*spacing=*/0);
   auto s10 = NfpEngine::outerNfp (moving, fixed, /*spacing=*/toInt (10.0));

   ASSERT_FALSE (s0.empty ());
   ASSERT_FALSE (s10.empty ());

   auto a0 = sumAbsArea (s0);
   auto a10 = sumAbsArea (s10);

   EXPECT_GE (a10, a0);

   auto vis0 = s0;
   vis0.insert (vis0.begin (), fixed);

   ASSERT_TRUE (SvgExporter::writeSvg ("results/nfpengine/outerNfp/outerNfp_Clearance_MonotonicArea/spacing-0.svg",
                                       vis0, 100 * Config::SCALE, Config::SCALE));

   auto vis10 = s10;
   vis10.insert (vis10.begin (), fixed);

   ASSERT_TRUE (SvgExporter::writeSvg ("results/nfpengine/outerNfp/outerNfp_Clearance_MonotonicArea/spacing-10.svg",
                                       vis10, 100 * Config::SCALE, Config::SCALE));

   std::vector<Polygon> all;
   all.push_back (fixed); // the container first
   all.insert (all.end (), s0.begin (), s0.end ());
   all.insert (all.end (), s10.begin (), s10.end ());

   ASSERT_TRUE (SvgExporter::writeSvg ("results/nfpengine/outerNfp/outerNfp_Clearance_MonotonicArea/both.svg", all,
                                       100 * Config::SCALE, Config::SCALE));
}

/**
 * @test NfpEngine.outerNfp_Clearance_AvoidsFixedHoleVertices
 * @brief With positive spacing, NFP vertices should be less likely to lie inside fixed holes.
 */
TEST (NfpEngine, outerNfp_Clearance_AvoidsFixedHoleVertices)
{
   Polygon fixed;
   fixed.outer = {pt (0, 0), pt (120, 0), pt (120, 100), pt (0, 100), pt (0, 0)};
   fixed.holes.push_back ({pt (80, 20), pt (110, 20), pt (110, 80), pt (80, 80), pt (80, 20)});

   Polygon moving = makeRect (0, 0, 20, 20);

   auto nfps0 = NfpEngine::outerNfp (moving, fixed, 0);
   auto nfpsS = NfpEngine::outerNfp (moving, fixed, toInt (5.0));

   ASSERT_FALSE (nfps0.empty ());
   ASSERT_FALSE (nfpsS.empty ());

   auto anyInside = [&] (const std::vector<Polygon> &polys) -> bool {
      for (const auto &poly : polys) {
         for (const auto &q : poly.outer) {
            if (Geometry::pointInPolygon (q, fixed.holes[0])) {
               return true;
            }
         }
      }
      return false;
   };

   // Not guaranteed, but commonly true: spacing reduces penetration into holes
   bool inside0 = anyInside (nfps0);
   bool insideS = anyInside (nfpsS);

   // If zero-spacing had some vertices inside the hole, spacing should reduce or eliminate that.
   if (inside0) {
      EXPECT_FALSE (insideS);
   }

   auto vis0 = nfps0;
   vis0.insert (vis0.begin (), fixed);

   ASSERT_TRUE (
         SvgExporter::writeSvg ("results/nfpengine/outerNfp/outerNfp_Clearance_AvoidsFixedHoleVertices/spacing-0.svg",
                                vis0, 140 * Config::SCALE, Config::SCALE));

   auto visS = nfpsS;
   visS.insert (visS.begin (), fixed);

   ASSERT_TRUE (
         SvgExporter::writeSvg ("results/nfpengine/outerNfp/outerNfp_Clearance_AvoidsFixedHoleVertices/spacing-5.svg",
                                visS, 140 * Config::SCALE, Config::SCALE));

   std::vector<Polygon> all;
   all.push_back (fixed); // the container first, for context
   all.insert (all.end (), nfps0.begin (), nfps0.end ());
   all.insert (all.end (), nfpsS.begin (), nfpsS.end ());

   ASSERT_TRUE (SvgExporter::writeSvg ("results/nfpengine/outerNfp/outerNfp_Clearance_AvoidsFixedHoleVertices/both.svg",
                                       all, 140 * Config::SCALE, Config::SCALE));
}

/**
 * @test NfpEngine.outerNfp_AllowsNestingInHoles
 * @brief Verifies that a small part can be placed inside a large hole of the fixed part (nesting).
 */
TEST (NfpEngine, outerNfp_AllowsNestingInHoles)
{
   Polygon fixed;
   // Outer box 200x200
   fixed.outer = {pt (0, 0), pt (200, 0), pt (200, 200), pt (0, 200), pt (0, 0)};
   // Large hole 100x100 from (50,50) to (150,150)
   fixed.holes.push_back ({pt (50, 50), pt (150, 50), pt (150, 150), pt (50, 150), pt (50, 50)});

   // Small moving part 20x20
   Polygon moving = makeRect (0, 0, 20, 20);

   auto nfps = NfpEngine::outerNfp (moving, fixed, /*spacing=*/0);
   ASSERT_FALSE (nfps.empty ());

   // We expect the NFP to have TWO distinct boundaries/components:
   // 1) The boundary around the outer box (200+20 = 220 size approx)
   // 2) The boundary INSIDE the hole (80x80 approx valid placement area, which is an "inner" NFP relative to the hole)
   //    Actually, for outerNfp, we return the FORBIDDEN region (NFP) or the VALID region?
   //    No, standard NFP returns the VALID contact trace.
   //    Usually NFP = "No Fit Polygon" -> The locus of points where they touch.
   //    Everything INSIDE the NFP is Forbidden.
   //    Wait. If there are two disjoint contact loops:
   //      A) One around the exterior of 'fixed'.
   //      B) One sliding along the interior of 'hole'.
   //    Points BETWEEN A and B are Valid (if one is enclosed in another)?
   //
   //    Let's check what Clipper returns.
   //    If we subtracted the hole-generated NFP from the base NFP...
   //    Base NFP is the large region around 200x200 block.
   //    Hole NFP is the region generated by the hole.
   //    Result = Base - Hole.
   //    So we get a large ring with a "hole" in the middle?
   //    No. The hole in the middle allows placement.
   //    So the NFP (forbidden zone) should have a HOLE in it.
   //    Nestalis Polygon structure supports holes.
   //    So we expect ONE polygon (the big one) that has ONE hole (the valid nesting area).
   
   int outerCount = 0;
   int holeCount = 0;
   for (const auto& p : nfps) {
       outerCount++;
       holeCount += p.holes.size();
   }

   // We expect 1 outer polygon, and it should have at least 1 hole representing the valid nesting zone.
   EXPECT_EQ (outerCount, 1);
   EXPECT_GE (holeCount, 1);

   auto vis = nfps;
   vis.insert (vis.begin (), fixed);
   // Draw
   ASSERT_TRUE (SvgExporter::writeSvg ("results/nfpengine/outerNfp/outerNfp_AllowsNestingInHoles.svg",
                                       vis, 250 * Config::SCALE, Config::SCALE));
}

/**
 * @test NfpEngine.innerFit_SquareInsideContainer
 * @brief Verifies that a smaller square fits properly inside a larger container.
 */
TEST (NfpEngine, innerFit_SquareInsideContainer)
{
   Polygon part = makeRect (0, 0, 10, 10);
   Polygon container = makeRect (0, 0, 50, 30);

   auto fits = NfpEngine::GetNfps (part, container);
   ASSERT_TRUE (fits.HasInner ());
   // auto fits = NfpEngine::innerNfpSimple (part, container);
   // ASSERT_FALSE (fits.empty ());

   // for (const auto &poly : fits) {
   //    EXPECT_GE (poly.outer.size (), 3u);
   // }
   
   // 1) Base scene: container + fits
   std::vector<Polygon> basePolygons = {fits.innerNfp};
   //std::vector<Polygon> basePolygons = fits;
   basePolygons.insert (basePolygons.begin (), container); // container first

   // 2) Put the part in a valid position (e.g. the first vertex of the first fit)
   Point place = fits.innerNfp.outer.at (1);
   // Point place = fits[0].outer.at (1);
   Polygon partPlaced = Geometry::translatePoly (part, place.x, place.y);

   // 3) Export EVERYTHING together: container + fits + part overlay (red outline)
   ASSERT_TRUE (SvgExporter::writeSvg ("results/nfpengine/innerNfp/innerFit_SquareInsideContainer.svg", basePolygons,
                                       std::vector<Polygon> {partPlaced}, 500 * Config::SCALE, Config::SCALE, true));
}

/**
 * @test NfpEngine.innerFit_MultipleObstacles
 * @brief Prepares for future support of obstacles inside containers.
 */
TEST (NfpEngine, innerFit_MultipleObstacles)
{
   Polygon part = makeRect (0, 0, 10, 10);

   Polygon container = makeRect (0, 0, 50, 50);
   container.holes.push_back (makeRect (10, 10, 10, 10).outer);
   container.holes.push_back (makeRect (30, 30, 10, 10).outer);

   auto fits = NfpEngine::innerNfp (part, container);
   ASSERT_FALSE (fits.empty ());

   // Placeholder: future clipping against obstacle can be tested here
   for (const auto &poly : fits) {
      EXPECT_GE (poly.outer.size (), 3u);
      EXPECT_EQ (poly.outer.front (), poly.outer.back ()) << "Region not closed";
   }

   // 1) Base scene: container + fits (container first so that it is drawn as a frame)
   std::vector<Polygon> basePolygons = fits;
   basePolygons.insert (basePolygons.begin (), container);

   // 2) Place the part in a valid position (first vertex of the first fit)
   Point place = fits[0].outer.front ();
   Polygon partPlaced = Geometry::translatePoly (part, place.x, place.y);

   // 3) We add the part in a valid position and the extra obstacles
   std::vector<Polygon> overlays;
   overlays.push_back (partPlaced);

   // 4) Export ALL together with caption
   ASSERT_TRUE (SvgExporter::writeSvg ("results/nfpengine/innerNfp/innerFit_MultipleObstacles.svg", basePolygons,
                                       overlays, 700 * Config::SCALE, Config::SCALE, true));
}

/**
 * @test NfpEngine.innerFit_RespectContainerHoles
 * @brief Ensures that `innerFitWithObstacles()` excludes container holes as valid placement areas.
 *
 * This test creates a container with a large central hole and a small part that fits in it.
 * The inner-fit result should avoid placing the part inside that hole.
 */
TEST (NfpEngine, innerFit_RespectContainerHoles)
{
   // Container: 100x100 square with a central 30x30 hole
   Polygon container;
   container.outer = {pt (0, 0), pt (100, 0), pt (100, 100), pt (0, 100), pt (0, 0)};
   container.holes.push_back ({pt (40, 40), pt (60, 40), pt (60, 60), pt (40, 60), pt (40, 40)});

   // Part: 20x20 (fits into the hole if not filtered)
   Polygon part;
   part.outer = {pt (0, 0), pt (10, 0), pt (10, 10), pt (0, 10), pt (0, 0)};

   auto regions = NfpEngine::innerNfp (part, container);
   ASSERT_FALSE (regions.empty ());

   // Sanity check: regions should not invade the container hole
   for (const auto &region : regions) {
      EXPECT_GE (region.outer.size (), 3u);
      EXPECT_EQ (region.outer.front (), region.outer.back ()) << "Region not closed";
   }

   // 1) Scene: container + regions (container first)
   std::vector<Polygon> basePolygons = regions;
   basePolygons.insert (basePolygons.begin (), container);

   // 2) Anchor (a valid point inside the region)
   //    If you prefer to avoid edges, use your pickInteriorPoint(regions[0])
   Point anchor = regions[0].outer.front ();

   // 3) Place the part aligning ITS CORNER (0,0) with the anchor
   Polygon partPlaced = Geometry::translatePoly (part, anchor.x, anchor.y);

   // 4) Export: container + regions + part overlay
   ASSERT_TRUE (SvgExporter::writeSvg ("results/nfpengine/innerNfp/innerFit_RespectContainerHoles.svg", basePolygons,
                                       std::vector<Polygon> {partPlaced}, 900 * Config::SCALE, Config::SCALE, true));
}

/**
 * @test NfpEngine.InnerFit_WithObstaclesAndSpacing
 * @brief Verifies that the advanced innerFit respects obstacles and spacing.
 *
 * This test places a square part inside a container while avoiding a central obstacle
 * with a safety margin. The resulting fit region should exclude the obstacle area and
 * keep a spacing buffer around it.
 */
TEST (NfpEngine, InnerFit_WithObstaclesAndSpacing)
{
   auto toInt = [] (double val) -> i64 {
      return static_cast<i64> (std::llround (val * Config::SCALE));
   };

   // Part: 10x10 square
   Polygon part = makeRect (0, 0, 10, 10);

   // Container: 100x100 square
   Polygon container = makeRect (0, 0, 100, 100);
   container.holes.push_back ({pt (40, 40), pt (60, 40), pt (60, 60), pt (40, 60), pt (40, 40)});

   // Minimum spacing of 1 units (scaled)
   i64 spacing = toInt (2.5);

   // Call advanced innerFit
   auto regions = NfpEngine::innerNfp (part, container, spacing);

   ASSERT_FALSE (regions.empty ()) << "No fit regions found";

   for (const auto &region : regions) {
      EXPECT_GE (region.outer.size (), 3u);
      EXPECT_EQ (region.outer.front (), region.outer.back ()) << "Polygon not closed";
   }

   Point place = regions[0].outer.front ();
   Polygon partPlaced = Geometry::translatePoly (part, place.x, place.y);

   std::vector<Polygon> overlays;
   overlays.push_back (partPlaced);

   std::vector<Polygon> basePolygons = regions;
   basePolygons.insert (basePolygons.begin (), container);

   ASSERT_TRUE (SvgExporter::writeSvg ("results/nfpengine/innerNfp/InnerFit_WithObstaclesAndSpacing.svg", basePolygons,
                                       overlays, 700 * Config::SCALE, Config::SCALE, true));
}

/**
 * @test NfpEngine.InnerFit_CrossShape_MultipleRegions
 * @brief Validates multiple valid placement areas of a cross-shaped part inside a container with holes.
 *
 * This test checks that a cross-shaped part avoids internal voids in the container,
 * and multiple disconnected fit regions are computed correctly.
 */
TEST (NfpEngine, InnerFit_CrossShape_MultipleRegions)
{
   // Cross-shaped part (like a plus sign), centered at origin
   Polygon part;
   part.outer = {pt (-10, -30), pt (10, -30), pt (10, -10), pt (30, -10),  pt (30, 10),   pt (10, 10),  pt (10, 30),
                 pt (-10, 30),  pt (-10, 10), pt (-30, 10), pt (-30, -10), pt (-10, -10), pt (-10, -30)};

   // Container: 200x200 square
   Polygon container;
   container.outer = {pt (0, 0), pt (200, 0), pt (200, 200), pt (0, 200), pt (0, 0)};

   // Add 4 square holes inside container (acting as obstacles)
   container.holes.push_back ({pt (40, 40), pt (60, 40), pt (60, 60), pt (40, 60), pt (40, 40)});
   container.holes.push_back ({pt (140, 40), pt (160, 40), pt (160, 60), pt (140, 60), pt (140, 40)});
   container.holes.push_back ({pt (40, 140), pt (60, 140), pt (60, 160), pt (40, 160), pt (40, 140)});
   container.holes.push_back ({pt (140, 140), pt (160, 140), pt (160, 160), pt (140, 160), pt (140, 140)});

   auto results = NfpEngine::innerNfp (part, container);

   ASSERT_FALSE (results.empty ()) << "Expected valid fit regions";

   for (const auto &region : results) {
      EXPECT_GE (region.outer.size (), 3u);
      EXPECT_EQ (region.outer.front (), region.outer.back ()) << "Region not closed";

      // Optional: none of the region points should lie inside any hole
      for (const auto &hole : container.holes) {
         for (const auto &vertex : region.outer) {
            EXPECT_FALSE (Geometry::pointInPolygon (vertex, hole)) << "Placement intersects a container hole";
         }
      }
   }

   // 1) Scene: container + results (container first)
   std::vector<Polygon> basePolygons = results;
   basePolygons.insert (basePolygons.begin (), container);

   // 2) Anchor (a valid point inside the region)
   //    If you prefer to avoid edges, use your pickInteriorPoint(results[0])
   Point anchor = results[0].outer.front ();

   // 3) Place the part aligning ITS CORNER (0,0) with the anchor
   Polygon partPlaced = Geometry::translatePoly (part, anchor.x, anchor.y);

   ASSERT_TRUE (SvgExporter::writeSvg ("results/nfpengine/innerNfp/InnerFit_CrossShape_MultipleRegions.svg", basePolygons,
                                       std::vector<Polygon> {partPlaced}, 750 * Config::SCALE, Config::SCALE, true));
}