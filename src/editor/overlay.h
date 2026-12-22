// The edit overlay over Home: free cells, selection, moving and resizing.

#ifndef NHUI_EDITOR_OVERLAY_H
#define NHUI_EDITOR_OVERLAY_H

#include "common.h"
#include "../swipe.h"

// --- the overlay over Home

class NHUIOverlay : public QWidget {
public:
    explicit NHUIOverlay(NHUIEditor *ed) : QWidget(ed->view), ed(ed) {
        setObjectName(QStringLiteral("nhuiEditOverlay"));
        setGeometry(ed->view->rect());
        ed->view->installEventFilter(this);
        raise();
        show();
    }

protected:
    enum Hit { HitNone, HitTool, HitHandle, HitCell };
    struct Tool { QRectF r; int id; };
    enum { ToolStyle, ToolOptions, ToolRemove };

    bool eventFilter(QObject *obj, QEvent *ev) override {
        if (obj == ed->view && ev->type() == QEvent::Resize)
            setGeometry(ed->view->rect());
        return false;
    }

    // Grid rectangles in our coordinates.
    QRectF mapCells(const QRect &cells) const {
        NHUIGrid *g = ed->home->grid();
        const QRect r = g->geometryOf(cells);
        return QRectF(g->mapTo(ed->view, r.topLeft()), r.size());
    }

    QRectF selectionRect() const {
        return mapCells(ed->cellsAt(ed->sel)).adjusted(-6 * s(), -6 * s(), 6 * s(), 6 * s());
    }

    QPointF handleCenter() const { return selectionRect().bottomRight() - QPointF(1 * s(), 1 * s()); }

    // The selection's actions live in the edit bar (a toolbar over Home
    // would cover the cells you want to tap); kept for a floating variant.
    QList<Tool> tools() const {
        QList<Tool> out;
        if (ed->sel < 0 || !floatingTools) return out;
        const bool stock = ed->typeAt(ed->sel).startsWith(QLatin1String("nickel:"));
        QList<int> ids;
        if (!stock) ids << ToolStyle;
        if (!stock && nhui_has_options(ed->typeAt(ed->sel))) ids << ToolOptions;
        ids << ToolRemove;
        const qreal b = 46 * s(), pad = 4 * s();
        const qreal w = ids.size() * b + 2 * pad, h = b + 2 * pad;
        const QRectF sr = selectionRect();
        qreal y = sr.top() - h - 8 * s();
        if (y < 60 * s()) y = sr.bottom() + 8 * s(); // no room under the status bar
        const qreal x = qBound(4 * s(), sr.center().x() - w / 2, qMax(4 * s(), width() - w - 4 * s()));
        for (int i = 0; i < ids.size(); i++)
            out.append({ QRectF(x + pad + i * b, y + pad, b, b), ids[i] });
        return out;
    }

    qreal s() const { return ed->scale(); }

    void paintEvent(QPaintEvent*) override {
        NHUIGrid *g = ed->home->grid();
        if (!g) return;
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);

        // Free cells.
        QPen dash(QColor(70, 70, 76), 1.5 * s(), Qt::CustomDashLine);
        dash.setDashPattern({ 4, 3 });
        for (int y = 0; y < g->rows; y++)
            for (int x = 0; x < g->columns; x++) {
                const QPoint c(x, y);
                if (ed->indexAtCell(c) >= 0 && !(dragging && dragMove && ed->cellsAt(ed->sel).contains(c)))
                    continue;
                const QRectF r = mapCells(QRect(x, y, 1, 1));
                p.setPen(dash);
                p.setBrush(QColor(255, 255, 255, 110));
                p.drawRoundedRect(r, 10 * s(), 10 * s());
            }

        // Widgets Nickel has hidden for now (an empty dynamic slot): mark
        // their place so they can still be found and moved.
        for (int i = 0; i < ed->home->placed().size(); i++) {
            QWidget *w = ed->home->placed()[i];
            // Nickel's tiles can be blank at times; outline them so they
            // can still be found.
            if (w && !w->isHidden() && ed->typeAt(i).startsWith(QLatin1String("nickel:"))) {
                p.setPen(QPen(QColor(70, 70, 76), 1.5 * s(), Qt::DotLine));
                p.setBrush(Qt::NoBrush);
                p.drawRoundedRect(mapCells(ed->cellsAt(i)), 12 * s(), 12 * s());
            }
            if (w && w->isHidden()) {
                const QRectF r = mapCells(ed->cellsAt(i));
                p.setPen(QPen(Qt::black, 1.5 * s(), Qt::DotLine));
                p.setBrush(QColor(255, 255, 255, 160));
                p.drawRoundedRect(r, 12 * s(), 12 * s());
                p.setPen(Qt::black);
                p.setFont(nhui_ui_font(13 * s()));
                p.drawText(r, Qt::AlignCenter, QStringLiteral("Empty for now"));
            }
        }

        if (ed->sel < 0 || !ed->placed(ed->sel))
            return;

        // While dragging, fade the widget and show where it would land.
        if (dragging) {
            p.fillRect(mapCells(ed->cellsAt(ed->sel)), QColor(255, 255, 255, 150));
            if (targetValid) {
                const QRectF t = mapCells(target);
                p.setPen(QPen(Qt::black, 3 * s()));
                p.setBrush(QBrush(QColor(17, 17, 17, 70), Qt::BDiagPattern));
                p.drawRoundedRect(t, 12 * s(), 12 * s());
            }
            return;
        }

        const QRectF sr = selectionRect();
        p.setPen(QPen(Qt::black, 3 * s()));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(sr, 16 * s(), 16 * s());

        // Size, then the handle on the corner.
        const QRect cells = ed->cellsAt(ed->sel);
        const QString size = QStringLiteral("%1 \u00d7 %2").arg(cells.width()).arg(cells.height());
        p.setFont(nhui_ui_font(11 * s(), true));
        const qreal bw = p.fontMetrics().horizontalAdvance(size) + 18 * s();
        const qreal bh = 22 * s();
        const QRectF badge(sr.right() - 28 * s() - bw, sr.bottom() - bh / 2, bw, bh);
        p.setPen(QPen(Qt::black, 1.5 * s()));
        p.setBrush(Qt::white);
        p.drawRoundedRect(badge, bh / 2, bh / 2);
        p.setPen(Qt::black);
        p.drawText(badge, Qt::AlignCenter, size);

        const QPointF hc = handleCenter();
        p.setPen(QPen(ed->resizeArmed ? Qt::black : Qt::white, 2 * s()));
        p.setBrush(ed->resizeArmed ? Qt::white : Qt::black);
        p.drawEllipse(hc, 15 * s(), 15 * s());
        const QColor arrow = ed->resizeArmed ? Qt::black : Qt::white;
        p.setPen(QPen(arrow, 2.4 * s(), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawLine(hc + QPointF(-5 * s(), 5 * s()), hc + QPointF(5 * s(), -5 * s()));
        QPainterPath head(hc + QPointF(-1 * s(), -5 * s()));
        head.lineTo(hc + QPointF(5 * s(), -5 * s()));
        head.lineTo(hc + QPointF(5 * s(), 1 * s()));
        p.setBrush(Qt::NoBrush);
        p.drawPath(head);

        // The toolbar.
        const QList<Tool> ts = tools();
        if (!ts.isEmpty()) {
            const QRectF bar = ts.first().r.united(ts.last().r).adjusted(-4 * s(), -4 * s(), 4 * s(), 4 * s());
            p.setPen(Qt::NoPen);
            p.setBrush(Qt::black);
            p.drawRoundedRect(bar, bar.height() / 2, bar.height() / 2);
            for (const Tool &t : ts) {
                const QRectF icon(t.r.center().x() - 10 * s(), t.r.center().y() - 10 * s(), 20 * s(), 20 * s());
                if (t.id == ToolStyle)        nhui_icon_style(p, icon.adjusted(1 * s(), 1 * s(), -1 * s(), -1 * s()), Qt::white, s());
                else if (t.id == ToolOptions) nhui_icon_sliders(p, icon, Qt::white, s());
                else                          nhui_icon_trash(p, icon.adjusted(2 * s(), 1 * s(), -2 * s(), -1 * s()), Qt::white, s());
            }
        }
    }

    Hit hitAt(const QPointF &pt, int &tool, QPoint &cell) const {
        for (const Tool &t : tools())
            if (t.r.adjusted(-2 * s(), -2 * s(), 2 * s(), 2 * s()).contains(pt)) { tool = t.id; return HitTool; }
        if (ed->sel >= 0 && ed->placed(ed->sel)) {
            const QPointF d = pt - handleCenter();
            if (d.x() * d.x() + d.y() * d.y() <= 28 * s() * 28 * s())
                return HitHandle;
        }
        NHUIGrid *g = ed->home->grid();
        const QPoint gp = g->mapFrom(ed->view, pt.toPoint());
        if (!g->rect().adjusted(-g->gap, -g->gap, g->gap, g->gap).contains(gp))
            return HitNone;
        cell = g->cellAt(gp);
        return HitCell;
    }

    void mousePressEvent(QMouseEvent *ev) override {
        ev->accept();
        pressPos = ev->position();
        pressHit = hitAt(pressPos, pressTool, pressCell);
        dragging = false;
        dragMove = pressHit == HitCell && ed->sel >= 0 && ed->indexAtCell(pressCell) == ed->sel;
    }

    void mouseMoveEvent(QMouseEvent *ev) override {
        ev->accept();
        if (ed->sheetOpen() || ed->sel < 0 || !(dragMove || pressHit == HitHandle))
            return;
        const QPointF d = ev->position() - pressPos;
        // A widget as wide as the page can't go sideways: that's a swipe.
        if (!dragging && dragMove && NHUISwipe::sideways(d, 0) && ed->cellsAt(ed->sel).width() == ed->home->grid()->columns)
            return;
        if (!dragging && qAbs(d.x()) + qAbs(d.y()) < 24 * s())
            return;
        NHUIGrid *g = ed->home->grid();
        const QPoint cell = g->cellAt(g->mapFrom(ed->view, ev->position().toPoint()));
        QRect t;
        if (dragMove) {
            const QRect r = ed->cellsAt(ed->sel);
            t = r.translated(cell - pressCell);
            t.moveLeft(qBound(0, t.left(), qMax(0, g->columns - r.width())));
            t.moveTop(qBound(0, t.top(), qMax(0, g->rows - r.height())));
        } else {
            t = ed->resizedTo(cell);
        }
        // Redraw only when the target cell changes.
        if (!dragging || t != target) {
            dragging = true;
            target = t;
            targetValid = ed->fits(t, ed->sel);
            update();
        }
    }

    void mouseReleaseEvent(QMouseEvent *ev) override {
        ev->accept();
        if (dragging) {
            dragging = false;
            if (targetValid)
                ed->moveTo(target);
            update();
            return;
        }
        if (ed->sheetOpen()) {
            ed->closeSheet();
            return;
        }
        const QPointF d = ev->position() - pressPos;
        if (NHUISwipe::sideways(d, 45 * s())) {
            // Not from here: the page takes its widgets with it.
            QTimer::singleShot(0, ed, [e = ed, by = d.x() < 0 ? 1 : -1] { if (e->editing) e->turnPage(by); });
            return;
        }
        int tool = -1;
        QPoint cell;
        const Hit hit = hitAt(ev->position(), tool, cell);
        if (hit != pressHit)
            return;
        switch (hit) {
        case HitTool:
            if (tool == ToolStyle)        ed->openSheet(1);
            else if (tool == ToolOptions) ed->openSheet(2);
            else                          ed->removeSelected();
            break;
        case HitHandle:
            ed->resizeArmed = !ed->resizeArmed;
            update();
            break;
        case HitCell: {
            const int at = ed->indexAtCell(cell);
            if (ed->carrying()) {
                if (at < 0) ed->putDown(cell);
            } else if (ed->resizeArmed && ed->sel >= 0) {
                ed->moveTo(ed->resizedTo(cell));
                ed->resizeArmed = false;
                update();
            } else if (at >= 0) {
                ed->sel = at == ed->sel ? -1 : at;
                ed->resizeArmed = false;
                ed->updateUi();
            } else if (ed->sel >= 0) {
                ed->moveToCell(cell);
            } else {
                ed->openSheet(0, cell);
            }
            break;
        }
        case HitNone:
            if (ed->sel >= 0) {
                ed->sel = -1;
                ed->resizeArmed = false;
                ed->updateUi();
            }
            break;
        }
    }

private:
    static constexpr bool floatingTools = false;
    NHUIEditor *ed;
    QPointF pressPos;
    Hit pressHit = HitNone;
    int pressTool = -1;
    QPoint pressCell;
    bool dragging = false, dragMove = false, targetValid = false;
    QRect target;
};

#endif
