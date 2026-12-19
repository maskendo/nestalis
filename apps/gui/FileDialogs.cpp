#include "FileDialogs.hpp"
#include "I18n.hpp"

#include <QCoreApplication>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QMessageBox>
#include <QDateTime>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTimer>

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif
#ifdef __EMSCRIPTEN__
#ifdef EM_JS_DEPS
// The page's functions used by the JavaScript below (newer toolchains include only what is named).
EM_JS_DEPS (nestalis_files, "$UTF8ToString,$stringToUTF8,$lengthBytesUTF8");
#endif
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

bool FileDialogs::canChooseFolders ()
{
   return true;
}

QString FileDialogs::shown (const QString &path)
{
   return path;
}

#else

// ------------------------------------------------------------------ a web browser

// Everything the page does with files, in one place (Module.nw). Where the browser lets a page work
// with the person's own files (Chrome, Edge: the File System Access API), a file opened or saved
// keeps its "handle": saving it again writes in that very file, and a folder chosen once (the
// machine's USB stick) is written in directly. The handles are kept in IndexedDB, so this still
// holds the next day. Elsewhere (Firefox, Safari): the browser's file picker and downloads.
EM_JS (void, nestalis_web_install, (), {
   if (Module.nw) return;
   const nw = Module.nw = {handles : new Map (), op : null, dropped : []};
   nw.fsa = typeof window.showOpenFilePicker == 'function' && typeof window.showSaveFilePicker == 'function';
   nw.dirs = typeof window.showDirectoryPicker == 'function';
   const db = () => new Promise ((ok, ko) => {
      const r = indexedDB.open ('nestalis-handles', 1);
      r.onupgradeneeded = () => r.result.createObjectStore ('h');
      r.onsuccess = () => ok (r.result);
      r.onerror = () => ko (r.error);
   });
   nw.remember = async (path, handle) => {
      nw.handles.set (path, handle);
      try { (await db ()).transaction ('h', 'readwrite').objectStore ('h').put (handle, path); } catch (e) {}
   };
   if (nw.fsa || nw.dirs) (async () => {
      try {
         const req = (await db ()).transaction ('h').objectStore ('h').openCursor ();
         req.onsuccess = () => { const c = req.result; if (c) { if (!nw.handles.has (c.key)) nw.handles.set (c.key, c.value); c.continue (); } };
      } catch (e) {}
   }) ();
   nw.types = (accept) => {
      const ext = [...new Set (String (accept || "").split (",").map ((e) => e.toLowerCase ()).filter ((e) => e.length > 1 && e[0] == "."))];
      return ext.length ? [{description : document.title || 'Nestalis', accept : {'application/octet-stream' : ext}}] : [];
   };
   nw.allowed = async (h) => {
      const o = {mode : 'readwrite'};
      try { if ((await h.queryPermission (o)) == 'granted') return true; return (await h.requestPermission (o)) == 'granted'; } catch (e) { return false; }
   };
   nw.download = (name, bytes) => {
      const url = URL.createObjectURL (new Blob ([bytes]));
      const a = document.createElement ('a');
      a.href = url;
      a.download = name;
      a.style.display = 'none';
      document.body.appendChild (a);
      a.click ();
      a.remove ();
      setTimeout (() => URL.revokeObjectURL (url), 60000);
   };
   // The bytes the program wrote at "path": into the file (or folder) chosen for it, or downloaded.
   nw.deliver = async (path, name, bytes) => {
      const dir = path.substring (0, path.lastIndexOf ('/'));
      try {
         let target = nw.handles.get (path);
         if (!target) {
            const h = nw.handles.get (dir);
            if (h && h.kind == 'directory' && (await nw.allowed (h))) target = await h.getFileHandle (name, {create : true});
            else if (h && h.kind == 'file') { target = h; nw.handles.delete (dir); nw.remember (path, h); }
         }
         if (target && (await nw.allowed (target))) {
            const w = await target.createWritable ();
            await w.write (bytes);
            await w.close ();
            nw.written = (nw.written || 0) + 1;
            return;
         }
      } catch (e) { console.warn ('Nestalis: ' + e); }
      nw.download (name, bytes);
   };
   const take = async (list, file, handle) => list.push ({name : file.name, data : new Uint8Array (await file.arrayBuffer ()), handle : handle});
   // The picker to open files; its state: 0 waiting, 1 chosen (and read), 2 cancelled.
   nw.open = async (accept, multiple) => {
      const op = nw.op = {state : 0, files : []};
      if (nw.fsa) {
         try {
            const hs = await window.showOpenFilePicker ({multiple : multiple, types : nw.types (accept), id : 'nestalis-open'});
            for (const h of hs) await take (op.files, await h.getFile (), h);
            op.state = op.files.length ? 1 : 2;
         } catch (e) { op.state = 2; }
         return;
      }
      const input = document.createElement ('input');
      input.type = 'file';
      input.accept = accept;
      input.multiple = multiple;
      input.style.display = 'none';
      document.body.appendChild (input);
      const done = (s) => { if (op.state == 0) op.state = s; input.remove (); };
      input.addEventListener ('change', async () => {
         const files = Array.from (input.files || []);
         for (const f of files) await take (op.files, f, null);
         done (files.length ? 1 : 2);
      });
      input.addEventListener ('cancel', () => done (2));
      // Browsers without the "cancel" event: back in the page and nothing chosen, it was cancelled.
      window.addEventListener ('focus', () => setTimeout (() => { if (!input.files || !input.files.length) done (2); }, 1500), {once : true});
      input.click ();
   };
   nw.save = async (name, accept) => {
      const op = nw.op = {state : 0, files : []};
      try {
         const h = await window.showSaveFilePicker ({suggestedName : name, types : nw.types (accept), id : 'nestalis-save'});
         op.files.push ({name : h.name, handle : h});
         op.state = 1;
      } catch (e) { op.state = 2; }
   };
   nw.folder = async () => {
      const op = nw.op = {state : 0, files : []};
      try {
         const h = await window.showDirectoryPicker ({mode : 'readwrite', id : 'nestalis-folder'});
         op.files.push ({name : h.name, handle : h});
         op.state = 1;
      } catch (e) { op.state = 2; }
   };
   // Files dropped onto the page: taken before Qt sees them (it would give their contents without
   // their names), kept until Nestalis asks for them. Chrome gives their handles too.
   const hasFiles = (e) => e.dataTransfer && Array.from (e.dataTransfer.types || []).includes ('Files');
   window.addEventListener ('dragover', (e) => { if (hasFiles (e)) { e.preventDefault (); e.stopPropagation (); e.dataTransfer.dropEffect = 'copy'; } }, true);
   window.addEventListener ('drop', async (e) => {
      if (!hasFiles (e)) return;
      e.preventDefault ();
      e.stopPropagation ();
      const items = Array.from (e.dataTransfer.items || []).filter ((i) => i.kind == 'file');
      const handles = items.map ((i) => (i.getAsFileSystemHandle ? i.getAsFileSystemHandle () : null));
      const files = Array.from (e.dataTransfer.files);
      for (let i = 0; i < files.length; ++i) {
         let h = null;
         try { h = handles[i] ? await handles[i] : null; } catch (x) {}
         await take (nw.dropped, files[i], h && h.kind == 'file' ? h : null);
      }
   }, true);
   // Opened with Nestalis from the computer (the installed app, "Open with"): as a drop.
   if ('launchQueue' in window) window.launchQueue.setConsumer (async (p) => { for (const h of p.files || []) if (h.kind == 'file') await take (nw.dropped, await h.getFile (), h); });
});
EM_JS (int, nestalis_web_can, (int what), { return what == 0 ? (Module.nw.fsa ? 1 : 0) : (Module.nw.dirs ? 1 : 0); });
EM_JS (void, nestalis_open_start, (const char *accept, int multiple), { Module.nw.open (UTF8ToString (accept), !!multiple); });
EM_JS (void, nestalis_save_start, (const char *name, const char *accept), { Module.nw.save (UTF8ToString (name), UTF8ToString (accept)); });
EM_JS (void, nestalis_folder_start, (), { Module.nw.folder (); });
EM_JS (int, nestalis_op_state, (), { return Module.nw.op ? Module.nw.op.state : 2; });
// The list of files at hand: 0 what a picker gave, 1 what was dropped (or opened from the computer).
EM_JS (int, nestalis_list_count, (int list), { const l = list ? Module.nw.dropped : (Module.nw.op ? Module.nw.op.files : []); return l.length; });
EM_JS (int, nestalis_list_size, (int list, int i), { return (list ? Module.nw.dropped : Module.nw.op.files)[i].data.length; });
EM_JS (void, nestalis_list_read, (int list, int i, char *dest), { HEAPU8.set ((list ? Module.nw.dropped : Module.nw.op.files)[i].data, dest); });
EM_JS (int, nestalis_list_name_size, (int list, int i), { return lengthBytesUTF8 ((list ? Module.nw.dropped : Module.nw.op.files)[i].name) + 1; });
EM_JS (void, nestalis_list_name, (int list, int i, char *dest, int size), { stringToUTF8 ((list ? Module.nw.dropped : Module.nw.op.files)[i].name, dest, size); });
// The file (or folder) chosen is the one for "path" (kept for next time if "keep").
EM_JS (void, nestalis_list_bind, (int list, int i, const char *path, int keep), {
   const f = (list ? Module.nw.dropped : Module.nw.op.files)[i];
   if (!f || !f.handle) return;
   if (keep) Module.nw.remember (UTF8ToString (path), f.handle); else Module.nw.handles.set (UTF8ToString (path), f.handle);
});
EM_JS (void, nestalis_list_clear, (int list), { if (list) Module.nw.dropped = []; else Module.nw.op = null; });
EM_JS (void, nestalis_deliver, (const char *path, const char *name, const char *data, int size), {
   Module.nw.deliver (UTF8ToString (path), UTF8ToString (name), HEAPU8.slice (data, data + size));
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

void install ()
{
   static bool done = false;
   if (!done) {
      done = true;
      nestalis_web_install ();
   }
}

/// A new folder for files the person opened or saved. In the browser's own storage, so it is still
/// there after closing the page (the recent files open again); only the newest are kept.
QString keptFolder (const QString &kind)
{
   static int n = 0;
   const QString root = QStandardPaths::writableLocation (QStandardPaths::AppDataLocation) + QLatin1Char ('/') + kind;
   if (n == 0 && kind == QLatin1String ("files")) {
      QStringList old = QDir (root).entryList (QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name | QDir::Reversed);
      for (int i = 40; i < old.size (); ++i) {
         QDir (root + QLatin1Char ('/') + old.at (i)).removeRecursively ();
      }
   }
   const QString dir = root + QStringLiteral ("/%1-%2").arg (QDateTime::currentMSecsSinceEpoch ()).arg (++n);
   QDir ().mkpath (dir);
   return dir;
}

/// Waits (letting the page go on) until the picker is done; true if something was chosen.
bool waitForPicker ()
{
   QEventLoop loop;
   QTimer poll;
   QObject::connect (&poll, &QTimer::timeout, &loop, [&loop] {
      if (nestalis_op_state () != 0) {
         loop.quit ();
      }
   });
   poll.start (100);
   loop.exec ();
   return nestalis_op_state () == 1;
}

/// The files of a list (0 picked, 1 dropped) written into a folder of their own; their paths.
QStringList takeFiles (int list)
{
   QStringList paths;
   const int n = nestalis_list_count (list);
   if (n > 0) {
      const QString dir = keptFolder (QStringLiteral ("files"));
      for (int i = 0; i < n; ++i) {
         QByteArray name (nestalis_list_name_size (list, i), '\0');
         nestalis_list_name (list, i, name.data (), static_cast<int> (name.size ()));
         QByteArray data (nestalis_list_size (list, i), '\0');
         nestalis_list_read (list, i, data.data ());
         const QString path = QDir (dir).filePath (QFileInfo (QString::fromUtf8 (name.constData ())).fileName ());
         QFile f (path);
         if (f.open (QIODevice::WriteOnly) && f.write (data) == data.size ()) {
            f.close ();
            paths << path;
            nestalis_list_bind (list, i, path.toUtf8 ().constData (), 1);
         }
      }
   }
   nestalis_list_clear (list);
   return paths;
}

QStringList pick (const QString &filter, bool multiple)
{
   install ();
   nestalis_open_start (accept (filter).toUtf8 ().constData (), multiple ? 1 : 0);
   if (!waitForPicker ()) {
      nestalis_list_clear (0);
      return {};
   }
   return takeFiles (0);
}

/// Delivers the file when the program has written it (and it no longer grows): into the file or
/// folder chosen for it, or to the downloads.
void deliverWhenWritten (const QString &dir, const QString &only = QString ())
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
            nestalis_deliver (file.absoluteFilePath ().toUtf8 ().constData (), file.fileName ().toUtf8 ().constData (), data.constData (),
                              static_cast<int> (data.size ()));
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
   install ();
   QString name = QFileInfo (dir).fileName ();
   if (name.isEmpty ()) {
      const QString ext = accept (filter).section (QLatin1Char (','), 0, 0);
      name = QStringLiteral ("nestalis") + ext;
   }
   const QString folder = keptFolder (QStringLiteral ("files"));
   if (nestalis_web_can (0)) {
      // The browser's own "Save as" window: the file chosen is written in, now and on every Save.
      nestalis_save_start (name.toUtf8 ().constData (), accept (filter).toUtf8 ().constData ());
      if (!waitForPicker ()) {
         nestalis_list_clear (0);
         return QString ();
      }
      QByteArray chosen (nestalis_list_name_size (0, 0), '\0');
      nestalis_list_name (0, 0, chosen.data (), static_cast<int> (chosen.size ()));
      name = QFileInfo (QString::fromUtf8 (chosen.constData ())).fileName ();
      nestalis_list_bind (0, 0, folder.toUtf8 ().constData (), 0);
      nestalis_list_clear (0);
   }
   // Otherwise the name suggested (the folder means nothing here): it goes to the downloads.
   deliverWhenWritten (folder); // whatever name the program ends up giving it (".nestalis" added…)
   return QDir (folder).filePath (name);
}

QString FileDialogs::getExistingDirectory (QWidget *parent, const QString &, const QString &, QFileDialog::Options)
{
   install ();
   if (nestalis_web_can (1)) {
      nestalis_folder_start ();
      if (!waitForPicker ()) {
         nestalis_list_clear (0);
         return QString ();
      }
      QByteArray chosen (nestalis_list_name_size (0, 0), '\0');
      nestalis_list_name (0, 0, chosen.data (), static_cast<int> (chosen.size ()));
      const QString folder = keptFolder (QStringLiteral ("folders")) + QLatin1Char ('/') + QFileInfo (QString::fromUtf8 (chosen.constData ())).fileName ();
      QDir ().mkpath (folder);
      nestalis_list_bind (0, 0, folder.toUtf8 ().constData (), 1);
      nestalis_list_clear (0);
      return folder;
   }
   QMessageBox::information (parent, T ("Nestalis"),
                             T ("In a web browser there are no folders to choose: what Nestalis saves goes to the browser's downloads."));
   return QString ();
}

void FileDialogs::saved (const QString &path)
{
   install ();
   deliverWhenWritten (QFileInfo (path).absolutePath (), path);
}

void FileDialogs::watchDrops (QObject *context, std::function<void (const QStringList &)> onFiles)
{
   install ();
   auto *timer = new QTimer (context);
   QObject::connect (timer, &QTimer::timeout, context, [onFiles] {
      if (nestalis_list_count (1) > 0) {
         onFiles (takeFiles (1));
      }
   });
   timer->start (300);
}

bool FileDialogs::inBrowser ()
{
   return true;
}

bool FileDialogs::canChooseFolders ()
{
   install ();
   return nestalis_web_can (1) != 0;
}

QString FileDialogs::shown (const QString &path)
{
   // Where the browser keeps it means nothing to the person: the name of the file.
   return QFileInfo (path).fileName ();
}

#endif
