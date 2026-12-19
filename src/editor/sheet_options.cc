// The Options sheet: each widget's choices, as buttons, steppers and text fields.

#include "common.h"

// Options: the selected widget's choices.
class NHUIOptionsSheet : public NHUISheet {
public:
    explicit NHUIOptionsSheet(NHUIEditor *ed) : NHUISheet(ed, nhui_height(ed)) {
        const QString type = ed->typeAt(ed->sel);
        for (const NHUIOptSpec &spec : nhui_opts) {
            if (type != QLatin1String(spec.type)) continue;
            Row row{ &spec, spec.kind == NHUI_OPT_STEPPER ? QList<NHUIChoice>() : nhui_choices(spec.choices) };
            if (type == QLatin1String("actions") && QLatin1String(spec.key) == QLatin1String("actions")) {
                // KOReader when it is installed, and the config's own buttons.
                for (const auto &x : nhui_action_extras())
                    row.choices.append({ x.first, x.second });
            } else if (spec.kind == NHUI_OPT_SOURCE) {
                NHUIData data;
                if (data.isOpen())
                    for (const NHUICollection &c : data.collections(8, 0))
                        row.choices.append({ QStringLiteral("collection:") + c.name, c.name });
            } else if (spec.kind == NHUI_OPT_IMAGE) {
                for (const QString &f : nhui_images()) {
                    if (f.startsWith(QLatin1String("wallpaper"))) continue;
                    row.choices.append({ f, f });
                    thumbs.insert(f, QPixmap::fromImage(nhui_thumb(f, QSize(qRound(80 * s()), qRound(80 * s())))));
                }
            }
            rows.append(row);
        }
    }

    static qreal nhui_height(NHUIEditor *ed) {
        qreal h = 90;
        const QString type = ed->typeAt(ed->sel);
        for (const NHUIOptSpec &spec : nhui_opts) {
            if (type != QLatin1String(spec.type)) continue;
            h += spec.kind == NHUI_OPT_MULTI || spec.kind == NHUI_OPT_SOURCE ? 110
               : spec.kind == NHUI_OPT_IMAGE ? 104 : 58;
        }
        return h;
    }

protected:
    struct Row { const NHUIOptSpec *spec; QList<NHUIChoice> choices; };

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
        case NHUI_OPT_MULTI: {
            if (!o.contains(key)) return QLatin1String(spec.def);
            QStringList l;
            for (const QJsonValue &v : o.value(key).toArray()) l << v.toString();
            return l.join(QLatin1Char(','));
        }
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
            }
            if (o.value(QStringLiteral("type")).toString() == QLatin1String("shelf"))
                o.remove(QStringLiteral("title")); // the heading follows the source
            break;
        case NHUI_OPT_BOOL:
            if (v.isEmpty()) o.remove(key); else o[key] = v == QLatin1String("true");
            break;
        case NHUI_OPT_INTCHOICE:
        case NHUI_OPT_STEPPER:
            o[key] = v.toInt();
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
        update();
    }

    // A text option as a field: its text, or what it falls back to in grey.
    void paintField(QPainter &p, const QRectF &r, const NHUIOptSpec &spec, bool typingHere) {
        const QJsonObject o = ed->widgetAt(ed->sel);
        const QString key = QLatin1String(spec.key);
        const bool heading = key == QLatin1String("title");
        p.setPen(QPen(Qt::black, (typingHere ? 3 : 2) * s()));
        p.setBrush(Qt::white);
        p.drawRoundedRect(r.adjusted(s(), s(), -s(), -s()), 10 * s(), 10 * s());
        QString text;
        bool grey = false;
        if (typingHere) {
            text = buf;
        } else if (o.contains(key)) {
            text = o.value(key).toString();
            if (text.isEmpty()) { text = QStringLiteral("No heading"); grey = true; }
        } else {
            text = heading ? QStringLiteral("Heading: automatic") : QLatin1String(spec.def);
            grey = heading;
        }
        QRectF tr = r.adjusted(16 * s(), 0, -16 * s(), 0);
        if (typingHere && heading) {
            // "None": no heading at all.
            const QRectF none(r.right() - 84 * s(), r.top() + 6 * s(), 76 * s(), r.height() - 12 * s());
            nhui_button(p, none, QStringLiteral("None"), false, s() * 12 / 14.0);
            hit(none, KeyNone);
            tr.setRight(none.left() - 8 * s());
        } else if (!typingHere) {
            // A pencil says it can be typed in.
            const QPointF c(r.right() - 26 * s(), r.center().y());
            p.save();
            p.setPen(QPen(Qt::black, 1.8 * s(), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            QPainterPath pen;
            pen.moveTo(c + QPointF(-8 * s(), 8 * s()));
            pen.lineTo(c + QPointF(-6 * s(), 2 * s()));
            pen.lineTo(c + QPointF(4 * s(), -8 * s()));
            pen.lineTo(c + QPointF(8 * s(), -4 * s()));
            pen.lineTo(c + QPointF(-2 * s(), 6 * s()));
            pen.closeSubpath();
            p.drawPath(pen);
            p.restore();
            tr.setRight(r.right() - 44 * s());
        }
        QFont f = nhui_ui_font(16 * s());
        f.setItalic(grey);
        p.setFont(f);
        p.setPen(grey ? QColor(120, 120, 120) : QColor(Qt::black));
        const QFontMetrics fm(f);
        QString shown = typingHere ? fm.elidedText(text, Qt::ElideLeft, int(tr.width() - 6 * s()))
                                   : fm.elidedText(text, Qt::ElideRight, int(tr.width()));
        p.drawText(tr, Qt::AlignVCenter | Qt::AlignLeft, shown);
        if (typingHere) {
            const qreal cx = tr.left() + fm.horizontalAdvance(shown) + 2 * s();
            p.fillRect(QRectF(cx, r.center().y() - 12 * s(), 2 * s(), 24 * s()), Qt::black);
        }
        fieldRect = r;
    }

    // The keyboard: letters, or numbers and symbols; shift capitalises the
    // next letter, and is on at the start of an empty field.
    void paintKeyboard(QPainter &p, const QRectF &body) {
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
            p.setPen(QPen(Qt::black, 1.6 * s()));
            p.setBrush(dark ? QColor(Qt::black) : QColor(Qt::white));
            p.drawRoundedRect(r, 8 * s(), 8 * s());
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
                    p.setPen(QPen(shift ? Qt::white : Qt::black, 1.6 * s()));
                    p.setBrush(shift ? QColor(Qt::black) : QColor(Qt::white));
                    p.drawRoundedRect(sh, 8 * s(), 8 * s());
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
                p.setPen(QPen(Qt::black, 1.6 * s()));
                p.setBrush(Qt::white);
                p.drawRoundedRect(bs, 8 * s(), 8 * s());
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
        key(QRectF(body.right() - dw, y, dw, kh), QStringLiteral("Done"), KeyDone, true);
    }

    // Types in Nickel's own dialog, with Nickel's keyboard. False when this
    // firmware lacks it; the sheet's own keyboard is used then.
    bool nickelInput(int ri) {
        if (!NHUI_CfmFactory_showTextEditDialog || !NHUI_TextEditField_ctor || !NHUI_TextEditField_textEdit)
            return false;
        const NHUIOptSpec &spec = *rows[ri].spec;
        const QString key = QLatin1String(spec.key);
        const bool heading = key == QLatin1String("title");
        const QJsonObject o = ed->widgetAt(ed->sel);
        const QString cur = o.contains(key) ? o.value(key).toString() : (heading ? QString() : QLatin1String(spec.def));

        QDialog *dlg = NHUI_CfmFactory_showTextEditDialog(QString());
        if (!dlg) return false;
        dlg->hide();
        // The field is a QWidget Nickel sizes itself; allocate generously
        // (NickelDBus uses 128 bytes) and let the dialog own it.
        void *tef = ::operator new(1024);
        std::memset(tef, 0, 1024);
        NHUI_TextEditField_ctor(tef, dlg, 1 /* Latin */);
        QLineEdit *le = NHUI_TextEditField_textEdit(tef);
        if (!le) { dlg->deleteLater(); return false; }
        if (NHUI_Cfm_setTitle) NHUI_Cfm_setTitle(dlg, heading ? QStringLiteral("Heading") : QStringLiteral("Text"));
        if (NHUI_Cfm_setAcceptButtonText) NHUI_Cfm_setAcceptButtonText(dlg, QStringLiteral("Save"));
        if (NHUI_Cfm_setRejectButtonText) NHUI_Cfm_setRejectButtonText(dlg, QStringLiteral("Cancel"));
        le->setText(cur);
        if (heading) le->setPlaceholderText(QStringLiteral("Empty for the automatic heading"));
        // Nickel's Go key commits.
        QObject::connect(reinterpret_cast<QObject*>(tef), SIGNAL(commitRequested()), dlg, SLOT(accept()));

        QPointer<NHUIEditor> edp = ed;
        QPointer<NHUISheet> self = this;
        QPointer<QLineEdit> lep = le;
        const int sel = ed->sel;
        QObject::connect(dlg, &QDialog::accepted, dlg, [edp, self, lep, sel, key, heading] {
            if (!edp || !lep || sel < 0) return;
            QJsonObject w = edp->widgetAt(sel);
            const QString t = lep->text().trimmed().left(60);
            if (t.isEmpty()) { if (heading) w.remove(key); }
            else w[key] = t;
            edp->setWidget(sel, w);
            if (self) self->update();
            nh_log("editor: typed %s in Nickel's dialog", qPrintable(key));
        });
        QObject::connect(dlg, &QDialog::finished, dlg, &QObject::deleteLater);
        // The editor's own layers sit above Nickel's dialog when it is a
        // child of the main window: step aside until it closes.
        QList<QPointer<QWidget>> hidden;
        for (QWidget *w : ed->uiWidgets())
            if (w && w->isVisible() && w != dlg) { hidden << w; w->hide(); }
        QObject::connect(dlg, &QDialog::finished, dlg, [hidden] {
            for (const QPointer<QWidget> &w : hidden) if (w) w->show();
        });
        dlg->setModal(true);
        dlg->open();
        le->setFocus();
        // Bring up Nickel's keyboard in the dialog's keyboard frame.
        if (NHUI_TextEditField_onLoadKeyboard)
            NHUI_TextEditField_onLoadKeyboard(tef, 1);
        QTimer::singleShot(1500, dlg, [dlg] {
            nh_log("editor: dialog %s top=%d geo %d,%d %dx%d parent %s",
                   dlg->metaObject()->className(), dlg->isWindow(), dlg->x(), dlg->y(), dlg->width(), dlg->height(),
                   dlg->parentWidget() ? dlg->parentWidget()->metaObject()->className() : "-");
            for (QWidget *c : dlg->findChildren<QWidget*>())
                if (QByteArray(c->metaObject()->className()).contains("Keyboard"))
                    nh_log("editor:   %s '%s' vis %d geo %d,%d %dx%d", c->metaObject()->className(),
                           qPrintable(c->objectName()), c->isVisible(), c->x(), c->y(), c->width(), c->height());
        });
        return true;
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
        setHeight(nhui_height(ed));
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
        qreal y = body.top() - 4 * s();
        const qreal bh = 44 * s();
        for (int ri = 0; ri < rows.size(); ri++) {
            const Row &row = rows[ri];
            const NHUIOptSpec &spec = *row.spec;
            const QString cur = value(spec);
            const int base = ri * 100;

            if (spec.kind == NHUI_OPT_STEPPER) {
                const QRectF r(body.left(), y, body.width(), bh);
                p.setPen(QPen(Qt::black, 2 * s()));
                p.setBrush(Qt::white);
                p.drawRoundedRect(r.adjusted(s(), s(), -s(), -s()), bh / 2, bh / 2);
                const QRectF minus(r.left(), y, 60 * s(), bh), plus(r.right() - 60 * s(), y, 60 * s(), bh);
                nhui_icon_minus(p, minus.center(), s(), 8 * s());
                nhui_icon_plus(p, plus.center(), s(), 8 * s());
                p.setPen(Qt::black);
                p.setFont(nhui_ui_font(17 * s(), true));
                p.drawText(r, Qt::AlignCenter, QString::fromUtf8(spec.choices).arg(cur));
                hit(minus, base + 98);
                hit(plus, base + 99);
                y += bh + 14 * s();
            } else if (spec.kind == NHUI_OPT_MULTI || spec.kind == NHUI_OPT_SOURCE) {
                // Chips that wrap.
                const QStringList on = spec.kind == NHUI_OPT_MULTI ? cur.split(QLatin1Char(',')) : QStringList{ cur };
                qreal x = body.left(), rowY = y;
                const qreal chH = 40 * s();
                p.setFont(nhui_ui_font(13 * s(), true));
                for (int i = 0; i < row.choices.size(); i++) {
                    const qreal w = QFontMetrics(nhui_ui_font(13 * s(), true)).horizontalAdvance(row.choices[i].label) + 30 * s();
                    if (x + w > body.right() && x > body.left()) { x = body.left(); rowY += chH + 8 * s(); }
                    const QRectF chip(x, rowY, w, chH);
                    nhui_button(p, chip, row.choices[i].label, on.contains(row.choices[i].value), s() * 13 / 14.0);
                    hit(chip, base + i);
                    x += w + 8 * s();
                }
                y = rowY + chH + 16 * s();
            } else if (spec.kind == NHUI_OPT_TEXT) {
                const QRectF r(body.left(), y, body.width(), bh);
                if (QLatin1String(spec.key) == QLatin1String("title")) {
                    // "None": no heading at all; tap again for the automatic one.
                    const bool none = ed->widgetAt(ed->sel).contains(QStringLiteral("title"))
                                   && ed->widgetAt(ed->sel).value(QStringLiteral("title")).toString().isEmpty();
                    const QRectF chip(r.right() - 92 * s(), r.top(), 92 * s(), r.height());
                    paintField(p, QRectF(r.left(), r.top(), r.width() - 100 * s(), r.height()), spec, false);
                    nhui_button(p, chip, QStringLiteral("None"), none, s() * 13 / 14.0);
                    hit(chip, base + 1);
                    hit(QRectF(r.left(), r.top(), r.width() - 100 * s(), r.height()), base);
                } else {
                    paintField(p, r, spec, false);
                    hit(r, base);
                }
                y += bh + 14 * s();
            } else if (spec.kind == NHUI_OPT_IMAGE) {
                const qreal t = 80 * s();
                for (int i = 0; i < row.choices.size() && i < 5; i++) {
                    const QRectF cell(body.left() + i * (t + 12 * s()), y, t, t);
                    nhui_backdrop(p, cell, 8 * s());
                    nhui_draw_fit(p, cell.adjusted(6 * s(), 6 * s(), -6 * s(), -6 * s()), thumbs.value(row.choices[i].value));
                    const bool on = cur == row.choices[i].value;
                    p.setPen(QPen(Qt::black, on ? 3 * s() : 1.5 * s()));
                    p.setBrush(Qt::NoBrush);
                    p.drawRoundedRect(cell, 8 * s(), 8 * s());
                    hit(cell, base + i);
                }
                if (row.choices.isEmpty()) {
                    p.setPen(Qt::black);
                    p.setFont(nhui_ui_font(13 * s()));
                    p.drawText(QRectF(body.left(), y, body.width(), t), Qt::AlignVCenter | Qt::AlignLeft,
                               QStringLiteral("Put images in .adds/nickelhomeui"));
                }
                y += t + 18 * s();
            } else {
                // A segmented control.
                const int n = row.choices.size();
                const QRectF r(body.left(), y, body.width(), bh);
                QPainterPath clip;
                clip.addRoundedRect(r, bh / 2, bh / 2);
                p.save();
                p.setClipPath(clip);
                p.fillRect(r, Qt::white);
                for (int i = 0; i < n; i++) {
                    const QRectF seg(r.left() + i * r.width() / n, y, r.width() / n, bh);
                    const bool on = cur == row.choices[i].value;
                    if (on) p.fillRect(seg, Qt::black);
                    else if (i > 0 && cur != row.choices[i - 1].value)
                        p.fillRect(QRectF(seg.left() - s(), y, 2 * s(), bh), Qt::black);
                    p.setPen(on ? Qt::white : Qt::black);
                    p.setFont(nhui_ui_font(13 * s(), on));
                    p.drawText(seg, Qt::AlignCenter, row.choices[i].label);
                    hit(seg, base + i);
                }
                p.restore();
                p.setPen(QPen(Qt::black, 2 * s()));
                p.setBrush(Qt::NoBrush);
                p.drawRoundedRect(r.adjusted(s(), s(), -s(), -s()), bh / 2, bh / 2);
                y += bh + 14 * s();
            }
        }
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
        if (spec.kind == NHUI_OPT_STEPPER) {
            const int v = value(spec).toInt() + (ci == 99 ? spec.step : -spec.step);
            set(spec, QString::number(qBound(spec.min, v, spec.max)));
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
    QMap<QString, QPixmap> thumbs;
    int typing = -1;      // the row being typed in
    QString buf;
    bool shift = false, symbols = false;
    QStringList keys;     // the character keys, as last drawn
    QRectF fieldRect;
};


NHUISheet *nhui_new_options_sheet(NHUIEditor *ed) { return new NHUIOptionsSheet(ed); }
