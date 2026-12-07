#include "LocalAi.hpp"
#include "I18n.hpp"

#include <QElapsedTimer>
#include <QEventLoop>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkProxy>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QTimer>

#include <algorithm>
#include <mutex>
#include <thread>
#include <vector>

#ifdef NESTALIS_AI
#include "llama.h"
#endif
#if defined(_MSC_VER) && (defined(_M_X64) || defined(_M_IX86))
#include <intrin.h>
#endif

namespace
{
QString T (const char *text)
{
   return I18n::text (text);
}

#ifdef NESTALIS_AI
/// What llama.cpp says when something goes wrong (it writes to a log, not to the caller).
std::mutex logMutex;
std::string lastLog;

void initBackend ()
{
   static std::once_flag once;
   std::call_once (once, [] {
      llama_log_set (
            [] (enum ggml_log_level level, const char *text, void *) {
               if (level >= GGML_LOG_LEVEL_ERROR && text) {
                  std::lock_guard<std::mutex> lock (logMutex);
                  lastLog += text;
                  if (lastLog.size () > 4000) {
                     lastLog.erase (0, lastLog.size () - 4000);
                  }
               }
            },
            nullptr);
      llama_backend_init ();
   });
}

QString takeLog ()
{
   std::lock_guard<std::mutex> lock (logMutex);
   const QString s = QString::fromStdString (lastLog).trimmed ();
   lastLog.clear ();
   return s;
}
#endif
} // namespace

// ================================================================================== local

struct LocalModel::Impl {
#ifdef NESTALIS_AI
   llama_model *model {nullptr};
   llama_context *ctx {nullptr};
   const llama_vocab *vocab {nullptr};
   std::string chatTemplate;
#endif
   QString path;
   QString description;
};

LocalModel::LocalModel () : d_ (std::make_unique<Impl> ()) {}

LocalModel::~LocalModel ()
{
#ifdef NESTALIS_AI
   if (d_->ctx) {
      llama_free (d_->ctx);
   }
   if (d_->model) {
      llama_model_free (d_->model);
   }
#endif
}

bool LocalModel::built ()
{
#ifdef NESTALIS_AI
   return true;
#else
   return false;
#endif
}

bool LocalModel::processorFits (QString *why)
{
#if defined(NESTALIS_AI) && (defined(__x86_64__) || defined(_M_X64))
   // llama.cpp is built here for x86-64 with AVX2 and FMA (2013 on): an older processor would stop
   // the program at the first instruction it does not know.
#if defined(_MSC_VER)
   int r[4] = {0};
   __cpuid (r, 1);
   const bool fma = (r[2] & (1 << 12)) != 0, osxsave = (r[2] & (1 << 27)) != 0;
   __cpuidex (r, 7, 0);
   const bool avx2 = (r[1] & (1 << 5)) != 0;
   const bool saved = osxsave && (_xgetbv (0) & 6) == 6; // the system keeps the AVX registers
   const bool fits = fma && avx2 && saved;
#else
   __builtin_cpu_init ();
   const bool fits = __builtin_cpu_supports ("avx2") && __builtin_cpu_supports ("fma");
#endif
   if (!fits) {
      if (why) {
         *why = T ("This processor is too old for the local AI (it needs AVX2, from about 2013 on). A server such as Ollama on another "
                   "computer can be used instead.");
      }
      return false;
   }
   return true;
#else
   if (!built () && why) {
      *why = T ("This build of Nestalis has no local AI. A server such as Ollama or LM Studio can be used instead.");
   }
   return built ();
#endif
}

QString LocalModel::engineVersion ()
{
#ifdef NESTALIS_AI
   return QStringLiteral ("llama.cpp %1").arg (QString::fromLatin1 (llama_version ()));
#else
   return QString ();
#endif
}

bool LocalModel::load (const QString &path, QString *error, int context)
{
#ifdef NESTALIS_AI
   initBackend ();
   takeLog ();
   QString why;
   if (!processorFits (&why)) {
      if (error) {
         *error = why;
      }
      return false;
   }
   if (d_->ctx) {
      llama_free (d_->ctx);
      d_->ctx = nullptr;
   }
   if (d_->model) {
      llama_model_free (d_->model);
      d_->model = nullptr;
   }
   llama_model_params mp = llama_model_default_params ();
   mp.n_gpu_layers = 0; // the processor: it works on every computer
   d_->model = llama_model_load_from_file (QFileInfo (path).absoluteFilePath ().toUtf8 ().constData (), mp);
   if (!d_->model) {
      if (error) {
         const QString log = takeLog ();
         *error = T ("The model could not be loaded: the file is damaged, incomplete, or of a kind this version does not know.")
                  + (log.isEmpty () ? QString () : QStringLiteral ("\n\n") + log.left (600));
      }
      return false;
   }
   d_->vocab = llama_model_get_vocab (d_->model);
   llama_context_params cp = llama_context_default_params ();
   cp.n_ctx = static_cast<uint32_t> (std::max (2048, context));
   cp.n_batch = 512;
   cp.n_ubatch = 512;
   const int cores = static_cast<int> (std::max (1u, std::thread::hardware_concurrency ()));
   cp.n_threads = std::max (1, cores >= 4 ? cores / 2 : cores);
   cp.n_threads_batch = std::min (16, cores);
   d_->ctx = llama_init_from_model (d_->model, cp);
   if (!d_->ctx) {
      if (error) {
         *error = T ("There is not enough memory for the model. Close other programs, or choose a smaller model.");
      }
      llama_model_free (d_->model);
      d_->model = nullptr;
      return false;
   }
   const char *tmpl = llama_model_chat_template (d_->model, nullptr);
   d_->chatTemplate = tmpl ? tmpl : "";
   d_->path = path;
   char desc[256] = {0};
   llama_model_desc (d_->model, desc, sizeof desc);
   d_->description = QString::fromUtf8 (desc) + QStringLiteral (" · %1 M").arg (llama_model_n_params (d_->model) / 1000000);
   return true;
#else
   Q_UNUSED (path);
   Q_UNUSED (context);
   if (error) {
      *error = T ("This build of Nestalis has no local AI. A server such as Ollama or LM Studio can be used instead.");
   }
   return false;
#endif
}

bool LocalModel::loaded () const
{
#ifdef NESTALIS_AI
   return d_->ctx != nullptr;
#else
   return false;
#endif
}

QString LocalModel::describe () const
{
   return QFileInfo (d_->path).completeBaseName ();
}

QString LocalModel::modelDescription () const
{
   return d_->description;
}

std::string LocalModel::formatted (const std::string &system, const std::string &user) const
{
#ifdef NESTALIS_AI
   if (d_->model) {
      const llama_chat_message messages[] = {{"system", system.c_str ()}, {"user", user.c_str ()}};
      std::vector<char> buf (system.size () + user.size () + 4096);
      const char *tmpl = d_->chatTemplate.empty () ? nullptr : d_->chatTemplate.c_str ();
      int n = llama_chat_apply_template (tmpl, messages, 2, true, buf.data (), static_cast<int32_t> (buf.size ()));
      if (n > static_cast<int> (buf.size ())) {
         buf.resize (static_cast<size_t> (n) + 1);
         n = llama_chat_apply_template (tmpl, messages, 2, true, buf.data (), static_cast<int32_t> (buf.size ()));
      }
      if (n > 0) {
         return std::string (buf.data (), static_cast<size_t> (n));
      }
   }
#endif
   // A template this version does not know: ChatML, which most small models read.
   return "<|im_start|>system\n" + system + "<|im_end|>\n<|im_start|>user\n" + user + "<|im_end|>\n<|im_start|>assistant\n";
}

std::string LocalModel::complete (const std::string &system, const std::string &user, const std::string &grammar, std::atomic<bool> *stop,
                                  QString *error)
{
#ifdef NESTALIS_AI
   readSpeed = writeSpeed = 0.0;
   if (!d_->ctx) {
      if (error) {
         *error = T ("No model is loaded.");
      }
      return std::string ();
   }
   takeLog ();
   llama_memory_clear (llama_get_memory (d_->ctx), true);
   llama_set_abort_callback (
         d_->ctx, [] (void *data) { return data && static_cast<std::atomic<bool> *> (data)->load (); }, stop);
   const std::string prompt = formatted (system, user);
   const int needed = -llama_tokenize (d_->vocab, prompt.c_str (), static_cast<int32_t> (prompt.size ()), nullptr, 0, true, true);
   std::vector<llama_token> tokens (static_cast<size_t> (std::max (0, needed)));
   if (needed <= 0
       || llama_tokenize (d_->vocab, prompt.c_str (), static_cast<int32_t> (prompt.size ()), tokens.data (), static_cast<int32_t> (tokens.size ()), true, true) < 0) {
      if (error) {
         *error = T ("The question could not be prepared for the model.");
      }
      return std::string ();
   }
   const int maxAnswer = 1024; // a quote of 200 characters, even one byte at a time, and the rest
   if (static_cast<int> (tokens.size ()) + maxAnswer > static_cast<int> (llama_n_ctx (d_->ctx))) {
      if (error) {
         *error = T ("The passages of the manual are too long for the model's memory.");
      }
      return std::string ();
   }
   llama_sampler *sampler = llama_sampler_chain_init (llama_sampler_chain_default_params ());
   llama_sampler *rules = grammar.empty () ? nullptr : llama_sampler_init_grammar (d_->vocab, grammar.c_str (), "root");
   if (!grammar.empty () && !rules) {
      llama_sampler_free (sampler);
      if (error) {
         *error = T ("The answer's grammar was refused by the model.") + QStringLiteral ("\n") + takeLog ().left (400);
      }
      return std::string ();
   }
   if (rules) {
      llama_sampler_chain_add (sampler, rules);
   }
   llama_sampler_chain_add (sampler, llama_sampler_init_greedy ()); // no randomness: the same manual, the same answers
   llama_batch_ext *batch = llama_batch_ext_init (d_->ctx);
   std::string out;
   QElapsedTimer clock;
   clock.start ();
   bool ok = true;
   // The question, in batches.
   llama_pos pos = 0;
   for (size_t at = 0; at < tokens.size () && ok;) {
      llama_batch_ext_clear (batch);
      int added = 0;
      for (; at < tokens.size (); ++at) {
         const int32_t idx = llama_batch_ext_add_token (batch, 0, tokens[at]);
         if (idx < 0) {
            break; // full
         }
         llama_batch_ext_set_pos (batch, idx, &pos);
         ++pos;
         ++added;
      }
      if (added == 0) {
         ok = false;
         break;
      }
      llama_batch_ext_set_output_logits (batch, added - 1, at >= tokens.size ());
      if (llama_process (d_->ctx, LLAMA_PROCESS_TYPE_DECODE, batch) != 0 || (stop && *stop)) {
         ok = false;
      }
   }
   const double readSeconds = clock.elapsed () / 1000.0;
   readSpeed = readSeconds > 0 ? tokens.size () / readSeconds : 0.0;
   clock.restart ();
   int written = 0;
   while (ok && written < maxAnswer && !(stop && *stop)) {
      const llama_token t = llama_sampler_sample (sampler, d_->ctx, -1);
      if (llama_vocab_is_eog (d_->vocab, t)) {
         break;
      }
      char piece[256];
      const int n = llama_token_to_piece (d_->vocab, t, piece, sizeof piece, 0, false);
      if (n > 0) {
         out.append (piece, static_cast<size_t> (n));
      }
      ++written;
      // The grammar ends with the closing brace: nothing more to say.
      if (!out.empty () && out.back () == '}' && out.find ('{') != std::string::npos) {
         int depth = 0;
         bool inString = false, escaped = false;
         for (char c : out) {
            if (escaped) {
               escaped = false;
            } else if (c == '\\') {
               escaped = inString;
            } else if (c == '"') {
               inString = !inString;
            } else if (!inString && c == '{') {
               ++depth;
            } else if (!inString && c == '}') {
               --depth;
            }
         }
         if (depth == 0) {
            break;
         }
      }
      llama_batch_ext_clear (batch);
      const int32_t idx = llama_batch_ext_add_token (batch, 0, t);
      llama_batch_ext_set_pos (batch, idx, &pos);
      ++pos;
      llama_batch_ext_set_output_logits (batch, idx, true);
      if (llama_process (d_->ctx, LLAMA_PROCESS_TYPE_DECODE, batch) != 0) {
         ok = false;
      }
   }
   const double writeSeconds = clock.elapsed () / 1000.0;
   writeSpeed = writeSeconds > 0 ? written / writeSeconds : 0.0;
   llama_batch_ext_free (batch);
   llama_sampler_free (sampler);
   llama_set_abort_callback (d_->ctx, nullptr, nullptr);
   if (stop && *stop) {
      return std::string ();
   }
   if (!ok && error) {
      *error = T ("The model stopped with an error.") + QStringLiteral ("\n") + takeLog ().left (400);
   }
   return out;
#else
   Q_UNUSED (system);
   Q_UNUSED (user);
   Q_UNUSED (grammar);
   Q_UNUSED (stop);
   if (error) {
      *error = T ("This build of Nestalis has no local AI. A server such as Ollama or LM Studio can be used instead.");
   }
   return std::string ();
#endif
}

// ================================================================================== server

ServerModel::ServerModel (const QString &url, const QString &model) : url_ (url.trimmed ()), model_ (model.trimmed ())
{
   // "localhost:11434", as people write it, is http://localhost:11434.
   if (!url_.isEmpty () && !url_.contains (QLatin1String ("://"))) {
      url_.prepend (QStringLiteral ("http://"));
   }
   while (url_.endsWith (QLatin1Char ('/'))) {
      url_.chop (1);
   }
   if (url_.endsWith (QLatin1String ("/v1"))) {
      url_.chop (3);
   }
}

QString ServerModel::describe () const
{
   return model_ + QStringLiteral (" · ") + url_;
}

namespace
{
/// A request to the server, waited for here (this runs on the reader's thread), stoppable.
QByteArray ask (const QNetworkRequest &request, const QByteArray *body, std::atomic<bool> *stop, int timeoutMs, QString *error)
{
   QNetworkAccessManager net;
   net.setProxy (QNetworkProxy::NoProxy); // a server of one's own: this computer or the local network
   QNetworkReply *reply = body ? net.post (request, *body) : net.get (request);
   QEventLoop loop;
   QTimer tick;
   QElapsedTimer clock;
   clock.start ();
   QObject::connect (reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
   QObject::connect (&tick, &QTimer::timeout, &loop, [&] {
      if ((stop && *stop) || clock.elapsed () > timeoutMs) {
         reply->abort ();
      }
   });
   tick.start (100);
   loop.exec ();
   QByteArray data;
   if (reply->error () != QNetworkReply::NoError) {
      if (error && !(stop && *stop)) {
         *error = clock.elapsed () > timeoutMs ? T ("The server took too long to answer.") : reply->errorString ();
      }
   } else {
      data = reply->readAll ();
   }
   reply->deleteLater ();
   return data;
}
} // namespace

std::string ServerModel::complete (const std::string &system, const std::string &user, const std::string &grammar, std::atomic<bool> *stop,
                                   QString *error)
{
   readSpeed = writeSpeed = 0.0;
   QNetworkRequest request (QUrl (url_ + QStringLiteral ("/v1/chat/completions")));
   request.setHeader (QNetworkRequest::ContentTypeHeader, QStringLiteral ("application/json"));
   // The same answer as with a local model: llama-server reads the grammar; Ollama and LM Studio a JSON schema.
   const QJsonObject schema {
      {QStringLiteral ("type"), QStringLiteral ("object")},
      {QStringLiteral ("properties"),
       QJsonObject {{QStringLiteral ("quote"), QJsonObject {{QStringLiteral ("type"), QStringLiteral ("string")}}},
                    {QStringLiteral ("page"), QJsonObject {{QStringLiteral ("type"), QStringLiteral ("integer")}}},
                    {QStringLiteral ("value"), QJsonObject {{QStringLiteral ("type"), QJsonArray {QStringLiteral ("string"), QStringLiteral ("null")}}}}}},
      {QStringLiteral ("required"), QJsonArray {QStringLiteral ("quote"), QStringLiteral ("page"), QStringLiteral ("value")}},
   };
   const QJsonObject body {
      {QStringLiteral ("model"), model_},
      {QStringLiteral ("messages"),
       QJsonArray {QJsonObject {{QStringLiteral ("role"), QStringLiteral ("system")}, {QStringLiteral ("content"), QString::fromStdString (system)}},
                   QJsonObject {{QStringLiteral ("role"), QStringLiteral ("user")}, {QStringLiteral ("content"), QString::fromStdString (user)}}}},
      {QStringLiteral ("temperature"), 0},
      {QStringLiteral ("seed"), 1},
      {QStringLiteral ("max_tokens"), 400},
      {QStringLiteral ("stream"), false},
      {QStringLiteral ("grammar"), QString::fromStdString (grammar)},
      {QStringLiteral ("response_format"),
       QJsonObject {{QStringLiteral ("type"), QStringLiteral ("json_schema")},
                    {QStringLiteral ("json_schema"), QJsonObject {{QStringLiteral ("name"), QStringLiteral ("answer")}, {QStringLiteral ("schema"), schema}}}}},
   };
   const QByteArray payload = QJsonDocument (body).toJson (QJsonDocument::Compact);
   QElapsedTimer clock;
   clock.start ();
   const QByteArray reply = ask (request, &payload, stop, 300000, error);
   if (reply.isEmpty ()) {
      return std::string ();
   }
   const QJsonObject o = QJsonDocument::fromJson (reply).object ();
   const QJsonArray choices = o.value (QStringLiteral ("choices")).toArray ();
   if (choices.isEmpty ()) {
      if (error) {
         *error = T ("The server gave no answer: %1").arg (QString::fromUtf8 (reply.left (300)));
      }
      return std::string ();
   }
   const QJsonObject usage = o.value (QStringLiteral ("usage")).toObject ();
   const double seconds = clock.elapsed () / 1000.0;
   if (seconds > 0) {
      writeSpeed = usage.value (QStringLiteral ("completion_tokens")).toDouble () / seconds;
      readSpeed = usage.value (QStringLiteral ("prompt_tokens")).toDouble () / seconds;
   }
   return choices.first ().toObject ().value (QStringLiteral ("message")).toObject ().value (QStringLiteral ("content")).toString ().toStdString ();
}

QStringList ServerModel::models (const QString &url, QString *error)
{
   ServerModel s (url, QString ());
   QNetworkRequest request (QUrl (s.url_ + QStringLiteral ("/v1/models")));
   const QByteArray reply = ask (request, nullptr, nullptr, 8000, error);
   QStringList out;
   for (const QJsonValue &v : QJsonDocument::fromJson (reply).object ().value (QStringLiteral ("data")).toArray ()) {
      const QString id = v.toObject ().value (QStringLiteral ("id")).toString ();
      if (!id.isEmpty ()) {
         out << id;
      }
   }
   if (out.isEmpty () && error && error->isEmpty ()) {
      *error = T ("The server answered, but offers no models.");
   }
   return out;
}
