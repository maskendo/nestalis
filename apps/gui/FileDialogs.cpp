#include "FileDialogs.hpp"
#include "I18n.hpp"

#include <QCoreApplication>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QMessageBox>
#include <QRegularExpression>
#include <QTimer>

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif

namespace
{
QString T (const char *text)
{
   return I18n::text (text);
}
} // namespace

#ifndef __EMSCRIPTEN__

// ------------------------------------------------------------------ the desktop: Qt's own windows

QString FileDialogs::getOpenFileName (QWidget *parent, const QString &caption, const QString &dir, const QString &filter, QString *selectedFilter,
                                      QFileDialog::Options options)
{
   return QFileDialog::getOpenFileName (parent, caption, dir, filter, selectedFilter, options);
}

QStringList FileDialogs::getOpenFileNames (QWidget *parent, const QString &caption, const QString &dir, const QString &filter, QString *selectedFilter,
                                           QFileDialog::Options options)
{
   return QFileDialog::getOpenFileNames (parent, caption, dir, filter, selectedFilter, options);
}

QString FileDialogs::getSaveFileName (QWidget *parent, const QString &caption, const QString &dir, const QString &filter, QString *selectedFilter,
                                      QFileDialog::Options options)
{
   return QFileDialog::getSaveFileName (parent, caption, dir, filter, selectedFilter, options);
}

QString FileDialogs::getExistingDirectory (QWidget *parent, const QString &caption, const QString &dir, QFileDialog::Options options)
{
   return QFileDialog::getExistingDirectory (parent, caption, dir, options);
}

void FileDialogs::saved (const QString &) {}

void FileDialogs::watchDrops (QObject *, std::function<void (const QStringList &)>) {}

bool FileDialogs::inBrowser ()
{
   return false;
}

#else

// ------------------------------------------------------------------ a web browser

// The browser's file picker: an <input type="file"> clicked from here (the click of the person a
// moment ago still counts as theirs). Its state: 0 waiting, 1 chosen (and read), 2 cancelled.
EM_JS (void, nestalis_pick_start, (const char *accept, int multiple), {
   const st = Module.nestalisPick = {state : 0, files : []};
   const input = document.createElement ('input');
   input.type = 'file';
   input.accept = UTF8ToString (accept);
   input.multiple = !!multiple;
   input.style.display = 'none';
   document.body.appendChild (input);
   const done = (s) => { if (st.state == 0) st.state = s; input.remove (); };
   input.addEventListener ('change', async () => {
      const files = Array.from (input.files || []);
      if (!files.length) { done (2); return; }
      for (const f of files) st.files.push ({name : f.name, data : new Uint8Array (await f.arrayBuffer ())});
      done (1);
   });
   input.addEventListener ('cancel', () => done (2));
   // Browsers without the "cancel" event: back in the page and nothing chosen, it was cancelled.
   window.addEventListener ('focus', () => setTimeout (() => { if (!input.files || !input.files.length) done (2); }, 1500), {once : true});
   input.click ();
});
EM_JS (int, nestalis_pick_state, (), { return Module.nestalisPick ? Module.nestalisPick.state : 2; });
EM_JS (int, nestalis_pick_count, (), { return Module.nestalisPick.files.length; });
EM_JS (int, nestalis_pick_size, (int i), { return Module.nestalisPick.files[i].data.length; });
EM_JS (void, nestalis_pick_read, (int i, char *dest), { HEAPU8.set (Module.nestalisPick.files[i].data, dest); });
EM_JS (int, nestalis_pick_name_size, (int i), { return lengthBytesUTF8 (Module.nestalisPick.files[i].name) + 1; });
EM_JS (void, nestalis_pick_name, (int i, char *dest, int size), { stringToUTF8 (Module.nestalisPick.files[i].name, dest, size); });
EM_JS (void, nestalis_pick_clear, (), { Module.nestalisPick = undefined; });

// Files dropped onto the page: taken before Qt sees them (it would give their contents without
// their names), kept until Nestalis asks for them.
EM_JS (void, nestalis_drop_install, (), {
   Module.nestalisDropped = [];
   const hasFiles = (e) => e.dataTransfer && Array.from (e.dataTransfer.types || []).includes ('Files');
   window.addEventListener ('dragover', (e) => { if (hasFiles (e)) { e.preventDefault (); e.stopPropagation (); e.dataTransfer.dropEffect = 'copy'; } }, true);
   window.addEventListener ('drop', async (e) => {
      if (!hasFiles (e)) return;
      e.preventDefault ();
      e.stopPropagation ();
      for (const f of Array.from (e.dataTransfer.files)) Module.nestalisDropped.push ({name : f.name, data : new Uint8Array (await f.arrayBuffer ())});
   }, true);
});
EM_JS (int, nestalis_drop_count, (), { return Module.nestalisDropped ? Module.nestalisDropped.length : 0; });
EM_JS (int, nestalis_drop_size, (int i), { return Module.nestalisDropped[i].data.length; });
EM_JS (void, nestalis_drop_read, (int i, char *dest), { HEAPU8.set (Module.nestalisDropped[i].data, dest); });
EM_JS (int, nestalis_drop_name_size, (int i), { return lengthBytesUTF8 (Module.nestalisDropped[i].name) + 1; });
EM_JS (void, nestalis_drop_name, (int i, char *dest, int size), { stringToUTF8 (Module.nestalisDropped[i].name, dest, size); });
EM_JS (void, nestalis_drop_clear, (), { Module.nestalisDropped = []; });

// A download: the bytes, as a file of that name, to the browser's downloads.
EM_JS (void, nestalis_download, (const char *name, const char *data, int size), {
   const bytes = HEAPU8.slice (data, data + size);
   const url = URL.createObjectURL (new Blob ([bytes]));
   const a = document.createElement ('a');
   a.href = url;
   a.download = UTF8ToString (name);
   a.style.display = 'none';
   document.body.appendChild (a);
   a.click ();
   a.remove ();
   setTimeout (() => URL.revokeObjectURL (url), 60000);
});

namespace
{
/// "DXF drawings (*.dxf *.DXF);;All files (*)" → ".dxf,.DXF" (all files: nothing).
QString accept (const QString &filter)
{
   QStringList out;
   static const QRegularExpression pattern (QStringLiteral ("\\*(\\.[A-Za-z0-9_]+)"));
   for (const QString &part : filter.split (QStringLiteral (";;"))) {
      if (part.contains (QStringLiteral ("(*)"))) {
         return QString (); // "all files" is one of the choices: no limit
      }
      for (auto it = pattern.globalMatch (part); it.hasNext ();) {
         out << it.next ().captured (1);
      }
   }
   out.removeDuplicates ();
   return out.join (QLatin1Char (','));
}

/// Waits (letting the page go on) until the picker is done; the files go to the page's memory.
QStringList pick (const QString &filter, bool multiple)
{
   nestalis_pick_start (accept (filter).toUtf8 ().constData (), multiple ? 1 : 0);
   QEventLoop loop;
   QTimer poll;
   QObject::connect (&poll, &QTimer::timeout, &loop, [&loop] {
      if (nestalis_pick_state () != 0) {
         loop.quit ();
      }
   });
   poll.start (100);
   loop.exec ();
   QStringList paths;
   if (nestalis_pick_state () == 1) {
      static int calls = 0;
      const QString dir = QDir::temp ().filePath (QStringLiteral ("nestalis-opened/%1").arg (++calls));
      QDir ().mkpath (dir);
      for (int i = 0; i < nestalis_pick_count (); ++i) {
         QByteArray name (nestalis_pick_name_size (i), '\0');
         nestalis_pick_name (i, name.data (), static_cast<int> (name.size ()));
         QByteArray data (nestalis_pick_size (i), '\0');
         nestalis_pick_read (i, data.data ());
         const QString path = QDir (dir).filePath (QFileInfo (QString::fromUtf8 (name.constData ())).fileName ());
         QFile f (path);
         if (f.open (QIODevice::WriteOnly) && f.write (data) == data.size ()) {
            paths << path;
         }
      }
   }
   nestalis_pick_clear ();
   return paths;
}

/// Downloads the file when the program has written it (and it no longer grows), and then forgets it.
void downloadWhenWritten (const QString &dir, const QString &only = QString ())
{
   auto *timer = new QTimer;
   auto lastSize = std::make_shared<qint64> (-1);
   auto waited = std::make_shared<int> (0);
   timer->setInterval (250);
   QObject::connect (timer, &QTimer::timeout, timer, [timer, dir, only, lastSize, waited] {
      const QFileInfoList files = QDir (dir).entryInfoList (QDir::Files, QDir::Time);
      QFileInfo file;
      for (const QFileInfo &f : files) {
         if (only.isEmpty () || f.absoluteFilePath () == QFileInfo (only).absoluteFilePath ()) {
            file = f;
            break;
         }
      }
      if (file.exists () && file.size () == *lastSize) {
         QFile f (file.absoluteFilePath ());
         if (f.open (QIODevice::ReadOnly)) {
            const QByteArray data = f.readAll ();
            nestalis_download (file.fileName ().toUtf8 ().constData (), data.constData (), static_cast<int> (data.size ()));
         }
         timer->deleteLater ();
         return;
      }
      *lastSize = file.exists () ? file.size () : -1;
      if (++*waited > 4 * 60 * 10) { // nothing written in ten minutes: it was not saved after all
         timer->deleteLater ();
      }
   });
   timer->start ();
}
} // namespace

QString FileDialogs::getOpenFileName (QWidget *, const QString &, const QString &, const QString &filter, QString *, QFileDialog::Options)
{
   const QStringList paths = pick (filter, false);
   return paths.isEmpty () ? QString () : paths.first ();
}

QStringList FileDialogs::getOpenFileNames (QWidget *, const QString &, const QString &, const QString &filter, QString *, QFileDialog::Options)
{
   return pick (filter, true);
}

QString FileDialogs::getSaveFileName (QWidget *, const QString &, const QString &dir, const QString &filter, QString *, QFileDialog::Options)
{
   // The name suggested (the folder means nothing here); the browser saves it in its downloads.
   QString name = QFileInfo (dir).fileName ();
   if (name.isEmpty ()) {
      const QString ext = accept (filter).section (QLatin1Char (','), 0, 0);
      name = QStringLiteral ("nestalis") + ext;
   }
   static int calls = 0;
   const QString folder = QDir::temp ().filePath (QStringLiteral ("nestalis-saved/%1").arg (++calls));
   QDir ().mkpath (folder);
   downloadWhenWritten (folder); // whatever name the program ends up giving it (".nestalis" added…)
   return QDir (folder).filePath (name);
}

QString FileDialogs::getExistingDirectory (QWidget *parent, const QString &, const QString &, QFileDialog::Options)
{
   QMessageBox::information (parent, T ("Nestalis"),
                             T ("In a web browser there are no folders to choose: what Nestalis saves goes to the browser's downloads."));
   return QString ();
}

void FileDialogs::saved (const QString &path)
{
   downloadWhenWritten (QFileInfo (path).absolutePath (), path);
}

void FileDialogs::watchDrops (QObject *context, std::function<void (const QStringList &)> onFiles)
{
   nestalis_drop_install ();
   auto *timer = new QTimer (context);
   QObject::connect (timer, &QTimer::timeout, context, [onFiles] {
      const int n = nestalis_drop_count ();
      if (n == 0) {
         return;
      }
      static int drops = 0;
      const QString dir = QDir::temp ().filePath (QStringLiteral ("nestalis-dropped/%1").arg (++drops));
      QDir ().mkpath (dir);
      QStringList paths;
      for (int i = 0; i < n; ++i) {
         QByteArray name (nestalis_drop_name_size (i), '\0');
         nestalis_drop_name (i, name.data (), static_cast<int> (name.size ()));
         QByteArray data (nestalis_drop_size (i), '\0');
         nestalis_drop_read (i, data.data ());
         const QString path = QDir (dir).filePath (QFileInfo (QString::fromUtf8 (name.constData ())).fileName ());
         QFile f (path);
         if (f.open (QIODevice::WriteOnly) && f.write (data) == data.size ()) {
            paths << path;
         }
      }
      nestalis_drop_clear ();
      onFiles (paths);
   });
   timer->start (300);
}

bool FileDialogs::inBrowser ()
{
   return true;
}

#endif
