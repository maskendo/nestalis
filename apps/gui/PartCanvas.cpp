#include "PartCanvas.hpp"
#include "I18n.hpp"

#include "Theme.hpp"

#include <QLocale>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QRegularExpression>
#include <QWheelEvent>
#include <QtMath>

#include <algorithm>
#include <cmath>

namespace
{
const double kPick = 8.0; // pixels

QString T (const char *utf8)
{
   return I18n::text (utf8); // in the language of the interface
}

/// A number of millimetres or degrees as people write it: no trailing zeros, at most two decimals.
QString num (double v)
{
   QString s = QLocale ().toString (v, 'f', 2);
   const QChar point = QString (QLocale ().decimalPoint ()).at (0); // a QChar in Qt 5, a QString in Qt 6
   if (s.contains (point)) {
      while (s.endsWith (QLatin1Char ('0'))) {
         s.chop (1);
      }
      if (s.endsWith (point)) {
         s.chop (1);
      }
   }
   return s == QLatin1String ("-0") ? QStringLiteral ("0") : s;
}

double distanceToSegment (const QPointF &p, const QPointF &a, const QPointF &b)
{
   const QPointF ab = b - a;
   const double len2 = QPointF::dotProduct (ab, ab);
   double t = len2 > 0.0 ? QPointF::dotProduct (p - a, ab) / len2 : 0.0;
   t = qBound (0.0, t, 1.0);
   const QPointF d = p - (a + t * ab);
   return std::hypot (d.x (), d.y ());
}

/// Angle of the segment a → b in degrees, anticlockwise from the right, as seen (Y down).
double angleOf (const QPointF &a, const QPointF &b)
{
   double deg = qRadiansToDegrees (std::atan2 (-(b.y () - a.y ()), b.x () - a.x ()));
   if (deg < 0.0) {
      deg += 360.0;
   }
   return deg >= 359.995 ? 0.0 : deg;
}
} // namespace

PartCanvas::PartCanvas (QWidget *parent)
   : QWidget (parent)
{
   setMouseTracking (true);
   setFocusPolicy (Qt::StrongFocus);
   setMinimumSize (420, 320);
   setCursor (Qt::CrossCursor);
}

// ------------------------------------------------------------------------------------ state

void PartCanvas::setDrawing (const Drawing &drawing, bool undoable)
{
   if (undoable) {
      pushUndo ();
   } else {
      undo_.clear ();
   }
   drawing_ = drawing;
   cancelPending ();
   selRing_ = selVertex_ = selMark_ = -1;
   viewTouched_ = false;
   fitView ();
   emit changed ();
   emit selectionChanged ();
}

void PartCanvas::setTool (Tool tool)
{
   if (tool_ == tool) {
      return;
   }
   cancelPending ();
   tool_ = tool;
   selRing_ = selVertex_ = selMark_ = -1;
   hoverMark_ = hoverRing_ = -1;
   measureState_ = 0;
   setCursor (tool == Tool::Edit ? Qt::ArrowCursor : tool == Tool::Erase ? Qt::PointingHandCursor : Qt::CrossCursor);
   update ();
   emit selectionChanged ();
}

void PartCanvas::setDrawingHole (bool hole)
{
   drawingHole_ = hole;
   cancelPending ();
   update ();
}

void PartCanvas::setGridStep (double mm)
{
   gridStep_ = qMax (0.1, mm);
   update ();
}

void PartCanvas::setSnap (bool on)
{
   snap_ = on;
}

void PartCanvas::setShowDimensions (bool on)
{
   showDims_ = on;
   update ();
}

void PartCanvas::pushUndo ()
{
   undo_.append (drawing_);
   if (undo_.size () > 200) {
      undo_.removeFirst ();
   }
}

void PartCanvas::undo ()
{
   if (!typed_.isEmpty ()) {
      typed_.clear (); // what was being typed goes first
      update ();
      return;
   }
   if (!pending_.isEmpty ()) {
      pending_.removeLast (); // while clicking a polygon, undo takes back the last point
      update ();
      return;
   }
   if (undo_.isEmpty ()) {
      return;
   }
   drawing_ = undo_.takeLast ();
   selRing_ = selVertex_ = selMark_ = -1;
   update ();
   emit changed ();
   emit selectionChanged ();
}

void PartCanvas::clear ()
{
   cancelPending ();
   if (drawing_.rings.isEmpty () && drawing_.marks.isEmpty ()) {
      return;
   }
   pushUndo ();
   drawing_.rings.clear ();
   drawing_.marks.clear ();
   drawing_.bends.clear ();
   selRing_ = selVertex_ = selMark_ = -1;
   update ();
   emit changed ();
   emit selectionChanged ();
}

void PartCanvas::cancelPending ()
{
   pending_.clear ();
   typed_.clear ();
   dragging_ = false;
   update ();
}

void PartCanvas::deleteSelection ()
{
   if (selMark_ >= 0 && selMark_ < drawing_.marks.size ()) {
      pushUndo ();
      drawing_.marks.remove (selMark_);
      if (selMark_ < drawing_.bends.size ()) {
         drawing_.bends.remove (selMark_);
      }
      selMark_ = -1;
      update ();
      emit changed ();
      emit selectionChanged ();
      return;
   }
   if (selRing_ < 0 || selRing_ >= drawing_.rings.size ()) {
      return;
   }
   pushUndo ();
   if (selVertex_ >= 0 && drawing_.rings[selRing_].size () > 3) {
      drawing_.rings[selRing_].remove (selVertex_);
   } else if (selRing_ == 0) {
      drawing_.rings.clear (); // without an outline there is no part
   } else {
      drawing_.rings.remove (selRing_);
   }
   selRing_ = selVertex_ = -1;
   update ();
   emit changed ();
   emit selectionChanged ();
}

void PartCanvas::commitRing (const QPolygonF &input)
{
   // Drop repeated points.
   QPolygonF ring;
   for (const QPointF &p : input) {
      if (ring.isEmpty () || ring.last () != p) {
         ring << p;
      }
   }
   if (ring.size () > 1 && ring.first () == ring.last ()) {
      ring.removeLast ();
   }
   if (ring.size () < 3) {
      emit message (T ("At least three points are needed."));
      return;
   }
   if (PartGeometry::selfIntersects (ring)) {
      emit message (T ("That outline crosses itself; it has not been added."));
      return;
   }

   if (!drawingHole_) {
      pushUndo ();
      Drawing next;
      next.rings << ring;
      // Keep the holes that are still inside the new outline, and the bend lines.
      for (int i = 1; i < drawing_.rings.size (); ++i) {
         if (PartGeometry::isInside (drawing_.rings[i], ring)) {
            next.rings << drawing_.rings[i];
         }
      }
      next.marks = drawing_.marks;
      next.bends = drawing_.bends;
      drawing_ = next;
      emit message (T ("Outline created. Now you can add holes or press “Add to the list”."));
      update ();
      emit changed ();
      emit outlineFinished ();
      return;
   }

   if (drawing_.isEmpty ()) {
      emit message (T ("Draw the outer contour first; holes go inside."));
      return;
   }
   Drawing next = drawing_;
   next.rings << ring;
   const QString problem = PartGeometry::validate (next);
   if (!problem.isEmpty ()) {
      emit message (T ("Hole not added: it must be inside the outline and must not overlap another hole."));
      return;
   }
   pushUndo ();
   drawing_ = next;
   emit message (T ("Hole added."));
   update ();
   emit changed ();
}

void PartCanvas::finishPolygon ()
{
   const QPolygonF ring = pending_;
   pending_.clear ();
   typed_.clear ();
   update ();
   commitRing (ring);
}

// ------------------------------------------------------------------------------------ changes

int PartCanvas::selectedHole () const
{
   return tool_ == Tool::Edit && selRing_ > 0 && selRing_ < drawing_.rings.size () ? selRing_ : -1;
}

QPointF PartCanvas::partCentre () const
{
   return drawing_.isEmpty () ? QPointF (100, 75) : drawing_.rings[0].boundingRect ().center ();
}

void PartCanvas::transformWith (const std::function<QPointF (const QPointF &)> &f, bool flips, const QString &partDone, const QString &holeDone)
{
   if (drawing_.isEmpty ()) {
      emit message (T ("Draw the outer contour first."));
      return;
   }
   cancelPending ();
   pushUndo ();
   const int hole = selectedHole ();
   auto apply = [&] (QPolygonF &ring) {
      for (QPointF &p : ring) {
         p = f (p);
      }
      if (flips) {
         std::reverse (ring.begin (), ring.end ()); // a mirror image keeps its sense of travel
      }
   };
   if (hole > 0) {
      apply (drawing_.rings[hole]);
      if (!PartGeometry::validate (drawing_).isEmpty ()) {
         drawing_ = undo_.takeLast ();
         emit message (T ("The hole would not fit there: nothing changed."));
         update ();
         return;
      }
   } else {
      for (QPolygonF &ring : drawing_.rings) {
         apply (ring);
      }
      for (QPolygonF &line : drawing_.marks) {
         for (QPointF &p : line) {
            p = f (p);
         }
      }
   }
   emit message (hole > 0 ? holeDone : partDone);
   update ();
   emit changed ();
}

void PartCanvas::mirror (bool leftRight)
{
   const int hole = selectedHole ();
   const QPointF c = hole > 0 ? drawing_.rings[hole].boundingRect ().center () : partCentre ();
   transformWith ([c, leftRight] (const QPointF &p) { return leftRight ? QPointF (2.0 * c.x () - p.x (), p.y ()) : QPointF (p.x (), 2.0 * c.y () - p.y ()); }, true,
                  leftRight ? T ("Part mirrored left to right.") : T ("Part mirrored top to bottom."), T ("Hole mirrored."));
}

void PartCanvas::rotate (double degrees)
{
   const int hole = selectedHole ();
   const QPointF c = hole > 0 ? drawing_.rings[hole].boundingRect ().center () : partCentre ();
   const double a = qDegreesToRadians (degrees), cs = std::cos (a), sn = std::sin (a);
   const QString turn = degrees >= 0 ? T ("%1° anticlockwise").arg (num (degrees)) : T ("%1° clockwise").arg (num (-degrees));
   transformWith (
      [c, cs, sn] (const QPointF &p) {
         const QPointF d = p - c; // anticlockwise as seen, with Y down
         return c + QPointF (d.x () * cs + d.y () * sn, -d.x () * sn + d.y () * cs);
      },
      false, T ("Part turned %1.").arg (turn), T ("Hole turned %1.").arg (turn));
}

bool PartCanvas::scaleTo (double width, double height)
{
   if (drawing_.isEmpty () || width <= 0.0 || height <= 0.0) {
      return false;
   }
   const QRectF box = drawing_.rings[0].boundingRect ();
   if (box.width () <= 0.0 || box.height () <= 0.0) {
      return false;
   }
   const double sx = width / box.width (), sy = height / box.height ();
   const QPointF o = box.topLeft ();
   const int keep = selRing_;
   selRing_ = -1; // the size is the whole part's
   transformWith ([o, sx, sy] (const QPointF &p) { return o + QPointF ((p.x () - o.x ()) * sx, (p.y () - o.y ()) * sy); }, false,
                  T ("Part resized to %1 × %2 mm.").arg (num (width), num (height)), QString ());
   selRing_ = keep;
   fitView ();
   return true;
}

int PartCanvas::roundCorners (double radius, bool chamfer, bool holesToo)
{
   if (drawing_.isEmpty () || radius <= 0.0) {
      return 0;
   }
   cancelPending ();
   pushUndo ();
   const int hole = selectedHole ();
   int total = 0;
   for (int r = 0; r < drawing_.rings.size (); ++r) {
      if (hole > 0 ? r != hole : (r > 0 && !holesToo)) {
         continue;
      }
      int corners = 0;
      drawing_.rings[r] = PartGeometry::roundCorners (drawing_.rings[r], radius, chamfer, &corners);
      total += corners;
   }
   if (total == 0 || !PartGeometry::validate (drawing_).isEmpty ()) {
      drawing_ = undo_.takeLast ();
      emit message (total == 0 ? T ("There is no corner to round there.") : T ("With that radius the holes would touch: nothing changed."));
      update ();
      return 0;
   }
   emit message ((chamfer ? T ("%1 corners chamfered.") : T ("%1 corners rounded.")).arg (total));
   update ();
   emit changed ();
   return total;
}

int PartCanvas::addHoles (const QVector<QPolygonF> &holes)
{
   if (drawing_.isEmpty ()) {
      return 0;
   }
   cancelPending ();
   pushUndo ();
   int added = 0;
   for (const QPolygonF &ring : holes) {
      Drawing next = drawing_;
      next.rings << ring;
      if (ring.size () >= 3 && PartGeometry::validate (next).isEmpty ()) {
         drawing_ = next;
         ++added;
      }
   }
   if (added == 0) {
      undo_.removeLast ();
      return 0;
   }
   update ();
   emit changed ();
   return added;
}

void PartCanvas::selectMark (int index)
{
   const int m = index >= 0 && index < drawing_.marks.size () ? index : -1;
   if (m == selMark_) {
      return;
   }
   selMark_ = m;
   if (m >= 0) {
      selRing_ = selVertex_ = -1;
   }
   update ();
   emit selectionChanged ();
}

void PartCanvas::setBendAngle (int index, double degrees)
{
   if (index < 0 || index >= drawing_.marks.size () || drawing_.bend (index) == degrees) {
      return;
   }
   pushUndo ();
   drawing_.bends.resize (drawing_.marks.size ());
   drawing_.bends[index] = std::clamp (degrees, -179.0, 179.0);
   update ();
   emit changed ();
}

void PartCanvas::addMark (const QPolygonF &line)
{
   if (line.size () < 2 || QLineF (line.first (), line.last ()).length () < 1e-6) {
      return;
   }
   pushUndo ();
   drawing_.bends.resize (drawing_.marks.size ()); // the lines before keep theirs (0 if none)
   drawing_.marks << line;
   drawing_.bends << newBendAngle_;
   emit message (T ("Bend line added: it is engraved before cutting, not cut."));
   update ();
   emit changed ();
}

bool PartCanvas::addParallelBend (int ring, int edge, double distance, double angle)
{
   if (drawing_.isEmpty () || ring < 0 || ring >= drawing_.rings.size () || edge < 0 || edge >= drawing_.rings[ring].size ()) {
      return false;
   }
   const QPolygonF &poly = drawing_.rings[ring];
   const QPointF a = poly[edge], b = poly[(edge + 1) % poly.size ()];
   const double len = QLineF (a, b).length ();
   if (len < 1e-9) {
      return false;
   }
   const QPointF d = (b - a) / len;
   QPointF n (-d.y (), d.x ());
   // Inward: into the material (for the outline), the other way for a hole's side.
   const QPointF mid = (a + b) / 2.0;
   const bool inOutline = drawing_.rings[0].containsPoint (mid + n * 0.01, Qt::OddEvenFill);
   if ((ring == 0) != inOutline) {
      n = -n;
   }
   const QPointF p = mid + n * distance;
   // Across the whole outline: from the first crossing to the last along the line.
   const QPolygonF &outline = drawing_.rings[0];
   double lo = 1e300, hi = -1e300;
   for (int i = 0; i < outline.size (); ++i) {
      const QPointF u = outline[i], v = outline[(i + 1) % outline.size ()];
      const double su = (u.x () - p.x ()) * n.x () + (u.y () - p.y ()) * n.y ();
      const double sv = (v.x () - p.x ()) * n.x () + (v.y () - p.y ()) * n.y ();
      if ((su < 0.0) != (sv < 0.0)) {
         const QPointF x = u + (v - u) * (su / (su - sv));
         const double t = (x.x () - p.x ()) * d.x () + (x.y () - p.y ()) * d.y ();
         lo = std::min (lo, t);
         hi = std::max (hi, t);
      }
   }
   if (hi - lo < 1e-6) {
      emit message (T ("At that distance the line misses the part."));
      return false;
   }
   const double keep = newBendAngle_;
   newBendAngle_ = std::clamp (angle, -179.0, 179.0);
   addMark (QPolygonF () << p + d * lo << p + d * hi);
   newBendAngle_ = keep;
   selMark_ = drawing_.marks.size () - 1;
   emit message (T ("Bend line %1 mm from the side, %2 mm long.").arg (num (distance), num (hi - lo)));
   emit selectionChanged ();
   return true;
}

void PartCanvas::startPickingSide ()
{
   if (drawing_.isEmpty ()) {
      emit message (T ("Draw the outline first."));
      return;
   }
   cancelPending ();
   pickingSide_ = true;
   setCursor (Qt::PointingHandCursor);
   emit message (T ("Click the side the bend line runs along (Esc: cancel)."));
   update ();
}

int PartCanvas::eraseAt (const QPointF &mm)
{
   const int m = markAt (toScreen (mm));
   if (m >= 0) {
      pushUndo ();
      drawing_.marks.remove (m);
      if (m < drawing_.bends.size ()) {
         drawing_.bends.remove (m);
      }
      selMark_ = hoverMark_ = -1;
      emit message (T ("Bend line removed (Ctrl+Z brings it back)."));
      update ();
      emit changed ();
      emit selectionChanged ();
      return 1;
   }
   const int r = ringAt (mm);
   if (r > 0) {
      pushUndo ();
      drawing_.rings.remove (r);
      selRing_ = selVertex_ = hoverRing_ = -1;
      emit message (T ("Hole removed (Ctrl+Z brings it back)."));
      update ();
      emit changed ();
      emit selectionChanged ();
      return 2;
   }
   if (r == 0) {
      emit message (T ("The outline is the part itself: to start again, use Clear all."));
   }
   return 0;
}

QPolygonF PartCanvas::slotRing (const QPointF &a, const QPointF &b)
{
   const QRectF box = QRectF (a, b).normalized ();
   const bool across = box.width () >= box.height (); // the round ends left and right
   const double r = (across ? box.height () : box.width ()) / 2.0;
   QPolygonF ring;
   if (r <= 0.0) {
      return ring;
   }
   int n = qBound (8, static_cast<int> (std::lround (M_PI * r / 2.0)), 32); // points on each end
   n += n % 2; // even: the end's farthest point is one of them, so the slot is as long as its box
   const QPointF c1 = across ? QPointF (box.left () + r, box.center ().y ()) : QPointF (box.center ().x (), box.top () + r);
   const QPointF c2 = across ? QPointF (box.right () - r, box.center ().y ()) : QPointF (box.center ().x (), box.bottom () - r);
   const double start = across ? M_PI / 2.0 : M_PI; // first end: the left (or top) half circle
   for (int i = 0; i <= n; ++i) {
      const double t = start + M_PI * i / n;
      ring << c1 + QPointF (r * std::cos (t), r * std::sin (t));
   }
   for (int i = 0; i <= n; ++i) {
      const double t = start + M_PI + M_PI * i / n;
      ring << c2 + QPointF (r * std::cos (t), r * std::sin (t));
   }
   // A circle when the box is square: the two ends meet.
   QPolygonF clean;
   for (const QPointF &p : ring) {
      if (clean.isEmpty () || QLineF (clean.last (), p).length () > 1e-6) {
         clean << p;
      }
   }
   if (clean.size () > 1 && QLineF (clean.first (), clean.last ()).length () < 1e-6) {
      clean.removeLast ();
   }
   return clean;
}

void PartCanvas::measure (const QPointF &a, const QPointF &b)
{
   measureA_ = a;
   measureB_ = b;
   measureState_ = 2;
   emit message (measureText ());
   update ();
}

QString PartCanvas::measureText () const
{
   if (measureState_ != 2) {
      return {};
   }
   const QPointF d = measureB_ - measureA_;
   return T ("%1 mm · ΔX %2 · ΔY %3 · ∠ %4°").arg (num (std::hypot (d.x (), d.y ())), num (std::fabs (d.x ())), num (std::fabs (d.y ())),
                                                    num (angleOf (measureA_, measureB_)));
}

bool PartCanvas::hasSelection () const
{
   return (selMark_ >= 0 && selMark_ < drawing_.marks.size ()) || (selRing_ >= 0 && selRing_ < drawing_.rings.size ());
}

// ------------------------------------------------------------------------------------ view

QPointF PartCanvas::toWorld (const QPointF &screen) const
{
   return origin_ + screen / scale_;
}

QPointF PartCanvas::toScreen (const QPointF &world) const
{
   return (world - origin_) * scale_;
}

QPointF PartCanvas::snapped (const QPointF &world) const
{
   const double step = snap_ ? gridStep_ : 0.1;
   return QPointF (std::round (world.x () / step) * step, std::round (world.y () / step) * step);
}

QPointF PartCanvas::pick (const QPointF &screen, int *kind) const
{
   double best = kPick;
   int found = 0;
   QPointF at;
   auto consider = [&] (const QPointF &world, int what) {
      const QPointF d = toScreen (world) - screen;
      const double dist = std::hypot (d.x (), d.y ());
      // A point beats the middle of a side or a centre at the same distance.
      if (dist < best || (dist <= best && what == 1 && found != 1)) {
         best = dist;
         at = world;
         found = what;
      }
   };
   // Moving a whole outline or line: the grid only, the pieces would snap to themselves.
   const bool movingWhole = tool_ == Tool::Edit && dragging_ && selVertex_ < 0;
   if (!movingWhole) {
      for (int r = 0; r < drawing_.rings.size (); ++r) {
         const QPolygonF &ring = drawing_.rings[r];
         for (int i = 0; i < ring.size (); ++i) {
            if (tool_ == Tool::Edit && dragging_ && r == selRing_ && i == selVertex_) {
               continue; // the point being dragged
            }
            consider (ring[i], 1);
            const QPointF next = ring[(i + 1) % ring.size ()];
            if (QLineF (ring[i], next).length () * scale_ > 3.0 * kPick) {
               consider ((ring[i] + next) / 2.0, 2);
            }
         }
         QPointF c;
         if (r > 0 && PartGeometry::isCircle (ring, &c)) {
            consider (c, 3);
         }
      }
      for (const QPolygonF &line : drawing_.marks) {
         consider (line.first (), 1);
         consider (line.last (), 1);
      }
      for (const QPointF &p : pending_) {
         consider (p, 1);
      }
   }
   if (kind) {
      *kind = found;
   }
   return found ? at : snapped (toWorld (screen));
}

QPointF PartCanvas::constrained (const QPointF &from, const QPointF &to) const
{
   const QPointF d = to - from;
   double len = std::hypot (d.x (), d.y ());
   if (len < 1e-9) {
      return to;
   }
   const double step = M_PI / 12.0; // 15°
   const double a = std::round (std::atan2 (-d.y (), d.x ()) / step) * step;
   if (snap_) {
      len = std::max (gridStep_, std::round (len / gridStep_) * gridStep_);
   }
   return from + QPointF (len * std::cos (a), -len * std::sin (a));
}

bool PartCanvas::applyTyped ()
{
   const QStringList parts = typed_.split (QRegularExpression (QStringLiteral ("[;\\s]+")), Qt::SkipEmptyParts);
   QVector<double> values;
   for (QString part : parts) {
      bool ok = false;
      const double v = part.replace (QLatin1Char (','), QLatin1Char ('.')).toDouble (&ok);
      if (!ok) {
         emit message (T ("Type a length, or X;Y (the first point), or dX;dY from the last point."));
         return false;
      }
      values << v;
   }
   QPointF next;
   if (values.size () == 2) {
      next = pending_.isEmpty () ? QPointF (values[0], values[1]) : pending_.last () + QPointF (values[0], values[1]);
   } else if (values.size () == 1 && !pending_.isEmpty ()) {
      if (values[0] <= 0.0) {
         return false;
      }
      // Along the line to the cursor (at 15° steps with Shift), or to the right.
      QPointF d = cursor_ - pending_.last ();
      double len = std::hypot (d.x (), d.y ());
      if (len < 1e-9) {
         d = QPointF (1, 0);
         len = 1.0;
      }
      next = pending_.last () + d * (values[0] / len);
   } else {
      emit message (pending_.isEmpty () ? T ("Type the first point as X;Y (for example 0;0) and press Enter.")
                                        : T ("Type a length, or X;Y (the first point), or dX;dY from the last point."));
      return false;
   }
   typed_.clear ();
   if (pending_.size () >= 3 && QLineF (next, pending_.first ()).length () < 1e-6) {
      finishPolygon (); // back to the first point: closed
      return true;
   }
   if (pending_.isEmpty () || QLineF (pending_.last (), next).length () > 1e-9) {
      pending_ << next;
   }
   update ();
   return true;
}

void PartCanvas::fitView ()
{
   QRectF box (0, 0, 200, 150); // an empty drawing shows a comfortable working area
   if (!drawing_.isEmpty ()) {
      box = drawing_.rings[0].boundingRect ();
   }
   const double pad = qMax (10.0, 0.15 * qMax (box.width (), box.height ()));
   box.adjust (-pad, -pad, pad, pad);
   if (width () <= 0 || height () <= 0 || box.width () <= 0 || box.height () <= 0) {
      return;
   }
   scale_ = qBound (0.05, qMin (width () / box.width (), height () / box.height ()), 200.0);
   origin_ = box.center () - QPointF (width (), height ()) / (2.0 * scale_);
   update ();
}

void PartCanvas::resizeEvent (QResizeEvent *event)
{
   QWidget::resizeEvent (event);
   if (!viewTouched_) {
      fitView ();
   }
}

void PartCanvas::wheelEvent (QWheelEvent *event)
{
   const double steps = event->angleDelta ().y () / 120.0;
   if (steps == 0.0) {
      return;
   }
   const QPointF anchorScreen = event->position ();
   const QPointF anchorWorld = toWorld (anchorScreen);
   scale_ = qBound (0.05, scale_ * std::pow (1.2, steps), 200.0);
   origin_ = anchorWorld - anchorScreen / scale_; // the point under the cursor stays put
   viewTouched_ = true;
   update ();
   event->accept ();
}

// ------------------------------------------------------------------------------------ picking

bool PartCanvas::vertexAt (const QPointF &screen, int &ring, int &index) const
{
   double best = kPick;
   bool found = false;
   for (int r = 0; r < drawing_.rings.size (); ++r) {
      for (int i = 0; i < drawing_.rings[r].size (); ++i) {
         const QPointF d = toScreen (drawing_.rings[r][i]) - screen;
         const double dist = std::hypot (d.x (), d.y ());
         if (dist <= best) {
            best = dist;
            ring = r;
            index = i;
            found = true;
         }
      }
   }
   return found;
}

int PartCanvas::ringAt (const QPointF &world) const
{
   for (int r = 1; r < drawing_.rings.size (); ++r) {
      if (drawing_.rings[r].containsPoint (world, Qt::OddEvenFill)) {
         return r;
      }
   }
   if (!drawing_.isEmpty () && drawing_.rings[0].containsPoint (world, Qt::OddEvenFill)) {
      return 0;
   }
   return -1;
}

bool PartCanvas::edgeAt (const QPointF &screen, int &ring, int &index) const
{
   double best = kPick;
   bool found = false;
   for (int r = 0; r < drawing_.rings.size (); ++r) {
      const QPolygonF &poly = drawing_.rings[r];
      for (int i = 0; i < poly.size (); ++i) {
         const double dist = distanceToSegment (screen, toScreen (poly[i]), toScreen (poly[(i + 1) % poly.size ()]));
         if (dist <= best) {
            best = dist;
            ring = r;
            index = i;
            found = true;
         }
      }
   }
   return found;
}

int PartCanvas::markAt (const QPointF &screen) const
{
   double best = kPick;
   int found = -1;
   for (int m = 0; m < drawing_.marks.size (); ++m) {
      const QPolygonF &line = drawing_.marks[m];
      for (int i = 0; i + 1 < line.size (); ++i) {
         const double dist = distanceToSegment (screen, toScreen (line[i]), toScreen (line[i + 1]));
         if (dist <= best) {
            best = dist;
            found = m;
         }
      }
   }
   return found;
}

// ------------------------------------------------------------------------------------ mouse

void PartCanvas::mousePressEvent (QMouseEvent *event)
{
   setFocus ();
   const QPointF screen = event->pos ();
   QPointF world = pick (screen, &snapKind_);
   const bool shift = event->modifiers () & Qt::ShiftModifier;

   // Pan: middle button, or left button with Ctrl.
   if (event->button () == Qt::MiddleButton || (event->button () == Qt::LeftButton && (event->modifiers () & Qt::ControlModifier))) {
      panning_ = true;
      panLast_ = event->pos ();
      setCursor (Qt::ClosedHandCursor);
      return;
   }

   if (event->button () == Qt::RightButton) {
      if (tool_ == Tool::Polygon && !pending_.isEmpty ()) {
         pending_.removeLast (); // take back the last point
         update ();
      } else if (tool_ == Tool::Edit) {
         int r = -1, i = -1;
         if (vertexAt (screen, r, i)) {
            if (drawing_.rings[r].size () > 3) {
               pushUndo ();
               drawing_.rings[r].remove (i);
               selRing_ = selVertex_ = -1;
               update ();
               emit changed ();
               emit selectionChanged ();
            } else {
               emit message (T ("An outline needs at least three points."));
            }
         } else if (const int m = markAt (screen); m >= 0) {
            pushUndo ();
            drawing_.marks.remove (m);
            if (m < drawing_.bends.size ()) {
               drawing_.bends.remove (m);
            }
            selMark_ = -1;
            emit message (T ("Bend line removed."));
            update ();
            emit changed ();
            emit selectionChanged ();
         }
      }
      return;
   }
   if (event->button () != Qt::LeftButton) {
      return;
   }
   if (pickingSide_) {
      int r = -1, i = -1;
      if (edgeAt (screen, r, i)) {
         pickingSide_ = false;
         hoverEdgeRing_ = hoverEdge_ = -1;
         setCursor (tool_ == Tool::Edit ? Qt::ArrowCursor : Qt::CrossCursor);
         update ();
         emit sidePicked (r, i);
      } else {
         emit message (T ("Click right on a side of the outline (Esc: cancel)."));
      }
      return;
   }

   switch (tool_) {
      case Tool::Erase:
         eraseAt (toWorld (screen));
         break;
      case Tool::Measure:
         if (measureState_ == 1) {
            measure (measureA_, world);
         } else {
            measureA_ = world;
            measureState_ = 1;
            emit message (T ("Now the second point."));
            update ();
         }
         break;
      case Tool::Polygon: {
         // Clicking on the first point closes the polygon.
         if (pending_.size () >= 3) {
            const QPointF d = toScreen (pending_.first ()) - screen;
            if (std::hypot (d.x (), d.y ()) <= kPick + 2) {
               finishPolygon ();
               return;
            }
         }
         if (shift && !pending_.isEmpty ()) {
            world = constrained (pending_.last (), snapped (toWorld (screen)));
         }
         if (pending_.isEmpty () || pending_.last () != world) {
            pending_ << world;
         }
         typed_.clear ();
         update ();
         break;
      }
      case Tool::Rectangle:
      case Tool::Circle:
      case Tool::Slot:
      case Tool::Bend:
         dragging_ = true;
         dragStart_ = world;
         cursor_ = world;
         update ();
         break;
      case Tool::Edit: {
         int r = -1, i = -1;
         selMark_ = -1;
         if (vertexAt (screen, r, i)) {
            selRing_ = r;
            selVertex_ = i;
         } else if (const int m = markAt (screen); m >= 0) {
            selRing_ = selVertex_ = -1;
            selMark_ = m;
         } else {
            selRing_ = ringAt (toWorld (screen));
            selVertex_ = -1;
         }
         dragging_ = selRing_ >= 0 || selMark_ >= 0;
         moved_ = false;
         moveLast_ = snapped (toWorld (screen));
         update ();
         emit selectionChanged ();
         break;
      }
   }
}

void PartCanvas::mouseMoveEvent (QMouseEvent *event)
{
   const QPointF screen = event->pos ();
   if (panning_) {
      origin_ -= QPointF (event->pos () - panLast_) / scale_;
      panLast_ = event->pos ();
      viewTouched_ = true;
      update ();
      return;
   }

   QPointF world = pick (screen, &snapKind_);
   if (event->modifiers () & Qt::ShiftModifier) {
      const bool fromPending = tool_ == Tool::Polygon && !pending_.isEmpty ();
      const bool fromStart = dragging_ && tool_ == Tool::Bend;
      if (fromPending || fromStart) {
         world = constrained (fromPending ? pending_.last () : dragStart_, snapped (toWorld (screen)));
         snapKind_ = 0;
      }
   }
   cursor_ = world;
   emit cursorMoved (world.x (), world.y ());
   if (tool_ == Tool::Erase && !dragging_) {
      // What a click would remove: a bend line near the cursor, else the hole it is in.
      const int m = markAt (screen);
      const int r = m >= 0 ? -1 : ringAt (toWorld (screen));
      hoverMark_ = m;
      hoverRing_ = r > 0 ? r : -1;
   }
   if (pickingSide_) {
      int r = -1, i = -1;
      hoverEdgeRing_ = hoverEdge_ = -1;
      if (edgeAt (screen, r, i)) {
         hoverEdgeRing_ = r;
         hoverEdge_ = i;
      }
   }

   if (tool_ == Tool::Edit && dragging_) {
      // Whole outlines and lines move by grid steps; a point goes where it snaps.
      const QPointF target = selVertex_ >= 0 ? world : snapped (toWorld (screen));
      const QPointF delta = target - moveLast_;
      if (!delta.isNull ()) {
         if (!moved_) {
            pushUndo ();
            moved_ = true;
         }
         if (selMark_ >= 0 && selMark_ < drawing_.marks.size ()) {
            drawing_.marks[selMark_].translate (delta);
         } else if (selRing_ >= 0 && selRing_ < drawing_.rings.size ()) {
            if (selVertex_ >= 0) {
               drawing_.rings[selRing_][selVertex_] = world;
            } else if (selRing_ == 0) {
               for (QPolygonF &ring : drawing_.rings) { // moving the outline moves the whole part
                  ring.translate (delta);
               }
               for (QPolygonF &line : drawing_.marks) {
                  line.translate (delta);
               }
            } else {
               drawing_.rings[selRing_].translate (delta);
            }
         }
         moveLast_ = target;
         emit changed ();
      }
   }
   update ();
}

void PartCanvas::mouseReleaseEvent (QMouseEvent *event)
{
   if (panning_ && (event->button () == Qt::MiddleButton || event->button () == Qt::LeftButton)) {
      panning_ = false;
      setCursor (tool_ == Tool::Edit ? Qt::ArrowCursor : Qt::CrossCursor);
      return;
   }
   if (event->button () != Qt::LeftButton || !dragging_) {
      return;
   }
   dragging_ = false;
   const QPointF world = cursor_; // where the last move left it: snapped, or at 15° with Shift

   if (tool_ == Tool::Rectangle) {
      const QRectF rect = QRectF (dragStart_, world).normalized ();
      if (rect.width () > 0 && rect.height () > 0) {
         commitRing (QPolygonF () << rect.topLeft () << rect.topRight () << rect.bottomRight () << rect.bottomLeft ());
      }
   } else if (tool_ == Tool::Circle) {
      const double radius = std::hypot (world.x () - dragStart_.x (), world.y () - dragStart_.y ());
      if (radius > 0) {
         const int n = qBound (16, static_cast<int> (std::lround (2.0 * M_PI * radius / 4.0)), 64);
         QPolygonF ring;
         for (int i = 0; i < n; ++i) {
            const double a = 2.0 * M_PI * i / n;
            ring << QPointF (dragStart_.x () + radius * std::cos (a), dragStart_.y () + radius * std::sin (a));
         }
         commitRing (ring);
      }
   } else if (tool_ == Tool::Slot) {
      const QPolygonF slot = slotRing (dragStart_, world);
      if (slot.size () >= 3) {
         commitRing (slot);
      }
   } else if (tool_ == Tool::Bend) {
      // A click (no drag) on a side of the outline: a bend line parallel to it.
      int r = -1, i = -1;
      const QPointF a = toScreen (dragStart_), b = event->pos ();
      if (std::hypot (a.x () - b.x (), a.y () - b.y ()) < 4.0 && edgeAt (b, r, i)) {
         update ();
         emit sidePicked (r, i);
         return;
      }
      addMark (QPolygonF () << dragStart_ << world);
   } else if (tool_ == Tool::Edit && moved_) {
      const QString problem = PartGeometry::validate (drawing_);
      if (!problem.isEmpty ()) {
         emit message (problem + T (" Fix it or press Undo."));
      }
   }
   update ();
}

void PartCanvas::mouseDoubleClickEvent (QMouseEvent *event)
{
   if (event->button () != Qt::LeftButton) {
      return;
   }
   if (tool_ == Tool::Polygon) {
      // The first click of the double click already added the point.
      if (pending_.size () >= 3) {
         finishPolygon ();
      }
      return;
   }
   if (tool_ == Tool::Edit) {
      int r = -1, i = -1;
      if (!vertexAt (event->pos (), r, i) && edgeAt (event->pos (), r, i)) {
         pushUndo ();
         drawing_.rings[r].insert (i + 1, snapped (toWorld (event->pos ())));
         selRing_ = r;
         selVertex_ = i + 1;
         selMark_ = -1;
         update ();
         emit changed ();
         emit selectionChanged ();
      }
   }
}

void PartCanvas::keyPressEvent (QKeyEvent *event)
{
   // While drawing a polygon, numbers are typed: a length, X;Y or dX;dY.
   if (tool_ == Tool::Polygon && !(event->modifiers () & (Qt::ControlModifier | Qt::AltModifier))) {
      const QString text = event->text ();
      static const QString accepted = QStringLiteral ("0123456789.,;- ");
      if (text.size () == 1 && accepted.contains (text[0]) && !(text[0] == QLatin1Char (' ') && typed_.isEmpty ())) {
         typed_ += text;
         update ();
         return;
      }
   }
   switch (event->key ()) {
      case Qt::Key_Return:
      case Qt::Key_Enter:
         if (tool_ == Tool::Polygon && !typed_.trimmed ().isEmpty ()) {
            applyTyped ();
            return;
         }
         if (tool_ == Tool::Polygon && pending_.size () >= 3) {
            finishPolygon ();
            return;
         }
         break;
      case Qt::Key_Escape:
         if (pickingSide_) {
            pickingSide_ = false;
            hoverEdgeRing_ = hoverEdge_ = -1;
            setCursor (tool_ == Tool::Edit ? Qt::ArrowCursor : Qt::CrossCursor);
            emit message (T ("Cancelled."));
            update ();
            return;
         }
         if (tool_ == Tool::Measure && measureState_ != 0) {
            measureState_ = 0;
            update ();
            return;
         }
         if (!typed_.isEmpty ()) {
            typed_.clear ();
            update ();
            return;
         }
         if (!pending_.isEmpty () || dragging_) {
            cancelPending ();
            return;
         }
         break;
      case Qt::Key_Backspace:
         if (!typed_.isEmpty ()) {
            typed_.chop (1);
            update ();
            return;
         }
         if (!pending_.isEmpty ()) {
            pending_.removeLast ();
            update ();
            return;
         }
         break;
      case Qt::Key_Delete:
         if (tool_ == Tool::Edit) {
            deleteSelection ();
            return;
         }
         break;
      case Qt::Key_Left:
      case Qt::Key_Right:
      case Qt::Key_Up:
      case Qt::Key_Down:
         // The selection moves by one grid step (ten with Shift).
         if (tool_ == Tool::Edit && !dragging_ && (selMark_ >= 0 || selRing_ >= 0)) {
            const double d = gridStep_ * ((event->modifiers () & Qt::ShiftModifier) ? 10.0 : 1.0);
            const QPointF delta = event->key () == Qt::Key_Left ? QPointF (-d, 0)
                                  : event->key () == Qt::Key_Right ? QPointF (d, 0)
                                  : event->key () == Qt::Key_Up   ? QPointF (0, -d)
                                                                  : QPointF (0, d);
            pushUndo ();
            if (selMark_ >= 0 && selMark_ < drawing_.marks.size ()) {
               drawing_.marks[selMark_].translate (delta);
            } else if (selRing_ < drawing_.rings.size ()) {
               if (selVertex_ >= 0) {
                  drawing_.rings[selRing_][selVertex_] += delta;
               } else if (selRing_ == 0) {
                  for (QPolygonF &ring : drawing_.rings) {
                     ring.translate (delta);
                  }
                  for (QPolygonF &line : drawing_.marks) {
                     line.translate (delta);
                  }
               } else {
                  drawing_.rings[selRing_].translate (delta);
               }
            }
            const QString problem = PartGeometry::validate (drawing_);
            emit message (problem.isEmpty () ? QString () : problem + T (" Fix it or press Undo."));
            update ();
            emit changed ();
            return;
         }
         break;
      default:
         break;
   }
   QWidget::keyPressEvent (event);
}

// ------------------------------------------------------------------------------------ painting

void PartCanvas::paintEvent (QPaintEvent *)
{
   QPainter painter (this);
   const Theme::Palette &tc = Theme::colors ();
   painter.fillRect (rect (), tc.canvas);

   // ---- grid: the step doubles until the lines are far enough apart to be useful
   double step = gridStep_;
   for (double multiple : {1.0, 2.0, 5.0, 10.0, 20.0, 50.0, 100.0, 200.0, 500.0, 1000.0}) {
      step = gridStep_ * multiple;
      if (step * scale_ >= 8.0) {
         break;
      }
   }
   const QPointF topLeft = toWorld (QPointF (0, 0)), bottomRight = toWorld (QPointF (width (), height ()));
   const QColor minor = tc.gridMinor, major = tc.gridMajor, axis = tc.gridAxis;
   for (double x = std::floor (topLeft.x () / step) * step; x <= bottomRight.x (); x += step) {
      const long k = std::lround (x / step);
      painter.setPen (k == 0 ? axis : (k % 5 == 0 ? major : minor));
      const double sx = std::round (toScreen (QPointF (x, 0)).x ()) + 0.5;
      painter.drawLine (QPointF (sx, 0), QPointF (sx, height ()));
   }
   for (double y = std::floor (topLeft.y () / step) * step; y <= bottomRight.y (); y += step) {
      const long k = std::lround (y / step);
      painter.setPen (k == 0 ? axis : (k % 5 == 0 ? major : minor));
      const double sy = std::round (toScreen (QPointF (0, y)).y ()) + 0.5;
      painter.drawLine (QPointF (0, sy), QPointF (width (), sy));
   }

   painter.setRenderHint (QPainter::Antialiasing, true);

   // ---- the part
   const bool valid = drawing_.isEmpty () || PartGeometry::validate (drawing_).isEmpty ();
   if (!drawing_.rings.isEmpty ()) {
      QPainterPath path;
      path.setFillRule (Qt::OddEvenFill);
      for (const QPolygonF &ring : drawing_.rings) {
         QPolygonF screen;
         for (const QPointF &p : ring) {
            screen << toScreen (p);
         }
         path.addPolygon (screen);
         path.closeSubpath ();
      }
      painter.setPen (QPen (valid ? tc.shapeStroke : tc.invalidStroke, 1.6));
      painter.setBrush (valid ? tc.shapeFill : tc.invalidFill);
      painter.drawPath (path);
   }

   // ---- bend lines: dashed, as on the sheet
   for (int m = 0; m < drawing_.marks.size (); ++m) {
      QPolygonF screen;
      for (const QPointF &p : drawing_.marks[m]) {
         screen << toScreen (p);
      }
      const bool selected = tool_ == Tool::Edit && m == selMark_;
      QPen pen (selected ? tc.text : tc.warning, selected ? 2.6 : 1.8, Qt::DashLine);
      pen.setDashPattern ({5.0, 3.0});
      painter.setPen (pen);
      painter.setBrush (Qt::NoBrush);
      painter.drawPolyline (screen);
   }

   // ---- edit handles
   if (tool_ == Tool::Edit) {
      for (int r = 0; r < drawing_.rings.size (); ++r) {
         if (r == selRing_ && selVertex_ < 0) {
            QPolygonF screen;
            for (const QPointF &p : drawing_.rings[r]) {
               screen << toScreen (p);
            }
            painter.setPen (QPen (tc.warning, 2.4));
            painter.setBrush (Qt::NoBrush);
            painter.drawPolygon (screen);
         }
         for (int i = 0; i < drawing_.rings[r].size (); ++i) {
            const bool selected = r == selRing_ && i == selVertex_;
            painter.setPen (QPen (tc.shapeStroke, 1.2));
            painter.setBrush (selected ? tc.warning : tc.canvas);
            const QPointF c = toScreen (drawing_.rings[r][i]);
            painter.drawRect (QRectF (c.x () - 3.5, c.y () - 3.5, 7, 7));
         }
      }
   }

   // ---- dimensions: the size of the part and the diameter of round holes
   if (showDims_ && !drawing_.isEmpty ()) {
      const QRectF box = drawing_.rings[0].boundingRect ();
      const QPointF a = toScreen (box.topLeft ()), b = toScreen (box.bottomRight ());
      QPen pen (tc.muted, 1.0);
      painter.setPen (pen);
      painter.setBrush (tc.muted);
      auto arrow = [&] (const QPointF &tip, const QPointF &dir) {
         const QPointF n (-dir.y (), dir.x ());
         painter.drawPolygon (QPolygonF () << tip << tip - dir * 7.0 + n * 2.6 << tip - dir * 7.0 - n * 2.6);
      };
      QFont small = font ();
      small.setPointSizeF (small.pointSizeF () * 0.92);
      painter.setFont (small);
      const QFontMetricsF fm (small);
      // width, under the part
      const double y = b.y () + 22.0;
      painter.drawLine (QPointF (a.x (), b.y () + 4), QPointF (a.x (), y + 5));
      painter.drawLine (QPointF (b.x (), b.y () + 4), QPointF (b.x (), y + 5));
      painter.drawLine (QPointF (a.x (), y), QPointF (b.x (), y));
      arrow (QPointF (a.x (), y), QPointF (-1, 0));
      arrow (QPointF (b.x (), y), QPointF (1, 0));
      const QString w = T ("%1 mm").arg (num (box.width ()));
      painter.setPen (tc.text);
      painter.drawText (QPointF ((a.x () + b.x ()) / 2.0 - fm.horizontalAdvance (w) / 2.0, y - 5.0), w);
      // height, right of the part
      painter.setPen (pen);
      const double x = b.x () + 22.0;
      painter.drawLine (QPointF (b.x () + 4, a.y ()), QPointF (x + 5, a.y ()));
      painter.drawLine (QPointF (b.x () + 4, b.y ()), QPointF (x + 5, b.y ()));
      painter.drawLine (QPointF (x, a.y ()), QPointF (x, b.y ()));
      arrow (QPointF (x, a.y ()), QPointF (0, -1));
      arrow (QPointF (x, b.y ()), QPointF (0, 1));
      const QString h = T ("%1 mm").arg (num (box.height ()));
      painter.save ();
      painter.translate (x + 5.0 + fm.ascent (), (a.y () + b.y ()) / 2.0 + fm.horizontalAdvance (h) / 2.0);
      painter.rotate (-90.0);
      painter.setPen (tc.text);
      painter.drawText (QPointF (0, 0), h);
      painter.restore ();
      // round holes: their diameter
      for (int r = 1; r < drawing_.rings.size (); ++r) {
         QPointF c;
         double d = 0.0;
         if (PartGeometry::isCircle (drawing_.rings[r], &c, &d) && d * scale_ > 18.0) {
            const QString text = T ("Ø %1").arg (num (d));
            const QPointF s = toScreen (c);
            const QRectF label (s.x () - fm.horizontalAdvance (text) / 2.0 - 3, s.y () - fm.height () / 2.0 - 1, fm.horizontalAdvance (text) + 6, fm.height () + 2);
            painter.setPen (Qt::NoPen);
            QColor back = tc.canvas;
            back.setAlpha (200);
            painter.setBrush (back);
            painter.drawRoundedRect (label, 3, 3);
            painter.setPen (tc.text);
            painter.drawText (label, Qt::AlignCenter, text);
         }
      }
      painter.setBrush (Qt::NoBrush);
   }

   // ---- shape being drawn
   const QColor ghost = drawingHole_ ? tc.warning : tc.shapeStroke;
   QPen dashed (ghost, 1.4, Qt::DashLine);
   painter.setBrush (Qt::NoBrush);
   QString live; // what is being drawn, measured, next to the cursor
   if (tool_ == Tool::Polygon && !pending_.isEmpty ()) {
      QPolygonF screen;
      for (const QPointF &p : pending_) {
         screen << toScreen (p);
      }
      painter.setPen (QPen (ghost, 1.6));
      painter.drawPolyline (screen);
      painter.setPen (dashed);
      painter.drawLine (screen.last (), toScreen (cursor_));
      if (pending_.size () >= 2) {
         painter.drawLine (toScreen (cursor_), screen.first ());
      }
      painter.setPen (QPen (ghost, 1.2));
      for (int i = 0; i < screen.size (); ++i) {
         painter.setBrush (i == 0 ? ghost : tc.canvas);
         painter.drawEllipse (screen[i], i == 0 ? 5.0 : 3.5, i == 0 ? 5.0 : 3.5);
      }
      live = T ("%1 mm  ∠ %2°").arg (num (QLineF (pending_.last (), cursor_).length ()), num (angleOf (pending_.last (), cursor_)));
   } else if (dragging_ && tool_ == Tool::Rectangle) {
      painter.setPen (dashed);
      painter.drawRect (QRectF (toScreen (dragStart_), toScreen (cursor_)).normalized ());
      live = T ("%1 × %2 mm").arg (QLocale ().toString (std::fabs (cursor_.x () - dragStart_.x ()), 'f', 1)).arg (QLocale ().toString (std::fabs (cursor_.y () - dragStart_.y ()), 'f', 1));
   } else if (dragging_ && tool_ == Tool::Circle) {
      const double radius = std::hypot (cursor_.x () - dragStart_.x (), cursor_.y () - dragStart_.y ()) * scale_;
      painter.setPen (dashed);
      painter.drawEllipse (toScreen (dragStart_), radius, radius);
      live = T ("Ø %1 mm").arg (QLocale ().toString (2.0 * std::hypot (cursor_.x () - dragStart_.x (), cursor_.y () - dragStart_.y ()), 'f', 1));
   } else if (dragging_ && tool_ == Tool::Slot) {
      QPolygonF screen;
      for (const QPointF &p : slotRing (dragStart_, cursor_)) {
         screen << toScreen (p);
      }
      painter.setPen (dashed);
      painter.drawPolygon (screen);
      const QRectF box = QRectF (dragStart_, cursor_).normalized ();
      live = T ("slot %1 × %2 mm").arg (num (std::max (box.width (), box.height ())), num (std::min (box.width (), box.height ())));
   } else if (dragging_ && tool_ == Tool::Bend) {
      QPen pen (tc.warning, 1.8, Qt::DashLine);
      pen.setDashPattern ({5.0, 3.0});
      painter.setPen (pen);
      painter.drawLine (toScreen (dragStart_), toScreen (cursor_));
      live = T ("%1 mm  ∠ %2°").arg (num (QLineF (dragStart_, cursor_).length ()), num (angleOf (dragStart_, cursor_)));
   }
   // ---- erase: what a click removes, in red
   if (tool_ == Tool::Erase) {
      QPen red (tc.danger, 3.0);
      painter.setBrush (Qt::NoBrush);
      if (hoverMark_ >= 0 && hoverMark_ < drawing_.marks.size ()) {
         QPolygonF screen;
         for (const QPointF &p : drawing_.marks[hoverMark_]) {
            screen << toScreen (p);
         }
         painter.setPen (red);
         painter.drawPolyline (screen);
         live = T ("Click: remove this bend line");
      } else if (hoverRing_ > 0 && hoverRing_ < drawing_.rings.size ()) {
         QPolygonF screen;
         for (const QPointF &p : drawing_.rings[hoverRing_]) {
            screen << toScreen (p);
         }
         QColor fill = tc.danger;
         fill.setAlpha (60);
         painter.setPen (red);
         painter.setBrush (fill);
         painter.drawPolygon (screen);
         painter.setBrush (Qt::NoBrush);
         live = T ("Click: remove this hole");
      }
   }
   // ---- a side to pick: lit under the cursor
   if (pickingSide_ && hoverEdgeRing_ >= 0 && hoverEdgeRing_ < drawing_.rings.size ()) {
      const QPolygonF &poly = drawing_.rings[hoverEdgeRing_];
      if (hoverEdge_ >= 0 && hoverEdge_ < poly.size ()) {
         painter.setPen (QPen (tc.accent, 4.0, Qt::SolidLine, Qt::RoundCap));
         painter.drawLine (toScreen (poly[hoverEdge_]), toScreen (poly[(hoverEdge_ + 1) % poly.size ()]));
      }
   }
   // ---- measure: the line, its figures; a round hole's diameter under the cursor
   if (tool_ == Tool::Measure) {
      if (measureState_ >= 1) {
         const QPointF a = toScreen (measureA_), b = toScreen (measureState_ == 2 ? measureB_ : cursor_);
         painter.setPen (QPen (tc.accent, 1.8));
         painter.setBrush (tc.accent);
         painter.drawLine (a, b);
         painter.drawEllipse (a, 3.5, 3.5);
         painter.drawEllipse (b, 3.5, 3.5);
         QPen thin (tc.muted, 1.0, Qt::DotLine);
         painter.setPen (thin);
         painter.drawLine (a, QPointF (b.x (), a.y ()));
         painter.drawLine (QPointF (b.x (), a.y ()), b);
         painter.setBrush (Qt::NoBrush);
         const QPointF to = measureState_ == 2 ? measureB_ : cursor_;
         const QPointF d = to - measureA_;
         const QString text = T ("%1 mm · ΔX %2 · ΔY %3 · ∠ %4°").arg (num (std::hypot (d.x (), d.y ())), num (std::fabs (d.x ())),
                                                                       num (std::fabs (d.y ())), num (angleOf (measureA_, to)));
         if (measureState_ == 2) {
            const QFontMetricsF fm (font ());
            const QPointF at = (a + b) / 2.0 + QPointF (10, -10);
            const QRectF box (at.x () - 4, at.y () - fm.ascent () - 3, fm.horizontalAdvance (text) + 8, fm.height () + 6);
            QColor back = tc.canvas;
            back.setAlpha (225);
            painter.setPen (QPen (tc.accent, 1.0));
            painter.setBrush (back);
            painter.drawRoundedRect (box, 4, 4);
            painter.setPen (tc.text);
            painter.drawText (at, text);
            painter.setBrush (Qt::NoBrush);
         } else {
            live = text;
         }
      }
      if (measureState_ != 1) {
         const int r = ringAt (cursor_);
         QPointF c;
         double dia = 0.0;
         if (r > 0 && PartGeometry::isCircle (drawing_.rings[r], &c, &dia)) {
            live = T ("Ø %1 mm · centre %2; %3").arg (num (dia), num (c.x ()), num (c.y ()));
         }
      }
   }
   if (tool_ == Tool::Polygon && !typed_.isEmpty ()) {
      live = (live.isEmpty () ? QString () : live + QStringLiteral ("   ")) + QStringLiteral ("⌨ ") + typed_ + QStringLiteral ("▏");
   }

   // ---- what the cursor snapped to
   if (snapKind_ != 0 && !panning_ && tool_ != Tool::Edit && tool_ != Tool::Erase) {
      const QPointF s = toScreen (cursor_);
      painter.setPen (QPen (tc.accent, 1.6));
      painter.setBrush (Qt::NoBrush);
      if (snapKind_ == 1) {
         painter.drawRect (QRectF (s.x () - 5, s.y () - 5, 10, 10));
      } else if (snapKind_ == 2) {
         painter.drawPolygon (QPolygonF () << s + QPointF (0, -6) << s + QPointF (5.5, 4) << s + QPointF (-5.5, 4));
      } else {
         painter.drawEllipse (s, 5.5, 5.5);
         painter.drawLine (s + QPointF (-3, 0), s + QPointF (3, 0));
         painter.drawLine (s + QPointF (0, -3), s + QPointF (0, 3));
      }
   }

   // ---- size of what is being drawn, next to the cursor
   if (!live.isEmpty ()) {
      const QPointF at = toScreen (cursor_) + QPointF (14, -10);
      const QFontMetricsF fm (font ());
      const QRectF box (at.x () - 4, at.y () - fm.ascent () - 3, fm.horizontalAdvance (live) + 8, fm.height () + 6);
      QColor back = tc.canvas;
      back.setAlpha (215);
      painter.setPen (Qt::NoPen);
      painter.setBrush (back);
      painter.drawRoundedRect (box, 4, 4);
      painter.setPen (tc.text);
      painter.drawText (at, live);
   }
}
