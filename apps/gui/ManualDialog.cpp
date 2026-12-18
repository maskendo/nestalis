#include "ManualDialog.hpp"
#include "FileDialogs.hpp"
#include "AiModels.hpp"
#include "HelpDialog.hpp"
#include "I18n.hpp"
#include "LocalAi.hpp"
#include "PostDialog.hpp"
#include "Theme.hpp"
#include "nestalis/PostLearner.hpp"

#include <QTimer>
#include <QApplication>
#include <QComboBox>
#include <QDateTime>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QMetaObject>
#include <QPlainTextEdit>
#include <QPointer>
#include <QProgressBar>
#include <QPushButton>
#include <QSplitter>
#include <QTableWidget>
#include <QTextBlock>
#include <QTextCursor>
#include <QThread>
#include <QVBoxLayout>

#include <algorithm>
#include <set>

using nestalis::ManualAssistant;
using nestalis::PostProcessor;

namespace
{
QString T (const char *text)
{
   return I18n::text (text);
}

enum Column { Use, Setting, Value, Page, Quote, By, Columns };

const ManualAssistant::Question *question (const std::string &field)
{
   for (const auto &q : ManualAssistant::questions ()) {
      if (q.field == field) {
         return &q;
      }
   }
   return nullptr;
}

QString label (const std::string &field)
{
   if (field == "control") {
      return T ("Control");
   }
   if (field == "dialect") {
      return T ("Program language");
   }
   const ManualAssistant::Question *q = question (field);
   return q ? I18n::text (q->label.c_str ()) : QString::fromStdString (field);
}

/// How a value reads for a person: «none» and the like translated, the rest as written.
QString shown (const std::string &field, const std::string &value)
{
   if (value == "none") {
      return T ("none");
   }
   if (field == "arcCentre") {
      return value == "relative" ? T ("relative to the start (I J)") : value == "absolute" ? T ("absolute (I J)") : T ("radius (R)");
   }
   if (field == "control") {
      return QString::fromStdString (Posts::find (QString::fromStdString (value)).name); // the postprocessor of that control
   }
   if (field == "dialect" && value == "essi") {
      return QStringLiteral ("ESSI");
   }
   return QString::fromStdString (value);
}

/// Letters, digits and dashes, for an id.
std::string slug (const QString &text)
{
   std::string out;
   for (const QChar c : text.toLower ()) {
      if ((c >= QLatin1Char ('a') && c <= QLatin1Char ('z')) || (c >= QLatin1Char ('0') && c <= QLatin1Char ('9'))) {
         out += static_cast<char> (c.unicode ());
      } else if (!out.empty () && out.back () != '-') {
         out += '-';
      }
   }
   while (!out.empty () && out.back () == '-') {
      out.pop_back ();
   }
   return out.empty () ? std::string ("manual") : out;
}
} // namespace

ManualDialog::ManualDialog (QWidget *parent) : QDialog (parent), stop_ (std::make_shared<std::atomic<bool>> (false))
{
   setWindowTitle (T ("Read a manual"));
   resize (1100, 760);
   auto *v = new QVBoxLayout (this);
   auto *intro = new QLabel (T ("Open the programming manual of the machine's control (PDF or text). Nestalis finds what it says about how "
                                "programs must be written, and shows each finding with its page and the words of the manual. Tick what is "
                                "right, and a postprocessor of your own is made from it."));
   intro->setWordWrap (true);
   v->addWidget (intro);

   auto *fileRow = new QHBoxLayout;
   auto *open = new QPushButton (Theme::icon (QStringLiteral ("open")), T ("Open a manual…"));
   open->setObjectName (QStringLiteral ("openManual"));
   file_ = new QLabel (T ("No manual yet."));
   fileRow->addWidget (open);
   fileRow->addWidget (file_, 1);
   v->addLayout (fileRow);
   info_ = new QLabel;
   info_->setWordWrap (true);
   v->addWidget (info_);
   connect (open, &QPushButton::clicked, this, [this] {
      const QString path = FileDialogs::getOpenFileName (this, T ("The manual of the control"), QString (),
                                                         T ("Manuals (*.pdf *.txt *.md *.htm *.html);;All files (*)"));
      if (!path.isEmpty ()) {
         openManual (path);
      }
   });

   auto *engineRow = new QHBoxLayout;
   engineLabel_ = new QLabel;
   engineLabel_->setObjectName (QStringLiteral ("manualEngine"));
   auto *models = new QPushButton (Theme::icon (QStringLiteral ("cube")), T ("AI models…"));
   models->setObjectName (QStringLiteral ("aiModels"));
   models->setToolTip (T ("Choose, download or remove the models that read manuals"));
   engineRow->addWidget (engineLabel_, 1);
   engineRow->addWidget (models);
   v->addLayout (engineRow);
   connect (models, &QPushButton::clicked, this, [this] {
      AiModelsDialog dialog (this);
      dialog.exec ();
      engine_ = nullptr;
      refreshEngine ();
   });

   auto *readRow = new QHBoxLayout;
   read_ = new QPushButton (Theme::icon (QStringLiteral ("play")), T ("Read the manual"));
   read_->setObjectName (QStringLiteral ("readManual"));
   read_->setEnabled (false);
   stopButton_ = new QPushButton (Theme::icon (QStringLiteral ("stop")), T ("Stop"));
   stopButton_->setVisible (false);
   bar_ = new QProgressBar;
   bar_->setVisible (false);
   status_ = new QLabel;
   status_->setWordWrap (true);
   readRow->addWidget (read_);
   readRow->addWidget (stopButton_);
   readRow->addWidget (bar_, 1);
   v->addLayout (readRow);
   v->addWidget (status_);
   connect (read_, &QPushButton::clicked, this, &ManualDialog::startReading);
   connect (stopButton_, &QPushButton::clicked, this, &ManualDialog::stopReading);

   auto *split = new QSplitter;
   table_ = new QTableWidget (0, Columns);
   table_->setHorizontalHeaderLabels ({T ("Use"), T ("Setting"), T ("Value"), T ("Page"), T ("What the manual says"), T ("Found by")});
   table_->horizontalHeader ()->setSectionResizeMode (Quote, QHeaderView::Stretch);
   table_->horizontalHeader ()->setSectionResizeMode (Use, QHeaderView::ResizeToContents);
   table_->horizontalHeader ()->setSectionResizeMode (Page, QHeaderView::ResizeToContents);
   table_->verticalHeader ()->setVisible (false);
   table_->setSelectionBehavior (QAbstractItemView::SelectRows);
   table_->setSelectionMode (QAbstractItemView::SingleSelection);
   table_->setWordWrap (true);
   page_ = new QPlainTextEdit;
   page_->setReadOnly (true);
   page_->setPlaceholderText (T ("Choose a finding to see its page here."));
   split->addWidget (table_);
   split->addWidget (page_);
   split->setStretchFactor (0, 3);
   split->setStretchFactor (1, 2);
   v->addWidget (split, 1);
   connect (table_, &QTableWidget::currentCellChanged, this, [this] (int row) { showPage (row); });
   connect (table_, &QTableWidget::itemChanged, this, [this] (QTableWidgetItem *item) {
      if (filling_ || item->column () != Use || !(item->flags () & Qt::ItemIsUserCheckable) || item->checkState () != Qt::Checked) {
         return;
      }
      // One value for each setting: ticking one unticks the others.
      const QString field = table_->item (item->row (), Setting)->data (Qt::UserRole).toString ();
      filling_ = true;
      for (int r = 0; r < table_->rowCount (); ++r) {
         if (r != item->row () && table_->item (r, Setting)->data (Qt::UserRole).toString () == field) {
            table_->item (r, Use)->setCheckState (Qt::Unchecked);
         }
      }
      filling_ = false;
   });

   summary_ = new QLabel;
   summary_->setWordWrap (true);
   v->addWidget (summary_);

   auto *form = new QFormLayout;
   base_ = new QComboBox;
   base_->setObjectName (QStringLiteral ("manualBase"));
   for (const PostProcessor &p : Posts::all ()) {
      base_->addItem (QString::fromStdString (p.name), QString::fromStdString (p.id));
   }
   base_->addItem (T ("From a program of the machine…"), QStringLiteral ("@program"));
   base_->setToolTip (T ("What the manual does not say is taken from here. A program the machine already runs is the best base."));
   name_ = new QLineEdit;
   name_->setObjectName (QStringLiteral ("manualName"));
   form->addRow (T ("Start from:"), base_);
   form->addRow (T ("Name:"), name_);
   v->addLayout (form);
   connect (base_, QOverload<int>::of (&QComboBox::activated), this, [this] (int index) {
      if (base_->itemData (index).toString () != QLatin1String ("@program")) {
         return;
      }
      const QString path = FileDialogs::getOpenFileName (this, T ("A program of your machine"), QString (),
                                                         T ("CNC programs (*.nc *.ngc *.tap *.txt *.cnc *.gcode *.mpf *.esi *.iso *.din *.eia *.plt *.dxf);;All files (*)"));
      QFile f (path);
      if (path.isEmpty () || !f.open (QIODevice::ReadOnly) || f.size () > 64LL * 1024 * 1024) {
         setBase (QString::fromStdString (result_.base.empty () ? "iso" : result_.base));
         return;
      }
      const nestalis::PostLearner::Result r = nestalis::PostLearner::learn (f.readAll ().toStdString (), QFileInfo (path).fileName ().toStdString ());
      if (!r.understood) {
         QMessageBox::warning (this, T ("Read a manual"), T ("No cutting moves were found in %1: it does not look like a CNC program.").arg (QFileInfo (path).fileName ()));
         setBase (QString::fromStdString (result_.base.empty () ? "iso" : result_.base));
         return;
      }
      learned_ = r.post;
      base_->setItemText (index, T ("Learned from %1").arg (QFileInfo (path).fileName ()));
   });

   auto *buttons = new QHBoxLayout;
   create_ = new QPushButton (Theme::icon (QStringLiteral ("check")), T ("Make the postprocessor"));
   create_->setObjectName (QStringLiteral ("makePost"));
   create_->setEnabled (false);
   auto *close = new QPushButton (T ("Close"));
   buttons->addWidget (HelpDialog::button (QStringLiteral ("ai"), this));
   buttons->addStretch ();
   buttons->addWidget (create_);
   buttons->addWidget (close);
   v->addLayout (buttons);
   connect (create_, &QPushButton::clicked, this, [this] {
      if (!createPost ().isEmpty ()) {
         accept ();
      }
   });
   connect (close, &QPushButton::clicked, this, &QDialog::reject);
   refreshEngine ();
}

ManualDialog::~ManualDialog ()
{
   stopReading ();
   if (worker_) {
      worker_->wait ();
   }
}

void ManualDialog::setEngine (Engine engine, const QString &name)
{
   engine_ = std::move (engine);
   engineName_ = name;
   refreshEngine ();
}

void ManualDialog::refreshEngine ()
{
   if (engine_) {
      engineLabel_->setText (QStringLiteral ("<b>%1</b> %2").arg (T ("Reading with:").toHtmlEscaped (), engineName_.toHtmlEscaped ()));
      return;
   }
   const AiModels::Choice c = AiModels::saved ();
   QString why;
   QString text = QStringLiteral ("<b>%1</b> %2").arg (T ("Reading with:").toHtmlEscaped (), AiModels::describe (c).toHtmlEscaped ());
   if (c.kind != AiModels::Choice::Rules && !AiModels::usable (c, &why)) {
      text += QStringLiteral (" — <i>%1</i>").arg (why.toHtmlEscaped ());
   } else if (c.kind == AiModels::Choice::Rules) {
      text += QStringLiteral (" — <i>%1</i>").arg (T ("an AI model finds much more: choose one in AI models.").toHtmlEscaped ());
   }
   engineLabel_->setText (text);
}

bool ManualDialog::openManual (const QString &path)
{
   if (reading ()) {
      return false;
   }
   text_ = ManualText::read (path);
   path_ = path;
   result_ = ManualAssistant::Result ();
   table_->setRowCount (0);
   page_->clear ();
   create_->setEnabled (false);
   summary_->clear ();
   status_->clear ();
   file_->setText (QStringLiteral ("<b>%1</b>").arg (QFileInfo (path).fileName ().toHtmlEscaped ()));
   if (!text_.error.isEmpty ()) {
      info_->setText (QStringLiteral ("<span style='color:#d9534f'>%1</span>").arg (text_.error.toHtmlEscaped ()));
      read_->setEnabled (false);
      return false;
   }
   QString info = T ("%1 pages with text, %2 characters.").arg (text_.pages.size ()).arg (QLocale ().toString (text_.characters ()));
   if (text_.pagesInFile > static_cast<int> (text_.pages.size ())) {
      info += QLatin1Char (' ') + T ("%1 pages have no text (drawings or pictures of pages): what they say cannot be read.").arg (text_.pagesInFile - static_cast<int> (text_.pages.size ()));
   }
   if (text_.how == QLatin1String ("pdftotext")) {
      info += QLatin1Char (' ') + T ("The PDF is protected: its text was taken with pdftotext.");
   }
   info_->setText (info.toHtmlEscaped ());
   read_->setEnabled (true);
   name_->setText (T ("From the manual %1").arg (QFileInfo (path).completeBaseName ()));
   return true;
}

bool ManualDialog::reading () const
{
   return worker_ && worker_->isRunning ();
}

void ManualDialog::setBusy (bool busy)
{
   read_->setEnabled (!busy && !text_.pages.empty ());
   stopButton_->setVisible (busy);
   bar_->setVisible (busy);
   create_->setEnabled (!busy && !result_.evidence.empty ());
}

void ManualDialog::startReading ()
{
   if (reading () || text_.pages.empty ()) {
      return;
   }
   if (worker_) {
      worker_->deleteLater ();
      worker_ = nullptr;
   }
   *stop_ = false;
   setBusy (true);
   bar_->setRange (0, 0);
   status_->setText (T ("Reading the manual…"));
   table_->setRowCount (0);
   // What the thread needs, by value: the window may close while it reads.
   const std::vector<nestalis::ManualPage> pages = text_.pages;
   Engine engine = engine_;
   const AiModels::Choice choice = AiModels::saved ();
   if (!engine && choice.kind != AiModels::Choice::Rules) {
      engine = [choice] (QString *error) { return AiModels::open (choice, error); };
      status_->setText (T ("Loading the model (this takes a few seconds)…"));
   }
   auto stop = stop_;
   QPointer<ManualDialog> self (this);
   auto work = [self, pages, engine, stop] {
      QString loadError;
      std::unique_ptr<LanguageModel> lm;
      if (engine) {
         lm = engine (&loadError);
      }
      LanguageModel *model = lm.get ();
      auto lastError = std::make_shared<QString> ();
      ManualAssistant::Model ask;
      if (model) {
         ask = [model, stop, lastError] (const std::string &system, const std::string &user, const std::string &grammar) {
            QString error;
            std::string answer = model->complete (system, user, grammar, stop.get (), &error);
            if (!error.isEmpty ()) {
               *lastError = error;
            }
            return answer;
         };
      }
      ManualAssistant::Options options;
      options.progress = [self, stop, model] (int done, int total, const std::string &field) {
         const double speed = model ? model->writeSpeed : 0.0;
         QMetaObject::invokeMethod (
               qApp, [self, done, total, field, speed] {
                  if (!self) {
                     return;
                  }
                  self->bar_->setRange (0, total);
                  self->bar_->setValue (done);
                  QString text = T ("Question %1 of %2: %3").arg (done + 1).arg (total).arg (label (field));
                  if (speed > 0) {
                     text += QStringLiteral ("  ·  ") + T ("%1 words a second").arg (QLocale ().toString (speed * 0.75, 'f', 1));
                  }
                  self->status_->setText (text);
               },
               Qt::QueuedConnection);
         return !*stop;
      };
      ManualAssistant::Result r = ManualAssistant::read (pages, ask, options);
      const QString error = *lastError;
      const bool hadModel = model != nullptr;
      QMetaObject::invokeMethod (
            qApp, [self, r, loadError, error, hadModel] {
               if (!self) {
                  return;
               }
               self->result_ = r;
               self->showResult ();
               QString status;
               if (!loadError.isEmpty ()) {
                  status = T ("The AI model could not be used, so only the rules read the manual: %1").arg (loadError);
               } else if (r.stopped) {
                  status = T ("Stopped: what was found until then is shown.");
               } else if (hadModel && !error.isEmpty () && r.questionsAsked > 0) {
                  status = T ("The model failed on some questions: %1").arg (error);
               } else {
                  status = T ("Done.");
               }
               self->status_->setText (status);
               self->setBusy (false);
               emit self->readingFinished ();
            },
            Qt::QueuedConnection);
   };
#if QT_CONFIG(thread)
   worker_ = QThread::create (work);
   worker_->setParent (this);
   worker_->start ();
#else
   QTimer::singleShot (0, this, work); // here, a moment later: there are no threads (a web browser)
#endif
}

void ManualDialog::stopReading ()
{
   *stop_ = true;
}

void ManualDialog::showResult ()
{
   filling_ = true;
   table_->setRowCount (0);
   std::set<std::string> seen;
   for (const ManualAssistant::Evidence &e : result_.evidence) {
      const int row = table_->rowCount ();
      table_->insertRow (row);
      const bool best = seen.insert (e.field).second;
      auto *use = new QTableWidgetItem;
      if (e.field == "control") {
         // Not a setting: it chooses what to start from (below).
         use->setFlags (Qt::ItemIsEnabled | Qt::ItemIsSelectable);
         use->setToolTip (T ("The postprocessor of this control is chosen below, in «Start from»"));
      } else {
         use->setFlags (Qt::ItemIsUserCheckable | Qt::ItemIsEnabled | Qt::ItemIsSelectable);
         use->setCheckState (best && e.confidence >= 0.5 ? Qt::Checked : Qt::Unchecked);
      }
      auto *setting = new QTableWidgetItem (label (e.field));
      setting->setData (Qt::UserRole, QString::fromStdString (e.field));
      setting->setFlags (Qt::ItemIsEnabled | Qt::ItemIsSelectable);
      auto *value = new QTableWidgetItem (shown (e.field, e.value));
      value->setData (Qt::UserRole, QString::fromStdString (e.value));
      if (e.field == "control") {
         value->setFlags (Qt::ItemIsEnabled | Qt::ItemIsSelectable);
      } else {
         value->setToolTip (T ("Double-click to correct it"));
      }
      auto *page = new QTableWidgetItem (QString::number (e.page));
      page->setFlags (Qt::ItemIsEnabled | Qt::ItemIsSelectable);
      QString quote = QString::fromStdString (e.quote).simplified ();
      if (quote.size () > 220) {
         quote = quote.left (217) + QStringLiteral ("…");
      }
      auto *said = new QTableWidgetItem (QStringLiteral ("«%1»").arg (quote));
      said->setToolTip (QString::fromStdString (e.quote));
      said->setFlags (Qt::ItemIsEnabled | Qt::ItemIsSelectable);
      auto *by = new QTableWidgetItem ((e.fromModel ? T ("AI") : T ("Rules")) + QStringLiteral (" · %1%").arg (qRound (e.confidence * 100)));
      by->setFlags (Qt::ItemIsEnabled | Qt::ItemIsSelectable);
      if (!best) {
         for (QTableWidgetItem *i : {setting, value, page, said, by}) {
            i->setForeground (palette ().color (QPalette::Disabled, QPalette::Text));
         }
      }
      table_->setItem (row, Use, use);
      table_->setItem (row, Setting, setting);
      table_->setItem (row, Value, value);
      table_->setItem (row, Page, page);
      table_->setItem (row, Quote, said);
      table_->setItem (row, By, by);
   }
   table_->resizeRowsToContents ();
   filling_ = false;

   QStringList missing;
   for (const std::string &f : result_.notFound) {
      missing << label (f);
   }
   QString summary = T ("%1 of %2 settings found.").arg (seen.size ()).arg (ManualAssistant::questions ().size ());
   if (!result_.control.empty ()) {
      summary = T ("Control: %1.").arg (QString::fromStdString (result_.control)) + QLatin1Char (' ') + summary;
   }
   if (result_.answersRejected > 0) {
      summary += QLatin1Char (' ') + T ("Answers of the model left out (their words are not in the manual, or the value does not fit): %1.").arg (result_.answersRejected);
   }
   if (!missing.isEmpty ()) {
      summary += QLatin1Char (' ') + T ("Not found (taken from the base): %1.").arg (missing.join (QStringLiteral (", ")));
   }
   summary_->setText (summary);
   setBase (QString::fromStdString (result_.base.empty () ? "iso" : result_.base));
   if (!result_.control.empty ()) {
      name_->setText (T ("%1 (from its manual)").arg (QString::fromStdString (result_.control)));
   }
   if (table_->rowCount () > 0) {
      table_->setCurrentCell (0, Setting);
   }
}

void ManualDialog::showPage (int row)
{
   if (row < 0 || row >= table_->rowCount ()) {
      return;
   }
   const int number = table_->item (row, Page)->text ().toInt ();
   const std::string quote = table_->item (row, Quote)->toolTip ().toStdString ();
   for (const nestalis::ManualPage &p : text_.pages) {
      if (p.number != number) {
         continue;
      }
      page_->setPlainText (T ("Page %1").arg (number) + QStringLiteral ("\n\n") + QString::fromStdString (p.text));
      // The quote, marked: its first words found in the page (spaces may differ).
      QList<QTextEdit::ExtraSelection> marks;
      const QString words = QString::fromStdString (quote).simplified ();
      QTextDocument *doc = page_->document ();
      QTextCursor at;
      for (int len = std::min (60, static_cast<int> (words.size ())); len >= 8 && at.isNull (); len -= 8) {
         at = doc->find (words.left (len));
      }
      if (!at.isNull ()) {
         // Up to the end of the quote's length, on as many lines as it takes.
         QTextCursor c = at;
         c.setPosition (at.selectionStart ());
         c.movePosition (QTextCursor::NextCharacter, QTextCursor::KeepAnchor, std::min<int> (words.size (), doc->characterCount () - c.position () - 1));
         QTextEdit::ExtraSelection mark;
         mark.cursor = c;
         mark.format.setBackground (QColor (255, 200, 60, 140));
         mark.format.setForeground (QColor (20, 20, 20));
         marks << mark;
         QTextCursor caret (doc);
         caret.setPosition (at.selectionStart ());
         page_->setTextCursor (caret);
         page_->centerCursor ();
      }
      page_->setExtraSelections (marks);
      return;
   }
}

void ManualDialog::setBase (const QString &id)
{
   const int i = base_->findData (id);
   base_->setCurrentIndex (i >= 0 ? i : std::max (0, base_->findData (QStringLiteral ("iso"))));
}

void ManualDialog::setName (const QString &name)
{
   name_->setText (name);
}

std::vector<ManualAssistant::Evidence> ManualDialog::accepted () const
{
   std::vector<ManualAssistant::Evidence> out;
   for (int r = 0; r < table_->rowCount (); ++r) {
      if (!(table_->item (r, Use)->flags () & Qt::ItemIsUserCheckable) || table_->item (r, Use)->checkState () != Qt::Checked) {
         continue;
      }
      ManualAssistant::Evidence e;
      e.field = table_->item (r, Setting)->data (Qt::UserRole).toString ().toStdString ();
      // A value corrected by hand is taken as written; otherwise the one found.
      const QTableWidgetItem *value = table_->item (r, Value);
      e.value = value->text () == shown (e.field, value->data (Qt::UserRole).toString ().toStdString ()) ? value->data (Qt::UserRole).toString ().toStdString ()
                                                                                                         : value->text ().trimmed ().toStdString ();
      e.page = table_->item (r, Page)->text ().toInt ();
      e.quote = table_->item (r, Quote)->toolTip ().toStdString ();
      e.confidence = 1.0;
      out.push_back (e);
   }
   return out;
}

PostProcessor ManualDialog::base () const
{
   const QString id = base_->currentData ().toString ();
   if (id == QLatin1String ("@program") && learned_) {
      return *learned_;
   }
   return Posts::find (id == QLatin1String ("@program") ? QStringLiteral ("iso") : id);
}

QString ManualDialog::createPost ()
{
   const std::vector<ManualAssistant::Evidence> ticked = accepted ();
   if (ticked.empty ()) {
      QMessageBox::information (this, T ("Read a manual"), T ("Tick at least one finding."));
      return QString ();
   }
   for (const ManualAssistant::Evidence &e : ticked) {
      if (!ManualAssistant::plausible (e.field, e.value)) {
         QMessageBox::warning (this, T ("Read a manual"), T ("«%1» is not a valid value for %2.").arg (QString::fromStdString (e.value), label (e.field)));
         return QString ();
      }
   }
   PostProcessor p = ManualAssistant::apply (base (), ticked);
   const QString name = name_->text ().trimmed ().isEmpty () ? T ("From the manual %1").arg (QFileInfo (path_).completeBaseName ()) : name_->text ().trimmed ();
   p.name = name.toStdString ();
   const std::vector<PostProcessor> existing = Posts::all ();
   const std::string root = "manual-" + slug (name);
   p.id = root;
   for (int n = 2; std::any_of (existing.begin (), existing.end (), [&] (const PostProcessor &e) { return e.id == p.id; }); ++n) {
      p.id = root + "-" + std::to_string (n);
   }
   QStringList used;
   for (const ManualAssistant::Evidence &e : ticked) {
      used << T ("%1 (page %2)").arg (label (e.field)).arg (e.page);
   }
   p.description = T ("Made by Nestalis from the manual %1 on %2, starting from %3. From the manual: %4. Check the first program it writes on scrap.")
                         .arg (QFileInfo (path_).fileName (), QLocale ().toString (QDate::currentDate (), QLocale::ShortFormat), base_->currentText (),
                               used.join (QStringLiteral (", ")))
                         .toStdString ();
   std::vector<PostProcessor> mine = Posts::custom ();
   mine.push_back (p);
   Posts::setCustom (mine);
   created_ = QString::fromStdString (p.id);
   return created_;
}

QString ManualDialog::statusText () const
{
   return status_->text () + QLatin1Char ('\n') + summary_->text ();
}

QString ManualDialog::infoText () const
{
   return info_->text ();
}

QString ManualDialog::pageText () const
{
   return page_->toPlainText ();
}
