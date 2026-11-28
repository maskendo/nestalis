#pragma once
#include "../Export.hpp"
#include "../Part.hpp"
#include "../Polygon.hpp"

#include <string>
#include <vector>

// Forward declaration of pugixml to expose loadFromString API
// without including the heavy pugixml headers here.
namespace pugi
{
class xml_document;
}

namespace nestalis
{

/**
 * @brief Represents a container or "bin" in which parts will be nested.
 *
 * A bin defines the physical or logical area available for nesting operations.
 * Although typically rectangular, arbitrary polygonal boundaries are supported.
 *
 * Equality and hashing are based solely on the unique string ID.
 */
struct Bin {
   /**
    * @brief Unique logical identifier (UTF-8 friendly).
    */
   std::string id;

   /**
    * @brief Geometric boundary of the bin (usually rectangular).
    */
   Polygon boundary;

   /**
    * @brief Number of times this bin is repeated or duplicated.
    */
   int repeats {1};

   /**
    * @brief Equality operator based on logical identity.
    * @param other The bin to compare with.
    * @return `true` if both bins share the same ID.
    */
   bool operator== (const Bin &other) const noexcept { return id == other.id; }

   /**
    * @brief Inequality operator.
    */
   bool operator!= (const Bin &other) const noexcept { return !(*this == other); }

   /**
    * @brief Hash helper based on the bin ID.
    * @return Hash value of the `id` string.
    */
   std::size_t hash () const noexcept { return std::hash<std::string> () (id); }
};

/**
 * @brief Hash functor to enable using Bin in unordered containers.
 *
 * Example:
 * @code
 * std::unordered_set<Bin, nestalis::BinHashById> bins;
 * @endcode
 */
struct BinHashById {
   std::size_t operator() (const Bin &b) const noexcept { return b.hash (); }
};

/**
 * @brief Utility for parsing parts and bins from SVG files or strings.
 *
 * This class wraps basic SVG import functionality using the PugiXML library.
 * It supports loading part shapes and bin definitions for use in nesting algorithms.
 */
struct NESTALIS_API SvgParser {
   /**
    * @brief Loads an SVG file and extracts parts (shapes) from it.
    *
    * @param filepath Path to the SVG file.
    * @return Vector of extracted parts.
    */
   static std::vector<Part> loadPartsFromFile (const std::string &filepath);

   /**
    * @brief Loads parts directly from an SVG string.
    *
    * Useful for unit testing and in-memory parsing.
    *
    * @param svgContent SVG data as a string.
    * @return Vector of extracted parts.
    */
   static std::vector<Part> loadPartsFromString (const std::string &svgContent);

   /**
    * @brief Creates a rectangular bin with dimensions in user units.
    *
    * @param width_user_units Width of the bin.
    * @param height_user_units Height of the bin.
    * @return A rectangular bin polygon.
    */
   static Bin loadBinRect (i64 width_user_units, i64 height_user_units);

private:
   /**
    * @brief Internal parser operating on a pre-loaded pugixml document.
    *
    * @param doc Parsed XML document containing SVG data.
    * @return Vector of extracted parts.
    */
   static std::vector<Part> parseSvg (pugi::xml_document &doc);
};

} // namespace nestalis