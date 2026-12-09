// Nestalis in a web browser: a first test of the nesting engine with Qt for WebAssembly.
// Open a DXF (or the example), choose the sheet and the copies, nest, look at the sheets and
// download them as SVG. Everything runs on the visitor's computer: nothing is sent anywhere.
#include "nestalis/Config.hpp"
#include "nestalis/NestingSolver.hpp"
#include "nestalis/io/DxfImport.hpp"

#include <QApplication>
#include <QElapsedTimer>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QSpinBox>
#include <QTimer>
#include <QVBoxLayout>
#include <QWidget>

#include <fstream>

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif

using namespace nestalis;

namespace
{
QPolygonF toQt (const Ring &ring)
{
   QPolygonF poly;
   for (const Point &p : ring) {
      poly << QPointF (p.x * Config::invSCALE (), p.y * Config::invSCALE ());
   }
   return poly;
}

/// The sheets, one under the other, with the parts placed on them.
class SheetsView : public QWidget
{
public:
   SheetsView () { setMinimumSize (500, 400); }

   void display (const std::vector<Part> &parts, const Solution &solution, double width, double height)
   {
      parts_ = parts;
      solution_ = solution;
      width_ = width;
      height_ = height;
      update ();
   }

   QString svg () const
   {
      const int sheets = std::max (1, solution_.binsUsed);
      const double gap = 20.0, total = sheets * height_ + (sheets - 1) * gap;
      QString out = QStringLiteral ("<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"%1mm\" height=\"%2mm\" viewBox=\"0 0 %1 %2\">\n")
                       .arg (width_)
                       .arg (total);
      for (int s = 0; s < sheets; ++s) {
         out += QStringLiteral ("<rect x=\"0\" y=\"%1\" width=\"%2\" height=\"%3\" fill=\"none\" stroke=\"#888\"/>\n")
                   .arg (s * (height_ + gap))
                   .arg (width_)
                   .arg (height_);
      }
      for (const SolutionItem &item : solution_.placements) {
         const Polygon shape = NestingSolver::placedShape (parts_[static_cast<size_t> (item.partIndex)], item);
         QString d;
         auto ring = [&] (const Ring &r) {
            for (size_t i = 0; i < r.size (); ++i) {
               d += QStringLiteral ("%1%2,%3 ")
                       .arg (i == 0 ? QStringLiteral ("M") : QStringLiteral ("L"))
                       .arg (r[i].x * Config::invSCALE (), 0, 'f', 3)
                       .arg (r[i].y * Config::invSCALE () + item.binIndex * (height_ + gap), 0, 'f', 3);
            }
            d += QStringLiteral ("Z ");
         };
         ring (shape.outer);
         for (const Ring &h : shape.holes) {
            ring (h);
         }
         out += QStringLiteral ("<path d=\"%1\" fill=\"#5b8def\" fill-opacity=\"0.35\" stroke=\"#2f5fb3\" fill-rule=\"evenodd\"/>\n").arg (d);
      }
      return out + QStringLiteral ("</svg>\n");
   }

protected:
   void paintEvent (QPaintEvent *) override
   {
      QPainter p (this);
      p.setRenderHint (QPainter::Antialiasing);
      p.fillRect (rect (), QColor (16, 20, 28));
      const int sheets = std::max (1, solution_.binsUsed);
      if (width_ <= 0 || height_ <= 0) {
         return;
      }
      const double gap = 20.0;
      const double total = sheets * height_ + (sheets - 1) * gap;
      const double scale = std::min ((width () - 40.0) / width_, (height () - 40.0) / total);
      p.translate (20, 20);
      p.scale (scale, scale);
      for (int s = 0; s < sheets; ++s) {
         p.setPen (QPen (QColor (90, 100, 120), 1.0 / scale));
         p.setBrush (QColor (34, 40, 52));
         p.drawRect (QRectF (0, s * (height_ + gap), width_, height_));
      }
      p.setPen (QPen (QColor (120, 170, 255), 1.2 / scale));
      p.setBrush (QColor (70, 120, 220, 110));
      for (const SolutionItem &item : solution_.placements) {
         const Polygon shape = NestingSolver::placedShape (parts_[static_cast<size_t> (item.partIndex)], item);
         QPainterPath path;
         path.setFillRule (Qt::OddEvenFill);
         path.addPolygon (toQt (shape.outer).translated (0, item.binIndex * (height_ + gap)));
         for (const Ring &h : shape.holes) {
            path.addPolygon (toQt (h).translated (0, item.binIndex * (height_ + gap)));
         }
         p.drawPath (path);
      }
   }

private:
   std::vector<Part> parts_;
   Solution solution_;
   double width_ {0.0}, height_ {0.0};
};

class Window : public QWidget
{
public:
   Window ()
   {
      setWindowTitle (QStringLiteral ("Nestalis web (prueba)"));
      auto *open = new QPushButton (QStringLiteral ("Abrir DXF…"));
      auto *example = new QPushButton (QStringLiteral ("Ejemplo"));
      width_ = new QSpinBox;
      height_ = new QSpinBox;
      copies_ = new QSpinBox;
      steps_ = new QSpinBox;
      for (QSpinBox *b : {width_, height_}) {
         b->setRange (50, 6000);
         b->setSuffix (QStringLiteral (" mm"));
      }
      width_->setValue (1000);
      height_->setValue (600);
      copies_->setRange (1, 50);
      copies_->setValue (4);
      steps_->setRange (0, 200);
      steps_->setValue (10);
      nest_ = new QPushButton (QStringLiteral ("▶ Nesting"));
      nest_->setEnabled (false);
      save_ = new QPushButton (QStringLiteral ("Descargar SVG"));
      save_->setEnabled (false);
      info_ = new QLabel (QStringLiteral ("Abre un DXF o el ejemplo. Todo se calcula en tu navegador: el dibujo no sale de tu ordenador."));
      info_->setWordWrap (true);
      info_->setObjectName (QStringLiteral ("info"));
      view_ = new SheetsView;

      auto *form = new QFormLayout;
      form->addRow (QStringLiteral ("Ancho de chapa"), width_);
      form->addRow (QStringLiteral ("Alto de chapa"), height_);
      form->addRow (QStringLiteral ("Copias de cada pieza"), copies_);
      form->addRow (QStringLiteral ("Pasos de mejora"), steps_);
      auto *side = new QVBoxLayout;
      auto *files = new QHBoxLayout;
      files->addWidget (open);
      files->addWidget (example);
      side->addLayout (files);
      side->addLayout (form);
      side->addWidget (nest_);
      side->addWidget (save_);
      side->addWidget (info_);
      side->addStretch ();
      auto *sideBox = new QWidget;
      sideBox->setLayout (side);
      sideBox->setFixedWidth (300);
      auto *row = new QHBoxLayout (this);
      row->addWidget (sideBox);
      row->addWidget (view_, 1);

      connect (open, &QPushButton::clicked, this, [this] {
         // In the browser: the browser's own "open file"; the content comes back here.
         QFileDialog::getOpenFileContent (QStringLiteral ("DXF (*.dxf *.DXF)"), [this] (const QString &name, const QByteArray &content) {
            if (!name.isEmpty ()) {
               load (QFileInfo (name).fileName (), content);
            }
         });
      });
      connect (example, &QPushButton::clicked, this, [this] {
         QFile f (QStringLiteral (":/example.dxf"));
         f.open (QIODevice::ReadOnly);
         load (QStringLiteral ("ejemplo.dxf"), f.readAll ());
      });
      connect (nest_, &QPushButton::clicked, this, [this] {
         info_->setText (QStringLiteral ("Calculando…"));
         nest_->setEnabled (false);
         QTimer::singleShot (30, this, [this] { run (); }); // the text shows before the work starts
      });
      connect (save_, &QPushButton::clicked, this, [this] {
         QFileDialog::saveFileContent (view_->svg ().toUtf8 (), QStringLiteral ("nesting.svg"));
      });
   }

   void demo ()
   {
      QFile f (QStringLiteral (":/example.dxf"));
      f.open (QIODevice::ReadOnly);
      load (QStringLiteral ("ejemplo.dxf"), f.readAll ());
      info_->setText (QStringLiteral ("Calculando…"));
      QTimer::singleShot (30, this, [this] { run (); });
   }

   void load (const QString &name, const QByteArray &content)
   {
      // The engine reads files: the content goes to a file in the browser's memory.
      const std::string path = "/tmp/input.dxf";
      std::ofstream (path, std::ios::binary).write (content.constData (), content.size ());
      DxfImportResult in = DxfImport::fromFile (path, QFileInfo (name).completeBaseName ().toStdString ());
      if (!in.error.empty () || in.parts.empty ()) {
         info_->setText (QStringLiteral ("No se pudo leer %1: %2").arg (name, QString::fromStdString (in.error)));
         return;
      }
      parts_ = in.parts;
      info_->setText (QStringLiteral ("%1: %2 piezas distintas. Pulsa Nesting.").arg (name).arg (parts_.size ()));
      nest_->setEnabled (true);
   }

   void run ()
   {
      std::vector<Part> parts = parts_;
      int total = 0;
      for (Part &p : parts) {
         p.copies *= copies_->value ();
         total += p.copies;
      }
      Bin bin;
      bin.id = "sheet";
      const i64 w = static_cast<i64> (width_->value ()) * Config::SCALE, h = static_cast<i64> (height_->value ()) * Config::SCALE;
      bin.boundary.outer = {{0, 0}, {w, 0}, {w, h}, {0, h}, {0, 0}};
      NestConfig cfg;
      cfg.spacing = 3 * Config::SCALE;
      cfg.margin = 5 * Config::SCALE;
      cfg.maxGenerations = steps_->value ();
      QElapsedTimer clock;
      clock.start ();
      const Solution solution = NestingSolver::solve (parts, bin, cfg);
      const qint64 ms = clock.elapsed ();
      view_->display (parts, solution, width_->value (), height_->value ());
      info_->setText (QStringLiteral ("%1 de %2 piezas en %3 chapa(s) · aprovechamiento %4 % · %5 s en tu navegador")
                         .arg (solution.placements.size ())
                         .arg (total)
                         .arg (solution.binsUsed)
                         .arg (solution.utilization * 100.0, 0, 'f', 1)
                         .arg (ms / 1000.0, 0, 'f', 1));
      nest_->setEnabled (true);
      save_->setEnabled (true);
   }

private:
   std::vector<Part> parts_;
   QSpinBox *width_, *height_, *copies_, *steps_;
   QPushButton *nest_, *save_;
   QLabel *info_;
   SheetsView *view_;
};
} // namespace

int main (int argc, char **argv)
{
   QApplication app (argc, argv);
   auto *w = new Window;
   w->showFullScreen (); // the whole page
#ifdef __EMSCRIPTEN__
   // page.html?demo: the example, nested at once (to try it, and for the checks).
   if (emscripten_run_script_int ("location.search.indexOf('demo') >= 0 ? 1 : 0")) {
      QTimer::singleShot (300, w, [w] { w->demo (); });
   }
#endif
   return app.exec ();
}
