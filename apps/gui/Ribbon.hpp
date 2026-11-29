#pragma once
#include <QString>
#include <QWidget>

#include <initializer_list>
#include <vector>

class QAction;
class QHBoxLayout;
class QMenu;
class QToolButton;

/**
 * Tool ribbon under the menu bar: the most used commands, in labelled groups that follow the
 * order of the work (file, edit, parts, placement, view, cutting).
 *
 * Buttons are bound to the same QActions as the menus, so text, shortcuts, enabled and checked
 * states are always the same in both. Big buttons carry an icon over the text; small ones stack
 * in columns of up to three. When the window is too narrow the small buttons drop their text.
 */
class Ribbon : public QWidget
{
   Q_OBJECT

public:
   explicit Ribbon (QWidget *parent = nullptr);

   /// Starts a group; the buttons added next go in it.
   void beginGroup (const QString &caption);
   QToolButton *addLarge (QAction *action);
   /// Big button with a drop-down menu.
   QToolButton *addLargeMenu (const QString &text, const QString &icon, const QString &tip, QMenu *menu);
   /// The coloured main button (Anidar): white icon on the accent colour.
   QToolButton *addAccent (QAction *action);
   /// A column of small buttons.
   void addSmall (std::initializer_list<QAction *> actions);
   /// Space that pushes the following groups to the right edge.
   void addStretch ();

   /// Icon of an action by name; redrawn in the new colours when the theme changes.
   static void setIcon (QAction *action, const QString &name);
   void refreshIcons ();

protected:
   void resizeEvent (QResizeEvent *event) override;

private:
   void closeGroup ();
   void setCompact (bool compact);
   /// Narrower still: the big buttons show only their icon.
   void setTight (bool tight);
   bool tight () const { return tight_; }
   void syncAccent (QToolButton *button, QAction *action);

   QHBoxLayout *row_ {nullptr};
   QHBoxLayout *groupRow_ {nullptr}; ///< buttons of the open group
   std::vector<QToolButton *> small_;
   std::vector<std::pair<QToolButton *, QAction *>> accents_;
   std::vector<std::pair<QToolButton *, QString>> menuButtons_;
   bool compact_ {false};
   int fullWidth_ {0};
   int compactWidth_ {0}; ///< width it needs with the small buttons as icons
   bool tight_ {false}; ///< big buttons as icons too
   std::vector<QToolButton *> large_;
};
