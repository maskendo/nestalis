// Cutting tables: materials by name in five languages, rows found or worked out between two
// thicknesses, never too fast, CSV both ways, and what the settings change in the program.
#include "nestalis/CutPlan.hpp"
#include "nestalis/CutTable.hpp"
#include "nestalis/PostProcessor.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <set>
#include <string>

using namespace nestalis;

TEST (CutTable, MaterialFamiliesInFiveLanguages)
{
   EXPECT_EQ (materialFamily ("Carbon steel (S235)"), MaterialFamily::Steel);
   EXPECT_EQ (materialFamily ("Acero al carbono (S235)"), MaterialFamily::Steel);
   EXPECT_EQ (materialFamily ("Baustahl"), MaterialFamily::Steel);
   EXPECT_EQ (materialFamily ("Acier S355"), MaterialFamily::Steel);
   EXPECT_EQ (materialFamily ("碳钢 (S235)"), MaterialFamily::Steel);
   EXPECT_EQ (materialFamily ("Stainless steel (AISI 304)"), MaterialFamily::Stainless);
   EXPECT_EQ (materialFamily ("Acero inoxidable (AISI 304)"), MaterialFamily::Stainless);
   EXPECT_EQ (materialFamily ("Edelstahl 1.4301"), MaterialFamily::Stainless);
   EXPECT_EQ (materialFamily ("不锈钢"), MaterialFamily::Stainless);
   EXPECT_EQ (materialFamily ("Aluminium (5754)"), MaterialFamily::Aluminium);
   EXPECT_EQ (materialFamily ("Aluminio"), MaterialFamily::Aluminium);
   EXPECT_EQ (materialFamily ("铝板"), MaterialFamily::Aluminium);
   EXPECT_EQ (materialFamily ("Brass"), MaterialFamily::Copper);
   EXPECT_EQ (materialFamily ("Latón"), MaterialFamily::Copper);
   EXPECT_EQ (materialFamily ("黄铜"), MaterialFamily::Copper);
   EXPECT_EQ (materialFamily ("Plywood"), MaterialFamily::Wood);
   EXPECT_EQ (materialFamily ("Contrachapado"), MaterialFamily::Wood);
   EXPECT_EQ (materialFamily ("MDF"), MaterialFamily::Wood);
   EXPECT_EQ (materialFamily ("Acrylic (PMMA)"), MaterialFamily::Plastic);
   EXPECT_EQ (materialFamily ("Metacrilato (PMMA)"), MaterialFamily::Plastic);
   EXPECT_EQ (materialFamily ("Unobtainium"), MaterialFamily::Unknown);
   EXPECT_EQ (familyFromKey ("stainless"), MaterialFamily::Stainless);
   EXPECT_EQ (familyFromKey ("Aluminum"), MaterialFamily::Aluminium);
   EXPECT_EQ (familyKey (MaterialFamily::Copper), "copper");
}

TEST (CutTable, ExactBetweenThinnerAndThicker)
{
   const CutTable &fiber = CutTable::builtIns ().front ();
   ASSERT_EQ (fiber.id, "fiber-3kw");
   // A row of that thickness.
   CutTable::Match m = fiber.find ("Carbon steel (S235)", 3.0);
   ASSERT_EQ (m.kind, CutTable::Match::Exact);
   EXPECT_DOUBLE_EQ (m.setting.feed, 3800);
   EXPECT_EQ (m.setting.gas, "O2");
   // Between 3 and 4 mm: the speed on a log scale (slower than the straight line), the rest in a straight line.
   m = fiber.find (MaterialFamily::Steel, 3.5);
   ASSERT_EQ (m.kind, CutTable::Match::Between);
   EXPECT_DOUBLE_EQ (m.below, 3.0);
   EXPECT_DOUBLE_EQ (m.above, 4.0);
   EXPECT_NEAR (m.setting.feed, std::sqrt (3800.0 * 3200.0), 1e-6);
   EXPECT_LT (m.setting.feed, (3800.0 + 3200.0) / 2);
   EXPECT_NEAR (m.setting.kerf, (0.15 + 0.18) / 2, 1e-9);
   EXPECT_NEAR (m.setting.pierceSeconds, 0.45, 1e-9);
   EXPECT_DOUBLE_EQ (m.setting.thickness, 3.5);
   // Between two gases: that of the nearer row, and its pressure.
   m = fiber.find (MaterialFamily::Steel, 2.2);
   ASSERT_EQ (m.kind, CutTable::Match::Between);
   EXPECT_EQ (m.setting.gas, "N2");
   EXPECT_DOUBLE_EQ (m.setting.pressure, 14);
   m = fiber.find (MaterialFamily::Steel, 2.8);
   EXPECT_EQ (m.setting.gas, "O2");
   EXPECT_DOUBLE_EQ (m.setting.pressure, 0.8);
   // Thinner than the thinnest: that row (never faster than the table says).
   m = fiber.find (MaterialFamily::Steel, 0.5);
   ASSERT_EQ (m.kind, CutTable::Match::Thinner);
   EXPECT_DOUBLE_EQ (m.setting.feed, 20000);
   // Thicker than the thickest: nothing.
   m = fiber.find (MaterialFamily::Steel, 25.0);
   EXPECT_EQ (m.kind, CutTable::Match::None);
   EXPECT_FALSE (m.usable ());
   EXPECT_DOUBLE_EQ (m.above, 20.0);
   // A material the table has no rows for.
   EXPECT_FALSE (fiber.find ("Plywood", 3.0).usable ());
   EXPECT_FALSE (fiber.find ("Unobtainium", 3.0).usable ());
   EXPECT_FALSE (fiber.find ("Carbon steel", 0.0).usable ());
}

TEST (CutTable, BuiltInTablesAreSound)
{
   std::set<std::string> ids;
   for (const CutTable &t : CutTable::builtIns ()) {
      EXPECT_TRUE (ids.insert (t.id).second) << t.id;
      EXPECT_FALSE (t.name.empty ());
      EXPECT_FALSE (t.rows.empty ());
      for (MaterialFamily f : t.families ()) {
         // Thicker never faster, never a shorter pierce, never a narrower kerf.
         const std::vector<double> ts = t.thicknesses (f);
         for (size_t i = 1; i < ts.size (); ++i) {
            const CutSetting a = t.find (f, ts[i - 1]).setting, b = t.find (f, ts[i]).setting;
            EXPECT_LE (b.feed, a.feed) << t.id << " " << familyKey (f) << " " << ts[i];
            EXPECT_GE (b.pierceSeconds, a.pierceSeconds) << t.id << " " << ts[i];
            EXPECT_GE (b.kerf, a.kerf) << t.id << " " << ts[i];
         }
      }
   }
   for (const char *id : {"fiber-3kw", "co2-100w", "plasma-65a", "oxyfuel", "waterjet"}) {
      EXPECT_TRUE (ids.count (id)) << id;
   }
   // Plasma marks the holes smaller than the thickness, to drill them.
   for (const CutTable &t : CutTable::builtIns ()) {
      if (t.id == "plasma-65a") {
         EXPECT_DOUBLE_EQ (t.find (MaterialFamily::Steel, 10).setting.drillBelow, 10);
      }
   }
}

TEST (CutTable, CsvBothWays)
{
   CutTable t = CutTable::builtIns ()[2];
   const std::string csv = t.toCsv ();
   CutTable back;
   std::string error;
   ASSERT_TRUE (CutTable::fromCsv (csv, back, &error)) << error;
   EXPECT_EQ (back.name, t.name);
   EXPECT_EQ (back.process, "plasma");
   ASSERT_EQ (back.rows.size (), t.rows.size ());
   for (size_t i = 0; i < t.rows.size (); ++i) {
      EXPECT_EQ (back.rows[i].material, t.rows[i].material);
      EXPECT_NEAR (back.rows[i].feed, t.rows[i].feed, 1e-3);
      EXPECT_NEAR (back.rows[i].kerf, t.rows[i].kerf, 1e-9);
      EXPECT_EQ (back.rows[i].gas, t.rows[i].gas);
      EXPECT_EQ (back.rows[i].note, t.rows[i].note);
   }
   // As a spreadsheet in Spanish saves it: semicolons, decimal commas, other column names and order, a BOM.
   const std::string spreadsheet = "\xEF\xBB\xBF# name: Mi láser\nThickness;Material;Speed;Pierce time;Kerf;Gas;Pressure\n"
                                   "1,5;Acero inoxidable;12000;0,2;0,1;N2;14\n3;stainless;4000;0,3;0,15;N2;16\n";
   CutTable mine;
   ASSERT_TRUE (CutTable::fromCsv (spreadsheet, mine, &error)) << error;
   EXPECT_EQ (mine.name, "Mi láser");
   ASSERT_EQ (mine.rows.size (), 2u);
   EXPECT_EQ (mine.rows[0].material, MaterialFamily::Stainless);
   EXPECT_DOUBLE_EQ (mine.rows[0].thickness, 1.5);
   EXPECT_DOUBLE_EQ (mine.rows[0].pierceSeconds, 0.2);
   EXPECT_DOUBLE_EQ (mine.rows[1].pressure, 16);
   EXPECT_EQ (mine.rows[0].power, 100);
   // Column names in Spanish, German, French.
   ASSERT_TRUE (CutTable::fromCsv ("Material;Espesor (mm);Velocidad;Perforación (s);Sangría;Potencia\nacero;2;5000;0,3;0,2;90\n", mine, &error)) << error;
   EXPECT_DOUBLE_EQ (mine.rows[0].kerf, 0.2);
   EXPECT_EQ (mine.rows[0].power, 90);
   ASSERT_TRUE (CutTable::fromCsv ("Werkstoff;Dicke;Vorschub;Schnittspalt\nEdelstahl;2;5000;0,2\n", mine, &error)) << error;
   EXPECT_EQ (mine.rows[0].material, MaterialFamily::Stainless);
   ASSERT_TRUE (CutTable::fromCsv ("Matériau;Épaisseur;Vitesse\nacier;2;5000\n", mine, &error)) << error;
   EXPECT_EQ (mine.rows[0].material, MaterialFamily::Steel);
   // Speeds with thousands points, as spreadsheets in Spanish or German write them: 3.800 is 3800.
   ASSERT_TRUE (CutTable::fromCsv ("material;thickness;feed;kerf\nsteel;3;3.800;0.150\nsteel;1;12.500;0,1\nsteel;0,5;1.5;0,1\n", mine, &error)) << error;
   EXPECT_DOUBLE_EQ (mine.rows[0].feed, 3800);
   EXPECT_DOUBLE_EQ (mine.rows[0].kerf, 0.15); // only the speed: a kerf of 0.150 stays 0.15
   EXPECT_DOUBLE_EQ (mine.rows[1].feed, 12500);
   EXPECT_DOUBLE_EQ (mine.rows[2].feed, 1.5);
   // Commas, as in English.
   ASSERT_TRUE (CutTable::fromCsv ("material,thickness,feed,power\nwood,3,1500,70\n", mine, &error)) << error;
   EXPECT_EQ (mine.rows[0].power, 70);
   // What is wrong is said, with the line.
   EXPECT_FALSE (CutTable::fromCsv ("material;thickness;feed\nsteel;three;1000\n", mine, &error));
   EXPECT_NE (error.find ("line 2"), std::string::npos);
   EXPECT_FALSE (CutTable::fromCsv ("material;thickness;feed\nunobtainium;3;1000\n", mine, &error));
   EXPECT_NE (error.find ("unobtainium"), std::string::npos);
   EXPECT_FALSE (CutTable::fromCsv ("a;b;c\n1;2;3\n", mine, &error));
   EXPECT_FALSE (CutTable::fromCsv ("material;thickness;feed\n", mine, &error));
   EXPECT_FALSE (CutTable::fromCsv ("material;thickness;feed;power\nsteel;3;1000;150\n", mine, &error));
}

TEST (CutTable, AppliedToTheMachineAndTheProgram)
{
   CutParams p;
   p.tabs = 2;
   p.costPerHour = 77;
   const CutTable &co2 = CutTable::builtIns ()[1];
   const CutTable::Match m = co2.find ("Plywood", 3.0);
   ASSERT_TRUE (m.usable ());
   CutTable::apply (m.setting, p);
   EXPECT_DOUBLE_EQ (p.feed, 1500);
   EXPECT_EQ (p.power, 70);
   EXPECT_EQ (p.gas, "Air");
   EXPECT_DOUBLE_EQ (p.gasPressure, 1.5);
   EXPECT_EQ (p.tabs, 2); // what the table does not say stays
   EXPECT_DOUBLE_EQ (p.costPerHour, 77);

   // The program cuts at that power (GRBL: S out of 1000) and says the gas.
   const Polygon square {Ring {{10 * Config::SCALE, 10 * Config::SCALE}, {60 * Config::SCALE, 10 * Config::SCALE}, {60 * Config::SCALE, 60 * Config::SCALE},
                               {10 * Config::SCALE, 60 * Config::SCALE}},
                         {}};
   const std::vector<CutSheetPlan> plans {CutPlanner::plan ({square}, p)};
   const std::string grbl = PostProcessor::byId ("grbl-laser").write (plans, p, 300.0, "test");
   EXPECT_NE (grbl.find ("S700"), std::string::npos) << grbl;
   EXPECT_EQ (grbl.find ("S1000"), std::string::npos);
   EXPECT_NE (grbl.find ("Air"), std::string::npos);
   EXPECT_TRUE (PostProcessor::byId ("grbl-laser").check (plans, p, 300.0).ok);
   // Full power, and no gas: the program as before.
   CutParams plain;
   const std::vector<CutSheetPlan> plainPlans {CutPlanner::plan ({square}, plain)};
   const std::string before = PostProcessor::byId ("grbl-laser").write (plainPlans, plain, 300.0, "test");
   EXPECT_NE (before.find ("S1000"), std::string::npos);
   EXPECT_EQ (before.find ("Air"), std::string::npos);
}
