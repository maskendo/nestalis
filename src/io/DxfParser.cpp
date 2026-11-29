#include "nestalis/io/DxfParser.hpp"

#include <algorithm>
#include <cmath>

namespace nestalis
{

//------------------------------------------------------------------------------
// Utility
//------------------------------------------------------------------------------

/**
 * @brief Convert a string to a double, with safe fallback.
 * @param s String to convert.
 * @return Parsed double value, or 0.0 if conversion fails.
 */
double DxfParser::to_double (const std::string &s)
{
   try {
      return std::stod (s);
   } catch (...) {
      return 0.0;
   }
}

//------------------------------------------------------------------------------
// Public API
//------------------------------------------------------------------------------

/**
 * @brief Load and parse a DXF file from disk.
 *
 * Opens the given ASCII DXF file, then reads and interprets all supported
 * entities found in its ENTITIES section.
 *
 * @param path Path to the DXF file on disk.
 * @return True if the file could be opened and parsed successfully.
 */
bool DxfParser::load (const std::string &path)
{
   entities_.clear ();
   DxfReader r (path);

   if (!r.good ()) {
      return false;
   }

   parseRoot (r);

   if (entities_.empty ()) {
      return false;
   }

   return true;
}

//------------------------------------------------------------------------------
// Core parsing
//------------------------------------------------------------------------------

/**
 * @brief Main entry point for parsing a DXF file.
 *
 * Iterates through all (code,value) pairs in the file.
 * When a group code 0 is found, its associated value is dispatched
 * to @ref parseEntity for further interpretation.
 *
 * @param r Active DXF reader.
 */
void DxfParser::parseRoot (DxfReader &r)
{
   while (auto p = r.next ()) {
      if (p->code == 0) {
         parseEntity (r, p->value);
      }
      // Non-entity group codes at the root level are ignored.
   }
}

/**
 * @brief Dispatch parsing logic based on the DXF entity or section name.
 *
 * Handles top-level DXF structure markers (`SECTION`, `ENDSEC`, `EOF`)
 * and dispatches supported entity types to their respective parse functions.
 * Unknown entities are skipped until the next group code 0 is encountered.
 *
 * @param r DXF reader positioned after the entity type.
 * @param type Raw DXF entity name (e.g. "LINE", "CIRCLE", "LWPOLYLINE").
 */
void DxfParser::parseEntity (DxfReader &r, const std::string &type)
{
   // --- Section management ---------------------------------------------------
   if (type == "SECTION") {
      // Read the next pair to identify which section this is (code 2)
      auto namePair = r.next ();
      if (namePair && namePair->code == 2) {
         std::string sectionName = namePair->value;
         if (sectionName == "ENTITIES") {
            // Do not skip ENTITIES; let parseRoot handle its content
            return;
         } else {
            // Skip all other sections until their ENDSEC marker
            while (auto p = r.next ()) {
               if (p->code == 0 && p->value == "ENDSEC") {
                  break;
               }
            }
            return;
         }
      }
      return; // No valid section name pair
   }

   // --- Supported entities ---------------------------------------------------
   if (type == "LINE") {
      parseLINE (r);
   } else if (type == "CIRCLE") {
      parseCIRCLE (r);
   } else if (type == "ARC") {
      parseARC (r);
   } else if (type == "LWPOLYLINE") {
      parseLWPOLYLINE (r);
   } else if (type == "POLYLINE") {
      parsePOLYLINE (r);
   } else if (type == "ELLIPSE") {
      parseELLIPSE (r);
   } else if (type == "SPLINE") {
      parseSPLINE (r);
   } else if (type == "TEXT") {
      parseTEXT (r);
   } else if (type == "MTEXT") {
      parseMTEXT (r);
   } else if (type == "INSERT") {
      parseINSERT (r);
   }

   // --- End markers ----------------------------------------------------------
   else if (type == "ENDSEC") {
      // Do nothing, just ignore section terminators
      return;
   } else if (type == "EOF") {
      return;
   }

   // --- Unknown or unsupported entities -------------------------------------
   else {
      // Skip until the next entity marker (group code 0)
      while (auto p = r.next ()) {
         if (p->code == 0) {
            r.unread (*p);
            break;
         }
      }
   }
}

//------------------------------------------------------------------------------
// Entity parsers
//------------------------------------------------------------------------------

/**
 * @brief Parse a DXF LINE entity.
 *
 * Supported group codes:
 * - 10,20 → start point (x1,y1)
 * - 11,21 → end point (x2,y2)
 *
 * @param r DXF reader positioned after the LINE type.
 */
void DxfParser::parseLINE (DxfReader &r)
{
   auto e = std::make_shared<DxfLine> ();
   while (auto p = r.next ()) {
      if (p->code == 0) {
         r.unread (*p);
         break;
      }
      switch (p->code) {
         case 8: // layer
            e->layer = p->value;
            break;
         case 10:
            e->x1 = to_double (p->value);
            break;
         case 20:
            e->y1 = to_double (p->value);
            break;
         case 11:
            e->x2 = to_double (p->value);
            break;
         case 21:
            e->y2 = to_double (p->value);
            break;
         default:
            break;
      }
   }
   entities_.push_back (e);
}

/**
 * @brief Parses a CIRCLE entity with radius validation.
 *
 * Reads:
 *  - 10,20 : Center
 *  - 40    : Radius
 *
 * Skips circle if radius ≤ 0.
 *
 * @param r Active DXF reader.
 */
void DxfParser::parseCIRCLE (DxfReader &r)
{
   auto e = std::make_shared<DxfCircle> ();
   while (auto p = r.next ()) {
      if (p->code == 0) {
         r.unread (*p);
         break;
      }
      switch (p->code) {
         case 8: // layer
            e->layer = p->value;
            break;
         case 10:
            e->cx = to_double (p->value);
            break;
         case 20:
            e->cy = to_double (p->value);
            break;
         case 40:
            e->r = to_double (p->value);
            break;
         default:
            break;
      }
   }
   if (e->r <= 0.0) {
      return;
   }
   entities_.push_back (e);
}

/**
 * @brief Parses an ARC entity with radius validation.
 *
 * Reads:
 *  - 10,20 : Center
 *  - 40    : Radius
 *  - 50,51 : Start and end angles (degrees)
 *
 * Skips arc if radius ≤ 0.
 *
 * @param r Active DXF reader.
 */
void DxfParser::parseARC (DxfReader &r)
{
   auto e = std::make_shared<DxfArc> ();
   while (auto p = r.next ()) {
      if (p->code == 0) {
         r.unread (*p);
         break;
      }
      switch (p->code) {
         case 8: // layer
            e->layer = p->value;
            break;
         case 10:
            e->cx = to_double (p->value);
            break;
         case 20:
            e->cy = to_double (p->value);
            break;
         case 40:
            e->r = to_double (p->value);
            break;
         case 50:
            e->start = to_double (p->value);
            break;
         case 51:
            e->end = to_double (p->value);
            break;
         default:
            break;
      }
   }
   if (e->r <= 0.0) {
      return;
   }
   entities_.push_back (e);
}

/**
 * @brief Parse a DXF LWPOLYLINE entity (lightweight polyline).
 *
 * Supported group codes:
 * - 90 → vertex count (optional hint)
 * - 70 → flags (bit 1 = closed)
 * - 10,20 → vertex coordinates
 * - 42 → bulge for the segment starting at the last vertex
 *
 * @note Bulge values represent arc curvature between consecutive vertices.
 * A bulge of 0.0 means a straight segment.
 *
 * @param r DXF reader positioned after the LWPOLYLINE type.
 */
void DxfParser::parseLWPOLYLINE (DxfReader &r)
{
   auto e = std::make_shared<DxfLwPolyline> ();
   int expected = -1;

   // Helper to keep bulge vector size consistent with vertex count
   auto ensure_sizes = [&] () {
      if (e->bulges.size () < e->pts.size ()) {
         e->bulges.resize (e->pts.size (), 0.0);
      }
   };

   while (auto p = r.next ()) {
      if (p->code == 0) {
         r.unread (*p);
         break;
      }
      switch (p->code) {
         case 8: // layer
            e->layer = p->value;
            break;
         case 90: { // vertex count hint
            expected = std::max (0, (int)to_double (p->value));
            e->pts.reserve ((size_t)expected);
            e->bulges.reserve ((size_t)expected);
            break;
         }
         case 70: { // flags (bit 1 = closed)
            int flags = (int)to_double (p->value);
            e->closed = (flags & 1) != 0;
            break;
         }
         case 10: { // vertex X (followed by Y)
            double x = to_double (p->value);
            auto ny = r.next ();
            double y = 0.0;
            if (ny && ny->code == 20) {
               y = to_double (ny->value);
            } else if (ny) {
               r.unread (*ny);
            }
            e->pts.emplace_back (x, y);
            ensure_sizes ();
            break;
         }
         case 42: { // bulge value
            if (!e->pts.empty ()) {
               ensure_sizes ();
               e->bulges.back () = to_double (p->value);
            }
            break;
         }
         default:
            break;
      }
   }

   // Final size alignment
   if (e->bulges.size () < e->pts.size ()) {
      e->bulges.resize (e->pts.size (), 0.0);
   }

   entities_.push_back (e);
}

/**
 * @brief Parse a classic DXF POLYLINE with VERTEX/SEQEND sequence.
 *
 * The POLYLINE entity is followed by one or more VERTEX records and
 * terminated by a SEQEND marker.
 *
 * Supported group codes:
 * - POLYLINE header:
 *   - 70 → flags (bit 1 = closed)
 * - VERTEX records:
 *   - 10,20 → vertex coordinates
 *   - 42    → bulge value
 *
 * @param r DXF reader positioned after the POLYLINE type.
 */
void DxfParser::parsePOLYLINE (DxfReader &r)
{
   auto e = std::make_shared<DxfPolyline> ();

   // Read POLYLINE header fields until first 0 (VERTEX or SEQEND)
   while (auto p = r.next ()) {
      if (p->code == 0) {
         r.unread (*p);
         break;
      }
      if (p->code == 70) {
         int flags = (int)to_double (p->value);
         e->closed = (flags & 1) != 0;
      }
      if (p->code == 8) {
         e->layer = p->value;
      }
   }

   // Parse subsequent VERTEX records until SEQEND
   while (auto p = r.next ()) {
      if (p->code != 0) {
         continue;
      }

      if (p->value == "VERTEX") {
         double vx = 0.0, vy = 0.0;
         double bulge = 0.0;
         while (auto pv = r.next ()) {
            if (pv->code == 0) {
               r.unread (*pv);
               break;
            }
            switch (pv->code) {
               case 10:
                  vx = to_double (pv->value);
                  break;
               case 20:
                  vy = to_double (pv->value);
                  break;
               case 42:
                  bulge = to_double (pv->value);
                  break;
               default:
                  break;
            }
         }
         e->pts.emplace_back (vx, vy);
         e->bulges.push_back (bulge);
      } else if (p->value == "SEQEND") {
         break;
      } else {
         // Unknown content inside POLYLINE → skip conservatively
         while (auto skip = r.next ()) {
            if (skip->code == 0) {
               r.unread (*skip);
               break;
            }
         }
      }
   }

   // Ensure size alignment
   if (e->bulges.size () < e->pts.size ()) {
      e->bulges.resize (e->pts.size (), 0.0);
   }

   entities_.push_back (e);
}

/**
 * @brief Parses an ELLIPSE entity (2D).
 *
 * Reads DXF group codes:
 *  - 10,20 : Center point (X,Y)
 *  - 11,21 : Major axis vector endpoint (X,Y)
 *  - 40    : Ratio of minor/major axis
 *  - 41,42 : Start and end parameters (radians)
 *
 * Ignores Z coordinates and extrusion vectors (30/31, 210/220/230).
 * Validates presence of all coordinates and ensures a positive axis length and valid ratio.
 *
 * @param r Active DXF reader positioned at entity data.
 */
void DxfParser::parseELLIPSE (DxfReader &r)
{
   auto e = std::make_shared<DxfEllipse> ();
   bool gotCenterX = false, gotCenterY = false;
   bool gotAxisX = false, gotAxisY = false;
   while (auto p = r.next ()) {
      if (p->code == 0) {
         r.unread (*p);
         break;
      }
      switch (p->code) {
         case 8: // layer
            e->layer = p->value;
            break;
         case 10:
            e->cx = to_double (p->value);
            gotCenterX = true;
            break;
         case 20:
            e->cy = to_double (p->value);
            gotCenterY = true;
            break;
         case 11:
            e->mx = to_double (p->value);
            gotAxisX = true;
            break;
         case 21:
            e->my = to_double (p->value);
            gotAxisY = true;
            break;
         case 40:
            e->ratio = to_double (p->value);
            break;
         case 41:
            e->start = to_double (p->value);
            break;
         case 42:
            e->end = to_double (p->value);
            break;
         default:
            break;
      }
   }
   // Validation
   if (!gotCenterX || !gotCenterY || !gotAxisX || !gotAxisY) {
      return;
   }
   double majorLen2 = e->mx * e->mx + e->my * e->my;
   if (majorLen2 <= 0.0 || e->ratio <= 0.0 || e->ratio > 1.0) {
      return;
   }
   entities_.push_back (e);
}

/**
 * @brief Parses a SPLINE entity (B-spline curve).
 *
 * Reads DXF group codes:
 *  - 70: Spline flags (bit 1 = closed, bit 4 = rational)
 *  - 71: Degree
 *  - 72,73,74: Counts (knots, control points, fit points)
 *  - 40: Knot values
 *  - 41: Weights (if rational)
 *  - 10/20: Control point coordinates
 *  - 11/21: Fit point coordinates
 *
 * Performs validation on declared vs. actual counts and ensures all
 * essential spline data is present before storing.
 *
 * @param r Active DXF reader positioned at entity data.
 */
void DxfParser::parseSPLINE (DxfReader &r)
{
   auto e = std::make_shared<DxfSpline> ();
   int expectedKnots = -1, expectedCtrlPts = -1, expectedFitPts = 0;
   while (auto p = r.next ()) {
      if (p->code == 0) {
         r.unread (*p);
         break;
      }
      switch (p->code) {
         case 8: // layer
            e->layer = p->value;
            break;
         case 70: {
            int flags = (int)to_double (p->value);
            e->closed = (flags & 1) != 0;
            // Rational splines (flag 4) are told by their weights (group 41).
            break;
         }
         case 71:
            e->degree = (int)to_double (p->value);
            break;
         case 72:
            expectedKnots = (int)to_double (p->value);
            e->knots.reserve (std::max (0, expectedKnots));
            break;
         case 73:
            expectedCtrlPts = (int)to_double (p->value);
            e->ctrlPts.reserve (std::max (0, expectedCtrlPts));
            e->weights.reserve (std::max (0, expectedCtrlPts));
            break;
         case 74:
            expectedFitPts = (int)to_double (p->value);
            e->fitPts.reserve (std::max (0, expectedFitPts));
            break;
         case 40:
            e->knots.push_back (to_double (p->value));
            break;
         case 41:
            e->weights.push_back (to_double (p->value));
            break;
         case 10: {
            double x = to_double (p->value), y = 0.0;
            auto ny = r.next ();
            if (ny && ny->code == 20) {
               y = to_double (ny->value);
            } else if (ny) {
               r.unread (*ny);
            }
            e->ctrlPts.emplace_back (x, y);
            break;
         }
         case 11: {
            double x = to_double (p->value), y = 0.0;
            auto ny = r.next ();
            if (ny && ny->code == 21) {
               y = to_double (ny->value);
            } else if (ny) {
               r.unread (*ny);
            }
            e->fitPts.emplace_back (x, y);
            break;
         }
         default:
            break;
      }
   }
   // Validation
   if ((expectedKnots >= 0 && (int)e->knots.size () != expectedKnots) ||
       (expectedCtrlPts >= 0 && (int)e->ctrlPts.size () != expectedCtrlPts) ||
       (expectedFitPts >= 0 && (int)e->fitPts.size () != expectedFitPts) ||
       ((e->ctrlPts.empty () || e->knots.empty ()) && e->fitPts.size () < 2) || // fit points alone also define it
       (!e->weights.empty () && e->weights.size () != e->ctrlPts.size ())) {
      return;
   }
   entities_.push_back (e);
}

/**
 * @brief Parses a TEXT entity (single-line text).
 *
 * Reads:
 *  - 10,20 : Insertion point (X,Y)
 *  - 40    : Text height
 *  - 1,3   : Text content (concatenated if split)
 *  - 50    : Rotation angle (degrees)
 *
 * Ignores style, alignment, and oblique angle codes.
 * Skips entity if missing coordinates, invalid height, or empty text.
 *
 * @param r Active DXF reader positioned at entity data.
 */
void DxfParser::parseTEXT (DxfReader &r)
{
   auto e = std::make_shared<DxfText> ();
   bool gotX = false, gotY = false;
   while (auto p = r.next ()) {
      if (p->code == 0) {
         r.unread (*p);
         break;
      }
      switch (p->code) {
         case 10:
            e->x = to_double (p->value);
            gotX = true;
            break;
         case 20:
            e->y = to_double (p->value);
            gotY = true;
            break;
         case 40:
            e->height = to_double (p->value);
            break;
         case 1:
         case 3:
            e->text += p->value;
            break;
         case 50:
            e->rotation = to_double (p->value);
            break;
         default:
            break;
      }
   }
   if (!gotX || !gotY || e->height <= 0.0 || e->text.empty ()) {
      return;
   }
   entities_.push_back (e);
}

/**
 * @brief Parses an MTEXT entity (multi-line text).
 *
 * Reads:
 *  - 10,20 : Insertion point
 *  - 40    : Text height
 *  - 1,3   : Text fragments (concatenated)
 *  - 50    : Rotation (radians → converted to degrees)
 *  - 11,21 : Direction vector (alternative rotation)
 *
 * Ignores formatting and style attributes.
 * Last rotation value (either from vector or code 50) prevails.
 *
 * @param r Active DXF reader positioned at entity data.
 */
void DxfParser::parseMTEXT (DxfReader &r)
{
   auto e = std::make_shared<DxfMText> ();
   bool gotX = false, gotY = false;
   bool haveRotationVec = false;
   double rotVecX = 0.0, rotVecY = 0.0;
   while (auto p = r.next ()) {
      if (p->code == 0) {
         r.unread (*p);
         break;
      }
      switch (p->code) {
         case 10:
            e->x = to_double (p->value);
            gotX = true;
            break;
         case 20:
            e->y = to_double (p->value);
            gotY = true;
            break;
         case 40:
            e->height = to_double (p->value);
            break;
         case 1:
         case 3:
            e->text += p->value;
            break;
         case 50:
            e->rotation = to_double (p->value) * (180.0 / 3.141592653589793);
            break;
         case 11:
            rotVecX = to_double (p->value);
            haveRotationVec = true;
            break;
         case 21:
            if (haveRotationVec) {
               rotVecY = to_double (p->value);
               double angleRad = atan2 (rotVecY, rotVecX);
               e->rotation = angleRad * (180.0 / 3.141592653589793);
            }
            break;
         default:
            break;
      }
   }
   if (!gotX || !gotY || e->height <= 0.0 || e->text.empty ()) {
      return;
   }
   entities_.push_back (e);
}

/**
 * @brief Parses an INSERT entity (block reference).
 *
 * Reads:
 *  - 2     : Block name
 *  - 10,20 : Insertion point
 *  - 41-43 : Scale factors (ignored unless non-positive → invalid)
 *  - 50    : Rotation (ignored)
 *
 * Validates name and coordinates, skips if invalid scales or missing data.
 *
 * @param r Active DXF reader positioned at entity data.
 */
void DxfParser::parseINSERT (DxfReader &r)
{
   auto e = std::make_shared<DxfInsert> ();
   bool gotX = false, gotY = false, gotName = false;
   bool invalid = false;
   while (auto p = r.next ()) {
      if (p->code == 0) {
         r.unread (*p);
         break;
      }
      switch (p->code) {
         case 2:
            e->name = p->value;
            gotName = true;
            break;
         case 10:
            e->x = to_double (p->value);
            gotX = true;
            break;
         case 20:
            e->y = to_double (p->value);
            gotY = true;
            break;
         case 41:
         case 42:
         case 43:
            if (to_double (p->value) <= 0.0) {
               invalid = true;
            }
            break;
         default:
            break;
      }
   }
   if (!gotName || e->name.empty () || !gotX || !gotY || invalid) {
      return;
   }
   entities_.push_back (e);
}

} // namespace nestalis