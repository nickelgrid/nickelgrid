// The edit bar over the tab bar: Add, Page, Look, Undo and Done.

#ifndef NHUI_EDITOR_BAR_H
#define NHUI_EDITOR_BAR_H

#include "common.h"

// --- the bar over the tab bar

class NHUIEditBar : public QWidget {
public:
    explicit NHUIEditBar(NHUIEditor *ed) : QWidget(ed->window()), ed(ed) {
        setObjectName(QStringLiteral("nhuiEditBar"));
        place();
        raise();
        show();
    }

    // Over Nickel's tab bar (MainNavView), or the bottom of the window.
    // Borrows the tab labels' font so the bar reads as part of Nickel.
    void place() {
        QWidget *win = ed->window();
        QRect r(0, win->height() - qRound(53 * ed->scale()), win->width(), qRound(53 * ed->scale()));
        for (QWidget *w : win->findChildren<QWidget*>()) {
            if (qstrcmp(w->metaObject()->className(), "MainNavView") == 0 && w->isVisible()) {
                r = QRect(w->mapTo(win, QPoint(0, 0)), w->size());
                for (QLabel *l : w->findChildren<QLabel*>()) {
                    if (!l->text().isEmpty()) {
                        navFont = l->font();
                        haveNavFont = true;
                        break;
                    }
                }
                break;
            }
        }
        setGeometry(r);
    }

protected:
    enum { BtnAdd, BtnPage, BtnUndo, BtnDone, BtnStyle, BtnOptions, BtnRemove, BtnLook, BtnPlace, BtnCancel };

    bool enabled(int b) const {
        if (b == BtnUndo) return ed->canUndo();
        if (ed->sel < 0) return true;
        const QString type = ed->typeAt(ed->sel);
        if (b == BtnStyle)   return !type.startsWith(QLatin1String("nickel:"));
        if (b == BtnOptions) return nhui_has_options(type);
        return true;
    }

    // Equal columns like Nickel's tabs; with a widget selected the bar acts
    // on it.
    QList<QPair<QRectF, int>> buttons() const {
        QList<int> ids;
        if (ed->carrying()) ids = { BtnPlace, BtnCancel };
        else if (ed->sel >= 0) ids = { BtnStyle, BtnOptions, BtnRemove, BtnUndo, BtnDone };
        else              ids = { BtnAdd, BtnPage, BtnLook, BtnUndo, BtnDone };
        QList<QPair<QRectF, int>> out;
        const qreal w = qreal(width()) / ids.size();
        for (int i = 0; i < ids.size(); i++)
            out.append({ QRectF(i * w, 0, w, height()), ids[i] });
        return out;
    }

    static QString label(int b) {
        switch (b) {
        case BtnAdd:     return nhui_tr("Add");
        case BtnPage:    return nhui_tr("Page");
        case BtnUndo:    return nhui_tr("Undo");
        case BtnDone:    return nhui_tr("Done");
        case BtnStyle:   return nhui_tr("Style");
        case BtnOptions: return nhui_tr("Options");
        case BtnLook:    return nhui_tr("Look");
        case BtnPlace:   return nhui_tr("Place here");
        case BtnCancel:  return nhui_tr("Cancel");
        default:         return nhui_tr("Remove");
        }
    }

    void paintEvent(QPaintEvent*) override {
        const qreal s = ed->scale();
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.fillRect(rect(), Qt::white);
        // Nickel's hairline over the tabs.
        nhui_hline(p, 0, width(), 0, NHUI_LINE);

        QFont f = haveNavFont ? navFont : nhui_ui_font(13 * s);
        const qreal h = height();
        // Thin strokes, like Nickel's tab icons.
        // Helpers draw ~2k px lines; k = 0.6 s gives Nickel's ~2.4 px.
        const qreal stroke = 0.6 * s;
        for (const auto &b : buttons()) {
            const QRectF r = b.first;
            const bool on = enabled(b.second);
            const bool done = b.second == BtnDone || b.second == BtnPlace;
            const QColor ink = !on ? NHUI_DIM : done ? nhui_accent() : QColor(Qt::black);
            const qreal is = qMin(20 * s, h * 0.4);
            const QRectF icon(r.center().x() - is / 2, h * 0.34 - is / 2, is, is);
            switch (b.second) {
            case BtnAdd:     nhui_icon_plus(p, icon.center(), stroke * 0.8, is * 0.45, ink); break;
            case BtnPage:    nhui_icon_page(p, icon.adjusted(2 * s, 1 * s, -2 * s, -1 * s), ink, stroke); break;
            case BtnUndo:    nhui_icon_undo(p, icon.adjusted(0, 1 * s, 0, -1 * s), ink, stroke * 0.9); break;
            case BtnStyle:   nhui_icon_style(p, icon.adjusted(1.5 * s, 1.5 * s, -1.5 * s, -1.5 * s), ink, stroke); break;
            case BtnOptions: nhui_icon_sliders(p, icon.adjusted(0, 1 * s, 0, -1 * s), ink, stroke); break;
            case BtnRemove:  nhui_icon_trash(p, icon.adjusted(2.5 * s, 0.5 * s, -2.5 * s, -0.5 * s), ink, stroke); break;
            case BtnLook: {
                // "Aa", in the thin weight of the other icons.
                QFont af = f;
                af.setPixelSize(qRound(17 * s));
                af.setBold(false);
                p.setFont(af);
                p.setPen(ink);
                p.drawText(icon.adjusted(-8 * s, 0, 8 * s, 0), Qt::AlignCenter, QStringLiteral("Aa"));
                break;
            }
            case BtnCancel: {
                const qreal d = is * 0.36;
                p.setPen(QPen(ink, 2 * stroke, Qt::SolidLine, Qt::RoundCap));
                p.drawLine(icon.center() - QPointF(d, d), icon.center() + QPointF(d, d));
                p.drawLine(icon.center() - QPointF(d, -d), icon.center() + QPointF(d, -d));
                break;
            }
            case BtnPlace:
            case BtnDone: {
                p.setPen(QPen(ink, 2.2 * stroke, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
                p.setBrush(Qt::NoBrush);
                QPainterPath tick(QPointF(icon.left() + is * 0.12, icon.top() + is * 0.52));
                tick.lineTo(icon.left() + is * 0.40, icon.top() + is * 0.80);
                tick.lineTo(icon.left() + is * 0.90, icon.top() + is * 0.22);
                p.drawPath(tick);
                break;
            }
            }
            QFont lf = f;
            lf.setBold(done);
            p.setFont(lf);
            p.setPen(ink);
            const QRectF box(r.left() + s, h * 0.51, r.width() - 2 * s, h * 0.49);
            p.drawText(box, Qt::AlignCenter, p.fontMetrics().elidedText(label(b.second), Qt::ElideRight, int(box.width())));
        }
    }

    void mousePressEvent(QMouseEvent *ev) override { ev->accept(); }
    void mouseReleaseEvent(QMouseEvent *ev) override {
        ev->accept();
        for (const auto &b : buttons()) {
            if (!b.first.contains(ev->position()))
                continue;
            if (!enabled(b.second))
                return;
            if (b.second != BtnUndo && ed->sheetOpen())
                ed->closeSheet();
            switch (b.second) {
            case BtnAdd:     ed->openSheet(0); break;
            case BtnPage:    ed->openSheet(3); break;
            case BtnLook:    ed->openSheet(4); break;
            case BtnStyle:   ed->openSheet(1); break;
            case BtnOptions: ed->openSheet(2); break;
            case BtnRemove:  ed->removeSelected(); break;
            case BtnUndo: ed->undoLast(); break;
            case BtnPlace:  ed->putDown(QPoint(-1, -1)); break;
            case BtnCancel: ed->cancelCarry(); break;
            case BtnDone: QTimer::singleShot(0, ed, [e = ed] { e->finish(); }); break;
            }
            return;
        }
    }

private:
    NHUIEditor *ed;
    QFont navFont;
    bool haveNavFont = false;
};

#endif
