#include "nestalis/RotationPolicy.hpp"

#include <gtest/gtest.h>

using namespace nestalis;

/**
 * @test RotationPolicy.SnapAndAllow
 * @brief Validates the behavior of @ref nestalis::RotationPolicy in SemiFree mode.
 *
 * The test checks:
 * - Allowed and disallowed angles according to the snapping window.
 * - Correct snapping of arbitrary angles to the nearest base orientation.
 * - Proper expansion of candidate angles in SemiFree mode.
 */
TEST (RotationPolicy, SnapAndAllow)
{
   // Create a semi-free policy with base angles 0°, 90°, 180°, 270° and +-5° snap range.
   RotationPolicy r = RotationPolicy::semifree ({0, 90, 180, 270}, 5.0);

   // Angles within +-5° of a base angle are allowed.
   EXPECT_TRUE (r.allows (93.0));

   // Angles outside the snapping range should be rejected.
   EXPECT_FALSE (r.allows (47.0));

   // The snap() function should return the nearest allowed discrete angle.
   EXPECT_NEAR (r.snap (92.0), 90.0, 1e-6);

   // Semi-free mode generates three candidates per base angle (-snap, 0, +snap).
   auto c = r.candidates ();
   EXPECT_EQ (c.size (), 12u);
}