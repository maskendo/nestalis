#include "PostDialog.hpp"
#include "I18n.hpp"
#include "DecimalSpinBox.hpp"
#include "MachineDialog.hpp"
#include "Theme.hpp"

#include <QCheckBox>
#include <QComboBox>
#include <QDateTime>
#include <QDialogButtonBox>
#include <QFile>
#include <QFileDialog>
#include <QFontDatabase>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QSettings>
#include <QSpinBox>
#include <QSplitter>
#include <QTimer>
#include <QVBoxLayout>

using nestalis::PostProcessor;

namespace
{
QString T (const char *text)
{
   return I18n::text (text); // in the language of the interface
}

QString q (const std::string &s)
{
   return QString::fromStdString (s);
}

QJsonArray lines (const std::vector<std::string> &v)
{
   QJsonArray a;
   for (const auto &s : v) {
      a.append (q (s));
   }
   return a;
}

std::vector<std::string> lines (const QJsonValue &v, const std::vector<std::string> &fallback)
{
   if (!v.isArray ()) {
      return fallback;
   }
   std::vector<std::string> out;
   for (const QJsonValue &e : v.toArray ()) {
      out.push_back (e.toString ().toStdString ());
   }
   return out;
}

std::vector<std::string> fromText (const QString &text)
{
   std::vector<std::string> out;
   for (const QString &l : text.split (QLatin1Char ('\n'))) {
      if (!l.trimmed ().isEmpty ()) {
         out.push_back (l.trimmed ().toStdString ());
      }
   }
   return out;
}

QString toText (const std::vector<std::string> &v)
{
   QStringList l;
   for (const auto &s : v) {
      l << q (s);
   }
   return l.join (QLatin1Char ('\n'));
}
} // namespace

// =========================================================================== library

namespace Posts
{
QJsonObject toJson (const PostProcessor &p)
{
   QJsonObject o;
   o[QStringLiteral ("id")] = q (p.id);
   o[QStringLiteral ("nombre")] = q (p.name);
   o[QStringLiteral ("descripcion")] = q (p.description);
   o[QStringLiteral ("extension")] = q (p.extension);
   o[QStringLiteral ("dialecto")] = p.dialect == PostProcessor::Dialect::Hpgl  ? QStringLiteral ("hpgl")
                                    : p.dialect == PostProcessor::Dialect::Dxf ? QStringLiteral ("dxf")
                                                                               : QStringLiteral ("iso");
   o[QStringLiteral ("numerosDeLinea")] = p.lineNumbers;
   o[QStringLiteral ("lineaInicio")] = p.lineStart;
   o[QStringLiteral ("lineaPaso")] = p.lineStep;
   o[QStringLiteral ("comentarioAbre")] = q (p.commentOpen);
   o[QStringLiteral ("comentarioCierra")] = q (p.commentClose);
   o[QStringLiteral ("soloAscii")] = p.asciiComments;
   o[QStringLiteral ("decimales")] = p.decimals;
   o[QStringLiteral ("quitarCeros")] = p.trimZeros;
   o[QStringLiteral ("dosCifras")] = p.twoDigitCodes;
   o[QStringLiteral ("invertirY")] = p.flipY;
   o[QStringLiteral ("inicio")] = lines (p.programStart);
   o[QStringLiteral ("preparacion")] = lines (p.setup);
   o[QStringLiteral ("fin")] = lines (p.programEnd);
   o[QStringLiteral ("numeroPrograma")] = p.programNumber;
   o[QStringLiteral ("encender")] = q (p.beamOn);
   o[QStringLiteral ("apagar")] = q (p.beamOff);
   o[QStringLiteral ("potenciaMaxima")] = p.powerScale;
   o[QStringLiteral ("grabar")] = q (p.markOn);
   o[QStringLiteral ("trasGrabar")] = q (p.afterMarks);
   o[QStringLiteral ("pausaPerforar")] = p.pierceDwell;
   o[QStringLiteral ("pausa")] = q (p.dwell);
   o[QStringLiteral ("arcos")] = p.arcs;
   o[QStringLiteral ("toleranciaArcos")] = p.arcTolerance;
   o[QStringLiteral ("compensacionMaquina")] = p.machineKerf;
   o[QStringLiteral ("compensacionOn")] = q (p.kerfOn);
   o[QStringLiteral ("compensacionOff")] = q (p.kerfOff);
   o[QStringLiteral ("cambioChapa")] = q (p.sheetChange);
   o[QStringLiteral ("ficheroPorChapa")] = p.filePerSheet;
   o[QStringLiteral ("ejeZ")] = p.useZ;
   o[QStringLiteral ("zSeguridad")] = p.zSafe;
   o[QStringLiteral ("zProfundidad")] = p.zDepth;
   o[QStringLiteral ("zLengueta")] = p.zTab;
   o[QStringLiteral ("avanceBajada")] = p.plungeFeed;
   o[QStringLiteral ("rpm")] = p.spindleRpm;
   return o;
}

PostProcessor fromJson (const QJsonObject &o)
{
   PostProcessor p; // the generic one's values for anything missing
   auto str = [&o] (const char *key, const std::string &fallback) {
      const QJsonValue v = o.value (QLatin1String (key));
      return v.isString () ? v.toString ().toStdString () : fallback;
   };
   p.id = str ("id", "propio");
   p.name = str ("nombre", "Own postprocessor");
   p.description = str ("descripcion", "");
   p.extension = str ("extension", p.extension);
   const QString dialect = o.value (QStringLiteral ("dialecto")).toString ();
   p.dialect = dialect == QLatin1String ("hpgl")  ? PostProcessor::Dialect::Hpgl
               : dialect == QLatin1String ("dxf") ? PostProcessor::Dialect::Dxf
                                                  : PostProcessor::Dialect::Iso;
   p.lineNumbers = o.value (QStringLiteral ("numerosDeLinea")).toBool (p.lineNumbers);
   p.lineStart = o.value (QStringLiteral ("lineaInicio")).toInt (p.lineStart);
   p.lineStep = o.value (QStringLiteral ("lineaPaso")).toInt (p.lineStep);
   p.commentOpen = str ("comentarioAbre", p.commentOpen);
   p.commentClose = str ("comentarioCierra", p.commentClose);
   p.asciiComments = o.value (QStringLiteral ("soloAscii")).toBool (p.asciiComments);
   p.decimals = std::clamp (o.value (QStringLiteral ("decimales")).toInt (p.decimals), 0, 6);
   p.trimZeros = o.value (QStringLiteral ("quitarCeros")).toBool (p.trimZeros);
   p.twoDigitCodes = o.value (QStringLiteral ("dosCifras")).toBool (p.twoDigitCodes);
   p.flipY = o.value (QStringLiteral ("invertirY")).toBool (p.flipY);
   p.programStart = lines (o.value (QStringLiteral ("inicio")), p.programStart);
   p.setup = lines (o.value (QStringLiteral ("preparacion")), p.setup);
   p.programEnd = lines (o.value (QStringLiteral ("fin")), p.programEnd);
   p.programNumber = o.value (QStringLiteral ("numeroPrograma")).toInt (p.programNumber);
   p.beamOn = str ("encender", p.beamOn);
   p.beamOff = str ("apagar", p.beamOff);
   p.powerScale = std::max (1, o.value (QStringLiteral ("potenciaMaxima")).toInt (p.powerScale));
   p.markOn = str ("grabar", p.markOn);
   p.afterMarks = str ("trasGrabar", p.afterMarks);
   p.pierceDwell = o.value (QStringLiteral ("pausaPerforar")).toBool (p.pierceDwell);
   p.dwell = str ("pausa", p.dwell);
   p.arcs = o.value (QStringLiteral ("arcos")).toBool (p.arcs);
   p.arcTolerance = o.value (QStringLiteral ("toleranciaArcos")).toDouble (p.arcTolerance);
   p.machineKerf = o.value (QStringLiteral ("compensacionMaquina")).toBool (p.machineKerf);
   p.kerfOn = str ("compensacionOn", p.kerfOn);
   p.kerfOff = str ("compensacionOff", p.kerfOff);
   p.sheetChange = str ("cambioChapa", p.sheetChange);
   p.filePerSheet = o.value (QStringLiteral ("ficheroPorChapa")).toBool (p.filePerSheet);
   p.useZ = o.value (QStringLiteral ("ejeZ")).toBool (p.useZ);
   p.zSafe = o.value (QStringLiteral ("zSeguridad")).toDouble (p.zSafe);
   p.zDepth = o.value (QStringLiteral ("zProfundidad")).toDouble (p.zDepth);
   p.zTab = o.value (QStringLiteral ("zLengueta")).toDouble (p.zTab);
   p.plungeFeed = o.value (QStringLiteral ("avanceBajada")).toDouble (p.plungeFeed);
   p.spindleRpm = o.value (QStringLiteral ("rpm")).toInt (p.spindleRpm);
   return p;
}

std::vector<PostProcessor> custom ()
{
   const QJsonDocument doc = QJsonDocument::fromJson (QSettings ().value (QStringLiteral ("postprocesadores/propios")).toByteArray ());
   std::vector<PostProcessor> out;
   for (const QJsonValue &v : doc.array ()) {
      const PostProcessor p = fromJson (v.toObject ());
      if (!isBuiltIn (q (p.id)) && std::none_of (out.begin (), out.end (), [&] (const PostProcessor &o) { return o.id == p.id; })) {
         out.push_back (p); // never one with the id of a built-in, never twice
      }
   }
   return out;
}

void setCustom (const std::vector<PostProcessor> &posts)
{
   QJsonArray a;
   for (const PostProcessor &p : posts) {
      a.append (toJson (p));
   }
   QSettings ().setValue (QStringLiteral ("postprocesadores/propios"), QJsonDocument (a).toJson (QJsonDocument::Compact));
}

std::vector<PostProcessor> all ()
{
   std::vector<PostProcessor> out = PostProcessor::builtIns ();
   // The built-ins' names and descriptions in the language of the interface.
   for (PostProcessor &p : out) {
      p.name = I18n::text (p.name.c_str ()).toStdString ();
      p.description = I18n::text (p.description.c_str ()).toStdString ();
      // The comment that goes back to full power after engraving, in the language of the programs.
      const std::string power = "cutting power: 100 %";
      const size_t at = p.afterMarks.find (power);
      if (at != std::string::npos) {
         p.afterMarks.replace (at, power.size (), I18n::comment ("cutting power: 100 %").toStdString ());
      }
   }
   for (const PostProcessor &p : custom ()) {
      out.push_back (p);
   }
   return out;
}

bool isBuiltIn (const QString &id)
{
   for (const PostProcessor &p : PostProcessor::builtIns ()) {
      if (q (p.id) == id) {
         return true;
      }
   }
   return false;
}

PostProcessor find (const QString &id)
{
   const std::vector<PostProcessor> list = all ();
   for (const PostProcessor &p : list) {
      if (q (p.id) == id) {
         return p;
      }
   }
   return list.front ();
}

QString suggestedFor (MachineKind kind)
{
   switch (kind) {
   case MachineKind::Co2Laser: return QStringLiteral ("grbl-laser");
   case MachineKind::Plasma: return QStringLiteral ("mach3-plasma");
   case MachineKind::Router: return QStringLiteral ("router");
   case MachineKind::Knife: return QStringLiteral ("hpgl");
   default: return QStringLiteral ("iso");
   }
}
} // namespace Posts

// =========================================================================== dialog

PostDialog::PostDialog (const QString &current, std::function<QString (const PostProcessor &)> preview, QWidget *parent)
   : QDialog (parent), writer_ (std::move (preview))
{
   setWindowTitle (T ("Postprocessors"));
   auto *v = new QVBoxLayout (this);
   auto *intro = new QLabel (T ("Each CNC control wants the program its own way: line numbers, comments, how the beam "
                                "is switched on, dwells, arcs, kerf… The postprocessor turns the cutting plan into "
                                "your machine’s dialect. Pick your control’s, look at the program it would make and, "
                                "if needed, duplicate one and adjust it."));
   intro->setWordWrap (true);
   intro->setObjectName (QStringLiteral ("muted"));
   v->addWidget (intro);

   auto *split = new QSplitter;
   // Left: the list.
   auto *left = new QWidget;
   auto *lv = new QVBoxLayout (left);
   lv->setContentsMargins (0, 0, 0, 0);
   list_ = new QListWidget;
   list_->setMinimumWidth (220);
   lv->addWidget (list_, 1);
   auto *listButtons = new QHBoxLayout;
   duplicate_ = new QPushButton (T ("Duplicate"));
   duplicate_->setToolTip (T ("Makes an editable copy of the chosen postprocessor"));
   remove_ = new QPushButton (T ("Delete"));
   auto *more = new QPushButton (T ("…"));
   more->setToolTip (T ("Import or export postprocessors (.json), to share them between shops"));
   listButtons->addWidget (duplicate_);
   listButtons->addWidget (remove_);
   listButtons->addWidget (more);
   lv->addLayout (listButtons);
   split->addWidget (left);

   // Middle: the settings.
   form_ = new QWidget;
   auto *f = new QFormLayout (form_);
   description_ = new QLabel;
   description_->setWordWrap (true);
   lock_ = new QLabel;
   lock_->setObjectName (QStringLiteral ("muted"));
   lock_->setWordWrap (true);
   f->addRow (description_);
   f->addRow (lock_);
   name_ = new QLineEdit;
   extension_ = new QLineEdit;
   extension_->setMaximumWidth (90);
   f->addRow (T ("Name"), name_);
   f->addRow (T ("File extension"), extension_);
   lineNumbers_ = new QCheckBox (T ("Line numbers (N10, N20…)"));
   lineStart_ = new QSpinBox;
   lineStart_->setRange (0, 100000);
   lineStep_ = new QSpinBox;
   lineStep_->setRange (1, 1000);
   auto *numbers = new QHBoxLayout;
   numbers->addWidget (lineNumbers_);
   numbers->addWidget (new QLabel (T ("from")));
   numbers->addWidget (lineStart_);
   numbers->addWidget (new QLabel (T ("step")));
   numbers->addWidget (lineStep_);
   f->addRow (numbers);
   comments_ = new QComboBox;
   comments_->addItem (T ("( in brackets )"));
   comments_->addItem (T ("; after a semicolon"));
   comments_->addItem (T ("No comments"));
   ascii_ = new QCheckBox (T ("ASCII only (no accents)"));
   f->addRow (T ("Comments"), comments_);
   f->addRow (QString (), ascii_);
   decimals_ = new QSpinBox;
   decimals_->setRange (0, 6);
   trimZeros_ = new QCheckBox (T ("Remove trailing zeros (X12.5)"));
   twoDigits_ = new QCheckBox (T ("Two-digit codes (G00, G01, M03)"));
   f->addRow (T ("Decimals"), decimals_);
   f->addRow (QString (), trimZeros_);
   f->addRow (QString (), twoDigits_);
   arcs_ = new QCheckBox (T ("G2/G3 arcs (instead of many straight segments)"));
   arcTolerance_ = new DecimalSpinBox;
   arcTolerance_->setRange (0.001, 1.0);
   arcTolerance_->setDecimals (3);
   arcTolerance_->setSingleStep (0.01);
   arcTolerance_->setSuffix (T (" mm"));
   f->addRow (QString (), arcs_);
   f->addRow (T ("Arc tolerance"), arcTolerance_);
   machineKerf_ = new QCheckBox (T ("The machine offsets the kerf (G41)"));
   machineKerf_->setToolTip (T ("The program follows the exact outline of the part and the control offsets the tool "
                                "with its kerf table. Otherwise the program is already offset and G41/G42 is not used."));
   kerfOn_ = new QLineEdit;
   kerfOff_ = new QLineEdit;
   auto *kerf = new QHBoxLayout;
   kerf->addWidget (kerfOn_);
   kerf->addWidget (new QLabel (T ("when finished")));
   kerf->addWidget (kerfOff_);
   f->addRow (QString (), machineKerf_);
   f->addRow (T ("Kerf compensation"), kerf);
   beamOn_ = new QLineEdit;
   beamOff_ = new QLineEdit;
   powerScale_ = new QSpinBox;
   powerScale_->setRange (1, 100000);
   powerScale_->setToolTip (T ("S value at full power: 1000 in GRBL, 100 if it is a percentage, 255 on some lasers…"));
   f->addRow (T ("Switch on (beam, torch, spindle)"), beamOn_);
   f->addRow (T ("Off"), beamOff_);
   f->addRow (T ("Maximum power ({power})"), powerScale_);
   markOn_ = new QLineEdit;
   afterMarks_ = new QLineEdit;
   f->addRow (T ("Engrave"), markOn_);
   f->addRow (T ("After engraving"), afterMarks_);
   pierceDwell_ = new QCheckBox (T ("Pierce dwell"));
   dwell_ = new QLineEdit;
   dwell_->setToolTip (T ("{s} seconds, {ms} milliseconds"));
   auto *dwell = new QHBoxLayout;
   dwell->addWidget (pierceDwell_);
   dwell->addWidget (dwell_, 1);
   f->addRow (T ("Pierce"), dwell);
   auto plain = [] {
      auto *t = new QPlainTextEdit;
      t->setFixedHeight (58);
      t->setFont (QFontDatabase::systemFont (QFontDatabase::FixedFont));
      return t;
   };
   programStart_ = plain ();
   setup_ = plain ();
   programEnd_ = plain ();
   programNumber_ = new QSpinBox;
   programNumber_->setRange (0, 99999);
   f->addRow (T ("Program start"), programStart_);
   f->addRow (T ("Program number ({program})"), programNumber_);
   f->addRow (T ("Setup"), setup_);
   f->addRow (T ("End of program"), programEnd_);
   sheetChange_ = new QLineEdit;
   filePerSheet_ = new QCheckBox (T ("One file per sheet"));
   f->addRow (T ("Between sheets"), sheetChange_);
   f->addRow (QString (), filePerSheet_);
   useZ_ = new QCheckBox (T ("Z axis (router): go down to cut and up between contours"));
   auto zspin = [] (double lo, double hi, const char *suffix) {
      auto *s = new DecimalSpinBox;
      s->setRange (lo, hi);
      s->setDecimals (1);
      s->setSuffix (T (suffix));
      return s;
   };
   zSafe_ = zspin (0, 200, " mm");
   zDepth_ = zspin (-200, 0, " mm");
   zTab_ = zspin (0, 50, " mm");
   plungeFeed_ = zspin (1, 20000, " mm/min");
   rpm_ = new QSpinBox;
   rpm_->setRange (0, 60000);
   rpm_->setSuffix (T (" rpm"));
   f->addRow (QString (), useZ_);
   f->addRow (T ("Safe height"), zSafe_);
   f->addRow (T ("Cutting depth"), zDepth_);
   f->addRow (T ("Tab thickness"), zTab_);
   f->addRow (T ("Plunge feed"), plungeFeed_);
   f->addRow (T ("Spindle ({rpm})"), rpm_);
   auto *scroll = new QScrollArea;
   scroll->setWidget (form_);
   scroll->setWidgetResizable (true);
   scroll->setMinimumWidth (430);
   split->addWidget (scroll);

   // Right: the program.
   auto *right = new QWidget;
   auto *rv = new QVBoxLayout (right);
   rv->setContentsMargins (0, 0, 0, 0);
   previewInfo_ = new QLabel;
   previewInfo_->setObjectName (QStringLiteral ("muted"));
   preview_ = new QPlainTextEdit;
   preview_->setReadOnly (true);
   preview_->setLineWrapMode (QPlainTextEdit::NoWrap);
   preview_->setFont (QFontDatabase::systemFont (QFontDatabase::FixedFont));
   preview_->setMinimumWidth (320);
   rv->addWidget (previewInfo_);
   rv->addWidget (preview_, 1);
   split->addWidget (right);
   split->setStretchFactor (0, 0);
   split->setStretchFactor (1, 1);
   split->setStretchFactor (2, 1);
   v->addWidget (split, 1);

   auto *buttons = new QDialogButtonBox (QDialogButtonBox::Close);
   buttons->button (QDialogButtonBox::Close)->setText (T ("Close"));
   auto *use = buttons->addButton (T ("Use on this machine"), QDialogButtonBox::AcceptRole);
   use->setObjectName (QStringLiteral ("accent"));
   use->setAutoDefault (false);
   v->addWidget (buttons);
   connect (buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
   connect (use, &QPushButton::clicked, this, [this] {
      saveShown ();
      if (row_ >= 0) {
         chosen_ = q (posts_[static_cast<size_t> (row_)].id);
      }
      accept ();
   });

   previewTimer_ = new QTimer (this);
   previewTimer_->setSingleShot (true);
   previewTimer_->setInterval (150);
   connect (previewTimer_, &QTimer::timeout, this, &PostDialog::refreshPreview);
   connect (list_, &QListWidget::currentRowChanged, this, [this] (int row) {
      saveShown ();
      showPost (row);
   });
   connect (duplicate_, &QPushButton::clicked, this, [this] { duplicateShown (); });
   connect (remove_, &QPushButton::clicked, this, [this] {
      if (row_ < 0 || Posts::isBuiltIn (q (posts_[static_cast<size_t> (row_)].id))) {
         return;
      }
      std::vector<PostProcessor> mine = Posts::custom ();
      const std::string id = posts_[static_cast<size_t> (row_)].id;
      mine.erase (std::remove_if (mine.begin (), mine.end (), [&] (const PostProcessor &p) { return p.id == id; }), mine.end ());
      Posts::setCustom (mine);
      row_ = -1;
      reload (QStringLiteral ("iso"));
   });
   connect (more, &QPushButton::clicked, this, [this, more] {
      QMenu menu;
      menu.addAction (T ("Import postprocessors…"), this, [this] {
         const QString path = QFileDialog::getOpenFileName (this, T ("Import postprocessors"), QString (), T ("Postprocessors (*.json)"));
         QFile file (path);
         if (path.isEmpty () || !file.open (QIODevice::ReadOnly)) {
            return;
         }
         const QJsonDocument doc = QJsonDocument::fromJson (file.readAll ());
         std::vector<PostProcessor> mine = Posts::custom ();
         const QJsonArray items = doc.isArray () ? doc.array () : QJsonArray {doc.object ()};
         QString last;
         for (const QJsonValue &item : items) {
            PostProcessor p = Posts::fromJson (item.toObject ());
            if (Posts::isBuiltIn (q (p.id))) {
               p.id += "-importado";
            }
            mine.erase (std::remove_if (mine.begin (), mine.end (), [&] (const PostProcessor &m) { return m.id == p.id; }), mine.end ());
            mine.push_back (p);
            last = q (p.id);
         }
         Posts::setCustom (mine);
         reload (last);
      });
      menu.addAction (T ("Export this postprocessor…"), this, [this] {
         saveShown ();
         const PostProcessor p = shown ();
         const QString path = QFileDialog::getSaveFileName (this, T ("Export postprocessor"), q (p.id) + T (".json"), T ("Postprocessors (*.json)"));
         QFile file (path);
         if (!path.isEmpty () && file.open (QIODevice::WriteOnly)) {
            file.write (QJsonDocument (Posts::toJson (p)).toJson ());
         }
      });
      menu.exec (more->mapToGlobal (QPoint (0, more->height ())));
   });
   // Any edit: kept and previewed.
   for (QLineEdit *e : {name_, extension_, kerfOn_, kerfOff_, beamOn_, beamOff_, markOn_, afterMarks_, dwell_, sheetChange_}) {
      connect (e, &QLineEdit::textEdited, this, &PostDialog::edited);
   }
   for (QCheckBox *c : {lineNumbers_, ascii_, trimZeros_, twoDigits_, arcs_, machineKerf_, pierceDwell_, filePerSheet_, useZ_}) {
      connect (c, &QCheckBox::toggled, this, &PostDialog::edited);
   }
   for (QSpinBox *s : {lineStart_, lineStep_, decimals_, powerScale_, programNumber_, rpm_}) {
      connect (s, QOverload<int>::of (&QSpinBox::valueChanged), this, &PostDialog::edited);
   }
   for (QDoubleSpinBox *s : {arcTolerance_, zSafe_, zDepth_, zTab_, plungeFeed_}) {
      connect (s, QOverload<double>::of (&QDoubleSpinBox::valueChanged), this, &PostDialog::edited);
   }
   for (QPlainTextEdit *t : {programStart_, setup_, programEnd_}) {
      connect (t, &QPlainTextEdit::textChanged, this, &PostDialog::edited);
   }
   connect (comments_, QOverload<int>::of (&QComboBox::currentIndexChanged), this, &PostDialog::edited);
   resize (1240, 760);
   reload (current);
}

void PostDialog::reload (const QString &select)
{
   posts_ = Posts::all ();
   const QSignalBlocker block (list_);
   list_->clear ();
   int row = 0;
   for (size_t i = 0; i < posts_.size (); ++i) {
      const bool builtIn = Posts::isBuiltIn (q (posts_[i].id));
      auto *item = new QListWidgetItem (Theme::icon (builtIn ? QStringLiteral ("code") : QStringLiteral ("edit")), q (posts_[i].name));
      item->setToolTip (builtIn ? T ("Built-in: duplicate it to change it") : T ("Own: can be edited"));
      list_->addItem (item);
      if (q (posts_[i].id) == select) {
         row = static_cast<int> (i);
      }
   }
   list_->setCurrentRow (row);
   showPost (row);
}

void PostDialog::showPost (int row)
{
   if (row < 0 || row >= static_cast<int> (posts_.size ())) {
      return;
   }
   row_ = row;
   fill (posts_[static_cast<size_t> (row)]);
}

void PostDialog::fill (const PostProcessor &p)
{
   filling_ = true;
   const bool builtIn = Posts::isBuiltIn (q (p.id));
   description_->setText (q (p.description));
   lock_->setText (builtIn ? T ("Built-in postprocessor: to change it, press Duplicate and edit the copy.") : T ("Own postprocessor: changes are saved automatically."));
   name_->setText (q (p.name));
   extension_->setText (q (p.extension));
   lineNumbers_->setChecked (p.lineNumbers);
   lineStart_->setValue (p.lineStart);
   lineStep_->setValue (p.lineStep);
   comments_->setCurrentIndex (p.commentOpen.empty () ? 2 : (p.commentOpen == "(" ? 0 : 1));
   ascii_->setChecked (p.asciiComments);
   decimals_->setValue (p.decimals);
   trimZeros_->setChecked (p.trimZeros);
   twoDigits_->setChecked (p.twoDigitCodes);
   arcs_->setChecked (p.arcs);
   arcTolerance_->setValue (p.arcTolerance);
   machineKerf_->setChecked (p.machineKerf);
   kerfOn_->setText (q (p.kerfOn));
   kerfOff_->setText (q (p.kerfOff));
   beamOn_->setText (q (p.beamOn));
   beamOff_->setText (q (p.beamOff));
   powerScale_->setValue (p.powerScale);
   markOn_->setText (q (p.markOn));
   afterMarks_->setText (q (p.afterMarks));
   pierceDwell_->setChecked (p.pierceDwell);
   dwell_->setText (q (p.dwell));
   programStart_->setPlainText (toText (p.programStart));
   setup_->setPlainText (toText (p.setup));
   programEnd_->setPlainText (toText (p.programEnd));
   programNumber_->setValue (p.programNumber);
   sheetChange_->setText (q (p.sheetChange));
   filePerSheet_->setChecked (p.filePerSheet);
   useZ_->setChecked (p.useZ);
   zSafe_->setValue (p.zSafe);
   zDepth_->setValue (p.zDepth);
   zTab_->setValue (p.zTab);
   plungeFeed_->setValue (p.plungeFeed);
   rpm_->setValue (p.spindleRpm);
   // Built-ins are read-only; HP-GL has none of the G-code settings.
   const bool iso = p.dialect == PostProcessor::Dialect::Iso;
   for (QWidget *w : form_->findChildren<QWidget *> ()) {
      if (w != description_ && w != lock_ && !qobject_cast<QLabel *> (w)) {
         w->setEnabled (!builtIn && (iso || w == name_ || w == extension_ || w == filePerSheet_));
      }
   }
   remove_->setEnabled (!builtIn);
   filling_ = false;
   refreshPreview ();
}

PostProcessor PostDialog::shown () const
{
   if (row_ < 0) {
      return PostProcessor::builtIns ().front ();
   }
   PostProcessor p = posts_[static_cast<size_t> (row_)];
   if (Posts::isBuiltIn (q (p.id))) {
      return p;
   }
   p.name = name_->text ().toStdString ();
   p.extension = extension_->text ().trimmed ().remove (QLatin1Char ('.')).toStdString ();
   p.lineNumbers = lineNumbers_->isChecked ();
   p.lineStart = lineStart_->value ();
   p.lineStep = lineStep_->value ();
   switch (comments_->currentIndex ()) {
   case 0:
      p.commentOpen = "(";
      p.commentClose = ")";
      break;
   case 1:
      p.commentOpen = ";";
      p.commentClose = "";
      break;
   default:
      p.commentOpen = "";
      p.commentClose = "";
      break;
   }
   p.asciiComments = ascii_->isChecked ();
   p.decimals = decimals_->value ();
   p.trimZeros = trimZeros_->isChecked ();
   p.twoDigitCodes = twoDigits_->isChecked ();
   p.arcs = arcs_->isChecked ();
   p.arcTolerance = arcTolerance_->value ();
   p.machineKerf = machineKerf_->isChecked ();
   p.kerfOn = kerfOn_->text ().toStdString ();
   p.kerfOff = kerfOff_->text ().toStdString ();
   p.beamOn = beamOn_->text ().toStdString ();
   p.beamOff = beamOff_->text ().toStdString ();
   p.powerScale = powerScale_->value ();
   p.markOn = markOn_->text ().toStdString ();
   p.afterMarks = afterMarks_->text ().toStdString ();
   p.pierceDwell = pierceDwell_->isChecked ();
   p.dwell = dwell_->text ().toStdString ();
   p.programStart = fromText (programStart_->toPlainText ());
   p.setup = fromText (setup_->toPlainText ());
   p.programEnd = fromText (programEnd_->toPlainText ());
   p.programNumber = programNumber_->value ();
   p.sheetChange = sheetChange_->text ().toStdString ();
   p.filePerSheet = filePerSheet_->isChecked ();
   p.useZ = useZ_->isChecked ();
   p.zSafe = zSafe_->value ();
   p.zDepth = zDepth_->value ();
   p.zTab = zTab_->value ();
   p.plungeFeed = plungeFeed_->value ();
   p.spindleRpm = rpm_->value ();
   return p;
}

void PostDialog::edited ()
{
   if (filling_) {
      return;
   }
   previewTimer_->start ();
}

void PostDialog::saveShown ()
{
   if (row_ < 0 || filling_ || Posts::isBuiltIn (q (posts_[static_cast<size_t> (row_)].id))) {
      return;
   }
   const PostProcessor p = shown ();
   posts_[static_cast<size_t> (row_)] = p;
   std::vector<PostProcessor> mine = Posts::custom ();
   for (PostProcessor &m : mine) {
      if (m.id == p.id) {
         m = p;
      }
   }
   Posts::setCustom (mine);
   if (QListWidgetItem *item = list_->item (row_)) {
      item->setText (q (p.name));
   }
}

void PostDialog::refreshPreview ()
{
   saveShown ();
   const PostProcessor p = shown ();
   const QString text = writer_ ? writer_ (p) : QString ();
   const int count = text.count (QLatin1Char ('\n'));
   previewInfo_->setText (text.isEmpty () ? T ("No parts on the sheet: place some to see the program.")
                                          : T ("Program of the current job: %1 lines · .%2%3")
                                                  .arg (count)
                                                  .arg (q (p.extension))
                                                  .arg (p.filePerSheet ? T (" · one file per sheet (here, the first)") : QString ()));
   // The first lines are what tells one control from another.
   QStringList head = text.split (QLatin1Char ('\n'));
   if (head.size () > 400) {
      head = head.mid (0, 400);
      head << T ("… (%1 more lines)").arg (count - 400);
   }
   preview_->setPlainText (head.join (QLatin1Char ('\n')));
}

QString PostDialog::previewText () const
{
   return preview_->toPlainText ();
}

bool PostDialog::select (const QString &id)
{
   for (int i = 0; i < static_cast<int> (posts_.size ()); ++i) {
      if (q (posts_[static_cast<size_t> (i)].id) == id) {
         list_->setCurrentRow (i);
         return true;
      }
   }
   return false;
}

QString PostDialog::duplicateShown ()
{
   saveShown ();
   PostProcessor copy = shown ();
   copy.id = "propio-" + std::to_string (QDateTime::currentMSecsSinceEpoch ());
   copy.name += T (" (copy)").toStdString ();
   copy.description = T ("Copy of ").toStdString () + shown ().name + ". " + copy.description;
   std::vector<PostProcessor> mine = Posts::custom ();
   mine.push_back (copy);
   Posts::setCustom (mine);
   reload (q (copy.id));
   return q (copy.id);
}
