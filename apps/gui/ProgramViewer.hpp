#pragma once
#include "nestalis/ProgramReader.hpp"

#include <QDialog>
#include <QPixmap>
#include <QSizeF>

#include <functional>

class QComboBox;
class QLabel;
class QListWidget;
class QPlainTextEdit;
class QPushButton;
class QSlider;
class QTimer;

/**
 * Draws a CNC program read back by nestalis::ProgramReader: rapids dashed, cuts, engraving,
 * micro-joints and pierces, sheet by sheet (a program stop starts the next sheet), with the head
 * where it is at a given time. Wheel to zoom, drag to pan, double click to fit, click on a move
 * to select it.
 */
class ProgramCanvas : public QWidget
{
   Q_OBJECT

public:
   explicit ProgramCanvas (QWidget *parent = nullptr);
   /// Not owned: must live as long as it is shown.
   void setProgram (const nestalis::ProgramReader::Result *program);
   /// -1: every sheet, side by side.
   void setSheet (int sheet);
   int sheet () const { return sheet_; }
   void setTime (double seconds);
   void setSelected (int move);
   int selected () const { return selected_; }
   void fit ();
   /// The move nearest to a point of the widget, within a few pixels, or -1.
   int moveAt (const QPointF &widgetPos) const;

signals:
   void moveClicked (int move);

protected:
   void paintEvent (QPaintEvent *event) override;
   void resizeEvent (QResizeEvent *event) override;
   void wheelEvent (QWheelEvent *event) override;
   void mousePressEvent (QMouseEvent *event) override;
   void mouseMoveEvent (QMouseEvent *event) override;
   void mouseReleaseEvent (QMouseEvent *event) override;
   void mouseDoubleClickEvent (QMouseEvent *event) override;

private:
   bool shows (int sheet) const { return sheet_ < 0 || sheet == sheet_; }
   QPointF offset (int sheet) const; ///< where a sheet is drawn, in mm
   QTransform transform (int sheet) const; ///< mm of that sheet -> widget pixels
   void invalidate ();
   void drawMove (QPainter &p, int index, bool bright) const;
   QRectF frame (int sheet) const; ///< what the sheet cuts, with the origin, in its own mm

   const nestalis::ProgramReader::Result *program_ {nullptr};
   std::vector<QPolygonF> shapes_; ///< each move as a polyline, in mm
   int sheet_ {-1};
   double time_ {0.0};
   int selected_ {-1};
   double scale_ {1.0}; ///< pixels per mm
   QPointF pan_; ///< where mm (0, 0) of the first sheet is, in pixels
   double cellW_ {1.0}, cellH_ {1.0}, gap_ {0.0};
   int cols_ {1};
   // Cached drawings: everything dim, and what has been played so far, bright.
   QPixmap base_, played_;
   bool baseValid_ {false};
   int playedUpTo_ {0}; ///< moves already drawn into played_
   QPointF panOfPixmaps_; ///< pan_ when the pixmaps were drawn (they move while dragging)
   QPoint press_;
   QPointF pressPan_;
   bool dragging_ {false};
   bool userView_ {false}; ///< zoomed or panned by hand: a resize does not fit again
};

/**
 * CNC program viewer: opens any program (G-code of the usual controls, or HP-GL) or the one this
 * job would produce, draws it, gives its lengths, pierces and estimated time, lists what it does
 * not understand, plays it back, and links each line of the code with its move on the drawing.
 * From here a program can also be sent to the machine.
 */
class ProgramViewer : public QDialog
{
   Q_OBJECT

public:
   struct Hooks {
      /// The program of the current job with the machine's postprocessor: text and a file name.
      std::function<std::pair<QString, QString> ()> jobProgram;
      /// Sends a program to the machine (through the connection window). Returns false and says why.
      std::function<bool (const QString &text, const QString &name, QString *error)> send;
      std::function<double ()> rapid; ///< travel speed of the machine, mm/min
      std::function<QSizeF ()> sheet; ///< the sheet of the job, mm (empty: unknown)
      /// How to read programs: the codes of the machine's postprocessor (its own beam codes, arcs, ESSI units).
      std::function<nestalis::ProgramReader::Options ()> reading;
   };
   explicit ProgramViewer (Hooks hooks, QWidget *parent = nullptr);

   /// Reads a program from a file. False and the reason if it cannot be read.
   bool openFile (const QString &path, QString *error = nullptr);
   /// Shows a program given as text.
   void showProgram (const QString &text, const QString &name);
   /// The program of the current job (Hooks::jobProgram).
   bool showJob ();
   /// Sends the program shown to the machine (Hooks::send).
   bool send (QString *error);

   const nestalis::ProgramReader::Result &result () const { return result_; }
   QString name () const { return name_; }
   QString summaryText () const;
   ProgramCanvas *canvas () const { return canvas_; }
   void setTime (double seconds);
   double time () const { return time_; }
   void play (bool on);
   bool playing () const;
   void setSpeed (double times);
   /// Selects the move that a line of the program makes (or the first one after it).
   void selectLine (int line);
   int currentLine () const;

private:
   void read ();
   void updateSummary ();
   void highlightLine (int line, bool centre);
   void selectMove (int move);
   void tick ();

   Hooks hooks_;
   QString text_;
   QString name_;
   nestalis::ProgramReader::Result result_;
   double time_ {0.0};
   double speed_ {10.0};
   bool followCode_ {true};
   bool syncing_ {false};
   int shownLine_ {-1};
   ProgramCanvas *canvas_ {nullptr};
   QLabel *title_ {nullptr};
   QLabel *summary_ {nullptr};
   QListWidget *warnings_ {nullptr};
   QPlainTextEdit *code_ {nullptr};
   QComboBox *sheets_ {nullptr};
   QPushButton *playButton_ {nullptr};
   QSlider *slider_ {nullptr};
   QLabel *clock_ {nullptr};
   QComboBox *speedBox_ {nullptr};
   QPushButton *sendButton_ {nullptr};
   QPushButton *jobButton_ {nullptr};
   QTimer *timer_ {nullptr};
   qint64 lastTick_ {0};
};
