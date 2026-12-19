// Home as a grid of widgets.
//
// A layout is a JSON document (home.json, or a built-in preset):
//
//   {
//     "columns": 4, "rows": 6,            grid size (defaults 4 x 6)
//     "gap": 24,                          space between cells, px
//     "widgets": [
//       { "type": "clock", "x": 0, "y": 0, "w": 4, "h": 1 },
//       { "type": "shelf", "x": 0, "y": 1, "w": 4, "h": 4, "source": "recent" },
//       { "type": "nickel:mybooks", "x": 0, "y": 5, "w": 2, "h": 1 }
//     ]
//   }
//
// x, y, w, h are in cells. Widgets that do not fit the grid or overlap an
// earlier one are skipped (and logged). Types are the mod's own widgets (see
// widgets.cc) or Nickel's own Home tiles, prefixed "nickel:".
//
// Nickel builds Home as mainContainer (a QVBoxLayout) holding three rows of
// tiles. The grid goes into mainContainer in their place; Nickel tiles the
// layout uses are moved into it, so Nickel keeps filling and handling them,
// and the rows are kept hidden. Where each tile came from is remembered, so
// the editor can put Nickel's Home back exactly as it was.

#include "layouts.h"
#include "widgets.h"

#include <QBoxLayout>
#include <QDir>
#include <QEvent>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>
#include <QTimer>
#include <QtMath>

#include <NickelHook.h>

// --- presets

static const char nhui_preset_clock[] = R"({
  "columns": 4, "rows": 6,
  "widgets": [
    { "type": "clock", "x": 0, "y": 0, "w": 4, "h": 2 },
    { "type": "nickel:current", "x": 0, "y": 2, "w": 2, "h": 3 },
    { "type": "nickel:mybooks", "x": 2, "y": 2, "w": 2, "h": 3 },
    { "type": "stats", "x": 0, "y": 5, "w": 4, "h": 1 }
  ]
})";

static const char nhui_preset_focus[] = R"({
  "columns": 4, "rows": 6,
  "widgets": [
    { "type": "current", "x": 0, "y": 0, "w": 4, "h": 3 },
    { "type": "shelf", "x": 0, "y": 3, "w": 4, "h": 2, "source": "recent", "exclude_current": true, "title": "Up next" },
    { "type": "stats", "x": 0, "y": 5, "w": 4, "h": 1 }
  ]
})";

static const char nhui_preset_shelf[] = R"({
  "columns": 4, "rows": 6,
  "widgets": [
    { "type": "clock", "x": 0, "y": 0, "w": 4, "h": 1 },
    { "type": "shelf", "x": 0, "y": 1, "w": 4, "h": 4, "source": "recent" },
    { "type": "stats", "x": 0, "y": 5, "w": 4, "h": 1 }
  ]
})";

// Nickel's own Home, as grid cells: the starting point when editing begins
// from the classic style.
static const char nhui_preset_classic[] = R"({
  "columns": 4, "rows": 6,
  "widgets": [
    { "type": "nickel:current", "x": 0, "y": 0, "w": 2, "h": 3 },
    { "type": "nickel:slot1", "x": 2, "y": 0, "w": 2, "h": 3 },
    { "type": "nickel:mybooks", "x": 0, "y": 3, "w": 2, "h": 2 },
    { "type": "nickel:slot2", "x": 2, "y": 3, "w": 2, "h": 2 },
    { "type": "nickel:discover", "x": 0, "y": 5, "w": 2, "h": 1 },
    { "type": "nickel:smartlink", "x": 2, "y": 5, "w": 2, "h": 1 }
  ]
})";

QJsonObject NHUIHome::preset(const QString &name) {
    const char *json = nullptr;
    if      (name == QLatin1String("clock"))   json = nhui_preset_clock;
    else if (name == QLatin1String("focus"))   json = nhui_preset_focus;
    else if (name == QLatin1String("shelf"))   json = nhui_preset_shelf;
    else if (name == QLatin1String("classic")) json = nhui_preset_classic;
    return json ? QJsonDocument::fromJson(QByteArray(json)).object() : QJsonObject();
}

// Reads the layout for style. A custom layout file that does not exist yet is
// created from the shelf preset, as a starting point to edit.
static bool nhui_load_layout(const QString &style, const QString &file, QJsonObject &out) {
    if (style != QLatin1String("custom")) {
        out = NHUIHome::preset(style);
        if (out.isEmpty())
            nh_log("layout: unknown style '%s', keeping Nickel's Home", qPrintable(style));
        return !out.isEmpty();
    }

    QByteArray json;
    QFile f(file);
    if (!f.exists()) {
        json = QByteArray(nhui_preset_shelf);
        QSaveFile sf(file);
        if (sf.open(QIODevice::WriteOnly) && sf.write(json + "\n") == json.size() + 1 && sf.commit()) {
            nh_log("layout: wrote a starting layout to %s", qPrintable(file));
        }
    } else if (f.open(QIODevice::ReadOnly)) {
        json = f.readAll();
    } else {
        nh_log("layout: cannot read %s", qPrintable(file));
        return false;
    }

    QJsonParseError err;
    const QJsonDocument doc = QJsonDocument::fromJson(json, &err);
    if (!doc.isObject()) {
        nh_log("layout: %s is not valid JSON (%s at offset %d), keeping Nickel's Home",
               qPrintable(file), qPrintable(err.errorString()), err.offset);
        return false;
    }
    out = doc.object();
    return true;
}

// --- grid

NHUIGrid::NHUIGrid(QWidget *parent, int columns, int rows, int gap)
    : QWidget(parent), columns(columns), rows(rows), gap(gap) {
    setObjectName(QStringLiteral("nhuiGrid"));
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
}

void NHUIGrid::add(QWidget *w, const QRect &cells) {
    items.append({ w, cells });
    w->setGeometry(geometryOf(cells));
}

void NHUIGrid::setCells(QWidget *w, const QRect &cells) {
    for (Item &i : items) {
        if (i.w == w) {
            i.cells = cells;
            w->setGeometry(geometryOf(cells));
        }
    }
}

QRect NHUIGrid::geometryOf(const QRect &cells) const {
    const qreal cw = qreal(width() - gap * (columns - 1)) / columns;
    const qreal ch = qreal(height() - gap * (rows - 1)) / rows;
    const int x = qRound(cells.x() * (cw + gap)), y = qRound(cells.y() * (ch + gap));
    const int w = qRound(cells.width() * cw + (cells.width() - 1) * gap);
    const int h = qRound(cells.height() * ch + (cells.height() - 1) * gap);
    return QRect(x, y, w, h);
}

QPoint NHUIGrid::cellAt(const QPoint &p) const {
    const qreal cw = qreal(width() - gap * (columns - 1)) / columns;
    const qreal ch = qreal(height() - gap * (rows - 1)) / rows;
    // A point in a gap belongs to the nearer cell.
    const int x = int(qFloor((p.x() + gap / 2.0) / (cw + gap)));
    const int y = int(qFloor((p.y() + gap / 2.0) / (ch + gap)));
    return QPoint(qBound(0, x, columns - 1), qBound(0, y, rows - 1));
}

void NHUIGrid::resizeEvent(QResizeEvent *ev) {
    QWidget::resizeEvent(ev);
    for (const Item &i : items)
        if (i.w) i.w->setGeometry(geometryOf(i.cells));
}

// --- home

static QWidget *nhui_child(QWidget *parent, const char *name) {
    return parent ? parent->findChild<QWidget*>(QString::fromLatin1(name)) : nullptr;
}

// Nickel's own tiles, by the names a layout uses for them.
static const struct { const char *type, *name; } nhui_stock[] = {
    { "nickel:current",   "row1col1" },           // current read(s)
    { "nickel:slot1",     "row1col2" },           // Nickel's dynamic tile beside it
    { "nickel:mybooks",   "row2col1" },           // My Books
    { "nickel:slot2",     "row2col2" },           // second dynamic tile
    { "nickel:discover",  "browseKoboContainer" },
    { "nickel:smartlink", "smartLinkContainer" },
};

QStringList NHUIHome::stockTypes() {
    QStringList l;
    for (const auto &s : nhui_stock)
        l << QLatin1String(s.type);
    return l;
}

QWidget *NHUIHome::stockTile(const QString &type) const {
    for (const auto &s : nhui_stock)
        if (type == QLatin1String(s.type))
            return nhui_child(main, s.name);
    return nullptr;
}

// Nickel decides whether its tiles are shown; that choice is kept in a
// property while the grid moves them around, since reparenting hides them.
bool NHUIHome::stockShown(QWidget *tile) const {
    const QVariant v = tile->property("nhuiShown");
    return v.isValid() ? v.toBool() : !tile->isHidden();
}

NHUIHome::NHUIHome(QWidget *view, QWidget *main, QVBoxLayout *mainLayout, const QString &file)
    : QObject(view), homeView(view), main(main), mainLayout(mainLayout), file(file) {
    nickelMargins = mainLayout->contentsMargins();
    for (const char *name : {"row1", "row2", "row3"}) {
        QWidget *row = nhui_child(main, name);
        rows.append(row);
        row->installEventFilter(this);
    }
    view->installEventFilter(this);
    main->installEventFilter(this);
}

NHUIHome *NHUIHome::attach(QWidget *view, const QString &style, const QString &file) {
    QWidget *main = view->findChild<QWidget*>(QStringLiteral("mainContainer"));
    QVBoxLayout *mainLayout = main ? qobject_cast<QVBoxLayout*>(main->layout()) : nullptr;
    if (!mainLayout || !nhui_child(main, "row1") || !nhui_child(main, "row2") || !nhui_child(main, "row3")) {
        // A firmware with a different Home: leave it exactly as Nickel built it.
        nh_log("layout: Home is not built the way the grid expects, keeping Nickel's (no editor)");
        return nullptr;
    }

    NHUIHome *home = new NHUIHome(view, main, mainLayout, file);
    QJsonObject doc;
    if (style != QLatin1String("classic") && nhui_load_layout(style, file, doc))
        home->build(doc);
    nhui_editor_attach(home);
    return home;
}

// Moves a Nickel tile out of the grid into a hidden holder, so the grid can be
// rebuilt or removed without Nickel losing it.
void NHUIHome::park(QWidget *tile) {
    if (!parking) {
        parking = new QWidget(main);
        parking->setObjectName(QStringLiteral("nhuiParking"));
        parking->hide();
    }
    tile->setProperty("nhuiShown", !tile->isHidden());
    tile->setParent(parking);
}

void NHUIHome::build(const QJsonObject &d) {
    // Take Nickel's tiles out of the old grid before it goes.
    if (gridWidget) {
        for (const QPointer<QWidget> &w : placedWidgets)
            if (w && !dynamic_cast<NHUIWidget*>(w.data()) && w->parentWidget() == gridWidget)
                park(w);
        delete gridWidget;
        gridWidget = nullptr;
    }
    placedWidgets.clear();
    own.clear();
    layout = d;

    const int columns = qBound(1, d.value(QStringLiteral("columns")).toInt(4), 12);
    const int nrows   = qBound(1, d.value(QStringLiteral("rows")).toInt(6), 16);
    const int gap     = qBound(0, d.value(QStringLiteral("gap")).toInt(24), 80);

    gridWidget = new NHUIGrid(main, columns, nrows, gap);
    // Nickel's stylesheet sets the side and top margins (and re-applies
    // them when it polishes Home); only the bottom one is ours.
    syncMargins();
    mainLayout->insertWidget(0, gridWidget, 1);
    for (const QPointer<QWidget> &row : rows)
        if (row) row->hide();
    gridWidget->show();
    // Give the grid its size now, so widgets are placed right away.
    mainLayout->activate();

    QVector<bool> used(columns * nrows, false);
    const QJsonArray widgets = d.value(QStringLiteral("widgets")).toArray();
    for (int i = 0; i < widgets.size(); i++) {
        placedWidgets.append(nullptr);
        const QJsonObject o = widgets[i].toObject();
        const QString type = o.value(QStringLiteral("type")).toString();
        const QRect cells(o.value(QStringLiteral("x")).toInt(-1), o.value(QStringLiteral("y")).toInt(-1),
                          o.value(QStringLiteral("w")).toInt(1), o.value(QStringLiteral("h")).toInt(1));
        if (cells.x() < 0 || cells.y() < 0 || cells.width() < 1 || cells.height() < 1
            || cells.right() >= columns || cells.bottom() >= nrows) {
            nh_log("layout: widget %d (%s) does not fit the %dx%d grid, skipped", i, qPrintable(type), columns, nrows);
            continue;
        }
        bool overlaps = false;
        for (int y = cells.top(); y <= cells.bottom(); y++)
            for (int x = cells.left(); x <= cells.right(); x++)
                overlaps |= used[y * columns + x];
        if (overlaps) {
            nh_log("layout: widget %d (%s) overlaps an earlier one, skipped", i, qPrintable(type));
            continue;
        }

        QWidget *w = nullptr;
        if (type.startsWith(QLatin1String("nickel:"))) {
            w = stockTile(type);
            if (w && w->parentWidget() == gridWidget) {
                nh_log("layout: widget %d (%s) is already placed, skipped", i, qPrintable(type));
                continue;
            }
            if (w) {
                bool known = false;
                for (const Origin &org : origins)
                    known |= org.tile == w;
                if (!known) {
                    QWidget *parent = w->parentWidget();
                    QLayout *pl = parent ? parent->layout() : nullptr;
                    origins.append({ w, parent, pl ? pl->indexOf(w) : -1 });
                }
                const bool shown = stockShown(w);
                w->setParent(gridWidget);
                w->setProperty("nhuiShown", QVariant());
                w->setVisible(shown);
            }
        } else if (NHUIWidget *mine = nhui_create_widget(type, o, gridWidget)) {
            mine->setProperty("nhuiType", type); // for the timing log
            own.append(mine);
            mine->show();
            w = mine;
        }
        if (!w) {
            nh_log("layout: widget %d has an unknown type '%s', skipped", i, qPrintable(type));
            continue;
        }

        gridWidget->add(w, cells);
        placedWidgets[i] = w;
        for (int y = cells.top(); y <= cells.bottom(); y++)
            for (int x = cells.left(); x <= cells.right(); x++)
                used[y * columns + x] = true;
    }

    int placed = 0;
    for (const QPointer<QWidget> &w : placedWidgets)
        placed += w ? 1 : 0;
    nh_log("layout: placed %d of %d widgets on a %dx%d grid", placed, (int)widgets.size(), columns, nrows);
    refresh(true);
}

void NHUIHome::unbuild() {
    if (!gridWidget)
        return;
    for (const QPointer<QWidget> &w : placedWidgets)
        if (w && !dynamic_cast<NHUIWidget*>(w.data()) && w->parentWidget() == gridWidget)
            park(w);
    delete gridWidget;
    gridWidget = nullptr;
    placedWidgets.clear();
    own.clear();
    layout = QJsonObject();

    // Back where Nickel put them, in the same order.
    for (const Origin &org : origins) {
        if (!org.tile || !org.parent)
            continue;
        const bool shown = stockShown(org.tile);
        org.tile->setParent(org.parent);
        org.tile->setProperty("nhuiShown", QVariant());
        if (QBoxLayout *bl = qobject_cast<QBoxLayout*>(org.parent->layout()))
            bl->insertWidget(qMin(org.index < 0 ? bl->count() : org.index, bl->count()), org.tile);
        org.tile->setVisible(shown);
    }
    origins.clear();
    QMargins m = mainLayout->contentsMargins();
    m.setBottom(nickelMargins.bottom());
    mainLayout->setContentsMargins(m);
    for (const QPointer<QWidget> &row : rows)
        if (row) row->show();
    nh_log("layout: back to Nickel's Home");
}

void NHUIHome::setCells(int index, const QRect &cells) {
    QJsonArray widgets = layout.value(QStringLiteral("widgets")).toArray();
    if (index < 0 || index >= widgets.size())
        return;
    QJsonObject o = widgets[index].toObject();
    o[QStringLiteral("x")] = cells.x();
    o[QStringLiteral("y")] = cells.y();
    o[QStringLiteral("w")] = cells.width();
    o[QStringLiteral("h")] = cells.height();
    widgets[index] = o;
    layout[QStringLiteral("widgets")] = widgets;
    if (gridWidget && index < placedWidgets.size() && placedWidgets[index])
        gridWidget->setCells(placedWidgets[index], cells);
}

void NHUIHome::refresh(bool force) {
    if (own.isEmpty() || (!force && sinceRefresh.isValid() && sinceRefresh.elapsed() < 3000))
        return;
    sinceRefresh.start();
    // Logged so slow libraries show up on a real device: the whole refresh,
    // and the slowest widget when it takes a noticeable share.
    QElapsedTimer total, each;
    total.start();
    NHUIData data;
    if (!data.isOpen())
        return;
    data.recordHistory(); // before the widgets read it
    const qint64 setupMs = total.elapsed();
    qint64 slowestMs = -1;
    QString slowest;
    for (const QPointer<NHUIWidget> &w : own) {
        if (!w) continue;
        each.start();
        w->refresh(data);
        if (each.elapsed() > slowestMs) {
            slowestMs = each.elapsed();
            slowest = w->property("nhuiType").toString();
        }
    }
    nh_log("timing: refreshed %d widgets in %lld ms (database and history %lld, slowest %s %lld)",
           (int)own.size(), (long long)total.elapsed(), (long long)setupMs,
           qPrintable(slowest.isEmpty() ? QStringLiteral("-") : slowest), (long long)qMax<qint64>(0, slowestMs));
}

// Home's area runs under the status bar, and Nickel's top margin is the
// status bar plus a gap. The bottom gets that same gap, so the grid sits
// evenly between the status bar and the tab bar.
void NHUIHome::syncMargins() {
    if (!gridWidget || !mainLayout)
        return;
    QMargins m = mainLayout->contentsMargins();
    int bottom = 28; // until Nickel's stylesheet has set the top
    const QWidget *bar = homeView->window()->findChild<QWidget*>(QStringLiteral("StatusBarView"));
    if (bar && m.top() > bar->height())
        bottom = m.top() - bar->height();
    if (m.bottom() != bottom) {
        m.setBottom(bottom);
        mainLayout->setContentsMargins(m);
    }
}

bool NHUIHome::eventFilter(QObject *obj, QEvent *ev) {
    if (obj == main && (ev->type() == QEvent::LayoutRequest || ev->type() == QEvent::Resize
                        || ev->type() == QEvent::Show || ev->type() == QEvent::StyleChange)) {
        syncMargins();
    } else if (obj == homeView && ev->type() == QEvent::Show) {
        refresh(false);
    } else if (ev->type() == QEvent::ShowToParent && gridWidget) {
        // Nickel shows the rows again when it reconfigures Home.
        for (const QPointer<QWidget> &row : rows) {
            if (row == obj) {
                QPointer<QWidget> target = row;
                QTimer::singleShot(0, this, [this, target] { if (target && gridWidget) target->hide(); });
            }
        }
    }
    return false;
}

// One widget per line, so the file stays readable.
bool NHUIHome::save() {
    QByteArray out = "{\n";
    for (auto it = layout.constBegin(); it != layout.constEnd(); ++it) {
        if (it.key() == QLatin1String("widgets"))
            continue;
        const QByteArray pair = QJsonDocument(QJsonObject{{ it.key(), it.value() }}).toJson(QJsonDocument::Compact);
        out += "  " + pair.mid(1, pair.size() - 2) + ",\n";
    }
    out += "  \"widgets\": [\n";
    const QJsonArray widgets = layout.value(QStringLiteral("widgets")).toArray();
    for (int i = 0; i < widgets.size(); i++)
        out += "    " + QJsonDocument(widgets[i].toObject()).toJson(QJsonDocument::Compact)
             + (i + 1 < widgets.size() ? ",\n" : "\n");
    out += "  ]\n}\n";

    QDir().mkpath(QFileInfo(file).absolutePath());
    QSaveFile f(file);
    if (!f.open(QIODevice::WriteOnly) || f.write(out) != out.size() || !f.commit()) {
        nh_log("editor: cannot write %s", qPrintable(file));
        return false;
    }
    nhui_config_set(QStringLiteral("layout"), QStringLiteral("style"), QStringLiteral("custom"));
    if (file != QLatin1String(NHUI_HOME_DIR "/home.json"))
        nhui_config_set(QStringLiteral("layout"), QStringLiteral("file"), file);
    nh_log("editor: saved %d widgets to %s", (int)widgets.size(), qPrintable(file));
    return true;
}

// --- config file

static QString nhui_config_path() { return QStringLiteral(NHUI_HOME_DIR "/config"); }

QByteArray nhui_config_read() {
    QFile f(nhui_config_path());
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

bool nhui_config_write(const QByteArray &text) {
    QDir().mkpath(QStringLiteral(NHUI_HOME_DIR));
    QSaveFile f(nhui_config_path());
    return f.open(QIODevice::WriteOnly) && f.write(text) == text.size() && f.commit();
}

QString nhui_config_get(const QString &section, const QString &key) {
    QString current;
    for (QByteArray line : nhui_config_read().split('\n')) {
        const QByteArray t = line.trimmed();
        if (t.startsWith('[') && t.endsWith(']')) {
            current = QString::fromUtf8(t.mid(1, t.size() - 2)).trimmed().toLower();
            continue;
        }
        if (current.compare(section, Qt::CaseInsensitive) != 0 || t.startsWith(';') || t.startsWith('#'))
            continue;
        const int eq = t.indexOf('=');
        if (eq <= 0 || QString::fromUtf8(t.left(eq)).trimmed().compare(key, Qt::CaseInsensitive) != 0)
            continue;
        QString v = QString::fromUtf8(t.mid(eq + 1));
        const int semi = v.indexOf(QLatin1Char(';'));
        if (semi >= 0) v = v.left(semi);
        v = v.trimmed();
        if (v.size() >= 2 && v.startsWith(QLatin1Char('"')) && v.endsWith(QLatin1Char('"')))
            v = v.mid(1, v.size() - 2);
        return v.isNull() ? QStringLiteral("") : v;
    }
    return QString();
}

bool nhui_config_set(const QString &section, const QString &key, const QString &value) {
    QList<QByteArray> lines = nhui_config_read().split('\n');
    for (QByteArray &l : lines)
        if (l.endsWith('\r')) l.chop(1);
    while (!lines.isEmpty() && lines.last().trimmed().isEmpty())
        lines.removeLast();
    const QByteArray entry = key.toUtf8() + '=' + value.toUtf8();

    int sectionAt = -1, lastInSection = -1;
    QString current;
    for (int i = 0; i < lines.size(); i++) {
        const QByteArray t = lines[i].trimmed();
        if (t.startsWith('[') && t.endsWith(']')) {
            current = QString::fromUtf8(t.mid(1, t.size() - 2)).trimmed().toLower();
            if (current == section) sectionAt = lastInSection = i;
            continue;
        }
        if (current != section)
            continue;
        if (!t.isEmpty()) lastInSection = i;
        const int eq = t.indexOf('=');
        if (eq > 0 && !t.startsWith(';') && !t.startsWith('#')
            && QString::fromUtf8(t.left(eq)).trimmed().compare(key, Qt::CaseInsensitive) == 0) {
            lines[i] = entry;
            return nhui_config_write(lines.join('\n') + '\n');
        }
    }
    if (sectionAt < 0) {
        if (!lines.isEmpty()) lines.append(QByteArray());
        lines.append('[' + section.toUtf8() + ']');
        lines.append(entry);
    } else {
        lines.insert(lastInSection + 1, entry);
    }
    return nhui_config_write(lines.join('\n') + '\n');
}
