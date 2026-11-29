#include "FlowLayout.hpp"

#include <QWidget>

#include <algorithm>

FlowLayout::FlowLayout (QWidget *parent, int spacing) : QLayout (parent), gap_ (spacing)
{
   setContentsMargins (0, 0, 0, 0);
}

FlowLayout::~FlowLayout ()
{
   for (QLayoutItem *item : items_) {
      delete item;
   }
}

void FlowLayout::addItem (QLayoutItem *item)
{
   items_.push_back (item);
}

int FlowLayout::count () const
{
   return static_cast<int> (items_.size ());
}

QLayoutItem *FlowLayout::itemAt (int index) const
{
   return index >= 0 && index < count () ? items_[static_cast<size_t> (index)] : nullptr;
}

QLayoutItem *FlowLayout::takeAt (int index)
{
   if (index < 0 || index >= count ()) {
      return nullptr;
   }
   QLayoutItem *item = items_[static_cast<size_t> (index)];
   items_.erase (items_.begin () + index);
   return item;
}

Qt::Orientations FlowLayout::expandingDirections () const
{
   return {};
}

bool FlowLayout::hasHeightForWidth () const
{
   return true;
}

int FlowLayout::heightForWidth (int width) const
{
   return arrange (QRect (0, 0, width, 0), false);
}

QSize FlowLayout::minimumSize () const
{
   QSize size;
   for (const QLayoutItem *item : items_) {
      size = size.expandedTo (item->minimumSize ());
   }
   const QMargins m = contentsMargins ();
   return size + QSize (m.left () + m.right (), m.top () + m.bottom ());
}

QSize FlowLayout::sizeHint () const
{
   return minimumSize ();
}

void FlowLayout::setGeometry (const QRect &rect)
{
   QLayout::setGeometry (rect);
   arrange (rect, true);
}

int FlowLayout::arrange (const QRect &rect, bool apply) const
{
   const QMargins m = contentsMargins ();
   const QRect area = rect.adjusted (m.left (), m.top (), -m.right (), -m.bottom ());
   // Rows first, so each can be stretched to the full width (the chips look like a block).
   std::vector<QLayoutItem *> visible;
   for (QLayoutItem *item : items_) {
      if (!item->isEmpty ()) {
         visible.push_back (item);
      }
   }
   // At most @p perRow items in a row, and only as many as fit.
   const auto split = [&] (size_t perRow) {
      std::vector<std::vector<QLayoutItem *>> rows (1);
      int x = 0;
      for (QLayoutItem *item : visible) {
         const int w = item->sizeHint ().width ();
         if (!rows.back ().empty () && (x + w > area.width () || rows.back ().size () >= perRow)) {
            rows.emplace_back ();
            x = 0;
         }
         rows.back ().push_back (item);
         x += w + gap_;
      }
      return rows;
   };
   std::vector<std::vector<QLayoutItem *>> rows = split (visible.size () + 1);
   // As many rows as that takes, but evened out: 3 + 2 + 2 rather than 3 + 3 + 1.
   if (rows.size () > 1) {
      const size_t r = rows.size (), base = visible.size () / r, extra = visible.size () % r;
      std::vector<std::vector<QLayoutItem *>> balanced (r);
      bool fits = true;
      size_t next = 0;
      for (size_t i = 0; i < r && fits; ++i) {
         int width = -gap_;
         for (size_t k = 0; k < base + (i < extra ? 1 : 0); ++k) {
            balanced[i].push_back (visible[next]);
            width += visible[next++]->sizeHint ().width () + gap_;
         }
         fits = width <= area.width ();
      }
      if (fits) {
         rows = std::move (balanced);
      }
   }
   int y = area.y ();
   for (const auto &row : rows) {
      if (row.empty ()) {
         continue;
      }
      int natural = 0, height = 0;
      for (QLayoutItem *item : row) {
         natural += item->sizeHint ().width ();
         height = std::max (height, item->sizeHint ().height ());
      }
      const int spare = std::max (0, area.width () - natural - gap_ * static_cast<int> (row.size () - 1));
      int left = area.x ();
      for (size_t i = 0; i < row.size (); ++i) {
         // The spare width shared out, so every row ends at the right edge.
         const int extra = spare / static_cast<int> (row.size ()) + (static_cast<int> (i) < spare % static_cast<int> (row.size ()) ? 1 : 0);
         const int w = row[i]->sizeHint ().width () + extra;
         if (apply) {
            row[i]->setGeometry (QRect (left, y, w, height));
         }
         left += w + gap_;
      }
      y += height + gap_;
   }
   return y - gap_ - area.y () + m.top () + m.bottom ();
}
