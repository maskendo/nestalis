// A nesting run from the command line, the same in the desktop and in WebAssembly (node), to
// compare their speed: nestbench <file.dxf> [copies of each part] [sheet width] [sheet height] [steps] [threads]
#include "nestalis/Config.hpp"
#include "nestalis/NestingSolver.hpp"
#include "nestalis/io/DxfImport.hpp"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <string>

using namespace nestalis;

int main (int argc, char **argv)
{
   if (argc < 2) {
      std::printf ("nestbench <file.dxf> [copies] [width] [height] [steps] [threads]\n");
      return 1;
   }
   const int copies = argc > 2 ? std::atoi (argv[2]) : 4;
   const double width = argc > 3 ? std::atof (argv[3]) : 1000.0, height = argc > 4 ? std::atof (argv[4]) : 600.0;
   const int steps = argc > 5 ? std::atoi (argv[5]) : 20;
   const int threads = argc > 6 ? std::atoi (argv[6]) : 0;
   const auto t0 = std::chrono::steady_clock::now ();
   DxfImportResult in = DxfImport::fromFile (argv[1], "part");
   if (!in.error.empty () || in.parts.empty ()) {
      std::printf ("could not read %s: %s\n", argv[1], in.error.c_str ());
      return 1;
   }
   int total = 0;
   for (Part &p : in.parts) {
      p.copies *= copies;
      total += p.copies;
   }
   const auto t1 = std::chrono::steady_clock::now ();
   Bin bin;
   bin.id = "sheet";
   const i64 w = static_cast<i64> (width * Config::SCALE), h = static_cast<i64> (height * Config::SCALE);
   bin.boundary.outer = {{0, 0}, {w, 0}, {w, h}, {0, h}, {0, 0}};
   NestConfig cfg;
   cfg.spacing = 3 * Config::SCALE;
   cfg.margin = 5 * Config::SCALE;
   cfg.maxGenerations = steps;
   cfg.threads = threads;
   const Solution sol = NestingSolver::solve (in.parts, bin, cfg);
   const auto t2 = std::chrono::steady_clock::now ();
   const auto ms = [] (auto a, auto b) { return std::chrono::duration<double, std::milli> (b - a).count (); };
   std::printf ("parts %zu, copies %d, placed %zu, sheets %d, use %.1f %%\n", in.parts.size (), total, sol.placements.size (), sol.binsUsed,
                sol.utilization * 100.0);
   std::printf ("read %.0f ms, nest %.0f ms (%d steps)\n", ms (t0, t1), ms (t1, t2), steps);
   return 0;
}
