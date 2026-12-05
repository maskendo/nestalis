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
constexpr double kPi = 3.14159265358979323846;

Ring circle (double cx, double cy, double r, int n, bool clockwise)
{
   Ring ring;
   for (int i = 0; i < n; ++i) {
      const double a = 2 * kPi * i / n * (clockwise ? -1 : 1);
      ring.push_back (Point {static_cast<i64> (std::llround ((cx + r * std::cos (a)) * k)), static_cast<i64> (std::llround ((cy + r * std::sin (a)) * k))});
   }
   return ring;
}

/// Two sheets: a plate with a round hole and a disc, engraving and a remnant line; then a square.
std::vector<CutSheetPlan> job (const CutParams &params)
{
   std::vector<Polygon> first {Polygon {Ring {{10 * k, 10 * k}, {110 * k, 10 * k}, {110 * k, 70 * k}, {10 * k, 70 * k}}, {circle (60, 40, 15, 72, true)}},
                               Polygon {circle (170, 40, 25, 96, false), {}}};
   std::vector<Polygon> second {Polygon {Ring {{10 * k, 10 * k}, {60 * k, 10 * k}, {60 * k, 60 * k}, {10 * k, 60 * k}}, {}}};
   const CutPoint home {0, 300}; // the machine's origin: the bottom-left corner of a 300 mm sheet
   std::vector<CutSheetPlan> plans {CutPlanner::plan (first, params, home), CutPlanner::plan (second, params, home)};
   CutPlanner::appendLine (plans[0], CutPoint {230, 0}, CutPoint {230, 300}, params, home);
   CutPlanner::prependMarks (plans[0], {{{50, 30}, {55, 30}, {55, 35}, {50, 30}}}, params, home);
   return plans;
}

double sum (const std::vector<CutSheetPlan> &plans, double CutSheetPlan::*field)
{
   double s = 0.0;
   for (const auto &p : plans) {
      s += p.*field;
   }
   return s;
}
} // namespace

TEST (ProgramReader, EveryPostprocessorReadsBackAsThePlan)
{
   CutParams params;
   params.kerf = 0.2;
   const auto plans = job (params);
   const double cut = sum (plans, &CutSheetPlan::cutLength);
   const double marks = sum (plans, &CutSheetPlan::markLength);
   int pierces = 0;
   for (const auto &p : plans) {
      pierces += p.pierces;
   }
   for (const PostProcessor &post : PostProcessor::builtIns ()) {
      SCOPED_TRACE (post.id);
      if (post.dialect == PostProcessor::Dialect::Dxf) {
         continue; // a drawing, not a program
      }
      ProgramReader::Result r;
      if (post.filePerSheet) {
         // One file per sheet: read each and add them up.
         for (const auto &plan : plans) {
            const auto one = ProgramReader::read (post.write ({plan}, params, 300.0, "Test"), post.readerOptions ());
            r.cutLength += one.cutLength;
            r.markLength += one.markLength;
            r.arcs += one.arcs;
            r.machineKerf = r.machineKerf || one.machineKerf;
            r.pierces.insert (r.pierces.end (), one.pierces.begin (), one.pierces.end ());
            EXPECT_EQ (one.hpgl, post.dialect == PostProcessor::Dialect::Hpgl);
            EXPECT_EQ (one.essi, post.dialect == PostProcessor::Dialect::Essi);
            EXPECT_TRUE (one.warnings.empty ()) << one.warnings.front ();
         }
         r.sheets = 2;
      } else {
         r = ProgramReader::read (post.write (plans, params, 300.0, "Test"), post.readerOptions ());
         EXPECT_TRUE (r.warnings.empty ()) << r.warnings.front ();
      }
      // Arcs follow the circles within their tolerance; HP-GL rounds to 1/40 mm, ESSI to 0.1 mm.
      EXPECT_NEAR (r.cutLength, cut, cut * (post.dialect == PostProcessor::Dialect::Essi ? 0.006 : 0.002));
      EXPECT_NEAR (r.markLength, marks, 0.05);
      EXPECT_EQ (static_cast<int> (r.pierces.size ()), pierces);
      EXPECT_EQ (r.sheets, 2);
      if (post.arcs) {
         EXPECT_GT (r.arcs, 0);
      }
      EXPECT_EQ (r.machineKerf, post.machineKerf);
   }
}

TEST (ProgramReader, TheTimeOfTheGenericProgramIsThePlansTime)
{
   CutParams params;
   const auto plans = job (params);
   ProgramReader::Options o;
   o.rapid = params.rapid;
   const auto r = ProgramReader::read (PostProcessor::byId ("iso").write (plans, params, 300.0, "Test"), o);
   EXPECT_NEAR (r.seconds, sum (plans, &CutSheetPlan::seconds), sum (plans, &CutSheetPlan::seconds) * 0.005);
   EXPECT_NEAR (r.dwellSeconds, params.pierceSeconds * r.pierces.size (), 1e-9);
   ASSERT_EQ (static_cast<int> (r.lineEnd.size ()), r.lines);
   EXPECT_DOUBLE_EQ (r.lineEnd.back (), r.seconds);
   // The sheets: each one where its parts are, the moves in order of time.
   ASSERT_EQ (r.sheetBounds.size (), 2u);
   EXPECT_NEAR (r.sheetBounds[1].maxX, 60.0, 0.5);
   for (size_t i = 1; i < r.moves.size (); ++i) {
      EXPECT_GE (r.moves[i].t0, r.moves[i - 1].t1 - 1e-9);
   }
}

TEST (ProgramReader, ArcsUnitsAndDialects)
{
   // A full circle with I J, and half of one with R; inches; incremental.
   auto r = ProgramReader::read ("G21 G90\nG0 X10 Y0\nM3\nG3 X10 Y0 I-10 J0 F1000\nG2 X-10 Y0 R10\nM5\n");
   ASSERT_EQ (r.moves.size (), 3u);
   EXPECT_NEAR (r.moves[1].length, 2 * kPi * 10, 1e-9);
   EXPECT_NEAR (r.moves[2].length, kPi * 10, 1e-9);
   EXPECT_NEAR (r.moves[2].centre.x, 0.0, 1e-9);
   EXPECT_NEAR (r.moves[2].at ((r.moves[2].t0 + r.moves[2].t1) / 2).y, -10.0, 1e-9); // clockwise from the right: underneath
   EXPECT_NEAR (r.seconds, r.rapidLength / 20000 * 60 + r.cutLength / 1000 * 60, 1e-9);

   r = ProgramReader::read ("G20 G91\nM3\nG1 X1 F10\nG1 Y1\n");
   EXPECT_TRUE (r.inches);
   EXPECT_NEAR (r.cutLength, 2 * 25.4, 1e-9);
   EXPECT_NEAR (r.moves.back ().to.y, 25.4, 1e-9);

   // Fanuc: G04 X is a dwell, not a move; P in milliseconds. Sinumerik: G4 F in seconds.
   r = ProgramReader::read ("%\nO1000\nN10 G00 X5 Y5\nN20 M03 S1000\nN30 G04 X0.300\nN40 G01 X15 Y5 F600\nN50 G04 P500\nN60 M05\nN70 M30\n%\n");
   EXPECT_NEAR (r.dwellSeconds, 0.8, 1e-9);
   EXPECT_EQ (r.moves.size (), 2u);
   EXPECT_EQ (r.pierces.size (), 1u);
   r = ProgramReader::read ("G71 G90 ; mm\nG0 X1 Y1\nM3 S1000\nG4 F0.5\nG1 X2\nM5\n");
   EXPECT_NEAR (r.dwellSeconds, 0.5, 1e-9);
   EXPECT_TRUE (r.warnings.empty ());

   // Torch codes: M07 on, M08 off, M09/M10 the marker. Micro-joint: no new pierce.
   r = ProgramReader::read ("G00 X0 Y0\nM09\nG01 X5 F1000\nM10\nG00 X10 Y0\nM07\nG01 X20\nM08\nG01 X21\nM07\nG01 X30\nM08\n");
   EXPECT_NEAR (r.markLength, 5.0, 1e-9);
   EXPECT_NEAR (r.cutLength, 19.0, 1e-9);
   EXPECT_NEAR (r.bridgeLength, 1.0, 1e-9);
   EXPECT_EQ (r.pierces.size (), 1u);
   EXPECT_EQ (r.ignitions, 3);

   // A program stop: the next sheet. Things it does not know: warnings with the line.
   r = ProgramReader::read ("G0 X1 Y1\nM3\nG1 X2\nM5\nM0\nG0 X1 Y1\nG73 X3\nM3\nG1 X5\nM5\nQQ\n");
   EXPECT_EQ (r.sheets, 2);
   EXPECT_EQ (r.moves.back ().sheet, 1);
   ASSERT_GE (r.warnings.size (), 2u);
   EXPECT_EQ (r.warnings[0].rfind ("line 7:", 0), 0u) << r.warnings[0];

   // HP-GL: 40 units per mm, pen 2 marks.
   r = ProgramReader::read ("IN;SP1;PU0,0;PD400,0,400,400;PU;SP2;PU0,0;PD0,40;SP0;");
   EXPECT_TRUE (r.hpgl);
   EXPECT_NEAR (r.cutLength, 20.0, 1e-9);
   EXPECT_NEAR (r.markLength, 1.0, 1e-9);
   EXPECT_EQ (r.pierces.size (), 1u);
}
