#include "nestalis/io/DxfParser.hpp"

#include <algorithm>
#include <array>
#include <map>
#include <tuple>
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
   plane_ = layFlat (entities_);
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
         case 210:
            e->nx = to_double (p->value);
            break;
         case 220:
            e->ny = to_double (p->value);
            break;
         case 230:
            e->nz = to_double (p->value);
            break;
         case 30:
            e->z1 = to_double (p->value);
            break;
         case 31:
            e->z2 = to_double (p->value);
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
         case 210:
            e->nx = to_double (p->value);
            break;
         case 220:
            e->ny = to_double (p->value);
            break;
         case 230:
            e->nz = to_double (p->value);
            break;
         case 30:
            e->cz = to_double (p->value);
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
         case 210:
            e->nx = to_double (p->value);
            break;
         case 220:
            e->ny = to_double (p->value);
            break;
         case 230:
            e->nz = to_double (p->value);
            break;
         case 30:
            e->cz = to_double (p->value);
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
         case 210:
            e->nx = to_double (p->value);
            break;
         case 220:
            e->ny = to_double (p->value);
            break;
         case 230:
            e->nz = to_double (p->value);
            break;
         case 38:
            e->elevation = to_double (p->value);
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
         e->is3D = (flags & 8) != 0;
      }
      if (p->code == 8) {
         e->layer = p->value;
      }
      if (p->code == 30) {
         e->elevation = to_double (p->value);
      }
      if (p->code == 210) {
         e->nx = to_double (p->value);
      }
      if (p->code == 220) {
         e->ny = to_double (p->value);
      }
      if (p->code == 230) {
         e->nz = to_double (p->value);
      }
   }

   // Parse subsequent VERTEX records until SEQEND
   while (auto p = r.next ()) {
      if (p->code != 0) {
         continue;
      }

      if (p->value == "VERTEX") {
         double vx = 0.0, vy = 0.0, vz = 0.0;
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
               case 30:
                  vz = to_double (pv->value);
                  break;
               case 42:
                  bulge = to_double (pv->value);
                  break;
               default:
                  break;
            }
         }
         e->pts.emplace_back (vx, vy);
         e->zs.push_back (vz);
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
         case 210:
            e->nx = to_double (p->value);
            break;
         case 220:
            e->ny = to_double (p->value);
            break;
         case 230:
            e->nz = to_double (p->value);
            break;
         case 30:
            e->cz = to_double (p->value);
            break;
         case 31:
            e->mz = to_double (p->value);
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
         case 210:
            e->nx = to_double (p->value);
            break;
         case 220:
            e->ny = to_double (p->value);
            break;
         case 230:
            e->nz = to_double (p->value);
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
            auto nz = r.next ();
            if (nz && nz->code == 30) {
               e->ctrlZ.resize (e->ctrlPts.size () - 1, 0.0);
               e->ctrlZ.push_back (to_double (nz->value));
            } else if (nz) {
               r.unread (*nz);
            }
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
            auto nz = r.next ();
            if (nz && nz->code == 31) {
               e->fitZ.resize (e->fitPts.size () - 1, 0.0);
               e->fitZ.push_back (to_double (nz->value));
            } else if (nz) {
               r.unread (*nz);
            }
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
         case 210:
            e->nx = to_double (p->value);
            break;
         case 220:
            e->ny = to_double (p->value);
            break;
         case 230:
            e->nz = to_double (p->value);
            break;
         case 30:
            e->z = to_double (p->value);
            break;
         case 8: // layer
            e->layer = p->value;
            break;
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
         case 210:
            e->nx = to_double (p->value);
            break;
         case 220:
            e->ny = to_double (p->value);
            break;
         case 230:
            e->nz = to_double (p->value);
            break;
         case 30:
            e->z = to_double (p->value);
            break;
         case 8: // layer
            e->layer = p->value;
            break;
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
         case 210:
            e->nx = to_double (p->value);
            break;
         case 220:
            e->ny = to_double (p->value);
            break;
         case 230:
            e->nz = to_double (p->value);
            break;
         case 30:
            e->z = to_double (p->value);
            break;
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

//------------------------------------------------------------------------------
// The third coordinate: every entity into the drawing's plane
//------------------------------------------------------------------------------

namespace
{
struct V3 {
   double x {0.0}, y {0.0}, z {0.0};
   V3 operator+ (const V3 &o) const { return {x + o.x, y + o.y, z + o.z}; }
   V3 operator- (const V3 &o) const { return {x - o.x, y - o.y, z - o.z}; }
   V3 operator* (double k) const { return {x * k, y * k, z * k}; }
   double dot (const V3 &o) const { return x * o.x + y * o.y + z * o.z; }
   V3 cross (const V3 &o) const { return {y * o.z - z * o.y, z * o.x - x * o.z, x * o.y - y * o.x}; }
   double length () const { return std::sqrt (dot (*this)); }
   V3 unit () const
   {
      const double l = length ();
      return l > 0.0 ? V3 {x / l, y / l, z / l} : V3 {0.0, 0.0, 1.0};
   }
};

/// The axes DXF gives the plane with normal @p n (its "arbitrary axis algorithm").
void axesOf (const V3 &n, V3 &ax, V3 &ay)
{
   const double limit = 1.0 / 64.0;
   ax = (std::fabs (n.x) < limit && std::fabs (n.y) < limit ? V3 {0.0, 1.0, 0.0}.cross (n) : V3 {0.0, 0.0, 1.0}.cross (n)).unit ();
   ay = n.cross (ax).unit ();
}

V3 normalOf (const nestalis::DxfEntity &e)
{
   const V3 n {e.nx, e.ny, e.nz};
   return n.length () > 1e-12 ? n.unit () : V3 {0.0, 0.0, 1.0};
}

/// One sign for a plane's two normals: z up, else y, else x.
V3 canonical (const V3 &n)
{
   const bool flip = n.z < -1e-9 || (std::fabs (n.z) <= 1e-9 && (n.y < -1e-9 || (std::fabs (n.y) <= 1e-9 && n.x < 0.0)));
   return flip ? n * -1.0 : n;
}

bool isOcs (const nestalis::DxfEntity &e)
{
   using namespace nestalis;
   if (const auto *p = dynamic_cast<const DxfPolyline *> (&e)) {
      return !p->is3D;
   }
   return dynamic_cast<const DxfCircle *> (&e) || dynamic_cast<const DxfArc *> (&e) || dynamic_cast<const DxfLwPolyline *> (&e)
          || dynamic_cast<const DxfText *> (&e) || dynamic_cast<const DxfInsert *> (&e);
}
} // namespace

DxfPlaneReport DxfParser::layFlat (std::vector<DxfEntityPtr> &entities)
{
   DxfPlaneReport report;
   // ---- 1. The plane: most entities drawn in a plane of their own vote for it; a drawing made
   //         only of lines and splines tells it by its points.
   std::map<std::array<long long, 3>, std::pair<int, V3>> votes;
   std::vector<V3> points; // in space, of the entities given in space
   for (const auto &ep : entities) {
      const DxfEntity &e = *ep;
      if (isOcs (e) || dynamic_cast<const DxfEllipse *> (&e)) {
         const V3 n = canonical (normalOf (e));
         auto &v = votes[{std::llround (n.x * 1e6), std::llround (n.y * 1e6), std::llround (n.z * 1e6)}];
         ++v.first;
         v.second = n;
      }
      if (const auto *l = dynamic_cast<const DxfLine *> (&e)) {
         points.push_back ({l->x1, l->y1, l->z1});
         points.push_back ({l->x2, l->y2, l->z2});
      } else if (const auto *p = dynamic_cast<const DxfPolyline *> (&e); p && p->is3D) {
         for (size_t i = 0; i < p->pts.size (); ++i) {
            points.push_back ({p->pts[i].first, p->pts[i].second, i < p->zs.size () ? p->zs[i] : 0.0});
         }
      } else if (const auto *s = dynamic_cast<const DxfSpline *> (&e)) {
         for (size_t i = 0; i < s->ctrlPts.size (); ++i) {
            points.push_back ({s->ctrlPts[i].first, s->ctrlPts[i].second, i < s->ctrlZ.size () ? s->ctrlZ[i] : 0.0});
         }
         for (size_t i = 0; i < s->fitPts.size (); ++i) {
            points.push_back ({s->fitPts[i].first, s->fitPts[i].second, i < s->fitZ.size () ? s->fitZ[i] : 0.0});
         }
      }
   }
   V3 n {0.0, 0.0, 1.0};
   if (!votes.empty ()) {
      int best = -1;
      for (const auto &[key, v] : votes) {
         if (v.first > best) {
            best = v.first;
            n = v.second;
         }
      }
   } else if (points.size () >= 3) {
      // The plane through the points: the normal from the two directions that span them most.
      V3 lo = points[0], hi = points[0];
      for (const V3 &p : points) {
         lo = {std::min (lo.x, p.x), std::min (lo.y, p.y), std::min (lo.z, p.z)};
         hi = {std::max (hi.x, p.x), std::max (hi.y, p.y), std::max (hi.z, p.z)};
      }
      const V3 span = hi - lo;
      const double size = std::max ({span.x, span.y, span.z, 1e-9});
      if (span.z > 1e-6 * size) { // not on a level plane: find the one it is on
         const V3 &a = points[0];
         size_t ib = 0;
         double far = 0.0;
         for (size_t i = 1; i < points.size (); ++i) {
            if ((points[i] - a).length () > far) {
               far = (points[i] - a).length ();
               ib = i;
            }
         }
         const V3 ab = points[ib] - a;
         double bestArea = 0.0;
         for (const V3 &p : points) {
            const V3 c = ab.cross (p - a);
            if (c.length () > bestArea) {
               bestArea = c.length ();
               n = c.unit ();
            }
         }
         n = canonical (n);
      }
   }
   n = canonical (n);
   report.normal[0] = n.x;
   report.normal[1] = n.y;
   report.normal[2] = n.z;
   const bool level = std::fabs (n.x) < 1e-9 && std::fabs (n.y) < 1e-9;
   report.otherPlane = !level;
   V3 ax, ay;
   axesOf (n, ax, ay);
   if (level) {
      ax = {1.0, 0.0, 0.0};
      ay = {0.0, 1.0, 0.0};
   }

   // ---- 2. Everything into that plane's X and Y.
   auto flat = [&] (const V3 &p) { return std::make_pair (p.dot (ax), p.dot (ay)); };
   double heightLo = 1e300, heightHi = -1e300;
   auto height = [&] (const V3 &p) {
      const double h = p.dot (n);
      heightLo = std::min (heightLo, h);
      heightHi = std::max (heightHi, h);
   };
   auto ocsToWorld = [] (const DxfEntity &e, double x, double y, double z) {
      const V3 en = normalOf (e);
      V3 eax, eay;
      axesOf (en, eax, eay);
      return eax * x + eay * y + en * z;
   };
   auto sameSide = [&] (const DxfEntity &e) { return normalOf (e).dot (n) >= 0.0; };
   auto angleOf = [] (const std::pair<double, double> &c, const std::pair<double, double> &p) {
      return std::atan2 (p.second - c.second, p.first - c.first) * 180.0 / M_PI;
   };
   for (auto &ep : entities) {
      DxfEntity &e = *ep;
      const V3 en = normalOf (e);
      const bool flipped = isOcs (e) && en.dot (n) < -1e-9;
      if (flipped || (isOcs (e) && std::fabs (std::fabs (en.dot (n)) - 1.0) > 1e-6)) {
         ++report.turned; // drawn from the other side (or in a tilted plane of its own)
      }
      if (auto *l = dynamic_cast<DxfLine *> (&e)) {
         const V3 a {l->x1, l->y1, l->z1}, b {l->x2, l->y2, l->z2};
         height (a);
         height (b);
         std::tie (l->x1, l->y1) = flat (a);
         std::tie (l->x2, l->y2) = flat (b);
         l->z1 = l->z2 = 0.0;
      } else if (auto *c = dynamic_cast<DxfCircle *> (&e)) {
         const V3 centre = ocsToWorld (e, c->cx, c->cy, c->cz);
         height (centre);
         std::tie (c->cx, c->cy) = flat (centre);
         c->cz = 0.0;
      } else if (auto *a = dynamic_cast<DxfArc *> (&e)) {
         const double s0 = a->start * M_PI / 180.0, s1 = a->end * M_PI / 180.0;
         const V3 centre = ocsToWorld (e, a->cx, a->cy, a->cz);
         const V3 p0 = ocsToWorld (e, a->cx + a->r * std::cos (s0), a->cy + a->r * std::sin (s0), a->cz);
         const V3 p1 = ocsToWorld (e, a->cx + a->r * std::cos (s1), a->cy + a->r * std::sin (s1), a->cz);
         height (centre);
         const auto c2 = flat (centre);
         const double from = angleOf (c2, flat (p0)), to = angleOf (c2, flat (p1));
         a->cx = c2.first;
         a->cy = c2.second;
         a->cz = 0.0;
         if (sameSide (e)) {
            a->start = from;
            a->end = to;
         } else { // seen from the other side it runs the other way
            a->start = to;
            a->end = from;
         }
      } else if (auto *lw = dynamic_cast<DxfLwPolyline *> (&e)) {
         for (auto &p : lw->pts) {
            const V3 w = ocsToWorld (e, p.first, p.second, lw->elevation);
            height (w);
            p = flat (w);
         }
         if (!sameSide (e)) {
            for (double &b : lw->bulges) {
               b = -b;
            }
         }
         lw->elevation = 0.0;
      } else if (auto *pl = dynamic_cast<DxfPolyline *> (&e)) {
         for (size_t i = 0; i < pl->pts.size (); ++i) {
            const double z = i < pl->zs.size () ? pl->zs[i] : 0.0;
            const V3 w = pl->is3D ? V3 {pl->pts[i].first, pl->pts[i].second, z} : ocsToWorld (e, pl->pts[i].first, pl->pts[i].second, pl->elevation);
            height (w);
            pl->pts[i] = flat (w);
         }
         if (!pl->is3D && !sameSide (e)) {
            for (double &b : pl->bulges) {
               b = -b;
            }
         }
         pl->zs.assign (pl->pts.size (), 0.0);
         pl->elevation = 0.0;
      } else if (auto *el = dynamic_cast<DxfEllipse *> (&e)) {
         const V3 centre {el->cx, el->cy, el->cz}, major {el->mx, el->my, el->mz};
         height (centre);
         std::tie (el->cx, el->cy) = flat (centre);
         el->mx = major.dot (ax);
         el->my = major.dot (ay);
         el->cz = el->mz = 0.0;
         if (!sameSide (e)) { // the minor axis the other way: the parameter runs backwards
            const double s = el->start, t = el->end;
            el->start = std::fmod (2.0 * M_PI - t, 2.0 * M_PI);
            el->end = el->start + (t - s);
         }
      } else if (auto *sp = dynamic_cast<DxfSpline *> (&e)) {
         for (size_t i = 0; i < sp->ctrlPts.size (); ++i) {
            const V3 w {sp->ctrlPts[i].first, sp->ctrlPts[i].second, i < sp->ctrlZ.size () ? sp->ctrlZ[i] : 0.0};
            height (w);
            sp->ctrlPts[i] = flat (w);
         }
         for (size_t i = 0; i < sp->fitPts.size (); ++i) {
            const V3 w {sp->fitPts[i].first, sp->fitPts[i].second, i < sp->fitZ.size () ? sp->fitZ[i] : 0.0};
            height (w);
            sp->fitPts[i] = flat (w);
         }
         sp->ctrlZ.clear ();
         sp->fitZ.clear ();
      } else if (auto *t = dynamic_cast<DxfText *> (&e)) {
         const double r = t->rotation * M_PI / 180.0;
         const V3 at = ocsToWorld (e, t->x, t->y, t->z), along = ocsToWorld (e, t->x + std::cos (r), t->y + std::sin (r), t->z);
         const auto a2 = flat (at);
         t->rotation = angleOf (a2, flat (along));
         std::tie (t->x, t->y) = a2;
         t->z = 0.0;
      } else if (auto *m = dynamic_cast<DxfMText *> (&e)) {
         std::tie (m->x, m->y) = flat (V3 {m->x, m->y, m->z}); // MTEXT's point is in space
         m->z = 0.0;
      } else if (auto *ins = dynamic_cast<DxfInsert *> (&e)) {
         std::tie (ins->x, ins->y) = flat (ocsToWorld (e, ins->x, ins->y, ins->z));
         ins->z = 0.0;
      }
      e.nx = e.ny = 0.0;
      e.nz = 1.0;
   }
   if (heightHi > heightLo) {
      double size = 0.0;
      for (const auto &ep : entities) {
         if (const auto *l = dynamic_cast<const DxfLine *> (ep.get ())) {
            size = std::max (size, std::hypot (l->x2 - l->x1, l->y2 - l->y1));
         }
      }
      report.notFlat = heightHi - heightLo > 1e-6 * std::max (1.0, size);
   }
   return report;
}

} // namespace nestalis
