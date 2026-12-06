#include "WorkSheet.hpp"
#include "I18n.hpp"
#include "PartLabel.hpp"

#include "nestalis/Config.hpp"
#include "nestalis/Geometry.hpp"
#include "nestalis/SheetMetal.hpp"

#include <QDate>
#include <QFontMetrics>
#include <QLocale>
#include <QPageLayout>
#include <QPageSize>
#include <QPainter>
#include <QPainterPath>
#include <QPdfWriter>

#include <algorithm>
#include <cmath>
#include <map>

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
   const int hue = static_cast<int> (std::fmod (0.12 + index * golden, 1.0) * 359.0);
   return QColor::fromHsv (hue, 62, 250);
}

QString duration (double seconds)
{
   const long s = std::lround (seconds);
   if (s >= 3600) {
      return T ("%1 h %2 min").arg (s / 3600).arg ((s % 3600) / 60, 2, 10, QLatin1Char ('0'));
   }
   return T ("%1 min %2 s").arg (s / 60).arg (s % 60, 2, 10, QLatin1Char ('0'));
}

QString num (double v, int decimals)
{
   return QLocale ().toString (v, 'f', decimals);
}
} // namespace

namespace WorkSheet
{
bool writePdf (const QString &path, const Input &in)
{
   if (!in.layout || !in.plans) {
      return false;
   }
   const ManualLayout &layout = *in.layout;
   const std::vector<CutSheetPlan> &plans = *in.plans;

   QPdfWriter pdf (path);
   pdf.setPageLayout (QPageLayout (QPageSize (QPageSize::A4), QPageLayout::Landscape, QMarginsF (0, 0, 0, 0)));
   pdf.setResolution (300);
   pdf.setTitle (T ("Shop sheet · %1").arg (in.job));
   pdf.setCreator (T ("Nestalis"));
   QPainter p;
   if (!p.begin (&pdf)) {
      return false;
   }
   p.setRenderHint (QPainter::Antialiasing);
   const double dpmm = 300.0 / 25.4;
   auto u = [&] (double mm) { return mm * dpmm; };
   const double pageW = 297.0, pageH = 210.0, left = 14.0, right = pageW - 14.0, width = right - left;
   const QColor ink (24, 28, 36), muted (110, 118, 130), rule (220, 224, 230), accent (99, 102, 241), red (220, 60, 60),
         green (22, 150, 90);
   auto font = [&] (double pt, bool bold = false) {
      QFont f (QStringLiteral ("Helvetica"));
      f.setPointSizeF (pt);
      f.setBold (bold);
      p.setFont (f);
   };
   auto text = [&] (double x, double y, double w, double h, const QString &s, int align = Qt::AlignLeft | Qt::AlignVCenter) {
      p.drawText (QRectF (u (x), u (y), u (w), u (h)), align, s);
   };
   auto hline = [&] (double x0, double x1, double y) {
      p.setPen (QPen (rule, u (0.25)));
      p.drawLine (QPointF (u (x0), u (y)), QPointF (u (x1), u (y)));
   };
   auto checkbox = [&] (double x, double y, const QString &label) {
      p.setPen (QPen (ink, u (0.3)));
      p.setBrush (Qt::NoBrush);
      p.drawRect (QRectF (u (x), u (y + 0.6), u (3.6), u (3.6)));
      font (9);
      p.setPen (ink);
      text (x + 6, y, 120, 4.8, label);
   };

   const int sheets = layout.sheetCount ();
   const QString date = QLocale ().toString (QDate::currentDate (), QLocale::ShortFormat);
   int page = 1;
   const int pages = 1 + sheets;
   auto header = [&] (const QString &title, const QString &subtitle) {
      p.fillRect (QRectF (0, 0, u (pageW), u (4)), accent);
      font (16, true);
      p.setPen (ink);
      text (left, 9, width, 9, title);
      font (9);
      p.setPen (muted);
      text (left, 9, width, 9, subtitle, Qt::AlignRight | Qt::AlignVCenter);
      hline (left, right, 20);
   };
   auto footer = [&] {
      font (7.5);
      p.setPen (muted);
      text (left, pageH - 9, width, 5, T ("Nestalis · shop sheet · %1 · page %2 of %3").arg (in.job).arg (page).arg (pages),
            Qt::AlignRight | Qt::AlignVCenter);
   };

   // Parts in the order of the list, numbered as on the drawings.
   std::map<int, int> number;
   std::vector<int> order;
   std::vector<int> total (layout.parts ().size (), 0);
   std::vector<std::vector<int>> onSheet (layout.parts ().size (), std::vector<int> (static_cast<size_t> (sheets), 0));
   for (const SolutionItem &it : layout.items ()) {
      if (it.partIndex < 0 || it.binIndex < 0 || it.binIndex >= sheets) {
         continue;
      }
      if (number.find (it.partIndex) == number.end ()) {
         number[it.partIndex] = 0;
      }
      ++total[static_cast<size_t> (it.partIndex)];
      ++onSheet[static_cast<size_t> (it.partIndex)][static_cast<size_t> (it.binIndex)];
   }
   for (size_t i = 0; i < layout.parts ().size (); ++i) {
      if (number.count (static_cast<int> (i))) {
         order.push_back (static_cast<int> (i));
         number[static_cast<int> (i)] = static_cast<int> (order.size ());
      }
   }
   auto partName = [&] (int part) { return QString::fromStdString (layout.parts ()[static_cast<size_t> (part)].id); };
   const Box box = layout.sheetBox ();
   const double sw = (box.max_x - box.min_x) * Config::invSCALE (), sh = (box.max_y - box.min_y) * Config::invSCALE ();

   // ================================================================== page 1: the job
   header (T ("Shop sheet"), T ("%1  ·  %2").arg (in.job, date));
   double y = 25;
   // Machine and material, two columns of facts.
   const CutParams &cp = in.params;
   QString programText = in.program;
   if (!in.sheetPrograms.empty ()) {
      QStringList names;
      for (const QString &n : in.sheetPrograms) {
         if (!n.isEmpty () && !names.contains (n)) {
            names << n;
         }
      }
      programText = names.size () == 1 ? names.front () : T ("one per sheet: %1").arg (names.join (T (", ")));
   }
   std::vector<std::pair<QString, QString>> facts;
   if (!in.order.isEmpty ()) {
      facts.push_back ({T ("Work order"), in.order});
   }
   if (!in.customer.isEmpty ()) {
      facts.push_back ({T ("Customer"), in.customer});
   }
   if (!in.batch.isEmpty ()) {
      facts.push_back ({T ("Heat / batch"), in.batch});
   }
   if (in.due.isValid ()) {
      facts.push_back ({T ("Due"), QLocale ().toString (in.due, QLocale::LongFormat)});
   }
   {
      int urgentLast = 0; // the urgent parts are on the first sheets: which ones to cut first
      for (const SolutionItem &it : layout.solution ().placements) {
         const Part &p = layout.parts ()[static_cast<size_t> (it.partIndex)];
         if (p.urgent && !p.filler) {
            urgentLast = std::max (urgentLast, it.binIndex + 1);
         }
      }
      if (urgentLast > 0) {
         facts.push_back ({T ("Urgent"), urgentLast == 1 ? T ("sheet 1: cut it first") : T ("sheets 1–%1: cut them first").arg (urgentLast)});
      }
   }
   if (facts.size () % 2 == 1) {
      facts.push_back ({QString (), QString ()});
   }
   std::vector<std::pair<QString, QString>> machineFacts = {
      {T ("Machine"), in.machine.name},
      {T ("Type"), MachineDialog::kindName (in.machine.kind)},
      {T ("Material"), in.material.isEmpty () ? T ("—") : in.material},
      {T ("Sheet"), T ("%1 × %2 mm").arg (num (sw, 0), num (sh, 0))},
      {T ("Cutting feed"), T ("%1 mm/min").arg (num (cp.feed, 0))},
      {T ("Pierce"), T ("%1 s").arg (num (cp.pierceSeconds, 2))},
      {T ("Lead-in length"), (cp.entryOnEdges ? T ("%1 mm, in the middle of a side").arg (num (cp.leadIn, 1)) : T ("%1 mm").arg (num (cp.leadIn, 1)))
                                 + (cp.leadArc ? QStringLiteral (" · ") + T ("arc") : QString ())},
      {T ("Kerf"), cp.kerf > 0.0 ? T ("%1 mm (already offset in the program)").arg (num (cp.kerf, 2)) : T ("no compensation")},
      {T ("Micro-joints"), cp.tabs > 0 ? T ("%1 per part, %2 mm long, on parts over %3 mm").arg (cp.tabs).arg (num (cp.tabWidth, 1), num (cp.tabMinSize, 0))
                                        : T ("no")},
      {T ("Program"), programText.isEmpty () ? T ("G-code exported from Nestalis (an M0 stop between sheets)") : programText},
   };
   // What the cutting table gives besides: the gas and its pressure, a power under full.
   if (!cp.gas.empty ()) {
      const QString gas = cp.gas == "Air" ? T ("Air") : QString::fromStdString (cp.gas);
      machineFacts.insert (machineFacts.begin () + 6, {T ("Gas"), cp.gasPressure > 0 ? T ("%1 at %2 bar").arg (gas, num (cp.gasPressure, 1)) : gas});
   }
   if (cp.power < 100) {
      machineFacts.insert (machineFacts.begin () + 6, {T ("Power"), T ("%1 %").arg (cp.power)});
   }
   facts.insert (facts.end (), machineFacts.begin (), machineFacts.end ());
   {
      bool marks = false;
      int drilled = 0;
      for (const CutSheetPlan &plan : plans) {
         marks |= plan.marks.size () > 2 * static_cast<size_t> (plan.markedHoles); // the numbers, besides the crosses
         drilled += plan.markedHoles;
      }
      if (cp.overcut > 0.0) {
         facts.push_back ({T ("Overcut"), T ("%1 mm when closing each contour").arg (num (cp.overcut, 1))});
      }
      if (cp.headShield) {
         int pieces = 0, held = 0, detours = 0;
         for (const CutSheetPlan &plan : plans) {
            pieces += static_cast<int> (plan.hazards.size ()) + plan.shieldHeld;
            held += plan.shieldHeld;
            detours += plan.shieldDetours;
         }
         facts.push_back ({T ("Head shield"), T ("%1 pieces may tip on slats %2 mm apart: %3 held with micro-joints, the head goes round "
                                                 "the rest (%4 moves). Take out any piece standing up before going on.")
                                                 .arg (pieces)
                                                 .arg (num (cp.slatPitch, 0))
                                                 .arg (held)
                                                 .arg (detours)});
      }
      {
         int bends = 0, bent = 0; // the press brake after the cut
         for (const auto &it : layout.items ()) {
            const size_t n = foldingLines (layout.parts ()[static_cast<size_t> (it.partIndex)]).size ();
            bends += static_cast<int> (n);
            bent += n > 0 ? 1 : 0;
         }
         if (bends > 0) {
            facts.push_back ({T ("Press brake"), T ("%1 bends on %2 parts after the cut; the bend lines are dashed in the drawings")
                                                     .arg (bends)
                                                     .arg (bent)});
         }
      }
      if (!layout.bin ().boundary.holes.empty ()) {
         facts.push_back ({T ("Zones kept free"), T ("%1 on every sheet, hatched in the drawings: no part there").arg (layout.bin ().boundary.holes.size ())});
      }
      if (cp.cornerLoop > 0.0) {
         int loops = 0;
         for (const CutSheetPlan &plan : plans) {
            loops += plan.cornerLoops;
         }
         facts.push_back ({T ("Corner loops"), T ("%1 mm on corners under %2° (%3 corners)").arg (num (cp.cornerLoop, 1), num (cp.cornerLoopAngle, 0)).arg (loops)});
      }
      if (cp.leadOut > 0.0) {
         facts.push_back ({T ("Lead-out"), (cp.leadArc ? T ("%1 mm, an arc into the scrap") : T ("%1 mm into the scrap")).arg (num (cp.leadOut, 1))});
      }
      if (drilled > 0) {
         facts.push_back ({T ("Holes to drill"),
                           T ("%1, marked with a cross (smaller than %2 mm): drill them afterwards").arg (drilled).arg (num (cp.markHolesBelow, 1))});
      }
      if (cp.sheetChange > 0.0) {
         facts.push_back ({T ("Sheet change"), T ("%1 min per sheet (added to the total)").arg (num (cp.sheetChange / 60.0, 1))});
      }
      if (marks) {
         facts.push_back ({T ("Engraving"), T ("each part’s number, before cutting (%1 %, %2 mm/min)").arg (cp.markPower).arg (num (cp.markFeed, 0))});
      }
   }
   for (size_t i = 0; i < facts.size (); ++i) {
      const double col = i % 2 == 0 ? left : left + width / 2 + 4;
      const double row = y + static_cast<double> (i / 2) * 6.2;
      font (8.5);
      p.setPen (muted);
      text (col, row, 34, 5.5, facts[i].first);
      font (9.5, true);
      p.setPen (ink);
      text (col + 34, row, width / 2 - 40, 5.5, QFontMetrics (p.font ()).elidedText (facts[i].second, Qt::ElideRight, static_cast<int> (u (width / 2 - 40)))); 
   }
   y += std::ceil (facts.size () / 2.0) * 6.2 + 4;
   if (!in.notes.trimmed ().isEmpty ()) {
      // Notes for the operator, in a box that stands out.
      const double boxH = 15;
      p.setPen (QPen (QColor (217, 119, 6), u (0.4)));
      p.setBrush (QColor (254, 243, 199));
      p.drawRoundedRect (QRectF (u (left), u (y), u (width), u (boxH)), u (1.5), u (1.5));
      p.setBrush (Qt::NoBrush);
      font (8.5, true);
      p.setPen (QColor (146, 64, 14));
      text (left + 3, y + 1, 50, 5, T ("Notes for the operator"));
      font (9.5);
      p.setPen (ink);
      text (left + 3, y + 5.5, width - 6, boxH - 6.5, in.notes.simplified (), Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap);
      y += boxH + 4;
   }

   // Sheets table (left) and parts table (right).
   const double colW = width / 2 - 4;
   font (11, true);
   p.setPen (ink);
   text (left, y, colW, 7, T ("Sheets"));
   text (left + width / 2 + 4, y, colW, 7, T ("Parts"));
   y += 8;
   const double tableTop = y;
   {
      const double c[] = {left, left + 16, left + 34, left + 56, left + 82, left + 104};
      font (8, true);
      p.setPen (muted);
      text (c[0], y, 16, 5, T ("Sheet"));
      text (c[1], y, 18, 5, T ("Parts"), Qt::AlignRight | Qt::AlignVCenter);
      text (c[2], y, 22, 5, T ("Pierc."), Qt::AlignRight | Qt::AlignVCenter);
      text (c[3], y, 26, 5, T ("Cut (m)"), Qt::AlignRight | Qt::AlignVCenter);
      text (c[4], y, 22, 5, T ("Time"), Qt::AlignRight | Qt::AlignVCenter);
      text (c[5], y, left + colW - c[5], 5, T ("Remnant"), Qt::AlignRight | Qt::AlignVCenter);
      y += 5.5;
      hline (left, left + colW, y);
      double seconds = 0.0, cut = 0.0;
      int pieces = 0, pierces = 0;
      for (int s = 0; s < sheets; ++s) {
         const CutSheetPlan *plan = static_cast<size_t> (s) < plans.size () ? &plans[static_cast<size_t> (s)] : nullptr;
         int count = 0;
         for (const auto &it : layout.items ()) {
            count += it.binIndex == s;
         }
         font (9);
         p.setPen (ink);
         y += 0.6;
         text (c[0], y, 16, 5, QString::number (s + 1));
         text (c[1], y, 18, 5, QString::number (count), Qt::AlignRight | Qt::AlignVCenter);
         text (c[2], y, 22, 5, plan ? QString::number (plan->pierces) : T ("—"), Qt::AlignRight | Qt::AlignVCenter);
         text (c[3], y, 26, 5, plan ? num (plan->cutLength / 1000.0, 1) : T ("—"), Qt::AlignRight | Qt::AlignVCenter);
         text (c[4], y, 22, 5, plan ? duration (plan->seconds) : T ("—"), Qt::AlignRight | Qt::AlignVCenter);
         const double rx = static_cast<size_t> (s) < in.remnants.size () ? in.remnants[static_cast<size_t> (s)] : -1.0;
         p.setPen (rx >= 0.0 ? green : muted);
         text (c[5], y, left + colW - c[5], 5, rx >= 0.0 ? T ("%1 × %2").arg (num (sw - rx, 0), num (sh, 0)) : T ("—"),
               Qt::AlignRight | Qt::AlignVCenter);
         y += 5.4;
         if (plan) {
            seconds += plan->seconds + (plan->pierces > 0 ? cp.sheetChange : 0.0);
            cut += plan->cutLength;
            pierces += plan->pierces;
         }
         pieces += count;
         if (y > pageH - 50) {
            break; // very long jobs: the rest is on the sheet pages
         }
      }
      hline (left, left + colW, y + 0.5);
      y += 1.2;
      font (9, true);
      p.setPen (ink);
      text (c[0], y, 16, 5, T ("Total"));
      text (c[1], y, 18, 5, QString::number (pieces), Qt::AlignRight | Qt::AlignVCenter);
      text (c[2], y, 22, 5, QString::number (pierces), Qt::AlignRight | Qt::AlignVCenter);
      text (c[3], y, 26, 5, num (cut / 1000.0, 1), Qt::AlignRight | Qt::AlignVCenter);
      text (c[4], y, 22, 5, duration (seconds), Qt::AlignRight | Qt::AlignVCenter);
      y += 9;
   }
   // Checks before starting, under the sheets.
   font (11, true);
   p.setPen (ink);
   text (left, y, colW, 7, T ("Before starting"));
   y += 8;
   checkbox (left, y, T ("Material and thickness checked"));
   y += 6;
   checkbox (left, y, T ("Machine origin at the bottom left corner of the sheet"));
   y += 6;
   checkbox (left, y, cp.kerf > 0.0 ? T ("G41/G42 compensation off (the program already has it)") : T ("Kerf compensation as the machine needs"));
   y += 6;
   checkbox (left, y, T ("Nozzle, lens or tool in good condition"));

   {
      // Parts table, right column.
      double ty = tableTop;
      const double x0 = left + width / 2 + 4;
      const double c[] = {x0, x0 + 10, x0 + colW - 52, x0 + colW - 32};
      font (8, true);
      p.setPen (muted);
      text (c[0], ty, 10, 5, T ("No."));
      text (c[1], ty, c[2] - c[1], 5, T ("Part"));
      text (c[2], ty, 16, 5, T ("Pcs"), Qt::AlignRight | Qt::AlignVCenter);
      text (c[3], ty, x0 + colW - c[3], 5, T ("Sheets"), Qt::AlignRight | Qt::AlignVCenter);
      ty += 5.5;
      hline (x0, x0 + colW, ty);
      int shown = 0;
      for (int part : order) {
         if (ty > pageH - 20) {
            font (8);
            p.setPen (muted);
            text (c[1], ty, colW, 5, T ("… and %1 more (see each sheet)").arg (static_cast<int> (order.size ()) - shown));
            break;
         }
         ty += 0.5;
         p.setPen (Qt::NoPen);
         p.setBrush (pastel (part));
         p.drawRoundedRect (QRectF (u (c[0]), u (ty + 0.7), u (7), u (3.8)), u (0.8), u (0.8));
         font (8, true);
         p.setPen (ink);
         text (c[0], ty, 7, 5.2, QString::number (number[part]), Qt::AlignCenter);
         font (9);
         const size_t bends = foldingLines (layout.parts ()[static_cast<size_t> (part)]).size ();
         const QString label = bends == 0 ? partName (part)
                                          : partName (part) + QStringLiteral (" · ") + (bends == 1 ? T ("1 bend") : T ("%1 bends").arg (bends));
         text (c[1], ty, c[2] - c[1] - 2, 5.2, QFontMetrics (p.font ()).elidedText (label, Qt::ElideRight, static_cast<int> (u (c[2] - c[1] - 2))));
         text (c[2], ty, 16, 5.2, QString::number (total[static_cast<size_t> (part)]), Qt::AlignRight | Qt::AlignVCenter);
         QStringList where;
         for (int s = 0; s < sheets; ++s) {
            if (onSheet[static_cast<size_t> (part)][static_cast<size_t> (s)] > 0) {
               where << QString::number (s + 1);
            }
         }
         font (8);
         p.setPen (muted);
         text (c[3], ty, x0 + colW - c[3], 5.2, QFontMetrics (p.font ()).elidedText (where.join (QStringLiteral (", ")), Qt::ElideRight, static_cast<int> (u (30))),
               Qt::AlignRight | Qt::AlignVCenter);
         ty += 5.0;
         ++shown;
      }
   }
   footer ();

   // ================================================================== one page per sheet
   std::map<std::pair<int, long>, LabelSpot> spots;
   for (int s = 0; s < sheets; ++s) {
      pdf.newPage ();
      ++page;
      const CutSheetPlan *plan = static_cast<size_t> (s) < plans.size () ? &plans[static_cast<size_t> (s)] : nullptr;
      int count = 0;
      for (const auto &it : layout.items ()) {
         count += it.binIndex == s;
      }
      header (T ("Sheet %1 of %2").arg (s + 1).arg (sheets),
              (plan ? T ("%1 parts  ·  %2 pierces  ·  %3 m of cut  ·  %4").arg (count).arg (plan->pierces).arg (num (plan->cutLength / 1000.0, 1), duration (plan->seconds))
                    : T ("%1 parts").arg (count))
                    + (static_cast<size_t> (s) < in.sheetPrograms.size () && !in.sheetPrograms[static_cast<size_t> (s)].isEmpty ()
                             ? T ("  ·  program %1").arg (in.sheetPrograms[static_cast<size_t> (s)])
                             : QString ()));

      // Drawing on the left: 2/3 of the page.
      const double drawW = width * 0.68, drawH = pageH - 20 - 24;
      const double k = std::min (drawW / sw, drawH / sh);
      const double ox = left, oy = 25 + (drawH - sh * k) / 2.0;
      p.save ();
      p.translate (u (ox), u (oy));
      p.scale (u (k), u (k));
      const double hair = 0.25 / k; // 0.25 mm on paper, in sheet mm
      p.setPen (QPen (QColor (150, 156, 166), hair));
      p.setBrush (QColor (248, 249, 251));
      p.drawRect (QRectF (0, 0, sw, sh));
      // Remnant.
      const double rx = static_cast<size_t> (s) < in.remnants.size () ? in.remnants[static_cast<size_t> (s)] : -1.0;
      if (rx >= 0.0 && rx < sw) {
         QColor fill = green;
         fill.setAlpha (28);
         p.setPen (Qt::NoPen);
         p.setBrush (fill);
         p.drawRect (QRectF (rx, 0, sw - rx, sh));
         QPen dash (green, 2 * hair, Qt::DashLine);
         p.setPen (dash);
         p.drawLine (QPointF (rx, 0), QPointF (rx, sh));
      }
      // Zones kept free (the clamps...): hatched, so the operator sees why nothing is there.
      for (const Ring &h : layout.bin ().boundary.holes) {
         QPainterPath zone;
         for (size_t i = 0; i < h.size (); ++i) {
            const QPointF pt (h[i].x * Config::invSCALE (), h[i].y * Config::invSCALE ()); // as the parts
            i == 0 ? zone.moveTo (pt) : zone.lineTo (pt);
         }
         zone.closeSubpath ();
         const QColor amber (190, 120, 20);
         p.save ();
         p.setClipPath (zone);
         p.setPen (QPen (amber, hair));
         const QRectF zb = zone.boundingRect ();
         const double step = 1.5 / k; // 1.5 mm apart on paper
         for (double t = zb.left () - zb.height (); t < zb.right (); t += step) {
            p.drawLine (QPointF (t, zb.bottom ()), QPointF (t + zb.height (), zb.top ()));
         }
         p.restore ();
         p.setPen (QPen (amber, 2 * hair));
         p.setBrush (Qt::NoBrush);
         p.drawPath (zone);
      }
      // Parts.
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
         p.setPen (QPen (QColor (60, 66, 80), hair));
         p.drawPath (path.translated (at));
         // Bend and marking lines, dashed: the operator sees what the press brake will get.
         const std::vector<Ring> marks = layout.marks (it.partIndex, it.rotationDeg);
         if (!marks.empty ()) {
            QPainterPath lines;
            for (const Ring &m : marks) {
               for (size_t i = 0; i < m.size (); ++i) {
                  const QPointF pt (m[i].x * Config::invSCALE (), m[i].y * Config::invSCALE ());
                  i == 0 ? lines.moveTo (pt) : lines.lineTo (pt);
               }
            }
            p.setBrush (Qt::NoBrush);
            p.setPen (QPen (QColor (200, 40, 40), 1.6 * hair, Qt::DashLine));
            p.drawPath (lines.translated (at));
         }
         const auto key = std::make_pair (it.partIndex, std::lround (it.rotationDeg * 1000.0));
         auto found = spots.find (key);
         if (found == spots.end ()) {
            found = spots.emplace (key, PartLabel::spot (shape)).first;
         }
         const QString label = QString::number (number[it.partIndex]);
         const double hmm = PartLabel::fitHeight (found->second, label, 0.0);
         if (hmm * k >= 1.4) {
            QFont f (QStringLiteral ("Helvetica"));
            f.setBold (true);
            f.setPixelSize (100);
            p.save ();
            p.translate (at + found->second.center);
            const double scale = std::min (hmm, 3.2 / k) / 100.0;
            p.scale (scale, scale);
            p.setFont (f);
            p.setPen (ink);
            p.drawText (QRectF (-300, -60, 600, 120), Qt::AlignCenter, label);
            p.restore ();
         }
      }
      // Pierce points (red), micro-joints (green ticks), the start (a ring with "1").
      if (plan) {
         p.setPen (Qt::NoPen);
         p.setBrush (red);
         const double dot = 0.55 / k;
         for (const CutContour &c : plan->contours) {
            if (!c.path.empty ()) {
               p.drawEllipse (QPointF (c.path[0].x, c.path[0].y), dot, dot);
            }
            for (size_t j = 1; j < c.path.size () && j < c.cutting.size (); ++j) {
               if (c.cutting[j] == 0) {
                  p.save ();
                  p.setPen (QPen (green, 3 * hair));
                  p.drawLine (QPointF (c.path[j - 1].x, c.path[j - 1].y), QPointF (c.path[j].x, c.path[j].y));
                  p.restore ();
               }
            }
         }
         if (!plan->contours.empty () && !plan->contours.front ().path.empty ()) {
            const CutPoint a = plan->contours.front ().path.front ();
            p.setBrush (Qt::NoBrush);
            p.setPen (QPen (red, 2 * hair));
            p.drawEllipse (QPointF (a.x, a.y), 2.2 / k, 2.2 / k);
         }
      }
      // Machine origin: bottom-left corner.
      p.setPen (QPen (accent, 3 * hair));
      p.drawLine (QPointF (0, sh), QPointF (8 / k, sh));
      p.drawLine (QPointF (0, sh), QPointF (0, sh - 8 / k));
      p.restore ();
      font (7.5);
      p.setPen (accent);
      text (ox, oy + sh * k + 0.8, 40, 4, T ("Origin X0 Y0"));
      p.setPen (muted);
      text (ox + 30, oy + sh * k + 0.8, drawW - 30, 4,
            T ("● pierce   ◯ program start") + (cp.tabs > 0 ? T ("▬ micro-joint   ") : QString ()) + (rx >= 0.0 ? T ("╌ remnant line (cut last)") : QString ()),
            Qt::AlignRight | Qt::AlignVCenter);

      // Right column: parts on this sheet and checks.
      const double x0 = left + drawW + 8, colW2 = right - x0;
      double ty = 25;
      font (11, true);
      p.setPen (ink);
      text (x0, ty, colW2, 7, T ("Parts to collect"));
      ty += 8;
      for (int part : order) {
         const int n = onSheet[static_cast<size_t> (part)][static_cast<size_t> (s)];
         if (n == 0) {
            continue;
         }
         if (ty > pageH - 78) {
            font (8);
            p.setPen (muted);
            text (x0, ty, colW2, 5, T ("… (more parts in the drawing)"));
            ty += 5;
            break;
         }
         p.setPen (Qt::NoPen);
         p.setBrush (pastel (part));
         p.drawRoundedRect (QRectF (u (x0), u (ty + 0.7), u (7), u (3.8)), u (0.8), u (0.8));
         font (8, true);
         p.setPen (ink);
         text (x0, ty, 7, 5.2, QString::number (number[part]), Qt::AlignCenter);
         font (9);
         text (x0 + 9, ty, colW2 - 22, 5.2, QFontMetrics (p.font ()).elidedText (partName (part), Qt::ElideRight, static_cast<int> (u (colW2 - 22))));
         font (9, true);
         text (x0 + colW2 - 12, ty, 12, 5.2, T ("× %1").arg (n), Qt::AlignRight | Qt::AlignVCenter);
         ty += 5.2;
         hline (x0, right, ty + 0.2);
         ty += 0.6;
      }
      ty = std::max (ty + 6, pageH - 72);
      font (11, true);
      p.setPen (ink);
      text (x0, ty, colW2, 7, T ("Control"));
      ty += 8;
      checkbox (x0, ty, T ("Sheet placed and squared"));
      ty += 6;
      checkbox (x0, ty, T ("Cut finished without incidents"));
      ty += 6;
      checkbox (x0, ty, T ("Parts collected and counted (%1)").arg (count));
      ty += 6;
      if (rx >= 0.0) {
         checkbox (x0, ty, T ("Remnant of %1 × %2 mm kept").arg (num (sw - rx, 0), num (sh, 0)));
         ty += 6;
      }
      ty += 5;
      font (8.5);
      p.setPen (muted);
      text (x0, ty, 20, 5, T ("Operator"));
      hline (x0 + 18, right, ty + 4.5);
      ty += 8;
      text (x0, ty, 20, 5, T ("Date"));
      hline (x0 + 18, right, ty + 4.5);
      footer ();
   }
   p.end ();
   return true;
}
} // namespace WorkSheet
