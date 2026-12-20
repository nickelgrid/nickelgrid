// Shared by the editor files in src/editor/: the widget kinds and their
// options, the drawing helpers, the status bar cog, the editor itself and the
// sheet base class. Free functions here are inline so any file can use them.

#ifndef NHUI_EDITOR_COMMON_H
#define NHUI_EDITOR_COMMON_H

#include "../look.h"
#include "../layouts.h"
#include "../widgets.h"
#include "../actions.h"
#include "../userwidgets.h"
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
#include <functional>
#include <NickelHook.h>

extern QDialog   *(*NHUI_CfmFactory_showTextEditDialog)(const QString &);
extern void       (*NHUI_TextEditField_ctor)(void *self, QDialog *dlg, int keyboardScript);
extern QLineEdit *(*NHUI_TextEditField_textEdit)(void *self);
extern void       (*NHUI_Cfm_setTitle)(QDialog *self, const QString &);
extern void       (*NHUI_Cfm_setAcceptButtonText)(QDialog *self, const QString &);
extern void       (*NHUI_Cfm_setRejectButtonText)(QDialog *self, const QString &);
extern void       (*NHUI_TextEditField_onLoadKeyboard)(void *self, int keyboardScript);

// --- widget kinds

enum { NHUI_READING, NHUI_LIBRARY, NHUI_DEVICE, NHUI_NICKEL, NHUI_USER, NHUI_GROUPS };
static const char *const nhui_group_names[NHUI_GROUPS] = { "Reading", "Library", "Device", "Nickel", "Yours" };

inline const struct NHUIKind {
    const char *type, *label;
    int group, w, h;
    const char *style; // the type's default look
} nhui_builtin_kinds[] = {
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

// The built-in kinds and the ones people wrote (userwidgets.h), group "Yours".
inline const QList<NHUIKind> &nhui_all_kinds() {
    static QList<NHUIKind> all;
    static int gen = -1;
    if (gen != nhui_user_generation()) {
        gen = nhui_user_generation();
        all.clear();
        for (const NHUIKind &k : nhui_builtin_kinds) all.append(k);
        for (const NHUIUserWidget *u : nhui_user_widgets())
            all.append({ u->typeU.constData(), u->label.constData(), NHUI_USER, u->w, u->h, u->style.constData() });
    }
    return all;
}

inline const NHUIKind *nhui_kind(const QString &type) {
    for (const NHUIKind &k : nhui_all_kinds())
        if (type == QLatin1String(k.type))
            return &k;
    return nullptr;
}

inline const struct { const char *value, *label; } nhui_styles[] = {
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

inline const struct NHUIOptSpec {
    const char *type, *key;
    NHUIOptKind kind;
    const char *choices; // or the stepper's format, with %1 for the number
    const char *def;
    int min, max, step;
} nhui_builtin_opts[] = {
    { "clock",      "",        NHUI_OPT_CLOCK,     "both|Time + date;time|Time;date|Date", "both", 0, 0, 0 },
    { "clock",      "align",   NHUI_OPT_CHOICE,    "left|Left;center|Centre;right|Right", "center", 0, 0, 0 },
    { "clock",      "hours",   NHUI_OPT_CHOICE,    "|Auto;12|12-hour;24|24-hour", "", 0, 0, 0 },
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

// The built-in options and those of people's own widgets. Each rescan builds a
// new list and leaves the old one be, so an open sheet's pointers stay good.
inline const QList<NHUIOptSpec> &nhui_all_opts() {
    static QList<NHUIOptSpec> *all = nullptr;
    static int gen = -1;
    if (!all || gen != nhui_user_generation()) {
        gen = nhui_user_generation();
        all = new QList<NHUIOptSpec>;
        for (const NHUIOptSpec &s : nhui_builtin_opts) all->append(s);
        for (const NHUIUserWidget *u : nhui_user_widgets())
            for (const NHUIUserWidget::Opt &o : u->opts) {
                const NHUIOptKind k = o.kind == "bool" ? NHUI_OPT_BOOL : o.kind == "number" ? NHUI_OPT_STEPPER
                                    : o.kind == "text" ? NHUI_OPT_TEXT : NHUI_OPT_CHOICE;
                all->append({ u->typeU.constData(), o.key.constData(), k, o.choices.constData(), o.def.constData(),
                              o.min, o.max, o.step });
            }
    }
    return *all;
}

struct NHUIChoice { QString value, label; };

inline QList<NHUIChoice> nhui_choices(const char *spec) {
    QList<NHUIChoice> out;
    for (const QString &item : QString::fromUtf8(spec).split(QLatin1Char(';'), Qt::SkipEmptyParts)) {
        const int bar = item.indexOf(QLatin1Char('|'));
        out.append({ item.left(bar), item.mid(bar + 1) });
    }
    return out;
}

inline bool nhui_has_options(const QString &type) {
    for (const NHUIOptSpec &s : nhui_all_opts())
        if (type == QLatin1String(s.type))
            return true;
    return false;
}

// Images in the mod's folder, for the image widget and the wallpaper.
inline QStringList nhui_images() {
    return QDir(QStringLiteral(NHUI_HOME_DIR)).entryList(
        { QStringLiteral("*.png"), QStringLiteral("*.jpg"), QStringLiteral("*.jpeg"),
          QStringLiteral("*.PNG"), QStringLiteral("*.JPG") }, QDir::Files, QDir::Name);
}

inline QImage nhui_thumb(const QString &file, const QSize &box) {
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

inline QFont nhui_ui_font(qreal px, bool bold = false) {
    QFont f(QStringLiteral("DefaultSansSerif"));
    f.setPixelSize(qMax(8, qRound(px)));
    f.setBold(bold);
    return f;
}

// A pill or rounded button: filled black with white text when on.
inline void nhui_button(QPainter &p, const QRectF &r, const QString &text, bool on, qreal s,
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

inline void nhui_icon_close(QPainter &p, const QPointF &c, qreal s, const QColor &col = Qt::black) {
    p.setPen(QPen(col, 2.4 * s, Qt::SolidLine, Qt::RoundCap));
    const qreal d = 7 * s;
    p.drawLine(c + QPointF(-d, -d), c + QPointF(d, d));
    p.drawLine(c + QPointF(d, -d), c + QPointF(-d, d));
}

inline void nhui_icon_plus(QPainter &p, const QPointF &c, qreal s, qreal d, const QColor &col = Qt::black) {
    p.setPen(QPen(col, 2.6 * s, Qt::SolidLine, Qt::RoundCap));
    p.drawLine(c + QPointF(-d, 0), c + QPointF(d, 0));
    p.drawLine(c + QPointF(0, -d), c + QPointF(0, d));
}

inline void nhui_icon_minus(QPainter &p, const QPointF &c, qreal s, qreal d) {
    p.setPen(QPen(Qt::black, 2.6 * s, Qt::SolidLine, Qt::RoundCap));
    p.drawLine(c + QPointF(-d, 0), c + QPointF(d, 0));
}

inline void nhui_icon_check(QPainter &p, const QPointF &c, qreal s) {
    p.setPen(QPen(Qt::white, 3 * s, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    QPainterPath path(c + QPointF(-4.5 * s, 0));
    path.lineTo(c + QPointF(-1.2 * s, 3.5 * s));
    path.lineTo(c + QPointF(4.8 * s, -3.5 * s));
    p.setBrush(Qt::NoBrush);
    p.drawPath(path);
}

// A cog: teeth around a ring with a hole.
inline void nhui_icon_cog(QPainter &p, const QPointF &c, qreal r, const QColor &col, qreal stroke) {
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

inline void nhui_icon_style(QPainter &p, const QRectF &r, const QColor &col, qreal s) {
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

inline void nhui_icon_sliders(QPainter &p, const QRectF &r, const QColor &col, qreal s) {
    p.setPen(QPen(col, 2 * s, Qt::SolidLine, Qt::RoundCap));
    const qreal y1 = r.top() + r.height() * 0.28, y2 = r.top() + r.height() * 0.72;
    p.drawLine(QPointF(r.left(), y1), QPointF(r.right(), y1));
    p.drawLine(QPointF(r.left(), y2), QPointF(r.right(), y2));
    p.setBrush(col);
    p.drawEllipse(QPointF(r.left() + r.width() * 0.68, y1), 3 * s, 3 * s);
    p.drawEllipse(QPointF(r.left() + r.width() * 0.3, y2), 3 * s, 3 * s);
}

inline void nhui_icon_trash(QPainter &p, const QRectF &r, const QColor &col, qreal s) {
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

inline void nhui_icon_undo(QPainter &p, const QRectF &r, const QColor &col, qreal s) {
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

inline void nhui_icon_folder(QPainter &p, const QRectF &r, const QColor &col, qreal s) {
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

inline void nhui_icon_chevron(QPainter &p, const QPointF &c, qreal d, bool left, const QColor &col, qreal s) {
    p.setPen(QPen(col, 2.4 * s, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    const qreal dx = left ? d / 2 : -d / 2;
    QPainterPath path(c + QPointF(dx, -d));
    path.lineTo(c + QPointF(-dx, 0));
    path.lineTo(c + QPointF(dx, d));
    p.setBrush(Qt::NoBrush);
    p.drawPath(path);
}

inline void nhui_icon_page(QPainter &p, const QRectF &r, const QColor &col, qreal s) {
    p.setPen(QPen(col, 2 * s));
    p.setBrush(Qt::NoBrush);
    p.drawRoundedRect(r, 2 * s, 2 * s);
    const qreal y = r.top() + r.height() * 0.28;
    p.drawLine(QPointF(r.left(), y), QPointF(r.right(), y));
    p.drawLine(QPointF(r.center().x(), y), QPointF(r.center().x(), r.bottom()));
}

// A light pattern to show widgets on, like a calm wallpaper.
inline void nhui_backdrop(QPainter &p, const QRectF &r, qreal radius) {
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
inline void nhui_draw_fit(QPainter &p, const QRectF &r, const QPixmap &pm) {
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
inline QPixmap nhui_render(QWidget *host, const QJsonObject &o, const QSize &size, NHUIData &data) {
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

// Asks for a line of text in Nickel's own dialog, with Nickel's keyboard;
// done gets the text when Save is tapped. False when this firmware lacks the
// dialog (nothing is shown then). The editor's layers step aside while it is
// open, since they sit above Nickel's dialog.
inline bool nhui_nickel_text(NHUIEditor *ed, const QString &title, const QString &cur, const QString &placeholder,
                             std::function<void(const QString &)> done) {
    if (!NHUI_CfmFactory_showTextEditDialog || !NHUI_TextEditField_ctor || !NHUI_TextEditField_textEdit)
        return false;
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
    if (NHUI_Cfm_setTitle) NHUI_Cfm_setTitle(dlg, title);
    if (NHUI_Cfm_setAcceptButtonText) NHUI_Cfm_setAcceptButtonText(dlg, QStringLiteral("Save"));
    if (NHUI_Cfm_setRejectButtonText) NHUI_Cfm_setRejectButtonText(dlg, QStringLiteral("Cancel"));
    le->setText(cur);
    if (!placeholder.isEmpty()) le->setPlaceholderText(placeholder);
    // Nickel's Go key commits.
    QObject::connect(reinterpret_cast<QObject*>(tef), SIGNAL(commitRequested()), dlg, SLOT(accept()));
    QPointer<QLineEdit> lep = le;
    QObject::connect(dlg, &QDialog::accepted, dlg, [lep, done] { if (lep) done(lep->text()); });
    QObject::connect(dlg, &QDialog::finished, dlg, &QObject::deleteLater);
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
    return true;
}

// The sheets, one maker each (sheet_*.cc).
NHUISheet *nhui_new_add_sheet(NHUIEditor *ed, const QPoint &hint);
NHUISheet *nhui_new_style_sheet(NHUIEditor *ed);
NHUISheet *nhui_new_options_sheet(NHUIEditor *ed);
NHUISheet *nhui_new_page_sheet(NHUIEditor *ed);
NHUISheet *nhui_new_look_sheet(NHUIEditor *ed);

#endif
