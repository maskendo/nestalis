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
   DecimalSpinBox *rate_ {nullptr}, *setup_ {nullptr}, *perBend_ {nullptr};
};

/// The K factor from a test strip: its length before, its legs after one bend.
class KFactorDialog : public QDialog
{
   Q_OBJECT

public:
   KFactorDialog (double thickness, double radius, QWidget *parent = nullptr);

   double kFactor () const { return k_; }
   void setMeasures (double flat, double legA, double legB, double angle, bool outside = true);

private:
   void recompute ();

   DecimalSpinBox *thickness_ {nullptr}, *radius_ {nullptr}, *angle_ {nullptr}, *flat_ {nullptr}, *legA_ {nullptr}, *legB_ {nullptr};
   QComboBox *outside_ {nullptr};
   QLabel *result_ {nullptr};
   class QPushButton *ok_ {nullptr};
   double k_ {0.0};
};
