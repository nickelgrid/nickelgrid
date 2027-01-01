// Accent colour, widget text size and status bar icons. See look.h.

#include <QAnyStringView>
#include <QApplication>
#include <QEvent>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFont>
#include <QFontDatabase>
#include <QHash>
#include <QImage>
#include <QLabel>
#include <QMap>
#include <QPixmap>
#include <QPointer>
#include <QRawFont>
#include <QRegularExpression>
#include <QSizePolicy>
#include <QTimer>
#include <QVariant>
#include <QWidget>

#include <NickelHook.h>

#include "books.h"
#include "layouts.h"
#include "look.h"
#include "input.h"
#include "safety.h"

NHUIAccent nhui_accents[] = {
    { "red",    "Kobo red", "#bf0000" },
    { "black",  "Black",    "#000000" },
    { "blue",   "Blue",     "#1f5fbf" },
    { "teal",   "Teal",     "#00796b" },
    { "green",  "Green",    "#2e7d32" },
    { "purple", "Purple",   "#6a3d9a" },
    { "pink",   "Pink",     "#c2185b" },
    { "orange", "Orange",   "#d9620b" },
    { "navy",   "Navy",     "#1a2f6b" },
    { "sky",    "Sky",      "#3b8fd9" },
    { "olive",  "Olive",    "#6b7a1f" },
    { "brown",  "Brown",    "#7a4a1f" },
    { "amber",  "Amber",    "#e0a106" },
    { "wine",   "Wine",     "#7d1f3a" },
    { "slate",  "Slate",    "#4a5a6a" },
};
const int nhui_accent_count = int(sizeof(nhui_accents) / sizeof(nhui_accents[0]));

const NHUIStatusItem nhui_status_items[] = {
    { "clock",     "Clock",      "timeLabel" },
    { "light",     "Light",      "lightIcon" },
    { "wifi",      "Wi-Fi",      "wifiIcon" },
    { "bluetooth", "Bluetooth",  "bluetoothIcon" },
    { "battery",   "Battery",    "batteryIcon" },
    { "sync",      "Sync",       "syncIcon" },
    { "search",    "Search",     "searchIcon" },
};
const int nhui_status_item_count = int(sizeof(nhui_status_items) / sizeof(nhui_status_items[0]));

// Nickel's own accent, as its style sheets have it.
static QLatin1String nhui_own_hex() {
    return QLatin1String(nhui_tolino() ? "#007dcb" : "#bf0000");
}

// Whether a style sheet has that colour. Asks for the device last: Nickel sets
// style sheets and makes colours from very early on.
static bool nhui_has_own(const QString &qss) {
    return (qss.contains(QLatin1String("#bf0000"), Qt::CaseInsensitive)
            || qss.contains(QLatin1String("#007dcb"), Qt::CaseInsensitive))
        && qss.contains(nhui_own_hex(), Qt::CaseInsensitive);
}

// Every name works everywhere, also the ones this device's list leaves out.
static const char *nhui_accent_hex(const QString &name) {
    static const NHUIAccent more[] = {
        { "red", "", "#bf0000" }, { "sky", "", "#3b8fd9" }, { "tolino", "", "#007dcb" },
    };
    for (int i = 0; i < nhui_accent_count; i++)
        if (name == QLatin1String(nhui_accents[i].name)) return nhui_accents[i].hex;
    for (const NHUIAccent &m : more)
        if (name == QLatin1String(m.name)) return m.hex;
    return nullptr;
}

// --- settings

namespace {
struct Look {
    bool loaded = false;
    QString accentName = QStringLiteral("red");
    QColor accent = QColor(0xbf, 0x00, 0x00);
    int textPct = 100;
    QString font;                // "serif", "sans", a family, or empty
    QStringList hidden;          // nhui_status_items names
    QStringList hiddenWidgets;   // their widget object names
};
Look &look() { static Look l; return l; }

void load() {
    Look &l = look();
    l.loaded = true;
    if (nhui_tolino()) {
        // Tolino's blue first, and red in the place of the nearly equal sky.
        nhui_accents[0] = { "tolino", "Tolino blue", "#007dcb" };
        for (int i = 1; i < nhui_accent_count; i++)
            if (qstrcmp(nhui_accents[i].name, "sky") == 0) nhui_accents[i] = { "red", "Red", "#bf0000" };
    }
    const QString own = QLatin1String(nhui_accents[0].name);
    const QColor ownColour = QColor(QLatin1String(nhui_accents[0].hex));

    QString a = nhui_config_get(QStringLiteral("look"), QStringLiteral("accent")).trimmed().toLower();
    l.accentName = own;
    l.accent = ownColour;
    if (const char *hex = nhui_accent_hex(a)) {
        l.accentName = a;
        l.accent = QColor(QLatin1String(hex));
    }
    if (a.startsWith(QLatin1Char('#')) && QColor::isValidColorName(a)) {
        l.accentName = a;
        l.accent = QColor(a);
    } else if (!a.isEmpty() && l.accentName != a) {
        nh_log("look: unknown accent '%s', using Nickel's own", qPrintable(a));
    }

    if (!nhui_colour_screen() && l.accentName != own) {
        nh_log("look: black-and-white screen, accent '%s' left as Nickel's own", qPrintable(l.accentName));
        l.accentName = own;
        l.accent = ownColour;
    }

    bool ok = false;
    const int t = nhui_config_get(QStringLiteral("look"), QStringLiteral("text_size")).toInt(&ok);
    l.textPct = ok ? qBound(100, t, 150) : 100;

    l.font = nhui_config_get(QStringLiteral("look"), QStringLiteral("font")).trimmed();

    l.hidden.clear();
    l.hiddenWidgets.clear();
    const QStringList want = nhui_config_get(QStringLiteral("statusbar"), QStringLiteral("hide"))
                                 .toLower().split(QLatin1Char(','), Qt::SkipEmptyParts);
    for (QString n : want) {
        n = n.trimmed();
        for (int i = 0; i < nhui_status_item_count; i++) {
            if (n == QLatin1String(nhui_status_items[i].name)) {
                l.hidden << n;
                l.hiddenWidgets << QLatin1String(nhui_status_items[i].widget);
            }
        }
    }
}

const Look &cur() {
    if (!look().loaded) load();
    return look();
}

bool isDefaultAccent() { return cur().accent == QColor(nhui_own_hex()); }

QString accented(const QString &qss) {
    static const QRegularExpression own(nhui_own_hex() + QStringLiteral("\\b"), QRegularExpression::CaseInsensitiveOption);
    QString out = qss;
    out.replace(own, cur().accent.name());
    return out;
}
} // namespace

QColor nhui_accent() { return cur().accent; }

bool (*NHUI_Device_hasColorDisplay)(const void *) = nullptr;
bool (*NHUI_Device_isTolino)(const void *) = nullptr;

bool nhui_tolino() {
    static int known = -1;
    if (known < 0) {
        if (!NHUI_Device_isTolino || !NHUI_Device_getCurrentDevice) return false;
        const void *d = NHUI_Device_getCurrentDevice();
        if (!d) return false; // too early to tell
        known = NHUI_Device_isTolino(d) ? 1 : 0;
        if (known) nh_log("look: this is a Tolino");
    }
    return known;
}

bool nhui_colour_screen() {
    static int known = -1;
    if (known >= 0) return known;
    const QString force = nhui_config_get(QStringLiteral("debug"), QStringLiteral("screen")).trimmed().toLower();
    if (force == QLatin1String("bw")) {
        known = 0;
    } else if (force == QLatin1String("colour") || force == QLatin1String("color")) {
        known = 1;
    } else if (NHUI_Device_hasColorDisplay && NHUI_Device_getCurrentDevice) {
        const void *d = NHUI_Device_getCurrentDevice();
        known = d && NHUI_Device_hasColorDisplay(d) ? 1 : 0;
    } else {
        // The model id ends .kobo/version: ...0390 Libra Colour, ...0393 Clara Colour.
        QFile f(QStringLiteral("/mnt/onboard/.kobo/version"));
        const QString v = QString::fromLatin1(NHUIInput::read(f, 4096)).trimmed();
        const QString id = v.section(QLatin1Char(','), 5, 5).trimmed();
        known = id.endsWith(QLatin1String("0390")) || id.endsWith(QLatin1String("0393")) ? 1 : 0;
    }
    nh_log("look: %s screen%s", known ? "colour" : "black-and-white", force.isEmpty() ? "" : " (debug/screen)");
    return known;
}

QColor nhui_named_colour(const QString &name) {
    const QString n = name.trimmed().toLower();
    if (n.isEmpty() || n == QLatin1String("none") || !nhui_colour_screen())
        return QColor();
    if (n == QLatin1String("accent"))
        return cur().accent;
    if (const char *hex = nhui_accent_hex(n))
        return QColor(QLatin1String(hex));
    if (n.startsWith(QLatin1Char('#')) && QColor::isValidColorName(n))
        return QColor(n);
    return QColor();
}
QString nhui_accent_name() { return cur().accentName; }
// Nickel publishes its effective UI scale on the application. Read it on
// demand so opening a sheet after a settings change needs no restart.
qreal nhui_accessibility_scale() {
    const double scale = qApp ? qApp->property("fontScale").toDouble() : 0;
    return scale > 0 && scale <= 3 ? scale : 1;
}

int nhui_text_pct() { return cur().textPct; }
QString nhui_look_font() { return cur().font; }

// --- fonts

// The family of each file in the Kobo's fonts folder, read again when the
// folder changes. Read into memory: an open file would keep the Kobo from
// connecting to a computer.
static const QMap<QString, QString> &nhui_own_fonts() {
    static QMap<QString, QString> families; // by file
    static QStringList seen;
    const QDir dir(QStringLiteral("/mnt/onboard/fonts"));
    const QStringList files = dir.entryList({ QStringLiteral("*.ttf"), QStringLiteral("*.otf"), QStringLiteral("*.ttc") }, QDir::Files, QDir::Name);
    if (files == seen) return families;
    seen = files;
    families.clear();
    for (const QString &name : files) {
        QFile f(dir.filePath(name));
        if (name.startsWith(QLatin1Char('.'))) continue;
        const auto bytes = NHUIInput::read(f, 24 * 1024 * 1024);
        if (bytes.isEmpty()) continue;
        const QRawFont raw(bytes, 12);
        if (raw.isValid() && !raw.familyName().isEmpty()) families.insert(dir.filePath(name), raw.familyName());
    }
    return families;
}

// Nickel's names for its serif and sans. Before 4.40 it had none, and used
// Georgia and Avenir.
QString nhui_kobo_family(bool serif) {
    static QString found[2];
    QString &f = found[serif];
    if (!f.isEmpty()) return f;
    const QStringList all = QFontDatabase().families();
    const QString name = serif ? QStringLiteral("DefaultSerif") : QStringLiteral("DefaultSansSerif");
    if (!all.contains(name) && QFont::substitutes(name).isEmpty())
        for (const QString &old : serif ? QStringList{ QStringLiteral("Georgia") } : QStringList{ QStringLiteral("Avenir Next"), QStringLiteral("Avenir") })
            if (all.contains(old)) { f = old; break; }
    if (f.isEmpty()) f = name;
    nh_log("look: %s font is %s", serif ? "serif" : "sans", qPrintable(f));
    return f;
}

// Which fonts are there. Asked again each time Home shows: Nickel drops added
// ones, ours too, when a computer connects.
static QHash<QString, bool> nhui_known_fonts;

QString nhui_font_family(const QString &font, bool serif) {
    const QString want = font.isEmpty() ? cur().font : font;
    if (want == QLatin1String("sans") || (want.isEmpty() && !serif)) return nhui_sans_family();
    if (want.isEmpty() || want == QLatin1String("serif")) return nhui_kobo_family(true);
    QHash<QString, bool> &known = nhui_known_fonts;
    auto it = known.constFind(want);
    if (it == known.constEnd()) {
        bool have = QFontDatabase().families().contains(want);
        if (!have) {
            const QMap<QString, QString> &own = nhui_own_fonts();
            for (auto o = own.constBegin(); o != own.constEnd(); ++o) {
                QFile f(o.key());
                if (o.value() != want) continue;
                const auto bytes = NHUIInput::read(f, 24 * 1024 * 1024);
                if (!bytes.isEmpty()) have |= QFontDatabase::addApplicationFontFromData(bytes) >= 0;
            }
        }
        if (!have) nh_log("look: no font called '%s', using Kobo's", qPrintable(want));
        it = known.insert(want, have);
    }
    return *it ? want : serif ? nhui_kobo_family(true) : nhui_sans_family();
}

QStringList nhui_font_choices() {
    // Nickel leaves these out of its own list: stand-ins, and fonts for its
    // screens or a single script.
    static const char *const hidden[] = { "Default", "DejaVu ", "M+ ", "Monospace", "Noto Sans ", "Noto Serif ",
                                          "Sans Serif", "Serif", "TeX Gyre " };
    QStringList out;
    for (const QString &f : QFontDatabase().families()) {
        bool skip = f.startsWith(QLatin1Char('.')) || (f == QLatin1String("Bariol") && !nhui_tolino());
        for (const char *h : hidden) skip |= f.startsWith(QLatin1String(h));
        if (!skip) out << f;
    }
    // One font under two names on Qt 6; Nickel lists it as the second.
    if (out.contains(QStringLiteral("Texturina Medium"))) out.removeAll(QStringLiteral("Texturina"));
    out += nhui_own_fonts().values();
    out.removeDuplicates();
    out.sort(Qt::CaseInsensitive);
    return out;
}

QFont nhui_font_sample(const QString &font, const QString &text, int px) {
    QFont plain(nhui_title_family());
    plain.setPixelSize(px);
    // A big one of the reader's own would take long to load just for this.
    if (!nhui_known_fonts.value(font)) {
        const QMap<QString, QString> &own = nhui_own_fonts();
        for (auto o = own.constBegin(); o != own.constEnd(); ++o)
            if (o.value() == font && QFileInfo(o.key()).size() > 4 * 1024 * 1024) return plain;
    }
    QFont f(nhui_font_family(font, true));
    f.setPixelSize(px);
    const QRawFont raw = QRawFont::fromFont(f);
    for (const QChar &c : text)
        if (!raw.supportsCharacter(c)) return plain;
    return f;
}
QStringList nhui_status_hidden() { return cur().hidden; }

// --- hooks (registered in nickelgrid.cc)

void (*NHUI_QWidget_setStyleSheet)(QWidget *, const QString &);
void (*NHUI_QApplication_setStyleSheet)(QApplication *, const QString &);
#ifdef NHUI_QT5
void (*NHUI_QColor_setNamedColor)(QColor *, const QString &);
#else
QColor (*NHUI_QColor_fromString)(QAnyStringView);
#endif

static const char NHUI_QSS_PROP[] = "_nhuiQss"; // Nickel's own sheet, before the accent
static QString nhui_app_qss;
static bool nhui_app_qss_set = false;

extern "C" __attribute__((visibility("default")))
void _nhui_qwidget_setstylesheet(QWidget *w, const QString &qss) {
    if (nhui_off)
        return NHUI_QWidget_setStyleSheet(w, qss);
    if (nhui_has_own(qss)) {
        // Keep Nickel's version, so a later accent change can start from it.
        w->setProperty(NHUI_QSS_PROP, qss);
        NHUI_QWidget_setStyleSheet(w, isDefaultAccent() ? qss : accented(qss));
        return;
    }
    if (w->property(NHUI_QSS_PROP).isValid())
        w->setProperty(NHUI_QSS_PROP, QVariant());
    NHUI_QWidget_setStyleSheet(w, qss);
}

#ifdef NHUI_QT5
// Version 4 gives most widgets their sheet in a way the hook above never sees,
// so this looks at the sheet itself, before the widget shows.
static void nhui_adopt_sheet(QWidget *w) {
    const QString qss = w->styleSheet();
    if (qss.isEmpty() || !nhui_has_own(qss)) return;
    w->setProperty(NHUI_QSS_PROP, qss);
    if (!isDefaultAccent()) NHUI_QWidget_setStyleSheet(w, accented(qss));
}
#endif

extern "C" __attribute__((visibility("default")))
void _nhui_qapplication_setstylesheet(QApplication *app, const QString &qss) {
    if (nhui_off)
        return NHUI_QApplication_setStyleSheet(app, qss);
    nhui_app_qss = qss;
    nhui_app_qss_set = true;
    NHUI_QApplication_setStyleSheet(app, isDefaultAccent() ? qss : accented(qss));
}

#ifdef NHUI_QT5
extern "C" __attribute__((visibility("default")))
void _nhui_qcolor_setnamedcolor(QColor *c, const QString &name) {
    if (!nhui_off && name.size() == 7 && nhui_has_own(name))
        *c = cur().accent;
    else
        NHUI_QColor_setNamedColor(c, name);
}
#else
extern "C" __attribute__((visibility("default")))
QColor _nhui_qcolor_fromstring(QAnyStringView name) {
    if (nhui_off)
        return NHUI_QColor_fromString(name);
    if (name.size() == 7 && nhui_has_own(name.toString()))
        return cur().accent;
    return NHUI_QColor_fromString(name);
}
#endif

// Icons: Nickel's active tab icons are red pictures (blue on Tolinos). Small
// pictures with that colour in them get it turned into the accent; covers and other large
// pictures are left alone.
void (*NHUI_QLabel_setPixmap)(QLabel *, const QPixmap &);
static const char NHUI_PIX_PROP[] = "_nhuiPix"; // Nickel's own picture, before the accent

static bool nhui_is_icon(const QPixmap &pm) {
    return !pm.isNull() && pm.width() <= 160 && pm.height() <= 160;
}

// The picture with Nickel's own accent turned into the chosen one, or a null
// pixmap when it has none.
static QPixmap nhui_recolour(const QPixmap &pm) {
    static QHash<qint64, QPixmap> cache;
    static QRgb cachedFor = 0;
    const QColor a = cur().accent;
    if (cachedFor != a.rgb()) { cache.clear(); cachedFor = a.rgb(); }
    auto it = cache.constFind(pm.cacheKey());
    if (it != cache.constEnd()) return *it;

    QImage img = pm.toImage().convertToFormat(QImage::Format_ARGB32);
    const bool tolino = nhui_tolino();
    bool any = false;
    for (int y = 0; y < img.height(); y++) {
        QRgb *line = reinterpret_cast<QRgb*>(img.scanLine(y));
        for (int x = 0; x < img.width(); x++) {
            const QRgb c = line[x];
            const int al = qAlpha(c);
            if (al == 0) continue;
            // Un-premultiply is not needed: ARGB32 is straight alpha.
            // Tolino's blue has no red in it, Kobo's red no green or blue.
            const int r = qRed(c), g = qGreen(c), b = qBlue(c), mx = tolino ? r : qMax(g, b);
            const int own = (tolino ? b : r) - mx;
            if (own < 40) continue;
            // Only that colour and Nickel's close second one (#c60c30, #0065bd),
            // over any grey. The highlighter's pink and light blue buttons have
            // their green further off.
            const int green = tolino ? g - r - own * 125 / 203 : g - b;
            if (green > qMax(3, own / (tolino ? 16 : 3)) || green < -own / 3) continue;
            any = true;
            // How much of Nickel's accent is in the pixel, over grey of mx.
            const qreal t = qBound(0.0, own / (tolino ? 203.0 : 191.0), 1.0);
            const int nr = qRound(a.red() * t + mx * (1 - t));
            const int ng = qRound(a.green() * t + mx * (1 - t));
            const int nb = qRound(a.blue() * t + mx * (1 - t));
            line[x] = qRgba(nr, ng, nb, al);
        }
    }
    QPixmap out;
    if (any) {
        out = QPixmap::fromImage(img);
        out.setDevicePixelRatio(pm.devicePixelRatio());
    }
    // Nickel reuses its icon pixmaps, so this stays small; the bound is only a
    // backstop for a long session that keeps making new ones.
    if (cache.size() >= 256)
        cache.clear();
    cache.insert(pm.cacheKey(), out);
    return out;
}

extern "C" __attribute__((visibility("default")))
void _nhui_qlabel_setpixmap(QLabel *l, const QPixmap &pm) {
    if (nhui_off)
        return NHUI_QLabel_setPixmap(l, pm);
    if (!isDefaultAccent() && nhui_is_icon(pm)) {
        const QPixmap re = nhui_recolour(pm);
        if (!re.isNull()) {
            l->setProperty(NHUI_PIX_PROP, pm);
            NHUI_QLabel_setPixmap(l, re);
            return;
        }
    }
    if (l->property(NHUI_PIX_PROP).isValid())
        l->setProperty(NHUI_PIX_PROP, QVariant());
    NHUI_QLabel_setPixmap(l, pm);
}

// --- status bar

// Hides the chosen status bar parts whenever Nickel shows them. The clock
// keeps its space, so the icons stay on the right.
namespace {
bool isStatusPart(QWidget *w) {
    const QWidget *p = w->parentWidget();
    if (!p) return false;
    return p->objectName() == QLatin1String("iconContainer") || p->objectName() == QLatin1String("statusbarContainer");
}

void hidePart(QWidget *w) {
    if (w->objectName() == QLatin1String("timeLabel")) {
        QSizePolicy sp = w->sizePolicy();
        if (!sp.retainSizeWhenHidden()) {
            sp.setRetainSizeWhenHidden(true);
            w->setSizePolicy(sp);
        }
    }
    w->setProperty("_nhuiHid", true);
    w->hide();
}

// The home views on screen; parts are hidden only while there is one.
QList<QPointer<QWidget>> &homes() { static QList<QPointer<QWidget>> h; return h; }

bool homeShowing() {
    for (const QPointer<QWidget> &h : homes())
        if (h && h->isVisible()) return true;
    return false;
}

// Hides the chosen parts, or shows the ones we hid, in every status bar.
void applyStatusParts() {
    const bool home = homeShowing();
    for (QWidget *w : QApplication::allWidgets()) {
        if (!isStatusPart(w)) continue;
        if (home && cur().hiddenWidgets.contains(w->objectName())) {
            if (w->isVisible()) hidePart(w);
        } else if (w->property("_nhuiHid").toBool()) {
            w->setProperty("_nhuiHid", QVariant());
            w->show();
        }
    }
}

class HomeWatcher : public QObject {
public:
    using QObject::QObject;
protected:
    bool eventFilter(QObject *, QEvent *ev) override {
        if (ev->type() == QEvent::Show) nhui_known_fonts.clear();
        if (ev->type() == QEvent::Show || ev->type() == QEvent::Hide)
            QTimer::singleShot(0, this, [] { applyStatusParts(); });
        return false;
    }
};

class StatusFilter : public QObject {
public:
    using QObject::QObject;
protected:
    bool eventFilter(QObject *obj, QEvent *ev) override {
        if (ev->type() == QEvent::Show && obj->isWidgetType()) {
            QWidget *w = static_cast<QWidget*>(obj);
            const QStringList &names = cur().hiddenWidgets;
#ifdef NHUI_QT5
            if (!isDefaultAccent() && NHUI_QWidget_setStyleSheet) nhui_adopt_sheet(w);
#endif
            if (!names.isEmpty() && names.contains(w->objectName()) && isStatusPart(w)) {
                QPointer<QWidget> p = w;
                QTimer::singleShot(0, this, [p] {
                    if (p && homeShowing() && cur().hiddenWidgets.contains(p->objectName())) hidePart(p);
                });
            }
        }
        return false;
    }
};
} // namespace

void nhui_look_install() {
    static bool installed = false;
    if (installed || !qApp) return;
    installed = true;
    qApp->installEventFilter(new StatusFilter(qApp));
    nhui_look_reload();
}

void nhui_look_watch_home(QWidget *home) {
    if (!home) return;
    homes().removeAll(QPointer<QWidget>());
    homes().append(home);
    home->installEventFilter(new HomeWatcher(home));
}

void nhui_look_reload() {
    load();
    const Look &l = cur();
    nh_log("look: accent %s, text %d%%, hidden status parts '%s'", qPrintable(l.accent.name()), l.textPct,
           qPrintable(l.hidden.join(QLatin1Char(','))));

    if (nhui_app_qss_set && NHUI_QApplication_setStyleSheet && qApp)
        NHUI_QApplication_setStyleSheet(qobject_cast<QApplication*>(qApp),
                                        isDefaultAccent() ? nhui_app_qss : accented(nhui_app_qss));

    int restyled = 0;
    for (QWidget *w : QApplication::allWidgets()) {
#ifdef NHUI_QT5
        if (!isDefaultAccent() && NHUI_QWidget_setStyleSheet) nhui_adopt_sheet(w);
#endif
        const QVariant orig = w->property(NHUI_QSS_PROP);
        if (orig.isValid() && NHUI_QWidget_setStyleSheet) {
            const QString q = orig.toString();
            NHUI_QWidget_setStyleSheet(w, isDefaultAccent() ? q : accented(q));
            restyled++;
        }
        if (NHUI_QLabel_setPixmap) {
            if (QLabel *lab = qobject_cast<QLabel*>(w)) {
                const QVariant o = lab->property(NHUI_PIX_PROP);
                if (o.isValid()) {
                    // Picked earlier with another accent: start from Nickel's.
                    const QPixmap pm = o.value<QPixmap>();
                    lab->setProperty(NHUI_PIX_PROP, QVariant());
                    _nhui_qlabel_setpixmap(lab, pm);
                } else if (!isDefaultAccent()) {
                    const QPixmap pm = lab->property("pixmap").value<QPixmap>();
                    if (pm.width() <= 160 && !pm.isNull()) _nhui_qlabel_setpixmap(lab, pm);
                }
            }
        }
    }
    applyStatusParts();
    nh_log("look: restyled %d widgets", restyled);
}
