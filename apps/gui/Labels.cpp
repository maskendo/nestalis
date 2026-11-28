#include "Labels.hpp"
#include "I18n.hpp"

#include "nestalis/Config.hpp"
#include "nestalis/Geometry.hpp"

#include <QFontMetrics>
#include <QLocale>
#include <QPageLayout>
#include <QPageSize>
#include <QPainter>
#include <QPainterPath>
#include <QPdfWriter>

#include <algorithm>
#include <cmath>

using namespace nestalis;

namespace
{
QString T (const char *text)
{
   return I18n::text (text); // in the language of the interface
}

QColor pastel (int index)
{
   const double golden = 0.618033988749895;
   return QColor::fromHsv (static_cast<int> (std::fmod (0.12 + index * golden, 1.0) * 359.0), 62, 250);
}

/// Bar and space widths of the 107 Code 128 symbols (the last one, stop, has 7 elements).
const char *const kCode128[] = {
   "212222", "222122", "222221", "121223", "121322", "131222", "122213", "122312", "132212", "221213", "221312", "231212", "112232",
   "122132", "122231", "113222", "123122", "123221", "223211", "221132", "221231", "213212", "223112", "312131", "311222", "321122",
   "321221", "312212", "322112", "322211", "212123", "212321", "232121", "111323", "131123", "131321", "112313", "132113", "132311",
   "211313", "231113", "231311", "112133", "112331", "132131", "113123", "113321", "133121", "313121", "211331", "231131", "213113",
   "213311", "213131", "311123", "311321", "331121", "312113", "312311", "332111", "314111", "221411", "431111", "111224", "111422",
   "121124", "121421", "141122", "141221", "112214", "112412", "122114", "122411", "142112", "142211", "241211", "221114", "413111",
   "241112", "134111", "111242", "121142", "121241", "114212", "124112", "124211", "411212", "421112", "421211", "212141", "214121",
   "412121", "111143", "111341", "131141", "114113", "114311", "411113", "411311", "113141", "114131", "311141", "411131", "211412",
   "211214", "211232", "2331112",
};

struct Label {
   int part {-1};
   int sheet {-1}; ///< -1: several
   int unit {0};
   int quantity {1};
   QString sheets; ///< for a label per kind: "1, 3"
};

std::vector<Label> labelsOf (const Labels::Input &in, const std::vector<int> &numbers)
{
   const ManualLayout &layout = *in.layout;
   std::vector<Label> out;
   if (in.perPiece) {
      std::vector<const SolutionItem *> items;
      for (const SolutionItem &it : layout.items ()) {
         items.push_back (&it);
      }
      // As they come off the machine: sheet by sheet, then part by part.
      std::stable_sort (items.begin (), items.end (), [&] (const SolutionItem *a, const SolutionItem *b) {
         return a->binIndex != b->binIndex ? a->binIndex < b->binIndex : numbers[static_cast<size_t> (a->partIndex)] < numbers[static_cast<size_t> (b->partIndex)];
      });
      std::vector<int> unit (layout.parts ().size (), 0);
      for (const SolutionItem *it : items) {
         out.push_back (Label {it->partIndex, it->binIndex, ++unit[static_cast<size_t> (it->partIndex)], 1, QString ()});
      }
   } else {
      for (size_t p = 0; p < layout.parts ().size (); ++p) {
         if (numbers[p] == 0) {
            continue;
         }
         Label l;
         l.part = static_cast<int> (p);
         l.quantity = 0;
         QStringList sheets;
         for (const SolutionItem &it : layout.items ()) {
            if (it.partIndex == static_cast<int> (p)) {
               ++l.quantity;
               if (!sheets.contains (QString::number (it.binIndex + 1))) {
                  sheets << QString::number (it.binIndex + 1);
               }
            }
         }
         l.sheets = sheets.join (QStringLiteral (", "));
         out.push_back (l);
      }
      std::sort (out.begin (), out.end (), [&] (const Label &a, const Label &b) { return numbers[static_cast<size_t> (a.part)] < numbers[static_cast<size_t> (b.part)]; });
   }
   return out;
}
} // namespace

namespace Labels
{
std::vector<int> partNumbers (const ManualLayout &layout)
{
   std::vector<char> used (layout.parts ().size (), 0);
   for (const SolutionItem &it : layout.items ()) {
      if (it.partIndex >= 0 && static_cast<size_t> (it.partIndex) < used.size ()) {
         used[static_cast<size_t> (it.partIndex)] = 1;
      }
   }
   std::vector<int> numbers (used.size (), 0);
   int n = 0;
   for (size_t i = 0; i < used.size (); ++i) {
      if (used[i]) {
         numbers[i] = ++n;
      }
   }
   return numbers;
}

std::vector<bool> code128 (const QString &text)
{
   std::vector<int> values {104}; // start B
   int checksum = 104;
   int position = 1;
   for (const QChar ch : text) {
      const int code = ch.unicode () >= 32 && ch.unicode () < 127 ? ch.unicode () : '?';
      values.push_back (code - 32);
      checksum += (code - 32) * position++;
   }
   values.push_back (checksum % 103);
   values.push_back (106); // stop
   std::vector<bool> modules;
   for (int v : values) {
      bool bar = true;
      for (const char *w = kCode128[v]; *w; ++w) {
         modules.insert (modules.end (), static_cast<size_t> (*w - '0'), bar);
         bar = !bar;
      }
   }
   return modules;
}

int count (const Input &input)
{
   return input.layout ? static_cast<int> (labelsOf (input, partNumbers (*input.layout)).size ()) : 0;
}

bool writePdf (const QString &path, const Input &in)
{
   if (!in.layout) {
      return false;
   }
   const ManualLayout &layout = *in.layout;
   const std::vector<int> numbers = partNumbers (layout);
   const std::vector<Label> labels = labelsOf (in, numbers);
   if (labels.empty ()) {
      return false;
   }
   QPdfWriter pdf (path);
   pdf.setPageLayout (QPageLayout (QPageSize (QPageSize::A4), QPageLayout::Portrait, QMarginsF (0, 0, 0, 0)));
   pdf.setResolution (600); // fine enough for crisp bars
   pdf.setTitle (T ("Labels · %1").arg (in.job));
   pdf.setCreator (T ("Nestalis"));
   QPainter p;
   if (!p.begin (&pdf)) {
      return false;
   }
   const double dpmm = 600.0 / 25.4;
   auto u = [&] (double mm) { return mm * dpmm; };
   const int cols = 3, rows = 8;
   const double lw = 70.0, lh = 37.0, top = (297.0 - rows * lh) / 2.0;
   const QColor ink (20, 24, 30), muted (100, 108, 120);
   auto font = [&] (double pt, bool bold = false) {
      QFont f (QStringLiteral ("Helvetica"));
      f.setPointSizeF (pt);
      f.setBold (bold);
      p.setFont (f);
   };
   auto text = [&] (double x, double y, double w, double h, const QString &s, int align = Qt::AlignLeft | Qt::AlignVCenter) {
      p.drawText (QRectF (u (x), u (y), u (w), u (h)), align, QFontMetrics (p.font ()).elidedText (s, Qt::ElideRight, static_cast<int> (u (w))));
   };
   const QLocale loc;
   for (size_t i = 0; i < labels.size (); ++i) {
      const int slot = static_cast<int> (i % (cols * rows));
      if (i > 0 && slot == 0) {
         pdf.newPage ();
      }
      const Label &l = labels[i];
      const double x = (slot % cols) * lw, y = top + (slot / cols) * lh;
      const double pad = 4.0;
      // Cutting guide, very light: the sheets are pre-cut, this only helps on plain paper.
      p.setPen (QPen (QColor (225, 228, 232), u (0.1)));
      p.setBrush (Qt::NoBrush);
      p.drawRect (QRectF (u (x), u (y), u (lw), u (lh)));
      // Number chip.
      const int number = numbers[static_cast<size_t> (l.part)];
      p.setPen (Qt::NoPen);
      p.setBrush (pastel (l.part));
      p.drawRoundedRect (QRectF (u (x + pad), u (y + pad), u (11), u (7)), u (1.2), u (1.2));
      font (11, true);
      p.setPen (ink);
      text (x + pad, y + pad, 11, 7, QString::number (number), Qt::AlignCenter);
      const Part &part = layout.parts ()[static_cast<size_t> (l.part)];
      font (9.5, true);
      text (x + pad + 13, y + pad - 0.5, lw - 2 * pad - 13, 4.6, QString::fromStdString (part.id));
      const Box b = Geometry::boundingBox (part.shape.outer);
      font (7);
      p.setPen (muted);
      const QString size = T ("%1 × %2 mm").arg (loc.toString ((b.max_x - b.min_x) * Config::invSCALE (), 'f', 0),
                                                  loc.toString ((b.max_y - b.min_y) * Config::invSCALE (), 'f', 0));
      text (x + pad + 13, y + pad + 3.8, lw - 2 * pad - 13, 3.6,
            in.perPiece ? T ("%1  ·  sheet %2  ·  unit %3").arg (size).arg (l.sheet + 1).arg (l.unit)
                        : T ("%1  ·  %2 pcs  ·  sheets %3").arg (size).arg (l.quantity).arg (l.sheets));
      text (x + pad, y + pad + 8.4, lw - 2 * pad, 3.4, in.material.isEmpty () ? in.job : T ("%1  ·  %2").arg (in.job, in.material));
      // Barcode.
      const QString code = in.perPiece ? T ("S%1-P%2-%3").arg (number).arg (l.sheet + 1).arg (l.unit, 2, 10, QLatin1Char ('0'))
                                       : T ("S%1-X%2").arg (number).arg (l.quantity);
      const std::vector<bool> modules = code128 (code);
      const double quiet = 10.0;
      const double module = std::min (0.33, (lw - 2 * pad) / (modules.size () + 2 * quiet));
      const double width = module * modules.size ();
      const double bx = x + (lw - width) / 2.0, by = y + pad + 13.0, bh = lh - pad - 13.0 - pad - 3.2;
      p.setPen (Qt::NoPen);
      p.setBrush (Qt::black);
      for (size_t m = 0; m < modules.size ();) {
         if (!modules[m]) {
            ++m;
            continue;
         }
         size_t run = m;
         while (run < modules.size () && modules[run]) {
            ++run;
         }
         p.drawRect (QRectF (u (bx + m * module), u (by), u ((run - m) * module), u (bh)));
         m = run;
      }
      font (6.5);
      p.setPen (ink);
      text (x, by + bh + 0.3, lw, 3, code, Qt::AlignCenter);
   }
   p.end ();
   return true;
}
} // namespace Labels
