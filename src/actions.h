#ifndef NHUI_ACTIONS_H
#define NHUI_ACTIONS_H

// Quick actions for the "actions" widget. Navigation goes through Nickel's
// own tab bar (its Qt signals, no private symbols); sync, sleep and Wi-Fi
// call Nickel's singletons, resolved optionally in nickelgrid.cc.

#include <QList>
#include <QPair>
#include <QString>

class QWidget;

extern void *(*NHUI_N3SyncManager_sharedInstance)();
extern void  (*NHUI_N3SyncManager_sync)(void *self);
extern void *(*NHUI_N3PowerWorkflowManager_sharedInstance)();
extern void  (*NHUI_N3PowerWorkflowManager_requestSleep)(void *self);
extern void *(*NHUI_ShelfWorkflowManager_sharedInstance)();
extern void  (*NHUI_ShelfWorkflowManager_showBooksInShelf)(void *self, const QString &internalName, const QString &from);
extern void *(*NHUI_WirelessWorkflowManager_sharedInstance)();
extern bool  (*NHUI_WirelessWorkflowManager_isAirplaneMode)(void *self);
extern void  (*NHUI_WirelessWorkflowManager_setAirplaneMode)(void *self, bool on);

// Actions: books, discover, notebooks, activity, more (tabs), sync, wifi
// (airplane mode toggle), sleep; koreader when KOReader is installed; and
// "button:NAME" for each [button NAME] section in the config, which runs its
// run= command.
bool    nhui_action_known(const QString &action);
QString nhui_action_label(const QString &action);
// For toggles: 1 on, 0 off, -1 not a toggle or unknown.
int     nhui_action_state(const QString &action);
// Runs the action after the current event finishes. from finds the window.
void    nhui_run_action(const QString &action, QWidget *from);
// Opens one of Nickel's collections, or My Books when that isn't possible, after
// the current event finishes. id: NHUICollection::id.
void    nhui_open_collection(const QString &id, QWidget *from);
// The icon file for KOReader or a custom button: a path, a file in the mod's
// folder, or the name of one of Nickel's own icons. Empty when it has none.
QString nhui_action_icon(const QString &action);
// KOReader and the custom buttons, as (action, label), for the editor.
QList<QPair<QString, QString>> nhui_action_extras();

#endif
