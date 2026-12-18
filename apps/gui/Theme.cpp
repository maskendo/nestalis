#include "Theme.hpp"

#include <QAbstractButton>
#include <QApplication>
#include <QFile>
#include <QFontDatabase>
#include <QPainter>
#include <QPainterPath>
#include <QPalette>
#include <QSettings>
#include <QStyleFactory>
#include <QWidget>
#include <QtMath>

#include <algorithm>
#include <cmath>
#include <vector>

#ifdef Q_OS_WIN
#include <windows.h>

#include <dwmapi.h>
#endif

namespace
{
QColor rgba (int r, int g, int b, double a)
{
   return QColor (r, g, b, static_cast<int> (std::lround (a * 255.0)));
}

Theme::Palette darkPalette ()
{
   Theme::Palette p;
   p.bg = QColor (0x0e, 0x10, 0x14);
   p.panel = QColor (0x14, 0x17, 0x1d);
   p.card = QColor (0x1a, 0x1e, 0x26);
   p.input = QColor (0x10, 0x13, 0x19);
   p.border = QColor (0x27, 0x2c, 0x37);
   p.borderStrong = QColor (0x3a, 0x42, 0x52);
   p.text = QColor (0xe7, 0xe9, 0xee);
   p.muted = QColor (0x8f, 0x98, 0xa8);
   p.disabled = QColor (0x5b, 0x63, 0x72);
   p.accent = QColor (0x5b, 0x8d, 0xef);
   p.accentHover = QColor (0x6f, 0x9c, 0xf5);
   p.accentPressed = QColor (0x4a, 0x79, 0xd6);
   p.checkedText = QColor (0xcf, 0xe0, 0xff);
   p.danger = QColor (0xe5, 0x48, 0x4d);
   p.dangerHover = QColor (0xee, 0x5b, 0x60);
   p.warning = QColor (0xf5, 0xa5, 0x24);
   p.success = QColor (0x3f, 0xb9, 0x84);
   p.button = QColor (0x21, 0x26, 0x31);
   p.buttonHover = QColor (0x2a, 0x30, 0x3d);
   p.buttonPressed = QColor (0x1b, 0x1f, 0x28);
   p.buttonDisabled = QColor (0x18, 0x1c, 0x23);
   p.buttonDisabledBorder = QColor (0x20, 0x24, 0x2d);
   p.primaryDisabled = QColor (0x25, 0x2a, 0x35);
   p.gradientA = QColor (0x5b, 0x8d, 0xef);
   p.gradientB = QColor (0x7c, 0x6c, 0xf2);
   p.gradientAHover = QColor (0x6f, 0x9c, 0xf5);
   p.gradientBHover = QColor (0x8e, 0x80, 0xf6);
   p.rowLine = QColor (0x20, 0x24, 0x2d);
   p.hover = rgba (255, 255, 255, 0.03);
   p.selection = rgba (91, 141, 239, 0.16);
   p.selectionStrong = rgba (91, 141, 239, 0.25);
   p.menuHover = QColor (0x26, 0x2c, 0x38);
   p.scroll = QColor (0x34, 0x3b, 0x49);
   p.scrollHover = QColor (0x48, 0x51, 0x6a);
   p.tooltip = QColor (0x23, 0x28, 0x34);
   p.canvas = QColor (0x0b, 0x0d, 0x11);
   p.sheet = QColor (0x1b, 0x1f, 0x28);
   p.sheetBorder = QColor (0x3a, 0x42, 0x52);
   p.gridMinor = QColor (0x17, 0x1b, 0x22);
   p.gridMajor = QColor (0x22, 0x27, 0x31);
   p.gridAxis = QColor (0x3a, 0x42, 0x52);
   p.shapeStroke = QColor (0x9c, 0xbd, 0xff);
   p.shapeFill = rgba (91, 141, 239, 0.43);
   p.invalidStroke = QColor (0xff, 0x8a, 0x8a);
   p.invalidFill = rgba (229, 72, 77, 0.43);
   return p;
}

Theme::Palette lightPalette ()
{
   Theme::Palette p;
   p.bg = QColor (0xf3, 0xf4, 0xf7);
   p.panel = QColor (0xfa, 0xfb, 0xfc);
   p.card = QColor (0xff, 0xff, 0xff);
   p.input = QColor (0xf5, 0xf6, 0xf8);
   p.border = QColor (0xe1, 0xe4, 0xea);
   p.borderStrong = QColor (0xc9, 0xcf, 0xd8);
   p.text = QColor (0x17, 0x1a, 0x21);
   p.muted = QColor (0x66, 0x6e, 0x7d);
   p.disabled = QColor (0xa6, 0xac, 0xb7);
   p.accent = QColor (0x3d, 0x6f, 0xe0);
   p.accentHover = QColor (0x52, 0x80, 0xe8);
   p.accentPressed = QColor (0x2f, 0x5b, 0xc4);
   p.checkedText = QColor (0x1e, 0x4f, 0xc2);
   p.danger = QColor (0xd9, 0x36, 0x3e);
   p.dangerHover = QColor (0xe4, 0x4b, 0x52);
   p.warning = QColor (0xb4, 0x6e, 0x0a);
   p.success = QColor (0x1a, 0x93, 0x5c);
   p.button = QColor (0xff, 0xff, 0xff);
   p.buttonHover = QColor (0xf0, 0xf2, 0xf6);
   p.buttonPressed = QColor (0xe5, 0xe8, 0xee);
   p.buttonDisabled = QColor (0xf6, 0xf7, 0xf9);
   p.buttonDisabledBorder = QColor (0xec, 0xee, 0xf2);
   p.primaryDisabled = QColor (0xe1, 0xe4, 0xea);
   p.gradientA = QColor (0x3d, 0x6f, 0xe0);
   p.gradientB = QColor (0x6a, 0x5a, 0xe6);
   p.gradientAHover = QColor (0x52, 0x80, 0xe8);
   p.gradientBHover = QColor (0x7c, 0x6d, 0xee);
   p.rowLine = QColor (0xee, 0xf0, 0xf3);
   p.hover = rgba (0, 0, 0, 0.03);
   p.selection = rgba (61, 111, 224, 0.10);
   p.selectionStrong = rgba (61, 111, 224, 0.16);
   p.menuHover = QColor (0xee, 0xf1, 0xf6);
   p.scroll = QColor (0xcd, 0xd2, 0xda);
   p.scrollHover = QColor (0xb1, 0xb8, 0xc3);
   p.tooltip = QColor (0xff, 0xff, 0xff);
   p.canvas = QColor (0xe9, 0xec, 0xf1);
   p.sheet = QColor (0xff, 0xff, 0xff);
   p.sheetBorder = QColor (0xb3, 0xbb, 0xc7);
   p.gridMinor = QColor (0xdf, 0xe3, 0xe9);
   p.gridMajor = QColor (0xd0, 0xd5, 0xdd);
   p.gridAxis = QColor (0xa3, 0xac, 0xba);
   p.shapeStroke = QColor (0x2f, 0x5f, 0xc4);
   p.shapeFill = rgba (61, 111, 224, 0.22);
   p.invalidStroke = QColor (0xd9, 0x36, 0x3e);
   p.invalidFill = rgba (217, 54, 62, 0.22);
   return p;
}

Theme::Mode currentMode = Theme::Mode::Dark;
Theme::Palette current = darkPalette ();

QString cssColor (const QColor &c)
{
   if (c.alpha () == 255) {
      return c.name (QColor::HexRgb);
   }
   return QStringLiteral ("rgba(%1, %2, %3, %4)").arg (c.red ()).arg (c.green ()).arg (c.blue ()).arg (c.alphaF (), 0, 'f', 3);
}

/// Draws one icon on a 24 x 24 grid. Strokes use round caps and joins.
void drawIcon (QPainter &p, const QString &name, const QColor &color)
{
   QPen pen (color, 1.8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
   p.setPen (pen);
   p.setBrush (Qt::NoBrush);

   const auto poly = [&] (std::initializer_list<QPointF> pts, bool closed = false) {
      QPainterPath path;
      bool first = true;
      for (const QPointF &pt : pts) {
         first ? path.moveTo (pt) : path.lineTo (pt);
         first = false;
      }
      if (closed) {
         path.closeSubpath ();
      }
      p.drawPath (path);
   };
   const auto line = [&] (double x0, double y0, double x1, double y1) { p.drawLine (QPointF (x0, y0), QPointF (x1, y1)); };
   const auto dot = [&] (double x, double y, double r) {
      p.save ();
      p.setPen (Qt::NoPen);
      p.setBrush (color);
      p.drawEllipse (QPointF (x, y), r, r);
      p.restore ();
   };

   if (name == QLatin1String ("open")) {
      poly ({{3, 19}, {3, 6}, {9, 6}, {11, 8.5}, {21, 8.5}, {21, 19}}, true);
   } else if (name == QLatin1String ("example")) {
      poly ({{12, 3.5}, {21, 8.5}, {12, 13.5}, {3, 8.5}}, true);
      poly ({{3, 12.5}, {12, 17.5}, {21, 12.5}});
      poly ({{3, 16.5}, {12, 21.5}, {21, 16.5}});
   } else if (name == QLatin1String ("draw")) {
      poly ({{4, 20}, {5, 15.5}, {16, 4.5}, {19.5, 8}, {8.5, 19}}, true);
      line (13.5, 7, 17, 10.5);
   } else if (name == QLatin1String ("edit")) {
      poly ({{4, 17}, {4.8, 13.5}, {14, 4.3}, {16.7, 7}, {7.5, 16.2}}, true);
      line (11, 20, 20, 20);
   } else if (name == QLatin1String ("remove")) {
      p.drawEllipse (QPointF (12, 12), 8.5, 8.5);
      line (8, 12, 16, 12);
   } else if (name == QLatin1String ("trash")) {
      line (4, 7, 20, 7);
      poly ({{9, 7}, {9, 4}, {15, 4}, {15, 7}});
      poly ({{6, 7}, {7, 20}, {17, 20}, {18, 7}});
      line (10, 11, 10, 16.5);
      line (14, 11, 14, 16.5);
   } else if (name == QLatin1String ("save")) {
      line (12, 3.5, 12, 15);
      poly ({{7, 10.5}, {12, 15.5}, {17, 10.5}});
      poly ({{4, 17}, {4, 20}, {20, 20}, {20, 17}});
   } else if (name == QLatin1String ("export")) {
      line (12, 15.5, 12, 4);
      poly ({{7, 8.5}, {12, 3.5}, {17, 8.5}});
      poly ({{4, 17}, {4, 20}, {20, 20}, {20, 17}});
   } else if (name == QLatin1String ("download")) {
      line (12, 3.5, 12, 15);
      poly ({{7, 10}, {12, 15}, {17, 10}});
      poly ({{4, 17}, {4, 20}, {20, 20}, {20, 17}});
   } else if (name == QLatin1String ("play")) {
      p.setBrush (color);
      poly ({{8, 5}, {19, 12}, {8, 19}}, true);
   } else if (name == QLatin1String ("pause")) {
      p.setBrush (color);
      p.drawRoundedRect (QRectF (6.5, 5.5, 4, 13), 1, 1);
      p.drawRoundedRect (QRectF (13.5, 5.5, 4, 13), 1, 1);
   } else if (name == QLatin1String ("route")) {
      // A path that visits three points, the travel between them dashed.
      p.drawEllipse (QPointF (6.5, 6.5), 3, 3);
      p.drawRect (QRectF (14.5, 14.5, 6, 6));
      QPen dashed = p.pen ();
      dashed.setDashPattern ({1.5, 2.0});
      p.save ();
      p.setPen (dashed);
      line (9.5, 6.5, 17.5, 6.5);
      line (17.5, 6.5, 17.5, 14.5);
      p.restore ();
      dot (4, 18, 1.6);
      line (4, 18, 14.5, 17.5);
   } else if (name == QLatin1String ("machine")) {
      // Sliders: the settings of the machine.
      line (4, 7, 20, 7);
      line (4, 12, 20, 12);
      line (4, 17, 20, 17);
      p.save ();
      p.setBrush (color);
      p.drawEllipse (QPointF (15, 7), 2.2, 2.2);
      p.drawEllipse (QPointF (8, 12), 2.2, 2.2);
      p.drawEllipse (QPointF (13, 17), 2.2, 2.2);
      p.restore ();
   } else if (name == QLatin1String ("code")) {
      poly ({{8, 6}, {3, 12}, {8, 18}});
      poly ({{16, 6}, {21, 12}, {16, 18}});
      line (13.5, 5, 10.5, 19);
   } else if (name == QLatin1String ("stop")) {
      p.setBrush (color);
      p.drawRoundedRect (QRectF (6.5, 6.5, 11, 11), 2, 2);
   } else if (name == QLatin1String ("random")) {
      p.drawRoundedRect (QRectF (4, 4, 16, 16), 3.5, 3.5);
      dot (8.6, 8.6, 1.4);
      dot (12, 12, 1.4);
      dot (15.4, 15.4, 1.4);
   } else if (name == QLatin1String ("undo")) {
      poly ({{8.5, 5}, {4, 9.5}, {8.5, 14}});
      QPainterPath path;
      path.moveTo (4, 9.5);
      path.lineTo (14, 9.5);
      path.arcTo (QRectF (9, 9.5, 10, 10), 90, -180);
      path.lineTo (10, 19.5);
      p.drawPath (path);
   } else if (name == QLatin1String ("redo")) {
      poly ({{15.5, 5}, {20, 9.5}, {15.5, 14}});
      QPainterPath path;
      path.moveTo (20, 9.5);
      path.lineTo (10, 9.5);
      path.arcTo (QRectF (5, 9.5, 10, 10), 90, 180);
      path.lineTo (14, 19.5);
      p.drawPath (path);
   } else if (name == QLatin1String ("plug")) {
      // A plug and its cable: connect to the machine.
      poly ({{8, 3.5}, {8, 8}});
      poly ({{16, 3.5}, {16, 8}});
      poly ({{5, 8}, {19, 8}, {19, 12}, {15.5, 15.5}, {8.5, 15.5}, {5, 12}, {5, 8}});
      line (12, 15.5, 12, 18.5);
      poly ({{12, 18.5}, {12, 20.5}, {17, 20.5}});
   } else if (name == QLatin1String ("globe")) {
      // A globe: languages.
      p.drawEllipse (QPointF (12, 12), 8.5, 8.5);
      p.drawEllipse (QPointF (12, 12), 3.8, 8.5);
      line (3.5, 12, 20.5, 12);
      line (5, 7.5, 19, 7.5);
      line (5, 16.5, 19, 16.5);
   } else if (name == QLatin1String ("send")) {
      // A paper plane: the programs go to the machine.
      poly ({{3, 11}, {21, 3}, {14.5, 21}, {11, 13}, {3, 11}});
      line (11, 13, 21, 3);
   } else if (name == QLatin1String ("viewer")) {
      // A tool path on a sheet: rapid dashed, cut solid, the pierce a dot.
      poly ({{3.5, 4.5}, {20.5, 4.5}, {20.5, 19.5}, {3.5, 19.5}, {3.5, 4.5}});
      poly ({{8, 15}, {8, 9}, {16, 9}, {16, 15}, {8, 15}});
      dot (8, 15, 1.6);
      p.save ();
      QPen dash = p.pen ();
      dash.setWidthF (1.2);
      dash.setDashPattern ({1.5, 1.8});
      p.setPen (dash);
      line (5.5, 17.5, 8, 15);
      p.restore ();
   } else if (name == QLatin1String ("log")) {
      // A logbook: a page with lines and a tick.
      poly ({{5.5, 3.5}, {18.5, 3.5}, {18.5, 20.5}, {5.5, 20.5}, {5.5, 3.5}});
      line (8.5, 8, 15.5, 8);
      line (8.5, 11.5, 15.5, 11.5);
      poly ({{8.5, 16}, {10.5, 18}, {15, 13.5}});
   } else if (name == QLatin1String ("keyboard")) {
      // A keyboard: frame, keys and the space bar.
      poly ({{2.5, 7}, {21.5, 7}, {21.5, 18}, {2.5, 18}, {2.5, 7}});
      for (double x : {6.0, 9.5, 13.0, 16.5}) {
         line (x, 10.5, x + 1, 10.5);
         line (x, 13.5, x + 1, 13.5);
      }
      line (8, 15.8, 16, 15.8);
   } else if (name == QLatin1String ("dims")) {
      // A dimension line with arrows over a box.
      poly ({{5, 11}, {19, 11}, {19, 20}, {5, 20}, {5, 11}});
      line (5, 4, 5, 8.5);
      line (19, 4, 19, 8.5);
      line (5.5, 6, 18.5, 6);
      poly ({{8, 4.5}, {5.5, 6}, {8, 7.5}});
      poly ({{16, 4.5}, {18.5, 6}, {16, 7.5}});
   } else if (name == QLatin1String ("heat")) {
      // A flame.
      QPainterPath flame;
      flame.moveTo (12, 21);
      flame.cubicTo (6.5, 21, 5, 16, 7.5, 12.5);
      flame.cubicTo (8.5, 14.5, 10, 15, 10, 15);
      flame.cubicTo (9, 10, 11.5, 6, 13.5, 3);
      flame.cubicTo (14, 7, 19.5, 10, 18.5, 15.5);
      flame.cubicTo (18, 19, 15.5, 21, 12, 21);
      p.drawPath (flame);
   } else if (name == QLatin1String ("compare")) {
      // Bars of different lengths: comparing.
      line (4, 6.5, 20, 6.5);
      line (4, 12, 14, 12);
      line (4, 17.5, 17, 17.5);
      line (4, 3.5, 4, 20.5);
   } else if (name == QLatin1String ("common")) {
      // Two parts sharing one cut line.
      poly ({{3.5, 6}, {12, 6}, {12, 18}, {3.5, 18}, {3.5, 6}});
      poly ({{12, 6}, {20.5, 6}, {20.5, 18}, {12, 18}});
      line (12, 3, 12, 21);
   } else if (name == QLatin1String ("library")) {
      // Three shapes on a shelf: the parts library.
      p.drawEllipse (QPointF (7, 13), 3.5, 3.5);
      poly ({{12, 9.5}, {16, 9.5}, {16, 16.5}, {12, 16.5}, {12, 9.5}});
      poly ({{17.5, 16.5}, {19.5, 9.5}, {21.5, 16.5}, {17.5, 16.5}});
      line (2.5, 19.5, 21.5, 19.5);
   } else if (name == QLatin1String ("engrave")) {
      // A laser beam writing "1" on a plate.
      line (12, 2.5, 12, 8);
      poly ({{3.5, 12}, {20.5, 12}, {20.5, 21}, {3.5, 21}, {3.5, 12}});
      poly ({{10.5, 15}, {12, 13.8}, {12, 19.2}});
      line (10.5, 19.2, 13.5, 19.2);
   } else if (name == QLatin1String ("barcode")) {
      // Bars of a barcode on a label.
      for (double x : {5.0, 7.0, 10.0, 11.5, 14.5, 17.0, 19.0}) {
         line (x, 6, x, 18);
      }
   } else if (name == QLatin1String ("text")) {
      // A capital T with serifs.
      poly ({{5, 7}, {5, 4}, {19, 4}, {19, 7}});
      line (12, 4, 12, 20);
      line (9, 20, 15, 20);
   } else if (name == QLatin1String ("image")) {
      // A picture: frame, sun and a mountain.
      poly ({{3.5, 5}, {20.5, 5}, {20.5, 19}, {3.5, 19}, {3.5, 5}});
      poly ({{3.5, 17}, {9, 11}, {13, 15}, {15.5, 12.5}, {20.5, 17.5}});
      p.drawEllipse (QPointF (15.5, 8.8), 1.6, 1.6);
   } else if (name == QLatin1String ("new")) {
      // A blank page with a plus.
      poly ({{6, 3.5}, {14, 3.5}, {18.5, 8}, {18.5, 20.5}, {6, 20.5}, {6, 3.5}});
      poly ({{14, 3.5}, {14, 8}, {18.5, 8}});
      line (12.25, 11, 12.25, 17.5);
      line (9, 14.25, 15.5, 14.25);
   } else if (name == QLatin1String ("workshop")) {
      // A clipboard with a check list: the work sheet for the operator.
      poly ({{5.5, 5}, {18.5, 5}, {18.5, 21}, {5.5, 21}, {5.5, 5}});
      poly ({{9, 3}, {15, 3}, {15, 6.5}, {9, 6.5}, {9, 3}});
      poly ({{8, 11}, {9.3, 12.4}, {11.5, 9.8}});
      line (13, 11, 16.5, 11);
      poly ({{8, 16}, {9.3, 17.4}, {11.5, 14.8}});
      line (13, 16, 16.5, 16);
   } else if (name == QLatin1String ("search")) {
      // A magnifying glass: the command palette.
      p.drawEllipse (QPointF (10.5, 10.5), 5.5, 5.5);
      line (14.5, 14.5, 20, 20);
   } else if (name == QLatin1String ("fill")) {
      // A grid of small squares filling a sheet.
      poly ({{3.5, 3.5}, {20.5, 3.5}, {20.5, 20.5}, {3.5, 20.5}, {3.5, 3.5}});
      for (double x : {6.5, 12.5}) {
         for (double y : {6.5, 12.5}) {
            poly ({{x, y}, {x + 4.5, y}, {x + 4.5, y + 4.5}, {x, y + 4.5}, {x, y}});
         }
      }
   } else if (name == QLatin1String ("remnant")) {
      // A sheet with its right part cut off along a dashed line: the remnant.
      poly ({{3.5, 5}, {20.5, 5}, {20.5, 19}, {3.5, 19}, {3.5, 5}});
      line (14, 3, 14, 6.5);
      line (14, 9.5, 14, 14.5);
      line (14, 17.5, 14, 21);
      line (16.5, 9, 19, 6.5);
      line (16.5, 13.5, 20, 10);
      line (16.5, 18, 20, 14.5);
   } else if (name == QLatin1String ("ruler")) {
      // A ruler laid diagonally: the measure tool.
      poly ({{3.5, 16}, {16, 3.5}, {20.5, 8}, {8, 20.5}, {3.5, 16}});
      line (7, 12.5, 9, 14.5);
      line (9.5, 10, 12.5, 13);
      line (12, 7.5, 14, 9.5);
      line (14.5, 5, 17.5, 8);
   } else if (name == QLatin1String ("tag")) {
      // A label: the part names on the sheet.
      poly ({{4, 5}, {13, 5}, {20, 12}, {13, 19}, {4, 19}, {4, 5}});
      dot (8.5, 12, 1.5);
   } else if (name == QLatin1String ("help")) {
      // A question mark in a circle.
      p.drawEllipse (QPointF (12, 12), 8.5, 8.5);
      QPainterPath q;
      q.moveTo (9.3, 9.6);
      q.cubicTo (9.3, 7.9, 10.6, 7.0, 12.0, 7.0);
      q.cubicTo (13.6, 7.0, 14.8, 8.0, 14.8, 9.5);
      q.cubicTo (14.8, 11.4, 12.2, 11.6, 12.2, 13.6);
      p.drawPath (q);
      p.drawPoint (QPointF (12.2, 16.6));
   } else if (name == QLatin1String ("table")) {
      // A grid: the cutting tables.
      poly ({{4, 5}, {20, 5}, {20, 19}, {4, 19}, {4, 5}});
      line (4, 9.5, 20, 9.5);
      line (4, 14, 20, 14);
      line (10, 5, 10, 19);
   } else if (name == QLatin1String ("doc")) {
      // A page with lines: the quote.
      poly ({{6, 3.5}, {14, 3.5}, {18.5, 8}, {18.5, 20.5}, {6, 20.5}, {6, 3.5}});
      poly ({{14, 3.5}, {14, 8}, {18.5, 8}});
      line (9, 12, 15.5, 12);
      line (9, 15, 15.5, 15);
      line (9, 18, 13, 18);
   } else if (name == QLatin1String ("fit")) {
      poly ({{4, 9}, {4, 4}, {9, 4}});
      poly ({{15, 4}, {20, 4}, {20, 9}});
      poly ({{20, 15}, {20, 20}, {15, 20}});
      poly ({{9, 20}, {4, 20}, {4, 15}});
   } else if (name == QLatin1String ("polygon")) {
      poly ({{4.5, 10}, {12.5, 4}, {20, 9.5}, {16.5, 19.5}, {7, 18}}, true);
   } else if (name == QLatin1String ("rectangle")) {
      p.drawRoundedRect (QRectF (3.5, 6, 17, 12), 1.5, 1.5);
   } else if (name == QLatin1String ("circle")) {
      p.drawEllipse (QPointF (12, 12), 8.5, 8.5);
   } else if (name == QLatin1String ("nodes")) {
      poly ({{5, 18}, {12, 6}, {19, 18}});
      p.setBrush (color);
      for (const QPointF &c : {QPointF (5, 18), QPointF (12, 6), QPointF (19, 18)}) {
         p.drawRect (QRectF (c.x () - 1.8, c.y () - 1.8, 3.6, 3.6));
      }
   } else if (name == QLatin1String ("rotate-right") || name == QLatin1String ("rotate-left")) {
      // Arc of a circle with an arrow head at its end, turning clockwise or anticlockwise.
      const bool cw = name == QLatin1String ("rotate-right");
      const double start = cw ? 225.0 : -45.0, span = cw ? -270.0 : 270.0, r = 7.0;
      QPainterPath arc;
      const QRectF circle (12 - r, 12 - r, 2 * r, 2 * r);
      arc.arcMoveTo (circle, start);
      arc.arcTo (circle, start, span);
      p.drawPath (arc);
      const double end = qDegreesToRadians (start + span), s = span < 0 ? -1.0 : 1.0;
      const QPointF tip (12 + r * std::cos (end), 12 - r * std::sin (end));
      const QPointF dir (-std::sin (end) * s, -std::cos (end) * s); // direction of travel at the end
      for (double side : {-1.0, 1.0}) {
         const double a = qDegreesToRadians (180.0 + side * 40.0);
         const QPointF back (dir.x () * std::cos (a) - dir.y () * std::sin (a), dir.x () * std::sin (a) + dir.y () * std::cos (a));
         p.drawLine (tip, tip + 3.8 * back);
      }
   } else if (name == QLatin1String ("mirror")) {
      // A shape and its reflection either side of a dashed axis.
      poly ({{10, 5}, {10, 19}, {3.5, 19}}, true);
      poly ({{14, 5}, {14, 19}, {20.5, 19}}, true);
      for (double y = 2.5; y < 22; y += 4.0) {
         line (12, y, 12, y + 2);
      }
   } else if (name == QLatin1String ("mirror-v")) {
      // The same, about a horizontal axis.
      poly ({{5, 10}, {19, 10}, {19, 3.5}}, true);
      poly ({{5, 14}, {19, 14}, {19, 20.5}}, true);
      for (double x = 2.5; x < 22; x += 4.0) {
         line (x, 12, x + 2, 12);
      }
   } else if (name == QLatin1String ("bend")) {
      // A plate folded along a dashed line.
      poly ({{3.5, 8}, {12, 8}, {20.5, 3.5}});
      poly ({{3.5, 16}, {12, 16}, {20.5, 11.5}});
      line (3.5, 8, 3.5, 16);
      line (20.5, 3.5, 20.5, 11.5);
      QPen dash = p.pen ();
      dash.setDashPattern ({1.4, 1.4});
      p.save ();
      p.setPen (dash);
      line (12, 8, 12, 16);
      p.restore ();
      line (12, 18.5, 12, 21);
      line (12, 2.5, 12, 5);
   } else if (name == QLatin1String ("shape")) {
      // A rectangle and a circle with a size typed in.
      p.drawRoundedRect (QRectF (3.5, 5.5, 10, 9), 1.5, 1.5);
      p.drawEllipse (QPointF (16, 15), 4.5, 4.5);
      line (3.5, 19.5, 9.5, 19.5);
      line (3.5, 18, 3.5, 21);
      line (9.5, 18, 9.5, 21);
   } else if (name == QLatin1String ("resize")) {
      // A box and the arrow that stretches it.
      p.drawRect (QRectF (3.5, 10.5, 10, 10));
      poly ({{11, 13}, {20.5, 3.5}});
      poly ({{14.5, 3.5}, {20.5, 3.5}, {20.5, 9.5}});
   } else if (name == QLatin1String ("fillet")) {
      // A corner, rounded.
      QPainterPath path;
      path.moveTo (4, 20.5);
      path.lineTo (4, 12);
      path.arcTo (QRectF (4, 4, 16, 16), 180, -90);
      path.lineTo (20.5, 4);
      p.drawPath (path);
      QPen dash = p.pen ();
      dash.setDashPattern ({1.3, 1.6});
      p.save ();
      p.setPen (dash);
      line (4, 12, 4, 4);
      line (4, 4, 12, 4);
      p.restore ();
   } else if (name == QLatin1String ("pattern")) {
      // Holes on a bolt circle.
      QPen thin = p.pen ();
      thin.setDashPattern ({1.3, 1.6});
      p.save ();
      p.setPen (thin);
      p.drawEllipse (QPointF (12, 12), 7, 7);
      p.restore ();
      for (int k = 0; k < 6; ++k) {
         const double a = qDegreesToRadians (90.0 + 60.0 * k);
         p.drawEllipse (QPointF (12 + 7 * std::cos (a), 12 - 7 * std::sin (a)), 2.1, 2.1);
      }
   } else if (name == QLatin1String ("shield")) {
      // A shield over the nozzle of the head.
      QPainterPath shield;
      shield.moveTo (12, 2.5);
      shield.lineTo (20, 5.5);
      shield.cubicTo (20, 12.5, 17, 18, 12, 21.5);
      shield.cubicTo (7, 18, 4, 12.5, 4, 5.5);
      shield.closeSubpath ();
      p.drawPath (shield);
      poly ({{9, 8}, {15, 8}, {13.5, 13}, {10.5, 13}}, true);
      line (12, 13, 12, 16.5);
   } else if (name == QLatin1String ("cube")) {
      // A box seen from a corner: the part in 3D.
      poly ({{12, 3.5}, {20, 8}, {20, 16.5}, {12, 21}, {4, 16.5}, {4, 8}, {12, 3.5}});
      line (4, 8, 12, 12.5);
      line (20, 8, 12, 12.5);
      line (12, 12.5, 12, 21);
   } else if (name == QLatin1String ("bend")) {
      // A channel (U) seen from its end, with its depth: a bent profile.
      poly ({{4, 7}, {4, 18}, {14, 18}, {14, 7}});
      line (4, 7, 9.5, 3.5);
      line (14, 7, 19.5, 3.5);
      line (14, 18, 19.5, 14.5);
      line (19.5, 3.5, 19.5, 14.5);
      QPen dash = p.pen ();
      dash.setDashPattern ({1.3, 1.6});
      p.save ();
      p.setPen (dash);
      line (4, 18, 9.5, 14.5);
      line (9.5, 14.5, 19.5, 14.5);
      line (9.5, 3.5, 9.5, 14.5);
      p.restore ();
   } else if (name == QLatin1String ("zones")) {
      // A sheet with a hatched zone in a corner and along an edge: zones to keep free.
      poly ({{3.5, 5}, {20.5, 5}, {20.5, 19}, {3.5, 19}, {3.5, 5}});
      poly ({{3.5, 5}, {7.5, 5}, {7.5, 19}});
      line (3.5, 9, 7.5, 5);
      line (3.5, 13, 7.5, 9);
      line (3.5, 17, 7.5, 13);
      line (5, 19, 7.5, 16.5);
      poly ({{14, 12}, {20.5, 12}, {20.5, 19}, {14, 19}, {14, 12}});
      line (14, 16, 18, 12);
      line (16.5, 19, 20.5, 15);
   } else if (name == QLatin1String ("urgent")) {
      // A stack of sheets with an arrow to the top one: urgent parts go on the first sheets.
      poly ({{3.5, 16}, {14.5, 16}, {14.5, 20.5}, {3.5, 20.5}, {3.5, 16}});
      line (3.5, 13, 14.5, 13);
      line (3.5, 10, 14.5, 10);
      line (18.5, 20.5, 18.5, 4.5);
      poly ({{15.5, 7.5}, {18.5, 4.5}, {21.5, 7.5}});
   } else if (name == QLatin1String ("check")) {
      // A part on a sheet of paper, ticked: the parts looked over.
      p.drawRoundedRect (QRectF (5, 3, 14, 18), 2, 2);
      line (8, 7.5, 16, 7.5);
      poly ({{8.5, 13.5}, {11, 16}, {15.5, 11}});
   } else if (name == QLatin1String ("drill")) {
      // A hole marked with a cross on its centre.
      p.drawEllipse (QPointF (12, 12), 7.5, 7.5);
      line (12, 7.5, 12, 16.5);
      line (7.5, 12, 16.5, 12);
   } else if (name == QLatin1String ("target")) {
      p.drawEllipse (QPointF (12, 12), 6.5, 6.5);
      line (12, 2.5, 12, 6);
      line (12, 18, 12, 21.5);
      line (2.5, 12, 6, 12);
      line (18, 12, 21.5, 12);
      dot (12, 12, 1.6);
   } else if (name == QLatin1String ("sheet-add") || name == QLatin1String ("sheet-remove")) {
      p.drawRoundedRect (QRectF (3.5, 5.5, 17, 13), 2, 2);
      line (8.5, 12, 15.5, 12);
      if (name == QLatin1String ("sheet-add")) {
         line (12, 8.5, 12, 15.5);
      }
   } else if (name == QLatin1String ("skeleton")) {
      // A sheet with two holes where parts were, cut up by a dashed grid.
      poly ({{3.5, 4.5}, {20.5, 4.5}, {20.5, 19.5}, {3.5, 19.5}, {3.5, 4.5}});
      p.drawRoundedRect (QRectF (6, 7, 4.5, 4.5), 1, 1);
      p.drawRoundedRect (QRectF (13.5, 12.5, 4.5, 4.5), 1, 1);
      QPen dash = p.pen ();
      dash.setStyle (Qt::DashLine);
      dash.setDashPattern ({1.5, 1.5});
      p.setPen (dash);
      line (12, 4.5, 12, 19.5);
      line (3.5, 12, 20.5, 12);
   } else if (name == QLatin1String ("close")) {
      line (7, 7, 17, 17);
      line (17, 7, 7, 17);
   } else if (name == QLatin1String ("expand")) { // a view over the whole window: arrows outwards
      poly ({{14, 4}, {20, 4}, {20, 10}});
      line (20, 4, 13.5, 10.5);
      poly ({{10, 20}, {4, 20}, {4, 14}});
      line (4, 20, 10.5, 13.5);
   } else if (name == QLatin1String ("collapse")) { // back beside the other: arrows inwards
      poly ({{13.5, 4.5}, {13.5, 10.5}, {19.5, 10.5}});
      line (13.5, 10.5, 20, 4);
      poly ({{10.5, 19.5}, {10.5, 13.5}, {4.5, 13.5}});
      line (10.5, 13.5, 4, 20);
   } else if (name == QLatin1String ("plus")) {
      line (12, 5, 12, 19);
      line (5, 12, 19, 12);
   } else if (name == QLatin1String ("chevron-right")) {
      poly ({{10, 7}, {15, 12}, {10, 17}});
   } else if (name == QLatin1String ("chevron")) {
      poly ({{7, 10}, {12, 15}, {17, 10}});
   } else if (name == QLatin1String ("formats")) {
      // Three sheets of different sizes, one behind the other: which format suits the job.
      poly ({{3.5, 9.5}, {13, 9.5}, {13, 20.5}, {3.5, 20.5}, {3.5, 9.5}});
      poly ({{7, 6.5}, {17, 6.5}, {17, 9.5}});
      line (17, 9.5, 17, 16.5);
      line (17, 16.5, 13, 16.5);
      poly ({{10.5, 3.5}, {20.5, 3.5}, {20.5, 13}, {17, 13}});
      line (10.5, 3.5, 10.5, 6.5);
   } else if (name == QLatin1String ("unnest")) {
      // A sheet with a part lifted out of it through the corner: un-nesting.
      poly ({{3.5, 8}, {16, 8}, {16, 20.5}, {3.5, 20.5}, {3.5, 8}});
      p.drawRoundedRect (QRectF (6.5, 13.5, 4.5, 4.5), 1, 1);
      line (11, 13, 20, 4);
      line (20, 4, 15, 4);
      line (20, 4, 20, 9);
   } else if (name == QLatin1String ("more")) {
      dot (6, 12, 1.7);
      dot (12, 12, 1.7);
      dot (18, 12, 1.7);
   } else if (name == QLatin1String ("parts")) {
      p.drawRoundedRect (QRectF (3.5, 3.5, 7.5, 7.5), 1.5, 1.5);
      p.drawEllipse (QPointF (16.75, 7.25), 3.9, 3.9);
      poly ({{3.5, 20.5}, {7.25, 13}, {11, 20.5}}, true);
      p.drawRoundedRect (QRectF (13, 13, 7.5, 7.5), 1.5, 1.5);
   } else if (name == QLatin1String ("sun")) {
      p.drawEllipse (QPointF (12, 12), 4, 4);
      for (int i = 0; i < 8; ++i) {
         const double a = M_PI / 4 * i;
         line (12 + 6.8 * std::cos (a), 12 + 6.8 * std::sin (a), 12 + 9 * std::cos (a), 12 + 9 * std::sin (a));
      }
   } else if (name == QLatin1String ("moon")) {
      QPainterPath disc;
      disc.addEllipse (QPointF (12, 12), 8, 8);
      QPainterPath bite;
      bite.addEllipse (QPointF (16.5, 8), 7, 7);
      p.drawPath (disc.subtracted (bite));
   }
}
QPixmap iconPixmap (const QString &name, const QColor &color)
{
   const int scale = 3; // drawn at 72 px so it stays sharp on high-DPI screens
   QPixmap pixmap (24 * scale, 24 * scale);
   pixmap.fill (Qt::transparent);
   QPainter painter (&pixmap);
   painter.setRenderHint (QPainter::Antialiasing, true);
   painter.scale (scale, scale);
   drawIcon (painter, name, color);
   painter.end ();
   pixmap.setDevicePixelRatio (scale);
   return pixmap;
}

/// The interface font, chosen once.
QString interfaceFamily ()
{
   static QString family;
   static bool done = false;
   if (done) {
      return family;
   }
   done = true;
#ifdef Q_OS_WIN
   // On Windows the system font is the one that renders best: it is hinted for ClearType at
   // small sizes, which a bundled font is not.
   if (QFontDatabase ().families ().contains (QStringLiteral ("Segoe UI"))) {
      family = QStringLiteral ("Segoe UI");
      return family;
   }
#endif
   for (const char *file : {":/theme/Inter-Regular.otf", ":/theme/Inter-Medium.otf", ":/theme/Inter-SemiBold.otf"}) {
      const int id = QFontDatabase::addApplicationFont (QString::fromLatin1 (file));
      if (id >= 0 && family.isEmpty ()) {
         const QStringList families = QFontDatabase::applicationFontFamilies (id);
         if (!families.isEmpty ()) {
            family = families.first ();
         }
      }
   }
   return family;
}
} // namespace

namespace Theme
{

const Palette &colors ()
{
   return current;
}

Mode mode ()
{
   return currentMode;
}

Notifier *notifier ()
{
   static Notifier instance;
   return &instance;
}

Mode savedMode ()
{
   QSettings settings;
   return settings.value (QStringLiteral ("theme"), QStringLiteral ("dark")).toString () == QLatin1String ("light") ? Mode::Light
                                                                                                                  : Mode::Dark;
}

void saveMode (Mode m)
{
   QSettings settings;
   settings.setValue (QStringLiteral ("theme"), m == Mode::Light ? QStringLiteral ("light") : QStringLiteral ("dark"));
}

void apply (QApplication &app, Mode m)
{
   currentMode = m;
   current = (m == Mode::Light) ? lightPalette () : darkPalette ();
   const Palette &c = current;

   QApplication::setStyle (QStyleFactory::create (QStringLiteral ("Fusion")));

   // ---- font
   const QString family = interfaceFamily ();
#ifdef __EMSCRIPTEN__
   // In a web browser there are no system fonts to take the Chinese characters from: the part
   // of Noto Sans SC that comes with the page (apps/web/fonts) takes over where the interface
   // font has no character.
   static const bool cjk = [&family] {
      const QStringList f = QFontDatabase::applicationFontFamilies (QFontDatabase::addApplicationFont (QStringLiteral (":/web/NotoSansSC-Nestalis.otf")));
      if (f.isEmpty ()) {
         return false;
      }
      for (const QString &base : {family, QFont ().defaultFamily ()}) {
         if (!base.isEmpty ()) {
            QFont::insertSubstitution (base, f.first ());
         }
      }
      return true;
   }();
   (void) cjk;
#endif
   QFont font = app.font ();
   if (!family.isEmpty ()) {
      font.setFamily (family);
   }
#ifdef Q_OS_WIN
   font.setPointSizeF (9.0);
#else
   font.setPointSizeF (9.5);
#endif
   app.setFont (font);

   // ---- palette: what the style sheet does not reach (item views, disabled text, links...)
   QPalette pal;
   pal.setColor (QPalette::Window, c.bg);
   pal.setColor (QPalette::WindowText, c.text);
   pal.setColor (QPalette::Base, c.input);
   pal.setColor (QPalette::AlternateBase, c.card);
   pal.setColor (QPalette::Text, c.text);
   pal.setColor (QPalette::Button, c.card);
   pal.setColor (QPalette::ButtonText, c.text);
   pal.setColor (QPalette::ToolTipBase, c.tooltip);
   pal.setColor (QPalette::ToolTipText, c.text);
   pal.setColor (QPalette::Highlight, c.accent);
   pal.setColor (QPalette::HighlightedText, Qt::white);
   pal.setColor (QPalette::Link, c.accent);
   pal.setColor (QPalette::PlaceholderText, c.muted);
   for (QPalette::ColorRole role : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText}) {
      pal.setColor (QPalette::Disabled, role, c.disabled);
   }
   app.setPalette (pal);

   // ---- style sheet, with the colours above substituted for its @tokens
   QFile file (QStringLiteral (":/theme/nestalis.qss"));
   if (file.open (QIODevice::ReadOnly)) {
      QString qss = QString::fromUtf8 (file.readAll ());
      std::vector<std::pair<QString, QColor>> tokens = {
         {"@bg", c.bg},
         {"@panel", c.panel},
         {"@card", c.card},
         {"@input", c.input},
         {"@border", c.border},
         {"@borderStrong", c.borderStrong},
         {"@text", c.text},
         {"@muted", c.muted},
         {"@disabled", c.disabled},
         {"@accent", c.accent},
         {"@accentHover", c.accentHover},
         {"@accentPressed", c.accentPressed},
         {"@checkedText", c.checkedText},
         {"@danger", c.danger},
         {"@dangerHover", c.dangerHover},
         {"@warning", c.warning},
         {"@success", c.success},
         {"@button", c.button},
         {"@buttonHover", c.buttonHover},
         {"@buttonPressed", c.buttonPressed},
         {"@buttonDisabled", c.buttonDisabled},
         {"@buttonDisabledBorder", c.buttonDisabledBorder},
         {"@primaryDisabled", c.primaryDisabled},
         {"@gradientA", c.gradientA},
         {"@gradientB", c.gradientB},
         {"@gradientAHover", c.gradientAHover},
         {"@gradientBHover", c.gradientBHover},
         {"@rowLine", c.rowLine},
         {"@hover", c.hover},
         {"@selection", c.selection},
         {"@selectionStrong", c.selectionStrong},
         {"@menuHover", c.menuHover},
         {"@scroll", c.scroll},
         {"@scrollHover", c.scrollHover},
         {"@tooltip", c.tooltip},
      };
      // Longest first, so that "@borderStrong" is not eaten by "@border".
      std::sort (tokens.begin (), tokens.end (), [] (const auto &a, const auto &b) { return a.first.size () > b.first.size (); });
      for (const auto &token : tokens) {
         qss.replace (token.first, cssColor (token.second));
      }
      // Menus, headers, item views and the status bar take their font from the system theme
      // rather than from QApplication::setFont(), so the family is also set through the sheet.
      if (!family.isEmpty ()) {
         qss.prepend (QStringLiteral ("QWidget { font-family: \"%1\"; }\n").arg (family));
      }
      app.setStyleSheet (qss);
   }

   emit notifier ()->changed ();
}

QIcon icon (const QString &name, const QColor &color)
{
   QIcon result;
   result.addPixmap (iconPixmap (name, color), QIcon::Normal);
   result.addPixmap (iconPixmap (name, current.disabled), QIcon::Disabled);
   return result;
}

QIcon icon (const QString &name)
{
   return icon (name, current.text);
}

void setIcon (QAbstractButton *button, const QString &name, bool onAccent)
{
   if (!button) {
      return;
   }
   button->setProperty ("themeIcon", name);
   button->setProperty ("themeIconOnAccent", onAccent);
   button->setIcon (icon (name, onAccent ? QColor (Qt::white) : current.text));
}

void refreshIcons (QWidget *root)
{
   if (!root) {
      return;
   }
   QList<QAbstractButton *> buttons = root->findChildren<QAbstractButton *> ();
   if (auto *self = qobject_cast<QAbstractButton *> (root)) {
      buttons << self;
   }
   for (QAbstractButton *button : buttons) {
      const QString name = button->property ("themeIcon").toString ();
      if (!name.isEmpty ()) {
         setIcon (button, name, button->property ("themeIconOnAccent").toBool ());
      }
   }
}

void applyTitleBar (QWidget *window)
{
#ifdef Q_OS_WIN
   if (!window) {
      return;
   }
   const HWND hwnd = reinterpret_cast<HWND> (window->winId ());
   const BOOL dark = isDark () ? TRUE : FALSE;
   // 20 = DWMWA_USE_IMMERSIVE_DARK_MODE (Windows 10 2004 and later); 19 on earlier Windows 10 builds.
   if (FAILED (DwmSetWindowAttribute (hwnd, 20, &dark, sizeof (dark)))) {
      DwmSetWindowAttribute (hwnd, 19, &dark, sizeof (dark));
   }
#else
   Q_UNUSED (window);
#endif
}

} // namespace Theme
