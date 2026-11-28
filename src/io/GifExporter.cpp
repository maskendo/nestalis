#include "nestalis/io/GifExporter.hpp"
#include "nestalis/io/SvgExporter.hpp"

#if NESTALIS_HAS_MAGICK
#if defined(_MSC_VER)
#pragma warning(push)
#pragma warning(disable : 4251 4275)
#endif
#include <Magick++.h>
#if defined(_MSC_VER)
#pragma warning(pop)
#endif

#include <filesystem>
using namespace Magick;
namespace fs = std::filesystem;

namespace nestalis
{
bool GifExporter::writeGif (const std::vector<std::string> &svgFrames, const std::string &outputGif, size_t delay, bool loop)
{
   try {
      SvgExporter::LegendStyle ls;

      // Generate the legend SVG used as overlay in the GIF
      const std::string legendSvgPath = "results/nfpengine/innerNfp/gif/legend.svg";
      const std::string legendPngPath = "results/nfpengine/innerNfp/gif/legend.png";

      if (SvgExporter::writeLegendSvg (legendSvgPath, ls)) {
         InitializeMagick (nullptr);

         // Convert legend from SVG to PNG for better compatibility in composition
         Image legendSvg (legendSvgPath);
         legendSvg.magick ("PNG");
         legendSvg.write (legendPngPath);

         // Remove temporary legend.svg after PNG creation
         std::error_code ec;
         fs::remove (legendSvgPath, ec);

         // Load the legend PNG for later compositing
         Image legend (legendPngPath);

         std::vector<Image> images;
         images.reserve (svgFrames.size ());

         for (const auto &f : svgFrames) {
            Image frame;

            // Increase density for sharper text/curves when reading SVG frames
            frame.resolutionUnits (PixelsPerInchResolution);
            frame.density (Magick::Point (144, 144));

            frame.read (f);

            // Overlay legend in the top-left corner with padding offset
            const ssize_t offsetX = 14;
            const ssize_t offsetY = 14;
            frame.composite (legend, offsetX, offsetY, OverCompositeOp);

            // Set frame delay and looping behavior
            frame.animationDelay (delay);
            if (!loop) {
               frame.animationIterations (1);
            }

            images.push_back (std::move (frame));
         }

         // Write all frames as an animated GIF
         writeImages (images.begin (), images.end (), outputGif);

         fs::remove (legendPngPath, ec);
         for (const auto &svgFile : svgFrames) {
            fs::remove (svgFile, ec);
         }

         return true;
      } else {
         return false;
      }
   } catch (const Exception &) {
      return false;
   }
}

} // namespace nestalis

#else

namespace nestalis
{
bool GifExporter::writeGif (const std::vector<std::string> &, const std::string &, size_t, bool)
{
   return false;
}
} // namespace nestalis

#endif