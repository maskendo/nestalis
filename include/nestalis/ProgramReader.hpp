#pragma once
#include "nestalis/CutPlan.hpp"
#include "nestalis/Export.hpp"

#include <string>
#include <vector>

namespace nestalis
{
/// One move of a CNC program, in machine coordinates (mm, Y up from the origin).
struct NESTALIS_API ProgramMove {
   enum Kind {
      Rapid, ///< G0, pen up: the head off, at travel speed
      Cut, ///< beam on (or the tool down) at the feed rate
      Mark, ///< engraving: beam on at low power, a shallow pass, or HP-GL pen 2
      Bridge, ///< G1 with the beam off, or a router over a tab: micro-joints, lifting
   };
   Kind kind {Rapid};
   CutPoint from;
   CutPoint to;
   int arc {0}; ///< 0 straight, 2 clockwise (G2), 3 counter-clockwise (G3)
   CutPoint centre; ///< of the arc
   int line {0}; ///< source line, from 0
   int sheet {0}; ///< from 0: a program stop (M0, M1) starts the next one
   double t0 {0.0}; ///< seconds from the start of the program
   double t1 {0.0};
   double length {0.0}; ///< mm, along the arc for arcs

   /// The move as a polyline (arcs in steps of at most 5°), from `from` to `to`.
   std::vector<CutPoint> points () const;
   /// Where the head is at time t (t0 <= t <= t1).
   CutPoint at (double t) const;
};

/**
 * @brief Reads a CNC program back: G-code of any of the usual dialects, or HP-GL.
 *
 * It is the other half of PostProcessor: it turns a program (one written by Nestalis, or by
 * anything else) into moves on the sheet, with lengths and an estimate of the time, so that the
 * program can be seen, checked and timed before it goes to the machine.
 *
 * G-code: G0/G1/G2/G3 (I J centres, or R), G4 dwells (P, X or F: P with a decimal point or under
 * 50 is in seconds, otherwise in milliseconds, as Fanuc; K in hundredths, as Fagor), G20/G21 and G70/G71 units, G90/G91,
 * line numbers, "%", program numbers, comments in brackets or after ";". The beam is on after
 * M3/M4 (or M7, for torches that use M7/M8 and never M3/M5) and off after M5 (or M8); S words
 * under 60 % of the highest one in the program are engraving. With a Z axis, the tool cuts below
 * Z 0; a pass shallower than a quarter of the deepest one is engraving, and a pass less deep than
 * the deepest is a tab. M0/M1 stop the program: the next sheet.
 *
 * HP-GL: IN, SP (pen 1 cuts, pen 2 marks), PU/PD with absolute coordinates in 1/40 mm, PA/PR.
 *
 * DXF (what the DXF postprocessor writes, for controls with their own CAM): POLYLINE,
 * LWPOLYLINE and LINE entities, in the order of the file; layer ENGRAVING is engraving. Between
 * contours the head goes as a rapid; each contour is one pierce.
 *
 * ESSI (ISO 6582, plasma and oxy-fuel): "+dx+dy" lines and "+dx+dy+i+j±" arcs in units of
 * Options::essiUnit, incremental unless 82 (absolute) comes; 7/53 torch on, 8/54 off, 9/10 marker,
 * 5/6 rapid, 29/30/38 kerf, 39+ feed, 41+ dwell in ms, 0/63/64/90 end; 3 … 4 is a comment.
 *
 * Postprocessors of one's own may switch the beam with other codes (M71, M102…): Options says
 * which (PostProcessor::readerOptions () fills them in).
 */
struct NESTALIS_API ProgramReader {
   struct Options {
      double rapid {20000.0}; ///< travel speed for G0 (mm/min): the program does not say it
      double feed {3000.0}; ///< until the program sets F (and for HP-GL)
      /// Codes that switch the beam on and off, and the marker or engraving ("M71", "M03", "7"),
      /// on top of the usual ones. Empty: only the usual ones.
      std::vector<std::string> beamOn, beamOff, markOn, markOff;
      bool absoluteArcCentres {false}; ///< I J are the centre's coordinates, not from the start
      int dwellUnit {0}; ///< 0: guess (see above; G4 K is in hundredths, Fagor), 1: seconds, 2: milliseconds, 3: hundredths
      double essiUnit {0.1}; ///< mm per unit of an ESSI program
   };
   struct Pierce {
      CutPoint at;
      int sheet {0};
      int line {0};
   };
   struct Bounds {
      double minX {0.0}, minY {0.0}, maxX {0.0}, maxY {0.0};
      bool empty {true};
      void add (const CutPoint &p);
   };
   struct Result {
      bool hpgl {false};
      bool dxf {false}; ///< a drawing (the DXF postprocessor): contours, no program
      bool essi {false}; ///< ESSI (ISO 6582)
      std::vector<ProgramMove> moves;
      std::vector<Pierce> pierces; ///< beam switched on after a rapid, to cut (not to engrave)
      int ignitions {0}; ///< every time the beam is switched on (pierces, micro-joints, engraving)
      /// Where the beam was switched on to cut (pierces, and again after a micro-joint or a common line).
      std::vector<Pierce> switchOns;
      bool beamOnAtEnd {false}; ///< the program ends with the beam (or the tool) still on
      /// Seconds from the start at the end of each source line: the progress of a running job.
      std::vector<double> lineEnd;
      int lines {0};
      int sheets {1};
      int arcs {0};
      double cutLength {0.0};
      double markLength {0.0};
      double bridgeLength {0.0};
      double rapidLength {0.0};
      double dwellSeconds {0.0};
      double seconds {0.0};
      bool inches {false};
      bool machineKerf {false}; ///< G41/G42: the control offsets the path
      bool usesZ {false};
      std::vector<Bounds> sheetBounds; ///< what each sheet cuts and marks
      Bounds bounds; ///< everything, rapids included
      /// "line 12: G73 is unknown: it has been ignored" (in English; the interface translates them), at most 100.
      std::vector<std::string> warnings;
   };

   static Result read (const std::string &text, const Options &options);
   static Result read (const std::string &text) { return read (text, Options {}); }
};
} // namespace nestalis
