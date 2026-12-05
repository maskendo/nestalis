#pragma once
#include "nestalis/Config.hpp"
#include "nestalis/PostProcessor.hpp"

#include <string>
#include <utility>
#include <vector>

namespace nestalis
{
/**
 * @brief Learns a postprocessor from a program that a machine already runs.
 *
 * Any control can be reached this way: a program written for it by another CAM, by its maker or
 * by hand says how it wants everything. PostLearner reads it and works out the dialect (G-code,
 * ESSI, HP-GL, DXF), how comments and line numbers are written, decimals and zeros, two-digit
 * codes, spaces, units, absolute or incremental moves, arcs (I J from the start, I J absolute, or
 * R), the codes that switch the beam on and off (and what comes before and after them: lowering
 * a torch, a gas, a dwell, the kerf on the control), the engraving codes, the start and end of
 * the program, the stop between sheets and, for routers, the Z axis.
 *
 * What the program does not show (a single sheet says nothing of the sheet change) keeps the
 * value of the generic postprocessor, and is listed in `unsure`.
 */
struct NESTALIS_API PostLearner {
   struct Result {
      bool understood {false}; ///< it is a program (moves were found)
      PostProcessor post; ///< what was learned, ready to use (id and name from the file name)
      /// What was found: a label in English (for the interface to translate) and what it is, as
      /// in the program ("( )", "N10 step 10", "M07", "G04 P{ms}"…).
      std::vector<std::pair<std::string, std::string>> found;
      std::vector<std::string> unsure; ///< labels of what the program did not show
      int lines {0};
      int contours {0}; ///< times the beam was switched on after a rapid
   };

   /// `fileName` gives the extension and the name of the new postprocessor (optional).
   static Result learn (const std::string &program, const std::string &fileName = std::string ());
};
} // namespace nestalis
