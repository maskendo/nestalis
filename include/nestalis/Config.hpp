#pragma once
#include "Export.hpp"
#include "RotationPolicy.hpp"

#include <cstdint>

namespace nestalis
{

/**
 * @brief Global configuration parameters for the Nestalis engine.
 *
 * Provides constants and helper functions related to:
 * - Fixed scaling between user-space and internal integer units.
 * - Geometric tolerances and discretization settings.
 * - Numerical safety limits for curve and arc subdivision.
 * - Default parameters for rotation and snapping policies.
 */
#if defined(_MSC_VER)
#pragma warning(push)
#pragma warning(disable : 4251)
#endif

struct NESTALIS_API Config {
   /**
    * @brief Fixed scale factor.
    *
    * Defines the conversion ratio between user units and internal integer units.
    * For example, with 'SCALE = 10000', one internal unit represents 0.0001 user units.
    */
   static constexpr std::int64_t SCALE = 10000; ///< 1e4 -> 0.0001 user units

   /**
    * @brief Returns the inverse scale factor.
    * @return 1.0 divided by ::SCALE.
    */
   static constexpr double invSCALE () { return 1.0 / static_cast<double> (SCALE); }

   /**
    * @brief Minimum clearance between parts, in internal units.
    *
    * This defines the minimal separation distance enforced between parts.
    * @return Clearance value in internal units.
    * @note Equivalent to 0.01 user units.
    */
   static constexpr std::int64_t clearance () { return 100; }



   // ------------------------------------------------------------------------
   // Discretization parameters
   // ------------------------------------------------------------------------

   /**
    * @brief Geometric tolerance (maximum allowed error when flattening curves).
    *
    * Expressed in user units. For example, 0.05 means a maximum deviation of 0.05 mm
    * from the original curve when approximating with line segments.
    */
   static constexpr double CURVE_TOLERANCE_USER = 0.05; ///< Example: 0.05 mm

   /**
    * @brief Same tolerance expressed as a squared distance.
    *
    * Used for curve flatness checks to avoid repeated sqrt() calls during Bézier or arc flattening.
    */
   static constexpr double CURVE_TOLERANCE_USER_SQUARED = CURVE_TOLERANCE_USER * CURVE_TOLERANCE_USER;

   /**
    * @brief Maximum degrees per arc segment.
    *
    * Large arcs will be subdivided further to maintain numerical stability.
    */
   static constexpr double MAX_ARC_SEG_DEG = 10.0;

   /**
    * @brief Maximum recursion depth for curve subdivision during flattening.
    */
   static const int MAX_RECURSION_DEPTH = 32;

   /**
    * @brief Returns the geometric tolerance converted to internal integer units.
    * @return Geometric tolerance in internal units.
    */
   static constexpr std::int64_t tolInt () { return static_cast<std::int64_t> (CURVE_TOLERANCE_USER * SCALE); }



   // ------------------------------------------------------------------------
   // Rotation and snapping configuration
   // ------------------------------------------------------------------------

   /**
    * @brief Angular snapping range for semi-free rotation modes.
    *
    * Defines the ±range in degrees around each discrete base angle where rotations are allowed.
    * Used by @ref RotationPolicy::Mode::SemiFree.
    */
   static constexpr double ROTATION_SNAP_STEP = 5.0;

   /**
    * @brief Numerical tolerance for angle comparisons (degrees).
    *
    * Used to compare floating-point angles and avoid instability when
    * testing equality or periodic boundary conditions (0° ~ 360°).
    */
   static constexpr double ROTATION_EPSILON = 1e-3;

   /**
    * @brief Default rotation policy used across the engine.
    *
    * By default, rotations are semi-free around orthogonal bases (0°, 90°, 180°, 270°)
    * with a ±5° snapping window.
    */
   static inline nestalis::RotationPolicy DEFAULT_ROTATION_POLICY = nestalis::RotationPolicy::semifree (
         {0.0, 90.0, 180.0, 270.0},
         ROTATION_SNAP_STEP);
};

#if defined(_MSC_VER)
#pragma warning(pop)
#endif

} // namespace nestalis