#pragma once
#include "nestalis/Config.hpp"
#include "nestalis/CutPlan.hpp"

#include <functional>
#include <string>
#include <vector>

namespace nestalis
{
/**
 * @brief Postprocessor: how one family of CNC controls wants its program.
 *
 * The cutting plan is the same for every machine; what changes from one control to another are
 * details of the program: line numbers or not, how comments are written, which codes turn the
 * beam (or torch, or spindle) on and off, how a dwell is written, whether arcs are G2/G3, whether
 * the kerf is compensated by the program or by the control (G41/G42), the start and end of the
 * program, the file extension... A postprocessor gathers those details, and write() turns the
 * plan into that machine's program.
 *
 * Templates: {power} beam power for the S word (scaled to the control's range), {s} seconds,
 * {ms} milliseconds, {title}, {program} program number, {rpm} spindle speed.
 */
struct NESTALIS_API PostProcessor {
   enum class Dialect {
      Iso, ///< RS-274 / ISO G-code, with all its local variants
      Hpgl, ///< HP-GL (plotters, vinyl and drag-knife cutters): PU / PD in 1/40 mm
      /// A drawing, not a program: the contours to cut as DXF, for controls that do their own
      /// lead-ins, kerf and micro-joints (CypCut and the like). Layers PARTS, HOLES,
      /// ENGRAVING and REMNANT; machine coordinates; without lead-ins, as the parts are drawn.
      Dxf,
   };
   std::string id; ///< stable key, ASCII
   std::string name; ///< shown to the user
   std::string description;
   std::string extension {"nc"}; ///< without the dot
   Dialect dialect {Dialect::Iso};

   // ---- format
   bool lineNumbers {false};
   int lineStart {10};
   int lineStep {10};
   std::string commentOpen {"("}; ///< "(" ... ")" or ";" ... ""
   std::string commentClose {")"};
   bool asciiComments {false}; ///< strip accents and symbols from comments (old controls choke on them)
   int decimals {3};
   bool trimZeros {true}; ///< "X12.5" rather than "X12.500"
   bool twoDigitCodes {false}; ///< G00, G01, M03 rather than G0, G1, M3
   bool flipY {true}; ///< the machine's Y grows upwards from the bottom-left corner

   // ---- program
   std::vector<std::string> programStart; ///< before everything ("%", "O{program}"...)
   std::vector<std::string> setup {"G21", "G90", "G17"}; ///< units, absolute, plane...
   std::vector<std::string> programEnd {"M30"};
   int programNumber {1000};

   // ---- the beam (torch, spindle...)
   std::string beamOn {"M3"};
   std::string beamOff {"M5"};
   int powerScale {1000}; ///< what full power is in the S word (1000 GRBL, 100 percent, 255...)
   std::string markOn {"M3 S{power}"}; ///< engraving, at CutParams::markPower
   std::string afterMarks {"S{power} (cutting power: 100 %)"}; ///< back to full power (empty: none)
   bool pierceDwell {true};
   std::string dwell {"G4 P{s}"};

   // ---- moves
   bool arcs {false}; ///< fit G2/G3 arcs to the polylines
   double arcTolerance {0.05}; ///< mm: how far the arc may stray from the polyline (its sagitta)
   bool machineKerf {false}; ///< the control offsets the kerf: the program follows the part, with G41/G40
   std::string kerfOn {"G41 D1"};
   std::string kerfOff {"G40"};

   // ---- sheets
   std::string sheetChange {"M0"}; ///< between sheets, in one program
   bool filePerSheet {false}; ///< one program per sheet instead (write () is then called per sheet)

   // ---- Z axis (routers)
   bool useZ {false};
   double zSafe {5.0}; ///< mm above the sheet
   double zDepth {-2.0}; ///< cutting depth (negative)
   double zTab {-1.0}; ///< over a micro-joint, the tab is left this thick: depth + tab
   double plungeFeed {600.0};
   int spindleRpm {18000};

   /// The program for these sheets (in cutting order). `sheetHeight` (mm) flips Y. `names[s][i]`
   /// names item i of sheet s in comments (optional).
   std::string write (const std::vector<CutSheetPlan> &sheets, const CutParams &params, double sheetHeight, const std::string &title,
                      const std::vector<std::vector<std::string>> *names = nullptr) const;

   /// Postprocessors for the usual controls. The first one is the generic ISO.
   static const std::vector<PostProcessor> &builtIns ();
   /// A built-in by id, or the generic one.
   static const PostProcessor &byId (const std::string &id);

   /// One arc or straight move of a fitted path (machine coordinates, Y already flipped).
   struct Move {
      CutPoint to;
      int arc {0}; ///< 0 line, 2 clockwise (G2), 3 counter-clockwise (G3)
      CutPoint centre;
   };
   /// Fits arcs to a polyline (machine coordinates): runs of at least four points on a circle,
   /// within `tolerance`, become one arc; the rest stay lines. Sweeps stay under 350°.
   static std::vector<Move> fitArcs (const std::vector<CutPoint> &points, double tolerance);
};

/// The comments the program writes (header, sheets, parts, sheet change) are written in English
/// and passed through this function, so the user interface can put them in its language.
/// The text may hold %1, %2… already replaced. By default they stay as they are.
void setCommentTranslator (std::function<std::string (const std::string &)> translator);
} // namespace nestalis
