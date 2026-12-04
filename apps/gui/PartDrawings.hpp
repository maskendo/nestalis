#pragma once
#include "nestalis/Part.hpp"

#include <QString>

#include <vector>

/**
 * @brief Part drawings: a PDF with a dimensioned drawing of each part, as a workshop or a customer
 *        expects one: the part at a standard scale, its overall size, its holes numbered with a
 *        table of their positions and diameters, its bend lines, and a title block (part, quantity,
 *        material, thickness, order, customer, weight, cut length, date).
 */
namespace PartDrawings
{
struct Input {
   std::vector<nestalis::Part> parts;
   QString job, order, customer, material, batch;
   double thickness {2.0}; ///< mm
   double density {7.85}; ///< g/cm³
};

/// One hole of a part as the drawing gives it: its centre from the part's lower left corner (mm, Y up).
struct Hole {
   double x {0.0}, y {0.0};
   double diameter {0.0}; ///< round ones; 0 for any other shape
   double width {0.0}, height {0.0}; ///< its size
};

/// The holes of @p part, from the lower left corner of its outline, left to right and bottom to top.
std::vector<Hole> holes (const nestalis::Part &part);
/// The standard scale (1:1, 1:2, 1:5, 2:1...) that fits @p width × @p height mm in @p room mm.
double scaleFor (double width, double height, double roomWidth, double roomHeight);
/// "1:5", "2:1".
QString scaleText (double scale);

bool writePdf (const QString &path, const Input &input);
} // namespace PartDrawings
