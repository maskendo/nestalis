#include "QuoteDialog.hpp"
#include "FileDialogs.hpp"
#include "I18n.hpp"
#include "DecimalSpinBox.hpp"

#include "PartLabel.hpp"
#include "Theme.hpp"

#include "nestalis/Config.hpp"
#include "nestalis/Geometry.hpp"
#include "nestalis/SheetMetal.hpp"
#include "PressBrake.hpp"

#include <QComboBox>
#include <QDate>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QGridLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QMessageBox>
#include <QPainter>
#include <QPainterPath>
#include <QPdfWriter>
#include <QPushButton>
#include <QSettings>
#include <QTableWidget>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>
#include <map>

using namespace nestalis;

namespace
{
QString T (const char *utf8)
{
   return I18n::text (utf8); // in the language of the interface
}

const QLocale &es ()
{
   static const QLocale locale; // the language of the interface (I18n sets it at start)
   return locale;
}

QString euros (double v)
{
   return es ().toString (v, 'f', 2) + T (" €");
}

QString kg (double v)
{
   return v < 1.0 ? es ().toString (v * 1000.0, 'f', 0) + T (" g") : es ().toString (v, 'f', v < 100 ? 2 : 1) + T (" kg");
}

QString minutes (double seconds)
{
   const long s = std::lround (seconds);
   return s >= 3600 ? T ("%1 h %2 min").arg (s / 3600).arg ((s % 3600) / 60, 2, 10, QLatin1Char ('0'))
                    : T ("%1 min %2 s").arg (s / 60).arg (s % 60, 2, 10, QLatin1Char ('0'));
}

double mm2 (long double internalArea)
{
   return static_cast<double> (internalArea) * Config::invSCALE () * Config::invSCALE ();
}

Material make (const char *name, double density, double thickness, double price)
{
   return Material {T (name), density, thickness, price};
}

QColor pastel (int index)
{
   const double golden = 0.618033988749895;
   const int hue = static_cast<int> (std::fmod (0.12 + index * golden, 1.0) * 359.0);
   return QColor::fromHsv (hue, 70, 248);
}
} // namespace

// ==================================================================================== quoting

namespace Quoting
{

const std::vector<Material> &materials ()
{
   static const std::vector<Material> list {
      make ("Carbon steel (S235)", 7.85, 2.0, 1.20),
      make ("Stainless steel (AISI 304)", 7.93, 1.5, 4.50),
      make ("Aluminium (5754)", 2.70, 3.0, 5.80),
      make ("Brass", 8.50, 1.0, 9.00),
      make ("Plywood", 0.60, 4.0, 2.20),
      make ("MDF", 0.75, 18.0, 0.80),
      make ("Acrylic (PMMA)", 1.19, 3.0, 6.50),
   };
   return list;
}

QuoteSettings loadSettings ()
{
   QSettings s;
   s.beginGroup (QStringLiteral ("presupuesto"));
   QuoteSettings q;
   q.material = materials ().front ();
   q.job = I18n::text (s.value (QStringLiteral ("job"), T ("Unnamed job")).toString ());
   q.material.name = I18n::text (s.value (QStringLiteral ("material"), q.material.name).toString ()); // the usual ones, translated
   q.material.density = s.value (QStringLiteral ("density"), q.material.density).toDouble ();
   q.material.thickness = s.value (QStringLiteral ("thickness"), q.material.thickness).toDouble ();
   q.material.pricePerKg = s.value (QStringLiteral ("price"), q.material.pricePerKg).toDouble ();
   q.wholeSheets = s.value (QStringLiteral ("wholeSheets"), q.wholeSheets).toBool ();
   q.marginPct = s.value (QStringLiteral ("margin"), q.marginPct).toDouble ();
   q.pricePerBend = s.value (QStringLiteral ("plegado"), q.pricePerBend).toDouble ();
   s.endGroup ();
   q.press = PressBrakeSettings::load ().press;
   return q;
}

void saveSettings (const QuoteSettings &q)
{
   QSettings s;
   s.beginGroup (QStringLiteral ("presupuesto"));
   s.setValue (QStringLiteral ("job"), I18n::source (q.job));
   s.setValue (QStringLiteral ("material"), I18n::source (q.material.name)); // in Spanish: shown in any language
   s.setValue (QStringLiteral ("density"), q.material.density);
   s.setValue (QStringLiteral ("thickness"), q.material.thickness);
   s.setValue (QStringLiteral ("price"), q.material.pricePerKg);
   s.setValue (QStringLiteral ("wholeSheets"), q.wholeSheets);
   s.setValue (QStringLiteral ("margin"), q.marginPct);
   s.setValue (QStringLiteral ("plegado"), q.pricePerBend);
   s.endGroup ();
}

Quote compute (const ManualLayout &layout, const std::vector<CutSheetPlan> &plans, const std::vector<std::vector<int>> &itemsOf,
               const CutParams &machine, const QuoteSettings &settings)
{
   Quote q;
   const auto &items = layout.items ();
   const Box box = layout.sheetBox ();
   const double sheetMm2 = static_cast<double> (box.max_x - box.min_x) * static_cast<double> (box.max_y - box.min_y) * Config::invSCALE ()
                           * Config::invSCALE ();
   const double kgPerMm2 = settings.material.thickness * settings.material.density * 1e-6; // mm³ · g/cm³ = 1e-3 g
   q.sheets = layout.sheetCount ();
   q.sheetKg = sheetMm2 * kgPerMm2;

   // Material charged: whole sheets, or the last one only up to where it is used.
   double charged = q.sheets;
   if (!settings.wholeSheets && q.sheets > 0 && !items.empty ()) {
      const Solution sol = layout.solution ();
      const double length = (box.max_x - box.min_x) * Config::invSCALE ();
      charged = q.sheets - 1 + std::clamp (sol.usedWidth / std::max (1e-9, length), 0.0, 1.0);
   }
   q.materialKg = charged * q.sheetKg;
   q.materialCost = q.materialKg * settings.material.pricePerKg;

   // Area and machine time of every placed part.
   std::vector<double> area (items.size (), 0.0), time (items.size (), 0.0);
   double totalArea = 0.0;
   for (size_t i = 0; i < items.size (); ++i) {
      area[i] = std::fabs (mm2 (Geometry::area (layout.shape (items[i].partIndex, items[i].rotationDeg))));
      totalArea += area[i];
   }
   for (size_t s = 0; s < plans.size () && s < itemsOf.size (); ++s) {
      q.machineSeconds += plans[s].seconds;
      for (const CutStep &step : plans[s].steps) {
         if (step.contour < 0) {
            continue;
         }
         const int k = plans[s].contours[static_cast<size_t> (step.contour)].item;
         if (k >= 0 && static_cast<size_t> (k) < itemsOf[s].size ()) {
            time[static_cast<size_t> (itemsOf[s][static_cast<size_t> (k)])] += step.t1 - step.t0;
         }
      }
   }
   double totalTime = 0.0;
   for (double t : time) {
      totalTime += t;
   }
   // Changing sheets: once per sheet with parts; shared out like the cutting time.
   for (const CutSheetPlan &plan : plans) {
      if (plan.pierces > 0) {
         q.machineSeconds += machine.sheetChange;
      }
   }
   q.machineCost = q.machineSeconds / 3600.0 * machine.costPerHour;
   q.partsKg = totalArea * kgPerMm2;
   q.utilization = charged > 0.0 ? totalArea / (charged * sheetMm2) : 0.0;

   // Per kind of part.
   std::map<int, QuoteLine> lines;
   for (size_t i = 0; i < items.size (); ++i) {
      QuoteLine &l = lines[items[i].partIndex];
      l.part = items[i].partIndex;
      ++l.quantity;
      l.unitKg += area[i] * kgPerMm2;
      l.unitMaterial += totalArea > 0.0 ? q.materialCost * area[i] / totalArea : 0.0;
      l.unitMachine += totalTime > 0.0 ? q.machineCost * time[i] / totalTime : 0.0;
      // The press brake: so much a bend.
      const int bends = static_cast<int> (foldingLines (layout.parts ()[static_cast<size_t> (items[i].partIndex)]).size ());
      l.bends = bends;
      l.unitBending += bends * settings.pricePerBend;
      q.bends += bends;
      q.bendingCost += bends * settings.pricePerBend;
      // And by the hour: this piece's bends.
      if (settings.press.costPerHour > 0.0 && bends > 0) {
         const double seconds = bendingSeconds (0, bends, settings.press);
         l.unitBending += seconds / 3600.0 * settings.press.costPerHour;
         q.bendingSeconds += seconds;
      }
   }
   // A set-up for each kind of part that bends, shared out over its pieces.
   if (settings.press.costPerHour > 0.0) {
      for (auto &[part, l] : lines) {
         if (l.bends > 0) {
            const double seconds = bendingSeconds (1, 0, settings.press);
            l.unitBending += seconds / 3600.0 * settings.press.costPerHour;
            q.bendingSeconds += seconds;
            ++q.bendSetups;
         }
      }
      q.bendingCost += q.bendingSeconds / 3600.0 * settings.press.costPerHour;
   }
   const double factor = 1.0 + settings.marginPct / 100.0;
   for (auto &[part, l] : lines) {
      l.name = QString::fromStdString (layout.parts ()[static_cast<size_t> (part)].id);
      l.total = (l.unitMaterial + l.unitMachine + l.unitBending) * factor;
      l.unitKg /= l.quantity;
      l.unitMaterial /= l.quantity;
      l.unitMachine /= l.quantity;
      l.unitBending /= l.quantity;
      l.unitPrice = l.total / l.quantity;
      q.lines.push_back (l);
   }
   std::sort (q.lines.begin (), q.lines.end (), [] (const QuoteLine &a, const QuoteLine &b) { return a.part < b.part; });
   q.subtotal = q.materialCost + q.machineCost + q.bendingCost;
   q.margin = q.subtotal * settings.marginPct / 100.0;
   q.total = q.subtotal + q.margin;
   q.unplaced = static_cast<int> (layout.solution ().unplaced.size ()); // filler parts left out are not missing
   return q;
}

// ---------------------------------------------------------------------------------------- PDF

bool writePdf (const QString &path, const ManualLayout &layout, const Quote &q, const QuoteSettings &settings,
               const MachineProfile &machine, const std::vector<CutSheetPlan> &plans)
{
   QPdfWriter pdf (path);
   pdf.setPageSize (QPageSize (QPageSize::A4));
   pdf.setPageMargins (QMarginsF (0, 0, 0, 0));
   pdf.setResolution (300);
   pdf.setTitle (T ("Quote · %1").arg (settings.job));
   pdf.setCreator (T ("Nestalis"));
   QPainter p;
   if (!p.begin (&pdf)) {
      return false;
   }
   p.setRenderHint (QPainter::Antialiasing);
   const double dpmm = 300.0 / 25.4;
   auto u = [&] (double mm) { return mm * dpmm; };
   const double pageW = 210.0, pageH = 297.0, left = 18.0, right = pageW - 18.0, width = right - left;
   const QColor ink (24, 28, 36), muted (110, 118, 130), line (220, 224, 230), accent (99, 102, 241);
   auto font = [&] (double pt, bool bold = false) {
      QFont f (QStringLiteral ("Helvetica"));
      f.setPointSizeF (pt);
      f.setBold (bold);
      p.setFont (f);
   };
   auto text = [&] (double x, double y, double w, double h, const QString &s, int align = Qt::AlignLeft | Qt::AlignVCenter) {
      p.drawText (QRectF (u (x), u (y), u (w), u (h)), align, s);
   };
   int page = 1;
   auto footer = [&] {
      font (7.5);
      p.setPen (muted);
      text (left, pageH - 12, width, 5, T ("Nestalis · %1 · page %2").arg (settings.job).arg (page), Qt::AlignRight | Qt::AlignVCenter);
   };
   auto newPage = [&] {
      footer ();
      pdf.newPage ();
      ++page;
   };

   // ---- header
   p.fillRect (QRectF (0, 0, u (pageW), u (6)), accent);
   font (22, true);
   p.setPen (ink);
   text (left, 16, width, 12, T ("Quote"));
   font (11);
   p.setPen (muted);
   text (left, 28, width, 7, settings.job);
   text (left, 16, width, 12, es ().toString (QDate::currentDate (), QLocale::LongFormat), Qt::AlignRight | Qt::AlignVCenter);

   // ---- job data
   const Box box = layout.sheetBox ();
   const QString sheet = T ("%1 × %2 mm").arg (es ().toString ((box.max_x - box.min_x) * Config::invSCALE (), 'f', 0))
                               .arg (es ().toString ((box.max_y - box.min_y) * Config::invSCALE (), 'f', 0));
   const std::vector<std::pair<QString, QString>> facts {
      {T ("Material"), T ("%1, %2 mm").arg (settings.material.name).arg (es ().toString (settings.material.thickness, 'f', 1))},
      {T ("Sheets"), T ("%1 of %2 (%3 each)").arg (q.sheets).arg (sheet).arg (kg (q.sheetKg))},
      {T ("Utilisation"), T ("%1 % of the material charged").arg (es ().toString (q.utilization * 100.0, 'f', 1))},
      {T ("Machine"), machine.name},
      {T ("Machine time"), minutes (q.machineSeconds)},
   };
   double y = 42.0;
   for (const auto &f : facts) {
      font (9.5);
      p.setPen (muted);
      text (left, y, 42, 6, f.first);
      p.setPen (ink);
      text (left + 42, y, width - 42, 6, f.second);
      y += 6.5;
   }

   // ---- costs
   y += 4;
   p.setPen (Qt::NoPen);
   p.setBrush (QColor (245, 246, 250));
   std::vector<std::pair<QString, QString>> costs {
      {T ("Material (%1 at %2/kg)").arg (kg (q.materialKg)).arg (euros (settings.material.pricePerKg)), euros (q.materialCost)},
      {T ("Cutting (%1 at %2/h)").arg (minutes (q.machineSeconds)).arg (euros (machine.params.costPerHour)), euros (q.machineCost)},
   };
   const bool bending = q.bendingCost > 0.0;
   if (bending) {
      if (q.bendingSeconds > 0.0) {
         costs.push_back ({T ("Bending (%1 bends, %2 at %3/h)").arg (q.bends).arg (minutes (q.bendingSeconds)).arg (euros (settings.press.costPerHour))
                                 + (settings.pricePerBend > 0.0 ? QStringLiteral (" + ") + T ("%1 a bend").arg (euros (settings.pricePerBend)) : QString ()),
                           euros (q.bendingCost)});
      } else {
         costs.push_back ({T ("Bending (%1 bends at %2)").arg (q.bends).arg (euros (settings.pricePerBend)), euros (q.bendingCost)});
      }
   }
   costs.push_back ({T ("Subtotal"), euros (q.subtotal)});
   costs.push_back ({T ("Margin (%1 %)").arg (es ().toString (settings.marginPct, 'f', 0)), euros (q.margin)});
   p.drawRoundedRect (QRectF (u (left), u (y), u (width), u (bending ? 51 : 44)), u (3), u (3));
   double cy = y + 4;
   for (const auto &c : costs) {
      font (10);
      p.setPen (ink);
      text (left + 6, cy, width - 60, 6, c.first);
      text (right - 56, cy, 50, 6, c.second, Qt::AlignRight | Qt::AlignVCenter);
      cy += 7;
   }
   font (13, true);
   p.setPen (accent);
   text (left + 6, cy + 1, width - 60, 8, T ("Total (without VAT)"));
   text (right - 66, cy + 1, 60, 8, euros (q.total), Qt::AlignRight | Qt::AlignVCenter);
   y += bending ? 59 : 52;

   // ---- parts table
   const double cols[] = {left, left + 10, left + 92, left + 110, left + 136, left + 158};
   auto header = [&] (double at) {
      font (8.5, true);
      p.setPen (muted);
      text (cols[0], at, 10, 6, T ("No."));
      text (cols[1], at, 80, 6, T ("Part"));
      text (cols[2], at, 16, 6, T ("Qty"), Qt::AlignRight | Qt::AlignVCenter);
      text (cols[3], at, 24, 6, T ("Weight/unit"), Qt::AlignRight | Qt::AlignVCenter);
      text (cols[4], at, 20, 6, T ("Price/unit"), Qt::AlignRight | Qt::AlignVCenter);
      text (cols[5], at, right - cols[5], 6, T ("Amount"), Qt::AlignRight | Qt::AlignVCenter);
      p.setPen (QPen (line, u (0.3)));
      p.drawLine (QPointF (u (left), u (at + 6.5)), QPointF (u (right), u (at + 6.5)));
   };
   header (y);
   y += 8;
   for (size_t i = 0; i < q.lines.size (); ++i) {
      if (y > pageH - 25) {
         newPage ();
         y = 18;
         header (y);
         y += 8;
      }
      const QuoteLine &l = q.lines[i];
      font (9);
      p.setPen (ink);
      text (cols[0], y, 10, 5.5, QString::number (i + 1));
      const QString name = l.bends > 0 ? l.name + QStringLiteral (" · ") + (l.bends == 1 ? T ("1 bend") : T ("%1 bends").arg (l.bends)) : l.name;
      text (cols[1], y, 80, 5.5, QFontMetrics (p.font ()).elidedText (name, Qt::ElideRight, static_cast<int> (u (78))));
      text (cols[2], y, 16, 5.5, QString::number (l.quantity), Qt::AlignRight | Qt::AlignVCenter);
      text (cols[3], y, 24, 5.5, kg (l.unitKg), Qt::AlignRight | Qt::AlignVCenter);
      text (cols[4], y, 20, 5.5, euros (l.unitPrice), Qt::AlignRight | Qt::AlignVCenter);
      text (cols[5], y, right - cols[5], 5.5, euros (l.total), Qt::AlignRight | Qt::AlignVCenter);
      y += 5.8;
   }
   y += 3;
   font (8);
   p.setPen (muted);
   QStringList notes;
   notes << T ("Prices without VAT. Material is shared among the parts by area and cutting by the "
               "time each one takes.");
   notes << (settings.wholeSheets ? T ("Whole sheets are charged.")
                                  : T ("Of the last sheet only the used part is charged: the rest stays as a remnant."));
   if (q.unplaced > 0) {
      notes << T ("%1 parts of the list are not placed and are not included.").arg (q.unplaced);
   }
   for (const QString &n : notes) {
      if (y > pageH - 22) {
         newPage ();
         y = 18;
      }
      p.drawText (QRectF (u (left), u (y), u (width), u (10)), Qt::TextWordWrap, n);
      y += 5;
   }

   // ---- sheets, two per page
   std::map<int, int> number; // part -> line number
   for (size_t i = 0; i < q.lines.size (); ++i) {
      number[q.lines[i].part] = static_cast<int> (i) + 1;
   }
   std::map<std::pair<int, long>, LabelSpot> spots;
   const double sw = (box.max_x - box.min_x) * Config::invSCALE (), sh = (box.max_y - box.min_y) * Config::invSCALE ();
   for (int s = 0; s < q.sheets; ++s) {
      if (s % 2 == 0) {
         newPage ();
      }
      const double top = s % 2 == 0 ? 16.0 : 152.0;
      font (11, true);
      p.setPen (ink);
      int count = 0;
      for (const auto &it : layout.items ()) {
         count += it.binIndex == s;
      }
      const double seconds = static_cast<size_t> (s) < plans.size () ? plans[static_cast<size_t> (s)].seconds : 0.0;
      text (left, top, width, 7, T ("Sheet %1 of %2").arg (s + 1).arg (q.sheets));
      font (9);
      p.setPen (muted);
      text (left, top, width, 7, T ("%1 parts · cut %2").arg (count).arg (minutes (seconds)), Qt::AlignRight | Qt::AlignVCenter);
      const double k = std::min (width / sw, 118.0 / sh); // mm of paper per mm of sheet
      const double ox = left + (width - sw * k) / 2.0, oy = top + 10.0;
      p.save ();
      p.translate (u (ox), u (oy));
      p.scale (u (k), u (k));
      p.setPen (QPen (QColor (150, 156, 166), 0));
      p.setBrush (QColor (250, 250, 252));
      p.drawRect (QRectF (0, 0, sw, sh));
      for (const auto &it : layout.items ()) {
         if (it.binIndex != s) {
            continue;
         }
         const Polygon &shape = layout.shape (it.partIndex, it.rotationDeg);
         QPainterPath path;
         path.setFillRule (Qt::OddEvenFill);
         auto ring = [&] (const Ring &r) {
            for (size_t i = 0; i < r.size (); ++i) {
               const QPointF pt (r[i].x * Config::invSCALE (), r[i].y * Config::invSCALE ());
               i == 0 ? path.moveTo (pt) : path.lineTo (pt);
            }
            path.closeSubpath ();
         };
         ring (shape.outer);
         for (const Ring &h : shape.holes) {
            ring (h);
         }
         const QPointF at (it.tx * Config::invSCALE (), it.ty * Config::invSCALE ());
         p.setBrush (pastel (it.partIndex));
         p.setPen (QPen (QColor (60, 66, 80), 0));
         p.drawPath (path.translated (at));
         // Its number from the table.
         const auto key = std::make_pair (it.partIndex, std::lround (it.rotationDeg * 1000.0));
         auto found = spots.find (key);
         if (found == spots.end ()) {
            found = spots.emplace (key, PartLabel::spot (shape)).first;
         }
         const QString label = QString::number (number[it.partIndex]);
         const double hmm = PartLabel::fitHeight (found->second, label, 0.0);
         if (hmm * k >= 1.2) { // at least 1.2 mm on paper
            QFont f (QStringLiteral ("Helvetica"));
            f.setBold (true);
            f.setPixelSize (100);
            p.save ();
            p.translate (at + found->second.center);
            const double scale = std::min (hmm, 2.6 / k) / 100.0;
            p.scale (scale, scale);
            p.setFont (f);
            p.setPen (ink);
            p.drawText (QRectF (-300, -60, 600, 120), Qt::AlignCenter, label);
            p.restore ();
         }
      }
      p.restore ();
   }
   footer ();
   p.end ();
   return true;
}

} // namespace Quoting

// ==================================================================================== dialog

QuoteDialog::QuoteDialog (const ManualLayout &layout, const std::vector<CutSheetPlan> &plans,
                          const std::vector<std::vector<int>> &itemsOf, const MachineProfile &machine, const CutParams &params,
                          QWidget *parent)
   : QDialog (parent), layout_ (layout), plans_ (plans), itemsOf_ (itemsOf), machine_ (machine), params_ (params)
{
   setWindowTitle (T ("Quote"));
   Theme::applyTitleBar (this);
   resize (900, 640);

   auto *v = new QVBoxLayout (this);
   v->setContentsMargins (20, 18, 20, 16);
   v->setSpacing (14);

   auto field = [] (const QString &label, QWidget *w) {
      auto *box = new QVBoxLayout;
      box->setSpacing (4);
      auto *l = new QLabel (label);
      l->setObjectName (QStringLiteral ("fieldLabel"));
      box->addWidget (l);
      box->addWidget (w);
      return box;
   };
   auto spin = [] (double min, double max, int decimals, double step, const QString &suffix) {
      auto *s = new DecimalSpinBox;
      s->setRange (min, max);
      s->setDecimals (decimals);
      s->setSingleStep (step);
      s->setSuffix (suffix);
      s->setKeyboardTracking (false);
      s->setAlignment (Qt::AlignRight);
      return s;
   };

   job_ = new QLineEdit;
   job_->setPlaceholderText (T ("Customer, order or reference"));
   material_ = new QComboBox;
   for (const Material &m : Quoting::materials ()) {
      material_->addItem (m.name);
   }
   material_->addItem (T ("Other"));
   density_ = spin (0.05, 25, 2, 0.05, T (" g/cm³"));
   thickness_ = spin (0.1, 200, 1, 0.5, T (" mm"));
   price_ = spin (0, 1000, 2, 0.1, T (" €/kg"));
   charge_ = new QComboBox;
   charge_->addItems ({T ("Whole sheets"), T ("Only the used part (the remnant is kept)")});
   margin_ = spin (0, 500, 0, 5, T (" %"));
   bendPrice_ = spin (0, 1000, 2, 0.1, T (" €"));
   bendPrice_->setObjectName (QStringLiteral ("bendPrice"));
   bendPrice_->setToolTip (T ("What each bend at the press brake costs (the parts’ bend lines with an angle); 0: bending is not quoted"));

   auto *grid = new QGridLayout;
   grid->setHorizontalSpacing (12);
   grid->setVerticalSpacing (10);
   grid->addLayout (field (T ("Job"), job_), 0, 0, 1, 2);
   grid->addLayout (field (T ("Material"), material_), 0, 2, 1, 2);
   grid->addLayout (field (T ("Density"), density_), 1, 0);
   grid->addLayout (field (T ("Thickness"), thickness_), 1, 1);
   grid->addLayout (field (T ("Material price"), price_), 1, 2);
   grid->addLayout (field (T ("Margin"), margin_), 1, 3);
   grid->addLayout (field (T ("Charged material"), charge_), 2, 0, 1, 2);
   grid->addLayout (field (T ("Price per bend"), bendPrice_), 2, 2);
   for (int c = 0; c < 4; ++c) {
      grid->setColumnStretch (c, 1);
   }
   v->addLayout (grid);

   auto *sums = new QHBoxLayout;
   summary_ = new QLabel;
   summary_->setObjectName (QStringLiteral ("detail"));
   summary_->setTextFormat (Qt::RichText);
   summary_->setWordWrap (true);
   total_ = new QLabel;
   total_->setObjectName (QStringLiteral ("statValue"));
   total_->setAlignment (Qt::AlignRight | Qt::AlignVCenter);
   sums->addWidget (summary_, 1);
   sums->addWidget (total_);
   v->addLayout (sums);

   warning_ = new QLabel;
   warning_->setObjectName (QStringLiteral ("warning"));
   warning_->setWordWrap (true);
   warning_->hide ();
   v->addWidget (warning_);

   table_ = new QTableWidget (0, 9);
   table_->setHorizontalHeaderLabels ({T ("No."), T ("PART"), T ("QTY"), T ("WEIGHT/UNIT"), T ("MATERIAL/UNIT"), T ("CUT/UNIT"),
                                       T ("PRESS BRAKE/UNIT"), T ("PRICE/UNIT"), T ("AMOUNT")});
   table_->verticalHeader ()->hide ();
   table_->setEditTriggers (QAbstractItemView::NoEditTriggers);
   table_->setSelectionMode (QAbstractItemView::NoSelection);
   table_->setShowGrid (false);
   table_->horizontalHeader ()->setSectionResizeMode (1, QHeaderView::Stretch);
   for (int c : {0, 2, 3, 4, 5, 6, 7, 8}) {
      table_->horizontalHeader ()->setSectionResizeMode (c, QHeaderView::ResizeToContents);
   }
   v->addWidget (table_, 1);

   auto *buttons = new QDialogButtonBox;
   auto *pdfButton = buttons->addButton (T ("Export PDF…"), QDialogButtonBox::ActionRole); // not AcceptRole: the box would make it the default button
   pdfButton->setObjectName (QStringLiteral ("accent"));
   Theme::setIcon (pdfButton, QStringLiteral ("doc"), true);
   auto *close = buttons->addButton (T ("Close"), QDialogButtonBox::RejectRole);
   close->setIcon (QIcon ());
   // Enter in a field only confirms the value: it must not open the save dialog.
   for (QPushButton *b : {pdfButton, close}) {
      b->setAutoDefault (false);
      b->setDefault (false);
   }
   v->addWidget (buttons);
   connect (close, &QPushButton::clicked, this, &QDialog::reject);
   connect (pdfButton, &QPushButton::clicked, this, [this] {
      QSettings s;
      const QString last = s.value (QStringLiteral ("quote/lastPdf"), T ("quote.pdf")).toString ();
      const QString path = FileDialogs::getSaveFileName (this, T ("Export quote"), last, T ("PDF document (*.pdf)"));
      if (path.isEmpty ()) {
         return;
      }
      s.setValue (QStringLiteral ("quote/lastPdf"), path);
      if (!exportPdf (path)) {
         QMessageBox::warning (this, T ("Quote"), T ("Could not write the file:\n%1").arg (path));
      }
   });

   // Initial values: the last ones used.
   const QuoteSettings saved = Quoting::loadSettings ();
   filling_ = true;
   job_->setText (saved.job);
   const int index = material_->findText (saved.material.name);
   material_->setCurrentIndex (index >= 0 ? index : material_->count () - 1);
   density_->setValue (saved.material.density);
   thickness_->setValue (saved.material.thickness);
   price_->setValue (saved.material.pricePerKg);
   charge_->setCurrentIndex (saved.wholeSheets ? 0 : 1);
   margin_->setValue (saved.marginPct);
   bendPrice_->setValue (saved.pricePerBend);
   filling_ = false;

   connect (material_, QOverload<int>::of (&QComboBox::currentIndexChanged), this, &QuoteDialog::onMaterialChosen);
   for (QDoubleSpinBox *s : {density_, thickness_, price_, margin_, bendPrice_}) {
      connect (s, QOverload<double>::of (&QDoubleSpinBox::valueChanged), this, &QuoteDialog::recompute);
   }
   connect (charge_, QOverload<int>::of (&QComboBox::currentIndexChanged), this, &QuoteDialog::recompute);
   connect (job_, &QLineEdit::textChanged, this, &QuoteDialog::recompute);
   recompute ();
}

void QuoteDialog::onMaterialChosen (int index)
{
   if (filling_ || index < 0 || index >= static_cast<int> (Quoting::materials ().size ())) {
      return;
   }
   const Material &m = Quoting::materials ()[static_cast<size_t> (index)];
   filling_ = true;
   density_->setValue (m.density);
   thickness_->setValue (m.thickness);
   price_->setValue (m.pricePerKg);
   filling_ = false;
   recompute ();
}

QuoteSettings QuoteDialog::settings () const
{
   QuoteSettings s;
   s.job = job_->text ().trimmed ().isEmpty () ? T ("Unnamed job") : job_->text ().trimmed ();
   s.material.name = material_->currentText ();
   s.material.density = density_->value ();
   s.material.thickness = thickness_->value ();
   s.material.pricePerKg = price_->value ();
   s.wholeSheets = charge_->currentIndex () == 0;
   s.marginPct = margin_->value ();
   s.pricePerBend = bendPrice_->value ();
   s.press = PressBrakeSettings::load ().press;
   return s;
}

void QuoteDialog::recompute ()
{
   if (filling_) {
      return;
   }
   const QuoteSettings s = settings ();
   Quoting::saveSettings (s);
   quote_ = Quoting::compute (layout_, plans_, itemsOf_, params_, s);
   const Quote &q = quote_;
   summary_->setText (T ("Material: %1 · %2<br>Cutting: %3 · %4<br>Utilisation %5 %  ·  %6 sheets  ·  parts %7")
                            .arg (kg (q.materialKg), euros (q.materialCost), minutes (q.machineSeconds), euros (q.machineCost))
                            .arg (es ().toString (q.utilization * 100.0, 'f', 1))
                            .arg (q.sheets)
                            .arg (kg (q.partsKg)));
   if (q.bends > 0) {
      summary_->setText (summary_->text () + QStringLiteral ("<br>")
                         + (q.bendingSeconds > 0.0 ? T ("Press brake: %1 bends · %2 · %3").arg (q.bends).arg (minutes (q.bendingSeconds)).arg (euros (q.bendingCost))
                                                   : T ("Press brake: %1 bends · %2").arg (q.bends).arg (euros (q.bendingCost))));
   }
   total_->setText (T ("Total %1").arg (euros (q.total)));

   // Figures far from the usual ones are most likely a typo: say so.
   QStringList odd;
   if (s.material.pricePerKg > 30.0) {
      odd << T ("the material price (%1/kg) is very high for sheet").arg (euros (s.material.pricePerKg));
   }
   if (s.material.density > 22.0) {
      odd << T ("the density (%1 g/cm³) is higher than that of any metal").arg (es ().toString (s.material.density, 'f', 2));
   }
   if (s.material.thickness > 50.0) {
      odd << T ("the thickness (%1 mm) is unusual").arg (es ().toString (s.material.thickness, 'f', 1));
   }
   if (params_.costPerHour > 300.0) {
      odd << T ("the machine cost (%1/h) is very high").arg (euros (params_.costPerHour));
   }
   if (params_.feed < 50.0 || params_.pierceSeconds > 20.0) {
      odd << T ("the machine settings look unrealistic (speed %1 mm/min, pierce %2 s)")
                   .arg (es ().toString (params_.feed, 'f', 0), es ().toString (params_.pierceSeconds, 'f', 1));
   }
   warning_->setVisible (!odd.isEmpty ());
   warning_->setText (T ("Check the values: %1.").arg (odd.join (T ("; "))));
   total_->setToolTip (T ("Subtotal %1 + margin %2 (without VAT)").arg (euros (q.subtotal), euros (q.margin)));
   table_->setRowCount (static_cast<int> (q.lines.size ()));
   table_->setColumnHidden (6, q.bends == 0); // the press brake, only when some part bends
   for (int r = 0; r < static_cast<int> (q.lines.size ()); ++r) {
      const QuoteLine &l = q.lines[static_cast<size_t> (r)];
      const QStringList cells {QString::number (r + 1),
                               l.name,
                               QString::number (l.quantity),
                               kg (l.unitKg),
                               euros (l.unitMaterial),
                               euros (l.unitMachine),
                               l.bends > 0 ? QStringLiteral ("%1 · %2").arg (l.bends).arg (euros (l.unitBending)) : QStringLiteral ("—"),
                               euros (l.unitPrice),
                               euros (l.total)};
      for (int c = 0; c < cells.size (); ++c) {
         auto *item = new QTableWidgetItem (cells[c]);
         item->setTextAlignment (c == 1 ? Qt::AlignLeft | Qt::AlignVCenter : Qt::AlignRight | Qt::AlignVCenter);
         if (c == 4) {
            item->setToolTip (T ("Its share of the charged material, by area (no margin)"));
         } else if (c == 5) {
            item->setToolTip (T ("Its share of the machine time (no margin)"));
         } else if (c == 6) {
            item->setToolTip (T ("Bends of one unit and what they cost at the press brake (no margin)"));
         } else if (c == 7) {
            item->setToolTip (l.unitBending > 0.0 ? T ("Material %1 + cutting %2 + bending %3, plus the margin")
                                                        .arg (euros (l.unitMaterial), euros (l.unitMachine), euros (l.unitBending))
                                                  : T ("Material %1 + cutting %2, plus the margin").arg (euros (l.unitMaterial), euros (l.unitMachine)));
         }
         table_->setItem (r, c, item);
      }
   }
}

bool QuoteDialog::exportPdf (const QString &path)
{
   return Quoting::writePdf (path, layout_, quote_, settings (), machine_, plans_);
}
