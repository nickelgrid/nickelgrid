// The on-device Home editor.
//
// A cog sits first in the status bar's icons while Home is showing. Tapping it
// starts editing:
//  - an overlay over Home shows free cells as dashed boxes and takes every
//    tap, so nothing underneath opens;
//  - tap a widget to select it: a heavy outline, a small toolbar (style,
//    options, remove), a corner handle and its size in cells;
//  - tap a free cell to move the selected widget there, or drag it; drag the
//    handle to resize, or tap the handle and then the cell for the new
//    corner. While dragging, only the target outline is redrawn, which suits
//    e-ink;
//  - with nothing selected, tapping a free cell opens the widget picker for
//    that spot;
//  - a bar over the tab bar holds Add, Page, Undo and Done.
// Sheets slide over the bottom of the screen: Add (live previews of every
// widget), Style (the widget in each look), Options (each widget's few
// choices, as buttons and steppers) and Page (wallpaper, its strength, and
// whether it runs under the bars).
//
// Done (or the cog again) writes home.json and switches the config to it.
// Leaving with nothing changed writes nothing; editing that began from
// Nickel's classic Home and changed nothing puts Nickel's Home back.
//
// Everything is drawn with QPainter at the scale of the mockup (a 536 px wide
// screen), multiplied up to the real width.

#include "look.h"
#include "layouts.h"
#include "widgets.h"
#include "actions.h"

#include <QBoxLayout>
#include <QDialog>
#include <QLineEdit>
#include <cstring>
#include <new>
#include <QDir>
#include <QEvent>
#include <QFile>
#include <QFileInfo>
#include <QLabel>
#include <QHash>
#include <QFontMetrics>
#include <QImageReader>
#include <QJsonArray>
#include <QMap>
#include <QMouseEvent>
#include <QPair>
#include <QPainter>
#include <QPainterPath>
#include <QPointer>
#include <QTimer>
#include <QtMath>

#include <NickelHook.h>

// Nickel's own text dialog and keyboard (the one NickelDBus uses too).
QDialog   *(*NHUI_CfmFactory_showTextEditDialog)(const QString &) = nullptr;
void       (*NHUI_TextEditField_ctor)(void *self, QDialog *dlg, int keyboardScript) = nullptr;
QLineEdit *(*NHUI_TextEditField_textEdit)(void *self) = nullptr;
void       (*NHUI_Cfm_setTitle)(QDialog *self, const QString &) = nullptr;
void       (*NHUI_Cfm_setAcceptButtonText)(QDialog *self, const QString &) = nullptr;
void       (*NHUI_Cfm_setRejectButtonText)(QDialog *self, const QString &) = nullptr;
void       (*NHUI_TextEditField_onLoadKeyboard)(void *self, int keyboardScript) = nullptr;

// --- widget kinds

enum { NHUI_READING, NHUI_LIBRARY, NHUI_DEVICE, NHUI_NICKEL, NHUI_GROUPS };
static const char *const nhui_group_names[NHUI_GROUPS] = { "Reading", "Library", "Device", "Nickel" };

static const struct NHUIKind {
    const char *type, *label;
    int group, w, h;
    const char *style; // the type's default look
} nhui_kinds[] = {
    { "current",     "Current read", NHUI_READING, 4, 2, "card" },
    { "chapter",     "Chapter",      NHUI_READING, 2, 2, "card" },
    { "pace",        "Pace",         NHUI_READING, 2, 2, "card" },
    { "goal",        "Goal",         NHUI_READING, 2, 1, "card" },
    { "week",        "Week",         NHUI_READING, 2, 1, "card" },
    { "stats",       "Stats",        NHUI_READING, 4, 1, "card" },
    { "highlight",   "Highlight",    NHUI_READING, 4, 2, "paper" },
    { "word",        "Word",         NHUI_READING, 2, 2, "paper" },
    { "shelf",       "Shelf",        NHUI_LIBRARY, 4, 2, "bare" },
    { "series",      "Series",       NHUI_LIBRARY, 2, 2, "card" },
    { "mosaic",      "Mosaic",       NHUI_LIBRARY, 4, 2, "bare" },
    { "rediscover",  "Rediscover",   NHUI_LIBRARY, 2, 2, "card" },
    { "collections", "Collections",  NHUI_LIBRARY, 4, 2, "card" },
    { "author",      "Author",       NHUI_LIBRARY, 4, 2, "card" },
    { "clock",       "Clock",        NHUI_DEVICE,  2, 1, "bare" },
    { "calendar",    "Calendar",     NHUI_DEVICE,  2, 2, "card" },
    { "battery",     "Battery",      NHUI_DEVICE,  1, 1, "card" },
    { "actions",     "Buttons",      NHUI_DEVICE,  4, 1, "card" },
    { "quote",       "Quote",        NHUI_DEVICE,  4, 1, "paper" },
    { "image",       "Image",        NHUI_DEVICE,  2, 2, "bare" },
    { "label",       "Label",        NHUI_DEVICE,  4, 1, "bare" },
    { "nickel:current",   "Current read", NHUI_NICKEL, 2, 3, nullptr },
    { "nickel:slot1",     "Tile",         NHUI_NICKEL, 2, 3, nullptr },
    { "nickel:mybooks",   "My Books",     NHUI_NICKEL, 2, 2, nullptr },
    { "nickel:slot2",     "Tile",         NHUI_NICKEL, 2, 2, nullptr },
    { "nickel:discover",  "Discover",     NHUI_NICKEL, 2, 1, nullptr },
    { "nickel:smartlink", "Link",         NHUI_NICKEL, 2, 1, nullptr },
};

static const NHUIKind *nhui_kind(const QString &type) {
    for (const NHUIKind &k : nhui_kinds)
        if (type == QLatin1String(k.type))
            return &k;
    return nullptr;
}

static const struct { const char *value, *label; } nhui_styles[] = {
    { "card", "Card" }, { "bare", "Bare" }, { "inverted", "Dark" },
    { "outline", "Outline" }, { "paper", "Paper" }, { "badge", "Pill" },
};

// --- options
//
// Each widget offers only the choices that matter, as rows of buttons or a
// stepper. choices are "value|Label;value|Label"; an empty value removes the
// key (the widget's own default).

enum NHUIOptKind {
    NHUI_OPT_CHOICE,     // a string
    NHUI_OPT_BOOL,       // "true" / "false" / "" stored as a JSON bool
    NHUI_OPT_INTCHOICE,  // a few numbers
    NHUI_OPT_STEPPER,    // a number with - and +
    NHUI_OPT_MULTI,      // a list of strings, any of the choices
    NHUI_OPT_CLOCK,      // the clock's time / date pair
    NHUI_OPT_SOURCE,     // a shelf source, the collections included
    NHUI_OPT_IMAGE,      // an image file in the mod's folder
    NHUI_OPT_TEXT,       // typed on the sheet's keyboard; choices is the placeholder
};

static const struct NHUIOptSpec {
    const char *type, *key;
    NHUIOptKind kind;
    const char *choices; // or the stepper's format, with %1 for the number
    const char *def;
    int min, max, step;
} nhui_opts[] = {
    { "clock",      "",        NHUI_OPT_CLOCK,     "both|Time + date;time|Time;date|Date", "both", 0, 0, 0 },
    { "clock",      "align",   NHUI_OPT_CHOICE,    "left|Left;center|Centre;right|Right", "center", 0, 0, 0 },
    { "stats",      "metrics", NHUI_OPT_MULTI,     "finished|Finished;in_progress|Reading;time|Time read;library|Library;year|This year;streak|Streak;today|Today",
                                                   "finished,in_progress,time", 0, 0, 0 },
    { "current",    "cover",   NHUI_OPT_BOOL,      "|Auto;true|Cover;false|No cover", "", 0, 0, 0 },
    { "current",    "book_title", NHUI_OPT_BOOL,   "true|Title;false|No title", "true", 0, 0, 0 },
    { "highlight",  "pick",    NHUI_OPT_CHOICE,    "daily|Daily;random|Random;latest|Latest", "daily", 0, 0, 0 },
    { "goal",       "goal",    NHUI_OPT_STEPPER,   "%1 books", "12", 1, 365, 1 },
    { "goal",       "period",  NHUI_OPT_CHOICE,    "year|Year;month|Month", "year", 0, 0, 0 },
    { "goal",       "display", NHUI_OPT_CHOICE,    "|Auto;ring|Ring;bar|Bar", "", 0, 0, 0 },
    { "week",       "days",    NHUI_OPT_INTCHOICE, "7|1 week;14|2 weeks;28|4 weeks", "7", 0, 0, 0 },
    { "week",       "goal_minutes", NHUI_OPT_STEPPER, "%1 min a day", "15", 5, 180, 5 },
    { "series",     "cover",   NHUI_OPT_BOOL,      "|Auto;true|Cover;false|No cover", "", 0, 0, 0 },
    { "shelf",      "source",  NHUI_OPT_SOURCE,    "recent|Recent;reading|Reading;new|New;unread|Unread;finished|Finished", "recent", 0, 0, 0 },
    { "pace",       "days",    NHUI_OPT_INTCHOICE, "7|7 days;14|14 days;30|30 days", "14", 0, 0, 0 },
    { "pace",       "cover",   NHUI_OPT_BOOL,      "|Auto;true|Cover;false|No cover", "", 0, 0, 0 },
    { "mosaic",     "source",  NHUI_OPT_SOURCE,    "year|This year;recent|Recent;unread|Unread;finished|Finished", "year", 0, 0, 0 },
    { "rediscover", "source",  NHUI_OPT_CHOICE,    "unread|Unread;forgotten|Set aside;unfinished|Unfinished", "unread", 0, 0, 0 },
    { "rediscover", "pick",    NHUI_OPT_CHOICE,    "daily|Daily;random|Random;oldest|Oldest", "daily", 0, 0, 0 },
    { "collections","limit",   NHUI_OPT_STEPPER,   "%1 collections", "6", 1, 12, 1 },
    { "word",       "pick",    NHUI_OPT_CHOICE,    "daily|Daily;random|Random;latest|Latest", "daily", 0, 0, 0 },
    { "author",     "author",  NHUI_OPT_CHOICE,    "current|Current book;top|Most books", "current", 0, 0, 0 },
    { "calendar",   "goal_minutes", NHUI_OPT_STEPPER, "%1 min a day", "15", 5, 180, 5 },
    { "calendar",   "marks",   NHUI_OPT_BOOL,      "true|Marks;false|No marks", "true", 0, 0, 0 },
    { "quote",      "pick",    NHUI_OPT_CHOICE,    "daily|Daily;random|Random", "daily", 0, 0, 0 },
    { "actions",    "actions", NHUI_OPT_MULTI,     "books|My Books;discover|Discover;notebooks|Notebooks;activity|Activity;more|More;sync|Sync;wifi|Wi-Fi;sleep|Sleep",
                                                   "books,sync,wifi,sleep", 0, 0, 0 },
    { "actions",    "labels",  NHUI_OPT_BOOL,      "true|Labels;false|Icons only", "true", 0, 0, 0 },
    { "image",      "file",    NHUI_OPT_IMAGE,     "", "image.png", 0, 0, 0 },
    { "image",      "mode",    NHUI_OPT_CHOICE,    "fit|Fit;fill|Fill;stretch|Stretch;center|Centre;tile|Tile", "fit", 0, 0, 0 },
    { "image",      "opacity", NHUI_OPT_INTCHOICE, "100|100%;75|75%;50|50%;25|25%", "100", 0, 0, 0 },
    { "label",      "text",    NHUI_OPT_TEXT,      "Text", "Home", 0, 0, 0 },
    { "label",      "size",    NHUI_OPT_STEPPER,   "%1 px", "32", 16, 120, 4 },
    { "label",      "bold",    NHUI_OPT_BOOL,      "false|Regular;true|Bold", "false", 0, 0, 0 },
    { "label",      "serif",   NHUI_OPT_BOOL,      "true|Serif;false|Sans", "true", 0, 0, 0 },
    // Headings: empty is the widget's own, "None" removes it.
    { "shelf",      "title",   NHUI_OPT_TEXT,      "Heading", "", 0, 0, 0 },
    { "mosaic",     "title",   NHUI_OPT_TEXT,      "Heading", "", 0, 0, 0 },
    { "highlight",  "title",   NHUI_OPT_TEXT,      "Heading", "", 0, 0, 0 },
    { "week",       "title",   NHUI_OPT_TEXT,      "Heading", "", 0, 0, 0 },
    { "rediscover", "title",   NHUI_OPT_TEXT,      "Heading", "", 0, 0, 0 },
    { "collections","title",   NHUI_OPT_TEXT,      "Heading", "", 0, 0, 0 },
    { "word",       "title",   NHUI_OPT_TEXT,      "Heading", "", 0, 0, 0 },
    { "author",     "title",   NHUI_OPT_TEXT,      "Heading", "", 0, 0, 0 },
    { "quote",      "title",   NHUI_OPT_TEXT,      "Heading", "", 0, 0, 0 },
};

struct NHUIChoice { QString value, label; };

static QList<NHUIChoice> nhui_choices(const char *spec) {
    QList<NHUIChoice> out;
    for (const QString &item : QString::fromUtf8(spec).split(QLatin1Char(';'), Qt::SkipEmptyParts)) {
        const int bar = item.indexOf(QLatin1Char('|'));
        out.append({ item.left(bar), item.mid(bar + 1) });
    }
    return out;
}

static bool nhui_has_options(const QString &type) {
    for (const NHUIOptSpec &s : nhui_opts)
        if (type == QLatin1String(s.type))
            return true;
    return false;
}

// Images in the mod's folder, for the image widget and the wallpaper.
static QStringList nhui_images() {
    return QDir(QStringLiteral(NHUI_HOME_DIR)).entryList(
        { QStringLiteral("*.png"), QStringLiteral("*.jpg"), QStringLiteral("*.jpeg"),
          QStringLiteral("*.PNG"), QStringLiteral("*.JPG") }, QDir::Files, QDir::Name);
}

static QImage nhui_thumb(const QString &file, const QSize &box) {
    QImageReader r(QDir::isAbsolutePath(file) ? file : QStringLiteral(NHUI_HOME_DIR "/") + file);
    r.setAutoTransform(true);
    QSize s = r.size();
    if (s.isValid()) {
        s.scale(box * 2, Qt::KeepAspectRatioByExpanding);
        r.setScaledSize(s);
    }
    return r.read();
}

// --- drawing helpers

static QFont nhui_ui_font(qreal px, bool bold = false) {
    QFont f(QStringLiteral("DefaultSansSerif"));
    f.setPixelSize(qMax(8, qRound(px)));
    f.setBold(bold);
    return f;
}

// A pill or rounded button: filled black with white text when on.
static void nhui_button(QPainter &p, const QRectF &r, const QString &text, bool on, qreal s,
                        qreal radius = -1, bool enabled = true) {
    const qreal rad = radius < 0 ? r.height() / 2 : radius;
    const QColor ink = enabled ? Qt::black : QColor(150, 150, 150);
    p.setPen(QPen(ink, on ? 0 : 2 * s));
    p.setBrush(on ? QBrush(Qt::black) : QBrush(Qt::white));
    if (on) p.setPen(Qt::NoPen);
    p.drawRoundedRect(on ? r : r.adjusted(s, s, -s, -s), rad, rad);
    p.setPen(on ? QColor(Qt::white) : ink);
    p.setFont(nhui_ui_font(14 * s, on));
    p.drawText(r, Qt::AlignCenter, text);
}

static void nhui_icon_close(QPainter &p, const QPointF &c, qreal s, const QColor &col = Qt::black) {
    p.setPen(QPen(col, 2.4 * s, Qt::SolidLine, Qt::RoundCap));
    const qreal d = 7 * s;
    p.drawLine(c + QPointF(-d, -d), c + QPointF(d, d));
    p.drawLine(c + QPointF(d, -d), c + QPointF(-d, d));
}

static void nhui_icon_plus(QPainter &p, const QPointF &c, qreal s, qreal d, const QColor &col = Qt::black) {
    p.setPen(QPen(col, 2.6 * s, Qt::SolidLine, Qt::RoundCap));
    p.drawLine(c + QPointF(-d, 0), c + QPointF(d, 0));
    p.drawLine(c + QPointF(0, -d), c + QPointF(0, d));
}

static void nhui_icon_minus(QPainter &p, const QPointF &c, qreal s, qreal d) {
    p.setPen(QPen(Qt::black, 2.6 * s, Qt::SolidLine, Qt::RoundCap));
    p.drawLine(c + QPointF(-d, 0), c + QPointF(d, 0));
}

static void nhui_icon_check(QPainter &p, const QPointF &c, qreal s) {
    p.setPen(QPen(Qt::white, 3 * s, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    QPainterPath path(c + QPointF(-4.5 * s, 0));
    path.lineTo(c + QPointF(-1.2 * s, 3.5 * s));
    path.lineTo(c + QPointF(4.8 * s, -3.5 * s));
    p.setBrush(Qt::NoBrush);
    p.drawPath(path);
}

// A cog: teeth around a ring with a hole.
static void nhui_icon_cog(QPainter &p, const QPointF &c, qreal r, const QColor &col, qreal stroke) {
    QPolygonF teeth;
    const int n = 8;
    for (int i = 0; i < n * 4; i++) {
        const qreal a = (i - 0.5) * M_PI * 2 / (n * 4);
        const qreal rr = (i % 4 < 2) ? r : r * 0.74;
        teeth << c + QPointF(qCos(a) * rr, qSin(a) * rr);
    }
    p.setPen(QPen(col, stroke, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.setBrush(Qt::NoBrush);
    p.drawPolygon(teeth);
    p.drawEllipse(c, r * 0.3, r * 0.3);
}

static void nhui_icon_style(QPainter &p, const QRectF &r, const QColor &col, qreal s) {
    p.setPen(QPen(col, 2 * s));
    p.setBrush(Qt::NoBrush);
    p.drawRoundedRect(r, 4 * s, 4 * s);
    QPainterPath half;
    half.moveTo(r.bottomLeft());
    half.lineTo(r.topRight());
    half.lineTo(r.bottomRight());
    half.closeSubpath();
    p.setClipRect(r);
    p.fillPath(half, col);
    p.setClipping(false);
}

static void nhui_icon_sliders(QPainter &p, const QRectF &r, const QColor &col, qreal s) {
    p.setPen(QPen(col, 2 * s, Qt::SolidLine, Qt::RoundCap));
    const qreal y1 = r.top() + r.height() * 0.28, y2 = r.top() + r.height() * 0.72;
    p.drawLine(QPointF(r.left(), y1), QPointF(r.right(), y1));
    p.drawLine(QPointF(r.left(), y2), QPointF(r.right(), y2));
    p.setBrush(col);
    p.drawEllipse(QPointF(r.left() + r.width() * 0.68, y1), 3 * s, 3 * s);
    p.drawEllipse(QPointF(r.left() + r.width() * 0.3, y2), 3 * s, 3 * s);
}

static void nhui_icon_trash(QPainter &p, const QRectF &r, const QColor &col, qreal s) {
    p.setPen(QPen(col, 2 * s, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.setBrush(Qt::NoBrush);
    const qreal w = r.width(), h = r.height(), x = r.left(), y = r.top();
    p.drawLine(QPointF(x, y + h * 0.2), QPointF(x + w, y + h * 0.2));
    p.drawLine(QPointF(x + w * 0.38, y + h * 0.2), QPointF(x + w * 0.38, y));
    p.drawLine(QPointF(x + w * 0.38, y), QPointF(x + w * 0.62, y));
    p.drawLine(QPointF(x + w * 0.62, y), QPointF(x + w * 0.62, y + h * 0.2));
    QPolygonF can;
    can << QPointF(x + w * 0.12, y + h * 0.2) << QPointF(x + w * 0.2, y + h)
        << QPointF(x + w * 0.8, y + h) << QPointF(x + w * 0.88, y + h * 0.2);
    p.drawPolyline(can);
}

static void nhui_icon_undo(QPainter &p, const QRectF &r, const QColor &col, qreal s) {
    p.setPen(QPen(col, 2.2 * s, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.setBrush(Qt::NoBrush);
    const qreal x = r.left(), y = r.top(), w = r.width(), h = r.height();
    QPainterPath path(QPointF(x + w * 0.3, y + h * 0.15));
    path.lineTo(QPointF(x, y + h * 0.4));
    path.lineTo(QPointF(x + w * 0.3, y + h * 0.65));
    p.drawPath(path);
    QPainterPath arc(QPointF(x, y + h * 0.4));
    arc.lineTo(QPointF(x + w * 0.65, y + h * 0.4));
    arc.cubicTo(QPointF(x + w * 1.05, y + h * 0.4), QPointF(x + w * 1.05, y + h), QPointF(x + w * 0.6, y + h));
    p.drawPath(arc);
}

static void nhui_icon_folder(QPainter &p, const QRectF &r, const QColor &col, qreal s) {
    p.setPen(QPen(col, 2 * s, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.setBrush(Qt::NoBrush);
    const qreal x = r.left(), y = r.top(), w = r.width(), h = r.height();
    QPainterPath path(QPointF(x, y + h * 0.15));
    path.lineTo(x + w * 0.38, y + h * 0.15);
    path.lineTo(x + w * 0.48, y + h * 0.3);
    path.lineTo(x + w, y + h * 0.3);
    path.lineTo(x + w, y + h);
    path.lineTo(x, y + h);
    path.closeSubpath();
    p.drawPath(path);
}

static void nhui_icon_chevron(QPainter &p, const QPointF &c, qreal d, bool left, const QColor &col, qreal s) {
    p.setPen(QPen(col, 2.4 * s, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    const qreal dx = left ? d / 2 : -d / 2;
    QPainterPath path(c + QPointF(dx, -d));
    path.lineTo(c + QPointF(-dx, 0));
    path.lineTo(c + QPointF(dx, d));
    p.setBrush(Qt::NoBrush);
    p.drawPath(path);
}

static void nhui_icon_page(QPainter &p, const QRectF &r, const QColor &col, qreal s) {
    p.setPen(QPen(col, 2 * s));
    p.setBrush(Qt::NoBrush);
    p.drawRoundedRect(r, 2 * s, 2 * s);
    const qreal y = r.top() + r.height() * 0.28;
    p.drawLine(QPointF(r.left(), y), QPointF(r.right(), y));
    p.drawLine(QPointF(r.center().x(), y), QPointF(r.center().x(), r.bottom()));
}

// A light pattern to show widgets on, like a calm wallpaper.
static void nhui_backdrop(QPainter &p, const QRectF &r, qreal radius) {
    QPainterPath clip;
    clip.addRoundedRect(r, radius, radius);
    p.save();
    p.setClipPath(clip);
    p.fillRect(r, QColor(226, 226, 230));
    p.setPen(QPen(QColor(208, 208, 214), 6));
    for (qreal x = r.left() - r.height(); x < r.right(); x += 18)
        p.drawLine(QPointF(x, r.bottom()), QPointF(x + r.height(), r.top()));
    p.restore();
}

// Draws pm scaled to fit r, centred.
static void nhui_draw_fit(QPainter &p, const QRectF &r, const QPixmap &pm) {
    if (pm.isNull())
        return;
    QSizeF sz = pm.size();
    sz.scale(r.size(), Qt::KeepAspectRatio);
    const QRectF t(r.center().x() - sz.width() / 2, r.center().y() - sz.height() / 2, sz.width(), sz.height());
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    p.drawPixmap(t, pm, QRectF(pm.rect()));
}

// --- editor

class NHUIEditor;

// The cog in the status bar.
class NHUICog : public QWidget {
public:
    NHUICog(QWidget *parent, NHUIEditor *ed) : QWidget(parent), ed(ed) {
        setObjectName(QStringLiteral("nhuiCog"));
        setFixedWidth(70);
        setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Expanding);
    }
    void setActive(bool a) { if (a != active) { active = a; update(); } }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        // Status bar icons sit below Nickel's 36 px top padding.
        const QPointF c(width() / 2.0, (36 + height()) / 2.0);
        // Nickel's own gear (from its reading menu), so the cog matches the
        // other status bar icons; its "hit" version is the editing state.
        static const QPixmap normal(QStringLiteral(":/images/reading/settings_gear.png"));
        static const QPixmap hit(QStringLiteral(":/images/reading/settings_gear_hit.png"));
        const QPixmap &pm = active ? hit : normal;
        if (!pm.isNull()) {
            p.setRenderHint(QPainter::SmoothPixmapTransform);
            p.drawPixmap(QRectF(c.x() - 35, c.y() - 35, 70, 70), pm, QRectF(pm.rect()));
            return;
        }
        // Fallback if a firmware drops the image: a thin drawn gear.
        if (active) {
            p.setPen(Qt::NoPen);
            p.setBrush(Qt::black);
            p.drawEllipse(c, 31, 31);
        }
        nhui_icon_cog(p, c, 16, active ? Qt::white : Qt::black, 1.6);
    }
    void mousePressEvent(QMouseEvent *ev) override { ev->accept(); }
    void mouseReleaseEvent(QMouseEvent *ev) override;

private:
    NHUIEditor *ed;
    bool active = false;
};

class NHUIOverlay;
class NHUIEditBar;
class NHUISheet;

class NHUIEditor : public QObject {
public:
    explicit NHUIEditor(NHUIHome *home) : QObject(home), home(home), view(home->view()) {
        view->installEventFilter(this);
    }

    void cogTapped() { if (editing) finish(); else begin(); }

    NHUIHome *home;
    QWidget *view;
    bool editing = false;

    // Selection and the layout, by index into the document's widgets.
    int sel = -1;
    bool resizeArmed = false;

    qreal scale() const { return view->width() / 536.0; }
    QWidget *window() const { return view->window(); }

    QJsonArray widgets() const { return home->doc().value(QStringLiteral("widgets")).toArray(); }
    QJsonObject widgetAt(int i) const { return widgets().at(i).toObject(); }
    QString typeAt(int i) const { return widgetAt(i).value(QStringLiteral("type")).toString(); }
    QRect cellsAt(int i) const {
        const QJsonObject o = widgetAt(i);
        return QRect(o.value(QStringLiteral("x")).toInt(), o.value(QStringLiteral("y")).toInt(),
                     o.value(QStringLiteral("w")).toInt(1), o.value(QStringLiteral("h")).toInt(1));
    }
    bool placed(int i) const { return i >= 0 && i < home->placed().size() && home->placed()[i]; }

    // The widget covering cell, or -1.
    int indexAtCell(const QPoint &cell) const {
        for (int i = 0; i < home->placed().size(); i++)
            if (placed(i) && cellsAt(i).contains(cell))
                return i;
        return -1;
    }

    // Whether cells is inside the grid and free, apart from widget ignore.
    bool fits(const QRect &cells, int ignore) const {
        NHUIGrid *g = home->grid();
        if (!g || cells.left() < 0 || cells.top() < 0 || cells.width() < 1 || cells.height() < 1
            || cells.right() >= g->columns || cells.bottom() >= g->rows)
            return false;
        for (int i = 0; i < home->placed().size(); i++)
            if (i != ignore && placed(i) && cellsAt(i).intersects(cells))
                return false;
        return true;
    }

    // Where a w x h widget can go: covering hint if it can, else the first
    // free spot, shrinking it if nothing that size fits.
    QRect findSpot(int w, int h, const QPoint &hint) const {
        NHUIGrid *g = home->grid();
        if (!g) return QRect();
        for (int ww = qMin(w, g->columns); ww >= 1; ww--) {
            for (int hh = qMin(h, g->rows); hh >= 1; hh--) {
                if (hint.x() >= 0) {
                    for (int dy = 0; dy < hh; dy++)
                        for (int dx = 0; dx < ww; dx++) {
                            const QRect r(hint.x() - dx, hint.y() - dy, ww, hh);
                            if (fits(r, -1)) return r;
                        }
                }
                for (int y = 0; y + hh <= g->rows; y++)
                    for (int x = 0; x + ww <= g->columns; x++)
                        if (fits(QRect(x, y, ww, hh), -1)) return QRect(x, y, ww, hh);
            }
        }
        return QRect();
    }

    // --- changes

    void pushUndo() { undo.append(home->doc()); }

    void rebuild(const QJsonObject &d) {
        home->build(d);
        raiseUi();
    }

    void commit(const QJsonObject &d) {
        pushUndo();
        rebuild(d);
        updateUi();
    }

    void setWidget(int i, const QJsonObject &o) {
        QJsonObject d = home->doc();
        QJsonArray ws = d.value(QStringLiteral("widgets")).toArray();
        if (i < 0 || i >= ws.size()) return;
        ws[i] = o;
        d[QStringLiteral("widgets")] = ws;
        commit(d);
    }

    void moveTo(const QRect &cells) {
        if (sel < 0 || !fits(cells, sel) || cells == cellsAt(sel))
            return;
        pushUndo();
        home->setCells(sel, cells);
        resizeArmed = false;
        updateUi();
    }

    // Move the selection so that it covers cell, starting there if it can.
    void moveToCell(const QPoint &cell) {
        if (sel < 0) return;
        const QRect r = cellsAt(sel);
        for (int dy = 0; dy < r.height(); dy++)
            for (int dx = 0; dx < r.width(); dx++) {
                const QRect t(cell.x() - dx, cell.y() - dy, r.width(), r.height());
                if (fits(t, sel)) { moveTo(t); return; }
            }
    }

    QRect resizedTo(const QPoint &corner) const {
        const QRect r = cellsAt(sel);
        return QRect(r.topLeft(), QSize(qMax(1, corner.x() - r.left() + 1), qMax(1, corner.y() - r.top() + 1)));
    }

    void removeSelected() {
        if (sel < 0) return;
        QJsonObject d = home->doc();
        QJsonArray ws = d.value(QStringLiteral("widgets")).toArray();
        ws.removeAt(sel);
        d[QStringLiteral("widgets")] = ws;
        sel = -1;
        resizeArmed = false;
        commit(d);
    }

    void addType(const QString &type, const QPoint &hint) {
        const NHUIKind *k = nhui_kind(type);
        if (!k) return;
        const QRect spot = findSpot(k->w, k->h, hint);
        if (!spot.isValid()) {
            nh_log("editor: no room for %s", k->type);
            return;
        }
        QJsonObject o{{ QStringLiteral("type"), type },
                      { QStringLiteral("x"), spot.x() }, { QStringLiteral("y"), spot.y() },
                      { QStringLiteral("w"), spot.width() }, { QStringLiteral("h"), spot.height() }};
        if (type == QLatin1String("image")) {
            for (const QString &f : nhui_images())
                if (!f.startsWith(QLatin1String("wallpaper"))) { o[QStringLiteral("file")] = f; break; }
        } else if (type == QLatin1String("label")) {
            o[QStringLiteral("text")] = QStringLiteral("Home");
        }
        QJsonObject d = home->doc();
        QJsonArray ws = d.value(QStringLiteral("widgets")).toArray();
        ws.append(o);
        d[QStringLiteral("widgets")] = ws;
        commit(d);
        sel = ws.size() - 1;
        updateUi();
    }

    void setGrid(int cols, int rows) {
        NHUIGrid *g = home->grid();
        const int oc = g ? g->columns : 4, orow = g ? g->rows : 6;
        if (oc == cols && orow == rows) return;
        QJsonObject d = home->doc();
        const QJsonArray ws = d.value(QStringLiteral("widgets")).toArray();
        QVector<bool> used(cols * rows, false);
        auto free = [&](const QRect &r) {
            if (r.left() < 0 || r.top() < 0 || r.right() >= cols || r.bottom() >= rows) return false;
            for (int y = r.top(); y <= r.bottom(); y++)
                for (int x = r.left(); x <= r.right(); x++)
                    if (used[y * cols + x]) return false;
            return true;
        };
        QJsonArray out;
        int dropped = 0;
        for (const QJsonValue &v : ws) {
            QJsonObject o = v.toObject();
            const QRect c(o.value(QStringLiteral("x")).toInt(), o.value(QStringLiteral("y")).toInt(),
                          o.value(QStringLiteral("w")).toInt(1), o.value(QStringLiteral("h")).toInt(1));
            const int w = qBound(1, qRound(c.width() * qreal(cols) / oc), cols);
            const int h = qBound(1, qRound(c.height() * qreal(rows) / orow), rows);
            const int x = qBound(0, qRound(c.x() * qreal(cols) / oc), cols - w);
            const int y = qBound(0, qRound(c.y() * qreal(rows) / orow), rows - h);
            QRect r(x, y, w, h);
            if (!free(r)) {
                // Nearest free spot, then smaller sizes.
                r = QRect();
                for (int ww = w; ww >= 1 && !r.isValid(); ww--)
                    for (int hh = h; hh >= 1 && !r.isValid(); hh--)
                        for (int yy = 0; yy + hh <= rows && !r.isValid(); yy++)
                            for (int xx = 0; xx + ww <= cols && !r.isValid(); xx++)
                                if (free(QRect(xx, yy, ww, hh))) r = QRect(xx, yy, ww, hh);
            }
            if (!r.isValid()) { dropped++; continue; }
            for (int yy = r.top(); yy <= r.bottom(); yy++)
                for (int xx = r.left(); xx <= r.right(); xx++)
                    used[yy * cols + xx] = true;
            o[QStringLiteral("x")] = r.x(); o[QStringLiteral("y")] = r.y();
            o[QStringLiteral("w")] = r.width(); o[QStringLiteral("h")] = r.height();
            out.append(o);
        }
        d[QStringLiteral("columns")] = cols;
        d[QStringLiteral("rows")] = rows;
        d[QStringLiteral("widgets")] = out;
        sel = -1;
        resizeArmed = false;
        commit(d);
        nh_log("editor: grid %dx%d -> %dx%d (%d widgets did not fit)", oc, orow, cols, rows, dropped);
    }

    void undoLast() {
        if (undo.isEmpty()) return;
        const QJsonObject d = undo.takeLast();
        if (sel >= d.value(QStringLiteral("widgets")).toArray().size())
            sel = -1;
        resizeArmed = false;
        rebuild(d);
        updateUi();
    }

    bool canUndo() const { return !undo.isEmpty(); }

    // --- session

    void begin();
    void finish();
    void openSheet(int kind, const QPoint &hint = QPoint(-1, -1));
    void closeSheet();
    bool sheetOpen() const;
    void updateUi();
    void raiseUi();
    QList<QWidget*> uiWidgets() const;

protected:
    bool eventFilter(QObject *obj, QEvent *ev) override;

private:
    void ensureCogs();
    void showCogs(bool shown);

    QList<QPointer<NHUICog>> cogs;
    QPointer<QWidget> watchedWindow;
    NHUIOverlay *overlay = nullptr;
    NHUIEditBar *bar = nullptr;
    QPointer<NHUISheet> sheet;
    QList<QJsonObject> undo;
    QJsonObject original;
    QByteArray originalConfig;
    bool wasClassic = false;

    friend class NHUIOverlay;
};

void NHUICog::mouseReleaseEvent(QMouseEvent *ev) {
    ev->accept();
    if (rect().contains(ev->position().toPoint()))
        QTimer::singleShot(0, ed, [e = ed] { e->cogTapped(); });
}

// --- the overlay over Home

class NHUIOverlay : public QWidget {
public:
    explicit NHUIOverlay(NHUIEditor *ed) : QWidget(ed->view), ed(ed) {
        setObjectName(QStringLiteral("nhuiEditOverlay"));
        setGeometry(ed->view->rect());
        ed->view->installEventFilter(this);
        raise();
        show();
    }

protected:
    enum Hit { HitNone, HitTool, HitHandle, HitCell };
    struct Tool { QRectF r; int id; };
    enum { ToolStyle, ToolOptions, ToolRemove };

    bool eventFilter(QObject *obj, QEvent *ev) override {
        if (obj == ed->view && ev->type() == QEvent::Resize)
            setGeometry(ed->view->rect());
        return false;
    }

    // Grid rectangles in our coordinates.
    QRectF mapCells(const QRect &cells) const {
        NHUIGrid *g = ed->home->grid();
        const QRect r = g->geometryOf(cells);
        return QRectF(g->mapTo(ed->view, r.topLeft()), r.size());
    }

    QRectF selectionRect() const {
        return mapCells(ed->cellsAt(ed->sel)).adjusted(-6 * s(), -6 * s(), 6 * s(), 6 * s());
    }

    QPointF handleCenter() const { return selectionRect().bottomRight() - QPointF(1 * s(), 1 * s()); }

    // The selection's actions live in the edit bar (a toolbar over Home
    // would cover the cells you want to tap); kept for a floating variant.
    QList<Tool> tools() const {
        QList<Tool> out;
        if (ed->sel < 0 || !floatingTools) return out;
        const bool stock = ed->typeAt(ed->sel).startsWith(QLatin1String("nickel:"));
        QList<int> ids;
        if (!stock) ids << ToolStyle;
        if (!stock && nhui_has_options(ed->typeAt(ed->sel))) ids << ToolOptions;
        ids << ToolRemove;
        const qreal b = 46 * s(), pad = 4 * s();
        const qreal w = ids.size() * b + 2 * pad, h = b + 2 * pad;
        const QRectF sr = selectionRect();
        qreal y = sr.top() - h - 8 * s();
        if (y < 60 * s()) y = sr.bottom() + 8 * s(); // no room under the status bar
        const qreal x = qBound(4 * s(), sr.center().x() - w / 2, width() - w - 4 * s());
        for (int i = 0; i < ids.size(); i++)
            out.append({ QRectF(x + pad + i * b, y + pad, b, b), ids[i] });
        return out;
    }

    qreal s() const { return ed->scale(); }

    void paintEvent(QPaintEvent*) override {
        NHUIGrid *g = ed->home->grid();
        if (!g) return;
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);

        // Free cells.
        QPen dash(QColor(70, 70, 76), 1.5 * s(), Qt::CustomDashLine);
        dash.setDashPattern({ 4, 3 });
        for (int y = 0; y < g->rows; y++)
            for (int x = 0; x < g->columns; x++) {
                const QPoint c(x, y);
                if (ed->indexAtCell(c) >= 0 && !(dragging && dragMove && ed->cellsAt(ed->sel).contains(c)))
                    continue;
                const QRectF r = mapCells(QRect(x, y, 1, 1));
                p.setPen(dash);
                p.setBrush(QColor(255, 255, 255, 110));
                p.drawRoundedRect(r, 10 * s(), 10 * s());
            }

        // Widgets Nickel has hidden for now (an empty dynamic slot): mark
        // their place so they can still be found and moved.
        for (int i = 0; i < ed->home->placed().size(); i++) {
            QWidget *w = ed->home->placed()[i];
            // Nickel's tiles can be blank at times; outline them so they
            // can still be found.
            if (w && !w->isHidden() && ed->typeAt(i).startsWith(QLatin1String("nickel:"))) {
                p.setPen(QPen(QColor(70, 70, 76), 1.5 * s(), Qt::DotLine));
                p.setBrush(Qt::NoBrush);
                p.drawRoundedRect(mapCells(ed->cellsAt(i)), 12 * s(), 12 * s());
            }
            if (w && w->isHidden()) {
                const QRectF r = mapCells(ed->cellsAt(i));
                p.setPen(QPen(Qt::black, 1.5 * s(), Qt::DotLine));
                p.setBrush(QColor(255, 255, 255, 160));
                p.drawRoundedRect(r, 12 * s(), 12 * s());
                p.setPen(Qt::black);
                p.setFont(nhui_ui_font(13 * s()));
                p.drawText(r, Qt::AlignCenter, QStringLiteral("Empty for now"));
            }
        }

        if (ed->sel < 0 || !ed->placed(ed->sel))
            return;

        // While dragging, fade the widget and show where it would land.
        if (dragging) {
            p.fillRect(mapCells(ed->cellsAt(ed->sel)), QColor(255, 255, 255, 150));
            if (targetValid) {
                const QRectF t = mapCells(target);
                p.setPen(QPen(Qt::black, 3 * s()));
                p.setBrush(QBrush(QColor(17, 17, 17, 70), Qt::BDiagPattern));
                p.drawRoundedRect(t, 12 * s(), 12 * s());
            }
            return;
        }

        const QRectF sr = selectionRect();
        p.setPen(QPen(Qt::black, 3 * s()));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(sr, 16 * s(), 16 * s());

        // Size, then the handle on the corner.
        const QRect cells = ed->cellsAt(ed->sel);
        const QString size = QStringLiteral("%1 \u00d7 %2").arg(cells.width()).arg(cells.height());
        p.setFont(nhui_ui_font(11 * s(), true));
        const qreal bw = p.fontMetrics().horizontalAdvance(size) + 18 * s(), bh = 22 * s();
        const QRectF badge(sr.right() - 28 * s() - bw, sr.bottom() - bh / 2, bw, bh);
        p.setPen(QPen(Qt::black, 1.5 * s()));
        p.setBrush(Qt::white);
        p.drawRoundedRect(badge, bh / 2, bh / 2);
        p.setPen(Qt::black);
        p.drawText(badge, Qt::AlignCenter, size);

        const QPointF hc = handleCenter();
        p.setPen(QPen(ed->resizeArmed ? Qt::black : Qt::white, 2 * s()));
        p.setBrush(ed->resizeArmed ? Qt::white : Qt::black);
        p.drawEllipse(hc, 15 * s(), 15 * s());
        const QColor arrow = ed->resizeArmed ? Qt::black : Qt::white;
        p.setPen(QPen(arrow, 2.4 * s(), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawLine(hc + QPointF(-5 * s(), 5 * s()), hc + QPointF(5 * s(), -5 * s()));
        QPainterPath head(hc + QPointF(-1 * s(), -5 * s()));
        head.lineTo(hc + QPointF(5 * s(), -5 * s()));
        head.lineTo(hc + QPointF(5 * s(), 1 * s()));
        p.setBrush(Qt::NoBrush);
        p.drawPath(head);

        // The toolbar.
        const QList<Tool> ts = tools();
        if (!ts.isEmpty()) {
            const QRectF bar = ts.first().r.united(ts.last().r).adjusted(-4 * s(), -4 * s(), 4 * s(), 4 * s());
            p.setPen(Qt::NoPen);
            p.setBrush(Qt::black);
            p.drawRoundedRect(bar, bar.height() / 2, bar.height() / 2);
            for (const Tool &t : ts) {
                const QRectF icon(t.r.center().x() - 10 * s(), t.r.center().y() - 10 * s(), 20 * s(), 20 * s());
                if (t.id == ToolStyle)        nhui_icon_style(p, icon.adjusted(1 * s(), 1 * s(), -1 * s(), -1 * s()), Qt::white, s());
                else if (t.id == ToolOptions) nhui_icon_sliders(p, icon, Qt::white, s());
                else                          nhui_icon_trash(p, icon.adjusted(2 * s(), 1 * s(), -2 * s(), -1 * s()), Qt::white, s());
            }
        }
    }

    Hit hitAt(const QPointF &pt, int &tool, QPoint &cell) const {
        for (const Tool &t : tools())
            if (t.r.adjusted(-2 * s(), -2 * s(), 2 * s(), 2 * s()).contains(pt)) { tool = t.id; return HitTool; }
        if (ed->sel >= 0 && ed->placed(ed->sel)) {
            const QPointF d = pt - handleCenter();
            if (d.x() * d.x() + d.y() * d.y() <= 28 * s() * 28 * s())
                return HitHandle;
        }
        NHUIGrid *g = ed->home->grid();
        const QPoint gp = g->mapFrom(ed->view, pt.toPoint());
        if (!g->rect().adjusted(-g->gap, -g->gap, g->gap, g->gap).contains(gp))
            return HitNone;
        cell = g->cellAt(gp);
        return HitCell;
    }

    void mousePressEvent(QMouseEvent *ev) override {
        ev->accept();
        pressPos = ev->position();
        pressHit = hitAt(pressPos, pressTool, pressCell);
        dragging = false;
        dragMove = pressHit == HitCell && ed->sel >= 0 && ed->indexAtCell(pressCell) == ed->sel;
    }

    void mouseMoveEvent(QMouseEvent *ev) override {
        ev->accept();
        if (ed->sheetOpen() || ed->sel < 0 || !(dragMove || pressHit == HitHandle))
            return;
        const QPointF d = ev->position() - pressPos;
        if (!dragging && qAbs(d.x()) + qAbs(d.y()) < 24 * s())
            return;
        NHUIGrid *g = ed->home->grid();
        const QPoint cell = g->cellAt(g->mapFrom(ed->view, ev->position().toPoint()));
        QRect t;
        if (dragMove) {
            const QRect r = ed->cellsAt(ed->sel);
            t = r.translated(cell - pressCell);
            t.moveLeft(qBound(0, t.left(), g->columns - r.width()));
            t.moveTop(qBound(0, t.top(), g->rows - r.height()));
        } else {
            t = ed->resizedTo(cell);
        }
        // Redraw only when the target cell changes.
        if (!dragging || t != target) {
            dragging = true;
            target = t;
            targetValid = ed->fits(t, ed->sel);
            update();
        }
    }

    void mouseReleaseEvent(QMouseEvent *ev) override {
        ev->accept();
        if (dragging) {
            dragging = false;
            if (targetValid)
                ed->moveTo(target);
            update();
            return;
        }
        if (ed->sheetOpen()) {
            ed->closeSheet();
            return;
        }
        int tool = -1;
        QPoint cell;
        const Hit hit = hitAt(ev->position(), tool, cell);
        if (hit != pressHit)
            return;
        switch (hit) {
        case HitTool:
            if (tool == ToolStyle)        ed->openSheet(1);
            else if (tool == ToolOptions) ed->openSheet(2);
            else                          ed->removeSelected();
            break;
        case HitHandle:
            ed->resizeArmed = !ed->resizeArmed;
            update();
            break;
        case HitCell: {
            const int at = ed->indexAtCell(cell);
            if (ed->resizeArmed && ed->sel >= 0) {
                ed->moveTo(ed->resizedTo(cell));
                ed->resizeArmed = false;
                update();
            } else if (at >= 0) {
                ed->sel = at == ed->sel ? -1 : at;
                ed->resizeArmed = false;
                ed->updateUi();
            } else if (ed->sel >= 0) {
                ed->moveToCell(cell);
            } else {
                ed->openSheet(0, cell);
            }
            break;
        }
        case HitNone:
            if (ed->sel >= 0) {
                ed->sel = -1;
                ed->resizeArmed = false;
                ed->updateUi();
            }
            break;
        }
    }

private:
    static constexpr bool floatingTools = false;
    NHUIEditor *ed;
    QPointF pressPos;
    Hit pressHit = HitNone;
    int pressTool = -1;
    QPoint pressCell;
    bool dragging = false, dragMove = false, targetValid = false;
    QRect target;
};

// --- the bar over the tab bar

class NHUIEditBar : public QWidget {
public:
    explicit NHUIEditBar(NHUIEditor *ed) : QWidget(ed->window()), ed(ed) {
        setObjectName(QStringLiteral("nhuiEditBar"));
        place();
        raise();
        show();
    }

    // Over Nickel's tab bar (MainNavView), or the bottom of the window.
    // Borrows the tab labels' font so the bar reads as part of Nickel.
    void place() {
        QWidget *win = ed->window();
        QRect r(0, win->height() - qRound(53 * ed->scale()), win->width(), qRound(53 * ed->scale()));
        for (QWidget *w : win->findChildren<QWidget*>()) {
            if (qstrcmp(w->metaObject()->className(), "MainNavView") == 0 && w->isVisible()) {
                r = QRect(w->mapTo(win, QPoint(0, 0)), w->size());
                for (QLabel *l : w->findChildren<QLabel*>()) {
                    if (!l->text().isEmpty()) {
                        navFont = l->font();
                        haveNavFont = true;
                        break;
                    }
                }
                break;
            }
        }
        setGeometry(r);
    }

protected:
    enum { BtnAdd, BtnPage, BtnUndo, BtnDone, BtnStyle, BtnOptions, BtnRemove, BtnLook };

    bool enabled(int b) const {
        if (b == BtnUndo) return ed->canUndo();
        if (ed->sel < 0) return true;
        const QString type = ed->typeAt(ed->sel);
        if (b == BtnStyle)   return !type.startsWith(QLatin1String("nickel:"));
        if (b == BtnOptions) return nhui_has_options(type);
        return true;
    }

    // Equal columns like Nickel's tabs; with a widget selected the bar acts
    // on it.
    QList<QPair<QRectF, int>> buttons() const {
        QList<int> ids;
        if (ed->sel >= 0) ids = { BtnStyle, BtnOptions, BtnRemove, BtnUndo, BtnDone };
        else              ids = { BtnAdd, BtnPage, BtnLook, BtnUndo, BtnDone };
        QList<QPair<QRectF, int>> out;
        const qreal w = qreal(width()) / ids.size();
        for (int i = 0; i < ids.size(); i++)
            out.append({ QRectF(i * w, 0, w, height()), ids[i] });
        return out;
    }

    static QString label(int b) {
        switch (b) {
        case BtnAdd:     return QStringLiteral("Add");
        case BtnPage:    return QStringLiteral("Page");
        case BtnUndo:    return QStringLiteral("Undo");
        case BtnDone:    return QStringLiteral("Done");
        case BtnStyle:   return QStringLiteral("Style");
        case BtnOptions: return QStringLiteral("Options");
        case BtnLook:    return QStringLiteral("Look");
        default:         return QStringLiteral("Remove");
        }
    }

    void paintEvent(QPaintEvent*) override {
        const qreal s = ed->scale();
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.fillRect(rect(), Qt::white);
        // Nickel's hairline over the tabs.
        p.fillRect(QRectF(0, 0, width(), qMax<qreal>(1, s)), QColor(185, 185, 185));

        QFont f = haveNavFont ? navFont : nhui_ui_font(13 * s);
        const qreal h = height();
        // Thin strokes, like Nickel's tab icons.
        // Helpers draw ~2k px lines; k = 0.6 s gives Nickel's ~2.4 px.
        const qreal stroke = 0.6 * s;
        for (const auto &b : buttons()) {
            const QRectF r = b.first;
            const bool on = enabled(b.second);
            const bool done = b.second == BtnDone;
            const QColor ink = !on ? QColor(175, 175, 175) : done ? nhui_accent() : QColor(Qt::black);
            const qreal is = 20 * s;
            const QRectF icon(r.center().x() - is / 2, h * 0.34 - is / 2, is, is);
            switch (b.second) {
            case BtnAdd:     nhui_icon_plus(p, icon.center(), stroke * 0.8, is * 0.45, ink); break;
            case BtnPage:    nhui_icon_page(p, icon.adjusted(2 * s, 1 * s, -2 * s, -1 * s), ink, stroke); break;
            case BtnUndo:    nhui_icon_undo(p, icon.adjusted(0, 1 * s, 0, -1 * s), ink, stroke * 0.9); break;
            case BtnStyle:   nhui_icon_style(p, icon.adjusted(1.5 * s, 1.5 * s, -1.5 * s, -1.5 * s), ink, stroke); break;
            case BtnOptions: nhui_icon_sliders(p, icon.adjusted(0, 1 * s, 0, -1 * s), ink, stroke); break;
            case BtnRemove:  nhui_icon_trash(p, icon.adjusted(2.5 * s, 0.5 * s, -2.5 * s, -0.5 * s), ink, stroke); break;
            case BtnLook: {
                // "Aa", in the thin weight of the other icons.
                QFont af = f;
                af.setPixelSize(qRound(17 * s));
                af.setBold(false);
                p.setFont(af);
                p.setPen(ink);
                p.drawText(icon.adjusted(-8 * s, 0, 8 * s, 0), Qt::AlignCenter, QStringLiteral("Aa"));
                break;
            }
            case BtnDone: {
                p.setPen(QPen(ink, 2.2 * stroke, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
                p.setBrush(Qt::NoBrush);
                QPainterPath tick(QPointF(icon.left() + is * 0.12, icon.top() + is * 0.52));
                tick.lineTo(icon.left() + is * 0.40, icon.top() + is * 0.80);
                tick.lineTo(icon.left() + is * 0.90, icon.top() + is * 0.22);
                p.drawPath(tick);
                break;
            }
            }
            QFont lf = f;
            lf.setBold(done);
            p.setFont(lf);
            p.setPen(ink);
            p.drawText(QRectF(r.left(), h * 0.56, r.width(), h * 0.34), Qt::AlignHCenter | Qt::AlignVCenter, label(b.second));
        }
    }

    void mousePressEvent(QMouseEvent *ev) override { ev->accept(); }
    void mouseReleaseEvent(QMouseEvent *ev) override {
        ev->accept();
        for (const auto &b : buttons()) {
            if (!b.first.contains(ev->position()))
                continue;
            if (!enabled(b.second))
                return;
            if (b.second != BtnUndo && ed->sheetOpen())
                ed->closeSheet();
            switch (b.second) {
            case BtnAdd:     ed->openSheet(0); break;
            case BtnPage:    ed->openSheet(3); break;
            case BtnLook:    ed->openSheet(4); break;
            case BtnStyle:   ed->openSheet(1); break;
            case BtnOptions: ed->openSheet(2); break;
            case BtnRemove:  ed->removeSelected(); break;
            case BtnUndo: ed->undoLast(); break;
            case BtnDone: QTimer::singleShot(0, ed, [e = ed] { e->finish(); }); break;
            }
            return;
        }
    }

private:
    NHUIEditor *ed;
    QFont navFont;
    bool haveNavFont = false;
};

// --- sheets

// A panel over the bottom of the screen with a close button. Subclasses draw
// their body and register tap targets with hit() while painting.
class NHUISheet : public QWidget {
public:
    NHUISheet(NHUIEditor *ed, qreal height) : QWidget(ed->window()), ed(ed) {
        setObjectName(QStringLiteral("nhuiSheet"));
        const QWidget *win = ed->window();
        const int h = qMin(qRound(height * s()), win->height() - qRound(120 * s()));
        setGeometry(0, win->height() - h, win->width(), h);
    }
    qreal s() const { return ed->scale(); }
    void open() { raise(); show(); }
    void setHeight(qreal h) {
        const QWidget *win = ed->window();
        const int px = qMin(qRound(h * s()), win->height() - qRound(120 * s()));
        setGeometry(0, win->height() - px, win->width(), px);
        update();
    }

protected:
    virtual void paintBody(QPainter &p, const QRectF &body) = 0;
    virtual void tapped(int id) = 0;
    // Extra header content, left of the close button.
    virtual void paintHeader(QPainter &, const QRectF &) {}

    void hit(const QRectF &r, int id) { hits.append({ r, id }); }

    void paintEvent(QPaintEvent*) override {
        hits.clear();
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const qreal rad = 20 * s();
        QPainterPath shape;
        shape.addRoundedRect(QRectF(0, 0, width(), height() + rad), rad, rad);
        p.fillPath(shape, Qt::white);
        p.setPen(QPen(Qt::black, 2 * s()));
        p.setBrush(Qt::NoBrush);
        p.drawPath(shape);

        // Grab bar, close button.
        p.setPen(Qt::NoPen);
        p.setBrush(Qt::black);
        p.drawRoundedRect(QRectF(width() / 2.0 - 22 * s(), 10 * s(), 44 * s(), 4 * s()), 2 * s(), 2 * s());
        const QRectF close(width() - 22 * s() - 44 * s(), 18 * s(), 44 * s(), 44 * s());
        nhui_icon_close(p, close.center(), s());
        hit(close, -1);
        paintHeader(p, QRectF(22 * s(), 18 * s(), close.left() - 32 * s(), 44 * s()));
        paintBody(p, QRectF(22 * s(), 74 * s(), width() - 44 * s(), height() - 90 * s()));
    }

    void mousePressEvent(QMouseEvent *ev) override { ev->accept(); }
    void mouseReleaseEvent(QMouseEvent *ev) override {
        ev->accept();
        for (const auto &h : hits) {
            if (!h.first.adjusted(-4, -4, 4, 4).contains(ev->position()))
                continue;
            const int id = h.second;
            QPointer<NHUISheet> self = this;
            QTimer::singleShot(0, ed, [self, id] {
                if (!self) return;
                if (id == -1) self->ed->closeSheet();
                else self->tapped(id);
            });
            return;
        }
    }

    NHUIEditor *ed;
    QList<QPair<QRectF, int>> hits;
};

// Renders a widget of the mod with options o at size, for previews.
static QPixmap nhui_render(QWidget *host, const QJsonObject &o, const QSize &size, NHUIData &data) {
    NHUIWidget *w = nhui_create_widget(o.value(QStringLiteral("type")).toString(), o, host);
    if (!w) return QPixmap();
    w->hide();
    w->resize(size);
    if (data.isOpen()) w->refresh(data);
    // Render without the window background, so bare looks stay see-through.
    QPixmap pm(size);
    pm.fill(Qt::transparent);
    w->render(&pm, QPoint(), QRegion(), QWidget::DrawChildren);
    delete w;
    return pm;
}

// Add: every widget, as it would look, by group.
class NHUIAddSheet : public NHUISheet {
public:
    NHUIAddSheet(NHUIEditor *ed, const QPoint &hint) : NHUISheet(ed, 500), hint(hint) { setGroup(NHUI_READING); }

protected:
    void setGroup(int g) {
        group = g;
        items.clear();
        NHUIData data;
        NHUIGrid *grid = ed->home->grid();
        for (const NHUIKind &k : nhui_kinds) {
            if (k.group != g) continue;
            const QString type = QLatin1String(k.type);
            QPixmap pm;
            const QSize size = grid->geometryOf(QRect(0, 0, k.w, k.h)).size();
            if (g == NHUI_NICKEL) {
                QWidget *tile = ed->home->stockTile(type);
                // Only tiles not on Home already, and not empty for now.
                if (!tile || tile->parentWidget() == grid || !ed->home->stockShown(tile))
                    continue;
                if (tile->width() < 50 || tile->height() < 50)
                    tile->resize(size);
                pm = tile->grab();
            } else {
                pm = nhui_render(this, QJsonObject{{ QStringLiteral("type"), type },
                                                   { QStringLiteral("text"), QStringLiteral("Home") }}, size, data);
            }
            items.append({ type, QString::fromUtf8(k.label), pm });
        }
        update();
    }

    void paintHeader(QPainter &p, const QRectF &r) override {
        qreal x = r.left();
        p.setFont(nhui_ui_font(13 * s()));
        for (int g = 0; g < NHUI_GROUPS; g++) {
            const QString name = QString::fromUtf8(nhui_group_names[g]);
            const qreal w = QFontMetrics(nhui_ui_font(13 * s(), true)).horizontalAdvance(name) + 28 * s();
            const QRectF chip(x, r.top() + 5 * s(), w, 34 * s());
            nhui_button(p, chip, name, g == group, s() * 13 / 14.0);
            hit(chip, 1000 + g);
            x += w + 8 * s();
        }
    }

    void paintBody(QPainter &p, const QRectF &body) override {
        const qreal gap = 14 * s(), cw = (body.width() - 2 * gap) / 3, ch = 88 * s(), label = 20 * s();
        if (items.isEmpty()) {
            p.setPen(Qt::black);
            p.setFont(nhui_ui_font(14 * s()));
            p.drawText(body.adjusted(0, 20 * s(), 0, 0), Qt::AlignHCenter | Qt::AlignTop,
                       QStringLiteral("All of Nickel's tiles are on Home"));
            return;
        }
        for (int i = 0; i < items.size(); i++) {
            const QRectF cell(body.left() + (i % 3) * (cw + gap), body.top() + (i / 3) * (ch + label + gap), cw, ch);
            nhui_backdrop(p, cell, 10 * s());
            nhui_draw_fit(p, cell.adjusted(8 * s(), 8 * s(), -8 * s(), -8 * s()), items[i].pm);
            p.setPen(QPen(Qt::black, 1.5 * s()));
            p.setBrush(Qt::NoBrush);
            p.drawRoundedRect(cell, 10 * s(), 10 * s());
            p.setPen(Qt::black);
            p.setFont(nhui_ui_font(12 * s()));
            p.drawText(QRectF(cell.left(), cell.bottom() + 2 * s(), cw, label), Qt::AlignCenter, items[i].label);
            hit(cell.adjusted(0, 0, 0, label), i);
        }
    }

    void tapped(int id) override {
        if (id >= 1000) { setGroup(id - 1000); return; }
        if (id < 0 || id >= items.size()) return;
        const QString type = items[id].type;
        NHUIEditor *e = ed;
        const QPoint h = hint;
        e->closeSheet(); // deletes this
        e->addType(type, h);
    }

private:
    struct Item { QString type, label; QPixmap pm; };
    QList<Item> items;
    int group = NHUI_READING;
    QPoint hint;
};

// Style: the selected widget in each look.
class NHUIStyleSheet : public NHUISheet {
public:
    explicit NHUIStyleSheet(NHUIEditor *ed) : NHUISheet(ed, 268 + variantRows(ed) * 96) { render(); }

protected:
    static int variantRows(NHUIEditor *ed) {
        const int n = ed->sel < 0 ? 0 : nhui_variants(ed->typeAt(ed->sel)).size();
        return (n + 2) / 3;
    }

    void render() {
        previews.clear();
        vpreviews.clear();
        if (ed->sel < 0) return;
        NHUIData data;
        const QSize size = ed->home->grid()->geometryOf(ed->cellsAt(ed->sel)).size();
        variants = nhui_variants(ed->typeAt(ed->sel));
        for (const NHUIVariant &v : variants) {
            QJsonObject o = ed->widgetAt(ed->sel);
            if (*v.value) o[QStringLiteral("variant")] = QLatin1String(v.value);
            else o.remove(QStringLiteral("variant"));
            vpreviews.append(nhui_render(this, o, size, data));
        }
        for (const auto &st : nhui_styles) {
            QJsonObject o = ed->widgetAt(ed->sel);
            o[QStringLiteral("style")] = QLatin1String(st.value);
            previews.append(nhui_render(this, o, size, data));
        }
    }

    // One cell of the sheet: a preview, its label, a check when chosen.
    void paintChoice(QPainter &p, const QRectF &cell, qreal cw, qreal label, const QPixmap &pm, const QString &text, bool on, int id) {
        nhui_backdrop(p, cell, 10 * s());
        nhui_draw_fit(p, cell.adjusted(7 * s(), 7 * s(), -7 * s(), -7 * s()), pm);
        if (on) {
            p.setPen(QPen(Qt::black, 3 * s()));
            p.setBrush(Qt::NoBrush);
            p.drawRoundedRect(cell.adjusted(-3 * s(), -3 * s(), 3 * s(), 3 * s()), 12 * s(), 12 * s());
            const QPointF c = cell.topRight() + QPointF(-2 * s(), 2 * s());
            p.setPen(QPen(Qt::white, 2 * s()));
            p.setBrush(Qt::black);
            p.drawEllipse(c, 11 * s(), 11 * s());
            nhui_icon_check(p, c, s() * 0.9);
        }
        p.setPen(Qt::black);
        p.setFont(nhui_ui_font(12 * s(), on));
        p.drawText(QRectF(cell.left(), cell.bottom() + 2 * s(), cw, label), Qt::AlignCenter, text);
        hit(cell.adjusted(0, 0, 0, label), id);
    }

    QString current() const {
        const QJsonObject o = ed->widgetAt(ed->sel);
        if (o.contains(QStringLiteral("style")))
            return o.value(QStringLiteral("style")).toString();
        const NHUIKind *k = nhui_kind(o.value(QStringLiteral("type")).toString());
        return k && k->style ? QLatin1String(k->style) : QStringLiteral("card");
    }

    void paintBody(QPainter &p, const QRectF &full) override {
        const qreal gap = 14 * s(), cw = (full.width() - 2 * gap) / 3, ch = 66 * s(), label = 20 * s();
        // The widget's own variants first, then the looks.
        const QString curV = ed->widgetAt(ed->sel).value(QStringLiteral("variant")).toString();
        for (int i = 0; i < vpreviews.size(); i++) {
            const QRectF cell(full.left() + (i % 3) * (cw + gap), full.top() - 8 * s() + (i / 3) * (ch + label + 10 * s()), cw, ch);
            paintChoice(p, cell, cw, label, vpreviews[i], QLatin1String(variants[i].label),
                        curV == QLatin1String(variants[i].value), 100 + i);
        }
        QRectF body = full.adjusted(0, ((vpreviews.size() + 2) / 3) * 96 * s(), 0, 0);
        if (!vpreviews.isEmpty()) {
            p.setPen(QPen(QColor(185, 185, 185), 1));
            p.drawLine(QPointF(body.left(), body.top() - 14 * s()), QPointF(body.right(), body.top() - 14 * s()));
        }
        const QString cur = current();
        for (int i = 0; i < previews.size(); i++) {
            const QRectF cell(body.left() + (i % 3) * (cw + gap), body.top() - 8 * s() + (i / 3) * (ch + label + 10 * s()), cw, ch);
            nhui_backdrop(p, cell, 10 * s());
            nhui_draw_fit(p, cell.adjusted(7 * s(), 7 * s(), -7 * s(), -7 * s()), previews[i]);
            const bool on = cur == QLatin1String(nhui_styles[i].value);
            if (on) {
                p.setPen(QPen(Qt::black, 3 * s()));
                p.setBrush(Qt::NoBrush);
                p.drawRoundedRect(cell.adjusted(-3 * s(), -3 * s(), 3 * s(), 3 * s()), 12 * s(), 12 * s());
                const QPointF c = cell.topRight() + QPointF(-2 * s(), 2 * s());
                p.setPen(QPen(Qt::white, 2 * s()));
                p.setBrush(Qt::black);
                p.drawEllipse(c, 11 * s(), 11 * s());
                nhui_icon_check(p, c, s() * 0.9);
            }
            p.setPen(Qt::black);
            p.setFont(nhui_ui_font(12 * s(), on));
            p.drawText(QRectF(cell.left(), cell.bottom() + 2 * s(), cw, label), Qt::AlignCenter,
                       QLatin1String(nhui_styles[i].label));
            hit(cell.adjusted(0, 0, 0, label), i);
        }
    }

    void tapped(int id) override {
        if (ed->sel < 0) return;
        QJsonObject o = ed->widgetAt(ed->sel);
        if (id >= 100 && id - 100 < variants.size()) {
            const NHUIVariant &v = variants[id - 100];
            if (*v.value) o[QStringLiteral("variant")] = QLatin1String(v.value);
            else o.remove(QStringLiteral("variant"));
            ed->setWidget(ed->sel, o);
            render(); // the looks now preview the new variant
            update();
            return;
        }
        if (id < 0 || id >= previews.size()) return;
        o[QStringLiteral("style")] = QLatin1String(nhui_styles[id].value);
        ed->setWidget(ed->sel, o);
        update();
    }

private:
    QList<QPixmap> previews, vpreviews;
    QList<NHUIVariant> variants;
};

// Options: the selected widget's choices.
class NHUIOptionsSheet : public NHUISheet {
public:
    explicit NHUIOptionsSheet(NHUIEditor *ed) : NHUISheet(ed, nhui_height(ed)) {
        const QString type = ed->typeAt(ed->sel);
        for (const NHUIOptSpec &spec : nhui_opts) {
            if (type != QLatin1String(spec.type)) continue;
            Row row{ &spec, spec.kind == NHUI_OPT_STEPPER ? QList<NHUIChoice>() : nhui_choices(spec.choices) };
            if (type == QLatin1String("actions") && QLatin1String(spec.key) == QLatin1String("actions")) {
                // KOReader when it is installed, and the config's own buttons.
                for (const auto &x : nhui_action_extras())
                    row.choices.append({ x.first, x.second });
            } else if (spec.kind == NHUI_OPT_SOURCE) {
                NHUIData data;
                if (data.isOpen())
                    for (const NHUICollection &c : data.collections(8, 0))
                        row.choices.append({ QStringLiteral("collection:") + c.name, c.name });
            } else if (spec.kind == NHUI_OPT_IMAGE) {
                for (const QString &f : nhui_images()) {
                    if (f.startsWith(QLatin1String("wallpaper"))) continue;
                    row.choices.append({ f, f });
                    thumbs.insert(f, QPixmap::fromImage(nhui_thumb(f, QSize(qRound(80 * s()), qRound(80 * s())))));
                }
            }
            rows.append(row);
        }
    }

    static qreal nhui_height(NHUIEditor *ed) {
        qreal h = 90;
        const QString type = ed->typeAt(ed->sel);
        for (const NHUIOptSpec &spec : nhui_opts) {
            if (type != QLatin1String(spec.type)) continue;
            h += spec.kind == NHUI_OPT_MULTI || spec.kind == NHUI_OPT_SOURCE ? 110
               : spec.kind == NHUI_OPT_IMAGE ? 104 : 58;
        }
        return h;
    }

protected:
    struct Row { const NHUIOptSpec *spec; QList<NHUIChoice> choices; };

    // The value as the buttons see it.
    QString value(const NHUIOptSpec &spec) const {
        const QJsonObject o = ed->widgetAt(ed->sel);
        const QString key = QLatin1String(spec.key);
        switch (spec.kind) {
        case NHUI_OPT_CLOCK: {
            const bool t = o.value(QStringLiteral("time")).toBool(true), d = o.value(QStringLiteral("date")).toBool(true);
            return t && d ? QStringLiteral("both") : t ? QStringLiteral("time") : QStringLiteral("date");
        }
        case NHUI_OPT_SOURCE:
            if (o.contains(QStringLiteral("collection")))
                return QStringLiteral("collection:") + o.value(QStringLiteral("collection")).toString();
            return o.value(key).toString(QLatin1String(spec.def));
        case NHUI_OPT_BOOL:
            return o.contains(key) ? (o.value(key).toBool() ? QStringLiteral("true") : QStringLiteral("false"))
                                   : QLatin1String(spec.def);
        case NHUI_OPT_INTCHOICE:
        case NHUI_OPT_STEPPER:
            return o.contains(key) ? QString::number(o.value(key).toInt()) : QLatin1String(spec.def);
        case NHUI_OPT_MULTI: {
            if (!o.contains(key)) return QLatin1String(spec.def);
            QStringList l;
            for (const QJsonValue &v : o.value(key).toArray()) l << v.toString();
            return l.join(QLatin1Char(','));
        }
        default:
            return o.value(key).toString(QLatin1String(spec.def));
        }
    }

    void set(const NHUIOptSpec &spec, const QString &v) {
        QJsonObject o = ed->widgetAt(ed->sel);
        const QString key = QLatin1String(spec.key);
        switch (spec.kind) {
        case NHUI_OPT_CLOCK:
            o[QStringLiteral("time")] = v != QLatin1String("date");
            o[QStringLiteral("date")] = v != QLatin1String("time");
            break;
        case NHUI_OPT_SOURCE:
            if (v.startsWith(QLatin1String("collection:"))) {
                o[key] = QStringLiteral("collection");
                o[QStringLiteral("collection")] = v.mid(11);
            } else {
                o[key] = v;
                o.remove(QStringLiteral("collection"));
            }
            if (o.value(QStringLiteral("type")).toString() == QLatin1String("shelf"))
                o.remove(QStringLiteral("title")); // the heading follows the source
            break;
        case NHUI_OPT_BOOL:
            if (v.isEmpty()) o.remove(key); else o[key] = v == QLatin1String("true");
            break;
        case NHUI_OPT_INTCHOICE:
        case NHUI_OPT_STEPPER:
            o[key] = v.toInt();
            break;
        case NHUI_OPT_MULTI: {
            QJsonArray a;
            for (const QString &x : v.split(QLatin1Char(','), Qt::SkipEmptyParts)) a.append(x);
            o[key] = a;
            break;
        }
        default:
            if (v.isEmpty()) o.remove(key); else o[key] = v;
            break;
        }
        ed->setWidget(ed->sel, o);
        update();
    }

    // A text option as a field: its text, or what it falls back to in grey.
    void paintField(QPainter &p, const QRectF &r, const NHUIOptSpec &spec, bool typingHere) {
        const QJsonObject o = ed->widgetAt(ed->sel);
        const QString key = QLatin1String(spec.key);
        const bool heading = key == QLatin1String("title");
        p.setPen(QPen(Qt::black, (typingHere ? 3 : 2) * s()));
        p.setBrush(Qt::white);
        p.drawRoundedRect(r.adjusted(s(), s(), -s(), -s()), 10 * s(), 10 * s());
        QString text;
        bool grey = false;
        if (typingHere) {
            text = buf;
        } else if (o.contains(key)) {
            text = o.value(key).toString();
            if (text.isEmpty()) { text = QStringLiteral("No heading"); grey = true; }
        } else {
            text = heading ? QStringLiteral("Heading: automatic") : QLatin1String(spec.def);
            grey = heading;
        }
        QRectF tr = r.adjusted(16 * s(), 0, -16 * s(), 0);
        if (typingHere && heading) {
            // "None": no heading at all.
            const QRectF none(r.right() - 84 * s(), r.top() + 6 * s(), 76 * s(), r.height() - 12 * s());
            nhui_button(p, none, QStringLiteral("None"), false, s() * 12 / 14.0);
            hit(none, KeyNone);
            tr.setRight(none.left() - 8 * s());
        } else if (!typingHere) {
            // A pencil says it can be typed in.
            const QPointF c(r.right() - 26 * s(), r.center().y());
            p.save();
            p.setPen(QPen(Qt::black, 1.8 * s(), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            QPainterPath pen;
            pen.moveTo(c + QPointF(-8 * s(), 8 * s()));
            pen.lineTo(c + QPointF(-6 * s(), 2 * s()));
            pen.lineTo(c + QPointF(4 * s(), -8 * s()));
            pen.lineTo(c + QPointF(8 * s(), -4 * s()));
            pen.lineTo(c + QPointF(-2 * s(), 6 * s()));
            pen.closeSubpath();
            p.drawPath(pen);
            p.restore();
            tr.setRight(r.right() - 44 * s());
        }
        QFont f = nhui_ui_font(16 * s());
        f.setItalic(grey);
        p.setFont(f);
        p.setPen(grey ? QColor(120, 120, 120) : QColor(Qt::black));
        const QFontMetrics fm(f);
        QString shown = typingHere ? fm.elidedText(text, Qt::ElideLeft, int(tr.width() - 6 * s()))
                                   : fm.elidedText(text, Qt::ElideRight, int(tr.width()));
        p.drawText(tr, Qt::AlignVCenter | Qt::AlignLeft, shown);
        if (typingHere) {
            const qreal cx = tr.left() + fm.horizontalAdvance(shown) + 2 * s();
            p.fillRect(QRectF(cx, r.center().y() - 12 * s(), 2 * s(), 24 * s()), Qt::black);
        }
        fieldRect = r;
    }

    // The keyboard: letters, or numbers and symbols; shift capitalises the
    // next letter, and is on at the start of an empty field.
    void paintKeyboard(QPainter &p, const QRectF &body) {
        const Row &row = rows[typing];
        const qreal bh = 44 * s();
        paintField(p, QRectF(body.left(), body.top() - 4 * s(), body.width(), bh), *row.spec, true);
        keys.clear();
        const qreal gap = 7 * s(), top = body.top() + bh + 16 * s();
        const qreal kw = (body.width() - 9 * gap) / 10, kh = 50 * s();
        const QStringList letters = symbols
            ? QStringList{ QStringLiteral("1234567890"), QStringLiteral("-/:;()&@\"'"), QStringLiteral(".,?!#%+") }
            : QStringList{ QStringLiteral("qwertyuiop"), QStringLiteral("asdfghjkl"), QStringLiteral("zxcvbnm") };
        auto key = [&](const QRectF &r, const QString &label, int id, bool dark) {
            p.setPen(QPen(Qt::black, 1.6 * s()));
            p.setBrush(dark ? QColor(Qt::black) : QColor(Qt::white));
            p.drawRoundedRect(r, 8 * s(), 8 * s());
            p.setPen(dark ? Qt::white : Qt::black);
            p.setFont(nhui_ui_font((label.size() > 1 ? 14 : 19) * s(), label.size() > 1));
            p.drawText(r, Qt::AlignCenter, label);
            hit(r, id);
        };
        for (int ri = 0; ri < 3; ri++) {
            const QString &chars = letters[ri];
            const qreal y = top + ri * (kh + gap);
            qreal x = body.left() + (10 - chars.size()) * (kw + gap) / 2;
            if (ri == 2) x = body.left() + 1.5 * kw + 1.5 * gap;
            for (const QChar c : chars) {
                const QString t = shift && !symbols ? QString(c.toUpper()) : QString(c);
                keys << t;
                key(QRectF(x, y, kw, kh), t, KeyChar + int(keys.size()) - 1, false);
                x += kw + gap;
            }
            if (ri == 2) {
                const qreal sw = 1.5 * kw + 0.5 * gap;
                const QRectF sh(body.left(), y, sw, kh), bs(body.right() - sw, y, sw, kh);
                if (!symbols) {
                    p.setPen(QPen(shift ? Qt::white : Qt::black, 1.6 * s()));
                    p.setBrush(shift ? QColor(Qt::black) : QColor(Qt::white));
                    p.drawRoundedRect(sh, 8 * s(), 8 * s());
                    // An up arrow.
                    const QPointF c = sh.center();
                    QPolygonF arrow;
                    arrow << c + QPointF(0, -11 * s()) << c + QPointF(11 * s(), 1 * s()) << c + QPointF(5 * s(), 1 * s())
                          << c + QPointF(5 * s(), 10 * s()) << c + QPointF(-5 * s(), 10 * s()) << c + QPointF(-5 * s(), 1 * s())
                          << c + QPointF(-11 * s(), 1 * s());
                    p.setPen(QPen(shift ? Qt::white : Qt::black, 1.8 * s(), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
                    p.setBrush(Qt::NoBrush);
                    p.drawPolygon(arrow);
                    hit(sh, KeyShift);
                }
                p.setPen(QPen(Qt::black, 1.6 * s()));
                p.setBrush(Qt::white);
                p.drawRoundedRect(bs, 8 * s(), 8 * s());
                // A back-delete tag with a cross.
                const QPointF c = bs.center();
                QPolygonF tag;
                tag << c + QPointF(-14 * s(), 0) << c + QPointF(-6 * s(), -9 * s()) << c + QPointF(13 * s(), -9 * s())
                    << c + QPointF(13 * s(), 9 * s()) << c + QPointF(-6 * s(), 9 * s());
                p.setPen(QPen(Qt::black, 1.8 * s(), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
                p.drawPolygon(tag);
                p.drawLine(c + QPointF(-1 * s(), -4 * s()), c + QPointF(7 * s(), 4 * s()));
                p.drawLine(c + QPointF(7 * s(), -4 * s()), c + QPointF(-1 * s(), 4 * s()));
                hit(bs, KeyBack);
            }
        }
        const qreal y = top + 3 * (kh + gap);
        const qreal mw = 2 * kw + gap, dw = 2.5 * kw + 1.5 * gap;
        key(QRectF(body.left(), y, mw, kh), symbols ? QStringLiteral("ABC") : QStringLiteral("123"), KeyMode, false);
        key(QRectF(body.left() + mw + gap, y, body.width() - mw - dw - 2 * gap, kh), QStringLiteral("space"), KeySpace, false);
        key(QRectF(body.right() - dw, y, dw, kh), QStringLiteral("Done"), KeyDone, true);
    }

    // Types in Nickel's own dialog, with Nickel's keyboard. False when this
    // firmware lacks it; the sheet's own keyboard is used then.
    bool nickelInput(int ri) {
        if (!NHUI_CfmFactory_showTextEditDialog || !NHUI_TextEditField_ctor || !NHUI_TextEditField_textEdit)
            return false;
        const NHUIOptSpec &spec = *rows[ri].spec;
        const QString key = QLatin1String(spec.key);
        const bool heading = key == QLatin1String("title");
        const QJsonObject o = ed->widgetAt(ed->sel);
        const QString cur = o.contains(key) ? o.value(key).toString() : (heading ? QString() : QLatin1String(spec.def));

        QDialog *dlg = NHUI_CfmFactory_showTextEditDialog(QString());
        if (!dlg) return false;
        dlg->hide();
        // The field is a QWidget Nickel sizes itself; allocate generously
        // (NickelDBus uses 128 bytes) and let the dialog own it.
        void *tef = ::operator new(1024);
        std::memset(tef, 0, 1024);
        NHUI_TextEditField_ctor(tef, dlg, 1 /* Latin */);
        QLineEdit *le = NHUI_TextEditField_textEdit(tef);
        if (!le) { dlg->deleteLater(); return false; }
        if (NHUI_Cfm_setTitle) NHUI_Cfm_setTitle(dlg, heading ? QStringLiteral("Heading") : QStringLiteral("Text"));
        if (NHUI_Cfm_setAcceptButtonText) NHUI_Cfm_setAcceptButtonText(dlg, QStringLiteral("Save"));
        if (NHUI_Cfm_setRejectButtonText) NHUI_Cfm_setRejectButtonText(dlg, QStringLiteral("Cancel"));
        le->setText(cur);
        if (heading) le->setPlaceholderText(QStringLiteral("Empty for the automatic heading"));
        // Nickel's Go key commits.
        QObject::connect(reinterpret_cast<QObject*>(tef), SIGNAL(commitRequested()), dlg, SLOT(accept()));

        QPointer<NHUIEditor> edp = ed;
        QPointer<NHUISheet> self = this;
        QPointer<QLineEdit> lep = le;
        const int sel = ed->sel;
        QObject::connect(dlg, &QDialog::accepted, dlg, [edp, self, lep, sel, key, heading] {
            if (!edp || !lep || sel < 0) return;
            QJsonObject w = edp->widgetAt(sel);
            const QString t = lep->text().trimmed().left(60);
            if (t.isEmpty()) { if (heading) w.remove(key); }
            else w[key] = t;
            edp->setWidget(sel, w);
            if (self) self->update();
            nh_log("editor: typed %s in Nickel's dialog", qPrintable(key));
        });
        QObject::connect(dlg, &QDialog::finished, dlg, &QObject::deleteLater);
        // The editor's own layers sit above Nickel's dialog when it is a
        // child of the main window: step aside until it closes.
        QList<QPointer<QWidget>> hidden;
        for (QWidget *w : ed->uiWidgets())
            if (w && w->isVisible() && w != dlg) { hidden << w; w->hide(); }
        QObject::connect(dlg, &QDialog::finished, dlg, [hidden] {
            for (const QPointer<QWidget> &w : hidden) if (w) w->show();
        });
        dlg->setModal(true);
        dlg->open();
        le->setFocus();
        // Bring up Nickel's keyboard in the dialog's keyboard frame.
        if (NHUI_TextEditField_onLoadKeyboard)
            NHUI_TextEditField_onLoadKeyboard(tef, 1);
        QTimer::singleShot(1500, dlg, [dlg] {
            nh_log("editor: dialog %s top=%d geo %d,%d %dx%d parent %s",
                   dlg->metaObject()->className(), dlg->isWindow(), dlg->x(), dlg->y(), dlg->width(), dlg->height(),
                   dlg->parentWidget() ? dlg->parentWidget()->metaObject()->className() : "-");
            for (QWidget *c : dlg->findChildren<QWidget*>())
                if (QByteArray(c->metaObject()->className()).contains("Keyboard"))
                    nh_log("editor:   %s '%s' vis %d geo %d,%d %dx%d", c->metaObject()->className(),
                           qPrintable(c->objectName()), c->isVisible(), c->x(), c->y(), c->width(), c->height());
        });
        return true;
    }

    void startTyping(int ri) {
        typing = ri;
        const NHUIOptSpec &spec = *rows[ri].spec;
        buf = ed->widgetAt(ed->sel).value(QLatin1String(spec.key)).toString();
        if (!ed->widgetAt(ed->sel).contains(QLatin1String(spec.key)) && QLatin1String(spec.key) != QLatin1String("title"))
            buf = QLatin1String(spec.def);
        shift = buf.isEmpty();
        symbols = false;
        setHeight(90 + 58 + 4 * 57 + 30);
    }

    void stopTyping() {
        typing = -1;
        setHeight(nhui_height(ed));
    }

    void typed(int id) {
        const NHUIOptSpec &spec = *rows[typing].spec;
        const QString key = QLatin1String(spec.key);
        if (id == KeyDone || id == KeyNone) {
            QJsonObject o = ed->widgetAt(ed->sel);
            if (id == KeyNone)                  o[key] = QString();           // no heading
            else if (buf.trimmed().isEmpty())   { if (key == QLatin1String("title")) o.remove(key); }
            else                                o[key] = buf.trimmed();
            stopTyping();
            ed->setWidget(ed->sel, o);
            return;
        }
        if (id == KeyShift) { shift = !shift; update(); return; }
        if (id == KeyMode)  { symbols = !symbols; update(); return; }
        if (id == KeyBack)  { buf.chop(1); if (buf.isEmpty()) shift = true; update(fieldRect.toAlignedRect()); return; }
        bool wasShift = shift;
        if (id == KeySpace) buf += QLatin1Char(' ');
        else if (id >= KeyChar && id - KeyChar < keys.size()) buf += keys[id - KeyChar];
        else return;
        if (buf.size() > 60) buf.truncate(60);
        shift = false;
        if (wasShift && !symbols) update(); // the letters change case
        else update(fieldRect.toAlignedRect());
    }

    void paintBody(QPainter &p, const QRectF &body) override {
        if (typing >= 0) {
            paintKeyboard(p, body);
            return;
        }
        qreal y = body.top() - 4 * s();
        const qreal bh = 44 * s();
        for (int ri = 0; ri < rows.size(); ri++) {
            const Row &row = rows[ri];
            const NHUIOptSpec &spec = *row.spec;
            const QString cur = value(spec);
            const int base = ri * 100;

            if (spec.kind == NHUI_OPT_STEPPER) {
                const QRectF r(body.left(), y, body.width(), bh);
                p.setPen(QPen(Qt::black, 2 * s()));
                p.setBrush(Qt::white);
                p.drawRoundedRect(r.adjusted(s(), s(), -s(), -s()), bh / 2, bh / 2);
                const QRectF minus(r.left(), y, 60 * s(), bh), plus(r.right() - 60 * s(), y, 60 * s(), bh);
                nhui_icon_minus(p, minus.center(), s(), 8 * s());
                nhui_icon_plus(p, plus.center(), s(), 8 * s());
                p.setPen(Qt::black);
                p.setFont(nhui_ui_font(17 * s(), true));
                p.drawText(r, Qt::AlignCenter, QString::fromUtf8(spec.choices).arg(cur));
                hit(minus, base + 98);
                hit(plus, base + 99);
                y += bh + 14 * s();
            } else if (spec.kind == NHUI_OPT_MULTI || spec.kind == NHUI_OPT_SOURCE) {
                // Chips that wrap.
                const QStringList on = spec.kind == NHUI_OPT_MULTI ? cur.split(QLatin1Char(',')) : QStringList{ cur };
                qreal x = body.left(), rowY = y;
                const qreal chH = 40 * s();
                p.setFont(nhui_ui_font(13 * s(), true));
                for (int i = 0; i < row.choices.size(); i++) {
                    const qreal w = QFontMetrics(nhui_ui_font(13 * s(), true)).horizontalAdvance(row.choices[i].label) + 30 * s();
                    if (x + w > body.right() && x > body.left()) { x = body.left(); rowY += chH + 8 * s(); }
                    const QRectF chip(x, rowY, w, chH);
                    nhui_button(p, chip, row.choices[i].label, on.contains(row.choices[i].value), s() * 13 / 14.0);
                    hit(chip, base + i);
                    x += w + 8 * s();
                }
                y = rowY + chH + 16 * s();
            } else if (spec.kind == NHUI_OPT_TEXT) {
                const QRectF r(body.left(), y, body.width(), bh);
                if (QLatin1String(spec.key) == QLatin1String("title")) {
                    // "None": no heading at all; tap again for the automatic one.
                    const bool none = ed->widgetAt(ed->sel).contains(QStringLiteral("title"))
                                   && ed->widgetAt(ed->sel).value(QStringLiteral("title")).toString().isEmpty();
                    const QRectF chip(r.right() - 92 * s(), r.top(), 92 * s(), r.height());
                    paintField(p, QRectF(r.left(), r.top(), r.width() - 100 * s(), r.height()), spec, false);
                    nhui_button(p, chip, QStringLiteral("None"), none, s() * 13 / 14.0);
                    hit(chip, base + 1);
                    hit(QRectF(r.left(), r.top(), r.width() - 100 * s(), r.height()), base);
                } else {
                    paintField(p, r, spec, false);
                    hit(r, base);
                }
                y += bh + 14 * s();
            } else if (spec.kind == NHUI_OPT_IMAGE) {
                const qreal t = 80 * s();
                for (int i = 0; i < row.choices.size() && i < 5; i++) {
                    const QRectF cell(body.left() + i * (t + 12 * s()), y, t, t);
                    nhui_backdrop(p, cell, 8 * s());
                    nhui_draw_fit(p, cell.adjusted(6 * s(), 6 * s(), -6 * s(), -6 * s()), thumbs.value(row.choices[i].value));
                    const bool on = cur == row.choices[i].value;
                    p.setPen(QPen(Qt::black, on ? 3 * s() : 1.5 * s()));
                    p.setBrush(Qt::NoBrush);
                    p.drawRoundedRect(cell, 8 * s(), 8 * s());
                    hit(cell, base + i);
                }
                if (row.choices.isEmpty()) {
                    p.setPen(Qt::black);
                    p.setFont(nhui_ui_font(13 * s()));
                    p.drawText(QRectF(body.left(), y, body.width(), t), Qt::AlignVCenter | Qt::AlignLeft,
                               QStringLiteral("Put images in .adds/nickelhomeui"));
                }
                y += t + 18 * s();
            } else {
                // A segmented control.
                const int n = row.choices.size();
                const QRectF r(body.left(), y, body.width(), bh);
                QPainterPath clip;
                clip.addRoundedRect(r, bh / 2, bh / 2);
                p.save();
                p.setClipPath(clip);
                p.fillRect(r, Qt::white);
                for (int i = 0; i < n; i++) {
                    const QRectF seg(r.left() + i * r.width() / n, y, r.width() / n, bh);
                    const bool on = cur == row.choices[i].value;
                    if (on) p.fillRect(seg, Qt::black);
                    else if (i > 0 && cur != row.choices[i - 1].value)
                        p.fillRect(QRectF(seg.left() - s(), y, 2 * s(), bh), Qt::black);
                    p.setPen(on ? Qt::white : Qt::black);
                    p.setFont(nhui_ui_font(13 * s(), on));
                    p.drawText(seg, Qt::AlignCenter, row.choices[i].label);
                    hit(seg, base + i);
                }
                p.restore();
                p.setPen(QPen(Qt::black, 2 * s()));
                p.setBrush(Qt::NoBrush);
                p.drawRoundedRect(r.adjusted(s(), s(), -s(), -s()), bh / 2, bh / 2);
                y += bh + 14 * s();
            }
        }
    }

    void tapped(int id) override {
        if (ed->sel < 0 || id < 0) return;
        if (typing >= 0) {
            if (id >= KeyChar) typed(id);
            return;
        }
        const int ri = id / 100, ci = id % 100;
        if (ri >= rows.size()) return;
        const Row &row = rows[ri];
        const NHUIOptSpec &spec = *row.spec;
        if (spec.kind == NHUI_OPT_TEXT) {
            if (ci == 1) {
                QJsonObject o = ed->widgetAt(ed->sel);
                const QString key = QLatin1String(spec.key);
                if (o.contains(key) && o.value(key).toString().isEmpty()) o.remove(key);
                else o[key] = QString();
                ed->setWidget(ed->sel, o);
                return;
            }
            if (!nickelInput(ri))
                startTyping(ri);
            return;
        }
        if (spec.kind == NHUI_OPT_STEPPER) {
            const int v = value(spec).toInt() + (ci == 99 ? spec.step : -spec.step);
            set(spec, QString::number(qBound(spec.min, v, spec.max)));
            return;
        }
        if (ci >= row.choices.size()) return;
        const QString v = row.choices[ci].value;
        if (spec.kind == NHUI_OPT_MULTI) {
            QStringList on = value(spec).split(QLatin1Char(','), Qt::SkipEmptyParts);
            if (on.contains(v)) { if (on.size() > 1) on.removeAll(v); }
            else on.append(v);
            // Keep the order the choices are listed in.
            QStringList ordered;
            for (const NHUIChoice &c : row.choices)
                if (on.contains(c.value)) ordered << c.value;
            set(spec, ordered.join(QLatin1Char(',')));
            return;
        }
        set(spec, v);
    }

private:
    enum { KeyChar = 10000, KeyShift = 20000, KeyBack, KeyMode, KeySpace, KeyDone, KeyNone };
    QList<Row> rows;
    QMap<QString, QPixmap> thumbs;
    int typing = -1;      // the row being typed in
    QString buf;
    bool shift = false, symbols = false;
    QStringList keys;     // the character keys, as last drawn
    QRectF fieldRect;
};

// Page: the wallpaper, how strong it is, and where it runs.
// Page: wallpaper (the mod's folder, or any image on the Kobo through the
// browser), its strength and which bars it runs under.
static const int nhui_grid_sizes[3][2] = { { 3, 5 }, { 4, 6 }, { 4, 8 } };

class NHUIPageSheet : public NHUISheet {
public:
    explicit NHUIPageSheet(NHUIEditor *ed) : NHUISheet(ed, 388) {
        read();
        listFiles();
    }

protected:
    enum { IdBrowse = 50, IdBack = 300, IdPrev = 310, IdNext = 311, IdEntry = 400 };
    static constexpr int PerPage = 12;
    struct Entry { QString path; bool folder; };

    void setSheetHeight(qreal h) {
        const QWidget *win = ed->window();
        const int px = qMin(qRound(h * s()), win->height() - qRound(120 * s()));
        setGeometry(0, win->height() - px, win->width(), px);
    }

    // Thumbnails: none, up to four from the mod's folder, the current file if
    // it lives elsewhere, then the browser.
    void listFiles() {
        files.clear();
        files << QString();
        for (const QString &f : nhui_images())
            if (files.size() < 5) files << f;
        if (!file.isEmpty() && !files.contains(file))
            files << file;
        while (files.size() > 5) files.removeAt(4);
        thumbs.clear();
        for (const QString &f : files)
            thumbs.append(f.isEmpty() ? QPixmap() : thumb(f));
    }

    QPixmap thumb(const QString &f) {
        auto it = cache.constFind(f);
        if (it != cache.constEnd()) return *it;
        const QPixmap pm = QPixmap::fromImage(nhui_thumb(f, QSize(qRound(70 * s()), qRound(94 * s()))));
        cache.insert(f, pm);
        return pm;
    }

    static constexpr const char *Root = "/mnt/onboard";

    static QString folderName(const QString &path) {
        if (path == QLatin1String(Root)) return QStringLiteral("Kobo");
        if (path == QLatin1String(NHUI_HOME_DIR)) return QStringLiteral("Home screen");
        return QFileInfo(path).fileName();
    }

    static bool isImage(const QString &name) {
        static const QStringList exts = { QStringLiteral("png"), QStringLiteral("jpg"), QStringLiteral("jpeg"),
                                          QStringLiteral("gif"), QStringLiteral("bmp") };
        return exts.contains(QFileInfo(name).suffix().toLower());
    }

    void openDir(const QString &path) {
        dir = path;
        page = 0;
        entries.clear();
        // The mod's own folder is hidden (.adds), so it is pinned first.
        if (dir == QLatin1String(Root) && QDir(QStringLiteral(NHUI_HOME_DIR)).exists())
            entries.append({ QStringLiteral(NHUI_HOME_DIR), true });
        const QFileInfoList list = QDir(dir).entryInfoList(QDir::Dirs | QDir::Files | QDir::NoDotAndDotDot,
                                                           QDir::DirsFirst | QDir::Name | QDir::IgnoreCase);
        for (const QFileInfo &fi : list) {
            if (fi.fileName().startsWith(QLatin1Char('.')))
                continue; // Nickel's and the mods' own folders
            if (fi.isDir()) entries.append({ fi.absoluteFilePath(), true });
            else if (isImage(fi.fileName())) entries.append({ fi.absoluteFilePath(), false });
        }
        update();
    }

    void startBrowsing() {
        browsing = true;
        setSheetHeight(700);
        QString start = QLatin1String(Root);
        const QString current = absFile();
        if (!current.isEmpty() && QFileInfo(current).absolutePath().startsWith(start))
            start = QFileInfo(current).absolutePath();
        openDir(start);
    }

    void stopBrowsing() {
        browsing = false;
        setSheetHeight(388);
        listFiles();
        update();
    }

    void paintHeader(QPainter &p, const QRectF &r) override {
        if (!browsing) return;
        const QRectF back(r.left() - 6 * s(), r.top(), 44 * s(), r.height());
        nhui_icon_chevron(p, back.center(), 8 * s(), true, Qt::black, s());
        hit(back, IdBack);
        const QString name = folderName(dir);
        p.setPen(Qt::black);
        p.setFont(nhui_ui_font(17 * s(), true));
        const QRectF title(back.right() + 4 * s(), r.top(), r.right() - back.right() - 4 * s(), r.height());
        p.drawText(title, Qt::AlignVCenter | Qt::AlignLeft,
                   QFontMetrics(p.font()).elidedText(name, Qt::ElideMiddle, int(title.width())));
    }

    void paintBrowser(QPainter &p, const QRectF &body) {
        const int pages = qMax(1, int((entries.size() + PerPage - 1) / PerPage));
        page = qBound(0, page, pages - 1);
        const qreal gap = 14 * s(), cols = 4, rows = 3;
        const qreal pagerH = pages > 1 ? 44 * s() : 0;
        const qreal cw = (body.width() - gap * (cols - 1)) / cols;
        const qreal ch = (body.height() - pagerH - gap * rows) / rows;
        const qreal labelH = 20 * s();
        if (entries.isEmpty()) {
            p.setPen(QColor(90, 90, 96));
            p.setFont(nhui_ui_font(15 * s()));
            p.drawText(body, Qt::AlignCenter, QStringLiteral("No pictures here"));
        }
        for (int k = 0; k < PerPage; k++) {
            const int i = page * PerPage + k;
            if (i >= entries.size()) break;
            const Entry &e = entries[i];
            const QRectF cell(body.left() + (k % 4) * (cw + gap), body.top() + (k / 4) * (ch + gap), cw, ch);
            const QRectF pic(cell.left(), cell.top(), cw, ch - labelH);
            const bool on = !e.folder && e.path == absFile();
            if (e.folder) {
                const qreal fs = qMin(pic.width(), pic.height()) * 0.55;
                nhui_icon_folder(p, QRectF(pic.center().x() - fs / 2, pic.center().y() - fs * 0.4, fs, fs * 0.8),
                                 Qt::black, s());
            } else {
                QPainterPath clip;
                clip.addRoundedRect(pic, 6 * s(), 6 * s());
                p.save();
                p.setClipPath(clip);
                p.fillRect(pic, Qt::white);
                const QPixmap pm = thumb(e.path);
                if (!pm.isNull()) {
                    QSizeF sz = pm.size();
                    sz.scale(pic.size(), Qt::KeepAspectRatioByExpanding);
                    p.drawPixmap(QRectF(pic.center().x() - sz.width() / 2, pic.center().y() - sz.height() / 2,
                                        sz.width(), sz.height()), pm, QRectF(pm.rect()));
                }
                p.restore();
                p.setPen(QPen(Qt::black, (on ? 3 : 1.5) * s()));
                p.setBrush(Qt::NoBrush);
                p.drawRoundedRect(pic, 6 * s(), 6 * s());
            }
            p.setPen(Qt::black);
            p.setFont(nhui_ui_font(11.5 * s(), e.folder));
            const QRectF lr(cell.left(), pic.bottom() + 2 * s(), cw, labelH - 2 * s());
            p.drawText(lr, Qt::AlignHCenter | Qt::AlignVCenter,
                       QFontMetrics(p.font()).elidedText(e.folder ? folderName(e.path) : QFileInfo(e.path).fileName(),
                                                         Qt::ElideMiddle, int(cw)));
            hit(cell, IdEntry + i);
        }
        if (pages > 1) {
            const qreal y = body.bottom() - pagerH;
            const QRectF prev(body.center().x() - 110 * s(), y, 60 * s(), pagerH);
            const QRectF next(body.center().x() + 50 * s(), y, 60 * s(), pagerH);
            const QColor dim(185, 185, 185);
            nhui_icon_chevron(p, prev.center(), 8 * s(), true, page > 0 ? QColor(Qt::black) : dim, s());
            nhui_icon_chevron(p, next.center(), 8 * s(), false, page < pages - 1 ? QColor(Qt::black) : dim, s());
            if (page > 0) hit(prev, IdPrev);
            if (page < pages - 1) hit(next, IdNext);
            p.setPen(Qt::black);
            p.setFont(nhui_ui_font(14 * s()));
            p.drawText(QRectF(prev.right(), y, next.left() - prev.right(), pagerH), Qt::AlignCenter,
                       QStringLiteral("%1 / %2").arg(page + 1).arg(pages));
        }
    }

    QString absFile() const {
        return file.isEmpty() || QDir::isAbsolutePath(file) ? file : QStringLiteral(NHUI_HOME_DIR "/") + file;
    }

    void read() {
        const QString w = QStringLiteral("wallpaper");
        file = nhui_config_get(w, QStringLiteral("file"));
        if (file.isEmpty()) {
            for (const QString &f : nhui_images())
                if (f.startsWith(QLatin1String("wallpaper."))) { file = f; break; }
        }
        if (file == QLatin1String("none")) file.clear();
        bool ok = false;
        opacity = nhui_config_get(w, QStringLiteral("opacity")).toInt(&ok);
        if (!ok) opacity = 100;
        const bool sb = nhui_config_get(w, QStringLiteral("statusbar")).toLower() != QLatin1String("false");
        const bool tb = nhui_config_get(w, QStringLiteral("tabbar")).toLower() == QLatin1String("true");
        bars = tb ? 2 : sb ? 1 : 0;
    }

    void apply(const QString &key, const QString &v) {
        nhui_config_set(QStringLiteral("wallpaper"), key, v);
        nhui_reload_wallpaper(ed->view);
        ed->raiseUi();
        read();
        update();
    }

    void paintBody(QPainter &p, const QRectF &body) override {
        if (browsing) {
            paintBrowser(p, body);
            return;
        }
        qreal y = body.top() - 4 * s();
        // Wallpapers.
        const qreal tw = (body.width() - 5 * 10 * s()) / 6, th = tw * 4 / 3;
        {
            // Last cell: browse the Kobo for any picture.
            const QRectF cell(body.left() + 5 * (tw + 10 * s()), y, tw, th);
            p.setPen(QPen(Qt::black, 1.5 * s(), Qt::DashLine));
            p.setBrush(Qt::white);
            p.drawRoundedRect(cell, 8 * s(), 8 * s());
            const qreal fs = tw * 0.42;
            nhui_icon_folder(p, QRectF(cell.center().x() - fs / 2, cell.center().y() - fs * 0.4, fs, fs * 0.8),
                             Qt::black, 0.9 * s());
            hit(cell, IdBrowse);
        }
        for (int i = 0; i < files.size(); i++) {
            const QRectF cell(body.left() + i * (tw + 10 * s()), y, tw, th);
            const bool on = files[i] == file;
            if (files[i].isEmpty()) {
                QPen dash(Qt::black, 1.5 * s(), Qt::DashLine);
                p.setPen(dash);
                p.setBrush(Qt::white);
                p.drawRoundedRect(cell, 8 * s(), 8 * s());
                p.setPen(QPen(Qt::black, 1.8 * s()));
                p.setBrush(Qt::NoBrush);
                p.drawEllipse(cell.center(), 10 * s(), 10 * s());
                p.drawLine(cell.center() + QPointF(-7 * s(), 7 * s()), cell.center() + QPointF(7 * s(), -7 * s()));
            } else {
                QPainterPath clip;
                clip.addRoundedRect(cell, 8 * s(), 8 * s());
                p.save();
                p.setClipPath(clip);
                p.fillRect(cell, Qt::white);
                const QPixmap &pm = thumbs[i];
                if (!pm.isNull()) {
                    QSizeF sz = pm.size();
                    sz.scale(cell.size(), Qt::KeepAspectRatioByExpanding);
                    p.drawPixmap(QRectF(cell.center().x() - sz.width() / 2, cell.center().y() - sz.height() / 2,
                                        sz.width(), sz.height()), pm, QRectF(pm.rect()));
                }
                p.restore();
                p.setPen(QPen(Qt::black, 1.5 * s()));
                p.setBrush(Qt::NoBrush);
                p.drawRoundedRect(cell, 8 * s(), 8 * s());
            }
            if (on) {
                p.setPen(QPen(Qt::black, 3 * s()));
                p.setBrush(Qt::NoBrush);
                p.drawRoundedRect(cell.adjusted(-4 * s(), -4 * s(), 4 * s(), 4 * s()), 11 * s(), 11 * s());
            }
            hit(cell, i);
        }
        y += th + 20 * s();

        // Strength.
        const qreal bh = 44 * s();
        segmented(p, QRectF(body.left(), y, body.width(), bh), { QStringLiteral("100%"), QStringLiteral("80%"),
                  QStringLiteral("60%"), QStringLiteral("40%") },
                  opacity >= 90 ? 0 : opacity >= 70 ? 1 : opacity >= 50 ? 2 : 3, 100, file.isEmpty());
        y += bh + 14 * s();

        // Where it runs.
        segmented(p, QRectF(body.left(), y, body.width(), bh), { QStringLiteral("Home only"), QStringLiteral("+ Top bar"),
                  QStringLiteral("+ Both bars") }, bars, 200, file.isEmpty());
        y += bh + 14 * s();

        // Grid size.
        int g = -1;
        if (NHUIGrid *grid = ed->home->grid())
            for (int i = 0; i < 3; i++)
                if (grid->columns == nhui_grid_sizes[i][0] && grid->rows == nhui_grid_sizes[i][1]) g = i;
        QStringList labels;
        for (int i = 0; i < 3; i++)
            labels << QStringLiteral("%1 \u00d7 %2 grid").arg(nhui_grid_sizes[i][0]).arg(nhui_grid_sizes[i][1]);
        segmented(p, QRectF(body.left(), y, body.width(), bh), labels, g, 260, false);
    }

    void segmented(QPainter &p, const QRectF &r, const QStringList &labels, int current, int base, bool dim) {
        const int n = labels.size();
        const qreal bh = r.height();
        QPainterPath clip;
        clip.addRoundedRect(r, bh / 2, bh / 2);
        const QColor ink = dim ? QColor(150, 150, 150) : QColor(Qt::black);
        p.save();
        p.setClipPath(clip);
        p.fillRect(r, Qt::white);
        for (int i = 0; i < n; i++) {
            const QRectF seg(r.left() + i * r.width() / n, r.top(), r.width() / n, bh);
            const bool on = i == current;
            if (on) p.fillRect(seg, ink);
            else if (i > 0 && i - 1 != current) p.fillRect(QRectF(seg.left() - s(), r.top(), 2 * s(), bh), ink);
            p.setPen(on ? QColor(Qt::white) : ink);
            p.setFont(nhui_ui_font(13 * s(), on));
            p.drawText(seg, Qt::AlignCenter, labels[i]);
            if (!dim) hit(seg, base + i);
        }
        p.restore();
        p.setPen(QPen(ink, 2 * s()));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(r.adjusted(s(), s(), -s(), -s()), bh / 2, bh / 2);
    }

    void tapped(int id) override {
        if (id == IdBrowse) { startBrowsing(); return; }
        if (browsing) {
            if (id == IdBack) {
                if (dir == QLatin1String(Root) || !dir.startsWith(QLatin1String(Root) + QLatin1Char('/')))
                    stopBrowsing();
                else if (dir == QLatin1String(NHUI_HOME_DIR))
                    openDir(QLatin1String(Root)); // it was reached from the top
                else
                    openDir(QFileInfo(dir).absolutePath());
            } else if (id == IdPrev) { page--; update(); }
            else if (id == IdNext) { page++; update(); }
            else if (id >= IdEntry && id - IdEntry < entries.size()) {
                const Entry e = entries[id - IdEntry];
                if (e.folder) {
                    openDir(e.path);
                } else {
                    // Files in the mod's folder are kept by name.
                    const QString home = QStringLiteral(NHUI_HOME_DIR "/");
                    QString v = e.path;
                    if (v.startsWith(home) && !v.mid(home.size()).contains(QLatin1Char('/')))
                        v = v.mid(home.size());
                    browsing = false; // apply() repaints
                    apply(QStringLiteral("file"), v);
                    stopBrowsing();
                }
            }
            return;
        }
        if (id >= 260 && id < 263) {
            ed->setGrid(nhui_grid_sizes[id - 260][0], nhui_grid_sizes[id - 260][1]);
            update();
            return;
        }
        if (id >= 200) {
            const int b = id - 200;
            nhui_config_set(QStringLiteral("wallpaper"), QStringLiteral("statusbar"), b >= 1 ? QStringLiteral("true") : QStringLiteral("false"));
            apply(QStringLiteral("tabbar"), b == 2 ? QStringLiteral("true") : QStringLiteral("false"));
        } else if (id >= 100) {
            const int levels[] = { 100, 80, 60, 40 };
            apply(QStringLiteral("opacity"), QString::number(levels[qBound(0, id - 100, 3)]));
        } else if (id < files.size()) {
            apply(QStringLiteral("file"), files[id].isEmpty() ? QStringLiteral("none") : files[id]);
        }
    }

private:
    QStringList files;
    QList<QPixmap> thumbs;
    QHash<QString, QPixmap> cache;
    QString file;
    int opacity = 100, bars = 1;
    bool browsing = false;
    QString dir;
    QList<Entry> entries;
    int page = 0;
};

// --- editor session

// Look: text size, accent colour and which status bar parts show. These
// apply at once and everywhere, like the wallpaper.
class NHUILookSheet : public NHUISheet {
public:
    explicit NHUILookSheet(NHUIEditor *ed) : NHUISheet(ed, 396) {
        // Nickel's own icons, as they look in the status bar.
        for (int i = 0; i < nhui_status_item_count; i++) {
            const QLatin1String name(nhui_status_items[i].widget);
            QPixmap pm;
            QString text;
            for (QWidget *w : ed->window()->findChildren<QWidget*>(name)) {
                const QWidget *par = w->parentWidget();
                if (!par || (par->objectName() != QLatin1String("iconContainer")
                             && par->objectName() != QLatin1String("statusbarContainer")))
                    continue;
                if (QLabel *l = qobject_cast<QLabel*>(w)) text = l->text();
                if (!w->size().isEmpty()) pm = w->grab();
                break;
            }
            icons.append(pm);
            texts.append(text);
        }
    }

protected:
    static constexpr int TextSizes[4] = { 100, 115, 130, 150 };

    // The box around a picture's dark or opaque pixels, with a little room.
    static QRect inkBounds(const QPixmap &pm) {
        const QImage img = pm.toImage().convertToFormat(QImage::Format_ARGB32);
        int l = img.width(), t = img.height(), r = -1, b = -1;
        for (int y = 0; y < img.height(); y++) {
            const QRgb *line = reinterpret_cast<const QRgb*>(img.constScanLine(y));
            for (int x = 0; x < img.width(); x++) {
                const QRgb c = line[x];
                if (qAlpha(c) < 40 || qGray(c) > 200) continue;
                l = qMin(l, x); r = qMax(r, x); t = qMin(t, y); b = qMax(b, y);
            }
        }
        if (r < 0) return pm.rect();
        const int pad = 2;
        return QRect(QPoint(l - pad, t - pad), QPoint(r + pad, b + pad)).intersected(pm.rect());
    }

    void caption(QPainter &p, qreal &y, const QRectF &body, const QString &t) {
        p.setPen(QColor(90, 90, 96));
        p.setFont(nhui_ui_font(13 * s()));
        p.drawText(QRectF(body.left(), y, body.width(), 20 * s()), Qt::AlignLeft | Qt::AlignVCenter, t);
        y += 26 * s();
    }

    void paintBody(QPainter &p, const QRectF &body) override {
        qreal y = body.top() - 6 * s();

        // Text size: the same letters, larger.
        caption(p, y, body, QStringLiteral("Text size"));
        const qreal bh = 50 * s();
        const QRectF tr(body.left(), y, body.width(), bh);
        QPainterPath clip;
        clip.addRoundedRect(tr, bh / 2, bh / 2);
        const int pct = nhui_text_pct();
        p.save();
        p.setClipPath(clip);
        p.fillRect(tr, Qt::white);
        for (int i = 0; i < 4; i++) {
            const QRectF seg(tr.left() + i * tr.width() / 4, y, tr.width() / 4, bh);
            const bool on = pct == TextSizes[i];
            if (on) p.fillRect(seg, Qt::black);
            else if (i > 0 && pct != TextSizes[i - 1]) p.fillRect(QRectF(seg.left() - s(), y, 2 * s(), bh), Qt::black);
            p.setPen(on ? Qt::white : Qt::black);
            p.setFont(nhui_ui_font((13 + 3.5 * i) * s(), on));
            p.drawText(seg, Qt::AlignCenter, QStringLiteral("Aa"));
            hit(seg, 100 + i);
        }
        p.restore();
        p.setPen(QPen(Qt::black, 2 * s()));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(tr.adjusted(s(), s(), -s(), -s()), bh / 2, bh / 2);
        y += bh + 22 * s();

        // Accent: swatches.
        caption(p, y, body, QStringLiteral("Accent"));
        const int n = nhui_accent_count;
        const qreal cell = body.width() / n, d = qMin(cell - 14 * s(), 42 * s());
        const QString cur = nhui_accent_name();
        for (int i = 0; i < n; i++) {
            const QPointF c(body.left() + (i + 0.5) * cell, y + 28 * s());
            const bool on = cur == QLatin1String(nhui_accents[i].name)
                         || QColor(QLatin1String(nhui_accents[i].hex)) == nhui_accent();
            p.setPen(QPen(Qt::black, 1.5 * s()));
            p.setBrush(QColor(QLatin1String(nhui_accents[i].hex)));
            p.drawEllipse(c, d / 2, d / 2);
            if (on) {
                p.setPen(QPen(Qt::black, 3 * s()));
                p.setBrush(Qt::NoBrush);
                p.drawEllipse(c, d / 2 + 6 * s(), d / 2 + 6 * s());
            }
            hit(QRectF(c.x() - cell / 2, y, cell, 56 * s()), 200 + i);
        }
        y += 56 * s() + 18 * s();

        // Status bar: each part as it looks there, crossed out when hidden.
        caption(p, y, body, QStringLiteral("Status bar"));
        const QStringList hidden = nhui_status_hidden();
        const int m = nhui_status_item_count;
        const qreal gap = 8 * s(), cw = (body.width() - gap * (m - 1)) / m, ch = 74 * s();
        for (int i = 0; i < m; i++) {
            const QRectF r(body.left() + i * (cw + gap), y, cw, ch);
            const bool shown = !hidden.contains(QLatin1String(nhui_status_items[i].name));
            p.setPen(QPen(Qt::black, (shown ? 2 : 1.2) * s(), shown ? Qt::SolidLine : Qt::DashLine));
            p.setBrush(Qt::white);
            p.drawRoundedRect(r.adjusted(s(), s(), -s(), -s()), 10 * s(), 10 * s());
            const QRectF ir(r.left() + 6 * s(), r.top() + 6 * s(), r.width() - 12 * s(), ch * 0.52);
            p.save();
            p.setOpacity(shown ? 1.0 : 0.3);
            if (i == 0) {
                p.setPen(Qt::black);
                const QString t = texts[0].isEmpty() ? QStringLiteral("9:41") : texts[0].left(8);
                qreal px = 15 * s();
                while (px > 8 * s() && QFontMetrics(nhui_ui_font(px, true)).horizontalAdvance(t) > ir.width()) px -= 0.5 * s();
                p.setFont(nhui_ui_font(px, true));
                p.drawText(ir, Qt::AlignCenter, t);
            } else if (!icons[i].isNull()) {
                // Only the drawn part of the icon, centred.
                const QPixmap &pm = icons[i];
                const QRect src = inkBounds(pm);
                QSizeF sz = src.size();
                sz.scale(QSizeF(ir.width() * 0.6, ir.height() * 0.7), Qt::KeepAspectRatio);
                p.setRenderHint(QPainter::SmoothPixmapTransform);
                p.drawPixmap(QRectF(ir.center().x() - sz.width() / 2, ir.center().y() - sz.height() / 2,
                                    sz.width(), sz.height()), pm, QRectF(src));
            }
            p.restore();
            if (!shown) {
                p.setPen(QPen(Qt::black, 2 * s(), Qt::SolidLine, Qt::RoundCap));
                p.drawLine(QPointF(ir.center().x() - 13 * s(), ir.center().y() + 13 * s()),
                           QPointF(ir.center().x() + 13 * s(), ir.center().y() - 13 * s()));
            }
            p.setPen(shown ? QColor(Qt::black) : QColor(120, 120, 120));
            p.setFont(nhui_ui_font(11 * s(), shown));
            p.drawText(QRectF(r.left(), r.bottom() - 26 * s(), r.width(), 20 * s()), Qt::AlignCenter,
                       QFontMetrics(p.font()).elidedText(QLatin1String(nhui_status_items[i].label), Qt::ElideRight, int(r.width() - 4 * s())));
            hit(r, 300 + i);
        }
    }

    void tapped(int id) override {
        if (id >= 100 && id < 104) {
            nhui_config_set(QStringLiteral("look"), QStringLiteral("text_size"), QString::number(TextSizes[id - 100]));
            nhui_look_reload();
            ed->rebuild(ed->home->doc());
        } else if (id >= 200 && id < 200 + nhui_accent_count) {
            nhui_config_set(QStringLiteral("look"), QStringLiteral("accent"), QLatin1String(nhui_accents[id - 200].name));
            nhui_look_reload();
            ed->rebuild(ed->home->doc());
        } else if (id >= 300 && id < 300 + nhui_status_item_count) {
            QStringList hidden = nhui_status_hidden();
            const QString name = QLatin1String(nhui_status_items[id - 300].name);
            if (hidden.contains(name)) hidden.removeAll(name);
            else hidden.append(name);
            QStringList ordered;
            for (int i = 0; i < nhui_status_item_count; i++)
                if (hidden.contains(QLatin1String(nhui_status_items[i].name))) ordered << QLatin1String(nhui_status_items[i].name);
            nhui_config_set(QStringLiteral("statusbar"), QStringLiteral("hide"), ordered.join(QLatin1Char(',')));
            nhui_look_reload();
        } else {
            return;
        }
        ed->updateUi();
    }

private:
    QList<QPixmap> icons;
    QStringList texts;
};

void NHUIEditor::begin() {
    if (editing) return;
    editing = true;
    wasClassic = !home->applied();
    originalConfig = nhui_config_read();
    if (wasClassic)
        home->build(NHUIHome::preset(QStringLiteral("classic")));
    original = home->doc();
    undo.clear();
    sel = -1;
    resizeArmed = false;
    overlay = new NHUIOverlay(this);
    bar = new NHUIEditBar(this);
    for (const QPointer<NHUICog> &c : cogs)
        if (c) c->setActive(true);
    nh_log("editor: editing Home (%s)", wasClassic ? "from Nickel's" : "custom grid");
}

void NHUIEditor::finish() {
    if (!editing) return;
    closeSheet();
    delete overlay;
    overlay = nullptr;
    delete bar;
    bar = nullptr;
    editing = false;
    sel = -1;
    for (const QPointer<NHUICog> &c : cogs)
        if (c) c->setActive(false);

    if (home->doc() != original) {
        home->save();
    } else if (wasClassic) {
        // Nothing changed: Nickel's Home as it was, and no file written.
        home->unbuild();
    }
    undo.clear();
    home->refresh(true);
    nh_log("editor: done");
}

bool NHUIEditor::sheetOpen() const { return sheet; }

void NHUIEditor::openSheet(int kind, const QPoint &hint) {
    closeSheet();
    if ((kind == 1 || kind == 2) && sel < 0)
        return;
    switch (kind) {
    case 0: sheet = new NHUIAddSheet(this, hint); break;
    case 1: sheet = new NHUIStyleSheet(this); break;
    case 2: sheet = new NHUIOptionsSheet(this); break;
    case 4: sheet = new NHUILookSheet(this); break;
    default: sheet = new NHUIPageSheet(this); break;
    }
    sheet->open();
}

void NHUIEditor::closeSheet() {
    if (sheet) {
        sheet->hide();
        sheet->deleteLater();
        sheet = nullptr;
    }
}

void NHUIEditor::raiseUi() {
    if (overlay) { overlay->raise(); overlay->update(); }
    if (bar) bar->raise();
    if (sheet) sheet->raise();
}

QList<QWidget*> NHUIEditor::uiWidgets() const {
    QList<QWidget*> l;
    if (overlay) l << static_cast<QWidget*>(overlay);
    if (bar) l << static_cast<QWidget*>(bar);
    if (sheet) l << static_cast<QWidget*>(sheet);
    return l;
}

void NHUIEditor::updateUi() {
    raiseUi();
    if (bar) bar->update();
    if (sheet) sheet->update();
}

// Puts a cog before the brightness icon in every status bar in the window.
// Nickel makes a second status bar a moment after Home first shows.
void NHUIEditor::ensureCogs() {
    QWidget *win = window();
    if (!win || win == view) return;
    if (win != watchedWindow) {
        if (watchedWindow) watchedWindow->removeEventFilter(this);
        watchedWindow = win;
        win->installEventFilter(this);
    }
    for (QWidget *sb : win->findChildren<QWidget*>()) {
        if (qstrcmp(sb->metaObject()->className(), "StatusBarView") != 0)
            continue;
        QWidget *icons = sb->findChild<QWidget*>(QStringLiteral("iconContainer"));
        QBoxLayout *layout = icons ? qobject_cast<QBoxLayout*>(icons->layout()) : nullptr;
        if (!layout || icons->findChild<NHUICog*>(QStringLiteral("nhuiCog"), Qt::FindDirectChildrenOnly))
            continue;
        QWidget *light = icons->findChild<QWidget*>(QStringLiteral("lightIcon"));
        const int at = light ? layout->indexOf(light) : 0;
        NHUICog *cog = new NHUICog(icons, this);
        cog->setActive(editing);
        layout->insertWidget(qMax(0, at), cog);
        cogs.append(cog);
        nh_log("editor: cog added to status bar %p", (void*)sb);
    }
}

void NHUIEditor::showCogs(bool shown) {
    for (const QPointer<NHUICog> &c : cogs)
        if (c) c->setVisible(shown);
}

bool NHUIEditor::eventFilter(QObject *obj, QEvent *ev) {
    if (obj == view) {
        if (ev->type() == QEvent::Show) {
            QTimer::singleShot(0, this, [this] {
                if (!view->isVisible()) return;
                ensureCogs();
                showCogs(true);
                if (bar) { bar->place(); bar->show(); }
                raiseUi();
            });
        } else if (ev->type() == QEvent::Hide) {
            showCogs(false);
            if (bar) bar->hide();
            closeSheet();
        }
    } else if (obj == watchedWindow && ev->type() == QEvent::ChildAdded) {
        QTimer::singleShot(0, this, [this] {
            if (view->isVisible()) { ensureCogs(); showCogs(true); raiseUi(); }
        });
    }
    return false;
}

// [debug] gallery=true: renders every widget of the mod at the common grid
// sizes into .adds/nickelhomeui/gallery/<type>.png, to check how each looks
// when small, wide or tall.
static void nhui_render_gallery(NHUIHome *home) {
    NHUIGrid *grid = home->grid();
    if (!grid) {
        nh_log("gallery: no grid (use a custom layout)");
        return;
    }
    static const int cells[][2] = { {1,1}, {2,1}, {3,1}, {4,1}, {1,2}, {2,2}, {4,2}, {1,3}, {2,3} };
    const QString dir = QStringLiteral(NHUI_HOME_DIR "/gallery");
    QDir().mkpath(dir);
    NHUIData data;
    int n = 0;
    // gallery=true renders every widget; a list of types ("shelf, clock")
    // only those. Each variant gets its own sheet, <type>-<variant>.png.
    const QString want = nhui_config_get(QStringLiteral("debug"), QStringLiteral("gallery")).toLower();
    QStringList only;
    if (want != QLatin1String("true"))
        for (const QString &t : want.split(QLatin1Char(','), Qt::SkipEmptyParts)) only << t.trimmed();
    for (const NHUIKind &k : nhui_kinds) {
        if (k.group == NHUI_NICKEL) continue;
        if (!only.isEmpty() && !only.contains(QLatin1String(k.type))) continue;
        QList<NHUIVariant> variants = nhui_variants(QLatin1String(k.type));
        if (variants.isEmpty()) variants.append(NHUIVariant{ "", "" });
        for (const NHUIVariant &v : variants) {
        const QString type = QLatin1String(k.type);
        const QString variant = QLatin1String(v.value);
        const int gap = 40, label = 44, maxW = 2000;
        QList<QPair<QString, QRect>> placed;
        int x = gap, y = gap, rowH = 0, W = 0;
        for (const auto &c : cells) {
            const QSize sz = grid->geometryOf(QRect(0, 0, c[0], c[1])).size();
            if (x > gap && x + sz.width() + gap > maxW) { x = gap; y += rowH + gap; rowH = 0; }
            placed.append({ QStringLiteral("%1 \u00d7 %2").arg(c[0]).arg(c[1]), QRect(x, y + label, sz.width(), sz.height()) });
            x += sz.width() + gap;
            rowH = qMax(rowH, sz.height() + label);
            W = qMax(W, x);
        }
        QImage img(W, y + rowH + gap, QImage::Format_ARGB32_Premultiplied);
        img.fill(QColor(200, 200, 208));
        QPainter p(&img);
        for (const auto &pc : placed) {
            QJsonObject o { { QStringLiteral("type"), type }, { QStringLiteral("text"), QStringLiteral("Home") },
                            { QStringLiteral("file"), QStringLiteral("image.png") } };
            if (!variant.isEmpty()) o[QStringLiteral("variant")] = variant;
            const QPixmap pm = nhui_render(home->view(), o, pc.second.size(), data);
            p.setPen(Qt::black);
            p.setFont(nhui_ui_font(26, true));
            p.drawText(QRect(pc.second.left(), pc.second.top() - label, pc.second.width(), label),
                       Qt::AlignLeft | Qt::AlignVCenter, pc.first);
            p.setPen(QPen(QColor(120, 120, 130), 1, Qt::DashLine));
            p.drawRect(pc.second.adjusted(-1, -1, 0, 0));
            p.drawPixmap(pc.second.topLeft(), pm);
        }
        p.end();
        if (img.save(dir + QLatin1Char('/') + type + (variant.isEmpty() ? QString() : QLatin1Char('-') + variant)
                     + QStringLiteral(".png")))
            n++;
        }
    }
    nh_log("gallery: wrote %d sheets to %s", n, qPrintable(dir));
}

void nhui_editor_attach(NHUIHome *home) {
    new NHUIEditor(home);
    const QString gallery = nhui_config_get(QStringLiteral("debug"), QStringLiteral("gallery")).toLower();
    if (!gallery.isEmpty() && gallery != QLatin1String("false")) {
        QPointer<NHUIHome> h = home;
        QTimer::singleShot(8000, home, [h] { if (h) nhui_render_gallery(h); });
    }
}
