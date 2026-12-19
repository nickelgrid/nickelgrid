#ifndef NHUI_LAYOUTS_H
#define NHUI_LAYOUTS_H

// Home as a grid of widgets (layouts.cc), and the on-device editor that
// rearranges it (editor.cc).

#include <QElapsedTimer>
#include <QJsonObject>
#include <QList>
#include <QMargins>
#include <QPointer>
#include <QRect>
#include <QString>
#include <QStringList>
#include <QWidget>

#define NHUI_HOME_DIR "/mnt/onboard/.adds/nickelhomeui"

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

// One per home view. Builds the grid from a layout document, puts Nickel's
// Home back when asked, refreshes the widgets when Home is shown, and owns
// the editor.
class NHUIHome : public QObject {
public:
    // Applies style ("classic", a preset or "custom") to a new home view.
    // Returns null when Home is not built the way the grid expects, in which
    // case Nickel's Home is left alone and there is no editor.
    static NHUIHome *attach(QWidget *view, const QString &style, const QString &file);

    // A built-in layout: "clock", "focus", "shelf" or "classic" (Nickel's own
    // tiles, arranged as Nickel does). Empty when unknown.
    static QJsonObject preset(const QString &name);

    QWidget *view() const { return homeView; }
    NHUIGrid *grid() const { return gridWidget; }
    bool applied() const { return gridWidget != nullptr; }

    // The layout on screen. placed()[i] is the widget for doc's widgets[i],
    // or null when that entry was skipped.
    const QJsonObject &doc() const { return layout; }
    const QList<QPointer<QWidget>> &placed() const { return placedWidgets; }

    // (Re)builds the grid from d. Nickel's tiles are kept, not recreated.
    void build(const QJsonObject &d);
    // Removes the grid and puts Nickel's Home back as it built it.
    void unbuild();
    // Moves or resizes widgets[index] without rebuilding.
    void setCells(int index, const QRect &cells);
    // Refreshes the mod's widgets; unless forced, at most every few seconds.
    void refresh(bool force);

    // Nickel's tiles a layout can use ("nickel:current", ...), and the widget
    // for one of them.
    static QStringList stockTypes();
    QWidget *stockTile(const QString &type) const;
    // Whether Nickel shows the tile at the moment (its dynamic slots are
    // empty at times).
    bool stockShown(QWidget *tile) const;

    // Writes doc() to the layout file and switches the config to it.
    bool save();
    QString layoutFile() const { return file; }

protected:
    bool eventFilter(QObject *obj, QEvent *ev) override;
    void syncMargins();

private:
    NHUIHome(QWidget *view, QWidget *main, QVBoxLayout *mainLayout, const QString &file);

    void park(QWidget *tile);

    QWidget *homeView, *main;
    QVBoxLayout *mainLayout;
    QString file;
    QMargins nickelMargins;
    QList<QPointer<QWidget>> rows;
    NHUIGrid *gridWidget = nullptr;
    QWidget *parking = nullptr;
    QJsonObject layout;
    QList<QPointer<QWidget>> placedWidgets;
    QList<QPointer<NHUIWidget>> own;
    QElapsedTimer sinceRefresh;

    // Where each Nickel tile was before the grid took it, to put it back.
    struct Origin { QPointer<QWidget> tile, parent; int index; };
    QList<Origin> origins;
};

// editor.cc: adds the cog to the status bar and runs the editor for home.
void nhui_editor_attach(NHUIHome *home);

// nickelhomeui.cc: rebuilds the wallpaper layer from the config file.
void nhui_reload_wallpaper(QWidget *view);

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
