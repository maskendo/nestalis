#include "nestalis/PartCheck.hpp"
#include "nestalis/Config.hpp"
#include "nestalis/Geometry.hpp"
#include "nestalis/SheetMetal.hpp"

#include "clipper2/clipper.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace nestalis
{
namespace
{
using Clipper2Lib::Path64;
using Clipper2Lib::Paths64;

const double kScale = static_cast<double> (Config::SCALE);

Path64 toPath (const Ring &ring)
{
   Path64 path;
   path.reserve (ring.size ());
   for (const Point &p : ring) {
      if (path.empty () || path.back ().x != p.x || path.back ().y != p.y) {
         path.emplace_back (p.x, p.y);
      }
   }
   if (path.size () > 1 && path.front () == path.back ()) {
      path.pop_back ();
   }
   return path;
}

Ring toRing (const Path64 &path)
{
   Ring ring;
   ring.reserve (path.size () + 1);
   for (const auto &p : path) {
      ring.push_back (Point {p.x, p.y});
   }
   if (!ring.empty ()) {
      ring.push_back (ring.front ());
   }
   return ring;
}

Paths64 grow (const Paths64 &paths, double delta)
{
   if (paths.empty ()) {
      return {};
   }
   return Clipper2Lib::InflatePaths (paths, delta, Clipper2Lib::JoinType::Round, Clipper2Lib::EndType::Polygon, 2.0, 0.005 * kScale);
}

/// Length of a closed path (internal units).
double perimeterOf (const Path64 &path)
{
   double l = 0.0;
   for (size_t i = 0; i < path.size (); ++i) {
      const auto &a = path[i], &b = path[(i + 1) % path.size ()];
      l += std::hypot (static_cast<double> (b.x - a.x), static_cast<double> (b.y - a.y));
   }
   return l;
}

double pointToSegment (double px, double py, const Clipper2Lib::Point64 &a, const Clipper2Lib::Point64 &b)
{
   const double dx = static_cast<double> (b.x - a.x), dy = static_cast<double> (b.y - a.y), l2 = dx * dx + dy * dy;
   double t = l2 > 0.0 ? ((px - a.x) * dx + (py - a.y) * dy) / l2 : 0.0;
   t = std::clamp (t, 0.0, 1.0);
   return std::hypot (px - a.x - t * dx, py - a.y - t * dy);
}

/**
 * What rounding with a circle of radius @p r takes away from @p region (opening), or adds to
 * it (closing), keeping only what is really narrow:
 *  - big enough (a square corner alone gives 0.21 r²) and of some width (not a hair-thin sliver
 *    left by the arcs of the rounding);
 *  - and narrow between two edges: it touches two different contours of @p boundary (a web
 *    between a hole and the edge), or two separate stretches of one (a neck), or it is long
 *    (a slot, a notch, a spike). A plain corner, even an acute one, is none of these.
 */
std::vector<Ring> narrowPlaces (const Paths64 &region, const Paths64 &boundary, double r, bool closing)
{
   std::vector<Ring> places;
   if (region.empty () || r <= 0.0) {
      return places;
   }
   const Paths64 rounded = closing ? grow (grow (region, r), -r) : grow (grow (region, -r), r);
   const Paths64 change = closing ? Clipper2Lib::Difference (rounded, region, Clipper2Lib::FillRule::NonZero)
                                  : Clipper2Lib::Difference (region, rounded, Clipper2Lib::FillRule::NonZero);
   const double tol = std::max (0.002 * kScale, 0.05 * r); // touching a contour
   for (const Path64 &piece : change) {
      const double area = std::abs (Clipper2Lib::Area (piece));
      const double perimeter = perimeterOf (piece);
      if (area <= 0.75 * r * r || perimeter <= 0.0 || 2.0 * area / perimeter < 0.25 * r) {
         continue;
      }
      // Which stretches of which contours it lies along.
      const Clipper2Lib::Rect64 box = Clipper2Lib::GetBounds (piece);
      int contours = 0, runs = 0;
      for (const Path64 &ring : boundary) {
         const size_t n = ring.size ();
         std::vector<char> touched (n, 0);
         bool any = false;
         for (size_t i = 0; i < n; ++i) {
            const auto &a = ring[i], &b = ring[(i + 1) % n];
            if (std::max (a.x, b.x) < box.left - tol || std::min (a.x, b.x) > box.right + tol || std::max (a.y, b.y) < box.top - tol
                || std::min (a.y, b.y) > box.bottom + tol) {
               continue;
            }
            for (const auto &q : piece) {
               if (pointToSegment (static_cast<double> (q.x), static_cast<double> (q.y), a, b) < tol) {
                  touched[i] = 1;
                  any = true;
                  break;
               }
            }
         }
         if (!any) {
            continue;
         }
         ++contours;
         // Stretches: runs of touched sides, going round (a run may wrap past the start).
         int here = 0;
         for (size_t i = 0; i < n; ++i) {
            here += touched[i] && !touched[(i + n - 1) % n] ? 1 : 0;
         }
         runs += std::max (1, here);
      }
      const bool betweenTwo = contours >= 2 || runs >= 2;
      const bool longOne = perimeter > 12.0 * r;
      if (betweenTwo || longOne) {
         places.push_back (toRing (piece));
      }
   }
   return places;
}

double areaOf (const Paths64 &paths)
{
   double a = 0.0;
   for (const Path64 &p : paths) {
      a += Clipper2Lib::Area (p);
   }
   return std::abs (a);
}
} // namespace

std::vector<PartIssue> checkPart (const Part &part, const PartCheckParams &params)
{
   std::vector<PartIssue> issues;
   const Polygon &shape = part.shape;
   if (shape.outer.size () < 3) {
      return issues;
   }
   const Box box = Geometry::boundingBox (shape.outer);
   const double width = static_cast<double> (box.max_x - box.min_x) / kScale;
   const double height = static_cast<double> (box.max_y - box.min_y) / kScale;

   // ---- the sheet
   if (params.sheetWidth > 0.0 && params.sheetHeight > 0.0) {
      bool fits = false;
      const std::vector<double> turns = params.rotations.empty () ? std::vector<double> {0.0} : params.rotations;
      for (double deg : turns) {
         const Box b = Geometry::boundingBox (Geometry::rotatePoly (shape, deg).outer);
         const double w = static_cast<double> (b.max_x - b.min_x) / kScale, h = static_cast<double> (b.max_y - b.min_y) / kScale;
         if (w <= params.sheetWidth + 1e-6 && h <= params.sheetHeight + 1e-6) {
            fits = true;
            break;
         }
      }
      if (!fits) {
         PartIssue issue;
         issue.kind = PartIssue::TooBig;
         issue.severity = PartIssue::Error;
         issue.count = 1;
         issue.size = std::max (width, height);
         issues.push_back (std::move (issue));
      }
   }

   const Paths64 outer {toPath (shape.outer)};
   Paths64 holes;
   for (const Ring &h : shape.holes) {
      if (h.size () >= 3) {
         holes.push_back (toPath (h));
      }
   }
   const Paths64 material = holes.empty () ? Clipper2Lib::Union (outer, Clipper2Lib::FillRule::NonZero)
                                           : Clipper2Lib::Difference (outer, holes, Clipper2Lib::FillRule::NonZero);
   Paths64 boundary = outer;
   boundary.insert (boundary.end (), holes.begin (), holes.end ());

   // ---- thinner than the beam
   if (params.kerf > 0.0) {
      std::vector<Ring> places = narrowPlaces (material, boundary, 0.5 * params.kerf * kScale, false);
      if (!places.empty ()) {
         PartIssue issue;
         issue.kind = PartIssue::BelowKerf;
         issue.severity = PartIssue::Error;
         issue.count = static_cast<int> (places.size ());
         issue.size = params.kerf;
         issue.areas = std::move (places);
         issues.push_back (std::move (issue));
      }
   }

   const double r = 0.5 * params.thickness * kScale;
   if (r > 0.0) {
      // ---- holes: too small to cut, or with slots too narrow
      PartIssue small;
      small.kind = PartIssue::SmallHoles;
      small.severity = PartIssue::Warning;
      small.size = std::numeric_limits<double>::max ();
      PartIssue slots;
      slots.kind = PartIssue::NarrowSlots;
      slots.severity = PartIssue::Warning;
      slots.size = params.thickness;
      for (const Path64 &h : holes) {
         const Paths64 one {h};
         const double area = areaOf (one);
         if (area <= 0.0) {
            continue;
         }
         const Paths64 opened = grow (grow (one, -r), r);
         if (areaOf (opened) < 0.05 * area) {
            // Nothing of it is as wide as the material is thick.
            const Clipper2Lib::Rect64 b = Clipper2Lib::GetBounds (h);
            const double size = static_cast<double> (std::min (b.right - b.left, b.bottom - b.top)) / kScale;
            ++small.count;
            small.size = std::min (small.size, size);
            small.areas.push_back (toRing (h));
            if (params.kerf > 0.0 && size < params.kerf) {
               small.severity = PartIssue::Error;
            }
            continue;
         }
         for (Ring &place : narrowPlaces (one, one, r, false)) {
            ++slots.count;
            slots.areas.push_back (std::move (place));
         }
      }
      if (small.count > 0) {
         issues.push_back (std::move (small));
      }
      if (slots.count > 0) {
         issues.push_back (std::move (slots));
      }

      // ---- notches into the outline
      std::vector<Ring> notches = narrowPlaces (outer, outer, r, true);
      if (!notches.empty ()) {
         PartIssue issue;
         issue.kind = PartIssue::NarrowNotches;
         issue.severity = PartIssue::Warning;
         issue.count = static_cast<int> (notches.size ());
         issue.size = params.thickness;
         issue.areas = std::move (notches);
         issues.push_back (std::move (issue));
      }

      // ---- webs: between holes, between a hole and the edge, necks, sharp tips
      std::vector<Ring> webs = narrowPlaces (material, boundary, r, false);
      if (!webs.empty ()) {
         PartIssue issue;
         issue.kind = PartIssue::ThinWebs;
         issue.severity = PartIssue::Warning;
         issue.count = static_cast<int> (webs.size ());
         issue.size = params.thickness;
         issue.areas = std::move (webs);
         issues.push_back (std::move (issue));
      }
   }

   // ---- small enough to fall between the slats
   if (params.smallPart > 0.0 && std::max (width, height) < params.smallPart) {
      PartIssue issue;
      issue.kind = PartIssue::SmallPart;
      issue.severity = PartIssue::Info;
      issue.count = 1;
      issue.size = std::max (width, height);
      issues.push_back (std::move (issue));
   }

   // ---- the bends: what the press brake will find hard
   if (params.bends && !foldingLines (part).empty ()) {
      BendCheckParams bend;
      bend.bend.thickness = params.thickness;
      bend.bend.innerRadius = params.innerRadius;
      bend.bend.kFactor = params.kFactor;
      bend.press = params.usePress ? &params.press : nullptr;
      const std::vector<BendIssue> found = bendIssues (part, bend);
      const std::pair<BendIssue::Kind, PartIssue::Kind> kinds[] = {{BendIssue::BendsCross, PartIssue::BendsCross},
                                                                   {BendIssue::BendThroughHole, PartIssue::BendThroughHole},
                                                                   {BendIssue::HoleNearBend, PartIssue::HoleNearBend},
                                                                   {BendIssue::ShortFlange, PartIssue::ShortFlange},
                                                                   {BendIssue::TooLong, PartIssue::BendTooLong},
                                                                   {BendIssue::TooHeavy, PartIssue::BendTooHeavy}};
      for (const auto &[from, to] : kinds) {
         PartIssue issue;
         issue.kind = to;
         issue.severity = to == PartIssue::BendsCross ? PartIssue::Error : PartIssue::Warning;
         const bool most = to == PartIssue::BendTooLong || to == PartIssue::BendTooHeavy; // the worst is the biggest
         issue.size = most ? 0.0 : std::numeric_limits<double>::max ();
         if (to == PartIssue::BendTooLong || to == PartIssue::BendTooHeavy) {
            issue.severity = PartIssue::Error;
         }
         for (const BendIssue &b : found) {
            if (b.kind == from) {
               ++issue.count;
               issue.size = most ? std::max (issue.size, b.size) : std::min (issue.size, b.size);
               issue.areas.insert (issue.areas.end (), b.areas.begin (), b.areas.end ());
            }
         }
         if (issue.count > 0) {
            issues.push_back (std::move (issue));
         }
      }
   }

   std::stable_sort (issues.begin (), issues.end (), [] (const PartIssue &a, const PartIssue &b) { return a.severity > b.severity; });
   return issues;
}

int worstSeverity (const std::vector<PartIssue> &issues)
{
   int worst = -1;
   for (const PartIssue &i : issues) {
      worst = std::max (worst, static_cast<int> (i.severity));
   }
   return worst;
}
} // namespace nestalis
