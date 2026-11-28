#pragma once
#include "nestalis/Part.hpp"

#include <QDialog>
#include <QImage>
#include <QWidget>

#include <vector>

class QCheckBox;
class QComboBox;
class QFontComboBox;
class QLabel;
class QLineEdit;
class QSlider;
class QSpinBox;
class DecimalSpinBox;

/// Draws a set of regions (parts as they will be cut), scaled to fit, optionally over an image.
class RegionPreview : public QWidget
{
public:
   explicit RegionPreview (QWidget *parent = nullptr);
   /// Regions in internal units, y down; `image` (optional) spans `imageRect` in the same units.
   void setRegions (std::vector<nestalis::Polygon> regions, const QImage &image = QImage (), const QRectF &imageRect = QRectF ());
   QSize sizeHint () const override { return QSize (520, 260); }

protected:
   void paintEvent (QPaintEvent *event) override;

private:
   std::vector<nestalis::Polygon> regions_;
   QImage image_;
   QRectF imageRect_;
};

/**
 * Text to parts: the letters of a text in a font, at a given height, become parts (one per letter,
 * the dot of an "i" apart; repeated letters merge into one part with more copies). Or a plate with
 * the text cut through it: a sign or a stencil.
 */
class TextPartsDialog : public QDialog
{
   Q_OBJECT

public:
   explicit TextPartsDialog (QWidget *parent = nullptr);

   std::vector<nestalis::Part> parts () const { return parts_; }
   QString sourceName () const;

   // For tests and scripting.
   void setText (const QString &text);
   void setHeight (double mm);
   void setPlate (bool plate);

private:
   void rebuild ();

   QLineEdit *text_ {nullptr};
   QFontComboBox *font_ {nullptr};
   QCheckBox *bold_ {nullptr};
   DecimalSpinBox *height_ {nullptr};
   QSpinBox *sets_ {nullptr};
   QComboBox *mode_ {nullptr};
   DecimalSpinBox *border_ {nullptr};
   RegionPreview *preview_ {nullptr};
   QLabel *summary_ {nullptr};
   std::vector<nestalis::Part> parts_;
};

/**
 * Image to parts: traces the silhouette of a picture (a logo, a drawing, a photo with a plain
 * background). Dark pixels (or opaque ones, when the picture has transparency) are material.
 * Each separate blob is a part; holes stay holes; specks are ignored.
 */
class ImagePartsDialog : public QDialog
{
   Q_OBJECT

public:
   explicit ImagePartsDialog (QWidget *parent = nullptr);

   bool loadImage (const QString &path);
   void setImage (const QImage &image, const QString &name);
   void setWidth (double mm);
   void setThreshold (int value);
   void setInverted (bool on);

   std::vector<nestalis::Part> parts () const { return parts_; }
   QString sourceName () const { return name_; }

private:
   void rebuild ();

   QLabel *file_ {nullptr};
   QSlider *threshold_ {nullptr};
   QCheckBox *invert_ {nullptr};
   QSlider *smooth_ {nullptr};
   DecimalSpinBox *width_ {nullptr};
   RegionPreview *preview_ {nullptr};
   QLabel *summary_ {nullptr};
   QImage image_; ///< scaled for tracing
   QString name_;
   std::vector<nestalis::Part> parts_;
};
