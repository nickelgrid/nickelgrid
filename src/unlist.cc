// Nickel lists pictures and text files as books, in hidden folders too:
// wallpapers, widgets' pictures, quotes.txt. Its ExcludeSyncFolders setting
// makes it skip folders, but Nickel 4 deletes the files it had already listed
// from a folder it is then told to skip. So they are taken off its list first,
// and the setting is only added once none are left on it.

#include "unlist.h"

#include <QFile>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QVariant>

#include <NickelHook.h>

static const char library[]  = "/mnt/onboard/.kobo/KoboReader.sqlite";
static const char settings[] = "/mnt/onboard/.kobo/Kobo/Kobo eReader.conf";
static const char conn[]     = "nhui-unlist";

// Every row of the mod's folder: ContentID and BookID from its path up to, but
// not including, the next character after the slash.
static const char ours[] =
    " FROM content WHERE (ContentID >= 'file:///mnt/onboard/.adds/nickelgrid/' AND ContentID < 'file:///mnt/onboard/.adds/nickelgrid0')"
    " OR (BookID >= 'file:///mnt/onboard/.adds/nickelgrid/' AND BookID < 'file:///mnt/onboard/.adds/nickelgrid0')";

static int listed(QSqlDatabase &db) {
    QSqlQuery q(db);
    return q.exec(QStringLiteral("SELECT COUNT(*)") + QLatin1String(ours)) && q.next() ? q.value(0).toInt() : -1;
}

// True once none of the mod's files are on Nickel's list.
static bool takeOff() {
    if (!QFile::exists(QLatin1String(library))) return true; // opening it would make one
    bool ok = false;
    {
        QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), QLatin1String(conn));
        db.setDatabaseName(QLatin1String(library));
        db.setConnectOptions(QStringLiteral("QSQLITE_BUSY_TIMEOUT=1000"));
        if (db.open()) {
            const int n = listed(db);
            ok = n == 0;
            if (n > 0) {
                QSqlQuery q(db);
                ok = q.exec(QStringLiteral("DELETE") + QLatin1String(ours)) && listed(db) == 0;
                nh_log("unlist: %d of our files were listed as books, %s", n, ok ? "taken off" : qPrintable(q.lastError().text()));
            }
        }
        db.close();
    }
    QSqlDatabase::removeDatabase(QLatin1String(conn));
    return ok;
}

// The setting is a regular expression for paths to skip.
static bool covers(const QString &pattern) {
    const QRegularExpression re(QStringLiteral("^(?:") + pattern + QStringLiteral(")$"));
    for (const char *path : { ".adds/nickelgrid", ".adds/nickelgrid/wallpaper.png", ".adds/nickelgrid/widgets/a/b.txt" })
        if (!re.match(QLatin1String(path)).hasMatch()) return false;
    return true;
}

// Edits the one line and leaves every other byte alone: QSettings would write
// the whole file again. A setting that is already there is kept, and added to.
static void exclude() {
    QFile f((QLatin1String(settings)));
    if (f.size() > 1024 * 1024 || !f.open(QIODevice::ReadOnly)) return;
    QList<QByteArray> lines = f.readAll().split('\n');
    f.close();

    const QByteArray key = "ExcludeSyncFolders=", folder = "\\\\.adds/nickelgrid(?:/.*)?"; // \ is written \\ in this file
    const QByteArray eol = lines.first().endsWith('\r') ? "\r" : "";
    int section = -1, at = -1;
    bool inside = false;
    for (int i = 0; i < lines.size(); i++) {
        const QByteArray l = lines[i].trimmed();
        if (l.startsWith('[')) {
            inside = l == "[FeatureSettings]";
            if (inside && section < 0) section = i;
        } else if (inside && l.startsWith(key)) {
            at = i;
        }
    }

    if (at >= 0) {
        QByteArray value = lines[at].trimmed().mid(key.size());
        const bool quoted = value.size() > 1 && value.startsWith('"') && value.endsWith('"');
        if (quoted) value = value.mid(1, value.size() - 2);
        QString theirs = QString::fromUtf8(value);
        theirs.replace(QLatin1String("\\\\"), QLatin1String("\\"));
        if (!QRegularExpression(theirs).isValid()) {
            nh_log("unlist: ExcludeSyncFolders isn't a valid pattern, left alone");
            return;
        }
        if (!value.isEmpty() && covers(theirs)) return;
        value = value.isEmpty() ? folder : "(?:" + value + "|" + folder + ")";
        lines[at] = key + (quoted ? "\"" + value + "\"" : value) + eol;
    } else if (section >= 0) {
        lines.insert(section + 1, key + folder + eol);
    } else {
        while (lines.size() > 1 && lines.last().trimmed().isEmpty()) lines.removeLast();
        lines << eol << "[FeatureSettings]" + eol << key + folder + eol << QByteArray();
    }

    QByteArray text;
    for (int i = 0; i < lines.size(); i++) text += (i ? "\n" : "") + lines[i];
    QSaveFile out((QLatin1String(settings)));
    const bool ok = out.open(QIODevice::WriteOnly) && out.write(text) == text.size() && out.commit();
    nh_log("unlist: %s", ok ? "Nickel now skips our folder" : "couldn't change ExcludeSyncFolders");
}

void nhui_unlist() {
    if (takeOff()) exclude();
}
