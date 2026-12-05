#include "nestalis/PostLearner.hpp"
#include "nestalis/ProgramReader.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <set>

namespace nestalis
{
namespace
{
struct Word {
   char letter {0};
   double value {0.0};
   std::string text; ///< the number as written
};

/// One line of the program, taken apart.
struct Line {
   std::string text; ///< as written, without its line number and comments, trimmed: what a template would be
   std::string comment; ///< what the comments say
   char commentKind {0}; ///< '(' or ';'
   bool numbered {false};
   std::string number; ///< the digits of its line number, as written
   std::vector<Word> words;
   bool parsed {false}; ///< only words
   int spaced {0}, packed {0}; ///< word boundaries with and without a space
};

enum class Kind { Empty, Percent, ProgramNumber, Rapid, Feed, ZMove, Dwell, Code };

std::string trim (const std::string &s)
{
   size_t a = 0, b = s.size ();
   while (a < b && std::isspace (static_cast<unsigned char> (s[a]))) {
      ++a;
   }
   while (b > a && std::isspace (static_cast<unsigned char> (s[b - 1]))) {
      --b;
   }
   return s.substr (a, b - a);
}

Line parse (const std::string &raw)
{
   Line l;
   std::string s = trim (raw);
   // The line number.
   if (s.size () > 1 && (s[0] == 'N' || s[0] == 'n') && std::isdigit (static_cast<unsigned char> (s[1]))) {
      size_t j = 1;
      while (j < s.size () && std::isdigit (static_cast<unsigned char> (s[j]))) {
         ++j;
      }
      l.numbered = true;
      l.number = s.substr (1, j - 1);
      s = trim (s.substr (j));
   }
   // Comments: "( … )" anywhere, or everything after ";".
   std::string code;
   int depth = 0;
   for (size_t i = 0; i < s.size (); ++i) {
      const char c = s[i];
      if (depth == 0 && c == ';') {
         l.comment += trim (s.substr (i + 1));
         if (!l.commentKind) {
            l.commentKind = ';';
         }
         break;
      }
      if (c == '(') {
         if (depth++ == 0 && !l.commentKind) {
            l.commentKind = '(';
         }
         continue;
      }
      if (c == ')' && depth > 0) {
         --depth;
         continue;
      }
      if (depth > 0) {
         l.comment += c;
      } else {
         code += c;
      }
   }
   l.text = trim (code);
   // The words.
   std::string packed;
   bool lastWasDigit = false;
   for (char c : l.text) {
      if (std::isspace (static_cast<unsigned char> (c))) {
         if (lastWasDigit) {
            lastWasDigit = false;
            // a space after a number: counted when the next letter comes
            packed += ' ';
         }
         continue;
      }
      if (std::isalpha (static_cast<unsigned char> (c)) && !packed.empty ()) {
         if (packed.back () == ' ') {
            ++l.spaced;
         } else {
            ++l.packed;
         }
      }
      if (!packed.empty () && packed.back () == ' ') {
         packed.pop_back ();
      }
      packed += static_cast<char> (std::toupper (static_cast<unsigned char> (c)));
      lastWasDigit = std::isdigit (static_cast<unsigned char> (c)) || c == '.';
   }
   if (!packed.empty () && packed.back () == ' ') {
      packed.pop_back ();
   }
   size_t i = 0;
   l.parsed = !packed.empty ();
   while (i < packed.size () && l.parsed) {
      const char letter = packed[i];
      if (!std::isalpha (static_cast<unsigned char> (letter))) {
         l.parsed = false;
         break;
      }
      size_t j = i + 1;
      if (j < packed.size () && (packed[j] == '+' || packed[j] == '-')) {
         ++j;
      }
      const size_t start = j;
      while (j < packed.size () && (std::isdigit (static_cast<unsigned char> (packed[j])) || packed[j] == '.')) {
         ++j;
      }
      if (j == start) {
         l.parsed = false;
         break;
      }
      const std::string number = packed.substr (i + 1, j - i - 1);
      l.words.push_back (Word {letter, std::strtod (number.c_str (), nullptr), number});
      i = j;
   }
   return l;
}

const Word *find (const Line &l, char letter)
{
   for (const Word &w : l.words) {
      if (w.letter == letter) {
         return &w;
      }
   }
   return nullptr;
}

bool has (const Line &l, char letter, double value)
{
   return std::any_of (l.words.begin (), l.words.end (), [&] (const Word &w) { return w.letter == letter && std::fabs (w.value - value) < 1e-9; });
}

/// The most common of a list (the first one seen, on a tie); empty if the list is.
template <typename T> T mostCommon (const std::vector<T> &v, int *times = nullptr)
{
   std::map<T, int> n;
   T best {};
   int top = 0;
   for (const T &x : v) {
      if (++n[x] > top) {
         top = n[x];
         best = x;
      }
   }
   if (times) {
      *times = top;
   }
   return best;
}

/// "M03 S1000" -> "M03 S{power}", with the S value given back.
std::string withPower (const std::string &text, double *s, const char *placeholder = "{power}")
{
   std::string out;
   for (size_t i = 0; i < text.size (); ++i) {
      const char c = text[i];
      if ((c == 'S' || c == 's') && (i == 0 || !std::isalpha (static_cast<unsigned char> (text[i - 1]))) && i + 1 < text.size ()
          && std::isdigit (static_cast<unsigned char> (text[i + 1]))) {
         size_t j = i + 1;
         while (j < text.size () && (std::isdigit (static_cast<unsigned char> (text[j])) || text[j] == '.')) {
            ++j;
         }
         if (s) {
            *s = std::strtod (text.substr (i + 1, j - i - 1).c_str (), nullptr);
         }
         out += c;
         out += placeholder;
         i = j - 1;
         continue;
      }
      out += c;
   }
   return out;
}

/// "G04 P500" -> "G04 P{ms}", "G4 X0.5" -> "G4 X{s}", "G04 K50" -> "G04 K{cs}".
std::string dwellTemplate (const Line &l)
{
   const std::string &t = l.text;
   for (size_t i = 0; i < t.size (); ++i) {
      const char c = static_cast<char> (std::toupper (static_cast<unsigned char> (t[i])));
      if ((c == 'P' || c == 'X' || c == 'F' || c == 'K' || c == 'U') && i + 1 < t.size ()
          && (std::isdigit (static_cast<unsigned char> (t[i + 1])) || t[i + 1] == '.')) {
         size_t j = i + 1;
         while (j < t.size () && (std::isdigit (static_cast<unsigned char> (t[j])) || t[j] == '.')) {
            ++j;
         }
         const std::string number = t.substr (i + 1, j - i - 1);
         const double v = std::strtod (number.c_str (), nullptr);
         std::string unit = "{s}";
         if (c == 'K') {
            unit = "{cs}";
         } else if (c == 'P' && number.find ('.') == std::string::npos && v >= 50) {
            unit = "{ms}";
         }
         return t.substr (0, i + 1) + unit + t.substr (j);
      }
   }
   return t;
}

struct Gap {
   std::vector<size_t> lines; ///< code and dwell lines between two moves
   int before {0}; ///< 0 nothing, 1 rapid, 2 feed
   int after {0}; ///< 0 the end, 1 rapid, 2 feed
};

void learnEssi (const std::vector<std::string> &rawLines, PostLearner::Result &r)
{
   PostProcessor p = PostProcessor::byId ("essi");
   std::vector<std::string> start, end;
   std::map<int, int> codes;
   bool moved = false, arcs = false;
   int lastMove = -1;
   std::vector<std::string> clean;
   for (const std::string &raw : rawLines) {
      std::string s;
      for (char c : raw) {
         if (!std::isspace (static_cast<unsigned char> (c))) {
            s += c;
         }
      }
      clean.push_back (s);
   }
   bool comment = false;
   for (size_t i = 0; i < clean.size (); ++i) {
      const std::string &s = clean[i];
      if (s.empty ()) {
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
      if (s[0] == '+' || s[0] == '-') {
         moved = true;
         lastMove = static_cast<int> (i);
         int signs = 0;
         for (char c : s) {
            signs += c == '+' || c == '-';
         }
         arcs = arcs || signs >= 5;
         continue;
      }
      if (!moved) {
         start.push_back (s);
      }
      if (std::isdigit (static_cast<unsigned char> (s[0]))) {
         ++codes[std::atoi (s.c_str ())];
      }
   }
   for (size_t i = lastMove < 0 ? clean.size () : static_cast<size_t> (lastMove) + 1; i < clean.size (); ++i) {
      if (!clean[i].empty () && clean[i] != "5" && clean[i] != "6" && clean[i] != "8" && clean[i] != "54" && clean[i] != "38") {
         end.push_back (clean[i]);
      }
   }
   // The program start: what comes before the first move that is not a code of the contours.
   std::vector<std::string> programStart, setup;
   for (const std::string &s : start) {
      if (s == "%") {
         programStart.push_back (s);
      } else if (s != "5" && s != "6" && s != "7" && s != "53" && s != "29" && s != "30" && s != "38") {
         setup.push_back (s);
      }
   }
   p.programStart = programStart;
   p.setup = setup;
   if (!end.empty ()) {
      p.programEnd = end;
   }
   p.beamOn = codes[53] > codes[7] ? "53" : "7";
   p.beamOff = codes[54] > codes[8] ? "54" : "8";
   p.machineKerf = codes[29] + codes[30] > 0;
   p.kerfOn = codes[30] > codes[29] ? "30" : "29";
   p.pierceDwell = codes[41] > 0;
   p.arcs = arcs;
   r.found.emplace_back ("Kind of program", "ESSI");
   r.found.emplace_back ("Switch on", p.beamOn);
   r.found.emplace_back ("Switch off", p.beamOff);
   r.found.emplace_back ("Kerf on the machine", p.machineKerf ? p.kerfOn + " / " + p.kerfOff : "no");
   r.found.emplace_back ("Arcs", arcs ? "yes" : "none (straight lines)");
   r.found.emplace_back ("End of program", end.empty () ? "0" : end.front ());
   r.unsure.push_back ("Units of the moves");
   p.essiUnit = 0.1;
   r.post = p;
}
} // namespace

PostLearner::Result PostLearner::learn (const std::string &program, const std::string &fileName)
{
   Result r;
   // What the reader makes of it: the dialect, and whether there are moves at all.
   const ProgramReader::Result read = ProgramReader::read (program);
   std::vector<std::string> rawLines;
   {
      std::string cur;
      for (char c : program) {
         if (c == '\n') {
            rawLines.push_back (cur);
            cur.clear ();
         } else if (c != '\r') {
            cur += c;
         }
      }
      if (!cur.empty ()) {
         rawLines.push_back (cur);
      }
   }
   r.lines = static_cast<int> (rawLines.size ());
   r.understood = !read.moves.empty ();
   // Name and extension from the file.
   std::string base = fileName, extension;
   {
      const size_t slash = base.find_last_of ("/\\");
      if (slash != std::string::npos) {
         base = base.substr (slash + 1);
      }
      const size_t dot = base.find_last_of ('.');
      if (dot != std::string::npos && dot > 0) {
         extension = base.substr (dot + 1);
         base = base.substr (0, dot);
      }
   }
   auto finish = [&] (PostProcessor &p) {
      std::string id;
      for (char c : base.empty () ? std::string ("program") : base) {
         id += std::isalnum (static_cast<unsigned char> (c)) ? static_cast<char> (std::tolower (static_cast<unsigned char> (c))) : '-';
      }
      p.id = "learned-" + id;
      p.name = base.empty () ? "Learned from a program" : "Learned from " + base;
      p.description = "Made by Nestalis from a program of the machine" + (base.empty () ? std::string () : " (" + base + ")")
                      + ": its comments, numbers, codes and start and end. Check the program it writes before the first cut.";
      if (!extension.empty ()) {
         std::string e;
         for (char c : extension) {
            e += static_cast<char> (std::tolower (static_cast<unsigned char> (c)));
         }
         p.extension = e;
      }
      p.crlf = program.find ("\r\n") != std::string::npos;
   };
   if (read.hpgl || read.dxf) {
      r.post = PostProcessor::byId (read.hpgl ? "hpgl" : "dxf");
      r.found.emplace_back ("Kind of program", read.hpgl ? "HP-GL" : "DXF");
      r.contours = static_cast<int> (read.pierces.size ());
      finish (r.post);
      return r;
   }
   if (read.essi) {
      learnEssi (rawLines, r);
      r.contours = static_cast<int> (read.pierces.size ());
      finish (r.post);
      return r;
   }

   PostProcessor p = PostProcessor::byId ("iso");
   std::vector<Line> lines;
   lines.reserve (rawLines.size ());
   for (const std::string &raw : rawLines) {
      lines.push_back (parse (raw));
   }

   // ---- format: comments, line numbers, spaces, digits, decimals
   int paren = 0, semi = 0, numbered = 0, codeLines = 0, spaced = 0, packed = 0;
   bool asciiOnly = true;
   std::vector<long> numbers;
   size_t numberDigits = 0;
   bool padded = false;
   int twoDigit = 0, oneDigit = 0;
   size_t decimals = 0;
   bool trailingZero = false, pointOnly = false, anyWithoutPoint = false;
   bool inches = false, incremental = false;
   for (const Line &l : lines) {
      if (l.commentKind == '(') {
         ++paren;
      } else if (l.commentKind == ';') {
         ++semi;
      }
      for (char c : l.comment) {
         asciiOnly = asciiOnly && static_cast<unsigned char> (c) < 0x80;
      }
      if (l.text.empty ()) {
         continue;
      }
      ++codeLines;
      if (l.numbered) {
         ++numbered;
         numbers.push_back (std::atol (l.number.c_str ()));
         numberDigits = std::max (numberDigits, l.number.size ());
         padded = padded || (l.number.size () > 1 && l.number[0] == '0');
      }
      spaced += l.spaced;
      packed += l.packed;
      for (const Word &w : l.words) {
         if ((w.letter == 'G' || w.letter == 'M') && w.value < 10 && w.text.find ('.') == std::string::npos) {
            (w.text.size () >= 2 && w.text[0] == '0' ? twoDigit : oneDigit)++;
         }
         if (w.letter == 'X' || w.letter == 'Y' || w.letter == 'I' || w.letter == 'J' || w.letter == 'R') {
            const size_t dot = w.text.find ('.');
            if (dot == std::string::npos) {
               anyWithoutPoint = true;
            } else {
               const size_t frac = w.text.size () - dot - 1;
               decimals = std::max (decimals, frac);
               if (frac == 0) {
                  pointOnly = true;
               } else if (w.text.back () == '0') {
                  trailingZero = true;
               }
            }
         }
         if (w.letter == 'G' && (w.value == 20 || w.value == 70)) {
            inches = true;
         }
         if (w.letter == 'G' && w.value == 91) {
            incremental = true;
         }
         if (w.letter == 'G' && w.value == 90) {
            incremental = false;
         }
      }
   }
   if (paren == 0 && semi == 0) {
      p.commentOpen = p.commentClose = "";
   } else if (semi > paren) {
      p.commentOpen = ";";
      p.commentClose = "";
   } else {
      p.commentOpen = "(";
      p.commentClose = ")";
   }
   p.asciiComments = asciiOnly;
   p.lineNumbers = codeLines > 0 && numbered * 2 > codeLines;
   if (p.lineNumbers && !numbers.empty ()) {
      p.lineStart = static_cast<int> (numbers.front ());
      std::vector<long> steps;
      long top = numbers.front ();
      bool wrapped = false;
      for (size_t i = 1; i < numbers.size (); ++i) {
         if (numbers[i] > numbers[i - 1]) {
            steps.push_back (numbers[i] - numbers[i - 1]);
         } else {
            wrapped = true;
         }
         top = std::max (top, numbers[i]);
      }
      p.lineStep = steps.empty () ? 10 : static_cast<int> (mostCommon (steps));
      p.lineDigits = padded ? static_cast<int> (numberDigits) : 0;
      p.lineWrap = wrapped ? static_cast<int> (top) : 0;
   }
   p.spaces = spaced >= packed;
   p.twoDigitCodes = twoDigit > oneDigit;
   p.trimZeros = !trailingZero;
   // With the zeros trimmed, the decimals seen are only the fewest it takes (a part in whole mm shows
   // none): at least 3 (4 in inches), not to round the parts. With fixed decimals, those.
   p.decimals = std::clamp (static_cast<int> (decimals), p.trimZeros ? (inches ? 4 : 3) : 0, 6);
   p.decimalPoint = pointOnly && !anyWithoutPoint;
   p.inches = inches;
   p.incremental = incremental;

   // ---- moves, and the lines between them
   std::vector<Kind> kinds (lines.size (), Kind::Empty);
   int motion = 0;
   bool modalCodes = false, modalCoordinates = false, anyZ = false, arcs = false, radius = false;
   double errRelative = 0.0, errAbsolute = 0.0;
   double x = 0.0, y = 0.0, scale = inches ? 25.4 : 1.0;
   bool absolute = !incremental;
   std::vector<double> zValues;
   for (size_t i = 0; i < lines.size (); ++i) {
      const Line &l = lines[i];
      if (l.text.empty ()) {
         continue;
      }
      if (l.text == "%") {
         kinds[i] = Kind::Percent;
         continue;
      }
      if ((l.text[0] == 'O' || l.text[0] == 'o' || l.text[0] == ':') && l.words.size () <= 1) {
         kinds[i] = Kind::ProgramNumber;
         continue;
      }
      bool g = false, xy = false, z = false, dwell = false;
      bool hasX = false, hasY = false;
      for (const Word &w : l.words) {
         if (w.letter == 'G') {
            if (w.value == 0 || w.value == 1 || w.value == 2 || w.value == 3) {
               motion = static_cast<int> (w.value);
               g = true;
            } else if (w.value == 4) {
               dwell = true;
            } else if (w.value == 90) {
               absolute = true;
            } else if (w.value == 91) {
               absolute = false;
            }
         } else if (w.letter == 'X' || w.letter == 'Y') {
            (w.letter == 'X' ? hasX : hasY) = true;
            xy = true;
         } else if (w.letter == 'Z') {
            z = true;
         }
      }
      if (dwell) {
         kinds[i] = Kind::Dwell;
         continue;
      }
      if (xy) {
         kinds[i] = motion == 0 ? Kind::Rapid : Kind::Feed;
         modalCodes = modalCodes || !g;
         modalCoordinates = modalCoordinates || !(hasX && hasY);
         const double nx = hasX ? (absolute ? find (l, 'X')->value * scale : x + find (l, 'X')->value * scale) : x;
         const double ny = hasY ? (absolute ? find (l, 'Y')->value * scale : y + find (l, 'Y')->value * scale) : y;
         if (motion == 2 || motion == 3) {
            arcs = true;
            const Word *wi = find (l, 'I'), *wj = find (l, 'J'), *wr = find (l, 'R');
            if (wr) {
               radius = true;
            } else if (wi || wj) {
               const double ci = wi ? wi->value * scale : 0.0, cj = wj ? wj->value * scale : 0.0;
               // The centre must be as far from both ends: which reading of I J makes it so?
               const double rx = x + ci, ry = y + cj;
               errRelative += std::fabs (std::hypot (rx - x, ry - y) - std::hypot (rx - nx, ry - ny));
               errAbsolute += std::fabs (std::hypot (ci - x, cj - y) - std::hypot (ci - nx, cj - ny));
            }
         }
         x = nx;
         y = ny;
         if (z) {
            anyZ = true;
            zValues.push_back (find (l, 'Z')->value * scale);
         }
         continue;
      }
      if (z) {
         kinds[i] = Kind::ZMove;
         anyZ = true;
         zValues.push_back (find (l, 'Z')->value * scale);
         continue;
      }
      kinds[i] = Kind::Code;
   }
   p.modalCodes = modalCodes;
   p.modalCoordinates = modalCoordinates;
   p.arcs = arcs;
   p.arcCentre = radius ? PostProcessor::ArcCentre::Radius
                 : errAbsolute + 1e-6 < errRelative ? PostProcessor::ArcCentre::Absolute
                                                    : PostProcessor::ArcCentre::Relative;

   // ---- Z axis: a router goes down to cut and up between contours
   const bool router = anyZ && std::any_of (zValues.begin (), zValues.end (), [] (double v) { return v < -0.01; })
                       && std::any_of (zValues.begin (), zValues.end (), [] (double v) { return v > 0.01; });

   // ---- the gaps between moves: switching on, off, dwells, kerf, stops
   size_t firstMove = lines.size (), lastMove = 0;
   for (size_t i = 0; i < lines.size (); ++i) {
      if (kinds[i] == Kind::Rapid || kinds[i] == Kind::Feed) {
         firstMove = std::min (firstMove, i);
         lastMove = i;
      }
   }
   if (firstMove == lines.size ()) {
      r.understood = false;
      r.post = p;
      finish (r.post);
      return r;
   }
   std::vector<Gap> gaps;
   {
      Gap cur;
      int last = 0;
      for (size_t i = firstMove; i < lines.size (); ++i) {
         const Kind k = kinds[i];
         if (k == Kind::Rapid || k == Kind::Feed || (router && k == Kind::ZMove)) {
            const int now = k == Kind::Rapid ? 1 : 2;
            if (!cur.lines.empty ()) {
               cur.before = last;
               cur.after = now;
               gaps.push_back (cur);
            }
            cur = Gap {};
            if (k != Kind::ZMove) {
               last = now;
            }
         } else if (k == Kind::Code || k == Kind::Dwell) {
            cur.lines.push_back (i);
         }
      }
      if (!cur.lines.empty ()) {
         cur.before = last;
         cur.after = 0;
         gaps.push_back (cur);
      }
   }
   auto isStop = [&] (const Line &l) { return has (l, 'M', 0) || has (l, 'M', 1); };
   auto isEnd = [&] (const Line &l) { return has (l, 'M', 2) || has (l, 'M', 30); };
   auto isKerfOn = [&] (const Line &l) { return has (l, 'G', 41) || has (l, 'G', 42); };
   auto isKerfOff = [&] (const Line &l) { return has (l, 'G', 40) && l.words.size () <= 2; };

   // Switching on: from a rapid to a feed. The last code is the beam; codes before it, the start of a contour.
   struct On {
      std::vector<std::string> before;
      std::string on;
      std::string dwell;
      std::string kerf;
      double s {-1.0};
   };
   std::vector<On> ons;
   // Switching off: from a feed to a rapid (or the end). The first code is the beam; codes after, the end of a contour.
   struct Off {
      std::string off;
      std::vector<std::string> after;
      std::string kerf;
      std::string stop;
      size_t gap {0};
   };
   std::vector<Off> offs;
   std::vector<std::string> stops;
   for (size_t gi = 0; gi < gaps.size (); ++gi) {
      const Gap &g = gaps[gi];
      if (g.before != 2 && g.after == 2) {
         On on;
         std::vector<std::string> codes;
         for (size_t i : g.lines) {
            const Line &l = lines[i];
            if (kinds[i] == Kind::Dwell) {
               on.dwell = dwellTemplate (l);
            } else if (isKerfOn (l)) {
               on.kerf = l.text;
            } else if (isStop (l)) {
               stops.push_back (l.text);
            } else {
               codes.push_back (l.text);
            }
         }
         if (!codes.empty ()) {
            on.on = codes.back ();
            codes.pop_back ();
            on.before = codes;
            withPower (on.on, &on.s);
         }
         ons.push_back (on);
      } else if (g.before == 2 && g.after != 2) {
         Off off;
         off.gap = gi;
         bool first = true;
         for (size_t i : g.lines) {
            const Line &l = lines[i];
            if (isKerfOff (l)) {
               off.kerf = l.text;
            } else if (isStop (l)) {
               off.stop = l.text;
               stops.push_back (l.text);
            } else if (isEnd (l)) {
               break;
            } else if (first) {
               off.off = l.text;
               first = false;
            } else {
               off.after.push_back (l.text);
            }
         }
         offs.push_back (off);
      } else if (g.before == 1 && g.after == 1) {
         for (size_t i : g.lines) {
            if (isStop (lines[i])) {
               stops.push_back (lines[i].text);
            }
         }
      }
   }

   // The beam: the most common switching on, and its power (the highest S).
   // Full power: the highest S anywhere (some programs switch on with a bare M3 and set S apart).
   double topS = -1.0;
   std::vector<std::string> onCodes;
   for (const Line &l : lines) {
      if (const Word *s = find (l, 'S')) {
         topS = std::max (topS, s->value);
      }
   }
   for (const On &o : ons) {
      if (!o.on.empty () && (o.s < 0 || o.s >= topS)) {
         onCodes.push_back (withPower (o.on, nullptr));
      }
   }
   // Engraving: a switching on at lower power, or with a code of its own.
   const std::string cutOn = mostCommon (onCodes);
   std::vector<std::string> markCodes;
   for (const On &o : ons) {
      if (o.on.empty ()) {
         continue;
      }
      const std::string t = withPower (o.on, nullptr);
      if ((o.s >= 0 && o.s < topS) || (t != cutOn && t.substr (0, t.find (' ')) != cutOn.substr (0, cutOn.find (' ')))) {
         markCodes.push_back (t);
      }
   }
   const bool hasMarks = !markCodes.empty ();
   if (!router && !cutOn.empty ()) {
      p.beamOn = cutOn;
      if (topS > 0) {
         p.powerScale = static_cast<int> (std::lround (topS));
      }
      p.markOn = hasMarks ? mostCommon (markCodes) : cutOn.find ("{power}") != std::string::npos ? cutOn : cutOn + " S{power}";
   }
   // Which switchings on were for engraving (each one is followed by its switching off: the lists go in step).
   std::vector<bool> marking (ons.size (), false);
   for (size_t i = 0; i < ons.size () && hasMarks; ++i) {
      const On &o = ons[i];
      marking[i] = !o.on.empty () && ((o.s >= 0 && o.s < topS) || withPower (o.on, nullptr) != cutOn);
   }
   // What comes before switching on, and the dwell, in most cut contours.
   std::vector<std::string> befores, dwells, kerfs;
   int withDwell = 0, cutCount = 0;
   for (size_t i = 0; i < ons.size (); ++i) {
      if (marking[i]) {
         continue;
      }
      const On &o = ons[i];
      ++cutCount;
      std::string joined;
      for (const std::string &b : o.before) {
         joined += b + "\n";
      }
      befores.push_back (joined);
      if (!o.dwell.empty ()) {
         ++withDwell;
         dwells.push_back (o.dwell);
      }
      if (!o.kerf.empty ()) {
         kerfs.push_back (o.kerf);
      }
   }
   int times = 0;
   const std::string before = mostCommon (befores, &times);
   p.contourStart.clear ();
   if (!before.empty () && times * 2 > cutCount) {
      size_t a = 0;
      for (size_t b = before.find ('\n'); b != std::string::npos; a = b + 1, b = before.find ('\n', a)) {
         p.contourStart.push_back (before.substr (a, b - a));
      }
   }
   p.pierceDwell = withDwell * 2 > cutCount;
   if (!dwells.empty ()) {
      p.dwell = mostCommon (dwells);
   }
   p.machineKerf = !kerfs.empty () && static_cast<int> (kerfs.size ()) * 2 > cutCount;
   if (p.machineKerf) {
      p.kerfOn = mostCommon (kerfs);
   }
   // Switching off: the most common; for engraving, its own if it has one.
   std::vector<std::string> cutOffs, markOffs, afters, kerfOffs;
   std::vector<std::string> lastMarkAfter;
   for (size_t i = 0; i < offs.size (); ++i) {
      const Off &o = offs[i];
      const bool mark = i < marking.size () && marking[i];
      if (!o.off.empty ()) {
         (mark ? markOffs : cutOffs).push_back (o.off);
      }
      if (!o.kerf.empty ()) {
         kerfOffs.push_back (o.kerf);
      }
      if (mark && (i + 1 >= marking.size () || !marking[i + 1])) {
         lastMarkAfter = o.after; // the last stroke: what goes back to cutting
      } else if (!mark) {
         std::string joined;
         for (const std::string &a : o.after) {
            joined += a + "\n";
         }
         afters.push_back (joined);
      }
   }
   if (!router && !cutOffs.empty ()) {
      p.beamOff = mostCommon (cutOffs);
   }
   const std::string markOff = markOffs.empty () ? std::string () : mostCommon (markOffs);
   p.markOff = markOff == p.beamOff ? std::string () : markOff;
   if (!kerfOffs.empty ()) {
      p.kerfOff = mostCommon (kerfOffs);
   }
   const std::string after = mostCommon (afters, &times);
   p.contourEnd.clear ();
   std::vector<std::string> endOfContour;
   if (!after.empty () && times * 2 > static_cast<int> (afters.size ())) {
      size_t a = 0;
      for (size_t b = after.find ('\n'); b != std::string::npos; a = b + 1, b = after.find ('\n', a)) {
         endOfContour.push_back (after.substr (a, b - a));
      }
      p.contourEnd = endOfContour;
   }
   // After engraving: what follows the last stroke and is not the end of every contour.
   p.afterMarks.clear ();
   if (hasMarks) {
      for (const std::string &a : lastMarkAfter) {
         if (std::find (endOfContour.begin (), endOfContour.end (), a) == endOfContour.end ()) {
            p.afterMarks = withPower (a, nullptr);
            break;
         }
      }
   }
   if (!stops.empty ()) {
      p.sheetChange = mostCommon (stops);
   }

   // ---- start and end of the program
   p.programStart.clear ();
   p.setup.clear ();
   std::string spindle;
   for (size_t i = 0; i < firstMove; ++i) {
      const Line &l = lines[i];
      if (kinds[i] == Kind::Percent) {
         p.programStart.push_back ("%");
      } else if (kinds[i] == Kind::ProgramNumber) {
         const std::string digits = l.text.substr (1);
         p.programNumber = std::atoi (digits.c_str ());
         p.programStart.push_back (l.text.substr (0, 1) + "{program}");
      } else if (kinds[i] == Kind::Code) {
         if (router && (has (l, 'M', 3) || has (l, 'M', 4))) {
            spindle = l.text;
         } else {
            p.setup.push_back (l.text);
         }
      }
   }
   p.programEnd.clear ();
   for (size_t i = lastMove + 1; i < lines.size (); ++i) {
      const Kind k = kinds[i];
      const Line &l = lines[i];
      if (k == Kind::Percent) {
         p.programEnd.push_back ("%");
      } else if (k == Kind::Code) {
         if (router && has (l, 'M', 5) && p.programEnd.empty ()) {
            continue; // the spindle stops before the end: Nestalis writes it
         }
         p.programEnd.push_back (l.text);
      }
   }
   if (p.programEnd.empty ()) {
      p.programEnd = {"M30"};
      r.unsure.push_back ("End of program");
   }

   // ---- a router
   p.useZ = router;
   if (router) {
      std::vector<double> up, down;
      for (double v : zValues) {
         (v > 0 ? up : down).push_back (v / scale);
      }
      p.zSafe = mostCommon (up) * scale;
      p.zDepth = *std::min_element (down.begin (), down.end ()) * scale;
      // Micro-joints: passes between the depth and the surface, deeper than an engraving.
      std::vector<double> tabs;
      for (double v : down) {
         const double mm = v * scale;
         if (mm > p.zDepth + 1e-3 && mm < 0.25 * p.zDepth) {
            tabs.push_back (mm);
         }
      }
      p.zTab = tabs.empty () ? 1.0 : mostCommon (tabs) - p.zDepth;
      if (tabs.empty ()) {
         r.unsure.push_back ("Micro-joint tabs");
      }
      if (!spindle.empty ()) {
         double rpm = 0.0;
         p.beamOn = withPower (spindle, &rpm, "{rpm}");
         if (rpm > 0) {
            p.spindleRpm = static_cast<int> (std::lround (rpm));
         }
      }
      p.markOn = "M3 S{power}";
   }

   // ---- what was found, in words
   r.found.emplace_back ("Kind of program", "G-code");
   r.found.emplace_back ("Comments", p.commentOpen.empty () ? "none" : p.commentOpen == "(" ? "( )" : ";");
   r.found.emplace_back ("Line numbers", p.lineNumbers ? "N" + std::to_string (p.lineStart) + ", step " + std::to_string (p.lineStep)
                                                                 + (p.lineDigits ? ", " + std::to_string (p.lineDigits) + " digits" : std::string ())
                                                                 + (p.lineWrap ? ", up to " + std::to_string (p.lineWrap) : std::string ())
                                                           : "none");
   r.found.emplace_back ("Decimals", std::to_string (p.decimals) + (p.trimZeros ? "" : ", fixed") + (p.decimalPoint ? ", always a point" : ""));
   r.found.emplace_back ("Codes", p.twoDigitCodes ? "G00 G01 M03" : "G0 G1 M3");
   r.found.emplace_back ("Spaces between words", p.spaces ? "yes" : "no");
   r.found.emplace_back ("Units", p.inches ? "inches" : "mm");
   r.found.emplace_back ("Coordinates", p.incremental ? "incremental (G91)" : "absolute (G90)");
   r.found.emplace_back ("Arcs", !p.arcs                                                ? "none (straight lines)"
                                 : p.arcCentre == PostProcessor::ArcCentre::Radius   ? "G2/G3 with R"
                                 : p.arcCentre == PostProcessor::ArcCentre::Absolute ? "G2/G3 with I J absolute"
                                                                                       : "G2/G3 with I J from the start");
   if (p.modalCodes || p.modalCoordinates) {
      r.found.emplace_back ("Modal words", std::string (p.modalCodes ? "G" : "") + (p.modalCodes && p.modalCoordinates ? ", " : "")
                                                 + (p.modalCoordinates ? "X Y" : ""));
   }
   auto joined = [] (const std::vector<std::string> &v) {
      std::string s;
      for (const std::string &x : v) {
         s += (s.empty () ? "" : " · ") + x;
      }
      return s.empty () ? std::string ("none") : s;
   };
   if (router) {
      char z[120];
      std::snprintf (z, sizeof z, "safe %g, depth %g, tabs %g mm", p.zSafe, p.zDepth, p.zTab);
      r.found.emplace_back ("Z axis", z);
      r.found.emplace_back ("Spindle", p.beamOn);
   } else {
      r.found.emplace_back ("Switch on", p.beamOn);
      r.found.emplace_back ("Switch off", p.beamOff);
      if (!p.contourStart.empty ()) {
         r.found.emplace_back ("Before switching on", joined (p.contourStart));
      }
      if (!p.contourEnd.empty ()) {
         r.found.emplace_back ("After switching off", joined (p.contourEnd));
      }
      r.found.emplace_back ("Pierce dwell", p.pierceDwell ? p.dwell : "none");
      if (hasMarks) {
         r.found.emplace_back ("Engraving", p.markOn + (p.markOff.empty () ? std::string () : " / " + p.markOff));
      } else {
         r.unsure.push_back ("Engraving");
      }
   }
   r.found.emplace_back ("Kerf on the machine", p.machineKerf ? p.kerfOn + " / " + p.kerfOff : "no");
   r.found.emplace_back ("Program start", joined (p.programStart));
   r.found.emplace_back ("Setup", joined (p.setup));
   r.found.emplace_back ("End of program", joined (p.programEnd));
   if (!stops.empty ()) {
      r.found.emplace_back ("Between sheets", p.sheetChange);
   } else {
      r.unsure.push_back ("Between sheets");
   }
   r.unsure.push_back ("Where the origin is");
   r.post = p;
   finish (r.post);
   // The contours, read again now that the codes of this control are known.
   r.contours = static_cast<int> (ProgramReader::read (program, r.post.readerOptions ()).pierces.size ());
   return r;
}
} // namespace nestalis
