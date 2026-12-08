#pragma once
#include <QObject>
#include <QString>

class QHBoxLayout;
class QToolButton;
class QWidget;

/**
 * @brief A row of small buttons over the top right corner of a view: fit it, show it over the
 *        whole window (hiding the view beside it) and close it. The same in every view.
 */
class CornerTools : public QObject
{
public:
   explicit CornerTools (QWidget *host);

   /// A button with an icon of the theme and a tip; @p checkable for one that stays pressed.
   QToolButton *add (const QString &icon, const QString &tip, const QString &name, bool checkable = false);

protected:
   bool eventFilter (QObject *watched, QEvent *event) override;

private:
   void place ();

   QWidget *host_;
   QWidget *box_;
   QHBoxLayout *row_;
};

namespace CornerViews
{
/// The «over the whole window» button of a view: when pressed, @p others are hidden (and shown
/// again when released), and its icon and tip follow.
QToolButton *addExpand (CornerTools *tools, const QList<QWidget *> &others);
} // namespace CornerViews
