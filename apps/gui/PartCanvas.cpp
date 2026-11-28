#include "PartCanvas.hpp"
#include "I18n.hpp"

#include "Theme.hpp"

#include <QLocale>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QWheelEvent>
#include <QtMath>

#include <cmath>

namespace
{
const double kPick = 8.0; // pixels

QString T (const char *utf8)
{
   return I18n::text (utf8); // in the language of the interface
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
   selRing_ = selVertex_ = -1;
   viewTouched_ = false;
   fitView ();
   emit changed ();
}

void PartCanvas::setTool (Tool tool)
{
   if (tool_ == tool) {
      return;
   }
   cancelPending ();
   tool_ = tool;
   selRing_ = selVertex_ = -1;
   setCursor (tool == Tool::Edit ? Qt::ArrowCursor : Qt::CrossCursor);
   update ();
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

void PartCanvas::pushUndo ()
{
   undo_.append (drawing_);
   if (undo_.size () > 200) {
      undo_.removeFirst ();
   }
}

void PartCanvas::undo ()
{
   if (!pending_.isEmpty ()) {
      pending_.removeLast (); // while clicking a polygon, undo takes back the last point
      update ();
      return;
   }
   if (undo_.isEmpty ()) {
      return;
   }
   drawing_ = undo_.takeLast ();
   selRing_ = selVertex_ = -1;
   update ();
   emit changed ();
}

void PartCanvas::clear ()
{
   cancelPending ();
   if (drawing_.rings.isEmpty ()) {
      return;
   }
   pushUndo ();
   drawing_.rings.clear ();
   selRing_ = selVertex_ = -1;
   update ();
   emit changed ();
}

void PartCanvas::cancelPending ()
{
   pending_.clear ();
   dragging_ = false;
   update ();
}

void PartCanvas::deleteSelection ()
{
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
      // Keep the holes that are still inside the new outline.
      for (int i = 1; i < drawing_.rings.size (); ++i) {
         if (PartGeometry::isInside (drawing_.rings[i], ring)) {
            next.rings << drawing_.rings[i];
         }
      }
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
   update ();
   commitRing (ring);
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

// ------------------------------------------------------------------------------------ mouse

void PartCanvas::mousePressEvent (QMouseEvent *event)
{
   setFocus ();
   const QPointF screen = event->pos ();
   const QPointF world = snapped (toWorld (screen));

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
            } else {
               emit message (T ("An outline needs at least three points."));
            }
         }
      }
      return;
   }
   if (event->button () != Qt::LeftButton) {
      return;
   }

   switch (tool_) {
      case Tool::Polygon: {
         // Clicking on the first point closes the polygon.
         if (pending_.size () >= 3) {
            const QPointF d = toScreen (pending_.first ()) - screen;
            if (std::hypot (d.x (), d.y ()) <= kPick + 2) {
               finishPolygon ();
               return;
            }
         }
         if (pending_.isEmpty () || pending_.last () != world) {
            pending_ << world;
         }
         update ();
         break;
      }
      case Tool::Rectangle:
      case Tool::Circle:
         dragging_ = true;
         dragStart_ = world;
         cursor_ = world;
         update ();
         break;
      case Tool::Edit: {
         int r = -1, i = -1;
         if (vertexAt (screen, r, i)) {
            selRing_ = r;
            selVertex_ = i;
         } else {
            selRing_ = ringAt (toWorld (screen));
            selVertex_ = -1;
         }
         dragging_ = selRing_ >= 0;
         moved_ = false;
         moveLast_ = world;
         update ();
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

   const QPointF world = snapped (toWorld (screen));
   cursor_ = world;
   emit cursorMoved (world.x (), world.y ());

   if (tool_ == Tool::Edit && dragging_ && selRing_ >= 0 && selRing_ < drawing_.rings.size ()) {
      const QPointF delta = world - moveLast_;
      if (!delta.isNull ()) {
         if (!moved_) {
            pushUndo ();
            moved_ = true;
         }
         if (selVertex_ >= 0) {
            drawing_.rings[selRing_][selVertex_] = world;
         } else if (selRing_ == 0) {
            for (QPolygonF &ring : drawing_.rings) { // moving the outline moves the whole part
               ring.translate (delta);
            }
         } else {
            drawing_.rings[selRing_].translate (delta);
         }
         moveLast_ = world;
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
   const QPointF world = snapped (toWorld (event->pos ()));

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
         update ();
         emit changed ();
      }
   }
}

void PartCanvas::keyPressEvent (QKeyEvent *event)
{
   switch (event->key ()) {
      case Qt::Key_Return:
      case Qt::Key_Enter:
         if (tool_ == Tool::Polygon && pending_.size () >= 3) {
            finishPolygon ();
            return;
         }
         break;
      case Qt::Key_Escape:
         if (!pending_.isEmpty () || dragging_) {
            cancelPending ();
            return;
         }
         break;
      case Qt::Key_Backspace:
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

   // ---- shape being drawn
   const QColor ghost = drawingHole_ ? tc.warning : tc.shapeStroke;
   QPen dashed (ghost, 1.4, Qt::DashLine);
   painter.setBrush (Qt::NoBrush);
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
   } else if (dragging_ && tool_ == Tool::Rectangle) {
      painter.setPen (dashed);
      painter.drawRect (QRectF (toScreen (dragStart_), toScreen (cursor_)).normalized ());
   } else if (dragging_ && tool_ == Tool::Circle) {
      const double radius = std::hypot (cursor_.x () - dragStart_.x (), cursor_.y () - dragStart_.y ()) * scale_;
      painter.setPen (dashed);
      painter.drawEllipse (toScreen (dragStart_), radius, radius);
   }

   // ---- size of what is being dragged, next to the cursor
   if (dragging_ && (tool_ == Tool::Rectangle || tool_ == Tool::Circle)) {
      const QString text = tool_ == Tool::Rectangle
                                 ? T ("%1 × %2 mm").arg (QLocale ().toString (std::fabs (cursor_.x () - dragStart_.x ()), 'f', 1)).arg (QLocale ().toString (std::fabs (cursor_.y () - dragStart_.y ()), 'f', 1))
                                 : T ("Ø %1 mm").arg (QLocale ().toString (2.0 * std::hypot (cursor_.x () - dragStart_.x (), cursor_.y () - dragStart_.y ()), 'f', 1));
      painter.setPen (tc.text);
      painter.drawText (toScreen (cursor_) + QPointF (12, -8), text);
   }
}
