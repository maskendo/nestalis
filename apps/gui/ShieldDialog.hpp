#pragma once
#include "nestalis/CutPlan.hpp"
#include "nestalis/Part.hpp"

#include <QDialog>

#include <vector>

class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QSpinBox;
class SlatPicture;

/**
 * @brief Settings of the head shield: the slats of the table, the clearance the head keeps
 *        from pieces that may tip, the contours cut before freeing them, the micro-joints that
 *        hold the parts that would tip... With a live count of the job's parts and slugs that
 *        may tip with those values, and a picture of one on the slats.
 */
class ShieldDialog : public QDialog
{
   Q_OBJECT

public:
   ShieldDialog (const nestalis::CutParams &params, bool on, std::vector<nestalis::Part> parts, QWidget *parent = nullptr);

   /// @p base with the shield's settings as they are in the dialog.
   nestalis::CutParams params (nestalis::CutParams base) const;
   bool isOn () const;

   /// How many of @p parts (kinds) and of their hole slugs may tip with @p params.
   struct Estimate {
      int parts {0}, partsTip {0};
      int slugs {0}, slugsTip {0};
   };
   static Estimate estimate (const std::vector<nestalis::Part> &parts, const nestalis::CutParams &params);

private:
   void refresh ();

   nestalis::CutParams base_;
   std::vector<nestalis::Part> parts_;
   QCheckBox *on_ {nullptr};
   QDoubleSpinBox *pitch_ {nullptr};
   QComboBox *direction_ {nullptr};
   QDoubleSpinBox *clearance_ {nullptr};
   QDoubleSpinBox *range_ {nullptr};
   QSpinBox *joints_ {nullptr};
   QSpinBox *risk_ {nullptr};
   QDoubleSpinBox *minSize_ {nullptr};
   QLabel *estimate_ {nullptr};
   SlatPicture *picture_ {nullptr};
};
