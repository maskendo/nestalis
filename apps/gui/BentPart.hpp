#pragma once
#include "nestalis/SheetMetal.hpp"

#include <QDialog>
#include <QStringList>

#include <vector>

class DecimalSpinBox;
class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QSpinBox;
class QTableWidget;
class QWidget;
class View3D;
class ProfileSketch;
class FlatSketch;

/**
 * @brief Bent part wizard: an angle, a channel, a Z, a hat or a tray from the sizes on the drawing
 *        (outside or inside), the sheet's thickness, the inside radius and the K factor; it gives
 *        the exact flat pattern to cut, with its bend lines and angles, and shows it folded.
 */
class BentPartDialog : public QDialog
{
   Q_OBJECT

public:
   enum Kind { Angle, Channel, Zed, Hat, Tray, Custom };

   BentPartDialog (double thickness, double density, QWidget *parent = nullptr);

   /// The flat pattern as a part of the list (copies, name, bend lines and angles).
   nestalis::Part part () const;
   const nestalis::FlatPattern &pattern () const { return pattern_; }
   nestalis::BendSettings settings () const;

   void setKind (Kind kind);
   Kind kind () const;
   /// The sizes A, B, C (mm) of the shape chosen; for a tray: length, width, height.
   void setSizes (const std::vector<double> &sizes);
   void setAngle (double degrees);
   void setDepth (double mm);
   void setSheet (double thickness, double innerRadius, double kFactor);
   void setOutside (bool outside);
   /// Your own profile: the legs and the bend after each one (one fewer).
   void setCustom (const std::vector<double> &legs, const std::vector<double> &angles);
   /// A row of round holes on leg @p leg (0 = A): diameter, how many, mm from each end; count 0: none.
   void setHoles (int leg, double diameter, int count, double fromEnds);
   /// The dimensions drawn on the flat pattern the last time (for the checks).
   QStringList flatDimensions () const;
   View3D *view3D () const { return view_; }

private:
   void kindChanged ();
   void update3D ();
   void fillCustom ();
   nestalis::Profile profile () const;
   void remember () const;
   QString autoName () const;

   double density_;
   QComboBox *kind_ {nullptr};
   ProfileSketch *sketch_ {nullptr};
   QLabel *sizesHint_ {nullptr};
   QWidget *sizesBox_ {nullptr};
   QLabel *sizeLabels_[4] {};
   DecimalSpinBox *sizes_[4] {}; // A, B, C, tray relief
   QLabel *angleLabel_ {nullptr};
   DecimalSpinBox *angle_ {nullptr};
   QLabel *depthLabel_ {nullptr};
   DecimalSpinBox *depth_ {nullptr};
   QWidget *customBox_ {nullptr};
   QTableWidget *customTable_ {nullptr};
   std::vector<double> customLegs_ {40.0, 60.0, 40.0}, customAngles_ {90.0, 90.0};
   QComboBox *measured_ {nullptr};
   DecimalSpinBox *thickness_ {nullptr}, *radius_ {nullptr}, *kFactor_ {nullptr};
   QLineEdit *name_ {nullptr};
   QSpinBox *copies_ {nullptr};
   View3D *view_ {nullptr};
   FlatSketch *flat_ {nullptr};
   QLabel *summary_ {nullptr};
   QCheckBox *holes_ {nullptr};
   QComboBox *holeLeg_ {nullptr};
   DecimalSpinBox *holeDiameter_ {nullptr}, *holeEnds_ {nullptr};
   QSpinBox *holeCount_ {nullptr};
   QWidget *holesRow_ {nullptr};
   QPushButton *ok_ {nullptr};
   nestalis::FlatPattern pattern_;
   bool loading_ {true};
   bool nameTouched_ {false};
};
