#pragma once
#include <QDialog>
#include <QObject>
#include <QString>
#include <QStringList>

#include <atomic>
#include <memory>
#include <thread>
#include <vector>

class QComboBox;
class QFile;
class QLabel;
class QLineEdit;
class QListWidget;
class QNetworkAccessManager;
class QNetworkReply;
class QProgressBar;
class QPushButton;
class QVBoxLayout;
class LanguageModel;

/**
 * The language models that can read manuals: those offered (ai/models.json, built in), the files
 * the user downloaded or added, and a local server. What is chosen is kept in the settings.
 */
namespace AiModels
{
struct Model {
   QString id, name, maker, licence, file, url, page, about;
   double sizeGB {0.0}, ramGB {0.0};
   bool recommended {false};
};
const std::vector<Model> &catalog ();
const Model *find (const QString &id);

/// Where downloaded models are kept (the program's data folder, "models").
QString folder ();
/// The file of a model of the list, downloaded or not.
QString fileOf (const Model &m);
bool installed (const Model &m);
/// Model files of one's own: those in the folder that are not on the list, and those added from
/// elsewhere (left where they are).
QStringList ownFiles ();
void addOwn (const QString &path);
void removeOwn (const QString &path);
/// Whether a file is a GGUF model (by its first bytes); @p why if not.
bool isGguf (const QString &path, QString *why = nullptr);
/// Memory of this computer, in MB (0 if unknown).
qint64 memoryMB ();

/// How manuals are read.
struct Choice {
   enum Kind { Rules, Local, Server } kind {Rules};
   QString model; ///< Local: the file
   QString url; ///< Server: "http://localhost:11434"
   QString serverModel; ///< Server: the model's name there
};
Choice saved ();
void save (const Choice &c);
/// In words: "Qwen3.5 4B (on this computer)", "Rules only"…
QString describe (const Choice &c);
/// Whether the choice can be used now (the file is there…); @p why if not.
bool usable (const Choice &c, QString *why);
/// The model of a choice, ready to answer (loaded: this takes seconds). Null, and why, if not.
std::unique_ptr<LanguageModel> open (const Choice &c, QString *error);
} // namespace AiModels

/**
 * @brief A download that can be stopped and taken up again where it was (the part already
 *        downloaded is kept as «file.part»). HTTPS through the system's own libraries on Windows,
 *        through Qt elsewhere.
 */
class ModelDownload : public QObject
{
   Q_OBJECT

public:
   explicit ModelDownload (QObject *parent = nullptr);
   ~ModelDownload () override;
   void start (const QString &url, const QString &file);
   void cancel ();
   bool running () const { return running_; }
   QString file () const { return file_; }

signals:
   void progress (qint64 received, qint64 total);
   /// ok: the file is complete and is a model; else why (empty when cancelled).
   void finished (bool ok, const QString &error);

private:
   void finish (bool ok, const QString &error);
#ifdef _WIN32
   std::thread worker_;
   std::atomic<bool> stop_ {false};
#else
   QNetworkAccessManager *net_ {nullptr};
   QNetworkReply *reply_ {nullptr};
   QFile *out_ {nullptr};
   qint64 offset_ {0};
#endif
   QString url_, file_;
   bool running_ {false};
};

/**
 * @brief «AI models»: the models that can read manuals, with what each one is good at, its size
 *        and the memory it needs; download, use or remove; one's own GGUF files; a local server.
 */
class AiModelsDialog : public QDialog
{
   Q_OBJECT

public:
   explicit AiModelsDialog (QWidget *parent = nullptr);
   ~AiModelsDialog () override;
   AiModels::Choice choice () const { return choice_; }
   /// For tests: the text of the card of a model, and pressing its button.
   QString cardText (const QString &id) const;
   void download (const QString &id, const QString &url = QString ());
   ModelDownload *downloading () const { return download_; }

private:
   void refresh ();
   void use (const AiModels::Choice &c);

   AiModels::Choice choice_;
   QLabel *current_ {nullptr};
   QVBoxLayout *cards_ {nullptr};
   QListWidget *own_ {nullptr};
   QLineEdit *url_ {nullptr};
   QComboBox *serverModels_ {nullptr};
   QLabel *serverInfo_ {nullptr};
   ModelDownload *download_ {nullptr};
   QString downloadingId_;
   struct Card;
   std::vector<std::unique_ptr<Card>> cardList_;
};
