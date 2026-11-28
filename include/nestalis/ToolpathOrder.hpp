#pragma once
#include "Polygon.hpp"

#include <vector>

namespace nestalis
{

struct NESTALIS_API ToolpathOrder {
   // Reorders contours (outer loops) to minimize travel distance between them.
   // Returns a new vector of polygons in optimized order.
   static std::vector<Polygon> orderLoops (const std::vector<Polygon> &polys);
};

} // namespace nestalis