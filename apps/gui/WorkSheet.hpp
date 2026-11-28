#pragma once
#include "MachineDialog.hpp"
#include "ManualLayout.hpp"

#include <QDate>
#include <QString>

#include <vector>

/**
 * Work sheet ("hoja de taller") for the machine operator, as an A4 landscape PDF:
 *  - a first page with the job, the machine settings, the sheets (time, cut, remnant) and the
 *    parts list with the number each part has on the drawings, plus checks before starting;
 *  - one page per sheet: the sheet drawn to scale with the parts numbered, the pierce points,
 *    where the job starts, the micro-joints and the remnant; the parts to collect from it and a
 *    check list with room for the operator's signature.
 */
namespace WorkSheet
{
struct Input {
   const ManualLayout *layout {nullptr};
   const std::vector<nestalis::CutSheetPlan> *plans {nullptr};
   std::vector<double> remnants; ///< per sheet, X (mm) where the remnant starts, or < 0
   MachineProfile machine;
   nestalis::CutParams params; ///< as used for the plan
   QString job; ///< name of the job (project file, or the quote's job name)
   QString material; ///< "Acero S235 · 2 mm"...
   QString program; ///< file name of the G-code, if known
   // The work order (File › Job details).
   QString order;
   QString customer;
   QDate due;
   QString notes; ///< for the operator
   QString batch; ///< heat or batch number of the material
   std::vector<QString> sheetPrograms; ///< per sheet, the program the operator loads for it
};

bool writePdf (const QString &path, const Input &input);
} // namespace WorkSheet
