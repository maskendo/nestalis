#pragma once
#include <QColor>
#include <QIcon>
#include <QObject>
#include <QString>

class QAbstractButton;
class QApplication;
class QWidget;

/**
 * Look and feel of the application: colours, font, style sheet and icons, in a dark and a light
 * variant that can be switched while the program runs.
 *
 * Everything visual lives here (and in theme/nestalis.qss) so that the rest of the code only
 * deals with behaviour. Code that paints by hand reads Theme::colors() every time it paints and
 * listens to Theme::notifier() to repaint when the theme changes.
 */
namespace Theme
{
enum class Mode
{
   Dark,
   Light
};

struct Palette {
   // Window chrome
   QColor bg, panel, card, input, border, borderStrong;
   QColor text, muted, disabled;
   QColor accent, accentHover, accentPressed, checkedText;
   QColor danger, dangerHover, warning, success;
   QColor button, buttonHover, buttonPressed, buttonDisabled, buttonDisabledBorder, primaryDisabled;
   QColor gradientA, gradientB, gradientAHover, gradientBHover;
   QColor rowLine, hover, selection, selectionStrong, menuHover, scroll, scrollHover, tooltip;
   // Drawing surfaces (nesting view and part editor)
   QColor canvas, sheet, sheetBorder, gridMinor, gridMajor, gridAxis;
   QColor shapeStroke, shapeFill, invalidStroke, invalidFill;
};

/// Colours of the current theme.
const Palette &colors ();

Mode mode ();
inline bool isDark ()
{
   return mode () == Mode::Dark;
}

/// Installs the style, palette, font and style sheet of @p mode. Can be called again at any time
/// to switch themes; Theme::notifier() then emits changed().
void apply (QApplication &app, Mode mode);

/// Theme stored in the user settings (dark the first time).
Mode savedMode ();
void saveMode (Mode mode);

/// Line icon by name ("open", "draw", "play"...), drawn in code so it stays sharp at any scale.
QIcon icon (const QString &name, const QColor &color);
QIcon icon (const QString &name);

/// Sets an icon on a button and remembers its name, so refreshIcons() can redraw it in the
/// colours of a new theme. @p onAccent: white icon for buttons with a coloured background.
void setIcon (QAbstractButton *button, const QString &name, bool onAccent = false);

/// Redraws the icons set with setIcon() on @p root and all its children.
void refreshIcons (QWidget *root);

/// Asks Windows for a title bar matching the theme (no effect on other systems).
void applyTitleBar (QWidget *window);

/// Emits changed() after every apply().
class Notifier : public QObject
{
   Q_OBJECT
signals:
   void changed ();
};
Notifier *notifier ();
} // namespace Theme
