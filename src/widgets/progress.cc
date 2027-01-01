// Widgets about reading habits: stats, the reading goal, the week strip.

#include "common.h"

// --- stats

// Stat cards in a row (or a column, when the widget is tall). "metrics" picks
// which, in order: finished, in_progress, time, library, year, streak, today.
class NHUIStats : public NHUIWidget {
public:
    NHUIStats(QWidget *parent, const QJsonObject &o) : NHUIWidget(parent) {
        for (const QJsonValue &v : o.value(QStringLiteral("metrics")).toArray())
            metrics.append(v.toString());
        if (metrics.isEmpty())
            metrics = { QStringLiteral("finished"), QStringLiteral("in_progress"), QStringLiteral("time") };
        darkLast = o.value(QStringLiteral("dark_last")).toBool(metrics.size() > 1);
    }

    void refresh(NHUIData &data) override {
        r = data.reading();
        total = metrics.contains(QStringLiteral("time")) ? data.secondsRead() : 0;
        year = data.finishedSince(QDate(QDate::currentDate().year(), 1, 1));
        const QMap<QDate, int> &days = data.history();
        streak = nhui_streak(days);
        today = days.value(QDate::currentDate());
        update();
    }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        const int n = metrics.size();
        const bool row = width() >= height() * n * 3 / 4;
        // Short cards sit closer together.
        const int gap = !row && (height() - 24 * (n - 1)) / n < 110 ? 10 : 24;
        for (int i = 0; i < n; i++) {
            QRect c;
            if (row) {
                const int w = (width() - gap * (n - 1)) / n;
                c = QRect(i * (w + gap), 0, w, height());
            } else {
                const int h = (height() - gap * (n - 1)) / n;
                c = QRect(0, i * (h + gap), width(), h);
            }
            const bool accent = darkLast && i == n - 1 && look.framed() && look.kind != NHUILook::Outline;
            paintCard(p, c, metrics[i], accent ? look.inverted() : look);
        }
    }

private:
    void paintCard(QPainter &p, const QRect &c, const QString &metric, const NHUILook &l) {
        QString title, value, caption;
        if (metric == QLatin1String("finished")) {
            title = nhui_tr("All time"); value = QString::number(r.finished);
            caption = nhui_trn("books finished", "book finished", r.finished);
        } else if (metric == QLatin1String("in_progress")) {
            title = nhui_tr("In progress"); value = QString::number(r.inProgress);
            caption = nhui_trn("of %1 books", "of 1 book", r.library);
        } else if (metric == QLatin1String("time")) {
            title = nhui_tr("Time reading"); value = nhui_duration(total);
            caption = nhui_tr("in total");
        } else if (metric == QLatin1String("library")) {
            title = nhui_tr("Library"); value = QString::number(r.library);
            caption = nhui_trn("books", "book", r.library);
        } else if (metric == QLatin1String("year")) {
            title = nhui_tr("This year"); value = QString::number(year);
            caption = nhui_trn("books finished", "book finished", year);
        } else if (metric == QLatin1String("streak")) {
            title = nhui_tr("Streak"); value = QString::number(streak);
            caption = nhui_trn("days in a row", "day", streak);
        } else if (metric == QLatin1String("today")) {
            title = nhui_tr("Today"); value = today > 0 ? nhui_duration(today) : nhui_tr("0m");
            caption = nhui_tr("read today");
        } else {
            title = metric; value = QStringLiteral("?");
        }

        const int pad = qBound(12, c.width() / 14, 22);
        if (c.height() < 110) {
            // Too short for three lines: the label on the left, the number on
            // the right, on one line.
            const QRect in = paintFrame(p, c, l, 0, true).adjusted(pad, 2, -pad, -2);
            const QFont vf = nhui_font(false, nhui_fit(value, nhui_font(false, 0, true), in.width() / 2,
                                                       qBound(14, nhui_number_px(in.height()), nhui_cap(40)), 14), true);
            const int vw = QFontMetrics(vf).horizontalAdvance(value);
            p.setFont(vf);
            p.setPen(l.mark());
            p.drawText(in, Qt::AlignRight | Qt::AlignVCenter | Qt::TextDontClip, value);
            p.setPen(l.fg());
            const QFont lf = nhui_font(false, qMin(NHUI_HEAD, qMax(14, in.height() * 10 / 12)));
            p.setFont(lf);
            p.drawText(in, Qt::AlignLeft | Qt::AlignVCenter,
                       QFontMetrics(lf).elidedText(title, Qt::ElideRight, qMax(0, in.width() - vw - 12)));
            return;
        }
        QRect in = paintFrame(p, c, l, pad).adjusted(0, -4, 0, 2);
        p.setPen(l.fg());
        const int small = qMin(NHUI_HEAD, qMax(14, in.height() / 5));
        p.setFont(nhui_font(false, small));
        const QFontMetrics sm(p.font());
        const int lh = sm.height();
        p.drawText(QRect(in.left(), in.top(), in.width(), lh), nhui_side() | Qt::AlignVCenter,
                   sm.elidedText(title, Qt::ElideRight, in.width()));
        p.drawText(QRect(in.left(), in.bottom() - lh, in.width(), lh), nhui_side() | Qt::AlignVCenter,
                   sm.elidedText(caption, Qt::ElideRight, in.width()));
        const QRect mid(in.left(), in.top() + lh, in.width(), in.height() - 2 * lh);
        const int px = nhui_fit(value, nhui_font(false, 0, true), in.width(), qMin(nhui_number_px(mid.height()), nhui_cap(72)), 14);
        p.setFont(nhui_font(false, px, true));
        p.setPen(l.mark());
        p.drawText(mid, nhui_side() | Qt::AlignVCenter | Qt::TextDontClip, value);
    }

    QStringList metrics;
    bool darkLast;
    NHUIReading r;
    qint64 total = 0;
    int year = 0, streak = 0, today = 0;
};

// --- reading goal

// Books finished this year (or month) against a goal, as a ring or a bar.
class NHUIGoal : public NHUIWidget {
public:
    NHUIGoal(QWidget *parent, const QJsonObject &o) : NHUIWidget(parent) {
        goal    = qMax(1, o.value(QStringLiteral("goal")).toInt(12));
        monthly = o.value(QStringLiteral("period")).toString() == QLatin1String("month");
        display = o.value(QStringLiteral("display")).toString(QStringLiteral("auto"));
    }

    void refresh(NHUIData &data) override {
        const QDate t = QDate::currentDate();
        done = data.finishedSince(monthly ? QDate(t.year(), t.month(), 1) : QDate(t.year(), 1, 1));
        update();
    }

protected:
    void paintEvent(QPaintEvent*) override {
        if (variant == QLatin1String("slots") || variant == QLatin1String("tally")) { paintMarks(); return; }
        paintDefault();
    }

    // Slots: a shelf with a spine for each book of the goal, filled as you
    // finish them. Tally: marks in fives, the ones still to go dotted.
    void paintMarks() {
        QPainter p(this);
        const QRect in = paintFrame(p, rect(), look, qBound(14, qMin(width(), height()) / 10, 26));
        const QColor fg = look.fg(), mk = look.mark();
        // Spines keep their mixed colours unless the widget has a colour of its own for its marks.
        const bool ownMark = look.tintColour().isValid() && !look.cardTinted();
        const QDate t = QDate::currentDate();
        const QString period = monthly ? nhui_locale().toString(t, QStringLiteral("MMMM")) : QString::number(t.year());
        const int kh = nhui_draw_header(p, in, nhui_tr("%1 of %2").arg(done).arg(goal),
                                        nhui_tr("books in %1").arg(period), fg);
        const QRect area = in.adjusted(0, kh + 10, 0, 0);
        if (area.height() < 16) return;
        p.save();
        p.setRenderHint(QPainter::Antialiasing);
        if (variant == QLatin1String("slots")) {
            const int plank = 5, g = 3;
            // The number of shelves that gives the best-proportioned spines.
            int rows = 1, per = goal, w = 0, sh = 0, best = -1;
            for (int r = 1; r <= qMin(6, goal); r++) {
                const int pr = (goal + r - 1) / r;
                const int ww = (area.width() - g * (pr - 1)) / pr, hh = area.height() / r - plank - 4;
                const int score = qMin(ww, hh / 5);
                if (hh >= 12 && score > best) { best = score; rows = r; per = pr; w = ww; sh = hh; }
            }
            if (best < 0) { p.restore(); return; }
            const int rowH = area.height() / rows;
            w = qMin(w, qMax(10, sh * 2 / 7));
            sh = qMin(sh, w * 7);
            const int x0 = area.left() + (area.width() - (per * w + (per - 1) * g)) / 2;
            for (int i = 0; i < goal; i++) {
                const int row = i / per, col = i % per;
                const int base = area.top() + (row + 1) * rowH - plank;
                const int hh = sh - int((uint(i) * 7) % 4) * sh / 20;
                const QRectF r(x0 + col * (w + g), base - hh, w, hh);
                if (i < done) {
                    nhui_draw_spine(p, r, QString(), ownMark ? mk : nhui_palette(uint(i)), uint(i) * 3);
                } else {
                    p.setPen(QPen(fg, 1.5, Qt::DashLine));
                    p.setBrush(Qt::NoBrush);
                    p.drawRoundedRect(r.adjusted(1.5, 1.5, -1.5, -0.5), 2, 2);
                }
                if (col == 0)
                    p.fillRect(QRect(area.left(), base, area.width(), plank), fg);
            }
        } else {
            const int groups = (goal + 4) / 5;
            int mh = qMin(area.height(), 140), per = 1;
            for (; mh > 14; mh -= 2) {
                per = qMax(1, int(area.width() / (mh * 0.9)));
                const int rows = (groups + per - 1) / per;
                if (rows * mh + (rows - 1) * mh / 4 <= area.height()) break;
            }
            const qreal gw = mh * 0.9;
            const int rows = (groups + per - 1) / per;
            const qreal x0 = area.left() + (area.width() - qMin(groups, per) * gw + mh * 0.2) / 2;
            const qreal y0 = area.top() + (area.height() - (rows * mh + (rows - 1) * mh / 4.0)) / 2;
            for (int i = 0; i < goal; i++) {
                const int g = i / 5, k = i % 5;
                const qreal gx = x0 + (g % per) * gw, gy = y0 + (g / per) * mh * 1.25;
                // A little wobble, the same every time, so it looks drawn by hand.
                const qreal j1 = ((i * 37) % 7 - 3) * mh / 90.0, j2 = ((i * 53) % 7 - 3) * mh / 90.0;
                if (i < done) p.setPen(QPen(mk, qMax(2.5, mh / 14.0), Qt::SolidLine, Qt::RoundCap));
                else          p.setPen(QPen(QColor(120, 120, 120), 2, Qt::DotLine, Qt::RoundCap));
                if (k < 4) {
                    const qreal x = gx + k * mh * 0.16;
                    p.drawLine(QPointF(x + j1, gy + qAbs(j2)), QPointF(x - j2, gy + mh - qAbs(j1)));
                } else {
                    p.drawLine(QPointF(gx - mh * 0.1, gy + mh * 0.78 + j1), QPointF(gx + mh * 0.6, gy + mh * 0.18 + j2));
                }
            }
        }
        p.restore();
    }

    void paintDefault() {
        QPainter p(this);
        const QRect in = paintFrame(p, rect(), look, qBound(14, qMin(width(), height()) / 10, 26));
        const QColor fg = look.fg(), mk = look.mark(), bg = look.kind == NHUILook::Inverted ? Qt::black : Qt::white;
        const QDate t = QDate::currentDate();
        const QString period = monthly ? nhui_locale().toString(t, QStringLiteral("MMMM")) : QString::number(t.year());
        const QString value = nhui_tr("%1 of %2").arg(done).arg(goal);
        const QString caption = nhui_tr("books in %1").arg(period);
        const int pct = qMin(100, done * 100 / goal);
        const bool ring = display == QLatin1String("ring")
                       || (display != QLatin1String("bar") && in.width() < in.height() * 2);

        if (ring) {
            // The ring on the left (or alone when narrow), text beside it.
            const int d = qMin(in.height(), in.width());
            const bool besides = in.width() - d - 24 > 120;
            // Alone in a tall widget: the words go under the ring.
            const QFont uf = nhui_font(false, NHUI_BODY);
            const int uh = QFontMetrics(uf).height();
            const bool under = !besides && in.height() - d >= uh + 12;
            const QRect circle(besides ? in.left() : in.left() + (in.width() - d) / 2,
                               in.top() + (in.height() - d - (under ? uh + 12 : 0)) / 2, d, d);
            const int w = qMax(6, d / 11);
            const QRectF arc = QRectF(circle).adjusted(w / 2.0 + 1, w / 2.0 + 1, -w / 2.0 - 1, -w / 2.0 - 1);
            p.save();
            p.setRenderHint(QPainter::Antialiasing);
            p.setBrush(Qt::NoBrush);
            p.setPen(QPen(fg, 2)); // the track: two thin rings
            p.drawEllipse(arc.adjusted(-w / 2.0, -w / 2.0, w / 2.0, w / 2.0));
            p.drawEllipse(arc.adjusted(w / 2.0, w / 2.0, -w / 2.0, -w / 2.0));
            if (pct > 0) {
                p.setPen(QPen(mk, w, Qt::SolidLine, Qt::FlatCap));
                p.drawArc(arc, 90 * 16, -pct * 360 * 16 / 100);
            }
            p.restore();
            // The count inside the ring; the words beside it when there is room.
            const QRectF inner = arc.adjusted(w, w, -w, -w);
            const QString big = QString::number(done);
            const QRect side = in.adjusted(d + 24, 0, 0, 0);
            if (under) {
                p.setFont(uf);
                p.setPen(fg);
                p.drawText(QRect(in.left(), circle.bottom() + 12, in.width(), uh), Qt::AlignHCenter | Qt::AlignTop,
                           QFontMetrics(uf).elidedText(caption, Qt::ElideRight, in.width()));
            }
            p.setPen(mk);
            const QFont bf = nhui_font(false, nhui_fit(big, nhui_font(false, 0, true), int(inner.width() * 0.8),
                                                       nhui_cap(int(inner.height() * (besides ? 0.45 : 0.36))), 12), true);
            p.setFont(bf);
            if (besides) {
                p.drawText(inner, Qt::AlignCenter, big);
            } else {
                // No room beside the ring: "of N" goes under the count.
                const QFont of = nhui_font(false, NHUI_SMALL);
                const int bh = QFontMetrics(bf).height(), oh = QFontMetrics(of).height();
                const qreal top = inner.center().y() - (bh + oh) / 2.0;
                p.drawText(QRectF(inner.left(), top, inner.width(), bh), Qt::AlignCenter, big);
                p.setPen(fg);
                p.setFont(of);
                p.drawText(QRectF(inner.left(), top + bh, inner.width(), oh), Qt::AlignHCenter | Qt::AlignTop,
                           nhui_tr("of %1").arg(goal));
            }
            if (besides) {
                const QFont vf = nhui_font(false, nhui_fit(value, nhui_font(false, 0, true), side.width(),
                                                           nhui_cap(qBound(20, side.height() / 4, 48)), 14), true);
                const int lh = QFontMetrics(vf).height();
                p.setFont(vf);
                p.drawText(QRect(side.left(), side.center().y() - lh, side.width(), lh), nhui_side() | Qt::AlignBottom, value);
                const QFont cf = nhui_font(false, NHUI_BODY);
                p.setPen(fg);
                p.setFont(cf);
                p.drawText(QRect(side.left(), side.center().y() + 6, side.width(), QFontMetrics(cf).height()),
                           nhui_side() | Qt::AlignTop, QFontMetrics(cf).elidedText(caption, Qt::ElideRight, side.width()));
            }
        } else {
            // A bar: the count with its period beside it, the bar below.
            const QRect mid(in.left(), in.top(), in.width(), in.height() - 34);
            const QFont vf = nhui_font(false, nhui_fit(value, nhui_font(false, 0, true), in.width() * 3 / 5,
                                                       qMin(mid.height() * 10 / 12, nhui_cap(64)), 14), true);
            p.setPen(mk);
            p.setFont(vf);
            const QFontMetrics vm(vf);
            // The count and the bar as one group, centred top to bottom.
            const int top = in.top() + qMax(0, (in.height() - vm.height() - 12 - 22) / 2);
            const int baseline = top + vm.ascent();
            const int vw = vm.horizontalAdvance(value) + 14;
            const QFont cf = nhui_font(false, NHUI_BODY);
            const int vx = nhui_side_x(mid, vw + QFontMetrics(cf).horizontalAdvance(caption));
            p.drawText(QPoint(vx, baseline), value);
            p.setPen(fg);
            p.setFont(cf);
            p.drawText(QPoint(vx + vw, baseline), // on the count's baseline
                       QFontMetrics(cf).elidedText(caption, Qt::ElideRight, qMax(0, mid.width() - vw)));
            const QRectF br(in.left() + 1, qMin(in.bottom() - 22, top + vm.height() + 12), in.width() - 2, 22);
            nhui_draw_bar(p, br, pct, fg, bg, mk);
        }
    }

private:
    int goal, done = 0;
    bool monthly;
    QString display;
};

// --- week strip / reading calendar

// One box per day, filled when you read that day for at least goal_minutes
// (hatched when you read a little), today drawn heavier, with the current
// streak. With more than 7 days the boxes wrap into weeks, like a small
// calendar heat map.
class NHUIWeek : public NHUIWidget {
public:
    NHUIWeek(QWidget *parent, const QJsonObject &o) : NHUIWidget(parent) {
        count   = qBound(7, o.value(QStringLiteral("days")).toInt(7), 7 * 26);
        fill    = !o.contains(QStringLiteral("days")); // as many weeks as fit
        goalMin = qMax(1, o.value(QStringLiteral("goal_minutes")).toInt(15));
        heading = o.contains(QStringLiteral("title")) ? o.value(QStringLiteral("title")).toString()
                : QString();
    }

    void refresh(NHUIData &data) override {
        days = data.history();
        update();
    }

protected:
    void paintEvent(QPaintEvent*) override {
        if (variant == QLatin1String("chain")) { paintChain(); return; }
        if (variant == QLatin1String("bars"))  { paintBars(); return; }
        if (variant == QLatin1String("year"))  { paintYear(); return; }
        paintDefault();
    }

    // A chain of rings, one a day: whole when you read, broken when you did not.
    void paintChain() {
        QPainter p(this);
        const QRect in = paintFrame(p, rect(), look, qBound(14, qMin(width(), height()) / 10, 24));
        const QColor fg = look.fg(), mk = look.mark();
        const int streak = nhui_streak(days);
        const QDate today = QDate::currentDate();
        const int n = in.width() >= 600 ? 14 : 7;
        const QDate start = today.addDays(1 - today.dayOfWeek() - (n - 7));
        const int kh = nhui_draw_kicker(p, in, !heading.isEmpty() ? heading
                                              : streak > 0 ? nhui_trn("%1-day streak", "1-day streak", streak)
                                                           : nhui_tr("Start a streak today"), fg);
        const QFont lf = nhui_font(false, NHUI_SMALL);
        const int lh = QFontMetrics(lf).height();
        const QRect area = in.adjusted(0, kh + 8, 0, -lh - 6);
        qreal rw = area.width() / (1 + 0.72 * (n - 1));
        const qreal rh = qMin(rw * 0.62, qreal(area.height()));
        rw = qMin(rw, rh / 0.62);
        const qreal step = rw * 0.72, x0 = area.left() + (area.width() - (rw + step * (n - 1))) / 2;
        const qreal cy = area.top() + area.height() / 2.0;
        const qreal lw = qMax(3.0, rh / 6);
        p.save();
        p.setRenderHint(QPainter::Antialiasing);
        p.setBrush(Qt::NoBrush);
        for (int i = 0; i < n; i++) {
            const QDate d = start.addDays(i);
            const QRectF ring = QRectF(x0 + i * step, cy - rh / 2, rw, rh).adjusted(lw / 2, lw / 2, -lw / 2, -lw / 2);
            const int secs = days.value(d);
            if (d > today) {
                p.setPen(QPen(fg, 1.5, Qt::DotLine));
                p.drawEllipse(ring);
            } else if (secs > 0) {
                p.setPen(QPen(mk, secs >= goalMin * 60 ? lw : lw / 2));
                p.drawEllipse(ring);
            } else {
                p.setPen(QPen(fg, 2, Qt::SolidLine, Qt::RoundCap));
                p.drawArc(ring, 50 * 16, 260 * 16); // broken: a gap on the right
            }
            p.setFont(nhui_font(false, NHUI_SMALL, d == today));
            p.setPen(fg);
            p.drawText(QRectF(ring.center().x() - 20, in.bottom() - lh, 40, lh), Qt::AlignCenter,
                       nhui_day_letter(d.dayOfWeek()));
        }
        p.restore();
    }

    // Minutes read each day as bars, the goal as a dashed line.
    void paintBars() {
        QPainter p(this);
        const QRect in = paintFrame(p, rect(), look, qBound(14, qMin(width(), height()) / 10, 24));
        const QColor fg = look.fg(), mk = look.mark();
        const QDate today = QDate::currentDate();
        const int n = in.width() >= 600 ? 14 : 7;
        qint64 total = 0;
        int most = 0;
        for (int i = 0; i < n; i++) {
            const int v = days.value(today.addDays(-i));
            total += v;
            most = qMax(most, v);
        }
        const int kh = nhui_draw_header(p, in, !heading.isEmpty() ? heading
                                               : n == 7 ? nhui_tr("Last 7 days") : nhui_tr("Last 14 days"),
                                        total > 0 ? nhui_duration(total) : QString(), fg);
        const QFont lf = nhui_font(false, NHUI_SMALL);
        const int lh = QFontMetrics(lf).height();
        const QRect area = in.adjusted(0, kh + 10, 0, -lh - 6);
        if (area.height() < 12) return;
        const qreal top = qMax(most, goalMin * 60 * 3 / 2);
        const qreal slot = area.width() / qreal(n), bw = qMin(slot * 0.62, 60.0);
        p.save();
        p.setRenderHint(QPainter::Antialiasing);
        for (int i = 0; i < n; i++) {
            const QDate d = today.addDays(i - n + 1);
            const int v = days.value(d);
            const qreal x = area.left() + i * slot + (slot - bw) / 2;
            const qreal bh = area.height() * v / top;
            if (v > 0) {
                p.setPen(QPen(mk, 2));
                p.setBrush(v >= goalMin * 60 ? QBrush(mk) : QBrush(mk, Qt::BDiagPattern));
                p.drawRoundedRect(QRectF(x, area.bottom() - qMax(4.0, bh), bw, qMax(4.0, bh)), 3, 3);
            }
            p.setPen(fg);
            p.setFont(nhui_font(false, NHUI_SMALL, d == today));
            p.drawText(QRectF(x - 10, in.bottom() - lh, bw + 20, lh), Qt::AlignCenter,
                       nhui_day_letter(d.dayOfWeek()));
        }
        const qreal gy = area.bottom() - area.height() * goalMin * 60 / top;
        p.setPen(QPen(fg, 1.5, Qt::DashLine));
        p.drawLine(QPointF(area.left(), gy), QPointF(area.right(), gy));
        p.setPen(QPen(fg, 2));
        p.drawLine(QPointF(area.left(), area.bottom() + 1), QPointF(area.right(), area.bottom() + 1));
        p.restore();
    }

    // The year so far, a column per week, as many weeks as fit.
    void paintYear() {
        QPainter p(this);
        const QRect in = paintFrame(p, rect(), look, qBound(14, qMin(width(), height()) / 10, 24));
        const QColor fg = look.fg();
        const QDate today = QDate::currentDate();
        int readDays = 0;
        for (auto it = days.lowerBound(QDate(today.year(), 1, 1)); it != days.end(); ++it)
            if (it.value() > 0) readDays++;
        const int kh = nhui_draw_header(p, in, heading.isEmpty() ? QString::number(today.year()) : heading,
                                        nhui_trn("%1 days", "1 day", readDays), fg);
        const QRect area = in.adjusted(0, kh + 10, 0, 0);
        const int g = 3;
        const int cell = qMin(22, (area.height() - 6 * g) / 7);
        if (cell < 5) return;
        const int weeks = qMin(53, (area.width() + g) / (cell + g));
        const QDate monday = today.addDays(1 - today.dayOfWeek()).addDays(-7 * (weeks - 1));
        const int x0 = area.left() + (area.width() - (weeks * (cell + g) - g)) / 2;
        const int y0 = area.top() + (area.height() - (7 * (cell + g) - g)) / 2;
        p.save();
        p.setRenderHint(QPainter::Antialiasing);
        for (int i = 0; i < weeks * 7; i++) {
            const QDate d = monday.addDays(i);
            if (d > today) break;
            const QRectF c(x0 + (i / 7) * (cell + g), y0 + (i % 7) * (cell + g), cell, cell);
            const int v = days.value(d);
            if (v >= goalMin * 60) { p.setPen(Qt::NoPen); p.setBrush(look.mark()); }
            else if (v > 0)        { p.setPen(Qt::NoPen); p.setBrush(QColor(150, 150, 150)); }
            else                   { p.setPen(QPen(QColor(185, 185, 185), 1)); p.setBrush(Qt::NoBrush); }
            p.drawRoundedRect(c.adjusted(0.5, 0.5, -0.5, -0.5), cell / 5.0, cell / 5.0);
            if (d == today) {
                p.setPen(QPen(fg, 2));
                p.setBrush(Qt::NoBrush);
                p.drawRoundedRect(c.adjusted(-2, -2, 2, 2), cell / 4.0, cell / 4.0);
            }
        }
        p.restore();
    }

    void paintDefault() {
        QPainter p(this);
        const QRect in = paintFrame(p, rect(), look, qBound(14, qMin(width(), height()) / 10, 24));
        const QColor fg = look.fg();
        const int streak = nhui_streak(days);
        const QDate today = QDate::currentDate();
        const QDate monday = today.addDays(1 - today.dayOfWeek());

        // Small: the streak as a big number, this week as a row of dots.
        if (in.width() < 260 && in.height() < 200) {
            const int gap = 6, dot = qMin(24, (in.width() - 6 * gap) / 7);
            const int left = in.left() + (in.width() - (7 * dot + 6 * gap)) / 2;
            paintDays(p, monday, 1, left, in.bottom() - dot, dot, gap, fg, false);
            const QFont cf = nhui_font(false, NHUI_HEAD);
            const int ch = QFontMetrics(cf).height();
            const QRect num(in.left(), in.top(), in.width(), in.bottom() - dot - 10 - ch - in.top());
            p.setPen(look.mark());
            p.setFont(nhui_font(false, nhui_fit(QString::number(streak), nhui_font(false, 0, true), in.width(),
                                                qBound(20, nhui_number_px(num.height()), nhui_cap(72)), 20), true));
            // Larger, it needs the space above and below its digits.
            p.drawText(num, nhui_side() | (NHUIText::now().pct > 100 ? Qt::AlignVCenter : Qt::AlignBottom) | Qt::TextDontClip,
                       QString::number(streak));
            p.setPen(fg);
            p.setFont(cf);
            p.drawText(QRect(in.left(), num.bottom() + 2, in.width(), ch), nhui_side() | Qt::AlignVCenter,
                       heading.isEmpty() ? nhui_trn("day streak", "day streak", streak)
                                         : QFontMetrics(cf).elidedText(heading, Qt::ElideRight, in.width()));
            return;
        }

        int top = in.top();
        if (!heading.isEmpty() || streak > 0) {
            const QString s = streak == 1 ? nhui_trn("%1 days", "1 day", 1) : nhui_trn("%1-day streak", "1-day streak", streak);
            top += (heading.isEmpty() ? nhui_draw_kicker(p, in, streak > 0 ? s : QString(), fg)
                                      : nhui_draw_header(p, in, heading, streak > 0 ? s : QString(), fg)) + 12;
        }

        // Weeks run Monday to Sunday, ending with the current one. One week
        // has its day letters under it; more have them on top, as a header.
        const int gap = qBound(4, in.width() / 60, 14);
        const int letterH = QFontMetrics(nhui_font(false, NHUI_SMALL)).height() + 6;
        const int sideW = qMin(96, (in.width() - 6 * gap) / 7);
        int weeks = (count + 6) / 7;
        if (fill)
            weeks = qBound(1, (in.bottom() - top - letterH + gap) / (sideW + gap), 26);
        int side = qMin(sideW, (in.bottom() - top - letterH - (weeks - 1) * gap) / weeks);
        if (side < 6)
            return;
        const int left = in.left() + (in.width() - (7 * side + 6 * gap)) / 2;
        const int usedH = letterH + weeks * side + (weeks - 1) * gap;
        int y = top + qMax(0, (in.bottom() - top - usedH) / 2);
        const QDate start = monday.addDays(-7 * (weeks - 1));
        if (weeks > 1) {
            paintLetters(p, left, y, side, gap, letterH, fg);
            y += letterH;
        }
        paintDays(p, start, weeks, left, y, side, gap, fg, false);
        if (weeks == 1)
            paintLetters(p, left, y + side + 6, side, gap, letterH, fg);
    }

    void paintLetters(QPainter &p, int left, int y, int side, int gap, int h, const QColor &fg) {
        const QDate today = QDate::currentDate();
        p.setPen(fg);
        for (int i = 0; i < 7; i++) {
            p.setFont(nhui_font(false, NHUI_SMALL, i + 1 == today.dayOfWeek()));
            p.drawText(QRect(left + i * (side + gap), y, side, h - 6), Qt::AlignHCenter | Qt::AlignVCenter,
                       nhui_day_letter(i + 1));
        }
    }

    // A box per day: filled when you met the goal, hatched for a little,
    // heavier for today, dotted for days still to come.
    void paintDays(QPainter &p, const QDate &start, int weeks, int left, int top, int side, int gap,
                   const QColor &fg, bool) {
        const QDate today = QDate::currentDate();
        const QColor mk = look.mark();
        p.save();
        p.setRenderHint(QPainter::Antialiasing);
        const qreal radius = qMin(4.0, side / 5.0);
        for (int i = 0; i < weeks * 7; i++) {
            const QDate d = start.addDays(i);
            const QRectF box(left + (i % 7) * (side + gap) + 1, top + (i / 7) * (side + gap) + 1, side - 2, side - 2);
            if (d > today) {
                p.setPen(QPen(fg, 1, Qt::DotLine));
                p.setBrush(Qt::NoBrush);
            } else {
                const int secs = days.value(d);
                // Days read are drawn in the mark colour, outline included; empty days stay fg.
                p.setPen(QPen(secs > 0 ? mk : fg, d == today ? qMin(4, qMax(2, side / 8)) : (side < 16 ? 1.5 : 2)));
                if (secs >= goalMin * 60) p.setBrush(mk);
                else if (secs > 0)        p.setBrush(QBrush(mk, Qt::BDiagPattern));
                else                      p.setBrush(Qt::NoBrush);
            }
            p.drawRoundedRect(box, radius, radius);
        }
        p.restore();
    }

private:
    int count, goalMin;
    bool fill;
    QString heading;
    QMap<QDate, int> days;
};

NHUI_MAKER(stats) { return new NHUIStats(parent, o); }
NHUI_MAKER(goal) { return new NHUIGoal(parent, o); }
NHUI_MAKER(week) { return new NHUIWeek(parent, o); }
