#include "nestalis/Config.hpp"
#include "nestalis/Geometry.hpp"
#include "nestalis/io/DxfImport.hpp"
#include "nestalis/io/DxfParser.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <string>

using namespace nestalis;

namespace
{
const double S = static_cast<double> (Config::SCALE);

std::string writeTemp (const std::string &name, const std::string &body)
{
   const std::string path = ::testing::TempDir () + name;
   std::ofstream (path) << body;
   return path;
}

std::string section (const std::string &entities, const std::string &header = "")
{
   return "0\nSECTION\n2\nHEADER\n" + header + "0\nENDSEC\n0\nSECTION\n2\nENTITIES\n" + entities + "0\nENDSEC\n0\nEOF\n";
}

std::string line (double x1, double y1, double x2, double y2)
{
   return "0\nLINE\n8\n0\n10\n" + std::to_string (x1) + "\n20\n" + std::to_string (y1) + "\n11\n" + std::to_string (x2) + "\n21\n"
          + std::to_string (y2) + "\n";
}

std::string arcEntity (double cx, double cy, double r, double a0, double a1)
{
   return "0\nARC\n8\n0\n10\n" + std::to_string (cx) + "\n20\n" + std::to_string (cy) + "\n40\n" + std::to_string (r) + "\n50\n"
          + std::to_string (a0) + "\n51\n" + std::to_string (a1) + "\n";
}

std::string circle (double cx, double cy, double r)
{
   return "0\nCIRCLE\n8\n0\n10\n" + std::to_string (cx) + "\n20\n" + std::to_string (cy) + "\n40\n" + std::to_string (r) + "\n";
}

std::string lwRect (double x, double y, double w, double h)
{
   return "0\nLWPOLYLINE\n8\n0\n90\n4\n70\n1\n10\n" + std::to_string (x) + "\n20\n" + std::to_string (y) + "\n10\n" + std::to_string (x + w)
          + "\n20\n" + std::to_string (y) + "\n10\n" + std::to_string (x + w) + "\n20\n" + std::to_string (y + h) + "\n10\n"
          + std::to_string (x) + "\n20\n" + std::to_string (y + h) + "\n";
}

std::string text (double x, double y, const std::string &t)
{
   return "0\nTEXT\n8\n0\n10\n" + std::to_string (x) + "\n20\n" + std::to_string (y) + "\n40\n5.0\n1\n" + t + "\n";
}

double areaMm2 (const Polygon &p)
{
   return std::fabs (static_cast<double> (Geometry::area (p))) / (S * S);
}

Box boxMm (const Part &p)
{
   return Geometry::boundingBox (p.shape.outer);
}
} // namespace

TEST (DxfImport, ArcsDrawnFromBelowAreTurnedTheRightWayRound)
{
   // A slot 100 long, 40 wide: two lines and two half circles, the half circles written as 3D CAD
   // often does, seen from below (extrusion 0, 0, -1: X mirrored, the angles run the other way).
   auto below = [] (double cx, double cy, double r, double a0, double a1) {
      return "0\nARC\n8\n0\n10\n" + std::to_string (-cx) + "\n20\n" + std::to_string (cy) + "\n30\n0.0\n40\n" + std::to_string (r) + "\n50\n"
             + std::to_string (180.0 - a1) + "\n51\n" + std::to_string (180.0 - a0) + "\n210\n0.0\n220\n0.0\n230\n-1.0\n";
   };
   const std::string path = writeTemp ("below.dxf", section (line (0, 0, 100, 0) + below (100, 20, 20, -90, 90) + line (100, 40, 0, 40)
                                                             + below (0, 20, 20, 90, 270)));
   const DxfImportResult r = DxfImport::fromFile (path, "slot");
   ASSERT_EQ (r.parts.size (), 1u);
   EXPECT_EQ (r.openContours, 0);
   EXPECT_EQ (r.turned, 2);
   EXPECT_FALSE (r.otherPlane);
   EXPECT_NEAR (areaMm2 (r.parts[0].shape), 100.0 * 40.0 + M_PI * 20.0 * 20.0, 2.0);
   const Box b = boxMm (r.parts[0]);
   EXPECT_NEAR ((b.max_x - b.min_x) / S, 140.0, 0.05);

   // A plate drawn as usual with a hole written from below (one LWPOLYLINE, X mirrored, a bulge
   // the other way): the hole must land in the plate, its round end bulging out of the box
   // (bulge -1 seen from below; read as it comes it would cut in).
   // Hole on the sheet: x 60..80, y 20..40, a half circle of radius 10 on its right side.
   const std::string hole = "0\nLWPOLYLINE\n8\n0\n90\n4\n70\n1\n38\n0.0\n"
                            "10\n-60.0\n20\n20.0\n42\n0.0\n10\n-80.0\n20\n20.0\n42\n-1.0\n10\n-80.0\n20\n40.0\n42\n0.0\n10\n-60.0\n20\n40.0\n42\n0.0\n"
                            "210\n0.0\n220\n0.0\n230\n-1.0\n";
   const DxfImportResult plate = DxfImport::fromFile (writeTemp ("below_lw.dxf", section (lwRect (0, 0, 120, 60) + hole)), "plate");
   ASSERT_EQ (plate.parts.size (), 1u); // read as it comes, the hole would be a part of its own at x -80..-60
   ASSERT_EQ (plate.parts[0].shape.holes.size (), 1u);
   EXPECT_EQ (plate.turned, 1);
   const double holeArea = 20.0 * 20.0 + M_PI * 10.0 * 10.0 / 2.0; // bulging out; cut in would be 400 - 157
   EXPECT_NEAR (areaMm2 (plate.parts[0].shape), 120.0 * 60.0 - holeArea, 1.0);
   Polygon only;
   only.outer = plate.parts[0].shape.holes[0];
   const Box hb = Geometry::boundingBox (only.outer);
   EXPECT_NEAR ((hb.max_x - hb.min_x) / S, 30.0, 0.05); // 20 straight + the half circle's 10
}

TEST (DxfImport, APartDrawnOnAnotherPlaneIsLaidFlat)
{
   // A plate 100 × 50 with a hole, drawn on the XZ plane (Y = 0), as a flat pattern from 3D CAD.
   auto line3 = [] (double x1, double z1, double x2, double z2) {
      return "0\nLINE\n8\n0\n10\n" + std::to_string (x1) + "\n20\n0.0\n30\n" + std::to_string (z1) + "\n11\n" + std::to_string (x2)
             + "\n21\n0.0\n31\n" + std::to_string (z2) + "\n";
   };
   const std::string path =
      writeTemp ("xz.dxf", section (line3 (0, 0, 100, 0) + line3 (100, 0, 100, 50) + line3 (100, 50, 0, 50) + line3 (0, 50, 0, 0) + line3 (40, 20, 60, 20)
                                    + line3 (60, 20, 60, 30) + line3 (60, 30, 40, 30) + line3 (40, 30, 40, 20)));
   const DxfImportResult r = DxfImport::fromFile (path, "xz");
   ASSERT_EQ (r.parts.size (), 1u);
   EXPECT_TRUE (r.otherPlane);
   EXPECT_FALSE (r.notFlat);
   EXPECT_EQ (r.parts[0].shape.holes.size (), 1u);
   EXPECT_NEAR (areaMm2 (r.parts[0].shape), 5000.0 - 200.0, 1e-6);
   const Box b = boxMm (r.parts[0]);
   EXPECT_NEAR ((b.max_x - b.min_x) / S, 100.0, 1e-6);
   EXPECT_NEAR ((b.max_y - b.min_y) / S, 50.0, 1e-6);

   // A circle on the YZ plane (its extrusion along X): still a circle once laid flat.
   const std::string yz = "0\nCIRCLE\n8\n0\n10\n10.0\n20\n20.0\n30\n7.0\n40\n25.0\n210\n1.0\n220\n0.0\n230\n0.0\n";
   const DxfImportResult c = DxfImport::fromFile (writeTemp ("yz.dxf", section (yz)), "disc");
   ASSERT_EQ (c.parts.size (), 1u);
   EXPECT_TRUE (c.otherPlane);
   EXPECT_NEAR (areaMm2 (c.parts[0].shape), M_PI * 25.0 * 25.0, 3.0);
}

TEST (DxfImport, PlateWithHoleNamedByText)
{
   // 100 x 60 plate with a 10 mm hole; the text names it and asks for 3 copies.
   const auto path = writeTemp ("plate.dxf", section (lwRect (0, 0, 100, 60) + circle (30, 30, 10) + text (50, 40, "placa x3")));
   const auto r = DxfImport::fromFile (path, "part");
   ASSERT_TRUE (r.error.empty ());
   ASSERT_EQ (r.parts.size (), 1u);
   const Part &p = r.parts[0];
   EXPECT_EQ (p.id, "placa");
   EXPECT_EQ (p.copies, 3);
   ASSERT_EQ (p.shape.holes.size (), 1u);
   EXPECT_NEAR (areaMm2 (p.shape), 6000.0 - M_PI * 100.0, 2.0);
   const Box b = boxMm (p);
   EXPECT_NEAR ((b.max_x - b.min_x) / S, 100.0, 1e-3);
   EXPECT_NEAR ((b.max_y - b.min_y) / S, 60.0, 1e-3);
}

TEST (DxfImport, LinesAndArcsAreChainedInAnyOrderAndDirection)
{
   // A 80 x 40 slot drawn as two lines and two half circles, shuffled, one line reversed.
   std::string e;
   e += arcEntity (80, 20, 20, -90, 90); // right end
   e += line (20, 0, 80, 0);
   e += arcEntity (20, 20, 20, 90, 270); // left end
   e += line (20, 40, 80, 40);
   const auto r = DxfImport::fromEntities ([&] {
      DxfParser parser;
      EXPECT_TRUE (parser.load (writeTemp ("slot.dxf", section (e))));
      return parser.entities ();
   }(), "ranura");
   ASSERT_EQ (r.parts.size (), 1u);
   EXPECT_EQ (r.openContours, 0);
   EXPECT_EQ (r.parts[0].id, "ranura_1");
   EXPECT_NEAR (areaMm2 (r.parts[0].shape), 60.0 * 40.0 + M_PI * 400.0, 2.0);
   const Box b = boxMm (r.parts[0]);
   EXPECT_NEAR ((b.max_x - b.min_x) / S, 100.0, 0.05);
}

TEST (DxfImport, IdenticalPartsBecomeCopiesAndPartsInHolesStandAlone)
{
   std::string e;
   e += lwRect (0, 0, 50, 20) + lwRect (100, 0, 50, 20) + lwRect (200, 0, 50, 20); // three equal
   e += lwRect (0, 100, 200, 200) + lwRect (20, 120, 160, 160); // a frame...
   e += lwRect (50, 150, 30, 30); // ...and a part inside its window
   e += line (500, 500, 600, 500) + line (600, 500, 600, 600); // open: ignored
   const auto r = DxfImport::fromFile (writeTemp ("mix.dxf", section (e)), "p");
   EXPECT_EQ (r.openContours, 1);
   ASSERT_EQ (r.parts.size (), 3u);
   int copies = 0, withHole = 0;
   for (const auto &p : r.parts) {
      copies += p.copies;
      withHole += p.shape.holes.empty () ? 0 : 1;
   }
   EXPECT_EQ (copies, 5); // 3 strips + frame + inner square
   EXPECT_EQ (withHole, 1);
}

TEST (DxfImport, UnitsFromTheHeader)
{
   // Drawn in inches: a 2" x 1" rectangle.
   const auto path = writeTemp ("inch.dxf", section (lwRect (0, 0, 2, 1), "9\n$INSUNITS\n70\n1\n"));
   const auto r = DxfImport::fromFile (path, "p");
   ASSERT_EQ (r.parts.size (), 1u);
   EXPECT_DOUBLE_EQ (r.unitToMm, 25.4);
   const Box b = boxMm (r.parts[0]);
   EXPECT_NEAR ((b.max_x - b.min_x) / S, 50.8, 1e-3);
}

TEST (DxfImport, BulgesMakeArcs)
{
   // A 40 x 20 rectangle whose right side is a half circle bulging out (bulge 1 = 180 degrees).
   const std::string lw = "0\nLWPOLYLINE\n8\n0\n90\n4\n70\n1\n10\n0\n20\n0\n10\n40\n20\n0\n42\n1.0\n10\n40\n20\n20\n10\n0\n20\n20\n";
   const auto r = DxfImport::fromFile (writeTemp ("bulge.dxf", section (lw)), "p");
   ASSERT_EQ (r.parts.size (), 1u);
   EXPECT_NEAR (areaMm2 (r.parts[0].shape), 800.0 + M_PI * 50.0, 1.0);
   const Box b = boxMm (r.parts[0]);
   EXPECT_NEAR ((b.max_x - b.min_x) / S, 50.0, 0.05);
}

TEST (DxfWriter, WritesWhatTheParserReadsBack)
{
   DxfWriter w;
   w.addLayer ("PARTS", 7);
   w.addLayer ("LABELS", 3);
   w.addPolyline ("PARTS", {{0, 0}, {30, 0}, {30, 10}, {0, 10}});
   w.addPolyline ("PARTS", {{50, 0}, {60, 0}, {60, 10}}, false);
   w.addText ("LABELS", 5, 5, 3, "hola");
   const std::string path = writeTemp ("out.dxf", w.str ());
   DxfParser parser;
   ASSERT_TRUE (parser.load (path));
   int polylines = 0, texts = 0;
   for (const auto &e : parser.entities ()) {
      polylines += e->type == "POLYLINE";
      texts += e->type == "TEXT";
   }
   EXPECT_EQ (polylines, 2);
   EXPECT_EQ (texts, 1);
   // And the closed one comes back as a part with the name of the text inside it.
   const auto r = DxfImport::fromFile (path, "p");
   ASSERT_EQ (r.parts.size (), 1u);
   EXPECT_EQ (r.parts[0].id, "hola");
   EXPECT_EQ (r.openContours, 1);
}


// Lines on a bend or marking layer are not outlines: they stay on their part, to be engraved.
TEST (DxfImport, BendLinesBecomeMarksOfTheirPart)
{
   auto onLayer = [] (std::string e, const std::string &layer) { return e.replace (e.find ("\n8\n0\n"), 5, "\n8\n" + layer + "\n"); };
   const std::string body = lwRect (0, 0, 200, 100) + onLayer (line (50, 0, 50, 100), "BEND_UP") + onLayer (line (150, 0, 150, 100), "Plegado")
                            + lwRect (300, 0, 50, 50) + onLayer (line (500, 0, 600, 0), "BEND") // on no part
                            + onLayer (lwRect (0, 200, 80, 60), "MARCO"); // a frame, not a mark: a part
   const DxfImportResult r = DxfImport::fromFile (writeTemp ("bend.dxf", section (body)), "p");
   ASSERT_TRUE (r.error.empty ());
   EXPECT_EQ (r.parts.size (), 3u);
   EXPECT_EQ (r.markLines, 2);
   EXPECT_EQ (r.strayMarks, 1);
   const Part *plate = nullptr;
   for (const Part &p : r.parts) {
      if (std::fabs (areaMm2 (p.shape) - 20000.0) < 1.0) plate = &p;
   }
   ASSERT_NE (plate, nullptr);
   ASSERT_EQ (plate->marks.size (), 2u);
   // In the part's own coordinates (from its corner, Y down): x = 50 and x = 150, the whole height.
   std::vector<double> xs;
   for (const Ring &m : plate->marks) {
      ASSERT_EQ (m.size (), 2u);
      EXPECT_EQ (m[0].x, m[1].x);
      EXPECT_NEAR (std::fabs (static_cast<double> (m[0].y - m[1].y)) / S, 100.0, 1e-6);
      xs.push_back (static_cast<double> (m[0].x) / S);
   }
   std::sort (xs.begin (), xs.end ());
   EXPECT_NEAR (xs[0], 50.0, 1e-6);
   EXPECT_NEAR (xs[1], 150.0, 1e-6);
}

TEST (DxfImport, BendLayersSayTheAngle)
{
   EXPECT_DOUBLE_EQ (layerBendAngle ("BEND"), 90.0);
   EXPECT_DOUBLE_EQ (layerBendAngle ("bend_down"), -90.0);
   EXPECT_DOUBLE_EQ (layerBendAngle ("BEND_UP_45"), 45.0);
   EXPECT_DOUBLE_EQ (layerBendAngle ("PLIEGUE_ABAJO_135"), -135.0);
   EXPECT_DOUBLE_EQ (layerBendAngle ("Pliegue arriba 22,5"), 22.5);
   EXPECT_DOUBLE_EQ (layerBendAngle ("FOLD 30DEG"), 30.0);
   EXPECT_DOUBLE_EQ (layerBendAngle ("BEND2"), 90.0); // a count, not an angle
   EXPECT_DOUBLE_EQ (layerBendAngle ("MARKING"), 0.0);
   EXPECT_DOUBLE_EQ (layerBendAngle ("CUT"), 0.0);
   for (double a : {90.0, -90.0, 45.0, -135.0, 22.5, 0.0}) {
      EXPECT_DOUBLE_EQ (layerBendAngle (bendLayerName (a)), a) << bendLayerName (a);
   }
   EXPECT_EQ (bendLayerName (-22.5), "BEND_DOWN_22.5");
}

TEST (DxfImport, FlatPatternsGoAndComeBackWithTheirBends)
{
   const std::int64_t S = Config::SCALE;
   auto rect = [S] (double x, double y, double w, double h) {
      return Ring {{std::llround (x * S), std::llround (y * S)}, {std::llround ((x + w) * S), std::llround (y * S)},
                   {std::llround ((x + w) * S), std::llround ((y + h) * S)}, {std::llround (x * S), std::llround ((y + h) * S)}};
   };
   auto line = [S] (double x0, double y0, double x1, double y1) {
      return Ring {{std::llround (x0 * S), std::llround (y0 * S)}, {std::llround (x1 * S), std::llround (y1 * S)}};
   };
   Part a;
   a.id = "bracket";
   a.copies = 4;
   a.shape.outer = rect (0, 0, 120, 80);
   a.shape.holes.push_back (rect (50, 30, 20, 20));
   a.marks = {line (20, 0, 20, 80), line (100, 0, 100, 80), line (40, 10, 80, 10)};
   a.bendAngles = {90.0, -45.0, 0.0}; // the last one only marked
   Part b;
   b.id = "Tray 300x200x40"; // ends as a count would: still one copy
   b.shape.outer = rect (0, 0, 60, 40);
   const std::string text = flatPatternsDxf ({a, b});
   EXPECT_NE (text.find ("BEND_UP_90"), std::string::npos);
   EXPECT_NE (text.find ("BEND_DOWN_45"), std::string::npos);
   EXPECT_NE (text.find ("UP 90%%d"), std::string::npos);
   const std::string path = writeTemp ("flat.dxf", text);
   const DxfImportResult r = DxfImport::fromFile (path, "p");
   ASSERT_EQ (r.parts.size (), 2u);
   const Part *back = nullptr;
   for (const Part &p : r.parts) {
      if (p.id == "bracket") back = &p;
   }
   ASSERT_NE (back, nullptr); // named by its text, not by the "UP 90°" notes
   EXPECT_TRUE (std::any_of (r.parts.begin (), r.parts.end (), [] (const Part &p) { return p.id == "Tray 300x200x40" && p.copies == 1; }));
   EXPECT_EQ (back->copies, 4);
   EXPECT_EQ (back->shape.holes.size (), 1u);
   ASSERT_EQ (back->marks.size (), 3u);
   std::vector<double> angles (back->bendAngles.begin (), back->bendAngles.end ());
   std::sort (angles.begin (), angles.end ());
   ASSERT_EQ (angles.size (), 3u);
   EXPECT_DOUBLE_EQ (angles[0], -45.0);
   EXPECT_DOUBLE_EQ (angles[1], 0.0);
   EXPECT_DOUBLE_EQ (angles[2], 90.0);
   // Where they are: the +90 line stays 20 mm from the left edge.
   for (size_t i = 0; i < back->marks.size (); ++i) {
      if (back->bendAngle (i) == 90.0) {
         EXPECT_NEAR (back->marks[i].front ().x / static_cast<double> (S), 20.0, 1e-3);
      }
   }
}
