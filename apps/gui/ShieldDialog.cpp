#include "ShieldDialog.hpp"
#include "I18n.hpp"
#include "NestView.hpp"
#include "Theme.hpp"

#include "nestalis/Config.hpp"
#include "nestalis/Geometry.hpp"
#include "nestalis/HeadShield.hpp"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLocale>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QSpinBox>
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

std::vector<CutPoint> toMm (const Ring &ring)
{
   std::vector<CutPoint> out;
   out.reserve (ring.size ());
   for (const Point &p : ring) {
      out.push_back (CutPoint {p.x / kScale, p.y / kScale});
   }
   if (out.size () > 1 && out.front ().x == out.back ().x && out.front ().y == out.back ().y) {
      out.pop_back ();
   }
   return out;
}

QDoubleSpinBox *mmBox (double low, double high, double value, int decimals = 1, const QString &suffix = QStringLiteral (" mm"))
{
   auto *b = new QDoubleSpinBox;
   b->setRange (low, high);
   b->setDecimals (decimals);
   b->setValue (value);
   b->setSuffix (suffix);
   b->setAlignment (Qt::AlignRight);
   b->setMinimumWidth (120);
   return b;
}
} // namespace

/// One part of the job on the slats: where they touch it, its centre of mass, and whether it tips.
class SlatPicture : public QWidget
{
public:
   SlatPicture () { setMinimumSize (300, 220); }
   void show (const Part *part, const CutParams &p, double tip)
   {
      part_ = part ? *part : Part {};
      has_ = part != nullptr;
      params_ = p;
      tip_ = tip;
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
      if (!has_ || params_.slatPitch <= 0.0) {
         return;
      }
      const QPainterPath path = NestView::toPath (part_.shape);
      QRectF b = path.boundingRect ();
      if (b.isEmpty ()) {
         return;
      }
      // At least two slat gaps in view.
      const double pitch = params_.slatPitch;
      const QRectF world = b.adjusted (-pitch, -pitch, pitch, pitch);
      const QRectF area = QRectF (rect ()).adjusted (12, 12, -12, -30);
      const double s = std::min (area.width () / world.width (), area.height () / world.height ());
      const QPointF origin (area.center ().x () - world.center ().x () * s, area.center ().y () - world.center ().y () * s);
      auto at = [&] (double x, double y) { return origin + QPointF (x, y) * s; };
      // The slats: knife edges, one every pitch, the first a third of a gap into the part.
      QPen slat (c.muted, 2.0);
      p.setPen (slat);
      const bool alongX = params_.slatsAlongX;
      const double first = (alongX ? b.top () : b.left ()) + pitch / 3.0;
      for (double k = std::floor ((alongX ? world.top () : world.left ()) - first) / pitch; ; k += 1.0) {
         const double v = first + k * pitch;
         if (v > (alongX ? world.bottom () : world.right ())) {
            break;
         }
         if (alongX) {
            p.drawLine (at (world.left (), v), at (world.right (), v));
         } else {
            p.drawLine (at (v, world.top ()), at (v, world.bottom ()));
         }
      }
      // The part, amber if it may tip, green if it rests.
      const QColor col = tip_ >= params_.shieldRisk ? c.warning : c.success;
      QColor fill = col;
      fill.setAlpha (110);
      p.save ();
      p.translate (origin);
      p.scale (s, s);
      QPen pen (col, 1.6);
      pen.setCosmetic (true);
      p.setPen (pen);
      p.setBrush (fill);
      p.drawPath (path);
      p.restore ();
      // Its centre of mass.
      std::vector<std::vector<CutPoint>> rings {toMm (part_.shape.outer)};
      double area2 = 0.0, cx = 0.0, cy = 0.0;
      for (size_t i = 0, j = rings[0].size () - 1; i < rings[0].size (); j = i++) {
         const double f = rings[0][j].x * rings[0][i].y - rings[0][i].x * rings[0][j].y;
         area2 += f;
         cx += (rings[0][j].x + rings[0][i].x) * f;
         cy += (rings[0][j].y + rings[0][i].y) * f;
      }
      if (std::fabs (area2) > 1e-9) {
         const QPointF g = at (cx / (3.0 * area2), cy / (3.0 * area2));
         p.setPen (QPen (c.text, 1.4));
         p.setBrush (Qt::NoBrush);
         p.drawEllipse (g, 5, 5);
         p.drawLine (g + QPointF (-8, 0), g + QPointF (8, 0));
         p.drawLine (g + QPointF (0, -8), g + QPointF (0, 8));
      }
      p.setPen (c.text);
      const QString text = tip_ >= params_.shieldRisk
                              ? T ("“%1” tips in %2 % of the places the slats can be under it").arg (QString::fromStdString (part_.id)).arg (std::lround (tip_ * 100))
                              : T ("“%1” rests steadily (tips in %2 % of the places)").arg (QString::fromStdString (part_.id)).arg (std::lround (tip_ * 100));
      p.drawText (QRectF (rect ()).adjusted (12, 0, -12, -8), Qt::AlignBottom | Qt::AlignHCenter | Qt::TextWordWrap, text);
   }

private:
   Part part_;
   bool has_ {false};
   CutParams params_;
   double tip_ {0.0};
};

ShieldDialog::Estimate ShieldDialog::estimate (const std::vector<Part> &parts, const CutParams &params)
{
   Estimate e;
   for (const Part &part : parts) {
      if (part.shape.outer.size () < 3) {
         continue;
      }
      std::vector<std::vector<CutPoint>> rings {toMm (part.shape.outer)};
      for (const Ring &h : part.shape.holes) {
         rings.push_back (toMm (h));
      }
      ++e.parts;
      if (tipRisk (rings, params.slatPitch, params.slatsAlongX).tip >= params.shieldRisk) {
         ++e.partsTip;
      }
      for (const Ring &h : part.shape.holes) {
         const Box box = Geometry::boundingBox (h);
         if (std::max (box.max_x - box.min_x, box.max_y - box.min_y) / kScale < params.shieldMinSize) {
            continue;
         }
         ++e.slugs;
         if (tipRisk ({toMm (h)}, params.slatPitch, params.slatsAlongX).tip >= params.shieldRisk) {
            ++e.slugsTip;
         }
      }
   }
   return e;
}

ShieldDialog::ShieldDialog (const CutParams &params, bool on, std::vector<Part> parts, QWidget *parent)
   : QDialog (parent), base_ (params), parts_ (std::move (parts))
{
   setWindowTitle (T ("Head shield"));
   Theme::applyTitleBar (this);

   auto *intro = new QLabel (T ("A piece cut free that does not rest steadily on the slats tips: one end drops between them and "
                                "the other comes up, where the head may pass next. The shield works out which pieces may tip, "
                                "cuts the contours round them before freeing them, holds the parts that would tip with "
                                "micro-joints and takes every travel move round the pieces that may be up."));
   intro->setWordWrap (true);
   intro->setObjectName (QStringLiteral ("hint"));

   on_ = new QCheckBox (T ("Use the head shield in this job"));
   on_->setChecked (on);
   pitch_ = mmBox (5, 500, params.slatPitch);
   pitch_->setToolTip (T ("Distance between the slats (the supports) of the cutting table"));
   direction_ = new QComboBox;
   direction_->addItem (T ("Up and down the sheet (vertical in the view)"));
   direction_->addItem (T ("Across the sheet (horizontal in the view)"));
   direction_->setCurrentIndex (params.slatsAlongX ? 1 : 0);
   clearance_ = mmBox (0, 100, params.shieldClearance);
   clearance_->setToolTip (T ("How far the head keeps from a piece that may be up when it travels"));
   range_ = mmBox (0, 500, params.shieldRange);
   range_->setSpecialValueText (T ("Do not wait"));
   range_->setToolTip (T ("Contours this close to a piece that may tip are cut before it is freed, so nothing has to be cut "
                          "next to it afterwards"));
   joints_ = new QSpinBox;
   joints_->setRange (0, 8);
   joints_->setValue (params.shieldJoints);
   joints_->setSpecialValueText (T ("None: go round them"));
   joints_->setAlignment (Qt::AlignRight);
   joints_->setToolTip (T ("Micro-joints that hold a part that would tip (opposite the entry); slugs are never held"));
   risk_ = new QSpinBox;
   risk_->setRange (5, 100);
   risk_->setSuffix (T (" %"));
   risk_->setValue (static_cast<int> (std::lround (params.shieldRisk * 100.0)));
   risk_->setAlignment (Qt::AlignRight);
   risk_->setToolTip (T ("A piece is treated as a risk if it tips in at least this share of the places the slats can be "
                         "under it (where the sheet lies on them is not known)"));
   minSize_ = mmBox (0, 200, params.shieldMinSize);
   minSize_->setToolTip (T ("Smaller pieces cannot hurt the head"));

   auto *form = new QFormLayout;
   form->setLabelAlignment (Qt::AlignRight | Qt::AlignVCenter);
   form->addRow (QString (), on_);
   form->addRow (T ("Distance between slats"), pitch_);
   form->addRow (T ("The slats run"), direction_);
   form->addRow (T ("Clearance of the head"), clearance_);
   form->addRow (T ("Cut its neighbours first, within"), range_);
   form->addRow (T ("Hold the parts that would tip with"), joints_);
   form->addRow (T ("A risk from"), risk_);
   form->addRow (T ("Ignore pieces smaller than"), minSize_);

   picture_ = new SlatPicture;
   estimate_ = new QLabel;
   estimate_->setWordWrap (true);
   estimate_->setTextFormat (Qt::RichText);
   auto *right = new QVBoxLayout;
   right->addWidget (picture_, 1);
   right->addWidget (estimate_);

   auto *columns = new QHBoxLayout;
   columns->addLayout (form);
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

   for (QDoubleSpinBox *b : {pitch_, clearance_, range_, minSize_}) {
      connect (b, QOverload<double>::of (&QDoubleSpinBox::valueChanged), this, &ShieldDialog::refresh);
   }
   for (QSpinBox *b : {joints_, risk_}) {
      connect (b, QOverload<int>::of (&QSpinBox::valueChanged), this, &ShieldDialog::refresh);
   }
   connect (direction_, QOverload<int>::of (&QComboBox::currentIndexChanged), this, &ShieldDialog::refresh);
   connect (on_, &QCheckBox::toggled, this, &ShieldDialog::refresh);
   refresh ();
   resize (860, 0);
}

CutParams ShieldDialog::params (CutParams p) const
{
   p.slatPitch = pitch_->value ();
   p.slatsAlongX = direction_->currentIndex () == 1;
   p.shieldClearance = clearance_->value ();
   p.shieldRange = range_->value ();
   p.shieldJoints = joints_->value ();
   p.shieldRisk = risk_->value () / 100.0;
   p.shieldMinSize = minSize_->value ();
   return p;
}

bool ShieldDialog::isOn () const
{
   return on_->isChecked ();
}

void ShieldDialog::refresh ()
{
   const CutParams p = params (base_);
   const Estimate e = estimate (parts_, p);
   const QString warn = Theme::colors ().warning.name ();
   QString text;
   if (e.parts == 0) {
      text = T ("Add parts to the list to see which ones may tip.");
   } else {
      text = T ("With these values <b><span style='color:%1'>%2 of %3</span></b> kinds of part may tip").arg (warn).arg (e.partsTip).arg (e.parts);
      if (e.slugs > 0) {
         text += T (", and <b><span style='color:%1'>%2 of %3</span></b> hole slugs").arg (warn).arg (e.slugsTip).arg (e.slugs);
      }
      text += QStringLiteral (". ");
      text += p.shieldJoints == 1  ? T ("The parts are held with one micro-joint; the slugs, the head goes round.")
              : p.shieldJoints > 1 ? T ("The parts are held with %1 micro-joints; the slugs, the head goes round.").arg (p.shieldJoints)
                                   : T ("The head goes round all of them.");
   }
   estimate_->setText (text);
   // The riskiest kind, on the slats.
   const Part *worst = nullptr;
   double worstTip = -1.0;
   for (const Part &part : parts_) {
      if (part.shape.outer.size () < 3) {
         continue;
      }
      std::vector<std::vector<CutPoint>> rings {toMm (part.shape.outer)};
      for (const Ring &h : part.shape.holes) {
         rings.push_back (toMm (h));
      }
      const double t = tipRisk (rings, p.slatPitch, p.slatsAlongX).tip;
      if (t > worstTip) {
         worstTip = t;
         worst = &part;
      }
   }
   picture_->show (worst, p, std::max (0.0, worstTip));
   for (QWidget *w : std::initializer_list<QWidget *> {pitch_, direction_, clearance_, range_, joints_, risk_, minSize_}) {
      w->setEnabled (on_->isChecked ());
   }
}
