#include "Batch.hpp"
#include "I18n.hpp"
#include "MainWindow.hpp"
#include "Theme.hpp"
#include "nestalis/PostProcessor.hpp"

#include <QApplication>
#include <QCommandLineParser>
#include <QIcon>
#include <QTextStream>
#include <QTimer>

#include <cstdio>
#include <cstring>
#ifdef _WIN32
#include <windows.h>
#endif
#ifdef __EMSCRIPTEN__
#include <QStandardPaths>
#include <emscripten.h>

// In a web browser the files of Nestalis (own parts, stock, job log, the copy to recover the
// work) live in the page's memory: they are kept in the browser's own database (IndexedDB) and
// brought back the next time the page opens.
EM_JS (void, nestalis_store_open, (const char *dir), {
   const d = UTF8ToString (dir);
   FS.mkdirTree (d);
   FS.mount (IDBFS, {}, d);
   Module.nestalisStore = 0;
   FS.syncfs (true, (err) => { Module.nestalisStore = err ? 2 : 1; });
   // Also when the page is hidden or closed (the person may leave between two saves).
   document.addEventListener ('visibilitychange', () => { if (document.visibilityState == 'hidden') FS.syncfs (false, () => {}); });
});
EM_JS (int, nestalis_store_ready, (), { return Module.nestalisStore || 0; });
EM_JS (void, nestalis_store_save, (), {
   if (Module.nestalisSaving) return;
   Module.nestalisSaving = true;
   FS.syncfs (false, () => { Module.nestalisSaving = false; });
});
#endif
#ifdef __EMSCRIPTEN__
#ifdef EM_JS_DEPS
// The page's functions used by the JavaScript below (newer toolchains include only what is named).
EM_JS_DEPS (nestalis_store, "$UTF8ToString,$FS,$IDBFS");
#endif
#endif

int main (int argc, char *argv[])
{
   // From the command line (--batch), nothing is shown: no screen needed.
   bool batch = false, console = false;
   for (int i = 1; i < argc; ++i) {
      batch = batch || std::strcmp (argv[i], "--batch") == 0;
      for (const char *o : {"--help", "-h", "--help-all", "--version", "-v"}) {
         console = console || std::strcmp (argv[i], o) == 0;
      }
   }
   batch = batch || console; // --help and --version print and leave: no screen needed either
#ifdef _WIN32
   if (batch && AttachConsole (ATTACH_PARENT_PROCESS)) {
      // A window program: its messages go to the console it was started from.
      std::freopen ("CONOUT$", "w", stdout);
      std::freopen ("CONOUT$", "w", stderr);
   }
#else
   if (batch && qEnvironmentVariableIsEmpty ("QT_QPA_PLATFORM")) {
      qputenv ("QT_QPA_PLATFORM", "offscreen");
   }
#endif
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
   QApplication::setAttribute (Qt::AA_EnableHighDpiScaling);
   QApplication::setAttribute (Qt::AA_UseHighDpiPixmaps);
#endif
   QApplication app (argc, argv);
   QApplication::setApplicationName (QStringLiteral ("Nestalis"));
   QApplication::setOrganizationName (QStringLiteral ("Nestalis"));
#ifdef __EMSCRIPTEN__
   {
      const QString store = QStandardPaths::writableLocation (QStandardPaths::AppDataLocation);
      nestalis_store_open (store.toUtf8 ().constData ());
      for (int i = 0; i < 500 && !nestalis_store_ready (); ++i) {
         emscripten_sleep (20); // the browser reads the database meanwhile (at most 10 s)
      }
      auto *keep = new QTimer (&app);
      QObject::connect (keep, &QTimer::timeout, [] { nestalis_store_save (); });
      keep->start (3000);
   }
#endif
#ifdef NESTALIS_VERSION
   QApplication::setApplicationVersion (QStringLiteral (NESTALIS_VERSION));
#endif
   // The language of the interface (Ver › Idioma): the saved one, or the system's.
   I18n::load (I18n::saved ());
   // The comments the machine programs carry, in that language too (in English for Chinese).
   nestalis::setCommentTranslator ([] (const std::string &spanish) { return I18n::comment (spanish.c_str ()).toStdString (); });
   // The window's icon (Windows takes the .exe's), and on Linux the desktop entry it belongs to.
   QApplication::setWindowIcon (QIcon (QStringLiteral (":/theme/logo.png")));
   QGuiApplication::setDesktopFileName (QStringLiteral ("nestalis"));
   Theme::apply (app, Theme::savedMode ());

   // Command line: files to open, plus a few options used for automated checks.
   QCommandLineParser cli;
   cli.addHelpOption ();
   cli.addVersionOption ();
   cli.addPositionalArgument (QStringLiteral ("files"), QStringLiteral ("Projects (.nestalis), drawings (SVG, DXF), part lists (CSV) or CNC programs to open."), QStringLiteral ("[files...]"));
   QCommandLineOption demo (QStringLiteral ("demo"), QStringLiteral ("Load the built-in example, multiplying every quantity by <n>."), QStringLiteral ("n"));
   QCommandLineOption nest (QStringLiteral ("nest"), QStringLiteral ("Start nesting right away (with --batch: nest a project again)."));
   QCommandLineOption shot (QStringLiteral ("screenshot"), QStringLiteral ("Save the window to <png> when nesting ends, then quit."), QStringLiteral ("png"));
   QCommandLineOption exportTo (QStringLiteral ("export"), QStringLiteral ("Save the result to <svg> when nesting ends."), QStringLiteral ("svg"));
   QCommandLineOption seconds (QStringLiteral ("time"), QStringLiteral ("Optimisation time in seconds (0 = single pass)."), QStringLiteral ("s"));
   QCommandLineOption lang (QStringLiteral ("lang"), QStringLiteral ("Interface language for this run: es, en, de, fr or zh."), QStringLiteral ("code"));
   // Batch: nesting without the window (see Batch.hpp).
   QCommandLineOption batchOpt (QStringLiteral ("batch"), QStringLiteral ("Nest <file> (CSV part list, SVG, DXF or .nestalis project) without the window."), QStringLiteral ("file"));
   QCommandLineOption outOpt (QStringLiteral ("out"), QStringLiteral ("Batch: folder for the project, programs, work sheet, part list and summary."), QStringLiteral ("folder"));
   QCommandLineOption sheetOpt (QStringLiteral ("sheet"), QStringLiteral ("Batch: sheet size in mm, as 3000x1500."), QStringLiteral ("WxH"));
   QCommandLineOption marginOpt (QStringLiteral ("margin"), QStringLiteral ("Batch: margin to the sheet edge (mm)."), QStringLiteral ("mm"));
   QCommandLineOption spacingOpt (QStringLiteral ("spacing"), QStringLiteral ("Batch: gap between parts (mm)."), QStringLiteral ("mm"));
   QCommandLineOption machineOpt (QStringLiteral ("machine"), QStringLiteral ("Batch: a machine of the workshop or a typical one, by name."), QStringLiteral ("name"));
   QCommandLineOption setsOpt (QStringLiteral ("sets"), QStringLiteral ("Batch: every quantity times <n> (n identical assemblies)."), QStringLiteral ("n"));
   QCommandLineOption labelsOpt (QStringLiteral ("labels"), QStringLiteral ("Batch: also the PDF with a label per part."));
   cli.addOptions ({demo, nest, shot, exportTo, seconds, lang, batchOpt, outOpt, sheetOpt, marginOpt, spacingOpt, machineOpt, setsOpt, labelsOpt});
   cli.process (app);
   if (cli.isSet (lang)) {
      I18n::load (cli.value (lang));
   }

   if (cli.isSet (batchOpt)) {
      QTextStream out (stdout);
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
      out.setCodec ("UTF-8"); // UTF-8 is the default in Qt 6
#endif
      MainWindow window; // never shown
      window.setAutosaveEnabled (false);
      Batch::Options o;
      o.input = cli.value (batchOpt);
      o.out = cli.value (outOpt);
      o.sheet = cli.value (sheetOpt);
      o.machine = cli.value (machineOpt);
      o.margin = cli.isSet (marginOpt) ? cli.value (marginOpt).replace (QLatin1Char (','), QLatin1Char ('.')).toDouble () : -1.0;
      o.spacing = cli.isSet (spacingOpt) ? cli.value (spacingOpt).replace (QLatin1Char (','), QLatin1Char ('.')).toDouble () : -1.0;
      o.seconds = cli.isSet (seconds) ? cli.value (seconds).toInt () : -1;
      o.sets = cli.isSet (setsOpt) ? std::max (1, cli.value (setsOpt).toInt ()) : 1;
      o.nest = cli.isSet (nest);
      o.labels = cli.isSet (labelsOpt);
      const int code = Batch::run (window, o, out);
      out.flush ();
      return code;
   }

   MainWindow window;
   Theme::applyTitleBar (&window);
   window.show ();

   if (cli.isSet (seconds)) {
      window.setOptimiseSeconds (cli.value (seconds).toInt ());
   }
   if (cli.isSet (demo)) {
      window.loadDemo (cli.value (demo).toInt ());
   }
   if (!cli.isSet (shot) && !cli.isSet (exportTo)) {
      window.checkRecovery (); // only when someone is there to answer
      window.showWhatsNewIfUpdated ();
   }
   for (const QString &file : cli.positionalArguments ()) {
      window.loadSvgFile (file);
   }

   if (cli.isSet (shot) || cli.isSet (exportTo)) {
      const QString png = cli.value (shot), svg = cli.value (exportTo);
      QObject::connect (&window, &MainWindow::nestingFinished, &window, [&window, png, svg] {
         if (!svg.isEmpty ()) {
            window.exportSvg (svg);
         }
         QTimer::singleShot (400, &window, [&window, png] {
            if (!png.isEmpty ()) {
               window.grab ().save (png);
            }
            QApplication::quit ();
         });
      });
   }
   if (cli.isSet (nest)) {
      QTimer::singleShot (0, &window, [&window] { window.startNesting (); });
   }

   return app.exec ();
}
