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

private:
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