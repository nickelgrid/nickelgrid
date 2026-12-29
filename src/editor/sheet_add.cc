// The Add sheet (live previews of every widget) and the Style sheet.

#include "common.h"

// Add: every widget, as it would look, by group.
class NHUIAddSheet : public NHUISheet {
public:
    NHUIAddSheet(NHUIEditor *ed, const QPoint &hint) : NHUISheet(ed, fullHeight()), hint(hint) { setGroup(NHUI_READING); }

protected:
    // Three rows of widgets, and room for page arrows if a group needs them.
    static qreal fullHeight() {
        int count[NHUI_GROUPS] = {}, most = 0;
        for (const NHUIKind &k : nhui_all_kinds()) most = qMax(most, ++count[k.group]);
        return HeadH + 12 + 3 * (CellH + LabelH + 12) + (most > PerPage ? 40 : 0) + 6;
    }

    void setGroup(int g) {
        group = g;
        page = 0;
        items.clear();
        NHUIData data;
        NHUIGrid *grid = ed->home->grid();
        for (const NHUIKind &k : nhui_all_kinds()) {
            if (k.group != g) continue;
            const QString type = QLatin1String(k.type);
            QPixmap pm;
            const QSize size = grid->geometryOf(QRect(0, 0, k.w, k.h)).size();
            if (g == NHUI_NICKEL) {
                QWidget *tile = ed->home->stockTile(type);
                // Only tiles not on Home already, and not empty for now.
                if (!tile || ed->home->usesTile(type) || !ed->home->stockShown(tile))
                    continue;
                if (tile->width() < 50 || tile->height() < 50)
                    tile->resize(size);
                pm = tile->grab();
            } else {
                pm = nhui_render(this, QJsonObject{{ QStringLiteral("type"), type },
                                                   { QStringLiteral("text"), nhui_tr("Home") }}, size, data);
            }
            items.append({ type, nhui_tr(k.label), pm });
        }
        update();
    }

    // The groups as tabs, like the ones in My Books.
    void paintHeader(QPainter &p, const QRectF &r) override {
        groups.clear();
        const QFontMetrics fm(nhui_ui_font(14 * s(), true));
        qreal needed = 0;
        for (int g = 0; g < NHUI_GROUPS; ++g) {
            if (g == NHUI_USER && nhui_user_widgets().isEmpty()) continue;
            groups << nhui_tr(nhui_group_names[g]);
            needed += fm.horizontalAdvance(groups.last()) + 24 * s();
        }
        if (needed - 7 * s() > r.width()) {
            groupAnchor = dropRow(p, r, nhui_tr("Add"), groups.value(group), 2002);
            return;
        }
        qreal x = r.left();
        const QColor accent = nhui_colour_screen() ? nhui_accent() : QColor(Qt::black);
        for (int g = 0; g < groups.size(); g++) {
            const QString name = groups[g];
            const bool on = g == group;
            const qreal w = fm.horizontalAdvance(name) + 10 * s();
            const QRectF tab(x, r.top() + 8 * s(), w, r.height() - 8 * s());
            p.setPen(on ? accent : QColor(Qt::black));
            p.setFont(nhui_ui_font(14 * s(), on));
            p.drawText(tab, Qt::AlignCenter, name);
            if (on) p.fillRect(QRectF(tab.left(), r.bottom() - 2.5 * s(), w, 2.5 * s()).toAlignedRect(), accent);
            hit(tab.adjusted(-7 * s(), -8 * s(), 7 * s(), 0), 1000 + g);
            x += w + 14 * s();
        }
    }

    void paintBody(QPainter &p, const QRectF &body) override {
        const qreal gap = 14 * s(), cw = (body.width() - 2 * gap) / 3, label = qMax(LabelH * s(), qreal(QFontMetrics(nhui_serif_font(13 * s())).height()));
        const qreal ch = (CellH + LabelH) * s() - label;
        if (items.isEmpty()) {
            p.setPen(Qt::black);
            p.setFont(nhui_serif_font(14.5 * s()));
            p.drawText(body.adjusted(0, 20 * s(), 0, 0), Qt::AlignHCenter | Qt::AlignTop,
                       nhui_tr("All of Nickel's tiles are on Home"));
            return;
        }
        for (int i = page * PerPage; i < items.size() && i < (page + 1) * PerPage; i++) {
            const int at = i - page * PerPage;
            const QRectF cell(body.left() + (at % 3) * (cw + gap),
                              body.top() + 12 * s() + (at / 3) * (ch + label + 12 * s()), cw, ch);
            nhui_backdrop(p, cell);
            nhui_draw_fit(p, cell.adjusted(8 * s(), 8 * s(), -8 * s(), -8 * s()), items[i].pm);
            nhui_frame(p, cell, false, s());
            p.setPen(Qt::black);
            p.setFont(nhui_serif_font(13 * s()));
            p.drawText(QRectF(cell.left(), cell.bottom() + 2 * s(), cw, label), Qt::AlignCenter,
                       p.fontMetrics().elidedText(items[i].label, Qt::ElideRight, int(cw)));
            hit(cell.adjusted(0, 0, 0, label), i);
        }
        pager(p, body.adjusted(0, 0, 0, 8 * s()), page, pages(), 2000, 2001);
    }

    void tapped(int id) override {
        if (id == 2002) {
            openMenu(id, groupAnchor, groups, group, [this](int index) { setGroup(index); });
            return;
        }
        if (id == 2000 || id == 2001) { page = qBound(0, page + (id == 2001 ? 1 : -1), pages() - 1); update(); return; }
        if (id >= 1000) { setGroup(id - 1000); return; }
        if (id < 0 || id >= items.size()) return;
        const QString type = items[id].type;
        NHUIEditor *e = ed;
        const QPoint h = hint;
        e->closeSheet(); // deletes this
        e->addType(type, h);
    }

private:
    struct Item { QString type, label; QPixmap pm; };
    QList<Item> items;
    QStringList groups;
    QRectF groupAnchor;
    enum { PerPage = 9 }; // three rows of three
    static constexpr qreal CellH = 88, LabelH = 20;
    int pages() const { return int(items.size() + PerPage - 1) / PerPage; }
    int group = NHUI_READING, page = 0;
    QPoint hint;
};

// Style: the selected widget in each look.
class NHUIStyleSheet : public NHUISheet {
public:
    explicit NHUIStyleSheet(NHUIEditor *ed) : NHUISheet(ed, fullHeight(ed)) { render(); }

protected:
    static constexpr qreal CellH = 66, StepH = 96, SwatchH = 60;

    static qreal fullHeight(NHUIEditor *ed) {
        const int v = variantRows(ed);
        return HeadH + (v ? 12 + v * StepH : 0) + 12 + 2 * StepH + (nhui_colour_screen() ? SwatchH + RowH : 0) + 8;
    }

    QString title() const override { return nhui_tr("Style"); }

    static int variantRows(NHUIEditor *ed) {
        const int n = ed->sel < 0 ? 0 : nhui_variants(ed->typeAt(ed->sel)).size();
        return (n + 2) / 3;
    }

    void render() {
        previews.clear();
        vpreviews.clear();
        if (ed->sel < 0) return;
        NHUIData data;
        const QSize size = ed->home->grid()->geometryOf(ed->cellsAt(ed->sel)).size();
        variants = nhui_variants(ed->typeAt(ed->sel));
        for (const NHUIVariant &v : variants) {
            QJsonObject o = ed->widgetAt(ed->sel);
            if (*v.value) o[QStringLiteral("variant")] = QLatin1String(v.value);
            else o.remove(QStringLiteral("variant"));
            vpreviews.append(nhui_render(this, o, size, data));
        }
        for (const auto &st : nhui_styles) {
            QJsonObject o = ed->widgetAt(ed->sel);
            o[QStringLiteral("style")] = QLatin1String(st.value);
            previews.append(nhui_render(this, o, size, data));
        }
    }

    // Rows of three previews with their names, the chosen one in a heavy frame.
    void paintChoices(QPainter &p, const QRectF &body, qreal top, const QList<QPixmap> &pms, const QStringList &names, int current, int base) {
        const qreal gap = 14 * s(), cw = (body.width() - 2 * gap) / 3, label = qMax(20 * s(), qreal(QFontMetrics(nhui_serif_font(13 * s())).height()));
        const qreal ch = (CellH + 20) * s() - label;
        for (int i = 0; i < pms.size(); i++) {
            const QRectF cell(body.left() + (i % 3) * (cw + gap), top + 12 * s() + (i / 3) * StepH * s(), cw, ch);
            nhui_backdrop(p, cell);
            nhui_draw_fit(p, cell.adjusted(8 * s(), 8 * s(), -8 * s(), -8 * s()), pms[i]);
            nhui_frame(p, cell, i == current, s());
            p.setPen(Qt::black);
            p.setFont(nhui_serif_font(13 * s()));
            p.drawText(QRectF(cell.left(), cell.bottom() + 2 * s(), cw, label), Qt::AlignCenter,
                       p.fontMetrics().elidedText(names[i], Qt::ElideRight, int(cw)));
            hit(cell.adjusted(0, 0, 0, label), base + i);
        }
    }

    QString current() const {
        const QJsonObject o = ed->widgetAt(ed->sel);
        if (o.contains(QStringLiteral("style")))
            return o.value(QStringLiteral("style")).toString();
        const NHUIKind *k = nhui_kind(o.value(QStringLiteral("type")).toString());
        if (k && qstrcmp(k->type, "current") == 0 && o.value(QStringLiteral("variant")).toString() == QLatin1String("cover"))
            return QStringLiteral("bare"); // as in factory.cc
        return k && k->style ? QLatin1String(k->style) : QStringLiteral("card");
    }

    void paintBody(QPainter &p, const QRectF &body) override {
        qreal y = body.top();
        // The widget's own variants first, then the looks.
        if (!vpreviews.isEmpty()) {
            const QString curV = ed->widgetAt(ed->sel).value(QStringLiteral("variant")).toString();
            QStringList names;
            int on = -1;
            for (int i = 0; i < variants.size(); i++) {
                names << nhui_tr(variants[i].label);
                if (curV == QLatin1String(variants[i].value)) on = i;
            }
            paintChoices(p, body, y, vpreviews, names, on, 100);
            y += (12 + ((vpreviews.size() + 2) / 3) * StepH) * s();
            nhui_hline(p, body.left(), body.right(), y - 1);
        }
        const QString cur = current();
        QStringList names;
        int on = -1;
        for (int i = 0; i < previews.size(); i++) {
            names << nhui_tr(nhui_styles[i].label);
            if (cur == QLatin1String(nhui_styles[i].value)) on = i;
        }
        paintChoices(p, body, y, previews, names, on, 0);
        y += (12 + 2 * StepH) * s();
        if (nhui_colour_screen())
            paintColour(p, body, y);
    }

    // The widget's colour: none, the accent, or one of the palette's first
    // colours; then whether it colours the marks or the whole card.
    static QStringList colourNames() {
        QStringList l{ QString(), QStringLiteral("accent") };
        for (int i = 0; i < nhui_accent_count && i < 8; i++)
            if (qstrcmp(nhui_accents[i].name, "black") != 0)
                l << QLatin1String(nhui_accents[i].name);
        return l;
    }

    void paintColour(QPainter &p, const QRectF &body, qreal y) {
        nhui_hline(p, body.left(), body.right(), y - 1);
        const QJsonObject o = ed->widgetAt(ed->sel);
        const QString cur = o.value(QStringLiteral("color")).toString().toLower();
        const bool card = o.value(QStringLiteral("color_on")).toString() == QLatin1String("card");
        const QStringList names = colourNames();
        const qreal cell = body.width() / names.size(), d = qMin(cell - 14 * s(), 36 * s());
        for (int i = 0; i < names.size(); i++) {
            const QPointF c(body.left() + (i + 0.5) * cell, y + SwatchH * s() / 2);
            const QColor col = i == 0 ? QColor(Qt::white) : nhui_named_colour(names[i]);
            nhui_swatch(p, c, d, col, cur == names[i] || (i == 0 && !nhui_named_colour(cur).isValid()), s());
            if (i == 0) {
                p.drawLine(c + QPointF(-d / 2.83, d / 2.83), c + QPointF(d / 2.83, -d / 2.83)); // none
            } else if (i == 1) {
                // The accent follows the Look sheet's choice: marked "A".
                p.setPen(0.299 * col.red() + 0.587 * col.green() + 0.114 * col.blue() > 165 ? QColor(Qt::black) : QColor(Qt::white));
                p.setFont(nhui_ui_font(14 * s(), true));
                p.drawText(QRectF(c.x() - d / 2, c.y() - d / 2, d, d), Qt::AlignCenter, QStringLiteral("A"));
            }
            hit(QRectF(c.x() - cell / 2, y, cell, SwatchH * s()), 300 + i);
        }
        // What it colours; greyed while there is no colour.
        const bool have = nhui_named_colour(cur).isValid();
        const QRectF row = rowAt(body, y + SwatchH * s());
        nhui_hline(p, body.left(), body.right(), row.top() - 1);
        buttonRow(p, row, nhui_tr("Colour"), { nhui_tr("Marks"), nhui_tr("Card") },
                  have ? (card ? 1 : 0) : -1, 400, have);
    }

    void tapped(int id) override {
        if (ed->sel < 0) return;
        QJsonObject o = ed->widgetAt(ed->sel);
        if (id >= 300 && id < 400) {
            const QStringList names = colourNames();
            if (id - 300 >= names.size()) return;
            if (id == 300) { o.remove(QStringLiteral("color")); o.remove(QStringLiteral("color_on")); }
            else o[QStringLiteral("color")] = names[id - 300];
            ed->setWidget(ed->sel, o);
            render(); // the looks now preview the colour
            update();
            return;
        }
        if (id == 400 || id == 401) {
            if (id == 401) o[QStringLiteral("color_on")] = QStringLiteral("card");
            else o.remove(QStringLiteral("color_on"));
            ed->setWidget(ed->sel, o);
            render();
            update();
            return;
        }
        if (id >= 100 && id - 100 < variants.size()) {
            const NHUIVariant &v = variants[id - 100];
            if (*v.value) o[QStringLiteral("variant")] = QLatin1String(v.value);
            else o.remove(QStringLiteral("variant"));
            ed->setWidget(ed->sel, o);
            render(); // the looks now preview the new variant
            update();
            return;
        }
        if (id < 0 || id >= previews.size()) return;
        o[QStringLiteral("style")] = QLatin1String(nhui_styles[id].value);
        ed->setWidget(ed->sel, o);
        update();
    }

private:
    QList<QPixmap> previews, vpreviews;
    QList<NHUIVariant> variants;
};

NHUISheet *nhui_new_add_sheet(NHUIEditor *ed, const QPoint &hint) { return new NHUIAddSheet(ed, hint); }
NHUISheet *nhui_new_style_sheet(NHUIEditor *ed) { return new NHUIStyleSheet(ed); }
