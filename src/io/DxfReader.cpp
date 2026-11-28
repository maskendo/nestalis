// SPDX-License-Identifier: MIT
/**
 * @file DxfReader.cpp
 * @brief Implementation of the DxfReader class.
 *
 * This file defines the sequential DXF reader used to tokenize
 * ASCII DXF files into (group code, value) pairs.
 * Each call to @ref next reads two lines: one for the integer
 * group code and one for its textual value.
 * The class also supports single-element look-ahead via @ref peek
 * and @ref unread, which allows parsers to “push back” one record.
 */

#include "nestalis/io/DxfReader.hpp"

#include <sstream>

namespace nestalis
{

//------------------------------------------------------------------------------
// Constructor / Basic state
//------------------------------------------------------------------------------

/**
 * @brief Construct a DXF reader bound to a given file path.
 *
 * Opens the file in text mode for sequential reading.
 *
 * @param path Absolute or relative path to an ASCII DXF file.
 */
DxfReader::DxfReader (const std::string &path)
{
   file_.open (path, std::ios::in);
}

/**
 * @brief Check whether the underlying file stream is valid.
 * @return True if the file was opened successfully and is ready for reading.
 */
bool DxfReader::good () const
{
   return file_.good ();
}

//------------------------------------------------------------------------------
// Core reading logic
//------------------------------------------------------------------------------

/**
 * @brief Read the next (group-code, value) pair from the DXF file.
 *
 * This method reads two lines from the file:
 * - The first line must contain an integer group code.
 * - The second line contains the associated string value.
 *
 * Blank lines are skipped automatically.
 * If the end of file is reached, an empty optional is returned.
 *
 * @return A @ref DxfPair with (code, value), or std::nullopt on EOF.
 */
std::optional<DxfPair> DxfReader::next ()
{
   // Return look-ahead value if available
   if (lookahead_) {
      auto out = lookahead_;
      lookahead_.reset ();
      return out;
   }

   std::string codeStr, value;

   // Skip empty lines before reading the group code
   do {
      if (!std::getline (file_, codeStr)) {
         return std::nullopt; // EOF
      }
   } while (codeStr.empty ());

   // Read the following line as the value
   if (!std::getline (file_, value)) {
      return std::nullopt; // Incomplete pair at EOF
   }

   int code = 0;
   try {
      code = std::stoi (codeStr);
   } catch (...) {
      code = 0; // Fallback on malformed code
   }
   return DxfPair {code, value};
}

//------------------------------------------------------------------------------
// Look-ahead / Push-back
//------------------------------------------------------------------------------

/**
 * @brief Peek the next (code,value) pair without consuming it.
 *
 * Allows the parser to inspect one record in advance.
 * The returned pair will be delivered again by the next call to @ref next.
 *
 * @return The next available @ref DxfPair, or std::nullopt if EOF.
 */
std::optional<DxfPair> DxfReader::peek ()
{
   if (!lookahead_) {
      lookahead_ = next ();
   }
   return lookahead_;
}

/**
 * @brief Push a previously read pair back into the reader.
 *
 * The provided pair will be returned on the next call to @ref next.
 * Only a single element of look-ahead is supported.
 *
 * @param p Pair to be re-read.
 */
void DxfReader::unread (const DxfPair &p)
{
   lookahead_ = p;
}

} // namespace nestalis