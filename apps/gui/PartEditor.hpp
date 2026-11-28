#pragma once
#include "nestalis/Part.hpp"

#include <QDialog>

class PartCanvas;
class QAbstractButton;
class QLabel;
class QLineEdit;
class QPushButton;
class QSpinBox;

/**
 * Dialog to draw a part (or edit an existing one): outline, holes, name and quantity.
 * It can also generate a random part and read / write a part as an SVG file.
 */
class PartEditor : public QDialog
{
   Q_OBJECT

public:
   explicit PartEditor (QWidget *parent = nullptr);

   /// Loads an existing part to edit it.
   void setPart (const nestalis::Part &part);

   /// The part drawn (valid once the dialog has been accepted).
   nestalis::Part part () const;

   /// Suggested name for a new part.
   void setDefaultName (const QString &name);

   /// Replaces the drawing by a random part.
   void generateRandom ();

   PartCanvas *canvas () const { return canvas_; }

   /// Copies of a hole around @p centre: @p copies in all (the original included), spread over
   /// @p totalAngle degrees (360: the whole turn). Returns how many were added.
   int patternAround (int hole, int copies, const QPointF &centre, double totalAngle);
   /// Copies of a hole in @p columns × @p rows, @p dx and @p dy apart. Returns how many were added.
   int patternGrid (int hole, int columns, int rows, double dx, double dy);
   /// @p count holes of @p holeDiameter on a circle of @p circleDiameter round @p centre, the first
   /// at @p startAngle degrees (0: to the right, anticlockwise). Returns how many were added.
   int boltCircle (const QPointF &centre, double circleDiameter, double holeDiameter, int count, double startAngle);

   /// The angle of the turn buttons, in degrees.
   double turnAngle () const;

public slots:
   void accept () override;

private slots:
   void onChanged ();
   void onOpen ();
   void onSave ();
   void onExactShape ();
   void onSize ();
   void onCorners ();
   void onPattern ();
   void updateTarget ();

private:
   PartCanvas *canvas_ {nullptr};
   QLineEdit *name_ {nullptr};
   QSpinBox *quantity_ {nullptr};
   QLabel *info_ {nullptr};
   QLabel *hint_ {nullptr};
   QLabel *message_ {nullptr};
   QLabel *coords_ {nullptr};
   QPushButton *undoButton_ {nullptr};
   QPushButton *okButton_ {nullptr};
   QAbstractButton *outlineRadio_ {nullptr};
   QAbstractButton *holeRadio_ {nullptr};
   class QComboBox *angle_ {nullptr};
   QLabel *target_ {nullptr};
   class QToolButton *dimsButton_ {nullptr};
   /// The hole the copy tools start from: the selected one, or the last drawn; -1 if none.
   int patternSource () const;
   bool nameEdited_ {false};
};
