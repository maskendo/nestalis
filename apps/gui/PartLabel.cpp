#include "PartLabel.hpp"

#include "nestalis/Config.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

using namespace nestalis;

namespace
{
using P = std::pair<double, double>;

double segmentDistance (const P &p, const P &a, const P &b)
{
   const double dx = b.first - a.first, dy = b.second - a.second;
   const double len = dx * dx + dy * dy;
   double t = len > 0.0 ? ((p.first - a.first) * dx + (p.second - a.second) * dy) / len : 0.0;
   t = std::clamp (t, 0.0, 1.0);
   return std::hypot (p.first - (a.first + t * dx), p.second - (a.second + t * dy));
}

/// Signed distance: positive inside the material (inside the outline, outside the holes).
double signedDistance (const P &p, const std::vector<std::vector<P>> &rings)
{
   bool in = false;
   double d = std::numeric_limits<double>::max ();
   for (const auto &r : rings) {
      for (size_t i = 0, j = r.size () - 1; i < r.size (); j = i++) {
         if ((r[i].second > p.second) != (r[j].second > p.second)
             && p.first < (r[j].first - r[i].first) * (p.second - r[i].second) / (r[j].second - r[i].second) + r[i].first) {
            in = !in;
         }
         d = std::min (d, segmentDistance (p, r[i], r[j]));
      }
   }
   return in ? d : -d;
}
} // namespace

namespace PartLabel
{

LabelSpot spot (const Polygon &shape)
{
   std::vector<std::vector<P>> rings;
   auto add = [&] (const Ring &ring) {
      std::vector<P> r;
      for (const Point &p : ring) {
         r.emplace_back (p.x * Config::invSCALE (), p.y * Config::invSCALE ());
      }
      if (r.size () > 1 && r.front () == r.back ()) {
         r.pop_back ();
      }
      if (r.size () >= 3) {
         rings.push_back (std::move (r));
      }
   };
   add (shape.outer);
   for (const Ring &h : shape.holes) {
      add (h);
   }
   if (rings.empty ()) {
      return {};
   }
   double minX = rings[0][0].first, maxX = minX, minY = rings[0][0].second, maxY = minY;
   for (const P &p : rings[0]) {
      minX = std::min (minX, p.first);
      maxX = std::max (maxX, p.first);
      minY = std::min (minY, p.second);
      maxY = std::max (maxY, p.second);
   }
   // Coarse grid, then finer grids around the best point.
   P best {(minX + maxX) / 2, (minY + maxY) / 2};
   double bestD = signedDistance (best, rings);
   double w = maxX - minX, h = maxY - minY;
   P c = best;
   for (int level = 0; level < 4; ++level) {
      const int n = level == 0 ? 16 : 8;
      for (int i = 0; i <= n; ++i) {
         for (int j = 0; j <= n; ++j) {
            const P p {c.first - w / 2 + w * i / n, c.second - h / 2 + h * j / n};
            const double d = signedDistance (p, rings);
            if (d > bestD) {
               bestD = d;
               best = p;
            }
         }
      }
      c = best;
      w /= 4.0;
      h /= 4.0;
   }
   return LabelSpot {QPointF (best.first, best.second), std::max (0.0, bestD)};
}

double fitHeight (const LabelSpot &spot, const QString &text, double minHeight)
{
   if (spot.radius <= 0.0 || text.isEmpty ()) {
      return 0.0;
   }
   // A text line is about 0.6 of its height wide per character: it must fit in the circle.
   const double chars = std::max (1, static_cast<int> (text.size ()));
   const double byWidth = 2.0 * spot.radius * 0.85 / (0.6 * chars);
   const double byHeight = spot.radius * 0.9;
   const double height = std::min ({byWidth, byHeight, 14.0});
   return height >= minHeight ? height : 0.0;
}

} // namespace PartLabel
