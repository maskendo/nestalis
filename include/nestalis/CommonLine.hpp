#pragma once
#include "Config.hpp"
#include "Polygon.hpp"

#include <vector>

namespace nestalis
{

struct NESTALIS_API CommonLine {
   // Merge coincident or reversed segments within tolerance.
   // Returns a new set of polygons where shared edges are removed or unified.
   static std::vector<Polygon> merge (const std::vector<Polygon> &polys,
                                      i64 tol = static_cast<i64> (Config::CURVE_TOLERANCE_USER * Config::SCALE));
};

} // namespace nestalis