#include "nestalis/Config.hpp"
#include "nestalis/Model3D.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <cstdio>
#include <fstream>
#include <map>
#include <sstream>

using namespace nestalis;

namespace
{
const std::int64_t S = Config::SCALE;

Ring rect (double x, double y, double w, double h)
{
   return {{static_cast<std::int64_t> (x * S), static_cast<std::int64_t> (y * S)},
           {static_cast<std::int64_t> ((x + w) * S), static_cast<std::int64_t> (y * S)},
           {static_cast<std::int64_t> ((x + w) * S), static_cast<std::int64_t> ((y + h) * S)},
           {static_cast<std::int64_t> (x * S), static_cast<std::int64_t> ((y + h) * S)},
           {static_cast<std::int64_t> (x * S), static_cast<std::int64_t> (y * S)}};
}

Ring circle (double cx, double cy, double r, int n = 48)
{
   Ring out;
   for (int i = 0; i < n; ++i) {
      const double a = 2.0 * M_PI * i / n;
      out.push_back ({static_cast<std::int64_t> ((cx + r * std::cos (a)) * S), static_cast<std::int64_t> ((cy + r * std::sin (a)) * S)});
   }
   return out;
}

std::vector<std::array<double, 2>> mm (const Ring &r)
{
   std::vector<std::array<double, 2>> out;
   for (const Point &p : r) {
      out.push_back ({static_cast<double> (p.x) / S, static_cast<double> (p.y) / S});
   }
   return out;
}

double trianglesArea (const std::vector<std::vector<std::array<double, 2>>> &rings, const std::vector<std::array<int, 3>> &tris, int *clockwise = nullptr)
{
   std::vector<std::array<double, 2>> pts;
   for (const auto &r : rings) {
      size_t n = r.size ();
      if (n > 1 && r.front () == r.back ()) {
         --n;
      }
      pts.insert (pts.end (), r.begin (), r.begin () + static_cast<std::ptrdiff_t> (n));
   }
   double s = 0.0;
   for (const auto &t : tris) {
      const auto &a = pts[static_cast<size_t> (t[0])], &b = pts[static_cast<size_t> (t[1])], &c = pts[static_cast<size_t> (t[2])];
      const double ar = ((b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0])) / 2.0;
      if (ar < 0.0 && clockwise) {
         ++*clockwise;
      }
      s += ar;
   }
   return s;
}

/// Every edge of the (welded) mesh is shared by exactly two triangles, once each way: closed and consistent.
bool closedAndConsistent (const Mesh &m, std::string *why = nullptr)
{
   std::map<std::array<long long, 3>, int> id;
   std::vector<int> map (m.vertices.size ());
   for (size_t i = 0; i < m.vertices.size (); ++i) {
      const Point3 &p = m.vertices[i];
      const std::array<long long, 3> key {std::llround (p.x * 1e4), std::llround (p.y * 1e4), std::llround (p.z * 1e4)};
      map[i] = id.emplace (key, static_cast<int> (id.size ())).first->second;
   }
   std::map<std::pair<int, int>, int> edges;
   for (const auto &t : m.triangles) {
      const int a = map[static_cast<size_t> (t[0])], b = map[static_cast<size_t> (t[1])], c = map[static_cast<size_t> (t[2])];
      if (a == b || b == c || a == c) {
         continue;
      }
      ++edges[{a, b}];
      ++edges[{b, c}];
      ++edges[{c, a}];
   }
   // Vertices in the middle of a neighbour's edge (a T-junction) would break the count; split
   // such edges: count the length that runs each way instead of whole edges.
   std::map<std::pair<int, int>, int> bad;
   for (const auto &[e, n] : edges) {
      const auto back = edges.find ({e.second, e.first});
      if (n != 1 || back == edges.end () || back->second != 1) {
         bad[e] = n;
      }
   }
   if (bad.empty ()) {
      return true;
   }
   // Allow T-junctions: check the boundary sums to zero length both ways along each line.
   std::vector<Point3> pts (id.size ());
   for (size_t i = 0; i < m.vertices.size (); ++i) {
      pts[static_cast<size_t> (map[i])] = m.vertices[i];
   }
   std::map<std::array<long long, 6>, double> runs; // direction-normalised line → signed length
   for (const auto &[e, n] : bad) {
      const Point3 a = pts[static_cast<size_t> (e.first)], b = pts[static_cast<size_t> (e.second)];
      const Point3 d = (b - a).normalized ();
      Point3 dir = d;
      double sign = 1.0;
      if (dir.x < -1e-9 || (std::fabs (dir.x) <= 1e-9 && (dir.y < -1e-9 || (std::fabs (dir.y) <= 1e-9 && dir.z < 0)))) {
         dir = dir * -1.0;
         sign = -1.0;
      }
      // Line key: direction and the point of the line nearest the origin.
      const Point3 foot = a - dir * a.dot (dir);
      const std::array<long long, 6> key {std::llround (dir.x * 1e3), std::llround (dir.y * 1e3), std::llround (dir.z * 1e3),
                                          std::llround (foot.x * 1e2), std::llround (foot.y * 1e2), std::llround (foot.z * 1e2)};
      runs[key] += sign * (b - a).length () * n;
   }
   for (const auto &[k, len] : runs) {
      if (std::fabs (len) > 1e-3) {
         if (why) {
            *why = "open edge, length " + std::to_string (len);
         }
         return false;
      }
   }
   return true;
}
} // namespace

TEST (Model3D, TriangulatesPolygonsWithHoles)
{
   const std::vector<std::vector<std::array<double, 2>>> square {{{0, 0}, {10, 0}, {10, 10}, {0, 10}}};
   EXPECT_EQ (Model3D::triangulate (square).size (), 2u);
   EXPECT_NEAR (trianglesArea (square, Model3D::triangulate (square)), 100.0, 1e-9);

   const std::vector<std::vector<std::array<double, 2>>> holed {{{0, 0}, {10, 0}, {10, 10}, {0, 10}}, {{3, 3}, {3, 6}, {6, 6}, {6, 3}}};
   EXPECT_NEAR (trianglesArea (holed, Model3D::triangulate (holed)), 91.0, 1e-9);

   // Concave, clockwise, closed (last point repeated): any of those is fine.
   const std::vector<std::vector<std::array<double, 2>>> ell {{{0, 0}, {0, 10}, {4, 10}, {4, 4}, {10, 4}, {10, 0}, {0, 0}}};
   int cw = 0;
   EXPECT_NEAR (trianglesArea (ell, Model3D::triangulate (ell), &cw), 64.0, 1e-9);
   EXPECT_EQ (cw, 0);

   std::vector<std::array<double, 2>> star;
   for (int i = 0; i < 10; ++i) {
      const double a = M_PI * i / 5.0, r = i % 2 ? 4.0 : 10.0;
      star.push_back ({r * std::cos (a), r * std::sin (a)});
   }
   const std::vector<std::vector<std::array<double, 2>>> starRings {star};
   double starArea = 0.0;
   for (size_t i = 0; i < star.size (); ++i) {
      starArea += star[i][0] * star[(i + 1) % star.size ()][1] - star[(i + 1) % star.size ()][0] * star[i][1];
   }
   EXPECT_NEAR (trianglesArea (starRings, Model3D::triangulate (starRings)), starArea / 2.0, 1e-9);

   // A plate with a grid of round holes (the holes bridged in one by one).
   std::vector<std::vector<std::array<double, 2>>> plate {mm (rect (0, 0, 200, 120))};
   double holes = 0.0;
   for (int i = 0; i < 6; ++i) {
      for (int j = 0; j < 3; ++j) {
         Ring c = circle (20 + 32 * i, 25 + 35 * j, 9 + (i + j) % 3);
         plate.push_back (mm (c));
         double a = 0.0;
         for (size_t k = 0; k < c.size (); ++k) {
            a += (static_cast<double> (c[k].x) * c[(k + 1) % c.size ()].y - static_cast<double> (c[(k + 1) % c.size ()].x) * c[k].y);
         }
         holes += std::fabs (a) / 2.0 / (S * S);
      }
   }
   cw = 0;
   const auto tris = Model3D::triangulate (plate);
   EXPECT_NEAR (trianglesArea (plate, tris, &cw), 200.0 * 120.0 - holes, 1e-6);
   EXPECT_EQ (cw, 0);
}

TEST (Model3D, ExtrudesThePartWithItsThickness)
{
   Polygon p;
   p.outer = rect (0, 0, 100, 50);
   p.holes.push_back (circle (30, 25, 10));
   const Mesh m = Model3D::extrude (p, 2.0);
   const Box3 b = m.bounds ();
   EXPECT_NEAR (b.min.z, 0.0, 1e-9);
   EXPECT_NEAR (b.max.z, 2.0, 1e-9);
   EXPECT_NEAR (b.size ().x, 100.0, 1e-9);
   EXPECT_NEAR (b.size ().y, 50.0, 1e-9);
   double hole = 0.0;
   const Ring c = circle (30, 25, 10);
   for (size_t k = 0; k < c.size (); ++k) {
      hole += (static_cast<double> (c[k].x) * c[(k + 1) % c.size ()].y - static_cast<double> (c[(k + 1) % c.size ()].x) * c[k].y);
   }
   hole = std::fabs (hole) / 2.0 / (S * S);
   EXPECT_NEAR (m.volume (), (5000.0 - hole) * 2.0, 1e-6);
   std::string why;
   EXPECT_TRUE (closedAndConsistent (m, &why)) << why;
}

TEST (Model3D, FoldsAlongABendLine)
{
   Polygon p;
   p.outer = rect (0, 0, 100, 50);
   FoldSettings s;
   s.thickness = 2.0;
   s.innerRadius = 2.0;
   s.kFactor = 0.33;
   const double allowance = M_PI / 2.0 * (2.0 + 0.33 * 2.0);
   const double flange = 50.0 - allowance / 2.0; // flat length of each side
   const double outside = flange + 2.0 + 2.0; // outer size of each leg: flange + radius + thickness

   // 90° up: an L, both legs as long outside, the bend line across the middle.
   Solid3D up = Model3D::fold (p, {{50, -10, 50, 60, 90.0}}, s);
   EXPECT_TRUE (up.problem.empty ());
   EXPECT_EQ (up.bends, 1);
   Box3 b = up.mesh.bounds ();
   EXPECT_NEAR (b.size ().x, outside, 0.05);
   EXPECT_NEAR (b.size ().y, 50.0, 1e-6);
   EXPECT_NEAR (b.min.z, 0.0, 1e-6);
   EXPECT_NEAR (b.max.z, outside, 0.05);
   std::string why;
   EXPECT_TRUE (closedAndConsistent (up.mesh, &why)) << why;
   // The bend keeps the sheet's volume where it is flat; in the bend the neutral layer sets it.
   const double flatVolume = 100.0 * 50.0 * 2.0;
   const double bendVolume = M_PI / 2.0 * ((2.0 + 2.0) * (2.0 + 2.0) - 2.0 * 2.0) / 2.0 * 50.0;
   // (The bend is drawn in flat steps of 10°: the chords take about 0.5 % of its volume.)
   EXPECT_NEAR (up.mesh.volume (), flatVolume - allowance * 2.0 * 50.0 + bendVolume, 0.01 * bendVolume);

   // 90° down: the same L the other way; the line drawn the other way round changes nothing.
   Solid3D down = Model3D::fold (p, {{50, 60, 50, -10, -90.0}}, s);
   b = down.mesh.bounds ();
   EXPECT_NEAR (b.size ().x, outside, 0.05);
   EXPECT_NEAR (b.max.z, 2.0, 1e-6);
   EXPECT_NEAR (b.min.z, 2.0 - outside, 0.05);
   EXPECT_TRUE (closedAndConsistent (down.mesh, &why)) << why;

   // A U: two bends up; a marked line (0°) and a line off the part change nothing.
   Polygon u;
   u.outer = rect (0, 0, 150, 40);
   Solid3D channel = Model3D::fold (u, {{40, 0, 40, 40, 90.0}, {110, 0, 110, 40, 90.0}, {75, 0, 75, 40, 0.0}, {300, 0, 300, 40, 90.0}}, s);
   EXPECT_EQ (channel.bends, 2);
   b = channel.mesh.bounds ();
   const double web = 70.0 - allowance; // between the two strips
   EXPECT_NEAR (b.size ().x, web + 2.0 * 4.0, 0.05);
   EXPECT_NEAR (b.max.z, 40.0 - allowance / 2.0 + 4.0, 0.05);
   EXPECT_TRUE (closedAndConsistent (channel.mesh, &why)) << why;

   // A plate with holes across a bend at 45°.
   Polygon holed;
   holed.outer = rect (0, 0, 120, 80);
   holed.holes.push_back (circle (30, 40, 12));
   holed.holes.push_back (circle (90, 40, 12));
   Solid3D tilted = Model3D::fold (holed, {{60, 0, 60, 80, 45.0}}, s);
   EXPECT_EQ (tilted.bends, 1);
   EXPECT_TRUE (closedAndConsistent (tilted.mesh, &why)) << why;
   EXPECT_GT (tilted.mesh.bounds ().max.z, 20.0);
}

TEST (Model3D, CrossingBendLinesLeaveThePartFlat)
{
   Polygon p;
   p.outer = rect (0, 0, 100, 100);
   const Solid3D s = Model3D::fold (p, {{50, -1, 50, 101, 90.0}, {-1, 50, 101, 50, 90.0}}, FoldSettings {});
   EXPECT_FALSE (s.problem.empty ());
   EXPECT_EQ (s.bends, 0);
   EXPECT_NEAR (s.mesh.bounds ().max.z, 2.0, 1e-6);
   EXPECT_NEAR (s.mesh.volume (), 100.0 * 100.0 * 2.0, 1e-6);
}

TEST (Model3D, WritesStlAndObj)
{
   Polygon p;
   p.outer = rect (0, 0, 40, 20);
   const Mesh m = Model3D::extrude (p, 3.0);
   const std::string stl = ::testing::TempDir () + "nestalis_part.stl";
   ASSERT_TRUE (Model3D::writeStl (stl, m, "plate"));
   std::ifstream in (stl, std::ios::binary | std::ios::ate);
   EXPECT_EQ (static_cast<size_t> (in.tellg ()), 84 + 50 * m.triangles.size ());
   std::remove (stl.c_str ());
   std::ostringstream obj;
   Model3D::writeObj (obj, m, "plate");
   const std::string text = obj.str ();
   size_t vertices = 0, faces = 0;
   std::istringstream lines (text);
   for (std::string l; std::getline (lines, l);) {
      vertices += l.rfind ("v ", 0) == 0;
      faces += l.rfind ("f ", 0) == 0;
   }
   EXPECT_EQ (vertices, 8u); // a box: its corners once
   EXPECT_EQ (faces, m.triangles.size ());
}
