#include "Batch.hpp"

#include "I18n.hpp"
#include "MachineDialog.hpp"
#include "MainWindow.hpp"
#include "ManualLayout.hpp"
#include "PartIo.hpp"
#include "Project.hpp"
#include "nestalis/io/DxfImport.hpp"

#include <QDir>
#include <QLocale>

#include <algorithm>
#include <QEventLoop>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSaveFile>
#include <QTextStream>
#include <QTimer>

using nestalis::Part;

namespace
{
QString T (const char *utf8)
{
   return I18n::text (utf8);
}
} // namespace

namespace Batch
{
int run (MainWindow &w, const Options &o, QTextStream &out)
{
   auto fail = [&] (const QString &why) {
      out << T ("Error: %1").arg (why) << Qt::endl;
      return 1;
   };
   const QFileInfo input (o.input);
   if (o.input.isEmpty () || !input.isFile ()) {
      return fail (T ("the input file “%1” cannot be found").arg (o.input));
   }
   if (o.out.isEmpty ()) {
      return fail (T ("the output folder is missing (--out)"));
   }
   if (!QDir ().mkpath (o.out)) {
      return fail (T ("the output folder “%1” cannot be created").arg (o.out));
   }

   // The machine, by its name: one of the workshop's, or a typical one.
   if (!o.machine.isEmpty ()) {
      std::vector<MachineProfile> all = MachineDialog::shopMachines ();
      for (const MachineProfile &m : MachineDialog::presets ()) {
         all.push_back (m);
      }
      const MachineProfile *found = nullptr;
      for (const MachineProfile &m : all) {
         if (m.name.compare (o.machine, Qt::CaseInsensitive) == 0) {
            found = &m;
            break;
         }
      }
      if (!found) {
         for (const MachineProfile &m : all) {
            if (m.name.contains (o.machine, Qt::CaseInsensitive)) {
               found = &m;
               break;
            }
         }
      }
      if (!found) {
         QStringList names;
         for (const MachineProfile &m : all) {
            names << QStringLiteral ("  ") + m.name;
         }
         return fail (T ("there is no machine “%1”. These are the ones there are:\n%2").arg (o.machine, names.join (QLatin1Char ('\n'))));
      }
      MachineProfile chosen = *found;
      if (chosen.folder.isEmpty ()) {
         chosen.folder = w.machine ().folder;
      }
      w.setMachine (chosen);
   }

   // The input. Nothing here may open a window: errors are written out and the run stops.
   const QString suffix = input.suffix ().toLower ();
   bool nest = o.nest;
   if (suffix == QLatin1String ("nestalis")) {
      ProjectData d;
      QString error;
      if (!Project::readFile (o.input, d, &error)) {
         return fail (error);
      }
      if (!w.openProject (o.input)) {
         return fail (T ("the project “%1” could not be opened").arg (o.input));
      }
      nest = nest || d.layout.items.empty ();
   } else if (suffix == QLatin1String ("csv") || suffix == QLatin1String ("tsv")) {
      QStringList problems;
      const bool any = w.loadPartList (o.input, &problems);
      for (const QString &p : problems) {
         out << T ("Warning: %1").arg (p) << Qt::endl;
      }
      if (!any) {
         return fail (T ("the list has no part that can be loaded"));
      }
      nest = true;
   } else if (suffix == QLatin1String ("dxf")) {
      const nestalis::DxfImportResult r = nestalis::DxfImport::fromFile (QFile::encodeName (o.input).toStdString (), input.completeBaseName ().toStdString ());
      if (!r.error.empty () || r.parts.empty ()) {
         return fail (T ("the DXF has no recognisable closed contours"));
      }
      w.addParts (r.parts, input.fileName ());
      nest = true;
   } else if (suffix == QLatin1String ("svg")) {
      std::vector<Part> parts;
      QString error;
      if (!PartIo::readFile (o.input, parts, &error) || parts.empty ()) {
         return fail (error.isEmpty () ? T ("the SVG has no closed parts") : error);
      }
      w.addParts (std::move (parts), input.fileName ());
      nest = true;
   } else {
      return fail (T ("“%1” is not a list (CSV), a drawing (SVG, DXF) or a project (.nestalis)").arg (input.fileName ()));
   }

   // The job's settings.
   if (!o.sheet.isEmpty ()) {
      const QRegularExpressionMatch m = QRegularExpression (QStringLiteral ("^\\s*(\\d+(?:[.,]\\d+)?)\\s*[xX×*]\\s*(\\d+(?:[.,]\\d+)?)\\s*$")).match (o.sheet);
      if (!m.hasMatch ()) {
         return fail (T ("the sheet is written width x height in mm, for example 3000x1500"));
      }
      w.setSheetSize (m.captured (1).replace (QLatin1Char (','), QLatin1Char ('.')).toDouble (), m.captured (2).replace (QLatin1Char (','), QLatin1Char ('.')).toDouble ());
      nest = true;
   }
   if (o.margin >= 0.0) {
      w.setMargin (o.margin);
      nest = true;
   }
   if (o.spacing >= 0.0) {
      w.setSpacing (o.spacing);
      nest = true;
   }
   if (o.sets > 1) {
      w.multiplyQuantities (o.sets);
      nest = true;
   }
   if (o.seconds >= 0) {
      w.setOptimiseSeconds (o.seconds);
   }

   if (nest) {
      out << T ("Nesting %1 parts…").arg (w.units ()) << Qt::endl;
      QEventLoop loop;
      QObject::connect (&w, &MainWindow::nestingFinished, &loop, &QEventLoop::quit);
      QTimer::singleShot (0, &w, [&w] { w.startNesting (); });
      loop.exec ();
   }

   const nestalis::Solution sol = w.manualLayout ().solution ();
   const int placed = static_cast<int> (sol.placements.size ());
   const int missing = static_cast<int> (sol.unplaced.size ()); // filler parts that did not fit are not missing
   const int requested = placed + missing;
   if (placed == 0) {
      return fail (T ("no part fits on the sheet"));
   }

   // What the workshop takes: the project, the programs, the work sheet, the list.
   const QString base = input.completeBaseName ();
   const QDir dir (o.out);
   QStringList written;
   const QString project = dir.filePath (base + QStringLiteral (".nestalis"));
   if (!w.saveProject (project)) {
      return fail (T ("could not write %1").arg (project));
   }
   written << project;
   QString error;
   const QStringList programs = w.sendToMachine (o.out, &error, true);
   if (programs.isEmpty ()) {
      return fail (error);
   }
   written << programs;
   if (!std::any_of (programs.begin (), programs.end (), [] (const QString &p) { return p.endsWith (QLatin1String (".pdf"), Qt::CaseInsensitive); })) {
      const QString sheet = dir.filePath (base + T ("_shop_sheet.pdf"));
      if (w.exportWorkSheet (sheet)) {
         written << sheet;
      }
   }
   const QString csv = dir.filePath (base + T ("_parts.csv"));
   if (w.exportCsv (csv)) {
      written << csv;
   }
   if (o.labels) {
      const QString labels = dir.filePath (base + T ("_labels.pdf"));
      if (w.exportLabels (labels, true)) {
         written << labels;
      }
   }

   // The summary, for people and for programs.
   const double seconds = w.jobSeconds ();
   const double cost = seconds / 3600.0 * w.machine ().params.costPerHour;
   QJsonObject summary;
   summary[QStringLiteral ("input")] = input.absoluteFilePath ();
   summary[QStringLiteral ("machine")] = w.machine ().name;
   summary[QStringLiteral ("postprocessor")] = I18n::text (QString::fromStdString (w.currentPost ().name));
   summary[QStringLiteral ("partsRequested")] = requested;
   summary[QStringLiteral ("partsPlaced")] = placed;
   summary[QStringLiteral ("fillersLeft")] = static_cast<int> (sol.fillersLeft.size ());
   summary[QStringLiteral ("urgentSheets")] = w.urgentSheets (); // the urgent parts are all on sheets 1..N
   summary[QStringLiteral ("sheets")] = sol.binsUsed;
   summary[QStringLiteral ("utilization")] = sol.density;
   summary[QStringLiteral ("machineSeconds")] = seconds;
   summary[QStringLiteral ("machineCost")] = cost;
   QJsonArray files;
   for (const QString &f : written) {
      files.append (QDir::toNativeSeparators (QFileInfo (f).absoluteFilePath ()));
   }
   summary[QStringLiteral ("files")] = files;
   const QString json = dir.filePath (base + QStringLiteral ("_summary.json"));
   QSaveFile s (json);
   if (s.open (QIODevice::WriteOnly)) {
      s.write (QJsonDocument (summary).toJson ());
      s.commit ();
   }

   const QLocale loc;
   out << T ("Machine: %1").arg (w.machine ().name) << Qt::endl;
   out << T ("Parts placed: %1 of %2").arg (placed).arg (requested) << Qt::endl;
   out << T ("Sheets: %1 · utilisation %2 %").arg (sol.binsUsed).arg (loc.toString (sol.density * 100.0, 'f', 1)) << Qt::endl;
   out << T ("Machine time: %1 min · cost %2 €").arg (loc.toString (seconds / 60.0, 'f', 1), loc.toString (cost, 'f', 2)) << Qt::endl;
   out << T ("Files:") << Qt::endl;
   for (const QString &f : written) {
      out << QStringLiteral ("  ") << QDir::toNativeSeparators (f) << Qt::endl;
   }
   out << QStringLiteral ("  ") << QDir::toNativeSeparators (json) << Qt::endl;
   if (!sol.fillersLeft.empty ()) {
      out << T ("Filler parts left out (no room): %1").arg (sol.fillersLeft.size ()) << Qt::endl;
   }
   if (const int u = w.urgentSheets (); u > 0) {
      out << T ("Urgent parts: on sheets 1–%1").arg (u) << Qt::endl;
   }
   if (missing > 0) {
      out << T ("Warning: %1 parts do not fit on the sheet").arg (missing) << Qt::endl;
      return 2;
   }
   return 0;
}
} // namespace Batch
