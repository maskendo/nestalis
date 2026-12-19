#include "nestalis/NestingSolver.hpp"

#include "clipper2/clipper.h"
#include "nestalis/Config.hpp"
#include "nestalis/GaEngine.hpp"
#include "nestalis/Geometry.hpp"
#include "nestalis/NfpEngine.hpp"
#include "nestalis/Placement.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <limits>
#include <map>
#include <memory>
#include <mutex>
#include <numeric>
#include <optional>
#include <thread>
#include <tuple>

namespace nestalis
{

namespace
{
   /// A part in one of its allowed rotations.
   struct Variant {
      Polygon shape; ///< Rotated shape, not translated.
      Box bounds {}; ///< Bounding box of `shape`.
      Point centroid {}; ///< Centre of gravity of `shape` (holes excluded).
      bool valid {false};
      Clipper2Lib::Paths64 solid; ///< `shape` as oriented paths.
      Clipper2Lib::Paths64 haloParts; ///< `shape` grown by the spacing plus the contact band.
      Clipper2Lib::Paths64 haloBorder; ///< `shape` grown by the contact band.
   };

   /// Inner-fit region of one variant: a box for rectangular sheets, polygons otherwise.
   struct InnerFit {
      std::optional<Box> box;
      std::vector<Polygon> regions;
      bool empty () const { return !box && regions.empty (); }
   };

   struct Placed {
      int part;
      int rot;
      i64 tx, ty;
      int copy; ///< Index of the copy (Nester::copy()).
   };

   /// Union of the NFPs of one (part, rotation) against everything placed so far on a sheet.
   struct Forbidden {
      /// Shared and never changed once made (an update makes a new one), so that copying a sheet
      /// (see FillMarks) costs next to nothing.
      std::shared_ptr<const std::vector<Polygon>> regions;
      size_t included {0}; ///< How many placed parts are already merged in.
   };

   struct Sheet {
      std::vector<Placed> placed;
      i64 usedMaxX {std::numeric_limits<i64>::min ()};
      long double area {0.0L}; ///< Area of the parts placed on it.
      /// Per part: 1 once it did not fit in any rotation, 2 once it did not fit at any right angle
      /// (the others not tried). A sheet only ever gets fuller, so every later copy of that part
      /// can skip this sheet straight away.
      std::vector<char> full;
      /// Per (part, rotation), at part * rotations + rotation (empty until the first placement).
      std::vector<Forbidden> forbidden;
      /// Shapes of the placed parts, at their positions (shared, as `Forbidden::regions`).
      std::vector<std::shared_ptr<const Clipper2Lib::Paths64>> geom;
      std::vector<Box> geomBox; ///< Their bounding boxes.
   };

   /**
    * Copies of a sheet part way through fillSheet(): (position in the order, the sheet before the
    * copy at that position was tried). A trial of the search differs from the current fill only
    * from some position on, and fillSheet() is deterministic, so the trial can start from the
    * last copy before that position instead of placing everything before it again. Same result,
    * found sooner.
    */
   using FillMarks = std::vector<std::pair<int, std::shared_ptr<const Sheet>>>;

   /// Several sheets plus the copies that found no room.
   struct Layout {
      std::vector<Sheet> sheets;
      std::vector<int> unplaced; ///< Copies.
      bool cancelled {false};
   };

   /// One copy to place.
   struct Copy {
      int part;
      int index;
   };

   /// Width of the band used to measure how much of a part's outline touches its neighbours.
   const i64 kContactBand = Config::SCALE * 3 / 2;
   /// Candidate positions (best by gravity) compared by contact. (16 rather than 4: on the
   /// benchmark jobs the sheets come out fuller, from the first layout on; more add nothing.)
   const size_t kContactCandidates = 16;
   /// Millimetres of contact worth one millimetre further to the right.
   const double kContactWeight = 0.5;
   /**
    * How a sheet's fill is valued while searching: the sum of (part area / sheet area)^kSizeBias.
    * Above 1, a big part is worth a bit more than the same area in small ones, so the first sheets
    * take the big, awkward parts and leave the small ones to fill the gaps of the later sheets.
    * (Pure area makes the first sheets grab every small filler and leaves the last sheets with
    * nothing but awkward parts.)
    */
   const double kSizeBias = 1.2;

   /**
    * Rotation gene that lets the placer pick any allowed angle on equal terms. The usual gene,
    * -1, tries the right angles (0°, 90°, 180°, 270°) first and turns to the others (15°, 45°…)
    * only when the part fits nowhere square: see Nester::tryOnSheet.
    */
   const int kAnyAngle = -2;

   /// Which angles a free rotation gene (-1) tries.
   enum class Turns
   {
      Square, ///< Right angles only.
      SquareThenTilted, ///< Right angles, then the others if the part fits nowhere square.
      Tilted ///< The others only (the part is known not to fit square).
   };

   /// True for 0°, 90°, 180° and 270°.
   bool isRightAngle (double deg)
   {
      const double r = std::fmod (std::fabs (deg), 90.0);
      return std::min (r, 90.0 - r) < 1e-6;
   }

   /// Centre of gravity of a polygon with holes.
   Point centroidOf (const Polygon &p)
   {
      long double area = 0.0L, cx = 0.0L, cy = 0.0L;
      auto add = [&] (const Ring &r, long double sign) {
         long double a = 0.0L, x = 0.0L, y = 0.0L;
         const size_t n = r.size ();
         for (size_t i = 0, j = n - 1; i < n; j = i++) {
            const long double cr = static_cast<long double> (r[j].x) * r[i].y - static_cast<long double> (r[i].x) * r[j].y;
            a += cr;
            x += (static_cast<long double> (r[j].x) + r[i].x) * cr;
            y += (static_cast<long double> (r[j].y) + r[i].y) * cr;
         }
         const long double s = (a < 0 ? -1.0L : 1.0L) * sign; // orientation-independent
         area += s * a / 2;
         cx += s * x / 6;
         cy += s * y / 6;
      };
      add (p.outer, 1.0L);
      for (const auto &h : p.holes) {
         add (h, -1.0L);
      }
      if (area <= 0.0L) {
         const Box b = Geometry::boundingBox (p.outer);
         return Point {(b.min_x + b.max_x) / 2, (b.min_y + b.max_y) / 2};
      }
      return Point {static_cast<i64> (std::llround (cx / area)), static_cast<i64> (std::llround (cy / area))};
   }

   /// Axis-aligned rectangle without holes?
   std::optional<Box> asRectangle (const Polygon &p)
   {
      if (!p.holes.empty ()) {
         return std::nullopt;
      }
      Ring r = p.outer;
      if (r.size () > 1 && r.front () == r.back ()) {
         r.pop_back ();
      }
      if (r.size () != 4) {
         return std::nullopt;
      }
      const Box b = Geometry::boundingBox (r);
      if (b.min_x == b.max_x || b.min_y == b.max_y) {
         return std::nullopt;
      }
      for (size_t i = 0; i < 4; ++i) {
         const Point &a = r[i];
         const Point &c = r[(i + 1) % 4];
         const bool corner = (a.x == b.min_x || a.x == b.max_x) && (a.y == b.min_y || a.y == b.max_y);
         const bool axisAligned = (a.x == c.x) != (a.y == c.y);
         if (!corner || !axisAligned) {
            return std::nullopt;
         }
      }
      return b;
   }

   /// Shrinks a general container by `margin`. May split it into several polygons.
   std::vector<Polygon> shrinkContainer (const Polygon &container, i64 margin)
   {
      using namespace Clipper2Lib;
      Polygon c = container;
      Geometry::normalize (c);
      if (margin <= 0) {
         return {c};
      }

      auto toPath = [] (const Ring &r) {
         Path64 p;
         for (const auto &pt : r) {
            p.emplace_back (pt.x, pt.y);
         }
         if (p.size () > 1 && p.front () == p.back ()) {
            p.pop_back ();
         }
         return p;
      };
      Paths64 solid {toPath (c.outer)};
      for (const auto &h : c.holes) {
         solid.push_back (toPath (h));
      }

      ClipperOffset off;
      off.AddPaths (solid, JoinType::Miter, EndType::Polygon);
      PolyTree64 tree;
      off.Execute (-static_cast<double> (margin), tree);

      std::vector<Polygon> out;
      std::vector<const PolyPath64 *> stack {&tree};
      while (!stack.empty ()) {
         const PolyPath64 *node = stack.back ();
         stack.pop_back ();
         for (size_t i = 0; i < node->Count (); ++i) {
            const PolyPath64 *child = node->Child (i);
            if (!child->IsHole ()) {
               Polygon poly;
               for (const auto &v : child->Polygon ()) {
                  poly.outer.push_back (Point {v.x, v.y});
               }
               for (size_t j = 0; j < child->Count (); ++j) {
                  Ring hole;
                  for (const auto &v : child->Child (j)->Polygon ()) {
                     hole.push_back (Point {v.x, v.y});
                  }
                  poly.holes.push_back (std::move (hole));
               }
               out.push_back (std::move (poly));
            }
            stack.push_back (child);
         }
      }
      return out;
   }

   std::vector<double> rotationAngles (const RotationPolicy &policy)
   {
      std::vector<double> out;
      for (double a : policy.candidates ()) {
         const double n = RotationPolicy::normalize (a);
         const bool seen = std::any_of (out.begin (), out.end (), [&] (double b) { return std::fabs (b - n) < 1e-9; });
         if (!seen) {
            out.push_back (n);
         }
      }
      if (out.empty ()) {
         out.push_back (0.0);
      }
      return out;
   }

   /**
    * Everything that does not change between layouts of the same job: rotated parts, inner-fit
    * regions and the NFP cache. place() builds one layout and is safe to call from several
    * threads at once.
    */
   class Nester
   {
   public:
      Nester (const std::vector<Part> &parts, const Bin &bin, const NestConfig &config)
         : parts_ (parts)
         , spacing_ (std::max<i64> (0, config.spacing))
         , margin_ (std::max<i64> (0, config.margin))
         , maxBins_ (config.maxBins)
         , angles_ (rotationAngles (config.rotations))
         , tick_ (config.onTick)
      {
         // ---- sheet
         const Box sheetBounds = Geometry::boundingBox (bin.boundary.outer);
         sheetOriginX_ = sheetBounds.min_x;
         sheetLength_ = std::max<i64> (1, sheetBounds.max_x - sheetBounds.min_x);
         sheetArea_ = Geometry::area (bin.boundary);

         sheetBox_ = asRectangle (bin.boundary);
         if (sheetBox_) {
            sheetBox_->min_x += margin_;
            sheetBox_->min_y += margin_;
            sheetBox_->max_x -= margin_;
            sheetBox_->max_y -= margin_;
            sheetUsable_ = sheetBox_->min_x <= sheetBox_->max_x && sheetBox_->min_y <= sheetBox_->max_y;
         } else {
            sheetPolys_ = shrinkContainer (bin.boundary, margin_);
            sheetUsable_ = !sheetPolys_.empty () && !bin.boundary.IsPolygonEmpty ();
         }

         // ---- variants and their inner-fit regions
         const size_t nRot = angles_.size ();
         variants_.assign (parts.size (), std::vector<Variant> (nRot));
         fits_.assign (parts.size (), std::vector<InnerFit> (nRot));
         partArea_.assign (parts.size (), 0.0L);
         for (size_t i = 0; i < parts.size (); ++i) {
            if (parts[i].shape.IsPolygonEmpty ()) {
               continue;
            }
            partArea_[i] = Geometry::area (parts[i].shape);
            for (size_t k = 0; k < nRot; ++k) {
               Variant &v = variants_[i][k];
               v.shape = Geometry::rotatePoly (parts[i].shape, angles_[k]);
               v.bounds = Geometry::boundingBox (v.shape.outer);
               v.centroid = centroidOf (v.shape);
               v.valid = true;
               {
                  using namespace Clipper2Lib;
                  auto toPath = [] (const Ring &r, bool outer) {
                     Path64 q;
                     for (const auto &pt : r) {
                        q.emplace_back (pt.x, pt.y);
                     }
                     if (q.size () > 1 && q.front () == q.back ()) {
                        q.pop_back ();
                     }
                     if ((Area (q) > 0.0) != outer) {
                        std::reverse (q.begin (), q.end ());
                     }
                     return q;
                  };
                  v.solid.push_back (toPath (v.shape.outer, true));
                  for (const auto &h : v.shape.holes) {
                     v.solid.push_back (toPath (h, false));
                  }
                  v.haloParts = InflatePaths (v.solid, static_cast<double> (spacing_ + kContactBand), JoinType::Miter, EndType::Polygon);
                  v.haloBorder = InflatePaths (v.solid, static_cast<double> (kContactBand), JoinType::Miter, EndType::Polygon);
               }
               if (!sheetUsable_) {
                  continue;
               }
               InnerFit &fit = fits_[i][k];
               if (sheetBox_) {
                  fit.box = Placement::innerFitBox (v.bounds, *sheetBox_);
               } else {
                  for (const auto &sheet : sheetPolys_) {
                     auto regions = NfpEngine::innerNfp (v.shape, sheet, 0);
                     fit.regions.insert (fit.regions.end (), std::make_move_iterator (regions.begin ()),
                                         std::make_move_iterator (regions.end ()));
                  }
               }
            }
         }

         // ---- parts that may not take every rotation (grain direction, as drawn): the others
         // get no inner-fit region, so they are never tried; if none is left, 0° is.
         for (size_t i = 0; i < parts.size (); ++i) {
            const std::vector<double> &own = parts[i].rotations;
            if (own.empty ()) {
               continue;
            }
            bool anyAllowed = false;
            for (size_t k = 0; k < nRot; ++k) {
               const bool allowed = std::any_of (own.begin (), own.end (), [&] (double a) {
                  const double d = std::fabs (RotationPolicy::normalize (a) - angles_[k]);
                  return std::min (d, 360.0 - d) < 1e-6;
               });
               if (!allowed) {
                  fits_[i][k] = InnerFit {};
               }
               anyAllowed = anyAllowed || allowed;
            }
            if (!anyAllowed && sheetUsable_ && nRot > 0) {
               // Keep the first rotation (0°): rebuild its inner-fit region.
               const Variant &v = variants_[i][0];
               InnerFit &fit = fits_[i][0];
               if (sheetBox_) {
                  fit.box = Placement::innerFitBox (v.bounds, *sheetBox_);
               } else {
                  for (const auto &sheet : sheetPolys_) {
                     auto regions = NfpEngine::innerNfp (v.shape, sheet, 0);
                     fit.regions.insert (fit.regions.end (), std::make_move_iterator (regions.begin ()), std::make_move_iterator (regions.end ()));
                  }
               }
            }
         }

         // ---- right angles and the others
         for (size_t k = 0; k < nRot; ++k) {
            (isRightAngle (angles_[k]) ? square_ : tilted_).push_back (static_cast<int> (k));
            if (std::fabs (angles_[k] - 90.0) < 1e-6) {
               quarterTurn_ = static_cast<int> (k);
            }
         }
         if (quarterTurn_ < 0 && nRot > 1) {
            quarterTurn_ = 1;
         }
         // Parts that fit on an empty sheet only tilted (a bar longer than the sheet, across it).
         onlyTilted_.assign (parts.size (), 0);
         for (size_t i = 0; i < parts.size () && tiered (); ++i) {
            const bool square = std::any_of (square_.begin (), square_.end (), [&] (int k) { return !fits_[i][static_cast<size_t> (k)].empty (); });
            onlyTilted_[i] = square ? 0 : 1;
         }

         // ---- copies
         for (size_t i = 0; i < parts.size (); ++i) {
            for (int c = 0; c < std::max (0, parts[i].copies); ++c) {
               copies_.push_back (Copy {static_cast<int> (i), c});
            }
         }
      }

      int copyCount () const { return static_cast<int> (copies_.size ()); }
      int rotationCount () const { return static_cast<int> (angles_.size ()); }
      /// Index of 90° (or of the second angle if 90° is not allowed; -1 with a single angle).
      int quarterTurn () const { return quarterTurn_; }
      /// Indices of the right angles and of the other angles.
      const std::vector<int> &squareAngles () const { return square_; }
      const std::vector<int> &tiltedAngles () const { return tilted_; }
      /// Both kinds of angle are allowed: the placer tries the right angles first.
      bool tiered () const { return !square_.empty () && !tilted_.empty (); }
      const Copy &copy (int c) const { return copies_[static_cast<size_t> (c)]; }
      int partCount () const { return static_cast<int> (parts_.size ()); }
      /// Threads used to compute missing NFPs in bulk (only while nothing else runs in parallel).
#ifdef __EMSCRIPTEN_PTHREADS__
      // In a web browser each thread is started through the page, which takes far longer than one
      // small batch of NFPs: they stay on one thread (whole layouts still run in parallel).
      void setNfpThreads (int) const {}
#else
      void setNfpThreads (int threads) const { nfpThreads_ = std::max (1, threads); }
#endif
      /// Copy number of the `index`-th copy of `part`.
      int copyId (int part, int index) const
      {
         int c = 0;
         for (int p = 0; p < part; ++p) {
            c += std::max (0, parts_[static_cast<size_t> (p)].copies);
         }
         return c + index;
      }
      const Box &usableBox () const { return *sheetBox_; }
      long double areaOfCopy (int c) const { return partArea_[static_cast<size_t> (copy (c).part)]; }
      /// The copy belongs to an urgent part (Part::urgent).
      bool urgentCopy (int c) const { return parts_[static_cast<size_t> (copy (c).part)].urgent; }
      /// Some part is urgent.
      bool anyUrgent () const
      {
         return std::any_of (parts_.begin (), parts_.end (), [] (const Part &p) { return p.urgent && p.copies > 0; });
      }

      /**
       * Moves the copies of urgent parts to the front of an order, keeping the order within each
       * group: placed first, they take the first sheets.
       *
       * @param copyOf Copy id of an entry of `order`.
       */
      template <typename CopyOf>
      void urgentFirst (std::vector<int> &order, CopyOf copyOf) const
      {
         std::stable_partition (order.begin (), order.end (), [&] (int e) { return urgentCopy (copyOf (e)); });
      }
      const Box &boundsOfCopy (int c) const { return variants_[static_cast<size_t> (copy (c).part)][0].bounds; }

      /**
       * Places one copy on a sheet if it fits.
       *
       * @param pinned Rotation to use, -1 for the best one (right angles first) or kAnyAngle
       *               for the best one of all. If the pinned rotation does not fit, the others
       *               are tried too.
       * @param tilts  With -1, also try the angles that are not right angles when the part fits
       *               nowhere square. Without, the search stays fast (tilts then come only from
       *               the angles it pins).
       */
      bool placeOn (Sheet &sheet, int c, int pinned, bool tilts = true) const
      {
         const int part = copy (c).part;
         if (!sheetUsable_ || !variants_[static_cast<size_t> (part)][0].valid) {
            return false;
         }
         if (sheet.full.empty ()) {
            sheet.full.assign (parts_.size (), 0);
            sheet.forbidden.resize (parts_.size () * angles_.size ());
         }
         tilts = tilts || onlyTilted_[static_cast<size_t> (part)] != 0; // square would never do
         char &full = sheet.full[static_cast<size_t> (part)];
         if (full == 1) {
            return false;
         }
         Turns turns = tilts ? Turns::SquareThenTilted : Turns::Square;
         if (full == 2) { // known not to fit square
            if (!tilts && (pinned == -1 || (pinned >= 0 && isRightAngle (angles_[static_cast<size_t> (pinned)])))) {
               return false;
            }
            if (tilts) {
               turns = Turns::Tilted;
            }
         }
         Best best = tryOnSheet (sheet, part, pinned, turns);
         if (!best.found && pinned >= 0) {
            best = tryOnSheet (sheet, part, -1, turns);
         }
         if (!best.found) {
            full = (!tiered () || turns != Turns::Square || pinned == kAnyAngle) ? 1 : 2;
            return false;
         }
         sheet.placed.push_back (Placed {part, best.rot, best.pos.x, best.pos.y, c});
         const Variant &v = variants_[static_cast<size_t> (part)][static_cast<size_t> (best.rot)];
         sheet.geom.push_back (std::make_shared<const Clipper2Lib::Paths64> (Clipper2Lib::TranslatePaths (v.solid, best.pos.x, best.pos.y)));
         sheet.geomBox.push_back (boxOf (part, best.rot, best.pos.x, best.pos.y));
         sheet.usedMaxX = best.used;
         sheet.area += partArea_[static_cast<size_t> (part)];
         return true;
      }

      /**
       * First fit over several sheets: each copy goes to the first sheet where it fits, and a
       * new sheet is opened when it fits nowhere.
       *
       * @param order Copies in placement order.
       * @param rot   Per copy: pinned rotation index, or -1 to try them all. May be empty (= all -1).
       * @param maxSheets Most sheets to open (0 = no limit).
       * @param step  Called after each copy with the number processed; return false to abort.
       * @param tilts See placeOn().
       */
      Layout layout (const std::vector<int> &orderIn, const std::vector<int> &rot, int maxSheets,
                     const std::function<bool (int)> &step, bool tilts = true) const
      {
         Layout out;
         int done = 0;
         std::vector<int> order = orderIn;
         urgentFirst (order, [] (int c) { return c; });
         for (int c : order) {
            const int pinned = rot.empty () ? -1 : rot[static_cast<size_t> (c)];
            bool placed = false;
            for (size_t s = 0; s <= out.sheets.size () && !placed; ++s) {
               const bool isNew = s == out.sheets.size ();
               if (isNew) {
                  if (maxSheets > 0 && static_cast<int> (out.sheets.size ()) >= maxSheets) {
                     break;
                  }
                  out.sheets.emplace_back ();
               }
               placed = placeOn (out.sheets[s], c, pinned, tilts);
               if (!placed && isNew) {
                  out.sheets.pop_back (); // does not even fit on an empty sheet
                  break;
               }
            }
            if (!placed) {
               out.unplaced.push_back (c);
            }
            ++done;
            tick ();
            if (step && !step (done)) {
               out.cancelled = true;
               break;
            }
         }
         return out;
      }

      /**
       * Fills one empty sheet: the copies are tried in order and those that do not fit are
       * skipped (they are left for later sheets).
       *
       * @param copies Candidate copies.
       * @param order  Permutation of indices into `copies`.
       * @param rot    Per index into `copies`: pinned rotation or -1. May be empty.
       * @param abort  Polled after each placement; return true to give up (the sheet is then
       *               incomplete and the result must not be used).
       * @param aborted Set to true if `abort` stopped the fill.
       * @param from   Marks of a fill that matches this one up to position `same` (exclusive):
       *               the fill starts from the last of them at or before `same`. May be null.
       * @param marks  If not null, receives marks of this fill every `every` positions.
       */
      Sheet fillSheet (const std::vector<int> &copies, const std::vector<int> &order, const std::vector<int> &rot, bool tilts,
                       const std::function<bool ()> &abort, bool *aborted = nullptr, const FillMarks *from = nullptr,
                       int same = 0, FillMarks *marks = nullptr, int every = 1) const
      {
         Sheet sheet;
         if (aborted) {
            *aborted = false;
         }
         int start = 0;
         if (from) {
            for (const auto &m : *from) {
               if (m.first > same) {
                  break;
               }
               start = m.first;
               sheet = *m.second;
               if (marks) {
                  marks->push_back (m);
               }
            }
         }
         const int n = static_cast<int> (order.size ());
         for (int p = start; p < n; ++p) {
            if (marks && p % every == 0 && (p > start || marks->empty ())) {
               marks->emplace_back (p, std::make_shared<const Sheet> (sheet));
            }
            const int i = order[static_cast<size_t> (p)];
            const int pinned = rot.empty () ? -1 : rot[static_cast<size_t> (i)];
            if (placeOn (sheet, copies[static_cast<size_t> (i)], pinned, tilts) && abort && abort ()) {
               if (aborted) {
                  *aborted = true;
               }
               break;
            }
         }
         return sheet;
      }

      /// The Solution for a list of sheets (in order) and the copies left out.
      Solution assemble (const std::vector<const Sheet *> &sheets, const std::vector<int> &unplaced) const
      {
         Solution sol;
         long double placedArea = 0.0L;
         for (size_t s = 0; s < sheets.size (); ++s) {
            for (const Placed &q : sheets[s]->placed) {
               SolutionItem item {};
               item.partIndex = q.part;
               item.binIndex = static_cast<int> (s);
               item.tx = q.tx;
               item.ty = q.ty;
               item.rotationIndex = q.rot;
               item.rotationDeg = angles_[static_cast<size_t> (q.rot)];
               item.copyIndex = copy (q.copy).index;
               sol.placements.push_back (item);
            }
            placedArea += sheets[s]->area;
         }
         for (int c : unplaced) {
            sol.unplaced.push_back (copy (c).part);
         }

         sol.binsUsed = static_cast<int> (sheets.size ());
         sol.evaluations = 1;
         double lastFraction = 0.0;
         if (!sheets.empty ()) {
            const i64 used = sheets.back ()->usedMaxX - sheetOriginX_;
            sol.usedWidth = static_cast<double> (used) * Config::invSCALE ();
            lastFraction = static_cast<double> (used) / static_cast<double> (sheetLength_);
            if (sheetArea_ > 0.0L) {
               const long double n = static_cast<long double> (sheets.size ());
               sol.utilization = static_cast<double> (placedArea / (sheetArea_ * n));
               const long double taken = sheetArea_ * (n - 1.0L + static_cast<long double> (lastFraction));
               sol.density = taken > 0.0L ? static_cast<double> (placedArea / taken) : 0.0;
            }
         }
         sol.fitness = 1000.0 * static_cast<double> (sol.unplaced.size ())
                       + static_cast<double> (std::max (0, sol.binsUsed - 1)) + lastFraction;
         return sol;
      }

      Solution assemble (const Layout &l) const
      {
         std::vector<const Sheet *> sheets;
         for (const Sheet &s : l.sheets) {
            sheets.push_back (&s);
         }
         Solution sol = assemble (sheets, l.unplaced);
         sol.cancelled = l.cancelled;
         return sol;
      }

      /// Builds one complete layout by first fit (see layout()).
      Solution place (const std::vector<int> &order, const std::vector<int> &rot, bool tilts,
                      const std::function<bool (int)> &step) const
      {
         return assemble (layout (order, rot, maxBins_, step, tilts));
      }

      long double sheetArea () const { return sheetArea_; }
      i64 sheetLength () const { return sheetLength_; }
      i64 sheetOriginX () const { return sheetOriginX_; }
      int maxBins () const { return maxBins_; }
      i64 spacing () const { return spacing_; }

   private:
      struct Best {
         bool found {false};
         i64 gx {0}, gy {0}; ///< Centre of gravity of the part at this position.
         i64 used {0}; ///< Used length of the sheet if the part goes here.
         int rot {0};
         Point pos {};
      };

   public:
      /// Puts a copy on a sheet at a known position (to rebuild a sheet from a Solution).
      void addPlaced (Sheet &sheet, int c, int rot, i64 tx, i64 ty) const
      {
         const int part = copy (c).part;
         if (sheet.full.empty ()) {
            sheet.full.assign (parts_.size (), 0);
            sheet.forbidden.resize (parts_.size () * angles_.size ());
         }
         sheet.placed.push_back (Placed {part, rot, tx, ty, c});
         const Variant &v = variants_[static_cast<size_t> (part)][static_cast<size_t> (rot)];
         sheet.geom.push_back (std::make_shared<const Clipper2Lib::Paths64> (Clipper2Lib::TranslatePaths (v.solid, tx, ty)));
         sheet.geomBox.push_back (boxOf (part, rot, tx, ty));
         sheet.usedMaxX = std::max (sheet.usedMaxX, tx + v.bounds.max_x);
         sheet.area += partArea_[static_cast<size_t> (part)];
      }

      Box boxOf (int part, int rot, i64 tx, i64 ty) const
      {
         const Box &b = variants_[static_cast<size_t> (part)][static_cast<size_t> (rot)].bounds;
         return Box {b.min_x + tx, b.min_y + ty, b.max_x + tx, b.max_y + ty};
      }

      long double partArea (int part) const { return partArea_[static_cast<size_t> (part)]; }

   private:

      /**
       * Length of the outline of `v` at `pos` that runs along a placed part or the sheet edge
       * (measured as the area of a thin band around the part that they cover).
       */
      double contactOf (const Sheet &sheet, const Variant &v, const Point &pos) const
      {
         using namespace Clipper2Lib;
         const i64 g = spacing_ + kContactBand;
         const Box hb {v.bounds.min_x + pos.x - g, v.bounds.min_y + pos.y - g, v.bounds.max_x + pos.x + g, v.bounds.max_y + pos.y + g};
         Paths64 near;
         for (size_t i = 0; i < sheet.geom.size (); ++i) {
            const Box &b = sheet.geomBox[i];
            if (b.max_x >= hb.min_x && b.min_x <= hb.max_x && b.max_y >= hb.min_y && b.min_y <= hb.max_y) {
               near.insert (near.end (), sheet.geom[i]->begin (), sheet.geom[i]->end ());
            }
         }
         double band = 0.0;
         if (!near.empty ()) {
            band += std::fabs (Area (Intersect (TranslatePaths (v.haloParts, pos.x, pos.y), near, FillRule::NonZero)));
         }
         if (sheetBox_) {
            // The sheet edge (the margin line): strips just outside the usable box.
            const Box &u = *sheetBox_;
            const i64 b = kContactBand;
            const i64 l = v.bounds.min_x + pos.x, r = v.bounds.max_x + pos.x, t = v.bounds.min_y + pos.y, d = v.bounds.max_y + pos.y;
            Paths64 edge;
            auto strip = [&] (i64 x0, i64 y0, i64 x1, i64 y1) { edge.push_back (Path64 {{x0, y0}, {x1, y0}, {x1, y1}, {x0, y1}}); };
            if (l - b < u.min_x) {
               strip (u.min_x - 2 * b, t - b, u.min_x, d + b);
            }
            if (r + b > u.max_x) {
               strip (u.max_x, t - b, u.max_x + 2 * b, d + b);
            }
            // (The top and bottom strips stop where the side strips start: a corner must not count twice.)
            if (t - b < u.min_y) {
               strip (std::max (l - b, u.min_x), u.min_y - 2 * b, std::min (r + b, u.max_x), u.min_y);
            }
            if (d + b > u.max_y) {
               strip (std::max (l - b, u.min_x), u.max_y, std::min (r + b, u.max_x), u.max_y + 2 * b);
            }
            if (!edge.empty ()) {
               band += std::fabs (Area (Intersect (TranslatePaths (v.haloBorder, pos.x, pos.y), edge, FillRule::NonZero)));
            }
         }
         return band / static_cast<double> (kContactBand);
      }

      /**
       * Best position of `part` on `sheet` (updates the sheet's forbidden-region cache).
       *
       * With -1 the right angles are tried first, and the other allowed angles only if the part
       * fits nowhere square. Left free, the placer would turn most parts a little (the tilted
       * position often has its centre of gravity a hair further left), and tilted parts leave
       * wedge-shaped gaps that nothing fills: with every 15° allowed the sheets came out emptier
       * than with right angles only, and the NFPs of all the tilted angles made the first layout
       * many times slower. Tilts still go where they pay: into gaps no square part fits, and
       * wherever the search pins them (or frees a copy with kAnyAngle).
       */
      Best tryOnSheet (Sheet &sheet, int part, int pinnedRot, Turns turns) const
      {
         if (pinnedRot >= 0 && pinnedRot < rotationCount ()
             && !fits_[static_cast<size_t> (part)][static_cast<size_t> (pinnedRot)].empty ()) {
            return tryAngles (sheet, part, pinnedRot, nullptr);
         }
         if (pinnedRot == kAnyAngle || !tiered ()) {
            return tryAngles (sheet, part, -1, nullptr);
         }
         if (turns != Turns::Tilted) {
            const Best square = tryAngles (sheet, part, -1, &square_);
            if (square.found || turns == Turns::Square) {
               return square;
            }
         }
         return tryAngles (sheet, part, -1, &tilted_);
      }

      /// Best position of `part` on `sheet` in rotation `pinnedRot`, or in the best of `only`
      /// (nullptr = every rotation) if `pinnedRot` is -1.
      Best tryAngles (Sheet &sheet, int part, int pinnedRot, const std::vector<int> *only) const
      {
         struct Cand {
            i64 gx, gy;
            int k;
            Point pos;
            i64 used;
         };
         std::vector<Cand> cands;
         const int nRot = rotationCount ();
         if (pinnedRot >= 0 && pinnedRot < nRot && fits_[static_cast<size_t> (part)][static_cast<size_t> (pinnedRot)].empty ()) {
            pinnedRot = -1; // a rotation this part may not take: the ones it may
         }
         for (int k = 0; k < nRot; ++k) {
            if (pinnedRot >= 0 && k != pinnedRot) {
               continue;
            }
            if (only && std::find (only->begin (), only->end (), k) == only->end ()) {
               continue;
            }
            const Variant &v = variants_[static_cast<size_t> (part)][static_cast<size_t> (k)];
            const InnerFit &fit = fits_[static_cast<size_t> (part)][static_cast<size_t> (k)];
            if (fit.empty ()) {
               continue;
            }

            // Bring the merged forbidden region of this (part, rotation) up to date.
            Forbidden &forb = sheet.forbidden[static_cast<size_t> (part * nRot + k)];
            if (forb.included < sheet.placed.size () || !forb.regions) {
               prefetch (part, k, sheet.placed, forb.included);
               std::vector<Polygon> regions = forb.regions ? *forb.regions : std::vector<Polygon> {};
               for (size_t i = forb.included; i < sheet.placed.size (); ++i) {
                  const Placed &q = sheet.placed[i];
                  for (const Polygon &p : *nfp (part, k, q.part, q.rot)) {
                     regions.push_back (Geometry::translatePoly (p, q.tx, q.ty));
                  }
                  tick ();
               }
               forb.regions = std::make_shared<const std::vector<Polygon>> (Placement::unite (regions));
               forb.included = sheet.placed.size ();
               tick ();
            }

            const std::vector<Point> pts = fit.box ? Placement::candidatePositions (*fit.box, *forb.regions, true)
                                                   : Placement::candidatePositions (fit.regions, *forb.regions, true);
            tick ();
            for (const Point &c : pts) {
               cands.push_back (Cand {c.x + v.centroid.x, c.y + v.centroid.y, k, c, std::max (sheet.usedMaxX, c.x + v.bounds.max_x)});
            }
         }

         // Lowest-gravity-centre rule: the positions (and rotations) that leave the centre of
         // gravity of the part furthest to the left (then lowest Y) are the front runners. Unlike
         // the bounding box, the centre of gravity rewards turning the bulk of a part into a gap.
         // Among the first few, the one that hugs its neighbours best wins: a little further to the
         // right is worth it if the part then fits snugly against others instead of leaving slivers.
         Best best;
         if (cands.empty ()) {
            return best;
         }
         const size_t k = std::min (cands.size (), kContactCandidates);
         std::partial_sort (cands.begin (), cands.begin () + static_cast<std::ptrdiff_t> (k), cands.end (), [] (const Cand &a, const Cand &b) {
            return std::tie (a.gx, a.gy, a.k) < std::tie (b.gx, b.gy, b.k);
         });
         double bestScore = 0.0;
         for (size_t i = 0; i < k; ++i) {
            const Cand &c = cands[i];
            const Variant &v = variants_[static_cast<size_t> (part)][static_cast<size_t> (c.k)];
            // Contact is counted in steps of a few band widths: the band's own corners must not
            // decide between two positions that touch the same.
            const double quantum = 4.0 * static_cast<double> (kContactBand);
            const double contact = std::floor (contactOf (sheet, v, c.pos) / quantum) * quantum;
            const double score = k == 1 ? 0.0 : static_cast<double> (c.gx) - kContactWeight * contact;
            if (!best.found || score < bestScore) {
               bestScore = score;
               best.found = true;
               best.gx = c.gx;
               best.gy = c.gy;
               best.used = c.used;
               best.rot = c.k;
               best.pos = c.pos;
            }
         }
         return best;
      }

      /// Computes in parallel the NFPs of (part, k) against placed[from..] that are not cached yet.
      void prefetch (int part, int k, const std::vector<Placed> &placed, size_t from) const
      {
         if (nfpThreads_ <= 1) {
            return;
         }
         std::vector<std::pair<int, int>> todo;
         {
            std::lock_guard<std::mutex> lock (nfpMutex_);
            for (size_t i = from; i < placed.size (); ++i) {
               const std::pair<int, int> fixed (placed[i].part, placed[i].rot);
               if (!nfpCache_.count (std::make_tuple (part, k, fixed.first, fixed.second))
                   && std::find (todo.begin (), todo.end (), fixed) == todo.end ()) {
                  todo.push_back (fixed);
               }
            }
         }
         if (todo.size () < 4) {
            return; // not worth starting threads
         }
         std::atomic<size_t> next {0};
         auto work = [&] {
            for (size_t i; (i = next.fetch_add (1)) < todo.size ();) {
               nfp (part, k, todo[i].first, todo[i].second);
            }
         };
         std::vector<std::thread> pool;
         for (int t = 1; t < std::min<int> (nfpThreads_, static_cast<int> (todo.size ())); ++t) {
            pool.emplace_back (work);
         }
         work ();
         for (auto &t : pool) {
            t.join ();
         }
      }

      mutable int nfpThreads_ {1};

      using NfpPtr = std::shared_ptr<const std::vector<Polygon>>;

      /// NFP of (moving part, rotation) against (fixed part, rotation), the fixed one untranslated.
      NfpPtr nfp (int movPart, int movRot, int fixPart, int fixRot) const
      {
         const auto key = std::make_tuple (movPart, movRot, fixPart, fixRot);
         {
            std::lock_guard<std::mutex> lock (nfpMutex_);
            auto it = nfpCache_.find (key);
            if (it != nfpCache_.end ()) {
               return it->second;
            }
         }
         // Computed outside the lock: two threads may compute the same NFP once, which is harmless.
         auto value = std::make_shared<const std::vector<Polygon>> (NfpEngine::outerNfp (
               variants_[static_cast<size_t> (movPart)][static_cast<size_t> (movRot)].shape,
               variants_[static_cast<size_t> (fixPart)][static_cast<size_t> (fixRot)].shape, spacing_));
         std::lock_guard<std::mutex> lock (nfpMutex_);
         return nfpCache_.emplace (key, std::move (value)).first->second;
      }

      const std::vector<Part> &parts_;
      i64 spacing_;
      i64 margin_;
      int maxBins_;
      std::vector<double> angles_;
      std::function<void ()> tick_; ///< NestConfig::onTick
      void tick () const
      {
         if (tick_) {
            tick_ ();
         }
      }
      std::vector<int> square_, tilted_; ///< Indices into angles_: right angles, the others.
      int quarterTurn_ {-1};
      std::vector<char> onlyTilted_; ///< Per part: fits no right angle, even on an empty sheet.

      std::optional<Box> sheetBox_;
      std::vector<Polygon> sheetPolys_;
      bool sheetUsable_ {true};
      i64 sheetOriginX_ {0};
      i64 sheetLength_ {1};
      long double sheetArea_ {0.0L};

      std::vector<std::vector<Variant>> variants_;
      std::vector<std::vector<InnerFit>> fits_;
      std::vector<long double> partArea_;
      std::vector<Copy> copies_;

      mutable std::mutex nfpMutex_;
      mutable std::map<std::tuple<int, int, int, int>, NfpPtr> nfpCache_;
   };

   /// Copies sorted by a decreasing key (stable, so equal copies keep their input order).
   template <class Key> std::vector<int> sortedBy (int n, Key key)
   {
      std::vector<int> order (static_cast<size_t> (n));
      std::iota (order.begin (), order.end (), 0);
      std::stable_sort (order.begin (), order.end (), [&] (int a, int b) { return key (a) > key (b); });
      return order;
   }
} // anonymous namespace

Solution NestingSolver::solve (const std::vector<Part> &parts, const Bin &bin)
{
   return solve (parts, bin, NestConfig {});
}

Polygon NestingSolver::placedShape (const Part &part, const SolutionItem &item)
{
   return Geometry::translatePoly (Geometry::rotatePoly (part.shape, item.rotationDeg), item.tx, item.ty);
}

namespace
{
Solution solveRequired (const std::vector<Part> &parts, const Bin &bin, const NestConfig &config);

/// The threads to use: those asked for (0 = one per core); just one where there are none, as in a
/// web browser without shared memory (WebAssembly built without threads).
int usableThreads (int asked)
{
#if defined(__EMSCRIPTEN__) && !defined(__EMSCRIPTEN_PTHREADS__)
   (void) asked;
   return 1;
#else
   return asked > 0 ? asked : static_cast<int> (std::max (1u, std::thread::hardware_concurrency ()));
#endif
}

/// Adds the copies of the filler parts to the sheets of `sol`, in the space left free.
Solution addFillers (const std::vector<Part> &parts, const Bin &bin, const NestConfig &config, const Solution &sol)
{
   const Nester nester (parts, bin, config);
   const int threads = usableThreads (config.threads);
   nester.setNfpThreads (threads);
   std::vector<Sheet> sheets (static_cast<size_t> (std::max (sol.binsUsed, 1)));
   for (const SolutionItem &it : sol.placements) {
      if (it.binIndex >= 0 && it.binIndex < static_cast<int> (sheets.size ()) && it.partIndex >= 0
          && it.partIndex < nester.partCount () && it.copyIndex < parts[static_cast<size_t> (it.partIndex)].copies
          && it.rotationIndex >= 0 && it.rotationIndex < nester.rotationCount ()) {
         nester.addPlaced (sheets[static_cast<size_t> (it.binIndex)], nester.copyId (it.partIndex, it.copyIndex), it.rotationIndex, it.tx, it.ty);
      }
   }
   std::vector<int> fillers;
   for (int c = 0; c < nester.copyCount (); ++c) {
      if (parts[static_cast<size_t> (nester.copy (c).part)].filler) {
         fillers.push_back (c);
      }
   }
   std::stable_sort (fillers.begin (), fillers.end (), [&] (int a, int b) { return nester.areaOfCopy (a) > nester.areaOfCopy (b); });
   std::vector<int> left;
   for (int c : fillers) {
      bool placed = false;
      for (Sheet &s : sheets) {
         if (nester.placeOn (s, c, -1)) {
            placed = true;
            break;
         }
      }
      if (!placed) {
         left.push_back (c);
      }
   }
   // An empty first sheet (only fillers, none of them fits) is still one sheet.
   std::vector<const Sheet *> used;
   for (const Sheet &s : sheets) {
      used.push_back (&s);
   }
   Solution out = nester.assemble (used, {});
   out.unplaced = sol.unplaced;
   for (int c : left) {
      out.fillersLeft.push_back (nester.copy (c).part);
   }
   if (sol.binsUsed == 0 && out.placements.empty ()) {
      out.binsUsed = 0;
   }
   out.fitness = sol.fitness;
   out.evaluations = sol.evaluations;
   out.cancelled = sol.cancelled;
   return out;
}
} // namespace

Solution NestingSolver::solve (const std::vector<Part> &parts, const Bin &bin, const NestConfig &config)
{
   const bool anyFiller = std::any_of (parts.begin (), parts.end (), [] (const Part &p) { return p.filler && p.copies > 0; });
   if (!anyFiller) {
      return solveRequired (parts, bin, config);
   }
   // The same list without the fillers (same indices, so the placements stay valid).
   std::vector<Part> required = parts;
   bool anyRequired = false;
   for (Part &p : required) {
      if (p.filler) {
         p.copies = 0;
      }
      anyRequired = anyRequired || p.copies > 0;
   }
   Solution sol;
   if (anyRequired) {
      sol = solveRequired (required, bin, config);
      if (sol.cancelled) {
         return sol;
      }
   } else {
      sol.binsUsed = 1; // only fillers: they fill one sheet
   }
   Solution out = addFillers (parts, bin, config, sol);
   if (config.onImproved) {
      config.onImproved (out, -1);
   }
   return out;
}

namespace
{
Solution solveRequired (const std::vector<Part> &parts, const Bin &bin, const NestConfig &config)
{
   const Nester nester (parts, bin, config);
   const int total = nester.copyCount ();

   // ---- first layout: biggest parts first ----------------------------------------------------
   const int threads = usableThreads (config.threads);
   const std::vector<int> byArea = sortedBy (total, [&] (int c) { return nester.areaOfCopy (c); });
   nester.setNfpThreads (threads); // the first layout runs alone: let it compute NFPs in parallel
   // With every 15° allowed, trying the tilted angles for each part that fits nowhere square makes
   // the first layout several times slower: worth it only when no search follows. The search fills
   // much faster at right angles and brings in the tilts where they pay (the angles it pins).
   const bool searchAhead = (config.timeLimitSec > 0.0 || config.maxGenerations > 0) && total > 1;
   const bool firstTilts = !searchAhead;
   Solution best = nester.place (byArea, {}, firstTilts, [&] (int done) {
      return !config.onProgress || config.onProgress (done, total);
   });
   nester.setNfpThreads (1); // from here on, whole layouts run in parallel instead
   if (best.cancelled) {
      return best;
   }
   // The greedy pass turns each part the way that packs it tightest right now, which is not
   // always best for the sheet as a whole: three 400 × 250 plates stood upright side by side
   // leave no room for a fourth, while two rows lying down take four. So the same order is also
   // laid out with every part as drawn and with every part a quarter turn round (90°, whatever
   // other angles are allowed), in parallel (the NFPs are already cached), and the best stays.
   int evaluationsSoFar = 1;
   if (total > 1 && nester.rotationCount () > 1 && !(config.shouldStop && config.shouldStop ())) {
      const int turns[2] = {0, nester.quarterTurn ()};
      std::vector<Solution> tried (2);
      auto tryTurn = [&] (int r) {
         tried[static_cast<size_t> (r)] = nester.place (byArea, std::vector<int> (static_cast<size_t> (total), turns[r]), firstTilts, {});
      };
      if (threads > 1) {
         std::vector<std::thread> workers;
         for (int r = 0; r < 2; ++r) {
            workers.emplace_back (tryTurn, r);
         }
         for (std::thread &t : workers) {
            t.join ();
         }
      } else {
         tryTurn (0); // one after the other where there are no threads (in a web browser)
         tryTurn (1);
      }
      for (Solution &s : tried) {
         ++evaluationsSoFar;
         if (s.fitness < best.fitness - 1e-12) {
            best = std::move (s);
         }
      }
      best.evaluations = evaluationsSoFar;
   }
   if (config.onImproved) {
      config.onImproved (best, 0);
   }

   const bool optimise = (config.timeLimitSec > 0.0 || config.maxGenerations > 0) && total > 1 && best.binsUsed > 0;
   if (!optimise) {
      return best;
   }

   // ---- sheet-by-sheet optimisation ------------------------------------------------------------
   //
   // The quality of a multi-sheet layout is decided sheet by sheet: the fuller the first sheets,
   // the less is left for the last one. So each sheet is optimised on its own, in order: a local
   // search over the order and rotations of the copies still to place looks for the fill that
   // puts the most on that sheet (by area, with a bias towards big parts: see kSizeBias). That
   // sheet is then fixed and the next one is filled with what is left. On the last sheet
   // (everything left fits) the search minimises the used length.
   // Filling one sheet is much cheaper than re-placing every sheet for every trial, so many more
   // trials fit in the same time, and every trial works on what the layout lacks. (A search over
   // the order of all the copies at once hardly ever improved a large job: each trial re-placed
   // hundreds of parts, and only the length of the last sheet counted.)
   using Clock = std::chrono::steady_clock;
   const auto start = Clock::now ();
   const double timeLimit = config.timeLimitSec;
   const int maxGenerations = config.maxGenerations;
   auto elapsed = [&] { return std::chrono::duration<double> (Clock::now () - start).count (); };
   auto stopRequested = [&] { return config.shouldStop && config.shouldStop (); };

   // Trials per step. It does not depend on the number of threads, so that the answer does not either.
   const int batch = std::max (2, config.population);

   GaParams ga;
   ga.rotations = nester.rotationCount ();
   std::mt19937 rng (config.seed);

   int generation = 0;
   int evaluations = evaluationsSoFar;
   bool stopped = false;

   // How full a sheet usually gets, to guess how many sheets are still to come.
   const double typicalFill = std::clamp (best.density, 0.3, 1.0);

   // Copies that do not fit even on an empty sheet stay out of the search. (With a sheet limit,
   // a copy may have been left out for lack of sheets instead, so then every copy stays in.)
   std::vector<char> unfit (parts.size (), 0);
   if (nester.maxBins () <= 0) {
      for (int p : best.unplaced) {
         unfit[static_cast<size_t> (p)] = 1;
      }
   }
   std::vector<int> remaining, neverFit;
   for (int c = 0; c < total; ++c) {
      (unfit[static_cast<size_t> (nester.copy (c).part)] ? neverFit : remaining).push_back (c);
   }
   std::vector<Sheet> fixed;

   while (!remaining.empty () && !stopped && (nester.maxBins () <= 0 || static_cast<int> (fixed.size ()) < nester.maxBins ())) {
      const int n = static_cast<int> (remaining.size ());
      long double areaLeft = 0.0L;
      for (int c : remaining) {
         areaLeft += nester.areaOfCopy (c);
      }
      const double sheetsLeft = std::max (1.0, std::ceil (static_cast<double> (areaLeft / (nester.sheetArea () * typicalFill)) - 1e-9));

      // Budget of this sheet: an even share of what is left. The last sheet may use it all.
      const double t0 = elapsed ();
      const double sheetTime = timeLimit > 0.0 ? (timeLimit - t0) / sheetsLeft : 0.0;
      const int g0 = generation;
      const int sheetGenerations = maxGenerations > 0
                                         ? std::max (1, static_cast<int> (std::lround ((maxGenerations - g0) / sheetsLeft)))
                                         : 0;
      bool lastSheet = false;
      auto budgetLeft = [&] {
         if (stopRequested ()) {
            stopped = true;
            return false;
         }
         if (timeLimit > 0.0) {
            const double t = elapsed ();
            if (t >= timeLimit) {
               stopped = true;
               return false;
            }
            if (!lastSheet && t - t0 >= sheetTime) {
               return false;
            }
         }
         if (maxGenerations > 0) {
            if (generation >= maxGenerations) {
               stopped = true;
               return false;
            }
            if (!lastSheet && generation - g0 >= sheetGenerations) {
               return false;
            }
         }
         return true;
      };
      auto abortFill = [&] {
         return (timeLimit > 0.0 && elapsed () >= timeLimit) || stopRequested ();
      };

      // Quality of a fill (lower is better): most value first (see kSizeBias), then shortest used
      // length. When every copy left fits, the value is the same for every fill and the length
      // decides: that is how the last sheet gets as short as possible.
      auto sheetFitness = [&] (const Sheet &sh) {
         if (sh.placed.empty ()) {
            return 0.0;
         }
         const double used = static_cast<double> (sh.usedMaxX - nester.sheetOriginX ()) / static_cast<double> (nester.sheetLength ());
         double value = 0.0;
         for (const Placed &q : sh.placed) {
            value += std::pow (static_cast<double> (nester.partArea (q.part) / nester.sheetArea ()), kSizeBias);
         }
         return -value + 1e-6 * used;
      };
      // Marks of the current fill (see FillMarks), about every `every` copies of the order: 24 a
      // fill, fewer when there are so many parts and turns that each mark is big.
      FillMarks currentMarks;
      const Individual *currentInd = nullptr;
      const int marksPerFill = std::clamp (48000 / std::max (1, static_cast<int> (parts.size ()) * ga.rotations), 4, 24);
      const int every = std::max (1, n / marksPerFill);
      // Evaluates a batch; also records which copies each fill took (by index into `remaining`),
      // and its marks. A trial starts from the marks of the current fill where they agree.
      auto evalBatch = [&] (std::vector<Individual> &inds, std::vector<std::vector<char>> &took, std::vector<FillMarks> &marks) {
         took.assign (inds.size (), std::vector<char> (static_cast<size_t> (n), 0));
         marks.assign (inds.size (), {});
         const Individual *base = inds.data ();
         std::vector<int> localOf (static_cast<size_t> (total), -1);
         for (int i = 0; i < n; ++i) {
            localOf[static_cast<size_t> (remaining[static_cast<size_t> (i)])] = i;
         }
         return GaEngine::evaluate (inds, [&] (const Individual &ind) -> double {
            bool aborted = false;
            int same = 0;
            if (currentInd) {
               const Individual &cur = *currentInd;
               while (same < n) {
                  const int a = ind.order[static_cast<size_t> (same)], b = cur.order[static_cast<size_t> (same)];
                  if (a != b || ind.rotIndex[static_cast<size_t> (a)] != cur.rotIndex[static_cast<size_t> (b)]) {
                     break;
                  }
                  ++same;
               }
            }
            FillMarks &mine = marks[static_cast<size_t> (&ind - base)];
            const Sheet sh = nester.fillSheet (remaining, ind.order, ind.rotIndex, false, abortFill, &aborted,
                                               currentInd ? &currentMarks : nullptr, same, &mine, every);
            auto &flags = took[static_cast<size_t> (&ind - base)];
            for (const Placed &q : sh.placed) {
               flags[static_cast<size_t> (localOf[static_cast<size_t> (q.copy)])] = 1;
            }
            return aborted ? std::numeric_limits<double>::max () : sheetFitness (sh);
         }, threads);
      };

      // A new rotation gene for one copy. With right angles and others allowed, half the time a
      // right angle (or -1: right angles first), half the time a tilted one (or kAnyAngle: any
      // angle on equal terms), so the many tilted angles do not crowd out the square ones.
      auto turnGene = [&] {
         if (!nester.tiered ()) {
            return std::uniform_int_distribution<int> (-1, ga.rotations - 1) (rng);
         }
         const bool square = rng () % 2 == 0;
         const std::vector<int> &pool = square ? nester.squareAngles () : nester.tiltedAngles ();
         const int i = std::uniform_int_distribution<int> (0, static_cast<int> (pool.size ())) (rng);
         return i == static_cast<int> (pool.size ()) ? (square ? -1 : kAnyAngle) : pool[static_cast<size_t> (i)];
      };

      // A small change aimed at the fill: bring in a copy that was left out, swap two copies
      // that went in, push one back, or turn one. Moves among copies that stay out change nothing,
      // so they are not wasted on.
      const bool urgent = nester.anyUrgent ();
      auto localCopy = [&] (int i) { return remaining[static_cast<size_t> (i)]; };
      auto mutateFill = [&] (Individual &ind, const std::vector<char> &took) {
         std::geometric_distribution<int> extra (0.5);
         const int changes = 1 + extra (rng);
         for (int k = 0; k < changes; ++k) {
            std::vector<int> in, out;
            for (int pos = 0; pos < n; ++pos) {
               (took[static_cast<size_t> (ind.order[static_cast<size_t> (pos)])] ? in : out).push_back (pos);
            }
            if (in.empty ()) {
               GaEngine::mutate (ind, rng, ga);
               break;
            }
            auto pick = [&] (const std::vector<int> &v) { return v[std::uniform_int_distribution<size_t> (0, v.size () - 1) (rng)]; };
            auto moveTo = [&] (int from, int to) {
               const int gene = ind.order[static_cast<size_t> (from)];
               ind.order.erase (ind.order.begin () + from);
               ind.order.insert (ind.order.begin () + to, gene);
            };
            const int r = static_cast<int> (rng () % 100);
            if (r < 40 && !out.empty ()) {
               moveTo (pick (out), pick (in)); // promote a copy that was left out
            } else if (r < 60 && in.size () >= 2) {
               std::swap (ind.order[static_cast<size_t> (pick (in))], ind.order[static_cast<size_t> (pick (in))]);
            } else if (r < 75) {
               const int from = pick (in);
               moveTo (from, std::uniform_int_distribution<int> (from, n - 1) (rng)); // push back
            } else if (ga.rotations > 1) {
               ind.rotIndex[static_cast<size_t> (ind.order[static_cast<size_t> (pick (in))])] = turnGene ();
            } else {
               std::swap (ind.order[static_cast<size_t> (pick (in))], ind.order[static_cast<size_t> (pick (in))]);
            }
         }
         if (urgent) {
            nester.urgentFirst (ind.order, localCopy);
         }
         ind.evaluated = false;
      };

      // Starting points: the usual orderings.
      std::vector<Individual> seeds;
      auto addSeed = [&] (auto key) {
         Individual ind;
         ind.order.resize (static_cast<size_t> (n));
         std::iota (ind.order.begin (), ind.order.end (), 0);
         std::stable_sort (ind.order.begin (), ind.order.end (), [&] (int a, int b) {
            return key (remaining[static_cast<size_t> (a)]) > key (remaining[static_cast<size_t> (b)]);
         });
         ind.rotIndex.assign (static_cast<size_t> (n), -1);
         seeds.push_back (std::move (ind));
      };
      addSeed ([&] (int c) { return nester.areaOfCopy (c); });
      // The biggest first, every part as drawn / a quarter turn round (see the first layout).
      for (int r = 0; r < std::min (2, ga.rotations) && ga.rotations > 1; ++r) {
         Individual ind = seeds.front ();
         ind.rotIndex.assign (static_cast<size_t> (n), r == 0 ? 0 : nester.quarterTurn ());
         seeds.push_back (std::move (ind));
      }
      addSeed ([&] (int c) {
         const Box &b = nester.boundsOfCopy (c);
         return static_cast<long double> (std::max (b.max_x - b.min_x, b.max_y - b.min_y));
      });
      addSeed ([&] (int c) {
         const Box &b = nester.boundsOfCopy (c);
         return static_cast<long double> (b.max_x - b.min_x) * static_cast<long double> (b.max_y - b.min_y);
      });
      if (urgent) {
         for (Individual &s : seeds) {
            nester.urgentFirst (s.order, localCopy);
         }
      }
      std::vector<std::vector<char>> seedTook;
      std::vector<FillMarks> seedMarks;
      evaluations += evalBatch (seeds, seedTook, seedMarks);
      const auto seedTop = std::min_element (seeds.begin (), seeds.end (), [] (const Individual &a, const Individual &b) {
         return a.fitness < b.fitness;
      });
      Individual current = *seedTop;
      std::vector<char> currentTook = seedTook[static_cast<size_t> (seedTop - seeds.begin ())];
      currentMarks = std::move (seedMarks[static_cast<size_t> (seedTop - seeds.begin ())]);
      currentInd = &current;
      if (current.fitness == std::numeric_limits<double>::max ()) {
         break; // out of time before even one fill: the last reported layout stands
      }
      if (current.fitness >= 0.0) {
         break; // nothing left fits on an empty sheet
      }

      // Does the best fill take everything? Then this is the last sheet.
      auto tookAll = [&] (const std::vector<char> &t) { return std::all_of (t.begin (), t.end (), [] (char c) { return c != 0; }); };
      lastSheet = !stopped && tookAll (currentTook);

      // Local search: try `batch` variations of the current fill, move to the best of them if it
      // is at least as good (equal moves let the search drift across plateaus).
      while (!stopped && budgetLeft ()) {
         std::vector<Individual> trials (static_cast<size_t> (batch), current);
         for (auto &t : trials) {
            mutateFill (t, currentTook);
         }
         std::vector<std::vector<char>> took;
         std::vector<FillMarks> marks;
         evaluations += evalBatch (trials, took, marks);
         ++generation;
         if (config.onGeneration) {
            config.onGeneration (generation, evaluations);
         }
         const auto top = std::min_element (trials.begin (), trials.end (), [] (const Individual &a, const Individual &b) {
            return a.fitness < b.fitness;
         });
         if (top->fitness <= current.fitness) {
            current = *top;
            currentTook = took[static_cast<size_t> (top - trials.begin ())];
            currentMarks = std::move (marks[static_cast<size_t> (top - trials.begin ())]);
            lastSheet = lastSheet || tookAll (currentTook);
         }
      }
      if (current.fitness == std::numeric_limits<double>::max ()) {
         break;
      }

      // Fix the best fill of this sheet.
      Sheet sheet = nester.fillSheet (remaining, current.order, current.rotIndex, false, {});
      ++evaluations;
      if (sheet.placed.empty ()) {
         break; // nothing left fits on an empty sheet
      }
      std::vector<char> taken (static_cast<size_t> (total), 0);
      for (const Placed &q : sheet.placed) {
         taken[static_cast<size_t> (q.copy)] = 1;
      }
      remaining.erase (std::remove_if (remaining.begin (), remaining.end (), [&] (int c) { return taken[static_cast<size_t> (c)]; }),
                       remaining.end ());
      fixed.push_back (std::move (sheet));

      // The fixed sheets plus a quick first fit of the rest (at right angles: it is only a
      // stopgap until those sheets are filled in turn) make a complete layout to report.
      std::vector<int> restOrder = remaining;
      std::stable_sort (restOrder.begin (), restOrder.end (), [&] (int a, int b) {
         return nester.areaOfCopy (a) > nester.areaOfCopy (b);
      });
      const int binsLeft = nester.maxBins () > 0 ? nester.maxBins () - static_cast<int> (fixed.size ()) : 0;
      const Layout rest = nester.maxBins () > 0 && binsLeft <= 0 ? Layout {{}, restOrder, false}
                                                               : nester.layout (restOrder, {}, std::max (0, binsLeft), {}, false);
      ++evaluations;
      std::vector<const Sheet *> all;
      for (const Sheet &sh : fixed) {
         all.push_back (&sh);
      }
      for (const Sheet &sh : rest.sheets) {
         all.push_back (&sh);
      }
      std::vector<int> unplaced = rest.unplaced;
      unplaced.insert (unplaced.end (), neverFit.begin (), neverFit.end ());
      Solution candidate = nester.assemble (all, unplaced);

      if (candidate.fitness < best.fitness - 1e-12) {
         best = std::move (candidate);
         best.evaluations = evaluations;
         if (config.onImproved) {
            config.onImproved (best, generation);
         }
      }
   }

   best.evaluations = evaluations;
   return best;
}
} // namespace

} // namespace nestalis
