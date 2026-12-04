#include "NestView.hpp"
#include "I18n.hpp"

#include "ManualLayout.hpp"
#include "Theme.hpp"

#include "nestalis/Config.hpp"
#include "nestalis/Geometry.hpp"
#include "nestalis/RotationPolicy.hpp"

#include <QContextMenuEvent>
#include <QDragEnterEvent>
#include <QGraphicsEllipseItem>
#include <QGraphicsRectItem>
#include <QGraphicsSimpleTextItem>
#include <QLocale>
#include <QGraphicsItemGroup>
#include <QGraphicsEllipseItem>
#include <QGraphicsLineItem>
#include <QGraphicsPixmapItem>
#include <QImage>
#include <QLinearGradient>
#include <random>
#include <QGraphicsLineItem>
#include <QGraphicsPathItem>
#include <QGraphicsRectItem>
#include <QGraphicsSimpleTextItem>
#include <QKeyEvent>
#include <QMimeData>
#include <QMouseEvent>
#include <QWheelEvent>

#include <cmath>

using namespace nestalis;

const char *const NestView::kPartMime = "application/x-nestalis-part-row";

namespace
{
const double kInv = 1.0 / static_cast<double> (Config::SCALE);

QString tr8 (const char *s)
{
   return I18n::text (s);
}

i64 toInternal (double mm)
{
   return static_cast<i64> (std::llround (mm * static_cast<double> (Config::SCALE)));
}
} // namespace

NestView::NestView (QWidget *parent)
   : QGraphicsView (parent)
   , scene_ (new QGraphicsScene (this))
{
   setScene (scene_);
   connect (this, &NestView::selectionChanged, this, [this] { drawDimensions (); });
   connect (this, &NestView::layoutEdited, this, [this] { drawDimensions (); });
   setRenderHint (QPainter::Antialiasing, true);
   setBackgroundBrush (Theme::colors ().canvas);
   setDragMode (QGraphicsView::ScrollHandDrag);
   setTransformationAnchor (QGraphicsView::AnchorUnderMouse);
   setResizeAnchor (QGraphicsView::AnchorViewCenter);
   setFrameShape (QFrame::NoFrame);
   setMouseTracking (true);
   setAcceptDrops (true);
   setFocusPolicy (Qt::StrongFocus);
   setHorizontalScrollBarPolicy (Qt::ScrollBarAlwaysOff);
   setVerticalScrollBarPolicy (Qt::ScrollBarAlwaysOff);

   connect (Theme::notifier (), &Theme::Notifier::changed, this, [this] {
      setBackgroundBrush (Theme::colors ().canvas);
      render ();
      updateSceneRect ();
   });
}

QColor NestView::partColor (int partIndex)
{
   // Golden-angle hue steps: neighbouring indices get clearly different colours.
   const int hue = static_cast<int> (std::fmod (partIndex * 137.508 + 205.0, 360.0));
   return Theme::isDark () ? QColor::fromHsv (hue, 135, 235) : QColor::fromHsv (hue, 120, 242);
}

QPainterPath NestView::toPath (const Polygon &polygon)
{
   QPainterPath path;
   path.setFillRule (Qt::OddEvenFill);
   auto addRing = [&] (const Ring &ring) {
      if (ring.size () < 3) {
         return;
      }
      path.moveTo (ring[0].x * kInv, ring[0].y * kInv);
      for (size_t i = 1; i < ring.size (); ++i) {
         path.lineTo (ring[i].x * kInv, ring[i].y * kInv);
      }
      path.closeSubpath ();
   };
   addRing (polygon.outer);
   for (const auto &hole : polygon.holes) {
      addRing (hole);
   }
   return path;
}

// ------------------------------------------------------------------------------------ drawing

void NestView::fitSheetLabel (const SheetLabel &l)
{
   // On a narrow sheet (or zoomed out) the label loses its last parts ("· 25 pzs", then "· 82 %")
   // rather than running into the next sheet's. It is in pixels: it depends on the zoom.
   const double room = l.widthMm * transform ().m11 ();
   const QFontMetricsF fm (l.item->font ());
   QStringList parts = l.title.split (QStringLiteral ("  ·  "));
   while (parts.size () > 1 && fm.horizontalAdvance (parts.join (QStringLiteral ("  ·  "))) > room) {
      parts.removeLast ();
   }
   QString shown = parts.join (QStringLiteral ("  ·  "));
   if (fm.horizontalAdvance (shown) > room && room > 24) {
      shown = fm.elidedText (shown, Qt::ElideRight, room);
   }
   if (l.item->text () != shown) {
      l.item->setText (shown);
   }
}

void NestView::fitSheetLabels ()
{
   for (const SheetLabel &l : sheetLabels_) {
      fitSheetLabel (l);
   }
}

void NestView::addSheet (const Bin &bin, double marginMm, const QPointF &origin, const QString &title)
{
   const Theme::Palette &c = Theme::colors ();
   const nestalis::Box box = Geometry::boundingBox (bin.boundary.outer);
   const QRectF bounds (box.min_x * kInv, box.min_y * kInv, (box.max_x - box.min_x) * kInv, (box.max_y - box.min_y) * kInv);

   QPen border (c.sheetBorder);
   border.setCosmetic (true);
   border.setWidthF (1.2);
   auto *sheet = scene_->addPath (toPath (bin.boundary), border, QBrush (c.sheet));
   sheet->setPos (origin);
   sheet->setZValue (0);

   // Zones to keep free (holes of a rectangular sheet): hatched, with their outline.
   if (bin.boundary.outer.size () <= 5) {
      for (const Ring &h : bin.boundary.holes) {
         nestalis::Polygon z;
         z.outer = h;
         QPen edge (c.warning);
         edge.setCosmetic (true);
         edge.setWidthF (1.0);
         QColor hatch = c.warning;
         hatch.setAlpha (150);
         QBrush brush (hatch, Qt::BDiagPattern);
         brush.setTransform (QTransform::fromScale (0.5, 0.5));
         auto *zone = scene_->addPath (toPath (z), edge, brush);
         zone->setPos (origin);
         zone->setZValue (1);
         zone->setToolTip (I18n::text ("Zone kept free: no part goes here"));
      }
   }
   const bool rectangular = bin.boundary.outer.size () <= 5; // the zones are holes of a rectangular sheet
   if (marginMm > 0.0 && bounds.width () > 2 * marginMm && bounds.height () > 2 * marginMm && rectangular) {
      QPen dashed (c.borderStrong);
      dashed.setCosmetic (true);
      dashed.setStyle (Qt::DashLine);
      auto *inner = scene_->addRect (bounds.adjusted (marginMm, marginMm, -marginMm, -marginMm), dashed, Qt::NoBrush);
      inner->setPos (origin);
      inner->setZValue (1);
   }

   auto *label = scene_->addSimpleText (title);
   label->setToolTip (title);
   sheetLabels_.push_back (SheetLabel {label, title, bounds.width ()});
   label->setBrush (c.muted);
   label->setFlag (QGraphicsItem::ItemIgnoresTransformations, true);
   // The label keeps its pixel size, so it is lifted above the sheet in pixels, not in mm.
   label->setPos (origin + bounds.topLeft ());
   label->setTransform (QTransform::fromTranslate (0.0, -label->boundingRect ().height () - 6.0));
   label->setZValue (3);
   fitSheetLabel (sheetLabels_.back ());
}

void NestView::render ()
{
   clearGhost ();
   // scene_->clear () deletes them all.
   overlay_.clear ();
   simDone_.clear ();
   simSegment_ = nullptr;
   simHead_ = nullptr;
   simGlow_ = nullptr;
   simSheet_ = -1;
   simCut_.clear ();
   machineStatic_.clear ();
   gantry_ = nullptr;
   carriage_ = nullptr;
   sparksItem_ = nullptr;
   embersItem_ = nullptr;
   machineSheet_ = -1;
   framedSheet_ = -1;
   sparks_.clear ();
   tool_ = nullptr;
   heatItem_ = nullptr;
   heatSheet_ = -1;
   liveItem_ = nullptr;
   dimItems_.clear ();
   measureItems_.clear ();
   remnantItems_.clear ();
   cutItems_.clear ();
   labelSpots_.clear (); // the part indices may mean other parts now
   scene_->clear ();
   sheetLabels_.clear ();
   items_.clear ();
   conflicts_.clear ();
   if (!layout_) {
      return;
   }
   const ManualLayout &L = *layout_;
   const nestalis::Box box = L.sheetBox ();
   sheetWidth_ = (box.max_x - box.min_x) * kInv;
   sheetHeight_ = (box.max_y - box.min_y) * kInv;
   sheetPitch_ = sheetWidth_ * 1.06;
   sheetPitchY_ = sheetHeight_ * 1.16; // room for the title above each sheet
   columns_ = bestColumns ();
   conflicts_ = L.conflicts ();

   const int sheets = L.sheetCount ();
   Polygon whole; // the whole sheet, zones kept free included
   whole.outer = L.bin ().boundary.outer;
   const long double sheetArea = Geometry::area (whole);
   std::vector<long double> used (static_cast<size_t> (sheets), 0.0L);
   std::vector<int> count (static_cast<size_t> (sheets), 0);
   for (const auto &item : L.items ()) {
      if (item.binIndex >= 0 && item.binIndex < sheets) {
         used[static_cast<size_t> (item.binIndex)] += Geometry::area (L.parts ()[static_cast<size_t> (item.partIndex)].shape);
         ++count[static_cast<size_t> (item.binIndex)];
      }
   }
   for (int s = 0; s < sheets; ++s) {
      // Overlapping parts (collision off) can add up to more than the sheet; never show more than 100 %.
      const double pct = sheetArea > 0 ? std::min (100.0, static_cast<double> (100.0L * used[static_cast<size_t> (s)] / sheetArea)) : 0.0;
      addSheet (L.bin (), L.margin () * kInv, sheetOrigin (s),
                count[static_cast<size_t> (s)] == 0
                    ? tr8 ("Sheet %1").arg (s + 1)
                    : tr8 ("Sheet %1  ·  %2 %  ·  %3 pcs").arg (s + 1).arg (QLocale ().toString (pct, 'f', 0)).arg (count[static_cast<size_t> (s)]));
   }

   for (int i = 0; i < static_cast<int> (L.items ().size ()); ++i) {
      const SolutionItem &it = L.items ()[static_cast<size_t> (i)];
      auto *shape = scene_->addPath (toPath (L.shape (it.partIndex, it.rotationDeg)));
      shape->setPos (scenePos (it.binIndex, Point {it.tx, it.ty}));
      shape->setData (0, i);
      if (editable_) {
         shape->setCursor (Qt::SizeAllCursor);
      }
      items_.push_back (shape);
      styleItem (i);
   }
   if (selected_ >= static_cast<int> (items_.size ())) {
      selected_ = -1;
   }
   drawCutOverlay ();
   drawRemnants ();
   drawMeasure ();
   drawDimensions ();
   drawLiveHead ();
   drawCutSheets ();
   updateSceneRect ();
}

// --------------------------------------------------------------------------------- sheets cut

void NestView::setCutSheets (std::vector<bool> cut)
{
   if (cut == cutSheets_) {
      return;
   }
   cutSheets_ = std::move (cut);
   drawCutSheets ();
}

void NestView::drawCutSheets ()
{
   for (QGraphicsItem *item : cutItems_) {
      scene_->removeItem (item);
      delete item;
   }
   cutItems_.clear ();
   if (!layout_) {
      return;
   }
   const Theme::Palette &c = Theme::colors ();
   for (int s = 0; s < layout_->sheetCount () && s < static_cast<int> (cutSheets_.size ()); ++s) {
      if (!cutSheets_[static_cast<size_t> (s)]) {
         continue;
      }
      const QRectF r = sheetRect (s);
      // A veil over the sheet, and a stamp across it: done.
      QColor veil = c.canvas;
      veil.setAlpha (150);
      auto *cover = scene_->addRect (r, Qt::NoPen, veil);
      cover->setZValue (900);
      cover->setAcceptedMouseButtons (Qt::NoButton);
      cutItems_.push_back (cover);
      QColor ink = c.success;
      auto *stamp = scene_->addSimpleText (tr8 ("✓ CUT"));
      QFont f = font ();
      f.setBold (true);
      f.setPointSizeF (10.0);
      stamp->setFont (f);
      stamp->setBrush (ink);
      const QRectF tb = stamp->boundingRect ();
      const double scale = std::min (r.width () * 0.5 / std::max (1.0, tb.width ()), r.height () * 0.3 / std::max (1.0, tb.height ()));
      stamp->setScale (scale);
      stamp->setTransformOriginPoint (0, 0);
      stamp->setPos (r.center () - QPointF (tb.width () * scale / 2.0, tb.height () * scale / 2.0));
      stamp->setZValue (901);
      stamp->setAcceptedMouseButtons (Qt::NoButton);
      cutItems_.push_back (stamp);
      auto *frame = scene_->addRect (r.adjusted (2, 2, -2, -2), QPen (ink, 0.0), Qt::NoBrush);
      QPen pen (ink, 3.0);
      pen.setCosmetic (true);
      frame->setPen (pen);
      frame->setZValue (901);
      frame->setAcceptedMouseButtons (Qt::NoButton);
      cutItems_.push_back (frame);
   }
}

void NestView::contextMenuEvent (QContextMenuEvent *event)
{
   if (!layout_ || layout_->sheetCount () == 0) {
      QGraphicsView::contextMenuEvent (event);
      return;
   }
   const QPointF at = mapToScene (event->pos ());
   const int sheet = sheetAt (at);
   if (sheet >= 0 && sheetRect (sheet).adjusted (-20, -60, 20, 20).contains (at)) {
      emit sheetMenuRequested (sheet, event->globalPos ());
      event->accept ();
      return;
   }
   QGraphicsView::contextMenuEvent (event);
}

namespace
{
/// How each kind of machine looks while it cuts.
struct Effect {
   QColor hot, ember, glow;
   double rate; ///< particles per second while cutting
   double pierceRate; ///< ... while piercing
   double speedMin, speedMax; ///< pixels per second
   double lifeMin, lifeMax; ///< seconds
   double streak; ///< length of the trail, in seconds of travel
   double glowSize; ///< diameter in pixels (0: none)
   int tool; ///< 0 none, 1 router bit, 2 knife blade
};

const Effect &effectFor (int kind)
{
   static const Effect effects[] = {
      // fibre laser: thin, bright, fast sparks
      {QColor (255, 214, 120), QColor (255, 110, 40, 200), QColor (255, 196, 90), 320, 900, 80, 360, 0.12, 0.50, 0.05, 22, 0},
      // CO2 laser: fewer, slower, redder; a glow on wood and acrylic
      {QColor (255, 160, 95), QColor (220, 70, 40, 200), QColor (255, 100, 70), 200, 500, 50, 220, 0.22, 0.65, 0.05, 24, 0},
      // plasma: a blue-white arc and a lot of long sparks
      {QColor (255, 244, 210), QColor (255, 130, 50, 210), QColor (160, 200, 255), 650, 1500, 120, 520, 0.15, 0.60, 0.06, 34, 0},
      // oxy-fuel: an orange flame, slow heavy sparks, long pre-heat
      {QColor (255, 205, 95), QColor (230, 80, 20, 210), QColor (255, 140, 40), 450, 200, 60, 280, 0.30, 0.90, 0.06, 30, 0},
      // waterjet: a mist of water, no sparks
      {QColor (225, 242, 255, 230), QColor (130, 185, 255, 150), QColor (110, 190, 255), 520, 900, 30, 150, 0.15, 0.45, 0.02, 20, 0},
      // router: wood chips and a spinning bit
      {QColor (205, 155, 95), QColor (150, 105, 60, 210), QColor (0, 0, 0, 0), 260, 120, 60, 240, 0.30, 0.80, 0.015, 0, 1},
      // drag knife: nothing flies; a small blade
      {QColor (0, 0, 0, 0), QColor (0, 0, 0, 0), QColor (0, 0, 0, 0), 0, 0, 0, 0, 0.1, 0.1, 0.0, 0, 2},
   };
   return effects[std::clamp (kind, 0, 6)];
}
} // namespace

// ------------------------------------------------------------------------------- cutting path

void NestView::setCutPlan (std::vector<CutSheetPlan> plans, std::vector<std::vector<int>> itemsOf)
{
   plans_ = std::move (plans);
   planItems_ = std::move (itemsOf);
   planStart_.clear ();
   contourEnd_.clear ();
   double t = 0.0;
   for (const CutSheetPlan &plan : plans_) {
      planStart_.push_back (t);
      t += plan.seconds;
      std::vector<double> end (plan.contours.size (), 0.0);
      for (const CutStep &step : plan.steps) {
         if (step.contour >= 0) {
            end[static_cast<size_t> (step.contour)] = step.t1;
         }
      }
      contourEnd_.push_back (std::move (end));
   }
   drawCutOverlay ();
}

void NestView::setCutPathVisible (bool on)
{
   showCuts_ = on;
   drawCutOverlay ();
}

double NestView::cutSeconds () const
{
   return plans_.empty () ? 0.0 : planStart_.back () + plans_.back ().seconds;
}

bool NestView::planMatches () const
{
   if (!layout_ || static_cast<int> (plans_.size ()) != layout_->sheetCount () || planItems_.size () != plans_.size ()) {
      return false;
   }
   const int n = static_cast<int> (items_.size ());
   for (const auto &sheet : planItems_) {
      for (int item : sheet) {
         if (item < 0 || item >= n) {
            return false;
         }
      }
   }
   return true;
}

void NestView::drawCutOverlay ()
{
   for (QGraphicsItem *item : overlay_) {
      delete item;
   }
   overlay_.clear ();
   if (!planMatches ()) {
      clearSimulation ();
      return;
   }
   const Theme::Palette &c = Theme::colors ();
   if (showCuts_ && !simulating ()) {
      QPen cutPen (Theme::isDark () ? QColor (255, 255, 255, 210) : QColor (20, 24, 32, 210));
      cutPen.setCosmetic (true);
      cutPen.setWidthF (1.1);
      QPen travelPen (c.warning);
      travelPen.setCosmetic (true);
      travelPen.setWidthF (1.1);
      travelPen.setStyle (Qt::DashLine);
      for (size_t s = 0; s < plans_.size (); ++s) {
         const QPointF origin = sheetOrigin (static_cast<int> (s));
         QPainterPath cuts, travel, pierces;
         QPainterPath joints;
         for (const CutContour &contour : plans_[s].contours) {
            if (contour.path.empty ()) {
               continue;
            }
            cuts.moveTo (contour.path[0].x, contour.path[0].y);
            for (size_t k = 1; k < contour.path.size (); ++k) {
               const char state = k >= contour.cutting.size () ? 1 : contour.cutting[k];
               if (state == 1) {
                  cuts.lineTo (contour.path[k].x, contour.path[k].y);
               } else if (state == 2) {
                  cuts.moveTo (contour.path[k].x, contour.path[k].y); // common line: cut with the neighbour
               } else {
                  // A micro-joint: left uncut, marked with a small square.
                  const QPointF mid ((contour.path[k - 1].x + contour.path[k].x) / 2, (contour.path[k - 1].y + contour.path[k].y) / 2);
                  joints.addRect (QRectF (mid - QPointF (1.4, 1.4), QSizeF (2.8, 2.8)));
                  cuts.moveTo (contour.path[k].x, contour.path[k].y);
               }
            }
         }
         // Head shield: the pieces that may tip once cut, the head keeps round them.
         if (!plans_[s].hazards.empty ()) {
            QPainterPath hazards;
            for (const auto &h : plans_[s].hazards) {
               QPolygonF poly;
               for (const CutPoint &p : h) {
                  poly << QPointF (p.x, p.y);
               }
               hazards.addPolygon (poly);
               hazards.closeSubpath ();
            }
            QColor fill = c.warning;
            fill.setAlpha (38);
            QPen hazardPen (c.warning, 1.0, Qt::DotLine);
            hazardPen.setCosmetic (true);
            auto *hazardItem = scene_->addPath (hazards, hazardPen, fill);
            hazardItem->setPos (origin);
            hazardItem->setZValue (8);
            hazardItem->setAcceptedMouseButtons (Qt::NoButton);
            hazardItem->setToolTip (I18n::text ("Head shield: pieces that may tip once cut; the head goes round them"));
            overlay_.push_back (hazardItem);
         }
         QPainterPath marks;
         for (const auto &stroke : plans_[s].marks) {
            for (size_t k = 0; k < stroke.size (); ++k) {
               k == 0 ? marks.moveTo (stroke[k].x, stroke[k].y) : marks.lineTo (stroke[k].x, stroke[k].y);
            }
         }
         if (!marks.isEmpty ()) {
            QPen markPen (QColor (56, 189, 248), 1.2);
            markPen.setCosmetic (true);
            auto *markItem = scene_->addPath (marks, markPen);
            markItem->setPos (origin);
            markItem->setZValue (9);
            markItem->setAcceptedMouseButtons (Qt::NoButton);
            overlay_.push_back (markItem);
         }
         for (const CutStep &step : plans_[s].steps) {
            if (step.kind == CutStep::Rapid) {
               travel.moveTo (step.from.x, step.from.y);
               travel.lineTo (step.to.x, step.to.y);
            } else if (step.kind == CutStep::Pierce) {
               pierces.addEllipse (QPointF (step.from.x, step.from.y), 1.1, 1.1);
            }
         }
         auto *cutItem = scene_->addPath (cuts, cutPen);
         auto *travelItem = scene_->addPath (travel, travelPen);
         auto *pierceItem = scene_->addPath (pierces, Qt::NoPen, c.warning);
         auto *jointItem = scene_->addPath (joints, QPen (c.success, 0), Qt::NoBrush);
         jointItem->setPos (origin);
         jointItem->setZValue (9);
         jointItem->setAcceptedMouseButtons (Qt::NoButton);
         overlay_.push_back (jointItem);
         int z = 6;
         for (QGraphicsPathItem *item : {cutItem, travelItem, pierceItem}) {
            item->setPos (origin);
            item->setZValue (z++);
            item->setAcceptedMouseButtons (Qt::NoButton);
            overlay_.push_back (item);
         }
      }
   }
   if (simulating ()) {
      const double t = simTime_;
      clearSimulation ();
      simTime_ = t;
      setSimulationTime (t);
   }
}

void NestView::clearSimulation ()
{
   for (QGraphicsPathItem *item : simDone_) {
      delete item;
   }
   simDone_.clear ();
   delete simSegment_;
   delete simHead_;
   delete simGlow_;
   for (QGraphicsItem *item : machineStatic_) {
      delete item;
   }
   machineStatic_.clear ();
   delete gantry_;
   delete carriage_;
   delete sparksItem_;
   delete embersItem_;
   delete tool_;
   tool_ = nullptr;
   delete heatItem_;
   heatItem_ = nullptr;
   heatSheet_ = -1;
   gantry_ = nullptr;
   carriage_ = nullptr;
   sparksItem_ = nullptr;
   embersItem_ = nullptr;
   machineSheet_ = -1;
   framedSheet_ = -1;
   sparks_.clear ();
   simHeadKind_ = -1;
   simSegment_ = nullptr;
   simHead_ = nullptr;
   simGlow_ = nullptr;
   simSheet_ = -1;
   simStep_ = 0;
   simPath_ = QPainterPath ();
   for (size_t i = 0; i < items_.size (); ++i) {
      items_[i]->setOpacity (1.0);
   }
   simCut_.clear ();
   simTime_ = -1.0;
}

void NestView::setSimulationTime (double seconds)
{
   if (seconds < 0.0 || !planMatches () || plans_.empty ()) {
      const bool was = simulating () || !simDone_.empty ();
      clearSimulation ();
      if (was) {
         drawCutOverlay (); // the static path, if it is shown
      }
      return;
   }
   const bool starting = simDone_.empty ();
   simTime_ = std::min (seconds, cutSeconds ());
   const Theme::Palette &c = Theme::colors ();
   if (starting) {
      for (QGraphicsItem *item : overlay_) {
         delete item; // the full path would hide the progress
      }
      overlay_.clear ();
      QPen donePen (c.accent);
      donePen.setCosmetic (true);
      donePen.setWidthF (2.2);
      donePen.setJoinStyle (Qt::RoundJoin);
      for (size_t s = 0; s < plans_.size (); ++s) {
         auto *item = scene_->addPath (QPainterPath (), donePen);
         item->setPos (sheetOrigin (static_cast<int> (s)));
         item->setZValue (8);
         item->setAcceptedMouseButtons (Qt::NoButton);
         simDone_.push_back (item);
      }
      simSegment_ = scene_->addLine (QLineF ());
      simSegment_->setZValue (9);
      // The head keeps its size on screen whatever the zoom.
      simGlow_ = scene_->addEllipse (QRectF (-11, -11, 22, 22), Qt::NoPen, QColor (c.warning.red (), c.warning.green (), c.warning.blue (), 90));
      simHead_ = scene_->addEllipse (QRectF (-5, -5, 10, 10), QPen (Qt::white, 1.5), c.warning);
      for (QGraphicsEllipseItem *e : {simGlow_, simHead_}) {
         e->setFlag (QGraphicsItem::ItemIgnoresTransformations, true);
         e->setZValue (10);
         e->setAcceptedMouseButtons (Qt::NoButton);
      }
      simCut_.assign (items_.size (), 0);
      for (QGraphicsPathItem *item : items_) {
         item->setOpacity (0.28);
      }
      QPen hot (QColor (255, 214, 120));
      hot.setCosmetic (true);
      hot.setWidthF (1.9);
      hot.setCapStyle (Qt::RoundCap);
      QPen ember (QColor (255, 110, 40, 200));
      ember.setCosmetic (true);
      ember.setWidthF (1.2);
      ember.setCapStyle (Qt::RoundCap);
      sparksItem_ = scene_->addPath (QPainterPath (), hot);
      embersItem_ = scene_->addPath (QPainterPath (), ember);
      sparksItem_->setZValue (25);
      embersItem_->setZValue (24);
      simGlow_->setZValue (22);
      simHead_->setZValue (23);
      const Effect &fx = effectFor (kind_);
      QColor glow = fx.glow;
      glow.setAlpha (110);
      simGlow_->setBrush (glow);
      simGlow_->setRect (QRectF (-fx.glowSize / 2, -fx.glowSize / 2, fx.glowSize, fx.glowSize));
      QPen hotPen = sparksItem_->pen ();
      hotPen.setColor (fx.hot);
      sparksItem_->setPen (hotPen);
      QPen emberPen = embersItem_->pen ();
      emberPen.setColor (fx.ember);
      embersItem_->setPen (emberPen);
      if (fx.tool != 0) {
         // Router bit (two flutes) or knife blade, a fixed size on screen.
         QPainterPath shape;
         if (fx.tool == 1) {
            shape.addEllipse (QPointF (0, 0), 9, 9);
            shape.moveTo (-9, 0);
            shape.cubicTo (-3, -6, 3, 6, 9, 0);
            shape.moveTo (0, -9);
            shape.cubicTo (6, -3, -6, 3, 0, 9);
         } else {
            shape.moveTo (-10, 0);
            shape.lineTo (8, -2.5);
            shape.lineTo (11, 0);
            shape.lineTo (8, 2.5);
            shape.closeSubpath ();
         }
         tool_ = scene_->addPath (shape, QPen (fx.tool == 1 ? QColor (230, 230, 235) : QColor (40, 44, 52), 1.6),
                                  fx.tool == 1 ? QBrush (QColor (120, 126, 138, 200)) : QBrush (QColor (225, 228, 235)));
         tool_->setFlag (QGraphicsItem::ItemIgnoresTransformations, true);
         tool_->setZValue (24);
         tool_->setAcceptedMouseButtons (Qt::NoButton);
      }
   }

   // Sheet being cut, and the time within it.
   int sheet = static_cast<int> (plans_.size ()) - 1;
   for (size_t s = 0; s + 1 < planStart_.size (); ++s) {
      if (simTime_ < planStart_[s + 1]) {
         sheet = static_cast<int> (s);
         break;
      }
   }
   const double local = simTime_ - planStart_[static_cast<size_t> (sheet)];
   const CutSheetPlan &plan = plans_[static_cast<size_t> (sheet)];
   updateHeat (sheet, local);

   // Whole path for the sheets before, nothing for the ones after.
   auto fullPath = [&] (size_t s) {
      QPainterPath path;
      for (const auto &stroke : plans_[s].marks) {
         for (size_t k = 0; k < stroke.size (); ++k) {
            k == 0 ? path.moveTo (stroke[k].x, stroke[k].y) : path.lineTo (stroke[k].x, stroke[k].y);
         }
      }
      for (const CutContour &contour : plans_[s].contours) {
         if (contour.path.empty ()) {
            continue;
         }
         path.moveTo (contour.path[0].x, contour.path[0].y);
         for (size_t k = 1; k < contour.path.size (); ++k) {
            if (k >= contour.cutting.size () || contour.cutting[k] == 1) {
               path.lineTo (contour.path[k].x, contour.path[k].y);
            } else {
               path.moveTo (contour.path[k].x, contour.path[k].y);
            }
         }
      }
      return path;
   };
   const bool rewind = sheet != simSheet_ || (simStep_ > 0 && simStep_ <= plan.steps.size () && local < plan.steps[simStep_ - 1].t1);
   if (rewind) {
      for (size_t s = 0; s < plans_.size (); ++s) {
         if (static_cast<int> (s) != sheet) {
            simDone_[s]->setPath (static_cast<int> (s) < sheet ? fullPath (s) : QPainterPath ());
         }
      }
      simSheet_ = sheet;
      simStep_ = 0;
      simPath_ = QPainterPath ();
   }
   // Add the steps finished since the last frame.
   bool grew = rewind;
   while (simStep_ < plan.steps.size () && plan.steps[simStep_].t1 <= local) {
      const CutStep &step = plan.steps[simStep_];
      if (step.kind == CutStep::Cut || step.kind == CutStep::Mark) {
         if (simPath_.elementCount () == 0 || simPath_.currentPosition () != QPointF (step.from.x, step.from.y)) {
            simPath_.moveTo (step.from.x, step.from.y);
         }
         simPath_.lineTo (step.to.x, step.to.y);
         grew = true;
      }
      ++simStep_;
   }
   if (grew) {
      simDone_[static_cast<size_t> (sheet)]->setPath (simPath_);
   }

   // The head, on the step under way.
   const QPointF origin = sheetOrigin (sheet);
   QPointF head = origin;
   bool on = false;
   if (simStep_ < plan.steps.size ()) {
      const CutStep &step = plan.steps[simStep_];
      const double f = step.t1 > step.t0 ? std::clamp ((local - step.t0) / (step.t1 - step.t0), 0.0, 1.0) : 1.0;
      const QPointF a (step.from.x, step.from.y), b (step.to.x, step.to.y);
      head = origin + a + (b - a) * f;
      on = step.kind == CutStep::Cut || step.kind == CutStep::Pierce || step.kind == CutStep::Mark;
      QPen pen (on || step.kind == CutStep::Bridge ? c.accent : c.warning);
      pen.setCosmetic (true);
      pen.setWidthF (on ? 2.2 : 1.2);
      if (!on) {
         pen.setStyle (step.kind == CutStep::Bridge ? Qt::DotLine : Qt::DashLine);
      }
      simSegment_->setPen (pen);
      simSegment_->setLine (QLineF (origin + a, head));
   } else {
      simSegment_->setLine (QLineF ());
      if (!plan.steps.empty ()) {
         head = origin + QPointF (plan.steps.back ().to.x, plan.steps.back ().to.y);
      }
   }
   simHead_->setPos (head);
   simGlow_->setPos (head);
   simGlow_->setVisible (on);
   simHead_->setBrush (on ? c.warning : c.muted);
   simHeadPos_ = head;
   simHeadKind_ = simStep_ < plan.steps.size () ? static_cast<int> (plan.steps[simStep_].kind) : -1;
   if (effectFor (kind_).glowSize <= 0.0) {
      simGlow_->setVisible (false);
   }
   if (tool_) {
      tool_->setPos (head);
      if (effectFor (kind_).tool == 2 && head != lastHead_) {
         // The knife points the way it moves.
         const QPointF d = head - lastHead_;
         toolAngle_ = std::atan2 (d.y (), d.x ()) * 180.0 / 3.14159265358979323846;
      }
      tool_->setRotation (toolAngle_);
   }
   lastHead_ = head;
   if (showMachine_) {
      placeMachine ();
   }
   frameCamera (false);

   // Parts whose outline is finished are cut out: full colour.
   for (size_t s = 0; s < plans_.size (); ++s) {
      const auto &contours = plans_[s].contours;
      for (size_t k = 0; k < contours.size (); ++k) {
         if (contours[k].hole >= 0 || contours[k].item < 0) {
            continue; // holes, and separating cuts that free no part
         }
         const int item = planItems_[s][static_cast<size_t> (contours[k].item)];
         const bool cut = static_cast<int> (s) < sheet || (static_cast<int> (s) == sheet && contourEnd_[s][k] <= local);
         if (simCut_[static_cast<size_t> (item)] != static_cast<char> (cut)) {
            simCut_[static_cast<size_t> (item)] = cut;
            items_[static_cast<size_t> (item)]->setOpacity (cut ? 1.0 : 0.28);
         }
      }
   }
}

void NestView::styleItem (int index)
{
   if (index < 0 || index >= static_cast<int> (items_.size ()) || !layout_) {
      return;
   }
   const Theme::Palette &c = Theme::colors ();
   QGraphicsPathItem *shape = items_[static_cast<size_t> (index)];
   const SolutionItem &it = layout_->items ()[static_cast<size_t> (index)];
   const bool conflict = index < static_cast<int> (conflicts_.size ()) && conflicts_[static_cast<size_t> (index)];
   const bool selected = index == selected_;

   QColor fill = partColor (it.partIndex);
   QPen pen (fill.darker (Theme::isDark () ? 260 : 175));
   pen.setWidthF (1.0);
   if (conflict) {
      pen = QPen (c.danger, 2.2);
   }
   if (selected) {
      pen = QPen (c.accent, 2.6);
   }
   pen.setCosmetic (true);
   pen.setJoinStyle (Qt::RoundJoin);
   shape->setPen (pen);
   shape->setBrush (fill);
   shape->setZValue (selected ? 4 : 2);
   shape->setToolTip (tooltipFor (index));

   // Overlapping or out of the sheet: red hatching on top, so it shows whatever the part colour.
   for (QGraphicsItem *child : shape->childItems ()) {
      delete child;
   }
   if (showLabels_) {
      // Name of the part, at the point of the part furthest from its edges.
      const auto key = std::make_pair (it.partIndex, std::lround (it.rotationDeg * 1000.0));
      auto found = labelSpots_.find (key);
      if (found == labelSpots_.end ()) {
         found = labelSpots_.emplace (key, PartLabel::spot (layout_->shape (it.partIndex, it.rotationDeg))).first;
      }
      const LabelSpot &spot = found->second;
      QString text = QString::fromStdString (layout_->parts ()[static_cast<size_t> (it.partIndex)].id);
      double height = PartLabel::fitHeight (spot, text);
      if (height <= 0.0) {
         text = QString::number (it.partIndex + 1);
         height = PartLabel::fitHeight (spot, text, 1.5);
      }
      if (height > 0.0) {
         auto *label = new QGraphicsSimpleTextItem (text, shape);
         QFont f = font ();
         f.setPointSizeF (24.0);
         f.setWeight (QFont::DemiBold);
         label->setFont (f);
         const double luma = 0.299 * fill.redF () + 0.587 * fill.greenF () + 0.114 * fill.blueF ();
         label->setBrush (luma > 0.55 ? QColor (20, 24, 32, 220) : QColor (255, 255, 255, 230));
         const QRectF br = label->boundingRect ();
         const double k = height / std::max (1.0, br.height ());
         label->setScale (k);
         label->setPos (spot.center - QPointF (br.width () * k / 2.0, br.height () * k / 2.0));
         label->setAcceptedMouseButtons (Qt::NoButton);
      }
   }
   // Bend and marking lines (Part::marks): dashed, over the part.
   const std::vector<Ring> marks = layout_->marks (it.partIndex, it.rotationDeg);
   if (!marks.empty ()) {
      QPainterPath lines;
      for (const Ring &m : marks) {
         for (size_t k = 0; k < m.size (); ++k) {
            const QPointF p (m[k].x * kInv, m[k].y * kInv);
            k == 0 ? lines.moveTo (p) : lines.lineTo (p);
         }
      }
      const double luma = 0.299 * fill.redF () + 0.587 * fill.greenF () + 0.114 * fill.blueF ();
      QPen dash (luma > 0.55 ? QColor (20, 24, 32, 200) : QColor (255, 255, 255, 210), 1.2, Qt::DashLine);
      dash.setCosmetic (true);
      auto *bend = new QGraphicsPathItem (lines, shape);
      bend->setPen (dash);
      bend->setAcceptedMouseButtons (Qt::NoButton);
   }
   if (conflict) {
      auto *hatch = new QGraphicsPathItem (shape->path (), shape);
      QBrush brush (c.danger, Qt::BDiagPattern);
      brush.setTransform (QTransform::fromScale (1.0 / 1.6, 1.0 / 1.6));
      hatch->setBrush (brush);
      hatch->setPen (Qt::NoPen);
      hatch->setAcceptedMouseButtons (Qt::NoButton);
      hatch->setFlag (QGraphicsItem::ItemStacksBehindParent, false);
   }
}

QString NestView::tooltipFor (int index) const
{
   const SolutionItem &it = layout_->items ()[static_cast<size_t> (index)];
   const nestalis::Box b = layout_->bounds (it.partIndex, it.rotationDeg);
   QString text = tr8 ("%1\nSheet %2 · turned %3°\nPosition: X %4  Y %5 mm\nSize: %6 × %7 mm")
                     .arg (QString::fromStdString (layout_->parts ()[static_cast<size_t> (it.partIndex)].id))
                     .arg (it.binIndex + 1)
                     .arg (QLocale ().toString (it.rotationDeg, 'f', 0))
                     .arg (QLocale ().toString ((b.min_x + it.tx) * kInv, 'f', 1))
                     .arg (QLocale ().toString ((b.min_y + it.ty) * kInv, 'f', 1))
                     .arg (QLocale ().toString ((b.max_x - b.min_x) * kInv, 'f', 1))
                     .arg (QLocale ().toString ((b.max_y - b.min_y) * kInv, 'f', 1));
   if (index < static_cast<int> (conflicts_.size ()) && conflicts_[static_cast<size_t> (index)]) {
      text += tr8 ("\n⚠ It overlaps another part or goes out of the sheet");
   }
   return text;
}

void NestView::updateSceneRect ()
{
   const QRectF rect = scene_->itemsBoundingRect ();
   if (rect.isEmpty ()) {
      return;
   }
   setSceneRect (rect.adjusted (-rect.width (), -rect.height (), rect.width (), rect.height ()));
}

void NestView::fitAll ()
{
   const QRectF rect = scene_->itemsBoundingRect ();
   if (rect.isEmpty ()) {
      return;
   }
   const double pad = 0.04 * std::max (rect.width (), rect.height ());
   const QRectF padded = rect.adjusted (-pad, -pad * 1.6, pad, pad);
   updateSceneRect ();
   fitInView (padded, Qt::KeepAspectRatio);
   userZoomed_ = false;
   fitSheetLabels ();
}

// ------------------------------------------------------------------------------------ manual mode

void NestView::setLayout (ManualLayout *layout)
{
   layout_ = layout;
   selected_ = -1;
   dragItem_ = -1;
   render ();
   userZoomed_ = false;
   fitAll ();
   emit selectionChanged (-1);
}

void NestView::setEditable (bool on)
{
   editable_ = on;
   dragItem_ = -1;
   const bool hadSelection = selected_ >= 0;
   selected_ = -1;
   render ();
   if (hadSelection) {
      emit selectionChanged (-1);
   }
}

void NestView::refresh (bool fit)
{
   render ();
   if (fit) {
      userZoomed_ = false;
      fitAll ();
   } else {
      updateSceneRect ();
   }
}

int NestView::conflictCount () const
{
   return static_cast<int> (std::count (conflicts_.begin (), conflicts_.end (), 1));
}

int NestView::bestColumns () const
{
   const int n = layout_ ? std::max (1, layout_->sheetCount ()) : 1;
   const double vw = std::max (1, viewport ()->width ()), vh = std::max (1, viewport ()->height ());
   if (sheetWidth_ <= 0.0 || sheetHeight_ <= 0.0) {
      return 1;
   }
   int best = 1;
   double bestScale = 0.0;
   for (int c = 1; c <= n; ++c) {
      const int rows = (n + c - 1) / c;
      const double scale = std::min (vw / (c * sheetWidth_ * 1.06), vh / (rows * sheetHeight_ * 1.16));
      if (scale > bestScale * 1.0001) {
         bestScale = scale;
         best = c;
      }
   }
   return best;
}

QPointF NestView::sheetOrigin (int sheet) const
{
   const int c = std::max (1, columns_);
   return QPointF ((sheet % c) * sheetPitch_, (sheet / c) * sheetPitchY_);
}

QPointF NestView::scenePos (int sheet, const Point &pos) const
{
   return sheetOrigin (sheet) + QPointF (pos.x * kInv, pos.y * kInv);
}

int NestView::sheetAt (const QPointF &scene) const
{
   if (!layout_ || sheetPitch_ <= 0.0 || sheetPitchY_ <= 0.0) {
      return 0;
   }
   // The gaps between sheets belong to the nearer sheet.
   const int c = std::max (1, columns_);
   const int n = layout_->sheetCount ();
   const int col = std::clamp (static_cast<int> (std::floor ((scene.x () + 0.5 * (sheetPitch_ - sheetWidth_)) / sheetPitch_)), 0, c - 1);
   const int rows = (n + c - 1) / c;
   const int row = std::clamp (static_cast<int> (std::floor ((scene.y () + 0.5 * (sheetPitchY_ - sheetHeight_)) / sheetPitchY_)), 0, rows - 1);
   return std::clamp (row * c + col, 0, n - 1);
}

int NestView::itemAt (const QPoint &viewPos) const
{
   for (QGraphicsItem *item : items (viewPos)) {
      const QVariant v = item->data (0);
      if (v.isValid ()) {
         return v.toInt ();
      }
   }
   return -1;
}

bool NestView::candidate (int part, double degrees, const QPointF &itemPos, const QPointF &cursor, int ignore, int &sheet,
                          Point &pos) const
{
   sheet = sheetAt (cursor);
   const QPointF local = itemPos - sheetOrigin (sheet);
   const Point want {toInternal (local.x ()), toInternal (local.y ())};
   if (!collision_) {
      pos = want;
      return true;
   }
   const auto q = layout_->resolve (part, degrees, sheet, want, ignore);
   if (!q) {
      return false;
   }
   pos = *q;
   return true;
}

void NestView::select (int index)
{
   const int old = selected_;
   selected_ = index;
   styleItem (old);
   styleItem (selected_);
   if (old != selected_) {
      emit selectionChanged (selected_);
   }
}

void NestView::rotateSelected (int direction)
{
   if (!layout_ || !editable_ || selected_ < 0 || selected_ >= static_cast<int> (layout_->items ().size ())) {
      return;
   }
   const SolutionItem it = layout_->items ()[static_cast<size_t> (selected_)];
   // The next quarter turn this part may take (a part with a grain direction goes half turns).
   const Part &part = layout_->parts ()[static_cast<size_t> (it.partIndex)];
   double degrees = it.rotationDeg;
   bool turned = false;
   for (int k = 1; k <= 3 && !turned; ++k) {
      const double d = RotationPolicy::normalize (it.rotationDeg + 90.0 * direction * k);
      if (ManualLayout::turnAllowed (part, d)) {
         degrees = d;
         turned = true;
      }
   }
   if (!turned) {
      emit message (tr8 ("“%1” is not rotated: it goes as drawn.").arg (QString::fromStdString (part.id)));
      return;
   }

   // Turn about the centre of the bounding box, so the part stays where it is.
   const nestalis::Box before = layout_->bounds (it.partIndex, it.rotationDeg);
   const nestalis::Box after = layout_->bounds (it.partIndex, degrees);
   Point pos {it.tx + (before.min_x + before.max_x) / 2 - (after.min_x + after.max_x) / 2,
              it.ty + (before.min_y + before.max_y) / 2 - (after.min_y + after.max_y) / 2};
   if (collision_) {
      const auto q = layout_->resolve (it.partIndex, degrees, it.binIndex, pos, selected_);
      if (!q) {
         emit message (tr8 ("Rotated, it does not fit on this sheet."));
         return;
      }
      pos = *q;
   }
   layout_->setItem (selected_, degrees, it.binIndex, pos);
   render ();
   emit layoutEdited ();
}

bool NestView::moveSelectedBy (double dx, double dy)
{
   if (!layout_ || !editable_ || selected_ < 0 || selected_ >= static_cast<int> (layout_->items ().size ())) {
      return false;
   }
   const SolutionItem it = layout_->items ()[static_cast<size_t> (selected_)];
   Point pos {it.tx + toInternal (dx), it.ty + toInternal (dy)};
   if (collision_) {
      // Only where it fits as it is: a nudge must not make the part jump somewhere else.
      // (the free spot found may differ by a rounding: a hundredth of a mm is the same place)
      const auto q = layout_->resolve (it.partIndex, it.rotationDeg, it.binIndex, pos, selected_);
      if (!q || std::llabs (q->x - pos.x) > Config::SCALE / 100 || std::llabs (q->y - pos.y) > Config::SCALE / 100) {
         return false;
      }
      pos = *q;
   }
   layout_->setItem (selected_, it.rotationDeg, it.binIndex, pos);
   return true;
}

bool NestView::nudgeSelected (double dx, double dy)
{
   if (!layout_ || !editable_ || selected_ < 0) {
      return false;
   }
   if (!moveSelectedBy (dx, dy)) {
      emit message (tr8 ("There is no room for that part there."));
      return false;
   }
   render ();
   emit layoutEdited ();
   return true;
}

double NestView::pushSelected (int dirX, int dirY)
{
   if (!layout_ || !editable_ || selected_ < 0 || selected_ >= static_cast<int> (layout_->items ().size ())) {
      return 0.0;
   }
   if (!collision_) {
      emit message (tr8 ("To push a part until it touches, switch collision on."));
      return 0.0;
   }
   // Big steps while it fits, then smaller ones: it ends within a tenth of a mm of what stops it.
   double went = 0.0;
   for (double step : {50.0, 10.0, 1.0, 0.1}) {
      while (moveSelectedBy (step * dirX, step * dirY)) {
         went += step;
      }
   }
   if (went > 0.0) {
      render ();
      emit layoutEdited ();
   }
   return went;
}

void NestView::removeSelected ()
{
   if (!layout_ || !editable_ || selected_ < 0) {
      return;
   }
   layout_->removeItem (selected_);
   selected_ = -1;
   render ();
   emit selectionChanged (-1);
   emit layoutEdited ();
}

void NestView::placePart (const Part &part)
{
   if (!layout_) {
      return;
   }
   const int index = layout_->ensurePart (part);
   std::optional<std::pair<int, Point>> spot;
   double degrees = 0.0;
   const bool canTurn = ManualLayout::turnAllowed (layout_->parts ()[static_cast<size_t> (index)], 90.0);
   for (double d : {0.0, 90.0}) {
      if (d != 0.0 && !canTurn) {
         continue;
      }
      if ((spot = layout_->autoPlace (index, d))) {
         degrees = d;
         break;
      }
   }
   if (!spot) {
      layout_->addSheet (); // the sheets are full: open a new one
      if (!(spot = layout_->autoPlace (index, 0.0)) && canTurn && (spot = layout_->autoPlace (index, 90.0))) {
         degrees = 90.0;
      }
      if (!spot) {
         layout_->removeLastSheet ();
         emit message (tr8 ("“%1” does not fit on the sheet.").arg (QString::fromStdString (part.id)));
         return;
      }
   }
   selected_ = layout_->addItem (index, degrees, spot->first, spot->second);
   render ();
   updateSceneRect ();
   emit selectionChanged (selected_);
   emit layoutEdited ();
   emit message (tr8 ("“%1” placed on sheet %2.").arg (QString::fromStdString (part.id)).arg (spot->first + 1));
}

// ------------------------------------------------------------------------------------ mouse

void NestView::wheelEvent (QWheelEvent *event)
{
   const double steps = event->angleDelta ().y () / 120.0;
   if (steps == 0.0) {
      return;
   }
   const double factor = std::pow (1.2, steps);
   const double current = transform ().m11 ();
   if ((factor < 1.0 && current < 0.01) || (factor > 1.0 && current > 400.0)) {
      return;
   }
   scale (factor, factor);
   userZoomed_ = true;
   fitSheetLabels ();
   event->accept ();
}

void NestView::mousePressEvent (QMouseEvent *event)
{
   if (measuring_ && event->button () == Qt::LeftButton) {
      setFocus ();
      int kind = 0;
      const MeasurePoint p = snapPoint (event->pos (), &kind);
      if (p.valid ()) {
         if (!measureA_.valid () || measureB_.valid ()) {
            measureA_ = p; // first point (or a new measurement)
            measureB_ = MeasurePoint {};
         } else {
            measureB_ = p;
         }
         measureHover_ = p;
         drawMeasure ();
      }
      event->accept ();
      return;
   }
   if (layout_ && editable_ && event->button () == Qt::LeftButton) {
      setFocus ();
      const int hit = itemAt (event->pos ());
      if (hit >= 0) {
         select (hit);
         const SolutionItem &it = layout_->items ()[static_cast<size_t> (hit)];
         dragItem_ = hit;
         dragMoved_ = false;
         pressPos_ = event->pos ();
         grabOffset_ = mapToScene (event->pos ()) - items_[static_cast<size_t> (hit)]->pos ();
         dragSheet_ = it.binIndex;
         dragPos_ = Point {it.tx, it.ty};
         event->accept ();
         return; // the click belongs to the part: no panning
      }
      select (-1);
   }
   QGraphicsView::mousePressEvent (event); // empty area: pan
}

void NestView::mouseMoveEvent (QMouseEvent *event)
{
   const QPointF p = mapToScene (event->pos ());
   const int sheet = sheetAt (p);
   const QPointF local = p - sheetOrigin (sheet);
   const bool onSheet = local.x () >= 0.0 && local.x () <= sheetWidth_ && local.y () >= 0.0 && local.y () <= sheetHeight_;
   emit mouseMoved (local.x (), local.y (), onSheet ? sheet : -1);

   if (measuring_) {
      measureHover_ = snapPoint (event->pos (), &hoverSnap_);
      drawMeasure ();
      if (!(event->buttons () & Qt::LeftButton)) {
         QGraphicsView::mouseMoveEvent (event); // middle-button panning still works
      }
      return;
   }

   if (layout_ && editable_ && dragItem_ >= 0 && (event->buttons () & Qt::LeftButton)) {
      if (!dragMoved_ && (event->pos () - pressPos_).manhattanLength () < 3) {
         return;
      }
      dragMoved_ = true;
      const SolutionItem &it = layout_->items ()[static_cast<size_t> (dragItem_)];
      int s = 0;
      Point pos {};
      if (candidate (it.partIndex, it.rotationDeg, p - grabOffset_, p, dragItem_, s, pos)) {
         dragSheet_ = s;
         dragPos_ = pos;
         items_[static_cast<size_t> (dragItem_)]->setPos (scenePos (s, pos));
      }
      items_[static_cast<size_t> (dragItem_)]->setZValue (5);
      drawDimensions (); // they follow the part
      return;
   }
   QGraphicsView::mouseMoveEvent (event);
}

void NestView::mouseReleaseEvent (QMouseEvent *event)
{
   if (measuring_ && event->button () == Qt::LeftButton) {
      event->accept ();
      return;
   }
   if (layout_ && editable_ && dragItem_ >= 0 && event->button () == Qt::LeftButton) {
      const int index = dragItem_;
      dragItem_ = -1;
      if (dragMoved_) {
         const SolutionItem &it = layout_->items ()[static_cast<size_t> (index)];
         layout_->setItem (index, it.rotationDeg, dragSheet_, dragPos_);
         render ();
         emit layoutEdited ();
      }
      event->accept ();
      return;
   }
   QGraphicsView::mouseReleaseEvent (event);
}

void NestView::mouseDoubleClickEvent (QMouseEvent *event)
{
   if (measuring_) {
      mousePressEvent (event); // two quick clicks are two points
      return;
   }
   if (layout_ && editable_ && itemAt (event->pos ()) >= 0) {
      return;
   }
   fitAll ();
}

void NestView::keyPressEvent (QKeyEvent *event)
{
   if (measuring_ && event->key () == Qt::Key_Escape) {
      if (measureA_.valid ()) {
         measureA_ = measureB_ = MeasurePoint {}; // first Esc: drop the dimension
         drawMeasure ();
      } else {
         setMeasuring (false); // second Esc: leave the tool
      }
      return;
   }
   if (layout_ && editable_) {
      switch (event->key ()) {
         case Qt::Key_R:
            rotateSelected ((event->modifiers () & Qt::ShiftModifier) ? -1 : 1);
            return;
         case Qt::Key_Delete:
         case Qt::Key_Backspace:
            removeSelected ();
            return;
         case Qt::Key_Escape:
            select (-1);
            return;
         case Qt::Key_Left:
         case Qt::Key_Right:
         case Qt::Key_Up:
         case Qt::Key_Down:
            if (selected_ >= 0) {
               const int k0 = event->key ();
               if ((event->modifiers () & Qt::ShiftModifier) && (event->modifiers () & Qt::ControlModifier)) {
                  // Ctrl+Shift: pushed until it touches.
                  pushSelected (k0 == Qt::Key_Left ? -1 : k0 == Qt::Key_Right ? 1 : 0, k0 == Qt::Key_Up ? -1 : k0 == Qt::Key_Down ? 1 : 0);
                  return;
               }
               // 1 mm; with Shift 10 mm, with Ctrl 0.1 mm.
               const double step = (event->modifiers () & Qt::ShiftModifier) ? 10.0 : (event->modifiers () & Qt::ControlModifier) ? 0.1 : 1.0;
               const int k = event->key ();
               nudgeSelected (k == Qt::Key_Left ? -step : k == Qt::Key_Right ? step : 0.0, k == Qt::Key_Up ? -step : k == Qt::Key_Down ? step : 0.0);
               return;
            }
            break;
         default:
            break;
      }
   }
   QGraphicsView::keyPressEvent (event);
}

void NestView::resizeEvent (QResizeEvent *event)
{
   QGraphicsView::resizeEvent (event);
   if (layout_ && dragItem_ < 0 && bestColumns () != columns_) {
      render (); // a different grid of sheets fits this window better
   }
   if (!userZoomed_) {
      fitAll ();
   }
}

void NestView::showSheet (int sheet)
{
   if (!layout_ || sheet < 0 || sheet >= layout_->sheetCount ()) {
      return;
   }
   const double pad = 0.04 * std::max (sheetWidth_, sheetHeight_);
   fitInView (QRectF (sheetOrigin (sheet), QSizeF (sheetWidth_, sheetHeight_)).adjusted (-pad, -pad, pad, pad), Qt::KeepAspectRatio);
   fitSheetLabels ();
}

// ------------------------------------------------------------------------------------ real machine

void NestView::setLiveHead (int sheet, const QPointF &mm, bool visible)
{
   if (visible == live_ && sheet == liveSheet_ && mm == livePos_ && (!visible || (liveItem_ && liveItem_->isVisible ()))) {
      return; // nothing moved: no repaint
   }
   live_ = visible;
   liveSheet_ = sheet;
   livePos_ = mm;
   drawLiveHead ();
}

void NestView::drawLiveHead ()
{
   if (!live_ || !layout_ || liveSheet_ < 0 || liveSheet_ >= layout_->sheetCount ()) {
      if (liveItem_) {
         liveItem_->setVisible (false);
      }
      return;
   }
   if (!liveItem_) {
      // A crosshair in a ring, the same size on screen whatever the zoom, labelled.
      const QColor red (239, 68, 68);
      auto *group = new QGraphicsItemGroup;
      QPen pen (red, 2.0);
      auto *ring = new QGraphicsEllipseItem (QRectF (-9, -9, 18, 18));
      ring->setPen (pen);
      ring->setBrush (QColor (239, 68, 68, 50));
      auto *h = new QGraphicsLineItem (QLineF (-16, 0, 16, 0));
      auto *vline = new QGraphicsLineItem (QLineF (0, -16, 0, 16));
      h->setPen (pen);
      vline->setPen (pen);
      auto *text = new QGraphicsSimpleTextItem (tr8 ("Real machine"));
      QFont f = font ();
      f.setBold (true);
      text->setFont (f);
      text->setBrush (red);
      text->setPos (12, -24);
      for (QGraphicsItem *i : std::initializer_list<QGraphicsItem *> {ring, h, vline, text}) {
         group->addToGroup (i);
      }
      group->setFlag (QGraphicsItem::ItemIgnoresTransformations, true);
      group->setZValue (60);
      group->setAcceptedMouseButtons (Qt::NoButton);
      scene_->addItem (group);
      liveItem_ = group;
   }
   liveItem_->setPos (sheetOrigin (liveSheet_) + livePos_);
   liveItem_->setVisible (true);
}

// ------------------------------------------------------------------------------------ dimensions

void NestView::setDimensionsVisible (bool on)
{
   dimsOn_ = on;
   drawDimensions ();
}

QStringList NestView::dimensionTexts () const
{
   return dimTexts_;
}

void NestView::drawDimensions ()
{
   for (QGraphicsItem *item : dimItems_) {
      scene_->removeItem (item);
      delete item;
   }
   dimItems_.clear ();
   dimTexts_.clear ();
   if (!dimsOn_ || !layout_ || selected_ < 0 || selected_ >= static_cast<int> (items_.size ())) {
      return;
   }
   const QGraphicsPathItem *part = items_[static_cast<size_t> (selected_)];
   const QPainterPath path = part->sceneTransform ().map (part->path ());
   const QRectF b = path.boundingRect ();
   const int sheet = sheetAt (b.center ());
   const QPointF origin = sheetOrigin (sheet);
   const QRectF sheetRect (origin, QSizeF (sheetWidth_, sheetHeight_));
   const QColor ink = Theme::isDark () ? QColor (125, 211, 252) : QColor (2, 132, 199);
   const QLocale loc;
   QPen pen (ink, 1.1);
   pen.setCosmetic (true);
   QPen thin (ink, 0.8, Qt::DashLine);
   thin.setCosmetic (true);
   auto keep = [this] (QGraphicsItem *item, double z = 30) {
      item->setZValue (z);
      item->setAcceptedMouseButtons (Qt::NoButton);
      dimItems_.push_back (item);
   };
   auto label = [&] (const QPointF &at, const QString &text, bool vertical = false) {
      auto *t = new QGraphicsSimpleTextItem (text);
      QFont f = font ();
      f.setPointSizeF (f.pointSizeF () * 0.9);
      f.setBold (true);
      t->setFont (f);
      t->setBrush (ink);
      const QRectF tb = t->boundingRect ().adjusted (-4, -1, 4, 1);
      auto *box = new QGraphicsRectItem (tb);
      box->setPen (Qt::NoPen);
      QColor bg = Theme::colors ().panel;
      bg.setAlpha (225);
      box->setBrush (bg);
      t->setParentItem (box);
      scene_->addItem (box);
      box->setFlag (QGraphicsItem::ItemIgnoresTransformations, true);
      box->setPos (at);
      QTransform tr;
      if (vertical) {
         tr.rotate (-90);
      }
      tr.translate (-tb.width () / 2 + 4, -tb.height () / 2 + 1);
      box->setTransform (tr);
      keep (box, 31);
      dimTexts_ << text;
   };
   auto arrow = [&] (const QPointF &at, double degrees) {
      QPainterPath head;
      head.moveTo (0, 0);
      head.lineTo (-8, -3);
      head.lineTo (-8, 3);
      head.closeSubpath ();
      auto *a = scene_->addPath (head, Qt::NoPen, ink);
      a->setFlag (QGraphicsItem::ItemIgnoresTransformations, true);
      a->setPos (at);
      a->setRotation (degrees);
      keep (a);
   };
   // A dimension from p to q, drawn `off` away from the part with extension lines.
   auto dimension = [&] (QPointF p, QPointF q, QPointF off, const QString &text, bool vertical) {
      keep (scene_->addLine (QLineF (p, p + off * 1.15), pen));
      keep (scene_->addLine (QLineF (q, q + off * 1.15), pen));
      const QPointF a = p + off, c = q + off;
      keep (scene_->addLine (QLineF (a, c), pen));
      const double angle = std::atan2 (c.y () - a.y (), c.x () - a.x ()) * 180.0 / 3.14159265358979323846;
      arrow (a, angle + 180);
      arrow (c, angle);
      label ((a + c) / 2, text, vertical);
   };
   const double gap = std::max (4.0, 0.08 * std::max (b.width (), b.height ()));
   dimension (b.bottomLeft (), b.bottomRight (), QPointF (0, gap), loc.toString (b.width (), 'f', 1), false);
   dimension (b.topRight (), b.bottomRight (), QPointF (gap, 0), loc.toString (b.height (), 'f', 1), true);
   // Where it is: from the left and bottom edges of the sheet (machine X and Y).
   const double x = b.left () - sheetRect.left (), y = sheetRect.bottom () - b.bottom ();
   if (x > 0.05) {
      const QPointF from (sheetRect.left (), b.center ().y ()), to (b.left (), b.center ().y ());
      keep (scene_->addLine (QLineF (from, to), thin));
      arrow (to, 0);
      label ((from + to) / 2, QStringLiteral ("X %1").arg (loc.toString (x, 'f', 1)));
   }
   if (y > 0.05) {
      const QPointF from (b.center ().x (), sheetRect.bottom ()), to (b.center ().x (), b.bottom ());
      keep (scene_->addLine (QLineF (from, to), thin));
      arrow (to, -90);
      label ((from + to) / 2, QStringLiteral ("Y %1").arg (loc.toString (y, 'f', 1)), true);
   }
   // Round holes: their diameter, once per size.
   const QList<QPolygonF> rings = path.toSubpathPolygons ();
   QStringList done;
   for (int i = 1; i < rings.size () && done.size () < 6; ++i) {
      QPolygonF r = rings[i];
      if (r.size () > 1 && r.first () == r.last ()) {
         r.removeLast (); // the closing point would pull the centre towards it
      }
      if (r.size () < 8) {
         continue;
      }
      QPointF centre;
      for (const QPointF &q : r) {
         centre += q;
      }
      centre /= r.size ();
      double lo = 1e300, hi = 0.0, sum = 0.0;
      for (const QPointF &q : r) {
         const double d = std::hypot (q.x () - centre.x (), q.y () - centre.y ());
         lo = std::min (lo, d);
         hi = std::max (hi, d);
         sum += d;
      }
      const double radius = sum / r.size ();
      if (radius <= 0.0 || (hi - lo) / radius > 0.08) {
         continue; // not round
      }
      // Vertices on a circle are not enough (a rounded square has them too): the middles of
      // the edges must stay near it as well.
      bool round = true;
      for (int j = 0; j < r.size () && round; ++j) {
         const QPointF m = (r[j] + r[(j + 1) % r.size ()]) / 2.0;
         round = std::hypot (m.x () - centre.x (), m.y () - centre.y ()) > 0.85 * radius;
      }
      if (!round) {
         continue;
      }
      const QString text = QString::fromUtf8 ("Ø%1").arg (loc.toString (2 * radius, 'f', 1));
      if (done.contains (text)) {
         continue;
      }
      done << text;
      const QPointF edge = centre + QPointF (radius, -radius) / std::sqrt (2.0);
      const QPointF out = edge + QPointF (gap, -gap) * 0.6;
      keep (scene_->addLine (QLineF (edge, out), pen));
      arrow (edge, 135);
      label (out + QPointF (gap * 0.4, 0), text);
   }
}

// ------------------------------------------------------------------------------------ heat map

namespace
{
constexpr double kHeatTau = 30.0; ///< seconds: heat falls to 1/e (half-life about 20 s)
}

void NestView::setHeatVisible (bool on)
{
   heatOn_ = on;
   heatSheet_ = -1; // rebuilt from the start of the sheet
   if (!on) {
      delete heatItem_;
      heatItem_ = nullptr;
   } else if (simulating ()) {
      setSimulationTime (simTime_);
   }
}

double NestView::heatPeak () const
{
   return heat_.empty () || !heatOn_ ? 0.0 : static_cast<double> (*std::max_element (heat_.begin (), heat_.end ()));
}

void NestView::depositHeat (const CutPoint &a, const CutPoint &b, double amount)
{
   // Spread along the segment, each sample on a small gaussian footprint of cells.
   const double len = std::hypot (b.x - a.x, b.y - a.y);
   const int samples = std::max (1, static_cast<int> (std::ceil (len / (heatCell_ * 0.5))));
   const double each = amount / samples;
   static const float w[3][3] = {{0.06f, 0.12f, 0.06f}, {0.12f, 0.28f, 0.12f}, {0.06f, 0.12f, 0.06f}};
   for (int i = 0; i < samples; ++i) {
      const double f = (i + 0.5) / samples;
      const int cx = static_cast<int> ((a.x + (b.x - a.x) * f) / heatCell_);
      const int cy = static_cast<int> ((a.y + (b.y - a.y) * f) / heatCell_);
      for (int dy = -1; dy <= 1; ++dy) {
         for (int dx = -1; dx <= 1; ++dx) {
            const int x = cx + dx, y = cy + dy;
            if (x >= 0 && y >= 0 && x < heatW_ && y < heatH_) {
               heat_[static_cast<size_t> (y * heatW_ + x)] += static_cast<float> (each * w[dy + 1][dx + 1]);
            }
         }
      }
   }
}

void NestView::updateHeat (int sheet, double local)
{
   if (!heatOn_ || sheet < 0 || static_cast<size_t> (sheet) >= plans_.size ()) {
      if (heatItem_) {
         heatItem_->setVisible (false);
      }
      return;
   }
   const CutSheetPlan &plan = plans_[static_cast<size_t> (sheet)];
   if (sheet != heatSheet_ || local < heatTime_ - 1e-9) {
      // New sheet, or back in time: start again from a cold sheet.
      heatCell_ = std::max (4.0, std::max (sheetWidth_, sheetHeight_) / 160.0);
      heatW_ = static_cast<int> (std::ceil (sheetWidth_ / heatCell_)) + 1;
      heatH_ = static_cast<int> (std::ceil (sheetHeight_ / heatCell_)) + 1;
      heat_.assign (static_cast<size_t> (heatW_ * heatH_), 0.0f);
      heatSheet_ = sheet;
      heatTime_ = 0.0;
      heatStep_ = 0;
   }
   // Cool down, then add what was cut since, each piece faded by its own age.
   const float decay = static_cast<float> (std::exp (-(local - heatTime_) / kHeatTau));
   if (decay < 1.0f) {
      for (float &v : heat_) {
         v *= decay;
      }
   }
   while (heatStep_ < plan.steps.size ()) {
      const CutStep &step = plan.steps[heatStep_];
      if (step.t0 >= local) {
         break;
      }
      const double from = std::max (step.t0, heatTime_), to = std::min (step.t1, local);
      if (to > from) {
         const double age = local - (from + to) / 2.0;
         const double fade = std::exp (-age / kHeatTau);
         const double span = step.t1 > step.t0 ? step.t1 - step.t0 : 1.0;
         auto at = [&] (double t) {
            const double f = std::clamp ((t - step.t0) / span, 0.0, 1.0);
            return CutPoint {step.from.x + (step.to.x - step.from.x) * f, step.from.y + (step.to.y - step.from.y) * f};
         };
         if (step.kind == CutStep::Cut) {
            const CutPoint a = at (from), b = at (to);
            depositHeat (a, b, std::hypot (b.x - a.x, b.y - a.y) * fade);
         } else if (step.kind == CutStep::Pierce) {
            depositHeat (step.from, step.from, 12.0 * (to - from) / span * fade); // piercing heats a lot in one spot
         } else if (step.kind == CutStep::Mark) {
            const CutPoint a = at (from), b = at (to);
            depositHeat (a, b, 0.15 * std::hypot (b.x - a.x, b.y - a.y) * fade);
         }
      }
      if (step.t1 > local) {
         break; // under way: the rest next time
      }
      ++heatStep_;
   }
   heatTime_ = local;

   // Colour: transparent when cold, then red, orange, yellow and white-hot.
   QImage image (heatW_, heatH_, QImage::Format_ARGB32_Premultiplied);
   const double scale = 3.0 * heatCell_; // a cell that took about this much cut is "hot"
   for (int y = 0; y < heatH_; ++y) {
      QRgb *row = reinterpret_cast<QRgb *> (image.scanLine (y));
      for (int x = 0; x < heatW_; ++x) {
         const double v = heat_[static_cast<size_t> (y * heatW_ + x)];
         const double t = 1.0 - std::exp (-v / scale);
         if (t < 0.02) {
            row[x] = 0;
            continue;
         }
         const int r = 255;
         const int g = static_cast<int> (std::clamp (40.0 + 300.0 * (t - 0.25), 40.0, 255.0));
         const int b = static_cast<int> (std::clamp (400.0 * (t - 0.7), 0.0, 255.0));
         const int a = static_cast<int> (std::clamp (230.0 * std::sqrt (t), 0.0, 230.0));
         row[x] = qRgba (r * a / 255, g * a / 255, b * a / 255, a);
      }
   }
   if (!heatItem_) {
      heatItem_ = scene_->addPixmap (QPixmap ());
      heatItem_->setTransformationMode (Qt::SmoothTransformation);
      heatItem_->setZValue (7.5); // over the parts, under the path being cut
      heatItem_->setAcceptedMouseButtons (Qt::NoButton);
   }
   heatItem_->setPixmap (QPixmap::fromImage (image));
   heatItem_->setPos (sheetOrigin (sheet));
   heatItem_->setScale (heatCell_);
   heatItem_->setVisible (true);
}

// ------------------------------------------------------------------------------------ remnants

void NestView::setRemnants (std::vector<double> xs)
{
   if (xs == remnants_) {
      return;
   }
   remnants_ = std::move (xs);
   drawRemnants ();
}

void NestView::drawRemnants ()
{
   for (QGraphicsItem *item : remnantItems_) {
      scene_->removeItem (item);
      delete item;
   }
   remnantItems_.clear ();
   if (!layout_) {
      return;
   }
   const Theme::Palette &c = Theme::colors ();
   const QLocale loc;
   for (size_t s = 0; s < remnants_.size () && static_cast<int> (s) < layout_->sheetCount (); ++s) {
      const double x = remnants_[s];
      if (x < 0.0 || x >= sheetWidth_) {
         continue;
      }
      const QPointF origin = sheetOrigin (static_cast<int> (s));
      const QRectF rest (origin + QPointF (x, 0.0), QSizeF (sheetWidth_ - x, sheetHeight_));
      // The remnant: light green, hatched; the cut line dashed.
      QColor fill = c.success;
      fill.setAlpha (Theme::isDark () ? 34 : 40);
      auto *area = scene_->addRect (rest, Qt::NoPen, fill);
      QColor hatchColor = c.success;
      hatchColor.setAlpha (70);
      QBrush hatch (hatchColor, Qt::BDiagPattern);
      auto *lines = scene_->addRect (rest, Qt::NoPen, hatch);
      QPen pen (c.success, 2.0, Qt::DashLine);
      pen.setCosmetic (true);
      auto *cut = scene_->addLine (QLineF (rest.topLeft (), rest.bottomLeft ()), pen);
      auto *label = new QGraphicsSimpleTextItem (
            tr8 ("Remnant %1 × %2 mm").arg (loc.toString (sheetWidth_ - x, 'f', 0), loc.toString (sheetHeight_, 'f', 0)));
      QFont f = font ();
      f.setBold (true);
      label->setFont (f);
      label->setBrush (c.success);
      const QRectF tb = label->boundingRect ();
      label->setFlag (QGraphicsItem::ItemIgnoresTransformations, true);
      label->setPos (rest.center ());
      label->setTransform (QTransform::fromTranslate (-tb.width () / 2, -tb.height () / 2));
      scene_->addItem (label);
      double z = 1.5;
      for (QGraphicsItem *item : {static_cast<QGraphicsItem *> (area), static_cast<QGraphicsItem *> (lines), static_cast<QGraphicsItem *> (cut),
                                  static_cast<QGraphicsItem *> (label)}) {
         item->setZValue (z += 0.01);
         item->setAcceptedMouseButtons (Qt::NoButton);
         remnantItems_.push_back (item);
      }
      label->setZValue (8);
   }
}

// ------------------------------------------------------------------------------------ measure

void NestView::setMeasuring (bool on)
{
   if (on == measuring_) {
      return;
   }
   measuring_ = on;
   measureA_ = measureB_ = measureHover_ = MeasurePoint {};
   hoverSnap_ = 0;
   viewport ()->setCursor (on ? Qt::CrossCursor : Qt::ArrowCursor);
   if (on) {
      setFocus ();
      emit message (tr8 ("Measure: click on two points (they snap to corners and edges). Esc to leave."));
   }
   drawMeasure ();
   emit measuringChanged (on);
}

double NestView::measuredDistance () const
{
   if (!measureA_.valid () || !measureB_.valid ()) {
      return 0.0;
   }
   const QPointF d = measureScene (measureB_) - measureScene (measureA_);
   return std::hypot (d.x (), d.y ());
}

QPointF NestView::measureScene (const MeasurePoint &p) const
{
   return sheetOrigin (p.sheet) + p.local;
}

NestView::MeasurePoint NestView::snapPoint (const QPoint &viewPos, int *kind) const
{
   *kind = 0;
   MeasurePoint out;
   if (!layout_) {
      return out;
   }
   const QPointF cursor = mapToScene (viewPos);
   const double perPixel = 1.0 / std::max (1e-9, transform ().m11 ()); // mm per screen pixel
   const double cornerReach = 10.0 * perPixel, edgeReach = 6.0 * perPixel;
   const QRectF near (cursor - QPointF (cornerReach, cornerReach), QSizeF (2 * cornerReach, 2 * cornerReach));

   // Candidate outlines: the sheets and the parts close to the cursor.
   std::vector<QPolygonF> rings;
   for (int s = 0; s < layout_->sheetCount (); ++s) {
      const QRectF sheet (sheetOrigin (s), QSizeF (sheetWidth_, sheetHeight_));
      if (sheet.adjusted (-cornerReach, -cornerReach, cornerReach, cornerReach).contains (cursor)) {
         rings.push_back (QPolygonF (sheet));
      }
   }
   for (const QGraphicsPathItem *item : items_) {
      if (item->sceneBoundingRect ().intersects (near)) {
         for (const QPolygonF &ring : item->path ().toSubpathPolygons (item->sceneTransform ())) {
            rings.push_back (ring);
         }
      }
   }
   QPointF best = cursor;
   double bestCorner = cornerReach, bestEdge = edgeReach;
   bool corner = false, edge = false;
   for (const QPolygonF &ring : rings) {
      for (int i = 0; i < ring.size (); ++i) {
         const QPointF a = ring[i], b = ring[(i + 1) % ring.size ()];
         const double dc = std::hypot (a.x () - cursor.x (), a.y () - cursor.y ());
         if (dc < bestCorner) {
            bestCorner = dc;
            best = a;
            corner = true;
         }
         if (!corner) {
            const QPointF ab = b - a;
            const double len2 = QPointF::dotProduct (ab, ab);
            if (len2 > 1e-12) {
               const double t = std::clamp (QPointF::dotProduct (cursor - a, ab) / len2, 0.0, 1.0);
               const QPointF q = a + t * ab;
               const double de = std::hypot (q.x () - cursor.x (), q.y () - cursor.y ());
               if (de < bestEdge) {
                  bestEdge = de;
                  best = q;
                  edge = true;
               }
            }
         }
      }
   }
   *kind = corner ? 1 : (edge ? 2 : 0);
   out.sheet = sheetAt (best);
   out.local = best - sheetOrigin (out.sheet);
   return out;
}

void NestView::drawMeasure ()
{
   for (QGraphicsItem *item : measureItems_) {
      scene_->removeItem (item);
      delete item;
   }
   measureItems_.clear ();
   if (!measuring_ || !layout_) {
      return;
   }
   const Theme::Palette &c = Theme::colors ();
   const QColor ink = Theme::isDark () ? QColor (255, 214, 90) : QColor (196, 64, 160);
   auto keep = [this] (QGraphicsItem *item, double z) {
      item->setZValue (z);
      item->setAcceptedMouseButtons (Qt::NoButton);
      measureItems_.push_back (item);
   };
   auto marker = [&] (const QPointF &at, int snap, double z) {
      QPainterPath shape;
      if (snap == 1) {
         shape.addRect (QRectF (-5, -5, 10, 10)); // corner
      } else if (snap == 2) {
         shape.moveTo (-5, 5); // edge
         shape.lineTo (0, -5);
         shape.lineTo (5, 5);
         shape.closeSubpath ();
      } else {
         shape.moveTo (-6, 0);
         shape.lineTo (6, 0);
         shape.moveTo (0, -6);
         shape.lineTo (0, 6);
      }
      auto *m = scene_->addPath (shape, QPen (ink, 1.6), Qt::NoBrush);
      m->setFlag (QGraphicsItem::ItemIgnoresTransformations, true);
      m->setPos (at);
      keep (m, z);
   };

   // The point under the cursor, with the kind of snap it found.
   if (measureHover_.valid () && !(measureA_.valid () && measureB_.valid ())) {
      marker (measureScene (measureHover_), hoverSnap_, 40);
   }
   if (!measureA_.valid ()) {
      return;
   }
   const QPointF a = measureScene (measureA_);
   const QPointF b = measureB_.valid () ? measureScene (measureB_) : (measureHover_.valid () ? measureScene (measureHover_) : a);
   marker (a, 1, 41);
   if (measureB_.valid ()) {
      marker (b, 1, 41);
   }
   QPen line (ink, 1.6);
   line.setCosmetic (true);
   if (!measureB_.valid ()) {
      line.setStyle (Qt::DashLine);
   }
   // Dimension line plus the horizontal and vertical legs.
   QPen leg (ink, 1.0, Qt::DotLine);
   leg.setCosmetic (true);
   QPainterPath legs;
   legs.moveTo (a);
   legs.lineTo (b.x (), a.y ());
   legs.lineTo (b);
   keep (scene_->addPath (legs, leg), 39);
   keep (scene_->addLine (QLineF (a, b), line), 40);

   const double dx = b.x () - a.x (), dy = b.y () - a.y ();
   const double dist = std::hypot (dx, dy);
   double angle = std::atan2 (-dy, dx) * 180.0 / 3.14159265358979323846; // y grows down on screen
   if (angle < 0) {
      angle += 360.0;
   }
   const QLocale loc;
   const QString text = tr8 ("%1 mm").arg (loc.toString (dist, 'f', 2)) + QStringLiteral ("\n") +
                        tr8 ("Δx %1   Δy %2   ∠ %3°").arg (loc.toString (std::abs (dx), 'f', 2), loc.toString (std::abs (dy), 'f', 2),
                                                          loc.toString (angle, 'f', 1));
   auto *label = new QGraphicsSimpleTextItem (text);
   QFont f = font ();
   f.setPointSizeF (f.pointSizeF () * 0.95);
   f.setBold (true);
   label->setFont (f);
   label->setBrush (c.text);
   const QRectF tb = label->boundingRect ().adjusted (-7, -4, 7, 4);
   auto *box = scene_->addRect (tb, QPen (ink, 1.2), QColor (c.panel.red (), c.panel.green (), c.panel.blue (), 235));
   label->setParentItem (box);
   box->setFlag (QGraphicsItem::ItemIgnoresTransformations, true);
   box->setPos ((a + b) / 2);
   box->setTransform (QTransform::fromTranslate (10, 10)); // beside the middle of the line, in pixels
   keep (box, 42);

   if (measureB_.valid ()) {
      emit message (tr8 ("Distance %1 mm  (Δx %2, Δy %3, %4°)")
                       .arg (loc.toString (dist, 'f', 2), loc.toString (std::abs (dx), 'f', 2), loc.toString (std::abs (dy), 'f', 2),
                             loc.toString (angle, 'f', 1)));
   }
}

// ------------------------------------------------------------------------------------ drag & drop

void NestView::clearGhost ()
{
   if (ghost_) {
      scene_->removeItem (ghost_);
      delete ghost_;
      ghost_ = nullptr;
   }
   ghostPart_ = -1;
   ghostValid_ = false;
}

void NestView::dragEnterEvent (QDragEnterEvent *event)
{
   if (!layout_ || !editable_ || !provider_ || !event->mimeData ()->hasFormat (QLatin1String (kPartMime))) {
      event->ignore ();
      return;
   }
   const int row = event->mimeData ()->data (QLatin1String (kPartMime)).toInt ();
   const auto part = provider_ (row);
   if (!part) {
      event->ignore ();
      return;
   }
   clearGhost ();
   ghostPart_ = layout_->ensurePart (*part);
   const QColor fill = partColor (ghostPart_);
   QPen pen (Theme::colors ().accent, 2.0);
   pen.setCosmetic (true);
   ghost_ = scene_->addPath (toPath (layout_->shape (ghostPart_, 0.0)), pen, fill);
   ghost_->setOpacity (0.8);
   ghost_->setZValue (6);
   ghost_->setVisible (false);
   event->acceptProposedAction ();
}

void NestView::dragMoveEvent (QDragMoveEvent *event)
{
   if (!ghost_) {
      event->ignore ();
      return;
   }
   const QPointF p = mapToScene (event->pos ());
   // The cursor holds the part by the centre of its bounding box.
   const QRectF box = ghost_->path ().boundingRect ();
   int s = 0;
   Point pos {};
   ghostValid_ = candidate (ghostPart_, 0.0, p - box.center (), p, -1, s, pos);
   if (ghostValid_) {
      ghostSheet_ = s;
      ghostPos_ = pos;
      ghost_->setPos (scenePos (s, pos));
   }
   ghost_->setVisible (ghostValid_);
   event->acceptProposedAction ();
}

void NestView::dragLeaveEvent (QDragLeaveEvent *event)
{
   clearGhost ();
   event->accept ();
}

void NestView::dropEvent (QDropEvent *event)
{
   if (!ghost_) {
      event->ignore ();
      return;
   }
   const bool ok = ghostValid_;
   const int part = ghostPart_;
   const int sheet = ghostSheet_;
   const Point pos = ghostPos_;
   clearGhost ();
   if (!ok) {
      emit message (tr8 ("There is no room for that part there."));
      event->ignore ();
      return;
   }
   selected_ = layout_->addItem (part, 0.0, sheet, pos);
   render ();
   setFocus ();
   emit selectionChanged (selected_);
   emit layoutEdited ();
   event->acceptProposedAction ();
}

// ---------------------------------------------------------------------------- machine and effects


void NestView::setMachineKind (int kind)
{
   kind_ = std::clamp (kind, 0, 6);
   if (simulating ()) {
      const double t = simTime_;
      clearSimulation ();
      setSimulationTime (t); // rebuilt with the new look
   }
}

QRectF NestView::sheetRect (int sheet) const
{
   if (!layout_) {
      return QRectF ();
   }
   const nestalis::Box box = layout_->sheetBox ();
   return QRectF (box.min_x * kInv, box.min_y * kInv, (box.max_x - box.min_x) * kInv, (box.max_y - box.min_y) * kInv)
         .translated (sheetOrigin (sheet));
}

void NestView::setMachineVisible (bool on)
{
   showMachine_ = on;
   if (!on) {
      for (QGraphicsItem *item : machineStatic_) {
         delete item;
      }
      machineStatic_.clear ();
      delete gantry_;
      delete carriage_;
      gantry_ = nullptr;
      carriage_ = nullptr;
      machineSheet_ = -1;
   } else if (simulating ()) {
      placeMachine ();
   }
   if (simulating ()) {
      frameCamera (true);
   }
}

void NestView::setSimulationCamera (Camera camera)
{
   camera_ = camera;
   if (simulating ()) {
      frameCamera (true);
   }
}

void NestView::buildMachine ()
{
   for (QGraphicsItem *item : machineStatic_) {
      delete item;
   }
   machineStatic_.clear ();
   delete gantry_;
   delete carriage_;
   gantry_ = nullptr;
   carriage_ = nullptr;
   machineSheet_ = simSheet_;
   if (simSheet_ < 0) {
      return;
   }

   const QRectF r = sheetRect (simSheet_);
   const double u = std::max (r.width (), r.height ()) / 1000.0; // sizes are for a 1 m sheet
   const bool dark = Theme::isDark ();
   const QColor frame = dark ? QColor (28, 32, 38) : QColor (196, 201, 209);
   const QColor frameEdge = dark ? QColor (58, 64, 74) : QColor (150, 157, 168);
   const QColor steelLight = dark ? QColor (168, 176, 188) : QColor (226, 230, 236);
   const QColor steelDark = dark ? QColor (92, 100, 112) : QColor (140, 148, 160);
   QPen edge (frameEdge);
   edge.setCosmetic (true);
   edge.setWidthF (1.0);
   auto keep = [&] (QGraphicsItem *item, double z) {
      item->setZValue (z);
      item->setAcceptedMouseButtons (Qt::NoButton);
      machineStatic_.push_back (item);
   };
   auto steel = [&] (const QRectF &rect, Qt::Orientation across) {
      QLinearGradient g (across == Qt::Vertical ? rect.topLeft () : rect.topLeft (),
                         across == Qt::Vertical ? rect.bottomLeft () : rect.topRight ());
      g.setColorAt (0.0, steelDark);
      g.setColorAt (0.35, steelLight);
      g.setColorAt (1.0, steelDark);
      return QBrush (g);
   };

   // Bed under the sheet, with its slats showing round the edges.
   QPainterPath bed;
   bed.addRoundedRect (r.adjusted (-22 * u, -22 * u, 22 * u, 22 * u), 8 * u, 8 * u);
   keep (scene_->addPath (bed, edge, frame), -6);
   QPainterPath slats;
   for (double x = r.left () - 10 * u; x <= r.right () + 10 * u; x += 25 * u) {
      slats.moveTo (x, r.top () - 18 * u);
      slats.lineTo (x, r.bottom () + 18 * u);
   }
   QPen slatPen (frameEdge);
   slatPen.setCosmetic (true);
   keep (scene_->addPath (slats, slatPen), -5);

   // Rails along X, above and below the bed, with their end stops.
   for (double y : {r.top () - 52 * u, r.bottom () + 30 * u}) {
      const QRectF rail (r.left () - 45 * u, y, r.width () + 90 * u, 22 * u);
      keep (scene_->addRect (rail, edge, steel (rail, Qt::Vertical)), -4);
      for (double x : {rail.left () - 8 * u, rail.right ()}) {
         keep (scene_->addRect (QRectF (x, y - 4 * u, 8 * u, 30 * u), edge, frameEdge), -4);
      }
   }

   // Gantry: the beam across the sheet and a truck on each rail. It moves along X.
   const QRectF beam (-14 * u, r.top () - 66 * u, 28 * u, r.height () + 132 * u);
   auto *gantry = new QGraphicsRectItem (beam);
   gantry->setBrush (steel (beam, Qt::Horizontal));
   gantry->setPen (edge);
   auto *shadow = new QGraphicsRectItem (beam.translated (7 * u, 7 * u), gantry);
   shadow->setBrush (QColor (0, 0, 0, dark ? 110 : 60));
   shadow->setPen (Qt::NoPen);
   shadow->setFlag (QGraphicsItem::ItemStacksBehindParent, true);
   const QColor truck = dark ? QColor (52, 58, 68) : QColor (88, 96, 110);
   for (double y : {r.top () - 60 * u, r.bottom () + 24 * u}) {
      auto *t = new QGraphicsRectItem (QRectF (-30 * u, y, 60 * u, 36 * u), gantry);
      t->setBrush (truck);
      t->setPen (edge);
   }
   auto *brand = new QGraphicsSimpleTextItem (QStringLiteral ("NESTALIS"), gantry);
   QFont f = font ();
   f.setBold (true);
   f.setLetterSpacing (QFont::AbsoluteSpacing, 3);
   brand->setFont (f);
   brand->setBrush (QColor (255, 255, 255, dark ? 150 : 210));
   const QRectF tb = brand->boundingRect ();
   const double ts = 16.0 * u / tb.height ();
   brand->setTransform (QTransform ().translate (-8 * u, r.top () + r.height () * 0.5 + tb.width () * ts * 0.5).rotate (-90).scale (ts, ts));
   gantry->setZValue (20);
   gantry->setOpacity (0.84); // the parts under it stay readable
   gantry->setAcceptedMouseButtons (Qt::NoButton);
   scene_->addItem (gantry);
   gantry_ = gantry;

   // Carriage on the beam, with the nozzle. It moves along Y with the head.
   QPainterPath body;
   body.addRoundedRect (QRectF (-28 * u, -34 * u, 56 * u, 68 * u), 7 * u, 7 * u);
   auto *carriage = new QGraphicsPathItem (body);
   QLinearGradient g (-28 * u, 0, 28 * u, 0);
   g.setColorAt (0.0, dark ? QColor (40, 46, 56) : QColor (70, 78, 92));
   g.setColorAt (0.5, dark ? QColor (74, 82, 96) : QColor (110, 120, 136));
   g.setColorAt (1.0, dark ? QColor (40, 46, 56) : QColor (70, 78, 92));
   carriage->setBrush (g);
   carriage->setPen (edge);
   auto *stripe = new QGraphicsRectItem (QRectF (-28 * u, -34 * u, 56 * u, 9 * u), carriage);
   // The colour band tells the kind of machine at a glance.
   static const QColor bands[] = {Theme::colors ().accent, QColor (222, 74, 62), QColor (92, 150, 255), QColor (240, 140, 40),
                                  QColor (56, 190, 232), QColor (196, 146, 82), QColor (150, 160, 176)};
   stripe->setBrush (kind_ == 0 ? Theme::colors ().accent : bands[std::clamp (kind_, 0, 6)]);
   stripe->setPen (Qt::NoPen);
   auto *nozzle = new QGraphicsEllipseItem (QRectF (-11 * u, -11 * u, 22 * u, 22 * u), carriage);
   nozzle->setBrush (QColor (20, 22, 26));
   nozzle->setPen (QPen (QColor (200, 170, 90), 0));
   auto *carriageShadow = new QGraphicsPathItem (body.translated (6 * u, 6 * u), carriage);
   carriageShadow->setBrush (QColor (0, 0, 0, dark ? 110 : 60));
   carriageShadow->setPen (Qt::NoPen);
   carriageShadow->setFlag (QGraphicsItem::ItemStacksBehindParent, true);
   carriage->setZValue (21);
   carriage->setOpacity (0.9);
   carriage->setAcceptedMouseButtons (Qt::NoButton);
   scene_->addItem (carriage);
   carriage_ = carriage;
}

void NestView::placeMachine ()
{
   if (simSheet_ < 0) {
      return;
   }
   if (machineSheet_ != simSheet_ || !gantry_) {
      buildMachine (); // the sheet changed: the machine moves to the next one
   }
   if (!gantry_ || !carriage_) {
      return;
   }
   gantry_->setPos (simHeadPos_.x (), 0.0);
   carriage_->setPos (simHeadPos_);
}

void NestView::frameCamera (bool force)
{
   if (simSheet_ < 0) {
      return;
   }
   const QRectF r = sheetRect (simSheet_);
   const double u = std::max (r.width (), r.height ()) / 1000.0;
   switch (camera_) {
   case Camera::AllSheets:
      if (force) {
         fitAll ();
      }
      break;
   case Camera::CurrentSheet:
      if (force || framedSheet_ != simSheet_) {
         fitInView (r.adjusted (-70 * u, -100 * u, 70 * u, 100 * u), Qt::KeepAspectRatio);
         userZoomed_ = true;
         fitSheetLabels ();
      }
      break;
   case Camera::FollowHead:
      if (force || framedSheet_ < 0) {
         const double k = viewport ()->width () / (340.0 * u);
         resetTransform ();
         scale (k, k);
         userZoomed_ = true;
         fitSheetLabels ();
      }
      centerOn (simHeadPos_);
      break;
   }
   framedSheet_ = simSheet_;
}

void NestView::animateEffects (double dt, bool playing)
{
   if (!simulating () || !sparksItem_) {
      return;
   }
   dt = std::clamp (dt, 0.0, 0.1);
   std::minstd_rand rng (sparkSeed_);
   std::uniform_real_distribution<double> unit (0.0, 1.0);
   const double zoom = std::max (1e-9, transform ().m11 ()); // pixels per mm
   const bool piercing = simHeadKind_ == CutStep::Pierce;
   const bool cutting = playing && (simHeadKind_ == CutStep::Cut || piercing);
   const Effect &fx = effectFor (kind_);
   if (tool_ && fx.tool == 1 && playing && simHeadKind_ != CutStep::Rapid && simHeadKind_ >= 0) {
      toolAngle_ = std::fmod (toolAngle_ + 1440.0 * dt, 360.0); // the bit spins while it is in the material
      tool_->setRotation (toolAngle_);
   }

   if (cutting && fx.rate > 0.0) {
      // A burst while piercing, a steady spray while cutting. Speeds are in pixels, so the sparks
      // look the same whether the view shows one sheet or all of them.
      const double rate = piercing ? fx.pierceRate : fx.rate;
      int n = static_cast<int> (rate * dt);
      if (unit (rng) < rate * dt - n) {
         ++n;
      }
      for (int i = 0; i < n && sparks_.size () < 600; ++i) {
         const double a = unit (rng) * 6.283185307179586;
         const double speed = (fx.speedMin + (fx.speedMax - fx.speedMin) * unit (rng)) * (piercing ? 1.3 : 1.0) / zoom;
         const double jitter = 2.0 / zoom;
         sparks_.push_back (Spark {simHeadPos_ + QPointF ((unit (rng) - 0.5) * jitter, (unit (rng) - 0.5) * jitter),
                                   QPointF (std::cos (a) * speed, std::sin (a) * speed), 0.0, fx.lifeMin + (fx.lifeMax - fx.lifeMin) * unit (rng)});
      }
   }
   const double drag = std::pow (0.08, dt);
   QPainterPath hot, embers;
   std::vector<Spark> alive;
   alive.reserve (sparks_.size ());
   for (Spark sp : sparks_) {
      sp.age += dt;
      if (sp.age >= sp.life) {
         continue;
      }
      sp.pos += sp.vel * dt;
      sp.vel *= drag;
      QPainterPath &path = sp.age < 0.45 * sp.life ? hot : embers;
      path.moveTo (sp.pos);
      path.lineTo (sp.pos - sp.vel * std::max (0.004, fx.streak));
      alive.push_back (sp);
   }
   sparks_.swap (alive);
   sparksItem_->setPath (hot);
   embersItem_->setPath (embers);

   // The beam flickers; piercing glows brighter.
   if (simGlow_) {
      // Oxy-fuel pre-heats slowly: its flame swells and breathes while it pierces.
      const double swell = kind_ == 3 && piercing ? 1.6 + 0.35 * std::sin (simTime_ * 2.0) : (piercing ? 1.7 : 1.0);
      flicker_ = cutting ? swell * (0.85 + 0.3 * unit (rng)) : 1.0;
      simGlow_->setScale (flicker_);
   }
   sparkSeed_ = static_cast<unsigned> (rng ());
}

void NestView::setLabelsVisible (bool on)
{
   showLabels_ = on;
   for (int i = 0; i < static_cast<int> (items_.size ()); ++i) {
      styleItem (i);
   }
}
