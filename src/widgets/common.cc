// The non-inline parts shared by every widget: the looks and the variant list.

#include "common.h"

#include <QCryptographicHash>
#include <QDir>

// --- looks

QColor NHUILook::tintColour() const { return nhui_named_colour(tint); }

QColor NHUILook::fg() const {
    if (cardTinted()) {
        // Black on light colours (amber, sky), white on the rest.
        const QColor t = tintColour();
        return (0.299 * t.red() + 0.587 * t.green() + 0.114 * t.blue()) > 165 ? Qt::black : Qt::white;
    }
    return kind == Inverted ? Qt::white : Qt::black;
}

QColor NHUILook::mark() const {
    const QColor t = tintColour();
    return t.isValid() && !cardTinted() ? t : fg();
}

QColor NHUILook::bg() const {
    if (cardTinted())
        return tintColour();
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

// The variants of each widget type; the first is the default.
QList<NHUIVariant> nhui_variants(const QString &type) {
    static const struct { const char *type; NHUIVariant v; } table[] = {
        { "shelf", { "", "Covers" } }, { "shelf", { "spines", "Spines" } }, { "shelf", { "plank", "Plank" } },
        { "shelf", { "stack", "Stack" } }, { "shelf", { "fan", "Fan" } }, { "shelf", { "list", "List" } },
        { "current", { "", "Card" } }, { "current", { "open", "Open book" } }, { "current", { "bookmark", "Bookmark" } },
        { "current", { "big", "Big number" } },  { "current", { "cover", "Cover" } },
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
        { "calendar", { "bars", "Bars" } }, { "calendar", { "covers", "Covers" } },
        { "battery", { "", "Battery" } }, { "battery", { "segments", "Segments" } },
        { "actions", { "", "Buttons" } }, { "actions", { "dock", "Dock" } }, { "actions", { "chips", "Chips" } },
        { "highlight", { "", "Passage" } }, { "highlight", { "card", "Index card" } }, { "highlight", { "pull", "Pull quote" } },
        { "word", { "", "Word" } }, { "word", { "entry", "Dictionary" } }, { "word", { "flash", "Flash card" } },
    };
    QList<NHUIVariant> out;
    if (const NHUIUserWidget *u = nhui_user_widget(type)) {
        for (const auto &v : u->variants) out.append(NHUIVariant{ v.first.constData(), v.second.constData() });
        return out;
    }
    for (const auto &t : table)
        if (type == QLatin1String(t.type))
            out.append(t.v);
    return out;
}

// Not named as a picture, so that Nickel never takes it for a book.
QString nhui_kept_cover(const QString &id) {
    return QStringLiteral(NHUI_COVERS "/%1.cover")
        .arg(QLatin1String(QCryptographicHash::hash(id.toUtf8(), QCryptographicHash::Sha1).toHex()));
}

bool nhui_keep_cover(const NHUIBook &b) {
    if (b.id.isEmpty() || b.imageId.isEmpty()) return false;
    const QStringList files = nhui_cover_files(b);
    const QString path = nhui_kept_cover(b.id);
    if (files.isEmpty() || files[0].startsWith(path)) return false;
    const QFileInfo have(path);
    if (have.exists() && have.lastModified().toMSecsSinceEpoch() >= files[0].section(QLatin1Char('\n'), 1).toLongLong()) return false;
    const QSize size(400, 360); // about twice the calendar's largest, in height
    const QImage image = nhui_load_cover(files, QSize(1, size.height() / 2));
    if (image.isNull() || !QDir().mkpath(QStringLiteral(NHUI_COVERS))) return false;
    QSaveFile f(path);
    return f.open(QIODevice::WriteOnly)
        && image.scaled(size, Qt::KeepAspectRatio, Qt::SmoothTransformation).convertToFormat(QImage::Format_RGB32).save(&f, "JPG", 85)
        && f.commit();
}

QString nhui_book_cover(NHUIData &data) {
    NHUIBook b;
    if (data.reading().hasCurrent) b = data.reading().current;
    else for (const NHUIBook &last : data.books(QStringLiteral("recent"), QString(), 1)) b = last;
    return nhui_cover_files(b, false, true).value(0);
}
