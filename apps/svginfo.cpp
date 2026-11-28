#include "nestalis/Config.hpp"
#include "nestalis/Geometry.hpp"
#include "nestalis/io/SvgParser.hpp"

#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <string>
#include <vector>

using namespace nestalis;

// Prints usage information for the command-line tool. 
// Display program usage and available command-line options
static void printUsage ()
{
   std::cout << "Usage: svginfo <file.svg> [--json] [--debug] [--export-svg output.svg]\n"
             << "  --json        : output in simple JSON format\n"
             << "  --debug       : show detailed polygon information\n"
             << "  --export-svg  : generate an SVG with discretized polygons\n";
}

// Exports parsed SVG parts to a new SVG file for visualization
static void exportToSvg (const std::string &outPath, const std::vector<Part> &parts)
{
   std::ofstream out (outPath);
   if (!out.is_open ()) {
      std::cerr << "Error: could not create " << outPath << "\n";
      return;
   }

   // SVG header
   out << "<svg xmlns=\"http://www.w3.org/2000/svg\" version=\"1.1\" "
          "viewBox=\"0 0 1000 1000\" stroke-width=\"1\">\n";

   // Write each part as a <g> (group) element
   for (const auto &part : parts) {
      out << "  <g id=\"" << part.id << "\">\n";

      // Draw outer polygon (in blue)
      const auto &poly = part.shape.outer;
      if (!poly.empty ()) {
         out << "    <path d=\"M " << poly[0].x * Config::invSCALE () << " " << poly[0].y * Config::invSCALE ();
         for (size_t i = 1; i < poly.size (); ++i) {
            out << " L " << poly[i].x * Config::invSCALE () << " " << poly[i].y * Config::invSCALE ();
         }
         out << " Z\" stroke=\"blue\" fill=\"none\" />\n";
      }

      // Draw all holes (in red)
      for (const auto &h : part.shape.holes) {
         if (!h.empty ()) {
            out << "    <path d=\"M " << h[0].x * Config::invSCALE () << " " << h[0].y * Config::invSCALE ();
            for (size_t i = 1; i < h.size (); ++i) {
               out << " L " << h[i].x * Config::invSCALE () << " " << h[i].y * Config::invSCALE ();
            }
            out << " Z\" stroke=\"red\" fill=\"none\" />\n";
         }
      }

      out << "  </g>\n";
   }

   out << "</svg>\n";

   std::cout << "SVG exported: " << outPath << "\n";
}

int main (int argc, char **argv)
{
   if (argc < 2) {
      printUsage ();
      return 1;
   }

   std::string path;
   std::string exportPath;
   bool json = false;
   bool debug = false;

   for (int i = 1; i < argc; ++i) {
      std::string arg = argv[i];
      if (arg == "--json") {
         json = true;
      } else if (arg == "--debug") {
         debug = true;
      } else if (arg == "--export-svg" && i + 1 < argc) {
         exportPath = argv[++i]; // Consume next argument as the output path
      } else {
         path = arg; // Treat as the input file path
      }
   }

   if (path.empty ()) {
      printUsage ();
      return 1;
   }

   if (!std::filesystem::exists (path)) {
      std::cerr << "Error: file does not exist: " << path << "\n";
      return 1;
   }

   try {
      // Load and parse SVG into parts (each with geometry and ID)
      auto parts = SvgParser::loadPartsFromFile (path);

      if (json) {
         std::cout << "{\n  \"file\": \"" << path << "\",\n";
         std::cout << "  \"parts\": [\n";
         for (size_t i = 0; i < parts.size (); ++i) {
            const auto &p = parts[i];
            long double area = Geometry::area (p.shape);
            auto bb = Geometry::boundingBox (p.shape.outer);

            std::cout << "    {\n"
                      << "      \"id\": \"" << p.id << "\",\n"
                      << "      \"area\": " << (double)area * Config::invSCALE () * Config::invSCALE () << ",\n"
                      << "      \"bbox\": [" << bb.min_x << ", " << bb.min_y << ", " << bb.max_x << ", " << bb.max_y
                      << "],\n"
                      << "      \"holes\": " << p.shape.holes.size () << "\n"
                      << "    }" << (i + 1 < parts.size () ? "," : "") << "\n";
         }
         std::cout << "  ]\n}\n";
      } else {
         std::cout << "File: " << path << "\n";
         std::cout << "Parts: " << parts.size () << "\n\n";

         for (size_t i = 0; i < parts.size (); ++i) {
            const auto &p = parts[i];
            long double area = Geometry::area (p.shape);
            auto bb = Geometry::boundingBox (p.shape.outer);

            std::cout << "Part[" << i << "] id=" << (p.id.empty () ? "(no id)" : p.id) << "  area=" << std::fixed
                      << std::setprecision (3) << (double)area * Config::invSCALE () * Config::invSCALE () << "  bbox=("
                      << bb.min_x << "," << bb.min_y << ")-(" << bb.max_x << "," << bb.max_y << ")\n";

            if (!p.shape.holes.empty ()) {
               std::cout << "   " << p.shape.holes.size () << " holes\n";
            }

            if (debug) {
               std::cout << "   outer points: " << p.shape.outer.size () << "\n";
               for (const auto &h : p.shape.holes) {
                  std::cout << "   hole points: " << h.size () << "\n";
               }
            }
         }
      }

      if (!exportPath.empty ()) {
         exportToSvg (exportPath, parts);
      }

   } catch (const std::exception &e) {
      std::cerr << "Error parsing SVG: " << e.what () << "\n";
      return 1;
   }

   return 0;
}