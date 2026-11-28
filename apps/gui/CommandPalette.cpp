#include "CommandPalette.hpp"
#include "I18n.hpp"
#include "Theme.hpp"

#include <QAction>
#include <QApplication>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMenuBar>
#include <QPainter>
#include <QRegularExpression>
#include <QSettings>
#include <QStyledItemDelegate>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>

namespace
{
QString T (const char *text)
{
   return I18n::text (text); // in the language of the interface
}

QString clean (QString text)
{
   text.remove (QRegularExpression (QStringLiteral ("&(?!&)")));
   text.replace (QStringLiteral ("&&"), QStringLiteral ("&"));
   text.remove (QChar (0x2026)); // …
   text.remove (QStringLiteral ("..."));
   return text.trimmed ();
}

const char *kRecent = "paleta/recientes";
enum Role { PathRole = Qt::UserRole + 1, ShortcutRole, EnabledRole };

/// One line: icon, command, its menu (muted) and the shortcut on the right.
class Delegate : public QStyledItemDelegate
{
public:
   using QStyledItemDelegate::QStyledItemDelegate;

   QSize sizeHint (const QStyleOptionViewItem &option, const QModelIndex &) const override
   {
      return QSize (option.rect.width (), option.fontMetrics.height () + 16);
   }

   void paint (QPainter *p, const QStyleOptionViewItem &option, const QModelIndex &index) const override
   {
      const Theme::Palette &c = Theme::colors ();
      const bool selected = option.state & QStyle::State_Selected;
      const bool enabled = index.data (EnabledRole).toBool ();
      p->save ();
      p->setRenderHint (QPainter::Antialiasing);
      const QRectF r = QRectF (option.rect).adjusted (6, 1, -6, -1);
      if (selected) {
         p->setPen (Qt::NoPen);
         p->setBrush (c.selection);
         p->drawRoundedRect (r, 6, 6);
      }
      const QColor text = enabled ? c.text : c.disabled;
      const QIcon icon = index.data (Qt::DecorationRole).value<QIcon> ();
      const int iconSize = 18;
      const QRect iconRect (static_cast<int> (r.left ()) + 10, static_cast<int> (r.center ().y ()) - iconSize / 2, iconSize, iconSize);
      if (!icon.isNull ()) {
         icon.paint (p, iconRect, Qt::AlignCenter, enabled ? QIcon::Normal : QIcon::Disabled);
      }
      QFont f = option.font;
      p->setFont (f);
      const QString title = index.data (Qt::DisplayRole).toString ();
      const QString path = index.data (PathRole).toString ();
      const QString shortcut = index.data (ShortcutRole).toString ();
      const QFontMetrics fm (f);
      int x = iconRect.right () + 12;
      const int right = static_cast<int> (r.right ()) - 12;
      const int shortcutWidth = shortcut.isEmpty () ? 0 : fm.horizontalAdvance (shortcut) + 16;
      p->setPen (text);
      const QString shownTitle = fm.elidedText (title, Qt::ElideRight, right - shortcutWidth - x - 80);
      p->drawText (QRect (x, option.rect.top (), right - x, option.rect.height ()), Qt::AlignLeft | Qt::AlignVCenter, shownTitle);
      x += fm.horizontalAdvance (shownTitle) + 10;
      p->setPen (c.muted);
      p->drawText (QRect (x, option.rect.top (), std::max (0, right - shortcutWidth - x), option.rect.height ()), Qt::AlignLeft | Qt::AlignVCenter,
                   fm.elidedText (path, Qt::ElideRight, std::max (0, right - shortcutWidth - x)));
      if (!shortcut.isEmpty ()) {
         // The shortcut in a small key cap.
         const QRectF cap (right - shortcutWidth + 4, r.center ().y () - fm.height () / 2.0 - 2, shortcutWidth - 4, fm.height () + 4);
         p->setPen (QPen (c.border, 1));
         p->setBrush (c.input);
         p->drawRoundedRect (cap, 4, 4);
         p->setPen (c.muted);
         p->drawText (cap, Qt::AlignCenter, shortcut);
      }
      p->restore ();
   }
};
} // namespace

CommandPalette::CommandPalette (QMenuBar *menus, QWidget *parent) : QDialog (parent, Qt::Popup | Qt::FramelessWindowHint)
{
   setObjectName (QStringLiteral ("palette"));
   setAttribute (Qt::WA_TranslucentBackground, false);
   auto *v = new QVBoxLayout (this);
   v->setContentsMargins (1, 1, 1, 1);
   v->setSpacing (0);
   edit_ = new QLineEdit;
   edit_->setObjectName (QStringLiteral ("paletteEdit"));
   edit_->setPlaceholderText (T ("Find a command: save, remnant, measure, simulate…"));
   edit_->setClearButtonEnabled (true);
   edit_->addAction (Theme::icon (QStringLiteral ("search")), QLineEdit::LeadingPosition);
   list_ = new QListWidget;
   list_->setObjectName (QStringLiteral ("paletteList"));
   list_->setItemDelegate (new Delegate (list_));
   list_->setUniformItemSizes (true);
   list_->setHorizontalScrollBarPolicy (Qt::ScrollBarAlwaysOff);
   list_->setFocusPolicy (Qt::NoFocus);
   auto *hint = new QLabel (T ("↑ ↓ to choose  ·  Enter to run  ·  Esc to close"));
   hint->setObjectName (QStringLiteral ("paletteHint"));
   v->addWidget (edit_);
   v->addWidget (list_, 1);
   v->addWidget (hint);
   resize (600, 420);

   for (QAction *top : menus->actions ()) {
      if (top->menu ()) {
         // Fill menus built on demand (recent files) before reading them.
         emit top->menu ()->aboutToShow ();
         collect (top->menu ()->actions (), clean (top->text ()));
      }
   }
   connect (edit_, &QLineEdit::textChanged, this, &CommandPalette::setFilter);
   connect (list_, &QListWidget::itemActivated, this, [this] (QListWidgetItem *item) { runRow (list_->row (item)); });
   connect (list_, &QListWidget::itemClicked, this, [this] (QListWidgetItem *item) { runRow (list_->row (item)); });
   edit_->installEventFilter (this);
   setFilter (QString ());
}

void CommandPalette::collect (const QList<QAction *> &actions, const QString &path)
{
   for (QAction *a : actions) {
      if (a->isSeparator () || !a->isVisible ()) {
         continue;
      }
      if (a->menu ()) {
         emit a->menu ()->aboutToShow ();
         collect (a->menu ()->actions (), path + T (" › ") + clean (a->text ()));
         continue;
      }
      const QString text = clean (a->text ());
      if (text.isEmpty () || text.startsWith (QLatin1Char ('('))) {
         continue;
      }
      if (std::any_of (entries_.begin (), entries_.end (), [a] (const Entry &e) { return e.action == a; })) {
         continue; // in two menus: listed once, under the first
      }
      Entry e;
      e.action = a;
      e.text = text;
      e.path = path;
      e.shortcut = a->shortcut ().toString (QKeySequence::NativeText);
      entries_.push_back (e);
   }
}

QString CommandPalette::fold (const QString &text)
{
   QString out;
   for (const QChar ch : text.normalized (QString::NormalizationForm_D)) {
      if (ch.category () != QChar::Mark_NonSpacing) {
         out += ch.toLower ();
      }
   }
   return out;
}

int CommandPalette::score (const QString &query, const QString &text)
{
   const QString q = fold (query).simplified (), t = fold (text);
   if (q.isEmpty ()) {
      return 0;
   }
   // Whole substring: best, earlier and at a word start is better.
   const int at = t.indexOf (q);
   if (at >= 0) {
      const bool wordStart = at == 0 || !t.at (at - 1).isLetterOrNumber ();
      return 1000 - at + (wordStart ? 200 : 0);
   }
   // Every word of the query somewhere.
   const QStringList words = q.split (QLatin1Char (' '), Qt::SkipEmptyParts);
   if (words.size () > 1 && std::all_of (words.begin (), words.end (), [&t] (const QString &w) { return t.contains (w); })) {
      return 700;
   }
   // The letters in order, with gaps: fewer and shorter gaps are better.
   int pos = 0, gaps = 0, last = -1;
   for (const QChar ch : q) {
      if (ch == QLatin1Char (' ')) {
         continue;
      }
      const int found = t.indexOf (ch, pos);
      if (found < 0) {
         return -1;
      }
      if (last >= 0 && found != last + 1) {
         gaps += found - last;
      }
      last = found;
      pos = found + 1;
   }
   return std::max (1, 500 - 8 * gaps);
}

void CommandPalette::setFilter (const QString &text)
{
   if (edit_->text () != text) {
      const QSignalBlocker block (edit_);
      edit_->setText (text);
   }
   struct Hit {
      int entry;
      int score;
   };
   std::vector<Hit> hits;
   const QStringList recent = QSettings ().value (QLatin1String (kRecent)).toStringList ();
   for (size_t i = 0; i < entries_.size (); ++i) {
      const Entry &e = entries_[i];
      int s = 0;
      if (!text.trimmed ().isEmpty ()) {
         s = std::max (score (text, e.text), score (text, e.path + QLatin1Char (' ') + e.text) - 300);
         if (s < 0) {
            continue;
         }
      }
      const int r = static_cast<int> (recent.indexOf (e.text));
      if (r >= 0) {
         s += 60 - r * 5; // used lately: a little higher
      }
      if (!e.action->isEnabled ()) {
         s -= 150; // what cannot be used now goes down
      }
      hits.push_back (Hit {static_cast<int> (i), s});
   }
   std::stable_sort (hits.begin (), hits.end (), [] (const Hit &a, const Hit &b) { return a.score > b.score; });
   list_->clear ();
   shown_.clear ();
   for (const Hit &h : hits) {
      const Entry &e = entries_[static_cast<size_t> (h.entry)];
      QIcon icon = e.action->icon ();
      const QString named = e.action->property ("ribbonIcon").toString ();
      if (!named.isEmpty ()) {
         icon = Theme::icon (named);
      }
      auto *item = new QListWidgetItem (icon, e.text);
      item->setData (PathRole, e.path);
      item->setData (ShortcutRole, e.shortcut);
      item->setData (EnabledRole, e.action->isEnabled ());
      item->setToolTip (e.action->toolTip ());
      list_->addItem (item);
      shown_.push_back (h.entry);
   }
   if (list_->count () > 0) {
      list_->setCurrentRow (0);
   }
}

QStringList CommandPalette::shownCommands () const
{
   QStringList out;
   for (int i : shown_) {
      out << entries_[static_cast<size_t> (i)].text;
   }
   return out;
}

void CommandPalette::remember (const QString &text)
{
   QSettings settings;
   QStringList recent = settings.value (QLatin1String (kRecent)).toStringList ();
   recent.removeAll (text);
   recent.prepend (text);
   while (recent.size () > 8) {
      recent.removeLast ();
   }
   settings.setValue (QLatin1String (kRecent), recent);
}

bool CommandPalette::runRow (int row)
{
   if (row < 0 || row >= static_cast<int> (shown_.size ())) {
      return false;
   }
   const Entry &e = entries_[static_cast<size_t> (shown_[static_cast<size_t> (row)])];
   if (!e.action->isEnabled ()) {
      return false;
   }
   remember (e.text);
   QAction *action = e.action;
   accept ();
   // After the palette is gone, so a dialog opened by the command is not nested in it.
   QTimer::singleShot (0, action, &QAction::trigger);
   return true;
}

bool CommandPalette::eventFilter (QObject *watched, QEvent *event)
{
   if (watched == edit_ && event->type () == QEvent::KeyPress) {
      auto *key = static_cast<QKeyEvent *> (event);
      const int n = list_->count ();
      switch (key->key ()) {
         case Qt::Key_Down:
            list_->setCurrentRow (n ? (list_->currentRow () + 1) % n : -1);
            return true;
         case Qt::Key_Up:
            list_->setCurrentRow (n ? (list_->currentRow () + n - 1) % n : -1);
            return true;
         case Qt::Key_PageDown:
            list_->setCurrentRow (std::min (n - 1, list_->currentRow () + 8));
            return true;
         case Qt::Key_PageUp:
            list_->setCurrentRow (std::max (0, list_->currentRow () - 8));
            return true;
         case Qt::Key_Return:
         case Qt::Key_Enter:
            runRow (list_->currentRow ());
            return true;
         case Qt::Key_Escape:
            reject ();
            return true;
         default:
            break;
      }
   }
   return QDialog::eventFilter (watched, event);
}

void CommandPalette::showEvent (QShowEvent *event)
{
   QDialog::showEvent (event);
   if (QWidget *w = parentWidget ()) {
      const QRect g = w->geometry ();
      move (g.center ().x () - width () / 2, g.top () + std::min (140, g.height () / 6));
   }
   edit_->setFocus ();
}
