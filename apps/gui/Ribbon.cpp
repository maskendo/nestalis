#include "Ribbon.hpp"
#include <QTimer>

#include "Theme.hpp"

#include <QAction>
#include <QFontMetrics>

#include <algorithm>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QSettings>
#include <QStyle>
#include <QTabBar>
#include <QTabWidget>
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

// The chosen tab is written in semibold (see the style sheet), but Qt measures every tab with
// the normal font: a long word ("Placement", "Platzierung") was cut when its tab was chosen,
// above all on Windows and with screen scaling. Each tab is measured as wide as it is in bold.
class TabBar : public QTabBar
{
public:
   QSize tabSizeHint (int index) const override
   {
      QSize size = QTabBar::tabSizeHint (index);
      QFont bold = font ();
      bold.setWeight (QFont::DemiBold);
      const QString text = tabText (index);
      const int extra = QFontMetrics (bold).horizontalAdvance (text) - fontMetrics ().horizontalAdvance (text);
      size.rwidth () += std::max (0, extra) + 4; // and a little room for rounding at 125 % or 150 %
      return size;
   }
};

class TabWidget : public QTabWidget
{
public:
   TabWidget () { setTabBar (new TabBar); }
};
} // namespace

Ribbon::Ribbon (QWidget *parent)
   : QWidget (parent)
{
   setObjectName (QStringLiteral ("ribbon"));
   setAttribute (Qt::WA_StyledBackground, true);
   auto *v = new QVBoxLayout (this);
   v->setContentsMargins (0, 0, 0, 0);
   v->setSpacing (0);
   tabs_ = new TabWidget;
   tabs_->setObjectName (QStringLiteral ("ribbonTabs"));
   tabs_->setDocumentMode (true);
   tabs_->tabBar ()->setDrawBase (false);
   tabs_->tabBar ()->setExpanding (false);
   tabs_->tabBar ()->setCursor (Qt::PointingHandCursor);
   auto *corner = new QWidget;
   corner_ = new QHBoxLayout (corner);
   corner_->setContentsMargins (0, 0, 8, 0);
   corner_->setSpacing (2);
   tabs_->setCornerWidget (corner, Qt::TopRightCorner);
   v->addWidget (tabs_);
   connect (tabs_, &QTabWidget::currentChanged, this, [this] (int index) {
      QSettings ().setValue (QStringLiteral ("ribbon/tab"), index);
      fit ();
   });
}

void Ribbon::beginTab (const QString &caption, const QString &tip)
{
   closeGroup ();
   auto *page = new QWidget;
   page->setObjectName (QStringLiteral ("ribbonPage"));
   row_ = new QHBoxLayout (page);
   row_->setContentsMargins (10, 3, 10, 3);
   row_->setSpacing (0);
   row_->addStretch (1); // the groups packed at the left; they go before it
   const int index = tabs_->addTab (page, caption);
   tabs_->setTabToolTip (index, tip);
   // The tab used last, as it was left.
   const int last = QSettings ().value (QStringLiteral ("ribbon/tab"), 0).toInt ();
   if (index == last) {
      QSignalBlocker block (tabs_);
      tabs_->setCurrentIndex (index);
   }
}

void Ribbon::addCorner (std::initializer_list<QAction *> actions)
{
   for (QAction *a : actions) {
      auto *b = new QToolButton;
      b->setObjectName (QStringLiteral ("ribbonCorner"));
      b->setDefaultAction (a);
      b->setToolButtonStyle (Qt::ToolButtonIconOnly);
      b->setIconSize (QSize (16, 16));
      b->setAutoRaise (true);
      b->setCursor (Qt::PointingHandCursor);
      b->setToolTip (tipFor (a));
      corner_->addWidget (b);
   }
}

int Ribbon::tabCount () const
{
   return tabs_->count ();
}

int Ribbon::currentTab () const
{
   return tabs_->currentIndex ();
}

void Ribbon::setCurrentTab (int index)
{
   tabs_->setCurrentIndex (index);
}

QString Ribbon::tabText (int index) const
{
   return tabs_->tabText (index);
}

void Ribbon::setIcon (QAction *action, const QString &name)
{
   action->setProperty (kIcon, name);
   action->setIcon (Theme::icon (name));
}

void Ribbon::beginGroup (const QString &caption)
{
   closeGroup ();
   if (row_->count () > 1) {
      auto *sep = new QFrame;
      sep->setObjectName (QStringLiteral ("ribbonSep"));
      sep->setFixedWidth (1);
      row_->insertSpacing (row_->count () - 1, 10);
      row_->insertWidget (row_->count () - 1, sep);
      row_->insertSpacing (row_->count () - 1, 10);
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
   row_->insertWidget (row_->count () - 1, group);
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

void Ribbon::fit ()
{
   QWidget *page = tabs_->currentWidget ();
   if (!page || !isVisible ()) {
      return;
   }
   const int room = tabs_->width ();
   auto need = [page] {
      page->layout ()->invalidate ();
      return page->layout ()->sizeHint ().width ();
   };
   setTight (false);
   setCompact (false);
   if (need () <= room) {
      return;
   }
   setCompact (true);
   if (need () <= room) {
      return;
   }
   setTight (true);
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
   fit ();
}

void Ribbon::showEvent (QShowEvent *event)
{
   QWidget::showEvent (event);
   QTimer::singleShot (0, this, [this] { fit (); });
}
