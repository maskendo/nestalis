#pragma once
#include <algorithm>
#include <cmath>
#include <vector>

namespace nestalis
{

/**
 * @brief Defines allowed rotation behavior for parts or placements.
 *
 * The RotationPolicy controls which rotation angles are valid for a given part:
 * - **Discrete:** only specific fixed angles (e.g., 0°, 90°, 180°, 270°).
 * - **SemiFree:** allows small deviations (±snapStep) around discrete base angles.
 * - **Continuous:** any rotation angle from 0° to 360°.
 *
 * This class is stateless and can be shared between all parts in a layout or solver.
 *
 * @note Angles are expressed in **degrees**, normalized to the range [0, 360).
 */
struct RotationPolicy {
   /**
    * @brief Available modes of rotation.
    */
   enum class Mode
   {
      Discrete, ///< Only the listed discrete angles are allowed.
      SemiFree, ///< Discrete base angles with ±snapStep range around each.
      Continuous ///< Any angle is allowed.
   };

   /// Selected rotation mode (default: Discrete).
   Mode mode = Mode::Discrete;

   /// List of discrete base angles (in degrees).
   std::vector<double> discreteAngles;

   /// ±range (degrees) around each base angle for SemiFree mode.
   double snapStep = 5.0;

   /// Numerical tolerance for floating-point angle comparisons.
   double epsilon = 1e-3;

   // ------------------------------------------------------------------------
   // Constructors
   // ------------------------------------------------------------------------

   RotationPolicy () = default;

   /// Creates a policy with strictly discrete angles.
   static RotationPolicy discrete (std::vector<double> angs)
   {
      RotationPolicy r;
      r.mode = Mode::Discrete;
      r.discreteAngles = std::move (angs);
      return r;
   }

   /// Creates a semi-free policy with base angles and ±range around them.
   static RotationPolicy semifree (std::vector<double> base, double snap = 5.0)
   {
      RotationPolicy r;
      r.mode = Mode::SemiFree;
      r.discreteAngles = std::move (base);
      r.snapStep = snap;
      return r;
   }

   /// Creates a continuous rotation policy (any angle allowed).
   static RotationPolicy continuous ()
   {
      RotationPolicy r;
      r.mode = Mode::Continuous;
      return r;
   }

   // ------------------------------------------------------------------------
   // Utility functions
   // ------------------------------------------------------------------------

   /**
    * @brief Checks if a given rotation angle is allowed under this policy.
    * @param deg Angle in degrees.
    * @return true if the angle is valid.
    */
   bool allows (double deg) const
   {
      switch (mode) {
         case Mode::Discrete:
            return std::any_of (discreteAngles.begin (), discreteAngles.end (), [&] (double a) {
               return std::fabs (a - deg) < epsilon;
            });

         case Mode::SemiFree:
            for (auto base : discreteAngles) {
               if (std::fabs (std::remainder (deg - base, 360.0)) <= snapStep + epsilon) {
                  return true;
               }
            }
            return false;

         case Mode::Continuous:
            return true;
      }
      return false;
   }

   /**
    * @brief Normalizes an angle to the range [0, 360).
    */
   static double normalize (double deg)
   {
      deg = std::fmod (deg, 360.0);
      if (deg < 0) {
         deg += 360.0;
      }
      return deg;
   }

   /**
    * @brief Snaps any given angle to the nearest allowed base angle.
    * @param deg Input angle (degrees).
    * @return Nearest allowed angle (degrees).
    */
   double snap (double deg) const
   {
      deg = normalize (deg);
      if (mode == Mode::Continuous) {
         return deg;
      }

      double best = deg, bestDiff = 1e9;
      for (auto base : discreteAngles) {
         double d = std::fabs (std::remainder (deg - base, 360.0));
         if (d < bestDiff) {
            bestDiff = d;
            best = base;
         }
      }
      return best;
   }

   /**
    * @brief Returns the list of rotation candidates for exploration.
    *
    * - For **Discrete**, returns the fixed base angles.
    * - For **SemiFree**, expands ±snapStep around each base.
    * - For **Continuous**, returns a single 0.0 value (meaning full sweep allowed).
    *
    * @return Vector of candidate angles in degrees.
    */
   std::vector<double> candidates () const
   {
      if (mode == Mode::Continuous) {
         return {0.0};
      }
      if (mode == Mode::Discrete) {
         return discreteAngles;
      }

      std::vector<double> out;
      for (auto base : discreteAngles) {
         for (double delta : {-snapStep, 0.0, +snapStep}) {
            out.push_back (normalize (base + delta));
         }
      }
      return out;
   }
};

} // namespace nestalis