// The Page sheet: wallpaper, its strength, the grid size, Home's pages, and the image browser.

#include "common.h"
#include "../swipe.h"

// Page: wallpaper (the mod's folder, or any image on the Kobo through the
// browser), its strength, which bars it runs under, and the grid size.
static const int nhui_grid_sizes[3][2] = { { 3, 5 }, { 4, 6 }, { 4, 8 } };

class NHUIPageSheet : public NHUISheet {
public:
    explicit NHUIPageSheet(NHUIEditor *ed) : NHUISheet(ed, HeadH) {
        read();
        listFiles();
        setHeight(formHeight());
    }

protected:
    enum { IdBrowse = 50, IdBack = 300, IdPrev = 310, IdNext = 311, IdEntry = 400 };
    static constexpr int PerPage = 12;
    static constexpr qreal ThumbsH = 126, PagesH = 50;
    // Closed: strength, grid and Advanced; open: the bars, the reset, and the switch when there are more pages.
    qreal formHeight() const { return HeadH + ThumbsH + (3 + (unfolded ? 2 + (manyPages() ? 1 : 0) : 0)) * RowH + PagesH + 4; }
    bool manyPages() const { return ed->home->pageCount() > 1 || own(); }
    static QString ownKey() { return QStringLiteral("wallpaper"); }
    // Whether this page has a wallpaper of its own.
    bool own() const { return ed->home->doc().value(ownKey()).isObject(); }
    struct Entry { QString path; bool folder; };

    // Thumbnails: none, the current book's cover, up to three from the mod's folder, the current file if
    // it lives elsewhere, then the browser.
    void listFiles() {
        files.clear();
        files << QString() << QStringLiteral(NHUI_BOOK_WALLPAPER);
        for (const QString &f : nhui_images())
            if (files.size() < 5) files << f;
        if (!file.isEmpty() && !files.contains(file))
            files << file;
        while (files.size() > 5) files.removeAt(4);
        thumbs.clear();
        for (const QString &f : files)
            thumbs.append(f.isEmpty() ? QPixmap() : thumb(f == QLatin1String(NHUI_BOOK_WALLPAPER) ? nhui_book_wallpaper() : f));
    }

    QPixmap thumb(const QString &f) {
        if (f.isEmpty()) return QPixmap(); // no cover
        auto it = cache.constFind(f);
        if (it != cache.constEnd()) return *it;
        const QPixmap pm = QPixmap::fromImage(nhui_thumb(f, QSize(qRound(70 * s()), qRound(94 * s()))));
        cache.insert(f, pm);
        return pm;
    }

    static constexpr const char *Root = "/mnt/onboard";

    static QString folderName(const QString &path) {
        if (path == QLatin1String(Root)) return QStringLiteral("Kobo");
        if (path == QLatin1String(NHUI_HOME_DIR)) return nhui_tr("Home screen");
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
        setHeight(700);
        QString start = QLatin1String(Root);
        const QString current = file == QLatin1String(NHUI_BOOK_WALLPAPER) ? QString() : absFile();
        if (!current.isEmpty() && QFileInfo(current).absolutePath().startsWith(start))
            start = QFileInfo(current).absolutePath();
        openDir(start);
    }

    void stopBrowsing() {
        browsing = false;
        setHeight(formHeight());
        listFiles();
        update();
    }

    QString title() const override { return nhui_tr("Page"); }

    // While browsing: back, and the folder's name in the middle, as in Settings.
    void paintHeader(QPainter &p, const QRectF &r) override {
        if (!browsing) { NHUISheet::paintHeader(p, r); return; }
        const QRectF back(r.left() - 12 * s(), r.top(), 48 * s(), r.height());
        if (!nhui_native(p, "reading/back_arrow", QPointF(r.left() + 10 * s(), r.center().y())))
            nhui_icon_chevron(p, back.center(), true, true, s());
        hit(back, IdBack);
        p.setPen(Qt::black);
        p.setFont(nhui_serif_font(14.5 * s()));
        const QRectF t(48 * s(), r.top(), width() - 96 * s(), r.height());
        p.drawText(t, Qt::AlignCenter, p.fontMetrics().elidedText(folderName(dir), Qt::ElideMiddle, int(t.width() - 40 * s())));
    }

    // A picture filling its cell.
    void paintPicture(QPainter &p, const QRectF &cell, const QPixmap &pm, bool on) {
        p.save();
        p.setClipRect(cell.toAlignedRect());
        p.fillRect(cell.toAlignedRect(), Qt::white);
        if (!pm.isNull()) {
            QSizeF sz = pm.size();
            sz.scale(cell.size(), Qt::KeepAspectRatioByExpanding);
            p.drawPixmap(QRectF(cell.center().x() - sz.width() / 2, cell.center().y() - sz.height() / 2,
                                sz.width(), sz.height()), pm, QRectF(pm.rect()));
        }
        p.restore();
        nhui_frame(p, cell, on, s());
    }

    void paintBrowser(QPainter &p, const QRectF &full) {
        const QRectF body = full.adjusted(0, 12 * s(), 0, 0);
        const int pages = qMax(1, int((entries.size() + PerPage - 1) / PerPage));
        page = qBound(0, page, pages - 1);
        const qreal gap = 14 * s(), cols = 4, rows = 3;
        const qreal pagerH = pages > 1 ? 44 * s() : 0;
        const qreal cw = (body.width() - gap * (cols - 1)) / cols;
        const qreal ch = (body.height() - pagerH - gap * rows) / rows;
        const qreal labelH = 20 * s();
        if (entries.isEmpty()) {
            p.setPen(Qt::black);
            p.setFont(nhui_serif_font(14.5 * s()));
            p.drawText(body, Qt::AlignCenter, nhui_tr("No pictures here"));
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
                paintPicture(p, pic, thumb(e.path), on);
            }
            p.setPen(Qt::black);
            p.setFont(nhui_serif_font(12 * s()));
            const QRectF lr(cell.left(), pic.bottom() + 2 * s(), cw, labelH - 2 * s());
            p.drawText(lr, Qt::AlignHCenter | Qt::AlignVCenter,
                       QFontMetrics(p.font()).elidedText(e.folder ? folderName(e.path) : QFileInfo(e.path).fileName(),
                                                         Qt::ElideMiddle, int(cw)));
            hit(cell, IdEntry + i);
        }
        pager(p, body, page, pages, IdPrev, IdNext);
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
        bool ok = false;
        opacity = nhui_config_get(w, QStringLiteral("opacity")).toInt(&ok);
        if (!ok) opacity = 100;
        if (own()) {
            const QJsonObject o = ed->home->doc().value(ownKey()).toObject();
            file = o.value(QStringLiteral("file")).toString();
            opacity = o.value(QStringLiteral("opacity")).toInt(opacity);
        }
        if (file == QLatin1String("none")) file.clear();
        const bool sb = nhui_config_get(w, QStringLiteral("statusbar")).toLower() != QLatin1String("false");
        const bool tb = nhui_config_get(w, QStringLiteral("tabbar")).toLower() == QLatin1String("true");
        bars = tb ? 2 : sb ? 1 : 0;
    }

    // Another page came on screen, or undo changed this one.
    void refreshForm() {
        const QString was = file;
        read();
        if (file != was) listFiles();
        setHeight(formHeight());
    }

    void setOwn(const QJsonValue &v) {
        ed->pushUndo();
        ed->home->setPageValue(ownKey(), v);
    }

    void apply(const QString &key, const QString &v) {
        if (own() && (key == QLatin1String("file") || key == QLatin1String("opacity"))) {
            QJsonObject o = ed->home->doc().value(ownKey()).toObject();
            if (key == QLatin1String("file")) o[key] = v;
            else o[key] = v.toInt();
            setOwn(o);
        } else {
            nhui_config_set(QStringLiteral("wallpaper"), key, v);
            nhui_reload_wallpaper(ed->view);
        }
        ed->raiseUi();
        read();
        update();
    }

    void paintBody(QPainter &p, const QRectF &body) override {
        if (browsing) {
            paintBrowser(p, body);
            return;
        }
        // Wallpapers: none, a few pictures, then a folder to browse for any other.
        const qreal gap = 10 * s(), tw = (body.width() - 5 * gap) / 6, th = tw * 4 / 3;
        const qreal top = body.top() + (ThumbsH * s() - th) / 2;
        for (int i = 0; i < files.size(); i++) {
            const QRectF cell(body.left() + i * (tw + gap), top, tw, th);
            paintPicture(p, cell, thumbs[i], files[i] == file);
            if (files[i].isEmpty()) {
                p.setPen(Qt::black);
                p.setFont(nhui_serif_font(14.5 * s(), true));
                p.drawText(cell, Qt::AlignCenter, nhui_tr("None"));
            }
            if (files[i] == QLatin1String(NHUI_BOOK_WALLPAPER)) {
                // Named on a strip along the bottom: it looks like any picture.
                const QString name = nhui_tr("Current book");
                const qreal lh = 20 * s();
                const QRectF strip(cell.left(), cell.bottom() - lh, cell.width(), lh);
                p.fillRect(strip.toAlignedRect(), Qt::white);
                nhui_frame(p, cell, files[i] == file, s());
                p.setPen(Qt::black);
                qreal px = 12;
                while (px > 7 && QFontMetrics(nhui_serif_font(px * s())).horizontalAdvance(name) > cell.width() - 6 * s()) px -= 0.5;
                p.setFont(nhui_serif_font(px * s()));
                p.drawText(strip, Qt::AlignCenter, name);
            }
            hit(cell, i);
        }
        const QRectF browse(body.left() + 5 * (tw + gap), top, tw, th);
        nhui_frame(p, browse, false, s());
        const qreal fs = tw * 0.42;
        nhui_icon_folder(p, QRectF(browse.center().x() - fs / 2, browse.center().y() - fs * 0.4, fs, fs * 0.8), Qt::black, 0.7 * s());
        hit(browse, IdBrowse);
        qreal y = body.top() + ThumbsH * s();
        nhui_hline(p, body.left(), body.right(), y - 1);

        const bool have = !file.isEmpty();
        QRectF row = rowAt(body, y);
        buttonRow(p, row, nhui_tr("Strength"), { QStringLiteral("100%"), QStringLiteral("80%"), QStringLiteral("60%"),
                  QStringLiteral("40%") }, opacity >= 90 ? 0 : opacity >= 70 ? 1 : opacity >= 50 ? 2 : 3, 100, have);
        rowLine(p, row);

        row.translate(0, RowH * s());
        int g = -1;
        if (NHUIGrid *grid = ed->home->grid())
            for (int i = 0; i < 3; i++)
                if (grid->columns == nhui_grid_sizes[i][0] && grid->rows == nhui_grid_sizes[i][1]) g = i;
        QStringList labels;
        for (int i = 0; i < 3; i++)
            labels << QStringLiteral("%1 \u00d7 %2").arg(nhui_grid_sizes[i][0]).arg(nhui_grid_sizes[i][1]);
        buttonRow(p, row, nhui_tr("Grid"), labels, g, 260);
        rowLine(p, row);

        row.translate(0, RowH * s());
        moreRow(p, row, unfolded, 270);
        rowLine(p, row);
        if (unfolded) {
            if (manyPages()) {
                row.translate(0, RowH * s());
                switchRow(p, row, nhui_tr("Wallpaper only on this page"), own(), 271);
                rowLine(p, row);
            }
            // Which bars it runs behind, on every page.
            row.translate(0, RowH * s());
            buttonRow(p, row, nhui_tr("Behind"), { nhui_tr("Home only"), nhui_tr("+ Top bar"),
                      nhui_tr("+ Both bars") }, bars, 200, have);
            rowLine(p, row);
            row.translate(0, RowH * s());
            if (asking) buttonRow(p, row, nhui_tr("Remove every page?"), { nhui_tr("Cancel"), nhui_tr("Reset") }, -1, 291);
            else        buttonRow(p, row, nhui_tr("Nickel's Home"), { nhui_tr("Reset") }, -1, 290);
            rowLine(p, row);
        }

        paintPages(p, body, row.bottom());
    }

    // Home's pages: arrows to the ones beside this one, with the bin and the
    // plus at the edges. The name opens a list for moving this page or making it
    // the default, which has a house.
    void paintPages(QPainter &p, const QRectF &body, qreal y) {
        const int n = ed->home->pageCount(), at = ed->home->page();
        const qreal h = PagesH * s(), b = 48 * s();
        const QRectF bin(body.left() - 14 * s(), y, b, h), add(body.right() - b + 14 * s(), y, b, h);
        nhui_icon_trash(p, QRectF(bin.center().x() - 7.5 * s(), bin.center().y() - 9.5 * s(), 15 * s(), 19 * s()),
                        n > 1 ? QColor(Qt::black) : NHUI_DIM, 0.6 * s());
        if (n > 1) hit(bin, 283);
        const bool canAdd = !ed->widgets().isEmpty() || at < n - 1;
        nhui_icon_step(p, add.center(), true, canAdd, s());
        if (canAdd) hit(add, 280);

        const QFont f = nhui_ui_font(12.5 * s());
        const QString text = nhui_tr("PAGE %1 OF %2").arg(at + 1).arg(n);
        const qreal arrow = n > 1 ? 20 * s() : 0; // the list's
        const qreal house = n > 1 && at == ed->home->defaultPage() ? 19 * s() : 0;
        const qreal w = QFontMetrics(f).horizontalAdvance(text) + house + arrow + 24 * s();
        const qreal bh = 35 * s();
        const QRectF name(body.center().x() - w / 2, y + (h - bh) / 2, w, bh);
        const bool open = menu && menuId == 284;
        if (open) p.fillRect(name.toAlignedRect(), Qt::black);
        p.setPen(open ? Qt::white : Qt::black);
        p.setFont(f);
        p.drawText(name.adjusted(house, 0, -arrow, 0), Qt::AlignCenter, text);
        if (house > 0) {
            p.setPen(Qt::NoPen);
            p.setBrush(open ? Qt::white : Qt::black);
            nhui_house(p, QPointF(name.left() + 18 * s(), name.center().y()), 5 * s());
        }
        if (n > 1) {
            nhui_icon_drop(p, QPointF(name.right() - 17 * s(), name.center().y()), open, s());
            hit(name, 284);
            pagesAnchor = name;
        }

        const QRectF prev(name.left() - b - 6 * s(), y, b, h), next(name.right() + 6 * s(), y, b, h);
        nhui_icon_chevron(p, prev.center(), true, at > 0, s());
        nhui_icon_chevron(p, next.center(), false, at < n - 1, s());
        if (at > 0) hit(prev, 281);
        if (at < n - 1) hit(next, 282);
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
        if (id == 290) { asking = true; update(); return; }
        if (id == 292) { ed->resetHome(); return; } // closes this sheet
        if (asking) { asking = false; update(); }
        if (id == 291) return;
        if (id == 270) { unfolded = !unfolded; setHeight(formHeight()); return; }
        if (id == 271) {
            // Starts as the shared one; off goes back to it.
            if (own()) setOwn(QJsonValue(QJsonValue::Undefined));
            else setOwn(QJsonObject{ { QStringLiteral("file"), file.isEmpty() ? QStringLiteral("none") : file },
                                     { QStringLiteral("opacity"), opacity } });
            ed->raiseUi();
            ed->updateUi();
            refreshForm();
            return;
        }
        if (id == 280) { ed->addPage(); refreshForm(); return; }
        if (id == 281 || id == 282) { ed->showPage(ed->home->page() + (id == 281 ? -1 : 1)); refreshForm(); return; }
        if (id == 283) { ed->removePage(); refreshForm(); return; }
        if (id == 284) {
            QStringList labels;
            QList<int> by;
            if (ed->home->page() > 0) { labels << nhui_tr("Move earlier"); by << -1; }
            if (ed->home->page() < ed->home->pageCount() - 1) { labels << nhui_tr("Move later"); by << 1; }
            if (ed->home->page() != ed->home->defaultPage()) { labels << nhui_tr("Make default"); by << 0; }
            openMenu(id, pagesAnchor, labels, -1, [this, by](int i) {
                if (by[i]) ed->movePage(by[i]);
                else       ed->makeDefault();
            });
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
    bool unfolded = false; // Advanced
    bool asking = false;   // whether to reset
    QRectF pagesAnchor;
    bool browsing = false;
    QString dir;
    QList<Entry> entries;
    int page = 0;
};

NHUISheet *nhui_new_page_sheet(NHUIEditor *ed) { return new NHUIPageSheet(ed); }
