#pragma once
#include "PartLabel.hpp"
#include "nestalis/CutPlan.hpp"
#include "nestalis/NestingSolver.hpp"

#include <QColor>
#include <QGraphicsView>
#include <QPainterPath>

#include <functional>
#include <optional>
#include <map>
#include <vector>

class ManualLayout;
class QGraphicsEllipseItem;
class QGraphicsLineItem;
class QGraphicsPathItem;

/**
 * Zoomable, pannable view of the sheets and the parts placed on them.
 *
 * Scene coordinates are user units (mm), Y pointing down as in SVG, so parts are shown exactly
 * as drawn (never mirrored).
 *
 * The view always shows a ManualLayout (the layout on screen, whoever made it). When it is
 * editable (manual mode) parts are dragged in from the parts list, moved, rotated and removed
 * with the mouse and the keyboard. With collision on, a part being moved never overlaps another
 * one: it slides to the nearest valid position, which may be inside a hole of another part.
 */
class NestView : public QGraphicsView
{
   Q_OBJECT

public:
   /// MIME type of a part dragged from the parts list; the payload is its row number.
   static const char *const kPartMime;

   explicit NestView (QWidget *parent = nullptr);

   /// Layout to show (not owned). Call refresh() whenever it changes from outside.
   void setLayout (ManualLayout *layout);

   /// Manual mode: the layout can be edited with the mouse and the keyboard.
   void setEditable (bool on);
   bool editable () const { return editable_; }

   void setCollision (bool on) { collision_ = on; }
   bool collision () const { return collision_; }

   /// Gives the part of a row of the parts list, for drag and drop.
   void setPartProvider (std::function<std::optional<nestalis::Part> (int row)> provider) { provider_ = std::move (provider); }

   int selectedItem () const { return selected_; }
   /// Selects a placed part (manual mode), as a click on it does.
   void selectItem (int index) { select (index); }
   int conflictCount () const;

   /// Rotates the selected part a quarter turn (+1 clockwise, -1 anticlockwise).
   void rotateSelected (int direction);
   bool moveSelectedBy (double dx, double dy); ///< no message, no redraw
   /// Moves the selected part by (dx, dy) mm (Y down, as on screen), if it fits there.
   bool nudgeSelected (double dx, double dy);
   /// Pushes the selected part in a direction (-1, 0 or 1 on each axis) until it touches
   /// another part or the margin. Returns how far it went (mm).
   double pushSelected (int dirX, int dirY);
   void removeSelected ();
   /// Places a copy of `part` in the first free spot (opening a sheet if needed).
   void placePart (const nestalis::Part &part);
   /// Redraws the layout after it was changed from outside. With `fit`, also zooms to show it all.
   void refresh (bool fit = false);

   void fitAll ();
   /// Frames one sheet.
   void showSheet (int sheet);

   // ---- cutting path ------------------------------------------------------------------------

   /**
    * Cutting plan to show, one per sheet. `itemsOf[s][k]` is the layout item of the k-th part of
    * the plan of sheet s. Must match the layout on screen (call again after every change).
    */
   void setCutPlan (std::vector<nestalis::CutSheetPlan> plans, std::vector<std::vector<int>> itemsOf);
   /// Shows the cutting path on the sheets: cuts, travel with the head off (dashed) and pierces.
   void setCutPathVisible (bool on);
   bool cutPathVisible () const { return showCuts_; }

   /// Total time of the job (all sheets, one after the other), in seconds.
   double cutSeconds () const;
   /// Start time of each sheet in the job.
   const std::vector<double> &cutSheetStarts () const { return planStart_; }

   /**
    * Simulation: shows the job as it is at `seconds` from its start: what is already cut, the
    * cutting head, and the parts still to cut faded. Negative turns the simulation off.
    */
   void setSimulationTime (double seconds);
   bool simulating () const { return simTime_ >= 0.0; }

   /// Writes the name of each part on it (or its number in the list, if the name does not fit).
   void setLabelsVisible (bool on);
   /// Remnant lines: per sheet, the X (mm) where the reusable remnant starts, or < 0 for none.
   void setRemnants (std::vector<double> xs);
   /// Sheets already cut (index → true): drawn greyed with a «CUT» stamp.
   void setCutSheets (std::vector<bool> cut);
   const std::vector<bool> &cutSheets () const { return cutSheets_; }
   bool labelsVisible () const { return showLabels_; }

   /// Draws a cutting machine (bed, rails, gantry and head) on the sheet being cut.
   void setMachineVisible (bool on);
   bool machineVisible () const { return showMachine_; }

   /**
    * How the cutting looks: 0 fibre laser, 1 CO2 laser, 2 plasma, 3 oxy-fuel, 4 waterjet,
    * 5 router, 6 drag knife (the order of MachineKind).
    */
   void setMachineKind (int kind);

   /**
    * Measure tool: while it is on, two clicks measure the distance between two points, snapped to
    * the corners of the parts and the sheets (or to their edges). Esc or a third click starts over;
    * turning it off removes the dimension.
    */
   void setMeasuring (bool on);
   bool measuring () const { return measuring_; }
   /// The last measurement in mm (0 when there is none).
   double measuredDistance () const;

   /**
    * Heat map during the simulation: every millimetre cut (and every pierce) warms the sheet
    * around it, and the heat fades with time (half-life of about 20 s of machine time). Shows
    * where the sheet is hot and how the cutting order spreads the heat.
    */
   void setHeatVisible (bool on);
   bool heatVisible () const { return heatOn_; }
   /// The hottest cell now, in the units of the map (0 when there is no map).
   double heatPeak () const;

   /// Dimensions of the selected part: width, height, where it is from the sheet edges (machine
   /// X and Y, from the bottom-left corner) and the diameter of its round holes.
   void setDimensionsVisible (bool on);
   bool dimensionsVisible () const { return dimsOn_; }
   /// The texts of the dimensions shown now (for tests).
   QStringList dimensionTexts () const;

   /// Where the real machine is (connected machine): a marker on that sheet, in sheet mm.
   void setLiveHead (int sheet, const QPointF &mm, bool visible);
   bool liveHeadVisible () const { return live_; }

   /// What the view frames during the simulation.
   enum class Camera { AllSheets, CurrentSheet, FollowHead };
   void setSimulationCamera (Camera camera);
   Camera simulationCamera () const { return camera_; }

   /**
    * Real-time effects (sparks, flicker of the beam): call on every frame with the real time
    * elapsed. `playing` false lets the sparks die out.
    */
   void animateEffects (double realSeconds, bool playing);

   /// Colour used for a part (by index in the parts list).
   static QColor partColor (int partIndex);

   /// Polygon (outer + holes) as a painter path in user units.
   static QPainterPath toPath (const nestalis::Polygon &polygon);

signals:
   void mouseMoved (double xMm, double yMm, int sheet);
   /// The manual layout was changed by the user.
   void layoutEdited ();
   void selectionChanged (int item);
   void message (const QString &text);
   void measuringChanged (bool on);
   /// Right click on a sheet: what to do with it (mark it cut...), at @p global.
   void sheetMenuRequested (int sheet, const QPoint &global);

protected:
   void wheelEvent (QWheelEvent *event) override;
   void mousePressEvent (QMouseEvent *event) override;
   void mouseMoveEvent (QMouseEvent *event) override;
   void mouseReleaseEvent (QMouseEvent *event) override;
   void mouseDoubleClickEvent (QMouseEvent *event) override;
   void keyPressEvent (QKeyEvent *event) override;
   void resizeEvent (QResizeEvent *event) override;
   void dragEnterEvent (QDragEnterEvent *event) override;
   void dragMoveEvent (QDragMoveEvent *event) override;
   void dragLeaveEvent (QDragLeaveEvent *event) override;
   void dropEvent (QDropEvent *event) override;
   void contextMenuEvent (QContextMenuEvent *event) override;

private:
   void render ();
   void drawCutOverlay ();
   void clearSimulation ();
   void buildMachine ();
   void placeMachine ();
   void frameCamera (bool force);
   QRectF sheetRect (int sheet) const;
   bool planMatches () const;
   void addSheet (const nestalis::Bin &bin, double marginMm, const QPointF &origin, const QString &title);
   void updateSceneRect ();
   /// Columns of the sheet grid that show the sheets biggest in the current viewport.
   int bestColumns () const;
   QPointF sheetOrigin (int sheet) const;
   /// Sheet under (or nearest to) a scene point.
   int sheetAt (const QPointF &scene) const;
   int itemAt (const QPoint &viewPos) const;
   void styleItem (int index);
   void select (int index);
   struct SheetLabel {
      class QGraphicsSimpleTextItem *item;
      QString title;
      double widthMm;
   };
   std::vector<SheetLabel> sheetLabels_; ///< "Chapa 3 · 77 % · 49 pzs", shortened to the sheet's width
   void fitSheetLabel (const SheetLabel &label);
   void fitSheetLabels ();
   QString tooltipFor (int index) const;
   void clearGhost ();

   /// Where a part would go if its top-left (rotated shape origin) were dropped at `itemPos`,
   /// with the cursor at `cursor` choosing the sheet. False if it fits nowhere there.
   bool candidate (int part, double degrees, const QPointF &itemPos, const QPointF &cursor, int ignore, int &sheet,
                   nestalis::Point &pos) const;
   QPointF scenePos (int sheet, const nestalis::Point &pos) const;

   QGraphicsScene *scene_;
   double sheetPitch_ {0.0}; ///< Horizontal distance between the origins of neighbouring sheets.
   double sheetPitchY_ {0.0}; ///< Vertical distance between rows of sheets.
   double sheetWidth_ {0.0};
   double sheetHeight_ {0.0};
   int columns_ {1}; ///< Sheets are laid out in a grid with this many columns.
   bool userZoomed_ {false};

   ManualLayout *layout_ {nullptr};
   bool editable_ {false};
   bool collision_ {true};
   std::function<std::optional<nestalis::Part> (int)> provider_;
   std::vector<QGraphicsPathItem *> items_;
   std::vector<char> conflicts_;
   int selected_ {-1};

   int dragItem_ {-1};
   bool dragMoved_ {false};
   QPoint pressPos_;
   QPointF grabOffset_;
   int dragSheet_ {0};
   nestalis::Point dragPos_ {};

   // ---- cutting path
   std::vector<nestalis::CutSheetPlan> plans_;
   std::vector<std::vector<int>> planItems_;
   std::vector<double> planStart_; ///< start of each sheet in the job (s)
   std::vector<std::vector<double>> contourEnd_; ///< per sheet, when each contour is finished (s)
   bool showCuts_ {false};
   std::vector<QGraphicsItem *> overlay_; ///< static path items
   double simTime_ {-1.0};
   std::vector<QGraphicsPathItem *> simDone_; ///< per sheet: what is cut so far
   QGraphicsLineItem *simSegment_ {nullptr}; ///< segment being cut or travelled now
   QGraphicsEllipseItem *simHead_ {nullptr};
   QGraphicsEllipseItem *simGlow_ {nullptr};
   int simSheet_ {-1};
   size_t simStep_ {0}; ///< steps of simSheet_ already added to its path
   QPainterPath simPath_;
   std::vector<char> simCut_; ///< per layout item: already cut out
   QPointF simHeadPos_; ///< scene position of the head
   int simHeadKind_ {-1}; ///< CutStep::Kind of the step under way (-1: finished)

   bool showLabels_ {false};
   mutable std::map<std::pair<int, long>, LabelSpot> labelSpots_; ///< per part and rotation

   // ---- machine and effects
   bool showMachine_ {true};
   Camera camera_ {Camera::CurrentSheet};
   int machineSheet_ {-1}; ///< sheet the machine is drawn around
   int framedSheet_ {-1}; ///< sheet the camera last framed
   std::vector<QGraphicsItem *> machineStatic_; ///< bed and rails
   QGraphicsItem *gantry_ {nullptr};
   QGraphicsItem *carriage_ {nullptr};
   QGraphicsPathItem *sparksItem_ {nullptr};
   QGraphicsPathItem *embersItem_ {nullptr};
   struct Spark {
      QPointF pos; ///< scene units (mm)
      QPointF vel; ///< mm per second (set from a speed in pixels, so they look alike at any zoom)
      double age;
      double life;
   };
   std::vector<Spark> sparks_;
   unsigned sparkSeed_ {12345u};
   double flicker_ {0.0};
   // Measure tool. Points are kept per sheet, so they stay put when the sheets are laid out again.
   struct MeasurePoint {
      int sheet {-1};
      QPointF local; ///< mm on that sheet
      bool valid () const { return sheet >= 0; }
   };
   MeasurePoint snapPoint (const QPoint &viewPos, int *kind) const;
   QPointF measureScene (const MeasurePoint &p) const;
   void drawMeasure ();
   bool measuring_ {false};
   MeasurePoint measureA_, measureB_, measureHover_;
   int hoverSnap_ {0}; ///< 0 free, 1 corner, 2 edge
   std::vector<QGraphicsItem *> measureItems_;
   // Heat map of the sheet being cut.
   void updateHeat (int sheet, double local);
   void depositHeat (const nestalis::CutPoint &a, const nestalis::CutPoint &b, double amount);
   bool heatOn_ {false};
   void drawLiveHead ();
   bool live_ {false};
   int liveSheet_ {0};
   QPointF livePos_;
   QGraphicsItem *liveItem_ {nullptr};
   void drawDimensions ();
   bool dimsOn_ {true};
   std::vector<QGraphicsItem *> dimItems_;
   QStringList dimTexts_;
   std::vector<float> heat_;
   int heatW_ {0}, heatH_ {0};
   double heatCell_ {10.0}; ///< mm
   int heatSheet_ {-1};
   double heatTime_ {0.0};
   size_t heatStep_ {0};
   QGraphicsPixmapItem *heatItem_ {nullptr};
   void drawRemnants ();
   void drawCutSheets ();
   std::vector<bool> cutSheets_;
   std::vector<QGraphicsItem *> cutItems_;
   std::vector<double> remnants_;
   std::vector<QGraphicsItem *> remnantItems_;
   int kind_ {0};
   double toolAngle_ {0.0}; ///< spinning router bit, oscillating knife
   QGraphicsPathItem *tool_ {nullptr}; ///< router bit or knife blade, drawn at the head
   QPointF lastHead_;

   QGraphicsPathItem *ghost_ {nullptr};
   int ghostPart_ {-1};
   bool ghostValid_ {false};
   int ghostSheet_ {0};
   nestalis::Point ghostPos_ {};
};
