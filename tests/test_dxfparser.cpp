#include "nestalis/Config.hpp"
#include "nestalis/Geometry.hpp"
#include "nestalis/io/DxfParser.hpp"

#include <gtest/gtest.h>

#include <fstream>

using namespace nestalis;

/**
 * @brief Helper to create a temporary DXF file for testing.
 * @param content Full ASCII DXF content.
 * @return Path to the written temporary DXF file.
 */
static std::string writeTempDxf (const std::string &content)
{
   std::string path = "test_temp.dxf";
   std::ofstream f (path, std::ios::trunc);
   f << content;
   return path;
}

// -----------------------------------------------------------------------------
// 1) LINE
// -----------------------------------------------------------------------------

/**
 * @test DxfParser.BasicLine
 * @brief Parses a single LINE entity.
 *
 * Ensures that a simple LINE is read correctly, with both endpoints
 * matching expected coordinates.
 */
TEST (DxfParser, BasicLine)
{
   const char *dxf = R"DXF(
0
SECTION
2
ENTITIES
0
LINE
10
0.0
20
0.0
11
10.0
21
10.0
0
ENDSEC
0
EOF
)DXF";

   auto path = writeTempDxf (dxf);
   DxfParser parser;
   ASSERT_TRUE (parser.load (path));

   const auto &ents = parser.entities ();
   ASSERT_EQ (ents.size (), 1u);
   ASSERT_EQ (ents[0]->type, "LINE");

   auto *line = static_cast<DxfLine *> (ents[0].get ());
   EXPECT_DOUBLE_EQ (line->x1, 0.0);
   EXPECT_DOUBLE_EQ (line->y1, 0.0);
   EXPECT_DOUBLE_EQ (line->x2, 10.0);
   EXPECT_DOUBLE_EQ (line->y2, 10.0);
}

// -----------------------------------------------------------------------------
// 2) CIRCLE / ARC
// -----------------------------------------------------------------------------

/**
 * @test DxfParser.CircleAndArc
 * @brief Parses CIRCLE and ARC entities.
 *
 * Verifies that both entity types are recognized and their parameters
 * are correctly read, including center, radius, and arc angles.
 */
TEST (DxfParser, CircleAndArc)
{
   const char *dxf = R"DXF(
0
SECTION
2
ENTITIES
0
CIRCLE
10
5
20
5
40
3
0
ARC
10
10
20
10
40
2
50
0
51
180
0
ENDSEC
0
EOF
)DXF";

   auto path = writeTempDxf (dxf);
   DxfParser parser;
   ASSERT_TRUE (parser.load (path));

   const auto &ents = parser.entities ();
   ASSERT_EQ (ents.size (), 2u);

   const auto *c = static_cast<const DxfCircle *> (ents[0].get ());
   EXPECT_EQ (c->type, "CIRCLE");
   EXPECT_DOUBLE_EQ (c->cx, 5.0);
   EXPECT_DOUBLE_EQ (c->cy, 5.0);
   EXPECT_DOUBLE_EQ (c->r, 3.0);
   EXPECT_GT (c->r, 0.0); // extra validation: positive radius

   const auto *a = static_cast<const DxfArc *> (ents[1].get ());
   EXPECT_EQ (a->type, "ARC");
   EXPECT_DOUBLE_EQ (a->cx, 10.0);
   EXPECT_DOUBLE_EQ (a->cy, 10.0);
   EXPECT_DOUBLE_EQ (a->r, 2.0);
   EXPECT_GT (a->r, 0.0); // extra validation: positive radius
   EXPECT_DOUBLE_EQ (a->start, 0.0);
   EXPECT_DOUBLE_EQ (a->end, 180.0);
   EXPECT_LE (a->start, a->end); // monotone angles in this case
}

// -----------------------------------------------------------------------------
// 3) ELLIPSE
// -----------------------------------------------------------------------------

/**
 * @test DxfParser.ParseEllipse
 * @brief Verifies correct parsing of an ELLIPSE entity.
 *
 * Ensures center, major axis vector, ratio, and start/end parameters
 * (radians) are extracted and validated.
 */
TEST (DxfParser, ParseEllipse)
{
   const char *dxf = R"DXF(
0
SECTION
2
ENTITIES
0
ELLIPSE
10
0.0
20
0.0
11
5.0
21
0.0
40
0.5
41
0.0
42
3.14159
0
ENDSEC
0
EOF
)DXF";

   auto path = writeTempDxf (dxf);
   DxfParser parser;
   EXPECT_TRUE (parser.load (path));
   const auto &ents = parser.entities ();
   ASSERT_EQ (ents.size (), 1u);

   const auto *ell = static_cast<const DxfEllipse *> (ents[0].get ());
   ASSERT_NE (ell, nullptr);
   EXPECT_EQ (ell->type, "ELLIPSE");
   EXPECT_DOUBLE_EQ (ell->cx, 0.0);
   EXPECT_DOUBLE_EQ (ell->cy, 0.0);
   EXPECT_DOUBLE_EQ (ell->mx, 5.0);
   EXPECT_DOUBLE_EQ (ell->my, 0.0);
   EXPECT_DOUBLE_EQ (ell->ratio, 0.5);
   EXPECT_GT (ell->ratio, 0.0); // extra: positive ratio
   EXPECT_LE (ell->ratio, 1.0); // extra: <= 1.0
   EXPECT_NEAR (ell->start, 0.0, 1e-6);
   EXPECT_NEAR (ell->end, 3.14159, 1e-6);
   EXPECT_LT (ell->start, ell->end); // extra: increasing param in this case
}

// -----------------------------------------------------------------------------
// 4) LWPOLYLINE
// -----------------------------------------------------------------------------

/**
 * @test DxfParser.LwPolylineBasic
 * @brief Parses a lightweight polyline (LWPOLYLINE).
 *
 * Validates vertex count, closure flag, and bulge extraction.
 */
TEST (DxfParser, LwPolylineBasic)
{
   const char *dxf = R"DXF(
0
SECTION
2
ENTITIES
0
LWPOLYLINE
90
4
70
1
10
0
20
0
42
0.0
10
10
20
0
42
0.2
10
10
20
10
10
0
20
10
0
ENDSEC
0
EOF
)DXF";

   auto path = writeTempDxf (dxf);
   DxfParser parser;
   ASSERT_TRUE (parser.load (path));

   const auto &ents = parser.entities ();
   ASSERT_EQ (ents.size (), 1u);
   const auto *pl = static_cast<const DxfLwPolyline *> (ents[0].get ());
   EXPECT_EQ (pl->type, "LWPOLYLINE");
   EXPECT_EQ (pl->pts.size (), 4u);
   EXPECT_EQ (pl->bulges.size (), pl->pts.size ());
   EXPECT_TRUE (pl->closed);
   EXPECT_DOUBLE_EQ (pl->bulges[0], 0.0);
   EXPECT_DOUBLE_EQ (pl->bulges[1], 0.2);
}

// -----------------------------------------------------------------------------
// 5) POLYLINE (VERTEX/SEQEND)
// -----------------------------------------------------------------------------

/**
 * @test DxfParser.PolylineVertexSeq
 * @brief Parses the legacy POLYLINE/VERTEX/SEQEND structure.
 *
 * Ensures that the parser reads vertices and bulges correctly, marking
 * closure flag when set.
 */
TEST (DxfParser, PolylineVertexSeq)
{
   const char *dxf = R"DXF(
0
SECTION
2
ENTITIES
0
POLYLINE
70
1
0
VERTEX
10
0
20
0
42
0.1
0
VERTEX
10
10
20
0
0
VERTEX
10
10
20
10
0
SEQEND
0
ENDSEC
0
EOF
)DXF";

   auto path = writeTempDxf (dxf);
   DxfParser parser;
   ASSERT_TRUE (parser.load (path));

   const auto &ents = parser.entities ();
   ASSERT_EQ (ents.size (), 1u);
   const auto *pl = static_cast<const DxfPolyline *> (ents[0].get ());
   EXPECT_EQ (pl->type, "POLYLINE");
   EXPECT_EQ (pl->pts.size (), 3u);
   EXPECT_EQ (pl->bulges.size (), pl->pts.size ());
   EXPECT_TRUE (pl->closed);
   EXPECT_NEAR (pl->bulges[0], 0.1, 1e-6);
}

// -----------------------------------------------------------------------------
// 6) SPLINE
// -----------------------------------------------------------------------------

/**
 * @test DxfParser.ParseSplineControlPoints
 * @brief Validates parsing of a SPLINE entity with control points and knots.
 *
 * Confirms correct reading of degree, closure flag, control point
 * coordinates, and knot vector. Ensures weights and fit points are
 * omitted if not present.
 */
TEST (DxfParser, ParseSplineControlPoints)
{
   const char *dxf = R"DXF(
0
SECTION
2
ENTITIES
0
SPLINE
70
1
71
3
72
8
73
4
40
0.0
40
0.0
40
0.0
40
0.0
40
1.0
40
1.0
40
1.0
40
1.0
10
0.0
20
0.0
10
10.0
20
0.0
10
10.0
20
10.0
10
0.0
20
10.0
0
ENDSEC
0
EOF
)DXF";

   auto path = writeTempDxf (dxf);
   DxfParser parser;
   EXPECT_TRUE (parser.load (path));
   const auto &ents = parser.entities ();
   ASSERT_EQ (ents.size (), 1u);

   const auto *spl = static_cast<const DxfSpline *> (ents[0].get ());
   ASSERT_NE (spl, nullptr);
   EXPECT_EQ (spl->type, "SPLINE");
   EXPECT_EQ (spl->degree, 3);
   EXPECT_TRUE (spl->closed);

   ASSERT_EQ (spl->ctrlPts.size (), 4u);
   EXPECT_DOUBLE_EQ (spl->ctrlPts[0].first, 0.0);
   EXPECT_DOUBLE_EQ (spl->ctrlPts[0].second, 0.0);
   EXPECT_DOUBLE_EQ (spl->ctrlPts[1].first, 10.0);
   EXPECT_DOUBLE_EQ (spl->ctrlPts[1].second, 0.0);
   EXPECT_DOUBLE_EQ (spl->ctrlPts[2].first, 10.0);
   EXPECT_DOUBLE_EQ (spl->ctrlPts[2].second, 10.0);
   EXPECT_DOUBLE_EQ (spl->ctrlPts[3].first, 0.0);
   EXPECT_DOUBLE_EQ (spl->ctrlPts[3].second, 10.0);

   ASSERT_EQ (spl->knots.size (), 8u);
   EXPECT_DOUBLE_EQ (spl->knots.front (), 0.0);
   EXPECT_DOUBLE_EQ (spl->knots.back (), 1.0);

   EXPECT_TRUE (spl->weights.empty ());
   EXPECT_TRUE (spl->fitPts.empty ());
}

// -----------------------------------------------------------------------------
// 7) TEXT
// -----------------------------------------------------------------------------

/**
 * @test DxfParser.ParseTextEntity
 * @brief Tests parsing of a single-line TEXT entity.
 *
 * Ensures that insertion point, height, rotation, and text content
 * are read correctly and validated (positive height, non-empty text).
 */
TEST (DxfParser, ParseTextEntity)
{
   const char *dxf = R"DXF(
0
SECTION
2
ENTITIES
0
TEXT
10
100.0
20
200.0
40
5.0
1
Hello
50
45.0
0
ENDSEC
0
EOF
)DXF";

   auto path = writeTempDxf (dxf);
   DxfParser parser;
   EXPECT_TRUE (parser.load (path));
   const auto &ents = parser.entities ();
   ASSERT_EQ (ents.size (), 1u);

   const auto *txt = static_cast<const DxfText *> (ents[0].get ());
   ASSERT_NE (txt, nullptr);
   EXPECT_EQ (txt->type, "TEXT");
   EXPECT_DOUBLE_EQ (txt->x, 100.0);
   EXPECT_DOUBLE_EQ (txt->y, 200.0);
   EXPECT_DOUBLE_EQ (txt->height, 5.0);
   EXPECT_GT (txt->height, 0.0); // extra: positive height
   EXPECT_DOUBLE_EQ (txt->rotation, 45.0);
   EXPECT_EQ (txt->text, "Hello");
   EXPECT_FALSE (txt->text.empty ()); // extra: non-empty text
}

// -----------------------------------------------------------------------------
// 8) MTEXT
// -----------------------------------------------------------------------------

/**
 * @test DxfParser.ParseMTextEntity
 * @brief Verifies parsing of a multi-line MTEXT entity.
 *
 * Checks that the full text string is concatenated correctly and that
 * rotation (radians) is converted to degrees.
 */
TEST (DxfParser, ParseMTextEntity)
{
   const char *dxf = R"DXF(
0
SECTION
2
ENTITIES
0
MTEXT
10
50.0
20
25.0
40
2.5
1
Hello 
3
World
50
0.785398
0
ENDSEC
0
EOF
)DXF";

   auto path = writeTempDxf (dxf);
   DxfParser parser;
   EXPECT_TRUE (parser.load (path));
   const auto &ents = parser.entities ();
   ASSERT_EQ (ents.size (), 1u);

   const auto *mtxt = static_cast<const DxfMText *> (ents[0].get ());
   ASSERT_NE (mtxt, nullptr);
   EXPECT_EQ (mtxt->type, "MTEXT");
   EXPECT_DOUBLE_EQ (mtxt->x, 50.0);
   EXPECT_DOUBLE_EQ (mtxt->y, 25.0);
   EXPECT_DOUBLE_EQ (mtxt->height, 2.5);
   EXPECT_GT (mtxt->height, 0.0); // extra: positive height
   EXPECT_NEAR (mtxt->rotation, 45.0, 1e-4);
   EXPECT_EQ (mtxt->text, "Hello World");
   EXPECT_FALSE (mtxt->text.empty ()); // extra: non-empty text
}

// -----------------------------------------------------------------------------
// 9) INSERT
// -----------------------------------------------------------------------------

/**
 * @test DxfParser.ParseInsertEntity
 * @brief Ensures correct parsing of INSERT entities.
 *
 * Checks that the block name and insertion point are read, and verifies
 * that attached ATTRIB/SEQEND elements are ignored by the parser.
 */
TEST (DxfParser, ParseInsertEntity)
{
   const char *dxf = R"DXF(
0
SECTION
2
ENTITIES
0
INSERT
2
BLOCK_A
10
10.0
20
20.0
0
ATTRIB
1
SOMEATTR
0
SEQEND
0
ENDSEC
0
EOF
)DXF";

   auto path = writeTempDxf (dxf);
   DxfParser parser;
   EXPECT_TRUE (parser.load (path));
   const auto &ents = parser.entities ();
   ASSERT_EQ (ents.size (), 1u);

   const auto *ins = static_cast<const DxfInsert *> (ents[0].get ());
   ASSERT_NE (ins, nullptr);
   EXPECT_EQ (ins->type, "INSERT");
   EXPECT_EQ (ins->name, "BLOCK_A");
   EXPECT_FALSE (ins->name.empty ()); // extra: non-empty block name
   EXPECT_DOUBLE_EQ (ins->x, 10.0);
   EXPECT_DOUBLE_EQ (ins->y, 20.0);
}

// -----------------------------------------------------------------------------
// 10) UNKNOWN / INVALID
// -----------------------------------------------------------------------------

/**
 * @test DxfParser.UnknownEntitiesIgnored
 * @brief Ensures that unsupported entities do not cause parsing errors.
 *
 * Unsupported types are simply skipped without throwing; only the
 * supported entities should remain in the final list.
 */
TEST (DxfParser, UnknownEntitiesIgnored)
{
   const char *dxf = R"DXF(
0
SECTION
2
ENTITIES
0
UNKNOWNTHING
999
Custom text here
0
LINE
10
1
20
1
11
2
21
2
0
ENDSEC
0
EOF
)DXF";

   auto path = writeTempDxf (dxf);
   DxfParser parser;
   ASSERT_TRUE (parser.load (path));

   const auto &ents = parser.entities ();
   ASSERT_EQ (ents.size (), 1u);
   EXPECT_EQ (ents[0]->type, "LINE");
}

/**
 * @test DxfParser.SkipInvalidEntities
 * @brief Confirms that invalid entities are skipped gracefully.
 *
 * A CIRCLE with negative radius must be skipped; a following LINE
 * must still be present and correctly parsed.
 */
TEST (DxfParser, SkipInvalidEntities)
{
   const char *dxf = R"DXF(
0
SECTION
2
ENTITIES
0
CIRCLE
10
0.0
20
0.0
40
-5.0
0
LINE
10
1.0
20
1.0
11
4.0
21
1.0
0
ENDSEC
0
EOF
)DXF";

   auto path = writeTempDxf (dxf);
   DxfParser parser;
   EXPECT_TRUE (parser.load (path));
   const auto &ents = parser.entities ();

   ASSERT_EQ (ents.size (), 1u); // circle skipped
   EXPECT_EQ (ents[0]->type, "LINE");
   const auto *line = static_cast<const DxfLine *> (ents[0].get ());
   ASSERT_NE (line, nullptr);
   EXPECT_DOUBLE_EQ (line->x1, 1.0);
   EXPECT_DOUBLE_EQ (line->y1, 1.0);
   EXPECT_DOUBLE_EQ (line->x2, 4.0);
   EXPECT_DOUBLE_EQ (line->y2, 1.0);
}

/**
 * @test DxfParserRobust.EmptyFile
 * @brief Ensures that an empty DXF file is handled safely.
 *
 * @details
 * The parser should return false when attempting to load
 * an empty file, and no entities should be created.
 */
TEST (DxfParserRobust, EmptyFile)
{
   auto path = writeTempDxf ("");
   DxfParser parser;
   EXPECT_FALSE (parser.load (path));
   EXPECT_EQ (parser.entities ().size (), 0u);
}

/**
 * @test DxfParserRobust.NoEntitiesSection
 * @brief Handles files without an ENTITIES section.
 *
 * @details
 * If the DXF file contains only non-geometry sections (e.g. HEADER),
 * the parser should return false and produce zero entities.
 */
TEST (DxfParserRobust, NoEntitiesSection)
{
   const char *dxf = R"DXF(
0
SECTION
2
HEADER
9
$ACADVER
1
AC1027
0
ENDSEC
0
EOF
)DXF";
   auto path = writeTempDxf (dxf);
   DxfParser parser;
   EXPECT_FALSE (parser.load (path));
   EXPECT_EQ (parser.entities ().size (), 0u);
}

/**
 * @test DxfParserRobust.AllInvalidEntities
 * @brief Handles DXF files where all entities are invalid.
 *
 * @details
 * When all parsed entities have invalid geometry (e.g., negative or zero radius),
 * the parser should skip them and return false since no valid entities remain.
 */
TEST (DxfParserRobust, AllInvalidEntities)
{
   const char *dxf = R"DXF(
0
SECTION
2
ENTITIES
0
CIRCLE
10
0.0
20
0.0
40
-10.0
0
ARC
10
1.0
20
1.0
40
0.0
0
ENDSEC
0
EOF
)DXF";

   auto path = writeTempDxf (dxf);
   DxfParser parser;
   EXPECT_FALSE (parser.load (path));
   EXPECT_EQ (parser.entities ().size (), 0u);
}

/**
 * @test DxfParserRobust.ValidThenInvalidEntities
 * @brief Verifies that at least one valid entity causes load() to succeed.
 *
 * @details
 * Even if some entities are invalid, the parser should return true
 * if at least one valid entity was successfully parsed.
 */
TEST (DxfParserRobust, ValidThenInvalidEntities)
{
   const char *dxf = R"DXF(
0
SECTION
2
ENTITIES
0
LINE
10
0
20
0
11
10
21
10
0
CIRCLE
10
5
20
5
40
-1.0
0
ENDSEC
0
EOF
)DXF";

   auto path = writeTempDxf (dxf);
   DxfParser parser;
   EXPECT_TRUE (parser.load (path));
   EXPECT_EQ (parser.entities ().size (), 1u);
   EXPECT_EQ (parser.entities ()[0]->type, "LINE");
}

/**
 * @test DxfParserRobust.CorrectEntityCount
 * @brief Verifies that the entity count matches the number of valid entities.
 *
 * @details
 * If multiple valid entities are present in the DXF file,
 * the parser should return true and store all of them in memory.
 */
TEST (DxfParserRobust, CorrectEntityCount)
{
   const char *dxf = R"DXF(
0
SECTION
2
ENTITIES
0
LINE
10
0
20
0
11
1
21
1
0
CIRCLE
10
5
20
5
40
2
0
ENDSEC
0
EOF
)DXF";

   auto path = writeTempDxf (dxf);
   DxfParser parser;
   EXPECT_TRUE (parser.load (path));
   EXPECT_EQ (parser.entities ().size (), 2u);
}