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
// More pages go in "pages": [ { "columns": 4, "rows": 6, "widgets": [...] } ],
// after this first one.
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

#include "books.h"
#include "input.h"
#include "userwidgets.h"
#include "lang.h"
#include "layouts.h"
#include "swipe.h"
#include "widgets.h"

#include <QBoxLayout>
#include <QDir>
#include <QEvent>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>
#include <QSocketNotifier>
#include <QTimer>
#include <QtMath>

#include <sys/inotify.h>
#include <unistd.h>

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
    QJsonObject doc = json ? QJsonDocument::fromJson(QByteArray(json)).object() : QJsonObject();
    QJsonArray ws = doc.value(QStringLiteral("widgets")).toArray();
    for (int i = 0; i < ws.size(); i++) {
        QJsonObject w = ws[i].toObject();
        if (!w.contains(QStringLiteral("title"))) continue;
        w[QStringLiteral("title")] = nhui_tr(w.value(QStringLiteral("title")).toString().toUtf8().constData());
        ws[i] = w;
    }
    if (!ws.isEmpty()) doc[QStringLiteral("widgets")] = ws;
    return doc;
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
    } else if ((json = NHUIInput::read(f, NHUIInput::layout)).isNull()) {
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
    const QJsonObject root = doc.object();
    const QJsonValue more = root.value(QStringLiteral("pages"));
    if (more.toArray().size() >= NHUIInput::pages) {
        nh_log("layout: %s has more than %d pages", qPrintable(file), NHUIInput::pages);
        return false;
    }
    out = root;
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
    // From where the last cell ends, so rounding never pushes it past the edge.
    const int w = qRound((cells.x() + cells.width()) * (cw + gap) - gap) - x;
    const int h = qRound((cells.y() + cells.height()) * (ch + gap) - gap) - y;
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

static NHUIHome *nhui_home = nullptr; // the latest
static int nhui_last_page = -1;       // Home opens where it was left, until a restart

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

// Nickel decides whether its tiles are shown, at any time. Moving one hides
// it, so that is put back after each move, also where it can't be seen.
bool NHUIHome::stockShown(QWidget *tile) const { return !tile->isHidden(); }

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
    dots = new NHUIDots(main);
    swipe = new NHUISwipe(this);
    nhui_home = this;
}

NHUIHome::~NHUIHome() { if (nhui_home == this) nhui_home = nullptr; }

NHUIHome *NHUIHome::of(const QWidget *view) { return nhui_home && nhui_home->homeView == view ? nhui_home : nullptr; }

void NHUIHome::setPageValue(const QString &key, const QJsonValue &v) {
    if (at >= pages.size()) return;
    if (v.isUndefined()) pages[at].doc.remove(key);
    else pages[at].doc[key] = v;
    nhui_sync_wallpaper(homeView);
}

NHUIHome *NHUIHome::attach(QWidget *view, const QString &style, const QString &file) {
    QWidget *main = view->findChild<QWidget*>(QStringLiteral("mainContainer"));
    QVBoxLayout *mainLayout = main ? qobject_cast<QVBoxLayout*>(main->layout()) : nullptr;
    if (!mainLayout || !nhui_child(main, "row1") || !nhui_child(main, "row2") || !nhui_child(main, "row3")) {
        // A firmware with a different Home: leave it exactly as Nickel built it.
        nh_log("layout: Home is not built the way the grid expects, keeping Nickel's (no editor)");
        return nullptr;
    }

    nhui_lang_sync();
    NHUIHome *home = new NHUIHome(view, main, mainLayout, file);
    QJsonObject doc;
    if (style != QLatin1String("classic") && nhui_load_layout(style, file, doc)) {
        home->load(doc, nhui_last_page);
        // Early Home construction can precede widget directory availability.
        // Retry once after the discovery cache expires, only for this grid.
        QStringList missing;
        const QJsonArray entries = home->doc().value(QStringLiteral("widgets")).toArray();
        for (int i = 0; i < entries.size(); ++i) {
            if (home->placed().value(i)) continue;
            const QString type = entries[i].toObject().value(QStringLiteral("type")).toString();
            if (type.startsWith(QLatin1String("user:")) && !nhui_user_widget(type)) missing << type;
        }
        if (!missing.isEmpty()) {
            const QPointer<NHUIGrid> initial = home->grid();
            QTimer::singleShot(3500, home, [home, initial, missing] {
                if (!initial || home->grid() != initial || home->isEditing()) return;
                for (const auto &type : missing) {
                    if (!nhui_user_widget(type)) continue;
                    nh_log("widgets: retrying Home after widget discovery");
                    home->build(QJsonObject(home->doc()));
                    return;
                }
            });
        }
    }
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
    const bool shown = stockShown(tile);
    tile->setParent(parking);
    tile->setVisible(shown);
}

void NHUIHome::drop(Page &pg) {
    if (!pg.grid) return;
    for (const QPointer<QWidget> &w : pg.placed)
        if (w && !dynamic_cast<NHUIWidget*>(w.data()) && w->parentWidget() == pg.grid)
            park(w);
    delete pg.grid;
    pg.grid = nullptr;
    pg.placed.clear();
    pg.own.clear();
    pg.sinceRefresh.invalidate();
}

static const QString nhui_pages_key = QStringLiteral("pages"), nhui_default_key = QStringLiteral("default");

QJsonObject NHUIHome::whole() const {
    if (pages.isEmpty()) return QJsonObject();
    QJsonObject d = pages[0].doc;
    QJsonArray more;
    for (int i = 1; i < pages.size(); i++) more.append(pages[i].doc);
    if (!more.isEmpty()) d[nhui_pages_key] = more;
    if (first > 0) d[nhui_default_key] = first + 1;
    return d;
}

void NHUIHome::load(const QJsonObject &d, int page) {
    for (Page &pg : pages) drop(pg);
    pages.clear();
    Page one;
    one.doc = d;
    one.doc.remove(nhui_pages_key);
    one.doc.remove(nhui_default_key);
    pages.append(one);
    for (const QJsonValue &v : d.value(nhui_pages_key).toArray()) {
        Page pg;
        pg.doc = v.toObject();
        pages.append(pg);
    }
    first = qBound(1, d.value(nhui_default_key).toInt(1), int(pages.size())) - 1;
    show(page < 0 ? first : qMin(page, int(pages.size()) - 1));
}

void NHUIHome::setDefaultPage(int i) {
    if (i < 0 || i >= pages.size()) return;
    first = i;
    dots->set(this);
}

void NHUIHome::showPage(int i) {
    if (i < 0 || i >= pages.size() || i == at) return;
    QElapsedTimer t;
    t.start();
    const bool built = pages[i].grid;
    show(i);
    nh_log("pages: showed page %d of %d in %lld ms (%s)", i + 1, (int)pages.size(), (long long)t.elapsed(),
           built ? "kept" : "built");
}

// The new page is ready before the screen changes, so it changes once.
void NHUIHome::show(int i) {
    main->setUpdatesEnabled(false);
    if (at < pages.size() && at != i && pages[at].grid) pages[at].grid->hide();
    at = nhui_last_page = i;
    if (pages[i].grid) {
        pages[i].grid->show();
        mainLayout->activate();
        refresh(false);
    } else {
        build(QJsonObject(pages[i].doc));
    }
    for (int k = 0; k < pages.size(); k++)
        if (qAbs(k - i) > 1) drop(pages[k]);
    dots->set(this);
    nhui_sync_wallpaper(homeView);
    main->setUpdatesEnabled(true);
}

void NHUIHome::addPage() {
    if (pages.size() >= NHUIInput::pages) return;
    Page pg;
    for (const char *k : { "columns", "rows", "gap" }) {
        const QString key = QLatin1String(k);
        if (doc().contains(key)) pg.doc[key] = doc().value(key);
    }
    pg.doc[QStringLiteral("widgets")] = QJsonArray();
    pages.append(pg);
    dots->set(this);
}

void NHUIHome::removePage() {
    if (pages.size() < 2) return;
    drop(pages[at]);
    pages.removeAt(at);
    if (at <= first) first = at == first ? 0 : first - 1;
    show(qMin(at, int(pages.size()) - 1));
}

void NHUIHome::movePage(int by) {
    const int to = at + by;
    if (to < 0 || to >= pages.size()) return;
    pages.move(at, to);
    if (first == at) first = to;
    else if (first == to) first = at;
    show(at = to);
}

void NHUIHome::setPageDoc(int i, const QJsonObject &d) {
    if (i < 0 || i >= pages.size() || i == at) return;
    drop(pages[i]);
    pages[i].doc = d;
}

bool NHUIHome::dropEmptyPages() {
    bool any = false;
    for (int i = pages.size() - 1; i >= 0 && pages.size() > 1; i--) {
        if (!pages[i].doc.value(QStringLiteral("widgets")).toArray().isEmpty()) continue;
        drop(pages[i]);
        pages.removeAt(i);
        if (i < at) at--;
        if (i <= first) first = i == first ? 0 : first - 1;
        any = true;
    }
    if (any) show(qMin(at, int(pages.size()) - 1));
    return any;
}

bool NHUIHome::usesTile(const QString &type) const {
    for (const Page &pg : pages)
        for (const QJsonValue &v : pg.doc.value(QStringLiteral("widgets")).toArray())
            if (v.toObject().value(QStringLiteral("type")).toString() == type) return true;
    return false;
}

void NHUIHome::setEditing(bool on) {
    editing = on;
    dots->set(this);
}

QJsonArray nhui_widgets_elsewhere() {
    QJsonArray out;
    if (nhui_home)
        for (int i = 0; i < nhui_home->pageCount(); i++)
            if (i != nhui_home->page())
                for (const QJsonValue &v : nhui_home->pageDoc(i).value(QStringLiteral("widgets")).toArray()) out.append(v);
    return out;
}

void NHUIHome::build(const QJsonObject &d) {
    if (pages.isEmpty()) { load(d, 0); return; }
    // Take Nickel's tiles out of the old grid before it goes.
    Page &pg = pages[at];
    drop(pg);
    pg.doc = d;
    QList<QPointer<QWidget>> &placedWidgets = pg.placed;

    const int columns = qBound(1, d.value(QStringLiteral("columns")).toInt(4), 12);
    const int nrows   = qBound(1, d.value(QStringLiteral("rows")).toInt(6), 16);
    const int gap     = qBound(0, d.value(QStringLiteral("gap")).toInt(24), 80);

    NHUIGrid *gridWidget = pg.grid = new NHUIGrid(main, columns, nrows, gap);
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
            || cells.x() >= columns || cells.y() >= nrows || cells.width() > columns || cells.height() > nrows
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
            if (w && qobject_cast<QWidget*>(w->parentWidget()) && w->parentWidget()->objectName() == QLatin1String("nhuiGrid")) {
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
                w->setVisible(shown);
            }
        } else if (NHUIWidget *mine = nhui_create_widget(type, o, gridWidget)) {
            mine->setProperty("nhuiType", type); // for the timing log
            pg.own.append(mine);
            mine->show();
            w = mine;
        }
        if (!w) {
            nh_log("layout: widget %d has an unknown type '%s', skipped", i, qPrintable(type));
            continue;
        }

        gridWidget->add(w, cells);
        if (type.startsWith(QLatin1String("nickel:"))) {
            // Nickel sized what's inside while the tile was moving, and only
            // does it again when the tile's own size changes.
            const QRect r = w->geometry();
            w->resize(r.width() - 2, r.height() - 2);
            w->setGeometry(r);
        }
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
    if (!applied())
        return;
    for (Page &pg : pages) drop(pg);
    pages.clear();
    at = 0;
    dots->set(this);

    // Back where Nickel put them, in the same order.
    for (const Origin &org : origins) {
        if (!org.tile || !org.parent)
            continue;
        const bool shown = stockShown(org.tile);
        org.tile->setParent(org.parent);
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
    if (pages.isEmpty()) return;
    Page &pg = pages[at];
    QJsonArray widgets = pg.doc.value(QStringLiteral("widgets")).toArray();
    if (index < 0 || index >= widgets.size())
        return;
    QJsonObject o = widgets[index].toObject();
    o[QStringLiteral("x")] = cells.x();
    o[QStringLiteral("y")] = cells.y();
    o[QStringLiteral("w")] = cells.width();
    o[QStringLiteral("h")] = cells.height();
    widgets[index] = o;
    pg.doc[QStringLiteral("widgets")] = widgets;
    if (pg.grid && index < pg.placed.size() && pg.placed[index])
        pg.grid->setCells(pg.placed[index], cells);
}

// Records reading while a book stays open. Nickel saves a book's time when the
// Kobo goes to sleep or the book closes, so someone who reads for days without
// going Home would get it all on the last one. The kernel says when Nickel
// writes to its database, so nothing runs in between (QFileSystemWatcher
// would fall back to checking every second). It holds no file open, so it
// doesn't get in the way of connecting to a computer.
//
// It also draws the widgets again when a book is changed from its menu, such as
// taken off Home: Home stays up then, so nothing else would.
class NHUIReadingWatch : public QObject {
public:
    static void start(NHUIHome *grid, QWidget *homeView) {
        static NHUIReadingWatch *w = new NHUIReadingWatch;
        w->home = homeView;
        w->grid = grid;
        if (w->fd >= 0 && w->watch < 0)
            w->watch = inotify_add_watch(w->fd, "/mnt/onboard/.kobo", IN_MODIFY | IN_DELETE | IN_ONLYDIR);
    }
private:
    NHUIReadingWatch() : QObject(qApp), fd(inotify_init1(IN_NONBLOCK | IN_CLOEXEC)) {
        if (fd < 0) {
            nh_log("history: can't watch the database, reading is recorded when Home appears");
            return;
        }
        soon.setSingleShot(true);
        soon.setInterval(5000); // Nickel writes several times in a row
        connect(&soon, &QTimer::timeout, this, [this] {
            if (home && home->isVisible()) return; // recorded when Home appears
            NHUIData data;
            data.recordHistory();
        });
        redraw.setSingleShot(true);
        redraw.setInterval(600);
        connect(&redraw, &QTimer::timeout, this, [this] {
            if (grid && home && home->isVisible()) grid->booksChanged();
        });
        auto *n = new QSocketNotifier(fd, QSocketNotifier::Read, this);
        connect(n, &QSocketNotifier::activated, this, [this] { changed(); });
    }
    void changed() {
        alignas(inotify_event) char buf[4096];
        ssize_t len;
        while ((len = read(fd, buf, sizeof buf)) > 0) {
            for (char *p = buf; p < buf + len; ) {
                const auto *e = reinterpret_cast<const inotify_event *>(p);
                p += sizeof(inotify_event) + e->len;
                const QByteArray name = e->len ? QByteArray(e->name) : QByteArray();
                if (e->mask & IN_IGNORED) { // unmounted for a computer; Home starts it again
                    watch = -1;
                    soon.stop();
                    redraw.stop();
                } else if ((e->mask & IN_DELETE) && name == "KoboReader.sqlite-wal") {
                    soon.stop(); // Nickel closed the database: stay away from it
                    redraw.stop();
                } else if ((e->mask & IN_MODIFY) && (name == "KoboReader.sqlite-wal" || name == "KoboReader.sqlite")) {
                    if (!(home && home->isVisible())) {
                        if (!soon.isActive()) soon.start();
                    } else if (nhui_book_menu_used()) {
                        redraw.start(); // once it stops writing
                    }
                }
            }
        }
    }
    int fd, watch = -1;
    QTimer soon, redraw;
    QPointer<QWidget> home;
    QPointer<NHUIHome> grid;
};

void NHUIHome::refresh(bool force) {
    if (pages.isEmpty()) return;
    const QList<QPointer<NHUIWidget>> &own = pages[at].own;
    QElapsedTimer &sinceRefresh = pages[at].sinceRefresh;
    // With more pages, a page without our widgets still records the reading time.
    if (!refreshes() || (!force && sinceRefresh.isValid() && sinceRefresh.elapsed() < 3000))
        return;
    sinceRefresh.start();
    if (!editing && nhui_lang_sync()) { // the Kobo's language changed: new words everywhere
        QTimer::singleShot(0, this, [this] { load(whole(), at); });
        return;
    }
    // Logged so slow libraries show up on a real device: the whole refresh,
    // and the slowest widget when it takes a noticeable share.
    QElapsedTimer total, each;
    total.start();
    NHUIData data;
    if (!data.isOpen())
        return;
    data.recordHistory(true); // before the widgets read it
    nhui_follow_book(homeView, data);
    NHUIReadingWatch::start(this, homeView);
    // Kobalt closes its history a moment after Home shows. Only until its days
    // have been read once: from then on ours has the new ones too.
    if (data.kobaltWaiting() && kobaltTries++ < 3)
        QTimer::singleShot(5000, this, [this] { if (homeView && homeView->isVisible()) refresh(true); });
    const qint64 setupMs = total.elapsed();
    qint64 slowestMs = -1;
    QString slowest;
    for (const QPointer<NHUIWidget> &w : own) {
        if (!w) continue;
        each.start();
        w->load(data);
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
    if (!applied() || !mainLayout)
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
    dots->place(bottom);
}

bool NHUIHome::eventFilter(QObject *obj, QEvent *ev) {
    if (obj == main && (ev->type() == QEvent::LayoutRequest || ev->type() == QEvent::Resize
                        || ev->type() == QEvent::Show || ev->type() == QEvent::StyleChange)) {
        syncMargins();
    } else if (obj == homeView && ev->type() == QEvent::Show) {
        refresh(false);
        swipe->watchHomeTab();
    } else if (ev->type() == QEvent::ShowToParent && applied()) {
        // Nickel shows the rows again when it reconfigures Home.
        for (const QPointer<QWidget> &row : rows) {
            if (row == obj) {
                QPointer<QWidget> target = row;
                QTimer::singleShot(0, this, [this, target] { if (target && applied()) target->hide(); });
            }
        }
    }
    return false;
}

// One widget per line, so the file stays readable.
static QByteArray nhui_page_text(const QJsonObject &d, const QByteArray &in, const QByteArray &more = QByteArray()) {
    QByteArray out = "{\n";
    for (auto it = d.constBegin(); it != d.constEnd(); ++it) {
        if (it.key() == QLatin1String("widgets"))
            continue;
        const QByteArray pair = QJsonDocument(QJsonObject{{ it.key(), it.value() }}).toJson(QJsonDocument::Compact);
        out += in + "  " + pair.mid(1, pair.size() - 2) + ",\n";
    }
    out += in + "  \"widgets\": [\n";
    const QJsonArray widgets = d.value(QStringLiteral("widgets")).toArray();
    for (int i = 0; i < widgets.size(); i++)
        out += in + "    " + QJsonDocument(widgets[i].toObject()).toJson(QJsonDocument::Compact)
             + (i + 1 < widgets.size() ? ",\n" : "\n");
    return out + in + "  ]" + more + "\n" + in + "}";
}

void NHUIHome::reset() {
    if (QFile::exists(file)) {
        const QString old = QFileInfo(file).absolutePath() + QStringLiteral("/home-old.json");
        QFile::remove(old);
        if (!QFile::copy(file, old)) nh_log("editor: could not keep the layout in %s", qPrintable(old));
    }
    nhui_config_set(QStringLiteral("layout"), QStringLiteral("style"), QStringLiteral("classic"));
    // Nickel's black text needs its white page.
    nhui_config_set(QStringLiteral("wallpaper"), QStringLiteral("file"), QStringLiteral("none"));
    unbuild();
    nhui_reload_wallpaper(homeView);
    nh_log("editor: reset to Nickel's Home");
}

bool NHUIHome::save() {
    if (pages.isEmpty()) return false;
    QByteArray more;
    int widgets = 0;
    for (int i = 0; i < pages.size(); i++) {
        widgets += pages[i].doc.value(QStringLiteral("widgets")).toArray().size();
        if (i) more += (i > 1 ? ", " : ",\n  \"pages\": [") + nhui_page_text(pages[i].doc, "  ");
    }
    if (!more.isEmpty()) more += "]";
    QJsonObject one = pages[0].doc;
    if (first > 0) one[nhui_default_key] = first + 1;
    const QByteArray out = nhui_page_text(one, QByteArray(), more) + "\n";

    if (out.size() > NHUIInput::layout) return false;
    QDir().mkpath(QFileInfo(file).absolutePath());
    QSaveFile f(file);
    if (!f.open(QIODevice::WriteOnly) || f.write(out) != out.size() || !f.commit()) {
        nh_log("editor: cannot write %s", qPrintable(file));
        return false;
    }
    nhui_config_set(QStringLiteral("layout"), QStringLiteral("style"), QStringLiteral("custom"));
    if (file != QLatin1String(NHUI_HOME_DIR "/home.json"))
        nhui_config_set(QStringLiteral("layout"), QStringLiteral("file"), file);
    nh_log("editor: saved %d widgets on %d pages to %s", widgets, (int)pages.size(), qPrintable(file));
    return true;
}

// --- config file

static QString nhui_config_path() { return QStringLiteral(NHUI_HOME_DIR "/config"); }

QByteArray nhui_config_read() {
    QFile f(nhui_config_path());
    return f.exists() ? NHUIInput::read(f, NHUIInput::config) : QByteArray("");
}

bool nhui_config_write(const QByteArray &text) {
    if (text.isNull() || text.size() > NHUIInput::config) return false;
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

static QByteArray nhui_lines(const QList<QByteArray> &lines) {
    QByteArray out;
    for (int i = 0; i < lines.size(); i++) out += (i ? "\n" : "") + lines[i];
    return out;
}

bool nhui_config_set(const QString &section, const QString &key, const QString &value) {
    const QByteArray original = nhui_config_read();
    if (original.isNull() || value.contains(QLatin1Char('\n')) || value.contains(QLatin1Char('\r'))) return false;
    QList<QByteArray> lines = original.split('\n');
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
            return nhui_config_write(nhui_lines(lines) + '\n');
        }
    }
    if (sectionAt < 0) {
        if (!lines.isEmpty()) lines.append(QByteArray());
        lines.append('[' + section.toUtf8() + ']');
        lines.append(entry);
    } else {
        lines.insert(lastInSection + 1, entry);
    }
    return nhui_config_write(nhui_lines(lines) + '\n');
}
