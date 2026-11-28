#pragma once
#include "ManualLayout.hpp"

#include <QString>

#include <vector>

/**
 * Sticker labels for the cut parts, as a PDF for A4 sheets of 3 x 8 labels of 70 x 37 mm (the
 * usual Apli 1273 / Avery 3474 format). Each label: the number of the part (as on the work
 * sheet), its name and size, the sheet it comes from, the job and material, and a Code 128
 * barcode ("P12-C3-07": part 12, sheet 3, unit 7).
 */
namespace Labels
{
struct Input {
   const ManualLayout *layout {nullptr};
   bool perPiece {true}; ///< one label per unit cut; otherwise one per kind of part, with its quantity
   QString job;
   QString material;
};

/// Number of each part (index in the layout's parts) on the drawings: 1, 2... in list order; 0 if not placed.
std::vector<int> partNumbers (const ManualLayout &layout);

/// Code 128 (set B) modules for `text`, quiet zones not included: true is a bar. Characters
/// outside printable ASCII are replaced with '?'.
std::vector<bool> code128 (const QString &text);

/// How many labels the PDF will have.
int count (const Input &input);
bool writePdf (const QString &path, const Input &input);
} // namespace Labels
