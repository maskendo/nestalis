#pragma once
#include <QDoubleSpinBox>
#include <QLocale>

/**
 * A QDoubleSpinBox that takes both "1.5" and "1,5" as one and a half.
 *
 * With a Spanish (or any comma-decimal) locale, Qt reads the point as a thousands separator
 * and drops it: "1.20" becomes 120. Numbers typed from the numeric keypad, copied from a
 * datasheet or simply typed the English way then end up 10 or 100 times too big. Here the
 * point is always the decimal separator. In whole-number fields (speeds in mm/min) neither is a
 * decimal separator, so "4.500" and "4,500" both read as 4500.
 */
class DecimalSpinBox : public QDoubleSpinBox
{
   Q_OBJECT

public:
   using QDoubleSpinBox::QDoubleSpinBox;

   QValidator::State validate (QString &input, int &pos) const override
   {
      normalise (input);
      return QDoubleSpinBox::validate (input, pos);
   }

   double valueFromText (const QString &text) const override
   {
      QString t = text;
      normalise (t);
      return QDoubleSpinBox::valueFromText (t);
   }

   void fixup (QString &input) const override
   {
      normalise (input);
      QDoubleSpinBox::fixup (input);
   }

private:
   void normalise (QString &text) const
   {
      const QChar decimal = QString (locale ().decimalPoint ()).at (0); // a QChar in Qt 5, a QString in Qt 6
      const QChar other = decimal == QLatin1Char (',') ? QLatin1Char ('.') : QLatin1Char (',');
      if (decimals () == 0) {
         text.remove (decimal);
         text.remove (other);
         return;
      }
      // Only one decimal separator makes sense: the first of either becomes it, others go.
      bool seen = false;
      QString out;
      out.reserve (text.size ());
      for (QChar c : text) {
         if (c == decimal || c == other) {
            if (!seen) {
               out += decimal;
               seen = true;
            }
            continue;
         }
         out += c;
      }
      text = out;
   }
};
