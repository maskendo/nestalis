#pragma once
#include "MachineDialog.hpp"
#include "nestalis/CutTable.hpp"

#include <QDialog>
#include <QString>

#include <optional>
#include <vector>

class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;
class QTableWidget;

/**
 * The cutting tables of the program: the typical ones (built in, read only) and the workshop's own
 * (copied from one of those and adjusted, or brought from a CSV file), kept in the settings.
 * A machine follows one of them (MachineProfile::cutTable): its speed, pierce, kerf, lead-in,
 * power and gas are then those of the job's material and thickness.
 */
namespace CutTables
{
/// Built in first, then one's own.
std::vector<nestalis::CutTable> all ();
std::vector<nestalis::CutTable> own ();
void setOwn (const std::vector<nestalis::CutTable> &tables);
/// Empty if there is none with that id.
std::optional<nestalis::CutTable> find (const QString &id);
/// A machine's own speed, pierce, kerf… (what a cutting table sets), to keep or put back.
nestalis::CutSetting ownSettings (const nestalis::CutParams &params);
bool builtIn (const QString &id);
/// A new id for a table of one's own.
QString newId ();

/// The table's name in the user's language (built-in names are translated).
QString name (const nestalis::CutTable &table);
QString materialName (nestalis::MaterialFamily family);
/// "fiber" -> "Fibre laser"…
QString processName (const std::string &process);
std::string processOf (MachineKind kind);

/// What the table gives, in words: "3.5 mm, between 3 and 4 mm: 3 487 mm/min, O2 at 0.7 bar,
/// pierce 0.45 s, kerf 0.17 mm"; or why it gives nothing.
QString describe (const nestalis::CutTable &table, const QString &material, double thickness);

/**
 * Puts on the machine what its table says for this material and thickness. The machine's own
 * values are kept aside the first time (MachineProfile::own) and put back when the table has
 * nothing for this material or thickness, or the machine stops following a table: never the
 * values of another material. True if the table's values are on; @p status says what, in words.
 */
bool applyTo (MachineProfile &machine, const QString &material, double thickness, QString *status = nullptr);
} // namespace CutTables

/**
 * @brief «Cutting tables»: the typical tables and the workshop's own, row by row (material,
 *        thickness, speed, pierce, kerf, lead-in, power, gas, pressure, holes to drill), with a
 *        try-out for the job's material, CSV in and out, and the table the machine follows.
 */
class CutTableDialog : public QDialog
{
   Q_OBJECT

public:
   /// @p machineTable: the table the machine follows (selected on opening).
   CutTableDialog (const QString &machineTable, const QString &material, double thickness, QWidget *parent = nullptr);

   /// The table chosen with «Use for this machine» (empty: none; unchanged if not pressed).
   QString chosen () const { return chosen_; }
   bool choseTable () const { return choseTable_; }

   // For tests.
   void select (const QString &id);
   QString current () const { return current_; }
   QTableWidget *grid () const { return grid_; }
   QString tryText () const;
   void duplicateCurrent ();
   bool importCsv (const QString &path, QString *error = nullptr);
   bool exportCsv (const QString &path) const;
   void useForMachine ();
   /// Saves what was edited in the table shown (one's own); false and why if a cell is wrong.
   bool store (QString *error = nullptr);

   /// Closing the window (Esc, its ×) keeps what was edited too, as Close does.
   void reject () override;

private:
   void fillList ();
   void showTable (const QString &id);
   void addRow (const nestalis::CutSetting &s);
   void updateTry ();
   bool read (nestalis::CutTable &table, QString *error) const;

   QString current_;
   QString chosen_;
   bool choseTable_ {false};
   bool filling_ {false};
   QListWidget *list_ {nullptr};
   QLineEdit *name_ {nullptr};
   QComboBox *process_ {nullptr};
   QTableWidget *grid_ {nullptr};
   QLabel *readOnly_ {nullptr};
   QPushButton *addRow_ {nullptr};
   QPushButton *removeRow_ {nullptr};
   QPushButton *remove_ {nullptr};
   QComboBox *tryMaterial_ {nullptr};
   QDoubleSpinBox *tryThickness_ {nullptr};
   QLabel *tryResult_ {nullptr};
   QPushButton *use_ {nullptr};
   QString machineTable_;
};
