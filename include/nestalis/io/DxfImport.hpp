#pragma once
#include "../Export.hpp"
#include "../Part.hpp"
#include "DxfEntity.hpp"

#include <string>
#include <vector>

namespace nestalis
{

/// How DXF drawings are turned into parts.
struct NESTALIS_API DxfImportOptions {
   /// Ends closer than this (mm) are joined when lines and arcs are chained into contours.
   double joinTolerance {0.05};
   /// Largest gap (mm) between an arc and the straight segments that replace it.
   double chordError {0.02};
   /// Drawing units to mm. 0 = from the file header ($INSUNITS), mm if it does not say.
   double unitToMm {0.0};
};

/// Parts found in a DXF drawing, and what could not be used.
struct NESTALIS_API DxfImportResult {
   std::vector<Part> parts;
   int openContours {0}; ///< Chains of lines/arcs that do not close: ignored.
   int blocks {0}; ///< Block references (INSERT), not exploded: ignored.
   int markLines {0}; ///< Lines on a bend or marking layer kept as marks of a part (Part::marks).
   int strayMarks {0}; ///< Lines on such a layer that fall on no part: ignored.
   double unitToMm {1.0}; ///< Scale used.
   int turned {0}; ///< Entities drawn from below (extrusion 0, 0, -1) turned the right way round (DxfPlaneReport).
   bool otherPlane {false}; ///< The drawing was in another plane (XZ, YZ, tilted): laid flat.
   bool notFlat {false}; ///< Not all at one height or in one plane: projected onto the main one.
   std::string error; ///< Set if the file could not be read at all.
};

/**
 * @brief Parts from a DXF drawing, as drawn in a CAD program.
 *
 *  - LINE, ARC, CIRCLE, LWPOLYLINE / POLYLINE (bulges included), ELLIPSE and SPLINE are turned
 *    into polylines; open pieces are chained end to end into closed contours.
 *  - A contour inside another one is a hole of it; a contour inside a hole is a part of its own.
 *  - A TEXT or MTEXT inside a part names it. "soporte x4" (or "4x soporte", "soporte 4 uds")
 *    names it "soporte" and asks for 4 copies.
 *  - Lines on a layer for bend lines or marking (its name holds BEND, FOLD, PLEG, DOBL, BIEG,
 *    KANT, PLI, MARK, MARC, GRAB, ENGRAV, GRAV, SCRIBE or ETCH, in any case: "BEND_UP",
 *    "Plegado", "Biegelinien", "MARKING"...) are not outlines: each goes to the part it lies
 *    on, as a mark to engrave (Part::marks).
 *  - Identical parts drawn several times become one part with that many copies.
 *  - DXF keeps three coordinates: Z and the plane of each circle, arc and 2D polyline. Those
 *    drawn from below (extrusion 0, 0, -1, common from 3D CAD) are turned the right way round,
 *    and a drawing on another plane (XZ, YZ, tilted) is laid flat (DxfParser::layFlat).
 *  - DXF has Y up; parts come out with Y down, as everywhere else in Nestalis.
 */
struct NESTALIS_API DxfImport {
   static DxfImportResult fromFile (const std::string &path, const std::string &baseName, const DxfImportOptions &options = {});
   static DxfImportResult fromEntities (const std::vector<DxfEntityPtr> &entities, const std::string &baseName,
                                        const DxfImportOptions &options = {});
};

/**
 * @brief Minimal DXF writer (AutoCAD R12 ASCII, readable by any CAD program).
 *
 * Closed polylines and texts on named layers, coordinates in mm with Y up.
 */
/**
 * @brief How a line drawn on @p layer folds, for Part::bendAngles: 0 when the layer is not a bend
 *        layer (marking, cutting...); else the angle in its name (BEND_UP_45, PLIEGUE_ABAJO_135,
 *        FOLD 30DEG), 90 if it gives none; negative when it says down (DOWN, ABAJO, UNTEN, BAS...).
 */
NESTALIS_API double layerBendAngle (const std::string &layer);

/// The layer a line folding @p angle degrees is written on: BEND_UP_90, BEND_DOWN_45, BEND_UP_22.5;
/// MARK for a marking line (0). layerBendAngle reads it back.
NESTALIS_API std::string bendLayerName (double angle);

/// How flatPatternsDxf lays the parts out.
struct NESTALIS_API FlatPatternDxfOptions {
   double gap {20.0}; ///< mm between parts, in a row
   bool notes {true}; ///< "UP 90°" beside each bend line (on its own layer)
   bool names {true}; ///< each part's name (and "x4" for 4 copies) inside it
};

/**
 * @brief The parts flat, side by side along X (Y up, as in CAD): outlines on CUT, holes on HOLES,
 *        each bend line on the layer of its angle (bendLayerName), marking lines on MARK, names on
 *        NAMES. DxfImport reads it back with the same parts, copies, bend lines and angles.
 */
NESTALIS_API std::string flatPatternsDxf (const std::vector<Part> &parts, const FlatPatternDxfOptions &options = {});

class NESTALIS_API DxfWriter
{
public:
   /// Declares a layer with an AutoCAD colour index (1 red, 2 yellow, 3 green, 4 cyan, 5 blue, 7 white).
   void addLayer (const std::string &name, int color);
   void addPolyline (const std::string &layer, const std::vector<std::pair<double, double>> &points, bool closed = true);
   void addText (const std::string &layer, double x, double y, double height, const std::string &text, double rotationDeg = 0.0);
   /// The whole file.
   std::string str () const;

private:
   std::vector<std::pair<std::string, int>> layers_;
   std::string entities_;
};

} // namespace nestalis
