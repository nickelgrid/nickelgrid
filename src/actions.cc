// Quick actions. See actions.h.

#include "actions.h"

#include "lang.h"
#include "layouts.h"

#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <QMetaMethod>
#include <QProcess>
#include <QMetaObject>
#include <QPointer>
#include <QTimer>
#include <QWidget>

#include <NickelHook.h>

void *(*NHUI_N3SyncManager_sharedInstance)();
void  (*NHUI_N3SyncManager_sync)(void *);
void *(*NHUI_N3PowerWorkflowManager_sharedInstance)();
void  (*NHUI_N3PowerWorkflowManager_requestSleep)(void *);
void *(*NHUI_ShelfWorkflowManager_sharedInstance)();
void  (*NHUI_ShelfWorkflowManager_showBooksInShelf)(void *, const QString &, const QString &);
void *(*NHUI_WirelessWorkflowManager_sharedInstance)();
bool  (*NHUI_WirelessWorkflowManager_isAirplaneMode)(void *);
void  (*NHUI_WirelessWorkflowManager_setAirplaneMode)(void *, bool);

static bool nhui_is_tab(const QString &a) {
    return a == QLatin1String("books") || a == QLatin1String("discover") || a == QLatin1String("notebooks")
        || a == QLatin1String("activity") || a == QLatin1String("more");
}

static const char NHUI_KOREADER[] = "/mnt/onboard/.adds/koreader/koreader.sh";

static bool nhui_koreader_installed() { return QFileInfo::exists(QLatin1String(NHUI_KOREADER)); }

// Custom buttons, from the config:
//   [button kterm]
//   label=Terminal
//   icon=kterm.png
//   run=/mnt/onboard/.adds/kterm/kterm.sh
// Read again only when the file changes.
struct NHUICustomButton { QString label, icon, run; };

static const QHash<QString, NHUICustomButton> &nhui_custom_buttons() {
    static QHash<QString, NHUICustomButton> buttons;
    static QDateTime stamp;
    static qint64 size = -1;
    const QFileInfo fi(QStringLiteral(NHUI_HOME_DIR "/config"));
    if (fi.lastModified() == stamp && fi.size() == size)
        return buttons;
    stamp = fi.lastModified();
    size = fi.size();
    buttons.clear();
    QString current;
    for (const QByteArray &line : nhui_config_read().split('\n')) {
        const QByteArray t = line.trimmed();
        if (t.startsWith('[') && t.endsWith(']')) {
            const QString s = QString::fromUtf8(t.mid(1, t.size() - 2)).trimmed();
            current = s.startsWith(QLatin1String("button "), Qt::CaseInsensitive) ? s.mid(7).trimmed() : QString();
            if (!current.isEmpty())
                buttons.insert(current, NHUICustomButton{ current, QString(), QString() });
            continue;
        }
        const int eq = t.indexOf('=');
        if (current.isEmpty() || t.startsWith(';') || t.startsWith('#') || eq <= 0)
            continue;
        const QString key = QString::fromUtf8(t.left(eq)).trimmed().toLower();
        QString v = QString::fromUtf8(t.mid(eq + 1)).trimmed(); // run= keeps its ; and #
        if (v.size() >= 2 && v.startsWith(QLatin1Char('"')) && v.endsWith(QLatin1Char('"')))
            v = v.mid(1, v.size() - 2);
        NHUICustomButton &b = buttons[current];
        if (key == QLatin1String("label")) b.label = v;
        else if (key == QLatin1String("icon")) b.icon = v;
        else if (key == QLatin1String("run")) b.run = v;
    }
    return buttons;
}

static QString nhui_custom_name(const QString &a) {
    return a.startsWith(QLatin1String("button:")) ? a.mid(7) : QString();
}

bool nhui_action_known(const QString &a) {
    if (a == QLatin1String("koreader"))
        return nhui_koreader_installed();
    const QString custom = nhui_custom_name(a);
    if (!custom.isEmpty())
        return nhui_custom_buttons().contains(custom);
    return nhui_is_tab(a) || a == QLatin1String("sync") || a == QLatin1String("wifi") || a == QLatin1String("sleep");
}

QString nhui_action_icon(const QString &a) {
    if (a == QLatin1String("koreader")) {
        for (const char *f : { "/mnt/onboard/.adds/koreader/resources/koreader.png",
                               "/mnt/onboard/.adds/koreader/resources/koreader.svg" })
            if (QFileInfo::exists(QLatin1String(f)))
                return QLatin1String(f);
        return QString();
    }
    const QString custom = nhui_custom_name(a);
    return custom.isEmpty() ? QString() : nhui_custom_buttons().value(custom).icon;
}

QList<QPair<QString, QString>> nhui_action_extras() {
    QList<QPair<QString, QString>> out;
    if (nhui_koreader_installed())
        out.append({ QStringLiteral("koreader"), QStringLiteral("KOReader") });
    const auto &buttons = nhui_custom_buttons();
    QStringList names = buttons.keys();
    names.sort(Qt::CaseInsensitive);
    for (const QString &n : names)
        out.append({ QStringLiteral("button:") + n, buttons.value(n).label });
    return out;
}

// Starts a shell command apart from Nickel, the way NickelMenu's cmd_spawn
// does: KOReader's script stops Nickel itself and brings it back on exit.
static bool nhui_spawn(const QString &command) {
    qint64 pid = 0;
    const bool ok = QProcess::startDetached(QStringLiteral("/bin/sh"), { QStringLiteral("-c"), command },
                                            QStringLiteral("/"), &pid);
    nh_log("actions: started \"%s\" (pid %lld)", qPrintable(command), (long long)pid);
    return ok;
}

QString nhui_action_label(const QString &a) {
    if (a == QLatin1String("books"))     return nhui_tr("My Books");
    if (a == QLatin1String("discover"))  return nhui_tr("Discover");
    if (a == QLatin1String("notebooks")) return nhui_tr("Notebooks");
    if (a == QLatin1String("activity"))  return nhui_tr("Activity");
    if (a == QLatin1String("more"))      return nhui_tr("More");
    if (a == QLatin1String("sync"))      return nhui_tr("Sync");
    if (a == QLatin1String("wifi"))      return nhui_action_state(a) == 0 ? nhui_tr("Wi-Fi off") : nhui_tr("Wi-Fi");
    if (a == QLatin1String("sleep"))     return nhui_tr("Sleep");
    if (a == QLatin1String("koreader"))  return QStringLiteral("KOReader");
    const QString custom = nhui_custom_name(a);
    if (!custom.isEmpty())
        return nhui_custom_buttons().value(custom).label;
    return a;
}

static void *nhui_wireless() {
    return NHUI_WirelessWorkflowManager_sharedInstance && NHUI_WirelessWorkflowManager_isAirplaneMode
        && NHUI_WirelessWorkflowManager_setAirplaneMode ? NHUI_WirelessWorkflowManager_sharedInstance() : nullptr;
}

int nhui_action_state(const QString &a) {
    if (a == QLatin1String("wifi"))
        if (void *w = nhui_wireless())
            return NHUI_WirelessWorkflowManager_isAirplaneMode(w) ? 0 : 1;
    return -1;
}

// Nickel's tab bar is a MainNavView with a signal per tab (books(), more(),
// ...). Emitting one is exactly what tapping the tab does.
static bool nhui_tab(const QString &tab, QWidget *from) {
    QWidget *win = from ? from->window() : nullptr;
    if (!win)
        return false;
    const QByteArray sig = tab.toLatin1() + "()";
    for (QWidget *w : win->findChildren<QWidget*>()) {
        if (qstrcmp(w->metaObject()->className(), "MainNavView") != 0)
            continue;
        const int i = w->metaObject()->indexOfMethod(sig.constData());
        if (i < 0)
            break;
        return w->metaObject()->method(i).invoke(w, Qt::DirectConnection);
    }
    return false;
}

static void nhui_run_now(const QString &a, QWidget *from) {
    bool ok = false;
    if (nhui_is_tab(a)) {
        ok = nhui_tab(a, from);
    } else if (a == QLatin1String("sync")) {
        if (NHUI_N3SyncManager_sharedInstance && NHUI_N3SyncManager_sync)
            if (void *s = NHUI_N3SyncManager_sharedInstance()) { NHUI_N3SyncManager_sync(s); ok = true; }
    } else if (a == QLatin1String("sleep")) {
        // What the power button does. showSleepView() only draws the screen.
        if (NHUI_N3PowerWorkflowManager_sharedInstance && NHUI_N3PowerWorkflowManager_requestSleep)
            if (void *p = NHUI_N3PowerWorkflowManager_sharedInstance()) { NHUI_N3PowerWorkflowManager_requestSleep(p); ok = true; }
    } else if (a == QLatin1String("koreader")) {
        ok = nhui_koreader_installed() && nhui_spawn(QStringLiteral("exec ") + QLatin1String(NHUI_KOREADER));
    } else if (!nhui_custom_name(a).isEmpty()) {
        const QString run = nhui_custom_buttons().value(nhui_custom_name(a)).run;
        ok = !run.isEmpty() && nhui_spawn(run);
    } else if (a == QLatin1String("wifi")) {
        if (void *w = nhui_wireless()) {
            NHUI_WirelessWorkflowManager_setAirplaneMode(w, !NHUI_WirelessWorkflowManager_isAirplaneMode(w));
            ok = true;
        }
    }
    nh_log("actions: %s %s", qPrintable(a), ok ? "ran" : "is not available on this firmware");
}

void nhui_run_action(const QString &a, QWidget *from) {
    // Let the tap finish first: most actions take Home off screen.
    QPointer<QWidget> guard(from);
    QWidget *win = from ? from->window() : nullptr;
    QPointer<QWidget> wguard(win);
    QTimer::singleShot(0, [a, guard, wguard] { nhui_run_now(a, guard ? guard.data() : wguard.data()); });
}

void nhui_open_collection(const QString &id, QWidget *from) {
    if (id.isEmpty() || !NHUI_ShelfWorkflowManager_sharedInstance || !NHUI_ShelfWorkflowManager_showBooksInShelf) {
        nhui_run_action(QStringLiteral("books"), from);
        return;
    }
    // As Nickel's own tile on Home does.
    QTimer::singleShot(0, from, [id] {
        if (void *m = NHUI_ShelfWorkflowManager_sharedInstance()) {
            nh_log("actions: opening a collection");
            NHUI_ShelfWorkflowManager_showBooksInShelf(m, id, QStringLiteral("home"));
        }
    });
}
