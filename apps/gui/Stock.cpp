#include "Stock.hpp"
#include "I18n.hpp"
#include "DecimalSpinBox.hpp"
#include "QuoteDialog.hpp"
#include "Theme.hpp"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QPushButton>
#include <QSaveFile>
#include <QSpinBox>
#include <QStandardPaths>
#include <QTableWidget>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>

namespace
{
QString T (const char *text)
{
   return I18n::text (text); // in the language of the interface
}

QString mm (double v)
{
   return QLocale ().toString (v, 'f', std::fabs (v - std::round (v)) < 1e-6 ? 0 : 1);
}

bool sameKind (const StockItem &a, const StockItem &b)
{
   return a.remnant == b.remnant && a.material == b.material && std::fabs (a.thickness - b.thickness) < 1e-6 && std::fabs (a.width - b.width) < 0.5
          && std::fabs (a.height - b.height) < 0.5 && a.location == b.location;
}
} // namespace

QString StockItem::sizeText () const
{
   return T ("%1 × %2 mm").arg (mm (width), mm (height));
}

// =========================================================================== storage

QString Stock::path ()
{
   return QDir (QStandardPaths::writableLocation (QStandardPaths::AppDataLocation)).filePath (QStringLiteral ("almacen.json"));
}

std::vector<StockItem> Stock::load ()
{
   std::vector<StockItem> out;
   QFile f (path ());
   if (!f.open (QIODevice::ReadOnly)) {
      return out;
   }
   for (const QJsonValue &v : QJsonDocument::fromJson (f.readAll ()).object ()[QStringLiteral ("material")].toArray ()) {
      const QJsonObject o = v.toObject ();
      StockItem it;
      it.remnant = o[QStringLiteral ("tipo")].toString () == QLatin1String ("retal");
      it.material = o[QStringLiteral ("material")].toString ();
      it.thickness = o[QStringLiteral ("espesor")].toDouble (it.thickness);
      it.width = o[QStringLiteral ("ancho")].toDouble (it.width);
      it.height = o[QStringLiteral ("alto")].toDouble (it.height);
      it.quantity = std::max (0, o[QStringLiteral ("cantidad")].toInt (1));
      it.location = o[QStringLiteral ("ubicacion")].toString ();
      it.note = o[QStringLiteral ("nota")].toString ();
      it.added = QDateTime::fromString (o[QStringLiteral ("alta")].toString (), Qt::ISODate);
      out.push_back (it);
   }
   return out;
}

bool Stock::save (const std::vector<StockItem> &items)
{
   QJsonArray list;
   for (const StockItem &it : items) {
      QJsonObject o;
      o[QStringLiteral ("tipo")] = it.remnant ? QStringLiteral ("retal") : QStringLiteral ("chapa");
      o[QStringLiteral ("material")] = it.material;
      o[QStringLiteral ("espesor")] = it.thickness;
      o[QStringLiteral ("ancho")] = it.width;
      o[QStringLiteral ("alto")] = it.height;
      o[QStringLiteral ("cantidad")] = it.quantity;
      o[QStringLiteral ("ubicacion")] = it.location;
      o[QStringLiteral ("nota")] = it.note;
      o[QStringLiteral ("alta")] = it.added.toString (Qt::ISODate);
      list.append (o);
   }
   QJsonObject root;
   root[QStringLiteral ("formato")] = QStringLiteral ("nestalis-almacen-1");
   root[QStringLiteral ("material")] = list;
   QDir ().mkpath (QFileInfo (path ()).absolutePath ());
   QSaveFile f (path ());
   if (!f.open (QIODevice::WriteOnly)) {
      return false;
   }
   f.write (QJsonDocument (root).toJson (QJsonDocument::Indented));
   return f.commit ();
}

// =========================================================================== dialog

StockDialog::StockDialog (Hooks hooks, QWidget *parent) : QDialog (parent), hooks_ (std::move (hooks))
{
   setWindowTitle (T ("Sheet and remnant stock"));
   resize (980, 560);
   auto *root = new QVBoxLayout (this);
   auto *intro = new QLabel (T ("The sheets in the shop and the remnants kept from other jobs. “Use in this job” sets "
                                "its size as the sheet; when finished, “Keep the remnant” records what is left of the "
                                "last sheet and “Take off” removes the sheets the job used."));
   intro->setWordWrap (true);
   intro->setObjectName (QStringLiteral ("hint"));
   root->addWidget (intro);

   auto *filters = new QHBoxLayout;
   filter_ = new QLineEdit;
   filter_->setPlaceholderText (T ("Search by material, size, location or note"));
   filter_->setClearButtonEnabled (true);
   thisMaterial_ = new QCheckBox;
   filters->addWidget (filter_, 1);
   filters->addWidget (thisMaterial_);
   root->addLayout (filters);

   table_ = new QTableWidget (0, 7);
   table_->setHorizontalHeaderLabels ({T ("Type"), T ("Material"), T ("Thickness"), T ("Size"), T ("Quantity"), T ("Location"), T ("Note")});
   table_->setEditTriggers (QAbstractItemView::NoEditTriggers);
   table_->setSelectionBehavior (QAbstractItemView::SelectRows);
   table_->setSelectionMode (QAbstractItemView::SingleSelection);
   table_->verticalHeader ()->hide ();
   table_->horizontalHeader ()->setStretchLastSection (true);
   table_->setAlternatingRowColors (true);
   table_->setWordWrap (false);
   root->addWidget (table_, 1);

   totals_ = new QLabel;
   totals_->setTextFormat (Qt::RichText);
   root->addWidget (totals_);
   status_ = new QLabel;
   status_->setTextFormat (Qt::RichText);
   status_->setWordWrap (true);
   root->addWidget (status_);

   auto *row1 = new QHBoxLayout;
   auto *add = new QPushButton (T ("Add…"));
   edit_ = new QPushButton (T ("Edit…"));
   remove_ = new QPushButton (T ("Remove"));
   Theme::setIcon (remove_, QStringLiteral ("trash"));
   use_ = new QPushButton (T ("Use in this job"));
   use_->setObjectName (QStringLiteral ("accent"));
   use_->setToolTip (T ("Its size becomes the job’s sheet (you need to nest again)"));
   keep_ = new QPushButton (T ("Keep this job’s remnant"));
   keep_->setToolTip (T ("Records in stock the usable remnant the last sheet of the job leaves"));
   take_ = new QPushButton (T ("Take off the job’s sheets"));
   take_->setToolTip (T ("Removes from the chosen entry the sheets the job uses (once they have been cut)"));
   auto *close = new QPushButton (T ("Close"));
   row1->addWidget (add);
   row1->addWidget (edit_);
   row1->addWidget (remove_);
   row1->addStretch ();
   row1->addWidget (keep_);
   row1->addWidget (take_);
   row1->addWidget (use_);
   row1->addWidget (close);
   root->addLayout (row1);

   connect (filter_, &QLineEdit::textChanged, this, &StockDialog::refresh);
   connect (thisMaterial_, &QCheckBox::toggled, this, &StockDialog::refresh);
   connect (table_, &QTableWidget::itemSelectionChanged, this, [this] {
      const bool sel = selected () >= 0;
      for (QPushButton *b : {use_, edit_, remove_, take_}) {
         b->setEnabled (sel);
      }
   });
   connect (table_, &QTableWidget::cellDoubleClicked, this, [this] { useSelected (); });
   connect (close, &QPushButton::clicked, this, &QDialog::accept);
   connect (use_, &QPushButton::clicked, this, [this] { useSelected (); });
   connect (keep_, &QPushButton::clicked, this, [this] { keepRemnant (); });
   connect (take_, &QPushButton::clicked, this, [this] { takeJobSheets (); });
   connect (add, &QPushButton::clicked, this, [this] {
      StockItem it;
      it.material = hooks_.material ? hooks_.material () : QString ();
      it.thickness = hooks_.thickness ? hooks_.thickness () : it.thickness;
      if (editItem (it, T ("Add to stock"))) {
         addItem (it);
      }
   });
   connect (edit_, &QPushButton::clicked, this, [this] {
      const int i = selected ();
      if (i < 0) {
         return;
      }
      StockItem it = items_[static_cast<size_t> (i)];
      if (editItem (it, T ("Edit"))) {
         items_[static_cast<size_t> (i)] = it;
         Stock::save (items_);
         refresh ();
      }
   });
   connect (remove_, &QPushButton::clicked, this, [this] {
      const int i = selected ();
      if (i >= 0) {
         items_.erase (items_.begin () + i);
         Stock::save (items_);
         refresh ();
      }
   });
   reload ();
}

void StockDialog::reload ()
{
   items_ = Stock::load ();
   const QString material = hooks_.material ? hooks_.material () : QString ();
   thisMaterial_->setText (T ("Only %1 of %2 mm").arg (material.isEmpty () ? T ("this material") : material,
                                                       mm (hooks_.thickness ? hooks_.thickness () : 0.0)));
   refresh ();
}

int StockDialog::selected () const
{
   const auto rows = table_->selectionModel ()->selectedRows ();
   if (rows.isEmpty () || rows.front ().row () >= static_cast<int> (rows_.size ())) {
      return -1;
   }
   return rows_[static_cast<size_t> (rows.front ().row ())];
}

void StockDialog::refresh ()
{
   const auto &c = Theme::colors ();
   const QString text = filter_->text ().trimmed ();
   const QString material = hooks_.material ? hooks_.material () : QString ();
   const double thickness = hooks_.thickness ? hooks_.thickness () : 0.0;
   const QSizeF largest = hooks_.largestPart ? hooks_.largestPart () : QSizeF ();
   rows_.clear ();
   for (size_t i = 0; i < items_.size (); ++i) {
      const StockItem &it = items_[i];
      if (thisMaterial_->isChecked () && (it.material != material || std::fabs (it.thickness - thickness) > 1e-6)) {
         continue;
      }
      if (!text.isEmpty ()) {
         const QString all = QStringList {it.material, it.sizeText (), it.location, it.note, it.remnant ? T ("remnant") : T ("sheet")}.join (QLatin1Char (' '));
         if (!all.contains (text, Qt::CaseInsensitive)) {
            continue;
         }
      }
      rows_.push_back (static_cast<int> (i));
   }
   // By material and thickness; within them, the remnants first (use them before a new sheet),
   // the smaller first.
   std::stable_sort (rows_.begin (), rows_.end (), [this] (int a, int b) {
      const StockItem &x = items_[static_cast<size_t> (a)], &y = items_[static_cast<size_t> (b)];
      return std::make_tuple (x.material, x.thickness, !x.remnant, x.width * x.height)
             < std::make_tuple (y.material, y.thickness, !y.remnant, y.width * y.height);
   });
   table_->setRowCount (static_cast<int> (rows_.size ()));
   int sheets = 0, remnants = 0;
   double area = 0.0;
   for (size_t r = 0; r < rows_.size (); ++r) {
      const StockItem &it = items_[static_cast<size_t> (rows_[r])];
      const bool fits = largest.isEmpty () || (it.width + 1e-6 >= largest.width () && it.height + 1e-6 >= largest.height ())
                        || (it.width + 1e-6 >= largest.height () && it.height + 1e-6 >= largest.width ());
      const QStringList cells {it.remnant ? T ("Remnant") : T ("Sheet"), it.material, T ("%1 mm").arg (mm (it.thickness)), it.sizeText (),
                               QString::number (it.quantity), it.location, it.note};
      for (int col = 0; col < cells.size (); ++col) {
         auto *item = new QTableWidgetItem (cells[col]);
         if (col == 2 || col == 4) {
            item->setTextAlignment (Qt::AlignRight | Qt::AlignVCenter);
         }
         if (col == 0) {
            item->setForeground (it.remnant ? c.success : c.text);
         }
         if (!fits) {
            item->setForeground (c.muted);
            item->setToolTip (T ("The biggest part of the job does not fit here"));
         }
         table_->setItem (static_cast<int> (r), col, item);
      }
      (it.remnant ? remnants : sheets) += it.quantity;
      area += it.area ();
   }
   table_->resizeColumnsToContents ();
   for (int col : {1, 5}) {
      table_->setColumnWidth (col, std::min (table_->columnWidth (col), 220));
   }
   totals_->setText (items_.empty () ? T ("The stock is empty: add the sheets you have, or keep the remnant of a job.")
                                     : T ("<b>%1</b> %2 and <b>%3</b> %4 · %5 m²")
                                             .arg (sheets)
                                             .arg (sheets == 1 ? T ("sheet") : T ("sheets"))
                                             .arg (remnants)
                                             .arg (remnants == 1 ? T ("remnant") : T ("remnants"))
                                             .arg (QLocale ().toString (area, 'f', 1)));
   const bool sel = selected () >= 0;
   for (QPushButton *b : {use_, edit_, remove_, take_}) {
      b->setEnabled (sel);
   }
   keep_->setEnabled (hooks_.remnant && hooks_.remnant ().has_value ());
}

int StockDialog::shownCount () const
{
   return static_cast<int> (rows_.size ());
}

QString StockDialog::totalsText () const
{
   return totals_->text () + QLatin1Char ('\n') + status_->text ();
}

void StockDialog::setFilter (const QString &text)
{
   filter_->setText (text);
}

void StockDialog::setOnlyThisMaterial (bool on)
{
   thisMaterial_->setChecked (on);
}

void StockDialog::selectItem (int index)
{
   for (size_t r = 0; r < rows_.size (); ++r) {
      if (rows_[r] == index) {
         table_->selectRow (static_cast<int> (r));
      }
   }
}

bool StockDialog::addItem (const StockItem &item)
{
   StockItem it = item;
   if (!it.added.isValid ()) {
      it.added = QDateTime::currentDateTime ();
   }
   // The same kind of sheet in the same place: one more of it.
   auto same = std::find_if (items_.begin (), items_.end (), [&] (const StockItem &x) { return sameKind (x, it) && x.note == it.note; });
   if (same != items_.end ()) {
      same->quantity += it.quantity;
   } else {
      items_.push_back (it);
   }
   const bool ok = Stock::save (items_);
   refresh ();
   return ok;
}

bool StockDialog::useSelected ()
{
   const int i = selected ();
   if (i < 0 || !hooks_.use) {
      return false;
   }
   const StockItem &it = items_[static_cast<size_t> (i)];
   hooks_.use (it);
   status_->setText (T ("<span style='color:%1'>The job’s sheet is now %2 (%3, %4 mm). Nest again.</span>")
                           .arg (Theme::colors ().success.name (), it.sizeText (), it.material.toHtmlEscaped (), mm (it.thickness)));
   return true;
}

bool StockDialog::keepRemnant ()
{
   const std::optional<StockItem> r = hooks_.remnant ? hooks_.remnant () : std::nullopt;
   if (!r) {
      status_->setText (T ("This job leaves no usable remnant."));
      return false;
   }
   addItem (*r);
   status_->setText (T ("<span style='color:%1'>Remnant of %2 kept in stock.</span>").arg (Theme::colors ().success.name (), r->sizeText ()));
   return true;
}

bool StockDialog::takeJobSheets ()
{
   const int i = selected ();
   const int used = hooks_.sheetsUsed ? hooks_.sheetsUsed () : 0;
   if (i < 0) {
      status_->setText (T ("Choose from the list the sheet or remnant the job used."));
      return false;
   }
   if (used <= 0) {
      status_->setText (T ("The job has no parts on the sheet."));
      return false;
   }
   StockItem &it = items_[static_cast<size_t> (i)];
   const int taken = std::min (used, it.quantity);
   it.quantity -= taken;
   QString text = T ("Took off %1 %2 (%3).").arg (taken).arg (it.remnant ? T ("remnant") : T ("sheet"), it.sizeText ());
   if (taken < used) {
      text += T (" The job uses %1, but there were only %2.").arg (used).arg (taken);
   }
   if (it.quantity == 0) {
      items_.erase (items_.begin () + i);
      text += T (" None left.");
   }
   Stock::save (items_);
   refresh ();
   status_->setText (text);
   return true;
}

bool StockDialog::editItem (StockItem &it, const QString &title)
{
   QDialog d (this);
   d.setWindowTitle (title);
   auto *form = new QFormLayout (&d);
   auto *kind = new QComboBox;
   kind->addItems ({T ("Whole sheet"), T ("Remnant")});
   kind->setCurrentIndex (it.remnant ? 1 : 0);
   auto *material = new QComboBox;
   material->setEditable (true);
   for (const Material &m : Quoting::materials ()) {
      material->addItem (m.name);
   }
   material->setCurrentText (it.material);
   auto spin = [] (double v, double max, int decimals) {
      auto *s = new DecimalSpinBox;
      s->setRange (0.1, max);
      s->setDecimals (decimals);
      s->setSuffix (T (" mm"));
      s->setValue (v);
      return s;
   };
   auto *thick = spin (it.thickness, 300, 2);
   auto *w = spin (it.width, 100000, 0);
   auto *h = spin (it.height, 100000, 0);
   auto *qty = new QSpinBox;
   qty->setRange (1, 100000);
   qty->setValue (std::max (1, it.quantity));
   auto *location = new QLineEdit (it.location);
   location->setPlaceholderText (T ("Rack, cart, area…"));
   auto *note = new QLineEdit (it.note);
   form->addRow (T ("Type"), kind);
   form->addRow (T ("Material"), material);
   form->addRow (T ("Thickness"), thick);
   form->addRow (T ("Width"), w);
   form->addRow (T ("Height"), h);
   form->addRow (T ("Quantity"), qty);
   form->addRow (T ("Location"), location);
   form->addRow (T ("Note"), note);
   auto *buttons = new QDialogButtonBox (QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
   buttons->button (QDialogButtonBox::Ok)->setText (T ("OK"));
   buttons->button (QDialogButtonBox::Cancel)->setText (T ("Cancel"));
   form->addRow (buttons);
   connect (buttons, &QDialogButtonBox::accepted, &d, &QDialog::accept);
   connect (buttons, &QDialogButtonBox::rejected, &d, &QDialog::reject);
   if (d.exec () != QDialog::Accepted) {
      return false;
   }
   it.remnant = kind->currentIndex () == 1;
   it.material = material->currentText ().trimmed ();
   it.thickness = thick->value ();
   it.width = w->value ();
   it.height = h->value ();
   it.quantity = qty->value ();
   it.location = location->text ().trimmed ();
   it.note = note->text ().trimmed ();
   return true;
}
