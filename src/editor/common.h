// Shared by the editor files in src/editor/: the widget kinds and their
// options, the drawing helpers, the status bar cog, the editor itself and the
// sheet base class. Free functions here are inline so any file can use them.

#ifndef NHUI_EDITOR_COMMON_H
#define NHUI_EDITOR_COMMON_H

#include "../input.h"
#include "../look.h"
#include "../lang.h"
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
#include <memory>
#include <NickelHook.h>

extern QDialog   *(*NHUI_CfmFactory_showTextEditDialog)(const QString &);
extern void       (*NHUI_TextEditField_ctor)(void *self, QDialog *dlg, int keyboardScript);
extern QLineEdit *(*NHUI_TextEditField_textEdit)(void *self);
extern void       (*NHUI_Cfm_setTitle)(QDialog *self, const QString &);
extern void       (*NHUI_Cfm_setAcceptButtonText)(QDialog *self, const QString &);
extern void       (*NHUI_Cfm_setRejectButtonText)(QDialog *self, const QString &);
extern void       (*NHUI_TextEditField_onLoadKeyboard)(void *self, int keyboardScript);

// --- widget kinds

// A table in a header: one copy, where the compiler can.
#if __cplusplus >= 201703L
#define NHUI_TABLE inline
#else
#define NHUI_TABLE
#endif

enum { NHUI_READING, NHUI_LIBRARY, NHUI_DEVICE, NHUI_NICKEL, NHUI_USER, NHUI_GROUPS };
static const char *const nhui_group_names[NHUI_GROUPS] = { "Reading|group", "Library", "Device", "Nickel", "Yours" };

NHUI_TABLE const struct NHUIKind {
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
    { "upnext",      "Up next",      NHUI_LIBRARY, 4, 2, "card" },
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
    { "nickel:slot1",     "Tile|nickel",  NHUI_NICKEL, 2, 3, nullptr },
    { "nickel:mybooks",   "My Books",     NHUI_NICKEL, 2, 2, nullptr },
    { "nickel:slot2",     "Tile|nickel",  NHUI_NICKEL, 2, 2, nullptr },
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

NHUI_TABLE const struct { const char *value, *label; } nhui_styles[] = {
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
    NHUI_OPT_PAPER,      // a stepper for the books read on paper, which every widget shares
    NHUI_OPT_MULTI,      // a list of strings, any of the choices
    NHUI_OPT_CLOCK,      // the clock's time / date pair
    NHUI_OPT_SOURCE,     // a shelf source, the collections included
    NHUI_OPT_IMAGE,      // an image file in the mod's folder
    NHUI_OPT_MORE,       // the row that opens the advanced ones
    NHUI_OPT_FONT,       // the choices, then the Kobo's fonts
    NHUI_OPT_TEXT,       // typed on the sheet's keyboard; choices is the placeholder
};

NHUI_TABLE const struct NHUIOptSpec {
    const char *type, *key;
    NHUIOptKind kind;
    const char *choices; // or the stepper's format, with %1 for the number
    const char *def;
    int min, max, step;
    const char *label; // a user widget's own; see nhui_opt_label()
    bool advanced;     // in the part of the sheet that starts closed
} nhui_builtin_opts[] = {
    { "clock",      "",        NHUI_OPT_CLOCK,     "both|Time + date;time|Time;date|Date", "both", 0, 0, 0 },
    { "clock",      "hours",   NHUI_OPT_CHOICE,    "|Auto;12|12-hour;24|24-hour", "", 0, 0, 0 },
    { "stats",      "metrics", NHUI_OPT_MULTI,     "finished|Finished;in_progress|Reading;time|Time read;library|Library;year|This year;streak|Streak;today|Today",
                                                   "finished,in_progress,time", 0, 0, 0 },
    { "current",    "cover",   NHUI_OPT_BOOL,      "|Auto;true|Show;false|Hide", "", 0, 0, 0 },
    { "current",    "book_title", NHUI_OPT_BOOL,   "true|Title;false|No title", "true", 0, 0, 0 },
    { "current",    "description", NHUI_OPT_BOOL,  "true|Description;false|No description", "false", 0, 0, 0 }, // on the card
    { "highlight",  "pick",    NHUI_OPT_CHOICE,    "daily|Daily;random|Random;latest|Latest", "daily", 0, 0, 0 },
    { "goal",       "goal",    NHUI_OPT_STEPPER,   "%1 books", "12", 1, 365, 1 },
    { "goal",       "period",  NHUI_OPT_CHOICE,    "year|Year;month|Month", "year", 0, 0, 0 },
    { "goal",       "paper",   NHUI_OPT_PAPER,     "%1 this year", "0", 0, 999, 1 },
    { "goal",       "display", NHUI_OPT_CHOICE,    "|Auto;ring|Ring;bar|Bar", "", 0, 0, 0 },
    { "week",       "days",    NHUI_OPT_INTCHOICE, "7|1 week;14|2 weeks;28|4 weeks", "7", 0, 0, 0 },
    { "week",       "goal_minutes", NHUI_OPT_STEPPER, "%1 min a day", "15", 5, 180, 5 },
    { "series",     "cover",   NHUI_OPT_BOOL,      "|Auto;true|Show;false|Hide", "", 0, 0, 0 },
    { "shelf",      "source",  NHUI_OPT_SOURCE,    "recent|Recent;reading|Reading;new|New;unread|Unread;finished|Finished", "recent", 0, 0, 0 },
    { "shelf",      "status",  NHUI_OPT_CHOICE,    "|All;unread|Unread;reading|Reading;finished|Finished", "", 0, 0, 0 }, // of a collection
    { "shelf",      "progress", NHUI_OPT_CHOICE,   "|Percentage;time|Time left", "", 0, 0, 0 },
    { "upnext",     "source",  NHUI_OPT_SOURCE,    "auto|Automatic", "auto", 0, 0, 0 },
    { "pace",       "days",    NHUI_OPT_INTCHOICE, "7|7 days;14|14 days;30|30 days", "14", 0, 0, 0 },
    { "pace",       "cover",   NHUI_OPT_BOOL,      "|Auto;true|Show;false|Hide", "", 0, 0, 0 },
    { "mosaic",     "source",  NHUI_OPT_SOURCE,    "year|This year;recent|Recent;unread|Unread;finished|Finished", "year", 0, 0, 0 },
    { "mosaic",     "status",  NHUI_OPT_CHOICE,    "|All;unread|Unread;reading|Reading;finished|Finished", "", 0, 0, 0 }, // of a collection
    { "rediscover", "source",  NHUI_OPT_CHOICE,    "unread|Unread;forgotten|Set aside;unfinished|Unfinished", "unread", 0, 0, 0 },
    { "rediscover", "pick",    NHUI_OPT_CHOICE,    "daily|Daily;random|Random;oldest|Oldest", "daily", 0, 0, 0 },
    { "collections","limit",   NHUI_OPT_STEPPER,   "%1 collections", "6", 1, 12, 1 },
    { "collections","order",   NHUI_OPT_CHOICE,    "|Last opened;name|Name", "", 0, 0, 0 },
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
    // Headings: empty is the widget's own, "None" removes it.
    { "shelf",      "title",   NHUI_OPT_TEXT,      "Heading", "", 0, 0, 0 },
    { "upnext",     "title",   NHUI_OPT_TEXT,      "Heading", "", 0, 0, 0 },
    { "mosaic",     "title",   NHUI_OPT_TEXT,      "Heading", "", 0, 0, 0 },
    { "highlight",  "title",   NHUI_OPT_TEXT,      "Heading", "", 0, 0, 0 },
    { "week",       "title",   NHUI_OPT_TEXT,      "Heading", "", 0, 0, 0 },
    { "rediscover", "title",   NHUI_OPT_TEXT,      "Heading", "", 0, 0, 0 },
    { "collections","title",   NHUI_OPT_TEXT,      "Heading", "", 0, 0, 0 },
    { "word",       "title",   NHUI_OPT_TEXT,      "Heading", "", 0, 0, 0 },
    { "author",     "title",   NHUI_OPT_TEXT,      "Heading", "", 0, 0, 0 },
    { "quote",      "title",   NHUI_OPT_TEXT,      "Heading", "", 0, 0, 0 },
    // Advanced: the same rows in the same order for every widget they do
    // something for.
    { "clock",      "align",   NHUI_OPT_CHOICE,    "left|Left;center|Centre;right|Right", "center", 0, 0, 0, nullptr, true },
    { "clock",      "font",    NHUI_OPT_FONT,      "|Same as Look", "", 0, 0, 0, nullptr, true },
    { "clock",      "text_size", NHUI_OPT_INTCHOICE, "|Same as Look;80|80%;100|100%;115|115%;130|130%;150|150%", "", 0, 0, 0, nullptr, true },
    { "stats",      "align",   NHUI_OPT_CHOICE,    "left|Left;center|Centre;right|Right", "left", 0, 0, 0, nullptr, true },
    { "stats",      "font",    NHUI_OPT_FONT,      "|Same as Look", "", 0, 0, 0, nullptr, true },
    { "stats",      "text_size", NHUI_OPT_INTCHOICE, "|Same as Look;80|80%;100|100%;115|115%;130|130%;150|150%", "", 0, 0, 0, nullptr, true },
    { "current",    "align",   NHUI_OPT_CHOICE,    "left|Left;center|Centre;right|Right", "left", 0, 0, 0, nullptr, true },
    { "current",    "font",    NHUI_OPT_FONT,      "|Same as Look", "", 0, 0, 0, nullptr, true },
    { "current",    "text_size", NHUI_OPT_INTCHOICE, "|Same as Look;80|80%;100|100%;115|115%;130|130%;150|150%", "", 0, 0, 0, nullptr, true },
    { "highlight",  "align",   NHUI_OPT_CHOICE,    "left|Left;center|Centre;right|Right", "left", 0, 0, 0, nullptr, true },
    { "highlight",  "font",    NHUI_OPT_FONT,      "|Same as Look", "", 0, 0, 0, nullptr, true },
    { "highlight",  "text_size", NHUI_OPT_INTCHOICE, "|Same as Look;80|80%;100|100%;115|115%;130|130%;150|150%", "", 0, 0, 0, nullptr, true },
    { "goal",       "align",   NHUI_OPT_CHOICE,    "left|Left;center|Centre;right|Right", "left", 0, 0, 0, nullptr, true },
    { "goal",       "font",    NHUI_OPT_FONT,      "|Same as Look", "", 0, 0, 0, nullptr, true },
    { "goal",       "text_size", NHUI_OPT_INTCHOICE, "|Same as Look;80|80%;100|100%;115|115%;130|130%;150|150%", "", 0, 0, 0, nullptr, true },
    { "series",     "align",   NHUI_OPT_CHOICE,    "left|Left;center|Centre;right|Right", "left", 0, 0, 0, nullptr, true },
    { "series",     "font",    NHUI_OPT_FONT,      "|Same as Look", "", 0, 0, 0, nullptr, true },
    { "series",     "text_size", NHUI_OPT_INTCHOICE, "|Same as Look;80|80%;100|100%;115|115%;130|130%;150|150%", "", 0, 0, 0, nullptr, true },
    { "upnext",     "align",   NHUI_OPT_CHOICE,    "left|Left;center|Centre;right|Right", "left", 0, 0, 0, nullptr, true },
    { "upnext",     "font",    NHUI_OPT_FONT,      "|Same as Look", "", 0, 0, 0, nullptr, true },
    { "upnext",     "text_size", NHUI_OPT_INTCHOICE, "|Same as Look;80|80%;100|100%;115|115%;130|130%;150|150%", "", 0, 0, 0, nullptr, true },
    { "pace",       "align",   NHUI_OPT_CHOICE,    "left|Left;center|Centre;right|Right", "left", 0, 0, 0, nullptr, true },
    { "pace",       "font",    NHUI_OPT_FONT,      "|Same as Look", "", 0, 0, 0, nullptr, true },
    { "pace",       "text_size", NHUI_OPT_INTCHOICE, "|Same as Look;80|80%;100|100%;115|115%;130|130%;150|150%", "", 0, 0, 0, nullptr, true },
    { "rediscover", "align",   NHUI_OPT_CHOICE,    "left|Left;center|Centre;right|Right", "left", 0, 0, 0, nullptr, true },
    { "rediscover", "font",    NHUI_OPT_FONT,      "|Same as Look", "", 0, 0, 0, nullptr, true },
    { "rediscover", "text_size", NHUI_OPT_INTCHOICE, "|Same as Look;80|80%;100|100%;115|115%;130|130%;150|150%", "", 0, 0, 0, nullptr, true },
    { "word",       "align",   NHUI_OPT_CHOICE,    "left|Left;center|Centre;right|Right", "left", 0, 0, 0, nullptr, true },
    { "word",       "font",    NHUI_OPT_FONT,      "|Same as Look", "", 0, 0, 0, nullptr, true },
    { "word",       "text_size", NHUI_OPT_INTCHOICE, "|Same as Look;80|80%;100|100%;115|115%;130|130%;150|150%", "", 0, 0, 0, nullptr, true },
    { "author",     "align",   NHUI_OPT_CHOICE,    "left|Left;center|Centre;right|Right", "left", 0, 0, 0, nullptr, true },
    { "author",     "font",    NHUI_OPT_FONT,      "|Same as Look", "", 0, 0, 0, nullptr, true },
    { "author",     "text_size", NHUI_OPT_INTCHOICE, "|Same as Look;80|80%;100|100%;115|115%;130|130%;150|150%", "", 0, 0, 0, nullptr, true },
    { "chapter",    "align",   NHUI_OPT_CHOICE,    "left|Left;center|Centre;right|Right", "left", 0, 0, 0, nullptr, true },
    { "chapter",    "font",    NHUI_OPT_FONT,      "|Same as Look", "", 0, 0, 0, nullptr, true },
    { "chapter",    "text_size", NHUI_OPT_INTCHOICE, "|Same as Look;80|80%;100|100%;115|115%;130|130%;150|150%", "", 0, 0, 0, nullptr, true },
    { "quote",      "align",   NHUI_OPT_CHOICE,    "left|Left;center|Centre;right|Right", "left", 0, 0, 0, nullptr, true },
    { "quote",      "font",    NHUI_OPT_FONT,      "|Same as Look", "", 0, 0, 0, nullptr, true },
    { "quote",      "text_size", NHUI_OPT_INTCHOICE, "|Same as Look;80|80%;100|100%;115|115%;130|130%;150|150%", "", 0, 0, 0, nullptr, true },
    { "shelf",      "align",   NHUI_OPT_CHOICE,    "left|Left;center|Centre;right|Right", "left", 0, 0, 0, nullptr, true },
    { "shelf",      "font",    NHUI_OPT_FONT,      "|Same as Look", "", 0, 0, 0, nullptr, true },
    { "shelf",      "text_size", NHUI_OPT_INTCHOICE, "|Same as Look;80|80%;100|100%;115|115%;130|130%;150|150%", "", 0, 0, 0, nullptr, true },
    { "shelf",      "limit",   NHUI_OPT_STEPPER,   "%1", "0", 0, 24, 1, nullptr, true },
    { "mosaic",     "align",   NHUI_OPT_CHOICE,    "|Auto;left|Left;center|Centre;right|Right", "", 0, 0, 0, nullptr, true },
    { "mosaic",     "font",    NHUI_OPT_FONT,      "|Same as Look", "", 0, 0, 0, nullptr, true },
    { "mosaic",     "text_size", NHUI_OPT_INTCHOICE, "|Same as Look;80|80%;100|100%;115|115%;130|130%;150|150%", "", 0, 0, 0, nullptr, true },
    { "mosaic",     "limit",   NHUI_OPT_STEPPER,   "%1", "0", 0, 60, 1, nullptr, true },
    { "week",       "font",    NHUI_OPT_FONT,      "|Same as Look", "", 0, 0, 0, nullptr, true },
    { "week",       "text_size", NHUI_OPT_INTCHOICE, "|Same as Look;80|80%;100|100%;115|115%;130|130%;150|150%", "", 0, 0, 0, nullptr, true },
    { "collections","font",    NHUI_OPT_FONT,      "|Same as Look", "", 0, 0, 0, nullptr, true },
    { "collections","text_size", NHUI_OPT_INTCHOICE, "|Same as Look;80|80%;100|100%;115|115%;130|130%;150|150%", "", 0, 0, 0, nullptr, true },
    { "calendar",   "font",    NHUI_OPT_FONT,      "|Same as Look", "", 0, 0, 0, nullptr, true },
    { "calendar",   "text_size", NHUI_OPT_INTCHOICE, "|Same as Look;80|80%;100|100%;115|115%;130|130%;150|150%", "", 0, 0, 0, nullptr, true },
    { "battery",    "font",    NHUI_OPT_FONT,      "|Same as Look", "", 0, 0, 0, nullptr, true },
    { "battery",    "text_size", NHUI_OPT_INTCHOICE, "|Same as Look;80|80%;100|100%;115|115%;130|130%;150|150%", "", 0, 0, 0, nullptr, true },
    { "actions",    "font",    NHUI_OPT_FONT,      "|Same as Look", "", 0, 0, 0, nullptr, true },
    { "actions",    "text_size", NHUI_OPT_INTCHOICE, "|Same as Look;80|80%;100|100%;115|115%;130|130%;150|150%", "", 0, 0, 0, nullptr, true },
    { "label",      "align",   NHUI_OPT_CHOICE,    "left|Left;center|Centre;right|Right", "left", 0, 0, 0, nullptr, true },
    { "label",      "font",    NHUI_OPT_FONT,      "|Same as Look", "", 0, 0, 0, nullptr, true },
    { "image",      "align",   NHUI_OPT_CHOICE,    "left|Left;center|Centre;right|Right", "center", 0, 0, 0, nullptr, true },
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
        for (const NHUIUserWidget *u : nhui_user_widgets()) {
            QList<QByteArray> own;
            for (const NHUIUserWidget::Opt &o : u->opts) {
                own << o.key;
                const NHUIOptKind k = o.kind == "bool" ? NHUI_OPT_BOOL : o.kind == "number" ? NHUI_OPT_STEPPER
                                    : o.kind == "text" ? NHUI_OPT_TEXT : o.kind == "books" ? NHUI_OPT_SOURCE : NHUI_OPT_CHOICE;
                all->append({ u->typeU.constData(), o.key.constData(), k, o.choices.constData(), o.def.constData(),
                              o.min, o.max, o.step,
                              o.label.isEmpty() ? nullptr : o.label.constData(), false });
            }
            // Advanced, as for the mod's own: the rows that do something for it.
            for (NHUIOptSpec s : nhui_builtin_opts) {
                if (!s.advanced || qstrcmp(s.type, "current") != 0 || own.contains(s.key)) continue;
                const QByteArray k = s.key;
                if (k == "font" ? !u->usesText : k == "text_size" ? !u->usesSizes : k != "align" || !u->aligns) continue;
                s.type = u->typeU.constData();
                all->append(s);
            }
        }
    }
    return *all;
}

struct NHUIChoice { QString value, label; };

inline QList<NHUIChoice> nhui_choices(const char *spec) {
    QList<NHUIChoice> out;
    for (const QString &item : QString::fromUtf8(spec).split(QLatin1Char(';'), Qt::SkipEmptyParts)) {
        const int bar = item.indexOf(QLatin1Char('|'));
        out.append({ item.left(bar), nhui_tr(item.mid(bar + 1).toUtf8().constData()) });
    }
    return out;
}

// What an option is called on the Options sheet. A switch is named after its
// "on" choice.
inline QString nhui_opt_label(const NHUIOptSpec &spec) {
    if (spec.label) return QString::fromUtf8(spec.label);
    if (spec.advanced && qstrcmp(spec.key, "limit") == 0) return nhui_tr("Covers");
    static const struct { const char *key, *label; } names[] = {
        { "", "Show" }, { "metrics", "Show" }, { "limit", "Show" }, { "pick", "Pick" }, { "align", "Align" },
        { "hours", "Hours" }, { "cover", "Cover" }, { "goal", "Goal" }, { "goal_minutes", "Goal" },
        { "period", "Period" }, { "days", "Period" }, { "display", "Progress" }, { "source", "Books" },
        { "author", "Author" }, { "actions", "Show" }, { "file", "Image" }, { "mode", "Scale" },
        { "opacity", "Strength" }, { "text", "Text" }, { "size", "Size" }, { "title", "Heading" },
        { "font", "Font" }, { "text_size", "Text size" }, { "status", "Status" }, { "order", "Order" }, { "paper", "Paper books" },
    };
    if (spec.kind == NHUI_OPT_BOOL && qstrncmp(spec.choices, "true|", 5) == 0)
        return nhui_choices(spec.choices).first().label;
    for (const auto &n : names)
        if (qstrcmp(spec.key, n.key) == 0) return nhui_tr(n.label);
    QString k = QString::fromUtf8(spec.key).replace(QLatin1Char('_'), QLatin1Char(' '));
    if (!k.isEmpty()) k[0] = k[0].toUpper();
    return nhui_tr(k.toUtf8().constData());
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
    if (!NHUIInput::image(r)) return {};
    r.setAutoTransform(true);
    QSize s = r.size();
    if (s.isValid()) {
        s.scale(box * 2, Qt::KeepAspectRatioByExpanding);
        if (s.width() > 2048 || s.height() > 2048) s.scale(2048, 2048, Qt::KeepAspectRatio);
        r.setScaledSize(s);
    }
    return r.read();
}

// --- drawing helpers
//
// The sheets follow Nickel's own style sheets and pictures (read from the
// firmware, for the 1072 px wide screens): serif text at 29 px, values and
// buttons in italics, #d9d9d9 buttons that turn black when chosen, rows of
// 80 px with a line under each, square corners. Sizes here are half that, in
// units of a 536 px wide screen.

inline QFont nhui_ui_font(qreal px, bool bold = false) {
    QFont f(nhui_sans_family());
    f.setPixelSize(qMax(8, qRound(px * nhui_accessibility_scale())));
    f.setBold(bold);
    return f;
}

inline QFont nhui_serif_font(qreal px, bool italic = false) {
    QFont f(nhui_title_family());
    f.setPixelSize(qMax(8, qRound(px * nhui_accessibility_scale())));
    f.setItalic(italic);
    return f;
}

static const QColor NHUI_GREY(0xd9, 0xd9, 0xd9), NHUI_LINE(0x66, 0x66, 0x66), NHUI_DIM(0x99, 0x99, 0x99);

inline void nhui_hline(QPainter &p, qreal x1, qreal x2, qreal y, const QColor &c = Qt::black) {
    p.fillRect(QRect(qRound(x1), qRound(y), qRound(x2 - x1), 1), c);
}

// One of Nickel's own pictures at its own size (each screen size has its own
// set), centred on c. False when this firmware lacks it.
inline bool nhui_native(QPainter &p, const char *name, const QPointF &c, bool mirror = false, bool flip = false) {
    static QHash<QString, QPixmap> cache;
    const QString path = QStringLiteral(":/images/") + QLatin1String(name) + QStringLiteral(".png");
    auto it = cache.constFind(path);
    if (it == cache.constEnd()) it = cache.insert(path, QPixmap(path));
    const QPixmap &pm = *it;
    if (pm.isNull()) return false;
    p.save();
    p.translate(qRound(c.x()), qRound(c.y()));
    p.scale(mirror ? -1 : 1, flip ? -1 : 1);
    p.drawPixmap(-pm.width() / 2, -pm.height() / 2, pm);
    p.restore();
    return true;
}

// Nickel's button: grey with italic text, black when on.
inline void nhui_button(QPainter &p, const QRectF &r, const QString &text, bool on, qreal s,
                        bool enabled = true, const QFont *font = nullptr) {
    p.fillRect(r.toAlignedRect(), on ? (enabled ? QColor(Qt::black) : NHUI_DIM) : NHUI_GREY);
    p.setPen(on ? QColor(Qt::white) : enabled ? QColor(Qt::black) : NHUI_DIM);
    p.setFont(font ? *font : nhui_serif_font(14.5 * s, true));
    p.drawText(r, Qt::AlignCenter, text);
}

// A picture to pick: a thin edge, or a heavy one when chosen, as in Nickel's
// page turn settings.
inline void nhui_frame(QPainter &p, const QRectF &r, bool on, qreal s) {
    const QRect o = r.toAlignedRect();
    const int w = on ? qMax(2, qRound(3 * s)) : 1;
    const QColor c = on ? QColor(Qt::black) : NHUI_LINE;
    p.fillRect(QRect(o.left(), o.top(), o.width(), w), c);
    p.fillRect(QRect(o.left(), o.bottom() - w + 1, o.width(), w), c);
    p.fillRect(QRect(o.left(), o.top(), w, o.height()), c);
    p.fillRect(QRect(o.right() - w + 1, o.top(), w, o.height()), c);
}

// A colour to pick, ringed when chosen.
inline void nhui_swatch(QPainter &p, const QPointF &c, qreal d, const QColor &col, bool on, qreal s) {
    p.setBrush(Qt::NoBrush);
    if (on) {
        p.setPen(QPen(Qt::black, 2 * s));
        p.drawEllipse(c, d / 2 + 4.5 * s, d / 2 + 4.5 * s);
    }
    p.setPen(QPen(Qt::black, qMax<qreal>(1, 0.5 * s)));
    p.setBrush(col);
    p.drawEllipse(c, d / 2, d / 2);
}

inline void nhui_switch(QPainter &p, const QPointF &c, bool on, qreal s) {
    if (nhui_native(p, on ? "widgets/switch_on" : "widgets/switch_off", c)) return;
    const QRectF r(c.x() - 22 * s, c.y() - 12 * s, 44 * s, 24 * s);
    p.setPen(QPen(Qt::black, s));
    p.setBrush(on ? Qt::black : Qt::white);
    p.drawRoundedRect(r, 12 * s, 12 * s);
    p.setBrush(Qt::white);
    p.drawEllipse(QPointF(on ? r.right() - 12 * s : r.left() + 12 * s, c.y()), 11 * s, 11 * s);
}

inline void nhui_icon_check(QPainter &p, const QPointF &c, qreal s, const QColor &col = Qt::black) {
    if (col == Qt::black && nhui_native(p, "menu/menu_checkmark_off", c)) return;
    p.setPen(QPen(col, 1.5 * s, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    QPainterPath path(c + QPointF(-4.5 * s, 0));
    path.lineTo(c + QPointF(-1.2 * s, 3.5 * s));
    path.lineTo(c + QPointF(4.8 * s, -3.5 * s));
    p.setBrush(Qt::NoBrush);
    p.drawPath(path);
}

inline void nhui_checkbox(QPainter &p, const QPointF &c, bool on, qreal s) {
    if (nhui_native(p, on ? "widgets/settings_checkbox_on" : "widgets/settings_checkbox_off", c)) return;
    p.setPen(QPen(Qt::black, 1.5 * s));
    p.setBrush(on ? Qt::black : Qt::white);
    p.drawRect(QRectF(c.x() - 7 * s, c.y() - 7 * s, 14 * s, 14 * s));
    if (on) nhui_icon_check(p, c, s, Qt::white);
}

inline void nhui_icon_close(QPainter &p, const QPointF &c, qreal s) {
    if (nhui_native(p, "search/global_close", c)) return;
    p.setPen(QPen(Qt::black, 1.4 * s, Qt::SolidLine, Qt::RoundCap));
    const qreal d = 7 * s;
    p.drawLine(c + QPointF(-d, -d), c + QPointF(d, d));
    p.drawLine(c + QPointF(d, -d), c + QPointF(-d, d));
}

inline void nhui_icon_plus(QPainter &p, const QPointF &c, qreal s, qreal d, const QColor &col = Qt::black) {
    p.setPen(QPen(col, 2.6 * s, Qt::SolidLine, Qt::RoundCap));
    p.drawLine(c + QPointF(-d, 0), c + QPointF(d, 0));
    p.drawLine(c + QPointF(0, -d), c + QPointF(0, d));
}

// The + and - of a stepper; greyed at the end of its range.
inline void nhui_icon_step(QPainter &p, const QPointF &c, bool plus, bool enabled, qreal s) {
    const char *names[2][2] = { { "reading/minus_disabled", "reading/minus" }, { "reading/plus_disabled", "reading/plus" } };
    if (nhui_native(p, names[plus][enabled], c)) return;
    p.setPen(QPen(enabled ? QColor(Qt::black) : NHUI_DIM, 1.5 * s, Qt::SolidLine, Qt::RoundCap));
    p.drawLine(c + QPointF(-6 * s, 0), c + QPointF(6 * s, 0));
    if (plus) p.drawLine(c + QPointF(0, -6 * s), c + QPointF(0, 6 * s));
}

// The arrow of a drop-down.
inline void nhui_icon_drop(QPainter &p, const QPointF &c, bool open, qreal s) {
    if (nhui_native(p, open ? "menu/filter_arrow_selected" : "menu/filter_arrow", c, false, open)) return;
    const qreal d = (open ? -2.5 : 2.5) * s;
    p.setPen(QPen(open ? Qt::white : Qt::black, s, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.drawLine(c + QPointF(-5 * s, -d), c + QPointF(0, d));
    p.drawLine(c + QPointF(0, d), c + QPointF(5 * s, -d));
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
    if (nhui_native(p, "folders/folder", r.center())) return;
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

// The arrows beside a page number.
inline void nhui_icon_chevron(QPainter &p, const QPointF &c, bool left, bool enabled, qreal s) {
    p.save();
    if (!enabled) p.setOpacity(0.35);
    if (!nhui_native(p, "reading/global_backward", c, !left)) {
        const qreal d = 8 * s, dx = left ? d / 2 : -d / 2;
        p.setPen(QPen(Qt::black, 1.4 * s, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawLine(c + QPointF(dx, -d), c + QPointF(-dx, 0));
        p.drawLine(c + QPointF(-dx, 0), c + QPointF(dx, d));
    }
    p.restore();
}

inline void nhui_icon_page(QPainter &p, const QRectF &r, const QColor &col, qreal s) {
    p.setPen(QPen(col, 2 * s));
    p.setBrush(Qt::NoBrush);
    p.drawRoundedRect(r, 2 * s, 2 * s);
    const qreal y = r.top() + r.height() * 0.28;
    p.drawLine(QPointF(r.left(), y), QPointF(r.right(), y));
    p.drawLine(QPointF(r.center().x(), y), QPointF(r.center().x(), r.bottom()));
}

// A light grey to show widgets on, so white and see-through looks both show.
inline void nhui_backdrop(QPainter &p, const QRectF &r) { p.fillRect(r.toAlignedRect(), QColor(0xee, 0xee, 0xee)); }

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
        setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Expanding);
        for (const char *name : { "lightIcon", "wifiIcon", "syncIcon", "searchIcon" })
            if (QWidget *w = parent->findChild<QWidget*>(QLatin1String(name), Qt::FindDirectChildrenOnly)) {
                icons << w;
                w->installEventFilter(this);
            }
        fit();
    }
    bool eventFilter(QObject *obj, QEvent *event) override {
        const QEvent::Type t = event->type();
        if (t == QEvent::Resize || t == QEvent::Move || t == QEvent::Show || t == QEvent::Hide) fit();
        return QWidget::eventFilter(obj, event);
    }
    void setActive(bool a) { if (a != active) { active = a; update(); } }
    bool isFor(const NHUIEditor *e) const { return ed == e; }
    QSize sizeHint() const override { return { wide, 0 }; }
    QSize minimumSizeHint() const override { return { narrow, 0 }; }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        // Nickel draws a square icon at the bottom of each one's touch area.
        const QWidget *like = neighbour();
        const qreal side = like ? qMin(wide, qMin(like->width(), like->height())) : 70;
        const QPointF c(width() / 2.0, like ? like->y() - y() + like->height() - side / 2 : (36 + height()) / 2.0);
        // Nickel's own gear (from its reading menu), so the cog matches the
        // other status bar icons; its "hit" version is the editing state.
        static const QPixmap normal(QStringLiteral(":/images/reading/settings_gear.png"));
        static const QPixmap hit(QStringLiteral(":/images/reading/settings_gear_hit.png"));
        const QPixmap &pm = active ? hit : normal;
        if (!pm.isNull()) {
            p.setRenderHint(QPainter::SmoothPixmapTransform);
            p.drawPixmap(QRectF(c.x() - side / 2, c.y() - side / 2, side, side), pm, QRectF(pm.rect()));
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
    // The icon to match. Any of them can be hidden, by Nickel or by the Look sheet.
    QWidget *neighbour() const {
        for (const QPointer<QWidget> &w : icons)
            if (w && !w->isHidden() && w->width() > 0 && w->height() > 0) return w;
        return nullptr;
    }
    // Takes the size the icon asks for, never the one the layout gave it: the
    // layout shares the room between the two, so copying that went round forever.
    void fit() {
        const QWidget *like = neighbour();
        // Square: Search is wider than the others, for the room to its right.
        const QSize hint = like ? like->sizeHint() : QSize(70, 70);
        const int w = qMin(hint.width(), hint.height()), n = like ? qMin(w, like->minimumSizeHint().width()) : 0;
        if (w != wide || n != narrow) {
            wide = w;
            narrow = n;
            updateGeometry();
        }
        update();
    }

    NHUIEditor *ed;
    QList<QPointer<QWidget>> icons;
    int wide = 70, narrow = 0;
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
    ~NHUIEditor() override;

    void cogTapped() { if (editing) finish(); else begin(); }

    NHUIHome *home;
    QWidget *view;
    bool editing = false;

    // Selection and the layout, by index into the document's widgets.
    int sel = -1;
    bool resizeArmed = false;

    qreal scale() const {
        const QWidget *win = window();
        return qMin(win->width(), win->height()) / 536.0;
    }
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

    void pushUndo() { undo.append({ home->whole(), home->page() }); }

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
        const Undo before{ home->whole(), home->page() };
        QRect spot = findSpot(k->w, k->h, hint);
        if (!spot.isValid()) { // this page is full: the last one, or a new one after it
            showPage(home->pageCount() - 1);
            spot = findSpot(k->w, k->h, QPoint(-1, -1));
            if (!spot.isValid()) {
                home->addPage();
                showPage(home->pageCount() - 1);
                spot = findSpot(k->w, k->h, QPoint(-1, -1));
            }
            if (!spot.isValid()) return;
            nh_log("editor: no room for %s, so it goes on page %d", k->type, home->page() + 1);
        }
        QJsonObject o{{ QStringLiteral("type"), type },
                      { QStringLiteral("x"), spot.x() }, { QStringLiteral("y"), spot.y() },
                      { QStringLiteral("w"), spot.width() }, { QStringLiteral("h"), spot.height() }};
        if (type == QLatin1String("image")) {
            for (const QString &f : nhui_images())
                if (!f.startsWith(QLatin1String("wallpaper"))) { o[QStringLiteral("file")] = f; break; }
        } else if (type == QLatin1String("label")) {
            o[QStringLiteral("text")] = nhui_tr("Home");
        }
        QJsonObject d = home->doc();
        QJsonArray ws = d.value(QStringLiteral("widgets")).toArray();
        ws.append(o);
        d[QStringLiteral("widgets")] = ws;
        undo.append(before); // undoing takes the new page away too
        rebuild(d);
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

    // Takes every page away and leaves Nickel's Home, for good.
    void resetHome() { resetting = true; finish(); }

    void undoLast() {
        if (undo.isEmpty()) return;
        const Undo u = undo.takeLast();
        const bool here = u.page == home->page() && u.whole.value(QStringLiteral("pages")) == home->whole().value(QStringLiteral("pages"));
        home->load(u.whole, u.page);
        if (!here || sel >= widgets().size()) sel = -1;
        resizeArmed = false;
        raiseUi();
        updateUi();
    }

    // --- pages

    // The next page, or a new empty one after the last. A selected widget
    // comes along, to be put down there.
    void turnPage(int by) {
        const int to = home->page() + by;
        if (to < 0) return;
        if (to >= home->pageCount()) {
            if (widgets().isEmpty() || to >= NHUIInput::pages) return;
            home->addPage();
        }
        if (sel >= 0) {
            carried = sel;
            carriedFrom = home->page();
        }
        showPage(to);
    }

    void showPage(int i) {
        sel = -1;
        resizeArmed = false;
        home->showPage(i);
        raiseUi();
        updateUi();
    }

    bool carrying() const { return carried >= 0; }

    // Puts the carried widget down on this page: over cell if it can, else in
    // the first free spot.
    void putDown(const QPoint &cell) {
        const int i = carried, from = carriedFrom;
        if (i < 0) return;
        if (from == home->page()) {
            carried = -1;
            sel = i;
            if (cell.x() >= 0) moveToCell(cell);
            updateUi();
            return;
        }
        QJsonObject src = home->pageDoc(from);
        QJsonArray ws = src.value(QStringLiteral("widgets")).toArray();
        QJsonObject o = ws.at(i).toObject();
        const QRect r = findSpot(o.value(QStringLiteral("w")).toInt(1), o.value(QStringLiteral("h")).toInt(1), cell);
        if (!r.isValid()) return; // this page is full
        carried = -1;
        pushUndo();
        ws.removeAt(i);
        src[QStringLiteral("widgets")] = ws;
        home->setPageDoc(from, src);
        o[QStringLiteral("x")] = r.x(); o[QStringLiteral("y")] = r.y();
        o[QStringLiteral("w")] = r.width(); o[QStringLiteral("h")] = r.height();
        QJsonObject d = home->doc();
        ws = d.value(QStringLiteral("widgets")).toArray();
        ws.append(o);
        d[QStringLiteral("widgets")] = ws;
        rebuild(d);
        sel = ws.size() - 1;
        updateUi();
    }

    // Back to where it came from.
    void cancelCarry() {
        const int i = carried;
        carried = -1;
        showPage(carriedFrom);
        sel = i;
        updateUi();
    }

    void addPage() {
        if (!home->pageDoc(home->pageCount() - 1).value(QStringLiteral("widgets")).toArray().isEmpty())
            home->addPage();
        showPage(home->pageCount() - 1);
    }
    void removePage() {
        if (home->pageCount() < 2) return;
        pushUndo();
        sel = -1;
        home->removePage();
        raiseUi();
        updateUi();
    }
    void movePage(int by) {
        if (home->page() + by < 0 || home->page() + by >= home->pageCount()) return;
        pushUndo();
        home->movePage(by);
        raiseUi();
        updateUi();
    }

    void makeDefault() {
        pushUndo();
        home->setDefaultPage(home->page());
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
    QPointer<NHUIEditBar> bar;
    QPointer<NHUISheet> sheet;
    bool resetting = false;
    struct Undo { QJsonObject whole; int page; };
    QList<Undo> undo;
    int carried = -1, carriedFrom = 0; // a widget on its way to another page
    QJsonObject original;
    QByteArray originalConfig;
    bool wasClassic = false;

    friend class NHUIOverlay;
};

// --- sheets

// A drop-down list, like Nickel's Sort and Filter menus: a black outline, a
// line between choices and a tick by the current one.
class NHUIMenu : public QWidget {
public:
    static constexpr qreal RowH = 35;

    // anchor: the drop-down's label, in the window's coordinates. A list too
    // long for the screen comes in pages, opening on the current choice's.
    // fonts, when given: the font each label names, to draw it in ("" for none).
    NHUIMenu(QWidget *win, const QRect &anchor, const QStringList &labels, int current, qreal s,
             std::function<void(int)> done, const QStringList &fonts = QStringList())
        : QWidget(win), labels(labels), fonts(fonts), current(current), s(s), done(std::move(done)) {
        setObjectName(QStringLiteral("nhuiMenu"));
        const QFontMetrics fm(nhui_serif_font(14.5 * s, true));
        int w = qMax(anchor.width(), qRound(150 * s));
        for (const QString &l : labels) w = qMax(w, fm.horizontalAdvance(l) + qRound(66 * s));
        w = qMin(w, win->width() - qRound(44 * s));
        rows = labels.size();
        const int fit = int((win->height() - 60 * s) / (RowH * s));
        if (rows > fit) {
            rows = fit - 1; // the last row turns the pages
            w = qMax(w, qRound(230 * s));
            page = qMax(0, current) / rows;
        }
        const int h = qRound((rows + (pages() > 1 ? 1 : 0)) * RowH * s + 10 * s);
        above = anchor.bottom() + 1 + h > win->height() - qRound(8 * s);
        const int y = above ? qMax(qRound(8 * s), anchor.top() - h) : anchor.bottom() + 1;
        setGeometry(qMax(0, anchor.right() + 1 - w), y, w, h);
        show();
        raise();
    }
    bool above = false;

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.fillRect(rect(), Qt::black);
        const int b = qMax(1, qRound(s));
        p.fillRect(rect().adjusted(b, b, -b, -b), Qt::white);
        const QFont plain = nhui_serif_font(14.5 * s, true);
        const auto rowRect = [this](int row) { return QRectF(5 * s, 5 * s + row * RowH * s, width() - 10 * s, RowH * s); };
        const int first = page * rows, end = qMin(first + rows, int(labels.size()));
        for (int i = first; i < end; i++) {
            const QRectF r = rowRect(i - first);
            if (i == current) nhui_icon_check(p, QPointF(r.left() + 15 * s, r.center().y()), s);
            p.setPen(Qt::black);
            const QRectF t = r.adjusted(33 * s, 0, -11 * s, 0);
            const QString font = fonts.value(i);
            p.setFont(font.isEmpty() ? plain : nhui_font_sample(font, labels[i], qRound(14.5 * s)));
            p.drawText(t, Qt::AlignVCenter | Qt::AlignLeft,
                       p.fontMetrics().elidedText(labels[i], Qt::ElideRight, int(t.width())));
            if (i + 1 < end || pages() > 1) nhui_hline(p, r.left(), r.right(), r.bottom(), NHUI_LINE);
        }
        if (pages() > 1) {
            const QRectF r = rowRect(rows);
            p.setPen(Qt::black);
            p.setFont(plain);
            p.drawText(r, Qt::AlignCenter, nhui_tr("Page %1 of %2").arg(page + 1).arg(pages()));
            for (int dir : { -1, 1 }) {
                if (page + dir < 0 || page + dir >= pages()) continue;
                const QPointF c(dir < 0 ? r.left() + 22 * s : r.right() - 22 * s, r.center().y());
                p.setRenderHint(QPainter::Antialiasing);
                p.setPen(QPen(Qt::black, 1.5 * s, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
                p.drawPolyline(QPolygonF() << c + QPointF(-3 * dir * s, -6 * s) << c + QPointF(3 * dir * s, 0) << c + QPointF(-3 * dir * s, 6 * s));
            }
        }
    }
    void mousePressEvent(QMouseEvent *ev) override { ev->accept(); }
    void mouseReleaseEvent(QMouseEvent *ev) override {
        ev->accept();
        const int row = int((ev->position().y() - 5 * s) / (RowH * s)), i = page * rows + row;
        if (!rect().contains(ev->position().toPoint()) || row < 0) return;
        if (pages() > 1 && row >= rows) {
            const int to = qBound(0, page + (ev->position().x() < width() / 2.0 ? -1 : 1), pages() - 1);
            if (to != page) { page = to; update(); }
            return;
        }
        if (i >= labels.size()) return;
        QTimer::singleShot(0, this, [this, i] {
            const auto d = done; // this may delete us
            d(i);
        });
    }

private:
    int pages() const { return rows > 0 ? (labels.size() + rows - 1) / rows : 1; }

    QStringList labels, fonts;
    int current, rows = 0, page = 0;
    qreal s;
    std::function<void(int)> done;
};

// A panel over the bottom of the screen: a heading and a close button, then
// the body. Subclasses draw their body and register tap targets with hit()
// while painting. Heights are in units of a 536 px wide screen.
class NHUISheet : public QWidget {
public:
    static constexpr qreal HeadH = 52, RowH = 43;

    NHUISheet(NHUIEditor *ed, qreal height) : QWidget(ed->window()), ed(ed) {
        setObjectName(QStringLiteral("nhuiSheet"));
        setHeight(height);
    }
    ~NHUISheet() override { closeMenu(); }
    qreal s() const { return ed->scale(); }
    void open() { raise(); show(); }
    void raiseAll() { raise(); if (menu) menu->raise(); }
    void reflow() {
        closeMenu();
        setHeight(requestedHeight);
    }
    void setHeight(qreal h) {
        requestedHeight = h;
        const QWidget *win = ed->window();
        const int margin = win->width() > win->height() ? 0 : qRound(120 * s());
        const int px = qMin(qRound(h * s()), win->height() - margin);
        setGeometry(0, win->height() - px, win->width(), px);
        update();
    }

protected:
    qreal requestedHeight = 0;
    virtual QString title() const { return QString(); }
    virtual void paintBody(QPainter &p, const QRectF &body) = 0;
    virtual void tapped(int id) = 0;
    // The heading, left of the close button.
    virtual void paintHeader(QPainter &p, const QRectF &r) {
        p.setPen(Qt::black);
        p.setFont(nhui_serif_font(23 * s()));
        p.drawText(r, Qt::AlignVCenter | Qt::AlignLeft, title());
    }

    void hit(const QRectF &r, int id) { hits.append({ r, id }); }

    // --- rows, as in Nickel's settings: a name on the left, its value on the
    // right and a line underneath.

    QRectF rowAt(const QRectF &body, qreal y) const { return QRectF(body.left(), y, body.width(), RowH * s()); }

    void rowLabel(QPainter &p, const QRectF &row, const QString &text, bool enabled = true) {
        p.setPen(enabled ? QColor(Qt::black) : NHUI_DIM);
        p.setFont(nhui_serif_font(14.5 * s()));
        p.drawText(row, Qt::AlignVCenter | Qt::AlignLeft, text);
    }

    void rowLine(QPainter &p, const QRectF &row) { nhui_hline(p, row.left(), row.right(), row.bottom() - 1); }

    void switchRow(QPainter &p, const QRectF &row, const QString &label, bool on, int id) {
        rowLabel(p, row, label);
        nhui_switch(p, QPointF(row.right() - 23.5 * s(), row.center().y()), on, s());
        p.setPen(Qt::black);
        p.setFont(nhui_ui_font(12.5 * s()));
        p.drawText(row.adjusted(0, 0, -58 * s(), 0), Qt::AlignVCenter | Qt::AlignRight,
                   on ? nhui_tr("ON") : nhui_tr("OFF"));
        hit(row, id);
    }

    // A row that opens and closes the ones under it.
    void moreRow(QPainter &p, const QRectF &row, bool open, int id) {
        rowLabel(p, row, nhui_tr("Advanced"));
        const QPointF c(row.right() - 16 * s(), row.center().y());
        const qreal d = (open ? -2.5 : 2.5) * s();
        p.save();
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(QPen(Qt::black, 1.4 * s(), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawLine(c + QPointF(-6 * s(), -d), c + QPointF(0, d));
        p.drawLine(c + QPointF(0, d), c + QPointF(6 * s(), -d));
        p.restore();
        hit(row, id);
    }

    // The width of each button when labels are shown side by side.
    qreal buttonWidth(const QStringList &labels) const {
        const QFontMetrics fm(nhui_serif_font(14.5 * s(), true));
        qreal w = 48 * s();
        for (const QString &l : labels) w = qMax(w, fm.horizontalAdvance(l) + 22 * s());
        return w;
    }
    bool buttonsFit(const QStringList &labels, const QString &label, qreal width) const {
        return labels.size() * buttonWidth(labels)
            <= width - QFontMetrics(nhui_serif_font(14.5 * s())).horizontalAdvance(label) - 14 * s();
    }

    // A few choices, all in view: buttons side by side, the current one black.
    void buttonRow(QPainter &p, const QRectF &row, const QString &label, const QStringList &labels, int current,
                   int base, bool enabled = true, const QList<QFont> &fonts = {}) {
        rowLabel(p, row, label, enabled);
        const qreal w = buttonWidth(labels), h = 35 * s(), gap = qMax<qreal>(1, s());
        qreal x = row.right() - labels.size() * w;
        for (int i = 0; i < labels.size(); i++, x += w) {
            const QRectF r(x + gap, row.center().y() - h / 2, w - gap, h);
            nhui_button(p, r, labels[i], i == current, s(), enabled, i < fonts.size() ? &fonts[i] : nullptr);
            if (enabled) hit(r, base + i);
        }
    }

    // What a font row shows: a name, or one of Kobo's two from a file.
    static QString fontLabel(const QString &font) {
        return font == QLatin1String("serif") ? nhui_tr("Serif") : font == QLatin1String("sans") ? nhui_tr("Sans") : font;
    }

    // Many choices: the current one, and a list on tap (openMenu). With font,
    // the current one is drawn in it.
    QRectF dropRow(QPainter &p, const QRectF &row, const QString &label, const QString &value, int id,
                   const QString &font = QString()) {
        rowLabel(p, row, label);
        const QFont f = font.isEmpty() ? nhui_serif_font(14.5 * s(), true) : nhui_font_sample(font, value, qRound(14.5 * s()));
        const QFontMetrics fm(f);
        const QString v = fm.elidedText(value, Qt::ElideRight, int(row.width() * 0.6));
        const qreal w = fm.horizontalAdvance(v) + 46 * s();
        const qreal h = 35 * s();
        const QRectF r(row.right() - w, row.center().y() - h / 2, w, h);
        const bool open = menu && menuId == id;
        if (open) p.fillRect(r.toAlignedRect(), Qt::black);
        p.setPen(open ? Qt::white : Qt::black);
        p.setFont(f);
        p.drawText(r.adjusted(11 * s(), 0, 0, 0), Qt::AlignVCenter | Qt::AlignLeft, v);
        nhui_icon_drop(p, QPointF(r.right() - 16 * s(), r.center().y()), open, s());
        if (open) {
            // The notch that points at the list.
            const qreal y = menu->above ? r.top() : r.bottom() + 1, d = (menu->above ? 6 : -6) * s();
            QPolygonF notch;
            notch << QPointF(r.center().x() - 7 * s(), y) << QPointF(r.center().x(), y + d) << QPointF(r.center().x() + 7 * s(), y);
            p.setPen(Qt::NoPen);
            p.setBrush(Qt::white);
            p.drawPolygon(notch);
        }
        hit(row, id);
        return r;
    }

    void openMenu(int id, const QRectF &anchor, const QStringList &labels, int current, std::function<void(int)> done,
                  const QStringList &fonts = QStringList()) {
        closeMenu();
        menuId = id;
        QPointer<NHUISheet> self = this;
        menu = new NHUIMenu(ed->window(), anchor.toAlignedRect().translated(pos()), labels, current, s(),
                            [self, done](int i) {
            if (!self) return;
            self->closeMenu();
            done(i);
        }, fonts);
        update();
    }

    void closeMenu() {
        if (!menu) return;
        menu->hide();
        menu->deleteLater();
        menu = nullptr;
        update();
    }

    // Tick boxes in columns; returns the height used.
    qreal checkGrid(QPainter &p, const QRectF &body, qreal y, int columns, const QStringList &labels,
                    const QList<bool> &on, int base) {
        const qreal h = CheckH * s(), w = body.width() / columns;
        p.setFont(nhui_serif_font(14.5 * s(), true));
        for (int i = 0; i < labels.size(); i++) {
            const QRectF r(body.left() + (i % columns) * w, y + (i / columns) * h, w, h);
            nhui_checkbox(p, QPointF(r.left() + 8.5 * s(), r.center().y()), on[i], s());
            p.setPen(Qt::black);
            const QRectF t = r.adjusted(26 * s(), 0, -4 * s(), 0);
            p.drawText(t, Qt::AlignVCenter | Qt::AlignLeft,
                       p.fontMetrics().elidedText(labels[i], Qt::ElideRight, int(t.width())));
            hit(r, base + i);
        }
        return ((labels.size() + columns - 1) / columns) * h;
    }
    static constexpr qreal CheckH = 36;

    // "‹ 1 of 3 ›" along the bottom of body.
    void pager(QPainter &p, const QRectF &body, int page, int pages, int prevId, int nextId) {
        if (pages < 2) return;
        const qreal h = 40 * s(), y = body.bottom() - h, cx = body.center().x();
        const QRectF prev(cx - 110 * s(), y, 60 * s(), h), next(cx + 50 * s(), y, 60 * s(), h);
        nhui_icon_chevron(p, prev.center(), true, page > 0, s());
        nhui_icon_chevron(p, next.center(), false, page < pages - 1, s());
        if (page > 0) hit(prev, prevId);
        if (page < pages - 1) hit(next, nextId);
        p.setPen(Qt::black);
        p.setFont(nhui_serif_font(13 * s()));
        p.drawText(QRectF(prev.right(), y, next.left() - prev.right(), h), Qt::AlignCenter,
                   QStringLiteral("%1 of %2").arg(page + 1).arg(pages));
    }

    void paintEvent(QPaintEvent*) override {
        hits.clear();
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.fillRect(rect(), Qt::white);
        p.fillRect(QRect(0, 0, width(), qMax(1, qRound(s()))), Qt::black);
        const qreal left = 22 * s(), right = width() - 22 * s(), hh = HeadH * s();
        // The cross lines up with the edge of the rows below it.
        const QRectF close(right - 36 * s(), 0, 44 * s(), hh);
        nhui_icon_close(p, QPointF(right - 9 * s(), hh / 2), s());
        hit(close, -1);
        paintHeader(p, QRectF(left, 0, close.left() - left, hh));
        nhui_hline(p, left, right, hh - 1);
        paintBody(p, QRectF(left, hh, right - left, height() - hh - 12 * s()));
    }

    void mousePressEvent(QMouseEvent *ev) override { ev->accept(); }
    void mouseReleaseEvent(QMouseEvent *ev) override {
        ev->accept();
        if (menu) { closeMenu(); return; } // a tap beside an open list closes it
        for (const auto &h : hits) {
            if (!h.first.contains(ev->position()))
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
    void hideEvent(QHideEvent *) override { closeMenu(); }

    NHUIEditor *ed;
    QList<QPair<QRectF, int>> hits;
    QPointer<NHUIMenu> menu;
    int menuId = -1;
};

// Renders a widget of the mod with options o at size, for previews.
inline QPixmap nhui_render(QWidget *host, const QJsonObject &o, const QSize &size, NHUIData &data) {
    NHUIWidget *w = nhui_create_widget(o.value(QStringLiteral("type")).toString(), o, host);
    if (!w) return QPixmap();
    w->hide();
    w->resize(size);
    if (data.isOpen()) w->load(data);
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
    if (NHUI_Cfm_setAcceptButtonText) NHUI_Cfm_setAcceptButtonText(dlg, nhui_tr("Save"));
    if (NHUI_Cfm_setRejectButtonText) NHUI_Cfm_setRejectButtonText(dlg, nhui_tr("Cancel"));
    le->setText(cur);
    if (!placeholder.isEmpty()) le->setPlaceholderText(placeholder);
    // Nickel's Go key commits.
    QObject::connect(reinterpret_cast<QObject*>(tef), SIGNAL(commitRequested()), dlg, SLOT(accept()));
    QPointer<QLineEdit> lep = le;
    // Version 4's Save button says "accepted" but leaves the dialog open.
    const std::shared_ptr<bool> saved = std::make_shared<bool>(false);
    QObject::connect(dlg, &QDialog::accepted, dlg, [lep, done, saved, dlg] {
        if (*saved) return;
        *saved = true;
        if (lep) done(lep->text());
        QTimer::singleShot(0, dlg, [dlg] { if (dlg->isVisible()) dlg->done(QDialog::Accepted); });
    });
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
