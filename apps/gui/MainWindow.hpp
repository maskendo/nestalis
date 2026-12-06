#pragma once
#include "JobLog.hpp"
#include "MachineDialog.hpp"
#include "Project.hpp"
#include "nestalis/PostProcessor.hpp"
#include "ManualLayout.hpp"
#include "Theme.hpp"
#include "nestalis/CutPlan.hpp"
#include "nestalis/NestingSolver.hpp"

#include <QElapsedTimer>
#include <QMainWindow>

#include <optional>
#include <unordered_map>
#include <vector>

class NestJob;
class NestView;
class QAction;
class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QProgressBar;
class QPushButton;
class QDragEnterEvent;
class QDropEvent;
class QFrame;
class Ribbon;
class QShortcut;
class QSlider;
class QSpinBox;
class QStackedWidget;
class QTableWidget;
class QTimer;
class QToolButton;
class QScrollArea;
class QMenu;
class ToggleSwitch;

/**
 * Main window, organised as the workflow reads from left to right:
 *
 *   Parts (left)  ->  the sheet with the layout (centre)  ->  Sheet, Placement, Result and Cut (right)
 *
 * There is a single layout on screen (a ManualLayout). The automatic nester replaces it; manual
 * mode edits it in place. Switching modes never loses work and the sheet settings apply to both.
 */
class MainWindow : public QMainWindow
{
   Q_OBJECT

public:
   explicit MainWindow (QWidget *parent = nullptr);
   ~MainWindow () override;

   /// Loads the parts of an SVG or DXF file, or opens a project (.nestalis). Returns false (and
   /// tells the user) on failure.
   bool loadSvgFile (const QString &path);

   /// Projects: everything (parts, sheet, layout, machine) in one file.
   bool saveProject (const QString &path);
   bool openProject (const QString &path);
   /// Empties the parts list and the sheets (asks first if there are unsaved changes, unless `force`).
   bool newProject (bool force = false);
   QString projectPath () const { return projectPath_; }
   /// Changed since it was opened or saved?
   bool isModified () const;

   /// Autosave: every minute, while there are unsaved changes, a copy goes to a recovery file
   /// that a clean exit removes. If it is still there at start, Nestalis did not close well.
   static QString recoveryPath ();
   void autosave ();
   /// Off for a run from the command line: it must not leave a "recover your work" behind.
   void setAutosaveEnabled (bool on);
   /// Offers to recover the work left by a crash (asks; for start-up).
   void checkRecovery ();
   /// Loads the recovery file, unsaved and under its original name. False if there is none.
   bool recover ();
   static void discardRecovery ();

   /// Parts list with quantities, sizes, weight and costs, for a spreadsheet (CSV, UTF-8; ';'
   /// and decimal comma where the locale uses a comma).
   bool exportCsv (const QString &path);

   /// Loads the built-in example (hundreds of pieces of many sizes). The quantity of every part
   /// is multiplied by @p multiplier.
   void loadDemo (int multiplier = 1);
   /// Kinds of part in the list, and units in all.
   int partTypes () const { return static_cast<int> (parts_.size ()); }
   int units () const { return totalCopies (); } ///< copies of all the parts of the list
   /// Shows only the parts of the list whose name has @p text (as typing in the search box).
   void setPartsFilter (const QString &text);
   /// Rows of the list shown now (after the search).
   int visibleParts () const;
   /// The angles a part of the list may take (empty: those of the job): {0, 180} keeps the
   /// grain direction, {0} keeps it as drawn.
   void setPartRotations (int row, const std::vector<double> &angles);
   /// Filler part (Part::filler): nested only into the space the other parts leave.
   void setPartFiller (int row, bool filler);
   /// Urgent part (Part::urgent): nested first, on the first sheets.
   void setPartUrgent (int row, bool urgent);
   const std::vector<nestalis::Part> &partList () const { return parts_; }
   /// "  ·  ↔ laminado", "  ·  sin girar" or nothing, for the list.
   static QString rotationText (const nestalis::Part &part);
   /// Documents › Nestalis › Examples, with the examples that come with the program (copied
   /// there if they are missing).
   static QString examplesFolder ();
   /// The Abrir dialog, starting in `folder`.
   void openFrom (const QString &folder);

   /// Starts automatic nesting with the current parameters (no confirmation asked).
   void startNesting ();

   /// Sets the optimisation time (seconds; 0 = single quick pass).
   void setOptimiseSeconds (int seconds);
   /// Spacing between parts (mm), as typed in the Sheet block.
   void setSpacing (double mm);
   void setSheetSize (double width, double height); ///< mm
   /// Zones of the sheet where no part may go (clamps, a defect, a corner already used): mm from
   /// the sheet's top-left corner, the same on every sheet. They become holes of the sheet.
   const std::vector<QRectF> &sheetZones () const { return zones_; }
   void setSheetZones (const std::vector<QRectF> &zones);
   /// Opens the dialog to draw or type them.
   void showSheetZones ();
   void setMargin (double mm);
   double spacing () const;

   /// Saves the parts list (shapes, names and quantities) as an SVG file.
   bool saveParts (const QString &path) const;

   /**
    * Fills the free room of a sheet with copies of the part in list row `row` (manual mode).
    * `sheet` -1: the sheet of the part selected on the view, or else the last sheet.
    * Returns the copies added.
    */
   int fillSheet (int row, int sheet = -1);
   /// Takes every part off the sheets (un-nests): one empty sheet, the part list as it is. It is
   /// one step of undo. Returns how many placed parts were taken off.
   int clearSheets ();
   /// Shows or hides the result report over the view.
   void showReport (bool on);
   /// The sheets to try the job on (Compare sheet formats): what the stock has of the job's
   /// material, the current size if it is no commercial format, and the commercial formats.
   std::vector<struct SheetCandidate> sheetCandidates () const;
   /// Takes a candidate's size (and, from the stock, its material) and nests again.
   void useSheetCandidate (const struct SheetCandidate &candidate);
   /// Opens Compare sheet formats.
   void compareSheets ();
   /// The card of a part of the list: its figures and how many fit on one sheet.
   void showPartInfo (int row);
   /// "Check the parts": what may not cut well in each part; @p row is shown first (-1: the worst).
   void showPartCheck (int row = -1);
   /// The rows of the check: every part with the material, the machine and the sheet of the job.
   std::vector<struct PartCheckRow> partCheckRows () const;
   /// The line under the list: kinds, copies and how many parts the check has something to say about.
   QString partsSummaryText () const;
   struct PartInfoInput partInfoInput (int row) const;

   /// Adds parts to the list (merging with the ones already there), as an import does.
   void addParts (std::vector<nestalis::Part> parts, const QString &sourceName);

   /// Opens a part of the list in the editor.
   void editPart (int row);
   /// Adds the mirror image of a part of the list (left and right hand of the same bracket).
   /// Returns the row of the new part, or -1.
   int addMirroredPart (int row);
   /// Loads a list of parts (CSV: file, quantity, name), as an ERP or a CAD bill of materials
   /// gives it. The files are found next to the list. What could not be loaded goes to
   /// @p problems (and, without it, to a message). Returns false if nothing was added.
   bool loadPartList (const QString &path, QStringList *problems = nullptr);
   /// Multiplies the quantity of every part of the list (several units of a whole assembly).
   void multiplyQuantities (int factor);

   /// Saves the layout on screen as an SVG file.
   bool exportSvg (const QString &path);

   /// Writes the layout on screen as a DXF drawing (sheets side by side, one layer per kind of line).
   bool exportDxf (const QString &path);
   /// Writes the work sheet for the operator (A4 landscape PDF): job, machine, sheets, parts and
   /// one page per sheet with the drawing, the pierce points and a check list.
   bool exportWorkSheet (const QString &path);
   /// The bending sheet of the parts that bend; false when none bends or it cannot be written.
   bool exportBendSheet (const QString &path);
   /// After an update, once: this version's changes (Help › What's new).
   void showWhatsNewIfUpdated ();
   /// The job open, in a few lines without names (machine, sheet, parts), for a problem report.
   QString reportContext () const;
   /// A dimensioned drawing of each part of the list (or only @p row's), with a title block.
   bool exportPartDrawings (const QString &path, int row = -1);
   /// The parts of the list, flat, in a DXF: bend lines on the layers of their angles.
   bool exportFlatPatterns (const QString &path);
   /// Production: sheet @p sheet marked as cut (or not). When all are, the job goes into the log.
   void setSheetCut (int sheet, bool cut);
   void setAllSheetsCut (bool cut);
   /// Marks the first sheet not cut yet; false when all are.
   bool markNextSheetCut ();
   int sheetsCut () const;
   const std::vector<bool> &cutSheets () const { return cutSheets_; }
   /// Sticker labels with barcodes (A4, 3 x 8 of 70 x 37 mm): one per unit cut, or one per kind.
   bool exportLabels (const QString &path, bool perPiece);
   /// Writes the quote of the layout on screen as PDF, with the last material and margin used.
   bool exportQuotePdf (const QString &path);

   /// Undo and redo of changes to the layout on screen (placing, nesting, sheet...).
   void undo ();
   void redo ();
   bool canUndo () const { return !undo_.empty (); }
   bool canRedo () const { return !redo_.empty (); }

   /// Draws the reusable remnant of each sheet and adds the line that separates it to the cut.
   void setRemnantCut (bool on);
   /// Chops the skeleton into pieces of @p step mm after the parts (0 or less: whole).
   void setSkeletonCut (bool on, double step = 0.0);
   bool skeletonCut () const { return skeleton_; }
   double skeletonStep () const { return skeletonStep_; }
   bool remnantCut () const { return remnant_; }

   /// Engraves the number of each part (as on the work sheet and the labels) before cutting.
   void setMarkNumbers (bool on);
   bool markNumbers () const { return mark_; }

   /// The job on screen on every machine of the list (and the one in use), as compared by
   /// "Compare machines". The user's micro-joint and engraving settings are kept for all.
   std::vector<struct MachineResult> compareMachines () const;
   /// Machine time of the whole job, sheet changes included (seconds).
   double jobSeconds () const { return jobSeconds_; }
   /// How many of the first sheets the urgent parts take (0: none placed).
   int urgentSheets () const;

   /// Common-line cutting: edges shared by two parts (one kerf apart) are cut once.
   void setCommonLine (bool on);
   /// The head shield (HeadShield.hpp): keep the head away from pieces that may tip.
   void setHeadShield (bool on);
   bool headShield () const { return headShield_; }
   /// Its settings (the slats of the table, the clearance...), with a count of what may tip.
   void showShieldSettings ();
   bool commonLine () const { return commonLine_; }

   /// Cutting order: 0 nearest first, 1 in columns from the left, 2 spreading the heat.
   void setCutOrder (int order);
   int cutOrder () const;

   /// Writes the name of each part on the sheets.
   void setLabelsVisible (bool on);

   /// Writes the cutting programme (G-code) of the layout on screen.
   bool exportGcode (const QString &path);
   /// The postprocessor of the machine in use.
   nestalis::PostProcessor currentPost () const;
   /// The job's program(s) with a postprocessor: one, or one per sheet ("_chapa2"...) when the
   /// postprocessor wants it. Each: suffix for the file name and the text.
   std::vector<std::pair<QString, QByteArray>> programs (const nestalis::PostProcessor &post) const;
   /// Opens the postprocessors (Cut › Postprocessors).
   void showPostprocessors ();
   /// The connection with the real machine (Cut › Connect to the machine).
   class ConnectionDialog *showConnection ();
   class GrblLink *machineLink () const { return link_; }
   /// Writes the job's programs into a folder (the machine's): the files written.
   QStringList writeProgramsTo (const QString &folder, QString *error);
   /// The CNC program viewer (Cut › CNC program viewer), with the job's program if it is
   /// empty; or with a file.
   class ProgramViewer *showProgramViewer ();
   bool openProgram (const QString &path);
   /// Changes the language of the interface (on restarting Nestalis, which it offers to do).
   void setLanguage (const QString &code);
   /// The stock of sheets and remnants (Placement › Sheet and remnant stock).
   class StockDialog *showStock ();
   /// Takes the size of a sheet or remnant of the stock for the job (and its material).
   void useStockItem (const struct StockItem &item);
   /// The job log (File › Documents › Job log).
   class JobLogDialog *showJobLog ();
   /// The job's work order, customer, name... (File › Job details).
   const JobInfo &jobInfo () const { return jobInfo_; }
   void setJobInfo (const JobInfo &info);
   /// The job's name: its own, or the project file's, or "Untitled".
   QString jobName () const;
   /// The fields for the machine's program names: trabajo, ot, cliente, material, espesor...
   QHash<QString, QString> jobFields () const;
   /// The job's programs with their file names for the machine (template of the machine).
   std::vector<std::pair<QString, QByteArray>> namedPrograms (const nestalis::PostProcessor &post) const;
   /// Cut › Send to the machine: writes the job's programs (and the work sheet, if the machine
   /// wants it) into `folder`. Returns the files written; fails if one is there already and
   /// `overwrite` is false (`clash` then lists them).
   QStringList sendToMachine (const QString &folder, QString *error, bool overwrite, QStringList *clash = nullptr);
   /// A record of the current job for the log, going to `destination`.
   JobRecord jobRecord (const QString &destination, const QString &result) const;

   /// Cutting plan of the layout on screen, one per sheet (kept up to date).
   const std::vector<nestalis::CutSheetPlan> &cutPlan () const { return cutPlans_; }
   const MachineProfile &machine () const { return machine_; }
   void setMachine (const MachineProfile &machine);
   /// The job's material and thickness in the sheet card, as the settings have them.
   void showMaterial ();
   /// The machine's cutting table, for the job's material and thickness, on the machine.
   void applyCutTable ();
   void showCutTables ();
   QAction *helpAction () const { return helpAction_; }

   /// Shows or hides the cutting path on the sheets.
   void setCutPathVisible (bool on);
   /// Plays the cutting job on the sheets (the simulation bar appears under the view).
   void startSimulation ();
   void stopSimulation ();
   /// Moves the simulation to `seconds` from the start of the job (paused).
   void seekSimulation (double seconds);
   double simulationTime () const { return simNow_; }
   bool simulationPlaying () const { return simPlaying_; }
   /// Simulation speed, times real time (1 to 3000).
   /// Simulation speed relative to the machine: 1 is real time, 0.1 a tenth of it (slow
   /// motion), up to 3000. The user's choice is remembered for the next simulation.
   void setSimulationSpeed (double times);
   double simulationSpeed () const;
   /// Shows the panel with the settings of the simulation over the view.
   void showSimulationSettings (bool on);
   void setMachineVisible (bool on);
   /// 0 all sheets, 1 the sheet being cut, 2 follow the head.
   void setSimulationCamera (int camera);

protected:
   bool eventFilter (QObject *watched, QEvent *event) override;
   void placeReportPanel ();
   void updateReportBadge ();
   void closeEvent (QCloseEvent *event) override;
   void dragEnterEvent (QDragEnterEvent *event) override;
   void dropEvent (QDropEvent *event) override;

public:

   /// True if there are parts placed on the sheets.
   bool hasSolution () const;

   /// Switches between automatic nesting and manual placement ("modo mecanizado").
   void setManualMode (bool on);
   bool manualMode () const { return manualMode_; }

   /// The layout on screen.
   ManualLayout &manualLayout () { return layout_; }
   NestView *view () const { return view_; }

   /// Opens the command palette (Ctrl+K).
   void showCommandPalette ();
   /// Every keyboard shortcut, by menu, plus the keys of the view and the simulation (F1).
   void showShortcuts ();
   /// Text of the shortcuts window (for tests).
   QString shortcutsText () const;

   /// Switches the theme of the whole application and remembers the choice.
   void setTheme (Theme::Mode mode);

signals:
   void nestingFinished ();

private:
   // ---- construction
   QWidget *buildPartsPanel ();
   QWidget *buildWorkspace ();
   QWidget *buildSettingsPanel ();
   void buildMenus ();

   // ---- parts
   void refreshParts ();
   void updatePartButtons ();
   int selectedRow () const;
   int totalCopies () const;
   void onOpenSvg ();
   void onDrawPart ();
   void onRemoveSelected ();
   void onClearParts ();
   void onSaveParts ();
   void onPlaceSelected ();
   std::vector<double> allowedRotations () const;
   ProjectData projectData () const;
   QByteArray contentHash () const;
   void updateWindowTitle ();
   void addRecent (const QString &path);
   void fillRecentMenu ();
   bool loadProject (const QString &path, bool recovered);
   bool onSaveProject (bool askPath);
   /// Unsaved changes: asks to save them. False if the user cancels.
   bool maybeSave ();
   void showPartsMenu (const QPoint &pos);

   // ---- sheet
   nestalis::Bin currentBin () const;
   nestalis::NestConfig currentConfig () const;
   void onSheetChanged (bool resized);
   /// Fingerprint of everything the automatic nest depends on (to tell when it is out of date).
   QByteArray inputSignature () const;

   // ---- nesting
   void onNestClicked ();
   void onJobImproved (int generation);
   void onJobFinished ();
   void applyNest (const nestalis::Solution &solution, bool fit);
   void setBusy (bool busy);

   // ---- layout and result
   void onLayoutEdited ();
   void updateResultPanel ();
   void updateViewHeader ();
   void updateSelectionTools ();
   void onExport ();
   void onThemeChanged ();

   // ---- cutting
   void updateCutPanel ();
   void onMachineSettings ();
   void onMaterialChanged ();
   void onExportGcode ();
   void onSimulationTick ();
   void updateSimulationBar ();
   void fillSimulationSettings ();
   void onExportDxf ();
   void onQuote ();

   // ---- undo
   struct UndoState {
      ManualLayout::Snapshot layout;
      bool fromNest {false};
      bool editedByHand {false};
      bool nestCancelled {false};
      QByteArray nestSignature;
      std::vector<nestalis::Part> parts; ///< the list too: removing or changing parts can be undone
   };
   UndoState captureState () const;
   void applyState (const UndoState &state);
   /// Called after anything that may have changed the layout: keeps the undo history.
   void recordState ();
   void updateUndoActions ();
   Ribbon *buildRibbon ();
   void updateThemeAction ();
   void syncSheetFormat ();
   /// Per sheet: X (mm) of the line that leaves a reusable remnant, or -1.
   std::vector<double> remnantCuts () const;
public:
   /// The cutting plans of the sheets on screen with these settings (remnant line and engraving
   /// as chosen). `itemsOf` (optional): per sheet, the item of each part.
   std::vector<nestalis::CutSheetPlan> planFor (const nestalis::CutParams &params, std::vector<std::vector<int>> *itemsOf = nullptr) const;
   /// The job's program with @p post, read back and compared with the cutting plan (no job: 0 contours).
   nestalis::PostProcessor::Check checkPost (const nestalis::PostProcessor &post) const;
   /// The settings the plans use: the machine's, with the lead-in clamped to the spacing, the
   /// cutting order and common lines as chosen.
   nestalis::CutParams effectiveCutParams () const;
private:
   void onSimulationSettingEdited ();
   void placeSimulationPanel ();

   // ---- data
   std::vector<nestalis::Part> parts_;
   std::vector<QRectF> zones_; ///< see sheetZones ()
   ManualLayout layout_;
   bool manualMode_ {false};
   bool fromNest_ {false}; ///< the layout was made by the automatic nester...
   bool editedByHand_ {false}; ///< ...and then changed by hand
   QByteArray nestSignature_; ///< inputs of the last automatic nest
   QByteArray pendingSignature_; ///< inputs of the nest running now
   QString nestNote_; ///< time and layouts tried by the last nest
   bool nestCancelled_ {false};
   double firstUsed_ {-1.0}; ///< used length of the first layout of the running nest
   int firstBins_ {0};

   NestJob *job_ {nullptr};
   bool optimising_ {false};
   QElapsedTimer optimiseClock_;

   // ---- parts panel
   QLabel *partsSummary_ {nullptr};
   QToolButton *partsMore_ {nullptr};
   QPushButton *openButton_ {nullptr};
   QPushButton *drawButton_ {nullptr};
   QPushButton *libraryButton_ {nullptr};
   QToolButton *addButton_ {nullptr}; ///< "Add" in the title of the parts: every way of adding parts
   QMenu *addMenu_ {nullptr};
   QAction *importListAction_ {nullptr};
   QScrollArea *settingsScroll_ {nullptr};
   QToolButton *exportMenuButton_ {nullptr};
   /// The result in words, unfolding over the view from the bar of figures (F7).
   QPushButton *reportButton_ {nullptr};
   QLabel *reportSubtitle_ {nullptr};
   QLabel *reportIcon_ {nullptr};
   QLabel *reportChevron_ {nullptr};
   QFrame *reportPanel_ {nullptr};
   QWidget *reportBody_ {nullptr};
   QAction *reportAction_ {nullptr};
   /// The options of the cut as chips (step 4), joined to their actions.
   QToolButton *routeChip_ {nullptr};
   QToolButton *remnantChip_ {nullptr};
   QToolButton *markChip_ {nullptr};
   QToolButton *bendChip_ {nullptr};
   QToolButton *commonChip_ {nullptr};
   QToolButton *shieldChip_ {nullptr};
   QStackedWidget *partsStack_ {nullptr};
   QLineEdit *partsFilter_ {nullptr}; ///< finds a part in a long list
   void applyPartsFilter ();
   QLabel *emptyIcon_ {nullptr};
   QTableWidget *table_ {nullptr};
   QLabel *dragHint_ {nullptr};
   QPushButton *editButton_ {nullptr};
   QPushButton *removeButton_ {nullptr};
   QPushButton *placeButton_ {nullptr};

   // ---- workspace
   NestView *view_ {nullptr};
   QLabel *viewTitle_ {nullptr};
   QLabel *viewSubtitle_ {nullptr};
   QWidget *selectionTools_ {nullptr};
   QLabel *selectionName_ {nullptr};
   QLabel *coords_ {nullptr};

   // ---- settings panel
   QWidget *sheetCard_ {nullptr};
   QComboBox *sheetFormat_ {nullptr};
   QComboBox *material_ {nullptr};
   QDoubleSpinBox *thickness_ {nullptr};
   QLabel *cutTableInfo_ {nullptr};
   QAction *cutTablesAction_ {nullptr};
   QAction *helpAction_ {nullptr};
   QFrame *welcome_ {nullptr};
   void buildWelcome ();
   void placeWelcome ();
   QDoubleSpinBox *sheetWidth_ {nullptr};
   QDoubleSpinBox *sheetHeight_ {nullptr};
   QDoubleSpinBox *spacing_ {nullptr};
   QDoubleSpinBox *margin_ {nullptr};
   QToolButton *autoTab_ {nullptr};
   QToolButton *manualTab_ {nullptr};
   QStackedWidget *modeStack_ {nullptr};
   QComboBox *rotations_ {nullptr};
   QSpinBox *optimise_ {nullptr};
   QPushButton *nestButton_ {nullptr};
   QProgressBar *progress_ {nullptr};
   ToggleSwitch *collision_ {nullptr};
   QLabel *collisionText_ {nullptr};
   QLabel *sheetCount_ {nullptr};
   QLabel *statPlaced_ {nullptr};
   QLabel *statSheets_ {nullptr};
   QLabel *statDensity_ {nullptr};
   QLabel *summary_ {nullptr};
   QLabel *statCutTime_ {nullptr};
   QLabel *statCutCost_ {nullptr};
   QLabel *statPierces_ {nullptr};
   QLabel *cutSummary_ {nullptr};
   QPushButton *simulateButton_ {nullptr};
   QPushButton *machineButton_ {nullptr};

   // ---- cutting
   MachineProfile machine_;
   std::vector<nestalis::CutSheetPlan> cutPlans_;
   QByteArray cutSignature_; ///< layout and machine the plan was made for
   QWidget *simBar_ {nullptr};
   QToolButton *simPlay_ {nullptr};
   QSlider *simSlider_ {nullptr};
   QLabel *simClock_ {nullptr};
   QSlider *simSpeed_ {nullptr};
   QToolButton *simSpeedLabel_ {nullptr}; ///< shows the speed; opens the menu of speeds
   QMenu *simSpeedMenu_ {nullptr};
   QLabel *simSheetLabel_ {nullptr};
   bool settingSpeed_ {false}; ///< set from code: not the user's choice
   double simSpeedExact_ {0.0}; ///< a speed set exactly (menu, key); 0 when the slider rules
   void rememberSpeed (const QString &value);
   QToolButton *simSettingsButton_ {nullptr};
   QFrame *simPanel_ {nullptr};
   QDoubleSpinBox *simFeed_ {nullptr};
   QDoubleSpinBox *simRapid_ {nullptr};
   QDoubleSpinBox *simPierce_ {nullptr};
   QDoubleSpinBox *simLeadIn_ {nullptr};
   ToggleSwitch *simMachine_ {nullptr};
   QComboBox *simCamera_ {nullptr};
   QLabel *simMachineName_ {nullptr};
   QByteArray cutLayoutKey_; ///< layout part of cutSignature_
   std::vector<std::vector<int>> cutItems_; ///< per sheet, the layout item of each part of its plan

   std::vector<UndoState> undo_;
   std::vector<UndoState> redo_;
   UndoState current_;
   bool haveCurrent_ {false};
   bool restoring_ {false};
   QAction *undoAction_ {nullptr};
   QAction *redoAction_ {nullptr};
   QPushButton *undoButton_ {nullptr};
   QPushButton *redoButton_ {nullptr};
   QAction *labelsAction_ {nullptr};
   QAction *measureAction_ {nullptr};
   QAction *remnantAction_ {nullptr};
   QAction *fillAction_ {nullptr};
   QAction *clearSheetsAction_ {nullptr};
   QAction *compareSheetsAction_ {nullptr};
   QAction *zonesAction_ {nullptr};
   QAction *partInfoAction_ {nullptr};
   QAction *checkAction_ {nullptr};
   int partsToCheck_ {0}; ///< parts the check has something to say about (warning or error)
   /// Marks the parts the check has something to say about (after the list, the sheet, the
   /// machine or the material change).
   void updatePartFlags ();
   /// The worst finding of the check per part (geometry + limits), so the list is not rechecked.
   mutable std::unordered_map<std::size_t, int> checkCache_;
   int partCheckSeverity (const nestalis::Part &part, const struct PartCheckRow &row) const;
   QPushButton *clearSheetsButton_ {nullptr};
   QAction *workshopAction_ {nullptr};
   QAction *bendSheetAction_ {nullptr};
   QAction *drawingsAction_ {nullptr};
   QAction *pressAction_ {nullptr};
   QAction *labelsPdfAction_ {nullptr};
   QAction *csvAction_ {nullptr};
   QTimer *autosaveTimer_ {nullptr};
   QAction *paletteAction_ {nullptr};
   QMenu *recentMenu_ {nullptr};
   QAction *newAction_ {nullptr};
   QAction *saveProjectAction_ {nullptr};
   QAction *saveAsAction_ {nullptr};
   QString projectPath_;
   QByteArray savedHash_; ///< content when last opened or saved
   bool remnant_ {false};
   /// The skeleton chopped up after the parts (CutPlanner::skeletonCuts), in pieces of this size.
   bool skeleton_ {false};
   double skeletonStep_ {300.0};
   QAction *skeletonAction_ {nullptr};
   QToolButton *skeletonChip_ {nullptr};
   bool mark_ {false};
   bool markBends_ {true}; ///< engrave the parts' bend and marking lines (Part::marks)
   QAction *markBendsAction_ {nullptr};
   bool commonLine_ {false};
   QAction *commonAction_ {nullptr};
   bool headShield_ {false};
   QAction *shieldAction_ {nullptr};
   QAction *shieldSettingsAction_ {nullptr};
   QAction *compareAction_ {nullptr};
   QAction *heatAction_ {nullptr};
   QAction *postAction_ {nullptr};
   QAction *connectAction_ {nullptr};
   class GrblLink *link_ {nullptr};
   class ConnectionDialog *connection_ {nullptr};
   class ProgramViewer *viewer_ {nullptr};
   JobInfo jobInfo_;
   QAction *jobInfoAction_ {nullptr};
   QAction *sendAction_ {nullptr};
   void onSendToMachine ();
   class JobLogDialog *jobLog_ {nullptr};
   class StockDialog *stock_ {nullptr};
   QAction *languageAction_ {nullptr};
   QAction *stockAction_ {nullptr};
   QAction *viewerAction_ {nullptr};
   QAction *openProgramAction_ {nullptr};
   QAction *logAction_ {nullptr};
   /// The job being streamed to the machine, logged when it ends.
   std::optional<JobRecord> streaming_;
   QLabel *machineStatus_ {nullptr};
   QTimer *machineUi_ {nullptr}; ///< coalesces the machine's progress into a few repaints a second
   QAction *quitAction_ {nullptr};
   QAction *shortcutsAction_ {nullptr};
   QAction *aboutAction_ {nullptr};
   QAction *whatsNewAction_ {nullptr};
   QAction *problemAction_ {nullptr};
   QAction *translateAction_ {nullptr};
   /// The menus in their final order, once every action exists (the simulation bar's too).
   void arrangeMenus ();
   QLabel *finishLabel_ {nullptr};
   double jobSeconds_ {0.0}; ///< whole job, sheet changes included
   void updateFinishTime ();
   QAction *dimsAction_ {nullptr};
   class QToolButton *heatButton_ {nullptr};
   QAction *markAction_ {nullptr};
   QComboBox *cutOrder_ {nullptr};
   /// Engraving strokes (mm, sheet coordinates) for the part numbers on one sheet.
   std::vector<std::vector<nestalis::CutPoint>> markStrokes (int sheet) const;
   /// The bend and marking lines of the parts on a sheet, in sheet mm.
   std::vector<std::vector<nestalis::CutPoint>> bendStrokes (int sheet) const;
   QPushButton *labelsButton_ {nullptr};
   QTimer *simTimer_ {nullptr};
   QElapsedTimer simFrame_;
   double simNow_ {0.0};
   bool simPlaying_ {false};
   std::vector<QShortcut *> simKeys_;

   // ---- menus
   QAction *autoAction_ {nullptr};
   QAction *manualAction_ {nullptr};
   QAction *darkAction_ {nullptr};
   QAction *lightAction_ {nullptr};
   QAction *editAction_ {nullptr};
   QAction *removeAction_ {nullptr};
   QAction *mirrorAction_ {nullptr};
   QAction *exportAction_ {nullptr};
   QAction *gcodeAction_ {nullptr};
   QAction *openAction_ {nullptr};
   QAction *saveAction_ {nullptr};
   QAction *dxfAction_ {nullptr};
   QAction *flatDxfAction_ {nullptr};
   QAction *nextCutAction_ {nullptr};
   QAction *noneCutAction_ {nullptr};
   std::vector<bool> cutSheets_; ///< production: the sheets already cut
   bool cutLogged_ {false}; ///< the job went into the log when its last sheet was marked
   void applyCutSheets (bool justMarked = false);
   void showSheetMenu (int sheet, const QPoint &global);
   QAction *quoteAction_ {nullptr};
   QAction *drawAction_ {nullptr};
   QAction *textAction_ {nullptr};
   QAction *libraryAction_ {nullptr};
   class TimeChart *timeChart_ {nullptr};
   QAction *imageAction_ {nullptr};
   QAction *bentAction_ {nullptr};
   QAction *clearAction_ {nullptr};
   QAction *nestAction_ {nullptr};
   QAction *fitAction_ {nullptr};
   QAction *machineAction_ {nullptr};
   QAction *themeAction_ {nullptr};
   Ribbon *ribbon_ {nullptr};
   QAction *routeAction_ {nullptr};
   QAction *simAction_ {nullptr};
};
