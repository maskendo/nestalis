#pragma once
#include "nestalis/CutPlan.hpp"
#include "nestalis/Export.hpp"

#include <unordered_map>
#include <vector>

namespace nestalis
{
/**
 * @file HeadShield.hpp
 * @brief The head shield: keeps the cutting head away from pieces that may tip once cut free.
 *
 * A piece cut out of the sheet (a part, or the slug of a hole) rests on the slats of the
 * table. If it does not rest on them steadily it tips: one end goes down between the slats and
 * the other one comes up, right where the head may pass next. The shield
 *  1. predicts which pieces tip, from where the slats can be under them (tipRisk);
 *  2. cuts the contours around such a piece before freeing it, so nothing has to be cut next
 *     to it afterwards (CutPlanner);
 *  3. holds the parts that would tip with micro-joints, if asked (CutParams::shieldJoints);
 *  4. takes every travel move round the pieces that may be up (TravelShield), instead of
 *     straight over them.
 */

/// How a piece rests on the slats, as shares of the places the slats can be under it.
struct NESTALIS_API TipCheck {
   double tip {0.0}; ///< tips: on a single slat, or its centre of mass off its supports
   double drop {0.0}; ///< falls between the slats, touching none
   double steady () const { return 1.0 - tip - drop; }
};

/**
 * @brief How likely @p rings (an outline and its holes, mm) are to tip on a slat table.
 *
 * The slats are knife edges @p pitch mm apart, along Y (vertical lines x = const) or along X.
 * Where the sheet lies on them is not known, so @p samples evenly spread positions are tried.
 * For each one the piece touches the slats where they cross its material; it rests steadily if
 * it touches two slats or more and its centre of mass is inside the polygon of those contacts,
 * at least @p margin mm from its edge. A piece that touches none falls through.
 */
NESTALIS_API TipCheck tipRisk (const std::vector<std::vector<CutPoint>> &rings, double pitch, bool slatsAlongX, int samples = 16,
                               double margin = 1.0);

/**
 * @brief Travel moves round the pieces that may have tipped.
 *
 * Each piece is wrapped in a convex 16-sided polygon (every side a tangent, so it holds the
 * piece and a clearance round it). A move that would cross one goes round it instead, by the
 * shortest way among the corners of those polygons (A* over a visibility graph).
 */
class NESTALIS_API TravelShield
{
public:
   explicit TravelShield (double clearance) : clearance_ (clearance) {}

   /// A piece that may tip, just cut free (its outline, mm).
   void add (const std::vector<CutPoint> &outline);
   /// A piece already wrapped without clearance (one of CutSheetPlan::hazards).
   void addCore (const std::vector<CutPoint> &core);

   /**
    * @brief The way from @p a to @p b round the pieces in the way: the corners to pass by,
    *        without @p a and @p b. Empty if the straight move is clear. Near a piece (inside its
    *        clearance, as when the head has just cut it) the head keeps off the piece itself;
    *        over it (a slug the head has just cut out) it is not in the way.
    * @param blocked Set if there is no way round (then the move is straight).
    */
   std::vector<CutPoint> route (const CutPoint &a, const CutPoint &b, bool *blocked = nullptr) const;

   /// The pieces, each a convex 16-gon tangent to it (no clearance), in the order added.
   const std::vector<std::vector<CutPoint>> &cores () const { return cores_; }

private:
   struct Box {
      double x0, y0, x1, y1;
   };
   /// mode per piece: 0 keep the clearance, 1 keep off the piece itself, 2 not in the way.
   bool crosses (const CutPoint &a, const CutPoint &b, const std::vector<char> &mode) const;
   std::vector<CutPoint> search (const CutPoint &a, const CutPoint &b, const std::vector<char> &mode) const;
   /// The pieces whose (wrapped) box may meet the segment a-b, or the point a if a == b.
   void near (const CutPoint &a, const CutPoint &b, std::vector<size_t> &out) const;
   static constexpr double kCell = 40.0; ///< mm, the grid that finds the pieces near a move
   std::unordered_map<long long, std::vector<size_t>> grid_;
   mutable std::vector<unsigned> stamp_;
   mutable unsigned query_ {0};
   const std::vector<CutPoint> &shape (size_t k, char mode) const { return mode == 1 ? cores_[k] : wrapped_[k]; }
   double clearance_;
   std::vector<std::vector<CutPoint>> cores_, wrapped_; ///< anticlockwise (x right, y up)
   std::vector<Box> boxes_; ///< of the wrapped ones
};
} // namespace nestalis
