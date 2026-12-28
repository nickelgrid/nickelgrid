// Finds the widgets people write themselves in .adds/nickelgrid/widgets/.

#include "input.h"
#include "userwidgets.h"
#include <cctype>
#include "layouts.h"
#include <QDateTime>
#include <QDir>
#include <QRegularExpression>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <NickelHook.h>
#include <algorithm>

#define NHUI_USER_DIR NHUI_HOME_DIR "/widgets"

namespace {

QList<const NHUIUserWidget *> current;
QString signature;
int generation = 0;
QElapsedTimer sinceScan;

QFileInfoList foldersIn(const QString &path) {
    return QDir(path).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
}

// The widgets' folders. A folder that isn't a widget may be a pack: unzipping
// one often puts its widgets in a folder named after it.
QFileInfoList widgetFolders() {
    const auto isWidget = [](const QFileInfo &d) { return QFileInfo::exists(d.filePath() + QStringLiteral("/widget.json")); };
    QFileInfoList out, packed;
    for (const QFileInfo &d : foldersIn(QStringLiteral(NHUI_USER_DIR))) {
        if (isWidget(d)) out << d;
        else for (const QFileInfo &in : foldersIn(d.filePath()))
            if (isWidget(in)) packed << in;
    }
    for (const QFileInfo &d : packed) { // one of each name, best the one outside
        bool have = false;
        for (const QFileInfo &o : out) have = have || o.fileName().compare(d.fileName(), Qt::CaseInsensitive) == 0;
        if (!have) out << d;
    }
    return out;
}

// The folders and modification times, to notice changes cheaply.
QString scanSignature(const QFileInfoList &folders) {
    QString sig;
    for (const QFileInfo &d : folders) {
        sig += d.filePath();
        for (const char *f : { "widget.json", "widget.js" }) {
            const QFileInfo fi(d.filePath() + QLatin1Char('/') + QLatin1String(f));
            sig += QLatin1Char(':') + QString::number(fi.exists() ? fi.lastModified().toMSecsSinceEpoch() : 0)
                 + QLatin1Char('/') + QString::number(fi.size());
        }
        sig += QLatin1Char(';');
    }
    return sig;
}

QByteArray str(const QJsonValue &v, const char *def = "") {
    if (v.isString()) return v.toString().toUtf8();
    if (v.isBool())   return v.toBool() ? "true" : "false";
    if (v.isDouble()) return QByteArray::number(v.toInt());
    return def;
}

// "value|Label;..." from [{"value": .., "label": ..}] or ["a", "b"].
QByteArray choiceList(const QJsonArray &a) {
    QStringList items;
    for (const QJsonValue &c : a) {
        QString value, label;
        if (c.isObject()) {
            value = QString::fromUtf8(str(c.toObject().value(QStringLiteral("value"))));
            label = c.toObject().value(QStringLiteral("label")).toString(value);
        } else {
            value = label = QString::fromUtf8(str(c));
        }
        value.remove(QLatin1Char('|')).remove(QLatin1Char(';'));
        label.remove(QLatin1Char('|')).remove(QLatin1Char(';'));
        items << value + QLatin1Char('|') + label;
    }
    return items.join(QLatin1Char(';')).toUtf8();
}

NHUIUserWidget *load(const QFileInfo &dir) {
    static const QRegularExpression okName(QStringLiteral("^[A-Za-z0-9_-]{1,40}$"));
    if (!okName.match(dir.fileName()).hasMatch()) {
        nh_log("widgets: skipping %s (use letters, digits, - and _ in folder names)", qPrintable(dir.fileName()));
        return nullptr;
    }
    QFile f(dir.filePath() + QStringLiteral("/widget.json"));
    const QByteArray bytes = NHUIInput::read(f, 64 * 1024);
    if (bytes.isNull()) return nullptr;
    QJsonParseError err;
    const QJsonObject j = QJsonDocument::fromJson(bytes, &err).object();
    if (j.isEmpty() || err.error != QJsonParseError::NoError) {
        nh_log("widgets: %s/widget.json: %s at %d", qPrintable(dir.fileName()), qPrintable(err.errorString()), err.offset);
        return nullptr;
    }
    auto *w = new NHUIUserWidget;
    w->type   = QStringLiteral("user:") + dir.fileName();
    w->dir    = dir.absoluteFilePath();
    w->script = w->dir + QLatin1Char('/') + j.value(QStringLiteral("script")).toString(QStringLiteral("widget.js"));
    if (!QFileInfo(w->script).canonicalFilePath().startsWith(QFileInfo(w->dir).canonicalFilePath() + QLatin1Char('/'))) {
        nh_log("widgets: %s: the script must be inside its folder", qPrintable(dir.fileName()));
        delete w;
        return nullptr;
    }
    w->typeU = w->type.toUtf8();
    w->label = j.value(QStringLiteral("name")).toString(dir.fileName()).left(24).toUtf8();
    w->style = j.value(QStringLiteral("style")).toString(QStringLiteral("card")).toUtf8();
    const QJsonArray size = j.value(QStringLiteral("size")).toArray();
    if (size.size() == 2) {
        w->w = qBound(1, size[0].toInt(2), 4);
        w->h = qBound(1, size[1].toInt(2), 8);
    }
    const QString refresh = j.value(QStringLiteral("refresh")).toString();
    w->tickMinutes = refresh == QLatin1String("minute") ? 1 : refresh == QLatin1String("hour") ? 60 : 0;
    QFile js(w->script);
    const QByteArray code = NHUIInput::read(js, 512 * 1024);
    static const QRegularExpression named(QStringLiteral("\\.heading\\(|[\"'](head|body|small|title)[\"']"));
    w->usesText  = code.contains(".text(") || code.contains(".heading(");
    w->usesSizes = w->usesText && named.match(QString::fromUtf8(code)).hasMatch();
    w->aligns    = w->usesText && j.value(QStringLiteral("align")).toBool(false);
    for (const QJsonValue &n : j.value(QStringLiteral("data")).toArray())
        w->needs << n.toString();

    for (const QJsonValue &v : j.value(QStringLiteral("variants")).toArray()) {
        const QJsonObject o = v.toObject();
        const QByteArray value = str(o.value(QStringLiteral("value")));
        w->variants.append({ value, o.value(QStringLiteral("label")).toString(QString::fromUtf8(value)).toUtf8() });
    }
    if (!w->variants.isEmpty() && !w->variants.first().first.isEmpty())
        w->variants.prepend({ QByteArray(), w->variants.first().second }); // the default needs an empty value
    const QJsonArray options = j.value(QStringLiteral("options")).toArray();
    bool picksBooks = false;
    for (const QJsonValue &v : options)
        picksBooks |= v.toObject().value(QStringLiteral("type")).toString() == QLatin1String("books");
    for (const QJsonValue &v : options) {
        const QJsonObject o = v.toObject();
        NHUIUserWidget::Opt opt;
        opt.key  = o.value(QStringLiteral("key")).toString().toUtf8();
        opt.kind = o.value(QStringLiteral("type")).toString(QStringLiteral("choice")).toUtf8();
        if (opt.kind == "books") opt.key = "source";
        if (opt.key.isEmpty()) continue;
        opt.label = o.value(QStringLiteral("label")).toString().toUtf8();
        static const char *const layoutKeys[] = { "type", "x", "y", "w", "h", "style", "variant", "radius", "border", "color", "color_on" };
        if (std::any_of(std::begin(layoutKeys), std::end(layoutKeys), [&](const char *k) { return opt.key == k; })) {
            nh_log("widgets: %s: option key %s is taken", qPrintable(dir.fileName()), opt.key.constData());
            continue;
        }
        if (picksBooks && (opt.kind != "books" || w->picksBooks) && (opt.key == "source" || opt.key == "collection" || opt.key == "status")) {
            nh_log("widgets: %s: option key %s is used by the books option", qPrintable(dir.fileName()), opt.key.constData());
            continue;
        }
        if (opt.kind == "books") {
            // As the shelf's: where books come from, your collections included,
            // and for a collection which of its books.
            opt.choices = "recent|Recent;reading|Reading;new|New;unread|Unread;finished|Finished";
            opt.def = str(o.value(QStringLiteral("default")), "recent");
            if (!(';' + opt.choices).contains(';' + opt.def + '|')) opt.def = "recent";
            w->picksBooks = true;
            w->opts.append(opt);
            NHUIUserWidget::Opt status;
            status.key     = "status";
            status.kind    = "choice";
            status.choices = "|All;unread|Unread;reading|Reading;finished|Finished";
            w->opts.append(status);
            continue;
        }
        if (opt.kind == "choice") {
            opt.choices = choiceList(o.value(QStringLiteral("choices")).toArray());
            opt.def = str(o.value(QStringLiteral("default")), opt.choices.left(opt.choices.indexOf('|')).constData());
        } else if (opt.kind == "bool") {
            const QJsonArray l = o.value(QStringLiteral("labels")).toArray();
            opt.choices = "true|" + (l.size() == 2 ? l[0].toString() : QStringLiteral("On")).toUtf8()
                        + ";false|" + (l.size() == 2 ? l[1].toString() : QStringLiteral("Off")).toUtf8();
            opt.def = o.value(QStringLiteral("default")).toBool(true) ? "true" : "false";
            if (opt.label.isEmpty() && l.size() != 2) { // a switch called "On" says nothing
                opt.label = opt.key;
                opt.label.replace('_', ' ');
                opt.label[0] = char(toupper(opt.label[0]));
            }
        } else if (opt.kind == "number") {
            opt.min  = o.value(QStringLiteral("min")).toInt(0);
            opt.max  = qMax(opt.min, o.value(QStringLiteral("max")).toInt(100));
            opt.step = qMax(1, o.value(QStringLiteral("step")).toInt(1));
            opt.choices = o.value(QStringLiteral("format")).toString(QStringLiteral("%1")).toUtf8();
            if (!opt.choices.contains("%1")) opt.choices += " %1";
            opt.def = QByteArray::number(qBound(opt.min, o.value(QStringLiteral("default")).toInt(opt.min), opt.max));
        } else if (opt.kind == "text") {
            opt.choices = o.value(QStringLiteral("placeholder")).toString(QStringLiteral("Text")).toUtf8();
            opt.def = str(o.value(QStringLiteral("default")));
        } else {
            nh_log("widgets: %s: option %s has unknown type %s", qPrintable(dir.fileName()), opt.key.constData(), opt.kind.constData());
            continue;
        }
        w->opts.append(opt);
    }
    return w;
}

void rescan() {
    if (sinceScan.isValid() && sinceScan.elapsed() < 3000) return;
    sinceScan.start();
    const QFileInfoList folders = widgetFolders();
    const QString sig = scanSignature(folders);
    if (sig == signature) return;
    signature = sig;
    QList<const NHUIUserWidget *> found;
    for (const QFileInfo &d : folders)
        if (QFileInfo::exists(d.filePath() + QStringLiteral("/widget.js")))
            if (const NHUIUserWidget *w = load(d)) found.append(w);
    std::sort(found.begin(), found.end(), [](const NHUIUserWidget *a, const NHUIUserWidget *b) {
        return QString::fromUtf8(a->label).compare(QString::fromUtf8(b->label), Qt::CaseInsensitive) < 0;
    });
    current = found; // the old entries stay allocated on purpose (see the header)
    generation++;
    nh_log("widgets: found %d of your own", int(current.size()));
}

} // namespace

const QList<const NHUIUserWidget *> &nhui_user_widgets() {
    rescan();
    return current;
}

const NHUIUserWidget *nhui_user_widget(const QString &type) {
    if (!type.startsWith(QLatin1String("user:"))) return nullptr;
    for (const NHUIUserWidget *w : nhui_user_widgets())
        if (w->type == type) return w;
    return nullptr;
}

int nhui_user_generation() {
    rescan();
    return generation;
}
