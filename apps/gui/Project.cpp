#include "Project.hpp"
#include "I18n.hpp"
#include "PostDialog.hpp"

#include <cmath>
#include <algorithm>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>

using namespace nestalis;

namespace
{
const char *kFormat = "nestalis-proyecto";
constexpr int kVersion = 1;

QJsonArray ringToJson (const Ring &ring)
{
   QJsonArray a;
   for (const Point &p : ring) {
      a.append (static_cast<double> (p.x)); // exact up to 2^53: far beyond any sheet
      a.append (static_cast<double> (p.y));
   }
   return a;
}

bool ringFromJson (const QJsonValue &v, Ring &ring)
{
   if (!v.isArray ()) {
      return false;
   }
   const QJsonArray a = v.toArray ();
   if (a.size () % 2 != 0) {
      return false;
   }
   ring.clear ();
   ring.reserve (static_cast<size_t> (a.size () / 2));
   for (int i = 0; i + 1 < a.size (); i += 2) {
      // Numbers, and within what the geometry can hold (1e12 units: 100 km).
      if (!a[i].isDouble () || !a[i + 1].isDouble () || !(std::fabs (a[i].toDouble ()) <= 1e12) || !(std::fabs (a[i + 1].toDouble ()) <= 1e12)) {
         return false;
      }
      ring.push_back (Point {static_cast<i64> (a[i].toDouble ()), static_cast<i64> (a[i + 1].toDouble ())});
   }
   return true;
}

QJsonObject polygonToJson (const Polygon &p)
{
   QJsonObject o;
   o[QStringLiteral ("outer")] = ringToJson (p.outer);
   QJsonArray holes;
   for (const Ring &h : p.holes) {
      holes.append (ringToJson (h));
   }
   o[QStringLiteral ("holes")] = holes;
   return o;
}

bool polygonFromJson (const QJsonValue &v, Polygon &p)
{
   const QJsonObject o = v.toObject ();
   if (!ringFromJson (o.value (QStringLiteral ("outer")), p.outer) || p.outer.size () < 3) {
      return false;
   }
   p.holes.clear ();
   for (const QJsonValue &h : o.value (QStringLiteral ("holes")).toArray ()) {
      Ring ring;
      if (!ringFromJson (h, ring)) {
         return false;
      }
      p.holes.push_back (std::move (ring));
   }
   return true;
}

QJsonArray partsToJson (const std::vector<Part> &parts)
{
   QJsonArray a;
   for (const Part &p : parts) {
      QJsonObject o = polygonToJson (p.shape);
      o[QStringLiteral ("nombre")] = QString::fromStdString (p.id);
      o[QStringLiteral ("cantidad")] = p.copies;
      if (!p.rotations.empty ()) {
         QJsonArray turns;
         for (double a : p.rotations) {
            turns.append (a);
         }
         o[QStringLiteral ("giros")] = turns; // only these angles (grain direction, as drawn)
      }
      if (p.filler) {
         o[QStringLiteral ("relleno")] = true; // only in the space the others leave
      }
      if (p.urgent) {
         o[QStringLiteral ("urgente")] = true; // nested first, on the first sheets
      }
      if (!p.marks.empty ()) {
         QJsonArray marks; // bend and marking lines, to engrave
         for (const Ring &m : p.marks) {
            marks.append (ringToJson (m));
         }
         o[QStringLiteral ("marcas")] = marks;
         if (!p.bendAngles.empty ()) {
            QJsonArray folds; // how each of those folds: degrees, + up, - down, 0 only marked
            for (size_t i = 0; i < p.marks.size (); ++i) {
               folds.append (p.bendAngle (i));
            }
            o[QStringLiteral ("plegados")] = folds;
         }
      }
      a.append (o);
   }
   return a;
}

/// The biggest sheet a project may have (mm), and the same in internal units: far beyond any
/// real sheet, far below what the integer geometry can hold.
constexpr double kMaxMm = 100000.0;
constexpr double kMaxUnits = 1e12;

bool partsFromJson (const QJsonValue &v, std::vector<Part> &parts)
{
   parts.clear ();
   for (const QJsonValue &e : v.toArray ()) {
      Part p;
      const QJsonObject o = e.toObject ();
      p.id = o.value (QStringLiteral ("nombre")).toString ().toStdString ();
      p.copies = std::clamp (o.value (QStringLiteral ("cantidad")).toInt (1), 1, 9999); // as the quantity box takes
      p.filler = o.value (QStringLiteral ("relleno")).toBool (false);
      p.urgent = !p.filler && o.value (QStringLiteral ("urgente")).toBool (false);
      const QJsonArray folds = o.value (QStringLiteral ("plegados")).toArray ();
      int markIndex = 0;
      for (const QJsonValue &m : o.value (QStringLiteral ("marcas")).toArray ()) {
         Ring ring;
         const double fold = std::clamp (folds.at (markIndex++).toDouble (0.0), -179.0, 179.0);
         if (ringFromJson (m, ring) && ring.size () >= 2) {
            p.marks.push_back (std::move (ring));
            p.bendAngles.push_back (std::isfinite (fold) ? fold : 0.0);
         }
      }
      if (std::all_of (p.bendAngles.begin (), p.bendAngles.end (), [] (double a) { return a == 0.0; })) {
         p.bendAngles.clear ();
      }
      for (const QJsonValue &a : o.value (QStringLiteral ("giros")).toArray ()) {
         if (a.isDouble () && std::isfinite (a.toDouble ())) {
            p.rotations.push_back (a.toDouble ());
         }
      }
      if (!polygonFromJson (o, p.shape)) {
         return false;
      }
      parts.push_back (std::move (p));
   }
   return true;
}
} // namespace

namespace Project
{
QByteArray toJson (const ProjectData &d)
{
   QJsonObject root;
   root[QStringLiteral ("formato")] = QLatin1String (kFormat);
   root[QStringLiteral ("version")] = kVersion;
   root[QStringLiteral ("piezas")] = partsToJson (d.parts);

   QJsonObject sheet;
   sheet[QStringLiteral ("ancho")] = d.sheetWidth;
   sheet[QStringLiteral ("alto")] = d.sheetHeight;
   sheet[QStringLiteral ("margen")] = d.margin;
   sheet[QStringLiteral ("separacion")] = d.spacing;
   if (!d.zones.empty ()) {
      QJsonArray zones; // to keep free on every sheet: x, y, width, height (mm)
      for (const QRectF &z : d.zones) {
         zones.append (QJsonArray {z.x (), z.y (), z.width (), z.height ()});
      }
      sheet[QStringLiteral ("zonasLibres")] = zones;
   }
   root[QStringLiteral ("chapa")] = sheet;

   QJsonObject nest;
   nest[QStringLiteral ("giros")] = d.rotations;
   nest[QStringLiteral ("segundos")] = d.optimiseSeconds;
   nest[QStringLiteral ("manual")] = d.manual;
   nest[QStringLiteral ("deAnidado")] = d.fromNest;
   nest[QStringLiteral ("retocado")] = d.editedByHand;
   nest[QStringLiteral ("detenido")] = d.nestCancelled;
   nest[QStringLiteral ("firma")] = QString::fromLatin1 (d.nestSignature.toBase64 ());
   root[QStringLiteral ("anidado")] = nest;

   const ManualLayout::Snapshot &s = d.layout;
   QJsonObject layout;
   layout[QStringLiteral ("piezas")] = partsToJson (s.parts);
   QJsonArray requested;
   for (int r : s.requested) {
      requested.append (r);
   }
   layout[QStringLiteral ("pedidas")] = requested;
   layout[QStringLiteral ("chapa")] = polygonToJson (s.bin.boundary);
   layout[QStringLiteral ("idChapa")] = QString::fromStdString (s.bin.id);
   layout[QStringLiteral ("separacion")] = static_cast<double> (s.spacing);
   layout[QStringLiteral ("margen")] = static_cast<double> (s.margin);
   layout[QStringLiteral ("chapas")] = s.sheets;
   QJsonArray items;
   for (const SolutionItem &it : s.items) {
      // part, sheet, x, y, rotation (degrees), rotation index, copy
      items.append (QJsonArray {it.partIndex, it.binIndex, static_cast<double> (it.tx), static_cast<double> (it.ty), it.rotationDeg,
                                it.rotationIndex, it.copyIndex});
   }
   layout[QStringLiteral ("colocadas")] = items;
   root[QStringLiteral ("colocacion")] = layout;

   QJsonObject machine = MachineDialog::toJson (d.machine);
   if (!Posts::isBuiltIn (d.machine.post) && QString::fromStdString (Posts::find (d.machine.post).id) == d.machine.post) {
      // A postprocessor of one's own travels with the project, so another computer can use it.
      machine[QStringLiteral ("postprocesadorPropio")] = Posts::toJson (Posts::find (d.machine.post));
   }
   root[QStringLiteral ("maquina")] = machine;
   if (!d.job.isEmpty ()) {
      QJsonObject job;
      job[QStringLiteral ("orden")] = d.job.order;
      job[QStringLiteral ("cliente")] = d.job.customer;
      job[QStringLiteral ("nombre")] = d.job.name;
      job[QStringLiteral ("entrega")] = d.job.due.isValid () ? d.job.due.toString (Qt::ISODate) : QString ();
      job[QStringLiteral ("notas")] = d.job.notes;
      job[QStringLiteral ("colada")] = d.job.batch;
      root[QStringLiteral ("trabajo")] = job;
   }
   if (!d.material.isEmpty ()) {
      root[QStringLiteral ("material")] = QJsonObject {{QStringLiteral ("nombre"), d.material},
                                                       {QStringLiteral ("espesor"), d.thickness},
                                                       {QStringLiteral ("densidad"), d.density},
                                                       {QStringLiteral ("precioKg"), d.pricePerKg}};
   }
   if (!d.cutSheets.empty ()) {
      QJsonArray cut; // production: the sheets already cut
      for (int s : d.cutSheets) {
         cut.append (s);
      }
      root[QStringLiteral ("chapasCortadas")] = cut;
   }

   QJsonObject view;
   view[QStringLiteral ("retal")] = d.remnant;
   view[QStringLiteral ("esqueleto")] = d.skeleton;
   view[QStringLiteral ("grabado")] = d.mark;
   view[QStringLiteral ("ordenCorte")] = d.cutOrder;
   view[QStringLiteral ("lineaComun")] = d.commonLine;
   view[QStringLiteral ("escudoCabezal")] = d.headShield;
   root[QStringLiteral ("vista")] = view;
   return QJsonDocument (root).toJson (QJsonDocument::Indented);
}

bool fromJson (const QByteArray &json, ProjectData &d, QString *error)
{
   auto fail = [error] (const QString &why) {
      if (error) {
         *error = why;
      }
      return false;
   };
   QJsonParseError parse {};
   const QJsonDocument doc = QJsonDocument::fromJson (json, &parse);
   if (doc.isNull () || !doc.isObject ()) {
      return fail (I18n::text ("The file is not a Nestalis project (invalid JSON: %1).").arg (parse.errorString ()));
   }
   const QJsonObject root = doc.object ();
   if (root.value (QStringLiteral ("formato")).toString () != QLatin1String (kFormat)) {
      return fail (I18n::text ("The file is not a Nestalis project."));
   }
   if (root.value (QStringLiteral ("version")).toInt () > kVersion) {
      return fail (I18n::text ("The project was saved with a newer version of Nestalis."));
   }
   ProjectData out;
   if (!partsFromJson (root.value (QStringLiteral ("piezas")), out.parts)) {
      return fail (I18n::text ("The project’s part list is damaged."));
   }
   const QJsonObject sheet = root.value (QStringLiteral ("chapa")).toObject ();
   out.sheetWidth = sheet.value (QStringLiteral ("ancho")).toDouble (out.sheetWidth);
   out.sheetHeight = sheet.value (QStringLiteral ("alto")).toDouble (out.sheetHeight);
   out.margin = sheet.value (QStringLiteral ("margen")).toDouble (out.margin);
   out.spacing = sheet.value (QStringLiteral ("separacion")).toDouble (out.spacing);
   for (const QJsonValue &v : sheet.value (QStringLiteral ("zonasLibres")).toArray ()) {
      const QJsonArray z = v.toArray ();
      const QRectF r (z.at (0).toDouble (), z.at (1).toDouble (), z.at (2).toDouble (), z.at (3).toDouble ());
      if (z.size () == 4 && r.width () > 0.0 && r.height () > 0.0 && std::abs (r.x ()) <= kMaxMm && std::abs (r.y ()) <= kMaxMm
          && r.width () <= kMaxMm && r.height () <= kMaxMm) {
         out.zones.push_back (r);
      }
   }
   // A damaged file must not bring absurd sizes in: they would overflow the internal units.
   if (!(out.sheetWidth > 0.0 && out.sheetHeight > 0.0 && out.sheetWidth <= kMaxMm && out.sheetHeight <= kMaxMm)) {
      return fail (I18n::text ("The project’s sheet size is not valid."));
   }

   if (!(out.margin >= 0.0 && out.margin <= kMaxMm)) {
      out.margin = 5.0;
   }
   if (!(out.spacing >= 0.0 && out.spacing <= kMaxMm)) {
      out.spacing = 2.0;
   }
   const QJsonObject nest = root.value (QStringLiteral ("anidado")).toObject ();
   out.rotations = nest.value (QStringLiteral ("giros")).toInt (2);
   out.optimiseSeconds = std::clamp (nest.value (QStringLiteral ("segundos")).toInt (0), 0, 3600);
   out.manual = nest.value (QStringLiteral ("manual")).toBool (false);
   out.fromNest = nest.value (QStringLiteral ("deAnidado")).toBool (false);
   out.editedByHand = nest.value (QStringLiteral ("retocado")).toBool (false);
   out.nestCancelled = nest.value (QStringLiteral ("detenido")).toBool (false);
   out.nestSignature = QByteArray::fromBase64 (nest.value (QStringLiteral ("firma")).toString ().toLatin1 ());

   const QJsonObject layout = root.value (QStringLiteral ("colocacion")).toObject ();
   // The placement. If it is damaged, the project still opens with its list of parts (to be
   // nested again): the list is what took the work to make.
   auto readLayout = [&] (ManualLayout::Snapshot &s) -> bool {
   if (!partsFromJson (layout.value (QStringLiteral ("piezas")), s.parts) ||
       !polygonFromJson (layout.value (QStringLiteral ("chapa")), s.bin.boundary)) {
      return false;
   }
   s.bin.id = layout.value (QStringLiteral ("idChapa")).toString ().toStdString ();
   for (const QJsonValue &r : layout.value (QStringLiteral ("pedidas")).toArray ()) {
      s.requested.push_back (r.toInt ());
   }
   s.requested.resize (s.parts.size (), 0);
   // Internal units (1e-4 mm): kept within what the geometry can hold.
   auto units = [] (double v) { return std::isfinite (v) ? static_cast<i64> (std::clamp (v, -kMaxUnits, kMaxUnits)) : i64 {0}; };
   s.spacing = std::max<i64> (0, units (layout.value (QStringLiteral ("separacion")).toDouble ()));
   s.margin = std::max<i64> (0, units (layout.value (QStringLiteral ("margen")).toDouble ()));
   s.sheets = std::clamp (layout.value (QStringLiteral ("chapas")).toInt (1), 1, 1000);
   for (const QJsonValue &v : layout.value (QStringLiteral ("colocadas")).toArray ()) {
      const QJsonArray a = v.toArray ();
      if (a.size () < 7) {
         return false;
      }
      SolutionItem it {};
      it.partIndex = a[0].toInt ();
      it.binIndex = a[1].toInt ();
      it.tx = units (a[2].toDouble ());
      it.ty = units (a[3].toDouble ());
      it.rotationDeg = std::isfinite (a[4].toDouble ()) ? a[4].toDouble () : 0.0;
      it.rotationIndex = a[5].toInt ();
      it.copyIndex = a[6].toInt ();
      if (it.partIndex < 0 || it.partIndex >= static_cast<int> (s.parts.size ()) || it.binIndex < 0 || it.binIndex >= s.sheets) {
         return false;
      }
      s.items.push_back (it);
   }
      return true;
   };
   if (!readLayout (out.layout)) {
      ManualLayout::Snapshot s;
      s.parts = out.parts;
      s.requested.assign (s.parts.size (), 0);
      for (size_t i = 0; i < s.parts.size (); ++i) {
         s.requested[i] = s.parts[i].copies;
      }
      const i64 w = static_cast<i64> (out.sheetWidth * Config::SCALE), h = static_cast<i64> (out.sheetHeight * Config::SCALE);
      s.bin.id = "sheet";
      s.bin.boundary.outer = {{0, 0}, {w, 0}, {w, h}, {0, h}};
      s.spacing = static_cast<i64> (out.spacing * Config::SCALE);
      s.margin = static_cast<i64> (out.margin * Config::SCALE);
      s.sheets = 1;
      out.layout = std::move (s);
      out.manual = false;
      out.fromNest = out.editedByHand = out.nestCancelled = false;
      out.layoutLost = true;
   }

   const QJsonObject machine = root.value (QStringLiteral ("maquina")).toObject ();
   out.machine = MachineDialog::load (); // anything missing comes from the machine in use
   if (!machine.isEmpty ()) {
      out.machine = MachineDialog::fromJson (machine, out.machine);
      const QJsonObject own = machine.value (QStringLiteral ("postprocesadorPropio")).toObject ();
      if (!own.isEmpty () && !Posts::isBuiltIn (out.machine.post) && own.value (QStringLiteral ("id")).toString () == out.machine.post) {
         // Not on this computer yet: added to its postprocessors.
         std::vector<nestalis::PostProcessor> mine = Posts::custom ();
         const nestalis::PostProcessor imported = Posts::fromJson (own);
         if (std::none_of (mine.begin (), mine.end (), [&] (const nestalis::PostProcessor &m) { return m.id == imported.id; })) {
            mine.push_back (imported);
            Posts::setCustom (mine);
         }
      }
   }
   const QJsonObject material = root.value (QStringLiteral ("material")).toObject ();
   out.material = material.value (QStringLiteral ("nombre")).toString ().left (200);
   out.thickness = std::clamp (material.value (QStringLiteral ("espesor")).toDouble (0.0), 0.0, 1000.0);
   out.density = std::clamp (material.value (QStringLiteral ("densidad")).toDouble (0.0), 0.0, 30.0);
   out.pricePerKg = std::clamp (material.value (QStringLiteral ("precioKg")).toDouble (0.0), 0.0, 100000.0);
   if (out.thickness <= 0.0) {
      out.material.clear ();
   }
   const QJsonObject job = root.value (QStringLiteral ("trabajo")).toObject ();
   out.job.order = job.value (QStringLiteral ("orden")).toString ();
   out.job.customer = job.value (QStringLiteral ("cliente")).toString ();
   out.job.name = job.value (QStringLiteral ("nombre")).toString ();
   out.job.due = QDate::fromString (job.value (QStringLiteral ("entrega")).toString (), Qt::ISODate);
   out.job.notes = job.value (QStringLiteral ("notas")).toString ();
   out.job.batch = job.value (QStringLiteral ("colada")).toString ();
   for (const QJsonValue &v : root.value (QStringLiteral ("chapasCortadas")).toArray ()) {
      if (v.toInt (-1) >= 0) {
         out.cutSheets.push_back (v.toInt ());
      }
   }
   out.remnant = root.value (QStringLiteral ("vista")).toObject ().value (QStringLiteral ("retal")).toBool (false);
   out.skeleton = std::clamp (root.value (QStringLiteral ("vista")).toObject ().value (QStringLiteral ("esqueleto")).toDouble (0.0), 0.0, 5000.0);
   out.commonLine = root.value (QStringLiteral ("vista")).toObject ().value (QStringLiteral ("lineaComun")).toBool (false);
   out.headShield = root.value (QStringLiteral ("vista")).toObject ().value (QStringLiteral ("escudoCabezal")).toBool (false);
   out.cutOrder = root.value (QStringLiteral ("vista")).toObject ().value (QStringLiteral ("ordenCorte")).toInt (0);
   out.mark = root.value (QStringLiteral ("vista")).toObject ().value (QStringLiteral ("grabado")).toBool (false);
   d = std::move (out);
   return true;
}

bool writeFile (const QString &path, const ProjectData &project)
{
   QSaveFile file (path); // all or nothing: a failed save never leaves half a project
   if (!file.open (QIODevice::WriteOnly)) {
      return false;
   }
   const QByteArray data = toJson (project);
   return file.write (data) == data.size () && file.commit ();
}

bool readFile (const QString &path, ProjectData &project, QString *error)
{
   QFile file (path);
   if (!file.open (QIODevice::ReadOnly)) {
      if (error) {
         *error = I18n::text ("Could not open the file.");
      }
      return false;
   }
   return fromJson (file.readAll (), project, error);
}
} // namespace Project
