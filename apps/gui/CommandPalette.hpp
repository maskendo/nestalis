#pragma once
#include <QDialog>

#include <vector>

class QAction;
class QLineEdit;
class QListWidget;
class QMenuBar;

/**
 * Command palette (Ctrl+K): type a few letters of what you want to do and press Enter. Every
 * command of the menus is there, with its menu, its shortcut and whether it can be used now.
 * Matching ignores case and accents and accepts the letters in order with gaps ("gpr" finds
 * "Guardar proyecto"). With nothing typed, the commands used last come first.
 */
class CommandPalette : public QDialog
{
   Q_OBJECT

public:
   explicit CommandPalette (QMenuBar *menus, QWidget *parent = nullptr);

   /// Shows the commands matching `text`, best first.
   void setFilter (const QString &text);
   /// Commands shown now, best first (their text, without "&").
   QStringList shownCommands () const;
   /// Runs the command in row `row` (after closing the palette). False if it is disabled.
   bool runRow (int row);

   /// How well `query` matches `text` (higher is better); -1 when it does not match at all.
   static int score (const QString &query, const QString &text);
   /// Lower case, no accents.
   static QString fold (const QString &text);

protected:
   bool eventFilter (QObject *watched, QEvent *event) override;
   void showEvent (QShowEvent *event) override;

private:
   struct Entry {
      QAction *action {nullptr};
      QString text; ///< without "&" and "…"
      QString path; ///< "Archivo"
      QString shortcut;
   };
   void collect (const QList<QAction *> &actions, const QString &path);
   void remember (const QString &text);

   QLineEdit *edit_ {nullptr};
   QListWidget *list_ {nullptr};
   std::vector<Entry> entries_;
   std::vector<int> shown_; ///< index in entries_ per row
};
