#pragma once
/**
 * @file Model3D.hpp
 * @brief The third coordinate: points in space, triangle meshes, and a part as a solid: flat (its
 *        outline extruded by the sheet's thickness) or folded along its bend lines.
 *
 * The nesting works in the plane of the sheet; a part is still a solid of a given thickness, and
 * often a folded one. This builds that solid from the flat pattern, to look at it, check it and
 * hand it on (STL, OBJ).
 *
 * Space: X and Y as in the flat pattern, Z up out of its top face; mm. The flat part lies on
 * Z = 0 (its bottom face) to Z = thickness. A bend line is drawn on the flat pattern at the
 * middle of the bend; the bend takes a strip of the pattern as wide as its bend allowance,
 * angle · (inner radius + K · thickness), centred on the line.
 */
#include "nestalis/Export.hpp"
#include "nestalis/Polygon.hpp"

#include <array>
#include <iosfwd>
#include <string>
#include <vector>

namespace nestalis
{

/// A point (or a vector) in space, mm.
struct NESTALIS_API Point3 {
   double x {0.0}, y {0.0}, z {0.0};

   Point3 operator+ (const Point3 &o) const { return {x + o.x, y + o.y, z + o.z}; }
   Point3 operator- (const Point3 &o) const { return {x - o.x, y - o.y, z - o.z}; }
   Point3 operator* (double k) const { return {x * k, y * k, z * k}; }
   bool operator== (const Point3 &o) const { return x == o.x && y == o.y && z == o.z; }
   double dot (const Point3 &o) const { return x * o.x + y * o.y + z * o.z; }
   Point3 cross (const Point3 &o) const { return {y * o.z - z * o.y, z * o.x - x * o.z, x * o.y - y * o.x}; }
   double length () const;
   Point3 normalized () const;
};

/// A box in space (empty while min > max).
struct NESTALIS_API Box3 {
   Point3 min {1e300, 1e300, 1e300}, max {-1e300, -1e300, -1e300};
   bool empty () const { return min.x > max.x; }
   void add (const Point3 &p);
   Point3 size () const { return empty () ? Point3 {} : max - min; }
   Point3 centre () const { return empty () ? Point3 {} : (min + max) * 0.5; }
};

/// Triangles in space. Each triangle runs anticlockwise seen from outside the solid.
struct NESTALIS_API Mesh {
   std::vector<Point3> vertices;
   std::vector<std::array<int, 3>> triangles;

   bool empty () const { return triangles.empty (); }
   Box3 bounds () const;
   /// Surface area (mm²).
   double area () const;
   /// Volume enclosed (mm³): right for a closed mesh.
   double volume () const;
   /// Unit normal of a triangle (zero for a degenerate one).
   Point3 normal (size_t triangle) const;
   /// Adds the triangles of @p other.
   void append (const Mesh &other);
};

/// A bend line of the flat pattern (mm, in the pattern's plane) and its bend.
struct NESTALIS_API BendLine {
   double x1 {0.0}, y1 {0.0}, x2 {0.0}, y2 {0.0};
   /// Degrees: + folds the far side up (towards +Z: the top face inside the bend), − down;
   /// 0 is only a marked line. Which side counts as far does not matter: the solid is the same.
   double angle {90.0};
};

/// How the sheet bends.
struct NESTALIS_API FoldSettings {
   double thickness {2.0}; ///< mm
   double innerRadius {-1.0}; ///< mm; below 0: the thickness
   double kFactor {0.33}; ///< where the neutral layer runs, 0..0.5 of the thickness from the inside
   double maxStepDeg {10.0}; ///< each bend is drawn in steps of at most this
};

/// The part as a solid.
struct NESTALIS_API Solid3D {
   Mesh mesh;
   int bends {0}; ///< bend lines folded
   /// Empty if the part folded as asked; otherwise why it is shown flat (bend lines crossing on
   /// the part, a bend line off it...), in English (for I18n::text).
   std::string problem;
};

class NESTALIS_API Model3D
{
public:
   /**
    * @brief Triangles that cover a polygon with holes (ear clipping, holes bridged in).
    *
    * @param rings The outline first, then the holes; any orientation; open or closed rings.
    * @return Triangles as indices into the rings' points numbered one after the other (the
    *         closing point of a closed ring not counted), anticlockwise (Y up).
    */
   static std::vector<std::array<int, 3>> triangulate (const std::vector<std::vector<std::array<double, 2>>> &rings);

   /// The part flat: its outline (internal units) extruded from Z = 0 to the thickness (mm).
   static Mesh extrude (const Polygon &shape, double thickness);

   /**
    * @brief The part folded along @p bends.
    *
    * The flat pattern is cut along each bend's strip (and the strip into steps); the side of
    * each bend away from the biggest flat face turns about the bend, the strip curls round it.
    * Bend lines that cross on the part cannot all be folded: then the part comes flat, with
    * Solid3D::problem saying why. Lines with angle 0, or that miss the part, are left alone.
    *
    * @param shape Flat pattern (internal units).
    * @param bends In mm, the same coordinates as @p shape.
    */
   static Solid3D fold (const Polygon &shape, const std::vector<BendLine> &bends, const FoldSettings &settings);

   /// Binary STL (the usual one; @p name goes in its header).
   static bool writeStl (const std::string &path, const Mesh &mesh, const std::string &name = "nestalis");
   /// The same file's bytes.
   static std::string stl (const Mesh &mesh, const std::string &name = "nestalis");
   /// Wavefront OBJ (text; one object, shared vertices).
   static bool writeObj (const std::string &path, const Mesh &mesh, const std::string &name = "nestalis");
   static void writeObj (std::ostream &out, const Mesh &mesh, const std::string &name);
};

} // namespace nestalis
