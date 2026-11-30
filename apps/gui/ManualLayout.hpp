#pragma once
#include "nestalis/NestingSolver.hpp"

#include <map>
#include <optional>
#include <tuple>
#include <utility>
#include <vector>

/**
 * The layout on screen: the sheets and the parts placed on them, whether they were placed by the
 * automatic nester or by hand ("modo mecanizado"), plus the collision rules used when editing.
 * No widgets here: NestView draws it and turns mouse actions into calls.
 *
 * Positions follow the convention of the solver: a placed copy is its part rotated by
 * `rotationDeg` about the origin and then translated by (tx, ty), in internal units, relative to
 * the sheet it is on.
 *
 * With collision on, positions are checked with the same rules as the automatic nester: the
 * no-fit polygons of the part against its neighbours (spacing included) and the margin to the
 * sheet edge. A part may therefore go inside a hole or a concavity of another one.
 */
class ManualLayout
{
public:
   /**
    * Starts a new layout.
    * @param start Layout to start from (for instance the last automatic nest), or null for one
    *              empty sheet. The quantities of `parts` are what the summary counts as requested.
    */
   void reset (std::vector<nestalis::Part> parts, nestalis::Bin bin, nestalis::i64 spacing, nestalis::i64 margin,
               const nestalis::Solution *start);

   const std::vector<nestalis::Part> &parts () const { return parts_; }
   const nestalis::Bin &bin () const { return bin_; }
   nestalis::i64 spacing () const { return spacing_; }
   nestalis::i64 margin () const { return margin_; }

   /// Index of `part` in parts(), adding it if it is not there yet (same name and same shape).
   int ensurePart (const nestalis::Part &part);
   /// The turns a part of the layout may take (see nestalis::Part::rotations), by its name.
   void setPartRotations (const std::string &id, const std::vector<double> &angles);
   /// Marks a part of the layout as a filler (Part::filler), by its name.
   void setPartFiller (const std::string &id, bool filler);
   /// Marks a part of the layout as urgent (Part::urgent), by its name.
   void setPartUrgent (const std::string &id, bool urgent);
   /// Index of `part` in parts(), or -1.
   int indexOf (const nestalis::Part &part) const;

   /// Changes the sheet, the margin or the spacing while keeping every placed part where it is.
   /// Parts that no longer fit show up in conflicts().
   void setBin (nestalis::Bin bin);
   void setMargin (nestalis::i64 margin);
   void setSpacing (nestalis::i64 spacing);

   /// Copies asked for in the parts list the layout started from.
   int requestedTotal () const;

   int sheetCount () const { return sheets_; }
   void addSheet ();
   /// Removes the last sheet if it is empty and is not the only one.
   bool removeLastSheet ();
   int countOnSheet (int sheet) const;

   const std::vector<nestalis::SolutionItem> &items () const { return items_; }
   int addItem (int part, double degrees, int sheet, nestalis::Point pos);
   void setItem (int index, double degrees, int sheet, nestalis::Point pos);
   void removeItem (int index);

   /// The part rotated by `degrees` (cached), and its bounding box.
   const nestalis::Polygon &shape (int part, double degrees) const;
   nestalis::Box bounds (int part, double degrees) const;
   /// The part's mark lines (Part::marks: bend lines...) turned like shape(part, degrees).
   std::vector<nestalis::Ring> marks (int part, double degrees) const;

   /// Physical sheet, and the area left inside its margin.
   nestalis::Box sheetBox () const;
   nestalis::Box usableBox () const;

   /**
    * Valid position closest to `desired` for the part on `sheet`, ignoring item `ignore` (the one
    * being moved, or -1). nullopt if the part fits nowhere on that sheet.
    */
   std::optional<nestalis::Point> resolve (int part, double degrees, int sheet, nestalis::Point desired, int ignore) const;

   /// May this part be turned to `degrees`? (Part::rotations: grain direction, as drawn.)
   static bool turnAllowed (const nestalis::Part &part, double degrees);
   /// First sheet with room for the part, at the free position nearest to its top-left corner.
   std::optional<std::pair<int, nestalis::Point>> autoPlace (int part, double degrees) const;

   /**
    * Fills the free room of `sheet` with copies of `part`, one after another, each at the free
    * spot furthest to the left (then to the top) among the given rotations, until no more fit or
    * `limit` copies have been added. Uses the same rules as resolve(). Returns the copies added.
    */
   int fill (int part, int sheet, const std::vector<double> &degrees, int limit = 1000);

   /// Per item: 1 if it overlaps another part or sticks out of the sheet.
   std::vector<char> conflicts () const;

   /// The layout as a solution (statistics included), for the summary and the SVG export.
   nestalis::Solution solution () const;

   /// Everything that defines the layout (not its caches): what undo keeps.
   struct Snapshot {
      std::vector<nestalis::Part> parts;
      std::vector<int> requested;
      nestalis::Bin bin;
      nestalis::i64 spacing {0};
      nestalis::i64 margin {0};
      int sheets {1};
      std::vector<nestalis::SolutionItem> items;
   };
   Snapshot snapshot () const;
   void restore (const Snapshot &snapshot);
   /// Same layout (same parts, sheet, gaps and positions)?
   static bool same (const Snapshot &a, const Snapshot &b);

private:
   static long degreeKey (double degrees);
   const std::vector<nestalis::Polygon> &nfp (int moving, double movingDeg, int fixed, double fixedDeg) const;
   /// The zones to keep free (the holes of the sheet), as polygons.
   std::vector<nestalis::Polygon> zones () const;
   /// Where the reference point of `part` turned `degrees` may not go because of the zones (they
   /// keep the margin around them, as the sheet's edge does).
   const std::vector<nestalis::Polygon> &zoneNfp (int part, double degrees) const;
   nestalis::Box placedBounds (const nestalis::SolutionItem &item) const;

   std::vector<nestalis::Part> parts_;
   std::vector<int> requested_; ///< copies asked for, per part (0 for parts added later)
   nestalis::Bin bin_;
   nestalis::i64 spacing_ {0};
   nestalis::i64 margin_ {0};
   int sheets_ {1};
   std::vector<nestalis::SolutionItem> items_;

   mutable std::map<std::pair<int, long>, nestalis::Polygon> shapes_;
   mutable std::map<std::tuple<int, long, int, long>, std::vector<nestalis::Polygon>> nfps_;
   mutable std::map<std::pair<int, long>, std::vector<nestalis::Polygon>> zoneNfps_; ///< emptied with the sheet or the margin
};
