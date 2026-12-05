// Learning a postprocessor from a program the machine already runs.
#include "nestalis/CutPlan.hpp"
#include "nestalis/PostLearner.hpp"
#include "nestalis/ProgramReader.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <sstream>
#include <string>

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

std::vector<CutSheetPlan> job (const CutParams &params)
{
   std::vector<Polygon> first {Polygon {Ring {{10 * k, 10 * k}, {110 * k, 10 * k}, {110 * k, 70 * k}, {10 * k, 70 * k}},
                                        {circle (60, 40, 15, 72, true), circle (30, 25, 3, 24, true)}}};
   std::vector<Polygon> second {Polygon {Ring {{10 * k, 10 * k}, {60 * k, 10 * k}, {60 * k, 60 * k}, {10 * k, 60 * k}}, {}}};
   std::vector<CutSheetPlan> plans {CutPlanner::plan (first, params), CutPlanner::plan (second, params)};
   CutPlanner::prependMarks (plans[0], {{{50, 30}, {55, 30}, {55, 35}, {50, 30}}}, params);
   return plans;
}

/// The program without comments and blank lines: what the control executes.
std::string executed (const std::string &text)
{
   std::istringstream in (text);
   std::string line, out;
   while (std::getline (in, line)) {
      std::string s;
      int depth = 0;
      for (char c : line) {
         if (c == ';' && depth == 0) {
            break;
         }
         if (c == '(') {
            ++depth;
         } else if (c == ')') {
            --depth;
         } else if (depth == 0) {
            s += c;
         }
      }
      while (!s.empty () && (s.back () == ' ' || s.back () == '\r')) {
         s.pop_back ();
      }
      if (!s.empty ()) {
         out += s + "\n";
      }
   }
   return out;
}

std::string value (const PostLearner::Result &r, const std::string &label)
{
   for (const auto &f : r.found) {
      if (f.first == label) {
         return f.second;
      }
   }
   return "?";
}
} // namespace

TEST (PostLearner, LearnsEveryBuiltInFromItsOwnProgram)
{
   for (int variant = 0; variant < 2; ++variant) {
      CutParams params;
      params.kerf = 0.2;
      if (variant == 0) {
         params.tabs = 2;
         params.tabWidth = 1.0;
         params.tabMinSize = 20.0;
      } else {
         params.pierceSeconds = 1.5;
         params.markPower = 25;
      }
      const auto plans = job (params);
      for (const PostProcessor &post : PostProcessor::builtIns ()) {
         SCOPED_TRACE (post.id + " variant " + std::to_string (variant));
         const std::string original = post.write (plans, params, 300.0, "T");
         const PostLearner::Result learned = PostLearner::learn (original, "machine." + post.extension);
         EXPECT_TRUE (learned.understood);
         // Written again with what was learned, the program the control executes is the same.
         EXPECT_EQ (executed (learned.post.write (plans, params, 300.0, "T")), executed (original));
         EXPECT_TRUE (learned.post.check (plans, params, 300.0).ok);
         EXPECT_EQ (learned.post.extension, post.extension);
      }
   }
}

TEST (PostLearner, AFanucLaserWithGasCodesAndPaddedNumbers)
{
   // Another CAM's style: N0001, no spaces, decimal points, gas before the beam, a block end code.
   const std::string program = "%\r\n"
                               "O0042\r\n"
                               "(LASER JOB 42)\r\n"
                               "N0001G90G21\r\n"
                               "N0002G00X10.Y10.\r\n"
                               "N0003M102\r\n"
                               "N0004M103\r\n"
                               "N0005G01X100.Y10.F3000.\r\n"
                               "N0006X100.Y60.\r\n"
                               "N0007X10.Y60.\r\n"
                               "N0008X10.Y10.\r\n"
                               "N0009M104\r\n"
                               "N0010M105\r\n"
                               "N0011G00X40.Y35.\r\n"
                               "N0012M102\r\n"
                               "N0013M103\r\n"
                               "N0014G01X50.Y35.F3000.\r\n"
                               "N0015G02X50.Y35.I-10.J0.\r\n"
                               "N0016M104\r\n"
                               "N0017M105\r\n"
                               "N0018G00X0.Y0.\r\n"
                               "N0019M30\r\n"
                               "%\r\n";
   const PostLearner::Result r = PostLearner::learn (program, "C:\\CNC\\JOB42.NC");
   ASSERT_TRUE (r.understood);
   const PostProcessor &p = r.post;
   EXPECT_EQ (p.id, "learned-job42");
   EXPECT_EQ (p.extension, "nc");
   EXPECT_TRUE (p.crlf);
   EXPECT_TRUE (p.lineNumbers);
   EXPECT_EQ (p.lineStart, 1);
   EXPECT_EQ (p.lineStep, 1);
   EXPECT_EQ (p.lineDigits, 4);
   EXPECT_FALSE (p.spaces);
   EXPECT_TRUE (p.decimalPoint);
   EXPECT_GE (p.decimals, 3) << "whole millimetres in the sample: not a reason to round the parts";
   EXPECT_TRUE (p.twoDigitCodes);
   EXPECT_EQ (p.commentOpen, "(");
   EXPECT_EQ (p.beamOn, "M103");
   EXPECT_EQ (p.beamOff, "M104");
   ASSERT_EQ (p.contourStart.size (), 1u);
   EXPECT_EQ (p.contourStart[0], "M102");
   ASSERT_EQ (p.contourEnd.size (), 1u);
   EXPECT_EQ (p.contourEnd[0], "M105");
   EXPECT_FALSE (p.pierceDwell);
   EXPECT_TRUE (p.arcs);
   EXPECT_EQ (p.arcCentre, PostProcessor::ArcCentre::Relative);
   EXPECT_EQ (p.programNumber, 42);
   ASSERT_EQ (p.programStart.size (), 2u);
   EXPECT_EQ (p.programStart[1], "O{program}");
   ASSERT_EQ (p.setup.size (), 1u);
   EXPECT_EQ (p.setup[0], "G90G21");
   EXPECT_EQ (p.programEnd.back (), "%");
   EXPECT_EQ (value (r, "Switch on"), "M103");
   EXPECT_EQ (value (r, "Before switching on"), "M102");
   EXPECT_EQ (r.contours, 2);
   // What it writes for a job of Nestalis: the same style, and it cuts the plan.
   CutParams params;
   const auto plans = job (params);
   const std::string text = p.write (plans, params, 300.0, "T");
   EXPECT_NE (text.find ("N0001G90G21\r\n"), std::string::npos) << text.substr (0, 200);
   EXPECT_NE (text.find ("M102\r\n"), std::string::npos);
   EXPECT_NE (text.find ("M103\r\n"), std::string::npos);
   EXPECT_EQ (text.find (" X"), std::string::npos);
   EXPECT_TRUE (p.check (plans, params, 300.0).ok);
}

TEST (PostLearner, InchesIncrementalAndRadiusArcs)
{
   const std::string program = "G20 G91\n"
                               "G0 X1.0 Y1.0\n"
                               "M7\n"
                               "G4 P1.5\n"
                               "G1 X2.0 Y0 F120\n"
                               "G3 X0 Y2.0 R1.0\n"
                               "G1 X-2.0 Y0\n"
                               "M8\n"
                               "G0 X-1.0 Y-3.0\n"
                               "M2\n";
   const PostLearner::Result r = PostLearner::learn (program);
   ASSERT_TRUE (r.understood);
   const PostProcessor &p = r.post;
   EXPECT_TRUE (p.inches);
   EXPECT_TRUE (p.incremental);
   EXPECT_EQ (p.arcCentre, PostProcessor::ArcCentre::Radius);
   EXPECT_EQ (p.beamOn, "M7");
   EXPECT_EQ (p.beamOff, "M8");
   EXPECT_TRUE (p.pierceDwell);
   EXPECT_EQ (p.dwell, "G4 P{s}");
   EXPECT_EQ (p.commentOpen, "") << "no comments in the program: none in what it writes";
   CutParams params;
   const auto plans = job (params);
   const PostProcessor::Check c = p.check (plans, params, 300.0);
   EXPECT_TRUE (c.ok);
   const std::string text = p.write (plans, params, 300.0, "T");
   EXPECT_EQ (text.find ('('), std::string::npos);
   EXPECT_NE (text.find ("G20 G91"), std::string::npos);
}

TEST (PostLearner, AbsoluteArcCentres)
{
   // A circle of radius 10 round (50, 50): I J are the centre itself.
   const std::string program = "G90\nG0 X40 Y50\nM3\nG2 X60 Y50 I50 J50\nG2 X40 Y50 I50 J50\nM5\nM30\n";
   const PostLearner::Result r = PostLearner::learn (program);
   EXPECT_EQ (r.post.arcCentre, PostProcessor::ArcCentre::Absolute);
   const std::string relative = "G90\nG0 X40 Y50\nM3\nG2 X60 Y50 I10 J0\nG2 X40 Y50 I-10 J0\nM5\nM30\n";
   EXPECT_EQ (PostLearner::learn (relative).post.arcCentre, PostProcessor::ArcCentre::Relative);
}

TEST (PostLearner, EssiAndARouter)
{
   const std::string essi = "%\n81\n38\n5\n-440+300\n6\n29\n7\n+880+0\n+60-60+0-60-\n+0-480\n8\n38\n0\n";
   const PostLearner::Result e = PostLearner::learn (essi, "part.esi");
   EXPECT_TRUE (e.understood);
   EXPECT_EQ (e.post.dialect, PostProcessor::Dialect::Essi);
   EXPECT_TRUE (e.post.machineKerf);
   EXPECT_TRUE (e.post.arcs);
   EXPECT_EQ (e.post.beamOn, "7");
   EXPECT_EQ (e.post.extension, "esi");

   const std::string router = "G21 G90\nM3 S12000\nG0 Z10\nG0 X10 Y10\nG1 Z-6 F300\nG1 X50 Y10 F1500\nG1 Z-5\nG1 X52 Y10\nG1 Z-6\n"
                              "G1 X50 Y40\nG1 X10 Y10\nG0 Z10\nG0 X0 Y0\nM5\nM30\n";
   const PostLearner::Result r = PostLearner::learn (router);
   EXPECT_TRUE (r.post.useZ);
   EXPECT_DOUBLE_EQ (r.post.zSafe, 10.0);
   EXPECT_DOUBLE_EQ (r.post.zDepth, -6.0);
   EXPECT_DOUBLE_EQ (r.post.zTab, 1.0);
   EXPECT_EQ (r.post.spindleRpm, 12000);
   EXPECT_EQ (r.post.beamOn, "M3 S{rpm}");
}

TEST (PostLearner, WhatIsNotAProgram)
{
   EXPECT_FALSE (PostLearner::learn ("").understood);
   EXPECT_FALSE (PostLearner::learn ("hello\nthis is a letter\n").understood);
   EXPECT_FALSE (PostLearner::learn ("G21\nG90\nM30\n").understood);
   // Nonsense never closes the program.
   std::string noise;
   for (int i = 0; i < 2000; ++i) {
      noise += static_cast<char> ((i * 7919) % 96 + 32);
      if (i % 37 == 0) {
         noise += '\n';
      }
   }
   (void) PostLearner::learn (noise);
}
