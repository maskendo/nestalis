#include "nestalis/ManualAssistant.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <map>
#include <set>

namespace nestalis
{
namespace
{
std::string lower (const std::string &s)
{
   std::string out = s;
   for (char &c : out) {
      c = static_cast<char> (std::tolower (static_cast<unsigned char> (c)));
   }
   return out;
}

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

bool containsAny (const std::string &lowered, const std::vector<std::string> &words)
{
   return std::any_of (words.begin (), words.end (), [&] (const std::string &w) { return lowered.find (w) != std::string::npos; });
}

/// For comparing quotes: lower case, no spaces, no hyphenation, plain quotes and dashes.
std::string squeeze (const std::string &s)
{
   std::string out;
   out.reserve (s.size ());
   for (size_t i = 0; i < s.size (); ++i) {
      const unsigned char c = static_cast<unsigned char> (s[i]);
      if (std::isspace (c)) {
         continue;
      }
      // UTF-8 typographic quotes, dashes and the soft hyphen, as plain ones (or nothing).
      if (c == 0xE2 && i + 2 < s.size () && static_cast<unsigned char> (s[i + 1]) == 0x80) {
         const unsigned char d = static_cast<unsigned char> (s[i + 2]);
         if (d == 0x9C || d == 0x9D || d == 0x9E) {
            out += '"';
            i += 2;
            continue;
         }
         if (d == 0x98 || d == 0x99) {
            out += '\'';
            i += 2;
            continue;
         }
         if (d == 0x93 || d == 0x94) {
            out += '-';
            i += 2;
            continue;
         }
      }
      if (c == 0xC2 && i + 1 < s.size () && static_cast<unsigned char> (s[i + 1]) == 0xAD) {
         ++i;
         continue;
      }
      out += static_cast<char> (std::tolower (c));
   }
   return out;
}

/// A sentence or line of the text round a position.
std::string around (const std::string &text, size_t at, size_t before, size_t after)
{
   const size_t a = at > before ? at - before : 0;
   return text.substr (a, std::min (text.size () - a, before + after));
}

/// The line of text that holds position @p at (tables in PDFs come out a row per line).
std::string lineAt (const std::string &text, size_t at)
{
   size_t a = text.rfind ('\n', at);
   a = a == std::string::npos ? 0 : a + 1;
   size_t b = text.find ('\n', at);
   b = b == std::string::npos ? text.size () : b;
   return text.substr (a, b - a);
}

/// The sentence that holds position @p at (from the last full stop or blank line).
std::string sentenceAt (const std::string &text, size_t at)
{
   size_t a = at;
   while (a > 0 && at - a < 400) {
      const char c = text[a - 1];
      if ((c == '.' && (a >= text.size () || std::isspace (static_cast<unsigned char> (text[a])))) || (c == '\n' && a >= 2 && text[a - 2] == '\n')) {
         break;
      }
      --a;
   }
   size_t b = at;
   while (b < text.size () && b - at < 400) {
      const char c = text[b];
      ++b;
      if ((c == '.' && (b >= text.size () || std::isspace (static_cast<unsigned char> (text[b])))) || (c == '\n' && b < text.size () && text[b] == '\n')) {
         break;
      }
   }
   return trim (text.substr (a, b - a));
}

/// A short quote: the text, cut to at most 200 characters (on a character boundary).
std::string shortQuote (std::string s)
{
   for (char &c : s) {
      if (c == '\n' || c == '\r' || c == '\t') {
         c = ' ';
      }
   }
   s = trim (s);
   if (s.size () > 200) {
      size_t cut = 200;
      while (cut > 0 && (static_cast<unsigned char> (s[cut]) & 0xC0) == 0x80) {
         --cut;
      }
      s = trim (s.substr (0, cut));
   }
   return s;
}

/// Codes written in the text: a letter (M, G) and digits, as a word ("M07", "M7", not "AM07B").
struct Code {
   size_t at;
   int number;
   std::string text; ///< as written: "M07"
};

std::vector<Code> codes (const std::string &text, char letter)
{
   std::vector<Code> out;
   const char upper = static_cast<char> (std::toupper (static_cast<unsigned char> (letter)));
   const size_t most = upper == 'N' ? 8 : 3; // digits: M and G up to 3, block numbers up to 8
   for (size_t i = 0; i + 1 < text.size (); ++i) {
      if (text[i] != upper) {
         continue;
      }
      if (i > 0 && std::isalnum (static_cast<unsigned char> (text[i - 1]))) {
         continue;
      }
      size_t j = i + 1;
      while (j < text.size () && std::isdigit (static_cast<unsigned char> (text[j]))) {
         ++j;
      }
      if (j == i + 1 || j - i - 1 > most) {
         continue;
      }
      // "M07A" and "G04.1" are other things; "M00." ends a heading ("M00. Program stop").
      if (j < text.size () && (std::isalnum (static_cast<unsigned char> (text[j]))
                               || (text[j] == '.' && j + 1 < text.size () && std::isdigit (static_cast<unsigned char> (text[j + 1]))))) {
         continue;
      }
      out.push_back (Code {i, std::atoi (text.substr (i + 1, j - i - 1).c_str ()), text.substr (i, j - i)});
   }
   return out;
}

std::string twoDigit (char letter, int n)
{
   std::string s (1, letter);
   if (n < 10) {
      s += '0';
   }
   return s + std::to_string (n);
}

// ---- words of the trade, in the languages of the program's users (lower case)
const std::vector<std::string> kOnWords {" on", "on ", "start", "activ", "enable", "encend", "conect", "habilit", "ein", "zünd", "allum", "march",
                                         "开", "启动", "打开"};
const std::vector<std::string> kOffWords {" off", "off ", "stop", "deactiv", "desactiv", "disable", "deshabilit", "inhabilit", "apag", "aus",
                                          "lösch", "arrêt", "extinct", "éteint", "关", "停止"};
const std::vector<std::string> kDeviceWords {"laser", "láser", "torch", "plasma", "beam", "cutting", "cut ", "antorcha", "soplete", "corte", "haz",
                                             "brenner", "schneid", "strahl", "torche", "faisceau", "coupe", "割炬", "激光", "切割", "等离子", "flame",
                                             "oxy", "oxicorte", "water", "jet"};
const std::vector<std::string> kMarkerWords {"marker", "marking", "marcador", "marcado", "granete", "markier", "marqu", "打标", "划线", "punch mark"};
const std::vector<std::string> kSpindleWords {"spindle", "husillo", "cabezal", "spindel", "broche", "主轴"};
const std::vector<std::string> kCommentWords {"comment", "comentario", "kommentar", "commentaire", "注释", "remark", "observación"};
const std::vector<std::string> kSemicolonWords {"semicolon", "semi-colon", "punto y coma", "semikolon", "point-virgule", "point virgule", "分号", "\";\"",
                                                "“;”", "'; '", "(;)", " ; ", "character ;", "carácter ;"};
const std::vector<std::string> kBracketWords {"bracket", "parenthes", "paréntesis", "parentesis", "klammer", "parenthèse", "括号", "\"(\"", "“(”"};
const std::vector<std::string> kHundredthWords {"hundredth", "centésima", "centesima", "hundertstel", "centième", "centieme", "百分之一", "0.01 s",
                                                "0,01 s", "1/100"};
const std::vector<std::string> kMilliWords {"millisec", "milisegund", "millisekund", "milliseconde", "毫秒", " ms", "msec"};
const std::vector<std::string> kSecondWords {"second", "segundo", "sekunde", "seconde", "秒"};
const std::vector<std::string> kMetricWords {"metric", "millimet", "milímet", "milimet", "métric", "metrisch", "millimètre", "公制", "毫米", " mm"};
const std::vector<std::string> kEndWords {"end of program", "end of the program", "program end", "fin de programa", "final de programa", "fin del programa",
                                          "programmende", "ende des programms", "fin de programme", "fin du programme", "程序结束"};
const std::vector<std::string> kStopWords {"program stop", "programme stop", "stop", "parada", "halt", "arrêt", "暂停", "停止", "pause"};
const std::vector<std::string> kKerfWords {"kerf", "compensat", "compensac", "kompensation", "korrektur", "radiuskorr", "补偿", "offset"};
const std::vector<std::string> kLineNumberWords {"block number", "line number", "sequence number", "número de bloque", "numero de bloque",
                                                 "número de línea", "satznummer", "numéro de bloc", "numéro de séquence", "程序段号", "行号", "label"};

void add (std::vector<ManualAssistant::Evidence> &out, const std::string &field, const std::string &value, int page, const std::string &quote,
          double confidence)
{
   ManualAssistant::Evidence e;
   e.field = field;
   e.value = value;
   e.page = page;
   e.quote = shortQuote (quote);
   e.confidence = confidence;
   out.push_back (e);
}

/// A tally of values for one field, with the first place each was seen.
struct Tally {
   std::map<std::string, int> count;
   std::map<std::string, std::pair<int, std::string>> where; ///< page, quote
   void see (const std::string &value, int page, const std::string &quote, int weight = 1)
   {
      count[value] += weight;
      if (!where.count (value)) {
         where[value] = {page, quote};
      }
   }
   /// The winner if it has at least @p least and more than the next; on a tie, @p prefer if it is one of them.
   bool best (std::string &value, int least = 1, const std::string &prefer = std::string ()) const
   {
      int top = 0, second = 0;
      for (const auto &[v, n] : count) {
         if (n > top) {
            second = top;
            top = n;
            value = v;
         } else if (n > second) {
            second = n;
         }
      }
      if (top >= least && top == second && !prefer.empty () && count.count (prefer) && count.at (prefer) == top) {
         value = prefer;
         return true;
      }
      return top >= least && top > second;
   }
};

// ---- the rules
void rules (const std::vector<ManualPage> &pages, ManualAssistant::Result &r)
{
   std::vector<ManualAssistant::Evidence> &out = r.evidence;
   // The control: the name the manual says most (two times at least).
   {
      struct Name {
         const char *word;
         const char *control;
         const char *base;
      };
      static const Name names[] = {
         {"sinumerik", "Siemens Sinumerik", "sinumerik"}, {"fagor", "Fagor", "fagor-8055"},        {"fanuc", "Fanuc", "fanuc"},
         {"hypertherm", "Hypertherm", "hypertherm"},      {"edge connect", "Hypertherm EDGE Connect", "hypertherm"},
         {"linuxcnc", "LinuxCNC", "linuxcnc"},            {"qtplasmac", "LinuxCNC QtPlasmaC", "linuxcnc"}, {"mach3", "Mach3", "mach3-plasma"},
         {"mach4", "Mach4", "mach3-plasma"},              {"grbl", "GRBL", "grbl-laser"},              {"masso", "MASSO", "masso-plasma"},
         {"fangling", "Fangling", "eia-plasma"},          {"marlin", "Marlin", "marlin-laser"},        {"burny", "Burny", "essi"},
      };
      std::map<std::string, int> count;
      std::map<std::string, std::pair<int, std::string>> first;
      for (const ManualPage &p : pages) {
         const std::string l = lower (p.text);
         for (const Name &n : names) {
            for (size_t at = l.find (n.word); at != std::string::npos; at = l.find (n.word, at + 1)) {
               if (count[n.control]++ == 0) {
                  first[n.control] = {p.number, lineAt (p.text, at)};
               }
            }
         }
      }
      int top = 1;
      std::string key;
      for (const Name &n : names) {
         if (count[n.control] > top) {
            top = count[n.control];
            r.control = key = n.control;
            r.base = n.base;
         }
      }
      if (r.control == "Fagor") {
         for (const ManualPage &p : pages) {
            if (p.text.find ("8055") != std::string::npos) {
               r.control = "Fagor 8055";
               break;
            }
         }
      }
      if (!r.control.empty ()) {
         add (out, "control", r.base, first[key].first, first[key].second, std::min (0.95, 0.5 + 0.05 * top));
      }
   }
   // ESSI: a manual of ESSI codes (the control may read EIA too: only if ESSI is much spoken of).
   {
      int n = 0, page = 0;
      std::string quote;
      for (const ManualPage &p : pages) {
         const std::string l = lower (p.text);
         for (size_t at = l.find ("essi"); at != std::string::npos; at = l.find ("essi", at + 1)) {
            if (n++ == 0) {
               page = p.number;
               quote = lineAt (p.text, at);
            }
         }
      }
      if (n >= 8) {
         add (out, "dialect", "essi", page, quote, 0.6);
      }
   }
   Tally comments, dwells, metric, ons, offs, markOns, markOffs, kerf, ends, stops, wraps;
   int twoDigits = 0, oneDigit = 0, programNumbers = 0, percents = 0;
   int programNumberPage = 0, percentPage = 0;
   std::string programNumberQuote, percentQuote;
   std::map<std::string, int> dwellPrefix;
   for (const ManualPage &p : pages) {
      const std::string &t = p.text;
      const std::string l = lower (t);
      // Comments: a sentence about comments that names the semicolon or the brackets.
      for (const std::string &w : kCommentWords) {
         for (size_t at = l.find (w); at != std::string::npos; at = l.find (w, at + w.size ())) {
            const std::string s = sentenceAt (t, at);
            const std::string ls = lower (s);
            if (containsAny (ls, kSemicolonWords)) {
               comments.see (";", p.number, s);
            } else if (containsAny (ls, kBracketWords)) {
               comments.see ("(", p.number, s);
            }
         }
      }
      // Dwell: G04/G4 followed by its letter and a number, and the unit said round it.
      for (const Code &g : codes (t, 'G')) {
         if (g.number != 4) {
            continue;
         }
         size_t j = g.at + g.text.size ();
         while (j < t.size () && t[j] == ' ') {
            ++j;
         }
         if (j + 1 >= t.size () || !std::strchr ("PXKFU", t[j]) || !(std::isdigit (static_cast<unsigned char> (t[j + 1])) || t[j + 1] == '.')) {
            continue;
         }
         const char letter = t[j];
         size_t k = j + 1;
         while (k < t.size () && (std::isdigit (static_cast<unsigned char> (t[k])) || t[k] == '.')) {
            ++k;
         }
         const std::string number = t.substr (j + 1, k - j - 1);
         const std::string near = lower (around (t, g.at, 200, 260));
         std::string unit;
         if (containsAny (near, kHundredthWords)) {
            unit = "{cs}";
         } else if (containsAny (near, kMilliWords)) {
            unit = "{ms}";
         } else if (containsAny (near, kSecondWords)) {
            unit = letter == 'P' && number.find ('.') == std::string::npos && std::atof (number.c_str ()) >= 50 ? "{ms}" : "{s}";
         } else if (letter == 'K') {
            unit = "{cs}"; // Fagor
         } else if (letter == 'P' && number.find ('.') == std::string::npos && std::atof (number.c_str ()) >= 50) {
            unit = "{ms}";
         } else {
            unit = "{s}";
         }
         const std::string prefix = g.text.size () == 3 ? "G04" : "G4";
         ++dwellPrefix[prefix];
         dwells.see (std::string (1, letter) + unit, p.number, sentenceAt (t, g.at));
      }
      // Units: the metric code said with the metric words.
      for (const Code &g : codes (t, 'G')) {
         if (g.number == 21 || g.number == 71) {
            const std::string near = lower (around (t, g.at, 120, 120));
            if (containsAny (near, kMetricWords)) {
               metric.see (g.number == 21 ? "G21" : "G71", p.number, lineAt (t, g.at));
            }
         }
      }
      // Line numbers: the highest one allowed ("N0 to N9999", "N 9999").
      for (const Code &n : codes (t, 'N')) {
         if (n.text.size () >= 5 && n.text.find_first_not_of ('9', 1) == std::string::npos) {
            const std::string near = lower (around (t, n.at, 200, 120));
            if (containsAny (near, kLineNumberWords)) {
               wraps.see (n.text.substr (1), p.number, sentenceAt (t, n.at));
            }
         }
      }
      // Beam, marker, end, stop: M codes on a line (a table row) with the words of their job.
      for (const Code &m : codes (t, 'M')) {
         const std::string line = lineAt (t, m.at);
         const std::string ll = lower (line);
         if (line.size () > 160) {
            continue; // not a table row: a paragraph that names many codes
         }
         const std::string value = twoDigit ('M', m.number);
         // Off first: "deactivate" holds "activ", "disable" is not "enable".
         const bool off = containsAny (ll, kOffWords), on = !off && containsAny (ll, kOnWords);
         if (containsAny (ll, kMarkerWords)) {
            if (off) {
               markOffs.see (value, p.number, line);
            } else if (on) {
               markOns.see (value, p.number, line);
            }
         } else if (containsAny (ll, kDeviceWords) && !containsAny (ll, kSpindleWords)) {
            if (off) {
               offs.see (value, p.number, line);
            } else if (on) {
               ons.see (value, p.number, line);
            }
         }
         if ((m.number == 30 || m.number == 2) && containsAny (ll, kEndWords)) {
            ends.see (value, p.number, line);
         }
         if ((m.number == 0 || m.number == 1) && containsAny (ll, kStopWords) && !containsAny (ll, kEndWords)) {
            stops.see (value, p.number, line);
         }
      }
      // Kerf on the control: G41 with the words of compensation.
      for (const Code &g : codes (t, 'G')) {
         if (g.number == 41) {
            const std::string near = lower (around (t, g.at, 150, 150));
            if (containsAny (near, kKerfWords)) {
               kerf.see ("G41", p.number, sentenceAt (t, g.at));
            }
         }
      }
      // Two-digit codes and the start of the examples.
      for (const Code &g : codes (t, 'G')) {
         if (g.number <= 3) {
            (g.text.size () == 3 ? twoDigits : oneDigit)++;
         }
      }
      for (size_t at = 0; at < t.size ();) {
         size_t e = t.find ('\n', at);
         e = e == std::string::npos ? t.size () : e;
         const std::string line = trim (t.substr (at, e - at));
         if (line == "%") {
            if (percents++ == 0) {
               percentPage = p.number;
               percentQuote = t.substr (at, std::min (t.size () - at, size_t {60}));
            }
         } else if (line.size () >= 4 && line.size () <= 6 && line[0] == 'O'
                    && std::all_of (line.begin () + 1, line.end (), [] (char c) { return std::isdigit (static_cast<unsigned char> (c)); })) {
            if (programNumbers++ == 0) {
               programNumberPage = p.number;
               programNumberQuote = line;
            }
         }
         at = e + 1;
      }
   }
   auto put = [&] (const Tally &tally, const std::string &field, double confidence, int least = 1, const std::string &prefer = std::string ()) {
      std::string value;
      if (tally.best (value, least, prefer)) {
         const auto &w = tally.where.at (value);
         add (out, field, value, w.first, w.second, std::min (0.9, confidence + 0.03 * tally.count.at (value)));
      }
   };
   put (comments, "comments", 0.6);
   {
      std::string d;
      if (dwells.best (d)) {
         int top = 0;
         std::string prefix = "G04";
         for (const auto &[pf, n] : dwellPrefix) {
            if (n > top) {
               top = n;
               prefix = pf;
            }
         }
         const auto &w = dwells.where.at (d);
         add (out, "dwell", prefix + " " + d, w.first, w.second, std::min (0.85, 0.55 + 0.05 * dwells.count.at (d)));
      }
   }
   put (metric, "metric", 0.55);
   put (wraps, "lineWrap", 0.6);
   put (ons, "beamOn", 0.5);
   put (offs, "beamOff", 0.5);
   put (markOns, "markOn", 0.5);
   put (markOffs, "markOff", 0.5);
   put (kerf, "kerfOn", 0.5);
   put (ends, "programEnd", 0.6, 1, "M30");
   put (stops, "sheetChange", 0.5, 1, "M00");
   if (twoDigits + oneDigit >= 10) {
      // Fixed, the quote is a code as the manual writes it.
      add (out, "codes", twoDigits > 2 * oneDigit ? "yes" : oneDigit > 2 * twoDigits ? "no" : "", 0, "", 0.5);
      if (out.back ().value.empty ()) {
         out.pop_back ();
      }
   }
   if (programNumbers >= 2 || percents >= 2) {
      const std::string value = programNumbers >= 2 && percents >= 2 ? "% O" : programNumbers >= 2 ? "O" : "%";
      add (out, "programNumber", value, programNumbers >= 2 ? programNumberPage : percentPage,
           programNumbers >= 2 ? programNumberQuote : percentQuote, 0.5);
   }
   // The quote of "codes" is any G00/G01 of the manual: find one, so it can be shown.
   for (ManualAssistant::Evidence &e : out) {
      if (e.field == "codes") {
         for (const ManualPage &p : pages) {
            for (const Code &g : codes (p.text, 'G')) {
               if (g.number <= 3 && (g.text.size () == 3) == (e.value == "yes")) {
                  e.page = p.number;
                  e.quote = shortQuote (lineAt (p.text, g.at));
                  break;
               }
            }
            if (e.page) {
               break;
            }
         }
      }
   }
}

// ---- a tiny reader of the model's JSON object
bool jsonString (const std::string &s, size_t &i, std::string &out)
{
   if (i >= s.size () || s[i] != '"') {
      return false;
   }
   ++i;
   out.clear ();
   while (i < s.size () && s[i] != '"') {
      if (s[i] == '\\' && i + 1 < s.size ()) {
         const char e = s[++i];
         switch (e) {
         case 'n': out += '\n'; break;
         case 't': out += '\t'; break;
         case 'r': break;
         case 'u':
            if (i + 4 < s.size ()) {
               const long cp = std::strtol (s.substr (i + 1, 4).c_str (), nullptr, 16);
               if (cp < 0x80) {
                  out += static_cast<char> (cp);
               } else if (cp < 0x800) {
                  out += static_cast<char> (0xC0 | (cp >> 6));
                  out += static_cast<char> (0x80 | (cp & 0x3F));
               } else {
                  out += static_cast<char> (0xE0 | (cp >> 12));
                  out += static_cast<char> (0x80 | ((cp >> 6) & 0x3F));
                  out += static_cast<char> (0x80 | (cp & 0x3F));
               }
               i += 4;
            }
            break;
         default: out += e;
         }
         ++i;
         continue;
      }
      out += s[i++];
   }
   if (i >= s.size ()) {
      return false;
   }
   ++i;
   return true;
}

struct Answer {
   bool ok {false};
   bool null {true};
   std::string value, quote;
   int page {0};
};

Answer parseAnswer (const std::string &s)
{
   Answer a;
   const size_t open = s.find ('{');
   if (open == std::string::npos) {
      return a;
   }
   size_t i = open + 1;
   auto ws = [&] {
      while (i < s.size () && std::isspace (static_cast<unsigned char> (s[i]))) {
         ++i;
      }
   };
   bool any = false;
   while (i < s.size ()) {
      ws ();
      if (i < s.size () && s[i] == '}') {
         break;
      }
      std::string key;
      if (!jsonString (s, i, key)) {
         return a;
      }
      ws ();
      if (i >= s.size () || s[i] != ':') {
         return a;
      }
      ++i;
      ws ();
      if (key == "value") {
         if (s.compare (i, 4, "null") == 0) {
            i += 4;
            a.null = true;
         } else if (jsonString (s, i, a.value)) {
            a.null = false;
         } else {
            return a;
         }
      } else if (key == "quote") {
         if (!jsonString (s, i, a.quote)) {
            return a;
         }
      } else if (key == "page") {
         char *end = nullptr;
         a.page = static_cast<int> (std::strtol (s.c_str () + i, &end, 10));
         i = static_cast<size_t> (end - s.c_str ());
      } else {
         return a;
      }
      any = true;
      ws ();
      if (i < s.size () && s[i] == ',') {
         ++i;
      }
   }
   a.ok = any;
   return a;
}

/// The model's value, in the form the postprocessor takes: codes in capitals, a dwell as a template.
std::string normalise (const std::string &field, std::string v)
{
   v = trim (v);
   if (field == "extension") {
      if (!v.empty () && v[0] == '.') {
         v.erase (0, 1);
      }
      return lower (v);
   }
   if (field == "comments") {
      if (v == "()" || v == "( )" || lower (v) == "brackets" || lower (v) == "parentheses") {
         return "(";
      }
      return lower (v) == "none" ? "none" : v;
   }
   if (field == "arcCentre" || field == "programNumber") {
      return field == "arcCentre" ? lower (v) : v;
   }
   // Codes and templates: capitals outside the braces, one space at most.
   std::string out;
   bool brace = false, space = false;
   for (char c : v) {
      if (c == '{') {
         brace = true;
      } else if (c == '}') {
         brace = false;
      }
      if (std::isspace (static_cast<unsigned char> (c))) {
         space = !out.empty ();
         continue;
      }
      if (space) {
         out += ' ';
         space = false;
      }
      out += brace ? c : static_cast<char> (std::toupper (static_cast<unsigned char> (c)));
   }
   // "M7" and "M07" are the same code: as the control writes them in the quote is fine either way.
   return out;
}

bool isDigits (const std::string &s)
{
   return !s.empty () && std::all_of (s.begin (), s.end (), [] (char c) { return std::isdigit (static_cast<unsigned char> (c)); });
}

/// Whether the code of a value ("M07", "G41") is written in the text ("M7", "M07", "M 07").
bool mentions (const std::string &text, const std::string &value)
{
   if (value.size () < 2 || !std::isalpha (static_cast<unsigned char> (value[0]))) {
      return text.find (value) != std::string::npos;
   }
   size_t j = 1;
   while (j < value.size () && std::isdigit (static_cast<unsigned char> (value[j]))) {
      ++j;
   }
   if (j == 1) {
      return true; // not a code: nothing to look for
   }
   const int n = std::atoi (value.substr (1, j - 1).c_str ());
   for (const Code &c : codes (text, value[0])) {
      if (c.number == n) {
         return true;
      }
   }
   return false;
}
} // namespace

const std::vector<ManualAssistant::Question> &ManualAssistant::questions ()
{
   static const std::vector<Question> list = {
      {"comments", "Comments", {"comment", "comentario", "kommentar", "commentaire", "注释", "semicolon", "punto y coma", "semikolon", "point-virgule", "parenthes", "paréntesis", "klammer"},
       "How are comments written in a program for this control: between brackets ( ), after a semicolon ;, or are they not allowed? Answer (, ; or none.",
       {"(", ";", "none"}},
      {"dwell", "Pierce dwell", {"dwell", "g04", "g4 ", "temporiz", "verweil", "temporisation", "暂停", "pausa", "delay", "wait"},
       "How is a dwell (a timed pause) programmed? Write the block as a template with the time as {s} seconds, {ms} milliseconds or {cs} "
       "hundredths of a second, for example G04 P{ms} or G04 X{s}.",
       {}},
      {"metric", "Units", {"metric", "millimet", "milímet", "métric", "metrisch", "g21", "g71", "inch", "pulgada", "zoll", "pouce", "公制", "毫米"},
       "Which G code selects millimetres (metric units)? Answer G21 or G71.", {"G21", "G71"}},
      {"arcCentre", "Arc centre", {"g02", "g03", "circular", "arc", "arco", "kreis", "cercle", "圆弧", "centre", "center", "centro", "mittelpunkt", "radius", "radio"},
       "In a circular interpolation G02/G03, how is the centre given: I J measured from the start point of the arc (relative), I J as the "
       "coordinates of the centre (absolute), or only the radius R (radius)? Answer relative, absolute or radius.",
       {"relative", "absolute", "radius"}},
      {"lineWrap", "Line numbers", {"block number", "line number", "sequence number", "número de bloque", "satznummer", "numéro de bloc", "程序段号", "n9999", "label"},
       "What is the highest block number N that a program line may have? Answer the number, for example 9999.", {}},
      {"beamOn", "Switch on", {"laser on", "torch on", "cutting on", "beam on", "cutting device", "m07", "m03", "antorcha", "láser", "encendido", "einschalten", "zünden", "allumage", "torche", "割炬", "激光"},
       "Which M code switches the cutting beam, torch or laser on, to start cutting? Answer the code, for example M07.", {}},
      {"beamOff", "Switch off", {"laser off", "torch off", "cutting off", "beam off", "cutting device", "m08", "m05", "antorcha", "apagado", "ausschalten", "extinction", "arrêt", "关闭"},
       "Which M code switches the cutting beam, torch or laser off? Answer the code, for example M08.", {}},
      {"markOn", "Engraving", {"marker", "marking", "marcador", "marcado", "granete", "markier", "marqu", "打标", "划线"},
       "Which M code switches the marker on, to mark rather than cut? Answer the code, or null if the manual has no marker.", {}},
      {"markOff", "End of an engraving stroke", {"marker", "marking", "marcador", "marcado", "markier", "marqu", "打标"},
       "Which M code switches the marker off? Answer the code, or null if the manual has no marker.", {}},
      {"kerfOn", "Kerf compensation code", {"kerf", "g41", "g42", "compensation", "compensación", "kompensation", "korrektur", "补偿"},
       "Which G code switches on the kerf (tool radius) compensation to the left of the path? Answer the code, for example G41.", {}},
      {"programEnd", "End of program", {"end of program", "fin de programa", "programmende", "fin de programme", "程序结束", "m30", "m02"},
       "Which M code ends a program? Answer the code, for example M30.", {}},
      {"sheetChange", "Between sheets", {"program stop", "parada", "programmhalt", "arrêt", "程序停止", "m00", "m01", "pause"},
       "Which M code stops the program until the operator presses start again? Answer the code, for example M00.", {}},
      {"programNumber", "Program start", {"program number", "número de programa", "programmnummer", "numéro de programme", "程序号", "program name", "header", "%"},
       "How does a program begin: with % on a line of its own, with a program number such as O1234, with both, or with neither? Answer %, O, % O "
       "or none.",
       {"%", "O", "% O", "none"}},
      {"extension", "File extension", {"extension", "extensión", "dateiendung", "erweiterung", "扩展名", ".nc", ".mpf", ".pim", ".cnc", "file name", "nombre del fichero"},
       "What file extension do part programs have on this control (for example nc, mpf or txt)? Answer it without the dot.", {}},
   };
   return list;
}

bool ManualAssistant::plausible (const std::string &field, const std::string &value)
{
   for (const Question &q : questions ()) {
      if (q.field == field && !q.choices.empty ()) {
         return std::find (q.choices.begin (), q.choices.end (), value) != q.choices.end ();
      }
   }
   auto mCode = [] (const std::string &v) {
      if (v.size () >= 2 && v.size () <= 5 && v[0] == 'M' && isDigits (v.substr (1))) {
         return true;
      }
      return isDigits (v) && v.size () <= 2; // ESSI
   };
   if (field == "beamOn" || field == "beamOff" || field == "markOn" || field == "markOff" || field == "programEnd" || field == "sheetChange") {
      return mCode (value);
   }
   if (field == "kerfOn") {
      return value == "G41" || value == "G42" || value == "29" || value == "30" || (value.rfind ("G41 D", 0) == 0 && isDigits (value.substr (5)));
   }
   if (field == "dwell") {
      // G04 P{ms}, G4 X{s}, G04 K{cs}, G4 F{s}; ESSI 41+{ms}
      if (value == "41+{ms}") {
         return true;
      }
      const size_t brace = value.find ('{');
      if (brace == std::string::npos) {
         return false;
      }
      const std::string unit = value.substr (brace);
      if (unit != "{s}" && unit != "{ms}" && unit != "{cs}") {
         return false;
      }
      std::string head = value.substr (0, brace);
      head.erase (std::remove (head.begin (), head.end (), ' '), head.end ());
      return (head.size () == 3 || head.size () == 4) && (head.rfind ("G04", 0) == 0 || head.rfind ("G4", 0) == 0)
             && std::strchr ("PXKFU", head.back ()) != nullptr && (head.size () == 4 ? head.substr (0, 3) == "G04" : head.substr (0, 2) == "G4");
   }
   if (field == "lineWrap") {
      return isDigits (value) && value.size () >= 2 && value.size () <= 9;
   }
   if (field == "extension") {
      return !value.empty () && value.size () <= 5 && std::all_of (value.begin (), value.end (), [] (char c) { return std::isalnum (static_cast<unsigned char> (c)); });
   }
   if (field == "control" || field == "dialect" || field == "codes") {
      return !value.empty ();
   }
   return false;
}

std::vector<ManualAssistant::Passage> ManualAssistant::passages (const std::vector<ManualPage> &pages, const std::vector<std::string> &keywords, int count,
                                                                  int chars)
{
   std::vector<Passage> all;
   const size_t width = static_cast<size_t> (std::max (200, chars));
   std::vector<std::string> words;
   for (const std::string &k : keywords) {
      words.push_back (lower (k));
   }
   for (const ManualPage &p : pages) {
      const std::string l = lower (p.text);
      // Windows of the page, half overlapping, on spaces.
      for (size_t start = 0; start < l.size (); start += width / 2) {
         size_t a = start;
         while (a > 0 && a < l.size () && !std::isspace (static_cast<unsigned char> (l[a - 1])) && start - a < 40) {
            --a;
         }
         size_t b = std::min (l.size (), a + width);
         while (b < l.size () && !std::isspace (static_cast<unsigned char> (l[b])) && b - (a + width) < 40) {
            ++b;
         }
         const std::string w = l.substr (a, b - a);
         double score = 0.0;
         int distinct = 0;
         for (const std::string &k : words) {
            int n = 0;
            for (size_t at = w.find (k); at != std::string::npos && n < 6; at = w.find (k, at + k.size ())) {
               ++n;
            }
            if (n > 0) {
               ++distinct;
               // Codes (g04, m07) say more than common words.
               const bool code = k.size () >= 2 && (k[0] == 'g' || k[0] == 'm' || k[0] == 'n') && std::isdigit (static_cast<unsigned char> (k[1]));
               score += (code ? 2.0 : 1.0) * (1.0 + std::log (static_cast<double> (n)));
            }
         }
         score *= 1.0 + 0.5 * distinct;
         if (score > 0.0) {
            all.push_back (Passage {p.number, p.text.substr (a, b - a), score});
         }
         if (b >= l.size ()) {
            break;
         }
      }
   }
   std::stable_sort (all.begin (), all.end (), [] (const Passage &x, const Passage &y) { return x.score > y.score; });
   std::vector<Passage> out;
   for (const Passage &p : all) {
      // Not two passages that are mostly the same text.
      const bool same = std::any_of (out.begin (), out.end (), [&] (const Passage &o) {
         return o.page == p.page && (o.text.find (p.text.substr (0, std::min<size_t> (80, p.text.size ()))) != std::string::npos
                                     || p.text.find (o.text.substr (0, std::min<size_t> (80, o.text.size ()))) != std::string::npos);
      });
      if (!same) {
         out.push_back (p);
      }
      if (static_cast<int> (out.size ()) >= count) {
         break;
      }
   }
   return out;
}

int ManualAssistant::findQuote (const std::vector<ManualPage> &pages, const std::string &quote, int page)
{
   const std::string q = squeeze (quote);
   if (q.size () < 6) {
      return 0;
   }
   auto in = [&] (const ManualPage &p) { return squeeze (p.text).find (q) != std::string::npos; };
   for (const ManualPage &p : pages) {
      if (p.number == page && in (p)) {
         return p.number;
      }
   }
   // Another page.
   for (const ManualPage &p : pages) {
      if (in (p)) {
         return p.number;
      }
   }
   // Across a page break (consecutive pages).
   for (size_t i = 0; i + 1 < pages.size (); ++i) {
      if (pages[i + 1].number == pages[i].number + 1 && squeeze (pages[i].text + " " + pages[i + 1].text).find (q) != std::string::npos) {
         return pages[i].number;
      }
   }
   return 0;
}

std::string ManualAssistant::systemPrompt ()
{
   return "You read the programming manual of the control of a CNC cutting machine (laser, plasma, oxy-fuel, waterjet or router) and "
          "answer one question at a time. Answer only with what the passages say; never guess. If they do not answer the question, the "
          "value is null. Reply with the JSON object only.";
}

std::string ManualAssistant::userPrompt (const Question &q, const std::vector<Passage> &passages)
{
   std::string s = "Passages of the manual:\n\n";
   for (const Passage &p : passages) {
      s += "[page " + std::to_string (p.page) + "]\n" + p.text + "\n\n";
   }
   s += "Question: " + q.ask + "\n\n";
   s += "First copy into \"quote\" the exact words of one passage that answer it (at most 200 characters), then its page into \"page\", "
        "then the answer into \"value\". If the passages do not answer it: \"quote\": \"\", \"page\": 0, \"value\": null.";
   return s;
}

std::string ManualAssistant::grammar (const Question &q)
{
   std::string value;
   if (!q.choices.empty ()) {
      for (const std::string &c : q.choices) {
         std::string escaped;
         for (char ch : c) {
            if (ch == '"' || ch == '\\') {
               escaped += '\\';
            }
            escaped += ch;
         }
         value += (value.empty () ? "" : " | ") + std::string ("\"\\\"") + escaped + "\\\"\"";
      }
      value += " | \"null\"";
   } else {
      value = "\"\\\"\" vchar{1,24} \"\\\"\" | \"null\"";
   }
   return "root ::= \"{\" ws \"\\\"quote\\\"\" ws \":\" ws quote \",\" ws \"\\\"page\\\"\" ws \":\" ws page \",\" ws \"\\\"value\\\"\" ws \":\" ws value ws \"}\"\n"
          "value ::= "
          + value
          + "\n"
            "page ::= \"0\" | [1-9] [0-9]{0,4}\n"
            "quote ::= \"\\\"\" qchar{0,220} \"\\\"\"\n"
            "qchar ::= [^\"\\\\\\x00-\\x1f] | \"\\\\\" [\"\\\\/nrt]\n"
            "vchar ::= [^\"\\\\\\x00-\\x1f]\n"
            "ws ::= [ \\t\\n]{0,3}\n";
}

ManualAssistant::Result ManualAssistant::read (const std::vector<ManualPage> &pages, const Model &model, const Options &options)
{
   Result r;
   r.base = "iso";
   rules (pages, r);
   if (r.base.empty ()) {
      r.base = "iso";
   }
   if (model) {
      const std::vector<Question> &qs = questions ();
      for (size_t i = 0; i < qs.size (); ++i) {
         const Question &q = qs[i];
         if (options.progress && !options.progress (static_cast<int> (i), static_cast<int> (qs.size ()), q.field)) {
            r.stopped = true;
            break;
         }
         const std::vector<Passage> found = passages (pages, q.keywords, options.passagesPerQuestion, options.passageChars);
         if (found.empty ()) {
            continue;
         }
         ++r.questionsAsked;
         const std::string reply = model (systemPrompt (), userPrompt (q, found), grammar (q));
         const Answer a = parseAnswer (reply);
         if (!a.ok || a.null || a.value.empty ()) {
            continue;
         }
         const std::string value = normalise (q.field, a.value);
         // Only what the manual says: the quote is there, the value has the form, the code is in the quote.
         const int page = findQuote (pages, a.quote, a.page);
         bool ok = page > 0 && plausible (q.field, value);
         if (ok && q.choices.empty () && q.field != "dwell" && q.field != "extension" && q.field != "lineWrap") {
            ok = mentions (a.quote, value);
         }
         if (ok && q.field == "dwell") {
            ok = a.quote.find ("4") != std::string::npos; // G04 / G4 is in the words quoted
         }
         if (ok && (q.field == "lineWrap" || q.field == "extension")) {
            ok = lower (a.quote).find (lower (value)) != std::string::npos;
         }
         if (!ok) {
            ++r.answersRejected;
            continue;
         }
         Evidence e;
         e.field = q.field;
         e.value = value;
         e.page = page;
         e.quote = shortQuote (a.quote);
         e.confidence = 0.7;
         e.fromModel = true;
         r.evidence.push_back (e);
      }
      if (options.progress && !r.stopped) {
         options.progress (static_cast<int> (qs.size ()), static_cast<int> (qs.size ()), std::string ());
      }
   }
   // One list per field, the best first: the rules and the model agreeing make it surer.
   std::vector<Evidence> merged;
   std::vector<std::string> fields;
   for (const Evidence &e : r.evidence) {
      if (std::find (fields.begin (), fields.end (), e.field) == fields.end ()) {
         fields.push_back (e.field);
      }
   }
   for (const std::string &f : fields) {
      std::vector<Evidence> same;
      for (const Evidence &e : r.evidence) {
         if (e.field == f) {
            same.push_back (e);
         }
      }
      auto key = [] (const std::string &v) { // M7 and M07 agree
         std::string k = v;
         if (k.size () == 3 && k[1] == '0' && std::isalpha (static_cast<unsigned char> (k[0]))) {
            k.erase (1, 1);
         }
         return k;
      };
      for (Evidence &e : same) {
         const int agree = static_cast<int> (std::count_if (same.begin (), same.end (), [&] (const Evidence &o) { return key (o.value) == key (e.value); }));
         if (agree > 1) {
            e.confidence = std::min (0.97, e.confidence + 0.25);
         }
      }
      std::stable_sort (same.begin (), same.end (), [] (const Evidence &a, const Evidence &b) { return a.confidence > b.confidence; });
      merged.insert (merged.end (), same.begin (), same.end ());
   }
   r.evidence = merged;
   for (const Question &q : questions ()) {
      if (std::none_of (r.evidence.begin (), r.evidence.end (), [&] (const Evidence &e) { return e.field == q.field; })) {
         r.notFound.push_back (q.field);
      }
   }
   return r;
}

ManualAssistant::Result ManualAssistant::read (const std::vector<ManualPage> &pages, const Model &model)
{
   return read (pages, model, Options {});
}

PostProcessor ManualAssistant::apply (PostProcessor p, const std::vector<Evidence> &accepted)
{
   std::set<std::string> done;
   std::string markOff;
   for (const Evidence &e : accepted) {
      if (!done.insert (e.field).second) {
         continue; // the best one of each field
      }
      const std::string &v = e.value;
      if (e.field == "dialect" && v == "essi") {
         const PostProcessor essi = PostProcessor::byId ("essi");
         p.dialect = essi.dialect;
         p.programStart = essi.programStart;
         p.setup = essi.setup;
         p.programEnd = essi.programEnd;
         p.beamOn = essi.beamOn;
         p.beamOff = essi.beamOff;
         p.markOn = essi.markOn;
         p.markOff = essi.markOff;
         p.afterMarks = essi.afterMarks;
         p.kerfOn = essi.kerfOn;
         p.kerfOff = essi.kerfOff;
         p.dwell = essi.dwell;
         p.sheetChange = essi.sheetChange;
         p.filePerSheet = true;
         p.commentOpen = p.commentClose = "";
         p.extension = essi.extension;
      } else if (e.field == "comments") {
         p.commentOpen = v == "(" ? "(" : v == ";" ? ";" : "";
         p.commentClose = v == "(" ? ")" : "";
      } else if (e.field == "dwell") {
         p.dwell = v;
         p.pierceDwell = true;
      } else if (e.field == "metric") {
         const std::string other = v == "G71" ? "G21" : "G71";
         bool found = false;
         for (std::string &s : p.setup) {
            for (const std::string &code : {other, v}) {
               const size_t at = s.find (code);
               if (at != std::string::npos) {
                  s.replace (at, code.size (), v);
                  found = true;
               }
            }
         }
         if (!found && p.dialect == PostProcessor::Dialect::Iso) {
            p.setup.insert (p.setup.begin (), v);
         }
      } else if (e.field == "arcCentre") {
         p.arcs = true;
         p.arcCentre = v == "absolute" ? PostProcessor::ArcCentre::Absolute : v == "radius" ? PostProcessor::ArcCentre::Radius : PostProcessor::ArcCentre::Relative;
      } else if (e.field == "lineWrap") {
         p.lineNumbers = true;
         p.lineWrap = std::atoi (v.c_str ());
      } else if (e.field == "beamOn" || e.field == "markOn") {
         std::string code = v;
         // Spindle-style switching on (M03, M04) carries the power.
         const std::string &before = e.field == "beamOn" ? p.beamOn : p.markOn;
         if ((v == "M03" || v == "M3" || v == "M04" || v == "M4") && before.find ("{power}") != std::string::npos) {
            code += " S{power}";
         } else if ((v == "M03" || v == "M3" || v == "M04" || v == "M4") && e.field == "markOn") {
            code += " S{power}";
         }
         (e.field == "beamOn" ? p.beamOn : p.markOn) = code;
      } else if (e.field == "beamOff") {
         p.beamOff = v;
      } else if (e.field == "markOff") {
         markOff = v;
      } else if (e.field == "kerfOn") {
         // The code, for when the control offsets the kerf. Whether it does is the user's choice:
         // nearly every manual tells G41, and most CAMs offset the path themselves.
         p.kerfOn = v;
         p.kerfOff = v == "29" || v == "30" ? "38" : "G40";
      } else if (e.field == "programEnd") {
         p.programEnd = p.programStart.size () && p.programStart.front () == "%" ? std::vector<std::string> {v, "%"} : std::vector<std::string> {v};
      } else if (e.field == "sheetChange") {
         p.sheetChange = v;
      } else if (e.field == "programNumber") {
         if (v == "%") {
            p.programStart = {"%"};
         } else if (v == "O") {
            p.programStart = {"O{program}"};
         } else if (v == "% O") {
            p.programStart = {"%", "O{program}"};
         } else {
            p.programStart.clear ();
         }
         if (!p.programEnd.empty () && p.programEnd.back () == "%" && v.find ('%') == std::string::npos) {
            p.programEnd.pop_back ();
         } else if (v.find ('%') != std::string::npos && (p.programEnd.empty () || p.programEnd.back () != "%")) {
            p.programEnd.push_back ("%");
         }
      } else if (e.field == "extension") {
         p.extension = v;
      } else if (e.field == "codes") {
         p.twoDigitCodes = v == "yes";
      }
   }
   if (!markOff.empty ()) {
      p.markOff = markOff == p.beamOff ? std::string () : markOff;
      if (p.markOn.rfind ("M", 0) == 0 && p.markOff.size ()) {
         p.afterMarks.clear (); // a marker of its own: nothing to bring back
      }
   }
   return p;
}
} // namespace nestalis
