#ifndef NHUI_LAYOUTS_H
#define NHUI_LAYOUTS_H

// Home as a grid of widgets (layouts.cc), and the on-device editor that
// rearranges it (editor.cc).

#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonObject>
#include <QList>
#include <QMargins>
#include <QPointer>
#include <QRect>
#include <QString>
#include <QStringList>
#include <QWidget>

#define NHUI_HOME_DIR "/mnt/onboard/.adds/nickelgrid"

class QVBoxLayout;
class NHUIWidget;

// Places its children on a columns x rows grid. Cell sizes follow the grid's
// own size, so the same layout works on any screen.
class NHUIGrid : public QWidget {
public:
    NHUIGrid(QWidget *parent, int columns, int rows, int gap);

    void add(QWidget *w, const QRect &cells);
    void setCells(QWidget *w, const QRect &cells);
    // The rectangle, in grid coordinates, that cells cover.
    QRect geometryOf(const QRect &cells) const;
    // The cell under p (grid coordinates), clamped to the grid.
    QPoint cellAt(const QPoint &p) const;

    const int columns, rows, gap;

protected:
    void resizeEvent(QResizeEvent *ev) override;

private:
    struct Item { QPointer<QWidget> w; QRect cells; };
    QList<Item> items;
};

class NHUIDots;
class NHUISwipe;

// One per home view. Builds Home's pages from a layout document, a grid each,
// and switches between them; puts Nickel's Home back when asked, refreshes the
// widgets when Home is shown, and owns the editor.
//
// Only the page on screen does any work. A page is built when it's first
// shown, and kept while it's next to the one on screen.
class NHUIHome : public QObject {
public:
    // Applies style ("classic", a preset or "custom") to a new home view.
    // Returns null when Home is not built the way the grid expects, in which
    // case Nickel's Home is left alone and there is no editor.
    static NHUIHome *attach(QWidget *view, const QString &style, const QString &file);

    // A built-in layout: "clock", "focus", "shelf" or "classic" (Nickel's own
    // tiles, arranged as Nickel does). Empty when unknown.
    static QJsonObject preset(const QString &name);

    ~NHUIHome() override;

    QWidget *view() const { return homeView; }
    NHUIGrid *grid() const { return cur().grid; }
    bool applied() const { return grid() != nullptr; }

    // The page on screen. placed()[i] is the widget for doc's widgets[i],
    // or null when that entry was skipped.
    const QJsonObject &doc() const { return cur().doc; }
    const QList<QPointer<QWidget>> &placed() const { return cur().placed; }

    // Every page as one document, as in home.json: the first page, with the
    // others in its "pages".
    QJsonObject whole() const;
    // Replaces every page and shows one of them, or the default for -1.
    void load(const QJsonObject &whole, int page);

    int pageCount() const { return pages.size(); }
    int page() const { return at; }
    const QJsonObject &pageDoc(int i) const { return pages[i].doc; }
    void showPage(int i);
    // The page a restart and the Home tab open. It keeps the role when moved.
    int defaultPage() const { return first; }
    void setDefaultPage(int i);
    // Changes a value of this page's document that no widget depends on.
    void setPageValue(const QString &key, const QJsonValue &v);
    // The one for this home view, or null.
    static NHUIHome *of(const QWidget *view);
    void addPage(); // an empty one at the end, with this page's grid
    void removePage();
    void movePage(int by);
    void setPageDoc(int i, const QJsonObject &d); // of a page not on screen
    bool dropEmptyPages(); // keeps at least one
    // Whether any page has this Nickel tile; there is only one of each.
    bool usesTile(const QString &type) const;
    // While editing the editor takes the swipes, and the dots show a plus.
    void setEditing(bool on);
    bool isEditing() const { return editing; }

    // (Re)builds this page from d. Nickel's tiles are kept, not recreated.
    void build(const QJsonObject &d);
    // Removes the grid and puts Nickel's Home back as it built it.
    void unbuild();
    // Moves or resizes widgets[index] without rebuilding.
    void setCells(int index, const QRect &cells);
    // Refreshes the mod's widgets; unless forced, at most every few seconds.
    void refresh(bool force);
    // A book was changed from its menu while Home stayed up.
    void booksChanged() { if (!editing) refresh(true); }
    // Whether refresh() has anything to do on this page.
    bool refreshes() const { return !pages.isEmpty() && (pages.size() > 1 || !cur().own.isEmpty()); }
    // Goes back to Nickel's Home for good, without a wallpaper, keeping the layout as home-old.json.
    void reset();

    // Nickel's tiles a layout can use ("nickel:current", ...), and the widget
    // for one of them.
    static QStringList stockTypes();
    QWidget *stockTile(const QString &type) const;
    // Whether Nickel shows the tile at the moment (its dynamic slots are
    // empty at times).
    bool stockShown(QWidget *tile) const;

    // Writes every page to the layout file and switches the config to it.
    bool save();
    QString layoutFile() const { return file; }

protected:
    bool eventFilter(QObject *obj, QEvent *ev) override;
    void syncMargins();

private:
    NHUIHome(QWidget *view, QWidget *main, QVBoxLayout *mainLayout, const QString &file);

    struct Page {
        QJsonObject doc;
        NHUIGrid *grid = nullptr; // until it's built
        QList<QPointer<QWidget>> placed;
        QList<QPointer<NHUIWidget>> own;
        QElapsedTimer sinceRefresh;
    };
    const Page &cur() const { static const Page none = Page(); return at < pages.size() ? pages[at] : none; }

    void park(QWidget *tile);
    void drop(Page &pg); // its widgets, not its document
    void show(int i);

    QWidget *homeView, *main;
    QVBoxLayout *mainLayout;
    QString file;
    QMargins nickelMargins;
    QList<QPointer<QWidget>> rows;
    QWidget *parking = nullptr;
    QList<Page> pages;
    int at = 0, first = 0;
    int kobaltTries = 0;
    bool editing = false;
    NHUIDots *dots = nullptr;
    NHUISwipe *swipe = nullptr;

    // Where each Nickel tile was before the grid took it, to put it back.
    struct Origin { QPointer<QWidget> tile, parent; int index; };
    QList<Origin> origins;
};

// The widgets on every page but the one on screen, for what must outlive them.
QJsonArray nhui_widgets_elsewhere();

// editor.cc: adds the cog to the status bar and runs the editor for home.
void nhui_editor_attach(NHUIHome *home);

// As a wallpaper's file: the current book's cover.
#define NHUI_BOOK_WALLPAPER "current-book"
class NHUIData;
// Its picture now, or empty. Read again by nhui_follow_book(), which Home calls
// each time it shows, and only if some page has it as its wallpaper.
QString nhui_book_wallpaper();
bool nhui_follows_book();
void nhui_follow_book(QWidget *view, NHUIData &data);

// nickelgrid.cc: rebuilds the wallpaper layer from the config file.
void nhui_reload_wallpaper(QWidget *view);
// Shows the wallpaper of the page on screen: its own ("wallpaper" in its
// document: file, opacity, mode), else the config's. Cheap when unchanged.
void nhui_sync_wallpaper(QWidget *view);

// The config file as text, and setting one key=value in a [section] of it,
// keeping everything else (comments included) as it is.
QByteArray nhui_config_read();
bool nhui_config_write(const QByteArray &text);
bool nhui_config_set(const QString &section, const QString &key, const QString &value);
// The value of key in [section], without any ; comment; null when not set.
// Read fresh each time (QSettings caches files by timestamp, which FAT
// keeps only to the second or two).
QString nhui_config_get(const QString &section, const QString &key);

#endif
