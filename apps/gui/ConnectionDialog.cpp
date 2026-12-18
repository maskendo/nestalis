#include "ConnectionDialog.hpp"
#include "FileDialogs.hpp"
#include "HelpDialog.hpp"
#include "I18n.hpp"
#include "nestalis/ProgramReader.hpp"
#include "MachineLink.hpp"
#include "Theme.hpp"

#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFontDatabase>
#include <QFormLayout>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QScrollBar>
#include <QSettings>
#include <QSpinBox>
#include <QStackedWidget>
#include <QStandardItemModel>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>

namespace
{
QString T (const char *text)
{
   return I18n::text (text); // in the language of the interface
}

QString minutes (double seconds)
{
   const long s = std::lround (std::max (0.0, seconds));
   if (s < 60) {
      return T ("%1 s").arg (s);
   }
   if (s < 3600) {
      return T ("%1 min").arg (std::lround (s / 60.0));
   }
   return T ("%1 h %2 min").arg (s / 3600).arg ((s / 60) % 60);
}

QString stateName (const QString &grbl)
{
   return GrblLink::stateText (grbl);
}
} // namespace

ConnectionDialog::ConnectionDialog (GrblLink *link, Hooks hooks, QWidget *parent) : QDialog (parent), link_ (link), hooks_ (std::move (hooks))
{
   setWindowTitle (T ("Connection with the machine"));
   auto *v = new QVBoxLayout (this);
   auto *intro = new QLabel (T ("Sends the job to the real machine. With a folder, the machine loads the programs you "
                                "leave in it (network or USB stick). Over USB or network, for GRBL controls, Nestalis "
                                "sends the program line by line and shows in the view where the machine is. Over a "
                                "DNC serial cable, for older industrial controls (Fanuc, Siemens, plasmas), the whole "
                                "program is sent. The virtual machine lets you test everything without hardware."));
   intro->setWordWrap (true);
   intro->setObjectName (QStringLiteral ("muted"));
   v->addWidget (intro);

   auto *top = new QHBoxLayout;
   mode_ = new QComboBox;
   mode_->addItem (Theme::icon (QStringLiteral ("open")), T ("Machine folder (network or USB)"));
   mode_->addItem (Theme::icon (QStringLiteral ("machine")), T ("Serial port / USB (GRBL)"));
   mode_->addItem (Theme::icon (QStringLiteral ("route")), T ("TCP network (GRBL over WiFi or Ethernet)"));
   mode_->addItem (Theme::icon (QStringLiteral ("play")), T ("Virtual machine (test GRBL)"));
   mode_->addItem (Theme::icon (QStringLiteral ("plug")), T ("DNC serial cable (industrial controls)"));
   top->addWidget (new QLabel (T ("Connection")));
   top->addWidget (mode_, 1);
   v->addLayout (top);
   if (FileDialogs::inBrowser ()) {
      // A web page cannot reach the machine (its folder, a cable, the network): only the virtual
      // machine, to see how it would go. Send downloads the programs.
      if (auto *model = qobject_cast<QStandardItemModel *> (mode_->model ())) {
         for (int i : {0, 1, 2, 4}) {
            model->item (i)->setEnabled (false);
         }
      }
      auto *note = new QLabel (T ("In a web browser Nestalis cannot reach the machine: try the program on the virtual machine. "
                                  "Send (on the ribbon) downloads the programs, to take them to the machine."));
      note->setWordWrap (true);
      note->setObjectName (QStringLiteral ("hint"));
      v->addWidget (note);
   }

   pages_ = new QStackedWidget;
   {
      auto *page = new QWidget;
      auto *h = new QHBoxLayout (page);
      h->setContentsMargins (0, 0, 0, 0);
      folder_ = new QLineEdit;
      folder_->setPlaceholderText (T ("\\\\machine\\programs, a USB stick…"));
      auto *choose = new QPushButton (T ("Choose…"));
      connect (choose, &QPushButton::clicked, this, [this] {
         const QString dir = FileDialogs::getExistingDirectory (this, T ("Machine folder"), folder_->text ());
         if (!dir.isEmpty ()) {
            folder_->setText (QDir::toNativeSeparators (dir));
         }
      });
      h->addWidget (new QLabel (T ("Folder")));
      h->addWidget (folder_, 1);
      h->addWidget (choose);
      pages_->addWidget (page);
   }
   {
      auto *page = new QWidget;
      auto *h = new QHBoxLayout (page);
      h->setContentsMargins (0, 0, 0, 0);
      port_ = new QComboBox;
      port_->setEditable (true);
      port_->setMinimumWidth (180);
      auto *refresh = new QPushButton (T ("Find"));
      connect (refresh, &QPushButton::clicked, this, &ConnectionDialog::refreshPorts);
      baud_ = new QComboBox;
      for (int b : {115200, 250000, 230400, 57600, 38400, 19200, 9600}) {
         baud_->addItem (QString::number (b), b);
      }
      h->addWidget (new QLabel (T ("Port")));
      h->addWidget (port_, 1);
      h->addWidget (refresh);
      h->addWidget (new QLabel (T ("Baud")));
      h->addWidget (baud_);
      pages_->addWidget (page);
   }
   {
      auto *page = new QWidget;
      auto *h = new QHBoxLayout (page);
      h->setContentsMargins (0, 0, 0, 0);
      host_ = new QLineEdit;
      host_->setPlaceholderText (T ("192.168.1.50"));
      tcpPort_ = new QSpinBox;
      tcpPort_->setRange (1, 65535);
      tcpPort_->setValue (23);
      h->addWidget (new QLabel (T ("Address")));
      h->addWidget (host_, 1);
      h->addWidget (new QLabel (T ("Port")));
      h->addWidget (tcpPort_);
      pages_->addWidget (page);
   }
   {
      auto *page = new QWidget;
      auto *h = new QHBoxLayout (page);
      h->setContentsMargins (0, 0, 0, 0);
      virtualSpeed_ = new QComboBox;
      virtualSpeed_->addItem (T ("Real time (×1)"), 1.0);
      virtualSpeed_->addItem (T ("×10"), 10.0);
      virtualSpeed_->addItem (T ("×50"), 50.0);
      virtualSpeed_->addItem (T ("×200"), 200.0);
      virtualSpeed_->setCurrentIndex (2);
      h->addWidget (new QLabel (T ("Virtual machine speed")));
      h->addWidget (virtualSpeed_);
      h->addStretch ();
      pages_->addWidget (page);
   }
   {
      // DNC: an RS-232 cable to an industrial control.
      auto *page = new QWidget;
      auto *g = new QGridLayout (page);
      g->setContentsMargins (0, 0, 0, 0);
      dncPort_ = new QComboBox;
      dncPort_->setEditable (true);
      dncPort_->setMinimumWidth (160);
      dncBaud_ = new QComboBox;
      for (int b : {9600, 4800, 2400, 19200, 38400, 57600, 115200, 1200}) {
         dncBaud_->addItem (QString::number (b), b);
      }
      dncFraming_ = new QComboBox;
      dncFraming_->addItem (T ("8N1 (8 bits, no parity, 1 stop bit)"), QStringLiteral ("8N1"));
      dncFraming_->addItem (T ("7E2 (7 bits, even parity, 2 stop bits · Fanuc)"), QStringLiteral ("7E2"));
      dncFraming_->addItem (T ("7E1 (7 bits, even parity, 1 stop bit)"), QStringLiteral ("7E1"));
      dncFraming_->addItem (T ("8N2 (8 bits, no parity, 2 stop bits)"), QStringLiteral ("8N2"));
      dncFraming_->setToolTip (T ("It must be the same as the control says in its communication parameters (I/O, RS-232)"));
      dncPercent_ = new QCheckBox (T ("“%” at the start and at the end"));
      dncPercent_->setChecked (true);
      dncPercent_->setToolTip (T ("Fanuc and many other controls expect the program between two “%”"));
      dncWait_ = new QCheckBox (T ("Wait for the control to ask for it"));
      dncWait_->setToolTip (T ("Get the control ready to receive (EDIT mode and READ): it asks for the program with "
                               "XON and then it is sent"));
      g->addWidget (new QLabel (T ("Port")), 0, 0);
      g->addWidget (dncPort_, 0, 1);
      g->addWidget (new QLabel (T ("Baud")), 0, 2);
      g->addWidget (dncBaud_, 0, 3);
      g->addWidget (new QLabel (T ("Format")), 1, 0);
      g->addWidget (dncFraming_, 1, 1, 1, 3);
      g->addWidget (dncPercent_, 2, 1);
      g->addWidget (dncWait_, 2, 2, 1, 2);
      g->setColumnStretch (1, 1);
      pages_->addWidget (page);
   }
   v->addWidget (pages_);

   auto *status = new QHBoxLayout;
   connect_ = new QPushButton (T ("Connect"));
   connect_->setObjectName (QStringLiteral ("accent"));
   state_ = new QLabel;
   position_ = new QLabel;
   position_->setObjectName (QStringLiteral ("muted"));
   status->addWidget (connect_);
   status->addWidget (state_, 1);
   status->addWidget (position_);
   v->addLayout (status);

   auto *postRow = new QHBoxLayout;
   postNote_ = new QLabel;
   postNote_->setWordWrap (true);
   usePost_ = new QPushButton (T ("Use GRBL"));
   usePost_->setToolTip (T ("Changes the machine’s postprocessor to “GRBL 1.1 · laser”"));
   postRow->addWidget (postNote_, 1);
   postRow->addWidget (usePost_);
   v->addLayout (postRow);

   progress_ = new QProgressBar;
   progress_->setFormat (T ("%v of %m lines"));
   progress_->setValue (0);
   v->addWidget (progress_);
   job_ = new QLabel;
   job_->setTextFormat (Qt::RichText);
   job_->hide ();
   v->addWidget (job_);

   auto *controls = new QGridLayout;
   send_ = new QPushButton (Theme::icon (QStringLiteral ("play")), T ("Send job"));
   send_->setObjectName (QStringLiteral ("accent"));
   pause_ = new QPushButton (Theme::icon (QStringLiteral ("pause")), T ("Pause"));
   resume_ = new QPushButton (Theme::icon (QStringLiteral ("play")), T ("Resume"));
   resume_->setToolTip (T ("Resumes after a pause, or after the sheet change (M0)"));
   stop_ = new QPushButton (Theme::icon (QStringLiteral ("stop")), T ("Halt"));
   stop_->setToolTip (T ("Stops the machine at once (GRBL reset): the job is abandoned"));
   home_ = new QPushButton (Theme::icon (QStringLiteral ("target")), T ("Go to origin"));
   home_->setToolTip (T ("Looks for the origin with the limit switches ($H)"));
   unlock_ = new QPushButton (T ("Unlock"));
   unlock_->setToolTip (T ("Clears the alarm ($X)"));
   controls->addWidget (send_, 0, 0, 1, 2);
   controls->addWidget (pause_, 0, 2);
   controls->addWidget (resume_, 0, 3);
   controls->addWidget (stop_, 0, 4);
   controls->addWidget (home_, 1, 2);
   controls->addWidget (unlock_, 1, 3);
   v->addLayout (controls);

   console_ = new QPlainTextEdit;
   console_->setReadOnly (true);
   console_->setMaximumBlockCount (600);
   console_->setFont (QFontDatabase::systemFont (QFontDatabase::FixedFont));
   console_->setMinimumHeight (160);
   v->addWidget (console_, 1);
   command_ = new QLineEdit;
   command_->setPlaceholderText (T ("Command for the machine (for example $$, G0 X0 Y0) and Enter"));
   v->addWidget (command_);
   // Like every window: «Help» on the left, «Close» on the right.
   auto *closeRow = new QHBoxLayout;
   closeRow->addWidget (HelpDialog::button (QStringLiteral ("send"), this));
   closeRow->addStretch ();
   auto *closeButton = new QPushButton (T ("Close"));
   connect (closeButton, &QPushButton::clicked, this, &QDialog::close);
   closeRow->addWidget (closeButton);
   v->addLayout (closeRow);

   // Each kind of connection takes the room of its own settings: the stack took that of the
   // tallest page, and left a gap under the short ones (the virtual machine, the folder).
   connect (pages_, &QStackedWidget::currentChanged, this, [this] (int current) {
      for (int i = 0; i < pages_->count (); ++i) {
         pages_->widget (i)->setSizePolicy (QSizePolicy::Preferred, i == current ? QSizePolicy::Preferred : QSizePolicy::Ignored);
      }
      pages_->adjustSize ();
      pages_->updateGeometry ();
   });
   connect (mode_, QOverload<int>::of (&QComboBox::currentIndexChanged), this, [this] (int i) {
      pages_->setCurrentIndex (i);
      updateState ();
   });
   connect (connect_, &QPushButton::clicked, this, [this] {
      if (mode () == Dnc && dnc_->isConnected ()) {
         dnc_->disconnectFrom ();
      } else if (mode () != Dnc && link_->isConnected ()) {
         link_->disconnectFrom ();
      } else {
         connectNow ();
      }
      updateState ();
   });
   connect (send_, &QPushButton::clicked, this, [this] { sendJob (); });
   connect (pause_, &QPushButton::clicked, link_, &GrblLink::pause);
   connect (resume_, &QPushButton::clicked, link_, &GrblLink::resume);
   connect (stop_, &QPushButton::clicked, this, [this] {
      if (mode () == Dnc) {
         dnc_->cancel ();
      } else {
         link_->stop ();
      }
   });
   connect (home_, &QPushButton::clicked, link_, &GrblLink::home);
   connect (unlock_, &QPushButton::clicked, link_, &GrblLink::unlock);
   connect (usePost_, &QPushButton::clicked, this, [this] {
      if (hooks_.useGrblPost) {
         hooks_.useGrblPost ();
      }
      updateState ();
   });
   connect (command_, &QLineEdit::returnPressed, this, [this] {
      link_->command (command_->text ());
      command_->clear ();
   });
   connect (link_, &GrblLink::log, this, &ConnectionDialog::append);
   connect (link_, &GrblLink::stateChanged, this, &ConnectionDialog::updateState);
   connect (link_, &GrblLink::stateChanged, this, &ConnectionDialog::updateJob);
   connect (link_, &GrblLink::connectedChanged, this, &ConnectionDialog::updateState);
   connect (link_, &GrblLink::positionChanged, this, [this] (const QPointF &p) {
      const QLocale loc;
      position_->setText (T ("X %1   Y %2").arg (loc.toString (p.x (), 'f', 2), loc.toString (p.y (), 'f', 2)));
   });
   // One ok per line, hundreds a second: the bar is redrawn at most ten times a second.
   auto *bar = new QTimer (this);
   bar->setSingleShot (true);
   bar->setInterval (100);
   connect (bar, &QTimer::timeout, this, [this] {
      progress_->setMaximum (std::max (1, link_->total ()));
      progress_->setValue (link_->acknowledged ());
      updateJob ();
   });
   connect (link_, &GrblLink::progress, this, [bar] (int, int) {
      if (!bar->isActive ()) {
         bar->start ();
      }
   });
   connect (link_, &GrblLink::finished, this, [this] (bool ok, const QString &message) {
      append (message, 2);
      job_->setText (ok ? T ("Job finished: %1 of machine time").arg (minutes (jobSeconds_)) : QString ());
      job_->setVisible (ok);
      state_->setText (QStringLiteral ("<span style='color:%1'>%2</span>").arg ((ok ? Theme::colors ().success : Theme::colors ().warning).name (), message.toHtmlEscaped ()));
      updateState ();
   });

   // DNC
   dnc_ = new DncLink (this);
   connect (dnc_, &DncLink::log, this, [this] (const QString &text) { append (text, 2); });
   connect (dnc_, &DncLink::stateChanged, this, &ConnectionDialog::updateState);
   connect (dnc_, &DncLink::progress, this, [this] (int sent, int total) {
      if (mode () == Dnc) {
         progress_->setMaximum (std::max (1, total));
         progress_->setValue (sent);
      }
   });
   connect (dnc_, &DncLink::finished, this, [this] (bool ok, const QString &message) {
      state_->setText (QStringLiteral ("<span style='color:%1'>%2</span>")
                             .arg ((ok ? Theme::colors ().success : Theme::colors ().warning).name (),
                                   (ok ? T ("Program sent: check it on the machine and start it") : message).toHtmlEscaped ()));
      updateState ();
   });

   // Last settings.
   QSettings s;
   folder_->setText (s.value (QStringLiteral ("conexion/carpeta")).toString ());
   host_->setText (s.value (QStringLiteral ("conexion/host")).toString ());
   tcpPort_->setValue (s.value (QStringLiteral ("conexion/puertoTcp"), 23).toInt ());
   refreshPorts ();
   const QString port = s.value (QStringLiteral ("conexion/puerto")).toString ();
   if (!port.isEmpty ()) {
      port_->setCurrentText (port);
   }
   baud_->setCurrentIndex (std::max (0, baud_->findData (s.value (QStringLiteral ("conexion/baudios"), 115200).toInt ())));
   if (!s.value (QStringLiteral ("conexion/dncPuerto")).toString ().isEmpty ()) {
      dncPort_->setCurrentText (s.value (QStringLiteral ("conexion/dncPuerto")).toString ());
   }
   dncBaud_->setCurrentIndex (std::max (0, dncBaud_->findData (s.value (QStringLiteral ("conexion/dncBaudios"), 9600).toInt ())));
   dncFraming_->setCurrentIndex (std::max (0, dncFraming_->findData (s.value (QStringLiteral ("conexion/dncFormato"), QStringLiteral ("8N1")).toString ())));
   dncPercent_->setChecked (s.value (QStringLiteral ("conexion/dncPorcentaje"), true).toBool ());
   dncWait_->setChecked (s.value (QStringLiteral ("conexion/dncEsperar"), false).toBool ());
   mode_->setCurrentIndex (FileDialogs::inBrowser () ? 3 : std::clamp (s.value (QStringLiteral ("conexion/modo"), 3).toInt (), 0, 4));
   pages_->setCurrentIndex (mode_->currentIndex ());
   emit pages_->currentChanged (pages_->currentIndex ()); // the first page too: it is the size of its own settings
   resize (720, 640);
   updateState ();
}

void ConnectionDialog::setMode (Mode mode)
{
   mode_->setCurrentIndex (static_cast<int> (mode));
}

ConnectionDialog::Mode ConnectionDialog::mode () const
{
   return static_cast<Mode> (mode_->currentIndex ());
}

void ConnectionDialog::setFolder (const QString &path)
{
   folder_->setText (path);
}

void ConnectionDialog::setNetwork (const QString &host, int port)
{
   host_->setText (host);
   tcpPort_->setValue (port);
}

void ConnectionDialog::setSerial (const QString &port, int baud)
{
   port_->setCurrentText (port);
   const int i = baud_->findData (baud);
   if (i >= 0) {
      baud_->setCurrentIndex (i);
   }
}

void ConnectionDialog::setVirtualSpeed (double times)
{
   int i = virtualSpeed_->findData (times);
   if (i < 0) {
      virtualSpeed_->addItem (T ("×%1").arg (times), times);
      i = virtualSpeed_->count () - 1;
   }
   virtualSpeed_->setCurrentIndex (i);
}

void ConnectionDialog::refreshPorts ()
{
   if (dncPort_) {
      const QString dnc = dncPort_->currentText ();
      dncPort_->clear ();
      dncPort_->addItems (SerialTransport::ports ());
      dncPort_->setCurrentText (dnc);
   }
   const QString current = port_->currentText ();
   port_->clear ();
   port_->addItems (SerialTransport::ports ());
   if (!current.isEmpty ()) {
      port_->setCurrentText (current);
   }
   if (port_->count () == 0) {
      port_->setPlaceholderText (T ("No port: is the machine connected and switched on?"));
   }
}

void ConnectionDialog::remember () const
{
   QSettings s;
   s.setValue (QStringLiteral ("conexion/modo"), mode_->currentIndex ());
   s.setValue (QStringLiteral ("conexion/carpeta"), folder_->text ());
   s.setValue (QStringLiteral ("conexion/puerto"), port_->currentText ());
   s.setValue (QStringLiteral ("conexion/baudios"), baud_->currentData ().toInt ());
   s.setValue (QStringLiteral ("conexion/host"), host_->text ());
   s.setValue (QStringLiteral ("conexion/puertoTcp"), tcpPort_->value ());
   s.setValue (QStringLiteral ("conexion/dncPuerto"), dncPort_->currentText ());
   s.setValue (QStringLiteral ("conexion/dncBaudios"), dncBaud_->currentData ().toInt ());
   s.setValue (QStringLiteral ("conexion/dncFormato"), dncFraming_->currentData ().toString ());
   s.setValue (QStringLiteral ("conexion/dncPorcentaje"), dncPercent_->isChecked ());
   s.setValue (QStringLiteral ("conexion/dncEsperar"), dncWait_->isChecked ());
}

void ConnectionDialog::setDnc (const QString &port, int baud, const QString &framing, bool waitForRequest)
{
   dncPort_->setCurrentText (port);
   const int b = dncBaud_->findData (baud);
   if (b < 0) {
      dncBaud_->addItem (QString::number (baud), baud);
   }
   dncBaud_->setCurrentIndex (dncBaud_->findData (baud));
   dncFraming_->setCurrentIndex (std::max (0, dncFraming_->findData (framing)));
   dncWait_->setChecked (waitForRequest);
}

bool ConnectionDialog::connectNow ()
{
   remember ();
   QString error;
   Transport *transport = nullptr;
   switch (mode ()) {
   case Folder: {
      const QFileInfo dir (folder_->text ());
      if (folder_->text ().isEmpty () || !dir.isDir () || !dir.isWritable ()) {
         append (T ("Cannot write to the folder “%1”").arg (folder_->text ()), 2);
         return false;
      }
      append (T ("Folder ready: %1").arg (QDir::toNativeSeparators (dir.absoluteFilePath ())), 2);
      updateState ();
      return true;
   }
   case Serial:
      transport = new SerialTransport (port_->currentText ().trimmed (), baud_->currentData ().toInt ());
      break;
   case Network:
      transport = new TcpTransport (host_->text ().trimmed (), tcpPort_->value ());
      break;
   case Virtual: {
      auto *machine = new VirtualGrbl;
      machine->setSpeedup (virtualSpeed_->currentData ().toDouble ());
      transport = machine;
      break;
   }
   case Dnc: {
      auto *serial = new SerialTransport (dncPort_->currentText ().trimmed (), dncBaud_->currentData ().toInt ());
      const QString f = dncFraming_->currentData ().toString ();
      serial->setFraming (f.at (0).digitValue (), f.at (1).toLatin1 (), f.at (2).digitValue ());
      DncLink::Options o;
      o.baud = dncBaud_->currentData ().toInt ();
      o.percent = dncPercent_->isChecked ();
      o.waitForRequest = dncWait_->isChecked ();
      dnc_->setOptions (o);
      if (!dnc_->connectTo (serial, &error)) {
         append (error, 2);
         updateState ();
         return false;
      }
      updateState ();
      return true;
   }
   }
   if (!link_->connectTo (transport, &error)) {
      append (error, 2);
      updateState ();
      return false;
   }
   updateState ();
   return true;
}

bool ConnectionDialog::sendJob ()
{
   if (mode () == Folder) {
      QString error;
      const QStringList files = hooks_.writeToFolder ? hooks_.writeToFolder (folder_->text (), &error) : QStringList ();
      if (files.isEmpty ()) {
         append (error.isEmpty () ? T ("There is nothing to send") : error, 2);
         return false;
      }
      for (const QString &f : files) {
         append (T ("Program left in %1").arg (QDir::toNativeSeparators (f)), 2);
      }
      state_->setText (T ("%1 %2 in the machine’s folder").arg (files.size ()).arg (files.size () == 1 ? T ("program") : T ("programs")));
      return true;
   }
   if (mode () == Dnc) {
      // The whole program, with the machine's own postprocessor.
      DncLink::Options o = dnc_->options ();
      o.percent = dncPercent_->isChecked ();
      o.waitForRequest = dncWait_->isChecked ();
      dnc_->setOptions (o);
      QString error;
      if (!dnc_->send (hooks_.program ? hooks_.program () : QString (), &error)) {
         append (error, 2);
         return false;
      }
      updateState ();
      return true;
   }
   if (hooks_.postSpeaksGrbl && !hooks_.postSpeaksGrbl ()) {
      append (T ("The postprocessor “%1” is not for GRBL: change it before sending").arg (hooks_.postName ? hooks_.postName () : QString ()), 2);
      return false;
   }
   QString error;
   if (!link_->send (hooks_.program ? hooks_.program () : QString (), &error)) {
      append (error, 2);
      return false;
   }
   jobSeconds_ = link_->jobSeconds ();
   updateJob ();
   updateState ();
   return true;
}

bool ConnectionDialog::sendProgram (const QString &text, const QString &fileName, QString *error)
{
   auto fail = [&] (const QString &why) {
      if (error) {
         *error = why;
      }
      append (why, 2);
      return false;
   };
   if (text.trimmed ().isEmpty ()) {
      return fail (T ("The program is empty"));
   }
   if (mode () == Folder) {
      const QString folder = folder_->text ().trimmed ();
      if (folder.isEmpty () || !QFileInfo (folder).isDir ()) {
         return fail (T ("Choose the machine’s folder first in the connection window"));
      }
      const QString path = QDir (folder).filePath (fileName.isEmpty () ? T ("program.nc") : fileName);
      QFile f (path);
      if (!f.open (QIODevice::WriteOnly | QIODevice::Truncate) || f.write (text.toUtf8 ()) < 0) {
         return fail (T ("Could not write %1").arg (QDir::toNativeSeparators (path)));
      }
      append (T ("Program left in %1").arg (QDir::toNativeSeparators (path)), 2);
      state_->setText (T ("%1 in the machine’s folder").arg (fileName));
      return true;
   }
   if (mode () == Dnc) {
      QString why;
      if (!dnc_->send (text, &why)) {
         return fail (dnc_->isConnected () ? why : T ("Connect to the machine first: in the connection window, choose how and press Connect"));
      }
      updateState ();
      return true;
   }
   if (!link_->isConnected ()) {
      return fail (T ("Connect to the machine first: in the connection window, choose how and press Connect"));
   }
   QString problem;
   if (!GrblLink::accepts (text, &problem)) {
      return fail (T ("GRBL would not accept this program: %1").arg (problem));
   }
   append (T ("Program %1").arg (fileName), 2);
   QString why;
   if (!link_->send (text, &why)) {
      return fail (why);
   }
   jobSeconds_ = link_->jobSeconds ();
   updateJob ();
   updateState ();
   return true;
}

QString ConnectionDialog::jobText () const
{
   return job_->isVisible () ? job_->text () : QString ();
}

void ConnectionDialog::updateJob ()
{
   if (!link_->streaming ()) {
      return;
   }
   const double left = link_->timeLeft ();
   const int sheets = std::max (1, link_->sheets ());
   const bool change = link_->atSheetChange ();
   QString text = sheets > 1 && !change ? T ("Sheet <b>%1</b> of %2 · ").arg (link_->sheet () + 1).arg (sheets) : QString ();
   text += T ("<b>%1</b> of machine time left").arg (minutes (left));
   if (mode () == Virtual) {
      const double speed = std::max (1.0, virtualSpeed_->currentData ().toDouble ());
      if (speed > 1.0) {
         text += T (" (at ×%1, about %2)").arg (speed).arg (minutes (left / speed));
      }
   }
   if (change) {
      text = T ("<span style='color:%1'>Sheet %2 of %3 done: load sheet %4 and press "
                "<b>Resume</b></span> · ")
                   .arg (Theme::colors ().warning.name ())
                   .arg (link_->sheet () + 1)
                   .arg (sheets)
                   .arg (link_->sheet () + 2)
             + text;
   }
   job_->setText (text);
   job_->show ();
}

QString ConnectionDialog::consoleText () const
{
   return console_->toPlainText () + (pending_.isEmpty () ? QString () : QLatin1Char ('\n') + pending_.join (QLatin1Char ('\n')));
}

void ConnectionDialog::append (const QString &text, int kind)
{
   const QString prefix = kind == 0 ? T ("→ ") : kind == 1 ? T ("← ") : T ("· ");
   pending_ << prefix + text;
   if (!flush_) {
      flush_ = new QTimer (this);
      flush_->setSingleShot (true);
      flush_->setInterval (100);
      connect (flush_, &QTimer::timeout, this, [this] {
         // Many lines at once, and only the last few hundred: a long job never slows the window.
         if (pending_.size () > 600) {
            pending_ = pending_.mid (pending_.size () - 600);
         }
         console_->appendPlainText (pending_.join (QLatin1Char ('\n')));
         pending_.clear ();
         console_->verticalScrollBar ()->setValue (console_->verticalScrollBar ()->maximum ());
      });
   }
   if (!flush_->isActive ()) {
      flush_->start ();
   }
}

void ConnectionDialog::updateState ()
{
   const bool folder = mode () == Folder;
   if (mode () == Dnc) {
      // A cable to an industrial control: send, cancel, the bytes sent.
      const bool on = dnc_->isConnected ();
      const bool busy = dnc_->sending ();
      for (QWidget *w : std::initializer_list<QWidget *> {mode_, pages_}) {
         w->setEnabled (!on);
      }
      connect_->setText (on ? T ("Disconnect") : T ("Connect"));
      send_->setEnabled (on && !busy);
      for (QPushButton *b : {pause_, resume_, home_, unlock_}) {
         b->setVisible (false);
      }
      stop_->setVisible (true);
      stop_->setEnabled (busy);
      progress_->setVisible (true);
      progress_->setFormat (T ("%v of %m bytes"));
      command_->setVisible (false);
      position_->setVisible (false);
      job_->hide ();
      const auto &c = Theme::colors ();
      QString text = !on                           ? T ("○ Not connected")
                     : dnc_->waitingForRequest () ? T ("● Waiting for the control to ask for the program (READ)")
                     : dnc_->held ()               ? T ("● The control said “wait” (XOFF)")
                     : busy                        ? T ("● Sending · %1").arg (dnc_->describe ())
                                                   : T ("● Connected · %1").arg (dnc_->describe ());
      if (on && !busy && state_->text ().contains (T ("Program sent"))) {
         text.clear ();
      }
      if (!text.isEmpty ()) {
         const QColor colour = !on ? c.muted : (dnc_->held () || dnc_->waitingForRequest ()) ? c.warning : busy ? c.accent : c.success;
         state_->setText (QStringLiteral ("<span style='color:%1'>%2</span>").arg (colour.name (), text.toHtmlEscaped ()));
      }
      postNote_->setText (T ("Program: %1 (whole, by cable)").arg (hooks_.postName ? hooks_.postName () : QString ()));
      usePost_->hide ();
      return;
   }
   progress_->setFormat (T ("%v of %m lines"));
   stop_->setVisible (true);
   const bool on = link_->isConnected ();
   for (QWidget *w : std::initializer_list<QWidget *> {mode_, pages_}) {
      w->setEnabled (!on);
   }
   connect_->setText (folder ? T ("Check folder") : (on ? T ("Disconnect") : T ("Connect")));
   const bool streaming = link_->streaming ();
   send_->setEnabled (folder || (on && !streaming));
   for (QPushButton *b : {pause_, resume_, stop_, home_, unlock_}) {
      b->setEnabled (on && !folder);
      b->setVisible (!folder);
   }
   home_->setEnabled (on && !streaming);
   unlock_->setEnabled (on && !streaming);
   progress_->setVisible (!folder);
   command_->setVisible (!folder);
   command_->setEnabled (on);
   position_->setVisible (!folder);
   if (!folder) {
      const QString st = link_->state ();
      QColor colour = Theme::colors ().muted;
      if (st == QLatin1String ("Run")) {
         colour = Theme::colors ().accent;
      } else if (st == QLatin1String ("Idle") || st == T ("Connected")) {
         colour = Theme::colors ().success;
      } else if (st == QLatin1String ("Hold") || st == QLatin1String ("Alarm") || st == QLatin1String ("Door")) {
         colour = Theme::colors ().warning;
      }
      QString text = on ? T ("● %1 · %2").arg (stateName (st), link_->describe ()) : T ("○ Not connected");
      state_->setText (QStringLiteral ("<span style='color:%1'>%2</span>").arg (colour.name (), text.toHtmlEscaped ()));
   }
   // GRBL needs a GRBL-friendly program.
   const bool grblOk = !hooks_.postSpeaksGrbl || hooks_.postSpeaksGrbl ();
   const QString post = hooks_.postName ? hooks_.postName () : QString ();
   if (folder) {
      postNote_->setText (T ("Program: %1").arg (post));
      usePost_->hide ();
   } else if (!grblOk) {
      postNote_->setText (QStringLiteral ("<span style='color:%1'>%2</span>")
                                .arg (Theme::colors ().warning.name (),
                                      T ("The postprocessor “%1” is not for GRBL (program numbers, %, HP-GL…).").arg (post).toHtmlEscaped ()));
      usePost_->show ();
   } else {
      postNote_->setText (T ("Program: %1").arg (post));
      usePost_->hide ();
   }
}
