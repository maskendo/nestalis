#pragma once
#include "Export.hpp"
#include "Polygon.hpp"

#include <string>
#include <vector>

namespace nestalis
{

/**
 * @brief Settings of the cutting machine (laser, plasma, waterjet, router...).
 *
 * Lengths in mm, speeds in mm/min, times in seconds.
 */
/// In which order the contours are cut (always holes before the outline around them).
enum class CutOrder {
   Nearest, ///< the nearest contour next: the least travel
   Columns, ///< in bands from left to right: the cut parts are left behind, the remnant last
   SpreadHeat, ///< far from the last few contours cut, so the heat spreads over the sheet
};

struct NESTALIS_API CutParams {
   double feed {3000.0}; ///< Cutting speed.
   double rapid {20000.0}; ///< Travel speed with the head off.
   double pierceSeconds {0.5}; ///< Time to pierce the material before each contour.
   double leadIn {2.0}; ///< Length of the lead-in, which starts in the scrap (0 = none).
   double costPerHour {60.0}; ///< Machine cost, for the estimate.
   /// Width of the cut (kerf). The path runs half of it off the part, on the scrap side, so the
   /// parts come out at their size. 0 = the path is the contour itself.
   double kerf {0.0};
   /// Micro-joints per part outline: short stretches left uncut so the part stays in the sheet
   /// until it is taken out. 0 = none.
   int tabs {0};
   double tabWidth {0.6}; ///< Length of each micro-joint.
   double tabMinSize {40.0}; ///< Only parts at least this big (bounding box, longer side) get them.
   double markFeed {8000.0}; ///< Engraving speed (CutPlanner::prependMarks).
   int markPower {15}; ///< Engraving power, % of full power (G-code S, 0-1000).
   CutOrder order {CutOrder::Nearest};
   /// Common-line cutting: where a contour runs along one already cut (parts placed one kerf
   /// apart, so their compensated paths coincide), that stretch is not cut twice.
   bool commonLine {false};
   /// Changing sheets (unloading the cut one, loading the next, squaring it): seconds per sheet.
   /// Not part of a sheet's plan; the job total adds it once per sheet.
   double sheetChange {0.0};
   /// Holes whose longer side is under this size (mm) are not cut but marked: a small cross on
   /// their centre, engraved like the part numbers, to drill them later. Plasma and oxy-fuel
   /// cannot cut a round hole much smaller than the thickness. 0 = every hole is cut.
   double markHolesBelow {0.0};
   /// Overcut: the cut goes on this far past the point where it entered the contour, so the
   /// contour closes for sure and no nib is left (plasma, thick sheet). 0 = it stops there.
   double overcut {0.0};
   /// Enter every contour in the middle of a straight edge, never at a corner: a pierce or a
   /// lead-in on a corner leaves it burnt or rounded (plasma, oxy-fuel, thick sheet). Contours
   /// with no straight edge long enough (circles) are entered as usual, nearest the head.
   bool entryOnEdges {false};
   /// Lead-in as a quarter circle that meets the contour tangentially (radius CutParams::leadIn),
   /// instead of a straight line: a smoother start with no mark where it joins. Where the arc
   /// would not stay in the scrap (a tight inside corner, a small hole) the lead-in is straight.
   bool leadArc {false};
   /// Lead-out: after closing the contour the beam goes on this far into the scrap before it is
   /// switched off, so the end leaves no mark on the part (mm, 0 = none). A quarter circle when
   /// CutParams::leadArc is on, else straight away from the contour; none where there is no room.
   double leadOut {0.0};
   /// Loops on sharp corners: where the part's corner is sharper than CutParams::cornerLoopAngle,
   /// the cut goes on straight past it this far (mm), turns round in the scrap and comes back
   /// into the corner already along the next side. The head never stops or turns on the part, so
   /// the corner comes out sharp instead of burnt and rounded (thick sheet). 0 = none. Corners
   /// where the loop would come near another contour are cut as usual.
   double cornerLoop {0.0};
   double cornerLoopAngle {95.0}; ///< Corners of the part sharper than this (degrees) get a loop.
   /// Cutting power, % of full (the S word of the controls that take one). Below 100 when the
   /// cutting table says so for the material (a CO2 laser on thin wood).
   int power {100};
   std::string gas; ///< Cutting gas from the cutting table ("O2", "N2", "Air"…): said in the program and the documents
   double gasPressure {0.0}; ///< bar (0: not given)

   // ---- head shield (HeadShield.hpp): keep the head away from pieces that may tip
   bool headShield {false};
   double slatPitch {50.0}; ///< mm between the slats of the table
   bool slatsAlongX {false}; ///< the slats run along X (else along Y, the usual)
   double shieldClearance {5.0}; ///< mm the head keeps from a piece that may be up
   double shieldRange {20.0}; ///< contours this close (mm) are cut before a piece that may tip is freed
   int shieldJoints {1}; ///< micro-joints that hold a part that would tip (0: none, travel round it)
   double shieldRisk {0.3}; ///< share of the slat positions where a piece tips, to count as a risk
   double shieldMinSize {5.0}; ///< mm: smaller pieces cannot hurt the head
};

/// A point in mm, in sheet coordinates (Y down, as the layout).
struct CutPoint {
   double x {0.0};
   double y {0.0};
};

/// One closed contour, cut in one go.
struct NESTALIS_API CutContour {
   /// Index of the part in the input; -1 for a straight separating cut (CutPlanner::appendLine),
   /// -2 for a cut that chops up the skeleton (CutPlanner::skeletonCuts).
   int item {-1};
   int hole {-1}; ///< -1 for the outline of the part, else the index of the hole.
   /// Pierce point (start of the lead-in), the contour all the way round, back to where it entered.
   std::vector<CutPoint> path;
   /// Per point: 1 if the beam is on along the segment that ends there (index 0 unused); 0 over
   /// a micro-joint; 2 along a common line already cut with a neighbouring part (the head runs
   /// over it with the beam off, at travel speed).
   std::vector<char> cutting;
   int tabs {0}; ///< Micro-joints left on it.
   /// Travel before the pierce point: the corners the head passes by to keep clear of the pieces
   /// that may have tipped (head shield). Empty: straight from where the head was.
   std::vector<CutPoint> approach;
   /// Share of the slat positions where the piece this contour frees tips (head shield; 0 if off).
   double tipRisk {0.0};
   /// The piece it frees may tip and nothing holds it: from then on the head goes round it.
   bool hazard {false};
   double length {0.0}; ///< Cut length, lead-in included, micro-joints excluded (mm).
};

/// One thing the machine does, with when it starts and ends (seconds from the start of the sheet).
struct NESTALIS_API CutStep {
   /// Bridge: over a micro-joint, beam off, at cutting speed. Mark: engraving at low power.
   enum Kind { Rapid, Pierce, Cut, Bridge, Mark };
   Kind kind {Rapid};
   CutPoint from;
   CutPoint to;
   double t0 {0.0};
   double t1 {0.0};
   int contour {-1}; ///< Index in CutSheetPlan::contours (-1 for the travel back home).
};

/// Cutting plan of one sheet.
struct NESTALIS_API CutSheetPlan {
   std::vector<CutContour> contours; ///< In cutting order.
   std::vector<CutStep> steps; ///< The whole job as a timeline; it ends back at the start point.
   double cutLength {0.0}; ///< mm
   double rapidLength {0.0}; ///< mm
   int pierces {0};
   double seconds {0.0};
   /// Engraved strokes (part numbers...), marked before cutting, in marking order (mm).
   std::vector<std::vector<CutPoint>> marks;
   double markLength {0.0}; ///< mm
   double sharedLength {0.0}; ///< mm of common lines, cut once instead of twice
   int markedHoles {0}; ///< holes left for the drill: marked on their centre (CutParams::markHolesBelow)
   int cornerLoops {0}; ///< sharp corners cut with a loop (CutParams::cornerLoop)
   int cornerLoopsSkipped {0}; ///< sharp corners with no room for the loop (too near another contour)
   // ---- head shield
   /// The pieces that may tip once cut (a convex 16-gon round each, mm), in cutting order.
   std::vector<std::vector<CutPoint>> hazards;
   int shieldHeld {0}; ///< parts given micro-joints because they would tip
   int shieldDeferred {0}; ///< pieces freed later than the nearest-first order would have, to cut round them first
   int shieldDetours {0}; ///< travel moves taken round them
   double shieldDetour {0.0}; ///< extra travel for that (mm)
   int shieldBlocked {0}; ///< travel moves with no way round (straight over a piece that may be up)
};

/**
 * @brief Cutting order, lead-ins, time estimate and G-code for a nested sheet.
 *
 * Rules, as on a real cutting machine:
 *  - A contour that lies inside another one is cut first: the holes of a part before its
 *    outline, and a part nested inside a hole of another before that hole. Otherwise the inner
 *    piece would fall or shift once the outer contour frees it.
 *  - Among the contours that may go next, the closest one to the head goes next, and it is
 *    entered at its vertex nearest to the head (less travel with the head off).
 *  - Each contour starts with a short lead-in from the scrap side (outside a part's outline,
 *    inside a hole), so the pierce mark stays off the part.
 *  - Outlines are cut clockwise and holes anticlockwise (seen on the machine, Y up), so that
 *    the left side of the path (G41) is always the scrap.
 *  - With a kerf, the path is offset by half of it towards the scrap (out of the outline, into
 *    the holes), so the part keeps its size. Holes too small for the kerf are cut as drawn.
 *  - Micro-joints, if asked for, are spread evenly round each outline (not on holes), away from
 *    the lead-in; across them the beam is off.
 */
struct NESTALIS_API CutPlanner {
   /**
    * Plans the cuts of one sheet.
    * @param parts  The placed parts, in internal units and sheet coordinates.
    * @param start  Where the head starts and ends (mm, sheet coordinates).
    */
   static CutSheetPlan plan (const std::vector<Polygon> &parts, const CutParams &params, CutPoint start = {});

   /**
    * Adds a straight cut from @p a to @p b at the end of the job, before the head goes back to
    * @p start: for instance the line that separates the reusable remnant from the rest of the
    * sheet. It is entered from whichever end is closer to the head. Its contour has item -1.
    */
   /**
    * Engraves @p strokes (polylines in sheet mm; closed ones repeat their first point at the end)
    * before anything is cut: the parts must still be held by the sheet. Strokes are taken nearest
    * first from @p start (a closed stroke starts at its vertex nearest the head), at
    * CutParams::markFeed, beam on at CutParams::markPower. The rest of the plan moves later.
    * A plan already marked (small holes, an earlier call) gets the new strokes together with
    * the old ones, all in one pass.
    */
   static void prependMarks (CutSheetPlan &plan, std::vector<std::vector<CutPoint>> strokes, const CutParams &params, CutPoint start = {});

   static void appendLine (CutSheetPlan &plan, CutPoint a, CutPoint b, const CutParams &params, CutPoint start = {}, int item = -1);

   /**
    * Cuts that chop the skeleton (what is left of the sheet once the parts are out) into pieces
    * no bigger than @p step × @p step mm, so it can be taken off the table by hand or falls
    * through the slats, instead of one big sharp frame. Lines every @p step mm across @p area
    * (internal units, sheet coordinates), both ways, that stop @p clearance mm short of every
    * part (its outline; holes are scrap of their own). Pieces shorter than 10 mm are left out.
    * The segments come in mm, in a back-and-forth order line by line, ready for appendLine
    * (item -2).
    */
   static std::vector<std::pair<CutPoint, CutPoint>> skeletonCuts (const std::vector<Polygon> &parts, const Box &area, double step,
                                                                    double clearance);

   /**
    * G-code (RS-274: mm, absolute coordinates) for one or more sheets, with a programme stop
    * (M0) between sheets. M3/M5 switch the beam or torch on and off; G4 waits for the pierce.
    * Y is flipped so that the machine origin is the bottom-left corner of the sheet.
    * The path already includes the kerf compensation (CutParams::kerf); no G41/G42 is used.
    * @param names Optional, per sheet and per part of its plan: a name for the comments.
    */
   static std::string gcode (const std::vector<CutSheetPlan> &sheets, const CutParams &params, double sheetHeight,
                             const std::string &title, const std::vector<std::vector<std::string>> *names = nullptr);
};

} // namespace nestalis
