#pragma once
#include <QAbstractButton>

/// On/off switch with its label on the right, painted with the colours of the current theme.
class ToggleSwitch : public QAbstractButton
{
   Q_OBJECT

public:
   explicit ToggleSwitch (const QString &text, QWidget *parent = nullptr);

   QSize sizeHint () const override;

protected:
   void paintEvent (QPaintEvent *event) override;
   void enterEvent (QEvent *event) override;
   void leaveEvent (QEvent *event) override;

private:
   bool hovered_ {false};
};
