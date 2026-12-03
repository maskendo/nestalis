// SPDX-License-Identifier: MIT
/**
 * @file DxfEntity.hpp
 * @brief Plain-old data structures representing basic DXF entities.
 *
 * These are minimal in-memory representations used by the parser.
 * Conversion to application geometry (e.g. Nestalis polygons)
 * is handled externally.
 */
#pragma once
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace nestalis
{

/**
 * @brief Abstract base type for all DXF entities.
 */
struct DxfEntity {
   std::string type; ///< Raw DXF entity type name (e.g. "LINE").
   std::string layer; ///< Layer name (group code 8), as written in the file.
   /// Extrusion direction (210, 220, 230): the normal of the entity's plane. Circles, arcs and
   /// 2D polylines give their points in that plane's own axes (the DXF "OCS"); (0, 0, -1) is a
   /// shape drawn from below, mirrored. DxfParser::load brings everything into the drawing's plane.
   double nx = 0.0, ny = 0.0, nz = 1.0;
   virtual ~DxfEntity () = default;
};

/// 2D LINE entity.
struct DxfLine : DxfEntity {
   double x1 = 0.0, y1 = 0.0;
   double x2 = 0.0, y2 = 0.0;
   double z1 = 0.0, z2 = 0.0; ///< 30, 31
   DxfLine () { type = "LINE"; }
};

/// 2D CIRCLE entity.
struct DxfCircle : DxfEntity {
   double cx = 0.0, cy = 0.0, r = 0.0;
   double cz = 0.0; ///< 30 (elevation of its plane)
   DxfCircle () { type = "CIRCLE"; }
};

/// 2D ARC entity (angles in degrees, counter-clockwise).
struct DxfArc : DxfEntity {
   double cx = 0.0, cy = 0.0, r = 0.0;
   double cz = 0.0; ///< 30 (elevation of its plane)
   double start = 0.0; ///< Start angle, degrees
   double end = 0.0; ///< End angle, degrees
   DxfArc () { type = "ARC"; }
};

/**
 * @brief Lightweight 2D polyline (LWPOLYLINE).
 *
 * @details
 * - Vertices are stored in @ref pts.
 * - Bulges are stored in @ref bulges and apply to the segment
 *   starting at the same index (from vertex i to i+1, or to
 *   vertex 0 when i is the last and @ref closed is true).
 * - If a given segment is straight, its bulge is 0.0.
 */
struct DxfLwPolyline : DxfEntity {
   std::vector<std::pair<double, double>> pts; ///< Vertex coordinates
   std::vector<double> bulges; ///< Per-segment bulge values (same size as pts; default 0.0)
   bool closed = false; ///< Flag bit 1 (group 70)
   double elevation = 0.0; ///< 38: Z of its plane
   DxfLwPolyline () { type = "LWPOLYLINE"; }
};

/**
 * @brief Classic POLYLINE with VERTEX/SEQEND sequence.
 *
 * @details
 * - Vertices are stored in @ref pts with optional per-segment @ref bulges,
 *   same convention as LWPOLYLINE.
 * - Only 2D polylines are targeted; 3D is ignored.
 */
struct DxfPolyline : DxfEntity {
   std::vector<std::pair<double, double>> pts; ///< Vertex coordinates
   std::vector<double> bulges; ///< Per-segment bulge values (same size as pts; default 0.0)
   bool closed = false; ///< Polyline flag (bit 1 of group 70)
   bool is3D = false; ///< flag 8: the vertices are in space (with zs), not in the polyline's plane
   double elevation = 0.0; ///< 30 of the POLYLINE: Z of its plane (2D polylines)
   std::vector<double> zs; ///< 30 of each VERTEX (3D polylines)
   DxfPolyline () { type = "POLYLINE"; }
};

/**
 * @brief ELLIPSE entity.
 *
 * Represents a 2D ellipse defined by center, major axis vector,
 * axis ratio, and start/end parameters in radians.
 */
struct DxfEllipse : DxfEntity {
   double cx = 0.0, cy = 0.0; ///< Center point (group codes 10,20)
   double mx = 0.0, my = 0.0; ///< Endpoint of major axis vector (11,21)
   double cz = 0.0, mz = 0.0; ///< 30, 31
   double ratio = 0.0; ///< Minor/Major axis ratio (code 40)
   double start = 0.0; ///< Start parameter (code 41), radians
   double end = 0.0; ///< End parameter (code 42), radians
   DxfEllipse () { type = "ELLIPSE"; }
};


/**
 * @brief SPLINE entity.
 *
 * Represents a B-spline defined by degree, knots, weights,
 * control points and optionally fit points.
 */
struct DxfSpline : DxfEntity {
   int degree = 0; ///< Degree of the spline (group 71)
   bool closed = false; ///< True if spline is closed (bit 1 of group 70)
   std::vector<double> knots; ///< Knot values (group 40)
   std::vector<double> weights; ///< Optional weights (group 41), matches ctrlPts
   std::vector<std::pair<double, double>> ctrlPts; ///< Control points (groups 10,20)
   std::vector<std::pair<double, double>> fitPts; ///< Fit points (11,21) if present
   std::vector<double> ctrlZ, fitZ; ///< 30, 31 of those points
   DxfSpline () { type = "SPLINE"; }
};


/**
 * @brief Single-line TEXT entity.
 *
 * Contains position, height, rotation and content.
 */
struct DxfText : DxfEntity {
   double x = 0.0, y = 0.0; ///< Insertion point (10,20)
   double z = 0.0; ///< 30
   double height = 0.0; ///< Text height (40)
   double rotation = 0.0; ///< Rotation angle in degrees (50)
   std::string text; ///< Content of the text (1 + 3 if long)
   DxfText () { type = "TEXT"; }
};


/**
 * @brief Multi-line MTEXT entity.
 *
 * Contains position, height, rotation and full text content.
 */
struct DxfMText : DxfEntity {
   double x = 0.0, y = 0.0; ///< Insertion point (10,20)
   double z = 0.0; ///< 30
   double height = 0.0; ///< Initial height (40)
   double rotation = 0.0; ///< Rotation angle in degrees (from 50 or 11,21)
   std::string text; ///< Concatenated content from codes 1 and 3
   DxfMText () { type = "MTEXT"; }
};


/**
 * @brief INSERT entity (block reference).
 *
 * Stores only name and insertion point; ignores block resolution.
 */
struct DxfInsert : DxfEntity {
   double x = 0.0, y = 0.0; ///< Insertion point (10,20)
   double z = 0.0; ///< 30
   std::string name; ///< Block name (group code 2)
   DxfInsert () { type = "INSERT"; }
};

using DxfEntityPtr = std::shared_ptr<DxfEntity>;

} // namespace nestalis