// The Look sheet: text size, accent colour and status bar parts.

#include "common.h"

#include <QRegularExpression>

// Look: text size, accent colour and which status bar parts show. These
// apply at once and everywhere, like the wallpaper.
class NHUILookSheet : public NHUISheet {
public:
    explicit NHUILookSheet(NHUIEditor *ed) : NHUISheet(ed, nhui_colour_screen() ? 452 : 296) {
        // Nickel's own icons, as they look in the status bar.
        for (int i = 0; i < nhui_status_item_count; i++) {
            const QLatin1String name(nhui_status_items[i].widget);
            QPixmap pm;
            QString text;
            for (QWidget *w : ed->window()->findChildren<QWidget*>(name)) {
                const QWidget *par = w->parentWidget();
                if (!par || (par->objectName() != QLatin1String("iconContainer")
                             && par->objectName() != QLatin1String("statusbarContainer")))
                    continue;
                if (QLabel *l = qobject_cast<QLabel*>(w)) text = l->text();
                if (!w->size().isEmpty()) pm = w->grab();
                break;
            }
            icons.append(pm);
            texts.append(text);
        }
    }

protected:
    static constexpr int TextSizes[4] = { 100, 115, 130, 150 };

    // The box around a picture's dark or opaque pixels, with a little room.
    static QRect inkBounds(const QPixmap &pm) {
        const QImage img = pm.toImage().convertToFormat(QImage::Format_ARGB32);
        int l = img.width(), t = img.height(), r = -1, b = -1;
        for (int y = 0; y < img.height(); y++) {
            const QRgb *line = reinterpret_cast<const QRgb*>(img.constScanLine(y));
            for (int x = 0; x < img.width(); x++) {
                const QRgb c = line[x];
                if (qAlpha(c) < 40 || qGray(c) > 200) continue;
                l = qMin(l, x); r = qMax(r, x); t = qMin(t, y); b = qMax(b, y);
            }
        }
        if (r < 0) return pm.rect();
        const int pad = 2;
        return QRect(QPoint(l - pad, t - pad), QPoint(r + pad, b + pad)).intersected(pm.rect());
    }

    void caption(QPainter &p, qreal &y, const QRectF &body, const QString &t) {
        p.setPen(QColor(90, 90, 96));
        p.setFont(nhui_ui_font(13 * s()));
        p.drawText(QRectF(body.left(), y, body.width(), 20 * s()), Qt::AlignLeft | Qt::AlignVCenter, t);
        y += 26 * s();
    }

    void paintBody(QPainter &p, const QRectF &body) override {
        qreal y = body.top() - 6 * s();

        // Text size: the same letters, larger.
        caption(p, y, body, QStringLiteral("Text size"));
        const qreal bh = 50 * s();
        const QRectF tr(body.left(), y, body.width(), bh);
        QPainterPath clip;
        clip.addRoundedRect(tr, bh / 2, bh / 2);
        const int pct = nhui_text_pct();
        p.save();
        p.setClipPath(clip);
        p.fillRect(tr, Qt::white);
        for (int i = 0; i < 4; i++) {
            const QRectF seg(tr.left() + i * tr.width() / 4, y, tr.width() / 4, bh);
            const bool on = pct == TextSizes[i];
            if (on) p.fillRect(seg, Qt::black);
            else if (i > 0 && pct != TextSizes[i - 1]) p.fillRect(QRectF(seg.left() - s(), y, 2 * s(), bh), Qt::black);
            p.setPen(on ? Qt::white : Qt::black);
            p.setFont(nhui_ui_font((13 + 3.5 * i) * s(), on));
            p.drawText(seg, Qt::AlignCenter, QStringLiteral("Aa"));
            hit(seg, 100 + i);
        }
        p.restore();
        p.setPen(QPen(Qt::black, 2 * s()));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(tr.adjusted(s(), s(), -s(), -s()), bh / 2, bh / 2);
        y += bh + 22 * s();

        // Accent: two rows of swatches; the last is any colour, typed as #rrggbb.
        // None on black-and-white screens, where every accent is a grey.
        if (nhui_colour_screen()) {
            caption(p, y, body, QStringLiteral("Accent"));
            const int perRow = 8, n = nhui_accent_count + 1;
            const qreal cell = body.width() / perRow, d = qMin(cell - 14 * s(), 42 * s()), rowH = 56 * s();
            const QString cur = nhui_accent_name();
            bool matched = false;
            for (int i = 0; i < nhui_accent_count; i++)
                matched |= cur == QLatin1String(nhui_accents[i].name);
            for (int i = 0; i < n; i++) {
                const QPointF c(body.left() + (i % perRow + 0.5) * cell, y + (i / perRow) * rowH + 28 * s());
                const bool custom = i == nhui_accent_count;
                const bool on = custom ? !matched : cur == QLatin1String(nhui_accents[i].name);
                p.setPen(QPen(Qt::black, 1.5 * s()));
                if (custom) {
                    // The typed colour once there is one, else a "#" to type one.
                    p.setBrush(on ? nhui_accent() : QColor(Qt::white));
                    p.drawEllipse(c, d / 2, d / 2);
                    if (!on) {
                        p.setFont(nhui_ui_font(17 * s(), true));
                        p.drawText(QRectF(c.x() - d / 2, c.y() - d / 2, d, d), Qt::AlignCenter, QStringLiteral("#"));
                    }
                } else {
                    p.setBrush(QColor(QLatin1String(nhui_accents[i].hex)));
                    p.drawEllipse(c, d / 2, d / 2);
                }
                if (on) {
                    p.setPen(QPen(Qt::black, 3 * s()));
                    p.setBrush(Qt::NoBrush);
                    p.drawEllipse(c, d / 2 + 6 * s(), d / 2 + 6 * s());
                }
                hit(QRectF(c.x() - cell / 2, c.y() - rowH / 2, cell, rowH), 200 + i);
            }
            y += ((n + perRow - 1) / perRow) * rowH + 18 * s();
        }

        // Status bar: each part as it looks there, crossed out when hidden.
        caption(p, y, body, QStringLiteral("Status bar"));
        const QStringList hidden = nhui_status_hidden();
        const int m = nhui_status_item_count;
        const qreal gap = 8 * s(), cw = (body.width() - gap * (m - 1)) / m, ch = 74 * s();
        for (int i = 0; i < m; i++) {
            const QRectF r(body.left() + i * (cw + gap), y, cw, ch);
            const bool shown = !hidden.contains(QLatin1String(nhui_status_items[i].name));
            p.setPen(QPen(Qt::black, (shown ? 2 : 1.2) * s(), shown ? Qt::SolidLine : Qt::DashLine));
            p.setBrush(Qt::white);
            p.drawRoundedRect(r.adjusted(s(), s(), -s(), -s()), 10 * s(), 10 * s());
            const QRectF ir(r.left() + 6 * s(), r.top() + 6 * s(), r.width() - 12 * s(), ch * 0.52);
            p.save();
            p.setOpacity(shown ? 1.0 : 0.3);
            if (i == 0) {
                p.setPen(Qt::black);
                const QString t = texts[0].isEmpty() ? QStringLiteral("9:41") : texts[0].left(8);
                qreal px = 15 * s();
                while (px > 8 * s() && QFontMetrics(nhui_ui_font(px, true)).horizontalAdvance(t) > ir.width()) px -= 0.5 * s();
                p.setFont(nhui_ui_font(px, true));
                p.drawText(ir, Qt::AlignCenter, t);
            } else if (!icons[i].isNull()) {
                // Only the drawn part of the icon, centred.
                const QPixmap &pm = icons[i];
                const QRect src = inkBounds(pm);
                QSizeF sz = src.size();
                sz.scale(QSizeF(ir.width() * 0.6, ir.height() * 0.7), Qt::KeepAspectRatio);
                p.setRenderHint(QPainter::SmoothPixmapTransform);
                p.drawPixmap(QRectF(ir.center().x() - sz.width() / 2, ir.center().y() - sz.height() / 2,
                                    sz.width(), sz.height()), pm, QRectF(src));
            }
            p.restore();
            if (!shown) {
                p.setPen(QPen(Qt::black, 2 * s(), Qt::SolidLine, Qt::RoundCap));
                p.drawLine(QPointF(ir.center().x() - 13 * s(), ir.center().y() + 13 * s()),
                           QPointF(ir.center().x() + 13 * s(), ir.center().y() - 13 * s()));
            }
            p.setPen(shown ? QColor(Qt::black) : QColor(120, 120, 120));
            p.setFont(nhui_ui_font(11 * s(), shown));
            p.drawText(QRectF(r.left(), r.bottom() - 26 * s(), r.width(), 20 * s()), Qt::AlignCenter,
                       QFontMetrics(p.font()).elidedText(QLatin1String(nhui_status_items[i].label), Qt::ElideRight, int(r.width() - 4 * s())));
            hit(r, 300 + i);
        }
    }

    void tapped(int id) override {
        if (id >= 100 && id < 104) {
            nhui_config_set(QStringLiteral("look"), QStringLiteral("text_size"), QString::number(TextSizes[id - 100]));
            nhui_look_reload();
            ed->rebuild(ed->home->doc());
        } else if (id >= 200 && id < 200 + nhui_accent_count && nhui_colour_screen()) {
            nhui_config_set(QStringLiteral("look"), QStringLiteral("accent"), QLatin1String(nhui_accents[id - 200].name));
            nhui_look_reload();
            ed->rebuild(ed->home->doc());
        } else if (id == 200 + nhui_accent_count && nhui_colour_screen()) {
            // Any colour, typed in Nickel's dialog: #rrggbb, the # optional.
            QPointer<NHUIEditor> edp = ed;
            QPointer<NHUISheet> self = this;
            const QString cur = nhui_accent_name().startsWith(QLatin1Char('#')) ? nhui_accent_name() : QString();
            nhui_nickel_text(ed, QStringLiteral("Accent colour"), cur, QStringLiteral("#rrggbb, like #2a7f62"),
                             [edp, self](const QString &text) {
                QString t = text.trimmed().toLower();
                if (!t.startsWith(QLatin1Char('#'))) t.prepend(QLatin1Char('#'));
                static const QRegularExpression hex(QStringLiteral("^#[0-9a-f]{6}$"));
                if (!edp || !hex.match(t).hasMatch()) {
                    nh_log("editor: '%s' is not a colour", qPrintable(text));
                    return;
                }
                nhui_config_set(QStringLiteral("look"), QStringLiteral("accent"), t);
                nhui_look_reload();
                edp->rebuild(edp->home->doc());
                edp->updateUi();
                if (self) self->update();
            });
            return;
        } else if (id >= 300 && id < 300 + nhui_status_item_count) {
            QStringList hidden = nhui_status_hidden();
            const QString name = QLatin1String(nhui_status_items[id - 300].name);
            if (hidden.contains(name)) hidden.removeAll(name);
            else hidden.append(name);
            QStringList ordered;
            for (int i = 0; i < nhui_status_item_count; i++)
                if (hidden.contains(QLatin1String(nhui_status_items[i].name))) ordered << QLatin1String(nhui_status_items[i].name);
            nhui_config_set(QStringLiteral("statusbar"), QStringLiteral("hide"), ordered.join(QLatin1Char(',')));
            nhui_look_reload();
        } else {
            return;
        }
        ed->updateUi();
    }

private:
    QList<QPixmap> icons;
    QStringList texts;
};

NHUISheet *nhui_new_look_sheet(NHUIEditor *ed) { return new NHUILookSheet(ed); }
