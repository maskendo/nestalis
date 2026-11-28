#include "Ribbon.hpp"
#include <QTimer>

#include "Theme.hpp"

#include <QAction>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QStyle>
#include <QToolButton>
#include <QVBoxLayout>

namespace
{
const char *kIcon = "ribbonIcon";

QString tipFor (QAction *action)
{
   QString tip = action->toolTip ();
   const QString keys = action->shortcut ().toString (QKeySequence::NativeText);
   if (!keys.isEmpty () && !tip.contains (keys)) {
      tip += QStringLiteral (" (%1)").arg (keys);
   }
   return tip;
}
} // namespace

Ribbon::Ribbon (QWidget *parent)
   : QWidget (parent)
{
   setObjectName (QStringLiteral ("ribbon"));
   setAttribute (Qt::WA_StyledBackground, true);
   row_ = new QHBoxLayout (this);
   row_->setContentsMargins (10, 6, 10, 4);
   row_->setSpacing (0);
}

void Ribbon::setIcon (QAction *action, const QString &name)
{
   action->setProperty (kIcon, name);
   action->setIcon (Theme::icon (name));
}

void Ribbon::beginGroup (const QString &caption)
{
   closeGroup ();
   if (row_->count () > 0) {
      auto *sep = new QFrame;
      sep->setObjectName (QStringLiteral ("ribbonSep"));
      sep->setFixedWidth (1);
      row_->addSpacing (8);
      row_->addWidget (sep);
      row_->addSpacing (8);
   }
   auto *group = new QWidget;
   auto *v = new QVBoxLayout (group);
   v->setContentsMargins (0, 0, 0, 0);
   v->setSpacing (2);
   groupRow_ = new QHBoxLayout;
   groupRow_->setSpacing (2);
   v->addLayout (groupRow_, 1);
   auto *label = new QLabel (caption);
   label->setObjectName (QStringLiteral ("ribbonCaption"));
   label->setAlignment (Qt::AlignHCenter);
   v->addWidget (label);
   row_->addWidget (group);
}

void Ribbon::closeGroup ()
{
   groupRow_ = nullptr;
}

QToolButton *Ribbon::addLarge (QAction *action)
{
   auto *b = new QToolButton;
   large_.push_back (b);
   b->setObjectName (QStringLiteral ("ribbonLarge"));
   b->setDefaultAction (action);
   b->setToolButtonStyle (Qt::ToolButtonTextUnderIcon);
   b->setIconSize (QSize (24, 24));
   b->setAutoRaise (true);
   b->setMinimumWidth (60);
   b->setCursor (Qt::PointingHandCursor);
   b->setToolTip (tipFor (action));
   groupRow_->addWidget (b);
   return b;
}

QToolButton *Ribbon::addLargeMenu (const QString &text, const QString &icon, const QString &tip, QMenu *menu)
{
   auto *b = new QToolButton;
   b->setObjectName (QStringLiteral ("ribbonLarge"));
   b->setText (text);
   b->setIcon (Theme::icon (icon));
   b->setToolButtonStyle (Qt::ToolButtonTextUnderIcon);
   b->setIconSize (QSize (24, 24));
   b->setAutoRaise (true);
   b->setMinimumWidth (60);
   b->setMenu (menu);
   b->setPopupMode (QToolButton::InstantPopup);
   b->setToolTip (tip);
   large_.push_back (b);
   b->setCursor (Qt::PointingHandCursor);
   menuButtons_.emplace_back (b, icon);
   groupRow_->addWidget (b);
   return b;
}

QToolButton *Ribbon::addAccent (QAction *action)
{
   auto *b = new QToolButton;
   b->setObjectName (QStringLiteral ("ribbonAccent"));
   b->setToolButtonStyle (Qt::ToolButtonTextUnderIcon);
   b->setIconSize (QSize (24, 24));
   b->setMinimumWidth (68);
   b->setCursor (Qt::PointingHandCursor);
   connect (b, &QToolButton::clicked, action, &QAction::trigger);
   connect (action, &QAction::changed, b, [this, b, action] { syncAccent (b, action); });
   accents_.emplace_back (b, action);
   syncAccent (b, action);
   groupRow_->addWidget (b);
   return b;
}

void Ribbon::syncAccent (QToolButton *b, QAction *action)
{
   b->setText (action->iconText ());
   b->setEnabled (action->isEnabled ());
   b->setToolTip (tipFor (action));
   b->setIcon (Theme::icon (action->property (kIcon).toString (), Qt::white));
   const bool busy = action->property ("busy").toBool ();
   if (b->property ("busy").toBool () != busy) {
      b->setProperty ("busy", busy); // the style sheet turns it red while running
      b->style ()->unpolish (b);
      b->style ()->polish (b);
   }
}

void Ribbon::addSmall (std::initializer_list<QAction *> actions)
{
   auto *column = new QVBoxLayout;
   column->setSpacing (0);
   for (QAction *a : actions) {
      auto *b = new QToolButton;
      b->setObjectName (QStringLiteral ("ribbonSmall"));
      b->setDefaultAction (a);
      b->setToolButtonStyle (compact_ ? Qt::ToolButtonIconOnly : Qt::ToolButtonTextBesideIcon);
      b->setIconSize (QSize (16, 16));
      b->setAutoRaise (true);
      b->setCursor (Qt::PointingHandCursor);
      b->setToolTip (tipFor (a));
      b->setSizePolicy (QSizePolicy::Preferred, QSizePolicy::Fixed);
      column->addWidget (b);
      small_.push_back (b);
   }
   column->addStretch (1);
   groupRow_->addLayout (column);
}

void Ribbon::addStretch ()
{
   closeGroup ();
   row_->addStretch (1);
}

void Ribbon::refreshIcons ()
{
   for (QToolButton *b : findChildren<QToolButton *> ()) {
      if (QAction *a = b->defaultAction ()) {
         const QString name = a->property (kIcon).toString ();
         if (!name.isEmpty ()) {
            a->setIcon (Theme::icon (name));
         }
      }
   }
   for (const auto &m : menuButtons_) {
      m.first->setIcon (Theme::icon (m.second));
   }
   for (const auto &a : accents_) {
      syncAccent (a.first, a.second);
   }
}

void Ribbon::setCompact (bool compact)
{
   if (compact == compact_) {
      return;
   }
   compact_ = compact;
   for (QToolButton *b : small_) {
      b->setToolButtonStyle (compact ? Qt::ToolButtonIconOnly : Qt::ToolButtonTextBesideIcon);
   }
}

void Ribbon::setTight (bool tight)
{
   if (tight == tight_) {
      return;
   }
   tight_ = tight;
   // Still too narrow with the small buttons as icons: the big ones lose their text too, rather
   // than showing it cut ("Ex…ar"). The tooltip still says what each one does.
   for (QToolButton *b : large_) {
      b->setToolButtonStyle (tight ? Qt::ToolButtonIconOnly : Qt::ToolButtonTextUnderIcon);
      b->setMinimumWidth (tight ? 40 : 60);
   }
}

void Ribbon::resizeEvent (QResizeEvent *event)
{
   QWidget::resizeEvent (event);
   if (!compact_) {
      fullWidth_ = std::max (fullWidth_, sizeHint ().width ());
   }
   setCompact (width () < fullWidth_);
   // The buttons' new sizes reach the layout through the event loop: measure after that.
   QTimer::singleShot (0, this, [this] {
      if (!compact_) {
         setTight (false);
         return;
      }
      if (!tight_) {
         compactWidth_ = sizeHint ().width ();
      }
      setTight (width () < compactWidth_);
   });
}
