#include "nestalis/CommonLine.hpp"
#include "nestalis/Config.hpp"
#include "nestalis/Geometry.hpp"
#include "nestalis/ToolpathOrder.hpp"
#include "nestalis/io/SvgParser.hpp"
#include "nestalis/io/SvgWriter.hpp"

#include <filesystem>
#include <iomanip>
#include <iostream>
#include <string>
#include <vector>

using namespace nestalis;
namespace fs = std::filesystem;

int main (int argc, char **argv)
{
   if (argc < 2) {
      std::cout << "Usage: svgdebug <file.svg> [options]\n"
                << "Options:\n"
                << "  --export-debug <out.svg>     Export debug SVG output\n"
                << "  --merge-common-lines         Merge shared edges between polygons\n"
                << "  --travel-order               Reorder loops to minimize travel distance\n";
      return 0;
   }

   std::string svgPath = argv[1];
   std::string outPath;
   bool exportDebug = false;
   bool mergeCommon = false;
   bool travelOrder = false;

   if (argc >= 3) {
      for (int i = 2; i < argc; ++i) {
         std::string arg = argv[i];
         if (arg == "--export-debug" && i + 1 < argc) {
            exportDebug = true;
            outPath = argv[++i];
         } else if (arg == "--merge-common-lines") {
            mergeCommon = true;
         } else if (arg == "--travel-order") {
            travelOrder = true;
         }
      }
   }

   if (!fs::exists (svgPath)) {
      std::cerr << "Error: file not found: " << svgPath << "\n";
      return 1;
   }

   // Load parts (shapes) from the SVG file
   auto parts = SvgParser::loadPartsFromFile (svgPath);

   // ---------------------------------------------------------------------
   // Optional post-processing (common-line merging / travel order)
   // ---------------------------------------------------------------------
   if (mergeCommon) {
      std::vector<Polygon> all;
      all.reserve (parts.size ());
      for (auto &p : parts) {
         all.push_back (p.shape);
      }

      auto merged = CommonLine::merge (all);
      std::cout << "[svgdebug] Merged common lines: " << all.size () << " -> " << merged.size () << " polygons\n";

      parts.clear ();
      for (auto &m : merged) {
         Part part;
         part.id = "merged";
         part.shape = std::move (m);
         part.copies = 1;
         parts.push_back (std::move (part));
      }
   }

   if (travelOrder) {
      std::vector<Polygon> all;
      all.reserve (parts.size ());
      for (auto &p : parts) {
         all.push_back (p.shape);
      }

      auto ordered = ToolpathOrder::orderLoops (all);
      std::cout << "[svgdebug] Reordered loops by proximity.\n";

      parts.clear ();
      for (auto &o : ordered) {
         Part part;
         part.id = "ordered";
         part.shape = std::move (o);
         part.copies = 1;
         parts.push_back (std::move (part));
      }
   }

   std::cout << "File: " << svgPath << "\n";
   std::cout << "Parts: " << parts.size () << "\n\n";

   // Loop through each parsed part and print geometric data
   for (size_t i = 0; i < parts.size (); ++i) {
      const auto &p = parts[i];
      const auto bb = Geometry::boundingBox (p.shape.outer);
      long double area = Geometry::area (p.shape);

      std::cout << "Part[" << i << "] id=" << (p.id.empty () ? "(no id)" : p.id) << "  area=" << std::fixed
                << std::setprecision (3) << area * Config::invSCALE () * Config::invSCALE () << "  bbox=(" << bb.min_x
                << "," << bb.min_y << ")-(" << bb.max_x << "," << bb.max_y << ")";

      if (!p.shape.holes.empty ()) {
         std::cout << "   " << p.shape.holes.size () << " holes";
      }
      std::cout << "\n";
   }

   if (exportDebug) {
      SvgStyle style;
      style.strokeWidthUser = 0.3;
      style.fillOpacity = 0.05;
      style.showIds = true;
      style.colorHoles = true;

      SvgDocOptions doc;
      doc.marginUser = 5.0;
      doc.invertY = false;

      if (SvgWriter::saveParts (outPath, parts, style, doc)) {
         std::cout << "\nDebug SVG generated: " << outPath << "\n";
      } else {
         std::cerr << "\nError: could not write " << outPath << "\n";
         return 1;
      }
   }

   return 0;
}