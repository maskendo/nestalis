#pragma once
#include "MachineDialog.hpp"
#include "ManualLayout.hpp"
#include "nestalis/CutPlan.hpp"
#include "nestalis/SheetMetal.hpp"

#include <QDialog>
#include <QString>

#include <vector>

class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QLineEdit;
class QTableWidget;

/// Sheet material: what the parts are made of and what it costs.
struct Material {
   QString name;
   double density {7.85}; ///< g/cm³
   double thickness {2.0}; ///< mm
   double pricePerKg {1.2}; ///< €/kg
};

struct QuoteSettings {
   QString job;
   Material material;
   bool wholeSheets {true}; ///< Charge whole sheets, or only the length used of the last one.
   double marginPct {20.0};
   double pricePerBend {0.0}; ///< € per bend at the press brake (0: bending is not quoted)
   /// The press brake's time and rate (Cut › Press brake): set-ups and bends costed by the hour.
   nestalis::PressBrake press;
};

/// One line of the quote: one kind of part.
struct QuoteLine {
   int part {-1}; ///< index in the layout's parts
   QString name;
   int quantity {0};
   double unitKg {0.0};
   double unitMaterial {0.0}; ///< € per unit, before margin
   double unitMachine {0.0};
   int bends {0}; ///< bends of one unit (its bend lines with an angle)
   double unitBending {0.0}; ///< € per unit, before margin
   double unitPrice {0.0}; ///< € per unit, margin included
   double total {0.0};
};

struct Quote {
   std::vector<QuoteLine> lines;
   int sheets {0};
   double sheetKg {0.0}; ///< one whole sheet
   double materialKg {0.0}; ///< charged
   double partsKg {0.0};
   double materialCost {0.0};
   double machineSeconds {0.0};
   double machineCost {0.0};
   int bends {0}; ///< every bend of every part placed
   double bendingCost {0.0};
   double bendingSeconds {0.0}; ///< at the press brake: a set-up for each kind of part that bends, and each bend
   int bendSetups {0};
   double subtotal {0.0};
   double margin {0.0};
   double total {0.0};
   double utilization {0.0}; ///< parts area / charged area
   int unplaced {0}; ///< copies asked for and not on the sheets (not quoted)
};

namespace Quoting
{
/// Typical sheet materials (density in g/cm³, rough prices in €/kg).
const std::vector<Material> &materials ();

QuoteSettings loadSettings ();
void saveSettings (const QuoteSettings &settings);

/**
 * Prices the layout: material by weight, machine time by the cutting plan; both shared out
 * among the parts (material by area, machine by the time spent cutting each one).
 */
Quote compute (const ManualLayout &layout, const std::vector<nestalis::CutSheetPlan> &plans,
               const std::vector<std::vector<int>> &itemsOf, const nestalis::CutParams &machine, const QuoteSettings &settings);

/// A4 PDF: summary, the table of parts and a drawing of every sheet with the parts numbered.
bool writePdf (const QString &path, const ManualLayout &layout, const Quote &quote, const QuoteSettings &settings,
               const MachineProfile &machine, const std::vector<nestalis::CutSheetPlan> &plans);
} // namespace Quoting

/// Dialog to set the material and the margin, see the quote and export it as PDF.
class QuoteDialog : public QDialog
{
   Q_OBJECT

public:
   QuoteDialog (const ManualLayout &layout, const std::vector<nestalis::CutSheetPlan> &plans,
                const std::vector<std::vector<int>> &itemsOf, const MachineProfile &machine, const nestalis::CutParams &params,
                QWidget *parent = nullptr);

   const Quote &quote () const { return quote_; }
   QuoteSettings settings () const;
   /// Writes the PDF (also what the button does after asking for a file name).
   bool exportPdf (const QString &path);

private:
   void recompute ();
   void onMaterialChosen (int index);

   const ManualLayout &layout_;
   // Copies: the dialog must not depend on how long the caller keeps its own.
   std::vector<nestalis::CutSheetPlan> plans_;
   std::vector<std::vector<int>> itemsOf_;
   MachineProfile machine_;
   nestalis::CutParams params_;
   Quote quote_;

   QLineEdit *job_ {nullptr};
   QComboBox *material_ {nullptr};
   QDoubleSpinBox *density_ {nullptr};
   QDoubleSpinBox *thickness_ {nullptr};
   QDoubleSpinBox *price_ {nullptr};
   QDoubleSpinBox *bendPrice_ {nullptr};
   QComboBox *charge_ {nullptr};
   QDoubleSpinBox *margin_ {nullptr};
   QLabel *summary_ {nullptr};
   QLabel *total_ {nullptr};
   QLabel *warning_ {nullptr};
   QTableWidget *table_ {nullptr};
   bool filling_ {false};
};
