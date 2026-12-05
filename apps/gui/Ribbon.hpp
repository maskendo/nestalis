#pragma once
#include <QString>
#include <QWidget>

#include <initializer_list>
#include <vector>

class QAction;
class QHBoxLayout;
class QMenu;
class QTabWidget;
class QToolButton;

/**
 * Tool ribbon under the menu bar, in tabs that follow the steps of the work (start, parts,
 * placement, cutting, documents): each tab has few enough buttons to show them all with their
 * text. A few commands for any moment (find a command, language, theme) sit at the right of the tabs.
 *
 * Buttons are bound to the same QActions as the menus, so text, shortcuts, enabled and checked
 * states are always the same in both. Big buttons carry an icon over the text; small ones stack
 * in columns of up to three. Only when the window is too narrow do the buttons drop their text.
 */
class Ribbon : public QWidget
{
   Q_OBJECT

public:
   explicit Ribbon (QWidget *parent = nullptr);

   /// Starts a tab; the groups added next go in it.
   void beginTab (const QString &caption, const QString &tip = QString ());
   /// Small buttons with only their icon, at the right of the tabs (on every tab).
   void addCorner (std::initializer_list<QAction *> actions);
   int tabCount () const;
   int currentTab () const;
   void setCurrentTab (int index);
   QString tabText (int index) const;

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
   void showEvent (QShowEvent *event) override;

private:
   void closeGroup ();
   /// Text on every button that fits; less text only where the tab does not fit otherwise.
   void fit ();
   void setCompact (bool compact);
   /// Narrower still: the big buttons show only their icon.
   void setTight (bool tight);
   bool tight () const { return tight_; }
   void syncAccent (QToolButton *button, QAction *action);

   QTabWidget *tabs_ {nullptr};
   QHBoxLayout *corner_ {nullptr};
   QHBoxLayout *row_ {nullptr}; ///< groups of the open tab
   QHBoxLayout *groupRow_ {nullptr}; ///< buttons of the open group
   std::vector<QToolButton *> small_;
   std::vector<std::pair<QToolButton *, QAction *>> accents_;
   std::vector<std::pair<QToolButton *, QString>> menuButtons_;
   bool compact_ {false}; ///< small buttons as icons
   bool tight_ {false}; ///< big buttons as icons too
   std::vector<QToolButton *> large_;
};
