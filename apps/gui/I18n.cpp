#include "I18n.hpp"

#include <algorithm>

#include <QDir>
#include <QFile>
#include <QSaveFile>
#include <QStandardPaths>
#include <QHash>
#include <QLocale>
#include <QRegularExpression>
#include <QSet>
#include <QSettings>
#include <QTextStream>
#include <QTranslator>
#include <QCoreApplication>

namespace
{
QString current_ = QStringLiteral ("en");
QHash<QString, QString> table_; ///< English -> current language
QHash<QString, QString> source_; ///< current language -> English, to save names in English
QHash<QString, QString> legacy_; ///< Spanish -> English: names saved by versions written in Spanish
QSet<QString> missing_;
int tableSize_ = 0;

/// "\n", "\t", "\\" and "\"" in the table, as in the C++ sources.
QString unescape (const QString &s)
{
   QString out;
   out.reserve (s.size ());
   for (int i = 0; i < s.size (); ++i) {
      if (s[i] == QLatin1Char ('\\') && i + 1 < s.size ()) {
         const QChar c = s[++i];
         out += c == QLatin1Char ('n') ? QChar ('\n') : c == QLatin1Char ('t') ? QChar ('\t') : c == QLatin1Char ('r') ? QChar ('\r') : c;
      } else {
         out += s[i];
      }
   }
   return out;
}

/// The header of the table ("en\tes\t…"), after the comment lines that start with '#'.
QStringList header (QTextStream &in)
{
   while (!in.atEnd ()) {
      const QString line = in.readLine ();
      if (!line.isEmpty () && !line.startsWith (QLatin1Char ('#'))) {
         return line.split (QLatin1Char ('\t'));
      }
   }
   return {};
}

/// Plain ASCII: what any control takes in a comment ("Blech wechseln", "tole", "piece").
QString ascii (QString s)
{
   s.replace (QString::fromUtf8 ("ä"), QStringLiteral ("ae")).replace (QString::fromUtf8 ("ö"), QStringLiteral ("oe"));
   s.replace (QString::fromUtf8 ("ü"), QStringLiteral ("ue")).replace (QString::fromUtf8 ("ß"), QStringLiteral ("ss"));
   s.replace (QString::fromUtf8 ("Ä"), QStringLiteral ("Ae")).replace (QString::fromUtf8 ("Ö"), QStringLiteral ("Oe"));
   s.replace (QString::fromUtf8 ("Ü"), QStringLiteral ("Ue")).replace (QString::fromUtf8 ("’"), QStringLiteral ("'"));
   s = s.normalized (QString::NormalizationForm_KD);
   s.remove (QRegularExpression (QStringLiteral ("\\p{Mn}")));
   s.remove (QRegularExpression (QStringLiteral ("[^\\x20-\\x7E]")));
   return s;
}
} // namespace

namespace I18n
{
QString userFolder ()
{
   return QDir (QStandardPaths::writableLocation (QStandardPaths::AppDataLocation)).filePath (QStringLiteral ("translations"));
}

QStringList userFiles ()
{
   QStringList out;
   const QDir dir (userFolder ());
   for (const QString &name : dir.entryList ({QStringLiteral ("*.tsv")}, QDir::Files, QDir::Name)) {
      out << dir.filePath (name);
   }
   return out;
}

namespace
{
/// Reads a table file: its header, its "# language: Name" note, and calls @p row for each line's cells.
template <class Row> QStringList readTable (const QString &path, QString *languageName, Row row)
{
   QFile f (path);
   if (!f.open (QIODevice::ReadOnly)) {
      return {};
   }
   QTextStream in (&f);
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
   in.setCodec ("UTF-8"); // UTF-8 is the default in Qt 6
#endif
   QStringList names;
   while (!in.atEnd ()) {
      const QString line = in.readLine ();
      if (line.startsWith (QLatin1Char ('#'))) {
         static const QRegularExpression note (QStringLiteral ("^#\\s*language\\s*:\\s*(.+?)\\s*$"), QRegularExpression::CaseInsensitiveOption);
         const auto m = note.match (line);
         if (m.hasMatch () && languageName) {
            *languageName = m.captured (1);
         }
         continue;
      }
      if (line.isEmpty ()) {
         continue;
      }
      if (names.isEmpty ()) {
         names = line.split (QLatin1Char ('\t'));
         for (QString &n : names) {
            n = n.trimmed ();
         }
         continue;
      }
      row (line.split (QLatin1Char ('\t')));
   }
   return names;
}
} // namespace

const std::vector<Language> &languages ()
{
   static std::vector<Language> list;
   if (list.empty ()) {
      list = {{QStringLiteral ("en"), QStringLiteral ("English")},
              {QStringLiteral ("es"), QString::fromUtf8 ("Español")},
              {QStringLiteral ("de"), QStringLiteral ("Deutsch")},
              {QStringLiteral ("fr"), QString::fromUtf8 ("Français")},
              {QStringLiteral ("zh"), QString::fromUtf8 ("中文")}};
      // And those the community's files bring.
      for (const QString &path : userFiles ()) {
         QString name;
         const QStringList codes = readTable (path, &name, [] (const QStringList &) {});
         for (int c = 1; c < codes.size (); ++c) {
            const QString code = codes[c];
            static const QRegularExpression valid (QStringLiteral ("^[a-z]{2,3}([_-][A-Za-z]{2,4})?$"));
            if (!valid.match (code).hasMatch ()
                || std::any_of (list.begin (), list.end (), [&] (const Language &l) { return l.code == code; })) {
               continue;
            }
            list.push_back ({code, codes.size () == 2 && !name.isEmpty () ? name : code});
         }
      }
   }
   return list;
}

int countFor (const QString &code)
{
   QSet<QString> done;
   auto collect = [&] (const QString &path) {
      // The header first, then the cells of its column.
      const int column = readTable (path, nullptr, [] (const QStringList &) {}).indexOf (code);
      if (column > 0) {
         readTable (path, nullptr, [&] (const QStringList &cells) {
            if (column < cells.size () && !cells[column].isEmpty ()) {
               done.insert (cells[0]);
            }
         });
      }
   };
   if (code == QLatin1String ("en")) {
      return tableSize ();
   }
   collect (QStringLiteral (":/i18n/translations.tsv"));
   for (const QString &path : userFiles ()) {
      collect (path);
   }
   return done.size ();
}

bool writeTemplate (const QString &path, const QString &code, const QString &name)
{
   // Every text of the table, and what this language has of each (built in, then its files).
   QStringList keys;
   QHash<QString, QString> have;
   auto take = [&] (const QString &file, bool all) {
      const int column = readTable (file, nullptr, [] (const QStringList &) {}).indexOf (code);
      readTable (file, nullptr, [&] (const QStringList &cells) {
         if (all && !keys.contains (cells[0])) {
            keys << cells[0];
         }
         if (column > 0 && column < cells.size () && !cells[column].isEmpty ()) {
            have.insert (cells[0], cells[column]);
         }
      });
   };
   take (QStringLiteral (":/i18n/translations.tsv"), true);
   for (const QString &file : userFiles ()) {
      take (file, false);
   }
   QSaveFile f (path);
   if (!f.open (QIODevice::WriteOnly)) {
      return false;
   }
   QTextStream out (&f);
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
   out.setCodec ("UTF-8"); // UTF-8 is the default in Qt 6
#endif
   out << "# Nestalis: a translation of the user interface.\n";
   out << "# language: " << name << "\n";
   out << "# Fill the second column; leave a cell empty to keep the English. Keep %1, %2... and the & of the\n";
   out << "# keyboard shortcut; \\n is a new line. Save as tab separated text in UTF-8.\n";
   out << "en\t" << code << "\n";
   for (const QString &k : keys) {
      out << k << '\t' << have.value (k) << '\n';
   }
   out.flush ();
   return f.commit ();
}

namespace
{
/// The community's cells for @p code, over the built-in ones.
void readUserFiles (const QString &code)
{
   for (const QString &path : userFiles ()) {
      const int column = readTable (path, nullptr, [] (const QStringList &) {}).indexOf (code);
      if (column <= 0) {
         continue;
      }
      readTable (path, nullptr, [&] (const QStringList &cells) {
         if (column < cells.size () && !cells[column].isEmpty ()) {
            const QString english = unescape (cells[0]);
            const QString shown = unescape (cells[column]);
            table_.insert (english, shown);
            source_.insert (shown, english);
         }
      });
      current_ = code;
   }
}
/// The texts of Qt's standard buttons ("&Yes", "Save"…) from the same table as the rest.
class QtButtons : public QTranslator
{
public:
   bool isEmpty () const override { return false; }
   QString translate (const char *context, const char *sourceText, const char *, int) const override
   {
      if (!context || !sourceText || qstrcmp (context, "QPlatformTheme") != 0 || current_ == QLatin1String ("en")) {
         return QString ();
      }
      QString english = QString::fromUtf8 (sourceText);
      english.remove (QLatin1Char ('&'));
      return table_.value (english);
   }
};
} // namespace

void load (const QString &code)
{
   current_ = QStringLiteral ("en");
   table_.clear ();
   source_.clear ();
   legacy_.clear ();
   missing_.clear ();
   tableSize_ = 0;
   QFile f (QStringLiteral (":/i18n/translations.tsv"));
   if (f.open (QIODevice::ReadOnly)) {
      QTextStream in (&f);
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
      in.setCodec ("UTF-8"); // UTF-8 is the default in Qt 6
#endif
      const QStringList names = header (in);
      const int column = names.indexOf (code);
      const int spanish = names.indexOf (QStringLiteral ("es"));
      if (column >= 0) {
         current_ = code;
      }
      while (!in.atEnd ()) {
         const QString line = in.readLine ();
         if (line.isEmpty () || line.startsWith (QLatin1Char ('#'))) {
            continue;
         }
         const QStringList cells = line.split (QLatin1Char ('\t'));
         ++tableSize_;
         const QString english = unescape (cells[0]);
         if (column > 0 && column < cells.size () && !cells[column].isEmpty ()) {
            const QString shown = unescape (cells[column]);
            table_.insert (english, shown);
            source_.insert (shown, english);
         }
         if (spanish > 0 && spanish < cells.size () && !cells[spanish].isEmpty ()) {
            legacy_.insert (unescape (cells[spanish]), english);
         }
      }
   }
   readUserFiles (code);
   // Numbers and dates as people write them in that language.
   static const QHash<QString, QLocale> locales {{QStringLiteral ("es"), QLocale (QLocale::Spanish, QLocale::Spain)},
                                                 {QStringLiteral ("en"), QLocale (QLocale::English, QLocale::UnitedKingdom)},
                                                 {QStringLiteral ("de"), QLocale (QLocale::German, QLocale::Germany)},
                                                 {QStringLiteral ("fr"), QLocale (QLocale::French, QLocale::France)},
                                                 {QStringLiteral ("zh"), QLocale (QLocale::Chinese, QLocale::China)}};
   QLocale::setDefault (locales.contains (current_) ? locales.value (current_)
                        : current_ != QLatin1String ("en") ? QLocale (current_)
                                                           : QLocale (QLocale::English, QLocale::UnitedKingdom));
   // Qt's own buttons (Yes, No, Save, Discard…, in the questions Qt builds) in the same language.
   if (QCoreApplication::instance ()) {
      static QtButtons buttons;
      static const bool installed = QCoreApplication::installTranslator (&buttons) || true;
      (void) installed;
   }
}

QString current ()
{
   return current_;
}

QString saved ()
{
   const QString code = QSettings ().value (QStringLiteral ("idioma")).toString ();
   for (const Language &l : languages ()) {
      if (l.code == code) {
         return code;
      }
   }
   // The first time: the system's language if there is a translation, otherwise English.
   const QString system = QLocale::system ().name ().left (2);
   for (const Language &l : languages ()) {
      if (l.code == system) {
         return system;
      }
   }
   return QStringLiteral ("en");
}

void save (const QString &code)
{
   QSettings ().setValue (QStringLiteral ("idioma"), code);
}

QString text (const QString &english)
{
   const auto it = table_.constFind (english);
   if (it != table_.constEnd ()) {
      return *it;
   }
   // A name saved in Spanish by an older version: its English, then its translation.
   const auto old = legacy_.constFind (english);
   if (old != legacy_.constEnd () && *old != english) {
      return current_ == QLatin1String ("en") ? *old : table_.value (*old, *old);
   }
   if (current_ != QLatin1String ("en")) {
      missing_.insert (english);
   }
   return english;
}

QString text (const char *english)
{
   return text (QString::fromUtf8 (english));
}

QString comment (const char *english)
{
   const QString key = QString::fromUtf8 (english);
   return current_ == QLatin1String ("zh") ? key : ascii (text (key));
}

QString comment (const QString &shown)
{
   return current_ == QLatin1String ("zh") ? source (shown) : shown;
}

QString source (const QString &shown)
{
   const QString english = source_.value (shown, shown);
   return legacy_.value (english, english); // and a Spanish name of an older version, in English too
}

QString textIn (const QString &code, const char *english)
{
   const QString key = QString::fromUtf8 (english);
   QFile f (QStringLiteral (":/i18n/translations.tsv"));
   if (!f.open (QIODevice::ReadOnly)) {
      return key;
   }
   QTextStream in (&f);
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
   in.setCodec ("UTF-8"); // UTF-8 is the default in Qt 6
#endif
   const int column = header (in).indexOf (code);
   while (column > 0 && !in.atEnd ()) {
      const QStringList cells = in.readLine ().split (QLatin1Char ('\t'));
      if (cells.size () > column && unescape (cells[0]) == key && !cells[column].isEmpty ()) {
         return unescape (cells[column]);
      }
   }
   return key;
}

QStringList missing ()
{
   QStringList out (missing_.begin (), missing_.end ());
   out.sort ();
   return out;
}

int tableSize ()
{
   return tableSize_;
}

int translatedCount ()
{
   return table_.size ();
}
} // namespace I18n
