// Damaged or odd input must never crash the program: a truncated DXF from a USB stick, an SVG
// cut off by a mail program, a G-code file with binary garbage, parts that make no sense.
// These tests feed the readers and the solver such input; they only ask that nothing crashes
// or hangs, and that what comes out is sane.
#include "nestalis/Config.hpp"
#include "nestalis/CutPlan.hpp"
#include "nestalis/NestingSolver.hpp"
#include "nestalis/ProgramReader.hpp"
#include "nestalis/io/DxfImport.hpp"
#include "nestalis/io/SvgParser.hpp"

#include <gtest/gtest.h>

#include <fstream>
#include <random>
#include <sstream>
#include <string>
#include <vector>

using namespace nestalis;

namespace
{
std::string readFile (const std::string &name)
{
   std::ifstream in (std::string (NESTALIS_EXAMPLES_DIR) + "/" + name, std::ios::binary);
   std::stringstream s;
   s << in.rdbuf ();
   return s.str ();
}

/// Truncated at many places, with bytes flipped, with lines dropped, and pure garbage.
std::vector<std::string> damaged (const std::string &good, unsigned seed, int count)
{
   std::vector<std::string> out;
   std::mt19937 rng (seed);
   const size_t n = good.size ();
   for (int k = 1; k <= count / 3; ++k) {
      out.push_back (good.substr (0, n * static_cast<size_t> (k) / static_cast<size_t> (count / 3 + 1)));
   }
   for (int k = 0; k < count / 3; ++k) {
      std::string s = good;
      const int flips = 1 + static_cast<int> (rng () % 40);
      for (int f = 0; f < flips && !s.empty (); ++f) {
         s[rng () % s.size ()] = static_cast<char> (rng () % 256);
      }
      out.push_back (std::move (s));
   }
   for (int k = 0; k < count / 6; ++k) {
      std::string s;
      std::istringstream lines (good);
      std::string line;
      while (std::getline (lines, line)) {
         if (rng () % 7 != 0) {
            s += line + "\n";
         }
      }
      out.push_back (std::move (s));
   }
   for (int k = 0; k < count / 6; ++k) {
      std::string s (static_cast<size_t> (rng () % 4000), '\0');
      for (char &c : s) {
         c = static_cast<char> (rng () % 256);
      }
      out.push_back (std::move (s));
   }
   out.push_back ("");
   return out;
}

bool sane (const Polygon &p)
{
   for (const Point &q : p.outer) {
      if (std::llabs (q.x) > (1LL << 52) || std::llabs (q.y) > (1LL << 52)) {
         return false;
      }
   }
   return true;
}
} // namespace

TEST (Robustness, DamagedDxfFiles)
{
   const std::string good = readFile ("03 Parts from a CAD drawing.dxf");
   ASSERT_GT (good.size (), 1000u);
   int read = 0;
   for (const std::string &bad : damaged (good, 1, 300)) {
      const std::string path = ::testing::TempDir () + "damaged.dxf";
      std::ofstream (path, std::ios::binary) << bad;
      const DxfImportResult r = DxfImport::fromFile (path, "part");
      for (const Part &p : r.parts) {
         EXPECT_TRUE (sane (p.shape));
         EXPECT_GE (p.copies, 1);
      }
      read += !r.parts.empty ();
   }
   EXPECT_GT (read, 0); // the slightly damaged ones still give parts
}

TEST (Robustness, DamagedSvgFiles)
{
   const std::string good = readFile ("01 Assorted parts.svg");
   ASSERT_GT (good.size (), 1000u);
   for (const std::string &bad : damaged (good, 2, 600)) {
      std::vector<Part> parts;
      try {
         parts = SvgParser::loadPartsFromString (bad); // a std::runtime_error for what is not SVG at all
      } catch (const std::runtime_error &) {
      }
      for (const Part &p : parts) {
         EXPECT_TRUE (sane (p.shape));
      }
   }
}

TEST (Robustness, DamagedPrograms)
{
   const std::string good = readFile ("04 CNC program for the viewer.nc");
   ASSERT_GT (good.size (), 1000u);
   // a few thousand lines are enough to cover every kind of line of the file
   const std::string head = good.substr (0, 60000);
   for (const std::string &bad : damaged (head, 3, 120)) {
      const ProgramReader::Result r = ProgramReader::read (bad);
      (void) r;
   }
   // HP-GL and odd G-code
   for (const char *text : {"IN;SP1;PU0,0;PD100,0,100;PD;PU;", "G2 X10 Y10 R0\nG3 X0 Y0 I0 J0\nG1 X1e308 Y-1e308 F0\n",
                            "G1 X Y Z\nN\nG\n%\n((((\n;;;\nG4 P-5\nM3 S-1\n", "\xff\xfe\x00G1 X10\r\r\n\0\0G0 Y5"}) {
      const ProgramReader::Result r = ProgramReader::read (std::string (text, std::char_traits<char>::length (text)));
      (void) r;
   }
}

TEST (Robustness, PartsThatMakeNoSense)
{
   const i64 S = Config::SCALE;
   auto rect = [&] (const std::string &id, double w, double h, int copies) {
      Part p;
      p.id = id;
      p.copies = copies;
      p.shape.outer = {{0, 0}, {static_cast<i64> (w * S), 0}, {static_cast<i64> (w * S), static_cast<i64> (h * S)}, {0, static_cast<i64> (h * S)}};
      return p;
   };
   Bin bin;
   bin.id = "sheet";
   bin.boundary.outer = {{0, 0}, {300 * S, 0}, {300 * S, 200 * S}, {0, 200 * S}};
   Part flat; // zero area: a line
   flat.id = "line";
   flat.copies = 2;
   flat.shape.outer = {{0, 0}, {50 * S, 0}, {100 * S, 0}};
   Part bow; // crosses itself
   bow.id = "bow";
   bow.shape.outer = {{0, 0}, {40 * S, 40 * S}, {40 * S, 0}, {0, 40 * S}};
   Part none; // no outline at all
   none.id = "empty";
   Part holeOut = rect ("hole_outside", 50, 50, 1); // a hole outside its outline
   holeOut.shape.holes.push_back ({{60 * S, 60 * S}, {70 * S, 60 * S}, {70 * S, 70 * S}, {60 * S, 70 * S}});
   const std::vector<Part> parts {rect ("huge", 1000, 1000, 1), rect ("normal", 50, 30, 4), flat, bow, none, holeOut, rect ("zero", 20, 20, 0)};
   NestConfig cfg;
   cfg.timeLimitSec = 0.3;
   cfg.spacing = 2 * S;
   Solution sol;
   ASSERT_NO_THROW (sol = NestingSolver::solve (parts, bin, cfg));
   int normal = 0;
   for (const SolutionItem &it : sol.placements) {
      ASSERT_GE (it.partIndex, 0);
      ASSERT_LT (it.partIndex, static_cast<int> (parts.size ()));
      EXPECT_NE (parts[static_cast<size_t> (it.partIndex)].id, "huge");
      normal += parts[static_cast<size_t> (it.partIndex)].id == "normal";
   }
   EXPECT_EQ (normal, 4); // the sensible parts are nested anyway

   // Nothing to nest, and a sheet with no area.
   EXPECT_NO_THROW (NestingSolver::solve ({}, bin, cfg));
   Bin empty;
   empty.id = "nothing";
   EXPECT_NO_THROW (NestingSolver::solve ({rect ("normal", 50, 30, 2)}, empty, cfg));

   // The cutting plan of odd shapes.
   CutParams params;
   params.kerf = 0.3;
   params.tabs = 2;
   params.overcut = 1.0;
   params.markHolesBelow = 5.0;
   params.commonLine = true;
   std::vector<Polygon> shapes;
   for (const Part &p : parts) {
      shapes.push_back (p.shape);
   }
   CutSheetPlan plan;
   ASSERT_NO_THROW (plan = CutPlanner::plan (shapes, params));
   EXPECT_GE (plan.seconds, 0.0);
   for (const CutContour &c : plan.contours) {
      EXPECT_EQ (c.path.size (), c.cutting.size ());
   }
}
