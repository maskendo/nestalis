#pragma once
#include <QLayout>

#include <vector>

/// Lays its widgets out in rows, left to right, and wraps to a new row when the width runs out
/// (the chips of the cutting options). Every row is as tall as its tallest item.
class FlowLayout : public QLayout
{
   Q_OBJECT

public:
   explicit FlowLayout (QWidget *parent = nullptr, int spacing = 6);
   ~FlowLayout () override;

   void addItem (QLayoutItem *item) override;
   int count () const override;
   QLayoutItem *itemAt (int index) const override;
   QLayoutItem *takeAt (int index) override;
   Qt::Orientations expandingDirections () const override;
   bool hasHeightForWidth () const override;
   int heightForWidth (int width) const override;
   QSize minimumSize () const override;
   QSize sizeHint () const override;
   void setGeometry (const QRect &rect) override;

private:
   int arrange (const QRect &rect, bool apply) const;

   std::vector<QLayoutItem *> items_;
   int gap_ {6};
};
