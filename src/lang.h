// The mod's text in the Kobo's language. English is in the code; each other
// language is a file in languages/, built into the mod, and files in
// .adds/nickelgrid/languages/ go on top of those.

#ifndef NHUI_LANG_H
#define NHUI_LANG_H

#include <QDate>
#include <QLocale>
#include <QString>

// The text in the current language, or as it is when there is no translation.
// English that means two things says which after a bar: "Finished|book".
QString nhui_tr(const char *english);

// The same with a number, which %1 stands for: nhui_trn("%1 books", "1 book", n).
QString nhui_trn(const char *english, const char *one, int n);

// The language's names for days and months, and its clock.
QLocale nhui_locale();

// A date on its own, so with a capital. The format is translated too.
QString nhui_date(const QDate &d, const char *format);
QString nhui_capital(QString s);

// Loads the language set on the Kobo, or in the config. True when it changed.
bool nhui_lang_sync();

#endif
