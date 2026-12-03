#pragma once
#include "nestalis/Part.hpp"

#include <QPolygonF>
#include <QString>
#include <QVector>

class QRandomGenerator;

/**
 * A part as it is drawn in the editor: rings in millimetres, Y pointing down.
 * rings[0] is the outline, the rest are holes. Rings are open (the first point is not repeated).
 */
struct Drawing {
   QVector<QPolygonF> rings;
   /// Bend and marking lines (nestalis::Part::marks): open polylines, engraved, not cut.
   QVector<QPolygonF> marks;
   /// How each mark folds (nestalis::Part::bendAngles), same order: degrees, 0 only marked.
   QVector<double> bends;
   double bend (int i) const { return i >= 0 && i < bends.size () ? bends[i] : 0.0; }

   bool isEmpty () const { return rings.isEmpty () || rings[0].size () < 3; }
};

namespace PartGeometry
{
/// Does the closed polygon cross or touch itself?
bool selfIntersects (const QPolygonF &ring);

/// Do the boundaries of two closed polygons cross or touch?
bool boundariesTouch (const QPolygonF &a, const QPolygonF &b);

/// Is ring `inner` strictly inside ring `outer`?
bool isInside (const QPolygonF &inner, const QPolygonF &outer);

/// Empty string if the drawing is a valid part; otherwise what is wrong, ready to show to the user.
QString validate (const Drawing &drawing);

/// Area of the part (outline minus holes), in mm^2.
double area (const Drawing &drawing);

Drawing fromPart (const nestalis::Part &part);

/// Fills `part.shape` and `part.marks` from the drawing (id and copies are left untouched).
void toPart (const Drawing &drawing, nestalis::Part &part);

// ---- exact shapes, centred on @p centre, in mm. Arcs within 0.02 mm of the true curve.

QPolygonF circle (const QPointF &centre, double diameter);
/// A rectangle with its corners rounded to @p radius (0: sharp).
QPolygonF rectangle (const QPointF &centre, double width, double height, double radius = 0.0);
/// An oblong hole: two half circles joined by straight sides; @p angle in degrees, anticlockwise.
QPolygonF slot (const QPointF &centre, double length, double width, double angle = 0.0);
/// A regular polygon with @p sides, inscribed in a circle of @p diameter (across the corners).
QPolygonF regularPolygon (const QPointF &centre, double diameter, int sides, double angle = 0.0);

/**
 * @brief Rounds (or chamfers) every corner of @p ring. The radius shrinks where a side is too
 *        short for it; nearly straight corners (arcs already) are left alone.
 * @param corners If not null, receives how many corners were changed.
 */
QPolygonF roundCorners (const QPolygonF &ring, double radius, bool chamfer, int *corners = nullptr);

/// A ring as a circle: its centre and diameter, if all its points are on one (8 points or more).
bool isCircle (const QPolygonF &ring, QPointF *centre = nullptr, double *diameter = nullptr);

/**
 * @brief A random, always valid part: plates with holes, profiles, polygons, stars, gears,
 *        rings, irregular blobs... between about 20 and 300 mm.
 *
 * @param name If not null, receives a short description of what was generated.
 */
Drawing randomDrawing (QRandomGenerator &rng, QString *name = nullptr);
} // namespace PartGeometry
