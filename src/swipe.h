// Moving between Home's pages: the dots, and swipes.

#ifndef NHUI_SWIPE_H
#define NHUI_SWIPE_H

#include "layouts.h"

#include <QApplication>
#include <QMouseEvent>
#include <QPainter>
#include <QTimer>
#include <QTouchEvent>

#include <NickelHook.h>

// The house that marks the default page, r from its middle to its walls.
inline void nhui_house(QPainter &p, const QPointF &c, qreal r) {
    QPolygonF h;
    h << c + QPointF(0, -1.35 * r) << c + QPointF(1.35 * r, -0.1 * r) << c + QPointF(r, -0.1 * r) << c + QPointF(r, r)
      << c + QPointF(-r, r) << c + QPointF(-r, -0.1 * r) << c + QPointF(-1.35 * r, -0.1 * r);
    p.drawPolygon(h);
}

// A dot for each page under the grid, a house for the default one, and the
// current one filled. Hidden with one
// page, except while editing, when a plus stands for the next new page.
class NHUIDots : public QWidget {
public:
    explicit NHUIDots(QWidget *main) : QWidget(main) {
        setObjectName(QStringLiteral("nhuiDots"));
        setAttribute(Qt::WA_TransparentForMouseEvents);
        hide();
    }
    void set(const NHUIHome *home) {
        count = home->pageCount();
        at = home->page();
        house = count > 1 ? home->defaultPage() : -1;
        plus = home->isEditing();
        setVisible(count > 1 || (plus && count));
        raise();
        update();
    }
    void place(int margin) {
        const QWidget *m = parentWidget();
        setGeometry(0, m->height() - margin, m->width(), margin);
    }

protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const qreal s = width() / 536.0, step = 14 * s, r = 3 * s;
        const int n = count + (plus ? 1 : 0);
        QPointF c((width() - (n - 1) * step) / 2, height() / 2.0);
        for (int i = 0; i < n; i++, c.rx() += step) {
            // White around each, to stand out on a wallpaper.
            p.setPen(Qt::NoPen);
            p.setBrush(Qt::white);
            if (i == house) nhui_house(p, c, r + 2.5 * s);
            else            p.drawEllipse(c, r + 2 * s, r + 2 * s);
            p.setPen(QPen(Qt::black, 1.2 * s));
            if (i == count) {
                p.drawLine(c - QPointF(r, 0), c + QPointF(r, 0));
                p.drawLine(c - QPointF(0, r), c + QPointF(0, r));
                continue;
            }
            p.setBrush(i == at ? Qt::black : Qt::white);
            if (i == house) nhui_house(p, c, r + 0.7 * s);
            else            p.drawEllipse(c, r, r);
        }
    }

private:
    int count = 0, at = 0, house = -1;
    bool plus = false;
};

// Turns pages on a sideways swipe, and goes to the default page when the Home
// tab is tapped with Home already up. Touches are followed where they reach the
// window: Nickel's own tiles take them as gestures, which hides the movement
// from everything below. Those let go of a finger that moves by themselves;
// our widgets, which get mouse events, are told that it left them, so they
// neither open nor show a menu.
class NHUISwipe : public QObject {
public:
    explicit NHUISwipe(NHUIHome *home) : QObject(home), home(home) { qApp->installEventFilter(this); }

    static bool sideways(const QPointF &d, qreal least) { return qAbs(d.x()) >= least && qAbs(d.x()) > 2 * qAbs(d.y()); }

    // Nickel's tab bar says when its Home tab is tapped (MainNavView::home()).
    // It may not be there yet when Home is built, so this waits for a show.
    void watchHomeTab() {
        if (homeTab) return;
        for (QWidget *w : home->view()->window()->findChildren<QWidget *>()) {
            if (!w->inherits("MainNavView")) continue;
            // A timer has the slot to connect to; it also lets Nickel go first.
            homeTab = new QTimer(this);
            homeTab->setSingleShot(true);
            connect(homeTab, &QTimer::timeout, this, [this] {
                if (wasUp && !home->isEditing()) home->showPage(home->defaultPage());
            });
            if (!connect(w, SIGNAL(home()), homeTab, SLOT(start())))
                nh_log("pages: the Home tab has no home() signal, tapping it won't change page");
            return;
        }
    }

protected:
    bool eventFilter(QObject *obj, QEvent *ev) override {
        const QEvent::Type t = ev->type();
        const bool mouse = t == QEvent::MouseButtonPress || t == QEvent::MouseMove || t == QEvent::MouseButtonRelease;
        const bool touch = t == QEvent::TouchBegin || t == QEvent::TouchUpdate || t == QEvent::TouchEnd || t == QEvent::TouchCancel;
        if ((!mouse && !touch) || sending) return false;
        if (obj->isWindowType()) {
            follow(ev, touch);
#ifdef NHUI_QT5
            return touch && asMouse(static_cast<QTouchEvent *>(ev));
#endif
        } else if (mouse && swiping && obj->isWidgetType()) {
            QWidget *w = static_cast<QWidget *>(obj);
            if (!home->view()->isAncestorOf(w)) return false;
            if (!left) {
                left = true;
                const QPointF away(-10000, -10000);
                QMouseEvent e(QEvent::MouseButtonRelease, away, away, Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
                sending = true;
                QCoreApplication::sendEvent(w, &e);
                sending = false;
            }
            return true;
        }
        return false;
    }

private:
#ifdef NHUI_QT5
    // Version 4 gives widgets touches only, never the mouse events Qt makes of
    // them on version 6. Ours want the mouse, so they get it from here; a touch
    // on anything of Nickel's is left alone.
    bool asMouse(QTouchEvent *ev) {
        const QEvent::Type t = ev->type();
        const auto &pts = ev->touchPoints();
        if (t == QEvent::TouchBegin) {
            QWidget *w = pts.isEmpty() ? nullptr : QApplication::widgetAt(pts[0].screenPos().toPoint());
            pressed = w && strstr(typeid(*w).name(), "NHUI") ? w : nullptr;
            taken = pressed;
        }
        if (!taken) return false;
        ev->accept();
        if (!pressed) return true; // it went away while the finger was down
        const bool end = t == QEvent::TouchEnd || t == QEvent::TouchCancel;
        const QPointF at = t == QEvent::TouchCancel || pts.isEmpty() ? QPointF(-10000, -10000) : pts[0].screenPos();
        QMouseEvent e(t == QEvent::TouchBegin ? QEvent::MouseButtonPress : end ? QEvent::MouseButtonRelease : QEvent::MouseMove,
                      at - QPointF(pressed->mapToGlobal(QPoint())), at, at, t == QEvent::TouchUpdate ? Qt::NoButton : Qt::LeftButton,
                      end ? Qt::NoButton : Qt::LeftButton, Qt::NoModifier);
        QWidget *w = pressed;
        if (end) pressed = nullptr;
        QCoreApplication::sendEvent(w, &e);
        return true;
    }
    QPointer<QWidget> pressed;
    bool taken = false; // the finger that is down came down on one of ours
#endif

    void follow(QEvent *ev, bool touch) {
        const QEvent::Type t = ev->type();
        const bool begin = t == QEvent::TouchBegin || t == QEvent::MouseButtonPress;
        if (!touch && byTouch && !(begin && !on)) return; // the same finger again, as a mouse
        QPointF pos;
        if (touch) {
            const auto &pts = static_cast<QTouchEvent *>(ev)->points();
            if (t == QEvent::TouchCancel || pts.size() != 1) { on = false; return; }
            pos = pts[0].globalPosition();
        } else {
            pos = static_cast<QMouseEvent *>(ev)->globalPosition();
        }
        if (begin) {
            on = swiping = left = false;
            wasUp = home->view()->isVisible();
            byTouch = touch;
            if (home->pageCount() < 2 || home->isEditing() || !home->view()->isVisible()) return;
            start = pos;
            on = overHome();
            return;
        }
        if (!on) return;
        const qreal s = home->view()->width() / 536.0;
        const QPointF d = pos - start;
        const bool end = t == QEvent::MouseButtonRelease || t == QEvent::TouchEnd;
        // Asked again: holding a book may have opened its menu meanwhile.
        if (!swiping && sideways(d, 24 * s) && overHome())
            swiping = true;
        if (!end) return;
        on = false;
        if (swiping && sideways(d, 45 * s)) {
            const int to = home->page() + (d.x() < 0 ? 1 : -1);
            QTimer::singleShot(0, home, [h = home, to] { h->showPage(to); });
        }
    }

    // Whether Home is what the finger touched, and not a menu over it.
    bool overHome() const {
        QWidget *w = QApplication::widgetAt(start.toPoint());
        return w && (w == home->view() || home->view()->isAncestorOf(w));
    }

    NHUIHome *home;
    QTimer *homeTab = nullptr;
    bool wasUp = false;    // Home was showing when the finger came down
    bool on = false;       // a finger is down on Home
    bool byTouch = false;  // following touch events rather than the mouse
    bool swiping = false;  // until the next finger, to swallow its last events
    bool left = false, sending = false;
    QPointF start;
};

#endif
