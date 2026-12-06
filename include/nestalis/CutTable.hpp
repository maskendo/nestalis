#pragma once
#include "nestalis/Export.hpp"
#include "nestalis/CutPlan.hpp"

#include <string>
#include <vector>

namespace nestalis
{

/**
 * @brief Cutting tables: how fast, with what pierce time, kerf, power and gas a machine cuts each
 *        material at each thickness, as the makers of cutting machines give them.
 *
 * The workshop says what the sheet is ("Carbon steel (S235)", 3 mm) and the table gives the
 * settings: those of that thickness, or worked out between the two nearest thicknesses of the same
 * material (the speed on a logarithmic scale, the rest in a straight line). Thinner than the
 * thinnest row, that row is used (slower than it could be, never too fast); thicker than the
 * thickest, nothing is given: the machine may not cut it.
 *
 * Materials are matched by family (steel, stainless, aluminium, copper and brass, titanium, wood,
 * plastic), from the name in any of the five languages of the program.
 */
enum class MaterialFamily { Unknown, Steel, Stainless, Aluminium, Copper, Titanium, Wood, Plastic };

/// The family of a material from its name ("Acero inoxidable (AISI 304)" -> Stainless).
NESTALIS_API MaterialFamily materialFamily (const std::string &name);
/// "steel", "stainless"… (as in the CSV files); empty for Unknown.
NESTALIS_API std::string familyKey (MaterialFamily family);
/// From a key or a name; Unknown if neither.
NESTALIS_API MaterialFamily familyFromKey (const std::string &key);

/// One row: a material at one thickness.
struct NESTALIS_API CutSetting {
   MaterialFamily material {MaterialFamily::Steel};
   double thickness {1.0}; ///< mm
   double feed {3000.0}; ///< cutting speed, mm/min
   double pierceSeconds {0.5};
   double kerf {0.2}; ///< mm
   double leadIn {2.0}; ///< mm
   int power {100}; ///< % of full power
   std::string gas; ///< "O2", "N2", "Air"…
   double pressure {0.0}; ///< bar (0: not given)
   double drillBelow {0.0}; ///< holes smaller than this are marked to drill (plasma, oxy-fuel); 0: none
   std::string note; ///< "65 A", "nozzle 1.5"…
};

struct NESTALIS_API CutTable {
   std::string id; ///< "fiber-3kw"…; tables of one's own: "own-…"
   std::string name; ///< "Fibre laser 3 kW"
   /// The kind of machine: "fiber", "co2", "plasma", "oxyfuel", "waterjet", "router", "knife".
   std::string process {"fiber"};
   std::vector<CutSetting> rows;

   /// What the table gives for a material and thickness.
   struct Match {
      enum Kind {
         None, ///< not for this material, or thicker than the table goes: nothing to apply
         Exact, ///< a row of that thickness
         Between, ///< worked out between two rows
         Thinner, ///< thinner than the thinnest row: that row
      };
      Kind kind {None};
      CutSetting setting;
      double below {0.0}, above {0.0}; ///< the thicknesses it comes from (Between, Thinner)
      bool usable () const { return kind != None; }
   };
   Match find (const std::string &materialName, double thickness) const;
   Match find (MaterialFamily family, double thickness) const;

   /// The families the table has rows for, in order.
   std::vector<MaterialFamily> families () const;
   /// Its thicknesses for a family, thinnest first.
   std::vector<double> thicknesses (MaterialFamily family) const;

   /// Puts a row's settings on the machine's (speed, pierce, kerf, lead-in, power, gas, pressure,
   /// holes to drill); the rest stays as it was.
   static void apply (const CutSetting &setting, CutParams &params);

   /// Semicolon or comma separated, one row a line, with a header; "# name:" and "# process:"
   /// lines on top. Decimal comma accepted with semicolons (as spreadsheets in Spanish write).
   std::string toCsv () const;
   /// False, and why (line and column), if the text is not a cutting table.
   static bool fromCsv (const std::string &text, CutTable &table, std::string *error = nullptr);

   /// Typical tables to start from: fibre laser 3 kW, CO2 laser 100 W (wood and plastic), plasma
   /// 65 A, oxy-fuel and abrasive waterjet. Rough figures: each machine has its own, in its manual.
   static const std::vector<CutTable> &builtIns ();
};

} // namespace nestalis
