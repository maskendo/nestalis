#include "ShapeImport.hpp"
#include "FileDialogs.hpp"
#include "I18n.hpp"
#include "DecimalSpinBox.hpp"
#include "Theme.hpp"

#include "nestalis/Config.hpp"
#include "nestalis/Geometry.hpp"
#include "nestalis/Outline.hpp"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFontComboBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QSlider>
#include <QSpinBox>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>
#include <map>

using namespace nestalis;

namespace
{
QString T (const char *text)
{
   return I18n::text (text); // in the language of the interface
}

constexpr double kScale = static_cast<double> (Config::SCALE);

QColor pastel (int index)
{
   const double golden = 0.618033988749895;
   return QColor::fromHsv (static_cast<int> (std::fmod (0.12 + index * golden, 1.0) * 359.0), 120, 235);
}

std::vector<Ring> ringsOf (const QPainterPath &path, double scale, QPointF offset = QPointF ())
{
   std::vector<Ring> rings;
   for (const QPolygonF &poly : path.toSubpathPolygons ()) {
      Ring ring;
      for (const QPointF &p : poly) {
         const Point q {static_cast<i64> (std::llround ((p.x () + offset.x ()) * scale)), static_cast<i64> (std::llround ((p.y () + offset.y ()) * scale))};
         if (ring.empty () || ring.back ().x != q.x || ring.back ().y != q.y) {
            ring.push_back (q);
         }
      }
      if (ring.size () > 1 && ring.front ().x == ring.back ().x && ring.front ().y == ring.back ().y) {
         ring.pop_back ();
      }
      if (ring.size () >= 3) {
         rings.push_back (std::move (ring));
      }
   }
   return rings;
}

QString sizeText (const std::vector<Polygon> &regions)
{
   if (regions.empty ()) {
      return QString ();
   }
   Box all = Geometry::boundingBox (regions[0].outer);
   for (const Polygon &r : regions) {
      const Box b = Geometry::boundingBox (r.outer);
      all.min_x = std::min (all.min_x, b.min_x);
      all.min_y = std::min (all.min_y, b.min_y);
      all.max_x = std::max (all.max_x, b.max_x);
      all.max_y = std::max (all.max_y, b.max_y);
   }
   const QLocale loc;
   return T ("%1 × %2 mm").arg (loc.toString ((all.max_x - all.min_x) / kScale, 'f', 0), loc.toString ((all.max_y - all.min_y) / kScale, 'f', 0));
}

int countUnits (const std::vector<Part> &parts)
{
   int n = 0;
   for (const Part &p : parts) {
      n += p.copies;
   }
   return n;
}
} // namespace

// =========================================================================== preview

RegionPreview::RegionPreview (QWidget *parent) : QWidget (parent)
{
   setMinimumSize (360, 180);
   setSizePolicy (QSizePolicy::Expanding, QSizePolicy::Expanding);
}

void RegionPreview::setRegions (std::vector<Polygon> regions, const QImage &image, const QRectF &imageRect)
{
   regions_ = std::move (regions);
   image_ = image;
   imageRect_ = imageRect;
   update ();
}

void RegionPreview::paintEvent (QPaintEvent *)
{
   const Theme::Palette &c = Theme::colors ();
   QPainter p (this);
   p.setRenderHint (QPainter::Antialiasing);
   p.setPen (QPen (c.border, 1));
   p.setBrush (c.input);
   p.drawRoundedRect (QRectF (rect ()).adjusted (0.5, 0.5, -0.5, -0.5), 8, 8);
   QRectF bounds = imageRect_;
   for (const Polygon &r : regions_) {
      const Box b = Geometry::boundingBox (r.outer);
      bounds = bounds.united (QRectF (QPointF (b.min_x, b.min_y), QPointF (b.max_x, b.max_y)));
   }
   if (bounds.isEmpty ()) {
      p.setPen (c.muted);
      p.drawText (rect (), Qt::AlignCenter, T ("(no preview)"));
      return;
   }
   const QRectF area = QRectF (rect ()).adjusted (14, 14, -14, -14);
   const double k = std::min (area.width () / bounds.width (), area.height () / bounds.height ());
   p.translate (area.center ());
   p.scale (k, k);
   p.translate (-bounds.center ());
   if (!image_.isNull ()) {
      p.setOpacity (0.35);
      p.drawImage (imageRect_, image_);
      p.setOpacity (1.0);
   }
   int i = 0;
   for (const Polygon &r : regions_) {
      QPainterPath path;
      path.setFillRule (Qt::OddEvenFill);
      auto ring = [&path] (const Ring &ring) {
         for (size_t j = 0; j < ring.size (); ++j) {
            j == 0 ? path.moveTo (ring[j].x, ring[j].y) : path.lineTo (ring[j].x, ring[j].y);
         }
         path.closeSubpath ();
      };
      ring (r.outer);
      for (const Ring &h : r.holes) {
         ring (h);
      }
      QColor fill = pastel (i++);
      fill.setAlpha (image_.isNull () ? 230 : 150);
      QPen pen (c.accent, 1.4);
      pen.setCosmetic (true);
      p.setPen (pen);
      p.setBrush (fill);
      p.drawPath (path);
   }
}

// =========================================================================== text

TextPartsDialog::TextPartsDialog (QWidget *parent) : QDialog (parent)
{
   setWindowTitle (T ("Text to parts"));
   auto *v = new QVBoxLayout (this);
   auto *intro = new QLabel (T ("Each letter of the text comes out as a part to cut: signs, 3D letters, names. Or a "
                                "plate with the text cut out."));
   intro->setWordWrap (true);
   intro->setObjectName (QStringLiteral ("muted"));
   v->addWidget (intro);

   auto *form = new QFormLayout;
   text_ = new QLineEdit (T ("NESTALIS"));
   font_ = new QFontComboBox;
   font_->setFontFilters (QFontComboBox::ScalableFonts);
   font_->setCurrentFont (QFont (QStringLiteral ("Arial")));
   bold_ = new QCheckBox (T ("Bold"));
   bold_->setChecked (true);
   auto *fontRow = new QHBoxLayout;
   fontRow->addWidget (font_, 1);
   fontRow->addWidget (bold_);
   height_ = new DecimalSpinBox;
   height_->setRange (5, 3000);
   height_->setDecimals (1);
   height_->setValue (120);
   height_->setSuffix (T (" mm"));
   height_->setToolTip (T ("Capital height (of an “H”)"));
   sets_ = new QSpinBox;
   sets_->setRange (1, 999);
   sets_->setToolTip (T ("How many times the whole text"));
   mode_ = new QComboBox;
   mode_->addItem (T ("Separate letters"));
   mode_->addItem (T ("Plate with the text cut out"));
   border_ = new DecimalSpinBox;
   border_->setRange (2, 500);
   border_->setDecimals (1);
   border_->setValue (20);
   border_->setSuffix (T (" mm"));
   border_->setEnabled (false);
   form->addRow (T ("Text"), text_);
   form->addRow (T ("Font"), fontRow);
   form->addRow (T ("Capital height"), height_);
   form->addRow (T ("Sets"), sets_);
   form->addRow (T ("Result"), mode_);
   form->addRow (T ("Plate edge"), border_);
   v->addLayout (form);
   preview_ = new RegionPreview;
   v->addWidget (preview_, 1);
   summary_ = new QLabel;
   summary_->setObjectName (QStringLiteral ("muted"));
   v->addWidget (summary_);
   auto *buttons = new QDialogButtonBox (QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
   buttons->button (QDialogButtonBox::Ok)->setText (T ("Add to the list"));
   buttons->button (QDialogButtonBox::Cancel)->setText (T ("Cancel"));
   v->addWidget (buttons);
   connect (buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
   connect (buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
   connect (text_, &QLineEdit::textChanged, this, &TextPartsDialog::rebuild);
   connect (font_, &QFontComboBox::currentFontChanged, this, &TextPartsDialog::rebuild);
   connect (bold_, &QCheckBox::toggled, this, &TextPartsDialog::rebuild);
   connect (height_, QOverload<double>::of (&QDoubleSpinBox::valueChanged), this, &TextPartsDialog::rebuild);
   connect (border_, QOverload<double>::of (&QDoubleSpinBox::valueChanged), this, &TextPartsDialog::rebuild);
   connect (sets_, QOverload<int>::of (&QSpinBox::valueChanged), this, &TextPartsDialog::rebuild);
   connect (mode_, QOverload<int>::of (&QComboBox::currentIndexChanged), this, [this] (int m) {
      border_->setEnabled (m == 1);
      rebuild ();
   });
   resize (600, 560);
   rebuild ();
}

void TextPartsDialog::setText (const QString &text)
{
   text_->setText (text);
}

void TextPartsDialog::setHeight (double mm)
{
   height_->setValue (mm);
}

void TextPartsDialog::setPlate (bool plate)
{
   mode_->setCurrentIndex (plate ? 1 : 0);
}

QString TextPartsDialog::sourceName () const
{
   return T ("text “%1”").arg (text_->text ().trimmed ());
}

void TextPartsDialog::rebuild ()
{
   parts_.clear ();
   const QString text = text_->text ();
   QFont font = font_->currentFont ();
   font.setBold (bold_->isChecked ());
   font.setPixelSize (1000); // large, so the curves are flattened finely
   font.setKerning (true);
   QPainterPath capital;
   capital.addText (0, 0, font, QStringLiteral ("H"));
   const double capHeight = std::max (1.0, capital.boundingRect ().height ());
   const double scale = height_->value () / capHeight * kScale; // font pixels -> internal units
   OutlineOptions options;
   options.simplify = 0.02 * kScale; // 0.02 mm
   options.minArea = 0.05 * kScale * kScale;

   // Letter by letter, so each part knows its letter.
   const QFontMetricsF metrics (font);
   std::vector<Polygon> regions;
   std::vector<std::string> names;
   std::vector<Ring> allRings;
   for (int i = 0; i < text.size (); ++i) {
      const QChar ch = text.at (i);
      if (ch.isSpace ()) {
         continue;
      }
      QPainterPath glyph;
      glyph.addText (metrics.horizontalAdvance (text.left (i)), 0, font, QString (ch));
      const std::vector<Ring> rings = ringsOf (glyph, scale);
      const std::vector<Polygon> letter = Outline::regions (rings, options);
      for (const Polygon &r : letter) {
         regions.push_back (r);
         names.push_back (T ("letter %1").arg (ch).toStdString ());
         allRings.push_back (r.outer);
         for (const Ring &h : r.holes) {
            allRings.push_back (h);
         }
      }
   }
   std::vector<Polygon> shown = regions;
   if (mode_->currentIndex () == 1 && !regions.empty ()) {
      // A plate around the text with the letters cut through: even-odd, so the letters are
      // holes and their insides islands. The islands fall out: only the plate is a part.
      Box all = Geometry::boundingBox (regions[0].outer);
      for (const Polygon &r : regions) {
         const Box b = Geometry::boundingBox (r.outer);
         all.min_x = std::min (all.min_x, b.min_x);
         all.min_y = std::min (all.min_y, b.min_y);
         all.max_x = std::max (all.max_x, b.max_x);
         all.max_y = std::max (all.max_y, b.max_y);
      }
      const i64 m = static_cast<i64> (border_->value () * kScale);
      std::vector<Ring> rings = allRings;
      rings.push_back (Ring {{all.min_x - m, all.min_y - m}, {all.max_x + m, all.min_y - m}, {all.max_x + m, all.max_y + m}, {all.min_x - m, all.max_y + m}});
      OutlineOptions evenOdd;
      evenOdd.nonZero = false;
      std::vector<Polygon> plate = Outline::regions (rings, evenOdd);
      std::sort (plate.begin (), plate.end (), [] (const Polygon &a, const Polygon &b) { return Geometry::area (a) > Geometry::area (b); });
      plate.resize (std::min<size_t> (plate.size (), 1));
      shown = plate;
      regions = plate;
      names = {T ("plate %1").arg (text.simplified ()).toStdString ()};
   }
   parts_ = Outline::toParts (regions, names, "letra");
   for (Part &p : parts_) {
      p.copies *= sets_->value ();
   }
   preview_->setRegions (shown);
   summary_->setText (parts_.empty () ? T ("Type a text.")
                                      : (parts_.size () == 1 && countUnits (parts_) == 1
                                               ? T ("1 part  ·  %1").arg (sizeText (shown))
                                               : T ("%1 %2, %3 in all  ·  %4")
                                                       .arg (parts_.size ())
                                                       .arg (parts_.size () == 1 ? T ("different part") : T ("different parts"))
                                                       .arg (countUnits (parts_))
                                                       .arg (sizeText (shown))));
}

// =========================================================================== image

ImagePartsDialog::ImagePartsDialog (QWidget *parent) : QDialog (parent)
{
   setWindowTitle (T ("Image to part"));
   auto *v = new QVBoxLayout (this);
   auto *intro = new QLabel (T ("Traces the outline of an image (a logo, a drawing, a photo on a plain background). "
                                "Dark is material; if the image has transparency, what is opaque. Each separate blob "
                                "is a part and gaps stay as holes."));
   intro->setWordWrap (true);
   intro->setObjectName (QStringLiteral ("muted"));
   v->addWidget (intro);
   auto *fileRow = new QHBoxLayout;
   auto *choose = new QPushButton (Theme::icon (QStringLiteral ("open")), T ("Choose image…"));
   file_ = new QLabel (T ("No image"));
   file_->setObjectName (QStringLiteral ("muted"));
   fileRow->addWidget (choose);
   fileRow->addWidget (file_, 1);
   v->addLayout (fileRow);
   auto *form = new QFormLayout;
   threshold_ = new QSlider (Qt::Horizontal);
   threshold_->setRange (1, 254);
   threshold_->setValue (128);
   invert_ = new QCheckBox (T ("Invert (light is material)"));
   smooth_ = new QSlider (Qt::Horizontal);
   smooth_->setRange (0, 40);
   smooth_->setValue (10);
   width_ = new DecimalSpinBox;
   width_->setRange (5, 5000);
   width_->setDecimals (1);
   width_->setValue (200);
   width_->setSuffix (T (" mm"));
   form->addRow (T ("Threshold"), threshold_);
   form->addRow (QString (), invert_);
   form->addRow (T ("Smoothing"), smooth_);
   form->addRow (T ("Width"), width_);
   v->addLayout (form);
   preview_ = new RegionPreview;
   v->addWidget (preview_, 1);
   summary_ = new QLabel;
   summary_->setObjectName (QStringLiteral ("muted"));
   v->addWidget (summary_);
   auto *buttons = new QDialogButtonBox (QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
   buttons->button (QDialogButtonBox::Ok)->setText (T ("Add to the list"));
   buttons->button (QDialogButtonBox::Cancel)->setText (T ("Cancel"));
   v->addWidget (buttons);
   connect (buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
   connect (buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
   connect (choose, &QPushButton::clicked, this, [this] {
      const QString path = FileDialogs::getOpenFileName (this, T ("Choose image"), QString (), T ("Images (*.png *.jpg *.jpeg *.bmp *.gif *.webp)"));
      if (!path.isEmpty ()) {
         loadImage (path);
      }
   });
   connect (threshold_, &QSlider::valueChanged, this, &ImagePartsDialog::rebuild);
   connect (smooth_, &QSlider::valueChanged, this, &ImagePartsDialog::rebuild);
   connect (invert_, &QCheckBox::toggled, this, &ImagePartsDialog::rebuild);
   connect (width_, QOverload<double>::of (&QDoubleSpinBox::valueChanged), this, &ImagePartsDialog::rebuild);
   resize (620, 600);
   rebuild ();
}

bool ImagePartsDialog::loadImage (const QString &path)
{
   QImage image (path);
   if (image.isNull ()) {
      file_->setText (T ("Could not read the image"));
      return false;
   }
   setImage (image, QFileInfo (path).completeBaseName ());
   file_->setText (QFileInfo (path).fileName ());
   return true;
}

void ImagePartsDialog::setImage (const QImage &image, const QString &name)
{
   // Tracing works on at most 800 pixels a side: plenty for cutting, fast to trace.
   image_ = image.width () > 800 || image.height () > 800 ? image.scaled (800, 800, Qt::KeepAspectRatio, Qt::SmoothTransformation) : image;
   image_ = image_.convertToFormat (QImage::Format_ARGB32);
   name_ = name;
   file_->setText (name);
   rebuild ();
}

void ImagePartsDialog::setWidth (double mm)
{
   width_->setValue (mm);
}

void ImagePartsDialog::setThreshold (int value)
{
   threshold_->setValue (value);
}

void ImagePartsDialog::setInverted (bool on)
{
   invert_->setChecked (on);
}

void ImagePartsDialog::rebuild ()
{
   parts_.clear ();
   if (image_.isNull ()) {
      preview_->setRegions ({});
      summary_->setText (T ("Choose a PNG, JPG or BMP image."));
      return;
   }
   const int w = image_.width (), h = image_.height ();
   const double perPixel = width_->value () / w * kScale; // internal units per pixel
   const int threshold = threshold_->value ();
   const bool invert = invert_->isChecked ();
   const bool alpha = image_.hasAlphaChannel ();
   // Runs of material, row by row; runs that repeat in the next row grow downwards.
   std::vector<Ring> rings;
   std::map<std::pair<int, int>, int> open; // (x0, x1) -> top row
   auto close = [&] (int x0, int x1, int top, int bottom) {
      const i64 X0 = static_cast<i64> (std::llround (x0 * perPixel)), X1 = static_cast<i64> (std::llround (x1 * perPixel));
      const i64 Y0 = static_cast<i64> (std::llround (top * perPixel)), Y1 = static_cast<i64> (std::llround (bottom * perPixel));
      rings.push_back (Ring {{X0, Y0}, {X1, Y0}, {X1, Y1}, {X0, Y1}});
   };
   for (int y = 0; y <= h; ++y) {
      std::map<std::pair<int, int>, int> next;
      if (y < h) {
         const QRgb *row = reinterpret_cast<const QRgb *> (image_.constScanLine (y));
         int x = 0;
         while (x < w) {
            auto inside = [&] (int px) {
               const QRgb c = row[px];
               if (alpha && qAlpha (c) < 128) {
                  return invert; // transparent: background (material when inverted)
               }
               const bool dark = qGray (c) < threshold;
               return dark != invert;
            };
            if (!inside (x)) {
               ++x;
               continue;
            }
            const int x0 = x;
            while (x < w && inside (x)) {
               ++x;
            }
            const auto key = std::make_pair (x0, x);
            const auto found = open.find (key);
            next[key] = found != open.end () ? found->second : y;
         }
      }
      for (const auto &run : open) {
         if (next.find (run.first) == next.end () || next[run.first] != run.second) {
            close (run.first.first, run.first.second, run.second, y);
         }
      }
      open = std::move (next);
   }
   OutlineOptions options;
   options.smooth = smooth_->value () > 0 ? 2 : 0;
   options.smoothReach = perPixel;
   options.simplify = (smooth_->value () / 20.0) * perPixel; // the corners are cut first: little more is needed
   options.minArea = 0.0005 * w * h * perPixel * perPixel; // specks: 0.05 % of the picture
   std::vector<Polygon> regions = Outline::regions (rings, options);
   // Reading order, so the names follow the picture: top to bottom, left to right.
   std::sort (regions.begin (), regions.end (), [] (const Polygon &a, const Polygon &b) {
      const Box ba = Geometry::boundingBox (a.outer), bb = Geometry::boundingBox (b.outer);
      return std::abs (ba.min_y - bb.min_y) > (ba.max_y - ba.min_y) / 2 ? ba.min_y < bb.min_y : ba.min_x < bb.min_x;
   });
   const std::string base = name_.isEmpty () ? std::string ("imagen") : name_.toStdString ();
   std::vector<std::string> names;
   for (size_t i = 0; i < regions.size (); ++i) {
      names.push_back (regions.size () == 1 ? base : base + " " + std::to_string (i + 1));
   }
   parts_ = Outline::toParts (regions, names, base);
   preview_->setRegions (regions, image_, QRectF (0, 0, w * perPixel, h * perPixel));
   int holes = 0;
   for (const Polygon &r : regions) {
      holes += static_cast<int> (r.holes.size ());
   }
   summary_->setText (regions.empty () ? T ("No outline was found: try another threshold or “Invert”.")
                                       : T ("%1 %2, %3 %4  ·  %5")
                                               .arg (parts_.size ())
                                               .arg (parts_.size () == 1 ? T ("part") : T ("parts"))
                                               .arg (holes)
                                               .arg (holes == 1 ? T ("hole") : T ("holes"))
                                               .arg (sizeText (regions)));
}
