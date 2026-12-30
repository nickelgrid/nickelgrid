// NickelGrid: home-screen customization for Kobo Nickel, on software 6 (Qt 6)
// and software 4 (Qt 5; see qt5/compat.h).
//
// Hooks the HomePageView constructor and, for each home view:
//  - adds a wallpaper layer at the bottom of its child stack, so Nickel's own
//    widgets draw on top of it (milestone 2);
//  - optionally dumps its widget tree to the syslog and to home-tree.txt
//    (milestone 1, `dump_tree=true`).
//
// Settings come from /mnt/onboard/.adds/nickelgrid/config (INI format):
//
//   [wallpaper]
//   file=wallpaper.png     ; relative to .adds/nickelgrid, absolute, or current-book (its cover)
//   mode=fill              ; fill (crop to cover), fit, stretch, center or tile
//   opacity=100            ; 0-100; lower values fade the image towards white
//   statusbar=true         ; let the wallpaper show through the status bar
//   tabbar=false           ; also continue it under the bottom tab bar
//   [layout]
//   style=classic          ; classic (Nickel's), clock, focus, shelf or custom (see layouts.cc)
//   file=home.json         ; the grid for style=custom, relative to .adds/nickelgrid
//   [debug]
//   dump_tree=false
//   rescan_books=false     ; import books copied in without USB (emulator)
//
// With no config, a file named wallpaper.png or wallpaper.jpg in that folder
// is used with the defaults above. Changes apply the next time Nickel builds
// the home view, which means after a reboot.
//
// Keep to Qt and libc here: NickelHook advises against C++ standard library
// features, whose ABI is not guaranteed to match the firmware's libstdc++.

#include "input.h"
#include <QApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QGuiApplication>
#include <QScreen>
#include <QEvent>
#include <QFile>
#include <QImage>
#include <QImageReader>
#include <QLayout>
#include <QMargins>
#include <QList>
#include <QVariant>
#include <QObject>
#include <QPainter>
#include <QPixmap>
#include <QPointer>
#include <QRect>
#include <QRunnable>
#include <QSettings>
#include <QString>
#include <QThreadPool>
#include <QTimer>
#include <QWidget>

#include <cerrno>
#include <cstdio>
#include <dlfcn.h>
#include <link.h>
#include <cstring>
#include <sys/stat.h>
#include <unistd.h>

#include <NickelHook.h>

#include "actions.h"
#include "books.h"
#include "look.h"
#include "layouts.h"
#include "widgets.h"
#include "safety.h"
#include "unlist.h"

#define NHUI_DIR "/mnt/onboard/.adds/nickelgrid"

// HomePageView is a private Nickel class; we only ever treat it as a QWidget.
typedef QWidget HomePageView;
static void (*HomePageView_HomePageView)(HomePageView *_this, QWidget *parent);

static struct nh_info NickelGrid = {
    .name           = "NickelGrid",
    .desc           = "Home-screen customization for Nickel.",
    .uninstall_flag = NHUI_DIR "/uninstall-now",
    .uninstall_xflag = nullptr,
    .failsafe_delay = 3,
};

class QApplication;
class QAnyStringView;
extern void (*NHUI_QWidget_setStyleSheet)(QWidget *, const QString &);
class QDialog;
class QLineEdit;
extern QDialog   *(*NHUI_CfmFactory_showTextEditDialog)(const QString &);
extern void       (*NHUI_TextEditField_ctor)(void *self, QDialog *dlg, int keyboardScript);
extern QLineEdit *(*NHUI_TextEditField_textEdit)(void *self);
extern void       (*NHUI_Cfm_setTitle)(QDialog *self, const QString &);
extern void       (*NHUI_Cfm_setAcceptButtonText)(QDialog *self, const QString &);
extern void       (*NHUI_Cfm_setRejectButtonText)(QDialog *self, const QString &);
extern void       (*NHUI_TextEditField_onLoadKeyboard)(void *self, int keyboardScript);
extern void (*NHUI_QApplication_setStyleSheet)(QApplication *, const QString &);
extern bool (*NHUI_Device_hasColorDisplay)(const void *);
extern bool (*NHUI_Device_isTolino)(const void *);
#ifdef NHUI_QT5
extern void (*NHUI_QColor_setNamedColor)(QColor *, const QString &);
#else
extern QColor (*NHUI_QColor_fromString)(QAnyStringView);
#endif
class QLabel;
class QPixmap;
extern void (*NHUI_QLabel_setPixmap)(QLabel *, const QPixmap &);

static struct nh_hook NickelGridHook[] = {
    {
        .sym      = "_ZN12HomePageViewC1EP7QWidget",
        .sym_new  = "_nhui_homepageview_hook",
        .lib      = "libnickel.so.1.0.0",
        .out      = nh_symoutptr(HomePageView_HomePageView),
        .desc     = "home page view construction",
        .optional = false,
    }, // libnickel 6.1.286258 * _ZN12HomePageViewC1EP7QWidget
    // The accent colour (look.cc): Nickel's red in its style sheets and colours.
    {
        .sym      = "_ZN7QWidget13setStyleSheetERK7QString",
        .sym_new  = "_nhui_qwidget_setstylesheet",
        .lib      = "libnickel.so.1.0.0",
        .out      = nh_symoutptr(NHUI_QWidget_setStyleSheet),
        .desc     = "accent colour (widget style sheets)",
        .optional = true,
    }, // libnickel 6.1.286258 * _ZN7QWidget13setStyleSheetERK7QString
    {
        .sym      = "_ZN12QApplication13setStyleSheetERK7QString",
        .sym_new  = "_nhui_qapplication_setstylesheet",
        .lib      = "libnickel.so.1.0.0",
        .out      = nh_symoutptr(NHUI_QApplication_setStyleSheet),
        .desc     = "accent colour (application style sheet)",
        .optional = true,
    }, // libnickel 6.1.286258 * _ZN12QApplication13setStyleSheetERK7QString
#ifdef NHUI_QT5
    {
        .sym      = "_ZN6QColor13setNamedColorERK7QString",
        .sym_new  = "_nhui_qcolor_setnamedcolor",
        .lib      = "libnickel.so.1.0.0",
        .out      = nh_symoutptr(NHUI_QColor_setNamedColor),
        .desc     = "accent colour (named colours)",
        .optional = true,
    }, // libnickel 4.46.23852 * _ZN6QColor13setNamedColorERK7QString
#else
    {
        .sym      = "_ZN6QColor10fromStringE14QAnyStringView",
        .sym_new  = "_nhui_qcolor_fromstring",
        .lib      = "libnickel.so.1.0.0",
        .out      = nh_symoutptr(NHUI_QColor_fromString),
        .desc     = "accent colour (named colours)",
        .optional = true,
    }, // libnickel 6.1.286258 * _ZN6QColor10fromStringE14QAnyStringView
#endif
    {
        .sym      = "_ZN6QLabel9setPixmapERK7QPixmap",
        .sym_new  = "_nhui_qlabel_setpixmap",
        .lib      = "libnickel.so.1.0.0",
        .out      = nh_symoutptr(NHUI_QLabel_setPixmap),
        .desc     = "accent colour (icons)",
        .optional = true,
    }, // libnickel 6.1.286258 * _ZN6QLabel9setPixmapERK7QPixmap
    {0},
};

static void *(*PlugWorkflowManager_sharedInstance)();
static void (*PlugWorkflowManager_sync)(void *_this);

static struct nh_dlsym NickelGridDlsym[] = {
    {
        .name     = "_ZN19PlugWorkflowManager14sharedInstanceEv",
        .out      = nh_symoutptr(PlugWorkflowManager_sharedInstance),
        .desc     = "book rescan (debug/rescan_books)",
        .optional = true,
    }, // libnickel 6.1.286258 * _ZN19PlugWorkflowManager14sharedInstanceEv
    {
        .name     = "_ZN19PlugWorkflowManager4syncEv",
        .out      = nh_symoutptr(PlugWorkflowManager_sync),
        .desc     = "book rescan (debug/rescan_books)",
        .optional = true,
    }, // libnickel 6.1.286258 * _ZN19PlugWorkflowManager4syncEv
#define NHUI_BOOK_SYM(sym, ptr) { .name = sym, .out = nh_symoutptr(ptr), .desc = "open books from shelf tiles", .optional = true }
    NHUI_BOOK_SYM("_ZN6Device16getCurrentDeviceEv", NHUI_Device_getCurrentDevice),                  // libnickel 6.1.286258
    NHUI_BOOK_SYM("_ZNK6Device9getDbNameEv", NHUI_Device_getDbName),                                // libnickel 6.1.286258
    NHUI_BOOK_SYM("_ZN13VolumeManager7getByIdERK7QStringS2_", NHUI_VolumeManager_getById),          // libnickel 6.1.286258
    NHUI_BOOK_SYM("_ZNK6Volume7isValidEv", NHUI_Volume_isValid),                                    // libnickel 6.1.286258
    NHUI_BOOK_SYM("_ZN6VolumeD1Ev", NHUI_Volume_dtor),                                              // libnickel 6.1.286258
    NHUI_BOOK_SYM("_ZN19ReadBookActionProxyC1EP7QObjectRK6Volume", NHUI_ReadBookActionProxy_ctor),  // libnickel 6.1.286258
    NHUI_BOOK_SYM("_ZN19ReadBookActionProxy10onSelectedEv", NHUI_ReadBookActionProxy_onSelected),   // libnickel 6.1.286258
    NHUI_BOOK_SYM("_ZTV19ReadBookActionProxy", NHUI_ReadBookActionProxy_vtable),                    // libnickel 6.1.286258
    NHUI_BOOK_SYM("_ZN22ThisBookMenuControllerC1EP7QWidgetRK6VolumeRK3Tab", NHUI_ThisBookMenu_ctor3), // libnickel 4.46.23852
    NHUI_BOOK_SYM("_ZN22ThisBookMenuControllerC1EP7QWidgetRK6VolumeRK3Tabb", NHUI_ThisBookMenu_ctor), // libnickel 6.1.286258
    NHUI_BOOK_SYM("_ZN22ThisBookMenuController4showEv", NHUI_ThisBookMenu_show),                    // libnickel 6.1.286258
    NHUI_BOOK_SYM("_ZTV22ThisBookMenuController", NHUI_ThisBookMenu_vtable),                        // libnickel 6.1.286258
    NHUI_BOOK_SYM("_ZN3TabC1Ev", NHUI_Tab_ctor),                                                    // libnickel 6.1.286258
    NHUI_BOOK_SYM("_ZN11QMetaTypeIdI6VolumeE14qt_metatype_idEv", NHUI_volumeType),                     // libnickel 6.1.286258
    NHUI_BOOK_SYM("_ZN18AbstractController12forceCleanupEv", NHUI_AbstractController_forceCleanup),  // libnickel 6.1.286258
#undef NHUI_BOOK_SYM
    {
        .name     = "_ZNK6Device15hasColorDisplayEv",
        .out      = nh_symoutptr(NHUI_Device_hasColorDisplay),
        .desc     = "colour screen check (else .kobo/version)",
        .optional = true,
    }, // libnickel 6.1.286258 * _ZNK6Device15hasColorDisplayEv
    {
        .name     = "_ZNK6Device8isTolinoEv",
        .out      = nh_symoutptr(NHUI_Device_isTolino),
        .desc     = "Tolino's own colour and font",
        .optional = true,
    }, // libnickel 6.1.286258 * _ZNK6Device8isTolinoEv
#define NHUI_ACTION_SYM(sym, ptr) { .name = sym, .out = nh_symoutptr(ptr), .desc = "quick action buttons", .optional = true }
    NHUI_ACTION_SYM("_ZN13N3SyncManager14sharedInstanceEv", NHUI_N3SyncManager_sharedInstance),                     // libnickel 6.1.286258
    NHUI_ACTION_SYM("_ZN13N3SyncManager4syncEv", NHUI_N3SyncManager_sync),                                          // libnickel 6.1.286258
    NHUI_ACTION_SYM("_ZN22N3PowerWorkflowManager14sharedInstanceEv", NHUI_N3PowerWorkflowManager_sharedInstance),   // libnickel 6.1.286258
    NHUI_ACTION_SYM("_ZN22N3PowerWorkflowManager12requestSleepEv", NHUI_N3PowerWorkflowManager_requestSleep),       // libnickel 6.1.286258
    NHUI_ACTION_SYM("_ZN20ShelfWorkflowManager14sharedInstanceEv", NHUI_ShelfWorkflowManager_sharedInstance),       // libnickel 6.1.286258
    NHUI_ACTION_SYM("_ZN20ShelfWorkflowManager16showBooksInShelfERK7QStringS2_", NHUI_ShelfWorkflowManager_showBooksInShelf), // libnickel 6.1.286258
    NHUI_ACTION_SYM("_ZN23WirelessWorkflowManager14sharedInstanceEv", NHUI_WirelessWorkflowManager_sharedInstance), // libnickel 6.1.286258
    NHUI_ACTION_SYM("_ZN23WirelessWorkflowManager14isAirplaneModeEv", NHUI_WirelessWorkflowManager_isAirplaneMode), // libnickel 6.1.286258
    NHUI_ACTION_SYM("_ZN23WirelessWorkflowManager15setAirplaneModeEb", NHUI_WirelessWorkflowManager_setAirplaneMode), // libnickel 6.1.286258
#undef NHUI_ACTION_SYM
#define NHUI_TEXT_SYM(sym, ptr) { .name = sym, .out = nh_symoutptr(ptr), .desc = "Nickel's keyboard in the editor", .optional = true }
    NHUI_TEXT_SYM("_ZN25ConfirmationDialogFactory18showTextEditDialogERK7QString", NHUI_CfmFactory_showTextEditDialog),   // libnickel 6.1.286258
    NHUI_TEXT_SYM("_ZN27N3ConfirmationTextEditFieldC1EP18ConfirmationDialog14KeyboardScript", NHUI_TextEditField_ctor), // libnickel 6.1.286258
    NHUI_TEXT_SYM("_ZNK27N3ConfirmationTextEditField8textEditEv", NHUI_TextEditField_textEdit),                         // libnickel 6.1.286258
    NHUI_TEXT_SYM("_ZN18ConfirmationDialog8setTitleERK7QString", NHUI_Cfm_setTitle),                                     // libnickel 6.1.286258
    NHUI_TEXT_SYM("_ZN18ConfirmationDialog19setAcceptButtonTextERK7QString", NHUI_Cfm_setAcceptButtonText),               // libnickel 6.1.286258
    NHUI_TEXT_SYM("_ZN18ConfirmationDialog19setRejectButtonTextERK7QString", NHUI_Cfm_setRejectButtonText),               // libnickel 6.1.286258
    NHUI_TEXT_SYM("_ZN27N3ConfirmationTextEditField14onLoadKeyboardE14KeyboardScript", NHUI_TextEditField_onLoadKeyboard),  // libnickel 6.1.286258
#undef NHUI_TEXT_SYM
    {0},
};

// --- the move from NickelHomeUI, the mod's old name

#define NHUI_OLD_DIR "/mnt/onboard/.adds/nickelhomeui"
#define NHUI_OLD_LIB "/usr/local/Kobo/imageformats/libnickelhomeui.so"
#define NHUI_OLD_PARKED "/usr/local/Kobo/libnickelhomeui.so.failsafe" // NickelHook's failsafe while it loads

// Replaces every old folder path in a settings file (an image picked from the
// old folder is saved with its full path).
static void nhui_fix_paths(const char *path) {
    QFile f(QString::fromLatin1(path));
    if (!f.open(QIODevice::ReadOnly)) return;
    QByteArray text = f.readAll();
    f.close();
    if (!text.contains("/.adds/nickelhomeui")) return;
    text.replace("/.adds/nickelhomeui", "/.adds/nickelgrid");
    const QByteArray tmp = QByteArray(path) + ".tmp";
    QFile out(QString::fromLatin1(tmp));
    if (out.open(QIODevice::WriteOnly | QIODevice::Truncate) && out.write(text) == text.size()) {
        out.close();
        rename(tmp.constData(), path);
    }
}

// Whether a library with this name is loaded in Nickel already.
static bool nhui_loaded(const char *name) {
    QFile maps(QStringLiteral("/proc/self/maps"));
    return maps.open(QIODevice::ReadOnly) && maps.readAll().contains(name);
}

// Deletes NickelHomeUI's library if it is still installed beside NickelGrid:
// both would hook Home. True when it was already loaded for this start; then
// NickelGrid stays off once and leaves the old one to run, and moves the
// settings on the next start. Otherwise moves the old settings folder to the
// new name, once.
static bool nhui_migrate() {
    struct stat st;
    const bool installed = !stat(NHUI_OLD_LIB, &st) || !stat(NHUI_OLD_PARKED, &st);
    if (installed) {
        for (const char *p : { NHUI_OLD_LIB, NHUI_OLD_PARKED })
            if (unlink(p) && errno != ENOENT)
                nh_log("migrate: cannot remove %s (%s)", p, strerror(errno));
        if (nhui_loaded("libnickelhomeui.so")) {
            nh_log("migrate: removed NickelHomeUI, which runs this once; NickelGrid starts on the next restart");
            return true;
        }
        nh_log("migrate: removed NickelHomeUI before it started");
    }
    if (stat(NHUI_OLD_DIR, &st) || !S_ISDIR(st.st_mode))
        return false;
    if (!stat(NHUI_DIR, &st)) {
        nh_log("migrate: both %s and %s exist, keeping %s", NHUI_OLD_DIR, NHUI_DIR, NHUI_DIR);
        return false;
    }
    if (rename(NHUI_OLD_DIR, NHUI_DIR)) {
        nh_log("migrate: cannot move %s to %s (%s)", NHUI_OLD_DIR, NHUI_DIR, strerror(errno));
        return false;
    }
    nhui_fix_paths(NHUI_DIR "/config");
    nhui_fix_paths(NHUI_DIR "/home.json");
    nh_log("migrate: moved the settings from %s to %s", NHUI_OLD_DIR, NHUI_DIR);
    return false;
}

// --- other mods that change Home

// Mods made with an older NickelHook (NickelHome before 0.7, NickelMenu forks
// before 1.2) call Nickel's constructor directly from their own hook, which
// skips ours when they load after us. So until Home is built, put ours back on
// top whenever another takes its place. A mod that does pass the call on
// brings it back to our hook, which then calls the original.
extern "C" void _nhui_homepageview_hook(HomePageView *_this, QWidget *parent);
static void (*HomePageView_original)(HomePageView *_this, QWidget *parent);

// Where libnickel keeps the address it calls for Home: NickelHook has just put
// our hook there, and left it writable.
static void **nhui_home_slot() {
    void *nickel = dlopen("libnickel.so.1.0.0", RTLD_LAZY | RTLD_NODELETE);
    struct link_map *lm = nullptr;
    if (!nickel || dlinfo(nickel, RTLD_DI_LINKMAP, &lm) || !lm) return nullptr;
    const ElfW(Rel) *rel = nullptr;
    size_t size = 0;
    for (const ElfW(Dyn) *d = lm->l_ld; d->d_tag != DT_NULL; d++) {
        if (d->d_tag == DT_JMPREL) rel = reinterpret_cast<const ElfW(Rel) *>(d->d_un.d_ptr);
        if (d->d_tag == DT_PLTRELSZ) size = d->d_un.d_val;
        if (d->d_tag == DT_PLTREL && d->d_un.d_val != DT_REL) return nullptr;
    }
    for (size_t i = 0; rel && i < size / sizeof(*rel); i++) {
        void **slot = reinterpret_cast<void **>(lm->l_addr + rel[i].r_offset);
        if (*slot == reinterpret_cast<void *>(&_nhui_homepageview_hook)) return slot;
    }
    return nullptr;
}

// Nickel builds Home while it starts, before its event loop runs, so this
// looks at every event sent until then.
class NHUIHomeGuard : public QObject {
public:
    explicit NHUIHomeGuard(void **slot) : slot(slot) {}
    bool eventFilter(QObject *, QEvent *) override {
        void *ours = reinterpret_cast<void *>(&_nhui_homepageview_hook);
        if (*slot != ours) {
            if (!HomePageView_original) HomePageView_original = HomePageView_HomePageView;
            *nh_symoutptr(HomePageView_HomePageView) = *slot;
            *slot = ours;
            Dl_info by;
            nh_log("hook: put back over the one from %s",
                   dladdr(*nh_symoutptr(HomePageView_HomePageView), &by) && by.dli_fname ? by.dli_fname : "another mod");
        }
        return false;
    }
private:
    void **slot;
};
static NHUIHomeGuard *nhui_guard = nullptr;

static bool nhui_checked = false; // the safety checks ran before the hooks

static int nhui_init() {
    if (!nhui_checked) {
        const bool oldRunning = nhui_migrate();
        nhui_safety_init();
        if (oldRunning)
            nhui_off = true;
    }
    if (!nhui_off && QCoreApplication::instance()) nhui_unlist();
    void **slot = nhui_off || !QCoreApplication::instance() ? nullptr : nhui_home_slot();
    if (slot) QCoreApplication::instance()->installEventFilter(nhui_guard = new NHUIHomeGuard(slot));
    return 0; // never fail: off still keeps the hooks, passing through
}

NickelHook(
    .init  = nhui_init,
    .info  = &NickelGrid,
    .hook  = NickelGridHook,
    .dlsym = NickelGridDlsym,
)

// NickelHook sets the hooks before it calls init, so check first whether the
// mod is off: then nothing of Nickel's is touched at all. Runs before
// NickelHook's own constructor and its failsafe, so only plain file calls here.
// The move from NickelHomeUI needs more, and stays in init.
__attribute__((constructor(200))) static void nhui_check_first() {
    struct stat st;
    if (!stat(NHUI_DIR "/uninstall-now", &st) || !stat(NHUI_OLD_LIB, &st) || !stat(NHUI_OLD_PARKED, &st)
        || (!stat(NHUI_OLD_DIR, &st) && stat(NHUI_DIR, &st)))
        return;
    nhui_safety_init();
    nhui_checked = true;
    if (nhui_off) {
        NickelHook.hook = nullptr;
        NickelHook.dlsym = nullptr;
    }
}

// --- config

// Reads the config file through nhui_config_get, with QSettings' value() shape.
struct NHUIIni {
    QVariant value(const QString &path, const QVariant &def = QVariant()) const {
        const int slash = path.indexOf(QLatin1Char('/'));
        const QString v = nhui_config_get(path.left(slash), path.mid(slash + 1));
        return v.isNull() ? def : QVariant(v);
    }
};

enum NHUIMode { NHUI_FILL, NHUI_FIT, NHUI_STRETCH, NHUI_CENTER, NHUI_TILE };

struct NHUIConfig {
    QString  wallpaper; // absolute path, empty for none
    NHUIMode mode     = NHUI_FILL;
    int      opacity  = 100;
    bool     statusBar = true; // let the wallpaper show through the status bar
    bool     tabBar    = false; // continue the wallpaper under the bottom tab bar
    bool     dumpTree = false;
    bool     rescanBooks = false; // debug: ask Nickel to import new books once
    QString  layoutStyle = QStringLiteral("classic");
    QString  layoutFile = QStringLiteral(NHUI_DIR "/home.json"); // for layoutStyle "custom"
};

static bool nhui_bool(const QVariant &v, bool def) {
    const QString s = v.toString().trimmed().toLower();
    if (s == QLatin1String("true") || s == QLatin1String("1")) return true;
    if (s == QLatin1String("false") || s == QLatin1String("0")) return false;
    return def;
}

static NHUIMode nhui_mode(const QString &name) {
    const QString mode = name.trimmed().toLower();
    if (mode == QLatin1String("fit"))     return NHUI_FIT;
    if (mode == QLatin1String("stretch")) return NHUI_STRETCH;
    if (mode == QLatin1String("center"))  return NHUI_CENTER;
    if (mode == QLatin1String("tile"))    return NHUI_TILE;
    if (mode != QLatin1String("fill"))    nh_log("config: unknown wallpaper/mode '%s', using fill", qPrintable(mode));
    return NHUI_FILL;
}

static QString nhui_wallpaper_path(const QString &file) {
    if (file.isEmpty() || file.toLower() == QLatin1String("none")) return QString(); // "none": chosen in the editor
    if (file == QLatin1String(NHUI_BOOK_WALLPAPER)) return file;
    return QDir::isAbsolutePath(file) ? file : QStringLiteral(NHUI_DIR "/") + file;
}

static NHUIConfig nhui_load_config() {
    NHUIConfig c;
    const QString dir = QString::fromLatin1(NHUI_DIR);
    QString file;

    if (QFile::exists(dir + QLatin1String("/config"))) {
        const NHUIIni s;
        file = s.value(QStringLiteral("wallpaper/file")).toString().trimmed();

        c.mode = nhui_mode(s.value(QStringLiteral("wallpaper/mode"), QStringLiteral("fill")).toString());

        bool ok = false;
        const int op = s.value(QStringLiteral("wallpaper/opacity"), 100).toInt(&ok);
        c.opacity = ok ? qBound(0, op, 100) : 100;

        c.statusBar = nhui_bool(s.value(QStringLiteral("wallpaper/statusbar")), true);
        c.tabBar    = nhui_bool(s.value(QStringLiteral("wallpaper/tabbar")), false);
        c.dumpTree  = nhui_bool(s.value(QStringLiteral("debug/dump_tree")), false);
        c.rescanBooks = nhui_bool(s.value(QStringLiteral("debug/rescan_books")), false);

        c.layoutStyle = s.value(QStringLiteral("layout/style"), QStringLiteral("classic")).toString().trimmed().toLower();
        const QString lf = s.value(QStringLiteral("layout/file"), QStringLiteral("home.json")).toString().trimmed();
        c.layoutFile = QDir::isAbsolutePath(lf) ? lf : dir + QLatin1Char('/') + lf;
    }

    if (file.isEmpty()) {
        for (const char *name : {"wallpaper.png", "wallpaper.jpg", "wallpaper.jpeg"}) {
            if (QFile::exists(dir + QLatin1Char('/') + QLatin1String(name))) {
                file = QLatin1String(name);
                break;
            }
        }
    }
    c.wallpaper = nhui_wallpaper_path(file);
    return c;
}

// --- wallpaper

// The current book's cover: its file and date, once a picture has asked.
static QString nhui_book_file;
static bool    nhui_book_wanted = false;

bool nhui_follows_book() { return nhui_book_wanted; }

QString nhui_book_wallpaper() {
    if (!nhui_book_wanted) {
        nhui_book_wanted = true;
        NHUIData data;
        if (data.isOpen()) nhui_book_file = nhui_book_cover(data);
    }
    return nhui_book_file.section(QLatin1Char('\n'), 0, 0);
}

void nhui_follow_book(QWidget *view, NHUIData &data) {
    if (!nhui_book_wanted) return;
    const QString now = nhui_book_cover(data);
    if (now == nhui_book_file) return;
    nhui_book_file = now;
    nhui_sync_wallpaper(view);
}

// A picture and how it is laid out: the config's, or a page's own.
struct NHUIPicture {
    QString  file; // absolute, empty for plain white
    NHUIMode mode = NHUI_FILL;
    int      opacity = 100;
    QString  book;       // for the current book's cover: which one, with its date

    NHUIPicture() {}
    explicit NHUIPicture(const NHUIConfig &c) : file(c.wallpaper), mode(c.mode), opacity(c.opacity) { findBook(); }
    // A page's, from "wallpaper" in its document; what it leaves out is the config's.
    NHUIPicture(const NHUIConfig &c, const QJsonObject &page) : NHUIPicture(c) {
        const QJsonValue v = page.value(QStringLiteral("wallpaper"));
        if (!v.isObject()) return;
        const QJsonObject o = v.toObject();
        if (o.contains(QStringLiteral("file"))) book.clear(), file = nhui_wallpaper_path(o.value(QStringLiteral("file")).toString());
        if (o.contains(QStringLiteral("mode"))) mode = nhui_mode(o.value(QStringLiteral("mode")).toString());
        opacity = qBound(0, o.value(QStringLiteral("opacity")).toInt(opacity), 100);
        findBook();
    }
    void findBook() {
        if (file != QLatin1String(NHUI_BOOK_WALLPAPER)) return;
        file = nhui_book_wallpaper();
        book = nhui_book_file;
    }
    QString key(const QSize &size) const {
        return QStringLiteral("%1 %2 %3x%4 ").arg(int(mode)).arg(opacity).arg(size.width()).arg(size.height()) + (book.isEmpty() ? file : book);
    }
};

// The picture on white, laid out on an area this big. Any thread.
static QImage nhui_compose(const NHUIPicture &pic, const QSize &area, QSize screen);

static QSize nhui_screen() {
    const QScreen *s = QGuiApplication::primaryScreen();
    return s && !s->size().isEmpty() ? s->size() : QSize(1072, 1448);
}

#ifdef NHUI_QT5
// Version 4 paints everything in the status bar white as well. Added to each
// bar once and left there: on other screens the bar behind is white anyway.
static const char nhui_statusbar_qss[] = "\nStatusBarView#StatusBarView * { background-color: transparent; }\n";
#endif

class NHUIWallpaper;

// NHUIWallpaperSlice paints the part of the wallpaper canvas that falls under
// another widget (the tab bar), from the bottom of that widget's child stack.
class NHUIWallpaperSlice : public QWidget {
public:
    NHUIWallpaperSlice(NHUIWallpaper *owner, QWidget *host);
    bool eventFilter(QObject *obj, QEvent *ev) override;
protected:
    void paintEvent(QPaintEvent*) override;
private:
    NHUIWallpaper *owner;
};

// NHUIWallpaper sits behind every other child of the home view and paints the
// picture. It is laid out once on a canvas anchored at the main window's
// top-left, so the home view, the status bar above it and (optionally) the
// tab bar below it show one continuous picture; each layer blits its slice.
//
// HomePageView spans the window from y=0 down to the tab bar; the status bar
// is a sibling laid over its top edge with an opaque stylesheet background.
// With statusBar set, Qt is told not to paint that background while Home is
// shown (every other view shares the status bar). Changing the stylesheet
// instead would restyle the whole bar on each visit, which is slow. With
// tabBar set, a slice is added under the tab bar's buttons (which have no
// background of their own) and shown only while Home is.
//
// With pages that have their own picture, the canvases of the page on screen
// and the ones beside it are kept, made ready in the background.
class NHUIWallpaper : public QWidget {
public:
    NHUIWallpaper(QWidget *view, const NHUIConfig &c)
        : QWidget(view), shared(c), view(view), pic(c), statusBar(c.statusBar), tabBar(c.tabBar) {
        setObjectName(QStringLiteral("nhuiWallpaper"));
        setAttribute(Qt::WA_TransparentForMouseEvents); // taps go to Nickel
        setFocusPolicy(Qt::NoFocus);
        view->installEventFilter(this);
        setGeometry(view->rect());
        lower();
        show();
        // Rebuilt by the editor while Home is on screen: act as if shown.
        if (view->isVisible())
            QTimer::singleShot(0, this, [this] { if (this->view->isVisible()) onShow(); });
    }

    ~NHUIWallpaper() override {
        restoreStatusBars();
        delete slice; // lives in the tab bar, not in our view
    }

    // Draw the part of the canvas under `w` into its painter `p`.
    void paintSlice(QWidget *w, QPainter &p) {
        QWidget *win = view->window();
        const QPoint at = -w->mapTo(win, QPoint(0, 0));
        if (pic.file.isEmpty()) p.fillRect(QRect(at, canvasSize()), Qt::white);
        else p.drawPixmap(at, canvas());
    }

    const NHUIConfig shared; // as last read
    bool perPage = false;    // some page has a picture of its own

    void setPicture(const NHUIPicture &next) {
        const QSize size = canvasSize();
        if (next.key(size) == pic.key(size)) return;
        pic = next;
        update();
        if (slice) slice->update();
    }

    // Makes the canvases of pics ready, off the main thread.
    void prepare(const QList<NHUIPicture> &pics) {
        const QSize size = canvasSize(), screen = nhui_screen();
        if (!view->isVisible()) return;
        beside.clear();
        for (const NHUIPicture &n : pics) beside.insert(n.key(size));
        for (const NHUIPicture &n : pics) {
            const QString key = n.key(size);
            if (n.file.isEmpty() || key == pic.key(size) || find(key) >= 0 || coming.contains(key)) continue;
            coming.insert(key);
            QThreadPool::globalInstance()->start(new Job(this, n, size, screen));
        }
    }

    bool eventFilter(QObject *obj, QEvent *ev) override {
        // Nickel adds a second StatusBarView to the main window shortly after
        // Home first shows. ChildAdded arrives while the child is still being
        // constructed (its class is not StatusBarView yet), so look on the
        // next event loop pass.
        if (obj == mainWindow && ev->type() == QEvent::ChildAdded && statusBar && view->isVisible()) {
            QTimer::singleShot(0, this, [this] { if (view->isVisible()) clearStatusBars(); });
            return false;
        }
        if (obj != view)
            return false;
        switch (ev->type()) {
        case QEvent::Resize:
            setGeometry(view->rect());
            lower();
            break;
        case QEvent::Show:
            onShow();
            break;
        case QEvent::Hide:
            restoreStatusBars();
            if (slice)
                slice->hide();
            break;
        default:
            break;
        }
        return false; // never swallow Nickel's events
    }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        paintSlice(this, p);
    }

private:
    // Reads and lays out a picture, then hands it over on the main thread.
    class Inbox;
    class Done : public QEvent {
    public:
        Done(const QPointer<QWidget> &to, const QString &key, const QImage &image)
            : QEvent(QEvent::Type(QEvent::User + 71)), to(to), key(key), image(image) {}
        const QPointer<QWidget> to;
        const QString key;
        const QImage image;
    };
    class Inbox : public QObject { // outlives every wallpaper
    public:
        static Inbox *one() { static Inbox *i = new Inbox; return i; }
        bool event(QEvent *ev) override {
            if (ev->type() != QEvent::Type(QEvent::User + 71)) return QObject::event(ev);
            Done *d = static_cast<Done*>(ev);
            if (d->to) static_cast<NHUIWallpaper*>(d->to.data())->arrived(d->key, d->image);
            return true;
        }
    };
    class Job : public QRunnable {
    public:
        Job(NHUIWallpaper *to, const NHUIPicture &pic, const QSize &size, const QSize &screen)
            : to(to), pic(pic), size(size), screen(screen), inbox(Inbox::one()) {}
        void run() override { QCoreApplication::postEvent(inbox, new Done(to, pic.key(size), nhui_compose(pic, size, screen))); }
    private:
        const QPointer<QWidget> to;
        const NHUIPicture pic;
        const QSize size, screen;
        Inbox *inbox;
    };

    void arrived(const QString &key, const QImage &image) {
        coming.remove(key);
        if (find(key) < 0) keep(key, QPixmap::fromImage(image));
    }

    int find(const QString &key) const {
        for (int i = 0; i < canvases.size(); i++)
            if (canvases[i].first == key) return i;
        return -1;
    }

    // The latest used go last; the oldest go first, but never the one shown
    // or the ones beside it.
    void keep(const QString &key, const QPixmap &pm) {
        canvases.append(qMakePair(key, pm));
        const QString shown = pic.key(canvasSize());
        for (int i = 0; canvases.size() > (perPage ? 3 : 1) && i < canvases.size();)
            if (canvases[i].first == shown || (perPage && beside.contains(canvases[i].first)) || i == canvases.size() - 1) i++;
            else canvases.removeAt(i);
    }

    QPixmap canvas() {
        const QSize size = canvasSize();
        const QString key = pic.key(size);
        const int i = find(key);
        if (i >= 0) {
            if (i < canvases.size() - 1) canvases.move(i, canvases.size() - 1);
            return canvases.last().second;
        }
        QElapsedTimer t;
        t.start();
        const QPixmap pm = QPixmap::fromImage(nhui_compose(pic, size, nhui_screen()));
        keep(key, pm);
        nh_log("wallpaper: %s (mode %d, opacity %d, statusbar %d, tabbar %d) in %lld ms", qPrintable(pic.file),
               (int)pic.mode, pic.opacity, statusBar, tabBar, (long long)t.elapsed());
        return pm;
    }

    void onShow() {
        // Home reads the book with its widgets; without any, it is read here.
        if (nhui_follows_book()) {
            NHUIHome *home = NHUIHome::of(view);
            if (!home || !home->refreshes()) {
                NHUIData data;
                if (data.isOpen()) nhui_follow_book(view, data);
            }
        }
        if (statusBar) {
            QWidget *win = view->window();
            if (win && win != view && win != mainWindow) {
                if (mainWindow) mainWindow->removeEventFilter(this);
                mainWindow = win;
                mainWindow->installEventFilter(this);
            }
            clearStatusBars();
        }
        if (tabBar)
            showTabBarSlice();
        // The pages beside this one, once Home has settled.
        if (perPage)
            QTimer::singleShot(400, this, [this] { nhui_sync_wallpaper(view); });
    }

    // The canvas covers the window from its top-left: down to the bottom of
    // the home view, or the whole window when the tab bar shares it.
    QSize canvasSize() const {
        QWidget *win = view->window();
        if (!win || win == view)
            return view->size();
        if (tabBar && slice)
            return win->size();
        return QSize(win->width(), view->mapTo(win, QPoint(0, view->height())).y());
    }

    // Put a slice at the bottom of the tab bar (MainNavView, found by class
    // name) the first time Home shows, and show it again on later visits.
    void showTabBarSlice() {
        if (!slice) {
            QWidget *win = view->window();
            if (!win || win == view)
                return;
            for (QWidget *w : win->findChildren<QWidget*>()) {
                if (qstrcmp(w->metaObject()->className(), "MainNavView") == 0) {
                    slice = new NHUIWallpaperSlice(this, w);
#ifdef NHUI_QT5
                    // Version 4 paints the tabs white; the bar behind them stays
                    // white on the other screens, where the slice is hidden.
                    w->setStyleSheet(w->styleSheet() + QStringLiteral("\nMainNavView#MainNavView * { background-color: transparent; }\n"));
#endif
                    break;
                }
            }
            if (!slice) {
                nh_log("tabbar: MainNavView not found, leaving the tab bar alone");
                tabBar = false;
                return;
            }
            update(); // the canvas grows to the whole window
            nh_log("tabbar: added wallpaper under %p", (void*)slice->parentWidget());
        }
        slice->setGeometry(slice->parentWidget()->rect());
        slice->lower();
        slice->show();
    }

    // Make every visible StatusBarView in the window see-through. They are
    // found by class name, since StatusBarView is private to libnickel.
    void clearStatusBars() {
        QWidget *win = view->window();
        if (!win || win == view)
            return;
        for (QWidget *w : win->findChildren<QWidget*>()) {
            if (qstrcmp(w->metaObject()->className(), "StatusBarView") != 0)
                continue;
            bool known = false;
            for (const QPointer<QWidget> &sb : cleared)
                known = known || sb == w;
            if (known || w->testAttribute(Qt::WA_NoSystemBackground))
                continue;
#ifdef NHUI_QT5
            if (!w->styleSheet().contains(QLatin1String(nhui_statusbar_qss)))
                w->setStyleSheet(w->styleSheet() + QLatin1String(nhui_statusbar_qss));
#endif
            w->setAttribute(Qt::WA_NoSystemBackground);
            w->update();
            cleared.append(w);
        }
    }

    void restoreStatusBars() {
        for (const QPointer<QWidget> &sb : cleared) {
            if (!sb)
                continue;
            sb->setAttribute(Qt::WA_NoSystemBackground, false);
            sb->update();
        }
        cleared.clear();
    }

    QWidget  *view;
    NHUIPicture pic;
    bool      statusBar;
    bool      tabBar;
    QPointer<QWidget> mainWindow; // main window, watched for new status bars
    QPointer<NHUIWallpaperSlice> slice; // under the tab bar, when tabBar is set
    QList<QPair<QString, QPixmap>> canvases; // by NHUIPicture::key()
    QSet<QString> coming;                    // being made ready
    QSet<QString> beside;                    // of the pages beside this one

    QList<QPointer<QWidget>> cleared; // the status bars without a background now
};

NHUIWallpaperSlice::NHUIWallpaperSlice(NHUIWallpaper *owner, QWidget *host)
    : QWidget(host), owner(owner) {
    setObjectName(QStringLiteral("nhuiWallpaperSlice"));
    setAttribute(Qt::WA_TransparentForMouseEvents); // taps go to the tab bar
    setFocusPolicy(Qt::NoFocus);
    // The tab bar may still be mid-layout when Home first shows; follow it.
    host->installEventFilter(this);
}

bool NHUIWallpaperSlice::eventFilter(QObject *obj, QEvent *ev) {
    if (obj == parentWidget() && ev->type() == QEvent::Resize) {
        setGeometry(parentWidget()->rect());
        lower();
    }
    return false;
}

void NHUIWallpaperSlice::paintEvent(QPaintEvent*) {
    QPainter p(this);
    owner->paintSlice(this, p);
}

static QImage nhui_compose(const NHUIPicture &pic, const QSize &area, QSize screen) {
    QImage out(area, QImage::Format_RGB32);
    out.fill(Qt::white);
    if (pic.file.isEmpty()) return out;

    // Read in one go; QImageReader closes the file when it is destroyed.
    // Decoded no bigger than the screen needs: a phone photo would otherwise
    // take ~50 MB while decoding and stay at several times the screen's size.
    // Scaling or cropping here gives the same picture the canvas would draw.
    QImage image;
    {
        QImageReader reader(pic.file);
        if (!pic.book.isEmpty()) reader.setDecideFormatFromContent(true); // Nickel's own ending
        if (!NHUIInput::image(reader)) return out;
        reader.setAutoTransform(true);
        screen = QSize(qMin(screen.width(), screen.height()), qMax(screen.width(), screen.height()));
        const QSize stored = reader.size();
        const int turn = int(reader.transformation());
        const bool turned = turn & 4; // QImageIOHandler::TransformationRotate90
        const QSize shown = turned ? stored.transposed() : stored;
        if (shown.isValid() && (shown.width() > screen.width() || shown.height() > screen.height())) {
            if (pic.mode == NHUI_CENTER || pic.mode == NHUI_TILE) {
                // Drawn at its own size: only the part on screen is needed.
                // (Not for rotated or flipped photos, whose clip would be in
                // the file's own orientation.)
                if (turn == 0) {
                    const QSize part(qMin(stored.width(), screen.width()), qMin(stored.height(), screen.height()));
                    const QPoint at = pic.mode == NHUI_TILE ? QPoint(0, 0)
                                    : QPoint((stored.width() - part.width()) / 2, (stored.height() - part.height()) / 2);
                    reader.setClipRect(QRect(at, part));
                }
            } else {
                // Fit needs it to fit the screen; fill and stretch to cover it.
                const qreal sx = qreal(screen.width()) / shown.width(), sy = qreal(screen.height()) / shown.height();
                const qreal f = pic.mode == NHUI_FIT ? qMin(sx, sy) : qMax(sx, sy);
                if (f < 1) {
                    const QSize t(qMax(1, qRound(shown.width() * f)), qMax(1, qRound(shown.height() * f)));
                    reader.setScaledSize(turned ? t.transposed() : t);
                }
            }
        }
        image = reader.read();
        if (image.isNull()) {
            nh_log("wallpaper: could not read %s: %s", qPrintable(pic.file), qPrintable(reader.errorString()));
            return out;
        }
    }
    // Bound memory use: nothing needs more than a few panel-sized images.
    if (image.width() > 2 * 1680 || image.height() > 2 * 1680)
        image = image.scaled(2 * 1680, 2 * 1680, Qt::KeepAspectRatio, Qt::SmoothTransformation);

    QPainter p(&out);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    p.setOpacity(pic.opacity / 100.0);
    const QRect all(QPoint(0, 0), area);
    if (pic.mode == NHUI_TILE) {
        p.fillRect(all, QBrush(image));
    } else if (pic.mode == NHUI_STRETCH) {
        p.drawImage(all, image);
    } else {
        QSize s = image.size();
        // A cover shaped too unlike the screen (square, or a wide one) would
        // lose its title: it is shown whole, on its own average colour.
        bool whole = pic.mode == NHUI_FIT;
        if (!pic.book.isEmpty() && pic.mode == NHUI_FILL) {
            const qreal a = qreal(s.width()) / s.height(), b = qreal(area.width()) / area.height();
            whole = a > b ? b / a < 0.85 : a / b < 0.7;
        }
        if (whole && !pic.book.isEmpty()) {
            const QImage small = image.scaled(16, 16, Qt::IgnoreAspectRatio, Qt::SmoothTransformation).convertToFormat(QImage::Format_RGB32);
            int r = 0, g = 0, b = 0;
            for (int y = 0; y < 16; y++)
                for (int x = 0; x < 16; x++) {
                    const QRgb c = small.pixel(x, y);
                    r += qRed(c); g += qGreen(c); b += qBlue(c);
                }
            p.fillRect(all, QColor(r / 256, g / 256, b / 256));
        }
        if (whole) s.scale(area, Qt::KeepAspectRatio);
        else if (pic.mode == NHUI_FILL) s.scale(area, Qt::KeepAspectRatioByExpanding);
        p.drawImage(QRect((area.width() - s.width()) / 2, (area.height() - s.height()) / 2, s.width(), s.height()), image);
    }
    return out;
}

static NHUIWallpaper *nhui_wallpaper_of(QWidget *view) {
    for (QObject *o : view->children())
        if (o->objectName() == QLatin1String("nhuiWallpaper"))
            return static_cast<NHUIWallpaper*>(o);
    return nullptr;
}

static QPointer<QWidget> nhui_wallpaper_view; // the home view that is ready for one

static void nhui_set_wallpaper(QWidget *view, const NHUIConfig &c) {
    delete nhui_wallpaper_of(view);
    nhui_wallpaper_view = view;
    if (!c.wallpaper.isEmpty()) new NHUIWallpaper(view, c);
    nhui_sync_wallpaper(view);
}

void nhui_reload_wallpaper(QWidget *view) { nhui_set_wallpaper(view, nhui_load_config()); }

void nhui_sync_wallpaper(QWidget *view) {
    NHUIHome *home = NHUIHome::of(view);
    if (!home || nhui_wallpaper_view != view) return;
    const int n = home->pageCount(), at = home->page();
    bool own = false;
    for (int i = 0; i < n; i++) own |= home->pageDoc(i).value(QStringLiteral("wallpaper")).isObject();
    NHUIWallpaper *w = nhui_wallpaper_of(view);
    const bool book = w && w->shared.wallpaper == QLatin1String(NHUI_BOOK_WALLPAPER);
    if (!own && !book && (!w || !w->perPage)) return;
    if (!w) w = new NHUIWallpaper(view, nhui_load_config());
    w->perPage = own;
    if (at >= n || !own) { w->setPicture(NHUIPicture(w->shared)); return; }
    w->setPicture(NHUIPicture(w->shared, home->pageDoc(at)));
    QList<NHUIPicture> near;
    for (int i : { at + 1, at - 1 })
        if (i >= 0 && i < n) near.append(NHUIPicture(w->shared, home->pageDoc(i)));
    w->prepare(near);
}

// --- widget tree dump

static void nhui_dump_widget(QWidget *w, int depth, QString &out) {
    const QRect g = w->geometry();
    const QString line = QString::fromLatin1("%1%2 \"%3\" %4x%5+%6+%7%8%9")
        .arg(QString(depth * 2, QLatin1Char(' ')))
        .arg(QString::fromLatin1(w->metaObject()->className()))
        .arg(w->objectName())
        .arg(g.width()).arg(g.height()).arg(g.x()).arg(g.y())
        .arg(w->isVisible() ? QString() : QString::fromLatin1(" [hidden]"))
        .arg(w->styleSheet().isEmpty() ? QString() : QString::fromLatin1(" [qss]"));
    out += line;
    // What could cover the wallpaper.
    if (w->autoFillBackground()) out += QString::fromLatin1(" [fill %1]").arg(w->palette().color(w->backgroundRole()).name());
    if (w->testAttribute(Qt::WA_OpaquePaintEvent)) out += QLatin1String(" [opaque]");
    if (w->testAttribute(Qt::WA_StyledBackground)) out += QLatin1String(" [styled]");
    if (QLayout *l = w->layout()) {
        const QMargins m = l->contentsMargins();
        out += QString::fromLatin1(" {%1 spacing=%2 margins=%3,%4,%5,%6}")
            .arg(QString::fromLatin1(l->metaObject()->className())).arg(l->spacing())
            .arg(m.left()).arg(m.top()).arg(m.right()).arg(m.bottom());
    }
    out += QLatin1Char('\n');

    for (QObject *child : w->children())
        if (child->isWidgetType())
            nhui_dump_widget(static_cast<QWidget*>(child), depth + 1, out);
}

static void nhui_dump_tree(QWidget *view) {
    // The view's ancestors first, then the whole window, so siblings such as
    // the status bar and tab bar show up too.
    QString out = QString::fromLatin1("# ancestors of HomePageView\n");
    for (QWidget *w = view->parentWidget(); w; w = w->parentWidget()) {
        const QRect g = w->geometry();
        out += QString::fromLatin1("%1 \"%2\" %3x%4+%5+%6\n")
            .arg(QString::fromLatin1(w->metaObject()->className())).arg(w->objectName())
            .arg(g.width()).arg(g.height()).arg(g.x()).arg(g.y());
    }
    out += QString::fromLatin1("# application stylesheet\n%1\n").arg(qApp->styleSheet());
    out += QString::fromLatin1("# window\n");
    nhui_dump_widget(view->window(), 0, out);

    // Each distinct stylesheet once, keyed by class and object name: these
    // are the rules any restyling has to outrank.
    out += QString::fromLatin1("\n# stylesheets\n");
    QList<QString> seen;
    for (QWidget *w : view->window()->findChildren<QWidget*>()) {
        if (w->styleSheet().isEmpty())
            continue;
        const QString key = QString::fromLatin1(w->metaObject()->className()) + QLatin1Char('#') + w->objectName();
        if (seen.contains(key))
            continue;
        seen.append(key);
        out += QString::fromLatin1("## %1\n%2\n\n").arg(key, w->styleSheet().trimmed());
    }

    // Write and close straight away: never hold files open on /mnt/onboard,
    // which is exported over USB mass storage.
    if (!QDir().mkpath(QString::fromLatin1(NHUI_DIR))) {
        nh_log("could not create %s", NHUI_DIR);
        return;
    }
    QFile f(QString::fromLatin1(NHUI_DIR "/home-tree.txt"));
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
        nh_log("could not write home-tree.txt");
        return;
    }
    f.write(out.toUtf8());
    f.close();
    nh_log("wrote %s/home-tree.txt", NHUI_DIR);
}

// Waits for the first Show event, then dumps once the event loop has laid the
// view out. Owned by the view, so it goes away with it.
class NHUIShowWatcher : public QObject {
public:
    explicit NHUIShowWatcher(QWidget *view) : QObject(view), view(view) {}

    bool eventFilter(QObject *obj, QEvent *ev) override {
        if (obj == view && ev->type() == QEvent::Show && !dumped) {
            dumped = true;
            QPointer<QWidget> v = view;
            QTimer::singleShot(0, this, [v] {
                if (v) nhui_dump_tree(v);
            });
        }
        return false; // never swallow Nickel's events
    }

private:
    QWidget *view;
    bool dumped = false;
};

// --- hook

extern "C" __attribute__((visibility("default")))
void _nhui_homepageview_hook(HomePageView *_this, QWidget *parent) {
    static HomePageView *building = nullptr;
    if (building == _this && HomePageView_original)
        return HomePageView_original(_this, parent); // passed on by the mod below
    if (nhui_guard) nhui_guard->deleteLater();
    nhui_guard = nullptr;
    building = _this;
    HomePageView_HomePageView(_this, parent);
    building = nullptr;
    if (nhui_off)
        return; // disabled or in safe mode: Nickel's own Home
    nh_log("HomePageView constructed (%p)", (void*)_this);
    nhui_safety_home_shown();
    nh_log("Home: scale=%.2f, book actions=%d, menu=%d", double(nhui_accessibility_scale()),
           int(nhui_can_open_books()), int(nhui_can_book_menu()));

    QElapsedTimer t;
    t.start();
    const NHUIConfig c = nhui_load_config();
#ifdef NHUI_QT5
    // Version 4's own style makes every widget white, which would hide the
    // wallpaper. Nickel's more specific rules still win over this one.
    _this->setStyleSheet(_this->styleSheet() + QStringLiteral("\n* { background-color: transparent; }\n"));
#endif
    nhui_look_install();
    nhui_look_watch_home(_this);
    NHUIHome::attach(_this, c.layoutStyle, c.layoutFile);
    const qint64 layoutMs = t.elapsed();
    nhui_set_wallpaper(_this, c);
    nh_log("timing: Home built in %lld ms (layout and widgets %lld, wallpaper %lld)",
           (long long)t.elapsed(), (long long)layoutMs, (long long)(t.elapsed() - layoutMs));
    if (c.dumpTree)
        _this->installEventFilter(new NHUIShowWatcher(_this));

    // Debug: import books copied in without a USB session (the emulator has
    // none). Once per Nickel run, after Home has had time to settle.
    static bool rescanned = false;
    if (c.rescanBooks && !rescanned && PlugWorkflowManager_sharedInstance && PlugWorkflowManager_sync) {
        rescanned = true;
        QTimer::singleShot(5000, _this, [] {
            nh_log("debug: rescanning books");
            PlugWorkflowManager_sync(PlugWorkflowManager_sharedInstance());
        });
    }
}
