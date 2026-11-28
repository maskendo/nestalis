#pragma once
#include "QuoteDialog.hpp"

#include "nestalis/CutPlan.hpp"
#include "nestalis/Part.hpp"
#include "nestalis/Polygon.hpp"
#include "nestalis/io/SvgParser.hpp"

#include <QColor>
#include <QDialog>

#include <vector>

class QLabel;
class QPushButton;
class QSpinBox;

/// What the part card needs to know about the job.
struct PartInfoInput {
   nestalis::Part part;
   QColor color;
   Material material; ///< the quote's: weight and cost
   nestalis::CutParams cut; ///< the machine's: time and cost of cutting one
   nestalis::Bin bin; ///< the job's sheet
   nestalis::i64 spacing {0}, margin {0};
   std::vector<double> rotations; ///< the job's allowed rotations
   QString sheetName; ///< "1000 × 600 mm"
};

/// The figures of one part, as worked out for the card.
struct PartFigures {
   double width {0.0}, height {0.0}; ///< mm
   double area {0.0}; ///< mm²
   double cutLength {0.0}; ///< mm: the outline and every hole
   int contours {0}; ///< pierces: the outline and every hole
   double kg {0.0};
   double materialCost {0.0};
   double cutSeconds {0.0};
   double cutCost {0.0};
};

/**
 * The card of a part: its size, area, cut length, pierces, weight and the cost of its material
 * and of cutting it, drawn with its holes. And the question a quote always asks: how many fit
 * on one sheet? It fills an empty sheet of the job with copies of it (same gap, margin and
 * rotations), shows the sheet and offers that quantity, or that times a number of sheets.
 */
class PartInfoDialog : public QDialog
{
   Q_OBJECT

public:
   explicit PartInfoDialog (PartInfoInput input, QWidget *parent = nullptr);

   static PartFigures figures (const PartInfoInput &input);

   /// Fills one sheet with copies; returns how many fit (also shown). Called by the button.
   int computePerSheet ();
   void updateUse (); ///< the button that sets the quantity, after a count or a change of sheets
   int perSheet () const { return perSheet_; }
   double sheetUtilisation () const { return utilisation_; }
   /// The quantity picked with "Use", or 0.
   int chosenQuantity () const { return chosen_; }

private:
   PartInfoInput in_;
   int perSheet_ {-1};
   double utilisation_ {0.0};
   int chosen_ {0};
   std::vector<nestalis::Polygon> placed_;
   class SheetPicture *picture_ {nullptr};
   QLabel *result_ {nullptr};
   QSpinBox *sheets_ {nullptr};
   QPushButton *use_ {nullptr};
};
