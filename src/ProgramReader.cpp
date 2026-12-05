#include "nestalis/ProgramReader.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <map>
#include <set>

namespace nestalis
{
namespace
{
constexpr double kPi = 3.14159265358979323846;
using Bounds = ProgramReader::Bounds;

double dist (const CutPoint &a, const CutPoint &b)
{
   return std::hypot (b.x - a.x, b.y - a.y);
}

/// Start angle, sweep (positive, radians) and radius of an arc move.
struct ArcShape {
   double a0 {0.0};
   double sweep {0.0}; ///< always positive; the direction is the move's
   double radius {0.0};
};

ArcShape shape (const ProgramMove &m)
{
   ArcShape s;
   s.radius = dist (m.centre, m.from);
   s.a0 = std::atan2 (m.from.y - m.centre.y, m.from.x - m.centre.x);
   const double a1 = std::atan2 (m.to.y - m.centre.y, m.to.x - m.centre.x);
   double sweep = m.arc == 3 ? a1 - s.a0 : s.a0 - a1;
   while (sweep <= 1e-9) {
      sweep += 2 * kPi; // the same point: a full circle
   }
   while (sweep > 2 * kPi + 1e-9) {
      sweep -= 2 * kPi;
   }
   s.sweep = sweep;
   return s;
}

std::vector<std::string> splitLines (const std::string &text)
{
   std::vector<std::string> lines;
   std::string cur;
   for (char c : text) {
      if (c == '\n') {
         lines.push_back (cur);
         cur.clear ();
      } else if (c != '\r') {
         cur += c;
      }
   }
   if (!cur.empty ()) {
      lines.push_back (cur);
   }
   return lines;
}

/// The line without comments: "(...)" and anything after ";".
std::string stripComments (const std::string &line)
{
   std::string out;
   int depth = 0;
   for (char c : line) {
      if (c == ';' && depth == 0) {
         break;
      }
      if (c == '(') {
         ++depth;
      } else if (c == ')') {
         depth = std::max (0, depth - 1);
      } else if (depth == 0 && !std::isspace (static_cast<unsigned char> (c))) {
         out += static_cast<char> (std::toupper (static_cast<unsigned char> (c)));
      }
   }
   return out;
}

struct Word {
   char letter;
   double value;
   std::string text; ///< the number as written
};

/// "G1X10Y-2.5" -> words. False if something is not a word.
bool words (const std::string &s, std::vector<Word> &out)
{
   size_t i = 0;
   while (i < s.size ()) {
      const char letter = s[i];
      if (!std::isalpha (static_cast<unsigned char> (letter))) {
         return false;
      }
      ++i;
      size_t j = i;
      if (j < s.size () && (s[j] == '+' || s[j] == '-')) {
         ++j;
      }
      bool digits = false;
      while (j < s.size () && (std::isdigit (static_cast<unsigned char> (s[j])) || s[j] == '.')) {
         digits = digits || std::isdigit (static_cast<unsigned char> (s[j]));
         ++j;
      }
      if (!digits) {
         return false;
      }
      const std::string number = s.substr (i, j - i);
      out.push_back (Word {letter, std::strtod (number.c_str (), nullptr), number});
      i = j;
   }
   return true;
}

std::string format (double v)
{
   char buf[64];
   std::snprintf (buf, sizeof buf, "%g", v);
   return buf;
}

/// What the reading goes through, shared by both dialects.
struct Reader {
   const ProgramReader::Options &options;
   ProgramReader::Result r;
   double t {0.0};
   int sheet {0};
   bool sheetUsed {false};
   std::map<std::string, int> warned; ///< how many times each kind of warning was given

   explicit Reader (const ProgramReader::Options &o) : options (o) {}

   void warn (int line, const std::string &key, const std::string &text)
   {
      if (++warned[key] > 3 || r.warnings.size () >= 100) {
         return; // the same thing, over and over: the first few say enough
      }
      r.warnings.push_back ("line " + std::to_string (line + 1) + ": " + text);
   }

   Bounds &sheetBox ()
   {
      while (static_cast<int> (r.sheetBounds.size ()) <= sheet) {
         r.sheetBounds.emplace_back ();
      }
      return r.sheetBounds[static_cast<size_t> (sheet)];
   }

   void add (ProgramMove m, double speed)
   {
      if (m.arc) {
         const ArcShape s = shape (m);
         m.length = s.radius * s.sweep;
         ++r.arcs;
      } else {
         m.length = dist (m.from, m.to);
      }
      if (m.length < 1e-9) {
         return;
      }
      m.sheet = sheet;
      m.t0 = t;
      t += m.length / std::max (1e-6, speed) * 60.0;
      m.t1 = t;
      switch (m.kind) {
      case ProgramMove::Rapid: r.rapidLength += m.length; break;
      case ProgramMove::Cut: r.cutLength += m.length; break;
      case ProgramMove::Mark: r.markLength += m.length; break;
      case ProgramMove::Bridge: r.bridgeLength += m.length; break;
      }
      const std::vector<CutPoint> pts = m.points ();
      for (const CutPoint &p : pts) {
         r.bounds.add (p);
         if (m.kind != ProgramMove::Rapid) {
            sheetBox ().add (p);
         }
      }
      r.bounds.add (m.from);
      if (m.kind != ProgramMove::Rapid) {
         sheetBox ().add (m.from);
         sheetUsed = true;
      }
      r.moves.push_back (m);
   }

   void stop ()
   {
      // A program stop between sheets; one at the very start or twice in a row is not a sheet.
      if (sheetUsed) {
         ++sheet;
         sheetUsed = false;
      }
   }

   void finish ()
   {
      r.seconds = t;
      r.sheets = std::max (1, sheet + (sheetUsed ? 1 : 0));
      if (!r.moves.empty () && r.moves.back ().sheet >= r.sheets) {
         r.sheets = r.moves.back ().sheet + 1;
      }
      while (static_cast<int> (r.sheetBounds.size ()) < r.sheets) {
         r.sheetBounds.emplace_back ();
      }
   }
};

ProgramReader::Result readHpgl (const std::vector<std::string> &lines, const ProgramReader::Options &options)
{
   Reader rd (options);
   rd.r.hpgl = true;
   rd.r.lines = static_cast<int> (lines.size ());
   CutPoint pos;
   bool down = false, absolute = true;
   int pen = 1;
   double feed = options.feed;
   for (size_t li = 0; li < lines.size (); ++li) {
      const int line = static_cast<int> (li);
      std::string cmd;
      auto run = [&] (const std::string &c) {
         if (c.size () < 2) {
            if (!c.empty ()) {
               rd.warn (line, "?" + c, "\u201c" + c + "\u201d is not understood");
            }
            return;
         }
         const std::string name = c.substr (0, 2);
         std::vector<double> args;
         {
            std::string num;
            for (size_t i = 2; i <= c.size (); ++i) {
               const char ch = i < c.size () ? c[i] : ',';
               if (ch == ',' || ch == ' ') {
                  if (!num.empty ()) {
                     args.push_back (std::strtod (num.c_str (), nullptr));
                     num.clear ();
                  }
               } else {
                  num += ch;
               }
            }
         }
         if (name == "IN" || name == "DF") {
            absolute = true;
            down = false;
         } else if (name == "SP") {
            pen = args.empty () ? 0 : static_cast<int> (args[0]);
         } else if (name == "PA" || name == "PR" || name == "PU" || name == "PD") {
            if (name == "PA") {
               absolute = true;
            } else if (name == "PR") {
               absolute = false;
            } else {
               const bool d = name == "PD";
               if (d && !down && pen > 0) {
                  ++rd.r.ignitions;
                  if (pen == 1) {
                     rd.r.pierces.push_back (ProgramReader::Pierce {pos, rd.sheet, line});
                     rd.r.switchOns.push_back (ProgramReader::Pierce {pos, rd.sheet, line});
                  }
               }
               down = d;
            }
            for (size_t i = 0; i + 1 < args.size (); i += 2) {
               const CutPoint to = absolute ? CutPoint {args[i] / 40.0, args[i + 1] / 40.0} : CutPoint {pos.x + args[i] / 40.0, pos.y + args[i + 1] / 40.0};
               ProgramMove m;
               m.kind = !down || pen == 0 ? ProgramMove::Rapid : pen == 1 ? ProgramMove::Cut : ProgramMove::Mark;
               m.from = pos;
               m.to = to;
               m.line = line;
               rd.add (m, m.kind == ProgramMove::Rapid ? options.rapid : feed);
               pos = to;
            }
            if (args.size () % 2 != 0) {
               rd.warn (line, "odd", name + " with an odd number of coordinates");
            }
         } else if (name == "VS") {
            if (!args.empty () && args[0] > 0) {
               feed = args[0] * 600.0; // cm/s -> mm/min
            }
         } else if (name == "PG" || name == "NR") {
            rd.stop (); // next page / roll: the next sheet
         } else if (name == "LT" || name == "VS" || name == "FS" || name == "CT" || name == "IP" || name == "SC") {
            // style, force, scaling: no bearing on the path
         } else {
            rd.warn (line, name, name + " is unknown in HP-GL");
         }
      };
      for (char c : lines[li]) {
         if (c == ';') {
            run (cmd);
            cmd.clear ();
         } else if (!std::isspace (static_cast<unsigned char> (c)) || !cmd.empty ()) {
            cmd += static_cast<char> (std::toupper (static_cast<unsigned char> (c)));
         }
      }
      while (!cmd.empty () && std::isspace (static_cast<unsigned char> (cmd.back ()))) {
         cmd.pop_back ();
      }
      if (!cmd.empty ()) {
         run (cmd);
      }
      rd.r.lineEnd.push_back (rd.t);
   }
   rd.finish ();
   return rd.r;
}

bool looksLikeDxf (const std::vector<std::string> &lines)
{
   for (size_t i = 0; i + 1 < lines.size () && i < 8; ++i) {
      std::string a = lines[i], b = lines[i + 1];
      a.erase (std::remove_if (a.begin (), a.end (), [] (unsigned char c) { return std::isspace (c); }), a.end ());
      b.erase (std::remove_if (b.begin (), b.end (), [] (unsigned char c) { return std::isspace (c); }), b.end ());
      if (a.empty ()) {
         continue;
      }
      return a == "0" && b == "SECTION";
   }
   return false;
}

ProgramReader::Result readDxf (const std::vector<std::string> &lines, const ProgramReader::Options &options)
{
   Reader rd (options);
   rd.r.dxf = true;
   rd.r.lines = static_cast<int> (lines.size ());
   auto trim = [] (std::string s) {
      while (!s.empty () && std::isspace (static_cast<unsigned char> (s.back ()))) {
         s.pop_back ();
      }
      size_t i = 0;
      while (i < s.size () && std::isspace (static_cast<unsigned char> (s[i]))) {
         ++i;
      }
      return s.substr (i);
   };
   CutPoint pos;
   // One entity: its layer, its points, closed or not, and the line it starts on.
   struct Shape {
      std::string layer;
      std::vector<CutPoint> pts;
      bool closed {false};
      int line {0};
   };
   auto draw = [&] (const Shape &sh) {
      if (sh.pts.size () < 2) {
         return;
      }
      const bool mark = sh.layer == "ENGRAVING" || sh.layer == "GRABADO"; // (GRABADO: files from older versions)
      ProgramMove go;
      go.kind = ProgramMove::Rapid;
      go.from = pos;
      go.to = sh.pts.front ();
      go.line = sh.line;
      rd.add (go, options.rapid);
      ++rd.r.ignitions;
      if (!mark) {
         rd.r.pierces.push_back (ProgramReader::Pierce {sh.pts.front (), rd.sheet, sh.line});
         rd.r.switchOns.push_back (ProgramReader::Pierce {sh.pts.front (), rd.sheet, sh.line});
      }
      std::vector<CutPoint> pts = sh.pts;
      if (sh.closed) {
         pts.push_back (pts.front ());
      }
      for (size_t k = 1; k < pts.size (); ++k) {
         ProgramMove m;
         m.kind = mark ? ProgramMove::Mark : ProgramMove::Cut;
         m.from = pts[k - 1];
         m.to = pts[k];
         m.line = sh.line;
         rd.add (m, options.feed);
      }
      pos = pts.back ();
   };
   Shape current;
   std::string entity;
   bool inPolyline = false;
   double x = 0.0, y = 0.0, x2 = 0.0, y2 = 0.0;
   bool haveX = false;
   auto flushVertex = [&] {
      if (haveX) {
         current.pts.push_back (CutPoint {x, y});
         haveX = false;
      }
   };
   for (size_t i = 0; i + 1 < lines.size (); i += 2) {
      const std::string code = trim (lines[i]);
      const std::string value = trim (lines[i + 1]);
      const int line = static_cast<int> (i);
      if (code == "0") {
         // The end of the entity before.
         if (entity == "VERTEX") {
            flushVertex ();
         } else if (entity == "LWPOLYLINE") {
            flushVertex ();
            draw (current);
         } else if (entity == "LINE") {
            current.pts = {CutPoint {x, y}, CutPoint {x2, y2}};
            draw (current);
         }
         entity = value;
         if (value == "POLYLINE") {
            current = Shape {};
            current.line = line;
            inPolyline = true;
         } else if (value == "SEQEND" && inPolyline) {
            draw (current);
            inPolyline = false;
         } else if (value == "LWPOLYLINE" || value == "LINE") {
            current = Shape {};
            current.line = line;
         }
         haveX = false;
         continue;
      }
      const int c = std::atoi (code.c_str ());
      const double v = std::strtod (value.c_str (), nullptr);
      if (c == 8 && (entity == "POLYLINE" || entity == "LWPOLYLINE" || entity == "LINE")) {
         current.layer = value;
      } else if (c == 70 && (entity == "POLYLINE" || entity == "LWPOLYLINE")) {
         current.closed = (static_cast<int> (v) & 1) != 0;
      } else if (c == 10 && (entity == "VERTEX" || entity == "LWPOLYLINE" || entity == "LINE")) {
         if (entity == "LWPOLYLINE") {
            flushVertex ();
         }
         x = v;
         haveX = true;
      } else if (c == 20 && (entity == "VERTEX" || entity == "LWPOLYLINE" || entity == "LINE")) {
         y = v;
      } else if (c == 11 && entity == "LINE") {
         x2 = v;
      } else if (c == 21 && entity == "LINE") {
         y2 = v;
      }
   }
   rd.r.lineEnd.assign (lines.size (), 0.0);
   // Times per line: each move's end on its entity's line, carried forward.
   double t = 0.0;
   size_t m = 0;
   for (size_t li = 0; li < lines.size (); ++li) {
      while (m < rd.r.moves.size () && rd.r.moves[m].line <= static_cast<int> (li)) {
         t = rd.r.moves[m].t1;
         ++m;
      }
      rd.r.lineEnd[li] = t;
   }
   rd.finish ();
   return rd.r;
}

bool looksLikeHpgl (const std::vector<std::string> &lines)
{
   for (const std::string &l : lines) {
      std::string s;
      for (char c : l) {
         if (!std::isspace (static_cast<unsigned char> (c))) {
            s += static_cast<char> (std::toupper (static_cast<unsigned char> (c)));
         }
      }
      if (s.empty ()) {
         continue;
      }
      return s.rfind ("IN;", 0) == 0 || s.rfind ("SP", 0) == 0 || s.rfind ("PU", 0) == 0 || s.rfind ("PA", 0) == 0 || s.rfind ("DF;", 0) == 0;
   }
   return false;
}

/// A code of the options ("M71", "M03 S{power}", "7") as a word: its letter (0 for an ESSI number) and value.
struct Code {
   char letter {0};
   double value {0.0};
};

std::vector<Code> codes (const std::vector<std::string> &texts)
{
   std::vector<Code> out;
   for (const std::string &t : texts) {
      std::string first;
      for (char c : t) {
         if (std::isspace (static_cast<unsigned char> (c))) {
            if (!first.empty ()) {
               break;
            }
         } else {
            first += c;
         }
      }
      const size_t brace = first.find ('{');
      if (brace != std::string::npos) {
         first.erase (brace);
      }
      if (first.empty ()) {
         continue;
      }
      if (std::isdigit (static_cast<unsigned char> (first[0]))) {
         out.push_back (Code {0, std::strtod (first.c_str (), nullptr)}); // ESSI
         continue;
      }
      std::vector<Word> ws;
      if (words (stripComments (first), ws) && !ws.empty ()) {
         out.push_back (Code {ws.front ().letter, ws.front ().value});
      }
   }
   return out;
}

bool matches (const std::vector<Code> &list, char letter, double value)
{
   return std::any_of (list.begin (), list.end (), [&] (const Code &c) { return c.letter == letter && std::fabs (c.value - value) < 1e-9; });
}

/// ESSI: after "%", lines that start with a sign (moves) or a digit (codes), nothing with letters
/// (but in a comment, between the codes 3 and 4).
bool looksLikeEssi (const std::vector<std::string> &lines)
{
   bool comment = false, moves = false;
   int checked = 0;
   for (const std::string &l : lines) {
      std::string s;
      for (char c : l) {
         if (!std::isspace (static_cast<unsigned char> (c))) {
            s += c;
         }
      }
      if (s.empty () || s == "%") {
         continue;
      }
      if (comment) {
         comment = s != "4";
         continue;
      }
      if (s == "3") {
         comment = true;
         continue;
      }
      if (std::any_of (s.begin (), s.end (), [] (char c) { return std::isalpha (static_cast<unsigned char> (c)); })) {
         return false;
      }
      if (s[0] == '+' || s[0] == '-') {
         moves = true;
      } else if (!std::isdigit (static_cast<unsigned char> (s[0]))) {
         return false;
      }
      if (++checked > 400) {
         break;
      }
   }
   return moves;
}

ProgramReader::Result readEssi (const std::vector<std::string> &lines, const ProgramReader::Options &options)
{
   Reader rd (options);
   rd.r.essi = true;
   rd.r.lines = static_cast<int> (lines.size ());
   const double unit = options.essiUnit > 0.0 ? options.essiUnit : 0.1;
   const std::vector<Code> on = codes (options.beamOn), off = codes (options.beamOff), markOn = codes (options.markOn), markOff = codes (options.markOff);
   CutPoint pos;
   bool absolute = false, rapid = false, beam = false, marking = false, comment = false, ended = false;
   double feed = options.feed;
   struct Ignition {
      CutPoint at;
      int sheet, line;
      bool afterRapid, dwell, decided, cuts;
   };
   std::vector<Ignition> ignitions;
   bool pending = false, rapidSinceOff = true;
   auto switchOn = [&] (int line, bool mark) {
      if (!beam) {
         ++rd.r.ignitions;
         ignitions.push_back (Ignition {pos, rd.sheet, line, rapidSinceOff, false, false, false});
         pending = true;
      }
      beam = true;
      marking = mark;
   };
   for (size_t li = 0; li < lines.size (); ++li) {
      const int line = static_cast<int> (li);
      std::string s;
      for (char c : lines[li]) {
         if (!std::isspace (static_cast<unsigned char> (c))) {
            s += c;
         }
      }
      if (ended || s.empty () || s == "%") {
         rd.r.lineEnd.push_back (rd.t);
         continue;
      }
      if (comment) {
         comment = s != "4";
         rd.r.lineEnd.push_back (rd.t);
         continue;
      }
      if (s[0] == '+' || s[0] == '-') {
         // Signed numbers; a sign with nothing after it at the end is the direction of an arc.
         std::vector<double> n;
         char direction = 0;
         size_t i = 0;
         bool bad = false;
         while (i < s.size ()) {
            const char sign = s[i++];
            if (sign != '+' && sign != '-') {
               bad = true;
               break;
            }
            size_t j = i;
            while (j < s.size () && (std::isdigit (static_cast<unsigned char> (s[j])) || s[j] == '.')) {
               ++j;
            }
            if (j == i) {
               if (j == s.size ()) {
                  direction = sign;
               } else {
                  bad = true;
               }
               break;
            }
            const double v = std::strtod (s.substr (i, j - i).c_str (), nullptr);
            n.push_back (sign == '-' ? -v : v);
            i = j;
         }
         if (bad || (n.size () != 2 && n.size () != 4)) {
            rd.warn (line, "essi", "\u201c" + lines[li] + "\u201d is not understood");
            rd.r.lineEnd.push_back (rd.t);
            continue;
         }
         ProgramMove m;
         m.from = pos;
         m.to = absolute ? CutPoint {n[0] * unit, n[1] * unit} : CutPoint {pos.x + n[0] * unit, pos.y + n[1] * unit};
         m.line = line;
         m.kind = rapid ? ProgramMove::Rapid : !beam ? ProgramMove::Bridge : marking ? ProgramMove::Mark : ProgramMove::Cut;
         if (n.size () == 4) {
            m.arc = direction == '-' ? 2 : 3;
            m.centre = CutPoint {pos.x + n[2] * unit, pos.y + n[3] * unit};
            if (direction == 0) {
               rd.warn (line, "essiArc", "an arc without its direction: taken as anticlockwise");
            }
         }
         if (m.kind == ProgramMove::Rapid) {
            rapidSinceOff = true;
         }
         if (pending && beam && m.kind != ProgramMove::Rapid && !ignitions.empty ()) {
            ignitions.back ().decided = true;
            ignitions.back ().cuts = m.kind == ProgramMove::Cut;
            pending = false;
         }
         rd.add (m, rapid ? options.rapid : feed);
         pos = m.to;
         if (beam && m.kind != ProgramMove::Rapid) {
            rapidSinceOff = false;
         }
         rd.r.lineEnd.push_back (rd.t);
         continue;
      }
      // A code, perhaps with a value: "7", "41+500", "39+3000".
      size_t j = 0;
      while (j < s.size () && std::isdigit (static_cast<unsigned char> (s[j]))) {
         ++j;
      }
      if (j == 0) {
         rd.warn (line, "essi", "\u201c" + lines[li] + "\u201d is not understood");
         rd.r.lineEnd.push_back (rd.t);
         continue;
      }
      const int code = std::atoi (s.substr (0, j).c_str ());
      const bool hasValue = j < s.size ();
      const double value = hasValue ? std::strtod (s.substr (j).c_str (), nullptr) : 0.0;
      if (matches (markOn, 0, code)) {
         switchOn (line, true);
      } else if (matches (markOff, 0, code) || matches (off, 0, code)) {
         beam = false;
         marking = false;
         pending = false;
      } else if (matches (on, 0, code)) {
         switchOn (line, false);
      } else {
         switch (code) {
         case 0: rd.stop (); break; // a stop: the next sheet (or the end)
         case 63:
         case 64:
         case 90: ended = true; break;
         case 3: comment = true; break;
         case 4: break;
         case 5: rapid = true; break;
         case 6: rapid = false; break;
         case 7:
         case 53: switchOn (line, false); break;
         case 8:
         case 54:
         case 10:
            beam = false;
            marking = false;
            pending = false;
            break;
         case 9: switchOn (line, true); break;
         case 29:
         case 30: rd.r.machineKerf = true; break;
         case 38:
         case 40:
         case 45:
         case 46:
         case 47:
         case 48:
         case 51:
         case 52:
         case 83: break;
         case 39:
            if (value > 0.0) {
               feed = value;
            }
            break;
         case 41:
            if (hasValue && value > 0.0) {
               rd.t += value / 1000.0;
               rd.r.dwellSeconds += value / 1000.0;
            }
            if (pending && !ignitions.empty ()) {
               ignitions.back ().dwell = true;
            }
            break;
         case 81: absolute = false; break;
         case 82: absolute = true; break;
         default: rd.warn (line, "essi" + std::to_string (code), "code " + std::to_string (code) + " is unknown: it has been ignored");
         }
      }
      rd.r.lineEnd.push_back (rd.t);
   }
   const bool dwells = std::any_of (ignitions.begin (), ignitions.end (), [] (const Ignition &ig) { return ig.dwell; });
   for (const Ignition &ig : ignitions) {
      if (ig.decided && ig.cuts) {
         rd.r.switchOns.push_back (ProgramReader::Pierce {ig.at, ig.sheet, ig.line});
         if (dwells ? ig.dwell : ig.afterRapid) {
            rd.r.pierces.push_back (ProgramReader::Pierce {ig.at, ig.sheet, ig.line});
         }
      }
   }
   rd.r.beamOnAtEnd = beam;
   rd.finish ();
   return rd.r;
}
} // namespace

void ProgramReader::Bounds::add (const CutPoint &p)
{
   if (empty) {
      minX = maxX = p.x;
      minY = maxY = p.y;
      empty = false;
      return;
   }
   minX = std::min (minX, p.x);
   minY = std::min (minY, p.y);
   maxX = std::max (maxX, p.x);
   maxY = std::max (maxY, p.y);
}

std::vector<CutPoint> ProgramMove::points () const
{
   if (!arc) {
      return {from, to};
   }
   const ArcShape s = shape (*this);
   const int n = std::max (1, static_cast<int> (std::ceil (s.sweep / (5.0 * kPi / 180.0))));
   std::vector<CutPoint> pts {from};
   for (int i = 1; i < n; ++i) {
      const double a = s.a0 + (arc == 3 ? 1.0 : -1.0) * s.sweep * i / n;
      pts.push_back (CutPoint {centre.x + s.radius * std::cos (a), centre.y + s.radius * std::sin (a)});
   }
   pts.push_back (to);
   return pts;
}

CutPoint ProgramMove::at (double t) const
{
   const double f = t1 > t0 ? std::clamp ((t - t0) / (t1 - t0), 0.0, 1.0) : 1.0;
   if (!arc) {
      return CutPoint {from.x + (to.x - from.x) * f, from.y + (to.y - from.y) * f};
   }
   const ArcShape s = shape (*this);
   const double a = s.a0 + (arc == 3 ? 1.0 : -1.0) * s.sweep * f;
   return CutPoint {centre.x + s.radius * std::cos (a), centre.y + s.radius * std::sin (a)};
}

ProgramReader::Result ProgramReader::read (const std::string &text, const Options &options)
{
   const std::vector<std::string> lines = splitLines (text);
   if (looksLikeHpgl (lines)) {
      return readHpgl (lines, options);
   }
   if (looksLikeDxf (lines)) {
      return readDxf (lines, options);
   }
   if (looksLikeEssi (lines)) {
      return readEssi (lines, options);
   }
   const std::vector<Code> onCodes = codes (options.beamOn), offCodes = codes (options.beamOff), markOnCodes = codes (options.markOn),
                           markOffCodes = codes (options.markOff);

   // A first look: torch codes (M7/M8 without M3/M5), the Z axis, the power and depth used.
   std::vector<std::string> clean;
   clean.reserve (lines.size ());
   bool m345 = false, anyZ = false;
   double maxS = 0.0, minZ = 0.0;
   bool zAbsolute = true; // the heights, not the words: G91 makes Z a step from the height before
   double zNow = 1e9, zScale = 1.0; // in mm, as the reading goes (G20/G70: inches)
   for (const std::string &l : lines) {
      clean.push_back (stripComments (l));
      std::vector<Word> ws;
      if (!words (clean.back (), ws)) {
         continue;
      }
      for (const Word &w : ws) {
         if (w.letter == 'M' && (w.value == 3 || w.value == 4 || w.value == 5)) {
            m345 = true;
         } else if (w.letter == 'S') {
            maxS = std::max (maxS, w.value);
         } else if (w.letter == 'G' && (w.value == 90 || w.value == 91)) {
            zAbsolute = w.value == 90;
         } else if (w.letter == 'G' && (w.value == 20 || w.value == 70 || w.value == 21 || w.value == 71)) {
            zScale = w.value == 20 || w.value == 70 ? 25.4 : 1.0;
         } else if (w.letter == 'Z') {
            anyZ = true;
            zNow = zAbsolute || zNow > 1e8 ? w.value * zScale : zNow + w.value * zScale;
            minZ = std::min (minZ, zNow);
         }
      }
   }

   Reader rd (options);
   Result &r = rd.r;
   r.lines = static_cast<int> (lines.size ());
   r.usesZ = anyZ;
   CutPoint pos;
   double z = anyZ ? 1e9 : 0.0; // unknown height: above the sheet until the program says
   double feed = options.feed, scale = 1.0, power = -1.0;
   bool absolute = true, beam = false, ended = false;
   bool marking = false; // torch-style marker (M9 on, M10 off)
   int motion = 0;
   // Every switching on, with what decides whether it pierced.
   struct Ignition {
      CutPoint at;
      int sheet, line;
      bool afterRapid, dwell, decided, cuts;
   };
   std::vector<Ignition> ignitions;
   bool pending = false, rapidSinceOff = true;
   std::set<char> axesWarned;

   auto cutting = [&] { return beam && (!anyZ || z < -1e-6); };

   for (size_t li = 0; li < lines.size (); ++li) {
      const int line = static_cast<int> (li);
      const std::string &s = clean[li];
      if (s.empty () || s == "%" || ended) {
         r.lineEnd.push_back (rd.t);
         continue;
      }
      std::vector<Word> ws;
      if (s[0] == 'O' && std::all_of (s.begin () + 1, s.end (), [] (char c) { return std::isdigit (static_cast<unsigned char> (c)); })) {
         r.lineEnd.push_back (rd.t); // program number
         continue;
      }
      if (s[0] == '/' || !words (s, ws)) {
         rd.warn (line, "?", "\u201c" + lines[li] + "\u201d is not understood");
         r.lineEnd.push_back (rd.t);
         continue;
      }
      bool dwellBlock = false, stopBlock = false, endBlock = false;
      bool hasXY = false, hasZ = false, hasR = false;
      double x = pos.x, y = pos.y, newZ = z, i = 0.0, j = 0.0, radius = 0.0, dwellValue = 0.0;
      bool dwellMs = false;
      const bool wasCutting = cutting ();
      for (const Word &w : ws) {
         // The postprocessor's own codes first (marking before cutting: a marker has its own).
         if (matches (markOnCodes, w.letter, w.value)) {
            beam = true;
            marking = true;
            continue;
         }
         if (matches (markOffCodes, w.letter, w.value) || matches (offCodes, w.letter, w.value)) {
            beam = false;
            marking = false;
            continue;
         }
         if (matches (onCodes, w.letter, w.value)) {
            beam = true;
            marking = false;
            continue;
         }
         if (w.letter == 'G') {
            const double g = w.value;
            if (g == 0 || g == 1 || g == 2 || g == 3) {
               motion = static_cast<int> (g);
            } else if (g == 4) {
               dwellBlock = true;
            } else if (g == 20 || g == 70) {
               scale = 25.4;
               r.inches = true;
            } else if (g == 21 || g == 71) {
               scale = 1.0;
            } else if (g == 90) {
               absolute = true;
            } else if (g == 91) {
               absolute = false;
            } else if (g == 41 || g == 42) {
               r.machineKerf = true;
            } else if (!(g == 17 || g == 18 || g == 19 || g == 40 || g == 43 || g == 49 || g == 53 || (g >= 54 && g <= 59) || g == 61 || g == 64
                         || g == 80 || g == 90.1 || g == 91.1 || g == 94 || g == 97 || g == 98 || g == 99 || g == 500)) {
               rd.warn (line, "G" + w.text, "G" + w.text + " is unknown: it has been ignored");
            }
         } else if (w.letter == 'M') {
            const int m = static_cast<int> (w.value);
            if (m == 0 || m == 1) {
               stopBlock = true;
            } else if (m == 2 || m == 30) {
               endBlock = true;
            } else if (m == 3 || m == 4 || (m == 7 && !m345)) {
               beam = true;
               marking = false;
            } else if (m == 5 || (m == 8 && !m345)) {
               beam = false;
            } else if (m == 9 && !m345) {
               beam = true; // plasma marker (Hypertherm)
               marking = true;
            } else if (m == 10 && !m345) {
               beam = false;
               marking = false;
            } else if (!(m == 6 || m == 7 || m == 8 || m == 9)) {
               rd.warn (line, "M" + w.text, "M" + w.text + " is unknown: it has been ignored");
            }
         } else if (w.letter == 'X' || w.letter == 'Y') {
            if (dwellBlock && w.letter == 'X') {
               dwellValue = w.value; // Fanuc: G04 X seconds
               dwellMs = options.dwellUnit == 2;
               continue;
            }
            hasXY = true;
            const double v = w.value * scale;
            if (w.letter == 'X') {
               x = absolute ? v : x + v;
            } else {
               y = absolute ? v : y + v;
            }
         } else if (w.letter == 'Z') {
            hasZ = true;
            newZ = absolute || z > 1e8 ? w.value * scale : z + w.value * scale;
         } else if (w.letter == 'I') {
            i = w.value * scale;
         } else if (w.letter == 'J') {
            j = w.value * scale;
         } else if (w.letter == 'R') {
            radius = w.value * scale;
            hasR = true;
         } else if (w.letter == 'F') {
            if (dwellBlock) {
               dwellValue = w.value; // Sinumerik: G4 F seconds
               dwellMs = options.dwellUnit == 2;
            } else if (w.value > 0) {
               feed = w.value * scale;
            }
         } else if (w.letter == 'P') {
            if (dwellBlock) {
               dwellValue = w.value;
               dwellMs = options.dwellUnit == 2 || (options.dwellUnit == 0 && w.text.find ('.') == std::string::npos && w.value >= 50); // Fanuc: P in ms
            }
         } else if (w.letter == 'K' && dwellBlock) {
            // Fagor 8055: G04 K in hundredths of a second
            dwellValue = options.dwellUnit == 1 || options.dwellUnit == 2 ? w.value : w.value / 100.0;
            dwellMs = options.dwellUnit == 2;
         } else if (w.letter == 'S') {
            power = w.value;
         } else if (w.letter == 'N' || w.letter == 'T' || w.letter == 'D' || w.letter == 'H' || w.letter == 'K' || w.letter == 'Q' || w.letter == 'L'
                    || w.letter == 'E') {
            // line numbers, tools, offsets
         } else if (w.letter == 'A' || w.letter == 'B' || w.letter == 'C' || w.letter == 'U' || w.letter == 'V' || w.letter == 'W') {
            if (axesWarned.insert (w.letter).second) {
               rd.warn (line, std::string ("axis") + w.letter, std::string ("the ") + w.letter + " axis is not drawn");
            }
         } else {
            rd.warn (line, std::string (1, w.letter), std::string ("the letter ") + w.letter + " is not known");
         }
      }

      // The beam went off: the next switching on has to come after a rapid to be a pierce.
      if (!beam) {
         pending = false;
      }
      if (hasZ && !hasXY) {
         // A plunge or a lift: time, no path.
         const double dz = std::fabs (newZ - (z > 1e8 ? newZ : z));
         rd.t += dz / std::max (1e-6, motion == 0 ? options.rapid : feed) * 60.0;
         z = newZ;
      } else if (hasZ) {
         z = newZ;
      }
      if (!wasCutting && cutting ()) {
         ++r.ignitions;
         ignitions.push_back (Ignition {pos, rd.sheet, line, rapidSinceOff, false, false, false});
         pending = true;
      }
      if (dwellBlock) {
         const double seconds = dwellMs ? dwellValue / 1000.0 : dwellValue;
         rd.t += std::max (0.0, seconds);
         r.dwellSeconds += std::max (0.0, seconds);
         if (pending && !ignitions.empty ()) {
            ignitions.back ().dwell = true;
         }
      }
      if (hasXY && !dwellBlock) {
         ProgramMove m;
         m.from = pos;
         m.to = CutPoint {x, y};
         m.line = line;
         const bool on = cutting ();
         if (motion == 0) {
            m.kind = ProgramMove::Rapid;
         } else if (!on) {
            m.kind = ProgramMove::Bridge;
         } else if (anyZ) {
            m.kind = z > 0.25 * minZ ? ProgramMove::Mark : z > minZ + 1e-3 ? ProgramMove::Bridge : ProgramMove::Cut;
         } else {
            m.kind = marking || (maxS > 0.0 && power >= 0.0 && power < 0.6 * maxS) ? ProgramMove::Mark : ProgramMove::Cut;
         }
         if (motion == 2 || motion == 3) {
            m.arc = motion;
            if (hasR) {
               const double d = dist (m.from, m.to);
               const double r2 = std::fabs (radius);
               if (d < 1e-9 || d > 2 * r2 + 1e-6) {
                  rd.warn (line, "R", "the arc does not fit with that radius");
                  m.arc = 0;
               } else {
                  const double h = std::sqrt (std::max (0.0, r2 * r2 - d * d / 4));
                  const CutPoint mid {(m.from.x + m.to.x) / 2, (m.from.y + m.to.y) / 2};
                  const CutPoint left {-(m.to.y - m.from.y) / d, (m.to.x - m.from.x) / d};
                  double side = motion == 3 ? 1.0 : -1.0;
                  if (radius < 0) {
                     side = -side; // more than half a turn
                  }
                  m.centre = CutPoint {mid.x + side * h * left.x, mid.y + side * h * left.y};
               }
            } else {
               m.centre = options.absoluteArcCentres ? CutPoint {i, j} : CutPoint {m.from.x + i, m.from.y + j};
               const double r0 = dist (m.centre, m.from), r1 = dist (m.centre, m.to);
               if (std::fabs (r0 - r1) > std::max (0.01, 0.002 * r0)) {
                  rd.warn (line, "radius", "the arc starts " + format (r0) + " mm from the centre and ends at " + format (r1) + " mm");
               }
               if (r0 < 1e-9) {
                  m.arc = 0;
               }
            }
         }
         if (m.kind == ProgramMove::Rapid) {
            rapidSinceOff = true;
         }
         if (pending && on && !ignitions.empty ()) {
            Ignition &ig = ignitions.back ();
            ig.decided = true;
            ig.cuts = m.kind == ProgramMove::Cut;
            pending = false;
         }
         rd.add (m, motion == 0 ? options.rapid : feed);
         pos = m.to;
         if (on && m.kind != ProgramMove::Rapid) {
            rapidSinceOff = false;
         }
      }
      if (stopBlock) {
         rd.stop ();
      }
      if (endBlock) {
         ended = true;
      }
      r.lineEnd.push_back (rd.t);
   }

   // Pierces: if the program waits after switching on (G4), those that wait; otherwise, those
   // that come after a rapid (not the switching on again after a micro-joint).
   const bool dwells = std::any_of (ignitions.begin (), ignitions.end (), [] (const Ignition &ig) { return ig.dwell; });
   for (const Ignition &ig : ignitions) {
      if (ig.decided && ig.cuts && (dwells ? ig.dwell : ig.afterRapid)) {
         r.pierces.push_back (Pierce {ig.at, ig.sheet, ig.line});
      }
      if (ig.decided && ig.cuts) {
         r.switchOns.push_back (Pierce {ig.at, ig.sheet, ig.line});
      }
   }
   r.beamOnAtEnd = cutting ();
   rd.finish ();
   return r;
}
} // namespace nestalis
