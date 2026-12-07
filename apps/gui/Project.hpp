#pragma once
#include "MachineDialog.hpp"

#include <QDate>
#include "ManualLayout.hpp"

#include <QByteArray>
#include <QRectF>
#include <QString>

#include <vector>

/**
 * Everything a job needs to be opened again exactly as it was: the parts list, the sheet, the
 * nesting settings, the layout on the sheets (automatic or placed by hand), the machine and a few
 * view options. Saved as JSON (".nestalis"); coordinates in internal units, so nothing is rounded.
 */
/// What the job is, for the workshop: the work order, the customer, when it is due, and notes
/// for the operator. Used in program names and headers, the work sheet, the labels and the log.
struct JobInfo {
   QString order; ///< work order number ("OT 2024-118")
   QString customer;
   QString name; ///< the job's name; empty: the project file's
   QDate due; ///< delivery date (invalid: none)
   QString notes; ///< for the operator, on the work sheet
   /// Heat or batch number of the material, from its certificate (EN 10204 3.1): it goes on the
   /// work sheet, the labels, the programs and the log, so each part can be traced to its sheet.
   QString batch;
   bool isEmpty () const { return order.isEmpty () && customer.isEmpty () && name.isEmpty () && !due.isValid () && notes.isEmpty () && batch.isEmpty (); }
   bool operator== (const JobInfo &o) const
   {
      return order == o.order && customer == o.customer && name == o.name && due == o.due && notes == o.notes && batch == o.batch;
   }
};

struct ProjectData {
   std::vector<nestalis::Part> parts;
   double sheetWidth {1000.0}, sheetHeight {600.0}, margin {5.0}, spacing {2.0}; ///< mm
   std::vector<QRectF> zones; ///< zones of the sheet to keep free (mm from its top-left corner)
   int rotations {2}; ///< index of the "Giros permitidos" choice
   int optimiseSeconds {0};
   bool manual {false};
   ManualLayout::Snapshot layout;
   bool fromNest {false}, editedByHand {false}, nestCancelled {false};
   QByteArray nestSignature;
   MachineProfile machine;
   bool remnant {false}; ///< remnant line on
   double skeleton {0.0}; ///< the skeleton chopped into pieces of this size (mm); 0 = whole
   bool mark {false}; ///< part numbers engraved
   int cutOrder {0}; ///< nestalis::CutOrder
   bool commonLine {false};
   bool headShield {false}; ///< keep the head away from pieces that may tip
   bool layoutLost {false}; ///< the placement was damaged: only the list of parts could be read
   JobInfo job;
   std::vector<int> cutSheets; ///< the sheets marked as cut (production), by index
   /// The sheet's material (empty in projects of 0.5.1 and before: the one in use is kept).
   QString material;
   double thickness {0.0}, density {0.0}, pricePerKg {0.0};
};

namespace Project
{
/// File extension, without the dot.
inline QString extension ()
{
   return QStringLiteral ("nestalis");
}

QByteArray toJson (const ProjectData &project);
/// On failure returns false and fills `error` (in Spanish, for the user).
bool fromJson (const QByteArray &json, ProjectData &project, QString *error = nullptr);

bool writeFile (const QString &path, const ProjectData &project);
bool readFile (const QString &path, ProjectData &project, QString *error = nullptr);
} // namespace Project
