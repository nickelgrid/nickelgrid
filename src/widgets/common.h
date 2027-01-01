// Shared by the widget files in src/widgets/: drawing helpers, the type
// scale, covers, tap and hold handling, and the bases most widgets build on.
// Free functions here are inline so each widget file can use any of them.

#ifndef NHUI_WIDGETS_COMMON_H
#define NHUI_WIDGETS_COMMON_H

#include "../input.h"
#include "../look.h"
#include "../widgets.h"
#include "../actions.h"
#include "../lang.h"
#include "../layouts.h"
#include "../books.h"
#include "../userwidgets.h"
#include <QDateTime>
#include <QBuffer>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <functional>
#include <QPainterPath>
#include <QtMath>
#include <QFontMetrics>
#include <QImage>
#include <QImageReader>
#include <QCache>
#include <QElapsedTimer>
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

#define NHUI_DATA_DIR "/mnt/onboard/.adds/nickelgrid"
#define NHUI_HISTORY  NHUI_DATA_DIR "/history.json"
#define NHUI_COVERS   NHUI_DATA_DIR "/covers"
#define NHUI_PAPER    NHUI_DATA_DIR "/paper-books.txt"
#define NHUI_QUOTES   NHUI_DATA_DIR "/quotes.txt"

inline NHUILook nhui_look(const QJsonObject &o, NHUILook::Kind def) {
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
    l.tint = o.value(QStringLiteral("color")).toString();
    l.tintCard = o.value(QStringLiteral("color_on")).toString() == QLatin1String("card");
    return l;
}

// --- drawing helpers

inline QFont nhui_font(bool serif, int px, bool bold = false) {
    QFont f(nhui_font_family(NHUIText::now().font, serif));
    f.setPixelSize(qMax(8, px));
    f.setBold(bold);
    return f;
}

// One type scale for every widget, so text with the same role looks the same
// whatever the widget's size or kind. Only display text (big numbers, the
// clock, quotes, words) is fitted to the space it has.
// All four follow the text size: the widget's own, else [look] text_size.
inline int nhui_sz(int px) { return qRound(px * nhui_accessibility_scale() * (NHUIText::now().pct ? NHUIText::now().pct : nhui_text_pct()) / 100.0); }
// Other sizes follow only the widget's own.
inline int nhui_own_sz(int px) { return NHUIText::now().pct ? (px * NHUIText::now().pct + 50) / 100 : px; }
// The most a display text may be: it can grow past its usual limit, not past its space.
inline int nhui_cap(int px) { return qMax(px, nhui_own_sz(px)); }
// The most a number may be, centred in a space this tall. Made larger, its
// digits fill what is usually left above and below them.
inline int nhui_number_px(int room) { return qMin(nhui_cap(room * 10 / 12), room * 12 / 10); }
// Which side text goes to: the widget's own choice, else the left.
inline Qt::Alignment nhui_side() { return NHUIText::now().align ? Qt::Alignment(NHUIText::now().align) : Qt::Alignment(Qt::AlignLeft); }
// Where something w wide starts in r, on that side.
inline int nhui_side_x(const QRect &r, int w) {
    const int room = qMax(0, r.width() - w);
    return r.left() + (nhui_side() & Qt::AlignRight ? room : nhui_side() & Qt::AlignHCenter ? room / 2 : 0);
}
#define NHUI_HEAD  nhui_sz(22) // headings and labels, regular weight
#define NHUI_BODY  nhui_sz(22) // secondary lines and empty-state text
#define NHUI_SMALL nhui_sz(18) // captions under covers, day letters
#define NHUI_TITLE nhui_sz(28) // book titles, serif bold

// Fitted sizes already worked out: a widget asks for the same ones on every
// draw. key says which fit it was; fit measures it the first time.
template <typename F> inline int nhui_fitted(const QString &key, F fit) {
    static QHash<QString, int> known;
    const auto it = known.constFind(key);
    if (it != known.constEnd()) return *it;
    if (known.size() >= 256) known.clear();
    const int px = fit();
    known.insert(key, px);
    return px;
}
inline QString nhui_fit_key(const QFont &f, int w, int h, int px, int minPx, const QString &text) {
    return QStringLiteral("%1 %2 %3 %4 ").arg(w).arg(h).arg(px).arg(minPx) + f.key() + QLatin1Char('\n') + text;
}

// The first of px, px - 2, ... above minPx that fits, else minPx. Loading a font
// at one more size is slow, so few are tried: px itself, about where guess says
// it should be, then halving what is left.
template <typename F, typename G> inline int nhui_largest(int px, int minPx, F fits, G guess) {
    const int n = (px - minPx + 1) / 2;
    if (n <= 0) return minPx;
    if (fits(px)) return px;
    if (n == 1) return minPx;
    int lo = 1, hi = n, k = qBound(lo, (px - guess() + 1) / 2, n - 1), tries = 0;
    while (lo < hi) {
        if (fits(px - 2 * k)) hi = k;
        else lo = k + 1;
        k = ++tries > 2 ? (lo + hi) / 2 : hi == k ? hi - 1 : lo;
    }
    return hi < n ? px - 2 * hi : minPx;
}

// The largest pixel size from px down to minPx at which text fits maxWidth.
inline int nhui_fit(const QString &text, QFont f, int maxWidth, int px, int minPx) {
    px = qMin(px, qMax(minPx, nhui_own_sz(px))); // smaller when asked; larger only fits by width
    return nhui_fitted(nhui_fit_key(f, maxWidth, -1, px, minPx, text), [&] {
        int full = 0;
        return nhui_largest(px, minPx, [&](int s) {
            f.setPixelSize(s);
            const int w = QFontMetrics(f).horizontalAdvance(text);
            if (!full) full = w;
            return w <= maxWidth;
        }, [&] { return int(qint64(px) * maxWidth / qMax(1, full)); });
    });
}

// The largest pixel size from px down to minPx at which wrapped text fits r.
inline int nhui_fit_wrapped(const QString &text, QFont f, const QRect &r, int px, int minPx) {
    px = qMax(minPx, nhui_own_sz(px));
    return nhui_fitted(nhui_fit_key(f, r.width(), r.height(), px, minPx, text), [&] {
        int full = 0;
        return nhui_largest(px, minPx, [&](int s) {
            f.setPixelSize(s);
            const int h = QFontMetrics(f).boundingRect(QRect(0, 0, r.width(), 100000), Qt::TextWordWrap, text).height();
            if (!full) full = h;
            return h <= r.height();
        }, [&] { return int(px * qSqrt(qreal(qMax(0, r.height())) / qMax(1, full))); }); // fewer lines, each shorter
    });
}

// A widget heading: one line of plain text at the heading size, as written. Returns the
// height used.
inline int nhui_draw_kicker(QPainter &p, const QRect &r, const QString &text, const QColor &fg,
                            Qt::Alignment align = nhui_side()) {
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
inline int nhui_draw_header(QPainter &p, const QRect &r, const QString &left, const QString &right, const QColor &fg) {
    const QFontMetrics fm(nhui_font(false, NHUI_HEAD));
    const bool both = !right.isEmpty() && fm.horizontalAdvance(left) + fm.horizontalAdvance(right) + 16 <= r.width();
    if (both && !(nhui_side() & Qt::AlignLeft)) // not split between the edges
        return nhui_draw_kicker(p, r, left + QStringLiteral(" \u00b7 ") + right, fg);
    const int h = nhui_draw_kicker(p, r, left, fg);
    if (both)
        p.drawText(QRect(r.left(), r.top(), r.width(), h), Qt::AlignRight | Qt::AlignVCenter, right);
    return h;
}

// Text wrapped onto at most maxLines lines (and no more than fit in r), the
// last one ending in an ellipsis when the text is longer, in the painter's
// font. Returns the bottom of what was drawn.
inline int nhui_draw_lines(QPainter &p, const QRect &r, const QString &text, int maxLines,
                           Qt::Alignment align = nhui_side()) {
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
        cur += QLatin1Char(' ') + QStringList(words.mid(i)).join(QLatin1Char(' '));
    lines << cur;
    for (int k = 0; k < lines.size(); k++)
        p.drawText(QRect(r.left(), r.top() + k * lh, r.width(), lh), align | Qt::AlignVCenter,
                   fm.elidedText(lines[k], Qt::ElideRight, r.width()));
    return r.top() + lines.size() * lh;
}

// Outline bar with a solid fill: reads clearly at any e-ink depth.
// fill: the filled part's colour (a widget's mark), fg when not given.
inline void nhui_draw_bar(QPainter &p, const QRectF &r, int percent, const QColor &fg = Qt::black,
                          const QColor &bg = Qt::white, const QColor &fill = QColor()) {
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    const qreal radius = r.height() / 2;
    p.setPen(QPen(fg, 2));
    p.setBrush(bg);
    p.drawRoundedRect(r, radius, radius);
    if (percent > 0) {
        const qreal inset = qMax<qreal>(2, r.height() / 5);
        QRectF part = r.adjusted(inset, inset, -inset, -inset);
        part.setWidth(qMax(part.height(), part.width() * qMin(percent, 100) / 100.0));
        p.setPen(Qt::NoPen);
        p.setBrush(fill.isValid() ? fill : fg);
        p.drawRoundedRect(part, part.height() / 2, part.height() / 2);
    }
    p.restore();
}

inline QString nhui_duration(qint64 seconds) {
    if (seconds < 60)
        return nhui_tr("<1m");
    const qint64 h = seconds / 3600, m = (seconds % 3600) / 60;
    if (h == 0)
        return nhui_tr("%1m").arg(m);
    return m ? nhui_tr("%1h %2m").arg(h).arg(m) : nhui_tr("%1h").arg(h);
}

inline Qt::Alignment nhui_align(const QJsonObject &o, Qt::Alignment def) {
    const QString a = o.value(QStringLiteral("align")).toString();
    if (a == QLatin1String("left"))   return Qt::AlignLeft;
    if (a == QLatin1String("center")) return Qt::AlignHCenter;
    if (a == QLatin1String("right"))  return Qt::AlignRight;
    return def;
}

// The reading days Kobalt has kept, in history.json next to ours (kobalt.cc).
// read: from its database, when that changed and is closed; true if history
// changed. from: the first day to keep the books of. known: the books in Nickel's library. add: into our days or a day's
// books. waiting: it is installed but has not been read yet.
bool nhui_kobalt_read(QJsonObject &history, const QSet<QString> &known, const QDate &from);
void nhui_kobalt_add(const QJsonObject &history, QMap<QDate, int> &days);
void nhui_kobalt_books(const QJsonObject &theirs, QJsonObject &read);
bool nhui_kobalt_waiting(const QJsonObject &history);

// Consecutive days with reading, ending today (or yesterday, if today has
// none yet).
inline int nhui_streak(const QMap<QDate, int> &days) {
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
// Tolinos keep one full-size JPEG per book instead, .kobo-images/<ImageId>: an
// empty kind.
inline QString nhui_cover_path(const NHUIBook &b, const char *kind) {
    if (b.imageId.isEmpty())
        return QString();
    const QString root = b.id.startsWith(QLatin1String("file:///mnt/sd/"))
                       ? QStringLiteral("/mnt/sd") : QStringLiteral("/mnt/onboard");
    if (!*kind)
        return QStringLiteral("%1/.kobo-images/%2").arg(root, b.imageId);
    quint32 h = 0;
    const QByteArray id = b.imageId.toUtf8();
    for (char c : id) {
        h = (h << 4) + (quint8)c;
        h ^= (h & 0xf0000000u) >> 23;
        h &= 0x0fffffffu;
    }
    return QStringLiteral("%1/.kobo-images/%2/%3/%4 - %5.parsed")
        .arg(root).arg(h & 0xff).arg((h >> 8) & 0xff).arg(b.imageId, QLatin1String(kind));
}

// Covers are read no finer than they are drawn, which is much quicker for small
// ones. Every widget shares them: as read, until a few seconds after the last
// one, for books shown in several places; and at the size they are drawn, so a
// page that is built again has them ready. A widget keeps what it draws alive
// by itself. A thumbnail Nickel rewrites (a new date) is read again.
#define NHUI_COVER_CACHE_KB  (12 * 1024)
#define NHUI_SCALED_CACHE_KB (8 * 1024)
#define NHUI_COVER_MAX_H     600 // read bigger thumbnails (N3_FULL) down to this

// Our small copy of the cover of a book you read, for the days it was read on:
// Nickel's go when the book is removed.
QString nhui_kept_cover(const QString &id);
// Makes it, unless it is there and as new as Nickel's. True if it was made.
bool nhui_keep_cover(const NHUIBook &b);

// A book's best thumbnail, or all of them, best first, each with its date.
// Our copy only when Nickel has none.
// large: for drawing it about as big as the screen.
inline QStringList nhui_cover_files(const NHUIBook &b, bool all = false, bool large = false) {
    QStringList out;
    for (const char *kind : { large ? "N3_FULL" : "N3_LIBRARY_FULL", large ? "" : "N3_LIBRARY_GRID",
                              large ? "N3_LIBRARY_FULL" : "N3_FULL", large ? "N3_LIBRARY_GRID" : "" }) {
        const QString path = nhui_cover_path(b, kind);
        const QFileInfo fi(path);
        if (!path.isEmpty() && fi.exists())
            out << path + QLatin1Char('\n') + QString::number(fi.lastModified().toMSecsSinceEpoch());
        if (!all && !out.isEmpty()) break;
    }
    if (out.isEmpty() && !b.id.isEmpty()) {
        const QFileInfo fi(nhui_kept_cover(b.id));
        if (fi.exists())
            out << fi.filePath() + QLatin1Char('\n') + QString::number(fi.lastModified().toMSecsSinceEpoch());
    }
    return out;
}

// What stays known of a cover once it was read: its shape and main colour.
struct NHUICoverFacts { qreal ratio = 0; QColor tone; };
inline NHUICoverFacts &nhui_cover_facts(const QString &key) {
    static QHash<QString, NHUICoverFacts> known;
    if (known.size() > 2000) known.clear();
    return known[key];
}

// The cover at least twice as large as it is needed, or whole when it isn't that
// large or need is empty.
inline QImage nhui_load_cover(const QStringList &files, const QSize &need) {
    struct Entry { QImage image; bool whole, uncut; };
    static auto &cache = *new QCache<QString, Entry>(NHUI_COVER_CACHE_KB); // never freed: pictures must not outlive Qt
    static QTimer *done = nullptr;
    if (!done) {
        done = new QTimer(qApp);
        done->setSingleShot(true);
        done->setInterval(8000);
        QObject::connect(done, &QTimer::timeout, qApp, [] { cache.clear(); });
    }
    const auto enough = [&](const QSize &s) { return !need.isEmpty() && s.width() >= 2 * need.width() && s.height() >= 2 * need.height(); };
    for (const QString &key : files) {
        const Entry *have = cache.object(key);
        if (have && ((have->whole && (have->uncut || have->image.height() >= need.height())) || enough(have->image.size())))
            return have->image;
        QImageReader reader(key.section(QLatin1Char('\n'), 0, 0));
        reader.setDecideFormatFromContent(true);
        if (!NHUIInput::image(reader)) continue;
        QSize size = reader.size();
        const int most = qMax(NHUI_COVER_MAX_H, need.height());
        if (size.height() > most)
            size = size.scaled(most * 2, most, Qt::KeepAspectRatio);
        QSize part = size;
        for (int by = 2; by <= 8; by *= 2) { // the steps a JPEG can be read in
            const QSize s((size.width() + by - 1) / by, (size.height() + by - 1) / by);
            if (enough(s)) part = s;
        }
        if (part != reader.size())
            reader.setScaledSize(part);
        const QImage img = reader.read();
        if (img.isNull())
            continue;
        nhui_cover_facts(key).ratio = size.height() > 0 ? qreal(size.width()) / size.height() : qreal(img.width()) / img.height();
        cache.insert(key, new Entry{ img, part == size, part == reader.size() }, qMax<qsizetype>(1, img.sizeInBytes() / 1024));
        done->start();
        return img;
    }
    return QImage();
}

// A cover drawn into r: the thumbnail, or the title in a frame when there is none.
// It is read the first time it is needed, so books that don't fit cost nothing,
// and only what is drawn is kept: the picture scaled to its place.
class NHUICoverArt {
public:
    void setLarge(bool on) { // before set()
        if (large == on) return;
        large = on;
        found = false;
    }
    void set(const NHUIBook &b) {
        const bool same = b.id == book.id && b.imageId == book.imageId;
        book = b;
        if (same && found)
            return;
        looked = missing = found = toneDone = false; // a missing thumbnail is looked for again
        files.clear();
        image = QImage();
        scaled = QPixmap();
    }
    void paint(QPainter &p, const QRect &r) {
        if (scaled.isNull() || scaled.size() != r.size()) scale(r.size());
        p.save();
        if (!scaled.isNull()) {
            p.drawPixmap(r.topLeft(), scaled);
        } else {
            p.fillRect(r, Qt::white);
            // Smaller text on a small cover, until the whole title fits, and at
            // its foot, clear of what the calendar puts in the corner.
            const int in = qBound(4, r.width() / 10, 14);
            const QRect room = r.adjusted(in, in, -in, -in);
            int px = qBound(16, r.width() / 8, 28), flags = Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap;
            const auto fits = [&] {
                const QSize s = QFontMetrics(nhui_font(true, px)).boundingRect(QRect(0, 0, room.width(), 10000), flags, book.title).size();
                return s.width() <= room.width() && s.height() <= room.height();
            };
            while (px > 13 && !fits()) px--;
            if (!fits()) flags = Qt::AlignLeft | Qt::AlignTop | Qt::TextWrapAnywhere; // a long word
            if (r.width() < 100 && fits()) flags = (flags & ~Qt::AlignTop) | Qt::AlignBottom;
            p.setFont(nhui_font(true, px));
            p.setPen(Qt::black);
            p.drawText(room, flags, book.title);
        }
        p.setRenderHint(QPainter::Antialiasing, false);
        p.setPen(QPen(Qt::black, 2));
        p.setBrush(Qt::NoBrush);
        p.drawRect(QRectF(r).adjusted(1, 1, -1, -1));
        p.restore();
    }

    // Width over height of the cover; a book's usual 2:3 without one.
    qreal aspect() {
        look();
        if (files.isEmpty()) return 2.0 / 3;
        if (!nhui_cover_facts(files[0]).ratio) load(QSize());
        const qreal ratio = nhui_cover_facts(files[0]).ratio;
        return ratio > 0 ? ratio : 2.0 / 3;
    }

    // The cover's main colour, for spines: its average, a little richer, and
    // never so pale it vanishes. Books without a cover get one from their title.
    QColor tone() {
        if (toneDone)
            return toneColor;
        look();
        if (!files.isEmpty() && nhui_cover_facts(files[0]).tone.isValid()) {
            toneDone = found = true;
            return toneColor = nhui_cover_facts(files[0]).tone;
        }
        load(QSize(8, 12));
        toneDone = true;
        if (image.isNull()) {
            static const QRgb palette[] = { 0x2f4858, 0x6b3e26, 0x33673b, 0x7a2e3a, 0x3b4a8a, 0x8a6d1f, 0x4a4a4a, 0x5b3a6e };
            toneColor = QColor(palette[qHash(book.title) % 8]);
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
        toneColor = nhui_cover_facts(files[0]).tone = c;
        release();
        return toneColor;
    }

private:
    void look() {
        if (looked) return;
        looked = true;
        if (!book.id.isEmpty()) files = nhui_cover_files(book, false, large);
    }
    void load(const QSize &need) {
        if (missing) return;
        look();
        image = nhui_load_cover(files, need);
        if (image.isNull() && !files.isEmpty()) {
            files = nhui_cover_files(book, true, large); // a damaged one
            image = nhui_load_cover(files, need);
            while (files.size() > 1 && !nhui_cover_facts(files[0]).ratio) files.removeFirst();
        }
        found = !image.isNull();
        missing = !found;
    }
    void scale(const QSize &size) {
        static auto &cache = *new QCache<QString, QPixmap>(NHUI_SCALED_CACHE_KB);
        look();
        if (files.isEmpty()) return;
        const QString key = QStringLiteral("%1x%2 ").arg(size.width()).arg(size.height()) + files[0];
        if (const QPixmap *have = cache.object(key)) {
            found = true;
            scaled = *have;
            return;
        }
        load(size);
        scaled = image.isNull() ? QPixmap() : QPixmap::fromImage(image.scaled(size, Qt::IgnoreAspectRatio, Qt::SmoothTransformation));
        release();
        if (!scaled.isNull()) cache.insert(key, new QPixmap(scaled), qMax(1, size.width() * size.height() / 256));
    }
    // Read again (usually from the cache) should another size be needed.
    void release() { image = QImage(); }

    NHUIBook book;
    QImage  image;
    QPixmap scaled;
    QColor  toneColor;
    QStringList files; // its thumbnails, once looked for
    bool    looked = false, missing = false, found = false, toneDone = false;
    bool    large = false;
};

// 2:3, as large as fits in area, centred horizontally and top-aligned.
inline QRect nhui_cover_rect(const QRect &area) {
    int w = area.width(), h = w * 3 / 2;
    if (h > area.height()) { h = area.height(); w = h * 2 / 3; }
    return QRect(area.left() + (area.width() - w) / 2, area.top(), w, h);
}

// --- variants: shared pieces

inline QString nhui_variant(const QJsonObject &o) {
    return o.value(QStringLiteral("variant")).toString();
}

// Black or white, whichever reads better on c.
inline QColor nhui_ink_on(const QColor &c) {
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
inline void nhui_draw_spine(QPainter &p, const QRectF &r, const QString &title, const QColor &tone, uint seed,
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

inline QColor nhui_palette(uint i) {
    static const QRgb palette[] = { 0x2f4858, 0x6b3e26, 0x33673b, 0x7a2e3a, 0x3b4a8a, 0x8a6d1f, 0x4a4a4a, 0x5b3a6e };
    return QColor(palette[i % 8]);
}

inline QColor nhui_tone(const QList<NHUICoverArt*> &arts, int i) {
    return i < arts.size() && arts[i] ? arts[i]->tone() : QColor(0x4a, 0x4a, 0x4a);
}

// How wide a book's spine is, as a share of its height: longer books are thicker.
inline qreal nhui_spine_ratio(const NHUIBook &b) {
    const uint seed = qHash(b.id);
    const qreal len = b.words > 0 ? qBound(0.75, 0.75 + b.words / 160000.0, 1.6) : 1.0;
    return 0.15 * len * (0.9 + (seed % 7) * 0.035);
}

// Books as spines standing on shelves that fill area, a shelf about every
// 230px. Returns how many fitted.
inline int nhui_paint_bookcase(QPainter &p, const QRect &area, const QList<NHUIBook> &books,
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
inline void nhui_sync_arts(QList<NHUICoverArt*> &arts, const QList<NHUIBook> &books) {
    while (arts.size() > books.size()) delete arts.takeLast();
    while (arts.size() < books.size()) arts.append(new NHUICoverArt);
    for (int i = 0; i < books.size(); i++) arts[i]->set(books[i]);
}


// One timer for everything that follows the clock, just after each minute
// starts, so widgets showing the time change together in one screen update.
class NHUIMinute {
public:
    static void follow(QWidget *w, const std::function<void()> &f) {
        all().insert(w, f);
        if (!timer()->isActive()) next();
    }
    static void leave(QWidget *w) {
        all().remove(w);
        if (all().isEmpty()) timer()->stop();
    }
private:
    static QHash<QWidget *, std::function<void()>> &all() { static QHash<QWidget *, std::function<void()>> h; return h; }
    static QTimer *timer() {
        static QTimer *t = nullptr;
        if (!t) {
            t = new QTimer(qApp);
            t->setSingleShot(true);
            t->setTimerType(Qt::PreciseTimer); // the usual kind may be seconds off
            QObject::connect(t, &QTimer::timeout, qApp, [] {
                const int was = minute();
                next();
                if (minute() == was) return; // early: the Kobo's clock was set back a little
                const auto now = all(); // a copy: f may stop following
                for (const auto &f : now) f();
            });
        }
        return t;
    }
    static int &minute() { static int m = -1; return m; }
    static void next() {
        const QTime now = QTime::currentTime();
        minute() = now.hour() * 60 + now.minute();
        timer()->start(qMax(1000, 60000 - now.second() * 1000 - now.msec() + 100));
    }
};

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
            fired = true; // even without a menu, a hold is not a tap
            if (widget && nhui_can_book_menu()) nhui_book_menu(book, widget, anchor);
        });
    }
    void press(QWidget *w, const QString &id, const QRect &r) {
        fired = false;
        book = id;
        anchor = r;
        widget = w;
        if (!id.isEmpty()) timer.start();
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
inline QRect nhui_side_cover(QPainter &p, NHUICoverArt &art, const QRect &r, int coverMode, int gap) {
    const bool wide = r.width() > r.height() * 11 / 10;
    if (coverMode == 0 || (coverMode < 0 && !wide))
        return r;
    // At most about 40% of the width, so tall widgets keep room for text.
    const int h = qMin(r.height(), r.width() * 2 / 5 * 3 / 2);
    if (coverMode < 0 && r.width() - h * 2 / 3 - gap < 160)
        return r; // the text beside it would be too squeezed
    // On the right when the text is on the right.
    const bool right = nhui_side() & Qt::AlignRight;
    QRect cover = nhui_cover_rect(QRect(r.left(), r.top() + (r.height() - h) / 2, h * 2 / 3, h));
    if (right) cover.moveRight(r.right());
    art.paint(p, cover);
    return right ? r.adjusted(0, 0, -cover.width() - gap, 0) : r.adjusted(cover.width() + gap, 0, 0, 0);
}

// Like nhui_side_cover, but a tall, narrow widget gets its cover on top, as
// large as leaves textH for the text under it.
inline QRect nhui_place_cover(QPainter &p, NHUICoverArt &art, const QRect &r, int coverMode, int gap, int textH) {
    if (coverMode != 0 && r.height() > r.width() * 6 / 5 && r.height() - textH - gap >= qMin(r.width() * 3 / 4, 240)) {
        int h = qMin(r.width() * 3 / 2, r.height() - textH - gap), w = h * 2 / 3;
        const QRect cover(nhui_side_x(r, w), r.top(), w, h);
        art.paint(p, cover);
        return r.adjusted(0, h + gap, 0, 0);
    }
    return nhui_side_cover(p, art, r, coverMode, gap);
}

inline int nhui_cover_mode(const QJsonObject &o) {
    // "cover": true or false; anything else means "when the widget is wide".
    const QJsonValue c = o.value(QStringLiteral("cover"));
    return c.isBool() ? (c.toBool() ? 1 : 0) : -1;
}

// --- shared pieces for the widgets below

// A weekday's one-letter name. Qt 5 gives "Mon" where Qt 6 gives "M".
inline QString nhui_day_letter(int day) {
    const QString n = nhui_locale().dayName(day, QLocale::NarrowFormat);
    return n.size() > 2 ? n.left(1) : n;
}

// "today", "yesterday", "3 days ago", "5 weeks ago", ...
inline QString nhui_ago(const QDateTime &t) {
    if (!t.isValid())
        return QString();
    const qint64 d = t.toLocalTime().date().daysTo(QDate::currentDate());
    if (d <= 0)      return nhui_tr("today");
    if (d == 1)      return nhui_tr("yesterday");
    if (d < 14)      return nhui_trn("%1 days ago", "1 day ago", int(d));
    if (d < 60)      return nhui_trn("%1 weeks ago", "1 week ago", int(d / 7));
    if (d < 730)     return nhui_trn("%1 months ago", "1 month ago", int(d / 30));
    return nhui_trn("%1 years ago", "1 year ago", int(d / 365));
}

// Draws wrapped text into r from the top, at most the height of r, and
// returns the bottom of what was drawn.
inline int nhui_draw_wrapped(QPainter &p, const QRect &r, const QString &text, Qt::Alignment align = nhui_side()) {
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
        nhui_sync_arts(arts, books);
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

    int usedWidth() const {
        int w = 0;
        for (const QRect &r : rects) w = qMax(w, r.right() + 1 - rects[0].left());
        return w;
    }

    // Every book, as large as fits (a mosaic).
    void layoutAll(const QRect &r, int gap, Qt::Alignment side = Qt::AlignHCenter, bool middle = true) {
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
        place(r, bestC, bestW, gap, n, side, middle);
    }

    // One row of covers that fill the height of r; as many as fit.
    void layoutRow(const QRect &r, int gap) {
        rects.clear();
        const int w = r.height() * 2 / 3;
        if (w <= 0)
            return;
        const int n = qMin(int(books.size()), qMax(0, (r.width() + gap) / (w + gap)));
        place(QRect(r.left(), r.top(), r.width(), r.height()), qMax(1, n), w, gap, n, Qt::AlignLeft, false);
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
    void place(const QRect &r, int cols, int w, int gap, int n, Qt::Alignment side, bool middle) {
        const int h = w * 3 / 2;
        const int rows = (n + cols - 1) / qMax(1, cols);
        const int usedW = cols * w + (cols - 1) * gap;
        const int usedH = rows * h + (rows - 1) * gap;
        const int left = r.left() + (side & Qt::AlignRight ? r.width() - usedW : side & Qt::AlignHCenter ? (r.width() - usedW) / 2 : 0);
        const int top  = middle ? r.top() + (r.height() - usedH) / 2 : r.top();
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

// "status": only a collection's books you haven't started, are reading or have
// finished; -1 for all of them.
inline int nhui_book_status(const QJsonObject &o) {
    const QString s = o.value(QStringLiteral("status")).toString();
    return s == QLatin1String("unread") ? 0 : s == QLatin1String("reading") ? 1 : s == QLatin1String("finished") ? 2 : -1;
}

inline QString nhui_title(const QJsonObject &o, const QString &def) {
    return o.contains(QStringLiteral("title")) ? o.value(QStringLiteral("title")).toString() : def;
}

// One maker per widget type, defined in that type's file (see factory.cc).
#define NHUI_MAKER(name) NHUIWidget *nhui_new_##name(QWidget *parent, const QJsonObject &o)
NHUI_MAKER(clock); NHUI_MAKER(stats); NHUI_MAKER(current); NHUI_MAKER(shelf); NHUI_MAKER(label);
NHUI_MAKER(highlight); NHUI_MAKER(goal); NHUI_MAKER(week); NHUI_MAKER(series); NHUI_MAKER(chapter);
NHUI_MAKER(pace); NHUI_MAKER(mosaic); NHUI_MAKER(rediscover); NHUI_MAKER(collections); NHUI_MAKER(word);
NHUI_MAKER(author); NHUI_MAKER(battery); NHUI_MAKER(calendar); NHUI_MAKER(quote); NHUI_MAKER(actions);
NHUI_MAKER(image); NHUI_MAKER(script); NHUI_MAKER(upnext);

#endif
