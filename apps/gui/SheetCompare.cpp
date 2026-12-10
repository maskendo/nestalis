#include "SheetCompare.hpp"
#include "I18n.hpp"
#include "SheetZones.hpp"
#include "Theme.hpp"

#include "nestalis/Config.hpp"
#include "nestalis/Geometry.hpp"

#include <QTimer>
#include <QDialogButtonBox>
#include <QHeaderView>
#include <QLabel>
#include <QLocale>
#include <QPainter>
#include <QPushButton>
#include <QStyledItemDelegate>
#include <QTableWidget>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>

using namespace nestalis;

namespace
{
QString T (const char *text)
{
   return I18n::text (text); // in the language of the interface
}

constexpr int kFraction = Qt::UserRole + 1;

/// A bar behind the number, as long as the value relative to the largest one.
class BarDelegate : public QStyledItemDelegate
{
public:
   using QStyledItemDelegate::QStyledItemDelegate;
   void paint (QPainter *p, const QStyleOptionViewItem &option, const QModelIndex &index) const override
   {
      const double f = index.data (kFraction).toDouble ();
      if (f > 0.0) {
         QColor c = Theme::colors ().accent;
         c.setAlpha (55);
         const QRectF r = QRectF (option.rect).adjusted (3, 5, -3, -5);
         p->save ();
         p->setRenderHint (QPainter::Antialiasing);
         p->setPen (Qt::NoPen);
         p->setBrush (c);
         p->drawRoundedRect (QRectF (r.left (), r.top (), r.width () * std::min (1.0, f), r.height ()), 3, 3);
         p->restore ();
      }
      QStyledItemDelegate::paint (p, option, index);
   }
};

enum Column { ColName, ColSheets, ColFit, ColUse, ColMaterial, ColCost, ColRemnant, ColNotes, Columns };
} // namespace

SheetCompareDialog::SheetCompareDialog (std::vector<Part> parts, NestConfig config, Material material,
                                        std::vector<SheetCandidate> candidates, QWidget *parent, std::vector<QRectF> zones)
   : QDialog (parent)
   , parts_ (std::move (parts))
   , config_ (std::move (config))
   , zones_ (std::move (zones))
   , material_ (std::move (material))
   , candidates_ (std::move (candidates))
   , results_ (candidates_.size ())
{
   setWindowTitle (T ("Compare sheet formats"));
   auto *v = new QVBoxLayout (this);
   auto *intro = new QLabel (T ("This job nested on each commercial format and on what the stock has of its material "
                                "(%1, %2 mm): how many sheets, how much of them the parts use and what the material "
                                "costs. Quick first layouts: nesting with optimisation may save a little more.")
                                   .arg (material_.name)
                                   .arg (QLocale ().toString (material_.thickness, 'g', 4)));
   intro->setWordWrap (true);
   intro->setObjectName (QStringLiteral ("muted"));
   v->addWidget (intro);

   const QStringList headers {T ("Sheet"), T ("Sheets"), T ("Parts"), T ("Utilisation"), T ("Material"), T ("Cost"), T ("Remnant"), QString ()};
   table_ = new QTableWidget (static_cast<int> (candidates_.size ()), Columns);
   table_->setHorizontalHeaderLabels (headers);
   table_->verticalHeader ()->hide ();
   table_->setSelectionBehavior (QAbstractItemView::SelectRows);
   table_->setSelectionMode (QAbstractItemView::SingleSelection);
   table_->setEditTriggers (QAbstractItemView::NoEditTriggers);
   table_->setShowGrid (false);
   table_->setAlternatingRowColors (true);
   table_->setItemDelegateForColumn (ColUse, new BarDelegate (table_));
   table_->setItemDelegateForColumn (ColCost, new BarDelegate (table_));
   for (int row = 0; row < static_cast<int> (candidates_.size ()); ++row) {
      const SheetCandidate &c = candidates_[static_cast<size_t> (row)];
      auto *name = new QTableWidgetItem (c.name);
      if (c.current) {
         QFont f = name->font ();
         f.setBold (true);
         name->setFont (f);
      }
      name->setToolTip (c.fromStock ? (c.stock.location.isEmpty () ? c.stock.note : c.stock.location + T (" · ") + c.stock.note) : QString ());
      table_->setItem (row, ColName, name);
      for (int col = ColSheets; col < Columns; ++col) {
         auto *item = new QTableWidgetItem (col == ColSheets ? T ("…") : QString ());
         item->setTextAlignment ((col == ColNotes ? Qt::AlignLeft : Qt::AlignRight) | Qt::AlignVCenter);
         table_->setItem (row, col, item);
      }
   }
   table_->horizontalHeader ()->setSectionResizeMode (QHeaderView::ResizeToContents);
   table_->horizontalHeader ()->setSectionResizeMode (ColNotes, QHeaderView::Stretch);
   table_->horizontalHeader ()->setMinimumSectionSize (70);
   v->addWidget (table_, 1);

   status_ = new QLabel;
   status_->setObjectName (QStringLiteral ("muted"));
   status_->setWordWrap (true);
   v->addWidget (status_);

   auto *buttons = new QDialogButtonBox (QDialogButtonBox::Close);
   buttons->button (QDialogButtonBox::Close)->setText (T ("Close"));
   use_ = buttons->addButton (T ("Use this sheet"), QDialogButtonBox::AcceptRole);
   use_->setAutoDefault (false);
   v->addWidget (buttons);
   connect (buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
   connect (use_, &QPushButton::clicked, this, [this] {
      chosen_ = table_->currentRow ();
      accept ();
   });
   auto enable = [this] {
      const int row = table_->currentRow ();
      use_->setEnabled (row >= 0 && results_[static_cast<size_t> (row)].done && !candidates_[static_cast<size_t> (row)].current);
   };
   connect (table_, &QTableWidget::currentCellChanged, this, enable);
   connect (this, &SheetCompareDialog::allDone, this, enable);
   connect (table_, &QTableWidget::cellDoubleClicked, this, [this] (int row) {
      if (results_[static_cast<size_t> (row)].done && !candidates_[static_cast<size_t> (row)].current) {
         chosen_ = row;
         accept ();
      }
   });
   enable ();
   resize (1180, 560);

   if (candidates_.empty ()) {
      status_->setText (T ("There is nothing to compare."));
      return;
   }
   // One candidate after the other in the background; each result goes to the window as it comes.
   auto work = [this] {
      const int n = static_cast<int> (candidates_.size ());
      for (int i = 0; i < n && !stop_.load (); ++i) {
         const SheetCandidate c = candidates_[static_cast<size_t> (i)];
         QMetaObject::invokeMethod (this, [this, i, n, name = c.name] {
            status_->setText (T ("Nesting on %1… (%2 of %3)").arg (name).arg (i + 1).arg (n));
         }, Qt::QueuedConnection);
         const Bin bin = SheetZones::bin (c.width, c.height, zones_); // the job's zones to keep free, cut to this format
         NestConfig cfg = config_;
         cfg.timeLimitSec = 0.0;
         cfg.maxGenerations = 0;
         cfg.onImproved = nullptr;
         cfg.onGeneration = nullptr;
         cfg.onProgress = [this] (int, int) { return !stop_.load (); };
         cfg.shouldStop = [this] { return stop_.load (); };
         const Solution sol = NestingSolver::solve (parts_, bin, cfg);
         if (stop_.load ()) {
            break;
         }
         SheetResult r;
         r.done = true;
         r.sheets = sol.binsUsed;
         r.missing = static_cast<int> (sol.unplaced.size ());
         r.utilization = sol.utilization;
         // g/cm³ × mm³ / 1e6 = kg
         r.kg = c.width * c.height * material_.thickness * material_.density / 1e6 * r.sheets;
         r.cost = r.kg * material_.pricePerKg;
         r.remnant = r.sheets > 0 ? std::max (0.0, c.width - sol.usedWidth) : 0.0;
         QMetaObject::invokeMethod (this, [this, i, r] {
            results_[static_cast<size_t> (i)] = r;
            showResult (i);
         }, Qt::QueuedConnection);
      }
   };
#if QT_CONFIG(thread)
   worker_ = std::thread (work);
#else
   QTimer::singleShot (0, this, work); // one after the other here: there are no threads (a web browser)
#endif
}

SheetCompareDialog::~SheetCompareDialog ()
{
   stop_.store (true);
   if (worker_.joinable ()) {
      worker_.join ();
   }
}

const SheetCandidate *SheetCompareDialog::chosen () const
{
   return chosen_ >= 0 && chosen_ < static_cast<int> (candidates_.size ()) ? &candidates_[static_cast<size_t> (chosen_)] : nullptr;
}

int SheetCompareDialog::best () const
{
   int best = -1;
   for (int i = 0; i < static_cast<int> (results_.size ()); ++i) {
      const SheetResult &r = results_[static_cast<size_t> (i)];
      if (!r.done || r.missing > 0 || r.sheets == 0) {
         continue;
      }
      const SheetCandidate &c = candidates_[static_cast<size_t> (i)];
      if (c.fromStock && r.sheets > c.stock.quantity) {
         continue; // not enough of it
      }
      if (best < 0) {
         best = i;
         continue;
      }
      const SheetResult &b = results_[static_cast<size_t> (best)];
      if (r.cost < b.cost - 1e-6 || (std::fabs (r.cost - b.cost) <= 1e-6 && r.sheets < b.sheets)) {
         best = i;
      }
   }
   return best;
}

void SheetCompareDialog::showResult (int index)
{
   const SheetResult &r = results_[static_cast<size_t> (index)];
   const QLocale loc;
   const Theme::Palette &pal = Theme::colors ();
   table_->item (index, ColSheets)->setText (QString::number (r.sheets));
   QTableWidgetItem *fit = table_->item (index, ColFit);
   fit->setText (r.missing == 0 ? T ("all") : T ("%1 do not fit").arg (r.missing));
   fit->setForeground (r.missing == 0 ? pal.success : pal.danger);
   table_->item (index, ColUse)->setText (T ("%1 %").arg (loc.toString (r.utilization * 100.0, 'f', 1)));
   table_->item (index, ColUse)->setData (kFraction, r.utilization);
   table_->item (index, ColMaterial)->setText (T ("%1 kg").arg (loc.toString (r.kg, 'f', r.kg < 100 ? 1 : 0)));
   table_->item (index, ColCost)->setText (loc.toString (r.cost, 'f', 2) + T (" €"));
   table_->item (index, ColRemnant)->setText (r.remnant >= 1.0 ? T ("%1 mm").arg (loc.toString (r.remnant, 'f', 0)) : T ("—"));
   ++doneCount_;
   updateNotes ();
   if (finished ()) {
      const int b = best ();
      status_->setText (b >= 0 ? T ("Done. The cheapest sheet that takes every part: <b>%1</b>.").arg (candidates_[static_cast<size_t> (b)].name)
                               : T ("Done. No sheet takes every part."));
      if (b >= 0 && table_->currentRow () < 0) {
         table_->selectRow (b);
      }
      emit allDone ();
   }
}

void SheetCompareDialog::updateNotes ()
{
   // The cost bars, relative to the dearest; the best marks, among those where everything fits.
   double dearest = 0.0, leastWaste = -1.0;
   for (size_t i = 0; i < results_.size (); ++i) {
      const SheetResult &r = results_[i];
      if (r.done) {
         dearest = std::max (dearest, r.cost);
         if (r.missing == 0 && r.sheets > 0) {
            leastWaste = std::max (leastWaste, r.utilization);
         }
      }
   }
   const int cheapest = best ();
   const Theme::Palette &pal = Theme::colors ();
   for (int i = 0; i < static_cast<int> (results_.size ()); ++i) {
      const SheetResult &r = results_[static_cast<size_t> (i)];
      const SheetCandidate &c = candidates_[static_cast<size_t> (i)];
      if (!r.done) {
         continue;
      }
      table_->item (i, ColCost)->setData (kFraction, dearest > 0.0 ? r.cost / dearest : 0.0);
      QStringList notes;
      bool warn = false;
      if (c.current) {
         notes << T ("current");
      }
      if (c.fromStock) {
         if (r.sheets > c.stock.quantity) {
            notes << T ("only %1 in stock").arg (c.stock.quantity);
            warn = true;
         } else {
            notes << T ("%1 in stock").arg (c.stock.quantity);
         }
      }
      if (i == cheapest) {
         notes << T ("the cheapest");
      }
      if (r.missing == 0 && r.sheets > 0 && std::fabs (r.utilization - leastWaste) < 1e-9) {
         notes << T ("the least waste");
      }
      QTableWidgetItem *n = table_->item (i, ColNotes);
      n->setText (notes.join (T (" · ")));
      n->setForeground (warn ? pal.warning : (i == cheapest ? pal.success : pal.text));
   }
}
