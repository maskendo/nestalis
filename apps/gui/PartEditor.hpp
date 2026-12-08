#pragma once
#include "nestalis/Model3D.hpp"
#include "nestalis/Part.hpp"

#include <QDialog>

#include <functional>
#include <QVector>

class PartCanvas;
class QAbstractButton;
class QCheckBox;
class QDoubleSpinBox;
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

   // ---- 3D -----------------------------------------------------------------------------------
   /// Shows (or hides) the part in 3D beside the drawing.
   void show3D (bool on);
   bool is3DShown () const;
   class View3D *view3D () const { return view3d_; }
   /// The solid last shown (flat or folded).
   const nestalis::Solid3D &solid3D () const { return solid3d_; }
   /// The sheet the part is cut from (the job's material): its thickness (mm) and density (g/cm³).
   void setSheet (double thickness, double density);
   /// Folded along its bend lines, or flat.
   void setFolded (bool folded);
   /// How bend line @p index folds (degrees, + up, − down, 0 only marked).
   void setBendAngle (int index, double degrees);
   /// Writes the solid as STL or OBJ (by the file's extension).
   bool export3D (const QString &path, QString *error = nullptr);
   /// Builds the solid again from the drawing (it is done by itself a moment after each change).
   void rebuild3D (bool keepView = true);

public slots:
   void accept () override;

protected:
   void showEvent (QShowEvent *e) override;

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
   // 3D
   class QPushButton *view3dButton_ {nullptr};
   class QPushButton *deleteButton_ {nullptr};
   void onSidePicked (int ring, int edge);

public:
   /// For the checks: answers the side dialog instead of the user (sets the values, returns true to accept).
   std::function<bool (class DecimalSpinBox *distance, class DecimalSpinBox *angle)> pendingSide_;

private:
   QWidget *panel3d_ {nullptr};
   QWidget *canvasWidget_ {nullptr}; ///< the drawing with its bar (hidden while the 3D view is over the whole window)
   class QToolButton *expand3d_ {nullptr};
   class QSplitter *split_ {nullptr};
   QVector<class QToolButton *> barTexts_; ///< buttons of the bar with a text: icons only while the 3D is shown
   class View3D *view3d_ {nullptr};
   QCheckBox *folded_ {nullptr};
   QDoubleSpinBox *thickness3d_ {nullptr};
   QDoubleSpinBox *radius3d_ {nullptr};
   QDoubleSpinBox *kFactor3d_ {nullptr};
   class QTableWidget *bends3d_ {nullptr};
   QLabel *summary3d_ {nullptr};
   class QTimer *rebuild3dTimer_ {nullptr};
   nestalis::Solid3D solid3d_;
   double density_ {7.85};
   bool fillingBends_ {false};
   void fillBendTable ();
   void build3DPanel ();
   void balance3D (); ///< the drawing and the 3D view share the width
   /// The hole the copy tools start from: the selected one, or the last drawn; -1 if none.
   int patternSource () const;
   bool nameEdited_ {false};
};
