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
         return "Click to mark points. To close: double click, Enter or click on the first point. "
                "Right button or Backspace removes the last point.";
      case PartCanvas::Tool::Rectangle:
         return "Drag from one corner to the opposite one.";
      case PartCanvas::Tool::Circle:
         return "Drag from the centre outwards.";
      case PartCanvas::Tool::Edit:
         return "Drag a point to move it, or the inside of an outline to shift it. Double click on a "
                "side adds a point; right click on a point removes it; Del deletes the selection.";
   }
   return "";
}
} // namespace

PartEditor::PartEditor (QWidget *parent)
   : QDialog (parent)
{
   setWindowTitle (T ("Draw part"));
   resize (1100, 760);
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
   auto *openButton = new QPushButton (Theme::icon (QStringLiteral ("open")), T ("Open part…"));
   auto *saveButton = new QPushButton (Theme::icon (QStringLiteral ("save")), T ("Save part…"));
   openButton->setToolTip (T ("Loads a part from an SVG file to see or change it"));
   saveButton->setToolTip (T ("Saves this part to an SVG file"));

   auto *side = new QVBoxLayout;
   side->addWidget (toolBox);
   side->addWidget (targetBox);
   side->addWidget (gridBox);
   side->addWidget (randomButton);
   side->addSpacing (6);
   side->addWidget (undoButton_);
   side->addWidget (clearButton);
   side->addWidget (fitButton);
   side->addStretch (1);
   side->addWidget (openButton);
   side->addWidget (saveButton);
   auto *sideWidget = new QWidget;
   sideWidget->setLayout (side);
   sideWidget->setFixedWidth (230);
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

   auto *canvasColumn = new QVBoxLayout;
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
