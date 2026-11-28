#pragma once
#include "PartGeometry.hpp"

#include <QWidget>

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
      Circle ///< Drag from the centre outwards.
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
   bool moved_ {false}; ///< the current edit drag already changed something (undo pushed)
   QPointF moveLast_;
};
