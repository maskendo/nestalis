#pragma once
#include "Export.hpp"
#include "Polygon.hpp"

#include <vector>

namespace nestalis
{

/**
 * @brief Engine for computing No-Fit Polygons (NFP) and Inner-Fit Polygons (IFP).
 *
 * **Convention** (the standard one in the nesting literature, also used by SVGnest):
 *
 *     outerNfp(A, B) = B (+) (-A) = { t : A + t overlaps B }
 *     innerNfp(A, C) =              { t : A + t is contained in C }
 *
 * `t` is the translation applied to the moving polygon *as given*: its coordinate origin is
 * its reference point. A translation is a valid placement when it is **not** in the interior
 * of any outer NFP (lying on the boundary means "touching", which is allowed) and it **is**
 * inside the inner NFP of the container.
 *
 * Polygons may be concave and may have holes. Rings may be open or closed (first vertex
 * repeated) and in any orientation; they are normalised internally. All results are returned
 * with closed rings. Coordinates are integers in the scaled domain (see Config::SCALE).
 *
 * The results are verified against a brute-force oracle in tests/test_nfp_oracle.cpp.
 */
struct NESTALIS_API NfpEngine {
   enum class NfpType
   {
      Inner,
      Outer
   };

   struct NfpResults {
      Polygon innerNfp;
      Polygon outerNfp;

      bool HasInner () const { return !innerNfp.IsPolygonEmpty (); }

      bool HasOuter () const { return !outerNfp.IsPolygonEmpty (); }

      bool HasResults () const { return HasInner () || HasOuter (); }
   };

   /**
    * @brief Convenience wrapper: largest component of innerNfp() and of outerNfp() for the pair.
    */
   static NfpResults GetNfps (const Polygon &part, const Polygon &container);

   /**
    * @brief Outer NFP without clearance. Equivalent to `outerNfp (movingA, fixedB, 0)`.
    */
   static std::vector<Polygon> outerNfpSimple (const Polygon &movingA, const Polygon &fixedB);

   /**
    * @brief Outer No-Fit Polygon: every translation of @p movingA that makes it overlap @p fixedB.
    *
    * Holes are honoured on both sides: if the moving part fits inside a hole of the fixed one
    * (or the other way round), the corresponding translations show up as holes of the NFP, i.e.
    * as valid placements. Phantom holes (regions where the parts would overlap) are never produced.
    *
    * Convex pairs without holes use an exact edge-merge Minkowski sum; everything else uses the
    * boundary-band method described in NfpEngine.cpp.
    *
    * @param movingA Polygon to place.
    * @param fixedB  Polygon already placed.
    * @param spacing Minimum clearance to keep between both, in scaled integer units. The moving
    *                polygon is grown by this amount (miter joins) before computing the NFP.
    * @return Disjoint NFP regions (outer ring + holes). Empty if either polygon is degenerate.
    */
   static std::vector<Polygon> outerNfp (const Polygon &movingA, const Polygon &fixedB, i64 spacing);

   /**
    * @brief Inner-fit polygon without clearance. Equivalent to `innerNfp (part, container, 0)`.
    */
   static std::vector<Polygon> innerNfpSimple (const Polygon &part, const Polygon &container);

   /**
    * @brief Inner-Fit Polygon: every translation of @p part that keeps it inside @p container.
    *
    * Container holes are obstacles. The result may have several disconnected regions and is
    * empty when the part does not fit at all.
    *
    * @param part      Polygon to place.
    * @param container Container (outer ring + holes).
    * @param spacing   Minimum clearance to the container boundary and its holes, in scaled
    *                  integer units (the part is grown by this amount).
    *
    * @note Regions of zero area (a part that fits *exactly*, with no freedom in one direction)
    *       cannot be represented as polygons and are not returned. For rectangular containers
    *       use Placement::innerFitBox(), which handles the exact-fit case.
    */
   static std::vector<Polygon> innerNfp (const Polygon &part, const Polygon &container, const i64 spacing = 0);
};

} // namespace nestalis
