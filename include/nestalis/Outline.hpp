#pragma once
#include "nestalis/Export.hpp"
#include "nestalis/Part.hpp"
#include "nestalis/Types.hpp"

#include <string>
#include <vector>

namespace nestalis
{
/// How loose contours become regions.
struct OutlineOptions {
   /// Ramer-Douglas-Peucker tolerance for the result, in internal units (0: keep every vertex).
   double simplify {0.0};
   /// Regions with less area than this (internal units squared) are dropped: specks, dust.
   double minArea {0.0};
   /// Rounds of corner cutting (Chaikin) before simplifying: turns the staircases of a traced
   /// bitmap into smooth lines and curves. 0: none.
   int smooth {0};
   /// Longest cut at a corner when smoothing (internal units): about one pixel, so the steps go
   /// but real corners stay sharp. 0: a quarter of the edge, whatever its length.
   double smoothReach {0.0};
   /// Non-zero winding (fonts, overlapping strokes) or even-odd (every crossing flips inside/outside).
   bool nonZero {true};
};

/**
 * Builds parts out of loose closed contours: the outlines of letters, a traced image... The
 * contours may overlap and come in any orientation. They are filled with the chosen rule; each
 * outer contour of the result is a region with the holes directly inside it, and an island in a
 * hole is a region of its own (the inside of an "O" with a dot in it: two parts).
 */
class NESTALIS_API Outline
{
public:
   static std::vector<Polygon> regions (const std::vector<Ring> &rings, const OutlineOptions &options = {});

   /// Same shape once both are moved to the origin, vertex by vertex within `tolerance`?
   static bool sameShape (const Polygon &a, const Polygon &b, i64 tolerance);

   /**
    * One part per region, moved to the origin and normalised. Identical regions with the same
    * name become one part with more copies. `names[i]` names region i ("base" if missing or
    * empty); names are made unique with "_2", "_3"...
    */
   static std::vector<Part> toParts (const std::vector<Polygon> &regions, const std::vector<std::string> &names, const std::string &base,
                                     i64 tolerance = 2);
};
} // namespace nestalis
