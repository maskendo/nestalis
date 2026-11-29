#include "nestalis/io/SvgExporter.hpp"

#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>

namespace fs = std::filesystem;

namespace nestalis
{

namespace
{
   std::string pointToStr (const Point &pt, double scale)
   {
      std::ostringstream ss;
      ss << (pt.x / scale) << "," << (pt.y / scale);
      return ss.str ();
   }

   std::string pathToSvg (const std::vector<Point> &pts, double scale)
   {
      if (pts.empty ()) {
         return "";
      }

      std::ostringstream path;
      path << "M " << pointToStr (pts[0], scale);
      for (size_t i = 1; i < pts.size (); ++i) {
         path << " L " << pointToStr (pts[i], scale);
      }
      path << " Z";
      return path.str ();
   }

} // namespace

bool SvgExporter::writeSvg (const std::string &filename,
                            const std::vector<Polygon> &polygons,
                            int64_t canvasSize,
                            double scaleFactor)
{
   const std::vector<Polygon> empty;
   return writeSvg (filename, polygons, empty, canvasSize, scaleFactor);
}

bool SvgExporter::writeSvg (const std::string &filename,
                            const std::vector<Polygon> &polygons,
                            const std::vector<Polygon> &overlays,
                            int64_t canvasSize,
                            double scaleFactor,
                            bool drawLegendS,
                            bool drawCoordinates)
{
   namespace fs = std::filesystem;

   // --- create parent dirs ---
   fs::path path {filename};
   fs::path dir = path.parent_path ();
   if (!dir.empty ()) {
      std::error_code ec;
      fs::create_directories (dir, ec);
      if (ec) {
         std::cerr << "[SvgExporter] Could not create the folder: " << dir << " (" << ec.message () << ")\n";
         return false;
      }
   }

   std::ofstream out (path);
   if (!out) {
      std::cerr << "[SvgExporter] Could not open for writing: " << fs::absolute (path)
                << "\nWorking folder: " << fs::current_path () << "\n";
      return false;
   }

   // --- bbox over polygons + overlays (model units) ---
   bool anyPoint = false;
   int64_t minX = std::numeric_limits<int64_t>::max ();
   int64_t minY = std::numeric_limits<int64_t>::max ();
   int64_t maxX = std::numeric_limits<int64_t>::min ();
   int64_t maxY = std::numeric_limits<int64_t>::min ();

   auto feedPts = [&] (const std::vector<Point> &pts) {
      for (const auto &p : pts) {
         anyPoint = true;
         if (p.x < minX) {
            minX = p.x;
         }
         if (p.y < minY) {
            minY = p.y;
         }
         if (p.x > maxX) {
            maxX = p.x;
         }
         if (p.y > maxY) {
            maxY = p.y;
         }
      }
   };
   auto feedPoly = [&] (const Polygon &poly) {
      feedPts (poly.outer);
      for (const auto &h : poly.holes) {
         feedPts (h);
      }
   };
   for (const auto &p : polygons) {
      feedPoly (p);
   }
   for (const auto &p : overlays) {
      feedPoly (p);
   }

   // --- palette for regions / trazos ---
   const std::vector<std::string> colors = {"black",  "red",   "green", "blue",    "orange",
                                            "purple", "brown", "teal",  "darkcyan"};

   const std::string &containerColor = colors[0];
   const std::string &fitColor = colors[2];
   const std::string &overlayColor = colors[3];
   const std::string &obstacleColor = colors[0];

   const double pixelSize = static_cast<double> (canvasSize) / scaleFactor;

   // --- base viewBox (auto-fit + ~5% padding) (SVG units) ---
   double vx = 0.0, vy = 0.0, vw = pixelSize, vh = pixelSize;
   if (anyPoint) {
      const double w = static_cast<double> (std::max<int64_t> (1, maxX - minX));
      const double h = static_cast<double> (std::max<int64_t> (1, maxY - minY));
      const double padModel = 0.05 * static_cast<double> (std::max (w, h));

      vx = (static_cast<double> (minX) - padModel) / scaleFactor;
      vy = (static_cast<double> (minY) - padModel) / scaleFactor;
      vw = (static_cast<double> (w) + 2.0 * padModel) / scaleFactor;
      vh = (static_cast<double> (h) + 2.0 * padModel) / scaleFactor;
   }

   // --- reserve a FIXED-PIXEL top gutter for legend ---
   double legendX = 0.0, legendY = 0.0, legendWvu = 0.0, legendHvu = 0.0;
   double px2vu = vw / pixelSize; // px -> viewBox units
   if (drawLegendS) {
      const double reservePx = 150.0; // height of top gutter
      const double padPx = 14.0;
      const double boxWPx = 260.0; // legend width
      const double boxHPx = 145.0; // legend height (4 rows)

      const double reserveVU = reservePx * px2vu;
      const double padVU = padPx * px2vu;
      legendWvu = boxWPx * px2vu;
      legendHvu = boxHPx * px2vu;

      // expand upwards
      vy -= reserveVU;
      vh += reserveVU;

      // top-left corner
      legendX = vx + padVU;
      legendY = vy + padVU;
   }

   // --- header ---
   out << R"(<?xml version="1.0" standalone="no"?>)"
       << "\n<svg xmlns=\"http://www.w3.org/2000/svg\" version=\"1.1\" "
       << "width=\"" << pixelSize << "\" height=\"" << pixelSize << "\" "
       << "viewBox=\"" << vx << " " << vy << " " << vw << " " << vh << "\" "
       << "preserveAspectRatio=\"xMidYMid meet\">\n";

   // background
   out << "<rect x=\"0\" y=\"0\" width=\"100%\" height=\"100%\" fill=\"white\" />\n";

   // --- hatch pattern for obstacles / holes ---
   {
      // size of the pattern "tile", in viewBox units
      const double tilePx = 8.0;
      const double tileVU = tilePx * px2vu;

      const double strokeWidth = 0.8 * px2vu;

      out << "<defs>\n";
      out << "  <pattern id=\"holeHatch\" patternUnits=\"userSpaceOnUse\" "
             "width=\""
          << tileVU << "\" height=\"" << tileVU
          << "\" "
             "patternTransform=\"rotate(-45)\">\n";
      // diagonal line inside the tile
      out << "    <line x1=\"0\" y1=\"0\" x2=\"" << tileVU
          << "\" y2=\"0\" "
             "stroke=\""
          << obstacleColor << "\" stroke-width=\"" << strokeWidth << "\" />\n";
      out << "  </pattern>\n";
      out << "</defs>\n";
   }

   // --- legend (in top gutter), 4 rows: Container, Fit region, Placed part, Obstacle (hole) ---
   if (drawLegendS) {
      const double textSz = 16.0 * px2vu;
      const double padVU = 14.0 * px2vu;
      const double iconW = 36.0 * px2vu;
      const double iconH = 16.0 * px2vu;

      out << "<g id=\"legend\">\n";
      out << "<rect x=\"" << legendX << "\" y=\"" << legendY << "\" width=\"" << legendWvu << "\" height=\""
          << legendHvu << "\" fill=\"white\" stroke=\"#cccccc\" stroke-width=\"" << (0.8 * px2vu) << "\" rx=\""
          << (6.0 * px2vu) << "\" ry=\"" << (6.0 * px2vu) << "\" />\n";

      const double rowH = (legendHvu - 2 * padVU) / 4.0;
      const double cx = legendX + padVU;
      const double cy = legendY + padVU;

      // Row 1: Container
      double y1 = cy + rowH * 0.5;
      out << "<line x1=\"" << cx << "\" y1=\"" << y1 << "\" x2=\"" << (cx + iconW) << "\" y2=\"" << y1 << "\" stroke=\""
          << containerColor << "\" stroke-width=\"" << (1.0 * px2vu) << "\" />\n";
      out << "<text x=\"" << (cx + iconW + 8.0 * px2vu) << "\" y=\"" << (y1 + 4.0 * px2vu)
          << "\" font-family=\"sans-serif\" font-size=\"" << textSz << "\">Container</text>\n";

      // Row 2: Fit region
      double y2 = cy + rowH * 1.5;
      out << "<rect x=\"" << cx << "\" y=\"" << (y2 - iconH / 2.0) << "\" width=\"" << iconW << "\" height=\"" << iconH
          << "\" fill=\"" << fitColor << "\" fill-opacity=\"0.3\" stroke=\"" << fitColor << "\" stroke-width=\""
          << (0.8 * px2vu) << "\" />\n";
      out << "<text x=\"" << (cx + iconW + 8.0 * px2vu) << "\" y=\"" << (y2 + 4.0 * px2vu)
          << "\" font-family=\"sans-serif\" font-size=\"" << textSz << "\">Valid origin area</text>\n";

      // Row 3: Placed part
      double y3 = cy + rowH * 2.5;
      out << "<line x1=\"" << cx << "\" y1=\"" << y3 << "\" x2=\"" << (cx + iconW) << "\" y2=\"" << y3 << "\" stroke=\""
          << overlayColor << "\" stroke-width=\"" << (1.0 * px2vu) << "\" stroke-dasharray=\"" << (4.0 * px2vu) << ","
          << (3.0 * px2vu) << "\" />\n";
      out << "<text x=\"" << (cx + iconW + 8.0 * px2vu) << "\" y=\"" << (y3 + 4.0 * px2vu)
          << "\" font-family=\"sans-serif\" font-size=\"" << textSz << "\">Placed part</text>\n";

      // Row 4: Obstacle (hole)
      double y4 = cy + rowH * 3.5;
      out << "<rect x=\"" << cx << "\" y=\"" << (y4 - iconH / 2.0) << "\" width=\"" << iconW << "\" height=\"" << iconH
          << "\" fill=\"url(#holeHatch)\" stroke=\"" << obstacleColor << "\" stroke-width=\"" << (0.7 * px2vu)
          << "\" stroke-linejoin=\"round\" />\n";
      out << "<text x=\"" << (cx + iconW + 8.0 * px2vu) << "\" y=\"" << (y4 + 4.0 * px2vu)
          << "\" font-family=\"sans-serif\" font-size=\"" << textSz << "\">Obstacle (hole)</text>\n";

      out << "</g>\n";
   }

   // --- draw polygons: first as container, rest as regions ---
   for (size_t i = 0; i < polygons.size (); ++i) {
      const auto &poly = polygons[i];
      const bool isContainer = (i == 0);

      if (isContainer) {
         // container outline
         out << "<path d=\"" << pathToSvg (poly.outer, scaleFactor) << "\" fill=\"none\" stroke=\"" << containerColor
             << "\" stroke-width=\"1\" stroke-linejoin=\"round\" />\n";

         if (drawCoordinates && poly.outer.size () >= 4) {
            auto writeCornerLabel = [&] (const Point &p) {
               // from model units to viewBox units
               const double sx = static_cast<double> (p.x) / scaleFactor;
               const double sy = static_cast<double> (p.y) / scaleFactor;

               // small offset so the text does not sit on the line
               const double dx = 6.0 * px2vu;
               const double dy = -8.0 * px2vu;

               const double textSize = 14.0 * px2vu;

               out << "<text x=\"" << (sx + dx) << "\" y=\"" << (sy + dy) << "\" font-family=\"monospace\" font-size=\""
                   << textSize << "\" fill=\"" << containerColor << "\">(" << p.x << ", " << p.y << ")</text>\n";
            };

            // Assuming the first 4 are the corners
            writeCornerLabel (poly.outer[0]);
            writeCornerLabel (poly.outer[1]);
            writeCornerLabel (poly.outer[2]);
            writeCornerLabel (poly.outer[3]);
         }
      } else {
         out << "<path d=\"" << pathToSvg (poly.outer, scaleFactor) << "\" fill=\"" << fitColor
             << "\" fill-opacity=\"0.3\" "
             << "stroke=\"" << fitColor << "\" stroke-width=\"0.8\" stroke-linejoin=\"round\" />\n";

         // holes inside regions: obstacle-like style but in the colour of the region
         for (const auto &hole : poly.holes) {
            out << "<path d=\"" << pathToSvg (hole, scaleFactor) << "\" fill=\"white\" stroke=\"" << fitColor
                << "\" stroke-width=\"0.5\" stroke-linejoin=\"round\" />\n";
         }
      }
   }

   // --- overlays: outline only (e.g., placed part, extra obstacles...) ---
   for (size_t i = 0; i < overlays.size (); ++i) {
      const auto &poly = overlays[i];

      if (i == 0) {
         // Placed part
         out << "<path d=\"" << pathToSvg (poly.outer, scaleFactor) << "\" fill=\"none\" stroke=\"" << overlayColor
             << "\" stroke-width=\"1\" stroke-dasharray=\"4,3\" />\n";
         for (const auto &hole : poly.holes) {
            out << "<path d=\"" << pathToSvg (hole, scaleFactor) << "\" fill=\"none\" stroke=\"" << overlayColor
                << "\" stroke-width=\"1\" stroke-dasharray=\"4,3\" />\n";
         }
      } else {
         // Extra obstacles
         out << "<path d=\"" << pathToSvg (poly.outer, scaleFactor) << "\" fill=\"url(#holeHatch)\" stroke=\""
             << obstacleColor << "\" stroke-width=\"0.5\" stroke-linejoin=\"round\" />\n";
         for (const auto &hole : poly.holes) {
            out << "<path d=\"" << pathToSvg (hole, scaleFactor) << "\" fill=\"url(#holeHatch)\" stroke=\""
                << obstacleColor << "\" stroke-width=\"0.5\" stroke-linejoin=\"round\" />\n";
         }
      }
   }

   // --- physical holes of the container, above everything ---
   if (!polygons.empty ()) {
      const auto &container = polygons[0];
      for (const auto &hole : container.holes) {
         out << "<path d=\"" << pathToSvg (hole, scaleFactor) << "\" fill=\"url(#holeHatch)\" stroke=\""
             << obstacleColor << "\" stroke-width=\"0.5\" stroke-linejoin=\"round\" />\n";
      }
   }

   out << "</svg>\n";
   return true;
}

bool SvgExporter::writeLegendSvg (const std::string &filename)
{
   return writeLegendSvg (filename, LegendStyle {});
}

bool SvgExporter::writeLegendSvg (const std::string &filename, const LegendStyle &s)
{
   fs::path path {filename};
   fs::path dir = path.parent_path ();
   if (!dir.empty ()) {
      std::error_code ec;
      fs::create_directories (dir, ec);
      if (ec) {
         return false;
      }
   }

   std::ofstream out (path);
   if (!out) {
      return false;
   }

   const int W = s.widthPx, H = s.heightPx, P = s.padPx;

   // Additional inner margin inside the white panel
   const double contentPadL = 16.0; // left margin
   const double contentPadT = 12.0; // top margin

   // Usable area for rows (panel height minus inner margins)
   const double usableH = double (H - 2 * P) - 2 * contentPadT;
   const double rowH = usableH / 4.0;

   // Icon width/height and text offsets
   const double iconW = double (s.iconW), iconH = double (s.iconH);
   const double textOffsetX = 12.0; // space between icon and text
   const double textBaselineAdj = 4.0;

   out << R"(<?xml version="1.0" standalone="no"?>)"
       << "\n<svg xmlns=\"http://www.w3.org/2000/svg\" version=\"1.1\" "
       << "width=\"" << W << "px\" height=\"" << H << "px\" "
       << "viewBox=\"0 0 " << W << " " << H << "\" "
       << "preserveAspectRatio=\"xMidYMid meet\">\n";

   // Main panel
   out << "<g id=\"legend\">\n";
   out << "<rect x=\"0\" y=\"0\" width=\"" << W << "\" height=\"" << H << "\" fill=\"none\" />\n";
   out << "<rect x=\"" << P << "\" y=\"" << P << "\" width=\"" << (W - 2 * P) << "\" height=\"" << (H - 2 * P)
       << "\" fill=\"white\" stroke=\"#cccccc\" stroke-width=\"" << s.panelStroke << "\" rx=\"" << s.panelRadius
       << "\" ry=\"" << s.panelRadius << "\" />\n";

   // Translate all content to create the visible inner margin
   out << "<g transform=\"translate(" << (P + contentPadL) << "," << (P + contentPadT) << ")\">\n";
   out << "<g font-family=\"sans-serif\" font-size=\"" << s.textPx << "\">\n";

   // Row 1: y = rowH * 0.5 (first line within the usable area)
   {
      const double y = rowH * 0.5;
      out << "<line x1=\"0\" y1=\"" << y << "\" x2=\"" << iconW << "\" y2=\"" << y
          << "\" stroke=\"black\" stroke-width=\"1\" />\n";
      out << "<text x=\"" << (iconW + textOffsetX) << "\" y=\"" << (y + textBaselineAdj) << "\">Container</text>\n";
   }
   // Row 2
   {
      const double y = rowH * 1.5;
      out << "<rect x=\"0\" y=\"" << (y - iconH / 2.0) << "\" width=\"" << iconW << "\" height=\"" << iconH
          << "\" fill=\"red\" fill-opacity=\"0.3\" stroke=\"black\" stroke-width=\"0.8\" />\n";
      out << "<text x=\"" << (iconW + textOffsetX) << "\" y=\"" << (y + textBaselineAdj) << "\">Valid origin area</text>\n";
   }
   // Row 3
   {
      const double y = rowH * 2.5;
      out << "<line x1=\"0\" y1=\"" << y << "\" x2=\"" << iconW << "\" y2=\"" << y
          << "\" stroke=\"red\" stroke-width=\"1\" stroke-dasharray=\"4,3\" />\n";
      out << "<text x=\"" << (iconW + textOffsetX) << "\" y=\"" << (y + textBaselineAdj) << "\">Placed part</text>\n";
   }
   // Row 4
   {
      const double y = rowH * 3.5;
      out << "<rect x=\"0\" y=\"" << (y - iconH / 2.0) << "\" width=\"" << iconW << "\" height=\"" << iconH
          << "\" fill=\"white\" stroke=\"#666\" stroke-width=\"0.8\" stroke-dasharray=\"3,2\" />\n";
      out << "<text x=\"" << (iconW + textOffsetX) << "\" y=\"" << (y + textBaselineAdj) << "\">Obstacle (hole)</text>\n";
   }

   out << "</g>\n"; // closes text group
   out << "</g>\n"; // closes transform group (inner margin)
   out << "</g>\n"; // closes legend group
   out << "</svg>\n";
   return true;
}

} // namespace nestalis