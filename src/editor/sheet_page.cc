// The Page sheet: wallpaper, its strength, the grid size, and the image browser.

#include "common.h"

// Page: wallpaper (the mod's folder, or any image on the Kobo through the
// browser), its strength, which bars it runs under, and the grid size.
static const int nhui_grid_sizes[3][2] = { { 3, 5 }, { 4, 6 }, { 4, 8 } };

class NHUIPageSheet : public NHUISheet {
public:
    explicit NHUIPageSheet(NHUIEditor *ed) : NHUISheet(ed, 388) {
        read();
        listFiles();
    }

protected:
    enum { IdBrowse = 50, IdBack = 300, IdPrev = 310, IdNext = 311, IdEntry = 400 };
    static constexpr int PerPage = 12;
    struct Entry { QString path; bool folder; };

    void setSheetHeight(qreal h) {
        const QWidget *win = ed->window();
        const int px = qMin(qRound(h * s()), win->height() - qRound(120 * s()));
        setGeometry(0, win->height() - px, win->width(), px);
    }

    // Thumbnails: none, up to four from the mod's folder, the current file if
    // it lives elsewhere, then the browser.
    void listFiles() {
        files.clear();
        files << QString();
        for (const QString &f : nhui_images())
            if (files.size() < 5) files << f;
        if (!file.isEmpty() && !files.contains(file))
            files << file;
        while (files.size() > 5) files.removeAt(4);
        thumbs.clear();
        for (const QString &f : files)
            thumbs.append(f.isEmpty() ? QPixmap() : thumb(f));
    }

    QPixmap thumb(const QString &f) {
        auto it = cache.constFind(f);
        if (it != cache.constEnd()) return *it;
        const QPixmap pm = QPixmap::fromImage(nhui_thumb(f, QSize(qRound(70 * s()), qRound(94 * s()))));
        cache.insert(f, pm);
        return pm;
    }

    static constexpr const char *Root = "/mnt/onboard";

    static QString folderName(const QString &path) {
        if (path == QLatin1String(Root)) return QStringLiteral("Kobo");
        if (path == QLatin1String(NHUI_HOME_DIR)) return QStringLiteral("Home screen");
        return QFileInfo(path).fileName();
    }

    static bool isImage(const QString &name) {
        static const QStringList exts = { QStringLiteral("png"), QStringLiteral("jpg"), QStringLiteral("jpeg"),
                                          QStringLiteral("gif"), QStringLiteral("bmp") };
        return exts.contains(QFileInfo(name).suffix().toLower());
    }

    void openDir(const QString &path) {
        dir = path;
        page = 0;
        entries.clear();
        // The mod's own folder is hidden (.adds), so it is pinned first.
        if (dir == QLatin1String(Root) && QDir(QStringLiteral(NHUI_HOME_DIR)).exists())
            entries.append({ QStringLiteral(NHUI_HOME_DIR), true });
        const QFileInfoList list = QDir(dir).entryInfoList(QDir::Dirs | QDir::Files | QDir::NoDotAndDotDot,
                                                           QDir::DirsFirst | QDir::Name | QDir::IgnoreCase);
        for (const QFileInfo &fi : list) {
            if (fi.fileName().startsWith(QLatin1Char('.')))
                continue; // Nickel's and the mods' own folders
            if (fi.isDir()) entries.append({ fi.absoluteFilePath(), true });
            else if (isImage(fi.fileName())) entries.append({ fi.absoluteFilePath(), false });
        }
        update();
    }

    void startBrowsing() {
        browsing = true;
        setSheetHeight(700);
        QString start = QLatin1String(Root);
        const QString current = absFile();
        if (!current.isEmpty() && QFileInfo(current).absolutePath().startsWith(start))
            start = QFileInfo(current).absolutePath();
        openDir(start);
    }

    void stopBrowsing() {
        browsing = false;
        setSheetHeight(388);
        listFiles();
        update();
    }

    void paintHeader(QPainter &p, const QRectF &r) override {
        if (!browsing) return;
        const QRectF back(r.left() - 6 * s(), r.top(), 44 * s(), r.height());
        nhui_icon_chevron(p, back.center(), 8 * s(), true, Qt::black, s());
        hit(back, IdBack);
        const QString name = folderName(dir);
        p.setPen(Qt::black);
        p.setFont(nhui_ui_font(17 * s(), true));
        const QRectF title(back.right() + 4 * s(), r.top(), r.right() - back.right() - 4 * s(), r.height());
        p.drawText(title, Qt::AlignVCenter | Qt::AlignLeft,
                   QFontMetrics(p.font()).elidedText(name, Qt::ElideMiddle, int(title.width())));
    }

    void paintBrowser(QPainter &p, const QRectF &body) {
        const int pages = qMax(1, int((entries.size() + PerPage - 1) / PerPage));
        page = qBound(0, page, pages - 1);
        const qreal gap = 14 * s(), cols = 4, rows = 3;
        const qreal pagerH = pages > 1 ? 44 * s() : 0;
        const qreal cw = (body.width() - gap * (cols - 1)) / cols;
        const qreal ch = (body.height() - pagerH - gap * rows) / rows;
        const qreal labelH = 20 * s();
        if (entries.isEmpty()) {
            p.setPen(QColor(90, 90, 96));
            p.setFont(nhui_ui_font(15 * s()));
            p.drawText(body, Qt::AlignCenter, QStringLiteral("No pictures here"));
        }
        for (int k = 0; k < PerPage; k++) {
            const int i = page * PerPage + k;
            if (i >= entries.size()) break;
            const Entry &e = entries[i];
            const QRectF cell(body.left() + (k % 4) * (cw + gap), body.top() + (k / 4) * (ch + gap), cw, ch);
            const QRectF pic(cell.left(), cell.top(), cw, ch - labelH);
            const bool on = !e.folder && e.path == absFile();
            if (e.folder) {
                const qreal fs = qMin(pic.width(), pic.height()) * 0.55;
                nhui_icon_folder(p, QRectF(pic.center().x() - fs / 2, pic.center().y() - fs * 0.4, fs, fs * 0.8),
                                 Qt::black, s());
            } else {
                QPainterPath clip;
                clip.addRoundedRect(pic, 6 * s(), 6 * s());
                p.save();
                p.setClipPath(clip);
                p.fillRect(pic, Qt::white);
                const QPixmap pm = thumb(e.path);
                if (!pm.isNull()) {
                    QSizeF sz = pm.size();
                    sz.scale(pic.size(), Qt::KeepAspectRatioByExpanding);
                    p.drawPixmap(QRectF(pic.center().x() - sz.width() / 2, pic.center().y() - sz.height() / 2,
                                        sz.width(), sz.height()), pm, QRectF(pm.rect()));
                }
                p.restore();
                p.setPen(QPen(Qt::black, (on ? 3 : 1.5) * s()));
                p.setBrush(Qt::NoBrush);
                p.drawRoundedRect(pic, 6 * s(), 6 * s());
            }
            p.setPen(Qt::black);
            p.setFont(nhui_ui_font(11.5 * s(), e.folder));
            const QRectF lr(cell.left(), pic.bottom() + 2 * s(), cw, labelH - 2 * s());
            p.drawText(lr, Qt::AlignHCenter | Qt::AlignVCenter,
                       QFontMetrics(p.font()).elidedText(e.folder ? folderName(e.path) : QFileInfo(e.path).fileName(),
                                                         Qt::ElideMiddle, int(cw)));
            hit(cell, IdEntry + i);
        }
        if (pages > 1) {
            const qreal y = body.bottom() - pagerH;
            const QRectF prev(body.center().x() - 110 * s(), y, 60 * s(), pagerH);
            const QRectF next(body.center().x() + 50 * s(), y, 60 * s(), pagerH);
            const QColor dim(185, 185, 185);
            nhui_icon_chevron(p, prev.center(), 8 * s(), true, page > 0 ? QColor(Qt::black) : dim, s());
            nhui_icon_chevron(p, next.center(), 8 * s(), false, page < pages - 1 ? QColor(Qt::black) : dim, s());
            if (page > 0) hit(prev, IdPrev);
            if (page < pages - 1) hit(next, IdNext);
            p.setPen(Qt::black);
            p.setFont(nhui_ui_font(14 * s()));
            p.drawText(QRectF(prev.right(), y, next.left() - prev.right(), pagerH), Qt::AlignCenter,
                       QStringLiteral("%1 / %2").arg(page + 1).arg(pages));
        }
    }

    QString absFile() const {
        return file.isEmpty() || QDir::isAbsolutePath(file) ? file : QStringLiteral(NHUI_HOME_DIR "/") + file;
    }

    void read() {
        const QString w = QStringLiteral("wallpaper");
        file = nhui_config_get(w, QStringLiteral("file"));
        if (file.isEmpty()) {
            for (const QString &f : nhui_images())
                if (f.startsWith(QLatin1String("wallpaper."))) { file = f; break; }
        }
        if (file == QLatin1String("none")) file.clear();
        bool ok = false;
        opacity = nhui_config_get(w, QStringLiteral("opacity")).toInt(&ok);
        if (!ok) opacity = 100;
        const bool sb = nhui_config_get(w, QStringLiteral("statusbar")).toLower() != QLatin1String("false");
        const bool tb = nhui_config_get(w, QStringLiteral("tabbar")).toLower() == QLatin1String("true");
        bars = tb ? 2 : sb ? 1 : 0;
    }

    void apply(const QString &key, const QString &v) {
        nhui_config_set(QStringLiteral("wallpaper"), key, v);
        nhui_reload_wallpaper(ed->view);
        ed->raiseUi();
        read();
        update();
    }

    void paintBody(QPainter &p, const QRectF &body) override {
        if (browsing) {
            paintBrowser(p, body);
            return;
        }
        qreal y = body.top() - 4 * s();
        // Wallpapers.
        const qreal tw = (body.width() - 5 * 10 * s()) / 6, th = tw * 4 / 3;
        {
            // Last cell: browse the Kobo for any picture.
            const QRectF cell(body.left() + 5 * (tw + 10 * s()), y, tw, th);
            p.setPen(QPen(Qt::black, 1.5 * s(), Qt::DashLine));
            p.setBrush(Qt::white);
            p.drawRoundedRect(cell, 8 * s(), 8 * s());
            const qreal fs = tw * 0.42;
            nhui_icon_folder(p, QRectF(cell.center().x() - fs / 2, cell.center().y() - fs * 0.4, fs, fs * 0.8),
                             Qt::black, 0.9 * s());
            hit(cell, IdBrowse);
        }
        for (int i = 0; i < files.size(); i++) {
            const QRectF cell(body.left() + i * (tw + 10 * s()), y, tw, th);
            const bool on = files[i] == file;
            if (files[i].isEmpty()) {
                QPen dash(Qt::black, 1.5 * s(), Qt::DashLine);
                p.setPen(dash);
                p.setBrush(Qt::white);
                p.drawRoundedRect(cell, 8 * s(), 8 * s());
                p.setPen(QPen(Qt::black, 1.8 * s()));
                p.setBrush(Qt::NoBrush);
                p.drawEllipse(cell.center(), 10 * s(), 10 * s());
                p.drawLine(cell.center() + QPointF(-7 * s(), 7 * s()), cell.center() + QPointF(7 * s(), -7 * s()));
            } else {
                QPainterPath clip;
                clip.addRoundedRect(cell, 8 * s(), 8 * s());
                p.save();
                p.setClipPath(clip);
                p.fillRect(cell, Qt::white);
                const QPixmap &pm = thumbs[i];
                if (!pm.isNull()) {
                    QSizeF sz = pm.size();
                    sz.scale(cell.size(), Qt::KeepAspectRatioByExpanding);
                    p.drawPixmap(QRectF(cell.center().x() - sz.width() / 2, cell.center().y() - sz.height() / 2,
                                        sz.width(), sz.height()), pm, QRectF(pm.rect()));
                }
                p.restore();
                p.setPen(QPen(Qt::black, 1.5 * s()));
                p.setBrush(Qt::NoBrush);
                p.drawRoundedRect(cell, 8 * s(), 8 * s());
            }
            if (on) {
                p.setPen(QPen(Qt::black, 3 * s()));
                p.setBrush(Qt::NoBrush);
                p.drawRoundedRect(cell.adjusted(-4 * s(), -4 * s(), 4 * s(), 4 * s()), 11 * s(), 11 * s());
            }
            hit(cell, i);
        }
        y += th + 20 * s();

        // Strength.
        const qreal bh = 44 * s();
        segmented(p, QRectF(body.left(), y, body.width(), bh), { QStringLiteral("100%"), QStringLiteral("80%"),
                  QStringLiteral("60%"), QStringLiteral("40%") },
                  opacity >= 90 ? 0 : opacity >= 70 ? 1 : opacity >= 50 ? 2 : 3, 100, file.isEmpty());
        y += bh + 14 * s();

        // Where it runs.
        segmented(p, QRectF(body.left(), y, body.width(), bh), { QStringLiteral("Home only"), QStringLiteral("+ Top bar"),
                  QStringLiteral("+ Both bars") }, bars, 200, file.isEmpty());
        y += bh + 14 * s();

        // Grid size.
        int g = -1;
        if (NHUIGrid *grid = ed->home->grid())
            for (int i = 0; i < 3; i++)
                if (grid->columns == nhui_grid_sizes[i][0] && grid->rows == nhui_grid_sizes[i][1]) g = i;
        QStringList labels;
        for (int i = 0; i < 3; i++)
            labels << QStringLiteral("%1 \u00d7 %2 grid").arg(nhui_grid_sizes[i][0]).arg(nhui_grid_sizes[i][1]);
        segmented(p, QRectF(body.left(), y, body.width(), bh), labels, g, 260, false);
    }

    void segmented(QPainter &p, const QRectF &r, const QStringList &labels, int current, int base, bool dim) {
        const int n = labels.size();
        const qreal bh = r.height();
        QPainterPath clip;
        clip.addRoundedRect(r, bh / 2, bh / 2);
        const QColor ink = dim ? QColor(150, 150, 150) : QColor(Qt::black);
        p.save();
        p.setClipPath(clip);
        p.fillRect(r, Qt::white);
        for (int i = 0; i < n; i++) {
            const QRectF seg(r.left() + i * r.width() / n, r.top(), r.width() / n, bh);
            const bool on = i == current;
            if (on) p.fillRect(seg, ink);
            else if (i > 0 && i - 1 != current) p.fillRect(QRectF(seg.left() - s(), r.top(), 2 * s(), bh), ink);
            p.setPen(on ? QColor(Qt::white) : ink);
            p.setFont(nhui_ui_font(13 * s(), on));
            p.drawText(seg, Qt::AlignCenter, labels[i]);
            if (!dim) hit(seg, base + i);
        }
        p.restore();
        p.setPen(QPen(ink, 2 * s()));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(r.adjusted(s(), s(), -s(), -s()), bh / 2, bh / 2);
    }

    void tapped(int id) override {
        if (id == IdBrowse) { startBrowsing(); return; }
        if (browsing) {
            if (id == IdBack) {
                if (dir == QLatin1String(Root) || !dir.startsWith(QLatin1String(Root) + QLatin1Char('/')))
                    stopBrowsing();
                else if (dir == QLatin1String(NHUI_HOME_DIR))
                    openDir(QLatin1String(Root)); // it was reached from the top
                else
                    openDir(QFileInfo(dir).absolutePath());
            } else if (id == IdPrev) { page--; update(); }
            else if (id == IdNext) { page++; update(); }
            else if (id >= IdEntry && id - IdEntry < entries.size()) {
                const Entry e = entries[id - IdEntry];
                if (e.folder) {
                    openDir(e.path);
                } else {
                    // Files in the mod's folder are kept by name.
                    const QString home = QStringLiteral(NHUI_HOME_DIR "/");
                    QString v = e.path;
                    if (v.startsWith(home) && !v.mid(home.size()).contains(QLatin1Char('/')))
                        v = v.mid(home.size());
                    browsing = false; // apply() repaints
                    apply(QStringLiteral("file"), v);
                    stopBrowsing();
                }
            }
            return;
        }
        if (id >= 260 && id < 263) {
            ed->setGrid(nhui_grid_sizes[id - 260][0], nhui_grid_sizes[id - 260][1]);
            update();
            return;
        }
        if (id >= 200) {
            const int b = id - 200;
            nhui_config_set(QStringLiteral("wallpaper"), QStringLiteral("statusbar"), b >= 1 ? QStringLiteral("true") : QStringLiteral("false"));
            apply(QStringLiteral("tabbar"), b == 2 ? QStringLiteral("true") : QStringLiteral("false"));
        } else if (id >= 100) {
            const int levels[] = { 100, 80, 60, 40 };
            apply(QStringLiteral("opacity"), QString::number(levels[qBound(0, id - 100, 3)]));
        } else if (id < files.size()) {
            apply(QStringLiteral("file"), files[id].isEmpty() ? QStringLiteral("none") : files[id]);
        }
    }

private:
    QStringList files;
    QList<QPixmap> thumbs;
    QHash<QString, QPixmap> cache;
    QString file;
    int opacity = 100, bars = 1;
    bool browsing = false;
    QString dir;
    QList<Entry> entries;
    int page = 0;
};

NHUISheet *nhui_new_page_sheet(NHUIEditor *ed) { return new NHUIPageSheet(ed); }
