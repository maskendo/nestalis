#pragma once
#include <QFileDialog>
#include <QString>
#include <QStringList>

#include <functional>

class QWidget;

/**
 * @brief The windows to choose a file, the same in every window of the program.
 *
 * On the desktop they are Qt's own (QFileDialog), exactly as before. In a web browser there are no
 * folders to look into: "open" is the browser's own file picker (the file is copied into the
 * page's memory and its path given back, so the rest of the program reads it as on the desktop),
 * and "save" gives back a path in the page's memory: what the program writes there is downloaded
 * by the browser.
 */
namespace FileDialogs
{
QString getOpenFileName (QWidget *parent = nullptr, const QString &caption = QString (), const QString &dir = QString (),
                         const QString &filter = QString (), QString *selectedFilter = nullptr, QFileDialog::Options options = {});
QStringList getOpenFileNames (QWidget *parent = nullptr, const QString &caption = QString (), const QString &dir = QString (),
                              const QString &filter = QString (), QString *selectedFilter = nullptr, QFileDialog::Options options = {});
QString getSaveFileName (QWidget *parent = nullptr, const QString &caption = QString (), const QString &dir = QString (),
                         const QString &filter = QString (), QString *selectedFilter = nullptr, QFileDialog::Options options = {});
QString getExistingDirectory (QWidget *parent = nullptr, const QString &caption = QString (), const QString &dir = QString (),
                              QFileDialog::Options options = QFileDialog::ShowDirsOnly);

/// A file the program has just written again where it was saved before (Save, without asking
/// where): in a web browser it is downloaded again; on the desktop, nothing to do.
void saved (const QString &path);

/// Files dropped onto the page (a web browser: Qt there gives their contents, not their names):
/// @p onFiles gets their paths, as a drop on the desktop gives them. On the desktop, nothing to do
/// (the window's own dropEvent() gets them).
void watchDrops (QObject *context, std::function<void (const QStringList &)> onFiles);

/// True in a web browser.
bool inBrowser ();
} // namespace FileDialogs
