#include "MachineFinder.hpp"
#include "I18n.hpp"
#include "PostDialog.hpp"
#include "Theme.hpp"

#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QVBoxLayout>

namespace
{
QString T (const char *text)
{
   return I18n::text (text); // in the language of the interface
}

// How a program gets to each kind of machine (English: translated when shown).
const char *const kOwnCam = "Its control has its own CAM: open there the DXF of each sheet that Nestalis writes (one per sheet, as "
                            "the parts are drawn); the control adds the lead-ins, kerf and micro-joints.";
const char *const kMaker = "Its programs are made with the maker's software: import there the DXF of each sheet that Nestalis writes.";
const char *const kNetwork = "G-code: leave the program in the machine's network folder or on a USB stick (Machine › Connection).";
const char *const kDnc = "G-code on a USB stick, or sent from Nestalis over the serial port (DNC, Machine › Connection).";
const char *const kEssi = "ESSI, one file per sheet: on a USB stick or over the serial port (DNC). If the control asks for EIA "
                          "G-code instead, use the «EIA plasma» or Hypertherm postprocessor.";
const char *const kGrbl = "G-code over USB: send it from Nestalis (Machine › Connection) or open it in LightBurn.";
const char *const kNoGcode = "Its controller does not read G-code: open the DXF of each sheet in its software (LightBurn, RDWorks, "
                             "LaserCAD) and send it from there.";
const char *const kPrinter = "Driven like a printer: export the sheets as PDF or SVG (File › Export) and send them with the maker's software.";
const char *const kPlotter = "HP-GL (.plt), one file per sheet: send it with the cutter's software or on a USB stick.";
const char *const kImportsDxf = "Its software imports DXF: open there the DXF of each sheet.";
const char *const kUsb = "Program on a USB stick: the control loads it from there.";
const char *const kGeneric = "Start from the generic ISO and adjust it, or learn it from one of the machine's programs.";
} // namespace

namespace Machines
{
const std::vector<Entry> &all ()
{
   static const std::vector<Entry> list = {
      // Fibre lasers whose control has its own CAM (DXF in)
      {"Bodor", "Fibre laser", "BodorThinker", "dxf", kOwnCam},
      {"HSG Laser", "Fibre laser", "CypCut, HypCut", "dxf", kOwnCam},
      {"Han's Laser", "Fibre laser", "CypCut and others", "dxf", kOwnCam},
      {"Senfeng", "Fibre laser", "CypCut", "dxf", kOwnCam},
      {"Gweike", "Fibre laser", "CypCut", "dxf", kOwnCam},
      {"Golden Laser", "Fibre laser", "CypCut", "dxf", kOwnCam},
      {"Friendess", "Fibre laser controller", "CypCut, FSCUT 1000 / 2000 / 3000 / 4000 / 8000", "dxf", kOwnCam},
      // Industrial lasers programmed with the maker's software
      {"Trumpf", "Fibre and CO₂ laser", "TruTops Boost, TruTops Fab", "dxf", kMaker},
      {"Bystronic", "Fibre laser", "ByVision, BySoft", "dxf", kMaker},
      {"Amada", "Fibre laser", "AMNC, VPSS", "dxf", kMaker},
      {"Salvagnini", "Fibre laser", "STREAMLINE", "dxf", kMaker},
      {"LVD", "Fibre laser", "CADMAN", "dxf", kMaker},
      {"Prima Power", "Fibre laser", "Tulus, NC Express", "dxf", kMaker},
      {"Mazak", "Fibre and CO₂ laser", "Mazak (EIA/ISO G-code)", "fanuc", kNetwork},
      {"Mitsubishi", "Fibre and CO₂ laser", "Mitsubishi CNC (EIA/ISO G-code)", "fanuc", kNetwork},
      // Controls
      {"Fanuc", "Laser, plasma, waterjet", "0i, 30i, 31i", "fanuc", kDnc},
      {"Siemens", "Laser, plasma, waterjet", "Sinumerik 808D, 828D, 840D", "sinumerik", kNetwork},
      {"Fagor", "Laser, plasma, router", "8055, 8055i", "fagor-8055", kDnc},
      {"Beckhoff, Bosch Rexroth, NUM, PA, Eding, UCCNC, PlanetCNC", "Any machine", "ISO G-code (RS-274)", "iso", kGeneric},
      // Diode and CO₂ lasers
      {"xTool, Ortur, Sculpfun, Atomstack, Creality Falcon, Two Trees", "Diode and CO₂ laser", "GRBL (LightBurn, LaserGRBL)", "grbl-laser", kGrbl},
      {"GRBL, grblHAL, FluidNC", "Diode and CO₂ laser", "GRBL 1.1", "grbl-laser", kGrbl},
      {"Marlin", "Laser on a 3D printer board", "Marlin", "marlin-laser", kGrbl},
      {"Ruida (Thunder Laser, OMTech, Boss Laser…)", "CO₂ laser", "RDC6442, RDC6445", "dxf", kNoGcode},
      {"Trocen", "CO₂ laser", "AWC708", "dxf", kNoGcode},
      {"Epilog, Trotec, Glowforge", "CO₂ laser", "Printer driver, web app", "", kPrinter},
      // Plasma and oxy-fuel
      {"Hypertherm", "Plasma", "EDGE Connect, EDGE Pro, MicroEDGE (Phoenix)", "hypertherm", kNetwork},
      {"ESAB", "Plasma and oxy-fuel", "Vision, Columbus", "essi", kEssi},
      {"Messer", "Plasma and oxy-fuel", "Global Control", "essi", kEssi},
      {"Burny", "Plasma and oxy-fuel", "Burny 2.5, 10, Phantom", "essi", kEssi},
      {"Koike", "Plasma and oxy-fuel", "Koike controls (ESSI)", "essi", kEssi},
      {"Fangling", "Plasma and oxy-fuel", "F2100, F2300, F2500", "eia-plasma", kUsb},
      {"Start (Beijing Start)", "Plasma and oxy-fuel", "SH-2012AH and others", "eia-plasma", kUsb},
      {"Portable cutters", "Plasma and oxy-fuel", "EIA shape cutting controllers", "eia-plasma", kUsb},
      {"MASSO", "Plasma, laser, router", "MASSO G3", "masso-plasma", kNetwork},
      {"LinuxCNC", "Plasma, laser, router", "LinuxCNC 2.8 / 2.9, QtPlasmaC", "linuxcnc", kNetwork},
      {"Mach3, Mach4", "Plasma and router", "Mach3, Mach4 (with THC)", "mach3-plasma", kNetwork},
      // Waterjet
      {"OMAX", "Waterjet", "IntelliMAX, OMAX Layout", "dxf", kMaker},
      {"Flow", "Waterjet", "FlowXpert, FlowCut", "dxf", kMaker},
      // Routers
      {"Weihong", "Router", "NcStudio", "router", kNetwork},
      {"Syntec", "Router", "Syntec (G-code)", "router", kNetwork},
      {"Shapeoko, X-Carve, OpenBuilds", "Router", "GRBL, Carbide Motion", "router", kGrbl},
      {"Haas", "Router and mill", "Haas (G-code)", "router", kNetwork},
      {"Biesse, SCM, Homag", "Wood router", "bSolid, Maestro, woodWOP", "dxf", kMaker},
      // Knife and plotters
      {"Zünd", "Digital cutter", "Zünd Cut Center", "dxf", kImportsDxf},
      {"Esko Kongsberg", "Digital cutter", "i-cut Production Console", "dxf", kImportsDxf},
      {"Summa, Graphtec, Roland, Mimaki", "Vinyl cutter and plotter", "HP-GL", "hpgl", kPlotter},
   };
   return list;
}

std::vector<Entry> search (const QString &text)
{
   const QStringList words = text.simplified ().split (QLatin1Char (' '), Qt::SkipEmptyParts);
   std::vector<Entry> out;
   for (const Entry &e : all ()) {
      const QString hay = QString::fromUtf8 (e.maker) + QLatin1Char (' ') + QString::fromUtf8 (e.control) + QLatin1Char (' ') + QString::fromUtf8 (e.kind)
                          + QLatin1Char (' ') + I18n::text (e.kind);
      bool all = true;
      for (const QString &w : words) {
         all = all && hay.contains (w, Qt::CaseInsensitive);
      }
      if (all) {
         out.push_back (e);
      }
   }
   return out;
}
} // namespace Machines

MachineFinder::MachineFinder (QWidget *parent) : QDialog (parent)
{
   setWindowTitle (T ("Find my machine"));
   Theme::applyTitleBar (this);
   auto *intro = new QLabel (T ("Type the maker of your machine or of its control: Nestalis says which postprocessor suits it and "
                                "how the program gets there. Not on the list, or not sure? Open one of the machine's programs "
                                "with «Learn from a program…» and Nestalis will write the same way."));
   intro->setWordWrap (true);
   intro->setObjectName (QStringLiteral ("muted"));
   search_ = new QLineEdit;
   search_->setObjectName (QStringLiteral ("machineSearch"));
   search_->setPlaceholderText (T ("Maker or control: Bystronic, Hypertherm, Fagor, GRBL…"));
   search_->setClearButtonEnabled (true);
   list_ = new QListWidget;
   list_->setObjectName (QStringLiteral ("machineList"));
   detail_ = new QLabel;
   detail_->setObjectName (QStringLiteral ("machineDetail"));
   detail_->setWordWrap (true);
   detail_->setTextFormat (Qt::RichText);
   detail_->setAlignment (Qt::AlignTop | Qt::AlignLeft);
   detail_->setMinimumWidth (320);
   auto *row = new QHBoxLayout;
   row->addWidget (list_, 3);
   row->addWidget (detail_, 2);
   auto *buttons = new QDialogButtonBox (QDialogButtonBox::Close);
   buttons->button (QDialogButtonBox::Close)->setText (T ("Close"));
   use_ = buttons->addButton (T ("Use this postprocessor"), QDialogButtonBox::AcceptRole);
   use_->setObjectName (QStringLiteral ("accent"));
   use_->setEnabled (false);
   auto *v = new QVBoxLayout (this);
   v->addWidget (intro);
   v->addWidget (search_);
   v->addLayout (row, 1);
   v->addWidget (buttons);
   connect (search_, &QLineEdit::textChanged, this, &MachineFinder::refresh);
   connect (list_, &QListWidget::currentRowChanged, this, &MachineFinder::showEntry);
   connect (list_, &QListWidget::itemDoubleClicked, this, [this] {
      if (use_->isEnabled ()) {
         accept ();
      }
   });
   connect (buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
   connect (use_, &QPushButton::clicked, this, &QDialog::accept);
   resize (900, 560);
   refresh ();
}

void MachineFinder::refresh ()
{
   entries_ = Machines::search (search_->text ());
   const QSignalBlocker block (list_);
   list_->clear ();
   for (const Machines::Entry &e : entries_) {
      list_->addItem (QStringLiteral ("%1  ·  %2  ·  %3").arg (QString::fromUtf8 (e.maker), I18n::text (e.kind), QString::fromUtf8 (e.control)));
   }
   if (!entries_.empty ()) {
      list_->setCurrentRow (0);
      showEntry (0);
   } else {
      chosen_.clear ();
      use_->setEnabled (false);
      detail_->setText (T ("Nothing with that name. Try the maker of the control (Fanuc, Siemens, Hypertherm…), or learn the "
                           "postprocessor from one of the machine's programs."));
   }
}

void MachineFinder::showEntry (int row)
{
   if (row < 0 || row >= static_cast<int> (entries_.size ())) {
      return;
   }
   const Machines::Entry &e = entries_[static_cast<size_t> (row)];
   chosen_ = QString::fromUtf8 (e.post);
   QString text = QStringLiteral ("<p><b>%1</b><br>%2 · %3</p>")
                        .arg (QString::fromUtf8 (e.maker).toHtmlEscaped (), I18n::text (e.kind).toHtmlEscaped (), QString::fromUtf8 (e.control).toHtmlEscaped ());
   if (!chosen_.isEmpty ()) {
      text += QStringLiteral ("<p>%1 <b>%2</b></p>").arg (T ("Postprocessor:").toHtmlEscaped (), QString::fromStdString (Posts::find (chosen_).name).toHtmlEscaped ());
   }
   text += QStringLiteral ("<p>%1</p>").arg (I18n::text (e.how).toHtmlEscaped ());
   text += QStringLiteral ("<p style='color:gray'>%1</p>")
                 .arg (T ("Each machine is set up by whoever built it: check the first program on scrap. If its codes differ, "
                          "learn the postprocessor from one of its programs.")
                             .toHtmlEscaped ());
   detail_->setText (text);
   use_->setEnabled (!chosen_.isEmpty ());
}

void MachineFinder::setSearch (const QString &text)
{
   search_->setText (text);
}

int MachineFinder::shown () const
{
   return static_cast<int> (entries_.size ());
}

bool MachineFinder::choose (int row)
{
   if (row < 0 || row >= list_->count ()) {
      return false;
   }
   list_->setCurrentRow (row);
   return !chosen_.isEmpty ();
}
