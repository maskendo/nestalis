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

public slots:
   void accept () override;

private slots:
   void onChanged ();
   void onOpen ();
   void onSave ();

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
   bool nameEdited_ {false};
};
