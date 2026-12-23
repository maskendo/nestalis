#pragma once
#include "nestalis/Config.hpp"
#include "nestalis/CutPlan.hpp"
#include "nestalis/ProgramReader.hpp"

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
 * {ms} milliseconds, {cs} hundredths of a second (Fagor), {title}, {program} program number, {rpm} spindle speed. In every template
 * line (start, setup, end, sheets, contours, beam codes) also: {sheet} {sheets} sheet number and
 * count, {part} the part's name, {item} its number, {hole} hole number (0: the outline), {kind}
 * "outline", "hole" or "line", {x} {y} the pierce point, {feed} cutting feed, {kerf} kerf,
 * {material} {thickness} {width} {height} of the sheet (JobInfo), {date}.
 */
struct NESTALIS_API PostProcessor {
   enum class Dialect {
      Iso, ///< RS-274 / ISO G-code, with all its local variants
      Hpgl, ///< HP-GL (plotters, vinyl and drag-knife cutters): PU / PD in 1/40 mm
      /// A drawing, not a program: the contours to cut as DXF, for controls that do their own
      /// lead-ins, kerf and micro-joints (CypCut and the like). Layers PARTS, HOLES,
      /// ENGRAVING and REMNANT; machine coordinates; without lead-ins, as the parts are drawn.
      Dxf,
      /// ESSI (ISO 6582): plasma and oxy-fuel controls (Esab, Messer, Burny, Koike, Hypertherm…).
      /// Numeric codes (7 torch on, 8 off, 29/30/38 kerf, 5/6 rapid…) and incremental moves in
      /// units of essiUnit: "+dx+dy", arcs "+dx+dy+i+j+" (last sign: + anticlockwise, − clockwise).
      Essi,
   };
   /// How an arc's centre is written.
   enum class ArcCentre {
      Relative, ///< I J from the start of the arc (most controls)
      Absolute, ///< I J are the centre's coordinates (some Fagor and old controls; G90.1 in LinuxCNC)
      Radius, ///< R: arcs over half a turn are split in two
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
   bool inches {false}; ///< coordinates and feeds in inches (G21/G71 in the setup become G20/G70)
   bool incremental {false}; ///< each move from the previous point (G90 in the setup becomes G91)
   ArcCentre arcCentre {ArcCentre::Relative};
   bool spaces {true}; ///< "G1 X10 Y20" or "G1X10Y20" (old controls with little memory)
   bool modalCodes {false}; ///< G0/G1/G2/G3 only when the motion changes
   bool modalCoordinates {false}; ///< X or Y only when it changes
   bool decimalPoint {false}; ///< "X10." rather than "X10": old Fanuc read X10 as 0.010 mm
   int lineDigits {0}; ///< line numbers padded with zeros to this many digits (N0010); 0: not padded
   int lineWrap {0}; ///< after this line number they start again from lineStart (9999 on old controls); 0: never
   bool crlf {false}; ///< lines end in CR LF (Windows controls, DNC)
   double essiUnit {0.1}; ///< ESSI: one unit of the moves, in mm (in inches with `inches`)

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
   std::string markOff; ///< ends an engraving stroke (empty: beamOff); a plasma marker has its own (M10)
   bool pierceDwell {true};
   std::string dwell {"G4 P{s}"};

   // ---- moves
   bool arcs {false}; ///< fit G2/G3 arcs to the polylines
   double arcTolerance {0.05}; ///< mm: how far the arc may stray from the polyline (its sagitta)
   bool machineKerf {false}; ///< the control offsets the kerf: the program follows the part, with G41/G40
   std::string kerfOn {"G41 D1"};
   std::string kerfOff {"G40"};

   // ---- events: lines written at each point of the program (empty: nothing)
   std::vector<std::string> sheetStart; ///< before cutting each sheet (choose the technology for {material} {thickness}…)
   std::vector<std::string> sheetEnd; ///< after each sheet
   std::vector<std::string> contourStart; ///< at the pierce point, before switching on (lower the torch, a gas…)
   std::vector<std::string> contourEnd; ///< after switching off
   std::vector<std::string> holeStart; ///< for holes, instead of contourStart (empty: the same)
   std::vector<std::string> holeEnd; ///< for holes, instead of contourEnd (empty: the same)
   double smallHole {0.0}; ///< holes smaller than this (mm, their longer side) are cut at smallHoleFeed
   int smallHoleFeed {100}; ///< % of the feed for small holes (plasma, thick laser)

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

   /// What the program can say about the job, for the templates.
   struct JobInfo {
      std::string material; ///< {material}
      double thickness {0.0}; ///< {thickness}, mm
      double sheetWidth {0.0}; ///< {width}, mm
      double sheetHeight {0.0}; ///< {height}, mm (0: the height passed to write ())
      int firstSheet {1}; ///< {sheet} of the first sheet written (one file per sheet)
      int totalSheets {0}; ///< {sheets} (0: as many as are written)
      std::string date; ///< {date}
   };

   /// The program for these sheets (in cutting order). `sheetHeight` (mm) flips Y. `names[s][i]`
   /// names item i of sheet s in comments (optional).
   std::string write (const std::vector<CutSheetPlan> &sheets, const CutParams &params, double sheetHeight, const std::string &title,
                      const std::vector<std::vector<std::string>> *names = nullptr, const JobInfo *job = nullptr) const;

   /// How to read this postprocessor's programs back: its codes for the beam, its arcs, its units.
   ProgramReader::Options readerOptions () const;

   /// A program written and read back, compared with the plan it comes from.
   struct Check {
      bool ok {true};
      std::vector<std::string> problems; ///< in English, with the numbers; the interface translates them
      std::vector<std::string> notes; ///< what the reader did not know (codes of the templates…), not errors
      int contours {0}; ///< in the plan
      int switchOns {0}; ///< beam switched on where a contour starts
      double planLength {0.0}; ///< mm cut in the plan (micro-joints and common lines left out)
      double programLength {0.0}; ///< mm cut by the program, as read back
      double planMark {0.0}, programMark {0.0}; ///< mm engraved
      double worstPoint {0.0}; ///< mm: the furthest a pierce point or the bounds are from the plan's
      int sheets {0}; ///< programs (one per sheet) or sheets in the program
      int expectedSheets {0}; ///< sheets in the plan
      int lines {0};
      // What went wrong, for the interface to say in its language (the problems say it in English).
      bool startsWrong {false}; ///< contours not switched on where they start (or a drawing with other contours)
      bool lengthWrong {false}; ///< not the same length cut and engraved
      bool placeWrong {false}; ///< what it cuts is somewhere else
      bool beamLeftOn {false};
      bool sheetsWrong {false}; ///< no stop between the sheets
      bool nothingCut {false};
   };
   /// Writes the program, reads it back and checks that it cuts what the plan cuts: every contour
   /// switched on where it starts, the same length cut and engraved, in the same place, the
   /// beam off at the end. It proves that a postprocessor (one's own included) keeps the geometry.
   Check check (const std::vector<CutSheetPlan> &sheets, const CutParams &params, double sheetHeight) const;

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
NESTALIS_API void setCommentTranslator (std::function<std::string (const std::string &)> translator);
} // namespace nestalis
