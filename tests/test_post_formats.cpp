// Postprocessors for any control: units, incremental moves, arcs, spacing, modal words, line
// numbers, line ends, templates, ESSI; and the check that a program cuts what its plan cuts.
#include "nestalis/CutPlan.hpp"
#include "nestalis/PostProcessor.hpp"
#include "nestalis/ProgramReader.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <random>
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

/// Two sheets: a plate with a big and a small round hole, a part beside it, engraving, a remnant line; then a square.
std::vector<CutSheetPlan> job (const CutParams &params, bool beside = true)
{
   std::vector<Polygon> first {Polygon {Ring {{10 * k, 10 * k}, {110 * k, 10 * k}, {110 * k, 70 * k}, {10 * k, 70 * k}},
                                        {circle (60, 40, 15, 72, true), circle (30, 25, 3, 24, true)}}};
   if (beside) {
      first.push_back (Polygon {Ring {{110 * k, 10 * k}, {170 * k, 10 * k}, {170 * k, 70 * k}, {110 * k, 70 * k}}, {}});
   }
   std::vector<Polygon> second {Polygon {Ring {{10 * k, 10 * k}, {60 * k, 10 * k}, {60 * k, 60 * k}, {10 * k, 60 * k}}, {}}};
   std::vector<CutSheetPlan> plans {CutPlanner::plan (first, params), CutPlanner::plan (second, params)};
   CutPlanner::appendLine (plans[0], CutPoint {250, 0}, CutPoint {250, 300}, params);
   CutPlanner::prependMarks (plans[0], {{{50, 30}, {55, 30}, {55, 35}, {50, 30}}}, params);
   return plans;
}

int count (const std::string &text, const std::string &what)
{
   int n = 0;
   for (size_t at = text.find (what); at != std::string::npos; at = text.find (what, at + what.size ())) {
      ++n;
   }
   return n;
}

std::string describe (const PostProcessor::Check &c)
{
   std::string s;
   for (const std::string &p : c.problems) {
      s += p + "; ";
   }
   return s;
}
} // namespace

TEST (PostFormats, EveryBuiltInPassesItsOwnCheck)
{
   for (int variant = 0; variant < 3; ++variant) {
      CutParams params;
      if (variant == 0) {
         params.tabs = 2;
         params.tabWidth = 1.0;
         params.tabMinSize = 20.0;
         params.kerf = 0.2;
      } else if (variant == 1) {
         params.commonLine = true;
         params.leadArc = true;
         params.leadOut = 2.0;
      } else {
         params.kerf = 0.15;
         params.markPower = 30;
         params.pierceSeconds = 1.25;
      }
      const auto plans = job (params, variant == 1);
      for (const PostProcessor &post : PostProcessor::builtIns ()) {
         SCOPED_TRACE (post.id + " variant " + std::to_string (variant));
         const PostProcessor::Check c = post.check (plans, params, 300.0);
         EXPECT_TRUE (c.ok) << describe (c);
         EXPECT_GT (c.contours, 0);
         if (post.dialect != PostProcessor::Dialect::Dxf) {
            EXPECT_EQ (c.switchOns, c.contours);
            EXPECT_TRUE (c.notes.empty ()) << c.notes.front ();
         }
      }
   }
}

TEST (PostFormats, InchesIncrementalAndArcsByRadius)
{
   CutParams params;
   params.kerf = 0.2;
   const auto plans = job (params);
   PostProcessor p = PostProcessor::byId ("linuxcnc");
   p.inches = true;
   p.decimals = 4;
   const std::string inch = p.write (plans, params, 300.0, "T");
   EXPECT_NE (inch.find ("G20"), std::string::npos);
   EXPECT_EQ (inch.find ("G21"), std::string::npos);
   EXPECT_NE (inch.find ("F118.1102"), std::string::npos) << "3000 mm/min in inches a minute";
   EXPECT_TRUE (p.check (plans, params, 300.0).ok) << describe (p.check (plans, params, 300.0));

   PostProcessor inc = PostProcessor::byId ("iso");
   inc.incremental = true;
   const std::string relative = inc.write (plans, params, 300.0, "T");
   EXPECT_NE (relative.find ("G91"), std::string::npos);
   EXPECT_EQ (relative.find ("G90"), std::string::npos);
   EXPECT_TRUE (inc.check (plans, params, 300.0).ok) << describe (inc.check (plans, params, 300.0));

   PostProcessor radius = PostProcessor::byId ("fanuc");
   radius.arcCentre = PostProcessor::ArcCentre::Radius;
   const std::string r = radius.write (plans, params, 300.0, "T");
   EXPECT_NE (r.find (" R"), std::string::npos);
   EXPECT_EQ (r.find (" I"), std::string::npos);
   const PostProcessor::Check rc = radius.check (plans, params, 300.0);
   EXPECT_TRUE (rc.ok) << describe (rc);

   PostProcessor absolute = PostProcessor::byId ("linuxcnc");
   absolute.arcCentre = PostProcessor::ArcCentre::Absolute;
   const PostProcessor::Check ac = absolute.check (plans, params, 300.0);
   EXPECT_TRUE (ac.ok) << describe (ac);
   // Read as relative, the absolute centres put the arcs elsewhere: the check sees it.
   PostProcessor::Check wrong;
   {
      ProgramReader::Options o = absolute.readerOptions ();
      EXPECT_TRUE (o.absoluteArcCentres);
      o.absoluteArcCentres = false;
      const auto read = ProgramReader::read (absolute.write (plans, params, 300.0, "T"), o);
      EXPECT_GT (std::fabs (read.cutLength - (plans[0].cutLength + plans[1].cutLength)), 10.0);
   }
}

TEST (PostFormats, CompactBlocksForOldControls)
{
   CutParams params;
   const auto plans = job (params);
   PostProcessor p = PostProcessor::byId ("fanuc");
   p.spaces = false;
   p.modalCodes = true;
   p.modalCoordinates = true;
   p.lineDigits = 4;
   p.lineWrap = 200;
   p.lineStep = 5;
   p.decimalPoint = true;
   p.trimZeros = true;
   p.crlf = true;
   const std::string text = p.write (plans, params, 300.0, "T");
   EXPECT_NE (text.find ("\r\n"), std::string::npos);
   EXPECT_EQ (count (text, "\n"), count (text, "\r\n"));
   EXPECT_NE (text.find ("N0010G21"), std::string::npos) << text.substr (0, 300);
   EXPECT_EQ (text.find ("N0205"), std::string::npos) << "wrapped after 200";
   EXPECT_NE (text.find ("X0.Y0."), std::string::npos) << "always a decimal point";
   EXPECT_EQ (text.find (" X"), std::string::npos);
   // Modal: far fewer G01 than moves.
   const auto read = ProgramReader::read (text, p.readerOptions ());
   EXPECT_LT (count (text, "G01") * 3, static_cast<int> (read.moves.size ()));
   EXPECT_NE (text.find ("G04X0.5"), std::string::npos) << "the templates are compacted too";
   const PostProcessor::Check c = p.check (plans, params, 300.0);
   EXPECT_TRUE (c.ok) << describe (c);
}

TEST (PostFormats, TemplatesAndTheirVariables)
{
   CutParams params;
   params.feed = 2000.0;
   const auto plans = job (params);
   PostProcessor p = PostProcessor::byId ("iso");
   p.sheetStart = {"(sheet {sheet} of {sheets}: {material} {thickness} mm)", "M102 E{thickness}"};
   p.sheetEnd = {"M103"};
   p.contourStart = {"M53 ({kind} of {part} at {x} {y})"};
   p.contourEnd = {"M52"};
   p.holeStart = {"M60 (hole {hole})"};
   p.smallHole = 10.0;
   p.smallHoleFeed = 60;
   PostProcessor::JobInfo info;
   info.material = "Steel";
   info.thickness = 3.0;
   info.firstSheet = 3;
   info.totalSheets = 9;
   const std::vector<std::vector<std::string>> names {{"plate", "side"}, {"square"}};
   const std::string text = p.write (plans, params, 300.0, "T", &names, &info);
   EXPECT_NE (text.find ("(sheet 3 of 9: Steel 3 mm)"), std::string::npos);
   EXPECT_NE (text.find ("(sheet 4 of 9: Steel 3 mm)"), std::string::npos);
   EXPECT_EQ (count (text, "M102 E3"), 2);
   EXPECT_EQ (count (text, "M103"), 2);
   EXPECT_NE (text.find ("M53 (outline of plate at "), std::string::npos);
   EXPECT_NE (text.find ("M53 (line of  at "), std::string::npos);
   EXPECT_EQ (count (text, "M60 (hole "), 2) << "holes have their own start";
   EXPECT_EQ (count (text, "M53"), count (text, "M52") - 2) << "holes end with contourEnd too (holeEnd is empty)";
   EXPECT_NE (text.find ("F1200"), std::string::npos) << "the small hole at 60 % of the feed";
   EXPECT_EQ (count (text, "F1200"), 1);
   // The reader is told nothing of M52/M53/M60/M102/M103: notes, not problems.
   const PostProcessor::Check c = p.check (plans, params, 300.0);
   EXPECT_TRUE (c.ok) << describe (c);
   EXPECT_FALSE (c.notes.empty ());
}

TEST (PostFormats, OwnBeamCodesAreUnderstood)
{
   CutParams params;
   const auto plans = job (params);
   PostProcessor p = PostProcessor::byId ("iso");
   p.beamOn = "M71";
   p.beamOff = "M72";
   p.markOn = "M73";
   p.markOff = "M74";
   p.afterMarks = "";
   const PostProcessor::Check c = p.check (plans, params, 300.0);
   EXPECT_TRUE (c.ok) << describe (c);
   EXPECT_NEAR (c.programMark, c.planMark, 0.05);
   EXPECT_NEAR (c.programLength, c.planLength, c.planLength * 0.002);
   // Read without them, nothing is cut: that is what the check would say of a wrong postprocessor.
   const auto blind = ProgramReader::read (p.write (plans, params, 300.0, "T"));
   EXPECT_LT (blind.cutLength, 1.0);
}

TEST (PostFormats, TheCheckFindsBrokenPostprocessors)
{
   CutParams params;
   params.pierceSeconds = 0.5;
   const auto plans = job (params);
   {
      PostProcessor p = PostProcessor::byId ("iso");
      p.beamOff = ""; // never switched off
      const PostProcessor::Check c = p.check (plans, params, 300.0);
      EXPECT_FALSE (c.ok);
   }
   {
      PostProcessor p = PostProcessor::byId ("iso");
      p.sheetChange = "M5"; // no stop between sheets
      const PostProcessor::Check c = p.check (plans, params, 300.0);
      EXPECT_FALSE (c.ok) << "the sheets run into each other";
   }
   {
      PostProcessor p = PostProcessor::byId ("iso");
      p.decimals = 0; // whole millimetres: the parts move
      const PostProcessor::Check c = p.check (plans, params, 300.0);
      EXPECT_TRUE (c.ok) << "rounding to the unit is allowed for: " << describe (c);
      EXPECT_LE (c.worstPoint, 1.2);
   }
   {
      PostProcessor p = PostProcessor::byId ("iso");
      p.flipY = false; // the check compares against its own frame: still right
      EXPECT_TRUE (p.check (plans, params, 300.0).ok);
   }
}

TEST (PostFormats, EssiProgram)
{
   CutParams params;
   params.tabs = 2;
   params.tabWidth = 1.0;
   params.tabMinSize = 20.0;
   const auto plans = job (params);
   const PostProcessor essi = PostProcessor::byId ("essi");
   EXPECT_EQ (essi.dialect, PostProcessor::Dialect::Essi);
   const std::string text = essi.write ({plans[1]}, params, 300.0, "T");
   EXPECT_EQ (text.rfind ("%\n", 0), 0u);
   EXPECT_NE (text.find ("\n7\n"), std::string::npos);
   EXPECT_NE (text.find ("\n8\n"), std::string::npos);
   EXPECT_NE (text.find ("\n29\n"), std::string::npos);
   EXPECT_NE (text.find ("\n38\n"), std::string::npos);
   EXPECT_EQ (text.find_first_of ("GXYMabcdefghijklmnopqrstuvwxyz"), std::string::npos) << "only numbers and signs";
   const auto r = ProgramReader::read (text, essi.readerOptions ());
   EXPECT_TRUE (r.essi);
   EXPECT_TRUE (r.machineKerf);
   EXPECT_FALSE (r.beamOnAtEnd);
   // Back where it started: the moves add up to nothing.
   EXPECT_NEAR (r.moves.back ().to.x, 0.0, 1e-9);
   EXPECT_NEAR (r.moves.back ().to.y, 0.0, 1e-9);
   // Thousandths of an inch: the same part.
   PostProcessor inch = essi;
   inch.inches = true;
   inch.essiUnit = 0.001;
   const PostProcessor::Check c = inch.check (plans, params, 300.0);
   EXPECT_TRUE (c.ok) << describe (c);
   // A program as an ESSI control would show it (the forum example of the Hypertherm manual's codes).
   const std::string sample = "%\n81\n38\n5\n-440+300\n6\n7\n+880+0\n+60-60+0-60-\n+0-480\n8\n0\n";
   ProgramReader::Options o;
   const auto s = ProgramReader::read (sample, o);
   EXPECT_TRUE (s.essi);
   ASSERT_EQ (s.moves.size (), 4u);
   EXPECT_EQ (s.moves[2].arc, 2);
   EXPECT_NEAR (s.moves[2].to.x, -44.0 + 88.0 + 6.0, 1e-9);
   EXPECT_NEAR (s.moves[2].to.y, 30.0 - 6.0, 1e-9);
   EXPECT_NEAR (s.moves[2].centre.y, 30.0 - 6.0, 1e-9);
   EXPECT_NEAR (s.cutLength, 88.0 + 6.0 * 3.14159265358979323846 / 2 + 48.0, 1e-6);
}

TEST (PostFormats, RandomOptionsNeverLoseTheGeometry)
{
   std::mt19937 rng (20261205);
   auto coin = [&] { return (rng () & 1) != 0; };
   CutParams params;
   params.tabs = 1;
   params.tabWidth = 1.0;
   params.tabMinSize = 20.0;
   params.kerf = 0.1;
   const auto plans = job (params);
   int checked = 0;
   for (int round = 0; round < 25; ++round) {
      for (const PostProcessor &base : PostProcessor::builtIns ()) {
         if (base.dialect == PostProcessor::Dialect::Dxf || base.dialect == PostProcessor::Dialect::Hpgl) {
            continue;
         }
         PostProcessor p = base;
         p.inches = coin ();
         p.decimals = p.inches ? 4 : static_cast<int> (rng () % 3) + 2;
         p.incremental = coin ();
         p.arcs = coin ();
         p.arcCentre = static_cast<PostProcessor::ArcCentre> (rng () % 3);
         p.spaces = coin ();
         p.modalCodes = coin ();
         p.modalCoordinates = coin ();
         p.decimalPoint = coin ();
         p.trimZeros = coin ();
         p.twoDigitCodes = coin ();
         p.lineNumbers = coin ();
         p.lineDigits = static_cast<int> (rng () % 6);
         p.crlf = coin ();
         p.filePerSheet = coin ();
         if (p.dialect == PostProcessor::Dialect::Essi) {
            p.essiUnit = p.inches ? 0.001 : (coin () ? 0.1 : 0.01);
         }
         SCOPED_TRACE (base.id + " round " + std::to_string (round));
         const PostProcessor::Check c = p.check (plans, params, 300.0);
         EXPECT_TRUE (c.ok) << describe (c);
         ++checked;
      }
   }
   EXPECT_GT (checked, 200);
}
