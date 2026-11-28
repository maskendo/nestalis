#include "nestalis/ToolpathOrder.hpp"

#include <cmath>

namespace nestalis
{

static inline std::pair<double, double> centerID (const Polygon &p)
{
   double cx = 0, cy = 0;
   double A = 0;
   const auto &ring = p.outer;
   for (size_t i = 0; i + 1 < ring.size (); ++i) {
      double x1 = static_cast<double> (ring[i].x);
      double y1 = static_cast<double> (ring[i].y);
      double x2 = static_cast<double> (ring[i + 1].x);
      double y2 = static_cast<double> (ring[i + 1].y);
      double a = x1 * y2 - x2 * y1;
      A += a;
      cx += (x1 + x2) * a;
      cy += (y1 + y2) * a;
   }
   if (std::fabs (A) < 1e-9) {
      return {0, 0};
   }
   A *= 0.5;
   cx /= (6 * A);
   cy /= (6 * A);
   return {cx, cy};
}

std::vector<Polygon> ToolpathOrder::orderLoops (const std::vector<Polygon> &polys)
{
   if (polys.empty ()) {
      return {};
   }

   std::vector<std::pair<double, double>> centers;
   centers.reserve (polys.size ());
   for (auto &p : polys) {
      centers.push_back (centerID (p));
   }

   std::vector<bool> used (polys.size (), false);
   std::vector<Polygon> ordered;
   ordered.reserve (polys.size ());

   // Find polygon with smallest X center (leftmost start) ---
   size_t current = 0;
   double minX = std::numeric_limits<double>::max ();
   for (size_t i = 0; i < centers.size (); ++i) {
      if (centers[i].first < minX) {
         minX = centers[i].first;
         current = i;
      }
   }

   ordered.push_back (polys[current]);
   used[current] = true;

   for (size_t step = 1; step < polys.size (); ++step) {
      double bestDist = 1e100;
      size_t best = 0;
      for (size_t j = 0; j < polys.size (); ++j) {
         if (used[j]) {
            continue;
         }
         double dx = centers[j].first - centers[current].first;
         double dy = centers[j].second - centers[current].second;
         double d2 = dx * dx + dy * dy;
         if (d2 < bestDist) {
            bestDist = d2;
            best = j;
         }
      }
      used[best] = true;
      ordered.push_back (polys[best]);
      current = best;
   }

   return ordered;
}

} // namespace nestalis