#pragma once
#include "nestalis/Polygon.hpp"

#include <functional>

namespace nestalis
{

struct PolygonHasher {
   size_t operator() (const Polygon &p) const noexcept
   {
      size_t h = 0;
      auto mix = [] (size_t a, size_t b) {
         a ^= b + 0x9e3779b9 + (a << 6) + (a >> 2);
         return a;
      };
      for (auto &pt : p.outer) {
         h = mix (h, std::hash<i64> () (pt.x) ^ std::hash<i64> () (pt.y));
      }
      for (auto &hole : p.holes) {
         for (auto &pt : hole) {
            h = mix (h, std::hash<i64> () (pt.x) ^ std::hash<i64> () (pt.y));
         }
      }
      return h;
   }
};

} // namespace nestalis