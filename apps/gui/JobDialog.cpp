#include "JobDialog.hpp"
#include "I18n.hpp"
#include "Theme.hpp"

#include <QCheckBox>
#include <QDateEdit>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QVBoxLayout>

namespace
{
QString T (const char *text)
{
   return I18n::text (text); // in the language of the interface
}
} // namespace

JobDialog::JobDialog (const JobInfo &job, const QString &fileName, QWidget *parent) : QDialog (parent)
{
   setWindowTitle (T ("Job details"));
   setMinimumWidth (520);
   auto *v = new QVBoxLayout (this);
   auto *intro = new QLabel (T ("For the shop: they go in the name and header of the programs, on the shop sheet, on "
                                "the labels and in the job log. Everything is optional."));
   intro->setWordWrap (true);
   intro->setObjectName (QStringLiteral ("hint"));
   v->addWidget (intro);
   auto *form = new QFormLayout;
   order_ = new QLineEdit (job.order);
   order_->setPlaceholderText (T ("For example 2024-118"));
   customer_ = new QLineEdit (job.customer);
   name_ = new QLineEdit (job.name);
   name_->setPlaceholderText (fileName.isEmpty () ? T ("Untitled") : fileName);
   name_->setToolTip (T ("Empty: the project’s file name"));
   hasDue_ = new QCheckBox (T ("With a due date"));
   due_ = new QDateEdit (job.due.isValid () ? job.due : QDate::currentDate ().addDays (7));
   due_->setCalendarPopup (true);
   due_->setDisplayFormat (QStringLiteral ("dd/MM/yyyy"));
   // Room for the whole date with the padding and the arrow of the style sheet.
   due_->setMinimumWidth (due_->fontMetrics ().horizontalAdvance (QStringLiteral ("00/00/00000")) + 2 * 8 + 24 + 6);
   hasDue_->setChecked (job.due.isValid ());
   due_->setEnabled (job.due.isValid ());
   auto *dueRow = new QHBoxLayout;
   dueRow->addWidget (hasDue_);
   dueRow->addWidget (due_);
   dueRow->addStretch ();
   batch_ = new QLineEdit (job.batch);
   batch_->setPlaceholderText (T ("Heat or batch number from the material certificate"));
   batch_->setToolTip (T ("Traceability (EN 1090, EN 10204 3.1): it goes on the work sheet, the part labels, "
                          "the program header and the log"));
   notes_ = new QPlainTextEdit (job.notes);
   notes_->setPlaceholderText (T ("For example: “Protect the visible face with film”, “Small parts go in the blue box”…"));
   notes_->setMaximumHeight (90);
   form->addRow (T ("Work order"), order_);
   form->addRow (T ("Customer"), customer_);
   form->addRow (T ("Job name"), name_);
   form->addRow (T ("Due"), dueRow);
   form->addRow (T ("Heat / batch"), batch_);
   form->addRow (T ("Notes for the operator"), notes_);
   v->addLayout (form);
   auto *buttons = new QDialogButtonBox (QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
   buttons->button (QDialogButtonBox::Ok)->setText (T ("OK"));
   buttons->button (QDialogButtonBox::Ok)->setObjectName (QStringLiteral ("accent"));
   buttons->button (QDialogButtonBox::Cancel)->setText (T ("Cancel"));
   v->addWidget (buttons);
   connect (buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
   connect (buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
   connect (hasDue_, &QCheckBox::toggled, due_, &QWidget::setEnabled);
}

JobInfo JobDialog::job () const
{
   JobInfo j;
   j.order = order_->text ().trimmed ();
   j.customer = customer_->text ().trimmed ();
   j.name = name_->text ().trimmed ();
   j.due = hasDue_->isChecked () ? due_->date () : QDate ();
   j.notes = notes_->toPlainText ().trimmed ();
   j.batch = batch_->text ().trimmed ();
   return j;
}
