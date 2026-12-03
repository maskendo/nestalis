#pragma once
#include "PressBrake.hpp"

#include "nestalis/Part.hpp"

#include <QString>

#include <vector>

/**
 * @brief The bending sheet: a PDF for the press brake operator, a page a part that bends: the flat
 *        pattern with its bend lines numbered in the order suggested, the part folded in 3D, and
 *        each bend's angle, direction, flanges, backgauge, length and force, with a box to tick.
 */
namespace BendSheet
{
struct Entry {
   nestalis::Part part;
   int quantity {1};
};

struct Input {
   std::vector<Entry> parts; ///< those without bends are left out
   QString job;
   QString material; ///< "Acero S235 · 2 mm"
   double thickness {2.0};
   PressBrakeSettings press;
   QString order; ///< work order
   QString customer;
};

/// How many of the parts bend (the pages it will have).
int pages (const Input &input);
bool writePdf (const QString &path, const Input &input);
} // namespace BendSheet
