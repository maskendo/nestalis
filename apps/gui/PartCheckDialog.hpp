#pragma once
#include "nestalis/Part.hpp"
#include "nestalis/PartCheck.hpp"

#include <QColor>
#include <QDialog>

#include <functional>
#include <vector>

class QLabel;
class QPushButton;
class QTableWidget;
class PartCheckPicture;

/// One part of the list, with the limits it is checked against.
struct PartCheckRow {
   nestalis::Part part;
   QColor color;
   nestalis::PartCheckParams params;
};

/**
 * @brief "Check the parts": what may not cut well in each part of the list (holes smaller than
 *        the thickness, thin webs, narrow slots, places thinner than the beam, parts bigger than
 *        the sheet or small enough to fall between the slats), shown on a picture of the part.
 */
class PartCheckDialog : public QDialog
{
   Q_OBJECT

public:
   struct Hooks {
      std::function<void (int row)> edit; ///< open the part in the editor
      double markHolesBelow {0.0}; ///< the machine's: holes under this are marked, not cut
      std::function<void (double)> setMarkHolesBelow; ///< change it
   };
   PartCheckDialog (std::vector<PartCheckRow> rows, Hooks hooks, QWidget *parent = nullptr);

   /// What was found, part by part (in the order of the list).
   const std::vector<std::vector<nestalis::PartIssue>> &issues () const { return issues_; }
   /// Parts with something to look at (a warning or an error).
   int partsToLook () const;
   void selectRow (int row);

   /// One line per issue, in the language of the interface.
   static QString describe (const nestalis::PartIssue &issue);
   /// A short summary for the list: "2 small holes · thin web", or "Fine".
   static QString summary (const std::vector<nestalis::PartIssue> &issues);

private:
   void showRow (int row);

   std::vector<PartCheckRow> rows_;
   std::vector<std::vector<nestalis::PartIssue>> issues_;
   Hooks hooks_;
   QTableWidget *table_ {nullptr};
   PartCheckPicture *picture_ {nullptr};
   QLabel *title_ {nullptr};
   QLabel *details_ {nullptr};
   QLabel *overall_ {nullptr};
   QPushButton *drill_ {nullptr};
   QPushButton *edit_ {nullptr};
};
