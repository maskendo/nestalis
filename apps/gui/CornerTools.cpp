#include "CornerTools.hpp"
#include "I18n.hpp"
#include "Theme.hpp"

#include <QEvent>
#include <QHBoxLayout>
#include <QToolButton>
#include <QVariant>
#include <QWidget>

namespace
{
QString T (const char *text)
{
   return I18n::text (text);
}
} // namespace

CornerTools::CornerTools (QWidget *host) : QObject (host), host_ (host)
{
   box_ = new QWidget (host);
   box_->setObjectName (QStringLiteral ("cornerTools"));
   row_ = new QHBoxLayout (box_);
   row_->setContentsMargins (0, 0, 0, 0);
   row_->setSpacing (4);
   host->installEventFilter (this);
   place ();
}

QToolButton *CornerTools::add (const QString &icon, const QString &tip, const QString &name, bool checkable)
{
   auto *b = new QToolButton;
   b->setObjectName (QStringLiteral ("cornerTool"));
   b->setProperty ("cornerName", name);
   b->setAccessibleName (name);
   Theme::setIcon (b, icon);
   b->setIconSize (QSize (16, 16));
   b->setToolTip (tip);
   b->setCheckable (checkable);
   b->setCursor (Qt::PointingHandCursor);
   b->setFocusPolicy (Qt::NoFocus); // the keys stay with the view
   b->setAutoRaise (false);
   row_->addWidget (b);
   place ();
   return b;
}

bool CornerTools::eventFilter (QObject *watched, QEvent *event)
{
   if (watched == host_ && (event->type () == QEvent::Resize || event->type () == QEvent::Show || event->type () == QEvent::LayoutRequest)) {
      place ();
   }
   return QObject::eventFilter (watched, event);
}

void CornerTools::place ()
{
   box_->adjustSize ();
   box_->move (host_->width () - box_->width () - 8, 8);
   box_->raise ();
}

QToolButton *CornerViews::addExpand (CornerTools *tools, const QList<QWidget *> &others)
{
   QToolButton *b = tools->add (QStringLiteral ("expand"), T ("Over the whole window (hides the view beside it)"), QStringLiteral ("expand"), true);
   QObject::connect (b, &QToolButton::toggled, b, [b, others] (bool on) {
      for (QWidget *w : others) {
         if (w) {
            w->setVisible (!on);
         }
      }
      Theme::setIcon (b, on ? QStringLiteral ("collapse") : QStringLiteral ("expand"));
      b->setToolTip (on ? T ("Back beside the other view") : T ("Over the whole window (hides the view beside it)"));
   });
   return b;
}
