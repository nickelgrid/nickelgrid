// The Look sheet: text size, accent colour and status bar parts.

#include "common.h"

#include <QRegularExpression>

// Look: text size, accent colour and which status bar parts show. These
// apply at once and everywhere, like the wallpaper.
class NHUILookSheet : public NHUISheet {
public:
    explicit NHUILookSheet(NHUIEditor *ed) : NHUISheet(ed, fullHeight()) {}

protected:
    static int textSize(int i) { static const int pct[] = { 100, 115, 130, 150 }; return pct[i]; }
    static constexpr qreal CaptionH = 34, SwatchRowH = 52;
    enum { PerRow = 8 };
    static int statusCols() { return nhui_accessibility_scale() > 1.15 ? 3 : 4; }

    // Two rows of swatches; the last is any colour, typed as #rrggbb. None on
    // black-and-white screens, where every accent is a grey.
    static int swatchRows() { return (nhui_accent_count + 1 + PerRow - 1) / PerRow; }

    static qreal fullHeight() {
        return HeadH + 2 * RowH + (nhui_colour_screen() ? CaptionH + swatchRows() * SwatchRowH + 8 : 0)
             + CaptionH + ((nhui_status_item_count + statusCols() - 1) / statusCols()) * CheckH + 16;
    }

    QString title() const override { return nhui_tr("Look"); }

    // Kobo's own mix of its two, or one font for everything.
    static QStringList fontValues() { return QStringList{ QString() } + nhui_font_choices(); }
    static QStringList fontLabels() { return QStringList{ nhui_tr("Automatic") } + nhui_font_choices(); }
    QRectF fontAnchor;

    void paintBody(QPainter &p, const QRectF &body) override {
        // Text size: the same letters, larger.
        const QRectF row = rowAt(body, body.top());
        const int pct = nhui_text_pct();
        QStringList labels;
        QList<QFont> fonts;
        int cur = -1;
        for (int i = 0; i < 4; i++) {
            labels << QStringLiteral("Aa");
            fonts << nhui_serif_font((13 + 3 * i) * s());
            if (pct == textSize(i)) cur = i;
        }
        buttonRow(p, row, nhui_tr("Text size"), labels, cur, 100, true, fonts);
        rowLine(p, row);
        const QRectF frow = rowAt(body, row.bottom());
        const QString font = nhui_look_font();
        fontAnchor = dropRow(p, frow, nhui_tr("Font"), font.isEmpty() ? nhui_tr("Automatic") : fontLabel(font), 150, font);
        rowLine(p, frow);
        qreal y = frow.bottom();

        if (nhui_colour_screen()) {
            rowLabel(p, QRectF(body.left(), y + 4 * s(), body.width(), (CaptionH - 4) * s()), nhui_tr("Accent colour"));
            y += CaptionH * s();
            const int n = nhui_accent_count + 1;
            const qreal cell = body.width() / PerRow, d = qMin(cell - 14 * s(), 36 * s()), rowH = SwatchRowH * s();
            const QString name = nhui_accent_name();
            bool matched = false;
            for (int i = 0; i < nhui_accent_count; i++)
                matched |= name == QLatin1String(nhui_accents[i].name);
            for (int i = 0; i < n; i++) {
                const QPointF c(body.left() + (i % PerRow + 0.5) * cell, y + (i / PerRow + 0.5) * rowH);
                const bool custom = i == nhui_accent_count;
                const bool on = custom ? !matched : name == QLatin1String(nhui_accents[i].name);
                // The typed colour once there is one, else a "#" to type one.
                nhui_swatch(p, c, d, !custom ? QColor(QLatin1String(nhui_accents[i].hex)) : on ? nhui_accent() : QColor(Qt::white), on, s());
                if (custom && !on) {
                    p.setPen(Qt::black);
                    p.setFont(nhui_ui_font(16 * s()));
                    p.drawText(QRectF(c.x() - d / 2, c.y() - d / 2, d, d), Qt::AlignCenter, QStringLiteral("#"));
                }
                hit(QRectF(c.x() - cell / 2, c.y() - rowH / 2, cell, rowH), 200 + i);
            }
            y += swatchRows() * rowH + 8 * s();
            nhui_hline(p, body.left(), body.right(), y - 1);
        }

        // Status bar: the parts that show there.
        rowLabel(p, QRectF(body.left(), y + 4 * s(), body.width(), (CaptionH - 4) * s()), nhui_tr("Status bar"));
        y += CaptionH * s();
        const QStringList hidden = nhui_status_hidden();
        QStringList names;
        QList<bool> shown;
        for (int i = 0; i < nhui_status_item_count; i++) {
            names << nhui_tr(nhui_status_items[i].label);
            shown << !hidden.contains(QLatin1String(nhui_status_items[i].name));
        }
        checkGrid(p, body, y, statusCols(), names, shown, 300);
    }

    void tapped(int id) override {
        if (id >= 100 && id < 104) {
            nhui_config_set(QStringLiteral("look"), QStringLiteral("text_size"), QString::number(textSize(id - 100)));
            nhui_look_reload();
            ed->rebuild(ed->home->doc());
        } else if (id == 150) {
            openMenu(id, fontAnchor, fontLabels(), fontValues().indexOf(nhui_look_font()), [this](int i) {
                nhui_config_set(QStringLiteral("look"), QStringLiteral("font"), fontValues()[i]);
                nhui_look_reload();
                ed->rebuild(ed->home->doc());
                ed->updateUi();
                update();
            }, fontValues());
            return;
        } else if (id >= 200 && id < 200 + nhui_accent_count && nhui_colour_screen()) {
            nhui_config_set(QStringLiteral("look"), QStringLiteral("accent"), QLatin1String(nhui_accents[id - 200].name));
            nhui_look_reload();
            ed->rebuild(ed->home->doc());
        } else if (id == 200 + nhui_accent_count && nhui_colour_screen()) {
            // Any colour, typed in Nickel's dialog: #rrggbb, the # optional.
            QPointer<NHUIEditor> edp = ed;
            QPointer<NHUISheet> self = this;
            const QString cur = nhui_accent_name().startsWith(QLatin1Char('#')) ? nhui_accent_name() : QString();
            nhui_nickel_text(ed, nhui_tr("Accent colour"), cur, nhui_tr("#rrggbb, like #2a7f62"),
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
};

NHUISheet *nhui_new_look_sheet(NHUIEditor *ed) { return new NHUILookSheet(ed); }
