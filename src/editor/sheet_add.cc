// The Add sheet (live previews of every widget) and the Style sheet.

#include "common.h"

// Add: every widget, as it would look, by group.
class NHUIAddSheet : public NHUISheet {
public:
    NHUIAddSheet(NHUIEditor *ed, const QPoint &hint) : NHUISheet(ed, 500), hint(hint) { setGroup(NHUI_READING); }

protected:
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
                if (!tile || tile->parentWidget() == grid || !ed->home->stockShown(tile))
                    continue;
                if (tile->width() < 50 || tile->height() < 50)
                    tile->resize(size);
                pm = tile->grab();
            } else {
                pm = nhui_render(this, QJsonObject{{ QStringLiteral("type"), type },
                                                   { QStringLiteral("text"), QStringLiteral("Home") }}, size, data);
            }
            items.append({ type, QString::fromUtf8(k.label), pm });
        }
        update();
    }

    void paintHeader(QPainter &p, const QRectF &r) override {
        qreal x = r.left();
        p.setFont(nhui_ui_font(13 * s()));
        for (int g = 0; g < NHUI_GROUPS; g++) {
            if (g == NHUI_USER && nhui_user_widgets().isEmpty()) continue;
            const QString name = QString::fromUtf8(nhui_group_names[g]);
            const qreal w = QFontMetrics(nhui_ui_font(13 * s(), true)).horizontalAdvance(name) + 28 * s();
            const QRectF chip(x, r.top() + 5 * s(), w, 34 * s());
            nhui_button(p, chip, name, g == group, s() * 13 / 14.0);
            hit(chip, 1000 + g);
            x += w + 8 * s();
        }
        if (items.size() > PerPage) {
            const QRectF more(r.right() - 44 * s(), r.top() + 5 * s(), 44 * s(), 34 * s());
            nhui_button(p, more, QStringLiteral("%1/%2").arg(page + 1).arg(pages()), false, s() * 13 / 14.0);
            hit(more, 2000);
        }
    }

    void paintBody(QPainter &p, const QRectF &body) override {
        const qreal gap = 14 * s(), cw = (body.width() - 2 * gap) / 3, ch = 88 * s(), label = 20 * s();
        if (items.isEmpty()) {
            p.setPen(Qt::black);
            p.setFont(nhui_ui_font(14 * s()));
            p.drawText(body.adjusted(0, 20 * s(), 0, 0), Qt::AlignHCenter | Qt::AlignTop,
                       QStringLiteral("All of Nickel's tiles are on Home"));
            return;
        }
        for (int i = page * PerPage; i < items.size() && i < (page + 1) * PerPage; i++) {
            const int at = i - page * PerPage;
            const QRectF cell(body.left() + (at % 3) * (cw + gap), body.top() + (at / 3) * (ch + label + gap), cw, ch);
            nhui_backdrop(p, cell, 10 * s());
            nhui_draw_fit(p, cell.adjusted(8 * s(), 8 * s(), -8 * s(), -8 * s()), items[i].pm);
            p.setPen(QPen(Qt::black, 1.5 * s()));
            p.setBrush(Qt::NoBrush);
            p.drawRoundedRect(cell, 10 * s(), 10 * s());
            p.setPen(Qt::black);
            p.setFont(nhui_ui_font(12 * s()));
            p.drawText(QRectF(cell.left(), cell.bottom() + 2 * s(), cw, label), Qt::AlignCenter, items[i].label);
            hit(cell.adjusted(0, 0, 0, label), i);
        }
    }

    void tapped(int id) override {
        if (id == 2000) { page = (page + 1) % pages(); update(); return; }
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
    enum { PerPage = 9 }; // three rows of three
    int pages() const { return int(items.size() + PerPage - 1) / PerPage; }
    int group = NHUI_READING, page = 0;
    QPoint hint;
};

// Style: the selected widget in each look.
class NHUIStyleSheet : public NHUISheet {
public:
    explicit NHUIStyleSheet(NHUIEditor *ed) : NHUISheet(ed, 268 + variantRows(ed) * 96 + (nhui_colour_screen() ? 132 : 0)) { render(); }

protected:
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

    // One cell of the sheet: a preview, its label, a check when chosen.
    void paintChoice(QPainter &p, const QRectF &cell, qreal cw, qreal label, const QPixmap &pm, const QString &text, bool on, int id) {
        nhui_backdrop(p, cell, 10 * s());
        nhui_draw_fit(p, cell.adjusted(7 * s(), 7 * s(), -7 * s(), -7 * s()), pm);
        if (on) {
            p.setPen(QPen(Qt::black, 3 * s()));
            p.setBrush(Qt::NoBrush);
            p.drawRoundedRect(cell.adjusted(-3 * s(), -3 * s(), 3 * s(), 3 * s()), 12 * s(), 12 * s());
            const QPointF c = cell.topRight() + QPointF(-2 * s(), 2 * s());
            p.setPen(QPen(Qt::white, 2 * s()));
            p.setBrush(Qt::black);
            p.drawEllipse(c, 11 * s(), 11 * s());
            nhui_icon_check(p, c, s() * 0.9);
        }
        p.setPen(Qt::black);
        p.setFont(nhui_ui_font(12 * s(), on));
        p.drawText(QRectF(cell.left(), cell.bottom() + 2 * s(), cw, label), Qt::AlignCenter, text);
        hit(cell.adjusted(0, 0, 0, label), id);
    }

    QString current() const {
        const QJsonObject o = ed->widgetAt(ed->sel);
        if (o.contains(QStringLiteral("style")))
            return o.value(QStringLiteral("style")).toString();
        const NHUIKind *k = nhui_kind(o.value(QStringLiteral("type")).toString());
        return k && k->style ? QLatin1String(k->style) : QStringLiteral("card");
    }

    void paintBody(QPainter &p, const QRectF &full) override {
        const qreal gap = 14 * s(), cw = (full.width() - 2 * gap) / 3, ch = 66 * s(), label = 20 * s();
        // The widget's own variants first, then the looks.
        const QString curV = ed->widgetAt(ed->sel).value(QStringLiteral("variant")).toString();
        for (int i = 0; i < vpreviews.size(); i++) {
            const QRectF cell(full.left() + (i % 3) * (cw + gap), full.top() - 8 * s() + (i / 3) * (ch + label + 10 * s()), cw, ch);
            paintChoice(p, cell, cw, label, vpreviews[i], QLatin1String(variants[i].label),
                        curV == QLatin1String(variants[i].value), 100 + i);
        }
        QRectF body = full.adjusted(0, ((vpreviews.size() + 2) / 3) * 96 * s(), 0, 0);
        if (!vpreviews.isEmpty()) {
            p.setPen(QPen(QColor(185, 185, 185), 1));
            p.drawLine(QPointF(body.left(), body.top() - 14 * s()), QPointF(body.right(), body.top() - 14 * s()));
        }
        const QString cur = current();
        for (int i = 0; i < previews.size(); i++) {
            const QRectF cell(body.left() + (i % 3) * (cw + gap), body.top() - 8 * s() + (i / 3) * (ch + label + 10 * s()), cw, ch);
            nhui_backdrop(p, cell, 10 * s());
            nhui_draw_fit(p, cell.adjusted(7 * s(), 7 * s(), -7 * s(), -7 * s()), previews[i]);
            const bool on = cur == QLatin1String(nhui_styles[i].value);
            if (on) {
                p.setPen(QPen(Qt::black, 3 * s()));
                p.setBrush(Qt::NoBrush);
                p.drawRoundedRect(cell.adjusted(-3 * s(), -3 * s(), 3 * s(), 3 * s()), 12 * s(), 12 * s());
                const QPointF c = cell.topRight() + QPointF(-2 * s(), 2 * s());
                p.setPen(QPen(Qt::white, 2 * s()));
                p.setBrush(Qt::black);
                p.drawEllipse(c, 11 * s(), 11 * s());
                nhui_icon_check(p, c, s() * 0.9);
            }
            p.setPen(Qt::black);
            p.setFont(nhui_ui_font(12 * s(), on));
            p.drawText(QRectF(cell.left(), cell.bottom() + 2 * s(), cw, label), Qt::AlignCenter,
                       QLatin1String(nhui_styles[i].label));
            hit(cell.adjusted(0, 0, 0, label), i);
        }
        if (nhui_colour_screen())
            paintColour(p, QRectF(body.left(), body.top() + ((previews.size() + 2) / 3) * 96 * s() + 2 * s(), body.width(), 120 * s()));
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

    void paintColour(QPainter &p, const QRectF &area) {
        p.setPen(QPen(QColor(185, 185, 185), 1));
        p.drawLine(QPointF(area.left(), area.top() - 6 * s()), QPointF(area.right(), area.top() - 6 * s()));
        const QJsonObject o = ed->widgetAt(ed->sel);
        const QString cur = o.value(QStringLiteral("color")).toString().toLower();
        const bool card = o.value(QStringLiteral("color_on")).toString() == QLatin1String("card");
        const QStringList names = colourNames();
        const qreal cell = area.width() / names.size(), d = qMin(cell - 14 * s(), 38 * s());
        const qreal cy = area.top() + 26 * s();
        for (int i = 0; i < names.size(); i++) {
            const QPointF c(area.left() + (i + 0.5) * cell, cy);
            const bool on = cur == names[i] || (i == 0 && !nhui_named_colour(cur).isValid());
            p.setPen(QPen(Qt::black, 1.5 * s()));
            if (i == 0) {
                // None: white, crossed.
                p.setBrush(Qt::white);
                p.drawEllipse(c, d / 2, d / 2);
                p.drawLine(c + QPointF(-d / 3, d / 3), c + QPointF(d / 3, -d / 3));
            } else {
                const QColor col = nhui_named_colour(names[i]);
                p.setBrush(col);
                p.drawEllipse(c, d / 2, d / 2);
                if (i == 1) {
                    // The accent follows the Look sheet's choice: marked "A".
                    p.setPen(0.299 * col.red() + 0.587 * col.green() + 0.114 * col.blue() > 165 ? QColor(Qt::black) : QColor(Qt::white));
                    p.setFont(nhui_ui_font(15 * s(), true));
                    p.drawText(QRectF(c.x() - d / 2, c.y() - d / 2, d, d), Qt::AlignCenter, QStringLiteral("A"));
                }
            }
            if (on) {
                p.setPen(QPen(Qt::black, 3 * s()));
                p.setBrush(Qt::NoBrush);
                p.drawEllipse(c, d / 2 + 5 * s(), d / 2 + 5 * s());
            }
            hit(QRectF(c.x() - cell / 2, area.top(), cell, 52 * s()), 300 + i);
        }

        // Marks | Card, greyed while there is no colour.
        const bool have = nhui_named_colour(cur).isValid();
        const qreal bh = 44 * s();
        const QRectF tr(area.left(), area.top() + 62 * s(), area.width(), bh);
        QPainterPath clip;
        clip.addRoundedRect(tr, bh / 2, bh / 2);
        p.save();
        p.setClipPath(clip);
        p.fillRect(tr, Qt::white);
        const QString labels[2] = { QStringLiteral("Colour the marks"), QStringLiteral("Colour the card") };
        for (int i = 0; i < 2; i++) {
            const QRectF seg(tr.left() + i * tr.width() / 2, tr.top(), tr.width() / 2, bh);
            const bool on = have && (i == 1) == card;
            if (on) p.fillRect(seg, Qt::black);
            p.setPen(on ? QColor(Qt::white) : have ? QColor(Qt::black) : QColor(170, 170, 170));
            p.setFont(nhui_ui_font(13 * s(), on));
            p.drawText(seg, Qt::AlignCenter, labels[i]);
            if (have) hit(seg, 400 + i);
        }
        p.restore();
        p.setPen(QPen(have ? QColor(Qt::black) : QColor(170, 170, 170), 2 * s()));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(tr.adjusted(s(), s(), -s(), -s()), bh / 2, bh / 2);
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
