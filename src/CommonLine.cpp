#include "nestalis/CommonLine.hpp"
#include "nestalis/Geometry.hpp"

#include <cmath>
#include <tuple>
#include <unordered_map>

namespace nestalis
{

// Hashable representation of an edge normalized by direction
struct EdgeKey {
   i64 x1, y1, x2, y2;
   bool operator== (const EdgeKey &o) const noexcept { return x1 == o.x1 && y1 == o.y1 && x2 == o.x2 && y2 == o.y2; }
};

struct EdgeKeyHash {
   std::size_t operator() (const EdgeKey &e) const noexcept
   {
      std::size_t h1 = std::hash<i64> {}(e.x1 ^ (e.y1 << 1));
      std::size_t h2 = std::hash<i64> {}(e.x2 ^ (e.y2 << 1));
      return h1 ^ (h2 << 1);
   }
};

static EdgeKey makeKey (const Point &a, const Point &b, i64 tol)
{
   // normalize direction: smaller first, snapped to tolerance grid
   auto snap = [tol] (i64 v) {
      return (v / tol) * tol;
   };
   i64 x1 = snap (a.x), y1 = snap (a.y);
   i64 x2 = snap (b.x), y2 = snap (b.y);
   if (x1 > x2 || (x1 == x2 && y1 > y2)) {
      std::swap (x1, x2), std::swap (y1, y2);
   }
   return {x1, y1, x2, y2};
}

std::vector<Polygon> CommonLine::merge (const std::vector<Polygon> &polys, i64 tol)
{
   std::unordered_map<EdgeKey, int, EdgeKeyHash> counter;
   std::vector<Polygon> out;

   // count all edges (outer and holes)
   for (auto &poly : polys) {
      auto addEdges = [&] (const std::vector<Point> &ring) {
         for (size_t i = 0; i + 1 < ring.size (); ++i) {
            auto k = makeKey (ring[i], ring[i + 1], tol);
            counter[k] += 1;
         }
      };
      addEdges (poly.outer);
      for (auto &h : poly.holes) {
         addEdges (h);
      }
   }

   // rebuild polygons skipping edges that appear twice (shared lines)
   for (auto &poly : polys) {
      Polygon clean = poly;
      auto cleanRing = [&] (std::vector<Point> &ring) {
         std::vector<Point> newRing;
         for (size_t i = 0; i + 1 < ring.size (); ++i) {
            auto k = makeKey (ring[i], ring[i + 1], tol);
            if (counter[k] <= 1) {
               newRing.push_back (ring[i]);
            }
         }
         if (!newRing.empty ()) {
            newRing.push_back (newRing.front ());
         }
         ring.swap (newRing);
      };
      cleanRing (clean.outer);
      for (auto &h : clean.holes) {
         cleanRing (h);
      }
      out.push_back (std::move (clean));
   }

   return out;
}

} // namespace nestalis