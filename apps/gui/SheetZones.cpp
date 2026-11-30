#include "SheetZones.hpp"
#include "DecimalSpinBox.hpp"
#include "I18n.hpp"
#include "Theme.hpp"

#include "nestalis/Config.hpp"
#include "nestalis/Geometry.hpp"
#include "nestalis/Placement.hpp"

#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QKeyEvent>
#include <QLabel>
#include <QLocale>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QTableWidget>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>
#include <functional>

using namespace nestalis;

namespace
{
QString T (const char *text)
{
   return I18n::text (text);
}

i64 units (double mm)
{
   return static_cast<i64> (std::llround (mm * static_cast<double> (Config::SCALE)));
}

/// The zones cut to the sheet and merged, as polygons (internal units).
std::vector<Polygon> merged (double width, double height, const std::vector<QRectF> &zones)
{
   const i64 w = units (width), h = units (height);
   std::vector<Polygon> rects;
   for (const QRectF &z : zones) {
      const QRectF n = z.normalized ();
      const i64 x0 = std::clamp<i64> (units (n.left ()), 0, w), x1 = std::clamp<i64> (units (n.right ()), 0, w);
      const i64 y0 = std::clamp<i64> (units (n.top ()), 0, h), y1 = std::clamp<i64> (units (n.bottom ()), 0, h);
      if (x1 > x0 && y1 > y0) {
         Polygon r;
         r.outer = {{x0, y0}, {x1, y0}, {x1, y1}, {x0, y1}, {x0, y0}};
         rects.push_back (std::move (r));
      }
   }
   return rects.empty () ? rects : Placement::unite (rects);
}
} // namespace

namespace SheetZones
{
Bin bin (double width, double height, const std::vector<QRectF> &zones)
{
   const i64 w = units (width), h = units (height);
   Bin bin;
   bin.id = "sheet";
   bin.boundary.outer = {{0, 0}, {w, 0}, {w, h}, {0, h}, {0, 0}};
   // Only the outline of each merged zone: the inside of a ring of zones is out of reach anyway.
   for (const Polygon &m : merged (width, height, zones)) {
      Ring hole = m.outer;
      long double twice = 0.0L;
      for (size_t i = 0; i + 1 < hole.size (); ++i) {
         twice += static_cast<long double> (hole[i].x) * hole[i + 1].y - static_cast<long double> (hole[i + 1].x) * hole[i].y;
      }
      if (twice > 0.0L) {
         std::reverse (hole.begin (), hole.end ()); // the other way round from the sheet's outline
      }
      bin.boundary.holes.push_back (std::move (hole));
   }
   return bin;
}

double area (double width, double height, const std::vector<QRectF> &zones)
{
   long double a = 0.0L;
   for (const Polygon &m : merged (width, height, zones)) {
      Polygon outline;
      outline.outer = m.outer;
      a += Geometry::area (outline);
   }
   const double s = static_cast<double> (Config::SCALE);
   return static_cast<double> (a) / (s * s);
}
} // namespace SheetZones

// ===================================================================================== picture

/// The sheet drawn small with its zones: drag on it to draw one, drag one to move it.
class ZonePicture : public QWidget
{
public:
   ZonePicture (double width, double height, double margin, std::vector<QRectF> &zones, int &selected)
      : width_ (width), height_ (height), margin_ (margin), zones_ (zones), selected_ (selected)
   {
      setMinimumSize (420, 260);
      setMouseTracking (true);
      setFocusPolicy (Qt::StrongFocus);
      setToolTip (T ("Drag on the sheet to draw a zone; drag a zone to move it; Delete removes the selected one"));
   }

   std::function<void ()> onChanged; ///< zones edited (drawn, moved, removed)
   std::function<void (int)> onSelected;

protected:
   QRectF sheetRect () const
   {
      const QRectF area = QRectF (rect ()).adjusted (16, 16, -16, -16);
      const double s = std::min (area.width () / width_, area.height () / height_);
      const QSizeF size (width_ * s, height_ * s);
      return QRectF (area.center () - QPointF (size.width () / 2.0, size.height () / 2.0), size);
   }
   double scale () const { return sheetRect ().width () / width_; }
   QPointF toMm (const QPointF &p) const
   {
      const QRectF r = sheetRect ();
      const double s = scale ();
      return QPointF (std::clamp ((p.x () - r.left ()) / s, 0.0, width_), std::clamp ((p.y () - r.top ()) / s, 0.0, height_));
   }
   QRectF toScreen (const QRectF &mm) const
   {
      const QRectF r = sheetRect ();
      const double s = scale ();
      return QRectF (r.left () + mm.left () * s, r.top () + mm.top () * s, mm.width () * s, mm.height () * s);
   }
   int zoneAt (const QPointF &mm) const
   {
      for (int i = static_cast<int> (zones_.size ()) - 1; i >= 0; --i) {
         if (zones_[static_cast<size_t> (i)].contains (mm)) {
            return i;
         }
      }
      return -1;
   }

   void paintEvent (QPaintEvent *) override
   {
      QPainter p (this);
      p.setRenderHint (QPainter::Antialiasing);
      const Theme::Palette &c = Theme::colors ();
      p.setPen (Qt::NoPen);
      p.setBrush (c.canvas);
      p.drawRoundedRect (rect (), 10, 10);
      const QRectF sheet = sheetRect ();
      p.setPen (QPen (c.sheetBorder, 1.2));
      p.setBrush (c.sheet);
      p.drawRect (sheet);
      if (margin_ > 0.0 && 2.0 * margin_ < std::min (width_, height_)) {
         QPen dashed (c.borderStrong, 1.0, Qt::DashLine);
         p.setPen (dashed);
         p.setBrush (Qt::NoBrush);
         p.drawRect (toScreen (QRectF (margin_, margin_, width_ - 2 * margin_, height_ - 2 * margin_)));
      }
      p.save ();
      p.setClipRect (sheet);
      for (int i = 0; i < static_cast<int> (zones_.size ()); ++i) {
         const QRectF z = toScreen (zones_[static_cast<size_t> (i)]);
         QColor hatch = c.warning;
         hatch.setAlpha (i == selected_ ? 230 : 150);
         p.setPen (QPen (i == selected_ ? c.accent : c.warning, i == selected_ ? 2.0 : 1.2));
         p.setBrush (QBrush (hatch, Qt::BDiagPattern));
         p.drawRect (z);
      }
      if (drawing_) {
         p.setPen (QPen (c.accent, 1.5, Qt::DashLine));
         p.setBrush (Qt::NoBrush);
         p.drawRect (toScreen (QRectF (from_, now_).normalized ()));
      }
      p.restore ();
      // The size of the sheet, and the corner the numbers count from.
      p.setPen (c.muted);
      p.drawText (sheet.adjusted (4, 2, 0, 0), Qt::AlignLeft | Qt::AlignTop, QStringLiteral ("0, 0"));
      p.drawText (sheet.adjusted (0, 0, -4, -2), Qt::AlignRight | Qt::AlignBottom,
                  QStringLiteral ("%1 × %2 mm").arg (QLocale ().toString (width_, 'f', 0), QLocale ().toString (height_, 'f', 0)));
   }

   void mousePressEvent (QMouseEvent *e) override
   {
      if (e->button () != Qt::LeftButton) {
         return;
      }
      setFocus ();
      const QPointF mm = toMm (e->pos ());
      const int hit = zoneAt (mm);
      if (hit >= 0) {
         moving_ = hit;
         grab_ = mm - zones_[static_cast<size_t> (hit)].topLeft ();
         if (onSelected) {
            onSelected (hit);
         }
      } else if (sheetRect ().contains (e->pos ())) {
         drawing_ = true;
         from_ = now_ = snap (mm);
      }
      update ();
   }
   void mouseMoveEvent (QMouseEvent *e) override
   {
      const QPointF mm = toMm (e->pos ());
      if (drawing_) {
         now_ = snap (mm);
         update ();
      } else if (moving_ >= 0) {
         QRectF &z = zones_[static_cast<size_t> (moving_)];
         QPointF at = snap (mm - grab_);
         at.setX (std::clamp (at.x (), 0.0, std::max (0.0, width_ - z.width ())));
         at.setY (std::clamp (at.y (), 0.0, std::max (0.0, height_ - z.height ())));
         z.moveTopLeft (at);
         update ();
         if (onChanged) {
            onChanged ();
         }
      } else {
         setCursor (zoneAt (mm) >= 0 ? Qt::SizeAllCursor : Qt::CrossCursor);
      }
   }
   void mouseReleaseEvent (QMouseEvent *) override
   {
      if (drawing_) {
         drawing_ = false;
         const QRectF r = QRectF (from_, now_).normalized ();
         if (r.width () >= 1.0 && r.height () >= 1.0) {
            zones_.push_back (r);
            if (onSelected) {
               onSelected (static_cast<int> (zones_.size ()) - 1);
            }
            if (onChanged) {
               onChanged ();
            }
         }
      }
      moving_ = -1;
      update ();
   }
   void keyPressEvent (QKeyEvent *e) override
   {
      if ((e->key () == Qt::Key_Delete || e->key () == Qt::Key_Backspace) && selected_ >= 0 && selected_ < static_cast<int> (zones_.size ())) {
         zones_.erase (zones_.begin () + selected_);
         if (onSelected) {
            onSelected (-1);
         }
         if (onChanged) {
            onChanged ();
         }
         update ();
         return;
      }
      QWidget::keyPressEvent (e);
   }

private:
   static QPointF snap (const QPointF &mm) { return QPointF (std::round (mm.x ()), std::round (mm.y ())); } // whole mm

   double width_, height_, margin_;
   std::vector<QRectF> &zones_;
   int &selected_;
   bool drawing_ {false};
   QPointF from_, now_;
   int moving_ {-1};
   QPointF grab_;
};

// ====================================================================================== dialog

SheetZonesDialog::SheetZonesDialog (double width, double height, double margin, std::vector<QRectF> zones, QWidget *parent)
   : QDialog (parent), width_ (width), height_ (height), zones_ (std::move (zones))
{
   setWindowTitle (T ("Zones to keep free"));
   Theme::applyTitleBar (this);

   auto *intro = new QLabel (T ("Where no part may go, on every sheet: the clamps that hold it, a damaged or marked spot, a corner "
                                "already used. The parts keep the margin from them, as from the edge, and the skeleton cut goes "
                                "round them. Drag on the sheet to draw a zone, or type it in the table (mm from the top-left "
                                "corner)."));
   intro->setWordWrap (true);
   intro->setObjectName (QStringLiteral ("hint"));

   picture_ = new ZonePicture (width, height, margin, zones_, selected_);
   picture_->setObjectName (QStringLiteral ("zonePicture"));
   picture_->onChanged = [this] { changed (); };
   picture_->onSelected = [this] (int i) { select (i); };

   table_ = new QTableWidget (0, 4);
   table_->setObjectName (QStringLiteral ("zoneTable"));
   table_->setHorizontalHeaderLabels ({T ("X"), T ("Y"), T ("Width"), T ("Height")});
   table_->horizontalHeader ()->setSectionResizeMode (QHeaderView::Stretch);
   table_->verticalHeader ()->setVisible (false);
   table_->setSelectionBehavior (QAbstractItemView::SelectRows);
   table_->setSelectionMode (QAbstractItemView::SingleSelection);
   table_->setMinimumWidth (480);
   connect (table_, &QTableWidget::currentCellChanged, this, [this] (int row) {
      if (!filling_) {
         selected_ = row;
         picture_->update ();
      }
   });

   auto *add = new QToolButton;
   add->setText (T ("Add a strip along an edge"));
   add->setToolButtonStyle (Qt::ToolButtonTextBesideIcon);
   Theme::setIcon (add, QStringLiteral ("plus"));
   add->setPopupMode (QToolButton::InstantPopup);
   auto *edges = new QMenu (add);
   const char *names[4] = {"Left edge", "Right edge", "Top edge", "Bottom edge"};
   for (int e = 0; e < 4; ++e) {
      edges->addAction (T (names[e]), this, [this, e] { addStrip (e, 50.0); });
   }
   add->setMenu (edges);
   add->setToolTip (T ("A strip 50 mm deep along the whole edge, where the clamps hold the sheet (change its size in the table)"));
   auto *remove = new QPushButton (T ("Remove"));
   remove->setObjectName (QStringLiteral ("removeZone"));
   connect (remove, &QPushButton::clicked, this, [this] {
      if (selected_ >= 0 && selected_ < static_cast<int> (zones_.size ())) {
         zones_.erase (zones_.begin () + selected_);
         select (-1);
         changed ();
      }
   });
   auto *clear = new QPushButton (T ("Remove all"));
   connect (clear, &QPushButton::clicked, this, [this] {
      zones_.clear ();
      select (-1);
      changed ();
   });
   auto *tools = new QHBoxLayout;
   tools->addWidget (add);
   tools->addStretch (1);
   tools->addWidget (remove);
   tools->addWidget (clear);

   summary_ = new QLabel;
   summary_->setObjectName (QStringLiteral ("hint"));
   summary_->setWordWrap (true);

   auto *right = new QVBoxLayout;
   right->addWidget (table_, 1);
   right->addLayout (tools);
   right->addWidget (summary_);

   auto *columns = new QHBoxLayout;
   columns->addWidget (picture_, 1);
   columns->addSpacing (12);
   columns->addLayout (right, 1);

   auto *buttons = new QDialogButtonBox (QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
   buttons->button (QDialogButtonBox::Ok)->setText (T ("OK"));
   buttons->button (QDialogButtonBox::Ok)->setObjectName (QStringLiteral ("accent"));
   buttons->button (QDialogButtonBox::Cancel)->setText (T ("Cancel"));
   for (QAbstractButton *b : buttons->buttons ()) {
      b->setIcon (QIcon ());
   }
   connect (buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
   connect (buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

   auto *v = new QVBoxLayout (this);
   v->addWidget (intro);
   v->addSpacing (6);
   v->addLayout (columns, 1);
   v->addWidget (buttons);

   fillTable ();
   changed ();
   resize (1060, 520);
}

void SheetZonesDialog::addStrip (int edge, double depth)
{
   const double dx = std::min (depth, width_), dy = std::min (depth, height_);
   const QRectF strips[4] = {QRectF (0, 0, dx, height_), QRectF (width_ - dx, 0, dx, height_), QRectF (0, 0, width_, dy),
                             QRectF (0, height_ - dy, width_, dy)};
   zones_.push_back (strips[std::clamp (edge, 0, 3)]);
   select (static_cast<int> (zones_.size ()) - 1);
   changed ();
}

void SheetZonesDialog::select (int index)
{
   selected_ = index;
   filling_ = true;
   if (index >= 0 && index < table_->rowCount ()) {
      table_->selectRow (index);
   } else {
      table_->clearSelection ();
   }
   filling_ = false;
   picture_->update ();
}

void SheetZonesDialog::changed ()
{
   if (table_->rowCount () != static_cast<int> (zones_.size ())) {
      fillTable ();
   } else {
      // Only the numbers: keep the boxes (and the one being typed in).
      filling_ = true;
      for (int r = 0; r < table_->rowCount (); ++r) {
         const QRectF &z = zones_[static_cast<size_t> (r)];
         const double values[4] = {z.x (), z.y (), z.width (), z.height ()};
         for (int col = 0; col < 4; ++col) {
            if (auto *box = qobject_cast<QDoubleSpinBox *> (table_->cellWidget (r, col)); box && !box->hasFocus ()) {
               const QSignalBlocker block (box);
               box->setValue (values[col]);
            }
         }
      }
      filling_ = false;
   }
   const double taken = SheetZones::area (width_, height_, zones_);
   summary_->setText (zones_.empty () ? T ("No zones: the whole sheet can be used.")
                                      : T ("%1 zones · %2 % of the sheet kept free")
                                           .arg (zones_.size ())
                                           .arg (QLocale ().toString (100.0 * taken / std::max (1.0, width_ * height_), 'f', 1)));
   picture_->update ();
}

void SheetZonesDialog::fillTable ()
{
   filling_ = true;
   table_->setRowCount (static_cast<int> (zones_.size ()));
   for (int r = 0; r < static_cast<int> (zones_.size ()); ++r) {
      const QRectF &z = zones_[static_cast<size_t> (r)];
      const double values[4] = {z.x (), z.y (), z.width (), z.height ()};
      for (int col = 0; col < 4; ++col) {
         auto *box = new DecimalSpinBox;
         box->setRange (col < 2 ? 0.0 : 1.0, col % 2 == 0 ? width_ : height_);
         box->setDecimals (0); // whole mm, as the drawing snaps to
         box->setSuffix (T (" mm"));
         box->setAlignment (Qt::AlignRight);
         box->setFrame (false);
         box->setValue (values[col]);
         connect (box, QOverload<double>::of (&QDoubleSpinBox::valueChanged), this, [this, r, col] (double v) {
            if (filling_ || r >= static_cast<int> (zones_.size ())) {
               return;
            }
            QRectF &z = zones_[static_cast<size_t> (r)];
            if (col == 0) {
               z.moveLeft (v);
            } else if (col == 1) {
               z.moveTop (v);
            } else if (col == 2) {
               z.setWidth (v);
            } else {
               z.setHeight (v);
            }
            selected_ = r;
            changed ();
         });
         table_->setCellWidget (r, col, box);
      }
   }
   filling_ = false;
   select (selected_ < static_cast<int> (zones_.size ()) ? selected_ : -1);
}
