#pragma once
#include "MachineDialog.hpp"

#include <QDialog>

#include <vector>

class QTableWidget;
class QPushButton;

/// What the job on screen takes on one machine.
struct MachineResult {
   MachineProfile machine;
   double seconds {0.0};
   double cost {0.0};
   double cutLength {0.0}; ///< mm
   int pierces {0};
   bool current {false}; ///< the machine in use
};

/**
 * The job on screen on every machine of the list: time, cost, metres of cut and pierces, best
 * first, with the fastest and the cheapest marked. "Use this machine" switches to it.
 */
class MachineCompareDialog : public QDialog
{
   Q_OBJECT

public:
   explicit MachineCompareDialog (std::vector<MachineResult> results, QWidget *parent = nullptr);

   /// The machine picked with "Use this machine", or nullptr.
   const MachineResult *chosen () const;
   const std::vector<MachineResult> &results () const { return results_; }
   QTableWidget *table () const { return table_; }

private:
   std::vector<MachineResult> results_; ///< sorted by time
   QTableWidget *table_ {nullptr};
   QPushButton *use_ {nullptr};
   int chosen_ {-1};
};
