#include "MachineCompare.hpp"
#include "I18n.hpp"
#include "Theme.hpp"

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

namespace
{
QString T (const char *text)
{
   return I18n::text (text); // in the language of the interface
}

QString duration (double seconds)
{
   const long s = std::lround (seconds);
   return s >= 3600 ? T ("%1 h %2 min").arg (s / 3600).arg ((s % 3600) / 60, 2, 10, QLatin1Char ('0'))
                    : T ("%1 min %2 s").arg (s / 60).arg (s % 60, 2, 10, QLatin1Char ('0'));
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
         p->drawRoundedRect (QRectF (r.left (), r.top (), r.width () * f, r.height ()), 3, 3);
         p->restore ();
      }
      QStyledItemDelegate::paint (p, option, index);
   }
};
} // namespace

MachineCompareDialog::MachineCompareDialog (std::vector<MachineResult> results, QWidget *parent)
   : QDialog (parent), results_ (std::move (results))
{
   setWindowTitle (T ("Compare machines"));
   std::stable_sort (results_.begin (), results_.end (), [] (const MachineResult &a, const MachineResult &b) { return a.seconds < b.seconds; });
   auto *v = new QVBoxLayout (this);
   auto *intro = new QLabel (T ("How long this same job would take and cost (same sheets, same order and same "
                                "options) on each machine of the list. Each one has its sample values for its "
                                "material: compare the ones that suit yours."));
   intro->setWordWrap (true);
   intro->setObjectName (QStringLiteral ("muted"));
   v->addWidget (intro);

   double longest = 0.0, dearest = 0.0, fastest = 1e300, cheapest = 1e300;
   const MachineResult *now = nullptr;
   for (const MachineResult &r : results_) {
      longest = std::max (longest, r.seconds);
      dearest = std::max (dearest, r.cost);
      fastest = std::min (fastest, r.seconds);
      cheapest = std::min (cheapest, r.cost);
      if (r.current) {
         now = &r;
      }
   }
   const QStringList headers {T ("Machine"), T ("Time"), T ("Cost"), T ("Compared with the current one"), T ("Cut"), T ("Pierces"), QString ()};
   table_ = new QTableWidget (static_cast<int> (results_.size ()), headers.size ());
   table_->setHorizontalHeaderLabels (headers);
   table_->verticalHeader ()->hide ();
   table_->setSelectionBehavior (QAbstractItemView::SelectRows);
   table_->setSelectionMode (QAbstractItemView::SingleSelection);
   table_->setEditTriggers (QAbstractItemView::NoEditTriggers);
   table_->setShowGrid (false);
   table_->setAlternatingRowColors (true);
   table_->setItemDelegateForColumn (1, new BarDelegate (table_));
   table_->setItemDelegateForColumn (2, new BarDelegate (table_));
   const QLocale loc;
   for (int row = 0; row < static_cast<int> (results_.size ()); ++row) {
      const MachineResult &r = results_[static_cast<size_t> (row)];
      auto cell = [&] (int col, const QString &text, Qt::Alignment align = Qt::AlignLeft | Qt::AlignVCenter) {
         auto *item = new QTableWidgetItem (text);
         item->setTextAlignment (align);
         if (r.current) {
            QFont f = item->font ();
            f.setBold (true);
            item->setFont (f);
         }
         table_->setItem (row, col, item);
         return item;
      };
      cell (0, r.machine.name + (r.current ? T ("  (current)") : QString ()))->setToolTip (MachineDialog::kindName (r.machine.kind));
      cell (1, duration (r.seconds), Qt::AlignRight | Qt::AlignVCenter)->setData (kFraction, longest > 0 ? r.seconds / longest : 0.0);
      cell (2, loc.toString (r.cost, 'f', 2) + T (" €"), Qt::AlignRight | Qt::AlignVCenter)->setData (kFraction, dearest > 0 ? r.cost / dearest : 0.0);
      QString versus;
      if (now && !r.current && now->seconds > 0) {
         const double pct = 100.0 * (r.seconds - now->seconds) / now->seconds;
         versus = T ("%1%2 % of the time").arg (pct > 0 ? T ("+") : QString ()).arg (loc.toString (pct, 'f', 0));
      }
      QTableWidgetItem *vs = cell (3, versus, Qt::AlignRight | Qt::AlignVCenter);
      if (!versus.isEmpty ()) {
         vs->setForeground (r.seconds < now->seconds ? Theme::colors ().success : Theme::colors ().warning);
      }
      cell (4, T ("%1 m").arg (loc.toString (r.cutLength / 1000.0, 'f', 1)), Qt::AlignRight | Qt::AlignVCenter);
      cell (5, QString::number (r.pierces), Qt::AlignRight | Qt::AlignVCenter);
      QStringList notes;
      if (r.seconds <= fastest + 1e-9) {
         notes << T ("the fastest");
      }
      if (r.cost <= cheapest + 1e-9) {
         notes << T ("the cheapest");
      }
      QTableWidgetItem *note = cell (6, notes.join (T (" · ")));
      note->setForeground (Theme::colors ().success);
      if (r.current) {
         table_->selectRow (row);
      }
   }
   table_->horizontalHeader ()->setSectionResizeMode (QHeaderView::ResizeToContents);
   table_->horizontalHeader ()->setMinimumSectionSize (60);
   v->addWidget (table_, 1);

   auto *buttons = new QDialogButtonBox (QDialogButtonBox::Close);
   buttons->button (QDialogButtonBox::Close)->setText (T ("Close"));
   use_ = buttons->addButton (T ("Use this machine"), QDialogButtonBox::AcceptRole);
   use_->setAutoDefault (false);
   v->addWidget (buttons);
   connect (buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
   connect (use_, &QPushButton::clicked, this, [this] {
      chosen_ = table_->currentRow ();
      accept ();
   });
   auto enable = [this] {
      const int row = table_->currentRow ();
      use_->setEnabled (row >= 0 && !results_[static_cast<size_t> (row)].current);
   };
   connect (table_, &QTableWidget::currentCellChanged, this, enable);
   connect (table_, &QTableWidget::cellDoubleClicked, this, [this] (int row) {
      if (!results_[static_cast<size_t> (row)].current) {
         chosen_ = row;
         accept ();
      }
   });
   enable ();
   resize (1080, 540);
}

const MachineResult *MachineCompareDialog::chosen () const
{
   return chosen_ >= 0 && chosen_ < static_cast<int> (results_.size ()) ? &results_[static_cast<size_t> (chosen_)] : nullptr;
}
