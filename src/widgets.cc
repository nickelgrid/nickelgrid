// The mod's own Home widgets.
//
// Every widget paints itself and sizes its text to the rectangle it is given,
// so a grid cell of any span works, and every widget takes a "style". The
// looks are black and white with solid 2px lines and no shading: they survive
// e-ink partial refreshes and stay readable over a wallpaper. Fonts are the
// families Nickel's stylesheets use.

#include "look.h"
#include "widgets.h"
#include "actions.h"
#include "layouts.h"
#include "koreader_icon.h"
#include "books.h"

#include <QDateTime>
#include <QBuffer>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QPainterPath>
#include <QtMath>
#include <QFontMetrics>
#include <QImage>
#include <QImageReader>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLocale>
#include <QMouseEvent>
#include <QPainter>
#include <QPixmap>
#include <QPointer>
#include <QRandomGenerator>
#include <QSaveFile>
#include <QSqlError>
#include <QSqlQuery>
#include <QTimer>
#include <QVariant>

#include <NickelHook.h>

#define NHUI_DATA_DIR "/mnt/onboard/.adds/nickelhomeui"
#define NHUI_HISTORY  NHUI_DATA_DIR "/history.json"
#define NHUI_QUOTES   NHUI_DATA_DIR "/quotes.txt"

// --- data

static const char nhui_conn[] = "nhui-reading";

// Books only (ContentType 6); skip anything imported from a dot folder.
static const char nhui_books_where[] =
    " FROM content WHERE ContentType = 6"
    " AND ContentID NOT LIKE 'file:///mnt/onboard/.%'";

// Series position as a number, whichever column Nickel filled in.
static const char nhui_series_number[] = "COALESCE(SeriesNumberFloat, CAST(SeriesNumber AS REAL))";

static const char nhui_book_cols[] = "ContentID, Title, Attribution, ImageId, ReadStatus, ___PercentRead";

NHUIData::NHUIData() {
    db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), QLatin1String(nhui_conn));
    db.setDatabaseName(QStringLiteral("/mnt/onboard/.kobo/KoboReader.sqlite"));
    db.setConnectOptions(QStringLiteral("QSQLITE_OPEN_READONLY;QSQLITE_BUSY_TIMEOUT=250"));
    open = db.open();
    if (!open)
        nh_log("data: could not open the library database: %s", qPrintable(db.lastError().text()));
}

NHUIData::~NHUIData() {
    db.close();
    db = QSqlDatabase(); // drop the last handle before removing the connection
    QSqlDatabase::removeDatabase(QLatin1String(nhui_conn));
}

// Reads the six nhui_book_cols columns starting at first.
static NHUIBook nhui_book_from(const QSqlQuery &q, int first) {
    NHUIBook b;
    b.id      = q.value(first).toString();
    b.title   = q.value(first + 1).toString();
    b.author  = q.value(first + 2).toString();
    b.imageId = q.value(first + 3).toString();
    b.status  = q.value(first + 4).toInt();
    b.percent = qBound(0, q.value(first + 5).toInt(), 100);
    return b;
}

const NHUIReading &NHUIData::reading() {
    if (haveReading || !open)
        return r;
    haveReading = true;
    QSqlQuery q(db);
    if (q.exec(QStringLiteral("SELECT %1, RestOfBookEstimate, CurrentChapterEstimate, TimeSpentReading").arg(QLatin1String(nhui_book_cols))
               + QLatin1String(nhui_books_where)
               + QStringLiteral(" AND ReadStatus = 1 ORDER BY DateLastRead DESC LIMIT 1"))
        && q.next()) {
        r.hasCurrent         = true;
        r.current            = nhui_book_from(q, 0);
        r.secondsLeft        = q.value(6).toInt();
        r.chapterSecondsLeft = q.value(7).toInt();
        r.currentSpent       = q.value(8).toInt();
    }
    if (q.exec(QStringLiteral("SELECT SUM(ReadStatus = 2), SUM(ReadStatus = 1), COUNT(*), SUM(TimeSpentReading)")
               + QLatin1String(nhui_books_where)) && q.next()) {
        r.finished    = q.value(0).toInt();
        r.inProgress  = q.value(1).toInt();
        r.library     = q.value(2).toInt();
        r.secondsRead = q.value(3).toLongLong();
        r.ok = true;
    } else {
        nh_log("data: stats query failed: %s", qPrintable(q.lastError().text()));
    }
    return r;
}

// ISO timestamps compare correctly as text, and Nickel stores them that way.
static QString nhui_iso(const QDateTime &t) {
    return t.toUTC().toString(QStringLiteral("yyyy-MM-ddTHH:mm:ss"));
}

static QString nhui_forgotten_since() {
    return nhui_iso(QDateTime::currentDateTimeUtc().addDays(-30));
}

QList<NHUIBook> NHUIData::books(const QString &source, const QString &arg, int limit) {
    QList<NHUIBook> out;
    if (!open)
        return out;

    QString filter, order;
    bool bindArg = false, bindFrom = false;
    QString from;
    if (source == QLatin1String("year")) {
        filter = QStringLiteral(" AND ReadStatus = 2 AND LastTimeFinishedReading >= :from");
        order  = QStringLiteral("LastTimeFinishedReading DESC");
        from   = QDate(QDate::currentDate().year(), 1, 1).toString(Qt::ISODate);
        bindFrom = true;
    } else if (source == QLatin1String("forgotten")) {
        filter = QStringLiteral(" AND ReadStatus = 1 AND DateLastRead < :from");
        order  = QStringLiteral("DateLastRead");
        from   = nhui_forgotten_since();
        bindFrom = true;
    } else if (source == QLatin1String("author")) {
        filter = QStringLiteral(" AND Attribution = :arg");
        order  = QStringLiteral("ReadStatus = 1 DESC, DateLastRead IS NULL, DateLastRead DESC, rowid DESC");
        bindArg = true;
    } else if (source == QLatin1String("reading")) {
        filter = QStringLiteral(" AND ReadStatus = 1");
        order  = QStringLiteral("DateLastRead DESC");
    } else if (source == QLatin1String("new")) {
        order  = QStringLiteral("DateCreated DESC, rowid DESC"); // when the book arrived
    } else if (source == QLatin1String("unread")) {
        filter = QStringLiteral(" AND ReadStatus = 0");
        order  = QStringLiteral("DateCreated DESC, rowid DESC");
    } else if (source == QLatin1String("finished")) {
        filter = QStringLiteral(" AND ReadStatus = 2");
        order  = QStringLiteral("LastTimeFinishedReading DESC, DateLastRead DESC");
    } else if (source == QLatin1String("collection")) {
        filter = QStringLiteral(" AND ContentID IN (SELECT ContentId FROM ShelfContent"
                                " WHERE ShelfName = :arg AND _IsDeleted IN (0, 'false'))");
        order  = QStringLiteral("DateLastRead IS NULL, DateLastRead DESC, rowid DESC");
        bindArg = true;
    } else { // recent
        order  = QStringLiteral("DateLastRead IS NULL, DateLastRead DESC, rowid DESC");
    }

    QSqlQuery q(db);
    q.prepare(QStringLiteral("SELECT ") + QLatin1String(nhui_book_cols) + QStringLiteral(", WordCount, ___FileSize")
              + QLatin1String(nhui_books_where)
              + QStringLiteral(" AND IsDownloaded IN (1, 'true')") + filter
              + QStringLiteral(" ORDER BY ") + order
              + QStringLiteral(" LIMIT %1").arg(qMax(1, limit)));
    if (bindArg)
        q.bindValue(QStringLiteral(":arg"), arg);
    if (bindFrom)
        q.bindValue(QStringLiteral(":from"), from);
    if (!q.exec()) {
        nh_log("data: book query (%s) failed: %s", qPrintable(source), qPrintable(q.lastError().text()));
        return out;
    }
    while (q.next()) {
        NHUIBook b = nhui_book_from(q, 0);
        // Nickel counts words for some books only; the file size is a fair
        // stand-in (about six bytes a word, compressed).
        b.words = q.value(6).toInt() > 0 ? q.value(6).toInt() : q.value(7).toInt() / 6;
        out.append(b);
    }
    return out;
}

int NHUIData::finishedSince(const QDate &from) {
    if (!open)
        return 0;
    QSqlQuery q(db);
    q.prepare(QStringLiteral("SELECT COUNT(*)") + QLatin1String(nhui_books_where)
              + QStringLiteral(" AND ReadStatus = 2 AND LastTimeFinishedReading >= :from"));
    q.bindValue(QStringLiteral(":from"), from.toString(Qt::ISODate));
    return q.exec() && q.next() ? q.value(0).toInt() : 0;
}

bool NHUIData::highlight(const QString &pick, int maxLength, NHUIHighlight &out) {
    if (!open)
        return false;
    // Highlights with text, in books still on the device.
    const QString from = QStringLiteral(
        " FROM Bookmark b JOIN content c ON c.ContentID = b.VolumeID AND c.ContentType = 6"
        " WHERE b.Text IS NOT NULL AND length(trim(b.Text)) > 0 AND length(b.Text) <= :max"
        " AND (b.Hidden IS NULL OR b.Hidden IN (0, 'false'))");
    QSqlQuery q(db);
    q.prepare(QStringLiteral("SELECT COUNT(*)") + from);
    q.bindValue(QStringLiteral(":max"), maxLength);
    if (!q.exec() || !q.next())
        return false;
    const int count = q.value(0).toInt();
    if (count == 0)
        return false;

    int offset = 0;
    QString order = QStringLiteral("b.DateCreated, b.BookmarkID");
    if (pick == QLatin1String("latest"))
        order = QStringLiteral("b.DateCreated DESC, b.BookmarkID DESC");
    else if (pick == QLatin1String("random"))
        offset = int(QRandomGenerator::global()->bounded(count));
    else // daily: the same one all day
        offset = int(QDate::currentDate().toJulianDay() % count);

    q.prepare(QStringLiteral("SELECT b.Text, c.ContentID, c.Title, c.Attribution, c.ImageId, c.ReadStatus, c.___PercentRead")
              + from + QStringLiteral(" ORDER BY ") + order + QStringLiteral(" LIMIT 1 OFFSET %1").arg(offset));
    q.bindValue(QStringLiteral(":max"), maxLength);
    if (!q.exec() || !q.next())
        return false;
    out.text = q.value(0).toString().simplified();
    out.book = nhui_book_from(q, 1);
    return true;
}

bool NHUIData::seriesNext(NHUISeriesNext &out) {
    if (!open)
        return false;
    // The series of the most recently read book that has one...
    QSqlQuery q(db);
    if (!q.exec(QStringLiteral("SELECT Series, %1").arg(QLatin1String(nhui_series_number))
                + QLatin1String(nhui_books_where)
                + QStringLiteral(" AND Series IS NOT NULL AND Series != '' AND ReadStatus IN (1, 2)"
                                 " AND DateLastRead IS NOT NULL ORDER BY DateLastRead DESC LIMIT 1"))
        || !q.next())
        return false;
    const QString series = q.value(0).toString();
    const double number  = q.value(1).toDouble();
    out.series = series; // known even when there is no next book

    // ...and the first unfinished book after it.
    q.prepare(QStringLiteral("SELECT %1, SeriesNumber").arg(QLatin1String(nhui_book_cols))
              + QLatin1String(nhui_books_where)
              + QStringLiteral(" AND IsDownloaded IN (1, 'true') AND Series = :series AND ReadStatus != 2"
                               " AND %1 > :number ORDER BY %1 LIMIT 1").arg(QLatin1String(nhui_series_number)));
    q.bindValue(QStringLiteral(":series"), series);
    q.bindValue(QStringLiteral(":number"), number);
    if (!q.exec() || !q.next())
        return false;
    out.series = series;
    out.book   = nhui_book_from(q, 0);
    out.number = q.value(6).toString();
    return true;
}

// Whether a spine entry (its ContentID or file name) is the file in path.
static bool nhui_same_file(const QString &entry, const QString &path) {
    if (entry.isEmpty() || path.isEmpty())
        return false;
    if (entry == path || entry.endsWith(QLatin1Char('/') + path) || path.endsWith(QLatin1Char('/') + entry))
        return true;
    QString bang = path;
    bang.replace(QLatin1Char('/'), QLatin1Char('!'));
    return entry.endsWith(QLatin1Char('!') + bang);
}

bool NHUIData::chapter(NHUIChapter &out) {
    const NHUIReading &rd = reading();
    if (!rd.hasCurrent)
        return false;
    out.book = rd.current;
    out.secondsLeft = rd.chapterSecondsLeft;

    QSqlQuery q(db);
    q.prepare(QStringLiteral("SELECT ChapterIDBookmarked FROM content WHERE ContentID = :id AND ContentType = 6"));
    q.bindValue(QStringLiteral(":id"), rd.current.id);
    if (!q.exec() || !q.next())
        return false;
    const QString at = q.value(0).toString().section(QLatin1Char('#'), 0, 0);

    // The spine: each file with where it starts and how much of the book it is.
    struct Part { QString id, name; qreal offset, size; };
    QList<Part> spine;
    q.prepare(QStringLiteral("SELECT ContentID, Title, ___FileOffset, ___FileSize FROM content"
                             " WHERE ContentType = 9 AND BookID = :id ORDER BY VolumeIndex"));
    q.bindValue(QStringLiteral(":id"), rd.current.id);
    if (!q.exec())
        return false;
    while (q.next())
        spine.append({ q.value(0).toString(), q.value(1).toString(), q.value(2).toDouble(), q.value(3).toDouble() });
    if (spine.isEmpty())
        return false;
    int here = 0;
    for (int i = 0; i < spine.size(); i++)
        if (nhui_same_file(spine[i].id, at) || nhui_same_file(spine[i].name, at)) { here = i; break; }

    // The contents: each entry points at a spine file. Without one, every
    // spine file counts as a chapter.
    struct Entry { QString title; int part; };
    QList<Entry> toc;
    q.prepare(QStringLiteral("SELECT Title, ChapterIDBookmarked FROM content"
                             " WHERE ContentType = 899 AND BookID = :id ORDER BY VolumeIndex"));
    q.bindValue(QStringLiteral(":id"), rd.current.id);
    if (q.exec()) {
        while (q.next()) {
            const QString target = q.value(1).toString().section(QLatin1Char('#'), 0, 0);
            for (int i = 0; i < spine.size(); i++)
                if (spine[i].id == target || nhui_same_file(spine[i].name, target)) {
                    if (toc.isEmpty() || toc.last().part != i) // one entry per file
                        toc.append({ q.value(0).toString(), i });
                    break;
                }
        }
    }
    if (toc.isEmpty())
        for (int i = 0; i < spine.size(); i++)
            toc.append({ QString(), i });

    int cur = 0;
    for (int i = 0; i < toc.size(); i++)
        if (toc[i].part <= here) cur = i;
    for (const Entry &e : toc)
        out.starts.append(qBound<qreal>(0, spine[e.part].offset, 100));
    const qreal start = out.starts[cur];
    const qreal end = cur + 1 < toc.size() ? out.starts[cur + 1] : 100;
    out.index   = cur + 1;
    out.count   = toc.size();
    out.title   = toc[cur].title;
    out.percent = end > start ? qBound(0, int((rd.current.percent - start) * 100 / (end - start)), 100) : 0;
    return true;
}

bool NHUIData::pickBook(const QString &source, const QString &pick, NHUIPick &out) {
    if (!open)
        return false;
    QString filter, dateCol = QStringLiteral("DateLastRead");
    if (source == QLatin1String("unread")) {
        filter = QStringLiteral(" AND ReadStatus = 0");
        dateCol = QStringLiteral("DateCreated");
    } else if (source == QLatin1String("forgotten")) {
        filter = QStringLiteral(" AND ReadStatus = 1 AND DateLastRead < :from");
    } else { // unfinished
        filter = QStringLiteral(" AND ReadStatus != 2");
        dateCol = QStringLiteral("COALESCE(DateLastRead, DateCreated)");
    }
    const QString where = QLatin1String(nhui_books_where) + QStringLiteral(" AND IsDownloaded IN (1, 'true')") + filter;
    const bool bindFrom = source == QLatin1String("forgotten");

    QSqlQuery q(db);
    q.prepare(QStringLiteral("SELECT COUNT(*)") + where);
    if (bindFrom) q.bindValue(QStringLiteral(":from"), nhui_forgotten_since());
    if (!q.exec() || !q.next() || q.value(0).toInt() == 0)
        return false;
    const int count = q.value(0).toInt();
    int offset = 0;
    QString order = QStringLiteral("rowid");
    if (pick == QLatin1String("oldest"))
        order = dateCol;
    else if (pick == QLatin1String("random"))
        offset = int(QRandomGenerator::global()->bounded(count));
    else // daily, offset so it differs from the highlight of the day
        offset = int((QDate::currentDate().toJulianDay() * 7 + 3) % count);

    q.prepare(QStringLiteral("SELECT %1, %2").arg(QLatin1String(nhui_book_cols), dateCol) + where
              + QStringLiteral(" ORDER BY %1 LIMIT 1 OFFSET %2").arg(order).arg(offset));
    if (bindFrom) q.bindValue(QStringLiteral(":from"), nhui_forgotten_since());
    if (!q.exec() || !q.next())
        return false;
    out.book = nhui_book_from(q, 0);
    out.when = QDateTime::fromString(q.value(6).toString(), Qt::ISODateWithMs);
    if (!out.when.isValid())
        out.when = QDateTime::fromString(q.value(6).toString(), Qt::ISODate);
    return true;
}

QList<NHUICollection> NHUIData::collections(int limit, int coversEach) {
    QList<NHUICollection> out;
    if (!open)
        return out;
    QSqlQuery q(db);
    if (!q.exec(QStringLiteral(
            "SELECT s.Name, (SELECT COUNT(*) FROM ShelfContent sc JOIN content c ON c.ContentID = sc.ContentId"
            "   AND c.ContentType = 6 WHERE sc.ShelfName = s.Name AND sc._IsDeleted IN (0, 'false'))"
            " FROM Shelf s WHERE s._IsDeleted IN (0, 'false') AND (s._IsVisible IS NULL OR s._IsVisible NOT IN (0, 'false'))"
            " ORDER BY s.LastAccessed IS NULL, s.LastAccessed DESC, s.LastModified DESC, s.Name LIMIT %1").arg(qMax(1, limit)))) {
        nh_log("data: collections query failed: %s", qPrintable(q.lastError().text()));
        return out;
    }
    while (q.next()) {
        NHUICollection c;
        c.name  = q.value(0).toString();
        c.count = q.value(1).toInt();
        out.append(c);
    }
    for (NHUICollection &c : out)
        if (coversEach > 0 && c.count > 0)
            c.books = books(QStringLiteral("collection"), c.name, coversEach);
    return out;
}

bool NHUIData::word(const QString &pick, NHUIWord &out) {
    if (!open)
        return false;
    QSqlQuery q(db);
    if (!q.exec(QStringLiteral("SELECT COUNT(*) FROM WordList WHERE length(trim(Text)) > 0")) || !q.next())
        return false;
    const int count = q.value(0).toInt();
    if (count == 0)
        return false;
    int offset = 0;
    QString order = QStringLiteral("w.DateCreated, w.Text");
    if (pick == QLatin1String("latest"))
        order = QStringLiteral("w.DateCreated DESC, w.Text");
    else if (pick == QLatin1String("random"))
        offset = int(QRandomGenerator::global()->bounded(count));
    else
        offset = int(QDate::currentDate().toJulianDay() % count);
    if (!q.exec(QStringLiteral("SELECT w.Text, w.DateCreated, c.ContentID, c.Title, c.Attribution, c.ImageId, c.ReadStatus,"
                               " c.___PercentRead FROM WordList w LEFT JOIN content c ON c.ContentID = w.VolumeId"
                               " AND c.ContentType = 6 WHERE length(trim(w.Text)) > 0 ORDER BY %1 LIMIT 1 OFFSET %2")
                    .arg(order).arg(offset)) || !q.next())
        return false;
    out.text = q.value(0).toString().trimmed();
    out.when = QDateTime::fromString(q.value(1).toString(), Qt::ISODateWithMs);
    out.book = nhui_book_from(q, 2);
    return true;
}

bool NHUIData::author(const QString &name, NHUIAuthor &out) {
    if (!open)
        return false;
    QString who = name;
    if (who.isEmpty() || who == QLatin1String("current")) {
        const NHUIReading &rd = reading();
        who = rd.hasCurrent ? rd.current.author : QString();
    }
    QSqlQuery q(db);
    if (who.isEmpty() || who == QLatin1String("top") || who == QLatin1String("current")) {
        // The author with the most books, ties to the one read last.
        if (!q.exec(QStringLiteral("SELECT Attribution") + QLatin1String(nhui_books_where)
                    + QStringLiteral(" AND Attribution IS NOT NULL AND Attribution != ''"
                                     " GROUP BY Attribution ORDER BY COUNT(*) DESC, MAX(DateLastRead) DESC LIMIT 1"))
            || !q.next())
            return false;
        who = q.value(0).toString();
    }
    q.prepare(QStringLiteral("SELECT COUNT(*), SUM(ReadStatus = 2), SUM(ReadStatus = 1)") + QLatin1String(nhui_books_where)
              + QStringLiteral(" AND Attribution = :who"));
    q.bindValue(QStringLiteral(":who"), who);
    if (!q.exec() || !q.next() || q.value(0).toInt() == 0)
        return false;
    out.name     = who;
    out.total    = q.value(0).toInt();
    out.finished = q.value(1).toInt();
    out.reading  = q.value(2).toInt();
    return true;
}

// history.json: {"total": <Nickel's total reading seconds when last seen>,
//                "days": {"2026-12-18": <seconds read that day>, ...}}
static void nhui_read_history(QJsonObject &o, QMap<QDate, int> &days) {
    QFile f(QStringLiteral(NHUI_HISTORY));
    if (f.open(QIODevice::ReadOnly))
        o = QJsonDocument::fromJson(f.readAll()).object();
    days.clear();
    const QJsonObject d = o.value(QStringLiteral("days")).toObject();
    for (auto it = d.begin(); it != d.end(); ++it) {
        const QDate date = QDate::fromString(it.key(), Qt::ISODate);
        if (date.isValid())
            days.insert(date, it.value().toInt());
    }
}

const QMap<QDate, int> &NHUIData::history() {
    if (!haveHistory) {
        QJsonObject o;
        nhui_read_history(o, days);
        haveHistory = true;
    }
    return days;
}

void NHUIData::recordHistory() {
    const NHUIReading &rd = reading();
    if (!rd.ok)
        return;
    QJsonObject o;
    nhui_read_history(o, days);
    haveHistory = true;

    const qint64 total = rd.secondsRead;
    const bool first = !o.contains(QStringLiteral("total"));
    const qint64 last = o.value(QStringLiteral("total")).toVariant().toLongLong();
    if (!first && total == last)
        return;
    // Growth since the last look goes to today. A drop (books removed) only
    // moves the baseline.
    if (!first && total > last)
        days[QDate::currentDate()] += int(total - last);

    QJsonObject d;
    const QDate oldest = QDate::currentDate().addDays(-400);
    for (auto it = days.begin(); it != days.end(); ++it)
        if (it.key() >= oldest)
            d.insert(it.key().toString(Qt::ISODate), it.value());
    o.insert(QStringLiteral("total"), double(total));
    o.insert(QStringLiteral("days"), d);

    QSaveFile f(QStringLiteral(NHUI_HISTORY));
    if (f.open(QIODevice::WriteOnly)) {
        f.write(QJsonDocument(o).toJson(QJsonDocument::Compact));
        f.commit();
    }
}

// --- looks

QColor NHUILook::bg() const {
    switch (kind) {
    case Card: case Badge: return Qt::white;
    case Inverted:         return Qt::black;
    case Paper:            return QColor(0xf3, 0xef, 0xe6);
    default:               return Qt::transparent;
    }
}

NHUILook NHUILook::inverted() const {
    NHUILook l = *this;
    l.kind = kind == Inverted ? Card : Inverted;
    return l;
}

QRect NHUIWidget::paintFrame(QPainter &p, const QRect &r, const NHUILook &l, int pad, bool exact) {
    if (!l.framed())
        return r;
    if (!exact && pad > 0)
        pad = qMin(r.width(), r.height()) < 140 ? 12 : 20;
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    const qreal b = l.border;
    const QRectF fr = QRectF(r).adjusted(b / 2 + 0.5, b / 2 + 0.5, -b / 2 - 0.5, -b / 2 - 0.5);
    // A badge is a pill when it is short, and very rounded when it is not.
    const qreal radius = l.kind == NHUILook::Badge ? qMin(qMin(fr.width(), fr.height()) / 2, qreal(40)) : l.radius;
    p.setPen(b > 0 ? QPen(Qt::black, b) : QPen(Qt::NoPen));
    p.setBrush(l.bg().alpha() ? QBrush(l.bg()) : QBrush(Qt::NoBrush));
    p.drawRoundedRect(fr, radius, radius);
    p.restore();
    const int hpad = l.kind == NHUILook::Badge ? pad + int(radius / 3) : pad;
    return r.adjusted(hpad, pad, -hpad, -pad);
}

static NHUILook nhui_look(const QJsonObject &o, NHUILook::Kind def) {
    NHUILook l;
    const QString s = o.value(QStringLiteral("style")).toString();
    if      (s == QLatin1String("bare"))     l.kind = NHUILook::Bare;
    else if (s == QLatin1String("card"))     l.kind = NHUILook::Card;
    else if (s == QLatin1String("inverted")) l.kind = NHUILook::Inverted;
    else if (s == QLatin1String("outline"))  l.kind = NHUILook::Outline;
    else if (s == QLatin1String("paper"))    l.kind = NHUILook::Paper;
    else if (s == QLatin1String("badge"))    l.kind = NHUILook::Badge;
    else l.kind = def;
    l.radius = qBound(0, o.value(QStringLiteral("radius")).toInt(l.kind == NHUILook::Paper ? 4 : 14), 60);
    l.border = qBound(0, o.value(QStringLiteral("border")).toInt(2), 8);
    return l;
}

// --- drawing helpers

static QFont nhui_font(bool serif, int px, bool bold = false) {
    QFont f(serif ? QStringLiteral("DefaultSerif") : QStringLiteral("DefaultSansSerif"));
    f.setPixelSize(qMax(8, px));
    f.setBold(bold);
    return f;
}

// One type scale for every widget, so text with the same role looks the same
// whatever the widget's size or kind. Only display text (big numbers, the
// clock, quotes, words) is fitted to the space it has.
// All four grow with the text size setting ([look] text_size, look.cc).
static inline int nhui_sz(int px) { return (px * nhui_text_pct() + 50) / 100; }
#define NHUI_HEAD  nhui_sz(22) // headings and labels, regular weight
#define NHUI_BODY  nhui_sz(22) // secondary lines and empty-state text
#define NHUI_SMALL nhui_sz(18) // captions under covers, day letters
#define NHUI_TITLE nhui_sz(28) // book titles, serif bold

// The largest pixel size from px down to minPx at which text fits maxWidth.
static int nhui_fit(const QString &text, QFont f, int maxWidth, int px, int minPx) {
    for (; px > minPx; px -= 2) {
        f.setPixelSize(px);
        if (QFontMetrics(f).horizontalAdvance(text) <= maxWidth)
            break;
    }
    return qMax(px, minPx);
}

// The largest pixel size from px down to minPx at which wrapped text fits r.
static int nhui_fit_wrapped(const QString &text, QFont f, const QRect &r, int px, int minPx) {
    for (; px > minPx; px -= 2) {
        f.setPixelSize(px);
        if (QFontMetrics(f).boundingRect(QRect(0, 0, r.width(), 100000), Qt::TextWordWrap, text).height() <= r.height())
            break;
    }
    return qMax(px, minPx);
}

// A widget heading: one line of plain text at the heading size, as written. Returns the
// height used.
static int nhui_draw_kicker(QPainter &p, const QRect &r, const QString &text, const QColor &fg,
                            Qt::Alignment align = Qt::AlignLeft) {
    const QFont f = nhui_font(false, NHUI_HEAD);
    p.setFont(f);
    p.setPen(fg);
    const QFontMetrics fm(f);
    const int h = fm.height();
    p.drawText(QRect(r.left(), r.top(), r.width(), h), align | Qt::AlignVCenter,
               fm.elidedText(text, Qt::ElideRight, r.width()));
    return h;
}

// A heading with a second note on the right (a count, a percentage). The note
// is left out when the two would not fit on one line.
static int nhui_draw_header(QPainter &p, const QRect &r, const QString &left, const QString &right, const QColor &fg) {
    const QFontMetrics fm(nhui_font(false, NHUI_HEAD));
    const bool both = !right.isEmpty() && fm.horizontalAdvance(left) + fm.horizontalAdvance(right) + 16 <= r.width();
    const int h = nhui_draw_kicker(p, r, left, fg);
    if (both)
        p.drawText(QRect(r.left(), r.top(), r.width(), h), Qt::AlignRight | Qt::AlignVCenter, right);
    return h;
}

// Text wrapped onto at most maxLines lines (and no more than fit in r), the
// last one ending in an ellipsis when the text is longer, in the painter's
// font. Returns the bottom of what was drawn.
static int nhui_draw_lines(QPainter &p, const QRect &r, const QString &text, int maxLines,
                           Qt::Alignment align = Qt::AlignLeft) {
    const QFontMetrics fm(p.font());
    const int lh = fm.height();
    maxLines = qMin(maxLines, r.height() / qMax(1, lh));
    if (maxLines <= 0 || text.isEmpty())
        return r.top();
    const QStringList words = text.split(QLatin1Char(' '), Qt::SkipEmptyParts);
    QStringList lines;
    QString cur;
    int i = 0;
    for (; i < words.size(); i++) {
        const QString t = cur.isEmpty() ? words[i] : cur + QLatin1Char(' ') + words[i];
        if (cur.isEmpty() || fm.horizontalAdvance(t) <= r.width()) {
            cur = t;
            continue;
        }
        if (lines.size() + 1 == maxLines)
            break;
        lines << cur;
        cur = words[i];
    }
    if (i < words.size())
        cur += QLatin1Char(' ') + words.mid(i).join(QLatin1Char(' '));
    lines << cur;
    for (int k = 0; k < lines.size(); k++)
        p.drawText(QRect(r.left(), r.top() + k * lh, r.width(), lh), align | Qt::AlignVCenter,
                   fm.elidedText(lines[k], Qt::ElideRight, r.width()));
    return r.top() + lines.size() * lh;
}

// Outline bar with a solid fill: reads clearly at any e-ink depth.
static void nhui_draw_bar(QPainter &p, const QRectF &r, int percent, const QColor &fg = Qt::black,
                          const QColor &bg = Qt::white) {
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    const qreal radius = r.height() / 2;
    p.setPen(QPen(fg, 2));
    p.setBrush(bg);
    p.drawRoundedRect(r, radius, radius);
    if (percent > 0) {
        const qreal inset = qMax<qreal>(2, r.height() / 5);
        QRectF fill = r.adjusted(inset, inset, -inset, -inset);
        fill.setWidth(qMax(fill.height(), fill.width() * qMin(percent, 100) / 100.0));
        p.setPen(Qt::NoPen);
        p.setBrush(fg);
        p.drawRoundedRect(fill, fill.height() / 2, fill.height() / 2);
    }
    p.restore();
}

static QString nhui_duration(qint64 seconds) {
    if (seconds < 60)
        return QStringLiteral("<1m");
    const qint64 h = seconds / 3600, m = (seconds % 3600) / 60;
    if (h == 0)
        return QStringLiteral("%1m").arg(m);
    return m ? QStringLiteral("%1h %2m").arg(h).arg(m) : QStringLiteral("%1h").arg(h);
}

static Qt::Alignment nhui_align(const QJsonObject &o, Qt::Alignment def) {
    const QString a = o.value(QStringLiteral("align")).toString();
    if (a == QLatin1String("left"))   return Qt::AlignLeft;
    if (a == QLatin1String("center")) return Qt::AlignHCenter;
    if (a == QLatin1String("right"))  return Qt::AlignRight;
    return def;
}

// Consecutive days with reading, ending today (or yesterday, if today has
// none yet).
static int nhui_streak(const QMap<QDate, int> &days) {
    QDate d = QDate::currentDate();
    if (days.value(d) <= 0)
        d = d.addDays(-1);
    int n = 0;
    while (days.value(d) > 0) { n++; d = d.addDays(-1); }
    return n;
}

// --- covers

// Nickel keeps cover thumbnails under .kobo-images/<d1>/<d2>/<ImageId> - <kind>.parsed
// (JPEG), where d1 and d2 are the low two bytes of a PJW-style hash of the ImageId.
static QString nhui_cover_path(const NHUIBook &b, const char *kind) {
    if (b.imageId.isEmpty())
        return QString();
    quint32 h = 0;
    const QByteArray id = b.imageId.toUtf8();
    for (char c : id) {
        h = (h << 4) + (quint8)c;
        h ^= (h & 0xf0000000u) >> 23;
        h &= 0x0fffffffu;
    }
    const QString root = b.id.startsWith(QLatin1String("file:///mnt/sd/"))
                       ? QStringLiteral("/mnt/sd") : QStringLiteral("/mnt/onboard");
    return QStringLiteral("%1/.kobo-images/%2/%3/%4 - %5.parsed")
        .arg(root).arg(h & 0xff).arg((h >> 8) & 0xff).arg(b.imageId, QLatin1String(kind));
}

static QImage nhui_load_cover(const NHUIBook &b) {
    for (const char *kind : { "N3_LIBRARY_FULL", "N3_LIBRARY_GRID", "N3_FULL" }) {
        QImageReader reader(nhui_cover_path(b, kind));
        reader.setDecideFormatFromContent(true);
        const QImage img = reader.read();
        if (!img.isNull())
            return img;
    }
    return QImage();
}

// A cover drawn into r: the thumbnail, or the title in a frame when there is none.
class NHUICoverArt {
public:
    void set(const NHUIBook &b) {
        if (b.id == id && !image.isNull())
            return;
        id = b.id;
        title = b.title;
        toneDone = false;
        image = b.id.isEmpty() ? QImage() : nhui_load_cover(b);
        scaled = QPixmap();
    }
    void paint(QPainter &p, const QRect &r) {
        p.save();
        if (!image.isNull()) {
            if (scaled.size() != r.size())
                scaled = QPixmap::fromImage(image.scaled(r.size(), Qt::IgnoreAspectRatio, Qt::SmoothTransformation));
            p.drawPixmap(r.topLeft(), scaled);
        } else {
            p.fillRect(r, Qt::white);
            p.setFont(nhui_font(true, qBound(16, r.width() / 8, 28)));
            p.setPen(Qt::black);
            p.drawText(r.adjusted(14, 14, -14, -14), Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, title);
        }
        p.setRenderHint(QPainter::Antialiasing, false);
        p.setPen(QPen(Qt::black, 2));
        p.setBrush(Qt::NoBrush);
        p.drawRect(QRectF(r).adjusted(1, 1, -1, -1));
        p.restore();
    }

    // Width over height of the cover; a book's usual 2:3 without one.
    qreal aspect() const { return image.isNull() || image.height() <= 0 ? 2.0 / 3 : qreal(image.width()) / image.height(); }

    // The cover's main colour, for spines: its average, a little richer, and
    // never so pale it vanishes. Books without a cover get one from their title.
    QColor tone() {
        if (toneDone)
            return toneColor;
        toneDone = true;
        if (image.isNull()) {
            static const QRgb palette[] = { 0x2f4858, 0x6b3e26, 0x33673b, 0x7a2e3a, 0x3b4a8a, 0x8a6d1f, 0x4a4a4a, 0x5b3a6e };
            toneColor = QColor(palette[qHash(title) % 8]);
            return toneColor;
        }
        const QImage small = image.scaled(8, 12, Qt::IgnoreAspectRatio, Qt::SmoothTransformation).convertToFormat(QImage::Format_RGB32);
        qint64 r = 0, g = 0, b = 0;
        for (int y = 0; y < small.height(); y++)
            for (int x = 0; x < small.width(); x++) {
                const QRgb c = small.pixel(x, y);
                r += qRed(c); g += qGreen(c); b += qBlue(c);
            }
        const int n = small.width() * small.height();
        QColor c(int(r / n), int(g / n), int(b / n));
        int hh, ss, vv;
        c.getHsv(&hh, &ss, &vv);
        c.setHsv(hh, qMin(255, ss * 13 / 10), qMin(vv, 215));
        toneColor = c;
        return toneColor;
    }

private:
    QString id, title;
    QImage  image;
    QPixmap scaled;
    QColor  toneColor;
    bool    toneDone = false;
};

// 2:3, as large as fits in area, centred horizontally and top-aligned.
static QRect nhui_cover_rect(const QRect &area) {
    int w = area.width(), h = w * 3 / 2;
    if (h > area.height()) { h = area.height(); w = h * 2 / 3; }
    return QRect(area.left() + (area.width() - w) / 2, area.top(), w, h);
}

// --- variants: shared pieces

static QString nhui_variant(const QJsonObject &o) {
    return o.value(QStringLiteral("variant")).toString();
}

// Black or white, whichever reads better on c.
static QColor nhui_ink_on(const QColor &c) {
    return qGray(c.rgb()) < 150 ? Qt::white : Qt::black;
}

// Where things were drawn, to find what a tap lands on (the last drawn wins).
class NHUIHits {
public:
    void clear() { list.clear(); }
    void add(const QRectF &r, const QString &id) { list.append({ r, id }); }
    int size() const { return list.size(); }
    QRectF rect(int i) const { return list[i].first; }
    QString at(const QPoint &pt) const {
        for (int i = list.size() - 1; i >= 0; i--)
            if (list[i].first.contains(pt)) return list[i].second;
        return QString();
    }
    QRect rectAt(const QPoint &pt) const {
        for (int i = list.size() - 1; i >= 0; i--)
            if (list[i].first.contains(pt)) return list[i].first.toRect();
        return QRect();
    }
private:
    QList<QPair<QRectF, QString>> list;
};

// A book's spine in r: its colour, a band or two near the ends (a different
// pattern per book, so neighbours stay apart even in grey), and the title
// running down it when there is room to read it. horizontal lays the book on
// its side, the title reading normally.
static void nhui_draw_spine(QPainter &p, const QRectF &r, const QString &title, const QColor &tone, uint seed,
                            bool horizontal = false) {
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(Qt::black, 2));
    p.setBrush(tone);
    p.drawRoundedRect(r.adjusted(1, 1, -1, -1), 2, 2);
    const QColor ink = nhui_ink_on(tone);
    p.setPen(Qt::NoPen);
    p.setBrush(ink);
    // Along the book: a 0..1 position and a length; across it: inset by 3.
    const qreal thick = horizontal ? r.height() : r.width(), len = horizontal ? r.width() : r.height();
    auto band = [&](qreal at, qreal size) {
        if (horizontal) p.drawRect(QRectF(r.left() + at * len, r.top() + 3, size, thick - 6));
        else            p.drawRect(QRectF(r.left() + 3, r.top() + at * len, thick - 6, size));
    };
    const qreal bt = qMax<qreal>(2, thick * 0.07);
    switch (seed % 4) {
    case 0:
        band(0.06, bt); band(0.06 + bt * 2.5 / len, bt); band(0.94 - bt / len, bt); band(0.94 - bt * 3.5 / len, bt);
        break;
    case 1: band(0.07, len * 0.08); break;
    case 2: {
        const QPointF c = horizontal ? QPointF(r.right() - len * 0.1, r.center().y()) : QPointF(r.center().x(), r.bottom() - len * 0.1);
        p.drawEllipse(c, thick * 0.17, thick * 0.17);
        break;
    }
    default: band(0.85, len * 0.08); break;
    }
    const int px = qMin(26, int(thick * 0.52));
    if (px >= 14 && !title.isEmpty()) {
        const QFont f = nhui_font(true, px, true);
        p.setFont(f);
        p.setPen(ink);
        const qreal tl = len * 0.62;
        p.translate(r.center());
        if (!horizontal) p.rotate(90);
        p.drawText(QRectF(-tl / 2, -thick / 2, tl, thick), Qt::AlignCenter, QFontMetrics(f).elidedText(title, Qt::ElideRight, int(tl)));
    }
    p.restore();
}

static QColor nhui_palette(uint i) {
    static const QRgb palette[] = { 0x2f4858, 0x6b3e26, 0x33673b, 0x7a2e3a, 0x3b4a8a, 0x8a6d1f, 0x4a4a4a, 0x5b3a6e };
    return QColor(palette[i % 8]);
}

static QColor nhui_tone(const QList<NHUICoverArt*> &arts, int i) {
    return i < arts.size() && arts[i] ? arts[i]->tone() : QColor(0x4a, 0x4a, 0x4a);
}

// How wide a book's spine is, as a share of its height: longer books are thicker.
static qreal nhui_spine_ratio(const NHUIBook &b) {
    const uint seed = qHash(b.id);
    const qreal len = b.words > 0 ? qBound(0.75, 0.75 + b.words / 160000.0, 1.6) : 1.0;
    return 0.15 * len * (0.9 + (seed % 7) * 0.035);
}

// Books as spines standing on shelves that fill area, a shelf about every
// 230px. Returns how many fitted.
static int nhui_paint_bookcase(QPainter &p, const QRect &area, const QList<NHUIBook> &books,
                               const QList<NHUICoverArt*> &arts, const QColor &fg, NHUIHits *hits) {
    const int plank = 6;
    // As few shelves as hold every book (up to one per ~230px), so a tall
    // case with a few books has tall books, not empty shelves. Books stop
    // growing at 360px; the shelves then sit at the bottom.
    const int maxRows = qBound(1, qRound(area.height() / 230.0), 8);
    auto spineFor = [&](int r) { return qMin(area.height() / r - plank - 4, 360); };
    auto holds = [&](int r, int sh) {
        int row = 0, x = area.left() + 4;
        for (const NHUIBook &b : books) {
            const int w = qRound(qBound(14.0, sh * nhui_spine_ratio(b), 90.0));
            if (x + w > area.right() - 4) { if (++row >= r) return false; x = area.left() + 4; }
            x += w + 2;
        }
        return true;
    };
    // For each number of shelves, the tallest books that still fit them all;
    // then the number that gives the tallest books.
    int rows = 1, spineH = 0;
    for (int r = 1; r <= maxRows; r++) {
        int sh = spineFor(r);
        while (sh > 40 && !holds(r, sh)) sh -= 4;
        if (holds(r, sh) && sh > spineH + 8) { spineH = sh; rows = r; }
    }
    if (spineH <= 0) { rows = maxRows; spineH = spineFor(rows); } // too many: as many as fit
    const int rowH = spineH + plank + 4;
    const int top0 = area.bottom() + 1 - rows * rowH;
    int i = 0;
    for (int r = 0; r < rows; r++) {
        const int base = top0 + (r + 1) * rowH - plank;
        int x = area.left() + 4;
        while (i < books.size()) {
            const uint seed = qHash(books[i].id);
            const int w = qRound(qBound(14.0, spineH * nhui_spine_ratio(books[i]), 90.0));
            if (x + w > area.right() - 4)
                break;
            const int h = qRound(spineH * (0.82 + (seed % 5) * 0.045));
            const QRectF sr(x, base - h, w, h);
            nhui_draw_spine(p, sr, books[i].title, nhui_tone(arts, i), seed);
            if (hits)
                hits->add(sr, books[i].id);
            x += w + 2;
            i++;
        }
        p.fillRect(QRect(area.left(), base, area.width(), plank), fg);
    }
    return i;
}

// Keeps one NHUICoverArt per book.
static void nhui_sync_arts(QList<NHUICoverArt*> &arts, const QList<NHUIBook> &books) {
    while (arts.size() > books.size()) delete arts.takeLast();
    while (arts.size() < books.size()) arts.append(new NHUICoverArt);
    for (int i = 0; i < books.size(); i++) arts[i]->set(books[i]);
}

// The variants of each widget type; the first is the default.
QList<NHUIVariant> nhui_variants(const QString &type) {
    static const struct { const char *type; NHUIVariant v; } table[] = {
        { "shelf", { "", "Covers" } }, { "shelf", { "spines", "Spines" } }, { "shelf", { "plank", "Plank" } },
        { "shelf", { "stack", "Stack" } }, { "shelf", { "fan", "Fan" } }, { "shelf", { "list", "List" } },
        { "current", { "", "Card" } }, { "current", { "open", "Open book" } }, { "current", { "bookmark", "Bookmark" } },
        { "current", { "big", "Big number" } },
        { "mosaic", { "", "Covers" } }, { "mosaic", { "bookcase", "Bookcase" } },
        { "collections", { "", "Covers" } }, { "collections", { "folders", "Folders" } },
        { "goal", { "", "Ring" } }, { "goal", { "slots", "Shelf" } }, { "goal", { "tally", "Tally" } },
        { "week", { "", "Boxes" } }, { "week", { "chain", "Chain" } }, { "week", { "bars", "Bars" } },
        { "week", { "year", "Year" } },
        { "chapter", { "", "Bars" } }, { "chapter", { "route", "Route" } }, { "chapter", { "ruler", "Ruler" } },
        { "pace", { "", "Date" } }, { "pace", { "countdown", "Countdown" } }, { "pace", { "circled", "Calendar" } },
        { "clock", { "", "Digital" } }, { "clock", { "analog", "Analog" } }, { "clock", { "words", "Words" } },
        { "clock", { "flip", "Flip" } },
        { "calendar", { "", "Month" } }, { "calendar", { "tearoff", "Tear-off" } },
        { "battery", { "", "Battery" } }, { "battery", { "segments", "Segments" } },
        { "actions", { "", "Buttons" } }, { "actions", { "dock", "Dock" } }, { "actions", { "chips", "Chips" } },
        { "highlight", { "", "Passage" } }, { "highlight", { "card", "Index card" } }, { "highlight", { "pull", "Pull quote" } },
        { "word", { "", "Word" } }, { "word", { "entry", "Dictionary" } }, { "word", { "flash", "Flash card" } },
    };
    QList<NHUIVariant> out;
    for (const auto &t : table)
        if (type == QLatin1String(t.type))
            out.append(t.v);
    return out;
}

// Remembers a press and reports a tap when the release lands in the same rect.
class NHUITapTracker {
public:
    void press(const QRect &r, const QPoint &pos) { pressed = r.contains(pos) ? r : QRect(); }
    bool release(const QPoint &pos) {
        const bool tap = !pressed.isNull() && pressed.contains(pos);
        pressed = QRect();
        return tap;
    }
private:
    QRect pressed;
};

// Holding a finger on a book shows Nickel's own book menu, as on Nickel's
// Home and in My Books. press() each time a finger goes down (an empty id
// means no book there); release() says whether the hold already fired, so
// the tap should do nothing.
class NHUIHold {
public:
    NHUIHold() {
        timer.setSingleShot(true);
        timer.setInterval(600);
        QObject::connect(&timer, &QTimer::timeout, [this] {
            if (widget) fired = nhui_book_menu(book, widget, anchor);
        });
    }
    void press(QWidget *w, const QString &id, const QRect &r) {
        fired = false;
        book = id;
        anchor = r;
        widget = w;
        if (!id.isEmpty() && nhui_can_book_menu()) timer.start();
        else timer.stop();
    }
    bool release() {
        timer.stop();
        const bool f = fired;
        fired = false;
        return f;
    }
private:
    QTimer timer;
    QPointer<QWidget> widget;
    QString book;
    QRect anchor;
    bool fired = false;
};

// A widget that opens one book when tapped anywhere on it.
class NHUIBookWidget : public NHUIWidget {
public:
    using NHUIWidget::NHUIWidget;

protected:
    QString tapBook; // empty: taps do nothing

    void mousePressEvent(QMouseEvent *ev) override {
        tap.press(tapBook.isEmpty() ? QRect() : rect(), ev->position().toPoint());
        hold.press(this, tapBook, rect());
        ev->accept();
    }
    void mouseReleaseEvent(QMouseEvent *ev) override {
        ev->accept();
        if (tap.release(ev->position().toPoint()) && !hold.release())
            nhui_open_book(tapBook, this);
        hold.release();
    }

private:
    NHUITapTracker tap;
    NHUIHold hold;
};

// Draws a cover on the left of r when r is wide enough (or when forced), and
// returns the space left for text.
static QRect nhui_side_cover(QPainter &p, NHUICoverArt &art, const QRect &r, int coverMode, int gap) {
    const bool wide = r.width() > r.height() * 11 / 10;
    if (coverMode == 0 || (coverMode < 0 && !wide))
        return r;
    // At most about 40% of the width, so tall widgets keep room for text.
    const int h = qMin(r.height(), r.width() * 2 / 5 * 3 / 2);
    if (coverMode < 0 && r.width() - h * 2 / 3 - gap < 160)
        return r; // the text beside it would be too squeezed
    const QRect cover = nhui_cover_rect(QRect(r.left(), r.top() + (r.height() - h) / 2, h * 2 / 3, h));
    art.paint(p, cover);
    return r.adjusted(cover.width() + gap, 0, 0, 0);
}

// Like nhui_side_cover, but a tall, narrow widget gets its cover on top, as
// large as leaves textH for the text under it.
static QRect nhui_place_cover(QPainter &p, NHUICoverArt &art, const QRect &r, int coverMode, int gap, int textH) {
    if (coverMode != 0 && r.height() > r.width() * 6 / 5 && r.height() - textH - gap >= qMin(r.width() * 3 / 4, 240)) {
        int h = qMin(r.width() * 3 / 2, r.height() - textH - gap), w = h * 2 / 3;
        const QRect cover(r.left(), r.top(), w, h);
        art.paint(p, cover);
        return r.adjusted(0, h + gap, 0, 0);
    }
    return nhui_side_cover(p, art, r, coverMode, gap);
}

static int nhui_cover_mode(const QJsonObject &o) {
    // "cover": true or false; anything else means "when the widget is wide".
    const QJsonValue c = o.value(QStringLiteral("cover"));
    return c.isBool() ? (c.toBool() ? 1 : 0) : -1;
}

// --- clock

// Time and (optionally) date, sized to fill the widget, refreshed on the
// minute while Home is visible. "time": false makes it a date widget.
class NHUIClock : public NHUIWidget {
public:
    NHUIClock(QWidget *parent, const QJsonObject &o) : NHUIWidget(parent) {
        showDate = o.value(QStringLiteral("date")).toBool(true);
        showTime = o.value(QStringLiteral("time")).toBool(true);
        align    = nhui_align(o, Qt::AlignHCenter);
        timer.setSingleShot(true);
        QObject::connect(&timer, &QTimer::timeout, this, [this] { tick(); });
    }

protected:
    void showEvent(QShowEvent *ev) override { NHUIWidget::showEvent(ev); tick(); }
    void hideEvent(QHideEvent *ev) override { NHUIWidget::hideEvent(ev); timer.stop(); }

    void paintEvent(QPaintEvent*) override {
        if (showTime && variant == QLatin1String("analog")) { paintAnalog(); return; }
        if (showTime && variant == QLatin1String("words"))  { paintWords(); return; }
        if (showTime && variant == QLatin1String("flip"))   { paintFlip(); return; }
        paintDefault();
    }

    // The date for under a clock: in full when it fits, shorter when not.
    static QString dateFor(const QFont &f, int width) {
        const QLocale loc = QLocale::system();
        const QDate d = QDate::currentDate();
        const QString full = loc.toString(d, QStringLiteral("dddd, d MMMM"));
        return QFontMetrics(f).horizontalAdvance(full) <= width ? full : loc.toString(d, QStringLiteral("ddd d MMM"));
    }

    void paintAnalog() {
        QPainter p(this);
        const QRect r = paintFrame(p, rect(), look, qBound(10, height() / 10, 24));
        const QColor fg = look.fg();
        const QTime now = QTime::currentTime();
        const QFont df = nhui_font(false, NHUI_HEAD), wf = nhui_font(true, NHUI_TITLE, true);
        const int dh = QFontMetrics(df).height();
        const bool wide = showDate && r.width() > r.height() * 8 / 5;
        const bool under = showDate && !wide && r.height() - qMin(r.width(), r.height()) < dh + 8 ? false
                         : showDate && !wide;
        const int dia = wide ? qMin(r.height(), r.width() * 2 / 5) : qMin(r.width(), r.height() - (under ? dh + 8 : 0));
        const QPointF c = wide ? QPointF(r.left() + dia / 2.0, r.center().y())
                               : QPointF(r.center().x(), r.top() + (r.height() - dia - (under ? dh + 8 : 0)) / 2.0 + dia / 2.0);
        const qreal R = dia / 2.0 - 2;
        p.save();
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(QPen(fg, qMax(2.0, dia / 45.0)));
        p.setBrush(Qt::NoBrush);
        p.drawEllipse(c, R, R);
        for (int k = 0; k < 12; k++) {
            const qreal a = qDegreesToRadians(k * 30.0), len = R * (k % 3 == 0 ? 0.16 : 0.08);
            const QPointF dir(qSin(a), -qCos(a));
            p.setPen(QPen(fg, qMax(1.5, dia / (k % 3 == 0 ? 40.0 : 70.0)), Qt::SolidLine, Qt::FlatCap));
            p.drawLine(c + dir * (R * 0.9), c + dir * (R * 0.9 - len));
        }
        const qreal ha = qDegreesToRadians((now.hour() % 12 + now.minute() / 60.0) * 30), ma = qDegreesToRadians(now.minute() * 6.0);
        p.setPen(QPen(fg, qMax(3.0, dia / 18.0), Qt::SolidLine, Qt::RoundCap));
        p.drawLine(c, c + QPointF(qSin(ha), -qCos(ha)) * (R * 0.5));
        p.setPen(QPen(fg, qMax(2.0, dia / 30.0), Qt::SolidLine, Qt::RoundCap));
        p.drawLine(c, c + QPointF(qSin(ma), -qCos(ma)) * (R * 0.76));
        p.setPen(Qt::NoPen);
        p.setBrush(fg);
        p.drawEllipse(c, qMax(3.0, dia / 26.0), qMax(3.0, dia / 26.0));
        p.restore();
        p.setPen(fg);
        if (wide) {
            const QRect t = r.adjusted(dia + 24, 0, 0, 0);
            const QLocale loc = QLocale::system();
            const QString day = loc.dayName(QDate::currentDate().dayOfWeek(), QLocale::LongFormat);
            const QString rest = loc.toString(QDate::currentDate(), QStringLiteral("d MMMM"));
            const int wh = QFontMetrics(wf).height();
            const int y = t.top() + (t.height() - wh - dh) / 2;
            p.setFont(wf);
            p.drawText(QRect(t.left(), y, t.width(), wh), Qt::AlignLeft | Qt::AlignVCenter,
                       QFontMetrics(wf).elidedText(day, Qt::ElideRight, t.width()));
            p.setFont(df);
            p.drawText(QRect(t.left(), y + wh, t.width(), dh), Qt::AlignLeft | Qt::AlignVCenter,
                       QFontMetrics(df).elidedText(rest, Qt::ElideRight, t.width()));
        } else if (under) {
            p.setFont(df);
            p.drawText(QRect(r.left(), int(c.y() + dia / 2.0) + 8, r.width(), dh), Qt::AlignHCenter | Qt::AlignVCenter,
                       dateFor(df, r.width()));
        }
    }

    // The time in words, to the nearest five minutes.
    void paintWords() {
        static const char *const nums[] = { "twelve", "one", "two", "three", "four", "five", "six",
                                            "seven", "eight", "nine", "ten", "eleven" };
        static const char *const mins[] = { "", "five past", "ten past", "quarter past", "twenty past", "twenty-five past",
                                            "half past", "twenty-five to", "twenty to", "quarter to", "ten to", "five to" };
        const QTime now = QTime::currentTime();
        int m5 = (now.minute() + 2) / 5, hour = now.hour();
        if (m5 == 12) { m5 = 0; hour++; }
        if (m5 >= 7) hour++;
        QString text = m5 == 0 ? QStringLiteral("%1 o\u2019clock").arg(QLatin1String(nums[hour % 12]))
                               : QStringLiteral("%1 %2").arg(QLatin1String(mins[m5]), QLatin1String(nums[hour % 12]));
        text[0] = text[0].toUpper();
        QPainter p(this);
        const QRect r = paintFrame(p, rect(), look, qBound(12, height() / 10, 24));
        const QFont df = nhui_font(false, NHUI_HEAD);
        const int dh = showDate && r.height() > 110 ? QFontMetrics(df).height() + 6 : 0;
        const QRect t(r.left(), r.top(), r.width(), r.height() - dh);
        int px = nhui_fit_wrapped(text, nhui_font(true, 0, true), t, qMin(t.height() * 10 / 24, 72), 16);
        // No word may be wider than the widget.
        for (const QString &word : text.split(QLatin1Char(' ')))
            px = qMin(px, nhui_fit(word, nhui_font(true, 0, true), t.width(), px, 12));
        const QFont f = nhui_font(true, px, true);
        // The words and the date as one group, centred.
        const QRect need = QFontMetrics(f).boundingRect(t, int(Qt::TextWordWrap | align), text);
        const int y = t.top() + qMax(0, (t.height() - need.height()) / 2) + dh / 2;
        p.setPen(look.fg());
        p.setFont(f);
        p.drawText(QRect(t.left(), y - dh / 2 + (dh ? 0 : 0), t.width(), need.height()), int(Qt::TextWordWrap | align), text);
        if (dh) {
            p.setFont(df);
            p.drawText(QRect(r.left(), y - dh / 2 + need.height() + 6, r.width(), dh - 6), align | Qt::AlignVCenter,
                       dateFor(df, r.width()));
        }
    }

    // Two split cards, like a flip clock.
    void paintFlip() {
        QPainter p(this);
        const QRect r = paintFrame(p, rect(), look, qBound(10, height() / 10, 24));
        const QLocale loc = QLocale::system();
        const QTime now = QTime::currentTime();
        const bool h12 = loc.timeFormat(QLocale::ShortFormat).contains(QLatin1Char('a'), Qt::CaseInsensitive);
        const QString hh = h12 ? QString::number(now.hour() % 12 == 0 ? 12 : now.hour() % 12) : now.toString(QStringLiteral("HH"));
        const QString mm = now.toString(QStringLiteral("mm"));
        const QFont df = nhui_font(false, NHUI_HEAD);
        const int dh = showDate && r.height() > 120 ? QFontMetrics(df).height() + 8 : 0;
        const int gap = qMax(8, r.width() / 30), apW = h12 ? 44 : 0;
        int ch = r.height() - dh;
        const int cw = qMin((r.width() - gap - apW) / 2, ch * 9 / 10);
        ch = qMin(ch, cw * 13 / 10);
        const int x0 = r.left() + (r.width() - 2 * cw - gap - apW) / 2, y0 = r.top() + (r.height() - ch - dh) / 2;
        const bool dark = look.kind == NHUILook::Inverted;
        const QColor card = dark ? Qt::white : QColor(0x1e, 0x1e, 0x1e), ink = dark ? Qt::black : Qt::white;
        const QColor split = dark ? QColor(Qt::black) : (look.bg().alpha() ? look.bg() : QColor(Qt::white));
        p.save();
        p.setRenderHint(QPainter::Antialiasing);
        for (int k = 0; k < 2; k++) {
            const QRectF c(x0 + k * (cw + gap), y0, cw, ch);
            p.setPen(Qt::NoPen);
            p.setBrush(card);
            p.drawRoundedRect(c, qMin(cw, ch) / 10.0, qMin(cw, ch) / 10.0);
            const QString t = k == 0 ? hh : mm;
            p.setFont(nhui_font(false, nhui_fit(t, nhui_font(false, 0, true), int(cw * 0.86), int(ch * 0.8), 14), true));
            p.setPen(ink);
            p.drawText(c, Qt::AlignCenter, t);
            const qreal sl = qMax(2.0, ch / 60.0);
            p.fillRect(QRectF(c.left(), c.center().y() - sl / 2, c.width(), sl), split);
            p.setPen(Qt::NoPen);
            p.setBrush(split);
            p.drawEllipse(QPointF(c.left(), c.center().y()), ch / 28.0, ch / 28.0);
            p.drawEllipse(QPointF(c.right(), c.center().y()), ch / 28.0, ch / 28.0);
        }
        p.restore();
        if (h12) {
            p.setPen(look.fg());
            p.setFont(nhui_font(false, NHUI_SMALL, true));
            p.drawText(QRect(x0 + 2 * cw + gap + 6, y0, apW, ch), Qt::AlignLeft | Qt::AlignBottom,
                       now.hour() < 12 ? QStringLiteral("AM") : QStringLiteral("PM"));
        }
        if (dh) {
            p.setPen(look.fg());
            p.setFont(df);
            p.drawText(QRect(r.left(), y0 + ch + 8, r.width(), dh - 8), Qt::AlignHCenter | Qt::AlignVCenter, dateFor(df, r.width()));
        }
    }

    void paintDefault() {
        const QDateTime now = QDateTime::currentDateTime();
        const QLocale loc = QLocale::system();
        const QString t = loc.toString(now.time(), loc.timeFormat(QLocale::ShortFormat));
        const QString d = loc.toString(now.date(), QStringLiteral("dddd, d MMMM yyyy"));

        QPainter p(this);
        const QRect r = paintFrame(p, rect(), look, qBound(10, height() / 10, 24));
        p.setPen(look.fg());
        if (!showTime) {
            // Date only: as large as fits, wrapping if it must.
            const int px = nhui_fit_wrapped(d, nhui_font(true, 0), r, qMin(r.height() * 10 / 24, 72), 16);
            p.setFont(nhui_font(true, px));
            p.drawText(r, align | Qt::AlignVCenter | Qt::TextWordWrap, d);
            return;
        }
        const int timeH = showDate ? r.height() * 72 / 100 : r.height();
        // A font's line height is about 1.2 times its pixel size.
        const int timePx = nhui_fit(t, nhui_font(false, 0, true), r.width(), qMin(timeH * 10 / 12, 220), 20);
        const QFont tf = nhui_font(false, timePx, true);
        // The date in full when it fits at a readable size, shorter when not.
        QString date = d;
        int datePx = qBound(NHUI_SMALL, timePx / 4, 40);
        if (showDate) {
            datePx = nhui_fit(d, nhui_font(false, 0), r.width(), datePx, NHUI_SMALL);
            if (QFontMetrics(nhui_font(false, datePx)).horizontalAdvance(d) > r.width()) {
                date = loc.toString(now.date(), QStringLiteral("ddd d MMM"));
                datePx = nhui_fit(date, nhui_font(false, 0), r.width(), qBound(NHUI_SMALL, timePx / 4, 40), 12);
            }
        }
        const QFont df = nhui_font(false, datePx);
        // Time and date as one group, centred in the widget.
        const int th = QFontMetrics(tf).height() * 9 / 10;
        const int dh = showDate ? QFontMetrics(df).height() + 2 : 0;
        const int top = r.top() + qMax(0, (r.height() - th - dh) / 2);
        p.setFont(tf);
        p.drawText(QRect(r.left(), top, r.width(), th), align | Qt::AlignVCenter, t);
        if (showDate) {
            p.setFont(df);
            p.drawText(QRect(r.left(), top + th + 2, r.width(), dh), align | Qt::AlignTop, date);
        }
    }

private:
    void tick() {
        update();
        if (isVisible())
            timer.start(qMax(1000, (60 - QTime::currentTime().second()) * 1000));
    }

    bool showDate, showTime;
    Qt::Alignment align;
    QTimer timer;
};

// --- stats

// Stat cards in a row (or a column, when the widget is tall). "metrics" picks
// which, in order: finished, in_progress, time, library, year, streak, today.
class NHUIStats : public NHUIWidget {
public:
    NHUIStats(QWidget *parent, const QJsonObject &o) : NHUIWidget(parent) {
        for (const QJsonValue &v : o.value(QStringLiteral("metrics")).toArray())
            metrics.append(v.toString());
        if (metrics.isEmpty())
            metrics = { QStringLiteral("finished"), QStringLiteral("in_progress"), QStringLiteral("time") };
        darkLast = o.value(QStringLiteral("dark_last")).toBool(metrics.size() > 1);
    }

    void refresh(NHUIData &data) override {
        r = data.reading();
        year = data.finishedSince(QDate(QDate::currentDate().year(), 1, 1));
        const QMap<QDate, int> &days = data.history();
        streak = nhui_streak(days);
        today = days.value(QDate::currentDate());
        update();
    }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        const int n = metrics.size();
        const bool row = width() >= height() * n * 3 / 4;
        // Short cards sit closer together.
        const int gap = !row && (height() - 24 * (n - 1)) / n < 110 ? 10 : 24;
        for (int i = 0; i < n; i++) {
            QRect c;
            if (row) {
                const int w = (width() - gap * (n - 1)) / n;
                c = QRect(i * (w + gap), 0, w, height());
            } else {
                const int h = (height() - gap * (n - 1)) / n;
                c = QRect(0, i * (h + gap), width(), h);
            }
            const bool accent = darkLast && i == n - 1 && look.framed() && look.kind != NHUILook::Outline;
            paintCard(p, c, metrics[i], accent ? look.inverted() : look);
        }
    }

private:
    void paintCard(QPainter &p, const QRect &c, const QString &metric, const NHUILook &l) {
        QString title, value, caption;
        if (metric == QLatin1String("finished")) {
            title = QStringLiteral("All time"); value = QString::number(r.finished);
            caption = r.finished == 1 ? QStringLiteral("book finished") : QStringLiteral("books finished");
        } else if (metric == QLatin1String("in_progress")) {
            title = QStringLiteral("In progress"); value = QString::number(r.inProgress);
            caption = QStringLiteral("of %1 books").arg(r.library);
        } else if (metric == QLatin1String("time")) {
            title = QStringLiteral("Time reading"); value = nhui_duration(r.secondsRead);
            caption = QStringLiteral("in total");
        } else if (metric == QLatin1String("library")) {
            title = QStringLiteral("Library"); value = QString::number(r.library);
            caption = r.library == 1 ? QStringLiteral("book") : QStringLiteral("books");
        } else if (metric == QLatin1String("year")) {
            title = QStringLiteral("This year"); value = QString::number(year);
            caption = year == 1 ? QStringLiteral("book finished") : QStringLiteral("books finished");
        } else if (metric == QLatin1String("streak")) {
            title = QStringLiteral("Streak"); value = QString::number(streak);
            caption = streak == 1 ? QStringLiteral("day") : QStringLiteral("days in a row");
        } else if (metric == QLatin1String("today")) {
            title = QStringLiteral("Today"); value = today > 0 ? nhui_duration(today) : QStringLiteral("0m");
            caption = QStringLiteral("read today");
        } else {
            title = metric; value = QStringLiteral("?");
        }

        const int pad = qBound(12, c.width() / 14, 22);
        if (c.height() < 110) {
            // Too short for three lines: the label on the left, the number on
            // the right, on one line.
            const QRect in = paintFrame(p, c, l, 0, true).adjusted(pad, 2, -pad, -2);
            p.setPen(l.fg());
            const QFont vf = nhui_font(false, nhui_fit(value, nhui_font(false, 0, true), in.width() / 2,
                                                       qBound(14, in.height() * 10 / 12, 40), 14), true);
            const int vw = QFontMetrics(vf).horizontalAdvance(value);
            p.setFont(vf);
            p.drawText(in, Qt::AlignRight | Qt::AlignVCenter, value);
            const QFont lf = nhui_font(false, qMin(NHUI_HEAD, qMax(14, in.height() * 10 / 12)));
            p.setFont(lf);
            p.drawText(in, Qt::AlignLeft | Qt::AlignVCenter,
                       QFontMetrics(lf).elidedText(title, Qt::ElideRight, qMax(0, in.width() - vw - 12)));
            return;
        }
        QRect in = paintFrame(p, c, l, pad).adjusted(0, -4, 0, 2);
        p.setPen(l.fg());
        const int small = qMin(NHUI_HEAD, qMax(14, in.height() / 5));
        p.setFont(nhui_font(false, small));
        const QFontMetrics sm(p.font());
        const int lh = sm.height();
        p.drawText(QRect(in.left(), in.top(), in.width(), lh), Qt::AlignLeft | Qt::AlignVCenter,
                   sm.elidedText(title, Qt::ElideRight, in.width()));
        p.drawText(QRect(in.left(), in.bottom() - lh, in.width(), lh), Qt::AlignLeft | Qt::AlignVCenter,
                   sm.elidedText(caption, Qt::ElideRight, in.width()));
        const QRect mid(in.left(), in.top() + lh, in.width(), in.height() - 2 * lh);
        const int px = nhui_fit(value, nhui_font(false, 0, true), in.width(), qMin(mid.height() * 10 / 12, 72), 14);
        p.setFont(nhui_font(false, px, true));
        p.drawText(mid, Qt::AlignLeft | Qt::AlignVCenter, value);
    }

    QStringList metrics;
    bool darkLast;
    NHUIReading r;
    int year = 0, streak = 0, today = 0;
};

// --- current read

// The book in progress: cover (when the widget is wide enough), title,
// author, progress and time left. Tapping it opens the book.
class NHUICurrent : public NHUIBookWidget {
public:
    NHUICurrent(QWidget *parent, const QJsonObject &o) : NHUIBookWidget(parent) {
        coverMode = nhui_cover_mode(o);
        showTitle = o.value(QStringLiteral("book_title")).toBool(true);
    }

    void refresh(NHUIData &data) override {
        r = data.reading();
        art.set(r.hasCurrent ? r.current : NHUIBook());
        tapBook = r.hasCurrent ? r.current.id : QString();
        update();
    }

protected:
    void paintEvent(QPaintEvent*) override {
        if (r.hasCurrent && variant == QLatin1String("open") && width() >= 300) { paintOpen(); return; }
        if (r.hasCurrent && variant == QLatin1String("bookmark")) { paintBookmark(); return; }
        if (r.hasCurrent && variant == QLatin1String("big"))      { paintBig(); return; }
        paintDefault();
    }

    // An open book: the title on the left page, how far on the right. The
    // page edges under each side grow as you read.
    void paintOpen() {
        QPainter p(this);
        const QRect in = paintFrame(p, rect(), look, qBound(12, width() / 20, 24));
        const QColor fg = look.fg(), bg = look.kind == NHUILook::Inverted ? Qt::black : Qt::white;
        const int pct = r.current.percent;
        const int layers = qBound(2, in.height() / 34, 6), step = 3;
        const int nl = qRound(layers * pct / 100.0), nr = layers - nl;
        const int edge = layers * step;
        const int ph = in.height() - edge, inner = in.width() - 2 * edge;
        // With a cover, the left page takes the cover's own shape and the
        // cover fills it; the right page gets the rest.
        const bool cover = coverMode == 1 || (coverMode < 0 && ph >= 150);
        const qreal aspect = qBound(0.5, art.aspect(), 1.0);
        const int lw = cover ? qMin(qRound(ph * aspect), inner * 11 / 20) : inner / 2;
        const QRect L(in.left() + edge, in.top(), lw, ph), R(L.right() + 1, in.top(), inner - lw, ph);
        p.save();
        p.setRenderHint(QPainter::Antialiasing);
        p.setBrush(bg);
        p.setPen(QPen(fg, 1.5));
        for (int k = nl; k >= 1; k--) p.drawRoundedRect(QRectF(L).translated(-k * step, k * step), 4, 4);
        for (int k = nr; k >= 1; k--) p.drawRoundedRect(QRectF(R).translated(k * step, k * step), 4, 4);
        p.setPen(QPen(fg, 2));
        const QRectF lp = QRectF(L).adjusted(1, 1, 0, -1), rp = QRectF(R).adjusted(0, 1, -1, -1);
        p.drawRoundedRect(lp, 4, 4);
        p.drawRoundedRect(rp, 4, 4);
        if (cover) {
            // Fill the page, cropping whatever the clamp leaves over.
            QSize cs(qRound(L.height() * aspect), L.height());
            cs.scale(L.size(), Qt::KeepAspectRatioByExpanding);
            const QRect cr(L.left() + (L.width() - cs.width()) / 2, L.top() + (L.height() - cs.height()) / 2,
                           cs.width(), cs.height());
            QPainterPath clip;
            clip.addRoundedRect(lp, 4, 4);
            p.setClipPath(clip);
            art.paint(p, cr);
            p.setClipping(false);
            p.setBrush(Qt::NoBrush);
            p.setPen(QPen(fg, 2));
            p.drawRoundedRect(lp, 4, 4);
        }
        p.drawLine(QPointF(L.right() + 0.5, L.top() + 1), QPointF(L.right() + 0.5, L.bottom() - 1));
        p.restore();

        const int m = qBound(8, qMin(L.width(), R.width()) / 12, 18);
        QRect rt = R.adjusted(m, m, -m, -m);
        p.setPen(fg);
        if (cover) {
            // The title heads the right page.
            if (showTitle && rt.height() >= 110) {
                const QFont tf = nhui_font(true, qBound(14, rt.width() / 9, NHUI_BODY), true);
                p.setFont(tf);
                const int y = nhui_draw_lines(p, rt, r.current.title, rt.height() >= 200 ? 2 : 1);
                rt.setTop(y + 4);
            }
        } else {
            const QRect lt = L.adjusted(m, m, -m, -m);
            const int tpx = qBound(16, qMin(lt.height() / 4, lt.width() / 6), NHUI_TITLE);
            const QFont tf = nhui_font(true, tpx, true), af = nhui_font(false, qMin(NHUI_SMALL, tpx));
            const int ah = QFontMetrics(af).height();
            p.setFont(tf);
            const bool author = !r.current.author.isEmpty() && lt.height() >= QFontMetrics(tf).height() * 2 + ah + 6;
            const int maxT = qMax(1, (lt.height() - (author ? ah + 6 : 0)) / QFontMetrics(tf).height());
            const int y = showTitle ? nhui_draw_lines(p, lt, r.current.title, qMin(maxT, 4)) + 6 : lt.top();
            if (author || (!showTitle && !r.current.author.isEmpty())) {
                p.setFont(af);
                nhui_draw_lines(p, QRect(lt.left(), y, lt.width(), lt.bottom() - y), r.current.author, 2);
            }
        }
        const QString big = QStringLiteral("%1%").arg(pct);
        const QString sub = r.secondsLeft > 0 ? QStringLiteral("%1 left").arg(nhui_duration(r.secondsLeft))
                                              : QStringLiteral("read");
        const QFont sf = nhui_font(false, qBound(14, rt.width() / 7, NHUI_SMALL));
        const int sh = rt.height() > 70 ? QFontMetrics(sf).height() : 0;
        const QFont bf = nhui_font(false, nhui_fit(big, nhui_font(false, 0, true), rt.width(),
                                                   qBound(16, (rt.height() - sh) * 10 / 13, 96), 14), true);
        const int bh = QFontMetrics(bf).height();
        const int top = rt.top() + qMax(0, (rt.height() - bh - sh) / 2);
        p.setFont(bf);
        p.drawText(QRect(rt.left(), top, rt.width(), bh), Qt::AlignCenter, big);
        if (sh) {
            p.setFont(sf);
            p.drawText(QRect(rt.left(), top + bh, rt.width(), sh), Qt::AlignCenter,
                       QFontMetrics(sf).elidedText(sub, Qt::ElideRight, rt.width()));
        }
    }

    // A ribbon hanging from the top edge, as far down as you have read.
    void paintBookmark() {
        QPainter p(this);
        const int pad = qBound(16, width() / 16, 30);
        QRect in = paintFrame(p, rect(), look, pad);
        const QColor fg = look.fg();
        const int pct = r.current.percent;
        const int rw = qBound(34, in.width() / 9, 60);
        const int top = look.framed() ? look.border : 0;
        const int len = qMax(rw + 12, qRound((height() - top - 10) * pct / 100.0));
        const qreal rx = in.right() - rw + 1, notch = rw * 0.35;
        QPolygonF rib;
        rib << QPointF(rx, top) << QPointF(rx + rw, top) << QPointF(rx + rw, top + len)
            << QPointF(rx + rw / 2.0, top + len - notch) << QPointF(rx, top + len);
        p.save();
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(QPen(Qt::black, 2));
        p.setBrush(nhui_accent());
        p.drawPolygon(rib);
        p.restore();
        const QString ps = QStringLiteral("%1%").arg(pct);
        const QFont pf = nhui_font(false, nhui_fit(ps, nhui_font(false, 0, true), rw - 8, 22, 11), true);
        const int pfh = QFontMetrics(pf).height();
        p.setFont(pf);
        p.setPen(Qt::white);
        p.drawText(QRectF(rx, qMax<qreal>(top + 4, top + len - notch - pfh - 4), rw, pfh), Qt::AlignCenter, ps);

        in.setRight(int(rx) - 16);
        const QFont tf = nhui_font(true, NHUI_TITLE, true), bf = nhui_font(false, NHUI_BODY);
        const int tlh = QFontMetrics(tf).height(), lh = QFontMetrics(bf).height();
        in = nhui_place_cover(p, art, in, coverMode, pad, 2 * tlh + lh + 8);
        p.setPen(fg);
        p.setFont(tf);
        int y = showTitle ? nhui_draw_lines(p, in, r.current.title, qBound(1, (in.height() - lh) / tlh, 3)) : in.top() - 6;
        p.setFont(bf);
        if (!r.current.author.isEmpty() && in.bottom() - y >= lh + 6)
            y = nhui_draw_lines(p, QRect(in.left(), y + 6, in.width(), in.bottom() - y - 6), r.current.author, 1);
        if (r.secondsLeft > 0 && in.bottom() - y >= lh + 12)
            p.drawText(QRect(in.left(), in.bottom() - lh, in.width(), lh), Qt::AlignLeft | Qt::AlignVCenter,
                       QFontMetrics(bf).elidedText(QStringLiteral("About %1 left").arg(nhui_duration(r.secondsLeft)),
                                                   Qt::ElideRight, in.width()));
    }

    // The percentage, as large as fits, the title and a thin bar under it.
    void paintBig() {
        QPainter p(this);
        const QRect in = paintFrame(p, rect(), look, qBound(14, width() / 16, 28));
        const QColor fg = look.fg(), bg = look.kind == NHUILook::Inverted ? Qt::black : Qt::white;
        const QFont tf = nhui_font(true, NHUI_BODY, true), sf = nhui_font(false, NHUI_SMALL);
        const int th = QFontMetrics(tf).height(), sh = QFontMetrics(sf).height();
        const bool sub = in.height() > 220 && r.secondsLeft > 0;
        const int foot = (showTitle ? th : 0) + 8 + 10 + (sub ? sh + 4 : 0);
        const QRect num(in.left(), in.top(), in.width(), in.height() - foot - 6);
        const QString n = QString::number(r.current.percent);
        const int px = nhui_fit(n + QStringLiteral("%"), nhui_font(false, 0, true), in.width(),
                                qBound(24, num.height() * 10 / 12, 280), 20);
        const QFont nf = nhui_font(false, px, true), pcf = nhui_font(false, qMax(16, px * 2 / 5), true);
        const QFontMetrics nm(nf);
        const int base = num.top() + (num.height() + nm.capHeight()) / 2;
        p.setPen(fg);
        p.setFont(nf);
        p.drawText(QPoint(in.left() - px / 20, base), n);
        p.setFont(pcf);
        p.drawText(QPoint(in.left() + nm.horizontalAdvance(n) + 2, base - nm.capHeight() + QFontMetrics(pcf).capHeight()),
                   QStringLiteral("%"));
        int y = in.bottom() - foot + 1;
        if (showTitle) {
            p.setFont(tf);
            p.drawText(QRect(in.left(), y, in.width(), th), Qt::AlignLeft | Qt::AlignVCenter,
                       QFontMetrics(tf).elidedText(r.current.title, Qt::ElideRight, in.width()));
            y += th;
        }
        if (sub) {
            p.setFont(sf);
            p.drawText(QRect(in.left(), y, in.width(), sh), Qt::AlignLeft | Qt::AlignVCenter,
                       QFontMetrics(sf).elidedText(QStringLiteral("About %1 left").arg(nhui_duration(r.secondsLeft)),
                                                   Qt::ElideRight, in.width()));
        }
        nhui_draw_bar(p, QRectF(in.left() + 1, in.bottom() - 10, in.width() - 2, 10), r.current.percent, fg, bg);
    }

    void paintDefault() {
        QPainter p(this);
        const int pad = qBound(16, width() / 16, 30);
        QRect in = paintFrame(p, rect(), look, pad);
        const QColor fg = look.fg();
        const QFont tf = nhui_font(true, NHUI_TITLE, true), bf = nhui_font(false, NHUI_BODY);
        const int tlh = QFontMetrics(tf).height(), lh = QFontMetrics(bf).height();
        p.setPen(fg);
        if (!r.hasCurrent) {
            p.setFont(tf);
            const int y = nhui_draw_lines(p, in, QStringLiteral("Nothing in progress"), 2) + 8;
            p.setFont(bf);
            nhui_draw_lines(p, QRect(in.left(), y, in.width(), in.bottom() - y),
                            QStringLiteral("Open a book from My Books to see it here."), 4);
            return;
        }
        // Full: title, author, bar, "% read" and time left. Compact (when
        // that does not fit): title and a bar with the percentage beside it.
        const int fullH = 2 * tlh + 8 + lh + 12 + 22 + 12 + 2 * lh;
        in = nhui_place_cover(p, art, in, coverMode, pad, fullH);
        const bool compact = in.height() < fullH;
        const int bottomH = compact ? 22 : 22 + 12 + 2 * lh;
        const int textBottom = in.bottom() - bottomH - 10;

        p.setFont(tf);
        const int titleLines = qMax(1, compact ? (textBottom - in.top()) / tlh : 3);
        int y = showTitle ? nhui_draw_lines(p, QRect(in.left(), in.top(), in.width(), textBottom - in.top()),
                                            r.current.title, titleLines) + 6
                          : in.top();
        if (!compact && !r.current.author.isEmpty()) {
            p.setFont(bf);
            nhui_draw_lines(p, QRect(in.left(), y, in.width(), textBottom - y), r.current.author, 2);
        }

        const QColor bg = look.kind == NHUILook::Inverted ? Qt::black : Qt::white;
        if (compact) {
            p.setFont(bf);
            const QString pct = QStringLiteral("%1%").arg(r.current.percent);
            const int pw = QFontMetrics(bf).horizontalAdvance(pct) + 12;
            const int by = in.bottom() - 22;
            nhui_draw_bar(p, QRectF(in.left() + 1, by, qMax(20, in.width() - pw - 2), 22), r.current.percent, fg, bg);
            p.setPen(fg);
            p.drawText(QRect(in.right() - pw, by - 4, pw, 30), Qt::AlignRight | Qt::AlignVCenter, pct);
            return;
        }
        int by = in.bottom() - 2 * lh - 12 - 22;
        nhui_draw_bar(p, QRectF(in.left() + 1, by, in.width() - 2, 22), r.current.percent, fg, bg);
        p.setFont(bf);
        p.setPen(fg);
        by += 22 + 12;
        p.drawText(QRect(in.left(), by, in.width(), lh), Qt::AlignLeft, QStringLiteral("%1% read").arg(r.current.percent));
        QString left;
        if (r.secondsLeft > 0)
            left = QStringLiteral("About %1 left").arg(nhui_duration(r.secondsLeft));
        if (r.chapterSecondsLeft > 0)
            left += (left.isEmpty() ? QString() : QStringLiteral(" \u00b7 "))
                  + QStringLiteral("%1 in chapter").arg(nhui_duration(r.chapterSecondsLeft));
        p.drawText(QRect(in.left(), by + lh, in.width(), lh), Qt::AlignLeft,
                   QFontMetrics(bf).elidedText(left, Qt::ElideRight, in.width()));
    }

private:
    int coverMode;
    bool showTitle = true;
    NHUIReading r;
    NHUICoverArt art;
};

// --- shelf

// One book on a shelf: its cover and a progress caption. Tapping opens it.
class NHUICover : public QWidget {
public:
    explicit NHUICover(QWidget *parent) : QWidget(parent) {}

    void setBook(const NHUIBook &b, const QColor &fg, bool caption) {
        book = b;
        art.set(b);
        this->fg = fg;
        captionHeight = caption ? 44 : 0;
        update();
    }

protected:
    int captionHeight = 44;

    // The cover (and its caption under it) centred top to bottom in the cell.
    QRect coverRect() const {
        QRect r = nhui_cover_rect(QRect(0, 0, width(), height() - captionHeight));
        r.moveTop(qMax(0, (height() - r.height() - captionHeight) / 2));
        return r;
    }

    void paintEvent(QPaintEvent*) override {
        if (book.id.isEmpty())
            return;
        QPainter p(this);
        const QRect r = coverRect();
        art.paint(p, r);
        if (captionHeight == 0)
            return;

        // Caption: a progress bar for books in progress, else a word.
        p.setFont(nhui_font(false, NHUI_SMALL));
        p.setPen(fg);
        const QRect cap(r.left(), r.bottom() + 10, r.width(), captionHeight - 10);
        if (book.status == 1) {
            const QString pct = QStringLiteral("%1%").arg(book.percent);
            const int tw = p.fontMetrics().horizontalAdvance(pct) + 12;
            nhui_draw_bar(p, QRectF(cap.left() + 1, cap.center().y() - 6, cap.width() - tw - 2, 12), book.percent,
                          fg, fg == QColor(Qt::white) ? Qt::black : Qt::white);
            p.setPen(fg);
            p.drawText(cap, Qt::AlignRight | Qt::AlignVCenter, pct);
        } else {
            p.drawText(cap, Qt::AlignLeft | Qt::AlignVCenter,
                       book.status == 2 ? QStringLiteral("Finished") : QStringLiteral("New"));
        }
    }

    void mousePressEvent(QMouseEvent *ev) override {
        tap.press(book.id.isEmpty() ? QRect() : coverRect(), ev->position().toPoint());
        hold.press(this, coverRect().contains(ev->position().toPoint()) ? book.id : QString(), coverRect());
        ev->accept();
    }
    void mouseReleaseEvent(QMouseEvent *ev) override {
        ev->accept();
        if (tap.release(ev->position().toPoint()) && !hold.release())
            nhui_open_book(book.id, this);
        hold.release();
    }
    NHUIHold hold;

private:
    NHUIBook book;
    NHUICoverArt art;
    NHUITapTracker tap;
    QColor fg = Qt::black;
};

// Covers from one source, as many as fit: the column count follows the
// widget's width (about one column per grid cell), the row count its height.
class NHUIShelf : public NHUIWidget {
public:
    NHUIShelf(QWidget *parent, const QJsonObject &o) : NHUIWidget(parent) {
        source     = o.value(QStringLiteral("source")).toString(QStringLiteral("recent"));
        collection = o.value(QStringLiteral("collection")).toString();
        if (!collection.isEmpty() && !o.contains(QStringLiteral("source")))
            source = QStringLiteral("collection");
        columns    = o.value(QStringLiteral("columns")).toInt(0);
        excludeCurrent = o.value(QStringLiteral("exclude_current")).toBool(false);
        title      = o.contains(QStringLiteral("title")) ? o.value(QStringLiteral("title")).toString() : defaultTitle();
    }

    void refresh(NHUIData &data) override {
        books = data.books(source, collection, maxBooks + 1);
        if (excludeCurrent && data.reading().hasCurrent)
            for (int i = books.size() - 1; i >= 0; i--)
                if (books[i].id == data.reading().current.id) books.removeAt(i);
        nhui_sync_arts(arts, books);
        place();
    }
    ~NHUIShelf() override { qDeleteAll(arts); }

protected:
    void resizeEvent(QResizeEvent *ev) override {
        NHUIWidget::resizeEvent(ev);
        place();
    }

    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        const QRect in = paintFrame(p, rect(), look, pad());
        if (!title.isEmpty())
            nhui_draw_kicker(p, in, title, look.fg());
        hits.clear();
        if (!variant.isEmpty() && !books.isEmpty()) {
            const QRect area = in.adjusted(0, titleHeight, 0, 0);
            if      (variant == QLatin1String("spines")) nhui_paint_bookcase(p, area, books, arts, look.fg(), &hits);
            else if (variant == QLatin1String("plank"))  paintPlank(p, area);
            else if (variant == QLatin1String("stack"))  paintStack(p, area);
            else if (variant == QLatin1String("fan"))    paintFan(p, area);
            else if (variant == QLatin1String("list"))   paintList(p, area);
        }
        if (books.isEmpty()) {
            p.setPen(look.fg());
            p.setFont(nhui_font(false, NHUI_BODY));
            p.drawText(in.adjusted(0, titleHeight, 0, 0), Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap,
                       QStringLiteral("No books here yet."));
        }
    }

private:
    static const int gap = 24, captionHeight = 44, maxBooks = 24;
    int titleHeight = 0;

    int pad() const { return look.framed() ? 20 : 0; }

    QString defaultTitle() const {
        if (source == QLatin1String("reading"))    return QStringLiteral("Reading now");
        if (source == QLatin1String("new"))        return QStringLiteral("Recently added");
        if (source == QLatin1String("unread"))     return QStringLiteral("Unread");
        if (source == QLatin1String("finished"))   return QStringLiteral("Finished");
        if (source == QLatin1String("collection")) return collection;
        return QStringLiteral("Recently read");
    }

    void mousePressEvent(QMouseEvent *ev) override {
        pressed = hits.at(ev->position().toPoint());
        hold.press(this, pressed, hits.rectAt(ev->position().toPoint()));
        ev->accept();
    }
    void mouseReleaseEvent(QMouseEvent *ev) override {
        ev->accept();
        const QString id = hits.at(ev->position().toPoint());
        if (!id.isEmpty() && id == pressed && !hold.release())
            nhui_open_book(id, this);
        hold.release();
        pressed.clear();
    }
    NHUIHold hold;

    // Covers standing on shelves, a ribbon marking how far you are.
    void paintPlank(QPainter &p, const QRect &area) {
        const QColor fg = look.fg();
        const int n = books.size(), plank = 6, rib = 18, gap = 16;
        int bestR = 1;
        double best = -1;
        for (int r = 1; r <= 4; r++) {
            int ch = (area.height() - r * (plank + rib) - (r - 1) * 8) / r;
            if (ch < 60) break;
            int cw = qMin(ch * 2 / 3, area.width());
            const int per = qMax(1, (area.width() + gap) / (cw + gap));
            const int shown = qMin(n, per * r);
            const double score = double(shown) * cw * cw * (1 + 0.05 * shown) * (shown < per * r ? 0.9 : 1.0);
            if (score > best) { best = score; bestR = r; }
        }
        const int rowH = area.height() / bestR;
        int i = 0;
        for (int r = 0; r < bestR; r++) {
            const int base = area.top() + (r + 1) * rowH - plank;
            int ch = base - (area.top() + r * rowH + rib), cw = ch * 2 / 3;
            if (cw > area.width()) { cw = area.width(); ch = cw * 3 / 2; }
            const int top = base - ch;
            for (int x = area.left(); i < n && x + cw <= area.right() + 1; x += cw + gap, i++) {
                const QRect c(x, top, cw, ch);
                arts[i]->paint(p, c);
                hits.add(c, books[i].id);
                if (books[i].status == 1) { // a ribbon at the percentage along the top
                    const qreal rx = c.left() + qBound(4.0, c.width() * books[i].percent / 100.0 - 7, c.width() - 18.0);
                    QPolygonF ribbon;
                    const qreal rt = top - rib + 2, rb = top + ch * 0.2;
                    ribbon << QPointF(rx, rt) << QPointF(rx + 14, rt) << QPointF(rx + 14, rb) << QPointF(rx + 7, rb - 7)
                           << QPointF(rx, rb);
                    p.save();
                    p.setRenderHint(QPainter::Antialiasing);
                    p.setPen(QPen(Qt::black, 2));
                    p.setBrush(nhui_accent());
                    p.drawPolygon(ribbon);
                    p.restore();
                }
            }
            p.fillRect(QRect(area.left(), base, area.width(), plank), fg);
        }
    }

    // Books lying flat in a pile, the newest on the bottom.
    void paintStack(QPainter &p, const QRect &area) {
        const int plank = 6;
        int y = area.bottom() - plank + 1;
        p.fillRect(QRect(area.left(), y, area.width(), plank), look.fg());
        for (int i = 0; i < books.size(); i++) {
            const uint seed = qHash(books[i].id);
            const int t = qBound(28, qRound(qMax(area.height() / 6, 34) * nhui_spine_ratio(books[i]) / 0.15), 58);
            if (y - t < area.top())
                break;
            const int bw = int(area.width() * (0.7 + (seed % 9) * 0.03));
            const int x = area.left() + (area.width() - bw) / 2 + int((int((seed / 9) % 5) - 2) * area.width() * 0.015);
            const QRectF r(qMax(area.left(), x), y - t, qMin(bw, area.width()), t);
            nhui_draw_spine(p, r, books[i].title, nhui_tone(arts, i), seed, true);
            hits.add(r, books[i].id);
            y -= t;
        }
    }

    // Covers spread like a hand of cards, the newest in front, in the middle.
    void paintFan(QPainter &p, const QRect &area) {
        const int n = qMin(int(books.size()), area.width() > 600 ? 7 : area.width() > 300 ? 5 : 3);
        const qreal spreadMax = n > 1 ? qMin(9.0, 32.0 / n) : 0;
        // Room for the outer cards' tilt: their corners swing out and up.
        const qreal tilt = qSin(qDegreesToRadians(spreadMax * (n - 1) / 2.0));
        int ch = int(area.height() / (1.0 + tilt * 0.9) * 0.94), cw = ch * 2 / 3;
        const int maxW = int(area.width() / (1.0 + 3.0 * tilt + 0.5 * (n - 1)));
        if (cw > maxW) { cw = maxW; ch = cw * 3 / 2; }
        const qreal step = n > 1 ? qMin(cw * 0.62, (area.width() - cw * (1 + 3.0 * tilt)) / (n - 1)) : 0;
        const qreal mid = (n - 1) / 2.0, x0 = area.left() + (area.width() - (cw + step * (n - 1))) / 2.0 + cw / 2.0;
        const qreal spread = n > 1 ? qMin(9.0, 32.0 / n) : 0;
        // Slot k (left to right) gets book order[k]: the newest in the middle.
        QList<int> slotOf(n);
        for (int b = 0; b < n; b++)
            slotOf[b] = qRound(mid + ((b % 2) ? -(b + 1) / 2 : b / 2));
        QList<int> drawOrder;
        for (int b = n - 1; b >= 0; b--) drawOrder.append(b);
        for (int b : drawOrder) {
            const int k = qBound(0, slotOf[b], n - 1);
            const qreal angle = (k - mid) * spread;
            const qreal cx = x0 + k * step, by = area.center().y() + ch / 2.0 + ch * tilt * 0.3 - qAbs(k - mid) * ch * 0.025;
            QTransform t;
            t.translate(cx, by);
            t.rotate(angle);
            p.save();
            p.setRenderHint(QPainter::SmoothPixmapTransform);
            p.setTransform(t, true);
            arts[b]->paint(p, QRect(-cw / 2, -ch, cw, ch));
            p.restore();
            hits.add(t.mapRect(QRectF(-cw / 2.0, -ch, cw, ch)), books[b].id);
        }
    }

    // One row per book: a small cover, the title and author, and progress.
    void paintList(QPainter &p, const QRect &area) {
        const QColor fg = look.fg(), bg = look.kind == NHUILook::Inverted ? Qt::black : Qt::white;
        const int rowH = qBound(72, area.height() / qMax(1, int(books.size())), 132);
        const int rows = qMax(1, qMin(int(books.size()), area.height() / rowH));
        const QFont tf = nhui_font(true, 24, true), sf = nhui_font(false, NHUI_SMALL);
        const int tlh = QFontMetrics(tf).height(), slh = QFontMetrics(sf).height();
        for (int i = 0; i < rows; i++) {
            const QRect r(area.left(), area.top() + i * rowH, area.width(), rowH);
            if (i > 0) {
                p.setPen(QPen(fg, 1));
                p.drawLine(r.left(), r.top(), r.right(), r.top());
            }
            const int chh = rowH - 16, cw = chh * 2 / 3;
            arts[i]->paint(p, QRect(r.left(), r.top() + 8, cw, chh));
            const QRect t = r.adjusted(cw + 16, 8, 0, -8);
            const bool author = !books[i].author.isEmpty() && t.height() >= tlh + 2 * slh + 8;
            const int used = tlh + (author ? slh : 0) + slh + 8;
            int y = t.top() + (t.height() - used) / 2;
            p.setPen(fg);
            p.setFont(tf);
            p.drawText(QRect(t.left(), y, t.width(), tlh), Qt::AlignLeft | Qt::AlignVCenter,
                       QFontMetrics(tf).elidedText(books[i].title, Qt::ElideRight, t.width()));
            y += tlh;
            p.setFont(sf);
            if (author) {
                p.drawText(QRect(t.left(), y, t.width(), slh), Qt::AlignLeft | Qt::AlignVCenter,
                           QFontMetrics(sf).elidedText(books[i].author, Qt::ElideRight, t.width()));
                y += slh;
            }
            y += 8;
            if (books[i].status == 1) {
                const QString pct = QStringLiteral("%1%").arg(books[i].percent);
                const int pw = QFontMetrics(sf).horizontalAdvance(pct) + 10;
                const int bw = qMin(t.width() - pw, 260);
                nhui_draw_bar(p, QRectF(t.left() + 1, y + slh / 2 - 6, bw, 12), books[i].percent, fg, bg);
                p.setPen(fg);
                p.drawText(QRect(t.left() + bw + 10, y, pw, slh), Qt::AlignLeft | Qt::AlignVCenter, pct);
            } else {
                p.drawText(QRect(t.left(), y, t.width(), slh), Qt::AlignLeft | Qt::AlignVCenter,
                           books[i].status == 2 ? QStringLiteral("Finished") : QStringLiteral("New"));
            }
            hits.add(r, books[i].id);
        }
    }

    void place() {
        const QRect in = rect().adjusted(pad(), pad(), -pad(), -pad());
        titleHeight = title.isEmpty() ? 0 : QFontMetrics(nhui_font(false, NHUI_HEAD)).height() + 12;
        if (!variant.isEmpty()) { // painted by the shelf itself
            for (NHUICover *c : covers) c->hide();
            update();
            return;
        }
        const int W = in.width(), H = in.height() - titleHeight;
        const int have = qMax(1, qMin(int(books.size()), int(maxBooks)));

        // Try every grid of columns and rows, with and without captions, and
        // keep the one whose covers cover the most of the widget (favouring a
        // few more books a little). Captions need room: they are dropped when
        // the covers would get too small with them.
        int bestC = 1, bestR = 1, bestW = 0;
        bool bestCap = false;
        double best = -1;
        for (int cap = 1; cap >= 0; cap--)
            for (int r = 1; r <= 6; r++)
                for (int c = 1; c <= 10; c++) {
                    if (c * r > have || (columns > 0 && c != columns))
                        continue;
                    const int colW = (W - gap * (c - 1)) / c;
                    const int cellH = (H - gap * (r - 1)) / r;
                    const int w = qMin(colW, (cellH - (cap ? captionHeight : 0)) * 2 / 3);
                    if (w < (cap ? 100 : 56))
                        continue;
                    const double score = double(c * r) * w * w * (1.0 + 0.06 * (c * r - 1)) * (cap ? 1.45 : 1.0);
                    if (score > best) { best = score; bestC = c; bestR = r; bestW = w; bestCap = cap; }
                }
        if (best < 0) { // nothing fits: one cover, as large as it can be
            bestW = qMax(1, qMin(W, H * 2 / 3));
        }

        // Cells as wide as the covers, left to right, rows centred top to bottom.
        const int cellH = (H - gap * (bestR - 1)) / bestR;
        const int n = bestC * bestR;
        while (covers.size() < n)
            covers.append(new NHUICover(this));
        for (int i = 0; i < covers.size(); i++) {
            NHUICover *c = covers[i];
            if (i >= n) { c->hide(); continue; }
            c->setGeometry(in.left() + (i % bestC) * (bestW + gap), in.top() + titleHeight + (i / bestC) * (cellH + gap),
                           bestW, cellH);
            c->setBook(i < books.size() ? books[i] : NHUIBook(), look.fg(), bestCap);
            c->show();
        }
        update();
    }

    QString source, collection, title, pressed;
    int columns;
    bool excludeCurrent;
    QList<NHUIBook> books;
    QList<NHUICover*> covers;
    QList<NHUICoverArt*> arts;
    NHUIHits hits;
};

// --- highlight

// A passage you highlighted, set large in serif type, with the book below.
// Tapping it opens the book.
class NHUIHighlightWidget : public NHUIBookWidget {
public:
    NHUIHighlightWidget(QWidget *parent, const QJsonObject &o) : NHUIBookWidget(parent) {
        pick      = o.value(QStringLiteral("pick")).toString(QStringLiteral("daily"));
        maxLength = qBound(40, o.value(QStringLiteral("max_length")).toInt(400), 2000);
        heading   = o.contains(QStringLiteral("title")) ? o.value(QStringLiteral("title")).toString()
                                                         : QString();
    }

    void refresh(NHUIData &data) override {
        has = data.highlight(pick, maxLength, h);
        tapBook = has ? h.book.id : QString();
        update();
    }

protected:
    void paintEvent(QPaintEvent*) override {
        if (has && variant == QLatin1String("card")) { paintCard(); return; }
        if (has && variant == QLatin1String("pull")) { paintPull(); return; }
        paintDefault();
    }

    QString source() const {
        return h.book.author.isEmpty() ? h.book.title : QStringLiteral("%1, %2").arg(h.book.title, h.book.author);
    }

    // An index card: the source over a red rule, the passage on blue lines.
    void paintCard() {
        QPainter p(this);
        const QRect in = paintFrame(p, rect(), look, qBound(18, width() / 16, 34));
        const QColor fg = look.fg();
        const QFont sf = nhui_font(false, NHUI_SMALL);
        const int sh = QFontMetrics(sf).height();
        const int x0 = look.framed() ? look.border + 2 : 0, x1 = width() - x0;
        p.setPen(fg);
        p.setFont(sf);
        p.drawText(QRect(in.left(), in.top(), in.width(), sh), Qt::AlignLeft | Qt::AlignVCenter,
                   QFontMetrics(sf).elidedText(source(), Qt::ElideRight, in.width()));
        const int rule = in.top() + sh + 6;
        const QRect textR(in.left(), rule + 4, in.width(), in.bottom() - rule - 4);
        const int px = nhui_fit_wrapped(h.text, nhui_font(true, 0), textR, qMin(textR.height() / 3, 34), 16);
        const QFont tf = nhui_font(true, px);
        const int lh = QFontMetrics(tf).height();
        p.save();
        p.setPen(QPen(QColor(0x8f, 0xa8, 0xc8), 1.5));
        for (int y = textR.top() + lh - 3; y < height() - x0 - 4; y += lh)
            p.drawLine(x0, y, x1, y);
        p.setPen(QPen(nhui_accent().lighter(125), 2));
        p.drawLine(x0, rule, x1, rule);
        p.restore();
        p.setPen(fg);
        p.setFont(tf);
        nhui_draw_lines(p, textR, h.text, textR.height() / lh);
    }

    // A large opening quotation mark, the passage beside or under it.
    void paintPull() {
        QPainter p(this);
        const QRect in = paintFrame(p, rect(), look, qBound(18, width() / 16, 34));
        const QColor fg = look.fg();
        const QFont sf = nhui_font(false, NHUI_SMALL);
        const int sh = QFontMetrics(sf).height();
        const int m = qBound(36, qMin(in.height() * 7 / 10, in.width() / 3), 200);
        const QFont mf = nhui_font(true, m, true);
        const QString mark = QStringLiteral("\u201c");
        const int mw = QFontMetrics(mf).horizontalAdvance(mark);
        const bool wide = in.width() > in.height() * 3 / 2;
        p.setPen(nhui_accent());
        p.setFont(mf);
        p.drawText(QRect(in.left() - m / 30, in.top() - m / 5, mw + 10, m), Qt::AlignLeft | Qt::AlignTop, mark);
        const QRect textR = wide ? in.adjusted(mw + 12, 0, 0, -sh - 10) : in.adjusted(0, m * 9 / 20, 0, -sh - 10);
        const int px = nhui_fit_wrapped(h.text, nhui_font(true, 0, true), textR, qMin(textR.height() / 2, 44), 12);
        QFont tf = nhui_font(true, px, true);
        tf.setItalic(true);
        p.setPen(fg);
        p.setFont(tf);
        p.drawText(textR, Qt::AlignLeft | Qt::AlignVCenter | Qt::TextWordWrap, h.text);
        p.setFont(sf);
        p.drawText(QRect(textR.left(), in.bottom() - sh, in.right() - textR.left(), sh), Qt::AlignLeft | Qt::AlignVCenter,
                   QFontMetrics(sf).elidedText(QStringLiteral("\u2014 ") + source(), Qt::ElideRight, in.right() - textR.left()));
    }

    void paintDefault() {
        QPainter p(this);
        const QRect in = paintFrame(p, rect(), look, qBound(18, width() / 16, 34));
        const QColor fg = look.fg();
        int top = in.top();
        if (!heading.isEmpty())
            top += nhui_draw_kicker(p, in, heading, fg) + 14;

        p.setPen(fg);
        if (!has) {
            p.setFont(nhui_font(false, NHUI_BODY));
            p.drawText(QRect(in.left(), top, in.width(), in.bottom() - top), Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap,
                       QStringLiteral("Highlight passages while you read, and they will show up here."));
            return;
        }

        // The source line at the bottom, the passage fills the rest.
        const QString source = h.book.author.isEmpty() ? h.book.title
                             : QStringLiteral("%1, %2").arg(h.book.title, h.book.author);
        const QFont sf = nhui_font(false, NHUI_BODY);
        const int sh = QFontMetrics(sf).height();
        const QRect textR(in.left(), top, in.width(), in.bottom() - top - sh - 16);
        const QString quote = QStringLiteral("\u201c%1\u201d").arg(h.text);
        const int px = nhui_fit_wrapped(quote, nhui_font(true, 0), textR, qMin(textR.height() / 3, 46), 16);
        p.setFont(nhui_font(true, px));
        p.drawText(textR, Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, quote);
        p.setFont(sf);
        p.drawText(QRect(in.left(), in.bottom() - sh, in.width(), sh), Qt::AlignLeft | Qt::AlignVCenter,
                   QFontMetrics(sf).elidedText(QStringLiteral("\u2014 ") + source, Qt::ElideRight, in.width()));
    }

private:
    QString pick, heading;
    int maxLength;
    bool has = false;
    NHUIHighlight h;
};

// --- reading goal

// Books finished this year (or month) against a goal, as a ring or a bar.
class NHUIGoal : public NHUIWidget {
public:
    NHUIGoal(QWidget *parent, const QJsonObject &o) : NHUIWidget(parent) {
        goal    = qMax(1, o.value(QStringLiteral("goal")).toInt(12));
        monthly = o.value(QStringLiteral("period")).toString() == QLatin1String("month");
        display = o.value(QStringLiteral("display")).toString(QStringLiteral("auto"));
    }

    void refresh(NHUIData &data) override {
        const QDate t = QDate::currentDate();
        done = data.finishedSince(monthly ? QDate(t.year(), t.month(), 1) : QDate(t.year(), 1, 1));
        update();
    }

protected:
    void paintEvent(QPaintEvent*) override {
        if (variant == QLatin1String("slots") || variant == QLatin1String("tally")) { paintMarks(); return; }
        paintDefault();
    }

    // Slots: a shelf with a spine for each book of the goal, filled as you
    // finish them. Tally: marks in fives, the ones still to go dotted.
    void paintMarks() {
        QPainter p(this);
        const QRect in = paintFrame(p, rect(), look, qBound(14, qMin(width(), height()) / 10, 26));
        const QColor fg = look.fg();
        const QDate t = QDate::currentDate();
        const QString period = monthly ? QLocale::system().toString(t, QStringLiteral("MMMM")) : QString::number(t.year());
        const int kh = nhui_draw_header(p, in, QStringLiteral("%1 of %2").arg(done).arg(goal),
                                        QStringLiteral("books in %1").arg(period), fg);
        const QRect area = in.adjusted(0, kh + 10, 0, 0);
        if (area.height() < 16) return;
        p.save();
        p.setRenderHint(QPainter::Antialiasing);
        if (variant == QLatin1String("slots")) {
            const int plank = 5, g = 3;
            // The number of shelves that gives the best-proportioned spines.
            int rows = 1, per = goal, w = 0, sh = 0, best = -1;
            for (int r = 1; r <= qMin(6, goal); r++) {
                const int pr = (goal + r - 1) / r;
                const int ww = (area.width() - g * (pr - 1)) / pr, hh = area.height() / r - plank - 4;
                const int score = qMin(ww, hh / 5);
                if (hh >= 12 && score > best) { best = score; rows = r; per = pr; w = ww; sh = hh; }
            }
            if (best < 0) { p.restore(); return; }
            const int rowH = area.height() / rows;
            w = qMin(w, qMax(10, sh * 2 / 7));
            sh = qMin(sh, w * 7);
            const int x0 = area.left() + (area.width() - (per * w + (per - 1) * g)) / 2;
            for (int i = 0; i < goal; i++) {
                const int row = i / per, col = i % per;
                const int base = area.top() + (row + 1) * rowH - plank;
                const int hh = sh - int((uint(i) * 7) % 4) * sh / 20;
                const QRectF r(x0 + col * (w + g), base - hh, w, hh);
                if (i < done) {
                    nhui_draw_spine(p, r, QString(), nhui_palette(uint(i)), uint(i) * 3);
                } else {
                    p.setPen(QPen(fg, 1.5, Qt::DashLine));
                    p.setBrush(Qt::NoBrush);
                    p.drawRoundedRect(r.adjusted(1.5, 1.5, -1.5, -0.5), 2, 2);
                }
                if (col == 0)
                    p.fillRect(QRect(area.left(), base, area.width(), plank), fg);
            }
        } else {
            const int groups = (goal + 4) / 5;
            int mh = qMin(area.height(), 140), per = 1;
            for (; mh > 14; mh -= 2) {
                per = qMax(1, int(area.width() / (mh * 0.9)));
                const int rows = (groups + per - 1) / per;
                if (rows * mh + (rows - 1) * mh / 4 <= area.height()) break;
            }
            const qreal gw = mh * 0.9;
            const int rows = (groups + per - 1) / per;
            const qreal x0 = area.left() + (area.width() - qMin(groups, per) * gw + mh * 0.2) / 2;
            const qreal y0 = area.top() + (area.height() - (rows * mh + (rows - 1) * mh / 4.0)) / 2;
            for (int i = 0; i < goal; i++) {
                const int g = i / 5, k = i % 5;
                const qreal gx = x0 + (g % per) * gw, gy = y0 + (g / per) * mh * 1.25;
                // A little wobble, the same every time, so it looks drawn by hand.
                const qreal j1 = ((i * 37) % 7 - 3) * mh / 90.0, j2 = ((i * 53) % 7 - 3) * mh / 90.0;
                if (i < done) p.setPen(QPen(fg, qMax(2.5, mh / 14.0), Qt::SolidLine, Qt::RoundCap));
                else          p.setPen(QPen(QColor(120, 120, 120), 2, Qt::DotLine, Qt::RoundCap));
                if (k < 4) {
                    const qreal x = gx + k * mh * 0.16;
                    p.drawLine(QPointF(x + j1, gy + qAbs(j2)), QPointF(x - j2, gy + mh - qAbs(j1)));
                } else {
                    p.drawLine(QPointF(gx - mh * 0.1, gy + mh * 0.78 + j1), QPointF(gx + mh * 0.6, gy + mh * 0.18 + j2));
                }
            }
        }
        p.restore();
    }

    void paintDefault() {
        QPainter p(this);
        const QRect in = paintFrame(p, rect(), look, qBound(14, qMin(width(), height()) / 10, 26));
        const QColor fg = look.fg(), bg = look.kind == NHUILook::Inverted ? Qt::black : Qt::white;
        const QDate t = QDate::currentDate();
        const QString period = monthly ? QLocale::system().toString(t, QStringLiteral("MMMM")) : QString::number(t.year());
        const QString value = QStringLiteral("%1 of %2").arg(done).arg(goal);
        const QString caption = QStringLiteral("books in %1").arg(period);
        const int pct = qMin(100, done * 100 / goal);
        const bool ring = display == QLatin1String("ring")
                       || (display != QLatin1String("bar") && in.width() < in.height() * 2);

        if (ring) {
            // The ring on the left (or alone when narrow), text beside it.
            const int d = qMin(in.height(), in.width());
            const bool besides = in.width() - d - 24 > 120;
            // Alone in a tall widget: the words go under the ring.
            const QFont uf = nhui_font(false, NHUI_BODY);
            const int uh = QFontMetrics(uf).height();
            const bool under = !besides && in.height() - d >= uh + 12;
            const QRect circle(besides ? in.left() : in.left() + (in.width() - d) / 2,
                               in.top() + (in.height() - d - (under ? uh + 12 : 0)) / 2, d, d);
            const int w = qMax(6, d / 11);
            const QRectF arc = QRectF(circle).adjusted(w / 2.0 + 1, w / 2.0 + 1, -w / 2.0 - 1, -w / 2.0 - 1);
            p.save();
            p.setRenderHint(QPainter::Antialiasing);
            p.setBrush(Qt::NoBrush);
            p.setPen(QPen(fg, 2)); // the track: two thin rings
            p.drawEllipse(arc.adjusted(-w / 2.0, -w / 2.0, w / 2.0, w / 2.0));
            p.drawEllipse(arc.adjusted(w / 2.0, w / 2.0, -w / 2.0, -w / 2.0));
            if (pct > 0) {
                p.setPen(QPen(fg, w, Qt::SolidLine, Qt::FlatCap));
                p.drawArc(arc, 90 * 16, -pct * 360 * 16 / 100);
            }
            p.restore();
            // The count inside the ring; the words beside it when there is room.
            const QRectF inner = arc.adjusted(w, w, -w, -w);
            const QString big = QString::number(done);
            const QRect side = in.adjusted(d + 24, 0, 0, 0);
            if (under) {
                p.setFont(uf);
                p.setPen(fg);
                p.drawText(QRect(in.left(), circle.bottom() + 12, in.width(), uh), Qt::AlignHCenter | Qt::AlignTop,
                           QFontMetrics(uf).elidedText(caption, Qt::ElideRight, in.width()));
            }
            p.setPen(fg);
            const QFont bf = nhui_font(false, nhui_fit(big, nhui_font(false, 0, true), int(inner.width() * 0.8),
                                                       int(inner.height() * (besides ? 0.45 : 0.36)), 12), true);
            p.setFont(bf);
            if (besides) {
                p.drawText(inner, Qt::AlignCenter, big);
            } else {
                // No room beside the ring: "of N" goes under the count.
                const QFont of = nhui_font(false, NHUI_SMALL);
                const int bh = QFontMetrics(bf).height(), oh = QFontMetrics(of).height();
                const qreal top = inner.center().y() - (bh + oh) / 2.0;
                p.drawText(QRectF(inner.left(), top, inner.width(), bh), Qt::AlignCenter, big);
                p.setFont(of);
                p.drawText(QRectF(inner.left(), top + bh, inner.width(), oh), Qt::AlignHCenter | Qt::AlignTop,
                           QStringLiteral("of %1").arg(goal));
            }
            if (besides) {
                const QFont vf = nhui_font(false, nhui_fit(value, nhui_font(false, 0, true), side.width(),
                                                           qBound(20, side.height() / 4, 48), 14), true);
                const int lh = QFontMetrics(vf).height();
                p.setFont(vf);
                p.drawText(QRect(side.left(), side.center().y() - lh, side.width(), lh), Qt::AlignLeft | Qt::AlignBottom, value);
                const QFont cf = nhui_font(false, NHUI_BODY);
                p.setFont(cf);
                p.drawText(QRect(side.left(), side.center().y() + 6, side.width(), QFontMetrics(cf).height()),
                           Qt::AlignLeft | Qt::AlignTop, QFontMetrics(cf).elidedText(caption, Qt::ElideRight, side.width()));
            }
        } else {
            // A bar: the count with its period beside it, the bar below.
            const QRect mid(in.left(), in.top(), in.width(), in.height() - 34);
            const QFont vf = nhui_font(false, nhui_fit(value, nhui_font(false, 0, true), in.width() * 3 / 5,
                                                       qMin(mid.height() * 10 / 12, 64), 14), true);
            p.setPen(fg);
            p.setFont(vf);
            const QFontMetrics vm(vf);
            // The count and the bar as one group, centred top to bottom.
            const int top = in.top() + qMax(0, (in.height() - vm.height() - 12 - 22) / 2);
            const int baseline = top + vm.ascent();
            p.drawText(QPoint(mid.left(), baseline), value);
            const int vw = vm.horizontalAdvance(value) + 14;
            const QFont cf = nhui_font(false, NHUI_BODY);
            p.setFont(cf);
            p.drawText(QPoint(mid.left() + vw, baseline), // on the count's baseline
                       QFontMetrics(cf).elidedText(caption, Qt::ElideRight, qMax(0, mid.width() - vw)));
            nhui_draw_bar(p, QRectF(in.left() + 1, qMin(in.bottom() - 22, top + vm.height() + 12), in.width() - 2, 22), pct, fg, bg);
        }
    }

private:
    int goal, done = 0;
    bool monthly;
    QString display;
};

// --- week strip / reading calendar

// One box per day, filled when you read that day for at least goal_minutes
// (hatched when you read a little), today drawn heavier, with the current
// streak. With more than 7 days the boxes wrap into weeks, like a small
// calendar heat map.
class NHUIWeek : public NHUIWidget {
public:
    NHUIWeek(QWidget *parent, const QJsonObject &o) : NHUIWidget(parent) {
        count   = qBound(7, o.value(QStringLiteral("days")).toInt(7), 7 * 26);
        fill    = !o.contains(QStringLiteral("days")); // as many weeks as fit
        goalMin = qMax(1, o.value(QStringLiteral("goal_minutes")).toInt(15));
        heading = o.contains(QStringLiteral("title")) ? o.value(QStringLiteral("title")).toString()
                : QString();
    }

    void refresh(NHUIData &data) override {
        days = data.history();
        update();
    }

protected:
    void paintEvent(QPaintEvent*) override {
        if (variant == QLatin1String("chain")) { paintChain(); return; }
        if (variant == QLatin1String("bars"))  { paintBars(); return; }
        if (variant == QLatin1String("year"))  { paintYear(); return; }
        paintDefault();
    }

    // A chain of rings, one a day: whole when you read, broken when you did not.
    void paintChain() {
        QPainter p(this);
        const QRect in = paintFrame(p, rect(), look, qBound(14, qMin(width(), height()) / 10, 24));
        const QColor fg = look.fg();
        const int streak = nhui_streak(days);
        const QDate today = QDate::currentDate();
        const int n = in.width() >= 600 ? 14 : 7;
        const QDate start = today.addDays(1 - today.dayOfWeek() - (n - 7));
        const int kh = nhui_draw_kicker(p, in, !heading.isEmpty() ? heading
                                              : streak > 0 ? QStringLiteral("%1-day streak").arg(streak)
                                                           : QStringLiteral("Start a streak today"), fg);
        const QFont lf = nhui_font(false, NHUI_SMALL);
        const int lh = QFontMetrics(lf).height();
        const QRect area = in.adjusted(0, kh + 8, 0, -lh - 6);
        qreal rw = area.width() / (1 + 0.72 * (n - 1));
        const qreal rh = qMin(rw * 0.62, qreal(area.height()));
        rw = qMin(rw, rh / 0.62);
        const qreal step = rw * 0.72, x0 = area.left() + (area.width() - (rw + step * (n - 1))) / 2;
        const qreal cy = area.top() + area.height() / 2.0;
        const qreal lw = qMax(3.0, rh / 6);
        p.save();
        p.setRenderHint(QPainter::Antialiasing);
        p.setBrush(Qt::NoBrush);
        for (int i = 0; i < n; i++) {
            const QDate d = start.addDays(i);
            const QRectF ring = QRectF(x0 + i * step, cy - rh / 2, rw, rh).adjusted(lw / 2, lw / 2, -lw / 2, -lw / 2);
            const int secs = days.value(d);
            if (d > today) {
                p.setPen(QPen(fg, 1.5, Qt::DotLine));
                p.drawEllipse(ring);
            } else if (secs > 0) {
                p.setPen(QPen(fg, secs >= goalMin * 60 ? lw : lw / 2));
                p.drawEllipse(ring);
            } else {
                p.setPen(QPen(fg, 2, Qt::SolidLine, Qt::RoundCap));
                p.drawArc(ring, 50 * 16, 260 * 16); // broken: a gap on the right
            }
            p.setFont(nhui_font(false, NHUI_SMALL, d == today));
            p.setPen(fg);
            p.drawText(QRectF(ring.center().x() - 20, in.bottom() - lh, 40, lh), Qt::AlignCenter,
                       QLocale::system().dayName(d.dayOfWeek(), QLocale::NarrowFormat));
        }
        p.restore();
    }

    // Minutes read each day as bars, the goal as a dashed line.
    void paintBars() {
        QPainter p(this);
        const QRect in = paintFrame(p, rect(), look, qBound(14, qMin(width(), height()) / 10, 24));
        const QColor fg = look.fg();
        const QDate today = QDate::currentDate();
        const int n = in.width() >= 600 ? 14 : 7;
        qint64 total = 0;
        int most = 0;
        for (int i = 0; i < n; i++) {
            const int v = days.value(today.addDays(-i));
            total += v;
            most = qMax(most, v);
        }
        const int kh = nhui_draw_header(p, in, !heading.isEmpty() ? heading
                                               : n == 7 ? QStringLiteral("Last 7 days") : QStringLiteral("Last 14 days"),
                                        total > 0 ? nhui_duration(total) : QString(), fg);
        const QFont lf = nhui_font(false, NHUI_SMALL);
        const int lh = QFontMetrics(lf).height();
        const QRect area = in.adjusted(0, kh + 10, 0, -lh - 6);
        if (area.height() < 12) return;
        const qreal top = qMax(most, goalMin * 60 * 3 / 2);
        const qreal slot = area.width() / qreal(n), bw = qMin(slot * 0.62, 60.0);
        p.save();
        p.setRenderHint(QPainter::Antialiasing);
        for (int i = 0; i < n; i++) {
            const QDate d = today.addDays(i - n + 1);
            const int v = days.value(d);
            const qreal x = area.left() + i * slot + (slot - bw) / 2;
            const qreal bh = area.height() * v / top;
            if (v > 0) {
                p.setPen(QPen(fg, 2));
                p.setBrush(v >= goalMin * 60 ? QBrush(fg) : QBrush(fg, Qt::BDiagPattern));
                p.drawRoundedRect(QRectF(x, area.bottom() - qMax(4.0, bh), bw, qMax(4.0, bh)), 3, 3);
            }
            p.setPen(fg);
            p.setFont(nhui_font(false, NHUI_SMALL, d == today));
            p.drawText(QRectF(x - 10, in.bottom() - lh, bw + 20, lh), Qt::AlignCenter,
                       QLocale::system().dayName(d.dayOfWeek(), QLocale::NarrowFormat));
        }
        const qreal gy = area.bottom() - area.height() * goalMin * 60 / top;
        p.setPen(QPen(fg, 1.5, Qt::DashLine));
        p.drawLine(QPointF(area.left(), gy), QPointF(area.right(), gy));
        p.setPen(QPen(fg, 2));
        p.drawLine(QPointF(area.left(), area.bottom() + 1), QPointF(area.right(), area.bottom() + 1));
        p.restore();
    }

    // The year so far, a column per week, as many weeks as fit.
    void paintYear() {
        QPainter p(this);
        const QRect in = paintFrame(p, rect(), look, qBound(14, qMin(width(), height()) / 10, 24));
        const QColor fg = look.fg();
        const QDate today = QDate::currentDate();
        int readDays = 0;
        for (auto it = days.lowerBound(QDate(today.year(), 1, 1)); it != days.end(); ++it)
            if (it.value() > 0) readDays++;
        const int kh = nhui_draw_header(p, in, heading.isEmpty() ? QString::number(today.year()) : heading,
                                        readDays == 1 ? QStringLiteral("1 day") : QStringLiteral("%1 days").arg(readDays), fg);
        const QRect area = in.adjusted(0, kh + 10, 0, 0);
        const int g = 3;
        const int cell = qMin(22, (area.height() - 6 * g) / 7);
        if (cell < 5) return;
        const int weeks = qMin(53, (area.width() + g) / (cell + g));
        const QDate monday = today.addDays(1 - today.dayOfWeek()).addDays(-7 * (weeks - 1));
        const int x0 = area.left() + (area.width() - (weeks * (cell + g) - g)) / 2;
        const int y0 = area.top() + (area.height() - (7 * (cell + g) - g)) / 2;
        p.save();
        p.setRenderHint(QPainter::Antialiasing);
        for (int i = 0; i < weeks * 7; i++) {
            const QDate d = monday.addDays(i);
            if (d > today) break;
            const QRectF c(x0 + (i / 7) * (cell + g), y0 + (i % 7) * (cell + g), cell, cell);
            const int v = days.value(d);
            if (v >= goalMin * 60) { p.setPen(Qt::NoPen); p.setBrush(fg); }
            else if (v > 0)        { p.setPen(Qt::NoPen); p.setBrush(QColor(150, 150, 150)); }
            else                   { p.setPen(QPen(QColor(185, 185, 185), 1)); p.setBrush(Qt::NoBrush); }
            p.drawRoundedRect(c.adjusted(0.5, 0.5, -0.5, -0.5), cell / 5.0, cell / 5.0);
            if (d == today) {
                p.setPen(QPen(fg, 2));
                p.setBrush(Qt::NoBrush);
                p.drawRoundedRect(c.adjusted(-2, -2, 2, 2), cell / 4.0, cell / 4.0);
            }
        }
        p.restore();
    }

    void paintDefault() {
        QPainter p(this);
        const QRect in = paintFrame(p, rect(), look, qBound(14, qMin(width(), height()) / 10, 24));
        const QColor fg = look.fg();
        const int streak = nhui_streak(days);
        const QDate today = QDate::currentDate();
        const QDate monday = today.addDays(1 - today.dayOfWeek());

        // Small: the streak as a big number, this week as a row of dots.
        if (in.width() < 260 && in.height() < 200) {
            const int gap = 6, dot = qMin(24, (in.width() - 6 * gap) / 7);
            const int left = in.left() + (in.width() - (7 * dot + 6 * gap)) / 2;
            paintDays(p, monday, 1, left, in.bottom() - dot, dot, gap, fg, false);
            const QFont cf = nhui_font(false, NHUI_HEAD);
            const int ch = QFontMetrics(cf).height();
            const QRect num(in.left(), in.top(), in.width(), in.bottom() - dot - 10 - ch - in.top());
            p.setPen(fg);
            p.setFont(nhui_font(false, nhui_fit(QString::number(streak), nhui_font(false, 0, true), in.width(),
                                                qBound(20, num.height() * 10 / 12, 72), 20), true));
            p.drawText(num, Qt::AlignLeft | Qt::AlignBottom, QString::number(streak));
            p.setFont(cf);
            p.drawText(QRect(in.left(), num.bottom() + 2, in.width(), ch), Qt::AlignLeft | Qt::AlignVCenter,
                       heading.isEmpty() ? (streak == 1 ? QStringLiteral("day streak") : QStringLiteral("day streak"))
                                         : QFontMetrics(cf).elidedText(heading, Qt::ElideRight, in.width()));
            return;
        }

        int top = in.top();
        if (!heading.isEmpty() || streak > 0) {
            const QString s = streak == 1 ? QStringLiteral("1 day") : QStringLiteral("%1-day streak").arg(streak);
            top += (heading.isEmpty() ? nhui_draw_kicker(p, in, streak > 0 ? s : QString(), fg)
                                      : nhui_draw_header(p, in, heading, streak > 0 ? s : QString(), fg)) + 12;
        }

        // Weeks run Monday to Sunday, ending with the current one. One week
        // has its day letters under it; more have them on top, as a header.
        const int gap = qBound(4, in.width() / 60, 14);
        const int letterH = QFontMetrics(nhui_font(false, NHUI_SMALL)).height() + 6;
        const int sideW = qMin(96, (in.width() - 6 * gap) / 7);
        int weeks = (count + 6) / 7;
        if (fill)
            weeks = qBound(1, (in.bottom() - top - letterH + gap) / (sideW + gap), 26);
        int side = qMin(sideW, (in.bottom() - top - letterH - (weeks - 1) * gap) / weeks);
        if (side < 6)
            return;
        const int left = in.left() + (in.width() - (7 * side + 6 * gap)) / 2;
        const int usedH = letterH + weeks * side + (weeks - 1) * gap;
        int y = top + qMax(0, (in.bottom() - top - usedH) / 2);
        const QDate start = monday.addDays(-7 * (weeks - 1));
        if (weeks > 1) {
            paintLetters(p, left, y, side, gap, letterH, fg);
            y += letterH;
        }
        paintDays(p, start, weeks, left, y, side, gap, fg, false);
        if (weeks == 1)
            paintLetters(p, left, y + side + 6, side, gap, letterH, fg);
    }

    void paintLetters(QPainter &p, int left, int y, int side, int gap, int h, const QColor &fg) {
        const QDate today = QDate::currentDate();
        p.setPen(fg);
        for (int i = 0; i < 7; i++) {
            p.setFont(nhui_font(false, NHUI_SMALL, i + 1 == today.dayOfWeek()));
            p.drawText(QRect(left + i * (side + gap), y, side, h - 6), Qt::AlignHCenter | Qt::AlignVCenter,
                       QLocale::system().dayName(i + 1, QLocale::NarrowFormat));
        }
    }

    // A box per day: filled when you met the goal, hatched for a little,
    // heavier for today, dotted for days still to come.
    void paintDays(QPainter &p, const QDate &start, int weeks, int left, int top, int side, int gap,
                   const QColor &fg, bool) {
        const QDate today = QDate::currentDate();
        p.save();
        p.setRenderHint(QPainter::Antialiasing);
        const qreal radius = qMin(4.0, side / 5.0);
        for (int i = 0; i < weeks * 7; i++) {
            const QDate d = start.addDays(i);
            const QRectF box(left + (i % 7) * (side + gap) + 1, top + (i / 7) * (side + gap) + 1, side - 2, side - 2);
            if (d > today) {
                p.setPen(QPen(fg, 1, Qt::DotLine));
                p.setBrush(Qt::NoBrush);
            } else {
                const int secs = days.value(d);
                p.setPen(QPen(fg, d == today ? qMin(4, qMax(2, side / 8)) : (side < 16 ? 1.5 : 2)));
                if (secs >= goalMin * 60) p.setBrush(fg);
                else if (secs > 0)        p.setBrush(QBrush(fg, Qt::BDiagPattern));
                else                      p.setBrush(Qt::NoBrush);
            }
            p.drawRoundedRect(box, radius, radius);
        }
        p.restore();
    }

private:
    int count, goalMin;
    bool fill;
    QString heading;
    QMap<QDate, int> days;
};

// --- series next

// The next unfinished book in the series you are reading. Tapping opens it.
class NHUISeries : public NHUIBookWidget {
public:
    NHUISeries(QWidget *parent, const QJsonObject &o) : NHUIBookWidget(parent) {
        coverMode = nhui_cover_mode(o);
    }

    void refresh(NHUIData &data) override {
        next = NHUISeriesNext();
        has = data.seriesNext(next);
        art.set(has ? next.book : NHUIBook());
        tapBook = has ? next.book.id : QString();
        update();
    }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        const int pad = qBound(16, width() / 16, 30);
        QRect in = paintFrame(p, rect(), look, pad);
        const QColor fg = look.fg();
        const QFont tf = nhui_font(true, NHUI_TITLE, true), bf = nhui_font(false, NHUI_BODY);
        const int tlh = QFontMetrics(tf).height(), lh = QFontMetrics(bf).height();
        if (has)
            in = nhui_place_cover(p, art, in, coverMode, pad, lh + 10 + 2 * tlh + 8 + 2 * lh);
        int y = in.top() + nhui_draw_kicker(p, in, has ? QStringLiteral("Next in %1").arg(next.series)
                                                       : QStringLiteral("Next in series"), fg) + 10;
        p.setPen(fg);
        if (!has) {
            p.setFont(bf);
            nhui_draw_lines(p, QRect(in.left(), y, in.width(), in.bottom() - y),
                            next.series.isEmpty()
                                ? QStringLiteral("Start a book that is part of a series, and the next one will show up here.")
                                : QStringLiteral("You're up to date with %1: there is no later book from it on this device.").arg(next.series),
                            6);
            return;
        }
        const QString sub = (next.number.isEmpty() ? QString() : QStringLiteral("Book %1 \u00b7 ").arg(next.number))
                          + (next.book.status == 1 ? QStringLiteral("%1 \u00b7 %2% read").arg(next.book.author).arg(next.book.percent)
                                                   : next.book.author);
        // The title gets what the line under it leaves, up to three lines.
        p.setFont(tf);
        const int titleLines = qBound(1, (in.bottom() - y - lh - 6) / tlh, 3);
        y = nhui_draw_lines(p, QRect(in.left(), y, in.width(), in.bottom() - y), next.book.title, titleLines) + 6;
        p.setFont(bf);
        nhui_draw_lines(p, QRect(in.left(), y, in.width(), in.bottom() - y), sub, 2);
    }

private:
    int coverMode;
    bool has = false;
    NHUISeriesNext next;
    NHUICoverArt art;
};

// --- shared pieces for the widgets below

// "today", "yesterday", "3 days ago", "5 weeks ago", ...
static QString nhui_ago(const QDateTime &t) {
    if (!t.isValid())
        return QString();
    const qint64 d = t.toLocalTime().date().daysTo(QDate::currentDate());
    if (d <= 0)      return QStringLiteral("today");
    if (d == 1)      return QStringLiteral("yesterday");
    if (d < 14)      return QStringLiteral("%1 days ago").arg(d);
    if (d < 60)      return QStringLiteral("%1 weeks ago").arg(d / 7);
    if (d < 730)     return QStringLiteral("%1 months ago").arg(d / 30);
    return QStringLiteral("%1 years ago").arg(d / 365);
}

// Draws wrapped text into r from the top, at most the height of r, and
// returns the bottom of what was drawn.
static int nhui_draw_wrapped(QPainter &p, const QRect &r, const QString &text, Qt::Alignment align = Qt::AlignLeft) {
    // As many lines as fit; the last ends in an ellipsis if there is more.
    if (r.height() <= 0)
        return r.top();
    return nhui_draw_lines(p, r, text, 99, align);
}

// Covers laid out in a rectangle, painted, and hit-tested for taps.
class NHUICoverGrid {
public:
    void setBooks(const QList<NHUIBook> &b) {
        books = b;
        while (arts.size() > books.size()) arts.removeLast();
        while (arts.size() < books.size()) arts.append(new NHUICoverArt);
        for (int i = 0; i < books.size(); i++) arts[i]->set(books[i]);
    }
    ~NHUICoverGrid() { qDeleteAll(arts); }

    int size() const { return books.size(); }
    const QList<NHUIBook> &bookList() const { return books; }
    const QList<NHUICoverArt*> &artList() const { return arts; }
    // Tap targets from something drawn another way, in book order.
    void setRects(const NHUIHits &h) {
        rects.clear();
        for (int i = 0; i < h.size(); i++) rects.append(h.rect(i).toRect());
    }

    // Every book, as large as fits (a mosaic).
    void layoutAll(const QRect &r, int gap, bool center = true) {
        rects.clear();
        const int n = books.size();
        if (n == 0 || r.width() <= 0 || r.height() <= 0)
            return;
        int bestW = 0, bestC = 1;
        for (int c = 1; c <= n; c++) {
            const int rows = (n + c - 1) / c;
            const int w = qMin((r.width() - gap * (c - 1)) / c, ((r.height() - gap * (rows - 1)) / rows) * 2 / 3);
            if (w > bestW) { bestW = w; bestC = c; }
        }
        place(r, bestC, bestW, gap, n, center);
    }

    // One row of covers that fill the height of r; as many as fit.
    void layoutRow(const QRect &r, int gap) {
        rects.clear();
        const int w = r.height() * 2 / 3;
        if (w <= 0)
            return;
        const int n = qMin(int(books.size()), qMax(0, (r.width() + gap) / (w + gap)));
        place(QRect(r.left(), r.top(), r.width(), r.height()), qMax(1, n), w, gap, n, false);
    }

    void paint(QPainter &p) {
        for (int i = 0; i < rects.size(); i++)
            arts[i]->paint(p, rects[i]);
    }

    QString bookAt(const QPoint &pos) const {
        for (int i = 0; i < rects.size(); i++)
            if (rects[i].contains(pos)) return books[i].id;
        return QString();
    }
    QRect rectAt(const QPoint &pos) const {
        for (int i = 0; i < rects.size(); i++)
            if (rects[i].contains(pos)) return rects[i];
        return QRect();
    }

private:
    void place(const QRect &r, int cols, int w, int gap, int n, bool center = true) {
        const int h = w * 3 / 2;
        const int rows = (n + cols - 1) / qMax(1, cols);
        const int usedW = cols * w + (cols - 1) * gap;
        const int usedH = rows * h + (rows - 1) * gap;
        const int left = center ? r.left() + (r.width() - usedW) / 2 : r.left();
        const int top  = center ? r.top() + (r.height() - usedH) / 2 : r.top();
        for (int i = 0; i < n; i++)
            rects.append(QRect(left + (i % cols) * (w + gap), top + (i / cols) * (h + gap), w, h));
    }

    QList<NHUIBook> books;
    QList<NHUICoverArt*> arts;
    QList<QRect> rects;
};

// A widget whose taps open the book under the finger (from a cover grid).
class NHUIGridWidget : public NHUIWidget {
public:
    using NHUIWidget::NHUIWidget;

protected:
    NHUICoverGrid grid;

    void mousePressEvent(QMouseEvent *ev) override {
        pressed = grid.bookAt(ev->position().toPoint());
        hold.press(this, pressed, grid.rectAt(ev->position().toPoint()));
        ev->accept();
    }
    void mouseReleaseEvent(QMouseEvent *ev) override {
        ev->accept();
        const QString id = grid.bookAt(ev->position().toPoint());
        if (!id.isEmpty() && id == pressed && !hold.release())
            nhui_open_book(id, this);
        hold.release();
        pressed.clear();
    }
    NHUIHold hold;

private:
    QString pressed;
};

static QString nhui_title(const QJsonObject &o, const QString &def) {
    return o.contains(QStringLiteral("title")) ? o.value(QStringLiteral("title")).toString() : def;
}

// --- chapter

// Where you are in the current book: the chapter, how far through it, and a
// map of the book with one segment per chapter. Tapping opens the book.
class NHUIChapterWidget : public NHUIBookWidget {
public:
    NHUIChapterWidget(QWidget *parent, const QJsonObject &) : NHUIBookWidget(parent) {}

    void refresh(NHUIData &data) override {
        c = NHUIChapter();
        has = data.chapter(c);
        tapBook = has ? c.book.id : QString();
        update();
    }

protected:
    void paintEvent(QPaintEvent*) override {
        if (has && variant == QLatin1String("route")) { paintRoute(); return; }
        if (has && variant == QLatin1String("ruler")) { paintRuler(); return; }
        paintDefault();
    }

    // The chapter's name, as large as fits nameR.
    void paintName(QPainter &p, const QRect &nameR, const QColor &fg) {
        if (nameR.height() < 20) return;
        const QString name = c.title.isEmpty() ? c.book.title : c.title;
        const int px = nhui_fit_wrapped(name, nhui_font(true, 0, true), nameR, qMin(nameR.height() * 10 / 14, 44), 18);
        p.setFont(nhui_font(true, px, true));
        p.setPen(fg);
        nhui_draw_wrapped(p, nameR, name);
    }

    // The book as a route: a stop at each chapter, "you are here" where you are.
    void paintRoute() {
        QPainter p(this);
        const QRect in = paintFrame(p, rect(), look, qBound(16, qMin(width(), height()) / 10, 28));
        const QColor fg = look.fg(), bg = look.kind == NHUILook::Inverted ? Qt::black : Qt::white;
        const int kh = nhui_draw_header(p, in, QStringLiteral("Chapter %1 of %2").arg(c.index).arg(c.count),
                                        QStringLiteral("%1%").arg(c.book.percent), fg);
        const QFont cf = nhui_font(false, NHUI_SMALL);
        const int ch = QFontMetrics(cf).height();
        const int rb = qBound(26, in.height() / 5, 44);
        const bool caption = c.secondsLeft > 0 && in.height() - kh > rb + ch + 40;
        const int cy = in.bottom() - (caption ? ch + 8 : 0) - rb / 2;
        if (caption) {
            p.setFont(cf);
            p.setPen(fg);
            p.drawText(QRect(in.left(), in.bottom() - ch, in.width(), ch), Qt::AlignLeft | Qt::AlignVCenter,
                       QFontMetrics(cf).elidedText(QStringLiteral("%1 left in this chapter").arg(nhui_duration(c.secondsLeft)),
                                                   Qt::ElideRight, in.width()));
        }
        paintName(p, QRect(in.left(), in.top() + kh + 8, in.width(), cy - rb / 2 - 8 - (in.top() + kh + 8)), fg);
        const qreal x0 = in.left() + rb / 2.0, x1 = in.right() - rb / 2.0;
        const qreal here = x0 + (x1 - x0) * c.book.percent / 100.0;
        p.save();
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(QPen(fg, 2, Qt::DashLine));
        p.drawLine(QPointF(here, cy), QPointF(x1, cy));
        p.setPen(QPen(fg, qMax(4, rb / 7), Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(x0, cy), QPointF(here, cy));
        const int n = c.starts.size();
        const qreal stop = qBound(3.0, (x1 - x0) / qMax(1, n) / 4, rb / 5.0);
        const int every = qMax(1, int(n * stop * 3 / (x1 - x0)) + 1);
        for (int i = 0; i < n; i += every) {
            const qreal x = x0 + (x1 - x0) * c.starts[i] / 100.0;
            p.setPen(QPen(fg, 2));
            p.setBrush(c.starts[i] <= c.book.percent ? QBrush(fg) : QBrush(bg));
            p.drawEllipse(QPointF(x, cy), stop, stop);
        }
        // The end: a small flag.
        p.setPen(QPen(fg, 2));
        p.drawLine(QPointF(x1, cy), QPointF(x1, cy - rb / 2.0));
        p.setBrush(fg);
        p.drawPolygon(QPolygonF() << QPointF(x1, cy - rb / 2.0) << QPointF(x1 + rb / 3.0, cy - rb / 2.0 + rb / 8.0)
                                  << QPointF(x1, cy - rb / 4.0));
        const qreal hr = rb / 2.6;
        p.setPen(QPen(fg, 3));
        p.setBrush(bg);
        p.drawEllipse(QPointF(here, cy), hr, hr);
        p.setPen(Qt::NoPen);
        p.setBrush(fg);
        p.drawEllipse(QPointF(here, cy), hr / 2.2, hr / 2.2);
        p.restore();
    }

    // The book as a ruler: a long tick at each chapter, a pointer where you are.
    void paintRuler() {
        QPainter p(this);
        const QRect in = paintFrame(p, rect(), look, qBound(16, qMin(width(), height()) / 10, 28));
        const QColor fg = look.fg(), bg = look.kind == NHUILook::Inverted ? Qt::black : Qt::white;
        const int kh = nhui_draw_header(p, in, QStringLiteral("Chapter %1 of %2").arg(c.index).arg(c.count),
                                        QStringLiteral("%1%").arg(c.book.percent), fg);
        const int rh = qBound(34, (in.height() - kh) / 3, 72), pointer = 14;
        const QRectF ruler(in.left() + 1, in.bottom() - rh, in.width() - 2, rh);
        paintName(p, QRect(in.left(), in.top() + kh + 8, in.width(), int(ruler.top()) - pointer - 8 - (in.top() + kh + 8)), fg);
        const qreal L = ruler.left() + 8, W = ruler.width() - 16;
        auto at = [&](qreal pct) { return L + W * pct / 100.0; };
        p.save();
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(QPen(fg, 2));
        p.setBrush(bg);
        p.drawRoundedRect(ruler, 4, 4);
        // This chapter's stretch, shaded.
        const int i = c.index - 1;
        if (i >= 0 && i < c.starts.size()) {
            const qreal a = at(c.starts[i]), b = at(i + 1 < c.starts.size() ? c.starts[i + 1] : 100);
            p.fillRect(QRectF(a, ruler.top() + rh * 0.55, b - a, rh * 0.45 - 2), QColor(200, 200, 200));
        }
        const int minor = W / 100 >= 5 ? 1 : W / 100 >= 2 ? 2 : 5;
        p.setPen(QPen(fg, 1));
        for (int k = 0; k <= 100; k += minor) {
            const qreal len = rh * (k % 10 == 0 ? 0.32 : k % 5 == 0 ? 0.22 : 0.13);
            p.drawLine(QPointF(at(k), ruler.top()), QPointF(at(k), ruler.top() + len));
        }
        p.setFont(nhui_font(false, qBound(12, rh / 4, 16)));
        const qreal gap = c.starts.size() > 1 ? W / c.starts.size() : W;
        for (int k = 0; k < c.starts.size(); k++) {
            const qreal x = at(c.starts[k]);
            p.setPen(QPen(fg, 2.5));
            p.drawLine(QPointF(x, ruler.top()), QPointF(x, ruler.top() + rh * 0.55));
            if (gap >= 22 && rh >= 40) {
                p.setPen(fg);
                p.drawText(QRectF(x + 3, ruler.top() + rh * 0.55, 40, rh * 0.45), Qt::AlignLeft | Qt::AlignVCenter,
                           QString::number(k + 1));
            }
        }
        const qreal x = at(c.book.percent);
        p.setPen(Qt::NoPen);
        p.setBrush(nhui_accent());
        p.drawPolygon(QPolygonF() << QPointF(x - pointer * 0.7, ruler.top() - pointer) << QPointF(x + pointer * 0.7, ruler.top() - pointer)
                                  << QPointF(x, ruler.top() + 2));
        p.setPen(QPen(nhui_accent(), 2));
        p.drawLine(QPointF(x, ruler.top()), QPointF(x, ruler.bottom() - 2));
        p.restore();
    }

    void paintDefault() {
        QPainter p(this);
        const QRect in = paintFrame(p, rect(), look, qBound(16, qMin(width(), height()) / 10, 28));
        const QColor fg = look.fg(), bg = look.kind == NHUILook::Inverted ? Qt::black : Qt::white;
        if (!has) {
            const int kh = nhui_draw_kicker(p, in, QStringLiteral("Chapter"), fg);
            p.setFont(nhui_font(false, NHUI_BODY));
            nhui_draw_wrapped(p, in.adjusted(0, kh + 10, 0, 0), QStringLiteral("Open a book, and the chapter you are in will show here."));
            return;
        }
        const int kh = nhui_draw_header(p, in, QStringLiteral("Chapter %1 of %2").arg(c.index).arg(c.count),
                                        QStringLiteral("%1% of book").arg(c.book.percent), fg);

        // Bottom up: caption, chapter bar, book map.
        const QFont cf = nhui_font(false, NHUI_BODY);
        const int ch = QFontMetrics(cf).height();
        const int barH = 22, mapH = qBound(10, in.height() / 14, 18);
        int y = in.bottom() - ch;
        QString caption = QStringLiteral("%1% of this chapter").arg(c.percent);
        if (c.secondsLeft > 0)
            caption += QStringLiteral(" \u00b7 %1 left").arg(nhui_duration(c.secondsLeft));
        p.setFont(cf);
        p.drawText(QRect(in.left(), y, in.width(), ch), Qt::AlignLeft | Qt::AlignVCenter,
                   QFontMetrics(cf).elidedText(caption, Qt::ElideRight, in.width()));
        y -= 8 + barH;
        nhui_draw_bar(p, QRectF(in.left() + 1, y, in.width() - 2, barH), c.percent, fg, bg);
        y -= 12 + mapH;
        const bool map = y > in.top() + kh + 40;
        if (map)
            paintMap(p, QRect(in.left(), y, in.width(), mapH), fg);

        // The chapter's name (or the book's) fills what is left, the book's
        // title under it.
        const QString name = c.title.isEmpty() ? c.book.title : c.title;
        const QFont bf = nhui_font(false, NHUI_BODY);
        const int bh = c.title.isEmpty() ? 0 : QFontMetrics(bf).height() + 6;
        const int nameBottom = (map ? y : y + 12 + mapH) - 12;
        const QRect nameR(in.left(), in.top() + kh + 10, in.width(), nameBottom - bh - (in.top() + kh + 10));
        if (bh && nameR.height() > 20) {
            p.setFont(bf);
            p.setPen(fg);
            p.drawText(QRect(in.left(), nameBottom - bh + 6, in.width(), bh - 6), Qt::AlignLeft | Qt::AlignVCenter,
                       QFontMetrics(bf).elidedText(QStringLiteral("in %1").arg(c.book.title), Qt::ElideRight, in.width()));
        }
        if (nameR.height() > 20) {
            // On one line when it fits at a good size, wrapped otherwise.
            const int cap = qMin(nameR.height() * 10 / 14, 48);
            const int one = nhui_fit(name, nhui_font(true, 0, true), nameR.width(), cap, 18);
            const bool fitsOne = QFontMetrics(nhui_font(true, one, true)).horizontalAdvance(name) <= nameR.width();
            const int px = fitsOne && one >= qMin(cap, 30) ? one
                         : nhui_fit_wrapped(name, nhui_font(true, 0, true), nameR, cap, 18);
            p.setFont(nhui_font(true, px, true));
            p.setPen(fg);
            nhui_draw_wrapped(p, nameR, name);
        }
    }

private:
    // One segment per chapter: filled when read, half filled for this one.
    void paintMap(QPainter &p, const QRect &r, const QColor &fg) {
        const int n = c.starts.size();
        const int gap = 3;
        const qreal w = (r.width() - gap * (n - 1)) / qreal(qMax(1, n));
        p.save();
        p.setRenderHint(QPainter::Antialiasing);
        if (w < 5) { // too many chapters for segments: a plain bar with this one marked
            nhui_draw_bar(p, QRectF(r).adjusted(1, 0, -1, 0), c.book.percent, fg,
                          look.kind == NHUILook::Inverted ? Qt::black : Qt::white);
            p.restore();
            return;
        }
        for (int i = 0; i < n; i++) {
            const QRectF s(r.left() + i * (w + gap), r.top(), w, r.height());
            p.setPen(QPen(fg, i + 1 == c.index ? 2.5 : 1.5));
            if (i + 1 < c.index)       p.setBrush(fg);
            else if (i + 1 == c.index) p.setBrush(QBrush(fg, Qt::BDiagPattern));
            else                       p.setBrush(Qt::NoBrush);
            p.drawRoundedRect(s.adjusted(0.75, 0.75, -0.75, -0.75), 3, 3);
        }
        p.restore();
    }

    bool has = false;
    NHUIChapter c;
};

// --- pace

// When you will finish the current book at your recent reading pace (the
// average of the last "days" days the mod has seen). Tapping opens the book.
class NHUIPace : public NHUIBookWidget {
public:
    NHUIPace(QWidget *parent, const QJsonObject &o) : NHUIBookWidget(parent) {
        window = qBound(3, o.value(QStringLiteral("days")).toInt(14), 90);
        coverMode = nhui_cover_mode(o);
    }

    void refresh(NHUIData &data) override {
        r = data.reading();
        art.set(r.hasCurrent ? r.current : NHUIBook());
        tapBook = r.hasCurrent ? r.current.id : QString();
        const QMap<QDate, int> &days = data.history();
        const QDate today = QDate::currentDate();
        QDate start = today.addDays(1 - window);
        if (!days.isEmpty() && days.firstKey() > start)
            start = days.firstKey(); // do not count days before the mod was installed
        qint64 sum = 0;
        for (auto it = days.lowerBound(start); it != days.end() && it.key() <= today; ++it)
            sum += it.value();
        perDay = int(sum / qMax<qint64>(1, start.daysTo(today) + 1));
        left = r.secondsLeft;
        if (left <= 0 && r.current.percent > 0 && r.currentSpent > 0)
            left = qint64(r.currentSpent) * (100 - r.current.percent) / r.current.percent;
        update();
    }

protected:
    void paintEvent(QPaintEvent*) override {
        const bool ok = r.hasCurrent && left > 0 && perDay >= 60;
        if (ok && variant == QLatin1String("countdown")) { paintCountdown(); return; }
        if (ok && variant == QLatin1String("circled") && paintCircled()) return;
        paintDefault();
    }

    int daysNeeded() const { return int((left + perDay - 1) / perDay); }

    // The days left, as large as fits.
    void paintCountdown() {
        QPainter p(this);
        const QRect in = paintFrame(p, rect(), look, qBound(16, qMin(width(), height()) / 10, 28));
        const QColor fg = look.fg();
        const int need = qMax(1, daysNeeded());
        const QFont sf = nhui_font(false, NHUI_BODY), uf = nhui_font(false, NHUI_HEAD, true);
        const int sh = QFontMetrics(sf).height();
        const bool two = in.height() > 160;
        const QRect num(in.left(), in.top(), in.width(), in.height() - sh * (two ? 2 : 1) - 8);
        const QString n = QString::number(need), unit = need == 1 ? QStringLiteral("day") : QStringLiteral("days");
        const int uw = QFontMetrics(uf).horizontalAdvance(unit) + 12;
        const QFont nf = nhui_font(false, nhui_fit(n, nhui_font(false, 0, true), num.width() - uw,
                                                   qBound(24, num.height() * 10 / 12, 240), 20), true);
        const QFontMetrics nm(nf);
        const int base = num.top() + (num.height() + nm.capHeight()) / 2;
        p.setPen(fg);
        p.setFont(nf);
        p.drawText(QPoint(num.left(), base), n);
        p.setFont(uf);
        p.drawText(QPoint(num.left() + nm.horizontalAdvance(n) + 12, base), unit);
        p.setFont(sf);
        const QFontMetrics fm(sf);
        const int y = in.bottom() - sh * (two ? 2 : 1) + 1;
        p.drawText(QRect(in.left(), y, in.width(), sh), Qt::AlignLeft | Qt::AlignVCenter,
                   fm.elidedText(QStringLiteral("to finish %1").arg(r.current.title), Qt::ElideRight, in.width()));
        if (two)
            p.drawText(QRect(in.left(), y + sh, in.width(), sh), Qt::AlignLeft | Qt::AlignVCenter,
                       fm.elidedText(QStringLiteral("at %1 a day").arg(nhui_duration(perDay)), Qt::ElideRight, in.width()));
    }

    // The month you will finish in, the day circled. False when it is too
    // small or too far off to show (nothing is drawn then).
    bool paintCircled() {
        const int need = daysNeeded();
        const QDate today = QDate::currentDate(), finish = today.addDays(need);
        if (need > 300) return false;
        const int pad = qBound(14, qMin(width(), height()) / 14, 26);
        const QDate first(finish.year(), finish.month(), 1);
        const int lead = first.dayOfWeek() - 1, weeks = (lead + finish.daysInMonth() + 6) / 7;
        const int kh = QFontMetrics(nhui_font(false, NHUI_HEAD)).height();
        const QRect guess = rect().adjusted(pad, pad, -pad, -pad);
        if (guess.width() / 7 < 24 || (guess.height() - kh - 8) / (weeks + 1) < 18) return false;
        QPainter p(this);
        const QRect in = paintFrame(p, rect(), look, pad);
        const QColor fg = look.fg();
        const QLocale loc = QLocale::system();
        nhui_draw_header(p, in, QStringLiteral("Done %1").arg(loc.toString(finish, QStringLiteral("ddd d MMM"))),
                         in.width() > 380 ? loc.toString(finish, QStringLiteral("MMMM")) : QString(), fg);
        const QRect area = in.adjusted(0, kh + 8, 0, 0);
        const int cw = area.width() / 7, rh = area.height() / (weeks + 1);
        const QFont lf = nhui_font(false, NHUI_SMALL), df = nhui_font(false, qMin(NHUI_BODY, qMax(13, qMin(cw, rh) * 4 / 10)));
        p.setPen(fg);
        p.setFont(lf);
        for (int i = 0; i < 7; i++)
            p.drawText(QRect(area.left() + i * cw, area.top(), cw, rh), Qt::AlignCenter, loc.dayName(i + 1, QLocale::NarrowFormat));
        p.save();
        p.setRenderHint(QPainter::Antialiasing);
        for (int d = 1; d <= finish.daysInMonth(); d++) {
            const QDate date(finish.year(), finish.month(), d);
            const int i = lead + d - 1;
            const QRect cell(area.left() + (i % 7) * cw, area.top() + (1 + i / 7) * rh, cw, rh);
            p.setFont(df);
            p.setPen(date < today ? QColor(150, 150, 150) : fg);
            p.drawText(cell, Qt::AlignCenter, QString::number(d));
            if (date >= today && date < finish) { // days still to read: a dot under
                p.setPen(Qt::NoPen);
                p.setBrush(fg);
                p.drawEllipse(QPointF(cell.center().x() + 0.5, cell.bottom() - qMax(3, rh / 7)), 2, 2);
            }
            if (date == finish) { // circled, as if with a pen
                p.save();
                p.translate(QRectF(cell).center());
                p.rotate(-8);
                const qreal rr = qMin(cw, rh) * 0.56, rw = rr * 1.18;
                p.setPen(QPen(nhui_accent(), qMax(2.5, rh / 9.0), Qt::SolidLine, Qt::RoundCap));
                p.setBrush(Qt::NoBrush);
                p.drawArc(QRectF(-rw, -rr, 2 * rw, 2 * rr), 100 * 16, 330 * 16);
                p.restore();
            }
        }
        p.restore();
        return true;
    }

    void paintDefault() {
        QPainter p(this);
        const int pad = qBound(16, qMin(width(), height()) / 10, 28);
        QRect in = paintFrame(p, rect(), look, pad);
        if (r.hasCurrent && perDay >= 60 && left > 0)
            in = nhui_place_cover(p, art, in, coverMode, pad, 220);
        const QColor fg = look.fg();
        const int kh = nhui_draw_kicker(p, in, QStringLiteral("At your pace"), fg);
        const QRect body = in.adjusted(0, kh + 8, 0, 0);
        p.setPen(fg);
        if (!r.hasCurrent || left <= 0 || perDay < 60) {
            p.setFont(nhui_font(false, NHUI_BODY));
            nhui_draw_wrapped(p, body, !r.hasCurrent ? QStringLiteral("Start a book to see when you will finish it.")
                                                     : QStringLiteral("Read for a few days, and the day you will finish %1 will show here.").arg(r.current.title));
            return;
        }
        const int need = int((left + perDay - 1) / perDay);
        const QDate finish = QDate::currentDate().addDays(need);
        const QString when = need <= 1 ? QStringLiteral("Tomorrow")
                           : need < 7  ? QLocale::system().toString(finish, QStringLiteral("dddd"))
                           : need < 300 ? QLocale::system().toString(finish, QStringLiteral("ddd d MMM"))
                                        : QLocale::system().toString(finish, QStringLiteral("MMM yyyy"));
        const QFont sf = nhui_font(false, NHUI_BODY);
        const int sh = QFontMetrics(sf).height();
        const QRect big(body.left(), body.top(), body.width(), qMax(0, body.height() - 2 * sh - 8));
        p.setFont(nhui_font(true, nhui_fit(when, nhui_font(true, 0, true), big.width(), qMin(big.height() * 10 / 12, 72), 18), true));
        p.drawText(big, Qt::AlignLeft | Qt::AlignVCenter, when);
        p.setFont(sf);
        const QFontMetrics fm(sf);
        p.drawText(QRect(body.left(), body.bottom() - 2 * sh, body.width(), sh), Qt::AlignLeft | Qt::AlignVCenter,
                   fm.elidedText(QStringLiteral("to finish %1").arg(r.current.title), Qt::ElideRight, body.width()));
        p.drawText(QRect(body.left(), body.bottom() - sh, body.width(), sh), Qt::AlignLeft | Qt::AlignVCenter,
                   fm.elidedText(QStringLiteral("%1 a day \u00b7 %2 left").arg(nhui_duration(perDay), nhui_duration(left)),
                                 Qt::ElideRight, body.width()));
    }

private:
    int window, coverMode, perDay = 0;
    qint64 left = 0;
    NHUIReading r;
    NHUICoverArt art;
};

// --- year in books

// Covers of every book finished this year (or from another shelf source),
// packed as large as they fit. Tapping a cover opens it.
class NHUIMosaic : public NHUIGridWidget {
public:
    NHUIMosaic(QWidget *parent, const QJsonObject &o) : NHUIGridWidget(parent) {
        source = o.value(QStringLiteral("source")).toString(QStringLiteral("year"));
        arg    = o.value(QStringLiteral("collection")).toString(o.value(QStringLiteral("author")).toString());
        limit  = qBound(1, o.value(QStringLiteral("limit")).toInt(60), 200);
        heading = nhui_title(o, source == QLatin1String("year")
                                    ? QStringLiteral("%1 in books").arg(QDate::currentDate().year())
                                    : QString());
    }

    void refresh(NHUIData &data) override {
        grid.setBooks(data.books(source, arg, limit));
        update();
    }

protected:
    void paintEvent(QPaintEvent*) override {
        if (variant == QLatin1String("bookcase") && grid.size() > 0) { paintBookcase(); return; }
        paintDefault();
    }

    // The books as spines on shelves.
    void paintBookcase() {
        QPainter p(this);
        const QRect in = paintFrame(p, rect(), look, look.framed() ? 20 : 0);
        const QColor fg = look.fg();
        int top = in.top();
        if (!heading.isEmpty())
            top += nhui_draw_header(p, in, heading, grid.size() == 1 ? QStringLiteral("1 book")
                                                    : QStringLiteral("%1 books").arg(grid.size()), fg) + 12;
        NHUIHits hits;
        nhui_paint_bookcase(p, QRect(in.left(), top, in.width(), in.bottom() - top), grid.bookList(), grid.artList(), fg, &hits);
        grid.setRects(hits);
    }

    void paintDefault() {
        QPainter p(this);
        const QRect in = paintFrame(p, rect(), look, look.framed() ? 20 : 0);
        const QColor fg = look.fg();
        int top = in.top();
        if (!heading.isEmpty()) {
            top += nhui_draw_header(p, in, heading, grid.size() == 0 ? QString()
                                    : grid.size() == 1 ? QStringLiteral("1 book") : QStringLiteral("%1 books").arg(grid.size()), fg) + 12;
        }
        const QRect area(in.left(), top, in.width(), in.bottom() - top);
        if (grid.size() == 0) {
            p.setPen(fg);
            p.setFont(nhui_font(false, NHUI_BODY));
            nhui_draw_wrapped(p, area, source == QLatin1String("year")
                                           ? QStringLiteral("Books you finish this year will gather here.")
                                           : QStringLiteral("No books here yet."));
            return;
        }
        grid.layoutAll(area, qBound(6, area.width() / 60, 16));
        grid.paint(p);
    }

private:
    QString source, arg, heading;
    int limit;
};

// --- rediscover

// One book from your library to try: unread, put down a while ago
// ("forgotten"), or any unfinished one, a new pick each day. Tapping opens it.
class NHUIRediscover : public NHUIBookWidget {
public:
    NHUIRediscover(QWidget *parent, const QJsonObject &o) : NHUIBookWidget(parent) {
        source = o.value(QStringLiteral("source")).toString(QStringLiteral("unread"));
        pick   = o.value(QStringLiteral("pick")).toString(QStringLiteral("daily"));
        heading = nhui_title(o, source == QLatin1String("forgotten") ? QStringLiteral("Pick it back up")
                              : source == QLatin1String("unread")    ? QString()
                                                                     : QStringLiteral("Why not this one?"));
        coverMode = nhui_cover_mode(o);
    }

    void refresh(NHUIData &data) override {
        b = NHUIPick();
        has = data.pickBook(source, pick, b);
        art.set(has ? b.book : NHUIBook());
        tapBook = has ? b.book.id : QString();
        update();
    }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        const int pad = qBound(16, width() / 16, 30);
        QRect in = paintFrame(p, rect(), look, pad);
        const QColor fg = look.fg();
        if (has)
            in = nhui_side_cover(p, art, in, coverMode, pad);
        int y = in.top() + (heading.isEmpty() ? 0 : nhui_draw_kicker(p, in, heading, fg) + 10);
        p.setPen(fg);
        if (!has) {
            p.setFont(nhui_font(false, NHUI_BODY));
            nhui_draw_wrapped(p, QRect(in.left(), y, in.width(), in.bottom() - y),
                              source == QLatin1String("forgotten") ? QStringLiteral("Nothing set aside: every book you started was opened this month.")
                              : source == QLatin1String("unread")    ? QStringLiteral("Every book here has been opened. Time for some new ones!")
                                                                     : QStringLiteral("You have finished everything here. Time for new books!"));
            return;
        }
        QString why;
        if (b.book.status == 1)
            why = QStringLiteral("%1% read").arg(b.book.percent)
                + (b.when.isValid() ? QStringLiteral(" \u00b7 last opened %1").arg(nhui_ago(b.when)) : QString());
        else
            why = b.when.isValid() ? QStringLiteral("Added %1").arg(nhui_ago(b.when)) : QStringLiteral("Not started yet");
        const QFont sf = nhui_font(false, NHUI_BODY);
        const int sh = QFontMetrics(sf).height();
        const int titlePx = NHUI_TITLE;
        p.setFont(nhui_font(true, titlePx, true));
        y = nhui_draw_wrapped(p, QRect(in.left(), y, in.width(), qMax(0, in.bottom() - y - 2 * sh - 12)), b.book.title) + 8;
        p.setFont(nhui_font(false, NHUI_BODY));
        y = nhui_draw_wrapped(p, QRect(in.left(), y, in.width(), qMax(0, in.bottom() - y - sh - 4)), b.book.author);
        p.setFont(sf);
        p.drawText(QRect(in.left(), in.bottom() - sh, in.width(), sh), Qt::AlignLeft | Qt::AlignVCenter,
                   QFontMetrics(sf).elidedText(why, Qt::ElideRight, in.width()));
    }

private:
    QString source, pick, heading;
    int coverMode;
    bool has = false;
    NHUIPick b;
    NHUICoverArt art;
};

// --- collections

// Your collections with their book counts and a fan of covers. Nickel offers
// no safe way to open one collection, so a tap goes to My Books.
class NHUICollections : public NHUIWidget {
public:
    NHUICollections(QWidget *parent, const QJsonObject &o) : NHUIWidget(parent) {
        limit   = qBound(1, o.value(QStringLiteral("limit")).toInt(6), 24);
        heading = nhui_title(o, QString());
    }

    void refresh(NHUIData &data) override {
        list = data.collections(limit, 3);
        qDeleteAll(arts);
        arts.clear();
        for (const NHUICollection &c : list)
            for (const NHUIBook &b : c.books) {
                NHUICoverArt *a = new NHUICoverArt;
                a->set(b);
                arts.insert(c.name + QLatin1Char('\n') + b.id, a);
            }
        update();
    }
    ~NHUICollections() override { qDeleteAll(arts); }

protected:
    void paintEvent(QPaintEvent*) override {
        if (variant == QLatin1String("folders") && !list.isEmpty()) { paintFolders(); return; }
        paintDefault();
    }

    // Each collection as a tabbed folder, its covers peeking out.
    void paintFolders() {
        QPainter p(this);
        const QRect in = paintFrame(p, rect(), look, qBound(16, qMin(width(), height()) / 12, 26));
        const QColor fg = look.fg();
        const bool dark = look.kind == NHUILook::Inverted;
        int top = in.top();
        if (!heading.isEmpty())
            top += nhui_draw_kicker(p, in, heading, fg) + 10;
        const QRect area(in.left(), top, in.width(), in.bottom() - top);
        const int gap = 16, n = list.size();
        int cols = qBound(1, (area.width() + gap) / (180 + gap), n);
        const int rows = qBound(1, (area.height() + gap) / (120 + gap), (n + cols - 1) / cols);
        cols = qMin(cols, (n + rows - 1) / rows);
        const int fw = (area.width() - gap * (cols - 1)) / cols;
        const int fh = qMin((area.height() - gap * (rows - 1)) / rows, fw * 6 / 5);
        const int y0 = area.top() + (area.height() - (rows * fh + (rows - 1) * gap)) / 2;
        const QColor back = dark ? QColor(0x30, 0x30, 0x30) : QColor(0xe4, 0xdf, 0xd2);
        const QColor front = dark ? QColor(0x45, 0x45, 0x45) : QColor(0xf4, 0xf0, 0xe6);
        for (int i = 0; i < qMin(n, rows * cols); i++) {
            const NHUICollection &c = list[i];
            const QRect f(area.left() + (i % cols) * (fw + gap), y0 + (i / cols) * (fh + gap), fw, fh);
            const int tabH = qBound(12, fh / 9, 22), tabW = fw * 2 / 5;
            QPainterPath shape;
            shape.addRoundedRect(QRectF(f.left() + 1, f.top() + tabH, f.width() - 2, f.height() - tabH - 1), 8, 8);
            QPainterPath tab;
            tab.addRoundedRect(QRectF(f.left() + 1, f.top() + 1, tabW, tabH * 2), 6, 6);
            shape = shape.united(tab);
            p.save();
            p.setRenderHint(QPainter::Antialiasing);
            p.setPen(QPen(fg, 2));
            p.setBrush(back);
            p.drawPath(shape);
            p.restore();
            const int frontTop = f.top() + tabH + (f.height() - tabH) * 45 / 100;
            const int ch = qMax(24, (frontTop - f.top() - tabH - 6) + (f.bottom() - frontTop) / 2), cw = ch * 2 / 3;
            const int k = qMin(3, int(c.books.size()));
            const int spread = k > 1 ? qMin(cw * 4 / 5, (f.width() - 24 - cw) / (k - 1)) : 0;
            for (int b = 0; b < k; b++)
                if (NHUICoverArt *a = arts.value(c.name + QLatin1Char('\n') + c.books[b].id))
                    a->paint(p, QRect(f.left() + 12 + b * spread, f.top() + tabH + 8 + (b % 2) * 5, cw, ch));
            const QRectF fr(f.left() + 1, frontTop, f.width() - 2, f.bottom() - frontTop);
            p.save();
            p.setRenderHint(QPainter::Antialiasing);
            p.setPen(QPen(fg, 2));
            p.setBrush(front);
            p.drawRoundedRect(fr, 8, 8);
            p.restore();
            const QRect tr = fr.toRect().adjusted(12, 6, -12, -6);
            const QFont nf = nhui_font(true, qBound(16, tr.height() / 3, NHUI_TITLE), true), cf = nhui_font(false, NHUI_SMALL);
            const int nh = QFontMetrics(nf).height();
            const int chh = tr.height() >= nh + QFontMetrics(cf).height() ? QFontMetrics(cf).height() : 0;
            const int ty = tr.top() + (tr.height() - nh - chh) / 2;
            p.setPen(fg);
            p.setFont(nf);
            p.drawText(QRect(tr.left(), ty, tr.width(), nh), Qt::AlignLeft | Qt::AlignVCenter,
                       QFontMetrics(nf).elidedText(c.name, Qt::ElideRight, tr.width()));
            if (chh) {
                p.setFont(cf);
                p.drawText(QRect(tr.left(), ty + nh, tr.width(), chh), Qt::AlignLeft | Qt::AlignVCenter,
                           c.count == 1 ? QStringLiteral("1 book") : QStringLiteral("%1 books").arg(c.count));
            }
        }
    }

    void paintDefault() {
        QPainter p(this);
        const QRect in = paintFrame(p, rect(), look, qBound(16, qMin(width(), height()) / 12, 26));
        const QColor fg = look.fg();
        int top = in.top();
        if (!heading.isEmpty())
            top += nhui_draw_kicker(p, in, heading, fg) + 10;
        p.setPen(fg);
        if (list.isEmpty()) {
            p.setFont(nhui_font(false, NHUI_BODY));
            nhui_draw_wrapped(p, QRect(in.left(), top, in.width(), in.bottom() - top),
                              QStringLiteral("Make collections in My Books, and they will show here."));
            return;
        }
        // Rows of about 110px; two columns when wide.
        const int cols = in.width() >= 700 ? 2 : 1, colGap = 28;
        const int colW = (in.width() - colGap * (cols - 1)) / cols;
        const int rows = qMax(1, (in.bottom() - top) / 104);
        const int rowH = (in.bottom() - top) / rows;
        const int n = qMin(int(list.size()), rows * cols);
        for (int i = 0; i < n; i++) {
            const NHUICollection &c = list[i];
            const QRect row(in.left() + (i / rows) * (colW + colGap), top + (i % rows) * rowH, colW, rowH);
            if (i % rows > 0) {
                p.setPen(QPen(fg, 1));
                p.drawLine(row.left(), row.top(), row.right(), row.top());
            }
            // Up to three covers, fanned.
            const int ch = rowH - 16, cw = ch * 2 / 3;
            const int fan = cw / 3;
            int artW = c.books.isEmpty() ? 0 : cw + fan * (c.books.size() - 1);
            if (colW - artW - 18 < 130)
                artW = 0; // too narrow for covers and a readable name: just the name
            for (int k = artW ? c.books.size() - 1 : -1; k >= 0; k--)
                if (NHUICoverArt *a = arts.value(c.name + QLatin1Char('\n') + c.books[k].id))
                    a->paint(p, QRect(row.left() + k * fan, row.top() + 8, cw, ch));
            const QRect text = row.adjusted(artW + (artW ? 18 : 0), 8, 0, -8);
            const QFont nf = nhui_font(true, qMin(NHUI_TITLE, qMax(18, rowH / 3)), true);
            const QFont cf = nhui_font(false, NHUI_SMALL);
            const int nh = QFontMetrics(nf).height(), chh = QFontMetrics(cf).height();
            const int y = text.top() + (text.height() - nh - chh - 2) / 2;
            p.setPen(fg);
            p.setFont(nf);
            p.drawText(QRect(text.left(), y, text.width(), nh), Qt::AlignLeft | Qt::AlignVCenter,
                       QFontMetrics(nf).elidedText(c.name, Qt::ElideRight, text.width()));
            p.setFont(cf);
            p.drawText(QRect(text.left(), y + nh + 2, text.width(), chh), Qt::AlignLeft | Qt::AlignVCenter,
                       c.count == 1 ? QStringLiteral("1 book") : QStringLiteral("%1 books").arg(c.count));
        }
    }

    void mousePressEvent(QMouseEvent *ev) override { tap.press(rect(), ev->position().toPoint()); ev->accept(); }
    void mouseReleaseEvent(QMouseEvent *ev) override {
        ev->accept();
        if (tap.release(ev->position().toPoint()))
            nhui_run_action(QStringLiteral("books"), this);
    }

private:
    int limit;
    QString heading;
    QList<NHUICollection> list;
    QHash<QString, NHUICoverArt*> arts;
    NHUITapTracker tap;
};

// --- word of the day

// A word you looked up in the dictionary, one each day, with the book you
// met it in. Tapping opens that book.
class NHUIWordWidget : public NHUIBookWidget {
public:
    NHUIWordWidget(QWidget *parent, const QJsonObject &o) : NHUIBookWidget(parent) {
        pick    = o.value(QStringLiteral("pick")).toString(QStringLiteral("daily"));
        heading = nhui_title(o, QString());
    }

    void refresh(NHUIData &data) override {
        w = NHUIWord();
        has = data.word(pick, w);
        flipped = false;
        tapBook = has ? w.book.id : QString();
        update();
    }

protected:
    void paintEvent(QPaintEvent*) override {
        if (has && variant == QLatin1String("entry")) { paintEntry(); return; }
        if (has && variant == QLatin1String("flash")) { paintFlash(); return; }
        paintDefault();
    }

    // Set like a dictionary entry: the word in bold, a dot leader, the book.
    void paintEntry() {
        QPainter p(this);
        const QRect in = paintFrame(p, rect(), look, qBound(16, qMin(width(), height()) / 10, 30));
        const QColor fg = look.fg();
        const QFont sf = nhui_font(false, NHUI_SMALL);
        QFont bk = nhui_font(true, NHUI_BODY);
        bk.setItalic(true);
        const int sh = QFontMetrics(sf).height();
        const QString book = w.book.id.isEmpty() ? QString() : w.book.title;
        const QString when = w.when.isValid() ? QStringLiteral("looked up %1").arg(nhui_ago(w.when)) : QString();
        const int bw = book.isEmpty() ? 0 : qMin(QFontMetrics(bk).horizontalAdvance(book), in.width() / 2);
        const int wpx = nhui_fit(w.text, nhui_font(true, 0, true), in.width(), qMin(in.height() * 10 / 24, 56), 18);
        const QFont wf = nhui_font(true, wpx, true);
        const QFontMetrics wm(wf);
        const bool oneLine = bw && wm.horizontalAdvance(w.text) + 40 + bw <= in.width();
        const int bkh = QFontMetrics(bk).height();
        const int blockH = wm.height() + (!oneLine && !book.isEmpty() ? bkh : 0) + (when.isEmpty() ? 0 : sh + 4);
        const int top = in.top() + qMax(0, (in.height() - blockH) / 2);
        const int base = top + wm.ascent();
        p.setPen(fg);
        p.setFont(wf);
        p.drawText(QPoint(in.left(), base), w.text);
        int y = top + wm.height();
        if (oneLine) {
            p.setFont(bk);
            p.drawText(QPoint(in.right() - bw, base), QFontMetrics(bk).elidedText(book, Qt::ElideRight, bw));
            p.save();
            p.setRenderHint(QPainter::Antialiasing);
            p.setPen(Qt::NoPen);
            p.setBrush(fg);
            for (qreal x = in.left() + wm.horizontalAdvance(w.text) + 14; x < in.right() - bw - 10; x += 9)
                p.drawEllipse(QPointF(x, base - 2), 1.6, 1.6);
            p.restore();
        } else if (!book.isEmpty()) {
            p.setFont(bk);
            p.drawText(QRect(in.left(), y, in.width(), bkh), Qt::AlignLeft | Qt::AlignVCenter,
                       QFontMetrics(bk).elidedText(book, Qt::ElideRight, in.width()));
            y += bkh;
        }
        if (!when.isEmpty()) {
            p.setFont(sf);
            p.drawText(QRect(in.left(), y + 4, in.width(), sh), Qt::AlignLeft | Qt::AlignVCenter,
                       QFontMetrics(sf).elidedText(when, Qt::ElideRight, in.width()));
        }
    }

    // A flash card: the word alone. A tap turns it over; another opens the book.
    void paintFlash() {
        QPainter p(this);
        const QRect in = paintFrame(p, rect(), look, qBound(16, qMin(width(), height()) / 10, 30));
        const QColor fg = look.fg();
        const QFont hf = nhui_font(false, NHUI_SMALL);
        const int hh = in.height() > 150 ? QFontMetrics(hf).height() : 0;
        const QRect body = in.adjusted(0, 0, 0, -hh);
        p.setPen(fg);
        if (!flipped) {
            p.setFont(nhui_font(true, nhui_fit(w.text, nhui_font(true, 0, true), body.width(), qMin(body.height() * 10 / 14, 110), 18), true));
            p.drawText(body, Qt::AlignCenter, w.text);
        } else {
            const QString book = w.book.id.isEmpty() ? QStringLiteral("a book no longer here") : w.book.title;
            const QFont sf = nhui_font(false, NHUI_BODY);
            const int sh = QFontMetrics(sf).height();
            const QRect tr = body.adjusted(0, sh, 0, w.when.isValid() ? -sh : 0);
            const int px = nhui_fit_wrapped(book, nhui_font(true, 0, true), tr, qMin(tr.height() / 2, 40), 16);
            p.setFont(sf);
            p.drawText(QRect(body.left(), body.top(), body.width(), sh), Qt::AlignCenter, QStringLiteral("from"));
            p.setFont(nhui_font(true, px, true));
            p.drawText(tr, Qt::AlignCenter | Qt::TextWordWrap, book);
            if (w.when.isValid()) {
                p.setFont(sf);
                p.drawText(QRect(body.left(), body.bottom() - sh, body.width(), sh), Qt::AlignCenter,
                           QStringLiteral("looked up %1").arg(nhui_ago(w.when)));
            }
        }
        if (hh) {
            p.setPen(QColor(130, 130, 130));
            p.setFont(hf);
            p.drawText(QRect(in.left(), in.bottom() - hh, in.width(), hh), Qt::AlignCenter,
                       !flipped ? QStringLiteral("Tap to turn over") : w.book.id.isEmpty() ? QString() : QStringLiteral("Tap to open"));
        }
    }

    void mouseReleaseEvent(QMouseEvent *ev) override {
        if (has && variant == QLatin1String("flash") && !flipped && rect().contains(ev->position().toPoint())) {
            ev->accept();
            flipped = true;
            update();
            QTimer::singleShot(30000, this, [this] { flipped = false; update(); });
            return;
        }
        NHUIBookWidget::mouseReleaseEvent(ev);
    }

    void paintDefault() {
        QPainter p(this);
        const QRect in = paintFrame(p, rect(), look, qBound(16, qMin(width(), height()) / 10, 30));
        const QColor fg = look.fg();
        const int top = in.top() + (heading.isEmpty() ? 0 : nhui_draw_kicker(p, in, heading, fg) + 10);
        p.setPen(fg);
        if (!has) {
            p.setFont(nhui_font(false, NHUI_BODY));
            nhui_draw_wrapped(p, QRect(in.left(), top, in.width(), in.bottom() - top),
                              QStringLiteral("Look up words in the dictionary while you read, and one will show here each day."));
            return;
        }
        QString where = w.book.id.isEmpty() ? QString() : QStringLiteral("from %1").arg(w.book.title);
        if (w.when.isValid())
            where += (where.isEmpty() ? QStringLiteral("looked up ") : QStringLiteral(", ")) + nhui_ago(w.when);
        const QFont sf = nhui_font(false, NHUI_BODY);
        const int sh = where.isEmpty() ? 0 : QFontMetrics(sf).height();
        const QRect big(in.left(), top, in.width(), in.bottom() - top - sh - (sh ? 8 : 0));
        p.setFont(nhui_font(true, nhui_fit(w.text, nhui_font(true, 0, true), big.width(), qMin(big.height() * 10 / 12, 96), 18), true));
        p.drawText(big, Qt::AlignLeft | Qt::AlignVCenter, w.text);
        if (sh) {
            p.setFont(sf);
            p.drawText(QRect(in.left(), in.bottom() - sh, in.width(), sh), Qt::AlignLeft | Qt::AlignVCenter,
                       QFontMetrics(sf).elidedText(where, Qt::ElideRight, in.width()));
        }
    }

private:
    QString pick, heading;
    bool has = false, flipped = false;
    NHUIWord w;
};

// --- author spotlight

// An author ("author": a name, "current" for the current book's author, or
// "top" for the one with the most books), with their books' covers.
class NHUIAuthorWidget : public NHUIGridWidget {
public:
    NHUIAuthorWidget(QWidget *parent, const QJsonObject &o) : NHUIGridWidget(parent) {
        which   = o.value(QStringLiteral("author")).toString(QStringLiteral("current"));
        heading = nhui_title(o, QString());
    }

    void refresh(NHUIData &data) override {
        a = NHUIAuthor();
        has = data.author(which, a);
        grid.setBooks(has ? data.books(QStringLiteral("author"), a.name, 12) : QList<NHUIBook>());
        update();
    }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        const QRect in = paintFrame(p, rect(), look, qBound(16, qMin(width(), height()) / 12, 28));
        const QColor fg = look.fg();
        int y = in.top() + (heading.isEmpty() ? 0 : nhui_draw_kicker(p, in, heading, fg) + 8);
        p.setPen(fg);
        if (!has) {
            p.setFont(nhui_font(false, NHUI_BODY));
            nhui_draw_wrapped(p, QRect(in.left(), y, in.width(), in.bottom() - y), QStringLiteral("No author to show yet."));
            return;
        }
        const QFont nf = nhui_font(true, nhui_fit(a.name, nhui_font(true, 0, true), in.width(), qBound(24, in.width() / 12, 48), 18), true);
        p.setFont(nf);
        const int nh = QFontMetrics(nf).height();
        p.drawText(QRect(in.left(), y, in.width(), nh), Qt::AlignLeft | Qt::AlignVCenter, a.name);
        y += nh + 2;
        QStringList parts { a.total == 1 ? QStringLiteral("1 book") : QStringLiteral("%1 books").arg(a.total) };
        if (a.finished) parts << QStringLiteral("%1 finished").arg(a.finished);
        if (a.reading)  parts << QStringLiteral("%1 in progress").arg(a.reading);
        const QFont sf = nhui_font(false, NHUI_BODY);
        p.setFont(sf);
        const int sh = QFontMetrics(sf).height();
        p.drawText(QRect(in.left(), y, in.width(), sh), Qt::AlignLeft | Qt::AlignVCenter,
                   QFontMetrics(sf).elidedText(parts.join(QStringLiteral(" \u00b7 ")), Qt::ElideRight, in.width()));
        y += sh + 14;
        // Covers under the name when there is height for them, else beside it.
        const int textW = qMax(QFontMetrics(nf).horizontalAdvance(a.name),
                               QFontMetrics(sf).horizontalAdvance(parts.join(QStringLiteral(" \u00b7 ")))) + 32;
        if (in.bottom() - y >= 100) {
            grid.layoutAll(QRect(in.left(), y, in.width(), in.bottom() - y), 16, false);
            grid.paint(p);
        } else if (in.width() - textW >= in.height() * 2 / 3) {
            grid.layoutAll(QRect(in.left() + textW, in.top(), in.width() - textW, in.height()), 16, false);
            grid.paint(p);
        } else {
            grid.layoutRow(QRect(), 0);
        }
    }

private:
    QString which, heading;
    bool has = false;
    NHUIAuthor a;
};

// --- battery

// Charge level and whether it is charging, from the kernel's power supply
// ("path" overrides the sysfs folder). Rechecked every few minutes while Home
// is visible.
class NHUIBattery : public NHUIWidget {
public:
    NHUIBattery(QWidget *parent, const QJsonObject &o) : NHUIWidget(parent) {
        path = o.value(QStringLiteral("path")).toString();
        timer.setInterval(5 * 60 * 1000);
        QObject::connect(&timer, &QTimer::timeout, this, [this] { read(); update(); });
    }

    void refresh(NHUIData &) override { read(); update(); }

protected:
    void showEvent(QShowEvent *ev) override { NHUIWidget::showEvent(ev); timer.start(); }
    void hideEvent(QHideEvent *ev) override { NHUIWidget::hideEvent(ev); timer.stop(); }

    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        const QRect in = paintFrame(p, rect(), look, qBound(12, qMin(width(), height()) / 8, 24));
        const QColor fg = look.fg();
        const QString value = level < 0 ? QStringLiteral("\u2014") : QStringLiteral("%1%").arg(level);
        const QString caption = level < 0 ? QStringLiteral("Battery") : status;
        const bool wide = in.width() > in.height() * 3 / 2;
        const QFont cf = nhui_font(false, NHUI_BODY);
        const int chh = QFontMetrics(cf).height();

        // The glyph and the text as one group, centred: the glyph on the left
        // when wide, on top otherwise.
        QRect glyph, text;
        if (wide) {
            const int gh = qMin(qMin(in.height() * 6 / 10, in.width() / 4), 96);
            const int tw = qMin(in.width() - gh * 2 - 20, 260);
            glyph = QRect(in.left(), in.center().y() - gh / 2, gh * 2, gh);
            text = QRect(glyph.right() + 20, in.top(), tw, in.height());
        } else {
            const int gh = qMin(qMin(in.height() / 4, in.width() / 3), 80);
            const int vh = qMin(72, in.width() / 3) * 12 / 10;
            const int top = in.top() + qMax(0, (in.height() - gh - 14 - vh - chh) / 2);
            glyph = QRect(in.left(), top, gh * 2, gh);
            text = QRect(in.left(), top + gh + 14, in.width(), qMin(in.bottom() - top - gh - 14, vh + chh));
        }
        paintGlyph(p, glyph, fg);

        const QFont vf = nhui_font(false, nhui_fit(value, nhui_font(false, 0, true), text.width(),
                                                   qMin((text.height() - chh) * 10 / 12, 72), 14), true);
        const int vh = QFontMetrics(vf).height();
        const int y = text.top() + qMax(0, (text.height() - vh - chh) / 2);
        p.setPen(fg);
        p.setFont(vf);
        p.drawText(QRect(text.left(), y, text.width(), vh), Qt::AlignLeft | Qt::AlignVCenter, value);
        p.setFont(cf);
        p.drawText(QRect(text.left(), y + vh, text.width(), chh), Qt::AlignLeft | Qt::AlignVCenter,
                   QFontMetrics(cf).elidedText(caption, Qt::ElideRight, text.width()));
    }

private:
    void paintGlyph(QPainter &p, const QRect &r, const QColor &fg) {
        if (variant == QLatin1String("segments")) {
            // Five bars rising like a signal meter, one for each fifth.
            p.save();
            p.setRenderHint(QPainter::Antialiasing);
            const qreal g = qMax(3.0, r.width() / 22.0), bw = (r.width() - 4 * g) / 5;
            const int on = level <= 0 ? 0 : (level + 19) / 20;
            for (int i = 0; i < 5; i++) {
                const qreal bh = r.height() * (0.36 + 0.16 * i);
                const QRectF b(r.left() + i * (bw + g), r.bottom() - bh, bw, bh);
                p.setPen(QPen(fg, 2));
                p.setBrush(i < on ? QBrush(fg) : QBrush(Qt::NoBrush));
                p.drawRoundedRect(b.adjusted(1, 1, -1, -1), 3, 3);
            }
            p.restore();
            return;
        }
        p.save();
        p.setRenderHint(QPainter::Antialiasing);
        const int lw = qMax(2, r.height() / 12);
        const int nub = qMax(4, r.width() / 14);
        const QRectF body = QRectF(r).adjusted(lw / 2.0, lw / 2.0, -nub - lw / 2.0, -lw / 2.0);
        p.setPen(QPen(fg, lw));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(body, lw * 2, lw * 2);
        p.setPen(Qt::NoPen);
        p.setBrush(fg);
        p.drawRoundedRect(QRectF(body.right() + lw / 2.0, body.center().y() - body.height() / 5, nub, body.height() * 2 / 5), 2, 2);
        if (level > 0) {
            const qreal in = lw * 1.5;
            QRectF fill = body.adjusted(in, in, -in, -in);
            fill.setWidth(fill.width() * qMin(level, 100) / 100.0);
            p.drawRoundedRect(fill, lw, lw);
        }
        if (charging) { // a bolt, knocked out of the fill
            const QRectF b = body.adjusted(body.width() * 0.3, body.height() * 0.18, -body.width() * 0.3, -body.height() * 0.18);
            QPolygonF bolt;
            bolt << QPointF(b.left() + b.width() * 0.62, b.top()) << QPointF(b.left() + b.width() * 0.2, b.top() + b.height() * 0.56)
                 << QPointF(b.left() + b.width() * 0.48, b.top() + b.height() * 0.56) << QPointF(b.left() + b.width() * 0.38, b.bottom())
                 << QPointF(b.left() + b.width() * 0.8, b.top() + b.height() * 0.44) << QPointF(b.left() + b.width() * 0.52, b.top() + b.height() * 0.44);
            p.setPen(QPen(look.kind == NHUILook::Inverted ? Qt::black : Qt::white, lw));
            p.setBrush(fg);
            p.drawPolygon(bolt);
        }
        p.restore();
    }

    static QString readLine(const QString &file) {
        QFile f(file);
        return f.open(QIODevice::ReadOnly) ? QString::fromLatin1(f.readLine()).trimmed() : QString();
    }

    void read() {
        QString dir = path;
        if (dir.isEmpty()) {
            dir = QStringLiteral("/sys/class/power_supply/battery");
            if (readLine(dir + QStringLiteral("/capacity")).isEmpty()) {
                // Some models name it differently: take the first battery.
                const QDir ps(QStringLiteral("/sys/class/power_supply"));
                for (const QString &e : ps.entryList(QDir::Dirs | QDir::NoDotAndDotDot))
                    if (readLine(ps.filePath(e) + QStringLiteral("/type")) == QLatin1String("Battery")) {
                        dir = ps.filePath(e);
                        break;
                    }
            }
        }
        bool ok = false;
        level = readLine(dir + QStringLiteral("/capacity")).toInt(&ok);
        if (!ok) level = -1;
        const QString s = readLine(dir + QStringLiteral("/status"));
        charging = s == QLatin1String("Charging");
        status = s == QLatin1String("Charging") ? QStringLiteral("Charging")
               : s == QLatin1String("Full")     ? QStringLiteral("Fully charged")
               : level >= 0 && level <= 15      ? QStringLiteral("Low battery")
                                                : QStringLiteral("Battery");
    }

    QString path, status;
    int level = -1;
    bool charging = false;
    QTimer timer;
};

// --- calendar

// This month, Monday first, today circled, and a mark under each day you read
// (solid when you met goal_minutes).
class NHUICalendar : public NHUIWidget {
public:
    NHUICalendar(QWidget *parent, const QJsonObject &o) : NHUIWidget(parent) {
        goalMin = qMax(1, o.value(QStringLiteral("goal_minutes")).toInt(15));
        marks   = o.value(QStringLiteral("marks")).toBool(true);
    }

    void refresh(NHUIData &data) override {
        days = data.history();
        update();
    }

protected:
    void paintEvent(QPaintEvent*) override {
        if (variant == QLatin1String("tearoff")) { paintTearoff(); return; }
        paintDefault();
    }

    // A desk calendar page: the month on a bound strip, the day huge.
    // A desk tear-off calendar, drawn as the object itself in every style:
    // the red header is the top of the calendar, the binding rings stand up
    // out of it, and the day's sheet hangs below with the edges of the next
    // sheets showing. The style only picks the paper (black when inverted).
    void paintTearoff() {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const bool dark = look.kind == NHUILook::Inverted;
        const QColor ink = dark ? Qt::white : Qt::black;
        const QColor paper = dark ? QColor(Qt::black) : (look.bg().alpha() ? look.bg() : QColor(Qt::white));
        const qreal lw = qMax(2, look.border);
        const QDate today = QDate::currentDate();
        const QLocale loc = QLocale::system();

        const int sheets = height() >= 150 ? 3 : 2;
        const qreal step = 3.5;
        const qreal band = qBound(30.0, height() * 0.24, 64.0);
        const qreal rw = qBound(9.0, band * 0.3, 16.0), rh = band * 0.85;
        const qreal over = rh * 0.42; // how far the rings stand above the calendar
        const QRectF page = QRectF(rect()).adjusted(lw / 2, over + lw / 2, -lw / 2 - sheets * step, -lw / 2 - sheets * step);
        const qreal rad = qBound(6, look.radius, 16);

        // The sheets under today's, then today's.
        p.setPen(QPen(ink, lw * 0.75));
        p.setBrush(paper);
        for (int k = sheets; k >= 1; k--)
            p.drawRoundedRect(page.translated(k * step, k * step), rad, rad);
        QPainterPath shape;
        shape.addRoundedRect(page, rad, rad);
        p.setPen(Qt::NoPen);
        p.drawPath(shape);

        // The header: the calendar's top, square where it meets the sheet.
        const QRectF head(page.left(), page.top(), page.width(), band);
        p.save();
        p.setClipPath(shape);
        p.setBrush(nhui_accent());
        p.drawRect(head);
        p.restore();
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(ink, lw));
        p.drawPath(shape);
        p.drawLine(QPointF(page.left(), head.bottom()), QPointF(page.right(), head.bottom()));

        // Rings: through a hole in the header, up over its top edge.
        const int nr = 2; // the month sits between them
        const qreal inset = qMax(rw * 2.0, page.width() * 0.18);
        QList<qreal> xs;
        for (int i = 0; i < nr; i++)
            xs.append(page.left() + inset + (page.width() - 2 * inset) * i / qMax(1, nr - 1));
        for (const qreal x : xs) {
            p.setPen(Qt::NoPen);
            p.setBrush(paper);
            p.drawEllipse(QPointF(x, page.top() + rh - over - rw * 0.15), rw * 0.62, rw * 0.62);
            p.setPen(QPen(ink, 2));
            p.setBrush(QColor(90, 90, 90));
            p.drawRoundedRect(QRectF(x - rw / 2, page.top() - over, rw, rh), rw / 2, rw / 2);
        }

        // The month in the header, clear of the rings.
        const QString month = loc.monthName(today.month(), QLocale::LongFormat);
        const qreal ringIn = inset + rw;
        const QRectF mr = head.adjusted(ringIn, over * 0.6, -ringIn, 0);
        const QFont mf = nhui_font(false, nhui_fit(month, nhui_font(false, 0, true), int(mr.width()),
                                                   qBound(14, int((head.height() - over * 0.6) * 0.62), NHUI_HEAD + 6), 12), true);
        p.setFont(mf);
        p.setPen(Qt::white);
        p.drawText(mr, Qt::AlignCenter, month);

        // The day, as big as the sheet allows, and its name under it.
        const QFont wf = nhui_font(false, NHUI_HEAD);
        const int wh = QFontMetrics(wf).height();
        const QRectF body = QRectF(page.left() + 10, head.bottom() + 4, page.width() - 20, page.bottom() - head.bottom() - 8);
        const bool weekday = body.height() > wh * 3;
        const QRectF num = body.adjusted(0, 0, 0, weekday ? -wh : 0);
        const QString day = QString::number(today.day());
        p.setPen(ink);
        p.setFont(nhui_font(false, nhui_fit(day, nhui_font(false, 0, true), int(num.width()), qBound(20, int(num.height() * 0.92), 220), 18), true));
        p.drawText(num, Qt::AlignCenter, day);
        if (weekday) {
            p.setFont(wf);
            p.drawText(QRectF(body.left(), body.bottom() - wh, body.width(), wh), Qt::AlignCenter,
                       loc.dayName(today.dayOfWeek(), QLocale::LongFormat));
        }
    }

    void paintDefault() {
        QPainter p(this);
        const QRect in = paintFrame(p, rect(), look, qBound(14, qMin(width(), height()) / 14, 26));
        const QColor fg = look.fg();
        const QDate today = QDate::currentDate();
        const QDate first(today.year(), today.month(), 1);
        const QLocale loc = QLocale::system();
        const int lead = first.dayOfWeek() - 1; // Monday first
        const int weeks = (lead + today.daysInMonth() + 6) / 7;
        const int kh = QFontMetrics(nhui_font(false, NHUI_HEAD)).height();
        const int cw = in.width() / 7;
        const int monthRh = (in.bottom() - in.top() - kh - 8) / (weeks + 1);

        if (cw >= 34 && monthRh >= 28) {
            // The month.
            nhui_draw_kicker(p, in, loc.toString(today, QStringLiteral("MMMM yyyy")), fg);
            const int top = in.top() + kh + 8;
            paintLetters(p, in.left(), top, cw, monthRh, fg);
            const QFont df = nhui_font(false, qMin(NHUI_BODY, qMax(14, qMin(cw, monthRh) * 4 / 10)));
            for (int d = 1; d <= today.daysInMonth(); d++) {
                const int i = lead + d - 1;
                paintDay(p, QRect(in.left() + (i % 7) * cw, top + (1 + i / 7) * monthRh, cw, monthRh),
                         QDate(today.year(), today.month(), d), df, fg);
            }
        } else if (cw >= 30) {
            // Too short for the month: this week, Monday to Sunday.
            nhui_draw_kicker(p, in, loc.toString(today, QStringLiteral("MMMM yyyy")), fg);
            const int top = in.top() + kh + 8;
            const int lh = QFontMetrics(nhui_font(false, NHUI_SMALL)).height() + 4;
            const int rh = qMin(cw, in.bottom() - top - lh);
            const int y = top + qMax(0, (in.bottom() - top - lh - rh) / 2);
            paintLetters(p, in.left(), y, cw, lh, fg);
            const QFont df = nhui_font(false, qMin(NHUI_BODY, qMax(14, qMin(cw, rh) * 4 / 10)));
            const QDate monday = today.addDays(1 - today.dayOfWeek());
            for (int i = 0; i < 7; i++)
                paintDay(p, QRect(in.left() + i * cw, y + lh, cw, rh), monday.addDays(i), df, fg);
        } else {
            // Narrow: today, like a page torn from a desk calendar.
            const QFont sf = nhui_font(false, NHUI_HEAD);
            const int sh = QFontMetrics(sf).height();
            const QString day = QString::number(today.day());
            const int numH = qMin(in.height() - 2 * sh - 8, in.width() * 6 / 5);
            const QFont nf = nhui_font(false, nhui_fit(day, nhui_font(false, 0, true), in.width(),
                                                       qBound(24, numH * 10 / 12, 140), 20), true);
            const int nh = QFontMetrics(nf).height() * 9 / 10;
            const int y = in.top() + qMax(0, (in.height() - 2 * sh - nh) / 2);
            p.setPen(fg);
            p.setFont(sf);
            p.drawText(QRect(in.left(), y, in.width(), sh), Qt::AlignHCenter | Qt::AlignVCenter,
                       QFontMetrics(sf).elidedText(loc.dayName(today.dayOfWeek(), QLocale::LongFormat), Qt::ElideRight, in.width()));
            p.setFont(nf);
            p.drawText(QRect(in.left(), y + sh, in.width(), nh), Qt::AlignHCenter | Qt::AlignVCenter, day);
            p.setFont(sf);
            p.drawText(QRect(in.left(), y + sh + nh, in.width(), sh), Qt::AlignHCenter | Qt::AlignVCenter,
                       QFontMetrics(sf).elidedText(loc.monthName(today.month(), QLocale::LongFormat), Qt::ElideRight, in.width()));
        }
    }

    void paintLetters(QPainter &p, int left, int top, int cw, int h, const QColor &fg) {
        const QLocale loc = QLocale::system();
        p.setPen(fg);
        p.setFont(nhui_font(false, NHUI_SMALL));
        for (int i = 0; i < 7; i++)
            p.drawText(QRect(left + i * cw, top, cw, h), Qt::AlignCenter, loc.dayName(i + 1, QLocale::NarrowFormat));
    }

    // A day's number in cell, circled when it is today, with a mark under it
    // when you read that day (solid when you met goal_minutes).
    void paintDay(QPainter &p, const QRect &cell, const QDate &date, const QFont &df, const QColor &fg) {
        const QColor bg = look.kind == NHUILook::Inverted ? Qt::black : Qt::white;
        const QDate today = QDate::currentDate();
        const bool isToday = date == today;
        const int s = qMin(cell.width(), cell.height()) - 4;
        p.save();
        p.setRenderHint(QPainter::Antialiasing);
        if (isToday) {
            p.setPen(Qt::NoPen);
            p.setBrush(fg);
            p.drawEllipse(QRectF(cell.center().x() - s / 2.0, cell.center().y() - s / 2.0, s, s));
        }
        p.setPen(isToday ? bg : fg);
        p.setFont(df);
        const QFontMetrics fm(df);
        // Lift the number a little when a mark goes under it.
        const int secs = marks && date <= today ? days.value(date) : 0;
        const int markH = qMax(3, s / 12);
        const QRect numR = secs > 0 ? cell.adjusted(0, 0, 0, -markH - 2) : cell;
        p.drawText(numR, Qt::AlignCenter, QString::number(date.day()));
        if (secs > 0) {
            const qreal w = s * 0.4;
            const QRectF m(cell.center().x() - w / 2, cell.center().y() + fm.ascent() / 2.0 - markH / 2.0 + 2, w, markH);
            p.setPen(secs >= goalMin * 60 ? Qt::NoPen : QPen(isToday ? bg : fg, 1.5));
            p.setBrush(secs >= goalMin * 60 ? QBrush(isToday ? bg : fg) : QBrush(Qt::NoBrush));
            p.drawRoundedRect(m, markH / 2.0, markH / 2.0);
        }
        p.restore();
    }

private:
    int goalMin;
    bool marks;
    QMap<QDate, int> days;
};

// --- quote

// A quote from a text file you keep ("file", by default quotes.txt next to
// the config): quotes are separated by blank lines, and a last line starting
// with a dash names the source. A new one each day ("pick": daily or random).
class NHUIQuote : public NHUIWidget {
public:
    NHUIQuote(QWidget *parent, const QJsonObject &o) : NHUIWidget(parent) {
        file    = o.value(QStringLiteral("file")).toString(QStringLiteral(NHUI_QUOTES));
        if (!file.startsWith(QLatin1Char('/')))
            file = QStringLiteral(NHUI_DATA_DIR "/") + file;
        pick    = o.value(QStringLiteral("pick")).toString(QStringLiteral("daily"));
        heading = nhui_title(o, QString());
    }

    void refresh(NHUIData &) override {
        QFile f(file);
        quotes.clear();
        if (f.open(QIODevice::ReadOnly | QIODevice::Text)) {
            QStringList block;
            const auto flush = [&] {
                if (block.isEmpty()) return;
                Q q;
                const QString last = block.last().trimmed();
                if (block.size() > 1 && (last.startsWith(QChar(0x2014)) || last.startsWith(QChar(0x2013))
                                         || last.startsWith(QLatin1Char('-')) || last.startsWith(QLatin1Char('~')))) {
                    q.source = last.mid(1).trimmed();
                    while (q.source.startsWith(QLatin1Char('-'))) q.source = q.source.mid(1).trimmed();
                    block.removeLast();
                }
                q.text = block.join(QLatin1Char(' ')).simplified();
                if (!q.text.isEmpty()) quotes.append(q);
                block.clear();
            };
            while (!f.atEnd()) {
                const QString line = QString::fromUtf8(f.readLine()).trimmed();
                if (line.isEmpty()) flush();
                else if (!line.startsWith(QLatin1Char('#'))) block.append(line);
            }
            flush();
        }
        if (quotes.isEmpty())
            index = -1;
        else if (pick == QLatin1String("random"))
            index = int(QRandomGenerator::global()->bounded(quotes.size()));
        else
            index = int(QDate::currentDate().toJulianDay() % quotes.size());
        update();
    }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        const QRect in = paintFrame(p, rect(), look, qBound(18, width() / 16, 34));
        const QColor fg = look.fg();
        const int top = in.top() + (heading.isEmpty() ? 0 : nhui_draw_kicker(p, in, heading, fg) + 14);
        p.setPen(fg);
        if (index < 0) {
            p.setFont(nhui_font(false, NHUI_BODY));
            nhui_draw_wrapped(p, QRect(in.left(), top, in.width(), in.bottom() - top),
                              QStringLiteral("Add quotes to %1, separated by blank lines.").arg(file.section(QLatin1Char('/'), -3)));
            return;
        }
        const Q &q = quotes[index];
        const QFont sf = nhui_font(false, NHUI_BODY);
        const int sh = q.source.isEmpty() ? 0 : QFontMetrics(sf).height();
        const QRect textR(in.left(), top, in.width(), in.bottom() - top - (sh ? sh + 16 : 0));
        const QString text = QStringLiteral("\u201c%1\u201d").arg(q.text);
        const int px = nhui_fit_wrapped(text, nhui_font(true, 0), textR, qMin(textR.height() / 3, 46), 16);
        p.setFont(nhui_font(true, px));
        p.drawText(textR, Qt::AlignLeft | Qt::AlignVCenter | Qt::TextWordWrap, text);
        if (sh) {
            p.setFont(sf);
            p.drawText(QRect(in.left(), in.bottom() - sh, in.width(), sh), Qt::AlignLeft | Qt::AlignVCenter,
                       QFontMetrics(sf).elidedText(QStringLiteral("\u2014 ") + q.source, Qt::ElideRight, in.width()));
        }
    }

private:
    struct Q { QString text, source; };
    QString file, pick, heading;
    QList<Q> quotes;
    int index = -1;
};

// --- quick actions

// A row (or column, or grid) of buttons: "actions" lists them, in order, from
// books, discover, notebooks, activity, more, sync, wifi and sleep. "labels":
// false shows icons only.
class NHUIActions : public NHUIWidget {
public:
    NHUIActions(QWidget *parent, const QJsonObject &o) : NHUIWidget(parent) {
        for (const QJsonValue &v : o.value(QStringLiteral("actions")).toArray())
            if (nhui_action_known(v.toString()))
                actions.append(v.toString());
            else
                nh_log("actions: unknown action \"%s\"", qPrintable(v.toString()));
        if (actions.isEmpty())
            actions = { QStringLiteral("books"), QStringLiteral("sync"), QStringLiteral("wifi"), QStringLiteral("sleep") };
        labels = o.value(QStringLiteral("labels")).toBool(true);
    }

    void refresh(NHUIData &) override { update(); }

protected:
    // Buttons in the grid that best keeps them square.
    QList<QRect> buttons() const {
        if (variant == QLatin1String("dock"))  return dockSlots();
        if (variant == QLatin1String("chips")) return chipRects();
        QList<QRect> out;
        const int n = actions.size(), gap = 16;
        int bestCols = n, best = -1;
        for (int c = 1; c <= n; c++) {
            const int rows = (n + c - 1) / c;
            const int w = (width() - gap * (c - 1)) / c, h = (height() - gap * (rows - 1)) / rows;
            const int score = qMin(w, h);
            if (score > best) { best = score; bestCols = c; }
        }
        const int rows = (n + bestCols - 1) / bestCols;
        const int w = (width() - gap * (bestCols - 1)) / bestCols, h = (height() - gap * (rows - 1)) / rows;
        for (int i = 0; i < n; i++)
            out.append(QRect((i % bestCols) * (w + gap), (i / bestCols) * (h + gap), w, h));
        return out;
    }

    // Dock: equal slots along one bar.
    QList<QRect> dockSlots() const {
        QList<QRect> out;
        const int n = actions.size();
        // The rows and columns that give each icon the most room.
        int cols = n, best = -1;
        for (int c = 1; c <= n; c++) {
            const int r = (n + c - 1) / c;
            const int s = qMin(width() / c, height() / r);
            if (s > best) { best = s; cols = c; }
        }
        const int rows = (n + cols - 1) / cols;
        for (int i = 0; i < n; i++) {
            const int row = i / cols, inRow = qMin(cols, n - row * cols);
            // A short last row is centred.
            const int x0 = (width() - inRow * width() / cols) / 2;
            out.append(QRect(x0 + (i % cols) * width() / cols, row * height() / rows, width() / cols, height() / rows));
        }
        return out;
    }

    int chipWidth(int i, int ch, bool label) const {
        if (!label) return ch;
        const int s = ch * 55 / 100;
        return ch / 2 + s + 10 + QFontMetrics(nhui_font(false, NHUI_BODY)).horizontalAdvance(nhui_action_label(actions[i])) + ch / 2;
    }

    // Chips: pills sized to their names, in centred rows; the names go when
    // they do not fit.
    QList<QRect> chipRects(bool *labelled = nullptr) const {
        const int gap = 12;
        for (int pass = 0; pass < 2; pass++) {
            const bool label = pass == 0 && labels;
            for (int ch = qBound(40, height(), 64); ch >= 40; ch -= 4) {
                QList<QList<int>> rows{ {} };
                int x = 0;
                for (int i = 0; i < actions.size(); i++) {
                    const int w = qMin(chipWidth(i, ch, label), width());
                    if (x > 0 && x + w > width()) { rows.append(QList<int>()); x = 0; }
                    rows.last().append(i);
                    x += w + gap;
                }
                const int usedH = rows.size() * ch + (rows.size() - 1) * gap;
                if (usedH > height() && (ch > 40 || label)) continue;
                QList<QRect> out(actions.size());
                int y = qMax(0, (height() - usedH) / 2);
                for (const QList<int> &row : rows) {
                    int rw = -gap;
                    for (int i : row) rw += qMin(chipWidth(i, ch, label), width()) + gap;
                    int xx = (width() - rw) / 2;
                    for (int i : row) {
                        const int w = qMin(chipWidth(i, ch, label), width());
                        out[i] = QRect(xx, y, w, ch);
                        xx += w + gap;
                    }
                    y += ch + gap;
                }
                if (labelled) *labelled = label;
                return out;
            }
        }
        if (labelled) *labelled = false;
        return dockSlots();
    }

    void paintEvent(QPaintEvent*) override {
        if (variant == QLatin1String("dock"))  { paintDock(); return; }
        if (variant == QLatin1String("chips")) { paintChips(); return; }
        paintDefault();
    }

    void paintDock() {
        QPainter p(this);
        const QColor fg = look.fg();
        const qreal rr = qMin(28, qMin(width(), height()) / 2);
        if (look.framed()) {
            NHUILook l = look;
            l.radius = int(rr);
            paintFrame(p, rect(), l, 0, true);
        } else {
            p.save();
            p.setRenderHint(QPainter::Antialiasing);
            p.setPen(QPen(fg, 2));
            p.setBrush(Qt::NoBrush);
            p.drawRoundedRect(QRectF(rect()).adjusted(1, 1, -1, -1), rr, rr);
            p.restore();
        }
        const QList<QRect> rs = dockSlots();
        for (int i = 0; i < rs.size(); i++) {
            const int s = qMin(qMin(rs[i].width(), rs[i].height()) * 6 / 10, 88);
            paintIcon(p, actions[i], QRect(rs[i].center().x() - s / 2, rs[i].center().y() - s / 2, s, s), fg);
        }
    }

    void paintChips() {
        QPainter p(this);
        bool label = false;
        const QList<QRect> rs = chipRects(&label);
        const bool dark = look.kind == NHUILook::Inverted;
        const QColor fg = dark ? Qt::white : Qt::black, bg = dark ? Qt::black : Qt::white;
        const QFont bf = nhui_font(false, NHUI_BODY);
        for (int i = 0; i < rs.size(); i++) {
            const QRect c = rs[i];
            p.save();
            p.setRenderHint(QPainter::Antialiasing);
            p.setPen(QPen(Qt::black, 2));
            p.setBrush(bg);
            p.drawRoundedRect(QRectF(c).adjusted(1, 1, -1, -1), c.height() / 2.0, c.height() / 2.0);
            p.restore();
            const int s = c.height() * 55 / 100;
            if (!label) {
                paintIcon(p, actions[i], QRect(c.center().x() - s / 2, c.center().y() - s / 2, s, s), fg);
                continue;
            }
            paintIcon(p, actions[i], QRect(c.left() + c.height() / 2 - 4, c.center().y() - s / 2, s, s), fg);
            const QRect tr = c.adjusted(c.height() / 2 - 4 + s + 10, 0, -c.height() / 2 + 4, 0);
            p.setPen(fg);
            p.setFont(bf);
            p.drawText(tr, Qt::AlignLeft | Qt::AlignVCenter,
                       QFontMetrics(bf).elidedText(nhui_action_label(actions[i]), Qt::ElideRight, tr.width()));
        }
    }

    void paintDefault() {
        QPainter p(this);
        const QList<QRect> rs = buttons();
        for (int i = 0; i < rs.size(); i++) {
            const QRect in = paintFrame(p, rs[i], look, qBound(8, qMin(rs[i].width(), rs[i].height()) / 10, 18));
            const QColor fg = look.fg();
            // A wide, short button: the icon on the left, its name beside it.
            if (labels && in.width() >= in.height() * 2 && in.height() >= 40) {
                const int s = qMin(in.height() * 7 / 10, 56);
                paintIcon(p, actions[i], QRect(in.left(), in.center().y() - s / 2, s, s), fg);
                const QFont bf = nhui_font(false, NHUI_BODY);
                p.setPen(fg);
                p.setFont(bf);
                const QRect tr = in.adjusted(s + 16, 0, 0, 0);
                p.drawText(tr, Qt::AlignLeft | Qt::AlignVCenter,
                           QFontMetrics(bf).elidedText(nhui_action_label(actions[i]), Qt::ElideRight, tr.width()));
                continue;
            }
            // Otherwise the icon over its name; the name is left out when it
            // would be too small to read.
            const QFont lf = nhui_font(false, NHUI_SMALL);
            const bool label = labels && in.height() >= 90;
            const int lh = label ? QFontMetrics(lf).height() : 0;
            // Without a name the icon can take more of the button.
            const int s = qMin(qMin(in.width(), in.height() - lh - (lh ? 6 : 0)) * (label ? 7 : 9) / 10, 88);
            const QRect icon(in.center().x() - s / 2, in.top() + (in.height() - lh - (lh ? 6 : 0) - s) / 2, s, s);
            paintIcon(p, actions[i], icon, fg);
            if (label) {
                p.setPen(fg);
                p.setFont(lf);
                p.drawText(QRect(in.left(), in.bottom() - lh, in.width(), lh), Qt::AlignCenter,
                           QFontMetrics(lf).elidedText(nhui_action_label(actions[i]), Qt::ElideRight, in.width()));
            }
        }
    }

    void mousePressEvent(QMouseEvent *ev) override {
        pressed = -1;
        const QList<QRect> rs = buttons();
        for (int i = 0; i < rs.size(); i++)
            if (rs[i].contains(ev->position().toPoint())) pressed = i;
        ev->accept();
    }
    void mouseReleaseEvent(QMouseEvent *ev) override {
        ev->accept();
        const QList<QRect> rs = buttons();
        if (pressed >= 0 && pressed < rs.size() && rs[pressed].contains(ev->position().toPoint())) {
            const QString a = actions[pressed];
            nhui_run_action(a, this);
            if (a == QLatin1String("wifi")) // show the new state once Nickel has switched
                QTimer::singleShot(1500, this, [this] { update(); });
        }
        pressed = -1;
    }

private:
    // Nickel's own icon for an action, cropped to its ink, scaled to fit
    // size and drawn in fg. Null when this firmware has none of the names.
    struct NickelIcon { QImage img; int dx = 0; };
    static NickelIcon nickelIcon(const QString &a, const QSize &size, const QColor &fg) {
        static QHash<QString, QString> index; // file name -> resource path
        if (index.isEmpty()) {
            QDirIterator it(QStringLiteral(":/"), QDirIterator::Subdirectories);
            while (it.hasNext()) {
                it.next();
                index.insert(it.fileName(), it.filePath());
            }
            index.insert(QStringLiteral("."), QString()); // indexed, even if empty
        }
        QStringList names;
        if (a == QLatin1String("books"))          names = { "main_nav_books.png" };
        else if (a == QLatin1String("discover"))  names = { "main_nav_discover.png" };
        else if (a == QLatin1String("more"))      names = { "main_nav_more.png" };
        else if (a == QLatin1String("notebooks")) names = { "my_notebooks_book.png" };
        else if (a == QLatin1String("activity"))  names = { "activity.png" };
        else if (a == QLatin1String("sync"))      names = { "sync.png" };
        else if (a == QLatin1String("sleep"))     names = { "statusbar_control_moon.svg", "statusbar_control_moon.png" };
        else if (a == QLatin1String("wifi"))
            names = nhui_action_state(a) == 0 ? QStringList{ "wifi_disabled.png" } : QStringList{ "wifi05.png", "statusbar_wifi_4.png" };

        // KOReader and custom buttons name their own file: a path, a file
        // in the mod's folder, or one of Nickel's icons by name.
        QStringList paths;
        if (a == QLatin1String("koreader"))
            paths.append(QStringLiteral("builtin:koreader.png")); // KOReader's mark, redrawn as line art
        for (const QString &n : names)
            paths.append(index.value(n));
        const QString own = nhui_action_icon(a);
        if (!own.isEmpty()) {
            if (own.startsWith(QLatin1Char('/')))           paths.append(own);
            else if (QFileInfo::exists(QStringLiteral(NHUI_HOME_DIR) + QLatin1Char('/') + own))
                                                            paths.append(QStringLiteral(NHUI_HOME_DIR) + QLatin1Char('/') + own);
            else                                            paths.append(index.value(own));
        }

        static QHash<QString, NickelIcon> cache;
        for (const QString &path : paths) {
            if (path.isEmpty())
                continue;
            const QString n = QFileInfo(path).fileName();
            const QString key = QStringLiteral("%1|%2x%3|%4").arg(path).arg(size.width()).arg(size.height()).arg(fg.name());
            auto hit = cache.constFind(key);
            if (hit != cache.constEnd())
                return *hit;
            // SVGs are rendered big, then cropped and scaled like PNGs.
            QBuffer builtin;
            QImageReader reader;
            if (path == QLatin1String("builtin:koreader.png")) {
                builtin.setData(QByteArray::fromRawData(reinterpret_cast<const char*>(nhui_koreader_png), sizeof nhui_koreader_png));
                builtin.open(QIODevice::ReadOnly);
                reader.setDevice(&builtin);
                reader.setFormat("png");
            } else {
                reader.setFileName(path);
            }
            if (n.endsWith(QLatin1String(".svg")))
                reader.setScaledSize(QSize(size.width() * 2, size.width() * 2));
            QImage src = reader.read().convertToFormat(QImage::Format_ARGB32_Premultiplied);
            if (src.isNull())
                continue;
            // Crop to what is drawn: Nickel pads its icons for its own bars.
            int x0 = src.width(), y0 = src.height(), x1 = -1, y1 = -1;
            for (int y = 0; y < src.height(); y++) {
                const QRgb *row = reinterpret_cast<const QRgb*>(src.constScanLine(y));
                for (int x = 0; x < src.width(); x++) {
                    const QRgb c = row[x];
                    if (qAlpha(c) > 24 && qGray(c) < 200) {
                        x0 = qMin(x0, x); x1 = qMax(x1, x);
                        y0 = qMin(y0, y); y1 = qMax(y1, y);
                    }
                }
            }
            if (x1 < x0)
                continue;
            src = src.copy(x0, y0, x1 - x0 + 1, y1 - y0 + 1);
            const int iw = src.width(), ih = src.height();
            // Sized by area rather than by the longer side, so a wide icon
            // (Wi-Fi) and a tall one (the moon) look as big as a round one;
            // never past the box. Some shapes look bigger or smaller than
            // their area says, so they get a nudge.
            qreal weight = 1.0;
            if (a == QLatin1String("sync"))           weight = 0.93; // a full circle reads large
            else if (a == QLatin1String("more"))      weight = 0.8;  // three long lines
            else if (a == QLatin1String("activity"))  weight = 0.9;
            else if (a == QLatin1String("notebooks")) weight = 0.93;
            else if (a == QLatin1String("sleep"))     weight = 0.95;
            else if (a == QLatin1String("koreader"))  weight = 0.88; // solid K and O
            const qreal box = qMin(size.width(), size.height());
            const qreal f = qMin(box * 0.9 * weight / qSqrt(qreal(iw) * ih), qMin(size.width() / qreal(iw), size.height() / qreal(ih)));
            QImage img = src.scaled(qMax(1, qRound(iw * f)), qMax(1, qRound(ih * f)), Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
            // Centred on its weight as much as on its box: half way between,
            // so a crescent sits where the eye expects.
            qreal sum = 0, sx = 0;
            for (int y = 0; y < ih; y++) {
                const QRgb *row = reinterpret_cast<const QRgb*>(src.constScanLine(y));
                for (int x = 0; x < iw; x++) {
                    const qreal ink = qAlpha(row[x]) * (255 - qGray(qUnpremultiply(row[x]))) / 255.0;
                    sum += ink;
                    sx += ink * (x + 0.5);
                }
            }
            const int dx = sum > 0 ? qRound((iw / 2.0 - sx / sum) * f * 0.5) : 0;
            // A small PNG blown up goes soft; steepen its edges so strokes
            // stay crisp on e-ink.
            const bool sharpen = img.width() > src.width() * 6 / 5;
            // Keep only the dark strokes, in the widget's colour.
            for (int y = 0; y < img.height(); y++) {
                QRgb *row = reinterpret_cast<QRgb*>(img.scanLine(y));
                for (int x = 0; x < img.width(); x++) {
                    const QRgb c = row[x];
                    int ink = qAlpha(c) * (255 - qGray(qUnpremultiply(c))) / 255;
                    if (sharpen)
                        ink = qBound(0, (ink - 60) * 255 / 130, 255);
                    row[x] = qPremultiply(qRgba(fg.red(), fg.green(), fg.blue(), ink));
                }
            }
            nh_log("buttons: %s uses Nickel's %s (%dx%d)", qPrintable(a), qPrintable(path), iw, ih);
            const NickelIcon out{ img, dx };
            cache.insert(key, out);
            return out;
        }
        return NickelIcon();
    }

    static void paintIcon(QPainter &p, const QString &a, const QRect &r, const QColor &fg) {
        const NickelIcon icon = nickelIcon(a, r.size(), fg);
        if (!icon.img.isNull()) {
            const QRectF c = QRectF(r);
            p.drawImage(QPointF(qRound(c.center().x() - icon.img.width() / 2.0) + icon.dx,
                                qRound(c.center().y() - icon.img.height() / 2.0)), icon.img);
            return;
        }
        p.save();
        p.setRenderHint(QPainter::Antialiasing);
        const qreal lw = qMax<qreal>(2, r.width() / 14.0);
        p.setPen(QPen(fg, lw, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);
        const QRectF b = QRectF(r).adjusted(lw, lw, -lw, -lw);
        const qreal W = b.width(), H = b.height();
        if (a == QLatin1String("books")) {
            // Three spines, the last one leaning.
            const qreal w = W / 4.2;
            p.drawRoundedRect(QRectF(b.left(), b.top() + H * 0.1, w, H * 0.9), 2, 2);
            p.drawRoundedRect(QRectF(b.left() + w * 1.15, b.top(), w, H), 2, 2);
            p.save();
            p.translate(b.left() + w * 2.5, b.bottom());
            p.rotate(-14);
            p.drawRoundedRect(QRectF(0, -H * 0.85, w, H * 0.85), 2, 2);
            p.restore();
        } else if (a == QLatin1String("sync")) {
            const QRectF c = b.adjusted(W * 0.08, H * 0.08, -W * 0.08, -H * 0.08);
            p.drawArc(c, 30 * 16, 140 * 16);
            p.drawArc(c, 210 * 16, 140 * 16);
            const auto head = [&](qreal deg, qreal dir) {
                const qreal rad = qDegreesToRadians(deg);
                const QPointF t(c.center().x() + c.width() / 2 * qCos(rad), c.center().y() - c.height() / 2 * qSin(rad));
                const qreal k = W * 0.18;
                const qreal tr = rad + dir * M_PI / 2; // tangent
                p.drawLine(t, t + QPointF(k * qCos(tr + 0.5), -k * qSin(tr + 0.5)));
                p.drawLine(t, t + QPointF(k * qCos(tr - 0.5), -k * qSin(tr - 0.5)));
            };
            head(170, -1);
            head(350, -1);
        } else if (a == QLatin1String("wifi")) {
            const QPointF base(b.center().x(), b.bottom() - H * 0.08);
            for (int k = 1; k <= 3; k++) {
                const qreal rr = H * 0.28 * k;
                p.drawArc(QRectF(base.x() - rr, base.y() - rr, 2 * rr, 2 * rr), 45 * 16, 90 * 16);
            }
            p.setBrush(fg);
            p.drawEllipse(base, lw, lw);
            if (nhui_action_state(a) == 0)
                p.drawLine(b.topLeft() + QPointF(W * 0.08, H * 0.08), b.bottomRight() - QPointF(W * 0.08, H * 0.08));
        } else if (a == QLatin1String("sleep")) {
            QPainterPath moon;
            moon.addEllipse(b.adjusted(W * 0.08, H * 0.08, -W * 0.08, -H * 0.08));
            QPainterPath bite;
            bite.addEllipse(b.adjusted(W * 0.08, H * 0.08, -W * 0.08, -H * 0.08).translated(W * 0.32, -H * 0.22));
            p.setBrush(fg);
            p.drawPath(moon.subtracted(bite));
        } else if (a == QLatin1String("discover")) {
            p.drawEllipse(b.adjusted(W * 0.05, H * 0.05, -W * 0.05, -H * 0.05));
            const QPointF c = b.center();
            QPolygonF needle;
            needle << QPointF(c.x() + W * 0.22, c.y() - H * 0.22) << QPointF(c.x() + W * 0.07, c.y() + H * 0.07)
                   << QPointF(c.x() - W * 0.22, c.y() + H * 0.22) << QPointF(c.x() - W * 0.07, c.y() - H * 0.07);
            p.setBrush(fg);
            p.drawPolygon(needle);
        } else if (a == QLatin1String("notebooks")) {
            const QRectF page(b.left() + W * 0.18, b.top(), W * 0.7, H);
            p.drawRoundedRect(page, 3, 3);
            for (int k = 1; k <= 3; k++)
                p.drawLine(QPointF(page.left() + W * 0.14, page.top() + H * 0.25 * k),
                           QPointF(page.right() - W * 0.12, page.top() + H * 0.25 * k));
            for (int k = 0; k < 4; k++)
                p.drawLine(QPointF(b.left() + W * 0.06, b.top() + H * (0.15 + 0.23 * k)),
                           QPointF(b.left() + W * 0.26, b.top() + H * (0.15 + 0.23 * k)));
        } else if (a == QLatin1String("activity")) {
            const qreal w = W / 5;
            p.setBrush(fg);
            p.drawRect(QRectF(b.left() + w * 0.5, b.top() + H * 0.55, w, H * 0.45));
            p.drawRect(QRectF(b.left() + w * 2, b.top() + H * 0.25, w, H * 0.75));
            p.drawRect(QRectF(b.left() + w * 3.5, b.top() + H * 0.05, w, H * 0.95));
        } else if (a == QLatin1String("koreader") || a.startsWith(QLatin1String("button:"))) {
            // No icon file: the name's first letter in a ring.
            const QRectF c = b.adjusted(W * 0.06, H * 0.06, -W * 0.06, -H * 0.06);
            p.drawEllipse(c);
            QFont f = nhui_font(false, qMax(10, int(H * 0.5)), true);
            p.setFont(f);
            p.setPen(fg);
            const QString name = nhui_action_label(a);
            p.drawText(c, Qt::AlignCenter, name.isEmpty() ? QStringLiteral("?") : name.left(1).toUpper());
        } else { // more
            p.setBrush(fg);
            for (int k = -1; k <= 1; k++)
                p.drawEllipse(QPointF(b.center().x() + k * W * 0.32, b.center().y()), W * 0.09, W * 0.09);
        }
        p.restore();
    }

    QStringList actions;
    bool labels;
    int pressed = -1;
};

// --- image

// A picture from a file ("file", relative to .adds/nickelhomeui/ unless it
// starts with /). Transparency is kept: the image is converted to
// premultiplied alpha before it is scaled, so soft edges blend into whatever
// is behind them (the wallpaper when bare or outlined, the card's fill when
// framed) without dark fringes. "mode": fit (default), fill, stretch, center
// or tile; "opacity" 0-100; "padding" px; "action" runs a quick action on tap.
class NHUIImage : public NHUIWidget {
public:
    NHUIImage(QWidget *parent, const QJsonObject &o) : NHUIWidget(parent) {
        file = o.value(QStringLiteral("file")).toString(QStringLiteral("image.png"));
        if (!file.startsWith(QLatin1Char('/')))
            file = QStringLiteral(NHUI_DATA_DIR "/") + file;
        const QString m = o.value(QStringLiteral("mode")).toString(QStringLiteral("fit"));
        mode = m == QLatin1String("fill") ? Fill : m == QLatin1String("stretch") ? Stretch
             : m == QLatin1String("center") ? Center : m == QLatin1String("tile") ? Tile : Fit;
        opacity = qBound(0, o.value(QStringLiteral("opacity")).toInt(100), 100);
        padding = o.value(QStringLiteral("padding")).toInt(-1);
        align   = nhui_align(o, Qt::AlignHCenter);
        action  = o.value(QStringLiteral("action")).toString();
        if (!action.isEmpty() && !nhui_action_known(action)) {
            nh_log("image: unknown action \"%s\"", qPrintable(action));
            action.clear();
        }
    }

    void refresh(NHUIData &) override {
        // Reload only when the file changed, so Home stays quick.
        const QFileInfo fi(file);
        const QDateTime mtime = fi.exists() ? fi.lastModified() : QDateTime();
        if (loaded && mtime == stamp)
            return;
        loaded = true;
        stamp = mtime;
        image = QImage();
        scaled = QImage();
        if (fi.exists()) {
            QImageReader reader(file);
            reader.setAutoTransform(true); // honour JPEG orientation
            image = reader.read();
            if (image.isNull())
                nh_log("image: could not read %s: %s", qPrintable(file), qPrintable(reader.errorString()));
            else
                image = image.convertToFormat(QImage::Format_ARGB32_Premultiplied);
        } else {
            nh_log("image: %s not found", qPrintable(file));
        }
        update();
    }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        const int pad = padding >= 0 ? padding : look.framed() ? qBound(8, qMin(width(), height()) / 16, 20) : 0;
        const QRect in = paintFrame(p, rect(), look, pad, padding >= 0);
        if (image.isNull()) {
            p.setRenderHint(QPainter::Antialiasing);
            p.setPen(QPen(look.fg(), 2, Qt::DashLine));
            p.setBrush(Qt::NoBrush);
            p.drawRoundedRect(QRectF(in).adjusted(1, 1, -1, -1), 8, 8);
            p.setPen(look.fg());
            p.setFont(nhui_font(false, NHUI_SMALL));
            p.drawText(in.adjusted(12, 12, -12, -12), Qt::AlignCenter | Qt::TextWordWrap,
                       QStringLiteral("Image not found:\n%1").arg(file.section(QLatin1Char('/'), -1)));
            return;
        }

        p.setRenderHint(QPainter::SmoothPixmapTransform);
        p.setOpacity(opacity / 100.0);
        if (look.framed()) { // keep the picture inside the frame's rounded corners
            QPainterPath clip;
            const qreal r = qMax(0, look.radius - pad);
            clip.addRoundedRect(QRectF(in), r, r);
            p.setClipPath(clip);
        }
        if (mode == Tile) {
            p.setBrushOrigin(in.topLeft());
            p.fillRect(in, QBrush(QPixmap::fromImage(image)));
            return;
        }
        const QRect target = targetRect(in);
        if (scaled.size() != target.size())
            scaled = target.size() == image.size() ? image
                   : image.scaled(target.size(), Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        p.drawImage(target, scaled);
    }

    void mousePressEvent(QMouseEvent *ev) override {
        tap.press(action.isEmpty() ? QRect() : rect(), ev->position().toPoint());
        ev->accept();
    }
    void mouseReleaseEvent(QMouseEvent *ev) override {
        ev->accept();
        if (tap.release(ev->position().toPoint()))
            nhui_run_action(action, this);
    }

private:
    enum Mode { Fit, Fill, Stretch, Center, Tile };

    // Where the (scaled) image goes; Fill and Center may overflow and are clipped.
    QRect targetRect(const QRect &in) const {
        QSize s = image.size();
        if (mode == Stretch)
            return in;
        if (mode == Fit)
            s.scale(in.size(), Qt::KeepAspectRatio);
        else if (mode == Fill)
            s.scale(in.size(), Qt::KeepAspectRatioByExpanding);
        // Center: natural size.
        int x = in.left() + (in.width() - s.width()) / 2;
        if (mode == Fit || mode == Center) {
            if (align & Qt::AlignLeft)  x = in.left();
            if (align & Qt::AlignRight) x = in.right() + 1 - s.width();
        }
        return QRect(QPoint(x, in.top() + (in.height() - s.height()) / 2), s);
    }

    QString file, action;
    Mode mode;
    int opacity, padding;
    Qt::Alignment align;
    bool loaded = false;
    QDateTime stamp;
    QImage image, scaled;
    NHUITapTracker tap;
};

// --- label

// A line or paragraph of text: "text", "size" (px), "bold", "serif", "align".
class NHUILabel : public NHUIWidget {
public:
    NHUILabel(QWidget *parent, const QJsonObject &o) : NHUIWidget(parent) {
        text  = o.value(QStringLiteral("text")).toString();
        size  = o.value(QStringLiteral("size")).toInt(32);
        bold  = o.value(QStringLiteral("bold")).toBool(false);
        serif = o.value(QStringLiteral("serif")).toBool(true);
        align = nhui_align(o, Qt::AlignLeft);
    }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        const QRect in = paintFrame(p, rect(), look, 20);
        p.setPen(look.fg());
        p.setFont(nhui_font(serif, size, bold));
        p.drawText(in, align | Qt::AlignVCenter | Qt::TextWordWrap, text);
    }

private:
    QString text;
    int size;
    bool bold, serif;
    Qt::Alignment align;
};

// --- factory

NHUIWidget *nhui_create_widget(const QString &type, const QJsonObject &o, QWidget *parent) {
    NHUIWidget *w = nullptr;
    NHUILook::Kind look = NHUILook::Card; // each type's default style
    if      (type == QLatin1String("clock"))     { w = new NHUIClock(parent, o);           look = NHUILook::Bare; }
    else if (type == QLatin1String("stats"))     { w = new NHUIStats(parent, o); }
    else if (type == QLatin1String("current"))   { w = new NHUICurrent(parent, o); }
    else if (type == QLatin1String("shelf"))     { w = new NHUIShelf(parent, o);           look = NHUILook::Bare; }
    else if (type == QLatin1String("label"))     { w = new NHUILabel(parent, o);           look = NHUILook::Bare; }
    else if (type == QLatin1String("highlight")) { w = new NHUIHighlightWidget(parent, o); look = NHUILook::Paper; }
    else if (type == QLatin1String("goal"))      { w = new NHUIGoal(parent, o); }
    else if (type == QLatin1String("week"))      { w = new NHUIWeek(parent, o); }
    else if (type == QLatin1String("series"))    { w = new NHUISeries(parent, o); }
    else if (type == QLatin1String("chapter"))   { w = new NHUIChapterWidget(parent, o); }
    else if (type == QLatin1String("pace"))      { w = new NHUIPace(parent, o); }
    else if (type == QLatin1String("mosaic"))    { w = new NHUIMosaic(parent, o);          look = NHUILook::Bare; }
    else if (type == QLatin1String("rediscover")){ w = new NHUIRediscover(parent, o); }
    else if (type == QLatin1String("collections")){ w = new NHUICollections(parent, o); }
    else if (type == QLatin1String("word"))      { w = new NHUIWordWidget(parent, o);      look = NHUILook::Paper; }
    else if (type == QLatin1String("author"))    { w = new NHUIAuthorWidget(parent, o); }
    else if (type == QLatin1String("battery"))   { w = new NHUIBattery(parent, o); }
    else if (type == QLatin1String("calendar"))  { w = new NHUICalendar(parent, o); }
    else if (type == QLatin1String("quote"))     { w = new NHUIQuote(parent, o);           look = NHUILook::Paper; }
    else if (type == QLatin1String("actions"))   { w = new NHUIActions(parent, o); }
    else if (type == QLatin1String("image"))     { w = new NHUIImage(parent, o);           look = NHUILook::Bare; }
    if (w) {
        w->setVariant(nhui_variant(o));
        w->setLook(nhui_look(o, look));
    }
    return w;
}
