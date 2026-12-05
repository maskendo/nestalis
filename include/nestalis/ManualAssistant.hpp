#pragma once
#include "nestalis/Config.hpp"
#include "nestalis/PostProcessor.hpp"

#include <functional>
#include <string>
#include <vector>

namespace nestalis
{
/// A page of a manual: its number (from 1, as a PDF reader shows it) and its text.
struct NESTALIS_API ManualPage {
   int number {0};
   std::string text;
};

/**
 * @brief Reads the manual of a CNC control and proposes its postprocessor.
 *
 * Two readers work together. Rules, always: patterns that manuals write the same way in English,
 * Spanish, German, French and Chinese ("G04 K50 ; dwell of 50 hundredths", "M07 Cutting device
 * on", "the comment begins with ;", the name of the control). And, if the caller gives one, a
 * language model: one short question per setting, asked on the few passages of the manual that
 * speak of it, whose answer must be a JSON object {"value", "page", "quote"} (a grammar keeps it
 * so). An answer counts only if its quote is in the manual word for word and its value has the
 * form the setting needs: the model may only point at what the manual says, never make it up.
 *
 * Every finding (Evidence) carries its page and quote, for the user to check before accepting it;
 * apply () turns the accepted ones into a postprocessor, and PostProcessor::check () proves it.
 */
struct NESTALIS_API ManualAssistant {
   /// One thing the manual says about how the control wants its programs.
   struct Evidence {
      std::string field; ///< see questions (): "comments", "dwell", "beamOn"…
      std::string value; ///< as it goes into the postprocessor: ";", "G04 K{cs}", "M07"…
      int page {0};
      std::string quote; ///< words of the manual, as written there
      double confidence {0.0}; ///< 0 to 1
      bool fromModel {false}; ///< found by the language model (else by the rules)
   };

   /// A setting the manual may tell, and how to ask for it.
   struct Question {
      std::string field;
      std::string label; ///< in English, for the interface to translate
      std::vector<std::string> keywords; ///< words that passages about it contain (several languages)
      std::string ask; ///< the question for the model, with the form of the answer
      std::vector<std::string> choices; ///< the only values allowed (empty: a code or template)
   };
   static const std::vector<Question> &questions ();

   /// A language model as the caller provides it: system message, user message and a GBNF
   /// grammar in; its answer out (empty: none, or stopped).
   using Model = std::function<std::string (const std::string &system, const std::string &user, const std::string &grammar)>;

   struct Options {
      int passagesPerQuestion {4};
      int passageChars {900};
      /// Called before each question (done, total, field); false stops the reading.
      std::function<bool (int, int, const std::string &)> progress;
   };

   struct Result {
      std::vector<Evidence> evidence; ///< for each field, the best first
      std::string control; ///< the control the manual is about, if it says ("Fagor 8055")
      std::string base; ///< id of the built-in postprocessor closest to it ("fagor-8055"), or "iso"
      std::vector<std::string> notFound; ///< fields neither the rules nor the model found
      int questionsAsked {0};
      int answersRejected {0}; ///< model answers whose quote was not in the manual, or of the wrong form
      bool stopped {false};
   };

   /// Reads the manual: the rules always; with a model, one question per setting.
   static Result read (const std::vector<ManualPage> &pages, const Model &model, const Options &options);
   static Result read (const std::vector<ManualPage> &pages, const Model &model = nullptr);

   /// The best evidence of each field, applied on @p base (a built-in or one's own).
   static PostProcessor apply (PostProcessor base, const std::vector<Evidence> &accepted);

   /// Passages of the manual about these words, best first.
   struct Passage {
      int page {0};
      std::string text;
      double score {0.0};
   };
   static std::vector<Passage> passages (const std::vector<ManualPage> &pages, const std::vector<std::string> &keywords, int count, int chars);

   /// The page (from 1) where the quote is, word for word but for spaces, case and hyphenation;
   /// 0 if it is nowhere. The page given is looked at first.
   static int findQuote (const std::vector<ManualPage> &pages, const std::string &quote, int page = 0);

   /// The grammar (GBNF) of the answer to a question: {"value": …, "page": n, "quote": "…"}.
   static std::string grammar (const Question &q);
   /// The messages for the model.
   static std::string systemPrompt ();
   static std::string userPrompt (const Question &q, const std::vector<Passage> &passages);
   /// Whether a value has the form its field needs ("M07" for a code, "G04 K{cs}" for a dwell…).
   static bool plausible (const std::string &field, const std::string &value);
};
} // namespace nestalis
