#pragma once
#include <QDialog>
#include <QString>

#include <functional>

#include <vector>

class QLineEdit;
class QListWidget;
class QPushButton;
class QTextBrowser;
class QWidget;

/**
 * @brief The user manual, in the program: topics on the left (with a search), the topic on the
 *        right. Written in Markdown (docs/MANUAL.md, docs/MANUAL.es.md), one "## " section a topic,
 *        each with an id ("<!-- id: posts -->") that the windows use to open their own topic.
 *        Spanish in Spanish; the other languages read the English one.
 */
class HelpDialog : public QDialog
{
   Q_OBJECT

public:
   struct Topic {
      QString id, title, text;
   };
   /// The topics of the manual in the current language (English if it has none).
   static std::vector<Topic> topics ();

   explicit HelpDialog (const QString &topic = QString (), QWidget *parent = nullptr);
   /// Opens the manual (one window for the whole program) at a topic.
   static void open (const QString &topic, QWidget *parent);
   /// A «Help» button that opens the manual at a topic, for the bottom of a window.
   static QPushButton *button (const QString &topic, QWidget *parent);
   /// What a link "help:action-…" asks of the main window (the full list of shortcuts).
   static void setActionHandler (std::function<void (const QString &)> handler);

   void showTopic (const QString &id);
   QString current () const { return current_; }
   QString text () const;
   void search (const QString &words);
   int shownTopics () const;

private:
   std::vector<Topic> topics_;
   QString current_;
   QLineEdit *find_ {nullptr};
   QListWidget *list_ {nullptr};
   QTextBrowser *page_ {nullptr};
};
