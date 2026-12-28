#ifndef NHUI_USERWIDGETS_H
#define NHUI_USERWIDGETS_H

// Widgets people write themselves: a folder in .adds/nickelgrid/widgets/
// with a widget.json (name, size, options) and a widget.js that draws it
// (see docs/widgets.md). The folder's name, prefixed "user:", is the type.
//
// The list is read again when the folder changes, checked at most every few
// seconds. Entries are never freed, so pointers into them (the editor keeps
// some for as long as a sheet is open) stay valid after a reload.

#include <QByteArray>
#include <QList>
#include <QPair>
#include <QString>
#include <QStringList>

struct NHUIUserWidget {
    QString    type;        // "user:<folder>"
    QString    dir;         // the folder, absolute
    QString    script;      // widget.js, absolute
    QByteArray typeU, label, style; // UTF-8 copies the editor's tables point into
    int        w = 2, h = 2;        // the size it is added at, in cells
    int        tickMinutes = 0;     // redraw this often while Home shows; 0 only on refresh
    QStringList needs;              // extra data: books, highlight, word

    // Which of the shared text options do something for it.
    bool usesText = false;  // font
    bool usesSizes = false; // text_size: it draws text at the named sizes
    bool aligns = false;    // align: "align": true in widget.json

    struct Opt {
        QByteArray label;     // its name on the Options sheet; made from the key when empty
        QByteArray key, kind; // kind: choice, bool, number, text or books
        QByteArray choices;   // "value|Label;...", the number's format, or the text's placeholder
        QByteArray def;
        int min = 0, max = 100, step = 1;
    };
    QList<Opt> opts;
    bool picksBooks = false; // has the books option, stored as the shelf's: source, collection, status
    QList<QPair<QByteArray, QByteArray>> variants; // (value, label), the default first
};

// Every widget found, sorted by name. Rescans when the folder changed.
const QList<const NHUIUserWidget *> &nhui_user_widgets();
// The widget for a "user:" type, or null.
const NHUIUserWidget *nhui_user_widget(const QString &type);
// Bumped on every rescan that found a change.
int nhui_user_generation();

#endif
