#pragma once
#include "Export.hpp"
#include "Polygon.hpp"

#include <optional>
#include <vector>

namespace nestalis
{

struct PlacementResult {
   bool placed {false};
   i64 tx {0}, ty {0}; // translation applied
   int rotationIndex {0};
};

/**
 * @brief Turns inner-fit / no-fit regions into concrete candidate positions for a part.
 *
 * All positions are translations of the part *as given* (see the convention in NfpEngine.hpp).
 * A returned position keeps the part inside the sheet and never makes it overlap a placed
 * part: it lies inside the inner-fit region and outside the interior of every forbidden region.
 */
struct NESTALIS_API Placement {
   /**
    * @brief Minimal heuristic kept for compatibility: lowest (then leftmost) vertex of the
    *        first polygon of @p nfp.
    */
   static std::optional<PlacementResult> placeOnNfp (const std::vector<Polygon> &nfp);

   /**
    * @brief Inner-fit region of a part inside an axis-aligned rectangular sheet.
    *
    * Exact and cheap: it only needs bounding boxes. The returned box may be degenerate (a
    * segment or a single point) when the part fits exactly in one or both directions.
    *
    * @param partBounds Bounding box of the part as given.
    * @param sheet      Sheet rectangle.
    * @return Box of valid translations, or nullopt if the part does not fit.
    */
   static std::optional<Box> innerFitBox (const Box &partBounds, const Box &sheet);

   /**
    * @brief Candidate positions inside a rectangular inner-fit region.
    *
    * @param innerFit  Region returned by innerFitBox() (may be degenerate).
    * @param forbidden Outer NFPs of the part against every part already placed, already
    *                  translated to the position of each placed part.
    * @param united    @p forbidden already is the output of unite() (saves merging it again).
    * @return Distinct candidate translations (corner-like positions: sheet corners, contact
    *         points with placed parts). Empty if there is no room left.
    */
   static std::vector<Point> candidatePositions (const Box &innerFit, const std::vector<Polygon> &forbidden, bool united = false);

   /**
    * @brief Candidate positions inside a general (polygonal) inner-fit region.
    *
    * @param innerFit  Regions returned by NfpEngine::innerNfp().
    * @param forbidden Same as in the Box overload.
    * @param united    Same as in the Box overload.
    */
   static std::vector<Point> candidatePositions (const std::vector<Polygon> &innerFit,
                                                 const std::vector<Polygon> &forbidden, bool united = false);

   /**
    * @brief Union of a set of regions, as disjoint polygons (outer ring + holes).
    *
    * Lets a caller keep the forbidden region of a sheet merged and add to it incrementally
    * instead of handing candidatePositions() one polygon per placed part every time.
    */
   static std::vector<Polygon> unite (const std::vector<Polygon> &regions);

   /**
    * @brief Is @p pos a valid translation? Inside @p innerFit (its border included) and not in
    *        the interior of any forbidden region (touching is allowed).
    */
   static bool isFree (const Box &innerFit, const std::vector<Polygon> &forbidden, const Point &pos);

   /**
    * @brief Valid translation closest (Euclidean distance) to @p desired.
    *
    * Used to drop a part by hand: if @p desired is valid it is returned unchanged; otherwise the
    * part slides to the nearest position where it fits. Because outer NFPs keep their legitimate
    * holes, that position can be inside a hole or a concavity of another part.
    *
    * @param innerFit  Region returned by innerFitBox().
    * @param forbidden Outer NFPs of the part against the parts already placed, translated to them.
    * @param desired   Where the user wants the part.
    * @return The closest valid translation, or nullopt if the part fits nowhere.
    */
   static std::optional<Point> nearestFreePosition (const Box &innerFit, const std::vector<Polygon> &forbidden,
                                                    const Point &desired);
};

} // namespace nestalis
