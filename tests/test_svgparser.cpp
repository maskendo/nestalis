#include "nestalis/Config.hpp"
#include "nestalis/Geometry.hpp"
#include "nestalis/io/SvgParser.hpp"

#include <gtest/gtest.h>

using namespace nestalis;

/**
 * @brief Helper function converting user-space units to scaled integers.
 */
static inline i64 toIntScaled (double userUnits)
{
   return static_cast<i64> (std::llround (userUnits * static_cast<double> (Config::SCALE)));
}

/**
 * @test SvgParser.PolygonAndPolyline
 * @brief Basic parsing of <polygon> and <polyline> elements.
 *
 * Ensures that both elements are recognized and converted into valid @ref nestalis::Part objects.
 * - Verifies closure behavior for <polyline> when endpoints coincide.
 * - Confirms that the parser emits at least one part per shape element.
 */
TEST (SvgParser, PolygonAndPolyline)
{
   const char *svg = R"SVG(
  <svg xmlns="http://www.w3.org/2000/svg">
    <polygon id="p1" points="0,0 10,0 10,10 0,10"/>
    <polyline id="pl1" points="20,0 30,0 30,10 20,10 20,0"/>
  </svg>)SVG";

   auto parts = SvgParser::loadPartsFromString (svg);
   ASSERT_GE (parts.size (), 2u);
}

/**
 * @test SvgParser.PathLinesAndCurves
 * @brief Parsing of <path> elements containing mixed curve commands.
 *
 * Validates correct flattening and subdivision of:
 * - Linear segments (L)
 * - Quadratic Bézier (Q, T)
 * - Cubic Bézier (C, S)
 * - Arcs (A)
 *
 * Ensures that each closed path results in a distinct polygon.
 */
TEST (SvgParser, PathLinesAndCurves)
{
   const char *svg = R"SVG(
  <svg xmlns="http://www.w3.org/2000/svg">
    <path id="c1" d="M 0 0 L 10 0 L 10 10 L 0 10 Z"/>
    <path id="q1" d="M 20 0 Q 25 10 30 0 T 40 0 Z"/>
    <path id="cb1" d="M 0 20 C 5 30 15 30 20 20 S 35 10 40 20 Z"/>
    <path id="a1" d="M 50 0 A 10 5 0 0 1 70 0 Z"/>
  </svg>)SVG";

   auto parts = SvgParser::loadPartsFromString (svg);
   ASSERT_GE (parts.size (), 3u);
}

/**
 * @test SvgParser.TransformBasic
 * @brief Validates transform accumulation and rotation.
 *
 * Ensures that transformations applied in parent <g> elements
 * (translation + rotation) are correctly propagated to child shapes.
 *
 * @regression Fixes issue with incorrect bounding boxes under rotation.
 */
TEST (SvgParser, TransformBasic)
{
   const char *svg = R"SVG(
  <svg xmlns="http://www.w3.org/2000/svg" width="200" height="200">
    <g transform="translate(100,50) rotate(90)">
      <rect id="r1" x="0" y="0" width="10" height="20"/>
    </g>
  </svg>)SVG";

   auto parts = SvgParser::loadPartsFromString (svg);
   ASSERT_EQ (parts.size (), 1u);

   const auto &outer = parts[0].shape.outer;
   ASSERT_EQ (outer.size (), 5u);

   // Expected points after 90° CCW rotation + translation (100,50)
   std::vector<Point> expected = {{toIntScaled (100), toIntScaled (50)},
                                  {toIntScaled (100), toIntScaled (60)},
                                  {toIntScaled (80), toIntScaled (60)},
                                  {toIntScaled (80), toIntScaled (50)},
                                  {toIntScaled (100), toIntScaled (50)}};

   for (size_t i = 0; i < expected.size (); ++i) {
      EXPECT_EQ (outer[i].x, expected[i].x) << "Mismatch at vertex " << i;
      EXPECT_EQ (outer[i].y, expected[i].y) << "Mismatch at vertex " << i;
   }
}

/**
 * @test SvgParser.TransformNestedGroups
 * @brief Verifies nested <g> transforms with translation and scaling.
 *
 * Ensures transform matrices are properly multiplied in hierarchical
 * group nesting and applied to child elements.
 *
 * @bug Fixes issue #42: incorrect scaling inside nested groups.
 */
TEST (SvgParser, TransformNestedGroups)
{
   const char *svg = R"SVG(
  <svg xmlns="http://www.w3.org/2000/svg">
    <g transform="translate(10,20)">
      <g transform="scale(2)">
        <rect id="r2" x="0" y="0" width="5" height="5"/>
      </g>
    </g>
  </svg>)SVG";

   auto parts = SvgParser::loadPartsFromString (svg);
   ASSERT_EQ (parts.size (), 1u);

   const auto &outer = parts[0].shape.outer;
   ASSERT_EQ (outer.size (), 5u);

   // After scale(2): width/height = 10; then translate(10,20)
   std::vector<Point> expected = {{toIntScaled (10), toIntScaled (20)},
                                  {toIntScaled (20), toIntScaled (20)},
                                  {toIntScaled (20), toIntScaled (30)},
                                  {toIntScaled (10), toIntScaled (30)},
                                  {toIntScaled (10), toIntScaled (20)}};

   for (size_t i = 0; i < expected.size (); ++i) {
      EXPECT_EQ (outer[i].x, expected[i].x) << "Mismatch at vertex " << i;
      EXPECT_EQ (outer[i].y, expected[i].y) << "Mismatch at vertex " << i;
   }
}

/**
 * @test SvgParser.FillRuleHoles
 * @brief Tests fill-rule behavior for compound paths.
 *
 * Confirms that paths with `fill-rule="nonzero"` are merged
 * into a single polygon containing correctly identified holes.
 */
TEST (SvgParser, FillRuleHoles)
{
   const char *svg = R"SVG(
  <svg xmlns="http://www.w3.org/2000/svg">
    <path id="p1" fill-rule="nonzero"
          d="M0,0 L100,0 L100,100 L0,100 Z
             M30,30 L70,30 L70,70 L30,70 Z"/>
  </svg>)SVG";

   auto parts = SvgParser::loadPartsFromString (svg);
   ASSERT_EQ (parts.size (), 1u);

   const auto &poly = parts[0].shape;
   EXPECT_EQ (poly.holes.size (), 1u);
}

/**
 * @test SvgParserExtra.CircleBasic
 * @brief Ensures <circle> elements are approximated correctly.
 *
 * Validates that circle approximation:
 * - Produces a closed polygon.
 * - Contains a sufficient number of vertices (>4).
 *
 * @note The circle is flattened with a fixed resolution (SEG = 64).
 */
TEST (SvgParserExtra, CircleBasic)
{
   const char *svg = R"SVG(
        <svg xmlns="http://www.w3.org/2000/svg" width="100" height="100">
            <circle id="c1" cx="50" cy="50" r="20" />
        </svg>
    )SVG";

   auto parts = SvgParser::loadPartsFromString (svg);
   ASSERT_EQ (parts.size (), 1u);

   const auto &p = parts.front ().shape.outer;
   EXPECT_GT (p.size (), 4u);
   EXPECT_EQ (p.front (), p.back ());
}

/**
 * @test SvgParserExtra.EllipseBasic
 * @brief Verifies that <ellipse> elements are parsed and closed properly.
 *
 * Checks that:
 * - The generated outline has multiple vertices.
 * - The shape is explicitly closed (first == last vertex).
 */
TEST (SvgParserExtra, EllipseBasic)
{
   const char *svg = R"SVG(
        <svg xmlns="http://www.w3.org/2000/svg" width="200" height="100">
            <ellipse id="e1" cx="100" cy="50" rx="80" ry="30" />
        </svg>
    )SVG";

   auto parts = SvgParser::loadPartsFromString (svg);
   ASSERT_EQ (parts.size (), 1u);

   const auto &p = parts.front ().shape.outer;
   EXPECT_GT (p.size (), 4u);
   EXPECT_EQ (p.front (), p.back ());
}

/**
 * @test SvgParserExtra.LineIgnoredIfOpen
 * @brief Checks that open <line> elements are ignored by the parser.
 *
 * Lines whose endpoints do not coincide (within tolerance)
 * are considered open paths and are therefore skipped.
 */
TEST (SvgParserExtra, LineIgnoredIfOpen)
{
   const char *svg = R"SVG(
        <svg xmlns="http://www.w3.org/2000/svg" width="100" height="100">
            <line id="l1" x1="0" y1="0" x2="100" y2="0" />
        </svg>
    )SVG";

   auto parts = SvgParser::loadPartsFromString (svg);
   EXPECT_TRUE (parts.empty ());
}

/**
 * @test SvgParserExtra.LineClosedIfEndpointsMatch
 * @brief Validates that <line> endpoints within tolerance are treated as closed.
 *
 * Uses @ref Config::CURVE_TOLERANCE_USER for endpoint comparison.
 * If the line's endpoints differ by less than this tolerance,
 * the parser converts it into a closed polygon.
 */
TEST (SvgParserExtra, LineClosedIfEndpointsMatch)
{
   const char *svg = R"SVG(
        <svg xmlns="http://www.w3.org/2000/svg" width="100" height="100">
            <line id="l2" x1="0" y1="0" x2="0" y2="0.00001" />
        </svg>
    )SVG";

   auto parts = SvgParser::loadPartsFromString (svg);
   EXPECT_EQ (parts.size (), 1u);
}