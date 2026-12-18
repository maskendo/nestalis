#include "AiModels.hpp"
#include "FileDialogs.hpp"
#include "HelpDialog.hpp"
#include "I18n.hpp"
#include "LocalAi.hpp"
#include "Theme.hpp"

#include <QComboBox>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFrame>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QMetaObject>
#include <QHostAddress>
#include <QNetworkAccessManager>
#include <QNetworkProxy>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPointer>
#include <QProgressBar>
#include <QPushButton>
#include <QScrollArea>
#include <QSettings>
#include <QStandardPaths>
#include <QStorageInfo>
#include <QUrl>
#include <QVBoxLayout>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <winhttp.h>
#else
#include <QtNetwork/qtnetwork-config.h>
#if QT_CONFIG(ssl)
#include <QSslSocket>
#endif
#include <unistd.h>
#endif

namespace
{
QString T (const char *text)
{
   return I18n::text (text);
}

const char *kKind = "ai/kind";
const char *kModel = "ai/model";
const char *kUrl = "ai/url";
const char *kServerModel = "ai/serverModel";
const char *kOwn = "ai/own";

QString gb (double g)
{
   return T ("%1 GB").arg (QLocale ().toString (g, 'f', 1));
}
} // namespace

// ================================================================================== the list

namespace AiModels
{
const std::vector<Model> &catalog ()
{
   static const std::vector<Model> list = [] {
      std::vector<Model> out;
      QFile f (QStringLiteral (":/ai/models.json"));
      if (!f.open (QIODevice::ReadOnly)) {
         return out;
      }
      for (const QJsonValue &v : QJsonDocument::fromJson (f.readAll ()).object ().value (QStringLiteral ("models")).toArray ()) {
         const QJsonObject o = v.toObject ();
         Model m;
         m.id = o.value (QStringLiteral ("id")).toString ();
         m.name = o.value (QStringLiteral ("name")).toString ();
         m.maker = o.value (QStringLiteral ("maker")).toString ();
         m.licence = o.value (QStringLiteral ("licence")).toString ();
         m.file = o.value (QStringLiteral ("file")).toString ();
         m.url = o.value (QStringLiteral ("url")).toString ();
         m.page = o.value (QStringLiteral ("page")).toString ();
         m.about = o.value (QStringLiteral ("about")).toString ();
         m.sizeGB = o.value (QStringLiteral ("sizeGB")).toDouble ();
         m.ramGB = o.value (QStringLiteral ("ramGB")).toDouble ();
         m.recommended = o.value (QStringLiteral ("recommended")).toBool ();
         if (!m.id.isEmpty () && !m.file.isEmpty () && !m.file.contains (QLatin1Char ('/')) && !m.file.contains (QLatin1Char ('\\'))) {
            out.push_back (m);
         }
      }
      return out;
   }();
   return list;
}

const Model *find (const QString &id)
{
   for (const Model &m : catalog ()) {
      if (m.id == id) {
         return &m;
      }
   }
   return nullptr;
}

QString folder ()
{
   const QString dir = QDir (QStandardPaths::writableLocation (QStandardPaths::AppDataLocation)).filePath (QStringLiteral ("models"));
   QDir ().mkpath (dir);
   return dir;
}

QString fileOf (const Model &m)
{
   return QDir (folder ()).filePath (m.file);
}

bool installed (const Model &m)
{
   const QFileInfo info (fileOf (m));
   return info.isFile () && info.size () > 1024 * 1024;
}

QStringList ownFiles ()
{
   QStringList out;
   const QDir dir (folder ());
   for (const QString &name : dir.entryList ({QStringLiteral ("*.gguf")}, QDir::Files, QDir::Name)) {
      if (std::none_of (catalog ().begin (), catalog ().end (), [&] (const Model &m) { return m.file == name; })) {
         out << dir.filePath (name);
      }
   }
   for (const QString &path : QSettings ().value (QLatin1String (kOwn)).toStringList ()) {
      if (QFileInfo (path).isFile () && !out.contains (path)) {
         out << path;
      }
   }
   return out;
}

void addOwn (const QString &path)
{
   QStringList list = QSettings ().value (QLatin1String (kOwn)).toStringList ();
   const QString abs = QFileInfo (path).absoluteFilePath ();
   if (!list.contains (abs)) {
      list << abs;
   }
   QSettings ().setValue (QLatin1String (kOwn), list);
}

void removeOwn (const QString &path)
{
   QStringList list = QSettings ().value (QLatin1String (kOwn)).toStringList ();
   list.removeAll (path);
   QSettings ().setValue (QLatin1String (kOwn), list);
}

bool isGguf (const QString &path, QString *why)
{
   QFile f (path);
   if (!f.open (QIODevice::ReadOnly)) {
      if (why) {
         *why = T ("Could not open %1.").arg (QFileInfo (path).fileName ());
      }
      return false;
   }
   if (f.read (4) != QByteArrayLiteral ("GGUF")) {
      if (why) {
         *why = T ("%1 is not a GGUF model. Models for llama.cpp, Ollama and LM Studio are GGUF files (choose the Q4_K_M one).")
                      .arg (QFileInfo (path).fileName ());
      }
      return false;
   }
   return true;
}

qint64 memoryMB ()
{
#ifdef _WIN32
   MEMORYSTATUSEX m;
   m.dwLength = sizeof m;
   if (GlobalMemoryStatusEx (&m)) {
      return static_cast<qint64> (m.ullTotalPhys / (1024 * 1024));
   }
   return 0;
#else
   const long pages = sysconf (_SC_PHYS_PAGES), size = sysconf (_SC_PAGE_SIZE);
   return pages > 0 && size > 0 ? static_cast<qint64> (pages) * size / (1024 * 1024) : 0;
#endif
}

Choice saved ()
{
   QSettings s;
   Choice c;
   const QString kind = s.value (QLatin1String (kKind)).toString ();
   c.kind = kind == QLatin1String ("local") ? Choice::Local : kind == QLatin1String ("server") ? Choice::Server : Choice::Rules;
   c.model = s.value (QLatin1String (kModel)).toString ();
   c.url = s.value (QLatin1String (kUrl), QStringLiteral ("http://localhost:11434")).toString ();
   c.serverModel = s.value (QLatin1String (kServerModel)).toString ();
   return c;
}

void save (const Choice &c)
{
   QSettings s;
   s.setValue (QLatin1String (kKind), c.kind == Choice::Local ? QStringLiteral ("local") : c.kind == Choice::Server ? QStringLiteral ("server") : QStringLiteral ("rules"));
   s.setValue (QLatin1String (kModel), c.model);
   s.setValue (QLatin1String (kUrl), c.url);
   s.setValue (QLatin1String (kServerModel), c.serverModel);
}

QString describe (const Choice &c)
{
   switch (c.kind) {
   case Choice::Local: {
      for (const Model &m : catalog ()) {
         if (QFileInfo (fileOf (m)) == QFileInfo (c.model)) {
            return T ("%1, on this computer").arg (m.name);
         }
      }
      return T ("%1, on this computer").arg (QFileInfo (c.model).completeBaseName ());
   }
   case Choice::Server:
      return T ("%1, on the server %2").arg (c.serverModel, c.url);
   case Choice::Rules:
      break;
   }
   return T ("Rules only (no AI model)");
}

bool usable (const Choice &c, QString *why)
{
   switch (c.kind) {
   case Choice::Local:
      if (!LocalModel::processorFits (why)) {
         return false;
      }
      if (!QFileInfo (c.model).isFile ()) {
         if (why) {
            *why = T ("The model file is no longer there: %1").arg (c.model);
         }
         return false;
      }
      return isGguf (c.model, why);
   case Choice::Server:
      if (c.url.isEmpty () || c.serverModel.isEmpty ()) {
         if (why) {
            *why = T ("Choose the server and its model in AI models.");
         }
         return false;
      }
      return true;
   case Choice::Rules:
      break;
   }
   return true;
}

std::unique_ptr<LanguageModel> open (const Choice &c, QString *error)
{
   QString why;
   if (!usable (c, &why)) {
      if (error) {
         *error = why;
      }
      return nullptr;
   }
   if (c.kind == Choice::Server) {
      return std::make_unique<ServerModel> (c.url, c.serverModel);
   }
   if (c.kind == Choice::Local) {
      auto m = std::make_unique<LocalModel> ();
      if (!m->load (c.model, error)) {
         return nullptr;
      }
      return m;
   }
   return nullptr;
}
} // namespace AiModels

// ================================================================================== download

ModelDownload::ModelDownload (QObject *parent) : QObject (parent) {}

ModelDownload::~ModelDownload ()
{
#ifdef _WIN32
   stop_ = true;
   if (worker_.joinable ()) {
      worker_.join ();
   }
#else
   if (reply_) {
      reply_->disconnect (this);
      reply_->abort ();
      reply_->deleteLater ();
   }
   delete out_;
#endif
}

void ModelDownload::finish (bool ok, const QString &error)
{
   running_ = false;
   if (ok) {
      const QString part = file_ + QStringLiteral (".part");
      QString why;
      if (!AiModels::isGguf (part, &why)) {
         QFile::remove (part);
         emit finished (false, T ("What was downloaded is not a model (the address may have changed). See docs/AI.md to download it by hand."));
         return;
      }
      QFile::remove (file_);
      if (!QFile::rename (part, file_)) {
         emit finished (false, T ("Could not write %1.").arg (file_));
         return;
      }
   }
   emit finished (ok, error);
}

#ifdef _WIN32
namespace
{
QString winError (DWORD code)
{
   switch (code) {
   case ERROR_WINHTTP_NAME_NOT_RESOLVED:
   case ERROR_WINHTTP_CANNOT_CONNECT:
      return T ("Could not reach the server. Is this computer connected to the Internet?");
   case ERROR_WINHTTP_TIMEOUT:
      return T ("The server took too long to answer.");
   case ERROR_WINHTTP_SECURE_FAILURE:
      return T ("The secure connection to the server failed.");
   default:
      return T ("Download error %1.").arg (code);
   }
}
} // namespace
#endif

void ModelDownload::start (const QString &url, const QString &file)
{
   if (running_) {
      return;
   }
   url_ = url;
   file_ = file;
   running_ = true;
   const QString part = file_ + QStringLiteral (".part");
#ifdef _WIN32
   if (worker_.joinable ()) {
      worker_.join ();
   }
   stop_ = false;
   worker_ = std::thread ([this, url, part] {
      const std::wstring wurl = url.toStdWString ();
      URL_COMPONENTS parts {};
      parts.dwStructSize = sizeof parts;
      wchar_t host[256] = {0}, path[2048] = {0};
      parts.lpszHostName = host;
      parts.dwHostNameLength = 255;
      parts.lpszUrlPath = path;
      parts.dwUrlPathLength = 2047;
      auto fail = [this] (const QString &why) {
         QMetaObject::invokeMethod (this, [this, why] { finish (false, stop_ ? QString () : why); }, Qt::QueuedConnection);
      };
      if (!WinHttpCrackUrl (wurl.c_str (), 0, 0, &parts)) {
         fail (T ("The address is not valid: %1").arg (url));
         return;
      }
      HINTERNET session = WinHttpOpen (L"Nestalis", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
      if (!session) {
         fail (winError (GetLastError ()));
         return;
      }
      // Windows 8.1 on: the system's proxy settings too.
      DWORD automatic = 4; // WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY
      WinHttpSetOption (session, WINHTTP_OPTION_PROXY, &automatic, sizeof automatic);
      WinHttpSetTimeouts (session, 15000, 15000, 30000, 15000); // a stalled read gives up soon (and Stop with it)
      HINTERNET connect = WinHttpConnect (session, host, parts.nPort, 0);
      HINTERNET request = connect ? WinHttpOpenRequest (connect, L"GET", path, nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                                                        parts.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0)
                                  : nullptr;
      auto close = [&] {
         if (request) {
            WinHttpCloseHandle (request);
         }
         if (connect) {
            WinHttpCloseHandle (connect);
         }
         WinHttpCloseHandle (session);
      };
      if (!request) {
         const DWORD e = GetLastError ();
         close ();
         fail (winError (e));
         return;
      }
      QFile out (part);
      qint64 have = QFileInfo (part).isFile () ? QFileInfo (part).size () : 0;
      std::wstring range;
      if (have > 0) {
         range = L"Range: bytes=" + std::to_wstring (have) + L"-";
      }
      if (!WinHttpSendRequest (request, range.empty () ? WINHTTP_NO_ADDITIONAL_HEADERS : range.c_str (), range.empty () ? 0 : static_cast<DWORD> (-1),
                               WINHTTP_NO_REQUEST_DATA, 0, 0, 0)
          || !WinHttpReceiveResponse (request, nullptr)) {
         const DWORD e = GetLastError ();
         close ();
         fail (winError (e));
         return;
      }
      DWORD status = 0, size = sizeof status;
      WinHttpQueryHeaders (request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &status, &size, WINHTTP_NO_HEADER_INDEX);
      if (status == 416 && have > 0) {
         close (); // already complete
         QMetaObject::invokeMethod (this, [this] { finish (true, QString ()); }, Qt::QueuedConnection);
         return;
      }
      if (status != 200 && status != 206) {
         close ();
         fail (T ("The server answered %1.").arg (status));
         return;
      }
      if (status == 200) {
         have = 0; // the server starts again from the beginning
      }
      wchar_t lengthText[32] = {0};
      DWORD lengthSize = sizeof lengthText;
      qint64 total = 0;
      if (WinHttpQueryHeaders (request, WINHTTP_QUERY_CONTENT_LENGTH, WINHTTP_HEADER_NAME_BY_INDEX, lengthText, &lengthSize, WINHTTP_NO_HEADER_INDEX)) {
         total = have + _wcstoi64 (lengthText, nullptr, 10);
      }
      if (!out.open (have > 0 ? QIODevice::Append : QIODevice::WriteOnly | QIODevice::Truncate)) {
         close ();
         fail (T ("Could not write %1.").arg (part));
         return;
      }
      std::vector<char> buf (1 << 20);
      qint64 got = have;
      qint64 shown = -1;
      bool ok = true;
      QString why;
      while (!stop_) {
         DWORD read = 0;
         if (!WinHttpReadData (request, buf.data (), static_cast<DWORD> (buf.size ()), &read)) {
            ok = false;
            why = winError (GetLastError ());
            break;
         }
         if (read == 0) {
            break;
         }
         if (out.write (buf.data (), read) != static_cast<qint64> (read)) {
            ok = false;
            why = T ("Could not write %1 (is the disk full?).").arg (part);
            break;
         }
         got += read;
         if (got - shown > (4 << 20) || shown < 0) {
            shown = got;
            QMetaObject::invokeMethod (this, [this, got, total] { emit progress (got, total); }, Qt::QueuedConnection);
         }
      }
      out.close ();
      close ();
      if (stop_) {
         QMetaObject::invokeMethod (this, [this] { finish (false, QString ()); }, Qt::QueuedConnection);
         return;
      }
      if (ok && total > 0 && got < total) {
         ok = false;
         why = T ("The download was cut. Press Download again to take it up where it stopped.");
      }
      QMetaObject::invokeMethod (
            this, [this, ok, why, got, total] {
               emit progress (got, total);
               finish (ok, why);
            },
            Qt::QueuedConnection);
   });
#else
#if QT_CONFIG(ssl) // (in a web browser the browser itself does https)
   if (!QSslSocket::supportsSsl () && url.startsWith (QLatin1String ("https"), Qt::CaseInsensitive)) {
      running_ = false;
      QMetaObject::invokeMethod (
            this, [this] { emit finished (false, T ("This system has no OpenSSL, which secure downloads need. Install it (libssl), or download the model with a web browser and add it with «Add a model file…».")); },
            Qt::QueuedConnection);
      return;
   }
#endif
   if (!net_) {
      net_ = new QNetworkAccessManager (this);
   }
   // The system's proxy, as a web browser; none for this computer.
   const QString host = QUrl (url).host ();
   if (host == QLatin1String ("localhost") || QHostAddress (host).isLoopback ()) {
      net_->setProxy (QNetworkProxy::NoProxy);
   } else {
      QNetworkProxyFactory::setUseSystemConfiguration (true);
      net_->setProxy (QNetworkProxy (QNetworkProxy::DefaultProxy));
   }
   delete out_;
   out_ = new QFile (part);
   offset_ = QFileInfo (part).isFile () ? QFileInfo (part).size () : 0;
   QNetworkRequest request {QUrl (url)};
   request.setAttribute (QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
   request.setHeader (QNetworkRequest::UserAgentHeader, QStringLiteral ("Nestalis"));
   if (offset_ > 0) {
      request.setRawHeader ("Range", QByteArrayLiteral ("bytes=") + QByteArray::number (offset_) + '-');
   }
   reply_ = net_->get (request);
   bool *opened = new bool (false);
   connect (reply_, &QNetworkReply::readyRead, this, [this, opened] {
      if (!*opened) {
         const int status = reply_->attribute (QNetworkRequest::HttpStatusCodeAttribute).toInt ();
         if (status != 206) {
            offset_ = 0; // the whole file again
         }
         if (!out_->open (offset_ > 0 ? QIODevice::Append : QIODevice::WriteOnly | QIODevice::Truncate)) {
            reply_->abort ();
            return;
         }
         *opened = true;
      }
      const QByteArray data = reply_->readAll ();
      if (out_->write (data) != data.size ()) {
         reply_->setProperty ("diskFull", true);
         reply_->abort ();
      }
   });
   connect (reply_, &QNetworkReply::downloadProgress, this, [this] (qint64 received, qint64 total) {
      emit progress (offset_ + received, total > 0 ? offset_ + total : 0);
   });
   connect (reply_, &QNetworkReply::finished, this, [this, opened] {
      delete opened;
      QNetworkReply *r = reply_;
      reply_ = nullptr;
      r->deleteLater ();
      out_->close ();
      const int status = r->attribute (QNetworkRequest::HttpStatusCodeAttribute).toInt ();
      if (r->error () == QNetworkReply::OperationCanceledError && !r->property ("diskFull").toBool ()) {
         finish (false, QString ());
      } else if (status == 416 && offset_ > 0) {
         finish (true, QString ()); // already complete
      } else if (r->property ("diskFull").toBool ()) {
         finish (false, T ("Could not write %1 (is the disk full?).").arg (out_->fileName ()));
      } else if (r->error () != QNetworkReply::NoError) {
         finish (false, status >= 400 ? T ("The server answered %1.").arg (status)
                                      : r->errorString () + QStringLiteral ("\n") + T ("Press Download again to take it up where it stopped."));
      } else {
         finish (true, QString ());
      }
   });
#endif
}

void ModelDownload::cancel ()
{
#ifdef _WIN32
   stop_ = true;
#else
   if (reply_) {
      reply_->abort ();
   }
#endif
}

// ================================================================================== window

struct AiModelsDialog::Card {
   QString id;
   QFrame *frame {nullptr};
   QLabel *title {nullptr};
   QLabel *facts {nullptr};
   QLabel *about {nullptr};
   QLabel *state {nullptr};
   QProgressBar *bar {nullptr};
   QPushButton *get {nullptr};
   QPushButton *use {nullptr};
   QPushButton *remove {nullptr};
};

AiModelsDialog::AiModelsDialog (QWidget *parent) : QDialog (parent), choice_ (AiModels::saved ())
{
   setWindowTitle (T ("AI models"));
   resize (760, 720);
   auto *v = new QVBoxLayout (this);
   QString why;
   const bool fits = LocalModel::processorFits (&why);
   const qint64 ram = AiModels::memoryMB ();
   auto *intro = new QLabel (
         T ("A model is what reads the manual and points at the pages that matter. It runs on this computer: the manual never leaves it, "
            "and it works without Internet once downloaded. Every finding is checked against the manual before it is shown.")
         + QStringLiteral ("<br><br>")
         + (ram > 0 ? T ("This computer has %1 of memory.").arg (gb (ram / 1024.0)) + QLatin1Char (' ') : QString ())
         + (fits ? QString () : QStringLiteral ("<b>%1</b>").arg (why.toHtmlEscaped ())));
   intro->setWordWrap (true);
   v->addWidget (intro);
   current_ = new QLabel;
   current_->setObjectName (QStringLiteral ("aiCurrent"));
   v->addWidget (current_);

   auto *scroll = new QScrollArea;
   scroll->setWidgetResizable (true);
   auto *inside = new QWidget;
   cards_ = new QVBoxLayout (inside);
   for (const AiModels::Model &m : AiModels::catalog ()) {
      auto c = std::make_unique<Card> ();
      c->id = m.id;
      c->frame = new QFrame;
      c->frame->setFrameShape (QFrame::StyledPanel);
      c->frame->setObjectName (QStringLiteral ("model-") + m.id);
      auto *cv = new QVBoxLayout (c->frame);
      c->title = new QLabel;
      c->facts = new QLabel;
      c->about = new QLabel (I18n::text (m.about.toUtf8 ().constData ()));
      c->about->setWordWrap (true);
      c->state = new QLabel;
      c->bar = new QProgressBar;
      c->bar->setVisible (false);
      auto *buttons = new QHBoxLayout;
      c->get = new QPushButton (Theme::icon (QStringLiteral ("download")), T ("Download"));
      c->use = new QPushButton (Theme::icon (QStringLiteral ("check")), T ("Use this one"));
      c->remove = new QPushButton (Theme::icon (QStringLiteral ("trash")), T ("Remove"));
      auto *page = new QPushButton (Theme::icon (QStringLiteral ("globe")), T ("Model page"));
      page->setToolTip (m.page);
      buttons->addWidget (c->get);
      buttons->addWidget (c->use);
      buttons->addWidget (c->remove);
      buttons->addStretch ();
      buttons->addWidget (page);
      cv->addWidget (c->title);
      cv->addWidget (c->facts);
      cv->addWidget (c->about);
      cv->addWidget (c->state);
      cv->addWidget (c->bar);
      cv->addLayout (buttons);
      cards_->addWidget (c->frame);
      const QString id = m.id;
      connect (c->get, &QPushButton::clicked, this, [this, id] {
         if (download_ && download_->running () && downloadingId_ == id) {
            download_->cancel ();
         } else {
            download (id);
         }
      });
      connect (c->use, &QPushButton::clicked, this, [this, id] {
         AiModels::Choice ch = choice_;
         ch.kind = AiModels::Choice::Local;
         ch.model = AiModels::fileOf (*AiModels::find (id));
         use (ch);
      });
      connect (c->remove, &QPushButton::clicked, this, [this, id] {
         const AiModels::Model *m = AiModels::find (id);
         if (QMessageBox::question (this, T ("AI models"), T ("Remove %1 from this computer? It can be downloaded again.").arg (m->name))
             != QMessageBox::Yes) {
            return;
         }
         QFile::remove (AiModels::fileOf (*m));
         QFile::remove (AiModels::fileOf (*m) + QStringLiteral (".part"));
         if (choice_.kind == AiModels::Choice::Local && QFileInfo (choice_.model) == QFileInfo (AiModels::fileOf (*m))) {
            AiModels::Choice ch = choice_;
            ch.kind = AiModels::Choice::Rules;
            use (ch);
         }
         refresh ();
      });
      connect (page, &QPushButton::clicked, this, [url = m.page] { QDesktopServices::openUrl (QUrl (url)); });
      cardList_.push_back (std::move (c));
   }

   // One's own model files.
   auto *ownBox = new QGroupBox (T ("Model files of your own"));
   auto *ov = new QVBoxLayout (ownBox);
   auto *ownHelp = new QLabel (T ("Any instruction model in GGUF form (Q4_K_M is a good size), from Hugging Face or elsewhere."));
   ownHelp->setWordWrap (true);
   ov->addWidget (ownHelp);
   own_ = new QListWidget;
   own_->setMaximumHeight (90);
   ov->addWidget (own_);
   auto *ob = new QHBoxLayout;
   auto *add = new QPushButton (Theme::icon (QStringLiteral ("plus")), T ("Add a model file…"));
   auto *useOwn = new QPushButton (Theme::icon (QStringLiteral ("check")), T ("Use this one"));
   auto *forget = new QPushButton (Theme::icon (QStringLiteral ("remove")), T ("Forget"));
   forget->setToolTip (T ("Takes it off the list (a file in the models folder is deleted)"));
   ob->addWidget (add);
   ob->addWidget (useOwn);
   ob->addWidget (forget);
   ob->addStretch ();
   ov->addLayout (ob);
   cards_->addWidget (ownBox);
   connect (add, &QPushButton::clicked, this, [this] {
      const QString path = FileDialogs::getOpenFileName (this, T ("A model file"), QString (), T ("GGUF models (*.gguf);;All files (*)"));
      if (path.isEmpty ()) {
         return;
      }
      QString why;
      if (!AiModels::isGguf (path, &why)) {
         QMessageBox::warning (this, T ("AI models"), why);
         return;
      }
      AiModels::addOwn (path);
      refresh ();
   });
   connect (useOwn, &QPushButton::clicked, this, [this] {
      if (!own_->currentItem ()) {
         return;
      }
      AiModels::Choice ch = choice_;
      ch.kind = AiModels::Choice::Local;
      ch.model = own_->currentItem ()->data (Qt::UserRole).toString ();
      use (ch);
   });
   connect (forget, &QPushButton::clicked, this, [this] {
      if (!own_->currentItem ()) {
         return;
      }
      const QString path = own_->currentItem ()->data (Qt::UserRole).toString ();
      if (QFileInfo (path).absolutePath () == QFileInfo (AiModels::folder ()).absoluteFilePath ()) {
         if (QMessageBox::question (this, T ("AI models"), T ("Delete %1 from this computer?").arg (QFileInfo (path).fileName ())) != QMessageBox::Yes) {
            return;
         }
         QFile::remove (path);
      }
      AiModels::removeOwn (path);
      if (choice_.kind == AiModels::Choice::Local && choice_.model == path) {
         AiModels::Choice ch = choice_;
         ch.kind = AiModels::Choice::Rules;
         use (ch);
      }
      refresh ();
   });

   // A server.
   auto *serverBox = new QGroupBox (T ("A model server on this computer or the network"));
   auto *sv = new QVBoxLayout (serverBox);
   auto *serverHelp = new QLabel (T ("Ollama, LM Studio or llama-server, if you already use one (also for a graphics card, or a bigger model on "
                                     "another computer). Ollama: http://localhost:11434 · LM Studio: http://localhost:1234"));
   serverHelp->setWordWrap (true);
   sv->addWidget (serverHelp);
   auto *sr = new QHBoxLayout;
   url_ = new QLineEdit (choice_.url);
   url_->setObjectName (QStringLiteral ("aiServerUrl"));
   auto *look = new QPushButton (Theme::icon (QStringLiteral ("plug")), T ("Connect"));
   serverModels_ = new QComboBox;
   serverModels_->setMinimumWidth (180);
   if (!choice_.serverModel.isEmpty ()) {
      serverModels_->addItem (choice_.serverModel);
   }
   auto *useServer = new QPushButton (Theme::icon (QStringLiteral ("check")), T ("Use this one"));
   sr->addWidget (url_, 1);
   sr->addWidget (look);
   sr->addWidget (serverModels_);
   sr->addWidget (useServer);
   sv->addLayout (sr);
   serverInfo_ = new QLabel;
   serverInfo_->setWordWrap (true);
   sv->addWidget (serverInfo_);
   cards_->addWidget (serverBox);
   connect (look, &QPushButton::clicked, this, [this] {
      serverInfo_->setText (T ("Connecting…"));
      QString error;
      const QStringList models = ServerModel::models (url_->text (), &error);
      serverModels_->clear ();
      serverModels_->addItems (models);
      serverInfo_->setText (models.isEmpty () ? error : T ("Models on the server: %1.").arg (models.size ()));
   });
   connect (useServer, &QPushButton::clicked, this, [this] {
      if (serverModels_->currentText ().isEmpty ()) {
         serverInfo_->setText (T ("Connect first, and choose a model."));
         return;
      }
      AiModels::Choice ch = choice_;
      ch.kind = AiModels::Choice::Server;
      ch.url = url_->text ().trimmed ();
      ch.serverModel = serverModels_->currentText ();
      use (ch);
   });

   auto *rulesOnly = new QPushButton (T ("Rules only (no AI model)"));
   rulesOnly->setToolTip (T ("Reads the manual with patterns alone: instant, but finds less"));
   connect (rulesOnly, &QPushButton::clicked, this, [this] {
      AiModels::Choice ch = choice_;
      ch.kind = AiModels::Choice::Rules;
      use (ch);
   });
   cards_->addWidget (rulesOnly);
   cards_->addStretch ();
   scroll->setWidget (inside);
   v->addWidget (scroll, 1);

   auto *bottom = new QHBoxLayout;
   auto *openFolder = new QPushButton (T ("Open the models folder"));
   connect (openFolder, &QPushButton::clicked, this, [] { QDesktopServices::openUrl (QUrl::fromLocalFile (AiModels::folder ())); });
   auto *close = new QPushButton (T ("Close"));
   connect (close, &QPushButton::clicked, this, &QDialog::accept);
   bottom->addWidget (HelpDialog::button (QStringLiteral ("ai"), this));
   bottom->addWidget (openFolder);
   bottom->addStretch ();
   bottom->addWidget (close);
   v->addLayout (bottom);
   refresh ();
}

AiModelsDialog::~AiModelsDialog () = default;

void AiModelsDialog::use (const AiModels::Choice &c)
{
   QString why;
   if (c.kind != AiModels::Choice::Rules && !AiModels::usable (c, &why)) {
      QMessageBox::warning (this, T ("AI models"), why);
      return;
   }
   choice_ = c;
   AiModels::save (c);
   refresh ();
}

void AiModelsDialog::refresh ()
{
   current_->setText (QStringLiteral ("<b>%1</b> %2").arg (T ("Reading with:").toHtmlEscaped (), AiModels::describe (choice_).toHtmlEscaped ()));
   const qint64 ram = AiModels::memoryMB ();
   const bool fits = LocalModel::processorFits (nullptr);
   for (const auto &c : cardList_) {
      const AiModels::Model &m = *AiModels::find (c->id);
      const bool have = AiModels::installed (m);
      const bool inUse = choice_.kind == AiModels::Choice::Local && QFileInfo (choice_.model) == QFileInfo (AiModels::fileOf (m));
      const bool busy = download_ && download_->running () && downloadingId_ == m.id;
      c->title->setText (QStringLiteral ("<b>%1</b>%2%3")
                               .arg (m.name.toHtmlEscaped (),
                                     m.recommended ? QStringLiteral (" &nbsp;·&nbsp; <i>%1</i>").arg (T ("Recommended").toHtmlEscaped ()) : QString (),
                                     inUse ? QStringLiteral (" &nbsp;·&nbsp; <b>%1</b>").arg (T ("In use").toHtmlEscaped ()) : QString ()));
      c->facts->setText (T ("%1 · licence %2 · download %3 · needs about %4 of free memory")
                               .arg (m.maker, m.licence, gb (m.sizeGB), gb (m.ramGB)));
      QString state;
      if (busy) {
         state = T ("Downloading…");
      } else if (have) {
         state = T ("On this computer.");
      } else if (QFileInfo (AiModels::fileOf (m) + QStringLiteral (".part")).isFile ()) {
         state = T ("Partly downloaded: press Download to go on.");
      } else if (ram > 0 && m.ramGB * 1024 > ram * 0.8) {
         state = T ("Too big for the memory of this computer: it would be very slow, or would not load.");
      }
      c->state->setText (state);
      c->state->setVisible (!state.isEmpty ());
      c->bar->setVisible (busy);
      c->get->setText (busy ? T ("Stop") : T ("Download"));
      c->get->setVisible (!have);
      c->get->setEnabled (busy || !(download_ && download_->running ()));
      c->use->setVisible (have && !inUse);
      c->use->setEnabled (fits);
      c->remove->setVisible (have && !busy);
   }
   own_->clear ();
   for (const QString &path : AiModels::ownFiles ()) {
      const QFileInfo info (path);
      auto *item = new QListWidgetItem (QStringLiteral ("%1  ·  %2%3").arg (info.fileName (), gb (info.size () / 1e9),
                                                                          choice_.kind == AiModels::Choice::Local && choice_.model == path
                                                                                ? QStringLiteral ("  ·  ") + T ("In use")
                                                                                : QString ()));
      item->setData (Qt::UserRole, path);
      item->setToolTip (path);
      own_->addItem (item);
   }
}

QString AiModelsDialog::cardText (const QString &id) const
{
   for (const auto &c : cardList_) {
      if (c->id == id) {
         QStringList parts {c->title->text (), c->facts->text (), c->about->text ()};
         if (c->state->isVisibleTo (c->frame)) {
            parts << c->state->text ();
         }
         for (QPushButton *b : {c->get, c->use, c->remove}) {
            if (b->isVisibleTo (c->frame)) {
               parts << QStringLiteral ("[%1]").arg (b->text ());
            }
         }
         return parts.join (QLatin1Char ('\n'));
      }
   }
   return QString ();
}

void AiModelsDialog::download (const QString &id, const QString &url)
{
   const AiModels::Model *m = AiModels::find (id);
   if (!m || (download_ && download_->running ())) {
      return;
   }
   // Room on the disk for it, and some more.
   const QStorageInfo disk (AiModels::folder ());
   const qint64 part = QFileInfo (AiModels::fileOf (*m) + QStringLiteral (".part")).size ();
   if (disk.isValid () && disk.bytesAvailable () > 0 && disk.bytesAvailable () + part < static_cast<qint64> (m->sizeGB * 1.05e9) + 200LL * 1024 * 1024) {
      QMessageBox::warning (this, T ("AI models"), T ("There is not enough room on the disk: %1 is needed, %2 is free.").arg (gb (m->sizeGB), gb (disk.bytesAvailable () / 1e9)));
      return;
   }
   if (!download_) {
      download_ = new ModelDownload (this);
      connect (download_, &ModelDownload::progress, this, [this] (qint64 got, qint64 total) {
         for (const auto &c : cardList_) {
            if (c->id == downloadingId_) {
               const AiModels::Model *mm = AiModels::find (c->id);
               const qint64 all = total > 0 ? total : static_cast<qint64> (mm->sizeGB * 1e9);
               c->bar->setRange (0, 1000);
               c->bar->setValue (static_cast<int> (std::min<qint64> (1000, all > 0 ? got * 1000 / all : 0)));
               c->bar->setFormat (QStringLiteral ("%1 / %2").arg (gb (got / 1e9), gb (all / 1e9)));
            }
         }
      });
      connect (download_, &ModelDownload::finished, this, [this] (bool ok, const QString &error) {
         const QString id = downloadingId_;
         downloadingId_.clear ();
         if (ok && choice_.kind == AiModels::Choice::Rules && LocalModel::processorFits (nullptr)) {
            // The first model downloaded is the one used.
            AiModels::Choice ch = choice_;
            ch.kind = AiModels::Choice::Local;
            ch.model = AiModels::fileOf (*AiModels::find (id));
            choice_ = ch;
            AiModels::save (ch);
         }
         refresh ();
         if (!ok && !error.isEmpty ()) {
            QMessageBox::warning (this, T ("AI models"), error);
         }
      });
   }
   downloadingId_ = id;
   download_->start (url.isEmpty () ? m->url : url, AiModels::fileOf (*m));
   refresh ();
}
