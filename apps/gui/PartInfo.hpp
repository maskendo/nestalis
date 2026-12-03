#pragma once
#include "QuoteDialog.hpp"

#include "nestalis/CutPlan.hpp"
#include "nestalis/Model3D.hpp"
#include "nestalis/Part.hpp"
#include "nestalis/Polygon.hpp"
#include "nestalis/SheetMetal.hpp"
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
   double innerRadius {-1.0}; ///< the press brake's (below 0: the thickness), for the bends
   double kFactor {0.33};
   double pricePerBend {0.0}; ///< the quote's
   nestalis::PressBrake press; ///< for the force of the bends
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
   int bends {0}; ///< bend lines that fold
   double folded[3] {0.0, 0.0, 0.0}; ///< mm, its size folded (X, Y, Z), when it bends
   double bendingCost {0.0};
   double bendSeconds {0.0}; ///< at the press brake, each piece (without the set-up)
   double bendForce {0.0}; ///< tonnes, of the heaviest bend
   double longestBend {0.0}; ///< mm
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
   /// The part folded along its bend lines (Y up, as the 3D view takes it).
   static nestalis::Solid3D folded (const PartInfoInput &input);
   static nestalis::Solid3D folded (const nestalis::Part &part, const nestalis::BendSettings &bend);

   /// Fills one sheet with copies; returns how many fit (also shown). Called by the button.
   int computePerSheet ();
   void updateUse (); ///< the button that sets the quantity, after a count or a change of sheets
   int perSheet () const { return perSheet_; }
   double sheetUtilisation () const { return utilisation_; }
   /// The quantity picked with "Use", or 0.
   int chosenQuantity () const { return chosen_; }
   /// The part folded, when it bends (shown beside the flat one); null otherwise.
   class View3D *view3D () const { return view3d_; }

private:
   PartInfoInput in_;
   int perSheet_ {-1};
   double utilisation_ {0.0};
   int chosen_ {0};
   std::vector<nestalis::Polygon> placed_;
   class SheetPicture *picture_ {nullptr};
   class View3D *view3d_ {nullptr};
   QLabel *result_ {nullptr};
   QSpinBox *sheets_ {nullptr};
   QPushButton *use_ {nullptr};
};
