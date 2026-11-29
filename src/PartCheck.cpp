#include "nestalis/PartCheck.hpp"
#include "nestalis/Config.hpp"
#include "nestalis/Geometry.hpp"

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

/// What rounding with a circle of radius @p r takes away from @p region (opening), or adds to
/// it (closing): the pieces bigger than a corner alone would give.
std::vector<Ring> narrowPlaces (const Paths64 &region, double r, bool closing)
{
   std::vector<Ring> places;
   if (region.empty () || r <= 0.0) {
      return places;
   }
   const Paths64 rounded = closing ? grow (grow (region, r), -r) : grow (grow (region, -r), r);
   const Paths64 change = closing ? Clipper2Lib::Difference (rounded, region, Clipper2Lib::FillRule::NonZero)
                                  : Clipper2Lib::Difference (region, rounded, Clipper2Lib::FillRule::NonZero);
   // A square corner gives 0.21 r², a 60° one 0.69 r²; a sharper tip, or anything narrow, more.
   const double least = 0.75 * r * r;
   for (const Path64 &piece : change) {
      if (std::abs (Clipper2Lib::Area (piece)) > least) {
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

   // ---- thinner than the beam
   if (params.kerf > 0.0) {
      std::vector<Ring> places = narrowPlaces (material, 0.5 * params.kerf * kScale, false);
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
         for (Ring &place : narrowPlaces (one, r, false)) {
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
      std::vector<Ring> notches = narrowPlaces (outer, r, true);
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
      std::vector<Ring> webs = narrowPlaces (material, r, false);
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
