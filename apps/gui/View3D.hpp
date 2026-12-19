#pragma once
#include "nestalis/Model3D.hpp"

#include <QElapsedTimer>
#include <QImage>
#include <QWidget>

#include <array>
#include <optional>
#include <vector>

/**
 * @brief Shows a part in 3D: drag to turn it, the wheel zooms where the cursor is, the right or
 *        middle button moves it, a double click fits it. Drawn by the program itself (no
 *        graphics card needed: the same on every computer, and in a remote desktop).
 *
 * Orthographic, as in CAD. The model is in mm with Z up; the numbers it shows are those of the
 * drawing (X right, Y down as in the 2D editor) and Z, the height above the sheet's bottom face.
 */
class View3D : public QWidget
{
   Q_OBJECT

public:
   enum class Preset { Iso, Top, Front, Right };

   explicit View3D (QWidget *parent = nullptr);

   /// The solid to show (model coordinates: X, −Y of the drawing, Z). @p keepView keeps the
   /// angle and zoom (the part was edited); otherwise it is fitted.
   void setMesh (nestalis::Mesh mesh, bool keepView = true);
   const nestalis::Mesh &mesh () const { return mesh_; }

   void setPreset (Preset preset);
   void fit ();
   /// The buttons over its top right corner: «Fit» always; the window it is in adds the others.
   class CornerTools *corner () const { return corner_; }
   /// Turns the view: degrees about the vertical, and down from looking straight down.
   void setAngles (double yaw, double tilt);
   double yaw () const { return yaw_; }
   double tilt () const { return tilt_; }

   /// The picture at @p size (for checks and thumbnails), as on screen.
   QImage render (const QSize &size) const;
   /// For print: a white background whatever the theme.
   void setPaper (bool on) { paper_ = on; update (); }
   /// The overall dimensions (length, width, height) drawn along the edges of the part's box: those
   /// that can be seen in the view (in plan, the length and the width). Kept between sessions.
   void setShowDimensions (bool on);
   bool showDimensions () const { return dims_; }
   /// The dimensions drawn the last time, "X 180", "Y 43,8"… (for the checks).
   QStringList shownDimensions () const { return shownDims_; }

   /// What the cursor is over: the point of the part (drawing X, Y and Z), if any.
   std::optional<nestalis::Point3> hovered () const { return hovered_; }
   /// The point of the part under a widget position, in drawing X, Y, Z.
   std::optional<nestalis::Point3> pick (const QPointF &pos) const;

signals:
   /// The cursor moved over the part (or off it: no value).
   void hoverChanged ();

protected:
   void paintEvent (QPaintEvent *) override;
   void mousePressEvent (QMouseEvent *e) override;
   void mouseMoveEvent (QMouseEvent *e) override;
   void mouseReleaseEvent (QMouseEvent *e) override;
   void mouseDoubleClickEvent (QMouseEvent *e) override;
   void wheelEvent (QWheelEvent *e) override;
   void leaveEvent (QEvent *e) override;
   void resizeEvent (QResizeEvent *e) override;
   void keyPressEvent (QKeyEvent *e) override;

private:
   struct Camera {
      double yaw, tilt, scale; // degrees, degrees, px per mm
      QPointF pan; // px
      nestalis::Point3 centre;
   };
   /// Model → view: x right, y up, z towards the viewer (before scale and pan).
   nestalis::Point3 toView (const nestalis::Point3 &p) const;
   nestalis::Point3 fromView (const nestalis::Point3 &v) const;
   void prepare (); ///< edges worth drawing, from the mesh
   void draw (QImage &image, std::vector<float> &depth, double ss) const;

   class CornerTools *corner_ {nullptr};
   nestalis::Mesh mesh_;
   std::vector<std::array<int, 2>> edges_; ///< outline and sharp edges (vertex indices)
   double yaw_ {-35.0}, tilt_ {60.0}, scale_ {1.0};
   QPointF pan_;
   nestalis::Point3 centre_;
   bool fitted_ {false};
   bool paper_ {false};
   bool dims_ {true};
   mutable QStringList shownDims_;
   class QToolButton *dimsButton_ {nullptr};
   void drawDimensions (QPainter &p) const;
   bool touched_ {false}; ///< turned, moved or zoomed by hand since the last fit
   // Picking: the last frame's depth, at screen resolution.
   mutable std::vector<float> depth_;
   mutable QSize depthSize_;
   mutable int depthScale_ {1}; ///< the frame's pixels per screen pixel (supersampling)
   // The last picture and what it showed: moving the cursor over the part (its coordinates are
   // shown) draws the same picture again, it does not work it out again.
   mutable QImage cached_;
   mutable QByteArray cachedKey_;
   quint64 meshStamp_ {0};
   bool interactive () const; ///< being turned or zoomed in a web browser: a lighter picture meanwhile
   QElapsedTimer wheeling_; ///< since the last turn of the wheel
   std::optional<nestalis::Point3> hovered_;
   QPoint last_;
   Qt::MouseButton dragging_ {Qt::NoButton};
};
