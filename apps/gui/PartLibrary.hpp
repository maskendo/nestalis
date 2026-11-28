#pragma once
#include "nestalis/Part.hpp"

#include <QDialog>
#include <QPainterPath>
#include <QString>
#include <QStringList>

#include <functional>
#include <vector>

class QFormLayout;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;
class QSpinBox;
class QDoubleSpinBox;
class RegionPreview;

/**
 * Parametric parts: common shapes of sheet-metal work made from a few measures (a flange from
 * its diameters and bolt holes, a gear from its module and teeth...). Pick one, type the measures,
 * see it, add it to the list.
 */
namespace PartLibrary
{
struct Param {
   const char *key;
   const char *label;
   double min, max, value;
   int decimals; ///< 0: a count
   const char *suffix;
};

struct Shape {
   const char *id;
   const char *name;
   const char *description;
   std::vector<Param> params;
   /// The outline (and holes) in mm, y down; even-odd: holes are subpaths inside.
   std::function<QPainterPath (const std::vector<double> &)> build;
   /// Why the measures cannot make the shape, or empty.
   std::function<QString (const std::vector<double> &)> check;
   /// Default name for the part from its measures.
   std::function<QString (const std::vector<double> &)> partName;
};

const std::vector<Shape> &shapes ();
/// The group a shape is listed under ("Plates", "Round", "Mechanical"...), and the groups in order.
QString category (const Shape &shape);
QStringList categories ();

/// "My parts": parts of one's own (drawn, imported, made in the editor) kept to use again in
/// other jobs, in mis_piezas.svg in the user's application data.
std::vector<nestalis::Part> myParts ();
bool setMyParts (const std::vector<nestalis::Part> &parts);
/// Adds a part to "My parts" (one of the same name is replaced). Its quantity is kept as 1.
bool addMyPart (const nestalis::Part &part);

/// The part for `shape` with `values` (one per parameter): one region, holes included. Empty
/// shape if the measures are not valid.
nestalis::Part make (const Shape &shape, const std::vector<double> &values, const QString &name, int copies);
} // namespace PartLibrary

class PartLibraryDialog : public QDialog
{
   Q_OBJECT

public:
   explicit PartLibraryDialog (QWidget *parent = nullptr);

   /// The part to add (empty shape if the measures are not valid).
   nestalis::Part part () const;
   /// Selects a part of "My parts" by name.
   bool selectMyPart (const QString &name);

signals:
   /// "Add and continue": a part for the list, with the dialog still open for the next one.
   void added (const nestalis::Part &part);

public:

   // For tests.
   bool selectShape (const QString &id);
   bool setValue (const QString &key, double value);
   QString problem () const;
   void setSearch (const QString &text);
   int visibleShapes () const;

private:
   void showShape (int index);
   void showMyPart (int index);
   void rebuild ();
   std::vector<double> values () const;

   void filter (const QString &text);
   QListWidget *list_ {nullptr};
   QLineEdit *search_ {nullptr};
   QLabel *title_ {nullptr};
   QLabel *description_ {nullptr};
   QFormLayout *form_ {nullptr};
   QWidget *formHost_ {nullptr};
   std::vector<QDoubleSpinBox *> fields_;
   QLineEdit *name_ {nullptr};
   QSpinBox *copies_ {nullptr};
   RegionPreview *preview_ {nullptr};
   QLabel *summary_ {nullptr};
   QPushButton *ok_ {nullptr};
   int current_ {-1};
   int mine_ {-1}; ///< the part of "My parts" shown, or -1
   std::vector<nestalis::Part> myParts_;
   QPushButton *forget_ {nullptr};
   QPushButton *addMore_ {nullptr};
   bool nameEdited_ {false};
   QString problem_;
};
