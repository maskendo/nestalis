#pragma once
#include "nestalis/PostProcessor.hpp"

#include <QDialog>
#include <QJsonObject>
#include <QString>

#include <functional>
#include <vector>

class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPlainTextEdit;
class QPushButton;
class QSpinBox;
class QTabWidget;
class QTimer;

enum class MachineKind;

/// The postprocessors: the built-in ones and the user's own (kept in the settings, and
/// exchangeable as .json files).
namespace Posts
{
std::vector<nestalis::PostProcessor> all ();
std::vector<nestalis::PostProcessor> custom ();
void setCustom (const std::vector<nestalis::PostProcessor> &posts);
/// By id; the generic ISO one if there is no such postprocessor.
nestalis::PostProcessor find (const QString &id);
bool isBuiltIn (const QString &id);
QJsonObject toJson (const nestalis::PostProcessor &post);
nestalis::PostProcessor fromJson (const QJsonObject &json);
/// The usual control for a kind of machine (what a typical machine of that kind starts with).
QString suggestedFor (MachineKind kind);
/// What the check of a program found, in the language of the interface (one line, or a few).
QString checkSummary (const nestalis::PostProcessor::Check &check);
/// A new postprocessor of one's own, learned from a program of the machine (kept with the others).
/// Returns its id, or an empty string and why not in @p error. @p report: what was found, in words.
QString learnFromFile (const QString &path, QString *report, QString *error);
} // namespace Posts

/**
 * Postprocessors: pick the one of your machine's control, see the program it writes for the job
 * on screen, or make your own from a copy of any of them (line numbers, comments, beam codes,
 * dwell, arcs, kerf on the control, Z axis, start and end of the program...).
 */
class PostDialog : public QDialog
{
   Q_OBJECT

public:
   /// `preview` writes the program of the job on screen with a postprocessor.
   PostDialog (const QString &current, std::function<QString (const nestalis::PostProcessor &)> preview, QWidget *parent = nullptr);
   /// `check` writes, reads back and compares the job's program with its plan (PostProcessor::check).
   void setChecker (std::function<nestalis::PostProcessor::Check (const nestalis::PostProcessor &)> check);

   /// The postprocessor chosen with "Use on this machine" (empty if none).
   QString chosen () const { return chosen_; }
   /// The postprocessor shown now, with the edits in the form.
   nestalis::PostProcessor shown () const;
   QString previewText () const;

   // For tests.
   bool select (const QString &id);
   QString duplicateShown ();
   /// Learns a postprocessor from a program file and shows it (the report in @p report, no window).
   QString learnFrom (const QString &path, QString *report = nullptr);
   QString checkText () const;
   QTabWidget *tabs () const { return tabs_; }

private:
   void reload (const QString &select);
   void showPost (int row);
   void fill (const nestalis::PostProcessor &p);
   void edited ();
   void refreshPreview ();
   void saveShown ();

   std::function<QString (const nestalis::PostProcessor &)> writer_;
   std::function<nestalis::PostProcessor::Check (const nestalis::PostProcessor &)> checker_;
   std::vector<QWidget *> fields_; ///< what the user edits (enabled for one's own postprocessors)
   std::vector<nestalis::PostProcessor> posts_;
   int row_ {-1};
   bool filling_ {false};
   QString chosen_;

   QListWidget *list_ {nullptr};
   QLabel *description_ {nullptr};
   QLabel *lock_ {nullptr};
   QWidget *form_ {nullptr};
   QLineEdit *name_ {nullptr};
   QLineEdit *extension_ {nullptr};
   QCheckBox *lineNumbers_ {nullptr};
   QSpinBox *lineStart_ {nullptr};
   QSpinBox *lineStep_ {nullptr};
   QComboBox *comments_ {nullptr};
   QCheckBox *ascii_ {nullptr};
   QSpinBox *decimals_ {nullptr};
   QCheckBox *trimZeros_ {nullptr};
   QCheckBox *twoDigits_ {nullptr};
   QCheckBox *arcs_ {nullptr};
   QDoubleSpinBox *arcTolerance_ {nullptr};
   QCheckBox *machineKerf_ {nullptr};
   QLineEdit *kerfOn_ {nullptr};
   QLineEdit *kerfOff_ {nullptr};
   QLineEdit *beamOn_ {nullptr};
   QLineEdit *beamOff_ {nullptr};
   QSpinBox *powerScale_ {nullptr};
   QLineEdit *markOn_ {nullptr};
   QLineEdit *afterMarks_ {nullptr};
   QCheckBox *pierceDwell_ {nullptr};
   QLineEdit *dwell_ {nullptr};
   QPlainTextEdit *programStart_ {nullptr};
   QPlainTextEdit *setup_ {nullptr};
   QPlainTextEdit *programEnd_ {nullptr};
   QSpinBox *programNumber_ {nullptr};
   QLineEdit *sheetChange_ {nullptr};
   QCheckBox *filePerSheet_ {nullptr};
   QCheckBox *useZ_ {nullptr};
   QDoubleSpinBox *zSafe_ {nullptr};
   QDoubleSpinBox *zDepth_ {nullptr};
   QDoubleSpinBox *zTab_ {nullptr};
   QDoubleSpinBox *plungeFeed_ {nullptr};
   QSpinBox *rpm_ {nullptr};
   QPlainTextEdit *preview_ {nullptr};
   QLineEdit *find_ {nullptr};
   QPushButton *wide_ {nullptr};
   QLabel *previewInfo_ {nullptr};
   QTabWidget *tabs_ {nullptr};
   QSpinBox *lineDigits_ {nullptr};
   QSpinBox *lineWrap_ {nullptr};
   QCheckBox *decimalPoint_ {nullptr};
   QCheckBox *spaces_ {nullptr};
   QCheckBox *crlf_ {nullptr};
   QComboBox *units_ {nullptr};
   QComboBox *coordinates_ {nullptr};
   QComboBox *arcCentre_ {nullptr};
   QCheckBox *modalCodes_ {nullptr};
   QCheckBox *modalCoordinates_ {nullptr};
   QDoubleSpinBox *essiUnit_ {nullptr};
   QLineEdit *markOff_ {nullptr};
   QPlainTextEdit *sheetStart_ {nullptr};
   QPlainTextEdit *sheetEnd_ {nullptr};
   QPlainTextEdit *contourStart_ {nullptr};
   QPlainTextEdit *contourEnd_ {nullptr};
   QPlainTextEdit *holeStart_ {nullptr};
   QPlainTextEdit *holeEnd_ {nullptr};
   QDoubleSpinBox *smallHole_ {nullptr};
   QSpinBox *smallHoleFeed_ {nullptr};
   QLabel *check_ {nullptr};
   QPushButton *duplicate_ {nullptr};
   QPushButton *remove_ {nullptr};
   QTimer *previewTimer_ {nullptr};
};
