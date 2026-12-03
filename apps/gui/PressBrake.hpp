#pragma once
#include "nestalis/SheetMetal.hpp"

#include <QDialog>

class DecimalSpinBox;
class QCheckBox;
class QComboBox;
class QLabel;

/// The press brake the bent parts go to, and how it bends (kept in the settings).
struct PressBrakeSettings {
   nestalis::PressBrake press;
   double innerRadius {-1.0}; ///< mm; below 0: the thickness (the 3D view's, the wizard's...)
   double kFactor {0.33};
   bool check {true}; ///< check each bend's length and force against it (F8)

   static PressBrakeSettings load ();
   void save () const;
   nestalis::BendSettings bend (double thickness) const;
};

/**
 * @brief Machine › Press brake: the V die, the longest bend, the force, the material's tensile
 *        strength, the inside radius and the K factor; what they give for the job's thickness.
 */
class PressBrakeDialog : public QDialog
{
   Q_OBJECT

public:
   PressBrakeDialog (double thickness, QWidget *parent = nullptr);

   PressBrakeSettings settings () const;
   void setSettings (const PressBrakeSettings &s);

private:
   void updateFigures ();

   double thickness_;
   DecimalSpinBox *v_ {nullptr}, *length_ {nullptr}, *force_ {nullptr}, *tensile_ {nullptr}, *radius_ {nullptr}, *k_ {nullptr};
   QComboBox *material_ {nullptr};
   QCheckBox *check_ {nullptr};
   QLabel *figures_ {nullptr};
};
