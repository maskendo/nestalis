#pragma once
#include "nestalis/CutPlan.hpp"

#include <QWidget>

#include <vector>

/**
 * Where the machine time goes, sheet by sheet: one stacked bar per sheet with cutting, piercing,
 * marking and travel, all bars on the same scale. Hovering a bar tells its numbers; clicking it
 * asks to show that sheet.
 */
class TimeChart : public QWidget
{
   Q_OBJECT

public:
   explicit TimeChart (QWidget *parent = nullptr);

   void setPlans (const std::vector<nestalis::CutSheetPlan> &plans);

   /// Seconds per kind for one sheet: cut, pierce, mark, travel.
   struct Split {
      double cut {0}, pierce {0}, mark {0}, travel {0};
      double total () const { return cut + pierce + mark + travel; }
   };
   static Split split (const nestalis::CutSheetPlan &plan);
   const std::vector<Split> &splits () const { return splits_; }

   QSize sizeHint () const override;
   QSize minimumSizeHint () const override;

signals:
   void sheetClicked (int sheet);

protected:
   void paintEvent (QPaintEvent *event) override;
   void mouseMoveEvent (QMouseEvent *event) override;
   void mousePressEvent (QMouseEvent *event) override;
   void leaveEvent (QEvent *event) override;

private:
   int barAt (const QPoint &pos) const;
   QRectF barRect (int sheet) const;

   std::vector<Split> splits_;
   int hover_ {-1};
};
