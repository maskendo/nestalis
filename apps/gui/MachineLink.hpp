#pragma once
#include "nestalis/ProgramReader.hpp"

#include <QElapsedTimer>
#include <QObject>
#include <QPointF>
#include <QStringList>

#include <algorithm>
#include <deque>
#include <memory>
#include <vector>

class QTcpSocket;
class QTimer;
class QSocketNotifier;

/**
 * A byte channel to a machine: a serial port (USB), a TCP connection (WiFi/Ethernet boards
 * such as ESP3D or grblHAL), or the built-in virtual machine.
 */
class Transport : public QObject
{
   Q_OBJECT

public:
   using QObject::QObject;
   ~Transport () override = default;
   virtual bool open (QString *error) = 0;
   virtual void close () = 0;
   virtual bool isOpen () const = 0;
   virtual void write (const QByteArray &data) = 0;
   virtual QString describe () const = 0;

signals:
   void received (const QByteArray &data);
   void lost (const QString &why);
};

/// Serial port with the system's own API (termios on Linux, the Win32 comm API on Windows).
class SerialTransport : public Transport
{
   Q_OBJECT

public:
   SerialTransport (const QString &port, int baud, QObject *parent = nullptr);
   ~SerialTransport () override;
   bool open (QString *error) override;
   void close () override;
   bool isOpen () const override;
   void write (const QByteArray &data) override;
   QString describe () const override;
   /// Serial ports of this computer (COM3..., /dev/ttyUSB0...).
   static QStringList ports ();
   /// Data bits (7 or 8), parity ('N', 'E', 'O') and stop bits (1 or 2): 8N1 by default; old
   /// industrial controls often want 7E2. Before open ().
   void setFraming (int dataBits, char parity, int stopBits);

private:
   void poll ();
   QString port_;
   int baud_;
   int dataBits_ {8};
   char parity_ {'N'};
   int stopBits_ {1};
   QTimer *timer_ {nullptr};
#ifdef _WIN32
   void *handle_ {nullptr};
#else
   int fd_ {-1};
#endif
};

class TcpTransport : public Transport
{
   Q_OBJECT

public:
   TcpTransport (const QString &host, int port, QObject *parent = nullptr);
   bool open (QString *error) override;
   void close () override;
   bool isOpen () const override;
   void write (const QByteArray &data) override;
   QString describe () const override;

private:
   QString host_;
   int port_;
   QTcpSocket *socket_ {nullptr};
};

/**
 * A GRBL 1.1 machine inside the program, to try the whole connection without hardware: it
 * answers like the real firmware (banner, ok / error:N, status reports, M0 holds, feed hold,
 * cycle start, reset, homing), moves at the programmed feeds and reports where it is.
 */
class VirtualGrbl : public Transport
{
   Q_OBJECT

public:
   explicit VirtualGrbl (QObject *parent = nullptr);
   bool open (QString *error) override;
   void close () override;
   bool isOpen () const override { return open_; }
   void write (const QByteArray &data) override;
   QString describe () const override;
   /// How much faster than real time it moves (1 = real time).
   void setSpeedup (double times) { speedup_ = times; }
   QPointF position () const { return pos_; }
   int linesReceived () const { return lines_; }

private:
   struct Block {
      enum Kind { Move, Dwell, Hold } kind;
      QPointF to;
      double seconds;
      double feed;
   };
   void line (const QByteArray &text);
   void tick ();
   void reply (const QByteArray &text);
   void flush (); ///< sends the answers gathered since the last tick
   QByteArray outgoing_; ///< answers, sent at the next tick like a real line would
   bool open_ {false};
   QByteArray input_;
   std::deque<Block> queue_;
   std::deque<QByteArray> waiting_; ///< lines received while the planner was full
   QPointF pos_, from_;
   double done_ {0.0}; ///< seconds into the block under way
   double feed_ {1000.0};
   bool absolute_ {true};
   bool held_ {false}; ///< feed hold (!) or M0
   bool alarm_ {false};
   int lines_ {0};
   double speedup_ {50.0};
   QTimer *timer_ {nullptr};
   QElapsedTimer clock_; ///< the real time between ticks (Windows timers are coarse)
};

/**
 * DNC over a serial cable, as industrial controls (Fanuc, Siemens, Heidenhain, plasma tables...)
 * take a program: the whole file, as text, with software flow control. The control stops the
 * sender with XOFF (DC3, 0x13) when its buffer is full and lets it go on with XON (DC1, 0x11);
 * many of them also ask for the program with an XON once the operator has pressed READ/LEER.
 * The program is sent paced to the line's speed, with "%" at both ends and CR LF if wanted.
 */
class DncLink : public QObject
{
   Q_OBJECT

public:
   explicit DncLink (QObject *parent = nullptr);
   ~DncLink () override;
   bool connectTo (Transport *transport, QString *error); ///< takes the transport
   void disconnectFrom ();
   bool isConnected () const;
   QString describe () const;

   struct Options {
      int baud {9600}; ///< to pace the sending
      bool percent {true}; ///< "%" at the start and the end
      bool crlf {true}; ///< CR LF at the end of each line
      bool waitForRequest {false}; ///< start when the control sends XON
   };
   void setOptions (const Options &options) { options_ = options; }
   const Options &options () const { return options_; }

   bool send (const QString &program, QString *error = nullptr);
   void cancel ();
   bool sending () const { return sending_; }
   bool held () const { return held_; } ///< the control said XOFF
   bool waitingForRequest () const { return sending_ && !started_; }
   int sentBytes () const { return sent_; }
   int totalBytes () const { return static_cast<int> (data_.size ()); }

   /// The program as it goes down the cable: plain ASCII (accents dropped), "%" at both ends
   /// if asked and not there, the line ends chosen.
   static QByteArray prepare (const QString &program, bool percent, bool crlf);

signals:
   void connectedChanged (bool on);
   void stateChanged ();
   void progress (int sent, int total);
   void finished (bool ok, const QString &message);
   void log (const QString &text);

private:
   void onData (const QByteArray &data);
   void pump ();

   Transport *transport_ {nullptr};
   Options options_;
   QByteArray data_;
   int sent_ {0};
   bool sending_ {false};
   bool started_ {false};
   bool held_ {false};
   QTimer *timer_ {nullptr};
   qint64 lastPump_ {0};
};

/**
 * Talks GRBL to a machine through a Transport: streams a program with character counting (as
 * many lines in flight as fit in GRBL's 128-byte receive buffer, each "ok" freeing the oldest),
 * polls the state and position five times a second, and offers the usual controls (feed hold,
 * cycle start, soft reset, homing, unlock).
 */
class GrblLink : public QObject
{
   Q_OBJECT

public:
   explicit GrblLink (QObject *parent = nullptr);
   ~GrblLink () override;

   bool connectTo (Transport *transport, QString *error); ///< takes the transport
   void disconnectFrom ();
   bool isConnected () const;
   QString describe () const;

   /// Streams a program. Comments, blank lines and "%" are left out (GRBL does not take them).
   bool send (const QString &program, QString *error = nullptr);
   bool streaming () const { return streaming_; }
   void pause (); ///< feed hold (!)
   void resume (); ///< cycle start (~): also continues after an M0
   void stop (); ///< soft reset (Ctrl-X): stops at once, the job is dropped
   void home (); ///< $H
   void unlock (); ///< $X
   void command (const QString &line); ///< any line, typed by the user

   QString state () const { return state_; }
   QPointF position () const { return position_; }
   int acknowledged () const { return acked_; }
   int total () const { return static_cast<int> (lines_.size ()); }
   /// Sheet the machine is on (the program has M0 between sheets): found by its real position
   /// on the program's path, as GRBL acknowledges lines when they enter its planner, well before
   /// the machine gets to them.
   int sheet () const;
   /// How many sheets the program being sent has (M0 between them).
   int sheets () const;
   /// Seconds of machine time the program takes, and how far the machine is into it (by its
   /// position on the path, with the travel speed set by setRapid).
   double jobSeconds () const { return timing_.seconds; }
   double jobTime () const { return machineTime_; }
   double timeLeft () const { return std::max (0.0, timing_.seconds - machineTime_); }
   /// Stopped at a sheet change: everything of a sheet done, waiting (M0) for the next one.
   bool atSheetChange () const;
   void setRapid (double mmPerMinute) { rapid_ = mmPerMinute; }
   /// The lines being sent (comments and blank lines left out).
   const QStringList &programLines () const { return lines_; }

   /// Lines as GRBL will get them (no comments, no blank lines).
   static QStringList prepare (const QString &program);
   /// Would GRBL take this program? If not, `problem` says the first line it would refuse.
   static bool accepts (const QString &program, QString *problem = nullptr);
   /// GRBL's state (Idle, Run, Hold...) in Spanish.
   static QString stateText (const QString &state);
   /// What an error:N or ALARM:N of GRBL means, in Spanish.
   static QString explain (const QString &code);

signals:
   void connectedChanged (bool on);
   void stateChanged (const QString &state);
   void positionChanged (const QPointF &mm);
   void progress (int done, int total);
   /// kind: 0 sent, 1 received, 2 note. While streaming, the lines sent and their "ok" are
   /// summed up rather than logged one by one.
   void log (const QString &text, int kind);
   void finished (bool ok, const QString &message);

private:
   void onData (const QByteArray &data);
   void onLine (const QString &line);
   void sendNext ();
   void raw (const QByteArray &bytes);
   void track (); ///< finds the machine's position on the program's path

   Transport *transport_ {nullptr};
   QByteArray buffer_;
   QStringList lines_;
   std::vector<int> sheetOf_;
   nestalis::ProgramReader::Result timing_; ///< the program being sent, read back: moves and times
   size_t matched_ {0}; ///< the move the machine is on
   double machineTime_ {0.0};
   double rapid_ {20000.0};
   int sent_ {0};
   int acked_ {0};
   std::deque<int> inFlight_; ///< bytes of each line sent and not yet acknowledged
   int inFlightBytes_ {0};
   bool waiting_ {false}; ///< a command typed by the user is waiting for its answer
   bool streaming_ {false};
   QString state_ {QStringLiteral ("Desconectada")};
   QPointF position_;
   QTimer *poll_ {nullptr};
};
