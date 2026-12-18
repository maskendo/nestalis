#include "CutTables.hpp"
#include "FileDialogs.hpp"
#include "DecimalSpinBox.hpp"
#include "HelpDialog.hpp"
#include "I18n.hpp"
#include "QuoteDialog.hpp"
#include "Theme.hpp"

#include <QComboBox>
#include <QDateTime>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QRegularExpression>
#include <QSettings>
#include <QSplitter>
#include <QTableWidget>
#include <QVBoxLayout>

#include <cmath>

using nestalis::CutSetting;
using nestalis::CutTable;
using nestalis::MaterialFamily;

namespace
{
QString T (const char *text)
{
   return I18n::text (text);
}

const char *kOwn = "cutTables/own";

QString num (double v, int decimals = 2)
{
   QString s = QLocale ().toString (v, 'f', decimals);
   if (s.contains (QLocale ().decimalPoint ())) {
      while (s.endsWith (QLatin1Char ('0'))) {
         s.chop (1);
      }
      if (s.endsWith (QLocale ().decimalPoint ())) {
         s.chop (1);
      }
   }
   return s;
}

const MaterialFamily kFamilies[] = {MaterialFamily::Steel, MaterialFamily::Stainless, MaterialFamily::Aluminium, MaterialFamily::Copper,
                                    MaterialFamily::Titanium,  MaterialFamily::Wood,      MaterialFamily::Plastic};
const char *const kProcesses[] = {"fiber", "co2", "plasma", "oxyfuel", "waterjet", "router", "knife"};

enum Column { CMaterial, CThickness, CFeed, CPierce, CKerf, CLeadIn, CPower, CGas, CPressure, CDrill, CNote, Columns };
} // namespace

// ================================================================================== store

namespace CutTables
{
std::vector<CutTable> own ()
{
   std::vector<CutTable> out;
   for (const QString &csv : QSettings ().value (QLatin1String (kOwn)).toStringList ()) {
      CutTable t;
      if (!CutTable::fromCsv (csv.toStdString (), t)) {
         continue;
      }
      for (const QString &line : csv.split (QLatin1Char ('\n'))) {
         if (line.startsWith (QLatin1String ("# id:"))) {
            t.id = line.mid (5).trimmed ().toStdString ();
         }
      }
      if (!t.id.empty ()) {
         out.push_back (t);
      }
   }
   return out;
}

void setOwn (const std::vector<CutTable> &tables)
{
   QStringList list;
   for (const CutTable &t : tables) {
      list << QStringLiteral ("# id: %1\n").arg (QString::fromStdString (t.id)) + QString::fromStdString (t.toCsv ());
   }
   QSettings ().setValue (QLatin1String (kOwn), list);
}

std::vector<CutTable> all ()
{
   std::vector<CutTable> out = CutTable::builtIns ();
   for (const CutTable &t : own ()) {
      out.push_back (t);
   }
   return out;
}

std::optional<CutTable> find (const QString &id)
{
   for (const CutTable &t : all ()) {
      if (QString::fromStdString (t.id) == id) {
         return t;
      }
   }
   return std::nullopt;
}

CutSetting ownSettings (const nestalis::CutParams &p)
{
   CutSetting s;
   s.feed = p.feed;
   s.pierceSeconds = p.pierceSeconds;
   s.kerf = p.kerf;
   s.leadIn = p.leadIn;
   s.power = p.power;
   s.gas = p.gas;
   s.pressure = p.gasPressure;
   s.drillBelow = p.markHolesBelow;
   return s;
}

bool builtIn (const QString &id)
{
   for (const CutTable &t : CutTable::builtIns ()) {
      if (QString::fromStdString (t.id) == id) {
         return true;
      }
   }
   return false;
}

QString newId ()
{
   return QStringLiteral ("own-%1").arg (QDateTime::currentMSecsSinceEpoch ());
}

QString name (const CutTable &table)
{
   return builtIn (QString::fromStdString (table.id)) ? I18n::text (table.name.c_str ()) : QString::fromStdString (table.name);
}

QString materialName (MaterialFamily family)
{
   switch (family) {
   case MaterialFamily::Steel:
      return T ("Steel");
   case MaterialFamily::Stainless:
      return T ("Stainless steel");
   case MaterialFamily::Aluminium:
      return T ("Aluminium");
   case MaterialFamily::Copper:
      return T ("Copper and brass");
   case MaterialFamily::Titanium:
      return T ("Titanium");
   case MaterialFamily::Wood:
      return T ("Wood and boards");
   case MaterialFamily::Plastic:
      return T ("Plastics (acrylic…)");
   case MaterialFamily::Unknown:
      break;
   }
   return T ("Unknown");
}

QString processName (const std::string &process)
{
   if (process == "fiber") {
      return MachineDialog::kindName (MachineKind::FiberLaser);
   }
   if (process == "co2") {
      return MachineDialog::kindName (MachineKind::Co2Laser);
   }
   if (process == "plasma") {
      return MachineDialog::kindName (MachineKind::Plasma);
   }
   if (process == "oxyfuel") {
      return MachineDialog::kindName (MachineKind::OxyFuel);
   }
   if (process == "waterjet") {
      return MachineDialog::kindName (MachineKind::Waterjet);
   }
   if (process == "router") {
      return MachineDialog::kindName (MachineKind::Router);
   }
   if (process == "knife") {
      return MachineDialog::kindName (MachineKind::Knife);
   }
   return QString::fromStdString (process);
}

std::string processOf (MachineKind kind)
{
   switch (kind) {
   case MachineKind::FiberLaser:
      return "fiber";
   case MachineKind::Co2Laser:
      return "co2";
   case MachineKind::Plasma:
      return "plasma";
   case MachineKind::OxyFuel:
      return "oxyfuel";
   case MachineKind::Waterjet:
      return "waterjet";
   case MachineKind::Router:
      return "router";
   case MachineKind::Knife:
      return "knife";
   }
   return "fiber";
}

QString describe (const CutTable &table, const QString &material, double thickness)
{
   const MaterialFamily family = nestalis::materialFamily (material.toStdString ());
   if (family == MaterialFamily::Unknown) {
      return T ("«%1» is not a material the tables know (steel, stainless, aluminium, copper and brass, titanium, wood, plastic).").arg (material);
   }
   const CutTable::Match m = table.find (family, thickness);
   if (!m.usable ()) {
      const std::vector<double> ts = table.thicknesses (family);
      if (ts.empty ()) {
         return T ("The table has no rows for %1.").arg (materialName (family).toLower ());
      }
      return T ("The table goes up to %1 mm of %2: %3 mm is thicker. The machine's own settings are used.")
            .arg (num (ts.back ()), materialName (family).toLower (), num (thickness));
   }
   const CutSetting &s = m.setting;
   QString where;
   switch (m.kind) {
   case CutTable::Match::Exact:
      where = T ("%1, %2 mm").arg (materialName (family), num (thickness));
      break;
   case CutTable::Match::Between:
      where = T ("%1, %2 mm (between %3 and %4 mm)").arg (materialName (family), num (thickness), num (m.below), num (m.above));
      break;
   case CutTable::Match::Thinner:
      where = T ("%1, %2 mm (as %3 mm, the thinnest in the table)").arg (materialName (family), num (thickness), num (m.below));
      break;
   case CutTable::Match::None:
      break;
   }
   QStringList parts;
   parts << T ("%1 mm/min").arg (QLocale ().toString (std::round (s.feed), 'f', 0));
   if (s.power < 100) {
      parts << T ("power %1 %").arg (s.power);
   }
   if (!s.gas.empty ()) {
      const QString gas = s.gas == "Air" ? T ("Air") : QString::fromStdString (s.gas);
      parts << (s.pressure > 0 ? T ("%1 at %2 bar").arg (gas, num (s.pressure, 1)) : gas);
   }
   parts << T ("pierce %1 s").arg (num (s.pierceSeconds)) << T ("kerf %1 mm").arg (num (s.kerf));
   if (s.drillBelow > 0) {
      parts << T ("holes under %1 mm to drill").arg (num (s.drillBelow, 1));
   }
   if (!s.note.empty ()) {
      parts << QString::fromStdString (s.note);
   }
   return where + QStringLiteral (": ") + parts.join (QStringLiteral (", "));
}

bool applyTo (MachineProfile &machine, const QString &material, double thickness, QString *status)
{
   // Back to its own values (those it had before following a table).
   auto restore = [&machine] {
      if (machine.hasOwn) {
         CutTable::apply (machine.own, machine.params);
      }
   };
   if (machine.cutTable.isEmpty ()) {
      restore ();
      machine.hasOwn = false;
      if (status) {
         *status = T ("No cutting table: the machine's own settings.");
      }
      return false;
   }
   if (!machine.hasOwn) {
      machine.own = ownSettings (machine.params);
      machine.hasOwn = true;
   }
   const std::optional<CutTable> table = find (machine.cutTable);
   if (!table) {
      restore ();
      if (status) {
         *status = T ("The machine's cutting table is no longer there: its own settings are used.");
      }
      return false;
   }
   const CutTable::Match m = table->find (material.toStdString (), thickness);
   if (status) {
      *status = name (*table) + QStringLiteral (" · ") + describe (*table, material, thickness);
   }
   if (!m.usable ()) {
      restore ();
      return false;
   }
   CutTable::apply (m.setting, machine.params);
   return true;
}
} // namespace CutTables

// ================================================================================== window

CutTableDialog::CutTableDialog (const QString &machineTable, const QString &material, double thickness, QWidget *parent)
   : QDialog (parent)
   , machineTable_ (machineTable)
{
   setWindowTitle (T ("Cutting tables"));
   resize (1280, 760);
   auto *v = new QVBoxLayout (this);
   v->setContentsMargins (16, 14, 16, 12);
   v->setSpacing (10);
   auto *intro = new QLabel (T ("How fast, with what pierce time, kerf, power and gas the machine cuts each material at each thickness. "
                                "A machine that follows a table takes its settings from it whenever the job's material or thickness "
                                "changes; between two thicknesses they are worked out. The tables that come with Nestalis are rough "
                                "figures: duplicate one and put in those of your machine's manual."));
   intro->setWordWrap (true);
   v->addWidget (intro);

   auto *split = new QSplitter;
   auto *left = new QWidget;
   auto *lv = new QVBoxLayout (left);
   lv->setContentsMargins (0, 0, 6, 0);
   lv->setSpacing (8);
   list_ = new QListWidget;
   list_->setObjectName (QStringLiteral ("cutTableList"));
   list_->setMinimumWidth (300);
   lv->addWidget (list_, 1);
   auto *lb = new QHBoxLayout;
   auto *newTable = new QPushButton (Theme::icon (QStringLiteral ("plus")), T ("New"));
   auto *duplicate = new QPushButton (T ("Duplicate"));
   remove_ = new QPushButton (Theme::icon (QStringLiteral ("trash")), T ("Delete"));
   lb->addWidget (newTable);
   lb->addWidget (duplicate);
   lb->addWidget (remove_);
   lv->addLayout (lb);
   auto *io = new QHBoxLayout;
   auto *import = new QPushButton (T ("Import CSV…"));
   auto *exportCsvButton = new QPushButton (T ("Export CSV…"));
   import->setToolTip (T ("A table from a spreadsheet: columns material, thickness, feed and, if wanted, pierce, kerf, leadIn, power, gas, "
                          "pressure, drillBelow, note"));
   io->addWidget (import);
   io->addWidget (exportCsvButton);
   lv->addLayout (io);
   split->addWidget (left);

   auto *right = new QWidget;
   auto *rv = new QVBoxLayout (right);
   rv->setContentsMargins (6, 0, 0, 0);
   rv->setSpacing (8);
   auto *form = new QFormLayout;
   name_ = new QLineEdit;
   process_ = new QComboBox;
   for (const char *p : kProcesses) {
      process_->addItem (CutTables::processName (p), QString::fromLatin1 (p));
   }
   form->addRow (T ("Name:"), name_);
   form->addRow (T ("Machine:"), process_);
   rv->addLayout (form);
   readOnly_ = new QLabel (T ("The tables that come with Nestalis cannot be changed: duplicate it to adapt it to your machine."));
   readOnly_->setObjectName (QStringLiteral ("muted"));
   readOnly_->setWordWrap (true);
   rv->addWidget (readOnly_);
   grid_ = new QTableWidget (0, Columns);
   grid_->setObjectName (QStringLiteral ("cutTableGrid"));
   grid_->setHorizontalHeaderLabels ({T ("Material"), T ("Thickness (mm)"), T ("Speed (mm/min)"), T ("Pierce (s)"), T ("Kerf (mm)"), T ("Lead-in (mm)"),
                                      T ("Power (%)"), T ("Gas"), T ("Pressure (bar)"), T ("Drill holes under (mm)"), T ("Note")});
   grid_->horizontalHeader ()->setSectionResizeMode (QHeaderView::ResizeToContents);
   grid_->horizontalHeader ()->setStretchLastSection (true);
   grid_->verticalHeader ()->setVisible (false);
   rv->addWidget (grid_, 1);
   auto *rb = new QHBoxLayout;
   addRow_ = new QPushButton (Theme::icon (QStringLiteral ("plus")), T ("Add a row"));
   removeRow_ = new QPushButton (Theme::icon (QStringLiteral ("remove")), T ("Remove the row"));
   rb->addWidget (addRow_);
   rb->addWidget (removeRow_);
   rb->addStretch ();
   rv->addLayout (rb);
   split->addWidget (right);
   split->setStretchFactor (1, 1);
   split->setSizes ({320, 960});
   v->addWidget (split, 1);

   // Try it on a material and thickness.
   auto *tryRow = new QHBoxLayout;
   tryRow->addWidget (new QLabel (T ("Try with:")));
   tryMaterial_ = new QComboBox;
   tryMaterial_->setEditable (true);
   for (const Material &m : Quoting::materials ()) {
      tryMaterial_->addItem (I18n::text (m.name.toUtf8 ().constData ()));
   }
   tryMaterial_->setCurrentText (material);
   tryThickness_ = new DecimalSpinBox;
   tryThickness_->setRange (0.1, 300);
   tryThickness_->setDecimals (2);
   tryThickness_->setSuffix (QStringLiteral (" mm"));
   tryThickness_->setValue (thickness > 0 ? thickness : 2.0);
   tryResult_ = new QLabel;
   tryResult_->setObjectName (QStringLiteral ("cutTableTry"));
   tryResult_->setWordWrap (true);
   tryRow->addWidget (tryMaterial_);
   tryRow->addWidget (tryThickness_);
   tryRow->addWidget (tryResult_, 1);
   v->addLayout (tryRow);

   auto *bottom = new QHBoxLayout;
   use_ = new QPushButton (Theme::icon (QStringLiteral ("check")), T ("Use for this machine"));
   use_->setObjectName (QStringLiteral ("useCutTable"));
   use_->setToolTip (T ("The machine takes its speed, pierce, kerf, lead-in, power and gas from this table, for the job's material and thickness"));
   auto *none = new QPushButton (T ("Machine without a table"));
   none->setToolTip (T ("The machine keeps the settings typed in its window, whatever the material"));
   auto *close = new QPushButton (T ("Close"));
   bottom->addWidget (HelpDialog::button (QStringLiteral ("cuttables"), this));
   bottom->addWidget (use_);
   bottom->addWidget (none);
   bottom->addStretch ();
   bottom->addWidget (close);
   v->addLayout (bottom);

   connect (list_, &QListWidget::currentRowChanged, this, [this] (int row) {
      if (filling_ || row < 0) {
         return;
      }
      QString error;
      if (!store (&error)) {
         QMessageBox::warning (this, T ("Cutting tables"), error);
      }
      showTable (list_->item (row)->data (Qt::UserRole).toString ());
   });
   connect (newTable, &QPushButton::clicked, this, [this] {
      store ();
      CutTable t;
      t.id = CutTables::newId ().toStdString ();
      t.name = T ("My table").toStdString ();
      CutSetting s;
      t.rows.push_back (s);
      std::vector<CutTable> mine = CutTables::own ();
      mine.push_back (t);
      CutTables::setOwn (mine);
      current_.clear ();
      fillList ();
      select (QString::fromStdString (t.id));
   });
   connect (duplicate, &QPushButton::clicked, this, &CutTableDialog::duplicateCurrent);
   connect (remove_, &QPushButton::clicked, this, [this] {
      if (CutTables::builtIn (current_)
          || QMessageBox::question (this, T ("Cutting tables"), T ("Delete the table «%1»?").arg (name_->text ())) != QMessageBox::Yes) {
         return;
      }
      std::vector<CutTable> mine = CutTables::own ();
      mine.erase (std::remove_if (mine.begin (), mine.end (), [this] (const CutTable &t) { return QString::fromStdString (t.id) == current_; }), mine.end ());
      CutTables::setOwn (mine);
      current_.clear ();
      fillList ();
      select (QString::fromStdString (CutTable::builtIns ().front ().id));
   });
   connect (import, &QPushButton::clicked, this, [this] {
      const QString path = FileDialogs::getOpenFileName (this, T ("A cutting table"), QString (), T ("Tables (*.csv *.txt);;All files (*)"));
      QString error;
      if (!path.isEmpty () && !importCsv (path, &error)) {
         QMessageBox::warning (this, T ("Cutting tables"), error);
      }
   });
   connect (exportCsvButton, &QPushButton::clicked, this, [this] {
      store ();
      const QString path = FileDialogs::getSaveFileName (this, T ("Export the table"), name_->text () + QStringLiteral (".csv"), T ("Tables (*.csv)"));
      if (!path.isEmpty () && !exportCsv (path)) {
         QMessageBox::warning (this, T ("Cutting tables"), T ("Could not write %1.").arg (path));
      }
   });
   connect (addRow_, &QPushButton::clicked, this, [this] {
      CutSetting s;
      if (grid_->rowCount () > 0) {
         // Like the last row, a little thicker.
         CutTable t;
         if (read (t, nullptr) && !t.rows.empty ()) {
            s = t.rows.back ();
            s.thickness += 1.0;
         }
      }
      addRow (s);
      grid_->scrollToBottom ();
      updateTry ();
   });
   connect (removeRow_, &QPushButton::clicked, this, [this] {
      if (grid_->currentRow () >= 0 && grid_->rowCount () > 1) {
         grid_->removeRow (grid_->currentRow ());
         updateTry ();
      }
   });
   connect (grid_, &QTableWidget::itemChanged, this, [this] {
      if (!filling_) {
         updateTry ();
      }
   });
   connect (tryMaterial_, &QComboBox::currentTextChanged, this, &CutTableDialog::updateTry);
   connect (tryThickness_, QOverload<double>::of (&QDoubleSpinBox::valueChanged), this, &CutTableDialog::updateTry);
   connect (use_, &QPushButton::clicked, this, &CutTableDialog::useForMachine);
   connect (none, &QPushButton::clicked, this, [this] {
      chosen_.clear ();
      choseTable_ = true;
      machineTable_.clear ();
      fillList ();
      updateTry ();
   });
   connect (close, &QPushButton::clicked, this, [this] {
      QString error;
      if (!store (&error)) {
         QMessageBox::warning (this, T ("Cutting tables"), error);
         return;
      }
      accept ();
   });

   fillList ();
   QString first = machineTable;
   if (first.isEmpty () || !CutTables::find (first)) {
      // The first table for this kind of work, else the first.
      first = QString::fromStdString (CutTable::builtIns ().front ().id);
   }
   select (first);
}

void CutTableDialog::fillList ()
{
   filling_ = true;
   list_->clear ();
   for (const CutTable &t : CutTables::all ()) {
      const QString id = QString::fromStdString (t.id);
      QString text = CutTables::name (t);
      if (CutTables::builtIn (id)) {
         text += QStringLiteral ("  ·  ") + T ("built in");
      }
      if (id == machineTable_) {
         text += QStringLiteral ("  ·  ") + T ("in use");
      }
      auto *item = new QListWidgetItem (text);
      item->setData (Qt::UserRole, id);
      item->setToolTip (CutTables::processName (t.process));
      list_->addItem (item);
      if (id == current_) {
         list_->setCurrentItem (item);
      }
   }
   filling_ = false;
}

void CutTableDialog::select (const QString &id)
{
   for (int i = 0; i < list_->count (); ++i) {
      if (list_->item (i)->data (Qt::UserRole).toString () == id) {
         filling_ = true;
         list_->setCurrentRow (i);
         filling_ = false;
         showTable (id);
         return;
      }
   }
}

void CutTableDialog::showTable (const QString &id)
{
   const std::optional<CutTable> t = CutTables::find (id);
   if (!t) {
      return;
   }
   const CutTable table = *t;
   current_ = id;
   const bool fixed = CutTables::builtIn (id);
   filling_ = true;
   name_->setText (CutTables::name (table));
   name_->setReadOnly (fixed);
   process_->setCurrentIndex (std::max (0, process_->findData (QString::fromStdString (table.process))));
   process_->setEnabled (!fixed);
   readOnly_->setVisible (fixed);
   addRow_->setEnabled (!fixed);
   removeRow_->setEnabled (!fixed);
   remove_->setEnabled (!fixed);
   grid_->setRowCount (0);
   for (const CutSetting &s : table.rows) {
      addRow (s);
   }
   grid_->setEditTriggers (fixed ? QAbstractItemView::NoEditTriggers : QAbstractItemView::AllEditTriggers);
   filling_ = false;
   updateTry ();
}

void CutTableDialog::addRow (const CutSetting &s)
{
   const bool was = filling_;
   filling_ = true;
   const int r = grid_->rowCount ();
   grid_->insertRow (r);
   auto *material = new QComboBox;
   for (MaterialFamily f : kFamilies) {
      material->addItem (CutTables::materialName (f), static_cast<int> (f));
   }
   material->setCurrentIndex (std::max (0, material->findData (static_cast<int> (s.material))));
   material->setEnabled (!CutTables::builtIn (current_));
   connect (material, QOverload<int>::of (&QComboBox::currentIndexChanged), this, &CutTableDialog::updateTry);
   grid_->setCellWidget (r, CMaterial, material);
   auto put = [&] (int column, const QString &text) { grid_->setItem (r, column, new QTableWidgetItem (text)); };
   put (CThickness, num (s.thickness));
   put (CFeed, QString::number (std::round (s.feed)));
   put (CPierce, num (s.pierceSeconds));
   put (CKerf, num (s.kerf, 3));
   put (CLeadIn, num (s.leadIn));
   put (CPower, QString::number (s.power));
   put (CGas, QString::fromStdString (s.gas));
   put (CPressure, s.pressure > 0 ? num (s.pressure, 1) : QString ());
   put (CDrill, s.drillBelow > 0 ? num (s.drillBelow, 1) : QString ());
   put (CNote, QString::fromStdString (s.note));
   filling_ = was;
}

bool CutTableDialog::read (CutTable &table, QString *error) const
{
   table.rows.clear ();
   table.name = name_->text ().simplified ().toStdString ();
   table.process = process_->currentData ().toString ().toStdString ();
   const Column numeric[] = {CThickness, CFeed, CPierce, CKerf, CLeadIn, CPower, CPressure, CDrill};
   for (int r = 0; r < grid_->rowCount (); ++r) {
      CutSetting s;
      s.material = static_cast<MaterialFamily> (static_cast<QComboBox *> (grid_->cellWidget (r, CMaterial))->currentData ().toInt ());
      double values[Columns] = {0};
      for (Column c : numeric) {
         QString text = grid_->item (r, c) ? grid_->item (r, c)->text ().trimmed () : QString ();
         // A speed typed as 3.800 (with a thousands point) is 3800, as in the CSV files.
         static const QRegularExpression thousands (QStringLiteral ("^\\d{1,3}(\\.\\d{3})+$"));
         if (c == CFeed && thousands.match (text).hasMatch ()) {
            text.remove (QLatin1Char ('.'));
         }
         text.replace (QLatin1Char (','), QLatin1Char ('.'));
         if (text.isEmpty () && (c == CPressure || c == CDrill)) {
            continue;
         }
         bool ok = false;
         values[c] = text.toDouble (&ok);
         const bool positive = c == CThickness || c == CFeed || c == CPower;
         if (!ok || values[c] < 0 || (positive && values[c] <= 0) || (c == CPower && values[c] > 100)) {
            if (error) {
               *error = T ("Row %1, «%2»: «%3» is not a valid number.")
                              .arg (r + 1)
                              .arg (grid_->horizontalHeaderItem (c)->text (), grid_->item (r, c) ? grid_->item (r, c)->text () : QString ());
            }
            return false;
         }
      }
      s.thickness = values[CThickness];
      s.feed = values[CFeed];
      s.pierceSeconds = values[CPierce];
      s.kerf = values[CKerf];
      s.leadIn = values[CLeadIn];
      s.power = static_cast<int> (std::lround (values[CPower]));
      s.pressure = values[CPressure];
      s.drillBelow = values[CDrill];
      // One line each (a pasted text may bring line breaks, which a CSV row cannot hold).
      auto oneLine = [] (const QTableWidgetItem *item) { return item ? item->text ().simplified ().toStdString () : std::string (); };
      s.gas = oneLine (grid_->item (r, CGas));
      s.note = oneLine (grid_->item (r, CNote));
      table.rows.push_back (s);
   }
   return true;
}

bool CutTableDialog::store (QString *error)
{
   if (current_.isEmpty () || CutTables::builtIn (current_)) {
      return true;
   }
   CutTable t;
   t.id = current_.toStdString ();
   if (!read (t, error)) {
      return false;
   }
   if (t.name.empty ()) {
      t.name = T ("My table").toStdString ();
   }
   std::vector<CutTable> mine = CutTables::own ();
   for (CutTable &m : mine) {
      if (m.id == t.id) {
         m = t;
      }
   }
   CutTables::setOwn (mine);
   return true;
}

void CutTableDialog::duplicateCurrent ()
{
   store ();
   CutTable t;
   const std::optional<CutTable> from = CutTables::find (current_);
   if (!from) {
      return;
   }
   t = *from;
   t.id = CutTables::newId ().toStdString ();
   t.name = T ("%1 (mine)").arg (CutTables::name (*from)).toStdString ();
   std::vector<CutTable> mine = CutTables::own ();
   mine.push_back (t);
   CutTables::setOwn (mine);
   current_.clear ();
   fillList ();
   select (QString::fromStdString (t.id));
}

bool CutTableDialog::importCsv (const QString &path, QString *error)
{
   QFile f (path);
   if (!f.open (QIODevice::ReadOnly) || f.size () > 4 * 1024 * 1024) {
      if (error) {
         *error = T ("Could not open %1.").arg (QFileInfo (path).fileName ());
      }
      return false;
   }
   CutTable t;
   t.name = QFileInfo (path).completeBaseName ().toStdString ();
   const int index = process_->currentIndex ();
   t.process = process_->itemData (index).toString ().toStdString ();
   std::string why;
   if (!CutTable::fromCsv (f.readAll ().toStdString (), t, &why)) {
      if (error) {
         *error = T ("%1 is not a cutting table: %2").arg (QFileInfo (path).fileName (), QString::fromStdString (why));
      }
      return false;
   }
   store ();
   t.id = CutTables::newId ().toStdString ();
   std::vector<CutTable> mine = CutTables::own ();
   mine.push_back (t);
   CutTables::setOwn (mine);
   current_.clear ();
   fillList ();
   select (QString::fromStdString (t.id));
   return true;
}

bool CutTableDialog::exportCsv (const QString &path) const
{
   CutTable t;
   if (!read (t, nullptr)) {
      return false;
   }
   QFile f (path);
   if (!f.open (QIODevice::WriteOnly | QIODevice::Truncate)) {
      return false;
   }
   f.write (t.toCsv ().c_str ());
   return true;
}

void CutTableDialog::useForMachine ()
{
   QString error;
   if (!store (&error)) {
      QMessageBox::warning (this, T ("Cutting tables"), error);
      return;
   }
   chosen_ = current_;
   choseTable_ = true;
   machineTable_ = current_;
   fillList ();
   updateTry ();
}

void CutTableDialog::updateTry ()
{
   CutTable t;
   QString error;
   if (!read (t, &error)) {
      tryResult_->setText (error);
      return;
   }
   tryResult_->setText (CutTables::describe (t, tryMaterial_->currentText (), tryThickness_->value ()));
   use_->setEnabled (current_ != machineTable_);
   use_->setText (current_ == machineTable_ ? T ("The machine follows this table") : T ("Use for this machine"));
}

void CutTableDialog::reject ()
{
   QString error;
   if (!store (&error)) {
      if (QMessageBox::question (this, T ("Cutting tables"), error + QStringLiteral ("\n\n") + T ("Close without keeping the changes to this table?"))
          != QMessageBox::Yes) {
         return;
      }
   }
   QDialog::reject ();
}

QString CutTableDialog::tryText () const
{
   return tryResult_->text ();
}
