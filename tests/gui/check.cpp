// Automated checks of the desktop application: the whole program driven from code (parts,
// nesting, manual placement, cutting plan, programs, documents, the machine link against a
// virtual GRBL, languages…), with a screenshot of each step (ui_*.png in the working folder).
//
//   cmake -B build -DNESTALIS_GUI_CHECKS=ON && cmake --build build
//   cd build/apps/gui && QT_QPA_PLATFORM=offscreen ./nestalis_gui_checks
//
// Modes (environment variables): CONNECTION_ONLY=1 only the machine link and the newer features
// (also runs on Windows); CHECK_LANGUAGE=en|es|de|fr|zh the interface in that language, listing what
// is left untranslated; MAKE_EXAMPLES=<folder> writes the example files of the program.
// It ends with "RESULT: all correct" (exit code 0) or the number of failed checks.
#include "MainWindow.hpp"
#include "MachineDialog.hpp"
#include "QuoteDialog.hpp"
#include "DecimalSpinBox.hpp"
#include "Ribbon.hpp"
#include "CommandPalette.hpp"
#include "ShapeImport.hpp"
#include "PartLibrary.hpp"
#include "MachineCompare.hpp"
#include "PostDialog.hpp"
#include "MachineFinder.hpp"
#include "ManualDialog.hpp"
#include "CutTables.hpp"
#include "HelpDialog.hpp"
#include "Project.hpp"
#include "QuoteDialog.hpp"
#include "ManualText.hpp"
#include "AiModels.hpp"
#include "LocalAi.hpp"
#include "I18n.hpp"
#include <QPdfWriter>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QThread>
#include <atomic>
#include "MachineLink.hpp"
#include "ConnectionDialog.hpp"
#include "ProgramViewer.hpp"
#include "JobLog.hpp"
#include "JobDialog.hpp"
#include "Stock.hpp"
#include "SheetCompare.hpp"
#include "SheetZones.hpp"
#include "PartInfo.hpp"
#include "PartCheckDialog.hpp"
#include "ShieldDialog.hpp"
#include "PartEditor.hpp"
#include "View3D.hpp"
#include "BentPart.hpp"
#include "BendSheet.hpp"
#include "PartDrawings.hpp"
#include "Community.hpp"
#include <QTextBrowser>
#include "PressBrake.hpp"
#include "nestalis/io/DxfImport.hpp"
#include <QRadioButton>
#include "PartCanvas.hpp"
#include "PartGeometry.hpp"
#include <QCheckBox>
#include "PartIo.hpp"
#include "MachineCompare.hpp"
#include "nestalis/ProgramReader.hpp"
#include <QPlainTextEdit>
#include <QPushButton>
#include "nestalis/PostProcessor.hpp"
#include <QElapsedTimer>
#include <QDir>
#include <QStatusBar>
#include <random>
#include <QTcpServer>
#include <QTcpSocket>
#include <QSocketNotifier>
#ifndef _WIN32
#include <pty.h>
#include <termios.h>
#include <fcntl.h>
#include <unistd.h>
#endif
#include "ToggleSwitch.hpp"
#include "QuoteDialog.hpp"
#include <QSettings>
#include <QScrollBar>
#include <QCryptographicHash>
#include <QScrollArea>
#include <QTimer>
#include <functional>
#include "TimeChart.hpp"
#include <QPainter>
#include <QPainterPath>
#include <QFileInfo>
#include <QMenuBar>
#ifdef Q_OS_WIN
// Only this, not <windows.h>: its macros ("hyper", "small"…) clash with the names of the checks.
extern "C" __declspec (dllimport) std::intptr_t __stdcall SendMessageW (void *window, unsigned message, std::uintptr_t w, std::intptr_t l);
#endif
#include <QDialogButtonBox>
#include <QKeyEvent>
#include <QWhatsThis>
#include <QToolButton>
#include <QComboBox>
#include <algorithm>
#include "nestalis/io/DxfParser.hpp"
#include <QGraphicsSimpleTextItem>
#include "ManualLayout.hpp"
#include "NestView.hpp"
#include "I18n.hpp"
#include <QTabWidget>
#include <QMessageBox>
#include <QScreen>
#include <QStackedWidget>
#include <QTabBar>
#include <QLabel>
#include <QAbstractButton>
#include <QGroupBox>
#include <QLineEdit>
#include "Theme.hpp"
#include "PartIo.hpp"
#include <QFile>
#include <QGraphicsItem>
#include "nestalis/Config.hpp"
#include "nestalis/Geometry.hpp"

#include <QApplication>
#include <QDoubleSpinBox>
#include <QLabel>
#include <QSpinBox>
#include <QTableWidget>
#include <QDragEnterEvent>
#include <QEventLoop>
#include <QMimeData>
#include <QMouseEvent>
#include <QTimer>
#include <cstdio>

using namespace nestalis;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { ++fails; std::printf ("FAILED line %d: %s\n", __LINE__, #c); } } while (0)

static void pump (int ms = 50) { QEventLoop l; QTimer::singleShot (ms, &l, &QEventLoop::quit); l.exec (); }

/// A part of the built-in example, exactly as the parts list holds it.
static Part demoPart (const char *id)
{
   QFile f (":/examples/01 Assorted parts.svg");
   f.open (QIODevice::ReadOnly);
   for (const Part &p : PartIo::fromSvg (f.readAll ())) if (p.id == id) return p;
   std::printf ("part %s not found\n", id);
   std::abort ();
}
static QPoint viewPoint (NestView *v, QPointF scene) { return v->mapFromScene (scene); }
static QPointF itemCenter (NestView *v, const ManualLayout &L, int i)
{
   const SolutionItem &it = L.items ()[size_t (i)];
   // centre of the bbox in scene coords (sheet pitch is width * 1.06)
   const Box b = L.bounds (it.partIndex, it.rotationDeg);
   // the drawn item for index i carries data(0) == i; its scene position is the sheet origin + (tx, ty)
   for (QGraphicsItem *g : v->scene ()->items ())
      if (g->data (0).isValid () && g->data (0).toInt () == i)
         return g->pos () + QPointF ((b.min_x + b.max_x) / 2e4, (b.min_y + b.max_y) / 2e4);
   return QPointF ();
}
// Drags item i so that its bbox centre goes to scene point `to` (in mm, sheet 0 coords).
static void dragItem (NestView *v, const ManualLayout &L, int i, QPointF to)
{
   QWidget *vp = v->viewport ();
   const QPoint a = viewPoint (v, itemCenter (v, L, i)), b = viewPoint (v, to);
   auto send = [&] (QEvent::Type t, QPoint p, Qt::MouseButton btn, Qt::MouseButtons bs) {
      QMouseEvent e (t, p, vp->mapToGlobal (p), btn, bs, Qt::NoModifier); QApplication::sendEvent (vp, &e); };
   send (QEvent::MouseButtonPress, a, Qt::LeftButton, Qt::LeftButton);
   for (int k = 1; k <= 10; ++k) send (QEvent::MouseMove, a + (b - a) * k / 10, Qt::NoButton, Qt::LeftButton);
   send (QEvent::MouseButtonRelease, b, Qt::LeftButton, Qt::NoButton);
}
static bool dropFromList (NestView *v, int row, QPointF to)
{
   QWidget *vp = v->viewport ();
   QMimeData mime;
   mime.setData (NestView::kPartMime, QByteArray::number (row));
   const QPoint p = viewPoint (v, to);
   QDragEnterEvent enter (p, Qt::CopyAction, &mime, Qt::LeftButton, Qt::NoModifier);
   QApplication::sendEvent (vp, &enter);
   if (!enter.isAccepted ()) return false;
   QDragMoveEvent move (p, Qt::CopyAction, &mime, Qt::LeftButton, Qt::NoModifier);
   QApplication::sendEvent (vp, &move);
   QDropEvent drop (p, Qt::CopyAction, &mime, Qt::LeftButton, Qt::NoModifier);
   QApplication::sendEvent (vp, &drop);
   return drop.isAccepted ();
}
static Box placedBox (const ManualLayout &L, int i)
{
   const SolutionItem &it = L.items ()[size_t (i)];
   Box b = L.bounds (it.partIndex, it.rotationDeg);
   return Box {b.min_x + it.tx, b.min_y + it.ty, b.max_x + it.tx, b.max_y + it.ty};
}

static void realMachine (MainWindow &w)
{
   NestView *v = w.view ();
   // ---- postprocessors: one program per control
   {
      const MachineProfile keep = w.machine ();
      QDir ().mkpath ("posts");
      CHECK (w.saveProject ("project_connection.nestalis")); // the job as it is, to come back to it
      int written = 0;
      for (const auto &post : nestalis::PostProcessor::builtIns ()) {
         MachineProfile m = keep;
         m.post = QString::fromStdString (post.id);
         w.setMachine (m);
         const QString path = QString ("posts/program_%1.%2").arg (QString::fromStdString (post.id), QString::fromStdString (post.extension));
         CHECK (w.exportGcode (path));
         const QString first = post.filePerSheet ? QString ("posts/program_%1_chapa1.%2").arg (QString::fromStdString (post.id), QString::fromStdString (post.extension)) : path;
         QFile f (first);
         CHECK (f.open (QIODevice::ReadOnly) && f.size () > 1000);
         written += f.exists ();
      }
      std::printf ("postprocessors: %d programs written\n", written);
      QFile fanuc ("posts/program_fanuc.nc");
      CHECK (fanuc.open (QIODevice::ReadOnly) && fanuc.readAll ().startsWith ("%\nO1000\n"));
      // HP-GL: one file per sheet, the last one too
      QFile hpglLast (QString ("posts/program_hpgl_chapa%1.plt").arg (w.cutPlan ().size ()));
      CHECK (w.cutPlan ().size () > 1 && hpglLast.exists ());
      // Hypertherm: the control offsets the kerf, so its path is the part itself.
      QFile hyper ("posts/program_hypertherm.txt"), iso ("posts/program_iso.nc");
      CHECK (hyper.open (QIODevice::ReadOnly) && iso.open (QIODevice::ReadOnly));
      const QByteArray h = hyper.readAll (), i = iso.readAll ();
      CHECK (h.contains ("G41") && h.contains ("M07") && !i.contains ("G41\n"));
      // The dialog: the program of the job with the chosen postprocessor.
      PostDialog dlg (QString::fromStdString (keep.post.toStdString ()), [&] (const nestalis::PostProcessor &p) {
         const auto files = w.programs (p);
         return files.empty () ? QString () : QString::fromUtf8 (files.front ().second);
      }, &w);
      dlg.show ();
      CHECK (dlg.select ("fanuc"));
      pump (300);
      CHECK (dlg.previewText ().startsWith ("%\nO1000"));
      dlg.grab ().save ("ui_34_postprocessors.png");
      const int before = static_cast<int> (Posts::custom ().size ());
      const QString copy = dlg.duplicateShown ();
      CHECK (static_cast<int> (Posts::custom ().size ()) == before + 1 && !Posts::isBuiltIn (copy));
      CHECK (Posts::find (copy).name.find ("(copia)") != std::string::npos);
      dlg.close ();
      // A custom postprocessor travels in the project.
      MachineProfile m = keep;
      m.post = copy;
      w.setMachine (m);
      CHECK (w.saveProject ("project_post.nestalis"));
      std::vector<nestalis::PostProcessor> mine = Posts::custom ();
      mine.erase (std::remove_if (mine.begin (), mine.end (), [&] (const nestalis::PostProcessor &p) { return QString::fromStdString (p.id) == copy; }), mine.end ());
      Posts::setCustom (mine);
      CHECK (Posts::isBuiltIn (copy) == false && QString::fromStdString (Posts::find (copy).id) != copy);
      CHECK (w.newProject (true));
      CHECK (w.openProject ("project_post.nestalis"));
      CHECK (QString::fromStdString (Posts::find (copy).id) == copy && w.machine ().post == copy);
      mine.erase (std::remove_if (mine.begin (), mine.end (), [&] (const nestalis::PostProcessor &p) { return QString::fromStdString (p.id) == copy; }), mine.end ());
      Posts::setCustom (mine);
      CHECK (w.newProject (true));
      CHECK (w.openProject ("project_connection.nestalis"));
      w.setMachine (keep);
   }

   // ---- connection: the virtual GRBL machine
   {
      const MachineProfile keep = w.machine ();
      MachineProfile m = keep;
      m.post = "grbl-laser";
      w.setMachine (m);
      ConnectionDialog *d = w.showConnection ();
      GrblLink *link = w.machineLink ();
      d->setMode (ConnectionDialog::Virtual);
      d->setVirtualSpeed (2000);
      CHECK (d->connectNow ());
      pump (200);
      CHECK (link->isConnected ());
      CHECK (d->consoleText ().contains ("Grbl 1.1h"));
      bool done = false, ok = false;
      QString message;
      auto conn = QObject::connect (link, &GrblLink::finished, [&] (bool good, const QString &text) { done = true; ok = good; message = text; });
      CHECK (d->sendJob ());
      int holds = 0;
      bool shot = false;
      QElapsedTimer clock;
      clock.start ();
      while (!done && clock.elapsed () < 120000) {
         pump (50);
         if (link->state () == "Hold") {
            ++holds; // M0: next sheet loaded
            link->resume ();
         }
         if (!shot && link->acknowledged () > link->total () / 3 && v->liveHeadVisible ()) {
            shot = true;
            w.grab ().save ("ui_35_real_machine.png");
            d->grab ().save ("ui_36_connection.png");
         }
      }
      QObject::disconnect (conn);
      std::printf ("virtual machine: %s · %d of %d lines · %d sheet changes · %.1f s\n", qPrintable (message), link->acknowledged (), link->total (),
                   holds, clock.elapsed () / 1000.0);
      CHECK (done && ok);
      CHECK (link->acknowledged () == link->total () && link->total () > 1000);
      CHECK (holds >= 1 && holds >= static_cast<int> (w.cutPlan ().size ()) - 1); // a stop between each two sheets
      CHECK (std::hypot (link->position ().x (), link->position ().y ()) < 0.01); // back home
      // A program GRBL would refuse is not sent.
      MachineProfile f = keep;
      f.post = "fanuc";
      w.setMachine (f);
      QString problem;
      CHECK (!GrblLink::accepts (QString::fromUtf8 (w.programs (nestalis::PostProcessor::byId ("fanuc")).front ().second), &problem));
      std::printf ("fanuc on GRBL: %s\n", qPrintable (problem));
      CHECK (!d->sendJob ());
      CHECK (d->consoleText ().contains ("no es para GRBL"));
      // Stop in the middle.
      w.setMachine (m);
      done = false;
      conn = QObject::connect (link, &GrblLink::finished, [&] (bool good, const QString &text) { done = true; ok = good; message = text; });
      CHECK (d->sendJob ());
      pump (300);
      link->stop ();
      pump (100);
      QObject::disconnect (conn);
      CHECK (done && !ok && message.contains ("detenido"));
      link->disconnectFrom ();
      pump (50);
      CHECK (!v->liveHeadVisible ());

      // ---- the same over TCP: a server that is a virtual GRBL
      QTcpServer server;
      CHECK (server.listen (QHostAddress::LocalHost, 0));
      VirtualGrbl remote;
      remote.setSpeedup (2000);
      QTcpSocket *peer = nullptr;
      QObject::connect (&server, &QTcpServer::newConnection, [&] {
         peer = server.nextPendingConnection ();
         QString e;
         remote.open (&e);
         QObject::connect (peer, &QTcpSocket::readyRead, [&] { remote.write (peer->readAll ()); });
         QObject::connect (&remote, &Transport::received, peer, [&] (const QByteArray &data) { peer->write (data); });
      });
      d->setMode (ConnectionDialog::Network);
      d->setNetwork ("127.0.0.1", server.serverPort ());
      CHECK (d->connectNow ());
      done = false;
      conn = QObject::connect (link, &GrblLink::finished, [&] (bool good, const QString &text) { done = true; ok = good; message = text; });
      CHECK (link->send ("G21\nG90\nG0 X10 Y10\nG1 X60 Y10 F3000\nG1 X60 Y40\nG0 X0 Y0\n"));
      clock.restart ();
      while (!done && clock.elapsed () < 20000) pump (30);
      QObject::disconnect (conn);
      std::printf ("TCP: %s\n", qPrintable (message));
      CHECK (done && ok && remote.linesReceived () >= 6);
      link->disconnectFrom ();

#ifndef _WIN32
      // ---- and over a serial port: a pseudo-terminal with a virtual GRBL on the other end
      int master = -1, slave = -1;
      char name[128] = {0};
      CHECK (openpty (&master, &slave, name, nullptr, nullptr) == 0);
      {
         termios tio {};
         tcgetattr (master, &tio);
         cfmakeraw (&tio);
         tcsetattr (master, TCSANOW, &tio);
      }
      fcntl (master, F_SETFL, O_NONBLOCK);
      VirtualGrbl board;
      board.setSpeedup (2000);
      QString e;
      board.open (&e);
      QSocketNotifier notifier (master, QSocketNotifier::Read);
      QObject::connect (&notifier, &QSocketNotifier::activated, [&] {
         char buf[512];
         ssize_t n;
         while ((n = ::read (master, buf, sizeof buf)) > 0) board.write (QByteArray (buf, static_cast<int> (n)));
      });
      QObject::connect (&board, &Transport::received, [&] (const QByteArray &data) { if (::write (master, data.constData (), static_cast<size_t> (data.size ())) < 0) {} });
      d->setMode (ConnectionDialog::Serial);
      d->setSerial (QString::fromLatin1 (name), 115200);
      CHECK (d->connectNow ());
      done = false;
      conn = QObject::connect (link, &GrblLink::finished, [&] (bool good, const QString &text) { done = true; ok = good; message = text; });
      CHECK (link->send ("G21\nG90\nG0 X5 Y5\nG1 X25 Y5 F2000\nG2 X25 Y25 I0 J10\nG0 X0 Y0\n"));
      clock.restart ();
      while (!done && clock.elapsed () < 20000) pump (30);
      QObject::disconnect (conn);
      std::printf ("serial port (%s): %s\n", name, qPrintable (message));
      CHECK (done && ok && board.linesReceived () >= 6);
      link->disconnectFrom ();
      ::close (slave);
      ::close (master);
#endif

      // ---- the machine's folder
      QDir ().mkpath ("machine_folder");
      d->setMode (ConnectionDialog::Folder);
      d->setFolder (QDir ("machine_folder").absolutePath ());
      CHECK (d->connectNow ());
      CHECK (d->sendJob ());
      const QStringList files = QDir ("machine_folder").entryList ({"*.gcode"}, QDir::Files);
      std::printf ("folder: %s\n", qPrintable (files.join (", ")));
      CHECK (!files.isEmpty ());
      d->setMode (ConnectionDialog::Virtual);
      d->close ();
      w.setMachine (keep);
   }

}

// ---- the program viewer, sending a program from it, the time left, and the job log
static void viewerAndLog (MainWindow &w)
{
   ProgramViewer *pv = w.showProgramViewer ();
   pump (300);
   CHECK (pv->showJob ());
   pump (200);
   const auto &r = pv->result ();
   double cut = 0.0;
   int pierces = 0, loaded = 0;
   for (const auto &plan : w.cutPlan ()) {
      cut += plan.cutLength;
      pierces += plan.pierces;
      loaded += plan.pierces > 0;
   }
   std::printf ("viewer: %s · %d lines · cut %.1f m (plan %.1f m) · %zu pierces (plan %d) · %d sheets · %.0f s (plan %.0f s)\n",
                qPrintable (pv->name ()), r.lines, r.cutLength / 1000, cut / 1000, r.pierces.size (), pierces, r.sheets, r.seconds, w.jobSeconds ());
   CHECK (r.warnings.empty ());
   CHECK (std::abs (r.cutLength - cut) < cut * 0.002);
   CHECK (static_cast<int> (r.pierces.size ()) == pierces);
   CHECK (r.sheets == loaded);
   CHECK (pv->summaryText ().contains ("entiende el programa entero"));
   pv->grab ().save ("ui_37_viewer.png");
   // Clicking on a cut selects it and shows its line; clicking on a line selects its move.
   ProgramCanvas *canvas = pv->canvas ();
   QPoint hit (-1, -1);
   for (int y = 20; y < canvas->height () - 30 && hit.x () < 0; y += 3) {
      for (int x = 20; x < canvas->width () - 20; x += 3) {
         const int m = canvas->moveAt (QPointF (x, y));
         if (m >= 0 && r.moves[static_cast<size_t> (m)].kind == nestalis::ProgramMove::Cut) {
            hit = QPoint (x, y);
            break;
         }
      }
   }
   CHECK (hit.x () >= 0);
   {
      QMouseEvent press (QEvent::MouseButtonPress, hit, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
      QMouseEvent release (QEvent::MouseButtonRelease, hit, Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
      QApplication::sendEvent (canvas, &press);
      QApplication::sendEvent (canvas, &release);
   }
   CHECK (canvas->selected () >= 0);
   CHECK (canvas->selected () >= 0 && pv->currentLine () == r.moves[static_cast<size_t> (canvas->selected ())].line);
   const int line = r.moves[r.moves.size () / 2].line;
   pv->selectLine (line);
   CHECK (canvas->selected () >= 0 && r.moves[static_cast<size_t> (canvas->selected ())].line == line);
   // Playing: time goes on.
   pv->setTime (0.0);
   pv->setSpeed (r.seconds / 2.0);
   pv->play (true);
   pump (400);
   CHECK (pv->time () > 0.0);
   pump (300);
   pv->grab ().save ("ui_38_viewer_playing.png");
   pv->play (false);
   // Every postprocessor's program reads back the same as the generic one.
   int read = 0;
   CHECK (w.openProgram ("posts/program_iso.nc"));
   const double isoCut = pv->result ().cutLength;
   double essiCut = 0.0; // ESSI: one file per sheet, added up
   int essiFiles = 0;
   for (const QString &f : QDir ("posts").entryList (QDir::Files)) {
      if ((f.contains ("hpgl_chapa") && !f.contains ("chapa1.")) || f.endsWith (".dxf") || !f.startsWith ("program_")) {
         continue;
      }
      CHECK (w.openProgram (QDir ("posts").filePath (f)));
      pump (50);
      const auto &p = pv->result ();
      if (f.contains ("essi")) {
         CHECK (p.essi && p.warnings.empty ());
         essiCut += p.cutLength;
         ++essiFiles;
      } else if (!f.contains ("hpgl")) {
         if (std::abs (p.cutLength - isoCut) > isoCut * 0.002 || !p.warnings.empty ()) {
            std::printf ("FAILED viewer %s: cut %.1f, warnings %zu %s\n", qPrintable (f), p.cutLength, p.warnings.size (),
                         p.warnings.empty () ? "" : p.warnings.front ().c_str ());
            CHECK (false);
         }
      }
      read += 1;
      if (f.contains ("essi_chapa1")) {
         pv->grab ().save ("ui_110_viewer_essi.png");
      }
      if (f.contains ("fanuc")) {
         pv->grab ().save ("ui_39_viewer_fanuc.png");
      }
   }
   std::printf ("viewer: %d programs of the postprocessors read; ESSI, %d sheets, %.1f mm of cut (ISO %.1f)\n", read, essiFiles, essiCut, isoCut);
   CHECK (read >= 9);
   // The ESSI sheets add up to the job (the control offsets the kerf, and ESSI rounds to 0.1 mm).
   CHECK (essiFiles == static_cast<int> (w.cutPlan ().size ()) && std::abs (essiCut - isoCut) < isoCut * 0.006);
   // A program from elsewhere: inches, a code it does not know, outside the sheet.
   {
      QFile f ("foreign.nc");
      CHECK (f.open (QIODevice::WriteOnly));
      f.write ("%\n(otro programa)\nG20 G90\nG0 X1 Y1\nM3\nG1 X60 F100\nG73 X2\nG1 Y2\nM5\nM30\n%\n");
   }
   CHECK (w.openProgram ("foreign.nc"));
   const QString text = pv->summaryText ();
   std::printf ("viewer, foreign program: %s\n", qPrintable (QString (text).replace ('\n', " | ")));
   CHECK (pv->result ().inches && !pv->result ().warnings.empty ());
   CHECK (text.contains ("Se sale de la chapa") && text.contains ("G73"));

   // ---- sending a program from the viewer to the (virtual) machine, with the time left
   JobLog::save ({});
   ConnectionDialog *d = w.showConnection ();
   GrblLink *link = w.machineLink ();
   d->setMode (ConnectionDialog::Virtual);
   d->setVirtualSpeed (1);
   CHECK (d->connectNow ());
   pump (200);
   pv->showProgram ("G21 G90\nG0 X10 Y10\nM3 S1000\nG1 X60 F3000\nG1 Y60\nM5\nM0\nG0 X5 Y5\nM3\nG1 X25\nM5\nG0 X0 Y0\nM30\n", "test.nc");
   QString error;
   bool done = false, ok = false, sawJob = false, sawHold = false;
   auto conn = QObject::connect (link, &GrblLink::finished, [&] (bool good, const QString &) { done = true; ok = good; });
   CHECK (pv->send (&error));
   QElapsedTimer clock;
   clock.start ();
   QString jobLine, holdLine;
   while (!done && clock.elapsed () < 30000) {
      pump (100);
      const QString j = d->jobText ();
      if (!sawJob && j.contains ("quedan")) {
         sawJob = true;
         jobLine = j;
      }
      if (link->state () == "Hold") {
         pump (300);
         if (d->jobText ().contains ("carga la chapa 2")) {
            sawHold = true;
            holdLine = d->jobText ();
            d->grab ().save ("ui_40_connection_sheet_change.png");
         }
         link->resume ();
      }
   }
   QObject::disconnect (conn);
   std::printf ("time left: %s\nsheet change: %s\n", qPrintable (jobLine), qPrintable (holdLine));
   CHECK (done && ok && sawJob && sawHold);
   CHECK (d->jobText ().contains ("terminado"));
   // Not GRBL: refused before sending. Not connected: said so.
   CHECK (!d->sendProgram ("IN;SP1;PU0,0;PD40,0;", "x.plt", &error) && error.contains ("HP-GL"));
   link->disconnectFrom ();
   pump (50);
   CHECK (!d->sendProgram ("G0 X1\n", "y.nc", &error) && error.contains ("Conecta"));
   d->close ();

   // ---- the job log: the run above, an export, a folder
   CHECK (w.exportGcode ("log_test.nc"));
   QDir ().mkpath ("log_folder");
   QString err;
   CHECK (!w.writeProgramsTo (QDir ("log_folder").absolutePath (), &err).isEmpty ());
   const auto records = JobLog::load ();
   CHECK (records.size () == 3);
   if (records.size () == 3) {
      CHECK (records[0].job == "test" && records[0].done && records[0].result == "Terminado" && records[0].destination.contains ("virtual"));
      CHECK (records[1].result == "Exportado" && records[1].sheets == loaded && records[1].seconds > 0 && records[1].cost > 0);
      CHECK (records[2].destination.startsWith ("Carpeta"));
   }
   JobRecord stopped = records.empty () ? JobRecord () : records[1];
   stopped.when = stopped.when.addMonths (-1);
   stopped.done = false;
   stopped.result = "Parado en la línea 12";
   JobLog::append (stopped);
   JobLogDialog *log = w.showJobLog ();
   pump (200);
   CHECK (log->shownCount () == 4);
   std::printf ("log: %s\n", qPrintable (log->totalsText ()));
   CHECK (log->totalsText ().contains ("sin terminar"));
   log->grab ().save ("ui_41_log.png");
   log->setMonth (1); // the newest month
   CHECK (log->shownCount () == 3);
   log->setMonth (0);
   log->setFilter ("virtual");
   CHECK (log->shownCount () == 1);
   log->setFilter ("");
   CHECK (log->exportCsv ("log.csv"));
   QFile csv ("log.csv");
   CHECK (csv.open (QIODevice::ReadOnly));
   const QString csvText = QString::fromUtf8 (csv.readAll ());
   CHECK (csvText.contains ("Fecha;Hora;OT;Cliente;Trabajo") && csvText.contains ("Terminado") && csvText.count ('\n') == 5);
   log->close ();
   pv->close ();
}

// ---- the workshop: job data, the machine's folder and names, DXF for controls with their own CAM,
// machines of the workshop
static void workshop (MainWindow &w)
{
   const MachineProfile keep = w.machine ();
   JobLog::save ({});
   MachineDialog::setShopMachines ({});
   JobInfo info;
   info.order = "2024-118";
   info.customer = QString::fromUtf8 ("Talleres García");
   info.due = QDate (2026, 12, 4);
   info.notes = QString::fromUtf8 ("Proteger la cara vista con film. Las piezas pequeñas van en la caja azul.");
   w.setJobInfo (info);
   {
      JobDialog dlg (info, "project", &w);
      dlg.show ();
      pump (100);
      dlg.grab ().save ("ui_43_job_details.png");
      CHECK (dlg.job () == info);
   }
   // The program says whose job it is.
   const auto progs = w.programs (nestalis::PostProcessor::byId ("iso"));
   CHECK (!progs.empty () && QString::fromUtf8 (progs.front ().second).left (200).contains ("OT 2024-118 - Talleres Garcia"));

   // The machine's folder, its names and the work sheet.
   QDir ("shop_folder").removeRecursively ();
   QDir ().mkpath ("shop_folder");
   MachineProfile m = keep;
   m.post = "iso";
   m.folder = QDir ("shop_folder").absolutePath ();
   m.names = "{ot}_{cliente}_{espesor}";
   m.sheetPdf = true;
   w.setMachine (m);
   QString error;
   QStringList files = w.sendToMachine (m.folder, &error, false);
   std::printf ("send to the machine: %s\n", qPrintable (QStringList (files).replaceInStrings (m.folder + "/", "").join (", ")));
   CHECK (files.size () == 2);
   CHECK (QFileInfo::exists ("shop_folder/2024-118_Talleres_Garcia_2mm.nc"));
   CHECK (QFileInfo ("shop_folder/2024-118_Talleres_Garcia_2mm_hoja_de_taller.pdf").size () > 10000);
   QStringList clash;
   CHECK (w.sendToMachine (m.folder, &error, false, &clash).isEmpty () && clash.size () == 1);
   CHECK (w.sendToMachine (m.folder, &error, true).size () == 2);
   // Old controls: 8 characters; one program per sheet: the sheet number at the end.
   m.shortNames = true;
   m.sheetPdf = false;
   m.post = "hpgl";
   w.setMachine (m);
   files = w.sendToMachine (m.folder, &error, false);
   std::printf ("short names: %s\n", qPrintable (QStringList (files).replaceInStrings (m.folder + "/", "").join (", ")));
   CHECK (files.size () >= 2 && QFileInfo (files.front ()).fileName () == "20241181.plt");
   // DXF for controls that do their own lead-ins: one drawing per sheet, which the viewer reads.
   m.shortNames = false;
   m.post = "dxf";
   m.names = "{trabajo}";
   w.setMachine (m);
   files = w.sendToMachine (m.folder, &error, false);
   std::printf ("dxf: %s\n", qPrintable (QStringList (files).replaceInStrings (m.folder + "/", "").join (", ")));
   int sheets = 0;
   for (const auto &plan : w.cutPlan ()) {
      sheets += plan.contours.empty () ? 0 : 1;
   }
   CHECK (static_cast<int> (files.size ()) == sheets);
   if (!files.isEmpty ()) {
      ProgramViewer *pv = w.showProgramViewer ();
      CHECK (w.openProgram (files.front ()));
      pump (100);
      CHECK (pv->result ().dxf && pv->result ().cutLength > 1000 && pv->result ().warnings.empty ());
      pv->grab ().save ("ui_44_viewer_dxf.png");
      pv->close ();
   }
   // The log has the work order.
   const auto records = JobLog::load ();
   CHECK (!records.empty () && records.back ().order == "2024-118" && records.back ().customer == QString::fromUtf8 ("Talleres García"));

   // Machines of the workshop: saved with a name, chosen again with all their settings.
   {
      m.post = "fanuc";
      MachineDialog dlg (m, &w);
      dlg.saveToShop (QString::fromUtf8 ("Láser 1"));
      CHECK (MachineDialog::shopMachines ().size () == 1);
      dlg.show ();
      pump (100);
      dlg.grab ().save ("ui_42_machine_workshop.png");
   }
   {
      MachineDialog dlg (keep, &w);
      CHECK (dlg.choose (QString::fromUtf8 ("Láser 1")));
      const MachineProfile p = dlg.profile ();
      CHECK (p.name == QString::fromUtf8 ("Láser 1") && p.post == "fanuc" && p.folder == m.folder);
   }
   const auto compared = w.compareMachines ();
   CHECK (std::any_of (compared.begin (), compared.end (), [] (const MachineResult &r) { return r.machine.name == QString::fromUtf8 ("Láser 1"); }));

   // The job data travel with the project.
   CHECK (w.saveProject ("project_shop.nestalis"));
   w.newProject (true);
   CHECK (w.jobInfo ().isEmpty ());
   CHECK (w.openProject ("project_shop.nestalis"));
   CHECK (w.jobInfo () == info);
   CHECK (w.exportWorkSheet ("shop_sheet.pdf"));
   w.setJobInfo (JobInfo ());
   w.setMachine (keep);
   MachineDialog::setShopMachines ({});
}

// The bent part examples: flat patterns of 2 mm steel with their bend lines and angles, as a DXF
// and as a nested job, to try the 3D view, the bending checks (F8), the bending sheet and the quote.
static std::vector<nestalis::Part> bentExampleParts ()
{
   using namespace nestalis;
   BendSettings s;
   s.thickness = 2.0;
   s.innerRadius = 2.0;
   s.kFactor = 0.33;
   const i64 S = Config::SCALE;
   auto u = [S] (double mm) { return static_cast<i64> (std::llround (mm * S)); };
   auto rect = [&] (double x, double y, double w, double h) { return Ring {{u (x), u (y)}, {u (x + w), u (y)}, {u (x + w), u (y + h)}, {u (x), u (y + h)}}; };
   auto circle = [&] (double cx, double cy, double d) {
      Ring r;
      for (int k = 0; k < 48; ++k) {
         const double a = -2.0 * M_PI * k / 48.0;
         r.push_back ({u (cx + d / 2.0 * std::cos (a)), u (cy + d / 2.0 * std::sin (a))});
      }
      return r;
   };
   auto line = [&] (double x0, double y0, double x1, double y1) { return Ring {{u (x0), u (y0)}, {u (x1), u (y1)}}; };
   auto profile = [&] (const char *name, std::vector<double> legs, std::vector<double> angles, double depth, int copies) {
      Profile p;
      p.legs = std::move (legs);
      p.angles = std::move (angles);
      p.depth = depth;
      FlatPattern f = developProfile (p, s, name);
      f.part.copies = copies;
      return f;
   };
   std::vector<Part> parts;
   parts.push_back (profile ("Angle 50x30", {50, 30}, {90}, 200, 6).part);
   {
      FlatPattern f = profile ("Channel 30x60x30 with holes", {30, 60, 30}, {90, 90}, 300, 4);
      addLegHoles (f, 1, 9.0, 4, 30.0);
      parts.push_back (f.part);
   }
   parts.push_back (profile ("Z bracket 25x40x25", {25, 40, 25}, {90, -90}, 120, 6).part);
   parts.push_back (profile ("Hat 20x30x40", {20, 30, 40, 30, 20}, {90, -90, -90, 90}, 250, 2).part);
   parts.push_back (profile ("Drip edge 135 deg", {15, 50, 30}, {135, -90}, 400, 3).part);
   {
      FlatPattern f = developTray (300, 200, 40, 0.5, true, s, "Tray 300x200x40");
      f.part.copies = 1;
      parts.push_back (f.part);
   }
   {
      // A plate with a flange bent down and a hole too near its bend: F8 points it out.
      Part p;
      p.id = "Plate - hole too near the bend (F8)";
      p.copies = 2;
      p.shape.outer = rect (0, 0, 160, 100);
      p.shape.holes = {circle (40, 50, 12), circle (95, 50, 12), circle (133, 50, 8)};
      p.marks = {line (140, 0, 140, 100)};
      p.bendAngles = {-90.0};
      parts.push_back (p);
   }
   {
      // A gusset: a bend at 45 degrees across a corner, and a line only engraved (an angle of 0).
      Part p;
      p.id = "Gusset with a marking line";
      p.copies = 4;
      p.shape.outer = Ring {{u (0), u (0)}, {u (120), u (0)}, {u (120), u (40)}, {u (40), u (120)}, {u (0), u (120)}};
      p.shape.holes = {circle (25, 25, 10)};
      p.marks = {line (120, 25, 25, 120), line (10, 60, 50, 60)};
      p.bendAngles = {45.0, 0.0};
      parts.push_back (p);
   }
   for (Part &p : parts) {
      Geometry::normalize (p.shape);
   }
   return parts;
}

static void makeBentExamples (MainWindow &w, const QString &out)
{
   const std::vector<nestalis::Part> parts = bentExampleParts ();
   QFile dxf (out + "/05 Bent parts (flat patterns).dxf");
   const std::string data = nestalis::flatPatternsDxf (parts);
   CHECK (dxf.open (QIODevice::WriteOnly) && dxf.write (data.data (), qint64 (data.size ())) == qint64 (data.size ()));
   dxf.close ();
   CHECK (w.newProject (true));
   w.setSheetSize (1000, 600);
   w.addParts (parts, "bent");
   w.setOptimiseSeconds (2);
   bool done = false;
   auto conn = QObject::connect (&w, &MainWindow::nestingFinished, [&] { done = true; });
   w.startNesting ();
   for (int k = 0; k < 2400 && !done; ++k) pump (50);
   QObject::disconnect (conn);
   JobInfo info;
   info.order = "2026-002";
   info.customer = QString::fromUtf8 ("Example customer");
   info.name = QString::fromUtf8 ("Bent parts");
   info.notes = QString::fromUtf8 ("Nestalis example: flat patterns of 2 mm steel with their bend lines and angles. "
                                   "Try Part details (3D), Check the parts (F8), File › Bending sheet (PDF), the quote with a price per bend, "
                                   "or open a part in the editor and press See in 3D.");
   w.setJobInfo (info);
   CHECK (done && w.saveProject (out + "/06 Bent parts nested job.nestalis"));
}

// ---- the examples are files; DNC over a serial cable
static void examplesAndDnc (MainWindow &w)
{
   const QString folder = MainWindow::examplesFolder ();
   const QStringList files = QDir (folder).entryList (QDir::Files, QDir::Name);
   std::printf ("examples in %s: %s\n", qPrintable (folder), qPrintable (files.join (" | ")));
   const QStringList ours {"01 Assorted parts.svg", "02 Complete nested job.nestalis", "03 Parts from a CAD drawing.dxf", "04 CNC program for the viewer.nc",
                           "05 Bent parts (flat patterns).dxf", "06 Bent parts nested job.nestalis"};
   CHECK (std::all_of (ours.begin (), ours.end (), [&] (const QString &f) { return files.contains (f); }));
   // One that is deleted comes back.
   QFile::remove (QDir (folder).filePath (files.value (0)));
   MainWindow::examplesFolder ();
   CHECK (QFileInfo::exists (QDir (folder).filePath (files.value (0))));
   // The parts, a whole job, a DXF and a program: each opened as a file.
   w.newProject (true);
   pump (100);
   w.grab ().save ("ui_45_no_parts.png");
   if (auto *rb = w.findChild<Ribbon *> ()) {
      std::printf ("ribbon: %d px of %d\n", rb->sizeHint ().width (), rb->width ());
   }
   CHECK (w.loadSvgFile (QDir (folder).filePath ("01 Assorted parts.svg")));
   std::printf ("example 1: %d part types\n", w.partTypes ());
   CHECK (w.partTypes () == 42);
   w.newProject (true);
   CHECK (w.loadSvgFile (QDir (folder).filePath ("02 Complete nested job.nestalis")));
   pump (200);
   CHECK (w.jobInfo ().order == "2026-001" && w.manualLayout ().items ().size () == 486);
   std::printf ("example 2: %zu parts placed, WO %s\n", w.manualLayout ().items ().size (), qPrintable (w.jobInfo ().order));
   w.grab ().save ("ui_46_example_job.png");
   w.newProject (true);
   CHECK (w.loadSvgFile (QDir (folder).filePath ("03 Parts from a CAD drawing.dxf")));
   CHECK (w.partTypes () > 3);
   CHECK (w.loadSvgFile (QDir (folder).filePath ("04 CNC program for the viewer.nc")));
   ProgramViewer *pv = w.showProgramViewer ();
   pump (100);
   CHECK (pv->result ().warnings.empty () && pv->result ().sheets == 5);
   pv->close ();
   w.newProject (true);
   CHECK (w.loadSvgFile (QDir (folder).filePath ("02 Complete nested job.nestalis")));
   pump (200);

#ifndef _WIN32
   // ---- DNC: a pseudo-terminal plays an industrial control that asks for the program (XON),
   // stops it halfway (XOFF) and lets it go on.
   {
      int master = -1, slave = -1;
      char name[256] = {};
      CHECK (openpty (&master, &slave, name, nullptr, nullptr) == 0);
      {
         termios tio {};
         tcgetattr (master, &tio);
         cfmakeraw (&tio);
         tcsetattr (master, TCSANOW, &tio);
      }
      fcntl (master, F_SETFL, O_NONBLOCK);
      ConnectionDialog *d = w.showConnection ();
      d->setMode (ConnectionDialog::Dnc);
      d->setDnc (QString::fromLatin1 (name), 9600, "7E2", true);
      CHECK (d->connectNow ());
      QString text = QString::fromUtf8 ("%\nO2001 (pieza de prueba, con acentos: ñ á)\n");
      for (int i = 0; i < 150; ++i) {
         text += QString ("N%1 G01 X%2 Y%3\n").arg ((i + 1) * 10).arg (i * 1.5).arg (i * 0.5);
      }
      text += "M30\n%\n";
      ProgramViewer *viewer = w.showProgramViewer ();
      viewer->showProgram (text, "dnc.nc");
      JobLog::save ({});
      QString error;
      CHECK (viewer->send (&error));
      DncLink *dnc = d->dncLink ();
      QByteArray got;
      auto readAll = [&] {
         char buf[4096];
         for (;;) {
            const ssize_t n = ::read (master, buf, sizeof buf);
            if (n <= 0) break;
            got.append (buf, static_cast<int> (n));
         }
      };
      pump (300);
      readAll ();
      CHECK (got.isEmpty () && dnc->waitingForRequest ()); // waits for the control
      d->grab ().save ("ui_47_dnc_waiting.png");
      const char xon = 0x11, xoff = 0x13;
      CHECK (::write (master, &xon, 1) == 1);
      for (int k = 0; k < 40 && got.size () < 800; ++k) {
         pump (25);
         readAll ();
      }
      CHECK (::write (master, &xoff, 1) == 1);
      pump (150);
      readAll ();
      const int atHold = dnc->sentBytes ();
      pump (400);
      readAll ();
      std::printf ("dnc: %d bytes when stopped, %d after 0.4 s of XOFF, %d in all\n", atHold, dnc->sentBytes (), dnc->totalBytes ());
      CHECK (dnc->held () && dnc->sentBytes () == atHold && atHold < dnc->totalBytes ());
      CHECK (::write (master, &xon, 1) == 1);
      for (int k = 0; k < 400 && dnc->sending (); ++k) {
         pump (25);
         readAll ();
      }
      pump (100);
      readAll ();
      const QByteArray expected = DncLink::prepare (text, true, true);
      CHECK (!dnc->sending () && got == expected);
      CHECK (got.startsWith ("%\r\nO2001 (pieza de prueba, con acentos: n a)\r\n") && got.endsWith ("M30\r\n%\r\n"));
      const auto records = JobLog::load ();
      CHECK (records.size () == 1 && records[0].result == "Enviado por cable" && records[0].destination.startsWith ("DNC"));
      d->grab ().save ("ui_48_dnc_sent.png");
      // A DXF does not go down the cable.
      CHECK (!d->sendProgram ("0\nSECTION\n2\nENTITIES\n0\nENDSEC\n0\nEOF\n", "x.dxf", &error) && error.contains ("DXF"));
      dnc->disconnectFrom ();
      d->setMode (ConnectionDialog::Virtual);
      d->close ();
      viewer->close ();
      ::close (slave);
      ::close (master);
   }
#endif
}

// ---- the stock of sheets and remnants; parts that keep their grain direction
static void stockAndGrain (MainWindow &w)
{
   // The example job is open: 5 sheets, a remnant on the last one.
   Stock::save ({});
   StockDialog *sd = w.showStock ();
   pump (100);
   StockItem sheet;
   sheet.material = Quoting::loadSettings ().material.name;
   sheet.thickness = Quoting::loadSettings ().material.thickness;
   sheet.width = 1000;
   sheet.height = 600;
   sheet.quantity = 3;
   sheet.location = QString::fromUtf8 ("Estantería 2");
   CHECK (sd->addItem (sheet));
   CHECK (sd->keepRemnant ());
   auto items = Stock::load ();
   std::printf ("stock: %s\n", qPrintable (QString (sd->totalsText ()).replace ('\n', " | ")));
   CHECK (items.size () == 2 && items[1].remnant && std::abs (items[1].width - 467) < 2 && items[1].note.contains ("2026-001"));
   // The job takes 5 sheets; there were 3: all gone, and it says so.
   sd->selectItem (0);
   CHECK (sd->takeJobSheets ());
   items = Stock::load ();
   CHECK (items.size () == 1 && items[0].remnant);
   CHECK (sd->totalsText ().contains ("solo había 3"));
   sd->addItem (sheet);
   sd->setOnlyThisMaterial (true);
   pump (100);
   sd->grab ().save ("ui_49_stock.png");
   // Using the remnant: the job's sheet takes its size.
   items = Stock::load ();
   int remnant = -1;
   for (size_t i = 0; i < items.size (); ++i) {
      if (items[i].remnant) remnant = static_cast<int> (i);
   }
   sd->selectItem (remnant);
   CHECK (sd->useSelected ());
   pump (100);
   const auto box = w.manualLayout ().sheetBox ();
   std::printf ("sheet after using the remnant: %.0f x %.0f\n", (box.max_x - box.min_x) / 1e4, (box.max_y - box.min_y) / 1e4);
   CHECK (std::abs ((box.max_x - box.min_x) / 1e4 - items[static_cast<size_t> (remnant)].width) < 1);
   sd->close ();
   Stock::save ({});
   w.useStockItem (sheet); // back to 1000 x 600

   // ---- grain direction: a part along the grain only, another as drawn
   w.newProject (true);
   CHECK (w.loadSvgFile (QDir (MainWindow::examplesFolder ()).filePath ("01 Assorted parts.svg")));
   w.setPartRotations (0, {0.0, 180.0});
   w.setPartRotations (1, {0.0});
   CHECK (w.partList ()[0].rotations.size () == 2 && w.partList ()[1].rotations.size () == 1);
   const std::string grainId = w.partList ()[0].id, drawnId = w.partList ()[1].id;
   bool done = false;
   auto conn = QObject::connect (&w, &MainWindow::nestingFinished, [&] { done = true; });
   w.setOptimiseSeconds (0);
   w.startNesting ();
   for (int k = 0; k < 1200 && !done; ++k) pump (50);
   QObject::disconnect (conn);
   CHECK (done);
   const ManualLayout &L = w.manualLayout ();
   int grain = 0, drawn = 0, wrong = 0;
   for (const auto &it : L.items ()) {
      const std::string &id = L.parts ()[static_cast<size_t> (it.partIndex)].id;
      if (id == grainId) {
         ++grain;
         wrong += !(it.rotationDeg == 0.0 || it.rotationDeg == 180.0);
      } else if (id == drawnId) {
         ++drawn;
         wrong += it.rotationDeg != 0.0;
      }
   }
   std::printf ("grain: %d parts along it, %d not turned, %d turned wrong, %zu placed\n", grain, drawn, wrong, L.items ().size ());
   CHECK (grain > 0 && drawn > 0 && wrong == 0 && L.items ().size () == 486);
   // In manual mode R keeps to the rule: a part as drawn does not turn.
   w.setManualMode (true);
   pump (100);
   for (size_t i = 0; i < L.items ().size (); ++i) {
      if (L.parts ()[static_cast<size_t> (L.items ()[i].partIndex)].id == drawnId) {
         ManualLayout &ML = w.manualLayout ();
         dragItem (w.view (), ML, static_cast<int> (i), itemCenter (w.view (), ML, static_cast<int> (i))); // a click: selects it
         QKeyEvent r (QEvent::KeyPress, Qt::Key_R, Qt::NoModifier, "r");
         QApplication::sendEvent (w.view (), &r);
         CHECK (L.items ()[i].rotationDeg == 0.0);
         break;
      }
   }
   w.setManualMode (false);
   // The rule travels in the parts list (SVG) and in the project.
   const auto again = PartIo::fromSvg (PartIo::toSvg (w.partList ()));
   CHECK (again.size () == w.partList ().size () && again[0].rotations == std::vector<double> ({0.0, 180.0}) && again[1].rotations == std::vector<double> ({0.0}));
   CHECK (w.saveProject ("rolling.nestalis"));
   w.newProject (true);
   CHECK (w.openProject ("rolling.nestalis"));
   CHECK (w.partList ()[0].rotations.size () == 2 && w.partList ()[1].rotations.size () == 1);
   w.grab ().save ("ui_50_rolling.png");
}

// ---- the library: many shapes, groups, search, "My parts", "Add and continue"
static void libraryMore (MainWindow &w)
{
   for (auto *b : w.findChildren<QPushButton *> ()) {
      CHECK (!b->toolTip ().contains ("Cambiar a tema")); // the theme is in the ribbon only
   }
   auto make = [] (const char *id, std::vector<std::pair<const char *, double>> set = {}) {
      for (const auto &shape : PartLibrary::shapes ()) {
         if (std::string (shape.id) == id) {
            std::vector<double> v;
            for (const auto &p : shape.params) {
               double x = p.value;
               for (const auto &kv : set) {
                  if (std::string (kv.first) == p.key) x = kv.second;
               }
               v.push_back (x);
            }
            return PartLibrary::make (shape, v, "x", 1);
         }
      }
      return Part {};
   };
   CHECK (PartLibrary::shapes ().size () >= 40);
   CHECK (make ("rect_holes").shape.holes.size () == 12);
   CHECK (make ("slot_plate").shape.holes.size () == 4);
   CHECK (make ("frame").shape.holes.size () == 1);
   CHECK (make ("perforated").shape.holes.size () > 150);
   CHECK (make ("split_washer").shape.holes.empty () && !make ("split_washer").shape.IsPolygonEmpty ()); // open: a C
   CHECK (make ("crescent").shape.holes.empty () && !make ("crescent").shape.IsPolygonEmpty ());
   CHECK (make ("spoked").shape.holes.size () == 6); // 5 windows and the shaft
   std::printf ("keyway: %zu holes, %zu vertices (washer %zu)\n", make ("keyed").shape.holes.size (), make ("keyed").shape.holes.empty () ? 0 : make ("keyed").shape.holes[0].size (), make ("washer").shape.holes.empty () ? 0 : make ("washer").shape.holes[0].size ());
   CHECK (make ("keyed").shape.holes.size () == 1 && make ("keyed").shape.holes[0].size () > make ("washer").shape.holes[0].size () / 2);
   CHECK (make ("square_flange").shape.holes.size () == 5 && make ("oval_flange").shape.holes.size () == 3 && make ("lug").shape.holes.size () == 1);
   {
      // Sprocket 18 teeth, 1/2": outside Ø about p (0.6 + cot (π/z)) = 79.6 mm.
      const Part sp = make ("sprocket");
      const Box b = Geometry::boundingBox (sp.shape.outer);
      std::printf ("sprocket: %.1f mm, %zu holes\n", (b.max_x - b.min_x) * Config::invSCALE (), sp.shape.holes.size ());
      CHECK (std::abs ((b.max_x - b.min_x) * Config::invSCALE () - 79.6) < 3.0 && sp.shape.holes.size () == 1);
      // Rack: 200 mm, module 2 -> 31 teeth of 6.28 mm.
      const Box r = Geometry::boundingBox (make ("rack").shape.outer);
      CHECK (std::abs ((r.max_x - r.min_x) * Config::invSCALE () - 31 * 3.14159265 * 2) < 0.1);
   }
   // Every shape, small or big, still makes a valid part with its defaults scaled up.
   int valid = 0;
   for (const auto &shape : PartLibrary::shapes ()) {
      std::vector<double> v;
      for (const auto &p : shape.params) v.push_back (p.value);
      const Part p = PartLibrary::make (shape, v, "x", 1);
      valid += !p.shape.IsPolygonEmpty () && Geometry::area (p.shape) > 0;
   }
   std::printf ("library: %zu shapes, %d valid with their starting values\n", PartLibrary::shapes ().size (), valid);
   CHECK (valid == static_cast<int> (PartLibrary::shapes ().size ()));

   // "Mis piezas": a part of the list kept for any job.
   PartLibrary::setMyParts ({});
   CHECK (!w.partList ().empty ());
   Part mine = w.partList ().front ();
   mine.id = "soporte_propio";
   CHECK (PartLibrary::addMyPart (mine) && PartLibrary::addMyPart (mine)); // twice: still one
   CHECK (PartLibrary::myParts ().size () == 1);
   PartLibraryDialog dlg (&w);
   QObject::connect (&dlg, &PartLibraryDialog::added, &w, [&w] (const Part &p) { w.addParts ({p}, "library"); });
   dlg.show ();
   pump (100);
   const int all = dlg.visibleShapes ();
   CHECK (all == static_cast<int> (PartLibrary::shapes ().size ()) + 1);
   dlg.setSearch ("brida"); // the interface of the checks is in Spanish
   pump (20);
   std::printf ("search “flange”: %d shapes\n", dlg.visibleShapes ());
   CHECK (dlg.visibleShapes () >= 3 && dlg.visibleShapes () < 8);
   dlg.setSearch ("ENGRANAJE cremallera");
   CHECK (dlg.visibleShapes () == 1);
   dlg.setSearch ("");
   CHECK (dlg.visibleShapes () == all);
   CHECK (dlg.selectMyPart ("soporte_propio"));
   pump (50);
   CHECK (dlg.part ().id == "soporte_propio" && Geometry::area (dlg.part ().shape) == Geometry::area (mine.shape));
   // "Add and continue": into the list, the dialog stays open.
   const int rows = w.partTypes ();
   for (auto *b : dlg.findChildren<QPushButton *> ()) {
      if (b->text () == QString::fromUtf8 ("Añadir y seguir")) b->click ();
   }
   dlg.selectShape ("sprocket");
   pump (50);
   for (auto *b : dlg.findChildren<QPushButton *> ()) {
      if (b->text () == QString::fromUtf8 ("Añadir y seguir")) b->click ();
   }
   pump (50);
   std::printf ("add and continue: %d -> %d parts in the list\n", rows, w.partTypes ());
   CHECK (w.partTypes () == rows + 2 && dlg.isVisible ());
   dlg.selectShape ("spoked");
   pump (100);
   dlg.grab ().save ("ui_51_library.png");
   dlg.close ();
   PartLibrary::setMyParts ({});
}

// ---- the interface in another language: screenshots and the texts left in Spanish
static QStringList spanishLeft;
static void collectTexts (QWidget *root, const QString &where)
{
   // Words that only Spanish has: whatever shows them was not translated.
   static const QRegularExpression es (QString::fromUtf8 ("[ñáíóú¿¡]|\\b(chapa|chapas|pieza|piezas|retal|corte|máquina|agujero|guardar|abrir|el|la|los|las|del|de la|con|sin|para|una)\\b"),
                                       QRegularExpression::CaseInsensitiveOption | QRegularExpression::UseUnicodePropertiesOption);
   // French has accents and "la" too, and German has "Los" (a batch): for them, only what is
   // Spanish and nothing else.
   static const QRegularExpression esStrict (QString::fromUtf8 ("[ñ¿¡]|\\b(chapa|chapas|pieza|piezas|retal|máquina|agujero|guardar|abrir|las|del|para|una)\\b"),
                                             QRegularExpression::CaseInsensitiveOption | QRegularExpression::UseUnicodePropertiesOption);
   const bool strict = I18n::current () == QLatin1String ("fr") || I18n::current () == QLatin1String ("de");
   auto check = [&] (const QString &text, const char *kind) {
      QString plain = text;
      plain.remove (QRegularExpression ("<[^>]*>"));
      for (const auto &l : I18n::languages ()) plain.remove (l.name); // their own names, on purpose
      plain.remove (QRegularExpression ("\\bDel\\b")); // the key, not the Spanish word
      if (!plain.trimmed ().isEmpty () && (strict ? esStrict : es).match (plain).hasMatch ()) {
         spanishLeft << QString ("%1 · %2: %3").arg (where, kind, plain.simplified ().left (110));
      }
   };
   QList<QWidget *> all = root->findChildren<QWidget *> ();
   all.prepend (root);
   for (QWidget *wd : all) {
      if (!wd->isVisibleTo (root) && wd != root) continue;
      if (auto *l = qobject_cast<QLabel *> (wd)) check (l->text (), "label");
      if (auto *b = qobject_cast<QAbstractButton *> (wd)) check (b->text (), "button");
      if (auto *g = qobject_cast<QGroupBox *> (wd)) check (g->title (), "group");
      if (auto *e = qobject_cast<QLineEdit *> (wd)) check (e->placeholderText (), "field");
      if (auto *c = qobject_cast<QComboBox *> (wd)) for (int i = 0; i < c->count (); ++i) check (c->itemText (i), "list");
      if (auto *t = qobject_cast<QTabWidget *> (wd)) for (int i = 0; i < t->count (); ++i) check (t->tabText (i), "pestaña");
      if (auto *t = qobject_cast<QTabBar *> (wd)) for (int i = 0; i < t->count (); ++i) check (t->tabText (i), "pestaña");
      check (wd->toolTip (), "tooltip");
      check (wd->windowTitle (), "title");
      for (QAction *a : wd->actions ()) {
         check (a->text (), "action");
         check (a->toolTip (), "action tooltip");
         if (a->menu ()) for (QAction *m : a->menu ()->actions ()) { check (m->text (), "menu"); }
      }
   }
}

// The same help in every window: the «?» of the title bar and F1 open the manual at the window's
// topic (the «?» did nothing), and a window with a topic and the usual buttons has «Help».
static void sameHelp (QWidget *root, const QString &where)
{
   auto *dialog = qobject_cast<QDialog *> (root);
   if (!dialog || root->window () != root || qobject_cast<HelpDialog *> (root)) {
      return;
   }
   const QString topic = HelpDialog::topicOf (root);
   auto *button = root->findChild<QPushButton *> (QStringLiteral ("helpButton"));
   bool box = false;
   for (QDialogButtonBox *b : root->findChildren<QDialogButtonBox *> ()) {
      box = box || (b->window () == root && b->isVisible ());
   }
   std::printf ("help: %s (%s): topic «%s», Help button %s\n", qPrintable (where), root->metaObject ()->className (), qPrintable (topic),
                button && button->isVisible () ? "yes" : "no");
   CHECK (!topic.isEmpty ());
   (void) box;
   CHECK (button && button->isVisible ()); // every window with a topic has «Help»
   const auto shownHelp = [] () -> HelpDialog * {
      for (QWidget *top : QApplication::topLevelWidgets ()) {
         if (auto *h = qobject_cast<HelpDialog *> (top); h && h->isVisible ()) {
            return h;
         }
      }
      return nullptr;
   };
   const auto closeHelp = [&] {
      if (HelpDialog *h = shownHelp ()) {
         h->close ();
      }
      pump (50);
      CHECK (shownHelp () == nullptr);
   };
   closeHelp ();
   const auto opened = [&] (const char *how) {
      pump (400); // F1 presses the «Help» button, which clicks itself 100 ms later (as it shows it pressed)
      HelpDialog *h = shownHelp ();
      std::printf ("help: %s: %s opens %s\n", qPrintable (where), how, h ? qPrintable ("«" + h->current () + "»") : "nothing");
      CHECK (h != nullptr);
      CHECK (!QWhatsThis::inWhatsThisMode ());
      if (h) {
         CHECK (h->current () == topic);
         CHECK (!(h->windowFlags () & Qt::WindowContextHelpButtonHint)); // the help has no «?» of its own
      }
      closeHelp ();
   };
   // The «?» of the title bar.
   root->activateWindow ();
   QApplication::setActiveWindow (root);
   pump (20);
#ifdef Q_OS_WIN
   // As Windows sends it when the «?» is clicked.
   SendMessageW (reinterpret_cast<void *> (root->winId ()), 0x0112 /* WM_SYSCOMMAND */, 0xF180 /* SC_CONTEXTHELP */, 0);
#else
   QEvent whatsThis (QEvent::EnterWhatsThisMode);
   QCoreApplication::sendEvent (qApp, &whatsThis);
#endif
   opened ("the «?»");
   QApplication::setActiveWindow (root);
   // F1.
   QWidget *target = root->focusWidget () ? root->focusWidget () : root;
   QKeyEvent f1 (QEvent::KeyPress, Qt::Key_F1, Qt::NoModifier);
   QCoreApplication::sendEvent (target, &f1);
   opened ("F1");
   if (button) {
      button->click ();
      opened ("the Help button");
   }
   QApplication::setActiveWindow (root);
}

static void helpEverywhere (MainWindow &w)
{
   // In the windows the connection checks open (they run under Windows too).
   {
      JobDialog dlg (w.jobInfo (), "project", &w);
      dlg.show ();
      pump (100);
      sameHelp (&dlg, "job");
   }
   StockDialog *sd = w.showStock ();
   pump (200);
   sameHelp (sd, "stock");
   sd->close ();
   ConnectionDialog *d = w.showConnection ();
   pump (200);
   sameHelp (d, "connection");
   d->close ();
   pump (50);
}

// Texts that do not fit in their label or button (a word cut at the edge), in a window as shown.
static int clippedTexts (QWidget *root, const QString &where)
{
   sameHelp (root, where);
   int found = 0;
   for (QWidget *child : root->findChildren<QWidget *> ()) {
      if (!child->isVisible () || child->window () != root->window ()) {
         continue;
      }
      QString text;
      int room = 0, need = 0;
      if (auto *label = qobject_cast<QLabel *> (child)) {
         text = label->text ();
         if (label->property ("shrinksToFit").toBool () || label->wordWrap () || text.isEmpty () || text.contains ('\n') || Qt::mightBeRichText (text) || label->textFormat () == Qt::RichText) {
            continue;
         }
         text.remove (QRegularExpression (QStringLiteral ("&(?!&)")));
         room = label->contentsRect ().width () - 2 * std::max (0, label->indent ());
         need = label->fontMetrics ().horizontalAdvance (text);
      } else if (auto *edit = qobject_cast<QLineEdit *> (child); edit && qobject_cast<QAbstractSpinBox *> (child->parentWidget ())) {
         // The value of a spin box or a date: a box too narrow shows only part of it.
         text = edit->text ();
         if (text.isEmpty ()) {
            continue;
         }
         room = edit->contentsRect ().width () - 4; // the line edit's own margins
         need = edit->fontMetrics ().horizontalAdvance (text);
      } else if (auto *button = qobject_cast<QAbstractButton *> (child)) {
         auto *tool = qobject_cast<QToolButton *> (button);
         if (button->text ().isEmpty () || (tool && tool->toolButtonStyle () == Qt::ToolButtonIconOnly) || qobject_cast<QTabBar *> (button->parentWidget ())) {
            continue;
         }
         text = button->text ();
         room = button->width ();
         need = button->sizeHint ().width () - 2;
      } else {
         continue;
      }
      if (room > 0 && room < need && child->toolTip () == text) {
         continue; // it ends in "…", with the whole text in its tip
      }
      if (room > 0 && room < need) {
         std::printf ("clipped: %s: «%s» (%s) has %d px, needs %d\n", qPrintable (where), qPrintable (text.left (60)), child->metaObject ()->className (), room, need);
         ++found;
      }
   }
   CHECK (found == 0);
   return found;
}

static void translation (MainWindow &w, const QString &code)
{
   // Qt's own buttons in its questions (Yes, No, Save, Discard) in this language too.
   {
      QMessageBox box;
      box.setStandardButtons (QMessageBox::Yes | QMessageBox::No | QMessageBox::Save | QMessageBox::Discard);
      for (const auto &[button, english] : {std::pair {QMessageBox::Yes, "Yes"}, {QMessageBox::No, "No"}, {QMessageBox::Save, "Save"},
                                            {QMessageBox::Discard, "Discard"}}) {
         const QString shown = box.button (button)->text ().remove (QLatin1Char ('&'));
         std::printf ("buttons: %s = %s\n", english, qPrintable (shown));
         CHECK (shown == I18n::text (english));
      }
   }
   // Every usual material, in this language, is one the cutting tables know.
   for (const Material &m : Quoting::materials ()) {
      if (nestalis::materialFamily (m.name.toStdString ()) == nestalis::MaterialFamily::Unknown) {
         std::printf ("translation: «%s» is not a material the cutting tables know\n", qPrintable (m.name));
         CHECK (false);
      }
   }
   const QString p = "tr_" + code + "_";
   CHECK (I18n::current () == code);
   CHECK (code == "en" || I18n::translatedCount () > 1400);
   CHECK (w.loadSvgFile (QDir (MainWindow::examplesFolder ()).filePath ("02 Complete nested job.nestalis")));
   pump (400);
   w.grab ().save (p + "1_main.png");
   clippedTexts (&w, p + "1_main.png");
   collectTexts (&w, "main");
   w.grab (QRect (0, 0, w.width (), 200)).save (p + "2_ribbon.png");
   for (QMenu *m : w.menuBar ()->findChildren<QMenu *> ()) {
      for (QAction *a : m->actions ()) {
         QString t = a->text ();
         for (const auto &l : I18n::languages ()) t.remove (l.name); // "Español" is meant to be in Spanish
         if (QRegularExpression (QString::fromUtf8 ("[ñáíóú¿¡]")).match (t).hasMatch () && code == "en") spanishLeft << "menu · " + t;
      }
   }
   // Every tab of the ribbon.
   int tabShots = 0;
   for (QTabWidget *t : w.findChildren<QTabWidget *> ()) {
      if (t->count () < 3) continue;
      for (int i = 0; i < t->count (); ++i) {
         t->setCurrentIndex (i);
         pump (120);
         collectTexts (t->widget (i), "ribbon " + t->tabText (i));
         if (tabShots < 6) w.grab (QRect (0, 0, w.width (), 190)).save (p + QString ("2_cinta_%1.png").arg (++tabShots));
         clippedTexts (&w, p + "ribbon " + t->tabText (i));
      }
      t->setCurrentIndex (0);
   }
   {
      PartLibraryDialog dlg (&w);
      dlg.show ();
      pump (200);
      dlg.grab ().save (p + "3_library.png");
      clippedTexts (&dlg, p + "3_library.png");
      collectTexts (&dlg, "library");
   }
   {
      MachineDialog dlg (w.machine (), &w);
      dlg.show ();
      pump (200);
      dlg.grab ().save (p + "4_machine.png");
      clippedTexts (&dlg, p + "4_machine.png");
      collectTexts (&dlg, "machine");
      // As tall as its settings where the screen allows (it opened with a scroll bar even on a
      // large screen), and never taller than the screen.
      if (auto *scroll = dlg.findChild<QScrollArea *> ("settingsScroll")) {
         const int room = dlg.screen ()->availableGeometry ().height ();
         const int content = scroll->widget ()->sizeHint ().height ();
         std::printf ("machine window: %d px tall, settings %d px, screen %d px\n", dlg.height (), content, room);
         CHECK (dlg.height () <= room);
         CHECK (scroll->sizeHint ().height () >= std::min (content, room - 170));
      }
   }
   {
      JobDialog dlg (w.jobInfo (), "project", &w);
      dlg.show ();
      pump (100);
      dlg.grab ().save (p + "5_job.png");
      clippedTexts (&dlg, p + "5_job.png");
      collectTexts (&dlg, "job");
   }
   {
      PostDialog dlg (QString::fromStdString (w.machine ().post.toStdString ()), [&] (const nestalis::PostProcessor &pp) {
         const auto files = w.programs (pp);
         return files.empty () ? QString () : QString::fromUtf8 (files.front ().second);
      }, &w);
      dlg.show ();
      pump (300);
      dlg.grab ().save (p + "6_postprocessors.png");
      clippedTexts (&dlg, p + "6_postprocessors.png");
      collectTexts (&dlg, "postprocessors");
      std::printf ("postprocessors: the program shown has %d lines\n", int (dlg.previewText ().count ('\n')));
      CHECK (dlg.previewText ().count ('\n') > 1000); // the whole program, not its first lines
      if (auto *wide = dlg.findChild<QPushButton *> ("postWide")) {
         wide->click ();
         pump (100);
         dlg.grab ().save (p + "6_postprocessors_wide.png");
         clippedTexts (&dlg, p + "6_postprocessors_wide.png");
         wide->click ();
      }
      CHECK (code == "es" || code == "zh" || !dlg.previewText ().contains ("Chapa 1 de"));
   }
   {
      ManualDialog dlg (&w);
      dlg.resize (1100, 700);
      dlg.show ();
      pump (200);
      dlg.grab ().save (p + "6_manual.png");
      clippedTexts (&dlg, p + "6_manual.png");
      collectTexts (&dlg, "manual");
      AiModelsDialog models (&w);
      models.resize (800, 900);
      models.show ();
      pump (200);
      models.grab ().save (p + "6_ai_models.png");
      clippedTexts (&models, p + "6_ai_models.png");
      collectTexts (&models, "ai models");
   }
   ProgramViewer *pv = w.showProgramViewer ();
   CHECK (pv->showJob ());
   pump (400);
   pv->window ()->grab ().save (p + "7_viewer.png");
   clippedTexts (pv->window (), p + "7_viewer.png");
   collectTexts (pv->window (), "viewer");
   pv->window ()->close ();
   StockDialog *sd = w.showStock ();
   pump (200);
   sd->grab ().save (p + "8_stock.png");
   clippedTexts (sd, p + "8_stock.png");
   collectTexts (sd, "stock");
   sd->close ();
   ConnectionDialog *d = w.showConnection ();
   pump (200);
   d->grab ().save (p + "9_connection.png");
   clippedTexts (d, p + "9_connection.png");
   // The settings of the chosen connection, without the gap of a taller page.
   if (auto *pages = d->findChild<QStackedWidget *> ()) {
      const int need = pages->currentWidget ()->sizeHint ().height ();
      std::printf ("connection: settings %d px tall, %d px needed\n", pages->height (), need);
      CHECK (pages->height () <= need + 6);
   }
   collectTexts (d, "connection");
   d->close ();
   JobLogDialog *log = w.showJobLog ();
   pump (200);
   log->grab ().save (p + "10_log.png");
   clippedTexts (log, p + "10_log.png");
   collectTexts (log, "log");
   log->close ();
   const auto progs = w.programs (nestalis::PostProcessor::byId ("iso"));
   CHECK (!progs.empty ());
   if (!progs.empty ()) {
      const QString g = QString::fromUtf8 (progs.front ().second);
      std::printf ("G-code (%s):\n%s\n", qPrintable (code), qPrintable (g.left (420)));
   }
   spanishLeft.removeDuplicates ();
   std::printf ("Texts that look untranslated (%d):\n", int (spanishLeft.size ()));
   for (const QString &t : spanishLeft) std::printf ("  %s\n", qPrintable (t));
   const QStringList miss = I18n::missing ();
   std::printf ("Texts asked for that the table does not have (%d):\n", int (miss.size ()));
   for (const QString &t : miss) std::printf ("  [%s]\n", qPrintable (QString (t).replace ('\n', "\\n")));
}

// ---- holes to drill, mirrored parts, nudging with the arrows, part lists, quantities × N
static void improvements (MainWindow &w)
{
   NestView *v = w.view ();
   // Holes to drill: the small ones are marked with a cross instead of cut.
   {
      const MachineProfile keep = w.machine ();
      int pierces = 0, holesBefore = 0;
      for (const auto &p : w.cutPlan ()) { pierces += p.pierces; holesBefore += p.markedHoles; }
      CHECK (holesBefore == 0);
      MachineProfile m = keep;
      m.params.markHolesBelow = 20.0;
      w.setMachine (m);
      pump (100);
      int drilled = 0, pierces2 = 0;
      size_t marks = 0;
      for (const auto &p : w.cutPlan ()) { drilled += p.markedHoles; pierces2 += p.pierces; marks += p.marks.size (); }
      std::printf ("holes to drill: %d (pierces %d -> %d)\n", drilled, pierces, pierces2);
      CHECK (drilled > 0);
      CHECK (pierces2 == pierces - drilled);
      CHECK (marks == static_cast<size_t> (2 * drilled));
      bool listed = false;
      for (auto *l : w.findChildren<QLabel *> ()) listed |= l->text ().contains ("Agujeros para taladrar");
      CHECK (listed);
      const auto progs = w.programs (nestalis::PostProcessor::byId ("iso"));
      CHECK (!progs.empty () && progs.front ().second.contains ("(Grabado: "));
      // the same machine in the dialog keeps the value, and saves it
      {
         MachineDialog dlg (w.machine (), &w);
         CHECK (std::abs (dlg.profile ().params.markHolesBelow - 20.0) < 1e-9);
         const QJsonObject o = MachineDialog::toJson (w.machine ());
         CHECK (std::abs (MachineDialog::fromJson (o, MachineDialog::presets ().front ()).params.markHolesBelow - 20.0) < 1e-9);
      }
      w.setCutPathVisible (true);
      pump (150);
      v->fitInView (QRectF (-4, -4, 260, 170), Qt::KeepAspectRatio);
      pump (150);
      v->grab ().save ("ui_45_drill_holes.png");
      w.setCutPathVisible (false);
      v->fitAll ();
      w.setMachine (keep);
   }
   // The mirror image of a part: same size and area, but not the same outline.
   {
      int row = -1;
      for (int i = 0; i < w.partTypes (); ++i) if (w.partList ()[size_t (i)].id == "L_bracket") row = i;
      CHECK (row >= 0);
      const int before = w.partTypes ();
      const int added = w.addMirroredPart (row);
      CHECK (added == before && w.partTypes () == before + 1);
      if (added >= 0) {
         const Part &a = w.partList ()[size_t (row)], &b = w.partList ()[size_t (added)];
         CHECK (b.id == "L_bracket (espejo)");
         CHECK (b.copies == a.copies);
         const Box ba = Geometry::boundingBox (a.shape.outer), bb = Geometry::boundingBox (b.shape.outer);
         CHECK (ba.min_x == bb.min_x && ba.max_x == bb.max_x && ba.min_y == bb.min_y && ba.max_y == bb.max_y);
         CHECK (std::fabs (double (Geometry::area (a.shape) - Geometry::area (b.shape))) < 1e-6 * std::fabs (double (Geometry::area (a.shape))));
         CHECK ((Geometry::signedAreaAsDouble (a.shape.outer) > 0) == (Geometry::signedAreaAsDouble (b.shape.outer) > 0)); // same winding
         for (size_t h = 0; h < a.shape.holes.size () && h < b.shape.holes.size (); ++h)
            CHECK ((Geometry::signedAreaAsDouble (a.shape.holes[h]) > 0) == (Geometry::signedAreaAsDouble (b.shape.holes[h]) > 0));
         bool same = a.shape.outer.size () == b.shape.outer.size ();
         if (same) {
            std::vector<std::pair<i64, i64>> pa, pb;
            for (const Point &p : a.shape.outer) pa.push_back ({p.x, p.y});
            for (const Point &p : b.shape.outer) pb.push_back ({p.x, p.y});
            std::sort (pa.begin (), pa.end ());
            std::sort (pb.begin (), pb.end ());
            same = pa == pb;
         }
         CHECK (!same);
         CHECK (w.addMirroredPart (row) == before + 1 && w.partList ().back ().id == "L_bracket (espejo) 2");
      }
   }
   // The arrows move the selected part 1 mm (if it fits there).
   {
      w.setManualMode (true);
      pump (100);
      ManualLayout &L = w.manualLayout ();
      CHECK (!L.items ().empty ());
      const int i = static_cast<int> (L.items ().size ()) - 1;
      // select it with a click
      QWidget *vp = v->viewport ();
      const QPoint at = viewPoint (v, itemCenter (v, L, i));
      QMouseEvent press (QEvent::MouseButtonPress, at, vp->mapToGlobal (at), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
      QApplication::sendEvent (vp, &press);
      QMouseEvent release (QEvent::MouseButtonRelease, at, vp->mapToGlobal (at), Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
      QApplication::sendEvent (vp, &release);
      pump (50);
      CHECK (v->selectedItem () == i);
      const SolutionItem before = L.items ()[size_t (i)];
      bool moved = false;
      for (int key : {Qt::Key_Right, Qt::Key_Left, Qt::Key_Down, Qt::Key_Up}) {
         QKeyEvent e (QEvent::KeyPress, key, Qt::NoModifier);
         QApplication::sendEvent (v, &e);
         const SolutionItem now = L.items ()[size_t (i)];
         const i64 dx = now.tx - before.tx, dy = now.ty - before.ty;
         if (dx != 0 || dy != 0) {
            moved = true;
            CHECK (std::llabs (dx) + std::llabs (dy) == Config::SCALE); // exactly 1 mm
            CHECK ((key == Qt::Key_Right && dx > 0) || (key == Qt::Key_Left && dx < 0) || (key == Qt::Key_Down && dy > 0) || (key == Qt::Key_Up && dy < 0));
            // and back, 10 times smaller steps with Ctrl
            for (int k = 0; k < 10; ++k) {
               const int back = key == Qt::Key_Right ? Qt::Key_Left : key == Qt::Key_Left ? Qt::Key_Right : key == Qt::Key_Down ? Qt::Key_Up : Qt::Key_Down;
               QKeyEvent b (QEvent::KeyPress, back, Qt::ControlModifier);
               QApplication::sendEvent (v, &b);
            }
            const SolutionItem again = L.items ()[size_t (i)];
            CHECK (std::llabs (again.tx - before.tx) < Config::SCALE / 100 && std::llabs (again.ty - before.ty) < Config::SCALE / 100);
            break;
         }
      }
      CHECK (moved);
   }
   // A part list from the ERP: file, quantity, name.
   {
      QDir ().mkpath ("list");
      CHECK (PartIo::writeFile ("list/disco.svg", {demoPart ("large_disc")}));
      CHECK (PartIo::writeFile ("list/placa.svg", {demoPart ("large_panel")}));
      QFile csv ("list/pedido.csv");
      CHECK (csv.open (QIODevice::WriteOnly));
      csv.write (QString::fromUtf8 ("\xEF\xBB\xBF" "Archivo;Cantidad;Nombre\r\n"
                                    "disco.svg;5;Disco A\r\n"
                                    "placa;3 uds;\r\n"
                                    "# una nota\r\n"
                                    "falta.dxf;2;Falta\r\n"
                                    "disco.svg;muchas;Disco B\r\n").toUtf8 ());
      csv.close ();
      const int types = w.partTypes (), units = w.units ();
      QStringList problems;
      CHECK (w.loadPartList ("list/pedido.csv", &problems));
      std::printf ("CSV list: %d new types, problems: %s\n", w.partTypes () - types, qPrintable (problems.join (" | ")));
      CHECK (w.partTypes () == types + 2);
      CHECK (problems.size () == 2 && problems.value (0).startsWith (QString::fromUtf8 ("línea 5:")) && problems.value (1).startsWith (QString::fromUtf8 ("línea 6:")));
      CHECK (w.units () == units + 8);
      if (w.partTypes () == types + 2) {
         CHECK (w.partList ()[size_t (types)].id == "Disco A" && w.partList ()[size_t (types)].copies == 5);
         CHECK (w.partList ()[size_t (types + 1)].copies == 3);
      }
      // comma-separated, no header
      QFile csv2 ("list/simple.csv");
      CHECK (csv2.open (QIODevice::WriteOnly));
      csv2.write ("disco.svg,2\nplaca.svg,1\n");
      csv2.close ();
      problems.clear ();
      CHECK (w.loadPartList ("list/simple.csv", &problems) && problems.isEmpty ());
      CHECK (w.partTypes () == types + 4 && w.units () == units + 11);
      // Quantities × 2 for two assemblies.
      const int all = w.units ();
      w.multiplyQuantities (2);
      CHECK (w.units () == 2 * all);
   }
   // Overcut: every contour goes on a little past its entry point.
   {
      const MachineProfile keep = w.machine ();
      double before = 0.0;
      int contours = 0;
      for (const auto &p : w.cutPlan ()) { before += p.cutLength; contours += static_cast<int> (p.contours.size ()); }
      MachineProfile m = keep;
      m.params.overcut = 1.5;
      w.setMachine (m);
      double after = 0.0;
      for (const auto &p : w.cutPlan ()) after += p.cutLength;
      std::printf ("overcut: %.1f m -> %.1f m (%d contours)\n", before / 1000, after / 1000, contours);
      CHECK (std::fabs (after - before - 1.5 * contours) < 0.05 * contours);
      CHECK (std::abs (MachineDialog::fromJson (MachineDialog::toJson (w.machine ()), MachineDialog::presets ().front ()).params.overcut - 1.5) < 1e-9);
      w.setMachine (keep);
   }
   // The heat number of the material: in the programs and the work sheet.
   {
      JobInfo info = w.jobInfo ();
      info.batch = "C-48213";
      w.setJobInfo (info);
      const auto progs = w.programs (nestalis::PostProcessor::byId ("iso"));
      CHECK (!progs.empty () && progs.front ().second.contains ("colada C-48213"));
      CHECK (w.saveProject ("heat.nestalis"));
      ProjectData d;
      QString error;
      CHECK (Project::readFile ("heat.nestalis", d, &error) && d.job.batch == "C-48213");
      info.batch.clear ();
      w.setJobInfo (info);
   }
   // Searching the list.
   {
      const int all = w.partTypes ();
      w.setPartsFilter (QString::fromUtf8 ("DÍSCO"));
      const int shown = w.visibleParts ();
      std::printf ("search “disc”: %d of %d\n", shown, all);
      CHECK (shown > 0 && shown < all);
      w.setPartsFilter ("");
      CHECK (w.visibleParts () == all);
   }
   // Undo also undoes changes of the list.
   {
      w.setManualMode (false);
      const int types = w.partTypes (), units = w.units ();
      w.multiplyQuantities (3);
      CHECK (w.units () == 3 * units);
      w.undo ();
      CHECK (w.units () == units);
      w.redo ();
      CHECK (w.units () == 3 * units);
      w.undo ();
      CHECK (w.addMirroredPart (0) == types);
      w.undo ();
      CHECK (w.partTypes () == types && w.units () == units);
   }
   // Ctrl+Shift+arrow pushes the selected part until it touches.
   {
      w.setManualMode (true);
      pump (100);
      ManualLayout &L = w.manualLayout ();
      const int i = static_cast<int> (L.items ().size ()) - 1;
      QWidget *vp = v->viewport ();
      const QPoint at = viewPoint (v, itemCenter (v, L, i));
      QMouseEvent press (QEvent::MouseButtonPress, at, vp->mapToGlobal (at), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
      QApplication::sendEvent (vp, &press);
      QMouseEvent release (QEvent::MouseButtonRelease, at, vp->mapToGlobal (at), Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
      QApplication::sendEvent (vp, &release);
      pump (50);
      CHECK (v->selectedItem () == i);
      double went = 0.0;
      int dir = 0;
      for (int d : {-1, 1}) {
         went = v->pushSelected (d, 0);
         if (went > 0.0) { dir = d; break; }
      }
      std::printf ("pushed %.1f mm\n", went);
      CHECK (went > 0.0);
      CHECK (v->pushSelected (dir, 0) == 0.0); // it touches now
      CHECK (!v->nudgeSelected (dir * 1.0, 0.0));
   }
   // Identical sheets: one program for all of them.
   {
      w.setManualMode (false);
      CHECK (w.newProject (true));
      Part plate;
      plate.id = "placa_400x250";
      plate.copies = 8;
      const i64 S = Config::SCALE;
      plate.shape.outer = {{0, 0}, {400 * S, 0}, {400 * S, 250 * S}, {0, 250 * S}};
      w.addParts ({plate}, "prueba");
      w.setOptimiseSeconds (0);
      bool done = false;
      auto conn = QObject::connect (&w, &MainWindow::nestingFinished, [&] { done = true; });
      w.startNesting ();
      for (int k = 0; k < 4000 && !done; ++k) pump (50); // minutes under the sanitizers, seconds otherwise
      QObject::disconnect (conn);
      CHECK (done);
      QString text;
      for (auto *l : w.findChildren<QLabel *> ("detail")) text += l->text () + "\n";
      std::printf ("sheets: %d, %s\n", w.manualLayout ().sheetCount (), text.contains ("Chapas iguales") ? "iguales" : "distintas");
      CHECK (text.contains ("Chapas iguales: 1 = 2"));
      w.grab ().save ("ui_46_identical_sheets.png");
   }
}

// ---- the skeleton cut up after the parts, and rotations every 15°
// ---- the details of a part, how many fit on one sheet; entering contours on their sides
static void partDetails (MainWindow &w)
{
   CHECK (w.newProject (true));
   w.setSheetSize (1000, 600);
   w.loadDemo (1);
   pump (200);
   CHECK (!w.partList ().empty ());
   if (w.partList ().empty ()) return;
   const Part part = w.partList ()[0];
   const PartInfoInput in = w.partInfoInput (0);
   const PartFigures f = PartInfoDialog::figures (in);
   std::printf ("details: %s %.1f x %.1f mm, %.0f mm2, cut %.0f mm, %d pierces, %.3f kg, %.2f s\n", part.id.c_str (), f.width, f.height, f.area, f.cutLength, f.contours, f.kg, f.cutSeconds);
   CHECK (f.width > 0 && f.height > 0 && f.area > 0 && f.area <= f.width * f.height + 1e-6);
   CHECK (f.cutLength > 2.0 * (f.width + f.height) - 1e-6 || f.contours > 0); // at least the outline
   CHECK (f.contours == 1 + int (part.shape.holes.size ()));
   CHECK (f.kg > 0 && f.cutSeconds > 0);
   {
      PartInfoDialog dlg (in, &w);
      dlg.resize (760, 640);
      dlg.show ();
      pump (100);
      const int n = dlg.computePerSheet ();
      pump (100);
      std::printf ("details: %d per sheet, %.1f %% of it\n", n, dlg.sheetUtilisation () * 100.0);
      CHECK (n > 0 && dlg.perSheet () == n && dlg.sheetUtilisation () > 0.0 && dlg.sheetUtilisation () <= 1.0);
      // never more than the sheet holds by area
      CHECK (n * f.area <= 1000.0 * 600.0);
      bool button = false;
      for (auto *b : dlg.findChildren<QPushButton *> ()) {
         if (b->text ().contains (QString::number (n))) {
            button = true;
            b->click ();
         }
      }
      CHECK (button);
      pump (50);
      CHECK (dlg.result () == QDialog::Accepted && dlg.chosenQuantity () == n);
      dlg.show ();
      pump (50);
      dlg.grab ().save ("ui_70_part_details.png");
      dlg.close ();
   }
   // A part too big for the sheet: none fit.
   {
      PartInfoInput big = in;
      const i64 side = static_cast<i64> (50.0 * Config::SCALE);
      big.bin.boundary.outer = {{0, 0}, {side, 0}, {side, side}, {0, side}, {0, 0}};
      PartInfoDialog dlg (big, &w);
      CHECK (dlg.computePerSheet () == 0);
   }
   // Enter every contour in the middle of a side: the same contours, no entry at a corner.
   bool done = false;
   auto conn = QObject::connect (&w, &MainWindow::nestingFinished, [&] { done = true; });
   w.setOptimiseSeconds (0);
   w.startNesting ();
   for (int k = 0; k < 1200 && !done; ++k) pump (50);
   QObject::disconnect (conn);
   CHECK (done);
   pump (200);
   auto entries = [&] {
      std::vector<nestalis::CutPoint> e;
      for (const auto &plan : w.cutPlan ())
         for (const auto &c : plan.contours) if (c.item >= 0 && c.path.size () > 2) e.push_back (c.path[1]);
      return e;
   };
   MachineProfile m = w.machine ();
   const bool was = m.params.entryOnEdges;
   m.params.entryOnEdges = false;
   w.setMachine (m);
   pump (200);
   const auto before = entries ();
   double lengthBefore = 0;
   for (const auto &plan : w.cutPlan ()) lengthBefore += plan.cutLength;
   m.params.entryOnEdges = true;
   w.setMachine (m);
   pump (200);
   const auto after = entries ();
   double lengthAfter = 0;
   for (const auto &plan : w.cutPlan ()) lengthAfter += plan.cutLength;
   int moved = 0;
   for (size_t i = 0; i < std::min (before.size (), after.size ()); ++i)
      moved += std::hypot (before[i].x - after[i].x, before[i].y - after[i].y) > 0.5;
   std::printf ("entry on sides: %d of %d entries moved, cut %.0f -> %.0f mm\n", moved, int (after.size ()), lengthBefore, lengthAfter);
   CHECK (before.size () == after.size () && moved > 0);
   CHECK (std::abs (lengthAfter - lengthBefore) < 0.01 * lengthBefore + 1.0);
   w.setCutPathVisible (true);
   pump (100);
   w.view ()->fitInView (QRectF (0, 0, 420, 260), Qt::KeepAspectRatio);
   pump (150);
   w.grab ().save ("ui_71_entry_on_sides.png");
   w.view ()->fitAll ();
   w.setCutPathVisible (false);
   {
      MachineDialog dlg (w.machine (), &w);
      bool box = false;
      for (auto *c : dlg.findChildren<QCheckBox *> ()) box |= c->isChecked () && c->text () == I18n::text ("Enter on the sides, never at a corner");
      CHECK (box);
      CHECK (dlg.profile ().params.entryOnEdges);
   }
   m.params.entryOnEdges = was;
   w.setMachine (m);
   pump (100);
}

// ---- the part editor: exact shapes, turns, mirror images, size, corners, patterns, bend lines
static void drawPro (MainWindow &w)
{
   auto boxOf = [] (const Drawing &d) { return d.rings.isEmpty () ? QRectF () : d.rings[0].boundingRect (); };
   auto near = [] (double a, double b, double tol) { return std::abs (a - b) <= tol; };
   // Exact shapes.
   CHECK (near (std::abs (PartGeometry::area (Drawing {{PartGeometry::slot (QPointF (0, 0), 40, 10)}, {}, {}})), 30 * 10 + M_PI * 25, 1.0));
   CHECK (near (PartGeometry::area (Drawing {{PartGeometry::circle (QPointF (0, 0), 20)}, {}, {}}), M_PI * 100, 1.0));
   CHECK (near (PartGeometry::area (Drawing {{PartGeometry::rectangle (QPointF (0, 0), 100, 50, 10)}, {}, {}}), 5000 - (4 - M_PI) * 100, 1.0));
   CHECK (PartGeometry::regularPolygon (QPointF (0, 0), 30, 6).size () == 6);
   CHECK (PartGeometry::isCircle (PartGeometry::circle (QPointF (5, 5), 12)) && !PartGeometry::isCircle (PartGeometry::rectangle (QPointF (0, 0), 10, 10)));
   {
      int corners = 0;
      const QPolygonF square = PartGeometry::rectangle (QPointF (50, 25), 100, 50);
      const QPolygonF round = PartGeometry::roundCorners (square, 10, false, &corners);
      CHECK (corners == 4 && near (PartGeometry::area (Drawing {{round}, {}, {}}), 5000 - (4 - M_PI) * 100, 1.0));
      const QPolygonF chamfer = PartGeometry::roundCorners (square, 10, true, &corners);
      CHECK (corners == 4 && chamfer.size () == 8 && near (PartGeometry::area (Drawing {{chamfer}, {}, {}}), 5000 - 4 * 50, 1e-6));
      // an inside corner (an L) is rounded too, adding material
      const QPolygonF ell = QPolygonF () << QPointF (0, 0) << QPointF (60, 0) << QPointF (60, 20) << QPointF (20, 20) << QPointF (20, 60) << QPointF (0, 60);
      const double before = PartGeometry::area (Drawing {{ell}, {}, {}});
      const QPolygonF ellRound = PartGeometry::roundCorners (ell, 5, false, &corners);
      CHECK (corners == 6 && !PartGeometry::selfIntersects (ellRound));
      std::printf ("draw: L %.1f -> %.1f mm2 with r5\n", before, PartGeometry::area (Drawing {{ellRound}, {}, {}}));
   }

   PartEditor ed (&w);
   ed.resize (1200, 780);
   ed.show ();
   pump (100);
   std::printf ("draw: editor %d x %d (smallest %d)\n", ed.width (), ed.height (), ed.minimumSizeHint ().width ());
   CHECK (ed.minimumSizeHint ().width () <= 1280);
   PartCanvas *c = ed.canvas ();
   Drawing plate;
   plate.rings << PartGeometry::rectangle (QPointF (100, 50), 200, 100);
   plate.rings << PartGeometry::circle (QPointF (40, 50), 20);
   c->setDrawing (plate, true);
   pump (50);
   // Turning 90°: width and height swap, the area stays.
   const double area0 = PartGeometry::area (c->drawing ());
   c->rotate (90);
   QRectF b = boxOf (c->drawing ());
   CHECK (near (b.width (), 100, 1e-6) && near (b.height (), 200, 1e-6) && near (PartGeometry::area (c->drawing ()), area0, 1e-6));
   // anticlockwise: the hole that was on the left is now at the bottom (Y down)
   QPointF hc;
   CHECK (PartGeometry::isCircle (c->drawing ().rings[1], &hc) && near (hc.x (), 100, 1e-6) && near (hc.y (), 110, 1e-6));
   c->rotate (-90);
   CHECK (PartGeometry::isCircle (c->drawing ().rings[1], &hc) && near (hc.x (), 40, 1e-6) && near (hc.y (), 50, 1e-6));
   // 15° steps: four of them make 60°.
   ed.findChild<QComboBox *> ("turnAngle")->setCurrentText (QStringLiteral ("15°"));
   CHECK (near (ed.turnAngle (), 15, 1e-9));
   for (int k = 0; k < 4; ++k) c->rotate (ed.turnAngle ());
   for (int k = 0; k < 4; ++k) c->rotate (-ed.turnAngle ());
   CHECK (PartGeometry::isCircle (c->drawing ().rings[1], &hc) && near (hc.x (), 40, 1e-6));
   // Mirror left to right: the hole goes to the other end.
   c->mirror (true);
   CHECK (PartGeometry::isCircle (c->drawing ().rings[1], &hc) && near (hc.x (), 160, 1e-6) && near (hc.y (), 50, 1e-6));
   c->mirror (true);
   c->mirror (false);
   CHECK (PartGeometry::isCircle (c->drawing ().rings[1], &hc) && near (hc.y (), 50, 1e-6) && PartGeometry::validate (c->drawing ()).isEmpty ());
   c->mirror (false);
   // Size: twice as big, holes too.
   CHECK (c->scaleTo (400, 200));
   b = boxOf (c->drawing ());
   CHECK (near (b.width (), 400, 1e-6) && near (b.height (), 200, 1e-6) && near (PartGeometry::area (c->drawing ()), 4 * area0, 1e-3));
   CHECK (c->scaleTo (200, 100));
   // Corners: only the outline.
   CHECK (c->roundCorners (10, false, false) == 4);
   CHECK (near (PartGeometry::area (c->drawing ()), area0 - (4 - M_PI) * 100, 1.0));
   c->undo ();
   CHECK (near (PartGeometry::area (c->drawing ()), area0, 1e-6));
   // Bolt circle, pattern round a centre and in a grid.
   CHECK (ed.boltCircle (QPointF (130, 50), 60, 8, 6, 0) == 6);
   CHECK (c->drawing ().rings.size () == 8);
   CHECK (ed.boltCircle (QPointF (130, 50), 300, 8, 6, 0) == 0); // all of them outside the part
   const int before = c->drawing ().rings.size ();
   Drawing withSlot = c->drawing ();
   withSlot.rings << PartGeometry::slot (QPointF (15, 15), 16, 6);
   c->setDrawing (withSlot, true);
   CHECK (ed.patternGrid (c->drawing ().rings.size () - 1, 1, 3, 0, 35) == 2);
   CHECK (c->drawing ().rings.size () == before + 3);
   CHECK (ed.patternAround (1, 4, QPointF (100, 50), 360) == 0); // the copies would land on other holes or outside
   // Bend lines: drawn, kept in the part, turned with it.
   c->addMark (QPolygonF () << QPointF (190, 0) << QPointF (190, 100));
   nestalis::Part p = ed.part ();
   CHECK (p.marks.size () == 1 && p.marks[0].size () == 2);
   c->rotate (90);
   p = ed.part ();
   CHECK (p.marks.size () == 1 && std::llabs (p.marks[0][0].y - p.marks[0][1].y) < Config::SCALE / 1000); // horizontal now
   c->rotate (-90);
   // A hole selected with "Edit points" turns alone.
   {
      c->setTool (PartCanvas::Tool::Edit);
      const QPointF at = c->screenPoint (c->drawing ().rings.last ().boundingRect ().center ());
      QMouseEvent press (QEvent::MouseButtonPress, at, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
      QApplication::sendEvent (c, &press);
      QMouseEvent release (QEvent::MouseButtonRelease, at, Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
      QApplication::sendEvent (c, &release);
      CHECK (c->selectedHole () == c->drawing ().rings.size () - 1);
      const QRectF slotBox = c->drawing ().rings.last ().boundingRect ();
      const QRectF outline = boxOf (c->drawing ());
      c->rotate (90);
      const QRectF turnedBox = c->drawing ().rings.last ().boundingRect ();
      CHECK (near (turnedBox.width (), slotBox.height (), 1e-6) && near (turnedBox.height (), slotBox.width (), 1e-6));
      CHECK (boxOf (c->drawing ()) == outline);
      c->setTool (PartCanvas::Tool::Polygon);
   }
   // Typed lengths: 0;0, 100 to the right, 0;50 down, -100;0 back, then Enter closes.
   {
      c->setDrawing (Drawing {}, true);
      ed.findChildren<QRadioButton *> ().first ()->setChecked (true); // outer contour
      c->setFocus ();
      auto type = [&] (const QString &text) {
         for (const QChar ch : text) {
            QKeyEvent e (QEvent::KeyPress, 0, Qt::NoModifier, QString (ch));
            QApplication::sendEvent (c, &e);
         }
         QKeyEvent enter (QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
         QApplication::sendEvent (c, &enter);
      };
      type ("0;0");
      type ("100"); // the cursor has not moved: a length goes to the right
      type ("0;50");
      type ("-100;0");
      QKeyEvent enter (QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
      QApplication::sendEvent (c, &enter);
      pump (50);
      const QRectF r = boxOf (c->drawing ());
      std::printf ("draw: typed outline %.1f x %.1f at %.1f, %.1f\n", r.width (), r.height (), r.x (), r.y ());
      CHECK (!c->drawing ().isEmpty () && near (r.width (), 100, 1e-6) && near (r.height (), 50, 1e-6) && near (r.x (), 0, 1e-6));
   }
   // A flange for the screenshot: rounded plate, a bore, a bolt circle, two slots, two bend lines.
   {
      Drawing flange;
      flange.rings << PartGeometry::rectangle (QPointF (100, 60), 200, 120, 12);
      flange.rings << PartGeometry::circle (QPointF (100, 60), 50);
      c->setDrawing (flange, true);
      CHECK (ed.boltCircle (QPointF (100, 60), 86, 9, 6, 90) == 6);
      Drawing more = c->drawing ();
      more.rings << PartGeometry::slot (QPointF (175, 60), 40, 10, 90);
      c->setDrawing (more, true);
      CHECK (ed.patternAround (c->drawing ().rings.size () - 1, 2, QPointF (100, 60), 360) == 1); // its twin on the left
      c->addMark (QPolygonF () << QPointF (155, 0) << QPointF (155, 120));
      c->addMark (QPolygonF () << QPointF (45, 0) << QPointF (45, 120));
      CHECK (PartGeometry::validate (c->drawing ()).isEmpty () && c->drawing ().rings.size () == 10 && c->drawing ().marks.size () == 2);
      c->setShowDimensions (true);
      c->fitView ();
      pump (100);
      ed.grab ().save ("ui_72_draw_pro.png");
      // what the main window keeps: the bend lines come from the editor
      const nestalis::Part flangePart = ed.part ();
      CHECK (flangePart.marks.size () == 2 && flangePart.shape.holes.size () == 9);
   }
   // The dialogs open and close (screenshots of two).
   {
      QTimer::singleShot (300, [] {
         if (QWidget *d = QApplication::activeModalWidget ()) {
            d->grab ().save ("ui_73_exact_shape.png");
            static_cast<QDialog *> (d)->reject ();
         }
      });
      QMetaObject::invokeMethod (&ed, "onExactShape", Qt::DirectConnection);
      QTimer::singleShot (300, [] {
         if (QWidget *d = QApplication::activeModalWidget ()) {
            d->grab ().save ("ui_74_pattern.png");
            static_cast<QDialog *> (d)->reject ();
         }
      });
      QMetaObject::invokeMethod (&ed, "onPattern", Qt::DirectConnection);
      for (const char *slot : {"onSize", "onCorners"}) {
         QTimer::singleShot (300, [] {
            if (QWidget *d = QApplication::activeModalWidget ()) static_cast<QDialog *> (d)->reject ();
         });
         QMetaObject::invokeMethod (&ed, slot, Qt::DirectConnection);
      }
      CHECK (c->drawing ().rings.size () == 10); // cancelled: nothing changed
   }
   ed.close ();
}

// ---- the check of the parts, and the arc lead-in and the lead-out of the machine
static void partCheckAndLeads (MainWindow &w)
{
   {
      CHECK (w.newProject (true));
      w.loadDemo (1);
      pump (100);
      const auto demo = w.partCheckRows ();
      // The example job is made of good parts: round ones, stars, triangles... nothing to look at
      // (no false alarms from plain corners or from the arcs of round parts).
      int flagged = 0;
      for (const auto &r : demo) {
         const auto issues = checkPart (r.part, r.params);
         if (worstSeverity (issues) >= PartIssue::Warning) {
            ++flagged;
            std::printf ("check of the example: %s: %s\n", r.part.id.c_str (), PartCheckDialog::summary (issues).toUtf8 ().constData ());
         }
      }
      CHECK (!demo.empty () && flagged == 0);
   }
   CHECK (w.newProject (true));
   w.setSheetSize (1000, 600);
   auto rect = [] (double x, double y, double wd, double h) {
      const i64 S = Config::SCALE;
      return Ring {{static_cast<i64> (x * S), static_cast<i64> (y * S)}, {static_cast<i64> ((x + wd) * S), static_cast<i64> (y * S)},
                   {static_cast<i64> ((x + wd) * S), static_cast<i64> ((y + h) * S)}, {static_cast<i64> (x * S), static_cast<i64> ((y + h) * S)}};
   };
   Part good;
   good.id = "good";
   good.copies = 4;
   good.shape.outer = rect (0, 0, 120, 80);
   good.shape.holes.push_back (rect (20, 20, 30, 30));
   Part bad;
   bad.id = "bad";
   bad.copies = 2;
   bad.shape.outer = rect (0, 0, 150, 90);
   bad.shape.holes.push_back (rect (20, 20, 40, 40));
   bad.shape.holes.push_back (rect (61, 20, 40, 40)); // a 1 mm web
   bad.shape.holes.push_back (rect (120, 40, 1, 1)); // a hole too small
   Part huge;
   huge.id = "huge";
   huge.shape.outer = rect (0, 0, 1500, 100);
   w.addParts ({good, bad, huge}, "check");
   pump (100);
   const std::vector<PartCheckRow> rows = w.partCheckRows ();
   CHECK (rows.size () == 3);
   if (rows.size () != 3) return;
   PartCheckDialog::Hooks hooks;
   double drill = -1.0;
   hooks.markHolesBelow = 0.0;
   hooks.setMarkHolesBelow = [&] (double v) { drill = v; };
   PartCheckDialog dlg (rows, hooks, &w);
   dlg.resize (1000, 620);
   dlg.show ();
   pump (100);
   const auto &issues = dlg.issues ();
   std::printf ("check: %d of 3 to look at; bad: %s; huge: %s\n", dlg.partsToLook (),
                PartCheckDialog::summary (issues[1]).toUtf8 ().constData (), PartCheckDialog::summary (issues[2]).toUtf8 ().constData ());
   CHECK (issues[0].empty ());
   CHECK (worstSeverity (issues[1]) == PartIssue::Warning && worstSeverity (issues[2]) == PartIssue::Error);
   CHECK (dlg.partsToLook () == 2);
   auto has = [] (const std::vector<PartIssue> &l, PartIssue::Kind k) {
      return std::any_of (l.begin (), l.end (), [k] (const PartIssue &i) { return i.kind == k; });
   };
   CHECK (has (issues[1], PartIssue::ThinWebs) && has (issues[1], PartIssue::SmallHoles) && has (issues[2], PartIssue::TooBig));
   dlg.selectRow (1);
   pump (100);
   dlg.grab ().save ("ui_75_part_check.png");
   // The button for the drill: holes under the thickness are marked, not cut.
   bool clicked = false;
   for (auto *b : dlg.findChildren<QPushButton *> ()) {
      if (b->isVisible () && b->text () == I18n::text ("Mark holes under %1 mm for the drill").arg (QStringLiteral ("2"))) {
         b->click ();
         clicked = true;
      }
   }
   CHECK (clicked && std::abs (drill - 2.0) < 1e-9);
   dlg.close ();
   // In the list: a mark on the two, and the count under it.
   CHECK (w.partsSummaryText ().contains (I18n::text ("%1 to check").arg (2)));
   // The arc lead-in and the lead-out, from the machine: longer cuts, the same parts.
   MachineProfile m = w.machine ();
   const MachineProfile was = m;
   m.params.leadIn = 3.0;
   m.params.leadArc = false;
   m.params.leadOut = 0.0;
   m.params.entryOnEdges = true;
   w.setMachine (m);
   CHECK (w.newProject (true)); // without the one that does not fit
   w.setSheetSize (1000, 600);
   w.addParts ({good, bad}, "check");
   pump (100);
   bool done = false;
   auto conn = QObject::connect (&w, &MainWindow::nestingFinished, [&] { done = true; });
   w.setOptimiseSeconds (0);
   w.startNesting ();
   for (int k = 0; k < 1200 && !done; ++k) pump (50);
   QObject::disconnect (conn);
   CHECK (done);
   pump (200);
   auto total = [&] {
      double t = 0.0;
      size_t points = 0;
      for (const auto &plan : w.cutPlan ()) {
         t += plan.cutLength;
         for (const auto &c : plan.contours) points += c.path.size ();
      }
      return std::make_pair (t, points);
   };
   const auto straight = total ();
   m.params.leadArc = true;
   m.params.leadOut = 2.0;
   w.setMachine (m);
   pump (200);
   const auto arcs = total ();
   std::printf ("leads: cut %.0f -> %.0f mm, %zu -> %zu points\n", straight.first, arcs.first, straight.second, arcs.second);
   CHECK (arcs.first > straight.first && arcs.second > straight.second + 10);
   {
      MachineDialog md (w.machine (), &w);
      CHECK (md.profile ().params.leadArc && std::abs (md.profile ().params.leadOut - 2.0) < 1e-9);
      md.resize (md.sizeHint ());
      md.show ();
      pump (100);
      md.grab ().save ("ui_76_machine_leads.png");
      md.close ();
   }
   // Loops on the sharp corners: longer cut, counted in the report and kept by the machine.
   m.params.cornerLoop = 2.0;
   m.params.cornerLoopAngle = 95.0;
   w.setMachine (m);
   pump (200);
   int loops = 0;
   for (const auto &plan : w.cutPlan ()) loops += plan.cornerLoops;
   const auto looped = total ();
   std::printf ("corner loops: %d, cut %.0f -> %.0f mm\n", loops, arcs.first, looped.first);
   CHECK (loops > 4 && looped.first > arcs.first + loops * 7.0);
   {
      QString text;
      for (auto *l : w.findChildren<QLabel *> ("detail")) text += l->text () + "\n";
      CHECK (text.contains (I18n::text ("Corner loops: %1 sharp corners (under %2°) cut with a loop of %3 mm").section ("%1", 0, 0)));
      const MachineProfile back = MachineDialog::fromJson (MachineDialog::toJson (w.machine ()), MachineProfile ());
      CHECK (std::abs (back.params.cornerLoop - 2.0) < 1e-9 && std::abs (back.params.cornerLoopAngle - 95.0) < 1e-9);
      MachineDialog md (w.machine (), &w);
      CHECK (std::abs (md.profile ().params.cornerLoop - 2.0) < 1e-9);
   }
   w.setCutPathVisible (true);
   pump (100);
   w.view ()->fitInView (QRectF (0, 0, 200, 120), Qt::KeepAspectRatio);
   pump (150);
   w.grab ().save ("ui_77_arc_leads.png");
   w.view ()->fitAll ();
   w.setCutPathVisible (false);
   w.setMachine (was);
   pump (100);
}

// ---- the head shield: pieces that may tip, cut round, held, and the travel round them
static void headShieldGui (MainWindow &w)
{
   CHECK (w.newProject (true));
   w.setSheetSize (1000, 600);
   auto rect = [] (double x, double y, double wd, double h) {
      const i64 S = Config::SCALE;
      return Ring {{static_cast<i64> (x * S), static_cast<i64> (y * S)}, {static_cast<i64> ((x + wd) * S), static_cast<i64> (y * S)},
                   {static_cast<i64> ((x + wd) * S), static_cast<i64> ((y + h) * S)}, {static_cast<i64> (x * S), static_cast<i64> ((y + h) * S)}};
   };
   Part strip;
   strip.id = "strip";
   strip.copies = 6;
   strip.shape.outer = rect (0, 0, 22, 260);
   Part tab;
   tab.id = "tab";
   tab.copies = 30;
   tab.shape.outer = rect (0, 0, 34, 34);
   Part plate;
   plate.id = "plate";
   plate.copies = 2;
   plate.shape.outer = rect (0, 0, 300, 200);
   plate.shape.holes.push_back (rect (40, 40, 24, 120)); // a slug that tips
   plate.shape.holes.push_back (rect (200, 60, 60, 60));
   w.addParts ({strip, tab, plate}, "shield");
   MachineProfile m = w.machine ();
   const MachineProfile was = m;
   m.params.slatPitch = 50.0;
   m.params.slatsAlongX = false;
   m.params.shieldJoints = 0;
   m.params.shieldClearance = 4.0;
   m.params.shieldRange = 15.0;
   m.params.tabs = 0;
   w.setMachine (m);
   w.setHeadShield (false);
   bool done = false;
   auto conn = QObject::connect (&w, &MainWindow::nestingFinished, [&] { done = true; });
   w.setOptimiseSeconds (0);
   w.startNesting ();
   for (int k = 0; k < 1200 && !done; ++k) pump (50);
   QObject::disconnect (conn);
   CHECK (done);
   pump (200);
   auto totals = [&] {
      struct {
         int hazards = 0, held = 0, detours = 0, blocked = 0, approach = 0;
         double rapid = 0.0, cut = 0.0;
      } t;
      for (const auto &plan : w.cutPlan ()) {
         t.hazards += static_cast<int> (plan.hazards.size ());
         t.held += plan.shieldHeld;
         t.detours += plan.shieldDetours;
         t.blocked += plan.shieldBlocked;
         t.rapid += plan.rapidLength;
         t.cut += plan.cutLength;
         for (const auto &c : plan.contours) t.approach += static_cast<int> (c.approach.size ());
      }
      return t;
   };
   const auto off = totals ();
   CHECK (off.hazards == 0 && off.approach == 0);
   w.setHeadShield (true);
   pump (300);
   const auto on = totals ();
   std::printf ("shield: %d pieces may tip, %d detours (%d corners), %d blocked; travel %.0f -> %.0f mm\n", on.hazards, on.detours, on.approach,
                on.blocked, off.rapid, on.rapid);
   CHECK (on.hazards > 10 && std::abs (on.cut - off.cut) < 1e-6 && on.rapid >= off.rapid - 1e-6);
   CHECK (w.headShield ());
   // Held with a micro-joint: the parts stop being a risk, the slugs still are.
   m.params.shieldJoints = 1;
   w.setMachine (m);
   pump (300);
   const auto held = totals ();
   std::printf ("shield with joints: %d held, %d still may tip (slugs)\n", held.held, held.hazards);
   CHECK (held.held > 10 && held.hazards < on.hazards && held.hazards > 0);
   // The settings, with the count of what may tip.
   {
      ShieldDialog dlg (w.machine ().params, true, w.partList (), &w);
      const auto e = ShieldDialog::estimate (w.partList (), w.machine ().params);
      std::printf ("shield estimate: %d of %d kinds, %d of %d slugs\n", e.partsTip, e.parts, e.slugsTip, e.slugs);
      CHECK (e.parts == 3 && e.partsTip == 2 && e.slugs == 2 && e.slugsTip == 2);
      CHECK (dlg.isOn ());
      dlg.resize (900, 560);
      dlg.show ();
      pump (100);
      dlg.grab ().save ("ui_78_shield_settings.png");
      dlg.close ();
   }
   // The machine keeps the slats, the shield and the lead-out (saved in the workshop and in QSettings).
   {
      MachineProfile k = w.machine ();
      k.params.leadOut = 1.5;
      k.params.slatPitch = 62.0;
      k.params.slatsAlongX = true;
      k.params.shieldJoints = 3;
      k.folder = QStringLiteral ("/tmp/somewhere");
      const MachineProfile back = MachineDialog::fromJson (MachineDialog::toJson (k), MachineProfile ());
      CHECK (std::abs (back.params.leadOut - 1.5) < 1e-9 && std::abs (back.params.slatPitch - 62.0) < 1e-9 && back.params.slatsAlongX
             && back.params.shieldJoints == 3 && back.folder == k.folder);
      MachineDialog md (k, &w);
      const MachineProfile kept = md.profile ();
      CHECK (std::abs (kept.params.slatPitch - 62.0) < 1e-9 && kept.params.shieldJoints == 3); // not lost by the machine dialog
   }
   // Saved with the project.
   m.params.shieldJoints = 0;
   w.setMachine (m);
   CHECK (w.saveProject ("project_shield.nestalis"));
   CHECK (w.newProject (true));
   CHECK (w.openProject ("project_shield.nestalis"));
   pump (300);
   CHECK (w.headShield () && totals ().hazards == on.hazards);
   // The view: the cut path with the pieces that may tip.
   w.setCutPathVisible (true);
   pump (100);
   w.grab ().save ("ui_79_shield_view.png");
   // The program carries the detours: its travel is the plan's.
   {
      const auto plans = w.cutPlan ();
      ProgramReader::Options o;
      o.rapid = w.machine ().params.rapid;
      const auto r = ProgramReader::read (PostProcessor::byId ("iso").write (plans, w.machine ().params, 600.0, "Shield"), o);
      double rapid = 0.0;
      for (const auto &p : plans) rapid += p.rapidLength;
      std::printf ("shield program: travel %.0f mm (plan %.0f)\n", r.rapidLength, rapid);
      CHECK (std::abs (r.rapidLength - rapid) < 0.01 * rapid + 5.0);
   }
   w.setCutPathVisible (false);
   w.setHeadShield (false);
   w.setMachine (was);
   pump (100);
}

static void skeletonAndRotations (MainWindow &w)
{
   auto nest = [&] {
      bool done = false;
      auto conn = QObject::connect (&w, &MainWindow::nestingFinished, [&] { done = true; });
      w.setOptimiseSeconds (0);
      w.startNesting ();
      for (int k = 0; k < 1200 && !done; ++k) pump (50);
      QObject::disconnect (conn);
      return done;
   };
   CHECK (w.newProject (true));
   w.setSheetSize (1000, 600);
   w.loadDemo (1);
   CHECK (nest ());
   pump (200);
   auto skeletonCuts = [&] {
      int n = 0;
      for (const auto &plan : w.cutPlan ())
         for (const auto &c : plan.contours) n += c.item == -2;
      return n;
   };
   CHECK (!w.skeletonCut () && skeletonCuts () == 0);
   QToolButton *chip = nullptr;
   for (auto *c : w.findChildren<QToolButton *> ("chip")) if (c->text ().startsWith (QString::fromUtf8 ("Esqueleto"))) chip = c;
   CHECK (chip != nullptr);
   if (chip) chip->click ();
   pump (200);
   CHECK (w.skeletonCut ());
   w.setSkeletonCut (true, 300); // the size last chosen is remembered: start from a known one
   pump (200);
   const int at300 = skeletonCuts ();
   std::printf ("skeleton: %d cuts at %.0f mm\n", at300, w.skeletonStep ());
   CHECK (w.skeletonCut () && at300 > 5);
   CHECK (chip && chip->isChecked () && chip->text ().contains (QString::number (int (w.skeletonStep ()))));
   w.setRemnantCut (true);
   pump (100);
   w.grab ().save ("ui_69_skeleton.png");
   {
      w.setCutPathVisible (true);
      pump (100);
      w.view ()->fitInView (QRectF (-10, -10, 1020, 620), Qt::KeepAspectRatio);
      w.view ()->showSheet (4);
      pump (150);
      w.grab ().save ("ui_69b_skeleton_path.png");
      w.view ()->fitAll ();
      w.setCutPathVisible (false);
   }
   w.setRemnantCut (false);
   w.setSkeletonCut (true, 150);
   pump (200);
   CHECK (skeletonCuts () > at300);
   const auto progs = w.programs (nestalis::PostProcessor::byId ("iso"));
   CHECK (!progs.empty () && progs.front ().second.contains ("troceado del esqueleto"));
   // Kept in the project.
   CHECK (w.saveProject ("skeleton.nestalis"));
   CHECK (w.newProject (true));
   w.setSkeletonCut (false); // like the other cutting options, it stays as it was for a new job
   CHECK (w.openProject ("skeleton.nestalis"));
   pump (200);
   CHECK (w.skeletonCut () && std::abs (w.skeletonStep () - 150.0) < 1e-6 && skeletonCuts () > at300);
   w.setSkeletonCut (false);
   pump (100);
   CHECK (skeletonCuts () == 0);
   // Rotations every 15°: 24 angles, and the parts still never overlap.
   QComboBox *rotations = nullptr;
   for (auto *c : w.findChildren<QComboBox *> ()) if (c->count () == 5 && c->itemText (4).contains ("15")) rotations = c;
   CHECK (rotations != nullptr);
   if (rotations) {
      CHECK (w.newProject (true));
      std::vector<Part> parts;
      for (const char *id : {"L_bracket", "T_profile", "Z_profile", "large_bracket"}) {
         Part p = demoPart (id);
         p.copies = 3;
         if (!p.shape.outer.empty ()) parts.push_back (p);
      }
      w.addParts (parts, "rot");
      rotations->setCurrentIndex (4);
      CHECK (nest ());
      pump (100);
      bool odd = false;
      for (const auto &it : w.manualLayout ().items ()) odd |= std::fmod (it.rotationDeg, 90.0) > 1e-6;
      std::printf ("rotations every 15: %d parts, some at odd angles: %s\n", int (w.manualLayout ().items ().size ()), odd ? "yes" : "no");
      CHECK (!w.manualLayout ().items ().empty () && w.manualLayout ().solution ().unplaced.empty ());
      rotations->setCurrentIndex (2);
   }
}

// ---- the part in 3D: flat with its thickness, folded along its bend lines, picked, exported
static void bentPart (MainWindow &w)
{
   using nestalis::BendSettings;
   // A channel 30 × 60 × 30 outside, 200 long, in 2 mm sheet with a 2 mm radius.
   {
      BentPartDialog dlg (2.0, 7.85, &w);
      dlg.show ();
      dlg.setSheet (2.0, 2.0, 0.33);
      dlg.setOutside (true);
      dlg.setKind (BentPartDialog::Channel);
      dlg.setAngle (90.0);
      dlg.setSizes ({30.0, 60.0, 30.0});
      dlg.setDepth (200.0);
      pump (200);
      BendSettings s;
      s.thickness = 2.0;
      s.innerRadius = 2.0;
      const double flat = 120.0 - 2.0 * nestalis::bendDeduction (90.0, s);
      const auto &f = dlg.pattern ();
      std::printf ("bent: channel flat %.3f x %.3f (expected %.3f x 200), %zu bends\n", f.width, f.height, flat, f.part.marks.size ());
      CHECK (f.problem.empty () && std::abs (f.width - flat) < 1e-6 && std::abs (f.height - 200.0) < 1e-6 && f.part.marks.size () == 2);
      const auto b = dlg.view3D ()->mesh ().bounds ().size ();
      std::vector<double> dims {b.x, b.y, b.z};
      std::sort (dims.begin (), dims.end ());
      std::printf ("bent: folded %.2f x %.2f x %.2f\n", dims[0], dims[1], dims[2]);
      CHECK (std::abs (dims[0] - 30.0) < 0.1 && std::abs (dims[1] - 60.0) < 0.1 && std::abs (dims[2] - 200.0) < 0.1);
      const nestalis::Part p = dlg.part ();
      CHECK (p.bendAngles.size () == 2 && p.bendAngles[0] == 90.0 && QString::fromStdString (p.id).startsWith (I18n::text ("Channel") + " 30×60×30"));
      dlg.grab ().save ("ui_84_bent_channel.png");
      // The flat pattern's dimensions: edge, bend lines, edge across; the length along.
      {
         dlg.grab ();
         double across = 0.0;
         int lines = 0;
         bool along = false;
         for (const QString &d : dlg.flatDimensions ()) {
            const double v = QLocale ().toDouble (d.section (' ', 1));
            if (d.startsWith ("across")) {
               across += v;
               ++lines;
            } else {
               along = along || std::abs (v - 200.0) < 0.01;
            }
         }
         std::printf ("bent: flat dimensions %s\n", qPrintable (dlg.flatDimensions ().join (", ")));
         CHECK (lines == 3 && std::abs (across - flat) < 0.03 && along);
      }
      // The 3D view or the flat pattern over the whole right side, the other hidden, and back.
      {
         QToolButton *expand3d = nullptr, *expandFlat = nullptr;
         QWidget *flatView = nullptr;
         for (QToolButton *b : dlg.findChildren<QToolButton *> ("cornerTool")) {
            if (b->property ("cornerName").toString () != QLatin1String ("expand")) {
               continue;
            }
            QWidget *host = b->parentWidget ()->parentWidget (); // the button's row, then the view
            if (host == dlg.view3D ()) {
               expand3d = b;
            } else {
               expandFlat = b;
               flatView = host;
            }
         }
         CHECK (expand3d && expandFlat && flatView);
         if (expand3d && expandFlat && flatView) {
            const int h = dlg.view3D ()->height ();
            expand3d->click ();
            pump (100);
            CHECK (!flatView->isVisible () && dlg.view3D ()->height () > h + 60);
            expand3d->click ();
            pump (50);
            expandFlat->click ();
            pump (100);
            CHECK (!dlg.view3D ()->isVisible () && flatView->isVisible ());
            dlg.grab ().save ("ui_84b_bent_flat_alone.png");
            expandFlat->click ();
            pump (50);
            CHECK (dlg.view3D ()->isVisible () && flatView->isVisible ());
         }
      }
      // Holes on the base: four of 10 mm, 25 mm from the ends; too many are refused.
      dlg.setHoles (1, 10.0, 4, 25.0);
      pump (100);
      std::printf ("bent: %zu holes, %s\n", dlg.pattern ().part.shape.holes.size (), dlg.pattern ().problem.c_str ());
      CHECK (dlg.pattern ().problem.empty () && dlg.pattern ().part.shape.holes.size () == 4);
      dlg.grab ().save ("ui_93_bent_holes.png");
      dlg.setHoles (1, 10.0, 40, 25.0);
      pump (50);
      CHECK (!dlg.pattern ().problem.empty ());
      dlg.setHoles (1, 10.0, 0, 25.0);
      pump (50);
      CHECK (dlg.pattern ().problem.empty () && dlg.pattern ().part.shape.holes.empty ());
      // A hat, and a tray.
      dlg.setKind (BentPartDialog::Hat);
      dlg.setSizes ({20.0, 30.0, 40.0});
      pump (100);
      CHECK (dlg.pattern ().problem.empty () && dlg.pattern ().part.marks.size () == 4);
      dlg.grab ().save ("ui_85_bent_hat.png");
      dlg.setKind (BentPartDialog::Tray);
      dlg.setSizes ({300.0, 200.0, 40.0, 0.5});
      pump (100);
      const auto t = dlg.view3D ()->mesh ().bounds ().size ();
      std::printf ("bent: tray folded %.2f x %.2f x %.2f\n", t.x, t.y, t.z);
      CHECK (dlg.pattern ().problem.empty () && std::abs (t.x - 300.0) < 0.1 && std::abs (t.y - 200.0) < 0.1 && std::abs (t.z - 40.0) < 0.1);
      dlg.grab ().save ("ui_86_bent_tray.png");
      // Your own profile; a leg too short for its bend is refused (the button off).
      dlg.setCustom ({40.0, 25.0, 25.0, 40.0}, {90.0, 45.0, -135.0});
      pump (100);
      CHECK (dlg.pattern ().problem.empty () && dlg.pattern ().part.marks.size () == 3);
      dlg.grab ().save ("ui_87_bent_custom.png");
      dlg.setCustom ({1.0, 40.0}, {90.0});
      pump (50);
      QPushButton *ok = nullptr;
      for (auto *b : dlg.findChildren<QPushButton *> ()) {
         if (b->text () == I18n::text ("Add to the parts")) ok = b;
      }
      CHECK (!dlg.pattern ().problem.empty () && ok && !ok->isEnabled ());
      dlg.reject ();
   }
   // From the menu: the part goes into the list with its bend lines.
   {
      CHECK (w.newProject (true));
      QAction *action = nullptr;
      for (QAction *a : w.findChildren<QAction *> ()) {
         if (a->iconText () == I18n::text ("Bent part")) action = a;
      }
      CHECK (action != nullptr);
      if (!action) return;
      QTimer::singleShot (300, [] {
         if (auto *d = qobject_cast<BentPartDialog *> (QApplication::activeModalWidget ())) {
            d->setKind (BentPartDialog::Angle);
            d->setSizes ({50.0, 30.0});
            for (auto *b : d->findChildren<QPushButton *> ()) {
               if (b->text () == I18n::text ("Add to the parts")) b->click ();
            }
         }
      });
      action->trigger ();
      pump (200);
      const auto &parts = w.partList ();
      CHECK (parts.size () == 1 && parts[0].marks.size () == 1 && parts[0].bendAngles.size () == 1);
      if (!parts.empty ()) std::printf ("bent: added \"%s\"\n", parts[0].id.c_str ());
   }
   // Part check (F8): a hole too near the bend and a short flange.
   {
      auto rect = [] (double x, double y, double wd, double h) {
         const i64 S = Config::SCALE;
         return Ring {{static_cast<i64> (x * S), static_cast<i64> (y * S)}, {static_cast<i64> ((x + wd) * S), static_cast<i64> (y * S)},
                      {static_cast<i64> ((x + wd) * S), static_cast<i64> ((y + h) * S)}, {static_cast<i64> (x * S), static_cast<i64> ((y + h) * S)}};
      };
      BentPartDialog dlg (2.0, 7.85, &w);
      dlg.setSheet (2.0, 2.0, 0.33);
      dlg.setOutside (true);
      dlg.setKind (BentPartDialog::Channel);
      dlg.setAngle (90.0);
      dlg.setSizes ({30.0, 80.0, 6.0});
      dlg.setDepth (120.0);
      Part bracket = dlg.part ();
      bracket.id = "bracket";
      const double line = bracket.marks[0].front ().x * Config::invSCALE ();
      bracket.shape.holes.push_back (rect (line + 3.0, 40.0, 10.0, 10.0)); // 3 mm from the first bend
      w.addParts ({bracket}, "bends");
      pump (100);
      const std::vector<PartCheckRow> rows = w.partCheckRows ();
      CHECK (rows.size () == 2);
      if (rows.size () != 2) return;
      PartCheckDialog dlg2 (rows, {}, &w);
      dlg2.resize (1000, 620);
      dlg2.show ();
      pump (100);
      const auto &issues = dlg2.issues ();
      std::printf ("bent: check %s\n", PartCheckDialog::summary (issues[1]).toUtf8 ().constData ());
      auto has = [&] (PartIssue::Kind k) {
         return std::any_of (issues[1].begin (), issues[1].end (), [k] (const PartIssue &i) { return i.kind == k; });
      };
      CHECK (issues[0].empty () && has (PartIssue::HoleNearBend) && has (PartIssue::ShortFlange));
      dlg2.grab ().save ("ui_88_bend_check.png");
   }
   // Part details: the bends, its size folded, the bending cost and the part in 3D.
   {
      QuoteSettings qs = Quoting::loadSettings ();
      const QuoteSettings keep = qs;
      qs.pricePerBend = 0.8;
      Quoting::saveSettings (qs);
      PartInfoDialog info (w.partInfoInput (1));
      info.resize (900, 640);
      info.show ();
      pump (150);
      const PartFigures f = PartInfoDialog::figures (w.partInfoInput (1));
      std::printf ("bent: details %d bends, folded %.1f x %.1f x %.1f, %.2f EUR\n", f.bends, f.folded[0], f.folded[1], f.folded[2], f.bendingCost);
      std::vector<double> dims {f.folded[0], f.folded[1], f.folded[2]};
      std::sort (dims.begin (), dims.end ());
      CHECK (f.bends == 2 && std::abs (f.bendingCost - 1.6) < 1e-9 && info.view3D () != nullptr);
      CHECK (std::abs (dims[0] - 30.0) < 0.1 && std::abs (dims[1] - 80.0) < 0.1 && std::abs (dims[2] - 120.0) < 0.1);
      info.grab ().save ("ui_89_bent_details.png");
      // The quote: so much a bend, in the table and in the total.
      w.setOptimiseSeconds (1);
      bool done = false;
      auto conn = QObject::connect (&w, &MainWindow::nestingFinished, [&] { done = true; });
      w.startNesting ();
      for (int k = 0; k < 2000 && !done; ++k) pump (50);
      QObject::disconnect (conn);
      CHECK (done);
      pump (150);
      const ManualLayout &L = w.manualLayout ();
      std::vector<std::vector<int>> itemsOf (L.sheetCount ());
      for (size_t i = 0; i < L.items ().size (); ++i) itemsOf[L.items ()[i].binIndex].push_back (static_cast<int> (i));
      QuoteDialog quote (L, w.cutPlan (), itemsOf, w.machine (), w.machine ().params, &w);
      quote.resize (1100, 640);
      quote.show ();
      pump (150);
      const Quote &q = quote.quote ();
      std::printf ("bent: quote %d bends, %.2f EUR of %.2f\n", q.bends, q.bendingCost, q.total);
      CHECK (q.bends == 3 && std::abs (q.bendingCost - 2.4) < 1e-9 && std::abs (q.subtotal - q.materialCost - q.machineCost - 2.4) < 1e-6);
      quote.grab ().save ("ui_90_bent_quote.png");
      CHECK (quote.exportPdf ("bent_quote.pdf"));
      CHECK (w.exportWorkSheet ("bent_shop.pdf"));
      Quoting::saveSettings (keep);
   }
}

static void pressBrake (MainWindow &w)
{
   // The press brake's settings and what they give for 2 mm.
   const PressBrakeSettings keep = PressBrakeSettings::load ();
   {
      PressBrakeDialog dlg (2.0, &w);
      PressBrakeSettings s = keep;
      s.press.vOpening = 0.0;
      s.press.length = 3000.0;
      s.press.maxForce = 100.0;
      s.press.tensile = 420.0;
      dlg.setSettings (s);
      dlg.resize (560, 420);
      dlg.show ();
      pump (100);
      auto *figures = dlg.findChild<QLabel *> ("pressFigures");
      std::printf ("press: %s\n", figures ? figures->text ().toUtf8 ().constData () : "(none)");
      CHECK (figures && figures->text ().contains ("12"));
      dlg.grab ().save ("ui_91_press_brake.png");
   }
   // A press brake too weak for the bracket (a 120 mm bend of 2 mm: about 2.4 t).
   PressBrakeSettings weak = keep;
   weak.press.vOpening = 0.0;
   weak.press.maxForce = 2.0;
   weak.press.length = 3000.0;
   weak.press.tensile = 420.0;
   weak.check = true;
   weak.save ();
   const std::vector<PartCheckRow> rows = w.partCheckRows ();
   bool heavy = false;
   for (const PartCheckRow &r : rows) {
      for (const PartIssue &i : nestalis::checkPart (r.part, r.params)) {
         heavy = heavy || (r.part.id == "bracket" && i.kind == PartIssue::BendTooHeavy);
      }
   }
   CHECK (heavy);
   // The bending sheet: a page a part that bends.
   PressBrakeSettings normal = keep;
   normal.press.maxForce = 100.0;
   normal.save ();
   BendSheet::Input in;
   for (const auto &p : w.partList ()) in.parts.push_back ({p, 1});
   const int pages = BendSheet::pages (in);
   std::printf ("press: bending sheet of %d pages\n", pages);
   CHECK (pages == 2);
   // The K factor of a test strip: one developed with K = 0.42 gives it back.
   {
      nestalis::BendSettings s;
      s.thickness = 2.0;
      s.innerRadius = 2.0;
      s.kFactor = 0.42;
      nestalis::Profile strip;
      strip.legs = {60.0, 40.0};
      strip.angles = {90.0};
      const double flat = nestalis::developProfile (strip, s).width;
      KFactorDialog k (2.0, 2.0, &w);
      k.setMeasures (flat, 60.0, 40.0, 90.0, true);
      k.show ();
      pump (80);
      std::printf ("press: K from a strip of %.2f mm: %.3f\n", flat, k.kFactor ());
      CHECK (std::abs (k.kFactor () - 0.42) < 2e-3); // the strip length typed to the hundredth
      k.grab ().save ("ui_95_k_factor.png");
   }
   // Bending costed by the hour: a set-up for each kind of part that bends, and each bend.
   {
      PressBrakeSettings timed = normal;
      timed.press.costPerHour = 60.0;
      timed.press.setupMinutes = 10.0;
      timed.press.secondsPerBend = 12.0;
      timed.save ();
      QuoteSettings qs = Quoting::loadSettings ();
      const double perBend = qs.pricePerBend;
      CHECK (qs.press.costPerHour == 60.0);
      const ManualLayout &L = w.manualLayout ();
      if (!L.items ().empty ()) {
         std::vector<std::vector<int>> itemsOf (L.sheetCount ());
         for (size_t i = 0; i < L.items ().size (); ++i) itemsOf[L.items ()[i].binIndex].push_back (static_cast<int> (i));
         QuoteDialog quote (L, w.cutPlan (), itemsOf, w.machine (), w.machine ().params, &w);
         const Quote &q = quote.quote ();
         const double seconds = q.bendSetups * 600.0 + q.bends * 12.0;
         std::printf ("press: quote %d bends, %d set-ups, %.0f s, %.2f EUR\n", q.bends, q.bendSetups, q.bendingSeconds, q.bendingCost);
         CHECK (q.bends > 0 && q.bendSetups > 0 && std::abs (q.bendingSeconds - seconds) < 1e-6
                && std::abs (q.bendingCost - (seconds / 60.0 + q.bends * perBend)) < 1e-6);
         quote.resize (1100, 640);
         quote.show ();
         pump (100);
         quote.grab ().save ("ui_96_quote_press_time.png");
      }
      PressBrakeDialog dlg (2.0, &w);
      dlg.resize (600, 560);
      dlg.show ();
      pump (100);
      dlg.grab ().save ("ui_97_press_brake_time.png");
   }
   CHECK (w.exportBendSheet ("bent_sheet.pdf"));
   CHECK (w.exportFlatPatterns ("flat_patterns.dxf"));
   {
      const nestalis::DxfImportResult back = nestalis::DxfImport::fromFile ("flat_patterns.dxf", "p");
      size_t bends = 0, before = 0;
      for (const auto &p : back.parts) bends += nestalis::foldingLines (p).size ();
      for (const auto &p : w.partList ()) before += nestalis::foldingLines (p).size ();
      std::printf ("press: flat patterns read back: %zu parts, %zu bends (of %zu)\n", back.parts.size (), bends, before);
      CHECK (back.parts.size () == w.partList ().size () && bends == before);
   }
   CHECK (QFileInfo ("bent_sheet.pdf").size () > 20000);
   keep.save ();
}

// ---- the bent part examples that come with the program
static void bentExamples (MainWindow &w)
{
   const QString folder = MainWindow::examplesFolder ();
   CHECK (w.newProject (true));
   CHECK (w.loadSvgFile (QDir (folder).filePath ("05 Bent parts (flat patterns).dxf")));
   pump (100);
   const std::vector<nestalis::Part> parts = w.partList ();
   std::printf ("bent examples: %zu parts\n", parts.size ());
   CHECK (parts.size () == 8);
   nestalis::BendSettings s;
   s.thickness = 2.0;
   s.innerRadius = 2.0;
   int folded = 0, copies = 0;
   for (const auto &p : parts) {
      const nestalis::Solid3D solid = PartInfoDialog::folded (p, s);
      const auto b = solid.mesh.bounds ().size ();
      std::printf ("  %-40s x%d  %zu bends  folded %.1f x %.1f x %.1f %s\n", p.id.c_str (), p.copies, nestalis::foldingLines (p).size (), b.x, b.y, b.z,
                   solid.problem.c_str ());
      folded += solid.problem.empty () && solid.bends == int (nestalis::foldingLines (p).size ()) && b.z > 5.0;
      copies += p.copies;
   }
   CHECK (folded == 8 && copies == 28);
   // The plate's hole too near its bend, found by F8.
   bool near = false;
   for (const PartCheckRow &r : w.partCheckRows ()) {
      for (const PartIssue &i : nestalis::checkPart (r.part, r.params)) {
         near = near || (r.part.id.rfind ("Plate", 0) == 0 && i.kind == PartIssue::HoleNearBend);
      }
   }
   CHECK (near);
   // The nested job.
   CHECK (w.newProject (true));
   CHECK (w.openProject (QDir (folder).filePath ("06 Bent parts nested job.nestalis")));
   pump (300);
   std::printf ("bent job: %zu placed on %d sheets\n", w.manualLayout ().items ().size (), w.manualLayout ().sheetCount ());
   CHECK (w.manualLayout ().items ().size () == 28);
   w.grab ().save ("ui_94_bent_job.png");
   CHECK (w.exportBendSheet ("bent_examples_sheet.pdf"));
   CHECK (w.exportWorkSheet ("bent_examples_shop.pdf"));
}

// ---- production: sheets marked as cut, the job log's chart, part drawings
static void production (MainWindow &w)
{
   // The bent parts job (from bentExamples): two sheets.
   const int sheets = w.manualLayout ().sheetCount ();
   std::printf ("production: %d sheets\n", sheets);
   CHECK (sheets >= 2);
   if (sheets < 2) return;
   w.setAllSheetsCut (false);
   const size_t logged = JobLog::load ().size ();
   w.setSheetCut (0, true);
   pump (100);
   CHECK (w.sheetsCut () == 1 && w.cutSheets ().size () >= 1 && w.cutSheets ()[0]);
   w.grab ().save ("ui_98_sheets_cut.png");
   // Kept in the project.
   CHECK (w.saveProject ("production.nestalis"));
   CHECK (w.newProject (true));
   CHECK (w.sheetsCut () == 0);
   CHECK (w.openProject ("production.nestalis"));
   pump (200);
   std::printf ("production: after reopening, %d of %d cut\n", w.sheetsCut (), w.manualLayout ().sheetCount ());
   CHECK (w.sheetsCut () == 1);
   // The rest, one after the other: the job goes into the log once, when the last one is cut.
   while (w.markNextSheetCut ()) {
   }
   pump (50);
   const std::vector<JobRecord> records = JobLog::load ();
   std::printf ("production: %d of %d cut, sheet count %d, log at %s\n", w.sheetsCut (), sheets, w.manualLayout ().sheetCount (), JobLog::path ().toUtf8 ().constData ());
   std::printf ("production: log %zu -> %zu, last «%s»\n", logged, records.size (), records.empty () ? "" : records.back ().result.toUtf8 ().constData ());
   CHECK (w.sheetsCut () == sheets && records.size () == logged + 1);
   w.setAllSheetsCut (true);
   CHECK (JobLog::load ().size () == logged + 1); // not twice
   {
      JobLogDialog log ([] (const QString &) {}, &w);
      log.show ();
      pump (100);
      CHECK (log.findChild<QWidget *> ("jobLogChart") != nullptr);
      log.grab ().save ("ui_99_job_log_chart.png");
   }
   w.setAllSheetsCut (false);
   CHECK (w.sheetsCut () == 0);

   // Part drawings: holes found and measured, a standard scale, a page a part.
   CHECK (std::abs (PartDrawings::scaleFor (300, 200, 200, 150) - 0.5) < 1e-12);
   CHECK (PartDrawings::scaleText (0.5) == "1:2" && PartDrawings::scaleText (2.0) == "2:1");
   const std::vector<nestalis::Part> parts = w.partList ();
   bool channel = false;
   for (const auto &p : parts) {
      if (p.id.rfind ("Channel", 0) != 0) continue;
      const auto holes = PartDrawings::holes (p);
      std::printf ("production: %s: %zu holes, the first Ø%.2f at %.2f, %.2f\n", p.id.c_str (), holes.size (), holes.empty () ? 0.0 : holes[0].diameter,
                   holes.empty () ? 0.0 : holes[0].x, holes.empty () ? 0.0 : holes[0].y);
      channel = holes.size () == 4 && std::abs (holes[0].diameter - 9.0) < 0.05;
   }
   CHECK (channel);
   CHECK (w.exportPartDrawings ("part_drawings.pdf"));
   CHECK (QFileInfo ("part_drawings.pdf").size () > 20000);
   CHECK (w.exportPartDrawings ("one_drawing.pdf", 1));
}

// Every option added lately must be reachable from the menus (and so from Ctrl+K): an action used in
// a menu before it was made would leave a hole there and no error.
static void menusHaveEverything (MainWindow &w)
{
   QStringList texts;
   std::function<void (const QList<QAction *> &)> walk = [&] (const QList<QAction *> &actions) {
      for (QAction *a : actions) {
         if (a->menu ()) {
            walk (a->menu ()->actions ());
         } else if (!a->isSeparator ()) {
            texts << a->text ();
         }
      }
   };
   walk (w.menuBar ()->actions ());
   const char *wanted[] = {"&Bent part…",        "Press brake…",           "&Bending sheet (PDF)…", "Export &flat patterns (DXF)…",
                           "Part &drawings (PDF)…", "Mark the next sheet as &cut", "Clear the sheets cut", "&What's new",
                           "&Report a problem…", "Translate Nestalis…",    "Job &log…",             "&About Nestalis"};
   int missing = 0;
   for (const char *t : wanted) {
      if (!texts.contains (I18n::text (t))) {
         std::printf ("menus: «%s» is not in the menus\n", t);
         ++missing;
      }
   }
   std::printf ("menus: %d options, %d of the newest missing\n", int (texts.size ()), missing);
   CHECK (missing == 0);
   // The Language button of the ribbon opens the same menu, with Translate at its foot.
   QMenu *languages = nullptr;
   for (QMenu *m : w.findChildren<QMenu *> ()) {
      for (QAction *a : m->actions ()) {
         if (a->text () == I18n::text ("Translate Nestalis…")) languages = m;
      }
   }
   CHECK (languages != nullptr && languages->actions ().size () >= 7);
}

// ---- the part editor's drawing tools: erase, slot, measure, a bend parallel to a side, Delete
static void editorTools (MainWindow &w)
{
   PartEditor ed (&w);
   ed.resize (1200, 780);
   ed.show ();
   pump (100);
   std::printf ("tools: editor %d x %d (smallest %d x %d)\n", ed.width (), ed.height (), ed.minimumSizeHint ().width (), ed.minimumSizeHint ().height ());
   CHECK (ed.minimumSizeHint ().width () <= 1280 && ed.minimumSizeHint ().height () <= 815); // no taller than before the new tools (789 in Spanish, 813 in Chinese)
   // No text cut short in the side panel, in any language (buttons, radio buttons and check boxes clip, they do not elide).
   CHECK (ed.findChild<QAbstractButton *> ("targetOutline") && ed.findChild<QAbstractButton *> ("targetHole") && ed.findChild<QAbstractButton *> ("snapToGrid"));
   if (auto *side = ed.findChild<QWidget *> ("editorSide")) {
      for (auto *b : side->findChildren<QAbstractButton *> ()) {
         if (b->isVisible () && b->sizeHint ().width () > b->width ()) {
            std::printf ("tools: «%s» needs %d px, has %d\n", b->text ().toUtf8 ().constData (), b->sizeHint ().width (), b->width ());
            CHECK (b->sizeHint ().width () <= b->width ());
         }
      }
   } else {
      CHECK (false);
   }
   auto close = [] (double a, double b, double tol) { return std::abs (a - b) <= tol; };
   auto tool = [&ed] (PartCanvas::Tool t) {
      if (auto *b = ed.findChild<QToolButton *> (QStringLiteral ("tool%1").arg (int (t)))) b->click ();
      pump (10);
   };
   PartCanvas *c = ed.canvas ();
   auto lastMessage = std::make_shared<QString> ();
   QObject::connect (c, &PartCanvas::message, [lastMessage] (const QString &m) { *lastMessage = m; });
   Drawing plate;
   plate.rings << PartGeometry::rectangle (QPointF (100, 50), 200, 100);
   plate.rings << PartGeometry::circle (QPointF (40, 50), 20);
   plate.marks << QPolygonF (QVector<QPointF> {QPointF (150, 0), QPointF (150, 100)});
   plate.bends << 90.0;
   c->setDrawing (plate, true);
   c->fitView ();
   pump (50);
   // As after closing an outline or opening a part: what is drawn now are holes.
   if (auto *hole = ed.findChild<QRadioButton *> ("targetHole")) hole->click ();
   pump (10);
   auto mouse = [c] (QEvent::Type type, const QPointF &mm, Qt::MouseButton button = Qt::LeftButton) {
      const QPoint at = c->screenPoint (mm).toPoint ();
      QMouseEvent e (type, at, c->mapToGlobal (at), type == QEvent::MouseMove ? Qt::NoButton : button,
                     type == QEvent::MouseButtonRelease || type == QEvent::MouseMove ? Qt::NoButton : button, Qt::NoModifier);
      QApplication::sendEvent (c, &e);
   };
   auto click = [&] (const QPointF &mm) {
      mouse (QEvent::MouseMove, mm);
      mouse (QEvent::MouseButtonPress, mm);
      mouse (QEvent::MouseButtonRelease, mm);
      pump (20);
   };
   // The tool buttons are there, with their shortcuts.
   for (int t : {int (PartCanvas::Tool::Erase), int (PartCanvas::Tool::Slot), int (PartCanvas::Tool::Measure)}) {
      CHECK (ed.findChild<QToolButton *> (QStringLiteral ("tool%1").arg (t)) != nullptr);
   }
   // Erase: the bend line under the cursor lights up, a click removes it; then the hole.
   tool (PartCanvas::Tool::Erase);
   CHECK (c->tool () == PartCanvas::Tool::Erase);
   mouse (QEvent::MouseMove, QPointF (40, 50));
   pump (50);
   ed.grab ().save ("ui_103_editor_erase.png");
   click (QPointF (150, 60));
   std::printf ("tools: after erasing a line, %d lines, %d rings\n", int (c->drawing ().marks.size ()), int (c->drawing ().rings.size ()));
   CHECK (c->drawing ().marks.isEmpty () && c->drawing ().bends.isEmpty () && c->drawing ().rings.size () == 2);
   click (QPointF (40, 50));
   CHECK (c->drawing ().rings.size () == 1);
   click (QPointF (100, 20)); // the outline is not erased
   CHECK (c->drawing ().rings.size () == 1);
   c->undo ();
   CHECK (c->drawing ().rings.size () == 2);
   // Slot: dragging a box 60 × 16 gives an oblong hole with round ends.
   tool (PartCanvas::Tool::Slot);
   const QPolygonF slot = PartCanvas::slotRing (QPointF (0, 0), QPointF (60, 16));
   const QRectF sb = slot.boundingRect ();
   double slotArea = 0.0;
   for (int i = 0; i < slot.size (); ++i) {
      const QPointF a = slot[i], b = slot[(i + 1) % slot.size ()];
      slotArea += a.x () * b.y () - b.x () * a.y ();
   }
   slotArea = std::abs (slotArea) / 2.0;
   std::printf ("tools: slot %.2f x %.2f, area %.1f (exact %.1f)\n", sb.width (), sb.height (), slotArea, 44.0 * 16.0 + M_PI * 64.0);
   CHECK (close (sb.width (), 60, 1e-9) && close (sb.height (), 16, 1e-9) && std::abs (slotArea - (44.0 * 16.0 + M_PI * 64.0)) < 2.0);
   mouse (QEvent::MouseMove, QPointF (120, 40));
   mouse (QEvent::MouseButtonPress, QPointF (120, 40));
   mouse (QEvent::MouseMove, QPointF (180, 60));
   mouse (QEvent::MouseButtonRelease, QPointF (180, 60));
   pump (30);
   std::printf ("tools: after the slot drag, %d rings, %s\n", int (c->drawing ().rings.size ()), lastMessage->toUtf8 ().constData ());
   CHECK (c->drawing ().rings.size () == 3 && close (c->drawing ().rings[2].boundingRect ().width (), 60, 1e-6));
   // Measure: from corner to corner of the plate.
   tool (PartCanvas::Tool::Measure);
   click (QPointF (0, 0));
   click (QPointF (200, 100));
   std::printf ("tools: measured %s\n", c->measureText ().toUtf8 ().constData ());
   CHECK (c->measureText ().contains (QLocale ().toString (223.61, 'f', 2)) && c->measureText ().contains ("ΔX 200"));
   ed.grab ().save ("ui_104_editor_measure.png");
   // A bend line 30 mm in from the top side, folding down, from edge to edge.
   ed.pendingSide_ = [] (DecimalSpinBox *distance, DecimalSpinBox *angle) {
      distance->setValue (30.0);
      angle->setValue (-90.0);
      return true;
   };
   // With the Bend line tool, a click on the top side (no drag).
   tool (PartCanvas::Tool::Bend);
   click (QPointF (100, 0));
   std::printf ("tools: bend click, %d lines, %s\n", int (c->drawing ().marks.size ()), lastMessage->toUtf8 ().constData ());
   CHECK (c->drawing ().marks.size () == 1);
   if (c->drawing ().marks.size () == 1) {
      const QPolygonF m = c->drawing ().marks[0];
      std::printf ("tools: parallel bend from (%.1f, %.1f) to (%.1f, %.1f), %.0f°\n", m.first ().x (), m.first ().y (), m.last ().x (), m.last ().y (),
                   c->drawing ().bend (0));
      CHECK (close (m.first ().y (), 30, 1e-6) && close (m.last ().y (), 30, 1e-6) && close (std::abs (m.last ().x () - m.first ().x ()), 200, 1e-6)
             && c->drawing ().bend (0) == -90.0);
   }
   // Delete: the bend line selected (as just added), removed with the button.
   auto *del = ed.findChild<QPushButton *> ("deleteSelected");
   tool (PartCanvas::Tool::Edit);
   c->selectMark (0);
   pump (20);
   CHECK (del && del->isEnabled ());
   if (del) del->click ();
   pump (20);
   CHECK (c->drawing ().marks.isEmpty () && !del->isEnabled ());
   // L, then a click on the left side: a line 25 mm in, as the dialog says.
   ed.pendingSide_ = [] (DecimalSpinBox *distance, DecimalSpinBox *angle) {
      distance->setValue (25.0);
      angle->setValue (90.0);
      return true;
   };
   c->startPickingSide ();
   CHECK (c->pickingSide ());
   click (QPointF (0, 50));
   CHECK (!c->pickingSide () && c->drawing ().marks.size () == 1 && close (c->drawing ().marks[0].first ().x (), 25, 1e-6));
   ed.grab ().save ("ui_105_editor_tools.png");
   ed.pendingSide_ = nullptr;
}

// ---- postprocessors for any machine: tabs of options, the check, learning from a program, the finder
static void anyMachine (MainWindow &w)
{
   CHECK (w.newProject (true));
   w.loadDemo (1);
   w.setManualMode (true);
   pump (100);
   for (const char *id : {"large_panel", "L_bracket", "large_disc", "ring"}) {
      w.view ()->placePart (demoPart (id));
   }
   pump (300);
   QDir ().mkpath ("posts");
   const MachineProfile keep = w.machine ();
   CHECK (w.exportGcode ("posts/any_machine.nc")); // the plans of the job, up to date
   // Every built-in passes its own check with this job.
   int checked = 0;
   for (const auto &post : nestalis::PostProcessor::builtIns ()) {
      const nestalis::PostProcessor::Check c = w.checkPost (post);
      CHECK (c.ok && c.contours > 0);
      if (!c.ok) {
         std::printf ("any machine: %s fails its check: %s\n", post.id.c_str (), c.problems.empty () ? "" : c.problems.front ().c_str ());
      }
      checked += c.ok;
   }
   std::printf ("any machine: %d postprocessors checked with the job\n", checked);
   PostDialog dlg (QString::fromStdString (keep.post.toStdString ()), [&] (const nestalis::PostProcessor &p) {
      const auto files = w.programs (p);
      return files.empty () ? QString () : QString::fromUtf8 (files.front ().second);
   }, &w);
   dlg.setChecker ([&] (const nestalis::PostProcessor &p) { return w.checkPost (p); });
   dlg.resize (1280, 800);
   dlg.show ();
   pump (200);
   CHECK (dlg.tabs () && dlg.tabs ()->count () == 6);
   CHECK (dlg.findChild<QPushButton *> ("findMachine") && dlg.findChild<QPushButton *> ("learnPost"));
   CHECK (dlg.select ("essi"));
   pump (300);
   std::printf ("any machine: ESSI %s\n", dlg.previewText ().left (20).simplified ().toUtf8 ().constData ());
   CHECK (dlg.previewText ().startsWith ("%\n5\n") || dlg.previewText ().startsWith ("%\n"));
   CHECK (dlg.checkText ().contains (QString::fromUtf8 ("✓")));
   dlg.tabs ()->setCurrentIndex (1);
   pump (100);
   dlg.grab ().save ("ui_106_post_essi.png");
   // Learning from a program of another CAM: gas before the beam, N0001, no spaces, decimal points.
   {
      QFile f ("posts/JOB42.NC");
      CHECK (f.open (QIODevice::WriteOnly));
      f.write ("%\r\nO0042\r\n(LASER JOB 42)\r\nN0001G90G21\r\nN0002G00X10.Y10.\r\nN0003M102\r\nN0004M103\r\n"
               "N0005G01X100.Y10.F3000.\r\nN0006X100.Y60.\r\nN0007X10.Y60.\r\nN0008X10.Y10.\r\nN0009M104\r\nN0010M105\r\n"
               "N0011G00X0.Y0.\r\nN0012M30\r\n%\r\n");
   }
   QString report;
   const QString learned = dlg.learnFrom ("posts/JOB42.NC", &report);
   std::printf ("any machine: learned %s\n", learned.toUtf8 ().constData ());
   CHECK (!learned.isEmpty () && !Posts::isBuiltIn (learned) && report.contains ("M103") && report.contains ("M102"));
   pump (300);
   CHECK (dlg.shown ().id == learned.toStdString () && dlg.shown ().beamOn == "M103" && !dlg.shown ().spaces);
   CHECK (dlg.previewText ().contains ("N0001G90G21") && dlg.previewText ().contains ("M102"));
   CHECK (dlg.checkText ().contains (QString::fromUtf8 ("✓")));
   dlg.tabs ()->setCurrentIndex (3);
   pump (100);
   dlg.grab ().save ("ui_107_post_learned.png");
   {
      QMessageBox box (QMessageBox::Information, "Learn", report, QMessageBox::Ok, &dlg);
      box.setTextFormat (Qt::RichText);
      box.show ();
      pump (100);
      box.grab ().save ("ui_108_post_learned_report.png");
   }
   CHECK (dlg.learnFrom ("posts/missing.nc").isEmpty ());
   // A broken postprocessor: the check says so (and the export would warn).
   const QString copy = dlg.duplicateShown ();
   pump (200);
   if (auto *off = dlg.findChild<QTabWidget *> ("postTabs")) {
      (void) off;
   }
   {
      nestalis::PostProcessor bad = dlg.shown ();
      bad.beamOff = "";
      const nestalis::PostProcessor::Check c = w.checkPost (bad);
      CHECK (!c.ok && c.beamLeftOn);
      CHECK (Posts::checkSummary (c).contains (QString::fromUtf8 ("⚠")));
   }
   // Events: lines of one's own, with variables.
   {
      nestalis::PostProcessor events = Posts::find (copy);
      events.sheetStart = {"(sheet {sheet} of {sheets}: {material} {thickness} mm)"};
      std::vector<nestalis::PostProcessor> mine = Posts::custom ();
      for (auto &m : mine) {
         if (m.id == events.id) {
            m = events;
         }
      }
      Posts::setCustom (mine);
      const auto files = w.programs (Posts::find (copy));
      CHECK (!files.empty () && QString::fromUtf8 (files.front ().second).contains (" mm)") && QString::fromUtf8 (files.front ().second).contains ("(sheet 1 of "));
   }
   dlg.close ();
   // The finder.
   {
      MachineFinder finder (&w);
      finder.show ();
      finder.setSearch ("bystronic");
      CHECK (finder.shown () == 1 && finder.choose (0) && finder.chosenPost () == "dxf");
      finder.setSearch ("fagor");
      CHECK (finder.shown () == 1 && finder.choose (0) && finder.chosenPost () == "fagor-8055");
      finder.setSearch ("esab");
      CHECK (finder.shown () == 1 && finder.choose (0) && finder.chosenPost () == "essi");
      finder.setSearch ("zzzz");
      CHECK (finder.shown () == 0);
      finder.setSearch ("hypertherm");
      CHECK (finder.choose (0) && finder.chosenPost () == "hypertherm");
      pump (100);
      finder.grab ().save ("ui_109_machine_finder.png");
      // Every postprocessor the finder offers exists.
      for (const Machines::Entry &e : Machines::all ()) {
         CHECK (QString (e.post).isEmpty () || QString::fromStdString (Posts::find (e.post).id) == e.post);
      }
      std::printf ("any machine: %d makers and controls in the finder\n", int (Machines::all ().size ()));
   }
   // Clean up what was learned and copied.
   std::vector<nestalis::PostProcessor> mine = Posts::custom ();
   mine.erase (std::remove_if (mine.begin (), mine.end (), [&] (const nestalis::PostProcessor &p) {
                  return QString::fromStdString (p.id) == learned || QString::fromStdString (p.id) == copy;
               }), mine.end ());
   Posts::setCustom (mine);
   w.setMachine (keep);
}

// ---- the user manual (F1, the ? beside the tabs, a Help button in the windows)
static void helpManual (MainWindow &w)
{
   const std::vector<HelpDialog::Topic> topics = HelpDialog::topics ();
   QStringList ids;
   for (const auto &t : topics) {
      ids << t.id;
      CHECK (!t.title.isEmpty () && t.text.size () > 200);
   }
   std::printf ("help: %d topics: %s\n", int (topics.size ()), qPrintable (ids.join (' ')));
   CHECK (ids == QStringList ({"start", "window", "parts", "sheet", "nesting", "cutting", "cuttables", "posts", "ai", "send", "documents", "web", "shortcuts", "faq"}));
   // The English manual has the same topics (the other languages read it).
   {
      QFile en (":/help/manual.md");
      CHECK (en.open (QIODevice::ReadOnly));
      const QString text = QString::fromUtf8 (en.readAll ());
      for (const QString &id : ids) {
         CHECK (text.contains ("<!-- id: " + id + " -->"));
      }
   }
   CHECK (w.helpAction () && w.helpAction ()->shortcut () == QKeySequence (QKeySequence::HelpContents));
   HelpDialog dlg ("posts", &w);
   dlg.resize (1080, 760);
   dlg.show ();
   pump (100);
   CHECK (dlg.current () == "posts" && dlg.text ().contains (topics[7].title));
   dlg.grab ().save ("ui_115_help.png");
   // Searching without accents finds words with them; links go to other topics.
   dlg.search (I18n::current () == "es" ? "perforacion" : "pierce");
   std::printf ("help: «pierce» in %d topics, showing %s\n", dlg.shownTopics (), qPrintable (dlg.current ()));
   CHECK (dlg.shownTopics () >= 2 && dlg.shownTopics () < int (topics.size ()));
   dlg.grab ().save ("ui_116_help_search.png");
   dlg.search ("xyzzyq");
   CHECK (dlg.shownTopics () == 0);
   dlg.search ("");
   CHECK (dlg.shownTopics () == int (topics.size ()));
   dlg.showTopic ("ai");
   CHECK (dlg.current () == "ai");
   // The windows that need it have their Help button, which opens their topic.
   {
      PostDialog posts (QStringLiteral ("iso"), [] (const nestalis::PostProcessor &) { return QString (); }, &w);
      posts.show ();
      pump (50);
      CHECK (posts.findChild<QPushButton *> ("helpButton") != nullptr);
      sameHelp (&posts, "postprocessors");
   }
   {
      MachineDialog machine (w.machine (), &w);
      machine.show ();
      pump (50);
      CHECK (machine.findChild<QPushButton *> ("helpButton") != nullptr);
      sameHelp (&machine, "machine");
   }
}

// ---- cutting tables: the machine's settings follow the sheet's material and thickness
static void cutTables (MainWindow &w)
{
   using nestalis::CutTable;
   const MachineProfile keepMachine = w.machine ();
   const MachineProfile keepSaved = MachineDialog::load (); // as the next run will find it
   const QuoteSettings keepQuote = Quoting::loadSettings ();
   CutTables::setOwn ({});
   CHECK (CutTables::all ().size () >= 5 && CutTables::find ("fiber-3kw") && CutTables::builtIn ("plasma-65a"));

   // The sheet card has the material; with no table, the card says so and offers one.
   auto *material = w.findChild<QComboBox *> ("sheetMaterial");
   auto *thickness = w.findChild<QDoubleSpinBox *> ("sheetThickness");
   auto *info = w.findChild<QLabel *> ("cutTableInfo");
   CHECK (material && thickness && info);
   if (!material || !thickness || !info) {
      return;
   }
   MachineProfile m = keepMachine;
   m.cutTable.clear ();
   w.setMachine (m);
   CHECK (info->text ().contains (I18n::text ("Cutting table: none.").toHtmlEscaped ()));
   m = w.machine (); // its own values, as they are now
   CHECK (!m.hasOwn);
   const double ownFeed = m.params.feed, ownKerf = m.params.kerf;
   auto setSheet = [&] (const QString &name, double t) {
      material->setCurrentText (name);
      thickness->setValue (t);
      emit thickness->editingFinished ();
      pump (50);
   };
   setSheet (I18n::text ("Stainless steel (AISI 304)"), 3.0);
   CHECK (w.machine ().params.feed == ownFeed); // no table: its own settings
   CHECK (Quoting::loadSettings ().material.name == I18n::text ("Stainless steel (AISI 304)") && Quoting::loadSettings ().material.thickness == 3.0);
   CHECK (std::fabs (Quoting::loadSettings ().material.density - 7.93) < 1e-9); // the usual material, with its density

   // The machine follows the fibre laser table: 3 mm of stainless, then 3.5 (worked out), then 30 (not in it).
   m.cutTable = "fiber-3kw";
   w.setMachine (m);
   std::printf ("cut tables: %s\n", qPrintable (info->toolTip ()));
   CHECK (w.machine ().params.feed == 4000 && w.machine ().params.gas == "N2" && w.machine ().params.gasPressure == 16);
   CHECK (info->toolTip ().contains ("N2"));
   setSheet (I18n::text ("Stainless steel (AISI 304)"), 3.5);
   CHECK (w.machine ().params.feed < 4000 && w.machine ().params.feed > 2600 && std::fabs (w.machine ().params.kerf - 0.165) < 1e-9);
   w.grab (QRect (w.width () - 420, 60, 420, 620)).save ("ui_114_sheet_material.png");
   const double before = w.machine ().params.feed;
   setSheet (I18n::text ("Stainless steel (AISI 304)"), 30.0);
   // Thicker than the table: the machine's own values (not those of the last thickness), and said.
   std::printf ("cut tables: 30 mm gives %.0f mm/min (own %.0f, last %.0f)\n", w.machine ().params.feed, ownFeed, before);
   CHECK (w.machine ().params.feed == ownFeed && w.machine ().params.kerf == ownKerf && w.machine ().params.gas.empty () && w.machine ().hasOwn);
   CHECK (info->text ().contains ("#d9822b"));
   setSheet (I18n::text ("Carbon steel (S235)"), 2.0);
   CHECK (w.machine ().params.feed == 9000 && w.machine ().params.gas == "N2");
   // Kept: the machine follows its table after a restart too.
   CHECK (MachineDialog::load ().cutTable == "fiber-3kw" && MachineDialog::load ().params.feed == 9000);
   CHECK (MachineDialog::fromJson (MachineDialog::toJson (w.machine ()), MachineProfile ()).cutTable == "fiber-3kw");

   // The machine window: the fields the table sets cannot be typed, and show its values.
   {
      MachineDialog dialog (w.machine (), &w);
      auto *table = dialog.findChild<QComboBox *> ("machineCutTable");
      CHECK (table && table->currentData ().toString () == "fiber-3kw");
      int locked = 0;
      for (auto *s : dialog.findChildren<QDoubleSpinBox *> ()) {
         locked += !s->isEnabled () && std::fabs (s->value () - 9000) < 1e-6;
      }
      CHECK (locked == 1);
      CHECK (dialog.profile ().cutTable == "fiber-3kw" && dialog.profile ().params.feed == 9000);
      table->setCurrentIndex (0); // none
      CHECK (dialog.profile ().cutTable.isEmpty ());
   }

   // The tables window: a built-in table is read only; duplicated, it can be changed and is kept.
   {
      CutTableDialog dlg (w.machine ().cutTable, I18n::text ("Carbon steel (S235)"), 3.0, &w);
      dlg.resize (1280, 760);
      dlg.show ();
      pump (100);
      CHECK (dlg.current () == "fiber-3kw" && dlg.grid ()->rowCount () == int (CutTables::find ("fiber-3kw")->rows.size ()));
      std::printf ("cut tables: try %s\n", qPrintable (dlg.tryText ()));
      CHECK (dlg.tryText ().contains (QLocale ().toString (3800.0, 'f', 0)) && dlg.tryText ().contains ("O2"));
      dlg.grab ().save ("ui_113_cut_tables.png");
      CHECK (dlg.grid ()->editTriggers () == QAbstractItemView::NoEditTriggers);
      dlg.duplicateCurrent ();
      CHECK (!CutTables::builtIn (dlg.current ()) && CutTables::own ().size () == 1);
      const QString mine = dlg.current ();
      // Steel 3 mm at 3333 mm/min in one's own table.
      for (int r = 0; r < dlg.grid ()->rowCount (); ++r) {
         auto *family = qobject_cast<QComboBox *> (dlg.grid ()->cellWidget (r, 0));
         if (family && family->currentText () == CutTables::materialName (nestalis::MaterialFamily::Steel) && dlg.grid ()->item (r, 1)->text () == "3") {
            dlg.grid ()->item (r, 2)->setText ("3.333"); // with a thousands point, as typed in Spanish
         }
      }
      CHECK (dlg.tryText ().contains ("3333") || dlg.tryText ().contains (QLocale ().toString (3333.0, 'f', 0)));
      QString error;
      CHECK (dlg.store (&error));
      CHECK (CutTables::find (mine) && CutTables::find (mine)->find (nestalis::MaterialFamily::Steel, 3.0).setting.feed == 3333);
      // A wrong number is said, with its row and column.
      dlg.grid ()->item (0, 2)->setText ("fast");
      CHECK (!dlg.store (&error) && error.contains ("fast"));
      dlg.grid ()->item (0, 2)->setText ("20000");
      // CSV out and in (as a spreadsheet in Spanish writes it).
      CHECK (dlg.exportCsv ("manuals/mine.csv"));
      {
         QFile f ("manuals/hand.csv");
         CHECK (f.open (QIODevice::WriteOnly));
         f.write ("# name: Plasma del taller\nmaterial;espesor;feed;pierce;kerf;gas\nacero;6;3000;0,4;1,6;Aire\nacero;10;1500;0,6;1,9;Aire\n");
      }
      CHECK (dlg.importCsv ("manuals/hand.csv", &error));
      CHECK (CutTables::own ().size () == 2 && dlg.current () != mine);
      CHECK (!dlg.importCsv ("manuals/qt_manual.pdf", &error) && !error.isEmpty ());
      dlg.select (mine);
      dlg.useForMachine ();
      CHECK (dlg.choseTable () && dlg.chosen () == mine);
      // Closing with Esc or the window's × keeps what was edited too.
      const int last = dlg.grid ()->rowCount () - 1;
      dlg.grid ()->item (last, 10)->setText ("nozzle 2.0");
      dlg.reject ();
      CHECK (CutTables::find (mine) && CutTables::find (mine)->rows.back ().note == "nozzle 2.0");
   }
   m.cutTable = CutTables::own ().front ().id.c_str ();
   w.setMachine (m);
   setSheet (I18n::text ("Carbon steel (S235)"), 3.0);
   CHECK (w.machine ().params.feed == 3333);
   // The program says the gas, and the job's cutting time follows the table.
   {
      PostDialog posts (QStringLiteral ("iso"), [] (const nestalis::PostProcessor &) { return QString (); }, &w);
      CHECK (w.effectiveCutParams ().gas == "O2");
   }

   // Without a table again: its own values back, and nothing kept aside any more.
   m = w.machine ();
   m.cutTable.clear ();
   w.setMachine (m);
   CHECK (w.machine ().params.feed == ownFeed && w.machine ().params.kerf == ownKerf && !w.machine ().hasOwn && w.machine ().params.gas.empty ());
   // A project keeps its material (and brings it back on opening).
   {
      ProjectData d;
      d.material = "Aluminio (5754)";
      d.thickness = 4.0;
      d.density = 2.66;
      d.pricePerKg = 4.5;
      ProjectData back;
      QString error;
      CHECK (Project::fromJson (Project::toJson (d), back, &error));
      CHECK (back.material == d.material && back.thickness == 4.0 && back.density == 2.66 && back.pricePerKg == 4.5);
      ProjectData old;
      CHECK (Project::fromJson (Project::toJson (old), back, &error) && back.material.isEmpty ());
   }
   // The machine (with its own values kept aside) goes through the project file.
   {
      MachineProfile kept = w.machine ();
      kept.cutTable = "fiber-3kw";
      kept.hasOwn = true;
      kept.own.feed = 1234;
      const MachineProfile back = MachineDialog::fromJson (MachineDialog::toJson (kept), MachineProfile ());
      CHECK (back.hasOwn && back.own.feed == 1234 && back.cutTable == "fiber-3kw");
   }
   CutTables::setOwn ({});
   w.setMachine (keepMachine);
   MachineDialog::save (keepSaved);
   Quoting::saveSettings (keepQuote);
   w.showMaterial ();
}

// ---- reading a machine's manual: the text of PDFs, the findings with their pages, AI models
namespace
{
/// A model that answers as a good one would, and once invents a quote (which must be left out).
class MockModel : public LanguageModel
{
public:
   int asked = 0;
   int delayMs = 0;
   std::string complete (const std::string &, const std::string &user, const std::string &, std::atomic<bool> *stop, QString *) override
   {
      ++asked;
      for (int t = 0; t < delayMs && !(stop && *stop); t += 10) {
         QThread::msleep (10);
      }
      for (const auto &q : nestalis::ManualAssistant::questions ()) {
         if (user.find ("Question: " + q.ask) == std::string::npos) {
            continue;
         }
         if (q.field == "markOn") {
            return R"({"quote": "The punch marker is lowered with M14", "page": 4, "value": "M14"})";
         }
         if (q.field == "markOff") {
            return R"({"quote": "raised again with M15", "page": 4, "value": "M15"})";
         }
         if (q.field == "lineWrap") {
            return R"({"quote": "Block numbers go up to 9999", "page": 2, "value": "9999"})"; // not in the manual
         }
      }
      return R"({"quote": "", "page": 0, "value": null})";
   }
   QString describe () const override { return QStringLiteral ("Mock"); }
};
} // namespace

static void manualReader (MainWindow &w)
{
   // The PDFs of the tests: three writers (reportlab, fpdf2 with a Unicode font, object streams).
   const QString data = QStringLiteral (NESTALIS_SOURCE_DIR "/tests/data/manuals/");
   for (const char *name : {"manual_reportlab.pdf", "manual_fpdf_unicode.pdf", "manual_object_streams.pdf"}) {
      const ManualText::Result r = ManualText::read (data + name);
      if (!QFileInfo::exists (data + name)) {
         std::printf ("manual: %s not here, skipped\n", name);
         continue;
      }
      CHECK (r.error.isEmpty () && r.pages.size () == 5 && r.pagesInFile == 5);
      std::string all;
      for (const auto &p : r.pages) {
         all += p.text + "\n";
      }
      CHECK (all.find ("G04 K50") != std::string::npos && all.find ("M07  Cutting device on") != std::string::npos);
      if (QString (name).contains ("unicode") || QString (name).contains ("object")) {
         CHECK (QString::fromStdString (all).contains (QString::fromUtf8 ("Größe 3 µm, 45°, 10 €")));
      }
      CHECK (QString::fromStdString (all).contains (QString::fromUtf8 ("milímetros")));
   }
   // Protected PDFs that open without a password (they only forbid copying): read here, with no
   // other program, whatever their cipher. One that needs a password: told so.
   for (const char *name : {"rc4_40", "rc4_128", "aes128", "aes256"}) {
      QFile f (data + "manual_protected_" + name + ".pdf");
      if (!f.open (QIODevice::ReadOnly)) {
         continue;
      }
      const ManualText::Result r = ManualText::fromPdf (f.readAll ());
      std::string all;
      for (const auto &p : r.pages) {
         all += p.text + "\n";
      }
      std::printf ("manual: protected (%s): %d pages, %s\n", name, int (r.pages.size ()), qPrintable (r.error));
      CHECK (r.encrypted && r.error.isEmpty () && r.pages.size () == 5 && all.find ("G04 K50") != std::string::npos);
   }
   {
      QFile f (data + "manual_protected_password.pdf");
      if (f.open (QIODevice::ReadOnly)) {
         const ManualText::Result r = ManualText::fromPdf (f.readAll ());
         CHECK (r.encrypted && r.pages.empty () && r.error == I18n::text ("The PDF needs a password to be opened. Open it in a PDF reader with its password and print it to a new PDF, then read that one."));
      }
   }
   // A manual written by Qt itself (subset fonts with ToUnicode maps), with what the rules find and
   // what only a model would: the marker is lowered and raised in a sentence, not in a table.
   const QStringList manualPages = {
      QStringLiteral ("Fagor 8055 plasma\nProgramming manual (sample written for the tests of Nestalis)"),
      QStringLiteral ("Comments\nOn the Fagor 8055 a comment starts with the character \";\" (semicolon) and runs to the end of the block.\n"
                      "Block numbers (N) are optional.\n"
                      "Units\nG71  Programming in millimetres"),
      QStringLiteral ("Dwell (G04 K)\nG04 K makes the machine wait. K is the time in hundredths of a second.\nG04 K50 ; wait 0.5 s"),
      QStringLiteral ("M functions\nM00  Program stop\nM30  End of program\nM07  Plasma torch on\nM08  Plasma torch off\n"
                      "The punch marker is lowered with M14 and raised again with M15 once the mark is made."),
   };
   QDir ().mkpath ("manuals");
   {
      QPdfWriter pdf ("manuals/qt_manual.pdf");
      pdf.setPageSize (QPageSize (QPageSize::A4));
      pdf.setResolution (300);
      QPainter p (&pdf);
      QFont f (QStringLiteral ("DejaVu Sans"));
      f.setPointSizeF (10);
      p.setFont (f);
      for (int i = 0; i < manualPages.size (); ++i) {
         if (i > 0) {
            pdf.newPage ();
         }
         p.drawText (QRect (200, 200, 2000, 3000), Qt::TextWordWrap, manualPages[i]);
      }
   }
   const ManualText::Result qt = ManualText::read ("manuals/qt_manual.pdf");
   std::printf ("manual: Qt's PDF %d pages, %d characters, %s\n", int (qt.pages.size ()), qt.characters (), qPrintable (qt.error));
   CHECK (qt.pages.size () == 4 && qt.pages[3].text.find ("M14") != std::string::npos);
   // Not a manual: told why.
   {
      QFile bad ("manuals/scan.pdf");
      CHECK (bad.open (QIODevice::WriteOnly));
      bad.write ("%PDF-1.4\n1 0 obj << /Type /Catalog /Pages 2 0 R >> endobj\n2 0 obj << /Type /Pages /Kids [3 0 R] /Count 1 >> endobj\n"
                 "3 0 obj << /Type /Page /Parent 2 0 R /MediaBox [0 0 595 842] >> endobj\ntrailer << /Root 1 0 R >>\n%%EOF\n");
   }
   CHECK (!ManualText::read ("manuals/scan.pdf").error.isEmpty ());

   // The window: rules and a model together.
   {
      ManualDialog dlg (&w);
      dlg.resize (1280, 800);
      dlg.show ();
      CHECK (!dlg.openManual ("manuals/scan.pdf") && !dlg.infoText ().isEmpty ());
      CHECK (dlg.openManual ("manuals/qt_manual.pdf"));
      MockModel *last = nullptr;
      dlg.setEngine ([&last] (QString *) {
         auto m = std::make_unique<MockModel> ();
         last = m.get ();
         return std::unique_ptr<LanguageModel> (std::move (m));
      }, QStringLiteral ("Mock"));
      bool done = false;
      QObject::connect (&dlg, &ManualDialog::readingFinished, [&] { done = true; });
      dlg.startReading ();
      QElapsedTimer clock;
      clock.start ();
      while (!done && clock.elapsed () < 30000) pump (30);
      CHECK (done);
      const auto &r = dlg.result ();
      std::printf ("manual: control «%s», base %s, %d findings, %d questions, %d left out\n", r.control.c_str (), r.base.c_str (),
                   int (r.evidence.size ()), r.questionsAsked, r.answersRejected);
      CHECK (r.base == "fagor-8055" && r.questionsAsked > 5 && r.answersRejected >= 1);
      int markRow = -1;
      bool lineWrapShown = false;
      for (int row = 0; row < dlg.table ()->rowCount (); ++row) {
         const QString field = dlg.table ()->item (row, 1)->data (Qt::UserRole).toString ();
         if (field == "markOn" && dlg.table ()->item (row, 2)->text () == "M14") {
            markRow = row;
            CHECK (dlg.table ()->item (row, 3)->text () == "4" && dlg.table ()->item (row, 0)->checkState () == Qt::Checked);
         }
         lineWrapShown |= field == "lineWrap";
      }
      CHECK (markRow >= 0 && !lineWrapShown);
      dlg.table ()->setCurrentCell (markRow, 4);
      pump (100);
      CHECK (dlg.pageText ().startsWith (I18n::text ("Page %1").arg (4)) && dlg.pageText ().contains ("M14"));
      CHECK (dlg.statusText ().contains (I18n::text ("Done.")));
      // What was not found is listed with the names of the settings, in the language of the window.
      for (const std::string &f : r.notFound) {
         for (const auto &q : nestalis::ManualAssistant::questions ()) {
            if (q.field == f) {
               CHECK (dlg.statusText ().contains (I18n::text (q.label.c_str ())));
            }
         }
      }
      dlg.grab ().save ("ui_110_manual_read.png");
      // The postprocessor made from what was ticked.
      dlg.setName ("Fagor of the tests");
      const QString id = dlg.createPost ();
      CHECK (!id.isEmpty ());
      const nestalis::PostProcessor made = Posts::find (id);
      std::printf ("manual: made %s: comments %s, dwell %s, mark %s/%s, beam %s/%s\n", made.id.c_str (), made.commentOpen.c_str (), made.dwell.c_str (),
                   made.markOn.c_str (), made.markOff.c_str (), made.beamOn.c_str (), made.beamOff.c_str ());
      CHECK (made.id == id.toStdString () && made.markOn == "M14" && made.markOff == "M15" && made.dwell.find ("K") != std::string::npos);
      CHECK (made.description.find ("qt_manual.pdf") != std::string::npos);
      const nestalis::PostProcessor::Check c = w.checkPost (made);
      CHECK (c.ok);
      std::vector<nestalis::PostProcessor> mine = Posts::custom ();
      mine.erase (std::remove_if (mine.begin (), mine.end (), [&] (const nestalis::PostProcessor &p) { return p.id == made.id; }), mine.end ());
      Posts::setCustom (mine);
      // Stopping halfway keeps what was found until then.
      done = false;
      dlg.setEngine ([] (QString *) {
         auto m = std::make_unique<MockModel> ();
         m->delayMs = 400;
         return std::unique_ptr<LanguageModel> (std::move (m));
      }, QStringLiteral ("Slow mock"));
      dlg.startReading ();
      pump (700);
      CHECK (dlg.reading ());
      dlg.stopReading ();
      clock.restart ();
      while (!done && clock.elapsed () < 10000) pump (30);
      CHECK (done && dlg.result ().stopped && !dlg.result ().evidence.empty ());
      // A model that cannot be loaded: the rules read alone, and the user is told.
      done = false;
      dlg.setEngine ([] (QString *error) {
         *error = QStringLiteral ("no such model");
         return std::unique_ptr<LanguageModel> ();
      }, QStringLiteral ("Broken"));
      dlg.startReading ();
      clock.restart ();
      while (!done && clock.elapsed () < 10000) pump (30);
      CHECK (done && dlg.statusText ().contains ("no such model") && !dlg.result ().evidence.empty ());
   }
   // llama.cpp itself, with a tiny model of random weights: it loads, writes in the chat form,
   // keeps to the grammar of the answers, and stops when asked.
   const QString tiny = QStringLiteral (NESTALIS_SOURCE_DIR "/tests/data/models/tiny-random.gguf");
   if (QFileInfo::exists (tiny) && LocalModel::processorFits (nullptr)) {
      LocalModel lm;
      QString error;
      CHECK (lm.load (tiny, &error) && lm.loaded ());
      // A folder with accents in its name (C:\Users\José…): it loads all the same.
      {
         const QString accented = QStringLiteral ("manuals/modèle ñ 模型.gguf");
         QFile::remove (accented);
         if (QFile::copy (tiny, accented)) {
            LocalModel other;
            QString why;
            CHECK (other.load (accented, &why) && other.loaded ());
            std::printf ("manual: a model in a path with accents: %s\n", other.loaded () ? "loaded" : qPrintable (why));
         } else {
            // (Wine with a C locale cannot name such files; Windows and Linux can.)
            std::printf ("manual: this system cannot name a file with accents: not tried\n");
         }
      }
      std::printf ("manual: tiny model %s (%s)\n", qPrintable (lm.modelDescription ()), qPrintable (error));
      CHECK (lm.formatted ("SYS", "USER").find ("<|im_start|>user\nUSER<|im_end|>") != std::string::npos);
      const auto &q = nestalis::ManualAssistant::questions ().front ();
      std::atomic<bool> stop {false};
      QElapsedTimer t;
      t.start ();
      const std::string answer = lm.complete (nestalis::ManualAssistant::systemPrompt (), "Question: " + q.ask, nestalis::ManualAssistant::grammar (q), &stop, &error);
      std::printf ("manual: tiny model answered in %lld ms (%.0f tokens/s read, %.0f written): %.120s\n", t.elapsed (), lm.readSpeed, lm.writeSpeed, answer.c_str ());
      {
         QFile dump ("manuals/tiny_answer.txt");
         if (dump.open (QIODevice::WriteOnly)) {
            dump.write (QByteArray::fromStdString (answer));
         }
      }
      // (Random weights write any bytes, even broken UTF-8: real models write text.)
      const QJsonObject o = QJsonDocument::fromJson (QString::fromUtf8 (answer.c_str ()).toUtf8 ()).object ();
      CHECK (error.isEmpty () && o.contains ("quote") && o.contains ("page") && o.contains ("value"));
      const QString v = o.value ("value").toString ();
      CHECK (o.value ("value").isNull () || std::find (q.choices.begin (), q.choices.end (), v.toStdString ()) != q.choices.end ());
      stop = true;
      CHECK (lm.complete ("S", "U", nestalis::ManualAssistant::grammar (q), &stop, &error).empty ());
      // The whole reading with it, from the saved choice, in the window.
      const AiModels::Choice keep = AiModels::saved ();
      AiModels::Choice local;
      local.kind = AiModels::Choice::Local;
      local.model = tiny;
      AiModels::save (local);
      ManualDialog dlg (&w);
      dlg.show ();
      CHECK (dlg.openManual ("manuals/qt_manual.pdf"));
      bool done = false;
      QObject::connect (&dlg, &ManualDialog::readingFinished, [&] { done = true; });
      dlg.startReading ();
      t.restart ();
      while (!done && t.elapsed () < 900000) pump (50); // random weights write long answers: slow on a busy computer
      std::printf ("manual: read with the tiny model in %lld ms: %d questions, %d answers left out\n", t.elapsed (), dlg.result ().questionsAsked,
                   dlg.result ().answersRejected);
      CHECK (done && dlg.result ().questionsAsked > 5 && !dlg.result ().evidence.empty ());
      AiModels::save (keep);
   }
   // A server with the OpenAI API (as Ollama, LM Studio or llama-server): its models, and the
   // answers it gives, in the form asked for.
   {
      QTcpServer api;
      CHECK (api.listen (QHostAddress::LocalHost, 0));
      QByteArray lastBody;
      int chats = 0;
      QString markQuestion;
      for (const auto &q : nestalis::ManualAssistant::questions ()) {
         if (q.field == "markOn") {
            markQuestion = QString::fromStdString (q.ask);
         }
      }
      QObject::connect (&api, &QTcpServer::newConnection, [&] {
         QTcpSocket *s = api.nextPendingConnection ();
         auto buffer = std::make_shared<QByteArray> ();
         QObject::connect (s, &QTcpSocket::readyRead, s, [&, s, buffer] {
            *buffer += s->readAll ();
            const int end = buffer->indexOf ("\r\n\r\n");
            if (end < 0) {
               return;
            }
            const int at = buffer->toLower ().indexOf ("content-length:");
            const int length = at < 0 ? 0 : buffer->mid (at + 15, buffer->indexOf ('\r', at) - at - 15).trimmed ().toInt ();
            if (buffer->size () < end + 4 + length) {
               return;
            }
            QByteArray reply;
            if (buffer->startsWith ("GET /v1/models")) {
               reply = R"({"object":"list","data":[{"id":"qwen3.5:4b"},{"id":"phi4-mini"}]})";
            } else {
               ++chats;
               lastBody = buffer->mid (end + 4, length);
               const QJsonObject request = QJsonDocument::fromJson (lastBody).object ();
               const QString user = request.value ("messages").toArray ().last ().toObject ().value ("content").toString ();
               QString content = R"({"quote": "", "page": 0, "value": null})";
               if (user.contains (markQuestion)) {
                  content = R"({"quote": "The punch marker is lowered with M14", "page": 4, "value": "M14"})";
               }
               reply = QJsonDocument (QJsonObject {{"choices", QJsonArray {QJsonObject {{"message", QJsonObject {{"role", "assistant"}, {"content", content}}}}}},
                                                   {"usage", QJsonObject {{"prompt_tokens", 300}, {"completion_tokens", 20}}}})
                             .toJson (QJsonDocument::Compact);
            }
            s->write ("HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nContent-Length: " + QByteArray::number (reply.size ()) + "\r\nConnection: close\r\n\r\n" + reply);
            s->disconnectFromHost ();
            buffer->clear ();
         });
      });
      const QString url = QStringLiteral ("http://127.0.0.1:%1/v1/").arg (api.serverPort ());
      QString error;
      const QStringList offered = ServerModel::models (url, &error);
      CHECK (offered == QStringList ({"qwen3.5:4b", "phi4-mini"}));
      // Written without http:// (as Ollama's address is usually given).
      CHECK (ServerModel::models (QStringLiteral ("127.0.0.1:%1").arg (api.serverPort ()), &error) == offered);
      const AiModels::Choice keep = AiModels::saved ();
      AiModels::Choice server;
      server.kind = AiModels::Choice::Server;
      server.url = url;
      server.serverModel = "qwen3.5:4b";
      AiModels::save (server);
      ManualDialog dlg (&w);
      dlg.show ();
      CHECK (dlg.openManual ("manuals/qt_manual.pdf"));
      bool done = false;
      QObject::connect (&dlg, &ManualDialog::readingFinished, [&] { done = true; });
      dlg.startReading ();
      QElapsedTimer t;
      t.start ();
      while (!done && t.elapsed () < 30000) pump (30);
      const QJsonObject sent = QJsonDocument::fromJson (lastBody).object ();
      std::printf ("manual: server answered %d questions\n", chats);
      CHECK (done && chats > 5 && sent.value ("model").toString () == "qwen3.5:4b" && sent.value ("temperature").toDouble () == 0.0);
      CHECK (sent.value ("grammar").toString ().startsWith ("root ::=") && sent.value ("response_format").toObject ().value ("type").toString () == "json_schema");
      bool marker = false;
      for (const auto &e : dlg.result ().evidence) {
         marker |= e.field == "markOn" && e.value == "M14" && e.fromModel;
      }
      CHECK (marker);
      AiModels::save (keep);
   }
   // The postprocessors window has the way in.
   {
      PostDialog posts (QStringLiteral ("iso"), [] (const nestalis::PostProcessor &) { return QString (); }, &w);
      CHECK (posts.findChild<QPushButton *> ("readManual") != nullptr);
   }

   // The models: what each one is, size and memory; a download that is cut and taken up again.
   {
      CHECK (AiModels::catalog ().size () >= 5);
      for (const AiModels::Model &m : AiModels::catalog ()) {
         CHECK (m.url.startsWith ("https://huggingface.co/") && m.url.endsWith (m.file) && m.sizeGB > 0.5 && m.ramGB >= m.sizeGB && !m.about.isEmpty ());
      }
      CHECK (AiModels::find ("qwen3.5-4b") && AiModels::find ("qwen3.5-4b")->recommended);
      std::printf ("manual: %d models offered, this computer has %lld MB, local AI %s (%s)\n", int (AiModels::catalog ().size ()), AiModels::memoryMB (),
                   LocalModel::built () ? "built" : "not built", qPrintable (LocalModel::engineVersion ()));
      CHECK (LocalModel::built ());
      LocalModel none;
      CHECK (!none.loaded () && none.formatted ("S", "U").find ("<|im_start|>user\nU") != std::string::npos);
      QString why;
      CHECK (!none.load ("manuals/qt_manual.pdf", &why) && !why.isEmpty ());
      CHECK (!AiModels::isGguf ("manuals/qt_manual.pdf"));
      const AiModels::Choice keep = AiModels::saved ();
      AiModels::Choice rules;
      AiModels::save (rules);
      // A server that sends 1 MB of a 3 MB model and hangs up, then the rest when asked for it.
      QByteArray model ("GGUF");
      model.append (QByteArray (3 * 1024 * 1024 - 4, 'x'));
      QTcpServer server;
      CHECK (server.listen (QHostAddress::LocalHost, 0));
      int requests = 0;
      QByteArray lastRange;
      QObject::connect (&server, &QTcpServer::newConnection, [&] {
         QTcpSocket *s = server.nextPendingConnection ();
         QObject::connect (s, &QTcpSocket::readyRead, s, [&, s] {
            const QByteArray head = s->readAll ();
            ++requests;
            qint64 from = 0;
            const int at = head.indexOf ("Range: bytes=");
            if (at >= 0) {
               lastRange = head.mid (at + 13, head.indexOf ('\r', at) - at - 13);
               from = lastRange.left (lastRange.indexOf ('-')).toLongLong ();
            }
            if (requests == 1) {
               s->write ("HTTP/1.1 200 OK\r\nContent-Length: " + QByteArray::number (model.size ()) + "\r\nConnection: close\r\n\r\n");
               s->write (model.left (1024 * 1024));
               s->flush ();
               QTimer::singleShot (200, s, [s] { s->abort (); });
            } else {
               s->write ("HTTP/1.1 206 Partial Content\r\nContent-Length: " + QByteArray::number (model.size () - from) + "\r\nContent-Range: bytes "
                         + QByteArray::number (from) + "-" + QByteArray::number (model.size () - 1) + "/" + QByteArray::number (model.size ())
                         + "\r\nConnection: close\r\n\r\n");
               s->write (model.mid (from));
               s->disconnectFromHost ();
            }
         });
      });
      const AiModels::Model &small = *AiModels::find ("qwen3.5-2b");
      QFile::remove (AiModels::fileOf (small));
      QFile::remove (AiModels::fileOf (small) + ".part");
      AiModelsDialog models (&w);
      models.resize (820, 900);
      models.show ();
      pump (100);
      CHECK (models.cardText ("qwen3.5-4b").contains ("Qwen3.5 4B") && models.cardText ("qwen3.5-4b").contains ("Apache 2.0"));
      CHECK (models.cardText ("phi-4-mini").contains ("MIT"));
      models.grab ().save ("ui_111_ai_models.png");
      // Warnings are closed as they come.
      QTimer closer;
      QObject::connect (&closer, &QTimer::timeout, [] {
         if (auto *box = qobject_cast<QMessageBox *> (QApplication::activeModalWidget ())) {
            box->accept ();
         }
      });
      closer.start (100);
      const QString url = QStringLiteral ("http://127.0.0.1:%1/model.gguf").arg (server.serverPort ());
      models.download ("qwen3.5-2b", url);
      clock_t start = clock ();
      (void) start;
      QElapsedTimer t;
      t.start ();
      while (models.downloading () && models.downloading ()->running () && t.elapsed () < 20000) pump (30);
      const qint64 part = QFileInfo (AiModels::fileOf (small) + ".part").size ();
      std::printf ("manual: first download stopped with %lld bytes\n", part);
      CHECK (part > 0 && part < model.size () && !AiModels::installed (small));
      CHECK (models.cardText ("qwen3.5-2b").contains (I18n::text ("Partly downloaded: press Download to go on.")));
      models.download ("qwen3.5-2b", url);
      t.restart ();
      while (models.downloading ()->running () && t.elapsed () < 20000) pump (30);
      pump (100);
      std::printf ("manual: taken up from byte %s; installed %d\n", lastRange.constData (), int (AiModels::installed (small)));
      CHECK (requests == 2 && lastRange == QByteArray::number (part) + "-");
      CHECK (AiModels::installed (small) && QFileInfo (AiModels::fileOf (small)).size () == model.size ());
      {
         QFile f (AiModels::fileOf (small));
         CHECK (f.open (QIODevice::ReadOnly) && f.readAll () == model);
      }
      // The first model downloaded is the one used (if the processor can run it).
      CHECK (models.choice ().kind == (LocalModel::processorFits (nullptr) ? AiModels::Choice::Local : AiModels::Choice::Rules));
      CHECK (models.cardText ("qwen3.5-2b").contains (I18n::text ("On this computer.")));
      models.grab ().save ("ui_112_ai_models_downloaded.png");
      // It is not a real model: loading it says so instead of failing badly.
      QString error;
      CHECK (!AiModels::open (AiModels::saved (), &error) && !error.isEmpty ());
      std::printf ("manual: loading a fake model: %s\n", qPrintable (error.left (90).simplified ()));
      closer.stop ();
      QFile::remove (AiModels::fileOf (small));
      AiModels::save (keep);
   }
}

// ---- for the community: a problem report, what's new, translations from a file
static void community (MainWindow &w)
{
   menusHaveEverything (w);
   const QString info = Community::systemInfo ();
   std::printf ("community: %s\n", info.left (60).toUtf8 ().constData ());
   CHECK (info.startsWith ("Nestalis") && info.contains ("Qt "));
   const QString changes = Community::changes ("0.2.0");
   CHECK (changes.startsWith ("## 0.2.0") && changes.contains ("Part drawings") && !changes.contains ("## 0.1.0"));
   // Versions: compared number by number; after an update, every section since the one the user had.
   CHECK (Community::compareVersions ("0.10.0", "0.9.2") > 0 && Community::compareVersions ("0.2.1", "0.2.1") == 0
          && Community::compareVersions ("0.2.0", "0.2.1") < 0);
   const QString since = Community::changesSince ("0.2.0", "0.2.1");
   CHECK (since.startsWith ("## 0.2.1") && since.contains ("Erase") && !since.contains ("## 0.2.0"));
   CHECK (Community::changesSince ("0.1.0", "0.2.1").contains ("## 0.2.0") && Community::changesSince ("0.1.0", "0.2.1").contains ("## 0.2.1"));
   CHECK (Community::changes ("0.2.1").startsWith ("## 0.2.1") && !Community::changes ("0.2.1").contains ("## 0.2.0"));
   CHECK (Community::changesSince ("0.2.1", "0.3.0").startsWith ("## 0.3.0") && Community::changesSince ("0.2.1", "0.3.0").contains ("Learn from a program")
          && !Community::changesSince ("0.2.1", "0.3.0").contains ("## 0.2.1"));
   {
      WhatsNewDialog news (&w, "0.2.0");
      CHECK (news.browser ()->toPlainText ().contains ("Erase") || Community::version () == "dev");
   }
   CHECK (Community::thirdPartyNotices ().contains ("Clipper2"));
   {
      ReportDialog report (w.reportContext (), &w);
      report.setDescription ("Opened 06 Bent parts and nested.", "The sheets came out fine.");
      report.show ();
      pump (80);
      const QString text = report.report ();
      CHECK (text.contains ("### What I did") && text.contains ("Opened 06") && text.contains ("Machine:") && text.contains ("Qt "));
      report.grab ().save ("ui_100_report_problem.png");
   }
   {
      WhatsNewDialog news (&w);
      news.show ();
      pump (80);
      // This version's section (a development build: the newest one).
      const QString newest = Community::changes (QString ()).section (QLatin1Char ('\n'), 0, 0).mid (3).trimmed ();
      CHECK (!newest.isEmpty () && news.browser ()->toPlainText ().trimmed ().startsWith (newest));
      news.grab ().save ("ui_101_whats_new.png");
   }
   // A translation into Italian, made from the file the dialog writes.
   const QString language = I18n::current ();
   {
      TranslateDialog translate (&w);
      const QString path = translate.createFile ("it", QString::fromUtf8 ("Italiano"));
      std::printf ("community: template %s\n", path.toUtf8 ().constData ());
      QFile f (path);
      CHECK (!path.isEmpty () && f.open (QIODevice::ReadOnly));
      const QStringList lines = QString::fromUtf8 (f.readAll ()).split ('\n', Qt::SkipEmptyParts);
      f.close ();
      CHECK (lines.contains ("en\tit") && lines.size () >= I18n::tableSize () + 4);
      // Two texts translated.
      QStringList filled;
      for (QString line : lines) {
         if (line == "Close\t") line = QString::fromUtf8 ("Close\tChiudi");
         if (line == "Cancel\t") line = QString::fromUtf8 ("Cancel\tAnnulla");
         filled << line;
      }
      CHECK (f.open (QIODevice::WriteOnly | QIODevice::Truncate));
      f.write (filled.join ('\n').toUtf8 () + "\n");
      f.close ();
      std::printf ("community: it has %d texts\n", I18n::countFor ("it"));
      CHECK (I18n::countFor ("it") == 2);
      I18n::load ("it");
      CHECK (I18n::current () == "it" && I18n::text ("Close") == QString::fromUtf8 ("Chiudi") && I18n::text ("Save") == "Save");
      I18n::load (language);
      CHECK (I18n::current () == language);
      TranslateDialog shown (&w);
      shown.show ();
      pump (80);
      shown.grab ().save ("ui_102_translate.png");
      QFile::remove (path);
   }
   CHECK (!Community::firstRunOfThisVersion () || Community::version () != "dev");
}

static void part3D (MainWindow &w)
{
   auto seg = [] (QPointF a, QPointF b) {
      QPolygonF line;
      line << a << b;
      return line;
   };
   PartEditor ed (&w);
   ed.resize (1560, 820);
   ed.setSheet (2.0, 7.85);
   ed.show ();
   pump (100);
   Drawing d;
   d.rings << QPolygonF (QRectF (0, 0, 100, 50));
   d.marks << seg (QPointF (50, -10), QPointF (50, 60));
   d.bends << 90.0;
   ed.canvas ()->setDrawing (d, false);
   pump (100);
   // The 3D button of the sidebar: its icon and text centred.
   if (auto *b = ed.findChild<QPushButton *> ("view3d")) {
      const QImage img = b->grab ().toImage ();
      b->grab ().save ("ui_92_view3d_button.png");
      // Where the text is: the columns that differ from the button's background, left and right.
      const QRgb bg = img.pixel (img.width () / 2, 2);
      int first = img.width (), last = -1;
      for (int x = 3; x < img.width () - 3; ++x) {
         for (int y = 4; y < img.height () - 4; ++y) {
            if (qAbs (qGray (img.pixel (x, y)) - qGray (bg)) > 60) {
               first = std::min (first, x);
               last = std::max (last, x);
            }
         }
      }
      const double offset = (first + last) / 2.0 - img.width () / 2.0;
      std::printf ("3D button: content %d..%d of %d, off centre by %.1f px\n", first, last, img.width (), offset);
      CHECK (last > first && std::abs (offset) < 0.08 * img.width ());
   } else {
      CHECK (false);
   }
   ed.show3D (true);
   pump (200);
   CHECK (ed.is3DShown () && ed.view3D () != nullptr);
   std::printf ("3d: view %d px wide of %d\n", ed.view3D ()->width (), ed.width ());
   CHECK (ed.view3D ()->width () > ed.width () / 3);
   ed.rebuild3D (false);
   const double allowance = M_PI / 2.0 * (2.0 + 0.33 * 2.0), outside = 50.0 - allowance / 2.0 + 4.0;
   auto size = [&] { return ed.solid3D ().mesh.bounds ().size (); };
   std::printf ("3d: %d bend, %.2f x %.2f x %.2f mm (expected %.2f x 50 x %.2f)\n", ed.solid3D ().bends, size ().x, size ().y, size ().z, outside, outside);
   CHECK (ed.solid3D ().bends == 1 && std::abs (size ().x - outside) < 0.05 && std::abs (size ().z - outside) < 0.05);
   // The point under the middle of the view is on the part, with its three coordinates.
   ed.view3D ()->setPreset (View3D::Preset::Top);
   pump (100);
   ed.view3D ()->repaint ();
   const auto at = ed.view3D ()->pick (QPointF (ed.view3D ()->width () / 2.0, ed.view3D ()->height () / 2.0));
   CHECK (at.has_value ());
   if (at) std::printf ("3d: centre of the view at X %.1f Y %.1f Z %.1f\n", at->x, at->y, at->z);
   // Down, then flat.
   ed.setBendAngle (0, -90.0);
   CHECK (std::abs (ed.solid3D ().mesh.bounds ().max.z - 2.0) < 1e-6 && std::abs (size ().z - outside) < 0.05);
   CHECK (std::abs (ed.canvas ()->drawing ().bend (0) + 90.0) < 1e-9);
   ed.setFolded (false);
   CHECK (ed.solid3D ().bends == 0 && std::abs (size ().z - 2.0) < 1e-6 && std::abs (ed.solid3D ().mesh.volume () - 100.0 * 50.0 * 2.0) < 1e-6);
   ed.setFolded (true);
   // Files: STL (binary: 84 bytes + 50 a triangle) and OBJ.
   CHECK (ed.export3D ("part3d.stl") && QFileInfo ("part3d.stl").size () == qint64 (84 + 50 * ed.solid3D ().mesh.triangles.size ()));
   CHECK (ed.export3D ("part3d.obj"));
   {
      QFile obj ("part3d.obj");
      CHECK (obj.open (QIODevice::ReadOnly) && obj.readAll ().contains ("\nf "));
   }
   // The angles go with the part: SVG and project.
   Part p = ed.part ();
   CHECK (p.bendAngles.size () == 1 && std::abs (p.bendAngles[0] + 90.0) < 1e-9);
   CHECK (PartIo::writeFile ("part3d.svg", {p}));
   std::vector<Part> back;
   CHECK (PartIo::readFile ("part3d.svg", back) && back.size () == 1 && back[0].bendAngles.size () == 1 && std::abs (back[0].bendAngles[0] + 90.0) < 1e-6);
   CHECK (w.newProject (true));
   p.id = "bracket3d";
   w.addParts ({p}, "3d");
   CHECK (w.saveProject ("part3d.nestalis"));
   CHECK (w.newProject (true));
   CHECK (w.openProject ("part3d.nestalis"));
   CHECK (!w.partList ().empty () && w.partList ()[0].bendAngles.size () == 1 && std::abs (w.partList ()[0].bendAngles[0] + 90.0) < 1e-9);
   // A U bracket with holes, for the picture.
   Drawing u;
   u.rings << QPolygonF (QRectF (0, 0, 180, 90));
   for (double x : {45.0, 90.0, 135.0}) {
      QPolygonF hole;
      for (int k = 0; k < 40; ++k) hole << QPointF (x + 8 * std::cos (2 * M_PI * k / 40), 45 + 8 * std::sin (2 * M_PI * k / 40));
      u.rings << hole;
   }
   u.rings << QPolygonF (QRectF (75, 8, 30, 10));
   u.marks << seg (QPointF (-5, 25), QPointF (185, 25)) << seg (QPointF (-5, 65), QPointF (185, 65));
   u.bends << 90.0 << 90.0;
   ed.canvas ()->setDrawing (u, false);
   ed.rebuild3D (false);
   ed.view3D ()->setPreset (View3D::Preset::Iso);
   pump (200);
   std::printf ("3d: U bracket %d bends, %zu triangles, %.1f cm3%s\n", ed.solid3D ().bends, ed.solid3D ().mesh.triangles.size (),
                ed.solid3D ().mesh.volume () / 1000.0, ed.solid3D ().problem.empty () ? "" : " (problem)");
   CHECK (ed.solid3D ().bends == 2 && ed.solid3D ().problem.empty ());
   ed.grab ().save ("ui_82_part3d.png");
   // The buttons over the 3D view: fit it, the 3D alone (the drawing hidden) and close it.
   {
      View3D *view = ed.view3D ();
      auto corner = [view] (const char *name) -> QToolButton * {
         for (QToolButton *b : view->findChildren<QToolButton *> ("cornerTool")) {
            if (b->property ("cornerName").toString () == QLatin1String (name)) {
               return b;
            }
         }
         return nullptr;
      };
      QToolButton *fitButton = corner ("fit"), *expand = corner ("expand"), *close = corner ("close");
      CHECK (fitButton && expand && close && fitButton->isVisible () && close->isVisible ());
      if (fitButton && expand && close) {
         // Fit: after turning and zooming by hand, it fills the view again as at first.
         const QImage fitted = view->render (view->size ());
         view->setAngles (view->yaw () + 40.0, view->tilt () - 20.0);
         QWheelEvent wheel (QPointF (60, 60), QPointF (view->mapToGlobal (QPoint (60, 60))), QPoint (), QPoint (0, 480), Qt::NoButton, Qt::NoModifier,
                            Qt::NoScrollPhase, false);
         QCoreApplication::sendEvent (view, &wheel);
         CHECK (view->render (view->size ()) != fitted);
         view->setPreset (View3D::Preset::Iso);
         QWheelEvent wheel2 (QPointF (60, 60), QPointF (view->mapToGlobal (QPoint (60, 60))), QPoint (), QPoint (0, 480), Qt::NoButton, Qt::NoModifier,
                             Qt::NoScrollPhase, false);
         QCoreApplication::sendEvent (view, &wheel2);
         fitButton->click ();
         pump (50);
         CHECK (view->render (view->size ()) == fitted);
         // The 3D alone, over the drawing's place, and back.
         const int before = view->width ();
         expand->click ();
         pump (100);
         std::printf ("3d: alone %d px wide (beside the drawing %d px), drawing %s\n", view->width (), before, ed.canvas ()->isVisible () ? "shown" : "hidden");
         CHECK (!ed.canvas ()->isVisible () && view->isVisible () && view->width () > before + 200);
         ed.grab ().save ("ui_82b_part3d_alone.png");
         expand->click ();
         pump (100);
         CHECK (ed.canvas ()->isVisible () && view->isVisible ());
         // Close it while it is alone: the drawing comes back, alone.
         expand->click ();
         pump (50);
         close->click ();
         pump (100);
         CHECK (!ed.is3DShown () && ed.canvas ()->isVisible () && !expand->isChecked ());
         ed.show3D (true);
         pump (100);
         CHECK (ed.is3DShown () && ed.canvas ()->isVisible ());
      }
      // Dimensions in 3D: those seen in each view, with the size of the part's box; a button
      // (or D) hides them, and the choice is kept.
      const nestalis::Point3 size = view->mesh ().bounds ().size ();
      const auto dimsIn = [&] (View3D::Preset preset, const char *file) {
         view->setPreset (preset);
         view->grab ().save (file);
         QStringList axes;
         for (const QString &d : view->shownDimensions ()) {
            const QString axis = d.section (' ', 0, 0);
            const double value = QLocale ().toDouble (d.section (' ', 1));
            const double expected = axis == "X" ? size.x : axis == "Y" ? size.y : size.z;
            CHECK (std::abs (value - expected) < 0.006);
            axes << axis;
         }
         std::printf ("3d dims: %s\n", qPrintable (view->shownDimensions ().join (", ")));
         return axes.join (QString ());
      };
      CHECK (view->showDimensions ());
      CHECK (dimsIn (View3D::Preset::Top, "ui_82c_dims_top.png") == "XY");
      CHECK (dimsIn (View3D::Preset::Front, "ui_82d_dims_front.png") == "XZ");
      CHECK (dimsIn (View3D::Preset::Right, "ui_82e_dims_side.png") == "YZ");
      CHECK (dimsIn (View3D::Preset::Iso, "ui_82f_dims_iso.png") == "XYZ");
      QToolButton *dimsButton = corner ("dims");
      CHECK (dimsButton && dimsButton->isChecked ());
      if (dimsButton) {
         dimsButton->click ();
         view->grab ();
         CHECK (!view->showDimensions () && view->shownDimensions ().isEmpty () && !QSettings ().value ("view3d/dimensions").toBool ());
         QKeyEvent d (QEvent::KeyPress, Qt::Key_D, Qt::NoModifier);
         QCoreApplication::sendEvent (view, &d);
         view->grab ();
         CHECK (view->showDimensions () && dimsButton->isChecked () && view->shownDimensions ().size () == 3);
      }
   }
   // A tray: four flanges round a base, the corners cut away a little more than the bends take.
   {
      Drawing box;
      QPolygonF outline;
      const double W = 200, H = 140, f = 30, r = 33; // flange, corner relief
      outline << QPointF (r, 0) << QPointF (W - r, 0) << QPointF (W - r, r) << QPointF (W, r) << QPointF (W, H - r) << QPointF (W - r, H - r)
              << QPointF (W - r, H) << QPointF (r, H) << QPointF (r, H - r) << QPointF (0, H - r) << QPointF (0, r) << QPointF (r, r);
      box.rings << outline;
      QPolygonF slot;
      for (int k = 0; k < 40; ++k) slot << QPointF (W / 2 + 25 * std::cos (2 * M_PI * k / 40), H / 2 + 12 * std::sin (2 * M_PI * k / 40));
      box.rings << slot;
      box.marks << seg (QPointF (f, -5), QPointF (f, H + 5)) << seg (QPointF (W - f, -5), QPointF (W - f, H + 5))
                << seg (QPointF (-5, f), QPointF (W + 5, f)) << seg (QPointF (-5, H - f), QPointF (W + 5, H - f));
      box.bends << 90.0 << 90.0 << 90.0 << 90.0;
      ed.canvas ()->setDrawing (box, false);
      ed.rebuild3D (false);
      ed.view3D ()->setAngles (-30.0, 55.0);
      ed.view3D ()->fit ();
      pump (200);
      const auto b = ed.solid3D ().mesh.bounds ();
      std::printf ("3d: tray %d bends%s, %.1f x %.1f x %.1f mm\n", ed.solid3D ().bends, ed.solid3D ().problem.empty () ? "" : " (problem)", b.size ().x,
                   b.size ().y, b.size ().z);
      CHECK (ed.solid3D ().bends == 4 && ed.solid3D ().problem.empty () && b.size ().z > 25.0);
      ed.grab ().save ("ui_83_tray3d.png");
   }
   // Crossing lines: shown flat, and said why.
   u.marks << seg (QPointF (90, -5), QPointF (90, 95));
   u.bends << 90.0;
   ed.canvas ()->setDrawing (u, false);
   ed.rebuild3D (true);
   CHECK (!ed.solid3D ().problem.empty () && ed.solid3D ().bends == 0);
   ed.show3D (false);
   ed.reject ();
}

// ---- the window on common screens: everything in view, the right column without a scroll bar
static void screens (MainWindow &w)
{
   auto nest = [&] {
      bool done = false;
      auto conn = QObject::connect (&w, &MainWindow::nestingFinished, [&] { done = true; });
      w.setOptimiseSeconds (0);
      w.startNesting ();
      for (int k = 0; k < 1200 && !done; ++k) pump (50);
      QObject::disconnect (conn);
      return done;
   };
   QScrollArea *right = nullptr;
   for (auto *a : w.findChildren<QScrollArea *> ("settingsScroll")) right = a;
   CHECK (right != nullptr);
   auto fits = [&] { return right && !right->verticalScrollBar ()->isVisible (); };
   CHECK (w.newProject (true));
   w.resize (1440, 900);
   pump (200);
   w.grab ().save ("ui_60_empty.png");
   w.loadDemo (1);
   CHECK (nest ());
   pump (300);
   for (const auto &[size, name] : std::vector<std::pair<QSize, const char *>> {
           {QSize (1440, 900), "ui_61_1440x900.png"}, {QSize (1920, 1040), "ui_62_1920x1040.png"}, {QSize (1366, 720), "ui_63_1366x720.png"}}) {
      w.resize (size);
      pump (300);
      w.grab ().save (name);
      const bool ok = fits ();
      std::printf ("screen %dx%d: right column %s (%d px over)\n", size.width (), size.height (), ok ? "fits" : "scrolls", right ? right->verticalScrollBar ()->maximum () : -1);
      if (size.height () >= 900) CHECK (ok);
   }
   w.resize (1440, 900);
   // The report: from the bar of figures, over the view, and away again.
   {
      QPushButton *report = nullptr;
      for (auto *b : w.findChildren<QPushButton *> ("reportButton")) report = b;
      QFrame *panel = nullptr;
      for (auto *f : w.findChildren<QFrame *> ("reportPanel")) panel = f;
      CHECK (report && panel && !panel->isVisible ());
      if (report && panel) {
         report->click ();
         pump (200);
         CHECK (panel->isVisible () && w.view ()->rect ().contains (panel->geometry ()));
         w.grab ().save ("ui_66_report.png");
         w.setTheme (Theme::Mode::Light);
         pump (200);
         w.grab ().save ("ui_67_report_light.png");
         w.setTheme (Theme::Mode::Dark);
         for (QAction *a : w.findChildren<QAction *> ()) if (a->shortcut () == QKeySequence (Qt::Key_F7)) a->trigger ();
         pump (100);
         CHECK (!panel->isVisible () && !report->isChecked ());
      }
   }
   w.setTheme (Theme::Mode::Light);
   pump (200);
   w.grab ().save ("ui_64_light.png");
   w.setTheme (Theme::Mode::Dark);
   w.setManualMode (true);
   pump (200);
   w.grab ().save ("ui_65_manual.png");
   CHECK (fits ());
   w.setManualMode (false);
   pump (100);
   // Parts that do not fit: the report button asks to be looked at.
   {
      QPushButton *report = nullptr;
      for (auto *b : w.findChildren<QPushButton *> ("reportButton")) report = b;
      CHECK (report && !report->property ("attention").toBool ());
      w.setSheetSize (300, 200);
      CHECK (nest ());
      pump (200);
      CHECK (report && report->property ("attention").toBool ());
      w.grab ().save ("ui_68_report_attention.png");
      w.setSheetSize (1000, 600);
   }
}

// ---- bend lines from the DXF: kept on their part, drawn, engraved before cutting, saved
static void bendLines (MainWindow &w)
{
   // Examples copied by an older version are brought up to date; one the user changed is not.
   {
      const QString name ("04 CNC program for the viewer.nc");
      const QString ex = QDir (MainWindow::examplesFolder ()).filePath (name);
      QFile f (ex);
      CHECK (f.open (QIODevice::Append));
      f.write ("\n; my own note\n");
      f.close ();
      auto content = [&] { QFile g (ex); g.open (QIODevice::ReadOnly); return g.readAll (); };
      MainWindow::examplesFolder ();
      CHECK (content ().endsWith ("; my own note\n"));
      const QString key = "ejemplos/" + QString::fromLatin1 (QCryptographicHash::hash (name.toUtf8 (), QCryptographicHash::Md5).toHex ());
      QSettings ().setValue (key, QCryptographicHash::hash (content (), QCryptographicHash::Sha1).toHex ()); // "as an older version left it"
      MainWindow::examplesFolder ();
      CHECK (!content ().endsWith ("; my own note\n") && content ().size () > 1000);
   }
   CHECK (w.newProject (true));
   w.setSheetSize (1000, 600);
   CHECK (w.loadSvgFile (QDir (MainWindow::examplesFolder ()).filePath ("03 Parts from a CAD drawing.dxf")));
   const Part *bracket = nullptr;
   for (const Part &p : w.partList ()) if (p.id == "bracket") bracket = &p;
   CHECK (bracket && bracket->marks.size () == 1 && bracket->copies == 6);
   if (!bracket || bracket->marks.empty ()) return;
   const Ring line = bracket->marks[0];
   w.setOptimiseSeconds (0);
   bool done = false;
   auto conn = QObject::connect (&w, &MainWindow::nestingFinished, [&] { done = true; });
   w.startNesting ();
   for (int k = 0; k < 4000 && !done; ++k) pump (50); // minutes under the sanitizers, seconds otherwise
   QObject::disconnect (conn);
   CHECK (done);
   pump (200);
   auto marked = [&] {
      double mm = 0.0;
      for (const auto &plan : w.cutPlan ()) mm += plan.markLength;
      return mm;
   };
   std::printf ("bend lines: %.0f mm engraved\n", marked ());
   CHECK (marked () > 6 * 120.0 - 1.0 && marked () < 6 * 120.0 + 50.0); // six brackets, one 120 mm line each
   w.grab ().save ("ui_55_bend_lines.png");
   {
      // Close up: the brackets with their bend line, and the route over them.
      NestView *v = w.view ();
      v->fitInView (QRectF (-5, -5, 270, 330), Qt::KeepAspectRatio);
      pump (150);
      w.grab ().save ("ui_55b_bend_lines_close.png");
      v->fitAll ();
   }
   QAction *bends = nullptr;
   for (QAction *a : w.findChildren<QAction *> ()) if (a->text ().remove ('&').contains ("líneas de plegado")) bends = a;
   CHECK (bends && bends->isChecked ());
   if (bends) {
      bends->trigger ();
      pump (100);
      CHECK (marked () < 1.0);
      bends->trigger ();
      pump (100);
      CHECK (marked () > 6 * 120.0 - 1.0);
   }
   CHECK (w.exportDxf ("bend.dxf"));
   QFile d ("bend.dxf");
   CHECK (d.open (QIODevice::ReadOnly) && d.readAll ().contains ("BEND"));
   // Kept in the project and in the part list, where they were.
   CHECK (w.saveProject ("bend.nestalis"));
   CHECK (w.newProject (true));
   CHECK (w.openProject ("bend.nestalis"));
   pump (100);
   const Part *again = nullptr;
   for (const Part &p : w.partList ()) if (p.id == "bracket") again = &p;
   CHECK (again && again->marks.size () == 1 && again->marks[0] == line);
   CHECK (marked () > 6 * 120.0 - 1.0);
   CHECK (PartIo::writeFile ("bend.svg", w.partList ()));
   std::vector<Part> back;
   CHECK (PartIo::readFile ("bend.svg", back));
   const Part *read = nullptr;
   for (const Part &p : back) if (p.id == "bracket") read = &p;
   CHECK (read && read->marks.size () == 1 && read->marks[0].size () == 2);
   if (read && again && read->marks.size () == 1) {
      // The same line from the corner of the outline (to a ten-thousandth of a millimetre).
      const Box a = Geometry::boundingBox (again->shape.outer), b = Geometry::boundingBox (read->shape.outer);
      for (size_t k = 0; k < 2; ++k) {
         CHECK (std::llabs ((read->marks[0][k].x - b.min_x) - (again->marks[0][k].x - a.min_x)) <= Config::SCALE / 1000);
         CHECK (std::llabs ((read->marks[0][k].y - b.min_y) - (again->marks[0][k].y - a.min_y)) <= Config::SCALE / 1000);
      }
   }
}

// ---- which sheet suits the job: commercial formats and the stock, compared
static void sheetFormats (MainWindow &w)
{
   CHECK (w.newProject (true));
   w.setSheetSize (1000, 600);
   Part plate;
   plate.id = "plate_400x250";
   plate.copies = 8;
   const i64 S = Config::SCALE;
   plate.shape.outer = {{0, 0}, {400 * S, 0}, {400 * S, 250 * S}, {0, 250 * S}, {0, 0}};
   w.addParts ({plate}, "formats");
   // The rack: a remnant that takes the whole job, and one small sheet of which 8 would be needed.
   const QuoteSettings quote = Quoting::loadSettings ();
   std::vector<StockItem> keep = Stock::load ();
   std::vector<StockItem> stock = keep;
   StockItem remnant;
   remnant.remnant = true;
   remnant.material = quote.material.name;
   remnant.thickness = quote.material.thickness;
   remnant.width = 1300;
   remnant.height = 800;
   remnant.quantity = 1;
   remnant.location = "Shelf 2";
   StockItem small = remnant;
   small.remnant = false;
   small.width = 600;
   small.height = 400;
   StockItem other = remnant; // another material: not offered
   other.material = "Something else";
   stock.push_back (small);
   stock.push_back (remnant);
   stock.push_back (other);
   CHECK (Stock::save (stock));
   const std::vector<SheetCandidate> cands = w.sheetCandidates ();
   int remnants = 0, fromStock = 0, current = 0;
   for (const SheetCandidate &c : cands) {
      remnants += c.fromStock && c.stock.remnant;
      fromStock += c.fromStock;
      current += c.current;
   }
   CHECK (fromStock == 2 && remnants == 1 && current == 1);
   CHECK (!cands.empty () && cands[0].fromStock && cands[0].stock.remnant); // remnants first
   NestConfig cfg;
   cfg.spacing = 2 * S;
   cfg.margin = 5 * S;
   SheetCompareDialog dlg (w.partList (), cfg, quote.material, cands, &w);
   dlg.show ();
   QElapsedTimer t;
   t.start ();
   while (!dlg.finished () && t.elapsed () < 60000) pump (50);
   CHECK (dlg.finished ());
   const int best = dlg.best ();
   CHECK (best == 0); // the remnant: one sheet, the least material
   int smallRow = -1;
   for (int i = 0; i < int (cands.size ()); ++i) {
      if (cands[size_t (i)].fromStock && !cands[size_t (i)].stock.remnant) smallRow = i;
   }
   CHECK (smallRow >= 0 && dlg.results ()[size_t (smallRow)].sheets > 1);
   if (smallRow >= 0) CHECK (dlg.table ()->item (smallRow, 7)->text ().contains ("solo hay 1"));
   std::printf ("sheet formats: %d candidates, best %s\n", int (cands.size ()), qPrintable (best >= 0 ? cands[size_t (best)].name : QString ("none")));
   pump (100);
   dlg.grab ().save ("ui_54_sheet_formats.png");
   dlg.close ();
   // Using it: its size, and nested again.
   bool done = false;
   auto conn = QObject::connect (&w, &MainWindow::nestingFinished, [&] { done = true; });
   if (best >= 0) w.useSheetCandidate (cands[size_t (best)]);
   for (int k = 0; k < 4000 && !done; ++k) pump (50); // minutes under the sanitizers, seconds otherwise
   QObject::disconnect (conn);
   CHECK (done);
   const Box box = w.manualLayout ().sheetBox ();
   CHECK (box.max_x - box.min_x == 1300 * S && box.max_y - box.min_y == 800 * S);
   CHECK (w.manualLayout ().solution ().binsUsed == 1 && w.manualLayout ().items ().size () == 8);
   Stock::save (keep);
}

// ---- filler parts: only into the space the others leave, never a sheet of their own
static void fillers (MainWindow &w)
{
   CHECK (w.newProject (true));
   w.setSheetSize (1000, 600);
   Part plate = demoPart ("large_panel");
   plate.copies = 3;
   Part washer = demoPart ("washer");
   washer.copies = 300;
   washer.filler = true;
   w.addParts ({plate, washer}, "fillers");
   w.setOptimiseSeconds (0);
   bool done = false;
   auto conn = QObject::connect (&w, &MainWindow::nestingFinished, [&] { done = true; });
   w.startNesting ();
   for (int k = 0; k < 4000 && !done; ++k) pump (50); // minutes under the sanitizers, seconds otherwise
   QObject::disconnect (conn);
   CHECK (done);
   pump (100);
   auto washersOn = [&] {
      int n = 0;
      const ManualLayout &L = w.manualLayout ();
      for (const auto &it : L.items ()) n += L.parts ()[size_t (it.partIndex)].id == "washer";
      return n;
   };
   const Solution sol = w.manualLayout ().solution ();
   const int washers = washersOn ();
   std::printf ("fillers: %d of 300 washers on %d sheet(s)\n", washers, sol.binsUsed);
   CHECK (sol.binsUsed == 1 && sol.unplaced.empty ());
   CHECK (washers > 10 && washers < 300 && int (sol.fillersLeft.size ()) == 300 - washers);
   QString text;
   for (auto *l : w.findChildren<QLabel *> ("detail")) text += l->text () + "\n";
   CHECK (text.contains ("Piezas de relleno"));
   w.grab ().save ("ui_53_fillers.png");
   // Kept in the project and in the part list.
   CHECK (w.saveProject ("fillers.nestalis"));
   CHECK (w.newProject (true));
   CHECK (w.openProject ("fillers.nestalis"));
   pump (100);
   CHECK (w.partList ().size () == 2 && w.partList ()[1].filler && !w.partList ()[0].filler);
   CHECK (washersOn () == washers);
   CHECK (PartIo::writeFile ("fillers.svg", w.partList ()));
   std::vector<Part> back;
   CHECK (PartIo::readFile ("fillers.svg", back) && back.size () == 2 && back[1].filler && !back[0].filler);
   // A column of the CSV part list marks them too.
   QDir ().mkpath ("fill");
   CHECK (PartIo::writeFile ("fill/disc.svg", {demoPart ("large_disc")}));
   CHECK (PartIo::writeFile ("fill/plate.svg", {demoPart ("large_panel")}));
   {
      QFile csv ("fill/order.csv");
      CHECK (csv.open (QIODevice::WriteOnly));
      csv.write (QString::fromUtf8 ("Archivo;Cantidad;Relleno\r\ndisc.svg;2;no\r\nplate.svg;5;sí\r\n").toUtf8 ());
   }
   CHECK (w.newProject (true));
   QStringList problems;
   CHECK (w.loadPartList ("fill/order.csv", &problems) && problems.isEmpty ());
   CHECK (w.partList ().size () == 2 && !w.partList ()[0].filler && w.partList ()[1].filler);
}

// ---- urgent parts: nested first, on the first sheets
static void urgentParts (MainWindow &w)
{
   CHECK (w.newProject (true));
   w.setSheetSize (1000, 600);
   Part plate = demoPart ("large_panel");
   plate.copies = 8;
   Part disc = demoPart ("large_disc");
   disc.copies = 12;
   w.addParts ({plate, disc}, "urgent");
   w.setPartUrgent (1, true);
   CHECK (w.partList ()[1].urgent && !w.partList ()[0].urgent);
   bool subtitle = false;
   if (auto *t = w.findChild<QTableWidget *> ()) subtitle = t->item (1, 0) && t->item (1, 0)->data (Qt::UserRole + 1).toString ().startsWith ("urgente · ");
   CHECK (subtitle);
   w.setOptimiseSeconds (2);
   bool done = false;
   auto conn = QObject::connect (&w, &MainWindow::nestingFinished, [&] { done = true; });
   w.startNesting ();
   for (int k = 0; k < 4000 && !done; ++k) pump (50);
   QObject::disconnect (conn);
   CHECK (done);
   pump (100);
   const ManualLayout &L = w.manualLayout ();
   std::vector<int> discsOn (8, 0), platesOn (8, 0);
   for (const auto &it : L.items ()) {
      if (it.binIndex < 0 || it.binIndex >= 8) continue;
      (L.parts ()[size_t (it.partIndex)].id == "large_disc" ? discsOn : platesOn)[size_t (it.binIndex)]++;
   }
   const int u = w.urgentSheets ();
   std::printf ("urgent: 12 discs on sheets 1-%d (sheet 1: %d discs, %d plates), %d sheets\n", u, discsOn[0], platesOn[0],
                L.solution ().binsUsed);
   CHECK (u >= 1 && u <= 2 && discsOn[0] >= 6);
   int total = 0;
   for (int s = 0; s < u; ++s) total += discsOn[size_t (s)];
   CHECK (total == 12); // every urgent copy on the first sheets
   QString text;
   for (auto *l : w.findChildren<QLabel *> ("detail")) text += l->text () + "\n";
   CHECK (text.contains ("Piezas urgentes"));
   // Kept in the project, in the SVG part list and in the CSV column; one or the other with filler.
   CHECK (w.saveProject ("urgent.nestalis"));
   CHECK (w.newProject (true));
   CHECK (w.openProject ("urgent.nestalis"));
   pump (100);
   CHECK (w.partList ().size () == 2 && w.partList ()[1].urgent && !w.partList ()[0].urgent);
   CHECK (w.urgentSheets () == u);
   CHECK (PartIo::writeFile ("urgent.svg", w.partList ()));
   std::vector<Part> back;
   CHECK (PartIo::readFile ("urgent.svg", back) && back.size () == 2 && back[1].urgent && !back[0].urgent);
   w.setPartFiller (1, true);
   CHECK (w.partList ()[1].filler && !w.partList ()[1].urgent);
   w.setPartUrgent (1, true);
   CHECK (!w.partList ()[1].filler && w.partList ()[1].urgent);
   QDir ().mkpath ("urg");
   CHECK (PartIo::writeFile ("urg/disc.svg", {demoPart ("large_disc")}));
   CHECK (PartIo::writeFile ("urg/plate.svg", {demoPart ("large_panel")}));
   {
      QFile csv ("urg/order.csv");
      CHECK (csv.open (QIODevice::WriteOnly));
      csv.write (QString::fromUtf8 ("File;Qty;Urgent\r\ndisc.svg;2;yes\r\nplate.svg;5;no\r\n").toUtf8 ());
   }
   CHECK (w.newProject (true));
   QStringList problems;
   CHECK (w.loadPartList ("urg/order.csv", &problems) && problems.isEmpty ());
   CHECK (w.partList ().size () == 2 && w.partList ()[0].urgent && !w.partList ()[1].urgent);
}

// ---- zones to keep free on the sheet: the nesting, the manual mode and the skeleton keep off them
static void sheetZones (MainWindow &w)
{
   CHECK (w.newProject (true));
   w.setSheetSize (1000, 600);
   Part plate = demoPart ("large_panel");
   plate.copies = 6;
   Part disc = demoPart ("large_disc");
   disc.copies = 6;
   w.addParts ({plate, disc}, "zones");
   const std::vector<QRectF> zones {QRectF (0, 0, 120, 600), QRectF (560, 200, 160, 160)};
   w.setSheetZones (zones);
   CHECK (w.sheetZones ().size () == 2);
   CHECK (w.manualLayout ().bin ().boundary.holes.size () == 2);
   w.setOptimiseSeconds (2);
   bool done = false;
   auto conn = QObject::connect (&w, &MainWindow::nestingFinished, [&] { done = true; });
   w.startNesting ();
   for (int k = 0; k < 4000 && !done; ++k) pump (50);
   QObject::disconnect (conn);
   CHECK (done);
   pump (150);
   const ManualLayout &L = w.manualLayout ();
   auto onZone = [&] (const SolutionItem &it) {
      const Polygon placed = Geometry::translatePoly (L.shape (it.partIndex, it.rotationDeg), it.tx, it.ty);
      const Box b = Geometry::boundingBox (placed.outer);
      const QRectF r (b.min_x * Config::invSCALE (), b.min_y * Config::invSCALE (), (b.max_x - b.min_x) * Config::invSCALE (),
                      (b.max_y - b.min_y) * Config::invSCALE ());
      for (const QRectF &z : zones) {
         if (r.intersects (z.adjusted (0.01, 0.01, -0.01, -0.01))) return true;
      }
      return false;
   };
   int bad = 0;
   for (const auto &it : L.items ()) bad += onZone (it);
   const std::vector<char> conflicts = L.conflicts ();
   std::printf ("zones: %zu parts on %d sheets, %d on a zone, %d conflicts\n", L.items ().size (), L.solution ().binsUsed, bad,
                int (std::count (conflicts.begin (), conflicts.end (), 1)));
   CHECK (L.items ().size () == 12 && bad == 0 && std::count (conflicts.begin (), conflicts.end (), 1) == 0);
   QString text;
   for (auto *l : w.findChildren<QLabel *> ("detail")) text += l->text () + "\n";
   CHECK (text.contains ("Zonas libres: 2"));
   w.grab ().save ("ui_81_zones_nest.png");
   // The skeleton goes round them.
   w.setSkeletonCut (true, 200);
   pump (300);
   int through = 0, cuts = 0;
   for (const auto &plan : w.cutPlan ())
      for (const auto &c : plan.contours)
         if (c.item == -2) {
            ++cuts;
            for (size_t i = 1; i < c.path.size (); ++i) {
               const QPointF mid ((c.path[i - 1].x + c.path[i].x) / 2.0, (c.path[i - 1].y + c.path[i].y) / 2.0);
               for (const QRectF &z : zones) through += z.adjusted (0.5, 0.5, -0.5, -0.5).contains (mid);
            }
         }
   std::printf ("zones: %d skeleton cuts, %d through a zone\n", cuts, through);
   CHECK (cuts > 0 && through == 0);
   w.setSkeletonCut (false);
   // By hand: a part dropped on a zone slides off it; one moved onto it is marked.
   {
      ManualLayout M = L;
      auto mm = [] (double v) { return static_cast<i64> (std::llround (v * Config::SCALE)); };
      const int sheet = M.sheetCount () - 1; // the last one has room
      const Box sb = Geometry::boundingBox (M.shape (1, 0.0).outer); // so the part's corner goes where asked
      const auto q = M.resolve (1, 0.0, sheet, Point {mm (600) - sb.min_x, mm (250) - sb.min_y}, -1);
      CHECK (q.has_value ());
      if (q) {
         const int i = M.addItem (1, 0.0, sheet, *q);
         CHECK (!onZone (M.items ()[size_t (i)]));
         M.setItem (i, 0.0, sheet, Point {mm (580) - sb.min_x, mm (220) - sb.min_y});
         const std::vector<char> now = M.conflicts ();
         CHECK (now[size_t (i)] == 1);
      }
   }
   // Kept in the project; out of date once they change.
   CHECK (w.saveProject ("zones.nestalis"));
   CHECK (w.newProject (true));
   CHECK (w.sheetZones ().empty () && w.manualLayout ().bin ().boundary.holes.empty ());
   CHECK (w.openProject ("zones.nestalis"));
   pump (100);
   CHECK (w.sheetZones ().size () == 2 && w.manualLayout ().bin ().boundary.holes.size () == 2);
   CHECK (!w.isModified ());
   w.setSheetZones ({zones[0]});
   CHECK (w.isModified () && w.manualLayout ().bin ().boundary.holes.size () == 1);
   // The dialog: draw by numbers, a strip along an edge.
   {
      SheetZonesDialog dlg (1000, 600, 5, w.sheetZones (), &w);
      dlg.addStrip (3, 40);
      CHECK (dlg.zones ().size () == 2 && std::abs (dlg.zones ()[1].top () - 560) < 1e-9 && std::abs (dlg.zones ()[1].width () - 1000) < 1e-9);
      dlg.show ();
      pump (150);
      dlg.grab ().save ("ui_80_zones_dialog.png");
      dlg.close ();
   }
   CHECK (std::abs (SheetZones::area (1000, 600, {QRectF (0, 0, 100, 100), QRectF (50, 50, 100, 100)}) - 17500.0) < 1e-6);
   w.setSheetZones ({});
}

// ---- un-nest: every part off the sheets in one step, and back with undo
static void unnest (MainWindow &w)
{
   CHECK (w.newProject (true));
   CHECK (w.openProject (QDir (MainWindow::examplesFolder ()).filePath ("02 Complete nested job.nestalis")));
   pump (300);
   const ManualLayout &L = w.manualLayout ();
   const int placed = int (L.items ().size ()), sheets = L.sheetCount (), types = w.partTypes (), units = w.units ();
   CHECK (placed > 0 && sheets > 1);
   QAction *clear = nullptr;
   for (QAction *a : w.findChildren<QAction *> ()) {
      if (a->shortcut () == QKeySequence ("Ctrl+Shift+Del")) clear = a;
   }
   CHECK (clear && clear->isEnabled ());
   if (clear) clear->trigger ();
   pump (200);
   CHECK (L.items ().empty () && L.sheetCount () == 1);
   CHECK (w.partTypes () == types && w.units () == units); // the list is not touched
   CHECK (clear && !clear->isEnabled ());
   CHECK (w.clearSheets () == 0); // nothing left to take off
   bool buttonOff = false; // the button over the view follows the action
   for (auto *b : w.findChildren<QPushButton *> ()) {
      if (b->toolTip ().contains ("Ctrl+Mayús+Supr")) buttonOff = !b->isEnabled ();
   }
   CHECK (buttonOff);
   w.grab ().save ("ui_52_unnested.png");
   w.undo ();
   pump (200);
   CHECK (int (L.items ().size ()) == placed && L.sheetCount () == sheets);
   CHECK (clear && clear->isEnabled ());
   w.redo ();
   pump (100);
   CHECK (L.items ().empty ());
   w.undo ();
   pump (100);
   // In manual mode too; the sheet keeps its size.
   w.setManualMode (true);
   pump (100);
   const Box before = L.sheetBox ();
   CHECK (w.clearSheets () == placed);
   CHECK (L.items ().empty () && L.sheetBox ().max_x == before.max_x && L.sheetBox ().max_y == before.max_y);
   w.undo ();
   pump (100);
   CHECK (int (L.items ().size ()) == placed);
   w.setManualMode (false);
   std::printf ("un-nest: %d parts off %d sheets and back\n", placed, sheets);
}

// ---- damaged files: a project, an SVG or a part list cut short or with garbage must not crash
static void damagedFiles (MainWindow &w)
{
   QFile f (":/examples/02 Complete nested job.nestalis");
   CHECK (f.open (QIODevice::ReadOnly));
   const QByteArray good = f.readAll ();
   std::mt19937 rng (7);
   int opened = 0, tried = 0;
   for (int k = 0; k < 160; ++k) {
      QByteArray bad = good;
      if (k < 40) {
         bad.truncate (static_cast<int> (good.size () * (k + 1) / 41));
      } else if (k < 120) {
         for (int n = 0, flips = 1 + static_cast<int> (rng () % 20); n < flips; ++n) {
            bad[static_cast<int> (rng () % static_cast<unsigned> (bad.size ()))] = static_cast<char> (rng () % 256);
         }
      } else {
         // valid JSON with odd values: negative sizes, huge quantities, wrong types
         QString t = QString::fromUtf8 (good);
         const char *swaps[][2] = {{"\"ancho\":", "\"ancho\":-"}, {"\"cantidad\":", "\"cantidad\":99999999"}, {"\"separacion\":", "\"separacion\":\"x\","},
                                   {"\"margen\":", "\"margen\":1e308,\"_\":"}, {"\"giros\":", "\"giros\":\"nada\",\"_\":"}};
         const auto &sw = swaps[k % 5];
         t.replace (QString::fromLatin1 (sw[0]), QString::fromLatin1 (sw[1]));
         bad = t.toUtf8 ();
      }
      ProjectData d;
      QString error;
      ++tried;
      if (Project::fromJson (bad, d, &error)) {
         ++opened;
         CHECK (d.sheetWidth > 0 && d.sheetHeight > 0 && std::isfinite (d.sheetWidth) && std::isfinite (d.margin) && std::isfinite (d.spacing));
         for (const Part &p : d.parts) CHECK (p.copies >= 1);
      } else {
         CHECK (!error.isEmpty ());
      }
   }
   std::printf ("damaged projects: %d of %d open\n", opened, tried);
   // A project whose placement is damaged still gives its list of parts.
   {
      QString t = QString::fromUtf8 (good);
      const int at = t.indexOf ("\"colocadas\"");
      CHECK (at > 0);
      t.insert (t.indexOf ('[', at) + 1, "[1,2],");
      ProjectData d;
      QString error;
      CHECK (Project::fromJson (t.toUtf8 (), d, &error) && d.layoutLost && d.parts.size () == 42 && d.layout.items.empty ());
      QFile out ("damaged_placement.nestalis");
      CHECK (out.open (QIODevice::WriteOnly) && out.write (t.toUtf8 ()) > 0);
      out.close ();
      CHECK (w.newProject (true) && w.openProject ("damaged_placement.nestalis"));
      CHECK (w.partTypes () == 42);
      CHECK (w.statusBar ()->currentMessage ().contains (QString::fromUtf8 ("dañada")));
   }
   // a damaged SVG and a list of garbage
   QFile svg (":/examples/01 Assorted parts.svg");
   CHECK (svg.open (QIODevice::ReadOnly));
   const QByteArray goodSvg = svg.readAll ();
   for (int k = 0; k < 60; ++k) {
      QByteArray bad = goodSvg;
      for (int n = 0, flips = 1 + static_cast<int> (rng () % 30); n < flips; ++n) {
         bad[static_cast<int> (rng () % static_cast<unsigned> (bad.size ()))] = static_cast<char> (rng () % 256);
      }
      QString error;
      const auto parts = PartIo::fromSvg (bad.left (static_cast<int> (rng () % static_cast<unsigned> (bad.size ()))), &error);
      for (const Part &p : parts) CHECK (!p.shape.IsPolygonEmpty ());
   }
   QFile junk ("garbage.csv");
   CHECK (junk.open (QIODevice::WriteOnly));
   for (int k = 0; k < 3000; ++k) junk.putChar (static_cast<char> (rng () % 256));
   junk.close ();
   QStringList problems;
   const int types = w.partTypes ();
   w.loadPartList ("garbage.csv", &problems);
   CHECK (w.partTypes () == types);
}

int main (int argc, char **argv)
{
   std::setvbuf (stdout, nullptr, _IONBF, 0);
   // A real drawing made with a CAD library (arcs, bulges, splines, ellipses, texts): the DXF example.
   QFile::remove ("real.dxf");
   QFile::copy (":/examples/03 Parts from a CAD drawing.dxf", "real.dxf");
   QFile::setPermissions ("real.dxf", QFile::ReadOwner | QFile::WriteOwner);
   // As on a Spanish Windows: decimal comma, and a point that Qt would take for thousands.
   QLocale::setDefault (QLocale (QLocale::Spanish, QLocale::Spain));
   QApplication app (argc, argv);
   QApplication::setOrganizationName ("NestalisCheck");
   Theme::apply (app, Theme::Mode::Dark);
   // The checks compare what the interface shows: they were written with it in Spanish, so it
   // runs in Spanish (through the translation table, which they check too). The examples are
   // made in English; CHECK_LANGUAGE runs the interface in any language.
   const bool examples = qEnvironmentVariableIsSet ("MAKE_EXAMPLES") || qEnvironmentVariableIsSet ("MAKE_BENT_EXAMPLES");
   const QString language = qEnvironmentVariableIsSet ("CHECK_LANGUAGE") ? qEnvironmentVariable ("CHECK_LANGUAGE")
                                                                         : examples ? QStringLiteral ("en") : QStringLiteral ("es");
   I18n::load (language);
   nestalis::setCommentTranslator ([] (const std::string &s) { return I18n::comment (s.c_str ()).toStdString (); });
   if (!qEnvironmentVariableIsSet ("CHECK_LANGUAGE") && !examples) {
      QLocale::setDefault (QLocale (QLocale::Spanish, QLocale::Spain)); // as on a Spanish Windows (see above)
   }
   MainWindow w;
   w.resize (1400, 900);
   w.show ();
   pump (200);
   // An empty job: the first steps over the sheet.
   {
      auto *welcome = w.findChild<QFrame *> ("welcomeCard");
      CHECK (welcome && welcome->isVisible ());
   }
   w.grab ().save ("ui_1_empty.png");
   if (qEnvironmentVariableIsSet ("MAKE_EXAMPLES")) {
      // The example files that come with the program.
      const QString out = qEnvironmentVariable ("MAKE_EXAMPLES");
      QDir ().mkpath (out);
      w.setMachine (MachineDialog::presets ().front ());
      w.loadDemo (1);
      w.setOptimiseSeconds (0);
      bool done = false;
      QObject::connect (&w, &MainWindow::nestingFinished, [&] { done = true; });
      w.startNesting ();
      for (int k = 0; k < 1200 && !done; ++k) pump (50);
      JobInfo info;
      info.order = "2026-001";
      info.customer = QString::fromUtf8 ("Example customer");
      info.name = QString::fromUtf8 ("Example job");
      info.notes = QString::fromUtf8 ("Nestalis example: 42 different parts, 486 pieces on 1000 × 600 mm sheets. "
                                      "Try simulating the cut (F6), looking at it in the viewer (Ctrl+Shift+V) or sending it to a folder (F9).");
      w.setJobInfo (info);
      CHECK (done && w.saveProject (out + "/02 Complete nested job.nestalis"));
      const auto progs = w.programs (nestalis::PostProcessor::byId ("iso"));
      QFile nc (out + "/04 CNC program for the viewer.nc");
      CHECK (!progs.empty () && nc.open (QIODevice::WriteOnly) && nc.write (progs.front ().second) > 0);
      std::printf (fails ? "RESULT: %d FAILED\n" : "RESULT: all correct\n", fails);
      return fails ? 1 : 0;
   }
   if (qEnvironmentVariableIsSet ("MAKE_BENT_EXAMPLES")) {
      // Only the bent part examples (05, 06), leaving the others as they are.
      const QString out = qEnvironmentVariable ("MAKE_BENT_EXAMPLES");
      QDir ().mkpath (out);
      w.setMachine (MachineDialog::presets ().front ());
      makeBentExamples (w, out);
      std::printf (fails ? "RESULT: %d FAILED\n" : "RESULT: all correct\n", fails);
      return fails ? 1 : 0;
   }
   if (qEnvironmentVariableIsSet ("ROTATION_SHOTS")) {
      // The example job nested with every 90° and with every 15°, ROTATION_SHOTS seconds each:
      // every 15° includes the right angles, so it must not come out emptier.
      const int seconds = qEnvironmentVariableIntValue ("ROTATION_SHOTS");
      QComboBox *rotations = nullptr;
      for (auto *c : w.findChildren<QComboBox *> ()) if (c->count () == 5 && c->itemText (4).contains ("15")) rotations = c;
      CHECK (rotations != nullptr);
      w.loadDemo (1);
      for (int index : {2, 4}) {
         if (!rotations) break;
         rotations->setCurrentIndex (index);
         w.setOptimiseSeconds (seconds);
         bool done = false;
         auto conn = QObject::connect (&w, &MainWindow::nestingFinished, [&] { done = true; });
         QElapsedTimer clock;
         clock.start ();
         w.startNesting ();
         for (int k = 0; k < 12000 && !done; ++k) pump (50);
         QObject::disconnect (conn);
         CHECK (done);
         pump (300);
         const auto &sol = w.manualLayout ().solution ();
         std::printf ("rotations %d: %d sheets, %d placed, %d unplaced, %.1f s\n", index, sol.binsUsed,
                      int (w.manualLayout ().items ().size ()), int (sol.unplaced.size ()), clock.elapsed () / 1000.0);
         w.grab ().save (QStringLiteral ("rotations_%1.png").arg (index));
      }
      std::printf (fails ? "RESULT: %d FAILED\n" : "RESULT: all correct\n", fails);
      return fails ? 1 : 0;
   }
   if (qEnvironmentVariableIsSet ("FEATURES_ONLY")) { // the newest features alone, for a quick check
      partDetails (w);
      drawPro (w);
      partCheckAndLeads (w);
      headShieldGui (w);
      urgentParts (w);
      sheetZones (w);
      part3D (w);
      bentPart (w);
      pressBrake (w);
      bentExamples (w);
      production (w);
      community (w);
      editorTools (w);
      anyMachine (w);
      manualReader (w);
      cutTables (w);
      helpEverywhere (w);
      helpManual (w);
      std::printf (fails ? "RESULT: %d FAILED\n" : "RESULT: all correct\n", fails);
      return fails ? 1 : 0;
   }
   if (qEnvironmentVariableIsSet ("CUT_TABLES_ONLY")) {
      QDir ().mkpath ("manuals");
      helpManual (w);
      cutTables (w);
      std::printf (fails ? "RESULT: %d FAILED\n" : "RESULT: all correct\n", fails);
      return fails ? 1 : 0;
   }
   if (qEnvironmentVariableIsSet ("MANUAL_ONLY")) { // reading manuals and the AI models alone
      manualReader (w);
      std::printf (fails ? "RESULT: %d FAILED\n" : "RESULT: all correct\n", fails);
      return fails ? 1 : 0;
   }
   if (qEnvironmentVariableIsSet ("CHECK_LANGUAGE")) {
      translation (w, qEnvironmentVariable ("CHECK_LANGUAGE"));
      std::printf (fails ? "RESULT: %d FAILED\n" : "RESULT: all correct\n", fails);
      return fails ? 1 : 0;
   }
   if (qEnvironmentVariableIsSet ("SCREENS_ONLY")) {
      screens (w);
      std::printf (fails ? "RESULT: %d FAILED\n" : "RESULT: all correct\n", fails);
      return fails ? 1 : 0;
   }
   if (qEnvironmentVariableIsSet ("CONNECTION_ONLY")) { // just the postprocessors and the machine link
      w.loadDemo (1);
      w.setManualMode (true);
      pump (100);
      for (int k = 0; k < 3; ++k) {
         for (const char *id : {"large_panel", "large_frame", "L_bracket", "large_disc", "ring"}) {
            w.view ()->placePart (demoPart (id));
         }
      }
      pump (300);
      realMachine (w);
      viewerAndLog (w);
      workshop (w);
      examplesAndDnc (w);
      stockAndGrain (w);
      libraryMore (w);
      improvements (w);
      damagedFiles (w);
      skeletonAndRotations (w);
      partDetails (w);
      drawPro (w);
      partCheckAndLeads (w);
      headShieldGui (w);
      bendLines (w);
      sheetFormats (w);
      fillers (w);
      unnest (w);
      anyMachine (w);
      manualReader (w);
      cutTables (w);
      helpEverywhere (w);
      std::printf (fails ? "RESULT: %d FAILED\n" : "RESULT: all correct\n", fails);
      return fails ? 1 : 0;
   }
   CHECK (!w.hasSolution ());
   w.loadDemo (1);
   pump (100);
   w.grab ().save ("ui_2_parts.png");
   CHECK (!w.findChild<QFrame *> ("welcomeCard")->isVisible ()); // with parts, out of the way
   w.setManualMode (true);
   pump (100);
   NestView *v = w.view ();
   ManualLayout &L = w.manualLayout ();
   CHECK (w.manualMode ());
   CHECK (L.items ().empty () && L.sheetCount () == 1);

   // ---- drag & drop from the parts list: row 1 = marco_grande (300x200, window 236x136)
   CHECK (dropFromList (v, 1, QPointF (165, 115)));
   CHECK (L.items ().size () == 1);
   const int frame = 0;
   CHECK (L.parts ()[size_t (L.items ()[0].partIndex)].id == "large_frame");
   // and a panel (row 0, 380x240) dropped ON the frame: collision pushes it out
   CHECK (dropFromList (v, 0, QPointF (180, 130)));
   CHECK (L.items ().size () == 2);
   v->refresh ();
   CHECK (v->conflictCount () == 0);

   // ---- place a small part (row of "small_disc") with the Colocar logic, then drag it INTO the window of the frame
   int discRow = -1;
   for (int r = 0; r < 60; ++r) { (void) r; }
   (void) discRow;
   v->placePart (demoPart ("small_disc"));
   const int disc = int (L.items ().size ()) - 1;
   const Box fb = placedBox (L, frame);
   const QPointF windowCentre ((fb.min_x + fb.max_x) / 2e4, (fb.min_y + fb.max_y) / 2e4);
   dragItem (v, L, disc, windowCentre);
   const Box db = placedBox (L, disc);
   CHECK (db.min_x > fb.min_x + 32 * 10000 - 10 && db.max_x < fb.max_x - 32 * 10000 + 10); // inside the window
   CHECK (db.min_y > fb.min_y + 32 * 10000 - 10 && db.max_y < fb.max_y - 32 * 10000 + 10);
   CHECK (std::abs ((db.min_x + db.max_x) / 2e4 - windowCentre.x ()) < 1.0); // exactly where dropped
   CHECK (v->conflictCount () == 0);

   // ---- collision ON: drag the disc onto the frame wall -> it slides off the wall
   const QPointF wall (fb.min_x / 1e4 + 16, windowCentre.y ());
   dragItem (v, L, disc, wall);
   CHECK (v->conflictCount () == 0);
   const Box db2 = placedBox (L, disc);
   CHECK (!(db2.max_x > fb.min_x && db2.min_x < fb.min_x + 32 * 10000 && db2.max_y > fb.min_y && db2.min_y < fb.max_y)); // not on the wall

   // ---- collision OFF: same drag -> overlap allowed and flagged
   v->setCollision (false);
   dragItem (v, L, disc, wall);
   CHECK (v->conflictCount () == 2);
   w.grab ().save ("manual_conflict.png");
   v->setCollision (true);
   dragItem (v, L, disc, windowCentre); // back inside the hole: collision resolves it
   CHECK (v->conflictCount () == 0);

   // ---- rotate the panel with the keyboard (R), collision keeps it valid
   const int panel = 1;
   const double before = L.items ()[size_t (panel)].rotationDeg;
   dragItem (v, L, panel, itemCenter (v, L, panel)); // click = select (no move)
   QKeyEvent r (QEvent::KeyPress, Qt::Key_R, Qt::NoModifier, "r");
   QApplication::sendEvent (v, &r);
   CHECK (std::abs (L.items ()[size_t (panel)].rotationDeg - std::fmod (before + 90.0, 360.0)) < 1e-9);
   CHECK (v->conflictCount () == 0);

   // ---- fill with many copies via "Colocar": never conflicts, opens new sheets when needed
   const Part pL = demoPart ("L_bracket");
   for (int k = 0; k < 40; ++k) v->placePart (pL);
   const Part pT = demoPart ("small_triangle");
   for (int k = 0; k < 40; ++k) v->placePart (pT);
   CHECK (v->conflictCount () == 0);
   std::printf ("placed %zu parts on %d sheets\n", L.items ().size (), L.sheetCount ());

   // independent check of every pair (spacing ignored): no overlap, all inside the sheet
   const auto bad = L.conflicts ();
   CHECK (std::count (bad.begin (), bad.end (), 1) == 0);

   // ---- remove with Supr
   const size_t n = L.items ().size ();
   QKeyEvent del (QEvent::KeyPress, Qt::Key_Delete, Qt::NoModifier);
   QApplication::sendEvent (v, &del);
   CHECK (L.items ().size () == n - 1);

   // ---- the sheet can be changed in manual mode: nothing is lost, what no longer fits turns red
   {
      const size_t before = L.items ().size ();
      auto *width = w.findChild<QDoubleSpinBox *> ();
      CHECK (width != nullptr);
      width->setValue (400.0); // narrower than what is placed
      pump (50);
      CHECK (L.items ().size () == before);
      CHECK (v->conflictCount () > 0);
      w.grab ().save ("ui_5_sheet_reduced.png");
      width->setValue (1000.0);
      pump (50);
      CHECK (v->conflictCount () == 0);
   }

   // ---- switching back to automatic keeps the layout (read-only)
   const size_t kept = L.items ().size ();
   w.setManualMode (false);
   CHECK (L.items ().size () == kept && !v->editable ());
   w.setManualMode (true);
   CHECK (v->editable ());

   // ---- export reflects the manual layout
   CHECK (w.exportSvg ("manual.svg"));
   v->fitAll ();
   pump (100);
   w.grab ().save ("manual_dark.png");
   w.setTheme (Theme::Mode::Light);
   pump (300);
   w.grab ().save ("manual_light.png");

   // ---- automatic nest: replaces the layout, then reports when it goes out of date
   w.setOptimiseSeconds (0);
   bool done = false;
   QObject::connect (&w, &MainWindow::nestingFinished, [&] { done = true; });
   w.startNesting ();
   CHECK (!w.manualMode ()); // nesting shows its result in automatic mode
   for (int k = 0; k < 4000 && !done; ++k) pump (50); // minutes under the sanitizers, seconds otherwise
   CHECK (done);
   CHECK (L.items ().size () == 486);
   CHECK (v->conflictCount () == 0);
   auto *summary = w.findChild<QLabel *> ("detail");
   CHECK (summary && !summary->text ().contains ("Pulsa Anidar para actualizarlo"));
   w.grab ().save ("ui_3_nested_light.png");
   w.setTheme (Theme::Mode::Dark);
   pump (200);
   w.grab ().save ("ui_3_nested_dark.png");

   // ---- cutting: plan, path on screen, simulation, G-code
   {
      int contours = 0;
      for (const auto &it : L.items ()) contours += 1 + static_cast<int> (L.parts ()[it.partIndex].shape.holes.size ());
      const auto &plans = w.cutPlan ();
      CHECK (static_cast<int> (plans.size ()) == L.sheetCount ());
      int pierces = 0; double seconds = 0;
      for (const auto &p : plans) { pierces += p.pierces; seconds += p.seconds; }
      std::printf ("cut: %d contours, %d pierces, %.1f min\n", contours, pierces, seconds / 60);
      CHECK (pierces == contours);
      CHECK (seconds > 0);
      // Every contour inside another one comes before it (holes before their part, parts in holes before the hole).
      CHECK (std::abs (v->cutSeconds () - seconds) < 1e-6);
      w.setCutPathVisible (true);
      pump (200);
      w.grab ().save ("ui_6_path.png");
      v->fitInView (QRectF (-4, -4, 360, 230), Qt::KeepAspectRatio);
      pump (150);
      v->grab ().save ("ui_6b_path_detail.png");
      w.startSimulation ();
      pump (300);
      CHECK (v->simulating ());
      w.seekSimulation (v->cutSheetStarts ()[1] + plans[1].seconds * 0.45);
      pump (200);
      w.grab ().save ("ui_7_simulation.png");
      w.seekSimulation (plans[0].seconds * 0.55);
      v->fitInView (QRectF (-4, -4, 1010, 610), Qt::KeepAspectRatio);
      pump (150);
      v->grab ().save ("ui_7b_simulation_sheet1.png");
      // Machine, camera, live settings, speed
      w.stopSimulation ();
      w.startSimulation ();
      pump (400);
      CHECK (w.simulationPlaying () && w.simulationTime () > 0); // it plays on its own
      w.setSimulationSpeed (250);
      CHECK (std::abs (w.simulationSpeed () - 250) < 6);
      w.showSimulationSettings (true);
      w.setMachineVisible (true);
      w.setSimulationCamera (1);
      w.seekSimulation (plans[0].seconds * 0.42);
      for (int k = 0; k < 12; ++k) v->animateEffects (0.03, true);
      pump (150);
      w.grab ().save ("ui_9_machine.png");
      w.setTheme (Theme::Mode::Light);
      pump (150);
      for (int k = 0; k < 12; ++k) v->animateEffects (0.03, true);
      w.grab ().save ("ui_9c_machine_light.png");
      w.setTheme (Theme::Mode::Dark);
      pump (150);
      {
         const double total0 = v->cutSeconds (), at0 = w.simulationTime ();
         MachineProfile fast = w.machine ();
         fast.params.feed *= 2;
         w.setMachine (fast);
         CHECK (v->simulating ()); // still on
         CHECK (v->cutSeconds () < total0);
         CHECK (std::abs (w.simulationTime () / v->cutSeconds () - at0 / total0) < 1e-6); // same point of the job
         fast.params.feed /= 2;
         w.setMachine (fast);
      }
      w.showSimulationSettings (false);
      w.setSimulationCamera (2);
      w.seekSimulation (plans[0].seconds * 0.61);
      for (int k = 0; k < 12; ++k) v->animateEffects (0.03, true);
      pump (150);
      v->grab ().save ("ui_9b_follow_head.png");
      w.setSimulationCamera (1);
      w.stopSimulation ();
      CHECK (!v->simulating ());
      w.setCutPathVisible (false);
      CHECK (w.exportGcode ("test.nc"));
      QFile g ("test.nc");
      CHECK (g.open (QIODevice::ReadOnly));
      const QByteArray code = g.readAll ();
      CHECK (code.startsWith ("(Nestalis"));
      CHECK (code.count ("\nM3\n") == pierces);
      CHECK (code.count ("\nM0 ") == L.sheetCount () - 1);
      CHECK (code.contains ("\nM30"));
      std::printf ("G-code: %d KB\n", static_cast<int> (code.size () / 1024));
      // Machine dialog
      MachineDialog dialog (w.machine (), &w);
      dialog.show ();
      pump (200);
      dialog.grab ().save ("ui_8_machine.png");
      dialog.close ();
      // A slower machine takes longer
      MachineProfile slow = w.machine ();
      slow.params.feed /= 2;
      const MachineProfile before = w.machine ();
      w.setMachine (slow);
      double slower = 0;
      for (const auto &p : w.cutPlan ()) slower += p.seconds;
      CHECK (slower > seconds);
      w.setMachine (before);
   }

   // ---- kerf and micro-joints: in the plan, the summary, the G-code and on screen
   {
      const MachineProfile keep = w.machine ();
      MachineProfile m = keep;
      m.params.kerf = 0.3;
      m.params.tabs = 2;
      m.params.tabWidth = 0.8;
      m.params.tabMinSize = 40;
      w.setMachine (m);
      int joints = 0, pierces2 = 0;
      for (const auto &p : w.cutPlan ()) { pierces2 += p.pierces; for (const auto &c : p.contours) joints += c.tabs; }
      std::printf ("micro-joints: %d\n", joints);
      CHECK (joints > 0);
      bool listed = false;
      for (auto *l : w.findChildren<QLabel *> ("detail")) listed |= l->text ().contains ("microuniones");
      CHECK (listed);
      CHECK (w.exportGcode ("kerf.nc"));
      QFile g ("kerf.nc");
      CHECK (g.open (QIODevice::ReadOnly));
      const QByteArray code = g.readAll ();
      CHECK (code.contains ("ancho de corte 0.3 mm"));
      CHECK (code.count ("M5 (microunion)") == joints);
      CHECK (code.count ("\nM3\n") == pierces2 + joints); // the beam comes back on after each joint
      w.setCutPathVisible (true);
      pump (150);
      v->fitInView (QRectF (-4, -4, 300, 190), Qt::KeepAspectRatio);
      pump (150);
      v->grab ().save ("ui_14_microjoints.png");
      w.setCutPathVisible (false);
      w.setMachine (keep);
      v->fitAll ();
   }

   // ---- each kind of machine has its own look in the simulation
   {
      const MachineProfile keep = w.machine ();
      const char *names[] = {"fibra", "co2", "plasma", "oxicorte", "agua", "fresadora", "cuchilla"};
      for (int k = 0; k < 7; ++k) {
         const auto &presets = MachineDialog::presets ();
         auto it = std::find_if (presets.begin (), presets.end (), [k] (const MachineProfile &p) { return static_cast<int> (p.kind) == k; });
         CHECK (it != presets.end ());
         if (it == presets.end ()) continue;
         w.setMachine (*it);
         CHECK (w.machine ().name == MachineDialog::nameFor (*it) || !w.machine ().name.isEmpty ());
         w.startSimulation ();
         w.setMachineVisible (true);
         w.setSimulationCamera (2);
         // a moment where the head is cutting
         const auto &plan = w.cutPlan ()[0];
         double at = plan.seconds * 0.4;
         for (const auto &st : plan.steps) { if (st.t0 > plan.seconds * 0.4 && st.kind == CutStep::Cut && st.t1 - st.t0 > 0.5) { at = (st.t0 + st.t1) / 2; break; } }
         w.seekSimulation (at);
         for (int f = 0; f < 14; ++f) v->animateEffects (0.03, true);
         pump (120);
         v->grab ().save (QString ("ui_13_%1.png").arg (names[k]));
         w.stopSimulation ();
      }
      // the dialog with the new fields
      MachineDialog dialog (w.machine (), &w);
      dialog.show ();
      pump (200);
      dialog.grab ().save ("ui_8b_machine_kinds.png");
      dialog.close ();
      w.setMachine (keep);
      w.setSimulationCamera (1);
      v->fitAll ();
   }

   // ---- measure tool
   {
      QWidget *vp = v->viewport ();
      auto click = [&] (QPoint p) {
         QMouseEvent m (QEvent::MouseMove, p, vp->mapToGlobal (p), Qt::NoButton, Qt::NoButton, Qt::NoModifier); QApplication::sendEvent (vp, &m);
         QMouseEvent a (QEvent::MouseButtonPress, p, vp->mapToGlobal (p), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier); QApplication::sendEvent (vp, &a);
         QMouseEvent b (QEvent::MouseButtonRelease, p, vp->mapToGlobal (p), Qt::LeftButton, Qt::NoButton, Qt::NoModifier); QApplication::sendEvent (vp, &b);
      };
      const size_t itemsBefore = L.items ().size ();
      v->fitInView (QRectF (-10, -10, 1020, 620), Qt::KeepAspectRatio);
      pump (100);
      v->setMeasuring (true);
      CHECK (v->measuring ());
      click (viewPoint (v, QPointF (0, 0)) + QPoint (-3, -3));     // sheet corner
      click (viewPoint (v, QPointF (1000, 0)) + QPoint (3, -3));   // the other corner
      pump (100);
      std::printf ("measure: %.3f mm\n", v->measuredDistance ());
      CHECK (std::abs (v->measuredDistance () - 1000.0) < 1e-6);
      w.grab ().save ("ui_15_measure.png");
      // to the corner of a part
      const Box b0 = placedBox (L, 0);
      const int s0 = L.items ()[0].binIndex;
      (void) s0;
      click (viewPoint (v, QPointF (0, 600)) + QPoint (-3, 3));
      click (viewPoint (v, QPointF (500, 300)));
      pump (60);
      CHECK (v->measuredDistance () > 0);
      CHECK (L.items ().size () == itemsBefore); // clicks while measuring do not touch the parts
      (void) b0;
      QKeyEvent esc (QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
      QApplication::sendEvent (v, &esc);
      CHECK (v->measuring () && v->measuredDistance () == 0);
      QApplication::sendEvent (v, &esc);
      CHECK (!v->measuring ());
      v->fitAll ();
   }

   // ---- part names on the sheets
   w.setLabelsVisible (true);
   pump (150);
   v->fitInView (QRectF (-4, -4, 520, 320), Qt::KeepAspectRatio);
   pump (100);
   v->grab ().save ("ui_10_names.png");
   {
      int labels = 0;
      for (QGraphicsItem *g : v->scene ()->items ())
         if (dynamic_cast<QGraphicsSimpleTextItem *> (g) && g->parentItem ()) ++labels;
      std::printf ("labels: %d of %d parts\n", labels, static_cast<int> (L.items ().size ()));
      CHECK (labels > static_cast<int> (L.items ().size ()) * 3 / 4);
   }
   w.setLabelsVisible (false);
   v->fitAll ();

   // ---- DXF export: one polyline per contour, sheets and margins included
   {
      CHECK (w.exportDxf ("test.dxf"));
      nestalis::DxfParser parser;
      CHECK (parser.load ("test.dxf"));
      int polylines = 0, texts = 0, contours = 0;
      for (const auto &e : parser.entities ()) {
         polylines += e->type == "POLYLINE";
         texts += e->type == "TEXT";
      }
      for (const auto &it : L.items ()) contours += 1 + static_cast<int> (L.parts ()[it.partIndex].shape.holes.size ());
      std::printf ("DXF: %d polylines (%d contours + %d sheets and margins), %d texts\n", polylines, contours, polylines - contours, texts);
      CHECK (polylines == contours + 2 * L.sheetCount ());
      CHECK (texts > L.sheetCount ());
   }

   // ---- quote
   {
      CHECK (w.exportQuotePdf ("test.pdf"));
      QFile pdf ("test.pdf");
      CHECK (pdf.open (QIODevice::ReadOnly) && pdf.read (4) == "%PDF" && pdf.size () > 20000);
      QuoteDialog dialog (L, w.cutPlan (), [&] {
         std::vector<std::vector<int>> itemsOf (L.sheetCount ());
         for (size_t i = 0; i < L.items ().size (); ++i) itemsOf[L.items ()[i].binIndex].push_back (static_cast<int> (i));
         return itemsOf;
      }(), w.machine (), w.machine ().params, &w);
      dialog.show ();
      pump (200);
      dialog.grab ().save ("ui_11_quote.png");
      // Typing decimals with a point must not multiply them by 100 (it did: "1.20" became 120 €/kg).
      {
         DecimalSpinBox *price = nullptr;
         for (auto *sp : dialog.findChildren<DecimalSpinBox *> ())
            if (sp->suffix ().contains ("/kg")) price = sp;
         CHECK (price != nullptr);
         auto type = [&] (QWidget *w, const QString &text) {
            w->setFocus ();
            QKeyEvent selectAll (QEvent::KeyPress, Qt::Key_A, Qt::ControlModifier);
            QApplication::sendEvent (w, &selectAll);
            for (QChar c : text) {
               QKeyEvent press (QEvent::KeyPress, 0, Qt::NoModifier, QString (c));
               QApplication::sendEvent (w, &press);
            }
            QKeyEvent enter (QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
            QApplication::sendEvent (w, &enter);
         };
         type (price, "1.35");
         std::printf ("price typed '1.35' -> %.2f EUR/kg\n", price->value ());
         CHECK (std::abs (price->value () - 1.35) < 1e-9);
         type (price, "1,2");
         CHECK (std::abs (price->value () - 1.2) < 1e-9);
         // Panel 380 x 240 mm, 2 mm of steel: about 1 kg; a few euros, not thousands.
         for (const auto &l : dialog.quote ().lines)
            if (l.name == "large_panel") {
               std::printf ("large_panel: %.2f kg, %.2f EUR/pc\n", l.unitKg, l.unitPrice);
               CHECK (l.unitKg > 0.8 && l.unitKg < 1.6 && l.unitPrice < 20);
            }
      }
      const Quote &q = dialog.quote ();
      double sum = 0; int units = 0;
      for (const auto &l : q.lines) { sum += l.total; units += l.quantity; }
      std::printf ("quote: %.2f EUR (material %.2f, cutting %.2f), %d units\n", q.total, q.materialCost, q.machineCost, units);
      CHECK (q.total > 0 && std::abs (sum - q.total) < 0.01);
      CHECK (units == static_cast<int> (L.items ().size ()));
      dialog.close ();
   }

   // ---- undo / redo
   {
      const auto before = L.snapshot ();
      const int undoBefore = w.canUndo ();
      v->removeSelected (); // nothing selected: no change
      CHECK (ManualLayout::same (before, L.snapshot ()));
      w.setManualMode (true);
      pump (50);
      w.manualLayout ().removeItem (0); // simulate an edit coming from the view
      emit v->layoutEdited ();
      pump (50);
      CHECK (w.canUndo ());
      const auto edited = L.snapshot ();
      CHECK (!ManualLayout::same (before, edited));
      w.undo ();
      CHECK (ManualLayout::same (before, L.snapshot ()));
      CHECK (w.canRedo ());
      w.redo ();
      CHECK (ManualLayout::same (edited, L.snapshot ()));
      w.undo ();
      w.setManualMode (false);
      (void) undoBefore;
   }
   auto *qty = qobject_cast<QSpinBox *> (w.findChild<QTableWidget *> ()->cellWidget (0, 1)); // quantity of the first part
   CHECK (qty != nullptr);
   if (qty) qty->setValue (qty->value () + 1);
   CHECK (summary && summary->text ().contains ("Pulsa Anidar para actualizarlo"));
   w.setManualMode (true);
   pump (100);
   w.grab ().save ("ui_4_manual_dark.png");

   // ---- DXF import (a drawing made with a CAD library: arcs, bulges, splines, an ellipse, texts...)
   {
      const int before = w.findChild<QTableWidget *> ()->rowCount ();
      CHECK (w.loadSvgFile ("real.dxf"));
      pump (100);
      const int after = w.findChild<QTableWidget *> ()->rowCount ();
      std::printf ("DXF imported: %d new part types\n", after - before);
      CHECK (after - before == 6);
   }

   // ---- ribbon
   {
      auto *ribbon = w.findChild<Ribbon *> ();
      CHECK (ribbon != nullptr);
      // Tabs by step of the work; every button with its text where the window is wide enough,
      // and the postprocessors a big button where the cutting is.
      CHECK (ribbon->tabCount () == 5);
      int buttons = 0;
      for (int tab = 0; tab < ribbon->tabCount (); ++tab) {
         ribbon->setCurrentTab (tab);
         pump (60);
         int shown = 0, iconOnly = 0;
         for (auto *b : ribbon->findChildren<QToolButton *> ()) {
            if (b->isVisible () && b->objectName () != "ribbonCorner") {
               ++shown;
               iconOnly += b->toolButtonStyle () == Qt::ToolButtonIconOnly;
            }
         }
         std::printf ("ribbon: tab %s, %d buttons, %d without text (window %d px)\n", qPrintable (ribbon->tabText (tab)), shown, iconOnly, w.width ());
         // The chosen tab, written in semibold, has room for all its name (it was cut).
         if (auto *bar = ribbon->findChild<QTabBar *> ()) {
            QFont bold = bar->font ();
            bold.setWeight (QFont::DemiBold);
            const int need = QFontMetrics (bold).horizontalAdvance (bar->tabText (tab)) + 30; // the 13 px padding and 2 px margin at each side
            if (bar->tabRect (tab).width () < need) {
               std::printf ("ribbon: the tab %s is %d px wide, its name needs %d\n", qPrintable (bar->tabText (tab)), bar->tabRect (tab).width (), need);
               CHECK (false);
            }
         }
         CHECK (shown >= 2 && iconOnly == 0);
         buttons += shown;
         if (ribbon->tabText (tab) == I18n::text ("Cut")) {
            bool post = false;
            for (auto *b : ribbon->findChildren<QToolButton *> ("ribbonLarge")) {
               post |= b->isVisible () && b->defaultAction () && b->defaultAction ()->iconText () == I18n::text ("Postprocessors");
            }
            CHECK (post);
            w.grab (QRect (0, 0, w.width (), 160)).save ("ui_12_ribbon_cut.png");
         }
      }
      ribbon->setCurrentTab (0);
      pump (60);
      std::printf ("ribbon: %d buttons in all\n", buttons);
      CHECK (buttons >= 40);
      w.setTheme (Theme::Mode::Light);
      pump (100);
      w.grab ().save ("ui_12_ribbon_light.png");
      w.setTheme (Theme::Mode::Dark);
      pump (100);
      w.grab ().save ("ui_12_ribbon_dark.png");
      w.resize (1100, 700);
      pump (150);
      w.grab ().save ("ui_12_ribbon_narrow.png");
      w.resize (1440, 900);
      pump (100);
   }

   // ---- remnant line: shown, in the plan, in the G-code and in the DXF
   {
      w.setManualMode (false);
      w.setRemnantCut (true);
      pump (100);
      const auto &plans = w.cutPlan ();
      CHECK (!plans.empty () && !plans.back ().contours.empty () && plans.back ().contours.back ().item == -1);
      bool listed = false;
      for (auto *l : w.findChildren<QLabel *> ("detail")) listed |= l->text ().contains ("Línea de retal en");
      CHECK (listed);
      CHECK (w.exportGcode ("remnant.nc"));
      QFile g ("remnant.nc");
      CHECK (g.open (QIODevice::ReadOnly) && g.readAll ().contains ("(linea de retal)"));
      CHECK (w.exportDxf ("remnant.dxf"));
      QFile d ("remnant.dxf");
      CHECK (d.open (QIODevice::ReadOnly) && d.readAll ().contains ("REMNANT"));
      const int last = L.sheetCount () - 1;
      const QPointF o = v->mapToScene (0, 0);
      (void) o;
      v->fitInView (QRectF ((last % 2) * 1060.0 - 10, (last / 2) * 696.0 - 30, 1030, 650), Qt::KeepAspectRatio);
      pump (150);
      w.grab ().save ("ui_17_remnant.png");
      v->fitAll ();
   }

   // ---- work sheet PDF
   {
      CHECK (w.exportWorkSheet ("shop.pdf"));
      QFileInfo info ("shop.pdf");
      std::printf ("shop sheet: %lld KB\n", static_cast<long long> (info.size () / 1024));
      CHECK (info.exists () && info.size () > 20000);
   }

   // ---- project: save, change, new, open again
   {
      const auto before = L.snapshot ();
      const int rows = w.findChild<QTableWidget *> ()->rowCount ();
      CHECK (w.saveProject ("project.nestalis"));
      CHECK (!w.isModified ());
      CHECK (w.windowTitle ().startsWith ("project.nestalis"));
      w.setRemnantCut (false);
      CHECK (w.isModified ());
      CHECK (w.windowTitle ().contains ("•"));
      CHECK (w.newProject (true));
      CHECK (L.items ().empty () && w.findChild<QTableWidget *> ()->rowCount () == 0);
      CHECK (!w.isModified ());
      CHECK (w.loadSvgFile ("project.nestalis")); // the open dialog goes through here too
      pump (150);
      CHECK (ManualLayout::same (before, L.snapshot ()));
      CHECK (L.items ().size () == before.items.size ());
      CHECK (w.findChild<QTableWidget *> ()->rowCount () == rows);
      CHECK (w.remnantCut ());
      CHECK (!w.isModified ());
      CHECK (w.projectPath ().endsWith ("project.nestalis"));
      std::printf ("project: %d parts placed, %d types\n", static_cast<int> (L.items ().size ()), rows);
      w.grab ().save ("ui_20_project.png");
   }

   // ---- fill a sheet with copies of a part
   {
      auto *table = w.findChild<QTableWidget *> ();
      int small = -1;
      for (int r = 0; r < table->rowCount (); ++r)
         if (table->item (r, 0)->text () == "washer" || table->item (r, 0)->text ().startsWith ("washer")) { small = r; break; }
      if (small < 0) small = table->rowCount () - 1;
      table->selectRow (small);
      const size_t before = L.items ().size ();
      const int last = L.sheetCount () - 1;
      const int added = w.fillSheet (small, last);
      pump (150);
      std::printf ("fill: %d copies of %s on sheet %d\n", added, qPrintable (table->item (small, 0)->text ()), last + 1);
      CHECK (added > 0);
      CHECK (L.items ().size () == before + size_t (added));
      CHECK (v->conflictCount () == 0);
      CHECK (w.manualMode ());
      for (size_t i = before; i < L.items ().size (); ++i) CHECK (L.items ()[i].binIndex == last);
      bool noted = false;
      for (auto *l : w.findChildren<QLabel *> ("detail")) noted |= l->text ().contains ("de más sobre la lista");
      CHECK (noted);
      v->fitInView (QRectF ((last % 2) * 1060.0 - 10, (last / 2) * 696.0 - 30, 1030, 650), Qt::KeepAspectRatio);
      pump (150);
      w.grab ().save ("ui_18_fill.png");
      w.undo ();
      pump (100);
      CHECK (L.items ().size () == before);
      v->fitAll ();
   }

   // ---- command palette
   {
      CommandPalette pal (w.menuBar (), &w);
      pal.setFilter ("gpr");
      std::printf ("palette 'gpr': %s\n", qPrintable (pal.shownCommands ().value (0)));
      CHECK (pal.shownCommands ().value (0) == "Guardar proyecto");
      pal.setFilter ("linea");
      CHECK (pal.shownCommands ().value (0) == "Línea de retal");
      pal.setFilter ("simular");
      CHECK (pal.shownCommands ().value (0) == "Simular el corte");
      pal.setFilter ("xyzzyq");
      CHECK (pal.shownCommands ().isEmpty ());
      pal.setFilter ("");
      std::printf ("palette: %d functions\n", static_cast<int> (pal.shownCommands ().size ()));
      CHECK (pal.shownCommands ().size () >= 30);
      pal.show ();
      pal.setFilter ("ret");
      pump (150);
      pal.grab ().save ("ui_19_palette.png");
      w.grab ().save ("ui_19b_palette_window.png");
      pal.setFilter ("medir");
      CHECK (pal.runRow (0));
      pump (100);
      CHECK (v->measuring ());
      v->setMeasuring (false);
   }

   // ---- text to parts
   {
      TextPartsDialog dlg (&w);
      dlg.setText ("ANA 8");
      dlg.setHeight (100);
      dlg.show ();
      pump (150);
      const auto parts = dlg.parts ();
      std::printf ("text: %d different parts\n", static_cast<int> (parts.size ()));
      auto find = [&] (const char *name) { for (const auto &p : parts) if (p.id == name) return &p; return static_cast<const Part *> (nullptr); };
      const Part *a = find ("letra A"), *n = find ("letra N"), *eight = find ("letra 8");
      CHECK (a && n && eight && parts.size () == 3);
      if (a && eight) {
         CHECK (a->copies == 2 && a->shape.holes.size () == 1);
         CHECK (eight->shape.holes.size () == 2);
         const Box b = Geometry::boundingBox (a->shape.outer);
         std::printf ("height of the A: %.2f mm\n", (b.max_y - b.min_y) * Config::invSCALE ());
         CHECK (std::abs ((b.max_y - b.min_y) * Config::invSCALE () - 100.0) < 2.0);
      }
      dlg.grab ().save ("ui_21_text.png");
      dlg.setPlate (true);
      pump (100);
      CHECK (dlg.parts ().size () == 1 && dlg.parts ()[0].shape.holes.size () == 4);
      dlg.grab ().save ("ui_21b_text_plate.png");
      dlg.setPlate (false);
      dlg.setText ("LOGO");
      pump (50);
      const int rows = w.findChild<QTableWidget *> ()->rowCount ();
      w.addParts (dlg.parts (), dlg.sourceName ());
      pump (100);
      CHECK (w.findChild<QTableWidget *> ()->rowCount () == rows + 3); // L, O (x2) and G
      dlg.close ();
   }

   // ---- image to parts
   {
      QImage img (400, 200, QImage::Format_RGB32);
      img.fill (Qt::white);
      {
         QPainter p (&img);
         p.setRenderHint (QPainter::Antialiasing);
         p.setPen (Qt::NoPen);
         p.setBrush (Qt::black);
         QPainterPath ring;
         ring.setFillRule (Qt::OddEvenFill);
         ring.addEllipse (QPointF (100, 100), 80, 80);
         ring.addEllipse (QPointF (100, 100), 40, 40);
         p.drawPath (ring);
         p.drawRect (QRectF (220, 40, 150, 120));
         p.drawEllipse (QPointF (390, 10), 1.5, 1.5); // a speck
      }
      ImagePartsDialog dlg (&w);
      dlg.setImage (img, "logo");
      dlg.setWidth (200);
      dlg.show ();
      pump (150);
      const auto parts = dlg.parts ();
      std::printf ("image: %d parts\n", static_cast<int> (parts.size ()));
      CHECK (parts.size () == 2);
      if (parts.size () == 2) {
         const Part &ring = parts[0].shape.holes.empty () ? parts[1] : parts[0];
         const Box b = Geometry::boundingBox (ring.shape.outer);
         std::printf ("ring: %.2f mm, %d hole(s), %d vertices\n", (b.max_x - b.min_x) * Config::invSCALE (), static_cast<int> (ring.shape.holes.size ()),
                      static_cast<int> (ring.shape.outer.size ()));
         CHECK (ring.shape.holes.size () == 1);
         CHECK (std::abs ((b.max_x - b.min_x) * Config::invSCALE () - 80.0) < 1.5);
      }
      dlg.grab ().save ("ui_22_image.png");
      dlg.close ();
   }

   // ---- time chart, engraving and labels
   {
      auto *chart = w.findChild<TimeChart *> ();
      CHECK (chart != nullptr);
      if (chart) {
         double total = 0, plan = 0;
         for (const auto &s : chart->splits ()) total += s.total ();
         for (const auto &p : w.cutPlan ()) plan += p.seconds;
         CHECK (chart->splits ().size () == w.cutPlan ().size ());
         CHECK (std::abs (total - plan) < 1e-6);
         chart->grab ().save ("ui_23_times.png");
      }
      w.setMarkNumbers (true);
      pump (100);
      int strokes = 0;
      for (const auto &p : w.cutPlan ()) strokes += static_cast<int> (p.marks.size ());
      std::printf ("engraving: %d strokes\n", strokes);
      CHECK (strokes > 100);
      CHECK (w.exportGcode ("engraving.nc"));
      QFile g ("engraving.nc");
      CHECK (g.open (QIODevice::ReadOnly) && g.readAll ().contains ("(Grabado:"));
      if (chart) {
         double mark = 0;
         for (const auto &s : chart->splits ()) mark += s.mark;
         CHECK (mark > 0);
         chart->grab ().save ("ui_23b_times_engraving.png");
      }
      // In the simulation: the head while engraving.
      w.startSimulation ();
      const auto &plan = w.cutPlan ()[0];
      double at = 0;
      for (const auto &st : plan.steps) if (st.kind == CutStep::Mark) at = st.t1; // engraving just finished
      w.seekSimulation (at);
      v->fitInView (QRectF (-5, -25, 520, 330), Qt::KeepAspectRatio);
      pump (150);
      v->grab ().save ("ui_24_engraving.png");
      w.stopSimulation ();
      w.setCutPathVisible (true);
      pump (100);
      v->fitInView (QRectF (-5, -5, 360, 230), Qt::KeepAspectRatio);
      pump (100);
      v->grab ().save ("ui_24b_engraving_path.png");
      w.setCutPathVisible (false);
      CHECK (w.exportWorkSheet ("shop_engraving.pdf"));
      CHECK (w.exportLabels ("labels.pdf", true));
      CHECK (w.exportLabels ("labels_by_kind.pdf", false));
      w.setMarkNumbers (false);
      v->fitAll ();
   }

   // ---- parametric parts library
   {
      PartLibraryDialog dlg (&w);
      dlg.show ();
      int shapes = 0;
      for (const auto &shape : PartLibrary::shapes ()) {
         CHECK (dlg.selectShape (shape.id));
         pump (20);
         const Part p = dlg.part ();
         const bool ok = dlg.problem ().isEmpty () && !p.shape.IsPolygonEmpty ();
         if (!ok) std::printf ("  shape %s: %s\n", shape.id, qPrintable (dlg.problem ()));
         CHECK (ok);
         shapes += ok;
      }
      std::printf ("library: %d valid shapes\n", shapes);
      // A washer: area of the ring.
      dlg.selectShape ("washer");
      dlg.setValue ("D", 60);
      dlg.setValue ("d", 25);
      const double washer = static_cast<double> (Geometry::area (dlg.part ().shape)) * Config::invSCALE () * Config::invSCALE ();
      std::printf ("washer: %.1f mm² (in theory %.1f)\n", washer, 3.14159265 / 4 * (3600 - 625));
      CHECK (std::abs (washer - 3.14159265 / 4 * (3600 - 625)) < 0.005 * washer);
      dlg.setValue ("d", 70); // larger than the outside
      CHECK (!dlg.problem ().isEmpty () && dlg.part ().shape.IsPolygonEmpty ());
      dlg.setValue ("d", 25);
      // A flange: centre hole plus its bolt holes.
      dlg.selectShape ("flange");
      dlg.setValue ("D", 160); dlg.setValue ("d", 80); dlg.setValue ("k", 125); dlg.setValue ("n", 6); dlg.setValue ("b", 13);
      pump (50);
      CHECK (dlg.part ().shape.holes.size () == 7);
      dlg.grab ().save ("ui_25_library_flange.png");
      // A gear: outside diameter m (z + 2).
      dlg.selectShape ("gear");
      dlg.setValue ("z", 24); dlg.setValue ("m", 4); dlg.setValue ("d", 20);
      pump (50);
      const Box g = Geometry::boundingBox (dlg.part ().shape.outer);
      std::printf ("gear: %.2f mm\n", (g.max_x - g.min_x) * Config::invSCALE ());
      CHECK (std::abs ((g.max_x - g.min_x) * Config::invSCALE () - 104.0) < 1.0);
      CHECK (dlg.part ().shape.holes.size () == 1);
      dlg.grab ().save ("ui_25b_library_gear.png");
      const int rows = w.findChild<QTableWidget *> ()->rowCount ();
      w.addParts ({dlg.part ()}, "library");
      pump (50);
      CHECK (w.findChild<QTableWidget *> ()->rowCount () == rows + 1);
      dlg.close ();
   }

   // ---- cutting order
   {
      w.setCutOrder (0);
      pump (50);
      double nearest = 0;
      for (const auto &p : w.cutPlan ()) nearest += p.rapidLength;
      w.setCutOrder (2);
      pump (50);
      double spread = 0;
      for (const auto &p : w.cutPlan ()) spread += p.rapidLength;
      std::printf ("travel: shortest %.1f m, spread heat %.1f m\n", nearest / 1000, spread / 1000);
      CHECK (spread > 1.5 * nearest && spread < 4.0 * nearest);
      w.setCutPathVisible (true);
      v->showSheet (0);
      pump (100);
      v->grab ().save ("ui_26_order_heat.png");
      w.setCutOrder (1);
      pump (50);
      const auto &c = w.cutPlan ()[0].contours;
      CHECK (c.size () > 10 && c.front ().path[1].x < c.back ().path[1].x);
      v->grab ().save ("ui_26b_order_columns.png");
      w.setCutPathVisible (false);
      w.setCutOrder (0);
      v->fitAll ();
   }

   // ---- autosave and recovery
   {
      MainWindow::discardRecovery ();
      const auto before = L.snapshot ();
      w.setRemnantCut (!w.remnantCut ()); // a change
      CHECK (w.isModified ());
      w.autosave ();
      CHECK (QFileInfo::exists (MainWindow::recoveryPath ()));
      const QString name = w.projectPath ();
      CHECK (w.recover ());
      pump (100);
      CHECK (ManualLayout::same (before, L.snapshot ()));
      CHECK (w.isModified ());
      CHECK (w.projectPath () == name);
      CHECK (w.windowTitle ().contains ("•"));
      CHECK (w.saveProject ("project.nestalis"));
      CHECK (!QFileInfo::exists (MainWindow::recoveryPath ()));
      std::printf ("recovery: correct\n");
   }

   // ---- parts list as CSV
   {
      CHECK (w.exportCsv ("parts.csv"));
      QFile f ("parts.csv");
      CHECK (f.open (QIODevice::ReadOnly));
      const QByteArray data = f.readAll ();
      CHECK (data.startsWith ("\xEF\xBB\xBF"));
      const QString text = QString::fromUtf8 (data.mid (3));
      const QStringList lines = text.split ("\r\n", Qt::SkipEmptyParts);
      std::printf ("CSV: %d lines, header: %s\n", static_cast<int> (lines.size ()), qPrintable (lines.value (0).left (60)));
      CHECK (lines.value (0).startsWith (QString::fromUtf8 ("Nº;Pieza;Pedidas;Colocadas")));
      CHECK (text.contains ("large_panel"));
      CHECK (text.contains (";Total;"));
   }

   // ---- compare machines
   {
      const auto results = w.compareMachines ();
      int current = 0;
      for (const auto &r : results) current += r.current;
      std::printf ("compare: %d machines\n", static_cast<int> (results.size ()));
      CHECK (results.size () >= 13 && current == 1);
      for (const auto &r : results) CHECK (r.seconds > 0 && r.cost > 0);
      MachineCompareDialog dlg (results, &w);
      dlg.show ();
      pump (150);
      CHECK (dlg.table ()->rowCount () == static_cast<int> (results.size ()));
      dlg.grab ().save ("ui_27_compare.png");
      dlg.close ();
   }

   // ---- heat map in the simulation
   {
      double peaks[2] = {0, 0};
      int k = 0;
      for (int order : {0, 2}) {
         w.setCutOrder (order);
         pump (50);
         w.startSimulation ();
         v->setHeatVisible (true);
         w.seekSimulation (w.cutPlan ()[0].seconds * 0.5);
         pump (100);
         peaks[k++] = v->heatPeak ();
         if (order == 2) {
            v->showSheet (0);
            pump (100);
            v->grab ().save ("ui_28_heat.png");
         }
         w.stopSimulation ();
      }
      std::printf ("most heat halfway through sheet 1: shortest %.0f, spread %.0f\n", peaks[0], peaks[1]);
      CHECK (peaks[0] > 0 && peaks[1] > 0);
      v->setHeatVisible (false);
      w.setCutOrder (0);
      v->fitAll ();
   }

   // ---- dimensions of the selected part
   {
      w.setManualMode (true);
      pump (50);
      int flange = -1;
      for (size_t i = 0; i < L.items ().size (); ++i) {
         const Part &p = L.parts ()[static_cast<size_t> (L.items ()[i].partIndex)];
         if (p.shape.holes.size () >= 3) { flange = static_cast<int> (i); break; }
      }
      CHECK (flange >= 0);
      v->selectItem (flange);
      pump (100);
      const QStringList dims = v->dimensionTexts ();
      std::printf ("dimensions: %s\n", qPrintable (dims.join (" | ")));
      CHECK (dims.size () >= 3);
      const Box b = placedBox (L, flange);
      const QLocale loc;
      CHECK (dims.contains (loc.toString ((b.max_x - b.min_x) * Config::invSCALE (), 'f', 1)));
      CHECK (std::any_of (dims.begin (), dims.end (), [] (const QString &t) { return t.startsWith ("X "); }));
      CHECK (dims.contains (QString::fromUtf8 ("Ø18,0")) && dims.filter (QString::fromUtf8 ("Ø")).size () == 1); // round holes only
      const int s = L.items ()[static_cast<size_t> (flange)].binIndex;
      (void) s;
      v->fitInView (QRectF (placedBox (L, flange).min_x * Config::invSCALE () - 60, placedBox (L, flange).min_y * Config::invSCALE () - 60, 
                            (b.max_x - b.min_x) * Config::invSCALE () + 160, (b.max_y - b.min_y) * Config::invSCALE () + 160), Qt::KeepAspectRatio);
      pump (100);
      v->grab ().save ("ui_29_dimensions.png");
      v->selectItem (-1);
      CHECK (v->dimensionTexts ().isEmpty ());
      v->fitAll ();
   }

   // ---- common-line cutting: rectangles one kerf apart
   {
      const MachineProfile keep = w.machine ();
      w.setCommonLine (true);
      pump (50);
      double shared = 0;
      for (const auto &p : w.cutPlan ()) shared += p.sharedLength;
      CHECK (shared == 0.0); // 2 mm apart: nothing in common
      bool warned = false;
      for (auto *l : w.findChildren<QLabel *> ("detail")) warned |= l->text ().contains ("ningún borde compartido");
      CHECK (warned);
      w.setCommonLine (false);
      CHECK (w.saveProject ("project.nestalis"));
      CHECK (w.newProject (true));
      std::vector<double> values {100, 50, 0};
      Part rect = PartLibrary::make (PartLibrary::shapes ()[0], values, "rect_100x50", 1);
      CHECK (!rect.shape.IsPolygonEmpty ());
      w.addParts ({rect}, "library");
      MachineProfile m = keep;
      m.params.kerf = 0.2;
      m.params.tabs = 0;
      w.setMachine (m);
      w.setSpacing (0.2);
      for (auto *combo : w.findChildren<QComboBox *> ())
         if (combo->count () == 4 && combo->itemText (3).contains ("45")) combo->setCurrentIndex (2); // 0, 90, 180, 270
      w.setManualMode (true);
      pump (50);
      const int added = w.fillSheet (0, 0);
      pump (100);
      double apart = 0, apartTime = 0;
      for (const auto &p : w.cutPlan ()) { apart += p.cutLength; apartTime += p.seconds; }
      w.setCommonLine (true);
      pump (100);
      double together = 0, togetherTime = 0;
      shared = 0;
      for (const auto &p : w.cutPlan ()) { together += p.cutLength; togetherTime += p.seconds; shared += p.sharedLength; }
      std::printf ("common line: %d rectangles, cut %.1f m -> %.1f m (%.1f m shared), time %.0f s -> %.0f s\n", added, apart / 1000, together / 1000,
                   shared / 1000, apartTime, togetherTime);
      CHECK (added >= 80);
      CHECK (shared > 0.3 * apart / 2);
      CHECK (std::abs ((apart - together) - shared) < 1.0);
      CHECK (togetherTime < apartTime);
      CHECK (w.exportGcode ("common.nc"));
      QFile g ("common.nc");
      CHECK (g.open (QIODevice::ReadOnly) && g.readAll ().contains ("M5 (linea comun)"));
      w.setCutPathVisible (true);
      v->fitInView (QRectF (-5, -5, 330, 220), Qt::KeepAspectRatio);
      pump (100);
      v->grab ().save ("ui_30_common_line.png");
      w.setCutPathVisible (false);
      w.setCommonLine (false);
      w.setSpacing (2.0);
      w.setMachine (keep);
      CHECK (w.newProject (true)); // drop the rectangles without asking
      CHECK (w.openProject ("project.nestalis"));
      pump (100);
   }

   // ---- simulation speed: slow motion, real time, remembered
   {
      w.startSimulation ();
      pump (50);
      w.setSimulationSpeed (1.0);
      pump (20);
      QToolButton *speedButton = w.findChild<QToolButton *> ("simSpeed");
      CHECK (speedButton != nullptr);
      CHECK (std::abs (w.simulationSpeed () - 1.0) < 1e-12);
      if (speedButton) CHECK (speedButton->text ().startsWith ("Tiempo real"));
      w.setSimulationSpeed (0.25);
      CHECK (std::abs (w.simulationSpeed () - 0.25) < 1e-12);
      if (speedButton) std::printf ("speed: %s\n", qPrintable (speedButton->text ()));
      if (speedButton) CHECK (speedButton->text ().contains ("lento"));
      w.setSimulationSpeed (0.01);
      CHECK (std::abs (w.simulationSpeed () - 0.1) < 1e-12); // the slowest
      // A preset from the menu is remembered for the next simulation.
      QMenu *speeds = nullptr;
      for (auto *m : w.findChildren<QMenu *> ()) if (m->title ().contains ("Velocidad de la simulación")) speeds = m;
      CHECK (speeds != nullptr);
      if (speeds) {
         for (QAction *a : speeds->actions ()) if (a->text ().startsWith (QString::fromUtf8 ("×0,5"))) a->trigger ();
         CHECK (std::abs (w.simulationSpeed () - 0.5) < 1e-12);
         w.stopSimulation ();
         w.startSimulation ();
         CHECK (std::abs (w.simulationSpeed () - 0.5) < 1e-12);
         w.setSimulationSpeed (1.0);
         w.seekSimulation (w.cutPlan ()[0].seconds * 0.3);
         pump (100);
         w.grab ().save ("ui_31_real_time.png");
         for (QAction *a : speeds->actions ()) if (a->text ().startsWith ("Todo el trabajo")) a->trigger ();
         CHECK (QSettings ().value ("simulacion/velocidad").toString () == "auto");
      }
      // The heat button of the bar is the heat-map action.
      QToolButton *heat = nullptr;
      for (auto *b : w.findChildren<QToolButton *> ()) if (b->toolTip ().startsWith ("Mapa de calor")) heat = b;
      CHECK (heat != nullptr);
      if (heat) {
         const bool before = v->heatVisible ();
         heat->click ();
         pump (20);
         CHECK (v->heatVisible () != before);
         heat->click ();
         CHECK (v->heatVisible () == before);
      }
      w.stopSimulation ();
   }

   // ---- sheet changes in the time and the finish time
   {
      const MachineProfile keep = w.machine ();
      const double before = w.jobSeconds ();
      MachineProfile m = keep;
      m.params.sheetChange = 120.0;
      w.setMachine (m);
      pump (50);
      int loaded = 0;
      for (const auto &p : w.cutPlan ()) loaded += p.pierces > 0;
      std::printf ("sheet change: %.0f s -> %.0f s (%d sheets)\n", before, w.jobSeconds (), loaded);
      CHECK (std::abs (w.jobSeconds () - before - 120.0 * loaded) < 1e-6);
      bool listed = false, finish = false;
      for (auto *l : w.findChildren<QLabel *> ("detail")) listed |= l->text ().contains ("cambios de chapa");
      // The finish time, a figure of the bar under the view.
      for (auto *l : w.findChildren<QLabel *> ("kpiValue")) finish |= QRegularExpression ("\\d\\d:\\d\\d").match (l->text ()).hasMatch () && l->isVisible ();
      CHECK (listed && finish);
      const Quote q = Quoting::compute (L, w.cutPlan (), [&] {
         std::vector<std::vector<int>> items;
         w.planFor (m.params, &items);
         return items;
      }(), m.params, Quoting::loadSettings ());
      CHECK (std::abs (q.machineSeconds - w.jobSeconds ()) < 1.0);
      w.setMachine (keep);
   }

   // ---- menus rearranged, nothing lost
   {
      QStringList titles;
      for (QAction *a : w.menuBar ()->actions ()) titles << a->text ().remove ('&');
      std::printf ("menus: %s\n", qPrintable (titles.join (" · ")));
      CHECK (titles == QStringList ({"Archivo", "Editar", "Piezas", "Colocación", "Ver", "Corte", "Ayuda"}));
      QStringList all;
      std::function<void (QMenu *)> walk = [&] (QMenu *m) {
         for (QAction *a : m->actions ()) {
            if (a->menu ()) walk (a->menu ());
            else if (!a->isSeparator ()) all << a->text ().remove ('&');
         }
      };
      for (QAction *a : w.menuBar ()->actions ()) if (a->menu ()) walk (a->menu ());
      const char *expected[] = {"Nuevo proyecto", "Abrir proyecto o piezas…", "Guardar proyecto", "Guardar proyecto como…", "Exportar resultado (SVG)…",
                                "Exportar resultado (DXF)…", "Exportar programa de corte (G-code)…", "Guardar lista de piezas (SVG)…", "Presupuesto (PDF)…",
                                "Hoja de taller (PDF)…", "Etiquetas con código de barras (PDF)…", "Lista de piezas y costes (CSV, Excel)…", "Salir",
                                "Deshacer", "Rehacer", "Dibujar pieza nueva…", "Biblioteca de piezas…", "Texto a piezas…", "Imagen a pieza…",
                                "Editar pieza seleccionada…", "Quitar pieza seleccionada", "Vaciar lista",
                                "Anidar automáticamente", "Rellenar chapa con la pieza seleccionada", "Modo automático", "Modo manual (mecanizado)",
                                "Ajustar a la ventana", "Nombres de las piezas", "Cotas de la pieza seleccionada", "Mostrar ruta de corte", "Medir",
                                "Tema oscuro", "Tema claro", "Simular el corte", "Mapa de calor en la simulación", "Máquina de corte…", "Comparar máquinas…",
                                "Línea de retal", "Grabar el número de cada pieza", "Corte en línea común", "Buscar función…", "Atajos de teclado",
                                "Acerca de Nestalis"};
      int missing = 0;
      for (const char *e : expected) {
         if (!all.contains (QString::fromUtf8 (e))) { std::printf ("  missing from the menus: %s\n", e); ++missing; }
      }
      CHECK (missing == 0);
      CommandPalette pal (w.menuBar (), &w);
      pal.setFilter ("");
      std::printf ("palette: %d functions; menus: %d entries\n", static_cast<int> (pal.shownCommands ().size ()), static_cast<int> (all.size ()));
      CHECK (pal.shownCommands ().size () >= 50);
      CHECK (pal.shownCommands ().removeDuplicates () == 0);
      pal.setFilter ("tiempo real");
      CHECK (pal.shownCommands ().value (0).contains ("tiempo real"));
      const QString keys = w.shortcutsText ();
      CHECK (keys.contains ("Ctrl+K") && keys.contains ("Tiempo real") && keys.contains ("F1"));
      QDialog *shown = nullptr;
      QTimer::singleShot (300, [&] {
         for (QWidget *top : QApplication::topLevelWidgets ())
            if (auto *d = qobject_cast<QDialog *> (top); d && d->isVisible () && d->windowTitle () == "Atajos de teclado") shown = d;
         if (shown) { shown->grab ().save ("ui_32_shortcuts.png"); shown->reject (); }
      });
      w.showShortcuts ();
      CHECK (shown != nullptr);
   }

   // ---- cutting options in the Corte block, in step with the actions
   {
      QToolButton *remnant = nullptr; // the chip of the option in the Corte block
      for (auto *t : w.findChildren<QToolButton *> ("chip")) if (t->text () == QString::fromUtf8 ("Línea de retal")) remnant = t;
      CHECK (remnant != nullptr);
      if (remnant) {
         const bool before = w.remnantCut ();
         remnant->click ();
         pump (50);
         CHECK (w.remnantCut () != before);
         w.setRemnantCut (before);
         CHECK (remnant->isChecked () == before);
      }
      if (remnant) {
         for (auto *area : w.findChildren<QScrollArea *> ())
            if (area->widget () && area->widget ()->isAncestorOf (remnant)) area->ensureWidgetVisible (remnant, 0, 260);
      }
      pump (100);
      w.grab ().save ("ui_33_reorganised.png");
   }

   realMachine (w);
   viewerAndLog (w);
   workshop (w);
   examplesAndDnc (w);
   stockAndGrain (w);
   libraryMore (w);

   // ---- standard sheet formats
   {
      QComboBox *formats = nullptr;
      for (auto *c : w.findChildren<QComboBox *> ()) if (c->count () > 5 && c->itemText (0) == "Personalizado") formats = c;
      CHECK (formats != nullptr);
      if (formats) {
         QDoubleSpinBox *width = nullptr, *height = nullptr;
         for (auto *sp : w.findChildren<QDoubleSpinBox *> ()) {
            if (std::abs (sp->value () - 1000) < 1e-9 && !width) width = sp;
            else if (std::abs (sp->value () - 600) < 1e-9 && !height) height = sp;
         }
         CHECK (width && height);
         CHECK (formats->currentIndex () > 0); // 1000 x 600 is a listed format
         const int big = formats->findText ("Chapa 3000 × 1500 (grande)");
         CHECK (big > 0);
         formats->setCurrentIndex (big);
         emit formats->activated (big);
         pump (100);
         if (width && height) {
            CHECK (std::abs (width->value () - 3000) < 1e-9 && std::abs (height->value () - 1500) < 1e-9);
            width->setValue (2440);
            height->setValue (1220);
            pump (50);
            CHECK (formats->currentText ().startsWith ("Tablero 2440"));
            width->setValue (1234);
            pump (50);
            CHECK (formats->currentIndex () == 0);
            w.grab ().save ("ui_16_formats.png");
            width->setValue (1000);
            height->setValue (600);
         }
      }
   }

   screens (w);
   skeletonAndRotations (w);
   partDetails (w);
   drawPro (w);
   partCheckAndLeads (w);
   headShieldGui (w);
   bendLines (w);
   sheetFormats (w);
   fillers (w);
   urgentParts (w);
   sheetZones (w);
   part3D (w);
   bentPart (w);
   pressBrake (w);
   bentExamples (w);
   production (w);
   community (w);
   editorTools (w);
   anyMachine (w);
   manualReader (w);
   cutTables (w);
   helpManual (w);
   helpEverywhere (w);
   unnest (w);
   std::printf (fails ? "RESULT: %d FAILED\n" : "RESULT: all correct\n", fails);
   return fails ? 1 : 0;
}
