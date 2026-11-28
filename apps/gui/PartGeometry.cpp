#include "PartGeometry.hpp"
#include "I18n.hpp"

#include "nestalis/Config.hpp"

#include <QRandomGenerator>
#include <QtMath>

#include <algorithm>
#include <cmath>

namespace
{
const double kScale = static_cast<double> (nestalis::Config::SCALE);
const double kEps = 1e-7;

QString T (const char *utf8)
{
   return I18n::text (utf8); // in the language of the interface
}

double cross (const QPointF &o, const QPointF &a, const QPointF &b)
{
   return (a.x () - o.x ()) * (b.y () - o.y ()) - (a.y () - o.y ()) * (b.x () - o.x ());
}

bool onSegment (const QPointF &a, const QPointF &b, const QPointF &p)
{
   return std::fabs (cross (a, b, p)) <= kEps && p.x () >= std::min (a.x (), b.x ()) - kEps
          && p.x () <= std::max (a.x (), b.x ()) + kEps && p.y () >= std::min (a.y (), b.y ()) - kEps
          && p.y () <= std::max (a.y (), b.y ()) + kEps;
}

/// Do segments ab and cd share at least one point?
bool segmentsMeet (const QPointF &a, const QPointF &b, const QPointF &c, const QPointF &d)
{
   const double d1 = cross (c, d, a), d2 = cross (c, d, b), d3 = cross (a, b, c), d4 = cross (a, b, d);
   if (((d1 > kEps && d2 < -kEps) || (d1 < -kEps && d2 > kEps)) && ((d3 > kEps && d4 < -kEps) || (d3 < -kEps && d4 > kEps))) {
      return true;
   }
   return onSegment (c, d, a) || onSegment (c, d, b) || onSegment (a, b, c) || onSegment (a, b, d);
}

double signedArea (const QPolygonF &ring)
{
   double sum = 0.0;
   for (int i = 0, j = ring.size () - 1; i < ring.size (); j = i++) {
      sum += ring[j].x () * ring[i].y () - ring[i].x () * ring[j].y ();
   }
   return sum / 2.0;
}

// ---------------------------------------------------------------- shape builders (random parts)

QPolygonF rectRing (double x, double y, double w, double h)
{
   return QPolygonF () << QPointF (x, y) << QPointF (x + w, y) << QPointF (x + w, y + h) << QPointF (x, y + h);
}

QPolygonF circleRing (double cx, double cy, double r, int n = 0)
{
   if (n <= 0) {
      n = qBound (12, static_cast<int> (std::lround (2.0 * M_PI * r / 6.0)), 40);
   }
   QPolygonF ring;
   for (int i = 0; i < n; ++i) {
      const double a = 2.0 * M_PI * i / n;
      ring << QPointF (cx + r * std::cos (a), cy + r * std::sin (a));
   }
   return ring;
}

QPolygonF roundedRectRing (double x, double y, double w, double h, double r)
{
   QPolygonF ring;
   const int seg = 4;
   const double cx[4] = {x + w - r, x + w - r, x + r, x + r};
   const double cy[4] = {y + r, y + h - r, y + h - r, y + r};
   const double a0[4] = {-90.0, 0.0, 90.0, 180.0};
   for (int c = 0; c < 4; ++c) {
      for (int i = 0; i <= seg; ++i) {
         const double a = qDegreesToRadians (a0[c] + 90.0 * i / seg);
         ring << QPointF (cx[c] + r * std::cos (a), cy[c] + r * std::sin (a));
      }
   }
   return ring;
}

QPolygonF points (std::initializer_list<QPointF> list)
{
   QPolygonF ring;
   for (const QPointF &p : list) {
      ring << p;
   }
   return ring;
}

/// Rounds every coordinate to 0.1 mm and drops repeated points.
QPolygonF tidy (const QPolygonF &ring)
{
   QPolygonF out;
   for (const QPointF &p : ring) {
      const QPointF q (std::round (p.x () * 10.0) / 10.0, std::round (p.y () * 10.0) / 10.0);
      if (out.isEmpty () || out.last () != q) {
         out << q;
      }
   }
   if (out.size () > 1 && out.first () == out.last ()) {
      out.removeLast ();
   }
   return out;
}
} // namespace

namespace PartGeometry
{

bool selfIntersects (const QPolygonF &ring)
{
   const int n = ring.size ();
   for (int i = 0; i < n; ++i) {
      for (int j = i + 1; j < n; ++j) {
         // neighbouring edges share a vertex: that is not a crossing
         if (j == i + 1 || (i == 0 && j == n - 1)) {
            continue;
         }
         if (segmentsMeet (ring[i], ring[(i + 1) % n], ring[j], ring[(j + 1) % n])) {
            return true;
         }
      }
   }
   // spikes: an edge that folds back exactly over the previous one
   for (int i = 0; i < n; ++i) {
      const QPointF &a = ring[i], &b = ring[(i + 1) % n], &c = ring[(i + 2) % n];
      if (std::fabs (cross (a, b, c)) <= kEps && QPointF::dotProduct (b - a, c - b) < 0) {
         return true;
      }
   }
   return false;
}

bool boundariesTouch (const QPolygonF &a, const QPolygonF &b)
{
   for (int i = 0; i < a.size (); ++i) {
      for (int j = 0; j < b.size (); ++j) {
         if (segmentsMeet (a[i], a[(i + 1) % a.size ()], b[j], b[(j + 1) % b.size ()])) {
            return true;
         }
      }
   }
   return false;
}

bool isInside (const QPolygonF &inner, const QPolygonF &outer)
{
   if (inner.isEmpty () || boundariesTouch (inner, outer)) {
      return false;
   }
   return outer.containsPoint (inner[0], Qt::OddEvenFill);
}

QString validate (const Drawing &drawing)
{
   if (drawing.isEmpty ()) {
      return T ("Draw the part’s outline first.");
   }
   const QPolygonF &outline = drawing.rings[0];
   if (std::fabs (signedArea (outline)) < 0.01) {
      return T ("The outline encloses no area.");
   }
   if (selfIntersects (outline)) {
      return T ("The outline crosses itself.");
   }
   for (int i = 1; i < drawing.rings.size (); ++i) {
      const QPolygonF &hole = drawing.rings[i];
      if (hole.size () < 3 || std::fabs (signedArea (hole)) < 0.01) {
         return T ("Hole %1 encloses no area.").arg (i);
      }
      if (selfIntersects (hole)) {
         return T ("Hole %1 crosses itself.").arg (i);
      }
      if (!isInside (hole, outline)) {
         return T ("Hole %1 goes out of the outline or touches it.").arg (i);
      }
      for (int j = 1; j < i; ++j) {
         const QPolygonF &other = drawing.rings[j];
         if (boundariesTouch (hole, other) || other.containsPoint (hole[0], Qt::OddEvenFill)
             || hole.containsPoint (other[0], Qt::OddEvenFill)) {
            return T ("Holes %1 and %2 overlap.").arg (j).arg (i);
         }
      }
   }
   return QString ();
}

double area (const Drawing &drawing)
{
   if (drawing.isEmpty ()) {
      return 0.0;
   }
   double total = std::fabs (signedArea (drawing.rings[0]));
   for (int i = 1; i < drawing.rings.size (); ++i) {
      total -= std::fabs (signedArea (drawing.rings[i]));
   }
   return total;
}

Drawing fromPart (const nestalis::Part &part)
{
   Drawing drawing;
   auto convert = [] (const nestalis::Ring &ring) {
      QPolygonF out;
      for (const auto &p : ring) {
         out << QPointF (p.x / kScale, p.y / kScale);
      }
      if (out.size () > 1 && out.first () == out.last ()) {
         out.removeLast ();
      }
      return out;
   };
   if (part.shape.outer.size () >= 3) {
      drawing.rings << convert (part.shape.outer);
      for (const auto &hole : part.shape.holes) {
         drawing.rings << convert (hole);
      }
   }
   return drawing;
}

void toPart (const Drawing &drawing, nestalis::Part &part)
{
   auto convert = [] (const QPolygonF &ring) {
      nestalis::Ring out;
      out.reserve (static_cast<size_t> (ring.size ()) + 1);
      for (const QPointF &p : ring) {
         out.push_back (nestalis::Point {static_cast<nestalis::i64> (std::llround (p.x () * kScale)),
                                         static_cast<nestalis::i64> (std::llround (p.y () * kScale))});
      }
      if (!out.empty ()) {
         out.push_back (out.front ()); // closed ring, as the SVG parser produces
      }
      return out;
   };
   part.shape = nestalis::Polygon {};
   if (drawing.isEmpty ()) {
      return;
   }
   part.shape.outer = convert (drawing.rings[0]);
   for (int i = 1; i < drawing.rings.size (); ++i) {
      part.shape.holes.push_back (convert (drawing.rings[i]));
   }
}

Drawing randomDrawing (QRandomGenerator &rng, QString *name)
{
   const auto real = [&] (double lo, double hi) { return lo + (hi - lo) * rng.generateDouble (); };
   const auto whole = [&] (int lo, int hi) { return lo + static_cast<int> (rng.bounded (hi - lo + 1)); };
   const auto chance = [&] (double p) { return rng.generateDouble () < p; };
   // Sizes spread evenly on a logarithmic scale: as many small parts as big ones.
   const auto size = [&] (double lo, double hi) { return std::round (lo * std::pow (hi / lo, rng.generateDouble ())); };

   for (int attempt = 0; attempt < 100; ++attempt) {
      Drawing d;
      QString what;

      switch (whole (0, 13)) {
         case 0: { // plate with a window or bolt holes
            const double w = size (40, 300), h = std::round (w * real (0.4, 1.0));
            const double r = chance (0.6) ? std::min (w, h) * real (0.05, 0.18) : 0.0;
            d.rings << (r > 1.0 ? roundedRectRing (0, 0, w, h, r) : rectRing (0, 0, w, h));
            what = T ("Plate");
            if (chance (0.5) && std::min (w, h) > 40) {
               const double m = std::min (w, h) * real (0.18, 0.3);
               d.rings << rectRing (m, m, w - 2 * m, h - 2 * m);
               what = T ("Frame");
            } else if (std::min (w, h) > 30) {
               const double hr = std::min (w, h) * real (0.05, 0.1), m = hr * 2.2;
               d.rings << circleRing (m, m, hr) << circleRing (w - m, m, hr) << circleRing (m, h - m, hr)
                       << circleRing (w - m, h - m, hr);
               what = T ("Drilled plate");
            }
            break;
         }
         case 1: { // L profile
            const double w = size (30, 280), h = std::round (w * real (0.6, 1.3)), t = std::round (std::min (w, h) * real (0.15, 0.4));
            d.rings << points ({{0, 0}, {w, 0}, {w, t}, {t, t}, {t, h}, {0, h}});
            what = T ("Angle bracket");
            break;
         }
         case 2: { // T profile
            const double w = size (30, 260), h = std::round (w * real (0.7, 1.3)), t = std::round (w * real (0.15, 0.3));
            const double s0 = std::round ((w - t) / 2);
            d.rings << points ({{0, 0}, {w, 0}, {w, t}, {s0 + t, t}, {s0 + t, h}, {s0, h}, {s0, t}, {0, t}});
            what = T ("T profile");
            break;
         }
         case 3: { // U profile
            const double w = size (40, 280), h = std::round (w * real (0.5, 1.0)), t = std::round (w * real (0.12, 0.25));
            d.rings << points ({{0, 0}, {w, 0}, {w, h}, {w - t, h}, {w - t, t}, {t, t}, {t, h}, {0, h}});
            what = T ("U profile");
            break;
         }
         case 4: { // regular polygon, maybe with a centre hole
            const int sides = whole (3, 8);
            const double r = size (12, 130);
            d.rings << circleRing (r, r, r, sides);
            if (chance (0.4) && r > 15) {
               d.rings << circleRing (r, r, r * real (0.2, 0.4));
            }
            what = T ("%1-sided polygon").arg (sides);
            break;
         }
         case 5: { // star
            const int tips = whole (4, 8);
            const double ro = size (20, 120), ri = ro * real (0.4, 0.65);
            QPolygonF ring;
            for (int i = 0; i < 2 * tips; ++i) {
               const double a = -M_PI / 2 + M_PI * i / tips, r = (i % 2 == 0) ? ro : ri;
               ring << QPointF (ro + r * std::cos (a), ro + r * std::sin (a));
            }
            d.rings << ring;
            what = T ("%1-pointed star").arg (tips);
            break;
         }
         case 6: { // gear
            const int teeth = whole (8, 16);
            const double ro = size (20, 110), ri = ro * real (0.72, 0.82);
            QPolygonF ring;
            for (int i = 0; i < teeth * 4; ++i) {
               const double a = 2.0 * M_PI * i / (teeth * 4), r = (i % 4 < 2) ? ro : ri;
               ring << QPointF (ro + r * std::cos (a), ro + r * std::sin (a));
            }
            d.rings << ring << circleRing (ro, ro, ro * real (0.15, 0.35));
            what = T ("Gear with %1 teeth").arg (teeth);
            break;
         }
         case 7: { // ring / washer / disc
            const double r = size (8, 130);
            d.rings << circleRing (r, r, r);
            what = T ("Disc");
            if (chance (0.7)) {
               d.rings << circleRing (r, r, r * real (0.3, 0.8));
               what = T ("Washer");
            }
            break;
         }
         case 8: { // irregular blob (star-shaped, so never self-intersecting)
            const int n = whole (6, 14);
            const double r = size (20, 140);
            QPolygonF ring;
            for (int i = 0; i < n; ++i) {
               const double a = 2.0 * M_PI * (i + real (-0.3, 0.3)) / n, rr = r * real (0.5, 1.0);
               ring << QPointF (r + rr * std::cos (a), r + rr * std::sin (a));
            }
            d.rings << ring;
            what = T ("Irregular part");
            break;
         }
         case 9: { // trapezoid / parallelogram / triangle
            const double w = size (25, 260), h = std::round (w * real (0.3, 0.9));
            const double a = std::round (w * real (0.0, 0.35)), b = std::round (w * real (0.0, 0.35));
            if (chance (0.3)) {
               d.rings << points ({{0, h}, {std::round (w * real (0.0, 1.0)), 0}, {w, h}});
               what = T ("Triangle");
            } else if (chance (0.5)) {
               d.rings << points ({{a, 0}, {w, 0}, {w - a, h}, {0, h}});
               what = T ("Parallelogram");
            } else {
               d.rings << points ({{a, 0}, {w - b, 0}, {w, h}, {0, h}});
               what = T ("Trapezoid");
            }
            break;
         }
         case 10: { // slotted link with two holes
            const double w = size (40, 240), h = std::round (std::max (10.0, w * real (0.18, 0.45))), r = h / 2;
            QPolygonF ring;
            for (int i = 0; i <= 8; ++i) {
               const double a = qDegreesToRadians (-90.0 + 180.0 * i / 8);
               ring << QPointF (w - r + r * std::cos (a), r + r * std::sin (a));
            }
            for (int i = 0; i <= 8; ++i) {
               const double a = qDegreesToRadians (90.0 + 180.0 * i / 8);
               ring << QPointF (r + r * std::cos (a), r + r * std::sin (a));
            }
            d.rings << ring << circleRing (r, r, r * 0.45) << circleRing (w - r, r, r * 0.45);
            what = T ("Link");
            break;
         }
         case 11: { // cross
            const double s = size (30, 200), t = std::round (s * real (0.2, 0.4)), a = std::round ((s - t) / 2);
            d.rings << points ({{a, 0}, {a + t, 0}, {a + t, a}, {s, a}, {s, a + t}, {a + t, a + t}, {a + t, s}, {a, s},
                                {a, a + t}, {0, a + t}, {0, a}, {a, a}});
            what = T ("Cross");
            break;
         }
         case 12: { // Z profile
            const double w = size (40, 240), h = std::round (w * real (0.5, 0.9)), t = std::round (h * real (0.2, 0.33));
            const double m = std::round (w * real (0.35, 0.5));
            d.rings << points ({{0, 0}, {m + t, 0}, {m + t, h - t}, {w, h - t}, {w, h}, {m, h}, {m, t}, {0, t}});
            what = T ("Z profile");
            break;
         }
         default: { // half ring
            const double ro = size (25, 140), ri = ro * real (0.35, 0.75);
            QPolygonF ring;
            const int no = 18, ni = 12;
            for (int i = 0; i <= no; ++i) {
               const double a = M_PI * i / no;
               ring << QPointF (ro + ro * std::cos (a), ro * std::sin (a));
            }
            for (int i = 0; i <= ni; ++i) {
               const double a = M_PI * (ni - i) / ni;
               ring << QPointF (ro + ri * std::cos (a), ri * std::sin (a));
            }
            d.rings << ring;
            what = T ("Half moon");
            break;
         }
      }

      for (QPolygonF &ring : d.rings) {
         ring = tidy (ring);
      }
      if (validate (d).isEmpty ()) {
         if (name) {
            *name = what;
         }
         return d;
      }
   }

   // Never reached in practice; a plain square is always valid.
   Drawing square;
   square.rings << rectRing (0, 0, 100, 100);
   if (name) {
      *name = T ("Plate");
   }
   return square;
}

} // namespace PartGeometry
