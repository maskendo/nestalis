#pragma once
#include "nestalis/Polygon.hpp"

#include <QPointF>
#include <QString>

/// Where a name fits inside a part: the point furthest from its edges (and holes), and how far
/// that is. Units: mm, in the coordinates of the polygon.
struct LabelSpot {
   QPointF center;
   double radius {0.0};
};

namespace PartLabel
{
/// Pole of inaccessibility of the part, found on a refined grid (good to about 1 % of its size).
LabelSpot spot (const nestalis::Polygon &shape);

/// Text height (mm) for `text` to fit in the spot, or 0 if it would be smaller than `minHeight`.
double fitHeight (const LabelSpot &spot, const QString &text, double minHeight = 2.0);
} // namespace PartLabel
