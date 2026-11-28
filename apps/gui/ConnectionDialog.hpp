#pragma once
#include <QDialog>

#include <functional>
#include <vector>

class GrblLink;
class QComboBox;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QProgressBar;
class QPushButton;
class QSpinBox;
class QStackedWidget;

/**
 * Connection with a real machine. Four ways:
 *  - the machine's folder (a network share, or a USB stick): "Enviar" writes the programs there,
 *    with the postprocessor of the machine, for its control to load;
 *  - serial port (USB) and network (TCP: ESP3D, grblHAL...), for controls that speak GRBL: the
 *    job is streamed line by line, with pause, resume, stop, homing and unlock, while the view
 *    shows where the machine really is;
 *  - the virtual machine: a GRBL inside the program, to try all of it without hardware;
 *  - DNC over a serial cable, for industrial controls: the whole program, with XON/XOFF.
 * It stays open beside the window (not modal).
 */
class ConnectionDialog : public QDialog
{
   Q_OBJECT

public:
   struct Hooks {
      std::function<QString ()> program; ///< the whole job, one program (M0 between sheets)
      std::function<QStringList (const QString &folder, QString *error)> writeToFolder; ///< returns the files written
      std::function<QString ()> postName;
      std::function<bool ()> postSpeaksGrbl;
      std::function<void ()> useGrblPost;
   };
   ConnectionDialog (GrblLink *link, Hooks hooks, QWidget *parent = nullptr);

   enum Mode { Folder, Serial, Network, Virtual, Dnc };
   void setMode (Mode mode);
   Mode mode () const;
   void setFolder (const QString &path);
   void setNetwork (const QString &host, int port);
   void setSerial (const QString &port, int baud);
   void setVirtualSpeed (double times);
   /// DNC: port, speed, framing ("8N1", "7E2"...) and whether to wait for the control's XON.
   void setDnc (const QString &port, int baud, const QString &framing, bool waitForRequest);
   class DncLink *dncLink () const { return dnc_; }
   /// Connects (or, for the folder, checks it). Returns false and says why.
   bool connectNow ();
   /// Sends the job: streams it, or writes it into the folder.
   bool sendJob ();
   /// Sends a given program as it is (from the program viewer): into the folder as `fileName`, or
   /// streamed to a connected GRBL. False and the reason otherwise.
   bool sendProgram (const QString &text, const QString &fileName, QString *error);
   /// "Sheet 2 of 5 · 12 min left": where the job being sent is.
   QString jobText () const;
   QString consoleText () const;

private:
   void updateState ();
   void append (const QString &text, int kind);
   void refreshPorts ();
   void remember () const;
   void updateJob ();

   GrblLink *link_;
   class DncLink *dnc_ {nullptr};
   QComboBox *dncPort_ {nullptr};
   QComboBox *dncBaud_ {nullptr};
   QComboBox *dncFraming_ {nullptr};
   class QCheckBox *dncPercent_ {nullptr};
   class QCheckBox *dncWait_ {nullptr};
   Hooks hooks_;
   QComboBox *mode_ {nullptr};
   QStackedWidget *pages_ {nullptr};
   QLineEdit *folder_ {nullptr};
   QComboBox *port_ {nullptr};
   QComboBox *baud_ {nullptr};
   QLineEdit *host_ {nullptr};
   QSpinBox *tcpPort_ {nullptr};
   QComboBox *virtualSpeed_ {nullptr};
   QPushButton *connect_ {nullptr};
   QLabel *state_ {nullptr};
   QLabel *position_ {nullptr};
   QLabel *postNote_ {nullptr};
   QPushButton *usePost_ {nullptr};
   QProgressBar *progress_ {nullptr};
   QLabel *job_ {nullptr}; ///< sheet and time left
   double jobSeconds_ {0.0}; ///< of the last job sent
   QPushButton *send_ {nullptr};
   QPushButton *pause_ {nullptr};
   QPushButton *resume_ {nullptr};
   QPushButton *stop_ {nullptr};
   QPushButton *home_ {nullptr};
   QPushButton *unlock_ {nullptr};
   QPlainTextEdit *console_ {nullptr};
   QLineEdit *command_ {nullptr};
   QStringList pending_; ///< console lines waiting to be shown (flushed ten times a second)
   class QTimer *flush_ {nullptr};
};
