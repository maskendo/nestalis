#include "PressBrake.hpp"
#include "DecimalSpinBox.hpp"
#include "I18n.hpp"
#include "Theme.hpp"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLocale>
#include <QPushButton>
#include <QSettings>
#include <QVBoxLayout>

#include <cmath>

using namespace nestalis;

namespace
{
QString T (const char *text)
{
   return I18n::text (text);
}

QString num (double v, int decimals)
{
   return QLocale ().toString (v, 'f', decimals);
}

// Tensile strength of the usual sheets, MPa.
struct Material {
   const char *name;
   double tensile;
};
const Material kMaterials[] = {
   {"Steel S235", 420.0},       {"Steel S355", 510.0},          {"Galvanised steel DX51D", 380.0},
   {"Stainless steel 304", 620.0}, {"Aluminium 5754", 220.0}, {"Aluminium 1050", 110.0},
};
} // namespace

PressBrakeSettings PressBrakeSettings::load ()
{
   QSettings s;
   PressBrakeSettings p;
   p.press.vOpening = s.value (QStringLiteral ("plegadora/v"), 0.0).toDouble ();
   p.press.length = s.value (QStringLiteral ("plegadora/largo"), p.press.length).toDouble ();
   p.press.maxForce = s.value (QStringLiteral ("plegadora/fuerza"), p.press.maxForce).toDouble ();
   p.press.tensile = s.value (QStringLiteral ("plegadora/resistencia"), p.press.tensile).toDouble ();
   p.check = s.value (QStringLiteral ("plegadora/revisar"), true).toBool ();
   p.press.costPerHour = s.value (QStringLiteral ("plegadora/costeHora"), p.press.costPerHour).toDouble ();
   p.press.setupMinutes = s.value (QStringLiteral ("plegadora/preparacion"), p.press.setupMinutes).toDouble ();
   p.press.secondsPerBend = s.value (QStringLiteral ("plegadora/segundosPliegue"), p.press.secondsPerBend).toDouble ();
   p.innerRadius = s.value (QStringLiteral ("part3d/radius"), -1.0).toDouble ();
   p.kFactor = s.value (QStringLiteral ("part3d/k"), 0.33).toDouble ();
   return p;
}

void PressBrakeSettings::save () const
{
   QSettings s;
   s.setValue (QStringLiteral ("plegadora/v"), press.vOpening);
   s.setValue (QStringLiteral ("plegadora/largo"), press.length);
   s.setValue (QStringLiteral ("plegadora/fuerza"), press.maxForce);
   s.setValue (QStringLiteral ("plegadora/resistencia"), press.tensile);
   s.setValue (QStringLiteral ("plegadora/revisar"), check);
   s.setValue (QStringLiteral ("plegadora/costeHora"), press.costPerHour);
   s.setValue (QStringLiteral ("plegadora/preparacion"), press.setupMinutes);
   s.setValue (QStringLiteral ("plegadora/segundosPliegue"), press.secondsPerBend);
   if (innerRadius >= 0.0) {
      s.setValue (QStringLiteral ("part3d/radius"), innerRadius);
   }
   s.setValue (QStringLiteral ("part3d/k"), kFactor);
}

BendSettings PressBrakeSettings::bend (double thickness) const
{
   BendSettings b;
   b.thickness = thickness;
   b.innerRadius = innerRadius;
   b.kFactor = kFactor;
   return b;
}

PressBrakeDialog::PressBrakeDialog (double thickness, QWidget *parent) : QDialog (parent), thickness_ (std::max (0.1, thickness))
{
   setWindowTitle (T ("Press brake"));
   Theme::applyTitleBar (this);

   auto *intro = new QLabel (T ("The press brake the bent parts go to: the bending checks (F8), the part details, the bent part wizard "
                                "and the bending sheet use it."));
   intro->setObjectName (QStringLiteral ("hint"));
   intro->setWordWrap (true);

   auto spin = [] (double lo, double hi, int decimals, const QString &suffix) {
      auto *b = new DecimalSpinBox;
      b->setRange (lo, hi);
      b->setDecimals (decimals);
      b->setSuffix (suffix);
      b->setAlignment (Qt::AlignRight);
      return b;
   };
   v_ = spin (0.0, 400.0, 1, T (" mm"));
   v_->setObjectName (QStringLiteral ("pressV"));
   v_->setSpecialValueText (T ("Auto"));
   v_->setToolTip (T ("Width of the V die's opening; Auto: 6 times the thickness up to 3 mm, 8 times up to 10 mm, 10 times above"));
   length_ = spin (0.0, 20000.0, 0, T (" mm"));
   length_->setObjectName (QStringLiteral ("pressLength"));
   length_->setSpecialValueText (T ("Any"));
   length_->setToolTip (T ("The longest bend it takes: the length of its tools"));
   force_ = spin (0.0, 5000.0, 0, T (" t"));
   force_->setObjectName (QStringLiteral ("pressForce"));
   force_->setSpecialValueText (T ("Any"));
   force_->setToolTip (T ("The most force it presses with"));
   material_ = new QComboBox;
   for (const Material &m : kMaterials) {
      material_->addItem (T (m.name), m.tensile);
   }
   material_->addItem (T ("Other"));
   tensile_ = spin (10.0, 3000.0, 0, T (" MPa"));
   tensile_->setObjectName (QStringLiteral ("pressTensile"));
   tensile_->setToolTip (T ("The material's tensile strength (Rm): the force grows with it"));
   radius_ = spin (0.0, 200.0, 2, T (" mm"));
   radius_->setToolTip (T ("Inside radius of the bends; air bending leaves about a sixth of the V"));
   auto *fromV = new QPushButton (T ("From the V"));
   fromV->setToolTip (T ("Sets the radius air bending leaves over the V: V / 6"));
   k_ = spin (0.0, 0.5, 2, QString ());
   k_->setSingleStep (0.01);
   k_->setToolTip (T ("Where the bend neither stretches nor shrinks, as a share of the thickness from the inside"));
   check_ = new QCheckBox (T ("Check each bend's length and force against it"));
   rate_ = spin (0.0, 1000.0, 2, T (" €/h"));
   rate_->setObjectName (QStringLiteral ("pressRate"));
   rate_->setSpecialValueText (T ("Not costed"));
   rate_->setToolTip (T ("What an hour of the press brake and its operator costs: the quote adds the bending time at this rate"));
   setup_ = spin (0.0, 600.0, 1, T (" min"));
   setup_->setToolTip (T ("Setting it up for each kind of part that bends: tools, backgauge, a first piece checked"));
   perBend_ = spin (0.0, 600.0, 1, T (" s"));
   perBend_->setToolTip (T ("Each bend of each piece: placing it, bending, turning it over"));
   auto *measureK = new QPushButton (T ("Measure…"));
   measureK->setObjectName (QStringLiteral ("measureK"));
   measureK->setToolTip (T ("The K factor of your press brake, from a test strip bent once and measured"));
   connect (measureK, &QPushButton::clicked, this, [this] {
      KFactorDialog dialog (thickness_, radius_->value (), this);
      if (dialog.exec () == QDialog::Accepted) {
         k_->setValue (dialog.kFactor ());
      }
   });
   figures_ = new QLabel;
   figures_->setObjectName (QStringLiteral ("pressFigures"));
   figures_->setWordWrap (true);
   figures_->setTextFormat (Qt::RichText);

   auto *radiusRow = new QHBoxLayout;
   radiusRow->addWidget (radius_, 1);
   radiusRow->addWidget (fromV);
   auto *materialRow = new QHBoxLayout;
   materialRow->addWidget (material_, 1);
   materialRow->addWidget (tensile_);

   auto *form = new QFormLayout;
   form->addRow (T ("V opening"), v_);
   form->addRow (T ("Longest bend"), length_);
   form->addRow (T ("Force"), force_);
   form->addRow (T ("Material"), materialRow);
   form->addRow (T ("Inside radius"), radiusRow);
   auto *kRow = new QHBoxLayout;
   kRow->addWidget (k_, 1);
   kRow->addWidget (measureK);
   form->addRow (T ("K factor"), kRow);
   form->addRow (QString (), check_);
   auto *timeRow = new QHBoxLayout;
   timeRow->addWidget (setup_, 1);
   timeRow->addWidget (new QLabel (T ("a kind of part, and")));
   timeRow->addWidget (perBend_, 1);
   timeRow->addWidget (new QLabel (T ("a bend")));
   form->addRow (T ("Time"), timeRow);
   form->addRow (T ("Cost"), rate_);

   auto *buttons = new QDialogButtonBox (QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
   buttons->button (QDialogButtonBox::Ok)->setText (T ("Save"));
   buttons->button (QDialogButtonBox::Cancel)->setText (T ("Cancel"));
   connect (buttons, &QDialogButtonBox::accepted, this, [this] {
      settings ().save ();
      accept ();
   });
   connect (buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

   auto *layout = new QVBoxLayout (this);
   layout->addWidget (intro);
   layout->addLayout (form);
   layout->addWidget (figures_);
   layout->addStretch ();
   layout->addWidget (buttons);
   setMinimumWidth (520);

   setSettings (PressBrakeSettings::load ());
   connect (material_, QOverload<int>::of (&QComboBox::activated), this, [this] (int i) {
      if (i >= 0 && i < static_cast<int> (std::size (kMaterials))) {
         tensile_->setValue (kMaterials[i].tensile);
      }
   });
   connect (tensile_, QOverload<double>::of (&QDoubleSpinBox::valueChanged), this, [this] (double v) {
      int found = material_->count () - 1;
      for (int i = 0; i < static_cast<int> (std::size (kMaterials)); ++i) {
         if (std::fabs (kMaterials[i].tensile - v) < 0.5) {
            found = i;
            break;
         }
      }
      material_->setCurrentIndex (found);
      updateFigures ();
   });
   connect (fromV, &QPushButton::clicked, this, [this] { radius_->setValue (airBendRadius (settings ().press.vFor (thickness_))); });
   for (DecimalSpinBox *b : {v_, length_, force_, radius_, k_, rate_, setup_, perBend_}) {
      connect (b, QOverload<double>::of (&QDoubleSpinBox::valueChanged), this, [this] { updateFigures (); });
   }
   connect (check_, &QCheckBox::toggled, this, [this] { updateFigures (); });
   updateFigures ();
}

PressBrakeSettings PressBrakeDialog::settings () const
{
   PressBrakeSettings s;
   s.press.vOpening = v_->value ();
   s.press.length = length_->value ();
   s.press.maxForce = force_->value ();
   s.press.tensile = tensile_->value ();
   s.innerRadius = radius_->value ();
   s.kFactor = k_->value ();
   s.check = check_->isChecked ();
   s.press.costPerHour = rate_->value ();
   s.press.setupMinutes = setup_->value ();
   s.press.secondsPerBend = perBend_->value ();
   return s;
}

void PressBrakeDialog::setSettings (const PressBrakeSettings &s)
{
   v_->setValue (s.press.vOpening);
   length_->setValue (s.press.length);
   force_->setValue (s.press.maxForce);
   tensile_->setValue (s.press.tensile);
   radius_->setValue (s.innerRadius >= 0.0 ? s.innerRadius : thickness_);
   k_->setValue (s.kFactor);
   check_->setChecked (s.check);
   rate_->setValue (s.press.costPerHour);
   setup_->setValue (s.press.setupMinutes);
   perBend_->setValue (s.press.secondsPerBend);
   int found = material_->count () - 1;
   for (int i = 0; i < static_cast<int> (std::size (kMaterials)); ++i) {
      if (std::fabs (kMaterials[i].tensile - s.press.tensile) < 0.5) {
         found = i;
         break;
      }
   }
   material_->setCurrentIndex (found);
   updateFigures ();
}

void PressBrakeDialog::updateFigures ()
{
   const PressBrakeSettings s = settings ();
   const double t = thickness_, v = s.press.vFor (t);
   const double perMetre = bendForce (1000.0, t, v, s.press.tensile);
   QString text = T ("For the job's %1 mm sheet:").arg (num (t, 1)) + QStringLiteral ("<br>");
   text += T ("V of %1 mm · radius about %2 mm · flanges of at least %3 mm · %4 t a metre of bend")
              .arg (num (v, 1), num (airBendRadius (v), 1), num (minFlangeFor (v), 1), num (perMetre, 1));
   if (s.press.maxForce > 0.0 && perMetre > 0.0) {
      text += QStringLiteral ("<br>") + T ("At %1 t it bends up to %2 mm in one stroke").arg (num (s.press.maxForce, 0), num (std::min (s.press.length > 0.0 ? s.press.length : 1e9, 1000.0 * s.press.maxForce / perMetre), 0));
   }
   if (v < 6.0 * t - 1e-9 || v > 12.0 * t + 1e-9) {
      text += QStringLiteral ("<br><span style='color:%1'>%2</span>")
                 .arg (Theme::colors ().warning.name (), T ("A V of 6 to 12 times the thickness is usual: this one may mark or crack the sheet, or need much more force"));
   }
   if (s.press.secondsPerBend > 0.0 || s.press.setupMinutes > 0.0) {
      // An example: ten pieces of four bends.
      const double seconds = bendingSeconds (1, 40, s.press);
      text += QStringLiteral ("<br>") + T ("Ten pieces of four bends: about %1 min").arg (num (seconds / 60.0, 0));
      if (s.press.costPerHour > 0.0) {
         text += QStringLiteral (" · ") + T ("%1 €").arg (num (seconds / 3600.0 * s.press.costPerHour, 2));
      }
   }
   figures_->setText (text);
}

// ---------------------------------------------------------------------------------------------
// The K factor from a test strip.

KFactorDialog::KFactorDialog (double thickness, double radius, QWidget *parent) : QDialog (parent)
{
   setWindowTitle (T ("Measure the K factor"));
   Theme::applyTitleBar (this);
   auto *intro = new QLabel (T ("Cut a strip of the sheet, measure it, bend it once at the press brake and measure its two legs. "
                                "From the strip's length before and its legs after, Nestalis works out the K factor of your tools "
                                "and material."));
   intro->setObjectName (QStringLiteral ("hint"));
   intro->setWordWrap (true);
   auto spin = [] (double lo, double hi, int decimals, const QString &suffix, double value) {
      auto *b = new DecimalSpinBox;
      b->setRange (lo, hi);
      b->setDecimals (decimals);
      b->setSuffix (suffix);
      b->setAlignment (Qt::AlignRight);
      b->setValue (value);
      return b;
   };
   thickness_ = spin (0.1, 100.0, 2, T (" mm"), thickness);
   radius_ = spin (0.0, 200.0, 2, T (" mm"), radius);
   angle_ = spin (1.0, 179.0, 1, QStringLiteral ("°"), 90.0);
   flat_ = spin (1.0, 5000.0, 2, T (" mm"), 100.0);
   flat_->setObjectName (QStringLiteral ("kFlat"));
   flat_->setToolTip (T ("The strip's length before bending, across the bend"));
   legA_ = spin (0.1, 5000.0, 2, T (" mm"), 50.0 + thickness);
   legA_->setObjectName (QStringLiteral ("kLegA"));
   legB_ = spin (0.1, 5000.0, 2, T (" mm"), 50.0 + thickness);
   legB_->setObjectName (QStringLiteral ("kLegB"));
   outside_ = new QComboBox;
   outside_->addItem (T ("Outside"));
   outside_->addItem (T ("Inside"));
   outside_->setToolTip (T ("Where the legs were measured: to the outside faces (a calliper over the bend) or the inside ones"));
   result_ = new QLabel;
   result_->setObjectName (QStringLiteral ("kResult"));
   result_->setTextFormat (Qt::RichText);
   result_->setWordWrap (true);

   auto *form = new QFormLayout;
   form->addRow (T ("Thickness"), thickness_);
   form->addRow (T ("Inside radius"), radius_);
   form->addRow (T ("Bend angle"), angle_);
   form->addRow (T ("Strip length"), flat_);
   form->addRow (T ("Leg A"), legA_);
   form->addRow (T ("Leg B"), legB_);
   form->addRow (T ("Legs measured"), outside_);

   auto *buttons = new QDialogButtonBox (QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
   ok_ = buttons->button (QDialogButtonBox::Ok);
   ok_->setText (T ("Use this K"));
   buttons->button (QDialogButtonBox::Cancel)->setText (T ("Cancel"));
   connect (buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
   connect (buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
   auto *layout = new QVBoxLayout (this);
   layout->addWidget (intro);
   layout->addLayout (form);
   layout->addWidget (result_);
   layout->addStretch ();
   layout->addWidget (buttons);
   setMinimumWidth (460);
   for (DecimalSpinBox *b : {thickness_, radius_, angle_, flat_, legA_, legB_}) {
      connect (b, QOverload<double>::of (&QDoubleSpinBox::valueChanged), this, [this] { recompute (); });
   }
   connect (outside_, QOverload<int>::of (&QComboBox::currentIndexChanged), this, [this] { recompute (); });
   recompute ();
}

void KFactorDialog::setMeasures (double flat, double legA, double legB, double angle, bool outside)
{
   flat_->setValue (flat);
   legA_->setValue (legA);
   legB_->setValue (legB);
   angle_->setValue (angle);
   outside_->setCurrentIndex (outside ? 0 : 1);
   recompute ();
}

void KFactorDialog::recompute ()
{
   BendSettings b;
   b.thickness = thickness_->value ();
   b.innerRadius = radius_->value ();
   k_ = kFactorFromTest (flat_->value (), legA_->value (), legB_->value (), angle_->value (), b, outside_->currentIndex () == 0);
   const bool sound = k_ >= 0.0 && k_ <= 0.5;
   QString text = QStringLiteral ("<b>") + T ("K factor: %1").arg (num (k_, 3)) + QStringLiteral ("</b>");
   if (sound) {
      text += QStringLiteral ("<br>") + T ("Bend allowance %1 mm, bend deduction %2 mm at %3°")
                                           .arg (num (bendAllowance (angle_->value (), BendSettings {b.thickness, b.innerRadius, k_}), 2),
                                                num (bendDeduction (angle_->value (), BendSettings {b.thickness, b.innerRadius, k_}), 2),
                                                num (angle_->value (), 0));
   } else {
      text += QStringLiteral ("<br><span style='color:%1'>%2</span>")
                 .arg (Theme::colors ().warning.name (), T ("A K factor lies between 0 and 0.5: check the measures, the angle and the "
                                                            "radius actually bent (about a sixth of the V in air bending)"));
   }
   result_->setText (text);
   ok_->setEnabled (sound);
}
