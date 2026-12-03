#include "PartIo.hpp"

#include "nestalis/Config.hpp"
#include "nestalis/Geometry.hpp"
#include "nestalis/io/SvgParser.hpp"

#include <QFile>
#include <QHash>
#include <QPointF>
#include <QSet>
#include <QXmlStreamReader>

#include <algorithm>
#include <cmath>

using namespace nestalis;

namespace
{
const double kScale = static_cast<double> (Config::SCALE);
}

namespace PartIo
{

std::vector<Part> fromSvg (const QByteArray &svg, QString *error)
{
   // Quantities: the data-cantidad attribute of each element, by id.
   QHash<QString, int> quantity;
   QHash<QString, std::vector<double>> turns; // data-giros="0,180": the angles it may take
   QSet<QString> fillers; // data-relleno="1": a filler part
   QSet<QString> urgents; // data-urgente="1": an urgent part
   // data-marcas="x y x y;x y x y": bend and marking lines, mm from the corner of the outline's box
   QHash<QString, std::vector<std::vector<QPointF>>> markLines;
   QHash<QString, std::vector<double>> markFolds; // data-plegados, one per kept line
   QXmlStreamReader xml (svg);
   while (!xml.atEnd ()) {
      if (xml.readNext () != QXmlStreamReader::StartElement) {
         continue;
      }
      const QString id = xml.attributes ().value (QStringLiteral ("id")).toString ();
      if (xml.attributes ().hasAttribute (QStringLiteral ("data-cantidad"))) {
         quantity.insert (id, xml.attributes ().value (QStringLiteral ("data-cantidad")).toInt ());
      }
      if (xml.attributes ().value (QStringLiteral ("data-relleno")) == QLatin1String ("1")) {
         fillers.insert (id);
      }
      if (xml.attributes ().value (QStringLiteral ("data-urgente")) == QLatin1String ("1")) {
         urgents.insert (id);
      }
      if (xml.attributes ().hasAttribute (QStringLiteral ("data-marcas"))) {
         std::vector<std::vector<QPointF>> lines;
         // data-plegados="90 -90 0": how each of those lines folds (degrees, + up), in their order.
         const QStringList folds = xml.attributes ().value (QStringLiteral ("data-plegados")).toString ().split (QLatin1Char (' '), Qt::SkipEmptyParts);
         std::vector<double> angles;
         int lineIndex = 0;
         for (const QString &line : xml.attributes ().value (QStringLiteral ("data-marcas")).toString ().split (QLatin1Char (';'), Qt::SkipEmptyParts)) {
            bool okFold = false;
            const double fold = lineIndex < folds.size () ? folds[lineIndex].toDouble (&okFold) : 0.0;
            ++lineIndex;
            const QStringList n = line.simplified ().split (QLatin1Char (' '), Qt::SkipEmptyParts);
            std::vector<QPointF> pts;
            for (int i = 0; i + 1 < n.size (); i += 2) {
               bool okX = false, okY = false;
               const double px = n[i].toDouble (&okX), py = n[i + 1].toDouble (&okY);
               if (okX && okY && std::isfinite (px) && std::isfinite (py) && std::fabs (px) < 1e6 && std::fabs (py) < 1e6) {
                  pts.emplace_back (px, py);
               }
            }
            if (pts.size () >= 2) {
               lines.push_back (std::move (pts));
               angles.push_back (okFold && std::isfinite (fold) ? std::clamp (fold, -179.0, 179.0) : 0.0);
            }
         }
         markLines.insert (id, lines);
         markFolds.insert (id, angles);
      }
      if (xml.attributes ().hasAttribute (QStringLiteral ("data-giros"))) {
         std::vector<double> angles;
         for (const QString &a : xml.attributes ().value (QStringLiteral ("data-giros")).toString ().split (QLatin1Char (','), Qt::SkipEmptyParts)) {
            bool ok = false;
            const double v = a.trimmed ().toDouble (&ok);
            if (ok) {
               angles.push_back (v);
            }
         }
         turns.insert (id, angles);
      }
   }

   std::vector<Part> parts;
   try {
      parts = SvgParser::loadPartsFromString (std::string (svg.constData (), static_cast<size_t> (svg.size ())));
   } catch (const std::exception &e) {
      if (error) {
         *error = QString::fromUtf8 (e.what ());
      }
      return {};
   }

   std::vector<Part> out;
   for (auto &part : parts) {
      if (part.shape.IsPolygonEmpty ()) {
         continue;
      }
      part.copies = std::max (1, quantity.value (QString::fromStdString (part.id), std::max (1, part.copies)));
      part.rotations = turns.value (QString::fromStdString (part.id));
      part.filler = fillers.contains (QString::fromStdString (part.id));
      part.urgent = !part.filler && urgents.contains (QString::fromStdString (part.id));
      if (markLines.contains (QString::fromStdString (part.id))) {
         const Box box = Geometry::boundingBox (part.shape.outer);
         for (const auto &line : markLines.value (QString::fromStdString (part.id))) {
            Ring ring;
            for (const QPointF &q : line) {
               ring.push_back (Point {box.min_x + static_cast<i64> (std::llround (q.x () * kScale)), box.min_y + static_cast<i64> (std::llround (q.y () * kScale))});
            }
            part.marks.push_back (std::move (ring));
         }
         part.bendAngles = markFolds.value (QString::fromStdString (part.id));
         if (std::all_of (part.bendAngles.begin (), part.bendAngles.end (), [] (double a) { return a == 0.0; })) {
            part.bendAngles.clear ();
         }
      }
      out.push_back (std::move (part));
   }
   return out;
}

QByteArray toSvg (const std::vector<Part> &parts)
{
   const double gap = 10.0, rowWidth = 1200.0;
   double x = gap, y = gap, rowHeight = 0.0, width = 0.0;

   QSet<QString> usedIds;
   QString body;
   for (const Part &part : parts) {
      if (part.shape.IsPolygonEmpty ()) {
         continue;
      }
      const Box box = Geometry::boundingBox (part.shape.outer);
      const double w = (box.max_x - box.min_x) / kScale, h = (box.max_y - box.min_y) / kScale;
      if (x > gap && x + w > rowWidth) {
         x = gap;
         y += rowHeight + gap;
         rowHeight = 0.0;
      }
      const double dx = x - box.min_x / kScale, dy = y - box.min_y / kScale;

      QString d;
      auto addRing = [&] (const Ring &ring) {
         size_t n = ring.size ();
         if (n > 1 && ring.front () == ring.back ()) {
            --n;
         }
         if (n < 3) {
            return;
         }
         for (size_t i = 0; i < n; ++i) {
            d += (i == 0 ? QStringLiteral ("M ") : QStringLiteral (" L ")) + QString::number (ring[i].x / kScale + dx, 'f', 4)
                 + QLatin1Char (' ') + QString::number (ring[i].y / kScale + dy, 'f', 4);
         }
         d += QStringLiteral (" Z ");
      };
      addRing (part.shape.outer);
      for (const auto &hole : part.shape.holes) {
         addRing (hole);
      }

      // Ids must be unique for the quantities to be matched when the file is read back.
      QString id = QString::fromStdString (part.id).trimmed ();
      if (id.isEmpty ()) {
         id = QStringLiteral ("part");
      }
      const QString base = id;
      for (int n = 2; usedIds.contains (id); ++n) {
         id = base + QLatin1Char ('_') + QString::number (n);
      }
      usedIds.insert (id);

      QStringList turns;
      for (double a : part.rotations) {
         turns << QString::number (a);
      }
      QStringList lines;
      for (const Ring &m : part.marks) {
         QStringList pts;
         for (const Point &q : m) {
            pts << QString::number ((q.x - box.min_x) / kScale, 'f', 4) << QString::number ((q.y - box.min_y) / kScale, 'f', 4);
         }
         lines << pts.join (QLatin1Char (' '));
      }
      QString marksAttribute = lines.isEmpty () ? QString () : QStringLiteral (" data-marcas=\"%1\"").arg (lines.join (QLatin1Char (';')));
      if (!lines.isEmpty () && !part.bendAngles.empty ()) {
         QStringList folds;
         for (size_t i = 0; i < part.marks.size (); ++i) {
            folds << QString::number (part.bendAngle (i));
         }
         marksAttribute += QStringLiteral (" data-plegados=\"%1\"").arg (folds.join (QLatin1Char (' ')));
      }
      body += QStringLiteral ("  <path id=\"%1\" data-cantidad=\"%2\"%4 fill-rule=\"evenodd\" fill=\"none\" stroke=\"black\" d=\"%3\"/>\n")
                 .arg (id.toHtmlEscaped ())
                 .arg (std::max (1, part.copies))
                 .arg (d.trimmed ())
                 .arg ((turns.isEmpty () ? QString () : QStringLiteral (" data-giros=\"%1\"").arg (turns.join (QLatin1Char (','))))
                      + (part.filler ? QStringLiteral (" data-relleno=\"1\"") : QString ())
                      + (part.urgent && !part.filler ? QStringLiteral (" data-urgente=\"1\"") : QString ()) + marksAttribute);

      x += w + gap;
      rowHeight = std::max (rowHeight, h);
      width = std::max (width, x);
   }
   const double height = y + rowHeight + gap;

   QString svg = QStringLiteral ("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
                                 "<!-- Nestalis parts. Units: mm. data-cantidad = number of copies; data-giros = the only angles it may take; data-relleno=\"1\" = a filler part; data-urgente=\"1\" = an urgent part; data-marcas = bend lines, mm from the corner of the part; data-plegados = how each folds, degrees (+ up, - down, 0 only marked). -->\n"
                                 "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"%1mm\" height=\"%2mm\" viewBox=\"0 0 %1 %2\">\n")
                    .arg (width, 0, 'f', 2)
                    .arg (height, 0, 'f', 2);
   svg += body + QStringLiteral ("</svg>\n");
   return svg.toUtf8 ();
}

bool readFile (const QString &path, std::vector<Part> &parts, QString *error)
{
   QFile file (path);
   if (!file.open (QIODevice::ReadOnly)) {
      if (error) {
         *error = file.errorString ();
      }
      return false;
   }
   QString parseError;
   parts = fromSvg (file.readAll (), &parseError);
   if (!parseError.isEmpty ()) {
      if (error) {
         *error = parseError;
      }
      return false;
   }
   return true;
}

bool writeFile (const QString &path, const std::vector<Part> &parts)
{
   QFile file (path);
   if (!file.open (QIODevice::WriteOnly | QIODevice::Truncate)) {
      return false;
   }
   const QByteArray bytes = toSvg (parts);
   return file.write (bytes) == bytes.size ();
}

} // namespace PartIo
