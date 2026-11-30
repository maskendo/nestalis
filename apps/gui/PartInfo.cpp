#include "PartInfo.hpp"
#include "I18n.hpp"
#include "ManualLayout.hpp"
#include "NestView.hpp"
#include "Theme.hpp"

#include "nestalis/Config.hpp"
#include "nestalis/Geometry.hpp"

#include <QApplication>
#include <QDialogButtonBox>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLocale>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QSpinBox>
#include <QStyle>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>

using namespace nestalis;

namespace
{
QString T (const char *text)
{
   return I18n::text (text);
}

constexpr double kScale = static_cast<double> (Config::SCALE);

QString num (double value, int decimals)
{
   return QLocale ().toString (value, 'f', decimals);
}

double ringLength (const Ring &r)
{
   double l = 0.0;
   for (size_t i = 0; i < r.size (); ++i) {
      const Point &a = r[i], &b = r[(i + 1) % r.size ()];
      l += std::hypot (static_cast<double> (b.x - a.x), static_cast<double> (b.y - a.y));
   }
   return l / kScale;
}

/// The part, alone and as large as fits, with its size along two sides.
class PartPicture : public QWidget
{
public:
   PartPicture (const Part &part, QColor color) : part_ (part), color_ (std::move (color)) { setMinimumSize (220, 200); }

protected:
   void paintEvent (QPaintEvent *) override
   {
      QPainter p (this);
      p.setRenderHint (QPainter::Antialiasing);
      const Theme::Palette &c = Theme::colors ();
      p.setPen (Qt::NoPen);
      p.setBrush (c.canvas);
      p.drawRoundedRect (rect (), 10, 10);
      const QPainterPath path = NestView::toPath (part_.shape);
      const QRectF b = path.boundingRect ();
      if (b.isEmpty ()) {
         return;
      }
      const QRectF area = QRectF (rect ()).adjusted (34, 16, -16, -34);
      const double s = std::min (area.width () / b.width (), area.height () / b.height ());
      const QPointF origin (area.center ().x () - b.center ().x () * s, area.center ().y () - b.center ().y () * s);
      p.save ();
      p.translate (origin);
      p.scale (s, s);
      QPen pen (color_.darker (180), 1.4);
      pen.setCosmetic (true);
      p.setPen (pen);
      p.setBrush (color_);
      p.drawPath (path);
      QPen dash (QColor (20, 24, 32, 200), 1.2, Qt::DashLine);
      dash.setCosmetic (true);
      p.setPen (dash);
      for (const Ring &m : part_.marks) {
         QPainterPath line;
         for (size_t k = 0; k < m.size (); ++k) {
            const QPointF q (m[k].x / kScale, m[k].y / kScale);
            k == 0 ? line.moveTo (q) : line.lineTo (q);
         }
         p.drawPath (line);
      }
      p.restore ();
      // Dimension lines: width under it, height on its left.
      const QRectF on (origin.x () + b.left () * s, origin.y () + b.top () * s, b.width () * s, b.height () * s);
      p.setPen (QPen (c.muted, 1));
      const double y = on.bottom () + 12, x = on.left () - 12;
      p.drawLine (QPointF (on.left (), y), QPointF (on.right (), y));
      p.drawLine (QPointF (x, on.top ()), QPointF (x, on.bottom ()));
      for (double e : {on.left (), on.right ()}) {
         p.drawLine (QPointF (e, y - 4), QPointF (e, y + 4));
      }
      for (double e : {on.top (), on.bottom ()}) {
         p.drawLine (QPointF (x - 4, e), QPointF (x + 4, e));
      }
      QFont f = font ();
      f.setPointSizeF (f.pointSizeF () * 0.9);
      p.setFont (f);
      p.setPen (c.text);
      p.drawText (QRectF (on.left (), y + 2, on.width (), 18), Qt::AlignHCenter | Qt::AlignTop, num (b.width (), 1));
      p.save ();
      p.translate (x - 4, on.center ().y ());
      p.rotate (-90);
      p.drawText (QRectF (-on.height () / 2, -18, on.height (), 16), Qt::AlignCenter, num (b.height (), 1));
      p.restore ();
   }

private:
   Part part_;
   QColor color_;
};
} // namespace

/// The sheet filled with copies of the part.
class SheetPicture : public QWidget
{
public:
   SheetPicture (Box sheet, QColor color) : sheet_ (sheet), color_ (std::move (color)) { setMinimumSize (300, 150); }
   void setParts (std::vector<Polygon> parts)
   {
      parts_ = std::move (parts);
      update ();
   }

protected:
   void paintEvent (QPaintEvent *) override
   {
      QPainter p (this);
      p.setRenderHint (QPainter::Antialiasing);
      const Theme::Palette &c = Theme::colors ();
      const double w = (sheet_.max_x - sheet_.min_x) / kScale, h = (sheet_.max_y - sheet_.min_y) / kScale;
      if (w <= 0 || h <= 0) {
         return;
      }
      const QRectF area = QRectF (rect ()).adjusted (4, 4, -4, -4);
      const double s = std::min (area.width () / w, area.height () / h);
      const QRectF on (area.center ().x () - w * s / 2, area.center ().y () - h * s / 2, w * s, h * s);
      p.setPen (QPen (c.sheetBorder, 1));
      p.setBrush (c.sheet);
      p.drawRect (on);
      p.translate (on.topLeft ());
      p.scale (s, s);
      p.translate (-sheet_.min_x / kScale, -sheet_.min_y / kScale);
      QPen pen (color_.darker (180), 0.8);
      pen.setCosmetic (true);
      p.setPen (pen);
      p.setBrush (color_);
      for (const Polygon &poly : parts_) {
         p.drawPath (NestView::toPath (poly));
      }
   }

private:
   Box sheet_;
   QColor color_;
   std::vector<Polygon> parts_;
};

PartFigures PartInfoDialog::figures (const PartInfoInput &in)
{
   PartFigures f;
   const Box b = Geometry::boundingBox (in.part.shape.outer);
   f.width = (b.max_x - b.min_x) / kScale;
   f.height = (b.max_y - b.min_y) / kScale;
   f.area = static_cast<double> (Geometry::area (in.part.shape)) / (kScale * kScale);
   f.cutLength = ringLength (in.part.shape.outer);
   for (const Ring &h : in.part.shape.holes) {
      f.cutLength += ringLength (h);
   }
   f.contours = 1 + static_cast<int> (in.part.shape.holes.size ());
   // mm² × mm = mm³; / 1000 = cm³; × g/cm³ = g; / 1000 = kg
   f.kg = f.area * in.material.thickness * in.material.density / 1e6;
   f.materialCost = f.kg * in.material.pricePerKg;
   f.cutSeconds = (in.cut.feed > 0.0 ? f.cutLength / in.cut.feed * 60.0 : 0.0) + f.contours * in.cut.pierceSeconds;
   f.cutCost = f.cutSeconds / 3600.0 * in.cut.costPerHour;
   return f;
}

PartInfoDialog::PartInfoDialog (PartInfoInput input, QWidget *parent) : QDialog (parent), in_ (std::move (input))
{
   setWindowTitle (T ("Part details"));
   const PartFigures f = figures (in_);
   auto *v = new QVBoxLayout (this);
   v->setSpacing (12);

   auto *name = new QLabel (QString::fromStdString (in_.part.id));
   name->setObjectName (QStringLiteral ("viewTitle"));
   v->addWidget (name);

   auto *top = new QHBoxLayout;
   top->setSpacing (16);
   top->addWidget (new PartPicture (in_.part, in_.color), 1);
   auto *grid = new QGridLayout;
   grid->setHorizontalSpacing (14);
   grid->setVerticalSpacing (6);
   int row = 0;
   const auto add = [&] (const QString &label, const QString &value, const QString &tip = QString ()) {
      auto *l = new QLabel (label);
      l->setObjectName (QStringLiteral ("fieldLabel"));
      auto *val = new QLabel (value);
      val->setObjectName (QStringLiteral ("partFigure"));
      val->setTextInteractionFlags (Qt::TextSelectableByMouse);
      val->setToolTip (tip);
      grid->addWidget (l, row, 0);
      grid->addWidget (val, row, 1);
      ++row;
   };
   add (T ("Size"), T ("%1 × %2 mm").arg (num (f.width, 1), num (f.height, 1)));
   add (T ("Area"), f.area >= 1e6 ? T ("%1 m²").arg (num (f.area / 1e6, 3)) : T ("%1 cm²").arg (num (f.area / 100.0, 1)),
        T ("Of the material, holes taken off"));
   add (T ("Cut length"), f.cutLength >= 1000.0 ? T ("%1 m").arg (num (f.cutLength / 1000.0, 2)) : T ("%1 mm").arg (num (f.cutLength, 0)),
        T ("The outline and every hole"));
   add (T ("Pierces"), QString::number (f.contours), T ("One for the outline and one for every hole"));
   add (T ("Weight"), f.kg >= 1.0 ? T ("%1 kg").arg (num (f.kg, 2)) : T ("%1 g").arg (num (f.kg * 1000.0, 0)),
        T ("%1, %2 mm").arg (in_.material.name, num (in_.material.thickness, 1)));
   add (T ("Material"), num (f.materialCost, 2) + T (" €"), T ("Its weight at %1 €/kg (as in the quote)").arg (num (in_.material.pricePerKg, 2)));
   add (T ("Cut"), T ("%1 s · %2 €").arg (num (f.cutSeconds, 1), num (f.cutCost, 2)),
        T ("Cutting speed and pierces of the machine, at its cost per hour (travel not counted)"));
   QStringList notes;
   if (in_.part.filler) {
      notes << T ("Filler part");
   }
   if (in_.part.urgent && !in_.part.filler) {
      notes << T ("Urgent");
   }
   if (in_.part.rotations.size () == 1) {
      notes << T ("Not rotated");
   } else if (!in_.part.rotations.empty ()) {
      notes << T ("Only 0° and 180°");
   }
   if (!in_.part.marks.empty ()) {
      notes << T ("%1 bend lines").arg (in_.part.marks.size ());
   }
   if (!notes.isEmpty ()) {
      add (T ("Notes"), notes.join (T (" · ")));
   }
   grid->setRowStretch (row, 1);
   top->addLayout (grid);
   v->addLayout (top);

   // ---- how many on one sheet
   auto *head = new QLabel (T ("ON ONE SHEET OF %1").arg (in_.sheetName));
   head->setObjectName (QStringLiteral ("cardTitle"));
   v->addWidget (head);
   picture_ = new SheetPicture (Geometry::boundingBox (in_.bin.boundary.outer), in_.color);
   v->addWidget (picture_, 1);
   auto *row2 = new QHBoxLayout;
   row2->setSpacing (8);
   auto *how = new QPushButton (T ("How many fit?"));
   Theme::setIcon (how, QStringLiteral ("fill"));
   how->setToolTip (T ("Fills an empty sheet of the job with copies of this part (same gap, margin and rotations)"));
   result_ = new QLabel (T ("Fill a sheet to know how many copies it takes."));
   result_->setObjectName (QStringLiteral ("hint"));
   result_->setWordWrap (true);
   row2->addWidget (how);
   row2->addWidget (result_, 1);
   v->addLayout (row2);

   auto *buttons = new QHBoxLayout;
   buttons->setSpacing (8);
   auto *sheetsLabel = new QLabel (T ("Sheets"));
   sheetsLabel->setObjectName (QStringLiteral ("fieldLabel"));
   sheets_ = new QSpinBox;
   sheets_->setRange (1, 999);
   sheets_->setValue (1);
   sheets_->setToolTip (T ("How many full sheets of this part"));
   use_ = new QPushButton;
   use_->setObjectName (QStringLiteral ("accent"));
   use_->setEnabled (false);
   auto *close = new QPushButton (T ("Close"));
   buttons->addWidget (sheetsLabel);
   buttons->addWidget (sheets_);
   buttons->addWidget (use_);
   buttons->addStretch (1);
   buttons->addWidget (close);
   v->addLayout (buttons);
   updateUse ();
   connect (sheets_, QOverload<int>::of (&QSpinBox::valueChanged), this, &PartInfoDialog::updateUse);
   connect (how, &QPushButton::clicked, this, &PartInfoDialog::computePerSheet);
   connect (use_, &QPushButton::clicked, this, [this] {
      chosen_ = perSheet_ * sheets_->value ();
      accept ();
   });
   connect (close, &QPushButton::clicked, this, &QDialog::reject);
   resize (720, 640);
}

int PartInfoDialog::computePerSheet ()
{
   QApplication::setOverrideCursor (Qt::WaitCursor);
   ManualLayout layout;
   Part one = in_.part;
   one.copies = 1;
   one.filler = false;
   layout.reset ({one}, in_.bin, in_.spacing, in_.margin, nullptr);
   std::vector<double> turns;
   for (double d : in_.rotations) {
      if (ManualLayout::turnAllowed (one, d)) {
         turns.push_back (d);
      }
   }
   if (turns.empty ()) {
      turns.push_back (0.0);
   }
   const int index = layout.ensurePart (one);
   perSheet_ = index >= 0 ? layout.fill (index, 0, turns, 5000) : 0;
   placed_.clear ();
   double area = 0.0;
   for (const SolutionItem &it : layout.items ()) {
      placed_.push_back (Geometry::translatePoly (layout.shape (it.partIndex, it.rotationDeg), it.tx, it.ty));
      area += static_cast<double> (Geometry::area (placed_.back ()));
   }
   const double sheet = static_cast<double> (Geometry::area (in_.bin.boundary));
   utilisation_ = sheet > 0.0 ? area / sheet : 0.0;
   picture_->setParts (placed_);
   QApplication::restoreOverrideCursor ();
   const PartFigures f = figures (in_);
   result_->setText (perSheet_ > 0 ? T ("<b>%1</b> per sheet · %2 % of the sheet · %3 € of material per part if the sheet is charged whole")
                                           .arg (perSheet_)
                                           .arg (num (utilisation_ * 100.0, 1))
                                           .arg (num (f.materialCost / std::max (utilisation_, 1e-9) , 2))
                                   : T ("It does not fit on this sheet."));
   result_->setObjectName (perSheet_ > 0 ? QStringLiteral ("detail") : QStringLiteral ("danger"));
   result_->style ()->unpolish (result_);
   result_->style ()->polish (result_);
   updateUse ();
   return perSheet_;
}

void PartInfoDialog::updateUse ()
{
   use_->setText (perSheet_ > 0 ? T ("Set the quantity to %1").arg (perSheet_ * sheets_->value ()) : T ("Set the quantity"));
   use_->setEnabled (perSheet_ > 0);
}
