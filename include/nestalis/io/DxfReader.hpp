// SPDX-License-Identifier: MIT
/**
 * @file DxfReader.hpp
 * @brief Sequential reader for ASCII DXF (group-code/value) pairs.
 *
 * The DXF format stores data as alternating lines of integer *group codes*
 * and their textual *values*.  This class provides simple tokenization plus
 * a one-element look-ahead buffer so parsers can “peek” or “unread” records.
 */
#pragma once
#include <fstream>
#include <optional>
#include <string>

namespace nestalis
{

/**
 * @brief One (code, value) record read from a DXF file.
 */
struct DxfPair {
   int code = 0; ///< DXF group code (e.g. 0, 10, 20 …)
   std::string value; ///< Raw string value (unparsed)
};

/**
 * @brief Lightweight DXF tokenizer with optional look-ahead.
 */
class DxfReader
{
public:
   /// Construct a reader for a given file path.
   explicit DxfReader (const std::string &path);

   /// True if the underlying file stream is valid.
   bool good () const;

   /**
    * @brief Read the next (code,value) pair.
    * @return A pair, or std::nullopt on EOF.
    *
    * Reads two lines: one containing the integer code and one containing
    * its associated string value.
    */
   std::optional<DxfPair> next ();

   /// Peek the next pair without consuming it.
   std::optional<DxfPair> peek ();

   /// Push one pair back so it can be re-read.
   void unread (const DxfPair &p);

private:
   std::ifstream file_;
   std::optional<DxfPair> lookahead_;
};

} // namespace nestalis