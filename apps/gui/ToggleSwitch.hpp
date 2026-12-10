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
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
   void enterEvent (QEnterEvent *event) override;
#else
   void enterEvent (QEvent *event) override;
#endif
   void leaveEvent (QEvent *event) override;

private:
   bool hovered_ {false};
};
