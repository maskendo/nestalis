#include "nestalis/CutTable.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <regex>
#include <sstream>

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

bool has (const std::string &text, std::initializer_list<const char *> words)
{
   for (const char *w : words) {
      if (text.find (w) != std::string::npos) {
         return true;
      }
   }
   return false;
}

std::string trim (const std::string &s)
{
   const size_t a = s.find_first_not_of (" \t\r\n\"");
   const size_t b = s.find_last_not_of (" \t\r\n\"");
   return a == std::string::npos ? std::string () : s.substr (a, b - a + 1);
}

/// A number written with a point or, with semicolons, a comma. False if it is not one.
bool number (std::string s, double &out)
{
   s = trim (s);
   std::replace (s.begin (), s.end (), ',', '.');
   if (s.empty ()) {
      return false;
   }
   char *end = nullptr;
   out = std::strtod (s.c_str (), &end);
   return end && *end == '\0' && std::isfinite (out);
}

std::string format (double v)
{
   std::ostringstream o;
   o.precision (6);
   o << v;
   return o.str ();
}

CutSetting row (MaterialFamily m, double t, double feed, double pierce, double kerf, double lead, const char *gas, double bar, double drill = 0.0,
                int power = 100, const char *note = "")
{
   CutSetting s;
   s.material = m;
   s.thickness = t;
   s.feed = feed;
   s.pierceSeconds = pierce;
   s.kerf = kerf;
   s.leadIn = lead;
   s.gas = gas;
   s.pressure = bar;
   s.drillBelow = drill;
   s.power = power;
   s.note = note;
   return s;
}
} // namespace

MaterialFamily materialFamily (const std::string &name)
{
   const std::string n = lower (name);
   // Stainless before steel ("stainless steel"), brass before anything with "steel" in it.
   if (has (n, {"stainless", "inox", "edelstahl", "rostfrei", "aisi 3", "aisi3", "1.4301", "1.4404", "不锈钢", "304", "316"})) {
      return MaterialFamily::Stainless;
   }
   if (has (n, {"alumin", "almg", "alu ", "5754", "6082", "5083", "1050", "铝"}) || n == "alu") {
      return MaterialFamily::Aluminium;
   }
   if (has (n, {"copper", "cobre", "kupfer", "cuivre", "brass", "latón", "laton", "messing", "laiton", "铜"})) {
      return MaterialFamily::Copper;
   }
   if (has (n, {"titan", "钛"})) {
      return MaterialFamily::Titanium;
   }
   if (has (n, {"steel", "acero", "stahl", "acier", "s235", "s275", "s355", "dc01", "hardox", "钢", "galva", "verzinkt"})) {
      return MaterialFamily::Steel;
   }
   if (has (n, {"wood", "madera", "holz", "bois", "plywood", "contrachapado", "sperrholz", "contreplaqu", "mdf", "hdf", "木", "胶合板",
                "cardboard", "cartón", "carton", "pappe", "纸板"})) {
      return MaterialFamily::Wood;
   }
   if (has (n, {"acryl", "acríl", "acril", "pmma", "plexi", "亚克力", "polycarb", "plastic", "plástico", "plastico", "kunststoff", "plastique",
                "塑料", "hdpe", "pom", "pvc", "abs", "nylon", "polyam"})) {
      return MaterialFamily::Plastic;
   }
   return MaterialFamily::Unknown;
}

std::string familyKey (MaterialFamily family)
{
   switch (family) {
   case MaterialFamily::Steel:
      return "steel";
   case MaterialFamily::Stainless:
      return "stainless";
   case MaterialFamily::Aluminium:
      return "aluminium";
   case MaterialFamily::Copper:
      return "copper";
   case MaterialFamily::Titanium:
      return "titanium";
   case MaterialFamily::Wood:
      return "wood";
   case MaterialFamily::Plastic:
      return "plastic";
   case MaterialFamily::Unknown:
      break;
   }
   return std::string ();
}

MaterialFamily familyFromKey (const std::string &key)
{
   const std::string k = lower (trim (key));
   for (MaterialFamily f : {MaterialFamily::Steel, MaterialFamily::Stainless, MaterialFamily::Aluminium, MaterialFamily::Copper, MaterialFamily::Titanium,
                            MaterialFamily::Wood, MaterialFamily::Plastic}) {
      if (k == familyKey (f)) {
         return f;
      }
   }
   if (k == "aluminum") {
      return MaterialFamily::Aluminium;
   }
   return materialFamily (k);
}

CutTable::Match CutTable::find (const std::string &materialName, double thickness) const
{
   return find (materialFamily (materialName), thickness);
}

CutTable::Match CutTable::find (MaterialFamily family, double thickness) const
{
   Match m;
   if (family == MaterialFamily::Unknown || !(thickness > 0)) {
      return m;
   }
   std::vector<const CutSetting *> same;
   for (const CutSetting &r : rows) {
      if (r.material == family && r.thickness > 0) {
         same.push_back (&r);
      }
   }
   if (same.empty ()) {
      return m;
   }
   std::stable_sort (same.begin (), same.end (), [] (const CutSetting *a, const CutSetting *b) { return a->thickness < b->thickness; });
   for (const CutSetting *r : same) {
      if (std::fabs (r->thickness - thickness) < 0.005) {
         m.kind = Match::Exact;
         m.setting = *r;
         m.below = m.above = r->thickness;
         return m;
      }
   }
   if (thickness < same.front ()->thickness) {
      m.kind = Match::Thinner;
      m.setting = *same.front ();
      m.setting.thickness = thickness;
      m.below = m.above = same.front ()->thickness;
      return m;
   }
   if (thickness > same.back ()->thickness) {
      m.below = m.above = same.back ()->thickness; // the thickest it has, to say so
      return m;
   }
   const auto upper = std::find_if (same.begin (), same.end (), [&] (const CutSetting *r) { return r->thickness > thickness; });
   const CutSetting &a = **(upper - 1), &b = **upper;
   const double f = (thickness - a.thickness) / (b.thickness - a.thickness);
   auto mix = [f] (double x, double y) { return x + (y - x) * f; };
   CutSetting s = f < 0.5 ? a : b; // gas, note: those of the nearer row
   s.thickness = thickness;
   // Speed falls off roughly exponentially with thickness: in between on a log scale.
   s.feed = a.feed > 0 && b.feed > 0 ? std::exp (mix (std::log (a.feed), std::log (b.feed))) : mix (a.feed, b.feed);
   s.pierceSeconds = mix (a.pierceSeconds, b.pierceSeconds);
   s.kerf = mix (a.kerf, b.kerf);
   s.leadIn = mix (a.leadIn, b.leadIn);
   s.power = static_cast<int> (std::lround (mix (a.power, b.power)));
   s.drillBelow = mix (a.drillBelow, b.drillBelow);
   s.pressure = a.gas == b.gas ? mix (a.pressure, b.pressure) : s.pressure;
   m.kind = Match::Between;
   m.setting = s;
   m.below = a.thickness;
   m.above = b.thickness;
   return m;
}

std::vector<MaterialFamily> CutTable::families () const
{
   std::vector<MaterialFamily> out;
   for (const CutSetting &r : rows) {
      if (std::find (out.begin (), out.end (), r.material) == out.end ()) {
         out.push_back (r.material);
      }
   }
   return out;
}

std::vector<double> CutTable::thicknesses (MaterialFamily family) const
{
   std::vector<double> out;
   for (const CutSetting &r : rows) {
      if (r.material == family) {
         out.push_back (r.thickness);
      }
   }
   std::sort (out.begin (), out.end ());
   out.erase (std::unique (out.begin (), out.end ()), out.end ());
   return out;
}

void CutTable::apply (const CutSetting &s, CutParams &p)
{
   if (s.feed > 0) {
      p.feed = s.feed;
   }
   p.pierceSeconds = std::max (0.0, s.pierceSeconds);
   p.kerf = std::max (0.0, s.kerf);
   p.leadIn = std::max (0.0, s.leadIn);
   p.power = std::clamp (s.power, 1, 100);
   p.gas = s.gas;
   p.gasPressure = std::max (0.0, s.pressure);
   p.markHolesBelow = std::max (0.0, s.drillBelow);
}

// ------------------------------------------------------------------------------------- CSV

namespace
{
const char *const kColumns[] = {"material", "thickness", "feed", "pierce", "kerf", "leadin", "power", "gas", "pressure", "drillbelow", "note"};

std::vector<std::string> split (const std::string &line, char sep)
{
   std::vector<std::string> out;
   std::string cell;
   bool quoted = false;
   for (size_t i = 0; i < line.size (); ++i) {
      const char c = line[i];
      if (c == '"') {
         if (quoted && i + 1 < line.size () && line[i + 1] == '"') {
            cell += '"';
            ++i;
         } else {
            quoted = !quoted;
         }
      } else if (c == sep && !quoted) {
         out.push_back (cell);
         cell.clear ();
      } else {
         cell += c;
      }
   }
   out.push_back (cell);
   return out;
}

std::string cell (const std::string &text)
{
   if (text.find_first_of (";,\"\n") == std::string::npos) {
      return text;
   }
   std::string out = "\"";
   for (char c : text) {
      out += c;
      if (c == '"') {
         out += '"';
      }
   }
   return out + "\"";
}
} // namespace

std::string CutTable::toCsv () const
{
   std::ostringstream o;
   o << "# name: " << name << "\n# process: " << process << "\n";
   o << "material;thickness;feed;pierce;kerf;leadIn;power;gas;pressure;drillBelow;note\n";
   for (const CutSetting &r : rows) {
      o << familyKey (r.material) << ';' << format (r.thickness) << ';' << format (r.feed) << ';' << format (r.pierceSeconds) << ';' << format (r.kerf)
        << ';' << format (r.leadIn) << ';' << r.power << ';' << cell (r.gas) << ';' << format (r.pressure) << ';' << format (r.drillBelow) << ';'
        << cell (r.note) << '\n';
   }
   return o.str ();
}

bool CutTable::fromCsv (const std::string &text, CutTable &table, std::string *error)
{
   auto fail = [error] (const std::string &why) {
      if (error) {
         *error = why;
      }
      return false;
   };
   CutTable t;
   t.process = table.process.empty () ? std::string ("fiber") : table.process;
   std::istringstream in (text);
   std::string line;
   int lineNo = 0;
   std::vector<int> column (std::size (kColumns), -1);
   char sep = ';';
   bool header = false;
   while (std::getline (in, line)) {
      ++lineNo;
      if (lineNo == 1 && line.size () >= 3 && static_cast<unsigned char> (line[0]) == 0xEF) {
         line.erase (0, 3); // a BOM
      }
      const std::string bare = trim (line);
      if (bare.empty ()) {
         continue;
      }
      if (bare[0] == '#') {
         const std::string l = lower (bare);
         const size_t colon = bare.find (':');
         if (colon != std::string::npos) {
            const std::string value = trim (bare.substr (colon + 1));
            if (l.find ("name") != std::string::npos) {
               t.name = value;
            } else if (l.find ("process") != std::string::npos) {
               t.process = lower (value);
            }
         }
         continue;
      }
      if (!header) {
         sep = std::count (line.begin (), line.end (), ';') >= std::count (line.begin (), line.end (), ',') ? ';' : ',';
         const std::vector<std::string> names = split (line, sep);
         for (size_t i = 0; i < names.size (); ++i) {
            std::string n = lower (trim (names[i]));
            n.erase (std::remove_if (n.begin (), n.end (), [] (char c) { return c == ' ' || c == '_' || c == '-'; }), n.end ());
            // Capital letters with accents (É, Ö…) as small ones: UTF-8 C3 80–9E to C3 A0–BE.
            for (size_t j = 0; j + 1 < n.size (); ++j) {
               if (static_cast<unsigned char> (n[j]) == 0xC3 && static_cast<unsigned char> (n[j + 1]) >= 0x80 && static_cast<unsigned char> (n[j + 1]) <= 0x9E
                   && static_cast<unsigned char> (n[j + 1]) != 0x97) {
                  n[j + 1] = static_cast<char> (static_cast<unsigned char> (n[j + 1]) + 0x20);
               }
            }
            // The column's name in English, or its beginning in Spanish, German, French or Chinese.
            static const std::vector<std::vector<std::string>> names = {
               {"material", "matériau", "materiau", "werkstoff", "材料"},
               {"thick", "espesor", "dicke", "stärke", "starke", "épaisseur", "epaisseur", "厚"},
               {"feed", "speed", "velocidad", "avance", "vorschub", "geschwindigkeit", "vitesse", "速度"},
               {"pierce", "perforaci", "durchstech", "einstech", "perçage", "percage", "穿孔"},
               {"kerf", "sangr", "anchodecorte", "schnittspalt", "schnittbreite", "saign", "割缝", "切缝"},
               {"leadin", "entrada", "anschnitt", "amorce", "引入", "引线"},
               {"power", "potencia", "leistung", "puissance", "功率"},
               {"gas", "gaz", "气"},
               {"pressure", "presi", "druck", "pression", "压力"},
               {"drillbelow", "drill", "taladr", "bohr", "perce", "钻"},
               {"note", "nota", "notiz", "hinweis", "bemerkung", "remarque", "备注"},
            };
            for (size_t k = 0; k < names.size (); ++k) {
               for (const std::string &start : names[k]) {
                  if (n.rfind (start, 0) == 0 && column[k] < 0) {
                     column[k] = static_cast<int> (i);
                  }
               }
            }
         }
         if (column[0] < 0 || column[1] < 0 || column[2] < 0) {
            return fail ("line " + std::to_string (lineNo) + ": the header needs the columns material, thickness and feed");
         }
         header = true;
         continue;
      }
      const std::vector<std::string> cells = split (line, sep);
      auto get = [&] (int k) { return column[k] >= 0 && column[k] < static_cast<int> (cells.size ()) ? cells[column[k]] : std::string (); };
      CutSetting r;
      r.material = familyFromKey (get (0));
      if (r.material == MaterialFamily::Unknown) {
         return fail ("line " + std::to_string (lineNo) + ": unknown material \"" + trim (get (0)) + "\"");
      }
      double v = 0;
      if (!number (get (1), r.thickness) || r.thickness <= 0) {
         return fail ("line " + std::to_string (lineNo) + ": the thickness is not a number");
      }
      if (!number (get (2), r.feed) || r.feed <= 0) {
         return fail ("line " + std::to_string (lineNo) + ": the feed is not a number");
      }
      // "3.800" in a spreadsheet in Spanish or German is three thousand eight hundred, not 3.8:
      // a speed written with thousands points (a speed is never a few mm/min with three decimals).
      {
         static const std::regex thousands (R"(^\d{1,3}(\.\d{3})+$)");
         const std::string f = trim (get (2));
         if (std::regex_match (f, thousands)) {
            std::string whole = f;
            whole.erase (std::remove (whole.begin (), whole.end (), '.'), whole.end ());
            r.feed = std::atof (whole.c_str ());
         }
      }
      const struct {
         int k;
         double *to;
      } numbers[] = {{3, &r.pierceSeconds}, {4, &r.kerf}, {5, &r.leadIn}, {8, &r.pressure}, {9, &r.drillBelow}};
      for (const auto &n : numbers) {
         if (!trim (get (n.k)).empty ()) {
            if (!number (get (n.k), v) || v < 0) {
               return fail ("line " + std::to_string (lineNo) + ": column " + kColumns[n.k] + " is not a number");
            }
            *n.to = v;
         }
      }
      if (!trim (get (6)).empty ()) {
         if (!number (get (6), v) || v <= 0 || v > 100) {
            return fail ("line " + std::to_string (lineNo) + ": the power is not a percentage");
         }
         r.power = static_cast<int> (std::lround (v));
      }
      r.gas = trim (get (7));
      r.note = trim (get (10));
      t.rows.push_back (r);
   }
   if (!header) {
      return fail ("there is no header line (material;thickness;feed;…)");
   }
   if (t.rows.empty ()) {
      return fail ("the table has no rows");
   }
   table.name = t.name.empty () ? table.name : t.name;
   table.process = t.process;
   table.rows = std::move (t.rows);
   return true;
}

// ------------------------------------------------------------------------------- built in

const std::vector<CutTable> &CutTable::builtIns ()
{
   using F = MaterialFamily;
   static const std::vector<CutTable> tables = [] {
      std::vector<CutTable> out;
      {
         // Fibre laser, 3 kW: steel with nitrogen (or air) when thin, oxygen from 3 mm.
         CutTable t {"fiber-3kw", "Fibre laser 3 kW", "fiber", {}};
         const struct {
            double t, feed, pierce, kerf, lead;
            const char *gas;
            double bar;
         } steel[] = {{1, 20000, 0.1, 0.10, 1.0, "N2", 12}, {1.5, 15000, 0.1, 0.10, 1.0, "N2", 12}, {2, 9000, 0.2, 0.12, 1.5, "N2", 14},
                      {3, 3800, 0.4, 0.15, 2.0, "O2", 0.8},  {4, 3200, 0.5, 0.18, 2.0, "O2", 0.7},    {5, 2700, 0.7, 0.20, 2.5, "O2", 0.7},
                      {6, 2300, 1.0, 0.22, 3.0, "O2", 0.6},  {8, 1800, 1.5, 0.26, 4.0, "O2", 0.6},    {10, 1200, 2.0, 0.30, 5.0, "O2", 0.5},
                      {12, 1000, 3.0, 0.35, 5.0, "O2", 0.5}, {16, 700, 4.5, 0.45, 6.0, "O2", 0.5},    {20, 500, 6.0, 0.50, 8.0, "O2", 0.5}};
         for (const auto &r : steel) {
            t.rows.push_back (row (F::Steel, r.t, r.feed, r.pierce, r.kerf, r.lead, r.gas, r.bar));
         }
         const struct {
            double t, feed, pierce, kerf, lead, bar;
         } stainless[] = {{1, 20000, 0.1, 0.10, 1.0, 14}, {2, 8000, 0.2, 0.12, 1.5, 15}, {3, 4000, 0.3, 0.15, 2.0, 16}, {4, 2600, 0.5, 0.18, 2.0, 16},
                          {5, 1800, 0.7, 0.20, 2.5, 17}, {6, 1200, 1.0, 0.22, 3.0, 18}, {8, 600, 1.5, 0.26, 4.0, 18},  {10, 300, 2.5, 0.30, 5.0, 18}};
         for (const auto &r : stainless) {
            t.rows.push_back (row (F::Stainless, r.t, r.feed, r.pierce, r.kerf, r.lead, "N2", r.bar));
         }
         const struct {
            double t, feed, pierce, kerf, lead, bar;
         } alu[] = {{1, 18000, 0.1, 0.10, 1.0, 12}, {2, 7000, 0.2, 0.12, 1.5, 14}, {3, 3500, 0.4, 0.15, 2.0, 15}, {4, 2000, 0.6, 0.18, 2.0, 16},
                    {5, 1300, 0.8, 0.20, 2.5, 16},  {6, 900, 1.0, 0.22, 3.0, 17},  {8, 400, 2.0, 0.26, 4.0, 18}};
         for (const auto &r : alu) {
            t.rows.push_back (row (F::Aluminium, r.t, r.feed, r.pierce, r.kerf, r.lead, "N2", r.bar));
         }
         const struct {
            double t, feed, pierce, kerf, lead, bar;
         } brass[] = {{1, 9000, 0.2, 0.10, 1.0, 12}, {2, 3500, 0.4, 0.12, 1.5, 14}, {3, 1500, 0.8, 0.15, 2.0, 15}, {4, 900, 1.2, 0.18, 2.0, 16},
                      {5, 500, 1.8, 0.20, 2.5, 16}};
         for (const auto &r : brass) {
            t.rows.push_back (row (F::Copper, r.t, r.feed, r.pierce, r.kerf, r.lead, "N2", r.bar));
         }
         out.push_back (t);
      }
      {
         // CO2 laser, 100 W tube (wood, boards, acrylic): power in % of the tube.
         CutTable t {"co2-100w", "CO2 laser 100 W (wood and plastic)", "co2", {}};
         const struct {
            F m;
            double t, feed, pierce, kerf;
            int power;
         } r[] = {{F::Wood, 3, 1500, 0.1, 0.15, 70},   {F::Wood, 4, 1200, 0.1, 0.18, 75},   {F::Wood, 6, 700, 0.2, 0.20, 85},
                  {F::Wood, 9, 400, 0.3, 0.25, 95},    {F::Wood, 12, 250, 0.5, 0.30, 100},  {F::Wood, 18, 120, 0.8, 0.35, 100},
                  {F::Plastic, 2, 1500, 0.1, 0.15, 60}, {F::Plastic, 3, 1000, 0.1, 0.18, 70}, {F::Plastic, 5, 600, 0.2, 0.20, 85},
                  {F::Plastic, 8, 300, 0.3, 0.25, 100}, {F::Plastic, 10, 200, 0.4, 0.28, 100}};
         for (const auto &x : r) {
            t.rows.push_back (row (x.m, x.t, x.feed, x.pierce, x.kerf, 1.0, "Air", 1.5, 0.0, x.power));
         }
         out.push_back (t);
      }
      {
         // Air plasma, 65 A class (45 A on thin sheet): holes smaller than the thickness are marked to drill.
         CutTable t {"plasma-65a", "Air plasma 65 A", "plasma", {}};
         const struct {
            double t, feed, pierce, kerf, lead;
            const char *amps;
         } steel[] = {{1.5, 7000, 0.0, 1.4, 3.0, "45 A"}, {2, 6500, 0.0, 1.4, 3.0, "45 A"}, {3, 5600, 0.1, 1.5, 4.0, "65 A"},
                      {4, 4600, 0.2, 1.5, 4.0, "65 A"},  {5, 3900, 0.2, 1.6, 4.0, "65 A"},  {6, 3300, 0.3, 1.7, 5.0, "65 A"},
                      {8, 2400, 0.5, 1.8, 5.0, "65 A"},  {10, 1650, 0.5, 1.9, 6.0, "65 A"}, {12, 1250, 0.7, 2.0, 6.0, "65 A"},
                      {15, 850, 1.2, 2.2, 7.0, "65 A"},  {20, 500, 1.5, 2.3, 8.0, "65 A"},  {25, 280, 2.0, 2.4, 8.0, "65 A"}};
         for (const auto &r : steel) {
            t.rows.push_back (row (F::Steel, r.t, r.feed, r.pierce, r.kerf, r.lead, "Air", 5.9, r.t, 100, r.amps));
         }
         for (const auto &r : steel) {
            if (r.t <= 20) {
               t.rows.push_back (row (F::Stainless, r.t, r.feed * 0.85, r.pierce, r.kerf, r.lead, "Air", 5.9, r.t, 100, r.amps));
            }
         }
         for (const auto &r : steel) {
            if (r.t <= 20) {
               t.rows.push_back (row (F::Aluminium, r.t, r.feed * 1.1, r.pierce, r.kerf, r.lead, "Air", 5.9, r.t, 100, r.amps));
            }
         }
         out.push_back (t);
      }
      {
         // Oxy-fuel (oxygen and acetylene or propane): steel only; the pierce time includes the preheat.
         CutTable t {"oxyfuel", "Oxy-fuel", "oxyfuel", {}};
         const struct {
            double t, feed, pierce, kerf, bar;
         } steel[] = {{6, 650, 15, 1.5, 2.0},  {10, 550, 20, 2.0, 2.5},  {15, 500, 25, 2.0, 3.0},  {20, 450, 30, 2.5, 3.5},
                      {25, 400, 35, 2.5, 4.0}, {30, 370, 40, 3.0, 4.0},  {40, 330, 50, 3.0, 4.5},  {50, 300, 60, 3.0, 5.0},
                      {75, 230, 90, 4.0, 5.5}, {100, 180, 120, 4.0, 6.0}};
         for (const auto &r : steel) {
            t.rows.push_back (row (F::Steel, r.t, r.feed, r.pierce, r.kerf, std::min (10.0, 3.0 + r.t * 0.1), "O2", r.bar, r.t * 1.5));
         }
         out.push_back (t);
      }
      {
         // Abrasive waterjet, about 3800 bar (55 000 psi), medium quality.
         CutTable t {"waterjet", "Abrasive waterjet", "waterjet", {}};
         const struct {
            double t, feed, pierce;
         } steel[] = {{1, 900, 1}, {2, 600, 2}, {3, 450, 3}, {5, 300, 5}, {6, 250, 6}, {10, 150, 10}, {20, 70, 20}, {30, 45, 30}, {50, 25, 50}};
         for (const auto &r : steel) {
            t.rows.push_back (row (F::Steel, r.t, r.feed, r.pierce, 1.0, 2.0, "", 0.0));
            t.rows.push_back (row (F::Stainless, r.t, r.feed * 0.85, r.pierce * 1.2, 1.0, 2.0, "", 0.0));
            t.rows.push_back (row (F::Aluminium, r.t, r.feed * 2.2, r.pierce * 0.5, 1.0, 2.0, "", 0.0));
         }
         std::stable_sort (t.rows.begin (), t.rows.end (), [] (const CutSetting &a, const CutSetting &b) { return a.material < b.material; });
         out.push_back (t);
      }
      return out;
   }();
   return tables;
}

} // namespace nestalis
