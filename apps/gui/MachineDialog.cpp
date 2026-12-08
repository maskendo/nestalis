#include "MachineDialog.hpp"
#include "I18n.hpp"
#include "PostDialog.hpp"
#include "DecimalSpinBox.hpp"
#include "CutTables.hpp"
#include "HelpDialog.hpp"
#include "QuoteDialog.hpp"

#include "Theme.hpp"

#include <QCheckBox>
#include <QComboBox>
#include <QDate>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLineEdit>
#include <QRegularExpression>
#include <QDialogButtonBox>
#include <QGridLayout>
#include <QLabel>
#include <QPushButton>
#include <QScrollArea>
#include <QScreen>
#include <QGuiApplication>
#include <QSettings>
#include <QSpinBox>
#include <QVBoxLayout>

#include <algorithm>

namespace
{
QString T (const char *utf8)
{
   return I18n::text (utf8); // in the language of the interface
}

QDoubleSpinBox *spin (double min, double max, int decimals, double step, const QString &suffix)
{
   auto *s = new DecimalSpinBox;
   s->setRange (min, max);
   s->setDecimals (decimals);
   s->setSingleStep (step);
   s->setSuffix (suffix);
   s->setAlignment (Qt::AlignRight);
   s->setKeyboardTracking (false);
   return s;
}

QVBoxLayout *field (const QString &label, QWidget *editor, const QString &tip)
{
   auto *v = new QVBoxLayout;
   v->setSpacing (4);
   auto *l = new QLabel (label);
   l->setObjectName (QStringLiteral ("fieldLabel"));
   v->addWidget (l);
   v->addWidget (editor);
   editor->setToolTip (tip);
   l->setToolTip (tip);
   return v;
}

MachineProfile make (const char *name, MachineKind kind, double feed, double rapid, double pierce, double leadIn, double kerf, double cost)
{
   MachineProfile m;
   m.name = T (name);
   m.kind = kind;
   m.params.feed = feed;
   m.params.rapid = rapid;
   m.params.pierceSeconds = pierce;
   m.params.leadIn = leadIn;
   m.params.kerf = kerf;
   m.params.costPerHour = cost;
   return m;
}

const char *kindKey (MachineKind k)
{
   switch (k) {
   case MachineKind::FiberLaser: return "fiber";
   case MachineKind::Co2Laser: return "co2";
   case MachineKind::Plasma: return "plasma";
   case MachineKind::OxyFuel: return "oxy";
   case MachineKind::Waterjet: return "water";
   case MachineKind::Router: return "router";
   case MachineKind::Knife: return "knife";
   }
   return "fiber";
}

const std::vector<MachineKind> &kinds ()
{
   static const std::vector<MachineKind> list {MachineKind::FiberLaser, MachineKind::Co2Laser, MachineKind::Plasma, MachineKind::OxyFuel,
                                               MachineKind::Waterjet,   MachineKind::Router,   MachineKind::Knife};
   return list;
}

bool sameParams (const nestalis::CutParams &p, const nestalis::CutParams &q)
{
   return p.feed == q.feed && p.rapid == q.rapid && p.pierceSeconds == q.pierceSeconds && p.leadIn == q.leadIn && p.costPerHour == q.costPerHour
          && p.kerf == q.kerf && p.tabs == q.tabs && p.tabWidth == q.tabWidth && p.tabMinSize == q.tabMinSize
          && p.markHolesBelow == q.markHolesBelow && p.overcut == q.overcut && p.entryOnEdges == q.entryOnEdges && p.leadArc == q.leadArc && p.leadOut == q.leadOut
          && p.cornerLoop == q.cornerLoop && p.cornerLoopAngle == q.cornerLoopAngle
          && p.slatPitch == q.slatPitch && p.slatsAlongX == q.slatsAlongX && p.shieldClearance == q.shieldClearance && p.shieldRange == q.shieldRange
          && p.shieldJoints == q.shieldJoints && p.shieldRisk == q.shieldRisk && p.shieldMinSize == q.shieldMinSize;
}

// A scroll area as tall as what it holds, up to what the screen allows: Qt's own "adjust to
// contents" stops at 24 lines, so the window opened with a scroll bar even on a large screen.
class FitScroll : public QScrollArea
{
public:
   QSize sizeHint () const override
   {
      QSize size = QScrollArea::sizeHint ();
      if (widget ()) {
         int room = 700;
         if (const QScreen *screen = this->screen ()) {
            room = screen->availableGeometry ().height () - 170; // title bar, margins and the buttons
         }
         size.setHeight (std::max (size.height (), std::min (widget ()->sizeHint ().height () + 2, std::max (300, room))));
      }
      return size;
   }
};
} // namespace

QString MachineDialog::kindName (MachineKind kind)
{
   switch (kind) {
   case MachineKind::FiberLaser: return T ("Fibre laser");
   case MachineKind::Co2Laser: return T ("CO₂ laser");
   case MachineKind::Plasma: return T ("Plasma");
   case MachineKind::OxyFuel: return T ("Oxy-fuel");
   case MachineKind::Waterjet: return T ("Waterjet");
   case MachineKind::Router: return T ("CNC router");
   case MachineKind::Knife: return T ("Oscillating knife");
   }
   return QString ();
}

const std::vector<MachineProfile> &MachineDialog::presets ()
{
   // Rough figures for common jobs; every shop should adjust them to its own machine.
   static const std::vector<MachineProfile> list {
      make ("Fibre laser · steel 2 mm", MachineKind::FiberLaser, 4500, 40000, 0.3, 2.0, 0.15, 75),
      make ("Fibre laser · steel 1 mm", MachineKind::FiberLaser, 9000, 60000, 0.1, 1.5, 0.10, 70),
      make ("Fibre laser · stainless 3 mm", MachineKind::FiberLaser, 3200, 40000, 0.5, 2.0, 0.20, 80),
      make ("Fibre laser · aluminium 3 mm", MachineKind::FiberLaser, 3500, 40000, 0.4, 2.0, 0.20, 80),
      make ("CO₂ laser · plywood 4 mm", MachineKind::Co2Laser, 2000, 25000, 0.1, 1.5, 0.20, 35),
      make ("CO₂ laser · acrylic 5 mm", MachineKind::Co2Laser, 900, 25000, 0.3, 2.0, 0.25, 35),
      make ("Plasma · steel 6 mm", MachineKind::Plasma, 2600, 15000, 0.8, 4.0, 1.5, 60),
      make ("Plasma · steel 12 mm", MachineKind::Plasma, 1300, 15000, 1.5, 6.0, 2.2, 65),
      make ("Oxy-fuel · steel 25 mm", MachineKind::OxyFuel, 450, 8000, 30.0, 8.0, 2.0, 45),
      make ("Waterjet · aluminium 10 mm", MachineKind::Waterjet, 300, 10000, 6.0, 3.0, 0.9, 90),
      make ("Waterjet · glass 8 mm", MachineKind::Waterjet, 250, 10000, 10.0, 3.0, 1.0, 95),
      make ("CNC router · board 18 mm", MachineKind::Router, 3000, 8000, 2.0, 3.0, 6.0, 45),
      make ("Oscillating knife · cardboard 5 mm", MachineKind::Knife, 12000, 40000, 0.2, 0.0, 0.3, 30),
   };
   return list;
}

QString MachineDialog::nameFor (const MachineProfile &m)
{
   for (const auto &p : presets ()) {
      if (p.kind == m.kind && sameParams (p.params, m.params)) {
         return p.name;
      }
   }
   return T ("Custom");
}

MachineProfile MachineDialog::load ()
{
   QSettings s;
   s.beginGroup (QStringLiteral ("machine"));
   // Start from the preset of that name (it fills in settings older versions did not save).
   MachineProfile m = presets ().front ();
   const QString name = I18n::text (s.value (QStringLiteral ("name"), m.name).toString ()); // saved in Spanish
   for (const auto &p : presets ()) {
      if (p.name == name) {
         m = p;
      }
   }
   m.name = name;
   const QString kind = s.value (QStringLiteral ("kind")).toString ();
   for (MachineKind k : kinds ()) {
      if (kind == QLatin1String (kindKey (k))) {
         m.kind = k;
      }
   }
   auto get = [&] (const char *key, double fallback) { return s.value (QLatin1String (key), fallback).toDouble (); };
   m.params.feed = get ("feed", m.params.feed);
   m.params.rapid = get ("rapid", m.params.rapid);
   m.params.pierceSeconds = get ("pierce", m.params.pierceSeconds);
   m.params.leadIn = get ("leadIn", m.params.leadIn);
   m.params.costPerHour = get ("cost", m.params.costPerHour);
   m.params.kerf = get ("kerf", m.params.kerf);
   m.params.tabs = s.value (QStringLiteral ("tabs"), m.params.tabs).toInt ();
   m.params.tabWidth = get ("tabWidth", m.params.tabWidth);
   m.params.tabMinSize = get ("tabMinSize", m.params.tabMinSize);
   m.params.markFeed = get ("markFeed", m.params.markFeed);
   m.params.markPower = s.value (QStringLiteral ("markPower"), m.params.markPower).toInt ();
   m.params.sheetChange = get ("sheetChange", m.params.sheetChange);
   m.params.markHolesBelow = get ("markHolesBelow", m.params.markHolesBelow);
   m.params.overcut = get ("overcut", m.params.overcut);
   m.params.entryOnEdges = s.value (QStringLiteral ("entryOnEdges"), m.params.entryOnEdges).toBool ();
   m.params.leadArc = s.value (QStringLiteral ("leadArc"), m.params.leadArc).toBool ();
   m.params.leadOut = get ("leadOut", m.params.leadOut);
   m.params.cornerLoop = get ("cornerLoop", m.params.cornerLoop);
   m.params.cornerLoopAngle = get ("cornerLoopAngle", m.params.cornerLoopAngle);
   m.params.slatPitch = get ("slatPitch", m.params.slatPitch);
   m.params.slatsAlongX = s.value (QStringLiteral ("slatsAlongX"), m.params.slatsAlongX).toBool ();
   m.params.shieldClearance = get ("shieldClearance", m.params.shieldClearance);
   m.params.shieldRange = get ("shieldRange", m.params.shieldRange);
   m.params.shieldJoints = s.value (QStringLiteral ("shieldJoints"), m.params.shieldJoints).toInt ();
   m.params.shieldRisk = get ("shieldRisk", m.params.shieldRisk);
   m.params.shieldMinSize = get ("shieldMinSize", m.params.shieldMinSize);
   m.post = s.value (QStringLiteral ("post"), m.post).toString ();
   m.folder = s.value (QStringLiteral ("folder"), m.folder).toString ();
   m.names = s.value (QStringLiteral ("names"), m.names).toString ();
   m.shortNames = s.value (QStringLiteral ("shortNames"), m.shortNames).toBool ();
   m.sheetPdf = s.value (QStringLiteral ("sheetPdf"), m.sheetPdf).toBool ();
   m.cutTable = s.value (QStringLiteral ("cutTable"), m.cutTable).toString ();
   m.params.power = s.value (QStringLiteral ("power"), m.params.power).toInt ();
   m.params.gas = s.value (QStringLiteral ("gas"), QString::fromStdString (m.params.gas)).toString ().toStdString ();
   m.params.gasPressure = get ("gasPressure", m.params.gasPressure);
   m.hasOwn = s.value (QStringLiteral ("own/kept"), false).toBool ();
   if (m.hasOwn) {
      m.own.feed = get ("own/feed", m.params.feed);
      m.own.pierceSeconds = get ("own/pierce", m.params.pierceSeconds);
      m.own.kerf = get ("own/kerf", m.params.kerf);
      m.own.leadIn = get ("own/leadIn", m.params.leadIn);
      m.own.power = s.value (QStringLiteral ("own/power"), 100).toInt ();
      m.own.gas = s.value (QStringLiteral ("own/gas")).toString ().toStdString ();
      m.own.pressure = get ("own/pressure", 0.0);
      m.own.drillBelow = get ("own/drill", m.params.markHolesBelow);
   }
   s.endGroup ();
   return m;
}

void MachineDialog::save (const MachineProfile &m)
{
   QSettings s;
   s.beginGroup (QStringLiteral ("machine"));
   s.setValue (QStringLiteral ("name"), I18n::source (m.name)); // in Spanish: shown in any language
   s.setValue (QStringLiteral ("kind"), QLatin1String (kindKey (m.kind)));
   s.setValue (QStringLiteral ("feed"), m.params.feed);
   s.setValue (QStringLiteral ("rapid"), m.params.rapid);
   s.setValue (QStringLiteral ("pierce"), m.params.pierceSeconds);
   s.setValue (QStringLiteral ("leadIn"), m.params.leadIn);
   s.setValue (QStringLiteral ("cost"), m.params.costPerHour);
   s.setValue (QStringLiteral ("kerf"), m.params.kerf);
   s.setValue (QStringLiteral ("tabs"), m.params.tabs);
   s.setValue (QStringLiteral ("tabWidth"), m.params.tabWidth);
   s.setValue (QStringLiteral ("tabMinSize"), m.params.tabMinSize);
   s.setValue (QStringLiteral ("markFeed"), m.params.markFeed);
   s.setValue (QStringLiteral ("markPower"), m.params.markPower);
   s.setValue (QStringLiteral ("sheetChange"), m.params.sheetChange);
   s.setValue (QStringLiteral ("markHolesBelow"), m.params.markHolesBelow);
   s.setValue (QStringLiteral ("overcut"), m.params.overcut);
   s.setValue (QStringLiteral ("entryOnEdges"), m.params.entryOnEdges);
   s.setValue (QStringLiteral ("leadArc"), m.params.leadArc);
   s.setValue (QStringLiteral ("leadOut"), m.params.leadOut);
   s.setValue (QStringLiteral ("cornerLoop"), m.params.cornerLoop);
   s.setValue (QStringLiteral ("cornerLoopAngle"), m.params.cornerLoopAngle);
   s.setValue (QStringLiteral ("slatPitch"), m.params.slatPitch);
   s.setValue (QStringLiteral ("slatsAlongX"), m.params.slatsAlongX);
   s.setValue (QStringLiteral ("shieldClearance"), m.params.shieldClearance);
   s.setValue (QStringLiteral ("shieldRange"), m.params.shieldRange);
   s.setValue (QStringLiteral ("shieldJoints"), m.params.shieldJoints);
   s.setValue (QStringLiteral ("shieldRisk"), m.params.shieldRisk);
   s.setValue (QStringLiteral ("shieldMinSize"), m.params.shieldMinSize);
   s.setValue (QStringLiteral ("post"), m.post);
   s.setValue (QStringLiteral ("folder"), m.folder);
   s.setValue (QStringLiteral ("names"), m.names);
   s.setValue (QStringLiteral ("shortNames"), m.shortNames);
   s.setValue (QStringLiteral ("sheetPdf"), m.sheetPdf);
   s.setValue (QStringLiteral ("cutTable"), m.cutTable);
   s.setValue (QStringLiteral ("power"), m.params.power);
   s.setValue (QStringLiteral ("gas"), QString::fromStdString (m.params.gas));
   s.setValue (QStringLiteral ("gasPressure"), m.params.gasPressure);
   s.setValue (QStringLiteral ("own/kept"), m.hasOwn);
   s.setValue (QStringLiteral ("own/feed"), m.own.feed);
   s.setValue (QStringLiteral ("own/pierce"), m.own.pierceSeconds);
   s.setValue (QStringLiteral ("own/kerf"), m.own.kerf);
   s.setValue (QStringLiteral ("own/leadIn"), m.own.leadIn);
   s.setValue (QStringLiteral ("own/power"), m.own.power);
   s.setValue (QStringLiteral ("own/gas"), QString::fromStdString (m.own.gas));
   s.setValue (QStringLiteral ("own/pressure"), m.own.pressure);
   s.setValue (QStringLiteral ("own/drill"), m.own.drillBelow);
   s.endGroup ();
}

QJsonObject MachineDialog::toJson (const MachineProfile &m)
{
   const nestalis::CutParams &p = m.params;
   QJsonObject machine;
   machine[QStringLiteral ("nombre")] = I18n::source (m.name); // in Spanish: shown in any language
   machine[QStringLiteral ("tipo")] = static_cast<int> (m.kind);
   machine[QStringLiteral ("avance")] = p.feed;
   machine[QStringLiteral ("vacio")] = p.rapid;
   machine[QStringLiteral ("perforacion")] = p.pierceSeconds;
   machine[QStringLiteral ("entrada")] = p.leadIn;
   machine[QStringLiteral ("costeHora")] = p.costPerHour;
   machine[QStringLiteral ("anchoCorte")] = p.kerf;
   machine[QStringLiteral ("microuniones")] = p.tabs;
   machine[QStringLiteral ("anchoMicrounion")] = p.tabWidth;
   machine[QStringLiteral ("microunionDesde")] = p.tabMinSize;
   machine[QStringLiteral ("potenciaGrabado")] = p.markPower;
   machine[QStringLiteral ("velocidadGrabado")] = p.markFeed;
   machine[QStringLiteral ("marcarAgujerosMenores")] = p.markHolesBelow;
   machine[QStringLiteral ("sobrecorte")] = p.overcut;
   machine[QStringLiteral ("entrarPorArista")] = p.entryOnEdges;
   machine[QStringLiteral ("entradaEnArco")] = p.leadArc;
   machine[QStringLiteral ("longitudSalida")] = p.leadOut;
   machine[QStringLiteral ("bucleEsquinas")] = p.cornerLoop;
   machine[QStringLiteral ("anguloBucle")] = p.cornerLoopAngle;
   machine[QStringLiteral ("pasoLamas")] = p.slatPitch;
   machine[QStringLiteral ("lamasEnX")] = p.slatsAlongX;
   machine[QStringLiteral ("escudoHolgura")] = p.shieldClearance;
   machine[QStringLiteral ("escudoVecinas")] = p.shieldRange;
   machine[QStringLiteral ("escudoMicrouniones")] = p.shieldJoints;
   machine[QStringLiteral ("escudoRiesgo")] = p.shieldRisk;
   machine[QStringLiteral ("escudoMinimo")] = p.shieldMinSize;
   machine[QStringLiteral ("cambioChapa")] = p.sheetChange;
   machine[QStringLiteral ("postprocesador")] = m.post;
   if (!m.cutTable.isEmpty ()) {
      machine[QStringLiteral ("tablaCorte")] = m.cutTable;
   }
   if (m.hasOwn) {
      machine[QStringLiteral ("propios")] = QJsonObject {{QStringLiteral ("avance"), m.own.feed},
                                                         {QStringLiteral ("perforacion"), m.own.pierceSeconds},
                                                         {QStringLiteral ("sangria"), m.own.kerf},
                                                         {QStringLiteral ("entrada"), m.own.leadIn},
                                                         {QStringLiteral ("potencia"), m.own.power},
                                                         {QStringLiteral ("gas"), QString::fromStdString (m.own.gas)},
                                                         {QStringLiteral ("presion"), m.own.pressure},
                                                         {QStringLiteral ("taladrar"), m.own.drillBelow}};
   }
   if (p.power != 100) {
      machine[QStringLiteral ("potencia")] = p.power;
   }
   if (!p.gas.empty ()) {
      machine[QStringLiteral ("gas")] = QString::fromStdString (p.gas);
      machine[QStringLiteral ("presionGas")] = p.gasPressure;
   }
   QJsonObject out;
   out[QStringLiteral ("carpeta")] = m.folder;
   out[QStringLiteral ("nombres")] = m.names;
   out[QStringLiteral ("nombresCortos")] = m.shortNames;
   out[QStringLiteral ("hojaDeTaller")] = m.sheetPdf;
   machine[QStringLiteral ("salida")] = out;
   return machine;
}

MachineProfile MachineDialog::fromJson (const QJsonObject &machine, const MachineProfile &base)
{
   MachineProfile m = base;
   nestalis::CutParams &p = m.params;
   // The typical machines are saved with their Spanish name: shown in the language of the interface.
   m.name = I18n::text (machine.value (QStringLiteral ("nombre")).toString (m.name));
   m.kind = static_cast<MachineKind> (std::clamp (machine.value (QStringLiteral ("tipo")).toInt (0), 0, 6));
   p.feed = machine.value (QStringLiteral ("avance")).toDouble (p.feed);
   p.rapid = machine.value (QStringLiteral ("vacio")).toDouble (p.rapid);
   p.pierceSeconds = machine.value (QStringLiteral ("perforacion")).toDouble (p.pierceSeconds);
   p.leadIn = machine.value (QStringLiteral ("entrada")).toDouble (p.leadIn);
   p.costPerHour = machine.value (QStringLiteral ("costeHora")).toDouble (p.costPerHour);
   p.kerf = machine.value (QStringLiteral ("anchoCorte")).toDouble (p.kerf);
   p.tabs = machine.value (QStringLiteral ("microuniones")).toInt (p.tabs);
   p.tabWidth = machine.value (QStringLiteral ("anchoMicrounion")).toDouble (p.tabWidth);
   p.tabMinSize = machine.value (QStringLiteral ("microunionDesde")).toDouble (p.tabMinSize);
   p.markPower = machine.value (QStringLiteral ("potenciaGrabado")).toInt (p.markPower);
   p.markFeed = machine.value (QStringLiteral ("velocidadGrabado")).toDouble (p.markFeed);
   p.markHolesBelow = machine.value (QStringLiteral ("marcarAgujerosMenores")).toDouble (p.markHolesBelow);
   p.overcut = machine.value (QStringLiteral ("sobrecorte")).toDouble (p.overcut);
   p.entryOnEdges = machine.value (QStringLiteral ("entrarPorArista")).toBool (p.entryOnEdges);
   p.leadArc = machine.value (QStringLiteral ("entradaEnArco")).toBool (p.leadArc);
   p.leadOut = machine.value (QStringLiteral ("longitudSalida")).toDouble (p.leadOut);
   p.cornerLoop = std::clamp (machine.value (QStringLiteral ("bucleEsquinas")).toDouble (p.cornerLoop), 0.0, 10.0);
   p.cornerLoopAngle = std::clamp (machine.value (QStringLiteral ("anguloBucle")).toDouble (p.cornerLoopAngle), 10.0, 170.0);
   p.slatPitch = machine.value (QStringLiteral ("pasoLamas")).toDouble (p.slatPitch);
   p.slatsAlongX = machine.value (QStringLiteral ("lamasEnX")).toBool (p.slatsAlongX);
   p.shieldClearance = machine.value (QStringLiteral ("escudoHolgura")).toDouble (p.shieldClearance);
   p.shieldRange = machine.value (QStringLiteral ("escudoVecinas")).toDouble (p.shieldRange);
   p.shieldJoints = machine.value (QStringLiteral ("escudoMicrouniones")).toInt (p.shieldJoints);
   p.shieldRisk = machine.value (QStringLiteral ("escudoRiesgo")).toDouble (p.shieldRisk);
   p.shieldMinSize = machine.value (QStringLiteral ("escudoMinimo")).toDouble (p.shieldMinSize);
   p.sheetChange = machine.value (QStringLiteral ("cambioChapa")).toDouble (p.sheetChange);
   m.post = machine.value (QStringLiteral ("postprocesador")).toString (QStringLiteral ("iso"));
   m.cutTable = machine.value (QStringLiteral ("tablaCorte")).toString ();
   const QJsonObject own = machine.value (QStringLiteral ("propios")).toObject ();
   m.hasOwn = !own.isEmpty ();
   if (m.hasOwn) {
      m.own.feed = own.value (QStringLiteral ("avance")).toDouble (p.feed);
      m.own.pierceSeconds = own.value (QStringLiteral ("perforacion")).toDouble (p.pierceSeconds);
      m.own.kerf = own.value (QStringLiteral ("sangria")).toDouble (p.kerf);
      m.own.leadIn = own.value (QStringLiteral ("entrada")).toDouble (p.leadIn);
      m.own.power = std::clamp (own.value (QStringLiteral ("potencia")).toInt (100), 1, 100);
      m.own.gas = own.value (QStringLiteral ("gas")).toString ().toStdString ();
      m.own.pressure = own.value (QStringLiteral ("presion")).toDouble (0.0);
      m.own.drillBelow = own.value (QStringLiteral ("taladrar")).toDouble (p.markHolesBelow);
   }
   p.power = std::clamp (machine.value (QStringLiteral ("potencia")).toInt (100), 1, 100);
   p.gas = machine.value (QStringLiteral ("gas")).toString ().toStdString ();
   p.gasPressure = machine.value (QStringLiteral ("presionGas")).toDouble (0.0);
   const QJsonObject out = machine.value (QStringLiteral ("salida")).toObject ();
   if (!out.isEmpty ()) {
      m.folder = out.value (QStringLiteral ("carpeta")).toString (m.folder);
      m.names = out.value (QStringLiteral ("nombres")).toString (m.names);
      m.shortNames = out.value (QStringLiteral ("nombresCortos")).toBool (m.shortNames);
      m.sheetPdf = out.value (QStringLiteral ("hojaDeTaller")).toBool (m.sheetPdf);
   }
   return m;
}

std::vector<MachineProfile> MachineDialog::shopMachines ()
{
   std::vector<MachineProfile> out;
   const QJsonDocument doc = QJsonDocument::fromJson (QSettings ().value (QStringLiteral ("taller/maquinas")).toByteArray ());
   for (const QJsonValue &v : doc.array ()) {
      out.push_back (fromJson (v.toObject (), presets ().front ()));
   }
   return out;
}

void MachineDialog::setShopMachines (const std::vector<MachineProfile> &machines)
{
   QJsonArray list;
   for (const MachineProfile &m : machines) {
      list.append (toJson (m));
   }
   QSettings ().setValue (QStringLiteral ("taller/maquinas"), QJsonDocument (list).toJson (QJsonDocument::Compact));
}

QString programFileName (const MachineProfile &machine, const QHash<QString, QString> &fields, int sheet)
{
   QString name = machine.names.trimmed ().isEmpty () ? QStringLiteral ("{job}") : machine.names;
   // The fields have a name in each language of the interface (and the Spanish ones of the
   // versions before 0.2); any of them works.
   static const std::pair<const char *, const char *> aliases[] = {
      {"trabajo", "job"},      {"auftrag", "job"},      {"travail", "job"},       {"ot", "wo"},          {"aa", "wo"},
      {"cliente", "customer"}, {"kunde", "customer"},   {"client", "customer"},   {"matiere", "material"}, {"espesor", "thickness"},
      {"dicke", "thickness"},  {"epaisseur", "thickness"}, {"maquina", "machine"}, {"maschine", "machine"}, {"fecha", "date"},
      {"datum", "date"},
   };
   for (const auto &a : aliases) {
      name.replace (QStringLiteral ("{%1}").arg (QLatin1String (a.first)), QStringLiteral ("{%1}").arg (QLatin1String (a.second)), Qt::CaseInsensitive);
   }
   for (auto it = fields.begin (); it != fields.end (); ++it) {
      name.replace (QLatin1Char ('{') + it.key () + QLatin1Char ('}'), it.value ());
   }
   name.remove (QRegularExpression (QStringLiteral ("\\{[^}]*\\}"))); // fields with nothing
   // Any control and any file system: plain letters, digits, "-" and "_".
   name.replace (QString::fromUtf8 ("·"), QStringLiteral ("-")).replace (QString::fromUtf8 ("×"), QStringLiteral ("x"));
   name = name.normalized (QString::NormalizationForm_KD);
   name.remove (QRegularExpression (QStringLiteral ("\\p{Mn}"))); // the accents, now apart from their letters
   name.replace (QRegularExpression (QStringLiteral ("[^A-Za-z0-9._-]+")), QStringLiteral ("_"));
   name.replace (QRegularExpression (QStringLiteral ("_{2,}")), QStringLiteral ("_"));
   name.remove (QRegularExpression (QStringLiteral ("^[._-]+|[._-]+$")));
   if (name.isEmpty ()) {
      name = QStringLiteral ("program");
   }
   if (machine.shortNames) {
      // 8 characters, capitals and digits: the sheet number takes the last ones.
      QString base = name.toUpper ().remove (QRegularExpression (QStringLiteral ("[^A-Z0-9]")));
      if (base.isEmpty ()) {
         base = QStringLiteral ("NESTALIS");
      }
      if (sheet > 0) {
         const QString n = QString::number (sheet);
         return base.left (8 - n.size ()) + n;
      }
      return base.left (8);
   }
   // "_chapa1", "_sheet1"…: plain ASCII in any language (English for Chinese).
   return sheet > 0 ? name + I18n::comment ("_sheet%1").arg (sheet) : name;
}

MachineDialog::MachineDialog (const MachineProfile &current, QWidget *parent)
   : QDialog (parent), kept_ (current.params)
{
   setWindowTitle (T ("Cutting machine"));
   Theme::applyTitleBar (this);
   setMinimumWidth (620);

   // Everything but the buttons in a scroll area: on a low screen (768 px) it scrolls rather
   // than running off the bottom; where there is room it shows whole, as before.
   auto *root = new QVBoxLayout (this);
   root->setContentsMargins (20, 18, 20, 16);
   root->setSpacing (14);
   auto *scroll = new FitScroll;
   scroll->setObjectName (QStringLiteral ("settingsScroll"));
   scroll->setWidgetResizable (true);
   scroll->setFrameShape (QFrame::NoFrame);
   scroll->setHorizontalScrollBarPolicy (Qt::ScrollBarAlwaysOff);
   scroll->setSizeAdjustPolicy (QAbstractScrollArea::AdjustToContents);
   auto *body = new QWidget;
   auto *v = new QVBoxLayout (body);
   v->setContentsMargins (0, 0, 6, 0);
   v->setSpacing (14);
   scroll->setWidget (body);
   root->addWidget (scroll, 1);

   preset_ = new QComboBox;
   fillMachines ();
   kind_ = new QComboBox;
   for (MachineKind k : kinds ()) {
      kind_->addItem (kindName (k));
   }
   post_ = new QComboBox;
   for (const auto &p : Posts::all ()) {
      post_->addItem (QString::fromStdString (p.name), QString::fromStdString (p.id));
      post_->setItemData (post_->count () - 1, QString::fromStdString (p.description), Qt::ToolTipRole);
   }
   auto *top = new QGridLayout;
   top->setHorizontalSpacing (12);
   top->addLayout (field (T ("Machine and material"), preset_,
                          T ("Your shop’s machines (the ones you have saved) and, below, typical machines to start "
                             "with.\nAdjust the values to yours and save it in the shop with its name.")),
                   0, 0);
   top->addLayout (field (T ("Type"), kind_, T ("What the machine is like: changes how it looks in the simulation")), 0, 1);
   top->addLayout (field (T ("Postprocessor (machine control)"), post_,
                          T ("Your control’s G-code dialect: GRBL, LinuxCNC, Mach3, Hypertherm, Fanuc, Sinumerik, "
                             "router, HP-GL…\nTo see them and create your own: Cut › Postprocessors.")),
                    1, 0, 1, 2);
   // The cutting table: speed, pierce, kerf, lead-in, power and gas for the job's material.
   cutTable_ = new QComboBox;
   cutTable_->setObjectName (QStringLiteral ("machineCutTable"));
   auto *tables = new QPushButton (T ("Tables…"));
   tables->setToolTip (T ("See, adapt or bring in cutting tables"));
   auto *tableRow = new QHBoxLayout;
   tableRow->setSpacing (6);
   tableRow->addWidget (cutTable_, 1);
   tableRow->addWidget (tables);
   auto *tableBox = new QVBoxLayout;
   tableBox->setSpacing (4);
   auto *tableLabel = new QLabel (T ("Cutting table"));
   tableLabel->setObjectName (QStringLiteral ("fieldLabel"));
   tableLabel->setToolTip (T ("With a table, the speed, pierce, kerf, lead-in, power and gas follow the job’s material and thickness"));
   tableBox->addWidget (tableLabel);
   tableBox->addLayout (tableRow);
   tableInfo_ = new QLabel;
   tableInfo_->setObjectName (QStringLiteral ("muted"));
   tableInfo_->setWordWrap (true);
   tableBox->addWidget (tableInfo_);
   top->addLayout (tableBox, 2, 0, 1, 2);
   fillTables ();
   connect (cutTable_, QOverload<int>::of (&QComboBox::currentIndexChanged), this, [this] {
      if (!filling_) {
         followTable ();
         onEdited ();
      }
   });
   connect (tables, &QPushButton::clicked, this, [this] {
      const QuoteSettings job = Quoting::loadSettings ();
      CutTableDialog dialog (cutTable_->currentData ().toString (), job.material.name, job.material.thickness, this);
      dialog.exec ();
      const QString keep = dialog.choseTable () ? dialog.chosen () : cutTable_->currentData ().toString ();
      filling_ = true;
      fillTables ();
      cutTable_->setCurrentIndex (std::max (0, cutTable_->findData (keep)));
      filling_ = false;
      followTable ();
      onEdited ();
   });
   top->setColumnStretch (0, 3);
   top->setColumnStretch (1, 2);
   v->addLayout (top);
   {
      auto *shop = new QHBoxLayout;
      auto *saveShop = new QPushButton (T ("Save in the shop…"));
      saveShop->setToolTip (T ("Saves this machine, with its values, postprocessor and folder, in your shop’s machine list"));
      removeShop_ = new QPushButton (T ("Remove from the shop"));
      shop->addWidget (saveShop);
      shop->addWidget (removeShop_);
      shop->addStretch ();
      v->addLayout (shop);
      connect (saveShop, &QPushButton::clicked, this, [this] {
         const QString current = preset_->currentData ().toString ().startsWith (QLatin1String ("shop")) ? preset_->currentText () : QString ();
         bool ok = false;
         const QString name = QInputDialog::getText (this, T ("Save in the shop"), T ("Name of the machine in your shop (for example “Laser 1” or “Plasma in hall 2”):"),
                                                     QLineEdit::Normal, current, &ok)
                                    .trimmed ();
         if (ok && !name.isEmpty ()) {
            saveToShop (name);
         }
      });
      connect (removeShop_, &QPushButton::clicked, this, [this] {
         const QString name = preset_->currentText ();
         std::vector<MachineProfile> list = shopMachines ();
         list.erase (std::remove_if (list.begin (), list.end (), [&] (const MachineProfile &m) { return m.name == name; }), list.end ());
         setShopMachines (list);
         const MachineProfile now = profile ();
         filling_ = true;
         fillMachines ();
         filling_ = false;
         fill (now);
         onEdited ();
      });
   }

   feed_ = spin (1, 100000, 0, 100, T (" mm/min"));
   rapid_ = spin (1, 200000, 0, 1000, T (" mm/min"));
   pierce_ = spin (0, 120, 2, 0.1, T (" s"));
   leadIn_ = spin (0, 50, 1, 0.5, T (" mm"));
   kerf_ = spin (0, 20, 2, 0.05, T (" mm"));
   cost_ = spin (0, 10000, 2, 5, T (" €/h"));
   tabs_ = new QSpinBox;
   tabs_->setRange (0, 12);
   tabs_->setAlignment (Qt::AlignRight);
   tabs_->setSpecialValueText (T ("None"));
   tabs_->setSuffix (T (" per part"));
   tabWidth_ = spin (0.1, 10, 1, 0.1, T (" mm"));
   tabMin_ = spin (0, 5000, 0, 10, T (" mm"));
   markPower_ = new QSpinBox;
   markPower_->setRange (1, 100);
   markPower_->setAlignment (Qt::AlignRight);
   markPower_->setSuffix (T (" %"));
   markFeed_ = spin (100, 100000, 0, 500, T (" mm/min"));
   sheetChange_ = spin (0, 240, 1, 0.5, T (" min"));
   sheetChange_->setSpecialValueText (T ("Do not count"));
   drill_ = spin (0, 100, 1, 0.5, T (" mm"));
   drill_->setSpecialValueText (T ("Cut them all"));
   overcut_ = spin (0, 20, 1, 0.5, T (" mm"));
   overcut_->setSpecialValueText (T ("No overcut"));
   leadOut_ = spin (0, 20, 1, 0.5, T (" mm"));
   leadOut_->setSpecialValueText (T ("No lead-out"));
   cornerLoop_ = spin (0, 10, 1, 0.5, T (" mm"));
   cornerLoop_->setSpecialValueText (T ("No loops"));
   cornerLoopAngle_ = spin (10, 170, 0, 5, T ("°"));
   entryOnEdges_ = new QCheckBox (T ("Enter on the sides, never at a corner"));
   leadArc_ = new QCheckBox (T ("Lead-in as an arc, tangent to the contour"));
   leadArc_->setToolTip (T ("The lead-in is a quarter circle (radius: the lead-in length) that meets the contour along it,\nso the start leaves no mark. Where there is no room for the arc, the lead-in is straight."));
   entryOnEdges_->setToolTip (T ("Each contour is pierced and entered in the middle of one of its straight sides, "
                                 "never at a corner,\nso the corners come out sharp, with no burn or nib. "
                                 "Round contours are entered as usual."));

   auto *grid = new QGridLayout;
   grid->setHorizontalSpacing (12);
   grid->setVerticalSpacing (10);
   grid->addLayout (field (T ("Cutting speed"), feed_, T ("Feed while cutting")), 0, 0);
   grid->addLayout (field (T ("Travel speed"), rapid_, T ("Feed with the head off, from one contour to the next")), 0, 1);
   grid->addLayout (field (T ("Pierce time"), pierce_, T ("How long it takes to pierce the material before each contour")), 0, 2);
   grid->addLayout (field (T ("Lead-in length"), leadIn_,
                           T ("Stretch that starts in the remnant and reaches the contour, so that the pierce mark "
                              "is not left on the part.\nIt is never longer than the gap between parts.")), 2, 0);
   grid->addLayout (field (T ("Kerf"), kerf_,
                           T ("What the cut takes away (kerf). The path is offset by half towards the remnant so "
                              "that the parts\ncome out at their size. 0 = no compensation.")), 1, 0);
   grid->addLayout (field (T ("Machine cost"), cost_, T ("Cost per hour (machine, energy, gases, operator…), for the quote")), 1, 1);
   grid->addLayout (field (T ("Micro-joints"), tabs_,
                           T ("Uncut stretches on the contour of each part so that it does not fall or move until "
                              "it is taken out of the sheet")), 3, 0);
   grid->addLayout (field (T ("Micro-joint width"), tabWidth_, T ("Length of each uncut stretch")), 3, 1);
   grid->addLayout (field (T ("Only on parts larger than"), tabMin_, T ("The smallest parts (longest side) are cut whole")), 3, 2);
   grid->addLayout (field (T ("Engraving power"), markPower_,
                           T ("To engrave each part’s number before cutting it (Cut › Engrave numbers).\nIn the "
                              "G-code: S from 0 to 1000.")), 4, 0);
   grid->addLayout (field (T ("Engraving speed"), markFeed_, T ("Feed while engraving")), 4, 1);
   grid->addLayout (field (T ("Sheet change"), sheetChange_,
                           T ("Time between one sheet and the next: unload the cut one, load the next and square "
                              "it.\nIt is added once per sheet to the time, the cost and the quote.")), 1, 2);
   grid->addLayout (field (T ("Holes to drill"), drill_,
                           T ("Holes smaller than this (longer side) are not cut: a cross is marked on their "
                              "centre,\nwith the engraving power and speed, to drill them afterwards.\nPlasma and "
                              "oxy-fuel do not make good holes smaller than the sheet thickness.")), 4, 2);
   grid->addLayout (field (T ("Overcut"), overcut_,
                           T ("When each contour closes, the cut goes on this distance past the entry point,\nso "
                              "the part comes completely free and leaves no nib. Usual with plasma and thick sheet.")), 2, 2);
   grid->addLayout (field (T ("Lead-out"), leadOut_,
                           T ("When each contour closes, the beam goes on this far into the scrap before it is switched "
                              "off,\nso the end leaves no mark on the part. An arc if the lead-in is an arc.")), 2, 1);
   grid->addLayout (field (T ("Loops on sharp corners"), cornerLoop_,
                           T ("At each sharp corner of a part the cut goes on straight this far, turns round in the scrap and comes "
                              "back\ninto the corner along the next side: the head never stops or turns on the part, so the corner "
                              "comes out sharp,\nnot burnt and rounded (thick sheet). Corners where the loop would come near "
                              "another part are cut as usual.")), 5, 0);
   grid->addLayout (field (T ("Loop corners under"), cornerLoopAngle_,
                           T ("Corners of the part sharper than this get a loop: 95° takes the square corners too, 60° only "
                              "the sharp tips")), 5, 1);
   auto *checks = new QHBoxLayout;
   checks->setSpacing (24);
   checks->addWidget (entryOnEdges_);
   checks->addWidget (leadArc_);
   checks->addStretch (1);
   grid->addLayout (checks, 6, 0, 1, 3);
   grid->setColumnStretch (0, 1);
   grid->setColumnStretch (1, 1);
   grid->setColumnStretch (2, 1);
   v->addLayout (grid);

   // ---- where the programs go
   {
      auto *title = new QLabel (T ("Program output"));
      title->setObjectName (QStringLiteral ("fieldLabel"));
      v->addWidget (title);
      auto *out = new QGridLayout;
      out->setHorizontalSpacing (12);
      out->setVerticalSpacing (8);
      folder_ = new QLineEdit;
      folder_->setPlaceholderText (T ("Machine folder: shared on the network, or the USB stick taken to the machine"));
      folder_->setToolTip (T ("Cut › Send to the machine leaves here the programs of each job, to load them on the "
                              "control and start them there"));
      auto *browse = new QPushButton (T ("…"));
      browse->setToolTip (T ("Choose the folder"));
      browse->setFixedWidth (40);
      auto *folderRow = new QHBoxLayout;
      folderRow->addWidget (folder_, 1);
      folderRow->addWidget (browse);
      out->addLayout (folderRow, 0, 0, 1, 2);
      names_ = new QLineEdit;
      names_->setToolTip (T ("What the programs are called. Fields: {job} {wo} {customer} {material} {thickness} "
                             "{machine} {date}.\nAccents, spaces and symbols are removed so that any control takes "
                             "them; with several sheets _sheet1, _sheet2… is added"));
      out->addLayout (field (T ("Program names"), names_, names_->toolTip ()), 1, 0, 1, 2);
      namePreview_ = new QLabel;
      namePreview_->setObjectName (QStringLiteral ("hint"));
      namePreview_->setWordWrap (true);
      out->addWidget (namePreview_, 3, 0, 1, 2);
      shortNames_ = new QCheckBox (T ("8-character names"));
      shortNames_->setToolTip (T ("Only capitals and numbers, as some older Fanuc, Siemens or plasma controls require"));
      sheetPdf_ = new QCheckBox (T ("With the shop sheet (PDF)"));
      sheetPdf_->setToolTip (T ("Next to the programs, for the operator: sheets, parts, pierces and which program "
                                "goes on each sheet"));
      out->addWidget (shortNames_, 2, 0);
      out->addWidget (sheetPdf_, 2, 1);
      out->setColumnStretch (0, 1);
      out->setColumnStretch (1, 1);
      v->addLayout (out);
      connect (browse, &QPushButton::clicked, this, [this] {
         const QString dir = QFileDialog::getExistingDirectory (this, T ("Machine folder"), folder_->text ());
         if (!dir.isEmpty ()) {
            folder_->setText (dir);
         }
      });
      connect (names_, &QLineEdit::textChanged, this, &MachineDialog::updateNamePreview);
      connect (shortNames_, &QCheckBox::toggled, this, &MachineDialog::updateNamePreview);
   }

   auto *note = new QLabel (T ("The values of the typical machines are a guide: adjust them to your machine and your "
                               "material."));
   note->setObjectName (QStringLiteral ("hint"));
   note->setWordWrap (true);
   v->addWidget (note);

   auto *buttons = new QDialogButtonBox (QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
   QPushButton *ok = buttons->button (QDialogButtonBox::Ok);
   ok->setText (T ("OK"));
   ok->setObjectName (QStringLiteral ("accent"));
   ok->setIcon (QIcon ());
   buttons->button (QDialogButtonBox::Cancel)->setText (T ("Cancel"));
   buttons->button (QDialogButtonBox::Cancel)->setIcon (QIcon ());
   buttons->addButton (HelpDialog::button (QStringLiteral ("cutting"), this), QDialogButtonBox::HelpRole);
   root->addWidget (buttons);
   connect (buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
   connect (buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

   fill (current);
   {
      filling_ = true;
      const int index = preset_->findText (current.name);
      preset_->setCurrentIndex (index >= 0 ? index : preset_->count () - 1);
      filling_ = false;
   }
   removeShop_->setEnabled (preset_->currentData ().toString ().startsWith (QLatin1String ("shop")));
   // Never taller than the screen: the settings scroll instead.
   if (QScreen *screen = parent ? parent->screen () : QGuiApplication::primaryScreen ()) {
      setMaximumHeight (screen->availableGeometry ().height () - 40);
   }

   connect (preset_, QOverload<int>::of (&QComboBox::currentIndexChanged), this, [this] (int) {
      const QString key = preset_->currentData ().toString ();
      removeShop_->setEnabled (key.startsWith (QLatin1String ("shop")));
      if (filling_) {
         return;
      }
      if (key.startsWith (QLatin1String ("shop:"))) {
         // A machine of the workshop: all of it, its folder and names included.
         const auto shop = shopMachines ();
         const int i = key.mid (5).toInt ();
         if (i >= 0 && i < static_cast<int> (shop.size ())) {
            fill (shop[static_cast<size_t> (i)]);
         }
         return;
      }
      const int i = key.startsWith (QLatin1String ("preset:")) ? key.mid (7).toInt () : -1;
      if (i >= 0 && i < static_cast<int> (presets ().size ())) {
         // A preset sets the machine; the micro-joints and where the programs go are the user's
         // choice and stay.
         MachineProfile p = presets ()[static_cast<size_t> (i)];
         const MachineProfile now = profile ();
         p.folder = now.folder;
         p.names = now.names;
         p.shortNames = now.shortNames;
         p.sheetPdf = now.sheetPdf;
         p.params.tabs = tabs_->value ();
         p.params.tabWidth = tabWidth_->value ();
         p.params.tabMinSize = tabMin_->value ();
         p.params.markPower = markPower_->value ();
         p.params.markFeed = markFeed_->value ();
         p.params.sheetChange = sheetChange_->value () * 60.0;
         p.params.markHolesBelow = drill_->value ();
         p.params.overcut = overcut_->value ();
         p.params.entryOnEdges = entryOnEdges_->isChecked ();
         p.params.leadArc = leadArc_->isChecked ();
         p.params.leadOut = leadOut_->value ();
         p.params.cornerLoop = cornerLoop_->value ();
         p.params.cornerLoopAngle = cornerLoopAngle_->value ();
         p.post = Posts::suggestedFor (p.kind); // the usual control of that kind of machine
         fill (p);
      }
   });
   connect (kind_, QOverload<int>::of (&QComboBox::currentIndexChanged), this, &MachineDialog::onEdited);
   connect (markPower_, QOverload<int>::of (&QSpinBox::valueChanged), this, &MachineDialog::onEdited);
   connect (entryOnEdges_, &QCheckBox::toggled, this, &MachineDialog::onEdited);
   connect (leadArc_, &QCheckBox::toggled, this, &MachineDialog::onEdited);
   for (QDoubleSpinBox *s : {feed_, rapid_, pierce_, leadIn_, kerf_, cost_, tabWidth_, tabMin_, markFeed_, sheetChange_, drill_, overcut_, leadOut_,
                              cornerLoop_, cornerLoopAngle_}) {
      connect (s, QOverload<double>::of (&QDoubleSpinBox::valueChanged), this, &MachineDialog::onEdited);
   }
   connect (cornerLoop_, QOverload<double>::of (&QDoubleSpinBox::valueChanged), this, [this] (double v) { cornerLoopAngle_->setEnabled (v > 0.0); });
   connect (tabs_, QOverload<int>::of (&QSpinBox::valueChanged), this, [this] (int n) {
      tabWidth_->setEnabled (n > 0);
      tabMin_->setEnabled (n > 0);
      onEdited ();
   });
   tabWidth_->setEnabled (tabs_->value () > 0);
   tabMin_->setEnabled (tabs_->value () > 0);
}

void MachineDialog::fill (const MachineProfile &m)
{
   filling_ = true;
   const auto &p = m.params;
   kind_->setCurrentIndex (static_cast<int> (std::find (kinds ().begin (), kinds ().end (), m.kind) - kinds ().begin ()));
   feed_->setValue (p.feed);
   rapid_->setValue (p.rapid);
   pierce_->setValue (p.pierceSeconds);
   leadIn_->setValue (p.leadIn);
   kerf_->setValue (p.kerf);
   cost_->setValue (p.costPerHour);
   tabs_->setValue (p.tabs);
   tabWidth_->setValue (p.tabWidth);
   tabMin_->setValue (p.tabMinSize);
   markPower_->setValue (p.markPower);
   markFeed_->setValue (p.markFeed);
   sheetChange_->setValue (p.sheetChange / 60.0);
   drill_->setValue (p.markHolesBelow);
   overcut_->setValue (p.overcut);
   entryOnEdges_->setChecked (p.entryOnEdges);
   leadArc_->setChecked (p.leadArc);
   leadOut_->setValue (p.leadOut);
   cornerLoop_->setValue (p.cornerLoop);
   cornerLoopAngle_->setValue (p.cornerLoopAngle);
   cornerLoopAngle_->setEnabled (p.cornerLoop > 0.0);
   post_->setCurrentIndex (std::max (0, post_->findData (m.post)));
   folder_->setText (m.folder);
   // The usual pattern, with the field named in the language of the interface.
   names_->setText (m.names == QLatin1String ("{job}") || m.names == QLatin1String ("{trabajo}") ? T ("{job}") : m.names);
   shortNames_->setChecked (m.shortNames);
   sheetPdf_->setChecked (m.sheetPdf);
   cutTable_->setCurrentIndex (std::max (0, cutTable_->findData (m.cutTable)));
   hasOwn_ = m.hasOwn;
   own_ = m.own;
   filling_ = false;
   updateNamePreview ();
   followTable ();
}

void MachineDialog::fillTables ()
{
   const QSignalBlocker block (cutTable_);
   cutTable_->clear ();
   cutTable_->addItem (T ("None: the values below, whatever the material"), QString ());
   for (const nestalis::CutTable &t : CutTables::all ()) {
      cutTable_->addItem (CutTables::name (t) + QStringLiteral ("  ·  ") + CutTables::processName (t.process), QString::fromStdString (t.id));
   }
}

void MachineDialog::followTable ()
{
   const QString id = cutTable_->currentData ().toString ();
   const bool on = !id.isEmpty ();
   const QString from = T ("From the cutting table, for the job’s material and thickness");
   for (QDoubleSpinBox *s : {feed_, pierce_, leadIn_, kerf_, drill_}) {
      s->setEnabled (!on);
      s->setToolTip (on ? from : QString ());
   }
   MachineProfile m = profile ();
   const QuoteSettings job = Quoting::loadSettings ();
   QString status;
   const bool applied = CutTables::applyTo (m, job.material.name, job.material.thickness, &status);
   const bool restored = !on && hasOwn_;
   hasOwn_ = m.hasOwn;
   own_ = m.own;
   if (!on) {
      tableInfo_->setText (T ("The speed, pierce, kerf and lead-in typed below are used for every material."));
   } else {
      tableInfo_->setText (status + (applied ? QString () : QStringLiteral ("\n") + T ("Until it has a row for them, the machine's own values are used.")));
   }
   if (on || restored) {
      const bool was = filling_;
      filling_ = true;
      feed_->setValue (m.params.feed);
      pierce_->setValue (m.params.pierceSeconds);
      leadIn_->setValue (m.params.leadIn);
      kerf_->setValue (m.params.kerf);
      drill_->setValue (m.params.markHolesBelow);
      filling_ = was;
   }
}

void MachineDialog::fillMachines ()
{
   const QSignalBlocker block (preset_);
   preset_->clear ();
   const auto shop = shopMachines ();
   for (size_t i = 0; i < shop.size (); ++i) {
      preset_->addItem (Theme::icon (QStringLiteral ("machine")), shop[i].name, QStringLiteral ("shop:%1").arg (i));
   }
   if (!shop.empty ()) {
      preset_->insertSeparator (preset_->count ());
   }
   for (size_t i = 0; i < presets ().size (); ++i) {
      preset_->addItem (presets ()[i].name, QStringLiteral ("preset:%1").arg (i));
   }
   preset_->addItem (T ("Custom"), QStringLiteral ("custom"));
}

bool MachineDialog::choose (const QString &name)
{
   const int i = preset_->findText (name);
   if (i < 0) {
      return false;
   }
   preset_->setCurrentIndex (i);
   return true;
}

void MachineDialog::saveToShop (const QString &name)
{
   MachineProfile m = profile ();
   m.name = name;
   std::vector<MachineProfile> list = shopMachines ();
   auto it = std::find_if (list.begin (), list.end (), [&] (const MachineProfile &x) { return x.name == name; });
   if (it != list.end ()) {
      *it = m;
   } else {
      list.push_back (m);
   }
   setShopMachines (list);
   filling_ = true;
   fillMachines ();
   preset_->setCurrentIndex (preset_->findText (name));
   filling_ = false;
   removeShop_->setEnabled (true);
}

void MachineDialog::updateNamePreview ()
{
   if (!namePreview_) {
      return;
   }
   MachineProfile m;
   m.names = names_->text ();
   m.shortNames = shortNames_->isChecked ();
   const QHash<QString, QString> example {{QStringLiteral ("job"), T ("brackets")}, {QStringLiteral ("wo"), QStringLiteral ("2024-118")},
                                          {QStringLiteral ("customer"), T ("García Metalworks")}, {QStringLiteral ("material"), T ("S235")},
                                          {QStringLiteral ("thickness"), QStringLiteral ("2mm")}, {QStringLiteral ("machine"), T ("Laser 1")},
                                          {QStringLiteral ("date"), QDate::currentDate ().toString (QStringLiteral ("yyyyMMdd"))}};
   namePreview_->setText (T ("For example: %1.nc (or, with one program per sheet, %2.nc, %3.nc…)")
                                .arg (programFileName (m, example, 0), programFileName (m, example, 1), programFileName (m, example, 2)));
}

void MachineDialog::onEdited ()
{
   if (filling_) {
      return;
   }
   // A machine of the workshop stays itself while it is being adjusted: it is saved again with
   // "Save in the workshop".
   if (preset_->currentData ().toString ().startsWith (QLatin1String ("shop"))) {
      return;
   }
   // Still one of the presets (micro-joints aside)?
   MachineProfile now = profile ();
   for (size_t i = 0; i < presets ().size (); ++i) {
      MachineProfile p = presets ()[i];
      p.params.tabs = now.params.tabs;
      p.params.tabWidth = now.params.tabWidth;
      p.params.tabMinSize = now.params.tabMinSize;
      p.params.markPower = now.params.markPower;
      p.params.markFeed = now.params.markFeed;
      p.params.sheetChange = now.params.sheetChange;
      p.params.markHolesBelow = now.params.markHolesBelow;
      p.params.overcut = now.params.overcut;
      p.params.entryOnEdges = now.params.entryOnEdges;
      p.params.leadArc = now.params.leadArc;
      p.params.leadOut = now.params.leadOut;
      p.params.cornerLoop = now.params.cornerLoop;
      p.params.cornerLoopAngle = now.params.cornerLoopAngle;
      if (p.kind == now.kind && sameParams (p.params, now.params)) {
         filling_ = true;
         preset_->setCurrentIndex (preset_->findData (QStringLiteral ("preset:%1").arg (i)));
         filling_ = false;
         return;
      }
   }
   filling_ = true;
   preset_->setCurrentIndex (preset_->count () - 1);
   filling_ = false;
}

MachineProfile MachineDialog::profile () const
{
   MachineProfile m;
   m.name = preset_->currentText ();
   m.kind = kinds ()[static_cast<size_t> (std::max (0, kind_->currentIndex ()))];
   m.params.feed = feed_->value ();
   m.params.rapid = rapid_->value ();
   m.params.pierceSeconds = pierce_->value ();
   m.params.leadIn = leadIn_->value ();
   m.params.kerf = kerf_->value ();
   m.params.costPerHour = cost_->value ();
   m.params.tabs = tabs_->value ();
   m.params.tabWidth = tabWidth_->value ();
   m.params.tabMinSize = tabMin_->value ();
   m.params.markPower = markPower_->value ();
   m.params.markFeed = markFeed_->value ();
   m.params.sheetChange = sheetChange_->value () * 60.0;
   m.params.markHolesBelow = drill_->value ();
   m.params.overcut = overcut_->value ();
   m.params.entryOnEdges = entryOnEdges_->isChecked ();
   m.params.leadArc = leadArc_->isChecked ();
   m.params.leadOut = leadOut_->value ();
   m.params.cornerLoop = cornerLoop_->value ();
   m.params.cornerLoopAngle = cornerLoopAngle_->value ();
   // The table's slats and the head shield are set in their own dialog: kept as they were.
   m.params.slatPitch = kept_.slatPitch;
   m.params.slatsAlongX = kept_.slatsAlongX;
   m.params.shieldClearance = kept_.shieldClearance;
   m.params.shieldRange = kept_.shieldRange;
   m.params.shieldJoints = kept_.shieldJoints;
   m.params.shieldRisk = kept_.shieldRisk;
   m.params.shieldMinSize = kept_.shieldMinSize;
   m.post = post_->currentData ().toString ();
   m.folder = folder_->text ().trimmed ();
   m.names = names_->text ().trimmed ().isEmpty () || names_->text ().trimmed () == T ("{job}") ? QStringLiteral ("{job}") : names_->text ().trimmed ();
   m.shortNames = shortNames_->isChecked ();
   m.sheetPdf = sheetPdf_->isChecked ();
   // Power and gas come only from a cutting table.
   m.cutTable = cutTable_ ? cutTable_->currentData ().toString () : QString ();
   m.hasOwn = hasOwn_;
   m.own = own_;
   if (!m.cutTable.isEmpty ()) {
      // The fields hold the table's values: its own ones are those kept.
      const QuoteSettings job = Quoting::loadSettings ();
      CutTables::applyTo (m, job.material.name, job.material.thickness);
   }
   return m;
}
