#include "ProgramViewer.hpp"
#include "FileDialogs.hpp"
#include "HelpDialog.hpp"
#include "I18n.hpp"
#include "Theme.hpp"

#include <QComboBox>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFontDatabase>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QLocale>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QSlider>
#include <QSplitter>
#include <QTextBlock>
#include <QTextDocument>
#include <QTimer>
#include <QVBoxLayout>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>

using nestalis::ProgramMove;
using nestalis::ProgramReader;

namespace
{
QString T (const char *text)
{
   return I18n::text (text); // in the language of the interface
}

QString clockText (double seconds)
{
   const long s = std::lround (std::max (0.0, seconds));
   if (s >= 3600) {
      return QStringLiteral ("%1:%2:%3").arg (s / 3600).arg ((s / 60) % 60, 2, 10, QLatin1Char ('0')).arg (s % 60, 2, 10, QLatin1Char ('0'));
   }
   return QStringLiteral ("%1:%2").arg (s / 60).arg (s % 60, 2, 10, QLatin1Char ('0'));
}

QString duration (double seconds)
{
   const long s = std::lround (std::max (0.0, seconds));
   if (s < 60) {
      return T ("%1 s").arg (s);
   }
   if (s < 3600) {
      return s % 60 ? T ("%1 min %2 s").arg (s / 60).arg (s % 60) : T ("%1 min").arg (s / 60);
   }
   return T ("%1 h %2 min").arg (s / 3600).arg ((s / 60) % 60);
}

QString metres (double mm)
{
   const QLocale loc;
   return mm >= 1000.0 ? T ("%1 m").arg (loc.toString (mm / 1000.0, 'f', 1)) : T ("%1 mm").arg (loc.toString (mm, 'f', 0));
}

const QColor kMark (56, 189, 248);

QColor colourOf (ProgramMove::Kind kind)
{
   const auto &c = Theme::colors ();
   switch (kind) {
   case ProgramMove::Cut: return c.accent;
   case ProgramMove::Mark: return kMark;
   case ProgramMove::Bridge: return c.success;
   case ProgramMove::Rapid: break;
   }
   return c.warning;
}

/// A warning of the program reader ("line 7: G73 is unknown: …", in English) in the language of
/// the interface, and the line it is about (from 0), or -1.
QString warningText (const std::string &warning, int *lineOut = nullptr)
{
   const QString w = QString::fromStdString (warning);
   static const QRegularExpression head (QStringLiteral ("^line (\\d+): (.*)$"));
   const auto m = head.match (w);
   if (!m.hasMatch ()) {
      if (lineOut) {
         *lineOut = -1;
      }
      return w;
   }
   const int line = m.captured (1).toInt ();
   if (lineOut) {
      *lineOut = line - 1;
   }
   QString rest = m.captured (2);
   // The reader's messages, with what changes in them taken out to translate the rest.
   struct Rule {
      const char *pattern;
      const char *text;
   };
   static const Rule rules[] = {
      {"^“(.*)” is not understood$", "“%1” is not understood"},
      {"^(\\S+) is unknown: it has been ignored$", "%1 is unknown: it has been ignored"},
      {"^the (\\S+) axis is not drawn$", "the %1 axis is not drawn"},
      {"^the letter (\\S+) is not known$", "the letter %1 is not known"},
      {"^the arc does not fit with that radius$", "the arc does not fit with that radius"},
      {"^the arc starts (\\S+) mm from the centre and ends at (\\S+) mm$", "the arc starts %1 mm from the centre and ends at %2 mm"},
      {"^(\\S+) is unknown in HP-GL$", "%1 is unknown in HP-GL"},
      {"^(\\S+) with an odd number of coordinates$", "%1 with an odd number of coordinates"},
   };
   for (const Rule &r : rules) {
      const QRegularExpression re (QString::fromUtf8 (r.pattern));
      const auto mm = re.match (rest);
      if (mm.hasMatch ()) {
         QString t = T (r.text);
         for (int i = 1; i <= mm.lastCapturedIndex (); ++i) {
            t = t.arg (mm.captured (i));
         }
         rest = t;
         break;
      }
   }
   return T ("line %1: %2").arg (line).arg (rest);
}

/// The move under way at time t (the last one started), or -1 before the first.
int moveAtTime (const ProgramReader::Result &r, double t)
{
   const auto it = std::upper_bound (r.moves.begin (), r.moves.end (), t, [] (double time, const ProgramMove &m) { return time < m.t0; });
   return static_cast<int> (it - r.moves.begin ()) - 1;
}
} // namespace

// =========================================================================== canvas

ProgramCanvas::ProgramCanvas (QWidget *parent) : QWidget (parent)
{
   setMinimumSize (320, 240);
   setMouseTracking (false);
   setFocusPolicy (Qt::ClickFocus);
   setToolTip (T ("Wheel: zoom · drag: move · double click: see all · click on a stroke: its program line"));
}

void ProgramCanvas::setProgram (const ProgramReader::Result *program)
{
   program_ = program;
   shapes_.clear ();
   selected_ = -1;
   if (program_) {
      shapes_.reserve (program_->moves.size ());
      for (const ProgramMove &m : program_->moves) {
         QPolygonF poly;
         for (const auto &pt : m.points ()) {
            poly << QPointF (pt.x, pt.y);
         }
         shapes_.push_back (poly);
      }
      time_ = program_->seconds;
   }
   setSheet (-1);
}

void ProgramCanvas::setSheet (int sheet)
{
   sheet_ = program_ && sheet < program_->sheets ? sheet : -1;
   // Cells: the same size for every sheet, big enough for any, origin included.
   cellW_ = cellH_ = 100.0;
   if (program_ && !program_->bounds.empty) {
      const auto &b = program_->bounds;
      cellW_ = std::max (1.0, std::max (b.maxX, 0.0) - std::min (b.minX, 0.0));
      cellH_ = std::max (1.0, std::max (b.maxY, 0.0) - std::min (b.minY, 0.0));
   }
   gap_ = 0.08 * std::max (cellW_, cellH_);
   const int n = program_ ? program_->sheets : 1;
   cols_ = sheet_ >= 0 ? 1 : std::max (1, static_cast<int> (std::ceil (std::sqrt (static_cast<double> (n)))));
   userView_ = false;
   fit ();
}

QPointF ProgramCanvas::offset (int sheet) const
{
   double x0 = 0.0, y0 = 0.0;
   if (program_ && !program_->bounds.empty) {
      x0 = std::min (program_->bounds.minX, 0.0);
      y0 = std::min (program_->bounds.minY, 0.0);
   }
   if (sheet_ >= 0) {
      return QPointF (-x0, -y0);
   }
   const int col = sheet % cols_, row = sheet / cols_;
   return QPointF (col * (cellW_ + gap_) - x0, -row * (cellH_ + gap_ * 1.4) - y0);
}

QTransform ProgramCanvas::transform (int sheet) const
{
   const QPointF off = offset (sheet);
   QTransform t;
   t.translate (pan_.x (), pan_.y ());
   t.scale (scale_, -scale_);
   t.translate (off.x (), off.y ());
   return t;
}

QRectF ProgramCanvas::frame (int sheet) const
{
   if (!program_ || sheet >= static_cast<int> (program_->sheetBounds.size ()) || program_->sheetBounds[static_cast<size_t> (sheet)].empty) {
      return QRectF ();
   }
   const auto &b = program_->sheetBounds[static_cast<size_t> (sheet)];
   const double x0 = std::min (0.0, b.minX), y0 = std::min (0.0, b.minY);
   return QRectF (x0, y0, std::max (b.maxX, 0.0) - x0, std::max (b.maxY, 0.0) - y0);
}

void ProgramCanvas::fit ()
{
   const int n = program_ ? program_->sheets : 1;
   const int shown = sheet_ >= 0 ? 1 : n;
   if (sheet_ < 0) {
      // As many columns as make the sheets biggest in this window.
      double bestScale = 0.0;
      for (int cols = 1; cols <= n; ++cols) {
         const int rows = (n + cols - 1) / cols;
         const double w = cols * cellW_ + (cols - 1) * gap_, h = rows * cellH_ + (rows - 1) * gap_ * 1.4;
         const double sc = std::min ((width () - 72.0) / w, (height () - 90.0) / h);
         if (sc > bestScale * 1.0001) {
            bestScale = sc;
            cols_ = cols;
         }
      }
   }
   const int rows = (shown + cols_ - 1) / cols_;
   const int cols = std::min (cols_, shown);
   const double w = cols * cellW_ + (cols - 1) * gap_;
   const double h = rows * cellH_ + (rows - 1) * gap_ * 1.4;
   const double margin = 36.0;
   scale_ = std::max (1e-4, std::min ((width () - 2 * margin) / w, (height () - 2 * margin - 18.0) / h));
   // The first cell's bottom-left is (0, 0); the others go right and down.
   const double cx = w / 2.0, cy = cellH_ - h / 2.0;
   pan_ = QPointF (width () / 2.0 - scale_ * cx, (height () - 18.0) / 2.0 + scale_ * cy);
   invalidate ();
}

void ProgramCanvas::invalidate ()
{
   baseValid_ = false;
   update ();
}

void ProgramCanvas::setTime (double seconds)
{
   if (seconds < time_ - 1e-9) {
      playedUpTo_ = 0; // back in time: the bright layer starts again
      played_.fill (Qt::transparent);
   }
   time_ = seconds;
   update ();
}

void ProgramCanvas::setSelected (int move)
{
   selected_ = move;
   update ();
}

void ProgramCanvas::drawMove (QPainter &p, int index, bool bright) const
{
   const ProgramMove &m = program_->moves[static_cast<size_t> (index)];
   QColor colour = colourOf (m.kind);
   if (!bright) {
      colour.setAlphaF (m.kind == ProgramMove::Rapid ? 0.22 : 0.3);
   }
   QPen pen (colour, m.kind == ProgramMove::Cut ? (bright ? 1.7 : 1.3) : m.kind == ProgramMove::Mark ? 1.4 : 1.0);
   pen.setCosmetic (true);
   if (m.kind == ProgramMove::Rapid || m.kind == ProgramMove::Bridge) {
      pen.setDashPattern ({3.0, 3.0});
   }
   pen.setCapStyle (Qt::RoundCap);
   p.setPen (pen);
   p.drawPolyline (shapes_[static_cast<size_t> (index)]);
}

void ProgramCanvas::paintEvent (QPaintEvent *)
{
   QPainter p (this);
   const auto &c = Theme::colors ();
   p.fillRect (rect (), c.canvas);
   if (!program_ || program_->moves.empty ()) {
      p.setPen (c.muted);
      p.drawText (rect (), Qt::AlignCenter | Qt::TextWordWrap,
                  program_ && !program_->warnings.empty () ? T ("The program has no moves that can be drawn.")
                                                           : T ("Open a CNC program (G-code or HP-GL)\nor show this job’s program."));
      return;
   }
   const qreal dpr = devicePixelRatioF ();
   const QSize px = size () * dpr;
   const int n = static_cast<int> (program_->moves.size ());
   auto setSheetTransform = [&] (QPainter &q, int sheet) { q.setTransform (transform (sheet)); };

   if (!baseValid_ || base_.size () != px) {
      base_ = QPixmap (px);
      base_.setDevicePixelRatio (dpr);
      base_.fill (Qt::transparent);
      played_ = QPixmap (px);
      played_.setDevicePixelRatio (dpr);
      played_.fill (Qt::transparent);
      playedUpTo_ = 0;
      panOfPixmaps_ = pan_;
      QPainter b (&base_);
      b.setRenderHint (QPainter::Antialiasing);
      QFont small = font ();
      small.setPointSizeF (small.pointSizeF () * 0.9);
      b.setFont (small);
      for (int s = 0; s < program_->sheets; ++s) {
         if (!shows (s)) {
            continue;
         }
         // The sheet: what it cuts, from the origin, and the origin's axes.
         const QRectF f = frame (s);
         setSheetTransform (b, s);
         if (!f.isEmpty ()) {
            QPen border (c.sheetBorder, 1.0, Qt::DashLine);
            border.setCosmetic (true);
            b.setPen (border);
            b.setBrush (c.sheet);
            b.drawRect (f);
         }
         const QPointF origin = transform (s).map (QPointF (0, 0));
         b.resetTransform ();
         b.setPen (QPen (c.danger, 1.6));
         b.drawLine (origin, origin + QPointF (18, 0));
         b.setPen (QPen (c.success, 1.6));
         b.drawLine (origin, origin - QPointF (0, 18));
         b.setPen (c.muted);
         if (program_->sheets > 1 || !f.isEmpty ()) {
            const QPointF topLeft = transform (s).map (QPointF (f.isEmpty () ? 0.0 : f.left (), f.isEmpty () ? 0.0 : f.bottom ()));
            b.drawText (topLeft + QPointF (0, -6), program_->sheets > 1 ? T ("Sheet %1").arg (s + 1) : T ("Machine origin at the bottom left"));
         }
      }
      int sheet = -1;
      for (int i = 0; i < n; ++i) {
         const int s = program_->moves[static_cast<size_t> (i)].sheet;
         if (!shows (s)) {
            continue;
         }
         if (s != sheet) {
            setSheetTransform (b, s);
            sheet = s;
         }
         drawMove (b, i, false);
      }
      // Pierces: small red rings.
      b.setBrush (Qt::NoBrush);
      for (const auto &pierce : program_->pierces) {
         if (!shows (pierce.sheet)) {
            continue;
         }
         b.resetTransform ();
         const QPointF at = transform (pierce.sheet).map (QPointF (pierce.at.x, pierce.at.y));
         b.setPen (QPen (QColor (c.danger.red (), c.danger.green (), c.danger.blue (), 120), 1.1));
         b.drawEllipse (at, 2.0, 2.0);
      }
      baseValid_ = true;
   }
   const QPointF shift = pan_ - panOfPixmaps_;
   // What has been played: drawn once into its own layer, a little more each frame.
   if (!dragging_ && playedUpTo_ < n) {
      QPainter q (&played_);
      q.setRenderHint (QPainter::Antialiasing);
      int sheet = -1;
      while (playedUpTo_ < n && program_->moves[static_cast<size_t> (playedUpTo_)].t1 <= time_ + 1e-9) {
         const int s = program_->moves[static_cast<size_t> (playedUpTo_)].sheet;
         if (shows (s)) {
            if (s != sheet) {
               setSheetTransform (q, s);
               sheet = s;
            }
            drawMove (q, playedUpTo_, true);
         }
         ++playedUpTo_;
      }
   }
   p.drawPixmap (shift, base_);
   p.drawPixmap (shift, played_);
   p.setRenderHint (QPainter::Antialiasing);

   // The move under way, up to the head.
   const int current = moveAtTime (*program_, time_);
   if (current >= 0 && current < n && !dragging_) {
      const ProgramMove &m = program_->moves[static_cast<size_t> (current)];
      if (time_ < m.t1 && shows (m.sheet)) {
         QPolygonF part;
         const int steps = m.arc ? 16 : 1;
         for (int k = 0; k <= steps; ++k) {
            const auto pt = m.at (m.t0 + (time_ - m.t0) * k / steps);
            part << QPointF (pt.x, pt.y);
         }
         p.setTransform (transform (m.sheet));
         QPen pen (colourOf (m.kind), 1.8);
         pen.setCosmetic (true);
         p.setPen (pen);
         p.drawPolyline (part);
         p.resetTransform ();
      }
   }
   // The selected move.
   if (selected_ >= 0 && selected_ < n && shows (program_->moves[static_cast<size_t> (selected_)].sheet)) {
      const ProgramMove &m = program_->moves[static_cast<size_t> (selected_)];
      p.setTransform (transform (m.sheet));
      QPen pen (QColor (250, 204, 21), 4.0);
      pen.setCosmetic (true);
      pen.setCapStyle (Qt::RoundCap);
      p.setPen (pen);
      p.drawPolyline (shapes_[static_cast<size_t> (selected_)]);
      p.resetTransform ();
   }
   // The head.
   if (current >= 0 && time_ < program_->seconds - 1e-9) {
      const ProgramMove &m = program_->moves[static_cast<size_t> (current)];
      if (shows (m.sheet)) {
         const auto pt = m.at (std::min (time_, m.t1));
         const QPointF at = transform (m.sheet).map (QPointF (pt.x, pt.y));
         p.setPen (QPen (c.danger, 2.0));
         p.setBrush (QColor (c.danger.red (), c.danger.green (), c.danger.blue (), 50));
         p.drawEllipse (at, 7, 7);
         p.drawLine (at - QPointF (12, 0), at + QPointF (12, 0));
         p.drawLine (at - QPointF (0, 12), at + QPointF (0, 12));
      }
   }
   // Legend.
   struct Key {
      QString text;
      QColor colour;
      bool dashed;
   };
   const Key keys[] = {{T ("cut"), c.accent, false},
                       {T ("engraving"), kMark, false},
                       {T ("micro-joint"), c.success, true},
                       {T ("travel"), c.warning, true},
                       {T ("pierce"), c.danger, false}};
   double x = 12.0;
   const double y = height () - 12.0;
   for (const Key &k : keys) {
      QPen pen (k.colour, 2.0);
      if (k.dashed) {
         pen.setDashPattern ({2.0, 2.0});
      }
      p.setPen (pen);
      if (k.text == T ("pierce")) {
         p.setBrush (Qt::NoBrush);
         p.drawEllipse (QPointF (x + 8, y - 4), 3, 3);
      } else {
         p.drawLine (QPointF (x, y - 4), QPointF (x + 16, y - 4));
      }
      p.setPen (c.muted);
      p.drawText (QPointF (x + 22, y), k.text);
      x += 30 + fontMetrics ().horizontalAdvance (k.text);
   }
}

int ProgramCanvas::moveAt (const QPointF &pos) const
{
   if (!program_) {
      return -1;
   }
   int best = -1;
   double bestD = 7.0;
   for (size_t i = 0; i < shapes_.size (); ++i) {
      const ProgramMove &m = program_->moves[i];
      if (!shows (m.sheet)) {
         continue;
      }
      const QPolygonF screen = transform (m.sheet).map (shapes_[i]);
      for (int k = 1; k < screen.size (); ++k) {
         const QPointF a = screen[k - 1], b = screen[k];
         const QPointF ab = b - a;
         const double len2 = QPointF::dotProduct (ab, ab);
         const double t = len2 > 0 ? std::clamp (QPointF::dotProduct (pos - a, ab) / len2, 0.0, 1.0) : 0.0;
         const QPointF d = pos - (a + ab * t);
         double dist = std::hypot (d.x (), d.y ());
         if (m.kind == ProgramMove::Rapid) {
            dist += 2.0; // a cut over a rapid, when both are under the cursor
         }
         if (dist < bestD) {
            bestD = dist;
            best = static_cast<int> (i);
         }
      }
   }
   return best;
}

void ProgramCanvas::resizeEvent (QResizeEvent *)
{
   if (!userView_) {
      fit ();
   } else {
      invalidate ();
   }
}

void ProgramCanvas::wheelEvent (QWheelEvent *event)
{
   const double factor = std::pow (1.0015, event->angleDelta ().y ());
   const QPointF at = event->position ();
   scale_ *= factor;
   pan_ = at - (at - pan_) * factor;
   userView_ = true;
   invalidate ();
}

void ProgramCanvas::mousePressEvent (QMouseEvent *event)
{
   if (event->button () == Qt::LeftButton) {
      press_ = event->pos ();
      pressPan_ = pan_;
      dragging_ = false;
   }
}

void ProgramCanvas::mouseMoveEvent (QMouseEvent *event)
{
   if (!(event->buttons () & Qt::LeftButton)) {
      return;
   }
   if (!dragging_ && (event->pos () - press_).manhattanLength () > 4) {
      dragging_ = true;
      setCursor (Qt::ClosedHandCursor);
   }
   if (dragging_) {
      pan_ = pressPan_ + QPointF (event->pos () - press_);
      update ();
   }
}

void ProgramCanvas::mouseReleaseEvent (QMouseEvent *event)
{
   if (event->button () != Qt::LeftButton) {
      return;
   }
   if (dragging_) {
      dragging_ = false;
      userView_ = true;
      unsetCursor ();
      invalidate ();
      return;
   }
   const int m = moveAt (event->pos ());
   if (m >= 0) {
      setSelected (m);
      emit moveClicked (m);
   }
}

void ProgramCanvas::mouseDoubleClickEvent (QMouseEvent *)
{
   userView_ = false;
   fit ();
}

// =========================================================================== viewer

ProgramViewer::ProgramViewer (Hooks hooks, QWidget *parent) : QDialog (parent), hooks_ (std::move (hooks))
{
   setWindowTitle (T ("CNC program viewer"));
   setAttribute (Qt::WA_DeleteOnClose, false);
   resize (1240, 780);
   auto *root = new QVBoxLayout (this);

   auto *top = new QHBoxLayout;
   title_ = new QLabel;
   title_->setTextFormat (Qt::RichText);
   top->addWidget (title_, 1);
   auto *open = new QPushButton (T ("Open…"));
   Theme::setIcon (open, QStringLiteral ("open"));
   open->setToolTip (T ("Open a program: .nc, .gcode, .ngc, .tap, .mpf, .txt, .plt…"));
   jobButton_ = new QPushButton (T ("This job’s program"));
   Theme::setIcon (jobButton_, QStringLiteral ("code"));
   jobButton_->setToolTip (T ("The program that would come out now for the job’s sheets, with the machine’s postprocessor"));
   sendButton_ = new QPushButton (T ("Send to the machine"));
   Theme::setIcon (sendButton_, QStringLiteral ("plug"));
   sendButton_->setToolTip (T ("Sends this program as it is over the connection with the machine (folder, USB, "
                               "network or virtual machine)"));
   top->addWidget (open);
   top->addWidget (jobButton_);
   top->addWidget (sendButton_);
   root->addLayout (top);

   auto *split = new QSplitter (Qt::Horizontal);
   canvas_ = new ProgramCanvas;
   split->addWidget (canvas_);
   auto *side = new QWidget;
   auto *sideLayout = new QVBoxLayout (side);
   sideLayout->setContentsMargins (8, 0, 0, 0);
   summary_ = new QLabel;
   summary_->setTextFormat (Qt::RichText);
   summary_->setWordWrap (true);
   summary_->setTextInteractionFlags (Qt::TextSelectableByMouse);
   sideLayout->addWidget (summary_);
   warnings_ = new QListWidget;
   warnings_->setMaximumHeight (110);
   warnings_->setToolTip (T ("What the viewer does not understand or cannot draw. Click: go to that line"));
   sideLayout->addWidget (warnings_);
   code_ = new QPlainTextEdit;
   code_->setReadOnly (true);
   code_->setLineWrapMode (QPlainTextEdit::NoWrap);
   code_->setFont (QFontDatabase::systemFont (QFontDatabase::FixedFont));
   code_->setToolTip (T ("Click on a line: its move is marked on the drawing"));
   sideLayout->addWidget (code_, 1);
   split->addWidget (side);
   split->setStretchFactor (0, 3);
   split->setStretchFactor (1, 2);
   split->setSizes ({760, 460});
   root->addWidget (split, 1);

   auto *bar = new QHBoxLayout;
   playButton_ = new QPushButton;
   Theme::setIcon (playButton_, QStringLiteral ("play"));
   playButton_->setToolTip (T ("Play the program (Space)"));
   playButton_->setShortcut (Qt::Key_Space);
   slider_ = new QSlider (Qt::Horizontal);
   slider_->setRange (0, 10000);
   clock_ = new QLabel;
   clock_->setMinimumWidth (110);
   speedBox_ = new QComboBox;
   speedBox_->addItem (T ("Real time"), 1.0);
   for (double v : {5.0, 20.0, 100.0, 500.0}) {
      speedBox_->addItem (T ("×%1").arg (v), v);
   }
   speedBox_->addItem (T ("All in about 30 s"), 0.0);
   speedBox_->setCurrentIndex (speedBox_->count () - 1);
   sheets_ = new QComboBox;
   bar->addWidget (playButton_);
   bar->addWidget (slider_, 1);
   bar->addWidget (clock_);
   bar->addWidget (new QLabel (T ("Speed")));
   bar->addWidget (speedBox_);
   bar->addSpacing (12);
   bar->addWidget (new QLabel (T ("Show")));
   bar->addWidget (sheets_);
   root->addLayout (bar);
   // Like every window: «Help» on the left, «Close» on the right.
   auto *closeRow = new QHBoxLayout;
   closeRow->addWidget (HelpDialog::button (QStringLiteral ("posts"), this));
   closeRow->addStretch ();
   auto *closeButton = new QPushButton (T ("Close"));
   connect (closeButton, &QPushButton::clicked, this, &QDialog::close);
   closeRow->addWidget (closeButton);
   root->addLayout (closeRow);

   timer_ = new QTimer (this);
   timer_->setInterval (30);
   timer_->setTimerType (Qt::PreciseTimer);
   connect (timer_, &QTimer::timeout, this, &ProgramViewer::tick);

   connect (open, &QPushButton::clicked, this, [this] {
      const QString path = FileDialogs::getOpenFileName (
            this, T ("Open CNC program"), QString (),
            T ("CNC programs (*.nc *.gcode *.gc *.ngc *.tap *.mpf *.cnc *.iso *.txt *.plt *.hpgl "
               "*.dxf);;HP-GL (*.plt *.hpgl);;DXF (*.dxf);;All files (*)"));
      QString error;
      if (!path.isEmpty () && !openFile (path, &error)) {
         QMessageBox::warning (this, T ("CNC program viewer"), error);
      }
   });
   connect (jobButton_, &QPushButton::clicked, this, [this] {
      if (!showJob ()) {
         QMessageBox::information (this, T ("CNC program viewer"), T ("There are no parts on the sheet: nest or place parts first."));
      }
   });
   connect (sendButton_, &QPushButton::clicked, this, [this] {
      QString error;
      if (!send (&error)) {
         QMessageBox::warning (this, T ("Send to the machine"), error);
      }
   });
   connect (playButton_, &QPushButton::clicked, this, [this] { play (!playing ()); });
   connect (slider_, &QSlider::sliderMoved, this, [this] (int v) {
      play (false);
      setTime (result_.seconds * v / 10000.0);
      const int move = moveAtTime (result_, time_);
      if (move >= 0) {
         highlightLine (result_.moves[static_cast<size_t> (move)].line, true);
      }
   });
   connect (speedBox_, QOverload<int>::of (&QComboBox::currentIndexChanged), this, [this] {
      const double v = speedBox_->currentData ().toDouble ();
      speed_ = v > 0.0 ? v : std::max (1.0, result_.seconds / 30.0);
   });
   connect (sheets_, QOverload<int>::of (&QComboBox::currentIndexChanged), this, [this] (int index) {
      canvas_->setSheet (index - 1);
      canvas_->setTime (time_);
   });
   connect (canvas_, &ProgramCanvas::moveClicked, this, [this] (int move) {
      play (false);
      selectMove (move);
   });
   connect (code_, &QPlainTextEdit::cursorPositionChanged, this, [this] {
      if (!syncing_) {
         play (false);
         const int line = code_->textCursor ().blockNumber ();
         selectLine (line);
         highlightLine (line, false);
      }
   });
   connect (warnings_, &QListWidget::itemClicked, this, [this] (QListWidgetItem *item) {
      const int line = item->data (Qt::UserRole).toInt ();
      if (line >= 0) {
         play (false);
         selectLine (line);
         highlightLine (line, true);
      }
   });
   read ();
}

bool ProgramViewer::openFile (const QString &path, QString *error)
{
   QFile f (path);
   if (!f.open (QIODevice::ReadOnly)) {
      if (error) {
         *error = T ("Could not open %1").arg (QDir::toNativeSeparators (path));
      }
      return false;
   }
   if (f.size () > 64ll * 1024 * 1024) {
      if (error) {
         *error = T ("%1 is too big for the viewer (over 64 MB)").arg (QFileInfo (path).fileName ());
      }
      return false;
   }
   const QByteArray bytes = f.readAll ();
   // Old controls write Latin-1; anything else is read as UTF-8.
   QString text = QString::fromUtf8 (bytes);
   if (text.contains (QChar::ReplacementCharacter)) {
      text = QString::fromLatin1 (bytes);
   }
   showProgram (text, QFileInfo (path).fileName ());
   return true;
}

void ProgramViewer::showProgram (const QString &text, const QString &name)
{
   text_ = text;
   name_ = name;
   read ();
}

bool ProgramViewer::showJob ()
{
   if (!hooks_.jobProgram) {
      return false;
   }
   const auto [text, name] = hooks_.jobProgram ();
   if (text.isEmpty ()) {
      return false;
   }
   showProgram (text, name);
   return true;
}

bool ProgramViewer::send (QString *error)
{
   if (text_.trimmed ().isEmpty () || !hooks_.send) {
      if (error) {
         *error = T ("There is no program to send");
      }
      return false;
   }
   return hooks_.send (text_, name_, error);
}

void ProgramViewer::read ()
{
   play (false);
   ProgramReader::Options options = hooks_.reading ? hooks_.reading () : ProgramReader::Options {};
   if (hooks_.rapid) {
      options.rapid = std::max (1.0, hooks_.rapid ());
   }
   result_ = ProgramReader::read (text_.toStdString (), options);
   canvas_->setProgram (&result_);
   {
      const QSignalBlocker block (sheets_);
      sheets_->clear ();
      sheets_->addItem (result_.sheets > 1 ? T ("All sheets") : T ("The sheet"));
      if (result_.sheets > 1) {
         for (int s = 0; s < result_.sheets; ++s) {
            sheets_->addItem (T ("Sheet %1").arg (s + 1));
         }
      }
      sheets_->setEnabled (result_.sheets > 1);
   }
   {
      syncing_ = true;
      code_->setPlainText (text_);
      syncing_ = false;
   }
   shownLine_ = -1;
   const double v = speedBox_->currentData ().toDouble ();
   speed_ = v > 0.0 ? v : std::max (1.0, result_.seconds / 30.0);
   sendButton_->setEnabled (!text_.isEmpty () && static_cast<bool> (hooks_.send));
   jobButton_->setEnabled (static_cast<bool> (hooks_.jobProgram));
   updateSummary ();
   setTime (result_.seconds); // the whole program, drawn
}

void ProgramViewer::updateSummary ()
{
   const QLocale loc;
   const auto &c = Theme::colors ();
   const ProgramReader::Result &r = result_;
   if (text_.isEmpty ()) {
      title_->setText (T ("<b>No program open</b>"));
      summary_->setText (T ("Open a program from any machine (G-code, ESSI or HP-GL) to see it, measure it and check it "
                            "before cutting, or press <b>This job’s program</b> to see the one it would make now."));
      warnings_->hide ();
      return;
   }
   QStringList format {r.hpgl   ? T ("HP-GL")
                       : r.dxf  ? T ("DXF: drawing for the machine’s CAM (no lead-ins)")
                       : r.essi ? T ("ESSI (plasma and oxy-fuel)")
                                : T ("G-code")};
   if (r.inches) {
      format << T ("in inches");
   }
   if (r.machineKerf) {
      format << T ("the machine offsets the kerf (G41/G42)");
   }
   if (r.usesZ) {
      format << T ("with Z axis");
   }
   title_->setText (T ("<b>%1</b> &nbsp;·&nbsp; %2").arg (name_.toHtmlEscaped (), format.join (T (" · "))));

   QString rows;
   auto row = [&] (const QString &label, const QString &value) {
      rows += QStringLiteral ("<tr><td style='color:%1; padding-right:14px'>%2</td><td>%3</td></tr>").arg (c.muted.name (), label, value);
   };
   if (r.dxf) {
      // A drawing: the control puts the lead-ins, the order and the speeds; no time to give.
      row (T ("Contours"), T ("<b>%1</b> (the machine adds the lead-ins, the order and the kerf)").arg (r.pierces.size ()));
   } else {
      row (T ("Estimated time"), T ("<b>%1</b>").arg (duration (r.seconds)));
   }
   row (T ("Cut"), T ("<b>%1</b>").arg (metres (r.cutLength)));
   if (r.markLength > 0.0) {
      row (T ("Engraving"), metres (r.markLength));
   }
   if (r.bridgeLength > 0.0) {
      row (T ("Micro-joints and uncut"), metres (r.bridgeLength));
   }
   if (!r.dxf) {
      row (T ("Travel"), metres (r.rapidLength));
   }
   row (T ("Pierces"), r.ignitions > static_cast<int> (r.pierces.size ()) ? T ("%1 (switches on %2 times)").arg (r.pierces.size ()).arg (r.ignitions)
                                                                                 : QString::number (r.pierces.size ()));
   if (r.dwellSeconds > 0.0) {
      row (T ("Dwells (G4)"), duration (r.dwellSeconds));
   }
   row (T ("Sheets"), QString::number (r.sheets));
   row (T ("Lines"), T ("%1%2").arg (loc.toString (r.lines), r.arcs > 0 ? T (" · %1 arcs").arg (loc.toString (r.arcs)) : QString ()));
   QStringList checks;
   double maxW = 0.0, maxH = 0.0;
   bool negative = false;
   for (const auto &b : r.sheetBounds) {
      if (!b.empty) {
         maxW = std::max (maxW, b.maxX - std::min (0.0, b.minX));
         maxH = std::max (maxH, b.maxY - std::min (0.0, b.minY));
         negative = negative || b.minX < -0.5 || b.minY < -0.5;
      }
   }
   if (maxW > 0.0) {
      row (T ("Uses"), T ("%1 × %2 mm").arg (loc.toString (maxW, 'f', 1), loc.toString (maxH, 'f', 1)));
   }
   if (hooks_.rapid) {
      row (T ("Travel at"), T ("%1 mm/min (the machine’s)").arg (loc.toString (hooks_.rapid (), 'f', 0)));
   }
   if (negative) {
      checks << T ("There are cuts below X 0 or Y 0: check the machine’s origin.");
   }
   const QSizeF sheet = hooks_.sheet ? hooks_.sheet () : QSizeF ();
   if (!sheet.isEmpty () && (maxW > sheet.width () + 0.5 || maxH > sheet.height () + 0.5)) {
      checks << T ("It goes out of the job’s sheet (%1 × %2 mm).").arg (loc.toString (sheet.width (), 'f', 0), loc.toString (sheet.height (), 'f', 0));
   }
   if (r.moves.empty ()) {
      checks << T ("There are no moves.");
   } else if (r.cutLength <= 0.0 && r.markLength <= 0.0) {
      checks << T ("It cuts nothing: is the code that switches on the beam missing (M3, M4, M07)?");
   }
   QString text = QStringLiteral ("<table>%1</table>").arg (rows);
   for (const QString &check : checks) {
      text += QStringLiteral ("<p style='color:%1'>⚠ %2</p>").arg (c.warning.name (), check.toHtmlEscaped ());
   }
   if (checks.isEmpty () && r.warnings.empty ()) {
      text += QStringLiteral ("<p style='color:%1'>✓ %2</p>").arg (c.success.name (), T ("The viewer understands the whole program."));
   }
   summary_->setText (text);

   warnings_->clear ();
   for (const std::string &w : r.warnings) {
      int line = -1;
      auto *item = new QListWidgetItem (warningText (w, &line));
      item->setData (Qt::UserRole, line);
      item->setForeground (c.warning);
      warnings_->addItem (item);
   }
   warnings_->setVisible (!r.warnings.empty ());
}

QString ProgramViewer::summaryText () const
{
   QTextDocument doc;
   doc.setHtml (summary_->text ());
   QString out = doc.toPlainText ();
   for (const std::string &w : result_.warnings) {
      out += QLatin1Char ('\n') + warningText (w);
   }
   return out;
}

void ProgramViewer::setTime (double seconds)
{
   time_ = std::clamp (seconds, 0.0, result_.seconds);
   canvas_->setTime (time_);
   {
      const QSignalBlocker block (slider_);
      slider_->setValue (result_.seconds > 0.0 ? static_cast<int> (std::lround (time_ / result_.seconds * 10000.0)) : 0);
   }
   clock_->setText (T ("%1 / %2").arg (clockText (time_), clockText (result_.seconds)));
   if (followCode_ && playing ()) {
      const int move = moveAtTime (result_, time_);
      if (move >= 0) {
         highlightLine (result_.moves[static_cast<size_t> (move)].line, true);
      }
   }
}

void ProgramViewer::play (bool on)
{
   if (!timer_) {
      return;
   }
   if (on) {
      if (result_.moves.empty ()) {
         return;
      }
      if (time_ >= result_.seconds - 1e-9) {
         setTime (0.0); // from the start
      }
      canvas_->setSelected (-1);
      lastTick_ = QDateTime::currentMSecsSinceEpoch ();
      timer_->start ();
   } else {
      timer_->stop ();
   }
   Theme::setIcon (playButton_, on ? QStringLiteral ("pause") : QStringLiteral ("play"));
}

bool ProgramViewer::playing () const
{
   return timer_ && timer_->isActive ();
}

void ProgramViewer::setSpeed (double times)
{
   speed_ = std::max (0.01, times);
}

void ProgramViewer::tick ()
{
   const qint64 now = QDateTime::currentMSecsSinceEpoch ();
   const double dt = std::clamp ((now - lastTick_) / 1000.0, 0.0, 0.2);
   lastTick_ = now;
   const double t = time_ + dt * speed_;
   setTime (t);
   if (t >= result_.seconds) {
      play (false);
   }
}

void ProgramViewer::selectLine (int line)
{
   if (result_.moves.empty () || line < 0) {
      return;
   }
   // The first move this line (or a later one) makes.
   const auto it = std::lower_bound (result_.moves.begin (), result_.moves.end (), line, [] (const ProgramMove &m, int l) { return m.line < l; });
   if (it == result_.moves.end ()) {
      setTime (result_.seconds);
      canvas_->setSelected (-1);
      return;
   }
   const int move = static_cast<int> (it - result_.moves.begin ());
   canvas_->setSelected (move);
   setTime (it->t1);
}

void ProgramViewer::selectMove (int move)
{
   if (move < 0 || move >= static_cast<int> (result_.moves.size ())) {
      return;
   }
   canvas_->setSelected (move);
   setTime (result_.moves[static_cast<size_t> (move)].t1);
   highlightLine (result_.moves[static_cast<size_t> (move)].line, true);
}

int ProgramViewer::currentLine () const
{
   return shownLine_;
}

void ProgramViewer::highlightLine (int line, bool centre)
{
   if (line == shownLine_ || line < 0) {
      return;
   }
   shownLine_ = line;
   const QTextBlock block = code_->document ()->findBlockByNumber (line);
   if (!block.isValid ()) {
      return;
   }
   syncing_ = true;
   QTextCursor cursor (block);
   if (centre) {
      code_->setTextCursor (cursor);
      code_->centerCursor ();
   }
   QTextEdit::ExtraSelection sel;
   sel.format.setBackground (Theme::colors ().selection);
   sel.format.setProperty (QTextFormat::FullWidthSelection, true);
   sel.cursor = cursor;
   sel.cursor.clearSelection ();
   code_->setExtraSelections ({sel});
   syncing_ = false;
}
