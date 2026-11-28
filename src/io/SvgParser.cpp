#ifndef _USE_MATH_DEFINES
#define _USE_MATH_DEFINES
#endif
#include "nestalis/io/SvgParser.hpp"

#include "nestalis/Config.hpp"
#include "nestalis/Geometry.hpp"

#include <pugixml.hpp>

#include <algorithm>
#include <cctype>
#include <charconv>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <iostream>
#include <limits>
#include <numeric>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace nestalis
{

// ============================================================================
//  Basic numeric utilities and scaling helpers
// ============================================================================

/**
 * @brief Converts a value expressed in user-space SVG units into the internal fixed-point scale.
 * @param userUnits Coordinate value in SVG user units (e.g., millimeters).
 * @return The corresponding integer in internal units, scaled by Config::SCALE.
 */
static inline i64 toIntScaled (double userUnits)
{
   return static_cast<i64> (std::llround (userUnits * static_cast<double> (Config::SCALE)));
}

// ============================================================================
//  Small string helper for trimming spaces in XML attribute values
// ============================================================================

/**
 * @brief Removes leading and trailing whitespace from a string.
 * @param s String to trim (modified in place).
 */
static inline void trim (std::string &s)
{
   auto is_space = [] (unsigned char c) {
      return std::isspace (c) != 0;
   };
   s.erase (s.begin (), std::find_if (s.begin (), s.end (), [&] (unsigned char c) {
               return !is_space (c);
            }));
   s.erase (std::find_if (s.rbegin (), s.rend (),
                          [&] (unsigned char c) {
                             return !is_space (c);
                          })
                  .base (),
            s.end ());
}

// ============================================================================
//  Fast numeric parsing utilities (used for SVG attributes and path data)
// ============================================================================

/**
 * @brief Parses a single floating-point number from a character buffer.
 *
 * Supports optional sign, decimal fraction, and scientific notation.
 * Advances the iterator to the end of the parsed number.
 *
 * @param[in,out] it Current parsing position.
 * @param end End of buffer.
 * @param[out] out Parsed numeric value.
 * @return True if a valid number was read; false otherwise.
 */
static bool parseNumber (const char *&it, const char *end, double &out)
{
   // Skip separators and whitespace
   while (it < end && (std::isspace (static_cast<unsigned char> (*it)) || *it == ',')) {
      ++it;
   }
   if (it >= end) {
      return false;
   }

   const char *start = it;

   // Optional sign
   if (*it == '+' || *it == '-') {
      ++it;
   }

   // Integer part
   while (it < end && std::isdigit (static_cast<unsigned char> (*it))) {
      ++it;
   }

   // Fractional part
   if (it < end && *it == '.') {
      ++it;
      while (it < end && std::isdigit (static_cast<unsigned char> (*it))) {
         ++it;
      }
   }

   // Optional exponent
   if (it < end && (*it == 'e' || *it == 'E')) {
      ++it;
      if (it < end && (*it == '+' || *it == '-')) {
         ++it;
      }
      while (it < end && std::isdigit (static_cast<unsigned char> (*it))) {
         ++it;
      }
   }

   std::string_view sv (start, static_cast<size_t> (it - start));
   // At least one digit, or it is not a number: a stray "-", "." or any other byte must not
   // count as one (damaged data would then loop for ever, adding points without moving on).
   if (std::none_of (sv.begin (), sv.end (), [] (char c) { return std::isdigit (static_cast<unsigned char> (c)) != 0; })) {
      it = start;
      return false;
   }
   const std::string text (sv);
   char *pend = nullptr;
   out = std::strtod (text.c_str (), &pend);
   if (pend == text.c_str () || !std::isfinite (out)) {
      it = start;
      return false;
   }
   return true;
}

/**
 * @brief Reads several consecutive numbers from the buffer.
 * @param[in,out] it Current iterator within the buffer.
 * @param end End of buffer.
 * @param count Number of expected values.
 * @param[out] out Output array of parsed values.
 * @return True if all values were successfully parsed.
 */
static bool parseNumbers (const char *&it, const char *end, int count, double *out)
{
   for (int i = 0; i < count; ++i) {
      if (!parseNumber (it, end, out[i])) {
         return false;
      }
   }

   return true;
}

// ============================================================================
//  Lightweight 2-D vector math in double precision (used before discretization)
// ============================================================================

/**
 * @brief 2D point in double precision (temporary geometric representation).
 */
struct DPoint {
   double x, y;
};

/**
 * @brief Creates a DPoint with given coordinates.
 */
static inline DPoint dpt (double x, double y)
{
   return {x, y};
}

/**
 * @brief Adds two DPoints.
 */
static inline DPoint add (DPoint a, DPoint b)
{
   return {a.x + b.x, a.y + b.y};
}

/**
 * @brief Subtracts two DPoints.
 */
static inline DPoint sub (DPoint a, DPoint b)
{
   return {a.x - b.x, a.y - b.y};
}

/**
 * @brief Multiplies a DPoint by a scalar.
 */
static inline DPoint mul (DPoint a, double s)
{
   return {a.x * s, a.y * s};
}

/**
 * @brief Computes the dot product between two DPoints.
 */
static inline double dot (DPoint a, DPoint b)
{
   return a.x * b.x + a.y * b.y;
}

/**
 * @brief Computes the squared Euclidean norm of a DPoint.
 */
static inline double norm2 (DPoint a)
{
   return dot (a, a);
}

/**
 * @brief Checks whether both coordinates of the point are finite.
 */
static inline bool isFinite (const DPoint &p)
{
   return std::isfinite (p.x) && std::isfinite (p.y);
}

// ============================================================================
//  SVG affine transformations (translate / scale / rotate / skew / matrix)
// ============================================================================

/**
 * @brief Represents a 2D affine transformation matrix.
 *
 * Stored in the form:
 * ```
 * [ a c e ]
 * [ b d f ]
 * [ 0 0 1 ]
 * ```
 */
struct Affine {
   double a = 1, b = 0, c = 0, d = 1, e = 0, f = 0; ///< Identity by default
};

/**
 * @brief Composes two affine transformations (M * N).
 *
 * Applies N first, then M.
 * @param M Left-hand (outer) transform.
 * @param N Right-hand (inner) transform.
 * @return Combined transform.
 */
static inline Affine mul (const Affine &M, const Affine &N)
{
   Affine R;
   R.a = M.a * N.a + M.c * N.b;
   R.b = M.b * N.a + M.d * N.b;
   R.c = M.a * N.c + M.c * N.d;
   R.d = M.b * N.c + M.d * N.d;
   R.e = M.a * N.e + M.c * N.f + M.e;
   R.f = M.b * N.e + M.d * N.f + M.f;

   return R;
}

/**
 * @brief Applies an affine transform to a single 2D point.
 * @param M Affine transformation matrix.
 * @param p Input point.
 * @return Transformed point.
 */
static inline DPoint apply (const Affine &M, DPoint p)
{
   return {M.a * p.x + M.c * p.y + M.e, M.b * p.x + M.d * p.y + M.f};
}

/**
 * @brief Parses a numeric argument list in parentheses (e.g. "matrix(...)").
 * @param[in,out] it Iterator within the string.
 * @param end End of the buffer.
 * @param[out] out Parsed numbers.
 * @return True if at least one number was parsed.
 */
static bool parseNumbersList (const char *&it, const char *end, std::vector<double> &out)
{
   while (it < end && *it != '(') {
      ++it;
   }
   if (it >= end) {
      return false;
   }
   ++it; // skip '('

   while (it < end && *it != ')') {
      // skip whitespace and commas
      while (it < end && (std::isspace ((unsigned char)*it) || *it == ',')) {
         ++it;
      }
      if (it >= end || *it == ')') {
         break;
      }

      const char *start = it;
      if (*it == '+' || *it == '-') {
         ++it;
      }
      bool has_digits = false;

      // digits before/after decimal
      while (it < end && std::isdigit ((unsigned char)*it)) {
         ++it;
         has_digits = true;
      }
      if (it < end && *it == '.') {
         ++it;
         while (it < end && std::isdigit ((unsigned char)*it)) {
            ++it;
            has_digits = true;
         }
      }

      // optional exponent
      if (it < end && (*it == 'e' || *it == 'E')) {
         const char *epos = it++;
         if (it < end && (*it == '+' || *it == '-')) {
            ++it;
         }
         bool exp_digits = false;
         while (it < end && std::isdigit ((unsigned char)*it)) {
            ++it;
            exp_digits = true;
         }
         if (!exp_digits) {
            it = epos;
         }
      }
      if (!has_digits) {
         break;
      }

      out.push_back (std::strtod (start, nullptr));
      while (it < end && (std::isspace ((unsigned char)*it) || *it == ',')) {
         ++it;
      }
   }

   if (it < end && *it == ')') {
      ++it;
   }

   return !out.empty ();
}

/**
 * @brief Parses an SVG "transform" attribute string into an affine matrix.
 *
 * Supported operations:
 *  - translate(tx [, ty])
 *  - scale(sx [, sy])
 *  - rotate(angle [, cx, cy])
 *  - skewX(angle)
 *  - skewY(angle)
 *  - matrix(a,b,c,d,e,f)
 *
 * @param s Raw transform string.
 * @return Combined affine transformation.
 */
static Affine parseTransformString (const std::string &s)
{
   const char *it = s.c_str ();
   const char *end = it + s.size ();
   Affine M; // identity

   while (it < end) {
      while (it < end && (std::isspace ((unsigned char)*it) || *it == ',')) {
         ++it;
      }
      if (it >= end) {
         break;
      }

      // Extract function name (translate/scale/etc.)
      const char *wstart = it;
      while (it < end && std::isalpha ((unsigned char)*it)) {
         ++it;
      }
      std::string fn (wstart, it);

      std::vector<double> nums;
      parseNumbersList (it, end, nums);
      Affine T; // current transform (starts as identity)

      if (fn == "translate") {
         double tx = nums.size () > 0 ? nums[0] : 0.0;
         double ty = nums.size () > 1 ? nums[1] : 0.0;
         T.e = tx;
         T.f = ty;
      } else if (fn == "scale") {
         double sx = nums.size () > 0 ? nums[0] : 1.0;
         double sy = nums.size () > 1 ? nums[1] : sx;
         T.a = sx;
         T.d = sy;
      } else if (fn == "rotate") {
         double ang = nums.size () > 0 ? nums[0] : 0.0;
         double rad = ang * M_PI / 180.0;
         double cs = std::cos (rad), sn = std::sin (rad);
         Affine R {cs, sn, -sn, cs, 0, 0};
         if (nums.size () >= 3) {
            // rotation about arbitrary center (cx,cy)
            double cx = nums[1], cy = nums[2];
            Affine T1 {1, 0, 0, 1, cx, cy}, T2 {1, 0, 0, 1, -cx, -cy};
            T = mul (mul (T1, R), T2);
         } else {
            T = R;
         }
      } else if (fn == "skewX") {
         double ang = nums.size () > 0 ? nums[0] : 0.0;
         T.c = std::tan (ang * M_PI / 180.0);
      } else if (fn == "skewY") {
         double ang = nums.size () > 0 ? nums[0] : 0.0;
         T.b = std::tan (ang * M_PI / 180.0);
      } else if (fn == "matrix" && nums.size () >= 6) {
         T.a = nums[0];
         T.b = nums[1];
         T.c = nums[2];
         T.d = nums[3];
         T.e = nums[4];
         T.f = nums[5];
      }

      // SVG concatenates transforms left→right
      M = mul (M, T);
   }

   return M;
}

/**
 * @brief Computes the cumulative transform by traversing up the XML node hierarchy.
 * @param node Starting node.
 * @return Combined affine transform from all ancestors (root → node).
 */
static Affine accumulateNodeTransform (pugi::xml_node node)
{
   std::vector<Affine> chain;
   for (pugi::xml_node n = node; n; n = n.parent ()) {
      if (auto tr = n.attribute ("transform"); tr && *tr.value ()) {
         chain.push_back (parseTransformString (tr.value ()));
      }
   }

   Affine M;
   for (auto it = chain.rbegin (); it != chain.rend (); ++it) {
      M = mul (M, *it);
   }

   return M;
}

/**
 * @brief Applies a transform to all points in a polyline, filtering invalid results.
 * @param poly Polyline (modified in place).
 * @param M Affine transformation matrix.
 */
static void applyTransformToPolyline (std::vector<DPoint> &poly, const Affine &M)
{
   std::vector<DPoint> out;
   out.reserve (poly.size ());
   for (auto &p : poly) {
      DPoint q = apply (M, p);
      if (isFinite (q)) {
         out.push_back (q);
      }
   }
   poly.swap (out);
}

// ============================================================================
//  Bézier curve flattening (adaptive subdivision based on flatness criterion)
// ============================================================================

/**
 * @brief Recursively flattens a quadratic Bézier curve into line segments.
 *
 * Stops subdividing when deviation from the chord line is below tol².
 * @param p0 Start point.
 * @param p1 Control point.
 * @param p2 End point.
 * @param tol2 Squared flatness tolerance.
 * @param[out] out Output polyline (append mode).
 * @param depth Recursion depth (used to limit subdivisions).
 */
static void flattenQuadratic (DPoint p0, DPoint p1, DPoint p2, double tol2, std::vector<DPoint> &out, int depth = 0)
{
   if (depth > Config::MAX_RECURSION_DEPTH) {
      out.push_back (p2);
      return;
   }

   // Compute squared distance from control point to baseline (p0–p2)
   auto v = sub (p2, p0);
   double L2 = norm2 (v);
   double d2 = 0.0;
   if (L2 > 0) {
      double t = ((p1.x - p0.x) * v.x + (p1.y - p0.y) * v.y) / L2;
      DPoint proj {p0.x + t * v.x, p0.y + t * v.y};
      d2 = norm2 (sub (p1, proj));
   }

   if (d2 <= tol2) {
      out.push_back (p2);
      return;
   }

   // Subdivide using de Casteljau algorithm
   DPoint p01 {(p0.x + p1.x) * 0.5, (p0.y + p1.y) * 0.5};
   DPoint p12 {(p1.x + p2.x) * 0.5, (p1.y + p2.y) * 0.5};
   DPoint p012 {(p01.x + p12.x) * 0.5, (p01.y + p12.y) * 0.5};
   flattenQuadratic (p0, p01, p012, tol2, out, depth + 1);
   flattenQuadratic (p012, p12, p2, tol2, out, depth + 1);
}

/**
 * @brief Recursively flattens a cubic Bézier curve into line segments.
 *
 * Stops when control points deviate less than tol² from the baseline.
 * @param p0 Start point.
 * @param p1 First control point.
 * @param p2 Second control point.
 * @param p3 End point.
 * @param tol2 Squared tolerance.
 * @param[out] out Output polyline (append mode).
 * @param depth Recursion depth counter.
 */
static void flattenCubic (DPoint p0, DPoint p1, DPoint p2, DPoint p3, double tol2, std::vector<DPoint> &out, int depth = 0)
{
   if (depth > Config::MAX_RECURSION_DEPTH) {
      out.push_back (p3);
      return;
   }

   // Compute max distance of control points (p1,p2) to the baseline (p0–p3)
   auto v = sub (p3, p0);
   double L2 = norm2 (v);
   auto dist2_seg = [&] (DPoint c) {
      if (L2 == 0) {
         return norm2 (sub (c, p0));
      }
      double t = ((c.x - p0.x) * v.x + (c.y - p0.y) * v.y) / L2;
      DPoint proj {p0.x + t * v.x, p0.y + t * v.y};
      return norm2 (sub (c, proj));
   };
   double d2 = std::max (dist2_seg (p1), dist2_seg (p2));

   if (d2 <= tol2) {
      out.push_back (p3);
      return;
   }

   // Subdivide cubic via de Casteljau
   DPoint p01 {(p0.x + p1.x) * 0.5, (p0.y + p1.y) * 0.5};
   DPoint p12 {(p1.x + p2.x) * 0.5, (p1.y + p2.y) * 0.5};
   DPoint p23 {(p2.x + p3.x) * 0.5, (p2.y + p3.y) * 0.5};
   DPoint p012 {(p01.x + p12.x) * 0.5, (p01.y + p12.y) * 0.5};
   DPoint p123 {(p12.x + p23.x) * 0.5, (p12.y + p23.y) * 0.5};
   DPoint p0123 {(p012.x + p123.x) * 0.5, (p012.y + p123.y) * 0.5};
   flattenCubic (p0, p01, p012, p0123, tol2, out, depth + 1);
   flattenCubic (p0123, p123, p23, p3, tol2, out, depth + 1);
}

// ============================================================================
//  SVG arc flattening ("A" command): convert elliptical arcs into line segments
//  Based on SVG spec section F.6.5 (implementation simplified).
// ============================================================================

/**
 * @brief Approximates an SVG elliptical arc segment ("A" command) with line segments.
 *
 * Converts an elliptical arc into straight segments using angular subdivision.
 * Based on the algorithm from the SVG specification (section F.6.5).
 *
 * @param p0 Start point of the arc.
 * @param rx X radius of the ellipse.
 * @param ry Y radius of the ellipse.
 * @param xAxisRotDeg Rotation of the ellipse’s x-axis in degrees.
 * @param largeArc True if the arc is the large one between the two points.
 * @param sweep True for positive-angle (clockwise) sweep.
 * @param p2 End point of the arc.
 * @param[out] out Output polyline points (append mode).
 */
static void flattenArc (DPoint p0,
                        double rx,
                        double ry,
                        double xAxisRotDeg,
                        bool largeArc,
                        bool sweep,
                        DPoint p2,
                        std::vector<DPoint> &out)
{
   // Handle degenerate arcs
   if (rx == 0 || ry == 0) {
      out.push_back (p2);
      return;
   }

   rx = std::fabs (rx);
   ry = std::fabs (ry);

   double phi = xAxisRotDeg * M_PI / 180.0;
   double cosf = std::cos (phi), sinf = std::sin (phi);

   // Transform into ellipse coordinate system
   double x1p = cosf * (p0.x - p2.x) / 2.0 + sinf * (p0.y - p2.y) / 2.0;
   double y1p = -sinf * (p0.x - p2.x) / 2.0 + cosf * (p0.y - p2.y) / 2.0;

   // Scale radii if too small according to spec
   double lam = (x1p * x1p) / (rx * rx) + (y1p * y1p) / (ry * ry);
   if (lam > 1.0) {
      double s = std::sqrt (lam);
      if (std::isfinite (s) && s > 0) {
         rx *= s;
         ry *= s;
      }
   }

   // Compute ellipse center in transformed coordinates
   double num = rx * rx * ry * ry - rx * rx * y1p * y1p - ry * ry * x1p * x1p;
   double den = rx * rx * y1p * y1p + ry * ry * x1p * x1p;
   double coef = (den == 0.0 || num < 0.0) ? 0.0 : std::sqrt (num / den);
   if (largeArc == sweep) {
      coef = -coef;
   }

   double cxp = coef * (rx * y1p) / ry;
   double cyp = coef * (-ry * x1p) / rx;

   // Convert ellipse center back to original coordinate system
   double cx = cosf * cxp - sinf * cyp + (p0.x + p2.x) / 2.0;
   double cy = sinf * cxp + cosf * cyp + (p0.y + p2.y) / 2.0;

   // Compute start and delta angles
   auto vec = [&] (double x, double y) {
      return DPoint {x, y};
   };
   auto v1 = vec ((x1p - cxp) / rx, (y1p - cyp) / ry);
   auto v2 = vec ((-x1p - cxp) / rx, (-y1p - cyp) / ry);
   auto ang = [] (DPoint v) {
      return std::atan2 (v.y, v.x);
   };

   double th1 = ang (v1);
   double dth = ang (v2) - ang (v1);

   if (!sweep && dth > 0) {
      dth -= 2.0 * M_PI;
   } else if (sweep && dth < 0) {
      dth += 2.0 * M_PI;
   }

   if (!std::isfinite (dth) || std::fabs (dth) < 1e-12) {
      out.push_back (p2);
      return;
   }

   // Subdivide arc by angular steps
   double maxSeg = Config::MAX_ARC_SEG_DEG * M_PI / 180.0;
   if (maxSeg <= 0.0 || !std::isfinite (maxSeg)) {
      maxSeg = 10.0 * M_PI / 180.0;
   }

   int segs = (int)std::ceil (std::fabs (dth) / maxSeg);
   segs = std::clamp (segs, 1, 4096);

   for (int i = 1; i <= segs; ++i) {
      double t = th1 + dth * (double (i) / double (segs));
      double ct = std::cos (t), st = std::sin (t);
      double x = cx + rx * (ct * cosf - st * sinf);
      double y = cy + ry * (ct * sinf + st * cosf);
      if (std::isfinite (x) && std::isfinite (y)) {
         out.push_back ({x, y});
      }
   }
}

// ============================================================================
//  Polyline construction and conversion helpers
// ============================================================================

/**
 * @brief Appends a point to a polyline if it is distinct from the last one.
 * @param poly Target polyline.
 * @param p Candidate point.
 */
static void pushIfDifferent (std::vector<DPoint> &poly, DPoint p)
{
   if (!isFinite (p)) {
      return;
   }
   if (poly.empty () || std::hypot (poly.back ().x - p.x, poly.back ().y - p.y) > 0.0) {
      poly.push_back (p);
   }
}

/**
 * @brief Converts a floating-point polyline to integer scaled coordinates.
 *
 * @param dpoly Input polyline in user units.
 * @return Polyline with integer coordinates scaled by Config::SCALE.
 */
static std::vector<Point> toScaledIntPolyline (const std::vector<DPoint> &dpoly)
{
   std::vector<Point> out;
   out.reserve (dpoly.size ());

   for (auto &p : dpoly) {
      out.push_back ({toIntScaled (p.x), toIntScaled (p.y)});
   }

   return out;
}

// ============================================================================
//  Polyline simplification / cleaning (remove near-duplicates and colinears)
// ============================================================================

/**
 * @brief Simplifies a polyline by removing redundant and degenerate points.
 *
 * Steps performed:
 *  1. Removes NaN/Inf points.
 *  2. Removes consecutive near-duplicates.
 *  3. Removes nearly colinear triples.
 *  4. Ensures closure if start and end are almost coincident.
 *
 * @param pts Polyline in user units (modified in place).
 */
static void simplifyPolyline (std::vector<DPoint> &pts)
{
   // Step 0: remove NaN/Inf
   {
      std::vector<DPoint> filtered;
      filtered.reserve (pts.size ());
      for (auto &p : pts) {
         if (isFinite (p)) {
            filtered.push_back (p);
         }
      }
      pts.swap (filtered);
   }
   if (pts.size () < 3) {
      return;
   }

   std::vector<DPoint> out;
   out.reserve (pts.size ());
   out.push_back (pts.front ());

   // Step 1: remove consecutive points that are too close
   for (size_t i = 1; i < pts.size (); ++i) {
      if (std::hypot (pts[i].x - out.back ().x, pts[i].y - out.back ().y) >= Config::CURVE_TOLERANCE_USER) {
         out.push_back (pts[i]);
      }
   }

   // Step 2: remove nearly colinear triples
   std::vector<DPoint> finalPts;
   finalPts.reserve (out.size ());
   finalPts.push_back (out.front ());
   for (size_t i = 1; i + 1 < out.size (); ++i) {
      DPoint a = finalPts.back (), b = out[i], c = out[i + 1];
      double cross = std::fabs ((b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x));
      double base = std::hypot (c.x - a.x, c.y - a.y);
      if (base < Config::CURVE_TOLERANCE_USER || cross / base < Config::CURVE_TOLERANCE_USER) {
         continue;
      }
      finalPts.push_back (b);
   }
   finalPts.push_back (out.back ());

   // Step 3: ensure closure if start and end are almost identical
   if (std::hypot (finalPts.front ().x - finalPts.back ().x, finalPts.front ().y - finalPts.back ().y) <
       Config::CURVE_TOLERANCE_USER) {
      finalPts.back () = finalPts.front ();
   }

   pts.swap (finalPts);
}

/**
 * @brief Ensures that a polyline is explicitly closed.
 * @param poly Polyline (modified in place).
 */
static void ensureClosed (std::vector<DPoint> &poly)
{
   if (poly.size () < 2) {
      return;
   }

   double dist = std::hypot (poly.front ().x - poly.back ().x, poly.front ().y - poly.back ().y);

   if (dist < Config::CURVE_TOLERANCE_USER) {
      poly.back () = poly.front ();
   } else {
      poly.push_back (poly.front ());
   }
}

// ============================================================================
//  Parsing of <polygon> and <polyline> SVG elements
// ============================================================================

/**
 * @brief Parses a `points` attribute (x,y pairs) into a list of double points.
 *
 * Accepts comma or whitespace separators and supports signs and decimals.
 * Invalid (non-finite) points are skipped.
 *
 * @param sv Source string view containing the points attribute.
 * @param[out] out Output vector of parsed points (append mode).
 * @return true if at least one point was parsed; false otherwise.
 */
static bool parsePointsAttr (std::string_view sv, std::vector<DPoint> &out)
{
   const char *it = sv.data ();
   const char *end = sv.data () + sv.size ();
   double x, y;
   bool any = false;
   out.reserve (64);

   while (parseNumber (it, end, x)) {
      if (!parseNumber (it, end, y)) {
         return false;
      }
      DPoint p {x, y};
      if (!isFinite (p)) {
         continue;
      }
      out.push_back (p);
      any = true;
   }

   return any;
}

// ============================================================================
//  SVG <path> data parser and executor
//  Converts SVG path strings into lists of polylines in user units.
// ============================================================================

/**
 * @brief Maintains current state while parsing/executing SVG path commands.
 */
struct PathState {
   DPoint cur {0, 0}; ///< Current point
   DPoint start {0, 0}; ///< Start of current subpath (for Z/close)
   DPoint prevCtrl {0, 0}; ///< Previous control point (for S/T reflection)
   bool hasPrevCtrl {false}; ///< Whether previous control exists
};

// --- Basic path operations ---

/**
 * @brief Handles MoveTo (M/m) operation.
 * @param st Path state (updated).
 * @param poly Current polyline (append mode).
 * @param p Target point.
 * @param newSubpath True if starting a new subpath.
 */
static void pathMoveTo (PathState &st, std::vector<DPoint> &poly, DPoint p, bool newSubpath)
{
   if (newSubpath && !poly.empty ()) {
      // Implicit closure will be handled when needed
   }
   st.cur = st.start = p;
   st.hasPrevCtrl = false;
   pushIfDifferent (poly, p);
}

/**
 * @brief Handles LineTo (L/H/V) operation.
 * @param st Path state (updated).
 * @param poly Current polyline (append mode).
 * @param p Target point.
 */
static void pathLineTo (PathState &st, std::vector<DPoint> &poly, DPoint p)
{
   st.cur = p;
   st.hasPrevCtrl = false;
   pushIfDifferent (poly, p);
}

/**
 * @brief Handles Quadratic Bézier (Q/T) operation; flattens into segments.
 * @param st Path state (updated).
 * @param poly Current polyline (append mode).
 * @param c1 Control point.
 * @param p2 End point.
 */
static void pathQuadTo (PathState &st, std::vector<DPoint> &poly, DPoint c1, DPoint p2)
{
   std::vector<DPoint> seg;
   seg.reserve (16);
   flattenQuadratic (st.cur, c1, p2, Config::CURVE_TOLERANCE_USER_SQUARED, seg);
   for (auto &q : seg) {
      pushIfDifferent (poly, q);
   }
   st.cur = p2;
   st.prevCtrl = c1;
   st.hasPrevCtrl = true;
}

/**
 * @brief Handles Cubic Bézier (C/S) operation; flattens into segments.
 * @param st Path state (updated).
 * @param poly Current polyline (append mode).
 * @param c1 First control point.
 * @param c2 Second control point.
 * @param p3 End point.
 */
static void pathCubicTo (PathState &st, std::vector<DPoint> &poly, DPoint c1, DPoint c2, DPoint p3)
{
   std::vector<DPoint> seg;
   seg.reserve (24);
   flattenCubic (st.cur, c1, c2, p3, Config::CURVE_TOLERANCE_USER_SQUARED, seg);
   for (auto &q : seg) {
      pushIfDifferent (poly, q);
   }
   st.cur = p3;
   st.prevCtrl = c2;
   st.hasPrevCtrl = true;
}

/**
 * @brief Handles Elliptical Arc (A) operation; flattens into segments.
 * @param st Path state (updated).
 * @param poly Current polyline (append mode).
 * @param rx X radius.
 * @param ry Y radius.
 * @param xrot Ellipse x-axis rotation (degrees).
 * @param largeArc Large-arc flag.
 * @param sweep Sweep flag.
 * @param p End point.
 */
static void pathArcTo (PathState &st, std::vector<DPoint> &poly, double rx, double ry, double xrot, bool largeArc, bool sweep, DPoint p)
{
   std::vector<DPoint> seg;
   seg.reserve (24);
   flattenArc (st.cur, rx, ry, xrot, largeArc, sweep, p, seg);
   for (auto &q : seg) {
      pushIfDifferent (poly, q);
   }
   st.cur = p;
   st.hasPrevCtrl = false;
}

/**
 * @brief Handles ClosePath (Z/z) operation.
 * @param st Path state (updated).
 * @param poly Current polyline (append mode).
 */
static void pathClose (PathState &st, std::vector<DPoint> &poly)
{
   if (!poly.empty ()) {
      pushIfDifferent (poly, st.start);
   }
   st.cur = st.start;
   st.hasPrevCtrl = false;
}

/**
 * @brief Parses an SVG path data string into multiple polylines.
 *
 * Implements the SVG path grammar, including MoveTo/LineTo/H/V/Q/T/C/S/A/Z
 * with both absolute and relative variants. Implicit command repetition and
 * smooth-curve reflection rules are supported.
 *
 * @param data Pointer to the start of the path data.
 * @param len Length of the path data in bytes.
 * @return Vector of polylines (each subpath becomes one polyline).
 */
static std::vector<std::vector<DPoint>> parsePathData (const char *data, size_t len)
{
   const char *it = data;
   const char *end = data + len;
   std::vector<std::vector<DPoint>> polys;
   std::vector<DPoint> curPoly;
   curPoly.reserve (256);
   PathState st;

   auto flushNewSubpath = [&] () {
      if (!curPoly.empty ()) {
         polys.push_back (curPoly);
         curPoly.clear ();
      }
   };

   char cmd = 0;
   char prevCmd = 0;
   const char *lastImplicit = nullptr;

   // Reads next command letter, or reuses the previous one if omitted
   auto readCmd = [&] () -> bool {
      while (it < end && (std::isspace ((unsigned char)*it) || *it == ',')) {
         ++it;
      }
      if (it >= end) {
         return false;
      }

      if (std::isalpha ((unsigned char)*it)) {
         cmd = *it++;
         return true;
      }

      // Implicit command repetition
      if (prevCmd != 0) {
         // Twice at the same place: what follows is neither a command nor a number (damaged
         // data). Stop here rather than loop for ever.
         if (it == lastImplicit) {
            return false;
         }
         lastImplicit = it;
         const char *probe = it;
         double dummy;
         if (!parseNumber (probe, end, dummy)) {
            return false;
         }
         cmd = prevCmd;
         // Implicit moveto becomes lineto
         if (cmd == 'M') {
            cmd = 'L';
         } else if (cmd == 'm') {
            cmd = 'l';
         }
         return true;
      }
      return false;
   };

   // === Command processing loop ===
   while (true) {
      if (!readCmd ()) {
         break;
      }
      bool abs = std::isupper ((unsigned char)cmd);
      char C = (char)std::toupper ((unsigned char)cmd);
      prevCmd = cmd;

      // -------------------------------------------------------------
      // M / m — MoveTo
      // -------------------------------------------------------------
      if (C == 'M') {
         double v[2];
         if (!parseNumbers (it, end, 2, v)) {
            break;
         }
         DPoint p = abs ? dpt (v[0], v[1]) : add (st.cur, dpt (v[0], v[1]));
         flushNewSubpath ();
         curPoly.clear ();
         pathMoveTo (st, curPoly, p, true);

         // Subsequent coordinate pairs after M are treated as L commands
         while (true) {
            const char *save = it;
            while (save < end && (std::isspace ((unsigned char)*save) || *save == ',')) {
               ++save;
            }
            if (save >= end || std::isalpha ((unsigned char)*save)) {
               break;
            }
            double w[2];
            if (!parseNumbers (it, end, 2, w)) {
               it = save;
               break;
            }
            DPoint p2 = abs ? dpt (w[0], w[1]) : add (st.cur, dpt (w[0], w[1]));
            pathLineTo (st, curPoly, p2);
         }

         // -------------------------------------------------------------
         // L / l — LineTo (absolute or relative)
         // -------------------------------------------------------------
      } else if (C == 'L') {
         while (true) {
            const char *save = it;
            while (save < end && (std::isspace ((unsigned char)*save) || *save == ',')) {
               ++save;
            }
            if (save >= end || std::isalpha ((unsigned char)*save)) {
               break;
            }
            double v[2];
            if (!parseNumbers (it, end, 2, v)) {
               it = save;
               break;
            }
            DPoint p = abs ? dpt (v[0], v[1]) : add (st.cur, dpt (v[0], v[1]));
            pathLineTo (st, curPoly, p);
         }

         // -------------------------------------------------------------
         // H / h — Horizontal line
         // -------------------------------------------------------------
      } else if (C == 'H') {
         while (true) {
            const char *save = it;
            while (save < end && (std::isspace ((unsigned char)*save) || *save == ',')) {
               ++save;
            }
            if (save >= end || std::isalpha ((unsigned char)*save)) {
               break;
            }
            double x;
            if (!parseNumber (it, end, x)) {
               it = save;
               break;
            }
            DPoint p = st.cur;
            p.x = abs ? x : (st.cur.x + x);
            pathLineTo (st, curPoly, p);
         }

         // -------------------------------------------------------------
         // V / v — Vertical line
         // -------------------------------------------------------------
      } else if (C == 'V') {
         while (true) {
            const char *save = it;
            while (save < end && (std::isspace ((unsigned char)*save) || *save == ',')) {
               ++save;
            }
            if (save >= end || std::isalpha ((unsigned char)*save)) {
               break;
            }
            double y;
            if (!parseNumber (it, end, y)) {
               it = save;
               break;
            }
            DPoint p = st.cur;
            p.y = abs ? y : (st.cur.y + y);
            pathLineTo (st, curPoly, p);
         }

         // -------------------------------------------------------------
         // Q / q — Quadratic Bézier
         // -------------------------------------------------------------
      } else if (C == 'Q') {
         while (true) {
            const char *save = it;
            while (save < end && (std::isspace ((unsigned char)*save) || *save == ',')) {
               ++save;
            }
            if (save >= end || std::isalpha ((unsigned char)*save)) {
               break;
            }
            double v[4];
            if (!parseNumbers (it, end, 4, v)) {
               it = save;
               break;
            }
            DPoint c1 = abs ? dpt (v[0], v[1]) : add (st.cur, dpt (v[0], v[1]));
            DPoint p = abs ? dpt (v[2], v[3]) : add (st.cur, dpt (v[2], v[3]));
            pathQuadTo (st, curPoly, c1, p);
         }

         // -------------------------------------------------------------
         // T / t — Smooth quadratic Bézier (reflect previous control)
         // -------------------------------------------------------------
      } else if (C == 'T') {
         while (true) {
            const char *save = it;
            while (save < end && (std::isspace ((unsigned char)*save) || *save == ',')) {
               ++save;
            }
            if (save >= end || std::isalpha ((unsigned char)*save)) {
               break;
            }
            double v[2];
            if (!parseNumbers (it, end, 2, v)) {
               it = save;
               break;
            }

            DPoint c1 = st.cur;
            if (st.hasPrevCtrl && (prevCmd == 'Q' || prevCmd == 'q' || prevCmd == 'T' || prevCmd == 't')) {
               // Reflect previous control around current point
               c1 = add (st.cur, sub (st.cur, st.prevCtrl));
            }
            DPoint p = abs ? dpt (v[0], v[1]) : add (st.cur, dpt (v[0], v[1]));
            pathQuadTo (st, curPoly, c1, p);
         }

         // -------------------------------------------------------------
         // C / c — Cubic Bézier
         // -------------------------------------------------------------
      } else if (C == 'C') {
         while (true) {
            const char *save = it;
            while (save < end && (std::isspace ((unsigned char)*save) || *save == ',')) {
               ++save;
            }
            if (save >= end || std::isalpha ((unsigned char)*save)) {
               break;
            }
            double v[6];
            if (!parseNumbers (it, end, 6, v)) {
               it = save;
               break;
            }
            DPoint c1 = abs ? dpt (v[0], v[1]) : add (st.cur, dpt (v[0], v[1]));
            DPoint c2 = abs ? dpt (v[2], v[3]) : add (st.cur, dpt (v[2], v[3]));
            DPoint p = abs ? dpt (v[4], v[5]) : add (st.cur, dpt (v[4], v[5]));
            pathCubicTo (st, curPoly, c1, c2, p);
         }

         // -------------------------------------------------------------
         // S / s — Smooth cubic Bézier
         // -------------------------------------------------------------
      } else if (C == 'S') {
         while (true) {
            const char *save = it;
            while (save < end && (std::isspace ((unsigned char)*save) || *save == ',')) {
               ++save;
            }
            if (save >= end || std::isalpha ((unsigned char)*save)) {
               break;
            }
            double v[4];
            if (!parseNumbers (it, end, 4, v)) {
               it = save;
               break;
            }
            DPoint c1 = st.cur;
            if (st.hasPrevCtrl && (prevCmd == 'C' || prevCmd == 'c' || prevCmd == 'S' || prevCmd == 's')) {
               // Reflect previous second control point
               c1 = add (st.cur, sub (st.cur, st.prevCtrl));
            }
            DPoint c2 = abs ? dpt (v[0], v[1]) : add (st.cur, dpt (v[0], v[1]));
            DPoint p = abs ? dpt (v[2], v[3]) : add (st.cur, dpt (v[2], v[3]));
            pathCubicTo (st, curPoly, c1, c2, p);
         }

         // -------------------------------------------------------------
         // A / a — Elliptical Arc
         // -------------------------------------------------------------
      } else if (C == 'A') {
         while (true) {
            const char *save = it;
            while (save < end && (std::isspace ((unsigned char)*save) || *save == ',')) {
               ++save;
            }
            if (save >= end || std::isalpha ((unsigned char)*save)) {
               break;
            }
            double v[7];
            if (!parseNumbers (it, end, 7, v)) {
               it = save;
               break;
            }
            double rx = v[0], ry = v[1], xrot = v[2];
            bool laf = (v[3] != 0.0), sw = (v[4] != 0.0);
            DPoint p = abs ? dpt (v[5], v[6]) : add (st.cur, dpt (v[5], v[6]));
            pathArcTo (st, curPoly, rx, ry, xrot, laf, sw, p);
         }

         // -------------------------------------------------------------
         // Z / z — Close path
         // -------------------------------------------------------------
      } else if (C == 'Z') {
         pathClose (st, curPoly);
         flushNewSubpath ();

         // -------------------------------------------------------------
         // Unsupported or unknown command → skip until next letter
         // -------------------------------------------------------------
      } else {
         while (it < end && !std::isalpha ((unsigned char)*it)) {
            ++it;
         }
      }
   }

   if (!curPoly.empty ()) {
      polys.push_back (std::move (curPoly));
   }

   return polys;
}

// ============================================================================
//  Building Parts from SVG nodes (polylines → polygons → Parts)
// ============================================================================

/**
 * @brief Wraps a closed polyline (user units) into a normalized Part.
 *
 * - Scales points to fixed-point integer grid (Config::SCALE).
 * - Normalizes orientation and removes degeneracies via Geometry::normalize().
 * - Uses the provided id (typically taken from the SVG node).
 *
 * @param poly Closed polyline in user-space units.
 * @param id Stable identifier for the part.
 * @return Part with normalized polygon geometry and copies = 1.
 */
static Part makePartFromPolyline (const std::vector<DPoint> &poly, std::string id)
{
   Part part;
   Polygon polygon;

   part.id = std::move (id);
   polygon.outer = toScaledIntPolyline (poly);

   Geometry::normalize (polygon);
   part.shape = std::move (polygon);
   part.copies = 1;

   return part;
}

/**
 * @brief Parses <polygon> and <polyline> elements into Parts.
 *
 * - <polygon> is closed by definition; still simplified and closed explicitly.
 * - <polyline> becomes a Part only if nearly closed within tolerance.
 * - Applies accumulated transforms from the element and its ancestors.
 *
 * @param root XML node to search under (document root).
 * @return List of produced Parts.
 */
static std::vector<Part> parsePolygons (const pugi::xml_node &root)
{
   std::vector<Part> parts;

   // --- <polygon> ---
   for (auto n : root.select_nodes (".//polygon")) {
      auto node = n.node ();
      std::string pts = node.attribute ("points").as_string ("");
      trim (pts);
      if (pts.empty ()) {
         continue;
      }

      std::vector<DPoint> poly;
      if (!parsePointsAttr (pts, poly)) {
         continue;
      }

      // Clean, close, transform, and emit
      simplifyPolyline (poly);
      ensureClosed (poly);
      auto M = accumulateNodeTransform (node);
      applyTransformToPolyline (poly, M);

      parts.push_back (makePartFromPolyline (poly, node.attribute ("id").as_string ("")));
   }

   // --- <polyline> ---
   for (auto n : root.select_nodes (".//polyline")) {
      auto node = n.node ();
      std::string pts = node.attribute ("points").as_string ("");
      trim (pts);
      if (pts.empty ()) {
         continue;
      }

      std::vector<DPoint> poly;
      if (!parsePointsAttr (pts, poly)) {
         continue;
      }

      // Clean and transform
      simplifyPolyline (poly);
      auto M = accumulateNodeTransform (node);
      applyTransformToPolyline (poly, M);

      // Only accept as a part if effectively closed
      if (!poly.empty () && std::hypot (poly.front ().x - poly.back ().x, poly.front ().y - poly.back ().y) <
                                  Config::CURVE_TOLERANCE_USER) {
         ensureClosed (poly);
         parts.push_back (makePartFromPolyline (poly, node.attribute ("id").as_string ("")));
      }
   }

   return parts;
}

/**
 * @brief Parses <path> elements into Parts, respecting fill-rule.
 *
 * Steps:
 * - Flattens each subpath to a polyline in user units.
 * - Applies transforms and tolerance-based cleanup.
 * - Converts to integer polygons and groups by fill-rule (nonzero/evenodd).
 *
 * @param root XML node to search under (document root).
 * @return List of produced Parts.
 */
static std::vector<Part> parsePaths (const pugi::xml_node &root)
{
   std::vector<Part> parts;

   for (auto n : root.select_nodes (".//path")) {
      auto node = n.node ();
      std::string d = node.attribute ("d").as_string ("");
      trim (d);
      if (d.empty ()) {
         continue;
      }

      // Parse and flatten all subpaths
      auto polys = parsePathData (d.data (), d.size ());

      // Apply cumulative transform
      auto M = accumulateNodeTransform (node);
      for (auto &poly : polys) {
         applyTransformToPolyline (poly, M);
      }
      if (polys.empty ()) {
         continue;
      }

      std::string fillRule = node.attribute ("fill-rule").as_string ("nonzero");
      bool evenodd = (fillRule == "evenodd");

      // Convert each valid closed subpath to an integer polygon
      std::vector<Polygon> raw;
      for (auto &poly : polys) {
         simplifyPolyline (poly);
         bool closedEnough = poly.size () >= 3 &&
                             std::hypot (poly.front ().x - poly.back ().x, poly.front ().y - poly.back ().y) <
                                   Config::CURVE_TOLERANCE_USER;

         if (!closedEnough) {
            continue;
         }

         Polygon p;
         p.outer.reserve (poly.size ());
         for (auto &q : poly) {
            p.outer.push_back ({toIntScaled (q.x), toIntScaled (q.y)});
         }
         Geometry::normalize (p);
         raw.push_back (std::move (p));
      }
      if (raw.empty ()) {
         continue;
      }

      // If there's only one contour or fill-rule was not explicitly set,
      // emit each polygon as an independent Part.
      if (raw.size () == 1 || node.attribute ("fill-rule").empty ()) {
         for (auto &r : raw) {
            Part part;
            part.id = node.attribute ("id").as_string ("");
            part.shape = std::move (r);
            part.copies = 1;
            parts.push_back (std::move (part));
         }
         continue;
      }

      // Group subpaths into polygons with holes according to fill-rule.
      std::vector<bool> used (raw.size (), false);

      if (!evenodd) {
         // --- Nonzero: treat outers and holes by containment ---
         for (size_t i = 0; i < raw.size (); ++i) {
            if (used[i]) {
               continue;
            }

            // Is raw[i] inside another polygon? Then it's likely a hole candidate.
            bool isHole = false;
            for (size_t k = 0; k < raw.size (); ++k) {
               if (i == k) {
                  continue;
               }
               if (Geometry::contains (raw[k], raw[i].outer.front ())) {
                  isHole = true;
                  break;
               }
            }
            if (isHole) {
               continue; // skip; it will be handled by its container
            }

            // Merge holes contained in this outer
            Polygon merged = raw[i];
            used[i] = true;

            for (size_t j = 0; j < raw.size (); ++j) {
               if (i == j || used[j]) {
                  continue;
               }

               // If j is strictly inside i, it forms a hole
               if (Geometry::contains (raw[i], raw[j].outer.front ())) {
                  used[j] = true;

                  // Holes must be CW; normalize if necessary
                  if (Geometry::signedAreaAsDouble (raw[j].outer) > 0) {
                     std::reverse (raw[j].outer.begin (), raw[j].outer.end ());
                  }

                  merged.holes.push_back (raw[j].outer);
               }
            }

            // Ensure outer is CCW
            if (Geometry::signedAreaAsDouble (merged.outer) < 0) {
               std::reverse (merged.outer.begin (), merged.outer.end ());
            }

            Part part;
            part.id = node.attribute ("id").as_string ("");
            part.shape = std::move (merged);
            part.copies = 1;
            parts.push_back (std::move (part));
         }

      } else {
         // --- Even-odd: alternate by nesting depth ---
         std::vector<size_t> idx (raw.size ());
         std::iota (idx.begin (), idx.end (), 0);

         // Sort by absolute area (outermost first)
         std::sort (idx.begin (), idx.end (), [&] (size_t a, size_t b) {
            return std::fabs (Geometry::signedAreaAsDouble (raw[a].outer)) >
                   std::fabs (Geometry::signedAreaAsDouble (raw[b].outer));
         });

         for (size_t i = 0; i < idx.size (); ++i) {
            size_t id = idx[i];
            if (used[id]) {
               continue;
            }

            // Count how many polygons strictly contain this one
            int nesting = 0;
            for (size_t j = 0; j < idx.size (); ++j) {
               if (i == j) {
                  continue;
               }
               if (Geometry::contains (raw[idx[j]], raw[id].outer.front ())) {
                  nesting++;
               }
            }

            // Even nesting → exterior boundary
            if (nesting % 2 == 0) {
               Polygon merged = raw[id];
               used[id] = true;

               // Collect children at odd nesting that are inside this exterior
               for (size_t j = 0; j < idx.size (); ++j) {
                  if (i == j || used[idx[j]]) {
                     continue;
                  }

                  int nestChild = 0;
                  for (size_t k = 0; k < idx.size (); ++k) {
                     if (k == j) {
                        continue;
                     }
                     if (Geometry::contains (raw[idx[k]], raw[idx[j]].outer.front ())) {
                        nestChild++;
                     }
                  }

                  if (nestChild % 2 == 1 && // odd → hole
                      Geometry::contains (raw[id], raw[idx[j]].outer.front ())) {
                     merged.holes.push_back (raw[idx[j]].outer);
                     used[idx[j]] = true;
                  }
               }

               Part part;
               part.id = node.attribute ("id").as_string ("");
               part.shape = std::move (merged);
               part.copies = 1;
               parts.push_back (std::move (part));
            }
         }
      }
   }

   return parts;
}

/**
 * @brief Parses <rect> elements into Parts.
 *
 * - Generates axis-aligned rectangles from `x`, `y`, `width`, and `height`.
 * - Ensures closure and applies accumulated transforms from parent nodes.
 * - Keeps backward compatibility with earlier Nestalis versions.
 *
 * @param root Root XML node to search for `<rect>` elements.
 * @return Vector of Parts representing all rectangles found.
 */
static std::vector<Part> parseRects (const pugi::xml_node &root)
{
   std::vector<Part> parts;

   for (auto rr : root.select_nodes (".//rect")) {
      auto n = rr.node ();
      double x = n.attribute ("x").as_double (0.0);
      double y = n.attribute ("y").as_double (0.0);
      double w = n.attribute ("width").as_double (0.0);
      double h = n.attribute ("height").as_double (0.0);

      std::vector<DPoint> poly {{x, y}, {x + w, y}, {x + w, y + h}, {x, y + h}, {x, y}};
      ensureClosed (poly);

      // Apply transform if any
      auto M = accumulateNodeTransform (n);
      applyTransformToPolyline (poly, M);

      parts.push_back (makePartFromPolyline (poly, n.attribute ("id").as_string ("")));
   }

   return parts;
}

/**
 * @brief Parses <circle> elements into Parts.
 *
 * - Approximates each circle as a regular polygon with fixed resolution (`SEG` segments).
 * - Applies accumulated transforms from the element and its ancestors.
 * - Each circle becomes one closed Part.
 *
 * @param root Root XML node to search for `<circle>` elements.
 * @return Vector of Parts representing all circles found.
 */
static std::vector<Part> parseCircles (const pugi::xml_node &root)
{
   std::vector<Part> parts;

   for (auto cc : root.select_nodes (".//circle")) {
      auto n = cc.node ();
      double cx = n.attribute ("cx").as_double (0.0);
      double cy = n.attribute ("cy").as_double (0.0);
      double r = n.attribute ("r").as_double (0.0);
      if (r <= 0.0) {
         continue;
      }

      // Fixed resolution (simple and consistent with <rect>)
      const int SEG = 64;
      std::vector<DPoint> poly;
      poly.reserve (SEG + 1);

      const double twoPi = 2.0 * M_PI;
      for (int i = 0; i < SEG; ++i) {
         double ang = twoPi * i / SEG;
         poly.push_back ({cx + r * std::cos (ang), cy + r * std::sin (ang)});
      }

      // Explicit closure
      poly.push_back (poly.front ());
      ensureClosed (poly);

      // Apply transform if any
      auto M = accumulateNodeTransform (n);
      applyTransformToPolyline (poly, M);

      parts.push_back (makePartFromPolyline (poly, n.attribute ("id").as_string ("")));
   }

   return parts;
}

/**
 * @brief Parses <ellipse> elements into Parts.
 *
 * - Approximates each ellipse as a regular polygon in parameter space (`SEG` segments).
 * - Applies accumulated transforms from the element and its ancestors.
 * - Each ellipse becomes one closed Part.
 *
 * @param root Root XML node to search for `<ellipse>` elements.
 * @return Vector of Parts representing all ellipses found.
 */
static std::vector<Part> parseEllipses (const pugi::xml_node &root)
{
   std::vector<Part> parts;

   for (auto ee : root.select_nodes (".//ellipse")) {
      auto n = ee.node ();
      double cx = n.attribute ("cx").as_double (0.0);
      double cy = n.attribute ("cy").as_double (0.0);
      double rx = n.attribute ("rx").as_double (0.0);
      double ry = n.attribute ("ry").as_double (0.0);
      if (rx <= 0.0 || ry <= 0.0) {
         continue;
      }

      const int SEG = 64;
      std::vector<DPoint> poly;
      poly.reserve (SEG + 1);

      const double twoPi = 2.0 * M_PI;
      for (int i = 0; i < SEG; ++i) {
         double ang = twoPi * i / SEG;
         poly.push_back ({cx + rx * std::cos (ang), cy + ry * std::sin (ang)});
      }
      poly.push_back (poly.front ());
      ensureClosed (poly);

      auto M = accumulateNodeTransform (n);
      applyTransformToPolyline (poly, M);

      parts.push_back (makePartFromPolyline (poly, n.attribute ("id").as_string ("")));
   }

   return parts;
}

/**
 * @brief Parses <line> elements into Parts.
 *
 * - Converts each line (x1,y1)-(x2,y2) into a two-point polyline.
 * - Emits a Part only if the endpoints are effectively coincident (within tolerance).
 * - Applies accumulated transforms and closure rules consistent with `<polyline>`.
 *
 * @param root Root XML node to search for `<line>` elements.
 * @return Vector of Parts representing lines that meet closure criteria.
 */
static std::vector<Part> parseLines (const pugi::xml_node &root)
{
   std::vector<Part> parts;

   for (auto ll : root.select_nodes (".//line")) {
      auto n = ll.node ();
      double x1 = n.attribute ("x1").as_double (0.0);
      double y1 = n.attribute ("y1").as_double (0.0);
      double x2 = n.attribute ("x2").as_double (0.0);
      double y2 = n.attribute ("y2").as_double (0.0);

      std::vector<DPoint> poly {{x1, y1}, {x2, y2}};

      // Apply accumulated transform
      auto M = accumulateNodeTransform (n);
      applyTransformToPolyline (poly, M);

      // Close only if already within geometric tolerance
      if (!poly.empty () && std::fabs (poly.front ().x - poly.back ().x) < Config::CURVE_TOLERANCE_USER &&
          std::fabs (poly.front ().y - poly.back ().y) < Config::CURVE_TOLERANCE_USER) {
         ensureClosed (poly);
         parts.push_back (makePartFromPolyline (poly, n.attribute ("id").as_string ("")));
      }
      // If it is not closed, we ignore it (consistent with how you treat <polyline>).
   }

   return parts;
}

// ============================================================================
//  Public API: SvgParser
// ============================================================================

/**
 * @brief Loads parts from an SVG file on disk.
 * @param filepath Path to the SVG file.
 * @throws std::runtime_error if the SVG cannot be opened or parsed.
 * @return Vector of Parts extracted from the file.
 */
std::vector<Part> SvgParser::loadPartsFromFile (const std::string &filepath)
{
   pugi::xml_document doc;
   pugi::xml_parse_result ok = doc.load_file (filepath.c_str ());
   if (!ok) {
      throw std::runtime_error ("SvgParser: could not open SVG file");
   }
   return parseSvg (doc);
}

/**
 * @brief Loads parts from an in-memory SVG string.
 * @param svgContent UTF-8 SVG content.
 * @throws std::runtime_error if the SVG content is invalid.
 * @return Vector of Parts extracted from the string.
 */
std::vector<Part> SvgParser::loadPartsFromString (const std::string &svgContent)
{
   pugi::xml_document doc;
   pugi::xml_parse_result ok = doc.load_string (svgContent.c_str ());
   if (!ok) {
      throw std::runtime_error ("SvgParser: invalid SVG content");
   }

   return parseSvg (doc);
}

/**
 * @brief Builds a rectangular Bin in user units, scaled to the fixed grid.
 *
 * Compatible with previous versions that expected width/height in user units.
 *
 * @param width_user_units Width in user units.
 * @param height_user_units Height in user units.
 * @return Bin with a CCW-normalized rectangular boundary.
 */
Bin SvgParser::loadBinRect (i64 width_user_units, i64 height_user_units)
{
   Polygon bin;
   bin.outer = {{0, 0},
                {width_user_units * Config::SCALE, 0},
                {width_user_units * Config::SCALE, height_user_units * Config::SCALE},
                {0, height_user_units * Config::SCALE}};
   Geometry::normalize (bin);

   return Bin {"", std::move (bin), 1};
}

/**
 * @brief Central entry point: collects Parts from polygon/polyline/path/rect.
 *
 * - Applies tolerance-aware simplification and accumulated transforms.
 * - Keeps behavior compatible with earlier versions for <rect>.
 *
 * @param doc Parsed XML document.
 * @return Vector of Parts found in the document.
 * @throws std::runtime_error if the document is empty.
 */
std::vector<Part> SvgParser::parseSvg (pugi::xml_document &doc)
{
   auto root = doc.document_element ();
   if (!root) {
      throw std::runtime_error ("SvgParser: empty document");
   }

   std::vector<Part> parts;

   // 1) polygon / polyline
   {
      auto v = parsePolygons (root);
      parts.insert (parts.end (), std::make_move_iterator (v.begin ()), std::make_move_iterator (v.end ()));
   }

   // 2) path (curves, arcs, compound shapes)
   {
      auto v = parsePaths (root);
      parts.insert (parts.end (), std::make_move_iterator (v.begin ()), std::make_move_iterator (v.end ()));
   }

   // 3) rect (legacy compatibility, axis-aligned rectangles)
   {
      auto v = parseRects (root);
      parts.insert (parts.end (), std::make_move_iterator (v.begin ()), std::make_move_iterator (v.end ()));
   }

   // 4) circle (approx as regular polygon)
   {
      auto v = parseCircles (root);
      parts.insert (parts.end (), std::make_move_iterator (v.begin ()), std::make_move_iterator (v.end ()));
   }

   // 5) ellipse (approx as regular polygon in param space)
   {
      auto v = parseEllipses (root);
      parts.insert (parts.end (), std::make_move_iterator (v.begin ()), std::make_move_iterator (v.end ()));
   }

   // 6) line (treated like a 2-point polyline; only emitted if nearly closed after transforms)
   {
      auto v = parseLines (root);
      parts.insert (parts.end (), std::make_move_iterator (v.begin ()), std::make_move_iterator (v.end ()));
   }

   return parts;
}

} // namespace nestalis