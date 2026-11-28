#pragma once
#include "../Polygon.hpp"

#include <string>
#include <vector>

namespace nestalis
{

/**
 * @brief Utility class to export a set of polygons to an SVG file for visual debugging.
 */
struct NESTALIS_API SvgExporter {
   /**
    * @brief Style configuration for the SVG legend box.
    *
    * This structure defines layout and rendering parameters used by
    * SvgExporter::writeLegendSvg() to generate a small explanatory
    * legend (panel) rendered as an independent SVG.
    *
    * The legend visually describes:
    *  - Container outline
    *  - Valid fit region (semi-transparent red area)
    *  - Placed part outline (red dashed line)
    *  - Obstacles or holes (gray dashed rectangles)
    *
    * All measurements are specified in **pixels**, and the generated SVG
    * scales proportionally when embedded in other documents.
    */
   struct LegendStyle {
      int widthPx = 260; ///< Total width of the legend panel, in pixels.
      int heightPx = 145; ///< Total height of the legend panel, in pixels.
      int padPx = 14; ///< Outer padding between panel border and content, in pixels.
      int textPx = 16; ///< Font size for legend text, in pixels.
      int iconW = 36; ///< Width of each legend icon (line/rectangle), in pixels.
      int iconH = 16; ///< Height of each legend icon rectangle, in pixels.
      double panelRadius = 6.0; ///< Corner radius of the rounded panel background.
      double panelStroke = 0.8; ///< Stroke width of the panel border.
   };

   /**
    * @brief Export polygons to an SVG.
    *
    * By convention, if @p polygons is non-empty, the first polygon is treated as a
    * container (no fill, thicker stroke); the rest are filled with translucent colors.
    *
    * @param filename Output SVG path (directories will be created).
    * @param polygons Polygons to render (polygons[0] considered container if present).
    * @param canvasSize Final SVG size in model units; pixel size = canvasSize / scaleFactor.
    * @param scaleFactor Divide coordinates by this factor when writing the SVG.
    * @return true on success, false otherwise.
    */
   static bool writeSvg (const std::string &filename,
                         const std::vector<Polygon> &polygons,
                         int64_t canvasSize = 100000,
                         double scaleFactor = 1.0);

   /**
    * @brief Export polygons with optional overlay contours (e.g., a placed part).
    *
    * @param filename Output SVG path (directories will be created).
    * @param polygons Main polygons to render.
    * @param overlays Extra polygons drawn as outlines on top (no fill).
    * @param canvasSize Final SVG size in model units; pixel size = canvasSize / scaleFactor.
    * @param scaleFactor Divide coordinates by this factor when writing the SVG.
    * @param firstIsContainer If true and polygons is non-empty, polygons[0] is styled as container.
    * @return true on success, false otherwise.
    */
   static bool writeSvg (const std::string &filename,
                         const std::vector<Polygon> &polygons,
                         const std::vector<Polygon> &overlays,
                         int64_t canvasSize = 100000,
                         double scaleFactor = 1.0,
                         bool drawLegendS = false,
                         bool drawCoordinates = false);

   /**
    * @brief Generate a standalone SVG file containing only the legend panel.
    *
    * This helper function creates a compact SVG legend that visually
    * describes the color and line conventions used in exported figures.
    * It includes four rows with labeled symbols representing:
    *  - Container (black line)
    *  - Valid origin area (semi-transparent red fill)
    *  - Placed part (red dashed line)
    *  - Obstacle or hole (gray dashed outline)
    *
    * The legend is drawn within a rounded white panel with subtle gray borders.
    *
    * @param filename Output SVG path. Intermediate directories are created if needed.
    * @param s Style parameters controlling panel size, text size, padding, and icon geometry.
    * @return true if the SVG file was successfully written, false on I/O or creation error.
    *
    * @note This function is typically used to embed or overlay the legend
    *       inside animated GIFs or composite visualizations.
    */
   static bool writeLegendSvg (const std::string &filename, const LegendStyle &s);

   /// Overload using the default style (GCC rejects `= {}` for a nested struct with NSDMI).
   static bool writeLegendSvg (const std::string &filename);
};

} // namespace nestalis