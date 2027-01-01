// What the widgets read: Kobo's database, the reading history, quotes.

#include "../input.h"
#include "common.h"

#include <QDataStream>
#include <QTextDocumentFragment>

// --- data

static const char nhui_conn[] = "nhui-reading";

// Rows are only read once, in order. Qt would otherwise keep a copy of each.
struct NHUIQuery : QSqlQuery {
    explicit NHUIQuery(const QSqlDatabase &db) : QSqlQuery(db) { setForwardOnly(true); }
};

// Books only (ContentType 6); skip anything imported from a dot folder. The
// table also has a row or two for each chapter of each book. Those have a
// BookID and books don't, and Nickel keeps an index on it: asking for that as
// well reads just the books, instead of tens of thousands of rows.
static const char nhui_books_where[] =
    " FROM content WHERE ContentType = 6 AND BookID IS NULL"
    " AND ContentID NOT LIKE 'file:///mnt/onboard/.%'";

// Series position as a number, whichever column Nickel filled in.
static const char nhui_series_number[] = "COALESCE(SeriesNumberFloat, CAST(SeriesNumber AS REAL))";

// When a finished book was finished. Nickel only notes that for books read to
// the end on this device: "Mark as finished" and other apps leave it empty,
// and the last time the book was open is the closest there is.
static const char nhui_finished_at[] = "COALESCE(NULLIF(LastTimeFinishedReading, ''), DateLastRead)";

// Books that count: the ones My Books shows. The table also keeps archived
// books and ones from another account.
static const char nhui_in_library[] =
    "(COALESCE(___ExpirationStatus, 0) != 3"
    " AND (ContentID LIKE 'file:%' OR ___UserID IN (SELECT UserID FROM user)))";

// Not taken off Home: "Remove" in a book's menu offers that, and Nickel's own
// tiles leave those books out too.
static const char nhui_on_home[] = " AND COALESCE(HideFromHomePage, 0) NOT IN (1, 'true')";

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

// Every book query reads from here: the first one copies the books into memory,
// without their long descriptions, and the rest use the copy. It goes when the
// connection closes. Titles and authors ignore case, as Nickel's do.
QString NHUIData::booksFrom() {
    if (!triedCopy) {
        triedCopy = true;
        static const char cols[] =
            "ContentID, Title, Attribution, ImageId, ReadStatus, ___PercentRead, WordCount, ___FileSize, DateLastRead,"
            " DateCreated, LastTimeFinishedReading, IsDownloaded, TimeSpentReading, RestOfBookEstimate,"
            " CurrentChapterEstimate, Series, SeriesNumber, SeriesNumberFloat, ___ExpirationStatus, ___UserID, HideFromHomePage";
        NHUIQuery q(db);
        haveCopy = q.exec(QStringLiteral("PRAGMA temp_store = MEMORY"))
            && q.exec(QStringLiteral(
                "CREATE TEMP TABLE nhui_books (ContentID TEXT, Title TEXT COLLATE NOCASE, Attribution TEXT COLLATE NOCASE,"
                " ImageId TEXT, ReadStatus INTEGER, ___PercentRead INTEGER, WordCount INTEGER, ___FileSize INTEGER,"
                " DateLastRead TEXT, DateCreated TEXT, LastTimeFinishedReading TEXT, IsDownloaded BIT,"
                " TimeSpentReading INTEGER, RestOfBookEstimate INTEGER, CurrentChapterEstimate INTEGER,"
                " Series TEXT, SeriesNumber TEXT, SeriesNumberFloat REAL, ___ExpirationStatus INTEGER, ___UserID TEXT,"
                " HideFromHomePage BIT)"))
            && q.exec(QStringLiteral("INSERT INTO nhui_books (rowid, %1) SELECT rowid, %1").arg(QLatin1String(cols))
                      + QLatin1String(nhui_books_where));
        if (!haveCopy) // queries then go to the full table, as before
            nh_log("data: could not copy the books: %s", qPrintable(q.lastError().text()));
    }
    return haveCopy ? QStringLiteral(" FROM nhui_books WHERE 1") : QLatin1String(nhui_books_where);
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

static const char nhui_date_cols[] = ", DateCreated, DateLastRead, LastTimeFinishedReading";

// Reads the three nhui_date_cols columns starting at first.
static void nhui_dates_from(const QSqlQuery &q, int first, NHUIBook &b) {
    b.added    = q.value(first).toString();
    b.lastRead = q.value(first + 1).toString();
    if (b.status != 2) return;
    b.finishedAt = q.value(first + 2).toString(); // as nhui_finished_at
    if (b.finishedAt.isEmpty()) b.finishedAt = b.lastRead;
}

const NHUIReading &NHUIData::reading() {
    if (haveReading || !open)
        return r;
    haveReading = true;
    NHUIQuery q(db);
    if (q.exec(QStringLiteral("SELECT %1, RestOfBookEstimate, CurrentChapterEstimate, TimeSpentReading").arg(QLatin1String(nhui_book_cols))
               + QLatin1String(nhui_date_cols) + booksFrom() + QLatin1String(nhui_on_home)
               + QStringLiteral(" AND ReadStatus = 1 ORDER BY DateLastRead DESC LIMIT 1"))
        && q.next()) {
        r.hasCurrent         = true;
        r.current            = nhui_book_from(q, 0);
        r.secondsLeft        = q.value(6).toInt();
        r.chapterSecondsLeft = q.value(7).toInt();
        r.currentSpent       = q.value(8).toInt();
        nhui_dates_from(q, 9, r.current);
    }
    if (q.exec(QStringLiteral("SELECT SUM(counts AND ReadStatus = 2), SUM(counts AND ReadStatus = 1), SUM(counts)"
                              " FROM (SELECT %1 AS counts, ReadStatus").arg(QLatin1String(nhui_in_library))
               + booksFrom() + QStringLiteral(")")) && q.next()) {
        r.finished    = q.value(0).toInt() + nhui_paper_books(QDate());
        r.inProgress  = q.value(1).toInt();
        r.library     = q.value(2).toInt();
        r.ok = true;
    } else {
        nh_log("data: stats query failed: %s", qPrintable(q.lastError().text()));
    }
    return r;
}

// Nickel's stats add up its log of reading sessions (EventManager::
// lifetimeHoursRead): event 46 has one row per book, with the seconds in a
// saved QVariantMap. The books' own TimeSpentReading can hold more than that.
qint64 NHUIData::secondsRead() {
    if (!open)
        return 0;
    NHUIQuery q(db);
    qint64 total = 0;
    // As a blob: the column may hold text, which would not survive decoding.
    if (q.exec(QStringLiteral("SELECT CAST(ExtraData AS BLOB) FROM Event WHERE EventType = 46"))) {
        while (q.next()) {
            const QByteArray data = q.value(0).toByteArray();
            QDataStream in(data);
            in.setVersion(QDataStream::Qt_4_8); // what Nickel writes, on every version
            QVariantMap extra;
            in >> extra;
            if (in.status() == QDataStream::Ok)
                total += extra.value(QStringLiteral("ExtraDataReadingSeconds")).toInt();
        }
    } else {
        nh_log("data: could not read Nickel's reading log: %s", qPrintable(q.lastError().text()));
    }
    // Nothing logged, such as with Nickel's reading stats turned off.
    if (total <= 0 && q.exec(QStringLiteral("SELECT SUM(TimeSpentReading)") + QLatin1String(nhui_books_where)) && q.next())
        total = q.value(0).toLongLong();
    return total;
}

// ISO timestamps compare correctly as text, and Nickel stores them that way.
static QString nhui_iso(const QDateTime &t) {
    return t.toUTC().toString(QStringLiteral("yyyy-MM-ddTHH:mm:ss"));
}

static QString nhui_forgotten_since() {
    return nhui_iso(QDateTime::currentDateTimeUtc().addDays(-30));
}

QList<NHUIBook> NHUIData::books(const QString &source, const QString &arg, int limit, int status) {
    QList<NHUIBook> out;
    if (!open)
        return out;

    QString filter, order;
    bool bindArg = false, bindFrom = false;
    QString from;
    if (source == QLatin1String("year")) {
        filter = QStringLiteral(" AND ReadStatus = 2 AND %1 >= :from").arg(QLatin1String(nhui_finished_at));
        order  = QStringLiteral("%1 DESC").arg(QLatin1String(nhui_finished_at));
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
    } else if (source == QLatin1String("waiting")) { // unread, the longest here first
        filter = QStringLiteral(" AND ReadStatus = 0");
        order  = QStringLiteral("DateCreated IS NULL, DateCreated, rowid");
    } else if (source == QLatin1String("finished")) {
        filter = QStringLiteral(" AND ReadStatus = 2");
        order  = QStringLiteral("%1 DESC").arg(QLatin1String(nhui_finished_at));
    } else if (source == QLatin1String("collection")) {
        filter = QStringLiteral(" AND ContentID IN (SELECT ContentId FROM ShelfContent"
                                " WHERE ShelfName = :arg AND _IsDeleted IN (0, 'false'))");
        if (status >= 0) filter += QStringLiteral(" AND ReadStatus = %1").arg(status);
        order  = QStringLiteral("DateLastRead IS NULL, DateLastRead DESC, rowid DESC");
        bindArg = true;
    } else { // recent
        order  = QStringLiteral("DateLastRead IS NULL, DateLastRead DESC, rowid DESC");
    }

    // Finished books count wherever they are now, and taken off Home or not, as
    // in the stats; the other lists are for picking something to read.
    const bool finished = source == QLatin1String("year") || source == QLatin1String("finished");
    NHUIQuery q(db);
    q.prepare(QStringLiteral("SELECT ") + QLatin1String(nhui_book_cols) + QStringLiteral(", WordCount, ___FileSize, RestOfBookEstimate")
              + QLatin1String(nhui_date_cols) + booksFrom()
              + (finished ? QStringLiteral(" AND ") + QLatin1String(nhui_in_library)
                          : QStringLiteral(" AND IsDownloaded IN (1, 'true')") + QLatin1String(nhui_on_home)) + filter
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
        b.secondsLeft = q.value(8).toInt();
        nhui_dates_from(q, 9, b);
        out.append(b);
    }
    return out;
}

QString NHUIData::description(const QString &id) {
    if (!open || id.isEmpty())
        return QString();
    NHUIQuery q(db);
    q.prepare(QStringLiteral("SELECT substr(Description, 1, 20000) FROM content WHERE ContentID = :id AND ContentType = 6"));
    q.bindValue(QStringLiteral(":id"), id);
    if (!q.exec() || !q.next())
        return QString();
    QString text = q.value(0).toString();
    if (text.contains(QLatin1Char('<')) || text.contains(QLatin1Char('&'))) // HTML, from the shop and most EPUBs
        text = QTextDocumentFragment::fromHtml(text).toPlainText();
    text.remove(QChar::ObjectReplacementCharacter); // where a picture was
    return text.simplified();
}

int NHUIData::finishedSince(const QDate &from) {
    if (!open)
        return 0;
    NHUIQuery q(db);
    q.prepare(QStringLiteral("SELECT COUNT(*)") + booksFrom()
              + QStringLiteral(" AND %1 AND ReadStatus = 2 AND %2 >= :from")
                    .arg(QLatin1String(nhui_in_library), QLatin1String(nhui_finished_at)));
    q.bindValue(QStringLiteral(":from"), from.toString(Qt::ISODate));
    return (q.exec() && q.next() ? q.value(0).toInt() : 0) + nhui_paper_books(from);
}

bool NHUIData::highlight(const QString &pick, int maxLength, NHUIHighlight &out) {
    if (!open)
        return false;
    // Highlights with text, in books still on the device. CROSS JOIN only sets
    // the order: from the few highlights to their books, not from every book.
    const QString from = QStringLiteral(
        " FROM Bookmark b CROSS JOIN content c ON c.ContentID = b.VolumeID AND c.ContentType = 6"
        " WHERE b.Text IS NOT NULL AND length(trim(b.Text)) > 0 AND length(b.Text) <= :max"
        " AND (b.Hidden IS NULL OR b.Hidden IN (0, 'false'))");
    NHUIQuery q(db);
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
    NHUIQuery q(db);
    if (!q.exec(QStringLiteral("SELECT Series, %1").arg(QLatin1String(nhui_series_number))
                + booksFrom()
                + QStringLiteral(" AND Series IS NOT NULL AND Series != '' AND ReadStatus IN (1, 2)"
                                 " AND DateLastRead IS NOT NULL ORDER BY DateLastRead DESC LIMIT 1"))
        || !q.next())
        return false;
    const QString series = q.value(0).toString();
    const double number  = q.value(1).toDouble();
    out.series = series; // known even when there is no next book

    // ...and the first unfinished book after it.
    q.prepare(QStringLiteral("SELECT %1, SeriesNumber").arg(QLatin1String(nhui_book_cols))
              + QLatin1String(nhui_date_cols) + booksFrom() + QLatin1String(nhui_on_home)
              + QStringLiteral(" AND IsDownloaded IN (1, 'true') AND Series = :series AND ReadStatus != 2"
                               " AND %1 > :number ORDER BY %1 LIMIT 1").arg(QLatin1String(nhui_series_number)));
    q.bindValue(QStringLiteral(":series"), series);
    q.bindValue(QStringLiteral(":number"), number);
    if (!q.exec() || !q.next())
        return false;
    out.series = series;
    out.book   = nhui_book_from(q, 0);
    out.number = q.value(6).toString();
    nhui_dates_from(q, 7, out.book);
    return true;
}

QList<NHUIBook> NHUIData::upNext(const QString &collection, int limit, QString &series) {
    QList<NHUIBook> out;
    series.clear();
    if (!open)
        return out;
    if (!collection.isEmpty()) {
        QHash<QString, NHUIBook> unread;
        for (const NHUIBook &b : books(QStringLiteral("collection"), collection, 1000))
            if (b.status == 0) unread.insert(b.id, b);
        NHUIQuery q(db);
        q.prepare(QStringLiteral("SELECT ContentId FROM ShelfContent WHERE ShelfName = :name"
                                 " AND _IsDeleted IN (0, 'false') ORDER BY DateModified, rowid"));
        q.bindValue(QStringLiteral(":name"), collection);
        if (!q.exec())
            nh_log("data: up next query failed: %s", qPrintable(q.lastError().text()));
        while (out.size() < limit && q.next()) {
            const QString id = q.value(0).toString();
            if (unread.contains(id)) out << unread.take(id);
        }
        if (!out.isEmpty())
            return out;
    }
    NHUISeriesNext s;
    if (seriesNext(s) && s.book.status == 0) {
        series = s.series;
        out << s.book;
    }
    for (const NHUIBook &b : books(QStringLiteral("waiting"), QString(), limit))
        if (out.size() < limit && (out.isEmpty() || b.id != out.first().id)) out << b;
    return out;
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

    NHUIQuery q(db);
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
    const QString where = booksFrom() + QLatin1String(nhui_on_home) + QStringLiteral(" AND IsDownloaded IN (1, 'true')") + filter;
    const bool bindFrom = source == QLatin1String("forgotten");

    NHUIQuery q(db);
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

// For sorting names as people do, which neither SQLite nor Qt does on a Kobo:
// whatever the case and accents, and 2 before 10.
static QString nhui_sort_key(const QString &name) {
    QString out, digits;
    const auto number = [&] {
        if (!digits.isEmpty()) out += digits.rightJustified(12, QLatin1Char('0'));
        digits.clear();
    };
    for (const QChar c : name.trimmed().normalized(QString::NormalizationForm_KD)) {
        if (c.isMark()) continue;
        if (c.isDigit()) { digits += c; continue; }
        number();
        out += c.toCaseFolded();
    }
    number();
    return out;
}

QList<NHUICollection> NHUIData::collections(int limit, int coversEach, bool byName) {
    QList<NHUICollection> out;
    if (!open)
        return out;
    NHUIQuery q(db);
    if (!q.exec(QStringLiteral(
            "SELECT s.Name, COALESCE(NULLIF(s.InternalName, ''), s.Name), (SELECT COUNT(*) FROM ShelfContent sc CROSS JOIN content c ON c.ContentID = sc.ContentId"
            "   AND c.ContentType = 6 WHERE sc.ShelfName = s.Name AND sc._IsDeleted IN (0, 'false'))"
            " FROM Shelf s WHERE s._IsDeleted IN (0, 'false') AND (s._IsVisible IS NULL OR s._IsVisible NOT IN (0, 'false'))"
            " AND COALESCE(s.InternalName, '') != 'ReadingList'" // Nickel 4's own, which it doesn't show either
            " ORDER BY s.LastAccessed IS NULL, s.LastAccessed DESC, s.LastModified DESC, s.Name LIMIT %1").arg(byName ? -1 : qMax(1, limit)))) {
        nh_log("data: collections query failed: %s", qPrintable(q.lastError().text()));
        return out;
    }
    while (q.next()) {
        NHUICollection c;
        c.name  = q.value(0).toString();
        c.id    = q.value(1).toString();
        c.count = q.value(2).toInt();
        out.append(c);
    }
    if (byName) {
        QHash<QString, QString> keys;
        for (const NHUICollection &c : out) keys.insert(c.name, nhui_sort_key(c.name));
        std::stable_sort(out.begin(), out.end(), [&keys](const NHUICollection &a, const NHUICollection &b) { return keys.value(a.name) < keys.value(b.name); });
        out = out.mid(0, qMax(1, limit));
    }
    for (NHUICollection &c : out)
        if (coversEach > 0 && c.count > 0)
            c.books = books(QStringLiteral("collection"), c.name, coversEach);
    return out;
}

bool NHUIData::word(const QString &pick, NHUIWord &out) {
    if (!open)
        return false;
    NHUIQuery q(db);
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
    NHUIQuery q(db);
    if (who.isEmpty() || who == QLatin1String("top") || who == QLatin1String("current")) {
        // The author with the most books, ties to the one read last.
        if (!q.exec(QStringLiteral("SELECT Attribution") + booksFrom()
                    + QStringLiteral(" AND %1 AND Attribution IS NOT NULL AND Attribution != ''"
                                     " GROUP BY Attribution ORDER BY COUNT(*) DESC, MAX(DateLastRead) DESC LIMIT 1").arg(QLatin1String(nhui_in_library)))
            || !q.next())
            return false;
        who = q.value(0).toString();
    }
    q.prepare(QStringLiteral("SELECT COUNT(*), SUM(ReadStatus = 2), SUM(ReadStatus = 1)") + booksFrom()
              + QStringLiteral(" AND %1 AND Attribution = :who").arg(QLatin1String(nhui_in_library)));
    q.bindValue(QStringLiteral(":who"), who);
    if (!q.exec() || !q.next() || q.value(0).toInt() == 0)
        return false;
    out.name     = who;
    out.total    = q.value(0).toInt();
    out.finished = q.value(1).toInt();
    out.reading  = q.value(2).toInt();
    return true;
}

// Nickel's times are UTC, with or without a Z.
static QDateTime nhui_nickel_time(const QString &t) {
    QDateTime at = QDateTime::fromString(t.left(19), Qt::ISODate);
    at.setTimeSpec(Qt::UTC);
    return at.toLocalTime();
}
QDate nhui_nickel_date(const QString &t) { return t.isEmpty() ? QDate() : nhui_nickel_time(t).date(); }

// history.json: {"total": <Nickel's total reading seconds when last seen>,
//                "looked": "<when that was, UTC>",
//                "days": {"2026-12-18": <seconds read that day>, ...},
//                "spent": {"<ContentID>": <that book's seconds when last seen>, ...},
//                "books": {"2026-12-18": {"<ContentID>": <seconds that day>, ...}, ...},
//                "titles": {"<ContentID>": "<title>", ...}, for the books in "books"
//                "kobalt": {"file": "<which was read>", "days", "books", "titles": as above}}
static bool nhui_read_history(QJsonObject &o, QMap<QDate, int> &days) {
    QFile f(QStringLiteral(NHUI_HISTORY));
    days.clear();
    if (f.exists()) {
        const QByteArray bytes = NHUIInput::read(f, NHUIInput::history);
        if (bytes.isNull()) {
            nh_log("data: cannot read the reading history, leaving it alone");
            return false;
        }
        const auto doc = QJsonDocument::fromJson(bytes);
        o = doc.object();
        if (!doc.isObject()) { // damaged: keep it aside and start again, or no day would ever count
            const QString aside = QStringLiteral(NHUI_HISTORY ".damaged");
            f.close();
            if (!QFile::exists(aside) && !f.rename(aside)) return false;
            nh_log("data: the reading history is damaged, starting again (kept as %s)", qPrintable(aside));
        }
    }
    const QJsonObject d = o.value(QStringLiteral("days")).toObject();
    for (auto it = d.begin(); it != d.end(); ++it) {
        const QDate date = QDate::fromString(it.key(), Qt::ISODate);
        if (date.isValid())
            days.insert(date, it.value().toInt());
    }
    return true;
}

const QMap<QDate, int> &NHUIData::history() {
    if (!haveHistory) {
        nhui_read_history(hist, days);
        nhui_kobalt_add(hist, days);
        haveHistory = true;
    }
    return days;
}

QMap<QDate, QMap<QString, int>> NHUIData::bookHistory(const QDate &from) {
    history();
    QMap<QDate, QMap<QString, int>> out;
    const QJsonObject all = hist.value(QStringLiteral("books")).toObject();
    const QJsonObject kobalt = hist.value(QStringLiteral("kobalt")).toObject().value(QStringLiteral("books")).toObject();
    for (QDate d = from; d <= QDate::currentDate(); d = d.addDays(1)) {
        const QString key = d.toString(Qt::ISODate);
        QJsonObject day = all.value(key).toObject();
        nhui_kobalt_books(kobalt.value(key).toObject(), day);
        for (auto it = day.begin(); it != day.end(); ++it)
            out[d].insert(it.key(), it.value().toInt());
    }
    return out;
}

QHash<QString, NHUIBook> NHUIData::booksById(const QStringList &ids) {
    QHash<QString, NHUIBook> out;
    if (ids.isEmpty())
        return out;
    history();
    const QJsonObject titles = hist.value(QStringLiteral("titles")).toObject(),
                      theirs = hist.value(QStringLiteral("kobalt")).toObject().value(QStringLiteral("titles")).toObject();
    QStringList marks;
    for (const QString &id : ids) {
        NHUIBook b;
        b.id    = id;
        b.title = titles.contains(id) ? titles.value(id).toString() : theirs.value(id).toString();
        out.insert(id, b);
        marks << QStringLiteral("?");
    }
    if (!open)
        return out;
    NHUIQuery q(db);
    q.prepare(QStringLiteral("SELECT ") + QLatin1String(nhui_book_cols) + QLatin1String(nhui_date_cols) + booksFrom()
              + QStringLiteral(" AND ContentID IN (%1)").arg(marks.join(QLatin1Char(','))));
    for (const QString &id : ids)
        q.addBindValue(id);
    if (!q.exec())
        nh_log("data: could not look up books: %s", qPrintable(q.lastError().text()));
    int made = 0; // a few at a time: after an update there may be many
    while (q.next()) {
        NHUIBook b = nhui_book_from(q, 0);
        nhui_dates_from(q, 6, b);
        out.insert(b.id, b);
        if (made < 4 && (titles.contains(b.id) || theirs.contains(b.id)) && nhui_keep_cover(b)) made++;
    }
    return out;
}

// The covers of books just read, in case they are removed before a widget
// shows them. Doesn't copy the books into memory, as booksById() does.
void NHUIData::keepCovers(const QStringList &ids) {
    for (const QString &id : ids) {
        if (QFileInfo::exists(nhui_kept_cover(id))) continue;
        NHUIQuery q(db);
        q.prepare(QStringLiteral("SELECT ") + QLatin1String(nhui_book_cols) + QLatin1String(nhui_books_where) + QStringLiteral(" AND ContentID = ?"));
        q.addBindValue(id);
        if (q.exec() && q.next()) nhui_keep_cover(nhui_book_from(q, 0));
    }
}

void NHUIData::recordHistory(bool forWidgets) {
    if (!open)
        return;
    if (!nhui_read_history(hist, days)) return;
    haveHistory = true;
    QJsonObject &o = hist;
    struct Kobalt { // last, as only our own days are written
        NHUIData &d;
        ~Kobalt() { nhui_kobalt_add(d.hist, d.days); d.waiting = nhui_kobalt_waiting(d.hist); }
    } kobalt{ *this };

    const QDateTime now = QDateTime::currentDateTime();
    const QDateTime looked = nhui_nickel_time(o.value(QStringLiteral("looked")).toString());
    // The first time only notes where the books all are.
    const bool first = !o.contains(QStringLiteral("spent"));
    QJsonObject spent = o.value(QStringLiteral("spent")).toObject();
    QJsonObject books = o.value(QStringLiteral("books")).toObject();
    QJsonObject titles = o.value(QStringLiteral("titles")).toObject();
    const auto credit = [&](const QDate &date, const QString &id, int seconds) {
        days[date] += seconds;
        const QString key = date.toString(Qt::ISODate);
        QJsonObject day = books.value(key).toObject();
        day.insert(id, day.value(id).toInt() + seconds);
        books.insert(key, day);
    };

    // Without widgets to refresh, a copy of the books would serve nothing else.
    NHUIQuery q(db);
    if (!q.exec(QStringLiteral("SELECT ContentID, TimeSpentReading, Title, DateLastRead")
                + (forWidgets ? booksFrom() : QLatin1String(nhui_books_where)))) {
        nh_log("data: could not read each book's time: %s", qPrintable(q.lastError().text()));
        return;
    }
    bool changed = first;
    qint64 total = 0;
    QSet<QString> present;
    QStringList credited;
    while (q.next()) {
        const QString id = q.value(0).toString();
        const int is = q.value(1).toInt(), was = spent.value(id).toInt();
        present.insert(id);
        total += is;
        if (is == was)
            continue;
        changed = true;
        if (is > 0) spent.insert(id, is);
        else        spent.remove(id);
        if (first || is < was) // less: the book was removed and added again
            continue;
        titles.insert(id, q.value(2).toString());
        credited << id;
        // It was read up to when Nickel says. A time from before the last look
        // can't be when this was read, so then it counts for today.
        QDateTime at = nhui_nickel_time(q.value(3).toString());
        if (!at.isValid() || at > now || (looked.isValid() && at < looked))
            at = now;
        int grown = is - was;
        const int sinceMidnight = QTime(0, 0).secsTo(at.time());
        if (grown > sinceMidnight && grown < 24 * 3600 && !(looked.isValid() && looked.date() >= at.date())) {
            credit(at.date().addDays(-1), id, grown - sinceMidnight); // read past midnight
            grown = sinceMidnight;
        }
        if (grown > 0)
            credit(at.date(), id, grown);
    }
    q.finish();
    keepCovers(credited);
    // A book that is gone starts from nothing if it comes back. Only files on
    // the Kobo itself: others may be away for a while and keep their time.
    for (const QString &id : present.isEmpty() ? QStringList() : spent.keys()) {
        if (id.startsWith(QLatin1String("file:///mnt/onboard/")) && !present.contains(id)) {
            spent.remove(id);
            changed = true;
        }
    }
    const QDate oldest = now.date().addDays(-400);
    if (nhui_kobalt_read(o, present, oldest)) changed = true;
    if (!changed)
        return;

    // Before 0.4.0 only the total was kept.
    if (first && o.contains(QStringLiteral("total"))) {
        const qint64 grown = total - o.value(QStringLiteral("total")).toVariant().toLongLong();
        if (grown > 0)
            days[now.date()] += int(grown);
    }

    QJsonObject d;
    for (auto it = days.begin(); it != days.end(); ++it) // all of them: a streak can be years long
        d.insert(it.key().toString(Qt::ISODate), it.value());
    o.insert(QStringLiteral("total"), double(total));
    o.insert(QStringLiteral("looked"), nhui_iso(now));
    o.insert(QStringLiteral("days"), d);

    // What was read on old days goes, and the titles only they used.
    QJsonObject keep, keepTitles;
    const QString from = oldest.toString(Qt::ISODate);
    for (auto it = books.constBegin(); it != books.constEnd(); ++it) {
        if (it.key() < from) continue;
        keep.insert(it.key(), it.value());
        const QJsonObject ids = it.value().toObject();
        for (auto b = ids.constBegin(); b != ids.constEnd(); ++b)
            keepTitles.insert(b.key(), titles.value(b.key()));
    }
    o.insert(QStringLiteral("spent"), spent);
    o.insert(QStringLiteral("books"), keep);
    o.insert(QStringLiteral("titles"), keepTitles);
    if (keepTitles.size() < titles.size()) { // and their covers
        QSet<QString> used;
        const QJsonObject theirs = o.value(QStringLiteral("kobalt")).toObject().value(QStringLiteral("titles")).toObject();
        for (const QJsonObject &t : { keepTitles, theirs })
            for (auto it = t.constBegin(); it != t.constEnd(); ++it) used.insert(nhui_kept_cover(it.key()));
        for (const QFileInfo &c : QDir(QStringLiteral(NHUI_COVERS)).entryInfoList({ QStringLiteral("*.cover") }, QDir::Files))
            if (!used.contains(c.filePath())) QFile::remove(c.filePath());
    }

    QSaveFile f(QStringLiteral(NHUI_HISTORY));
    const auto bytes = QJsonDocument(o).toJson(QJsonDocument::Compact);
    if (bytes.size() <= NHUIInput::history && f.open(QIODevice::WriteOnly) && f.write(bytes) == bytes.size()) {
        f.commit();
    }
}
