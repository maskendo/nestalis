#include "nestalis/io/DxfImport.hpp"

#include "nestalis/Config.hpp"
#include "nestalis/Geometry.hpp"
#include "nestalis/io/DxfParser.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <map>
#include <regex>

namespace nestalis
{

namespace
{
   using Pt = std::pair<double, double>;
   constexpr double kPi = 3.14159265358979323846;

   struct Chain {
      std::vector<Pt> pts;
      bool closed {false};
      bool mark {false}; ///< on a bend or marking layer: engraved, not cut
      double fold {0.0}; ///< on a bend layer: how it folds (Part::bendAngles), 0 for a marking one
   };

   /// How a line on @p layer folds (see layerBendAngle).
   double layerFold (const std::string &layer)
   {
      return layerBendAngle (layer);
   }

   /// A layer for bend lines or marking, by its name (any language, any case).
   bool markLayer (const std::string &layer)
   {
      std::string l;
      for (unsigned char c : layer) {
         l += static_cast<char> (std::tolower (c));
      }
      for (const char *w : {"bend", "fold", "pleg", "plieg", "dobl", "bieg", "kant", "pliage", "mark", "marcad", "marquag", "grab", "engrav", "grav",
                            "scribe", "etch", "\xe6\x8a\x98\xe5\xbc\xaf" /* 折弯 */}) {
         if (l.find (w) != std::string::npos) {
            return true;
         }
      }
      return false;
   }

   double dist (const Pt &a, const Pt &b) { return std::hypot (a.first - b.first, a.second - b.second); }

   /// Number of segments for an arc of radius r and sweep (radians) within the chord error.
   int segments (double r, double sweep, double chordError)
   {
      if (r <= 0.0) {
         return 1;
      }
      const double e = std::min (chordError, r * 0.5);
      const double step = 2.0 * std::acos (std::max (-1.0, 1.0 - e / r));
      return std::clamp (static_cast<int> (std::ceil (std::fabs (sweep) / std::max (step, 1e-3))), 2, 720);
   }

   /// Arc from angle a0 sweeping `sweep` radians (positive: anticlockwise), first point included.
   void arc (std::vector<Pt> &out, double cx, double cy, double r, double a0, double sweep, double chordError, bool withLast)
   {
      const int n = segments (r, sweep, chordError);
      for (int i = 0; i <= n; ++i) {
         if (i == n && !withLast) {
            break;
         }
         const double a = a0 + sweep * i / n;
         out.emplace_back (cx + r * std::cos (a), cy + r * std::sin (a));
      }
   }

   /// Segment p -> q with a DXF bulge (tan of a quarter of the included angle), q excluded.
   void bulgeSegment (std::vector<Pt> &out, const Pt &p, const Pt &q, double bulge, double chordError)
   {
      if (std::fabs (bulge) < 1e-9) {
         out.push_back (p);
         return;
      }
      const double chord = dist (p, q);
      if (chord < 1e-12) {
         out.push_back (p);
         return;
      }
      const double sweep = 4.0 * std::atan (bulge);
      const double r = chord / (2.0 * std::sin (std::fabs (sweep) / 2.0));
      // Centre: from the chord midpoint along its normal.
      const double mx = (p.first + q.first) / 2.0, my = (p.second + q.second) / 2.0;
      const double h = r * std::cos (std::fabs (sweep) / 2.0);
      const double nx = -(q.second - p.second) / chord, ny = (q.first - p.first) / chord;
      const double side = (bulge > 0.0) == (std::fabs (sweep) < kPi) ? 1.0 : -1.0;
      const double cx = mx + side * h * nx, cy = my + side * h * ny;
      arc (out, cx, cy, r, std::atan2 (p.second - cy, p.first - cx), sweep, chordError, false);
   }

   std::vector<Pt> polyWithBulges (const std::vector<Pt> &pts, const std::vector<double> &bulges, bool closed, double chordError)
   {
      std::vector<Pt> out;
      const size_t n = pts.size ();
      for (size_t i = 0; i < n; ++i) {
         const bool last = i + 1 == n;
         if (last && !closed) {
            out.push_back (pts[i]);
            break;
         }
         bulgeSegment (out, pts[i], pts[(i + 1) % n], i < bulges.size () ? bulges[i] : 0.0, chordError);
      }
      return out;
   }

   /// Point of a NURBS curve (de Boor).
   Pt deBoor (const DxfSpline &s, double t)
   {
      const int p = s.degree;
      const auto &U = s.knots;
      const size_t n = s.ctrlPts.size ();
      size_t k = static_cast<size_t> (p);
      while (k + 1 < n && t >= U[k + 1]) {
         ++k;
      }
      std::vector<double> x (static_cast<size_t> (p) + 1), y (x.size ()), w (x.size ());
      for (int j = 0; j <= p; ++j) {
         const size_t i = k - static_cast<size_t> (p) + static_cast<size_t> (j);
         const double wi = i < s.weights.size () && s.weights[i] > 0.0 ? s.weights[i] : 1.0;
         x[static_cast<size_t> (j)] = s.ctrlPts[i].first * wi;
         y[static_cast<size_t> (j)] = s.ctrlPts[i].second * wi;
         w[static_cast<size_t> (j)] = wi;
      }
      for (int r = 1; r <= p; ++r) {
         for (int j = p; j >= r; --j) {
            const size_t i = k - static_cast<size_t> (p) + static_cast<size_t> (j);
            const double den = U[i + static_cast<size_t> (p) - static_cast<size_t> (r) + 1] - U[i];
            const double a = den > 0.0 ? (t - U[i]) / den : 0.0;
            const size_t jj = static_cast<size_t> (j);
            x[jj] = (1.0 - a) * x[jj - 1] + a * x[jj];
            y[jj] = (1.0 - a) * y[jj - 1] + a * y[jj];
            w[jj] = (1.0 - a) * w[jj - 1] + a * w[jj];
         }
      }
      const size_t top = static_cast<size_t> (p);
      return {x[top] / w[top], y[top] / w[top]};
   }

   std::vector<Pt> splinePoints (const DxfSpline &s)
   {
      const size_t n = s.ctrlPts.size ();
      if (s.degree >= 1 && n > static_cast<size_t> (s.degree) && s.knots.size () == n + static_cast<size_t> (s.degree) + 1) {
         const double t0 = s.knots[static_cast<size_t> (s.degree)], t1 = s.knots[n];
         const int samples = static_cast<int> (std::max<size_t> (24, n * 12));
         std::vector<Pt> out;
         for (int i = 0; i <= samples; ++i) {
            out.push_back (deBoor (s, t0 + (t1 - t0) * i / samples));
         }
         return out;
      }
      if (s.fitPts.size () < 3) {
         return !s.fitPts.empty () ? s.fitPts : s.ctrlPts;
      }
      // Only fit points: a smooth curve through them (centripetal-free Catmull-Rom).
      const auto &f = s.fitPts;
      const size_t m = f.size ();
      const bool loop = s.closed;
      auto at = [&] (long i) {
         if (loop) {
            return f[static_cast<size_t> ((i % static_cast<long> (m) + static_cast<long> (m)) % static_cast<long> (m))];
         }
         return f[static_cast<size_t> (std::clamp (i, 0L, static_cast<long> (m) - 1))];
      };
      std::vector<Pt> out;
      const long segs = loop ? static_cast<long> (m) : static_cast<long> (m) - 1;
      for (long i = 0; i < segs; ++i) {
         const Pt p0 = at (i - 1), p1 = at (i), p2 = at (i + 1), p3 = at (i + 2);
         for (int k = 0; k < 12; ++k) {
            const double t = k / 12.0, t2 = t * t, t3 = t2 * t;
            auto c = [&] (double a, double b, double c2, double d) {
               return 0.5 * (2 * b + (-a + c2) * t + (2 * a - 5 * b + 4 * c2 - d) * t2 + (-a + 3 * b - 3 * c2 + d) * t3);
            };
            out.emplace_back (c (p0.first, p1.first, p2.first, p3.first), c (p0.second, p1.second, p2.second, p3.second));
         }
      }
      if (!loop) {
         out.push_back (f.back ());
      }
      return out;
   }

   /// Units of the drawing from the header ($INSUNITS), as mm per unit (0 if not said).
   double headerUnits (const std::string &path)
   {
      std::ifstream in (path);
      std::string line;
      bool next = false, value = false;
      for (int count = 0; std::getline (in, line) && count < 20000; ++count) {
         line.erase (std::remove_if (line.begin (), line.end (), [] (char c) { return c == '\r' || c == ' ' || c == '\t'; }), line.end ());
         if (line == "$INSUNITS") {
            next = true;
            continue;
         }
         if (next && line == "70") {
            value = true;
            next = false;
            continue;
         }
         if (value) {
            switch (std::atoi (line.c_str ())) {
            case 1: return 25.4; // inches
            case 2: return 304.8; // feet
            case 4: return 1.0; // mm
            case 5: return 10.0; // cm
            case 6: return 1000.0; // m
            default: return 0.0;
            }
         }
         if (line == "ENDSEC" && (next || value)) {
            break;
         }
      }
      return 0.0;
   }

   double area (const std::vector<Pt> &r)
   {
      double a = 0.0;
      for (size_t i = 0, n = r.size (); i < n; ++i) {
         a += r[i].first * r[(i + 1) % n].second - r[(i + 1) % n].first * r[i].second;
      }
      return 0.5 * a;
   }

   bool inside (const Pt &p, const std::vector<Pt> &r)
   {
      bool in = false;
      for (size_t i = 0, j = r.size () - 1; i < r.size (); j = i++) {
         if ((r[i].second > p.second) != (r[j].second > p.second)
             && p.first < (r[j].first - r[i].first) * (p.second - r[i].second) / (r[j].second - r[i].second) + r[i].first) {
            in = !in;
         }
      }
      return in;
   }

   struct Loop {
      std::vector<Pt> pts;
      double area;
      double minX, minY, maxX, maxY;
      int parent {-1};
      int depth {0};
   };

   /// "soporte x4" -> ("soporte", 4)
   std::pair<std::string, int> nameAndCount (std::string text)
   {
      // MTEXT formatting codes such as \P (new paragraph) or {\fArial;...}
      text = std::regex_replace (text, std::regex (R"(\\[A-Za-z][^;\\]*;|\\P|[{}])"), " ");
      text = std::regex_replace (text, std::regex (R"(^\s+|\s+$)"), "");
      std::smatch m;
      static const std::regex tail (R"(^(.*?)[\s_-]*[xX×]\s*(\d+)$)"), head (R"(^(\d+)\s*[xX×]\s*(.+)$)"),
            units (R"(^(.*?)\s+(\d+)\s*(uds?|u|unidades|pcs|pzs?)\.?$)", std::regex::icase);
      if (std::regex_match (text, m, tail) && !m[1].str ().empty ()) {
         return {m[1].str (), std::max (1, std::atoi (m[2].str ().c_str ()))};
      }
      if (std::regex_match (text, m, head)) {
         return {m[2].str (), std::max (1, std::atoi (m[1].str ().c_str ()))};
      }
      if (std::regex_match (text, m, units)) {
         return {m[1].str (), std::max (1, std::atoi (m[2].str ().c_str ()))};
      }
      return {text, 1};
   }

   /// Same shape (same vertices, from the same start, within the tolerance)?
   bool sameShape (const Polygon &a, const Polygon &b, i64 tol)
   {
      auto sameRing = [&] (const Ring &x, const Ring &y) {
         if (x.size () != y.size ()) {
            return false;
         }
         for (size_t i = 0; i < x.size (); ++i) {
            if (std::llabs (x[i].x - y[i].x) > tol || std::llabs (x[i].y - y[i].y) > tol) {
               return false;
            }
         }
         return true;
      };
      if (!sameRing (a.outer, b.outer) || a.holes.size () != b.holes.size ()) {
         return false;
      }
      for (size_t i = 0; i < a.holes.size (); ++i) {
         if (!sameRing (a.holes[i], b.holes[i])) {
            return false;
         }
      }
      return true;
   }
} // namespace

DxfImportResult DxfImport::fromFile (const std::string &path, const std::string &baseName, const DxfImportOptions &options)
{
   DxfParser parser;
   if (!parser.load (path)) {
      DxfImportResult r;
      r.error = "No se pudo leer el archivo DXF";
      return r;
   }
   DxfImportOptions o = options;
   if (o.unitToMm <= 0.0) {
      o.unitToMm = headerUnits (path);
   }
   DxfImportResult r = fromEntities (parser.entities (), baseName, o);
   r.turned = parser.plane ().turned;
   r.otherPlane = parser.plane ().otherPlane;
   r.notFlat = parser.plane ().notFlat;
   return r;
}

DxfImportResult DxfImport::fromEntities (const std::vector<DxfEntityPtr> &entities, const std::string &baseName,
                                         const DxfImportOptions &options)
{
   DxfImportResult result;
   const double unit = options.unitToMm > 0.0 ? options.unitToMm : 1.0;
   result.unitToMm = unit;
   const double chord = std::max (1e-4, options.chordError / unit);
   const double tol = std::max (1e-9, options.joinTolerance / unit);

   // ---- 1. Everything as polylines (drawing units, Y up)
   std::vector<Chain> chains;
   struct Label {
      Pt at;
      std::string text;
   };
   std::vector<Label> labels;
   for (const auto &e : entities) {
      if (!e) {
         continue;
      }
      const size_t before = chains.size ();
      if (auto *l = dynamic_cast<const DxfLine *> (e.get ())) {
         chains.push_back ({{{l->x1, l->y1}, {l->x2, l->y2}}, false});
      } else if (auto *c = dynamic_cast<const DxfCircle *> (e.get ())) {
         Chain ch;
         arc (ch.pts, c->cx, c->cy, c->r, 0.0, 2.0 * kPi, chord, false);
         ch.closed = true;
         chains.push_back (std::move (ch));
      } else if (auto *a = dynamic_cast<const DxfArc *> (e.get ())) {
         double sweep = a->end - a->start;
         while (sweep <= 0.0) {
            sweep += 360.0;
         }
         Chain ch;
         arc (ch.pts, a->cx, a->cy, a->r, a->start * kPi / 180.0, sweep * kPi / 180.0, chord, true);
         chains.push_back (std::move (ch));
      } else if (auto *p = dynamic_cast<const DxfLwPolyline *> (e.get ())) {
         chains.push_back ({polyWithBulges (p->pts, p->bulges, p->closed, chord), p->closed});
      } else if (auto *p = dynamic_cast<const DxfPolyline *> (e.get ())) {
         chains.push_back ({polyWithBulges (p->pts, p->bulges, p->closed, chord), p->closed});
      } else if (auto *el = dynamic_cast<const DxfEllipse *> (e.get ())) {
         const double major = std::hypot (el->mx, el->my), rot = std::atan2 (el->my, el->mx);
         const double minor = major * el->ratio;
         double t0 = el->start, t1 = el->end;
         if (t1 <= t0) {
            t1 += 2.0 * kPi;
         }
         const bool full = std::fabs (t1 - t0 - 2.0 * kPi) < 1e-6 || (t0 == 0.0 && t1 == 0.0);
         if (full) {
            t0 = 0.0;
            t1 = 2.0 * kPi;
         }
         const int n = segments (major, t1 - t0, chord);
         Chain ch;
         for (int i = 0; i <= n; ++i) {
            if (full && i == n) {
               break;
            }
            const double t = t0 + (t1 - t0) * i / n;
            const double x = major * std::cos (t), y = minor * std::sin (t);
            ch.pts.emplace_back (el->cx + x * std::cos (rot) - y * std::sin (rot), el->cy + x * std::sin (rot) + y * std::cos (rot));
         }
         ch.closed = full;
         chains.push_back (std::move (ch));
      } else if (auto *s = dynamic_cast<const DxfSpline *> (e.get ())) {
         Chain ch {splinePoints (*s), s->closed};
         if (ch.closed && ch.pts.size () > 1 && dist (ch.pts.front (), ch.pts.back ()) < tol) {
            ch.pts.pop_back ();
         }
         chains.push_back (std::move (ch));
      } else if (auto *t = dynamic_cast<const DxfText *> (e.get ())) {
         if (layerBendAngle (e->layer) == 0.0) { // a note on a bend line ("UP 90°") is not the part's name
            labels.push_back ({{t->x, t->y}, t->text});
         }
      } else if (auto *t = dynamic_cast<const DxfMText *> (e.get ())) {
         if (layerBendAngle (e->layer) == 0.0) {
            labels.push_back ({{t->x, t->y}, t->text});
         }
      } else if (dynamic_cast<const DxfInsert *> (e.get ())) {
         ++result.blocks;
      }
      if (chains.size () > before && markLayer (e->layer)) {
         chains.back ().mark = true;
         chains.back ().fold = layerFold (e->layer);
      }
   }

   // ---- 2. Chain the open pieces end to end
   std::vector<std::vector<Pt>> closedLoops;
   std::vector<Chain> open;
   std::vector<Chain> marks;
   for (auto &ch : chains) {
      if (ch.pts.size () < 2) {
         continue;
      }
      if (ch.mark) {
         marks.push_back (std::move (ch));
         continue;
      }
      if (!ch.closed && ch.pts.size () > 2 && dist (ch.pts.front (), ch.pts.back ()) <= tol) {
         ch.pts.pop_back ();
         ch.closed = true;
      }
      (ch.closed ? closedLoops.emplace_back (std::move (ch.pts)), void () : open.push_back (std::move (ch)));
   }
   std::vector<char> used (open.size (), 0);
   for (size_t i = 0; i < open.size (); ++i) {
      if (used[i]) {
         continue;
      }
      used[i] = 1;
      std::vector<Pt> path = open[i].pts;
      bool closed = false;
      for (bool grew = true; grew && !closed;) {
         grew = false;
         if (path.size () > 2 && dist (path.front (), path.back ()) <= tol) {
            closed = true;
            break;
         }
         // The nearest free end to the end of the path, within the tolerance.
         size_t best = open.size ();
         bool reverse = false;
         double bestD = tol;
         for (size_t j = 0; j < open.size (); ++j) {
            if (used[j]) {
               continue;
            }
            const double df = dist (path.back (), open[j].pts.front ()), db = dist (path.back (), open[j].pts.back ());
            if (df <= bestD) {
               bestD = df;
               best = j;
               reverse = false;
            }
            if (db < bestD) {
               bestD = db;
               best = j;
               reverse = true;
            }
         }
         if (best < open.size ()) {
            used[best] = 1;
            std::vector<Pt> piece = open[best].pts;
            if (reverse) {
               std::reverse (piece.begin (), piece.end ());
            }
            path.insert (path.end (), piece.begin () + 1, piece.end ());
            grew = true;
         }
      }
      if (closed || (path.size () > 2 && dist (path.front (), path.back ()) <= tol)) {
         path.pop_back ();
         closedLoops.push_back (std::move (path));
      } else {
         ++result.openContours;
      }
   }

   // ---- 3. Loops, biggest first, and which one each is inside of
   std::vector<Loop> loops;
   for (auto &pts : closedLoops) {
      // Drop repeated points.
      std::vector<Pt> clean;
      for (const Pt &p : pts) {
         if (clean.empty () || dist (clean.back (), p) > 1e-9) {
            clean.push_back (p);
         }
      }
      while (clean.size () > 1 && dist (clean.front (), clean.back ()) <= 1e-9) {
         clean.pop_back ();
      }
      if (clean.size () < 3) {
         continue;
      }
      Loop l;
      l.area = std::fabs (area (clean));
      if (l.area < 1e-9) {
         continue;
      }
      l.pts = std::move (clean);
      l.minX = l.maxX = l.pts[0].first;
      l.minY = l.maxY = l.pts[0].second;
      for (const Pt &p : l.pts) {
         l.minX = std::min (l.minX, p.first);
         l.maxX = std::max (l.maxX, p.first);
         l.minY = std::min (l.minY, p.second);
         l.maxY = std::max (l.maxY, p.second);
      }
      loops.push_back (std::move (l));
   }
   std::sort (loops.begin (), loops.end (), [] (const Loop &a, const Loop &b) { return a.area > b.area; });
   for (size_t i = 0; i < loops.size (); ++i) {
      // The smallest bigger loop that contains it is its parent.
      for (size_t j = i; j-- > 0;) {
         const Loop &o = loops[j];
         if (loops[i].minX >= o.minX && loops[i].maxX <= o.maxX && loops[i].minY >= o.minY && loops[i].maxY <= o.maxY
             && (inside (loops[i].pts[0], o.pts) || inside (loops[i].pts[loops[i].pts.size () / 2], o.pts))) {
            loops[i].parent = static_cast<int> (j);
            loops[i].depth = o.depth + 1;
            break;
         }
      }
   }

   // ---- 4. Parts: even depth = outline, odd depth = hole of its parent
   const double scale = unit * static_cast<double> (Config::SCALE);
   auto toRing = [&] (const std::vector<Pt> &pts) {
      Ring r;
      for (const Pt &p : pts) {
         r.push_back (Point {static_cast<i64> (std::llround (p.first * scale)), static_cast<i64> (std::llround (-p.second * scale))});
      }
      r.push_back (r.front ());
      return r;
   };
   std::map<int, size_t> partOf; // loop -> index in `found`
   struct Found {
      int loop;
      Polygon shape;
      std::string name;
      int count;
      std::vector<Ring> marks;
      std::vector<double> folds; ///< one per mark
   };
   std::vector<Found> found;
   for (size_t i = 0; i < loops.size (); ++i) {
      if (loops[i].depth % 2 == 0) {
         partOf[static_cast<int> (i)] = found.size ();
         Found f {static_cast<int> (i), Polygon {}, std::string (), 1, {}, {}};
         f.shape.outer = toRing (loops[i].pts);
         found.push_back (std::move (f));
      }
   }
   for (size_t i = 0; i < loops.size (); ++i) {
      if (loops[i].depth % 2 == 1) {
         found[partOf[loops[i].parent]].shape.holes.push_back (toRing (loops[i].pts));
      }
   }
   // Names (and copies) from the texts inside each part: the innermost part that holds the text.
   for (const Label &label : labels) {
      int best = -1;
      for (size_t k = 0; k < found.size (); ++k) {
         const Loop &l = loops[static_cast<size_t> (found[k].loop)];
         if (inside (label.at, l.pts) && (best < 0 || l.area < loops[static_cast<size_t> (found[static_cast<size_t> (best)].loop)].area)) {
            best = static_cast<int> (k);
         }
      }
      if (best >= 0 && found[static_cast<size_t> (best)].name.empty ()) {
         auto [name, count] = nameAndCount (label.text);
         if (!name.empty ()) {
            found[static_cast<size_t> (best)].name = name;
            found[static_cast<size_t> (best)].count = count;
         }
      }
   }

   // Marks (bend lines...): to the innermost part their middle lies on.
   for (const Chain &m : marks) {
      // The point halfway along it.
      double total = 0.0;
      for (size_t k = 1; k < m.pts.size (); ++k) {
         total += dist (m.pts[k - 1], m.pts[k]);
      }
      Pt mid = m.pts.front ();
      double walked = 0.0;
      for (size_t k = 1; k < m.pts.size (); ++k) {
         const double d = dist (m.pts[k - 1], m.pts[k]);
         if (walked + d >= total / 2.0 && d > 0.0) {
            const double t = (total / 2.0 - walked) / d;
            mid = Pt {m.pts[k - 1].first + t * (m.pts[k].first - m.pts[k - 1].first), m.pts[k - 1].second + t * (m.pts[k].second - m.pts[k - 1].second)};
            break;
         }
         walked += d;
      }
      int best = -1;
      for (size_t k = 0; k < found.size (); ++k) {
         const Loop &l = loops[static_cast<size_t> (found[k].loop)];
         if (inside (mid, l.pts) && (best < 0 || l.area < loops[static_cast<size_t> (found[static_cast<size_t> (best)].loop)].area)) {
            best = static_cast<int> (k);
         }
      }
      if (best < 0) {
         ++result.strayMarks;
         continue;
      }
      Ring r;
      for (const Pt &p : m.pts) {
         r.push_back (Point {static_cast<i64> (std::llround (p.first * scale)), static_cast<i64> (std::llround (-p.second * scale))});
      }
      if (m.closed) {
         r.push_back (r.front ());
      }
      found[static_cast<size_t> (best)].marks.push_back (std::move (r));
      found[static_cast<size_t> (best)].folds.push_back (m.fold);
      ++result.markLines;
   }

   // ---- 5. Normalise, merge identical parts, name the rest
   std::sort (found.begin (), found.end (), [&] (const Found &a, const Found &b) {
      const Loop &la = loops[static_cast<size_t> (a.loop)], &lb = loops[static_cast<size_t> (b.loop)];
      return la.maxY != lb.maxY ? la.maxY > lb.maxY : la.minX < lb.minX; // reading order: top to bottom, left to right
   });
   const i64 sameTol = std::max<i64> (2, static_cast<i64> (options.joinTolerance * Config::SCALE));
   int unnamed = 0;
   for (Found &f : found) {
      const Box box = Geometry::boundingBox (f.shape.outer);
      f.shape = Geometry::translatePoly (f.shape, -box.min_x, -box.min_y);
      for (Ring &m : f.marks) {
         for (Point &q : m) {
            q.x -= box.min_x;
            q.y -= box.min_y;
         }
      }
      Geometry::normalize (f.shape);
      if (f.shape.IsPolygonEmpty ()) {
         continue;
      }
      auto same = std::find_if (result.parts.begin (), result.parts.end (), [&] (const Part &p) {
         return (f.name.empty () || p.id == f.name) && sameShape (p.shape, f.shape, sameTol) && p.marks.size () == f.marks.size ();
      });
      if (same != result.parts.end () && (f.name.empty () || same->id == f.name)) {
         same->copies += f.count;
         continue;
      }
      Part part;
      part.shape = std::move (f.shape);
      part.copies = f.count;
      part.marks = std::move (f.marks);
      if (std::any_of (f.folds.begin (), f.folds.end (), [] (double a) { return a != 0.0; })) {
         part.bendAngles = std::move (f.folds);
      }
      part.id = f.name.empty () ? baseName + "_" + std::to_string (++unnamed) : f.name;
      // Names must be unique.
      for (int n = 2; std::any_of (result.parts.begin (), result.parts.end (), [&] (const Part &p) { return p.id == part.id; }); ++n) {
         part.id = (f.name.empty () ? baseName : f.name) + "_" + std::to_string (n);
      }
      result.parts.push_back (std::move (part));
   }
   return result;
}

// ---------------------------------------------------------------------------------- bend layers

double layerBendAngle (const std::string &layer)
{
   std::string l;
   for (unsigned char c : layer) {
      l += static_cast<char> (std::tolower (c));
   }
   bool bend = false;
   for (const char *w : {"bend", "fold", "pleg", "plieg", "dobl", "bieg", "kant", "pliage", "\xe6\x8a\x98\xe5\xbc\xaf" /* 折弯 */}) {
      bend = bend || l.find (w) != std::string::npos;
   }
   if (!bend) {
      return 0.0;
   }
   bool down = false, up = false;
   for (const char *w : {"down", "abajo", "unten", "bas", "dn", "\xe4\xb8\x8b" /* 下 */}) {
      down = down || l.find (w) != std::string::npos;
   }
   for (const char *w : {"up", "arriba", "oben", "haut", "\xe4\xb8\x8a" /* 上 */}) {
      up = up || l.find (w) != std::string::npos;
   }
   // The angle, when the name gives it: BEND_UP_45, PLIEGUE_ABAJO_135, FOLD 30DEG... A bare number
   // (BEND2) may be a count, so it is taken only with a direction or a unit after it.
   double angle = 90.0;
   auto digit = [&l] (size_t k) { return k < l.size () && std::isdigit (static_cast<unsigned char> (l[k])); };
   for (size_t i = 0; i < l.size ();) {
      if (!digit (i)) {
         ++i;
         continue;
      }
      std::string digits;
      while (digit (i)) {
         digits += l[i++];
      }
      if (i + 1 < l.size () && (l[i] == '.' || l[i] == ',') && digit (i + 1)) {
         digits += '.';
         ++i;
         while (digit (i)) {
            digits += l[i++];
         }
      }
      size_t u = i;
      while (u < l.size () && l[u] == ' ') {
         ++u;
      }
      const std::string rest = l.substr (u, 4);
      const bool unit = rest.rfind ("deg", 0) == 0 || rest.rfind ("grad", 0) == 0 || rest.rfind ("\xc2\xb0", 0) == 0
                        || rest.rfind ("\xc2\xba", 0) == 0
                        || (rest.rfind ("d", 0) == 0 && !(u + 1 < l.size () && std::isalpha (static_cast<unsigned char> (l[u + 1]))));
      if (!(down || up || unit)) {
         continue;
      }
      const double v = std::atof (digits.c_str ());
      if (v > 0.0 && v < 180.0) {
         angle = v;
      }
   }
   return down ? -angle : angle;
}

std::string bendLayerName (double angle)
{
   if (angle == 0.0) {
      return "MARK";
   }
   char buf[48];
   const double a = std::round (std::fabs (angle) * 10.0) / 10.0;
   if (a == std::floor (a)) {
      std::snprintf (buf, sizeof buf, "BEND_%s_%.0f", angle > 0.0 ? "UP" : "DOWN", a);
   } else {
      std::snprintf (buf, sizeof buf, "BEND_%s_%.1f", angle > 0.0 ? "UP" : "DOWN", a);
   }
   return buf;
}

// ---------------------------------------------------------------------------------------- writer

void DxfWriter::addLayer (const std::string &name, int color)
{
   layers_.emplace_back (name, color);
}

namespace
{
   std::string num (double v)
   {
      char buf[48];
      std::snprintf (buf, sizeof buf, "%.4f", std::fabs (v) < 5e-5 ? 0.0 : v);
      return buf;
   }
} // namespace

void DxfWriter::addPolyline (const std::string &layer, const std::vector<std::pair<double, double>> &points, bool closed)
{
   if (points.size () < 2) {
      return;
   }
   std::string &e = entities_;
   e += "0\nPOLYLINE\n8\n" + layer + "\n66\n1\n10\n0.0\n20\n0.0\n30\n0.0\n70\n" + (closed ? "1" : "0") + "\n";
   for (const auto &p : points) {
      e += "0\nVERTEX\n8\n" + layer + "\n10\n" + num (p.first) + "\n20\n" + num (p.second) + "\n30\n0.0\n";
   }
   e += "0\nSEQEND\n8\n" + layer + "\n";
}

void DxfWriter::addText (const std::string &layer, double x, double y, double height, const std::string &text, double rotationDeg)
{
   entities_ += "0\nTEXT\n8\n" + layer + "\n10\n" + num (x) + "\n20\n" + num (y) + "\n30\n0.0\n40\n" + num (height) + "\n1\n" + text
                + "\n50\n" + num (rotationDeg) + "\n";
}

std::string DxfWriter::str () const
{
   std::string out = "0\nSECTION\n2\nHEADER\n9\n$ACADVER\n1\nAC1009\n9\n$INSUNITS\n70\n4\n0\nENDSEC\n";
   out += "0\nSECTION\n2\nTABLES\n0\nTABLE\n2\nLAYER\n70\n" + std::to_string (layers_.size ()) + "\n";
   for (const auto &l : layers_) {
      out += "0\nLAYER\n2\n" + l.first + "\n70\n0\n62\n" + std::to_string (l.second) + "\n6\nCONTINUOUS\n";
   }
   out += "0\nENDTAB\n0\nENDSEC\n";
   out += "0\nSECTION\n2\nENTITIES\n" + entities_ + "0\nENDSEC\n0\nEOF\n";
   return out;
}

} // namespace nestalis

// ------------------------------------------------------------------------------- flat patterns

namespace nestalis
{

std::string flatPatternsDxf (const std::vector<Part> &parts, const FlatPatternDxfOptions &options)
{
   const double S = static_cast<double> (Config::SCALE);
   DxfWriter dxf;
   dxf.addLayer ("CUT", 7);
   dxf.addLayer ("HOLES", 4);
   if (options.names) {
      dxf.addLayer ("NAMES", 3);
   }
   std::vector<std::string> layers;
   for (const Part &p : parts) {
      for (size_t i = 0; i < p.marks.size (); ++i) {
         const std::string name = bendLayerName (p.bendAngle (i));
         if (std::find (layers.begin (), layers.end (), name) == layers.end ()) {
            layers.push_back (name);
            dxf.addLayer (name, p.bendAngle (i) > 0.0 ? 1 : p.bendAngle (i) < 0.0 ? 5 : 2);
         }
      }
   }
   double ox = 0.0;
   for (const Part &p : parts) {
      if (p.shape.outer.size () < 3) {
         continue;
      }
      const Box b = Geometry::boundingBox (p.shape.outer);
      const double w = static_cast<double> (b.max_x - b.min_x) / S, h = static_cast<double> (b.max_y - b.min_y) / S;
      // Y up, as in CAD: the part looks as on the screen.
      auto at = [&] (const Point &q) {
         return std::make_pair (ox + static_cast<double> (q.x - b.min_x) / S, static_cast<double> (b.max_y - q.y) / S);
      };
      auto pts = [&] (const Ring &r) {
         std::vector<std::pair<double, double>> out;
         for (size_t i = 0; i < r.size (); ++i) {
            if (i + 1 == r.size () && r.size () > 1 && r[i] == r.front ()) {
               break;
            }
            out.push_back (at (r[i]));
         }
         return out;
      };
      const auto outer = pts (p.shape.outer);
      dxf.addPolyline ("CUT", outer);
      std::vector<std::vector<std::pair<double, double>>> rings {outer};
      for (const Ring &hole : p.shape.holes) {
         rings.push_back (pts (hole));
         dxf.addPolyline ("HOLES", rings.back ());
      }
      for (size_t i = 0; i < p.marks.size (); ++i) {
         const Ring &m = p.marks[i];
         if (m.size () < 2) {
            continue;
         }
         const std::string layer = bendLayerName (p.bendAngle (i));
         dxf.addPolyline (layer, pts (m), m.size () > 2 && m.front () == m.back ());
         const double angle = p.bendAngle (i);
         if (options.notes && angle != 0.0) {
            const auto a = at (m.front ()), c = at (m.back ());
            double rot = std::atan2 (c.second - a.second, c.first - a.first) * 180.0 / M_PI;
            if (rot > 90.0) {
               rot -= 180.0;
            } else if (rot <= -90.0) {
               rot += 180.0;
            }
            char text[64];
            std::snprintf (text, sizeof text, "%s %g%%%%d", angle > 0.0 ? "UP" : "DOWN", std::round (std::fabs (angle) * 10.0) / 10.0);
            const double th = std::clamp (0.03 * std::max (w, h), 2.0, 8.0);
            const double r = rot * M_PI / 180.0;
            // Just beside the line's middle, along it.
            const double mx = (a.first + c.first) / 2.0 - std::sin (r) * th * 0.4, my = (a.second + c.second) / 2.0 + std::cos (r) * th * 0.4;
            dxf.addText (layer, mx, my, th, text, rot);
         }
      }
      if (options.names && !p.id.empty ()) {
         // Where there is most room on the part: the point of a grid farthest from its edges.
         auto inRing = [] (const std::vector<std::pair<double, double>> &r, double x, double y) {
            bool in = false;
            for (size_t i = 0, j = r.size () - 1; i < r.size (); j = i++) {
               if (((r[i].second > y) != (r[j].second > y))
                   && (x < (r[j].first - r[i].first) * (y - r[i].second) / (r[j].second - r[i].second) + r[i].first)) {
                  in = !in;
               }
            }
            return in;
         };
         double bestRoom = -1.0, bx = 0.0, by = 0.0;
         for (int gx = 1; gx < 24; ++gx) {
            for (int gy = 1; gy < 24; ++gy) {
               const double x = ox + w * gx / 24.0, y = h * gy / 24.0;
               bool material = inRing (outer, x, y);
               for (size_t k = 1; k < rings.size () && material; ++k) {
                  material = !inRing (rings[k], x, y);
               }
               if (!material) {
                  continue;
               }
               double room = 1e300;
               for (const auto &r : rings) {
                  for (size_t i = 0, j = r.size () - 1; i < r.size (); j = i++) {
                     const double ex = r[i].first - r[j].first, ey = r[i].second - r[j].second;
                     const double len2 = ex * ex + ey * ey;
                     const double t = len2 > 0.0 ? std::clamp (((x - r[j].first) * ex + (y - r[j].second) * ey) / len2, 0.0, 1.0) : 0.0;
                     room = std::min (room, std::hypot (x - r[j].first - t * ex, y - r[j].second - t * ey));
                  }
               }
               if (room > bestRoom) {
                  bestRoom = room;
                  bx = x;
                  by = y;
               }
            }
         }
         if (bestRoom > 0.5) {
            // "x4" after the name gives the copies; a name that already ends so ("Tray 300x200x40")
            // takes its own count, even of 1, so it is not read as 40 copies of "Tray 300x200".
            auto endsInCount = [] (const std::string &n) {
               size_t k = n.size ();
               while (k > 0 && std::isdigit (static_cast<unsigned char> (n[k - 1]))) {
                  --k;
               }
               if (k == n.size ()) {
                  return false;
               }
               while (k > 0 && n[k - 1] == ' ') {
                  --k;
               }
               return (k > 0 && (n[k - 1] == 'x' || n[k - 1] == 'X')) || (k > 1 && n.compare (k - 2, 2, "\xc3\x97") == 0);
            };
            const std::string name = p.copies > 1 || endsInCount (p.id) ? p.id + " x" + std::to_string (std::max (1, p.copies)) : p.id;
            const double len = static_cast<double> (std::max<size_t> (1, name.size ()));
            const double th = std::clamp (std::min (bestRoom * 0.8, 1.6 * bestRoom / (0.6 * len)), 0.5, 20.0);
            // The insertion point (its bottom left) stays on the part.
            dxf.addText ("NAMES", bx - std::min (0.3 * th * len, 0.9 * bestRoom), by - std::min (0.5 * th, 0.9 * bestRoom), th, name);
         }
      }
      ox += w + options.gap;
   }
   return dxf.str ();
}

} // namespace nestalis
