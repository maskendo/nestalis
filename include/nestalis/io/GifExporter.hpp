#pragma once
#include "../Export.hpp"

#include <string>
#include <vector>

namespace nestalis
{

/**
 * @brief Utility class to export a set of polygons to an GIF file for visual debugging.
 */
struct NESTALIS_API GifExporter {
   /**
    * @brief Creates an animated GIF from a sequence of SVG frames.
    *
    * This function converts multiple SVG frames into an animated GIF, optionally adding
    * a legend overlay and controlling animation properties. The function handles the
    * entire process including SVG to image conversion, legend composition, frame timing,
    * and cleanup of temporary files.
    *
    * @param[in] svgFrames Vector of file paths to SVG images that will form the animation frames
    * @param[in] outputGif Path where the resulting animated GIF will be saved
    * @param[in] delay Delay between frames in hundredths of a second (default: 10 = 0.1s)
    * @param[in] loop Whether the animation should loop continuously (true) or play once (false)
    *
    * @return true if the GIF was successfully created and all temporary files cleaned up
    * @return false if any error occurred during processing (SVG conversion, legend creation, or file I/O)
    *
    * @note Requires ImageMagick (Magick++) support compiled with NESTALIS_HAS_MAGICK
    * @note The input SVG files are automatically deleted after GIF creation
    * @note A legend is automatically generated and overlaid on each frame
    * @note The function uses high DPI (144 PPI) rendering for better SVG quality
    *
    * @throws May propagate ImageMagick exceptions if NESTALIS_HAS_MAGICK is defined
    *
    * @example
    * @code
    * std::vector<std::string> frames = {"frame1.svg", "frame2.svg", "frame3.svg"};
    * bool success = GifExporter::writeGif(frames, "animation.gif", 15, true);
    * @endcode
    */
   static bool writeGif (const std::vector<std::string> &svgFrames,
                         const std::string &outputGif,
                         size_t delay = 10,
                         bool loop = true);
};

} // namespace nestalis