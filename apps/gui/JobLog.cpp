#include "JobLog.hpp"
#include "FileDialogs.hpp"
#include "I18n.hpp"
#include "Theme.hpp"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QMessageBox>
#include <QPainter>
#include <QPushButton>
#include <QSaveFile>
#include <QStandardPaths>
#include <QTableWidget>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>
#include <set>

namespace
{
QString T (const char *text)
{
   return I18n::text (text); // in the language of the interface
}

QString duration (double seconds)
{
   const long s = std::lround (std::max (0.0, seconds));
   if (s < 60) {
      return T ("%1 s").arg (s);
   }
   if (s < 3600) {
      return T ("%1 min").arg (std::lround (s / 60.0));
   }
   return T ("%1 h %2 min").arg (s / 3600).arg ((s / 60) % 60);
}

QString monthName (const QDate &d)
{
   QString m = QLocale ().standaloneMonthName (d.month ());
   if (!m.isEmpty ()) {
      m[0] = m[0].toUpper ();
   }
   return T ("%1 %2").arg (m).arg (d.year ());
}

QJsonObject toJson (const JobRecord &r)
{
   QJsonObject o;
   o["fecha"] = r.when.toString (Qt::ISODate);
   o["trabajo"] = r.job;
   o["orden"] = r.order;
   o["cliente"] = r.customer;
   o["proyecto"] = r.projectPath;
   o["material"] = r.material;
   o["maquina"] = r.machine;
   o["postprocesador"] = r.post;
   o["chapas"] = r.sheets;
   o["piezas"] = r.parts;
   o["segundos"] = r.seconds;
   o["coste"] = r.cost;
   o["destino"] = r.destination;
   o["resultado"] = r.result;
   o["terminado"] = r.done;
   return o;
}

JobRecord fromJson (const QJsonObject &o)
{
   JobRecord r;
   r.when = QDateTime::fromString (o["fecha"].toString (), Qt::ISODate);
   r.job = o["trabajo"].toString ();
   r.order = o["orden"].toString ();
   r.customer = o["cliente"].toString ();
   r.projectPath = o["proyecto"].toString ();
   r.material = o["material"].toString ();
   r.machine = o["maquina"].toString ();
   r.post = o["postprocesador"].toString ();
   r.sheets = o["chapas"].toInt ();
   r.parts = o["piezas"].toInt ();
   r.seconds = o["segundos"].toDouble ();
   r.cost = o["coste"].toDouble ();
   r.destination = o["destino"].toString ();
   r.result = o["resultado"].toString ();
   r.done = o["terminado"].toBool (true);
   return r;
}
} // namespace

// =========================================================================== storage

QString JobLog::path ()
{
   const QString dir = QStandardPaths::writableLocation (QStandardPaths::AppDataLocation);
   return QDir (dir).filePath (QStringLiteral ("registro.json"));
}

std::vector<JobRecord> JobLog::load ()
{
   std::vector<JobRecord> out;
   QFile f (path ());
   if (!f.open (QIODevice::ReadOnly)) {
      return out;
   }
   const QJsonDocument doc = QJsonDocument::fromJson (f.readAll ());
   for (const QJsonValue &v : doc.object ()["trabajos"].toArray ()) {
      out.push_back (fromJson (v.toObject ()));
   }
   return out;
}

bool JobLog::save (const std::vector<JobRecord> &records)
{
   QDir ().mkpath (QFileInfo (path ()).absolutePath ());
   QJsonArray list;
   for (const JobRecord &r : records) {
      list.append (toJson (r));
   }
   QJsonObject root;
   root["formato"] = QStringLiteral ("nestalis-registro-1");
   root["trabajos"] = list;
   QSaveFile f (path ());
   if (!f.open (QIODevice::WriteOnly)) {
      return false;
   }
   f.write (QJsonDocument (root).toJson (QJsonDocument::Indented));
   return f.commit ();
}

bool JobLog::append (const JobRecord &record)
{
   std::vector<JobRecord> all = load ();
   all.push_back (record);
   // A workshop keeps years of jobs; the file stays small enough to read at once.
   if (all.size () > 20000) {
      all.erase (all.begin (), all.begin () + static_cast<long> (all.size () - 20000));
   }
   return save (all);
}

QByteArray JobLog::csv (const std::vector<JobRecord> &records)
{
   const QLocale loc;
   const bool comma = loc.decimalPoint () == QLatin1Char (',');
   const QChar sep = comma ? QLatin1Char (';') : QLatin1Char (',');
   auto field = [&] (QString s) {
      if (s.contains (sep) || s.contains (QLatin1Char ('"')) || s.contains (QLatin1Char ('\n'))) {
         s.replace (QLatin1String ("\""), QLatin1String ("\"\""));
         s = QLatin1Char ('"') + s + QLatin1Char ('"');
      }
      return s;
   };
   auto number = [&] (double v, int decimals) {
      QString s = QString::number (v, 'f', decimals);
      if (comma) {
         s.replace (QLatin1Char ('.'), QLatin1Char (','));
      }
      return s;
   };
   QStringList lines;
   lines << QStringList {T ("Date"), T ("Time of day"), T ("WO"), T ("Customer"), T ("Job"), T ("Material"), T ("Machine"), T ("Postprocessor"), T ("Sheets"), T ("Parts"),
                         T ("Minutes"), T ("Cost (€)"), T ("Destination"), T ("Result")}
                  .join (sep);
   for (const JobRecord &r : records) {
      lines << QStringList {r.when.date ().toString (QStringLiteral ("dd/MM/yyyy")), r.when.time ().toString (QStringLiteral ("HH:mm")), field (r.order), field (r.customer), field (r.job),
                            field (r.material), field (r.machine), field (r.post), QString::number (r.sheets), QString::number (r.parts),
                            number (r.seconds / 60.0, 1), number (r.cost, 2), field (r.destination), field (r.result)}
                     .join (sep);
   }
   return QByteArray ("\xEF\xBB\xBF") + lines.join (QStringLiteral ("\r\n")).toUtf8 () + "\r\n";
}

// =========================================================================== dialog

/// The last twelve months: machine hours a month (bars) and their cost (a line).
class JobLogChart : public QWidget
{
public:
   JobLogChart ()
   {
      setObjectName (QStringLiteral ("jobLogChart"));
      setMinimumHeight (140);
      connect (Theme::notifier (), &Theme::Notifier::changed, this, [this] { update (); });
   }

   void set (const std::vector<JobRecord> &records)
   {
      hours_.assign (12, 0.0);
      cost_.assign (12, 0.0);
      jobs_.assign (12, 0);
      const QDate now = QDate::currentDate ();
      for (const JobRecord &r : records) {
         const QDate d = r.when.date ();
         const int back = (now.year () - d.year ()) * 12 + now.month () - d.month ();
         if (back >= 0 && back < 12) {
            hours_[static_cast<size_t> (11 - back)] += r.seconds / 3600.0;
            cost_[static_cast<size_t> (11 - back)] += r.cost;
            ++jobs_[static_cast<size_t> (11 - back)];
         }
      }
      update ();
   }

   const std::vector<double> &hours () const { return hours_; }

protected:
   void paintEvent (QPaintEvent *) override
   {
      QPainter p (this);
      p.setRenderHint (QPainter::Antialiasing);
      const Theme::Palette &c = Theme::colors ();
      p.setPen (Qt::NoPen);
      p.setBrush (c.canvas);
      p.drawRoundedRect (rect (), 10, 10);
      p.setPen (c.muted);
      p.drawText (QRectF (rect ()).adjusted (12, 6, -12, 0), Qt::AlignLeft | Qt::AlignTop,
                  T ("Last 12 months: machine hours (bars) and their cost (line)"));
      if (hours_.empty ()) {
         return;
      }
      const QRectF area = QRectF (rect ()).adjusted (16, 40, -16, -22);
      const double maxH = std::max (0.1, *std::max_element (hours_.begin (), hours_.end ()));
      const double maxC = std::max (0.01, *std::max_element (cost_.begin (), cost_.end ()));
      const double slot = area.width () / 12.0;
      const QDate now = QDate::currentDate ();
      QPolygonF line;
      for (int i = 0; i < 12; ++i) {
         const double v = hours_[static_cast<size_t> (i)];
         const double h = v / maxH * area.height ();
         const QRectF bar (area.left () + i * slot + slot * 0.2, area.bottom () - h, slot * 0.6, h);
         QColor fill = c.accent;
         fill.setAlpha (i == 11 ? 235 : 150);
         p.setPen (Qt::NoPen);
         p.setBrush (fill);
         p.drawRoundedRect (bar, 3, 3);
         if (v > 0.0) {
            p.setPen (c.text);
            p.drawText (QRectF (bar.left () - 14, bar.top () - 15, bar.width () + 28, 14), Qt::AlignCenter,
                        QLocale ().toString (v, 'f', v < 10.0 ? 1 : 0) + T (" h"));
         }
         p.setPen (c.muted);
         p.drawText (QRectF (area.left () + i * slot, area.bottom () + 3, slot, 16), Qt::AlignCenter,
                     QLocale ().standaloneMonthName (now.addMonths (i - 11).month (), QLocale::ShortFormat));
         line << QPointF (area.left () + (i + 0.5) * slot, area.bottom () - cost_[static_cast<size_t> (i)] / maxC * area.height () * 0.9);
      }
      if (*std::max_element (cost_.begin (), cost_.end ()) > 0.0) {
         p.setPen (QPen (c.warning, 2.0));
         p.setBrush (Qt::NoBrush);
         p.drawPolyline (line);
         p.setBrush (c.warning);
         p.setPen (Qt::NoPen);
         for (const QPointF &q : line) {
            p.drawEllipse (q, 3.0, 3.0);
         }
      }
   }

private:
   std::vector<double> hours_, cost_;
   std::vector<int> jobs_;
};

JobLogDialog::JobLogDialog (std::function<void (const QString &)> openProject, QWidget *parent)
   : QDialog (parent), openProject_ (std::move (openProject))
{
   setWindowTitle (T ("Job log"));
   resize (1180, 700);
   auto *root = new QVBoxLayout (this);
   auto *intro = new QLabel (T ("Every job that goes to the machine is recorded here: when the program is exported, "
                                "left in the machine’s folder or sent by USB or network (with how it ended). It tells "
                                "what was cut, when and what it cost."));
   intro->setWordWrap (true);
   root->addWidget (intro);

   auto *filters = new QHBoxLayout;
   filters->addWidget (new QLabel (T ("Month")));
   month_ = new QComboBox;
   month_->setMinimumWidth (170);
   filters->addWidget (month_);
   filter_ = new QLineEdit;
   filter_->setPlaceholderText (T ("Search by job, order, customer, material, machine or destination"));
   filter_->setClearButtonEnabled (true);
   filters->addWidget (filter_, 1);
   root->addLayout (filters);
   chart_ = new JobLogChart;
   root->addWidget (chart_);

   table_ = new QTableWidget (0, 12);
   table_->setHorizontalHeaderLabels ({T ("Date"), T ("WO"), T ("Customer"), T ("Job"), T ("Material"), T ("Machine"), T ("Sheets"), T ("Parts"), T ("Time"),
                                       T ("Cost"), T ("Destination"), T ("Result")});
   table_->setEditTriggers (QAbstractItemView::NoEditTriggers);
   table_->setSelectionBehavior (QAbstractItemView::SelectRows);
   table_->setSelectionMode (QAbstractItemView::ExtendedSelection);
   table_->verticalHeader ()->hide ();
   table_->horizontalHeader ()->setStretchLastSection (true);
   table_->setAlternatingRowColors (true);
   table_->setWordWrap (false);
   table_->setTextElideMode (Qt::ElideMiddle);
   root->addWidget (table_, 1);

   totals_ = new QLabel;
   totals_->setTextFormat (Qt::RichText);
   root->addWidget (totals_);

   auto *buttons = new QHBoxLayout;
   open_ = new QPushButton (T ("Open the project"));
   Theme::setIcon (open_, QStringLiteral ("open"));
   auto *csv = new QPushButton (T ("Export CSV…"));
   Theme::setIcon (csv, QStringLiteral ("export"));
   remove_ = new QPushButton (T ("Delete"));
   Theme::setIcon (remove_, QStringLiteral ("trash"));
   auto *clear = new QPushButton (T ("Clear the log…"));
   auto *close = new QPushButton (T ("Close"));
   buttons->addWidget (open_);
   buttons->addWidget (csv);
   buttons->addStretch ();
   buttons->addWidget (remove_);
   buttons->addWidget (clear);
   buttons->addWidget (close);
   root->addLayout (buttons);

   connect (month_, QOverload<int>::of (&QComboBox::currentIndexChanged), this, &JobLogDialog::refresh);
   connect (filter_, &QLineEdit::textChanged, this, &JobLogDialog::refresh);
   connect (close, &QPushButton::clicked, this, &QDialog::accept);
   auto selectedRecords = [this] {
      std::vector<int> out;
      for (const QModelIndex &i : table_->selectionModel ()->selectedRows ()) {
         if (i.row () < static_cast<int> (rows_.size ())) {
            out.push_back (rows_[static_cast<size_t> (i.row ())]);
         }
      }
      return out;
   };
   auto updateButtons = [this, selectedRecords] {
      const auto sel = selectedRecords ();
      remove_->setEnabled (!sel.empty ());
      open_->setEnabled (sel.size () == 1 && !records_[static_cast<size_t> (sel[0])].projectPath.isEmpty () &&
                         QFileInfo::exists (records_[static_cast<size_t> (sel[0])].projectPath));
   };
   connect (table_, &QTableWidget::itemSelectionChanged, this, updateButtons);
   auto openSelected = [this, selectedRecords] {
      const auto sel = selectedRecords ();
      if (sel.size () == 1 && openProject_) {
         const QString p = records_[static_cast<size_t> (sel[0])].projectPath;
         if (!p.isEmpty () && QFileInfo::exists (p)) {
            openProject_ (p);
         }
      }
   };
   connect (open_, &QPushButton::clicked, this, openSelected);
   connect (table_, &QTableWidget::cellDoubleClicked, this, openSelected);
   connect (remove_, &QPushButton::clicked, this, [this, selectedRecords] {
      auto sel = selectedRecords ();
      std::sort (sel.rbegin (), sel.rend ());
      for (int i : sel) {
         records_.erase (records_.begin () + i);
      }
      JobLog::save (records_);
      refresh ();
   });
   connect (clear, &QPushButton::clicked, this, [this] {
      if (records_.empty ()) {
         return;
      }
      if (QMessageBox::question (this, T ("Clear the log"), T ("Delete the %1 jobs from the log? It cannot be undone.").arg (records_.size ()))
          == QMessageBox::Yes) {
         records_.clear ();
         JobLog::save (records_);
         reload ();
      }
   });
   connect (csv, &QPushButton::clicked, this, [this] {
      const QString path = FileDialogs::getSaveFileName (this, T ("Export the log"), T ("job_log.csv"), T ("CSV (*.csv)"));
      if (!path.isEmpty () && !exportCsv (path)) {
         QMessageBox::warning (this, T ("Job log"), T ("Could not write %1").arg (QDir::toNativeSeparators (path)));
      }
   });
   reload ();
   updateButtons ();
}

void JobLogDialog::reload ()
{
   records_ = JobLog::load ();
   const QSignalBlocker block (month_);
   const QString keep = month_->currentData ().toString ();
   month_->clear ();
   month_->addItem (T ("All"), QString ());
   std::set<QString, std::greater<QString>> months;
   for (const JobRecord &r : records_) {
      months.insert (r.when.date ().toString (QStringLiteral ("yyyy-MM")));
   }
   for (const QString &m : months) {
      month_->addItem (monthName (QDate::fromString (m + QStringLiteral ("-01"), QStringLiteral ("yyyy-MM-dd"))), m);
   }
   const int at = month_->findData (keep);
   month_->setCurrentIndex (std::max (0, at));
   refresh ();
}

std::vector<int> JobLogDialog::shown () const
{
   const QString month = month_->currentData ().toString ();
   const QString text = filter_->text ().trimmed ();
   std::vector<int> out;
   for (int i = static_cast<int> (records_.size ()) - 1; i >= 0; --i) {
      const JobRecord &r = records_[static_cast<size_t> (i)];
      if (!month.isEmpty () && r.when.date ().toString (QStringLiteral ("yyyy-MM")) != month) {
         continue;
      }
      if (!text.isEmpty ()) {
         const QString all = QStringList {r.job, r.order, r.customer, r.material, r.machine, r.destination, r.result, r.post}.join (QLatin1Char (' '));
         if (!all.contains (text, Qt::CaseInsensitive)) {
            continue;
         }
      }
      out.push_back (i);
   }
   // Newest first, by date (a record may come in late: an imported log, a clock put right).
   std::stable_sort (out.begin (), out.end (), [this] (int a, int b) { return records_[static_cast<size_t> (a)].when > records_[static_cast<size_t> (b)].when; });
   return out;
}

void JobLogDialog::refresh ()
{
   const QLocale loc;
   const auto &c = Theme::colors ();
   rows_ = shown ();
   chart_->set (records_);
   table_->setRowCount (static_cast<int> (rows_.size ()));
   int sheets = 0, finished = 0, stopped = 0;
   double seconds = 0.0, cost = 0.0;
   for (size_t row = 0; row < rows_.size (); ++row) {
      const JobRecord &r = records_[static_cast<size_t> (rows_[row])];
      const QStringList cells {r.when.toString (QStringLiteral ("dd/MM/yyyy HH:mm")),
                               r.order,
                               r.customer,
                               r.job,
                               r.material,
                               r.machine,
                               QString::number (r.sheets),
                               r.parts > 0 ? QString::number (r.parts) : QStringLiteral ("—"),
                               duration (r.seconds),
                               T ("%1 €").arg (loc.toString (r.cost, 'f', 2)),
                               r.destination,
                               r.result};
      for (int col = 0; col < cells.size (); ++col) {
         auto *item = new QTableWidgetItem (cells[col]);
         if (col >= 6 && col <= 9) {
            item->setTextAlignment (Qt::AlignRight | Qt::AlignVCenter);
         }
         if (col == 11) {
            item->setForeground (r.done ? c.success : c.warning);
         }
         if (col == 3 && !r.projectPath.isEmpty ()) {
            item->setToolTip (QDir::toNativeSeparators (r.projectPath));
         }
         table_->setItem (static_cast<int> (row), col, item);
      }
      sheets += r.sheets;
      seconds += r.seconds;
      cost += r.cost;
      (r.done ? finished : stopped) += 1;
   }
   table_->resizeColumnsToContents ();
   for (int col : {2, 3, 4, 5, 10}) {
      table_->setColumnWidth (col, std::min (table_->columnWidth (col), col == 3 ? 200 : 170));
   }
   QString text = T ("<b>%1</b> %2 · <b>%3</b> %4 · <b>%5</b> of machine time · <b>%6 €</b>")
                        .arg (rows_.size ())
                        .arg (rows_.size () == 1 ? T ("job") : T ("jobs"))
                        .arg (sheets)
                        .arg (sheets == 1 ? T ("sheet") : T ("sheets"))
                        .arg (duration (seconds))
                        .arg (loc.toString (cost, 'f', 2));
   if (stopped > 0) {
      text += T (" · <span style='color:%1'>%2 not finished</span>").arg (c.warning.name ()).arg (stopped);
   }
   if (records_.empty ()) {
      text = T ("No jobs yet. They are recorded automatically when a program is exported or sent to "
                "the machine.");
   }
   totals_->setText (text);
}

int JobLogDialog::shownCount () const
{
   return static_cast<int> (rows_.size ());
}

QString JobLogDialog::totalsText () const
{
   return totals_->text ();
}

void JobLogDialog::setMonth (int index)
{
   month_->setCurrentIndex (index);
}

void JobLogDialog::setFilter (const QString &text)
{
   filter_->setText (text);
}

bool JobLogDialog::exportCsv (const QString &path) const
{
   std::vector<JobRecord> list;
   for (auto it = rows_.rbegin (); it != rows_.rend (); ++it) {
      list.push_back (records_[static_cast<size_t> (*it)]); // oldest first, as a log
   }
   QSaveFile f (path);
   if (!f.open (QIODevice::WriteOnly)) {
      return false;
   }
   f.write (JobLog::csv (list));
   return f.commit ();
}
