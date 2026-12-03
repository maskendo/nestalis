#include "BendSheet.hpp"
#include "I18n.hpp"
#include "PartInfo.hpp"
#include "View3D.hpp"

#include "nestalis/Config.hpp"
#include "nestalis/Geometry.hpp"
#include "nestalis/SheetMetal.hpp"

#include <QDate>
#include <QFontMetrics>
#include <QLocale>
#include <QPageLayout>
#include <QPageSize>
#include <QPainter>
#include <QPainterPath>
#include <QPdfWriter>

#include <algorithm>
#include <cmath>

using namespace nestalis;

namespace
{
QString T (const char *text)
{
   return I18n::text (text);
}

QString num (double v, int decimals)
{
   return QLocale ().toString (v, 'f', decimals);
}

const double kScale = static_cast<double> (Config::SCALE);
} // namespace

namespace BendSheet
{

int pages (const Input &input)
{
   return static_cast<int> (std::count_if (input.parts.begin (), input.parts.end (),
                                           [] (const Entry &e) { return !foldingLines (e.part).empty (); }));
}

bool writePdf (const QString &path, const Input &in)
{
   const int total = pages (in);
   if (total == 0) {
      return false;
   }
   QPdfWriter pdf (path);
   pdf.setPageLayout (QPageLayout (QPageSize (QPageSize::A4), QPageLayout::Landscape, QMarginsF (0, 0, 0, 0)));
   pdf.setResolution (300);
   pdf.setTitle (T ("Bending sheet · %1").arg (in.job));
   pdf.setCreator (T ("Nestalis"));
   QPainter p;
   if (!p.begin (&pdf)) {
      return false;
   }
   p.setRenderHint (QPainter::Antialiasing);
   const double dpmm = 300.0 / 25.4;
   auto u = [&] (double mm) { return mm * dpmm; };
   const double pageW = 297.0, pageH = 210.0, left = 14.0, right = pageW - 14.0, width = right - left;
   const QColor ink (24, 28, 36), muted (110, 118, 130), rule (220, 224, 230), accent (99, 102, 241), red (220, 60, 60),
         orange (214, 128, 20), fill (232, 236, 246);
   auto font = [&] (double pt, bool bold = false) {
      QFont f (QStringLiteral ("Helvetica"));
      f.setPointSizeF (pt);
      f.setBold (bold);
      p.setFont (f);
   };
   auto text = [&] (double x, double y, double w, double h, const QString &s, int align = Qt::AlignLeft | Qt::AlignVCenter) {
      p.drawText (QRectF (u (x), u (y), u (w), u (h)), align, s);
   };
   auto hline = [&] (double x0, double x1, double y) {
      p.setPen (QPen (rule, u (0.25)));
      p.drawLine (QPointF (u (x0), u (y)), QPointF (u (x1), u (y)));
   };

   const QString date = QLocale ().toString (QDate::currentDate (), QLocale::ShortFormat);
   const BendSettings bend = in.press.bend (in.thickness);
   const double v = in.press.press.vFor (in.thickness);
   BendCheckParams check;
   check.bend = bend;
   check.press = in.press.check ? &in.press.press : nullptr;

   // The 3D pictures come from a view drawn off screen, on white.
   View3D view;
   view.setPaper (true);

   int page = 0;
   for (const Entry &e : in.parts) {
      const std::vector<BendStep> steps = bendSteps (e.part, bend, in.press.press);
      if (steps.empty ()) {
         continue;
      }
      if (page++ > 0) {
         pdf.newPage ();
      }
      // ---- header
      p.fillRect (QRectF (0, 0, u (pageW), u (4)), accent);
      font (16, true);
      p.setPen (ink);
      text (left, 8, width * 0.62, 9, QFontMetrics (p.font ()).elidedText (QString::fromStdString (e.part.id), Qt::ElideRight, static_cast<int> (u (width * 0.62))));
      font (9);
      p.setPen (muted);
      QStringList who {T ("Bending sheet"), in.job};
      if (!in.order.isEmpty ()) {
         who << T ("WO %1").arg (in.order);
      }
      if (!in.customer.isEmpty ()) {
         who << in.customer;
      }
      who << date;
      text (left, 8, width, 9, who.join (QStringLiteral (" · ")), Qt::AlignRight | Qt::AlignVCenter);
      font (9.5);
      p.setPen (ink);
      text (left, 17.5, width, 6,
            T ("Quantity %1 · %2 · V %3 mm · inside radius %4 mm · K %5 · bends a piece: %6")
                  .arg (e.quantity)
                  .arg (in.material, num (v, 1), num (bend.radius (), 1), num (bend.kFactor, 2))
                  .arg (steps.size ()));
      if (in.press.press.secondsPerBend > 0.0 || in.press.press.setupMinutes > 0.0) {
         // How long it will take: the set-up and every bend of every piece.
         const double seconds = bendingSeconds (1, static_cast<int> (steps.size ()) * e.quantity, in.press.press);
         font (9.5);
         p.setPen (muted);
         text (left, 17.5, width, 6, T ("About %1 min at the press brake (set-up %2 min, %3 s a bend)")
                                          .arg (num (seconds / 60.0, 0), num (in.press.press.setupMinutes, 0), num (in.press.press.secondsPerBend, 0)),
               Qt::AlignRight | Qt::AlignVCenter);
      }
      hline (left, right, 25);

      // ---- the flat pattern, its bend lines numbered
      const QRectF flatBox (u (left), u (29), u (138), u (96));
      const QRectF solidBox (u (left + 143), u (29), u (width - 143), u (96));
      p.setPen (QPen (rule, u (0.3)));
      p.setBrush (Qt::NoBrush);
      p.drawRoundedRect (flatBox, u (2), u (2));
      p.drawRoundedRect (solidBox, u (2), u (2));
      font (8);
      p.setPen (muted);
      text (left + 3, 30, 60, 5, T ("Flat pattern (as drawn, face up)"));
      text (left + 146, 30, 60, 5, T ("Folded"));
      const Box b = Geometry::boundingBox (e.part.shape.outer);
      const double bw = (b.max_x - b.min_x) / kScale, bh = (b.max_y - b.min_y) / kScale;
      if (bw > 0.0 && bh > 0.0) {
         const QRectF area = flatBox.adjusted (u (14), u (12), u (-14), u (-10));
         const double s = std::min (area.width () / bw, area.height () / bh);
         const QPointF origin (area.center ().x () - bw * s / 2.0, area.center ().y () - bh * s / 2.0);
         auto screen = [&] (const Point &q) { return origin + QPointF ((q.x - b.min_x) / kScale * s, (q.y - b.min_y) / kScale * s); };
         QPainterPath path;
         auto addRing = [&] (const Ring &r) {
            QPolygonF poly;
            for (const Point &q : r) {
               poly << screen (q);
            }
            path.addPolygon (poly);
            path.closeSubpath ();
         };
         addRing (e.part.shape.outer);
         for (const Ring &h : e.part.shape.holes) {
            addRing (h);
         }
         path.setFillRule (Qt::OddEvenFill);
         p.setPen (QPen (ink, u (0.3)));
         p.setBrush (fill);
         p.drawPath (path);
         for (const BendStep &st : steps) {
            const Ring &m = e.part.marks[static_cast<size_t> (st.line)];
            const QPointF a = screen (m.front ()), c = screen (m.back ());
            p.setPen (QPen (st.angle > 0.0 ? accent : orange, u (0.35), Qt::DashLine));
            p.drawLine (a, c);
            // The number in a ring past the line's start, the angle past its end.
            QPointF d = c - a;
            const double len = std::max (1e-9, std::hypot (d.x (), d.y ()));
            d /= len;
            const QPointF at = a - d * u (4.2);
            p.setPen (Qt::NoPen);
            p.setBrush (st.angle > 0.0 ? accent : orange);
            p.drawEllipse (at, u (2.6), u (2.6));
            font (7.5, true);
            p.setPen (Qt::white);
            p.drawText (QRectF (at.x () - u (3), at.y () - u (3), u (6), u (6)), Qt::AlignCenter, QString::number (st.order));
            font (7);
            p.setPen (st.angle > 0.0 ? accent : orange);
            const QPointF end = c + d * u (5.5);
            p.drawText (QRectF (end.x () - u (8), end.y () - u (2.5), u (16), u (5)), Qt::AlignCenter,
                        (st.angle > 0.0 ? QStringLiteral ("↑") : QStringLiteral ("↓")) + num (std::fabs (st.angle), 0) + QStringLiteral ("°"));
         }
         font (7);
         p.setPen (muted);
         p.drawText (flatBox.adjusted (u (3), u (1), u (-3), 0), Qt::AlignRight | Qt::AlignTop,
                     T ("%1 × %2 mm · ↑ up (blue), ↓ down (orange)").arg (num (bw, 1), num (bh, 1)));
      }
      // ---- folded, in 3D
      const Solid3D solid = PartInfoDialog::folded (e.part, bend);
      if (!solid.mesh.empty ()) {
         const QRectF pic = solidBox.adjusted (u (3), u (7), u (-3), u (-7));
         const QSize size (static_cast<int> (pic.width () / 3.0), static_cast<int> (pic.height () / 3.0));
         view.resize (size); // the fit is to the view's own size
         view.setMesh (solid.mesh, false);
         view.setPreset (View3D::Preset::Iso);
         view.fit ();
         const QImage image = view.render (size);
         p.drawImage (pic, image);
         const Box3 fb = solid.mesh.bounds ();
         font (7);
         p.setPen (muted);
         p.drawText (solidBox.adjusted (u (3), u (1), u (-3), 0), Qt::AlignRight | Qt::AlignTop,
                     T ("folded %1 × %2 × %3 mm").arg (num (fb.size ().x, 1), num (fb.size ().y, 1), num (fb.size ().z, 1)));
      }

      // ---- the bends, in order
      double y = 130.0;
      const double cols[] = {left, left + 14, left + 34, left + 56, left + 92, left + 126, left + 160, left + 196, left + 228, right - 10};
      const QStringList heads {T ("Order"), T ("Angle"), T ("Direction"), T ("Flange to the gauge"), T ("Other flange"),
                               T ("Backgauge (flat)"), T ("Length"), T ("Force"), T ("Done")};
      font (7.5, true);
      p.setPen (muted);
      for (int c = 0; c < heads.size (); ++c) {
         text (cols[c], y, (c + 1 < 10 ? cols[c + 1] : right) - cols[c] - 1, 5, heads[c]);
      }
      y += 5.5;
      hline (left, right, y);
      const double rowH = std::min (6.5, (pageH - 22.0 - y) / std::max<size_t> (1, steps.size ()));
      for (const BendStep &st : steps) {
         const bool heavy = in.press.check && in.press.press.maxForce > 0.0 && st.force > in.press.press.maxForce;
         const bool longer = in.press.check && in.press.press.length > 0.0 && st.length > in.press.press.length;
         font (9, true);
         p.setPen (st.angle > 0.0 ? accent : orange);
         text (cols[0], y, 12, rowH, QString::number (st.order));
         font (9);
         p.setPen (ink);
         text (cols[1], y, 18, rowH, num (std::fabs (st.angle), 1) + QStringLiteral ("°"));
         text (cols[2], y, 20, rowH, st.angle > 0.0 ? T ("up") : T ("down"));
         p.setPen (st.flange < minFlangeFor (v) - 1e-9 ? orange : ink);
         text (cols[3], y, 34, rowH, num (st.flange, 1) + T (" mm"));
         p.setPen (ink);
         text (cols[4], y, 32, rowH, num (st.otherFlange, 1) + T (" mm"));
         text (cols[5], y, 32, rowH, num (st.backgauge, 1) + T (" mm"));
         p.setPen (longer ? red : ink);
         text (cols[6], y, 34, rowH, num (st.length, 0) + T (" mm"));
         p.setPen (heavy ? red : ink);
         text (cols[7], y, 30, rowH, num (st.force, 1) + T (" t"));
         p.setPen (QPen (ink, u (0.3)));
         p.setBrush (Qt::NoBrush);
         p.drawRect (QRectF (u (cols[8] + 2), u (y + rowH / 2.0 - 1.8), u (3.6), u (3.6)));
         y += rowH;
         hline (left, right, y);
      }
      // ---- what to watch
      std::vector<BendIssue> issues = bendIssues (e.part, check);
      QStringList notes;
      int near = 0, through = 0;
      for (const BendIssue &i : issues) {
         near += i.kind == BendIssue::HoleNearBend;
         through += i.kind == BendIssue::BendThroughHole;
      }
      if (near > 0) {
         notes << T ("holes near a bend may be pulled out of shape: %1").arg (near);
      }
      if (through > 0) {
         notes << T ("holes on a bend line: %1").arg (through);
      }
      if (std::any_of (issues.begin (), issues.end (), [] (const BendIssue &i) { return i.kind == BendIssue::BendsCross; })) {
         notes << T ("bend lines cross: check the drawing");
      }
      font (8);
      p.setPen (notes.isEmpty () ? muted : orange);
      text (left, pageH - 19, width, 5,
            notes.isEmpty () ? T ("The order is a suggestion: shortest flanges first, from the edges in. Backgauge: from the bend line "
                                  "to the edge of the flange against the gauge, on the flat part.")
                             : T ("Watch: %1.").arg (notes.join (QStringLiteral ("; "))));
      // ---- footer
      font (7.5);
      p.setPen (muted);
      text (left, pageH - 10, width, 5, T ("Nestalis · bending sheet"));
      text (left, pageH - 10, width, 5, T ("Page %1 of %2").arg (page).arg (total), Qt::AlignRight | Qt::AlignVCenter);
   }
   p.end ();
   return true;
}

} // namespace BendSheet
