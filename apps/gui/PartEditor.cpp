#include "PartEditor.hpp"
#include "I18n.hpp"

#include "PartCanvas.hpp"
#include "PartGeometry.hpp"
#include "PartIo.hpp"
#include "Theme.hpp"

#include <QLocale>
#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFrame>
#include <QPainter>
#include <QPainterPath>
#include <QSettings>
#include <QtMath>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QRadioButton>
#include <QRandomGenerator>
#include <QShortcut>
#include <QSpinBox>
#include <QToolButton>
#include <QVBoxLayout>

namespace
{
QString T (const char *utf8)
{
   return I18n::text (utf8); // in the language of the interface
}

const char *hintFor (PartCanvas::Tool tool)
{
   switch (tool) {
      case PartCanvas::Tool::Polygon:
         return "Click to mark points; Shift keeps the sides at 15° steps. Or type a length (or X;Y, then "
                "dX;dY) and press Enter. To close: double click, Enter or click on the first point.";
      case PartCanvas::Tool::Rectangle:
         return "Drag from one corner to the opposite one.";
      case PartCanvas::Tool::Circle:
         return "Drag from the centre outwards.";
      case PartCanvas::Tool::Edit:
         return "Drag a point, an outline or a bend line; the arrows move the selection. Double click on a "
                "side adds a point; right click removes it; Del deletes the selection. A selected hole is what "
                "turns, mirrors and gets its corners rounded.";
      case PartCanvas::Tool::Bend:
         return "Drag a bend or marking line (Shift: at 15° steps). It is engraved before cutting, for the "
                "press brake, and turns and moves with the part.";
   }
   return "";
}
} // namespace

PartEditor::PartEditor (QWidget *parent)
   : QDialog (parent)
{
   setWindowTitle (T ("Draw part"));
   resize (1200, 780);
   Theme::applyTitleBar (this);

   canvas_ = new PartCanvas;

   // ---- tools ------------------------------------------------------------------------------
   auto *toolBox = new QGroupBox (T ("TOOL"));
   auto *toolLayout = new QVBoxLayout (toolBox);
   auto *tools = new QButtonGroup (this);
   const struct {
      const char *text;
      const char *tip;
      const char *icon;
      PartCanvas::Tool tool;
   } toolDefs[] = {
      {"Polygon", "Point by point outline (P)", "polygon", PartCanvas::Tool::Polygon},
      {"Rectangle", "Rectangle by dragging (R)", "rectangle", PartCanvas::Tool::Rectangle},
      {"Circle", "Circle from the centre (C)", "circle", PartCanvas::Tool::Circle},
      {"Edit points", "Move, add and remove points (E)", "nodes", PartCanvas::Tool::Edit},
      {"Bend line", "Bend or marking line, engraved before cutting (B)", "bend", PartCanvas::Tool::Bend},
   };
   for (const auto &def : toolDefs) {
      auto *button = new QToolButton;
      button->setText (T (def.text));
      button->setIcon (Theme::icon (QString::fromLatin1 (def.icon)));
      button->setIconSize (QSize (18, 18));
      button->setToolButtonStyle (Qt::ToolButtonTextBesideIcon);
      button->setCursor (Qt::PointingHandCursor);
      button->setToolTip (T (def.tip));
      button->setCheckable (true);
      button->setSizePolicy (QSizePolicy::Expanding, QSizePolicy::Fixed);
      button->setMinimumHeight (34);
      tools->addButton (button, static_cast<int> (def.tool));
      toolLayout->addWidget (button);
   }
   tools->button (static_cast<int> (PartCanvas::Tool::Polygon))->setChecked (true);

   // ---- what is being drawn ----------------------------------------------------------------
   auto *targetBox = new QGroupBox (T ("WHAT I DRAW IS"));
   auto *targetLayout = new QVBoxLayout (targetBox);
   auto *outline = new QRadioButton (T ("Outer contour"));
   auto *hole = new QRadioButton (T ("Hole"));
   outline->setChecked (true);
   outline->setToolTip (T ("Replaces the current outline"));
   hole->setToolTip (T ("It is added inside the outline"));
   targetLayout->addWidget (outline);
   targetLayout->addWidget (hole);
   outlineRadio_ = outline;
   holeRadio_ = hole;

   // ---- grid -------------------------------------------------------------------------------
   auto *gridBox = new QGroupBox (T ("GRID"));
   auto *gridLayout = new QFormLayout (gridBox);
   auto *gridStep = new QComboBox;
   for (double mm : {1.0, 2.0, 5.0, 10.0, 25.0, 50.0}) {
      gridStep->addItem (T ("%1 mm").arg (mm), mm);
   }
   gridStep->setCurrentIndex (2);
   auto *snap = new QCheckBox (T ("Snap to grid"));
   snap->setChecked (true);
   gridLayout->addRow (T ("Step"), gridStep);
   gridLayout->addRow (snap);

   // ---- actions ----------------------------------------------------------------------------
   auto *randomButton = new QPushButton (Theme::icon (QStringLiteral ("random")), T ("Random part"));
   randomButton->setToolTip (T ("Makes a random part: plates, profiles, gears, stars, irregular parts…"));
   undoButton_ = new QPushButton (Theme::icon (QStringLiteral ("undo")), T ("Undo"));
   undoButton_->setToolTip (T ("Ctrl+Z"));
   auto *clearButton = new QPushButton (Theme::icon (QStringLiteral ("trash")), T ("Clear all"));
   auto *fitButton = new QPushButton (Theme::icon (QStringLiteral ("fit")), T ("Fit view"));
   auto *openButton = new QPushButton (Theme::icon (QStringLiteral ("open")), T ("Open…"));
   auto *saveButton = new QPushButton (Theme::icon (QStringLiteral ("save")), T ("Save…"));
   openButton->setToolTip (T ("Open part…") + QStringLiteral ("\n") + T ("Loads a part from an SVG file to see or change it"));
   saveButton->setToolTip (T ("Save part…") + QStringLiteral ("\n") + T ("Saves this part to an SVG file"));
   clearButton->setToolTip (T ("Clear all"));
   undoButton_->setToolTip (T ("Undo") + QStringLiteral (" (Ctrl+Z)"));

   auto *side = new QVBoxLayout;
   side->addWidget (toolBox);
   side->addWidget (targetBox);
   side->addWidget (gridBox);
   side->addWidget (randomButton);
   side->addSpacing (6);
   auto pair = [side] (QWidget *left, QWidget *right) {
      auto *row = new QHBoxLayout;
      row->setSpacing (6);
      row->addWidget (left, 1);
      row->addWidget (right, 1);
      side->addLayout (row);
   };
   side->addWidget (undoButton_);
   side->addWidget (clearButton);
   side->addStretch (1);
   pair (openButton, saveButton);
   auto *sideWidget = new QWidget;
   sideWidget->setLayout (side);
   sideWidget->setFixedWidth (244);
   side->setSpacing (8);

   // ---- canvas column ----------------------------------------------------------------------
   hint_ = new QLabel;
   hint_->setWordWrap (true);
   hint_->setMinimumHeight (34);
   hint_->setObjectName (QStringLiteral ("hint"));
   message_ = new QLabel;
   message_->setWordWrap (true);
   message_->setObjectName (QStringLiteral ("notice"));
   info_ = new QLabel;
   coords_ = new QLabel;
   coords_->setAlignment (Qt::AlignRight | Qt::AlignVCenter);
   coords_->setMinimumWidth (150);

   auto *statusRow = new QHBoxLayout;
   statusRow->addWidget (info_, 1);
   statusRow->addWidget (coords_);

   // ---- the bar over the canvas: exact shapes and changes to the whole part (or the selected hole)
   auto *bar = new QHBoxLayout;
   bar->setSpacing (4);
   auto barButton = [&] (const char *icon, const QString &text, const QString &tip) {
      auto *b = new QToolButton;
      b->setIcon (Theme::icon (QString::fromLatin1 (icon)));
      b->setIconSize (QSize (18, 18));
      b->setText (text);
      b->setToolButtonStyle (text.isEmpty () ? Qt::ToolButtonIconOnly : Qt::ToolButtonTextBesideIcon);
      b->setToolTip (tip);
      b->setCursor (Qt::PointingHandCursor);
      b->setMinimumHeight (32);
      b->setAutoRaise (false);
      bar->addWidget (b);
      return b;
   };
   auto separator = [&] {
      auto *line = new QFrame;
      line->setObjectName (QStringLiteral ("vsep"));
      line->setFrameShape (QFrame::NoFrame);
      line->setFixedSize (1, 22);
      bar->addSpacing (5);
      bar->addWidget (line);
      bar->addSpacing (5);
   };
   auto *shapeButton = barButton ("shape", T ("Exact shape…"), T ("A rectangle, circle, slot, polygon or bolt circle typed with its sizes and position (S)"));
   separator ();
   auto *mirrorLr = barButton ("mirror", QString (), T ("Mirror left to right (H)"));
   auto *mirrorUd = barButton ("mirror-v", QString (), T ("Mirror top to bottom (V)"));
   separator ();
   auto *turnLeft = barButton ("rotate-left", QString (), T ("Turn anticlockwise by the angle (Ctrl+←)"));
   angle_ = new QComboBox;
   angle_->setEditable (true);
   angle_->setObjectName (QStringLiteral ("turnAngle"));
   for (const char *a : {"1", "5", "15", "22.5", "30", "45", "60", "90", "120", "180"}) {
      angle_->addItem (QStringLiteral ("%1°").arg (QLocale ().toString (QString::fromLatin1 (a).toDouble ())));
   }
   angle_->setCurrentIndex (7); // 90°
   angle_->setToolTip (T ("Angle of each turn, in degrees (any value can be typed)"));
   angle_->setMinimumWidth (82);
   bar->addWidget (angle_);
   auto *turnRight = barButton ("rotate-right", QString (), T ("Turn clockwise by the angle (Ctrl+→)"));
   separator ();
   auto *sizeButton = barButton ("resize", T ("Size…"), T ("Width and height of the whole part, with or without keeping its proportions"));
   auto *cornersButton = barButton ("fillet", T ("Corners…"), T ("Round or chamfer the corners of the outline (and of the holes)"));
   auto *patternButton = barButton ("pattern", T ("Pattern…"), T ("Copies of a hole round a centre or in rows and columns"));
   bar->addStretch (1);
   target_ = new QLabel;
   target_->setObjectName (QStringLiteral ("hint"));
   statusRow->insertWidget (1, target_);
   // Long texts in a narrow window are cut rather than widening it.
   info_->setSizePolicy (QSizePolicy::Ignored, QSizePolicy::Preferred);
   target_->setAlignment (Qt::AlignRight | Qt::AlignVCenter);
   statusRow->insertSpacing (2, 16);
   dimsButton_ = barButton ("dims", T ("Dimensions"), T ("Show the width and height of the part and the diameter of round holes (D)"));
   dimsButton_->setCheckable (true);
   bar->addWidget (fitButton);
   fitButton->setText (QString ());
   fitButton->setMinimumHeight (32);
   fitButton->setToolTip (T ("Fit view"));

   auto *canvasColumn = new QVBoxLayout;
   canvasColumn->addLayout (bar);
   canvasColumn->addWidget (hint_);
   canvasColumn->addWidget (canvas_, 1);
   canvasColumn->addLayout (statusRow);
   canvasColumn->addWidget (message_);

   // ---- name, quantity, buttons ------------------------------------------------------------
   name_ = new QLineEdit (T ("Part"));
   quantity_ = new QSpinBox;
   quantity_->setRange (1, 9999);
   quantity_->setValue (1);
   auto *bottom = new QHBoxLayout;
   bottom->addWidget (new QLabel (T ("Name")));
   bottom->addWidget (name_, 1);
   bottom->addSpacing (12);
   bottom->addWidget (new QLabel (T ("Quantity")));
   bottom->addWidget (quantity_);
   bottom->addSpacing (24);
   auto *buttons = new QDialogButtonBox (QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
   okButton_ = buttons->button (QDialogButtonBox::Ok);
   okButton_->setText (T ("Add to the list"));
   okButton_->setObjectName (QStringLiteral ("accent"));
   okButton_->setIcon (QIcon ());
   buttons->button (QDialogButtonBox::Cancel)->setIcon (QIcon ());
   buttons->button (QDialogButtonBox::Cancel)->setText (T ("Cancel"));
   bottom->addWidget (buttons);

   auto *top = new QHBoxLayout;
   top->addWidget (sideWidget);
   top->addLayout (canvasColumn, 1);
   auto *root = new QVBoxLayout (this);
   root->setContentsMargins (14, 14, 14, 14);
   root->setSpacing (12);
   top->setSpacing (14);
   root->addLayout (top, 1);
   root->addLayout (bottom);

   // ---- connections ------------------------------------------------------------------------
#if QT_VERSION >= QT_VERSION_CHECK(5, 15, 0)
   connect (tools, &QButtonGroup::idClicked, this, [this] (int id) {
#else
   connect (tools, QOverload<int>::of (&QButtonGroup::buttonClicked), this, [this] (int id) {
#endif
      canvas_->setTool (static_cast<PartCanvas::Tool> (id));
      hint_->setText (T (hintFor (canvas_->tool ())));
      canvas_->setFocus ();
   });
   connect (outline, &QRadioButton::toggled, this, [this] (bool on) { canvas_->setDrawingHole (!on); });
   connect (gridStep, QOverload<int>::of (&QComboBox::currentIndexChanged), this, [this, gridStep] (int) {
      canvas_->setGridStep (gridStep->currentData ().toDouble ());
   });
   connect (snap, &QCheckBox::toggled, canvas_, &PartCanvas::setSnap);
   connect (randomButton, &QPushButton::clicked, this, &PartEditor::generateRandom);
   connect (undoButton_, &QPushButton::clicked, canvas_, &PartCanvas::undo);
   connect (clearButton, &QPushButton::clicked, canvas_, &PartCanvas::clear);
   connect (fitButton, &QPushButton::clicked, canvas_, &PartCanvas::fitView);
   connect (openButton, &QPushButton::clicked, this, &PartEditor::onOpen);
   connect (saveButton, &QPushButton::clicked, this, &PartEditor::onSave);
   connect (buttons, &QDialogButtonBox::accepted, this, &PartEditor::accept);
   connect (buttons, &QDialogButtonBox::rejected, this, &PartEditor::reject);
   connect (name_, &QLineEdit::textEdited, this, [this] { nameEdited_ = true; });

   connect (canvas_, &PartCanvas::changed, this, &PartEditor::onChanged);
   connect (canvas_, &PartCanvas::message, message_, &QLabel::setText);
   connect (canvas_, &PartCanvas::cursorMoved, this, [this] (double x, double y) {
      coords_->setText (T ("X %1   Y %2 mm").arg (QLocale ().toString (x, 'f', 1)).arg (QLocale ().toString (y, 'f', 1)));
   });
   // Once the outline exists, the next shapes are most likely holes.
   connect (canvas_, &PartCanvas::outlineFinished, this, [this] { holeRadio_->setChecked (true); });
   connect (canvas_, &PartCanvas::selectionChanged, this, &PartEditor::updateTarget);
   connect (shapeButton, &QToolButton::clicked, this, &PartEditor::onExactShape);
   connect (mirrorLr, &QToolButton::clicked, this, [this] {
      canvas_->mirror (true);
      canvas_->setFocus ();
   });
   connect (mirrorUd, &QToolButton::clicked, this, [this] {
      canvas_->mirror (false);
      canvas_->setFocus ();
   });
   connect (turnLeft, &QToolButton::clicked, this, [this] {
      canvas_->rotate (turnAngle ());
      canvas_->setFocus ();
   });
   connect (turnRight, &QToolButton::clicked, this, [this] {
      canvas_->rotate (-turnAngle ());
      canvas_->setFocus ();
   });
   connect (sizeButton, &QToolButton::clicked, this, &PartEditor::onSize);
   connect (cornersButton, &QToolButton::clicked, this, &PartEditor::onCorners);
   connect (patternButton, &QToolButton::clicked, this, &PartEditor::onPattern);
   connect (dimsButton_, &QToolButton::toggled, this, [this] (bool on) {
      canvas_->setShowDimensions (on);
      QSettings ().setValue (QStringLiteral ("editor/dimensions"), on);
      canvas_->setFocus ();
   });
   dimsButton_->setChecked (QSettings ().value (QStringLiteral ("editor/dimensions"), true).toBool ());
   canvas_->setShowDimensions (dimsButton_->isChecked ());

   // Shortcuts. Letter keys only act when the name field is not being typed in.
   auto shortcut = [this, tools] (const QKeySequence &key, PartCanvas::Tool tool) {
      auto *sc = new QShortcut (key, canvas_);
      sc->setContext (Qt::WidgetShortcut);
      connect (sc, &QShortcut::activated, this, [tools, tool] { tools->button (static_cast<int> (tool))->click (); });
   };
   shortcut (QKeySequence (Qt::Key_P), PartCanvas::Tool::Polygon);
   shortcut (QKeySequence (Qt::Key_R), PartCanvas::Tool::Rectangle);
   shortcut (QKeySequence (Qt::Key_C), PartCanvas::Tool::Circle);
   shortcut (QKeySequence (Qt::Key_E), PartCanvas::Tool::Edit);
   shortcut (QKeySequence (Qt::Key_B), PartCanvas::Tool::Bend);
   auto key = [this] (const QKeySequence &sequence, QAbstractButton *button) {
      auto *sc = new QShortcut (sequence, canvas_);
      sc->setContext (Qt::WidgetShortcut);
      connect (sc, &QShortcut::activated, button, &QAbstractButton::click);
   };
   key (QKeySequence (Qt::Key_H), mirrorLr);
   key (QKeySequence (Qt::Key_V), mirrorUd);
   key (QKeySequence (Qt::Key_S), shapeButton);
   key (QKeySequence (Qt::Key_D), dimsButton_);
   key (QKeySequence (QStringLiteral ("Ctrl+Left")), turnLeft);
   key (QKeySequence (QStringLiteral ("Ctrl+Right")), turnRight);
   auto *undoShortcut = new QShortcut (QKeySequence::Undo, this);
   connect (undoShortcut, &QShortcut::activated, canvas_, &PartCanvas::undo);

   // Intro closes a polygon on the canvas; it must not also press "Add to the list".
   okButton_->setAutoDefault (false);
   okButton_->setDefault (false);
   buttons->button (QDialogButtonBox::Cancel)->setAutoDefault (false);
   for (QPushButton *b : {randomButton, undoButton_, clearButton, fitButton, openButton, saveButton}) {
      b->setAutoDefault (false);
   }

   hint_->setText (T (hintFor (canvas_->tool ())));
   onChanged ();
   updateTarget ();
   canvas_->setFocus ();
}

// ---------------------------------------------------------------- changes to the part

double PartEditor::turnAngle () const
{
   QString text = angle_->currentText ();
   text.remove (QChar (0x00B0)).replace (QLatin1Char (','), QLatin1Char ('.'));
   bool ok = false;
   const double a = text.trimmed ().toDouble (&ok);
   return ok ? std::fmod (a, 360.0) : 90.0;
}

void PartEditor::updateTarget ()
{
   const int hole = canvas_->selectedHole ();
   target_->setText (hole > 0 ? T ("Changes apply to the selected hole") : T ("Changes apply to the whole part"));
}

int PartEditor::patternSource () const
{
   const Drawing &d = canvas_->drawing ();
   const int selected = canvas_->selectedHole ();
   return selected > 0 ? selected : (d.rings.size () > 1 ? d.rings.size () - 1 : -1);
}

namespace
{
QPolygonF turnedRing (const QPolygonF &ring, const QPointF &centre, double degrees)
{
   const double a = qDegreesToRadians (degrees), c = std::cos (a), s = std::sin (a);
   QPolygonF out;
   for (const QPointF &p : ring) {
      const QPointF q = p - centre; // anticlockwise as seen, Y down
      out << centre + QPointF (q.x () * c + q.y () * s, -q.x () * s + q.y () * c);
   }
   return out;
}

QVector<QPolygonF> aroundRings (const QPolygonF &hole, int copies, const QPointF &centre, double totalAngle)
{
   QVector<QPolygonF> holes;
   if (copies < 2) {
      return holes;
   }
   const bool fullTurn = std::fabs (std::fabs (totalAngle) - 360.0) < 1e-6;
   const double step = totalAngle / (fullTurn ? copies : copies - 1);
   for (int k = 1; k < copies; ++k) {
      holes << turnedRing (hole, centre, step * k);
   }
   return holes;
}

QVector<QPolygonF> gridRings (const QPolygonF &hole, int columns, int rows, double dx, double dy)
{
   QVector<QPolygonF> holes;
   for (int j = 0; j < rows; ++j) {
      for (int i = 0; i < columns; ++i) {
         if (i != 0 || j != 0) { // not the original
            holes << hole.translated (dx * i, dy * j);
         }
      }
   }
   return holes;
}

QVector<QPolygonF> boltRings (const QPointF &centre, double circleDiameter, double holeDiameter, int count, double startAngle)
{
   QVector<QPolygonF> holes;
   for (int k = 0; k < count; ++k) {
      const double a = qDegreesToRadians (startAngle + 360.0 * k / std::max (1, count));
      holes << PartGeometry::circle (centre + QPointF (circleDiameter / 2.0 * std::cos (a), -circleDiameter / 2.0 * std::sin (a)), holeDiameter);
   }
   return holes;
}

/// The part as it is, faint, and what is about to be added, in the accent colour.
class ShapePreview : public QWidget
{
public:
   ShapePreview (const Drawing &part, QWidget *parent = nullptr)
      : QWidget (parent), part_ (part)
   {
      setMinimumSize (240, 220);
   }
   /// @p asHoles: those that would not fit (out of the part, on another hole) show in red.
   void setAdded (const QVector<QPolygonF> &added, bool asHoles = true)
   {
      added_ = added;
      fits_.clear ();
      Drawing next = part_;
      for (const QPolygonF &r : added_) {
         bool ok = !asHoles;
         if (asHoles && !next.isEmpty ()) {
            Drawing trial = next;
            trial.rings << r;
            ok = r.size () >= 3 && PartGeometry::validate (trial).isEmpty ();
            if (ok) {
               next = trial;
            }
         }
         fits_ << ok;
      }
      update ();
   }

protected:
   void paintEvent (QPaintEvent *) override
   {
      QPainter p (this);
      const Theme::Palette &tc = Theme::colors ();
      p.setRenderHint (QPainter::Antialiasing, true);
      p.setPen (QPen (tc.border, 1.0));
      p.setBrush (tc.canvas);
      p.drawRoundedRect (QRectF (rect ()).adjusted (0.5, 0.5, -0.5, -0.5), 6, 6);
      QRectF box;
      for (const QPolygonF &r : part_.rings) {
         box = box.isNull () ? r.boundingRect () : box.united (r.boundingRect ());
      }
      for (const QPolygonF &r : added_) {
         box = box.isNull () ? r.boundingRect () : box.united (r.boundingRect ());
      }
      if (box.isNull () || box.width () <= 0 || box.height () <= 0) {
         return;
      }
      const QRectF area = QRectF (rect ()).adjusted (14, 14, -14, -14);
      const double s = std::min (area.width () / box.width (), area.height () / box.height ());
      const QPointF o = area.center () - box.center () * s;
      auto path = [&] (const QVector<QPolygonF> &rings) {
         QPainterPath pp;
         pp.setFillRule (Qt::OddEvenFill);
         for (const QPolygonF &r : rings) {
            QPolygonF q;
            for (const QPointF &pt : r) {
               q << o + pt * s;
            }
            pp.addPolygon (q);
            pp.closeSubpath ();
         }
         return pp;
      };
      p.setPen (QPen (tc.muted, 1.0));
      p.setBrush (tc.shapeFill);
      p.drawPath (path (part_.rings));
      for (int i = 0; i < added_.size (); ++i) {
         const QColor line = fits_.value (i, true) ? tc.accent : tc.danger;
         QColor fill = line;
         fill.setAlpha (70);
         p.setPen (QPen (line, 1.6));
         p.setBrush (fill);
         p.drawPath (path ({added_[i]}));
      }
   }

private:
   Drawing part_;
   QVector<QPolygonF> added_;
   QVector<bool> fits_;
};

/// Rows of a form that come and go: in Qt 5 a hidden row of a QFormLayout still takes its space.
struct FormRows {
   QFormLayout *form {nullptr};
   QWidget *owner {nullptr};
   QVector<QPair<QLabel *, QWidget *>> rows;

   QLabel *add (const QString &label, QWidget *field)
   {
      auto *l = new QLabel (label, owner);
      field->setParent (owner);
      rows << qMakePair (l, field);
      return l;
   }
   void show (const std::function<bool (QWidget *)> &visible)
   {
      while (form->rowCount () > 0) {
         const QFormLayout::TakeRowResult r = form->takeRow (0);
         delete r.labelItem; // the layout items only: the widgets stay
         delete r.fieldItem;
      }
      for (const auto &row : rows) {
         const bool on = visible (row.second);
         row.first->setVisible (on);
         row.second->setVisible (on);
         if (on) {
            form->addRow (row.first, row.second);
         }
      }
   }
};
} // namespace

int PartEditor::patternAround (int hole, int copies, const QPointF &centre, double totalAngle)
{
   const Drawing &d = canvas_->drawing ();
   if (hole <= 0 || hole >= d.rings.size ()) {
      return 0;
   }
   return canvas_->addHoles (aroundRings (d.rings[hole], copies, centre, totalAngle));
}

int PartEditor::patternGrid (int hole, int columns, int rows, double dx, double dy)
{
   const Drawing &d = canvas_->drawing ();
   if (hole <= 0 || hole >= d.rings.size ()) {
      return 0;
   }
   return canvas_->addHoles (gridRings (d.rings[hole], columns, rows, dx, dy));
}

int PartEditor::boltCircle (const QPointF &centre, double circleDiameter, double holeDiameter, int count, double startAngle)
{
   return canvas_->addHoles (boltRings (centre, circleDiameter, holeDiameter, count, startAngle));
}

namespace
{
QDoubleSpinBox *mmBox (double low, double high, double value, const QString &suffix = QStringLiteral (" mm"), int decimals = 2)
{
   auto *box = new QDoubleSpinBox;
   box->setRange (low, high);
   box->setDecimals (decimals);
   box->setValue (value);
   box->setSuffix (suffix);
   box->setAlignment (Qt::AlignRight);
   box->setMinimumWidth (130);
   return box;
}

QSpinBox *countBox (int low, int high, int value)
{
   auto *box = new QSpinBox;
   box->setRange (low, high);
   box->setValue (value);
   box->setAlignment (Qt::AlignRight);
   return box;
}

QDialogButtonBox *okCancel (QDialog *dialog, const QString &ok)
{
   auto *buttons = new QDialogButtonBox (QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
   buttons->button (QDialogButtonBox::Ok)->setText (ok);
   buttons->button (QDialogButtonBox::Ok)->setObjectName (QStringLiteral ("accent"));
   buttons->button (QDialogButtonBox::Cancel)->setText (T ("Cancel"));
   for (QAbstractButton *b : buttons->buttons ()) {
      b->setIcon (QIcon ());
   }
   QObject::connect (buttons, &QDialogButtonBox::accepted, dialog, &QDialog::accept);
   QObject::connect (buttons, &QDialogButtonBox::rejected, dialog, &QDialog::reject);
   return buttons;
}

/// What the "Exact shape" dialog remembers between uses.
struct ShapeChoice {
   int kind {0};
   double a {100.0}, b {50.0}, radius {0.0}, angle {0.0};
   int sides {6};
   double boltHole {10.0};
   int boltCount {6};
};
ShapeChoice lastShape;

void watch (QDoubleSpinBox *box, const std::function<void ()> &f)
{
   QObject::connect (box, QOverload<double>::of (&QDoubleSpinBox::valueChanged), box, [f] (double) { f (); });
}

void watch (QSpinBox *box, const std::function<void ()> &f)
{
   QObject::connect (box, QOverload<int>::of (&QSpinBox::valueChanged), box, [f] (int) { f (); });
}
} // namespace

void PartEditor::onExactShape ()
{
   QDialog dialog (this);
   dialog.setWindowTitle (T ("Exact shape"));
   Theme::applyTitleBar (&dialog);
   auto *root = new QVBoxLayout (&dialog);
   auto *columns = new QHBoxLayout;
   auto *form = new QFormLayout;
   form->setLabelAlignment (Qt::AlignRight | Qt::AlignVCenter);
   columns->addLayout (form);
   root->addLayout (columns);

   const Drawing &drawing = canvas_->drawing ();
   const bool haveOutline = !drawing.isEmpty ();
   const QPointF centre = haveOutline ? canvas_->partCentre () : QPointF (lastShape.a / 2.0, lastShape.b / 2.0);
   auto *kind = new QComboBox;
   kind->addItem (Theme::icon (QStringLiteral ("rectangle")), T ("Rectangle"));
   kind->addItem (Theme::icon (QStringLiteral ("circle")), T ("Circle"));
   kind->addItem (Theme::icon (QStringLiteral ("shape")), T ("Slot (oblong hole)"));
   kind->addItem (Theme::icon (QStringLiteral ("polygon")), T ("Regular polygon"));
   kind->addItem (Theme::icon (QStringLiteral ("pattern")), T ("Holes on a circle (bolt circle)"));
   auto *a = mmBox (0.1, 100000, lastShape.a);
   auto *b = mmBox (0.1, 100000, lastShape.b);
   auto *radius = mmBox (0, 50000, lastShape.radius);
   radius->setSpecialValueText (T ("Sharp"));
   auto *sides = countBox (3, 64, lastShape.sides);
   auto *boltHole = mmBox (0.1, 100000, lastShape.boltHole);
   auto *boltCount = countBox (2, 360, lastShape.boltCount);
   auto *angle = mmBox (-360, 360, lastShape.angle, QStringLiteral ("°"), 2);
   auto *x = mmBox (-100000, 100000, centre.x ());
   auto *y = mmBox (-100000, 100000, centre.y ());
   auto *as = new QComboBox;
   as->addItem (T ("Outer contour"));
   as->addItem (T ("Hole"));
   as->setCurrentIndex (haveOutline && holeRadio_->isChecked () ? 1 : 0);
   as->setEnabled (haveOutline);

   FormRows rows {form, &dialog, {}};
   rows.add (T ("Shape"), kind);
   QLabel *labelA = rows.add (QString (), a);
   QLabel *labelB = rows.add (QString (), b);
   rows.add (T ("Corner radius"), radius);
   rows.add (T ("Sides"), sides);
   rows.add (T ("Hole diameter"), boltHole);
   rows.add (T ("Holes"), boltCount);
   rows.add (T ("Angle"), angle);
   rows.add (T ("Centre X"), x);
   rows.add (T ("Centre Y"), y);
   rows.add (T ("Add as"), as);

   auto *preview = new ShapePreview (drawing);
   columns->addSpacing (12);
   columns->addWidget (preview, 1);
   auto *note = new QLabel (T ("Positions in mm, X to the right and Y down. The centre of the part is %1 · %2.")
                               .arg (QLocale ().toString (centre.x (), 'f', 1), QLocale ().toString (centre.y (), 'f', 1)));
   note->setObjectName (QStringLiteral ("hint"));
   note->setWordWrap (true);
   root->addWidget (note);
   root->addWidget (okCancel (&dialog, T ("Add")));

   // What the fields describe.
   auto build = [&] () -> QVector<QPolygonF> {
      const QPointF c (x->value (), y->value ());
      switch (kind->currentIndex ()) {
         case 0:
            return {turnedRing (PartGeometry::rectangle (c, a->value (), b->value (), radius->value ()), c, angle->value ())};
         case 1:
            return {PartGeometry::circle (c, a->value ())};
         case 2:
            return {PartGeometry::slot (c, a->value (), b->value (), angle->value ())};
         case 3:
            return {PartGeometry::regularPolygon (c, a->value (), sides->value (), angle->value ())};
         default:
            return boltRings (c, a->value (), boltHole->value (), boltCount->value (), angle->value ());
      }
   };
   auto refresh = [&] {
      const int k = kind->currentIndex ();
      labelA->setText (k == 0 ? T ("Width") : k == 1 ? T ("Diameter") : k == 2 ? T ("Length") : k == 3 ? T ("Diameter across corners") : T ("Circle diameter"));
      labelB->setText (k == 2 ? T ("Width") : T ("Height"));
      rows.show ([&] (QWidget *f) {
         if (f == b) return k == 0 || k == 2;
         if (f == radius) return k == 0;
         if (f == sides) return k == 3;
         if (f == boltHole || f == boltCount) return k == 4;
         if (f == as) return k != 4;
         if (f == angle) return k != 1;
         return true;
      });
      preview->setAdded (build (), kind->currentIndex () == 4 || as->currentIndex () == 1);
   };
   kind->setCurrentIndex (lastShape.kind);
   QObject::connect (kind, QOverload<int>::of (&QComboBox::currentIndexChanged), &dialog, refresh);
   QObject::connect (as, QOverload<int>::of (&QComboBox::currentIndexChanged), &dialog, refresh);
   for (QDoubleSpinBox *box : {a, b, radius, boltHole, angle, x, y}) {
      watch (box, [&] { preview->setAdded (build (), kind->currentIndex () == 4 || as->currentIndex () == 1); });
   }
   for (QSpinBox *box : {sides, boltCount}) {
      watch (box, [&] { preview->setAdded (build (), kind->currentIndex () == 4 || as->currentIndex () == 1); });
   }
   refresh ();
   dialog.resize (620, 0);
   if (dialog.exec () != QDialog::Accepted) {
      canvas_->setFocus ();
      return;
   }
   lastShape = {kind->currentIndex (), a->value (), b->value (), radius->value (), angle->value (), sides->value (), boltHole->value (), boltCount->value ()};
   const QVector<QPolygonF> shapes = build ();
   if (kind->currentIndex () == 4) {
      if (!haveOutline) {
         message_->setText (T ("Draw the outer contour first; holes go inside."));
         return;
      }
      const int added = canvas_->addHoles (shapes);
      message_->setText (added == shapes.size () ? T ("%1 holes added on the circle.").arg (added)
                                                 : T ("%1 of %2 holes added: the rest would not fit in the part.").arg (added).arg (shapes.size ()));
      canvas_->setFocus ();
      return;
   }
   canvas_->setDrawingHole (as->currentIndex () == 1);
   canvas_->addShape (shapes.front ()); // a new outline checks "Hole" for what comes next
   canvas_->setDrawingHole (holeRadio_->isChecked ());
   if (as->currentIndex () == 0 && !canvas_->drawing ().isEmpty ()) {
      canvas_->fitView ();
   }
   canvas_->setFocus ();
}

void PartEditor::onSize ()
{
   const Drawing &d = canvas_->drawing ();
   if (d.isEmpty ()) {
      message_->setText (T ("Draw the outer contour first."));
      return;
   }
   const QRectF box = d.rings[0].boundingRect ();
   QDialog dialog (this);
   dialog.setWindowTitle (T ("Size of the part"));
   Theme::applyTitleBar (&dialog);
   auto *w = mmBox (0.1, 100000, box.width ());
   auto *h = mmBox (0.1, 100000, box.height ());
   auto *keep = new QCheckBox (T ("Keep the proportions"));
   keep->setChecked (true);
   bool busy = false;
   QObject::connect (w, QOverload<double>::of (&QDoubleSpinBox::valueChanged), &dialog, [&] (double v) {
      if (keep->isChecked () && !busy) {
         busy = true;
         h->setValue (v * box.height () / box.width ());
         busy = false;
      }
   });
   QObject::connect (h, QOverload<double>::of (&QDoubleSpinBox::valueChanged), &dialog, [&] (double v) {
      if (keep->isChecked () && !busy) {
         busy = true;
         w->setValue (v * box.width () / box.height ());
         busy = false;
      }
   });
   auto *form = new QFormLayout;
   form->setLabelAlignment (Qt::AlignRight | Qt::AlignVCenter);
   form->addRow (T ("Width"), w);
   form->addRow (T ("Height"), h);
   form->addRow (QString (), keep);
   auto *note = new QLabel (T ("Now %1 × %2 mm. The holes and bend lines are stretched with the part.").arg (QLocale ().toString (box.width (), 'f', 2), QLocale ().toString (box.height (), 'f', 2)));
   note->setObjectName (QStringLiteral ("hint"));
   note->setWordWrap (true);
   auto *v = new QVBoxLayout (&dialog);
   v->addLayout (form);
   v->addWidget (note);
   v->addWidget (okCancel (&dialog, T ("Apply")));
   if (dialog.exec () == QDialog::Accepted) {
      canvas_->scaleTo (w->value (), h->value ());
   }
   canvas_->setFocus ();
}

void PartEditor::onCorners ()
{
   if (canvas_->drawing ().isEmpty ()) {
      message_->setText (T ("Draw the outer contour first."));
      return;
   }
   static double lastRadius = 5.0;
   static int lastKind = 0;
   static bool lastHoles = false;
   const bool onHole = canvas_->selectedHole () > 0;
   QDialog dialog (this);
   dialog.setWindowTitle (T ("Corners"));
   Theme::applyTitleBar (&dialog);
   auto *kind = new QComboBox;
   kind->addItem (T ("Rounded"));
   kind->addItem (T ("Chamfered"));
   kind->setCurrentIndex (lastKind);
   auto *size = mmBox (0.01, 10000, lastRadius);
   auto *holes = new QCheckBox (T ("The holes too"));
   holes->setChecked (lastHoles);
   holes->setVisible (!onHole);
   auto *form = new QFormLayout;
   form->setLabelAlignment (Qt::AlignRight | Qt::AlignVCenter);
   auto *sizeLabel = new QLabel;
   form->addRow (T ("Corners"), kind);
   form->addRow (sizeLabel, size);
   form->addRow (QString (), holes);
   auto refresh = [&] { sizeLabel->setText (kind->currentIndex () == 0 ? T ("Radius") : T ("Distance")); };
   QObject::connect (kind, QOverload<int>::of (&QComboBox::currentIndexChanged), &dialog, refresh);
   refresh ();
   auto *note = new QLabel (onHole ? T ("Only the corners of the selected hole.")
                                   : T ("Every corner of the outline, inside and outside. Where a side is too short, the radius is made smaller."));
   note->setObjectName (QStringLiteral ("hint"));
   note->setWordWrap (true);
   auto *v = new QVBoxLayout (&dialog);
   v->addLayout (form);
   v->addWidget (note);
   v->addWidget (okCancel (&dialog, T ("Apply")));
   if (dialog.exec () == QDialog::Accepted) {
      lastRadius = size->value ();
      lastKind = kind->currentIndex ();
      lastHoles = holes->isChecked ();
      canvas_->roundCorners (size->value (), kind->currentIndex () == 1, holes->isChecked ());
   }
   canvas_->setFocus ();
}

void PartEditor::onPattern ()
{
   const int source = patternSource ();
   if (source <= 0) {
      message_->setText (T ("Draw a hole first (or select one with “Edit points”): the pattern copies it."));
      return;
   }
   static int lastMode = 0, lastCopies = 6, lastColumns = 3, lastRows = 2;
   static double lastTotal = 360.0, lastDx = 30.0, lastDy = 30.0;
   const Drawing &drawing = canvas_->drawing ();
   const QPolygonF hole = drawing.rings[source];
   QDialog dialog (this);
   dialog.setWindowTitle (T ("Pattern"));
   Theme::applyTitleBar (&dialog);
   auto *root = new QVBoxLayout (&dialog);
   auto *columnsRow = new QHBoxLayout;
   auto *form = new QFormLayout;
   form->setLabelAlignment (Qt::AlignRight | Qt::AlignVCenter);
   columnsRow->addLayout (form);
   root->addLayout (columnsRow);

   auto *mode = new QComboBox;
   mode->addItem (Theme::icon (QStringLiteral ("pattern")), T ("Round a centre"));
   mode->addItem (Theme::icon (QStringLiteral ("parts")), T ("In rows and columns"));
   mode->setCurrentIndex (lastMode);
   auto *copies = countBox (2, 360, lastCopies);
   auto *total = mmBox (-360, 360, lastTotal, QStringLiteral ("°"));
   const QPointF centre = canvas_->partCentre ();
   auto *x = mmBox (-100000, 100000, centre.x ());
   auto *y = mmBox (-100000, 100000, centre.y ());
   auto *columns = countBox (1, 200, lastColumns);
   auto *rowsBox = countBox (1, 200, lastRows);
   auto *dx = mmBox (-100000, 100000, lastDx);
   auto *dy = mmBox (-100000, 100000, lastDy);
   FormRows rows {form, &dialog, {}};
   rows.add (T ("Copies"), mode);
   rows.add (T ("How many, with the original"), copies);
   rows.add (T ("Spread over"), total);
   rows.add (T ("Centre X"), x);
   rows.add (T ("Centre Y"), y);
   rows.add (T ("Columns"), columns);
   rows.add (T ("Rows"), rowsBox);
   rows.add (T ("Distance in X"), dx);
   rows.add (T ("Distance in Y"), dy);
   auto *preview = new ShapePreview (drawing);
   columnsRow->addSpacing (12);
   columnsRow->addWidget (preview, 1);
   auto *note = new QLabel (T ("Copies of the selected hole (or of the last one drawn). Copies that would leave the part or touch another hole are left out."));
   note->setObjectName (QStringLiteral ("hint"));
   note->setWordWrap (true);
   root->addWidget (note);
   root->addWidget (okCancel (&dialog, T ("Add")));

   auto build = [&] {
      return mode->currentIndex () == 0 ? aroundRings (hole, copies->value (), QPointF (x->value (), y->value ()), total->value ())
                                        : gridRings (hole, columns->value (), rowsBox->value (), dx->value (), dy->value ());
   };
   auto refresh = [&] {
      const bool round = mode->currentIndex () == 0;
      rows.show ([&] (QWidget *f) {
         if (f == mode) return true;
         const bool roundField = f == copies || f == total || f == x || f == y;
         return round == roundField;
      });
      preview->setAdded (build ());
   };
   QObject::connect (mode, QOverload<int>::of (&QComboBox::currentIndexChanged), &dialog, refresh);
   for (QDoubleSpinBox *box : {total, x, y, dx, dy}) {
      watch (box, [&] { preview->setAdded (build ()); });
   }
   for (QSpinBox *box : {copies, columns, rowsBox}) {
      watch (box, [&] { preview->setAdded (build ()); });
   }
   refresh ();
   dialog.resize (620, 0);
   if (dialog.exec () != QDialog::Accepted) {
      canvas_->setFocus ();
      return;
   }
   lastMode = mode->currentIndex ();
   lastCopies = copies->value ();
   lastTotal = total->value ();
   lastColumns = columns->value ();
   lastRows = rowsBox->value ();
   lastDx = dx->value ();
   lastDy = dy->value ();
   const QVector<QPolygonF> wanted = build ();
   const int added = canvas_->addHoles (wanted);
   message_->setText (added == wanted.size () ? T ("%1 copies added.").arg (added)
                                              : T ("%1 of %2 copies added: the rest would leave the part or touch another hole.").arg (added).arg (wanted.size ()));
   canvas_->setFocus ();
}

void PartEditor::setDefaultName (const QString &name)
{
   name_->setText (name);
   nameEdited_ = false;
}

void PartEditor::setPart (const nestalis::Part &part)
{
   setWindowTitle (T ("Edit part"));
   okButton_->setText (T ("Save changes"));
   name_->setText (QString::fromStdString (part.id));
   nameEdited_ = true;
   quantity_->setValue (qMax (1, part.copies));
   canvas_->setDrawing (PartGeometry::fromPart (part), false);
   holeRadio_->setChecked (true);
}

nestalis::Part PartEditor::part () const
{
   nestalis::Part part;
   part.id = name_->text ().trimmed ().toStdString ();
   part.copies = quantity_->value ();
   PartGeometry::toPart (canvas_->drawing (), part);
   return part;
}

void PartEditor::generateRandom ()
{
   QString what;
   const Drawing drawing = PartGeometry::randomDrawing (*QRandomGenerator::global (), &what);
   canvas_->setDrawing (drawing, true);
   if (!nameEdited_) {
      name_->setText (what);
   }
   holeRadio_->setChecked (true);
   message_->setText (T ("Generated: %1. You can touch it up with “Edit points” or press again to try another.").arg (what));
}

void PartEditor::onChanged ()
{
   const Drawing &drawing = canvas_->drawing ();
   undoButton_->setEnabled (canvas_->canUndo ());
   if (drawing.isEmpty ()) {
      info_->setText (T ("No outline yet"));
      outlineRadio_->setChecked (true);
      return;
   }
   const QRectF box = drawing.rings[0].boundingRect ();
   int points = 0;
   for (const QPolygonF &ring : drawing.rings) {
      points += ring.size ();
   }
   QString text = T ("%1 × %2 mm  ·  %3 cm²  ·  %4 points")
                     .arg (QLocale ().toString (box.width (), 'f', 1))
                     .arg (QLocale ().toString (box.height (), 'f', 1))
                     .arg (QLocale ().toString (PartGeometry::area (drawing) / 100.0, 'f', 1))
                     .arg (points);
   if (drawing.rings.size () > 1) {
      text += T ("  ·  %1 %2").arg (drawing.rings.size () - 1).arg (drawing.rings.size () == 2 ? T ("hole") : T ("holes"));
   }
   if (!drawing.marks.isEmpty ()) {
      text += QStringLiteral ("  ·  ") + T ("%1 bend lines").arg (drawing.marks.size ());
   }
   info_->setText (text);
}

void PartEditor::accept ()
{
   const QString problem = PartGeometry::validate (canvas_->drawing ());
   if (!problem.isEmpty ()) {
      QMessageBox::information (this, windowTitle (), T ("The part cannot be used yet:\n\n%1").arg (problem));
      return;
   }
   if (name_->text ().trimmed ().isEmpty ()) {
      name_->setText (T ("Part"));
   }
   QDialog::accept ();
}

void PartEditor::onOpen ()
{
   const QString path = QFileDialog::getOpenFileName (this, T ("Open part"), QString (), T ("SVG drawings (*.svg);;All files (*)"));
   if (path.isEmpty ()) {
      return;
   }
   std::vector<nestalis::Part> parts;
   QString error;
   if (!PartIo::readFile (path, parts, &error) || parts.empty ()) {
      QMessageBox::warning (this, windowTitle (),
                            T ("No part could be read from:\n%1%2").arg (path, error.isEmpty () ? QString () : QStringLiteral ("\n\n") + error));
      return;
   }
   canvas_->setDrawing (PartGeometry::fromPart (parts.front ()), true);
   name_->setText (parts.front ().id.empty () ? QFileInfo (path).completeBaseName () : QString::fromStdString (parts.front ().id));
   nameEdited_ = true;
   quantity_->setValue (qMax (1, parts.front ().copies));
   holeRadio_->setChecked (true);
   message_->setText (parts.size () > 1 ? T ("The file has %1 parts; the first one has been opened. To load them all use “Open…” "
                                             "in the main window.").arg (parts.size ())
                                       : T ("Part opened."));
}

void PartEditor::onSave ()
{
   const QString problem = PartGeometry::validate (canvas_->drawing ());
   if (!problem.isEmpty ()) {
      QMessageBox::information (this, windowTitle (), T ("The part cannot be saved yet:\n\n%1").arg (problem));
      return;
   }
   const QString suggested = (name_->text ().trimmed ().isEmpty () ? T ("part") : name_->text ().trimmed ()) + QStringLiteral (".svg");
   const QString path = QFileDialog::getSaveFileName (this, T ("Save part"), suggested, T ("SVG drawing (*.svg)"));
   if (path.isEmpty ()) {
      return;
   }
   if (PartIo::writeFile (path, {part ()})) {
      message_->setText (T ("Part saved in %1").arg (path));
   } else {
      QMessageBox::warning (this, windowTitle (), T ("Could not write the file:\n%1").arg (path));
   }
}
