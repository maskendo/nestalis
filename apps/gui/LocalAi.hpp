#pragma once
#include <QString>

#include <atomic>
#include <memory>
#include <string>

/**
 * @brief A language model that answers the questions of the manual reader
 *        (nestalis::ManualAssistant::Model): one on this computer (llama.cpp, CPU), or a local
 *        server that speaks the OpenAI API (Ollama, LM Studio, llama-server).
 *
 * Answers are forced into the grammar of each question (GBNF on llama.cpp; a JSON schema on a
 * server), with no randomness: the same manual gives the same answers.
 */
class LanguageModel
{
public:
   virtual ~LanguageModel () = default;
   /// The answer; empty on failure or when @p stop becomes true. @p error says why.
   virtual std::string complete (const std::string &system, const std::string &user, const std::string &grammar, std::atomic<bool> *stop,
                                 QString *error)
         = 0;
   virtual QString describe () const = 0;
   /// Tokens read and written per second in the last answer (0 if unknown).
   double readSpeed {0.0}, writeSpeed {0.0};
};

/// A GGUF model on this computer, run by llama.cpp on the processor.
class LocalModel : public LanguageModel
{
public:
   LocalModel ();
   ~LocalModel () override;

   /// Whether this build carries llama.cpp.
   static bool built ();
   /// Whether the processor can run it (x86-64 needs AVX2 and FMA); @p why if not.
   static bool processorFits (QString *why);
   /// llama.cpp's version, for About and reports.
   static QString engineVersion ();

   bool load (const QString &path, QString *error, int context = 4096);
   bool loaded () const;
   std::string complete (const std::string &system, const std::string &user, const std::string &grammar, std::atomic<bool> *stop,
                         QString *error) override;
   QString describe () const override;
   /// What the file says it is ("qwen35 4B Q4_K - Medium") and its parameters.
   QString modelDescription () const;
   /// The prompt as the model's chat template writes it (for tests).
   std::string formatted (const std::string &system, const std::string &user) const;

private:
   struct Impl;
   std::unique_ptr<Impl> d_;
};

/// A local server with the OpenAI API: Ollama (http://localhost:11434), LM Studio
/// (http://localhost:1234), llama-server (http://localhost:8080).
class ServerModel : public LanguageModel
{
public:
   ServerModel (const QString &url, const QString &model);
   std::string complete (const std::string &system, const std::string &user, const std::string &grammar, std::atomic<bool> *stop,
                         QString *error) override;
   QString describe () const override;
   /// The models the server offers (empty, and why, if it does not answer).
   static QStringList models (const QString &url, QString *error);

private:
   QString url_, model_;
};
