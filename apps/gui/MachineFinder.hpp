#pragma once
#include <QDialog>
#include <QString>

#include <vector>

class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;

/// Makers and controls of cutting machines, with the postprocessor that suits them and how their
/// programs get there. Names of makers and controls are not translated; the rest is.
namespace Machines
{
struct Entry {
   const char *maker; ///< "Bystronic", "Fangling", "LinuxCNC"…
   const char *kind; ///< "Fibre laser", "Plasma"… (English, translated when shown)
   const char *control; ///< what runs it: "ByVision", "F2100 / F2300"…
   const char *post; ///< id of the postprocessor ("" when none fits: the machine is driven like a printer)
   const char *how; ///< how the program gets there (English, translated when shown)
};
const std::vector<Entry> &all ();
/// The entries whose maker, control or kind contain every word of @p text (any case).
std::vector<Entry> search (const QString &text);
} // namespace Machines

/**
 * @brief «Find my machine»: type the maker or the control, and see the postprocessor to use and
 *        how the program gets to the machine.
 */
class MachineFinder : public QDialog
{
   Q_OBJECT

public:
   explicit MachineFinder (QWidget *parent = nullptr);
   /// The postprocessor of the machine chosen (empty if none).
   QString chosenPost () const { return chosen_; }

   // For tests.
   void setSearch (const QString &text);
   int shown () const;
   bool choose (int row);

private:
   void refresh ();
   void showEntry (int row);

   std::vector<Machines::Entry> entries_;
   QLineEdit *search_ {nullptr};
   QListWidget *list_ {nullptr};
   QLabel *detail_ {nullptr};
   QPushButton *use_ {nullptr};
   QString chosen_;
};
