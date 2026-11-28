#include "TimeChart.hpp"
#include "I18n.hpp"
#include "Theme.hpp"

#include <QLocale>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QToolTip>

#include <algorithm>
#include <cmath>

using namespace nestalis;

namespace
{
QString T (const char *text)
{
   return I18n::text (text); // in the language of the interface
}

QString clock (double seconds)
{
   const long s = std::lround (seconds);
   return s >= 3600 ? T ("%1 h %2 min").arg (s / 3600).arg ((s % 3600) / 60, 2, 10, QLatin1Char ('0'))
                    : T ("%1:%2").arg (s / 60).arg (s % 60, 2, 10, QLatin1Char ('0'));
}

constexpr int kRow = 16, kGap = 5, kLegend = 22, kLabel = 26, kValue = 48;
} // namespace

TimeChart::TimeChart (QWidget *parent) : QWidget (parent)
{
   setMouseTracking (true);
   setSizePolicy (QSizePolicy::Preferred, QSizePolicy::Fixed);
   setCursor (Qt::PointingHandCursor);
}

TimeChart::Split TimeChart::split (const CutSheetPlan &plan)
{
   Split s;
   for (const CutStep &step : plan.steps) {
      const double d = step.t1 - step.t0;
      switch (step.kind) {
         case CutStep::Cut:
            s.cut += d;
            break;
         case CutStep::Pierce:
            s.pierce += d;
            break;
         case CutStep::Bridge:
         case CutStep::Rapid:
            s.travel += d;
            break;
         default:
            s.mark += d; // marking
            break;
      }
   }
   return s;
}

void TimeChart::setPlans (const std::vector<CutSheetPlan> &plans)
{
   splits_.clear ();
   for (const CutSheetPlan &p : plans) {
      splits_.push_back (split (p));
   }
   hover_ = -1;
   updateGeometry ();
   update ();
}

QSize TimeChart::sizeHint () const
{
   const int rows = std::max<int> (1, static_cast<int> (splits_.size ()));
   return QSize (260, kLegend + rows * (kRow + kGap) + 2);
}

QSize TimeChart::minimumSizeHint () const
{
   return QSize (160, sizeHint ().height ());
}

QRectF TimeChart::barRect (int sheet) const
{
   double longest = 1e-9;
   for (const Split &s : splits_) {
      longest = std::max (longest, s.total ());
   }
   const double full = width () - kLabel - kValue - 4;
   const double w = full * splits_[static_cast<size_t> (sheet)].total () / longest;
   return QRectF (kLabel, kLegend + sheet * (kRow + kGap), std::max (2.0, w), kRow);
}

int TimeChart::barAt (const QPoint &pos) const
{
   for (int s = 0; s < static_cast<int> (splits_.size ()); ++s) {
      const QRectF row (0, kLegend + s * (kRow + kGap) - kGap / 2.0, width (), kRow + kGap);
      if (row.contains (pos)) {
         return s;
      }
   }
   return -1;
}

void TimeChart::paintEvent (QPaintEvent *)
{
   const Theme::Palette &c = Theme::colors ();
   QPainter p (this);
   p.setRenderHint (QPainter::Antialiasing);
   QFont small = font ();
   small.setPointSizeF (std::max (7.0, small.pointSizeF () * 0.85));
   p.setFont (small);
   const QColor colors[] = {c.accent, c.warning, c.success, c.muted};
   const QString names[] = {T ("cut"), T ("pierce"), T ("engraving"), T ("travel")};
   // Legend; marking only when there is some.
   bool anyMark = false;
   for (const Split &s : splits_) {
      anyMark |= s.mark > 0.0;
   }
   double x = 0;
   for (int k = 0; k < 4; ++k) {
      if (k == 2 && !anyMark) {
         continue;
      }
      p.setPen (Qt::NoPen);
      p.setBrush (colors[k]);
      p.drawRoundedRect (QRectF (x, 5, 9, 9), 2, 2);
      p.setPen (c.muted);
      const QRectF r (x + 13, 0, 200, 19);
      p.drawText (r, Qt::AlignLeft | Qt::AlignVCenter, names[k]);
      x += 13 + p.fontMetrics ().horizontalAdvance (names[k]) + 12;
   }
   for (int s = 0; s < static_cast<int> (splits_.size ()); ++s) {
      const Split &sp = splits_[static_cast<size_t> (s)];
      const QRectF bar = barRect (s);
      p.setPen (s == hover_ ? c.text : c.muted);
      p.drawText (QRectF (0, bar.top (), kLabel - 6, kRow), Qt::AlignRight | Qt::AlignVCenter, QString::number (s + 1));
      // Track, then the parts of the bar.
      p.setPen (Qt::NoPen);
      p.setBrush (c.card.darker (Theme::isDark () ? 80 : 104));
      const double total = std::max (1e-9, sp.total ());
      double left = bar.left ();
      const double parts[] = {sp.cut, sp.pierce, sp.mark, sp.travel};
      QPainterPath clip;
      clip.addRoundedRect (bar, 4, 4);
      p.save ();
      p.setClipPath (clip);
      for (int k = 0; k < 4; ++k) {
         const double w = bar.width () * parts[k] / total;
         if (w <= 0.0) {
            continue;
         }
         QColor col = colors[k];
         if (s != hover_ && hover_ >= 0) {
            col.setAlpha (150);
         }
         p.fillRect (QRectF (left, bar.top (), w, bar.height ()), col);
         left += w;
      }
      p.restore ();
      p.setPen (s == hover_ ? c.text : c.muted);
      p.drawText (QRectF (bar.right () + 6, bar.top (), kValue + 40, kRow), Qt::AlignLeft | Qt::AlignVCenter, clock (sp.total ()));
   }
}

void TimeChart::mouseMoveEvent (QMouseEvent *event)
{
   const int bar = barAt (event->pos ());
   if (bar != hover_) {
      hover_ = bar;
      update ();
   }
   if (bar < 0) {
      QToolTip::hideText ();
      return;
   }
   const Split &s = splits_[static_cast<size_t> (bar)];
   const double total = std::max (1e-9, s.total ());
   auto line = [&] (const QString &name, double v) {
      return T ("%1: %2 (%3 %)").arg (name, clock (v)).arg (std::lround (100.0 * v / total));
   };
   QStringList lines {T ("<b>Sheet %1</b> · %2").arg (bar + 1).arg (clock (s.total ())), line (T ("Cut"), s.cut), line (T ("Pierce"), s.pierce)};
   if (s.mark > 0.0) {
      lines << line (T ("Engraving"), s.mark);
   }
   lines << line (T ("Empty"), s.travel) << T ("<i>Click: show this sheet</i>");
   QToolTip::showText (event->globalPos (), lines.join (QStringLiteral ("<br>")), this);
}

void TimeChart::mousePressEvent (QMouseEvent *event)
{
   const int bar = barAt (event->pos ());
   if (bar >= 0 && event->button () == Qt::LeftButton) {
      emit sheetClicked (bar);
   }
}

void TimeChart::leaveEvent (QEvent *)
{
   hover_ = -1;
   update ();
}
