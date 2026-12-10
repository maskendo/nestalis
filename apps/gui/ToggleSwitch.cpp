#include "ToggleSwitch.hpp"

#include "Theme.hpp"

#include <QEvent>
#include <QPainter>

namespace
{
const int kTrackW = 34;
const int kTrackH = 18;
const int kGap = 8;
} // namespace

ToggleSwitch::ToggleSwitch (const QString &text, QWidget *parent)
   : QAbstractButton (parent)
{
   setText (text);
   setCheckable (true);
   setCursor (Qt::PointingHandCursor);
   setFocusPolicy (Qt::StrongFocus);
   setSizePolicy (QSizePolicy::Fixed, QSizePolicy::Fixed);
}

QSize ToggleSwitch::sizeHint () const
{
   const QFontMetrics fm (font ());
   return QSize (kTrackW + kGap + fm.horizontalAdvance (text ()) + 2, qMax (kTrackH + 6, fm.height () + 6));
}

#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
void ToggleSwitch::enterEvent (QEnterEvent *event)
#else
void ToggleSwitch::enterEvent (QEvent *event)
#endif
{
   hovered_ = true;
   update ();
   QAbstractButton::enterEvent (event);
}

void ToggleSwitch::leaveEvent (QEvent *event)
{
   hovered_ = false;
   update ();
   QAbstractButton::leaveEvent (event);
}

void ToggleSwitch::paintEvent (QPaintEvent *)
{
   const Theme::Palette &c = Theme::colors ();
   QPainter p (this);
   p.setRenderHint (QPainter::Antialiasing, true);

   const QRectF track (0.5, (height () - kTrackH) / 2.0 + 0.5, kTrackW - 1, kTrackH - 1);
   QColor fill = isChecked () ? (hovered_ ? c.accentHover : c.accent) : (hovered_ ? c.buttonHover : c.input);
   if (!isEnabled ()) {
      fill = c.buttonDisabled;
   }
   p.setPen (QPen (isChecked () ? fill : c.borderStrong, 1.0));
   p.setBrush (fill);
   p.drawRoundedRect (track, kTrackH / 2.0, kTrackH / 2.0);

   const double knob = kTrackH - 6.0;
   const double x = isChecked () ? track.right () - 3.0 - knob : track.left () + 3.0;
   p.setPen (Qt::NoPen);
   p.setBrush (isChecked () ? QColor (Qt::white) : (isEnabled () ? c.muted : c.disabled));
   p.drawEllipse (QRectF (x, track.top () + 3.0, knob, knob));

   if (hasFocus ()) {
      p.setPen (QPen (c.accent, 1.0));
      p.setBrush (Qt::NoBrush);
      p.drawRoundedRect (track.adjusted (-2, -2, 2, 2), kTrackH / 2.0 + 2, kTrackH / 2.0 + 2);
   }

   p.setPen (isEnabled () ? c.text : c.disabled);
   p.drawText (QRectF (kTrackW + kGap, 0, width () - kTrackW - kGap, height ()), Qt::AlignVCenter | Qt::AlignLeft, text ());
}
