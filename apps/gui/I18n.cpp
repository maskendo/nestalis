#include "I18n.hpp"

#include <QFile>
#include <QHash>
#include <QLocale>
#include <QRegularExpression>
#include <QSet>
#include <QSettings>
#include <QTextStream>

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
const std::vector<Language> &languages ()
{
   static const std::vector<Language> list {{QStringLiteral ("en"), QStringLiteral ("English")},
                                            {QStringLiteral ("es"), QString::fromUtf8 ("Español")},
                                            {QStringLiteral ("de"), QStringLiteral ("Deutsch")},
                                            {QStringLiteral ("fr"), QString::fromUtf8 ("Français")},
                                            {QStringLiteral ("zh"), QString::fromUtf8 ("中文")}};
   return list;
}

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
      in.setCodec ("UTF-8");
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
   // Numbers and dates as people write them in that language.
   static const QHash<QString, QLocale> locales {{QStringLiteral ("es"), QLocale (QLocale::Spanish, QLocale::Spain)},
                                                 {QStringLiteral ("en"), QLocale (QLocale::English, QLocale::UnitedKingdom)},
                                                 {QStringLiteral ("de"), QLocale (QLocale::German, QLocale::Germany)},
                                                 {QStringLiteral ("fr"), QLocale (QLocale::French, QLocale::France)},
                                                 {QStringLiteral ("zh"), QLocale (QLocale::Chinese, QLocale::China)}};
   QLocale::setDefault (locales.value (current_, QLocale (QLocale::English, QLocale::UnitedKingdom)));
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
   in.setCodec ("UTF-8");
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
