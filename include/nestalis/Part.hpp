#pragma once
#include "Polygon.hpp"

#include <functional>
#include <string>
#include <vector>

namespace nestalis
{

/**
 * @brief Represents a unique part to be nested or processed.
 *
 * Each part is identified by a unique string ID and may appear
 * multiple times according to its `copies` count.
 */
struct Part {
   /**
    * @brief Number of identical copies of this part.
    *
    * Defaults to 1.
    */
   int copies {1};

   /**
    * @brief Unique logical identifier for this part.
    *
    * Used to compare and hash parts in unordered containers.
    */
   std::string id;

   /**
    * @brief Geometric outline of the part.
    */
   Polygon shape;

   /**
    * @brief Angles this part may be turned to (degrees), when it may not take every rotation of
    * the job: {0, 180} keeps the rolling direction (grain) of a brushed or polished sheet, {0}
    * keeps it as drawn. Empty: the job's rotations. The solver uses the job's rotations that
    * are in this list (or 0° if none is).
    */
   std::vector<double> rotations;

   /**
    * @brief Filler part: its copies go only into the space the other parts leave on the sheets
    * they use, and never open a sheet of their own. Stock parts, spare washers, brackets for the
    * shelf: as many as fit, up to `copies`. Copies that do not fit are not an error
    * (Solution::fillersLeft). If every part is a filler, they fill one sheet.
    */
   bool filler {false};

   /**
    * @brief Urgent part: its copies are nested before the others, so they go on the first sheets
    * (those cut first) and the other parts fill the space they leave. Ignored for filler parts.
    */
   bool urgent {false};

   /**
    * @brief Lines to engrave (mark) on the part rather than cut: bend lines for the press brake,
    * centre lines, welding marks. Open polylines (or closed ones, first point repeated), in the
    * same coordinates as `shape`; they turn and move with it.
    */
   std::vector<Ring> marks;

   /**
    * @brief How each mark folds, in the same order as `marks`: degrees, + up (towards +Z, the
    * top face inside the bend), − down; 0, or no entry, a line only marked. The nesting never
    * looks at it; the 3D view (Model3D::fold) does.
    */
   std::vector<double> bendAngles;

   /// The fold of mark @p i (0 if it has none).
   double bendAngle (size_t i) const { return i < bendAngles.size () ? bendAngles[i] : 0.0; }

   /**
    * @brief Equality operator based on logical identity.
    *
    * Two parts are considered equal if they share the same `id`.
    *
    * @param other The part to compare with.
    * @return `true` if both parts have the same `id`, otherwise `false`.
    */
   bool operator== (const Part &other) const noexcept { return id == other.id; }

   /**
    * @brief Inequality operator.
    */
   bool operator!= (const Part &other) const noexcept { return !(*this == other); }

   /**
    * @brief Hash helper function based on the part ID.
    * @return Hash of the `id` string.
    */
   std::size_t hash () const noexcept { return std::hash<std::string> () (id); }
};

/**
 * @brief Hash functor for use in unordered containers.
 *
 * Example:
 * @code
 * std::unordered_set<Part, nestalis::PartHash> parts;
 * @endcode
 */
struct PartHash {
   std::size_t operator() (const Part &p) const noexcept { return p.hash (); }
};

} // namespace nestalis