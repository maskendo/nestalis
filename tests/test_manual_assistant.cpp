// Reading a control's manual: the rules, the questions to a model and what is done with its answers.
// The manuals here are short texts written in the way control manuals write things.
#include "nestalis/CutPlan.hpp"
#include "nestalis/ManualAssistant.hpp"

#include <gtest/gtest.h>

#include <map>
#include <string>

using namespace nestalis;

namespace
{
const i64 k = Config::SCALE;

std::vector<CutSheetPlan> job (const CutParams &params)
{
   std::vector<Polygon> parts {Polygon {Ring {{10 * k, 10 * k}, {110 * k, 10 * k}, {110 * k, 70 * k}, {10 * k, 70 * k}}, {}}};
   std::vector<CutSheetPlan> plans {CutPlanner::plan (parts, params), CutPlanner::plan (parts, params)};
   CutPlanner::prependMarks (plans[0], {{{50, 30}, {55, 30}, {55, 35}, {50, 30}}}, params);
   return plans;
}

/// A Fagor-style programming manual (English).
std::vector<ManualPage> fagorManual ()
{
   return {
      {1, "CNC 8055\nProgramming manual\nFagor Automation\nSoft: V02.2x"},
      {2, "Contents\n1 General concepts\n2 Construction of a program\n7.2 Dwell (G04 K)\nFagor 8055 and 8055i"},
      {38, "Block comment\nThe CNC allows you to incorporate any kind of information into all blocks in the form of a comment. The comment is "
           "programmed at the end of the block, and should begin with the character \";\" (semicolon).\nIf a block begins with \";\" all its "
           "contents will be considered as a comment."},
      {40, "Block number N(0-9999)\nThe block number or label is used to identify the block. It is made up of the letter N followed by up to 4 "
           "digits (N0 - N9999). The CNC does not require the blocks to be numbered in order."},
      {64, "G70: Programming in inches. G71: Programming in millimetres (metric). On power-up the CNC assumes G71 or G70 depending on the "
           "machine parameter."},
      {78, "M00. Program stop\nWhen the CNC reads code M00 in a block, it interrupts the program. To resume execution, press CYCLE START.\n"
           "M02. End of program\nThis code indicates the end of program."},
      {79, "M30. End of program with return to the first block\nIt is identical to M02 except that the CNC returns to the first block of the "
           "program."},
      {112, "Dwell (G04 K)\nA dwell can be programmed via function G04 K. The dwell value is programmed in hundredths of a second via format K5 "
            "(1..99999).\nExample:\nG04 K50 ; Dwell of 50 hundredths of a second (0.5 seconds)\nG04 K200 ; Dwell of 200 hundredths of a second (2 seconds)"},
      {120, "Circular interpolation (G02, G03)\nThe arc centre coordinates are defined by I, J, measured from the starting point of the arc. "
            "Example: G90 G02 X60 Y40 I10 J0\nG01 X10 Y20\nG00 X0 Y0\nG01 X50\nG02 X70 Y30 I10 J0\nG03 X10 Y10 I5 J5\nG01 Y30"},
      {140, "Tool radius compensation (G40, G41, G42)\nG41: Left-hand tool radius compensation. G42: right-hand. G40: cancellation of the "
            "compensation. G41 D1 selects the offset table."},
   };
}

/// The same, in Spanish (the rules read Spanish too).
std::vector<ManualPage> fagorSpanish ()
{
   return {
      {1, "CNC 8055\nManual de programación\nFagor Automation"},
      {38, "Comentario de bloque\nEl CNC permite asociar a todos los bloques cualquier tipo de información a modo de comentario. El comentario "
           "se programará al final del bloque y deberá comenzar por el carácter \";\" (punto y coma)."},
      {112, "Temporización (G04 K)\nPor medio de la función G04 K se puede programar una temporización. El valor de la temporización se "
            "programa en centésimas de segundo.\nG04 K50 ; Temporización de 50 centésimas de segundo (0,5 segundos)"},
      {78, "M00. Parada de programa\nCuando el CNC lee el código M00 interrumpe el programa.\nM30. Fin de programa con vuelta al comienzo"},
   };
}

/// A plasma shape cutting control: a table of M codes, a row per line, comments in brackets.
std::vector<ManualPage> plasmaManual ()
{
   return {
      {1, "Shape cutting control\nProgrammer reference"},
      {12, "Comments are written in parentheses: ( this is a comment ). Lines in brackets are shown to the operator."},
      {30, "M codes\nM00  Program stop\nM02  End of program\nM07  Cutting device on\nM08  Cutting device off\nM09  Enable marker 1\n"
           "M10  Disable marker 1\nM50  Height sensor disable\nM51  Height sensor enable"},
      {31, "G codes\nG40  Kerf compensation off\nG41  Left kerf compensation\nG42  Right kerf compensation\nG04 X  Dwell, X in seconds "
           "(G04 X0.5)"},
      {40, "Example program\n%\nO1001\nG21\nG90\nG00 X10 Y10\nM07\nG01 X100\nM08\nM02\n%\nAnother:\n%\nO1002\nG00 X5\nM02\n%"},
   };
}

std::string value (const ManualAssistant::Result &r, const std::string &field)
{
   for (const auto &e : r.evidence) {
      if (e.field == field) {
         return e.value;
      }
   }
   return "";
}

const ManualAssistant::Evidence *best (const ManualAssistant::Result &r, const std::string &field)
{
   for (const auto &e : r.evidence) {
      if (e.field == field) {
         return &e;
      }
   }
   return nullptr;
}
} // namespace

TEST (ManualAssistant, TheRulesReadAFagorManual)
{
   const auto r = ManualAssistant::read (fagorManual ());
   EXPECT_EQ (r.control, "Fagor 8055");
   EXPECT_EQ (r.base, "fagor-8055");
   EXPECT_EQ (value (r, "comments"), ";");
   EXPECT_EQ (value (r, "dwell"), "G04 K{cs}");
   EXPECT_EQ (value (r, "metric"), "G71");
   EXPECT_EQ (value (r, "lineWrap"), "9999");
   EXPECT_EQ (value (r, "programEnd"), "M30");
   EXPECT_EQ (value (r, "sheetChange"), "M00");
   EXPECT_EQ (value (r, "kerfOn"), "G41");
   // Every finding says where, and the quote is the manual's.
   for (const auto &e : r.evidence) {
      SCOPED_TRACE (e.field);
      EXPECT_GT (e.page, 0);
      EXPECT_FALSE (e.fromModel);
      EXPECT_GT (ManualAssistant::findQuote (fagorManual (), e.quote, e.page), 0) << e.quote;
   }
   const auto *dwell = best (r, "dwell");
   ASSERT_NE (dwell, nullptr);
   EXPECT_EQ (dwell->page, 112);
}

TEST (ManualAssistant, TheRulesReadSpanishAndAPlasmaTable)
{
   const auto es = ManualAssistant::read (fagorSpanish ());
   EXPECT_EQ (value (es, "comments"), ";");
   EXPECT_EQ (value (es, "dwell"), "G04 K{cs}");
   EXPECT_EQ (value (es, "sheetChange"), "M00");

   const auto plasma = ManualAssistant::read (plasmaManual ());
   EXPECT_EQ (value (plasma, "comments"), "(");
   EXPECT_EQ (value (plasma, "beamOn"), "M07");
   EXPECT_EQ (value (plasma, "beamOff"), "M08");
   EXPECT_EQ (value (plasma, "markOn"), "M09");
   EXPECT_EQ (value (plasma, "markOff"), "M10");
   EXPECT_EQ (value (plasma, "dwell"), "G04 X{s}");
   EXPECT_EQ (value (plasma, "programEnd"), "M02");
   EXPECT_EQ (value (plasma, "programNumber"), "% O");
   // Applied on the generic postprocessor: it writes as that control wants, and cuts the plan.
   PostProcessor p = ManualAssistant::apply (PostProcessor::byId (plasma.base), plasma.evidence);
   EXPECT_EQ (p.beamOn, "M07");
   EXPECT_EQ (p.beamOff, "M08");
   EXPECT_EQ (p.markOn, "M09");
   EXPECT_EQ (p.markOff, "M10");
   EXPECT_EQ (p.dwell, "G04 X{s}");
   EXPECT_EQ (p.kerfOn, "G41");
   EXPECT_FALSE (p.machineKerf) << "the manual tells the code; whether the control offsets the kerf is the user's choice";
   ASSERT_EQ (p.programStart.size (), 2u);
   EXPECT_EQ (p.programStart[1], "O{program}");
   CutParams params;
   EXPECT_TRUE (p.check (job (params), params, 300.0).ok);
}

TEST (ManualAssistant, TheModelOnlyPointsAtWhatTheManualSays)
{
   const auto manual = plasmaManual ();
   // A model that answers each question: right, with a quote that is not in the manual, with a
   // code the quote does not hold, or with a value of the wrong form.
   std::map<std::string, std::string> answers {
      {"beamOn", R"({"quote": "M07  Cutting device on", "page": 30, "value": "M07"})"},
      {"beamOff", R"({"quote": "M08 switches the torch off", "page": 30, "value": "M08"})"}, // invented quote
      {"programEnd", R"({"quote": "M02  End of program", "page": 30, "value": "M30"})"}, // M30 is not in the quote
      {"dwell", R"({"quote": "G04 X  Dwell, X in seconds", "page": 31, "value": "wait a bit"})"}, // wrong form
      {"comments", R"({"quote": "Comments are written in parentheses", "page": 99, "value": "("})"}, // wrong page: found anyway
      {"extension", R"({"quote": "", "page": 0, "value": null})"},
   };
   int asked = 0;
   std::string lastGrammar;
   const ManualAssistant::Model model = [&] (const std::string &system, const std::string &user, const std::string &grammar) {
      ++asked;
      lastGrammar = grammar;
      EXPECT_NE (system.find ("never guess"), std::string::npos);
      EXPECT_NE (user.find ("[page "), std::string::npos);
      for (const auto &q : ManualAssistant::questions ()) {
         if (user.find (q.ask) != std::string::npos) {
            const auto it = answers.find (q.field);
            return it == answers.end () ? std::string (R"({"quote": "", "page": 0, "value": null})") : it->second;
         }
      }
      return std::string ();
   };
   ManualAssistant::Options options;
   int calls = 0;
   options.progress = [&] (int, int, const std::string &) { return ++calls > 0; };
   const auto r = ManualAssistant::read (manual, model, options);
   EXPECT_GT (asked, 5);
   EXPECT_GT (calls, asked);
   EXPECT_EQ (r.answersRejected, 3);
   std::map<std::string, int> fromModel;
   for (const auto &e : r.evidence) {
      if (e.fromModel) {
         ++fromModel[e.field];
      }
   }
   EXPECT_EQ (fromModel["beamOn"], 1);
   EXPECT_EQ (fromModel["beamOff"], 0) << "an invented quote counts for nothing";
   EXPECT_EQ (fromModel["programEnd"], 0) << "a code that is not in the quote";
   EXPECT_EQ (fromModel["dwell"], 0) << "a value of the wrong form";
   EXPECT_EQ (fromModel["comments"], 1);
   const auto *comments = best (r, "comments");
   ASSERT_NE (comments, nullptr);
   EXPECT_EQ (comments->page, 12) << "the page where the quote really is";
   // Rules and model agreeing: surer than either.
   const auto *on = best (r, "beamOn");
   ASSERT_NE (on, nullptr);
   EXPECT_GT (on->confidence, 0.9);
   // The grammar asks for the quote first, then the page, then the value.
   EXPECT_LT (lastGrammar.find ("quote"), lastGrammar.find ("value"));
   EXPECT_NE (lastGrammar.find ("root ::="), std::string::npos);
}

TEST (ManualAssistant, StoppingAndTheWorstAnswers)
{
   const auto manual = fagorManual ();
   int seen = 0;
   ManualAssistant::Options options;
   options.progress = [&] (int done, int, const std::string &) { return done < 2 && ++seen > 0; };
   const auto stopped = ManualAssistant::read (manual, [] (const std::string &, const std::string &, const std::string &) { return std::string ("{}"); }, options);
   EXPECT_TRUE (stopped.stopped);
   EXPECT_LE (stopped.questionsAsked, 2);
   // Garbage, half objects, huge strings: never a finding, never a crash.
   for (const std::string &junk : {std::string ("not json"), std::string ("{\"quote\": \"G04 K50"), std::string (5000, '{'), std::string ("{\"value\": 7}"),
                                   std::string ("{\"quote\": \"G04 K50 ; Dwell of 50 hundredths\", \"page\": \"x\", \"value\": \"G04 K{cs}\"}")}) {
      const auto r = ManualAssistant::read (manual, [&] (const std::string &, const std::string &, const std::string &) { return junk; });
      for (const auto &e : r.evidence) {
         if (e.fromModel) {
            EXPECT_EQ (e.field, "dwell") << junk.substr (0, 40);
            EXPECT_EQ (e.value, "G04 K{cs}");
         }
      }
   }
   // A manual with nothing in it.
   const auto empty = ManualAssistant::read ({{1, "Safety instructions. Keep hands away from the moving parts."}});
   EXPECT_TRUE (empty.evidence.empty ());
   EXPECT_EQ (empty.base, "iso");
   EXPECT_EQ (empty.notFound.size (), ManualAssistant::questions ().size ());
}

TEST (ManualAssistant, QuotesAndPassages)
{
   const auto manual = fagorManual ();
   EXPECT_EQ (ManualAssistant::findQuote (manual, "should begin with the character \";\""), 38);
   EXPECT_EQ (ManualAssistant::findQuote (manual, "SHOULD   BEGIN with the\ncharacter \";\""), 38) << "spaces and case aside";
   EXPECT_EQ (ManualAssistant::findQuote (manual, "should begin with the character “;”"), 38) << "typographic quotes";
   EXPECT_EQ (ManualAssistant::findQuote (manual, "should begin with a hash sign"), 0);
   EXPECT_EQ (ManualAssistant::findQuote (manual, "abc"), 0) << "too short to prove anything";
   const auto found = ManualAssistant::passages (manual, {"dwell", "g04"}, 2, 400);
   ASSERT_FALSE (found.empty ());
   EXPECT_EQ (found.front ().page, 112);
   EXPECT_TRUE (ManualAssistant::plausible ("dwell", "G04 K{cs}"));
   EXPECT_TRUE (ManualAssistant::plausible ("dwell", "G4 P{ms}"));
   EXPECT_FALSE (ManualAssistant::plausible ("dwell", "G04 K50"));
   EXPECT_FALSE (ManualAssistant::plausible ("dwell", "G05 K{cs}"));
   EXPECT_TRUE (ManualAssistant::plausible ("beamOn", "M07"));
   EXPECT_FALSE (ManualAssistant::plausible ("beamOn", "switch it on"));
   EXPECT_TRUE (ManualAssistant::plausible ("comments", ";"));
   EXPECT_FALSE (ManualAssistant::plausible ("comments", "#"));
}

TEST (ManualAssistant, AppliedOnAFagorItWritesFagor)
{
   const auto r = ManualAssistant::read (fagorManual ());
   PostProcessor p = ManualAssistant::apply (PostProcessor::byId ("iso"), r.evidence);
   EXPECT_EQ (p.commentOpen, ";");
   EXPECT_EQ (p.dwell, "G04 K{cs}");
   EXPECT_TRUE (p.lineNumbers);
   EXPECT_EQ (p.lineWrap, 9999);
   EXPECT_NE (std::find (p.setup.begin (), p.setup.end (), "G71"), p.setup.end ());
   EXPECT_EQ (std::find (p.setup.begin (), p.setup.end (), "G21"), p.setup.end ());
   CutParams params;
   params.pierceSeconds = 0.5;
   const auto plans = job (params);
   const std::string text = p.write (plans, params, 300.0, "T");
   EXPECT_NE (text.find ("G04 K50"), std::string::npos);
   EXPECT_NE (text.find ("; "), std::string::npos);
   EXPECT_TRUE (p.check (plans, params, 300.0).ok);
}
