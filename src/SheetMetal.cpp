#include "nestalis/SheetMetal.hpp"
#include "nestalis/Config.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace nestalis
{

namespace
{
constexpr double kDeg = M_PI / 180.0;

std::int64_t units (double mm)
{
   return static_cast<std::int64_t> (std::llround (mm * static_cast<double> (Config::SCALE)));
}

double mmOf (std::int64_t v)
{
   return static_cast<double> (v) * Config::invSCALE ();
}

Ring rect (double x0, double y0, double x1, double y1)
{
   return {{units (x0), units (y0)}, {units (x1), units (y0)}, {units (x1), units (y1)}, {units (x0), units (y1)}, {units (x0), units (y0)}};
}

Ring line (double x0, double y0, double x1, double y1)
{
   return {{units (x0), units (y0)}, {units (x1), units (y1)}};
}

using P = std::array<double, 2>;

std::vector<P> ringMm (const Ring &r)
{
   std::vector<P> out;
   for (const Point &p : r) {
      out.push_back ({mmOf (p.x), mmOf (p.y)});
   }
   if (out.size () > 1 && out.front () == out.back ()) {
      out.pop_back ();
   }
   return out;
}

bool inside (const std::vector<P> &ring, const P &p)
{
   bool in = false;
   for (size_t i = 0, j = ring.size () - 1; i < ring.size (); j = i++) {
      if (((ring[i][1] > p[1]) != (ring[j][1] > p[1]))
          && (p[0] < (ring[j][0] - ring[i][0]) * (p[1] - ring[i][1]) / (ring[j][1] - ring[i][1]) + ring[i][0])) {
         in = !in;
      }
   }
   return in;
}
} // namespace

double bendAllowance (double angle, const BendSettings &s)
{
   return std::fabs (angle) * kDeg * (s.radius () + std::clamp (s.kFactor, 0.0, 0.5) * s.thickness);
}

double bendSetback (double angle, const BendSettings &s, bool outside)
{
   const double a = std::min (std::fabs (angle), 179.0);
   return (s.radius () + (outside ? s.thickness : 0.0)) * std::tan (a * kDeg / 2.0);
}

double bendDeduction (double angle, const BendSettings &s, bool outside)
{
   return 2.0 * bendSetback (angle, s, outside) - bendAllowance (angle, s);
}

FlatPattern developProfile (const Profile &profile, const BendSettings &s, const std::string &name)
{
   FlatPattern f;
   const size_t n = profile.legs.size ();
   if (n == 0 || profile.angles.size () + 1 != n || profile.depth <= 0.0 || s.thickness <= 0.0) {
      f.problem = "Give every leg its size, and the angle of each bend";
      return f;
   }
   for (double a : profile.angles) {
      if (std::fabs (a) < 1.0 || std::fabs (a) > 179.0) {
         f.problem = "Each bend must turn between 1° and 179°";
         return f;
      }
   }
   // Straight flat length of each leg: its size less the setbacks of the bends at its ends.
   double x = 0.0;
   std::vector<double> starts;
   for (size_t i = 0; i < n; ++i) {
      double straight = profile.legs[i];
      if (i > 0) {
         straight -= bendSetback (profile.angles[i - 1], s, profile.outside);
      }
      if (i + 1 < n) {
         straight -= bendSetback (profile.angles[i], s, profile.outside);
      }
      if (straight < 0.0) {
         f.problem = "A leg is shorter than its bends take";
         return f;
      }
      f.legSpans.emplace_back (x, x + straight);
      x += straight;
      if (i + 1 < n) {
         const double ba = bendAllowance (profile.angles[i], s);
         f.bendAt.push_back (x + ba / 2.0);
         x += ba;
      }
   }
   f.width = x;
   f.height = profile.depth;
   f.part.id = name;
   f.part.shape.outer = rect (0.0, 0.0, f.width, f.height);
   for (size_t i = 0; i < f.bendAt.size (); ++i) {
      f.part.marks.push_back (line (f.bendAt[i], 0.0, f.bendAt[i], f.height));
      f.part.bendAngles.push_back (profile.angles[i]);
   }
   return f;
}

bool addLegHoles (FlatPattern &f, size_t leg, double diameter, int count, double fromEnds, std::string *why)
{
   auto fail = [why] (const char *text) {
      if (why) {
         *why = text;
      }
      return false;
   };
   if (count <= 0) {
      return true;
   }
   if (leg >= f.legSpans.size () || diameter <= 0.0) {
      return fail ("Choose a leg and the holes' diameter");
   }
   const auto [x0, x1] = f.legSpans[leg];
   if (diameter >= x1 - x0) {
      return fail ("The holes are wider than the flat part of their leg");
   }
   const double depth = f.height;
   if (fromEnds < diameter / 2.0 || depth - 2.0 * fromEnds < (count > 1 ? 0.0 : -1e-9)) {
      return fail ("The holes do not fit along the profile so far from its ends");
   }
   const double step = count > 1 ? (depth - 2.0 * fromEnds) / (count - 1) : 0.0;
   if (count > 1 && step <= diameter) {
      return fail ("The holes overlap: fewer holes, or smaller ones");
   }
   const double cx = (x0 + x1) / 2.0, r = diameter / 2.0;
   const int segments = std::clamp (static_cast<int> (std::ceil (M_PI * diameter / 0.8)), 24, 96);
   for (int k = 0; k < count; ++k) {
      const double cy = count > 1 ? fromEnds + k * step : depth / 2.0;
      Ring hole;
      for (int s = 0; s < segments; ++s) {
         const double a = -2.0 * M_PI * s / segments; // clockwise: a hole
         hole.push_back ({units (cx + r * std::cos (a)), units (cy + r * std::sin (a))});
      }
      hole.push_back (hole.front ());
      f.part.shape.holes.push_back (std::move (hole));
   }
   return true;
}

FlatPattern developTray (double length, double width, double height, double relief, bool outside, const BendSettings &s,
                         const std::string &name)
{
   FlatPattern f;
   const double sb = bendSetback (90.0, s, outside), ba = bendAllowance (90.0, s);
   const double side = height - sb; // flat straight of each side
   const double baseL = length - 2.0 * sb, baseW = width - 2.0 * sb;
   if (side <= 0.0 || baseL <= 0.0 || baseW <= 0.0 || s.thickness <= 0.0) {
      f.problem = "The sides are shorter than their bends take";
      return f;
   }
   const double cut = side + ba + std::max (0.01, relief); // each corner, cut away square
   const double W = baseL + 2.0 * (side + ba), H = baseW + 2.0 * (side + ba);
   f.width = W;
   f.height = H;
   f.part.id = name;
   Ring &o = f.part.shape.outer;
   const P corners[] = {{cut, 0},     {W - cut, 0}, {W - cut, cut},     {W, cut},     {W, H - cut}, {W - cut, H - cut},
                        {W - cut, H}, {cut, H},     {cut, H - cut},     {0, H - cut}, {0, cut},     {cut, cut}};
   for (const P &c : corners) {
      o.push_back ({units (c[0]), units (c[1])});
   }
   o.push_back (o.front ());
   const double a = side + ba / 2.0; // bend lines, on each side
   f.bendAt = {a, W - a, a, H - a};
   f.part.marks.push_back (line (a, cut, a, H - cut));
   f.part.marks.push_back (line (W - a, cut, W - a, H - cut));
   f.part.marks.push_back (line (cut, a, W - cut, a));
   f.part.marks.push_back (line (cut, H - a, W - cut, H - a));
   f.part.bendAngles.assign (4, 90.0);
   return f;
}

double PressBrake::vFor (double thickness) const
{
   if (vOpening > 0.0) {
      return vOpening;
   }
   const double t = std::max (0.0, thickness);
   return t <= 3.0 ? 6.0 * t : t <= 10.0 ? 8.0 * t : 10.0 * t;
}

double bendForce (double length, double thickness, double v, double tensile)
{
   if (v <= 0.0 || length <= 0.0 || thickness <= 0.0) {
      return 0.0;
   }
   const double kN = 1.42 * tensile * thickness * thickness * length / v / 1000.0;
   return kN / 9.80665;
}

double bendingSeconds (int setups, int bends, const PressBrake &press)
{
   return std::max (0, setups) * std::max (0.0, press.setupMinutes) * 60.0 + std::max (0, bends) * std::max (0.0, press.secondsPerBend);
}

double kFactorFromTest (double flatLength, double legA, double legB, double angle, const BendSettings &s, bool outside)
{
   // flat = A + B − 2 · setback + θ · (r + K · t)  ⇒  K = ((flat − A − B + 2 · setback) / θ − r) / t
   const double theta = std::fabs (angle) * kDeg;
   if (theta <= 0.0 || s.thickness <= 0.0) {
      return 0.0;
   }
   const double allowance = flatLength - legA - legB + 2.0 * bendSetback (angle, s, outside);
   return (allowance / theta - s.radius ()) / s.thickness;
}

double airBendRadius (double v)
{
   return v / 6.0;
}

double minFlangeFor (double v)
{
   return 0.7 * v;
}

namespace
{
struct LineGeo {
   size_t mark {0};
   P a, d, n; // a point, along, across
   double ba {0.0}, sb {0.0};

   double across (const P &p) const { return (p[0] - a[0]) * n[0] + (p[1] - a[1]) * n[1]; }
   double along (const P &p) const { return (p[0] - a[0]) * d[0] + (p[1] - a[1]) * d[1]; }
};

std::vector<LineGeo> lineGeos (const Part &part, const std::vector<size_t> &lines, const BendSettings &bs)
{
   std::vector<LineGeo> geo;
   for (size_t i : lines) {
      const Ring &m = part.marks[i];
      const P a {mmOf (m.front ().x), mmOf (m.front ().y)}, b {mmOf (m.back ().x), mmOf (m.back ().y)};
      const double len = std::hypot (b[0] - a[0], b[1] - a[1]);
      const P d = len > 0.0 ? P {(b[0] - a[0]) / len, (b[1] - a[1]) / len} : P {1.0, 0.0};
      geo.push_back ({i, a, d, {-d[1], d[0]}, bendAllowance (part.bendAngle (i), bs), bendSetback (part.bendAngle (i), bs)});
   }
   return geo;
}

/// The flange on one @p side of line @p k (to the outside's sharp), and how far the material reaches there.
double flangeOn (const std::vector<LineGeo> &geo, size_t k, double side, const std::vector<P> &outline, double &reach)
{
   const LineGeo &l = geo[k];
   reach = 0.0;
   for (const P &p : outline) {
      reach = std::max (reach, side * l.across (p));
   }
   double flange = reach - l.ba / 2.0 + l.sb;
   for (size_t j = 0; j < geo.size (); ++j) {
      if (j == k || std::fabs (l.d[0] * geo[j].d[1] - l.d[1] * geo[j].d[0]) > 0.02) {
         continue;
      }
      const double dist = side * l.across (geo[j].a);
      if (dist > 0.0 && dist < reach) {
         flange = std::min (flange, dist - l.ba / 2.0 - geo[j].ba / 2.0 + l.sb + geo[j].sb);
      }
   }
   return flange;
}

/// How much material the (endless) line crosses: the lengths inside the outline and out of the holes.
double chord (const LineGeo &l, const std::vector<std::vector<P>> &rings)
{
   std::vector<double> at;
   for (const auto &r : rings) {
      for (size_t i = 0, j = r.size () - 1; i < r.size (); j = i++) {
         const double u = l.across (r[j]), v = l.across (r[i]);
         if ((u < 0.0) != (v < 0.0)) {
            const double s = u / (u - v);
            const P x {r[j][0] + (r[i][0] - r[j][0]) * s, r[j][1] + (r[i][1] - r[j][1]) * s};
            at.push_back (l.along (x));
         }
      }
   }
   std::sort (at.begin (), at.end ());
   double total = 0.0;
   for (size_t i = 0; i + 1 < at.size (); i += 2) {
      total += at[i + 1] - at[i]; // in, out, in, out... (the holes close their own pairs)
   }
   return total;
}
} // namespace

std::vector<BendStep> bendSteps (const Part &part, const BendSettings &s, const PressBrake &press)
{
   std::vector<BendStep> steps;
   const std::vector<size_t> lines = foldingLines (part);
   if (lines.empty () || part.shape.outer.size () < 3) {
      return steps;
   }
   const std::vector<P> outline = ringMm (part.shape.outer);
   std::vector<std::vector<P>> rings {outline};
   for (const Ring &h : part.shape.holes) {
      rings.push_back (ringMm (h));
   }
   const std::vector<LineGeo> geo = lineGeos (part, lines, s);
   const double v = press.vFor (s.thickness);
   for (size_t k = 0; k < geo.size (); ++k) {
      BendStep st;
      st.line = static_cast<int> (geo[k].mark);
      st.angle = part.bendAngle (geo[k].mark);
      st.length = chord (geo[k], rings);
      st.force = bendForce (st.length, s.thickness, v, press.tensile);
      double reachLo = 0.0, reachHi = 0.0;
      const double lo = flangeOn (geo, k, -1.0, outline, reachLo), hi = flangeOn (geo, k, 1.0, outline, reachHi);
      st.flange = std::min (lo, hi);
      st.otherFlange = std::max (lo, hi);
      st.backgauge = lo <= hi ? reachLo : reachHi;
      steps.push_back (st);
   }
   // Shortest flanges first: the outer ones, then in towards the middle.
   std::vector<size_t> order (steps.size ());
   for (size_t i = 0; i < order.size (); ++i) {
      order[i] = i;
   }
   std::stable_sort (order.begin (), order.end (), [&] (size_t a, size_t b) { return steps[a].flange < steps[b].flange - 1e-6; });
   std::vector<BendStep> sorted;
   for (size_t i = 0; i < order.size (); ++i) {
      sorted.push_back (steps[order[i]]);
      sorted.back ().order = static_cast<int> (i) + 1;
   }
   return sorted;
}

std::vector<size_t> foldingLines (const Part &part)
{
   std::vector<size_t> out;
   for (size_t i = 0; i < part.marks.size (); ++i) {
      if (part.marks[i].size () >= 2 && part.bendAngle (i) != 0.0) {
         out.push_back (i);
      }
   }
   return out;
}

std::vector<BendIssue> bendIssues (const Part &part, const BendCheckParams &params)
{
   std::vector<BendIssue> out;
   const std::vector<size_t> lines = foldingLines (part);
   if (lines.empty () || part.shape.outer.size () < 3) {
      return out;
   }
   const BendSettings &bs = params.bend;
   const double t = std::max (1e-3, bs.thickness);
   const double minFlange = params.minFlange > 0.0                                   ? params.minFlange
                            : params.press != nullptr && params.press->vOpening > 0.0 ? minFlangeFor (params.press->vOpening)
                                                                                        : 4.0 * t;
   const double holeDistance = params.holeDistance > 0.0 ? params.holeDistance : 2.0 * t + bs.radius ();
   const std::vector<P> outline = ringMm (part.shape.outer);
   std::vector<std::vector<P>> holes;
   for (const Ring &h : part.shape.holes) {
      holes.push_back (ringMm (h));
   }
   auto material = [&] (const P &p) {
      if (!inside (outline, p)) {
         return false;
      }
      for (const auto &h : holes) {
         if (inside (h, p)) {
            return false;
         }
      }
      return true;
   };
   struct L {
      P a, d, n; // a point, along, across
      double ba, sb;
   };
   std::vector<L> geo;
   for (size_t i : lines) {
      const Ring &m = part.marks[i];
      const P a {mmOf (m.front ().x), mmOf (m.front ().y)}, b {mmOf (m.back ().x), mmOf (m.back ().y)};
      const double len = std::hypot (b[0] - a[0], b[1] - a[1]);
      const P d = len > 0.0 ? P {(b[0] - a[0]) / len, (b[1] - a[1]) / len} : P {1.0, 0.0};
      geo.push_back ({a, d, {-d[1], d[0]}, bendAllowance (part.bendAngle (i), bs), bendSetback (part.bendAngle (i), bs)});
   }
   auto across = [] (const L &l, const P &p) { return (p[0] - l.a[0]) * l.n[0] + (p[1] - l.a[1]) * l.n[1]; };
   auto along = [] (const L &l, const P &p) { return (p[0] - l.a[0]) * l.d[0] + (p[1] - l.a[1]) * l.d[1]; };
   auto toRing = [] (const std::vector<P> &pts) {
      Ring r;
      for (const P &p : pts) {
         r.push_back ({units (p[0]), units (p[1])});
      }
      if (!r.empty ()) {
         r.push_back (r.front ());
      }
      return r;
   };

   for (size_t k = 0; k < geo.size (); ++k) {
      const L &l = geo[k];
      const int index = static_cast<int> (lines[k]);
      // Holes across the line, or too near it.
      for (size_t h = 0; h < holes.size (); ++h) {
         double lo = 1e300, hi = -1e300;
         for (const P &p : holes[h]) {
            lo = std::min (lo, across (l, p));
            hi = std::max (hi, across (l, p));
         }
         BendIssue issue;
         issue.line = index;
         issue.areas.push_back (part.shape.holes[h]);
         if (lo < 0.0 && hi > 0.0) {
            issue.kind = BendIssue::BendThroughHole;
            issue.size = 0.0;
            out.push_back (issue);
         } else {
            const double gap = std::min (std::fabs (lo), std::fabs (hi));
            if (gap < holeDistance - 1e-9) {
               issue.kind = BendIssue::HoleNearBend;
               issue.size = gap;
               issue.limit = holeDistance;
               out.push_back (issue);
            }
         }
      }
      // Each side's flange: to the farthest material, or to the next bend line beside it.
      double uLo = 1e300, uHi = -1e300;
      for (const P &p : outline) {
         uLo = std::min (uLo, along (l, p));
         uHi = std::max (uHi, along (l, p));
      }
      for (double side : {-1.0, 1.0}) {
         double reach = 0.0;
         for (const P &p : outline) {
            reach = std::max (reach, side * across (l, p));
         }
         double flange = reach - l.ba / 2.0 + l.sb; // to the outside's sharp
         for (size_t j = 0; j < geo.size (); ++j) {
            if (j == k || std::fabs (l.d[0] * geo[j].d[1] - l.d[1] * geo[j].d[0]) > 0.02) {
               continue; // only the parallel ones end this flange
            }
            const double dist = side * across (l, geo[j].a);
            if (dist > 0.0 && dist < reach) {
               flange = std::min (flange, dist - l.ba / 2.0 - geo[j].ba / 2.0 + l.sb + geo[j].sb);
            }
         }
         if (reach > 0.0 && flange < minFlange - 1e-9) {
            BendIssue issue;
            issue.kind = BendIssue::ShortFlange;
            issue.line = index;
            issue.size = flange;
            issue.limit = minFlange;
            const double w = std::max (reach, 1.0);
            const P c0 {l.a[0] + l.d[0] * uLo, l.a[1] + l.d[1] * uLo}, c1 {l.a[0] + l.d[0] * uHi, l.a[1] + l.d[1] * uHi};
            issue.areas.push_back (toRing ({c0, c1, {c1[0] + l.n[0] * side * w, c1[1] + l.n[1] * side * w},
                                            {c0[0] + l.n[0] * side * w, c0[1] + l.n[1] * side * w}}));
            out.push_back (issue);
         }
      }
      // Two bend lines crossing on the part.
      for (size_t j = k + 1; j < geo.size (); ++j) {
         const L &m = geo[j];
         const double den = l.d[0] * m.d[1] - l.d[1] * m.d[0];
         if (std::fabs (den) < 1e-9) {
            continue;
         }
         const double s = ((m.a[0] - l.a[0]) * m.d[1] - (m.a[1] - l.a[1]) * m.d[0]) / den;
         const P x {l.a[0] + l.d[0] * s, l.a[1] + l.d[1] * s};
         // The strips cross where the material is: any corner of the crossing square on the part.
         const double hw = std::max (l.ba, m.ba) / 2.0;
         bool onPart = material (x);
         for (double dx : {-hw, hw}) {
            for (double dy : {-hw, hw}) {
               onPart = onPart || material ({x[0] + dx, x[1] + dy});
            }
         }
         if (onPart) {
            BendIssue issue;
            issue.kind = BendIssue::BendsCross;
            issue.line = index;
            issue.size = 0.0;
            const double r = std::max (2.0 * t, hw);
            issue.areas.push_back (toRing ({{x[0] - r, x[1] - r}, {x[0] + r, x[1] - r}, {x[0] + r, x[1] + r}, {x[0] - r, x[1] + r}}));
            out.push_back (issue);
         }
      }
   }
   // The press brake: bends longer than it, or heavier than it can press.
   if (params.press != nullptr) {
      const PressBrake &press = *params.press;
      for (const BendStep &st : bendSteps (part, bs, press)) {
         const Ring &m = part.marks[static_cast<size_t> (st.line)];
         const P a {mmOf (m.front ().x), mmOf (m.front ().y)}, b {mmOf (m.back ().x), mmOf (m.back ().y)};
         const double len = std::max (1e-9, std::hypot (b[0] - a[0], b[1] - a[1]));
         const P n {-(b[1] - a[1]) / len * t, (b[0] - a[0]) / len * t};
         auto strip = [&] { return toRing ({{a[0] - n[0], a[1] - n[1]}, {b[0] - n[0], b[1] - n[1]}, {b[0] + n[0], b[1] + n[1]}, {a[0] + n[0], a[1] + n[1]}}); };
         if (press.length > 0.0 && st.length > press.length + 1e-9) {
            BendIssue issue;
            issue.kind = BendIssue::TooLong;
            issue.line = st.line;
            issue.size = st.length;
            issue.limit = press.length;
            issue.areas.push_back (strip ());
            out.push_back (issue);
         }
         if (press.maxForce > 0.0 && st.force > press.maxForce + 1e-9) {
            BendIssue issue;
            issue.kind = BendIssue::TooHeavy;
            issue.line = st.line;
            issue.size = st.force;
            issue.limit = press.maxForce;
            issue.areas.push_back (strip ());
            out.push_back (issue);
         }
      }
   }
   return out;
}

} // namespace nestalis
