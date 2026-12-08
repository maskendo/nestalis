#include "BentPart.hpp"
#include "CornerTools.hpp"
#include "DecimalSpinBox.hpp"
#include "PressBrake.hpp"
#include "I18n.hpp"
#include "Theme.hpp"
#include "View3D.hpp"

#include "nestalis/Config.hpp"
#include "nestalis/Model3D.hpp"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QSettings>
#include <QSpinBox>
#include <QSplitter>
#include <QTableWidget>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>
#include <numeric>

using namespace nestalis;

namespace
{
QString T (const char *text)
{
   return I18n::text (text);
}

QString num (double v, int decimals = 1)
{
   QString s = QLocale ().toString (v, 'f', decimals);
   if (decimals > 0 && s.contains (QLocale ().decimalPoint ())) {
      while (s.endsWith (QLatin1Char ('0'))) {
         s.chop (1);
      }
      if (s.endsWith (QLocale ().decimalPoint ())) {
         s.chop (1);
      }
   }
   return s;
}

QString letter (int i)
{
   return QString (QChar ('A' + i));
}
} // namespace

/// The profile seen from its end (with a little of its depth), each leg with its letter and size.
class ProfileSketch : public QWidget
{
public:
   ProfileSketch ()
   {
      setMinimumSize (260, 150);
      setSizePolicy (QSizePolicy::Expanding, QSizePolicy::Fixed);
      connect (Theme::notifier (), &Theme::Notifier::changed, this, [this] { update (); });
   }

   void set (std::vector<double> legs, std::vector<double> angles, std::vector<QString> names, QString depthName, double heading)
   {
      heading_ = heading;
      legs_ = std::move (legs);
      angles_ = std::move (angles);
      names_ = std::move (names);
      depthName_ = std::move (depthName);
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
      if (legs_.empty ()) {
         return;
      }
      // The legs one after the other, turning by each angle (+ to the left: up).
      std::vector<QPointF> pts {{0.0, 0.0}};
      double heading = heading_ * M_PI / 180.0;
      for (size_t i = 0; i < legs_.size (); ++i) {
         const double len = std::max (1.0, legs_[i]);
         pts.push_back (pts.back () + QPointF (len * std::cos (heading), len * std::sin (heading)));
         if (i < angles_.size ()) {
            heading += angles_[i] * M_PI / 180.0;
         }
      }
      QRectF box;
      for (const QPointF &q : pts) {
         box = box.isNull () ? QRectF (q, QSizeF (1e-6, 1e-6)) : box.united (QRectF (q, QSizeF (1e-6, 1e-6)));
      }
      const QPointF depth (26.0, -18.0); // px, the oblique of the depth
      const QRectF area = QRectF (rect ()).adjusted (34, 22 - depth.y (), -34 - depth.x (), -22);
      const double scale = std::min (area.width () / std::max (box.width (), 1.0), area.height () / std::max (box.height (), 1.0));
      const QPointF origin = area.center () - QPointF ((box.center ().x ()) * scale, -(box.center ().y ()) * scale);
      auto screen = [&] (const QPointF &q) { return origin + QPointF (q.x () * scale, -q.y () * scale); };
      QPolygonF front, back;
      for (const QPointF &q : pts) {
         front << screen (q);
         back << screen (q) + depth;
      }
      QColor faint = c.muted;
      faint.setAlpha (130);
      p.setBrush (Qt::NoBrush);
      p.setPen (QPen (faint, 1.2));
      p.drawPolyline (back);
      for (const QPointF &q : front) {
         p.drawLine (q, q + depth);
      }
      QPen stroke (c.accent, 4.0);
      stroke.setJoinStyle (Qt::RoundJoin);
      stroke.setCapStyle (Qt::FlatCap);
      p.setPen (stroke);
      p.drawPolyline (front);
      // Letters, on the side of each leg away from the middle of the figure.
      QFont f = font ();
      f.setBold (true);
      p.setFont (f);
      const QPointF centre = std::accumulate (front.begin (), front.end (), QPointF ()) / front.size ();
      for (size_t i = 0; i < legs_.size () && i < names_.size (); ++i) {
         const QPointF a = front[static_cast<int> (i)], b = front[static_cast<int> (i) + 1], mid = (a + b) / 2.0;
         QPointF n (-(b - a).y (), (b - a).x ());
         const double len = std::hypot (n.x (), n.y ());
         if (len < 1e-9) {
            continue;
         }
         n /= len;
         if (QPointF::dotProduct (n, mid - centre) < 0.0) {
            n = -n;
         }
         const QPointF at = mid + n * 16.0;
         p.setPen (c.text);
         p.drawText (QRectF (at.x () - 40, at.y () - 10, 80, 20), Qt::AlignCenter, names_[i]);
      }
      if (!depthName_.isEmpty ()) {
         const QPointF a = front.last (), b = a + depth;
         p.setPen (c.muted);
         p.drawText (QRectF ((a + b).x () / 2.0 + 6, (a + b).y () / 2.0 - 16, 90, 20), Qt::AlignLeft | Qt::AlignVCenter, depthName_);
      }
   }

private:
   std::vector<double> legs_, angles_;
   std::vector<QString> names_;
   QString depthName_;
   double heading_ {0.0};
};

/// The flat pattern to cut: its outline, the bend lines (dashed) with their angles, its size.
class FlatSketch : public QWidget
{
public:
   FlatSketch ()
   {
      setMinimumSize (300, 150);
      connect (Theme::notifier (), &Theme::Notifier::changed, this, [this] { update (); });
      corner_ = new CornerTools (this);
      dims_ = QSettings ().value (QStringLiteral ("bent/flatDimensions"), true).toBool ();
      QToolButton *dims = corner_->add (QStringLiteral ("dims"), T ("Dimensions: where the bend lines are, and the size of the flat pattern"),
                                        QStringLiteral ("dims"), true);
      dims->setChecked (dims_);
      connect (dims, &QToolButton::toggled, this, [this] (bool on) {
         dims_ = on;
         QSettings ().setValue (QStringLiteral ("bent/flatDimensions"), on);
         update ();
      });
   }

   CornerTools *corner () const { return corner_; }
   /// The dimensions drawn the last time: "across 29,72", "along 112,36"… (for the checks).
   QStringList shownDimensions () const { return shown_; }

   void set (const FlatPattern &f)
   {
      pattern_ = f;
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
      p.setPen (c.muted);
      p.drawText (QRectF (rect ()).adjusted (10, 6, -10, 0), Qt::AlignLeft | Qt::AlignTop, T ("Flat pattern"));
      const Ring &o = pattern_.part.shape.outer;
      if (o.size () < 3 || pattern_.width <= 0.0 || pattern_.height <= 0.0) {
         return;
      }
      // Lying down when it is taller than wide: the bend lines across, their angles beside them.
      const bool turned = pattern_.height > pattern_.width;
      const double w = turned ? pattern_.height : pattern_.width, h = turned ? pattern_.width : pattern_.height;
      const QRectF area = QRectF (rect ()).adjusted (64, 30, -64, dims_ ? -48 : -30);
      const double scale = std::min (area.width () / w, area.height () / h);
      const QPointF origin (area.center ().x () - w * scale / 2.0, area.center ().y () + h * scale / 2.0);
      auto screen = [&] (const Point &q) {
         const double x = q.x * Config::invSCALE (), y = q.y * Config::invSCALE ();
         return origin + (turned ? QPointF (y * scale, -x * scale) : QPointF (x * scale, -y * scale));
      };
      QPainterPath path;
      QPolygonF outer;
      for (const Point &q : o) {
         outer << screen (q);
      }
      path.addPolygon (outer);
      path.closeSubpath ();
      for (const Ring &h : pattern_.part.shape.holes) {
         QPolygonF hole;
         for (const Point &q : h) {
            hole << screen (q);
         }
         path.addPolygon (hole);
         path.closeSubpath ();
      }
      p.setPen (QPen (c.shapeStroke, 1.4));
      p.setBrush (c.shapeFill);
      p.drawPath (path);
      QPen dash (c.accent, 1.4, Qt::DashLine);
      for (size_t i = 0; i < pattern_.part.marks.size (); ++i) {
         const Ring &m = pattern_.part.marks[i];
         if (m.size () < 2) {
            continue;
         }
         const QPointF a = screen (m.front ()), b = screen (m.back ());
         p.setPen (dash);
         p.drawLine (a, b);
         const double angle = pattern_.part.bendAngle (i);
         p.setPen (c.accent);
         const QString text = (angle > 0 ? QStringLiteral ("↑ ") : QStringLiteral ("↓ ")) + num (std::fabs (angle)) + QStringLiteral ("°");
         if (dims_) {
            // The sides hold the dimensions: the angle on the line, by its middle.
            const QPointF mid = (a + b) / 2.0;
            const QFontMetricsF fm (p.font ());
            const QRectF label (mid.x () - fm.horizontalAdvance (text) / 2.0 - 4, mid.y () - fm.height () / 2.0 - 1, fm.horizontalAdvance (text) + 8,
                                fm.height () + 2);
            p.setPen (Qt::NoPen);
            p.setBrush (c.canvas);
            p.drawRoundedRect (label, 3, 3);
            p.setPen (c.accent);
            p.drawText (label, Qt::AlignCenter, text);
            p.setBrush (Qt::NoBrush);
            continue;
         }
         // Beside the line's end, on alternate sides, so near lines do not mix their numbers.
         const bool across = std::fabs (a.y () - b.y ()) < std::fabs (a.x () - b.x ());
         const bool first = i % 2 == 0;
         const QRectF bounds = outer.boundingRect ().adjusted (1.5, 1.5, -1.5, -1.5);
         if (bounds.contains (a) && bounds.contains (b)) { // a line inside (a tray): by its middle, towards the centre
            const QPointF mid = (a + b) / 2.0, in = bounds.center () - mid;
            const QPointF at = mid + (std::fabs (in.x ()) > std::fabs (in.y ()) ? QPointF (in.x () > 0 ? 36.0 : -36.0, 0.0)
                                                                                : QPointF (0.0, in.y () > 0 ? 14.0 : -14.0));
            p.drawText (QRectF (at.x () - 30, at.y () - 9, 60, 18), Qt::AlignCenter, text);
         } else if (across) {
            const QPointF end = (a.x () < b.x ()) == first ? a : b;
            p.drawText (first ? QRectF (end.x () - 62, end.y () - 9, 56, 18) : QRectF (end.x () + 6, end.y () - 9, 56, 18),
                        (first ? Qt::AlignRight : Qt::AlignLeft) | Qt::AlignVCenter, text);
         } else {
            const QPointF end = (a.y () < b.y ()) == first ? a : b;
            p.drawText (first ? QRectF (end.x () - 30, end.y () - 22, 60, 18) : QRectF (end.x () - 30, end.y () + 4, 60, 18),
                        Qt::AlignCenter, text);
         }
      }
      shown_.clear ();
      if (dims_) {
         drawDimensions (p, outer.boundingRect (), scale);
      }
      p.setPen (c.muted);
      p.drawText (QRectF (rect ()).adjusted (10, 0, -10, -6), Qt::AlignRight | Qt::AlignBottom,
                  QStringLiteral ("%1 × %2 mm").arg (num (pattern_.width, 2), num (pattern_.height, 2)));
   }

private:
   /// Chains of dimensions: on the left, from edge to bend line to edge across the lines that run
   /// across; underneath, the same for the lines that run up (or the whole width, if none does).
   void drawDimensions (QPainter &p, const QRectF &box, double scale)
   {
      std::vector<double> ys {box.top (), box.bottom ()}, xs {box.left (), box.right ()};
      // The bend lines, on the screen (as drawn above).
      const bool turned = pattern_.height > pattern_.width;
      const double w = turned ? pattern_.height : pattern_.width, h = turned ? pattern_.width : pattern_.height;
      const QRectF area = QRectF (rect ()).adjusted (64, 30, -64, -48);
      const QPointF origin (area.center ().x () - w * scale / 2.0, area.center ().y () + h * scale / 2.0);
      auto screen = [&] (const Point &q) {
         const double x = q.x * Config::invSCALE (), y = q.y * Config::invSCALE ();
         return origin + (turned ? QPointF (y * scale, -x * scale) : QPointF (x * scale, -y * scale));
      };
      for (const Ring &m : pattern_.part.marks) {
         if (m.size () < 2) {
            continue;
         }
         const QPointF a = screen (m.front ()), b = screen (m.back ());
         if (std::fabs (a.y () - b.y ()) < 0.5) {
            ys.push_back (a.y ());
         } else if (std::fabs (a.x () - b.x ()) < 0.5) {
            xs.push_back (a.x ());
         }
      }
      auto tidy = [] (std::vector<double> &v) {
         std::sort (v.begin (), v.end ());
         v.erase (std::unique (v.begin (), v.end (), [] (double a, double b) { return std::fabs (a - b) < 0.5; }), v.end ());
      };
      tidy (ys);
      tidy (xs);
      const Theme::Palette &c = Theme::colors ();
      QFont small = font ();
      small.setPointSizeF (small.pointSizeF () * 0.92);
      p.setFont (small);
      const QFontMetricsF fm (small);
      auto arrow = [&] (const QPointF &tip, const QPointF &dir) {
         const QPointF n (-dir.y (), dir.x ());
         p.setPen (Qt::NoPen);
         p.setBrush (c.muted);
         p.drawPolygon (QPolygonF () << tip << tip - dir * 6.0 + n * 2.4 << tip - dir * 6.0 - n * 2.4);
         p.setBrush (Qt::NoBrush);
      };
      const QPen line (c.muted, 1.0);
      // Underneath: along the width.
      const double y = box.bottom () + 16.0;
      for (double x : xs) {
         p.setPen (line);
         p.drawLine (QPointF (x, box.bottom () + 3), QPointF (x, y + 4));
      }
      for (size_t i = 0; i + 1 < xs.size (); ++i) {
         const double x0 = xs[i], x1 = xs[i + 1];
         p.setPen (line);
         p.drawLine (QPointF (x0, y), QPointF (x1, y));
         arrow (QPointF (x0, y), QPointF (-1, 0));
         arrow (QPointF (x1, y), QPointF (1, 0));
         const QString text = num ((x1 - x0) / scale, 2);
         p.setPen (c.text);
         p.drawText (QRectF ((x0 + x1) / 2.0 - 40, y + 2, 80, fm.height ()), Qt::AlignHCenter | Qt::AlignTop, text);
         shown_ << QStringLiteral ("along %1").arg (text);
      }
      // On the left: across.
      const double x = box.left () - 18.0;
      for (double yy : ys) {
         p.setPen (line);
         p.drawLine (QPointF (box.left () - 3, yy), QPointF (x - 4, yy));
      }
      for (size_t i = 0; i + 1 < ys.size (); ++i) {
         const double y0 = ys[i], y1 = ys[i + 1];
         p.setPen (line);
         p.drawLine (QPointF (x, y0), QPointF (x, y1));
         arrow (QPointF (x, y0), QPointF (0, -1));
         arrow (QPointF (x, y1), QPointF (0, 1));
         const QString text = num ((y1 - y0) / scale, 2);
         p.save ();
         p.translate (x - 4.0, (y0 + y1) / 2.0);
         p.rotate (-90.0);
         p.setPen (c.text);
         p.drawText (QRectF (-40, -fm.height (), 80, fm.height ()), Qt::AlignHCenter | Qt::AlignBottom, text);
         p.restore ();
         shown_ << QStringLiteral ("across %1").arg (text);
      }
   }

   FlatPattern pattern_;
   CornerTools *corner_ {nullptr};
   bool dims_ {true};
   QStringList shown_;
};

BentPartDialog::BentPartDialog (double thickness, double density, QWidget *parent) : QDialog (parent), density_ (density)
{
   setWindowTitle (T ("Bent part"));
   Theme::applyTitleBar (this);
   QSettings s;

   auto *intro = new QLabel (T ("An angle, a channel, a Z, a hat or a tray from the sizes on the drawing: Nestalis works out the flat "
                                "pattern to cut, with its bend lines, from the sheet’s thickness, the inside radius and the K factor."));
   intro->setWordWrap (true);
   intro->setObjectName (QStringLiteral ("hint"));

   kind_ = new QComboBox;
   kind_->setObjectName (QStringLiteral ("bentKind"));
   kind_->addItem (T ("Angle (L)"));
   kind_->addItem (T ("Channel (U)"));
   kind_->addItem (T ("Z profile"));
   kind_->addItem (T ("Hat (omega)"));
   kind_->addItem (T ("Tray (box without lid)"));
   kind_->addItem (T ("Your own profile"));

   sketch_ = new ProfileSketch;

   auto spin = [] (double lo, double hi, int decimals, const QString &suffix) {
      auto *b = new DecimalSpinBox;
      b->setRange (lo, hi);
      b->setDecimals (decimals);
      b->setSuffix (suffix);
      b->setAlignment (Qt::AlignRight);
      b->setKeyboardTracking (false);
      return b;
   };

   sizesBox_ = new QWidget;
   auto *sizesForm = new QFormLayout (sizesBox_);
   sizesForm->setContentsMargins (0, 0, 0, 0);
   for (int i = 0; i < 4; ++i) {
      sizeLabels_[i] = new QLabel;
      sizes_[i] = spin (i == 3 ? 0.0 : 0.5, 20000.0, 2, T (" mm"));
      sizes_[i]->setObjectName (QStringLiteral ("bentSize%1").arg (i));
      sizesForm->addRow (sizeLabels_[i], sizes_[i]);
   }
   angleLabel_ = new QLabel (T ("Bend angle"));
   angle_ = spin (1.0, 179.0, 1, QStringLiteral ("°"));
   angle_->setValue (90.0);
   angle_->setToolTip (T ("How far each bend turns: 90° for a square bend"));
   sizesForm->addRow (angleLabel_, angle_);
   depthLabel_ = new QLabel (T ("Length"));
   depth_ = spin (1.0, 20000.0, 2, T (" mm"));
   depth_->setObjectName (QStringLiteral ("bentDepth"));
   depth_->setToolTip (T ("How long the profile is, along its bends"));
   sizesForm->addRow (depthLabel_, depth_);

   // Your own profile: legs and the bend after each one.
   customBox_ = new QWidget;
   auto *customLayout = new QVBoxLayout (customBox_);
   customLayout->setContentsMargins (0, 0, 0, 0);
   customTable_ = new QTableWidget (0, 2);
   customTable_->setObjectName (QStringLiteral ("bentCustom"));
   customTable_->setHorizontalHeaderLabels ({T ("Leg"), T ("Then bend")});
   customTable_->horizontalHeader ()->setSectionResizeMode (QHeaderView::Stretch);
   customTable_->setMinimumHeight (170);
   customTable_->setToolTip (T ("Each leg’s size and how far the bend after it turns: + up, − down"));
   auto *customButtons = new QHBoxLayout;
   auto *addLeg = new QToolButton;
   addLeg->setText (T ("Add a leg"));
   addLeg->setToolButtonStyle (Qt::ToolButtonTextBesideIcon);
   Theme::setIcon (addLeg, QStringLiteral ("plus"));
   auto *removeLeg = new QToolButton;
   removeLeg->setText (T ("Remove the last"));
   customButtons->addWidget (addLeg);
   customButtons->addWidget (removeLeg);
   customButtons->addStretch ();
   customLayout->addWidget (customTable_);
   customLayout->addLayout (customButtons);
   connect (addLeg, &QToolButton::clicked, this, [this] {
      if (customLegs_.size () >= 12) {
         return;
      }
      customAngles_.push_back (90.0);
      customLegs_.push_back (customLegs_.empty () ? 40.0 : customLegs_.back ());
      fillCustom ();
      update3D ();
   });
   connect (removeLeg, &QToolButton::clicked, this, [this] {
      if (customLegs_.size () <= 2) {
         return;
      }
      customLegs_.pop_back ();
      customAngles_.pop_back ();
      fillCustom ();
      update3D ();
   });

   measured_ = new QComboBox;
   measured_->setObjectName (QStringLiteral ("bentMeasured"));
   measured_->addItem (T ("Outside"));
   measured_->addItem (T ("Inside"));
   measured_->setToolTip (T ("Where the drawing measures each size: to the outside faces of the bends (to where they would meet "
                             "without the radius) or to the inside ones"));

   thickness_ = spin (0.1, 100.0, 2, T (" mm"));
   thickness_->setObjectName (QStringLiteral ("bentThickness"));
   thickness_->setValue (std::max (0.1, thickness));
   thickness_->setToolTip (T ("Thickness of the sheet (the job's material)"));
   radius_ = spin (0.0, 200.0, 2, T (" mm"));
   radius_->setValue (s.contains (QStringLiteral ("part3d/radius")) ? s.value (QStringLiteral ("part3d/radius")).toDouble () : thickness_->value ());
   radius_->setToolTip (T ("Inside radius of the bends (the press brake's tooling); about the thickness is usual"));
   kFactor_ = spin (0.0, 0.5, 2, QString ());
   kFactor_->setValue (s.value (QStringLiteral ("part3d/k"), 0.33).toDouble ());
   kFactor_->setSingleStep (0.01);
   kFactor_->setToolTip (T ("Where the bend neither stretches nor shrinks, as a share of the thickness from the inside (0.33 for most\n"
                            "air bending, up to 0.5 for thin sheet or a large radius)"));

   name_ = new QLineEdit;
   name_->setObjectName (QStringLiteral ("bentName"));
   connect (name_, &QLineEdit::textEdited, this, [this] { nameTouched_ = true; });
   copies_ = new QSpinBox;
   copies_->setRange (1, 100000);
   copies_->setAlignment (Qt::AlignRight);

   auto *sheetForm = new QFormLayout;
   sheetForm->addRow (T ("Sizes measured"), measured_);
   sheetForm->addRow (T ("Thickness"), thickness_);
   sheetForm->addRow (T ("Inside radius"), radius_);
   sheetForm->addRow (T ("K factor"), kFactor_);
   sheetForm->addRow (T ("Name"), name_);
   sheetForm->addRow (T ("Copies"), copies_);

   sizesHint_ = new QLabel;
   sizesHint_->setObjectName (QStringLiteral ("hint"));
   sizesHint_->setWordWrap (true);

   auto *left = new QWidget;
   auto *leftLayout = new QVBoxLayout (left);
   leftLayout->setContentsMargins (0, 0, 0, 0);
   leftLayout->addWidget (kind_);
   leftLayout->addWidget (sketch_);
   leftLayout->addWidget (sizesBox_);
   leftLayout->addWidget (customBox_);
   leftLayout->addWidget (sizesHint_);
   leftLayout->addLayout (sheetForm);
   leftLayout->addStretch ();
   left->setMinimumWidth (330);
   left->setMaximumWidth (420);

   view_ = new View3D;
   view_->setObjectName (QStringLiteral ("bentView3D"));
   view_->setMinimumSize (380, 260);
   flat_ = new FlatSketch;
   auto *right = new QSplitter (Qt::Vertical);
   right->addWidget (view_);
   right->addWidget (flat_);
   right->setStretchFactor (0, 3);
   right->setStretchFactor (1, 2);
   right->setChildrenCollapsible (false);
   // Either view over the whole right side (the other hidden), with the button in its corner.
   CornerViews::addExpand (view_->corner (), {flat_});
   CornerViews::addExpand (flat_->corner (), {view_});

   // Holes: a row of round ones along a leg (bolts, rivets, fixings).
   holes_ = new QCheckBox (T ("Holes"));
   holes_->setObjectName (QStringLiteral ("bentHoles"));
   holes_->setToolTip (T ("A row of round holes along a leg, in the middle of its flat part"));
   holeLeg_ = new QComboBox;
   holeLeg_->setObjectName (QStringLiteral ("bentHoleLeg"));
   holeLeg_->setToolTip (T ("The leg the holes go on"));
   holeDiameter_ = spin (0.5, 500.0, 2, T (" mm"));
   holeDiameter_->setPrefix (QStringLiteral ("Ø "));
   holeDiameter_->setValue (QSettings ().value (QStringLiteral ("bentpart/holeDiameter"), 9.0).toDouble ());
   holeCount_ = new QSpinBox;
   holeCount_->setRange (1, 500);
   holeCount_->setSuffix (T (" holes"));
   holeCount_->setAlignment (Qt::AlignRight);
   holeCount_->setKeyboardTracking (false);
   holeCount_->setValue (QSettings ().value (QStringLiteral ("bentpart/holeCount"), 4).toInt ());
   holeEnds_ = spin (0.5, 20000.0, 1, T (" mm"));
   holeEnds_->setToolTip (T ("From each end of the profile to the middle of the first and the last hole"));
   holeEnds_->setValue (QSettings ().value (QStringLiteral ("bentpart/holeEnds"), 25.0).toDouble ());
   holesRow_ = new QWidget;
   auto *holesLayout = new QHBoxLayout (holesRow_);
   holesLayout->setContentsMargins (0, 0, 0, 0);
   holesLayout->addWidget (holes_);
   holesLayout->addWidget (new QLabel (T ("on")));
   holesLayout->addWidget (holeLeg_);
   holesLayout->addWidget (holeDiameter_);
   holesLayout->addWidget (holeCount_);
   holesLayout->addWidget (new QLabel (T ("from the ends")));
   holesLayout->addWidget (holeEnds_);
   holesLayout->addStretch ();
   for (QWidget *wgt : std::initializer_list<QWidget *> {holeLeg_, holeDiameter_, holeCount_, holeEnds_}) {
      wgt->setEnabled (false);
   }
   connect (holes_, &QCheckBox::toggled, this, [this] (bool on) {
      for (QWidget *wgt : std::initializer_list<QWidget *> {holeLeg_, holeDiameter_, holeCount_, holeEnds_}) {
         wgt->setEnabled (on);
      }
      update3D ();
   });
   connect (holeLeg_, QOverload<int>::of (&QComboBox::currentIndexChanged), this, [this] { update3D (); });
   connect (holeCount_, QOverload<int>::of (&QSpinBox::valueChanged), this, [this] { update3D (); });
   for (DecimalSpinBox *b : {holeDiameter_, holeEnds_}) {
      connect (b, QOverload<double>::of (&QDoubleSpinBox::valueChanged), this, [this] { update3D (); });
   }
   auto *rightBox = new QWidget;
   auto *rightLayout = new QVBoxLayout (rightBox);
   rightLayout->setContentsMargins (0, 0, 0, 0);
   rightLayout->addWidget (right, 1);
   rightLayout->addWidget (holesRow_);

   summary_ = new QLabel;
   summary_->setObjectName (QStringLiteral ("bentSummary"));
   summary_->setWordWrap (true);
   summary_->setTextFormat (Qt::RichText);

   auto *buttons = new QDialogButtonBox (QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
   ok_ = buttons->button (QDialogButtonBox::Ok);
   ok_->setText (T ("Add to the parts"));
   buttons->button (QDialogButtonBox::Cancel)->setText (T ("Cancel"));
   connect (buttons, &QDialogButtonBox::accepted, this, [this] {
      remember ();
      accept ();
   });
   connect (buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

   auto *body = new QHBoxLayout;
   body->addWidget (left);
   body->addWidget (rightBox, 1);
   auto *layout = new QVBoxLayout (this);
   layout->addWidget (intro);
   layout->addLayout (body, 1);
   layout->addWidget (summary_);
   layout->addWidget (buttons);
   resize (1040, 700);

   // What was used last time.
   measured_->setCurrentIndex (s.value (QStringLiteral ("bentpart/inside"), false).toBool () ? 1 : 0);
   angle_->setValue (s.value (QStringLiteral ("bentpart/angle"), 90.0).toDouble ());
   const int kind = std::clamp (s.value (QStringLiteral ("bentpart/kind"), 1).toInt (), 0, 5);
   kind_->setCurrentIndex (kind);
   connect (kind_, QOverload<int>::of (&QComboBox::currentIndexChanged), this, [this] { kindChanged (); });
   for (DecimalSpinBox *b : {sizes_[0], sizes_[1], sizes_[2], sizes_[3], angle_, depth_, thickness_, radius_, kFactor_}) {
      connect (b, QOverload<double>::of (&QDoubleSpinBox::valueChanged), this, [this] { update3D (); });
   }
   connect (measured_, QOverload<int>::of (&QComboBox::currentIndexChanged), this, [this] { update3D (); });
   loading_ = false;
   kindChanged ();
}

BentPartDialog::Kind BentPartDialog::kind () const
{
   return static_cast<Kind> (kind_->currentIndex ());
}

void BentPartDialog::setKind (Kind kind)
{
   kind_->setCurrentIndex (static_cast<int> (kind));
}

void BentPartDialog::setSizes (const std::vector<double> &sizes)
{
   loading_ = true;
   for (size_t i = 0; i < sizes.size () && i < 4; ++i) {
      sizes_[i]->setValue (sizes[i]);
   }
   loading_ = false;
   update3D ();
}

void BentPartDialog::setAngle (double degrees)
{
   angle_->setValue (degrees);
}

void BentPartDialog::setDepth (double mm)
{
   depth_->setValue (mm);
}

void BentPartDialog::setSheet (double thickness, double innerRadius, double kFactor)
{
   loading_ = true;
   thickness_->setValue (thickness);
   radius_->setValue (innerRadius >= 0.0 ? innerRadius : thickness);
   kFactor_->setValue (kFactor);
   loading_ = false;
   update3D ();
}

void BentPartDialog::setOutside (bool outside)
{
   measured_->setCurrentIndex (outside ? 0 : 1);
}

void BentPartDialog::setCustom (const std::vector<double> &legs, const std::vector<double> &angles)
{
   customLegs_ = legs;
   customAngles_ = angles;
   customAngles_.resize (customLegs_.empty () ? 0 : customLegs_.size () - 1, 90.0);
   setKind (Custom);
   fillCustom ();
   update3D ();
}

BendSettings BentPartDialog::settings () const
{
   BendSettings b;
   b.thickness = thickness_->value ();
   b.innerRadius = radius_->value ();
   b.kFactor = kFactor_->value ();
   return b;
}

void BentPartDialog::kindChanged ()
{
   const Kind k = kind ();
   struct Look {
      const char *labels[4];
      double values[4];
      const char *hint;
   };
   static const Look looks[] = {
      {{"A: first leg", "B: second leg", nullptr, nullptr}, {50, 30, 0, 0}, nullptr},
      {{"A: side", "B: base", "C: side", nullptr}, {30, 60, 30, 0}, nullptr},
      {{"A: first flange", "B: web", "C: second flange", nullptr}, {30, 50, 30, 0}, nullptr},
      {{"A: flange", "B: height", "C: top", nullptr}, {20, 30, 40, 0}, "The two flanges are the same; each size runs to the outside (or the inside) of the bends at its ends."},
      {{"Length", "Width", "Height", "Corner relief"}, {300, 200, 40, 0.5}, "The corners are cut away so the sides do not meet; the relief cuts a little more there so the bends do not tear."},
      {{nullptr, nullptr, nullptr, nullptr}, {0, 0, 0, 0}, "Each leg’s size, and the bend after it: + up, − down. Up to 12 legs."},
   };
   const Look &l = looks[static_cast<int> (k)];
   loading_ = true;
   QSettings s;
   for (int i = 0; i < 4; ++i) {
      const bool shown = l.labels[i] != nullptr;
      sizeLabels_[i]->setVisible (shown);
      sizes_[i]->setVisible (shown);
      if (shown) {
         sizeLabels_[i]->setText (T (l.labels[i]));
         sizes_[i]->setValue (s.value (QStringLiteral ("bentpart/k%1/size%2").arg (static_cast<int> (k)).arg (i), l.values[i]).toDouble ());
      }
   }
   const bool profile = k != Tray && k != Custom;
   angleLabel_->setVisible (profile);
   angle_->setVisible (profile);
   depthLabel_->setVisible (k != Tray);
   depth_->setVisible (k != Tray);
   depth_->setValue (s.value (QStringLiteral ("bentpart/k%1/depth").arg (static_cast<int> (k)), 200.0).toDouble ());
   sizesBox_->setVisible (true);
   customBox_->setVisible (k == Custom);
   sizesHint_->setVisible (l.hint != nullptr);
   sizesHint_->setText (l.hint ? T (l.hint) : QString ());
   if (k == Custom) {
      fillCustom ();
   }
   loading_ = false;
   update3D ();
}

void BentPartDialog::fillCustom ()
{
   const bool was = loading_;
   loading_ = true;
   customTable_->setRowCount (static_cast<int> (customLegs_.size ()));
   for (int r = 0; r < static_cast<int> (customLegs_.size ()); ++r) {
      customTable_->setVerticalHeaderItem (r, new QTableWidgetItem (letter (r)));
      auto *leg = new DecimalSpinBox;
      leg->setRange (0.5, 20000.0);
      leg->setDecimals (2);
      leg->setSuffix (T (" mm"));
      leg->setAlignment (Qt::AlignRight);
      leg->setFrame (false);
      leg->setKeyboardTracking (false);
      leg->setValue (customLegs_[static_cast<size_t> (r)]);
      connect (leg, QOverload<double>::of (&QDoubleSpinBox::valueChanged), this, [this, r] (double v) {
         if (r < static_cast<int> (customLegs_.size ())) {
            customLegs_[static_cast<size_t> (r)] = v;
            update3D ();
         }
      });
      customTable_->setCellWidget (r, 0, leg);
      if (r + 1 < static_cast<int> (customLegs_.size ())) {
         auto *a = new DecimalSpinBox;
         a->setRange (-179.0, 179.0);
         a->setDecimals (1);
         a->setSuffix (QStringLiteral ("°"));
         a->setAlignment (Qt::AlignRight);
         a->setFrame (false);
         a->setKeyboardTracking (false);
         a->setValue (customAngles_[static_cast<size_t> (r)]);
         connect (a, QOverload<double>::of (&QDoubleSpinBox::valueChanged), this, [this, r] (double v) {
            if (r < static_cast<int> (customAngles_.size ())) {
               customAngles_[static_cast<size_t> (r)] = v;
               update3D ();
            }
         });
         customTable_->setCellWidget (r, 1, a);
      } else {
         customTable_->removeCellWidget (r, 1);
         auto *end = new QTableWidgetItem (T ("(end)"));
         end->setFlags (Qt::ItemIsEnabled);
         end->setTextAlignment (Qt::AlignCenter);
         customTable_->setItem (r, 1, end);
      }
   }
   loading_ = was;
}

Profile BentPartDialog::profile () const
{
   Profile p;
   const double a = angle_->value ();
   const double A = sizes_[0]->value (), B = sizes_[1]->value (), C = sizes_[2]->value ();
   switch (kind ()) {
   case Angle:
      p.legs = {A, B};
      p.angles = {a};
      break;
   case Channel:
      p.legs = {A, B, C};
      p.angles = {a, a};
      break;
   case Zed:
      p.legs = {A, B, C};
      p.angles = {a, -a};
      break;
   case Hat:
      p.legs = {A, B, C, B, A};
      p.angles = {a, -a, -a, a};
      break;
   case Tray:
      p.legs = {C, A, C};
      p.angles = {90.0, 90.0};
      break;
   case Custom:
      p.legs = customLegs_;
      p.angles = customAngles_;
      break;
   }
   p.depth = depth_->value ();
   p.outside = measured_->currentIndex () == 0;
   return p;
}

QString BentPartDialog::autoName () const
{
   const Profile p = profile ();
   QStringList sizes;
   const int n = kind () == Hat ? 3 : static_cast<int> (std::min<size_t> (p.legs.size (), 6));
   const Kind k = kind ();
   if (k == Tray) {
      sizes << num (sizes_[0]->value ()) << num (sizes_[1]->value ()) << num (sizes_[2]->value ());
   } else {
      for (int i = 0; i < n; ++i) {
         sizes << num (k == Hat ? sizes_[i]->value () : p.legs[static_cast<size_t> (i)]);
      }
   }
   static const char *names[] = {"Angle", "Channel", "Z profile", "Hat", "Tray", "Profile"};
   QString name = T (names[static_cast<int> (k)]) + QLatin1Char (' ') + sizes.join (QStringLiteral ("×"));
   if (k != Tray) {
      name += QStringLiteral (" L%1").arg (num (depth_->value ()));
   }
   return name + QStringLiteral (" e%1").arg (num (thickness_->value (), 2));
}

void BentPartDialog::update3D ()
{
   if (loading_) {
      return;
   }
   const Kind k = kind ();
   const BendSettings bs = settings ();
   const Profile p = profile ();
   std::vector<QString> names;
   if (k == Tray) {
      names = {T ("Height"), T ("Length"), T ("Height")};
   } else if (k == Hat) {
      names = {QStringLiteral ("A"), QStringLiteral ("B"), QStringLiteral ("C"), QStringLiteral ("B"), QStringLiteral ("A")};
   } else {
      for (size_t i = 0; i < p.legs.size (); ++i) {
         names.push_back (letter (static_cast<int> (i)));
      }
   }
   // Started downwards, an angle, a channel and a tray stand as on the drawing; a Z and a hat lie.
   const bool stands = k == Angle || k == Channel || k == Tray || (k == Custom && !p.angles.empty () && p.angles.front () > 0.0 && p.legs.size () <= 3);
   sketch_->set (p.legs, p.angles, names, k == Tray ? T ("Width") : T ("Length"), stands ? -90.0 : 0.0);

   const std::string id = (nameTouched_ ? name_->text () : autoName ()).toStdString ();
   if (k == Tray) {
      pattern_ = developTray (sizes_[0]->value (), sizes_[1]->value (), sizes_[2]->value (), sizes_[3]->value (), p.outside, bs, id);
   } else {
      pattern_ = developProfile (p, bs, id);
   }
   // The legs the holes can go on (a profile's; not a tray's).
   holesRow_->setEnabled (k != Tray);
   {
      QStringList legs;
      for (size_t i = 0; i < p.legs.size () && k != Tray; ++i) {
         legs << QStringLiteral ("%1 · %2").arg (i + 1).arg (i < names.size () ? names[i] : letter (static_cast<int> (i)));
      }
      QStringList shown;
      for (int i = 0; i < holeLeg_->count (); ++i) {
         shown << holeLeg_->itemText (i);
      }
      if (shown != legs) {
         const QSignalBlocker block (holeLeg_);
         const int was = holeLeg_->currentIndex ();
         holeLeg_->clear ();
         holeLeg_->addItems (legs);
         holeLeg_->setCurrentIndex (was >= 0 && was < legs.size () ? was : std::min<int> (1, legs.size () - 1));
      }
   }
   if (k != Tray && holes_->isChecked () && pattern_.problem.empty () && holeLeg_->currentIndex () >= 0) {
      std::string why;
      if (!addLegHoles (pattern_, static_cast<size_t> (holeLeg_->currentIndex ()), holeDiameter_->value (), holeCount_->value (),
                        holeEnds_->value (), &why)) {
         pattern_.problem = why;
      }
   }
   if (!nameTouched_) {
      name_->setText (autoName ());
   }
   flat_->set (pattern_);

   // Folded, as the press brake will leave it.
   Solid3D solid;
   if (pattern_.problem.empty ()) {
      std::vector<BendLine> lines;
      for (size_t i = 0; i < pattern_.part.marks.size (); ++i) {
         const Ring &m = pattern_.part.marks[i];
         lines.push_back ({m.front ().x * Config::invSCALE (), m.front ().y * Config::invSCALE (), m.back ().x * Config::invSCALE (),
                           m.back ().y * Config::invSCALE (), pattern_.part.bendAngle (i)});
      }
      FoldSettings fs;
      fs.thickness = bs.thickness;
      fs.innerRadius = bs.innerRadius;
      fs.kFactor = bs.kFactor;
      solid = Model3D::fold (pattern_.part.shape, lines, fs);
   }
   view_->setMesh (solid.mesh, false);
   view_->fit ();

   const Theme::Palette &c = Theme::colors ();
   QString text;
   if (!pattern_.problem.empty ()) {
      text = QStringLiteral ("<span style='color:%1'>%2</span>").arg (c.danger.name (), T (pattern_.problem.c_str ()).toHtmlEscaped ());
   } else {
      const size_t bends = pattern_.part.marks.size ();
      const double area = pattern_.part.shape.outer.size () >= 3 ? std::fabs (pattern_.width * pattern_.height) : 0.0;
      double cut = area;
      if (k == Tray) {
         const double corner = std::max (0.0, (pattern_.width - std::fabs (pattern_.part.shape.outer[1].x - pattern_.part.shape.outer[0].x) * Config::invSCALE ()) / 2.0);
         cut -= 4.0 * corner * corner;
      }
      const double grams = cut * bs.thickness / 1000.0 * density_;
      text = T ("Flat pattern %1 × %2 mm").arg (num (pattern_.width, 2), num (pattern_.height, 2));
      text += QStringLiteral ("  ·  ") + (bends == 1 ? T ("1 bend") : T ("%1 bends").arg (bends));
      text += QStringLiteral ("  ·  ") + (grams >= 1000.0 ? num (grams / 1000.0, 2) + QStringLiteral (" kg") : num (grams, 0) + QStringLiteral (" g"));
      if (!solid.mesh.empty ()) {
         const Box3 b = solid.mesh.bounds ();
         text += QStringLiteral ("  ·  ") + T ("folded %1 × %2 × %3 mm").arg (num (b.size ().x), num (b.size ().y), num (b.size ().z));
      }
      const PressBrakeSettings press = PressBrakeSettings::load ();
      double force = 0.0;
      for (const BendStep &st : bendSteps (pattern_.part, bs, press.press)) {
         force = std::max (force, st.force);
      }
      if (force > 0.0) {
         text += QStringLiteral ("  ·  ") + T ("%1 t a bend").arg (num (force, 1));
      }
      text = text.toHtmlEscaped ();
      // What the press brake will find hard.
      BendCheckParams check;
      check.bend = bs;
      check.press = press.check ? &press.press : nullptr;
      for (const BendIssue &issue : bendIssues (pattern_.part, check)) {
         if (issue.kind == BendIssue::ShortFlange) {
            text += QStringLiteral ("<br><span style='color:%1'>%2</span>")
                       .arg (c.warning.name (), T ("A flange of %1 mm is shorter than the %2 mm the die needs: it may slip into the V")
                                                    .arg (num (issue.size), num (issue.limit))
                                                    .toHtmlEscaped ());
            break;
         }
      }
      for (const BendIssue &issue : bendIssues (pattern_.part, check)) {
         if (issue.kind == BendIssue::HoleNearBend || issue.kind == BendIssue::BendThroughHole) {
            text += QStringLiteral ("<br><span style='color:%1'>%2</span>")
                       .arg (c.warning.name (), (issue.kind == BendIssue::HoleNearBend
                                                       ? T ("Holes %1 mm from a bend: the bend will pull them out of shape (keep them %2 mm away)")
                                                               .arg (num (issue.size), num (issue.limit))
                                                       : T ("A bend runs across the holes: they will not stay round"))
                                                      .toHtmlEscaped ());
            break;
         }
      }
      for (const BendIssue &issue : bendIssues (pattern_.part, check)) {
         if (issue.kind == BendIssue::TooLong || issue.kind == BendIssue::TooHeavy) {
            text += QStringLiteral ("<br><span style='color:%1'>%2</span>")
                       .arg (c.danger.name (), (issue.kind == BendIssue::TooLong
                                                      ? T ("A bend of %1 mm is longer than the press brake (Cut › Press brake).").arg (num (issue.size, 0))
                                                      : T ("A bend needs %1 t, more than the press brake has (Cut › Press brake). A wider V needs less.")
                                                              .arg (num (issue.size, 1)))
                                                     .toHtmlEscaped ());
            break;
         }
      }
   }
   summary_->setText (text);
   ok_->setEnabled (pattern_.problem.empty ());
}

Part BentPartDialog::part () const
{
   Part p = pattern_.part;
   const QString name = name_->text ().trimmed ();
   p.id = (name.isEmpty () ? autoName () : name).toStdString ();
   p.copies = copies_->value ();
   return p;
}

void BentPartDialog::remember () const
{
   QSettings s;
   const int k = static_cast<int> (kind ());
   s.setValue (QStringLiteral ("bentpart/kind"), k);
   s.setValue (QStringLiteral ("bentpart/inside"), measured_->currentIndex () == 1);
   s.setValue (QStringLiteral ("bentpart/angle"), angle_->value ());
   for (int i = 0; i < 4; ++i) {
      if (sizes_[i]->isVisibleTo (this)) {
         s.setValue (QStringLiteral ("bentpart/k%1/size%2").arg (k).arg (i), sizes_[i]->value ());
      }
   }
   s.setValue (QStringLiteral ("bentpart/k%1/depth").arg (k), depth_->value ());
   s.setValue (QStringLiteral ("part3d/radius"), radius_->value ());
   s.setValue (QStringLiteral ("part3d/k"), kFactor_->value ());
   s.setValue (QStringLiteral ("bentpart/holeDiameter"), holeDiameter_->value ());
   s.setValue (QStringLiteral ("bentpart/holeCount"), holeCount_->value ());
   s.setValue (QStringLiteral ("bentpart/holeEnds"), holeEnds_->value ());
}

void BentPartDialog::setHoles (int leg, double diameter, int count, double fromEnds)
{
   loading_ = true;
   holeDiameter_->setValue (diameter);
   holeCount_->setValue (std::max (1, count));
   holeEnds_->setValue (fromEnds);
   loading_ = false;
   update3D (); // the legs of the shape chosen
   if (leg >= 0 && leg < holeLeg_->count ()) {
      const QSignalBlocker block (holeLeg_);
      holeLeg_->setCurrentIndex (leg);
   }
   holes_->setChecked (count > 0);
   update3D ();
}

QStringList BentPartDialog::flatDimensions () const
{
   return flat_->shownDimensions ();
}
