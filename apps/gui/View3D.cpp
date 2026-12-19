#include "View3D.hpp"
#include "CornerTools.hpp"
#include "I18n.hpp"
#include "Theme.hpp"

#include <QDataStream>
#include <QLocale>
#include <QTimer>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QSettings>
#include <QToolButton>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>
#include <map>

using nestalis::Mesh;
using nestalis::Point3;

namespace
{
constexpr double kDeg = M_PI / 180.0;
constexpr int kSuper = 2; // drawn at twice the size, then shrunk: smooth edges

QString T (const char *text)
{
   return I18n::text (text);
}

QString mm (double v)
{
   return QLocale ().toString (v, 'f', 1);
}
} // namespace

View3D::View3D (QWidget *parent) : QWidget (parent)
{
   setMouseTracking (true);
   setMinimumSize (240, 200);
   setFocusPolicy (Qt::ClickFocus);
   setToolTip (T ("Drag to turn the part · wheel to zoom · right button to move it · double click to fit") + QStringLiteral ("\n")
               + T ("Keys: F or Home to fit, 1 2 3 4 for the views, arrows to turn it, D for the dimensions"));
   corner_ = new CornerTools (this);
   dims_ = QSettings ().value (QStringLiteral ("view3d/dimensions"), true).toBool ();
   dimsButton_ = corner_->add (QStringLiteral ("dims"), T ("Dimensions: length, width and height of the part (D)"), QStringLiteral ("dims"), true);
   dimsButton_->setChecked (dims_);
   connect (dimsButton_, &QToolButton::toggled, this, [this] (bool on) {
      setShowDimensions (on);
      QSettings ().setValue (QStringLiteral ("view3d/dimensions"), on);
   });
   connect (corner_->add (QStringLiteral ("fit"), T ("Fit view"), QStringLiteral ("fit")), &QToolButton::clicked, this, [this] {
      touched_ = false; // and it keeps filling the view, as at first
      fit ();
   });
}

void View3D::setMesh (Mesh mesh, bool keepView)
{
   const bool first = mesh_.empty ();
   mesh_ = std::move (mesh);
   ++meshStamp_;
   prepare ();
   if (!keepView) {
      touched_ = false;
   }
   if (!keepView || first || !fitted_) {
      fit ();
   }
   hovered_.reset ();
   update ();
}

void View3D::setPreset (Preset preset)
{
   switch (preset) {
      case Preset::Iso:
         setAngles (-35.0, 60.0);
         break;
      case Preset::Top:
         setAngles (0.0, 0.0);
         break;
      case Preset::Front:
         setAngles (0.0, 90.0);
         break;
      case Preset::Right:
         setAngles (-90.0, 90.0);
         break;
   }
   fit ();
}

void View3D::setAngles (double yaw, double tilt)
{
   yaw_ = std::remainder (yaw, 360.0);
   tilt_ = std::clamp (tilt, -180.0, 180.0);
   update ();
}

Point3 View3D::toView (const Point3 &p) const
{
   const Point3 q = p - centre_;
   const double b = yaw_ * kDeg, a = -tilt_ * kDeg;
   const double x1 = q.x * std::cos (b) - q.y * std::sin (b);
   const double y1 = q.x * std::sin (b) + q.y * std::cos (b);
   const double z1 = q.z;
   return {x1, y1 * std::cos (a) - z1 * std::sin (a), y1 * std::sin (a) + z1 * std::cos (a)};
}

Point3 View3D::fromView (const Point3 &v) const
{
   const double b = yaw_ * kDeg, a = -tilt_ * kDeg;
   const double y1 = v.y * std::cos (a) + v.z * std::sin (a);
   const double z1 = -v.y * std::sin (a) + v.z * std::cos (a);
   const double x = v.x * std::cos (b) + y1 * std::sin (b);
   const double y = -v.x * std::sin (b) + y1 * std::cos (b);
   return Point3 {x, y, z1} + centre_;
}

void View3D::fit ()
{
   pan_ = QPointF ();
   if (mesh_.empty ()) {
      scale_ = 1.0;
      return;
   }
   centre_ = mesh_.bounds ().centre ();
   double w = 0.0, h = 0.0;
   for (const Point3 &p : mesh_.vertices) {
      const Point3 v = toView (p);
      w = std::max (w, std::fabs (v.x));
      h = std::max (h, std::fabs (v.y));
   }
   const double room = 0.82;
   scale_ = std::min (width () * room / std::max (1e-6, 2.0 * w), height () * room / std::max (1e-6, 2.0 * h));
   fitted_ = width () > 50;
   update ();
}

void View3D::prepare ()
{
   edges_.clear ();
   // The same corner of different triangles is one point: weld them to find shared edges.
   std::map<std::array<long long, 3>, int> id;
   std::vector<int> weld (mesh_.vertices.size ());
   for (size_t i = 0; i < mesh_.vertices.size (); ++i) {
      const Point3 &p = mesh_.vertices[i];
      weld[i] = id.emplace (std::array<long long, 3> {std::llround (p.x * 1e3), std::llround (p.y * 1e3), std::llround (p.z * 1e3)},
                            static_cast<int> (id.size ()))
                   .first->second;
   }
   struct Use {
      std::vector<size_t> faces;
      std::array<int, 2> ends;
   };
   std::map<std::pair<int, int>, Use> uses;
   for (size_t t = 0; t < mesh_.triangles.size (); ++t) {
      const auto &tri = mesh_.triangles[t];
      for (int k = 0; k < 3; ++k) {
         const int a = tri[static_cast<size_t> (k)], b = tri[static_cast<size_t> ((k + 1) % 3)];
         const int wa = weld[static_cast<size_t> (a)], wb = weld[static_cast<size_t> (b)];
         if (wa == wb) {
            continue;
         }
         Use &u = uses[{std::min (wa, wb), std::max (wa, wb)}];
         u.faces.push_back (t);
         u.ends = {a, b};
      }
   }
   const double sharp = std::cos (28.0 * kDeg);
   for (const auto &[key, u] : uses) {
      bool show = u.faces.size () != 2;
      if (!show) {
         show = mesh_.normal (u.faces[0]).dot (mesh_.normal (u.faces[1])) < sharp;
      }
      if (show) {
         edges_.push_back (u.ends);
      }
   }
}

void View3D::draw (QImage &image, std::vector<float> &depth, double ss) const
{
   const int w = image.width (), h = image.height ();
   depth.assign (static_cast<size_t> (w) * static_cast<size_t> (h), -std::numeric_limits<float>::max ());
   const Theme::Palette &c = Theme::colors ();
   const QColor background = paper_ ? QColor (Qt::white) : c.canvas;
   image.fill (background);
   if (mesh_.empty ()) {
      return;
   }
   const double s = scale_ * ss;
   const double cx = w / 2.0 + pan_.x () * ss, cy = h / 2.0 + pan_.y () * ss;
   std::vector<Point3> v (mesh_.vertices.size ());
   for (size_t i = 0; i < v.size (); ++i) {
      const Point3 q = toView (mesh_.vertices[i]);
      v[i] = {cx + q.x * s, cy - q.y * s, q.z};
   }
   // Steel, a little lighter on a dark theme; light from over the viewer's left shoulder.
   const bool dark = background.lightness () < 128;
   const QColor steel = dark ? QColor (150, 168, 190) : QColor (138, 154, 176);
   const Point3 light = Point3 {-0.35, 0.45, 1.0}.normalized ();
   const double b = yaw_ * kDeg, a = -tilt_ * kDeg;
   auto rotate = [&] (const Point3 &n) { // a direction, model → view
      const double x1 = n.x * std::cos (b) - n.y * std::sin (b), y1 = n.x * std::sin (b) + n.y * std::cos (b);
      return Point3 {x1, y1 * std::cos (a) - n.z * std::sin (a), y1 * std::sin (a) + n.z * std::cos (a)};
   };
   for (size_t t = 0; t < mesh_.triangles.size (); ++t) {
      const auto &tri = mesh_.triangles[t];
      const Point3 &p0 = v[static_cast<size_t> (tri[0])], &p1 = v[static_cast<size_t> (tri[1])], &p2 = v[static_cast<size_t> (tri[2])];
      const double area = (p1.x - p0.x) * (p2.y - p0.y) - (p1.y - p0.y) * (p2.x - p0.x);
      if (std::fabs (area) < 1e-12) {
         continue;
      }
      const Point3 n = rotate (mesh_.normal (t));
      const double lit = 0.30 + 0.70 * std::fabs (n.dot (light)) + 0.12 * std::pow (std::max (0.0, n.z), 24.0);
      const QRgb colour = qRgb (std::min (255, static_cast<int> (steel.red () * lit)), std::min (255, static_cast<int> (steel.green () * lit)),
                                std::min (255, static_cast<int> (steel.blue () * lit)));
      const int x0 = std::max (0, static_cast<int> (std::floor (std::min ({p0.x, p1.x, p2.x}))));
      const int x1 = std::min (w - 1, static_cast<int> (std::ceil (std::max ({p0.x, p1.x, p2.x}))));
      const int y0 = std::max (0, static_cast<int> (std::floor (std::min ({p0.y, p1.y, p2.y}))));
      const int y1 = std::min (h - 1, static_cast<int> (std::ceil (std::max ({p0.y, p1.y, p2.y}))));
      for (int y = y0; y <= y1; ++y) {
         auto *row = reinterpret_cast<QRgb *> (image.scanLine (y));
         for (int x = x0; x <= x1; ++x) {
            const double px = x + 0.5, py = y + 0.5;
            const double w0 = ((p1.x - px) * (p2.y - py) - (p1.y - py) * (p2.x - px)) / area;
            const double w1 = ((p2.x - px) * (p0.y - py) - (p2.y - py) * (p0.x - px)) / area;
            const double w2 = 1.0 - w0 - w1;
            if (w0 < -1e-9 || w1 < -1e-9 || w2 < -1e-9) {
               continue;
            }
            const float z = static_cast<float> (w0 * p0.z + w1 * p1.z + w2 * p2.z);
            float &d = depth[static_cast<size_t> (y) * static_cast<size_t> (w) + static_cast<size_t> (x)];
            if (z > d) {
               d = z;
               row[x] = colour;
            }
         }
      }
   }
   // Outline and sharp edges, where they are not hidden.
   const QRgb edge = dark ? qRgb (20, 26, 34) : qRgb (36, 44, 56);
   const nestalis::Box3 box = mesh_.bounds ();
   const float tolerance = static_cast<float> (std::max (1e-3, 0.004 * (box.size ().length ())));
   for (const auto &e : edges_) {
      const Point3 &p = v[static_cast<size_t> (e[0])], &q = v[static_cast<size_t> (e[1])];
      const int steps = std::max (1, static_cast<int> (std::ceil (std::max (std::fabs (q.x - p.x), std::fabs (q.y - p.y)))));
      for (int i = 0; i <= steps; ++i) {
         const double f = static_cast<double> (i) / steps;
         const double x = p.x + (q.x - p.x) * f, y = p.y + (q.y - p.y) * f;
         const float z = static_cast<float> (p.z + (q.z - p.z) * f);
         for (int dy = 0; dy < 2; ++dy) {
            for (int dx = 0; dx < 2; ++dx) {
               const int ix = static_cast<int> (x) + dx, iy = static_cast<int> (y) + dy; // two pixels wide (one once shrunk)
               if (ix < 0 || iy < 0 || ix >= w || iy >= h) {
                  continue;
               }
               const float d = depth[static_cast<size_t> (iy) * static_cast<size_t> (w) + static_cast<size_t> (ix)];
               if (z >= d - tolerance) {
                  reinterpret_cast<QRgb *> (image.scanLine (iy))[ix] = edge;
               }
            }
         }
      }
   }
}

bool View3D::interactive () const
{
#ifdef __EMSCRIPTEN__
   // A browser draws this a few times slower than the desktop: while the part is being turned,
   // moved or zoomed, the picture is drawn without smoothing (a quarter of the work); once it
   // stops, smooth again.
   return dragging_ != Qt::NoButton || (wheeling_.isValid () && wheeling_.elapsed () < 250);
#else
   return false;
#endif
}

QImage View3D::render (const QSize &size) const
{
   const int ss = interactive () ? 1 : kSuper;
   const QColor background = paper_ ? QColor (Qt::white) : Theme::colors ().canvas;
   QByteArray key;
   {
      QDataStream out (&key, QIODevice::WriteOnly);
      out << size << ss << yaw_ << tilt_ << pan_ << scale_ << centre_.x << centre_.y << centre_.z << background.rgb () << meshStamp_;
   }
   if (!cached_.isNull () && key == cachedKey_) {
      return cached_;
   }
   QImage big (size * ss, QImage::Format_RGB32);
   std::vector<float> depth;
   draw (big, depth, ss);
   depth_ = std::move (depth);
   depthSize_ = big.size ();
   depthScale_ = ss;
   cached_ = ss == 1 ? big : big.scaled (size, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
   cachedKey_ = key;
   return cached_;
}

std::optional<Point3> View3D::pick (const QPointF &pos) const
{
   if (mesh_.empty () || depthSize_.isEmpty ()) {
      return std::nullopt;
   }
   const int x = static_cast<int> (pos.x () * depthScale_), y = static_cast<int> (pos.y () * depthScale_);
   if (x < 0 || y < 0 || x >= depthSize_.width () || y >= depthSize_.height ()) {
      return std::nullopt;
   }
   const float d = depth_[static_cast<size_t> (y) * static_cast<size_t> (depthSize_.width ()) + static_cast<size_t> (x)];
   if (d <= -std::numeric_limits<float>::max () / 2) {
      return std::nullopt; // the background
   }
   const Point3 viewPoint {(pos.x () - width () / 2.0 - pan_.x ()) / scale_, -(pos.y () - height () / 2.0 - pan_.y ()) / scale_, d};
   const Point3 p = fromView (viewPoint);
   return Point3 {p.x, -p.y, p.z}; // as the drawing: Y down
}

void View3D::paintEvent (QPaintEvent *)
{
   QPainter p (this);
   p.drawImage (0, 0, render (size ()));
   p.setRenderHint (QPainter::Antialiasing);
   const Theme::Palette &c = Theme::colors ();
   if (mesh_.empty ()) {
      p.setPen (c.muted);
      p.drawText (rect (), Qt::AlignCenter, T ("Draw the outline to see the part in 3D"));
      return;
   }
   // The three axes, bottom left: X red, Y green (down the drawing, as in the editor), Z blue.
   const QPointF o (34, height () - 34);
   const double b = yaw_ * kDeg, a = -tilt_ * kDeg;
   auto axis = [&] (const Point3 &d) {
      const double x1 = d.x * std::cos (b) - d.y * std::sin (b), y1 = d.x * std::sin (b) + d.y * std::cos (b);
      return QPointF (x1, -(y1 * std::cos (a) - d.z * std::sin (a)));
   };
   const struct {
      Point3 dir;
      QColor colour;
      const char *name;
   } axes[3] = {{{1, 0, 0}, QColor (220, 70, 60), "X"}, {{0, -1, 0}, QColor (70, 170, 80), "Y"}, {{0, 0, 1}, QColor (70, 120, 230), "Z"}};
   for (const auto &ax : axes) {
      const QPointF tip = o + axis (ax.dir) * 22.0;
      p.setPen (QPen (ax.colour, 2.0, Qt::SolidLine, Qt::RoundCap));
      p.drawLine (o, tip);
      p.drawText (QRectF (o + axis (ax.dir) * 30.0 - QPointF (8, 8), QSizeF (16, 16)), Qt::AlignCenter, QString::fromLatin1 (ax.name));
   }
   if (dims_) {
      drawDimensions (p);
   } else {
      shownDims_.clear ();
   }
   // Where the cursor is, in the three coordinates.
   if (hovered_) {
      const QString text = QStringLiteral ("X %1   Y %2   Z %3 mm").arg (mm (hovered_->x), mm (hovered_->y), mm (hovered_->z));
      QFont f = font ();
      f.setFamily (QStringLiteral ("monospace"));
      p.setFont (f);
      const QRectF box = QRectF (10, 10, p.fontMetrics ().horizontalAdvance (text) + 16, p.fontMetrics ().height () + 8);
      QColor back = c.panel;
      back.setAlpha (220);
      p.setPen (Qt::NoPen);
      p.setBrush (back);
      p.drawRoundedRect (box, 6, 6);
      p.setPen (c.text);
      p.drawText (box, Qt::AlignCenter, text);
   }
}

void View3D::setShowDimensions (bool on)
{
   dims_ = on;
   if (dimsButton_ && dimsButton_->isChecked () != on) {
      dimsButton_->setChecked (on);
   }
   update ();
}

void View3D::drawDimensions (QPainter &p) const
{
   shownDims_.clear ();
   const nestalis::Box3 box = mesh_.bounds ();
   const Point3 lo = box.min, hi = box.max;
   auto screen = [this] (const Point3 &m) {
      const Point3 q = toView (m);
      return QPointF (width () / 2.0 + pan_.x () + q.x * scale_, height () / 2.0 + pan_.y () - q.y * scale_);
   };
   // The middle of the box on the screen: each dimension goes on the outer side of its edge.
   QPointF centre;
   for (int i = 0; i < 8; ++i) {
      centre += screen ({i & 1 ? hi.x : lo.x, i & 2 ? hi.y : lo.y, i & 4 ? hi.z : lo.z});
   }
   centre /= 8.0;
   const Theme::Palette &c = Theme::colors ();
   QFont small = font ();
   small.setPointSizeF (small.pointSizeF () * 0.92);
   p.setFont (small);
   const QFontMetricsF fm (small);
   const QPen line (c.muted, 1.0);
   const char *names[3] = {"X", "Y", "Z"};
   for (int axis = 0; axis < 3; ++axis) {
      // The four edges of the box along this axis; the one farthest out on the screen.
      const double length = axis == 0 ? hi.x - lo.x : axis == 1 ? hi.y - lo.y : hi.z - lo.z;
      QPointF bestA, bestB, bestOut;
      double best = -1e300;
      for (int k = 0; k < 4; ++k) {
         const bool u = k & 1, v = k & 2;
         Point3 a, b;
         if (axis == 0) {
            a = {lo.x, u ? hi.y : lo.y, v ? hi.z : lo.z};
            b = {hi.x, a.y, a.z};
         } else if (axis == 1) {
            a = {u ? hi.x : lo.x, lo.y, v ? hi.z : lo.z};
            b = {a.x, hi.y, a.z};
         } else {
            a = {u ? hi.x : lo.x, v ? hi.y : lo.y, lo.z};
            b = {a.x, a.y, hi.z};
         }
         const QPointF sa = screen (a), sb = screen (b);
         const QPointF d = sb - sa;
         const double len = std::hypot (d.x (), d.y ());
         if (len < 24.0) {
            break; // seen end on (the height, from above): not in this view
         }
         QPointF out (-d.y () / len, d.x () / len);
         const QPointF mid = (sa + sb) / 2.0;
         if (QPointF::dotProduct (mid - centre, out) < 0) {
            out = -out;
         }
         // Farthest out; between equals, the lower and then the right one (as on a drawing).
         const double score = QPointF::dotProduct (mid - centre, out) + 0.01 * mid.y () + 0.005 * mid.x ();
         if (score > best) {
            best = score;
            bestA = sa;
            bestB = sb;
            bestOut = out;
         }
      }
      if (best <= -1e299 || length <= 1e-9) {
         continue;
      }
      const QPointF off = bestOut * 26.0;
      const QPointF a = bestA + off, b = bestB + off;
      p.setPen (line);
      p.drawLine (bestA + bestOut * 4.0, a + bestOut * 5.0); // extension lines
      p.drawLine (bestB + bestOut * 4.0, b + bestOut * 5.0);
      p.drawLine (a, b);
      const QPointF dir = (b - a) / std::hypot ((b - a).x (), (b - a).y ());
      const QPointF n (-dir.y (), dir.x ());
      p.setBrush (c.muted);
      p.setPen (Qt::NoPen);
      p.drawPolygon (QPolygonF () << a << a + dir * 7.0 + n * 2.6 << a + dir * 7.0 - n * 2.6);
      p.drawPolygon (QPolygonF () << b << b - dir * 7.0 + n * 2.6 << b - dir * 7.0 - n * 2.6);
      // The value along the line, read from left to right, on a light patch over the part.
      QString value = QLocale ().toString (length, 'f', 2);
      while (value.contains (QLocale ().decimalPoint ()) && (value.endsWith ('0') || value.endsWith (QLocale ().decimalPoint ()))) {
         value.chop (1);
      }
      const QString text = T ("%1 mm").arg (value);
      double angle = std::atan2 (dir.y (), dir.x ()) * 180.0 / M_PI;
      if (angle > 90.0) {
         angle -= 180.0;
      } else if (angle <= -90.0) {
         angle += 180.0;
      }
      const QPointF at = (a + b) / 2.0 + bestOut * (fm.height () / 2.0 + 2.0);
      p.save ();
      p.translate (at);
      p.rotate (angle);
      const QRectF label (-fm.horizontalAdvance (text) / 2.0 - 4.0, -fm.height () / 2.0 - 1.0, fm.horizontalAdvance (text) + 8.0, fm.height () + 2.0);
      QColor back = paper_ ? QColor (Qt::white) : c.canvas;
      back.setAlpha (210);
      p.setBrush (back);
      p.drawRoundedRect (label, 3, 3);
      p.setPen (c.text);
      p.drawText (label, Qt::AlignCenter, text);
      p.restore ();
      p.setBrush (Qt::NoBrush);
      shownDims_ << QStringLiteral ("%1 %2").arg (QLatin1String (names[axis]), value);
   }
}

void View3D::mousePressEvent (QMouseEvent *e)
{
   dragging_ = e->button ();
   touched_ = true;
   last_ = e->pos ();
   setCursor (dragging_ == Qt::LeftButton ? Qt::ClosedHandCursor : Qt::SizeAllCursor);
}

void View3D::mouseMoveEvent (QMouseEvent *e)
{
   const QPoint d = e->pos () - last_;
   last_ = e->pos ();
   if (dragging_ == Qt::LeftButton) {
      setAngles (yaw_ + d.x () * 0.5, tilt_ + d.y () * 0.5);
      return;
   }
   if (dragging_ == Qt::RightButton || dragging_ == Qt::MiddleButton) {
      pan_ += d;
      update ();
      return;
   }
   const auto now = pick (e->pos ());
   const bool changed = now.has_value () != hovered_.has_value ()
                        || (now && hovered_ && (std::fabs (now->x - hovered_->x) + std::fabs (now->y - hovered_->y) + std::fabs (now->z - hovered_->z)) > 1e-6);
   hovered_ = now;
   if (changed) {
      update ();
      emit hoverChanged ();
   }
}

void View3D::mouseReleaseEvent (QMouseEvent *)
{
   dragging_ = Qt::NoButton;
   unsetCursor ();
#ifdef __EMSCRIPTEN__
   update (); // smooth again (see interactive)
#endif
}

void View3D::keyPressEvent (QKeyEvent *e)
{
   switch (e->key ()) {
   case Qt::Key_F:
   case Qt::Key_Home:
      touched_ = false;
      fit ();
      update ();
      return;
   case Qt::Key_D:
      dimsButton_->toggle ();
      return;
   case Qt::Key_1: setPreset (Preset::Iso); return;
   case Qt::Key_2: setPreset (Preset::Top); return;
   case Qt::Key_3: setPreset (Preset::Front); return;
   case Qt::Key_4: setPreset (Preset::Right); return;
   case Qt::Key_Left: setAngles (yaw_ - 15.0, tilt_); return;
   case Qt::Key_Right: setAngles (yaw_ + 15.0, tilt_); return;
   case Qt::Key_Up: setAngles (yaw_, tilt_ - 10.0); return;
   case Qt::Key_Down: setAngles (yaw_, tilt_ + 10.0); return;
   default:
      QWidget::keyPressEvent (e);
   }
}

void View3D::mouseDoubleClickEvent (QMouseEvent *)
{
   fit ();
   touched_ = false;
}

void View3D::wheelEvent (QWheelEvent *e)
{
   touched_ = true;
   const double k = std::pow (1.0015, e->angleDelta ().y ());
   // Zoom about the cursor: the point under it stays there.
   const QPointF at = e->position () - QPointF (width () / 2.0, height () / 2.0);
   pan_ = at - (at - pan_) * k;
   scale_ = std::clamp (scale_ * k, 1e-4, 1e4);
#ifdef __EMSCRIPTEN__
   wheeling_.start ();
   QTimer::singleShot (300, this, [this] { update (); }); // smooth again (see interactive)
#endif
   update ();
}

void View3D::leaveEvent (QEvent *)
{
   if (hovered_) {
      hovered_.reset ();
      update ();
      emit hoverChanged ();
   }
}

void View3D::resizeEvent (QResizeEvent *)
{
   if (!fitted_ || !touched_) { // until it is turned or zoomed by hand, it keeps the part filling the view
      fit ();
   }
}
