#pragma once
#include <QDialog>
#include <QString>

class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QTableWidget;
class QTextBrowser;

/// What the program and the computer are: for a report, About and the checks.
namespace Community
{
QString version (); ///< "0.2.0", or "dev"
/// The project's web page and where problems go (set when building: NESTALIS_HOMEPAGE,
/// NESTALIS_ISSUES_URL); empty when not set.
QString homepage ();
QString issuesUrl ();
/// Where people who want to can support the project (NESTALIS_DONATE_URL); empty when not set.
QString donateUrl ();
/// Program, Qt, system, language, theme and screen: a few lines of plain text.
QString systemInfo ();
/// The part of CHANGELOG.md about @p version (its "## version" section), in Markdown.
QString changes (const QString &version);
/// Every section of CHANGELOG.md newer than @p seen, up to @p upTo, newest first: what changed
/// for someone who updates from @p seen (several versions at once, if they skipped some).
QString changesSince (const QString &seen, const QString &upTo);
/// -1, 0 or 1 as version @p a is older than, the same as or newer than @p b ("0.10.0" > "0.9.2").
int compareVersions (const QString &a, const QString &b);
/// The whole of THIRD_PARTY_NOTICES.md.
QString thirdPartyNotices ();
/// True once for each new version (and not the first time the program is run): then «What's new» shows.
/// @p previous gets the version that was run before (empty if unknown).
bool firstRunOfThisVersion (QString *previous = nullptr);
} // namespace Community

/**
 * @brief Help › Report a problem: what happened, in the user's words, with the details of the
 *        program and the computer, as a text to paste in the project's issue tracker or an email.
 */
class ReportDialog : public QDialog
{
   Q_OBJECT

public:
   /// @p context: a few lines about the job open (machine, sheet, parts), without names.
   ReportDialog (const QString &context, QWidget *parent = nullptr);

   QString report () const;
   void setDescription (const QString &what, const QString &expected);

signals:
   /// Save a copy of the job open, to attach to the report.
   void saveProjectCopy ();

private:
   QPlainTextEdit *what_ {nullptr}, *expected_ {nullptr};
   QString context_;
   QLabel *copied_ {nullptr};
};

/// Help › What's new: this version's changes (from CHANGELOG.md).
class WhatsNewDialog : public QDialog
{
   Q_OBJECT

public:
   /// @p since: the version the user had before (every newer one is shown); empty: this version only.
   explicit WhatsNewDialog (QWidget *parent = nullptr, const QString &since = QString ());
   QTextBrowser *browser () const { return browser_; }

private:
   QTextBrowser *browser_ {nullptr};
};

/**
 * @brief View › Language › Translate Nestalis: how far each language goes, and a file to translate
 *        into a new one (or to complete one), read by the program from its translations folder.
 */
class TranslateDialog : public QDialog
{
   Q_OBJECT

public:
   explicit TranslateDialog (QWidget *parent = nullptr);
   /// Writes the file for @p code (@p name in its own language) into the translations folder.
   QString createFile (const QString &code, const QString &name);

private:
   void refill ();

   QTableWidget *table_ {nullptr};
   QLineEdit *code_ {nullptr}, *name_ {nullptr};
   QLabel *result_ {nullptr};
};
