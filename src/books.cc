// Opening a book from a custom tile.
//
// Nickel's Home tile opens a book with VolumeManager::getById followed by
// ReadingViewMixin::showReaderOrInfo, but ReadingViewMixin cannot be created
// from outside. ReadBookActionProxy can: it is what Nickel's "Read" menu item
// and button use, takes just a parent and a Volume, and its onSelected() runs
// the whole sequence (download checks, OverDrive and subscription books, then
// AbstractReadingViewMixin::showReader).
//
// The mod has to allocate ReadBookActionProxy itself, so it must know the
// object's size, listed below for each firmware checked: 112 bytes on 6.1 and 5.18 (its
// deleting destructor frees 0x70), 52 on 4.46 (what Nickel allocates). On any other firmware opening stays off, so a
// layout change there can never write past the object.

#include "books.h"

#include <QFile>
#include <QObject>
#include <QCoreApplication>
#include <QPointer>
#include <QRect>
#include <QWidget>
#include <QString>

#include <cstring>
#include <new>

#include <NickelHook.h>

const void    *(*NHUI_Device_getCurrentDevice)();
const QString &(*NHUI_Device_getDbName)(const void *device);
void           (*NHUI_VolumeManager_getById)(void *volumeOut, const QString &contentId, const QString &dbName);
bool           (*NHUI_Volume_isValid)(const void *volume);
void           (*NHUI_Volume_dtor)(void *volume);
void           (*NHUI_ReadBookActionProxy_ctor)(void *self, QObject *parent, const void *volume);
void           (*NHUI_ReadBookActionProxy_onSelected)(void *self);
void           (*NHUI_ThisBookMenu_ctor)(void *self, QWidget *parent, const void *volume, const void *tab, bool flag);
void           (*NHUI_Tab_ctor)(void *self);
void           (*NHUI_AbstractController_forceCleanup)(void *self);

// Firmware versions whose ReadBookActionProxy size has been checked.
// proxySize: ReadBookActionProxy; menuSize: ThisBookMenuController (what
// SingleBookHomeWidget::longPress allocates); menuShow: the vtable slot it
// calls to show the menu; menuBase: where its AbstractController is, which it
// closes an earlier menu through.
static const struct { const char *version; unsigned proxySize, menuSize, menuShow, menuBase; } nhui_known_firmware[] = {
#ifdef NHUI_QT5
    { "4.46.23852", 52, 284, 13, 12 },
#else
    { "6.1.286258", 112, 376, 13, 8 },
    { "5.18.270971", 112, 376, 13, 8 },
    { "5.18.264769", 112, 376, 13, 8 }, // Tolino
#endif
};
static unsigned nhui_menu_size = 0, nhui_menu_show = 0, nhui_menu_base = 0;

// Volume is 12 bytes on 6.1 and 8 on 4.46 (vtable, shared data pointer, flags); the buffer
// leaves plenty of room should a firmware grow it.
static const unsigned NHUI_VOLUME_BUFFER = 256;

static unsigned nhui_proxy_size() {
    static int size = -1;
    if (size >= 0)
        return (unsigned)size;
    size = 0;

    // .kobo/version: serial,kernel,firmware,...
    QFile f(QStringLiteral("/mnt/onboard/.kobo/version"));
    QString fw;
    if (f.open(QIODevice::ReadOnly))
        fw = QString::fromLatin1(f.readLine()).trimmed().section(QLatin1Char(','), 2, 2);
    for (const auto &k : nhui_known_firmware)
        if (fw == QLatin1String(k.version))
            size = (int)k.proxySize, nhui_menu_size = k.menuSize, nhui_menu_show = k.menuShow,
            nhui_menu_base = k.menuBase;
    if (!size)
        nh_log("books: firmware '%s' has not been checked, opening books from custom tiles is off", qPrintable(fw));
    return (unsigned)size;
}

bool nhui_can_open_books() {
    return NHUI_Device_getCurrentDevice && NHUI_Device_getDbName && NHUI_VolumeManager_getById
        && NHUI_Volume_isValid && NHUI_Volume_dtor
        && NHUI_ReadBookActionProxy_ctor && NHUI_ReadBookActionProxy_onSelected
        && nhui_proxy_size();
}

bool nhui_open_book(const QString &contentId, QObject *owner) {
    if (!nhui_can_open_books()) {
        nh_log("books: cannot open books on this firmware");
        return false;
    }
    const void *device = NHUI_Device_getCurrentDevice();
    if (!device)
        return false;

    alignas(8) unsigned char volume[NHUI_VOLUME_BUFFER];
    memset(volume, 0, sizeof volume);
    NHUI_VolumeManager_getById(volume, contentId, NHUI_Device_getDbName(device));

    const bool valid = NHUI_Volume_isValid(volume);
    if (valid) {
        // One helper at a time: the previous one has finished by the time
        // Home can be tapped again.
        static QPointer<QObject> last;
        if (last)
            last->deleteLater();

        // BookActionProxyBase, a QObject, is the primary base at offset 0, so
        // the object is a QObject owned by owner. Its deleting destructor
        // frees it with operator delete, matching operator new here.
        const unsigned size = nhui_proxy_size();
        void *mem = ::operator new(size);
        memset(mem, 0, size);
        NHUI_ReadBookActionProxy_ctor(mem, owner, volume);
        last = static_cast<QObject*>(mem);
        nh_log("books: opening %s", qPrintable(contentId));
        NHUI_ReadBookActionProxy_onSelected(mem);
    } else {
        nh_log("books: Nickel does not know %s", qPrintable(contentId));
    }
    NHUI_Volume_dtor(volume);
    return valid;
}

bool nhui_can_book_menu() {
    return nhui_can_open_books() && NHUI_ThisBookMenu_ctor && NHUI_Tab_ctor
        && NHUI_AbstractController_forceCleanup && nhui_menu_size && nhui_menu_show;
}

bool nhui_book_menu(const QString &contentId, QWidget *widget, const QRect &anchor) {
    if (!widget || !nhui_can_book_menu()) {
        nh_log("books: Nickel's book menu is not available");
        return false;
    }
    const void *device = NHUI_Device_getCurrentDevice();
    if (!device)
        return false;

    // The menu keeps a reference to the Volume, so it lives on the heap
    // until the menu is gone.
    unsigned char *volume = static_cast<unsigned char*>(::operator new(NHUI_VOLUME_BUFFER));
    memset(volume, 0, NHUI_VOLUME_BUFFER);
    NHUI_VolumeManager_getById(volume, contentId, NHUI_Device_getDbName(device));
    if (!NHUI_Volume_isValid(volume)) {
        nh_log("books: Nickel does not know %s", qPrintable(contentId));
        NHUI_Volume_dtor(volume);
        ::operator delete(volume);
        return false;
    }

    // Like Nickel, close a menu that is still up first.
    static QPointer<QObject> last;
    if (last)
        NHUI_AbstractController_forceCleanup(reinterpret_cast<char*>(last.data()) + nhui_menu_base);

    // Nickel's default Tab, made once and kept, as Nickel does.
    static void *tab = nullptr;
    if (!tab) {
        tab = ::operator new(256);
        memset(tab, 0, 256);
        NHUI_Tab_ctor(tab);
    }

    // The menu points at its parent, so give it an invisible one over the
    // book that was held.
    QWidget *pin = new QWidget(widget);
    pin->setAttribute(Qt::WA_TransparentForMouseEvents);
    pin->setGeometry(anchor.isValid() ? anchor : widget->rect());
    pin->show();

    void *mem = ::operator new(nhui_menu_size + 64);
    memset(mem, 0, nhui_menu_size + 64);
    NHUI_ThisBookMenu_ctor(mem, pin, volume, tab, false);
    QObject *menu = static_cast<QObject*>(mem);
    last = menu;
    QPointer<QWidget> pinp(pin);
    QObject::connect(menu, &QObject::destroyed, qApp, [pinp, volume] {
        NHUI_Volume_dtor(volume);
        ::operator delete(volume);
        if (pinp)
            pinp->deleteLater();
    });
    nh_log("books: menu for %s", qPrintable(contentId));
    void **vtable = *static_cast<void***>(mem);
    reinterpret_cast<void (*)(void*)>(vtable[nhui_menu_show])(mem);
    return true;
}
