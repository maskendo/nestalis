#pragma once
#include "nestalis/Part.hpp"

#include <QByteArray>
#include <QString>

#include <vector>

/**
 * Reading and writing parts as SVG.
 *
 * One <path> per part: the first sub-path is the outline and the others are holes; `id` is the
 * name and `data-cantidad` the number of copies. Units are millimetres. Any SVG can be read
 * (quantities default to 1); files written here can be opened in any SVG editor.
 */
namespace PartIo
{
/// Parts of an SVG document. On failure returns an empty list and fills `error`.
std::vector<nestalis::Part> fromSvg (const QByteArray &svg, QString *error = nullptr);

/// The parts as an SVG document, laid out in rows so the drawing can be looked at.
QByteArray toSvg (const std::vector<nestalis::Part> &parts);

bool readFile (const QString &path, std::vector<nestalis::Part> &parts, QString *error = nullptr);
bool writeFile (const QString &path, const std::vector<nestalis::Part> &parts);
} // namespace PartIo
