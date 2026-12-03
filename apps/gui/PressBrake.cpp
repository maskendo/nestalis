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
   form->addRow (T ("K factor"), k_);
   form->addRow (QString (), check_);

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
   for (DecimalSpinBox *b : {v_, length_, force_, radius_, k_}) {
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
   figures_->setText (text);
}
