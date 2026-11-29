#include "nestalis/PostProcessor.hpp"
#include "nestalis/io/DxfImport.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <initializer_list>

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
                                  const std::vector<std::vector<std::string>> *names) const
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
   const int full = powerScale;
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
      return out;
   }

   int lineNo = lineStart;
   auto fill = [&] (std::string s) {
      replaceAll (s, "{power}", std::to_string (full));
      replaceAll (s, "{program}", std::to_string (programNumber));
      replaceAll (s, "{title}", asciiComments ? ascii (title) : title);
      replaceAll (s, "{rpm}", std::to_string (spindleRpm));
      return s;
   };
   auto code = [&] (std::string s) {
      if (s.empty ()) {
         return;
      }
      if (twoDigitCodes) {
         s = twoDigits (s);
      }
      if (lineNumbers && s != "%" && s[0] != 'O') { // the program mark and number are not numbered
         s = "N" + std::to_string (lineNo) + " " + s;
         lineNo += lineStep;
      }
      out += s;
      out += '\n';
   };
   auto comment = [&] (const std::string &text) {
      const std::string t = asciiComments ? ascii (text) : text;
      return commentOpen + (commentClose.empty () && !commentOpen.empty () ? " " : "") + t + commentClose;
   };
   auto note = [&] (const std::string &text) { // a comment on a line of its own
      std::string s = comment (text);
      if (lineNumbers) {
         // numbered controls: comments are not numbered
      }
      out += s;
      out += '\n';
   };
   auto with = [&] (const std::string &codeText, const std::string &text) { return codeText + " " + comment (text); };
   const std::string G0 = "G0", G1 = "G1";

   for (const std::string &s : programStart) {
      code (fill (s));
   }
   double total = 0.0;
   for (const auto &s : sheets) {
      total += s.seconds;
   }
   note (title);
   std::snprintf (buf, sizeof buf, "%.0f", total / 60.0);
   note (say (sheets.size () == 1 ? "%1 sheet, estimated time %2 min" : "%1 sheets, estimated time %2 min", {std::to_string (sheets.size ()), buf}));
   note (say ("Units mm, origin at the bottom left corner of the sheet"));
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
   for (const std::string &s : setup) {
      code (fill (s));
   }
   if (useZ) {
      code (G0 + " Z" + num (zSafe));
      std::string spin = beamOn;
      replaceAll (spin, "{rpm}", std::to_string (spindleRpm));
      code (fill (spin));
   }
   auto xy = [&] (const CutPoint &p) {
      const CutPoint m = machine (p);
      return "X" + num (m.x) + " Y" + num (m.y);
   };
   auto down = [&] (bool first) {
      if (useZ) {
         code (G1 + " Z" + num (zDepth) + " F" + num (plungeFeed));
      } else {
         code (fill (beamOn));
         if (first && pierceDwell && params.pierceSeconds > 0.0) {
            std::string d = dwell;
            replaceAll (d, "{s}", num (params.pierceSeconds));
            replaceAll (d, "{ms}", std::to_string (std::lround (params.pierceSeconds * 1000.0)));
            code (d);
         }
      }
   };
   auto up = [&] (const std::string &why) {
      if (useZ) {
         code (why.empty () ? G0 + " Z" + num (zSafe) : with (G0 + " Z" + num (zSafe), why));
      } else {
         code (why.empty () ? fill (beamOff) : with (fill (beamOff), why));
      }
   };

   for (size_t s = 0; s < sheets.size (); ++s) {
      const CutSheetPlan &plan = sheets[s];
      std::snprintf (buf, sizeof buf, "%.0f", plan.cutLength);
      note (say ("Sheet %1 of %2: %3 contours, %4 mm of cut", {std::to_string (s + 1), std::to_string (sheets.size ()), std::to_string (plan.contours.size ()), buf}));
      if (!plan.marks.empty ()) {
         // Engraving first, while the parts are still held by the sheet, at low power.
         note (say ("Engraving: %1 strokes at %2 % power", {std::to_string (plan.marks.size ()), std::to_string (params.markPower)}));
         bool firstMove = true;
         for (const auto &stroke : plan.marks) {
            code (G0 + " " + xy (stroke.front ()));
            if (useZ) {
               code (G1 + " Z" + num (std::max (zDepth, -0.3)) + " F" + num (plungeFeed)); // a shallow pass
            } else {
               std::string on = markOn;
               replaceAll (on, "{power}", std::to_string (markPower));
               code (on);
            }
            for (size_t k = 1; k < stroke.size (); ++k) {
               code (G1 + " " + xy (stroke[k]) + (firstMove ? " F" + num (params.markFeed) : std::string ()));
               firstMove = false;
            }
            up (std::string ());
         }
         if (!useZ && !afterMarks.empty ()) {
            code (fill (afterMarks));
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
         note (c.item == -2  ? say ("skeleton cut")
               : c.item < 0 ? say ("remnant line")
                            : name + (c.hole < 0 ? say (", contour") : say (", hole %1", {std::to_string (c.hole + 1)})));
         for (const CutPoint &p : c.approach) {
            code (G0 + " " + xy (p)); // round a piece that may have tipped (head shield)
         }
         code (G0 + " " + xy (c.path[0]));
         down (true);
         if (machineKerf) {
            code (kerfOn);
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
                  code (G1 + " Z" + num (std::min (0.0, zDepth + zTab)) + " " + comment (say ("micro-joint"))); // leave a thin tab
               } else {
                  up (state == 2 ? say ("common line") : say ("micro-joint"));
               }
               beam = on;
            }
            if (state == 2) {
               for (size_t q = k; q <= end; ++q) {
                  code (G0 + " " + xy (c.path[q]));
               }
            } else {
               std::vector<CutPoint> run;
               run.push_back (machine (c.path[k - 1]));
               for (size_t q = k; q <= end; ++q) {
                  run.push_back (machine (c.path[q]));
               }
               const std::vector<Move> moves = arcs ? fitArcs (run, arcTolerance) : [&] {
                  std::vector<Move> lines;
                  for (size_t q = 1; q < run.size (); ++q) {
                     lines.push_back (Move {run[q], 0, {}});
                  }
                  return lines;
               }();
               CutPoint from = run.front ();
               for (const Move &m : moves) {
                  std::string line;
                  if (m.arc) {
                     line = std::string (m.arc == 2 ? "G2" : "G3") + " X" + num (m.to.x) + " Y" + num (m.to.y) + " I" + num (m.centre.x - from.x) + " J"
                            + num (m.centre.y - from.y);
                  } else {
                     line = G1 + " X" + num (m.to.x) + " Y" + num (m.to.y);
                  }
                  if (!feedSet) {
                     line += " F" + num (params.feed);
                     feedSet = true;
                  }
                  code (line);
                  from = m.to;
               }
            }
            k = end + 1;
         }
         if (machineKerf) {
            code (kerfOff);
         }
         if (beam) {
            up (std::string ());
         }
      }
      code (G0 + " X0 Y0");
      if (s + 1 < sheets.size () && !sheetChange.empty ()) {
         code (with (sheetChange, say ("change the sheet and press start")));
      }
   }
   if (useZ) {
      code (G0 + " Z" + num (zSafe));
      code ("M5");
   }
   for (const std::string &s : programEnd) {
      code (fill (s));
   }
   return out;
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
      hyper.afterMarks = "M10";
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
