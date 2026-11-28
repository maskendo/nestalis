#include "nestalis/io/SvgWriter.hpp"

#include "nestalis/Config.hpp"
#include "nestalis/Geometry.hpp"

#include <algorithm>
#include <fstream>
#include <iomanip>
#include <limits>

namespace nestalis
{

/**
 * @brief Converts an internal integer coordinate to user-space units.
 *
 * Uses the fixed scale defined in Config::SCALE.
 * @param v Coordinate value in internal units.
 * @return Coordinate value in user units (e.g., millimeters).
 */
static inline double scaledToUserUnits (i64 v)
{
   return static_cast<double> (v) * Config::invSCALE ();
}

/**
 * @brief Computes the axis-aligned bounding box of multiple rings.
 *
 * @param rings List of independent closed rings.
 * @return Bounding box enclosing all rings.
 */
static Box boundingBoxOfRings (const std::vector<std::vector<Point>> &rings)
{
   bool any = false;
   Box b {std::numeric_limits<i64>::max (), std::numeric_limits<i64>::max (), std::numeric_limits<i64>::min (),
          std::numeric_limits<i64>::min ()};

   for (auto &r : rings) {
      for (auto &p : r) {
         any = true;
         b.min_x = std::min (b.min_x, p.x);
         b.min_y = std::min (b.min_y, p.y);
         b.max_x = std::max (b.max_x, p.x);
         b.max_y = std::max (b.max_y, p.y);
      }
   }

   if (!any) {
      b = {0, 0, 0, 0};
   }

   return b;
}

/**
 * @brief Computes a bounding box enclosing multiple polygons.
 *
 * Includes both outer contours and all holes.
 */
static Box boundingBoxOfPolygons (const std::vector<Polygon> &polys)
{
   std::vector<std::vector<Point>> rings;

   rings.reserve (polys.size ());
   for (auto &p : polys) {
      rings.push_back (p.outer);
      for (auto &h : p.holes) {
         rings.push_back (h);
      }
   }

   return boundingBoxOfRings (rings);
}

/**
 * @brief Computes the bounding box of a list of parts.
 */
static Box boundingBoxOfParts (const std::vector<Part> &parts)
{
   std::vector<std::vector<Point>> rings;

   rings.reserve (parts.size ());
   for (auto &prt : parts) {
      rings.push_back (prt.shape.outer);
      for (auto &h : prt.shape.holes) {
         rings.push_back (h);
      }
   }

   return boundingBoxOfRings (rings);
}

/**
 * @brief Computes the centroid (average position) of a ring.
 *
 * @param ring Ring of points.
 * @return Pair (x, y) representing centroid position in user units.
 */
static std::pair<double, double> centroid (const std::vector<Point> &ring)
{
   if (ring.empty ()) {
      return {0.0, 0.0};
   }

   long double sx = 0, sy = 0;
   for (auto &p : ring) {
      sx += p.x;
      sy += p.y;
   }

   long double inv = 1.0L / static_cast<long double> (ring.size ());

   return {scaledToUserUnits (static_cast<i64> (sx * inv)), scaledToUserUnits (static_cast<i64> (sy * inv))};
}

/**
 * @brief Emits a single SVG path representing one closed ring.
 *
 * @param os Output stream.
 * @param ring Ring of points to render.
 * @param oxUser X offset in user units.
 * @param oyUser Y offset in user units.
 * @param style Rendering style.
 * @param isHole True if the ring is a hole (affects color).
 */
static void emitPath (std::ostream &os,
                      const std::vector<Point> &ring,
                      double oxUser,
                      double oyUser,
                      const SvgStyle &style,
                      bool isHole)
{
   if (ring.empty ()) {
      return;
   }

   const char *stroke = (style.colorHoles && isHole) ? "red" : "blue";

   os << "    <path d=\"";

   os << "M " << std::fixed << std::setprecision (6) << (scaledToUserUnits (ring[0].x) - oxUser) << " "
      << (scaledToUserUnits (ring[0].y) - oyUser);

   for (size_t i = 1; i < ring.size (); ++i) {
      os << " L " << (scaledToUserUnits (ring[i].x) - oxUser) << " " << (scaledToUserUnits (ring[i].y) - oyUser);
   }

   os << " Z";

   os << "\" stroke=\"" << stroke << "\" "
      << "fill=\"" << (style.fillOpacity > 0 ? "#ccccff" : "none") << "\" "
      << "fill-opacity=\"" << style.fillOpacity << "\" "
      << "stroke-width=\"" << style.strokeWidthUser << "\"/>\n";
}

/**
 * @brief Writes the SVG header and initializes the viewport.
 */
static void openSvg (std::ostream &os, const Box &bb, const SvgStyle &style, const SvgDocOptions &doc)
{
   double mx = doc.marginUser;
   double minx = scaledToUserUnits (bb.min_x), miny = scaledToUserUnits (bb.min_y);
   double maxx = scaledToUserUnits (bb.max_x), maxy = scaledToUserUnits (bb.max_y);

   if ((bb.min_x > bb.max_x) || (bb.min_y > bb.max_y)) {
      minx = miny = 0.0;
      maxx = maxy = 1.0;
   }

   const double width = (maxx - minx) + 2.0 * mx;
   const double height = (maxy - miny) + 2.0 * mx;

   os << "<svg xmlns=\"http://www.w3.org/2000/svg\" version=\"1.1\" "
       "width=\"" << std::fixed << std::setprecision (3) << width << "mm\" "
       "height=\"" << std::fixed << std::setprecision (3) << height << "mm\" "
       "viewBox=\"0 0 " << width << " " << height << "\">\n";

   if (doc.invertY) {
      os << "  <g transform=\"translate(0," << height << ") scale(1,-1)\">\n";
   } else {
      os << "  <g>\n";
   }

   // Optional axes/grid could be added here (currently disabled)
   (void)style;
}

/**
 * @brief Closes the SVG document by writing the closing tags.
 */
static void closeSvg (std::ostream &os, const SvgDocOptions &doc)
{
   os << "  </g>\n</svg>\n";
   (void)doc;
}

// -----------------------------------------------------------------------------
// PUBLIC API IMPLEMENTATION
// -----------------------------------------------------------------------------

/**
 * @copydoc SvgWriter::saveRings()
 */
bool SvgWriter::saveRings (const std::string &outPath,
                           const std::vector<std::vector<Point>> &rings,
                           const SvgStyle &style,
                           const SvgDocOptions &doc)
{
   std::ofstream out (outPath);
   if (!out.is_open ()) {
      return false;
   }

   auto bb = boundingBoxOfRings (rings);
   openSvg (out, bb, style, doc);

   const double ox = scaledToUserUnits (bb.min_x) - doc.marginUser;
   const double oy = scaledToUserUnits (bb.min_y) - doc.marginUser;

   for (auto &r : rings) {
      emitPath (out, r, ox, oy, style, /*isHole=*/false);
   }

   closeSvg (out, doc);

   return true;
}

/**
 * @copydoc SvgWriter::savePolygons()
 */
bool SvgWriter::savePolygons (const std::string &outPath,
                              const std::vector<Polygon> &polys,
                              const SvgStyle &style,
                              const SvgDocOptions &doc)
{
   std::ofstream out (outPath);
   if (!out.is_open ()) {
      return false;
   }

   auto bb = boundingBoxOfPolygons (polys);
   openSvg (out, bb, style, doc);

   const double ox = scaledToUserUnits (bb.min_x) - doc.marginUser;
   const double oy = scaledToUserUnits (bb.min_y) - doc.marginUser;

   for (auto &poly : polys) {
      emitPath (out, poly.outer, ox, oy, style, /*isHole=*/false);
      for (auto &h : poly.holes) {
         emitPath (out, h, ox, oy, style, /*isHole=*/true);
      }
   }

   closeSvg (out, doc);

   return true;
}

/**
 * @copydoc SvgWriter::saveParts()
 */
bool SvgWriter::saveParts (const std::string &outPath,
                           const std::vector<Part> &parts,
                           const SvgStyle &style,
                           const SvgDocOptions &doc)
{
   std::ofstream out (outPath);
   if (!out.is_open ()) {
      return false;
   }

   auto bb = boundingBoxOfParts (parts);
   openSvg (out, bb, style, doc);

   const double ox = scaledToUserUnits (bb.min_x) - doc.marginUser;
   const double oy = scaledToUserUnits (bb.min_y) - doc.marginUser;

   for (auto &prt : parts) {
      out << "    <g";
      if (!prt.id.empty ()) {
         out << " id=\"" << prt.id << "\"";
      }
      out << ">\n";

      emitPath (out, prt.shape.outer, ox, oy, style, /*isHole=*/false);
      for (auto &h : prt.shape.holes) {
         emitPath (out, h, ox, oy, style, /*isHole=*/true);
      }

      // Optionally display part ID
      if (style.showIds && !prt.id.empty () && !prt.shape.outer.empty ()) {
         auto [cx, cy] = centroid (prt.shape.outer);
         out << "      <text x=\"" << (cx - ox) << "\" y=\"" << (cy - oy) << "\" font-size=\"2\" fill=\"black\">"
             << prt.id << "</text>\n";
      }

      // Optionally display bounding box
      if (style.showBBox) {
         auto bbp = Geometry::boundingBox (prt.shape.outer);
         double x = scaledToUserUnits (bbp.min_x) - ox;
         double y = scaledToUserUnits (bbp.min_y) - oy;
         double w = scaledToUserUnits (bbp.max_x - bbp.min_x);
         double h = scaledToUserUnits (bbp.max_y - bbp.min_y);
         out << "      <rect x=\"" << x << "\" y=\"" << y << "\" width=\"" << w << "\" height=\"" << h
             << "\" fill=\"none\" stroke=\"#888\" stroke-dasharray=\"2 2\"/>\n";
      }

      out << "    </g>\n";
   }

   closeSvg (out, doc);

   return true;
}

} // namespace nestalis