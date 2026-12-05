#pragma once
#include <QString>
#include <QStringList>

#include <vector>

/**
 * Languages of the interface. The program is written in English; every text shown goes through
 * I18n::text (the T () of each file), which gives it in the language chosen, from the table
 * i18n/translations.tsv (one row per text: en, es, de, fr, zh). A text the table does not have
 * stays in English. The language is chosen in View › Language and takes effect on restarting;
 * the first time, it is the system's if Nestalis has it, otherwise English.
 *
 * Versions before 0.2 were written in Spanish and saved some names in Spanish (the typical
 * machines and materials): those are still recognised and shown in the language chosen.
 */
namespace I18n
{
struct Language {
   QString code; ///< "en", "es", "de", "fr", "zh"
   QString name; ///< in its own language: "English", "Español", "Deutsch", "Français", "中文"
};
const std::vector<Language> &languages ();

/// Loads a language (and sets the locale for numbers and dates to match).
void load (const QString &code);
QString current ();
/// The language saved in the settings, or the system's, or English.
QString saved ();
void save (const QString &code);

/// A text of the interface (UTF-8, in English) in the current language.
QString text (const char *english);
QString text (const QString &english);

/// A text for the comments of a CNC program: as text (), but in plain ASCII (the controls only
/// take that in their comments), and in English instead of Chinese.
QString comment (const char *english);
/// The same for a text already shown in the interface (a machine's name): in English instead of Chinese.
QString comment (const QString &shown);

/// The English of a text shown in the current language (the name of a typical machine or
/// material): names are saved in English, so they show in whatever language is chosen later.
/// A text that is not in the table (a name the user wrote) stays as it is.
QString source (const QString &shown);

/// A text in another language than the current one (reads the table again).
QString textIn (const QString &code, const char *english);

/**
 * Community translations: files `*.tsv` in this folder (the program's data folder, `translations`),
 * as the built-in table: notes starting with '#', a header "en<TAB>it", then a line a text. A
 * language they bring appears in the list (its name from a note "# language: Italiano"); for a
 * language the program has, their cells take the place of the built-in ones (to try corrections).
 */
QString userFolder ();
/// The files read from userFolder (), for the language list and the translation dialog.
QStringList userFiles ();
/// Writes a file for translating into @p code: every text of the table with what @p code has
/// already (built in or in its own file), the empty ones to fill. @p name: the language in itself.
bool writeTemplate (const QString &path, const QString &code, const QString &name);
/// How many of the table's texts @p code has.
int countFor (const QString &code);

/// Texts asked for that the table does not have in the current language (for the checks).
QStringList missing ();
/// How many texts the table has, and how many of them the current language has.
int tableSize ();
int translatedCount ();
} // namespace I18n
