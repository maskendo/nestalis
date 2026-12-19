#include "Community.hpp"
#include "I18n.hpp"
#include "Theme.hpp"

#include <algorithm>
#include <QApplication>
#include <QClipboard>
#include <QDesktopServices>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileInfo>
#include <QFile>
#include <QFormLayout>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QScreen>
#include <QSettings>
#include <QSysInfo>
#include <QTableWidget>
#include <QTextBrowser>
#include <QTextStream>
#include <QUrl>
#include <QVBoxLayout>

#ifndef NESTALIS_HOMEPAGE
#define NESTALIS_HOMEPAGE ""
#endif
#ifndef NESTALIS_ISSUES_URL
#define NESTALIS_ISSUES_URL ""
#endif
#ifndef NESTALIS_DONATE_URL
#define NESTALIS_DONATE_URL ""
#endif

namespace
{
QString T (const char *text)
{
   return I18n::text (text);
}

QString readResource (const QString &path)
{
   QFile f (path);
   if (!f.open (QIODevice::ReadOnly)) {
      return {};
   }
   return QString::fromUtf8 (f.readAll ());
}
} // namespace

// ------------------------------------------------------------------------------------- facts

QString Community::version ()
{
   const QString v = QApplication::applicationVersion ();
   return v.isEmpty () ? QStringLiteral ("dev") : v;
}

QString Community::homepage ()
{
   return QString::fromUtf8 (NESTALIS_HOMEPAGE);
}

QString Community::issuesUrl ()
{
   return QString::fromUtf8 (NESTALIS_ISSUES_URL);
}

QString Community::donateUrl ()
{
   return QString::fromUtf8 (NESTALIS_DONATE_URL);
}

QString Community::systemInfo ()
{
   QStringList lines;
   lines << QStringLiteral ("Nestalis %1").arg (version ());
   lines << QStringLiteral ("Qt %1 (built with %2)").arg (QString::fromLatin1 (qVersion ()), QStringLiteral (QT_VERSION_STR));
   lines << QStringLiteral ("%1 · %2 · %3").arg (QSysInfo::prettyProductName (), QSysInfo::kernelType () + QLatin1Char (' ') + QSysInfo::kernelVersion (),
                                                QSysInfo::currentCpuArchitecture ());
   lines << QStringLiteral ("Language %1 · theme %2").arg (I18n::current (), Theme::isDark () ? QStringLiteral ("dark") : QStringLiteral ("light"));
   if (const QScreen *s = QGuiApplication::primaryScreen ()) {
      lines << QStringLiteral ("Screen %1×%2 at %3× · platform %4")
                     .arg (s->size ().width ())
                     .arg (s->size ().height ())
                     .arg (s->devicePixelRatio ())
                     .arg (QGuiApplication::platformName ());
   }
   return lines.join (QLatin1Char ('\n'));
}

QString Community::changes (const QString &version)
{
   const QString log = readResource (QStringLiteral (":/docs/CHANGELOG.md"));
   if (log.isEmpty ()) {
      return {};
   }
   // From "## <version>" to the next "## ".
   const QStringList lines = log.split (QLatin1Char ('\n'));
   QStringList out;
   bool in = false;
   for (const QString &line : lines) {
      if (line.startsWith (QLatin1String ("## "))) {
         if (in) {
            break;
         }
         // The whole number: "0.2.1" is not "0.2.10".
         const QString v = line.mid (3).trimmed ().section (QLatin1Char (' '), 0, 0);
         in = version.isEmpty () || v == version;
      }
      if (in) {
         out << line;
      }
   }
   return out.join (QLatin1Char ('\n')).trimmed ();
}

int Community::compareVersions (const QString &a, const QString &b)
{
   const QStringList x = a.split (QLatin1Char ('.')), y = b.split (QLatin1Char ('.'));
   for (int i = 0; i < std::max (x.size (), y.size ()); ++i) {
      const int p = i < x.size () ? x[i].toInt () : 0, q = i < y.size () ? y[i].toInt () : 0;
      if (p != q) {
         return p < q ? -1 : 1;
      }
   }
   return 0;
}

QString Community::changesSince (const QString &seen, const QString &upTo)
{
   const QString log = readResource (QStringLiteral (":/docs/CHANGELOG.md"));
   QStringList out;
   bool in = false;
   for (const QString &line : log.split (QLatin1Char ('\n'))) {
      if (line.startsWith (QLatin1String ("## "))) {
         const QString v = line.mid (3).trimmed ().section (QLatin1Char (' '), 0, 0);
         in = (seen.isEmpty () || compareVersions (v, seen) > 0) && (upTo.isEmpty () || compareVersions (v, upTo) <= 0);
      }
      if (in) {
         out << line;
      }
   }
   return out.join (QLatin1Char ('\n')).trimmed ();
}

QString Community::thirdPartyNotices ()
{
   return readResource (QStringLiteral (":/docs/THIRD_PARTY_NOTICES.md"));
}

bool Community::firstRunOfThisVersion (QString *previous)
{
   QSettings s;
   const QString seen = s.value (QStringLiteral ("novedades/version")).toString ();
   if (previous) {
      *previous = seen;
   }
   const bool firstEver = !s.contains (QStringLiteral ("idioma")) && seen.isEmpty (); // a new installation: nothing is new
   s.setValue (QStringLiteral ("novedades/version"), version ());
   return !firstEver && seen != version () && version () != QLatin1String ("dev");
}

// ------------------------------------------------------------------------------------ report

ReportDialog::ReportDialog (const QString &context, QWidget *parent) : QDialog (parent), context_ (context)
{
   setWindowTitle (T ("Report a problem"));
   Theme::applyTitleBar (this);
   auto *intro = new QLabel (T ("Tell what you did and what happened: Nestalis adds the details of the program and of your computer "
                                "(no names of customers or files). Copy the report and paste it where the project collects "
                                "problems, or in an email. A copy of the job helps a lot when it shows the problem."));
   intro->setObjectName (QStringLiteral ("hint"));
   intro->setWordWrap (true);
   what_ = new QPlainTextEdit;
   what_->setObjectName (QStringLiteral ("reportWhat"));
   what_->setPlaceholderText (T ("What you did, step by step: opened a DXF, nested with 15° rotations, sent to the machine…"));
   expected_ = new QPlainTextEdit;
   expected_->setObjectName (QStringLiteral ("reportExpected"));
   expected_->setPlaceholderText (T ("What happened, and what you expected instead"));
   auto *details = new QPlainTextEdit (Community::systemInfo () + (context_.isEmpty () ? QString () : QStringLiteral ("\n") + context_));
   details->setReadOnly (true);
   details->setMaximumHeight (120);
   copied_ = new QLabel;
   copied_->setObjectName (QStringLiteral ("hint"));

   auto *copy = new QPushButton (T ("Copy the report"));
   copy->setDefault (true);
   auto *save = new QPushButton (T ("Save a copy of the job…"));
   save->setToolTip (T ("The project as it is now, to attach to the report (it has your customers' and parts' names)"));
   auto *open = new QPushButton (T ("Open the issues page"));
   open->setVisible (!Community::issuesUrl ().isEmpty ());
   auto *close = new QPushButton (T ("Close"));

   auto *form = new QFormLayout;
   form->addRow (T ("What you did"), what_);
   form->addRow (T ("What happened"), expected_);
   form->addRow (T ("Details"), details);
   auto *buttons = new QHBoxLayout;
   buttons->addWidget (copy);
   buttons->addWidget (save);
   buttons->addWidget (open);
   buttons->addStretch ();
   buttons->addWidget (close);
   auto *layout = new QVBoxLayout (this);
   layout->addWidget (intro);
   layout->addLayout (form, 1);
   layout->addWidget (copied_);
   layout->addLayout (buttons);
   resize (720, 560);

   connect (copy, &QPushButton::clicked, this, [this] {
      QGuiApplication::clipboard ()->setText (report ());
      copied_->setText (Community::issuesUrl ().isEmpty () ? T ("Copied: paste it in the project's page of problems, or in an email.")
                                                           : T ("Copied: paste it in a new issue (Open the issues page)."));
   });
   connect (save, &QPushButton::clicked, this, &ReportDialog::saveProjectCopy);
   connect (open, &QPushButton::clicked, this, [] { QDesktopServices::openUrl (QUrl (Community::issuesUrl ())); });
   connect (close, &QPushButton::clicked, this, &QDialog::accept);
}

void ReportDialog::setDescription (const QString &what, const QString &expected)
{
   what_->setPlainText (what);
   expected_->setPlainText (expected);
}

QString ReportDialog::report () const
{
   // Markdown, as issue trackers take it; the headings in English, so anyone reads them.
   QString text;
   text += QStringLiteral ("### What I did\n\n") + (what_->toPlainText ().trimmed ().isEmpty () ? QStringLiteral ("…") : what_->toPlainText ().trimmed ());
   text += QStringLiteral ("\n\n### What happened, and what I expected\n\n")
           + (expected_->toPlainText ().trimmed ().isEmpty () ? QStringLiteral ("…") : expected_->toPlainText ().trimmed ());
   text += QStringLiteral ("\n\n### Details\n\n```\n") + Community::systemInfo ();
   if (!context_.isEmpty ()) {
      text += QLatin1Char ('\n') + context_;
   }
   text += QStringLiteral ("\n```\n");
   return text;
}

// ---------------------------------------------------------------------------------- what's new

WhatsNewDialog::WhatsNewDialog (QWidget *parent, const QString &since) : QDialog (parent)
{
   setWindowTitle (T ("What's new in Nestalis %1").arg (Community::version ()));
   Theme::applyTitleBar (this);
   browser_ = new QTextBrowser;
   browser_->setObjectName (QStringLiteral ("whatsNew"));
   browser_->setOpenExternalLinks (true);
   QString md = since.isEmpty () ? Community::changes (Community::version ()) : Community::changesSince (since, Community::version ());
   if (md.isEmpty ()) {
      md = Community::changes (QString ()); // a development build: the newest section
   }
   if (md.isEmpty ()) {
      md = T ("The list of changes is not in this build.");
   }
   browser_->setMarkdown (md);
   auto *note = new QLabel (T ("The list of changes is in English. Help › What's new shows it again."));
   note->setObjectName (QStringLiteral ("hint"));
   auto *buttons = new QDialogButtonBox (QDialogButtonBox::Close);
   buttons->button (QDialogButtonBox::Close)->setText (T ("Close"));
   connect (buttons, &QDialogButtonBox::rejected, this, &QDialog::accept);
   auto *layout = new QVBoxLayout (this);
   layout->addWidget (browser_, 1);
   layout->addWidget (note);
   layout->addWidget (buttons);
   resize (820, 640);
}

// ------------------------------------------------------------------------------- translations

TranslateDialog::TranslateDialog (QWidget *parent) : QDialog (parent)
{
   setWindowTitle (T ("Translate Nestalis"));
   Theme::applyTitleBar (this);
   auto *intro = new QLabel (T ("Nestalis can be translated without programming: it reads translation files (text with tabs) "
                                "from its translations folder. Create the file of your language, fill its second column in a "
                                "spreadsheet or a text editor, save it as tab separated text in UTF-8, and choose the language in "
                                "View › Language. To have it in the next version, send the file to the project."));
   intro->setWordWrap (true);
   intro->setObjectName (QStringLiteral ("hint"));
   table_ = new QTableWidget (0, 4);
   table_->setObjectName (QStringLiteral ("translations"));
   table_->setHorizontalHeaderLabels ({T ("Language"), T ("Code"), T ("Translated"), T ("Where")});
   table_->horizontalHeader ()->setSectionResizeMode (QHeaderView::ResizeToContents);
   table_->horizontalHeader ()->setStretchLastSection (true);
   table_->verticalHeader ()->hide ();
   table_->setEditTriggers (QAbstractItemView::NoEditTriggers);
   table_->setSelectionBehavior (QAbstractItemView::SelectRows);
   code_ = new QLineEdit;
   code_->setObjectName (QStringLiteral ("translateCode"));
   code_->setPlaceholderText (QStringLiteral ("it, pt, pl, pt_BR…"));
   code_->setMaxLength (8);
   name_ = new QLineEdit;
   name_->setObjectName (QStringLiteral ("translateName"));
   name_->setPlaceholderText (QStringLiteral ("Italiano, Português, Polski…"));
   result_ = new QLabel;
   result_->setWordWrap (true);
   result_->setTextInteractionFlags (Qt::TextSelectableByMouse);
   connect (table_, &QTableWidget::cellClicked, this, [this] (int row, int) {
      code_->setText (table_->item (row, 1)->text ());
      name_->setText (table_->item (row, 0)->text ());
   });

   auto *create = new QPushButton (T ("Create the file to translate"));
   auto *folder = new QPushButton (T ("Open the folder"));
   auto *close = new QPushButton (T ("Close"));
   auto *form = new QFormLayout;
   form->addRow (T ("Language code"), code_);
   form->addRow (T ("Its name, in itself"), name_);
   auto *buttons = new QHBoxLayout;
   buttons->addWidget (create);
   buttons->addWidget (folder);
   buttons->addStretch ();
   buttons->addWidget (close);
   auto *layout = new QVBoxLayout (this);
   layout->addWidget (intro);
   layout->addWidget (table_, 1);
   layout->addLayout (form);
   layout->addWidget (result_);
   layout->addLayout (buttons);
   resize (680, 560);

   connect (create, &QPushButton::clicked, this, [this] {
      const QString code = code_->text ().trimmed ();
      static const QRegularExpression valid (QStringLiteral ("^[a-z]{2,3}([_-][A-Za-z]{2,4})?$"));
      if (!valid.match (code).hasMatch () || code == QLatin1String ("en")) {
         result_->setText (T ("Type the language's code: two or three small letters (it, pt, pl), and the country if it matters (pt_BR)."));
         return;
      }
      const QString path = createFile (code, name_->text ().trimmed ().isEmpty () ? code : name_->text ().trimmed ());
      result_->setText (path.isEmpty () ? T ("Could not write the file in %1").arg (QDir::toNativeSeparators (I18n::userFolder ()))
                                        : T ("Ready: %1. Fill it, then choose the language in View › Language (and restart).")
                                                .arg (QDir::toNativeSeparators (path)));
      if (!path.isEmpty ()) {
         QDesktopServices::openUrl (QUrl::fromLocalFile (I18n::userFolder ()));
      }
   });
   connect (folder, &QPushButton::clicked, this, [] {
      QDir ().mkpath (I18n::userFolder ());
      QDesktopServices::openUrl (QUrl::fromLocalFile (I18n::userFolder ()));
   });
   connect (close, &QPushButton::clicked, this, &QDialog::accept);
   refill ();
}

QString TranslateDialog::createFile (const QString &code, const QString &name)
{
   QDir ().mkpath (I18n::userFolder ());
   const QString path = QDir (I18n::userFolder ()).filePath (code + QStringLiteral (".tsv"));
   if (!I18n::writeTemplate (path, code, name)) {
      return {};
   }
   refill ();
   return path;
}

void TranslateDialog::refill ()
{
   const int total = std::max (1, I18n::tableSize ());
   std::vector<std::pair<QString, QString>> rows;
   for (const I18n::Language &l : I18n::languages ()) {
      rows.emplace_back (l.code, l.name);
   }
   // Files for languages not yet in the list (made in this session).
   for (const QString &path : I18n::userFiles ()) {
      const QString code = QFileInfo (path).completeBaseName ();
      if (std::none_of (rows.begin (), rows.end (), [&] (const auto &r) { return r.first == code; })) {
         rows.emplace_back (code, code);
      }
   }
   table_->setRowCount (static_cast<int> (rows.size ()));
   for (int r = 0; r < static_cast<int> (rows.size ()); ++r) {
      const QString &code = rows[static_cast<size_t> (r)].first;
      const int done = I18n::countFor (code);
      const bool builtIn = r < 5;
      const QStringList cells {rows[static_cast<size_t> (r)].second, code,
                               QStringLiteral ("%1 %  (%2 / %3)").arg (QLocale ().toString (100.0 * done / total, 'f', 0)).arg (done).arg (total),
                               builtIn ? T ("in the program") : T ("translations folder")};
      for (int c = 0; c < cells.size (); ++c) {
         table_->setItem (r, c, new QTableWidgetItem (cells[c]));
      }
   }
}
