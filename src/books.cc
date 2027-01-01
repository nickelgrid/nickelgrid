// Opening a book from a custom tile.
//
// Nickel's Home tile opens a book with VolumeManager::getById followed by
// ReadingViewMixin::showReaderOrInfo, but ReadingViewMixin cannot be created
// from outside. ReadBookActionProxy can: it is what Nickel's "Read" menu item
// and button use, takes just a parent and a Volume, and its onSelected() runs
// the whole sequence (download checks, OverDrive and subscription books, then
// AbstractReadingViewMixin::showReader).
//
// The mod has to allocate ReadBookActionProxy and the book menu itself. Their
// sizes change between Kobo versions (52 and 284 bytes on 4.46, 112 and 376 on
// 5.18 and 6.1), so each gets far more than it needs. Where their base classes
// are is read from Nickel's own type information. If a function or a base is
// missing, the feature is off.

#include "books.h"

#include <QMetaType>
#include <QObject>
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QPointer>
#include <QRect>
#include <QWidget>
#include <QString>

#include <cstring>
#include <cxxabi.h>
#include <new>
#include <typeinfo>

#include <NickelHook.h>

const void    *(*NHUI_Device_getCurrentDevice)();
const QString &(*NHUI_Device_getDbName)(const void *device);
void           (*NHUI_VolumeManager_getById)(void *volumeOut, const QString &contentId, const QString &dbName);
bool           (*NHUI_Volume_isValid)(const void *volume);
void           (*NHUI_Volume_dtor)(void *volume);
void           (*NHUI_ReadBookActionProxy_ctor)(void *self, QObject *parent, const void *volume);
void           (*NHUI_ReadBookActionProxy_onSelected)(void *self);
void           (*NHUI_ThisBookMenu_ctor)(void *self, QWidget *parent, const void *volume, const void *tab, bool flag);
void           (*NHUI_ThisBookMenu_ctor3)(void *self, QWidget *parent, const void *volume, const void *tab); // before 5
void           (*NHUI_ThisBookMenu_show)(void *self);
const void    *NHUI_ReadBookActionProxy_vtable;
const void    *NHUI_ThisBookMenu_vtable;
void           (*NHUI_Tab_ctor)(void *self);
void           (*NHUI_AbstractController_forceCleanup)(void *self);

// Room for an object of Nickel's, many times the largest size seen.
static const unsigned NHUI_OBJECT_BUFFER = 4096;

// Volume is 12 bytes on 6.1 and 8 on 4.46 (vtable, shared data pointer, flags).
static const unsigned NHUI_VOLUME_BUFFER = 256;

int (*NHUI_volumeType)();

// Nickel registers Volume with Qt, which knows its real size.
static bool nhui_volume_fits() {
    if (!NHUI_volumeType) return true;
    const int id = NHUI_volumeType();
#ifdef NHUI_QT5
    const int size = QMetaType::sizeOf(id);
#else
    const int size = int(QMetaType(id).sizeOf());
#endif
    nh_log("books: Volume is %d bytes", size);
    return size <= int(NHUI_VOLUME_BUFFER);
}

static void *nhui_object_buffer() {
    void *mem = ::operator new(NHUI_OBJECT_BUFFER);
    memset(mem, 0, NHUI_OBJECT_BUFFER);
    return mem;
}

// Where a class has the base with that mangled name, or -1 without one.
static long nhui_base_offset(const std::type_info *t, const char *base) {
    if (!t)
        return -1;
    if (!strcmp(t->name(), base))
        return 0;
    if (auto si = dynamic_cast<const abi::__si_class_type_info*>(t))
        return nhui_base_offset(si->__base_type, base);
    if (auto vmi = dynamic_cast<const abi::__vmi_class_type_info*>(t)) {
        for (unsigned i = 0; i < vmi->__base_count; i++) {
            const abi::__base_class_type_info &b = vmi->__base_info[i];
            if (b.__is_virtual_p())
                continue;
            const long in = nhui_base_offset(b.__base_type, base);
            if (in >= 0)
                return in + (long)b.__offset();
        }
    }
    return -1;
}

// The same from a class's vtable symbol: its second word is the type information.
static long nhui_vtable_base(const void *vtable, const char *base) {
    return vtable ? nhui_base_offset(static_cast<const std::type_info *const *>(vtable)[1], base) : -1;
}

bool nhui_can_open_books() {
    // It is handed to Qt as a QObject, so that has to come first in it.
    static const bool proxyOk = nhui_vtable_base(NHUI_ReadBookActionProxy_vtable, "7QObject") == 0;
    static const bool volumeOk = nhui_volume_fits();
    return NHUI_Device_getCurrentDevice && NHUI_Device_getDbName && NHUI_VolumeManager_getById
        && NHUI_Volume_isValid && NHUI_Volume_dtor
        && NHUI_ReadBookActionProxy_ctor && NHUI_ReadBookActionProxy_onSelected
        && proxyOk && volumeOk;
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

        // A QObject owned by owner. Its deleting destructor frees it with
        // operator delete, matching operator new here.
        void *mem = nhui_object_buffer();
        NHUI_ReadBookActionProxy_ctor(mem, owner, volume);
        last = static_cast<QObject*>(mem);
        nh_log("books: opening a book");
        NHUI_ReadBookActionProxy_onSelected(mem);
    } else {
        nh_log("books: Nickel does not know this book");
    }
    NHUI_Volume_dtor(volume);
    return valid;
}

// Where the menu's AbstractController is, which closes an earlier menu.
static long nhui_menu_controller() {
    static const long at = nhui_vtable_base(NHUI_ThisBookMenu_vtable, "7QObject") == 0
                         ? nhui_vtable_base(NHUI_ThisBookMenu_vtable, "18AbstractController") : -1;
    static bool said = false;
    if (!said)
        nh_log("books: the menu's controller is at %ld", at);
    said = true;
    return at;
}

bool nhui_can_book_menu() {
    return nhui_can_open_books() && (NHUI_ThisBookMenu_ctor || NHUI_ThisBookMenu_ctor3) && NHUI_ThisBookMenu_show
        && NHUI_Tab_ctor && NHUI_AbstractController_forceCleanup && nhui_menu_controller() >= 0;
}

static QElapsedTimer nhui_menu_shown;
bool nhui_book_menu_used() { return nhui_menu_shown.isValid() && nhui_menu_shown.elapsed() < 3 * 60 * 1000; }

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
        nh_log("books: Nickel does not know this book");
        NHUI_Volume_dtor(volume);
        ::operator delete(volume);
        return false;
    }

    // Like Nickel, close a menu that is still up first.
    static QPointer<QObject> last;
    if (last)
        NHUI_AbstractController_forceCleanup(reinterpret_cast<char*>(last.data()) + nhui_menu_controller());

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

    void *mem = nhui_object_buffer();
    if (NHUI_ThisBookMenu_ctor)
        NHUI_ThisBookMenu_ctor(mem, pin, volume, tab, false);
    else
        NHUI_ThisBookMenu_ctor3(mem, pin, volume, tab);
    QObject *menu = static_cast<QObject*>(mem);
    last = menu;
    QPointer<QWidget> pinp(pin);
    QObject::connect(menu, &QObject::destroyed, qApp, [pinp, volume] {
        NHUI_Volume_dtor(volume);
        ::operator delete(volume);
        if (pinp)
            pinp->deleteLater();
    });
    nh_log("books: showing the menu");
    NHUI_ThisBookMenu_show(mem);
    nhui_menu_shown.start();
    return true;
}
