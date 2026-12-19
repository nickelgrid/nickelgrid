// The Add sheet (live previews of every widget) and the Style sheet.

#include "common.h"

// Add: every widget, as it would look, by group.
class NHUIAddSheet : public NHUISheet {
public:
    NHUIAddSheet(NHUIEditor *ed, const QPoint &hint) : NHUISheet(ed, 500), hint(hint) { setGroup(NHUI_READING); }

protected:
    void setGroup(int g) {
        group = g;
        items.clear();
        NHUIData data;
        NHUIGrid *grid = ed->home->grid();
        for (const NHUIKind &k : nhui_kinds) {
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
            const QString name = QString::fromUtf8(nhui_group_names[g]);
            const qreal w = QFontMetrics(nhui_ui_font(13 * s(), true)).horizontalAdvance(name) + 28 * s();
            const QRectF chip(x, r.top() + 5 * s(), w, 34 * s());
            nhui_button(p, chip, name, g == group, s() * 13 / 14.0);
            hit(chip, 1000 + g);
            x += w + 8 * s();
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
        for (int i = 0; i < items.size(); i++) {
            const QRectF cell(body.left() + (i % 3) * (cw + gap), body.top() + (i / 3) * (ch + label + gap), cw, ch);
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
    int group = NHUI_READING;
    QPoint hint;
};

// Style: the selected widget in each look.
class NHUIStyleSheet : public NHUISheet {
public:
    explicit NHUIStyleSheet(NHUIEditor *ed) : NHUISheet(ed, 268 + variantRows(ed) * 96) { render(); }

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
    }

    void tapped(int id) override {
        if (ed->sel < 0) return;
        QJsonObject o = ed->widgetAt(ed->sel);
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
