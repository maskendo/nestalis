#include "nestalis/Outline.hpp"
#include "nestalis/Geometry.hpp"

#include <clipper2/clipper.h>

#include <algorithm>
#include <cmath>
#include <functional>

using namespace Clipper2Lib;

namespace nestalis
{
namespace
{
Path64 toPath (const Ring &ring)
{
   Path64 path;
   path.reserve (ring.size ());
   for (const Point &p : ring) {
      path.emplace_back (p.x, p.y);
   }
   return path;
}

Ring toRing (const Path64 &path)
{
   Ring ring;
   ring.reserve (path.size ());
   for (const Point64 &p : path) {
      ring.push_back (Point {p.x, p.y});
   }
   return ring;
}
} // namespace

std::vector<Polygon> Outline::regions (const std::vector<Ring> &rings, const OutlineOptions &options)
{
   Paths64 subject;
   subject.reserve (rings.size ());
   for (const Ring &r : rings) {
      if (r.size () >= 3) {
         subject.push_back (toPath (r));
      }
   }
   std::vector<Polygon> out;
   if (subject.empty ()) {
      return out;
   }
   Clipper64 clipper;
   clipper.AddSubject (subject);
   PolyTree64 tree;
   clipper.Execute (ClipType::Union, options.nonZero ? FillRule::NonZero : FillRule::EvenOdd, tree);

   auto clean = [&] (const Path64 &path) {
      Path64 smooth = path;
      for (int round = 0; round < options.smooth && smooth.size () >= 3; ++round) {
         Path64 next;
         next.reserve (smooth.size () * 2);
         for (size_t i = 0; i < smooth.size (); ++i) {
            const Point64 &a = smooth[i], &b = smooth[(i + 1) % smooth.size ()];
            const double len = std::hypot (static_cast<double> (b.x - a.x), static_cast<double> (b.y - a.y));
            if (len <= 0.0) {
               continue;
            }
            const double f = options.smoothReach > 0.0 ? std::min (0.25, options.smoothReach / len) : 0.25;
            next.emplace_back (static_cast<int64_t> (std::llround (a.x + (b.x - a.x) * f)), static_cast<int64_t> (std::llround (a.y + (b.y - a.y) * f)));
            next.emplace_back (static_cast<int64_t> (std::llround (b.x - (b.x - a.x) * f)), static_cast<int64_t> (std::llround (b.y - (b.y - a.y) * f)));
         }
         smooth = std::move (next);
      }
      Path64 p = smooth;
      if (options.simplify > 0.0 && p.size () > 3) {
         // Ramer-Douglas-Peucker keeps the points that stick out most, so corners and straight
         // edges stay where they are. Closed: split at the vertex furthest from the first one and
         // simplify both halves (from a point back to itself there is no line to measure from).
         size_t far = 0;
         double best = -1.0;
         for (size_t i = 1; i < p.size (); ++i) {
            const double d = std::hypot (static_cast<double> (p[i].x - p[0].x), static_cast<double> (p[i].y - p[0].y));
            if (d > best) {
               best = d;
               far = i;
            }
         }
         Path64 first (p.begin (), p.begin () + static_cast<std::ptrdiff_t> (far) + 1);
         Path64 second (p.begin () + static_cast<std::ptrdiff_t> (far), p.end ());
         second.push_back (p.front ());
         first = RamerDouglasPeucker (first, options.simplify);
         second = RamerDouglasPeucker (second, options.simplify);
         Path64 joined = first;
         if (second.size () > 2) {
            joined.insert (joined.end (), second.begin () + 1, second.end () - 1);
         }
         p = std::move (joined);
      }
      return p.size () >= 3 ? toRing (p) : Ring ();
   };
   std::function<void (const PolyPath64 &)> outer = [&] (const PolyPath64 &node) {
      Polygon poly;
      poly.outer = clean (node.Polygon ());
      for (size_t i = 0; i < node.Count (); ++i) {
         const PolyPath64 &hole = *node.Child (i);
         Ring ring = clean (hole.Polygon ());
         if (!ring.empty () && std::abs (static_cast<double> (Geometry::signedArea (ring))) >= options.minArea) {
            poly.holes.push_back (std::move (ring));
         }
         for (size_t j = 0; j < hole.Count (); ++j) {
            outer (*hole.Child (j)); // islands inside the hole
         }
      }
      if (!poly.outer.empty () && std::abs (static_cast<double> (Geometry::signedArea (poly.outer))) >= std::max (1.0, options.minArea)) {
         Geometry::normalize (poly);
         out.push_back (std::move (poly));
      }
   };
   for (size_t i = 0; i < tree.Count (); ++i) {
      outer (*tree.Child (i));
   }
   return out;
}

bool Outline::sameShape (const Polygon &a, const Polygon &b, i64 tolerance)
{
   const Box ba = Geometry::boundingBox (a.outer), bb = Geometry::boundingBox (b.outer);
   auto sameRing = [&] (const Ring &x, const Ring &y) {
      if (x.size () != y.size ()) {
         return false;
      }
      for (size_t i = 0; i < x.size (); ++i) {
         if (std::llabs ((x[i].x - ba.min_x) - (y[i].x - bb.min_x)) > tolerance || std::llabs ((x[i].y - ba.min_y) - (y[i].y - bb.min_y)) > tolerance) {
            return false;
         }
      }
      return true;
   };
   if (a.holes.size () != b.holes.size () || !sameRing (a.outer, b.outer)) {
      return false;
   }
   for (size_t i = 0; i < a.holes.size (); ++i) {
      if (!sameRing (a.holes[i], b.holes[i])) {
         return false;
      }
   }
   return true;
}

std::vector<Part> Outline::toParts (const std::vector<Polygon> &regions, const std::vector<std::string> &names, const std::string &base, i64 tolerance)
{
   std::vector<Part> parts;
   std::vector<std::string> wanted; // the name each part was asked for, before making it unique
   for (size_t i = 0; i < regions.size (); ++i) {
      if (regions[i].IsPolygonEmpty ()) {
         continue;
      }
      const std::string name = i < names.size () && !names[i].empty () ? names[i] : base;
      const Box box = Geometry::boundingBox (regions[i].outer);
      Polygon shape = Geometry::translatePoly (regions[i], -box.min_x, -box.min_y);
      Geometry::normalize (shape);
      bool merged = false;
      for (size_t k = 0; k < parts.size (); ++k) {
         if (wanted[k] == name && sameShape (parts[k].shape, shape, tolerance)) {
            ++parts[k].copies;
            merged = true;
            break;
         }
      }
      if (merged) {
         continue;
      }
      Part part;
      part.shape = std::move (shape);
      part.copies = 1;
      part.id = name;
      for (int n = 2; std::any_of (parts.begin (), parts.end (), [&] (const Part &p) { return p.id == part.id; }); ++n) {
         part.id = name + "_" + std::to_string (n);
      }
      wanted.push_back (name);
      parts.push_back (std::move (part));
   }
   return parts;
}
} // namespace nestalis
