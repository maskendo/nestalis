#include "PartDrawings.hpp"
#include "I18n.hpp"

#include "nestalis/Config.hpp"
#include "nestalis/Geometry.hpp"
#include "nestalis/SheetMetal.hpp"

#include <QDate>
#include <QFontMetricsF>
#include <QLocale>
#include <QPageLayout>
#include <QPageSize>
#include <QPainter>
#include <QPainterPath>
#include <QPdfWriter>
#include <QRegularExpression>

#include <algorithm>
#include <cmath>
#include <map>

using namespace nestalis;

namespace
{
QString T (const char *text)
{
   return I18n::text (text);
}

QString num (double v, int decimals = 1)
{
   QString s = QLocale ().toString (v, 'f', decimals);
   const QChar point = QString (QLocale ().decimalPoint ()).at (0); // a QChar in Qt 5, a QString in Qt 6
   if (decimals > 0 && s.contains (point)) {
      while (s.endsWith (QLatin1Char ('0'))) {
         s.chop (1);
      }
      if (s.endsWith (point)) {
         s.chop (1);
      }
   }
   return s;
}

const double kInv = 1.0 / static_cast<double> (Config::SCALE);

double ringLength (const Ring &r)
{
   double len = 0.0;
   for (size_t i = 0; i < r.size (); ++i) {
      const Point &a = r[i], &b = r[(i + 1) % r.size ()];
      len += std::hypot (static_cast<double> (b.x - a.x), static_cast<double> (b.y - a.y)) * kInv;
   }
   return len;
}
} // namespace

namespace PartDrawings
{

std::vector<Hole> holes (const Part &part)
{
   std::vector<Hole> out;
   if (part.shape.outer.size () < 3) {
      return out;
   }
   const Box box = Geometry::boundingBox (part.shape.outer);
   for (const Ring &h : part.shape.holes) {
      if (h.size () < 3) {
         continue;
      }
      const Box b = Geometry::boundingBox (h);
      Hole hole;
      hole.width = (b.max_x - b.min_x) * kInv;
      hole.height = (b.max_y - b.min_y) * kInv;
      const double cx = (b.min_x + b.max_x) / 2.0 * kInv, cy = (b.min_y + b.max_y) / 2.0 * kInv;
      // Round: every point as far from the centre (within 2 %), with enough points to be a circle.
      double lo = 1e300, hi = 0.0;
      for (const Point &p : h) {
         const double r = std::hypot (p.x * kInv - cx, p.y * kInv - cy);
         lo = std::min (lo, r);
         hi = std::max (hi, r);
      }
      if (h.size () >= 12 && hi > 0.0 && (hi - lo) <= 0.02 * hi) {
         hole.diameter = lo + hi; // the mean radius, twice
      }
      hole.x = cx - box.min_x * kInv;
      hole.y = box.max_y * kInv - cy; // Y up, from the lower edge (the screen's Y goes down)
      out.push_back (hole);
   }
   std::sort (out.begin (), out.end (), [] (const Hole &a, const Hole &b) {
      return std::fabs (a.y - b.y) > 0.5 ? a.y < b.y : a.x < b.x;
   });
   return out;
}

double scaleFor (double width, double height, double roomWidth, double roomHeight)
{
   for (double s : {10.0, 5.0, 2.0, 1.0, 0.5, 0.2, 0.1, 0.05, 0.02, 0.01, 0.005}) {
      if (width * s <= roomWidth && height * s <= roomHeight) {
         return s;
      }
   }
   return 0.002;
}

QString scaleText (double scale)
{
   return scale >= 1.0 ? QStringLiteral ("%1:1").arg (std::lround (scale)) : QStringLiteral ("1:%1").arg (std::lround (1.0 / scale));
}

bool writePdf (const QString &path, const Input &in)
{
   if (in.parts.empty ()) {
      return false;
   }
   QPdfWriter pdf (path);
   pdf.setPageLayout (QPageLayout (QPageSize (QPageSize::A4), QPageLayout::Landscape, QMarginsF (0, 0, 0, 0)));
   pdf.setResolution (300);
   pdf.setTitle (T ("Part drawings · %1").arg (in.job));
   pdf.setCreator (T ("Nestalis"));
   QPainter p;
   if (!p.begin (&pdf)) {
      return false;
   }
   p.setRenderHint (QPainter::Antialiasing);
   const double dpmm = 300.0 / 25.4;
   auto u = [&] (double mm) { return mm * dpmm; };
   const QColor ink (20, 24, 32), thin (90, 96, 108), accent (37, 99, 235), orange (214, 128, 20), fillColour (236, 240, 248);
   auto font = [&] (double pt, bool bold = false) {
      QFont f (QStringLiteral ("Helvetica"));
      f.setPointSizeF (pt);
      f.setBold (bold);
      p.setFont (f);
   };
   auto text = [&] (double x, double y, double w, double h, const QString &s, int align = Qt::AlignLeft | Qt::AlignVCenter) {
      p.drawText (QRectF (u (x), u (y), u (w), u (h)), align, s);
   };
   auto pen = [&] (const QColor &c, double mm, Qt::PenStyle style = Qt::SolidLine) {
      QPen q (c, u (mm), style);
      q.setCapStyle (Qt::FlatCap);
      p.setPen (q);
   };
   auto arrow = [&] (const QPointF &tip, const QPointF &dir) { // tip in page px, dir unit
      const QPointF n (-dir.y (), dir.x ());
      QPolygonF head;
      head << tip << tip - dir * u (2.5) + n * u (0.8) << tip - dir * u (2.5) - n * u (0.8);
      p.setBrush (ink);
      p.setPen (Qt::NoPen);
      p.drawPolygon (head);
   };

   const double pageW = 297.0, pageH = 210.0, m = 10.0;
   const QString date = QLocale ().toString (QDate::currentDate (), QLocale::ShortFormat);
   const int pages = static_cast<int> (in.parts.size ());
   for (int page = 0; page < pages; ++page) {
      const Part &part = in.parts[static_cast<size_t> (page)];
      if (page > 0) {
         pdf.newPage ();
      }
      // ---- frame and title block
      pen (ink, 0.5);
      p.setBrush (Qt::NoBrush);
      p.drawRect (QRectF (u (m), u (m), u (pageW - 2 * m), u (pageH - 2 * m)));
      const double tbW = 118.0, tbH = 44.0, tbX = pageW - m - tbW, tbY = pageH - m - tbH;
      p.drawRect (QRectF (u (tbX), u (tbY), u (tbW), u (tbH)));
      const Box box = Geometry::boundingBox (part.shape.outer);
      const double w = (box.max_x - box.min_x) * kInv, h = (box.max_y - box.min_y) * kInv;
      double area = std::fabs (static_cast<double> (Geometry::area (part.shape))) * kInv * kInv;
      double cutLength = ringLength (part.shape.outer);
      for (const Ring &r : part.shape.holes) {
         cutLength += ringLength (r);
      }
      const double grams = area * in.thickness / 1000.0 * in.density;
      const std::vector<Hole> list = holes (part);
      const std::vector<size_t> bends = foldingLines (part);

      // The drawing's room: left of the hole table, above the title block's top.
      const bool table = !list.empty ();
      const double tableW = table ? 74.0 : 0.0;
      // Two places for it: wide, above the title block; or tall, to its left (down to the notes).
      const QRectF wide (m + 22.0, m + 16.0, pageW - 2 * m - 30.0 - tableW, pageH - 2 * m - tbH - 30.0);
      const QRectF tall (m + 22.0, m + 12.0, pageW - 2 * m - 30.0 - std::max (tableW, tbW), pageH - 2 * m - 12.0 - 24.0);
      const double wideScale = scaleFor (w, h, wide.width (), wide.height ()), tallScale = scaleFor (w, h, tall.width (), tall.height ());
      const QRectF room = tallScale > wideScale ? tall : wide;
      const double scale = std::max (wideScale, tallScale);
      const double dw = w * scale, dh = h * scale;
      const QPointF o (room.center ().x () - dw / 2.0, room.center ().y () - dh / 2.0); // the part's top left, mm on the page
      auto at = [&] (const Point &q) { return QPointF (u (o.x () + (q.x - box.min_x) * kInv * scale), u (o.y () + (q.y - box.min_y) * kInv * scale)); };

      // ---- the part
      QPainterPath shape;
      auto addRing = [&] (const Ring &r) {
         QPolygonF poly;
         for (const Point &q : r) {
            poly << at (q);
         }
         shape.addPolygon (poly);
         shape.closeSubpath ();
      };
      addRing (part.shape.outer);
      for (const Ring &r : part.shape.holes) {
         addRing (r);
      }
      shape.setFillRule (Qt::OddEvenFill);
      pen (ink, 0.45);
      p.setBrush (fillColour);
      p.drawPath (shape);
      // Bend lines, dashed, with their angles; marking lines thin.
      for (size_t k = 0; k < part.marks.size (); ++k) {
         const Ring &mk = part.marks[k];
         if (mk.size () < 2) {
            continue;
         }
         const double angle = part.bendAngle (k);
         pen (angle > 0.0 ? accent : angle < 0.0 ? orange : thin, 0.3, angle != 0.0 ? Qt::DashDotLine : Qt::DotLine);
         p.setBrush (Qt::NoBrush);
         QPolygonF line;
         for (const Point &q : mk) {
            line << at (q);
         }
         p.drawPolyline (line);
         if (angle != 0.0) {
            // Along the line, a quarter or three quarters of the way (one line and the next), so
            // the angles of near lines do not run into each other.
            font (7, true);
            p.setPen (angle > 0.0 ? accent : orange);
            const QPointF a = line.first (), b = line.last ();
            const double t = k % 2 == 0 ? 0.25 : 0.75;
            const QPointF spot = a + (b - a) * t;
            double deg = std::atan2 (b.y () - a.y (), b.x () - a.x ()) * 180.0 / M_PI;
            if (deg > 90.0) {
               deg -= 180.0;
            } else if (deg <= -90.0) {
               deg += 180.0;
            }
            p.save ();
            p.translate (spot);
            p.rotate (deg);
            p.drawText (QRectF (-u (14), -u (5.2), u (28), u (4.5)), Qt::AlignCenter, (angle > 0.0 ? T ("UP %1°") : T ("DOWN %1°")).arg (num (std::fabs (angle), 1)));
            p.restore ();
         }
      }
      // Hole centres: crosses and numbers.
      font (6.5, true);
      for (size_t i = 0; i < list.size (); ++i) {
         const Hole &hole = list[i];
         const QPointF c (u (o.x () + hole.x * scale), u (o.y () + (h - hole.y) * scale));
         pen (thin, 0.15, Qt::DashDotLine);
         const double r = std::max (hole.width, hole.height) * scale / 2.0 + 1.5;
         p.drawLine (c - QPointF (u (r), 0), c + QPointF (u (r), 0));
         p.drawLine (c - QPointF (0, u (r)), c + QPointF (0, u (r)));
         if (list.size () <= 60) {
            const QPointF tag = c + QPointF (u (r * 0.75 + 1.8), -u (r * 0.75 + 1.8));
            p.setPen (Qt::NoPen);
            p.setBrush (Qt::white);
            p.drawEllipse (tag, u (2.0), u (2.0));
            pen (ink, 0.2);
            p.setBrush (Qt::NoBrush);
            p.drawEllipse (tag, u (2.0), u (2.0));
            p.setPen (ink);
            p.drawText (QRectF (tag.x () - u (2.5), tag.y () - u (2.5), u (5), u (5)), Qt::AlignCenter, QString::number (i + 1));
         }
      }

      // ---- overall dimensions: the width under the part, the height on its left
      font (8);
      const double y0 = o.y () + dh + 9.0, x0 = o.x () - 9.0;
      pen (ink, 0.18);
      p.drawLine (QPointF (u (o.x ()), u (o.y () + dh + 1.0)), QPointF (u (o.x ()), u (y0 + 1.5)));
      p.drawLine (QPointF (u (o.x () + dw), u (o.y () + dh + 1.0)), QPointF (u (o.x () + dw), u (y0 + 1.5)));
      p.drawLine (QPointF (u (o.x ()), u (y0)), QPointF (u (o.x () + dw), u (y0)));
      arrow (QPointF (u (o.x ()), u (y0)), QPointF (-1, 0));
      arrow (QPointF (u (o.x () + dw), u (y0)), QPointF (1, 0));
      p.setPen (ink);
      text (o.x (), y0 - 5.0, dw, 4.5, num (w, 2), Qt::AlignHCenter | Qt::AlignBottom);
      pen (ink, 0.18);
      p.drawLine (QPointF (u (o.x () - 1.0), u (o.y ())), QPointF (u (x0 - 1.5), u (o.y ())));
      p.drawLine (QPointF (u (o.x () - 1.0), u (o.y () + dh)), QPointF (u (x0 - 1.5), u (o.y () + dh)));
      p.drawLine (QPointF (u (x0), u (o.y ())), QPointF (u (x0), u (o.y () + dh)));
      arrow (QPointF (u (x0), u (o.y ())), QPointF (0, -1));
      arrow (QPointF (u (x0), u (o.y () + dh)), QPointF (0, 1));
      p.save ();
      p.translate (u (x0 - 1.0), u (o.y () + dh / 2.0));
      p.rotate (-90);
      p.setPen (ink);
      p.drawText (QRectF (u (-dh / 2.0), u (-5.0), u (dh), u (4.5)), Qt::AlignHCenter | Qt::AlignBottom, num (h, 2));
      p.restore ();
      // The origin of the hole table: the lower left corner.
      if (table) {
         pen (accent, 0.3);
         const QPointF corner (u (o.x ()), u (o.y () + dh));
         p.drawLine (corner, corner + QPointF (u (6), 0));
         p.drawLine (corner, corner - QPointF (0, u (6)));
         font (6.5, true);
         p.setPen (accent);
         p.drawText (QRectF (corner.x () + u (1), corner.y () - u (5), u (10), u (4)), Qt::AlignLeft | Qt::AlignVCenter, QStringLiteral ("0,0"));
      }

      // ---- the hole table
      if (table) {
         const double tx = pageW - m - tableW, ty = m + 6.0;
         font (8, true);
         p.setPen (ink);
         text (tx, ty, tableW - 4.0, 5.0, T ("Holes (from the lower left corner)"));
         font (7, true);
         const double cols[] = {tx, tx + 9.0, tx + 29.0, tx + 49.0};
         const double rowH = 4.2;
         double y = ty + 6.5;
         p.setPen (thin);
         text (cols[0], y, 9.0, rowH, T ("No."));
         text (cols[1], y, 19.0, rowH, QStringLiteral ("X"), Qt::AlignRight | Qt::AlignVCenter);
         text (cols[2], y, 19.0, rowH, QStringLiteral ("Y"), Qt::AlignRight | Qt::AlignVCenter);
         text (cols[3], y, 20.0, rowH, T ("Size"), Qt::AlignRight | Qt::AlignVCenter);
         y += rowH;
         pen (thin, 0.15);
         p.drawLine (QPointF (u (tx), u (y)), QPointF (u (tx + tableW - 4.0), u (y)));
         font (7);
         p.setPen (ink);
         const int fits = static_cast<int> ((tbY - 6.0 - y) / rowH);
         for (int i = 0; i < static_cast<int> (list.size ()); ++i) {
            if (i >= fits - 1 && static_cast<int> (list.size ()) > fits) {
               text (cols[0], y, tableW, rowH, T ("… and %1 more").arg (static_cast<int> (list.size ()) - i));
               break;
            }
            const Hole &hole = list[static_cast<size_t> (i)];
            text (cols[0], y, 9.0, rowH, QString::number (i + 1));
            text (cols[1], y, 19.0, rowH, num (hole.x, 2), Qt::AlignRight | Qt::AlignVCenter);
            text (cols[2], y, 19.0, rowH, num (hole.y, 2), Qt::AlignRight | Qt::AlignVCenter);
            text (cols[3], y, 20.0, rowH,
                  hole.diameter > 0.0 ? QStringLiteral ("Ø") + num (hole.diameter, 2) : QStringLiteral ("%1×%2").arg (num (hole.width, 1), num (hole.height, 1)),
                  Qt::AlignRight | Qt::AlignVCenter);
            y += rowH;
         }
         // The same holes counted: "4 × Ø9".
         std::map<QString, int> sizes;
         for (const Hole &hole : list) {
            ++sizes[hole.diameter > 0.0 ? QStringLiteral ("Ø") + num (hole.diameter, 2) : QStringLiteral ("%1×%2").arg (num (hole.width, 1), num (hole.height, 1))];
         }
         QStringList summary;
         for (const auto &[size, n] : sizes) {
            summary << QStringLiteral ("%1 × %2").arg (n).arg (size);
         }
         font (7, true);
         p.setPen (accent);
         text (tx, y + 1.0, tableW - 4.0, 8.0, summary.join (QStringLiteral ("   ")), Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap);
      }

      // ---- notes, over the title block
      font (7);
      p.setPen (thin);
      QStringList notes;
      notes << T ("Dimensions in mm. Unless stated: ISO 2768-m.");
      if (!bends.empty ()) {
         notes << T ("Flat pattern: bend lines dash-dotted (blue up, orange down), %1 bends.").arg (bends.size ());
      }
      text (m + 3.0, pageH - m - 9.0, pageW - 2 * m - tbW - 6.0, 8.0, notes.join (QStringLiteral ("  ")), Qt::AlignLeft | Qt::AlignVCenter | Qt::TextWordWrap);

      // ---- title block contents
      const double rows[] = {tbY, tbY + 13.0, tbY + 21.0, tbY + 29.0, tbY + 37.0, tbY + tbH};
      pen (ink, 0.25);
      for (int r = 1; r < 5; ++r) {
         p.drawLine (QPointF (u (tbX), u (rows[r])), QPointF (u (tbX + tbW), u (rows[r])));
      }
      p.drawLine (QPointF (u (tbX + 59.0), u (rows[1])), QPointF (u (tbX + 59.0), u (rows[5])));
      auto field = [&] (double x, double y, double fw, const QString &label, const QString &value) {
         font (5.5);
         p.setPen (thin);
         text (x + 1.5, y + 0.6, fw - 3.0, 2.8, label, Qt::AlignLeft | Qt::AlignTop);
         font (8, true);
         p.setPen (ink);
         text (x + 1.5, y + 3.0, fw - 3.0, 4.8, QFontMetricsF (p.font ()).elidedText (value, Qt::ElideRight, u (fw - 3.0)), Qt::AlignLeft | Qt::AlignVCenter);
      };
      font (5.5);
      p.setPen (thin);
      text (tbX + 1.5, tbY + 0.6, tbW - 3.0, 2.8, T ("Part"), Qt::AlignLeft | Qt::AlignTop);
      font (13, true);
      p.setPen (ink);
      text (tbX + 1.5, tbY + 3.5, tbW - 3.0, 8.5,
            QFontMetricsF (p.font ()).elidedText (QString::fromStdString (part.id), Qt::ElideRight, u (tbW - 3.0)), Qt::AlignLeft | Qt::AlignVCenter);
      field (tbX, rows[1], 59.0, T ("Material"), in.material);
      field (tbX + 59.0, rows[1], tbW - 59.0, T ("Thickness · quantity"), T ("%1 mm · %2 pcs").arg (num (in.thickness, 2)).arg (std::max (1, part.copies)));
      field (tbX, rows[2], 59.0, T ("Order · customer"), QStringList ({in.order, in.customer}).filter (QRegularExpression (QStringLiteral (".+"))).join (QStringLiteral (" · ")));
      field (tbX + 59.0, rows[2], tbW - 59.0, T ("Weight · cut length"), T ("%1 kg · %2 mm").arg (num (grams / 1000.0, 3), num (cutLength, 0)));
      field (tbX, rows[3], 59.0, T ("Job"), in.job + (in.batch.isEmpty () ? QString () : T (" · heat %1").arg (in.batch)));
      field (tbX + 59.0, rows[3], tbW - 59.0, T ("Size · area"), T ("%1 × %2 mm · %3 cm²").arg (num (w, 1), num (h, 1), num (area / 100.0, 1)));
      field (tbX, rows[4], 59.0, T ("Date · drawn by"), date + QStringLiteral (" · Nestalis"));
      field (tbX + 59.0, rows[4], tbW - 59.0, T ("Scale · sheet"), QStringLiteral ("%1 · %2/%3").arg (scaleText (scale)).arg (page + 1).arg (pages));
   }
   p.end ();
   return true;
}

} // namespace PartDrawings
