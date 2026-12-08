#include "PostDialog.hpp"
#include "I18n.hpp"
#include "DecimalSpinBox.hpp"
#include "MachineDialog.hpp"
#include "MachineFinder.hpp"
#include "ManualDialog.hpp"
#include "HelpDialog.hpp"
#include "Theme.hpp"
#include "nestalis/PostLearner.hpp"

#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QDateTime>
#include <QDialogButtonBox>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFontDatabase>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QLocale>
#include <QMenu>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollBar>
#include <QScrollArea>
#include <QSettings>
#include <QSpinBox>
#include <QSplitter>
#include <QStyledItemDelegate>
#include <algorithm>
#include <QTabWidget>
#include <QTextCursor>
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

// Rows of the list as wide as the list (and no wider): a long name is cut with "…".
class FitRows : public QStyledItemDelegate
{
public:
   using QStyledItemDelegate::QStyledItemDelegate;
   QSize sizeHint (const QStyleOptionViewItem &option, const QModelIndex &index) const override
   {
      QSize size = QStyledItemDelegate::sizeHint (option, index);
      size.setWidth (std::min (size.width (), 60));
      return size;
   }
};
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
   o[QStringLiteral ("dialecto")] = p.dialect == PostProcessor::Dialect::Hpgl   ? QStringLiteral ("hpgl")
                                    : p.dialect == PostProcessor::Dialect::Dxf  ? QStringLiteral ("dxf")
                                    : p.dialect == PostProcessor::Dialect::Essi ? QStringLiteral ("essi")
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
   // 0.3.0: for any control
   o[QStringLiteral ("pulgadas")] = p.inches;
   o[QStringLiteral ("incremental")] = p.incremental;
   o[QStringLiteral ("centroArcos")] = p.arcCentre == PostProcessor::ArcCentre::Absolute ? QStringLiteral ("absoluto")
                                       : p.arcCentre == PostProcessor::ArcCentre::Radius ? QStringLiteral ("radio")
                                                                                          : QStringLiteral ("relativo");
   o[QStringLiteral ("espacios")] = p.spaces;
   o[QStringLiteral ("modalG")] = p.modalCodes;
   o[QStringLiteral ("modalXY")] = p.modalCoordinates;
   o[QStringLiteral ("puntoDecimal")] = p.decimalPoint;
   o[QStringLiteral ("cifrasLinea")] = p.lineDigits;
   o[QStringLiteral ("vueltaLinea")] = p.lineWrap;
   o[QStringLiteral ("crlf")] = p.crlf;
   o[QStringLiteral ("unidadEssi")] = p.essiUnit;
   o[QStringLiteral ("apagarGrabado")] = q (p.markOff);
   o[QStringLiteral ("inicioChapa")] = lines (p.sheetStart);
   o[QStringLiteral ("finChapa")] = lines (p.sheetEnd);
   o[QStringLiteral ("inicioContorno")] = lines (p.contourStart);
   o[QStringLiteral ("finContorno")] = lines (p.contourEnd);
   o[QStringLiteral ("inicioAgujero")] = lines (p.holeStart);
   o[QStringLiteral ("finAgujero")] = lines (p.holeEnd);
   o[QStringLiteral ("agujeroPequeno")] = p.smallHole;
   o[QStringLiteral ("avanceAgujeroPequeno")] = p.smallHoleFeed;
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
   p.dialect = dialect == QLatin1String ("hpgl")   ? PostProcessor::Dialect::Hpgl
               : dialect == QLatin1String ("dxf")  ? PostProcessor::Dialect::Dxf
               : dialect == QLatin1String ("essi") ? PostProcessor::Dialect::Essi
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
   // 0.3.0 (missing in older files: what those files always meant)
   p.inches = o.value (QStringLiteral ("pulgadas")).toBool (p.inches);
   p.incremental = o.value (QStringLiteral ("incremental")).toBool (p.incremental);
   const QString centre = o.value (QStringLiteral ("centroArcos")).toString ();
   p.arcCentre = centre == QLatin1String ("absoluto") ? PostProcessor::ArcCentre::Absolute
                 : centre == QLatin1String ("radio")  ? PostProcessor::ArcCentre::Radius
                                                      : PostProcessor::ArcCentre::Relative;
   p.spaces = o.value (QStringLiteral ("espacios")).toBool (p.spaces);
   p.modalCodes = o.value (QStringLiteral ("modalG")).toBool (p.modalCodes);
   p.modalCoordinates = o.value (QStringLiteral ("modalXY")).toBool (p.modalCoordinates);
   p.decimalPoint = o.value (QStringLiteral ("puntoDecimal")).toBool (p.decimalPoint);
   p.lineDigits = std::clamp (o.value (QStringLiteral ("cifrasLinea")).toInt (p.lineDigits), 0, 8);
   p.lineWrap = std::max (0, o.value (QStringLiteral ("vueltaLinea")).toInt (p.lineWrap));
   p.crlf = o.value (QStringLiteral ("crlf")).toBool (p.crlf);
   p.essiUnit = std::clamp (o.value (QStringLiteral ("unidadEssi")).toDouble (p.essiUnit), 0.0001, 10.0);
   p.markOff = str ("apagarGrabado", p.markOff);
   p.sheetStart = lines (o.value (QStringLiteral ("inicioChapa")), p.sheetStart);
   p.sheetEnd = lines (o.value (QStringLiteral ("finChapa")), p.sheetEnd);
   p.contourStart = lines (o.value (QStringLiteral ("inicioContorno")), p.contourStart);
   p.contourEnd = lines (o.value (QStringLiteral ("finContorno")), p.contourEnd);
   p.holeStart = lines (o.value (QStringLiteral ("inicioAgujero")), p.holeStart);
   p.holeEnd = lines (o.value (QStringLiteral ("finAgujero")), p.holeEnd);
   p.smallHole = std::max (0.0, o.value (QStringLiteral ("agujeroPequeno")).toDouble (p.smallHole));
   p.smallHoleFeed = std::clamp (o.value (QStringLiteral ("avanceAgujeroPequeno")).toInt (p.smallHoleFeed), 1, 200);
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

QString checkSummary (const PostProcessor::Check &c)
{
   const QLocale locale;
   QStringList out;
   if (c.ok) {
      out << T ("✓ Checked with this job: each of the %1 contours switched on where it starts, %2 m cut in place, the beam off at the end.")
                   .arg (c.contours)
                   .arg (locale.toString ((c.programLength + c.programMark) / 1000.0, 'f', 2));
   } else {
      out << T ("⚠ The program does not cut what the plan cuts:");
      if (c.nothingCut) {
         out << T ("· it cuts nothing (are the codes to switch on and off right?)");
      }
      if (c.startsWrong) {
         out << T ("· %1 of %2 contours are not switched on where they start").arg (std::max (0, c.contours - c.switchOns)).arg (c.contours);
      }
      if (c.lengthWrong) {
         out << T ("· it cuts %1 mm; the plan, %2 mm")
                      .arg (locale.toString (c.programLength + c.programMark, 'f', 0), locale.toString (c.planLength + c.planMark, 'f', 0));
      }
      if (c.placeWrong) {
         out << T ("· what it cuts is %1 mm away from the plan").arg (locale.toString (c.worstPoint, 'f', 2));
      }
      if (c.beamLeftOn) {
         out << T ("· it ends with the beam on");
      }
      if (c.sheetsWrong) {
         out << T ("· it stops for %1 sheets; the plan has %2").arg (c.sheets).arg (c.expectedSheets);
      }
   }
   // Codes the reader does not know (those of the events, a gas, a height control…): told, not wrong.
   QStringList codes;
   for (const std::string &n : c.notes) {
      const size_t at = n.find (" is unknown");
      if (at != std::string::npos && at < 16) {
         QString code = QString::fromStdString (n.substr (0, at));
         code.remove (QStringLiteral ("code "));
         if (!codes.contains (code)) {
            codes << code;
         }
      }
   }
   if (!codes.isEmpty ()) {
      out << T ("Codes Nestalis does not simulate go to the machine as written: %1").arg (codes.join (QStringLiteral (", ")));
   }
   return out.join (QLatin1Char ('\n'));
}

QString learnFromFile (const QString &path, QString *report, QString *error)
{
   QFile file (path);
   const QFileInfo info (path);
   if (!file.open (QIODevice::ReadOnly)) {
      if (error) {
         *error = T ("Could not open %1.").arg (info.fileName ());
      }
      return QString ();
   }
   if (file.size () > 64LL * 1024 * 1024) {
      if (error) {
         *error = T ("%1 is too big for a program (over 64 MB).").arg (info.fileName ());
      }
      return QString ();
   }
   const QByteArray bytes = file.readAll ();
   const nestalis::PostLearner::Result r = nestalis::PostLearner::learn (bytes.toStdString (), info.fileName ().toStdString ());
   if (!r.understood) {
      if (error) {
         *error = T ("No cutting moves were found in %1: it does not look like a CNC program.").arg (info.fileName ());
      }
      return QString ();
   }
   PostProcessor p = r.post;
   // A name and an id of its own, even if the same file is learned twice.
   const std::vector<PostProcessor> existing = all ();
   const std::string base = p.id;
   for (int n = 2; std::any_of (existing.begin (), existing.end (), [&] (const PostProcessor &e) { return e.id == p.id; }); ++n) {
      p.id = base + "-" + std::to_string (n);
   }
   p.name = T ("Learned from %1").arg (info.completeBaseName ()).toStdString ();
   p.description = T ("Made by Nestalis from %1, a program of the machine: the same comments, numbers, codes, start and end. "
                      "Check the first program it writes on scrap.")
                         .arg (info.fileName ())
                         .toStdString ();
   std::vector<PostProcessor> mine = custom ();
   mine.push_back (p);
   setCustom (mine);
   if (report) {
      QString html = QStringLiteral ("<p><b>%1</b></p>").arg (T ("New postprocessor: %1").arg (q (p.name)).toHtmlEscaped ());
      html += QStringLiteral ("<p>%1</p>").arg (T ("From the %1 lines of %2 (%3 contours), Nestalis found:").arg (r.lines).arg (info.fileName ()).arg (r.contours).toHtmlEscaped ());
      html += QStringLiteral ("<table cellspacing='2'>");
      for (const auto &[label, value] : r.found) {
         QString v = I18n::text (value.c_str ());
         if (label == "Line numbers" && p.lineNumbers) {
            v = T ("N%1, step %2").arg (p.lineStart).arg (p.lineStep);
            if (p.lineDigits > 0) {
               v += T (", %1 digits").arg (p.lineDigits);
            }
            if (p.lineWrap > 0) {
               v += T (", up to %1").arg (p.lineWrap);
            }
         } else if (label == "Decimals") {
            v = QString::number (p.decimals) + (p.trimZeros ? QString () : T (", fixed")) + (p.decimalPoint ? T (", always a point") : QString ());
         } else if (label == "Z axis") {
            v = T ("safe %1 mm, depth %2 mm, tabs %3 mm").arg (p.zSafe).arg (p.zDepth).arg (p.zTab);
         }
         html += QStringLiteral ("<tr><td>%1:&nbsp;</td><td><b>%2</b></td></tr>").arg (I18n::text (label.c_str ()).toHtmlEscaped (), v.toHtmlEscaped ());
      }
      html += QStringLiteral ("</table>");
      if (!r.unsure.empty ()) {
         QStringList unsure;
         for (const std::string &u : r.unsure) {
            unsure << I18n::text (u.c_str ());
         }
         html += QStringLiteral ("<p>%1</p>").arg (T ("Not in the program, so as in the generic postprocessor: %1.").arg (unsure.join (QStringLiteral (", "))).toHtmlEscaped ());
      }
      html += QStringLiteral ("<p>%1</p>").arg (T ("On the right, the program it writes for this job, checked against the plan. Try the first one on scrap.").toHtmlEscaped ());
      *report = html;
   }
   return q (p.id);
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
   v->setContentsMargins (16, 14, 16, 12);
   v->setSpacing (12);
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
   lv->setContentsMargins (0, 0, 6, 0);
   lv->setSpacing (8);
   // Two ways to reach any machine: by its maker, or from one of its programs.
   auto *find = new QPushButton (Theme::icon (QStringLiteral ("search")), T ("Find my machine…"));
   find->setObjectName (QStringLiteral ("findMachine"));
   find->setToolTip (T ("Type the maker or the control of the machine: which postprocessor suits it and how the program gets there"));
   auto *learn = new QPushButton (Theme::icon (QStringLiteral ("open")), T ("Learn from a program…"));
   learn->setObjectName (QStringLiteral ("learnPost"));
   learn->setToolTip (T ("Open a program that your machine already runs (from its maker or another CAM): Nestalis writes the same way"));
   auto *manual = new QPushButton (Theme::icon (QStringLiteral ("doc")), T ("Read a manual…"));
   manual->setObjectName (QStringLiteral ("readManual"));
   manual->setToolTip (T ("Open the programming manual of the control (PDF): Nestalis, with an AI model on this computer if you want, finds how "
                          "the machine wants its programs, and shows the page of each finding"));
   auto *listCaption = new QLabel (T ("Postprocessors"));
   listCaption->setObjectName (QStringLiteral ("sectionTitle"));
   lv->addWidget (listCaption);
   list_ = new QListWidget;
   list_->setMinimumWidth (270);
   list_->setSpacing (1);
   // A long name ends in "…" (its whole name in the tip) rather than hiding under a scroll bar.
   list_->setHorizontalScrollBarPolicy (Qt::ScrollBarAlwaysOff);
   list_->setTextElideMode (Qt::ElideRight);
   list_->setWordWrap (false);
   list_->setItemDelegate (new FitRows (list_));
   lv->addWidget (list_, 1);
   connect (find, &QPushButton::clicked, this, [this] {
      MachineFinder finder (this);
      if (finder.exec () == QDialog::Accepted && !finder.chosenPost ().isEmpty ()) {
         saveShown ();
         select (finder.chosenPost ());
      }
   });
   connect (learn, &QPushButton::clicked, this, [this] {
      const QString path = QFileDialog::getOpenFileName (this, T ("A program of your machine"), QString (),
                                                         T ("CNC programs (*.nc *.ngc *.tap *.txt *.cnc *.gcode *.mpf *.esi *.iso *.din *.eia *.plt *.dxf);;All files (*)"));
      if (path.isEmpty ()) {
         return;
      }
      QString report;
      const QString id = learnFrom (path, &report);
      if (id.isEmpty ()) {
         QMessageBox::warning (this, T ("Learn from a program"), report);
         return;
      }
      QMessageBox box (QMessageBox::Information, T ("Learn from a program"), report, QMessageBox::Ok, this);
      box.setTextFormat (Qt::RichText);
      box.exec ();
   });
   connect (manual, &QPushButton::clicked, this, [this] {
      ManualDialog dialog (this);
      if (dialog.exec () == QDialog::Accepted && !dialog.created ().isEmpty ()) {
         saveShown ();
         reload (dialog.created ());
      }
   });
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
   // Ways to get the one of your machine, under the list.
   lv->addSpacing (6);
   auto *getCaption = new QLabel (T ("Is your machine not in the list?"));
   getCaption->setObjectName (QStringLiteral ("sectionTitle"));
   lv->addWidget (getCaption);
   for (QPushButton *b : {find, learn, manual}) {
      b->setStyleSheet (QStringLiteral ("text-align: left; padding-left: 10px;"));
      lv->addWidget (b);
   }
   split->addWidget (left);

   // Middle: the settings, in tabs.
   form_ = new QWidget;
   auto *formLayout = new QVBoxLayout (form_);
   formLayout->setContentsMargins (6, 0, 6, 0);
   formLayout->setSpacing (8);
   description_ = new QLabel;
   description_->setWordWrap (true);
   lock_ = new QLabel;
   lock_->setObjectName (QStringLiteral ("muted"));
   lock_->setWordWrap (true);
   formLayout->addWidget (description_);
   formLayout->addWidget (lock_);
   tabs_ = new QTabWidget;
   tabs_->setObjectName (QStringLiteral ("postTabs"));
   formLayout->addWidget (tabs_, 1);
   auto page = [this] (const QString &title) {
      auto *inner = new QWidget;
      auto *layout = new QFormLayout (inner);
      layout->setContentsMargins (14, 14, 14, 14);
      layout->setVerticalSpacing (10);
      layout->setHorizontalSpacing (16);
      layout->setFieldGrowthPolicy (QFormLayout::AllNonFixedFieldsGrow);
      auto *scroll = new QScrollArea;
      scroll->setWidget (inner);
      scroll->setWidgetResizable (true);
      scroll->setFrameShape (QFrame::NoFrame);
      tabs_->addTab (scroll, title);
      return layout;
   };
   auto field = [this] (QWidget *w) {
      fields_.push_back (w);
      return w;
   };
   auto plain = [&field] (int height) {
      auto *t = new QPlainTextEdit;
      t->setFixedHeight (height);
      t->setFont (QFontDatabase::systemFont (QFontDatabase::FixedFont));
      field (t);
      return t;
   };

   // ---- Format: how each line is written
   QFormLayout *f = page (T ("Format"));
   name_ = new QLineEdit;
   extension_ = new QLineEdit;
   extension_->setMaximumWidth (90);
   field (name_);
   field (extension_);
   f->addRow (T ("Name"), name_);
   f->addRow (T ("File extension"), extension_);
   lineNumbers_ = new QCheckBox (T ("Line numbers (N10, N20…)"));
   lineStart_ = new QSpinBox;
   lineStart_->setRange (0, 100000);
   lineStep_ = new QSpinBox;
   lineStep_->setRange (1, 1000);
   auto *numbers = new QHBoxLayout;
   numbers->setSpacing (10); // "from" and "step" were stuck to what is before them
   numbers->addWidget (field (lineNumbers_));
   numbers->addWidget (new QLabel (T ("from")));
   numbers->addWidget (field (lineStart_));
   numbers->addWidget (new QLabel (T ("step")));
   numbers->addWidget (field (lineStep_));
   f->addRow (numbers);
   lineDigits_ = new QSpinBox;
   lineDigits_->setRange (0, 8);
   lineDigits_->setSpecialValueText (T ("as they come"));
   lineDigits_->setToolTip (T ("N0010 rather than N10: some controls want every number with the same digits"));
   lineWrap_ = new QSpinBox;
   lineWrap_->setRange (0, 99999999);
   lineWrap_->setSpecialValueText (T ("never"));
   lineWrap_->setToolTip (T ("Old controls count up to N9999: after that the numbers start again"));
   // Wide enough for "as they come" and "never" in every language (the box showed part of it).
   for (QSpinBox *box : {lineDigits_, lineWrap_}) {
      box->setMinimumWidth (box->fontMetrics ().horizontalAdvance (box->specialValueText ()) + 2 * 8 + 24 + 10);
   }
   auto *numbers2 = new QHBoxLayout;
   numbers2->setSpacing (10);
   numbers2->addWidget (new QLabel (T ("digits")));
   numbers2->addWidget (field (lineDigits_));
   numbers2->addWidget (new QLabel (T ("start again after")));
   numbers2->addWidget (field (lineWrap_), 1);
   f->addRow (numbers2);
   comments_ = new QComboBox;
   comments_->addItem (T ("( in brackets )"));
   comments_->addItem (T ("; after a semicolon"));
   comments_->addItem (T ("No comments"));
   ascii_ = new QCheckBox (T ("ASCII only (no accents)"));
   f->addRow (T ("Comments"), field (comments_));
   f->addRow (QString (), field (ascii_));
   decimals_ = new QSpinBox;
   decimals_->setRange (0, 6);
   trimZeros_ = new QCheckBox (T ("Remove trailing zeros (X12.5)"));
   decimalPoint_ = new QCheckBox (T ("Always a decimal point (X10.)"));
   decimalPoint_->setToolTip (T ("Old Fanuc and similar controls read X10 as 0.010 mm: with the point, X10. is 10 mm"));
   twoDigits_ = new QCheckBox (T ("Two-digit codes (G00, G01, M03)"));
   spaces_ = new QCheckBox (T ("Spaces between words (G1 X10 Y20)"));
   spaces_->setToolTip (T ("Without them, G1X10Y20: shorter programs for controls with little memory"));
   crlf_ = new QCheckBox (T ("Windows line ends (CR LF)"));
   crlf_->setToolTip (T ("Some controls and DNC links want each line to end in CR LF"));
   f->addRow (T ("Decimals"), field (decimals_));
   f->addRow (QString (), field (trimZeros_));
   f->addRow (QString (), field (decimalPoint_));
   f->addRow (QString (), field (twoDigits_));
   f->addRow (QString (), field (spaces_));
   f->addRow (QString (), field (crlf_));

   // ---- Moves: units, coordinates, arcs
   f = page (T ("Moves"));
   units_ = new QComboBox;
   units_->addItem (T ("Millimetres (G21)"));
   units_->addItem (T ("Inches (G20)"));
   units_->setToolTip (T ("In inches, coordinates and feeds are written in inches; G21/G71 in the setup become G20/G70"));
   coordinates_ = new QComboBox;
   coordinates_->addItem (T ("Absolute (G90)"));
   coordinates_->addItem (T ("Incremental (G91): each move from the previous point"));
   f->addRow (T ("Units"), field (units_));
   f->addRow (T ("Coordinates"), field (coordinates_));
   arcs_ = new QCheckBox (T ("G2/G3 arcs (instead of many straight segments)"));
   arcTolerance_ = new DecimalSpinBox;
   arcTolerance_->setRange (0.001, 1.0);
   arcTolerance_->setDecimals (3);
   arcTolerance_->setSingleStep (0.01);
   arcTolerance_->setSuffix (T (" mm"));
   arcCentre_ = new QComboBox;
   arcCentre_->addItem (T ("I J from the start of the arc (most controls)"));
   arcCentre_->addItem (T ("I J: the centre's coordinates"));
   arcCentre_->addItem (T ("R: the radius (arcs over half a turn in two)"));
   f->addRow (QString (), field (arcs_));
   f->addRow (T ("Arc tolerance"), field (arcTolerance_));
   f->addRow (T ("Arc centre"), field (arcCentre_));
   modalCodes_ = new QCheckBox (T ("G0/G1 only when the motion changes"));
   modalCoordinates_ = new QCheckBox (T ("X or Y only when it changes"));
   f->addRow (T ("Modal words"), field (modalCodes_));
   f->addRow (QString (), field (modalCoordinates_));
   essiUnit_ = new DecimalSpinBox;
   essiUnit_->setRange (0.0001, 10.0);
   essiUnit_->setDecimals (4);
   essiUnit_->setSingleStep (0.01);
   essiUnit_->setToolTip (T ("ESSI moves are whole numbers of this unit: 0.1 mm on most controls, 0.01 mm or 0.001 in on others"));
   f->addRow (T ("ESSI unit"), field (essiUnit_));

   // ---- Beam: on, off, engraving, pierce, kerf
   f = page (T ("Beam"));
   beamOn_ = new QLineEdit;
   beamOff_ = new QLineEdit;
   powerScale_ = new QSpinBox;
   powerScale_->setRange (1, 100000);
   powerScale_->setToolTip (T ("S value at full power: 1000 in GRBL, 100 if it is a percentage, 255 on some lasers…"));
   f->addRow (T ("Switch on (beam, torch, spindle)"), field (beamOn_));
   f->addRow (T ("Off"), field (beamOff_));
   f->addRow (T ("Maximum power ({power})"), field (powerScale_));
   markOn_ = new QLineEdit;
   markOff_ = new QLineEdit;
   markOff_->setPlaceholderText (T ("as switching off"));
   markOff_->setToolTip (T ("Plasma markers have their own codes: M09 on, M10 off on Hypertherm, 9 and 10 in ESSI"));
   afterMarks_ = new QLineEdit;
   f->addRow (T ("Engrave"), field (markOn_));
   f->addRow (T ("End of an engraving stroke"), field (markOff_));
   f->addRow (T ("After engraving"), field (afterMarks_));
   pierceDwell_ = new QCheckBox (T ("Pierce dwell"));
   dwell_ = new QLineEdit;
   dwell_->setToolTip (T ("{s} seconds, {ms} milliseconds, {cs} hundredths of a second"));
   auto *dwell = new QHBoxLayout;
   dwell->addWidget (field (pierceDwell_));
   dwell->addWidget (field (dwell_), 1);
   f->addRow (T ("Pierce"), dwell);
   machineKerf_ = new QCheckBox (T ("The machine offsets the kerf (G41)"));
   machineKerf_->setToolTip (T ("The program follows the exact outline of the part and the control offsets the tool "
                                "with its kerf table. Otherwise the program is already offset and G41/G42 is not used."));
   kerfOn_ = new QLineEdit;
   kerfOff_ = new QLineEdit;
   auto *kerf = new QHBoxLayout;
   kerf->addWidget (field (kerfOn_));
   kerf->addWidget (new QLabel (T ("when finished")));
   kerf->addWidget (field (kerfOff_));
   f->addRow (QString (), field (machineKerf_));
   f->addRow (T ("Kerf compensation"), kerf);

   // ---- Program: start, end, sheets
   f = page (T ("Program"));
   programStart_ = plain (58);
   setup_ = plain (58);
   programEnd_ = plain (58);
   programNumber_ = new QSpinBox;
   programNumber_->setRange (0, 99999);
   f->addRow (T ("Program start"), programStart_);
   f->addRow (T ("Program number ({program})"), field (programNumber_));
   f->addRow (T ("Setup"), setup_);
   f->addRow (T ("End of program"), programEnd_);
   sheetChange_ = new QLineEdit;
   filePerSheet_ = new QCheckBox (T ("One file per sheet"));
   f->addRow (T ("Between sheets"), field (sheetChange_));
   f->addRow (QString (), field (filePerSheet_));

   // ---- Events: lines at each point of the program
   f = page (T ("Events"));
   auto *events = new QLabel (T ("Lines written at each point of the program: choosing the cutting table for the material, "
                                 "lowering the torch, a gas, a mark… One per line. They can say {sheet} {sheets} {part} {item} "
                                 "{hole} {kind} {x} {y} {feed} {kerf} {material} {thickness} {width} {height} {date} {power} "
                                 "{program} {title} {s} {ms} {cs}."));
   events->setWordWrap (true);
   events->setObjectName (QStringLiteral ("muted"));
   events->setTextInteractionFlags (Qt::TextSelectableByMouse);
   f->addRow (events);
   sheetStart_ = plain (46);
   sheetEnd_ = plain (46);
   contourStart_ = plain (46);
   contourEnd_ = plain (46);
   holeStart_ = plain (46);
   holeEnd_ = plain (46);
   holeStart_->setPlaceholderText (T ("as a contour"));
   holeEnd_->setPlaceholderText (T ("as a contour"));
   f->addRow (T ("Start of each sheet"), sheetStart_);
   f->addRow (T ("End of each sheet"), sheetEnd_);
   f->addRow (T ("Before switching on"), contourStart_);
   f->addRow (T ("After switching off"), contourEnd_);
   f->addRow (T ("Before a hole"), holeStart_);
   f->addRow (T ("After a hole"), holeEnd_);
   smallHole_ = new DecimalSpinBox;
   smallHole_->setRange (0.0, 1000.0);
   smallHole_->setDecimals (1);
   smallHole_->setSuffix (T (" mm"));
   smallHole_->setSpecialValueText (T ("none"));
   smallHole_->setToolTip (T ("Holes smaller than this are cut slower: rounder holes on plasma and thick plate"));
   smallHoleFeed_ = new QSpinBox;
   smallHoleFeed_->setRange (1, 200);
   smallHoleFeed_->setSuffix (T (" % of the feed"));
   auto *small = new QHBoxLayout;
   small->addWidget (field (smallHole_));
   small->addWidget (field (smallHoleFeed_));
   f->addRow (T ("Small holes"), small);

   // ---- Z axis (routers)
   f = page (T ("Z axis"));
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
   f->addRow (QString (), field (useZ_));
   f->addRow (T ("Safe height"), field (zSafe_));
   f->addRow (T ("Cutting depth"), field (zDepth_));
   f->addRow (T ("Tab thickness"), field (zTab_));
   f->addRow (T ("Plunge feed"), field (plungeFeed_));
   f->addRow (T ("Spindle ({rpm})"), field (rpm_));
   form_->setMinimumWidth (470);
   split->addWidget (form_);

   // Right: the program.
   auto *right = new QWidget;
   auto *rv = new QVBoxLayout (right);
   rv->setContentsMargins (6, 0, 0, 0);
   rv->setSpacing (8);
   auto *programCaption = new QLabel (T ("The program it writes"));
   programCaption->setObjectName (QStringLiteral ("sectionTitle"));
   previewInfo_ = new QLabel;
   previewInfo_->setObjectName (QStringLiteral ("muted"));
   previewInfo_->setWordWrap (true);
   // Find in the program, copy it, or give it the whole window.
   auto *tools = new QHBoxLayout;
   tools->setSpacing (6);
   find_ = new QLineEdit;
   find_->setObjectName (QStringLiteral ("postFind"));
   find_->setPlaceholderText (T ("Find in the program (M07, G41…)"));
   find_->setClearButtonEnabled (true);
   auto *next = new QPushButton (T ("Next"));
   auto *copy = new QPushButton (T ("Copy"));
   copy->setToolTip (T ("Copies the whole program"));
   wide_ = new QPushButton (T ("Wider"));
   wide_->setObjectName (QStringLiteral ("postWide"));
   wide_->setCheckable (true);
   wide_->setToolTip (T ("Hides the settings to read the program at full width"));
   tools->addWidget (find_, 1);
   tools->addWidget (next);
   tools->addWidget (copy);
   tools->addWidget (wide_);
   preview_ = new QPlainTextEdit;
   preview_->setReadOnly (true);
   preview_->setLineWrapMode (QPlainTextEdit::NoWrap);
   preview_->setFont (QFontDatabase::systemFont (QFontDatabase::FixedFont));
   preview_->setMinimumWidth (320);
   check_ = new QLabel;
   check_->setObjectName (QStringLiteral ("postCheck"));
   check_->setWordWrap (true);
   check_->setTextFormat (Qt::RichText);
   check_->setToolTip (T ("Nestalis reads the program back and compares it with the cutting plan: every contour switched on "
                          "where it starts, the same length cut, in the same place, the beam off at the end"));
   rv->addWidget (programCaption);
   rv->addWidget (previewInfo_);
   rv->addWidget (check_);
   rv->addLayout (tools);
   rv->addWidget (preview_, 1);
   split->addWidget (right);
   split->setStretchFactor (0, 0);
   split->setStretchFactor (1, 1);
   split->setStretchFactor (2, 1);
   split->setHandleWidth (6);
   split->setChildrenCollapsible (false);
   split->setSizes ({290, 540, 520});
   v->addWidget (split, 1);
   auto findNext = [this] {
      const QString what = find_->text ().trimmed ();
      if (what.isEmpty ()) {
         return;
      }
      if (!preview_->find (what)) {
         // From the top again.
         QTextCursor top = preview_->textCursor ();
         top.movePosition (QTextCursor::Start);
         preview_->setTextCursor (top);
         preview_->find (what);
      }
   };
   connect (find_, &QLineEdit::returnPressed, this, findNext);
   connect (next, &QPushButton::clicked, this, findNext);
   connect (copy, &QPushButton::clicked, this, [this] { QApplication::clipboard ()->setText (preview_->toPlainText ()); });
   connect (wide_, &QPushButton::toggled, this, [this, left] (bool on) {
      form_->setVisible (!on);
      left->setVisible (!on);
      wide_->setText (on ? T ("Settings") : T ("Wider"));
   });

   auto *buttons = new QDialogButtonBox (QDialogButtonBox::Close);
   buttons->button (QDialogButtonBox::Close)->setText (T ("Close"));
   auto *use = buttons->addButton (T ("Use on this machine"), QDialogButtonBox::AcceptRole);
   use->setObjectName (QStringLiteral ("accent"));
   use->setAutoDefault (false);
   buttons->addButton (HelpDialog::button (QStringLiteral ("posts"), this), QDialogButtonBox::HelpRole);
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
   for (QLineEdit *e : {name_, extension_, kerfOn_, kerfOff_, beamOn_, beamOff_, markOn_, markOff_, afterMarks_, dwell_, sheetChange_}) {
      connect (e, &QLineEdit::textEdited, this, &PostDialog::edited);
   }
   for (QCheckBox *c : {lineNumbers_, ascii_, trimZeros_, decimalPoint_, twoDigits_, spaces_, crlf_, arcs_, modalCodes_, modalCoordinates_, machineKerf_,
                        pierceDwell_, filePerSheet_, useZ_}) {
      connect (c, &QCheckBox::toggled, this, &PostDialog::edited);
   }
   for (QSpinBox *s : {lineStart_, lineStep_, lineDigits_, lineWrap_, decimals_, powerScale_, programNumber_, rpm_, smallHoleFeed_}) {
      connect (s, QOverload<int>::of (&QSpinBox::valueChanged), this, &PostDialog::edited);
   }
   for (QDoubleSpinBox *s : {arcTolerance_, essiUnit_, smallHole_, zSafe_, zDepth_, zTab_, plungeFeed_}) {
      connect (s, QOverload<double>::of (&QDoubleSpinBox::valueChanged), this, &PostDialog::edited);
   }
   for (QPlainTextEdit *t : {programStart_, setup_, programEnd_, sheetStart_, sheetEnd_, contourStart_, contourEnd_, holeStart_, holeEnd_}) {
      connect (t, &QPlainTextEdit::textChanged, this, &PostDialog::edited);
   }
   for (QComboBox *c : {comments_, units_, coordinates_, arcCentre_}) {
      connect (c, QOverload<int>::of (&QComboBox::currentIndexChanged), this, &PostDialog::edited);
   }
   resize (1360, 840);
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
      item->setToolTip (q (posts_[i].name) + QStringLiteral ("\n") + (builtIn ? T ("Built-in: duplicate it to change it") : T ("Own: can be edited")));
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
   lineDigits_->setValue (p.lineDigits);
   lineWrap_->setValue (p.lineWrap);
   decimalPoint_->setChecked (p.decimalPoint);
   spaces_->setChecked (p.spaces);
   crlf_->setChecked (p.crlf);
   units_->setCurrentIndex (p.inches ? 1 : 0);
   coordinates_->setCurrentIndex (p.incremental ? 1 : 0);
   arcCentre_->setCurrentIndex (static_cast<int> (p.arcCentre));
   modalCodes_->setChecked (p.modalCodes);
   modalCoordinates_->setChecked (p.modalCoordinates);
   essiUnit_->setValue (p.essiUnit);
   markOff_->setText (q (p.markOff));
   sheetStart_->setPlainText (toText (p.sheetStart));
   sheetEnd_->setPlainText (toText (p.sheetEnd));
   contourStart_->setPlainText (toText (p.contourStart));
   contourEnd_->setPlainText (toText (p.contourEnd));
   holeStart_->setPlainText (toText (p.holeStart));
   holeEnd_->setPlainText (toText (p.holeEnd));
   smallHole_->setValue (p.smallHole);
   smallHoleFeed_->setValue (p.smallHoleFeed);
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
   // Built-ins are read-only; ESSI has some of the G-code settings, HP-GL and DXF almost none.
   const bool iso = p.dialect == PostProcessor::Dialect::Iso, essi = p.dialect == PostProcessor::Dialect::Essi;
   const std::vector<QWidget *> always {name_, extension_, filePerSheet_, crlf_};
   const std::vector<QWidget *> forEssi {beamOn_,      beamOff_,  markOn_,       markOff_,    afterMarks_,   pierceDwell_, dwell_,
                                         machineKerf_, kerfOn_,   kerfOff_,      programStart_, setup_,       programEnd_,  sheetChange_,
                                         sheetStart_,  sheetEnd_, contourStart_, contourEnd_, holeStart_,    holeEnd_,     arcs_,
                                         arcTolerance_, units_,   essiUnit_};
   auto in = [] (const std::vector<QWidget *> &v, QWidget *w) { return std::find (v.begin (), v.end (), w) != v.end (); };
   for (QWidget *w : fields_) {
      const bool applies = in (always, w) || (iso && w != essiUnit_) || (essi && in (forEssi, w));
      w->setEnabled (!builtIn && applies);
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
   p.lineDigits = lineDigits_->value ();
   p.lineWrap = lineWrap_->value ();
   p.decimalPoint = decimalPoint_->isChecked ();
   p.spaces = spaces_->isChecked ();
   p.crlf = crlf_->isChecked ();
   p.inches = units_->currentIndex () == 1;
   p.incremental = coordinates_->currentIndex () == 1;
   p.arcCentre = static_cast<PostProcessor::ArcCentre> (std::clamp (arcCentre_->currentIndex (), 0, 2));
   p.modalCodes = modalCodes_->isChecked ();
   p.modalCoordinates = modalCoordinates_->isChecked ();
   p.essiUnit = essiUnit_->value ();
   p.markOff = markOff_->text ().toStdString ();
   p.sheetStart = fromText (sheetStart_->toPlainText ());
   p.sheetEnd = fromText (sheetEnd_->toPlainText ());
   p.contourStart = fromText (contourStart_->toPlainText ());
   p.contourEnd = fromText (contourEnd_->toPlainText ());
   p.holeStart = fromText (holeStart_->toPlainText ());
   p.holeEnd = fromText (holeEnd_->toPlainText ());
   p.smallHole = smallHole_->value ();
   p.smallHoleFeed = smallHoleFeed_->value ();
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
   // The whole program, where it was being read.
   const int at = preview_->verticalScrollBar ()->value ();
   preview_->setPlainText (text);
   preview_->verticalScrollBar ()->setValue (at);
   // Read back and compared with the plan: a postprocessor of one's own proves it keeps the parts.
   check_->clear ();
   check_->setVisible (false);
   if (checker_ && !text.isEmpty ()) {
      const PostProcessor::Check c = checker_ (p);
      if (c.contours > 0) {
         const Theme::Palette &tc = Theme::colors ();
         check_->setText (QStringLiteral ("<span style='color:%1'>%2</span>")
                                .arg ((c.ok ? tc.success : tc.danger).name (), Posts::checkSummary (c).toHtmlEscaped ().replace (QLatin1Char ('\n'), QStringLiteral ("<br>"))));
         check_->setVisible (true);
      }
   }
}

void PostDialog::setChecker (std::function<PostProcessor::Check (const PostProcessor &)> check)
{
   checker_ = std::move (check);
   refreshPreview ();
}

QString PostDialog::checkText () const
{
   return check_->text ();
}

QString PostDialog::learnFrom (const QString &path, QString *report)
{
   saveShown ();
   QString text, error;
   const QString id = Posts::learnFromFile (path, &text, &error);
   if (id.isEmpty ()) {
      if (report) {
         *report = error;
      }
      return QString ();
   }
   reload (id);
   if (report) {
      *report = text;
   }
   return id;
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
