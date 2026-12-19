#pragma once
#include "Export.hpp"
#include "RotationPolicy.hpp"
#include "io/SvgParser.hpp"

#include <functional>
#include <vector>

namespace nestalis
{

struct Solution;

/**
 * @brief Parameters of a nesting run.
 */
struct NestConfig {
   /// Minimum clearance between parts, in internal units (see Config::SCALE).
   i64 spacing {0};

   /// Minimum clearance between any part and the sheet edge, in internal units.
   i64 margin {0};

   /// Rotations tried for every part: RotationPolicy::candidates() is used.
   RotationPolicy rotations = RotationPolicy::discrete ({0.0, 90.0, 180.0, 270.0});

   /// Maximum number of sheets to open. 0 = as many as needed. (Bin::repeats is not consulted.)
   int maxBins {0};

   // ---- optimisation ------------------------------------------------------------------------
   // With both limits at 0 the solver does a single greedy pass (fast, deterministic).
   // Otherwise it then improves the layout sheet by sheet (see NestingSolver) until a limit is
   // reached, and returns the best layout found.

   /// Time budget for the optimisation, in seconds. 0 = no time limit.
   double timeLimitSec {0.0};

   /// Number of search steps (each tries `population` fills). 0 = no step limit.
   /// With timeLimitSec == 0 the result is deterministic for a given seed and any number of threads.
   int maxGenerations {0};

   /// Fills tried per search step (in parallel).
   int population {12};

   /// Seed of the random generator used by the optimisation.
   unsigned seed {1};

   /// Worker threads used to evaluate layouts. 0 = one per CPU core.
   int threads {0};

   // ---- callbacks (all optional) ------------------------------------------------------------

   /**
    * @brief Progress of the first (greedy) pass, called after each copy is processed.
    *
    * Arguments: copies processed so far, total number of copies.
    * Return false to cancel; the partial solution is returned with Solution::cancelled set.
    */
   std::function<bool (int, int)> onProgress;

   /**
    * @brief Called (from the calling thread) every time a better layout is found, including the
    *        first one. Arguments: the layout and the search step that produced it (0 = greedy pass).
    */
   std::function<void (const Solution &, int)> onImproved;

   /// Called after every search step with (step, fills evaluated so far).
   std::function<void (int, int)> onGeneration;

   /// Polled regularly during the optimisation; return true to stop and keep the best layout.
   std::function<bool ()> shouldStop;

   /**
    * @brief Called after every copy placed, in every layout tried (the first pass, its turned
    *        versions, each fill of the search), from the thread laying it out. For a program
    *        without threads to let its window breathe (the web version); it changes nothing in
    *        the result. Leave it empty otherwise.
    */
   std::function<void ()> onTick;
};

/**
 * @brief One placed copy of a part.
 *
 * The placed geometry is `Geometry::rotatePoly (part.shape, rotationDeg)` translated by (tx, ty);
 * NestingSolver::placedShape() does exactly that.
 */
struct SolutionItem {
   int partIndex; ///< Index into the `parts` vector given to the solver.
   int binIndex; ///< Sheet number, starting at 0.
   i64 tx, ty; ///< Translation applied after the rotation, in internal units.
   int rotationIndex; ///< Index into NestConfig::rotations.candidates().
   double rotationDeg {0.0}; ///< Rotation angle in degrees.
   int copyIndex {0}; ///< Which copy of the part this is (0 .. copies-1).
};

struct Solution {
   std::vector<SolutionItem> placements;

   /// Length actually used along X on the last sheet, in user units.
   double usedWidth {0.0};

   /// Number of sheets used.
   int binsUsed {0};

   /// One entry (the part index) for every copy that could not be placed (filler parts aside).
   std::vector<int> unplaced;

   /// One entry (the part index) for every copy of a filler part (Part::filler) that found no
   /// room in the space left by the other parts. Expected, not an error.
   std::vector<int> fillersLeft;

   /// Area of the placed parts divided by the area of the sheets used (0..1).
   double utilization {0.0};

   /// Area of the placed parts divided by the area actually taken: the full sheets plus the
   /// used length of the last one (0..1). This is the number that tells how tight the nest is.
   double density {0.0};

   /**
    * @brief Quality of the layout; lower is better. This is what the optimisation minimises.
    *
    * `1000 * unplaced + (sheets - 1) + fraction of the last sheet's length that is used`.
    * So: first place everything, then use fewer sheets, then leave the largest possible
    * remnant on the last sheet.
    */
   double fitness {0.0};

   /// Layouts evaluated to reach this solution (1 for a single greedy pass).
   int evaluations {0};

   /// True if the run was cancelled through NestConfig::onProgress.
   bool cancelled {false};
};

/**
 * @brief NFP-based nesting: a greedy placer, then a sheet-by-sheet search.
 *
 * **Placer.** Copies are placed one by one in a given order. For each copy, the allowed
 * rotations are tried on every open sheet: the inner-fit region of the sheet minus the outer
 * NFPs of the parts already placed gives the candidate positions
 * (Placement::candidatePositions). The few that leave the centre of gravity of the part furthest
 * to the left are the front runners, and among them the one where the part runs along its
 * neighbours (or the sheet edge) the most wins: a snug fit is worth a step to the right. A new
 * sheet is opened when a copy fits nowhere. Parts nest inside the holes and concavities of other
 * parts whenever they fit there.
 *
 * **Search.** The first layout uses the copies sorted by decreasing area. If an optimisation
 * budget is given (NestConfig::timeLimitSec / maxGenerations), the sheets are then improved one
 * at a time, in order: a local search varies the order and rotations of the copies still to
 * place to fill the current sheet as well as possible (favouring big parts, so that the small
 * ones are left to fill gaps later), fixes it and moves on. On the last sheet it minimises the
 * used length. The best complete layout (by Solution::fitness) is kept and reported.
 */
struct NESTALIS_API NestingSolver {
   static Solution solve (const std::vector<Part> &parts, const Bin &bin);

   /// Filler parts (Part::filler) are left out of the search and placed at the end in the free
   /// space of the sheets already used (biggest first, first sheet first); onImproved is then
   /// called once more with the final layout.
   static Solution solve (const std::vector<Part> &parts, const Bin &bin, const NestConfig &config);

   /// Geometry of a placed copy: the part rotated and translated as the solution says.
   static Polygon placedShape (const Part &part, const SolutionItem &item);
};

} // namespace nestalis
