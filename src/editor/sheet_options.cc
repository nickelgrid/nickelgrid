// The Options sheet: each widget's choices, as rows of buttons, switches, tick
// boxes, drop-down lists, steppers and text fields.

#include "common.h"

#include <algorithm>

// Options: the selected widget's choices.
class NHUIOptionsSheet : public NHUISheet {
public:
    explicit NHUIOptionsSheet(NHUIEditor *ed) : NHUISheet(ed, HeadH) { fillRows(); }

protected:
    // The widget's own rows, then Advanced and what it opens. A widget with
    // nothing but advanced rows just shows them.
    void fillRows() {
        rows.clear();
        const QString type = ed->typeAt(ed->sel);
        bool own = false, more = false;
        bool picks = false;
        for (const NHUIOptSpec &spec : nhui_all_opts())
            if (type == QLatin1String(spec.type)) {
                (spec.advanced ? more : own) = true;
                picks |= spec.kind == NHUI_OPT_SOURCE;
            }
        const QJsonObject now = ed->widgetAt(ed->sel);
        const bool folds = own && more;
        // Current read as nothing but the cover: only where it goes.
        const bool justCover = type == QLatin1String("current")
            && now.value(QStringLiteral("variant")).toString() == QLatin1String("cover");
        for (const NHUIOptSpec &spec : nhui_all_opts()) {
            if (type != QLatin1String(spec.type) || spec.advanced) continue;
            if (picks && qstrcmp(spec.key, "status") == 0 && !now.contains(QStringLiteral("collection"))) continue;
            if (type == QLatin1String("current") && qstrcmp(spec.key, "description") == 0
                && !now.value(QStringLiteral("variant")).toString().isEmpty()) continue; // only the card has room
            if (justCover) continue;
            addRow(type, spec);
        }
        if (folds && !justCover) {
            static const NHUIOptSpec fold = { "", "", NHUI_OPT_MORE, "", "", 0, 0, 0, nullptr, false };
            rows.append(Row{ &fold, {} });
        }
        if (!folds || unfolded || justCover)
            for (const NHUIOptSpec &spec : nhui_all_opts())
                if (type == QLatin1String(spec.type) && spec.advanced
                    && !(justCover && qstrcmp(spec.key, "align") != 0)) addRow(type, spec);
        setHeight(formHeight());
    }

    void addRow(const QString &type, const NHUIOptSpec &spec) {
        {
            Row row{ &spec, spec.kind == NHUI_OPT_STEPPER || spec.kind == NHUI_OPT_PAPER ? QList<NHUIChoice>() : nhui_choices(spec.choices) };
            if (type == QLatin1String("actions") && QLatin1String(spec.key) == QLatin1String("actions")) {
                // KOReader when it is installed, and the config's own buttons.
                for (const auto &x : nhui_action_extras())
                    row.choices.append({ x.first, x.second });
            } else if (spec.kind == NHUI_OPT_SOURCE) {
                NHUIData data;
                QStringList names;
                for (const NHUICollection &c : data.collections(1000, 0)) names << c.name;
                std::sort(names.begin(), names.end(), [](const QString &a, const QString &b) { return a.localeAwareCompare(b) < 0; });
                for (const QString &n : names)
                    row.choices.append({ QStringLiteral("collection:") + n, n });
            } else if (spec.kind == NHUI_OPT_IMAGE) {
                for (const QString &f : nhui_images()) {
                    if (f.startsWith(QLatin1String("wallpaper"))) continue;
                    row.choices.append({ f, f });
                    if (!thumbs.contains(f))
                        thumbs.insert(f, QPixmap::fromImage(nhui_thumb(f, QSize(qRound(80 * s()), qRound(80 * s())))));
                }
            } else if (spec.kind == NHUI_OPT_FONT) {
                for (const QString &f : nhui_font_choices()) row.choices.append({ f, f });
            }
            rows.append(row);
        }
    }

    struct Row {
        const NHUIOptSpec *spec;
        QList<NHUIChoice> choices;
        QStringList labels() const { QStringList l; for (const NHUIChoice &c : choices) l << c.label; return l; }
        // Just on and off, with no "Auto".
        bool isSwitch() const { return spec->kind == NHUI_OPT_BOOL && choices.size() == 2; }
    };
    static constexpr qreal CaptionH = 34, ImageH = 104;
    enum { TickCols = 3 };

    qreal rowHeight(const Row &row) const {
        if (row.spec->kind == NHUI_OPT_MULTI) return CaptionH + ((row.choices.size() + TickCols - 1) / TickCols) * CheckH + 6;
        return row.spec->kind == NHUI_OPT_IMAGE ? ImageH : RowH;
    }

    qreal formHeight() const {
        qreal h = HeadH + 8;
        for (const Row &row : rows) h += rowHeight(row);
        return h;
    }

    // The widget these are for.
    QString title() const override {
        const NHUIKind *k = nhui_kind(ed->typeAt(ed->sel));
        return k ? nhui_tr(k->label) : nhui_tr("Options");
    }

    // The value as the buttons see it.
    QString value(const NHUIOptSpec &spec) const {
        const QJsonObject o = ed->widgetAt(ed->sel);
        const QString key = QLatin1String(spec.key);
        switch (spec.kind) {
        case NHUI_OPT_CLOCK: {
            const bool t = o.value(QStringLiteral("time")).toBool(true), d = o.value(QStringLiteral("date")).toBool(true);
            return t && d ? QStringLiteral("both") : t ? QStringLiteral("time") : QStringLiteral("date");
        }
        case NHUI_OPT_SOURCE:
            if (o.contains(QStringLiteral("collection")))
                return QStringLiteral("collection:") + o.value(QStringLiteral("collection")).toString();
            return o.value(key).toString(QLatin1String(spec.def));
        case NHUI_OPT_BOOL:
            return o.contains(key) ? (o.value(key).toBool() ? QStringLiteral("true") : QStringLiteral("false"))
                                   : QLatin1String(spec.def);
        case NHUI_OPT_INTCHOICE:
        case NHUI_OPT_STEPPER:
            return o.contains(key) ? QString::number(o.value(key).toInt()) : QLatin1String(spec.def);
        case NHUI_OPT_PAPER:
            return QString::number(nhui_paper_books(QDate(QDate::currentDate().year(), 1, 1)));
        case NHUI_OPT_MULTI: {
            if (!o.contains(key)) return QLatin1String(spec.def);
            QStringList l;
            for (const QJsonValue &v : o.value(key).toArray()) l << v.toString();
            return l.join(QLatin1Char(','));
        }
        case NHUI_OPT_FONT: // a label may still have the older "serif": false
            if (!o.contains(key) && !o.value(QStringLiteral("serif")).toBool(true)) return QStringLiteral("sans");
            return o.value(key).toString();
        default:
            return o.value(key).toString(QLatin1String(spec.def));
        }
    }

    void set(const NHUIOptSpec &spec, const QString &v) {
        QJsonObject o = ed->widgetAt(ed->sel);
        const QString key = QLatin1String(spec.key);
        switch (spec.kind) {
        case NHUI_OPT_CLOCK:
            o[QStringLiteral("time")] = v != QLatin1String("date");
            o[QStringLiteral("date")] = v != QLatin1String("time");
            break;
        case NHUI_OPT_SOURCE:
            if (v.startsWith(QLatin1String("collection:"))) {
                o[key] = QStringLiteral("collection");
                o[QStringLiteral("collection")] = v.mid(11);
            } else {
                o[key] = v;
                o.remove(QStringLiteral("collection"));
                o.remove(QStringLiteral("status"));
            }
            if (o.value(QStringLiteral("type")).toString() == QLatin1String("shelf"))
                o.remove(QStringLiteral("title")); // the heading follows the source
            break;
        case NHUI_OPT_BOOL:
            if (v.isEmpty()) o.remove(key); else o[key] = v == QLatin1String("true");
            break;
        case NHUI_OPT_INTCHOICE:
        case NHUI_OPT_STEPPER:
            // Nothing chosen, or a stepper at its "Auto".
            if (v.isEmpty() || (spec.kind == NHUI_OPT_STEPPER && spec.min == 0 && spec.advanced && v == QLatin1String("0"))) o.remove(key);
            else o[key] = v.toInt();
            break;
        case NHUI_OPT_FONT:
            o.remove(QStringLiteral("serif"));
            if (v.isEmpty()) o.remove(key); else o[key] = v;
            break;
        case NHUI_OPT_MULTI: {
            QJsonArray a;
            for (const QString &x : v.split(QLatin1Char(','), Qt::SkipEmptyParts)) a.append(x);
            o[key] = a;
            break;
        }
        default:
            if (v.isEmpty()) o.remove(key); else o[key] = v;
            break;
        }
        ed->setWidget(ed->sel, o);
        if (spec.kind == NHUI_OPT_SOURCE) fillRows(); // a collection has a status row
        update();
    }

    // A text option as Nickel's text field: its text, or what it falls back
    // to in grey.
    void paintField(QPainter &p, const QRectF &r, const NHUIOptSpec &spec, bool typingHere) {
        const QJsonObject o = ed->widgetAt(ed->sel);
        const QString key = QLatin1String(spec.key);
        const bool heading = key == QLatin1String("title");
        const int b = typingHere ? qMax(2, qRound(1.5 * s())) : 1;
        p.fillRect(r.toAlignedRect(), Qt::black);
        p.fillRect(r.toAlignedRect().adjusted(b, b, -b, -b), Qt::white);
        QString text = typingHere ? buf : o.contains(key) ? o.value(key).toString() : heading ? QString() : QLatin1String(spec.def);
        const bool grey = text.isEmpty() && !typingHere;
        if (grey) text = !heading ? nhui_tr(spec.choices) : o.contains(key) ? nhui_tr("None") : nhui_tr("Automatic");
        QRectF tr = r.adjusted(11 * s(), 0, -11 * s(), 0);
        if (typingHere && heading) {
            // "None": no heading at all.
            const QRectF none(r.right() - 76 * s(), r.top() + 4 * s(), 72 * s(), r.height() - 8 * s());
            nhui_button(p, none, nhui_tr("None"), false, s());
            hit(none, KeyNone);
            tr.setRight(none.left() - 8 * s());
        }
        const QFont f = nhui_serif_font(14.5 * s());
        p.setFont(f);
        p.setPen(grey ? NHUI_DIM : QColor(Qt::black));
        const QFontMetrics fm(f);
        const QString shown = typingHere ? fm.elidedText(text, Qt::ElideLeft, int(tr.width() - 6 * s()))
                                         : fm.elidedText(text, Qt::ElideRight, int(tr.width()));
        p.drawText(tr, Qt::AlignVCenter | Qt::AlignLeft, shown);
        if (typingHere) {
            const qreal cx = tr.left() + fm.horizontalAdvance(shown) + 2 * s();
            p.fillRect(QRectF(cx, r.center().y() - 10 * s(), qMax<qreal>(1, s()), 20 * s()), Qt::black);
        }
        fieldRect = r;
    }

    // The keyboard: letters, or numbers and symbols; shift capitalises the
    // next letter, and is on at the start of an empty field.
    void paintKeyboard(QPainter &p, const QRectF &full) {
        const QRectF body = full.adjusted(0, 14 * s(), 0, 0);
        const Row &row = rows[typing];
        const qreal bh = 44 * s();
        paintField(p, QRectF(body.left(), body.top() - 4 * s(), body.width(), bh), *row.spec, true);
        keys.clear();
        const qreal gap = 7 * s(), top = body.top() + bh + 16 * s();
        const qreal kw = (body.width() - 9 * gap) / 10, kh = 50 * s();
        const QStringList letters = symbols
            ? QStringList{ QStringLiteral("1234567890"), QStringLiteral("-/:;()&@\"'"), QStringLiteral(".,?!#%+") }
            : QStringList{ QStringLiteral("qwertyuiop"), QStringLiteral("asdfghjkl"), QStringLiteral("zxcvbnm") };
        auto key = [&](const QRectF &r, const QString &label, int id, bool dark) {
            p.setPen(QPen(Qt::black, s()));
            p.setBrush(dark ? QColor(Qt::black) : QColor(Qt::white));
            p.drawRect(r);
            p.setPen(dark ? Qt::white : Qt::black);
            p.setFont(nhui_ui_font((label.size() > 1 ? 14 : 19) * s(), label.size() > 1));
            p.drawText(r, Qt::AlignCenter, label);
            hit(r, id);
        };
        for (int ri = 0; ri < 3; ri++) {
            const QString &chars = letters[ri];
            const qreal y = top + ri * (kh + gap);
            qreal x = body.left() + (10 - chars.size()) * (kw + gap) / 2;
            if (ri == 2) x = body.left() + 1.5 * kw + 1.5 * gap;
            for (const QChar c : chars) {
                const QString t = shift && !symbols ? QString(c.toUpper()) : QString(c);
                keys << t;
                key(QRectF(x, y, kw, kh), t, KeyChar + int(keys.size()) - 1, false);
                x += kw + gap;
            }
            if (ri == 2) {
                const qreal sw = 1.5 * kw + 0.5 * gap;
                const QRectF sh(body.left(), y, sw, kh), bs(body.right() - sw, y, sw, kh);
                if (!symbols) {
                    p.setPen(QPen(shift ? Qt::white : Qt::black, s()));
                    p.setBrush(shift ? QColor(Qt::black) : QColor(Qt::white));
                    p.drawRect(sh);
                    // An up arrow.
                    const QPointF c = sh.center();
                    QPolygonF arrow;
                    arrow << c + QPointF(0, -11 * s()) << c + QPointF(11 * s(), 1 * s()) << c + QPointF(5 * s(), 1 * s())
                          << c + QPointF(5 * s(), 10 * s()) << c + QPointF(-5 * s(), 10 * s()) << c + QPointF(-5 * s(), 1 * s())
                          << c + QPointF(-11 * s(), 1 * s());
                    p.setPen(QPen(shift ? Qt::white : Qt::black, 1.8 * s(), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
                    p.setBrush(Qt::NoBrush);
                    p.drawPolygon(arrow);
                    hit(sh, KeyShift);
                }
                p.setPen(QPen(Qt::black, s()));
                p.setBrush(Qt::white);
                p.drawRect(bs);
                // A back-delete tag with a cross.
                const QPointF c = bs.center();
                QPolygonF tag;
                tag << c + QPointF(-14 * s(), 0) << c + QPointF(-6 * s(), -9 * s()) << c + QPointF(13 * s(), -9 * s())
                    << c + QPointF(13 * s(), 9 * s()) << c + QPointF(-6 * s(), 9 * s());
                p.setPen(QPen(Qt::black, 1.8 * s(), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
                p.drawPolygon(tag);
                p.drawLine(c + QPointF(-1 * s(), -4 * s()), c + QPointF(7 * s(), 4 * s()));
                p.drawLine(c + QPointF(7 * s(), -4 * s()), c + QPointF(-1 * s(), 4 * s()));
                hit(bs, KeyBack);
            }
        }
        const qreal y = top + 3 * (kh + gap);
        const qreal mw = 2 * kw + gap, dw = 2.5 * kw + 1.5 * gap;
        key(QRectF(body.left(), y, mw, kh), symbols ? QStringLiteral("ABC") : QStringLiteral("123"), KeyMode, false);
        key(QRectF(body.left() + mw + gap, y, body.width() - mw - dw - 2 * gap, kh), QStringLiteral("space"), KeySpace, false);
        key(QRectF(body.right() - dw, y, dw, kh), nhui_tr("Done"), KeyDone, true);
    }

    // Types in Nickel's own dialog, with Nickel's keyboard. False when this
    // firmware lacks it; the sheet's own keyboard is used then.
    bool nickelInput(int ri) {
        const NHUIOptSpec &spec = *rows[ri].spec;
        const QString key = QLatin1String(spec.key);
        const bool heading = key == QLatin1String("title");
        const QJsonObject o = ed->widgetAt(ed->sel);
        const QString cur = o.contains(key) ? o.value(key).toString() : (heading ? QString() : QLatin1String(spec.def));
        QPointer<NHUIEditor> edp = ed;
        QPointer<NHUISheet> self = this;
        const int sel = ed->sel;
        return nhui_nickel_text(ed, nhui_opt_label(spec), cur,
                                heading ? nhui_tr("Empty for the automatic heading") : nhui_tr(spec.choices),
                                [edp, self, sel, key, heading](const QString &text) {
            if (!edp || sel < 0) return;
            QJsonObject w = edp->widgetAt(sel);
            const QString t = text.trimmed().left(60);
            if (t.isEmpty()) { if (heading) w.remove(key); }
            else w[key] = t;
            edp->setWidget(sel, w);
            if (self) self->update();
            nh_log("editor: typed %s in Nickel's dialog", qPrintable(key));
        });
    }

    void startTyping(int ri) {
        typing = ri;
        const NHUIOptSpec &spec = *rows[ri].spec;
        buf = ed->widgetAt(ed->sel).value(QLatin1String(spec.key)).toString();
        if (!ed->widgetAt(ed->sel).contains(QLatin1String(spec.key)) && QLatin1String(spec.key) != QLatin1String("title"))
            buf = QLatin1String(spec.def);
        shift = buf.isEmpty();
        symbols = false;
        setHeight(90 + 58 + 4 * 57 + 30);
    }

    void stopTyping() {
        typing = -1;
        setHeight(formHeight());
    }

    void typed(int id) {
        const NHUIOptSpec &spec = *rows[typing].spec;
        const QString key = QLatin1String(spec.key);
        if (id == KeyDone || id == KeyNone) {
            QJsonObject o = ed->widgetAt(ed->sel);
            if (id == KeyNone)                  o[key] = QString();           // no heading
            else if (buf.trimmed().isEmpty())   { if (key == QLatin1String("title")) o.remove(key); }
            else                                o[key] = buf.trimmed();
            stopTyping();
            ed->setWidget(ed->sel, o);
            return;
        }
        if (id == KeyShift) { shift = !shift; update(); return; }
        if (id == KeyMode)  { symbols = !symbols; update(); return; }
        if (id == KeyBack)  { buf.chop(1); if (buf.isEmpty()) shift = true; update(fieldRect.toAlignedRect()); return; }
        bool wasShift = shift;
        if (id == KeySpace) buf += QLatin1Char(' ');
        else if (id >= KeyChar && id - KeyChar < keys.size()) buf += keys[id - KeyChar];
        else return;
        if (buf.size() > 60) buf.truncate(60);
        shift = false;
        if (wasShift && !symbols) update(); // the letters change case
        else update(fieldRect.toAlignedRect());
    }

    void paintBody(QPainter &p, const QRectF &body) override {
        if (typing >= 0) {
            paintKeyboard(p, body);
            return;
        }
        qreal y = body.top();
        for (int ri = 0; ri < rows.size(); ri++) {
            const Row &row = rows[ri];
            const NHUIOptSpec &spec = *row.spec;
            const QString cur = value(spec), label = nhui_opt_label(spec);
            const int base = ri * 100;
            const QRectF r(body.left(), y, body.width(), rowHeight(row) * s());

            if (spec.kind == NHUI_OPT_MORE) {
                moreRow(p, r, unfolded, base);
            } else if (spec.kind == NHUI_OPT_STEPPER || spec.kind == NHUI_OPT_PAPER) {
                rowLabel(p, r, label);
                const int v = cur.toInt();
                const qreal bw = 44 * s(), tw = 130 * s();
                // The + lines up with the edge of the row.
                const QRectF plus(r.right() - bw + 6 * s(), r.top(), bw, r.height()), minus(plus.left() - tw - bw, r.top(), bw, r.height());
                nhui_icon_step(p, minus.center(), false, v > spec.min, s());
                nhui_icon_step(p, plus.center(), true, v < spec.max, s());
                p.setPen(Qt::black);
                p.setFont(nhui_serif_font(14.5 * s(), true));
                p.drawText(QRectF(minus.right(), r.top(), tw, r.height()), Qt::AlignCenter,
                           v == 0 && spec.advanced ? nhui_tr("Auto")
                                                   : nhui_trn(spec.choices, spec.choices, v));
                hit(minus, base + 98);
                hit(plus, base + 99);
            } else if (spec.kind == NHUI_OPT_MULTI) {
                rowLabel(p, QRectF(r.left(), y + 4 * s(), r.width(), (CaptionH - 4) * s()), label);
                const QStringList chosen = cur.split(QLatin1Char(','));
                QList<bool> on;
                for (const NHUIChoice &c : row.choices) on << chosen.contains(c.value);
                checkGrid(p, body, y + CaptionH * s(), TickCols, row.labels(), on, base);
            } else if (spec.kind == NHUI_OPT_TEXT) {
                rowLabel(p, r, label);
                const bool heading = QLatin1String(spec.key) == QLatin1String("title");
                const QRectF field(r.left() + 100 * s(), r.center().y() - 17.5 * s(), r.width() - (heading ? 160 : 100) * s(), 35 * s());
                paintField(p, field, spec, false);
                hit(field, base);
                if (heading) {
                    // Off: no heading at all; on again for the automatic one.
                    const QJsonObject o = ed->widgetAt(ed->sel);
                    const bool none = o.contains(QStringLiteral("title")) && o.value(QStringLiteral("title")).toString().isEmpty();
                    nhui_switch(p, QPointF(r.right() - 23.5 * s(), r.center().y()), !none, s());
                    hit(QRectF(field.right(), r.top(), r.right() - field.right(), r.height()), base + 1);
                }
            } else if (spec.kind == NHUI_OPT_IMAGE) {
                const qreal t = 80 * s(), top = y + 12 * s();
                for (int i = 0; i < row.choices.size() && i < 5; i++) {
                    const QRectF cell(body.left() + i * (t + 12 * s()), top, t, t);
                    nhui_backdrop(p, cell);
                    nhui_draw_fit(p, cell.adjusted(6 * s(), 6 * s(), -6 * s(), -6 * s()), thumbs.value(row.choices[i].value));
                    nhui_frame(p, cell, cur == row.choices[i].value, s());
                    hit(cell, base + i);
                }
                if (row.choices.isEmpty())
                    rowLabel(p, r, nhui_tr("Put images in .adds/nickelgrid"));
            } else if (row.isSwitch()) {
                switchRow(p, r, label, cur == QLatin1String("true"), base);
            } else {
                const int at = indexOf(row, cur);
                if (spec.kind == NHUI_OPT_FONT) {
                    anchors.insert(ri, dropRow(p, r, label, cur.isEmpty() ? row.choices[0].label : fontLabel(cur), base, cur));
                } else if (buttonsFit(row.labels(), label, r.width())) {
                    buttonRow(p, r, label, row.labels(), at, base);
                } else {
                    const QRectF a = dropRow(p, r, label, at >= 0 ? row.choices[at].label : cur.section(QLatin1Char(':'), -1), base);
                    anchors.insert(ri, a);
                }
            }
            if (ri + 1 < rows.size()) rowLine(p, r);
            y += r.height();
        }
    }

    static int indexOf(const Row &row, const QString &v) {
        for (int i = 0; i < row.choices.size(); i++)
            if (row.choices[i].value == v) return i;
        return -1;
    }

    void tapped(int id) override {
        if (ed->sel < 0 || id < 0) return;
        if (typing >= 0) {
            if (id >= KeyChar) typed(id);
            return;
        }
        const int ri = id / 100, ci = id % 100;
        if (ri >= rows.size()) return;
        const Row &row = rows[ri];
        const NHUIOptSpec &spec = *row.spec;
        if (spec.kind == NHUI_OPT_MORE) {
            unfolded = !unfolded;
            fillRows();
            return;
        }
        if (spec.kind == NHUI_OPT_TEXT) {
            if (ci == 1) {
                QJsonObject o = ed->widgetAt(ed->sel);
                const QString key = QLatin1String(spec.key);
                if (o.contains(key) && o.value(key).toString().isEmpty()) o.remove(key);
                else o[key] = QString();
                ed->setWidget(ed->sel, o);
                return;
            }
            if (!nickelInput(ri))
                startTyping(ri);
            return;
        }
        if (spec.kind == NHUI_OPT_PAPER) {
            // Not the widget's own, so it's saved at once and Undo leaves it be.
            if (ci == 99 ? value(spec).toInt() < spec.max && nhui_add_paper_book() : ci == 98 && nhui_drop_paper_book())
                ed->home->refresh(true);
            update();
            return;
        }
        if (spec.kind == NHUI_OPT_STEPPER) {
            const qint64 v = qint64(value(spec).toInt()) + (ci == 99 ? spec.step : -qint64(spec.step));
            set(spec, QString::number(qBound(qint64(spec.min), v, qint64(spec.max))));
            return;
        }
        if (row.isSwitch()) {
            set(spec, value(spec) == QLatin1String("true") ? QStringLiteral("false") : QStringLiteral("true"));
            return;
        }
        if (spec.kind != NHUI_OPT_MULTI && spec.kind != NHUI_OPT_IMAGE
            && (spec.kind == NHUI_OPT_FONT || !buttonsFit(row.labels(), nhui_opt_label(spec), width() - 44 * s()))) {
            QStringList fonts; // each name is drawn in its own
            if (spec.kind == NHUI_OPT_FONT)
                for (const NHUIChoice &c : row.choices) fonts << c.value;
            openMenu(id, anchors.value(ri), row.labels(), indexOf(row, value(spec)), [this, ri](int i) {
                set(*rows[ri].spec, rows[ri].choices[i].value); // only runs while the sheet is open
            }, fonts);
            return;
        }
        if (ci >= row.choices.size()) return;
        const QString v = row.choices[ci].value;
        if (spec.kind == NHUI_OPT_MULTI) {
            QStringList on = value(spec).split(QLatin1Char(','), Qt::SkipEmptyParts);
            if (on.contains(v)) { if (on.size() > 1) on.removeAll(v); }
            else on.append(v);
            // Keep the order the choices are listed in.
            QStringList ordered;
            for (const NHUIChoice &c : row.choices)
                if (on.contains(c.value)) ordered << c.value;
            set(spec, ordered.join(QLatin1Char(',')));
            return;
        }
        set(spec, v);
    }

private:
    enum { KeyChar = 10000, KeyShift = 20000, KeyBack, KeyMode, KeySpace, KeyDone, KeyNone };
    QList<Row> rows;
    bool unfolded = false; // Advanced
    QMap<QString, QPixmap> thumbs;
    int typing = -1;      // the row being typed in
    QString buf;
    bool shift = false, symbols = false;
    QStringList keys;     // the character keys, as last drawn
    QRectF fieldRect;
    QHash<int, QRectF> anchors; // where each drop-down was last drawn
};


NHUISheet *nhui_new_options_sheet(NHUIEditor *ed) { return new NHUIOptionsSheet(ed); }
