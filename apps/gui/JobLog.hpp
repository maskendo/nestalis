#pragma once
#include <QDateTime>
#include <QDialog>
#include <QString>

#include <functional>
#include <vector>

class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QTableWidget;

/// One job that left Nestalis for the machine: exported, left in its folder, or sent to it.
struct JobRecord {
   QDateTime when;
   QString job; ///< project name (or program file)
   QString order; ///< work order
   QString customer;
   QString projectPath; ///< to open it again (may be empty)
   QString material;
   QString machine;
   QString post; ///< postprocessor
   int sheets {0};
   int parts {0};
   double seconds {0.0}; ///< machine time, estimated
   double cost {0.0}; ///< machine cost, €
   QString destination; ///< "File …", "Folder …", "Virtual GRBL machine"… (as shown, in the language of the time)
   QString result; ///< "Exported", "Finished", "Stopped at line…"
   bool done {true}; ///< false: the machine did not finish it
};

/// The log of jobs, kept in a JSON file in the user's application data (registro.json).
namespace JobLog
{
QString path ();
std::vector<JobRecord> load ();
bool save (const std::vector<JobRecord> &records);
bool append (const JobRecord &record);
/// The records as CSV, the way Excel opens them in this locale (";" and decimal comma in Spanish).
QByteArray csv (const std::vector<JobRecord> &records);
} // namespace JobLog

/**
 * The job log: what was cut, when, on which machine, with which material, how long it took and
 * what it cost. Filters by month and by text, with the totals of what is shown; opens the
 * project of a job again, exports to CSV, and deletes entries.
 */
class JobLogDialog : public QDialog
{
   Q_OBJECT

public:
   explicit JobLogDialog (std::function<void (const QString &projectPath)> openProject, QWidget *parent = nullptr);
   void reload ();
   int shownCount () const;
   QString totalsText () const;
   void setMonth (int index); ///< 0: all
   void setFilter (const QString &text);
   bool exportCsv (const QString &path) const;

private:
   void refresh ();
   std::vector<int> shown () const; ///< indices into records_, newest first

   std::function<void (const QString &)> openProject_;
   std::vector<JobRecord> records_;
   QComboBox *month_ {nullptr};
   QLineEdit *filter_ {nullptr};
   QTableWidget *table_ {nullptr};
   QLabel *totals_ {nullptr};
   class JobLogChart *chart_ {nullptr};
   QPushButton *open_ {nullptr};
   QPushButton *remove_ {nullptr};
   std::vector<int> rows_; ///< record index of each table row
};
