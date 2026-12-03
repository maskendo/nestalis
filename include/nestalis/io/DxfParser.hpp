#pragma once
#include "DxfEntity.hpp"
#include "DxfReader.hpp"
#include "../Export.hpp"

#include <string>
#include <vector>

namespace nestalis
{

/**
 * @class DxfParser
 * @brief ASCII DXF file parser for 2D geometric entities.
 *
 * This class reads DXF files (R12–R2000 style) and converts the content
 * of the ENTITIES section into in-memory geometric objects.
 * It focuses on 2D geometry commonly used in nesting and cutting applications.
 *
 * @details
 * Supported entity types:
 * - LINE
 * - CIRCLE
 * - ARC
 * - LWPOLYLINE
 * - POLYLINE / VERTEX / SEQEND
 * - ELLIPSE
 * - SPLINE
 * - TEXT
 * - MTEXT
 * - INSERT
 *
 * Unsupported or malformed entities are silently ignored.
 * All Z coordinates are ignored (assumed to be zero).
 */
#if defined(_MSC_VER)
#pragma warning(push)
#pragma warning(disable : 4251)
#endif

/// Where the drawing lay in space, and what was done to bring it flat.
struct NESTALIS_API DxfPlaneReport {
   int turned {0}; ///< entities drawn from below (extrusion 0, 0, -1), turned the right way round
   bool otherPlane {false}; ///< the drawing is in another plane (XZ, YZ, tilted): laid on XY
   bool notFlat {false}; ///< not all at the same height or in the same plane: projected onto the main one
   double normal[3] {0.0, 0.0, 1.0}; ///< the drawing's plane
};

class NESTALIS_API DxfParser
{
public:
   /**
    * @brief Loads and parses a DXF file from disk.
    *
    * Opens the ASCII DXF file, reads all sections, and extracts
    * entities from the ENTITIES section into structured objects.
    *
    * @param path Path to the DXF file on disk.
    * @return `true` if the file was successfully opened and parsed,
    *         `false` otherwise (invalid path or malformed DXF).
    */
   bool load (const std::string &path);

   /**
    * @brief Returns the list of parsed entities.
    * @return A constant reference to the vector of parsed entities.
    */
   const std::vector<DxfEntityPtr> &entities () const { return entities_; }

   /**
    * @brief Check whether the parser has any valid entities.
    *
    * @details
    * Returns true if, after the last call to @ref load,
    * one or more valid DXF entities were successfully parsed
    * and stored in memory.
    *
    * @return True if any entities are currently loaded, false otherwise.
    */
   bool hasEntities () const { return !entities_.empty (); }

   /**
    * @brief Get the total number of parsed entities.
    *
    * @details
    * Returns the number of DXF entities currently stored internally.
    * If no file has been loaded yet, or all entities were invalid,
    * this will return 0.
    *
    * @return The number of entities currently held by the parser.
    */
   size_t entityCount () const { return entities_.size (); }

   /// Where the drawing lay: see DxfPlaneReport. Filled by load (), or by layFlat ().
   const DxfPlaneReport &plane () const { return plane_; }

   /**
    * @brief Brings every entity into the drawing's own plane, X and Y (Z dropped).
    *
    * DXF keeps the third coordinate: Z, and for circles, arcs, 2D polylines and texts the plane
    * they are drawn in (extrusion direction, the "OCS"). CAD programs often write a part's arcs
    * seen from below (extrusion 0, 0, -1): read as they come, those arcs would be mirrored.
    * Parts may also be drawn on another plane (a flat pattern on XZ, from a 3D model). This finds
    * the plane most of the drawing is in and lays everything flat in it: X and Y as seen from
    * its front side. load () calls it; call it after filling entities by other means.
    */
   static DxfPlaneReport layFlat (std::vector<DxfEntityPtr> &entities);

private:
   DxfPlaneReport plane_;
   std::vector<DxfEntityPtr> entities_; ///< List of all parsed DXF entities.

   /**
    * @brief Main DXF parsing loop.
    *
    * Iterates over all (code, value) pairs in the DXF file and delegates
    * parsing of each recognized entity or section.
    *
    * @param r Active DXF reader.
    */
   void parseRoot (DxfReader &r);

   /**
    * @brief Dispatches entity parsing based on DXF type name.
    *
    * Detects the entity type string (e.g. `"LINE"`, `"CIRCLE"`, etc.)
    * and invokes the matching parsing method.
    * Unknown entities are skipped safely without raising exceptions.
    *
    * @param r DXF reader positioned after the type identifier.
    * @param type DXF entity type string.
    */
   void parseEntity (DxfReader &r, const std::string &type);

   /** @brief Parses a LINE entity (two endpoints). */
   void parseLINE (DxfReader &r);

   /** @brief Parses a CIRCLE entity (center and radius). */
   void parseCIRCLE (DxfReader &r);

   /** @brief Parses an ARC entity (center, radius, start/end angles). */
   void parseARC (DxfReader &r);

   /** @brief Parses a LWPOLYLINE entity (lightweight polyline). */
   void parseLWPOLYLINE (DxfReader &r);

   /** @brief Parses a classic POLYLINE with VERTEX/SEQEND structure. */
   void parsePOLYLINE (DxfReader &r);

   /** @brief Parses an ELLIPSE entity (2D ellipse). */
   void parseELLIPSE (DxfReader &r);

   /** @brief Parses a SPLINE entity (B-spline curve). */
   void parseSPLINE (DxfReader &r);

   /** @brief Parses a TEXT entity (single-line text). */
   void parseTEXT (DxfReader &r);

   /** @brief Parses an MTEXT entity (multi-line text). */
   void parseMTEXT (DxfReader &r);

   /** @brief Parses an INSERT entity (block reference). */
   void parseINSERT (DxfReader &r);

   /**
    * @brief Safely converts a string to a floating-point value.
    * @param s Input string to convert.
    * @return Converted double value, or 0.0 if the conversion fails.
    */
   static double to_double (const std::string &s);
};

#if defined(_MSC_VER)
#pragma warning(pop)
#endif

} // namespace nestalis