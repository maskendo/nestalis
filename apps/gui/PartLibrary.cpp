#include "PartLibrary.hpp"
#include "I18n.hpp"
#include "DecimalSpinBox.hpp"
#include "PartIo.hpp"
#include "ShapeImport.hpp"
#include "Theme.hpp"

#include "nestalis/Config.hpp"
#include "nestalis/Geometry.hpp"
#include "nestalis/Outline.hpp"

#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QStandardPaths>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QHash>
#include <QPainter>
#include <QRegularExpression>
#include <QPushButton>
#include <QSettings>
#include <QSpinBox>
#include <QVBoxLayout>

#include <algorithm>
#include <map>
#include <cmath>

using namespace nestalis;

namespace
{
QString T (const char *text)
{
   return I18n::text (text); // in the language of the interface
}

constexpr double kPi = 3.14159265358979323846;

QString n0 (double v)
{
   return QString::number (std::lround (v));
}

void circle (QPainterPath &p, double cx, double cy, double d)
{
   p.addEllipse (QPointF (cx, cy), d / 2.0, d / 2.0);
}

/// Rounded rectangle from (0,0); r clamped to what fits.
void roundRect (QPainterPath &p, double w, double h, double r)
{
   r = std::clamp (r, 0.0, std::min (w, h) / 2.0);
   if (r <= 0.0) {
      p.addRect (QRectF (0, 0, w, h));
   } else {
      p.addRoundedRect (QRectF (0, 0, w, h), r, r);
   }
}

QPainterPath polygon (const std::vector<QPointF> &points)
{
   QPainterPath p;
   p.addPolygon (QPolygonF (QVector<QPointF> (points.begin (), points.end ())));
   p.closeSubpath ();
   return p;
}

/// Convex hull (monotone chain) of some points, as a closed outline.
QPainterPath hull (std::vector<QPointF> pts)
{
   std::sort (pts.begin (), pts.end (), [] (const QPointF &a, const QPointF &b) { return a.x () < b.x () || (a.x () == b.x () && a.y () < b.y ()); });
   auto cross = [] (const QPointF &o, const QPointF &a, const QPointF &b) { return (a.x () - o.x ()) * (b.y () - o.y ()) - (a.y () - o.y ()) * (b.x () - o.x ()); };
   std::vector<QPointF> h (2 * pts.size ());
   size_t k = 0;
   for (size_t i = 0; i < pts.size (); ++i) {
      while (k >= 2 && cross (h[k - 2], h[k - 1], pts[i]) <= 0) {
         --k;
      }
      h[k++] = pts[i];
   }
   for (size_t i = pts.size () - 1, t = k + 1; i > 0; --i) {
      while (k >= t && cross (h[k - 2], h[k - 1], pts[i - 1]) <= 0) {
         --k;
      }
      h[k++] = pts[i - 1];
   }
   h.resize (k > 0 ? k - 1 : 0);
   return polygon (h);
}

/// Points round a circle (for hulls).
void ring (std::vector<QPointF> &pts, double cx, double cy, double r, int steps = 96)
{
   for (int i = 0; i < steps; ++i) {
      const double a = 2 * kPi * i / steps;
      pts.emplace_back (cx + r * std::cos (a), cy + r * std::sin (a));
   }
}

/// A circle as a fine polygon (segments of about 0.25 mm), for boolean operations: Qt would
/// flatten a curve far more coarsely when it adds or subtracts shapes.
QPainterPath circlePath (double cx, double cy, double d)
{
   const int n = std::clamp (static_cast<int> (kPi * d / 0.25), 96, 4000);
   std::vector<QPointF> pts;
   pts.reserve (static_cast<size_t> (n));
   for (int i = 0; i < n; ++i) {
      const double a = 2 * kPi * i / n;
      pts.emplace_back (cx + d / 2 * std::cos (a), cy + d / 2 * std::sin (a));
   }
   return polygon (pts);
}

/// A slot (obround) from its centre, length (end to end) and width; horizontal.
void slot (QPainterPath &p, double cx, double cy, double length, double width)
{
   const double l = std::max (length, width);
   p.addRoundedRect (QRectF (cx - l / 2, cy - width / 2, l, width), width / 2, width / 2);
}

/// Spacing of n things across a length (centre to centre), the first and last at the ends.
double spread (double length, int n)
{
   return n > 1 ? length / (n - 1) : 0.0;
}
} // namespace

namespace PartLibrary
{
const std::vector<Shape> &shapes ()
{
   static const std::vector<Shape> list = {
      {"rect", "Rectangle", "Rectangular plate, with rounded corners if you like.",
       {{"w", "Width", 1, 6000, 200, 1, " mm"}, {"h", "Height", 1, 6000, 100, 1, " mm"}, {"r", "Corner radius", 0, 1000, 10, 1, " mm"}},
       [] (const std::vector<double> &v) {
          QPainterPath p;
          roundRect (p, v[0], v[1], v[2]);
          return p;
       },
       [] (const std::vector<double> &v) { return v[2] * 2 > std::min (v[0], v[1]) + 1e-9 ? T ("The radius does not fit: at most half of the short side.") : QString (); },
       [] (const std::vector<double> &v) { return T ("plate_%1x%2").arg (n0 (v[0]), n0 (v[1])); }},

      {"washer", "Washer", "Disc with a centred hole.",
       {{"D", "Outer Ø", 2, 3000, 60, 1, " mm"}, {"d", "Inner Ø", 0, 3000, 25, 1, " mm"}},
       [] (const std::vector<double> &v) {
          QPainterPath p;
          circle (p, v[0] / 2, v[0] / 2, v[0]);
          if (v[1] > 0) {
             circle (p, v[0] / 2, v[0] / 2, v[1]);
          }
          return p;
       },
       [] (const std::vector<double> &v) { return v[1] >= v[0] - 1.0 ? T ("The inner Ø must be smaller than the outer one.") : QString (); },
       [] (const std::vector<double> &v) { return T ("washer_%1x%2").arg (n0 (v[0]), n0 (v[1])); }},

      {"flange", "Flange", "Disc with a centre hole and bolt holes on a circle.",
       {{"D", "Outer Ø", 10, 3000, 160, 1, " mm"},
        {"d", "Inner Ø", 0, 3000, 80, 1, " mm"},
        {"k", "Bolt circle Ø", 1, 3000, 125, 1, " mm"},
        {"n", "Number of bolts", 0, 64, 6, 0, ""},
        {"b", "Hole Ø", 1, 200, 13, 1, " mm"}},
       [] (const std::vector<double> &v) {
          QPainterPath p;
          const double c = v[0] / 2;
          circle (p, c, c, v[0]);
          if (v[1] > 0) {
             circle (p, c, c, v[1]);
          }
          for (int i = 0; i < static_cast<int> (v[3]); ++i) {
             const double a = 2 * kPi * i / v[3] - kPi / 2;
             circle (p, c + v[2] / 2 * std::cos (a), c + v[2] / 2 * std::sin (a), v[4]);
          }
          return p;
       },
       [] (const std::vector<double> &v) {
          if (v[1] >= v[0] - 1.0) {
             return T ("The inner Ø must be smaller than the outer one.");
          }
          if (v[3] > 0 && (v[2] + v[4] > v[0] - 2.0 || v[2] - v[4] < v[1] + 2.0)) {
             return T ("The holes do not fit between the centre hole and the edge.");
          }
          if (v[3] > 1 && v[2] * std::sin (kPi / v[3]) < v[4] + 1.0) {
             return T ("There are too many bolts: the holes touch.");
          }
          return QString ();
       },
       [] (const std::vector<double> &v) { return T ("flange_%1_%2b").arg (n0 (v[0])).arg (static_cast<int> (v[3])); }},

      {"baseplate", "Base plate", "Rectangular plate with a hole in each corner (for anchors).",
       {{"w", "Width", 10, 6000, 250, 1, " mm"},
        {"h", "Height", 10, 6000, 250, 1, " mm"},
        {"r", "Corner radius", 0, 500, 10, 1, " mm"},
        {"b", "Hole Ø", 1, 200, 18, 1, " mm"},
        {"e", "Distance from centre to edge", 1, 1000, 30, 1, " mm"},
        {"c", "Centre hole (Ø, 0 = none)", 0, 3000, 0, 1, " mm"}},
       [] (const std::vector<double> &v) {
          QPainterPath p;
          roundRect (p, v[0], v[1], v[2]);
          for (double x : {v[4], v[0] - v[4]}) {
             for (double y : {v[4], v[1] - v[4]}) {
                circle (p, x, y, v[3]);
             }
          }
          if (v[5] > 0) {
             circle (p, v[0] / 2, v[1] / 2, v[5]);
          }
          return p;
       },
       [] (const std::vector<double> &v) {
          if (v[4] - v[3] / 2 < 1.0) {
             return T ("The holes go out over the edge.");
          }
          if (v[0] - 2 * v[4] < v[3] + 1.0 || v[1] - 2 * v[4] < v[3] + 1.0) {
             return T ("The holes touch: the plate is small for that edge distance.");
          }
          if (v[5] > 0 && v[5] > std::min (v[0], v[1]) - 2 * v[4] - v[3] - 2.0) {
             return T ("The centre hole touches the corner ones.");
          }
          return v[2] * 2 > std::min (v[0], v[1]) ? T ("The radius does not fit.") : QString ();
       },
       [] (const std::vector<double> &v) { return T ("base_plate_%1x%2").arg (n0 (v[0]), n0 (v[1])); }},

      {"polygon", "Regular polygon", "Hexagon, octagon… with an optional centre hole.",
       {{"n", "Sides", 3, 64, 6, 0, ""}, {"D", "Ø across corners", 2, 6000, 100, 1, " mm"}, {"d", "Centre hole (Ø, 0 = none)", 0, 6000, 0, 1, " mm"}},
       [] (const std::vector<double> &v) {
          std::vector<QPointF> pts;
          const int n = static_cast<int> (v[0]);
          for (int i = 0; i < n; ++i) {
             const double a = 2 * kPi * i / n - kPi / 2 + (n % 2 == 0 ? kPi / n : 0.0);
             pts.emplace_back (v[1] / 2 * (1 + std::cos (a)), v[1] / 2 * (1 + std::sin (a)));
          }
          QPainterPath p = polygon (pts);
          if (v[2] > 0) {
             circle (p, v[1] / 2, v[1] / 2, v[2]);
          }
          return p;
       },
       [] (const std::vector<double> &v) { return v[2] >= v[1] * std::cos (kPi / v[0]) - 1.0 ? T ("The hole does not fit.") : QString (); },
       [] (const std::vector<double> &v) { return T ("polygon_%1s_%2").arg (static_cast<int> (v[0])).arg (n0 (v[1])); }},

      {"star", "Star", "Pointed star, for decoration and signs.",
       {{"n", "Points", 3, 64, 5, 0, ""}, {"D", "Ø of the points", 5, 6000, 120, 1, " mm"}, {"d", "Ø of the valleys", 1, 6000, 50, 1, " mm"}},
       [] (const std::vector<double> &v) {
          std::vector<QPointF> pts;
          const int n = static_cast<int> (v[0]);
          for (int i = 0; i < 2 * n; ++i) {
             const double r = (i % 2 == 0 ? v[1] : v[2]) / 2;
             const double a = kPi * i / n - kPi / 2;
             pts.emplace_back (v[1] / 2 + r * std::cos (a), v[1] / 2 + r * std::sin (a));
          }
          return polygon (pts);
       },
       [] (const std::vector<double> &v) { return v[2] >= v[1] ? T ("The valleys must stay inside the points.") : QString (); },
       [] (const std::vector<double> &v) { return T ("star_%1p_%2").arg (static_cast<int> (v[0])).arg (n0 (v[1])); }},

      {"gear", "Gear", "Spur gear (approximate profile, for cutting) with a hole for the shaft.",
       {{"z", "Teeth", 6, 200, 24, 0, ""}, {"m", "Module", 0.5, 50, 4, 2, " mm"}, {"d", "Shaft Ø", 0, 2000, 20, 1, " mm"}},
       [] (const std::vector<double> &v) {
          const int z = static_cast<int> (v[0]);
          const double m = v[1];
          const double rp = m * z / 2, ra = rp + m, rf = rp - 1.25 * m;
          const double pitch = 2 * kPi / z;
          std::vector<QPointF> pts;
          auto at = [&] (double r, double a) { pts.emplace_back (ra + r * std::cos (a), ra + r * std::sin (a)); };
          for (int i = 0; i < z; ++i) {
             const double c = i * pitch;
             // root, flank through the pitch circle, tip, flank, root
             for (int k = 0; k <= 2; ++k) {
                at (rf, c - 0.5 * pitch + 0.1 * pitch * k);
             }
             at (rp, c - 0.25 * pitch);
             for (int k = 0; k <= 3; ++k) {
                at (ra, c - 0.13 * pitch + 0.26 * pitch * k / 3);
             }
             at (rp, c + 0.25 * pitch);
             for (int k = 0; k < 2; ++k) {
                at (rf, c + 0.3 * pitch + 0.1 * pitch * k);
             }
          }
          QPainterPath p = polygon (pts);
          if (v[2] > 0) {
             circle (p, ra, ra, v[2]);
          }
          return p;
       },
       [] (const std::vector<double> &v) {
          const double rf = v[1] * v[0] / 2 - 1.25 * v[1];
          return v[2] >= 2 * rf - 2 * v[1] ? T ("The shaft is too big for the gear.") : QString ();
       },
       [] (const std::vector<double> &v) { return T ("gear_z%1_m%2").arg (static_cast<int> (v[0])).arg (QString::number (v[1])); }},

      {"angle", "Angle bracket (L)", "L part, with holes in each leg.",
       {{"a", "Horizontal leg", 10, 6000, 120, 1, " mm"},
        {"b", "Vertical leg", 10, 6000, 80, 1, " mm"},
        {"t", "Leg width", 2, 3000, 30, 1, " mm"},
        {"d", "Hole Ø (0 = none)", 0, 500, 8, 1, " mm"}},
       [] (const std::vector<double> &v) {
          QPainterPath p = polygon ({{0, 0}, {v[2], 0}, {v[2], v[1] - v[2]}, {v[0], v[1] - v[2]}, {v[0], v[1]}, {0, v[1]}});
          if (v[3] > 0) {
             circle (p, v[2] / 2, (v[1] - v[2]) / 2, v[3]);
             circle (p, v[2] + (v[0] - v[2]) / 2, v[1] - v[2] / 2, v[3]);
          }
          return p;
       },
       [] (const std::vector<double> &v) {
          if (v[2] >= std::min (v[0], v[1]) - 1.0) {
             return T ("The legs are wider than they are long.");
          }
          return v[3] >= v[2] - 2.0 ? T ("The holes do not fit in the flanges.") : QString ();
       },
       [] (const std::vector<double> &v) { return T ("bracket_%1x%2").arg (n0 (v[0]), n0 (v[1])); }},

      {"slotted", "Flat bar with slot", "Flat bar with rounded ends and a slot along it.",
       {{"l", "Length", 10, 6000, 160, 1, " mm"}, {"w", "Width", 4, 3000, 40, 1, " mm"}, {"s", "Slot length", 0, 6000, 80, 1, " mm"}, {"sw", "Slot width", 1, 3000, 12, 1, " mm"}},
       [] (const std::vector<double> &v) {
          QPainterPath p;
          p.addRoundedRect (QRectF (0, 0, v[0], v[1]), v[1] / 2, v[1] / 2);
          const double sl = std::max (v[2], v[3]);
          p.addRoundedRect (QRectF ((v[0] - sl) / 2, (v[1] - v[3]) / 2, sl, v[3]), v[3] / 2, v[3] / 2);
          return p;
       },
       [] (const std::vector<double> &v) {
          if (v[1] > v[0]) {
             return T ("The width cannot exceed the length.");
          }
          if (v[3] >= v[1] - 2.0) {
             return T ("The slot is wider than the flat bar.");
          }
          return std::max (v[2], v[3]) >= v[0] - v[1] + v[3] - 2.0 ? T ("The slot is too long.") : QString ();
       },
       [] (const std::vector<double> &v) { return T ("flat_bar_%1x%2").arg (n0 (v[0]), n0 (v[1])); }},

      {"gusset", "Gusset", "Right-angled reinforcing triangle, with the inner corner chamfered for the weld.",
       {{"a", "Horizontal side", 10, 6000, 150, 1, " mm"}, {"b", "Vertical side", 10, 6000, 150, 1, " mm"}, {"c", "Corner chamfer", 0, 500, 15, 1, " mm"}},
       [] (const std::vector<double> &v) {
          if (v[2] > 0) {
             return polygon ({{v[2], v[1]}, {0, v[1] - v[2]}, {0, 0}, {v[0], v[1]}});
          }
          return polygon ({{0, v[1]}, {0, 0}, {v[0], v[1]}});
       },
       [] (const std::vector<double> &v) { return v[2] >= std::min (v[0], v[1]) / 2 ? T ("The chamfer is too big.") : QString (); },
       [] (const std::vector<double> &v) { return T ("gusset_%1x%2").arg (n0 (v[0]), n0 (v[1])); }},

      {"arc", "Ring sector", "Piece of a ring: for shells, split flanges or sign arcs.",
       {{"R", "Outer radius", 5, 6000, 200, 1, " mm"}, {"r", "Inner radius", 0, 6000, 150, 1, " mm"}, {"g", "Angle", 1, 359, 90, 1, " °"}},
       [] (const std::vector<double> &v) {
          std::vector<QPointF> pts;
          const int steps = std::max (8, static_cast<int> (v[2] / 2));
          for (int i = 0; i <= steps; ++i) {
             const double a = -kPi / 2 - v[2] * kPi / 360 + v[2] * kPi / 180 * i / steps;
             pts.emplace_back (v[0] * std::cos (a), v[0] * std::sin (a));
          }
          for (int i = steps; i >= 0; --i) {
             const double a = -kPi / 2 - v[2] * kPi / 360 + v[2] * kPi / 180 * i / steps;
             pts.emplace_back (v[1] * std::cos (a), v[1] * std::sin (a));
          }
          return polygon (pts);
       },
       [] (const std::vector<double> &v) { return v[1] >= v[0] - 1.0 ? T ("The inner radius must be smaller than the outer one.") : QString (); },
       [] (const std::vector<double> &v) { return T ("sector_R%1_%2deg").arg (n0 (v[0])).arg (n0 (v[2])); }},

      // ---------------------------------------------------------------- plates
      {"rect_holes", "Plate with a grid of holes", "Plate with rows and columns of holes: splice plates, joint plates, bolted covers.",
       {{"w", "Width", 10, 6000, 300, 1, " mm"},
        {"h", "Height", 10, 6000, 200, 1, " mm"},
        {"r", "Corner radius", 0, 500, 5, 1, " mm"},
        {"nx", "Hole columns", 1, 100, 4, 0, ""},
        {"ny", "Hole rows", 1, 100, 3, 0, ""},
        {"d", "Hole Ø", 1, 500, 13, 1, " mm"},
        {"e", "Distance from centre to edge", 1, 1000, 30, 1, " mm"}},
       [] (const std::vector<double> &v) {
          QPainterPath p;
          roundRect (p, v[0], v[1], v[2]);
          const int nx = static_cast<int> (v[3]), ny = static_cast<int> (v[4]);
          const double sx = spread (v[0] - 2 * v[6], nx), sy = spread (v[1] - 2 * v[6], ny);
          for (int i = 0; i < nx; ++i) {
             for (int j = 0; j < ny; ++j) {
                circle (p, nx == 1 ? v[0] / 2 : v[6] + i * sx, ny == 1 ? v[1] / 2 : v[6] + j * sy, v[5]);
             }
          }
          return p;
       },
       [] (const std::vector<double> &v) {
          if (v[6] - v[5] / 2 < 1.0) {
             return T ("The holes go out over the edge.");
          }
          if ((v[3] > 1 && spread (v[0] - 2 * v[6], static_cast<int> (v[3])) < v[5] + 1.0)
              || (v[4] > 1 && spread (v[1] - 2 * v[6], static_cast<int> (v[4])) < v[5] + 1.0)) {
             return T ("The holes touch: fewer holes, or smaller ones.");
          }
          return v[2] * 2 > std::min (v[0], v[1]) ? T ("The radius does not fit.") : QString ();
       },
       [] (const std::vector<double> &v) { return T ("plate_%1x%2_%3h").arg (n0 (v[0]), n0 (v[1])).arg (static_cast<int> (v[3] * v[4])); }},

      {"slot_plate", "Plate with slots", "Plate with four slots in the corners, to adjust its position when bolting it.",
       {{"w", "Width", 20, 6000, 220, 1, " mm"},
        {"h", "Height", 20, 6000, 140, 1, " mm"},
        {"r", "Corner radius", 0, 500, 6, 1, " mm"},
        {"sl", "Slot length", 1, 1000, 30, 1, " mm"},
        {"sw", "Slot width", 1, 200, 11, 1, " mm"},
        {"e", "Distance from centre to edge", 1, 1000, 22, 1, " mm"}},
       [] (const std::vector<double> &v) {
          QPainterPath p;
          roundRect (p, v[0], v[1], v[2]);
          const double cx = v[5] + std::max (v[3], v[4]) / 2;
          for (double x : {cx, v[0] - cx}) {
             for (double y : {v[5], v[1] - v[5]}) {
                slot (p, x, y, v[3], v[4]);
             }
          }
          return p;
       },
       [] (const std::vector<double> &v) {
          if (v[5] - v[4] / 2 < 1.0) {
             return T ("The slots go out over the edge.");
          }
          if (v[0] - 2 * (v[5] + std::max (v[3], v[4])) < 2.0 || v[1] - 2 * v[5] < v[4] + 2.0) {
             return T ("The slots touch: the plate is small.");
          }
          return v[2] * 2 > std::min (v[0], v[1]) ? T ("The radius does not fit.") : QString ();
       },
       [] (const std::vector<double> &v) { return T ("slotted_plate_%1x%2").arg (n0 (v[0]), n0 (v[1])); }},

      {"chamfer_rect", "Chamfered plate", "Rectangle with the four corners cut at 45°, and a centre hole if you like.",
       {{"w", "Width", 2, 6000, 200, 1, " mm"}, {"h", "Height", 2, 6000, 120, 1, " mm"}, {"c", "Chamfer", 0, 1000, 20, 1, " mm"}, {"d", "Centre hole (Ø, 0 = none)", 0, 6000, 0, 1, " mm"}},
       [] (const std::vector<double> &v) {
          const double w = v[0], h = v[1], c = v[2];
          QPainterPath p = c > 0 ? polygon ({{c, 0}, {w - c, 0}, {w, c}, {w, h - c}, {w - c, h}, {c, h}, {0, h - c}, {0, c}}) : polygon ({{0, 0}, {w, 0}, {w, h}, {0, h}});
          if (v[3] > 0) {
             circle (p, w / 2, h / 2, v[3]);
          }
          return p;
       },
       [] (const std::vector<double> &v) {
          if (v[2] * 2 >= std::min (v[0], v[1])) {
             return T ("The chamfer is too big.");
          }
          return v[3] > std::min (v[0], v[1]) - 4.0 ? T ("The hole does not fit.") : QString ();
       },
       [] (const std::vector<double> &v) { return T ("chamfered_plate_%1x%2").arg (n0 (v[0]), n0 (v[1])); }},

      {"frame", "Frame", "Rectangular frame (a plate with a window): frames, access covers, trims.",
       {{"w", "Width", 10, 6000, 400, 1, " mm"},
        {"h", "Height", 10, 6000, 300, 1, " mm"},
        {"t", "Frame width", 1, 3000, 40, 1, " mm"},
        {"ro", "Outer radius", 0, 1000, 0, 1, " mm"},
        {"ri", "Inner radius", 0, 1000, 0, 1, " mm"}},
       [] (const std::vector<double> &v) {
          QPainterPath p;
          roundRect (p, v[0], v[1], v[3]);
          QPainterPath inner;
          roundRect (inner, v[0] - 2 * v[2], v[1] - 2 * v[2], v[4]);
          p.addPath (inner.translated (v[2], v[2]));
          return p;
       },
       [] (const std::vector<double> &v) {
          if (2 * v[2] >= std::min (v[0], v[1]) - 2.0) {
             return T ("The frame is wider than half the plate: there is no window left.");
          }
          if (v[3] * 2 > std::min (v[0], v[1]) || v[4] * 2 > std::min (v[0], v[1]) - 2 * v[2]) {
             return T ("The radius does not fit.");
          }
          return QString ();
       },
       [] (const std::vector<double> &v) { return T ("frame_%1x%2").arg (n0 (v[0]), n0 (v[1])); }},

      {"perforated", "Perforated sheet", "Round holes in a staggered pattern (at 60°): ventilation grilles, filters, guards.",
       {{"w", "Width", 10, 6000, 300, 1, " mm"},
        {"h", "Height", 10, 6000, 200, 1, " mm"},
        {"d", "Hole Ø", 1, 200, 8, 1, " mm"},
        {"p", "Centre pitch", 1, 500, 14, 1, " mm"},
        {"e", "Margin without holes", 0, 1000, 15, 1, " mm"}},
       [] (const std::vector<double> &v) {
          QPainterPath p;
          p.addRect (QRectF (0, 0, v[0], v[1]));
          const double rowStep = v[3] * std::sqrt (3.0) / 2;
          const double lo = v[4] + v[2] / 2;
          int row = 0;
          for (double y = lo; y <= v[1] - lo + 1e-9; y += rowStep, ++row) {
             for (double x = lo + (row % 2 ? v[3] / 2 : 0.0); x <= v[0] - lo + 1e-9; x += v[3]) {
                circle (p, x, y, v[2]);
             }
          }
          return p;
       },
       [] (const std::vector<double> &v) {
          if (v[3] < v[2] + 1.0) {
             return T ("The pitch must be greater than the Ø: the holes touch.");
          }
          if (2 * v[4] + v[2] > std::min (v[0], v[1])) {
             return T ("The margin leaves no room for any hole.");
          }
          const double holes = (v[0] - 2 * v[4]) / v[3] * (v[1] - 2 * v[4]) / (v[3] * 0.866);
          return holes > 20000 ? T ("There are more than 20 000 holes: use a bigger pitch.") : QString ();
       },
       [] (const std::vector<double> &v) { return T ("perforated_%1x%2_d%3").arg (n0 (v[0]), n0 (v[1]), n0 (v[2])); }},

      {"trapezoid", "Trapezoid", "Four sides, two of them parallel: hoppers, skirts, transition pieces.",
       {{"B", "Long base", 2, 6000, 200, 1, " mm"}, {"b", "Short base", 1, 6000, 120, 1, " mm"}, {"h", "Height", 1, 6000, 100, 1, " mm"}, {"s", "Offset of the short base", -3000, 3000, 0, 1, " mm"}},
       [] (const std::vector<double> &v) {
          const double x0 = (v[0] - v[1]) / 2 + v[3];
          return polygon ({{0, v[2]}, {v[0], v[2]}, {x0 + v[1], 0}, {x0, 0}});
       },
       [] (const std::vector<double> &v) { return std::fabs (v[3]) > v[0] ? T ("The offset is too big.") : QString (); },
       [] (const std::vector<double> &v) { return T ("trapezoid_%1_%2x%3").arg (n0 (v[0]), n0 (v[1]), n0 (v[2])); }},

      {"triangle", "Triangle", "Any triangle from its base, its height and where the apex falls.",
       {{"b", "Base", 2, 6000, 200, 1, " mm"}, {"h", "Height", 2, 6000, 150, 1, " mm"}, {"x", "Apex from the left", -3000, 6000, 100, 1, " mm"}},
       [] (const std::vector<double> &v) { return polygon ({{0, v[1]}, {v[0], v[1]}, {v[2], 0}}); },
       [] (const std::vector<double> &) { return QString (); },
       [] (const std::vector<double> &v) { return T ("triangle_%1x%2").arg (n0 (v[0]), n0 (v[1])); }},

      // ---------------------------------------------------------------- round
      {"ellipse", "Ellipse", "Oval, with a centred hole if you like.",
       {{"a", "Width", 2, 6000, 200, 1, " mm"}, {"b", "Height", 2, 6000, 120, 1, " mm"}, {"d", "Centre hole (Ø, 0 = none)", 0, 6000, 0, 1, " mm"}},
       [] (const std::vector<double> &v) {
          QPainterPath p;
          p.addEllipse (QRectF (0, 0, v[0], v[1]));
          if (v[2] > 0) {
             circle (p, v[0] / 2, v[1] / 2, v[2]);
          }
          return p;
       },
       [] (const std::vector<double> &v) { return v[2] > std::min (v[0], v[1]) - 4.0 ? T ("The hole does not fit.") : QString (); },
       [] (const std::vector<double> &v) { return T ("ellipse_%1x%2").arg (n0 (v[0]), n0 (v[1])); }},

      {"half_disc", "Semicircle", "Half disc, with a hole if you like: covers, end caps, lugs.",
       {{"D", "Ø", 4, 6000, 200, 1, " mm"}, {"d", "Hole (Ø, 0 = none)", 0, 3000, 0, 1, " mm"}},
       [] (const std::vector<double> &v) {
          const double r = v[0] / 2;
          QPainterPath p;
          p.moveTo (0, r);
          p.arcTo (QRectF (0, 0, v[0], v[0]), 180, -180);
          p.closeSubpath ();
          if (v[1] > 0) {
             circle (p, r, r * 0.55, v[1]);
          }
          return p;
       },
       [] (const std::vector<double> &v) { return v[1] > v[0] * 0.35 ? T ("The hole does not fit.") : QString (); },
       [] (const std::vector<double> &v) { return T ("semicircle_%1").arg (n0 (v[0])); }},

      {"split_washer", "Open washer (C)", "Washer with a slot to the edge: fits and comes off without dismounting the shaft.",
       {{"D", "Outer Ø", 4, 3000, 50, 1, " mm"}, {"d", "Inner Ø", 1, 3000, 20, 1, " mm"}, {"s", "Gap width", 0.5, 3000, 16, 1, " mm"}},
       [] (const std::vector<double> &v) {
          const double c = v[0] / 2;
          QPainterPath cut = circlePath (c, c, v[1]);
          QPainterPath gap;
          gap.addRect (QRectF (c - v[2] / 2, -1, v[2], c + 1));
          return circlePath (c, c, v[0]).subtracted (cut.united (gap));
       },
       [] (const std::vector<double> &v) {
          if (v[1] >= v[0] - 2.0) {
             return T ("The inner Ø must be smaller than the outer one.");
          }
          return v[2] > v[1] ? T ("The slot cannot be wider than the hole.") : QString ();
       },
       [] (const std::vector<double> &v) { return T ("washer_C_%1x%2").arg (n0 (v[0]), n0 (v[1])); }},

      {"eccentric", "Eccentric", "Disc with the hole off centre: cams, tensioners, adjustable stops.",
       {{"D", "Ø", 4, 3000, 120, 1, " mm"}, {"e", "Eccentricity", 0, 1500, 15, 1, " mm"}, {"d", "Hole Ø", 1, 3000, 25, 1, " mm"}},
       [] (const std::vector<double> &v) {
          QPainterPath p;
          const double c = v[0] / 2;
          circle (p, c, c, v[0]);
          circle (p, c + v[1], c, v[2]);
          return p;
       },
       [] (const std::vector<double> &v) { return v[1] + v[2] / 2 > v[0] / 2 - 3.0 ? T ("The hole goes out: less eccentricity, or a bigger disc.") : QString (); },
       [] (const std::vector<double> &v) { return T ("eccentric_%1_e%2").arg (n0 (v[0]), n0 (v[1])); }},

      {"spoked", "Lightened wheel", "Disc with spokes: rim, hub and windows between the spokes (flywheels, pulleys, "
                                    "decoration).",
       {{"D", "Outer Ø", 20, 6000, 300, 1, " mm"},
        {"rim", "Rim width", 1, 1000, 25, 1, " mm"},
        {"hub", "Hub Ø", 2, 3000, 80, 1, " mm"},
        {"d", "Shaft Ø (0 = none)", 0, 3000, 30, 1, " mm"},
        {"n", "Spokes", 2, 24, 5, 0, ""},
        {"sw", "Spoke width", 1, 500, 25, 1, " mm"}},
       [] (const std::vector<double> &v) {
          QPainterPath p;
          const double c = v[0] / 2, ro = c - v[1], ri = v[2] / 2;
          circle (p, c, c, v[0]);
          if (v[3] > 0) {
             circle (p, c, c, v[3]);
          }
          const int n = static_cast<int> (v[4]);
          const double dOut = std::asin (std::min (1.0, v[5] / 2 / ro)), dIn = std::asin (std::min (1.0, v[5] / 2 / ri));
          for (int i = 0; i < n; ++i) {
             const double a0 = 2 * kPi * i / n - kPi / 2, a1 = 2 * kPi * (i + 1) / n - kPi / 2;
             std::vector<QPointF> w;
             const int steps = 24;
             for (int k = 0; k <= steps; ++k) {
                const double a = (a0 + dOut) + (a1 - dOut - a0 - dOut) * k / steps;
                w.emplace_back (c + ro * std::cos (a), c + ro * std::sin (a));
             }
             for (int k = steps; k >= 0; --k) {
                const double a = (a0 + dIn) + (a1 - dIn - a0 - dIn) * k / steps;
                w.emplace_back (c + ri * std::cos (a), c + ri * std::sin (a));
             }
             p.addPath (polygon (w));
          }
          return p;
       },
       [] (const std::vector<double> &v) {
          const double ro = v[0] / 2 - v[1], ri = v[2] / 2;
          if (ro - ri < 8.0) {
             return T ("There is no room left for the windows: a smaller rim or hub.");
          }
          if (v[3] > v[2] - 6.0) {
             return T ("The shaft is too big for the hub.");
          }
          if (v[5] / 2 >= ri || 2 * std::asin (v[5] / 2 / ri) * v[4] > 2 * kPi * 0.85) {
             return T ("The spokes do not fit in the hub: fewer spokes, narrower ones, or a bigger hub.");
          }
          return QString ();
       },
       [] (const std::vector<double> &v) { return T ("wheel_%1_%2s").arg (n0 (v[0])).arg (static_cast<int> (v[4])); }},

      // ---------------------------------------------------------------- flanges and joints
      {"square_flange", "Square flange", "Square sheet flange: centre hole and four bolts in a square.",
       {{"a", "Side", 10, 3000, 150, 1, " mm"},
        {"r", "Corner radius", 0, 500, 12, 1, " mm"},
        {"d", "Centre Ø (0 = blind)", 0, 3000, 60, 1, " mm"},
        {"k", "Distance between bolts", 1, 3000, 110, 1, " mm"},
        {"b", "Hole Ø", 1, 200, 13, 1, " mm"}},
       [] (const std::vector<double> &v) {
          QPainterPath p;
          roundRect (p, v[0], v[0], v[1]);
          const double c = v[0] / 2;
          if (v[2] > 0) {
             circle (p, c, c, v[2]);
          }
          for (double x : {c - v[3] / 2, c + v[3] / 2}) {
             for (double y : {c - v[3] / 2, c + v[3] / 2}) {
                circle (p, x, y, v[4]);
             }
          }
          return p;
       },
       [] (const std::vector<double> &v) {
          if ((v[0] - v[3]) / 2 - v[4] / 2 < 1.0) {
             return T ("The holes go out over the edge.");
          }
          if (v[2] > 0 && v[3] * std::sqrt (0.5) - v[4] / 2 < v[2] / 2 + 2.0) {
             return T ("The bolts touch the centre hole.");
          }
          return v[1] * 2 > v[0] ? T ("The radius does not fit.") : QString ();
       },
       [] (const std::vector<double> &v) { return T ("square_flange_%1").arg (n0 (v[0])); }},

      {"oval_flange", "Oval flange", "Two-bolt flange (as on hydraulic cylinders and small pipes).",
       {{"L", "Distance between bolts", 10, 3000, 90, 1, " mm"},
        {"R", "Ear radius", 2, 1000, 18, 1, " mm"},
        {"c", "Ø of the centre part", 4, 3000, 70, 1, " mm"},
        {"d", "Centre Ø (0 = blind)", 0, 3000, 35, 1, " mm"},
        {"b", "Hole Ø", 1, 200, 11, 1, " mm"}},
       [] (const std::vector<double> &v) {
          std::vector<QPointF> pts;
          const double cx = v[0] / 2 + v[1], cy = std::max (v[1], v[2] / 2);
          ring (pts, cx - v[0] / 2, cy, v[1]);
          ring (pts, cx + v[0] / 2, cy, v[1]);
          ring (pts, cx, cy, v[2] / 2, 144);
          QPainterPath p = hull (pts);
          if (v[3] > 0) {
             circle (p, cx, cy, v[3]);
          }
          circle (p, cx - v[0] / 2, cy, v[4]);
          circle (p, cx + v[0] / 2, cy, v[4]);
          return p;
       },
       [] (const std::vector<double> &v) {
          if (v[4] > 2 * v[1] - 4.0) {
             return T ("The holes do not fit in the ears.");
          }
          if (v[3] > v[2] - 4.0) {
             return T ("The centre hole does not fit.");
          }
          return v[0] / 2 - v[4] / 2 < v[3] / 2 + 2.0 ? T ("The bolts touch the centre hole.") : QString ();
       },
       [] (const std::vector<double> &v) { return T ("oval_flange_%1").arg (n0 (v[0])); }},

      {"lug", "Lug", "Lifting lug or pin lug: straight base and round head with a hole.",
       {{"w", "Base width", 4, 3000, 100, 1, " mm"},
        {"h", "Height to the hole", 2, 3000, 110, 1, " mm"},
        {"R", "Head radius", 2, 1500, 45, 1, " mm"},
        {"d", "Hole Ø", 1, 1000, 30, 1, " mm"}},
       [] (const std::vector<double> &v) {
          std::vector<QPointF> pts;
          const double base = std::max (v[1], 0.0) + v[2];
          const double cx = std::max (v[0] / 2, v[2]);
          pts.emplace_back (cx - v[0] / 2, base);
          pts.emplace_back (cx + v[0] / 2, base);
          ring (pts, cx, v[2], v[2], 144);
          QPainterPath p = hull (pts);
          circle (p, cx, v[2], v[3]);
          return p;
       },
       [] (const std::vector<double> &v) {
          if (v[3] > 2 * v[2] - 8.0) {
             return T ("The hole does not fit in the head: leave at least 4 mm of material.");
          }
          return v[1] < v[3] / 2 + 4.0 ? T ("The hole is too close to the base.") : QString ();
       },
       [] (const std::vector<double> &v) { return T ("lug_%1_d%2").arg (n0 (v[0]), n0 (v[3])); }},

      {"link", "Link", "Flat bar with rounded ends and a hole at each end: connecting rods, ties, links.",
       {{"L", "Distance between holes", 1, 6000, 120, 1, " mm"},
        {"w", "Width", 2, 1000, 30, 1, " mm"},
        {"d1", "Hole 1 Ø", 0, 500, 12, 1, " mm"},
        {"d2", "Hole 2 Ø", 0, 500, 12, 1, " mm"}},
       [] (const std::vector<double> &v) {
          QPainterPath p;
          p.addRoundedRect (QRectF (0, 0, v[0] + v[1], v[1]), v[1] / 2, v[1] / 2);
          if (v[2] > 0) {
             circle (p, v[1] / 2, v[1] / 2, v[2]);
          }
          if (v[3] > 0) {
             circle (p, v[1] / 2 + v[0], v[1] / 2, v[3]);
          }
          return p;
       },
       [] (const std::vector<double> &v) {
          if (std::max (v[2], v[3]) > v[1] - 4.0) {
             return T ("The holes do not fit in the width.");
          }
          return v[0] < (v[2] + v[3]) / 2 + 2.0 ? T ("The holes touch.") : QString ();
       },
       [] (const std::vector<double> &v) { return T ("link_%1x%2").arg (n0 (v[0]), n0 (v[1])); }},

      {"lever", "Lever", "Two hubs of different size joined: levers, cranks, rockers.",
       {{"L", "Centre distance", 1, 6000, 150, 1, " mm"},
        {"D1", "Big hub Ø", 2, 2000, 50, 1, " mm"},
        {"D2", "Small hub Ø", 2, 2000, 30, 1, " mm"},
        {"d1", "Big hole Ø", 0, 2000, 20, 1, " mm"},
        {"d2", "Small hole Ø", 0, 2000, 10, 1, " mm"}},
       [] (const std::vector<double> &v) {
          std::vector<QPointF> pts;
          const double r1 = v[1] / 2, r2 = v[2] / 2, cy = std::max (r1, r2);
          ring (pts, r1, cy, r1);
          ring (pts, r1 + v[0], cy, r2);
          QPainterPath p = hull (pts);
          if (v[3] > 0) {
             circle (p, r1, cy, v[3]);
          }
          if (v[4] > 0) {
             circle (p, r1 + v[0], cy, v[4]);
          }
          return p;
       },
       [] (const std::vector<double> &v) {
          if (v[3] > v[1] - 4.0 || v[4] > v[2] - 4.0) {
             return T ("The holes do not fit in the hubs.");
          }
          return v[0] < (v[3] + v[4]) / 2 + 2.0 ? T ("The holes touch.") : QString ();
       },
       [] (const std::vector<double> &v) { return T ("lever_%1").arg (n0 (v[0])); }},

      {"corner_plate", "Corner plate", "Triangular plate with the tips cut off and three holes: bolted reinforcement of "
                                    "corners and frames.",
       {{"a", "Side", 20, 3000, 160, 1, " mm"}, {"c", "Tip cut", 0, 1000, 20, 1, " mm"}, {"d", "Hole Ø (0 = none)", 0, 200, 11, 1, " mm"}, {"e", "Distance of the holes to the edge", 1, 500, 20, 1, " mm"}},
       [] (const std::vector<double> &v) {
          const double a = v[0], c = v[1];
          QPainterPath p = polygon ({{0, c}, {c, c}, {a - c, a - c}, {a - c, a}, {0, a}});
          if (v[2] > 0) {
             const double e = v[3];
             circle (p, e, a - e, v[2]);
             circle (p, e, c + e + v[2], v[2]);
             circle (p, a - c - e - v[2], a - e, v[2]);
          }
          return p;
       },
       [] (const std::vector<double> &v) {
          if (2 * v[1] >= v[0] - 10.0) {
             return T ("The tip cut is too big.");
          }
          if (v[2] > 0 && (v[3] - v[2] / 2 < 1.0 || v[0] - v[1] - 2 * v[3] - 2 * v[2] < v[2] + 2.0 || (v[1] + v[2]) / std::sqrt (2.0) < v[2] / 2 + 2.0)) {
             return T ("The holes do not fit: a longer side, or smaller holes.");
          }
          return QString ();
       },
       [] (const std::vector<double> &v) { return T ("corner_plate_%1").arg (n0 (v[0])); }},

      // ---------------------------------------------------------------- profiles
      {"t_plate", "T plate", "T part: three-bar joints, brackets, gusset plates.",
       {{"W", "Flange width", 4, 6000, 200, 1, " mm"}, {"H", "Total height", 4, 6000, 150, 1, " mm"}, {"a", "Flange thickness", 1, 3000, 40, 1, " mm"}, {"s", "Web width", 1, 6000, 50, 1, " mm"}},
       [] (const std::vector<double> &v) {
          const double x0 = (v[0] - v[3]) / 2;
          return polygon ({{0, 0}, {v[0], 0}, {v[0], v[2]}, {x0 + v[3], v[2]}, {x0 + v[3], v[1]}, {x0, v[1]}, {x0, v[2]}, {0, v[2]}});
       },
       [] (const std::vector<double> &v) { return v[3] >= v[0] || v[2] >= v[1] ? T ("The web must be narrower than the flange, and the flange lower than the total.") : QString (); },
       [] (const std::vector<double> &v) { return T ("T_plate_%1x%2").arg (n0 (v[0]), n0 (v[1])); }},

      {"u_shape", "U part", "Fork or U part: brackets, flat clamps, spacers.",
       {{"W", "Width", 4, 6000, 200, 1, " mm"}, {"H", "Height", 4, 6000, 150, 1, " mm"}, {"t", "Arm width", 1, 3000, 30, 1, " mm"}, {"b", "Base width", 1, 3000, 30, 1, " mm"}},
       [] (const std::vector<double> &v) {
          const double W = v[0], H = v[1], t = v[2];
          return polygon ({{0, 0}, {t, 0}, {t, H - v[3]}, {W - t, H - v[3]}, {W - t, 0}, {W, 0}, {W, H}, {0, H}});
       },
       [] (const std::vector<double> &v) { return 2 * v[2] >= v[0] - 1.0 || v[3] >= v[1] - 1.0 ? T ("The arms or the base leave no gap.") : QString (); },
       [] (const std::vector<double> &v) { return T ("U_part_%1x%2").arg (n0 (v[0]), n0 (v[1])); }},

      {"z_shape", "Z part", "Z part: steps, offset brackets, stops.",
       {{"a", "Top flange", 2, 6000, 80, 1, " mm"}, {"b", "Bottom flange", 2, 6000, 80, 1, " mm"}, {"h", "Height", 2, 6000, 120, 1, " mm"}, {"t", "Width", 1, 3000, 25, 1, " mm"}},
       [] (const std::vector<double> &v) {
          const double a = v[0], b = v[1], h = v[2], t = v[3];
          return polygon ({{0, 0}, {a, 0}, {a, h - t}, {a - t + b, h - t}, {a - t + b, h}, {a - t, h}, {a - t, t}, {0, t}});
       },
       [] (const std::vector<double> &v) { return v[3] >= std::min ({v[0], v[1], v[2] / 2}) ? T ("The width is too big for the flanges.") : QString (); },
       [] (const std::vector<double> &v) { return T ("Z_part_%1").arg (n0 (v[2])); }},

      {"cross", "Cross", "Cross: stiffeners, four-bar joints, signs.",
       {{"W", "Width", 4, 6000, 200, 1, " mm"}, {"H", "Height", 4, 6000, 200, 1, " mm"}, {"t", "Arm width", 1, 3000, 50, 1, " mm"}},
       [] (const std::vector<double> &v) {
          const double W = v[0], H = v[1], t = v[2], x0 = (W - t) / 2, y0 = (H - t) / 2;
          return polygon ({{x0, 0}, {x0 + t, 0}, {x0 + t, y0}, {W, y0}, {W, y0 + t}, {x0 + t, y0 + t}, {x0 + t, H}, {x0, H}, {x0, y0 + t}, {0, y0 + t}, {0, y0}, {x0, y0}});
       },
       [] (const std::vector<double> &v) { return v[2] >= std::min (v[0], v[1]) ? T ("The arms are wider than the cross.") : QString (); },
       [] (const std::vector<double> &v) { return T ("cross_%1x%2").arg (n0 (v[0]), n0 (v[1])); }},

      // ---------------------------------------------------------------- mechanics
      {"sprocket", "Chain sprocket", "Sprocket for roller chain (ISO 606), with the seat of each roller and a hole for the "
                                      "shaft.",
       {{"z", "Teeth", 6, 150, 18, 0, ""}, {"p", "Chain pitch", 4, 120, 12.7, 2, " mm"}, {"dr", "Roller Ø", 2, 80, 8.51, 2, " mm"}, {"d", "Shaft Ø (0 = none)", 0, 2000, 20, 1, " mm"}},
       [] (const std::vector<double> &v) {
          const int z = static_cast<int> (v[0]);
          const double p = v[1], dr = v[2];
          const double rp = p / (2 * std::sin (kPi / z));
          const double ro = p * (0.6 + 1 / std::tan (kPi / z)) / 2;
          QPainterPath seats;
          for (int i = 0; i < z; ++i) {
             const double a = 2 * kPi * i / z - kPi / 2;
             seats.addPath (circlePath (ro + rp * std::cos (a), ro + rp * std::sin (a), dr * 1.02));
          }
          QPainterPath p2 = circlePath (ro, ro, 2 * ro).subtracted (seats.simplified ());
          if (v[3] > 0) {
             p2.addPath (circlePath (ro, ro, v[3]));
          }
          return p2;
       },
       [] (const std::vector<double> &v) {
          if (v[2] >= v[1] * 0.85) {
             return T ("The roller is too big for that pitch.");
          }
          const double rp = v[1] / (2 * std::sin (kPi / v[0]));
          return v[3] > 2 * (rp - v[2]) - 6.0 ? T ("The shaft is too big for the sprocket.") : QString ();
       },
       [] (const std::vector<double> &v) { return T ("sprocket_z%1_p%2").arg (static_cast<int> (v[0])).arg (QString::number (v[1])); }},

      {"keyed", "Wheel with keyway", "Disc with a hole for the shaft and its keyway (DIN 6885), so it does not turn on the "
                                       "shaft.",
       {{"D", "Outer Ø", 4, 3000, 120, 1, " mm"}, {"d", "Shaft Ø", 1, 2000, 30, 1, " mm"}, {"b", "Key width", 0.5, 200, 8, 1, " mm"}, {"t", "Keyway depth", 0.1, 200, 3.3, 1, " mm"}},
       [] (const std::vector<double> &v) {
          const double c = v[0] / 2;
          QPainterPath key;
          key.addRect (QRectF (c - v[2] / 2, c - v[1] / 2 - v[3], v[2], v[1] / 2 + v[3]));
          QPainterPath hole = circlePath (c, c, v[1]).united (key);
          QPainterPath p = circlePath (c, c, v[0]);
          p.addPath (hole);
          return p;
       },
       [] (const std::vector<double> &v) {
          if (v[2] >= v[1]) {
             return T ("The key is wider than the shaft.");
          }
          return v[1] / 2 + v[3] > v[0] / 2 - 3.0 ? T ("The keyway goes out: a bigger disc.") : QString ();
       },
       [] (const std::vector<double> &v) { return T ("keyed_wheel_%1_d%2").arg (n0 (v[0]), n0 (v[1])); }},

      {"rack", "Rack", "Straight toothed bar (20° pressure angle) that meshes with a gear of the same module.",
       {{"L", "Length", 10, 6000, 200, 1, " mm"}, {"m", "Module", 0.5, 50, 2, 2, " mm"}, {"H", "Height of the bar under the teeth", 1, 1000, 20, 1, " mm"}},
       [] (const std::vector<double> &v) {
          const double m = v[1], pitch = kPi * m, tn = std::tan (20.0 * kPi / 180.0);
          const double root = 2.25 * m, n = std::floor (v[0] / pitch);
          const double L = n * pitch;
          std::vector<QPointF> pts {{0, root + v[2]}, {0, root}};
          for (int i = 0; i < static_cast<int> (n); ++i) {
             const double cx = i * pitch + pitch / 2;
             pts.emplace_back (cx - (pitch / 4 + 1.25 * m * tn), root);
             pts.emplace_back (cx - (pitch / 4 - m * tn), 0);
             pts.emplace_back (cx + (pitch / 4 - m * tn), 0);
             pts.emplace_back (cx + (pitch / 4 + 1.25 * m * tn), root);
          }
          pts.emplace_back (L, root);
          pts.emplace_back (L, root + v[2]);
          return polygon (pts);
       },
       [] (const std::vector<double> &v) { return v[0] < 2 * kPi * v[1] ? T ("Too short for that module: fewer than two teeth fit.") : QString (); },
       [] (const std::vector<double> &v) { return T ("rack_m%1_%2").arg (QString::number (v[1]), n0 (v[0])); }},

      // ---------------------------------------------------------------- decoration and signs
      {"arrow", "Arrow", "Arrow for signage and signs.",
       {{"L", "Length", 4, 6000, 200, 1, " mm"}, {"w", "Shaft width", 1, 3000, 40, 1, " mm"}, {"H", "Head width", 2, 3000, 100, 1, " mm"}, {"hl", "Head length", 1, 3000, 70, 1, " mm"}},
       [] (const std::vector<double> &v) {
          const double L = v[0], w = v[1], H = v[2], hl = v[3], c = H / 2;
          return polygon ({{0, c - w / 2}, {L - hl, c - w / 2}, {L - hl, 0}, {L, c}, {L - hl, H}, {L - hl, c + w / 2}, {0, c + w / 2}});
       },
       [] (const std::vector<double> &v) { return v[1] >= v[2] || v[3] >= v[0] ? T ("The head must be wider than the shaft and shorter than the arrow.") : QString (); },
       [] (const std::vector<double> &v) { return T ("arrow_%1").arg (n0 (v[0])); }},

      {"heart", "Heart", "Heart, for decoration, gifts and signs.",
       {{"W", "Width", 5, 6000, 120, 1, " mm"}},
       [] (const std::vector<double> &v) {
          std::vector<QPointF> pts;
          const double k = v[0] / 34.0;
          for (int i = 0; i < 240; ++i) {
             const double t = 2 * kPi * i / 240;
             const double x = 16 * std::pow (std::sin (t), 3);
             const double y = 13 * std::cos (t) - 5 * std::cos (2 * t) - 2 * std::cos (3 * t) - std::cos (4 * t);
             pts.emplace_back ((x + 17) * k, (13 - y) * k);
          }
          return polygon (pts);
       },
       [] (const std::vector<double> &) { return QString (); },
       [] (const std::vector<double> &v) { return T ("heart_%1").arg (n0 (v[0])); }},

      {"crescent", "Moon", "Crescent moon: a disc with another, offset one taken away.",
       {{"D", "Ø", 4, 6000, 150, 1, " mm"}, {"c", "Cut Ø", 2, 6000, 130, 1, " mm"}, {"o", "Offset of the cut", 0, 6000, 50, 1, " mm"}},
       [] (const std::vector<double> &v) {
          const double r = v[0] / 2;
          return circlePath (r, r, v[0]).subtracted (circlePath (r + v[2], r, v[1]));
       },
       [] (const std::vector<double> &v) {
          const double r = v[0] / 2, c = v[1] / 2;
          if (v[2] + c <= r + 1.0) {
             return T ("The cut is inside the disc: it would be a hole. More offset.");
          }
          if (v[2] - c >= r - 1.0) {
             return T ("The cut does not touch the disc: less offset.");
          }
          return v[2] - c <= -r + 1.0 ? T ("The cut splits the disc in two.") : QString ();
       },
       [] (const std::vector<double> &v) { return T ("moon_%1").arg (n0 (v[0])); }},

      {"drop", "Drop", "Water drop: decoration, pendants, signage.",
       {{"D", "Ø of the round part", 2, 3000, 80, 1, " mm"}, {"L", "Total length", 2, 6000, 130, 1, " mm"}},
       [] (const std::vector<double> &v) {
          std::vector<QPointF> pts;
          const double r = v[0] / 2;
          ring (pts, r, v[1] - r, r, 144);
          pts.emplace_back (r, 0);
          return hull (pts);
       },
       [] (const std::vector<double> &v) { return v[1] < v[0] + 2.0 ? T ("The length must be greater than the Ø.") : QString (); },
       [] (const std::vector<double> &v) { return T ("drop_%1").arg (n0 (v[1])); }},
   };
   return list;
}

namespace
{
QString myPartsPath ()
{
   return QDir (QStandardPaths::writableLocation (QStandardPaths::AppDataLocation)).filePath (QStringLiteral ("mis_piezas.svg"));
}
} // namespace

std::vector<Part> myParts ()
{
   QFile f (myPartsPath ());
   if (!f.open (QIODevice::ReadOnly)) {
      return {};
   }
   return PartIo::fromSvg (f.readAll ());
}

bool setMyParts (const std::vector<Part> &parts)
{
   QDir ().mkpath (QFileInfo (myPartsPath ()).absolutePath ());
   if (parts.empty ()) {
      QFile::remove (myPartsPath ());
      return true;
   }
   QSaveFile f (myPartsPath ());
   if (!f.open (QIODevice::WriteOnly)) {
      return false;
   }
   f.write (PartIo::toSvg (parts));
   return f.commit ();
}

bool addMyPart (const Part &part)
{
   std::vector<Part> mine = myParts ();
   Part p = part;
   p.copies = 1;
   auto same = std::find_if (mine.begin (), mine.end (), [&] (const Part &m) { return m.id == p.id; });
   if (same != mine.end ()) {
      *same = p;
   } else {
      mine.push_back (p);
   }
   return setMyParts (mine);
}

QStringList categories ()
{
   return {T ("Plates"), T ("Round"), T ("Flanges and joints"), T ("Profiles and stiffeners"), T ("Mechanical"), T ("Decoration and signs")};
}

QString category (const Shape &shape)
{
   static const std::map<std::string, const char *> groups {
      {"rect", "Plates"}, {"rect_holes", "Plates"}, {"slot_plate", "Plates"}, {"chamfer_rect", "Plates"}, {"baseplate", "Plates"},
      {"frame", "Plates"}, {"perforated", "Plates"}, {"trapezoid", "Plates"}, {"triangle", "Plates"},
      {"washer", "Round"}, {"split_washer", "Round"}, {"ellipse", "Round"}, {"half_disc", "Round"}, {"eccentric", "Round"},
      {"spoked", "Round"}, {"arc", "Round"}, {"polygon", "Round"},
      {"flange", "Flanges and joints"}, {"square_flange", "Flanges and joints"}, {"oval_flange", "Flanges and joints"}, {"lug", "Flanges and joints"},
      {"corner_plate", "Flanges and joints"},
      {"angle", "Profiles and stiffeners"}, {"t_plate", "Profiles and stiffeners"}, {"u_shape", "Profiles and stiffeners"}, {"z_shape", "Profiles and stiffeners"},
      {"cross", "Profiles and stiffeners"}, {"gusset", "Profiles and stiffeners"}, {"slotted", "Profiles and stiffeners"},
      {"gear", "Mechanical"}, {"sprocket", "Mechanical"}, {"keyed", "Mechanical"}, {"rack", "Mechanical"}, {"link", "Mechanical"}, {"lever", "Mechanical"},
      {"star", "Decoration and signs"}, {"arrow", "Decoration and signs"}, {"heart", "Decoration and signs"}, {"crescent", "Decoration and signs"},
      {"drop", "Decoration and signs"},
   };
   const auto it = groups.find (shape.id);
   return T (it != groups.end () ? it->second : "Plates");
}

Part make (const Shape &shape, const std::vector<double> &values, const QString &name, int copies)
{
   Part part;
   part.id = name.toStdString ();
   part.copies = copies;
   if (values.size () != shape.params.size () || !shape.check (values).isEmpty ()) {
      return part;
   }
   const double scale = static_cast<double> (Config::SCALE);
   // Curves are flattened in 1/20 mm units (fine enough), then simplified to 0.01 mm.
   const QPainterPath path = shape.build (values);
   QTransform fine;
   fine.scale (20.0, 20.0);
   std::vector<Ring> rings;
   for (const QPolygonF &poly : path.toSubpathPolygons (fine)) {
      Ring ring;
      for (const QPointF &p : poly) {
         const Point q {static_cast<i64> (std::llround (p.x () / 20.0 * scale)), static_cast<i64> (std::llround (p.y () / 20.0 * scale))};
         if (ring.empty () || ring.back ().x != q.x || ring.back ().y != q.y) {
            ring.push_back (q);
         }
      }
      if (ring.size () > 2 && ring.front ().x == ring.back ().x && ring.front ().y == ring.back ().y) {
         ring.pop_back ();
      }
      if (ring.size () >= 3) {
         rings.push_back (std::move (ring));
      }
   }
   OutlineOptions options;
   options.nonZero = false; // holes are subpaths inside the outline
   options.simplify = 0.01 * scale;
   std::vector<Polygon> regions = Outline::regions (rings, options);
   if (regions.empty ()) {
      return part;
   }
   std::sort (regions.begin (), regions.end (), [] (const Polygon &a, const Polygon &b) { return Geometry::area (a) > Geometry::area (b); });
   const Box box = Geometry::boundingBox (regions[0].outer);
   part.shape = Geometry::translatePoly (regions[0], -box.min_x, -box.min_y);
   Geometry::normalize (part.shape);
   return part;
}
} // namespace PartLibrary

// =========================================================================== dialog

namespace
{
QIcon thumbnail (const PartLibrary::Shape &shape)
{
   std::vector<double> v;
   for (const auto &p : shape.params) {
      v.push_back (p.value);
   }
   const QPainterPath path = shape.build (v);
   QPixmap pix (64, 64);
   pix.fill (Qt::transparent);
   QPainter p (&pix);
   p.setRenderHint (QPainter::Antialiasing);
   const QRectF b = path.boundingRect ();
   const double k = 54.0 / std::max (b.width (), b.height ());
   p.translate (32, 32);
   p.scale (k, k);
   p.translate (-b.center ());
   QPainterPath fill = path;
   fill.setFillRule (Qt::OddEvenFill);
   QPen pen (Theme::colors ().accent, 1.5 / k);
   p.setPen (pen);
   QColor brush = Theme::colors ().accent;
   brush.setAlpha (90);
   p.setBrush (brush);
   p.drawPath (fill);
   return QIcon (pix);
}
} // namespace

namespace
{
QPainterPath pathOf (const Part &part)
{
   const double k = Config::invSCALE ();
   QPainterPath path;
   auto add = [&] (const Ring &ring) {
      QPolygonF poly;
      for (const auto &pt : ring) {
         poly << QPointF (pt.x * k, pt.y * k);
      }
      path.addPolygon (poly);
      path.closeSubpath ();
   };
   add (part.shape.outer);
   for (const Ring &h : part.shape.holes) {
      add (h);
   }
   return path;
}

QIcon thumbnail (const QPainterPath &path)
{
   QPixmap pix (64, 64);
   pix.fill (Qt::transparent);
   QPainter p (&pix);
   p.setRenderHint (QPainter::Antialiasing);
   const QRectF b = path.boundingRect ();
   const double k = 54.0 / std::max (1e-6, std::max (b.width (), b.height ()));
   p.translate (32, 32);
   p.scale (k, k);
   p.translate (-b.center ());
   QPainterPath fill = path;
   fill.setFillRule (Qt::OddEvenFill);
   p.setPen (QPen (Theme::colors ().success, 1.5 / k));
   QColor brush = Theme::colors ().success;
   brush.setAlpha (90);
   p.setBrush (brush);
   p.drawPath (fill);
   return QIcon (pix);
}
} // namespace

PartLibraryDialog::PartLibraryDialog (QWidget *parent) : QDialog (parent)
{
   setWindowTitle (T ("Parts library"));
   auto *h = new QHBoxLayout (this);
   auto *left = new QVBoxLayout;
   search_ = new QLineEdit;
   search_->setPlaceholderText (T ("Search (flange, holes, wheel…)"));
   search_->setClearButtonEnabled (true);
   left->addWidget (search_);
   list_ = new QListWidget;
   list_->setIconSize (QSize (36, 36));
   list_->setMinimumWidth (230);
   list_->setMaximumWidth (260);
   list_->setSpacing (1);
   // By groups: a header, then its shapes. Each shape's row keeps its index in shapes().
   const auto &all = PartLibrary::shapes ();
   for (const QString &group : PartLibrary::categories ()) {
      auto *header = new QListWidgetItem (group.toUpper ());
      QFont f = header->font ();
      f.setBold (true);
      f.setPointSizeF (f.pointSizeF () * 0.85);
      header->setFont (f);
      header->setForeground (Theme::colors ().muted);
      header->setFlags (Qt::NoItemFlags);
      header->setData (Qt::UserRole, -1);
      header->setData (Qt::UserRole + 1, group);
      list_->addItem (header);
      for (int i = 0; i < static_cast<int> (all.size ()); ++i) {
         if (PartLibrary::category (all[static_cast<size_t> (i)]) != group) {
            continue;
         }
         auto *item = new QListWidgetItem (thumbnail (all[static_cast<size_t> (i)]), T (all[static_cast<size_t> (i)].name));
         item->setToolTip (T (all[static_cast<size_t> (i)].description));
         item->setData (Qt::UserRole, i);
         item->setData (Qt::UserRole + 1, group);
         list_->addItem (item);
      }
   }
   {
      // The user's own parts, as they are.
      myParts_ = PartLibrary::myParts ();
      const QString group = T ("My parts");
      auto *header = new QListWidgetItem (group.toUpper ());
      QFont f = header->font ();
      f.setBold (true);
      f.setPointSizeF (f.pointSizeF () * 0.85);
      header->setFont (f);
      header->setForeground (Theme::colors ().muted);
      header->setFlags (Qt::NoItemFlags);
      header->setData (Qt::UserRole, -1);
      header->setData (Qt::UserRole + 1, group);
      list_->insertItem (0, header);
      int row = 1;
      for (size_t k = 0; k < myParts_.size (); ++k) {
         auto *item = new QListWidgetItem (thumbnail (pathOf (myParts_[k])), QString::fromStdString (myParts_[k].id));
         item->setToolTip (T ("Your part: as you saved it"));
         item->setData (Qt::UserRole, -2 - static_cast<int> (k));
         item->setData (Qt::UserRole + 1, group);
         list_->insertItem (row++, item);
      }
      if (myParts_.empty ()) {
         auto *hint = new QListWidgetItem (T ("Right click on a part of the list › Save in my library"));
         hint->setFlags (Qt::NoItemFlags);
         hint->setForeground (Theme::colors ().muted);
         hint->setData (Qt::UserRole, -1);
         hint->setData (Qt::UserRole + 1, group);
         QFont hf = hint->font ();
         hf.setItalic (true);
         hf.setPointSizeF (hf.pointSizeF () * 0.85);
         hint->setFont (hf);
         list_->insertItem (row, hint);
      }
   }
   left->addWidget (list_, 1);
   auto *count = new QLabel (T ("%1 shapes · %2 of yours").arg (all.size ()).arg (myParts_.size ()));
   count->setObjectName (QStringLiteral ("muted"));
   left->addWidget (count);
   h->addLayout (left);

   auto *right = new QVBoxLayout;
   title_ = new QLabel;
   title_->setObjectName (QStringLiteral ("title"));
   QFont tf = title_->font ();
   tf.setPointSizeF (tf.pointSizeF () * 1.25);
   tf.setBold (true);
   title_->setFont (tf);
   description_ = new QLabel;
   description_->setWordWrap (true);
   description_->setObjectName (QStringLiteral ("muted"));
   right->addWidget (title_);
   right->addWidget (description_);
   auto *columns = new QHBoxLayout;
   formHost_ = new QWidget;
   form_ = new QFormLayout (formHost_);
   form_->setContentsMargins (0, 0, 0, 0);
   auto *formColumn = new QVBoxLayout;
   formColumn->addWidget (formHost_);
   auto *extra = new QFormLayout;
   name_ = new QLineEdit;
   copies_ = new QSpinBox;
   copies_->setRange (1, 9999);
   extra->addRow (T ("Name"), name_);
   extra->addRow (T ("Quantity"), copies_);
   formColumn->addLayout (extra);
   formColumn->addStretch ();
   columns->addLayout (formColumn, 1);
   preview_ = new RegionPreview;
   preview_->setMinimumSize (300, 260);
   columns->addWidget (preview_, 1);
   right->addLayout (columns, 1);
   summary_ = new QLabel;
   summary_->setObjectName (QStringLiteral ("muted"));
   summary_->setWordWrap (true);
   right->addWidget (summary_);
   auto *buttons = new QDialogButtonBox (QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
   ok_ = buttons->button (QDialogButtonBox::Ok);
   ok_->setText (T ("Add to the list"));
   ok_->setObjectName (QStringLiteral ("accent"));
   buttons->button (QDialogButtonBox::Cancel)->setText (T ("Close"));
   // Several parts in a row without closing: each goes to the list at once.
   addMore_ = buttons->addButton (T ("Add and continue"), QDialogButtonBox::ActionRole);
   addMore_->setToolTip (T ("Adds this part to the list and keeps the library open for the next one"));
   forget_ = buttons->addButton (T ("Remove from my library"), QDialogButtonBox::ResetRole);
   forget_->hide ();
   right->addWidget (buttons);
   connect (addMore_, &QPushButton::clicked, this, [this] {
      const Part p = part ();
      if (!p.shape.IsPolygonEmpty ()) {
         emit added (p);
         summary_->setText (summary_->text () + T ("  ·  <b>added to the list</b>"));
      }
   });
   connect (forget_, &QPushButton::clicked, this, [this] {
      if (mine_ < 0 || mine_ >= static_cast<int> (myParts_.size ())) {
         return;
      }
      const std::string id = myParts_[static_cast<size_t> (mine_)].id;
      myParts_.erase (myParts_.begin () + mine_);
      PartLibrary::setMyParts (myParts_);
      for (int row = 0; row < list_->count (); ++row) {
         if (list_->item (row)->text () == QString::fromStdString (id) && list_->item (row)->data (Qt::UserRole).toInt () <= -2) {
            delete list_->takeItem (row);
            break;
         }
      }
      // The rows after it point one place earlier now.
      for (int row = 0; row < list_->count (); ++row) {
         const int i = list_->item (row)->data (Qt::UserRole).toInt ();
         if (i <= -2 && -2 - i > mine_) {
            list_->item (row)->setData (Qt::UserRole, i + 1);
         }
      }
      mine_ = -1;
      selectShape (QLatin1String (PartLibrary::shapes ().front ().id));
   });
   h->addLayout (right, 1);
   connect (buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
   connect (buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
   connect (list_, &QListWidget::currentItemChanged, this, [this] (QListWidgetItem *item) {
      const int i = item ? item->data (Qt::UserRole).toInt () : -1;
      if (i >= 0) {
         showShape (i);
      } else if (i <= -2) {
         showMyPart (-2 - i);
      }
   });
   connect (search_, &QLineEdit::textChanged, this, &PartLibraryDialog::filter);
   connect (name_, &QLineEdit::textEdited, this, [this] { nameEdited_ = true; });
   resize (900, 600);
   const QString last = QSettings ().value (QStringLiteral ("biblioteca/forma")).toString ();
   if (last.isEmpty () || !selectShape (last)) {
      selectShape (QLatin1String (PartLibrary::shapes ().front ().id));
   }
   connect (this, &QDialog::accepted, this, [this] {
      // Remember the shape and its measures for next time.
      if (current_ < 0) {
         return;
      }
      QSettings s;
      const auto &shape = PartLibrary::shapes ()[static_cast<size_t> (current_)];
      s.setValue (QStringLiteral ("biblioteca/forma"), QLatin1String (shape.id));
      for (size_t i = 0; i < fields_.size (); ++i) {
         s.setValue (QStringLiteral ("biblioteca/%1/%2").arg (QLatin1String (shape.id), QLatin1String (shape.params[i].key)), fields_[i]->value ());
      }
   });
}

void PartLibraryDialog::showMyPart (int index)
{
   if (index < 0 || index >= static_cast<int> (myParts_.size ())) {
      return;
   }
   current_ = -1;
   mine_ = index;
   const Part &p = myParts_[static_cast<size_t> (index)];
   title_->setText (QString::fromStdString (p.id));
   description_->setText (T ("A part of yours, saved as it was: it has no sizes to change. To edit it, add it and "
                             "open it in the editor."));
   while (form_->rowCount () > 0) {
      form_->removeRow (0);
   }
   fields_.clear ();
   name_->setText (QString::fromStdString (p.id));
   nameEdited_ = true;
   forget_->show ();
   rebuild ();
}

void PartLibraryDialog::showShape (int index)
{
   if (index < 0 || index >= static_cast<int> (PartLibrary::shapes ().size ())) {
      return;
   }
   current_ = index;
   mine_ = -1;
   if (forget_) {
      forget_->hide ();
   }
   const auto &shape = PartLibrary::shapes ()[static_cast<size_t> (index)];
   title_->setText (T (shape.name));
   description_->setText (T (shape.description));
   while (form_->rowCount () > 0) {
      form_->removeRow (0);
   }
   fields_.clear ();
   QSettings s;
   for (const auto &param : shape.params) {
      auto *f = new DecimalSpinBox;
      f->setDecimals (param.decimals);
      f->setRange (param.min, param.max);
      f->setSuffix (T (param.suffix));
      f->setValue (s.value (QStringLiteral ("biblioteca/%1/%2").arg (QLatin1String (shape.id), QLatin1String (param.key)), param.value).toDouble ());
      if (param.decimals == 0) {
         f->setSingleStep (1);
      }
      connect (f, QOverload<double>::of (&QDoubleSpinBox::valueChanged), this, &PartLibraryDialog::rebuild);
      form_->addRow (T (param.label), f);
      fields_.push_back (f);
   }
   nameEdited_ = false;
   rebuild ();
}

std::vector<double> PartLibraryDialog::values () const
{
   std::vector<double> v;
   for (const auto *f : fields_) {
      v.push_back (f->value ());
   }
   return v;
}

void PartLibraryDialog::rebuild ()
{
   if (mine_ >= 0) {
      const Part p = part ();
      problem_.clear ();
      ok_->setEnabled (true);
      addMore_->setEnabled (true);
      preview_->setRegions ({p.shape});
      const Box b = Geometry::boundingBox (p.shape.outer);
      const double k = Config::invSCALE ();
      const QLocale loc;
      summary_->setText (T ("%1 × %2 mm  ·  %3").arg (loc.toString ((b.max_x - b.min_x) * k, 'f', 1), loc.toString ((b.max_y - b.min_y) * k, 'f', 1))
                               .arg (p.shape.holes.empty () ? T ("no holes") : T ("%1 holes").arg (p.shape.holes.size ())));
      return;
   }
   if (current_ < 0) {
      return;
   }
   const auto &shape = PartLibrary::shapes ()[static_cast<size_t> (current_)];
   const std::vector<double> v = values ();
   problem_ = shape.check (v);
   if (!nameEdited_) {
      name_->setText (shape.partName (v));
   }
   const Part p = PartLibrary::make (shape, v, name_->text (), copies_->value ());
   ok_->setEnabled (problem_.isEmpty () && !p.shape.IsPolygonEmpty ());
   addMore_->setEnabled (ok_->isEnabled ());
   if (!problem_.isEmpty () || p.shape.IsPolygonEmpty ()) {
      preview_->setRegions ({});
      summary_->setText (QStringLiteral ("<span style='color:%1'>%2</span>").arg (Theme::colors ().warning.name (), problem_.toHtmlEscaped ()));
      return;
   }
   preview_->setRegions ({p.shape});
   const Box b = Geometry::boundingBox (p.shape.outer);
   const double k = Config::invSCALE ();
   const QLocale loc;
   const size_t holes = p.shape.holes.size ();
   summary_->setText (T ("%1 × %2 mm  ·  %3  ·  %4 cm²  ·  %5 vertices")
                            .arg (loc.toString ((b.max_x - b.min_x) * k, 'f', 1), loc.toString ((b.max_y - b.min_y) * k, 'f', 1))
                            .arg (holes == 0 ? T ("no holes") : holes == 1 ? T ("1 hole") : T ("%1 holes").arg (holes))
                            .arg (loc.toString (static_cast<double> (Geometry::area (p.shape)) * k * k / 100.0, 'f', 1))
                            .arg (p.shape.outer.size ()));
}

Part PartLibraryDialog::part () const
{
   if (mine_ >= 0 && mine_ < static_cast<int> (myParts_.size ())) {
      Part p = myParts_[static_cast<size_t> (mine_)];
      p.id = name_->text ().trimmed ().isEmpty () ? p.id : name_->text ().trimmed ().toStdString ();
      p.copies = copies_->value ();
      return p;
   }
   if (current_ < 0) {
      return Part {};
   }
   return PartLibrary::make (PartLibrary::shapes ()[static_cast<size_t> (current_)], values (), name_->text ().trimmed (), copies_->value ());
}

bool PartLibraryDialog::selectShape (const QString &id)
{
   for (int row = 0; row < list_->count (); ++row) {
      const int i = list_->item (row)->data (Qt::UserRole).toInt ();
      if (i >= 0 && id == QLatin1String (PartLibrary::shapes ()[static_cast<size_t> (i)].id)) {
         list_->item (row)->setHidden (false);
         list_->setCurrentRow (row);
         return true;
      }
   }
   return false;
}

void PartLibraryDialog::filter (const QString &text)
{
   // A shape shows if its name, description or group has the words; a group header if any of
   // its shapes shows.
   const QStringList words = text.simplified ().split (QLatin1Char (' '), Qt::SkipEmptyParts);
   auto plain = [] (QString s) {
      s = s.normalized (QString::NormalizationForm_D);
      s.remove (QRegularExpression (QStringLiteral ("\\p{Mn}")));
      return s.toLower ();
   };
   QHash<QString, bool> groupShown;
   for (int row = 0; row < list_->count (); ++row) {
      QListWidgetItem *item = list_->item (row);
      const int i = item->data (Qt::UserRole).toInt ();
      if (i == -1) {
         continue;
      }
      const QString hay = i >= 0 ? plain (T (PartLibrary::shapes ()[static_cast<size_t> (i)].name) + QLatin1Char (' ')
                                          + T (PartLibrary::shapes ()[static_cast<size_t> (i)].description) + QLatin1Char (' ')
                                          + item->data (Qt::UserRole + 1).toString ())
                                 : plain (item->text () + QLatin1Char (' ') + item->data (Qt::UserRole + 1).toString ());
      const bool shown = std::all_of (words.begin (), words.end (), [&] (const QString &w) { return hay.contains (plain (w)); });
      item->setHidden (!shown);
      groupShown[item->data (Qt::UserRole + 1).toString ()] |= shown;
   }
   for (int row = 0; row < list_->count (); ++row) {
      QListWidgetItem *item = list_->item (row);
      if (item->data (Qt::UserRole).toInt () == -1) {
         item->setHidden (!groupShown.value (item->data (Qt::UserRole + 1).toString ()) && !words.isEmpty ());
      }
   }
   // Keep a visible shape selected.
   if (!list_->currentItem () || list_->currentItem ()->isHidden ()) {
      for (int row = 0; row < list_->count (); ++row) {
         if (!list_->item (row)->isHidden () && list_->item (row)->data (Qt::UserRole).toInt () != -1) {
            list_->setCurrentRow (row);
            break;
         }
      }
   }
}

int PartLibraryDialog::visibleShapes () const
{
   int n = 0;
   for (int row = 0; row < list_->count (); ++row) {
      n += !list_->item (row)->isHidden () && list_->item (row)->data (Qt::UserRole).toInt () != -1;
   }
   return n;
}

void PartLibraryDialog::setSearch (const QString &text)
{
   search_->setText (text);
}

bool PartLibraryDialog::selectMyPart (const QString &name)
{
   for (int row = 0; row < list_->count (); ++row) {
      if (list_->item (row)->data (Qt::UserRole).toInt () <= -2 && list_->item (row)->text () == name) {
         list_->item (row)->setHidden (false);
         list_->setCurrentRow (row);
         return true;
      }
   }
   return false;
}

bool PartLibraryDialog::setValue (const QString &key, double value)
{
   if (current_ < 0) {
      return false;
   }
   const auto &shape = PartLibrary::shapes ()[static_cast<size_t> (current_)];
   for (size_t i = 0; i < shape.params.size (); ++i) {
      if (key == QLatin1String (shape.params[i].key)) {
         fields_[i]->setValue (value);
         return true;
      }
   }
   return false;
}

QString PartLibraryDialog::problem () const
{
   return problem_;
}
