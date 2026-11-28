#pragma once
#include <QString>

class MainWindow;
class QTextStream;

/**
 * Nesting from the command line, without the window: for an ERP, a script or a folder watched
 * by the workshop's server. One input (a part list in CSV, an SVG or DXF drawing, or a project)
 * gives, in the output folder, the project, the programs for the machine (named and laid out as
 * "Send to the machine" does), the work sheet, the part list in CSV and a summary in JSON.
 *
 *    Nestalis --batch order.csv --out output --sheet 3000x1500 --time 60 --machine "Laser 1"
 *
 * Exit code: 0 everything placed and written; 2 some parts did not fit; 1 an error.
 */
namespace Batch
{
struct Options {
   QString input;
   QString out;
   QString machine; ///< a machine of the workshop or a typical one, by name (empty: the one in use)
   QString sheet; ///< "3000x1500" (empty: the project's, or the one in use)
   double margin {-1.0}, spacing {-1.0}; ///< mm (negative: unchanged)
   int seconds {-1}; ///< optimisation time (negative: the one in use)
   int sets {1}; ///< every quantity times this
   bool nest {false}; ///< nest a project again (a list or a drawing is always nested)
   bool labels {false}; ///< also the labels PDF
};

int run (MainWindow &window, const Options &options, QTextStream &out);
} // namespace Batch
