#pragma once
#include <QDateTime>
#include <QDialog>
#include <QSizeF>
#include <QString>

#include <functional>
#include <optional>
#include <vector>

class QCheckBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QTableWidget;

/// A sheet, or a remnant, on the rack.
struct StockItem {
   bool remnant {false}; ///< a piece left over from a job, rather than a whole sheet
   QString material; ///< "Acero al carbono (S235)"...
   double thickness {2.0}; ///< mm
   double width {1000.0}, height {600.0}; ///< mm
   int quantity {1};
   QString location; ///< "Shelf 3", "Next to the saw"...
   QString note; ///< where it came from: "Retal de OT 2024-118"...
   QDateTime added;

   QString sizeText () const;
   double area () const { return width * height / 1e6 * quantity; } ///< m²
};

/// The stock of sheets and remnants, in a JSON file in the user's application data (almacen.json).
namespace Stock
{
QString path ();
std::vector<StockItem> load ();
bool save (const std::vector<StockItem> &items);
} // namespace Stock

/**
 * The rack: whole sheets and the remnants kept from earlier jobs, with material, thickness, size,
 * quantity and where they are. A sheet or remnant can be used for the job (its size becomes the
 * job's sheet), the remnant this job leaves can be kept, and the sheets a job takes can be taken
 * off the stock. Shared by every project of this computer.
 */
class StockDialog : public QDialog
{
   Q_OBJECT

public:
   struct Hooks {
      std::function<void (const StockItem &)> use; ///< take its size for the job's sheet
      /// The remnant this job leaves (last sheet), if there is one worth keeping.
      std::function<std::optional<StockItem> ()> remnant;
      std::function<int ()> sheetsUsed; ///< sheets the job takes
      std::function<QString ()> material; ///< the job's material, "Acero al carbono (S235)"
      std::function<double ()> thickness;
      std::function<QSizeF ()> largestPart; ///< to say which ones are big enough
   };
   explicit StockDialog (Hooks hooks, QWidget *parent = nullptr);

   void reload ();
   int shownCount () const;
   QString totalsText () const;
   void setFilter (const QString &text);
   void setOnlyThisMaterial (bool on);
   /// Selects the row of an entry (index into Stock::load ()).
   void selectItem (int index);
   /// The buttons, for the checks: true if something was done.
   bool useSelected ();
   bool keepRemnant ();
   bool takeJobSheets ();
   bool addItem (const StockItem &item);

private:
   void refresh ();
   int selected () const; ///< index into items_, or -1
   bool editItem (StockItem &item, const QString &title);

   Hooks hooks_;
   std::vector<StockItem> items_;
   std::vector<int> rows_;
   QLineEdit *filter_ {nullptr};
   QCheckBox *thisMaterial_ {nullptr};
   QTableWidget *table_ {nullptr};
   QLabel *totals_ {nullptr};
   QLabel *status_ {nullptr};
   QPushButton *use_ {nullptr};
   QPushButton *edit_ {nullptr};
   QPushButton *remove_ {nullptr};
   QPushButton *take_ {nullptr};
   QPushButton *keep_ {nullptr};
};
