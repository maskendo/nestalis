#include "nestalis/Config.hpp"
#include "nestalis/CutPlan.hpp"
#include "nestalis/PostProcessor.hpp"
#include "nestalis/ProgramReader.hpp"

#include <gtest/gtest.h>

#include <cmath>

using namespace nestalis;

namespace
{
const i64 k = Config::SCALE;

Ring circle (double cx, double cy, double r, int n, bool clockwise)
{
   Ring ring;
   for (int i = 0; i < n; ++i) {
      const double a = 2 * 3.14159265358979323846 * i / n * (clockwise ? -1 : 1);
      ring.push_back (Point {static_cast<i64> (std::llround ((cx + r * std::cos (a)) * k)), static_cast<i64> (std::llround ((cy + r * std::sin (a)) * k))});
   }
   return ring;
}

/// Two sheets: a plate with a round hole, micro-joints, engraving, a remnant line; then a square.
std::vector<CutSheetPlan> job (const CutParams &params)
{
   std::vector<Polygon> first {Polygon {Ring {{10 * k, 10 * k}, {110 * k, 10 * k}, {110 * k, 70 * k}, {10 * k, 70 * k}}, {circle (60, 40, 15, 72, true)}}};
   std::vector<Polygon> second {Polygon {Ring {{10 * k, 10 * k}, {60 * k, 10 * k}, {60 * k, 60 * k}, {10 * k, 60 * k}}, {}}};
   std::vector<CutSheetPlan> plans {CutPlanner::plan (first, params), CutPlanner::plan (second, params)};
   CutPlanner::appendLine (plans[0], CutPoint {150, 0}, CutPoint {150, 300}, params);
   CutPlanner::prependMarks (plans[0], {{{50, 30}, {55, 30}, {55, 35}, {50, 30}}}, params);
   return plans;
}

CutParams parameters ()
{
   CutParams p;
   p.tabs = 2;
   p.tabWidth = 1.0;
   p.tabMinSize = 20.0;
   p.kerf = 0.2;
   return p;
}
} // namespace

TEST (PostProcessor, GenericIsTheSameProgramAsBefore)
{
   const CutParams params = parameters ();
   const auto plans = job (params);
   const std::vector<std::vector<std::string>> names {{"placa"}, {"cuadrado"}};
   EXPECT_EQ (PostProcessor::byId ("iso").write (plans, params, 300.0, "Test", &names), CutPlanner::gcode (plans, params, 300.0, "Test", &names));
}

TEST (PostProcessor, ArcsAreFittedToACircle)
{
   std::vector<CutPoint> pts;
   for (int i = 0; i <= 72; ++i) {
      const double a = 2 * 3.14159265358979323846 * i / 72;
      pts.push_back (CutPoint {100 + 20 * std::cos (a), 50 + 20 * std::sin (a)});
   }
   const auto moves = PostProcessor::fitArcs (pts, 0.05);
   ASSERT_LE (moves.size (), 3u);
   for (const auto &m : moves) {
      EXPECT_EQ (m.arc, 3); // counter-clockwise
      EXPECT_NEAR (m.centre.x, 100.0, 1e-6);
      EXPECT_NEAR (m.centre.y, 50.0, 1e-6);
   }
   EXPECT_NEAR (moves.back ().to.x, 120.0, 1e-9);
   // a square stays four lines
   const auto square = PostProcessor::fitArcs ({{0, 0}, {10, 0}, {10, 10}, {0, 10}, {0, 0}}, 0.01);
   ASSERT_EQ (square.size (), 4u);
   for (const auto &m : square) {
      EXPECT_EQ (m.arc, 0);
   }
}

TEST (PostProcessor, DialectsOfTheUsualControls)
{
   const CutParams params = parameters ();
   const auto plans = job (params);
   const std::string fanuc = PostProcessor::byId ("fanuc").write (plans, params, 300.0, "Test");
   EXPECT_EQ (fanuc.rfind ("%\nN10 O1000\n", 0), std::string::npos); // O and % are not numbered
   EXPECT_EQ (fanuc.rfind ("%\nO1000\n", 0), 0u);
   EXPECT_NE (fanuc.find ("G00 X"), std::string::npos);
   EXPECT_NE (fanuc.find ("G04 X0.500"), std::string::npos);
   EXPECT_NE (fanuc.find ("N10 G21"), std::string::npos);
   EXPECT_TRUE (fanuc.find ("G02 ") != std::string::npos || fanuc.find ("G03 ") != std::string::npos);
   EXPECT_EQ (fanuc.substr (fanuc.size () - 2), "%\n");

   const std::string grbl = PostProcessor::byId ("grbl-laser").write (plans, params, 300.0, "Tést");
   EXPECT_EQ (grbl.find ("\nG4 "), std::string::npos); // no dwell (\"G41/G42\" is in a comment)
   EXPECT_NE (grbl.find ("M4 S1000"), std::string::npos);
   EXPECT_NE (grbl.find ("M4 S150"), std::string::npos); // engraving at 15 %
   EXPECT_NE (grbl.find ("; Test"), std::string::npos); // ASCII comments after a semicolon
   EXPECT_EQ (grbl.find ("("), std::string::npos);

   const std::string hyper = PostProcessor::byId ("hypertherm").write (plans, params, 300.0, "Test");
   EXPECT_NE (hyper.find ("M07"), std::string::npos);
   EXPECT_NE (hyper.find ("M08"), std::string::npos);
   EXPECT_NE (hyper.find ("G41"), std::string::npos);
   EXPECT_NE (hyper.find ("G40"), std::string::npos);
   EXPECT_EQ (hyper.find ("G04"), std::string::npos); // the control pierces with its process table

   const std::string router = PostProcessor::byId ("router").write (plans, params, 300.0, "Test");
   EXPECT_NE (router.find ("M3 S18000"), std::string::npos);
   EXPECT_NE (router.find ("G1 Z-18.5 F600"), std::string::npos);
   EXPECT_NE (router.find ("G1 Z-17.5 (micro-joint)"), std::string::npos);
   EXPECT_NE (router.find ("G0 Z5"), std::string::npos);

   const std::string hpgl = PostProcessor::byId ("hpgl").write ({plans[1]}, params, 300.0, "Test");
   EXPECT_EQ (hpgl.rfind ("IN;\nSP1;\nPU", 0), 0u);
   EXPECT_NE (hpgl.find ("PD"), std::string::npos);
   // the square from x 10 to 60 mm (kerf 0.2: 9.9 to 60.1) in 1/40 mm
   EXPECT_NE (hpgl.find ("2404"), std::string::npos);
   EXPECT_EQ (hpgl.substr (hpgl.size () - 12), "PU0,0;\nSP0;\n");

   // LinuxCNC: the round hole as arcs whose I, J give back its radius (15 mm, less half the kerf)
   const std::string lcnc = PostProcessor::byId ("linuxcnc").write (plans, params, 300.0, "Test");
   size_t arc = lcnc.find ("\nG3 ");
   if (arc == std::string::npos) {
      arc = lcnc.find ("\nG2 ");
   }
   ASSERT_NE (arc, std::string::npos);
   const size_t i = lcnc.find (" I", arc), j = lcnc.find (" J", arc);
   const double I = std::stod (lcnc.substr (i + 2)), J = std::stod (lcnc.substr (j + 2));
   EXPECT_NEAR (std::hypot (I, J), 14.9, 0.02);
}

TEST (PostProcessor, CommentsInTheLanguageOfTheUser)
{
   const CutParams params = parameters ();
   const auto plans = job (params);
   setCommentTranslator ([] (const std::string &english) {
      if (english == "Sheet %1 of %2: %3 contours, %4 mm of cut") {
         return std::string ("Chapa %1 de %2: %3 contornos, %4 mm de corte");
      }
      if (english == "change the sheet and press start") {
         return std::string ("cambia la chapa y pulsa marcha");
      }
      return english;
   });
   const std::string spanish = PostProcessor::byId ("iso").write (plans, params, 300.0, "Test");
   setCommentTranslator (nullptr);
   EXPECT_NE (spanish.find ("(Chapa 1 de 2: "), std::string::npos);
   EXPECT_NE (spanish.find ("(Chapa 2 de 2: "), std::string::npos);
   EXPECT_NE (spanish.find ("M0 (cambia la chapa y pulsa marcha)"), std::string::npos);
   EXPECT_EQ (spanish.find ("Sheet 1 of"), std::string::npos);
   const std::string english = PostProcessor::byId ("iso").write (plans, params, 300.0, "Test");
   EXPECT_NE (english.find ("(Sheet 1 of 2: "), std::string::npos); // without a translator: English
}

TEST (PostProcessor, DxfForControlsWithTheirOwnCam)
{
   CutParams params = parameters ();
   params.kerf = 0.0; // as the GUI does: the control offsets the kerf
   const auto plans = job (params);
   const PostProcessor &dxf = PostProcessor::byId ("dxf");
   ASSERT_EQ (dxf.dialect, PostProcessor::Dialect::Dxf);
   EXPECT_TRUE (dxf.filePerSheet && dxf.machineKerf);
   const std::string first = dxf.write ({plans[0]}, params, 300.0, "Test");
   auto count = [&] (const std::string &text, const std::string &what) {
      size_t n = 0;
      for (size_t at = text.find (what); at != std::string::npos; at = text.find (what, at + 1)) {
         ++n;
      }
      return n;
   };
   // The plate, its hole, the remnant line and the engraved stroke: one polyline each.
   EXPECT_EQ (count (first, "0\nPOLYLINE\n8\nPARTS\n"), 1u);
   EXPECT_EQ (count (first, "0\nPOLYLINE\n8\nHOLES\n"), 1u);
   EXPECT_EQ (count (first, "0\nPOLYLINE\n8\nREMNANT\n"), 1u);
   EXPECT_EQ (count (first, "0\nPOLYLINE\n8\nENGRAVING\n"), 1u);
   // No lead-in: the plate's corners, Y from the bottom (10..70 in the layout -> 230..290).
   EXPECT_NE (first.find ("10\n110.0000\n20\n290.0000\n"), std::string::npos);
   EXPECT_NE (first.find ("10\n10.0000\n20\n230.0000\n"), std::string::npos);
   // Micro-joints are drawn whole: the plate is 4 vertices, closed.
   const size_t plate = first.find ("0\nPOLYLINE\n8\nPARTS\n");
   const size_t end = first.find ("SEQEND", plate);
   EXPECT_EQ (count (first.substr (plate, end - plate), "VERTEX"), 4u);
   EXPECT_EQ (first.substr (first.size () - 4), "EOF\n");
   // The viewer reads it back: the contours as they are, one pierce each.
   const auto r = ProgramReader::read (first);
   EXPECT_TRUE (r.dxf);
   EXPECT_NEAR (r.cutLength, 2 * (100 + 60) + 2 * 3.14159265 * 15 + 300, 0.5); // plate, hole, remnant line
   EXPECT_EQ (r.pierces.size (), 3u);
   EXPECT_GT (r.markLength, 0.0);
   EXPECT_TRUE (r.warnings.empty ());
}
