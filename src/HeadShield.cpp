#include "nestalis/HeadShield.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <queue>

namespace nestalis
{
namespace
{
constexpr double kPi = 3.14159265358979323846;

double cross (const CutPoint &o, const CutPoint &a, const CutPoint &b)
{
   return (a.x - o.x) * (b.y - o.y) - (a.y - o.y) * (b.x - o.x);
}

/// Convex hull, anticlockwise in x-right/y-up terms (Andrew's monotone chain).
std::vector<CutPoint> hull (std::vector<CutPoint> pts)
{
   std::sort (pts.begin (), pts.end (), [] (const CutPoint &a, const CutPoint &b) { return a.x < b.x || (a.x == b.x && a.y < b.y); });
   pts.erase (std::unique (pts.begin (), pts.end (), [] (const CutPoint &a, const CutPoint &b) { return a.x == b.x && a.y == b.y; }), pts.end ());
   if (pts.size () < 3) {
      return pts;
   }
   std::vector<CutPoint> h (2 * pts.size ());
   size_t k = 0;
   for (const CutPoint &p : pts) {
      while (k >= 2 && cross (h[k - 2], h[k - 1], p) <= 0) {
         --k;
      }
      h[k++] = p;
   }
   for (size_t i = pts.size () - 1, t = k + 1; i-- > 0;) {
      while (k >= t && cross (h[k - 2], h[k - 1], pts[i]) <= 0) {
         --k;
      }
      h[k++] = pts[i];
   }
   h.resize (k - 1);
   return h;
}

/// Inside a convex anticlockwise polygon, at least @p margin from every side.
bool insideConvex (const std::vector<CutPoint> &poly, const CutPoint &p, double margin)
{
   if (poly.size () < 3) {
      return false;
   }
   for (size_t i = 0; i < poly.size (); ++i) {
      const CutPoint &a = poly[i], &b = poly[(i + 1) % poly.size ()];
      const double len = std::hypot (b.x - a.x, b.y - a.y);
      if (len <= 0.0) {
         continue;
      }
      if (cross (a, b, p) / len < margin) {
         return false;
      }
   }
   return true;
}

/// Area and centroid of the material: the first ring less the others.
CutPoint centroid (const std::vector<std::vector<CutPoint>> &rings, double *areaOut)
{
   double area = 0.0, cx = 0.0, cy = 0.0;
   for (size_t r = 0; r < rings.size (); ++r) {
      const auto &ring = rings[r];
      double a = 0.0, x = 0.0, y = 0.0;
      for (size_t i = 0, j = ring.size () - 1; i < ring.size (); j = i++) {
         const double f = ring[j].x * ring[i].y - ring[i].x * ring[j].y;
         a += f;
         x += (ring[j].x + ring[i].x) * f;
         y += (ring[j].y + ring[i].y) * f;
      }
      if (std::fabs (a) < 1e-12) {
         continue;
      }
      // Whichever way it goes round: the outline adds, the holes take away.
      const double sign = r == 0 ? 1.0 : -1.0;
      const double absA = std::fabs (a) / 2.0;
      area += sign * absA;
      cx += sign * absA * (x / (3.0 * a));
      cy += sign * absA * (y / (3.0 * a));
   }
   if (areaOut) {
      *areaOut = area;
   }
   return area > 1e-12 ? CutPoint {cx / area, cy / area} : CutPoint {};
}
} // namespace

TipCheck tipRisk (const std::vector<std::vector<CutPoint>> &input, double pitch, bool slatsAlongX, int samples, double margin)
{
   TipCheck out;
   if (input.empty () || input.front ().size () < 3 || pitch <= 0.0 || samples <= 0) {
      return out;
   }
   // Work with the slats as vertical lines: x = offset + k·pitch.
   std::vector<std::vector<CutPoint>> rings = input;
   if (slatsAlongX) {
      for (auto &r : rings) {
         for (CutPoint &p : r) {
            std::swap (p.x, p.y);
         }
      }
   }
   double area = 0.0;
   const CutPoint g = centroid (rings, &area);
   if (area <= 0.0) {
      return out;
   }
   double x0 = std::numeric_limits<double>::max (), x1 = std::numeric_limits<double>::lowest ();
   for (const CutPoint &p : rings.front ()) {
      x0 = std::min (x0, p.x);
      x1 = std::max (x1, p.x);
   }
   int tips = 0, drops = 0;
   std::vector<double> ys;
   std::vector<CutPoint> contacts;
   for (int s = 0; s < samples; ++s) {
      const double offset = pitch * (s + 0.5) / samples;
      contacts.clear ();
      for (double k = std::ceil ((x0 - offset) / pitch); offset + k * pitch <= x1; k += 1.0) {
         const double x = offset + k * pitch;
         ys.clear ();
         for (const auto &r : rings) {
            for (size_t i = 0, j = r.size () - 1; i < r.size (); j = i++) {
               const CutPoint &a = r[j], &b = r[i];
               if ((a.x <= x) != (b.x <= x)) {
                  ys.push_back (a.y + (x - a.x) * (b.y - a.y) / (b.x - a.x));
               }
            }
         }
         std::sort (ys.begin (), ys.end ());
         // Even-odd: the material is between the 1st and 2nd crossing, the 3rd and 4th...
         for (size_t i = 0; i + 1 < ys.size (); i += 2) {
            contacts.push_back (CutPoint {x, ys[i]});
            contacts.push_back (CutPoint {x, ys[i + 1]});
         }
      }
      if (contacts.empty ()) {
         ++drops;
         continue;
      }
      const std::vector<CutPoint> support = hull (contacts);
      if (support.size () < 3 || !insideConvex (support, g, margin)) {
         ++tips; // on one slat (a seesaw), or the centre of mass beyond the supports
      }
   }
   out.tip = static_cast<double> (tips) / samples;
   out.drop = static_cast<double> (drops) / samples;
   return out;
}

// ------------------------------------------------------------------------ travel round them

void TravelShield::add (const std::vector<CutPoint> &outline)
{
   if (outline.empty ()) {
      return;
   }
   // Sixteen tangents: for each direction, the farthest point of the piece.
   const int sides = 16;
   std::vector<CutPoint> dir (sides);
   std::vector<double> reach (sides);
   for (int i = 0; i < sides; ++i) {
      const double a = 2.0 * kPi * i / sides;
      dir[i] = CutPoint {std::cos (a), std::sin (a)};
      double h = std::numeric_limits<double>::lowest ();
      for (const CutPoint &p : outline) {
         h = std::max (h, p.x * dir[i].x + p.y * dir[i].y);
      }
      reach[i] = h;
   }
   std::vector<CutPoint> poly;
   for (int i = 0; i < sides; ++i) {
      // Where tangent i meets tangent i + 1.
      const CutPoint &u = dir[i], &v = dir[(i + 1) % sides];
      const double det = u.x * v.y - u.y * v.x;
      const double hu = reach[i], hv = reach[(i + 1) % sides];
      poly.push_back (CutPoint {(hu * v.y - hv * u.y) / det, (u.x * hv - v.x * hu) / det});
   }
   addCore (poly);
}

void TravelShield::addCore (const std::vector<CutPoint> &input)
{
   std::vector<CutPoint> core = hull (input);
   if (core.size () < 3) {
      return;
   }
   // The clearance round it: every side pushed out, the corners where the sides meet again.
   const size_t m = core.size ();
   std::vector<CutPoint> normal (m);
   std::vector<double> reach (m);
   for (size_t i = 0; i < m; ++i) {
      const CutPoint &p = core[i], &q = core[(i + 1) % m];
      const double l = std::hypot (q.x - p.x, q.y - p.y);
      normal[i] = l > 0.0 ? CutPoint {(q.y - p.y) / l, -(q.x - p.x) / l} : CutPoint {0.0, 0.0};
      reach[i] = normal[i].x * p.x + normal[i].y * p.y + clearance_;
   }
   std::vector<CutPoint> wrapped;
   for (size_t i = 0; i < m; ++i) {
      const CutPoint &u = normal[(i + m - 1) % m], &v = normal[i];
      const double det = u.x * v.y - u.y * v.x;
      if (std::fabs (det) < 1e-9) {
         wrapped.push_back (CutPoint {core[i].x + v.x * clearance_, core[i].y + v.y * clearance_});
         continue;
      }
      const double hu = reach[(i + m - 1) % m], hv = reach[i];
      wrapped.push_back (CutPoint {(hu * v.y - hv * u.y) / det, (u.x * hv - v.x * hu) / det});
   }
   Box b {std::numeric_limits<double>::max (), std::numeric_limits<double>::max (), std::numeric_limits<double>::lowest (),
          std::numeric_limits<double>::lowest ()};
   for (const CutPoint &p : wrapped) {
      b.x0 = std::min (b.x0, p.x);
      b.y0 = std::min (b.y0, p.y);
      b.x1 = std::max (b.x1, p.x);
      b.y1 = std::max (b.y1, p.y);
   }
   const size_t index = cores_.size ();
   cores_.push_back (std::move (core));
   wrapped_.push_back (hull (wrapped));
   boxes_.push_back (b);
   stamp_.push_back (0);
   for (long long cx = static_cast<long long> (std::floor (b.x0 / kCell)); cx <= static_cast<long long> (std::floor (b.x1 / kCell)); ++cx) {
      for (long long cy = static_cast<long long> (std::floor (b.y0 / kCell)); cy <= static_cast<long long> (std::floor (b.y1 / kCell)); ++cy) {
         grid_[(cx << 32) ^ (cy & 0xffffffffLL)].push_back (index);
      }
   }
}

void TravelShield::near (const CutPoint &a, const CutPoint &b, std::vector<size_t> &out) const
{
   out.clear ();
   ++query_;
   const double len = std::hypot (b.x - a.x, b.y - a.y);
   const int steps = std::max (1, static_cast<int> (std::ceil (len / (0.5 * kCell))));
   for (int s = 0; s <= steps; ++s) {
      const double t = static_cast<double> (s) / steps;
      const long long cx = static_cast<long long> (std::floor ((a.x + (b.x - a.x) * t) / kCell));
      const long long cy = static_cast<long long> (std::floor ((a.y + (b.y - a.y) * t) / kCell));
      for (long long dx = -1; dx <= 1; ++dx) {
         for (long long dy = -1; dy <= 1; ++dy) {
            const auto it = grid_.find (((cx + dx) << 32) ^ ((cy + dy) & 0xffffffffLL));
            if (it == grid_.end ()) {
               continue;
            }
            for (size_t k : it->second) {
               if (stamp_[k] != query_) {
                  stamp_[k] = query_;
                  out.push_back (k);
               }
            }
         }
      }
   }
}

bool TravelShield::crosses (const CutPoint &a, const CutPoint &b, const std::vector<char> &mode) const
{
   const double bx0 = std::min (a.x, b.x), bx1 = std::max (a.x, b.x), by0 = std::min (a.y, b.y), by1 = std::max (a.y, b.y);
   const CutPoint d {b.x - a.x, b.y - a.y};
   const double len = std::hypot (d.x, d.y);
   thread_local std::vector<size_t> candidates;
   near (a, b, candidates);
   for (size_t k : candidates) {
      if (mode[k] == 2) {
         continue;
      }
      const Box &box = boxes_[k];
      if (box.x0 > bx1 || box.x1 < bx0 || box.y0 > by1 || box.y1 < by0) {
         continue;
      }
      // Cyrus-Beck: the part of a-b inside every side's half-plane (touching a side is fine).
      const auto &poly = shape (k, mode[k]);
      double tIn = 0.0, tOut = 1.0;
      bool outside = false;
      for (size_t i = 0; i < poly.size () && !outside; ++i) {
         const CutPoint &p = poly[i], &q = poly[(i + 1) % poly.size ()];
         // Outward normal of an anticlockwise side: (dy, -dx).
         const CutPoint n {q.y - p.y, -(q.x - p.x)};
         const double nl = std::hypot (n.x, n.y);
         if (nl <= 0.0) {
            continue;
         }
         const double num = (n.x * (a.x - p.x) + n.y * (a.y - p.y)) / nl; // > 0: a outside this side
         const double den = (n.x * d.x + n.y * d.y) / nl;
         if (std::fabs (den) < 1e-12) {
            outside = num > -1e-6;
            continue;
         }
         const double t = -num / den;
         if (den < 0) {
            tIn = std::max (tIn, t);
         } else {
            tOut = std::min (tOut, t);
         }
      }
      if (!outside && (tOut - tIn) * len > 1e-4) {
         return true;
      }
   }
   return false;
}

std::vector<CutPoint> TravelShield::route (const CutPoint &a, const CutPoint &b, bool *blocked) const
{
   if (blocked) {
      *blocked = false;
   }
   const size_t m = cores_.size ();
   if (m == 0) {
      return {};
   }
   std::vector<char> mode (m, 0);
   std::vector<size_t> ends;
   for (const CutPoint &p : {a, b}) {
      near (p, p, ends);
      for (size_t k : ends) {
         if (insideConvex (cores_[k], p, 1e-6)) {
            mode[k] = 2; // over it already: nothing to keep off
         } else if (mode[k] == 0 && insideConvex (wrapped_[k], p, 1e-6)) {
            mode[k] = 1; // next to it: keep off the piece itself
         }
      }
   }
   if (!crosses (a, b, mode)) {
      return {};
   }
   std::vector<CutPoint> way = search (a, b, mode);
   if (way.empty ()) {
      // Pieces so close that their clearances close every gap: through the gaps between them.
      for (char &c : mode) {
         c = c == 2 ? 2 : 1;
      }
      if (!crosses (a, b, mode)) {
         return {};
      }
      way = search (a, b, mode);
   }
   if (way.empty () && blocked) {
      *blocked = true;
   }
   return way;
}

std::vector<CutPoint> TravelShield::search (const CutPoint &a, const CutPoint &b, const std::vector<char> &mode) const
{
   const size_t m = cores_.size ();
   const double straight = std::hypot (b.x - a.x, b.y - a.y);
   auto segDist = [&] (const CutPoint &p) {
      const double dx = b.x - a.x, dy = b.y - a.y, l2 = dx * dx + dy * dy;
      double t = l2 > 0.0 ? ((p.x - a.x) * dx + (p.y - a.y) * dy) / l2 : 0.0;
      t = std::clamp (t, 0.0, 1.0);
      return std::hypot (p.x - a.x - t * dx, p.y - a.y - t * dy);
   };
   std::vector<size_t> close;
   // The corners of the pieces in a corridor along the move, wider if that is not enough.
   for (double reach : {30.0, 120.0, std::max (400.0, straight), std::numeric_limits<double>::max ()}) {
      std::vector<CutPoint> nodes {a, b};
      for (size_t k = 0; k < m && nodes.size () < 6000; ++k) {
         if (mode[k] == 2) {
            continue;
         }
         const Box &box = boxes_[k];
         const CutPoint centre {(box.x0 + box.x1) / 2.0, (box.y0 + box.y1) / 2.0};
         const double radius = 0.5 * std::hypot (box.x1 - box.x0, box.y1 - box.y0);
         if (segDist (centre) > reach + radius) {
            continue;
         }
         const auto &poly = shape (k, mode[k]);
         CutPoint c {0.0, 0.0};
         for (const CutPoint &p : poly) {
            c.x += p.x / poly.size ();
            c.y += p.y / poly.size ();
         }
         for (const CutPoint &p : poly) {
            // A hair outside the corner, so the way does not graze it.
            const double dx = p.x - c.x, dy = p.y - c.y, dl = std::hypot (dx, dy);
            const CutPoint q = dl > 0.0 ? CutPoint {p.x + dx / dl * 0.05, p.y + dy / dl * 0.05} : p;
            bool free = true;
            near (q, q, close);
            for (size_t o : close) {
               if (mode[o] != 2 && o != k && insideConvex (shape (o, mode[o]), q, 0.0)) {
                  free = false;
                  break;
               }
            }
            if (free) {
               nodes.push_back (q);
            }
         }
      }
      // A* over short edges only (a field of pieces blocks the long ones anyway): the nodes in a
      // grid, each joined to those within kLink of it, and always tried straight to b.
      const size_t n = nodes.size ();
      const double kLink = 160.0;
      std::unordered_map<long long, std::vector<size_t>> cells;
      auto key = [] (long long x, long long y) { return (x << 32) ^ (y & 0xffffffffLL); };
      for (size_t i = 2; i < n; ++i) {
         cells[key (static_cast<long long> (std::floor (nodes[i].x / kLink)), static_cast<long long> (std::floor (nodes[i].y / kLink)))].push_back (i);
      }
      std::vector<double> g (n, std::numeric_limits<double>::max ());
      std::vector<size_t> from (n, n);
      std::vector<char> closed (n, 0);
      using Item = std::pair<double, size_t>;
      std::priority_queue<Item, std::vector<Item>, std::greater<Item>> open;
      auto h = [&] (size_t i) { return std::hypot (nodes[i].x - b.x, nodes[i].y - b.y); };
      g[0] = 0.0;
      open.push ({h (0), 0});
      std::vector<size_t> around;
      while (!open.empty ()) {
         const size_t u = open.top ().second;
         open.pop ();
         if (closed[u]) {
            continue;
         }
         closed[u] = 1;
         if (u == 1) {
            break;
         }
         around.assign (1, 1); // b
         const long long cx = static_cast<long long> (std::floor (nodes[u].x / kLink)), cy = static_cast<long long> (std::floor (nodes[u].y / kLink));
         for (long long dx = -1; dx <= 1; ++dx) {
            for (long long dy = -1; dy <= 1; ++dy) {
               const auto it = cells.find (key (cx + dx, cy + dy));
               if (it != cells.end ()) {
                  around.insert (around.end (), it->second.begin (), it->second.end ());
               }
            }
         }
         for (size_t v : around) {
            if (closed[v] || v == u) {
               continue;
            }
            const double w = std::hypot (nodes[v].x - nodes[u].x, nodes[v].y - nodes[u].y);
            if (g[u] + w >= g[v] || crosses (nodes[u], nodes[v], mode)) {
               continue;
            }
            g[v] = g[u] + w;
            from[v] = u;
            open.push ({g[v] + h (v), v});
         }
      }
      if (closed[1]) {
         std::vector<CutPoint> chain {b};
         for (size_t v = from[1]; v < n; v = from[v]) {
            chain.push_back (nodes[v]);
            if (v == 0) {
               break;
            }
         }
         std::reverse (chain.begin (), chain.end ()); // a ... b
         // Pull the string: from each corner, straight to the farthest one in sight.
         std::vector<CutPoint> way;
         size_t i = 0;
         while (i + 1 < chain.size ()) {
            size_t j = chain.size () - 1;
            while (j > i + 1 && crosses (chain[i], chain[j], mode)) {
               --j;
            }
            if (j + 1 < chain.size ()) {
               way.push_back (chain[j]);
            }
            i = j;
         }
         return way;
      }
      if (reach == std::numeric_limits<double>::max ()) {
         break;
      }
   }
   return {};
}
} // namespace nestalis
