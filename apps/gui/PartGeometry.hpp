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

/// Fills `part.shape` from the drawing (id and copies are left untouched).
void toPart (const Drawing &drawing, nestalis::Part &part);

/**
 * @brief A random, always valid part: plates with holes, profiles, polygons, stars, gears,
 *        rings, irregular blobs... between about 20 and 300 mm.
 *
 * @param name If not null, receives a short description of what was generated.
 */
Drawing randomDrawing (QRandomGenerator &rng, QString *name = nullptr);
} // namespace PartGeometry
