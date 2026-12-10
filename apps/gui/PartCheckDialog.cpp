#include "PartCheckDialog.hpp"
#include "I18n.hpp"
#include "NestView.hpp"
#include "Theme.hpp"

#include "nestalis/Config.hpp"
#include "nestalis/SheetMetal.hpp"

#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLocale>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QTableWidget>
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

QString mm (double value)
{
   QString s = QLocale ().toString (value, 'f', 2);
   const QChar point = QString (QLocale ().decimalPoint ()).at (0); // a QChar in Qt 5, a QString in Qt 6
   while (s.contains (point) && s.endsWith (QLatin1Char ('0'))) {
      s.chop (1);
   }
   if (s.endsWith (point)) {
      s.chop (1);
   }
   return s;
}

QColor severityColor (int severity)
{
   const Theme::Palette &c = Theme::colors ();
   return severity >= PartIssue::Error ? c.danger : severity == PartIssue::Warning ? c.warning : c.accent;
}

QIcon severityIcon (int severity)
{
   // A dot in the colour of the worst finding (green: nothing to say).
   QPixmap pm (16, 16);
   pm.fill (Qt::transparent);
   QPainter p (&pm);
   p.setRenderHint (QPainter::Antialiasing);
   p.setPen (Qt::NoPen);
   p.setBrush (severity < 0 ? Theme::colors ().success : severityColor (severity));
   p.drawEllipse (QRectF (3, 3, 10, 10));
   return QIcon (pm);
}
} // namespace

/// The part with the places to look at, in red (errors), amber (warnings) or blue (notes).
class PartCheckPicture : public QWidget
{
public:
   PartCheckPicture () { setMinimumSize (360, 300); }
   void show (const Part &part, QColor color, const std::vector<PartIssue> &issues)
   {
      part_ = part;
      color_ = std::move (color);
      issues_ = issues;
      update ();
   }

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
      const QRectF area = QRectF (rect ()).adjusted (22, 22, -22, -22);
      const double s = std::min (area.width () / b.width (), area.height () / b.height ());
      const QPointF origin (area.center ().x () - b.center ().x () * s, area.center ().y () - b.center ().y () * s);
      auto toScreen = [&] (double x, double y) { return origin + QPointF (x, y) * s; };
      p.save ();
      p.translate (origin);
      p.scale (s, s);
      QPen pen (color_.darker (180), 1.2);
      pen.setCosmetic (true);
      p.setPen (pen);
      QColor fill = color_;
      fill.setAlpha (150);
      p.setBrush (fill);
      p.drawPath (path);
      // The bend lines (those that fold), dashed.
      QPen bend (Theme::colors ().accent, 1.3, Qt::DashLine);
      bend.setCosmetic (true);
      p.setPen (bend);
      for (size_t k = 0; k < part_.marks.size (); ++k) {
         if (part_.bendAngle (k) == 0.0 || part_.marks[k].size () < 2) {
            continue;
         }
         QPolygonF line;
         for (const Point &q : part_.marks[k]) {
            line << QPointF (q.x / kScale, q.y / kScale);
         }
         p.drawPolyline (line);
      }
      p.restore ();
      // The places: filled, and ringed so that even a hair-thin one is seen.
      for (const PartIssue &issue : issues_) {
         const QColor col = severityColor (issue.severity);
         for (const Ring &r : issue.areas) {
            QPolygonF poly;
            double x0 = 1e300, y0 = 1e300, x1 = -1e300, y1 = -1e300;
            for (const Point &q : r) {
               const double x = q.x / kScale, y = q.y / kScale;
               poly << toScreen (x, y);
               x0 = std::min (x0, x);
               y0 = std::min (y0, y);
               x1 = std::max (x1, x);
               y1 = std::max (y1, y);
            }
            QColor inside = col;
            inside.setAlpha (170);
            p.setPen (QPen (col, 1.2));
            p.setBrush (inside);
            p.drawPolygon (poly);
            const QPointF centre = toScreen ((x0 + x1) / 2.0, (y0 + y1) / 2.0);
            const double radius = std::max (9.0, 0.5 * std::hypot ((x1 - x0) * s, (y1 - y0) * s) + 5.0);
            p.setPen (QPen (col, 1.8));
            p.setBrush (Qt::NoBrush);
            const double longer = std::max (x1 - x0, y1 - y0) * s, shorter = std::min (x1 - x0, y1 - y0) * s;
            if (longer > 60.0 && longer > 3.0 * shorter) { // a long strip (a flange): ringed by its own shape
               const QRectF box = QRectF (toScreen (x0, y0), toScreen (x1, y1)).normalized ().adjusted (-5, -5, 5, 5);
               p.drawRoundedRect (box, 6, 6);
            } else {
               p.drawEllipse (centre, radius, radius);
            }
         }
      }
   }

private:
   Part part_;
   QColor color_;
   std::vector<PartIssue> issues_;
};

QString PartCheckDialog::describe (const PartIssue &i)
{
   switch (i.kind) {
      case PartIssue::TooBig:
         return T ("Bigger than the sheet in every turn it may take (%1 mm long).").arg (mm (i.size));
      case PartIssue::BelowKerf:
         return i.count == 1 ? T ("One place thinner than the beam (%1 mm): it will be burnt away.").arg (mm (i.size))
                             : T ("%1 places thinner than the beam (%2 mm): they will be burnt away.").arg (i.count).arg (mm (i.size));
      case PartIssue::SmallHoles:
         return i.count == 1 ? T ("One hole smaller than the thickness (%1 mm): it comes out conical, or not at all. "
                                  "Mark it for the drill, or make it bigger.")
                                  .arg (mm (i.size))
                             : T ("%1 holes smaller than the thickness (the smallest, %2 mm): they come out conical, or not at all. "
                                  "Mark them for the drill, or make them bigger.")
                                  .arg (i.count)
                                  .arg (mm (i.size));
      case PartIssue::NarrowSlots:
         return i.count == 1 ? T ("One slot in a hole narrower than the thickness (%1 mm): the beam may not get through cleanly.").arg (mm (i.size))
                             : T ("%1 slots in the holes narrower than the thickness (%2 mm): the beam may not get through cleanly.").arg (i.count).arg (mm (i.size));
      case PartIssue::NarrowNotches:
         return i.count == 1 ? T ("One notch in the outline narrower than the thickness (%1 mm).").arg (mm (i.size))
                             : T ("%1 notches in the outline narrower than the thickness (%2 mm).").arg (i.count).arg (mm (i.size));
      case PartIssue::ThinWebs:
         return i.count == 1 ? T ("One place where the material is narrower than the thickness (%1 mm): between holes, near the "
                                  "edge or a sharp tip. It may warp or burn.")
                                  .arg (mm (i.size))
                             : T ("%1 places where the material is narrower than the thickness (%2 mm): between holes, near the edge or "
                                  "a sharp tip. They may warp or burn.")
                                  .arg (i.count)
                                  .arg (mm (i.size));
      case PartIssue::SmallPart:
         return T ("Small part (%1 mm): it may tip or fall between the slats. Micro-joints help.").arg (mm (i.size));
      case PartIssue::HoleNearBend:
         return i.count == 1 ? T ("One hole %1 mm from a bend line: the bend will pull it out of shape. Keep holes at least twice the "
                                  "thickness plus the radius away, or cut them after bending.")
                                  .arg (mm (i.size))
                             : T ("%1 holes too near a bend line (the nearest, %2 mm): the bend will pull them out of shape. Keep "
                                  "holes at least twice the thickness plus the radius away, or cut them after bending.")
                                  .arg (i.count)
                                  .arg (mm (i.size));
      case PartIssue::ShortFlange:
         return i.count == 1 ? T ("One flange too short for the die (%1 mm to the outside): it may slip into the V. Make it at least "
                                  "four times the thickness.")
                                  .arg (mm (i.size))
                             : T ("%1 flanges too short for the die (the shortest, %2 mm to the outside): they may slip into the V. "
                                  "Make them at least four times the thickness.")
                                  .arg (i.count)
                                  .arg (mm (i.size));
      case PartIssue::BendThroughHole:
         return i.count == 1 ? T ("A bend line runs across a hole: the bend will not be straight there. A relief cut along the line helps.")
                             : T ("Bend lines run across %1 holes: the bends will not be straight there. A relief cut along the line "
                                  "helps.")
                                  .arg (i.count);
      case PartIssue::BendsCross:
         return T ("Bend lines cross on the part: it cannot be bent like that. Cut a relief where they meet, or check the lines.");
      case PartIssue::BendTooLong:
         return T ("A bend of %1 mm is longer than the press brake (Cut › Press brake).").arg (mm (i.size));
      case PartIssue::BendTooHeavy:
         return T ("A bend needs %1 t, more than the press brake has (Cut › Press brake). A wider V needs less.")
               .arg (QLocale ().toString (i.size, 'f', 1));
   }
   return QString ();
}

QString PartCheckDialog::summary (const std::vector<PartIssue> &issues)
{
   if (issues.empty ()) {
      return T ("Fine");
   }
   QStringList parts;
   for (const PartIssue &i : issues) {
      switch (i.kind) {
         case PartIssue::TooBig:
            parts << T ("bigger than the sheet");
            break;
         case PartIssue::BelowKerf:
            parts << T ("thinner than the beam");
            break;
         case PartIssue::SmallHoles:
            parts << (i.count == 1 ? T ("a small hole") : T ("%1 small holes").arg (i.count));
            break;
         case PartIssue::NarrowSlots:
            parts << T ("narrow slots");
            break;
         case PartIssue::NarrowNotches:
            parts << T ("narrow notches");
            break;
         case PartIssue::ThinWebs:
            parts << T ("thin webs");
            break;
         case PartIssue::SmallPart:
            parts << T ("small");
            break;
         case PartIssue::HoleNearBend:
            parts << (i.count == 1 ? T ("a hole near a bend") : T ("%1 holes near bends").arg (i.count));
            break;
         case PartIssue::ShortFlange:
            parts << T ("short flange");
            break;
         case PartIssue::BendThroughHole:
            parts << T ("bend across a hole");
            break;
         case PartIssue::BendsCross:
            parts << T ("bend lines cross");
            break;
         case PartIssue::BendTooLong:
            parts << T ("bend too long");
            break;
         case PartIssue::BendTooHeavy:
            parts << T ("bend too heavy");
            break;
      }
   }
   return parts.join (QStringLiteral (" · "));
}

PartCheckDialog::PartCheckDialog (std::vector<PartCheckRow> rows, Hooks hooks, QWidget *parent)
   : QDialog (parent), rows_ (std::move (rows)), hooks_ (std::move (hooks))
{
   setWindowTitle (T ("Check the parts"));
   Theme::applyTitleBar (this);
   resize (980, 600);
   for (const PartCheckRow &r : rows_) {
      issues_.push_back (checkPart (r.part, r.params));
   }

   table_ = new QTableWidget (static_cast<int> (rows_.size ()), 2);
   table_->setHorizontalHeaderLabels ({T ("Part"), T ("What to look at")});
   table_->verticalHeader ()->hide ();
   table_->setSelectionBehavior (QAbstractItemView::SelectRows);
   table_->setSelectionMode (QAbstractItemView::SingleSelection);
   table_->setEditTriggers (QAbstractItemView::NoEditTriggers);
   table_->horizontalHeader ()->setSectionResizeMode (0, QHeaderView::ResizeToContents);
   table_->horizontalHeader ()->setStretchLastSection (true);
   table_->setMinimumWidth (380);
   for (int row = 0; row < static_cast<int> (rows_.size ()); ++row) {
      const int worst = worstSeverity (issues_[static_cast<size_t> (row)]);
      auto *name = new QTableWidgetItem (severityIcon (worst), QString::fromStdString (rows_[static_cast<size_t> (row)].part.id));
      auto *what = new QTableWidgetItem (summary (issues_[static_cast<size_t> (row)]));
      if (worst >= PartIssue::Warning) {
         what->setForeground (severityColor (worst));
      }
      table_->setItem (row, 0, name);
      table_->setItem (row, 1, what);
   }

   picture_ = new PartCheckPicture;
   title_ = new QLabel;
   title_->setObjectName (QStringLiteral ("dialogTitle"));
   details_ = new QLabel;
   details_->setWordWrap (true);
   details_->setTextFormat (Qt::RichText);
   details_->setAlignment (Qt::AlignTop | Qt::AlignLeft);
   details_->setMinimumHeight (90);
   auto *right = new QVBoxLayout;
   right->addWidget (title_);
   right->addWidget (picture_, 1);
   right->addWidget (details_);

   auto *columns = new QHBoxLayout;
   columns->addWidget (table_, 0);
   columns->addLayout (right, 1);

   overall_ = new QLabel;
   overall_->setObjectName (QStringLiteral ("hint"));
   overall_->setWordWrap (true);
   const int look = partsToLook ();
   const PartCheckParams &first = rows_.empty () ? PartCheckParams {} : rows_.front ().params;
   overall_->setText ((look == 0   ? T ("Every part looks fine to cut.")
                       : look == 1 ? T ("One of %1 parts has something to look at.").arg (rows_.size ())
                                   : T ("%1 of %2 parts have something to look at.").arg (look).arg (rows_.size ()))
                      + QStringLiteral ("  ") + T ("Checked for %1 mm of material and a %2 mm kerf.").arg (mm (first.thickness), mm (first.kerf))
                      + (std::any_of (rows_.begin (), rows_.end (), [] (const PartCheckRow &r) { return !foldingLines (r.part).empty (); })
                            ? QStringLiteral (" ") + T ("Bends with a %1 mm inside radius.")
                                                         .arg (mm (first.innerRadius >= 0.0 ? first.innerRadius : first.thickness))
                            : QString ()));

   // Small holes: the machine can mark them for the drill instead of cutting them.
   double smallest = 0.0;
   for (const auto &list : issues_) {
      for (const PartIssue &i : list) {
         if (i.kind == PartIssue::SmallHoles) {
            smallest = std::max (smallest, first.thickness);
         }
      }
   }
   drill_ = new QPushButton (Theme::icon (QStringLiteral ("drill")), T ("Mark holes under %1 mm for the drill").arg (mm (first.thickness)));
   drill_->setToolTip (T ("The machine engraves a cross on the centre of every hole smaller than the thickness, instead of "
                          "cutting it; they are drilled afterwards. A setting of the machine (Cutting machine…)."));
   drill_->setVisible (smallest > 0.0 && hooks_.setMarkHolesBelow && hooks_.markHolesBelow + 1e-9 < first.thickness);
   connect (drill_, &QPushButton::clicked, this, [this, thickness = first.thickness] {
      hooks_.setMarkHolesBelow (thickness);
      hooks_.markHolesBelow = thickness;
      drill_->setEnabled (false);
      drill_->setText (T ("Holes under %1 mm will be marked for the drill").arg (mm (thickness)));
   });
   edit_ = new QPushButton (Theme::icon (QStringLiteral ("edit")), T ("Edit the part…"));
   edit_->setVisible (static_cast<bool> (hooks_.edit));
   connect (edit_, &QPushButton::clicked, this, [this] {
      const int row = table_->currentRow ();
      if (row >= 0) {
         accept ();
         hooks_.edit (row);
      }
   });
   auto *close = new QPushButton (T ("Close"));
   close->setObjectName (QStringLiteral ("accent"));
   close->setDefault (true);
   connect (close, &QPushButton::clicked, this, &QDialog::reject);
   auto *buttons = new QHBoxLayout;
   buttons->addWidget (drill_);
   buttons->addStretch (1);
   buttons->addWidget (edit_);
   buttons->addWidget (close);

   auto *v = new QVBoxLayout (this);
   v->addLayout (columns, 1);
   v->addWidget (overall_);
   v->addLayout (buttons);

   connect (table_, &QTableWidget::currentCellChanged, this, [this] (int row) { showRow (row); });
   connect (table_, &QTableWidget::cellDoubleClicked, this, [this] (int) { edit_->click (); });
   // The first part with something to say, else the first.
   int start = 0;
   for (int row = 0; row < static_cast<int> (issues_.size ()); ++row) {
      if (worstSeverity (issues_[static_cast<size_t> (row)]) >= PartIssue::Warning) {
         start = row;
         break;
      }
   }
   if (!rows_.empty ()) {
      selectRow (start);
   }
}

int PartCheckDialog::partsToLook () const
{
   return static_cast<int> (std::count_if (issues_.begin (), issues_.end (), [] (const auto &l) { return worstSeverity (l) >= PartIssue::Warning; }));
}

void PartCheckDialog::selectRow (int row)
{
   table_->selectRow (row);
   table_->setCurrentCell (row, 0);
   showRow (row);
}

void PartCheckDialog::showRow (int row)
{
   if (row < 0 || row >= static_cast<int> (rows_.size ())) {
      return;
   }
   const PartCheckRow &r = rows_[static_cast<size_t> (row)];
   const std::vector<PartIssue> &list = issues_[static_cast<size_t> (row)];
   title_->setText (QString::fromStdString (r.part.id));
   picture_->show (r.part, r.color, list);
   if (list.empty ()) {
      details_->setText (QStringLiteral ("<span style='color:%1'>● </span>").arg (Theme::colors ().success.name ())
                         + T ("Nothing to look at: no hole, slot or web narrower than the thickness, and it fits the sheet."));
      return;
   }
   QString html;
   for (const PartIssue &i : list) {
      html += QStringLiteral ("<p style='margin:0 0 6px 0'><span style='color:%1'>● </span>%2</p>")
                 .arg (severityColor (i.severity).name (), describe (i).toHtmlEscaped ());
   }
   details_->setText (html);
}
