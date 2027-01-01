// Widgets about the time and the device: clock, calendar, battery.

#include "common.h"

// --- clock

// Time and (optionally) date, sized to fill the widget, refreshed on the
// minute while Home is visible. "time": false makes it a date widget.
class NHUIClock : public NHUIWidget {
public:
    NHUIClock(QWidget *parent, const QJsonObject &o) : NHUIWidget(parent) {
        showDate = o.value(QStringLiteral("date")).toBool(true);
        showTime = o.value(QStringLiteral("time")).toBool(true);
        align    = nhui_align(o, Qt::AlignHCenter);
        // "hours": "12" or "24"; anything else follows the Kobo's language.
        const QString hrs = o.value(QStringLiteral("hours")).toVariant().toString();
        hours = hrs == QLatin1String("12") ? 12 : hrs == QLatin1String("24") ? 24 : 0;
    }
    ~NHUIClock() override { NHUIMinute::leave(this); }

protected:
    void showEvent(QShowEvent *ev) override { NHUIWidget::showEvent(ev); tick(); NHUIMinute::follow(this, [this] { tick(); }); }
    void hideEvent(QHideEvent *ev) override { NHUIWidget::hideEvent(ev); NHUIMinute::leave(this); }

    bool twelveHour() const {
        if (hours) return hours == 12;
        return nhui_locale().timeFormat(QLocale::ShortFormat).contains(QLatin1Char('a'), Qt::CaseInsensitive);
    }

    void paintEvent(QPaintEvent*) override {
        if (showTime && variant == QLatin1String("analog")) { paintAnalog(); return; }
        if (showTime && variant == QLatin1String("words"))  { paintWords(); return; }
        if (showTime && variant == QLatin1String("flip"))   { paintFlip(); return; }
        paintDefault();
    }

    // The date for under a clock: in full when it fits, shorter when not.
    static QString dateFor(const QFont &f, int width) {
        const QLocale loc = nhui_locale();
        const QDate d = QDate::currentDate();
        const QString full = nhui_date(d, "dddd, d MMMM");
        return QFontMetrics(f).horizontalAdvance(full) <= width ? full : nhui_date(d, "ddd d MMM");
    }

    void paintAnalog() {
        QPainter p(this);
        const QRect r = paintFrame(p, rect(), look, qBound(10, height() / 10, 24));
        const QColor fg = look.fg(), mk = look.mark();
        const QTime now = QTime::currentTime();
        const QFont df = nhui_font(false, NHUI_HEAD), wf = nhui_font(true, NHUI_TITLE, true);
        const int dh = QFontMetrics(df).height();
        const bool wide = showDate && r.width() > r.height() * 8 / 5;
        const bool under = showDate && !wide && r.height() - qMin(r.width(), r.height()) < dh + 8 ? false
                         : showDate && !wide;
        const int dia = wide ? qMin(r.height(), r.width() * 2 / 5) : qMin(r.width(), r.height() - (under ? dh + 8 : 0));
        const QPointF c = wide ? QPointF(r.left() + dia / 2.0, r.center().y())
                               : QPointF(r.center().x(), r.top() + (r.height() - dia - (under ? dh + 8 : 0)) / 2.0 + dia / 2.0);
        const qreal R = dia / 2.0 - 2;
        p.save();
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(QPen(fg, qMax(2.0, dia / 45.0)));
        p.setBrush(Qt::NoBrush);
        p.drawEllipse(c, R, R);
        for (int k = 0; k < 12; k++) {
            const qreal a = qDegreesToRadians(k * 30.0), len = R * (k % 3 == 0 ? 0.16 : 0.08);
            const QPointF dir(qSin(a), -qCos(a));
            p.setPen(QPen(fg, qMax(1.5, dia / (k % 3 == 0 ? 40.0 : 70.0)), Qt::SolidLine, Qt::FlatCap));
            p.drawLine(c + dir * (R * 0.9), c + dir * (R * 0.9 - len));
        }
        const qreal ha = qDegreesToRadians((now.hour() % 12 + now.minute() / 60.0) * 30), ma = qDegreesToRadians(now.minute() * 6.0);
        p.setPen(QPen(mk, qMax(3.0, dia / 18.0), Qt::SolidLine, Qt::RoundCap));
        p.drawLine(c, c + QPointF(qSin(ha), -qCos(ha)) * (R * 0.5));
        p.setPen(QPen(mk, qMax(2.0, dia / 30.0), Qt::SolidLine, Qt::RoundCap));
        p.drawLine(c, c + QPointF(qSin(ma), -qCos(ma)) * (R * 0.76));
        p.setPen(Qt::NoPen);
        p.setBrush(mk);
        p.drawEllipse(c, qMax(3.0, dia / 26.0), qMax(3.0, dia / 26.0));
        p.restore();
        p.setPen(fg);
        if (wide) {
            const QRect t = r.adjusted(dia + 24, 0, 0, 0);
            const QLocale loc = nhui_locale();
            const QString day = nhui_capital(loc.dayName(QDate::currentDate().dayOfWeek(), QLocale::LongFormat));
            const QString rest = nhui_date(QDate::currentDate(), "d MMMM");
            const int wh = QFontMetrics(wf).height();
            const int y = t.top() + (t.height() - wh - dh) / 2;
            p.setFont(wf);
            p.drawText(QRect(t.left(), y, t.width(), wh), Qt::AlignLeft | Qt::AlignVCenter,
                       QFontMetrics(wf).elidedText(day, Qt::ElideRight, t.width()));
            p.setFont(df);
            p.drawText(QRect(t.left(), y + wh, t.width(), dh), Qt::AlignLeft | Qt::AlignVCenter,
                       QFontMetrics(df).elidedText(rest, Qt::ElideRight, t.width()));
        } else if (under) {
            p.setFont(df);
            p.drawText(QRect(r.left(), int(c.y() + dia / 2.0) + 8, r.width(), dh), Qt::AlignHCenter | Qt::AlignVCenter,
                       dateFor(df, r.width()));
        }
    }

    // The time in words, to the nearest five minutes.
    void paintWords() {
        static const char *const nums[] = { "twelve", "one", "two", "three", "four", "five", "six",
                                            "seven", "eight", "nine", "ten", "eleven" };
        static const char *const mins[] = { "%1 o\u2019clock", "five past %1", "ten past %1", "quarter past %1", "twenty past %1",
                                            "twenty-five past %1", "half past %1", "twenty-five to %1", "twenty to %1",
                                            "quarter to %1", "ten to %1", "five to %1" };
        const QTime now = QTime::currentTime();
        int m5 = (now.minute() + 2) / 5, hour = now.hour();
        if (m5 == 12) { m5 = 0; hour++; }
        if (m5 >= 7) hour++;
        // A language may name the hour after it instead ("halb elf"), as %2.
        QString text = nhui_tr(mins[m5]);
        text = nhui_capital(text.replace(QStringLiteral("%1"), nhui_tr(nums[hour % 12]))
                                .replace(QStringLiteral("%2"), nhui_tr(nums[(hour + 1) % 12])));
        QPainter p(this);
        const QRect r = paintFrame(p, rect(), look, qBound(12, height() / 10, 24));
        const QFont df = nhui_font(false, NHUI_HEAD);
        const int dh = showDate && r.height() > 110 ? QFontMetrics(df).height() + 6 : 0;
        const QRect t(r.left(), r.top(), r.width(), r.height() - dh);
        int px = nhui_fit_wrapped(text, nhui_font(true, 0, true), t, qMin(t.height() * 10 / 24, 72), 16);
        // No word may be wider than the widget.
        for (const QString &word : text.split(QLatin1Char(' ')))
            px = qMin(px, nhui_fit(word, nhui_font(true, 0, true), t.width(), px, 12));
        const QFont f = nhui_font(true, px, true);
        // The words and the date as one group, centred.
        const QRect need = QFontMetrics(f).boundingRect(t, int(Qt::TextWordWrap | align), text);
        const int y = t.top() + qMax(0, (t.height() - need.height()) / 2) + dh / 2;
        p.setPen(look.mark());
        p.setFont(f);
        p.drawText(QRect(t.left(), y - dh / 2 + (dh ? 0 : 0), t.width(), need.height()), int(Qt::TextWordWrap | align), text);
        if (dh) {
            p.setPen(look.fg());
            p.setFont(df);
            p.drawText(QRect(r.left(), y - dh / 2 + need.height() + 6, r.width(), dh - 6), align | Qt::AlignVCenter,
                       dateFor(df, r.width()));
        }
    }

    // Two split cards, like a flip clock.
    void paintFlip() {
        QPainter p(this);
        const QRect r = paintFrame(p, rect(), look, qBound(10, height() / 10, 24));
        const QTime now = QTime::currentTime();
        const bool h12 = twelveHour();
        const QString hh = h12 ? QString::number(now.hour() % 12 == 0 ? 12 : now.hour() % 12) : now.toString(QStringLiteral("HH"));
        const QString mm = now.toString(QStringLiteral("mm"));
        const QFont df = nhui_font(false, NHUI_HEAD);
        const int dh = showDate && r.height() > 120 ? QFontMetrics(df).height() + 8 : 0;
        const int gap = qMax(8, r.width() / 30), apW = h12 ? 44 : 0;
        int ch = r.height() - dh;
        const int cw = qMin((r.width() - gap - apW) / 2, ch * 9 / 10);
        ch = qMin(ch, cw * 13 / 10);
        const int x0 = r.left() + (r.width() - 2 * cw - gap - apW) / 2, y0 = r.top() + (r.height() - ch - dh) / 2;
        const bool dark = look.kind == NHUILook::Inverted;
        // The digits take the widget's own mark colour when it has one; else they stay knocked out of the card.
        const bool ownMark = look.tintColour().isValid() && !look.cardTinted();
        const QColor card = dark ? Qt::white : QColor(0x1e, 0x1e, 0x1e), ink = ownMark ? look.mark() : dark ? Qt::black : Qt::white;
        const QColor split = dark ? QColor(Qt::black) : (look.bg().alpha() ? look.bg() : QColor(Qt::white));
        p.save();
        p.setRenderHint(QPainter::Antialiasing);
        for (int k = 0; k < 2; k++) {
            const QRectF c(x0 + k * (cw + gap), y0, cw, ch);
            p.setPen(Qt::NoPen);
            p.setBrush(card);
            p.drawRoundedRect(c, qMin(cw, ch) / 10.0, qMin(cw, ch) / 10.0);
            const QString t = k == 0 ? hh : mm;
            p.setFont(nhui_font(false, nhui_fit(t, nhui_font(false, 0, true), int(cw * 0.86), int(ch * 0.8), 14), true));
            p.setPen(ink);
            p.drawText(c, Qt::AlignCenter, t);
            const qreal sl = qMax(2.0, ch / 60.0);
            p.fillRect(QRectF(c.left(), c.center().y() - sl / 2, c.width(), sl), split);
            p.setPen(Qt::NoPen);
            p.setBrush(split);
            p.drawEllipse(QPointF(c.left(), c.center().y()), ch / 28.0, ch / 28.0);
            p.drawEllipse(QPointF(c.right(), c.center().y()), ch / 28.0, ch / 28.0);
        }
        p.restore();
        if (h12) {
            p.setPen(look.fg());
            p.setFont(nhui_font(false, NHUI_SMALL, true));
            p.drawText(QRect(x0 + 2 * cw + gap + 6, y0, apW, ch), Qt::AlignLeft | Qt::AlignBottom,
                       now.hour() < 12 ? nhui_tr("AM") : nhui_tr("PM"));
        }
        if (dh) {
            p.setPen(look.fg());
            p.setFont(df);
            p.drawText(QRect(r.left(), y0 + ch + 8, r.width(), dh - 8), Qt::AlignHCenter | Qt::AlignVCenter, dateFor(df, r.width()));
        }
    }

    void paintDefault() {
        const QDateTime now = QDateTime::currentDateTime();
        const QLocale loc = nhui_locale();
        // (Qt 6 puts a narrow space before AM that Kobo's fonts lack.)
        const QString t = !hours ? loc.toString(now.time(), loc.timeFormat(QLocale::ShortFormat)).replace(QChar(0x202f), QLatin1Char(' '))
                        : hours == 12 ? loc.toString(now.time(), QStringLiteral("h:mm AP"))
                                      : now.time().toString(QStringLiteral("HH:mm"));
        const QString d = nhui_date(now.date(), "dddd, d MMMM yyyy");

        QPainter p(this);
        const QRect r = paintFrame(p, rect(), look, qBound(10, height() / 10, 24));
        p.setPen(look.mark());
        if (!showTime) {
            // Date only: as large as fits, wrapping if it must.
            const int px = nhui_fit_wrapped(d, nhui_font(true, 0), r, qMin(r.height() * 10 / 24, nhui_cap(72)), 16);
            p.setFont(nhui_font(true, px));
            p.drawText(r, align | Qt::AlignVCenter | Qt::TextWordWrap, d);
            return;
        }
        const int timeH = showDate ? r.height() * 72 / 100 : r.height();
        // A font's line height is about 1.2 times its pixel size.
        const int timePx = nhui_fit(t, nhui_font(false, 0, true), r.width(), qMin(timeH * 10 / 12, nhui_cap(220)), 20);
        const QFont tf = nhui_font(false, timePx, true);
        // The date in full when it fits at a readable size, shorter when not.
        QString date = d;
        int datePx = qBound(NHUI_SMALL, timePx / 4, 40);
        if (showDate) {
            datePx = nhui_fit(d, nhui_font(false, 0), r.width(), datePx, NHUI_SMALL);
            if (QFontMetrics(nhui_font(false, datePx)).horizontalAdvance(d) > r.width()) {
                date = nhui_date(now.date(), "ddd d MMM");
                datePx = nhui_fit(date, nhui_font(false, 0), r.width(), qBound(NHUI_SMALL, timePx / 4, 40), 12);
            }
        }
        const QFont df = nhui_font(false, datePx);
        // Time and date as one group, centred in the widget.
        const int th = QFontMetrics(tf).height() * 9 / 10;
        const int dh = showDate ? QFontMetrics(df).height() + 2 : 0;
        const int top = r.top() + qMax(0, (r.height() - th - dh) / 2);
        p.setFont(tf);
        p.drawText(QRect(r.left(), top, r.width(), th), align | Qt::AlignVCenter, t);
        if (showDate) {
            p.setPen(look.fg());
            p.setFont(df);
            p.drawText(QRect(r.left(), top + th + 2, r.width(), dh), align | Qt::AlignTop, date);
        }
    }

private:
    // Redraws only when what it says changes: every five minutes for the time
    // in words, once a day for the date alone.
    void tick() {
        const QDateTime now = QDateTime::currentDateTime();
        const int minutes = now.time().hour() * 60 + now.time().minute();
        const QPair<QDate, int> says(now.date(), !showTime ? 0 : variant == QLatin1String("words") ? (minutes + 2) / 5 : minutes);
        if (says == said) return;
        said = says;
        update();
    }

    bool showDate, showTime;
    int hours = 0; // 12, 24, or 0 to follow the Kobo
    Qt::Alignment align;
    QPair<QDate, int> said;
};

// --- calendar

// This month, Monday first, today circled, and a mark under each day you read
// (solid when you met goal_minutes). Two of its variants show the books you read
// instead: bars across the days, or each day's cover.
class NHUICalendar : public NHUIWidget {
public:
    NHUICalendar(QWidget *parent, const QJsonObject &o) : NHUIWidget(parent) {
        goalMin = qMax(1, o.value(QStringLiteral("goal_minutes")).toInt(15));
        marks   = o.value(QStringLiteral("marks")).toBool(true);
    }
    ~NHUICalendar() override { qDeleteAll(arts); }

    void refresh(NHUIData &data) override {
        days = data.history();
        if (withBooks()) {
            // This month, and this week where it starts in the last one.
            const QDate today = QDate::currentDate();
            read = data.bookHistory(qMin(QDate(today.year(), today.month(), 1), today.addDays(1 - today.dayOfWeek())));
            QStringList ids;
            for (const QMap<QString, int> &day : read)
                for (auto it = day.begin(); it != day.end(); ++it)
                    if (!ids.contains(it.key())) ids << it.key();
            const QHash<QString, NHUIBook> found = data.booksById(ids);
            books.clear();
            index.clear();
            for (const QString &id : ids) {
                index.insert(id, books.size());
                books << found.value(id);
            }
            nhui_sync_arts(arts, books);
        }
        update();
    }

protected:
    // A tap opens the book it lands on, and holding shows its menu.
    void mousePressEvent(QMouseEvent *ev) override {
        if (!withBooks()) { NHUIWidget::mousePressEvent(ev); return; }
        pressed = hits.at(ev->position().toPoint());
        hold.press(this, pressed, hits.rectAt(ev->position().toPoint()));
        ev->accept();
    }
    void mouseReleaseEvent(QMouseEvent *ev) override {
        if (!withBooks()) { NHUIWidget::mouseReleaseEvent(ev); return; }
        ev->accept();
        const QString id = hits.at(ev->position().toPoint());
        const bool held = hold.release();
        if (!id.isEmpty() && id == pressed && !held)
            nhui_open_book(id, this);
        pressed.clear();
    }

    void paintEvent(QPaintEvent*) override {
        if (variant == QLatin1String("tearoff")) { paintTearoff(); return; }
        if (withBooks() && paintBooks()) return;
        paintDefault();
    }

    bool withBooks() const { return variant == QLatin1String("bars") || variant == QLatin1String("covers"); }

    // The month, or this week when it is too short for it, with the books in
    // the days. False when it is too small for either.
    bool paintBooks() {
        hits.clear();
        const bool covers = variant == QLatin1String("covers");
        const QDate today = QDate::currentDate();
        const QDate first(today.year(), today.month(), 1);
        const int kh = QFontMetrics(nhui_font(false, NHUI_HEAD)).height();
        const int lh = QFontMetrics(nhui_font(false, NHUI_SMALL)).height() + 4;
        const int pad = qBound(14, qMin(width(), height()) / 14, 26);

        QPainter p(this);
        const QRect in = paintFrame(p, rect(), look, pad);
        const int cw = in.width() / 7;
        int top = in.top() + kh + 8 + lh, space = in.bottom() - top;
        int weeks = (first.dayOfWeek() - 1 + today.daysInMonth() + 6) / 7;
        QDate start = first.addDays(1 - first.dayOfWeek());
        bool month = true, heading = true;
        if (cw < 40 || space / weeks < (covers ? 58 : 46)) {
            month = false;
            weeks = 1;
            start = today.addDays(1 - today.dayOfWeek());
            if (space < 60) { // the books matter more than the month's name
                heading = false;
                top -= kh + 8;
                space += kh + 8;
            }
        }
        // A week's row is no taller than its covers.
        const int rh = month ? space / weeks : qMin(space, covers ? cw * 3 / 2 : space);
        if (cw < 40 || rh < 46)
            return false; // the frame is painted again, over this one
        const int y0 = month ? top : top + (space - rh) / 2;

        if (heading)
            nhui_draw_kicker(p, in, nhui_date(today, "MMMM yyyy"), look.fg());
        paintLetters(p, in.left(), y0 - lh, cw, lh, look.fg());
        for (int w = 0; w < weeks; w++) {
            const QRect row(in.left(), y0 + w * rh, cw * 7, rh);
            if (covers) paintCoverWeek(p, row, start.addDays(w * 7), month);
            else        paintBarWeek(p, row, start.addDays(w * 7), month);
        }
        return true;
    }

    // A day's books, the most read first.
    QStringList readOn(const QDate &d) const {
        const QMap<QString, int> day = read.value(d);
        QStringList ids = day.keys();
        std::stable_sort(ids.begin(), ids.end(), [&day](const QString &a, const QString &b) { return day.value(a) > day.value(b); });
        return ids;
    }

    // "40m" or "3h", short enough for a corner.
    static QString shortTime(int secs) {
        const int m = qMax(1, secs / 60);
        return m < 60 ? nhui_tr("%1m").arg(m) : nhui_tr("%1h").arg((m + 30) / 60);
    }

    // The cover of each day's book, with a second one behind it and the time
    // read in the corner. Days without a book show their number.
    void paintCoverWeek(QPainter &p, const QRect &row, const QDate &monday, bool month) {
        const QDate today = QDate::currentDate();
        const int cw = row.width() / 7;
        const QFont df = nhui_font(false, qMin(NHUI_BODY, qMax(14, qMin(cw, row.height()) * 4 / 10)));
        const QRect room(0, 0, cw - 12, row.height() - 10);
        const int peek = qMax(3, room.width() / 14);
        const QSize size = nhui_cover_rect(room.adjusted(0, 0, -peek, -peek)).size();
        for (int i = 0; i < 7; i++) {
            const QDate d = monday.addDays(i);
            if (month && d.month() != today.month()) continue;
            const QRect cell(row.left() + i * cw, row.top(), cw, row.height());
            const QStringList ids = readOn(d);
            if (ids.isEmpty()) {
                paintDay(p, cell, d, df, look.fg());
                continue;
            }
            const QRect c(QPoint(cell.center().x() - size.width() / 2, cell.center().y() - size.height() / 2), size);
            if (ids.size() > 1) {
                const QRect back = c.translated(peek, peek);
                arts[index.value(ids[1])]->paint(p, back);
                hits.add(back, ids[1]);
            }
            arts[index.value(ids[0])]->paint(p, c);
            hits.add(c, ids[0]);
            p.save();
            p.setRenderHint(QPainter::Antialiasing);
            if (d == today) {
                p.setPen(QPen(look.mark(), 4));
                p.setBrush(Qt::NoBrush);
                p.drawRect(QRectF(c).adjusted(-1, -1, 1, 1));
            }
            if (marks && size.width() >= 44) {
                const QFont tf = nhui_font(false, qBound(14, size.width() / 5, NHUI_SMALL), true);
                const QFontMetrics fm(tf);
                const QString t = shortTime(qMax(days.value(d), read.value(d).value(ids[0])));
                const qreal bh = fm.height() + 2, bw = qMax(bh, qreal(fm.horizontalAdvance(t)) + 12);
                const QRectF b(qMin(c.right() + 7.0, cell.right() + 1.0) - bw, qMax(c.top() - 6.0, row.top() + 0.0), bw, bh);
                p.setPen(QPen(Qt::black, 1.5));
                p.setBrush(Qt::white);
                p.drawRoundedRect(b, bh / 2, bh / 2);
                p.setFont(tf);
                p.drawText(b, Qt::AlignCenter, t);
            }
            p.restore();
        }
    }

    // A bar for each book across the days it was read, as in KOReader. A
    // square end means it goes on in the next or previous week.
    void paintBarWeek(QPainter &p, const QRect &row, const QDate &monday, bool month) {
        const QDate today = QDate::currentDate();
        const int cw = row.width() / 7;
        const auto shown = [&](const QDate &d) { return !month || d.month() == today.month(); };
        const auto has = [&](const QDate &d, const QString &id) { return shown(d) && read.value(d).contains(id); };

        const int numPx = qBound(15, qMin(cw, row.height()) * 3 / 10, NHUI_BODY);
        const QFont nf = nhui_font(false, numPx);
        const int nh = QFontMetrics(nf).height() + 4;
        const int room = row.height() - nh - 6;
        const int lanes = qMax(1, qMin(3, room / 21));
        const int bh = qBound(6, (room - (lanes - 1) * 3) / lanes, 34);

        p.save();
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(QPen(look.fg(), 1));
        p.setOpacity(0.35);
        p.drawLine(row.left(), row.top(), row.right(), row.top());
        p.setOpacity(1);
        for (int i = 0; i < 7; i++) {
            const QDate d = monday.addDays(i);
            if (!shown(d)) continue;
            const QRectF num(row.left() + i * cw, row.top() + 2, cw, nh);
            if (d == today) {
                const qreal w = qMax(qreal(nh), QFontMetrics(nf).horizontalAdvance(QString::number(d.day())) + 14.0);
                p.setPen(Qt::NoPen);
                p.setBrush(look.mark());
                p.drawRoundedRect(QRectF(num.center().x() - w / 2, num.top(), w, nh), nh / 2.0, nh / 2.0);
            }
            p.setPen(d == today ? nhui_ink_on(look.mark()) : look.fg());
            p.setFont(nf);
            p.drawText(num, Qt::AlignCenter, QString::number(d.day()));
            // Read before the books were kept: a mark, as in the plain month.
            const int secs = marks && d <= today && read.value(d).isEmpty() ? days.value(d) : 0;
            if (secs > 0) {
                const bool met = secs >= goalMin * 60;
                p.setPen(met ? QPen(Qt::NoPen) : QPen(look.mark(), 1.5));
                p.setBrush(met ? QBrush(look.mark()) : QBrush(Qt::NoBrush));
                p.drawRoundedRect(QRectF(num.center().x() - cw * 0.2, num.bottom() + 4, cw * 0.4, 5), 2.5, 2.5);
            }
        }

        QList<QDate> freeFrom; // per lane, the first day with room
        for (int l = 0; l < lanes; l++) freeFrom << monday;
        for (int i = 0; i < 7; i++) {
            const QDate d = monday.addDays(i);
            if (!shown(d)) continue;
            for (const QString &id : readOn(d)) {
                if (i > 0 && has(d.addDays(-1), id)) continue; // part of a bar already there
                int lane = 0;
                while (lane < lanes && freeFrom[lane] > d) lane++;
                if (lane == lanes) continue; // no room
                int n = 1;
                while (i + n < 7 && has(d.addDays(n), id)) n++;
                freeFrom[lane] = d.addDays(n);

                const bool before = has(d.addDays(-1), id), after = has(d.addDays(n), id);
                const QRectF bar(row.left() + i * cw + (before ? 0 : 4), row.top() + nh + 4 + lane * (bh + 3),
                                 n * cw - (before ? 0 : 4) - (after ? 0 : 4), bh);
                const int at = index.value(id);
                const QColor tone = nhui_tone(arts, at);
                const qreal r = qMin(bh / 2.0, 8.0);
                QPainterPath path;
                path.setFillRule(Qt::WindingFill);
                path.addRoundedRect(bar, r, r);
                if (before) path.addRect(QRectF(bar.left(), bar.top(), r, bar.height()));
                if (after)  path.addRect(QRectF(bar.right() - r, bar.top(), r, bar.height()));
                p.setPen(Qt::NoPen);
                p.setBrush(tone);
                p.drawPath(path);
                hits.add(bar.toRect(), id);
                if (bh >= 18) {
                    const QFont tf = nhui_font(false, qBound(14, bh * 6 / 10, NHUI_SMALL), true);
                    p.setFont(tf);
                    p.setPen(nhui_ink_on(tone));
                    const QRectF tr = bar.adjusted(8, 0, -6, 0);
                    p.drawText(tr, Qt::AlignVCenter | Qt::AlignLeft,
                               QFontMetrics(tf).elidedText(books[at].title, Qt::ElideRight, int(tr.width())));
                }
            }
        }
        p.restore();
    }

    // A desk calendar page: the month on a bound strip, the day huge.
    // A desk tear-off calendar, drawn as the object itself: the red header is
    // the top of the calendar, the binding rings stand up out of it, and the
    // day's sheet hangs below with the edges of the next sheets showing.
    // Bare is the calendar alone; the other styles stand it on their card
    // (black for Dark, cream for Paper), whose colours it then takes.
    void paintTearoff() {
        QPainter p(this);
        QRect area = rect();
        if (look.framed())
            area = paintFrame(p, rect(), look, qBound(8, qMin(width(), height()) / 16, 16), true);
        p.setRenderHint(QPainter::Antialiasing);
        const bool dark = look.kind == NHUILook::Inverted;
        const QColor ink = dark ? Qt::white : Qt::black;
        const QColor paper = dark ? QColor(Qt::black) : look.kind == NHUILook::Paper ? look.bg() : QColor(Qt::white);
        const qreal lw = qMax(2, look.border);
        const QDate today = QDate::currentDate();
        const QLocale loc = nhui_locale();

        const int sheets = area.height() >= 150 ? 3 : 2;
        const qreal step = 3.5;
        const qreal band = qBound(28.0, area.height() * 0.24, 64.0);
        const qreal rw = qBound(9.0, band * 0.3, 16.0), rh = band * 0.85;
        const qreal over = rh * 0.42; // how far the rings stand above the calendar
        const QRectF page = QRectF(area).adjusted(lw / 2, over + lw / 2, -lw / 2 - sheets * step, -lw / 2 - sheets * step);
        const qreal rad = qBound(6, look.radius, 16);

        // The sheets under today's, then today's.
        p.setPen(QPen(ink, lw * 0.75));
        p.setBrush(paper);
        for (int k = sheets; k >= 1; k--)
            p.drawRoundedRect(page.translated(k * step, k * step), rad, rad);
        QPainterPath shape;
        shape.addRoundedRect(page, rad, rad);
        p.setPen(Qt::NoPen);
        p.drawPath(shape);

        // The header: the calendar's top, square where it meets the sheet.
        const QRectF head(page.left(), page.top(), page.width(), band);
        p.save();
        p.setClipPath(shape);
        p.setBrush(nhui_accent());
        p.drawRect(head);
        p.restore();
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(ink, lw));
        p.drawPath(shape);
        p.drawLine(QPointF(page.left(), head.bottom()), QPointF(page.right(), head.bottom()));

        // Rings: through a hole in the header, up over its top edge.
        const int nr = 2; // the month sits between them
        const qreal inset = qMax(rw * 2.0, page.width() * 0.18);
        QList<qreal> xs;
        for (int i = 0; i < nr; i++)
            xs.append(page.left() + inset + (page.width() - 2 * inset) * i / qMax(1, nr - 1));
        for (const qreal x : xs) {
            p.setPen(Qt::NoPen);
            p.setBrush(paper);
            p.drawEllipse(QPointF(x, page.top() + rh - over - rw * 0.15), rw * 0.62, rw * 0.62);
            p.setPen(QPen(ink, 2));
            p.setBrush(QColor(90, 90, 90));
            p.drawRoundedRect(QRectF(x - rw / 2, page.top() - over, rw, rh), rw / 2, rw / 2);
        }

        // The month in the header, clear of the rings.
        const QString month = nhui_capital(loc.monthName(today.month(), QLocale::LongFormat));
        const qreal ringIn = inset + rw;
        const QRectF mr = head.adjusted(ringIn, over * 0.6, -ringIn, 0);
        const QFont mf = nhui_font(false, nhui_fit(month, nhui_font(false, 0, true), int(mr.width()),
                                                   qBound(14, int((head.height() - over * 0.6) * 0.62), NHUI_HEAD + 6), 12), true);
        p.setFont(mf);
        p.setPen(Qt::white);
        p.drawText(mr, Qt::AlignCenter, month);

        // The day, as big as the sheet allows, and its name under it.
        const QFont wf = nhui_font(false, NHUI_HEAD);
        const int wh = QFontMetrics(wf).height();
        const QRectF body = QRectF(page.left() + 10, head.bottom() + 4, page.width() - 20, page.bottom() - head.bottom() - 8);
        const bool weekday = body.height() > wh * 3;
        const QRectF num = body.adjusted(0, 0, 0, weekday ? -wh : 0);
        const QString day = QString::number(today.day());
        // The sheet is always paper, so the day takes the mark colour only when it is the widget's own.
        p.setPen(look.tintColour().isValid() && !look.cardTinted() ? look.mark() : ink);
        p.setFont(nhui_font(false, nhui_fit(day, nhui_font(false, 0, true), int(num.width()), qBound(20, int(num.height() * 0.92), 220), 18), true));
        p.drawText(num, Qt::AlignCenter, day);
        if (weekday) {
            p.setPen(ink);
            p.setFont(wf);
            p.drawText(QRectF(body.left(), body.bottom() - wh, body.width(), wh), Qt::AlignCenter,
                       nhui_capital(loc.dayName(today.dayOfWeek(), QLocale::LongFormat)));
        }
    }

    void paintDefault() {
        QPainter p(this);
        const QRect in = paintFrame(p, rect(), look, qBound(14, qMin(width(), height()) / 14, 26));
        const QColor fg = look.fg();
        const QDate today = QDate::currentDate();
        const QDate first(today.year(), today.month(), 1);
        const QLocale loc = nhui_locale();
        const int lead = first.dayOfWeek() - 1; // Monday first
        const int weeks = (lead + today.daysInMonth() + 6) / 7;
        const int kh = QFontMetrics(nhui_font(false, NHUI_HEAD)).height();
        const int cw = in.width() / 7;
        const int monthRh = (in.bottom() - in.top() - kh - 8) / (weeks + 1);

        if (cw >= 34 && monthRh >= 28) {
            // The month.
            nhui_draw_kicker(p, in, nhui_date(today, "MMMM yyyy"), fg);
            const int top = in.top() + kh + 8;
            paintLetters(p, in.left(), top, cw, monthRh, fg);
            const QFont df = nhui_font(false, qMin(NHUI_BODY, qMax(14, qMin(cw, monthRh) * 4 / 10)));
            for (int d = 1; d <= today.daysInMonth(); d++) {
                const int i = lead + d - 1;
                paintDay(p, QRect(in.left() + (i % 7) * cw, top + (1 + i / 7) * monthRh, cw, monthRh),
                         QDate(today.year(), today.month(), d), df, fg);
            }
        } else if (cw >= 30) {
            // Too short for the month: this week, Monday to Sunday.
            nhui_draw_kicker(p, in, nhui_date(today, "MMMM yyyy"), fg);
            const int top = in.top() + kh + 8;
            const int lh = QFontMetrics(nhui_font(false, NHUI_SMALL)).height() + 4;
            const int rh = qMin(cw, in.bottom() - top - lh);
            const int y = top + qMax(0, (in.bottom() - top - lh - rh) / 2);
            paintLetters(p, in.left(), y, cw, lh, fg);
            const QFont df = nhui_font(false, qMin(NHUI_BODY, qMax(14, qMin(cw, rh) * 4 / 10)));
            const QDate monday = today.addDays(1 - today.dayOfWeek());
            for (int i = 0; i < 7; i++)
                paintDay(p, QRect(in.left() + i * cw, y + lh, cw, rh), monday.addDays(i), df, fg);
        } else {
            // Narrow: today, like a page torn from a desk calendar.
            const QFont sf = nhui_font(false, NHUI_HEAD);
            const int sh = QFontMetrics(sf).height();
            const QString day = QString::number(today.day());
            const int numH = qMin(in.height() - 2 * sh - 8, in.width() * 6 / 5);
            const QFont nf = nhui_font(false, nhui_fit(day, nhui_font(false, 0, true), in.width(),
                                                       qBound(24, numH * 10 / 12, nhui_cap(140)), 20), true);
            const int nh = QFontMetrics(nf).height() * 9 / 10;
            const int y = in.top() + qMax(0, (in.height() - 2 * sh - nh) / 2);
            p.setPen(fg);
            p.setFont(sf);
            p.drawText(QRect(in.left(), y, in.width(), sh), Qt::AlignHCenter | Qt::AlignVCenter,
                       QFontMetrics(sf).elidedText(nhui_capital(loc.dayName(today.dayOfWeek(), QLocale::LongFormat)), Qt::ElideRight, in.width()));
            p.setFont(nf);
            p.setPen(look.mark());
            p.drawText(QRect(in.left(), y + sh, in.width(), nh), Qt::AlignHCenter | Qt::AlignVCenter, day);
            p.setPen(fg);
            p.setFont(sf);
            p.drawText(QRect(in.left(), y + sh + nh, in.width(), sh), Qt::AlignHCenter | Qt::AlignVCenter,
                       QFontMetrics(sf).elidedText(nhui_capital(loc.monthName(today.month(), QLocale::LongFormat)), Qt::ElideRight, in.width()));
        }
    }

    void paintLetters(QPainter &p, int left, int top, int cw, int h, const QColor &fg) {
        const QLocale loc = nhui_locale();
        p.setPen(fg);
        p.setFont(nhui_font(false, NHUI_SMALL));
        for (int i = 0; i < 7; i++)
            p.drawText(QRect(left + i * cw, top, cw, h), Qt::AlignCenter, nhui_day_letter(i + 1));
    }

    // A day's number in cell, circled when it is today, with a mark under it
    // when you read that day (solid when you met goal_minutes).
    void paintDay(QPainter &p, const QRect &cell, const QDate &date, const QFont &df, const QColor &fg) {
        const QColor mk = look.mark(), bg = nhui_ink_on(mk); // bg: what reads on today's circle
        const QDate today = QDate::currentDate();
        const bool isToday = date == today;
        const int s = qMin(cell.width(), cell.height()) - 4;
        p.save();
        p.setRenderHint(QPainter::Antialiasing);
        if (isToday) {
            p.setPen(Qt::NoPen);
            p.setBrush(mk);
            p.drawEllipse(QRectF(cell.center().x() - s / 2.0, cell.center().y() - s / 2.0, s, s));
        }
        p.setPen(isToday ? bg : fg);
        p.setFont(df);
        const QFontMetrics fm(df);
        // Lift the number a little when a mark goes under it.
        const int secs = marks && date <= today ? days.value(date) : 0;
        const int markH = qMax(3, s / 12);
        const QRect numR = secs > 0 ? cell.adjusted(0, 0, 0, -markH - 2) : cell;
        p.drawText(numR, Qt::AlignCenter, QString::number(date.day()));
        if (secs > 0) {
            const qreal w = s * 0.4;
            const QRectF m(cell.center().x() - w / 2, cell.center().y() + fm.ascent() / 2.0 - markH / 2.0 + 2, w, markH);
            p.setPen(secs >= goalMin * 60 ? Qt::NoPen : QPen(isToday ? bg : mk, 1.5));
            p.setBrush(secs >= goalMin * 60 ? QBrush(isToday ? bg : mk) : QBrush(Qt::NoBrush));
            p.drawRoundedRect(m, markH / 2.0, markH / 2.0);
        }
        p.restore();
    }

private:
    int goalMin;
    bool marks;
    QMap<QDate, int> days;

    // For bars and covers.
    QMap<QDate, QMap<QString, int>> read;
    QList<NHUIBook> books;
    QList<NHUICoverArt*> arts;  // one for each of books
    QHash<QString, int> index;  // where a ContentID is in both
    NHUIHits hits;
    NHUIHold hold;
    QString pressed;
};

// --- battery

// Charge level and whether it is charging, from the kernel's power supply
// ("path" overrides the sysfs folder). Rechecked every few minutes while Home
// is visible.
class NHUIBattery : public NHUIWidget {
public:
    NHUIBattery(QWidget *parent, const QJsonObject &o) : NHUIWidget(parent) {
        path = o.value(QStringLiteral("path")).toString();
        timer.setInterval(5 * 60 * 1000);
        QObject::connect(&timer, &QTimer::timeout, this, [this] { check(); });
    }

    void refresh(NHUIData &) override { check(); }

protected:
    void showEvent(QShowEvent *ev) override { NHUIWidget::showEvent(ev); timer.start(); }
    void hideEvent(QHideEvent *ev) override { NHUIWidget::hideEvent(ev); timer.stop(); }

    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        const QRect in = paintFrame(p, rect(), look, qBound(12, qMin(width(), height()) / 8, 24));
        const QColor fg = look.fg();
        const QString value = level < 0 ? QStringLiteral("\u2014") : QStringLiteral("%1%").arg(level);
        const QString caption = level < 0 ? nhui_tr("Battery") : status;
        const bool wide = in.width() > in.height() * 3 / 2;
        const QFont cf = nhui_font(false, NHUI_BODY);
        const int chh = QFontMetrics(cf).height();

        // The glyph and the text as one group, centred: the glyph on the left
        // when wide, on top otherwise.
        QRect glyph, text;
        if (wide) {
            const int gh = qMin(qMin(in.height() * 6 / 10, in.width() / 4), 96);
            const int tw = qMin(in.width() - gh * 2 - 20, nhui_cap(260));
            glyph = QRect(in.left(), in.center().y() - gh / 2, gh * 2, gh);
            text = QRect(glyph.right() + 20, in.top(), tw, in.height());
        } else {
            const int gh = qMin(qMin(in.height() / 4, in.width() / 3), 80);
            const int vh = nhui_cap(qMin(72, in.width() / 3)) * 12 / 10;
            const int top = in.top() + qMax(0, (in.height() - gh - 14 - vh - chh) / 2);
            glyph = QRect(in.left(), top, gh * 2, gh);
            text = QRect(in.left(), top + gh + 14, in.width(), qMin(in.bottom() - top - gh - 14, vh + chh));
        }
        paintGlyph(p, glyph, fg);

        const QFont vf = nhui_font(false, nhui_fit(value, nhui_font(false, 0, true), text.width(),
                                                   qMin(nhui_number_px(text.height() - chh), nhui_cap(72)), 14), true);
        const int vh = qMin(QFontMetrics(vf).height(), qMax(0, text.height() - chh));
        const int y = text.top() + qMax(0, (text.height() - vh - chh) / 2);
        p.setPen(look.mark());
        p.setFont(vf);
        p.drawText(QRect(text.left(), y, text.width(), vh), Qt::AlignLeft | Qt::AlignVCenter | Qt::TextDontClip, value);
        p.setPen(fg);
        p.setFont(cf);
        p.drawText(QRect(text.left(), y + vh, text.width(), chh), Qt::AlignLeft | Qt::AlignVCenter,
                   QFontMetrics(cf).elidedText(caption, Qt::ElideRight, text.width()));
    }

private:
    void paintGlyph(QPainter &p, const QRect &r, const QColor &fg) {
        const QColor mk = look.mark();
        if (variant == QLatin1String("segments")) {
            // Five bars rising like a signal meter, one for each fifth.
            p.save();
            p.setRenderHint(QPainter::Antialiasing);
            const qreal g = qMax(3.0, r.width() / 22.0), bw = (r.width() - 4 * g) / 5;
            const int on = level <= 0 ? 0 : (level + 19) / 20;
            for (int i = 0; i < 5; i++) {
                const qreal bh = r.height() * (0.36 + 0.16 * i);
                const QRectF b(r.left() + i * (bw + g), r.bottom() - bh, bw, bh);
                p.setPen(QPen(i < on ? mk : fg, 2));
                p.setBrush(i < on ? QBrush(mk) : QBrush(Qt::NoBrush));
                p.drawRoundedRect(b.adjusted(1, 1, -1, -1), 3, 3);
            }
            p.restore();
            return;
        }
        p.save();
        p.setRenderHint(QPainter::Antialiasing);
        const int lw = qMax(2, r.height() / 12);
        const int nub = qMax(4, r.width() / 14);
        const QRectF body = QRectF(r).adjusted(lw / 2.0, lw / 2.0, -nub - lw / 2.0, -lw / 2.0);
        p.setPen(QPen(fg, lw));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(body, lw * 2, lw * 2);
        p.setPen(Qt::NoPen);
        p.setBrush(fg);
        p.drawRoundedRect(QRectF(body.right() + lw / 2.0, body.center().y() - body.height() / 5, nub, body.height() * 2 / 5), 2, 2);
        if (level > 0) {
            const qreal in = lw * 1.5;
            QRectF fill = body.adjusted(in, in, -in, -in);
            fill.setWidth(fill.width() * qMin(level, 100) / 100.0);
            p.setBrush(mk);
            p.drawRoundedRect(fill, lw, lw);
        }
        if (charging) { // a bolt, knocked out of the fill
            const QRectF b = body.adjusted(body.width() * 0.3, body.height() * 0.18, -body.width() * 0.3, -body.height() * 0.18);
            QPolygonF bolt;
            bolt << QPointF(b.left() + b.width() * 0.62, b.top()) << QPointF(b.left() + b.width() * 0.2, b.top() + b.height() * 0.56)
                 << QPointF(b.left() + b.width() * 0.48, b.top() + b.height() * 0.56) << QPointF(b.left() + b.width() * 0.38, b.bottom())
                 << QPointF(b.left() + b.width() * 0.8, b.top() + b.height() * 0.44) << QPointF(b.left() + b.width() * 0.52, b.top() + b.height() * 0.44);
            p.setPen(QPen(look.kind == NHUILook::Inverted ? Qt::black : Qt::white, lw));
            p.setBrush(mk);
            p.drawPolygon(bolt);
        }
        p.restore();
    }

    void check() {
        const int l = level;
        const QString s = status;
        read();
        if (level != l || status != s) update();
    }

    static QString readLine(const QString &file) {
        QFile f(file);
        return f.open(QIODevice::ReadOnly) ? QString::fromLatin1(f.readLine()).trimmed() : QString();
    }

    void read() {
        QString dir = path;
        if (dir.isEmpty()) {
            dir = QStringLiteral("/sys/class/power_supply/battery");
            if (readLine(dir + QStringLiteral("/capacity")).isEmpty()) {
                // Some models name it differently: take the first battery.
                const QDir ps(QStringLiteral("/sys/class/power_supply"));
                for (const QString &e : ps.entryList(QDir::Dirs | QDir::NoDotAndDotDot))
                    if (readLine(ps.filePath(e) + QStringLiteral("/type")) == QLatin1String("Battery")) {
                        dir = ps.filePath(e);
                        break;
                    }
            }
        }
        bool ok = false;
        level = readLine(dir + QStringLiteral("/capacity")).toInt(&ok);
        if (!ok) level = -1;
        const QString s = readLine(dir + QStringLiteral("/status"));
        charging = s == QLatin1String("Charging");
        status = s == QLatin1String("Charging") ? nhui_tr("Charging")
               : s == QLatin1String("Full")     ? nhui_tr("Fully charged")
               : level >= 0 && level <= 15      ? nhui_tr("Low battery")
                                                : nhui_tr("Battery");
    }

    QString path, status;
    int level = -1;
    bool charging = false;
    QTimer timer;
};

NHUI_MAKER(clock) { return new NHUIClock(parent, o); }
NHUI_MAKER(calendar) { return new NHUICalendar(parent, o); }
NHUI_MAKER(battery) { return new NHUIBattery(parent, o); }
