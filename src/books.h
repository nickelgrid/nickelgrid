#ifndef NHUI_BOOKS_H
#define NHUI_BOOKS_H

class QObject;
class QRect;
class QString;
class QWidget;

// Private libnickel entry points, resolved (optionally) by the NickelHook
// dlsym table in nickelgrid.cc. Any of them may be null on a firmware that
// renamed it.
extern const void    *(*NHUI_Device_getCurrentDevice)();
extern const QString &(*NHUI_Device_getDbName)(const void *device);
// Returns a Volume by value: on ARM EABI the result pointer goes in r0.
extern void           (*NHUI_VolumeManager_getById)(void *volumeOut, const QString &contentId, const QString &dbName);
extern bool           (*NHUI_Volume_isValid)(const void *volume);
extern void           (*NHUI_Volume_dtor)(void *volume);
extern void           (*NHUI_ReadBookActionProxy_ctor)(void *self, QObject *parent, const void *volume);
extern void           (*NHUI_ReadBookActionProxy_onSelected)(void *self);
// Nickel's book long-press menu (Read now, View details, Add to collection...).
extern void           (*NHUI_ThisBookMenu_ctor)(void *self, QWidget *parent, const void *volume, const void *tab, bool flag);
extern void           (*NHUI_ThisBookMenu_ctor3)(void *self, QWidget *parent, const void *volume, const void *tab);
extern void           (*NHUI_ThisBookMenu_show)(void *self);
extern const void     *NHUI_ReadBookActionProxy_vtable;
extern const void     *NHUI_ThisBookMenu_vtable;
extern void           (*NHUI_Tab_ctor)(void *self);
extern int            (*NHUI_volumeType)();
extern void           (*NHUI_AbstractController_forceCleanup)(void *self);

// True when this firmware has every entry point and its helper object is laid
// out as expected (see books.cc).
bool nhui_can_open_books();

// Opens a book the way Nickel's own "Read" action does. owner parents the
// Nickel helper object, which stays alive while the book opens. Returns
// false (and logs) when the book is unknown or opening is unavailable.
bool nhui_open_book(const QString &contentId, QObject *owner);

// True when Nickel's book menu can be shown on this firmware.
bool nhui_can_book_menu();

// Shows Nickel's own long-press menu for a book, pointing at anchor (in
// widget's coordinates). Returns false (and logs) when it can't.
bool nhui_book_menu(const QString &contentId, QWidget *widget, const QRect &anchor);
// Whether that was in the last few minutes, so a book may be changing.
bool nhui_book_menu_used();

#endif
