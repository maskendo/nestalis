#pragma once
/**
 * @file SheetMetal.hpp
 * @brief Bent sheet metal: how much of the flat pattern a bend takes, the flat pattern of a
 *        profile or a tray from its sizes, and what makes a part hard to bend.
 *
 * The figures are the press brake's: a bend of angle θ (how far it turns, 90° for a square
 * bend) with inside radius r in a sheet t thick takes a strip of the flat pattern as long as
 * its bend allowance, θ · (r + K · t), K being where the neutral layer runs (0.33 for most air
 * bending). Sizes measured on the outside run to the outside's virtual sharp (where the outer
 * faces would meet), so each bend shortens the sum of the sizes by its bend deduction,
 * 2 · (r + t) · tan (θ / 2) − bend allowance. Sizes on the inside run to the inside's sharp:
 * r instead of r + t.
 */
#include "nestalis/Export.hpp"
#include "nestalis/Part.hpp"

#include <string>
#include <vector>

namespace nestalis
{

/// How the sheet bends: thickness, inside radius and K factor (mm).
struct NESTALIS_API BendSettings {
   double thickness {2.0};
   double innerRadius {-1.0}; ///< below 0: the thickness
   double kFactor {0.33};

   double radius () const { return innerRadius >= 0.0 ? innerRadius : thickness; }
};

/// The length of flat pattern a bend of @p angle degrees takes (any sign).
NESTALIS_API double bendAllowance (double angle, const BendSettings &s);
/// From the bend's start to the virtual sharp: (r + t) · tan (θ / 2) outside, r · tan (θ / 2) inside.
NESTALIS_API double bendSetback (double angle, const BendSettings &s, bool outside = true);
/// How much shorter the flat pattern is than the sum of the two sizes: 2 · setback − allowance.
NESTALIS_API double bendDeduction (double angle, const BendSettings &s, bool outside = true);

/**
 * @brief A profile as seen from its end: straight legs one after the other, with a bend between
 *        each two (an L, a U, a Z, a hat...), and how deep it is.
 */
struct NESTALIS_API Profile {
   std::vector<double> legs; ///< mm, to the virtual sharps (outside or inside: see `outside`)
   std::vector<double> angles; ///< degrees between leg i and i + 1 (legs.size () − 1 of them): + up, − down
   double depth {100.0}; ///< mm, the length of the profile (along the bends)
   bool outside {true}; ///< sizes to the outside (else to the inside)
};

/// A flat pattern: the part to cut (with its bend lines and angles) and the figures behind it.
struct NESTALIS_API FlatPattern {
   Part part; ///< outline, bend lines (Part::marks) and their angles (Part::bendAngles)
   double width {0.0}, height {0.0}; ///< mm, of the flat pattern
   std::vector<double> bendAt; ///< mm from the start, where each bend line is drawn (the middle of its strip)
   /// A profile's legs on the flat pattern: where the straight part of each starts and ends (mm along X).
   std::vector<std::pair<double, double>> legSpans;
   std::string problem; ///< empty, or why it cannot be made (in English, for I18n::text)
};

/**
 * @brief The flat pattern of @p profile: a rectangle as long as the legs minus the bend
 *        deductions and as deep as the profile, with a bend line across it at the middle of each
 *        bend's strip. The legs run along X.
 */
NESTALIS_API FlatPattern developProfile (const Profile &profile, const BendSettings &s, const std::string &name = "Profile");

/**
 * @brief Adds a row of @p count round holes of @p diameter along leg @p leg of a profile's flat
 *        pattern: in the middle of the leg's straight part, spread along the profile from
 *        @p fromEnds mm of one end to as far from the other (one hole: in the middle).
 * @return false, with the reason in @p why (in English, for I18n::text), when they do not fit.
 */
NESTALIS_API bool addLegHoles (FlatPattern &f, size_t leg, double diameter, int count, double fromEnds, std::string *why = nullptr);

/**
 * @brief The flat pattern of an open tray: a base of @p length × @p width with a side of
 *        @p height bent up 90° along each edge (sizes outside or inside), and the corners cut
 *        away so the sides do not meet; @p relief mm more is cut at each corner, so the bends
 *        do not tear there.
 */
NESTALIS_API FlatPattern developTray (double length, double width, double height, double relief, bool outside,
                                      const BendSettings &s, const std::string &name = "Tray");

/**
 * @brief The press brake: its V die, how long a bend it takes, how much force it has, and how
 *        strong the material is. Air bending over a V of width V leaves an inside radius of about
 *        V / 6 and needs flanges of at least about 0.7 · V; the force is 1.42 · Rm · t² · L / V.
 */
struct NESTALIS_API PressBrake {
   double vOpening {0.0}; ///< mm; 0: the usual for the thickness (see vFor)
   double length {3000.0}; ///< mm, the longest bend it takes (0: any)
   double maxForce {100.0}; ///< tonnes (0: any)
   double tensile {420.0}; ///< MPa, the material's tensile strength (S235 steel about 420, stainless 600, aluminium 200)
   // Time and cost at the press brake (for the quote and the bending sheet).
   double costPerHour {0.0}; ///< €/h of the press brake and its operator (0: not costed by time)
   double setupMinutes {10.0}; ///< setting it up for each kind of part: tools, backgauge, a first piece checked
   double secondsPerBend {12.0}; ///< each bend of each piece: placing, bending, turning it

   /// The V used for a sheet @p thickness thick: the one set, or 6 t up to 3 mm, 8 t up to 10, 10 t above.
   double vFor (double thickness) const;
};

/// Seconds at the press brake for @p setups kinds of part and @p bends bends in all.
NESTALIS_API double bendingSeconds (int setups, int bends, const PressBrake &press);

/**
 * @brief The K factor a test piece shows: a strip @p flatLength mm long bent once by @p angle
 *        degrees came out with legs @p legA and @p legB (to the outside's sharps, or the inside's).
 *        Of the bend's settings, the thickness and the inside radius count. Below 0 or above 0.5,
 *        the measures do not hold together (or the radius is not the one bent).
 */
NESTALIS_API double kFactorFromTest (double flatLength, double legA, double legB, double angle, const BendSettings &s, bool outside = true);

/// Tonnes to air-bend @p length mm of a sheet @p thickness thick over a V of @p v mm.
NESTALIS_API double bendForce (double length, double thickness, double v, double tensile);
/// Inside radius air bending leaves over a V of @p v mm: about V / 6.
NESTALIS_API double airBendRadius (double v);
/// Shortest flange a V of @p v mm bends: about 0.7 · V.
NESTALIS_API double minFlangeFor (double v);

/// One bend at the press brake (see bendSteps).
struct NESTALIS_API BendStep {
   int line {-1}; ///< index into Part::marks
   int order {0}; ///< 1, 2, ...: the order suggested (shortest flanges first, from the edges in)
   double angle {0.0}; ///< degrees, + up, − down
   double length {0.0}; ///< mm of material along the line: how long the bend is
   double force {0.0}; ///< tonnes
   double flange {0.0}; ///< mm, the shorter flange (to the outside), against the backgauge
   double otherFlange {0.0}; ///< mm, the other one
   double backgauge {0.0}; ///< mm on the flat part, from the bend line to the edge of the shorter flange
};

/// The bends of @p part in the order suggested, each with its length, force and flanges.
NESTALIS_API std::vector<BendStep> bendSteps (const Part &part, const BendSettings &s, const PressBrake &press);

/// What the press brake will find hard in a part (see bendIssues).
struct NESTALIS_API BendIssue {
   enum Kind {
      HoleNearBend, ///< a hole closer to a bend line than it may: it will be pulled out of shape
      ShortFlange, ///< a flange shorter than the die can bend
      BendThroughHole, ///< a bend line across a hole or a notch
      BendsCross, ///< two bend lines cross on the part: it cannot be bent like that
      TooLong, ///< a bend longer than the press brake (size: its length, limit: the press brake's)
      TooHeavy ///< a bend that needs more force than the press brake has (tonnes)
   };
   Kind kind {HoleNearBend};
   int line {-1}; ///< the bend line (index into Part::marks)
   double size {0.0}; ///< mm: the distance, the flange... (depends on the kind)
   double limit {0.0}; ///< mm: what it should be at least
   std::vector<Ring> areas; ///< where, in the part's coordinates (internal units)
};

/// What bendIssues checks against.
struct NESTALIS_API BendCheckParams {
   BendSettings bend;
   /// Shortest flange the press brake bends, mm; 0: four times the thickness (a V die of about
   /// six thicknesses needs flanges of at least two thirds of it).
   double minFlange {0.0};
   /// Closest a hole may be to a bend line, mm; 0: twice the thickness plus the inside radius.
   double holeDistance {0.0};
   /// The press brake, to check each bend's length and force against (not checked when null).
   const PressBrake *press {nullptr};
};

/**
 * @brief Holes too near a bend, flanges too short for the die, bend lines across a hole or
 *        crossing each other. Only the lines that fold (Part::bendAngles not 0) count.
 */
NESTALIS_API std::vector<BendIssue> bendIssues (const Part &part, const BendCheckParams &params);

/// The lines of @p part that fold (angle not 0): their indices into Part::marks.
NESTALIS_API std::vector<size_t> foldingLines (const Part &part);

} // namespace nestalis
