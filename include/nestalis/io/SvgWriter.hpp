#pragma once
#include "../Config.hpp"
#include "../Export.hpp"
#include "../Geometry.hpp"
#include "../Part.hpp"
#include "../Polygon.hpp"
#include "../Types.hpp"

#include <string>
#include <vector>

namespace nestalis
{

/**
 * @brief Visual style options for SVG drawing.
 *
 * Controls how parts, polygons, and debug overlays are rendered when
 * exporting to SVG.
 */
struct SvgStyle {
   /**
    * @brief Stroke width in user units (e.g., millimeters).
    */
   double strokeWidthUser = 0.25;

   /**
    * @brief Fill opacity, between 0.0 (transparent) and 1.0 (opaque).
    *
    * Typically set to 0 for contour visualization.
    */
   double fillOpacity = 0.0;

   /**
    * @brief If true, holes are drawn in red and outer boundaries in blue.
    */
   bool colorHoles = true;

   /**
    * @brief If true, part IDs are displayed as text labels.
    */
   bool showIds = true;

   /**
    * @brief If true, bounding boxes are drawn (useful for debugging).
    */
   bool showBBox = false;
};

/**
 * @brief Global SVG document options.
 *
 * Defines the outer margin and axis orientation used when exporting.
 */
struct SvgDocOptions {
   /**
    * @brief Outer margin in user units.
    */
   double marginUser = 5.0;

   /**
    * @brief If true, inverts the Y-axis so it points upward.
    *
    * This applies a coordinate transform to flip the SVG vertically.
    */
   bool invertY = false;
};

/**
 * @brief General-purpose SVG exporter for debugging and visualization.
 *
 * Provides utility functions to export parts, polygons, or individual rings
 * as SVG files, with configurable style and document options.
 */
struct NESTALIS_API SvgWriter {
   /**
    * @brief Saves a list of parts as an SVG document.
    *
    * Each part is drawn according to the provided style and document options.
    * Optionally displays part IDs and bounding boxes for debugging.
    *
    * @param outPath Output SVG file path.
    * @param parts List of parts to draw.
    * @param style Visual style options (optional).
    * @param doc Document layout options (optional).
    * @return `true` on success, `false` on failure.
    */
   static bool saveParts (const std::string &outPath,
                          const std::vector<Part> &parts,
                          const SvgStyle &style = {},
                          const SvgDocOptions &doc = {});

   /**
    * @brief Saves a list of polygons as an SVG document.
    *
    * @param outPath Output SVG file path.
    * @param polys Polygons to draw.
    * @param style Visual style options (optional).
    * @param doc Document layout options (optional).
    * @return `true` on success, `false` on failure.
    */
   static bool savePolygons (const std::string &outPath,
                             const std::vector<Polygon> &polys,
                             const SvgStyle &style = {},
                             const SvgDocOptions &doc = {});

   /**
    * @brief Saves a list of independent rings as an SVG document.
    *
    * Each ring is rendered as a closed polyline.
    *
    * @param outPath Output SVG file path.
    * @param rings List of rings (each a vector of points).
    * @param style Visual style options (optional).
    * @param doc Document layout options (optional).
    * @return `true` on success, `false` on failure.
    */
   static bool saveRings (const std::string &outPath,
                          const std::vector<std::vector<Point>> &rings,
                          const SvgStyle &style = {},
                          const SvgDocOptions &doc = {});
};

} // namespace nestalis