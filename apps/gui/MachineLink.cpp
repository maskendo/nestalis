#include "MachineLink.hpp"
#include "I18n.hpp"

#include <algorithm>

#include <QDir>
#include <QDateTime>
#include <QFile>
#include <QRegularExpression>
#include <QSettings>
#include <QTcpSocket>
#include <QTimer>

#include <cmath>

#ifdef _WIN32
#include <windows.h>
#else
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <termios.h>
#include <unistd.h>
#endif

namespace
{
QString T (const char *text)
{
   return I18n::text (text); // in the language of the interface
}
} // namespace

// =========================================================================== serial

void SerialTransport::setFraming (int dataBits, char parity, int stopBits)
{
   dataBits_ = dataBits == 7 ? 7 : 8;
   parity_ = parity == 'E' || parity == 'O' ? parity : 'N';
   stopBits_ = stopBits == 2 ? 2 : 1;
}

SerialTransport::SerialTransport (const QString &port, int baud, QObject *parent) : Transport (parent), port_ (port), baud_ (baud)
{
   timer_ = new QTimer (this);
   timer_->setInterval (10);
   connect (timer_, &QTimer::timeout, this, &SerialTransport::poll);
}

SerialTransport::~SerialTransport ()
{
   close ();
}

QString SerialTransport::describe () const
{
   return T ("%1 at %2 baud").arg (port_).arg (baud_);
}

QStringList SerialTransport::ports ()
{
   QStringList out;
#ifdef _WIN32
   QSettings registry (QStringLiteral ("HKEY_LOCAL_MACHINE\\HARDWARE\\DEVICEMAP\\SERIALCOMM"), QSettings::NativeFormat);
   for (const QString &key : registry.allKeys ()) {
      out << registry.value (key).toString ();
   }
#else
   const QDir dev (QStringLiteral ("/dev"));
   for (const QString &name : dev.entryList ({QStringLiteral ("ttyUSB*"), QStringLiteral ("ttyACM*"), QStringLiteral ("tty.usb*"),
                                              QStringLiteral ("cu.usb*")},
                                             QDir::System)) {
      out << dev.filePath (name);
   }
   // Built-in RS-232 ports (ttyS0...), the ones DNC cables go to: only those with a real UART
   // behind (the kernel lists 32 whether there is hardware or not).
   for (const QString &name : dev.entryList ({QStringLiteral ("ttyS*")}, QDir::System)) {
      QFile type (QStringLiteral ("/sys/class/tty/%1/type").arg (name));
      if (type.open (QIODevice::ReadOnly) && type.readAll ().trimmed () != "0") {
         out << dev.filePath (name);
      }
   }
#endif
   out.sort ();
   return out;
}

#ifdef _WIN32
bool SerialTransport::open (QString *error)
{
   const QString name = port_.startsWith (QLatin1String ("\\\\.\\")) ? port_ : QStringLiteral ("\\\\.\\") + port_;
   HANDLE h = CreateFileW (reinterpret_cast<LPCWSTR> (name.utf16 ()), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
   if (h == INVALID_HANDLE_VALUE) {
      if (error) {
         *error = T ("Could not open %1 (is the machine connected, or is another program using it?)").arg (port_);
      }
      return false;
   }
   DCB dcb {};
   dcb.DCBlength = sizeof dcb;
   GetCommState (h, &dcb);
   dcb.BaudRate = static_cast<DWORD> (baud_);
   dcb.ByteSize = static_cast<BYTE> (dataBits_);
   dcb.Parity = parity_ == 'E' ? EVENPARITY : parity_ == 'O' ? ODDPARITY : NOPARITY;
   dcb.fParity = parity_ != 'N';
   dcb.StopBits = stopBits_ == 2 ? TWOSTOPBITS : ONESTOPBIT;
   dcb.fBinary = TRUE;
   dcb.fDtrControl = DTR_CONTROL_ENABLE;
   dcb.fRtsControl = RTS_CONTROL_ENABLE;
   dcb.fOutxCtsFlow = FALSE;
   dcb.fOutX = FALSE;
   dcb.fInX = FALSE;
   COMMTIMEOUTS timeouts {};
   timeouts.ReadIntervalTimeout = MAXDWORD; // reads return at once with what there is
   timeouts.WriteTotalTimeoutConstant = 2000;
   if (!SetCommState (h, &dcb) || !SetCommTimeouts (h, &timeouts)) {
      CloseHandle (h);
      if (error) {
         *error = T ("%1 does not accept %2 baud").arg (port_).arg (baud_);
      }
      return false;
   }
   handle_ = h;
   timer_->start ();
   return true;
}

void SerialTransport::close ()
{
   timer_->stop ();
   if (handle_) {
      CloseHandle (static_cast<HANDLE> (handle_));
      handle_ = nullptr;
   }
}

bool SerialTransport::isOpen () const
{
   return handle_ != nullptr;
}

void SerialTransport::write (const QByteArray &data)
{
   DWORD written = 0;
   if (!handle_ || !WriteFile (static_cast<HANDLE> (handle_), data.constData (), static_cast<DWORD> (data.size ()), &written, nullptr)) {
      emit lost (T ("Could not write to %1").arg (port_));
   }
}

void SerialTransport::poll ()
{
   char buffer[512];
   DWORD got = 0;
   if (!handle_) {
      return;
   }
   if (!ReadFile (static_cast<HANDLE> (handle_), buffer, sizeof buffer, &got, nullptr)) {
      close ();
      emit lost (T ("Connection with %1 lost").arg (port_));
      return;
   }
   if (got > 0) {
      emit received (QByteArray (buffer, static_cast<int> (got)));
   }
}
#else
bool SerialTransport::open (QString *error)
{
   fd_ = ::open (port_.toLocal8Bit ().constData (), O_RDWR | O_NOCTTY | O_NONBLOCK);
   if (fd_ < 0) {
      if (error) {
         *error = errno == EACCES ? T ("No permission to open %1. On Linux, add your user to the serial ports group (sudo "
                                       "usermod -aG dialout $USER) and log in again.")
                                          .arg (port_)
                                  : T ("Could not open %1: %2").arg (port_, QString::fromLocal8Bit (std::strerror (errno)));
      }
      return false;
   }
   termios tio {};
   tcgetattr (fd_, &tio);
   cfmakeraw (&tio);
   speed_t speed = B115200;
   switch (baud_) {
   case 1200: speed = B1200; break;
   case 2400: speed = B2400; break;
   case 4800: speed = B4800; break;
   case 9600: speed = B9600; break;
   case 19200: speed = B19200; break;
   case 38400: speed = B38400; break;
   case 57600: speed = B57600; break;
   case 230400: speed = B230400; break;
   default: speed = B115200; break;
   }
   cfsetispeed (&tio, speed);
   cfsetospeed (&tio, speed);
   tio.c_cflag |= CLOCAL | CREAD;
   tio.c_cflag &= ~static_cast<tcflag_t> (CSIZE | PARENB | PARODD | CSTOPB);
   tio.c_cflag |= dataBits_ == 7 ? CS7 : CS8;
   if (parity_ != 'N') {
      tio.c_cflag |= PARENB | (parity_ == 'O' ? PARODD : 0);
   }
   if (stopBits_ == 2) {
      tio.c_cflag |= CSTOPB;
   }
   tcsetattr (fd_, TCSANOW, &tio);
   timer_->start ();
   return true;
}

void SerialTransport::close ()
{
   timer_->stop ();
   if (fd_ >= 0) {
      ::close (fd_);
      fd_ = -1;
   }
}

bool SerialTransport::isOpen () const
{
   return fd_ >= 0;
}

void SerialTransport::write (const QByteArray &data)
{
   qint64 at = 0;
   while (fd_ >= 0 && at < data.size ()) {
      const ssize_t n = ::write (fd_, data.constData () + at, static_cast<size_t> (data.size () - at));
      if (n > 0) {
         at += n;
      } else if (n < 0 && errno != EAGAIN && errno != EINTR) {
         emit lost (T ("Could not write to %1").arg (port_));
         return;
      }
   }
}

void SerialTransport::poll ()
{
   char buffer[512];
   while (fd_ >= 0) {
      const ssize_t n = ::read (fd_, buffer, sizeof buffer);
      if (n > 0) {
         emit received (QByteArray (buffer, static_cast<int> (n)));
         continue;
      }
      if (n == 0 || (errno != EAGAIN && errno != EINTR)) {
         close ();
         emit lost (T ("Connection with %1 lost").arg (port_));
      }
      return;
   }
}
#endif

// =========================================================================== TCP

TcpTransport::TcpTransport (const QString &host, int port, QObject *parent) : Transport (parent), host_ (host), port_ (port)
{
   socket_ = new QTcpSocket (this);
   connect (socket_, &QTcpSocket::readyRead, this, [this] { emit received (socket_->readAll ()); });
   connect (socket_, &QTcpSocket::disconnected, this, [this] { emit lost (T ("The machine closed the connection (%1)").arg (describe ())); });
}

QString TcpTransport::describe () const
{
   return T ("%1:%2").arg (host_).arg (port_);
}

bool TcpTransport::open (QString *error)
{
   socket_->connectToHost (host_, static_cast<quint16> (port_));
   if (!socket_->waitForConnected (4000)) {
      if (error) {
         *error = T ("Could not connect to %1: %2").arg (describe (), socket_->errorString ());
      }
      return false;
   }
   socket_->setSocketOption (QAbstractSocket::LowDelayOption, 1);
   return true;
}

void TcpTransport::close ()
{
   const QSignalBlocker block (socket_);
   socket_->abort ();
}

bool TcpTransport::isOpen () const
{
   return socket_->state () == QAbstractSocket::ConnectedState;
}

void TcpTransport::write (const QByteArray &data)
{
   socket_->write (data);
   socket_->flush ();
}

// =========================================================================== virtual GRBL

VirtualGrbl::VirtualGrbl (QObject *parent) : Transport (parent)
{
   timer_ = new QTimer (this);
   timer_->setInterval (5);
   timer_->setTimerType (Qt::PreciseTimer); // on Windows a coarse 5 ms timer fires every 15.6 ms
   connect (timer_, &QTimer::timeout, this, &VirtualGrbl::tick);
}

QString VirtualGrbl::describe () const
{
   return T ("GRBL virtual machine (×%1)").arg (speedup_);
}

bool VirtualGrbl::open (QString *)
{
   open_ = true;
   timer_->start ();
   clock_.start ();
   QTimer::singleShot (50, this, [this] { reply ("\r\nGrbl 1.1h ['$' for help]\r\n"); });
   return true;
}

void VirtualGrbl::close ()
{
   open_ = false;
   timer_->stop ();
}

void VirtualGrbl::reply (const QByteArray &text)
{
   if (!open_) {
      return;
   }
   // Never answer from inside write (): the next line would be sent from inside this one, and
   // so on down the stack. A real machine answers later, through the port: here, at the next tick
   // (a timer, not a posted event, which Windows may hold back while the timer keeps firing).
   outgoing_ += text;
}

void VirtualGrbl::flush ()
{
   if (open_ && !outgoing_.isEmpty ()) {
      const QByteArray out = outgoing_;
      outgoing_.clear ();
      emit received (out);
   }
}

void VirtualGrbl::write (const QByteArray &data)
{
   for (char c : data) {
      // Real-time commands act at once, whatever is queued.
      if (c == '?') {
         const char *state = alarm_ ? "Alarm" : held_ ? (queue_.empty () || queue_.front ().kind != Block::Hold ? "Hold:0" : "Hold:0")
                                    : (queue_.empty () ? "Idle" : "Run");
         reply (QStringLiteral ("<%1|MPos:%2,%3,0.000|FS:%4,0>\r\n")
                      .arg (QLatin1String (state))
                      .arg (pos_.x (), 0, 'f', 3)
                      .arg (pos_.y (), 0, 'f', 3)
                      .arg (queue_.empty () ? 0 : std::lround (feed_))
                      .toLatin1 ());
      } else if (c == '!') {
         held_ = true;
      } else if (c == '~') {
         held_ = false;
         if (!queue_.empty () && queue_.front ().kind == Block::Hold) {
            queue_.pop_front (); // M0 done: on with the program
         }
      } else if (c == 0x18) {
         queue_.clear ();
         waiting_.clear ();
         input_.clear ();
         held_ = false;
         done_ = 0.0;
         reply ("\r\nGrbl 1.1h ['$' for help]\r\n");
      } else if (c == '\n') {
         ++lines_;
         if (queue_.size () >= 15) {
            waiting_.push_back (input_); // planner full: the ok comes when there is room
         } else {
            line (input_);
         }
         input_.clear ();
      } else if (c != '\r') {
         input_ += c;
      }
   }
}

void VirtualGrbl::line (const QByteArray &raw)
{
   QString text = QString::fromLatin1 (raw).toUpper ();
   text.remove (QRegularExpression (QStringLiteral ("\\(.*?\\)|;.*$")));
   text.remove (QLatin1Char (' '));
   if (text.isEmpty ()) {
      reply ("ok\r\n");
      return;
   }
   if (text.startsWith (QLatin1Char ('$'))) {
      if (text == QLatin1String ("$X")) {
         alarm_ = false;
         reply ("[MSG:Caution: Unlocked]\r\nok\r\n");
      } else if (text == QLatin1String ("$H")) {
         alarm_ = false;
         queue_.push_back (Block {Block::Move, QPointF (0, 0), 0.0, 3000.0});
         reply ("ok\r\n");
      } else if (text == QLatin1String ("$I")) {
         reply ("[VER:1.1h.20190825:Nestalis virtual]\r\nok\r\n");
      } else {
         reply ("ok\r\n");
      }
      return;
   }
   if (alarm_) {
      reply ("error:9\r\n");
      return;
   }
   // Words: letter + number. Anything else GRBL does not know is an error.
   static const QRegularExpression word (QStringLiteral ("([A-Z])([-+]?[0-9]*\\.?[0-9]+)"));
   int at = 0;
   QPointF to = queue_.empty () ? pos_ : queue_.back ().to;
   bool move = false, dwell = false, hold = false;
   double seconds = 0.0;
   int motion = -1;
   auto it = word.globalMatch (text);
   while (it.hasNext ()) {
      const auto m = it.next ();
      if (m.capturedStart () != at) {
         reply ("error:1\r\n"); // something that is not a word
         return;
      }
      at = m.capturedEnd ();
      const QChar letter = m.captured (1).at (0);
      const double value = m.captured (2).toDouble ();
      switch (letter.toLatin1 ()) {
      case 'G': {
         const int g = static_cast<int> (value);
         if (g == 0 || g == 1 || g == 2 || g == 3) {
            motion = g;
         } else if (g == 4) {
            dwell = true;
         } else if (g == 90) {
            absolute_ = true;
         } else if (g == 91) {
            absolute_ = false;
         } else if (!(g == 17 || g == 21 || g == 40 || g == 49 || g == 54 || g == 64 || g == 94)) {
            reply ("error:20\r\n"); // unsupported G-code
            return;
         }
         break;
      }
      case 'M': {
         const int mcode = static_cast<int> (value);
         if (mcode == 0 || mcode == 1) {
            hold = true;
         } else if (!(mcode == 2 || mcode == 3 || mcode == 4 || mcode == 5 || mcode == 7 || mcode == 8 || mcode == 9 || mcode == 30)) {
            reply ("error:20\r\n");
            return;
         }
         break;
      }
      case 'X':
         to.setX (absolute_ ? value : to.x () + value);
         move = true;
         break;
      case 'Y':
         to.setY (absolute_ ? value : to.y () + value);
         move = true;
         break;
      case 'F':
         feed_ = value;
         break;
      case 'P':
         seconds = value;
         break;
      case 'Z':
      case 'I':
      case 'J':
      case 'S':
      case 'N':
         break;
      default:
         reply ("error:20\r\n");
         return;
      }
   }
   if (at != text.size ()) {
      reply ("error:1\r\n");
      return;
   }
   if (move && motion < 0) {
      motion = 1;
   }
   if (move) {
      queue_.push_back (Block {Block::Move, to, 0.0, motion == 0 ? 10000.0 : feed_});
   }
   if (dwell) {
      queue_.push_back (Block {Block::Dwell, to, seconds, 0.0});
   }
   if (hold) {
      queue_.push_back (Block {Block::Hold, to, 0.0, 0.0});
   }
   reply ("ok\r\n");
}

void VirtualGrbl::tick ()
{
   // The machine moves by the time that really went by, not by the timer's nominal 5 ms.
   const double real = std::clamp (clock_.isValid () ? clock_.restart () / 1000.0 : 0.005, 0.0, 0.1);
   double dt = real * speedup_;
   while (dt > 0.0 && !queue_.empty () && !held_) {
      Block &b = queue_.front ();
      if (b.kind == Block::Hold) {
         held_ = true; // M0: waits for cycle start
         break;
      }
      const double length = std::hypot (b.to.x () - from_.x (), b.to.y () - from_.y ());
      const double total = b.kind == Block::Dwell ? b.seconds : (b.feed > 0.0 ? length / b.feed * 60.0 : 0.0);
      const double step = std::min (dt, total - done_);
      done_ += step;
      dt -= step;
      if (b.kind == Block::Move && total > 0.0) {
         const double f = std::min (1.0, done_ / total);
         pos_ = from_ + (b.to - from_) * f;
      }
      if (done_ >= total - 1e-12) {
         if (b.kind == Block::Move) {
            pos_ = b.to;
         }
         from_ = pos_;
         done_ = 0.0;
         queue_.pop_front ();
         // Room in the planner: the next waiting line is taken (and acknowledged).
         while (!waiting_.empty () && queue_.size () < 15) {
            const QByteArray next = waiting_.front ();
            waiting_.pop_front ();
            line (next);
         }
      }
   }
   flush ();
}

// =========================================================================== DNC

DncLink::DncLink (QObject *parent) : QObject (parent)
{
   timer_ = new QTimer (this);
   timer_->setInterval (20);
   timer_->setTimerType (Qt::PreciseTimer);
   connect (timer_, &QTimer::timeout, this, &DncLink::pump);
}

DncLink::~DncLink ()
{
   disconnectFrom ();
}

bool DncLink::connectTo (Transport *transport, QString *error)
{
   disconnectFrom ();
   transport->setParent (this);
   if (!transport->open (error)) {
      transport->deleteLater ();
      return false;
   }
   transport_ = transport;
   connect (transport_, &Transport::received, this, &DncLink::onData);
   connect (transport_, &Transport::lost, this, [this] (const QString &why) {
      emit log (why);
      if (sending_) {
         sending_ = false;
         timer_->stop ();
         emit finished (false, why);
      }
      disconnectFrom ();
   });
   emit log (T ("Connected to %1").arg (transport_->describe ()));
   emit connectedChanged (true);
   emit stateChanged ();
   return true;
}

void DncLink::disconnectFrom ()
{
   if (!transport_) {
      return;
   }
   timer_->stop ();
   sending_ = false;
   transport_->close ();
   transport_->deleteLater ();
   transport_ = nullptr;
   emit connectedChanged (false);
   emit stateChanged ();
}

bool DncLink::isConnected () const
{
   return transport_ && transport_->isOpen ();
}

QString DncLink::describe () const
{
   return transport_ ? T ("DNC over %1").arg (transport_->describe ()) : T ("DNC");
}

QByteArray DncLink::prepare (const QString &program, bool percent, bool crlf)
{
   // Old controls take 7-bit ASCII only: accents and symbols go.
   QString text = program;
   text.replace (QString::fromUtf8 ("·"), QStringLiteral ("-")).replace (QString::fromUtf8 ("×"), QStringLiteral ("x"));
   text = text.normalized (QString::NormalizationForm_KD);
   QStringList lines = text.split (QLatin1Char ('\n'));
   for (QString &l : lines) {
      l.remove (QLatin1Char ('\r'));
      l.remove (QRegularExpression (QStringLiteral ("[^\\x20-\\x7E\\t]")));
   }
   while (!lines.isEmpty () && lines.back ().trimmed ().isEmpty ()) {
      lines.removeLast ();
   }
   while (!lines.isEmpty () && lines.front ().trimmed ().isEmpty ()) {
      lines.removeFirst ();
   }
   if (percent) {
      if (lines.isEmpty () || lines.front ().trimmed () != QLatin1String ("%")) {
         lines.prepend (QStringLiteral ("%"));
      }
      if (lines.back ().trimmed () != QLatin1String ("%")) {
         lines.append (QStringLiteral ("%"));
      }
   }
   const QString end = crlf ? QStringLiteral ("\r\n") : QStringLiteral ("\n");
   return (lines.join (end) + end).toLatin1 ();
}

bool DncLink::send (const QString &program, QString *error)
{
   auto fail = [&] (const QString &why) {
      if (error) {
         *error = why;
      }
      return false;
   };
   if (!isConnected ()) {
      return fail (T ("The DNC cable is not connected"));
   }
   if (sending_) {
      return fail (T ("A program is already being sent"));
   }
   if (program.trimmed ().isEmpty ()) {
      return fail (T ("The program is empty"));
   }
   if (program.startsWith (QLatin1String ("0\nSECTION")) || program.startsWith (QLatin1String ("0\r\nSECTION"))) {
      return fail (T ("It is a DXF drawing, not a program: only programs go by cable"));
   }
   data_ = prepare (program, options_.percent, options_.crlf);
   sent_ = 0;
   held_ = false;
   started_ = !options_.waitForRequest;
   sending_ = true;
   lastPump_ = QDateTime::currentMSecsSinceEpoch ();
   timer_->start ();
   emit log (started_ ? T ("Sending %1 bytes").arg (data_.size ())
                      : T ("Waiting for the control to ask for the program (on the machine: EDIT mode and READ)"));
   emit progress (0, totalBytes ());
   emit stateChanged ();
   return true;
}

void DncLink::cancel ()
{
   if (!sending_) {
      return;
   }
   sending_ = false;
   timer_->stop ();
   emit log (T ("Sending cancelled at byte %1 of %2").arg (sent_).arg (data_.size ()));
   emit finished (false, T ("Cancelled"));
   emit stateChanged ();
}

void DncLink::onData (const QByteArray &data)
{
   for (char c : data) {
      if (c == 0x13) { // XOFF: the control's buffer is full
         if (!held_) {
            held_ = true;
            emit stateChanged ();
         }
      } else if (c == 0x11) { // XON: go on, or "send it"
         const bool change = held_ || (sending_ && !started_);
         held_ = false;
         if (sending_ && !started_) {
            started_ = true;
            lastPump_ = QDateTime::currentMSecsSinceEpoch ();
            emit log (T ("The control asks for the program: sending %1 bytes").arg (data_.size ()));
         }
         if (change) {
            emit stateChanged ();
         }
      }
   }
}

void DncLink::pump ()
{
   if (!sending_ || !transport_) {
      return;
   }
   const qint64 now = QDateTime::currentMSecsSinceEpoch ();
   const qint64 elapsed = std::clamp<qint64> (now - lastPump_, 0, 200);
   lastPump_ = now;
   if (!started_ || held_) {
      return;
   }
   // As fast as the line goes (about baud / 10 characters a second), never faster: the control
   // answers XOFF in time only if the sender does not run ahead of the cable.
   const int budget = std::max (1, static_cast<int> (options_.baud / 10.0 * elapsed / 1000.0));
   const int n = std::min (budget, static_cast<int> (data_.size ()) - sent_);
   if (n > 0) {
      transport_->write (data_.mid (sent_, n));
      sent_ += n;
      emit progress (sent_, totalBytes ());
   }
   if (sent_ >= data_.size ()) {
      sending_ = false;
      timer_->stop ();
      emit log (T ("Program sent: %1 bytes").arg (data_.size ()));
      emit finished (true, T ("Program sent"));
      emit stateChanged ();
   }
}

// =========================================================================== GRBL link

GrblLink::GrblLink (QObject *parent) : QObject (parent)
{
   poll_ = new QTimer (this);
   poll_->setInterval (200);
   connect (poll_, &QTimer::timeout, this, [this] {
      if (transport_ && transport_->isOpen ()) {
         transport_->write ("?"); // status report, real-time: no newline
      }
   });
}

GrblLink::~GrblLink ()
{
   disconnectFrom ();
}

bool GrblLink::connectTo (Transport *transport, QString *error)
{
   disconnectFrom ();
   transport->setParent (this);
   if (!transport->open (error)) {
      delete transport;
      return false;
   }
   transport_ = transport;
   connect (transport_, &Transport::received, this, &GrblLink::onData);
   connect (transport_, &Transport::lost, this, [this] (const QString &why) {
      emit log (why, 2);
      if (streaming_) {
         streaming_ = false;
         emit finished (false, why);
      }
      disconnectFrom ();
   });
   state_ = T ("Connected");
   emit log (T ("Connected to %1").arg (transport_->describe ()), 2);
   emit connectedChanged (true);
   emit stateChanged (state_);
   poll_->start ();
   return true;
}

void GrblLink::disconnectFrom ()
{
   poll_->stop ();
   if (transport_) {
      transport_->close ();
      transport_->deleteLater ();
      transport_ = nullptr;
      streaming_ = false;
      state_ = T ("Disconnected");
      emit connectedChanged (false);
      emit stateChanged (state_);
   }
}

bool GrblLink::isConnected () const
{
   return transport_ && transport_->isOpen ();
}

QString GrblLink::describe () const
{
   return transport_ ? transport_->describe () : QString ();
}

QStringList GrblLink::prepare (const QString &program)
{
   QStringList out;
   for (QString line : program.split (QLatin1Char ('\n'))) {
      line.remove (QRegularExpression (QStringLiteral ("\\(.*?\\)|;.*$")));
      line = line.trimmed ();
      if (line.isEmpty () || line == QLatin1String ("%")) {
         continue;
      }
      out << line;
   }
   return out;
}

bool GrblLink::accepts (const QString &program, QString *problem)
{
   // The G and M codes and the words GRBL 1.1 knows.
   static const QRegularExpression word (QStringLiteral ("([A-Za-z])\\s*([-+]?[0-9]*\\.?[0-9]+)"));
   static const double gcodes[] = {0, 1, 2, 3, 4, 10, 17, 18, 19, 20, 21, 28, 30, 38.2, 38.3, 38.4, 38.5, 40, 43.1, 49, 53, 54, 55, 56, 57, 58, 59, 61, 80, 90, 91, 92, 93, 94};
   static const int mcodes[] = {0, 1, 2, 3, 4, 5, 7, 8, 9, 30, 56};
   int n = 0;
   if (program.contains (QLatin1String ("IN;")) && program.contains (QLatin1String ("PU"))) {
      if (problem) {
         *problem = T ("it is HP-GL, not G-code");
      }
      return false;
   }
   for (const QString &line : prepare (program)) {
      ++n;
      QString rest = line;
      auto it = word.globalMatch (line);
      while (it.hasNext ()) {
         const auto m = it.next ();
         const QChar letter = m.captured (1).at (0).toUpper ();
         const double value = m.captured (2).toDouble ();
         bool ok = QStringLiteral ("XYZIJKFSPNLR").contains (letter);
         if (letter == QLatin1Char ('G')) {
            ok = std::any_of (std::begin (gcodes), std::end (gcodes), [value] (double g) { return std::abs (g - value) < 1e-6; });
         } else if (letter == QLatin1Char ('M')) {
            ok = std::any_of (std::begin (mcodes), std::end (mcodes), [value] (int mcode) { return std::abs (mcode - value) < 1e-6; });
         }
         if (!ok) {
            if (problem) {
               *problem = T ("line %1, “%2”: %3%4 does not exist in GRBL").arg (n).arg (line).arg (letter).arg (m.captured (2));
            }
            return false;
         }
         rest.replace (m.captured (0), QString ());
      }
      if (!rest.trimmed ().isEmpty () && !rest.trimmed ().startsWith (QLatin1Char ('$'))) {
         if (problem) {
            *problem = T ("line %1, “%2”: GRBL would not understand it").arg (n).arg (line);
         }
         return false;
      }
   }
   return true;
}

QString GrblLink::stateText (const QString &grbl)
{
   static const std::pair<const char *, const char *> names[] = {
      {"Idle", "Idle"}, {"Run", "Cutting"}, {"Hold", "Paused"}, {"Jog", "Moving by hand"}, {"Alarm", "Alarm"},
      {"Door", "Door open"}, {"Check", "Checking the program"}, {"Home", "Homing"}, {"Sleep", "Sleeping"},
   };
   for (const auto &n : names) {
      if (grbl == QLatin1String (n.first)) {
         return T (n.second);
      }
   }
   return grbl;
}

QString GrblLink::explain (const QString &code)
{
   static const std::pair<const char *, const char *> errors[] = {
      {"error:1", "a code letter is missing"},
      {"error:2", "badly written number"},
      {"error:9", "the machine is in alarm: press Unlock or Go to origin"},
      {"error:20", "a code GRBL does not know (is the postprocessor for another control?)"},
      {"error:22", "the feed rate F is missing"},
      {"error:24", "two codes using the same axis on the same line"},
      {"error:33", "the arc cannot be drawn with those values"},
      {"ALARM:1", "limit switch: the machine touched a limit"},
      {"ALARM:2", "the command takes the machine out of its working area"},
      {"ALARM:3", "it was reset in the middle of a move: the position may have been lost"},
      {"ALARM:9", "did not find the origin (homing)"},
   };
   for (const auto &e : errors) {
      if (code.startsWith (QLatin1String (e.first))) {
         return T (e.second);
      }
   }
   return QString ();
}

bool GrblLink::send (const QString &program, QString *error)
{
   if (!isConnected ()) {
      if (error) {
         *error = T ("No machine is connected");
      }
      return false;
   }
   if (streaming_) {
      if (error) {
         *error = T ("The machine is already working");
      }
      return false;
   }
   lines_ = prepare (program);
   if (lines_.isEmpty ()) {
      if (error) {
         *error = T ("The program is empty");
      }
      return false;
   }
   // Which sheet each line is on: a new one after every M0.
   sheetOf_.assign (static_cast<size_t> (lines_.size ()), 0);
   int sheet = 0;
   static const QRegularExpression pause (QStringLiteral ("(^|\\s)M0?0(\\s|$)"));
   for (int i = 0; i < lines_.size (); ++i) {
      sheetOf_[static_cast<size_t> (i)] = sheet;
      if (pause.match (lines_[i]).hasMatch ()) {
         ++sheet;
      }
   }
   {
      nestalis::ProgramReader::Options options;
      options.rapid = rapid_;
      timing_ = nestalis::ProgramReader::read (lines_.join (QLatin1Char ('\n')).toStdString (), options);
      matched_ = 0;
      machineTime_ = 0.0;
   }
   sent_ = acked_ = 0;
   inFlight_.clear ();
   inFlightBytes_ = 0;
   waiting_ = false;
   streaming_ = true;
   emit log (T ("Sending %1 lines (with character-counting flow control)").arg (lines_.size ()), 2);
   emit progress (0, total ());
   sendNext ();
   return true;
}

int GrblLink::sheets () const
{
   if (!timing_.moves.empty ()) {
      return timing_.sheets;
   }
   return sheetOf_.empty () ? 0 : sheetOf_.back () + 1;
}

bool GrblLink::atSheetChange () const
{
   const auto &moves = timing_.moves;
   if (!streaming_ || state_ != QLatin1String ("Hold") || matched_ >= moves.size ()) {
      return false;
   }
   const auto &m = moves[matched_];
   const bool lastOfSheet = matched_ + 1 == moves.size () || moves[matched_ + 1].sheet != m.sheet;
   return lastOfSheet && m.sheet + 1 < timing_.sheets && std::hypot (position_.x () - m.to.x, position_.y () - m.to.y) < 0.5;
}

void GrblLink::track ()
{
   const auto &moves = timing_.moves;
   if (!streaming_ || moves.empty ()) {
      return;
   }
   // From the move it was on, onwards, up to the last line GRBL has taken: the first move that
   // passes through the position (the earliest, where the path comes back on itself).
   double bestD = 1e18, bestT = machineTime_;
   size_t best = matched_;
   for (size_t i = matched_; i < moves.size () && i < matched_ + 4000; ++i) {
      const auto &m = moves[i];
      if (i > matched_ && m.line >= acked_) {
         break;
      }
      const std::vector<nestalis::CutPoint> pts = m.points ();
      double along = 0.0, total = 0.0;
      for (size_t k = 1; k < pts.size (); ++k) {
         total += std::hypot (pts[k].x - pts[k - 1].x, pts[k].y - pts[k - 1].y);
      }
      double d = 1e18, at = 0.0;
      for (size_t k = 1; k < pts.size (); ++k) {
         const double ax = pts[k - 1].x, ay = pts[k - 1].y, bx = pts[k].x, by = pts[k].y;
         const double len = std::hypot (bx - ax, by - ay);
         const double f = len > 0 ? std::clamp (((position_.x () - ax) * (bx - ax) + (position_.y () - ay) * (by - ay)) / (len * len), 0.0, 1.0) : 0.0;
         const double dd = std::hypot (position_.x () - (ax + (bx - ax) * f), position_.y () - (ay + (by - ay) * f));
         if (dd < d) {
            d = dd;
            at = along + f * len;
         }
         along += len;
      }
      if (d < bestD - 1e-6) {
         bestD = d;
         best = i;
         bestT = m.t0 + (total > 0 ? at / total : 1.0) * (m.t1 - m.t0);
      }
      if (d < 1e-3) {
         break;
      }
   }
   if (bestD < 2.0) {
      matched_ = best;
      machineTime_ = std::max (machineTime_, bestT);
   }
}

int GrblLink::sheet () const
{
   if (!timing_.moves.empty () && matched_ < timing_.moves.size ()) {
      return timing_.moves[matched_].sheet;
   }
   if (sheetOf_.empty ()) {
      return 0;
   }
   return sheetOf_[static_cast<size_t> (std::clamp (acked_, 0, static_cast<int> (sheetOf_.size ()) - 1))];
}

void GrblLink::sendNext ()
{
   if (!streaming_ || !transport_) {
      return;
   }
   // Character counting: GRBL's serial buffer holds 128 bytes; keep it as full as it can be.
   QByteArray batch;
   while (sent_ < lines_.size ()) {
      const QByteArray line = lines_[sent_].toLatin1 () + '\n';
      if (!inFlight_.empty () && inFlightBytes_ + line.size () > 127) {
         break;
      }
      inFlight_.push_back (line.size ());
      inFlightBytes_ += line.size ();
      batch += line;
      ++sent_;
   }
   if (!batch.isEmpty ()) {
      transport_->write (batch);
   }
}

void GrblLink::raw (const QByteArray &bytes)
{
   if (transport_) {
      transport_->write (bytes);
   }
}

void GrblLink::pause ()
{
   raw ("!");
   emit log (T ("Pause (!)"), 2);
}

void GrblLink::resume ()
{
   raw ("~");
   emit log (T ("Resume (~)"), 2);
}

void GrblLink::stop ()
{
   raw (QByteArray (1, 0x18));
   const bool was = streaming_;
   streaming_ = false;
   waiting_ = false;
   inFlight_.clear ();
   inFlightBytes_ = 0;
   emit log (T ("Stop (GRBL reset)"), 2);
   if (was) {
      emit finished (false, T ("Job stopped at line %1 of %2").arg (acked_).arg (lines_.size ()));
   }
}

void GrblLink::home ()
{
   command (QStringLiteral ("$H"));
}

void GrblLink::unlock ()
{
   command (QStringLiteral ("$X"));
}

void GrblLink::command (const QString &line)
{
   if (!transport_ || line.trimmed ().isEmpty ()) {
      return;
   }
   emit log (line.trimmed (), 0);
   transport_->write (line.trimmed ().toLatin1 () + '\n');
}

void GrblLink::onData (const QByteArray &data)
{
   buffer_ += data;
   int end;
   while ((end = buffer_.indexOf ('\n')) >= 0) {
      const QString line = QString::fromLatin1 (buffer_.left (end)).trimmed ();
      buffer_.remove (0, end + 1);
      if (!line.isEmpty ()) {
         onLine (line);
      }
   }
}

void GrblLink::onLine (const QString &line)
{
   if (line.startsWith (QLatin1Char ('<'))) {
      // <Run|MPos:1.000,2.000,0.000|FS:500,0>
      const QStringList fields = line.mid (1, line.size () - 2).split (QLatin1Char ('|'));
      QString state = fields.value (0);
      state = state.section (QLatin1Char (':'), 0, 0);
      for (const QString &f : fields) {
         if (f.startsWith (QLatin1String ("MPos:")) || f.startsWith (QLatin1String ("WPos:"))) {
            const QStringList xyz = f.mid (5).split (QLatin1Char (','));
            const QPointF p (xyz.value (0).toDouble (), xyz.value (1).toDouble ());
            if (p != position_) {
               position_ = p;
               track ();
               emit positionChanged (p);
            }
         }
      }
      if (state != state_) {
         state_ = state;
         emit stateChanged (state_);
      }
      // Finished: everything acknowledged and the machine back at rest.
      if (streaming_ && acked_ >= lines_.size () && state_ == QLatin1String ("Idle")) {
         streaming_ = false;
         emit log (T ("Job finished"), 2);
         emit finished (true, T ("Job finished: %1 lines").arg (lines_.size ()));
      }
      return;
   }
   const bool ack = line == QLatin1String ("ok");
   if (!(ack && streaming_ && !inFlight_.empty ())) {
      emit log (line, 1); // the ok of every streamed line would only flood the console
   }
   if (ack) {
      if (streaming_ && !inFlight_.empty ()) {
         inFlightBytes_ -= inFlight_.front ();
         inFlight_.pop_front ();
         ++acked_;
         emit progress (acked_, total ());
         sendNext ();
      }
      return;
   }
   if (line.startsWith (QLatin1String ("error:")) || line.startsWith (QLatin1String ("ALARM:"))) {
      const QString why = explain (line);
      if (streaming_) {
         streaming_ = false;
         waiting_ = false;
         const int bad = acked_; // the oldest line in flight is the one refused
         const QString message = T ("The machine stopped at line %1 (“%2”): %3%4")
                                       .arg (bad + 1)
                                       .arg (lines_.value (bad))
                                       .arg (line)
                                       .arg (why.isEmpty () ? QString () : T (", ") + why);
         emit log (message, 2);
         emit finished (false, message);
      } else if (!why.isEmpty ()) {
         emit log (why, 2);
      }
      if (line.startsWith (QLatin1String ("ALARM:"))) {
         state_ = QStringLiteral ("Alarm");
         emit stateChanged (state_);
      }
      return;
   }
   if (line.startsWith (QLatin1String ("Grbl "))) {
      emit log (T ("The machine answers: %1").arg (line), 2);
   }
}
