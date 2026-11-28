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

   /// The postprocessor chosen with "Use on this machine" (empty if none).
   QString chosen () const { return chosen_; }
   /// The postprocessor shown now, with the edits in the form.
   nestalis::PostProcessor shown () const;
   QString previewText () const;

   // For tests.
   bool select (const QString &id);
   QString duplicateShown ();

private:
   void reload (const QString &select);
   void showPost (int row);
   void fill (const nestalis::PostProcessor &p);
   void edited ();
   void refreshPreview ();
   void saveShown ();

   std::function<QString (const nestalis::PostProcessor &)> writer_;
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
   QLabel *previewInfo_ {nullptr};
   QPushButton *duplicate_ {nullptr};
   QPushButton *remove_ {nullptr};
   QTimer *previewTimer_ {nullptr};
};
