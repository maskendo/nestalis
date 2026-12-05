#pragma once
#include "nestalis/ManualAssistant.hpp"

#include <QByteArray>
#include <QString>

#include <vector>

/**
 * @brief The text of a machine's manual, page by page: PDF (read here, no other program needed),
 *        plain text, Markdown or HTML.
 *
 * PDF: compressed streams and object streams, fonts with ToUnicode maps (any language), simple
 * fonts with WinAnsi, MacRoman or Standard encodings and their differences, glyph widths (for
 * spaces and line breaks), forms and inline images. Protected PDFs that open without a password
 * (RC4, AES-128, AES-256) are read as they are; those that need one, and scanned ones (pictures of
 * pages, no text), are told apart. If a PDF gives almost no text, the system's pdftotext is tried.
 */
namespace ManualText
{
struct Result {
   std::vector<nestalis::ManualPage> pages; ///< pages with text (numbered as in the file, from 1)
   int pagesInFile {0};
   QString error; ///< why the text could not be read (in the language of the interface); empty if it could
   bool encrypted {false};
   bool scanned {false}; ///< pages without text: pictures of the pages
   QString how; ///< "PDF", "pdftotext", "text", "HTML"
   int characters () const;
};

Result read (const QString &path);
Result fromPdf (const QByteArray &pdf);
/// Plain text: pages split at form feeds, or every 60 lines.
Result fromText (const QString &text);
} // namespace ManualText
