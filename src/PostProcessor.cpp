#include "nestalis/PostProcessor.hpp"
#include "nestalis/io/DxfImport.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <initializer_list>
#include <set>

namespace nestalis
{
namespace
{
std::function<std::string (const std::string &)> &commentTranslator ()
{
   static std::function<std::string (const std::string &)> f;
   return f;
}

/// A comment text in the user's language, with %1, %2… replaced by the arguments.
std::string say (const char *spanish, std::initializer_list<std::string> args = {})
{
   std::string text = commentTranslator () ? commentTranslator () (spanish) : std::string (spanish);
   int n = 1;
   for (const std::string &a : args) {
      const std::string key = "%" + std::to_string (n++);
      for (size_t at = text.find (key); at != std::string::npos; at = text.find (key, at + a.size ())) {
         text.replace (at, key.size (), a);
      }
   }
   return text;
}

double dist (const CutPoint &a, const CutPoint &b)
{
   return std::hypot (a.x - b.x, a.y - b.y);
}

/// Comments for controls that only take plain ASCII: accents off, the rest dropped.
std::string ascii (const std::string &text)
{
   static const std::pair<const char *, const char *> map[] = {
      {"á", "a"}, {"é", "e"}, {"í", "i"}, {"ó", "o"}, {"ú", "u"}, {"ü", "u"}, {"ñ", "n"}, {"Á", "A"}, {"É", "E"}, {"Í", "I"},
      {"Ó", "O"}, {"Ú", "U"}, {"Ü", "U"}, {"Ñ", "N"}, {"ç", "c"}, {"Ç", "C"}, {"·", "-"}, {"×", "x"}, {"º", "o"}, {"ª", "a"},
      {"€", "EUR"}, {"²", "2"}, {"³", "3"}, {"Ø", "D"}, {"°", " deg"}, {"ä", "ae"}, {"ö", "oe"}, {"ß", "ss"},
      {"Ä", "Ae"}, {"Ö", "Oe"}, {"à", "a"}, {"â", "a"}, {"è", "e"}, {"ê", "e"}, {"ë", "e"}, {"î", "i"}, {"ï", "i"}, {"ô", "o"},
      {"ù", "u"}, {"û", "u"}, {"œ", "oe"}, {"À", "A"}, {"È", "E"}, {"’", "'"}, {"«", "\""}, {"»", "\""}, {"„", "\""}, {"“", "\""}, {"”", "\""},
   };
   std::string out;
   for (size_t i = 0; i < text.size ();) {
      bool done = false;
      for (const auto &m : map) {
         const size_t n = std::char_traits<char>::length (m.first);
         if (text.compare (i, n, m.first) == 0) {
            out += m.second;
            i += n;
            done = true;
            break;
         }
      }
      if (done) {
         continue;
      }
      const unsigned char c = static_cast<unsigned char> (text[i]);
      if (c < 0x80) {
         out += (c == '(' || c == ')') ? ' ' : static_cast<char> (c); // no brackets inside a comment
      }
      ++i;
   }
   return out;
}

void replaceAll (std::string &s, const std::string &from, const std::string &to)
{
   for (size_t at = s.find (from); at != std::string::npos; at = s.find (from, at + to.size ())) {
      s.replace (at, from.size (), to);
   }
}

/// "G1" -> "G01", "M3 S100" -> "M03 S100": letters G and M followed by one digit get a zero.
std::string twoDigits (const std::string &line)
{
   std::string out;
   for (size_t i = 0; i < line.size (); ++i) {
      out += line[i];
      const bool word = (line[i] == 'G' || line[i] == 'M') && (i == 0 || line[i - 1] == ' ');
      if (word && i + 1 < line.size () && std::isdigit (static_cast<unsigned char> (line[i + 1]))
          && (i + 2 >= line.size () || !std::isdigit (static_cast<unsigned char> (line[i + 2])))) {
         out += '0';
      }
   }
   return out;
}

std::string withCrlf (const std::string &text)
{
   std::string out;
   out.reserve (text.size () + text.size () / 20);
   for (char c : text) {
      if (c == '\n') {
         out += '\r';
      }
      out += c;
   }
   return out;
}

/// Arcs written with R cannot pass half a turn without ambiguity: those are split in the middle.
std::vector<PostProcessor::Move> halveWideArcs (const std::vector<PostProcessor::Move> &moves, CutPoint from)
{
   std::vector<PostProcessor::Move> out;
   for (const PostProcessor::Move &m : moves) {
      if (m.arc) {
         const double a0 = std::atan2 (from.y - m.centre.y, from.x - m.centre.x);
         const double a1 = std::atan2 (m.to.y - m.centre.y, m.to.x - m.centre.x);
         double sweep = m.arc == 3 ? a1 - a0 : a0 - a1;
         while (sweep <= 0.0) {
            sweep += 2 * 3.14159265358979323846;
         }
         if (sweep > 3.14159265358979323846 - 1e-6) {
            const double r = std::hypot (from.x - m.centre.x, from.y - m.centre.y);
            const double mid = a0 + (m.arc == 3 ? 0.5 : -0.5) * sweep;
            PostProcessor::Move half = m;
            half.to = CutPoint {m.centre.x + r * std::cos (mid), m.centre.y + r * std::sin (mid)};
            out.push_back (half);
         }
      }
      out.push_back (m);
      from = m.to;
   }
   return out;
}
} // namespace

std::vector<PostProcessor::Move> PostProcessor::fitArcs (const std::vector<CutPoint> &p, double tolerance)
{
   std::vector<Move> out;
   const size_t n = p.size ();
   size_t i = 0;
   while (i + 1 < n) {
      size_t best = 0;
      CutPoint bestCentre {};
      int bestDir = 0;
      for (size_t j = i + 3; j < n; ++j) {
         // Circle through the first, middle and last point.
         const CutPoint a = p[i], b = p[(i + j) / 2], c = p[j];
         const double d = 2.0 * (a.x * (b.y - c.y) + b.x * (c.y - a.y) + c.x * (a.y - b.y));
         if (std::abs (d) < 1e-9) {
            break; // in a line
         }
         const double a2 = a.x * a.x + a.y * a.y, b2 = b.x * b.x + b.y * b.y, c2 = c.x * c.x + c.y * c.y;
         const CutPoint o {(a2 * (b.y - c.y) + b2 * (c.y - a.y) + c2 * (a.y - b.y)) / d, (a2 * (c.x - b.x) + b2 * (a.x - c.x) + c2 * (b.x - a.x)) / d};
         const double r = dist (o, a);
         if (r < 0.2 || r > 5000.0) {
            break;
         }
         // Every point, and the middle of every chord, on the circle; always turning the same way.
         bool ok = true;
         int dir = 0;
         double sweep = 0.0;
         for (size_t k = i; k < j && ok; ++k) {
            const CutPoint m {(p[k].x + p[k + 1].x) / 2, (p[k].y + p[k + 1].y) / 2};
            ok = std::abs (dist (o, p[k + 1]) - r) <= tolerance && std::abs (dist (o, m) - r) <= tolerance;
            const double cross = (p[k].x - o.x) * (p[k + 1].y - o.y) - (p[k].y - o.y) * (p[k + 1].x - o.x);
            const double dot = (p[k].x - o.x) * (p[k + 1].x - o.x) + (p[k].y - o.y) * (p[k + 1].y - o.y);
            const int s = cross > 0 ? 3 : 2;
            if (dir == 0) {
               dir = s;
            }
            ok = ok && s == dir && std::abs (cross) > 1e-12;
            sweep += std::atan2 (std::abs (cross), dot);
         }
         if (!ok || sweep > 350.0 * 3.14159265358979323846 / 180.0) {
            break;
         }
         best = j;
         bestCentre = o;
         bestDir = dir;
      }
      if (best > 0) {
         out.push_back (Move {p[best], bestDir, bestCentre});
         i = best;
      } else {
         out.push_back (Move {p[i + 1], 0, {}});
         ++i;
      }
   }
   return out;
}

std::string PostProcessor::write (const std::vector<CutSheetPlan> &sheets, const CutParams &params, double sheetHeight, const std::string &title,
                                  const std::vector<std::vector<std::string>> *names, const JobInfo *job) const
{
   std::string out;
   char buf[200];
   auto num = [&] (double v) {
      std::snprintf (buf, sizeof buf, "%.*f", decimals, std::fabs (v) < 0.5 * std::pow (10.0, -decimals) ? 0.0 : v);
      std::string s (buf);
      if (trimZeros && s.find ('.') != std::string::npos) {
         while (!s.empty () && s.back () == '0') {
            s.pop_back ();
         }
         if (!s.empty () && s.back () == '.') {
            s.pop_back ();
         }
      }
      return s;
   };
   auto machine = [&] (const CutPoint &p) { return CutPoint {p.x, flipY ? sheetHeight - p.y : p.y}; };
   // The cutting power: full, or what the cutting table says for this material (CutParams::power).
   const int cutPower = std::clamp (params.power, 1, 100);
   const int full = static_cast<int> (std::lround (cutPower / 100.0 * powerScale));
   std::string backToCutting = afterMarks;
   if (cutPower != 100) {
      replaceAll (backToCutting, "100 %", std::to_string (cutPower) + " %");
   }
   const int markPower = static_cast<int> (std::lround (std::clamp (params.markPower, 0, 100) / 100.0 * powerScale));

   if (dialect == Dialect::Dxf) {
      // The contours themselves: the lead-in (from the pierce to the contour) is left out, the
      // micro-joints and common lines are drawn whole: the control puts its own.
      DxfWriter dxf;
      dxf.addLayer ("PARTS", 7);
      dxf.addLayer ("HOLES", 4);
      dxf.addLayer ("ENGRAVING", 3);
      dxf.addLayer ("REMNANT", 1);
      dxf.addLayer ("SKELETON", 6);
      auto xy = [&] (const CutPoint &p) {
         const CutPoint m = machine (p);
         return std::make_pair (m.x, m.y);
      };
      for (const CutSheetPlan &plan : sheets) {
         for (const auto &stroke : plan.marks) {
            std::vector<std::pair<double, double>> pts;
            for (const CutPoint &p : stroke) {
               pts.push_back (xy (p));
            }
            const bool closed = stroke.size () > 2 && std::hypot (stroke.front ().x - stroke.back ().x, stroke.front ().y - stroke.back ().y) < 1e-6;
            if (closed) {
               pts.pop_back ();
            }
            dxf.addPolyline ("ENGRAVING", pts, closed);
         }
         for (const CutContour &c : plan.contours) {
            if (c.path.size () < 2) {
               continue;
            }
            std::vector<std::pair<double, double>> pts;
            if (c.item < 0) {
               for (const CutPoint &p : c.path) {
                  pts.push_back (xy (p));
               }
               dxf.addPolyline (c.item == -2 ? "SKELETON" : "REMNANT", pts, false);
               continue;
            }
            const size_t first = c.path.size () > 3 ? 1 : 0; // after the lead-in
            for (size_t k = first; k < c.path.size (); ++k) {
               pts.push_back (xy (c.path[k]));
            }
            if (pts.size () > 2 && std::hypot (pts.front ().first - pts.back ().first, pts.front ().second - pts.back ().second) < 1e-6) {
               pts.pop_back ();
            }
            // Where the micro-joints were, an edge has extra points in a straight line: one edge again.
            for (bool again = true; again && pts.size () > 3;) {
               again = false;
               for (size_t k = 0; k < pts.size () && pts.size () > 3; ++k) {
                  const auto &a = pts[(k + pts.size () - 1) % pts.size ()];
                  const auto &b = pts[k];
                  const auto &c2 = pts[(k + 1) % pts.size ()];
                  const double cross = (b.first - a.first) * (c2.second - a.second) - (b.second - a.second) * (c2.first - a.first);
                  const double dot = (b.first - a.first) * (c2.first - b.first) + (b.second - a.second) * (c2.second - b.second);
                  if (std::fabs (cross) < 1e-6 && dot >= 0.0) {
                     pts.erase (pts.begin () + static_cast<long> (k));
                     again = true;
                     break;
                  }
               }
            }
            dxf.addPolyline (c.hole < 0 ? "PARTS" : "HOLES", pts, true);
         }
      }
      return dxf.str ();
   }

   if (dialect == Dialect::Hpgl) {
      // HP-GL: 40 plotter units per mm; pen 1 cuts, pen 2 marks; Y from the bottom.
      auto pu = [&] (const CutPoint &p) {
         const CutPoint m = machine (p);
         return std::to_string (std::lround (m.x * 40.0)) + "," + std::to_string (std::lround (m.y * 40.0));
      };
      out += "IN;\n";
      for (const CutSheetPlan &plan : sheets) {
         if (!plan.marks.empty ()) {
            out += "SP2;\n";
            for (const auto &stroke : plan.marks) {
               out += "PU" + pu (stroke.front ()) + ";\nPD";
               for (size_t k = 1; k < stroke.size (); ++k) {
                  out += (k > 1 ? "," : "") + pu (stroke[k]);
               }
               out += ";\n";
            }
         }
         out += "SP1;\n";
         for (const CutContour &c : plan.contours) {
            if (c.path.empty ()) {
               continue;
            }
            for (const CutPoint &p : c.approach) {
               out += "PU" + pu (p) + ";\n";
            }
            out += "PU" + pu (c.path[0]) + ";\n";
            // Runs with the knife down (cutting) or up (micro-joints, common lines).
            size_t k = 1;
            while (k < c.path.size ()) {
               const bool on = k >= c.cutting.size () || c.cutting[k] == 1;
               std::string run = on ? "PD" : "PU";
               size_t q = k;
               for (; q < c.path.size () && (q >= c.cutting.size () || c.cutting[q] == 1) == on; ++q) {
                  run += (q > k ? "," : "") + pu (c.path[q]);
               }
               out += run + ";\n";
               k = q;
            }
            out += "PU;\n";
         }
      }
      out += "PU0,0;\nSP0;\n";
      return crlf ? withCrlf (out) : out;
   }

   if (dialect == Dialect::Essi) {
      // ESSI: codes and incremental moves in whole units. Positions are rounded on the grid of
      // units and each move is the difference, so that rounding never adds up along the program.
      const double unitMm = std::max (1e-6, essiUnit * (inches ? 25.4 : 1.0));
      long long gx = 0, gy = 0; // where the head is, in units
      auto grid = [&] (double v) { return std::llround (v / unitMm); };
      auto sgn = [] (long long v) { return (v < 0 ? "-" : "+") + std::to_string (v < 0 ? -v : v); };
      int sheetNo = 0;
      auto essiFill = [&] (std::string s) {
         replaceAll (s, "{power}", std::to_string (full));
         replaceAll (s, "{program}", std::to_string (programNumber));
         replaceAll (s, "{ms}", std::to_string (std::lround (params.pierceSeconds * 1000.0)));
         replaceAll (s, "{cs}", std::to_string (std::lround (params.pierceSeconds * 100.0)));
         replaceAll (s, "{s}", num (params.pierceSeconds));
         replaceAll (s, "{feed}", std::to_string (std::lround (params.feed * (inches ? 1.0 / 25.4 : 1.0))));
         replaceAll (s, "{kerf}", std::to_string (grid (params.kerf)));
         replaceAll (s, "{sheet}", std::to_string ((job ? job->firstSheet : 1) + sheetNo));
         replaceAll (s, "{sheets}", std::to_string (job && job->totalSheets > 0 ? job->totalSheets : static_cast<int> (sheets.size ())));
         if (job) {
            replaceAll (s, "{thickness}", num (job->thickness));
            replaceAll (s, "{material}", ascii (job->material));
         }
         return s;
      };
      auto line = [&] (const std::string &s) {
         if (!s.empty ()) {
            out += s;
            out += '\n';
         }
      };
      auto lines = [&] (const std::vector<std::string> &v) {
         for (const std::string &s : v) {
            line (essiFill (s));
         }
      };
      auto to = [&] (const CutPoint &p) { // a straight move to a point of the plan
         const CutPoint m = machine (p);
         const long long x = grid (m.x), y = grid (m.y);
         if (x != gx || y != gy) {
            line (sgn (x - gx) + sgn (y - gy));
         }
         gx = x;
         gy = y;
      };
      auto rapidTo = [&] (const CutPoint &p) {
         const CutPoint m = machine (p);
         if (grid (m.x) == gx && grid (m.y) == gy) {
            return;
         }
         line ("5");
         to (p);
         line ("6");
      };
      lines (programStart);
      lines (setup);
      for (size_t s = 0; s < sheets.size (); ++s) {
         const CutSheetPlan &plan = sheets[s];
         sheetNo = static_cast<int> (s);
         lines (sheetStart);
         for (const auto &stroke : plan.marks) {
            rapidTo (stroke.front ());
            line (essiFill (markOn));
            for (size_t k = 1; k < stroke.size (); ++k) {
               to (stroke[k]);
            }
            line (essiFill (markOff.empty () ? beamOff : markOff));
         }
         if (!plan.marks.empty ()) {
            line (essiFill (backToCutting));
         }
         for (const CutContour &c : plan.contours) {
            if (c.path.empty ()) {
               continue;
            }
            for (const CutPoint &p : c.approach) {
               rapidTo (p);
            }
            rapidTo (c.path[0]);
            lines (c.hole >= 0 && !holeStart.empty () ? holeStart : contourStart);
            if (machineKerf) {
               line (essiFill (kerfOn));
            }
            line (essiFill (beamOn));
            if (pierceDwell && params.pierceSeconds > 0.0) {
               line (essiFill (dwell));
            }
            bool beam = true;
            size_t k = 1;
            while (k < c.path.size ()) {
               const char state = k >= c.cutting.size () ? 1 : c.cutting[k];
               size_t end = k;
               while (end + 1 < c.path.size () && (end + 1 >= c.cutting.size () ? 1 : c.cutting[end + 1]) == state) {
                  ++end;
               }
               const bool on = state == 1;
               if (on != beam) {
                  line (essiFill (on ? beamOn : beamOff));
                  beam = on;
               }
               if (state == 2) {
                  line ("5");
                  for (size_t q = k; q <= end; ++q) {
                     to (c.path[q]);
                  }
                  line ("6");
               } else {
                  std::vector<CutPoint> run;
                  run.push_back (machine (c.path[k - 1]));
                  for (size_t q = k; q <= end; ++q) {
                     run.push_back (machine (c.path[q]));
                  }
                  const std::vector<Move> moves = arcs ? fitArcs (run, std::max (arcTolerance, unitMm)) : [&] {
                     std::vector<Move> straight;
                     for (size_t q = 1; q < run.size (); ++q) {
                        straight.push_back (Move {run[q], 0, {}});
                     }
                     return straight;
                  }();
                  for (const Move &m : moves) {
                     const long long x = grid (m.to.x), y = grid (m.to.y);
                     if (m.arc) {
                        const long long cx = grid (m.centre.x), cy = grid (m.centre.y);
                        line (sgn (x - gx) + sgn (y - gy) + sgn (cx - gx) + sgn (cy - gy) + (m.arc == 2 ? "-" : "+"));
                     } else if (x != gx || y != gy) {
                        line (sgn (x - gx) + sgn (y - gy));
                     }
                     gx = x;
                     gy = y;
                  }
               }
               k = end + 1;
            }
            if (beam) {
               line (essiFill (beamOff));
            }
            if (machineKerf) {
               line (essiFill (kerfOff));
            }
            lines (c.hole >= 0 && !holeEnd.empty () ? holeEnd : contourEnd);
         }
         if (gx != 0 || gy != 0) {
            line ("5");
            line (sgn (-gx) + sgn (-gy));
            line ("6");
            gx = gy = 0;
         }
         lines (sheetEnd);
         if (s + 1 < sheets.size ()) {
            line (essiFill (sheetChange));
         }
      }
      lines (programEnd);
      return crlf ? withCrlf (out) : out;
   }

   // ---- what the templates can say: {sheet} {part} {x}… (on top of {power} {program} {title} {rpm})
   struct Context {
      int sheet {0};
      std::string part;
      int item {0}, hole {0};
      std::string kind;
      CutPoint at;
      double feed {0.0};
   } ctx;
   const int firstSheet = job ? job->firstSheet : 1;
   const int sheetCount = job && job->totalSheets > 0 ? job->totalSheets : static_cast<int> (sheets.size ()) + firstSheet - 1;
   const double unitScale = inches ? 1.0 / 25.4 : 1.0; // mm -> the program's unit
   int lineNo = lineStart;
   auto fill = [&] (std::string s) {
      if (s.find ('{') == std::string::npos) {
         return s;
      }
      replaceAll (s, "{power}", std::to_string (full));
      replaceAll (s, "{program}", std::to_string (programNumber));
      replaceAll (s, "{title}", asciiComments ? ascii (title) : title);
      replaceAll (s, "{rpm}", std::to_string (spindleRpm));
      replaceAll (s, "{sheet}", std::to_string (firstSheet + ctx.sheet));
      replaceAll (s, "{sheets}", std::to_string (sheetCount));
      replaceAll (s, "{part}", asciiComments ? ascii (ctx.part) : ctx.part);
      replaceAll (s, "{item}", std::to_string (ctx.item));
      replaceAll (s, "{hole}", std::to_string (ctx.hole));
      replaceAll (s, "{kind}", ctx.kind);
      if (s.find ("{x}") != std::string::npos || s.find ("{y}") != std::string::npos) {
         const CutPoint m = machine (ctx.at);
         replaceAll (s, "{x}", num (m.x * unitScale));
         replaceAll (s, "{y}", num (m.y * unitScale));
      }
      replaceAll (s, "{feed}", num ((ctx.feed > 0.0 ? ctx.feed : params.feed) * unitScale));
      replaceAll (s, "{kerf}", num (params.kerf * unitScale));
      replaceAll (s, "{s}", num (params.pierceSeconds));
      replaceAll (s, "{ms}", std::to_string (std::lround (params.pierceSeconds * 1000.0)));
      replaceAll (s, "{cs}", std::to_string (std::lround (params.pierceSeconds * 100.0)));
      if (job) {
         replaceAll (s, "{material}", asciiComments ? ascii (job->material) : job->material);
         replaceAll (s, "{thickness}", num (job->thickness * unitScale));
         replaceAll (s, "{width}", num (job->sheetWidth * unitScale));
         replaceAll (s, "{height}", num ((job->sheetHeight > 0.0 ? job->sheetHeight : sheetHeight) * unitScale));
         replaceAll (s, "{date}", job->date);
      }
      return s;
   };
   const std::string sep = spaces ? " " : "";
   auto code = [&] (std::string s) {
      if (s.empty ()) {
         return;
      }
      if (twoDigitCodes) {
         s = twoDigits (s);
      }
      if (!spaces) {
         // Compact blocks: no spaces outside comments (the templates too, as they were typed).
         std::string t;
         int depth = 0;
         bool rest = false;
         for (char ch : s) {
            if (!rest && depth == 0 && ch == ';') {
               rest = true;
            }
            if (ch == '(') {
               ++depth;
            } else if (ch == ')') {
               depth = std::max (0, depth - 1);
            }
            if (ch != ' ' || depth > 0 || rest) {
               t += ch;
            }
         }
         s = t;
      }
      if (lineNumbers && s != "%" && s[0] != 'O') { // the program mark and number are not numbered
         std::string n = std::to_string (lineNo);
         if (static_cast<int> (n.size ()) < lineDigits) {
            n.insert (0, static_cast<size_t> (lineDigits) - n.size (), '0');
         }
         s = "N" + n + sep + s;
         lineNo += lineStep;
         if (lineWrap > 0 && lineNo > lineWrap) {
            lineNo = lineStart;
         }
      }
      out += s;
      out += '\n';
   };
   auto codes = [&] (const std::vector<std::string> &lines) {
      for (const std::string &s : lines) {
         code (fill (s));
      }
   };
   auto comment = [&] (const std::string &text) {
      const std::string t = asciiComments ? ascii (text) : text;
      return commentOpen + (commentClose.empty () && !commentOpen.empty () ? " " : "") + t + commentClose;
   };
   auto note = [&] (const std::string &text) { // a comment on a line of its own
      if (commentOpen.empty () && commentClose.empty ()) {
         return; // no comments
      }
      out += comment (text);
      out += '\n';
   };
   auto with = [&] (const std::string &codeText, const std::string &text) {
      return commentOpen.empty () && commentClose.empty () ? codeText : codeText + " " + comment (text);
   };
   auto remark = [&] (const std::string &text) { // a comment at the end of a line, if the control takes them
      return commentOpen.empty () && commentClose.empty () ? std::string () : " " + comment (text);
   };
   // A number written as a coordinate, a feed or a dwell: "X10." if the control wants the point.
   auto word = [&] (double v) {
      std::string s = num (v);
      if (decimalPoint && s.find ('.') == std::string::npos) {
         s += '.';
      }
      return s;
   };

   // ---- moves: every G0/G1/G2/G3 goes through here, in the program's units and mode
   int lastMotion = -1;
   bool known = false; // where the head is, as the program has written it
   double lastX = 0.0, lastY = 0.0; // rounded, in the program's unit (absolute)
   std::string lastXText, lastYText;
   const double step = std::pow (10.0, decimals);
   auto rounded = [&] (double v) { return std::round (v * step) / step; };
   auto motion = [&] (int g, const CutPoint &to, const Move *arc, const CutPoint &from, const std::string &tail, bool origin = false) {
      const double ux = rounded (to.x * unitScale), uy = rounded (to.y * unitScale);
      std::vector<std::string> ws;
      const bool newMotion = !modalCodes || g != lastMotion;
      std::string xText, yText;
      if (incremental) {
         xText = word (known ? ux - lastX : ux);
         yText = word (known ? uy - lastY : uy);
      } else {
         xText = num (to.x * unitScale);
         yText = num (to.y * unitScale);
         if (decimalPoint) {
            xText = word (to.x * unitScale);
            yText = word (to.y * unitScale);
         } else if (origin) {
            xText = yText = "0"; // back to the origin: "X0 Y0", as always
         }
      }
      bool writeX = true, writeY = true;
      if (modalCoordinates && known) {
         if (incremental) {
            writeX = std::fabs (ux - lastX) > 0.5 / step;
            writeY = std::fabs (uy - lastY) > 0.5 / step;
         } else {
            writeX = xText != lastXText;
            writeY = yText != lastYText;
         }
      }
      if (!writeX && !writeY && !arc) {
         return false; // nowhere to go (a feed waits for the next move)
      }
      if (newMotion) {
         ws.push_back ("G" + std::to_string (g));
      }
      if (writeX) {
         ws.push_back ("X" + xText);
      }
      if (writeY) {
         ws.push_back ("Y" + yText);
      }
      if (arc) {
         const CutPoint &c = arc->centre;
         if (arcCentre == ArcCentre::Radius) {
            ws.push_back ("R" + word (std::hypot (c.x - from.x, c.y - from.y) * unitScale));
         } else if (arcCentre == ArcCentre::Absolute) {
            ws.push_back ("I" + word (c.x * unitScale));
            ws.push_back ("J" + word (c.y * unitScale));
         } else {
            ws.push_back ("I" + word ((c.x - from.x) * unitScale));
            ws.push_back ("J" + word ((c.y - from.y) * unitScale));
         }
      }
      std::string line;
      for (const std::string &w : ws) {
         line += (line.empty () ? "" : sep) + w;
      }
      if (!tail.empty ()) {
         line += (line.empty () ? std::string () : (tail[0] == ' ' ? std::string () : sep)) + tail;
      }
      code (line);
      lastMotion = g;
      known = true;
      lastX = ux;
      lastY = uy;
      lastXText = xText;
      lastYText = yText;
      return true;
   };
   auto feedWord = [&] (double mmPerMin) { return "F" + word (mmPerMin * unitScale); };
   auto rapid = [&] (const CutPoint &plan) { motion (0, machine (plan), nullptr, {}, std::string ()); };
   // Z: a word of its own (routers), with the modal G if it changes.
   bool zKnown = false;
   double lastZ = 0.0; // rounded, in the program's unit
   auto zMove = [&] (int g, double zValue, const std::string &tail) {
      std::string line;
      if (!modalCodes || g != lastMotion) {
         line = "G" + std::to_string (g) + sep;
      }
      const double uz = rounded (zValue * unitScale);
      // Incremental: from the height before (the first one is where the program starts from).
      line += "Z" + (incremental && zKnown ? word (uz - lastZ) : word (zValue * unitScale));
      zKnown = true;
      lastZ = uz;
      if (!tail.empty ()) {
         line += (tail[0] == ' ' ? "" : sep) + tail;
      }
      code (line);
      lastMotion = g;
   };
   // The units and mode in the setup follow the options.
   auto setupLine = [&] (std::string s) {
      std::string outLine, token;
      auto flush = [&] {
         if (token.empty ()) {
            return;
         }
         std::string t = token;
         if (inches && (t == "G21" || t == "G71")) {
            t = t == "G21" ? "G20" : "G70";
         }
         if (incremental && t == "G90") {
            t = "G91";
         }
         outLine += t;
         token.clear ();
      };
      for (char c : s) {
         if (c == ' ') {
            flush ();
            outLine += c;
         } else {
            token += c;
         }
      }
      flush ();
      return outLine;
   };

   codes (programStart);
   double total = 0.0;
   for (const auto &s : sheets) {
      total += s.seconds;
   }
   note (title);
   std::snprintf (buf, sizeof buf, "%.0f", total / 60.0);
   note (say (sheets.size () == 1 ? "%1 sheet, estimated time %2 min" : "%1 sheets, estimated time %2 min", {std::to_string (sheets.size ()), buf}));
   note (say (inches ? "Units inches, origin at the bottom left corner of the sheet" : "Units mm, origin at the bottom left corner of the sheet"));
   if (machineKerf) {
      note (say ("Compensation on the machine: %1 with kerf %2 mm in its table", {kerfOn, num (params.kerf)}));
   } else if (params.kerf > 0.0) {
      note (say ("Path offset: kerf %1 mm, do not use G41/G42", {num (params.kerf)}));
   } else {
      note (say ("No kerf compensation"));
   }
   if (params.commonLine) {
      note (say ("Common-line cutting: shared edges are cut only once"));
   }
   if (params.tabs > 0) {
      note (say ("Micro-joints: %1 per part of %2 mm", {std::to_string (params.tabs), num (params.tabWidth)}));
   }
   if (cutPower != 100) {
      note (say ("Cutting power: %1 %", {std::to_string (cutPower)}));
   }
   if (!params.gas.empty ()) {
      note (params.gasPressure > 0 ? say ("Cutting gas: %1 at %2 bar", {params.gas, num (params.gasPressure)}) : say ("Cutting gas: %1", {params.gas}));
   }
   for (const std::string &s : setup) {
      code (fill (setupLine (s)));
   }
   if (useZ) {
      zMove (0, zSafe, std::string ());
      code (fill (beamOn));
   }
   auto down = [&] (bool first) {
      if (useZ) {
         zMove (1, zDepth, feedWord (plungeFeed));
      } else {
         code (fill (beamOn));
         if (first && pierceDwell && params.pierceSeconds > 0.0) {
            std::string d = dwell;
            replaceAll (d, "{s}", word (params.pierceSeconds));
            replaceAll (d, "{ms}", std::to_string (std::lround (params.pierceSeconds * 1000.0)));
            replaceAll (d, "{cs}", std::to_string (std::lround (params.pierceSeconds * 100.0)));
            code (fill (d));
         }
      }
   };
   auto up = [&] (const std::string &why, bool mark) {
      if (useZ) {
         zMove (0, zSafe, why.empty () ? std::string () : remark (why));
      } else {
         const std::string off = fill (mark && !markOff.empty () ? markOff : beamOff);
         code (why.empty () ? off : with (off, why));
      }
   };

   for (size_t s = 0; s < sheets.size (); ++s) {
      const CutSheetPlan &plan = sheets[s];
      ctx = Context {};
      ctx.sheet = static_cast<int> (s);
      std::snprintf (buf, sizeof buf, "%.0f", plan.cutLength);
      note (say ("Sheet %1 of %2: %3 contours, %4 mm of cut", {std::to_string (s + 1), std::to_string (sheets.size ()), std::to_string (plan.contours.size ()), buf}));
      codes (sheetStart);
      if (!plan.marks.empty ()) {
         // Engraving first, while the parts are still held by the sheet, at low power.
         note (say ("Engraving: %1 strokes at %2 % power", {std::to_string (plan.marks.size ()), std::to_string (params.markPower)}));
         bool firstMove = true;
         for (const auto &stroke : plan.marks) {
            rapid (stroke.front ());
            if (useZ) {
               zMove (1, std::max (zDepth, -0.3), feedWord (plungeFeed)); // a shallow pass
            } else {
               std::string on = markOn;
               replaceAll (on, "{power}", std::to_string (markPower));
               code (fill (on));
            }
            for (size_t k = 1; k < stroke.size (); ++k) {
               if (motion (1, machine (stroke[k]), nullptr, {}, firstMove ? sep + feedWord (params.markFeed) : std::string ())) {
                  firstMove = false;
               }
            }
            up (std::string (), true);
         }
         if (!useZ && !backToCutting.empty ()) {
            code (fill (backToCutting));
         }
      }
      for (const CutContour &c : plan.contours) {
         if (c.path.empty ()) {
            continue;
         }
         std::string name = say ("part %1", {std::to_string (c.item + 1)});
         if (names && s < names->size () && c.item >= 0 && static_cast<size_t> (c.item) < (*names)[s].size ()) {
            name = (*names)[s][static_cast<size_t> (c.item)];
         }
         ctx.part = c.item < 0 ? std::string () : name;
         ctx.item = c.item + 1;
         ctx.hole = c.hole + 1;
         ctx.kind = c.item < 0 ? "line" : c.hole < 0 ? "outline" : "hole";
         ctx.at = c.path[0];
         // Small holes slower (plasma, thick plate): their size from the path.
         double feed = params.feed;
         if (c.hole >= 0 && smallHole > 0.0 && smallHoleFeed > 0 && smallHoleFeed != 100) {
            double x0 = c.path[0].x, x1 = x0, y0 = c.path[0].y, y1 = y0;
            for (const CutPoint &p : c.path) {
               x0 = std::min (x0, p.x);
               x1 = std::max (x1, p.x);
               y0 = std::min (y0, p.y);
               y1 = std::max (y1, p.y);
            }
            if (std::max (x1 - x0, y1 - y0) < smallHole) {
               feed = params.feed * smallHoleFeed / 100.0;
            }
         }
         ctx.feed = feed;
         note (c.item == -2  ? say ("skeleton cut")
               : c.item < 0 ? say ("remnant line")
                            : name + (c.hole < 0 ? say (", contour") : say (", hole %1", {std::to_string (c.hole + 1)})));
         for (const CutPoint &p : c.approach) {
            rapid (p); // round a piece that may have tipped (head shield)
         }
         rapid (c.path[0]);
         codes (c.hole >= 0 && !holeStart.empty () ? holeStart : contourStart);
         down (true);
         if (machineKerf) {
            code (fill (kerfOn));
         }
         // Runs of the same state: cutting (1), over a micro-joint (0), over a common line (2).
         bool beam = true, feedSet = false;
         size_t k = 1;
         while (k < c.path.size ()) {
            const char state = k >= c.cutting.size () ? 1 : c.cutting[k];
            size_t end = k;
            while (end + 1 < c.path.size () && (end + 1 >= c.cutting.size () ? 1 : c.cutting[end + 1]) == state) {
               ++end;
            }
            const bool on = state == 1;
            if (on != beam) {
               if (on) {
                  down (false);
               } else if (useZ && state == 0) {
                  zMove (1, std::min (0.0, zDepth + zTab), remark (say ("micro-joint"))); // leave a thin tab
               } else {
                  up (state == 2 ? say ("common line") : say ("micro-joint"), false);
               }
               beam = on;
            }
            if (state == 2) {
               for (size_t q = k; q <= end; ++q) {
                  rapid (c.path[q]);
               }
            } else {
               std::vector<CutPoint> run;
               run.push_back (machine (c.path[k - 1]));
               for (size_t q = k; q <= end; ++q) {
                  run.push_back (machine (c.path[q]));
               }
               std::vector<Move> moves = arcs ? fitArcs (run, arcTolerance) : [&] {
                  std::vector<Move> lines;
                  for (size_t q = 1; q < run.size (); ++q) {
                     lines.push_back (Move {run[q], 0, {}});
                  }
                  return lines;
               }();
               if (arcCentre == ArcCentre::Radius) {
                  moves = halveWideArcs (moves, run.front ());
               }
               CutPoint from = run.front ();
               for (const Move &m : moves) {
                  const std::string tail = feedSet ? std::string () : sep + feedWord (feed);
                  if (motion (m.arc ? m.arc : 1, m.to, m.arc ? &m : nullptr, from, tail)) {
                     feedSet = true;
                  }
                  from = m.to;
               }
            }
            k = end + 1;
         }
         if (machineKerf) {
            code (fill (kerfOff));
         }
         if (beam) {
            up (std::string (), false);
         }
         codes (c.hole >= 0 && !holeEnd.empty () ? holeEnd : contourEnd);
      }
      ctx.part.clear ();
      ctx.kind.clear ();
      motion (0, CutPoint {0.0, 0.0}, nullptr, {}, std::string (), true);
      codes (sheetEnd);
      if (s + 1 < sheets.size () && !sheetChange.empty ()) {
         code (with (fill (sheetChange), say ("change the sheet and press start")));
      }
   }
   if (useZ) {
      zMove (0, zSafe, std::string ());
      code ("M5");
   }
   codes (programEnd);
   return crlf ? withCrlf (out) : out;
}

ProgramReader::Options PostProcessor::readerOptions () const
{
   ProgramReader::Options o;
   // The letter and number a template starts with ("M03 S{power}" -> M3), to compare two codes.
   auto key = [] (const std::string &t) {
      std::string first;
      for (char c : t) {
         if (c == ' ' || c == '{') {
            if (!first.empty ()) {
               break;
            }
            continue;
         }
         first += static_cast<char> (std::toupper (static_cast<unsigned char> (c)));
      }
      if (first.size () > 1 && std::isalpha (static_cast<unsigned char> (first[0]))) {
         return first.substr (0, 1) + std::to_string (std::atof (first.c_str () + 1));
      }
      return first;
   };
   o.beamOn = {beamOn};
   o.beamOff = {beamOff};
   // Engraving with its own code (a marker); with the cutting one, the power tells them apart.
   if (!markOn.empty () && key (markOn) != key (beamOn)) {
      o.markOn = {markOn};
   }
   const std::string endMark = markOff.empty () ? beamOff : markOff;
   if (key (endMark) != key (beamOff)) {
      o.markOff = {endMark};
   }
   o.absoluteArcCentres = arcCentre == ArcCentre::Absolute;
   o.dwellUnit = dwell.find ("{ms}") != std::string::npos   ? 2
                 : dwell.find ("{cs}") != std::string::npos ? 3
                 : dwell.find ("{s}") != std::string::npos  ? 1
                                                            : 0;
   o.essiUnit = essiUnit * (inches ? 25.4 : 1.0);
   return o;
}

PostProcessor::Check PostProcessor::check (const std::vector<CutSheetPlan> &sheets, const CutParams &params, double sheetHeight) const
{
   Check c;
   ProgramReader::Options options = readerOptions ();
   options.feed = params.feed;
   options.rapid = params.rapid;
   // The programs, as the machine would get them.
   std::vector<std::string> programs;
   if (filePerSheet && sheets.size () > 1) {
      for (const CutSheetPlan &s : sheets) {
         programs.push_back (write ({s}, params, sheetHeight, "Check"));
      }
   } else {
      programs.push_back (write (sheets, params, sheetHeight, "Check"));
   }
   auto machine = [&] (const CutPoint &p) { return CutPoint {p.x, flipY ? sheetHeight - p.y : p.y}; };
   const bool drawing = dialect == Dialect::Dxf; // the parts as drawn: no lead-ins, contours whole
   // What the plan cuts: lengths, where each contour starts, the bounds of what is cut.
   std::vector<CutPoint> starts;
   ProgramReader::Bounds planBox;
   for (const CutSheetPlan &s : sheets) {
      for (const auto &stroke : s.marks) {
         for (size_t k = 1; k < stroke.size (); ++k) {
            c.planMark += std::hypot (stroke[k].x - stroke[k - 1].x, stroke[k].y - stroke[k - 1].y);
         }
         for (const CutPoint &p : stroke) {
            planBox.add (machine (p));
         }
      }
      for (const CutContour &k : s.contours) {
         if (k.path.size () < 2) {
            continue;
         }
         ++c.contours;
         starts.push_back (machine (k.path[0]));
         for (size_t q = 1; q < k.path.size (); ++q) {
            const char state = q < k.cutting.size () ? k.cutting[q] : 1;
            if (state == 1) {
               c.planLength += std::hypot (k.path[q].x - k.path[q - 1].x, k.path[q].y - k.path[q - 1].y);
            }
            if (state != 2) {
               planBox.add (machine (k.path[q - 1]));
               planBox.add (machine (k.path[q]));
            }
         }
      }
   }
   const double unit = dialect == Dialect::Essi ? essiUnit * (inches ? 25.4 : 1.0) : std::pow (10.0, -decimals) * (inches ? 25.4 : 1.0);
   const double near = unit + (arcs ? arcTolerance : 0.0) + 0.02;
   std::vector<ProgramReader::Pierce> on;
   ProgramReader::Bounds programBox;
   size_t moves = 0;
   bool beamLeftOn = false;
   int sheetsRead = 0;
   std::set<std::string> notes;
   for (const std::string &text : programs) {
      const ProgramReader::Result r = ProgramReader::read (text, options);
      c.programLength += r.cutLength;
      c.programMark += r.markLength;
      c.lines += r.lines;
      moves += r.moves.size ();
      on.insert (on.end (), r.switchOns.begin (), r.switchOns.end ());
      for (const ProgramReader::Bounds &b : r.sheetBounds) {
         if (!b.empty) {
            programBox.add (CutPoint {b.minX, b.minY});
            programBox.add (CutPoint {b.maxX, b.maxY});
         }
      }
      beamLeftOn = beamLeftOn || r.beamOnAtEnd;
      sheetsRead += r.sheets;
      for (const std::string &w : r.warnings) {
         if (notes.size () < 12) {
            // "line 12: M53 is unknown: it has been ignored" -> without the line, once each
            const size_t colon = w.find (": ");
            notes.insert (colon == std::string::npos ? w : w.substr (colon + 2));
         }
      }
   }
   c.notes.assign (notes.begin (), notes.end ());
   c.sheets = filePerSheet && sheets.size () > 1 ? static_cast<int> (programs.size ()) : sheetsRead;
   char buf[200];
   // Every contour switched on where the plan starts it, in the same order.
   if (drawing) {
      c.switchOns = static_cast<int> (std::min (on.size (), starts.size ()));
      if (on.size () != starts.size ()) {
         std::snprintf (buf, sizeof buf, "The drawing has %d contours; the plan, %d", static_cast<int> (on.size ()), c.contours);
         c.problems.push_back (buf);
         c.startsWrong = true;
      }
   } else {
      size_t j = 0;
      for (const CutPoint &p : starts) {
         size_t k = j;
         while (k < on.size () && std::hypot (on[k].at.x - p.x, on[k].at.y - p.y) > near) {
            ++k;
         }
         if (k < on.size ()) {
            ++c.switchOns;
            c.worstPoint = std::max (c.worstPoint, std::hypot (on[k].at.x - p.x, on[k].at.y - p.y));
            j = k + 1;
         }
      }
      if (c.switchOns < c.contours) {
         std::snprintf (buf, sizeof buf, "%d of %d contours do not start where the plan starts them", c.contours - c.switchOns, c.contours);
         c.problems.push_back (buf);
         c.startsWrong = true;
      }
      // The same length cut and engraved (arcs and the rounding of the units allowed for).
      const double planWork = c.planLength + c.planMark, programWork = c.programLength + c.programMark;
      const double tolerance = std::max (1.0, 0.005 * planWork) + 0.75 * unit * static_cast<double> (moves);
      if (std::fabs (planWork - programWork) > tolerance) {
         std::snprintf (buf, sizeof buf, "The program cuts and engraves %.1f mm; the plan, %.1f mm", programWork, planWork);
         c.problems.push_back (buf);
         c.lengthWrong = true;
      }
      // In the same place.
      if (!planBox.empty && !programBox.empty) {
         const double d = std::max ({std::fabs (planBox.minX - programBox.minX), std::fabs (planBox.minY - programBox.minY),
                                     std::fabs (planBox.maxX - programBox.maxX), std::fabs (planBox.maxY - programBox.maxY)});
         c.worstPoint = std::max (c.worstPoint, d);
         if (d > near + 0.05) {
            std::snprintf (buf, sizeof buf, "What the program cuts is %.2f mm away from where the plan cuts it", d);
            c.problems.push_back (buf);
            c.placeWrong = true;
         }
      } else if (planBox.empty != programBox.empty) {
         c.problems.push_back ("The program cuts nothing");
         c.nothingCut = true;
      }
   }
   if (beamLeftOn) {
      c.problems.push_back ("The program ends with the beam still on");
      c.beamLeftOn = true;
   }
   c.expectedSheets = static_cast<int> (sheets.size ());
   const bool stops = !filePerSheet && sheets.size () > 1 && !sheetChange.empty ();
   if (stops && c.sheets != static_cast<int> (sheets.size ())) {
      std::snprintf (buf, sizeof buf, "The program stops for %d sheets; the plan has %d", c.sheets, static_cast<int> (sheets.size ()));
      c.problems.push_back (buf);
      c.sheetsWrong = true;
   }
   c.ok = c.problems.empty ();
   return c;
}

const std::vector<PostProcessor> &PostProcessor::builtIns ()
{
   static const std::vector<PostProcessor> list = [] {
      std::vector<PostProcessor> l;
      PostProcessor iso;
      iso.id = "iso";
      iso.name = "Generic ISO (RS-274)";
      iso.description = "Standard G-code: M3/M5, G4 to pierce, M0 between sheets, M30 at the end. Almost "
                        "every control understands it.";
      l.push_back (iso);

      PostProcessor grbl = iso;
      grbl.id = "grbl-laser";
      grbl.name = "GRBL 1.1 · laser";
      grbl.description = "Diode and CO₂ lasers with GRBL (LightBurn, LaserGRBL…). Dynamic laser mode M4 with S "
                         "from 0 to 1000; comments with semicolons; no G17.";
      grbl.extension = "gcode";
      grbl.commentOpen = ";";
      grbl.commentClose = "";
      grbl.asciiComments = true;
      grbl.setup = {"G21", "G90"};
      grbl.beamOn = "M4 S{power}";
      grbl.beamOff = "M5";
      grbl.markOn = "M4 S{power}";
      grbl.afterMarks = "";
      grbl.pierceDwell = false;
      grbl.programEnd = {"M5", "M2"};
      l.push_back (grbl);

      PostProcessor linuxcnc = iso;
      linuxcnc.id = "linuxcnc";
      linuxcnc.name = "LinuxCNC / QtPlasmaC";
      linuxcnc.description = "LinuxCNC (plasma with QtPlasmaC, laser, router): G2/G3 arcs, G64 P0.05 path "
                             "tolerance, ends with M2.";
      linuxcnc.extension = "ngc";
      linuxcnc.asciiComments = true;
      linuxcnc.setup = {"G21", "G90", "G17", "G64 P0.05"};
      linuxcnc.arcs = true;
      linuxcnc.programStart = {"%"};
      linuxcnc.programEnd = {"M2", "%"};
      l.push_back (linuxcnc);

      PostProcessor mach = iso;
      mach.id = "mach3-plasma";
      mach.name = "Mach3 / Mach4 · plasma";
      mach.description = "Plasma tables with Mach3 or Mach4 and torch height control (THC): line numbers, "
                         "arcs, M3/M5 for the torch.";
      mach.extension = "tap";
      mach.lineNumbers = true;
      mach.asciiComments = true;
      mach.arcs = true;
      mach.decimals = 4;
      mach.setup = {"G21", "G90", "G40", "G49", "G17"};
      l.push_back (mach);

      PostProcessor hyper = iso;
      hyper.id = "hypertherm";
      hyper.name = "Hypertherm EDGE Pro / Phoenix · plasma";
      hyper.description = "Hypertherm plasma controls (EIA-274): M07/M08 for the torch, the control pierces "
                          "with its process table (no G4) and offsets the kerf (G41/G40). G2/G3 arcs.";
      hyper.extension = "txt";
      hyper.asciiComments = true;
      hyper.twoDigitCodes = true;
      hyper.arcs = true;
      hyper.machineKerf = true;
      hyper.kerfOn = "G41";
      hyper.kerfOff = "G40";
      hyper.pierceDwell = false;
      hyper.beamOn = "M07";
      hyper.beamOff = "M08";
      hyper.markOn = "M09";
      hyper.markOff = "M10"; // the marker off after each stroke (M08 is the torch's)
      hyper.afterMarks = "";
      hyper.setup = {"G21", "G90"};
      hyper.sheetChange = "M00";
      hyper.programEnd = {"M02"};
      l.push_back (hyper);

      PostProcessor fanuc = iso;
      fanuc.id = "fanuc";
      fanuc.name = "Fanuc · industrial laser";
      fanuc.description = "Fanuc controls: program with % and O number, line numbers, two-digit codes (G00, "
                          "G01), G04 X dwell in seconds and fixed decimals.";
      fanuc.programStart = {"%", "O{program}"};
      fanuc.programEnd = {"M30", "%"};
      fanuc.lineNumbers = true;
      fanuc.asciiComments = true;
      fanuc.twoDigitCodes = true;
      fanuc.trimZeros = false;
      fanuc.dwell = "G04 X{s}";
      fanuc.arcs = true;
      fanuc.setup = {"G21", "G90", "G17", "G40"};
      fanuc.afterMarks = "";
      fanuc.markOn = "M03 S{power}";
      fanuc.beamOn = "M03 S{power}";
      l.push_back (fanuc);

      PostProcessor siemens = iso;
      siemens.id = "sinumerik";
      siemens.name = "Siemens Sinumerik";
      siemens.description = "Sinumerik 840D / 828D: comments with semicolons, line numbers, G4 F dwell in "
                            "seconds, .MPF file.";
      siemens.extension = "mpf";
      siemens.commentOpen = ";";
      siemens.commentClose = "";
      siemens.asciiComments = true;
      siemens.lineNumbers = true;
      siemens.dwell = "G4 F{s}";
      siemens.arcs = true;
      siemens.setup = {"G71", "G90", "G17"};
      siemens.afterMarks = "";
      siemens.markOn = "M3 S{power}";
      siemens.beamOn = "M3 S{power}";
      l.push_back (siemens);

      PostProcessor router = iso;
      router.id = "router";
      router.name = "CNC router (with Z axis)";
      router.description = "Routers: the spindle is switched on at the start (M3 S18000) and each contour goes "
                           "down in Z to the cutting depth and up to the safe height. Micro-joints leave a 1 mm "
                           "tab. G2/G3 arcs.";
      router.useZ = true;
      router.beamOn = "M3 S{rpm}";
      router.arcs = true;
      router.asciiComments = true;
      router.zDepth = -18.5;
      router.zTab = 1.0;
      router.programEnd = {"M30"};
      router.sheetChange = "M0";
      l.push_back (router);

      PostProcessor essi;
      essi.id = "essi";
      essi.name = "ESSI · plasma and oxy-fuel (Esab, Messer, Burny, Koike…)";
      essi.description = "ESSI (ISO 6582), the code of many plasma and oxy-fuel shape cutting controls: 7/8 torch on and off, "
                         "29/38 kerf on the control, 5/6 rapid, arcs, incremental moves in tenths of a mm. The control "
                         "pierces with its process table. One file per sheet.";
      essi.dialect = Dialect::Essi;
      essi.extension = "esi";
      essi.commentOpen = "";
      essi.commentClose = "";
      essi.programStart = {"%"};
      essi.setup = {};
      essi.programEnd = {"0"};
      essi.beamOn = "7";
      essi.beamOff = "8";
      essi.markOn = "9";
      essi.markOff = "10";
      essi.afterMarks = "";
      essi.pierceDwell = false;
      essi.dwell = "41+{ms}";
      essi.arcs = true;
      essi.machineKerf = true;
      essi.kerfOn = "29";
      essi.kerfOff = "38";
      essi.sheetChange = "0";
      essi.filePerSheet = true;
      essi.essiUnit = 0.1;
      l.push_back (essi);

      PostProcessor eia = hyper;
      eia.id = "eia-plasma";
      eia.name = "EIA plasma · Fangling, Start and similar";
      eia.description = "Shape cutting controls that read EIA G-code (Fangling F2100/F2300, Start, and many plasma and "
                        "oxy-fuel tables): M07/M08 for the torch, G41/G40 with the kerf set on the control, G02/G03 "
                        "arcs, no comments and no dwell (the control pierces). Check the marker codes (M09/M10) on yours.";
      eia.extension = "cnc";
      eia.commentOpen = "";
      eia.commentClose = "";
      eia.setup = {"G21", "G90"};
      eia.programEnd = {"M02"};
      l.push_back (eia);

      PostProcessor masso = iso;
      masso.id = "masso-plasma";
      masso.name = "MASSO · plasma";
      masso.description = "MASSO controls on plasma tables: M03/M05 for the torch, G04 P in milliseconds to pierce, "
                          "G2/G3 arcs. The torch height control does its own touch-off.";
      masso.asciiComments = true;
      masso.arcs = true;
      masso.dwell = "G04 P{ms}";
      masso.setup = {"G21", "G90", "G17", "G40"};
      l.push_back (masso);

      PostProcessor fagor = iso;
      fagor.id = "fagor-8055";
      fagor.name = "Fagor 8055";
      fagor.description = "Fagor 8055 / 8055i: comments after a semicolon, line numbers up to N9999, G70/G71 units, G04 K "
                          "dwell in hundredths of a second, G02/G03 arcs. The beam's M codes depend on the machine: "
                          "check them in its manual (M03/M05 here).";
      fagor.extension = "nc";
      fagor.commentOpen = ";";
      fagor.commentClose = "";
      fagor.asciiComments = true;
      fagor.lineNumbers = true;
      fagor.lineWrap = 9999;
      fagor.twoDigitCodes = true;
      fagor.arcs = true;
      fagor.dwell = "G04 K{cs}";
      fagor.setup = {"G71", "G90", "G17", "G40"};
      fagor.beamOn = "M03 S{power}"; // full power on every switch-on: engraving left it lower
      fagor.beamOff = "M05";
      fagor.markOn = "M03 S{power}";
      fagor.afterMarks = "";
      l.push_back (fagor);

      PostProcessor marlin = grbl;
      marlin.id = "marlin-laser";
      marlin.name = "Marlin · laser";
      marlin.description = "Lasers on 3D printer boards with Marlin: M3 with S from 0 to 255, M5 off, comments with "
                           "semicolons, no dwell.";
      marlin.powerScale = 255;
      marlin.beamOn = "M3 S{power}";
      marlin.markOn = "M3 S{power}";
      marlin.programEnd = {"M5"};
      l.push_back (marlin);

      PostProcessor dxf;
      dxf.id = "dxf";
      dxf.name = "DXF per sheet · CypCut and controls with their own CAM";
      dxf.description = "It is not G-code: one DXF drawing per sheet with the placed parts, without lead-ins, "
                        "for controls that add the lead-ins, kerf and micro-joints themselves (CypCut, "
                        "BodorThinker, many fibre lasers). Layers PARTS, HOLES, ENGRAVING and REMNANT, in mm, "
                        "with the origin at the bottom left of the sheet.";
      dxf.dialect = Dialect::Dxf;
      dxf.extension = "dxf";
      dxf.filePerSheet = true;
      dxf.machineKerf = true; // the parts as drawn: the control offsets the kerf
      l.push_back (dxf);

      PostProcessor hpgl;
      hpgl.id = "hpgl";
      hpgl.name = "HP-GL · plotter and knife";
      hpgl.description = "Cutting plotters, vinyl and oscillating knife: PU/PD in units of 1/40 mm, pen 1 cuts "
                         "and pen 2 marks. One file per sheet.";
      hpgl.dialect = Dialect::Hpgl;
      hpgl.extension = "plt";
      hpgl.filePerSheet = true;
      l.push_back (hpgl);
      return l;
   }();
   return list;
}

const PostProcessor &PostProcessor::byId (const std::string &id)
{
   for (const PostProcessor &p : builtIns ()) {
      if (p.id == id) {
         return p;
      }
   }
   return builtIns ().front ();
}
void setCommentTranslator (std::function<std::string (const std::string &)> translator)
{
   commentTranslator () = std::move (translator);
}
} // namespace nestalis
