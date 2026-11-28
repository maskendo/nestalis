// DxfToSvgConverter.cpp
#include "nestalis/io/DxfToSvgConverter.hpp"

#include <cmath>
#include <iomanip>
#include <sstream>

// DIME headers (the library must be available to the project)
#include <dime/Input.h>
#include <dime/Model.h>
#include <dime/entities/Arc.h>
#include <dime/entities/Circle.h>
#include <dime/entities/Line.h>
#include <dime/entities/Polyline.h>

namespace nestalis
{

static constexpr int ARC_SEGMENTS = 64; // for flattening arcs

std::string DxfToSvgConverter::convert (const std::string &filepath)
{
   dimeModel model;
   dimeInput in;
   if (!in.setFile (filepath.c_str ())) {
      throw std::runtime_error ("DxfToSvgConverter: no se pudo abrir el archivo DXF");
   }
   if (!model.read (&in)) {
      throw std::runtime_error ("DxfToSvgConverter: error al leer el DXF");
   }

   std::ostringstream svg;
   svg << "<svg xmlns='http://www.w3.org/2000/svg' version='1.1'>\n";

   const int numEntities = model.getNumEntities ();
   for (int i = 0; i < numEntities; ++i) {
      const dimeEntity *ent = model.getEntity (i);

      // === LINE ===
      if (auto line = dynamic_cast<const dimeLine *> (ent)) {
         dimeVec3f p1 = line->getCoords (0);
         dimeVec3f p2 = line->getCoords (1);
         svg << "  <path d='M " << p1.x << " " << -p1.y << " L " << p2.x << " " << -p2.y << " Z' />\n";
      }

      // === CIRCLE ===
      else if (auto circle = dynamic_cast<const dimeCircle *> (ent)) {
         dimeVec3f center = circle->getCenter ();
         double r = circle->getRadius ();

         svg << "  <circle cx='" << center.x << "' cy='" << -center.y << "' r='" << r << "' />\n";
      }

      // === ARC ===
      else if (auto arc = dynamic_cast<const dimeArc *> (ent)) {
         dimeVec3f c = arc->getCenter ();
         double r = arc->getRadius ();
         double start = arc->getStartAngle () * M_PI / 180.0;
         double end = arc->getEndAngle () * M_PI / 180.0;

         // The arc becomes an SVG path
         double x1 = c.x + r * std::cos (start);
         double y1 = c.y + r * std::sin (start);
         double x2 = c.x + r * std::cos (end);
         double y2 = c.y + r * std::sin (end);
         int largeArcFlag = (std::fabs (end - start) > M_PI) ? 1 : 0;

         svg << "  <path d='M " << x1 << " " << -y1 << " A " << r << " " << r << " 0 " << largeArcFlag << " 1 " << x2
             << " " << -y2 << "' />\n";
      }

      // === LWPOLYLINE / POLYLINE ===
      else if (auto poly = dynamic_cast<const dimePolyline *> (ent)) {
         const int nverts = poly->getNumVertices ();
         if (nverts < 2) {
            continue;
         }

         svg << "  <polygon points='";
         for (int v = 0; v < nverts; ++v) {
            dimeVec3f pt = poly->getVertex (v)->getCoords ();
            svg << pt.x << "," << -pt.y;
            if (v != nverts - 1) {
               svg << " ";
            }
         }
         // if it is closed
         if (poly->getFlags () & 1) {
            dimeVec3f first = poly->getVertex (0)->getCoords ();
            svg << " " << first.x << "," << -first.y;
         }
         svg << "' />\n";
      }
   }

   svg << "</svg>\n";
   return svg.str ();
}

} // namespace nestalis