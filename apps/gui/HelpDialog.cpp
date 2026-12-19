#include "HelpDialog.hpp"
#include "I18n.hpp"
#include "Theme.hpp"

#include <QApplication>
#include <QDesktopServices>
#include <QDialogButtonBox>
#include <QKeyEvent>
#include <QFile>
#include <QHash>
#include <QShortcut>
#include <QTextBlock>
#include <QTextCursor>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPointer>
#include <QPushButton>
#include <QRegularExpression>
#include <QSplitter>
#include <QTextBrowser>
#include <QUrl>
#include <QVBoxLayout>

#include <functional>

namespace
{
QString T (const char *text)
{
   return I18n::text (text);
}

std::function<void (const QString &)> &actionHandler ()
{
   static std::function<void (const QString &)> handler;
   return handler;
}

/// Lower case, without accents: "Perforación" and "perforacion" are found alike.
QString plain (const QString &s)
{
   QString out;
   for (const QChar c : s.normalized (QString::NormalizationForm_D)) {
      if (c.category () != QChar::Mark_NonSpacing) {
         out += c.toLower ();
      }
   }
   return out;
}

/// An icon for each topic of the manual.
QString iconOf (const QString &id)
{
   static const QHash<QString, QString> icons = {
      {QStringLiteral ("start"), QStringLiteral ("play")},         {QStringLiteral ("window"), QStringLiteral ("fit")},
      {QStringLiteral ("parts"), QStringLiteral ("parts")},        {QStringLiteral ("sheet"), QStringLiteral ("formats")},
      {QStringLiteral ("nesting"), QStringLiteral ("shape")},      {QStringLiteral ("cutting"), QStringLiteral ("route")},
      {QStringLiteral ("cuttables"), QStringLiteral ("table")},    {QStringLiteral ("posts"), QStringLiteral ("code")},
      {QStringLiteral ("ai"), QStringLiteral ("cube")},            {QStringLiteral ("send"), QStringLiteral ("send")},
      {QStringLiteral ("documents"), QStringLiteral ("doc")},      {QStringLiteral ("shortcuts"), QStringLiteral ("keyboard")},
      {QStringLiteral ("faq"), QStringLiteral ("check")},          {QStringLiteral ("web"), QStringLiteral ("globe")},
   };
   return icons.value (id, QStringLiteral ("doc"));
}
} // namespace

std::vector<HelpDialog::Topic> HelpDialog::topics ()
{
   const QString language = I18n::current ();
   QFile f (language == QLatin1String ("es") ? QStringLiteral (":/help/manual.es.md") : QStringLiteral (":/help/manual.md"));
   std::vector<Topic> out;
   if (!f.open (QIODevice::ReadOnly)) {
      return out;
   }
   const QString text = QString::fromUtf8 (f.readAll ());
   // The introduction (before the first topic) goes on top of the first one.
   const QStringList parts = text.split (QRegularExpression (QStringLiteral ("\\n(?=## )")));
   QString intro;
   static const QRegularExpression idLine (QStringLiteral ("^<!--\\s*id:\\s*([a-z0-9-]+)\\s*-->\\s*$"), QRegularExpression::MultilineOption);
   for (const QString &part : parts) {
      if (!part.startsWith (QLatin1String ("## "))) {
         intro = part;
         intro.remove (QRegularExpression (QStringLiteral ("^# .*\\n")));
         continue;
      }
      Topic t;
      const int end = part.indexOf (QLatin1Char ('\n'));
      t.title = part.mid (3, end - 3).trimmed ();
      QString body = part.mid (end + 1);
      const QRegularExpressionMatch m = idLine.match (body);
      t.id = m.hasMatch () ? m.captured (1) : t.title.toLower ();
      body.remove (idLine);
      if (out.empty () && !intro.trimmed ().isEmpty ()) {
         body = QStringLiteral ("*") + intro.trimmed () + QStringLiteral ("*\n\n") + body;
      }
      t.text = QStringLiteral ("## ") + t.title + QStringLiteral ("\n\n") + body.trimmed () + QLatin1Char ('\n');
      out.push_back (t);
   }
   return out;
}

HelpDialog::HelpDialog (const QString &topic, QWidget *parent) : QDialog (parent), topics_ (topics ())
{
   setWindowTitle (T ("Nestalis help"));
   setWindowFlag (Qt::WindowContextHelpButtonHint, false); // it is the help
   setObjectName (QStringLiteral ("helpDialog"));
   resize (1080, 760);
   auto *v = new QVBoxLayout (this);
   v->setContentsMargins (16, 14, 16, 12);
   v->setSpacing (10);
   if (I18n::current () != QLatin1String ("es") && I18n::current () != QLatin1String ("en")) {
      auto *note = new QLabel (T ("The manual is in English for now."));
      note->setObjectName (QStringLiteral ("muted"));
      v->addWidget (note);
   }
   auto *split = new QSplitter;
   auto *left = new QWidget;
   auto *lv = new QVBoxLayout (left);
   lv->setContentsMargins (0, 0, 8, 0);
   lv->setSpacing (8);
   find_ = new QLineEdit;
   find_->setObjectName (QStringLiteral ("helpFind"));
   find_->setPlaceholderText (T ("Search the help…"));
   find_->setClearButtonEnabled (true);
   lv->addWidget (find_);
   list_ = new QListWidget;
   list_->setObjectName (QStringLiteral ("helpTopics"));
   list_->setIconSize (QSize (18, 18));
   list_->setSpacing (2);
   for (const Topic &t : topics_) {
      auto *item = new QListWidgetItem (Theme::icon (iconOf (t.id)), t.title);
      item->setData (Qt::UserRole, t.id);
      list_->addItem (item);
   }
   lv->addWidget (list_, 1);
   split->addWidget (left);
   page_ = new QTextBrowser;
   page_->setObjectName (QStringLiteral ("helpPage"));
   page_->setOpenLinks (false);
   page_->document ()->setDocumentMargin (18);
   page_->document ()->setIndentWidth (18);
   page_->document ()->setDefaultStyleSheet (QStringLiteral ("h2 { margin-bottom: 10px; } p, li { line-height: 140%; } td, th { padding: 4px 10px; }"));
   split->addWidget (page_);
   split->setStretchFactor (1, 1);
   split->setSizes ({260, 820});
   v->addWidget (split, 1);

   auto *bottom = new QHBoxLayout;
   auto *previous = new QPushButton (QStringLiteral ("‹  ") + T ("Previous"));
   auto *next = new QPushButton (T ("Next") + QStringLiteral ("  ›"));
   auto *close = new QPushButton (T ("Close"));
   bottom->addWidget (previous);
   bottom->addWidget (next);
   bottom->addStretch ();
   bottom->addWidget (close);
   v->addLayout (bottom);

   connect (list_, &QListWidget::currentRowChanged, this, [this] (int row) {
      if (row >= 0) {
         showTopic (list_->item (row)->data (Qt::UserRole).toString ());
      }
   });
   connect (find_, &QLineEdit::textChanged, this, &HelpDialog::search);
   connect (page_, &QTextBrowser::anchorClicked, this, [this] (const QUrl &url) {
      const QString s = url.toString ();
      if (s.startsWith (QLatin1String ("help:action-"))) {
         if (actionHandler ()) {
            actionHandler () (s.mid (12));
         }
      } else if (s.startsWith (QLatin1String ("help:"))) {
         showTopic (s.mid (5));
      } else {
         QDesktopServices::openUrl (url);
      }
   });
   auto step = [this] (int by) {
      for (int r = list_->currentRow () + by; r >= 0 && r < list_->count (); r += by) {
         if (!list_->item (r)->isHidden ()) {
            list_->setCurrentRow (r);
            return;
         }
      }
   };
   connect (previous, &QPushButton::clicked, this, [step] { step (-1); });
   connect (next, &QPushButton::clicked, this, [step] { step (1); });
   connect (close, &QPushButton::clicked, this, &QDialog::accept);
   showTopic (topic.isEmpty () && !topics_.empty () ? topics_.front ().id : topic);
}

void HelpDialog::showTopic (const QString &id)
{
   for (size_t i = 0; i < topics_.size (); ++i) {
      if (topics_[i].id != id) {
         continue;
      }
      current_ = id;
      page_->setMarkdown (topics_[i].text);
      const QSignalBlocker block (list_);
      list_->setCurrentRow (static_cast<int> (i));
      // What is being searched, marked in the page.
      const QStringList words = plain (find_->text ()).split (QLatin1Char (' '), Qt::SkipEmptyParts);
      QList<QTextEdit::ExtraSelection> marks;
      for (const QString &w : words) {
         // With or without accents, as it was searched.
         QString pattern;
         static const QHash<QChar, QString> accents = {
            {QLatin1Char ('a'), QStringLiteral ("[aáàâä]")}, {QLatin1Char ('e'), QStringLiteral ("[eéèêë]")}, {QLatin1Char ('i'), QStringLiteral ("[iíìîï]")},
            {QLatin1Char ('o'), QStringLiteral ("[oóòôö]")}, {QLatin1Char ('u'), QStringLiteral ("[uúùûü]")}, {QLatin1Char ('n'), QStringLiteral ("[nñ]")},
            {QLatin1Char ('c'), QStringLiteral ("[cç]")},
         };
         for (const QChar c : w) {
            pattern += accents.value (c, QRegularExpression::escape (QString (c)));
         }
         const QRegularExpression re (pattern, QRegularExpression::CaseInsensitiveOption);
         QTextCursor at (page_->document ());
         while (!(at = page_->document ()->find (re, at)).isNull ()) {
            QTextEdit::ExtraSelection mark;
            mark.cursor = at;
            mark.format.setBackground (QColor (255, 200, 60, 140));
            mark.format.setForeground (QColor (20, 20, 20));
            marks << mark;
         }
      }
      page_->setExtraSelections (marks);
      if (!marks.isEmpty ()) {
         page_->setTextCursor (QTextCursor (marks.first ().cursor.block ()));
         page_->ensureCursorVisible ();
      }
      return;
   }
}

void HelpDialog::search (const QString &words)
{
   if (find_->text () != words) {
      const QSignalBlocker block (find_);
      find_->setText (words);
   }
   const QStringList wanted = plain (words).split (QLatin1Char (' '), Qt::SkipEmptyParts);
   int first = -1;
   for (int r = 0; r < list_->count (); ++r) {
      const Topic &t = topics_[static_cast<size_t> (r)];
      const QString hay = plain (t.title + QLatin1Char (' ') + t.text);
      const bool match = std::all_of (wanted.begin (), wanted.end (), [&] (const QString &w) { return hay.contains (w); });
      list_->item (r)->setHidden (!match);
      if (match && first < 0) {
         first = r;
      }
   }
   if (first >= 0) {
      const int now = list_->currentRow ();
      const bool keep = now >= 0 && !list_->item (now)->isHidden ();
      showTopic (topics_[static_cast<size_t> (keep ? now : first)].id);
   } else {
      page_->setMarkdown (QStringLiteral ("*") + T ("Nothing in the help has those words. Ctrl+K finds commands by name.") + QStringLiteral ("*"));
   }
}

int HelpDialog::shownTopics () const
{
   int n = 0;
   for (int r = 0; r < list_->count (); ++r) {
      n += !list_->item (r)->isHidden ();
   }
   return n;
}

QString HelpDialog::text () const
{
   return page_->toPlainText ();
}

void HelpDialog::open (const QString &topic, QWidget *parent)
{
   static QPointer<HelpDialog> shown;
   // One help window, beside the work (not modal: one can read and do at once). Opened from a
   // window that blocks the others, it belongs to that window, or it could not be used.
   QWidget *top = parent ? parent->window () : nullptr;
   // A help window just closed is on its way out (it deletes itself): a new one, not that one.
   if (shown && (shown->parentWidget () != top || !shown->isVisible ())) {
      shown->deleteLater ();
      shown = nullptr;
   }
   if (!shown) {
      shown = new HelpDialog (topic, top);
      shown->setAttribute (Qt::WA_DeleteOnClose);
      shown->setModal (false);
   } else if (!topic.isEmpty ()) {
      shown->search (QString ()); // a search left there could hide the topic asked for
      shown->showTopic (topic);
   }
   shown->show ();
   shown->raise ();
   shown->activateWindow ();
}

QPushButton *HelpDialog::button (const QString &topic, QWidget *parent)
{
   auto *b = new QPushButton (Theme::icon (QStringLiteral ("help")), T ("Help"), parent);
   b->setObjectName (QStringLiteral ("helpButton"));
   b->setToolTip (T ("What this window is for, in the manual (F1)"));
   b->setShortcut (QKeySequence::HelpContents);
   QObject::connect (b, &QPushButton::clicked, b, [b, topic] { HelpDialog::open (topic, b); });
   if (parent) {
      parent->setProperty ("helpTopic", topic); // the «?» and F1 open the same topic
   }
   return b;
}

namespace
{
/// The topic of each window of the program, by its class (one place, so none is forgotten).
QString topicOfClass (const QWidget *w)
{
   static const QHash<QString, QString> topics {
      {QStringLiteral ("PartEditor"), QStringLiteral ("parts")},
      {QStringLiteral ("PartLibraryDialog"), QStringLiteral ("parts")},
      {QStringLiteral ("PartInfoDialog"), QStringLiteral ("parts")},
      {QStringLiteral ("PartCheckDialog"), QStringLiteral ("parts")},
      {QStringLiteral ("BentPartDialog"), QStringLiteral ("parts")},
      {QStringLiteral ("TextPartsDialog"), QStringLiteral ("parts")},
      {QStringLiteral ("ImagePartsDialog"), QStringLiteral ("parts")},
      {QStringLiteral ("PressBrakeDialog"), QStringLiteral ("parts")},
      {QStringLiteral ("KFactorDialog"), QStringLiteral ("parts")},
      {QStringLiteral ("StockDialog"), QStringLiteral ("sheet")},
      {QStringLiteral ("SheetCompareDialog"), QStringLiteral ("sheet")},
      {QStringLiteral ("SheetZonesDialog"), QStringLiteral ("sheet")},
      {QStringLiteral ("MachineDialog"), QStringLiteral ("cutting")},
      {QStringLiteral ("MachineCompareDialog"), QStringLiteral ("cutting")},
      {QStringLiteral ("ShieldDialog"), QStringLiteral ("cutting")},
      {QStringLiteral ("CutTableDialog"), QStringLiteral ("cuttables")},
      {QStringLiteral ("PostDialog"), QStringLiteral ("posts")},
      {QStringLiteral ("ProgramViewer"), QStringLiteral ("posts")},
      {QStringLiteral ("MachineFinder"), QStringLiteral ("posts")},
      {QStringLiteral ("ManualDialog"), QStringLiteral ("ai")},
      {QStringLiteral ("AiModelsDialog"), QStringLiteral ("ai")},
      {QStringLiteral ("ConnectionDialog"), QStringLiteral ("send")},
      {QStringLiteral ("JobDialog"), QStringLiteral ("send")},
      {QStringLiteral ("QuoteDialog"), QStringLiteral ("documents")},
      {QStringLiteral ("JobLogDialog"), QStringLiteral ("documents")},
      {QStringLiteral ("WhatsNewDialog"), QStringLiteral ("start")},
      {QStringLiteral ("ReportDialog"), QStringLiteral ("faq")},
   };
   const QString own = w->property ("helpTopic").toString ();
   return own.isEmpty () ? topics.value (QString::fromLatin1 (w->metaObject ()->className ())) : own;
}

class HelpEverywhere : public QObject
{
public:
   bool eventFilter (QObject *watched, QEvent *event) override
   {
      switch (event->type ()) {
      case QEvent::EnterWhatsThisMode: {
         // The «?» of the title bar: Qt would wait for a click on a part of the window to tell
         // about it, and none has such a text; it opens the manual instead, at the window's topic.
         QWidget *w = QApplication::activeWindow () ? QApplication::activeWindow () : QApplication::activeModalWidget ();
         if (w && !qobject_cast<HelpDialog *> (w)) {
            HelpDialog::open (HelpDialog::topicOf (w), w);
         }
         return true;
      }
      case QEvent::KeyPress: {
         // F1 in any window (the main window has its own).
         const auto *key = static_cast<QKeyEvent *> (event);
         auto *widget = qobject_cast<QWidget *> (watched);
         if (key->key () == Qt::Key_F1 && key->modifiers () == Qt::NoModifier && widget && qobject_cast<QDialog *> (widget->window ())
             && !qobject_cast<HelpDialog *> (widget->window ())) {
            HelpDialog::open (HelpDialog::topicOf (widget->window ()), widget->window ());
            return true;
         }
         break;
      }
      case QEvent::Show: {
         // A window with its own topic and the usual buttons at the bottom gets a «Help» button.
         auto *dialog = qobject_cast<QDialog *> (watched);
         if (!dialog || qobject_cast<HelpDialog *> (dialog) || dialog->findChild<QPushButton *> (QStringLiteral ("helpButton"))) {
            break;
         }
         const QString topic = topicOfClass (dialog);
         if (topic.isEmpty ()) {
            break;
         }
         // With the usual buttons (OK, Cancel…): «Help» on their left, at the left edge (the box
         // itself would put it on the right in Linux and on the left in Windows).
         for (QDialogButtonBox *box : dialog->findChildren<QDialogButtonBox *> ()) {
            if (box->window () != dialog || box->orientation () != Qt::Horizontal) {
               continue;
            }
            for (QLayout *layout : dialog->findChildren<QLayout *> ()) {
               if (layout->indexOf (box) < 0) {
                  continue;
               }
               auto *row = new QWidget;
               auto *h = new QHBoxLayout (row);
               h->setContentsMargins (0, 0, 0, 0);
               layout->replaceWidget (box, row);
               h->addWidget (HelpDialog::button (topic, dialog));
               h->addWidget (box, 1);
               return QObject::eventFilter (watched, event);
            }
         }
         // A row of its own with «Close»: «Help» goes first in that row, as in the other windows.
         for (QPushButton *close : dialog->findChildren<QPushButton *> ()) {
            if (close->window () != dialog || close->text () != T ("Close")) {
               continue;
            }
            for (QBoxLayout *row : dialog->findChildren<QBoxLayout *> ()) {
               if (row->indexOf (close) >= 0) {
                  row->insertWidget (0, HelpDialog::button (topic, dialog));
                  return QObject::eventFilter (watched, event);
               }
            }
         }
         break;
      }
      default:
         break;
      }
      return QObject::eventFilter (watched, event);
   }
};
} // namespace

QString HelpDialog::topicOf (const QWidget *window)
{
   for (const QWidget *w = window; w; w = w->parentWidget ()) {
      const QString topic = topicOfClass (w);
      if (!topic.isEmpty ()) {
         return topic;
      }
   }
   return QString ();
}

void HelpDialog::installEverywhere ()
{
   static HelpEverywhere *filter = nullptr;
   if (!filter && qApp) {
      filter = new HelpEverywhere;
      filter->setParent (qApp);
      qApp->installEventFilter (filter);
   }
}

void HelpDialog::setActionHandler (std::function<void (const QString &)> handler)
{
   actionHandler () = std::move (handler);
}
