#pragma once
#include "nestalis/Export.hpp"
#include "nestalis/Part.hpp"
#include "nestalis/SheetMetal.hpp"
#include "nestalis/Types.hpp"

#include <vector>

namespace nestalis
{
/// What the cut of a part has to respect: the material, the machine and the sheet.
struct PartCheckParams {
   double thickness {2.0}; ///< mm. Holes, slots and webs narrower than this cut badly.
   double kerf {0.0}; ///< mm. Anything narrower than the beam is burnt away.
   double sheetWidth {0.0}; ///< usable width of the sheet, mm (0: not checked)
   double sheetHeight {0.0}; ///< usable height of the sheet, mm
   std::vector<double> rotations {0.0, 90.0}; ///< the turns the part may take on the sheet
   double smallPart {25.0}; ///< mm: a part with no side this long may tip between the slats
   /// The press brake, for the bend lines (Part::marks with an angle): inside radius (below 0: the
   /// thickness) and K factor. Holes too near a bend, flanges too short, lines across a hole.
   double innerRadius {-1.0};
   double kFactor {0.33};
   bool bends {true}; ///< check the bends
   /// The press brake: each bend's length and force checked against it when usePress.
   PressBrake press;
   bool usePress {false};
};

/// Something about a part that may not cut well, or not at all.
struct NESTALIS_API PartIssue {
   enum Kind {
      TooBig, ///< larger than the sheet in every turn it may take
      BelowKerf, ///< material narrower than the beam: it will be burnt away
      SmallHoles, ///< holes smaller than the thickness: conical, or not cut at all
      NarrowSlots, ///< slots in the part narrower than the thickness
      NarrowNotches, ///< notches in the outline narrower than the thickness
      ThinWebs, ///< material narrower than the thickness (between holes, near the edge, necks)
      SmallPart, ///< may tip or fall between the slats
      HoleNearBend, ///< holes nearer a bend line than twice the thickness plus the radius: pulled out of shape
      ShortFlange, ///< flanges shorter than the die can bend (four times the thickness)
      BendThroughHole, ///< a bend line across a hole: it will not bend straight there
      BendsCross, ///< bend lines that cross on the part: it cannot be bent like that
      BendTooLong, ///< a bend longer than the press brake (size: the longest, mm)
      BendTooHeavy ///< a bend that needs more force than the press brake has (size: the most, tonnes)
   };
   enum Severity { Info, Warning, Error };

   Kind kind {TooBig};
   Severity severity {Warning};
   int count {0}; ///< how many holes or places
   double size {0.0}; ///< mm: the smallest hole, the size of the part... (depends on the kind)
   std::vector<Ring> areas; ///< where, in the coordinates of the part (internal units)
};

/**
 * @brief Looks for what may not cut well in @p part: features thinner than the beam, holes,
 *        slots, notches and webs narrower than the material is thick, a part bigger than the
 *        sheet or so small it may fall between the slats. The worst first.
 *
 * Narrow places are found by rounding the material with a circle half as wide as the limit
 * (opening, and closing for the notches): what that takes away is too narrow. Corners alone
 * take away a little, so only places of some size count.
 */
NESTALIS_API std::vector<PartIssue> checkPart (const Part &part, const PartCheckParams &params);

/// The worst severity among @p issues, or -1 if there are none.
NESTALIS_API int worstSeverity (const std::vector<PartIssue> &issues);
} // namespace nestalis
