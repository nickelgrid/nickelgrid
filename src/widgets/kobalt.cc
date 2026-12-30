// The reading days Kobalt (github.com/nicoverbruggen/kobalt) has kept. It adds
// its reading time to Nickel's, so new reading is counted as any other, but
// Nickel has no daily log: the days before NickelGrid was installed are only
// in Kobalt's own database (its doc/storage/database.md describes it).

#include "common.h"

#include <QFileInfo>

#define KOBALT_DIR "/mnt/onboard/.adds/kobalt"

static const char conn[] = "nhui-kobalt";
static const char copy[] = "/tmp/nickelgrid-kobalt.sqlite";
static const qint64 dayMs = 24 * 3600 * 1000, longestMs = 31 * dayMs, minuteMs = 60 * 1000;

// Kobalt keeps a log next to its database for as long as it has it open.
static bool inUse(const QString &path) {
    return QFile::exists(path + QStringLiteral("-wal")) || QFile::exists(path + QStringLiteral("-journal"));
}

// Which file it is and what it looks like, to tell when it changed.
static QString stamp(const QString &path) {
    const QFileInfo f(path);
    return QStringLiteral("%1 %2 %3").arg(path).arg(f.size()).arg(f.lastModified().toMSecsSinceEpoch());
}

static QString database() {
    for (const char *path : { KOBALT_DIR "/userdata/kobalt.sqlite", KOBALT_DIR "/kobalt.sqlite" })
        if (QFileInfo(QLatin1String(path)).isFile()) return QLatin1String(path);
    return QString();
}

static QJsonObject payload(const QSqlQuery &q, int column) {
    return QJsonDocument::fromJson(q.value(column).toByteArray()).object();
}

// Splits a session by day, from its start. Only for those from before Kobalt
// noted the hours.
static QMap<QDate, qint64> spread(qint64 started, qint64 left) {
    QMap<QDate, qint64> out;
    QDateTime at = QDateTime::fromMSecsSinceEpoch(started);
    while (left > 0) {
        const qint64 used = qMax<qint64>(1, qMin(left, at.msecsTo(QDateTime(at.date().addDays(1), QTime(0, 0)))));
        out[at.date()] += used;
        left -= used;
        at = at.addMSecs(used);
    }
    return out;
}

typedef QMap<QDate, qint64> Days;

// The day totals as Kobalt's own Activity works them out, and each book's part.
static bool readDays(QSqlDatabase &db, const QDate &from, Days &days, QMap<QDate, QMap<QString, qint64>> &books,
                     QHash<QString, QString> &titles) {
    QSqlQuery q(db);
    q.setForwardOnly(true);

    // reading-hours:<session>:<day> = {"<hour>": <ms>, ...}
    QHash<QString, Days> observed;
    if (!q.exec(QStringLiteral("SELECT name, payload FROM profile_state"
                               " WHERE name >= 'reading-hours:' AND name < 'reading-hours;' AND format = 1")))
        return false;
    while (q.next()) {
        const QStringList name = q.value(0).toString().split(QLatin1Char(':'));
        const QDate day = name.size() == 3 ? QDate::fromString(name[2], Qt::ISODate) : QDate();
        if (!day.isValid()) continue;
        qint64 ms = 0;
        const QJsonObject hours = payload(q, 1);
        for (auto it = hours.constBegin(); it != hours.constEnd(); ++it)
            ms += qBound<qint64>(0, qint64(it.value().toDouble()), dayMs);
        if (ms > 0) observed[name[1]][day] = ms;
    }

    Days older, certain; // from the sessions without hours
    q.prepare(QStringLiteral("SELECT id, identity, source_key, title, started, observed, active_ms FROM reading_sessions"
                             " WHERE active_ms > 0 AND started >= ?"));
    q.addBindValue(QDateTime(from, QTime(0, 0)).toMSecsSinceEpoch() - longestMs);
    if (!q.exec())
        return false;
    while (q.next()) {
        const qint64 started = q.value(4).toLongLong(), ms = qMin(q.value(6).toLongLong(), longestMs);
        Days own = observed.value(q.value(0).toString());
        if (own.isEmpty()) {
            own = spread(started, ms);
            const bool sameDay = QDateTime::fromMSecsSinceEpoch(started).date()
                              == QDateTime::fromMSecsSinceEpoch(q.value(5).toLongLong()).date();
            for (auto it = own.constBegin(); it != own.constEnd(); ++it) {
                older[it.key()] += it.value();
                if (sameDay) certain[it.key()] += it.value();
            }
        }
        // Nickel's ContentID; a book only in Kobalt's library has a path there.
        const QString id = q.value(1).toString().isEmpty() ? q.value(2).toString() : q.value(1).toString();
        if (id.isEmpty()) continue;
        titles.insert(id, q.value(3).toString());
        for (auto it = own.constBegin(); it != own.constEnd(); ++it)
            books[it.key()][id] += it.value();
    }

    // reading-day:<day>:<opening> = {"milliseconds": <ms>, "book": "<key>"};
    // the ones without a book are from before the hours.
    Days recorded, anonymous;
    q.prepare(QStringLiteral("SELECT name, payload FROM profile_state WHERE name >= ? AND name < 'reading-day;' AND format = 1"));
    q.addBindValue(QStringLiteral("reading-day:") + from.toString(Qt::ISODate));
    if (!q.exec())
        return false;
    while (q.next()) {
        const QStringList name = q.value(0).toString().split(QLatin1Char(':'));
        const QDate day = name.size() == 3 ? QDate::fromString(name[1], Qt::ISODate) : QDate();
        const QJsonObject o = payload(q, 1);
        const double ms = o.value(QStringLiteral("milliseconds")).toDouble();
        if (!day.isValid() || !(ms > 0)) continue;
        (o.value(QStringLiteral("book")).toString().isEmpty() ? anonymous : recorded)[day] += qint64(qMin(ms, double(dayMs)));
    }
    for (const Days *d : { &recorded, &anonymous, &older })
        for (const QDate &day : d->keys())
            days[day] = recorded.value(day)
                      + (anonymous.value(day) > 0 ? qMax(anonymous.value(day), certain.value(day)) : older.value(day));
    return true;
}

bool nhui_kobalt_waiting(const QJsonObject &history) {
    return !history.contains(QStringLiteral("kobalt")) && !database().isEmpty();
}

bool nhui_kobalt_read(QJsonObject &history, const QSet<QString> &known, const QDate &from) {
    const QString path = database();
    if (path.isEmpty() || inUse(path)) return false; // it may be gone; its days stay
    const QString is = stamp(path);
    if (history.value(QStringLiteral("kobalt")).toObject().value(QStringLiteral("file")).toString() == is) return false;

    // Read from a copy, so a lock of ours never keeps Kobalt from its own file.
    const QString tmp = QLatin1String(copy);
    QFile::remove(tmp);
    if (QFileInfo(path).size() > 64 * 1024 * 1024 || !QFile::copy(path, tmp) || inUse(path) || stamp(path) != is) {
        QFile::remove(tmp);
        nh_log("kobalt: could not copy its reading history");
        return false;
    }
    Days days;
    QMap<QDate, QMap<QString, qint64>> books;
    QHash<QString, QString> titles;
    bool ok = false;
    {
        QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), QLatin1String(conn));
        db.setDatabaseName(tmp);
        db.setConnectOptions(QStringLiteral("QSQLITE_OPEN_READONLY"));
        ok = db.open() && readDays(db, QDate(2000, 1, 1), days, books, titles);
        db.close();
    }
    QSqlDatabase::removeDatabase(QLatin1String(conn));
    QFile::remove(tmp);

    QJsonObject o = history.value(QStringLiteral("kobalt")).toObject();
    o.insert(QStringLiteral("file"), is); // even if it can't be read: not again until it changes
    if (ok) {
        const QDate today = QDate::currentDate();
        QJsonObject outDays, outBooks, outTitles;
        for (auto it = days.constBegin(); it != days.constEnd(); ++it) {
            if (it.key() > today || it.value() < minuteMs) continue; // Kobalt's own minimum
            const QString key = it.key().toString(Qt::ISODate);
            outDays.insert(key, int(qMin(it.value(), dayMs) / 1000));
            if (it.key() < from) continue;
            QJsonObject one;
            const QMap<QString, qint64> read = books.value(it.key());
            for (auto b = read.constBegin(); b != read.constEnd(); ++b) {
                if (!known.contains(b.key()) || b.value() < 1000) continue;
                one.insert(b.key(), int(qMin(b.value(), dayMs) / 1000));
                outTitles.insert(b.key(), titles.value(b.key()));
            }
            if (!one.isEmpty()) outBooks.insert(key, one);
        }
        o.insert(QStringLiteral("days"), outDays);
        o.insert(QStringLiteral("books"), outBooks);
        o.insert(QStringLiteral("titles"), outTitles);
        nh_log("kobalt: read %d days", int(outDays.size()));
    } else {
        nh_log("kobalt: could not read its reading history");
    }
    history.insert(QStringLiteral("kobalt"), o);
    return true;
}

// Reading in Kobalt since NickelGrid was installed is in both, so the larger
// one counts, book by book where they are known.
void nhui_kobalt_add(const QJsonObject &history, QMap<QDate, int> &days) {
    const QJsonObject o = history.value(QStringLiteral("kobalt")).toObject();
    const QJsonObject theirs = o.value(QStringLiteral("days")).toObject(), books = o.value(QStringLiteral("books")).toObject(),
                      ours = history.value(QStringLiteral("books")).toObject();
    for (auto it = theirs.constBegin(); it != theirs.constEnd(); ++it) {
        const QDate day = QDate::fromString(it.key(), Qt::ISODate);
        if (!day.isValid()) continue;
        QJsonObject read = ours.value(it.key()).toObject();
        nhui_kobalt_books(books.value(it.key()).toObject(), read);
        int sum = 0;
        for (const QJsonValue &s : read) sum += s.toInt();
        days[day] = qMax(qMax(days.value(day), it.value().toInt()), sum);
    }
}

void nhui_kobalt_books(const QJsonObject &theirs, QJsonObject &read) {
    for (auto b = theirs.constBegin(); b != theirs.constEnd(); ++b)
        read.insert(b.key(), qMax(read.value(b.key()).toInt(), b.value().toInt()));
}
