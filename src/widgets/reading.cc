// Widgets about one book: the current read, up next, series next, pace, rediscover.

#include "common.h"

// --- current read

// The book in progress: cover (when the widget is wide enough), title,
// author, progress and time left. Tapping it opens the book.
class NHUICurrent : public NHUIBookWidget {
public:
    NHUICurrent(QWidget *parent, const QJsonObject &o) : NHUIBookWidget(parent) {
        coverMode = nhui_cover_mode(o);
        showTitle = o.value(QStringLiteral("book_title")).toBool(true);
        showAbout = o.value(QStringLiteral("description")).toBool(false);
    }

    void refresh(NHUIData &data) override {
        r = data.reading();
        about = showAbout && r.hasCurrent ? data.description(r.current.id) : QString();
        art.setLarge(variant == QLatin1String("cover"));
        art.set(r.hasCurrent ? r.current : NHUIBook());
        tapBook = r.hasCurrent ? r.current.id : QString();
        update();
    }

protected:
    void paintEvent(QPaintEvent*) override {
        if (r.hasCurrent && variant == QLatin1String("cover")) { paintCover(); return; }
        if (r.hasCurrent && variant == QLatin1String("open") && width() >= 300) { paintOpen(); return; }
        if (r.hasCurrent && variant == QLatin1String("bookmark")) { paintBookmark(); return; }
        if (r.hasCurrent && variant == QLatin1String("big"))      { paintBig(); return; }
        paintDefault();
    }

    // Only the cover, whole and as large as it fits.
    void paintCover() {
        QPainter p(this);
        const QRect in = paintFrame(p, rect(), look, 20);
        QSize s = QSizeF(1000 * art.aspect(), 1000).toSize();
        s.scale(in.size(), Qt::KeepAspectRatio);
        art.paint(p, QRect(QPoint(nhui_side_x(in, s.width()), in.top() + (in.height() - s.height()) / 2), s));
    }

    // An open book: the title on the left page, how far on the right. The
    // page edges under each side grow as you read.
    void paintOpen() {
        QPainter p(this);
        const QRect in = paintFrame(p, rect(), look, qBound(12, width() / 20, 24));
        const QColor fg = look.fg(), mk = look.mark(), bg = look.kind == NHUILook::Inverted ? Qt::black : Qt::white;
        const int pct = r.current.percent;
        const int layers = qBound(2, in.height() / 34, 6), step = 3;
        const int nl = qRound(layers * pct / 100.0), nr = layers - nl;
        const int edge = layers * step;
        const int ph = in.height() - edge, inner = in.width() - 2 * edge;
        // With a cover, the left page takes the cover's own shape and the
        // cover fills it; the right page gets the rest.
        const bool cover = coverMode == 1 || (coverMode < 0 && ph >= 150);
        const qreal aspect = qBound(0.5, art.aspect(), 1.0);
        const int lw = cover ? qMin(qRound(ph * aspect), inner * 11 / 20) : inner / 2;
        const QRect L(in.left() + edge, in.top(), lw, ph), R(L.right() + 1, in.top(), inner - lw, ph);
        p.save();
        p.setRenderHint(QPainter::Antialiasing);
        p.setBrush(bg);
        p.setPen(QPen(mk, 1.5)); // the read pages' edges
        for (int k = nl; k >= 1; k--) p.drawRoundedRect(QRectF(L).translated(-k * step, k * step), 4, 4);
        p.setPen(QPen(fg, 1.5));
        for (int k = nr; k >= 1; k--) p.drawRoundedRect(QRectF(R).translated(k * step, k * step), 4, 4);
        p.setPen(QPen(fg, 2));
        const QRectF lp = QRectF(L).adjusted(1, 1, 0, -1), rp = QRectF(R).adjusted(0, 1, -1, -1);
        p.drawRoundedRect(lp, 4, 4);
        p.drawRoundedRect(rp, 4, 4);
        if (cover) {
            // Fill the page, cropping whatever the clamp leaves over.
            QSize cs(qRound(L.height() * aspect), L.height());
            cs.scale(L.size(), Qt::KeepAspectRatioByExpanding);
            const QRect cr(L.left() + (L.width() - cs.width()) / 2, L.top() + (L.height() - cs.height()) / 2,
                           cs.width(), cs.height());
            QPainterPath clip;
            clip.addRoundedRect(lp, 4, 4);
            p.setClipPath(clip);
            art.paint(p, cr);
            p.setClipping(false);
            p.setBrush(Qt::NoBrush);
            p.setPen(QPen(fg, 2));
            p.drawRoundedRect(lp, 4, 4);
        }
        p.drawLine(QPointF(L.right() + 0.5, L.top() + 1), QPointF(L.right() + 0.5, L.bottom() - 1));
        p.restore();

        const int m = qBound(8, qMin(L.width(), R.width()) / 12, 18);
        QRect rt = R.adjusted(m, m, -m, -m);
        p.setPen(fg);
        if (cover) {
            // The title heads the right page.
            if (showTitle && rt.height() >= 110) {
                const QFont tf = nhui_font(true, qBound(14, rt.width() / 9, NHUI_BODY), true);
                p.setFont(tf);
                const int y = nhui_draw_lines(p, rt, r.current.title, rt.height() >= 200 ? 2 : 1);
                rt.setTop(y + 4);
            }
        } else {
            const QRect lt = L.adjusted(m, m, -m, -m);
            const int tpx = qBound(16, qMin(lt.height() / 4, lt.width() / 6), NHUI_TITLE);
            const QFont tf = nhui_font(true, tpx, true), af = nhui_font(false, qMin(NHUI_SMALL, tpx));
            const int ah = QFontMetrics(af).height();
            p.setFont(tf);
            const bool author = !r.current.author.isEmpty() && lt.height() >= QFontMetrics(tf).height() * 2 + ah + 6;
            const int maxT = qMax(1, (lt.height() - (author ? ah + 6 : 0)) / QFontMetrics(tf).height());
            const int y = showTitle ? nhui_draw_lines(p, lt, r.current.title, qMin(maxT, 4)) + 6 : lt.top();
            if (author || (!showTitle && !r.current.author.isEmpty())) {
                p.setFont(af);
                nhui_draw_lines(p, QRect(lt.left(), y, lt.width(), lt.bottom() - y), r.current.author, 2);
            }
        }
        const QString big = QStringLiteral("%1%").arg(pct);
        const QString sub = r.secondsLeft > 0 ? nhui_tr("%1 left").arg(nhui_duration(r.secondsLeft))
                                              : nhui_tr("read");
        const QFont sf = nhui_font(false, qBound(14, rt.width() / 7, NHUI_SMALL));
        const int sh = rt.height() > 70 ? QFontMetrics(sf).height() : 0;
        const QFont bf = nhui_font(false, nhui_fit(big, nhui_font(false, 0, true), rt.width(),
                                                   qBound(16, (rt.height() - sh) * 10 / 13, nhui_cap(96)), 14), true);
        const int bh = QFontMetrics(bf).height();
        const int top = rt.top() + qMax(0, (rt.height() - bh - sh) / 2);
        p.setFont(bf);
        p.setPen(mk);
        p.drawText(QRect(rt.left(), top, rt.width(), bh), Qt::AlignCenter, big);
        p.setPen(fg);
        if (sh) {
            p.setFont(sf);
            p.drawText(QRect(rt.left(), top + bh, rt.width(), sh), Qt::AlignCenter,
                       QFontMetrics(sf).elidedText(sub, Qt::ElideRight, rt.width()));
        }
    }

    // A ribbon hanging from the top edge, as far down as you have read.
    void paintBookmark() {
        QPainter p(this);
        const int pad = qBound(16, width() / 16, 30);
        QRect in = paintFrame(p, rect(), look, pad);
        const QColor fg = look.fg();
        const int pct = r.current.percent;
        const int rw = qBound(34, in.width() / 9, 60);
        const int top = look.framed() ? look.border : 0;
        const int len = qMax(rw + 12, qRound((height() - top - 10) * pct / 100.0));
        const qreal rx = in.right() - rw + 1, notch = rw * 0.35;
        QPolygonF rib;
        rib << QPointF(rx, top) << QPointF(rx + rw, top) << QPointF(rx + rw, top + len)
            << QPointF(rx + rw / 2.0, top + len - notch) << QPointF(rx, top + len);
        p.save();
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(QPen(Qt::black, 2));
        p.setBrush(nhui_accent());
        p.drawPolygon(rib);
        p.restore();
        const QString ps = QStringLiteral("%1%").arg(pct);
        const QFont pf = nhui_font(false, nhui_fit(ps, nhui_font(false, 0, true), rw - 8, 22, 11), true);
        const int pfh = QFontMetrics(pf).height();
        p.setFont(pf);
        p.setPen(Qt::white);
        p.drawText(QRectF(rx, qMax<qreal>(top + 4, top + len - notch - pfh - 4), rw, pfh), Qt::AlignCenter, ps);

        in.setRight(int(rx) - 16);
        const QFont tf = nhui_font(true, NHUI_TITLE, true), bf = nhui_font(false, NHUI_BODY);
        const int tlh = QFontMetrics(tf).height(), lh = QFontMetrics(bf).height();
        in = nhui_place_cover(p, art, in, coverMode, pad, 2 * tlh + lh + 8);
        p.setPen(fg);
        p.setFont(tf);
        int y = showTitle ? nhui_draw_lines(p, in, r.current.title, qBound(1, (in.height() - lh) / tlh, 3)) : in.top() - 6;
        p.setFont(bf);
        if (!r.current.author.isEmpty() && in.bottom() - y >= lh + 6)
            y = nhui_draw_lines(p, QRect(in.left(), y + 6, in.width(), in.bottom() - y - 6), r.current.author, 1);
        if (r.secondsLeft > 0 && in.bottom() - y >= lh + 12)
            p.drawText(QRect(in.left(), in.bottom() - lh, in.width(), lh), nhui_side() | Qt::AlignVCenter,
                       QFontMetrics(bf).elidedText(nhui_tr("About %1 left").arg(nhui_duration(r.secondsLeft)),
                                                   Qt::ElideRight, in.width()));
    }

    // The percentage, as large as fits, the title and a thin bar under it.
    void paintBig() {
        QPainter p(this);
        const QRect in = paintFrame(p, rect(), look, qBound(14, width() / 16, 28));
        const QColor fg = look.fg(), mk = look.mark(), bg = look.kind == NHUILook::Inverted ? Qt::black : Qt::white;
        const QFont tf = nhui_font(true, NHUI_BODY, true), sf = nhui_font(false, NHUI_SMALL);
        const int th = QFontMetrics(tf).height(), sh = QFontMetrics(sf).height();
        const bool sub = in.height() > 220 && r.secondsLeft > 0;
        const int foot = (showTitle ? th : 0) + 8 + 10 + (sub ? sh + 4 : 0);
        const QRect num(in.left(), in.top(), in.width(), in.height() - foot - 6);
        const QString n = QString::number(r.current.percent);
        const int px = nhui_fit(n + QStringLiteral("%"), nhui_font(false, 0, true), in.width(),
                                qBound(24, nhui_number_px(num.height()), nhui_cap(280)), 20);
        const QFont nf = nhui_font(false, px, true), pcf = nhui_font(false, qMax(16, px * 2 / 5), true);
        const QFontMetrics nm(nf);
        const int base = num.top() + (num.height() + nm.capHeight()) / 2;
        const int nx = nhui_side_x(in, nm.horizontalAdvance(n) + 2 + QFontMetrics(pcf).horizontalAdvance(QLatin1Char('%')));
        p.setPen(mk);
        p.setFont(nf);
        p.drawText(QPoint(nx - px / 20, base), n);
        p.setFont(pcf);
        p.drawText(QPoint(nx + nm.horizontalAdvance(n) + 2, base - nm.capHeight() + QFontMetrics(pcf).capHeight()),
                   QStringLiteral("%"));
        p.setPen(fg);
        int y = in.bottom() - foot + 1;
        if (showTitle) {
            p.setFont(tf);
            p.drawText(QRect(in.left(), y, in.width(), th), nhui_side() | Qt::AlignVCenter,
                       QFontMetrics(tf).elidedText(r.current.title, Qt::ElideRight, in.width()));
            y += th;
        }
        if (sub) {
            p.setFont(sf);
            p.drawText(QRect(in.left(), y, in.width(), sh), nhui_side() | Qt::AlignVCenter,
                       QFontMetrics(sf).elidedText(nhui_tr("About %1 left").arg(nhui_duration(r.secondsLeft)),
                                                   Qt::ElideRight, in.width()));
        }
        nhui_draw_bar(p, QRectF(in.left() + 1, in.bottom() - 10, in.width() - 2, 10), r.current.percent, look.fg(), bg, mk);
    }

    void paintDefault() {
        QPainter p(this);
        const int pad = qBound(16, width() / 16, 30);
        QRect in = paintFrame(p, rect(), look, pad);
        const QColor fg = look.fg();
        const QFont tf = nhui_font(true, NHUI_TITLE, true), bf = nhui_font(false, NHUI_BODY);
        const int tlh = QFontMetrics(tf).height(), lh = QFontMetrics(bf).height();
        p.setPen(fg);
        if (!r.hasCurrent) {
            p.setFont(tf);
            const int y = nhui_draw_lines(p, in, nhui_tr("Nothing in progress"), 2) + 8;
            p.setFont(bf);
            nhui_draw_lines(p, QRect(in.left(), y, in.width(), in.bottom() - y),
                            nhui_tr("Open a book from My Books to see it here."), 4);
            return;
        }
        // Full: title, author, bar, "% read" and time left. Compact (when
        // that does not fit): title and a bar with the percentage beside it.
        const int fullH = 2 * tlh + 8 + lh + 12 + 22 + 12 + 2 * lh;
        const QFont df = nhui_font(false, NHUI_SMALL);
        // A cover above the text leaves room for some of the description.
        in = nhui_place_cover(p, art, in, coverMode, pad, fullH + (about.isEmpty() ? 0 : 10 + 6 * QFontMetrics(df).height()));
        const bool compact = in.height() < fullH;
        const int bottomH = compact ? 22 : 22 + 12 + 2 * lh;
        const int textBottom = in.bottom() - bottomH - 10;

        p.setFont(tf);
        const int titleLines = !compact ? 3 : about.isEmpty() ? qMax(1, (textBottom - in.top()) / tlh) : 1;
        int y = showTitle ? nhui_draw_lines(p, QRect(in.left(), in.top(), in.width(), textBottom - in.top()),
                                            r.current.title, titleLines) + 6
                          : in.top();
        if (!compact && !r.current.author.isEmpty()) {
            p.setFont(bf);
            y = nhui_draw_lines(p, QRect(in.left(), y, in.width(), textBottom - y), r.current.author, 2);
        }
        if (!about.isEmpty()) {
            const int gap = compact ? 2 : 10;
            p.setFont(df);
            nhui_draw_wrapped(p, QRect(in.left(), y + gap, in.width(), textBottom - y - gap), about);
        }

        const QColor mk = look.mark(), bg = look.kind == NHUILook::Inverted ? Qt::black : Qt::white;
        if (compact) {
            p.setFont(bf);
            const QString pct = QStringLiteral("%1%").arg(r.current.percent);
            const int pw = QFontMetrics(bf).horizontalAdvance(pct) + 12;
            const int by = in.bottom() - 22;
            nhui_draw_bar(p, QRectF(in.left() + 1, by, qMax(20, in.width() - pw - 2), 22), r.current.percent, look.fg(), bg, mk);
            p.setPen(fg);
            p.drawText(QRect(in.right() - pw, by - 4, pw, 30), Qt::AlignRight | Qt::AlignVCenter, pct);
            return;
        }
        int by = in.bottom() - 2 * lh - 12 - 22;
        nhui_draw_bar(p, QRectF(in.left() + 1, by, in.width() - 2, 22), r.current.percent, look.fg(), bg, mk);
        p.setFont(bf);
        p.setPen(fg);
        by += 22 + 12;
        p.drawText(QRect(in.left(), by, in.width(), lh), nhui_side(), nhui_tr("%1% read").arg(r.current.percent));
        QString left;
        if (r.secondsLeft > 0)
            left = nhui_tr("About %1 left").arg(nhui_duration(r.secondsLeft));
        if (r.chapterSecondsLeft > 0)
            left += (left.isEmpty() ? QString() : QStringLiteral(" \u00b7 "))
                  + nhui_tr("%1 in chapter").arg(nhui_duration(r.chapterSecondsLeft));
        p.drawText(QRect(in.left(), by + lh, in.width(), lh), nhui_side(),
                   QFontMetrics(bf).elidedText(left, Qt::ElideRight, in.width()));
    }

private:
    int coverMode;
    bool showTitle = true;
    bool showAbout = false; // the description, on the card
    QString about;
    NHUIReading r;
    NHUICoverArt art;
};

// --- up next

// The book to read next, large, with the ones after it numbered where there is
// room: a collection you keep for it, or a pick from your library. Books leave
// when you start them. Tapping one opens it.
class NHUIUpNext : public NHUIWidget {
public:
    NHUIUpNext(QWidget *parent, const QJsonObject &o) : NHUIWidget(parent) {
        collection = o.value(QStringLiteral("collection")).toString();
        heading    = nhui_title(o, nhui_tr("Up next"));
    }
    ~NHUIUpNext() override { qDeleteAll(arts); }

    void refresh(NHUIData &data) override {
        books = data.upNext(collection, 10, series);
        nhui_sync_arts(arts, books);
        update();
    }

protected:
    void mousePressEvent(QMouseEvent *ev) override {
        pressed = hits.at(ev->position().toPoint());
        hold.press(this, pressed, hits.rectAt(ev->position().toPoint()));
        ev->accept();
    }
    void mouseReleaseEvent(QMouseEvent *ev) override {
        ev->accept();
        const QString id = hits.at(ev->position().toPoint());
        const bool held = hold.release();
        if (!id.isEmpty() && id == pressed && !held)
            nhui_open_book(id, this);
        pressed.clear();
    }

    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        hits.clear();
        const int pad = qBound(16, width() / 16, 30);
        QRect in = paintFrame(p, rect(), look, pad);
        p.setPen(look.fg());
        if (!books.isEmpty() && in.width() < 260) { // no room for words beside it
            QRect c = nhui_cover_rect(in);
            c.moveCenter(in.center());
            arts[0]->paint(p, c);
            hits.add(rect(), books[0].id);
            return;
        }
        if (!heading.isEmpty())
            in.setTop(in.top() + nhui_draw_kicker(p, in, heading, look.fg()) + 10);
        if (books.isEmpty()) {
            p.setPen(look.fg());
            p.setFont(nhui_font(false, NHUI_BODY));
            nhui_draw_wrapped(p, in, nhui_tr("No unread books here."));
            return;
        }

        // The rest beside the first book in a wide widget, under it in a tall one.
        QRect first = in, rest;
        const int rowH = qMax(64, QFontMetrics(nhui_font(true, NHUI_BODY, true)).height()
                                  + QFontMetrics(nhui_font(false, NHUI_SMALL)).height() + 10);
        if (books.size() > 1 && in.width() >= 640 && in.height() >= 2 * rowH) {
            const int w = in.width() * 48 / 100;
            rest  = in.adjusted(w + pad, 0, 0, 0);
            first = QRect(in.left(), in.top(), w - pad, in.height());
        } else if (books.size() > 1 && in.height() >= 220 + pad + 2 * rowH) {
            const int rows = qMin(books.size() - 1, (in.height() - 220 - pad) / rowH);
            const int h = qMin(in.height() - pad - rows * rowH, in.width() * coverPart / 100 * 3 / 2);
            rest  = in.adjusted(0, h + pad, 0, 0);
            first = QRect(in.left(), in.top(), in.width(), h);
        }
        paintFirst(p, first, pad);
        if (!rest.isEmpty()) // few books get taller rows
            paintRest(p, rest, qBound(rowH, rest.height() / qMax(1, qMin(books.size() - 1, rest.height() / rowH)), 2 * rowH));
    }

private:
    static const int coverPart = 48; // the first cover's share of the width, at most

    void paintFirst(QPainter &p, const QRect &r, int pad) {
        const NHUIBook &b = books[0];
        hits.add(r, b.id);
        const int h = qMin(r.height(), r.width() * coverPart / 100 * 3 / 2), w = h * 2 / 3;
        const bool right = nhui_side() & Qt::AlignRight; // the cover goes with the text
        arts[0]->paint(p, QRect(right ? r.right() + 1 - w : r.left(), r.top(), w, h));
        const QRect t = right ? r.adjusted(0, 0, -w - pad * 3 / 4, 0) : r.adjusted(w + pad * 3 / 4, 0, 0, 0);
        const QFont tf = nhui_font(true, NHUI_TITLE, true), bf = nhui_font(false, NHUI_BODY);
        const int th = QFontMetrics(tf).height(), bh = QFontMetrics(bf).height();
        p.setPen(look.fg());
        p.setFont(tf);
        const int lines = qBound(1, (t.height() - bh - 6) / th, 4);
        int y = nhui_draw_lines(p, t, b.title, lines) + 6;
        p.setFont(bf);
        for (const QString &s : { b.author, series.isEmpty() ? QString() : nhui_tr("Next in %1").arg(series) })
            if (!s.isEmpty() && t.bottom() - y >= bh - 4)
                y = nhui_draw_lines(p, QRect(t.left(), y, t.width(), t.bottom() - y + 4), s, 2) + 4;
    }

    void paintRest(QPainter &p, const QRect &r, int rowH) {
        const int rows = qMin(books.size() - 1, r.height() / rowH);
        const QFont nf = nhui_font(false, NHUI_BODY), tf = nhui_font(true, NHUI_BODY, true), af = nhui_font(false, NHUI_SMALL);
        const int nw = QFontMetrics(nf).horizontalAdvance(QString::number(rows + 1)) + 14;
        const int ch = rowH - 10, cw = ch * 2 / 3;
        const int th = QFontMetrics(tf).height(), ah = QFontMetrics(af).height();
        for (int i = 1; i <= rows; i++) {
            const QRect row(r.left(), r.top() + (i - 1) * rowH, r.width(), rowH);
            hits.add(row, books[i].id);
            p.setPen(look.fg());
            p.setFont(nf);
            p.drawText(QRect(row.left(), row.top(), nw, ch), Qt::AlignLeft | Qt::AlignVCenter, QString::number(i + 1));
            arts[i]->paint(p, QRect(row.left() + nw, row.top(), cw, ch));
            const int x = row.left() + nw + cw + 14, w = row.right() - x;
            const bool author = !books[i].author.isEmpty();
            int y = row.top() + (ch - th - (author ? ah : 0)) / 2;
            p.setPen(look.fg());
            p.setFont(tf);
            p.drawText(QRect(x, y, w, th), Qt::AlignLeft | Qt::AlignVCenter,
                       QFontMetrics(tf).elidedText(books[i].title, Qt::ElideRight, w));
            p.setFont(af);
            if (author)
                p.drawText(QRect(x, y + th, w, ah), Qt::AlignLeft | Qt::AlignVCenter,
                           QFontMetrics(af).elidedText(books[i].author, Qt::ElideRight, w));
        }
    }

    QString collection, heading, series, pressed;
    QList<NHUIBook> books;
    QList<NHUICoverArt*> arts;
    NHUIHits hits;
    NHUIHold hold;
};

// --- series next

// The next unfinished book in the series you are reading. Tapping opens it.
class NHUISeries : public NHUIBookWidget {
public:
    NHUISeries(QWidget *parent, const QJsonObject &o) : NHUIBookWidget(parent) {
        coverMode = nhui_cover_mode(o);
    }

    void refresh(NHUIData &data) override {
        next = NHUISeriesNext();
        has = data.seriesNext(next);
        art.set(has ? next.book : NHUIBook());
        tapBook = has ? next.book.id : QString();
        update();
    }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        const int pad = qBound(16, width() / 16, 30);
        QRect in = paintFrame(p, rect(), look, pad);
        const QColor fg = look.fg();
        const QFont tf = nhui_font(true, NHUI_TITLE, true), bf = nhui_font(false, NHUI_BODY);
        const int tlh = QFontMetrics(tf).height(), lh = QFontMetrics(bf).height();
        if (has)
            in = nhui_place_cover(p, art, in, coverMode, pad, lh + 10 + 2 * tlh + 8 + 2 * lh);
        int y = in.top() + nhui_draw_kicker(p, in, has ? nhui_tr("Next in %1").arg(next.series)
                                                       : nhui_tr("Next in series"), fg) + 10;
        p.setPen(fg);
        if (!has) {
            p.setFont(bf);
            nhui_draw_lines(p, QRect(in.left(), y, in.width(), in.bottom() - y),
                            next.series.isEmpty()
                                ? nhui_tr("Start a book that is part of a series, and the next one will show up here.")
                                : nhui_tr("You're up to date with %1: there is no later book from it on this device.").arg(next.series),
                            6);
            return;
        }
        const QString sub = (next.number.isEmpty() ? QString() : nhui_tr("Book %1").arg(next.number) + QStringLiteral(" \u00b7 "))
                          + (next.book.status == 1 ? nhui_tr("%1 \u00b7 %2% read").arg(next.book.author).arg(next.book.percent)
                                                   : next.book.author);
        // The title gets what the line under it leaves, up to three lines.
        p.setFont(tf);
        const int titleLines = qBound(1, (in.bottom() - y - lh - 6) / tlh, 3);
        y = nhui_draw_lines(p, QRect(in.left(), y, in.width(), in.bottom() - y), next.book.title, titleLines) + 6;
        p.setFont(bf);
        nhui_draw_lines(p, QRect(in.left(), y, in.width(), in.bottom() - y), sub, 2);
    }

private:
    int coverMode;
    bool has = false;
    NHUISeriesNext next;
    NHUICoverArt art;
};

// --- pace

// When you will finish the current book at your recent reading pace (the
// average of the last "days" days the mod has seen). Tapping opens the book.
class NHUIPace : public NHUIBookWidget {
public:
    NHUIPace(QWidget *parent, const QJsonObject &o) : NHUIBookWidget(parent) {
        window = qBound(3, o.value(QStringLiteral("days")).toInt(14), 90);
        coverMode = nhui_cover_mode(o);
    }

    void refresh(NHUIData &data) override {
        r = data.reading();
        art.set(r.hasCurrent ? r.current : NHUIBook());
        tapBook = r.hasCurrent ? r.current.id : QString();
        const QMap<QDate, int> &days = data.history();
        const QDate today = QDate::currentDate();
        QDate start = today.addDays(1 - window);
        if (!days.isEmpty() && days.firstKey() > start)
            start = days.firstKey(); // do not count days before the mod was installed
        qint64 sum = 0;
        for (auto it = days.lowerBound(start); it != days.end() && it.key() <= today; ++it)
            sum += it.value();
        perDay = int(sum / qMax<qint64>(1, start.daysTo(today) + 1));
        left = r.secondsLeft;
        if (left <= 0 && r.current.percent > 0 && r.currentSpent > 0)
            left = qint64(r.currentSpent) * (100 - r.current.percent) / r.current.percent;
        update();
    }

protected:
    void paintEvent(QPaintEvent*) override {
        const bool ok = r.hasCurrent && left > 0 && perDay >= 60;
        if (ok && variant == QLatin1String("countdown")) { paintCountdown(); return; }
        if (ok && variant == QLatin1String("circled") && paintCircled()) return;
        paintDefault();
    }

    int daysNeeded() const { return int((left + perDay - 1) / perDay); }

    // The days left, as large as fits.
    void paintCountdown() {
        QPainter p(this);
        const QRect in = paintFrame(p, rect(), look, qBound(16, qMin(width(), height()) / 10, 28));
        const QColor fg = look.fg(), mk = look.mark();
        const int need = qMax(1, daysNeeded());
        const QFont sf = nhui_font(false, NHUI_BODY), uf = nhui_font(false, NHUI_HEAD, true);
        const int sh = QFontMetrics(sf).height();
        const bool two = in.height() > 160;
        const QRect num(in.left(), in.top(), in.width(), in.height() - sh * (two ? 2 : 1) - 8);
        const QString n = QString::number(need), unit = nhui_trn("days", "day", need);
        const int uw = QFontMetrics(uf).horizontalAdvance(unit) + 12;
        const QFont nf = nhui_font(false, nhui_fit(n, nhui_font(false, 0, true), num.width() - uw,
                                                   qBound(24, nhui_number_px(num.height()), nhui_cap(240)), 20), true);
        const QFontMetrics nm(nf);
        const int base = num.top() + (num.height() + nm.capHeight()) / 2;
        p.setPen(mk);
        p.setFont(nf);
        const int nx = nhui_side_x(num, nm.horizontalAdvance(n) + uw);
        p.drawText(QPoint(nx, base), n);
        p.setPen(fg);
        p.setFont(uf);
        p.drawText(QPoint(nx + nm.horizontalAdvance(n) + 12, base), unit);
        p.setFont(sf);
        const QFontMetrics fm(sf);
        const int y = in.bottom() - sh * (two ? 2 : 1) + 1;
        p.drawText(QRect(in.left(), y, in.width(), sh), nhui_side() | Qt::AlignVCenter,
                   fm.elidedText(nhui_tr("to finish %1").arg(r.current.title), Qt::ElideRight, in.width()));
        if (two)
            p.drawText(QRect(in.left(), y + sh, in.width(), sh), nhui_side() | Qt::AlignVCenter,
                       fm.elidedText(nhui_tr("at %1 a day").arg(nhui_duration(perDay)), Qt::ElideRight, in.width()));
    }

    // The month you will finish in, the day circled. False when it is too
    // small or too far off to show (nothing is drawn then).
    bool paintCircled() {
        const int need = daysNeeded();
        const QDate today = QDate::currentDate(), finish = today.addDays(need);
        if (need > 300) return false;
        const int pad = qBound(14, qMin(width(), height()) / 14, 26);
        const QDate first(finish.year(), finish.month(), 1);
        const int lead = first.dayOfWeek() - 1, weeks = (lead + finish.daysInMonth() + 6) / 7;
        const int kh = QFontMetrics(nhui_font(false, NHUI_HEAD)).height();
        const QRect guess = rect().adjusted(pad, pad, -pad, -pad);
        if (guess.width() / 7 < 24 || (guess.height() - kh - 8) / (weeks + 1) < 18) return false;
        QPainter p(this);
        const QRect in = paintFrame(p, rect(), look, pad);
        const QColor fg = look.fg(), mk = look.mark();
        nhui_draw_header(p, in, nhui_tr("Done %1").arg(nhui_locale().toString(finish, nhui_tr("ddd d MMM"))),
                         in.width() > 380 ? nhui_date(finish, "MMMM") : QString(), fg);
        const QRect area = in.adjusted(0, kh + 8, 0, 0);
        const int cw = area.width() / 7, rh = area.height() / (weeks + 1);
        const QFont lf = nhui_font(false, NHUI_SMALL), df = nhui_font(false, qMin(NHUI_BODY, qMax(13, qMin(cw, rh) * 4 / 10)));
        p.setPen(fg);
        p.setFont(lf);
        for (int i = 0; i < 7; i++)
            p.drawText(QRect(area.left() + i * cw, area.top(), cw, rh), Qt::AlignCenter, nhui_day_letter(i + 1));
        p.save();
        p.setRenderHint(QPainter::Antialiasing);
        for (int d = 1; d <= finish.daysInMonth(); d++) {
            const QDate date(finish.year(), finish.month(), d);
            const int i = lead + d - 1;
            const QRect cell(area.left() + (i % 7) * cw, area.top() + (1 + i / 7) * rh, cw, rh);
            p.setFont(df);
            p.setPen(date < today ? QColor(150, 150, 150) : fg);
            p.drawText(cell, Qt::AlignCenter, QString::number(d));
            if (date >= today && date < finish) { // days still to read: a dot under
                p.setPen(Qt::NoPen);
                p.setBrush(mk);
                p.drawEllipse(QPointF(cell.center().x() + 0.5, cell.bottom() - qMax(3, rh / 7)), 2, 2);
            }
            if (date == finish) { // circled, as if with a pen
                p.save();
                p.translate(QRectF(cell).center());
                p.rotate(-8);
                const qreal rr = qMin(cw, rh) * 0.56, rw = rr * 1.18;
                p.setPen(QPen(nhui_accent(), qMax(2.5, rh / 9.0), Qt::SolidLine, Qt::RoundCap));
                p.setBrush(Qt::NoBrush);
                p.drawArc(QRectF(-rw, -rr, 2 * rw, 2 * rr), 100 * 16, 330 * 16);
                p.restore();
            }
        }
        p.restore();
        return true;
    }

    void paintDefault() {
        QPainter p(this);
        const int pad = qBound(16, qMin(width(), height()) / 10, 28);
        QRect in = paintFrame(p, rect(), look, pad);
        if (r.hasCurrent && perDay >= 60 && left > 0)
            in = nhui_place_cover(p, art, in, coverMode, pad, 220);
        const QColor fg = look.fg();
        const bool ready = r.hasCurrent && left > 0 && perDay >= 60;
        const QFont sf = nhui_font(false, NHUI_BODY);
        const int sh = QFontMetrics(sf).height(), minBig = 30;
        // As many lines under the date as fit: two, one, or none; on the
        // smallest sizes the heading goes too, the date and one line left.
        int lines = 2;
        bool kicker = true;
        if (ready) {
            const int kh0 = QFontMetrics(nhui_font(false, NHUI_HEAD)).height() + 8;
            while (lines > 0 && in.height() - kh0 - lines * (sh + 4) < minBig) lines--;
            if (lines == 0 && in.height() - sh - 4 >= minBig) { kicker = false; lines = 1; }
        }
        const int kh = kicker ? nhui_draw_kicker(p, in, nhui_tr("At your pace"), fg) + 8 : 0;
        const QRect body = in.adjusted(0, kh, 0, 0);
        p.setPen(fg);
        if (!ready) {
            p.setFont(nhui_font(false, NHUI_BODY));
            nhui_draw_wrapped(p, body, !r.hasCurrent ? nhui_tr("Start a book to see when you will finish it.")
                                                     : nhui_tr("Read for a few days, and the day you will finish %1 will show here.").arg(r.current.title));
            return;
        }
        const int need = int((left + perDay - 1) / perDay);
        const QDate finish = QDate::currentDate().addDays(need);
        const QString when = need <= 1 ? nhui_tr("Tomorrow")
                           : need < 7  ? nhui_date(finish, "dddd")
                           : need < 300 ? nhui_date(finish, "ddd d MMM")
                                        : nhui_date(finish, "MMM yyyy");
        const QRect big(body.left(), body.top(), body.width(), qMax(0, body.height() - lines * (sh + 4)));
        p.setFont(nhui_font(true, nhui_fit(when, nhui_font(true, 0, true), big.width(), qMin(big.height() * 10 / 12, nhui_cap(72)), 18), true));
        p.setPen(look.mark());
        p.drawText(big, nhui_side() | Qt::AlignVCenter, when);
        p.setPen(fg);
        p.setFont(sf);
        const QFontMetrics fm(sf);
        if (lines >= 1)
            p.drawText(QRect(body.left(), body.bottom() - lines * sh, body.width(), sh), nhui_side() | Qt::AlignVCenter,
                       fm.elidedText(nhui_tr("to finish %1").arg(r.current.title), Qt::ElideRight, body.width()));
        if (lines >= 2)
            p.drawText(QRect(body.left(), body.bottom() - sh, body.width(), sh), nhui_side() | Qt::AlignVCenter,
                       fm.elidedText(nhui_tr("%1 a day \u00b7 %2 left").arg(nhui_duration(perDay), nhui_duration(left)),
                                     Qt::ElideRight, body.width()));
    }

private:
    int window, coverMode, perDay = 0;
    qint64 left = 0;
    NHUIReading r;
    NHUICoverArt art;
};

// --- rediscover

// One book from your library to try: unread, put down a while ago
// ("forgotten"), or any unfinished one, a new pick each day. Tapping opens it.
class NHUIRediscover : public NHUIBookWidget {
public:
    NHUIRediscover(QWidget *parent, const QJsonObject &o) : NHUIBookWidget(parent) {
        source = o.value(QStringLiteral("source")).toString(QStringLiteral("unread"));
        pick   = o.value(QStringLiteral("pick")).toString(QStringLiteral("daily"));
        heading = nhui_title(o, source == QLatin1String("forgotten") ? nhui_tr("Pick it back up")
                              : source == QLatin1String("unread")    ? QString()
                                                                     : nhui_tr("Why not this one?"));
        coverMode = nhui_cover_mode(o);
    }

    void refresh(NHUIData &data) override {
        b = NHUIPick();
        has = data.pickBook(source, pick, b);
        art.set(has ? b.book : NHUIBook());
        tapBook = has ? b.book.id : QString();
        update();
    }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        const int pad = qBound(16, width() / 16, 30);
        QRect in = paintFrame(p, rect(), look, pad);
        const QColor fg = look.fg();
        if (has)
            in = nhui_side_cover(p, art, in, coverMode, pad);
        int y = in.top() + (heading.isEmpty() ? 0 : nhui_draw_kicker(p, in, heading, fg) + 10);
        p.setPen(fg);
        if (!has) {
            p.setFont(nhui_font(false, NHUI_BODY));
            nhui_draw_wrapped(p, QRect(in.left(), y, in.width(), in.bottom() - y),
                              source == QLatin1String("forgotten") ? nhui_tr("Nothing set aside: every book you started was opened this month.")
                              : source == QLatin1String("unread")    ? nhui_tr("Every book here has been opened. Time for some new ones!")
                                                                     : nhui_tr("You have finished everything here. Time for new books!"));
            return;
        }
        QString why;
        if (b.book.status == 1)
            why = nhui_tr("%1% read").arg(b.book.percent)
                + (b.when.isValid() ? QStringLiteral(" \u00b7 ") + nhui_tr("last opened %1").arg(nhui_ago(b.when)) : QString());
        else
            why = b.when.isValid() ? nhui_tr("Added %1").arg(nhui_ago(b.when)) : nhui_tr("Not started yet");
        const QFont sf = nhui_font(false, NHUI_BODY);
        const int sh = QFontMetrics(sf).height();
        // In a short card the title stays, and the other lines give way.
        const QFont tf = nhui_font(true, NHUI_TITLE, true);
        const int th = QFontMetrics(tf).height(), room = in.bottom() - y;
        const bool author = room >= th + sh + 8, reason = room >= th + 2 * sh + 12;
        p.setFont(tf);
        y = nhui_draw_wrapped(p, QRect(in.left(), y, in.width(), room - (reason ? 2 * sh + 12 : author ? sh + 8 : 0)), b.book.title) + 8;
        p.setFont(sf);
        if (author)
            y = nhui_draw_wrapped(p, QRect(in.left(), y, in.width(), qMax(0, in.bottom() - y - (reason ? sh + 4 : 0))), b.book.author);
        if (!reason) return;
        p.drawText(QRect(in.left(), in.bottom() - sh, in.width(), sh), nhui_side() | Qt::AlignVCenter,
                   QFontMetrics(sf).elidedText(why, Qt::ElideRight, in.width()));
    }

private:
    QString source, pick, heading;
    int coverMode;
    bool has = false;
    NHUIPick b;
    NHUICoverArt art;
};

NHUI_MAKER(current) { return new NHUICurrent(parent, o); }
NHUI_MAKER(upnext) { return new NHUIUpNext(parent, o); }
NHUI_MAKER(series) { return new NHUISeries(parent, o); }
NHUI_MAKER(pace) { return new NHUIPace(parent, o); }
NHUI_MAKER(rediscover) { return new NHUIRediscover(parent, o); }
