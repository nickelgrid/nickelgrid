#include "input.h"
#include "lang.h"
#include "layouts.h"
#include <QFile>
#include <QHash>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStringList>
#include <NickelHook.h>

// The files in languages/, built in. A new one needs a line in each list.
#define NHUI_LANG(name) \
    asm(".pushsection .rodata\n.global nhui_lang_" #name "\n.hidden nhui_lang_" #name "\n" \
        "nhui_lang_" #name ":\n.incbin \"languages/" #name ".json\"\n.byte 0\n.popsection\n"); \
    extern "C" __attribute__((visibility("hidden"))) const char nhui_lang_##name[];

NHUI_LANG(es)

static const struct { const char *name, *json; } nhui_builtin_langs[] = {
    { "es", nhui_lang_es },
};

static QHash<QByteArray, QJsonValue> texts;
static QString code; // "es", "pt_BR"; null before the first load
static QLocale locale;

static void nhui_lang_read(const QByteArray &json, const QString &path) {
    QJsonParseError err;
    const QJsonDocument doc = QJsonDocument::fromJson(json, &err);
    if (!doc.isObject()) {
        nh_log("language: %s: %s at byte %d", qPrintable(path), qPrintable(err.errorString()), int(err.offset));
        return;
    }
    const QJsonObject o = doc.object();
    int n = 0;
    for (auto it = o.begin(); it != o.end(); ++it) {
        const bool text = it.value().isString() && !it.value().toString().isEmpty();
        if (!text && !it.value().isObject()) continue;
        texts.insert(it.key().toUtf8(), it.value());
        n++;
    }
    nh_log("language: %d texts from %s", n, qPrintable(path));
}

bool nhui_lang_sync() {
    const QString own = nhui_config_get(QStringLiteral("look"), QStringLiteral("language")).trimmed().replace(QLatin1Char('-'), QLatin1Char('_'));
    // Nickel sets the default locale to its own language.
    const QLocale now = own.isEmpty() ? QLocale() : QLocale(own);
    const QString want = own.isEmpty() ? now.name() : own;
    if (want == code) return false;
    const bool first = code.isNull();
    code = want;
    locale = now;
    texts.clear();
    nh_log("language: %s", qPrintable(code));
    // The language, then what its region says differently.
    QStringList names { code.section(QLatin1Char('_'), 0, 0) };
    if (names[0] != code) names << code;
    for (const QString &n : names)
        for (const auto &l : nhui_builtin_langs)
            if (n == QLatin1String(l.name)) nhui_lang_read(QByteArray(l.json), n + QStringLiteral(" (built in)"));
    for (const QString &n : names) {
        QFile f(QStringLiteral(NHUI_HOME_DIR "/languages/") + n + QStringLiteral(".json"));
        const auto bytes = NHUIInput::read(f, 256 * 1024);
        if (!bytes.isNull()) nhui_lang_read(bytes, f.fileName());
    }
    return !first;
}

QLocale nhui_locale() { return locale; }

static QString nhui_plain(const char *english) {
    const char *bar = strchr(english, '|');
    return bar ? QString::fromUtf8(english, int(bar - english)) : QString::fromUtf8(english);
}

QString nhui_tr(const char *english) {
    const auto it = texts.constFind(QByteArray::fromRawData(english, int(strlen(english))));
    return it != texts.constEnd() && it->isString() ? it->toString() : nhui_plain(english);
}

// Which of a language's plural forms a number takes, as Unicode names them.
static const char *nhui_plural(int n) {
    const QString l = code.section(QLatin1Char('_'), 0, 0);
    const auto is = [&l](const char *list) { return QString::fromLatin1(list).split(QLatin1Char(' ')).contains(l); };
    const int d = n % 10, h = n % 100;
    const bool few = d >= 2 && d <= 4 && (h < 12 || h > 14);
    if (is("ru uk be sr hr bs")) return d == 1 && h != 11 ? "one" : few ? "few" : "many";
    if (is("pl"))                return n == 1 ? "one" : few ? "few" : "many";
    if (is("cs sk"))             return n == 1 ? "one" : n >= 2 && n <= 4 ? "few" : "other";
    if (is("fr") || (l == QLatin1String("pt") && code != QLatin1String("pt_PT"))) return n < 2 ? "one" : "other";
    if (is("ja zh ko vi th id")) return "other";
    return n == 1 ? "one" : "other";
}

QString nhui_trn(const char *english, const char *one, int n) {
    QString s;
    const auto it = texts.constFind(QByteArray::fromRawData(english, int(strlen(english))));
    if (it != texts.constEnd()) {
        if (it->isString()) {
            s = it->toString();
        } else {
            const QJsonObject forms = it->toObject();
            s = forms.value(QLatin1String(nhui_plural(n))).toString();
            if (s.isEmpty()) s = forms.value(QStringLiteral("other")).toString();
        }
    }
    if (s.isEmpty()) s = nhui_plain(n == 1 ? one : english);
    return s.replace(QStringLiteral("%1"), QString::number(n));
}

QString nhui_capital(QString s) {
    if (!s.isEmpty()) s[0] = s[0].toUpper();
    return s;
}

QString nhui_date(const QDate &d, const char *format) {
    return nhui_capital(locale.toString(d, nhui_tr(format)));
}
