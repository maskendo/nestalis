#pragma once
#include "ManualText.hpp"
#include "nestalis/ManualAssistant.hpp"
#include "nestalis/PostProcessor.hpp"

#include <QDialog>
#include <QString>

#include <atomic>
#include <functional>
#include <memory>
#include <optional>

class LanguageModel;
class QComboBox;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QProgressBar;
class QPushButton;
class QTableWidget;
class QThread;

/**
 * @brief «Read a manual»: the manual of the machine's control (PDF or text) is read by the rules
 *        and, if one is chosen, by an AI model on this computer. What it says about how the
 *        control wants its programs is shown with the page and the words of the manual, to check
 *        and accept one by one; the accepted findings make a postprocessor of one's own.
 */
class ManualDialog : public QDialog
{
   Q_OBJECT

public:
   /// Makes the model that reads (null, and why, if it cannot); the saved choice by default.
   using Engine = std::function<std::unique_ptr<LanguageModel> (QString *error)>;

   explicit ManualDialog (QWidget *parent = nullptr);
   ~ManualDialog () override;

   /// Reads the text of a manual; false (and the reason shown) if it has none.
   bool openManual (const QString &path);
   void startReading ();
   void stopReading ();
   bool reading () const;
   /// Makes the postprocessor from the findings ticked; its id (empty if it could not).
   QString createPost ();

   // For tests.
   void setEngine (Engine engine, const QString &name);
   const nestalis::ManualAssistant::Result &result () const { return result_; }
   QTableWidget *table () const { return table_; }
   QString statusText () const;
   QString infoText () const;
   QString pageText () const;
   QString created () const { return created_; }
   void setBase (const QString &id);
   void setName (const QString &name);

signals:
   void readingFinished ();

private:
   void showResult ();
   void showPage (int row);
   void refreshEngine ();
   void setBusy (bool busy);
   std::vector<nestalis::ManualAssistant::Evidence> accepted () const;
   nestalis::PostProcessor base () const;

   QString path_;
   ManualText::Result text_;
   nestalis::ManualAssistant::Result result_;
   Engine engine_;
   QString engineName_;
   QThread *worker_ {nullptr};
   std::shared_ptr<std::atomic<bool>> stop_;
   std::optional<nestalis::PostProcessor> learned_; ///< a base learned from a program of the machine
   QString created_;
   bool filling_ {false};

   QLabel *file_ {nullptr};
   QLabel *info_ {nullptr};
   QLabel *engineLabel_ {nullptr};
   QPushButton *read_ {nullptr};
   QPushButton *stopButton_ {nullptr};
   QProgressBar *bar_ {nullptr};
   QLabel *status_ {nullptr};
   QTableWidget *table_ {nullptr};
   QPlainTextEdit *page_ {nullptr};
   QComboBox *base_ {nullptr};
   QLineEdit *name_ {nullptr};
   QPushButton *create_ {nullptr};
   QLabel *summary_ {nullptr};
};
