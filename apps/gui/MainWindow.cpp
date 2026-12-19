#include "MainWindow.hpp"
#include "FileDialogs.hpp"
#include "I18n.hpp"
#include "DecimalSpinBox.hpp"

#include "NestJob.hpp"
#include "NestView.hpp"
#include "nestalis/Placement.hpp"
#include "PartEditor.hpp"
#include "PartIo.hpp"
#include "PartLabel.hpp"
#include "PartLibrary.hpp"
#include "MachineCompare.hpp"
#include "PostDialog.hpp"
#include "MachineLink.hpp"
#include "ConnectionDialog.hpp"
#include "ProgramViewer.hpp"
#include "JobDialog.hpp"
#include <QCursor>
#if QT_CONFIG(process)
#include <QProcess>
#endif
#include "Stock.hpp"
#include "QuoteDialog.hpp"
#include "CutTables.hpp"
#include "HelpDialog.hpp"
#include "Ribbon.hpp"
#include "WorkSheet.hpp"
#include "CommandPalette.hpp"
#include "ShapeImport.hpp"
#include "TimeChart.hpp"
#include "FlowLayout.hpp"
#include "Labels.hpp"
#include "SheetCompare.hpp"
#include "SheetZones.hpp"
#include "BentPart.hpp"
#include "BendSheet.hpp"
#include "PartDrawings.hpp"
#include "Community.hpp"
#include "PressBrake.hpp"
#include "PartInfo.hpp"
#include "PartCheckDialog.hpp"
#include "ShieldDialog.hpp"
#include "PartLabel.hpp"
#include "nestalis/io/DxfImport.hpp"
#include "Theme.hpp"
#include "ToggleSwitch.hpp"
#include "nestalis/Config.hpp"
#include "nestalis/Geometry.hpp"

#include <QAction>
#include <functional>
#include <QDialogButtonBox>
#include <QDir>
#include <QInputDialog>
#include <QDateTime>
#include <QStandardPaths>
#include <QCloseEvent>
#include <cstdio>
#include <QActionGroup>
#include <QApplication>
#include <QButtonGroup>
#include <QComboBox>
#include <QCryptographicHash>
#include <QDataStream>
#include <QDoubleSpinBox>
#include <QFile>
#include <QFileDialog>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QMimeData>
#include <QFileInfo>
#include <QFrame>
#include <QGridLayout>
#include <QScrollBar>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLocale>
#include <QMenu>
#include <QClipboard>
#include <QTextBrowser>
#include <QMenuBar>
#include <QMessageBox>
#include <QMimeData>
#include <QPainter>
#include <QProgressBar>
#include <QPushButton>
#include <QRegularExpression>
#include <QDesktopServices>
#include <QSaveFile>
#include <QUrl>
#include <QScrollArea>
#include <QSettings>
#include <QGraphicsDropShadowEffect>
#include <QShortcut>
#include <QSlider>
#include <QSpinBox>
#include <QSplitter>
#include <QStackedWidget>
#include <QStatusBar>
#include <QStyle>
#include <QStyledItemDelegate>
#include <QTableWidget>
#include <QTextStream>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include <cmath>
#include <map>
#include <tuple>

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif
#ifdef __EMSCRIPTEN__
#ifdef EM_JS_DEPS
// The page's functions used by the JavaScript below (newer toolchains include only what is named).
EM_JS_DEPS (nestalis_window, "$UTF8ToString");
#endif
#endif

using namespace nestalis;

namespace
{
const double kScale = static_cast<double> (Config::SCALE);

QString T (const char *utf8)
{
   return I18n::text (utf8); // in the language of the interface
}

i64 toInternal (double mm)
{
   return static_cast<i64> (std::llround (mm * kScale));
}

/// A label whose text shrinks to fit its width instead of being cut ("486 / 503" in a narrow tile).
class FitLabel : public QLabel
{
public:
   explicit FitLabel (const QString &text) : QLabel (text) { setProperty ("shrinksToFit", true); }

protected:
   void paintEvent (QPaintEvent *) override
   {
      QPainter p (this);
      const QRect r = contentsRect ();
      QFont f = font ();
      while (QFontMetrics (f).horizontalAdvance (text ()) > r.width () && f.pointSizeF () > 7.0) {
         f.setPointSizeF (f.pointSizeF () - 0.5);
      }
      p.setFont (f);
      p.setPen (palette ().color (QPalette::WindowText));
      p.drawText (r, static_cast<int> (alignment ()), text ());
   }
};

/// "1 h 05 min", "12 min 30 s", "45 s".
QString duration (double seconds)
{
   const long s = std::lround (seconds);
   if (s >= 3600) {
      return QString::fromUtf8 ("%1 h %2 min").arg (s / 3600).arg ((s % 3600) / 60, 2, 10, QLatin1Char ('0'));
   }
   if (s >= 60) {
      return QString::fromUtf8 ("%1 min %2 s").arg (s / 60).arg (s % 60, 2, 10, QLatin1Char ('0'));
   }
   return QString::fromUtf8 ("%1 s").arg (s);
}

/// "12:30" or "1:05:00", for the simulation clock.
QString clock (double seconds)
{
   const long s = std::lround (std::max (0.0, seconds));
   return s >= 3600 ? QString::fromLatin1 ("%1:%2:%3").arg (s / 3600).arg ((s % 3600) / 60, 2, 10, QLatin1Char ('0')).arg (s % 60, 2, 10, QLatin1Char ('0'))
                    : QString::fromLatin1 ("%1:%2").arg (s / 60).arg (s % 60, 2, 10, QLatin1Char ('0'));
}

QString number (double value, int decimals)
{
   return QLocale ().toString (value, 'f', decimals); // as written in the language of the interface
}

/// Narrower than this, what is left of a sheet is scrap, not a remnant (mm).
constexpr double kMinRemnant = 50.0;

QString mm (double value)
{
   return QString::number (value, 'f', std::fabs (value - std::round (value)) < 1e-9 ? 0 : 1);
}

/// Small preview of a part for the table.
QIcon partIcon (const Part &part, const QColor &color)
{
   const int size = 40;
   QPixmap pixmap (size, size);
   pixmap.fill (Qt::transparent);

   const QPainterPath path = NestView::toPath (part.shape);
   const QRectF bounds = path.boundingRect ();
   if (bounds.width () > 0 && bounds.height () > 0) {
      QPainter painter (&pixmap);
      painter.setRenderHint (QPainter::Antialiasing, true);
      const double s = (size - 6) / std::max (bounds.width (), bounds.height ());
      painter.translate (size / 2.0, size / 2.0);
      painter.scale (s, s);
      painter.translate (-bounds.center ());
      QPen pen (color.darker (220));
      pen.setCosmetic (true);
      painter.setPen (pen);
      painter.setBrush (color);
      painter.drawPath (path);
   }
   return QIcon (pixmap);
}

/// "3 tipos  ·  12 unidades", in singular where it is one.
QString partsCount (int types, int units)
{
   return (types == 1 ? T ("1 type") : T ("%1 types").arg (types)) + T ("  ·  ") + (units == 1 ? T ("1 unit") : T ("%1 units").arg (units));
}

QString sizeText (const Part &part)
{
   const Box b = Geometry::boundingBox (part.shape.outer);
   return T ("%1 × %2").arg (QLocale ().toString ((b.max_x - b.min_x) / kScale, 'f', 1)).arg (QLocale ().toString ((b.max_y - b.min_y) / kScale, 'f', 1));
}

/// Paints a part row: preview, name and, below it, the size in a quieter colour.
class PartDelegate : public QStyledItemDelegate
{
public:
   using QStyledItemDelegate::QStyledItemDelegate;

   void paint (QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override
   {
      QStyleOptionViewItem opt (option);
      initStyleOption (&opt, index);
      const QString name = opt.text;
      opt.text.clear ();
      const QWidget *widget = option.widget;
      QStyle *style = widget ? widget->style () : QApplication::style ();
      style->drawControl (QStyle::CE_ItemViewItem, &opt, painter, widget); // background, selection and icon

      const QRect text = style->subElementRect (QStyle::SE_ItemViewItemText, &opt, widget).adjusted (2, 0, -2, 0);
      const Theme::Palette &c = Theme::colors ();
      QFont nameFont = opt.font;
      nameFont.setWeight (QFont::DemiBold);
      QFont sizeFont = opt.font;
      sizeFont.setPointSizeF (opt.font.pointSizeF () * 0.88);
      const QFontMetrics nfm (nameFont), sfm (sizeFont);
      const int total = nfm.height () + sfm.height ();
      const int top = text.top () + (text.height () - total) / 2;

      painter->save ();
      painter->setFont (nameFont);
      painter->setPen (c.text);
      painter->drawText (QRect (text.left (), top, text.width (), nfm.height ()), Qt::AlignLeft | Qt::AlignVCenter,
                         nfm.elidedText (name, Qt::ElideRight, text.width ()));
      painter->setFont (sizeFont);
      painter->setPen (c.muted);
      painter->drawText (QRect (text.left (), top + nfm.height (), text.width (), sfm.height ()), Qt::AlignLeft | Qt::AlignVCenter,
                         sfm.elidedText (index.data (Qt::UserRole).toString (), Qt::ElideRight, text.width ()));
      painter->restore ();
   }
};

/// Parts list that can be dragged onto the sheet in manual mode (the payload is the row).
class PartsTable : public QTableWidget
{
public:
   using QTableWidget::QTableWidget;

protected:
   QStringList mimeTypes () const override { return {QString::fromLatin1 (NestView::kPartMime)}; }

#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
   QMimeData *mimeData (const QList<QTableWidgetItem *> &items) const override
#else
   QMimeData *mimeData (const QList<QTableWidgetItem *> items) const override
#endif
   {
      if (items.isEmpty ()) {
         return nullptr;
      }
      auto *data = new QMimeData;
      data->setData (QString::fromLatin1 (NestView::kPartMime), QByteArray::number (items.first ()->row ()));
      return data;
   }
};

QDoubleSpinBox *mmSpin (double min, double max, double value, int decimals = 1)
{
   auto *spin = new DecimalSpinBox;
   spin->setRange (min, max);
   spin->setDecimals (decimals);
   spin->setValue (value);
   spin->setSuffix (T (" mm"));
   spin->setSingleStep (decimals == 0 ? 50.0 : 0.5);
   return spin;
}

QPushButton *iconButton (const QString &text, const char *icon, const QString &tip = QString ())
{
   auto *button = new QPushButton (text);
   Theme::setIcon (button, QString::fromLatin1 (icon));
   button->setIconSize (QSize (16, 16));
   button->setCursor (Qt::PointingHandCursor);
   button->setToolTip (tip);
   return button;
}

/// A rounded card whose caption carries the step number of the workflow ("1 PARTS"). What is
/// added to @p layout goes in its body; a collapsible card folds its body away with a click on
/// the caption (remembered), for small screens.
QFrame *makeCard (int step, const QString &title, QVBoxLayout *&layout, QHBoxLayout **titleRow = nullptr, bool collapsible = false)
{
   auto *card = new QFrame;
   card->setObjectName (QStringLiteral ("card"));
   auto *outer = new QVBoxLayout (card);
   outer->setContentsMargins (12, 8, 12, 9);
   outer->setSpacing (7);
   auto *row = new QHBoxLayout;
   row->setSpacing (8);
   auto *badge = new QLabel (QString::number (step));
   badge->setObjectName (QStringLiteral ("step"));
   row->addWidget (badge);
   auto *body = new QWidget;
   layout = new QVBoxLayout (body);
   layout->setContentsMargins (0, 0, 0, 0);
   layout->setSpacing (7);
   if (collapsible) {
      auto *caption = new QToolButton;
      caption->setObjectName (QStringLiteral ("cardHeader"));
      caption->setText (title.toUpper ());
      caption->setToolButtonStyle (Qt::ToolButtonTextBesideIcon);
      caption->setLayoutDirection (Qt::RightToLeft); // the chevron after the words
      caption->setIconSize (QSize (12, 12));
      caption->setCursor (Qt::PointingHandCursor);
      caption->setToolTip (I18n::text ("Fold or unfold this block"));
      const QString key = QStringLiteral ("panel/plegado/%1").arg (step);
      const auto apply = [card, body, caption] (bool folded) {
         body->setVisible (!folded);
         Theme::setIcon (caption, folded ? QStringLiteral ("chevron-right") : QStringLiteral ("chevron"));
         card->setSizePolicy (QSizePolicy::Preferred, folded ? QSizePolicy::Maximum : QSizePolicy::Preferred);
      };
      apply (QSettings ().value (key, false).toBool ());
      QObject::connect (caption, &QToolButton::clicked, card, [body, key, apply] {
         const bool folded = body->isVisible ();
         QSettings ().setValue (key, folded);
         apply (folded);
      });
      row->addWidget (caption);
   } else {
      auto *caption = new QLabel (title.toUpper ());
      caption->setObjectName (QStringLiteral ("cardTitle"));
      row->addWidget (caption);
   }
   row->addStretch (1);
   outer->addLayout (row);
   outer->addWidget (body, 1);
   if (titleRow) {
      *titleRow = row;
   }
   return card;
}

QLabel *hintLabel (const QString &text = QString ())
{
   auto *label = new QLabel (text);
   label->setObjectName (QStringLiteral ("hint"));
   label->setWordWrap (true);
   return label;
}

// A one-line label that ends in "…" where the window is too narrow for all of it (the whole
// text in its tip), rather than cutting the last word at the edge.
class ElidedLabel : public QLabel
{
public:
   using QLabel::QLabel;

protected:
   void paintEvent (QPaintEvent *) override
   {
      QPainter p (this);
      const QRect room = contentsRect ();
      const QString shown = fontMetrics ().elidedText (text (), Qt::ElideRight, room.width ());
      setToolTip (shown == text () ? QString () : text ());
      style ()->drawItemText (&p, room, int (alignment ()) | Qt::TextSingleLine, palette (), isEnabled (), shown, foregroundRole ());
   }
};
} // namespace

// ==================================================================================== construction

/// A machine program, by its extension: opened in the program viewer.
static bool isCncProgram (const QString &path)
{
   static const char *const extensions[] = {".nc", ".gcode", ".gc", ".ngc", ".tap", ".mpf", ".cnc", ".iso", ".plt", ".hpgl"};
   for (const char *e : extensions) {
      if (path.endsWith (QLatin1String (e), Qt::CaseInsensitive)) {
         return true;
      }
   }
   return false;
}

MainWindow::MainWindow (QWidget *parent)
   : QMainWindow (parent)
{
   HelpDialog::installEverywhere (); // «?», F1 and «Help» open the same topic in every window
   setWindowTitle (T ("Nestalis"));
   setWindowIcon (QIcon (QStringLiteral (":/theme/logo.png")));
   resize (1440, 900);
   setMinimumSize (1080, 640);
   machine_ = MachineDialog::load ();
   setAcceptDrops (true);
   // (the view does not exist yet: its machine kind is set once it does, below)

   auto *splitter = new QSplitter;
   QWidget *parts = buildPartsPanel ();
   QWidget *workspace = buildWorkspace ();
   QWidget *settings = buildSettingsPanel ();
   splitter->addWidget (parts);
   splitter->addWidget (workspace);
   splitter->addWidget (settings);
   splitter->setStretchFactor (0, 0);
   splitter->setStretchFactor (1, 1);
   splitter->setStretchFactor (2, 0);
   splitter->setChildrenCollapsible (false);
   splitter->setHandleWidth (1);
   splitter->setSizes ({360, 720, 360});
   auto *central = new QWidget;
   auto *centralLayout = new QVBoxLayout (central);
   centralLayout->setContentsMargins (0, 0, 0, 0);
   centralLayout->setSpacing (0);
   centralLayout->addWidget (splitter, 1);
   setCentralWidget (central);

   link_ = new GrblLink (this);
   buildMenus ();
   arrangeMenus ();
   view_->setMachineKind (static_cast<int> (machine_.kind));
   ribbon_ = buildRibbon ();
   centralLayout->insertWidget (0, ribbon_);
   showMaterial ();
   applyCutTable ();
   // The brand at the left of the menu bar, and the search of functions at its right.
   {
      auto *brand = new QWidget;
      brand->setObjectName (QStringLiteral ("brand"));
      auto *bh = new QHBoxLayout (brand);
      bh->setContentsMargins (8, 0, 6, 0);
      bh->setSpacing (7);
      auto *logo = new QLabel;
      logo->setPixmap (QPixmap (QStringLiteral (":/theme/logo.png")).scaled (40, 40, Qt::KeepAspectRatio, Qt::SmoothTransformation));
      logo->setScaledContents (true);
      logo->setFixedSize (20, 20);
      auto *name = new QLabel (T ("Nestalis"));
      name->setObjectName (QStringLiteral ("brandName"));
      bh->addWidget (logo);
      bh->addWidget (name);
      menuBar ()->setCornerWidget (brand, Qt::TopLeftCorner);
      auto *finder = new QPushButton (T ("Find a function…"));
      finder->setObjectName (QStringLiteral ("commandCenter"));
      Theme::setIcon (finder, QStringLiteral ("search"));
      finder->setCursor (Qt::PointingHandCursor);
      finder->setToolTip (T ("Type a few letters of what you want to do (Ctrl+K)"));
      auto *fh = new QHBoxLayout (finder);
      fh->setContentsMargins (0, 0, 8, 0);
      fh->addStretch (1);
      auto *keys = new QLabel (QKeySequence (QStringLiteral ("Ctrl+K")).toString (QKeySequence::NativeText));
      keys->setObjectName (QStringLiteral ("keyHint"));
      fh->addWidget (keys);
      connect (finder, &QPushButton::clicked, this, [this] {
         if (paletteAction_) {
            paletteAction_->trigger ();
         }
      });
      auto *corner = new QWidget;
      auto *ch = new QHBoxLayout (corner);
      ch->setContentsMargins (0, 3, 8, 3);
      ch->addWidget (finder);
      menuBar ()->setCornerWidget (corner, Qt::TopRightCorner);
   }
   // The window is never narrower than its three columns need: below that they would overlap.
   setMinimumWidth (std::max (minimumWidth (), splitter->minimumSizeHint ().width () + 2));

   coords_ = new QLabel;
   statusBar ()->addPermanentWidget (coords_);
   // The real machine: its state in the status bar, its position on the view.
   machineStatus_ = new QLabel;
   machineStatus_->setTextFormat (Qt::RichText);
   machineStatus_->hide ();
   statusBar ()->addPermanentWidget (machineStatus_);
   const auto showMachine = [this] {
      const bool on = link_->isConnected ();
      machineStatus_->setVisible (on);
      if (on) {
         QString text = T ("● Machine: %1").arg (GrblLink::stateText (link_->state ()));
         if (link_->streaming ()) {
            text += T (" · line %1 of %2").arg (link_->acknowledged ()).arg (link_->total ());
         }
         machineStatus_->setText (QStringLiteral ("<span style='color:%1'>%2</span>").arg (Theme::colors ().accent.name (), text.toHtmlEscaped ()));
      }
      view_->setLiveHead (link_->sheet (), QPointF (link_->position ().x (), layout_.sheetBox ().max_y / kScale - link_->position ().y ()), on);
   };
   // A job sent to the machine goes into the log when it ends, with how it ended.
   connect (link_, &GrblLink::finished, this, [this] (bool ok, const QString &message) {
      if (streaming_) {
         streaming_->result = ok ? T ("Finished") : message;
         streaming_->done = ok;
         JobLog::append (*streaming_);
         streaming_.reset ();
         if (jobLog_ && jobLog_->isVisible ()) {
            jobLog_->reload ();
         }
      }
   });
   connect (link_, &GrblLink::stateChanged, this, showMachine);
   connect (link_, &GrblLink::connectedChanged, this, showMachine);
   // An ok comes for every line, hundreds a second: the screen is updated a few times a second.
   machineUi_ = new QTimer (this);
   machineUi_->setSingleShot (true);
   machineUi_->setInterval (150);
   connect (machineUi_, &QTimer::timeout, this, showMachine);
   const auto later = [this] {
      if (!machineUi_->isActive ()) {
         machineUi_->start ();
      }
   };
   connect (link_, &GrblLink::positionChanged, this, later);
   connect (link_, &GrblLink::progress, this, later);

   // The layout on screen starts as one empty sheet with the current settings.
   layout_.reset ({}, currentBin (), toInternal (spacing_->value ()), toInternal (margin_->value ()), nullptr);
   view_->setLayout (&layout_);
   view_->setCollision (collision_->isChecked ());
   view_->setFocus (); // not the search box of the list

   connect (Theme::notifier (), &Theme::Notifier::changed, this, &MainWindow::onThemeChanged);
   onThemeChanged ();
   updateViewHeader ();
   updateSelectionTools ();
   statusBar ()->showMessage (T ("Wheel: zoom  ·  Drag the background: move the view  ·  Double click: fit"), 8000);
   autosaveTimer_ = new QTimer (this);
   autosaveTimer_->setInterval (60 * 1000);
   connect (autosaveTimer_, &QTimer::timeout, this, &MainWindow::autosave);
   autosaveTimer_->start ();
   QTimer::singleShot (0, this, [] { examplesFolder (); }); // the examples, where they can be found
   connect (rotations_, QOverload<int>::of (&QComboBox::currentIndexChanged), this, &MainWindow::updateWindowTitle);
   connect (rotations_, QOverload<int>::of (&QComboBox::currentIndexChanged), this, &MainWindow::updatePartFlags);
   connect (optimise_, QOverload<int>::of (&QSpinBox::valueChanged), this, &MainWindow::updateWindowTitle);
   savedHash_ = contentHash ();
   updateWindowTitle ();
}

MainWindow::~MainWindow ()
{
   if (job_) {
      job_->stop ();
      job_->wait ();
   }
}

QWidget *MainWindow::buildPartsPanel ()
{
   auto *panel = new QWidget;
   panel->setObjectName (QStringLiteral ("sidebar"));
   panel->setAttribute (Qt::WA_StyledBackground, true);
   panel->setMinimumWidth (300);
   auto *v = new QVBoxLayout (panel);
   v->setContentsMargins (10, 10, 10, 10);
   v->setSpacing (10);

   // ---- step 1: parts. The brand lives in the menu bar; the panel is all list.
   QVBoxLayout *card = nullptr;
   QHBoxLayout *titleRow = nullptr;
   auto *partsCard = makeCard (1, T ("Parts"), card, &titleRow);


   // Every way of adding parts behind one button: files, library, drawing, text, image, list.
   addButton_ = new QToolButton;
   addButton_->setObjectName (QStringLiteral ("addParts"));
   addButton_->setText (T ("Add"));
   addButton_->setToolButtonStyle (Qt::ToolButtonTextBesideIcon);
   addButton_->setPopupMode (QToolButton::InstantPopup);
   addButton_->setCursor (Qt::PointingHandCursor);
   addButton_->setToolTip (T ("Add parts: from SVG or DXF files, the library, a drawing, a text, an image or a part list"));
   Theme::setIcon (addButton_, QStringLiteral ("plus"));
   addMenu_ = new QMenu (addButton_);
   addButton_->setMenu (addMenu_);
   titleRow->addWidget (addButton_);

   partsMore_ = new QToolButton;
   partsMore_->setObjectName (QStringLiteral ("more"));
   partsMore_->setProperty ("themeIcon", QStringLiteral ("more"));
   partsMore_->setIcon (Theme::icon (QStringLiteral ("more")));
   partsMore_->setPopupMode (QToolButton::InstantPopup);
   partsMore_->setToolTip (T ("More list options"));
   partsMore_->setCursor (Qt::PointingHandCursor);
   auto *moreMenu = new QMenu (partsMore_);
   QAction *saveListAction = moreMenu->addAction (T ("Save part list…"));
   QAction *importListAction = moreMenu->addAction (T ("Import part list (CSV)…"));
   importListAction->setToolTip (T ("A list with the file of each part and its quantity, as the ERP or the CAD gives it"));
   importListAction_ = importListAction;
   QAction *multiplyAction = moreMenu->addAction (T ("Multiply the quantities…"));
   multiplyAction->setToolTip (T ("To make several identical assemblies: every quantity times the same number"));
   moreMenu->addSeparator ();
   QAction *clearAction = moreMenu->addAction (T ("Clear list"));
   partsMore_->setMenu (moreMenu);
   titleRow->addWidget (partsMore_);

   partsSummary_ = new QLabel;
   partsSummary_->setObjectName (QStringLiteral ("cardSubtitle"));
   card->addWidget (partsSummary_);

   // List, or a friendly empty state when there is nothing yet.
   partsStack_ = new QStackedWidget;
   auto *empty = new QWidget;
   auto *ev = new QVBoxLayout (empty);
   ev->setContentsMargins (8, 24, 8, 24);
   ev->setSpacing (8);
   ev->addStretch (1);
   emptyIcon_ = new QLabel;
   emptyIcon_->setAlignment (Qt::AlignCenter);
   auto *emptyTitle = new QLabel (T ("No parts yet"));
   emptyTitle->setObjectName (QStringLiteral ("emptyTitle"));
   emptyTitle->setAlignment (Qt::AlignCenter);
   // The examples are files like any other, in Documents › Nestalis › Examples: opened with
   // Open, the first time it is shown.
   auto *emptyText = new QLabel (T ("Import an SVG or DXF file, or draw a part.<br><br>To try it, open an example: they "
                                    "are in <a href='examples'>Documents › Nestalis › Examples</a>."));
   emptyText->setObjectName (QStringLiteral ("emptyText"));
   emptyText->setAlignment (Qt::AlignCenter);
   emptyText->setWordWrap (true);
   emptyText->setTextFormat (Qt::RichText);
   emptyText->setToolTip (T ("Assorted parts, a complete job already nested, a DXF and a CNC program for the viewer"));
   connect (emptyText, &QLabel::linkActivated, this, [this] { openFrom (examplesFolder ()); });
   if (FileDialogs::inBrowser ()) {
      // In a web browser the examples are not in a folder of the computer: the link opens one.
      emptyText->setText (T ("Import an SVG or DXF file, or draw a part.<br><br>To try it, <a href='examples'>open an example</a>."));
      disconnect (emptyText, &QLabel::linkActivated, this, nullptr);
      connect (emptyText, &QLabel::linkActivated, this, [this] {
         const QString job = QDir (examplesFolder ()).filePath (QStringLiteral ("02 Complete nested job.nestalis"));
         if (QFileInfo::exists (job)) {
            openProject (job);
         }
      });
   }
   ev->addWidget (emptyIcon_);
   ev->addWidget (emptyTitle);
   ev->addWidget (emptyText);
   ev->addSpacing (6);
   // The three ways in, big and plain, while the list is empty.
   openButton_ = iconButton (T ("Open…"), "open",
                             T ("Imports parts from SVG or DXF files (you can also drag them onto the window).\nIn a "
                                "DXF, a text inside a part gives it its name; “bracket x4” asks for 4 units."));
   libraryButton_ = iconButton (T ("Library…"), "library", T ("Parametric parts: flanges, brackets, gears… (Ctrl+B)"));
   drawButton_ = iconButton (T ("Draw…"), "draw", T ("Draw a new part, or make a random one"));
   for (QPushButton *b : {openButton_, libraryButton_, drawButton_}) {
      b->setObjectName (QStringLiteral ("emptyAction"));
      ev->addWidget (b);
   }
   ev->addStretch (2);
   partsStack_->addWidget (empty);

   table_ = new PartsTable (0, 2);
   table_->setHorizontalHeaderLabels ({T ("PART"), T ("QUANTITY")});
   table_->setItemDelegateForColumn (0, new PartDelegate (table_));
   table_->horizontalHeader ()->setSectionResizeMode (0, QHeaderView::Stretch);
   table_->horizontalHeader ()->setSectionResizeMode (1, QHeaderView::Fixed);
   table_->horizontalHeader ()->resizeSection (1, 84);
   table_->horizontalHeader ()->setDefaultAlignment (Qt::AlignLeft | Qt::AlignVCenter);
   table_->horizontalHeader ()->setHighlightSections (false);
   table_->verticalHeader ()->setVisible (false);
   table_->verticalHeader ()->setDefaultSectionSize (46);
   table_->setIconSize (QSize (30, 30));
   table_->setSelectionBehavior (QAbstractItemView::SelectRows);
   table_->setSelectionMode (QAbstractItemView::SingleSelection);
   table_->setEditTriggers (QAbstractItemView::NoEditTriggers);
   table_->setShowGrid (false);
   table_->setFocusPolicy (Qt::NoFocus);
   table_->setFrameShape (QFrame::NoFrame);
   table_->setDragDropMode (QAbstractItemView::DragOnly);
   table_->setDragEnabled (false); // only in manual mode
   table_->setContextMenuPolicy (Qt::CustomContextMenu);
   {
      // The list, with a search box above it when it is long (a bill of materials, a big order).
      auto *listPage = new QWidget;
      auto *listBox = new QVBoxLayout (listPage);
      listBox->setContentsMargins (0, 0, 0, 0);
      listBox->setSpacing (6);
      partsFilter_ = new QLineEdit;
      partsFilter_->setPlaceholderText (T ("Search the list…"));
      partsFilter_->setClearButtonEnabled (true);
      partsFilter_->setToolTip (T ("Shows only the parts whose name has this text"));
      partsFilter_->hide ();
      connect (partsFilter_, &QLineEdit::textChanged, this, [this] { applyPartsFilter (); });
      listBox->addWidget (partsFilter_);
      listBox->addWidget (table_, 1);
      partsStack_->addWidget (listPage);
   }
   card->addWidget (partsStack_, 1);

   dragHint_ = hintLabel (T ("Drag a part onto the sheet to place it."));
   card->addWidget (dragHint_);

   // Actions on the selected part.
   auto *rowActions = new QHBoxLayout;
   rowActions->setSpacing (6);
   editButton_ = iconButton (T ("Edit"), "edit", T ("Opens the selected part in the editor (also with a double click)"));
   removeButton_ = iconButton (T ("Remove"), "remove", T ("Removes the selected part from the list"));
   placeButton_ = iconButton (T ("Place"), "target", T ("Places one unit of the selected part in the first free space"));
   for (QPushButton *b : {editButton_, removeButton_, placeButton_}) {
      b->setObjectName (QStringLiteral ("compact"));
      rowActions->addWidget (b, 1);
   }
   card->addLayout (rowActions);
   v->addWidget (partsCard, 1);

   // ---- connections
   connect (openButton_, &QPushButton::clicked, this, &MainWindow::onOpenSvg);
   connect (drawButton_, &QPushButton::clicked, this, &MainWindow::onDrawPart);
   connect (libraryButton_, &QPushButton::clicked, this, [this] {
      if (libraryAction_) {
         libraryAction_->trigger ();
      }
   });
   connect (saveListAction, &QAction::triggered, this, &MainWindow::onSaveParts);
   connect (importListAction, &QAction::triggered, this, [this] {
      if (job_) {
         return;
      }
      const QString path = FileDialogs::getOpenFileName (this, T ("Import part list"), QSettings ().value (QStringLiteral ("abrir/carpeta")).toString (),
                                                         T ("Part lists (*.csv *.tsv);;All files (*)"));
      if (!path.isEmpty ()) {
         QSettings ().setValue (QStringLiteral ("abrir/carpeta"), QFileInfo (path).absolutePath ());
         loadPartList (path);
      }
   });
   connect (multiplyAction, &QAction::triggered, this, [this] {
      if (job_ || parts_.empty ()) {
         return;
      }
      bool ok = false;
      const int factor = QInputDialog::getInt (this, T ("Multiply the quantities"),
                                               T ("How many assemblies? The quantity of every part of the list is multiplied by this number."), 2, 1, 1000,
                                               1, &ok);
      if (ok) {
         multiplyQuantities (factor);
      }
   });
   connect (clearAction, &QAction::triggered, this, &MainWindow::onClearParts);
   connect (editButton_, &QPushButton::clicked, this, [this] { editPart (selectedRow ()); });
   connect (removeButton_, &QPushButton::clicked, this, &MainWindow::onRemoveSelected);
   connect (placeButton_, &QPushButton::clicked, this, &MainWindow::onPlaceSelected);
   connect (table_, &QTableWidget::cellDoubleClicked, this, [this] (int row, int) { editPart (row); });
   connect (table_, &QTableWidget::itemSelectionChanged, this, &MainWindow::updatePartButtons);
   connect (table_, &QWidget::customContextMenuRequested, this, &MainWindow::showPartsMenu);
   return panel;
}

QWidget *MainWindow::buildWorkspace ()
{
   auto *pane = new QWidget;
   pane->setMinimumWidth (420);
   auto *v = new QVBoxLayout (pane);
   v->setContentsMargins (0, 0, 0, 0);
   v->setSpacing (0);

   auto *bar = new QWidget;
   bar->setObjectName (QStringLiteral ("viewbar"));
   bar->setAttribute (Qt::WA_StyledBackground, true);
   auto *h = new QHBoxLayout (bar);
   h->setContentsMargins (16, 8, 10, 8);
   h->setSpacing (6);

   auto *titles = new QVBoxLayout;
   titles->setSpacing (0);
   viewTitle_ = new QLabel;
   viewTitle_->setObjectName (QStringLiteral ("viewTitle"));
   viewSubtitle_ = new ElidedLabel;
   viewSubtitle_->setObjectName (QStringLiteral ("viewSubtitle"));
   viewSubtitle_->setSizePolicy (QSizePolicy::Ignored, QSizePolicy::Preferred);
   titles->addWidget (viewTitle_);
   titles->addWidget (viewSubtitle_);
   h->addLayout (titles, 1);

   // Tools for the part selected on the sheet (manual mode).
   selectionTools_ = new QWidget;
   auto *st = new QHBoxLayout (selectionTools_);
   st->setContentsMargins (0, 0, 0, 0);
   st->setSpacing (6);
   selectionName_ = new QLabel;
   selectionName_->setObjectName (QStringLiteral ("selectionName"));
   const auto tool = [] (const char *icon, const QString &tip) {
      auto *b = iconButton (QString (), icon, tip);
      b->setObjectName (QStringLiteral ("compact"));
      return b;
   };
   auto *rotateLeft = tool ("rotate-left", T ("Rotate 90° counter-clockwise (Shift+R)"));
   auto *rotateRight = tool ("rotate-right", T ("Rotate 90° clockwise (R)"));
   auto *removePlaced = tool ("trash", T ("Remove from the sheet (Del)"));
   st->addWidget (selectionName_);
   st->addWidget (rotateLeft);
   st->addWidget (rotateRight);
   st->addWidget (removePlaced);
   auto *sep = new QFrame;
   sep->setObjectName (QStringLiteral ("vsep"));
   sep->setFixedSize (1, 22);
   st->addSpacing (4);
   st->addWidget (sep);
   h->addWidget (selectionTools_);

   auto flatButton = [] (const char *icon, const QString &tip) {
      auto *b = new QPushButton;
      b->setObjectName (QStringLiteral ("flat"));
      Theme::setIcon (b, QLatin1String (icon));
      b->setToolTip (tip);
      b->setCursor (Qt::PointingHandCursor);
      return b;
   };
   undoButton_ = flatButton ("undo", T ("Undo (Ctrl+Z)"));
   redoButton_ = flatButton ("redo", T ("Redo (Ctrl+Y)"));
   labelsButton_ = flatButton ("tag", T ("Part names (Ctrl+L)"));
   labelsButton_->setCheckable (true);
   h->addWidget (undoButton_);
   h->addWidget (redoButton_);
   clearSheetsButton_ = flatButton ("unnest", T ("Clear the sheets: take every part off (Ctrl+Shift+Del)"));
   clearSheetsButton_->setEnabled (false);
   h->addWidget (clearSheetsButton_);
   h->addWidget (labelsButton_);
   auto *fit = new QPushButton;
   fit->setObjectName (QStringLiteral ("flat"));
   Theme::setIcon (fit, QStringLiteral ("fit"));
   fit->setToolTip (T ("Fit to window (F)"));
   fit->setCursor (Qt::PointingHandCursor);
   h->addWidget (fit);
   v->addWidget (bar);

   view_ = new NestView;
   view_->setPartProvider ([this] (int row) -> std::optional<Part> {
      if (row < 0 || row >= static_cast<int> (parts_.size ())) {
         return std::nullopt;
      }
      return parts_[static_cast<size_t> (row)];
   });
   v->addWidget (view_, 1);
   buildWelcome ();

   // Simulation bar, under the view while the cutting job is being played.
   simBar_ = new QWidget;
   simBar_->setObjectName (QStringLiteral ("simbar"));
   simBar_->setAttribute (Qt::WA_StyledBackground, true);
   // Two rows: playing (button, timeline, clock) and how (sheet, speed, heat, settings).
   auto *rows = new QVBoxLayout (simBar_);
   rows->setContentsMargins (12, 6, 10, 6);
   rows->setSpacing (2);
   auto *sb = new QHBoxLayout;
   sb->setSpacing (10);
   auto *sb2 = new QHBoxLayout;
   sb2->setSpacing (10);
   rows->addLayout (sb);
   rows->addLayout (sb2);
   simPlay_ = new QToolButton;
   simPlay_->setObjectName (QStringLiteral ("flat"));
   simPlay_->setToolTip (T ("Play or pause (Space)"));
   simPlay_->setCursor (Qt::PointingHandCursor);
   simSlider_ = new QSlider (Qt::Horizontal);
   simSlider_->setRange (0, 10000);
   simSlider_->setToolTip (T ("Drag to go to any moment of the cut"));
   simClock_ = new QLabel;
   simClock_->setObjectName (QStringLiteral ("simClock"));
   // Speed: a log scale from ×0.1 (slow motion) through ×1 (real time) to ×3000.
   simSpeed_ = new QSlider (Qt::Horizontal);
   simSpeed_->setRange (0, 1000);
   simSpeed_->setFixedWidth (110);
   simSpeed_->setToolTip (T ("Simulation speed: from ×0.1 (slow motion) to ×3000. ×1 is the machine’s real "
                             "time.\nKeys: + faster, − slower, 1 real time"));
   simSpeedLabel_ = new QToolButton;
   simSpeedLabel_->setObjectName (QStringLiteral ("simSpeed"));
   simSpeedLabel_->setPopupMode (QToolButton::InstantPopup);
   simSpeedLabel_->setCursor (Qt::PointingHandCursor);
   simSpeedLabel_->setToolTip (T ("Choose the speed: slow motion, real time or fast"));
   simSpeedLabel_->setMinimumWidth (QFontMetrics (simSpeedLabel_->font ()).horizontalAdvance (QStringLiteral ("Tiempo real ▾")) + 18);
   simSpeedMenu_ = new QMenu (simSpeedLabel_);
   {
      auto *group = new QActionGroup (simSpeedMenu_);
      struct Preset {
         double times;
         const char *text;
      };
      const Preset presets[] = {{0.1, "×0.1  · slow motion"}, {0.25, "×0,25"}, {0.5, "×0,5"}, {1.0, "×1  · machine real time"},
                                {2.0, "×2"},  {5.0, "×5"},   {10.0, "×10"}, {50.0, "×50"}, {200.0, "×200"}, {1000.0, "×1000"}};
      for (const Preset &p : presets) {
         QAction *a = simSpeedMenu_->addAction (T (p.text), this, [this, times = p.times] {
            setSimulationSpeed (times);
            rememberSpeed (QString::number (times));
         });
         a->setCheckable (true);
         a->setData (p.times);
         group->addAction (a);
      }
      simSpeedMenu_->addSeparator ();
      QAction *sheet30 = simSpeedMenu_->addAction (T ("Each sheet in about 30 s"), this, [this] {
         const auto &starts = view_->cutSheetStarts ();
         const double longest = [&] {
            double l = 0.0;
            for (size_t i = 0; i < starts.size (); ++i) {
               l = std::max (l, (i + 1 < starts.size () ? starts[i + 1] : view_->cutSeconds ()) - starts[i]);
            }
            return l;
         }();
         setSimulationSpeed (longest / 30.0);
         rememberSpeed (QStringLiteral ("chapa"));
      });
      QAction *job30 = simSpeedMenu_->addAction (T ("The whole job in about 30 s"), this, [this] {
         setSimulationSpeed (view_->cutSeconds () / 30.0);
         rememberSpeed (QStringLiteral ("auto"));
      });
      for (QAction *a : {sheet30, job30}) {
         a->setCheckable (true);
         group->addAction (a);
      }
      connect (simSpeedMenu_, &QMenu::aboutToShow, this, [this, group, sheet30, job30] {
         const QString mode = QSettings ().value (QStringLiteral ("simulacion/velocidad"), QStringLiteral ("auto")).toString ();
         for (QAction *a : group->actions ()) {
            a->setChecked (a == job30 ? mode == QLatin1String ("auto")
                         : a == sheet30 ? mode == QLatin1String ("chapa")
                                        : std::abs (a->data ().toDouble () - simulationSpeed ()) < 1e-6);
         }
      });
   }
   simSpeedLabel_->setMenu (simSpeedMenu_);
   simSettingsButton_ = new QToolButton;
   simSettingsButton_->setObjectName (QStringLiteral ("flat"));
   simSettingsButton_->setCheckable (true);
   Theme::setIcon (simSettingsButton_, QStringLiteral ("machine"));
   simSettingsButton_->setToolTip (T ("Simulation settings: machine, speeds and camera"));
   simSettingsButton_->setCursor (Qt::PointingHandCursor);
   auto *simClose = new QToolButton;
   simClose->setObjectName (QStringLiteral ("flat"));
   Theme::setIcon (simClose, QStringLiteral ("remove"));
   simClose->setToolTip (T ("Close the simulation (Esc)"));
   simClose->setCursor (Qt::PointingHandCursor);
   sb->addWidget (simPlay_);
   sb->addWidget (simSlider_, 1);
   sb->addWidget (simClock_);
   simSheetLabel_ = new QLabel;
   simSheetLabel_->setObjectName (QStringLiteral ("muted"));
   sb2->addSpacing (4);
   sb2->addWidget (simSheetLabel_, 1);
   auto *speedCaption = new QLabel (T ("Speed"));
   speedCaption->setObjectName (QStringLiteral ("muted"));
   sb2->addWidget (speedCaption);
   sb2->addWidget (simSpeed_);
   sb2->addWidget (simSpeedLabel_);
   auto *heatButton = new QToolButton;
   heatButton->setObjectName (QStringLiteral ("flat"));
   heatButton->setCursor (Qt::PointingHandCursor);
   sb2->addWidget (heatButton);
   heatButton_ = heatButton;
   heatButton->setCheckable (true);
   Theme::setIcon (heatButton, QStringLiteral ("heat"));
   heatButton->setToolTip (T ("Heat map: where the sheet heats up (Ctrl+Shift+H)"));
   // Wired to its action in arrangeMenus (): the menus do not exist yet.
   sb2->addWidget (simSettingsButton_);
   sb->addWidget (simClose);
   simBar_->hide ();
   v->addWidget (simBar_);

   // The figures of the job at a glance, under the view: nesting on the left, cutting on the right.
   auto *kpi = new QWidget;
   kpi->setObjectName (QStringLiteral ("kpibar"));
   kpi->setAttribute (Qt::WA_StyledBackground, true);
   auto *kh = new QHBoxLayout (kpi);
   kh->setContentsMargins (16, 7, 16, 8);
   kh->setSpacing (0);
   const auto metric = [kh] (const QString &caption, QLabel *&value, const QString &tip) {
      auto *box = new QWidget;
      auto *bv = new QVBoxLayout (box);
      bv->setContentsMargins (0, 0, 12, 0);
      bv->setSpacing (0);
      value = new FitLabel (QStringLiteral ("—"));
      value->setObjectName (QStringLiteral ("kpiValue"));
      value->setSizePolicy (QSizePolicy::Ignored, QSizePolicy::Preferred);
      auto *label = new FitLabel (caption);
      label->setObjectName (QStringLiteral ("kpiCaption"));
      label->setSizePolicy (QSizePolicy::Ignored, QSizePolicy::Preferred);
      bv->addWidget (value);
      bv->addWidget (label);
      box->setToolTip (tip);
      kh->addWidget (box, 1);
   };
   const auto divider = [kh] {
      auto *d = new QFrame;
      d->setObjectName (QStringLiteral ("vsep"));
      d->setFixedSize (1, 30);
      kh->addWidget (d);
      kh->addSpacing (14);
   };
   metric (T ("Parts"), statPlaced_, T ("Parts placed (of those asked for, when some are missing)"));
   metric (T ("Sheets"), statSheets_, T ("Sheets used"));
   metric (T ("Density"), statDensity_, T ("Area of the parts divided by the area really used\n(the full sheets plus the used "
                                           "stretch of the last one)."));
   divider ();
   metric (T ("Time"), statCutTime_, T ("Estimated machine time: cutting, travel moves and pierces"));
   metric (T ("Cost"), statCutCost_, T ("Estimated time times the machine’s cost per hour"));
   metric (T ("Pierces"), statPierces_, T ("Pierces: one per contour (each part and each hole)"));
   divider ();
   metric (T ("Finishes"), finishLabel_, T ("If the machine started now and did not stop (sheet changes included)"));
   for (QWidget *box : kpi->findChildren<QWidget *> (QString (), Qt::FindDirectChildrenOnly)) {
      if (box->layout () && qobject_cast<QVBoxLayout *> (box->layout ())) {
         box->setCursor (Qt::PointingHandCursor); // a figure opens its report
         box->installEventFilter (this);
         box->setProperty ("kpiBox", true);
      }
   }
   v->addWidget (kpi);

   reportPanel_ = new QFrame (view_);
   reportPanel_->setObjectName (QStringLiteral ("reportPanel"));
   reportPanel_->setAttribute (Qt::WA_StyledBackground, true);
   {
      auto *pv = new QVBoxLayout (reportPanel_);
      pv->setContentsMargins (16, 12, 10, 12);
      pv->setSpacing (8);
      auto *head = new QHBoxLayout;
      head->setSpacing (6);
      auto *title = new QLabel (T ("Result").toUpper ());
      title->setObjectName (QStringLiteral ("cardTitle"));
      head->addWidget (title);
      head->addStretch (1);
      exportMenuButton_ = new QToolButton;
      exportMenuButton_->setObjectName (QStringLiteral ("cardTool"));
      exportMenuButton_->setPopupMode (QToolButton::InstantPopup);
      exportMenuButton_->setCursor (Qt::PointingHandCursor);
      exportMenuButton_->setToolTip (T ("Export: SVG, DXF, G-code, documents and part list"));
      Theme::setIcon (exportMenuButton_, QStringLiteral ("export"));
      head->addWidget (exportMenuButton_);
      auto *close = new QToolButton;
      close->setObjectName (QStringLiteral ("cardTool"));
      close->setCursor (Qt::PointingHandCursor);
      close->setToolTip (T ("Close the report (F7)"));
      Theme::setIcon (close, QStringLiteral ("close"));
      head->addWidget (close);
      connect (close, &QToolButton::clicked, this, [this] { showReport (false); });
      pv->addLayout (head);
      auto *report = new QScrollArea;
      report->setObjectName (QStringLiteral ("reportScroll"));
      report->setWidgetResizable (true);
      report->setFrameShape (QFrame::NoFrame);
      report->setHorizontalScrollBarPolicy (Qt::ScrollBarAlwaysOff);
      auto *body = new QWidget;
      auto *rv = new QVBoxLayout (body);
      rv->setContentsMargins (0, 0, 6, 0);
      rv->setSpacing (10);
      summary_ = new QLabel;
      summary_->setObjectName (QStringLiteral ("detail"));
      summary_->setWordWrap (true);
      summary_->setTextFormat (Qt::RichText);
      rv->addWidget (summary_);
      auto *rule = new QFrame;
      rule->setObjectName (QStringLiteral ("hsep"));
      rule->setFixedHeight (1);
      rv->addWidget (rule);
      cutSummary_ = new QLabel;
      cutSummary_->setObjectName (QStringLiteral ("detail"));
      cutSummary_->setWordWrap (true);
      cutSummary_->setTextFormat (Qt::RichText);
      rv->addWidget (cutSummary_);
      timeChart_ = new TimeChart;
      timeChart_->setToolTip (T ("Machine time per sheet"));
      connect (timeChart_, &TimeChart::sheetClicked, this, [this] (int sheet) { view_->showSheet (sheet); });
      rv->addWidget (timeChart_);
      rv->addStretch (1);
      report->setWidget (body);
      reportBody_ = body;
      pv->addWidget (report, 1);
   }
   auto *shadow = new QGraphicsDropShadowEffect (reportPanel_);
   shadow->setBlurRadius (28);
   shadow->setOffset (0, 6);
   shadow->setColor (QColor (0, 0, 0, 110));
   reportPanel_->setGraphicsEffect (shadow);
   reportPanel_->hide ();

   // Settings of the simulation, floating over the top right corner of the view.
   simPanel_ = new QFrame (view_);
   simPanel_->setObjectName (QStringLiteral ("card"));
   simPanel_->setAttribute (Qt::WA_StyledBackground, true);
   simPanel_->setFixedWidth (360);
   {
      auto *pv = new QVBoxLayout (simPanel_);
      pv->setContentsMargins (16, 14, 16, 14);
      pv->setSpacing (10);
      auto *title = new QLabel (T ("SIMULATION"));
      title->setObjectName (QStringLiteral ("cardTitle"));
      pv->addWidget (title);
      simMachineName_ = new QLabel;
      simMachineName_->setObjectName (QStringLiteral ("hint"));
      simMachineName_->setWordWrap (true);
      pv->addWidget (simMachineName_);
      auto spin = [] (double max, int decimals, double step, const QString &suffix) {
         auto *sp = new DecimalSpinBox;
         sp->setRange (decimals ? 0.0 : 1.0, max);
         sp->setDecimals (decimals);
         sp->setSingleStep (step);
         sp->setSuffix (suffix);
         sp->setKeyboardTracking (false);
         sp->setAlignment (Qt::AlignRight);
         return sp;
      };
      simFeed_ = spin (100000, 0, 250, T (" mm/min"));
      simRapid_ = spin (200000, 0, 1000, T (" mm/min"));
      simPierce_ = spin (60, 2, 0.1, T (" s"));
      simLeadIn_ = spin (50, 1, 0.5, T (" mm"));
      auto *grid = new QGridLayout;
      grid->setHorizontalSpacing (10);
      grid->setVerticalSpacing (8);
      auto add = [&] (int row, int col, const QString &label, QWidget *w, const QString &tip) {
         auto *v = new QVBoxLayout;
         v->setSpacing (3);
         auto *l = new QLabel (label);
         l->setObjectName (QStringLiteral ("fieldLabel"));
         v->addWidget (l);
         v->addWidget (w);
         w->setToolTip (tip);
         grid->addLayout (v, row, col);
      };
      add (0, 0, T ("Cutting speed"), simFeed_, T ("Feed while cutting"));
      add (0, 1, T ("Travel"), simRapid_, T ("Feed with the head off"));
      add (1, 0, T ("Pierce"), simPierce_, T ("Time to pierce the material at each contour"));
      add (1, 1, T ("Lead-in"), simLeadIn_, T ("Length of the lead-in from the remnant (never more than the gap between parts)"));
      pv->addLayout (grid);
      simMachine_ = new ToggleSwitch (T ("Show the machine"));
      simMachine_->setChecked (true);
      simMachine_->setToolTip (T ("Bed, gantry and head over the sheet being cut"));
      pv->addWidget (simMachine_);
      auto *camLabel = new QLabel (T ("Camera"));
      camLabel->setObjectName (QStringLiteral ("fieldLabel"));
      pv->addWidget (camLabel);
      simCamera_ = new QComboBox;
      simCamera_->addItems ({T ("All sheets"), T ("The current sheet"), T ("Follow the head")});
      simCamera_->setCurrentIndex (1);
      pv->addWidget (simCamera_);
      auto *note = new QLabel (T ("Machine changes also update the time and the cost."));
      note->setObjectName (QStringLiteral ("hint"));
      note->setWordWrap (true);
      pv->addWidget (note);
   }
   simPanel_->hide ();
   view_->installEventFilter (this);
   for (QDoubleSpinBox *sp : {simFeed_, simRapid_, simPierce_, simLeadIn_}) {
      connect (sp, QOverload<double>::of (&QDoubleSpinBox::valueChanged), this, &MainWindow::onSimulationSettingEdited);
   }
   connect (simMachine_, &ToggleSwitch::toggled, this, &MainWindow::setMachineVisible);
   connect (simCamera_, QOverload<int>::of (&QComboBox::currentIndexChanged), this, &MainWindow::setSimulationCamera);
   connect (simSettingsButton_, &QToolButton::toggled, this, &MainWindow::showSimulationSettings);
   connect (simSpeed_, &QSlider::valueChanged, this, [this] {
      if (!settingSpeed_) {
         simSpeedExact_ = 0.0; // the slider rules again
      }
      updateSimulationBar ();
      if (!settingSpeed_) {
         rememberSpeed (QString::number (simulationSpeed ())); // the user's own speed
      }
   });

   simTimer_ = new QTimer (this);
   simTimer_->setInterval (33);
   connect (simTimer_, &QTimer::timeout, this, &MainWindow::onSimulationTick);
   connect (simPlay_, &QToolButton::clicked, this, [this] {
      if (simPlaying_) {
         simPlaying_ = false;
      } else {
         if (simNow_ >= view_->cutSeconds () - 1e-6) {
            simNow_ = 0.0; // start over
         }
         simPlaying_ = true;
      }
      updateSimulationBar ();
   });
   connect (simSlider_, &QSlider::sliderMoved, this, [this] (int value) {
      seekSimulation (view_->cutSeconds () * value / 10000.0);
   });
   connect (simClose, &QToolButton::clicked, this, &MainWindow::stopSimulation);
   // Space and Esc only while the simulation is on screen.
   auto *playKey = new QShortcut (QKeySequence (Qt::Key_Space), this);
   auto *closeKey = new QShortcut (QKeySequence (Qt::Key_Escape), this);
   playKey->setEnabled (false);
   closeKey->setEnabled (false);
   connect (playKey, &QShortcut::activated, simPlay_, &QToolButton::click);
   connect (closeKey, &QShortcut::activated, this, &MainWindow::stopSimulation);
   // Faster, slower, real time.
   auto *faster = new QShortcut (QKeySequence (Qt::Key_Plus), this);
   auto *slower = new QShortcut (QKeySequence (Qt::Key_Minus), this);
   auto *realTime = new QShortcut (QKeySequence (Qt::Key_1), this);
   for (QShortcut *k : {faster, slower, realTime}) {
      k->setEnabled (false);
   }
   connect (faster, &QShortcut::activated, this, [this] {
      setSimulationSpeed (simulationSpeed () * 2.0);
      rememberSpeed (QString::number (simulationSpeed ()));
   });
   connect (slower, &QShortcut::activated, this, [this] {
      setSimulationSpeed (simulationSpeed () / 2.0);
      rememberSpeed (QString::number (simulationSpeed ()));
   });
   connect (realTime, &QShortcut::activated, this, [this] {
      setSimulationSpeed (1.0);
      rememberSpeed (QStringLiteral ("1"));
   });
   simKeys_ = {playKey, closeKey, faster, slower, realTime};

   connect (rotateLeft, &QPushButton::clicked, this, [this] { view_->rotateSelected (-1); });
   connect (rotateRight, &QPushButton::clicked, this, [this] { view_->rotateSelected (1); });
   connect (removePlaced, &QPushButton::clicked, view_, &NestView::removeSelected);
   connect (fit, &QPushButton::clicked, view_, &NestView::fitAll);
   connect (undoButton_, &QPushButton::clicked, this, &MainWindow::undo);
   connect (clearSheetsButton_, &QPushButton::clicked, this, [this] { clearSheets (); });
   connect (redoButton_, &QPushButton::clicked, this, &MainWindow::redo);
   connect (labelsButton_, &QPushButton::toggled, this, &MainWindow::setLabelsVisible);
   connect (view_, &NestView::layoutEdited, this, &MainWindow::onLayoutEdited);
   connect (view_, &NestView::selectionChanged, this, [this] (int) { updateSelectionTools (); });
   connect (view_, &NestView::sheetMenuRequested, this, &MainWindow::showSheetMenu);
   connect (view_, &NestView::message, this, [this] (const QString &text) { statusBar ()->showMessage (text, 5000); });
   connect (view_, &NestView::mouseMoved, this, [this] (double x, double y, int sheet) {
      coords_->setText (sheet >= 0 ? T ("Sheet %1   X %2   Y %3 mm").arg (sheet + 1).arg (QLocale ().toString (x, 'f', 1)).arg (QLocale ().toString (y, 'f', 1)) : QString ());
   });
   return pane;
}

QWidget *MainWindow::buildSettingsPanel ()
{
   auto *outer = new QWidget;
   outer->setObjectName (QStringLiteral ("settings"));
   outer->setAttribute (Qt::WA_StyledBackground, true);
   outer->setMinimumWidth (320);
   auto *ov = new QVBoxLayout (outer);
   ov->setContentsMargins (0, 0, 0, 0);

   // Everything fits on a normal screen; the scroll bar only appears on very small ones.
   auto *scroll = new QScrollArea;
   scroll->setObjectName (QStringLiteral ("settingsScroll"));
   scroll->setWidgetResizable (true);
   scroll->setFrameShape (QFrame::NoFrame);
   scroll->setHorizontalScrollBarPolicy (Qt::ScrollBarAlwaysOff);
   ov->addWidget (scroll);
   settingsScroll_ = scroll;

   auto *content = new QWidget;
   auto *v = new QVBoxLayout (content);
   v->setContentsMargins (10, 8, 10, 8);
   v->setSpacing (6);
   scroll->setWidget (content);

   // A muted caption on the left of a property row.
   const auto rowLabel = [] (const QString &text) {
      auto *l = new QLabel (text);
      l->setObjectName (QStringLiteral ("fieldLabel"));
      return l;
   };
   // A small icon button in the title row of a card.
   const auto cardTool = [] (const char *icon, const QString &tip) {
      auto *b = new QToolButton;
      b->setObjectName (QStringLiteral ("cardTool"));
      Theme::setIcon (b, QLatin1String (icon));
      b->setToolTip (tip);
      b->setCursor (Qt::PointingHandCursor);
      return b;
   };
   const auto propertyGrid = [] {
      auto *g = new QGridLayout;
      g->setHorizontalSpacing (8);
      g->setVerticalSpacing (6);
      g->setColumnStretch (1, 1);
      g->setColumnStretch (3, 1);
      return g;
   };

   // ---- step 2: sheet (used by both modes)
   QVBoxLayout *sheetLayout = nullptr;
   QHBoxLayout *sheetTitle = nullptr;
   auto *sheetCard = makeCard (2, T ("Sheet"), sheetLayout, &sheetTitle, true);
   sheetCard_ = sheetCard;
   sheetWidth_ = mmSpin (10, 100000, 1000, 0);
   sheetHeight_ = mmSpin (10, 100000, 600, 0);
   margin_ = mmSpin (0, 1000, 5.0);
   spacing_ = mmSpin (0, 1000, 2.0);
   sheetWidth_->setToolTip (T ("Width of the sheet (X)"));
   sheetHeight_->setToolTip (T ("Height of the sheet (Y)"));
   margin_->setToolTip (T ("Minimum distance between the parts and the edge of the sheet"));
   spacing_->setToolTip (T ("Minimum distance between two parts"));
   // Standard formats: metal sheets (mm, long side along X) and wood or plastic boards.
   sheetFormat_ = new QComboBox;
   sheetFormat_->setToolTip (T ("Commercial sheet and board sizes; or type the width and height"));
   sheetFormat_->setSizeAdjustPolicy (QComboBox::AdjustToMinimumContentsLengthWithIcon);
   sheetFormat_->setMinimumContentsLength (12);
   sheetFormat_->addItem (T ("Custom size"), QSizeF ());
   const struct {
      const char *name;
      double w, h;
   } formats[] = {
      {"Sheet 2000 × 1000 (DIN)", 2000, 1000},     {"Sheet 2500 × 1250 (medium)", 2500, 1250},
      {"Sheet 3000 × 1500 (large)", 3000, 1500},  {"Sheet 4000 × 2000", 4000, 2000},
      {"Sheet 6000 × 2000", 6000, 2000},           {"Board 2440 × 1220 (8 × 4 ft)", 2440, 1220},
      {"Board 2500 × 1250", 2500, 1250},         {"Board 1000 × 600 (desktop laser)", 1000, 600},
      {"Board 600 × 400 (small laser)", 600, 400},
   };
   for (const auto &f : formats) {
      sheetFormat_->addItem (T (f.name), QSizeF (f.w, f.h));
   }
   // The stock and the comparison of formats, at hand in the title of the card.
   auto *stockButton = cardTool ("library", T ("Sheet and remnant stock: use one for this job, keep the remnant it leaves, "
                                               "take off the sheets used (Ctrl+Shift+A)"));
   auto *formatsButton = cardTool ("formats", T ("Compare sheet formats: this job on every commercial format and on the "
                                                 "stock, by sheets, utilisation and the cost of the material"));
   auto *zonesButton = cardTool ("zones", T ("Zones to keep free on the sheet: the clamps, a damaged spot, a corner already used"));
   sheetTitle->addWidget (stockButton);
   sheetTitle->addWidget (formatsButton);
   sheetTitle->addWidget (zonesButton);
   connect (zonesButton, &QToolButton::clicked, this, &MainWindow::showSheetZones);
   connect (stockButton, &QToolButton::clicked, this, [this] { showStock (); });
   connect (formatsButton, &QToolButton::clicked, this, &MainWindow::compareSheets);
   auto *sheetGrid = propertyGrid ();
   sheetGrid->addWidget (rowLabel (T ("Format")), 0, 0);
   sheetGrid->addWidget (sheetFormat_, 0, 1, 1, 3);
   sheetGrid->addWidget (rowLabel (T ("Size")), 1, 0);
   sheetGrid->addWidget (sheetWidth_, 1, 1);
   auto *times = rowLabel (QStringLiteral ("×"));
   times->setAlignment (Qt::AlignCenter);
   sheetGrid->addWidget (times, 1, 2);
   sheetGrid->addWidget (sheetHeight_, 1, 3);
   sheetGrid->addWidget (rowLabel (T ("Edge")), 2, 0);
   sheetGrid->addWidget (margin_, 2, 1);
   sheetGrid->addWidget (rowLabel (T ("Gap")), 2, 2);
   sheetGrid->addWidget (spacing_, 2, 3);
   // What the sheet is made of: the quote, the documents and the cutting table follow it.
   material_ = new QComboBox;
   material_->setObjectName (QStringLiteral ("sheetMaterial"));
   material_->setEditable (true);
   material_->setInsertPolicy (QComboBox::NoInsert);
   material_->setToolTip (T ("The material of the sheet: the quote, the documents and the machine's cutting table follow it"));
   for (const Material &m : Quoting::materials ()) {
      material_->addItem (I18n::text (m.name.toUtf8 ().constData ()));
   }
   thickness_ = mmSpin (0.1, 300, 2.0, 2);
   thickness_->setObjectName (QStringLiteral ("sheetThickness"));
   thickness_->setToolTip (T ("Thickness of the sheet"));
   sheetGrid->addWidget (rowLabel (T ("Material")), 3, 0);
   sheetGrid->addWidget (material_, 3, 1, 1, 2);
   sheetGrid->addWidget (thickness_, 3, 3);
   cutTableInfo_ = new QLabel;
   cutTableInfo_->setObjectName (QStringLiteral ("cutTableInfo"));
   cutTableInfo_->setWordWrap (true);
   cutTableInfo_->setTextFormat (Qt::RichText);
   cutTableInfo_->setCursor (Qt::PointingHandCursor);
   connect (cutTableInfo_, &QLabel::linkActivated, this, [this] { showCutTables (); });
   sheetGrid->addWidget (cutTableInfo_, 4, 0, 1, 4);
   connect (material_->lineEdit (), &QLineEdit::editingFinished, this, &MainWindow::onMaterialChanged);
   connect (material_, QOverload<int>::of (&QComboBox::activated), this, [this] { onMaterialChanged (); });
   connect (thickness_, &QDoubleSpinBox::editingFinished, this, &MainWindow::onMaterialChanged);
   // The arrows and the wheel change it too, without finishing an edit: a moment after.
   auto *thicknessPause = new QTimer (this);
   thicknessPause->setSingleShot (true);
   thicknessPause->setInterval (500);
   connect (thicknessPause, &QTimer::timeout, this, &MainWindow::onMaterialChanged);
   connect (thickness_, QOverload<double>::of (&QDoubleSpinBox::valueChanged), thicknessPause, QOverload<>::of (&QTimer::start));
   sheetLayout->addLayout (sheetGrid);
   v->addWidget (sheetCard);

   // ---- step 3: placement, automatic or manual (the switch sits in the title of the card)
   QVBoxLayout *placeLayout = nullptr;
   QHBoxLayout *placeTitle = nullptr;
   auto *placeCard = makeCard (3, T ("Placement"), placeLayout, &placeTitle, true);

   auto *segmented = new QFrame;
   segmented->setObjectName (QStringLiteral ("segmented"));
   auto *seg = new QHBoxLayout (segmented);
   seg->setContentsMargins (2, 2, 2, 2);
   seg->setSpacing (2);
   autoTab_ = new QToolButton;
   manualTab_ = new QToolButton;
   autoTab_->setText (T ("Automatic"));
   manualTab_->setText (T ("Manual"));
   autoTab_->setToolTip (T ("The program places all the parts of the list (Ctrl+1)"));
   manualTab_->setToolTip (T ("Machining mode: you place, move and rotate the parts yourself (Ctrl+2)"));
   auto *tabs = new QButtonGroup (this);
   for (QToolButton *tab : {autoTab_, manualTab_}) {
      tab->setCheckable (true);
      tab->setCursor (Qt::PointingHandCursor);
      tabs->addButton (tab);
      seg->addWidget (tab);
   }
   autoTab_->setChecked (true);
   placeTitle->addWidget (segmented);

   modeStack_ = new QStackedWidget;

   // Automatic
   auto *autoPage = new QWidget;
   auto *av = new QVBoxLayout (autoPage);
   av->setContentsMargins (0, 0, 0, 0);
   av->setSpacing (8);
   rotations_ = new QComboBox;
   rotations_->addItem (T ("No rotation"));
   rotations_->addItem (T ("0° and 180°"));
   rotations_->addItem (T ("0°, 90°, 180°, 270°"));
   rotations_->addItem (T ("Every 45°"));
   rotations_->addItem (T ("Every 15° (irregular parts)"));
   rotations_->setItemData (4, T ("24 angles: tighter for odd shapes, slower to nest"), Qt::ToolTipRole);
   rotations_->setCurrentIndex (2);
   rotations_->setToolTip (T ("Rotations the program may apply to each part"));
   rotations_->setSizeAdjustPolicy (QComboBox::AdjustToMinimumContentsLengthWithIcon);
   rotations_->setMinimumContentsLength (8);
   optimise_ = new QSpinBox;
   optimise_->setRange (0, 3600);
   optimise_->setValue (20);
   optimise_->setSingleStep (10);
   optimise_->setSuffix (T (" s"));
   optimise_->setSpecialValueText (T ("Not optimised"));
   optimise_->setToolTip (T ("Time the program keeps trying different orders and rotations to improve the "
                             "result.\nThe best nesting so far is shown; you can stop it whenever you like.\nWith "
                             "0 it does a single quick pass."));
   auto *autoGrid = propertyGrid ();
   autoGrid->addWidget (rowLabel (T ("Rotations")), 0, 0);
   autoGrid->addWidget (rotations_, 0, 1, 1, 3);
   autoGrid->addWidget (rowLabel (T ("Optimise")), 1, 0);
   autoGrid->addWidget (optimise_, 1, 1, 1, 3);
   av->addLayout (autoGrid);
   nestButton_ = new QPushButton (T ("Nest"));
   nestButton_->setObjectName (QStringLiteral ("primary"));
   Theme::setIcon (nestButton_, QStringLiteral ("play"), true);
   nestButton_->setIconSize (QSize (16, 16));
   nestButton_->setCursor (Qt::PointingHandCursor);
   nestButton_->setToolTip (T ("Places all the parts of the list automatically (F5)"));
   av->addWidget (nestButton_);
   progress_ = new QProgressBar;
   progress_->setTextVisible (true);
   progress_->setVisible (false);
   av->addWidget (progress_);
   modeStack_->addWidget (autoPage);

   // Manual
   auto *manualPage = new QWidget;
   auto *mv = new QVBoxLayout (manualPage);
   mv->setContentsMargins (0, 0, 0, 0);
   mv->setSpacing (6);
   collision_ = new ToggleSwitch (T ("Collision"));
   collision_->setChecked (true);
   collisionText_ = hintLabel ();
   auto *manualRow = new QHBoxLayout;
   manualRow->setSpacing (6);
   manualRow->addWidget (collision_);
   manualRow->addStretch (1);
   auto *sheetsLabel = rowLabel (T ("Sheets"));
   auto *lessSheets = iconButton (QString (), "sheet-remove", T ("Remove the last sheet (if it is empty)"));
   auto *moreSheets = iconButton (QString (), "sheet-add", T ("Add a sheet"));
   lessSheets->setObjectName (QStringLiteral ("compact"));
   moreSheets->setObjectName (QStringLiteral ("compact"));
   sheetCount_ = new QLabel;
   sheetCount_->setObjectName (QStringLiteral ("selectionName"));
   sheetCount_->setAlignment (Qt::AlignCenter);
   sheetCount_->setMinimumWidth (24);
   manualRow->addWidget (sheetsLabel);
   manualRow->addWidget (lessSheets);
   manualRow->addWidget (sheetCount_);
   manualRow->addWidget (moreSheets);
   mv->addLayout (manualRow);
   mv->addWidget (collisionText_);
   auto *keys = hintLabel (T ("R turns · arrows move · Del removes"));
   keys->setToolTip (T ("Drag parts from the list onto the sheet and drag placed ones to move them.\nR turns "
                        "90° (Shift+R the other way) · the arrows move it 1 mm (Shift: 10 mm; Ctrl+Shift: "
                        "until it touches) · Del removes · Esc deselects."));
   mv->addWidget (keys);
   modeStack_->addWidget (manualPage);
   placeLayout->addWidget (modeStack_);
   // A stacked widget is as tall as its tallest page; make it follow the page on show instead.
   const auto fitPage = [this] (int current) {
      for (int i = 0; i < modeStack_->count (); ++i) {
         modeStack_->widget (i)->setSizePolicy (QSizePolicy::Preferred, i == current ? QSizePolicy::Preferred : QSizePolicy::Ignored);
      }
      modeStack_->adjustSize ();
   };
   connect (modeStack_, &QStackedWidget::currentChanged, this, fitPage);
   fitPage (0);
   v->addWidget (placeCard);

   // ---- step 4: cutting: the machine, the order and the options, as chips
   QVBoxLayout *cutLayout = nullptr;
   QHBoxLayout *cutTitle = nullptr;
   auto *cutCard = makeCard (4, T ("Cut"), cutLayout, &cutTitle, true);
   simulateButton_ = iconButton (T ("Simulate"), "play", T ("Plays the cut over the sheets (F6)"));
   simulateButton_->setObjectName (QStringLiteral ("compact"));
   cutTitle->addWidget (simulateButton_);
   machineButton_ = new QPushButton;
   machineButton_->setObjectName (QStringLiteral ("machineChip"));
   Theme::setIcon (machineButton_, QStringLiteral ("machine"));
   machineButton_->setCursor (Qt::PointingHandCursor);
   machineButton_->setToolTip (T ("Speeds, piercing, lead-in and cost of the cutting machine"));
   machineButton_->setSizePolicy (QSizePolicy::Ignored, QSizePolicy::Fixed);
   cutOrder_ = new QComboBox;
   cutOrder_->addItem (Theme::icon (QStringLiteral ("route")), T ("Shortest (least travel)"));
   cutOrder_->addItem (Theme::icon (QStringLiteral ("route")), T ("By columns, from left to right"));
   cutOrder_->addItem (Theme::icon (QStringLiteral ("route")), T ("Spread the heat over the sheet"));
   cutOrder_->setItemData (0, T ("The nearest part next: the least travel with the head off"), Qt::ToolTipRole);
   cutOrder_->setItemData (1, T ("Goes in bands: what is cut stays behind and the remnant is cut last"), Qt::ToolTipRole);
   cutOrder_->setItemData (2, T ("Jumps far from the last cut so that the sheet does not heat up in one area and "
                                 "warp.\nMore travel; the holes of a part still go together, before its contour."),
                          Qt::ToolTipRole);
   cutOrder_->setToolTip (T ("Cutting order"));
   cutOrder_->setSizeAdjustPolicy (QComboBox::AdjustToMinimumContentsLengthWithIcon);
   cutOrder_->setMinimumContentsLength (10);
   cutOrder_->setCurrentIndex (std::clamp (QSettings ().value (QStringLiteral ("corte/orden"), 0).toInt (), 0, 2));
   connect (cutOrder_, QOverload<int>::of (&QComboBox::currentIndexChanged), this, [this] (int i) {
      QSettings ().setValue (QStringLiteral ("corte/orden"), i);
      updateCutPanel ();
      updateWindowTitle ();
   });
   auto *cutGrid = propertyGrid ();
   cutGrid->addWidget (rowLabel (T ("Machine")), 0, 0);
   cutGrid->addWidget (machineButton_, 0, 1, 1, 3);
   cutGrid->addWidget (rowLabel (T ("Order")), 1, 0);
   cutGrid->addWidget (cutOrder_, 1, 1, 1, 3);
   cutLayout->addLayout (cutGrid);
   // The options of the cut as chips: on (coloured) or off. They are the actions of the Cut
   // menu, joined to them in arrangeMenus ().
   const auto chip = [] (const char *icon, const QString &text) {
      auto *c = new QToolButton;
      c->setObjectName (QStringLiteral ("chip"));
      c->setCheckable (true);
      c->setText (text);
      c->setToolButtonStyle (Qt::ToolButtonTextBesideIcon);
      c->setSizePolicy (QSizePolicy::Expanding, QSizePolicy::Fixed);
      c->setCursor (Qt::PointingHandCursor);
      Theme::setIcon (c, QLatin1String (icon));
      return c;
   };
   routeChip_ = chip ("route", T ("Path"));
   remnantChip_ = chip ("remnant", T ("Remnant line"));
   markChip_ = chip ("engrave", T ("Numbers"));
   bendChip_ = chip ("ruler", T ("Bend lines"));
   commonChip_ = chip ("common", T ("Common line"));
   skeletonChip_ = chip ("skeleton", T ("Skeleton"));
   skeletonChip_->setContextMenuPolicy (Qt::CustomContextMenu);
   shieldChip_ = chip ("shield", T ("Shield"));
   shieldChip_->setContextMenuPolicy (Qt::CustomContextMenu);
   connect (shieldChip_, &QWidget::customContextMenuRequested, this, &MainWindow::showShieldSettings);
   auto *chipBox = new QWidget;
   auto *chips = new FlowLayout (chipBox, 6);
   for (QToolButton *c : {routeChip_, remnantChip_, markChip_, bendChip_, commonChip_, skeletonChip_, shieldChip_}) {
      c->setSizePolicy (QSizePolicy::Preferred, QSizePolicy::Fixed);
      chips->addWidget (c);
   }
   cutLayout->addWidget (chipBox);
   v->addWidget (cutCard);

   // The result, one button under the cut: it unfolds the report over the view (F7).
   reportButton_ = new QPushButton;
   reportButton_->setObjectName (QStringLiteral ("reportButton"));
   reportButton_->setCheckable (true);
   reportButton_->setCursor (Qt::PointingHandCursor);
   reportButton_->setToolTip (T ("What the nesting and the cut say: remnant, warnings, metres, programs and the time of each sheet (F7)"));
   {
      auto *rh = new QHBoxLayout (reportButton_);
      rh->setContentsMargins (12, 8, 12, 8);
      rh->setSpacing (10);
      auto *icon = new QLabel;
      icon->setPixmap (Theme::icon (QStringLiteral ("doc")).pixmap (20, 20));
      icon->setObjectName (QStringLiteral ("reportIcon"));
      reportIcon_ = icon;
      auto *texts = new QVBoxLayout;
      texts->setSpacing (0);
      auto *title = new QLabel (T ("Result report"));
      title->setObjectName (QStringLiteral ("reportTitle"));
      reportSubtitle_ = new QLabel;
      reportSubtitle_->setObjectName (QStringLiteral ("reportSubtitle"));
      reportSubtitle_->setSizePolicy (QSizePolicy::Ignored, QSizePolicy::Preferred);
      texts->addWidget (title);
      texts->addWidget (reportSubtitle_);
      auto *chevron = new QLabel;
      chevron->setPixmap (Theme::icon (QStringLiteral ("chevron-right")).pixmap (14, 14));
      reportChevron_ = chevron;
      rh->addWidget (icon);
      rh->addLayout (texts, 1);
      rh->addWidget (chevron);
      for (QLabel *l : {icon, title, reportSubtitle_, chevron}) {
         l->setAttribute (Qt::WA_TransparentForMouseEvents);
      }
   }
   reportButton_->setMinimumHeight (reportButton_->layout ()->sizeHint ().height ());
   connect (reportButton_, &QPushButton::toggled, this, &MainWindow::showReport);
   v->addWidget (reportButton_);

   v->addStretch (1);

   auto *clock = new QTimer (this);
   clock->setInterval (30 * 1000);
   connect (clock, &QTimer::timeout, this, &MainWindow::updateFinishTime);
   clock->start ();

   // ---- connections
   connect (sheetWidth_, QOverload<double>::of (&QDoubleSpinBox::valueChanged), this, [this] { onSheetChanged (true); });
   connect (sheetHeight_, QOverload<double>::of (&QDoubleSpinBox::valueChanged), this, [this] { onSheetChanged (true); });
   connect (sheetFormat_, QOverload<int>::of (&QComboBox::activated), this, [this] (int index) {
      const QSizeF size = sheetFormat_->itemData (index).toSizeF ();
      if (size.isEmpty ()) {
         return;
      }
      {
         const QSignalBlocker a (sheetWidth_), b (sheetHeight_);
         sheetWidth_->setValue (size.width ());
         sheetHeight_->setValue (size.height ());
      }
      onSheetChanged (true);
   });
   syncSheetFormat ();
   connect (margin_, QOverload<double>::of (&QDoubleSpinBox::valueChanged), this, [this] { onSheetChanged (false); });
   connect (spacing_, QOverload<double>::of (&QDoubleSpinBox::valueChanged), this, [this] { onSheetChanged (false); });
   connect (autoTab_, &QToolButton::clicked, this, [this] { setManualMode (false); });
   connect (manualTab_, &QToolButton::clicked, this, [this] { setManualMode (true); });
   connect (nestButton_, &QPushButton::clicked, this, &MainWindow::onNestClicked);
   connect (collision_, &ToggleSwitch::toggled, this, [this] (bool on) {
      view_->setCollision (on);
      collisionText_->setText (on ? T ("Parts cannot overlap, but they can go inside the holes of others. If you drop one on "
                                       "top of another, it slides to the nearest free spot.")
                                  : T ("Parts stay where you drop them, even if they overlap or go out of the sheet. Those "
                                       "cases are marked in red."));
   });
   emit collision_->toggled (collision_->isChecked ()); // initial text
   connect (moreSheets, &QPushButton::clicked, this, [this] {
      layout_.addSheet ();
      view_->refresh ();
      onLayoutEdited ();
   });
   connect (lessSheets, &QPushButton::clicked, this, [this] {
      if (!layout_.removeLastSheet ()) {
         statusBar ()->showMessage (layout_.sheetCount () <= 1 ? T ("At least one sheet must remain")
                                                               : T ("The last sheet has parts: remove them first"),
                                    5000);
         return;
      }
      view_->refresh ();
      onLayoutEdited ();
   });
   connect (simulateButton_, &QPushButton::clicked, this, [this] { simBar_->isVisible () ? stopSimulation () : startSimulation (); });
   connect (machineButton_, &QPushButton::clicked, this, &MainWindow::onMachineSettings);
   // Never narrower than its content: the view in the middle gives way instead (otherwise the
   // fields were cut off on the right in narrow windows).
   outer->setMinimumWidth (std::max (320, content->minimumSizeHint ().width () + scroll->verticalScrollBar ()->sizeHint ().width () + 4));
   return outer;
}

void MainWindow::buildMenus ()
{
   // The menus follow the same order as the window: file, parts, placement, view.
   QMenu *file = menuBar ()->addMenu (T ("&File"));
   newAction_ = file->addAction (T ("&New project"), this, [this] { newProject (); });
   newAction_->setShortcut (QKeySequence::New);
   openAction_ = file->addAction (T ("&Open project or parts…"), this, &MainWindow::onOpenSvg);
   openAction_->setShortcut (QKeySequence::Open);
   recentMenu_ = file->addMenu (T ("Open &recent"));
   connect (recentMenu_, &QMenu::aboutToShow, this, &MainWindow::fillRecentMenu);
   fillRecentMenu ();
   file->addSeparator ();
   saveProjectAction_ = file->addAction (T ("&Save project"), this, [this] { onSaveProject (false); });
   saveProjectAction_->setShortcut (QKeySequence::Save);
   saveAsAction_ = file->addAction (T ("Save project &as…"), this, [this] { onSaveProject (true); });
   saveAsAction_->setShortcut (QKeySequence (QStringLiteral ("Ctrl+Shift+S")));
   saveAction_ = file->addAction (T ("Save part &list (SVG)…"), this, &MainWindow::onSaveParts);
   file->addSeparator ();
   exportAction_ = file->addAction (T ("E&xport result (SVG)…"), this, &MainWindow::onExport);
   exportAction_->setShortcut (QKeySequence (QStringLiteral ("Ctrl+E")));
   dxfAction_ = file->addAction (T ("Export result (&DXF)…"), this, &MainWindow::onExportDxf);
   dxfAction_->setShortcut (QKeySequence (QStringLiteral ("Ctrl+Shift+E")));
   flatDxfAction_ = file->addAction (T ("Export &flat patterns (DXF)…"), this, [this] {
      if (parts_.empty ()) {
         statusBar ()->showMessage (T ("There are no parts in the list"), 4000);
         return;
      }
      QSettings settings;
      const QString base = projectPath_.isEmpty () ? T ("flat_patterns") : QFileInfo (projectPath_).completeBaseName () + T ("_flat");
      const QString folder = QFileInfo (settings.value (QStringLiteral ("export/lastFlatDxf")).toString ()).absolutePath ();
      const QString path = FileDialogs::getSaveFileName (this, T ("Export flat patterns"),
                                                         settings.contains (QStringLiteral ("export/lastFlatDxf")) ? folder + QLatin1Char ('/') + base + T (".dxf") : base + T (".dxf"),
                                                         T ("DXF drawing (*.dxf)"));
      if (path.isEmpty ()) {
         return;
      }
      settings.setValue (QStringLiteral ("export/lastFlatDxf"), path);
      if (exportFlatPatterns (path)) {
         statusBar ()->showMessage (T ("Flat patterns saved in %1 (bend lines on BEND_UP_90, BEND_DOWN_45... layers)").arg (FileDialogs::shown (path)), 8000);
      } else {
         QMessageBox::warning (this, T ("Nestalis"), T ("Could not write the file:\n%1").arg (path));
      }
   });
   gcodeAction_ = file->addAction (T ("Export &cutting program (G-code)…"), this, &MainWindow::onExportGcode);
   gcodeAction_->setShortcut (QKeySequence (QStringLiteral ("Ctrl+G")));
   quoteAction_ = file->addAction (T ("&Quote (PDF)…"), this, &MainWindow::onQuote);
   quoteAction_->setShortcut (QKeySequence (QStringLiteral ("Ctrl+P")));
   workshopAction_ = file->addAction (T ("&Shop sheet (PDF)…"), this, [this] {
      if (layout_.items ().empty ()) {
         statusBar ()->showMessage (T ("There are no parts on the sheet"), 4000);
         return;
      }
      const QString base = projectPath_.isEmpty () ? T ("shop_sheet") : QFileInfo (projectPath_).completeBaseName () + T ("_shop");
      const QString path = FileDialogs::getSaveFileName (this, T ("Shop sheet"), base + T (".pdf"), T ("PDF (*.pdf)"));
      if (path.isEmpty ()) {
         return;
      }
      if (exportWorkSheet (path)) {
         statusBar ()->showMessage (T ("Shop sheet saved in %1").arg (FileDialogs::shown (path)), 6000);
      } else {
         QMessageBox::warning (this, T ("Nestalis"), T ("Could not write the file:\n%1").arg (path));
      }
   });
   workshopAction_->setShortcut (QKeySequence (QStringLiteral ("Ctrl+T")));
   drawingsAction_ = file->addAction (T ("Part &drawings (PDF)…"), this, [this] {
      if (parts_.empty ()) {
         statusBar ()->showMessage (T ("There are no parts in the list"), 4000);
         return;
      }
      const QString base = projectPath_.isEmpty () ? T ("part_drawings") : QFileInfo (projectPath_).completeBaseName () + T ("_drawings");
      const QString path = FileDialogs::getSaveFileName (this, T ("Part drawings"), base + T (".pdf"), T ("PDF (*.pdf)"));
      if (path.isEmpty ()) {
         return;
      }
      if (exportPartDrawings (path)) {
         statusBar ()->showMessage (T ("Part drawings saved in %1").arg (FileDialogs::shown (path)), 6000);
      } else {
         QMessageBox::warning (this, T ("Nestalis"), T ("Could not write the file:\n%1").arg (path));
      }
   });
   bendSheetAction_ = file->addAction (T ("&Bending sheet (PDF)…"), this, [this] {
      if (std::none_of (parts_.begin (), parts_.end (), [] (const Part &p) { return !nestalis::foldingLines (p).empty (); })) {
         statusBar ()->showMessage (T ("No part has bend lines with an angle"), 5000);
         return;
      }
      const QString base = projectPath_.isEmpty () ? T ("bending_sheet") : QFileInfo (projectPath_).completeBaseName () + T ("_bending");
      const QString path = FileDialogs::getSaveFileName (this, T ("Bending sheet"), base + T (".pdf"), T ("PDF (*.pdf)"));
      if (path.isEmpty ()) {
         return;
      }
      if (exportBendSheet (path)) {
         statusBar ()->showMessage (T ("Bending sheet saved in %1").arg (FileDialogs::shown (path)), 6000);
      } else {
         QMessageBox::warning (this, T ("Nestalis"), T ("Could not write the file:\n%1").arg (path));
      }
   });
   csvAction_ = file->addAction (T ("Part list and costs (&CSV, Excel)…"), this, [this] {
      if (layout_.items ().empty ()) {
         statusBar ()->showMessage (T ("There are no parts on the sheet"), 4000);
         return;
      }
      const QString base = projectPath_.isEmpty () ? T ("parts") : QFileInfo (projectPath_).completeBaseName ();
      const QString path = FileDialogs::getSaveFileName (this, T ("Part list and costs"), base + T (".csv"), T ("CSV (*.csv)"));
      if (path.isEmpty ()) {
         return;
      }
      if (exportCsv (path)) {
         statusBar ()->showMessage (T ("List saved in %1").arg (FileDialogs::shown (path)), 6000);
      } else {
         QMessageBox::warning (this, T ("Nestalis"), T ("Could not write the file:\n%1").arg (path));
      }
   });
   labelsPdfAction_ = file->addAction (T ("Barcode &labels (PDF)…"), this, [this] {
      if (layout_.items ().empty ()) {
         statusBar ()->showMessage (T ("There are no parts on the sheet"), 4000);
         return;
      }
      QMessageBox ask (QMessageBox::Question, T ("Labels"), T ("One label for each cut part or one for each part type?"),
                       QMessageBox::Cancel, this);
      int kinds = 0;
      for (int n : Labels::partNumbers (layout_)) {
         kinds += n > 0;
      }
      QPushButton *each = ask.addButton (T ("One per part (%1)").arg (layout_.items ().size ()), QMessageBox::AcceptRole);
      ask.addButton (T ("One per type (%1)").arg (kinds), QMessageBox::AcceptRole);
      ask.button (QMessageBox::Cancel)->setText (T ("Cancel"));
      ask.exec ();
      if (ask.clickedButton () == ask.button (QMessageBox::Cancel)) {
         return;
      }
      const bool perPiece = ask.clickedButton () == each;
      const QString base = projectPath_.isEmpty () ? T ("labels") : QFileInfo (projectPath_).completeBaseName () + T ("_labels");
      const QString path = FileDialogs::getSaveFileName (this, T ("Labels"), base + T (".pdf"), T ("PDF (*.pdf)"));
      if (path.isEmpty ()) {
         return;
      }
      if (exportLabels (path, perPiece)) {
         statusBar ()->showMessage (T ("Labels saved in %1").arg (FileDialogs::shown (path)), 6000);
      } else {
         QMessageBox::warning (this, T ("Nestalis"), T ("Could not write the file:\n%1").arg (path));
      }
   });
   file->addSeparator ();
   QAction *quit = file->addAction (T ("&Quit"), this, &QWidget::close);
   quitAction_ = quit;
   quit->setVisible (!FileDialogs::inBrowser ()); // a web page is closed as the browser closes pages
   // Files dropped onto a web page come this way (on the desktop, through dropEvent()).
   FileDialogs::watchDrops (this, [this] (const QStringList &paths) {
      if (job_) {
         return;
      }
      for (const QString &f : paths) {
         if (f.endsWith (QLatin1String (".svg"), Qt::CaseInsensitive) || f.endsWith (QLatin1String (".dxf"), Qt::CaseInsensitive) ||
             f.endsWith (QLatin1String (".nestalis"), Qt::CaseInsensitive) || isCncProgram (f)) {
            loadSvgFile (f);
         }
      }
   });
   quit->setShortcut (QKeySequence (QStringLiteral ("Ctrl+Q")));

   QMenu *edit = menuBar ()->addMenu (T ("&Edit"));
   undoAction_ = edit->addAction (T ("&Undo"), this, &MainWindow::undo);
   undoAction_->setShortcut (QKeySequence::Undo);
   redoAction_ = edit->addAction (T ("&Redo"), this, &MainWindow::redo);
   redoAction_->setShortcuts ({QKeySequence (QStringLiteral ("Ctrl+Y")), QKeySequence (QStringLiteral ("Ctrl+Shift+Z"))});

   QMenu *parts = menuBar ()->addMenu (T ("&Parts"));
   drawAction_ = parts->addAction (T ("&Draw a new part…"), this, &MainWindow::onDrawPart);
   drawAction_->setShortcut (QKeySequence (QStringLiteral ("Ctrl+D")));
   libraryAction_ = parts->addAction (T ("Parts &library…"), this, [this] {
      PartLibraryDialog dialog (this);
      connect (&dialog, &PartLibraryDialog::added, this, [this] (const Part &part) { addParts ({part}, T ("library")); });
      if (dialog.exec () == QDialog::Accepted) {
         const Part part = dialog.part ();
         if (!part.shape.IsPolygonEmpty ()) {
            addParts ({part}, T ("library"));
         }
      }
   });
   libraryAction_->setShortcut (QKeySequence (QStringLiteral ("Ctrl+B")));
   textAction_ = parts->addAction (T ("&Text to parts…"), this, [this] {
      TextPartsDialog dialog (this);
      if (dialog.exec () == QDialog::Accepted && !dialog.parts ().empty ()) {
         addParts (dialog.parts (), dialog.sourceName ());
      }
   });
   textAction_->setShortcut (QKeySequence (QStringLiteral ("Ctrl+Shift+T")));
   imageAction_ = parts->addAction (T ("&Image to part…"), this, [this] {
      ImagePartsDialog dialog (this);
      if (dialog.exec () == QDialog::Accepted && !dialog.parts ().empty ()) {
         addParts (dialog.parts (), T ("image “%1”").arg (dialog.sourceName ()));
      }
   });
   imageAction_->setShortcut (QKeySequence (QStringLiteral ("Ctrl+Shift+I")));
   bentAction_ = parts->addAction (T ("&Bent part…"), this, [this] {
      const QuoteSettings quote = Quoting::loadSettings ();
      BentPartDialog dialog (quote.material.thickness, quote.material.density, this);
      if (dialog.exec () == QDialog::Accepted && dialog.pattern ().problem.empty ()) {
         addParts ({dialog.part ()}, T ("bent part"));
      }
   });
   bentAction_->setShortcut (QKeySequence (QStringLiteral ("Ctrl+Shift+B")));
   partInfoAction_ = parts->addAction (T ("Part &details…"), this, [this] { showPartInfo (selectedRow ()); });
   partInfoAction_->setShortcut (QKeySequence (QStringLiteral ("Alt+Return")));
   partInfoAction_->setToolTip (T ("Size, area, cut length, weight and cost of the selected part, and how many fit on one sheet"));
   Ribbon::setIcon (partInfoAction_, QStringLiteral ("dims"));
   partInfoAction_->setIconText (T ("Details"));
   checkAction_ = parts->addAction (T ("&Check the parts…"), this, [this] { showPartCheck (selectedRow ()); });
   checkAction_->setShortcut (QKeySequence (Qt::Key_F8));
   checkAction_->setToolTip (T ("What may not cut well: holes smaller than the thickness, thin webs, narrow slots, parts "
                                "bigger than the sheet…"));
   Ribbon::setIcon (checkAction_, QStringLiteral ("check"));
   checkAction_->setIconText (T ("Check"));
   editAction_ = parts->addAction (T ("&Edit selected part…"), this, [this] { editPart (selectedRow ()); });
   removeAction_ = parts->addAction (T ("&Remove selected part"), this, &MainWindow::onRemoveSelected);
   mirrorAction_ = parts->addAction (T ("Add the &mirror image"), this, [this] { addMirroredPart (selectedRow ()); });
   mirrorAction_->setShortcut (QKeySequence (QStringLiteral ("Ctrl+M")));
   mirrorAction_->setToolTip (T ("Adds to the list the selected part seen in a mirror: the left-hand and the "
                                 "right-hand of the same bracket"));
   Ribbon::setIcon (mirrorAction_, QStringLiteral ("mirror"));
   parts->addSeparator ();
   clearAction_ = parts->addAction (T ("&Empty the list"), this, &MainWindow::onClearParts);

   QMenu *place = menuBar ()->addMenu (T ("&Placement"));
   nestAction_ = place->addAction (T ("&Nest automatically"), this, &MainWindow::onNestClicked);
   nestAction_->setShortcut (QKeySequence (Qt::Key_F5));
   fillAction_ = place->addAction (T ("&Fill the sheet with the selected part"), this, [this] { fillSheet (selectedRow ()); });
   fillAction_->setShortcut (QKeySequence (QStringLiteral ("Ctrl+Shift+F")));
   clearSheetsAction_ = place->addAction (T ("&Clear the sheets (un-nest)"), this, [this] { clearSheets (); });
   clearSheetsAction_->setShortcut (QKeySequence (QStringLiteral ("Ctrl+Shift+Del")));
   clearSheetsAction_->setEnabled (false);
   compareSheetsAction_ = place->addAction (T ("Compare sheet &formats…"), this, &MainWindow::compareSheets);
   zonesAction_ = place->addAction (T ("&Zones to keep free on the sheet…"), this, &MainWindow::showSheetZones);
   place->addSeparator ();
   autoAction_ = place->addAction (T ("A&utomatic mode"), this, [this] { setManualMode (false); });
   manualAction_ = place->addAction (T ("&Manual mode (machining)"), this, [this] { setManualMode (true); });
   autoAction_->setShortcut (QKeySequence (QStringLiteral ("Ctrl+1")));
   manualAction_->setShortcut (QKeySequence (QStringLiteral ("Ctrl+2")));
   auto *modes = new QActionGroup (this);
   for (QAction *a : {autoAction_, manualAction_}) {
      a->setCheckable (true);
      modes->addAction (a);
   }
   autoAction_->setChecked (true);

   QMenu *viewMenu = menuBar ()->addMenu (T ("&View"));
   fitAction_ = viewMenu->addAction (T ("&Fit to window"), view_, &NestView::fitAll);
   fitAction_->setShortcut (QKeySequence (Qt::Key_F));
   labelsAction_ = viewMenu->addAction (T ("Part &names"), this, [this] (bool on) { setLabelsVisible (on); });
   labelsAction_->setCheckable (true);
   labelsAction_->setShortcut (QKeySequence (QStringLiteral ("Ctrl+L")));
   dimsAction_ = viewMenu->addAction (T ("&Dimensions of the selected part"), this, [this] (bool on) {
      view_->setDimensionsVisible (on);
      QSettings ().setValue (QStringLiteral ("vista/cotas"), on);
   });
   dimsAction_->setCheckable (true);
   dimsAction_->setShortcut (QKeySequence (QStringLiteral ("Ctrl+Shift+D")));
   dimsAction_->setChecked (QSettings ().value (QStringLiteral ("vista/cotas"), true).toBool ());
   view_->setDimensionsVisible (dimsAction_->isChecked ());
   measureAction_ = viewMenu->addAction (T ("&Measure"), this, [this] (bool on) { view_->setMeasuring (on); });
   measureAction_->setCheckable (true);
   measureAction_->setShortcut (QKeySequence (Qt::Key_M));
   connect (view_, &NestView::measuringChanged, measureAction_, &QAction::setChecked);
   viewMenu->addSeparator ();
   routeAction_ = viewMenu->addAction (T ("Show cutting &path"), this, [this] (bool on) { setCutPathVisible (on); });
   routeAction_->setCheckable (true);
   routeAction_->setShortcut (QKeySequence (QStringLiteral ("Ctrl+R")));
   remnantAction_ = viewMenu->addAction (T ("Re&mnant line"), this, [this] (bool on) { setRemnantCut (on); });
   remnantAction_->setCheckable (true);
   remnantAction_->setShortcut (QKeySequence (QStringLiteral ("Ctrl+Shift+R")));
   skeletonStep_ = std::clamp (QSettings ().value (QStringLiteral ("corte/esqueletoPaso"), 300.0).toDouble (), 50.0, 5000.0);
   skeletonAction_ = viewMenu->addAction (T ("Cut up the &skeleton"), this, [this] (bool on) { setSkeletonCut (on); });
   skeletonAction_->setCheckable (true);
   skeletonAction_->setShortcut (QKeySequence (QStringLiteral ("Ctrl+Shift+X")));
   skeletonAction_->setToolTip (T ("After the parts, cuts the leftover frame of the sheet into pieces, so it comes off the table "
                                   "by hand or falls through the slats (the remnant is kept whole)"));
   reportAction_ = viewMenu->addAction (T ("Result &report"), this, [this] (bool on) { showReport (on); });
   reportAction_->setCheckable (true);
   reportAction_->setShortcut (QKeySequence (Qt::Key_F7));
   reportAction_->setToolTip (T ("What the nesting and the cut say: remnant, warnings, metres, programs and the time of each sheet (F7)"));
   heatAction_ = viewMenu->addAction (T ("&Heat map in the simulation"), this, [this] (bool on) {
      view_->setHeatVisible (on);
      QSettings ().setValue (QStringLiteral ("simulacion/calor"), on);
   });
   heatAction_->setCheckable (true);
   heatAction_->setShortcut (QKeySequence (QStringLiteral ("Ctrl+Shift+H")));
   heatAction_->setChecked (QSettings ().value (QStringLiteral ("simulacion/calor"), false).toBool ());
   view_->setHeatVisible (heatAction_->isChecked ());
   compareAction_ = viewMenu->addAction (T ("Com&pare machines…"), this, [this] {
      if (layout_.items ().empty ()) {
         statusBar ()->showMessage (T ("There are no parts on the sheet"), 4000);
         return;
      }
      QApplication::setOverrideCursor (Qt::WaitCursor);
      std::vector<MachineResult> results = compareMachines ();
      QApplication::restoreOverrideCursor ();
      MachineCompareDialog dialog (std::move (results), this);
      if (dialog.exec () == QDialog::Accepted && dialog.chosen ()) {
         MachineProfile m = dialog.chosen ()->machine;
         m.params.leadIn = MachineDialog::presets ().empty () ? m.params.leadIn : [&] {
            for (const MachineProfile &p : MachineDialog::presets ()) {
               if (p.name == m.name) {
                  return p.params.leadIn; // the clamp to the spacing was for the comparison only
               }
            }
            return m.params.leadIn;
         }();
         setMachine (m);
         statusBar ()->showMessage (T ("Machine: %1").arg (m.name), 5000);
      }
   });
   compareAction_->setShortcut (QKeySequence (QStringLiteral ("Ctrl+Shift+M")));
   commonAction_ = viewMenu->addAction (T ("&Common-line cutting"), this, [this] (bool on) {
      const double kerf = machine_.params.kerf;
      if (on && std::abs (spacing_->value () - kerf) > 0.005 && !job_) {
         // Shared edges need the parts one kerf apart: offer to set it and nest again.
         QMessageBox ask (QMessageBox::Question, T ("Common-line cutting"),
                          T ("To cut on a common line, the parts must be exactly one kerf apart (%1 mm): so the "
                             "cut of one is the edge of its neighbour.\n\nSet the gap between parts to %1 mm%2?")
                                .arg (number (kerf, 2))
                                .arg (manualMode_ ? QString () : T (" and nest again")),
                          QMessageBox::NoButton, this);
         QPushButton *yes = ask.addButton (T ("Yes, adjust"), QMessageBox::AcceptRole);
         ask.addButton (T ("Keep the gap"), QMessageBox::RejectRole);
         ask.exec ();
         if (ask.clickedButton () == yes) {
            spacing_->setValue (kerf);
            setCommonLine (true);
            if (!manualMode_) {
               onNestClicked ();
            }
            return;
         }
      }
      setCommonLine (on);
   });
   commonAction_->setCheckable (true);
   commonAction_->setShortcut (QKeySequence (QStringLiteral ("Ctrl+Shift+L")));
   shieldAction_ = viewMenu->addAction (T ("Head &shield"), this, [this] (bool on) { setHeadShield (on); });
   shieldAction_->setCheckable (true);
   shieldAction_->setShortcut (QKeySequence (QStringLiteral ("Ctrl+Shift+U")));
   shieldSettingsAction_ = new QAction (T ("Head shield &settings…"), this);
   Ribbon::setIcon (shieldSettingsAction_, QStringLiteral ("shield"));
   shieldSettingsAction_->setIconText (T ("Shield…"));
   shieldSettingsAction_->setToolTip (T ("The slats of the table, the clearance of the head, the micro-joints for parts that "
                                         "would tip… and how many of the job's pieces may tip"));
   connect (shieldSettingsAction_, &QAction::triggered, this, &MainWindow::showShieldSettings);
   markAction_ = viewMenu->addAction (T ("&Engrave each part’s number"), this, [this] (bool on) { setMarkNumbers (on); });
   markAction_->setCheckable (true);
   markAction_->setShortcut (QKeySequence (QStringLiteral ("Ctrl+Shift+G")));
   markBends_ = QSettings ().value (QStringLiteral ("corte/plegado"), true).toBool ();
   markBendsAction_ = viewMenu->addAction (T ("Engrave the &bend lines"), this, [this] (bool on) {
      markBends_ = on;
      QSettings ().setValue (QStringLiteral ("corte/plegado"), on);
      updateCutPanel ();
      view_->refresh ();
   });
   markBendsAction_->setCheckable (true);
   markBendsAction_->setChecked (markBends_);
   markBendsAction_->setToolTip (T ("The bend and marking lines of the parts (from the layers of the DXF) are engraved "
                                    "before cutting, for the press brake"));
   simAction_ = viewMenu->addAction (T ("&Simulate the cut"), this, [this] { simBar_->isVisible () ? stopSimulation () : startSimulation (); });
   simAction_->setShortcut (QKeySequence (Qt::Key_F6));
   machineAction_ = viewMenu->addAction (T ("Cutting machine…"), this, &MainWindow::onMachineSettings);
   cutTablesAction_ = viewMenu->addAction (T ("Cutting tables…"), this, &MainWindow::showCutTables);
   cutTablesAction_->setIconText (T ("Cutting tables"));
   cutTablesAction_->setIcon (Theme::icon (QStringLiteral ("table")));
   cutTablesAction_->setToolTip (T ("Speed, pierce, kerf, power and gas for each material and thickness: the machine follows its table"));
   pressAction_ = viewMenu->addAction (T ("Press brake…"), this, [this] {
      PressBrakeDialog dialog (Quoting::loadSettings ().material.thickness, this);
      if (dialog.exec () == QDialog::Accepted) {
         updatePartFlags ();
         statusBar ()->showMessage (T ("Press brake saved"), 4000);
      }
   });
   viewMenu->addSeparator ();
   paletteAction_ = viewMenu->addAction (T ("&Find a command…"), this, &MainWindow::showCommandPalette);
   paletteAction_->setShortcuts ({QKeySequence (QStringLiteral ("Ctrl+K")), QKeySequence (QStringLiteral ("Ctrl+Shift+P"))});
   viewMenu->addSeparator ();
   darkAction_ = viewMenu->addAction (T ("&Dark theme"), this, [this] { setTheme (Theme::Mode::Dark); });
   lightAction_ = viewMenu->addAction (T ("&Light theme"), this, [this] { setTheme (Theme::Mode::Light); });
   auto *themes = new QActionGroup (this);
   for (QAction *a : {darkAction_, lightAction_}) {
      a->setCheckable (true);
      themes->addAction (a);
   }
   themeAction_ = new QAction (this);
   connect (themeAction_, &QAction::triggered, this, [this] { setTheme (Theme::isDark () ? Theme::Mode::Light : Theme::Mode::Dark); });

   // Icons (also shown in the menus), short texts for the ribbon and what each one does.
   struct Look {
      QAction *action;
      const char *icon;
      const char *shortText;
      const char *tip;
   };
   const Look looks[] = {
      {openAction_, "open", "Open", "Opens a project (.nestalis) or imports parts from SVG or DXF files"},
      {saveAction_, "save", "Save list", "Saves the part list, with its quantities, in an SVG"},
      {newAction_, "new", "New", "Starts an empty project"},
      {saveProjectAction_, "save", "Save", "Saves the whole project: parts, sheet, placement and machine (.nestalis)"},
      {saveAsAction_, "save", "As…", "Saves the project under another name"},
      {exportAction_, "export", "SVG…", "Saves the sheets with the placed parts as SVG, in mm"},
      {dxfAction_, "export", "DXF…", "Saves the sheets as a DXF drawing for any CAD program"},
      {flatDxfAction_, "export", "Flat patterns…", "The parts of the list, flat, in a DXF for any CAD or another shop: each with its name and copies, "
                                                   "and its bend lines on layers that say their direction and angle (BEND_UP_90, BEND_DOWN_45)"},
      {gcodeAction_, "code", "G-code…", "Cutting program for the machine"},
      {csvAction_, "doc", "CSV", "The part list with sizes, weight and costs, to open in Excel"},
      {labelsPdfAction_, "barcode", "Labels", "Adhesive labels with a barcode to identify each cut part"},
      {drawingsAction_, "workshop", "Drawings", "A dimensioned drawing of each part in PDF: standard scale, overall size, holes numbered "
                                                 "with a table of positions and diameters, bend lines, and a title block with material, "
                                                 "quantity, order, weight and cut length"},
      {bendSheetAction_, "bend", "Bending sheet", "PDF for the press brake: each part that bends with its bends numbered in order, angle, "
                                            "flanges, backgauge, length and force, and the part folded in 3D"},
      {pressAction_, "machine", "Press brake…", "The press brake: V die, longest bend, force, material, inside radius and K factor"},
      {workshopAction_, "workshop", "Shop", "PDF for the operator: each sheet drawn with the numbered parts, pierces, remnant and "
                                              "check boxes"},
      {quoteAction_, "doc", "Quote", "Material and machine cost, price per part and PDF for the customer"},
      {undoAction_, "undo", "Undo", "Undoes the last change, on the sheet or in the part list"},
      {redoAction_, "redo", "Redo", "Redoes what was undone"},
      {drawAction_, "draw", "Draw", "Draws a new part in the editor"},
      {clearAction_, "trash", "Clear list", "Removes all the parts from the list"},
      {nestAction_, "play", "Nest", "Places the parts automatically, making the most of the sheet"},
      {autoAction_, "parts", "Automatic", "The program places the parts"},
      {fillAction_, "fill", "Fill", "Fills the free space of the sheet (the one of the part selected in the view, or the "
                                        "last one) with copies of the part selected in the list"},
      {manualAction_, "target", "Manual", "You place the parts: drag them from the list onto the sheet"},
      {compareSheetsAction_, "formats", "Formats", "Nests the job on every commercial format and on what the stock has of its "
                                                  "material, and compares sheets, utilisation and the cost of the material"},
      {zonesAction_, "zones", "Zones", "Zones of the sheet where no part may go, on every sheet: the clamps, a damaged spot, a "
                                         "corner already used"},
      {clearSheetsAction_, "unnest", "Clear sheets", "Takes every part off the sheets and leaves one empty sheet; the part list "
                                                      "stays as it is (Ctrl+Z brings the parts back)"},
      {fitAction_, "fit", "Fit", "Frames all the sheets"},
      {labelsAction_, "tag", "Names", "Writes each part’s name on it"},
      {heatAction_, "heat", "Heat", "Heat map in the simulation: where the sheet heats up according to the cutting order"},
      {compareAction_, "compare", "Compare", "Time and cost of this job on each machine of the list, to choose the best one"},
      {commonAction_, "common", "Common line", "Edges shared by two parts are cut only once: less time and fewer pierces and less heat"},
      {shieldAction_, "shield", "Shield", "Keeps the head away from pieces that may tip once cut: cuts round them first, holds the "
                                          "parts with micro-joints and takes the travel round them (right click: settings)"},
      {markAction_, "engrave", "Engrave", "Engraves each part’s number (the one on the shop sheet and labels) before cutting it"},
      {remnantAction_, "remnant", "Remnant", "Separates the reusable leftover of each sheet with a straight cut and marks it in the view"},
      {paletteAction_, "search", "Find", "Finds any command by its name and runs it (Ctrl+K)"},
      {libraryAction_, "library", "Library", "Typical parts made to measure: flanges, washers, base plates, gears, brackets, gussets…"},
      {textAction_, "text", "Text", "Turns a text into parts: one per letter, or a plate with the text cut out"},
      {imageAction_, "image", "Image", "Traces the outline of an image (logo, drawing) and turns it into parts"},
      {bentAction_, "bend", "Bent part", "An angle, a channel, a Z, a hat or a tray from its sizes: the exact flat pattern with its bend "
                                       "lines, seen folded in 3D"},
      {dimsAction_, "dims", "Dimensions", "Dimensions of the selected part: width, height, X/Y position on the sheet and Ø of "
                                     "the holes"},
      {measureAction_, "ruler", "Measure", "Measures distances between corners and edges of parts and sheets (M; Esc to leave)"},
      {routeAction_, "route", "Path", "Cutting path, travel moves and pierces"},
      {simAction_, "play", "Simulate", "Plays the cut with the machine over the sheets"},
      {machineAction_, "machine", "Machine…", "Speeds, piercing, lead-in and machine cost"},
   };
   for (const Look &l : looks) {
      Ribbon::setIcon (l.action, QLatin1String (l.icon));
      l.action->setIconText (T (l.shortText));
      l.action->setToolTip (T (l.tip));
   }
   updateThemeAction ();
}

void MainWindow::updateThemeAction ()
{
   const bool dark = Theme::isDark ();
   themeAction_->setText (dark ? T ("Light theme") : T ("Dark theme"));
   themeAction_->setIconText (dark ? T ("Light") : T ("Dark"));
   themeAction_->setToolTip (dark ? T ("Switch to the light theme") : T ("Switch to the dark theme"));
   Ribbon::setIcon (themeAction_, QLatin1String (dark ? "sun" : "moon"));
}

Ribbon *MainWindow::buildRibbon ()
{
   // Groups in the order of the work: file, edit, parts, placement, view, cutting.
   auto *r = new Ribbon;
   // Short names for the buttons (the menus keep the long ones).
   const std::pair<QAction *, const char *> shortNames[] = {
      {openAction_, "Open"}, {saveProjectAction_, "Save"}, {newAction_, "New"}, {saveAsAction_, "Save as"}, {undoAction_, "Undo"},
      {redoAction_, "Redo"}, {drawAction_, "Draw"}, {libraryAction_, "Library"}, {textAction_, "Text"}, {imageAction_, "Image"},
      {bentAction_, "Bent part"}, {clearAction_, "Empty the list"}, {autoAction_, "Automatic"}, {manualAction_, "Manual"},
      {fillAction_, "Fill the sheet"}, {compareSheetsAction_, "Compare formats"}, {zonesAction_, "Free zones"}, {clearSheetsAction_, "Un-nest"},
      {fitAction_, "Fit"}, {labelsAction_, "Names"}, {routeAction_, "Path"}, {dimsAction_, "Dimensions"}, {heatAction_, "Heat map"},
      {measureAction_, "Measure"}, {machineAction_, "Machine"}, {compareAction_, "Compare machines"}, {gcodeAction_, "G-code"},
      {postAction_, "Postprocessors"}, {remnantAction_, "Remnant line"}, {markAction_, "Part numbers"}, {commonAction_, "Common line"},
      {shieldAction_, "Shield"}, {quoteAction_, "Quote"}, {workshopAction_, "Shop sheet"}, {labelsPdfAction_, "Labels"},
      {csvAction_, "Part list (CSV)"}, {drawingsAction_, "Drawings"}, {bendSheetAction_, "Bending sheet"}, {pressAction_, "Press brake"},
   };
   for (const auto &n : shortNames) {
      if (n.first) {
         n.first->setIconText (T (n.second));
      }
   }
   auto *exportMenu = new QMenu (r);
   exportMenu->addAction (exportAction_);
   exportMenu->addAction (dxfAction_);
   exportMenu->addAction (flatDxfAction_);
   exportMenu->addSeparator ();
   exportMenu->addAction (gcodeAction_);
   exportMenu->addAction (quoteAction_);
   exportMenu->addAction (workshopAction_);
   exportMenu->addAction (drawingsAction_);
   exportMenu->addAction (bendSheetAction_);
   exportMenu->addAction (labelsPdfAction_);
   exportMenu->addAction (csvAction_);
   exportMenu->addSeparator ();
   exportMenu->addAction (saveAction_);

   // Start: the whole work in one tab, from the parts to the machine.
   r->beginTab (T ("Start"), T ("The usual work: open, add parts, nest, simulate and send"));
   r->beginGroup (T ("File"));
   r->addLarge (openAction_);
   r->addLarge (saveProjectAction_);
   r->addLargeMenu (T ("Export"), QStringLiteral ("export"), T ("Result in SVG or DXF, G-code, documents and part list"), exportMenu);
   r->addSmall ({newAction_, saveAsAction_, jobInfoAction_});
   r->beginGroup (T ("Edit"));
   r->addSmall ({undoAction_, redoAction_});
   r->beginGroup (T ("Step by step"));
   r->addLarge (libraryAction_);
   r->addLarge (drawAction_);
   r->addAccent (nestAction_);
   r->addLarge (simAction_);
   r->addLarge (postAction_);
   r->addLarge (sendAction_);

   r->beginTab (T ("Parts"), T ("Add parts and check the list"));
   r->beginGroup (T ("Add parts"));
   r->addLarge (libraryAction_);
   r->addLarge (drawAction_);
   r->addSmall ({textAction_, imageAction_, bentAction_});
   r->beginGroup (T ("The list"));
   r->addSmall ({partInfoAction_, checkAction_, clearAction_});

   r->beginTab (T ("Placement"), T ("Nest the parts on the sheets, and how to see them"));
   r->beginGroup (T ("Nest"));
   r->addAccent (nestAction_);
   r->addSmall ({autoAction_, manualAction_, fillAction_});
   r->beginGroup (T ("Sheets"));
   r->addLarge (stockAction_);
   r->addSmall ({compareSheetsAction_, zonesAction_, clearSheetsAction_});
   r->beginGroup (T ("View"));
   r->addSmall ({fitAction_, labelsAction_, routeAction_});
   r->addSmall ({dimsAction_, heatAction_, measureAction_});

   r->beginTab (T ("Cut"), T ("The machine, its program and how it cuts"));
   r->beginGroup (T ("Machine"));
   r->addLarge (machineAction_);
   r->addLarge (cutTablesAction_);
   r->addLarge (postAction_);
   r->addSmall ({compareAction_});
   r->beginGroup (T ("Program"));
   r->addLarge (simAction_);
   r->addLarge (viewerAction_);
   r->addLarge (gcodeAction_);
   r->addLarge (sendAction_);
   r->addLarge (connectAction_);
   r->beginGroup (T ("How it cuts"));
   r->addSmall ({remnantAction_, markAction_, commonAction_});
   r->addSmall ({shieldAction_});

   // The papers of a job, apart from the machine: for the office and the workshop.
   r->beginTab (T ("Documents"), T ("Quote, shop sheet, labels, drawings and lists"));
   r->beginGroup (T ("Office"));
   r->addLarge (quoteAction_);
   r->addSmall ({csvAction_, logAction_});
   r->beginGroup (T ("Workshop"));
   r->addLarge (workshopAction_);
   r->addSmall ({labelsPdfAction_, drawingsAction_, bendSheetAction_});
   r->addSmall ({pressAction_});

   // For any moment, beside the tabs.
   r->addCorner ({paletteAction_, shortcutsAction_, languageAction_, themeAction_, helpAction_});
   return r;
}

// ==================================================================================== parts

int MainWindow::totalCopies () const
{
   int n = 0;
   for (const auto &p : parts_) {
      n += p.copies;
   }
   return n;
}

int MainWindow::selectedRow () const
{
   const int row = table_->currentRow ();
   return (row >= 0 && row < static_cast<int> (parts_.size ()) && table_->selectionModel ()->hasSelection ()) ? row : -1;
}

void MainWindow::addParts (std::vector<Part> parts, const QString &sourceName)
{
   int added = 0;
   for (auto &p : parts) {
      if (p.shape.IsPolygonEmpty ()) {
         continue;
      }
      if (p.id.empty ()) {
         p.id = T ("Part %1").arg (parts_.size () + 1).toStdString ();
      }
      // As many as the quantity box takes (a damaged file may ask for millions).
      p.copies = std::clamp (p.copies, 1, 9999);
      parts_.push_back (std::move (p));
      ++added;
   }
   refreshParts ();
   statusBar ()->showMessage (added == 1 ? T ("%1: one part added to the list").arg (sourceName)
                                         : T ("%1: %2 parts added to the list").arg (sourceName).arg (added),
                              6000);
}

bool MainWindow::loadSvgFile (const QString &path)
{
   if (path.endsWith (QLatin1String (".nestalis"), Qt::CaseInsensitive)) {
      return openProject (path);
   }
   if (isCncProgram (path)) {
      return openProgram (path); // a machine program: to the viewer, not to the parts
   }
   if (QFileInfo::exists (path)) {
      addRecent (path);
   }
   if (path.endsWith (QLatin1String (".csv"), Qt::CaseInsensitive) || path.endsWith (QLatin1String (".tsv"), Qt::CaseInsensitive)) {
      return loadPartList (path);
   }
   if (path.endsWith (QLatin1String (".dxf"), Qt::CaseInsensitive)) {
      const DxfImportResult r = DxfImport::fromFile (QFile::encodeName (path).toStdString (), QFileInfo (path).completeBaseName ().toStdString ());
      if (!r.error.empty ()) {
         QMessageBox::warning (this, T ("Nestalis"), T ("Could not read the file:\n%1").arg (path));
         return false;
      }
      if (r.parts.empty ()) {
         QMessageBox::information (this, T ("Nestalis"),
                                   T ("The DXF has no recognisable closed contours:\n%1%2")
                                         .arg (path, r.openContours > 0 ? T ("\n\n%1 open contours.").arg (r.openContours) : QString ()));
         return false;
      }
      std::vector<Part> parts = r.parts;
      addParts (std::move (parts), QFileInfo (path).fileName ());
      QStringList notes;
      if (r.unitToMm != 1.0) {
         notes << T ("drawing units × %1 → mm").arg (r.unitToMm);
      }
      if (r.openContours > 0) {
         notes << T ("%1 open contours ignored").arg (r.openContours);
      }
      if (r.blocks > 0) {
         notes << T ("%1 blocks ignored (explode them in the CAD)").arg (r.blocks);
      }
      if (r.markLines > 0) {
         notes << T ("%1 bend or marking lines, to engrave").arg (r.markLines);
      }
      if (r.strayMarks > 0) {
         notes << T ("%1 bend lines outside any part ignored").arg (r.strayMarks);
      }
      if (r.turned > 0) {
         notes << T ("%1 arcs or polylines drawn from below, turned the right way round").arg (r.turned);
      }
      if (r.otherPlane) {
         notes << T ("drawn on another plane (not XY): laid flat");
      }
      if (r.notFlat) {
         notes << T ("not all at the same height: seen from above");
      }
      if (!notes.isEmpty ()) {
         statusBar ()->showMessage (QFileInfo (path).fileName () + T (": ") + notes.join (T (" · ")), 10000);
      }
      return true;
   }
   std::vector<Part> parts;
   QString error;
   if (!PartIo::readFile (path, parts, &error)) {
      QMessageBox::warning (this, T ("Nestalis"), T ("Could not read the file:\n%1\n\n%2").arg (path, error));
      return false;
   }
   if (parts.empty ()) {
      QMessageBox::information (this, T ("Nestalis"), T ("The file has no recognisable closed parts:\n%1").arg (path));
      return false;
   }
   addParts (std::move (parts), QFileInfo (path).fileName ());
   return true;
}

void MainWindow::loadDemo (int multiplier)
{
   QFile file (QStringLiteral (":/examples/01 Assorted parts.svg")); // the same parts as the first example
   if (!file.open (QIODevice::ReadOnly)) {
      return;
   }
   std::vector<Part> parts = PartIo::fromSvg (file.readAll ());
   for (auto &p : parts) {
      p.copies *= std::max (1, multiplier);
   }
   addParts (std::move (parts), T ("Example"));
}

void MainWindow::onOpenSvg ()
{
   // Where it was last time; the first time, the examples.
   const QString last = QSettings ().value (QStringLiteral ("abrir/carpeta")).toString ();
   openFrom (!last.isEmpty () && QFileInfo (last).isDir () ? last : examplesFolder ());
}

QString MainWindow::examplesFolder ()
{
   // The examples travel inside the program and are copied, the first time, where anyone can
   // find them and open them like any other file. One deleted comes back next time. A newer
   // program brings newer examples: a copy is brought up to date unless the user changed it
   // (its fingerprint is not the one copied).
   const QString dir = QDir (QStandardPaths::writableLocation (QStandardPaths::DocumentsLocation)).filePath (T ("Nestalis/Examples"));
   QDir ().mkpath (dir);
   // Copies made before the fingerprints were kept: these were the examples then.
   static const QHash<QString, QByteArray> earlier {{QStringLiteral ("03 Parts from a CAD drawing.dxf"), QByteArrayLiteral ("0bf60123bc55317664b4eafeda8017c8dd530737")}};
   auto fingerprint = [] (const QString &path) {
      QFile f (path);
      return f.open (QIODevice::ReadOnly) ? QCryptographicHash::hash (f.readAll (), QCryptographicHash::Sha1).toHex () : QByteArray ();
   };
   QSettings settings;
   const QDir resources (QStringLiteral (":/examples"));
   for (const QString &name : resources.entryList (QDir::Files)) {
      const QString target = QDir (dir).filePath (name);
      const QByteArray bundled = fingerprint (resources.filePath (name));
      const QString key = QStringLiteral ("ejemplos/") + QString::fromLatin1 (QCryptographicHash::hash (name.toUtf8 (), QCryptographicHash::Md5).toHex ());
      bool copy = !QFileInfo::exists (target);
      if (!copy) {
         const QByteArray there = fingerprint (target);
         if (there != bundled && (there == settings.value (key).toByteArray () || there == earlier.value (name))) {
            copy = QFile::remove (target); // ours, from an older version: brought up to date
         } else if (there == bundled) {
            settings.setValue (key, bundled);
         }
      }
      if (copy && QFile::copy (resources.filePath (name), target)) {
         QFile::setPermissions (target, QFile::permissions (target) | QFileDevice::WriteOwner | QFileDevice::WriteUser);
         settings.setValue (key, bundled);
      }
   }
   return dir;
}

void MainWindow::openFrom (const QString &folder)
{
   if (job_) {
      return;
   }
   const QStringList paths = FileDialogs::getOpenFileNames (
         this, T ("Open project or parts"), folder,
         T ("Projects and drawings (*.nestalis *.svg *.dxf *.csv);;Nestalis projects "
            "(*.nestalis);;SVG (*.svg);;DXF (*.dxf);;Part lists (*.csv *.tsv);;CNC programs, to "
            "the viewer (*.nc *.gcode *.gc *.ngc *.tap *.mpf *.cnc *.iso *.plt *.hpgl);;All files "
            "(*)"));
   if (!paths.isEmpty ()) {
      QSettings ().setValue (QStringLiteral ("abrir/carpeta"), QFileInfo (paths.front ()).absolutePath ());
   }
   for (const QString &path : paths) {
      loadSvgFile (path);
   }
}

void MainWindow::onDrawPart ()
{
   if (job_) {
      return;
   }
   PartEditor editor (this);
   editor.setDefaultName (T ("Part %1").arg (parts_.size () + 1));
   editor.setSheet (Quoting::loadSettings ().material.thickness, Quoting::loadSettings ().material.density); // for the 3D view
   if (editor.exec () != QDialog::Accepted) {
      return;
   }
   addParts ({editor.part ()}, T ("Drawing"));
   table_->selectRow (static_cast<int> (parts_.size ()) - 1);
}

bool MainWindow::loadPartList (const QString &path, QStringList *problems)
{
   if (job_) {
      return false;
   }
   // With `problems`, nothing is asked on screen (the command line uses it too).
   auto tell = [&] (const QString &text) {
      if (problems) {
         *problems = QStringList {text};
      } else {
         QMessageBox::information (this, T ("Nestalis"), text);
      }
   };
   QFile file (path);
   if (!file.open (QIODevice::ReadOnly)) {
      tell (T ("Could not read the file:\n%1").arg (path));
      return false;
   }
   const QByteArray bytes = file.readAll ();
   // UTF-8, or the ANSI code page of an old Excel.
   QString text = QString::fromUtf8 (bytes);
   if (text.contains (QChar::ReplacementCharacter)) {
      text = QString::fromLatin1 (bytes);
   }
   if (text.startsWith (QChar (0xFEFF))) {
      text.remove (0, 1);
   }
   // Each line with its number in the file, for the messages; no blank lines nor "#" notes.
   QStringList lines;
   std::vector<int> lineNumbers;
   {
      const QStringList all = text.split (QRegularExpression (QStringLiteral ("\r\n|\n|\r")));
      for (int i = 0; i < all.size (); ++i) {
         if (!all[i].trimmed ().isEmpty () && !all[i].trimmed ().startsWith (QLatin1Char ('#'))) {
            lines << all[i];
            lineNumbers.push_back (i + 1);
         }
      }
   }
   if (lines.isEmpty ()) {
      tell (T ("The list is empty:\n%1").arg (path));
      return false;
   }
   // The separator the first line uses most: ";" (Excel in Spanish), tab or ",".
   QChar sep = QLatin1Char (';');
   int best = -1;
   for (const QChar c : {QChar (';'), QChar ('\t'), QChar (',')}) {
      if (lines.front ().count (c) > best) {
         best = lines.front ().count (c);
         sep = c;
      }
   }
   auto cells = [&] (const QString &line) {
      QStringList out;
      for (QString c : line.split (sep)) {
         c = c.trimmed ();
         if (c.size () >= 2 && c.startsWith (QLatin1Char ('"')) && c.endsWith (QLatin1Char ('"'))) {
            c = c.mid (1, c.size () - 2).replace (QStringLiteral ("\"\""), QStringLiteral ("\""));
         }
         out << c;
      }
      return out;
   };
   auto quantity = [] (const QString &c, bool *ok) {
      QString n = c;
      n.remove (QRegularExpression (QStringLiteral ("\\s|uds?\\.?|pcs?|stk\\.?|x$"), QRegularExpression::CaseInsensitiveOption));
      return n.toInt (ok);
   };
   // Columns: by the names of a header line (in any of the languages), or file, quantity, name.
   int fileCol = 0, qtyCol = 1, nameCol = 2, fillerCol = -1, urgentCol = -1;
   {
      const QStringList head = cells (lines.front ());
      bool numeric = false;
      if (head.size () > 1) {
         quantity (head[1], &numeric);
      }
      if (!numeric) {
         int f = -1, q = -1, n = -1, r = -1, u = -1;
         for (int i = 0; i < head.size (); ++i) {
            const QString h = head[i].toLower ();
            static const QRegularExpression fileWords (QStringLiteral ("archivo|fichero|file|datei|fichier|plano|dibujo|drawing|zeichnung|dessin|文件|图纸"));
            static const QRegularExpression qtyWords (QStringLiteral ("cant|qty|quant|menge|anzahl|stück|nombre de|数量|件数|uds|pcs"));
            static const QRegularExpression nameWords (QStringLiteral ("nombre|name|nom|bezeichnung|pieza|part|teil|pièce|名称|零件"));
            static const QRegularExpression fillerWords (QStringLiteral ("relleno|filler|füll|fuell|remplissage|填充"));
            static const QRegularExpression urgentWords (QStringLiteral ("urgen|dringend|eilig|加急|紧急"));
            if (f < 0 && fileWords.match (h).hasMatch ()) {
               f = i;
            } else if (q < 0 && qtyWords.match (h).hasMatch ()) {
               q = i;
            } else if (r < 0 && fillerWords.match (h).hasMatch ()) {
               r = i;
            } else if (u < 0 && urgentWords.match (h).hasMatch ()) {
               u = i;
            } else if (n < 0 && nameWords.match (h).hasMatch ()) {
               n = i;
            }
         }
         fileCol = f >= 0 ? f : 0;
         qtyCol = q >= 0 ? q : (f >= 0 ? -1 : 1);
         nameCol = n;
         fillerCol = r;
         urgentCol = u;
         lines.removeFirst ();
         lineNumbers.erase (lineNumbers.begin ());
      }
   }
   const QDir dir = QFileInfo (path).absoluteDir ();
   QStringList problemList;
   std::vector<Part> all;
   for (int index = 0; index < lines.size (); ++index) {
      const int row = lineNumbers[static_cast<size_t> (index)];
      const QStringList c = cells (lines[index]);
      const QString fileName = fileCol < c.size () ? c[fileCol] : QString ();
      if (fileName.isEmpty ()) {
         continue;
      }
      int qty = 1;
      if (qtyCol >= 0 && qtyCol < c.size () && !c[qtyCol].isEmpty ()) {
         bool ok = false;
         qty = quantity (c[qtyCol], &ok);
         if (!ok || qty < 1) {
            problemList << T ("line %1: “%2” is not a quantity").arg (row).arg (c[qtyCol]);
            continue;
         }
      }
      QString file = QDir::isAbsolutePath (fileName) ? fileName : dir.filePath (fileName);
      if (!QFileInfo::exists (file) && QFileInfo (file).suffix ().isEmpty ()) {
         // "soporte" for soporte.dxf or soporte.svg
         for (const char *ext : {".dxf", ".DXF", ".svg", ".SVG"}) {
            if (QFileInfo::exists (file + QLatin1String (ext))) {
               file += QLatin1String (ext);
               break;
            }
         }
      }
      if (!QFileInfo::exists (file)) {
         problemList << T ("line %1: “%2” cannot be found").arg (row).arg (fileName);
         continue;
      }
      std::vector<Part> parts;
      if (file.endsWith (QLatin1String (".dxf"), Qt::CaseInsensitive)) {
         const DxfImportResult r = DxfImport::fromFile (QFile::encodeName (file).toStdString (), QFileInfo (file).completeBaseName ().toStdString ());
         parts = r.parts;
      } else {
         QString error;
         PartIo::readFile (file, parts, &error);
      }
      if (parts.empty ()) {
         problemList << T ("line %1: “%2” has no closed parts").arg (row).arg (fileName);
         continue;
      }
      const QString name = nameCol >= 0 && nameCol < c.size () ? c[nameCol] : QString ();
      // Filler column: anything but empty, 0 or "no" in any language marks a filler part.
      static const QRegularExpression no (QStringLiteral ("^(0|no?|nein|non|false|falso|faux|否)$"), QRegularExpression::CaseInsensitiveOption);
      const QString fillerCell = fillerCol >= 0 && fillerCol < c.size () ? c[fillerCol].trimmed () : QString ();
      const bool filler = !fillerCell.isEmpty () && !no.match (fillerCell).hasMatch ();
      const QString urgentCell = urgentCol >= 0 && urgentCol < c.size () ? c[urgentCol].trimmed () : QString ();
      const bool urgent = !filler && !urgentCell.isEmpty () && !no.match (urgentCell).hasMatch ();
      for (size_t k = 0; k < parts.size (); ++k) {
         Part &p = parts[k];
         p.filler = p.filler || filler;
         p.urgent = !p.filler && (p.urgent || urgent);
         // One part: the list gives its quantity. Several (a drawing of an assembly): each its own, times the list's.
         p.copies = parts.size () == 1 ? qty : std::max (1, p.copies) * qty;
         if (!name.isEmpty ()) {
            p.id = (parts.size () == 1 ? name : QStringLiteral ("%1 %2").arg (name).arg (k + 1)).toStdString ();
         }
         all.push_back (std::move (p));
      }
   }
   if (QFileInfo::exists (path)) {
      addRecent (path);
   }
   const bool any = !all.empty ();
   if (any) {
      addParts (std::move (all), QFileInfo (path).fileName ());
   }
   if (problems) {
      *problems = problemList;
   } else if (!problemList.isEmpty ()) {
      QMessageBox::warning (this, T ("Nestalis"),
                            T ("Some lines of the list could not be loaded:\n\n%1").arg (problemList.mid (0, 15).join (QLatin1Char ('\n'))
                                                                                                   + (problemList.size () > 15 ? T ("\n…") : QString ())));
   } else if (!any) {
      QMessageBox::information (this, T ("Nestalis"), T ("The list is empty:\n%1").arg (path));
   }
   return any;
}

void MainWindow::multiplyQuantities (int factor)
{
   if (job_ || factor < 1 || parts_.empty ()) {
      return;
   }
   for (Part &p : parts_) {
      p.copies *= factor;
   }
   refreshParts ();
   statusBar ()->showMessage (T ("Quantities multiplied by %1: %2 units in total").arg (factor).arg (totalCopies ()), 6000);
}

namespace
{
/// Lower case and without accents, to search the way people type.
QString searchable (const QString &text)
{
   QString s = text.normalized (QString::NormalizationForm_KD).toLower ();
   s.remove (QRegularExpression (QStringLiteral ("\\p{Mn}")));
   return s;
}
} // namespace

void MainWindow::applyPartsFilter ()
{
   const QStringList words = searchable (partsFilter_->text ()).split (QLatin1Char (' '), Qt::SkipEmptyParts);
   for (int row = 0; row < table_->rowCount () && row < static_cast<int> (parts_.size ()); ++row) {
      const QString name = searchable (QString::fromStdString (parts_[static_cast<size_t> (row)].id));
      bool show = true;
      for (const QString &w : words) {
         show = show && name.contains (w);
      }
      table_->setRowHidden (row, !show);
   }
}

void MainWindow::setPartsFilter (const QString &text)
{
   partsFilter_->setText (text);
   applyPartsFilter ();
}

int MainWindow::visibleParts () const
{
   int n = 0;
   for (int row = 0; row < table_->rowCount (); ++row) {
      n += !table_->isRowHidden (row);
   }
   return n;
}

int MainWindow::addMirroredPart (int row)
{
   if (row < 0 || row >= static_cast<int> (parts_.size ()) || job_) {
      return -1;
   }
   Part mirrored = parts_[static_cast<size_t> (row)];
   // Reflected across a vertical line through its middle; each ring turned round so that the
   // outline and the holes keep their direction.
   i64 minX = std::numeric_limits<i64>::max (), maxX = std::numeric_limits<i64>::lowest ();
   for (const Point &p : mirrored.shape.outer) {
      minX = std::min (minX, p.x);
      maxX = std::max (maxX, p.x);
   }
   auto flip = [&] (Ring &ring) {
      for (Point &p : ring) {
         p.x = minX + maxX - p.x;
      }
      std::reverse (ring.begin (), ring.end ());
   };
   flip (mirrored.shape.outer);
   for (Ring &hole : mirrored.shape.holes) {
      flip (hole);
   }
   for (Ring &m : mirrored.marks) {
      for (Point &p : m) {
         p.x = minX + maxX - p.x; // bend lines are not rings with a direction: only reflected
      }
   }
   // A name of its own: "soporte (espejo)", "soporte (espejo) 2"…
   const QString base = T ("%1 (mirror)").arg (QString::fromStdString (parts_[static_cast<size_t> (row)].id));
   QString name = base;
   for (int n = 2; std::any_of (parts_.begin (), parts_.end (), [&] (const Part &p) { return QString::fromStdString (p.id) == name; }); ++n) {
      name = QStringLiteral ("%1 %2").arg (base).arg (n);
   }
   mirrored.id = name.toStdString ();
   parts_.push_back (std::move (mirrored));
   refreshParts ();
   const int added = static_cast<int> (parts_.size ()) - 1;
   table_->selectRow (added);
   statusBar ()->showMessage (T ("“%1” added to the list").arg (name), 6000);
   return added;
}

void MainWindow::editPart (int row)
{
   if (job_ || row < 0 || row >= static_cast<int> (parts_.size ())) {
      return;
   }
   PartEditor editor (this);
   editor.setPart (parts_[static_cast<size_t> (row)]);
   editor.setSheet (Quoting::loadSettings ().material.thickness, Quoting::loadSettings ().material.density); // for the 3D view
   if (editor.exec () != QDialog::Accepted) {
      return;
   }
   // The editor draws the outline, the holes and the bend lines (turned and mirrored with the
   // part); what it does not show stays: the turning rule and the filler mark.
   const Part old = parts_[static_cast<size_t> (row)];
   Part edited = editor.part ();
   edited.rotations = old.rotations;
   edited.filler = old.filler;
   edited.urgent = old.urgent;
   parts_[static_cast<size_t> (row)] = std::move (edited);
   refreshParts ();
   table_->selectRow (row);
}

void MainWindow::onRemoveSelected ()
{
   const int row = selectedRow ();
   if (job_ || row < 0) {
      return;
   }
   parts_.erase (parts_.begin () + row);
   refreshParts ();
}

void MainWindow::onClearParts ()
{
   if (job_ || parts_.empty ()) {
      return;
   }
   if (QMessageBox::question (this, T ("Clear list"), T ("Remove the %1 parts from the list?\nWhat is already placed on the sheet is not touched.").arg (parts_.size ()))
       != QMessageBox::Yes) {
      return;
   }
   parts_.clear ();
   refreshParts ();
}

void MainWindow::onSaveParts ()
{
   if (parts_.empty ()) {
      statusBar ()->showMessage (T ("There are no parts to save"), 4000);
      return;
   }
   const QString path = FileDialogs::getSaveFileName (this, T ("Save part list"), T ("parts.svg"), T ("SVG drawing (*.svg)"));
   if (path.isEmpty ()) {
      return;
   }
   if (saveParts (path)) {
      statusBar ()->showMessage (T ("List saved in %1").arg (FileDialogs::shown (path)), 6000);
   } else {
      QMessageBox::warning (this, T ("Nestalis"), T ("Could not write the file:\n%1").arg (path));
   }
}

bool MainWindow::saveParts (const QString &path) const
{
   return PartIo::writeFile (path, parts_);
}

void MainWindow::onPlaceSelected ()
{
   const int row = selectedRow ();
   if (row < 0) {
      statusBar ()->showMessage (T ("Select a part from the list first"), 5000);
      return;
   }
   if (!manualMode_) {
      setManualMode (true);
   }
   view_->placePart (parts_[static_cast<size_t> (row)]);
}

std::vector<double> MainWindow::allowedRotations () const
{
   switch (rotations_->currentIndex ()) {
      case 0:
         return {0.0};
      case 1:
         return {0.0, 180.0};
      case 3:
         return {0.0, 45.0, 90.0, 135.0, 180.0, 225.0, 270.0, 315.0};
      case 4: {
         std::vector<double> every15;
         for (int a = 0; a < 360; a += 15) {
            every15.push_back (a);
         }
         return every15;
      }
      default:
         return {0.0, 90.0, 180.0, 270.0};
   }
}

int MainWindow::fillSheet (int row, int sheet)
{
   if (job_ || row < 0 || row >= static_cast<int> (parts_.size ())) {
      if (row < 0) {
         statusBar ()->showMessage (T ("Select in the list the part to fill with"), 5000);
      }
      return 0;
   }
   if (!manualMode_) {
      setManualMode (true); // filling is a manual edit
   }
   if (sheet < 0) {
      const int selected = view_->selectedItem ();
      sheet = selected >= 0 && selected < static_cast<int> (layout_.items ().size ()) ? layout_.items ()[static_cast<size_t> (selected)].binIndex
                                                                                       : layout_.sheetCount () - 1;
   }
   stopSimulation ();
   QApplication::setOverrideCursor (Qt::WaitCursor);
   const Part &part = parts_[static_cast<size_t> (row)];
   const int index = layout_.ensurePart (part);
   std::vector<double> turns;
   for (double d : allowedRotations ()) {
      if (ManualLayout::turnAllowed (layout_.parts ()[static_cast<size_t> (index)], d)) {
         turns.push_back (d);
      }
   }
   if (turns.empty ()) {
      turns.push_back (0.0);
   }
   const int added = layout_.fill (index, sheet, turns);
   QApplication::restoreOverrideCursor ();
   view_->refresh ();
   onLayoutEdited ();
   statusBar ()->showMessage (added > 0 ? T ("Sheet %1 filled with %2 copies of “%3”").arg (sheet + 1).arg (added).arg (QString::fromStdString (part.id))
                                        : T ("No more copies of “%1” fit on sheet %2").arg (QString::fromStdString (part.id)).arg (sheet + 1),
                              6000);
   return added;
}

QString MainWindow::rotationText (const nestalis::Part &part)
{
   if (part.rotations.empty ()) {
      return QString ();
   }
   if (part.rotations.size () == 1) {
      return T ("no rotation · ");
   }
   return T ("↔ rolling · ");
}

void MainWindow::setPartRotations (int row, const std::vector<double> &angles)
{
   if (row < 0 || row >= static_cast<int> (parts_.size ()) || parts_[static_cast<size_t> (row)].rotations == angles) {
      return;
   }
   parts_[static_cast<size_t> (row)].rotations = angles;
   layout_.setPartRotations (parts_[static_cast<size_t> (row)].id, angles);
   refreshParts ();
   table_->selectRow (row);
   updateResultPanel ();
   statusBar ()->showMessage (angles.empty ()       ? T ("“%1” turns like the others").arg (QString::fromStdString (parts_[static_cast<size_t> (row)].id))
                              : angles.size () == 1 ? T ("“%1” always goes as drawn").arg (QString::fromStdString (parts_[static_cast<size_t> (row)].id))
                                                    : T ("“%1” always goes along the rolling direction (0° or 180°)").arg (QString::fromStdString (parts_[static_cast<size_t> (row)].id)),
                              5000);
}

void MainWindow::setPartFiller (int row, bool filler)
{
   if (row < 0 || row >= static_cast<int> (parts_.size ()) || parts_[static_cast<size_t> (row)].filler == filler) {
      return;
   }
   parts_[static_cast<size_t> (row)].filler = filler;
   layout_.setPartFiller (parts_[static_cast<size_t> (row)].id, filler);
   if (filler && parts_[static_cast<size_t> (row)].urgent) { // one or the other
      parts_[static_cast<size_t> (row)].urgent = false;
      layout_.setPartUrgent (parts_[static_cast<size_t> (row)].id, false);
   }
   refreshParts ();
   table_->selectRow (row);
   updateResultPanel ();
   const QString name = QString::fromStdString (parts_[static_cast<size_t> (row)].id);
   statusBar ()->showMessage (filler ? T ("“%1” is a filler part: it only goes into the space the others leave, up to %2 copies")
                                             .arg (name)
                                             .arg (parts_[static_cast<size_t> (row)].copies)
                                     : T ("“%1” is no longer a filler part: all its copies are placed").arg (name),
                              6000);
}

void MainWindow::setPartUrgent (int row, bool urgent)
{
   if (row < 0 || row >= static_cast<int> (parts_.size ()) || parts_[static_cast<size_t> (row)].urgent == urgent) {
      return;
   }
   Part &part = parts_[static_cast<size_t> (row)];
   part.urgent = urgent;
   layout_.setPartUrgent (part.id, urgent);
   if (urgent && part.filler) { // one or the other
      part.filler = false;
      layout_.setPartFiller (part.id, false);
   }
   refreshParts ();
   table_->selectRow (row);
   updateResultPanel ();
   const QString name = QString::fromStdString (part.id);
   statusBar ()->showMessage (urgent ? T ("“%1” is urgent: it is nested before the others, on the first sheets").arg (name)
                                     : T ("“%1” is no longer urgent").arg (name),
                              6000);
}

int MainWindow::urgentSheets () const
{
   const Solution &sol = layout_.solution ();
   int last = 0;
   for (const SolutionItem &it : sol.placements) {
      const auto &parts = layout_.parts ();
      if (it.partIndex >= 0 && it.partIndex < static_cast<int> (parts.size ()) && parts[static_cast<size_t> (it.partIndex)].urgent
          && !parts[static_cast<size_t> (it.partIndex)].filler) {
         last = std::max (last, it.binIndex + 1);
      }
   }
   return last;
}

PartInfoInput MainWindow::partInfoInput (int row) const
{
   PartInfoInput in;
   in.part = parts_[static_cast<size_t> (row)];
   in.color = NestView::partColor (row);
   in.material = Quoting::loadSettings ().material;
   in.cut = effectiveCutParams ();
   in.bin = currentBin ();
   in.spacing = toInternal (spacing_->value ());
   in.margin = toInternal (margin_->value ());
   in.rotations = allowedRotations ();
   in.sheetName = T ("%1 × %2 mm").arg (mm (sheetWidth_->value ()), mm (sheetHeight_->value ()));
   const PressBrakeSettings pressBrake = PressBrakeSettings::load ();
   in.innerRadius = pressBrake.innerRadius;
   in.kFactor = pressBrake.kFactor;
   in.press = pressBrake.press;
   in.pricePerBend = Quoting::loadSettings ().pricePerBend;
   return in;
}

void MainWindow::updatePartFlags ()
{
   if (!table_ || !partsSummary_ || !margin_ || !sheetWidth_ || !sheetHeight_ || !rotations_) {
      return; // still being built
   }
   const std::vector<PartCheckRow> checks = partCheckRows ();
   int toLook = 0;
   for (int row = 0; row < table_->rowCount () && row < static_cast<int> (parts_.size ()); ++row) {
      QTableWidgetItem *item = table_->item (row, 0);
      if (!item) {
         continue;
      }
      // Something that may not cut well: a mark before the rest (F8 says what).
      const int severity = partCheckSeverity (parts_[static_cast<size_t> (row)], checks[static_cast<size_t> (row)]);
      const QString flag = severity >= PartIssue::Error ? QStringLiteral ("✖ ") : severity == PartIssue::Warning ? QStringLiteral ("⚠ ") : QString ();
      toLook += severity >= PartIssue::Warning ? 1 : 0;
      item->setData (Qt::UserRole, flag + item->data (Qt::UserRole + 1).toString ());
      item->setToolTip (item->data (Qt::UserRole + 2).toString ()
                        + (severity >= PartIssue::Warning ? T ("\nSomething may not cut well: Check the parts (F8)") : QString ()));
   }
   partsToCheck_ = toLook;
   partsSummary_->setText (partsSummaryText ());
   partsSummary_->setToolTip (toLook > 0 ? T ("Some parts may not cut well: Check the parts (F8)") : QString ());
}

QString MainWindow::partsSummaryText () const
{
   if (parts_.empty ()) {
      return T ("What you want to cut");
   }
   return partsCount (static_cast<int> (parts_.size ()), totalCopies ())
          + (partsToCheck_ > 0 ? QStringLiteral ("  ·  ⚠ ") + T ("%1 to check").arg (partsToCheck_) : QString ());
}

std::vector<PartCheckRow> MainWindow::partCheckRows () const
{
   std::vector<PartCheckRow> rows;
   const QuoteSettings quote = Quoting::loadSettings ();
   const CutParams cut = effectiveCutParams ();
   const std::vector<double> jobTurns = allowedRotations ();
   const double margin = margin_->value ();
   // The press brake's, as in the part editor's 3D view.
   const PressBrakeSettings pressBrake = PressBrakeSettings::load ();
   const double bendRadius = pressBrake.innerRadius;
   const double bendK = pressBrake.kFactor;
   for (size_t i = 0; i < parts_.size (); ++i) {
      PartCheckRow r;
      r.part = parts_[i];
      r.color = NestView::partColor (static_cast<int> (i));
      r.params.thickness = quote.material.thickness;
      r.params.kerf = cut.kerf;
      r.params.innerRadius = bendRadius;
      r.params.kFactor = bendK;
      r.params.press = pressBrake.press;
      r.params.usePress = pressBrake.check;
      r.params.sheetWidth = std::max (0.0, sheetWidth_->value () - 2.0 * margin);
      r.params.sheetHeight = std::max (0.0, sheetHeight_->value () - 2.0 * margin);
      // The turns it may take: the job's, within its own rule (or as drawn).
      std::vector<double> turns;
      for (double a : jobTurns) {
         if (r.part.rotations.empty ()
             || std::any_of (r.part.rotations.begin (), r.part.rotations.end (), [a] (double b) { return std::fabs (a - b) < 1e-6; })) {
            turns.push_back (a);
         }
      }
      r.params.rotations = turns.empty () ? std::vector<double> {0.0} : turns;
      rows.push_back (std::move (r));
   }
   return rows;
}

int MainWindow::partCheckSeverity (const Part &part, const PartCheckRow &row) const
{
   // The geometry and the limits it is checked against, as one number.
   std::size_t h = std::hash<std::string> {} (part.id);
   auto mix = [&h] (std::size_t v) { h ^= v + 0x9e3779b97f4a7c15ULL + (h << 6) + (h >> 2); };
   auto mixRing = [&] (const Ring &ring) {
      mix (ring.size ());
      for (const Point &p : ring) {
         mix (std::hash<i64> {} (p.x));
         mix (std::hash<i64> {} (p.y));
      }
   };
   mixRing (part.shape.outer);
   for (const Ring &hole : part.shape.holes) {
      mixRing (hole);
   }
   for (const Ring &mark : part.marks) {
      mixRing (mark);
   }
   for (double a : part.bendAngles) {
      mix (std::hash<double> {} (a));
   }
   for (double v : {row.params.thickness, row.params.kerf, row.params.sheetWidth, row.params.sheetHeight, row.params.innerRadius,
                    row.params.kFactor, row.params.usePress ? 1.0 : 0.0, row.params.press.vOpening, row.params.press.length,
                    row.params.press.maxForce, row.params.press.tensile}) {
      mix (std::hash<double> {} (v));
   }
   for (double a : row.params.rotations) {
      mix (std::hash<double> {} (a));
   }
   const auto found = checkCache_.find (h);
   if (found != checkCache_.end ()) {
      return found->second;
   }
   const int worst = worstSeverity (checkPart (part, row.params));
   if (checkCache_.size () > 2000) {
      checkCache_.clear ();
   }
   checkCache_.emplace (h, worst);
   return worst;
}

void MainWindow::showPartCheck (int row)
{
   if (job_) {
      return;
   }
   if (parts_.empty ()) {
      statusBar ()->showMessage (T ("The list is empty: add parts first."), 4000);
      return;
   }
   PartCheckDialog::Hooks hooks;
   hooks.edit = [this] (int r) { QTimer::singleShot (0, this, [this, r] { editPart (r); }); };
   hooks.markHolesBelow = machine_.params.markHolesBelow;
   hooks.setMarkHolesBelow = [this] (double mm) {
      MachineProfile m = machine_;
      m.params.markHolesBelow = mm;
      setMachine (m);
   };
   PartCheckDialog dialog (partCheckRows (), hooks, this);
   if (row >= 0 && row < static_cast<int> (parts_.size ())) {
      dialog.selectRow (row);
   }
   dialog.exec ();
   refreshParts ();
}

void MainWindow::showPartInfo (int row)
{
   if (job_ || row < 0 || row >= static_cast<int> (parts_.size ())) {
      if (row < 0) {
         statusBar ()->showMessage (T ("Select a part in the list"), 4000);
      }
      return;
   }
   PartInfoDialog dialog (partInfoInput (row), this);
   if (dialog.exec () == QDialog::Accepted && dialog.chosenQuantity () > 0) {
      parts_[static_cast<size_t> (row)].copies = std::clamp (dialog.chosenQuantity (), 1, 9999);
      refreshParts ();
      table_->selectRow (row);
      updateResultPanel ();
      statusBar ()->showMessage (T ("“%1”: %2 copies").arg (QString::fromStdString (parts_[static_cast<size_t> (row)].id)).arg (parts_[static_cast<size_t> (row)].copies), 5000);
   }
}

void MainWindow::showPartsMenu (const QPoint &pos)
{
   const int row = table_->rowAt (pos.y ());
   if (row < 0 || job_) {
      return;
   }
   table_->selectRow (row);
   QMenu menu (this);
   menu.addAction (Theme::icon (QStringLiteral ("dims")), T ("Details and how many fit…"), this, [this, row] { showPartInfo (row); });
   menu.addAction (Theme::icon (QStringLiteral ("edit")), T ("Edit…"), this, [this, row] { editPart (row); });
   menu.addAction (Theme::icon (QStringLiteral ("workshop")), T ("Drawing of this part (PDF)…"), this, [this, row] {
      const QString base = QString::fromStdString (parts_[static_cast<size_t> (row)].id).replace (QRegularExpression (QStringLiteral ("[\\\\/:*?\"<>|]")), QStringLiteral ("_"));
      const QString path = FileDialogs::getSaveFileName (this, T ("Part drawings"), base + T (".pdf"), T ("PDF (*.pdf)"));
      if (!path.isEmpty ()) {
         if (exportPartDrawings (path, row)) {
            statusBar ()->showMessage (T ("Part drawings saved in %1").arg (FileDialogs::shown (path)), 6000);
         } else {
            QMessageBox::warning (this, T ("Nestalis"), T ("Could not write the file:\n%1").arg (path));
         }
      }
   });
   if (manualMode_) {
      menu.addAction (Theme::icon (QStringLiteral ("target")), T ("Place on the sheet"), this, &MainWindow::onPlaceSelected);
      menu.addAction (fillAction_);
   }
   menu.addAction (Theme::icon (QStringLiteral ("mirror")), T ("Add the mirror image"), this, [this, row] { addMirroredPart (row); });
   menu.addAction (Theme::icon (QStringLiteral ("library")), T ("Save in my library"), this, [this, row] {
      const Part &part = parts_[static_cast<size_t> (row)];
      if (PartLibrary::addMyPart (part)) {
         statusBar ()->showMessage (T ("“%1” saved in your library: it is in Library › My parts, for any job")
                                          .arg (QString::fromStdString (part.id)),
                                    6000);
      }
   });
   // Which way the part may turn: as the job, along the grain, or as drawn.
   QMenu *turns = menu.addMenu (Theme::icon (QStringLiteral ("rotate-right")), T ("This part’s rotations"));
   const std::vector<double> now = parts_[static_cast<size_t> (row)].rotations;
   const struct {
      const char *text;
      const char *tip;
      std::vector<double> angles;
   } choices[] = {{"The job’s", "Turns as “Allowed rotations” says", {}},
                  {"Only 0° and 180° (rolling direction)", "For brushed, polished or grained sheet: the part is not turned across", {0.0, 180.0}},
                  {"No rotation (as drawn)", "Always in the drawing’s position", {0.0}}};
   for (const auto &c : choices) {
      QAction *a = turns->addAction (T (c.text), this, [this, row, angles = c.angles] { setPartRotations (row, angles); });
      a->setCheckable (true);
      a->setChecked (now == c.angles);
      a->setToolTip (T (c.tip));
   }
   QAction *filler = menu.addAction (Theme::icon (QStringLiteral ("fill")), T ("Filler part (only in the space left)"), this,
                                     [this, row] (bool on) { setPartFiller (row, on); });
   filler->setCheckable (true);
   filler->setChecked (parts_[static_cast<size_t> (row)].filler);
   filler->setToolTip (T ("Its copies are nested only into the free space the other parts leave on their sheets, as "
                          "many as fit: no sheet is opened for them"));
   QAction *urgent = menu.addAction (Theme::icon (QStringLiteral ("urgent")), T ("Urgent (on the first sheets)"), this,
                                     [this, row] (bool on) { setPartUrgent (row, on); });
   urgent->setCheckable (true);
   urgent->setChecked (parts_[static_cast<size_t> (row)].urgent);
   urgent->setToolTip (T ("Its copies are nested before the others, so they go on the first sheets, the ones cut first; "
                          "the other parts fill the space they leave"));
   menu.setToolTipsVisible (true);
   menu.addSeparator ();
   menu.addAction (Theme::icon (QStringLiteral ("remove")), T ("Remove from the list"), this, &MainWindow::onRemoveSelected);
   menu.exec (table_->viewport ()->mapToGlobal (pos));
}

void MainWindow::refreshParts ()
{
   const int keep = table_->currentRow ();
   table_->setRowCount (static_cast<int> (parts_.size ()));
   for (int row = 0; row < static_cast<int> (parts_.size ()); ++row) {
      const Part &part = parts_[static_cast<size_t> (row)];
      auto *item = new QTableWidgetItem (partIcon (part, NestView::partColor (row)), QString::fromStdString (part.id));
      // The turning rule first, so a narrow list still shows it (the check's mark goes before: updatePartFlags).
      item->setData (Qt::UserRole + 1, (part.filler ? T ("filler · ") : part.urgent ? T ("urgent · ") : QString ()) + rotationText (part)
                                          + sizeText (part) + T (" mm"));
      item->setData (Qt::UserRole + 2, QString::fromStdString (part.id)
                        + (part.rotations.empty ()       ? QString ()
                           : part.rotations.size () == 1 ? T ("\nAlways goes as drawn (not rotated)")
                                                         : T ("\nOnly along the rolling direction: 0° or 180°"))
                        + (part.filler ? T ("\nFiller part: only in the space the others leave, up to this quantity") : QString ())
                        + (part.urgent && !part.filler ? T ("\nUrgent: nested first, on the first sheets") : QString ())
                        + (part.marks.empty () ? QString () : T ("\nBend or marking lines to engrave: %1").arg (part.marks.size ())));
      table_->setItem (row, 0, item);

      auto *spin = new QSpinBox;
      spin->setRange (1, 9999);
      spin->setValue (part.copies);
      connect (spin, QOverload<int>::of (&QSpinBox::valueChanged), this, [this, row] (int value) {
         if (row < static_cast<int> (parts_.size ())) {
            parts_[static_cast<size_t> (row)].copies = value;
            partsSummary_->setText (partsSummaryText ());
            updateResultPanel ();
         }
      });
      table_->setCellWidget (row, 1, spin);
   }
   if (keep >= 0 && keep < static_cast<int> (parts_.size ())) {
      table_->selectRow (keep);
   } else {
      table_->clearSelection ();
   }

   partsStack_->setCurrentIndex (parts_.empty () ? 0 : 1);
   if (welcome_) {
      welcome_->setVisible (parts_.empty ());
      placeWelcome ();
   }
   // The search box, from ten kinds of part on (or while something is being searched).
   partsFilter_->setVisible (parts_.size () >= 10 || !partsFilter_->text ().isEmpty ());
   applyPartsFilter ();
   updatePartFlags ();
   updatePartButtons ();
   updateResultPanel ();
}

void MainWindow::updatePartButtons ()
{
   const bool idle = job_ == nullptr;
   const bool selected = selectedRow () >= 0;
   editButton_->setEnabled (idle && selected);
   removeButton_->setEnabled (idle && selected);
   placeButton_->setEnabled (idle && selected);
   placeButton_->setVisible (manualMode_);
   dragHint_->setVisible (manualMode_ && !parts_.empty ());
   editAction_->setEnabled (idle && selected);
   removeAction_->setEnabled (idle && selected);
   mirrorAction_->setEnabled (idle && selected);
   partInfoAction_->setEnabled (idle && selected);
   if (fillAction_) {
      fillAction_->setEnabled (idle && selected);
   }
   nestButton_->setEnabled (job_ != nullptr || !parts_.empty ());
   if (nestAction_) {
      nestAction_->setEnabled (job_ != nullptr || !parts_.empty ()); // as the Nest button
   }
}

// ==================================================================================== sheet

Bin MainWindow::currentBin () const
{
   // The zones to keep free are holes of the sheet: merged where they overlap, cut to the sheet.
   return SheetZones::bin (sheetWidth_->value (), sheetHeight_->value (), zones_);
}

void MainWindow::setSheetZones (const std::vector<QRectF> &zones)
{
   std::vector<QRectF> clean;
   for (const QRectF &z : zones) {
      const QRectF n = z.normalized ();
      if (n.width () > 0.0 && n.height () > 0.0) {
         clean.push_back (n);
      }
   }
   if (clean == zones_) {
      return;
   }
   zones_ = std::move (clean);
   onSheetChanged (false);
   updateWindowTitle ();
}

NestConfig MainWindow::currentConfig () const
{
   NestConfig config;
   config.spacing = toInternal (spacing_->value ());
   config.margin = toInternal (margin_->value ());
   config.rotations = RotationPolicy::discrete (allowedRotations ());
   config.timeLimitSec = optimise_->value ();
   return config;
}

void MainWindow::syncSheetFormat ()
{
   // The format that matches the fields, or "Personalizado".
   int match = 0;
   for (int i = 1; i < sheetFormat_->count (); ++i) {
      const QSizeF size = sheetFormat_->itemData (i).toSizeF ();
      if (std::abs (size.width () - sheetWidth_->value ()) < 0.5 && std::abs (size.height () - sheetHeight_->value ()) < 0.5) {
         match = i;
         break;
      }
   }
   const QSignalBlocker block (sheetFormat_);
   sheetFormat_->setCurrentIndex (match);
}

void MainWindow::onSheetChanged (bool resized)
{
   syncSheetFormat ();
   updatePartFlags (); // bigger than the sheet?
   // The layout keeps every part where it is; whatever no longer fits is marked in red.
   layout_.setBin (currentBin ());
   layout_.setMargin (toInternal (margin_->value ()));
   layout_.setSpacing (toInternal (spacing_->value ()));
   view_->refresh (resized);
   updateViewHeader ();
   updateResultPanel ();
}

QByteArray MainWindow::inputSignature () const
{
   QByteArray data;
   QDataStream out (&data, QIODevice::WriteOnly);
   for (const QRectF &z : zones_) { // only when there is some, so older signatures still match
      out << QByteArray ("zone") << z;
   }
   for (const Part &p : parts_) {
      out << QByteArray::fromStdString (p.id) << p.copies << static_cast<quint32> (p.shape.outer.size ());
      for (const auto &q : p.shape.outer) {
         out << static_cast<qint64> (q.x) << static_cast<qint64> (q.y);
      }
      for (const auto &h : p.shape.holes) {
         for (const auto &q : h) {
            out << static_cast<qint64> (q.x) << static_cast<qint64> (q.y);
         }
      }
   }
   out << sheetWidth_->value () << sheetHeight_->value () << margin_->value () << spacing_->value () << rotations_->currentIndex ();
   for (const Part &p : parts_) {
      // Only when there is some, so projects saved before keep their signature.
      if (p.filler) {
         out << QByteArray ("filler") << QByteArray::fromStdString (p.id);
      }
      if (p.urgent) {
         out << QByteArray ("urgent") << QByteArray::fromStdString (p.id);
      }
      if (!p.rotations.empty ()) {
         out << QByteArray::fromStdString (p.id);
         for (double a : p.rotations) {
            out << a;
         }
      }
   }
   return QCryptographicHash::hash (data, QCryptographicHash::Sha1);
}

void MainWindow::setSpacing (double mm)
{
   spacing_->setValue (mm);
}

void MainWindow::setSheetSize (double width, double height)
{
   sheetWidth_->setValue (width);
   sheetHeight_->setValue (height);
}

void MainWindow::setMargin (double mm)
{
   margin_->setValue (mm);
}

double MainWindow::spacing () const
{
   return spacing_->value ();
}

void MainWindow::setOptimiseSeconds (int seconds)
{
   optimise_->setValue (seconds);
}

// ==================================================================================== nesting

void MainWindow::setBusy (bool busy)
{
   if (busy) {
      stopSimulation ();
   }
   if (undoButton_) {
      // job_ is set (or cleared) around this call: update once it has settled.
      QTimer::singleShot (0, this, &MainWindow::updateUndoActions);
   }
   nestButton_->setText (busy ? T ("Stop") : T ("Nest"));
   if (nestAction_) {
      nestAction_->setProperty ("busy", busy);
      nestAction_->setProperty ("ribbonIcon", QLatin1String (busy ? "stop" : "play"));
      nestAction_->setIconText (busy ? T ("Stop") : T ("Nest"));
      nestAction_->setText (busy ? T ("&Stop nesting") : T ("&Nest automatically"));
      nestAction_->setEnabled (busy || !parts_.empty ()); // Stop while busy; nothing to nest without parts
      for (QAction *a : {openAction_, drawAction_, clearAction_}) {
         a->setEnabled (!busy);
      }
   }
   Theme::setIcon (nestButton_, QLatin1String (busy ? "stop" : "play"), true);
   nestButton_->setProperty ("busy", busy); // the style sheet turns the button red while running
   nestButton_->style ()->unpolish (nestButton_);
   nestButton_->style ()->polish (nestButton_);
   progress_->setVisible (busy);
   // While nesting, only "Detener" makes sense: everything the result depends on is frozen.
   for (QWidget *w : std::initializer_list<QWidget *> {openButton_, drawButton_, libraryButton_, addButton_, partsMore_, table_, sheetCard_, autoTab_, manualTab_,
                                                       rotations_, optimise_}) {
      w->setEnabled (!busy);
   }
   autoAction_->setEnabled (!busy);
   manualAction_->setEnabled (!busy);
   updatePartButtons ();
}

void MainWindow::onNestClicked ()
{
   if (job_) {
      job_->stop ();
      nestButton_->setEnabled (false);
      nestAction_->setEnabled (false);
      statusBar ()->showMessage (T ("Stopping…"));
      return;
   }
   if (parts_.empty ()) {
      statusBar ()->showMessage (T ("Add parts to the list first"), 5000);
      return;
   }
   if (editedByHand_ && !layout_.items ().empty ()) {
      const auto answer = QMessageBox::question (
            this, T ("Nest"), T ("Automatic nesting will replace the placement you adjusted by hand.\nDo you want to "
                                   "continue?"),
            QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel);
      if (answer != QMessageBox::Yes) {
         return;
      }
   }
   startNesting ();
}

void MainWindow::startNesting ()
{
   if (job_ || parts_.empty ()) {
      return;
   }
   if (manualMode_) {
      setManualMode (false); // the result of an automatic nest is shown in automatic mode
   }
   firstUsed_ = -1.0;
   firstBins_ = 0;
   cutSheets_.clear (); // a new layout: none of its sheets is cut yet
   cutLogged_ = false;
   pendingSignature_ = inputSignature ();
   job_ = new NestJob (parts_, currentBin (), currentConfig (), this);
   progress_->setRange (0, std::max (1, totalCopies ()));
   progress_->setValue (0);
   progress_->setFormat (T ("%v of %m parts"));
   connect (job_, &NestJob::progress, this, [this] (int done, int total) {
      progress_->setMaximum (std::max (1, total));
      progress_->setValue (done);
   });
   connect (job_, &NestJob::improved, this, &MainWindow::onJobImproved);
   connect (job_, &NestJob::generation, this, [this] (int, int evaluations) {
      if (optimising_ && job_) {
         const int limit = static_cast<int> (job_->config ().timeLimitSec);
         const int elapsed = static_cast<int> (optimiseClock_.elapsed () / 1000);
         progress_->setRange (0, std::max (1, limit));
         progress_->setValue (std::min (elapsed, limit));
         progress_->setFormat (T ("Optimising… %1 of %2 s  ·  %3 tries").arg (elapsed).arg (limit).arg (evaluations));
      }
   });
   connect (job_, &QThread::finished, this, &MainWindow::onJobFinished);
   connect (job_, &NestJob::finishedHere, this, &MainWindow::onJobFinished); // without threads (a web browser)
   optimising_ = false;
   setBusy (true);
   statusBar ()->showMessage (T ("Nesting…"));
   job_->begin ();
}

void MainWindow::applyNest (const Solution &solution, bool fit)
{
   layout_.reset (job_->parts (), job_->bin (), job_->config ().spacing, job_->config ().margin, &solution);
   fromNest_ = true;
   editedByHand_ = false;
   nestSignature_ = pendingSignature_;
   nestCancelled_ = solution.cancelled;
   view_->refresh (fit);
   updateViewHeader ();
   updateResultPanel ();
}

void MainWindow::onJobImproved (int generation)
{
   if (!job_) {
      return;
   }
   const bool first = !optimising_;
   if (first) {
      optimising_ = true;
      optimiseClock_.start ();
      if (job_->config ().timeLimitSec > 0.0) {
         progress_->setRange (0, 0);
         progress_->setFormat (T ("Optimising…"));
         statusBar ()->showMessage (T ("First nesting ready. Looking for a better one…"));
      }
   }
   const Solution solution = job_->latest ();
   if (firstUsed_ < 0.0) {
      firstUsed_ = solution.usedWidth;
      firstBins_ = solution.binsUsed;
   }
   nestNote_ = generation > 0 ? T ("Improved after %1 tries").arg (solution.evaluations) : QString ();
   applyNest (solution, first);
}

void MainWindow::onJobFinished ()
{
   NestJob *job = job_;
   if (!job->error ().isEmpty ()) {
      job_ = nullptr;
      setBusy (false);
      QMessageBox::critical (this, T ("Nestalis"), T ("Nesting failed:\n%1").arg (job->error ()));
      job->deleteLater ();
      emit nestingFinished ();
      return;
   }
   const Solution solution = job->solution ();
   const double seconds = job->elapsedMs () / 1000.0;
   nestNote_ = solution.evaluations > 1
                     ? T ("Computed in %1 s  ·  %2 tries").arg (QLocale ().toString (seconds, 'f', seconds < 10 ? 2 : 1)).arg (solution.evaluations)
                     : T ("Computed in %1 s").arg (QLocale ().toString (seconds, 'f', seconds < 10 ? 2 : 1));
   applyNest (solution, !optimising_);
   job_ = nullptr;
   job->deleteLater ();
   optimising_ = false;
   setBusy (false);
   recordState (); // the whole nesting is one step to undo
   statusBar ()->showMessage (solution.cancelled ? T ("Nesting stopped") : T ("Nesting finished"), 5000);
   emit nestingFinished ();
}

// ==================================================================================== modes

void MainWindow::setManualMode (bool on)
{
   if (job_) {
      on = false; // no editing while the nester works
   }
   autoTab_->setChecked (!on);
   manualTab_->setChecked (on);
   autoAction_->setChecked (!on);
   manualAction_->setChecked (on);
   if (on == manualMode_) {
      return;
   }
   manualMode_ = on;

   // Same layout in both modes: manual mode simply makes it editable.
   modeStack_->setCurrentIndex (on ? 1 : 0);
   view_->setCollision (collision_->isChecked ());
   view_->setEditable (on);
   table_->setDragEnabled (on);
   updatePartButtons ();
   updateViewHeader ();
   updateSelectionTools ();
   updateResultPanel ();
   statusBar ()->showMessage (on ? T ("Manual mode: drag parts from the list onto the sheet") : T ("Automatic mode"), 5000);
}

// ==================================================================================== layout and result

bool MainWindow::hasSolution () const
{
   return !layout_.items ().empty ();
}

void MainWindow::onLayoutEdited ()
{
   editedByHand_ = true;
   updateViewHeader ();
   updateResultPanel ();
   updateSelectionTools ();
}

void MainWindow::updateViewHeader ()
{
   const Box box = layout_.sheetBox ();
   const QString size = T ("%1 × %2 mm").arg (mm ((box.max_x - box.min_x) / kScale), mm ((box.max_y - box.min_y) / kScale));
   const int sheets = layout_.sheetCount ();
   const QString sheetsText = sheets == 1 ? T ("1 sheet of %1").arg (size) : T ("%1 sheets of %2").arg (sheets).arg (size);

   if (manualMode_) {
      viewTitle_->setText (T ("Manual placement"));
      viewSubtitle_->setText (sheetsText + T ("  ·  drag parts from the list"));
   } else if (layout_.items ().empty ()) {
      viewTitle_->setText (T ("Sheet preview"));
      viewSubtitle_->setText (size + (margin_->value () > 0 ? T ("  ·  %1 mm margin").arg (mm (margin_->value ())) : QString ()));
   } else if (editedByHand_) {
      viewTitle_->setText (T ("Placement adjusted by hand"));
      viewSubtitle_->setText (sheetsText);
   } else {
      viewTitle_->setText (T ("Nesting result"));
      viewSubtitle_->setText (sheetsText);
   }
   sheetCount_->setText (QString::number (sheets));
   QStringList job;
   if (!jobInfo_.order.isEmpty ()) {
      job << T ("WO %1").arg (jobInfo_.order);
   }
   if (!jobInfo_.customer.isEmpty ()) {
      job << jobInfo_.customer;
   }
   if (jobInfo_.due.isValid ()) {
      job << T ("due %1").arg (jobInfo_.due.toString (QStringLiteral ("dd/MM")));
   }
   if (!job.isEmpty ()) {
      viewSubtitle_->setText (job.join (T ("  ·  ")) + T ("  ·  ") + viewSubtitle_->text ());
   }
}

void MainWindow::updateSelectionTools ()
{
   const int sel = view_->selectedItem ();
   const bool show = manualMode_ && sel >= 0 && sel < static_cast<int> (layout_.items ().size ());
   selectionTools_->setVisible (show);
   if (show) {
      const SolutionItem &it = layout_.items ()[static_cast<size_t> (sel)];
      selectionName_->setText (QString::fromStdString (layout_.parts ()[static_cast<size_t> (it.partIndex)].id));
   }
}

std::vector<SheetCandidate> MainWindow::sheetCandidates () const
{
   std::vector<SheetCandidate> out;
   const QuoteSettings quote = Quoting::loadSettings ();
   // What the rack has of this material and thickness: remnants first, they are already paid.
   std::vector<StockItem> stock = Stock::load ();
   std::stable_sort (stock.begin (), stock.end (), [] (const StockItem &a, const StockItem &b) { return a.remnant && !b.remnant; });
   for (const StockItem &item : stock) {
      if (item.quantity > 0 && item.width > 0 && item.height > 0 && item.material == quote.material.name
          && std::fabs (item.thickness - quote.material.thickness) < 1e-6) {
         SheetCandidate c;
         c.name = (item.remnant ? T ("Remnant %1") : T ("Stock sheet %1")).arg (item.sizeText ());
         c.width = item.width;
         c.height = item.height;
         c.fromStock = true;
         c.stock = item;
         out.push_back (std::move (c));
      }
   }
   const double w = sheetWidth_->value (), h = sheetHeight_->value ();
   auto same = [] (double a, double b) { return std::fabs (a - b) < 0.05; };
   std::vector<SheetCandidate> formats;
   bool currentListed = false;
   for (int i = 1; i < sheetFormat_->count (); ++i) {
      const QSizeF size = sheetFormat_->itemData (i).toSizeF ();
      if (size.isEmpty () || std::any_of (formats.begin (), formats.end (), [&] (const SheetCandidate &f) {
             return same (f.width, size.width ()) && same (f.height, size.height ());
          })) {
         continue; // 2500 × 1250 is a sheet and a board: once is enough
      }
      SheetCandidate c;
      c.name = sheetFormat_->itemText (i);
      c.width = size.width ();
      c.height = size.height ();
      c.current = same (c.width, w) && same (c.height, h);
      currentListed = currentListed || c.current;
      formats.push_back (std::move (c));
   }
   if (!currentListed) {
      SheetCandidate c;
      c.name = T ("Current sheet %1 × %2").arg (mm (w), mm (h));
      c.width = w;
      c.height = h;
      c.current = true;
      out.push_back (std::move (c));
   }
   out.insert (out.end (), formats.begin (), formats.end ());
   return out;
}

void MainWindow::useSheetCandidate (const SheetCandidate &candidate)
{
   if (job_) {
      return;
   }
   if (candidate.fromStock) {
      useStockItem (candidate.stock);
   } else {
      setSheetSize (candidate.width, candidate.height);
   }
   statusBar ()->showMessage (T ("Job sheet: %1").arg (candidate.name), 6000);
   if (!parts_.empty ()) {
      startNesting ();
   }
}

void MainWindow::showSheetZones ()
{
   if (job_) {
      statusBar ()->showMessage (T ("Wait for the nesting to finish, or stop it"), 5000);
      return;
   }
   SheetZonesDialog dialog (sheetWidth_->value (), sheetHeight_->value (), margin_->value (), zones_, this);
   if (dialog.exec () != QDialog::Accepted) {
      return;
   }
   const size_t before = zones_.size ();
   setSheetZones (dialog.zones ());
   statusBar ()->showMessage (zones_.empty () ? (before ? T ("No zones kept free: the whole sheet can be used") : QString ())
                                              : T ("%1 zones kept free on every sheet: nest again to use them").arg (zones_.size ()),
                              6000);
}

void MainWindow::compareSheets ()
{
   if (job_ || parts_.empty ()) {
      statusBar ()->showMessage (job_ ? T ("Wait for the nesting to finish, or stop it") : T ("Add parts to the list first"), 5000);
      return;
   }
   SheetCompareDialog dialog (parts_, currentConfig (), Quoting::loadSettings ().material, sheetCandidates (), this, zones_);
   if (dialog.exec () == QDialog::Accepted && dialog.chosen ()) {
      useSheetCandidate (*dialog.chosen ());
   }
}

int MainWindow::clearSheets ()
{
   const int placed = static_cast<int> (layout_.items ().size ());
   if (job_ || placed == 0) {
      statusBar ()->showMessage (job_ ? T ("Wait for the nesting to finish, or stop it") : T ("There are no parts on the sheets"), 4000);
      return 0;
   }
   stopSimulation ();
   // The same parts, sheet, margin and gap: only the placements go.
   std::vector<Part> parts = layout_.parts ();
   Bin bin = layout_.bin ();
   const i64 spacing = layout_.spacing (), margin = layout_.margin ();
   layout_.reset (std::move (parts), std::move (bin), spacing, margin, nullptr);
   fromNest_ = editedByHand_ = nestCancelled_ = false;
   nestSignature_.clear ();
   view_->refresh (true);
   updateViewHeader ();
   updateResultPanel (); // records the step for undo
   updateSelectionTools ();
   statusBar ()->showMessage ((placed == 1 ? T ("1 part taken off the sheets. Ctrl+Z puts it back.")
                                             : T ("%1 parts taken off the sheets. Ctrl+Z puts them back.").arg (placed)), 6000);
   return placed;
}

void MainWindow::updateResultPanel ()
{
   const bool canClear = !job_ && !layout_.items ().empty ();
   if (clearSheetsAction_) {
      clearSheetsAction_->setEnabled (canClear);
      clearSheetsButton_->setEnabled (canClear);
   }
   updateWindowTitle ();
   updateCutPanel ();
   recordState ();
   const Theme::Palette &c = Theme::colors ();
   const Solution sol = layout_.solution ();
   const int placed = static_cast<int> (sol.placements.size ());
   exportAction_->setEnabled (placed > 0);
   if (dxfAction_) {
      dxfAction_->setEnabled (placed > 0);
      quoteAction_->setEnabled (placed > 0);
   }
   // What needs a result (a program, a shop sheet, labels), off until there is one, as the quote.
   for (QAction *a : {workshopAction_, sendAction_, gcodeAction_, labelsPdfAction_}) {
      if (a) {
         a->setEnabled (placed > 0);
      }
   }

   if (placed == 0) {
      statPlaced_->setText (QStringLiteral ("—"));
      statPlaced_->setProperty ("attention", false);
      statPlaced_->style ()->unpolish (statPlaced_);
      statPlaced_->style ()->polish (statPlaced_);
      statSheets_->setText (QStringLiteral ("—"));
      statDensity_->setText (QStringLiteral ("—"));
      if (manualMode_) {
         summary_->setText (T ("Drag parts from the list onto the sheet, or select one and press <b>Place</b>."));
      } else if (parts_.empty ()) {
         summary_->setText (T ("Add parts to the list and press <b>Nest</b>."));
      } else {
         summary_->setText (T ("Press <b>Nest</b> to place the %1 parts of the list.").arg (totalCopies ()));
      }
      updateReportBadge ();
      return;
   }

   // Compare with the parts list as it is now (it may have changed since the layout was made).
   // Filler parts are "as many as fit": counted apart, never missing.
   int requested = 0, fromList = 0, fillerAsked = 0, fillerPlaced = 0;
   for (const Part &p : parts_) {
      const int index = layout_.indexOf (p);
      const int n = index < 0 ? 0
                              : static_cast<int> (std::count_if (sol.placements.begin (), sol.placements.end (),
                                                                 [index] (const SolutionItem &it) { return it.partIndex == index; }));
      if (p.filler) {
         fillerAsked += p.copies;
         fillerPlaced += std::min (n, p.copies);
      } else {
         requested += p.copies;
         fromList += std::min (n, p.copies);
      }
   }
   const int missing = requested - fromList;
   const int conflicts = view_->conflictCount ();
   const bool fresh = fromNest_ && !editedByHand_;
   const bool listChanged = fromNest_ && inputSignature () != nestSignature_;
   const bool stale = listChanged && !manualMode_;

   statPlaced_->setText (missing > 0 ? T ("%1 / %2").arg (placed).arg (requested + fillerPlaced) : QString::number (placed));
   if (statPlaced_->property ("attention").toBool () != (missing > 0)) { // parts missing: the figure in the warning colour
      statPlaced_->setProperty ("attention", missing > 0);
      statPlaced_->style ()->unpolish (statPlaced_);
      statPlaced_->style ()->polish (statPlaced_);
   }
   statSheets_->setText (QString::number (sol.binsUsed));
   applyCutSheets ();
   statDensity_->setText (T ("%1 %").arg (QLocale ().toString (sol.density * 100.0, 'f', 1)));

   const Box box = layout_.sheetBox ();
   QStringList lines;
   lines << T ("Last sheet: used <b style='color:%1'>%2</b> of %3 mm")
                  .arg (c.text.name ())
                  .arg (QLocale ().toString (sol.usedWidth, 'f', 0))
                  .arg (QLocale ().toString ((box.max_x - box.min_x) / kScale, 'f', 0));
   {
      const std::vector<double> remnants = remnantCuts ();
      for (int s = static_cast<int> (remnants.size ()) - 1; s >= 0; --s) {
         if (remnants[static_cast<size_t> (s)] >= 0.0) {
            lines << T ("<span style='color:%1'>Usable remnant on sheet %2: %3 × %4 mm</span>")
                           .arg (c.success.name ())
                           .arg (s + 1)
                           .arg (QLocale ().toString (box.max_x / kScale - remnants[static_cast<size_t> (s)], 'f', 0))
                           .arg (QLocale ().toString ((box.max_y - box.min_y) / kScale, 'f', 0));
            break;
         }
      }
   }
   {
      // Sheets with exactly the same parts in the same places: one program, cut several times.
      std::map<std::vector<std::tuple<int, long long, i64, i64>>, std::vector<int>> bySheet;
      std::vector<std::vector<std::tuple<int, long long, i64, i64>>> sheets (static_cast<size_t> (std::max (0, sol.binsUsed)));
      for (const SolutionItem &it : sol.placements) {
         if (it.binIndex >= 0 && it.binIndex < static_cast<int> (sheets.size ())) {
            sheets[static_cast<size_t> (it.binIndex)].emplace_back (it.partIndex, std::llround (it.rotationDeg * 100.0), it.tx, it.ty);
         }
      }
      for (size_t k = 0; k < sheets.size (); ++k) {
         if (!sheets[k].empty ()) {
            std::sort (sheets[k].begin (), sheets[k].end ());
            bySheet[sheets[k]].push_back (static_cast<int> (k) + 1);
         }
      }
      std::vector<std::vector<int>> same;
      for (const auto &g : bySheet) {
         if (g.second.size () > 1) {
            same.push_back (g.second);
         }
      }
      std::sort (same.begin (), same.end ()); // by their first sheet
      QStringList groups;
      for (const auto &g : same) {
         QStringList numbers;
         for (int n : g) {
            numbers << QString::number (n);
         }
         groups << numbers.join (QStringLiteral (" = "));
      }
      if (!groups.isEmpty ()) {
         lines << T ("Identical sheets: %1 (the same program works for all of them)").arg (groups.join (QStringLiteral ("  ·  ")));
      }
   }
   if (fillerAsked > 0) {
      lines << T ("Filler parts: <b>%1</b> of %2 fitted in the space left").arg (fillerPlaced).arg (fillerAsked);
   }
   if (!zones_.empty ()) {
      const double taken = SheetZones::area (sheetWidth_->value (), sheetHeight_->value (), zones_);
      lines << T ("Zones kept free: %1 on every sheet (%2 % of it)")
                  .arg (zones_.size ())
                  .arg (number (100.0 * taken / std::max (1.0, sheetWidth_->value () * sheetHeight_->value ()), 1));
   }
   if (const int u = urgentSheets (); u > 0) {
      lines << (u == 1 ? T ("Urgent parts: all on sheet <b>1</b>: cut it first") : T ("Urgent parts: all on sheets <b>1–%1</b>: cut them first").arg (u));
   }
   {
      // Copies beyond the list: fills of a sheet, or parts placed by hand.
      int extra = 0;
      for (size_t p = 0; p < layout_.parts ().size (); ++p) {
         const int placedOfPart = static_cast<int> (std::count_if (sol.placements.begin (), sol.placements.end (),
                                                                  [p] (const SolutionItem &it) { return it.partIndex == static_cast<int> (p); }));
         const int listIndex = [&] {
            for (size_t r = 0; r < parts_.size (); ++r) {
               if (layout_.indexOf (parts_[r]) == static_cast<int> (p)) {
                  return static_cast<int> (r);
               }
            }
            return -1;
         }();
         extra += std::max (0, placedOfPart - (listIndex >= 0 ? parts_[static_cast<size_t> (listIndex)].copies : 0));
      }
      if (extra > 0) {
         lines << T ("%1 parts more than on the list (fill)").arg (extra);
      }
   }
   if (fresh) {
      if (firstUsed_ > 0.0 && firstBins_ == sol.binsUsed && sol.usedWidth < firstUsed_ - 0.5) {
         lines << T ("<span style='color:%1'>Optimisation trimmed %2 mm</span>").arg (c.success.name ()).arg (QLocale ().toString (firstUsed_ - sol.usedWidth, 'f', 0));
      } else if (firstBins_ > sol.binsUsed) {
         lines << T ("<span style='color:%1'>Optimisation saved %2 %3</span>")
                        .arg (c.success.name ())
                        .arg (firstBins_ - sol.binsUsed)
                        .arg (firstBins_ - sol.binsUsed == 1 ? T ("sheet") : T ("sheets"));
      }
      if (!nestNote_.isEmpty ()) {
         lines << nestNote_;
      }
      if (nestCancelled_) {
         lines << T ("<span style='color:%1'>Nesting stopped: partial result</span>").arg (c.warning.name ());
      }
   } else if (editedByHand_) {
      lines << T ("Placement adjusted by hand");
   }
   if (conflicts > 0) {
      lines << T ("<span style='color:%1'>%2 %3 or %4 of the sheet</span>")
                     .arg (c.danger.name ())
                     .arg (conflicts)
                     .arg (conflicts == 1 ? T ("part overlaps") : T ("parts overlap"))
                     .arg (conflicts == 1 ? T ("goes out") : T ("go out"));
   }
   if (missing > 0) {
      if (fresh && !listChanged && !nestCancelled_) {
         lines << T ("<span style='color:%1'>%2</span>")
                        .arg (c.danger.name ())
                        .arg (missing == 1 ? T ("1 part does not fit on the sheet") : T ("%1 parts do not fit on the sheet").arg (missing));
      } else {
         lines << (missing == 1 ? T ("1 part of the list is still not placed") : T ("%1 parts of the list are still not placed").arg (missing));
      }
   }
   if (stale) {
      lines << T ("<span style='color:%1'>You have changed the parts or the sheet since the last "
                  "nesting. Press Nest to update it.</span>")
                     .arg (c.warning.name ());
   }
   summary_->setText (lines.join (QStringLiteral ("<br>")));
   updateReportBadge ();
}

// ==================================================================================== theme

void MainWindow::setTheme (Theme::Mode mode)
{
   Theme::saveMode (mode);
   if (mode != Theme::mode ()) {
      Theme::apply (*qApp, mode);
   } else {
      onThemeChanged ();
   }
}

void MainWindow::onThemeChanged ()
{
   const bool dark = Theme::isDark ();
   Theme::refreshIcons (this);
   partsMore_->setIcon (Theme::icon (QStringLiteral ("more")));
   emptyIcon_->setPixmap (Theme::icon (QStringLiteral ("parts"), Theme::colors ().muted).pixmap (QSize (44, 44)));
   if (reportIcon_) {
      reportIcon_->setPixmap (Theme::icon (QStringLiteral ("doc"), Theme::colors ().accent).pixmap (20, 20));
      reportChevron_->setPixmap (Theme::icon (QLatin1String (reportPanel_->isVisible () ? "chevron" : "chevron-right")).pixmap (14, 14));
   }
   darkAction_->setChecked (dark);
   lightAction_->setChecked (!dark);
   if (themeAction_) {
      updateThemeAction ();
      ribbon_->refreshIcons ();
   }
   refreshParts ();
   Theme::applyTitleBar (this);
}

// ==================================================================================== cutting

CutParams MainWindow::effectiveCutParams () const
{
   CutParams p = machine_.params;
   // The lead-in starts off the part: never further out than the gap to the next part.
   p.leadIn = std::max (0.0, std::min (p.leadIn, spacing_->value ()));
   p.order = static_cast<CutOrder> (cutOrder ());
   p.commonLine = commonLine_;
   p.headShield = headShield_;
   return p;
}

std::vector<CutSheetPlan> MainWindow::planFor (const CutParams &params, std::vector<std::vector<int>> *itemsOfOut) const
{
   const int sheets = layout_.sheetCount ();
   std::vector<std::vector<Polygon>> shapes (static_cast<size_t> (sheets));
   std::vector<std::vector<int>> itemsOf (static_cast<size_t> (sheets));
   const auto &items = layout_.items ();
   for (size_t i = 0; i < items.size (); ++i) {
      const SolutionItem &it = items[i];
      if (it.binIndex < 0 || it.binIndex >= sheets) {
         continue;
      }
      shapes[static_cast<size_t> (it.binIndex)].push_back (
            Geometry::translatePoly (layout_.shape (it.partIndex, it.rotationDeg), it.tx, it.ty));
      itemsOf[static_cast<size_t> (it.binIndex)].push_back (static_cast<int> (i));
   }
   // The head starts and ends at the bottom-left corner of the sheet (the machine origin).
   const Box box = layout_.sheetBox ();
   const CutPoint home {box.min_x / kScale, box.max_y / kScale};
   const std::vector<double> remnants = remnant_ ? remnantCuts () : std::vector<double> ();
   std::vector<CutSheetPlan> plans;
   for (size_t s = 0; s < shapes.size (); ++s) {
      plans.push_back (CutPlanner::plan (shapes[s], params, home));
      if (skeleton_ && !shapes[s].empty ()) {
         // The skeleton in pieces: up to the remnant line, or to the parts; the remnant stays whole.
         const double clearance = std::max (spacing_->value () / 2.0, params.kerf);
         Box area = box;
         i64 partsEnd = box.min_x;
         for (const Polygon &p : shapes[s]) {
            partsEnd = std::max (partsEnd, Geometry::boundingBox (p.outer).max_x);
         }
         area.max_x = std::min (box.max_x, s < remnants.size () && remnants[s] >= 0.0 ? toInternal (remnants[s])
                                                                                   : partsEnd + toInternal (clearance));
         // The zones kept free are obstacles too: a clamp is not cut through.
         std::vector<Polygon> obstacles = shapes[s];
         for (const Ring &h : layout_.bin ().boundary.holes) {
            Polygon z;
            z.outer = h;
            Geometry::normalize (z);
            obstacles.push_back (std::move (z));
         }
         for (const auto &[a, b] : CutPlanner::skeletonCuts (obstacles, area, skeletonStep_, clearance)) {
            CutPlanner::appendLine (plans.back (), a, b, params, home, -2);
         }
      }
      if (s < remnants.size () && remnants[s] >= 0.0 && !shapes[s].empty ()) {
         // Edge to edge, so the remnant comes off in one piece.
         CutPlanner::appendLine (plans.back (), CutPoint {remnants[s], box.min_y / kScale}, CutPoint {remnants[s], box.max_y / kScale}, params, home);
      }
      // Bend lines and part numbers, engraved in one pass before anything is cut.
      std::vector<std::vector<CutPoint>> strokes;
      if (markBends_) {
         strokes = bendStrokes (static_cast<int> (s));
      }
      if (mark_ && !shapes[s].empty ()) {
         std::vector<std::vector<CutPoint>> numbers = markStrokes (static_cast<int> (s));
         strokes.insert (strokes.end (), std::make_move_iterator (numbers.begin ()), std::make_move_iterator (numbers.end ()));
      }
      if (!strokes.empty () && !shapes[s].empty ()) {
         CutPlanner::prependMarks (plans.back (), std::move (strokes), params, home);
      }
   }
   if (itemsOfOut) {
      *itemsOfOut = std::move (itemsOf);
   }
   return plans;
}

void MainWindow::updateCutPanel ()
{
   if (machineButton_) {
      machineButton_->setText (machine_.name);
      machineButton_->setToolTip (T ("%1\nSpeeds, piercing, lead-in and cost of the cutting machine").arg (machine_.name));
   }
   const CutParams params = effectiveCutParams ();
   // Recompute only if the layout or the machine changed.
   QByteArray key, layoutKey;
   {
      QDataStream out (&key, QIODevice::WriteOnly);
      out << layout_.sheetCount ();
      const Box box = layout_.sheetBox ();
      out << static_cast<qint64> (box.max_x - box.min_x) << static_cast<qint64> (box.max_y - box.min_y);
      for (const Ring &h : layout_.bin ().boundary.holes) { // the zones kept free (the skeleton goes round them)
         for (const Point &q : h) {
            out << static_cast<qint64> (q.x) << static_cast<qint64> (q.y);
         }
      }
      for (const SolutionItem &it : layout_.items ()) {
         out << it.partIndex << it.rotationDeg << it.binIndex << static_cast<qint64> (it.tx) << static_cast<qint64> (it.ty);
      }
      out << static_cast<qint64> (layout_.parts ().size ());
      for (const Part &p : layout_.parts ()) {
         out << static_cast<qint64> (p.marks.size ());
      }
      layoutKey = key;
      out << params.feed << params.rapid << params.pierceSeconds << params.leadIn << params.costPerHour << params.kerf << params.tabs
          << params.tabWidth << params.tabMinSize << static_cast<int> (machine_.kind) << remnant_ << spacing_->value () << mark_ << markBends_ << skeleton_ << skeletonStep_
          << params.markFeed << params.markPower << static_cast<int> (params.order) << params.commonLine << params.sheetChange
          << params.markHolesBelow << params.overcut << params.entryOnEdges << params.leadArc << params.leadOut
          << params.cornerLoop << params.cornerLoopAngle << params.headShield << params.slatPitch << params.slatsAlongX << params.shieldClearance << params.shieldRange << params.shieldJoints
          << params.shieldRisk << params.shieldMinSize
          << machine_.name << machine_.post; // both are named in the summary
   }
   const std::vector<double> remnants = remnant_ ? remnantCuts () : std::vector<double> ();
   view_->setRemnants (remnants);
   if (key == cutSignature_) {
      return;
   }
   // Only the machine changed during a simulation: carry on from the same point of the job.
   const bool keepSimulation = simBar_ && simBar_->isVisible () && layoutKey == cutLayoutKey_;
   const double progress = keepSimulation && view_->cutSeconds () > 0.0 ? simNow_ / view_->cutSeconds () : 0.0;
   cutSignature_ = key;
   cutLayoutKey_ = layoutKey;
   if (!keepSimulation) {
      stopSimulation ();
   }

   std::vector<std::vector<int>> itemsOf;
   cutPlans_ = planFor (params, &itemsOf);
   double seconds = 0.0, cut = 0.0, travel = 0.0;
   int pierces = 0;
   int loaded = 0; // sheets with something to cut
   for (const CutSheetPlan &plan : cutPlans_) {
      seconds += plan.seconds;
      cut += plan.cutLength;
      travel += plan.rapidLength;
      pierces += plan.pierces;
      loaded += plan.pierces > 0;
   }
   const double changes = loaded * params.sheetChange;
   seconds += changes;
   jobSeconds_ = seconds;
   cutItems_ = itemsOf;
   view_->setCutPlan (cutPlans_, itemsOf);
   if (keepSimulation) {
      simNow_ = progress * view_->cutSeconds ();
      view_->setSimulationTime (simNow_);
      updateSimulationBar ();
   }

   const bool any = pierces > 0;
   simulateButton_->setEnabled (any);
   if (gcodeAction_) {
      gcodeAction_->setEnabled (any);
      simAction_->setEnabled (any);
   }
   if (!any) {
      statCutTime_->setText (QStringLiteral ("—"));
      statCutCost_->setText (QStringLiteral ("—"));
      statPierces_->setText (QStringLiteral ("—"));
      cutSummary_->setText (T ("When there are parts on the sheet you will see here the time and cost of cutting "
                               "them.<br>Machine: %1")
                                  .arg (machine_.name.toHtmlEscaped ()));
      timeChart_->setPlans ({});
      timeChart_->hide ();
      jobSeconds_ = 0.0;
      updateFinishTime ();
      updateReportBadge ();
      return;
   }
   timeChart_->setPlans (cutPlans_);
   timeChart_->show ();
   updateFinishTime ();
   statCutTime_->setText (seconds >= 3600 ? duration (seconds) : T ("%1 min").arg (std::max (1L, std::lround (seconds / 60.0))));
   statCutTime_->setToolTip (duration (seconds));
   // The tile is narrow: whole euros from 10 € on; the exact figure is in the tooltip.
   const double cost = seconds / 3600.0 * params.costPerHour;
   statCutCost_->setText (number (cost, cost < 10.0 ? 2 : 0) + T (" €"));
   statCutCost_->setToolTip (number (cost, 2) + T (" €"));
   statPierces_->setText (QString::number (pierces));
   QStringList lines;
   lines << T ("Cut %1 m  ·  travel %2 m").arg (number (cut / 1000.0, 1)).arg (number (travel / 1000.0, 1));
   if (changes > 0.0) {
      lines << T ("Includes %1 sheet %2 (%3)").arg (loaded).arg (loaded == 1 ? T ("change") : T ("changes")).arg (duration (changes));
   }
   // The time of each sheet is in the chart below (with the detail on hover).
   lines << T ("Machine: %1").arg (machine_.name.toHtmlEscaped ());
   lines << T ("Program: %1 (.%2)").arg (QString::fromStdString (currentPost ().name).toHtmlEscaped (), QString::fromStdString (currentPost ().extension));
   if (params.kerf > spacing_->value () + 1e-9) {
      lines << T ("<span style='color:%1'>The kerf (%2 mm) is wider than the gap between parts (%3 mm): "
                  "cuts of neighbouring parts will touch.</span>")
                     .arg (Theme::colors ().warning.name ())
                     .arg (number (params.kerf, 2), number (spacing_->value (), 1));
   }
   int joints = 0;
   for (const auto &plan : cutPlans_) {
      for (const auto &c : plan.contours) {
         joints += c.tabs;
      }
   }
   if (joints > 0) {
      lines << T ("%1 micro-joints").arg (joints);
   }
   if (commonLine_) {
      double shared = 0.0;
      for (const auto &plan : cutPlans_) {
         shared += plan.sharedLength;
      }
      lines << (shared > 0.0 ? T ("Common line: %1 m are cut only once").arg (number (shared / 1000.0, 1))
                             : T ("<span style='color:%1'>Common line: no shared edge (the gap must equal the kerf)</span>")
                                     .arg (Theme::colors ().warning.name ()));
   }
   int drilled = 0;
   for (const auto &plan : cutPlans_) {
      drilled += plan.markedHoles;
   }
   if (mark_) {
      int strokes = 0;
      double length = 0.0;
      for (const auto &plan : cutPlans_) {
         strokes += static_cast<int> (plan.marks.size ());
         length += plan.markLength;
      }
      strokes -= 2 * drilled; // the crosses of the holes to drill are counted below
      lines << T ("Number engraving: %1 strokes, %2 m").arg (strokes).arg (number (length / 1000.0, 1));
   }
   if (drilled > 0) {
      lines << T ("Holes to drill: %1, marked with a cross (smaller than %2 mm)").arg (drilled).arg (number (params.markHolesBelow, 1));
   }
   if (params.cornerLoop > 0.0) {
      int loops = 0, skipped = 0;
      for (const CutSheetPlan &plan : cutPlans_) {
         loops += plan.cornerLoops;
         skipped += plan.cornerLoopsSkipped;
      }
      lines << T ("Corner loops: %1 sharp corners (under %2°) cut with a loop of %3 mm").arg (loops).arg (number (params.cornerLoopAngle, 0)).arg (number (params.cornerLoop, 1))
                  + (skipped > 0 ? T (" · %1 without one, too near another part").arg (skipped) : QString ());
   }
   if (headShield_) {
      int hazards = 0, held = 0, deferred = 0, detours = 0, blocked = 0;
      double detour = 0.0;
      for (const CutSheetPlan &plan : cutPlans_) {
         hazards += static_cast<int> (plan.hazards.size ());
         held += plan.shieldHeld;
         deferred += plan.shieldDeferred;
         detours += plan.shieldDetours;
         blocked += plan.shieldBlocked;
         detour += plan.shieldDetour;
      }
      if (hazards + held == 0) {
         lines << T ("Head shield: no piece should tip (slats %1 mm apart)").arg (number (params.slatPitch, 0));
      } else {
         QStringList what;
         if (held > 0) {
            what << T ("%1 held with micro-joints").arg (held);
         }
         if (deferred > 0) {
            what << T ("%1 cut after their neighbours").arg (deferred);
         }
         if (detours > 0) {
            what << T ("%1 travel moves round them (+%2 m)").arg (detours).arg (number (detour / 1000.0, 2));
         }
         lines << T ("Head shield: %1 pieces may tip").arg (hazards + held) + (what.isEmpty () ? QString () : QStringLiteral (" · ") + what.join (QStringLiteral (" · ")));
         if (blocked > 0) {
            lines << T ("<span style='color:%1'>Head shield: %2 moves have no way round and pass over a piece that may be up</span>")
                        .arg (Theme::colors ().warning.name ())
                        .arg (blocked);
         }
      }
   }
   if (skeleton_) {
      int pieces = 0;
      double length = 0.0;
      for (const CutSheetPlan &plan : cutPlans_) {
         for (const CutContour &c : plan.contours) {
            pieces += c.item == -2;
            length += c.item == -2 ? c.length : 0.0;
         }
      }
      lines << T ("Skeleton cut up: %1 cuts, %2 m, in pieces of %3 mm").arg (pieces).arg (number (length / 1000.0, 1)).arg (number (skeletonStep_, 0));
   }
   if (remnant_) {
      int count = 0;
      for (double x : remnants) {
         count += x >= 0.0;
      }
      lines << (count > 0 ? T ("Remnant line at %1 %2").arg (count).arg (count == 1 ? T ("sheet") : T ("sheets"))
                          : T ("No usable remnant (less than %1 mm free)").arg (QLocale ().toString (kMinRemnant, 'f', 0)));
   }
   cutSummary_->setText (lines.join (QStringLiteral ("<br>")));
   updateReportBadge ();
}

std::vector<double> MainWindow::remnantCuts () const
{
   const int sheets = layout_.sheetCount ();
   std::vector<double> right (static_cast<size_t> (sheets), -1.0);
   for (const SolutionItem &it : layout_.items ()) {
      if (it.binIndex < 0 || it.binIndex >= sheets) {
         continue;
      }
      const Box b = layout_.bounds (it.partIndex, it.rotationDeg);
      double &r = right[static_cast<size_t> (it.binIndex)];
      r = std::max (r, (b.max_x + it.tx) / kScale);
   }
   const Box box = layout_.sheetBox ();
   const double edge = box.max_x / kScale;
   // As far from the parts as two neighbouring parts are, and never closer than the kerf.
   const double gap = std::max (spacing_->value (), machine_.params.kerf);
   std::vector<double> out (static_cast<size_t> (sheets), -1.0);
   for (size_t s = 0; s < right.size (); ++s) {
      if (right[s] >= 0.0 && edge - (right[s] + gap) >= kMinRemnant) {
         out[s] = right[s] + gap;
      }
   }
   return out;
}

std::vector<std::vector<CutPoint>> MainWindow::bendStrokes (int sheet) const
{
   std::vector<std::vector<CutPoint>> strokes;
   for (const SolutionItem &it : layout_.items ()) {
      if (it.binIndex != sheet) {
         continue;
      }
      for (const Ring &m : layout_.marks (it.partIndex, it.rotationDeg)) {
         std::vector<CutPoint> stroke;
         for (const Point &p : m) {
            stroke.push_back (CutPoint {static_cast<double> (p.x + it.tx) / kScale, static_cast<double> (p.y + it.ty) / kScale});
         }
         if (stroke.size () >= 2) {
            strokes.push_back (std::move (stroke));
         }
      }
   }
   return strokes;
}

std::vector<std::vector<CutPoint>> MainWindow::markStrokes (int sheet) const
{
   std::vector<std::vector<CutPoint>> strokes;
   const std::vector<int> numbers = Labels::partNumbers (layout_);
   std::map<std::pair<int, long>, LabelSpot> spots;
   QFont font (QStringLiteral ("Arial"));
   font.setPixelSize (100);
   for (const SolutionItem &it : layout_.items ()) {
      if (it.binIndex != sheet) {
         continue;
      }
      const auto key = std::make_pair (it.partIndex, std::lround (it.rotationDeg * 1000.0));
      auto found = spots.find (key);
      if (found == spots.end ()) {
         found = spots.emplace (key, PartLabel::spot (layout_.shape (it.partIndex, it.rotationDeg))).first;
      }
      const QString text = QString::number (numbers[static_cast<size_t> (it.partIndex)]);
      // Between 2.5 and 8 mm high; parts too small for that are not marked.
      const double height = std::min (8.0, PartLabel::fitHeight (found->second, text, 2.5));
      if (height <= 0.0) {
         continue;
      }
      QPainterPath glyphs;
      glyphs.addText (0, 0, font, text);
      const QRectF bounds = glyphs.boundingRect ();
      const double k = height / std::max (1e-9, bounds.height ());
      const QPointF center = found->second.center + QPointF (it.tx / kScale, it.ty / kScale);
      QTransform t;
      t.translate (center.x (), center.y ());
      t.scale (k, k);
      t.translate (-bounds.center ().x (), -bounds.center ().y ());
      for (const QPolygonF &poly : glyphs.toSubpathPolygons (t)) {
         std::vector<CutPoint> stroke;
         for (const QPointF &p : poly) {
            if (stroke.empty () || std::hypot (stroke.back ().x - p.x (), stroke.back ().y - p.y ()) > 0.02) {
               stroke.push_back (CutPoint {p.x (), p.y ()});
            }
         }
         if (stroke.size () >= 2) {
            if (std::hypot (stroke.front ().x - stroke.back ().x, stroke.front ().y - stroke.back ().y) > 1e-9) {
               stroke.push_back (stroke.front ()); // outlines are closed
            }
            strokes.push_back (std::move (stroke));
         }
      }
   }
   return strokes;
}

void MainWindow::updateFinishTime ()
{
   if (!finishLabel_) {
      return;
   }
   if (jobSeconds_ <= 0.0) {
      finishLabel_->setText (QStringLiteral ("—"));
      return;
   }
   const QDateTime now = QDateTime::currentDateTime ();
   const QDateTime end = now.addSecs (static_cast<qint64> (std::lround (jobSeconds_)));
   const QLocale loc;
   const QString time = loc.toString (end.time (), QStringLiteral ("HH:mm"));
   const qint64 days = now.date ().daysTo (end.date ());
   // The figure stays short ("00:12 +1"); the day in words goes in the tooltip.
   QString when = time, said = T ("Starting now, it would finish at <b>%1</b>").arg (time);
   if (days == 1) {
      when = time + QStringLiteral (" +1");
      said = T ("tomorrow at %1").arg (time);
   } else if (days > 1) {
      when = time + QStringLiteral (" +%1").arg (days);
      said = T ("on %1 at %2").arg (loc.toString (end.date (), QStringLiteral ("d MMM")), time);
   }
   finishLabel_->setText (when);
   finishLabel_->setToolTip (said);
}

std::vector<MachineResult> MainWindow::compareMachines () const
{
   std::vector<MachineProfile> machines = MachineDialog::shopMachines (); // the workshop's first
   for (const MachineProfile &p : MachineDialog::presets ()) {
      machines.push_back (p);
   }
   const bool listed = std::any_of (machines.begin (), machines.end (), [this] (const MachineProfile &m) { return m.name == machine_.name; });
   if (!listed) {
      machines.insert (machines.begin (), machine_);
   }
   const CutParams job = effectiveCutParams ();
   std::vector<MachineResult> out;
   for (const MachineProfile &m : machines) {
      MachineResult r;
      r.machine = m;
      r.current = m.name == machine_.name;
      if (r.current) {
         r.machine = machine_; // with the user's own values
      } else {
         // A machine of the workshop that follows a cutting table: its values for this material.
         const QuoteSettings quote = Quoting::loadSettings ();
         CutTables::applyTo (r.machine, quote.material.name, quote.material.thickness);
      }
      CutParams p = r.machine.params;
      // Same job: the user's micro-joints, engraving, order and common lines.
      p.tabs = job.tabs;
      p.tabWidth = job.tabWidth;
      p.tabMinSize = job.tabMinSize;
      p.markFeed = r.current ? p.markFeed : job.markFeed;
      p.markPower = r.current ? p.markPower : job.markPower;
      p.order = job.order;
      p.commonLine = job.commonLine;
      p.markHolesBelow = r.current ? p.markHolesBelow : job.markHolesBelow;
      p.overcut = r.current ? p.overcut : job.overcut;
      p.entryOnEdges = r.current ? p.entryOnEdges : job.entryOnEdges;
      p.leadArc = r.current ? p.leadArc : job.leadArc;
      p.leadOut = r.current ? p.leadOut : job.leadOut;
      p.cornerLoop = r.current ? p.cornerLoop : job.cornerLoop;
      p.cornerLoopAngle = r.current ? p.cornerLoopAngle : job.cornerLoopAngle;
      // The table and the shield are the job's: the same pieces tip whatever the machine.
      p.headShield = job.headShield;
      p.slatPitch = job.slatPitch;
      p.slatsAlongX = job.slatsAlongX;
      p.shieldClearance = job.shieldClearance;
      p.shieldRange = job.shieldRange;
      p.shieldJoints = job.shieldJoints;
      p.shieldRisk = job.shieldRisk;
      p.shieldMinSize = job.shieldMinSize;
      p.leadIn = std::max (0.0, std::min (p.leadIn, spacing_->value ()));
      r.machine.params = p;
      // Changing sheets takes the same whatever the machine: the job's own value for all.
      p.sheetChange = job.sheetChange;
      r.machine.params.sheetChange = p.sheetChange;
      int loaded = 0;
      for (const CutSheetPlan &plan : planFor (p)) {
         r.seconds += plan.seconds;
         r.cutLength += plan.cutLength;
         r.pierces += plan.pierces;
         loaded += plan.pierces > 0;
      }
      r.seconds += loaded * p.sheetChange;
      r.cost = r.seconds / 3600.0 * p.costPerHour;
      out.push_back (std::move (r));
   }
   return out;
}

void MainWindow::setHeadShield (bool on)
{
   headShield_ = on;
   if (shieldAction_) {
      shieldAction_->setChecked (on);
   }
   updateCutPanel ();
   updateWindowTitle ();
}

void MainWindow::showShieldSettings ()
{
   ShieldDialog dialog (machine_.params, headShield_, parts_, this);
   if (dialog.exec () != QDialog::Accepted) {
      return;
   }
   MachineProfile m = machine_;
   m.params = dialog.params (m.params);
   setMachine (m); // the slats belong to the machine
   setHeadShield (dialog.isOn ());
}

void MainWindow::setCommonLine (bool on)
{
   commonLine_ = on;
   if (commonAction_) {
      commonAction_->setChecked (on);
   }
   updateCutPanel ();
   updateWindowTitle ();
}

void MainWindow::setCutOrder (int order)
{
   cutOrder_->setCurrentIndex (std::clamp (order, 0, 2));
}

int MainWindow::cutOrder () const
{
   return cutOrder_ ? cutOrder_->currentIndex () : 0;
}

void MainWindow::setMarkNumbers (bool on)
{
   mark_ = on;
   if (markAction_) {
      markAction_->setChecked (on);
   }
   updateCutPanel ();
   updateWindowTitle ();
}

void MainWindow::setSkeletonCut (bool on, double step)
{
   if (step > 0.0) {
      skeletonStep_ = std::clamp (step, 50.0, 5000.0);
      QSettings ().setValue (QStringLiteral ("corte/esqueletoPaso"), skeletonStep_);
   }
   skeleton_ = on;
   if (skeletonAction_ && skeletonAction_->isChecked () != on) {
      const QSignalBlocker block (skeletonAction_);
      skeletonAction_->setChecked (on);
   }
   if (skeletonChip_) {
      const QSignalBlocker block (skeletonChip_);
      skeletonChip_->setChecked (on);
      skeletonChip_->setText (on ? T ("Skeleton %1").arg (number (skeletonStep_, 0)) : T ("Skeleton"));
   }
   updateCutPanel ();
   updateWindowTitle ();
}

void MainWindow::setRemnantCut (bool on)
{
   remnant_ = on;
   if (remnantAction_) {
      remnantAction_->setChecked (on);
   }
   updateCutPanel ();
   updateWindowTitle ();
}

void MainWindow::showMaterial ()
{
   if (!material_) {
      return;
   }
   const QuoteSettings quote = Quoting::loadSettings ();
   const QSignalBlocker a (material_), b (thickness_);
   material_->setCurrentText (quote.material.name);
   thickness_->setValue (quote.material.thickness);
}

void MainWindow::onMaterialChanged ()
{
   QuoteSettings quote = Quoting::loadSettings ();
   const QString name = material_->currentText ().trimmed ();
   const double thickness = thickness_->value ();
   if (name.isEmpty () || (name == quote.material.name && std::fabs (thickness - quote.material.thickness) < 1e-9)) {
      applyCutTable ();
      return;
   }
   if (name != quote.material.name) {
      // One of the usual ones: its density and price too.
      for (const Material &m : Quoting::materials ()) {
         if (I18n::text (m.name.toUtf8 ().constData ()) == name) {
            quote.material.density = m.density;
            quote.material.pricePerKg = m.pricePerKg;
         }
      }
      quote.material.name = name;
   }
   quote.material.thickness = thickness;
   Quoting::saveSettings (quote);
   applyCutTable ();
   updatePartFlags (); // the thickness is part of the check
   updateWindowTitle ();
}

void MainWindow::applyCutTable ()
{
   const QuoteSettings quote = Quoting::loadSettings ();
   MachineProfile m = machine_;
   QString status;
   const bool applied = CutTables::applyTo (m, quote.material.name, quote.material.thickness, &status);
   if (cutTableInfo_) {
      if (machine_.cutTable.isEmpty ()) {
         cutTableInfo_->setText (QStringLiteral ("<span style='color:gray'>%1</span> <a href='#'>%2</a>")
                                       .arg (T ("Cutting table: none.").toHtmlEscaped (), T ("Choose one…").toHtmlEscaped ()));
         cutTableInfo_->setToolTip (T ("With a cutting table, the machine's speed, pierce, kerf, lead-in, power and gas follow the material and thickness"));
      } else {
         // One short line (the card is tight on a laptop); all of it in the tooltip.
         QString brief;
         if (applied) {
            const nestalis::CutParams &p = m.params;
            QStringList bits {T ("%1 mm/min").arg (QLocale ().toString (std::round (p.feed), 'f', 0))};
            if (!p.gas.empty ()) {
               const QString gas = p.gas == "Air" ? T ("Air") : QString::fromStdString (p.gas);
               bits << (p.gasPressure > 0 ? T ("%1 at %2 bar").arg (gas, QLocale ().toString (p.gasPressure, 'g', 3)) : gas);
            }
            if (p.power < 100) {
               bits << T ("power %1 %").arg (p.power);
            }
            brief = bits.join (QStringLiteral (", "));
         } else {
            brief = T ("nothing for this material and thickness");
         }
         cutTableInfo_->setText (QStringLiteral ("<a href='#'>%1</a>: <span style='color:%3'>%2</span>")
                                       .arg (T ("Cutting table").toHtmlEscaped (), brief.toHtmlEscaped (),
                                             applied ? QStringLiteral ("gray") : QStringLiteral ("#d9822b")));
         cutTableInfo_->setToolTip (status);
      }
   }
   // The table's values, or the machine's own ones back (never another material's).
   const nestalis::CutParams &a = m.params, &b = machine_.params;
   if (a.feed == b.feed && a.pierceSeconds == b.pierceSeconds && a.kerf == b.kerf && a.leadIn == b.leadIn && a.power == b.power && a.gas == b.gas
       && a.gasPressure == b.gasPressure && a.markHolesBelow == b.markHolesBelow && m.hasOwn == machine_.hasOwn) {
      return;
   }
   machine_ = m;
   MachineDialog::save (machine_);
   updateCutPanel ();
   updatePartFlags (); // the kerf is part of the check
}

void MainWindow::showCutTables ()
{
   const QuoteSettings quote = Quoting::loadSettings ();
   CutTableDialog dialog (machine_.cutTable, quote.material.name, quote.material.thickness, this);
   dialog.exec ();
   if (dialog.choseTable ()) {
      MachineProfile m = machine_;
      m.cutTable = dialog.chosen ();
      setMachine (m);
      statusBar ()->showMessage (m.cutTable.isEmpty () ? T ("The machine keeps its own settings, whatever the material")
                                                       : T ("The machine follows the cutting table %1").arg (CutTables::find (m.cutTable) ? CutTables::name (*CutTables::find (m.cutTable)) : m.cutTable),
                                 6000);
   } else {
      applyCutTable (); // a table of one's own may have changed
   }
}

void MainWindow::setMachine (const MachineProfile &machine)
{
   machine_ = machine;
   view_->setMachineKind (static_cast<int> (machine_.kind));
   MachineDialog::save (machine_);
   updateCutPanel ();
   updateWindowTitle ();
   updatePartFlags (); // the kerf is part of the check
   applyCutTable ();
}

void MainWindow::onMachineSettings ()
{
   MachineDialog dialog (machine_, this);
   if (dialog.exec () == QDialog::Accepted) {
      setMachine (dialog.profile ());
      if (simPanel_->isVisible ()) {
         fillSimulationSettings ();
      }
      statusBar ()->showMessage (T ("Machine: %1").arg (machine_.name), 5000);
   }
}

void MainWindow::setCutPathVisible (bool on)
{
   view_->setCutPathVisible (on);
   const QSignalBlocker block (routeChip_);
   routeChip_->setChecked (on);
   if (routeAction_) {
      routeAction_->setChecked (on);
   }
}

void MainWindow::startSimulation ()
{
   updateCutPanel ();
   if (cutPlans_.empty () || view_->cutSeconds () <= 0.0) {
      return;
   }
   // The speed chosen last time; at first, about half a minute for the whole job.
   {
      const QString mode = QSettings ().value (QStringLiteral ("simulacion/velocidad"), QStringLiteral ("auto")).toString ();
      bool number = false;
      const double fixed = mode.toDouble (&number);
      if (number && fixed > 0.0) {
         setSimulationSpeed (fixed);
      } else if (mode == QLatin1String ("chapa")) {
         const auto &starts = view_->cutSheetStarts ();
         double longest = 0.0;
         for (size_t i = 0; i < starts.size (); ++i) {
            longest = std::max (longest, (i + 1 < starts.size () ? starts[i + 1] : view_->cutSeconds ()) - starts[i]);
         }
         setSimulationSpeed (longest / 30.0);
      } else {
         setSimulationSpeed (view_->cutSeconds () / 30.0);
      }
   }
   simNow_ = 0.0;
   simBar_->show ();
   view_->setMachineVisible (simMachine_->isChecked ());
   view_->setSimulationCamera (static_cast<NestView::Camera> (simCamera_->currentIndex ()));
   for (QShortcut *key : simKeys_) {
      key->setEnabled (true);
   }
   view_->setSimulationTime (0.0);
   simPlaying_ = true;
   simFrame_.start ();
   simTimer_->start ();
   simulateButton_->setText (T ("Stop"));
   simAction_->setIconText (T ("Stop"));
   simAction_->setText (T ("Stop the &simulation"));
   Ribbon::setIcon (simAction_, QStringLiteral ("stop"));
   Theme::setIcon (simulateButton_, QStringLiteral ("stop"));
   updateSimulationBar ();
}

void MainWindow::stopSimulation ()
{
   if (!simBar_ || !simBar_->isVisible ()) {
      return;
   }
   simTimer_->stop ();
   simPlaying_ = false;
   simBar_->hide ();
   simPanel_->hide ();
   {
      const QSignalBlocker block (simSettingsButton_);
      simSettingsButton_->setChecked (false);
   }
   for (QShortcut *key : simKeys_) {
      key->setEnabled (false);
   }
   view_->setSimulationTime (-1.0);
   view_->fitAll ();
   simulateButton_->setText (T ("Simulate"));
   simAction_->setIconText (T ("Simulate"));
   simAction_->setText (T ("&Simulate the cut"));
   Ribbon::setIcon (simAction_, QStringLiteral ("play"));
   Theme::setIcon (simulateButton_, QStringLiteral ("play"));
}

void MainWindow::seekSimulation (double seconds)
{
   if (!simBar_->isVisible ()) {
      startSimulation ();
   }
   simPlaying_ = false;
   simNow_ = std::clamp (seconds, 0.0, view_->cutSeconds ());
   view_->setSimulationTime (simNow_);
   updateSimulationBar ();
}

void MainWindow::onSimulationTick ()
{
   const double dt = simFrame_.restart () / 1000.0;
   if (simPlaying_) {
      simNow_ += dt * simulationSpeed ();
      const double total = view_->cutSeconds ();
      if (simNow_ >= total) {
         simNow_ = total;
         simPlaying_ = false;
      }
      view_->setSimulationTime (simNow_);
      updateSimulationBar ();
   }
   view_->animateEffects (dt * std::min (1.0, simulationSpeed ()), simPlaying_); // slow motion slows the sparks too // sparks keep flying a moment after a pause
}

namespace
{
const double kSlowest = 0.1, kFastest = 3000.0;
}

double MainWindow::simulationSpeed () const
{
   if (simSpeedExact_ > 0.0) {
      return simSpeedExact_; // set from a menu or a key: exactly that
   }
   const double lo = std::log10 (kSlowest), hi = std::log10 (kFastest);
   const double speed = std::pow (10.0, lo + simSpeed_->value () / 1000.0 * (hi - lo));
   // Near ×1 on the slider is real time: easy to hit.
   return std::abs (std::log10 (speed)) < 0.03 ? 1.0 : speed;
}

void MainWindow::setSimulationSpeed (double times)
{
   times = std::clamp (times, kSlowest, kFastest);
   const double lo = std::log10 (kSlowest), hi = std::log10 (kFastest);
   settingSpeed_ = true;
   simSpeed_->setValue (static_cast<int> (std::lround (1000.0 * (std::log10 (times) - lo) / (hi - lo))));
   settingSpeed_ = false;
   simSpeedExact_ = times;
   updateSimulationBar ();
}

void MainWindow::rememberSpeed (const QString &value)
{
   QSettings ().setValue (QStringLiteral ("simulacion/velocidad"), value);
}

void MainWindow::showSimulationSettings (bool on)
{
   if (on && !simBar_->isVisible ()) {
      startSimulation ();
   }
   {
      const QSignalBlocker block (simSettingsButton_);
      simSettingsButton_->setChecked (on);
   }
   if (on) {
      fillSimulationSettings ();
      placeSimulationPanel ();
      simPanel_->show ();
      simPanel_->raise ();
   } else {
      simPanel_->hide ();
   }
}

void MainWindow::fillSimulationSettings ()
{
   const CutParams &p = machine_.params;
   const std::pair<QDoubleSpinBox *, double> values[] = {
      {simFeed_, p.feed}, {simRapid_, p.rapid}, {simPierce_, p.pierceSeconds}, {simLeadIn_, p.leadIn}};
   for (const auto &v : values) {
      const QSignalBlocker block (v.first);
      v.first->setValue (v.second);
   }
   simMachineName_->setText (T ("Machine: %1").arg (machine_.name));
}

void MainWindow::onSimulationSettingEdited ()
{
   MachineProfile m = machine_;
   m.params.feed = simFeed_->value ();
   m.params.rapid = simRapid_->value ();
   m.params.pierceSeconds = simPierce_->value ();
   m.params.leadIn = simLeadIn_->value ();
   m.name = MachineDialog::nameFor (m);
   setMachine (m); // the plan is redone; the simulation goes on from the same point of the job
   simMachineName_->setText (T ("Machine: %1").arg (machine_.name));
}

void MainWindow::setMachineVisible (bool on)
{
   {
      const QSignalBlocker block (simMachine_);
      simMachine_->setChecked (on);
   }
   view_->setMachineVisible (on);
}

void MainWindow::setSimulationCamera (int camera)
{
   camera = std::clamp (camera, 0, 2);
   {
      const QSignalBlocker block (simCamera_);
      simCamera_->setCurrentIndex (camera);
   }
   view_->setSimulationCamera (static_cast<NestView::Camera> (camera));
   if (camera == 0) {
      view_->fitAll ();
   }
}

void MainWindow::placeSimulationPanel ()
{
   simPanel_->adjustSize ();
   const int right = view_->width () - (view_->verticalScrollBar ()->isVisible () ? view_->verticalScrollBar ()->width () : 0);
   simPanel_->move (std::max (8, right - simPanel_->width () - 12), 12);
}

void MainWindow::showReport (bool on)
{
   if (reportChevron_) {
      reportChevron_->setPixmap (Theme::icon (QLatin1String (on ? "chevron" : "chevron-right")).pixmap (14, 14));
   }
   if (reportButton_->isChecked () != on) {
      const QSignalBlocker block (reportButton_);
      reportButton_->setChecked (on);
   }
   if (reportAction_ && reportAction_->isChecked () != on) {
      const QSignalBlocker block (reportAction_);
      reportAction_->setChecked (on);
   }
   reportPanel_->setVisible (on);
   if (on) {
      placeReportPanel ();
      reportPanel_->raise ();
   }
}

void MainWindow::placeReportPanel ()
{
   if (!reportPanel_ || !reportPanel_->isVisible ()) {
      return;
   }
   // Bottom right of the view, over the sheets, as tall as its words (at most most of the view).
   const int margin = 12;
   const int width = std::min (440, view_->width () - 2 * margin);
   reportBody_->setFixedWidth (std::max (100, width - 34));
   reportBody_->adjustSize ();
   const int height = std::clamp (reportBody_->sizeHint ().height () + 56, 120, std::max (120, view_->height () * 4 / 5));
   reportPanel_->setGeometry (view_->width () - width - margin, view_->height () - height - margin, width, height);
}

void MainWindow::updateReportBadge ()
{
   if (!reportButton_) {
      return;
   }
   // Something to look at (parts that do not fit, overlaps, a stale nesting): the button says so.
   const Theme::Palette &c = Theme::colors ();
   bool attention = false;
   for (QLabel *l : {summary_, cutSummary_}) {
      attention = attention || l->text ().contains (c.warning.name ()) || l->text ().contains (c.danger.name ());
   }
   reportSubtitle_->setText (attention ? T ("Something needs a look") : T ("Remnant, metres, programs and time per sheet"));
   if (reportButton_->property ("attention").toBool () != attention) {
      for (QWidget *w : std::initializer_list<QWidget *> {reportButton_, reportSubtitle_}) {
         w->setProperty ("attention", attention);
         w->style ()->unpolish (w);
         w->style ()->polish (w);
      }
   }
   placeReportPanel ();
}

bool MainWindow::eventFilter (QObject *watched, QEvent *event)
{
   if (watched == view_ && event->type () == QEvent::Resize && simPanel_ && simPanel_->isVisible ()) {
      placeSimulationPanel ();
   }
   if (watched == view_ && event->type () == QEvent::Resize) {
      placeReportPanel ();
      placeWelcome ();
   }
   if (event->type () == QEvent::MouseButtonRelease && watched->property ("kpiBox").toBool ()) {
      showReport (!reportPanel_->isVisible ());
      return true;
   }
   return QMainWindow::eventFilter (watched, event);
}

void MainWindow::updateSimulationBar ()
{
   const double total = view_->cutSeconds ();
   Theme::setIcon (simPlay_, QLatin1String (simPlaying_ ? "pause" : "play"));
   if (!simSlider_->isSliderDown ()) {
      const QSignalBlocker block (simSlider_);
      simSlider_->setValue (total > 0.0 ? static_cast<int> (std::lround (10000.0 * simNow_ / total)) : 0);
   }
   const auto &starts = view_->cutSheetStarts ();
   int sheet = 0;
   while (sheet + 1 < static_cast<int> (starts.size ()) && simNow_ >= starts[static_cast<size_t> (sheet + 1)]) {
      ++sheet;
   }
   const double speed = simulationSpeed ();
   // How long the rest takes to watch at this speed.
   const double left = std::max (0.0, total - simNow_) / speed;
   simClock_->setText (T ("%1 / %2").arg (clock (simNow_)).arg (clock (total)));
   simSheetLabel_->setToolTip (T ("Simulation time left at this speed"));
   simSheetLabel_->setText (T ("Sheet %1 of %2   ·   %3 left")
                                  .arg (sheet + 1)
                                  .arg (starts.size ())
                                  .arg (left >= 3600 ? duration (left) : clock (left)));
   const QLocale loc;
   QString text;
   if (std::abs (speed - 1.0) < 1e-9) {
      text = T ("Real time");
   } else if (speed < 1.0) {
      text = T ("×%1 slow").arg (loc.toString (speed, 'f', speed < 0.2 ? 2 : 2).remove (QRegularExpression (QStringLiteral ("[,.]?0+$"))));
   } else {
      text = T ("×%1").arg (speed < 10.0 ? loc.toString (speed, 'f', 1) : QString::number (std::lround (speed)));
   }
   simSpeedLabel_->setText (text + T (" ▾"));
   simSpeedLabel_->setProperty ("realTime", std::abs (speed - 1.0) < 1e-9);
   simSpeedLabel_->style ()->unpolish (simSpeedLabel_);
   simSpeedLabel_->style ()->polish (simSpeedLabel_);
   // Wide enough for its text in bold (real time), so it is never cut short.
   QFont bold = simSpeedLabel_->font ();
   bold.setBold (true);
   simSpeedLabel_->setMinimumWidth (QFontMetrics (bold).horizontalAdvance (simSpeedLabel_->text ()) + 28);
}

void MainWindow::onExportGcode ()
{
   updateCutPanel ();
   if (cutPlans_.empty () || layout_.items ().empty ()) {
      return;
   }
   const int conflicts = view_->conflictCount ();
   if (conflicts > 0
       && QMessageBox::question (this, T ("Export G-code"),
                                 T ("%1 parts overlap or go out of the sheet and would be cut anyway.\nExport anyway?")
                                       .arg (conflicts),
                                 QMessageBox::Yes | QMessageBox::No, QMessageBox::No)
                != QMessageBox::Yes) {
      return;
   }
   QSettings settings;
   const nestalis::PostProcessor post = currentPost ();
   // The program read back: a postprocessor of one's own that loses the parts must not reach the machine unnoticed.
   const nestalis::PostProcessor::Check check = checkPost (post);
   if (check.contours > 0 && !check.ok
       && QMessageBox::warning (this, T ("Export G-code"),
                                Posts::checkSummary (check) + QStringLiteral ("\n\n")
                                      + T ("Postprocessor: %1. Look at it in Machine › Postprocessors.\nExport anyway?")
                                              .arg (QString::fromStdString (post.name)),
                                QMessageBox::Yes | QMessageBox::No, QMessageBox::No)
                != QMessageBox::Yes) {
      return;
   }
   const QString ext = QString::fromStdString (post.extension);
   QString last = settings.value (QStringLiteral ("machine/lastGcode"), T ("program.nc")).toString ();
   last = QFileInfo (last).dir ().filePath (QFileInfo (last).completeBaseName () + QLatin1Char ('.') + ext);
   const QString path = FileDialogs::getSaveFileName (
         this, T ("Export cutting program · %1").arg (QString::fromStdString (post.name)), last,
         T ("Program for %1 (*.%2);;All files (*)").arg (QString::fromStdString (post.name), ext));
   if (path.isEmpty ()) {
      return;
   }
   settings.setValue (QStringLiteral ("machine/lastGcode"), path);
   if (exportGcode (path)) {
      statusBar ()->showMessage (T ("Cutting program saved in %1 (%2 sheets, %3 estimated)")
                                       .arg (path)
                                       .arg (cutPlans_.size ())
                                       .arg (duration (view_->cutSeconds ())),
                                 8000);
   } else {
      QMessageBox::warning (this, T ("Nestalis"), T ("Could not write the file:\n%1").arg (path));
   }
}

nestalis::PostProcessor MainWindow::currentPost () const
{
   return Posts::find (machine_.post);
}

std::vector<std::pair<QString, QByteArray>> MainWindow::programs (const nestalis::PostProcessor &post) const
{
   std::vector<std::pair<QString, QByteArray>> out;
   if (cutPlans_.empty () || layout_.items ().empty ()) {
      return out;
   }
   const Box box = layout_.sheetBox ();
   // G-code comments are best kept to plain ASCII, without parentheses: some controllers choke on anything else.
   const auto ascii = [] (QString text) {
      text.replace (T ("·"), QStringLiteral ("-")).replace (T ("×"), QStringLiteral ("x")).replace (T ("₂"), QStringLiteral ("2"));
      text = text.normalized (QString::NormalizationForm_KD);
      text.remove (QRegularExpression (QStringLiteral ("[^\\x20-\\x7E]|[()]")));
      return text.toStdString ();
   };
   QString order;
   if (!jobInfo_.order.isEmpty ()) {
      order += I18n::comment ("WO %1 - ").arg (jobInfo_.order);
   }
   if (!jobInfo_.customer.isEmpty ()) {
      order += jobInfo_.customer + QStringLiteral (" - ");
   }
   if (!jobInfo_.batch.isEmpty ()) {
      order += I18n::comment ("heat %1 - ").arg (jobInfo_.batch);
   }
   const std::string title = ascii (I18n::comment ("Nestalis - %1%2 - %3 - sheet %4 x %5 mm")
                                          .arg (order, jobName (), I18n::comment (machine_.name))
                                          .arg (mm ((box.max_x - box.min_x) / kScale))
                                          .arg (mm ((box.max_y - box.min_y) / kScale)));
   std::vector<std::vector<std::string>> names (static_cast<size_t> (layout_.sheetCount ()));
   for (const SolutionItem &it : layout_.items ()) {
      if (it.binIndex >= 0 && it.binIndex < layout_.sheetCount ()) {
         names[static_cast<size_t> (it.binIndex)].push_back (ascii (QString::fromStdString (layout_.parts ()[static_cast<size_t> (it.partIndex)].id)));
      }
   }
   CutParams params = effectiveCutParams ();
   std::vector<CutSheetPlan> plans = cutPlans_;
   if (post.machineKerf && params.kerf > 0.0) {
      // The control offsets the kerf itself: the program follows the parts exactly.
      CutParams exact = params;
      exact.kerf = 0.0;
      plans = planFor (exact);
   }
   const double height = box.max_y / kScale;
   // What the postprocessor's templates may ask for: {material} {thickness} {width} {height} {date} {sheet}…
   nestalis::PostProcessor::JobInfo info;
   {
      const QuoteSettings quote = Quoting::loadSettings ();
      info.material = ascii (quote.material.name);
      info.thickness = quote.material.thickness;
      info.sheetWidth = (box.max_x - box.min_x) / kScale;
      info.sheetHeight = (box.max_y - box.min_y) / kScale;
      info.totalSheets = static_cast<int> (plans.size ());
      info.date = QDate::currentDate ().toString (Qt::ISODate).toStdString ();
   }
   if (post.filePerSheet && plans.size () > 1) {
      for (size_t s = 0; s < plans.size (); ++s) {
         if (plans[s].contours.empty ()) {
            continue;
         }
         const std::vector<std::vector<std::string>> one {names[s]};
         nestalis::PostProcessor::JobInfo sheet = info;
         sheet.firstSheet = static_cast<int> (s) + 1;
         const std::string text = post.write ({plans[s]}, params, height, title + ascii (I18n::comment (" - sheet %1").arg (s + 1)), &one, &sheet);
         out.emplace_back (I18n::comment ("_sheet%1").arg (s + 1), QByteArray::fromStdString (text));
      }
   } else {
      out.emplace_back (QString (), QByteArray::fromStdString (post.write (plans, params, height, title, &names, &info)));
   }
   return out;
}

nestalis::PostProcessor::Check MainWindow::checkPost (const nestalis::PostProcessor &post) const
{
   if (cutPlans_.empty () || layout_.items ().empty ()) {
      return {};
   }
   CutParams params = effectiveCutParams ();
   std::vector<CutSheetPlan> plans = cutPlans_;
   if (post.machineKerf && params.kerf > 0.0) {
      CutParams exact = params;
      exact.kerf = 0.0;
      plans = planFor (exact);
   }
   return post.check (plans, params, layout_.sheetBox ().max_y / kScale);
}

bool MainWindow::exportGcode (const QString &path)
{
   updateCutPanel ();
   const auto files = programs (currentPost ());
   if (files.empty ()) {
      return false;
   }
   const QFileInfo info (path);
   for (const auto &[suffix, text] : files) {
      // One program per sheet: name_sheet1.ext, name_sheet2.ext...
      const QString target = suffix.isEmpty () ? path : info.dir ().filePath (info.completeBaseName () + suffix + QLatin1Char ('.') + info.suffix ());
      QFile file (target);
      if (!file.open (QIODevice::WriteOnly | QIODevice::Truncate) || file.write (text) != text.size ()) {
         return false;
      }
   }
   JobLog::append (jobRecord (T ("File %1").arg (info.fileName ()), T ("Exported")));
   return true;
}

QStringList MainWindow::writeProgramsTo (const QString &folder, QString *error)
{
   updateCutPanel ();
   const auto files = namedPrograms (currentPost ());
   if (files.empty ()) {
      if (error) {
         *error = T ("There are no parts on the sheet");
      }
      return {};
   }
   QStringList written;
   for (const auto &[name, text] : files) {
      const QString path = QDir (folder).filePath (name);
      QFile file (path);
      if (!file.open (QIODevice::WriteOnly | QIODevice::Truncate) || file.write (text) != text.size ()) {
         if (error) {
            *error = T ("Could not write %1").arg (path);
         }
         return written;
      }
      written << path;
   }
   JobLog::append (jobRecord (T ("Folder %1").arg (QDir::toNativeSeparators (folder)), T ("Left in the folder")));
   return written;
}

void MainWindow::setJobInfo (const JobInfo &info)
{
   if (info == jobInfo_) {
      return;
   }
   jobInfo_ = info;
   updateViewHeader ();
   updateWindowTitle ();
}

QString MainWindow::jobName () const
{
   if (!jobInfo_.name.isEmpty ()) {
      return jobInfo_.name;
   }
   return projectPath_.isEmpty () ? T ("Untitled") : QFileInfo (projectPath_).completeBaseName ();
}

QHash<QString, QString> MainWindow::jobFields () const
{
   const QuoteSettings quote = Quoting::loadSettings ();
   QString material = quote.material.name;
   // "Acero al carbono (S235)" -> "S235": the short name is what goes on a file.
   const QRegularExpression grade (QStringLiteral ("\\(([^)]+)\\)"));
   const auto m = grade.match (material);
   if (m.hasMatch ()) {
      material = m.captured (1);
   }
   return {{QStringLiteral ("job"), jobName ()},
           {QStringLiteral ("wo"), jobInfo_.order},
           {QStringLiteral ("customer"), jobInfo_.customer},
           {QStringLiteral ("material"), material},
           {QStringLiteral ("thickness"), T ("%1mm").arg (QLocale::c ().toString (quote.material.thickness, 'g', 4).replace (QLatin1Char ('.'), QLatin1Char (',')))},
           {QStringLiteral ("machine"), machine_.name},
           {QStringLiteral ("date"), QDate::currentDate ().toString (QStringLiteral ("yyyyMMdd"))}};
}

std::vector<std::pair<QString, QByteArray>> MainWindow::namedPrograms (const nestalis::PostProcessor &post) const
{
   std::vector<std::pair<QString, QByteArray>> out;
   const auto fields = jobFields ();
   const QString ext = QLatin1Char ('.') + QString::fromStdString (post.extension);
   for (const auto &[suffix, text] : programs (post)) {
      // "_sheet3", "_chapa3", "_tole3"...: the number at the end, whatever the language.
      static const QRegularExpression number (QStringLiteral ("(\\d+)$"));
      const auto m = number.match (suffix);
      const int sheet = m.hasMatch () ? m.captured (1).toInt () : 0;
      out.emplace_back (programFileName (machine_, fields, sheet) + ext, text);
   }
   return out;
}

QStringList MainWindow::sendToMachine (const QString &folder, QString *error, bool overwrite, QStringList *clash)
{
   updateCutPanel ();
   auto fail = [&] (const QString &why) {
      if (error) {
         *error = why;
      }
      return QStringList ();
   };
   if (folder.isEmpty () || !QFileInfo (folder).isDir ()) {
      return fail (T ("The machine’s folder cannot be found: %1").arg (QDir::toNativeSeparators (folder)));
   }
   const auto files = namedPrograms (currentPost ());
   if (files.empty ()) {
      return fail (T ("There are no parts on the sheet"));
   }
   const QString base = programFileName (machine_, jobFields (), 0); // without "_sheet1"
   const QString sheetPdf = QDir (folder).filePath (base + (machine_.shortNames ? QStringLiteral (".pdf") : T ("_shop_sheet.pdf")));
   QStringList there;
   for (const auto &f : files) {
      if (QFileInfo::exists (QDir (folder).filePath (f.first))) {
         there << f.first;
      }
   }
   if (!there.isEmpty () && !overwrite) {
      if (clash) {
         *clash = there;
      }
      return fail (T ("The machine’s folder already has programs with that name: %1").arg (there.join (T (", "))));
   }
   QStringList written;
   for (const auto &[name, text] : files) {
      const QString path = QDir (folder).filePath (name);
      QSaveFile file (path);
      if (!file.open (QIODevice::WriteOnly) || file.write (text) != text.size () || !file.commit ()) {
         return fail (T ("Could not write %1 (is the folder shared with write permission?)").arg (QDir::toNativeSeparators (path)));
      }
      written << path;
   }
   if (machine_.sheetPdf && exportWorkSheet (sheetPdf)) {
      written << sheetPdf;
   }
   JobRecord record = jobRecord (T ("Folder %1").arg (QDir::toNativeSeparators (folder)), T ("In the machine’s folder"));
   JobLog::append (record);
   return written;
}

void MainWindow::onSendToMachine ()
{
   updateCutPanel ();
   if (cutPlans_.empty () || layout_.items ().empty ()) {
      statusBar ()->showMessage (T ("There are no parts on the sheet"), 4000);
      return;
   }
   const int conflicts = view_->conflictCount ();
   if (conflicts > 0
       && QMessageBox::question (this, T ("Send to the machine"),
                                 T ("%1 parts overlap or go out of the sheet and would be cut anyway.\nSend anyway?").arg (conflicts),
                                 QMessageBox::Yes | QMessageBox::No, QMessageBox::No)
                != QMessageBox::Yes) {
      return;
   }
   if (FileDialogs::inBrowser () && !FileDialogs::canChooseFolders ()) {
      // A web browser that cannot write in a folder (Firefox, Safari): the programs go to the
      // browser's downloads, to take them to the machine from there (a USB stick, its share).
      // Chrome and Edge write in the machine's folder, chosen once, as on the desktop.
      const QString dir = QDir::temp ().filePath (QStringLiteral ("nestalis-programs/%1").arg (QDateTime::currentMSecsSinceEpoch ()));
      QDir ().mkpath (dir);
      QString error;
      const QStringList written = sendToMachine (dir, &error, true);
      if (written.isEmpty ()) {
         QMessageBox::warning (this, T ("Send to the machine"), error);
         return;
      }
      for (const QString &f : written) {
         FileDialogs::saved (f);
      }
      statusBar ()->showMessage (written.size () == 1 ? T ("Program downloaded: take it to the machine")
                                                      : T ("%1 programs downloaded: take them to the machine").arg (written.size ()),
                                 8000);
      return;
   }
   QString folder = machine_.folder;
   if (folder.isEmpty () || !QFileInfo (folder).isDir ()) {
      // The first time (or the share is not there): ask, and remember it for this machine.
      QMessageBox::information (this, T ("Send to the machine"),
                                folder.isEmpty () ? T ("Choose the folder of the machine “%1”: the shared folder its control reads, or the "
                                                       "USB stick you take to the machine. It is remembered for next time (Cut › Machine…).")
                                                          .arg (machine_.name)
                                                  : T ("The machine’s folder cannot be found:\n%1\n\nIs the machine’s computer on, or the "
                                                       "USB stick plugged in? Choose the folder.")
                                                          .arg (QDir::toNativeSeparators (folder)));
      folder = FileDialogs::getExistingDirectory (this, T ("Folder of the machine “%1”").arg (machine_.name), folder);
      if (folder.isEmpty ()) {
         return;
      }
      machine_.folder = folder;
      MachineDialog::save (machine_);
      // A machine of the workshop keeps its folder in the list too.
      std::vector<MachineProfile> shop = MachineDialog::shopMachines ();
      for (MachineProfile &m : shop) {
         if (m.name == machine_.name) {
            m.folder = folder;
         }
      }
      MachineDialog::setShopMachines (shop);
   }
   QString error;
   QStringList clash;
   QStringList written = sendToMachine (folder, &error, false, &clash);
   if (written.isEmpty () && !clash.isEmpty ()) {
      if (QMessageBox::question (this, T ("Send to the machine"),
                                 T ("The machine’s folder already has %1:\n%2\n\nReplace them? If the machine is cutting "
                                    "one of them, wait until it finishes.")
                                       .arg (clash.size () == 1 ? T ("a program with that name") : T ("programs with those names"))
                                       .arg (clash.join (QLatin1Char ('\n'))),
                                 QMessageBox::Yes | QMessageBox::No, QMessageBox::No)
          != QMessageBox::Yes) {
         return;
      }
      written = sendToMachine (folder, &error, true);
   }
   if (written.isEmpty ()) {
      QMessageBox::warning (this, T ("Send to the machine"), error);
      return;
   }
   QStringList names;
   for (const QString &f : written) {
      names << QFileInfo (f).fileName ();
      FileDialogs::saved (f); // a web browser: into the folder chosen (the desktop: nothing to do)
   }
   QMessageBox box (this);
   box.setWindowTitle (T ("Send to the machine"));
   box.setIcon (QMessageBox::Information);
   box.setText (T ("<b>%1</b> in the folder of the machine “%2”.").arg (written.size () == 1 ? T ("Program") : T ("Programs"), machine_.name.toHtmlEscaped ()));
   box.setInformativeText (T ("%1\n\nAt the machine: load the program, place the sheet, check the origin "
                              "(bottom-left corner) and start.")
                                 .arg (names.join (QLatin1Char ('\n'))));
   QPushButton *open = FileDialogs::inBrowser () ? nullptr : box.addButton (T ("Open the folder"), QMessageBox::ActionRole);
   box.addButton (QMessageBox::Ok);
   box.exec ();
   if (open && box.clickedButton () == open) {
      QDesktopServices::openUrl (QUrl::fromLocalFile (folder));
   }
   statusBar ()->showMessage (T ("%1 programs in %2").arg (names.size ()).arg (FileDialogs::inBrowser () ? QFileInfo (folder).fileName () : QDir::toNativeSeparators (folder)), 8000);
}

ProgramViewer *MainWindow::showProgramViewer ()
{
   if (!viewer_) {
      ProgramViewer::Hooks hooks;
      hooks.jobProgram = [this] () -> std::pair<QString, QString> {
         updateCutPanel ();
         nestalis::PostProcessor post = currentPost ();
         post.filePerSheet = false; // the whole job in one view
         const auto files = programs (post);
         if (files.empty ()) {
            return {};
         }
         const QString base = projectPath_.isEmpty () ? T ("job") : QFileInfo (projectPath_).completeBaseName ();
         return {QString::fromUtf8 (files.front ().second), base + QLatin1Char ('.') + QString::fromStdString (post.extension)};
      };
      hooks.send = [this] (const QString &text, const QString &name, QString *error) {
         ConnectionDialog *d = showConnection ();
         const ProgramViewer *v = viewer_;
         // Logged as that program: its own time and sheets, not the job's.
         JobRecord record = jobRecord (QString (), QString ());
         record.job = QFileInfo (name).completeBaseName ();
         record.projectPath.clear ();
         record.parts = 0;
         record.sheets = v ? v->result ().sheets : 0;
         record.seconds = v ? v->result ().seconds : 0.0;
         record.cost = record.seconds / 3600.0 * machine_.params.costPerHour;
         const bool folder = d->mode () == ConnectionDialog::Folder;
         if (!folder) {
            record.destination = link_->describe ();
            streaming_ = record;
            link_->setRapid (effectiveCutParams ().rapid);
         }
         if (!d->sendProgram (text, name, error)) {
            streaming_.reset ();
            return false;
         }
         if (folder) {
            record.destination = T ("Machine folder");
            record.result = T ("Left in the folder");
            JobLog::append (record);
         }
         return true;
      };
      hooks.rapid = [this] { return effectiveCutParams ().rapid; };
      hooks.reading = [this] { return currentPost ().readerOptions (); };
      hooks.sheet = [this] {
         const auto box = layout_.sheetBox ();
         return QSizeF ((box.max_x - box.min_x) / kScale, (box.max_y - box.min_y) / kScale);
      };
      viewer_ = new ProgramViewer (hooks, this);
   }
   if (viewer_->name ().isEmpty ()) {
      viewer_->showJob ();
   }
   viewer_->show ();
   viewer_->raise ();
   viewer_->activateWindow ();
   return viewer_;
}

bool MainWindow::openProgram (const QString &path)
{
   ProgramViewer *v = showProgramViewer ();
   QString error;
   if (!v->openFile (path, &error)) {
      QMessageBox::warning (this, T ("CNC program viewer"), error);
      return false;
   }
   return true;
}

void MainWindow::setLanguage (const QString &code)
{
   if (code == I18n::current ()) {
      return;
   }
   I18n::save (code);
   // The question in both languages: the one in use and the one chosen.
   const QString name = [&] {
      for (const I18n::Language &l : I18n::languages ()) {
         if (l.code == code) {
            return l.name;
         }
      }
      return code;
   }();
   const QString question = T ("The language changes when Nestalis is opened again. Restart now?");
   const QString other = I18n::textIn (code, "The language changes when Nestalis is opened again. Restart now?");
   if (QMessageBox::question (this, name, question == other ? question : question + QStringLiteral ("\n\n") + other) != QMessageBox::Yes) {
      statusBar ()->showMessage (T ("The language will change the next time you open Nestalis"), 6000);
      return;
   }
   if (!maybeSave ()) {
      return;
   }
   // Inside an AppImage the program lives in a folder that goes away when it quits: start the
   // AppImage itself.
   const QString appImage = qEnvironmentVariable ("APPIMAGE");
   const QString program = !appImage.isEmpty () ? appImage : QCoreApplication::applicationFilePath ();
   QStringList args;
   if (!projectPath_.isEmpty ()) {
      args << projectPath_;
   }
#if QT_CONFIG(process)
   if (QProcess::startDetached (program, args)) {
      discardRecovery ();
      savedHash_ = contentHash (); // nothing to ask on closing: it was just saved, or not wanted
      qApp->quit ();
   }
#elif defined(__EMSCRIPTEN__)
   // A web page: opened again in the new language (the choice is kept by the browser).
   discardRecovery ();
   savedHash_ = contentHash ();
   emscripten_run_script ("setTimeout (() => location.reload (), 300)");
#else
   statusBar ()->showMessage (T ("The language will change the next time you open Nestalis"), 6000);
#endif
}

void MainWindow::useStockItem (const StockItem &item)
{
   {
      const QSignalBlocker a (sheetWidth_), b (sheetHeight_);
      sheetWidth_->setValue (item.width);
      sheetHeight_->setValue (item.height);
   }
   onSheetChanged (true);
   // The material goes with it: the quote, the work sheet and the program names follow.
   QuoteSettings quote = Quoting::loadSettings ();
   if (!item.material.isEmpty () && (quote.material.name != item.material || std::fabs (quote.material.thickness - item.thickness) > 1e-6)) {
      for (const Material &m : Quoting::materials ()) {
         if (m.name == item.material) {
            quote.material = m; // its density and price
         }
      }
      quote.material.name = item.material;
      quote.material.thickness = item.thickness;
      Quoting::saveSettings (quote);
      updatePartFlags ();
      showMaterial ();
      applyCutTable ();
   }
   statusBar ()->showMessage (T ("Job sheet: %1 %2 (%3, %4 mm)")
                                    .arg (item.remnant ? T ("remnant of") : T ("sheet of"), item.sizeText (), item.material)
                                    .arg (QLocale ().toString (item.thickness, 'g', 4)),
                              8000);
}

StockDialog *MainWindow::showStock ()
{
   if (!stock_) {
      StockDialog::Hooks hooks;
      hooks.use = [this] (const StockItem &item) { useStockItem (item); };
      hooks.material = [] { return Quoting::loadSettings ().material.name; };
      hooks.thickness = [] { return Quoting::loadSettings ().material.thickness; };
      hooks.sheetsUsed = [this] {
         int n = 0;
         std::vector<char> used (static_cast<size_t> (layout_.sheetCount ()), 0);
         for (const SolutionItem &it : layout_.items ()) {
            if (it.binIndex >= 0 && it.binIndex < layout_.sheetCount () && !used[static_cast<size_t> (it.binIndex)]) {
               used[static_cast<size_t> (it.binIndex)] = 1;
               ++n;
            }
         }
         return n;
      };
      hooks.remnant = [this] () -> std::optional<StockItem> {
         const std::vector<double> cuts = remnantCuts ();
         const Box box = layout_.sheetBox ();
         for (int s = static_cast<int> (cuts.size ()) - 1; s >= 0; --s) {
            if (cuts[static_cast<size_t> (s)] >= 0.0) {
               const QuoteSettings quote = Quoting::loadSettings ();
               StockItem it;
               it.remnant = true;
               it.material = quote.material.name;
               it.thickness = quote.material.thickness;
               it.width = std::floor (box.max_x / kScale - cuts[static_cast<size_t> (s)]);
               it.height = (box.max_y - box.min_y) / kScale;
               it.note = (jobInfo_.order.isEmpty () ? T ("Remnant of %1").arg (jobName ()) : T ("Remnant of WO %1").arg (jobInfo_.order))
                         + T (", sheet %1").arg (s + 1);
               return it;
            }
         }
         return std::nullopt;
      };
      hooks.largestPart = [this] {
         double w = 0.0, h = 0.0;
         for (const Part &p : parts_) {
            const Box b = Geometry::boundingBox (p.shape.outer);
            const double a = (b.max_x - b.min_x) / kScale, c = (b.max_y - b.min_y) / kScale;
            w = std::max (w, std::max (a, c));
            h = std::max (h, std::min (a, c));
         }
         return QSizeF (w, h);
      };
      stock_ = new StockDialog (hooks, this);
   }
   stock_->reload ();
   stock_->show ();
   stock_->raise ();
   stock_->activateWindow ();
   return stock_;
}

JobLogDialog *MainWindow::showJobLog ()
{
   if (!jobLog_) {
      jobLog_ = new JobLogDialog ([this] (const QString &path) { openProject (path); }, this);
   }
   jobLog_->reload ();
   jobLog_->show ();
   jobLog_->raise ();
   jobLog_->activateWindow ();
   return jobLog_;
}

JobRecord MainWindow::jobRecord (const QString &destination, const QString &result) const
{
   JobRecord r;
   r.when = QDateTime::currentDateTime ();
   r.job = jobName ();
   r.order = jobInfo_.order;
   r.customer = jobInfo_.customer;
   r.projectPath = projectPath_;
   const QuoteSettings quote = Quoting::loadSettings ();
   if (!quote.material.name.isEmpty ()) {
      r.material = T ("%1 · %2 mm").arg (quote.material.name, QLocale ().toString (quote.material.thickness, 'g', 4));
   }
   if (!jobInfo_.batch.isEmpty ()) {
      r.material += T (" · heat %1").arg (jobInfo_.batch);
   }
   r.machine = machine_.name;
   r.post = QString::fromStdString (currentPost ().name);
   for (const auto &plan : cutPlans_) {
      r.sheets += plan.pierces > 0 ? 1 : 0;
   }
   r.parts = static_cast<int> (layout_.items ().size ());
   r.seconds = jobSeconds_;
   r.cost = jobSeconds_ / 3600.0 * effectiveCutParams ().costPerHour;
   r.destination = destination;
   r.result = result;
   r.done = true;
   return r;
}

ConnectionDialog *MainWindow::showConnection ()
{
   if (!connection_) {
      ConnectionDialog::Hooks hooks;
      hooks.program = [this] {
         updateCutPanel ();
         nestalis::PostProcessor post = currentPost ();
         post.filePerSheet = false; // streamed: the whole job, with M0 between sheets
         const auto files = programs (post);
         streaming_ = jobRecord (link_->describe (), QString ());
         link_->setRapid (effectiveCutParams ().rapid);
         return files.empty () ? QString () : QString::fromUtf8 (files.front ().second);
      };
      hooks.writeToFolder = [this] (const QString &folder, QString *error) { return writeProgramsTo (folder, error); };
      hooks.postName = [this] { return QString::fromStdString (currentPost ().name); };
      hooks.postSpeaksGrbl = [this] {
         const nestalis::PostProcessor post = currentPost ();
         if (post.dialect != nestalis::PostProcessor::Dialect::Iso || post.machineKerf) {
            return false; // HP-GL, or a control that offsets the kerf itself (G41)
         }
         updateCutPanel ();
         const auto files = programs (post);
         return files.empty () || GrblLink::accepts (QString::fromUtf8 (files.front ().second));
      };
      hooks.useGrblPost = [this] {
         MachineProfile m = machine_;
         const bool laser = m.kind == MachineKind::FiberLaser || m.kind == MachineKind::Co2Laser;
         m.post = laser ? QStringLiteral ("grbl-laser") : QStringLiteral ("iso");
         setMachine (m);
      };
      connection_ = new ConnectionDialog (link_, hooks, this);
      // A program sent by cable (DNC) goes into the log when it has gone down the cable.
      connect (connection_->dncLink (), &DncLink::finished, this, [this] (bool ok, const QString &message) {
         if (streaming_) {
            streaming_->destination = connection_->dncLink ()->describe ();
            streaming_->result = ok ? T ("Sent by cable") : message;
            streaming_->done = ok;
            JobLog::append (*streaming_);
            streaming_.reset ();
         }
      });
   }
   connection_->show ();
   connection_->raise ();
   connection_->activateWindow ();
   return connection_;
}

void MainWindow::showPostprocessors ()
{
   updateCutPanel ();
   PostDialog dialog (machine_.post, [this] (const nestalis::PostProcessor &post) {
      const auto files = programs (post);
      return files.empty () ? QString () : QString::fromUtf8 (files.front ().second);
   }, this);
   dialog.setChecker ([this] (const nestalis::PostProcessor &post) { return checkPost (post); });
   if (dialog.exec () == QDialog::Accepted && !dialog.chosen ().isEmpty ()) {
      MachineProfile m = machine_;
      m.post = dialog.chosen ();
      setMachine (m);
      statusBar ()->showMessage (T ("Postprocessor: %1").arg (QString::fromStdString (currentPost ().name)), 5000);
   }
}

// ==================================================================================== command palette

void MainWindow::arrangeMenus ()
{
   // Ver had grown into a mix of viewing and cutting: View, Cutting and Help now each have their
   // own menu, and File groups its exports and documents. No action is lost: the same actions,
   // with their shortcuts, in a clearer place.
   QMenuBar *bar = menuBar ();
   bar->clear (); // the old menus stay alive as owners of their actions, out of the bar
   const auto add = [] (QMenu *m, std::initializer_list<QAction *> actions) {
      for (QAction *a : actions) {
         if (a) {
            m->addAction (a);
         } else {
            m->addSeparator ();
         }
      }
   };
   QMenu *file = bar->addMenu (T ("&File"));
   add (file, {newAction_, openAction_});
   file->addMenu (recentMenu_);
   QAction *programSlot = file->addSeparator (); // "Abrir programa CNC" goes here once it exists
   programSlot->setObjectName (QStringLiteral ("programSlot"));
   add (file, {nullptr, saveProjectAction_, saveAsAction_, nullptr});
   QMenu *exports = file->addMenu (Theme::icon (QStringLiteral ("export")), T ("E&xport"));
   add (exports, {exportAction_, dxfAction_, flatDxfAction_, gcodeAction_, nullptr, saveAction_});
   QMenu *docs = file->addMenu (Theme::icon (QStringLiteral ("doc")), T ("&Documents"));
   add (docs, {quoteAction_, workshopAction_, drawingsAction_, bendSheetAction_, labelsPdfAction_, csvAction_});
   add (file, {nullptr, quitAction_});

   QMenu *edit = bar->addMenu (T ("&Edit"));
   add (edit, {undoAction_, redoAction_});

   QMenu *parts = bar->addMenu (T ("&Parts"));
   add (parts, {drawAction_, libraryAction_, textAction_, imageAction_, bentAction_, nullptr, partInfoAction_, editAction_, mirrorAction_, removeAction_, nullptr, clearAction_});

   QMenu *place = bar->addMenu (T ("&Placement"));
   stockAction_ = new QAction (T ("Sheet and remnant &stock…"), this);
   stockAction_->setShortcut (QKeySequence (QStringLiteral ("Ctrl+Shift+A")));
   Ribbon::setIcon (stockAction_, QStringLiteral ("library"));
   stockAction_->setIconText (T ("Stock"));
   stockAction_->setToolTip (T ("The shop’s sheets and remnants: use one as the job’s sheet, keep the remnant the job "
                                "leaves, take off what was used"));
   connect (stockAction_, &QAction::triggered, this, [this] { showStock (); });
   add (place, {nestAction_, fillAction_, clearSheetsAction_, nullptr, autoAction_, manualAction_, nullptr, stockAction_, compareSheetsAction_, zonesAction_});

   QMenu *view = bar->addMenu (T ("&View"));
   add (view, {fitAction_, nullptr, labelsAction_, dimsAction_, routeAction_, nullptr, measureAction_, nullptr, darkAction_, lightAction_});
   // The language of the interface, each in its own name.
   QMenu *languages = view->addMenu (Theme::icon (QStringLiteral ("globe")), T ("&Language"));
   auto *languageGroup = new QActionGroup (languages);
   for (const I18n::Language &l : I18n::languages ()) {
      QAction *a = languages->addAction (l.name, this, [this, code = l.code] { setLanguage (code); });
      a->setCheckable (true);
      a->setChecked (l.code == I18n::current ());
      a->setData (l.code);
      languageGroup->addAction (a);
   }
   // Made here, before it goes into the menu (the Help actions come later).
   translateAction_ = new QAction (T ("Translate Nestalis…"), this);
   translateAction_->setToolTip (T ("How far each language goes, and a file to translate Nestalis into yours"));
   connect (translateAction_, &QAction::triggered, this, [this] {
      TranslateDialog dialog (this);
      dialog.exec ();
   });
   languages->addSeparator ();
   languages->addAction (translateAction_);
   languageAction_ = new QAction (T ("Language…"), this);
   Ribbon::setIcon (languageAction_, QStringLiteral ("globe"));
   languageAction_->setIconText (T ("Language"));
   QStringList names; // each in its own language
   for (const auto &l : I18n::languages ()) {
      names << l.name;
   }
   languageAction_->setToolTip (names.join (QStringLiteral (", ")));
   connect (languageAction_, &QAction::triggered, this, [languages] { languages->exec (QCursor::pos ()); });

   QMenu *cut = bar->addMenu (T ("C&ut"));
   add (cut, {simAction_});
   simSpeedMenu_->setTitle (T ("Simulation &speed"));
   simSpeedMenu_->setIcon (Theme::icon (QStringLiteral ("play")));
   cut->addMenu (simSpeedMenu_);
   postAction_ = new QAction (T ("&Postprocessors…"), this);
   postAction_->setShortcut (QKeySequence (QStringLiteral ("Ctrl+Shift+O")));
   Ribbon::setIcon (postAction_, QStringLiteral ("code"));
   postAction_->setIconText (T ("Postprocessors"));
   postAction_->setToolTip (T ("Your control’s G-code dialect (GRBL, LinuxCNC, Mach3, Hypertherm, Fanuc, Sinumerik, "
                               "HP-GL…): choose it, view it and create your own"));
   connect (postAction_, &QAction::triggered, this, &MainWindow::showPostprocessors);
   connectAction_ = new QAction (T ("&Connect to the machine…"), this);
   connectAction_->setShortcut (QKeySequence (QStringLiteral ("Ctrl+Shift+K")));
   Ribbon::setIcon (connectAction_, QStringLiteral ("plug"));
   connectAction_->setIconText (T ("Connect"));
   connectAction_->setToolTip (T ("Sends the job to the real machine: to its folder (network or USB), or over USB or "
                                  "network to a GRBL control, watching live where it is"));
   connect (connectAction_, &QAction::triggered, this, [this] { showConnection (); });
   viewerAction_ = new QAction (T ("CNC program &viewer…"), this);
   viewerAction_->setShortcut (QKeySequence (QStringLiteral ("Ctrl+Shift+V")));
   Ribbon::setIcon (viewerAction_, QStringLiteral ("viewer"));
   viewerAction_->setIconText (T ("Viewer"));
   viewerAction_->setToolTip (T ("View and check a CNC program (this job’s or any .nc, .gcode, .tap, .plt…): path, "
                                 "time, cut metres, pierces and what is not understood, line by line"));
   connect (viewerAction_, &QAction::triggered, this, [this] { showProgramViewer (); });
   openProgramAction_ = new QAction (T ("Open &CNC program…"), this);
   Ribbon::setIcon (openProgramAction_, QStringLiteral ("viewer"));
   openProgramAction_->setToolTip (T ("Opens a machine program (G-code or HP-GL) in the viewer"));
   connect (openProgramAction_, &QAction::triggered, this, [this] {
      const QString path = FileDialogs::getOpenFileName (
            this, T ("Open CNC program"), QString (),
            T ("CNC programs (*.nc *.gcode *.gc *.ngc *.tap *.mpf *.cnc *.iso *.txt *.plt "
               "*.hpgl);;All files (*)"));
      if (!path.isEmpty ()) {
         openProgram (path);
      }
   });
   nextCutAction_ = new QAction (T ("Mark the next sheet as &cut"), this);
   nextCutAction_->setShortcut (QKeySequence (QStringLiteral ("Ctrl+Shift+C")));
   nextCutAction_->setToolTip (T ("Production: the first sheet not cut yet is marked as cut (greyed, with a stamp). Right click on a "
                                  "sheet to mark any one. When all are cut, the job goes into the job log."));
   connect (nextCutAction_, &QAction::triggered, this, [this] {
      if (!markNextSheetCut ()) {
         statusBar ()->showMessage (T ("All the sheets are marked as cut"), 4000);
      }
   });
   noneCutAction_ = new QAction (T ("Clear the sheets cut"), this);
   connect (noneCutAction_, &QAction::triggered, this, [this] { setAllSheetsCut (false); });
   logAction_ = new QAction (T ("Job &log…"), this);
   logAction_->setShortcut (QKeySequence (QStringLiteral ("Ctrl+Shift+J")));
   Ribbon::setIcon (logAction_, QStringLiteral ("log"));
   logAction_->setIconText (T ("Log"));
   logAction_->setToolTip (T ("What has been cut: each program exported or sent to the machine, with date, "
                              "material, time and cost"));
   connect (logAction_, &QAction::triggered, this, [this] { showJobLog (); });
   docs->addAction (logAction_);
   jobInfoAction_ = new QAction (T ("&Job details…"), this);
   jobInfoAction_->setShortcut (QKeySequence (QStringLiteral ("Ctrl+I")));
   Ribbon::setIcon (jobInfoAction_, QStringLiteral ("tag"));
   jobInfoAction_->setIconText (T ("Job"));
   jobInfoAction_->setToolTip (T ("Work order, customer, due date and notes for the operator: they go in the programs, "
                                  "the shop sheet and the log"));
   connect (jobInfoAction_, &QAction::triggered, this, [this] {
      JobDialog dialog (jobInfo_, projectPath_.isEmpty () ? QString () : QFileInfo (projectPath_).completeBaseName (), this);
      if (dialog.exec () == QDialog::Accepted) {
         setJobInfo (dialog.job ());
      }
   });
   sendAction_ = new QAction (T ("&Send to the machine"), this);
   sendAction_->setShortcut (QKeySequence (QStringLiteral ("F9")));
   Ribbon::setIcon (sendAction_, QStringLiteral ("send"));
   sendAction_->setIconText (T ("Send"));
   sendAction_->setToolTip (T ("Leaves the job’s programs in the machine’s folder (shared on the network or a USB "
                               "stick), with their name, ready to load on the control and start. It is how shops "
                               "work."));
   connect (sendAction_, &QAction::triggered, this, &MainWindow::onSendToMachine);
   for (QAction *a : file->actions ()) {
      if (a == saveAsAction_) {
         file->insertAction (file->actions ().value (file->actions ().indexOf (a) + 1), jobInfoAction_);
         break;
      }
   }
   for (QAction *a : file->actions ()) {
      if (a->objectName () == QLatin1String ("programSlot")) {
         file->insertAction (a, openProgramAction_);
         break;
      }
   }
   add (cut, {heatAction_, nullptr, sendAction_, machineAction_, pressAction_, compareAction_, postAction_, viewerAction_, connectAction_});
   // The cutting order, also as a menu: kept in step with the list in the Cut block.
   QMenu *order = cut->addMenu (T ("Cutting &order"));
   auto *orders = new QActionGroup (order);
   for (int i = 0; i < cutOrder_->count (); ++i) {
      QAction *a = order->addAction (cutOrder_->itemText (i), this, [this, i] { cutOrder_->setCurrentIndex (i); });
      a->setCheckable (true);
      a->setChecked (i == cutOrder_->currentIndex ());
      a->setToolTip (cutOrder_->itemData (i, Qt::ToolTipRole).toString ());
      orders->addAction (a);
   }
   connect (cutOrder_, QOverload<int>::of (&QComboBox::currentIndexChanged), order, [orders] (int i) {
      if (i >= 0 && i < orders->actions ().size ()) {
         orders->actions ()[i]->setChecked (true);
      }
   });
   add (cut, {nullptr, remnantAction_, markAction_, markBendsAction_, commonAction_, skeletonAction_, nullptr, shieldAction_, shieldSettingsAction_});
   // The size of the skeleton pieces: in the Cut menu and on the right click of its chip.
   QMenu *pieces = cut->addMenu (T ("S&keleton pieces"));
   auto *sizes = new QActionGroup (pieces);
   for (double mm : {150.0, 200.0, 300.0, 500.0, 1000.0}) {
      QAction *a = pieces->addAction (T ("%1 × %1 mm").arg (number (mm, 0)), this, [this, mm] { setSkeletonCut (true, mm); });
      a->setCheckable (true);
      a->setData (mm);
      sizes->addAction (a);
   }
   connect (pieces, &QMenu::aboutToShow, this, [this, sizes] {
      for (QAction *a : sizes->actions ()) {
         a->setChecked (std::fabs (a->data ().toDouble () - skeletonStep_) < 0.5);
      }
   });
   connect (skeletonChip_, &QWidget::customContextMenuRequested, this, [this, pieces] (const QPoint &at) { pieces->exec (skeletonChip_->mapToGlobal (at)); });
   add (cut, {nullptr, gcodeAction_, nullptr, nextCutAction_, noneCutAction_});

   QMenu *help = bar->addMenu (T ("&Help"));
   // The user manual, at the topic of what is being done.
   helpAction_ = new QAction (T ("&User manual"), this);
   helpAction_->setShortcut (QKeySequence::HelpContents);
   Ribbon::setIcon (helpAction_, QStringLiteral ("help"));
   helpAction_->setIconText (T ("Help"));
   helpAction_->setToolTip (T ("The user manual: how to do each thing, step by step (F1)"));
   connect (helpAction_, &QAction::triggered, this, [this] { HelpDialog::open (parts_.empty () ? QStringLiteral ("start") : QString (), this); });
   HelpDialog::setActionHandler ([this] (const QString &what) {
      if (what == QLatin1String ("shortcuts")) {
         showShortcuts ();
      }
   });
   shortcutsAction_ = new QAction (T ("&Keyboard shortcuts"), this);
   shortcutsAction_->setShortcut (QKeySequence (Qt::CTRL | Qt::Key_Slash));
   Ribbon::setIcon (shortcutsAction_, QStringLiteral ("keyboard"));
   shortcutsAction_->setIconText (T ("Shortcuts"));
   shortcutsAction_->setToolTip (T ("All keyboard shortcuts (Ctrl+/)"));
   connect (shortcutsAction_, &QAction::triggered, this, &MainWindow::showShortcuts);
   whatsNewAction_ = new QAction (T ("&What's new"), this);
   connect (whatsNewAction_, &QAction::triggered, this, [this] {
      WhatsNewDialog dialog (this);
      dialog.exec ();
   });
   problemAction_ = new QAction (T ("&Report a problem…"), this);
   problemAction_->setToolTip (T ("A report of what happened, with the details of the program and the computer, to send to the project"));
   connect (problemAction_, &QAction::triggered, this, [this] {
      ReportDialog dialog (reportContext (), this);
      connect (&dialog, &ReportDialog::saveProjectCopy, this, [this, &dialog] {
         const QString path = FileDialogs::getSaveFileName (&dialog, T ("Save a copy of the job"), T ("job_for_the_report") + QStringLiteral (".nestalis"),
                                                            T ("Nestalis project (*.nestalis)"));
         if (!path.isEmpty () && !Project::writeFile (path, projectData ())) {
            QMessageBox::warning (&dialog, T ("Nestalis"), T ("Could not write the file:\n%1").arg (path));
         }
      });
      dialog.exec ();
   });
   aboutAction_ = new QAction (T ("&About Nestalis"), this);
   connect (aboutAction_, &QAction::triggered, this, [this] {
      const QString version = Community::version ();
      QMessageBox about (this);
      about.setWindowTitle (T ("About Nestalis"));
      about.setIconPixmap (QPixmap (QStringLiteral (":/theme/logo.png")).scaled (72, 72, Qt::KeepAspectRatio, Qt::SmoothTransformation));
      QString web = Community::homepage ().isEmpty () ? QString ()
                                                      : QStringLiteral ("<p><a href='%1'>%1</a></p>").arg (Community::homepage ().toHtmlEscaped ());
      if (!Community::donateUrl ().isEmpty ()) {
         web += QStringLiteral ("<p>%1 <a href='%2'>%3</a></p>")
                   .arg (T ("Nestalis is free and always will be. If it is useful to you, you can help it grow:"),
                         Community::donateUrl ().toHtmlEscaped (), T ("support the project"));
      }
      QString text = T ("<h3>Nestalis %2</h3><p>Nesting of parts on sheet, with cutting plan, simulation, "
                        "G-code, quotes and shop documents.</p><p>Free software under the MIT licence: it may "
                        "be used, copied, modified and distributed, also in companies and for commercial "
                        "purposes.</p><p>It uses Qt %1 (LGPL v3), Clipper2 (Boost Software License), pugixml "
                        "(MIT) and the Inter font (SIL OFL 1.1); their licences are in "
                        "THIRD_PARTY_NOTICES.md, next to the source code.</p><p>Ctrl+K finds any function and "
                        "F1 opens the user manual. Without the window, from the command line: "
                        "<code>Nestalis --batch list.csv --out folder</code> (more in <code>Nestalis "
                        "--help</code>).</p>")
                        .arg (QString::fromLatin1 (qVersion ()), version);
#ifdef __EMSCRIPTEN__
      // In a web browser there is no command line: that paragraph says what does apply there.
      text.replace (QRegularExpression (QStringLiteral ("<p>(Ctrl|Strg)\\+K.*</p>$")),
                    QStringLiteral ("<p>%1</p>").arg (T ("Ctrl+K finds any function and F1 opens the user manual. In a web browser everything "
                                                          "runs on this computer: the drawings are not sent anywhere.")));
#endif
      QPushButton *notices = about.addButton (T ("Licences of the components"), QMessageBox::ActionRole);
      QPushButton *copyInfo = about.addButton (T ("Copy the system details"), QMessageBox::ActionRole);
      about.addButton (QMessageBox::Close)->setText (T ("Close"));
      about.setTextFormat (Qt::RichText);
      about.setText (text + web);
      about.exec ();
      if (about.clickedButton () == notices) {
         QDialog dialog (this);
         dialog.setWindowTitle (T ("Licences of the components"));
         auto *browser = new QTextBrowser (&dialog);
         browser->setOpenExternalLinks (true);
         browser->setMarkdown (Community::thirdPartyNotices ());
         auto *box = new QVBoxLayout (&dialog);
         box->addWidget (browser);
         dialog.resize (760, 620);
         dialog.exec ();
      } else if (about.clickedButton () == copyInfo) {
         QGuiApplication::clipboard ()->setText (Community::systemInfo ());
         statusBar ()->showMessage (T ("The system details are on the clipboard"), 4000);
      }
   });
   add (help, {helpAction_, paletteAction_, shortcutsAction_, nullptr, whatsNewAction_, problemAction_, nullptr, aboutAction_});
   if (!Community::donateUrl ().isEmpty ()) {
      // Nestalis is free; whoever wants to can help it grow (set when building: NESTALIS_DONATE_URL).
      auto *donate = new QAction (T ("&Support Nestalis…"), this);
      donate->setToolTip (T ("Nestalis is free: a donation helps to keep improving it"));
      connect (donate, &QAction::triggered, this, [] { QDesktopServices::openUrl (QUrl (Community::donateUrl ())); });
      help->insertAction (aboutAction_, donate);
   }
#ifdef __EMSCRIPTEN__
   // In a web browser that can install it (Chrome, Edge): Nestalis as an app of the computer, with
   // its own window and icon, opening .nestalis, .dxf and .svg files (see apps/web/index.html).
   auto *install = new QAction (T ("&Install Nestalis as an app…"), this);
   install->setToolTip (T ("Its own window and icon on this computer, also without the internet"));
   connect (install, &QAction::triggered, this, [] { EM_ASM ({ if (window.nestalisInstall) window.nestalisInstall (); }); });
   help->insertAction (whatsNewAction_, install);
   connect (help, &QMenu::aboutToShow, install,
            [install] { install->setVisible (EM_ASM_INT ({ return window.nestalisCanInstall && window.nestalisCanInstall () ? 1 : 0; }) != 0); });
   install->setVisible (false);
#endif

   // The heat button of the simulation bar is the heat-map action.
   heatButton_->setChecked (heatAction_->isChecked ());
   connect (heatButton_, &QToolButton::clicked, heatAction_, [this] (bool on) {
      if (heatAction_->isChecked () != on) {
         heatAction_->trigger ();
      }
   });
   connect (heatAction_, &QAction::toggled, heatButton_, &QToolButton::setChecked);

   // The chips of the Cut block follow the actions, both ways.
   const std::pair<QToolButton *, QAction *> pairs[] = {{routeChip_, routeAction_},     {remnantChip_, remnantAction_}, {markChip_, markAction_},
                                                        {bendChip_, markBendsAction_}, {commonChip_, commonAction_}, {skeletonChip_, skeletonAction_},
                                                        {shieldChip_, shieldAction_}};
   for (const auto &pair : pairs) {
      QToolButton *chip = pair.first; // not a structured binding: some compilers cannot capture those
      QAction *action = pair.second;
      chip->setChecked (action->isChecked ());
      chip->setToolTip (action->toolTip () + (action->shortcut ().isEmpty () ? QString () : QStringLiteral (" (%1)").arg (action->shortcut ().toString (QKeySequence::NativeText))));
      connect (action, &QAction::toggled, chip, [chip] (bool on) {
         const QSignalBlocker block (chip);
         chip->setChecked (on);
      });
      connect (chip, &QToolButton::toggled, action, [action, chip] (bool on) {
         if (action->isChecked () != on) {
            action->trigger (); // the action's own behaviour (the common-line question, for one)
         }
         const QSignalBlocker block (chip);
         chip->setChecked (action->isChecked ()); // the action may have said no
      });
   }

   // "Add" in the parts: every way of bringing parts in.
   addMenu_->addAction (openAction_);
   addMenu_->addAction (libraryAction_);
   addMenu_->addSeparator ();
   addMenu_->addAction (drawAction_);
   addMenu_->addAction (textAction_);
   addMenu_->addAction (imageAction_);
   addMenu_->addAction (bentAction_);
   addMenu_->addSeparator ();
   addMenu_->addAction (importListAction_);

   // Export, in the title of the result: the same as the ribbon.
   auto *exportsMenu = new QMenu (exportMenuButton_);
   for (QAction *a : {exportAction_, dxfAction_, static_cast<QAction *> (nullptr), gcodeAction_, quoteAction_, workshopAction_, labelsPdfAction_, csvAction_}) {
      if (a) {
         exportsMenu->addAction (a);
      } else {
         exportsMenu->addSeparator ();
      }
   }
   exportMenuButton_->setMenu (exportsMenu);
}

QString MainWindow::shortcutsText () const
{
   // Every menu action with a shortcut, by menu.
   QString html = T ("<style>td{padding:3px 10px 3px 0;} td.k{color:%1;font-weight:600;white-space:nowrap;} h4{margin:12px 0 4px 0;}</style>")
                        .arg (Theme::colors ().accent.name ());
   QList<QAction *> seen; // an action in two menus is listed once
   std::function<void (QMenu *, QStringList &)> walk = [&] (QMenu *menu, QStringList &rows) {
      for (QAction *a : menu->actions ()) {
         if (a->menu ()) {
            walk (a->menu (), rows);
         } else if (!a->shortcuts ().isEmpty () && !seen.contains (a)) {
            seen << a;
            QStringList keys;
            for (const QKeySequence &k : a->shortcuts ()) {
               keys << k.toString (QKeySequence::NativeText);
            }
            QString name = a->text ();
            name.remove (QRegularExpression (QStringLiteral ("&(?!&)")));
            name.remove (QChar (0x2026));
            rows << T ("<tr><td class='k' width='170'>%1</td><td>%2</td></tr>").arg (keys.join (T ("  or  ")).toHtmlEscaped (), name.toHtmlEscaped ());
         }
      }
   };
   for (QAction *top : menuBar ()->actions ()) {
      if (!top->menu ()) {
         continue;
      }
      QStringList rows;
      walk (top->menu (), rows);
      if (!rows.isEmpty ()) {
         QString title = top->text ();
         title.remove (QLatin1Char ('&'));
         html += T ("<h4>%1</h4><table>%2</table>").arg (title.toHtmlEscaped (), rows.join (QString ()));
      }
   }
   const char *view[][2] = {{"Wheel", "Zoom in or out"},
                            {"Drag the background", "Move the view"},
                            {"Double click on the background", "Fit to window"},
                            {"R  /  Shift+R", "Rotate the selected part (manual mode)"},
                            {"← ↑ → ↓", "Move the selected part 1 mm; with Shift 10 mm, with Ctrl 0.1 mm (manual mode)"},
                            {"Ctrl+Shift+← ↑ → ↓", "Push the selected part until it touches another one or the margin (manual mode)"},
                            {"Del", "Remove the selected part from the sheet"},
                            {"Esc", "Deselect; in Measure, clear the measurement and leave"}};
   const char *sim[][2] = {{"Space", "Pause / resume"},
                           {"+  /  −", "Double or half speed"},
                           {"1", "Real machine time"},
                           {"Esc", "Close the simulation"}};
   auto table = [] (const char *title, const char *(*rows)[2], size_t n) {
      QString h = T ("<h4>%1</h4><table>").arg (T (title));
      for (size_t i = 0; i < n; ++i) {
         h += T ("<tr><td class='k' width='170'>%1</td><td>%2</td></tr>").arg (T (rows[i][0]), T (rows[i][1]));
      }
      return h + T ("</table>");
   };
   html += table ("In the view", view, std::size (view));
   html += table ("In the simulation", sim, std::size (sim));
   return html;
}

void MainWindow::showShortcuts ()
{
   QDialog dialog (this);
   dialog.setWindowTitle (T ("Keyboard shortcuts"));
   dialog.setProperty ("helpTopic", QStringLiteral ("shortcuts"));
   auto *v = new QVBoxLayout (&dialog);
   auto *text = new QLabel (shortcutsText ());
   text->setTextFormat (Qt::RichText);
   text->setWordWrap (true);
   text->setAlignment (Qt::AlignTop | Qt::AlignLeft);
   auto *scroll = new QScrollArea;
   scroll->setWidget (text);
   scroll->setWidgetResizable (true);
   scroll->setFrameShape (QFrame::NoFrame);
   v->addWidget (scroll, 1);
   auto *buttons = new QDialogButtonBox (QDialogButtonBox::Close);
   buttons->button (QDialogButtonBox::Close)->setText (T ("Close"));
   connect (buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
   v->addWidget (buttons);
   dialog.resize (560, 640);
   dialog.exec ();
}

void MainWindow::showCommandPalette ()
{
   auto *palette = new CommandPalette (menuBar (), this);
   palette->setAttribute (Qt::WA_DeleteOnClose);
   palette->show ();
}

// ==================================================================================== work sheet

bool MainWindow::exportWorkSheet (const QString &path)
{
   updateCutPanel ();
   WorkSheet::Input in;
   in.layout = &layout_;
   in.plans = &cutPlans_;
   in.remnants = remnant_ ? remnantCuts () : std::vector<double> ();
   in.machine = machine_;
   in.params = effectiveCutParams ();
   const QuoteSettings quote = Quoting::loadSettings ();
   in.job = !projectPath_.isEmpty () ? QFileInfo (projectPath_).completeBaseName () : (!quote.job.isEmpty () ? quote.job : T ("Job"));
   in.material = T ("%1 · %2 mm").arg (quote.material.name, QLocale ().toString (quote.material.thickness, 'f', 1));
   in.job = jobInfo_.name.isEmpty () && projectPath_.isEmpty () && !quote.job.isEmpty () ? quote.job : jobName ();
   in.order = jobInfo_.order;
   in.customer = jobInfo_.customer;
   in.due = jobInfo_.due;
   in.notes = jobInfo_.notes;
   in.batch = jobInfo_.batch;
   // Which program the operator loads for each sheet.
   const nestalis::PostProcessor post = currentPost ();
   const auto named = namedPrograms (post);
   in.sheetPrograms.assign (static_cast<size_t> (layout_.sheetCount ()), named.size () == 1 ? named.front ().first : QString ());
   if (named.size () > 1) {
      size_t k = 0;
      for (size_t s = 0; s < cutPlans_.size () && s < in.sheetPrograms.size () && k < named.size (); ++s) {
         if (!cutPlans_[s].contours.empty ()) {
            in.sheetPrograms[s] = named[k++].first;
         }
      }
   }
   return WorkSheet::writePdf (path, in);
}

// ------------------------------------------------------------------------------ sheets cut

int MainWindow::sheetsCut () const
{
   int n = 0;
   for (size_t s = 0; s < cutSheets_.size () && static_cast<int> (s) < layout_.sheetCount (); ++s) {
      n += cutSheets_[s] ? 1 : 0;
   }
   return n;
}

void MainWindow::setSheetCut (int sheet, bool cut)
{
   if (sheet < 0 || sheet >= layout_.sheetCount ()) {
      return;
   }
   cutSheets_.resize (static_cast<size_t> (layout_.sheetCount ()), false);
   if (cutSheets_[static_cast<size_t> (sheet)] == cut) {
      return;
   }
   cutSheets_[static_cast<size_t> (sheet)] = cut;
   applyCutSheets (cut);
}

void MainWindow::setAllSheetsCut (bool cut)
{
   cutSheets_.assign (static_cast<size_t> (std::max (0, layout_.sheetCount ())), cut);
   if (!cut) {
      cutLogged_ = false;
   }
   applyCutSheets (cut);
}

bool MainWindow::markNextSheetCut ()
{
   cutSheets_.resize (static_cast<size_t> (std::max (0, layout_.sheetCount ())), false);
   for (size_t s = 0; s < cutSheets_.size (); ++s) {
      if (!cutSheets_[s]) {
         setSheetCut (static_cast<int> (s), true);
         view_->showSheet (static_cast<int> (std::min (s + 1, cutSheets_.size () - 1)));
         return true;
      }
   }
   return false;
}

void MainWindow::applyCutSheets (bool justMarked)
{
   const int sheets = layout_.sheetCount ();
   if (static_cast<int> (cutSheets_.size ()) > sheets) {
      cutSheets_.resize (static_cast<size_t> (std::max (0, sheets)));
   }
   view_->setCutSheets (cutSheets_);
   const int cut = sheetsCut ();
   int piecesCut = 0;
   for (const auto &it : layout_.items ()) {
      piecesCut += it.binIndex >= 0 && static_cast<size_t> (it.binIndex) < cutSheets_.size () && cutSheets_[static_cast<size_t> (it.binIndex)] ? 1 : 0;
   }
   if (statSheets_ && sheets > 0) {
      statSheets_->setText (cut > 0 ? T ("✓ %1 / %2").arg (cut).arg (sheets) : QString::number (sheets));
      statSheets_->setToolTip (cut > 0 ? T ("%1 of %2 sheets cut (%3 of %4 pieces)").arg (cut).arg (sheets).arg (piecesCut).arg (layout_.items ().size ())
                                       : QString ());
   }
   if (nextCutAction_) {
      nextCutAction_->setEnabled (sheets > 0 && cut < sheets);
      noneCutAction_->setEnabled (cut > 0);
   }
   if (justMarked && sheets > 0) {
      if (cut == sheets && !cutLogged_) {
         // The whole job is cut: into the log, as a program sent would be.
         JobLog::append (jobRecord (T ("Workshop"), T ("All sheets marked as cut")));
         cutLogged_ = true;
         statusBar ()->showMessage (T ("Job done: all %1 sheets cut. It is in the job log (Ctrl+Shift+J).").arg (sheets), 8000);
      } else {
         statusBar ()->showMessage (T ("%1 of %2 sheets cut · %3 of %4 pieces").arg (cut).arg (sheets).arg (piecesCut).arg (layout_.items ().size ()), 5000);
      }
   }
   updateWindowTitle ();
}

void MainWindow::showSheetMenu (int sheet, const QPoint &global)
{
   if (sheet < 0 || sheet >= layout_.sheetCount ()) {
      return;
   }
   QMenu menu (this);
   QAction *one = menu.addAction (T ("Sheet %1 cut").arg (sheet + 1));
   one->setCheckable (true);
   one->setChecked (static_cast<size_t> (sheet) < cutSheets_.size () && cutSheets_[static_cast<size_t> (sheet)]);
   connect (one, &QAction::toggled, this, [this, sheet] (bool on) { setSheetCut (sheet, on); });
   menu.addSeparator ();
   QAction *all = menu.addAction (T ("All sheets cut"));
   connect (all, &QAction::triggered, this, [this] { setAllSheetsCut (true); });
   all->setEnabled (sheetsCut () < layout_.sheetCount ());
   menu.addAction (noneCutAction_);
   menu.addSeparator ();
   menu.addAction (logAction_);
   menu.exec (global);
}

bool MainWindow::exportFlatPatterns (const QString &path)
{
   if (parts_.empty ()) {
      return false;
   }
   QFile file (path);
   if (!file.open (QIODevice::WriteOnly | QIODevice::Truncate)) {
      return false;
   }
   const std::string data = nestalis::flatPatternsDxf (parts_);
   return file.write (data.data (), static_cast<qint64> (data.size ())) == static_cast<qint64> (data.size ());
}

bool MainWindow::exportPartDrawings (const QString &path, int row)
{
   PartDrawings::Input in;
   if (row >= 0 && row < static_cast<int> (parts_.size ())) {
      in.parts.push_back (parts_[static_cast<size_t> (row)]);
   } else {
      in.parts = parts_;
   }
   if (in.parts.empty ()) {
      return false;
   }
   const QuoteSettings quote = Quoting::loadSettings ();
   in.job = jobName ();
   in.order = jobInfo_.order;
   in.customer = jobInfo_.customer;
   in.batch = jobInfo_.batch;
   in.material = quote.material.name;
   in.thickness = quote.material.thickness;
   in.density = quote.material.density;
   return PartDrawings::writePdf (path, in);
}

void MainWindow::showWhatsNewIfUpdated ()
{
   QString previous;
   if (Community::firstRunOfThisVersion (&previous) && !Community::changes (Community::version ()).isEmpty ()) {
      QTimer::singleShot (700, this, [this, previous] {
         // Everything since the version run before: an update may skip several.
         WhatsNewDialog dialog (this, Community::compareVersions (previous, Community::version ()) < 0 ? previous : QString ());
         dialog.exec ();
      });
   }
}

QString MainWindow::reportContext () const
{
   QStringList lines;
   lines << QStringLiteral ("Machine: %1 (post %2, kerf %3 mm)").arg (I18n::source (machine_.name), machine_.post).arg (machine_.params.kerf);
   lines << QStringLiteral ("Sheet %1 x %2 mm, margin %3, gap %4, rotations %5")
                  .arg (sheetWidth_->value ())
                  .arg (sheetHeight_->value ())
                  .arg (margin_->value ())
                  .arg (spacing_->value ())
                  .arg (rotations_->currentText ());
   int pieces = 0, marks = 0;
   for (const Part &p : parts_) {
      pieces += std::max (1, p.copies);
      marks += static_cast<int> (p.marks.size ());
   }
   lines << QStringLiteral ("Parts: %1 kinds, %2 pieces, %3 marked lines; placed %4 on %5 sheets")
                  .arg (parts_.size ())
                  .arg (pieces)
                  .arg (marks)
                  .arg (layout_.items ().size ())
                  .arg (layout_.sheetCount ());
   return lines.join (QLatin1Char ('\n'));
}

bool MainWindow::exportBendSheet (const QString &path)
{
   BendSheet::Input in;
   const QuoteSettings quote = Quoting::loadSettings ();
   for (const Part &p : parts_) {
      in.parts.push_back ({p, std::max (1, p.copies)});
   }
   in.job = jobInfo_.name.isEmpty () && projectPath_.isEmpty () && !quote.job.isEmpty () ? quote.job : jobName ();
   in.material = T ("%1 · %2 mm").arg (quote.material.name, QLocale ().toString (quote.material.thickness, 'f', 1));
   in.thickness = quote.material.thickness;
   in.press = PressBrakeSettings::load ();
   in.order = jobInfo_.order;
   in.customer = jobInfo_.customer;
   return BendSheet::writePdf (path, in);
}

bool MainWindow::exportLabels (const QString &path, bool perPiece)
{
   Labels::Input in;
   in.layout = &layout_;
   in.perPiece = perPiece;
   const QuoteSettings quote = Quoting::loadSettings ();
   in.job = !projectPath_.isEmpty () ? QFileInfo (projectPath_).completeBaseName () : (!quote.job.isEmpty () ? quote.job : T ("Job"));
   if (!jobInfo_.name.isEmpty ()) {
      in.job = jobInfo_.name;
   }
   if (!jobInfo_.order.isEmpty () || !jobInfo_.customer.isEmpty ()) {
      // On a label the work order and the customer say whose part it is.
      QStringList parts;
      if (!jobInfo_.order.isEmpty ()) {
         parts << T ("WO %1").arg (jobInfo_.order);
      }
      parts << (jobInfo_.customer.isEmpty () ? in.job : jobInfo_.customer);
      in.job = parts.join (T (" · "));
   }
   in.material = T ("%1 · %2 mm").arg (quote.material.name, QLocale ().toString (quote.material.thickness, 'f', 1));
   if (!jobInfo_.batch.isEmpty ()) {
      in.material += T (" · heat %1").arg (jobInfo_.batch); // the part traced to its sheet
   }
   return Labels::writePdf (path, in);
}

// ==================================================================================== autosave

QString MainWindow::recoveryPath ()
{
   const QString dir = QStandardPaths::writableLocation (QStandardPaths::AppDataLocation);
   QDir ().mkpath (dir);
   return dir + QStringLiteral ("/recuperacion.nestalis");
}

void MainWindow::setAutosaveEnabled (bool on)
{
   on ? autosaveTimer_->start () : autosaveTimer_->stop ();
}

void MainWindow::autosave ()
{
   if (job_ || !isModified () || (parts_.empty () && layout_.items ().empty ())) {
      return;
   }
   if (Project::writeFile (recoveryPath (), projectData ())) {
      QSettings settings;
      settings.setValue (QStringLiteral ("recuperacion/proyecto"), projectPath_);
      settings.setValue (QStringLiteral ("recuperacion/fecha"), QDateTime::currentDateTime ());
   }
}

void MainWindow::discardRecovery ()
{
   QFile::remove (recoveryPath ());
   QSettings ().remove (QStringLiteral ("recuperacion"));
}

bool MainWindow::recover ()
{
   if (!QFileInfo::exists (recoveryPath ())) {
      return false;
   }
   return loadProject (recoveryPath (), true);
}

void MainWindow::checkRecovery ()
{
   if (!QFileInfo::exists (recoveryPath ())) {
      return;
   }
   ProjectData d;
   if (!Project::readFile (recoveryPath (), d)) {
      discardRecovery ();
      return;
   }
   QSettings settings;
   const QDateTime when = settings.value (QStringLiteral ("recuperacion/fecha")).toDateTime ();
   const QString name = settings.value (QStringLiteral ("recuperacion/proyecto")).toString ();
   int units = 0;
   for (const Part &p : d.parts) {
      units += p.copies;
   }
   QMessageBox ask (QMessageBox::Question, T ("Recover work"),
                    T ("Nestalis did not close properly last time. There is an automatic copy of your "
                       "work%1%2: %3 part types, %4 units, %5 placed.\n\nDo you want to recover it?")
                          .arg (name.isEmpty () ? QString () : T (" in “%1”").arg (QFileInfo (name).fileName ()))
                          .arg (when.isValid () ? T (" (of the %1)").arg (QLocale ().toString (when, QLocale::ShortFormat)) : QString ())
                          .arg (d.parts.size ())
                          .arg (units)
                          .arg (d.layout.items.size ()),
                    QMessageBox::NoButton, this);
   QPushButton *yes = ask.addButton (T ("Recover"), QMessageBox::AcceptRole);
   ask.addButton (T ("Discard"), QMessageBox::DestructiveRole);
   ask.setDefaultButton (yes);
   ask.exec ();
   if (ask.clickedButton () == yes) {
      recover ();
   } else {
      discardRecovery ();
   }
}

// ==================================================================================== CSV

bool MainWindow::exportCsv (const QString &path)
{
   updateCutPanel ();
   const QuoteSettings settings = Quoting::loadSettings ();
   const Quote quote = Quoting::compute (layout_, cutPlans_, cutItems_, effectiveCutParams (), settings);
   const std::vector<int> numbers = Labels::partNumbers (layout_);
   const QLocale loc;
   const bool comma = loc.decimalPoint () == QLatin1Char (',');
   const QString sep = comma ? QStringLiteral (";") : QStringLiteral (",");
   auto field = [&] (QString text) {
      if (text.contains (sep) || text.contains (QLatin1Char ('"')) || text.contains (QLatin1Char ('\n'))) {
         text.replace (QStringLiteral ("\""), QStringLiteral ("\"\""));
         text = QLatin1Char ('"') + text + QLatin1Char ('"');
      }
      return text;
   };
   auto num = [&] (double v, int decimals) {
      QString s = QString::number (v, 'f', decimals);
      return comma ? s.replace (QLatin1Char ('.'), QLatin1Char (',')) : s;
   };
   QStringList rows;
   rows << QStringList {T ("No."), T ("Part"), T ("Ordered"), T ("Placed"), T ("Width (mm)"), T ("Height (mm)"), T ("Area (cm²)"),
                        T ("Weight/unit (kg)"), T ("Material/unit (€)"), T ("Cut/unit (€)"), T ("Price/unit (€)"), T ("Total (€)"), T ("Sheets")}
                 .join (sep);
   for (const QuoteLine &l : quote.lines) {
      if (l.part < 0 || static_cast<size_t> (l.part) >= layout_.parts ().size ()) {
         continue;
      }
      const Part &part = layout_.parts ()[static_cast<size_t> (l.part)];
      int requested = 0;
      for (const Part &p : parts_) {
         if (p.id == part.id) {
            requested = p.copies;
         }
      }
      QStringList sheets;
      for (const SolutionItem &it : layout_.items ()) {
         if (it.partIndex == l.part && !sheets.contains (QString::number (it.binIndex + 1))) {
            sheets << QString::number (it.binIndex + 1);
         }
      }
      const Box b = Geometry::boundingBox (part.shape.outer);
      rows << QStringList {QString::number (numbers[static_cast<size_t> (l.part)]),
                           field (QString::fromStdString (part.id)),
                           QString::number (requested),
                           QString::number (l.quantity),
                           num ((b.max_x - b.min_x) / kScale, 1),
                           num ((b.max_y - b.min_y) / kScale, 1),
                           num (static_cast<double> (Geometry::area (part.shape)) / (kScale * kScale) / 100.0, 2),
                           num (l.unitKg, 3),
                           num (l.unitMaterial, 2),
                           num (l.unitMachine, 2),
                           num (l.unitPrice, 2),
                           num (l.total, 2),
                           field (sheets.join (QStringLiteral (", ")))}
                 .join (sep);
   }
   rows << QString ();
   rows << QStringList {QString (), T ("Total"), QString (), QString::number (layout_.items ().size ()), QString (), QString (), QString (),
                        num (quote.partsKg, 3), num (quote.materialCost, 2), num (quote.machineCost, 2), QString (), num (quote.total, 2),
                        QString::number (quote.sheets)}
                 .join (sep);
   rows << QStringList {QString (), T ("Material"), field (T ("%1, %2 mm").arg (settings.material.name).arg (num (settings.material.thickness, 1)))}.join (sep);
   rows << QStringList {QString (), T ("Machine"), field (machine_.name)}.join (sep);
   rows << QStringList {QString (), T ("Machine time (min)"), num (quote.machineSeconds / 60.0, 1)}.join (sep);
   if (quote.bends > 0) {
      rows << QStringList {QString (), T ("Bends"), QString::number (quote.bends), num (quote.bendingCost, 2)}.join (sep);
   }
   QFile file (path);
   if (!file.open (QIODevice::WriteOnly | QIODevice::Truncate)) {
      return false;
   }
   // With the byte order mark, Excel reads the accents right.
   const QByteArray data = QByteArrayLiteral ("\xEF\xBB\xBF") + rows.join (QStringLiteral ("\r\n")).toUtf8 () + QByteArrayLiteral ("\r\n");
   return file.write (data) == data.size ();
}

// ==================================================================================== projects

ProjectData MainWindow::projectData () const
{
   ProjectData d;
   d.parts = parts_;
   d.sheetWidth = sheetWidth_->value ();
   d.sheetHeight = sheetHeight_->value ();
   d.margin = margin_->value ();
   d.spacing = spacing_->value ();
   d.zones = zones_;
   d.rotations = rotations_->currentIndex ();
   d.optimiseSeconds = optimise_->value ();
   d.manual = manualMode_;
   d.layout = layout_.snapshot ();
   d.fromNest = fromNest_;
   d.editedByHand = editedByHand_;
   d.nestCancelled = nestCancelled_;
   d.nestSignature = nestSignature_;
   d.machine = machine_;
   d.remnant = remnant_;
   d.skeleton = skeleton_ ? skeletonStep_ : 0.0;
   d.mark = mark_;
   d.cutOrder = cutOrder ();
   d.commonLine = commonLine_;
   d.headShield = headShield_;
   d.job = jobInfo_;
   {
      const QuoteSettings quote = Quoting::loadSettings ();
      d.material = quote.material.name;
      d.thickness = quote.material.thickness;
      d.density = quote.material.density;
      d.pricePerKg = quote.material.pricePerKg;
   }
   for (size_t s = 0; s < cutSheets_.size () && static_cast<int> (s) < layout_.sheetCount (); ++s) {
      if (cutSheets_[s]) {
         d.cutSheets.push_back (static_cast<int> (s));
      }
   }
   return d;
}

QByteArray MainWindow::contentHash () const
{
   return QCryptographicHash::hash (Project::toJson (projectData ()), QCryptographicHash::Sha1);
}

bool MainWindow::isModified () const
{
   return contentHash () != savedHash_;
}

void MainWindow::updateWindowTitle ()
{
   if (savedHash_.isEmpty ()) {
      return; // still being built
   }
   const QString name = projectPath_.isEmpty () ? T ("Untitled") : QFileInfo (projectPath_).fileName ();
   setWindowTitle (T ("%1%2 — Nestalis").arg (name, isModified () ? T (" •") : QString ()));
#ifdef __EMSCRIPTEN__
   // In a web browser: the tab shows the project, and closing it warns while there are changes
   // not saved (see apps/web/nestalis.html).
   EM_ASM ({ document.title = UTF8ToString ($0); window.nestalisModified = !!$1; }, windowTitle ().toUtf8 ().constData (), isModified () ? 1 : 0);
#endif
}

void MainWindow::addRecent (const QString &path)
{
   QSettings settings;
   QStringList recent = settings.value (QStringLiteral ("recientes")).toStringList ();
   const QString full = QFileInfo (path).absoluteFilePath ();
   recent.removeAll (full);
   recent.prepend (full);
   while (recent.size () > 10) {
      recent.removeLast ();
   }
   settings.setValue (QStringLiteral ("recientes"), recent);
}

void MainWindow::fillRecentMenu ()
{
   recentMenu_->clear ();
   const QStringList recent = QSettings ().value (QStringLiteral ("recientes")).toStringList ();
   int n = 0;
   for (const QString &path : recent) {
      const QFileInfo info (path);
      const QString icon = path.endsWith (QLatin1String (".nestalis"), Qt::CaseInsensitive) ? QStringLiteral ("doc") : QStringLiteral ("open");
      QAction *a = recentMenu_->addAction (Theme::icon (icon), T ("&%1  %2").arg (++n % 10).arg (info.fileName ()), this, [this, path] {
         if (!QFileInfo::exists (path)) {
            QSettings settings;
            QStringList list = settings.value (QStringLiteral ("recientes")).toStringList ();
            list.removeAll (path);
            settings.setValue (QStringLiteral ("recientes"), list);
            QMessageBox::information (this, T ("Nestalis"), T ("The file no longer exists:\n%1").arg (path));
            return;
         }
         loadSvgFile (path);
      });
      a->setToolTip (path);
      a->setStatusTip (path);
   }
   if (recent.isEmpty ()) {
      recentMenu_->addAction (T ("(none)"))->setEnabled (false);
   } else {
      recentMenu_->addSeparator ();
      recentMenu_->addAction (T ("Clear the list"), this, [] { QSettings ().remove (QStringLiteral ("recientes")); });
   }
}

bool MainWindow::saveProject (const QString &path)
{
   if (!Project::writeFile (path, projectData ())) {
      return false;
   }
   projectPath_ = path;
   savedHash_ = contentHash ();
   addRecent (path);
   discardRecovery ();
   updateWindowTitle ();
   return true;
}

bool MainWindow::onSaveProject (bool askPath)
{
   if (job_) {
      return false;
   }
   QString path = projectPath_;
   const bool askedWhere = askPath || path.isEmpty ();
   if (askedWhere) {
      const QString suggestion = path.isEmpty () ? T ("project.nestalis") : path;
      path = FileDialogs::getSaveFileName (this, T ("Save project"), suggestion, T ("Nestalis project (*.nestalis)"));
      if (path.isEmpty ()) {
         return false;
      }
      if (!path.endsWith (QLatin1String (".nestalis"), Qt::CaseInsensitive)) {
         path += QLatin1String (".nestalis");
      }
   }
   if (!saveProject (path)) {
      QMessageBox::warning (this, T ("Nestalis"), T ("Could not save the project:\n%1").arg (path));
      return false;
   }
   if (!askedWhere) {
      FileDialogs::saved (path); // in a web browser, downloaded again (on the desktop, nothing)
   }
   statusBar ()->showMessage (T ("Project saved in %1").arg (FileDialogs::shown (path)), 6000);
   return true;
}

bool MainWindow::maybeSave ()
{
   if (!isModified () || (parts_.empty () && layout_.items ().empty ())) {
      return true;
   }
   const auto answer = QMessageBox::question (this, T ("Nestalis"), T ("The project has unsaved changes. Save them?"),
                                              QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel, QMessageBox::Save);
   if (answer == QMessageBox::Cancel) {
      return false;
   }
   return answer == QMessageBox::Discard || onSaveProject (false);
}

void MainWindow::closeEvent (QCloseEvent *event)
{
   if (job_ || !maybeSave ()) {
      event->ignore ();
      return;
   }
   discardRecovery (); // a clean exit: nothing to recover next time
   QMainWindow::closeEvent (event);
}

bool MainWindow::newProject (bool force)
{
   if (job_ || (!force && !maybeSave ())) {
      return false;
   }
   stopSimulation ();
   parts_.clear ();
   zones_.clear ();
   refreshParts ();
   layout_.reset ({}, currentBin (), toInternal (spacing_->value ()), toInternal (margin_->value ()), nullptr);
   fromNest_ = editedByHand_ = nestCancelled_ = false;
   nestSignature_.clear ();
   jobInfo_ = JobInfo ();
   cutSheets_.clear ();
   cutLogged_ = false;
   undo_.clear ();
   redo_.clear ();
   haveCurrent_ = false;
   view_->refresh (true);
   setManualMode (false);
   updateViewHeader ();
   updateResultPanel ();
   updateSelectionTools ();
   updateCutPanel ();
   recordState ();
   projectPath_.clear ();
   savedHash_ = contentHash ();
   discardRecovery ();
   updateWindowTitle ();
   updateUndoActions ();
   return true;
}

bool MainWindow::openProject (const QString &path)
{
   return loadProject (path, false);
}

bool MainWindow::loadProject (const QString &path, bool recovered)
{
   if (job_ || (!recovered && !maybeSave ())) {
      return false;
   }
   ProjectData d;
   QString error;
   if (!Project::readFile (path, d, &error)) {
      QMessageBox::warning (this, T ("Nestalis"), T ("Could not open the project:\n%1\n\n%2").arg (path, error));
      return false;
   }
   stopSimulation ();
   restoring_ = true;
   parts_ = d.parts;
   {
      const QSignalBlocker a (sheetWidth_), b (sheetHeight_), c (margin_), e (spacing_), f (rotations_), g (optimise_);
      sheetWidth_->setValue (d.sheetWidth);
      sheetHeight_->setValue (d.sheetHeight);
      margin_->setValue (d.margin);
      spacing_->setValue (d.spacing);
      zones_ = d.zones;
      rotations_->setCurrentIndex (std::clamp (d.rotations, 0, rotations_->count () - 1));
      optimise_->setValue (d.optimiseSeconds);
   }
   syncSheetFormat ();
   layout_.restore (d.layout);
   fromNest_ = d.fromNest;
   editedByHand_ = d.editedByHand;
   nestCancelled_ = d.nestCancelled;
   nestSignature_ = d.nestSignature;
   refreshParts ();
   restoring_ = false;
   {
      // The machine's folder belongs to this computer: a project from another one that names a
      // folder not here keeps the one in use.
      const QString folder = machine_.folder;
      machine_ = d.machine;
      if (machine_.folder.isEmpty () || !QFileInfo (machine_.folder).isDir ()) {
         machine_.folder = folder;
      }
   }
   jobInfo_ = d.job;
   if (!d.material.isEmpty ()) {
      // The job's material comes with it: the quote, the documents and the cutting table follow.
      QuoteSettings quote = Quoting::loadSettings ();
      quote.material.name = d.material;
      quote.material.thickness = d.thickness;
      if (d.density > 0) {
         quote.material.density = d.density;
      }
      if (d.pricePerKg > 0) {
         quote.material.pricePerKg = d.pricePerKg;
      }
      Quoting::saveSettings (quote);
   }
   showMaterial ();
   applyCutTable ();
   cutSheets_.clear ();
   for (int s : d.cutSheets) {
      if (s >= 0 && s < 100000) {
         cutSheets_.resize (std::max (cutSheets_.size (), static_cast<size_t> (s) + 1), false);
         cutSheets_[static_cast<size_t> (s)] = true;
      }
   }
   cutLogged_ = false; // decided once the placement is back (below)
   view_->setMachineKind (static_cast<int> (machine_.kind));
   remnant_ = d.remnant;
   if (remnantAction_) {
      remnantAction_->setChecked (remnant_);
   }
   setSkeletonCut (d.skeleton > 0.0, d.skeleton);
   mark_ = d.mark;
   if (markAction_) {
      markAction_->setChecked (mark_);
   }
   {
      const QSignalBlocker block (cutOrder_);
      cutOrder_->setCurrentIndex (std::clamp (d.cutOrder, 0, 2));
   }
   commonLine_ = d.commonLine;
   if (commonAction_) {
      commonAction_->setChecked (commonLine_);
   }
   headShield_ = d.headShield;
   if (shieldAction_) {
      shieldAction_->setChecked (headShield_);
   }
   setManualMode (d.manual);
   view_->refresh (true);
   undo_.clear ();
   redo_.clear ();
   haveCurrent_ = false;
   updateViewHeader ();
   updateResultPanel ();
   updateSelectionTools ();
   updateCutPanel ();
   recordState ();
   updateUndoActions ();
   // A job saved with all its sheets cut was logged then.
   cutLogged_ = layout_.sheetCount () > 0 && sheetsCut () == layout_.sheetCount ();
   if (recovered) {
      // Back under its own name (or none), with its changes still unsaved.
      projectPath_ = QSettings ().value (QStringLiteral ("recuperacion/proyecto")).toString ();
      savedHash_ = QByteArrayLiteral ("recuperado");
      updateWindowTitle ();
      statusBar ()->showMessage (T ("Work recovered. Save it to keep it."), 8000);
      return true;
   }
   projectPath_ = path;
   savedHash_ = contentHash ();
   addRecent (path);
   discardRecovery ();
   updateWindowTitle ();
   if (d.layoutLost) {
      // The list was saved; the placement was not readable.
      statusBar ()->showMessage (T ("Project opened: %1. Its placement was damaged: the part list has been recovered; "
                                    "nest again.")
                                       .arg (QFileInfo (path).fileName ()),
                                 15000);
   } else {
      statusBar ()->showMessage (T ("Project opened: %1").arg (QFileInfo (path).fileName ()), 6000);
   }
   return true;
}

// ==================================================================================== undo

MainWindow::UndoState MainWindow::captureState () const
{
   return UndoState {layout_.snapshot (), fromNest_, editedByHand_, nestCancelled_, nestSignature_, parts_};
}

namespace
{
/// The same list: names, quantities, rotations and outlines.
bool sameParts (const std::vector<Part> &a, const std::vector<Part> &b)
{
   if (a.size () != b.size ()) {
      return false;
   }
   auto sameRing = [] (const Ring &x, const Ring &y) {
      return x.size () == y.size () && std::equal (x.begin (), x.end (), y.begin (), [] (const Point &p, const Point &q) { return p.x == q.x && p.y == q.y; });
   };
   for (size_t i = 0; i < a.size (); ++i) {
      const Part &p = a[i], &q = b[i];
      if (p.id != q.id || p.copies != q.copies || p.rotations != q.rotations || !sameRing (p.shape.outer, q.shape.outer)
          || p.shape.holes.size () != q.shape.holes.size ()) {
         return false;
      }
      for (size_t h = 0; h < p.shape.holes.size (); ++h) {
         if (!sameRing (p.shape.holes[h], q.shape.holes[h])) {
            return false;
         }
      }
   }
   return true;
}
} // namespace

void MainWindow::recordState ()
{
   if (restoring_ || job_) {
      return; // while nesting, only the result counts (recorded when it finishes)
   }
   UndoState now = captureState ();
   if (!haveCurrent_) {
      current_ = std::move (now);
      haveCurrent_ = true;
      updateUndoActions ();
      return;
   }
   if (ManualLayout::same (now.layout, current_.layout) && sameParts (now.parts, current_.parts)) {
      current_ = std::move (now); // same layout and list; only flags may differ
      return;
   }
   undo_.push_back (std::move (current_));
   if (undo_.size () > 100) {
      undo_.erase (undo_.begin ());
   }
   redo_.clear ();
   current_ = std::move (now);
   updateUndoActions ();
}

void MainWindow::applyState (const UndoState &state)
{
   restoring_ = true;
   stopSimulation ();
   layout_.restore (state.layout);
   fromNest_ = state.fromNest;
   editedByHand_ = state.editedByHand;
   nestCancelled_ = state.nestCancelled;
   nestSignature_ = state.nestSignature;
   if (!sameParts (parts_, state.parts)) {
      parts_ = state.parts;
      refreshParts ();
   }
   // The sheet fields show the restored sheet.
   const Box box = Geometry::boundingBox (state.layout.bin.boundary.outer);
   const std::pair<QDoubleSpinBox *, double> fields[] = {{sheetWidth_, (box.max_x - box.min_x) / kScale},
                                                         {sheetHeight_, (box.max_y - box.min_y) / kScale},
                                                         {margin_, state.layout.margin / kScale},
                                                         {spacing_, state.layout.spacing / kScale}};
   for (const auto &f : fields) {
      const QSignalBlocker block (f.first);
      f.first->setValue (f.second);
   }
   syncSheetFormat ();
   view_->refresh ();
   updateViewHeader ();
   updateResultPanel ();
   updateSelectionTools ();
   restoring_ = false;
}

void MainWindow::undo ()
{
   if (undo_.empty () || job_) {
      return;
   }
   redo_.push_back (current_);
   current_ = undo_.back ();
   undo_.pop_back ();
   applyState (current_);
   updateUndoActions ();
   statusBar ()->showMessage (T ("Undone"), 2500);
}

void MainWindow::redo ()
{
   if (redo_.empty () || job_) {
      return;
   }
   undo_.push_back (current_);
   current_ = redo_.back ();
   redo_.pop_back ();
   applyState (current_);
   updateUndoActions ();
   statusBar ()->showMessage (T ("Redone"), 2500);
}

void MainWindow::updateUndoActions ()
{
   const bool idle = !job_;
   if (undoAction_) {
      undoAction_->setEnabled (idle && !undo_.empty ());
      redoAction_->setEnabled (idle && !redo_.empty ());
   }
   if (undoButton_) {
      undoButton_->setEnabled (idle && !undo_.empty ());
      redoButton_->setEnabled (idle && !redo_.empty ());
   }
}

// ==================================================================================== labels, DXF, quote

void MainWindow::setLabelsVisible (bool on)
{
   view_->setLabelsVisible (on);
   {
      const QSignalBlocker block (labelsButton_);
      labelsButton_->setChecked (on);
   }
   if (labelsAction_) {
      labelsAction_->setChecked (on);
   }
}

bool MainWindow::exportDxf (const QString &path)
{
   if (layout_.items ().empty ()) {
      return false;
   }
   const Box box = layout_.sheetBox ();
   const double w = (box.max_x - box.min_x) / kScale, h = (box.max_y - box.min_y) / kScale;
   const double gap = std::max (20.0, 0.1 * w);
   DxfWriter dxf;
   dxf.addLayer ("SHEETS", 8);
   dxf.addLayer ("MARGIN", 9);
   dxf.addLayer ("PARTS", 7);
   dxf.addLayer ("HOLES", 4);
   dxf.addLayer ("LABELS", 3);
   const std::vector<double> remnants = remnant_ ? remnantCuts () : std::vector<double> ();
   if (!remnants.empty ()) {
      dxf.addLayer ("REMNANT", 3);
   }
   // Bend lines on the layer of their angle (BEND_UP_90, BEND_DOWN_45), marking ones on MARK: read back as such.
   {
      std::vector<std::string> bendLayers;
      for (const Part &p : layout_.parts ()) {
         for (size_t k = 0; k < p.marks.size (); ++k) {
            const std::string name = nestalis::bendLayerName (p.bendAngle (k));
            if (std::find (bendLayers.begin (), bendLayers.end (), name) == bendLayers.end ()) {
               bendLayers.push_back (name);
               dxf.addLayer (name, p.bendAngle (k) > 0.0 ? 1 : p.bendAngle (k) < 0.0 ? 5 : 2);
            }
         }
      }
   }
   // Sheets side by side along X; Y up, as in CAD.
   auto pts = [&] (const Ring &ring, double ox, i64 tx, i64 ty) {
      std::vector<std::pair<double, double>> out;
      for (size_t i = 0; i < ring.size (); ++i) {
         if (i + 1 == ring.size () && ring.size () > 1 && ring[i] == ring.front ()) {
            break;
         }
         out.emplace_back (ox + (ring[i].x + tx - box.min_x) / kScale, h - (ring[i].y + ty - box.min_y) / kScale);
      }
      return out;
   };
   const double m = layout_.margin () / kScale;
   for (int s = 0; s < layout_.sheetCount (); ++s) {
      const double ox = s * (w + gap);
      dxf.addPolyline ("SHEETS", {{ox, 0}, {ox + w, 0}, {ox + w, h}, {ox, h}});
      if (m > 0.0) {
         dxf.addPolyline ("MARGIN", {{ox + m, m}, {ox + w - m, m}, {ox + w - m, h - m}, {ox + m, h - m}});
      }
      dxf.addText ("LABELS", ox, h + 0.02 * h, std::max (5.0, 0.025 * h), T ("Sheet %1").arg (s + 1).toStdString ());
      if (static_cast<size_t> (s) < remnants.size () && remnants[static_cast<size_t> (s)] >= 0.0) {
         const double x = ox + remnants[static_cast<size_t> (s)] - box.min_x / kScale;
         dxf.addPolyline ("REMNANT", {{x, 0}, {x, h}}, false);
         dxf.addText ("REMNANT", x + 0.02 * h, h * 0.5, std::max (4.0, 0.02 * h),
                      T ("Remnant %1 x %2").arg (ox + w - x, 0, 'f', 0).arg (h, 0, 'f', 0).toStdString ());
      }
   }
   std::map<std::pair<int, long>, LabelSpot> spots;
   for (const SolutionItem &it : layout_.items ()) {
      if (it.binIndex < 0 || it.binIndex >= layout_.sheetCount ()) {
         continue;
      }
      const double ox = it.binIndex * (w + gap);
      const Polygon &shape = layout_.shape (it.partIndex, it.rotationDeg);
      dxf.addPolyline ("PARTS", pts (shape.outer, ox, it.tx, it.ty));
      for (const Ring &hole : shape.holes) {
         dxf.addPolyline ("HOLES", pts (hole, ox, it.tx, it.ty));
      }
      {
         const Part &part = layout_.parts ()[static_cast<size_t> (it.partIndex)];
         const std::vector<Ring> marks = layout_.marks (it.partIndex, it.rotationDeg);
         for (size_t k = 0; k < marks.size (); ++k) {
            const Ring &mk = marks[k];
            dxf.addPolyline (nestalis::bendLayerName (part.bendAngle (k)), pts (mk, ox, it.tx, it.ty), mk.size () > 2 && mk.front () == mk.back ());
         }
      }
      const auto key = std::make_pair (it.partIndex, std::lround (it.rotationDeg * 1000.0));
      auto found = spots.find (key);
      if (found == spots.end ()) {
         found = spots.emplace (key, PartLabel::spot (shape)).first;
      }
      const QString name = QString::fromStdString (layout_.parts ()[static_cast<size_t> (it.partIndex)].id);
      const double th = PartLabel::fitHeight (found->second, name, 1.0);
      if (th > 0.0) {
         // TEXT is anchored at its bottom-left corner: move it so that the text sits on the spot.
         const double tx = ox + found->second.center.x () + (it.tx - box.min_x) / kScale - 0.3 * th * name.size ();
         const double ty = h - (found->second.center.y () + (it.ty - box.min_y) / kScale) - 0.5 * th;
         dxf.addText ("LABELS", tx, ty, th, name.toStdString ());
      }
   }
   QFile file (path);
   if (!file.open (QIODevice::WriteOnly | QIODevice::Truncate)) {
      return false;
   }
   const std::string data = dxf.str ();
   return file.write (data.data (), static_cast<qint64> (data.size ())) == static_cast<qint64> (data.size ());
}

void MainWindow::onExportDxf ()
{
   if (layout_.items ().empty ()) {
      return;
   }
   QSettings settings;
   const QString last = settings.value (QStringLiteral ("export/lastDxf"), T ("nesting.dxf")).toString ();
   const QString path = FileDialogs::getSaveFileName (this, T ("Export result"), last, T ("DXF drawing (*.dxf)"));
   if (path.isEmpty ()) {
      return;
   }
   settings.setValue (QStringLiteral ("export/lastDxf"), path);
   if (exportDxf (path)) {
      statusBar ()->showMessage (T ("DXF saved in %1 (layers SHEETS, MARGIN, PARTS, HOLES and LABELS)").arg (FileDialogs::shown (path)), 8000);
   } else {
      QMessageBox::warning (this, T ("Nestalis"), T ("Could not write the file:\n%1").arg (path));
   }
}

void MainWindow::onQuote ()
{
   updateCutPanel ();
   if (layout_.items ().empty ()) {
      statusBar ()->showMessage (T ("Place parts on the sheet to make the quote"), 5000);
      return;
   }
   QuoteDialog dialog (layout_, cutPlans_, cutItems_, machine_, effectiveCutParams (), this);
   dialog.exec ();
   updatePartFlags (); // the material (its thickness) may have changed
   showMaterial ();
   applyCutTable ();
}

bool MainWindow::exportQuotePdf (const QString &path)
{
   updateCutPanel ();
   if (layout_.items ().empty ()) {
      return false;
   }
   const QuoteSettings settings = Quoting::loadSettings ();
   const Quote quote = Quoting::compute (layout_, cutPlans_, cutItems_, effectiveCutParams (), settings);
   return Quoting::writePdf (path, layout_, quote, settings, machine_, cutPlans_);
}

void MainWindow::dragEnterEvent (QDragEnterEvent *event)
{
   if (event->mimeData ()->hasUrls () && !job_) {
      for (const QUrl &url : event->mimeData ()->urls ()) {
         const QString f = url.toLocalFile ();
         if (f.endsWith (QLatin1String (".svg"), Qt::CaseInsensitive) || f.endsWith (QLatin1String (".dxf"), Qt::CaseInsensitive) ||
             f.endsWith (QLatin1String (".nestalis"), Qt::CaseInsensitive) || isCncProgram (f)) {
            event->acceptProposedAction ();
            return;
         }
      }
   }
   QMainWindow::dragEnterEvent (event);
}

void MainWindow::dropEvent (QDropEvent *event)
{
   if (!event->mimeData ()->hasUrls () || job_) {
      QMainWindow::dropEvent (event);
      return;
   }
   for (const QUrl &url : event->mimeData ()->urls ()) {
      const QString f = url.toLocalFile ();
      if (f.endsWith (QLatin1String (".svg"), Qt::CaseInsensitive) || f.endsWith (QLatin1String (".dxf"), Qt::CaseInsensitive) ||
          f.endsWith (QLatin1String (".nestalis"), Qt::CaseInsensitive) || isCncProgram (f)) {
         loadSvgFile (f);
      }
   }
   event->acceptProposedAction ();
}

// ==================================================================================== export

void MainWindow::onExport ()
{
   if (layout_.items ().empty ()) {
      return;
   }
   const QString path = FileDialogs::getSaveFileName (this, T ("Export result"), T ("nesting.svg"), T ("SVG drawing (*.svg)"));
   if (path.isEmpty ()) {
      return;
   }
   if (exportSvg (path)) {
      statusBar ()->showMessage (T ("Result saved in %1").arg (FileDialogs::shown (path)), 6000);
   } else {
      QMessageBox::warning (this, T ("Nestalis"), T ("Could not write the file:\n%1").arg (path));
   }
}

bool MainWindow::exportSvg (const QString &path)
{
   if (layout_.items ().empty ()) {
      return false;
   }
   QFile file (path);
   if (!file.open (QIODevice::WriteOnly | QIODevice::Truncate)) {
      return false;
   }
   const Solution solution = layout_.solution ();
   const std::vector<Part> &parts = layout_.parts ();
   const Bin &bin = layout_.bin ();

   const Box box = Geometry::boundingBox (bin.boundary.outer);
   const double w = (box.max_x - box.min_x) / kScale, h = (box.max_y - box.min_y) / kScale;
   const double gap = 0.05 * w;
   const int sheets = std::max (1, solution.binsUsed);
   const double totalW = sheets * w + (sheets - 1) * gap;

   auto ringData = [] (const Ring &ring, QString &d) {
      if (ring.size () < 3) {
         return;
      }
      for (size_t i = 0; i < ring.size (); ++i) {
         if (i + 1 == ring.size () && ring[i] == ring[0]) {
            break;
         }
         d += (i == 0 ? QStringLiteral ("M ") : QStringLiteral (" L ")) + QString::number (ring[i].x / kScale, 'f', 4)
              + QLatin1Char (' ') + QString::number (ring[i].y / kScale, 'f', 4);
      }
      d += QStringLiteral (" Z ");
   };
   auto pathData = [&] (const Polygon &polygon) {
      QString d;
      ringData (polygon.outer, d);
      for (const auto &hole : polygon.holes) {
         ringData (hole, d);
      }
      return d.trimmed ();
   };

   QString out;
   QTextStream svg (&out);
   svg << "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n";
   svg << "<!-- Nestalis: " << solution.placements.size () << " parts on " << sheets << " sheet(s). Units: mm -->\n";
   svg << "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"" << totalW << "mm\" height=\"" << h << "mm\" viewBox=\"0 0 " << totalW
       << " " << h << "\">\n";
   for (int s = 0; s < sheets; ++s) {
      svg << "  <g id=\"sheet" << (s + 1) << "\" transform=\"translate(" << s * (w + gap) << " 0)\">\n";
      svg << "    <path class=\"sheet\" fill=\"none\" stroke=\"#888888\" stroke-width=\"0.5\" d=\"" << pathData (bin.boundary) << "\"/>\n";
      for (const auto &item : solution.placements) {
         if (item.binIndex != s) {
            continue;
         }
         const Part &part = parts[static_cast<size_t> (item.partIndex)];
         svg << "    <path id=\"" << QString::fromStdString (part.id).toHtmlEscaped () << "_" << (item.copyIndex + 1)
             << "\" fill=\"none\" fill-rule=\"evenodd\" stroke=\"#000000\" stroke-width=\"0.3\" d=\""
             << pathData (NestingSolver::placedShape (part, item)) << "\"/>\n";
      }
      svg << "  </g>\n";
   }
   svg << "</svg>\n";
   svg.flush ();

   const QByteArray bytes = out.toUtf8 ();
   return file.write (bytes) == bytes.size ();
}

// ---- the first steps, over the empty sheet: what to do, in order, and where to start
void MainWindow::buildWelcome ()
{
   welcome_ = new QFrame (view_);
   welcome_->setObjectName (QStringLiteral ("welcomeCard"));
   welcome_->setAttribute (Qt::WA_StyledBackground, true);
   auto *v = new QVBoxLayout (welcome_);
   v->setContentsMargins (26, 22, 26, 22);
   v->setSpacing (12);
   auto *title = new QLabel (T ("Four steps to cut"));
   title->setObjectName (QStringLiteral ("welcomeTitle"));
   v->addWidget (title);
   const struct {
      const char *head, *text;
   } steps[] = {
      {"Add the parts", "Open an SVG or DXF file (or drag it here), take one from the library, or draw it."},
      {"Choose the sheet and its material", "Format, edge and gap, material and thickness: in the Sheet block, on the right."},
      {"Nest", "Press Nest (F5): the parts go on as few sheets as possible."},
      {"Simulate and send", "See how the machine will cut, then send the program to it."},
   };
   int n = 1;
   for (const auto &s : steps) {
      auto *row = new QHBoxLayout;
      row->setSpacing (12);
      auto *number = new QLabel (QString::number (n++));
      number->setObjectName (QStringLiteral ("welcomeNumber"));
      number->setAlignment (Qt::AlignCenter);
      number->setFixedSize (26, 26);
      auto *text = new QLabel (QStringLiteral ("<b>%1</b><br><span>%2</span>").arg (T (s.head).toHtmlEscaped (), T (s.text).toHtmlEscaped ()));
      text->setObjectName (QStringLiteral ("welcomeStep"));
      text->setWordWrap (true);
      row->addWidget (number, 0, Qt::AlignTop);
      row->addWidget (text, 1);
      v->addLayout (row);
   }
   v->addSpacing (4);
   auto *buttons = new QHBoxLayout;
   buttons->setSpacing (8);
   auto *example = new QPushButton (Theme::icon (QStringLiteral ("example")), T ("Try an example"));
   example->setObjectName (QStringLiteral ("accent"));
   example->setToolTip (T ("Opens a job already nested, to simulate it and look around"));
   auto *add = new QPushButton (Theme::icon (QStringLiteral ("open")), T ("Open parts…"));
   auto *manual = new QPushButton (Theme::icon (QStringLiteral ("help")), T ("User manual"));
   manual->setToolTip (T ("How to do each thing, step by step (F1)"));
   for (QPushButton *b : {example, add, manual}) {
      b->setCursor (Qt::PointingHandCursor);
      buttons->addWidget (b);
   }
   v->addLayout (buttons);
   connect (example, &QPushButton::clicked, this, [this] {
      const QString job = QDir (examplesFolder ()).filePath (QStringLiteral ("02 Complete nested job.nestalis"));
      if (!QFileInfo::exists (job) || !openProject (job)) {
         openFrom (examplesFolder ());
      }
   });
   connect (add, &QPushButton::clicked, this, [this] { openButton_->click (); });
   connect (manual, &QPushButton::clicked, this, [this] { HelpDialog::open (QStringLiteral ("start"), this); });
   welcome_->setVisible (true);
   placeWelcome ();
}

void MainWindow::placeWelcome ()
{
   if (!welcome_ || !welcome_->isVisible ()) {
      return;
   }
   const int w = std::min (600, view_->width () - 40);
   welcome_->setFixedWidth (std::max (280, w));
   welcome_->adjustSize ();
   welcome_->move ((view_->width () - welcome_->width ()) / 2, std::max (12, (view_->height () - welcome_->height ()) / 2));
   welcome_->raise ();
}
