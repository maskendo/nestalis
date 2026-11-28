#pragma once
#include "Project.hpp"

#include <QDialog>

class QCheckBox;
class QDateEdit;
class QLineEdit;
class QPlainTextEdit;

/// File › Job details: work order, customer, name, delivery date and notes for the
/// operator. They go into the program names and headers, the work sheet and the job log.
class JobDialog : public QDialog
{
   Q_OBJECT

public:
   /// `fileName`: the project's file name, shown when the job has no name of its own.
   JobDialog (const JobInfo &job, const QString &fileName, QWidget *parent = nullptr);
   JobInfo job () const;

private:
   QLineEdit *order_ {nullptr};
   QLineEdit *customer_ {nullptr};
   QLineEdit *name_ {nullptr};
   QCheckBox *hasDue_ {nullptr};
   QDateEdit *due_ {nullptr};
   QLineEdit *batch_ {nullptr};
   QPlainTextEdit *notes_ {nullptr};
};
