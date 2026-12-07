#pragma once
#include "nestalis/CutPlan.hpp"
#include "nestalis/CutTable.hpp"

#include <QDialog>
#include <QJsonObject>
#include <QHash>
#include <QString>

#include <vector>

class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QSpinBox;

/// Kinds of cutting machine: they cut alike, but each one looks different in the simulation.
enum class MachineKind { FiberLaser, Co2Laser, Plasma, OxyFuel, Waterjet, Router, Knife };

/// Settings of the cutting machine, with a name ("Fibre laser · steel 2 mm"...).
struct MachineProfile {
   QString name;
   MachineKind kind {MachineKind::FiberLaser};
   nestalis::CutParams params;
   QString post {QStringLiteral ("iso")}; ///< postprocessor of its control (Posts)
   // Where its programs go: in a workshop, the machine loads them from a folder (a network share
   // or a USB stick) and the operator starts them there.
   QString folder; ///< the machine's folder
   QString names {QStringLiteral ("{job}")}; ///< file name: {job} {wo} {customer} {material} {thickness} {machine} {date} (or their names in other languages)
   bool shortNames {false}; ///< 8 characters, capitals and digits (older controls)
   bool sheetPdf {false}; ///< the work sheet (PDF) goes along with the programs
   /// The cutting table it follows (CutTables): speed, pierce, kerf, lead-in, power and gas come
   /// from it for the job's material and thickness. Empty: its own settings, whatever the material.
   QString cutTable;
   /// Its own speed, pierce, kerf, lead-in, power and gas, kept while it follows a cutting table:
   /// put back when the table has nothing for the material, or it stops following one.
   bool hasOwn {false};
   nestalis::CutSetting own;
};

/**
 * Dialog to set up the cutting machine: kind, speeds, pierce time, lead-in, kerf, micro-joints
 * and cost per hour, or one of the typical machines to start from. Remembered between sessions.
 */
class MachineDialog : public QDialog
{
   Q_OBJECT

public:
   explicit MachineDialog (const MachineProfile &current, QWidget *parent = nullptr);

   MachineProfile profile () const;

   /// Typical machines (rough figures, to be adjusted to the real machine and material).
   static const std::vector<MachineProfile> &presets ();
   /// Name of the preset with exactly these settings, or "Personalizada".
   static QString nameFor (const MachineProfile &profile);
   /// "Fibre laser", "Plasma"...
   static QString kindName (MachineKind kind);

   /// The machine stored in the user settings (the first preset the first time).
   static MachineProfile load ();
   static void save (const MachineProfile &profile);

   /// The machines of the workshop, saved by the user with their own names ("Laser 1",
   /// "Plasma del fondo"...), each with its settings, postprocessor and folder.
   static std::vector<MachineProfile> shopMachines ();
   static void setShopMachines (const std::vector<MachineProfile> &machines);
   /// As stored in projects and in the workshop list (keys in Spanish).
   static QJsonObject toJson (const MachineProfile &profile);
   static MachineProfile fromJson (const QJsonObject &json, const MachineProfile &base);

   /// Selects a machine of the workshop, or a typical one, by name. False if there is none.
   bool choose (const QString &name);
   /// Saves the machine shown in the workshop list under that name (replacing one of that name).
   void saveToShop (const QString &name);

private:
   void fill (const MachineProfile &p);
   void onEdited ();
   void fillMachines (); ///< the workshop's machines, then the typical ones
   void updateNamePreview ();
   void fillTables ();
   /// With a cutting table, its values for the job's material in the fields it sets, which can then not be typed.
   void followTable ();

   QComboBox *preset_ {nullptr};
   QComboBox *kind_ {nullptr};
   QComboBox *post_ {nullptr};
   QComboBox *cutTable_ {nullptr};
   QLabel *tableInfo_ {nullptr};
   bool hasOwn_ {false};
   nestalis::CutSetting own_;
   QDoubleSpinBox *feed_ {nullptr};
   QDoubleSpinBox *rapid_ {nullptr};
   QDoubleSpinBox *pierce_ {nullptr};
   QDoubleSpinBox *leadIn_ {nullptr};
   QDoubleSpinBox *kerf_ {nullptr};
   QDoubleSpinBox *cost_ {nullptr};
   QSpinBox *tabs_ {nullptr};
   QSpinBox *markPower_ {nullptr};
   QDoubleSpinBox *markFeed_ {nullptr};
   QDoubleSpinBox *drill_ {nullptr}; ///< holes smaller than this are marked, not cut
   QDoubleSpinBox *overcut_ {nullptr}; ///< the cut goes on past the entry point
   QDoubleSpinBox *leadOut_ {nullptr}; ///< away into the scrap before the beam goes off
   QDoubleSpinBox *cornerLoop_ {nullptr}; ///< loops on the sharp corners (size)
   QDoubleSpinBox *cornerLoopAngle_ {nullptr}; ///< corners sharper than this get one
   class QCheckBox *entryOnEdges_ {nullptr}; ///< enter in the middle of a side, never at a corner
   class QCheckBox *leadArc_ {nullptr}; ///< lead-in as a tangent arc
   nestalis::CutParams kept_; ///< what this dialog does not show (the slats, the head shield)
   QDoubleSpinBox *sheetChange_ {nullptr}; ///< minutes
   QDoubleSpinBox *tabWidth_ {nullptr};
   QDoubleSpinBox *tabMin_ {nullptr};
   class QLineEdit *folder_ {nullptr};
   class QLineEdit *names_ {nullptr};
   class QCheckBox *shortNames_ {nullptr};
   class QCheckBox *sheetPdf_ {nullptr};
   QLabel *namePreview_ {nullptr};
   class QPushButton *removeShop_ {nullptr};
   bool filling_ {false};
};

/// The file name for a program: the machine's template filled in, made safe for any control
/// (no accents, no spaces, no symbols), or 8 capitals and digits; `sheet` > 0 adds "_sheetN"
/// (or the sheet number at the end of the 8 characters). Without the extension.
QString programFileName (const MachineProfile &machine, const QHash<QString, QString> &fields, int sheet);
