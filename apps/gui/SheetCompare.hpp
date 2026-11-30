#pragma once
#include "QuoteDialog.hpp"
#include "Stock.hpp"

#include "nestalis/NestingSolver.hpp"

#include <QDialog>
#include <QRectF>

#include <atomic>
#include <thread>
#include <vector>

class QLabel;
class QPushButton;
class QTableWidget;

/// A sheet the job could be nested on: a commercial format, the current size, or an entry of
/// the stock (a whole sheet or a remnant of the job's material).
struct SheetCandidate {
   QString name;
   double width {0.0}, height {0.0}; ///< mm
   bool current {false}; ///< the size the job has now
   bool fromStock {false};
   StockItem stock; ///< the stock entry, when fromStock (its quantity is how many there are)
};

/// The job nested (first layout, no optimisation) on one candidate.
struct SheetResult {
   bool done {false};
   int sheets {0};
   int missing {0}; ///< parts that do not fit on it
   double utilization {0.0}; ///< area of the parts / area of the sheets used (0..1)
   double kg {0.0}; ///< material of the sheets used
   double cost {0.0}; ///< what that material costs
   double remnant {0.0}; ///< mm of the last sheet's length left free
};

/**
 * Which sheet suits the job? The job is nested on each candidate (commercial formats, the
 * current size and what the stock has of the job's material), one after the other in the
 * background, and compared: sheets, parts that do not fit, utilisation, kilos and cost of the
 * material, remnant. The cheapest, the one with the least waste and the stock entries that
 * have too few sheets are marked. "Use this sheet" takes its size (and, from the stock, its
 * material).
 */
class SheetCompareDialog : public QDialog
{
   Q_OBJECT

public:
   /// @p zones: the zones of the job's sheet to keep free (SheetZones), cut to each format.
   SheetCompareDialog (std::vector<nestalis::Part> parts, nestalis::NestConfig config, Material material,
                       std::vector<SheetCandidate> candidates, QWidget *parent = nullptr, std::vector<QRectF> zones = {});
   ~SheetCompareDialog () override;

   const std::vector<SheetCandidate> &candidates () const { return candidates_; }
   const std::vector<SheetResult> &results () const { return results_; }
   bool finished () const { return doneCount_ == static_cast<int> (candidates_.size ()); }
   /// The candidate picked with "Use this sheet", or nullptr.
   const SheetCandidate *chosen () const;
   /// The best candidate: every part fits, then the cheapest material, then the fewest sheets.
   int best () const;
   QTableWidget *table () const { return table_; }

signals:
   void allDone ();

private:
   void showResult (int index);
   void updateNotes ();

   std::vector<nestalis::Part> parts_;
   nestalis::NestConfig config_;
   std::vector<QRectF> zones_;
   Material material_;
   std::vector<SheetCandidate> candidates_;
   std::vector<SheetResult> results_;
   int doneCount_ {0};
   std::atomic<bool> stop_ {false};
   std::thread worker_;
   QTableWidget *table_ {nullptr};
   QLabel *status_ {nullptr};
   QPushButton *use_ {nullptr};
   int chosen_ {-1};
};
