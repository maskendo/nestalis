#include "ManualLayout.hpp"

#include "nestalis/Config.hpp"
#include "nestalis/Geometry.hpp"
#include "nestalis/NfpEngine.hpp"
#include "nestalis/Placement.hpp"
#include "nestalis/RotationPolicy.hpp"

#include <algorithm>
#include <cmath>
#include <set>

using namespace nestalis;

namespace
{
bool boxesTouch (const Box &a, const Box &b)
{
   return a.min_x <= b.max_x && b.min_x <= a.max_x && a.min_y <= b.max_y && b.min_y <= a.max_y;
}

bool boxesOverlap (const Box &a, const Box &b)
{
   return a.min_x < b.max_x && b.min_x < a.max_x && a.min_y < b.max_y && b.min_y < a.max_y;
}

Box shifted (const Box &b, i64 dx, i64 dy)
{
   return Box {b.min_x + dx, b.min_y + dy, b.max_x + dx, b.max_y + dy};
}

Box grown (const Box &b, i64 d)
{
   return Box {b.min_x - d, b.min_y - d, b.max_x + d, b.max_y + d};
}

bool sameShape (const Part &a, const Part &b)
{
   return a.id == b.id && a.shape.outer == b.shape.outer && a.shape.holes == b.shape.holes;
}
} // namespace

void ManualLayout::reset (std::vector<Part> parts, Bin bin, i64 spacing, i64 margin, const Solution *start)
{
   parts_ = std::move (parts);
   requested_.clear ();
   for (const Part &p : parts_) {
      requested_.push_back (std::max (0, p.copies));
   }
   bin_ = std::move (bin);
   spacing_ = std::max<i64> (0, spacing);
   margin_ = std::max<i64> (0, margin);
   items_.clear ();
   sheets_ = 1;
   shapes_.clear ();
   nfps_.clear ();
   zoneNfps_.clear ();
   if (start) {
      for (const SolutionItem &item : start->placements) {
         if (item.partIndex >= 0 && item.partIndex < static_cast<int> (parts_.size ())) {
            items_.push_back (item);
         }
      }
      sheets_ = std::max (1, start->binsUsed);
   }
}

int ManualLayout::indexOf (const Part &part) const
{
   for (size_t i = 0; i < parts_.size (); ++i) {
      if (sameShape (parts_[i], part)) {
         return static_cast<int> (i);
      }
   }
   return -1;
}

void ManualLayout::setBin (Bin bin)
{
   bin_ = std::move (bin);
   zoneNfps_.clear ();
}

void ManualLayout::setMargin (i64 margin)
{
   margin_ = std::max<i64> (0, margin);
   zoneNfps_.clear ();
}

std::vector<Polygon> ManualLayout::zones () const
{
   std::vector<Polygon> out;
   for (const Ring &h : bin_.boundary.holes) {
      Polygon z;
      z.outer = h;
      Geometry::normalize (z);
      out.push_back (std::move (z));
   }
   return out;
}

const std::vector<Polygon> &ManualLayout::zoneNfp (int part, double degrees) const
{
   const auto key = std::make_pair (part, degreeKey (degrees));
   auto it = zoneNfps_.find (key);
   if (it == zoneNfps_.end ()) {
      std::vector<Polygon> all;
      for (const Polygon &z : zones ()) {
         for (Polygon &p : NfpEngine::outerNfp (shape (part, degrees), z, margin_)) {
            all.push_back (std::move (p));
         }
      }
      it = zoneNfps_.emplace (key, std::move (all)).first;
   }
   return it->second;
}

void ManualLayout::setSpacing (i64 spacing)
{
   spacing = std::max<i64> (0, spacing);
   if (spacing != spacing_) {
      spacing_ = spacing;
      nfps_.clear (); // the no-fit polygons include the spacing
   }
}

int ManualLayout::ensurePart (const Part &part)
{
   for (size_t i = 0; i < parts_.size (); ++i) {
      if (sameShape (parts_[i], part)) {
         return static_cast<int> (i);
      }
   }
   parts_.push_back (part);
   requested_.push_back (0); // placed by hand: nothing was asked for
   return static_cast<int> (parts_.size ()) - 1;
}

void ManualLayout::setPartRotations (const std::string &id, const std::vector<double> &angles)
{
   for (Part &p : parts_) {
      if (p.id == id) {
         p.rotations = angles;
      }
   }
}

void ManualLayout::setPartFiller (const std::string &id, bool filler)
{
   for (Part &p : parts_) {
      if (p.id == id) {
         p.filler = filler;
      }
   }
}

void ManualLayout::setPartUrgent (const std::string &id, bool urgent)
{
   for (Part &p : parts_) {
      if (p.id == id) {
         p.urgent = urgent;
      }
   }
}

int ManualLayout::requestedTotal () const
{
   int total = 0;
   for (size_t p = 0; p < requested_.size (); ++p) {
      if (!parts_[p].filler) { // fillers are "as many as fit", not asked for
         total += requested_[p];
      }
   }
   return total;
}

void ManualLayout::addSheet ()
{
   ++sheets_;
}

bool ManualLayout::removeLastSheet ()
{
   if (sheets_ <= 1 || countOnSheet (sheets_ - 1) > 0) {
      return false;
   }
   --sheets_;
   return true;
}

int ManualLayout::countOnSheet (int sheet) const
{
   return static_cast<int> (std::count_if (items_.begin (), items_.end (), [sheet] (const SolutionItem &it) { return it.binIndex == sheet; }));
}

int ManualLayout::addItem (int part, double degrees, int sheet, Point pos)
{
   SolutionItem item {};
   item.partIndex = part;
   item.binIndex = sheet;
   item.tx = pos.x;
   item.ty = pos.y;
   item.rotationIndex = 0;
   item.rotationDeg = RotationPolicy::normalize (degrees);
   item.copyIndex = 0;
   items_.push_back (item);
   sheets_ = std::max (sheets_, sheet + 1);
   return static_cast<int> (items_.size ()) - 1;
}

void ManualLayout::setItem (int index, double degrees, int sheet, Point pos)
{
   SolutionItem &item = items_.at (static_cast<size_t> (index));
   item.rotationDeg = RotationPolicy::normalize (degrees);
   item.binIndex = sheet;
   item.tx = pos.x;
   item.ty = pos.y;
   sheets_ = std::max (sheets_, sheet + 1);
}

void ManualLayout::removeItem (int index)
{
   if (index >= 0 && index < static_cast<int> (items_.size ())) {
      items_.erase (items_.begin () + index);
   }
}

long ManualLayout::degreeKey (double degrees)
{
   return std::lround (RotationPolicy::normalize (degrees) * 1000.0) % 360000;
}

const Polygon &ManualLayout::shape (int part, double degrees) const
{
   const auto key = std::make_pair (part, degreeKey (degrees));
   auto it = shapes_.find (key);
   if (it == shapes_.end ()) {
      it = shapes_.emplace (key, Geometry::rotatePoly (parts_.at (static_cast<size_t> (part)).shape, degrees)).first;
   }
   return it->second;
}

std::vector<Ring> ManualLayout::marks (int part, double degrees) const
{
   std::vector<Ring> out;
   if (part < 0 || part >= static_cast<int> (parts_.size ())) {
      return out;
   }
   for (const Ring &m : parts_[static_cast<size_t> (part)].marks) {
      Polygon p;
      p.outer = m;
      out.push_back (Geometry::rotatePoly (p, degrees).outer);
   }
   return out;
}

Box ManualLayout::bounds (int part, double degrees) const
{
   return Geometry::boundingBox (shape (part, degrees).outer);
}

Box ManualLayout::placedBounds (const SolutionItem &item) const
{
   return shifted (bounds (item.partIndex, item.rotationDeg), item.tx, item.ty);
}

Box ManualLayout::sheetBox () const
{
   return Geometry::boundingBox (bin_.boundary.outer);
}

Box ManualLayout::usableBox () const
{
   return grown (sheetBox (), -margin_);
}

const std::vector<Polygon> &ManualLayout::nfp (int moving, double movingDeg, int fixed, double fixedDeg) const
{
   const auto key = std::make_tuple (moving, degreeKey (movingDeg), fixed, degreeKey (fixedDeg));
   auto it = nfps_.find (key);
   if (it == nfps_.end ()) {
      it = nfps_.emplace (key, NfpEngine::outerNfp (shape (moving, movingDeg), shape (fixed, fixedDeg), spacing_)).first;
   }
   return it->second;
}

std::optional<Point> ManualLayout::resolve (int part, double degrees, int sheet, Point desired, int ignore) const
{
   if (sheet < 0 || sheet >= sheets_ || part < 0 || part >= static_cast<int> (parts_.size ())) {
      return std::nullopt;
   }
   const Box b = bounds (part, degrees);
   const auto fit = Placement::innerFitBox (b, usableBox ());
   if (!fit) {
      return std::nullopt;
   }

   std::vector<int> onSheet;
   for (int i = 0; i < static_cast<int> (items_.size ()); ++i) {
      if (i != ignore && items_[static_cast<size_t> (i)].binIndex == sheet) {
         onSheet.push_back (i);
      }
   }

   // Parts whose box comes within reach of the moving part placed at `at`.
   const auto near = [&] (const Point &at, i64 extra, std::set<int> &into) {
      const Box reach = grown (shifted (b, at.x, at.y), spacing_ + extra + 1);
      bool added = false;
      for (int i : onSheet) {
         if (boxesTouch (reach, placedBounds (items_[static_cast<size_t> (i)]))) {
            added |= into.insert (i).second;
         }
      }
      return added;
   };
   const auto solve = [&] (const std::set<int> &obstacles) {
      std::vector<Polygon> forbidden = zoneNfp (part, degrees); // the zones to keep free, always
      for (int i : obstacles) {
         const SolutionItem &q = items_[static_cast<size_t> (i)];
         for (const Polygon &p : nfp (part, degrees, q.partIndex, q.rotationDeg)) {
            forbidden.push_back (Geometry::translatePoly (p, q.tx, q.ty));
         }
      }
      return Placement::nearestFreePosition (*fit, forbidden, desired);
   };

   // Only the neighbours matter, but which ones depends on where the part ends up: solve with
   // the parts near the target, then check the parts near the answer, and repeat with them if
   // there are new ones. Each answer is the best one for a subset of the constraints, so the
   // first one that no new part invalidates is the best one overall.
   std::set<int> used;
   const i64 size = std::max (b.max_x - b.min_x, b.max_y - b.min_y);
   i64 extra = 0;
   for (int round = 0; round < 12; ++round) {
      near (desired, extra, used);
      const auto q = solve (used);
      if (!q) {
         if (used.size () == onSheet.size ()) {
            return std::nullopt;
         }
         extra = extra * 2 + size; // no room among these: look further away
         continue;
      }
      if (!near (*q, 0, used)) {
         return q;
      }
   }
   return solve (std::set<int> (onSheet.begin (), onSheet.end ()));
}

bool ManualLayout::turnAllowed (const Part &part, double degrees)
{
   if (part.rotations.empty ()) {
      return true;
   }
   const double n = RotationPolicy::normalize (degrees);
   return std::any_of (part.rotations.begin (), part.rotations.end (), [n] (double a) {
      const double d = std::fabs (RotationPolicy::normalize (a) - n);
      return std::min (d, 360.0 - d) < 1e-6;
   });
}

std::optional<std::pair<int, Point>> ManualLayout::autoPlace (int part, double degrees) const
{
   const auto fit = Placement::innerFitBox (bounds (part, degrees), usableBox ());
   if (!fit) {
      return std::nullopt;
   }
   for (int s = 0; s < sheets_; ++s) {
      if (const auto q = resolve (part, degrees, s, Point {fit->min_x, fit->min_y}, -1)) {
         return std::make_pair (s, *q);
      }
   }
   return std::nullopt;
}

int ManualLayout::fill (int part, int sheet, const std::vector<double> &degrees, int limit)
{
   if (part < 0 || part >= static_cast<int> (parts_.size ()) || sheet < 0 || sheet >= sheets_) {
      return 0;
   }
   int added = 0;
   while (added < limit) {
      std::optional<Point> best;
      double bestDegrees = 0.0;
      for (double d : degrees) {
         const auto fit = Placement::innerFitBox (bounds (part, d), usableBox ());
         if (!fit) {
            continue;
         }
         const auto q = resolve (part, d, sheet, Point {fit->min_x, fit->min_y}, -1);
         if (!q) {
            continue;
         }
         // Leftmost first (the sheet fills from one side and leaves the remnant whole), then topmost.
         const Box b = bounds (part, d);
         const i64 left = q->x + b.min_x, top = q->y + b.min_y;
         if (best) {
            const Box bb = bounds (part, bestDegrees);
            const i64 bestLeft = best->x + bb.min_x, bestTop = best->y + bb.min_y;
            if (left > bestLeft || (left == bestLeft && top >= bestTop)) {
               continue;
            }
         }
         best = q;
         bestDegrees = d;
      }
      if (!best) {
         break;
      }
      addItem (part, bestDegrees, sheet, *best);
      ++added;
   }
   return added;
}

std::vector<char> ManualLayout::conflicts () const
{
   const size_t n = items_.size ();
   std::vector<char> bad (n, 0);
   std::vector<Box> boxes (n);
   const Box sheet = sheetBox ();
   for (size_t i = 0; i < n; ++i) {
      boxes[i] = placedBounds (items_[i]);
      const Box &bb = boxes[i];
      if (bb.min_x < sheet.min_x || bb.max_x > sheet.max_x || bb.min_y < sheet.min_y || bb.max_y > sheet.max_y) {
         bad[i] = 1; // sticks out of the sheet
      }
   }
   // On a zone to keep free.
   const long double zoneTolerance = 0.01L * Config::SCALE * Config::SCALE;
   for (const Polygon &z : zones ()) {
      const Box zb = Geometry::boundingBox (z.outer);
      for (size_t i = 0; i < n; ++i) {
         if (!bad[i] && boxesOverlap (boxes[i], zb)) {
            const Polygon a = Geometry::translatePoly (shape (items_[i].partIndex, items_[i].rotationDeg), items_[i].tx, items_[i].ty);
            if (Geometry::overlapArea (a, z) > zoneTolerance) {
               bad[i] = 1;
            }
         }
      }
   }
   // Overlaps: exact test only for pairs whose boxes overlap. Below 0.01 mm^2 is rounding.
   const long double tolerance = 0.01L * Config::SCALE * Config::SCALE;
   for (size_t i = 0; i < n; ++i) {
      for (size_t j = i + 1; j < n; ++j) {
         if (items_[i].binIndex != items_[j].binIndex || !boxesOverlap (boxes[i], boxes[j])) {
            continue;
         }
         const Polygon a = Geometry::translatePoly (shape (items_[i].partIndex, items_[i].rotationDeg), items_[i].tx, items_[i].ty);
         const Polygon c = Geometry::translatePoly (shape (items_[j].partIndex, items_[j].rotationDeg), items_[j].tx, items_[j].ty);
         if (Geometry::overlapArea (a, c) > tolerance) {
            bad[i] = bad[j] = 1;
         }
      }
   }
   return bad;
}

Solution ManualLayout::solution () const
{
   Solution sol;
   sol.binsUsed = sheets_;
   sol.placements = items_;

   std::vector<int> placedCount (parts_.size (), 0);
   long double placedArea = 0.0L;
   for (SolutionItem &item : sol.placements) {
      item.copyIndex = placedCount[static_cast<size_t> (item.partIndex)]++;
      placedArea += Geometry::area (parts_[static_cast<size_t> (item.partIndex)].shape);
   }
   for (size_t p = 0; p < parts_.size (); ++p) {
      for (int k = placedCount[p]; k < requested_[p]; ++k) {
         (parts_[p].filler ? sol.fillersLeft : sol.unplaced).push_back (static_cast<int> (p));
      }
   }

   const Box sheet = sheetBox ();
   const i64 length = std::max<i64> (1, sheet.max_x - sheet.min_x);
   i64 used = 0;
   for (const SolutionItem &item : items_) {
      if (item.binIndex == sheets_ - 1) {
         used = std::max (used, placedBounds (item).max_x - sheet.min_x);
      }
   }
   used = std::clamp<i64> (used, 0, length);
   const double lastFraction = static_cast<double> (used) / static_cast<double> (length);
   sol.usedWidth = static_cast<double> (used) * Config::invSCALE ();

   // The whole sheet (it is paid whole): the zones kept free do not make it smaller.
   Polygon whole;
   whole.outer = bin_.boundary.outer;
   const long double sheetArea = Geometry::area (whole);
   if (sheetArea > 0.0L) {
      const long double n = static_cast<long double> (sheets_);
      sol.utilization = static_cast<double> (placedArea / (sheetArea * n));
      const long double taken = sheetArea * (n - 1.0L + static_cast<long double> (lastFraction));
      sol.density = taken > 0.0L ? static_cast<double> (placedArea / taken) : 0.0;
   }
   sol.fitness = 1000.0 * static_cast<double> (sol.unplaced.size ()) + static_cast<double> (sheets_ - 1) + lastFraction;
   return sol;
}

// ------------------------------------------------------------------------------------- undo

namespace
{
bool samePolygon (const Polygon &a, const Polygon &b)
{
   return a.outer == b.outer && a.holes == b.holes;
}

bool sameParts (const std::vector<Part> &a, const std::vector<Part> &b)
{
   if (a.size () != b.size ()) {
      return false;
   }
   for (size_t i = 0; i < a.size (); ++i) {
      if (a[i].id != b[i].id || !samePolygon (a[i].shape, b[i].shape)) {
         return false;
      }
   }
   return true;
}

bool sameItems (const std::vector<SolutionItem> &a, const std::vector<SolutionItem> &b)
{
   if (a.size () != b.size ()) {
      return false;
   }
   for (size_t i = 0; i < a.size (); ++i) {
      if (a[i].partIndex != b[i].partIndex || a[i].binIndex != b[i].binIndex || a[i].tx != b[i].tx || a[i].ty != b[i].ty
          || a[i].rotationDeg != b[i].rotationDeg) {
         return false;
      }
   }
   return true;
}
} // namespace

ManualLayout::Snapshot ManualLayout::snapshot () const
{
   return Snapshot {parts_, requested_, bin_, spacing_, margin_, sheets_, items_};
}

void ManualLayout::restore (const Snapshot &snapshot)
{
   if (!sameParts (parts_, snapshot.parts) || spacing_ != snapshot.spacing) {
      shapes_.clear ();
      nfps_.clear ();
   }
   zoneNfps_.clear ();
   parts_ = snapshot.parts;
   requested_ = snapshot.requested;
   bin_ = snapshot.bin;
   spacing_ = snapshot.spacing;
   margin_ = snapshot.margin;
   sheets_ = snapshot.sheets;
   items_ = snapshot.items;
}

bool ManualLayout::same (const Snapshot &a, const Snapshot &b)
{
   return a.sheets == b.sheets && a.spacing == b.spacing && a.margin == b.margin && a.requested == b.requested
          && samePolygon (a.bin.boundary, b.bin.boundary) && sameItems (a.items, b.items) && sameParts (a.parts, b.parts);
}
