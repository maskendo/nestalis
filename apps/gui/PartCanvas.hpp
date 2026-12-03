#pragma once
#include "PartGeometry.hpp"

#include <QWidget>

#include <functional>

/**
 * Drawing surface of the part editor.
 *
 * World coordinates are millimetres with Y pointing down (as in SVG and in the nesting view).
 * The canvas owns the drawing, the undo history and the view (zoom / pan).
 */
class PartCanvas : public QWidget
{
   Q_OBJECT

public:
   enum class Tool
   {
      Edit, ///< Move vertices and contours, insert and delete vertices.
      Polygon, ///< Click point by point.
      Rectangle, ///< Drag from corner to corner.
      Circle, ///< Drag from the centre outwards.
      Bend ///< Drag a bend (or marking) line: engraved, not cut.
   };

   explicit PartCanvas (QWidget *parent = nullptr);

   const Drawing &drawing () const { return drawing_; }

   /// Replaces the drawing. With `undoable` the previous one can be recovered with undo().
   void setDrawing (const Drawing &drawing, bool undoable);

   Tool tool () const { return tool_; }
   void setTool (Tool tool);

   /// What the drawing tools create: the outline (replacing the current one) or a hole.
   void setDrawingHole (bool hole);
   bool drawingHole () const { return drawingHole_; }

   void setGridStep (double mm);
   void setSnap (bool on);

   bool canUndo () const { return !undo_.isEmpty (); }

   // ---- changes to the whole part, or to the hole selected with "Edit points"

   /// The hole selected with "Edit points" (what the transformations change), or -1: the part.
   int selectedHole () const;
   /// Centre of the outline's box (mm), or of the empty drawing area.
   QPointF partCentre () const;
   /// Mirror image, about the vertical axis (@p leftRight) or the horizontal one, through the centre.
   void mirror (bool leftRight);
   /// Turns about the centre, @p degrees anticlockwise (negative: clockwise).
   void rotate (double degrees);
   /// Stretches the whole part to this size (mm); its top left corner stays put.
   bool scaleTo (double width, double height);
   /// Rounds or chamfers the corners of the outline (and of the holes), or of the selected hole.
   /// Returns how many corners were changed (0: nothing changed).
   int roundCorners (double radius, bool chamfer, bool holesToo);
   /// Adds the holes that fit (inside the outline, clear of the others). Returns how many.
   int addHoles (const QVector<QPolygonF> &holes);
   /// Adds a shape typed with its sizes: the outline or a hole, as the drawing tools do.
   void addShape (const QPolygonF &ring) { commitRing (ring); }
   /// How a bend line drawn from now on folds (degrees, + up; 0 only marked).
   void setNewBendAngle (double degrees) { newBendAngle_ = degrees; }
   double newBendAngle () const { return newBendAngle_; }
   /// Sets how bend line @p index folds (degrees); undoable.
   void setBendAngle (int index, double degrees);
   /// The bend line selected, or -1.
   int selectedMark () const { return selMark_; }
   /// Selects bend line @p index (-1: none).
   void selectMark (int index);
   /// Adds a bend line.
   void addMark (const QPolygonF &line);

   void setShowDimensions (bool on);
   bool showDimensions () const { return showDims_; }

   /// Where a point of the drawing (mm) is on the canvas (pixels).
   QPointF screenPoint (const QPointF &mm) const { return toScreen (mm); }

   /// What has been typed while drawing a polygon (a length, or X;Y), not yet applied.
   QString typedInput () const { return typed_; }

public slots:
   void undo ();
   void clear ();
   void fitView ();
   void deleteSelection ();

signals:
   /// The drawing changed (also after undo).
   void changed ();

   /// A short message for the user (why something was not accepted, what to do next).
   void message (const QString &text);

   void cursorMoved (double xMm, double yMm);

   /// The outline was just created: the natural next step is to add holes.
   void outlineFinished ();

   /// What the transformations act on changed (the whole part or a selected hole).
   void selectionChanged ();

protected:
   void paintEvent (QPaintEvent *event) override;
   void mousePressEvent (QMouseEvent *event) override;
   void mouseMoveEvent (QMouseEvent *event) override;
   void mouseReleaseEvent (QMouseEvent *event) override;
   void mouseDoubleClickEvent (QMouseEvent *event) override;
   void wheelEvent (QWheelEvent *event) override;
   void keyPressEvent (QKeyEvent *event) override;
   void resizeEvent (QResizeEvent *event) override;

private:
   QPointF toWorld (const QPointF &screen) const;
   QPointF toScreen (const QPointF &world) const;
   QPointF snapped (const QPointF &world) const;
   /// Where a click at @p screen lands: an existing point, the middle of a side or the centre of
   /// a round hole when the cursor is near one, else the grid. @p kind: 0 grid, 1 point, 2 middle, 3 centre.
   QPointF pick (const QPointF &screen, int *kind = nullptr) const;
   /// With Shift: @p to on a line from @p from at a multiple of 15°.
   QPointF constrained (const QPointF &from, const QPointF &to) const;
   /// Applies what was typed while drawing a polygon. Returns false if it could not be read.
   bool applyTyped ();
   /// The ring or line to change, transformed point by point; @p flips reverses the rings.
   void transformWith (const std::function<QPointF (const QPointF &)> &f, bool flips, const QString &partDone, const QString &holeDone);
   /// Bend line within a few pixels of the cursor, or -1.
   int markAt (const QPointF &screen) const;

   void pushUndo ();
   void commitRing (const QPolygonF &ring);
   void finishPolygon ();
   void cancelPending ();

   /// Vertex under the cursor (within a few pixels). Returns false if there is none.
   bool vertexAt (const QPointF &screen, int &ring, int &index) const;
   /// Ring under the cursor: a hole if the cursor is inside one, otherwise the outline; -1 if none.
   int ringAt (const QPointF &world) const;
   /// Edge closest to the cursor (within a few pixels). Returns false if there is none.
   bool edgeAt (const QPointF &screen, int &ring, int &index) const;

   Drawing drawing_;
   QVector<Drawing> undo_;

   Tool tool_ {Tool::Polygon};
   bool drawingHole_ {false};
   double gridStep_ {5.0};
   bool snap_ {true};

   // view
   double scale_ {2.0}; ///< pixels per millimetre
   QPointF origin_ {-20.0, -20.0}; ///< world point shown at the top-left corner
   bool viewTouched_ {false};

   // interaction
   QPolygonF pending_; ///< polygon being clicked
   QPointF cursor_; ///< snapped world position of the cursor
   bool dragging_ {false};
   QPointF dragStart_; ///< snapped world position where the drag started
   bool panning_ {false};
   QPoint panLast_;
   int selRing_ {-1};
   int selVertex_ {-1};
   int selMark_ {-1};
   double newBendAngle_ {90.0}; ///< see setNewBendAngle ()
   int snapKind_ {0}; ///< what the cursor is snapped to, for the marker
   QString typed_; ///< a length or X;Y being typed while drawing a polygon
   bool showDims_ {false};
   bool moved_ {false}; ///< the current edit drag already changed something (undo pushed)
   QPointF moveLast_;
};
