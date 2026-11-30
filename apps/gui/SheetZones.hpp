#pragma once
#include "nestalis/io/SvgParser.hpp"

#include <QDialog>
#include <QRectF>

#include <vector>

class QLabel;
class QTableWidget;
class ZonePicture;

/**
 * @brief Zones of the sheet to keep free: the clamps that hold it, a damaged or marked spot, a
 *        corner already used. No part goes there, on any sheet of the job; the parts keep the
 *        margin from them as from the edge, and the skeleton cut goes round them.
 *
 * In mm from the top-left corner of the sheet (as the view: Y down). The engine sees them as
 * holes of the sheet.
 */
namespace SheetZones
{
/// The sheet of @p width × @p height mm with @p zones as holes (merged where they overlap, cut
/// to the sheet; the parts of a zone off the sheet are dropped).
nestalis::Bin bin (double width, double height, const std::vector<QRectF> &zones);

/// Area of the sheet (mm²) the zones take, overlaps counted once.
double area (double width, double height, const std::vector<QRectF> &zones);
} // namespace SheetZones

/**
 * @brief Draws and types the zones to keep free: drag on the sheet to draw one, drag one to move
 *        it, Delete removes the selected one; the table takes exact numbers. Strips along an edge
 *        (where the clamps are) in one click.
 */
class SheetZonesDialog : public QDialog
{
   Q_OBJECT

public:
   SheetZonesDialog (double width, double height, double margin, std::vector<QRectF> zones, QWidget *parent = nullptr);

   std::vector<QRectF> zones () const { return zones_; }

   /// Adds a strip along an edge: 0 left, 1 right, 2 top, 3 bottom (@p depth mm into the sheet).
   void addStrip (int edge, double depth);

private:
   void fillTable ();
   void select (int index);
   void changed ();

   double width_, height_;
   std::vector<QRectF> zones_;
   int selected_ {-1};
   ZonePicture *picture_ {nullptr};
   QTableWidget *table_ {nullptr};
   QLabel *summary_ {nullptr};
   bool filling_ {false};
};
