// Widgets that show many books: shelf, year in books, collections, author.

#include "common.h"

// --- shelf

// How far a book is: its percentage, or the time left when asked for and known.
static QString nhui_progress(const NHUIBook &b, bool time) {
    return time && b.secondsLeft > 0 ? nhui_duration(b.secondsLeft) : QStringLiteral("%1%").arg(b.percent);
}

// One book on a shelf: its cover and a progress caption. Tapping opens it.
class NHUICover : public QWidget {
public:
    explicit NHUICover(QWidget *parent) : QWidget(parent) {}

    void setBook(const NHUIBook &b, const QColor &fg, const QColor &mark, bool caption, bool time) {
        book = b;
        this->time = time;
        art.set(b);
        this->fg = fg;
        this->mark = mark;
        captionHeight = caption ? 44 : 0;
        update();
    }

protected:
    int captionHeight = 44;

    // The cover (and its caption under it) centred top to bottom in the cell.
    QRect coverRect() const {
        QRect r = nhui_cover_rect(QRect(0, 0, width(), height() - captionHeight));
        r.moveTop(qMax(0, (height() - r.height() - captionHeight) / 2));
        return r;
    }

    void paintEvent(QPaintEvent*) override {
        if (book.id.isEmpty())
            return;
        const NHUITextScope scope(static_cast<NHUIWidget*>(parentWidget())->textStyle());
        QPainter p(this);
        const QRect r = coverRect();
        art.paint(p, r);
        if (captionHeight == 0)
            return;

        // Caption: a progress bar for books in progress, else a word.
        p.setFont(nhui_font(false, NHUI_SMALL));
        p.setPen(fg);
        const QRect cap(r.left(), r.bottom() + 10, r.width(), captionHeight - 10);
        if (book.status == 1) {
            const QString pct = nhui_progress(book, time);
            const int tw = p.fontMetrics().horizontalAdvance(pct) + 12;
            if (cap.width() - tw < 40) { // no room for a bar worth drawing
                const QString full = time && book.secondsLeft > 0 ? nhui_tr("%1 left").arg(pct) : pct;
                p.drawText(cap, Qt::AlignLeft | Qt::AlignVCenter,
                           p.fontMetrics().horizontalAdvance(full) <= cap.width() ? full : pct);
                return;
            }
            nhui_draw_bar(p, QRectF(cap.left() + 1, cap.center().y() - 6, cap.width() - tw - 2, 12), book.percent,
                          fg, fg == QColor(Qt::white) ? Qt::black : Qt::white, mark);
            p.setPen(fg);
            p.drawText(cap, Qt::AlignRight | Qt::AlignVCenter, pct);
        } else {
            p.drawText(cap, Qt::AlignLeft | Qt::AlignVCenter,
                       book.status == 2 ? nhui_tr("Finished|book") : nhui_tr("New|book"));
        }
    }

    void mousePressEvent(QMouseEvent *ev) override {
        tap.press(book.id.isEmpty() ? QRect() : coverRect(), ev->position().toPoint());
        hold.press(this, coverRect().contains(ev->position().toPoint()) ? book.id : QString(), coverRect());
        ev->accept();
    }
    void mouseReleaseEvent(QMouseEvent *ev) override {
        ev->accept();
        if (tap.release(ev->position().toPoint()) && !hold.release())
            nhui_open_book(book.id, this);
        hold.release();
    }
    NHUIHold hold;

private:
    NHUIBook book;
    NHUICoverArt art;
    NHUITapTracker tap;
    QColor fg = Qt::black, mark = Qt::black;
    bool time = false;
};

// Covers from one source, as many as fit: the column count follows the
// widget's width (about one column per grid cell), the row count its height.
class NHUIShelf : public NHUIWidget {
public:
    NHUIShelf(QWidget *parent, const QJsonObject &o) : NHUIWidget(parent) {
        source     = o.value(QStringLiteral("source")).toString(QStringLiteral("recent"));
        collection = o.value(QStringLiteral("collection")).toString();
        if (!collection.isEmpty() && !o.contains(QStringLiteral("source")))
            source = QStringLiteral("collection");
        columns    = o.value(QStringLiteral("columns")).toInt(0);
        limit      = qBound(0, o.value(QStringLiteral("limit")).toInt(0), int(maxBooks));
        status     = nhui_book_status(o);
        timeLeft   = o.value(QStringLiteral("progress")).toString() == QLatin1String("time");
        excludeCurrent = o.value(QStringLiteral("exclude_current")).toBool(false);
        title      = o.contains(QStringLiteral("title")) ? o.value(QStringLiteral("title")).toString() : defaultTitle();
    }

    void refresh(NHUIData &data) override {
        books = data.books(source, collection, maxBooks + 1, status);
        if (excludeCurrent && data.reading().hasCurrent)
            for (int i = books.size() - 1; i >= 0; i--)
                if (books[i].id == data.reading().current.id) books.removeAt(i);
        while (limit > 0 && books.size() > limit) books.removeLast();
        nhui_sync_arts(arts, books);
        place();
    }
    ~NHUIShelf() override { qDeleteAll(arts); }

protected:
    void resizeEvent(QResizeEvent *ev) override {
        NHUIWidget::resizeEvent(ev);
        place();
    }

    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        const QRect in = paintFrame(p, rect(), look, pad());
        if (!title.isEmpty())
            nhui_draw_kicker(p, in, title, look.fg());
        hits.clear();
        if (!variant.isEmpty() && !books.isEmpty()) {
            const QRect area = in.adjusted(0, titleHeight, 0, 0);
            if      (variant == QLatin1String("spines")) nhui_paint_bookcase(p, area, books, arts, look.mark(), &hits);
            else if (variant == QLatin1String("plank"))  paintPlank(p, area);
            else if (variant == QLatin1String("stack"))  paintStack(p, area);
            else if (variant == QLatin1String("fan"))    paintFan(p, area);
            else if (variant == QLatin1String("list"))   paintList(p, area);
        }
        if (books.isEmpty()) {
            p.setPen(look.fg());
            p.setFont(nhui_font(false, NHUI_BODY));
            p.drawText(in.adjusted(0, titleHeight, 0, 0), nhui_side() | Qt::AlignTop | Qt::TextWordWrap,
                       nhui_tr("No books here yet."));
        }
    }

private:
    static const int gap = 24, captionHeight = 44, maxBooks = 24;
    int titleHeight = 0;

    int pad() const { return look.framed() ? 20 : 0; }

    QString defaultTitle() const {
        if (source == QLatin1String("reading"))    return nhui_tr("Reading now");
        if (source == QLatin1String("new"))        return nhui_tr("Recently added");
        if (source == QLatin1String("unread"))     return nhui_tr("Unread");
        if (source == QLatin1String("finished"))   return nhui_tr("Finished");
        if (source == QLatin1String("collection")) return collection;
        return nhui_tr("Recently read");
    }

    void mousePressEvent(QMouseEvent *ev) override {
        pressed = hits.at(ev->position().toPoint());
        hold.press(this, pressed, hits.rectAt(ev->position().toPoint()));
        ev->accept();
    }
    void mouseReleaseEvent(QMouseEvent *ev) override {
        ev->accept();
        const QString id = hits.at(ev->position().toPoint());
        if (!id.isEmpty() && id == pressed && !hold.release())
            nhui_open_book(id, this);
        hold.release();
        pressed.clear();
    }
    NHUIHold hold;

    // Covers standing on shelves, a ribbon marking how far you are.
    void paintPlank(QPainter &p, const QRect &area) {
        const QColor mk = look.mark();
        const int n = books.size(), plank = 6, rib = 18, gap = 16;
        int bestR = 1;
        double best = -1;
        for (int r = 1; r <= 4; r++) {
            int ch = (area.height() - r * (plank + rib) - (r - 1) * 8) / r;
            if (ch < 60) break;
            int cw = qMin(ch * 2 / 3, area.width());
            const int per = qMax(1, (area.width() + gap) / (cw + gap));
            const int shown = qMin(n, per * r);
            const double score = double(shown) * cw * cw * (1 + 0.05 * shown) * (shown < per * r ? 0.9 : 1.0);
            if (score > best) { best = score; bestR = r; }
        }
        const int rowH = area.height() / bestR;
        int i = 0;
        for (int r = 0; r < bestR; r++) {
            const int base = area.top() + (r + 1) * rowH - plank;
            int ch = base - (area.top() + r * rowH + rib), cw = ch * 2 / 3;
            if (cw > area.width()) { cw = area.width(); ch = cw * 3 / 2; }
            const int top = base - ch;
            const int fit = qMin(n - i, (area.width() + gap) / (cw + gap));
            for (int x = nhui_side_x(area, fit * (cw + gap) - gap); i < n && x + cw <= area.right() + 1; x += cw + gap, i++) {
                const QRect c(x, top, cw, ch);
                arts[i]->paint(p, c);
                hits.add(c, books[i].id);
                if (books[i].status == 1 && c.width() >= 24) { // a ribbon at the percentage along the top; none on tiny covers
                    const qreal rx = c.left() + qBound(4.0, c.width() * books[i].percent / 100.0 - 7, c.width() - 18.0);
                    QPolygonF ribbon;
                    const qreal rt = top - rib + 2, rb = top + ch * 0.2;
                    ribbon << QPointF(rx, rt) << QPointF(rx + 14, rt) << QPointF(rx + 14, rb) << QPointF(rx + 7, rb - 7)
                           << QPointF(rx, rb);
                    p.save();
                    p.setRenderHint(QPainter::Antialiasing);
                    p.setPen(QPen(Qt::black, 2));
                    p.setBrush(nhui_accent());
                    p.drawPolygon(ribbon);
                    p.restore();
                }
            }
            p.fillRect(QRect(area.left(), base, area.width(), plank), mk);
        }
    }

    // Books lying flat in a pile, the newest on the bottom.
    void paintStack(QPainter &p, const QRect &area) {
        const int plank = 6;
        int y = area.bottom() - plank + 1;
        p.fillRect(QRect(area.left(), y, area.width(), plank), look.mark());
        for (int i = 0; i < books.size(); i++) {
            const uint seed = qHash(books[i].id);
            const int t = qBound(28, qRound(qMax(area.height() / 6, 34) * nhui_spine_ratio(books[i]) / 0.15), 58);
            if (y - t < area.top())
                break;
            const int bw = int(area.width() * (0.7 + (seed % 9) * 0.03));
            const int x = area.left() + (area.width() - bw) / 2 + int((int((seed / 9) % 5) - 2) * area.width() * 0.015);
            const QRectF r(qMax(area.left(), x), y - t, qMin(bw, area.width()), t);
            nhui_draw_spine(p, r, books[i].title, nhui_tone(arts, i), seed, true);
            hits.add(r, books[i].id);
            y -= t;
        }
    }

    // Covers spread like a hand of cards, the newest in front, in the middle.
    void paintFan(QPainter &p, const QRect &area) {
        const int n = qMin(int(books.size()), limit > 0 ? qMin(limit, 9) : area.width() > 600 ? 7 : area.width() > 300 ? 5 : 3);
        const qreal spreadMax = n > 1 ? qMin(9.0, 32.0 / n) : 0;
        // Room for the outer cards' tilt: their corners swing out and up.
        const qreal tilt = qSin(qDegreesToRadians(spreadMax * (n - 1) / 2.0));
        int ch = int(area.height() / (1.0 + tilt * 0.9) * 0.94), cw = ch * 2 / 3;
        const int maxW = int(area.width() / (1.0 + 3.0 * tilt + 0.5 * (n - 1)));
        if (cw > maxW) { cw = maxW; ch = cw * 3 / 2; }
        const qreal step = n > 1 ? qMin(cw * 0.62, (area.width() - cw * (1 + 3.0 * tilt)) / (n - 1)) : 0;
        const qreal mid = (n - 1) / 2.0, x0 = area.left() + (area.width() - (cw + step * (n - 1))) / 2.0 + cw / 2.0;
        const qreal spread = n > 1 ? qMin(9.0, 32.0 / n) : 0;
        // Slot k (left to right) gets book order[k]: the newest in the middle.
        QVector<int> slotOf(n);
        for (int b = 0; b < n; b++)
            slotOf[b] = qRound(mid + ((b % 2) ? -(b + 1) / 2 : b / 2));
        QList<int> drawOrder;
        for (int b = n - 1; b >= 0; b--) drawOrder.append(b);
        for (int b : drawOrder) {
            const int k = qBound(0, slotOf[b], n - 1);
            const qreal angle = (k - mid) * spread;
            const qreal cx = x0 + k * step, by = area.center().y() + ch / 2.0 + ch * tilt * 0.3 - qAbs(k - mid) * ch * 0.025;
            QTransform t;
            t.translate(cx, by);
            t.rotate(angle);
            p.save();
            p.setRenderHint(QPainter::SmoothPixmapTransform);
            p.setTransform(t, true);
            arts[b]->paint(p, QRect(-cw / 2, -ch, cw, ch));
            p.restore();
            hits.add(t.mapRect(QRectF(-cw / 2.0, -ch, cw, ch)), books[b].id);
        }
    }

    // One row per book: a small cover, the title and author, and progress.
    void paintList(QPainter &p, const QRect &area) {
        const QColor fg = look.fg(), bg = look.kind == NHUILook::Inverted ? Qt::black : Qt::white;
        const QFont tf = nhui_font(true, nhui_own_sz(24), true), sf = nhui_font(false, NHUI_SMALL);
        const int tlh = QFontMetrics(tf).height(), slh = QFontMetrics(sf).height();
        const int least = NHUIText::now().pct > 100 ? qMax(72, tlh + slh + 24) : 72;
        const int rowH = qBound(least, area.height() / qMax(1, int(books.size())), qMax(least, 132));
        const int rows = qMax(1, qMin(int(books.size()), area.height() / rowH));
        for (int i = 0; i < rows; i++) {
            const QRect r(area.left(), area.top() + i * rowH, area.width(), rowH);
            if (i > 0) {
                p.setPen(QPen(fg, 1));
                p.drawLine(r.left(), r.top(), r.right(), r.top());
            }
            const int chh = rowH - 16, cw = chh * 2 / 3;
            arts[i]->paint(p, QRect(r.left(), r.top() + 8, cw, chh));
            const QRect t = r.adjusted(cw + 16, 8, 0, -8);
            const bool author = !books[i].author.isEmpty() && t.height() >= tlh + 2 * slh + 8;
            const int used = tlh + (author ? slh : 0) + slh + 8;
            int y = t.top() + (t.height() - used) / 2;
            p.setPen(fg);
            p.setFont(tf);
            p.drawText(QRect(t.left(), y, t.width(), tlh), Qt::AlignLeft | Qt::AlignVCenter,
                       QFontMetrics(tf).elidedText(books[i].title, Qt::ElideRight, t.width()));
            y += tlh;
            p.setFont(sf);
            if (author) {
                p.drawText(QRect(t.left(), y, t.width(), slh), Qt::AlignLeft | Qt::AlignVCenter,
                           QFontMetrics(sf).elidedText(books[i].author, Qt::ElideRight, t.width()));
                y += slh;
            }
            y += 8;
            if (books[i].status == 1) {
                const QString pct = nhui_progress(books[i], timeLeft);
                const int pw = QFontMetrics(sf).horizontalAdvance(pct) + 10;
                const int bw = qMin(t.width() - pw, 260);
                nhui_draw_bar(p, QRectF(t.left() + 1, y + slh / 2 - 6, bw, 12), books[i].percent, look.fg(), bg, look.mark());
                p.setPen(fg);
                p.drawText(QRect(t.left() + bw + 10, y, pw, slh), Qt::AlignLeft | Qt::AlignVCenter, pct);
            } else {
                p.drawText(QRect(t.left(), y, t.width(), slh), Qt::AlignLeft | Qt::AlignVCenter,
                           books[i].status == 2 ? nhui_tr("Finished|book") : nhui_tr("New|book"));
            }
            hits.add(r, books[i].id);
        }
    }

    void place() {
        const QRect in = rect().adjusted(pad(), pad(), -pad(), -pad());
        titleHeight = title.isEmpty() ? 0 : QFontMetrics(nhui_font(false, NHUI_HEAD)).height() + 12;
        if (!variant.isEmpty()) { // painted by the shelf itself
            for (NHUICover *c : covers) c->hide();
            update();
            return;
        }
        const int W = in.width(), H = in.height() - titleHeight;
        const int have = qMax(1, qMin(int(books.size()), int(maxBooks)));

        // Try every grid of columns and rows, with and without captions, and
        // keep the one whose covers cover the most of the widget (favouring a
        // few more books a little). Captions need room: they are dropped when
        // the covers would get too small with them.
        int bestC = 1, bestR = 1, bestW = 0;
        bool bestCap = false;
        double best = -1;
        for (int cap = 1; cap >= 0; cap--)
            for (int r = 1; r <= 6; r++)
                for (int c = 1; c <= 10; c++) {
                    if (c * r > have || (columns > 0 && c != columns))
                        continue;
                    const int colW = (W - gap * (c - 1)) / c;
                    const int cellH = (H - gap * (r - 1)) / r;
                    const int w = qMin(colW, (cellH - (cap ? captionHeight : 0)) * 2 / 3);
                    if (w < (cap ? 100 : 56))
                        continue;
                    const double score = double(c * r) * w * w * (1.0 + 0.06 * (c * r - 1)) * (cap ? 1.45 : 1.0);
                    if (score > best) { best = score; bestC = c; bestR = r; bestW = w; bestCap = cap; }
                }
        if (limit > 0) {
            // A number was asked for: every book, as large as they fit. The
            // widget's own pick stays when they'd get too small.
            int w0 = 0;
            for (int cap = 1; cap >= 0 && !w0; cap--)
                for (int c = 1; c <= have; c++) {
                    const int r = (have + c - 1) / c;
                    const int w = qMin((W - gap * (c - 1)) / c, ((H - gap * (r - 1)) / r - (cap ? captionHeight : 0)) * 2 / 3);
                    if (w < (cap ? 100 : 56) || w <= w0) continue;
                    w0 = bestW = w; bestC = c; bestR = r; bestCap = cap; best = 1;
                }
        }
        if (best < 0) { // too short for all that: one row, as tall as it can be
            bestW = qMax(1, qMin(W, H * 2 / 3));
            bestC = qBound(1, columns > 0 ? columns : (W + gap) / (bestW + gap), have);
        }

        // Cells as wide as the covers, left to right, rows centred top to bottom.
        const int cellH = (H - gap * (bestR - 1)) / bestR;
        const int n = bestC * bestR;
        const int x0 = nhui_side_x(in, bestC * bestW + (bestC - 1) * gap);
        while (covers.size() < n)
            covers.append(new NHUICover(this));
        for (int i = 0; i < covers.size(); i++) {
            NHUICover *c = covers[i];
            if (i >= n) { c->hide(); continue; }
            c->setGeometry(x0 + (i % bestC) * (bestW + gap), in.top() + titleHeight + (i / bestC) * (cellH + gap),
                           bestW, cellH);
            c->setBook(i < books.size() ? books[i] : NHUIBook(), look.fg(), look.mark(), bestCap, timeLeft);
            c->show();
        }
        update();
    }

    QString source, collection, title, pressed;
    int columns, limit, status;
    bool excludeCurrent, timeLeft;
    QList<NHUIBook> books;
    QList<NHUICover*> covers;
    QList<NHUICoverArt*> arts;
    NHUIHits hits;
};

// --- year in books

// Covers of every book finished this year (or from another shelf source),
// packed as large as they fit. Tapping a cover opens it.
class NHUIMosaic : public NHUIGridWidget {
public:
    NHUIMosaic(QWidget *parent, const QJsonObject &o) : NHUIGridWidget(parent) {
        source = o.value(QStringLiteral("source")).toString(QStringLiteral("year"));
        arg    = o.value(QStringLiteral("collection")).toString(o.value(QStringLiteral("author")).toString());
        limit  = qBound(1, o.value(QStringLiteral("limit")).toInt(60), 200);
        status = nhui_book_status(o);
        side   = nhui_align(o, Qt::AlignHCenter);
        heading = nhui_title(o, source == QLatin1String("year")
                                    ? nhui_tr("%1 in books").arg(QDate::currentDate().year())
                                    : QString());
    }

    void refresh(NHUIData &data) override {
        grid.setBooks(data.books(source, arg, limit, status));
        update();
    }

protected:
    void paintEvent(QPaintEvent*) override {
        if (variant == QLatin1String("bookcase") && grid.size() > 0) { paintBookcase(); return; }
        paintDefault();
    }

    // The books as spines on shelves.
    void paintBookcase() {
        QPainter p(this);
        const QRect in = paintFrame(p, rect(), look, look.framed() ? 20 : 0);
        const QColor fg = look.fg();
        int top = in.top();
        if (!heading.isEmpty())
            top += nhui_draw_header(p, in, heading, nhui_trn("%1 books", "1 book", grid.size()), fg) + 12;
        NHUIHits hits;
        nhui_paint_bookcase(p, QRect(in.left(), top, in.width(), in.bottom() - top), grid.bookList(), grid.artList(), look.mark(), &hits);
        grid.setRects(hits);
    }

    void paintDefault() {
        QPainter p(this);
        const QRect in = paintFrame(p, rect(), look, look.framed() ? 20 : 0);
        const QColor fg = look.fg();
        int top = in.top();
        if (!heading.isEmpty()) {
            top += nhui_draw_header(p, in, heading, grid.size() == 0 ? QString()
                                    : nhui_trn("%1 books", "1 book", grid.size()), fg) + 12;
        }
        const QRect area(in.left(), top, in.width(), in.bottom() - top);
        if (grid.size() == 0) {
            p.setPen(fg);
            p.setFont(nhui_font(false, NHUI_BODY));
            nhui_draw_wrapped(p, area, source == QLatin1String("year")
                                           ? nhui_tr("Books you finish this year will gather here.")
                                           : nhui_tr("No books here yet."));
            return;
        }
        grid.layoutAll(area, qBound(6, area.width() / 60, 16), side);
        grid.paint(p);
    }

private:
    QString source, arg, heading;
    int limit, status;
    Qt::Alignment side; // the covers'; centred when not chosen
};

// --- collections

// Your collections with their book counts and a fan of covers. Tapping
// one opens it; anywhere else goes to My Books.
class NHUICollections : public NHUIWidget {
public:
    NHUICollections(QWidget *parent, const QJsonObject &o) : NHUIWidget(parent) {
        limit   = qBound(1, o.value(QStringLiteral("limit")).toInt(6), 24);
        byName  = o.value(QStringLiteral("order")).toString() == QLatin1String("name");
        heading = nhui_title(o, QString());
    }

    void refresh(NHUIData &data) override {
        list = data.collections(limit, 3, byName);
        QHash<QString, NHUICoverArt*> before; // the covers already read
        before.swap(arts);
        for (const NHUICollection &c : list)
            for (const NHUIBook &b : c.books) {
                const QString key = c.name + QLatin1Char('\n') + b.id;
                NHUICoverArt *a = before.take(key);
                if (!a) a = new NHUICoverArt;
                a->set(b);
                arts.insert(key, a);
            }
        qDeleteAll(before);
        update();
    }
    ~NHUICollections() override { qDeleteAll(arts); }

protected:
    void paintEvent(QPaintEvent*) override {
        hits.clear();
        if (variant == QLatin1String("folders") && !list.isEmpty()) { paintFolders(); return; }
        paintDefault();
    }

    // Each collection as a tabbed folder, its covers peeking out.
    void paintFolders() {
        QPainter p(this);
        const QRect in = paintFrame(p, rect(), look, qBound(16, qMin(width(), height()) / 12, 26));
        const QColor fg = look.fg(), mk = look.mark();
        const bool dark = look.kind == NHUILook::Inverted;
        int top = in.top();
        if (!heading.isEmpty())
            top += nhui_draw_kicker(p, in, heading, fg) + 10;
        const QRect area(in.left(), top, in.width(), in.bottom() - top);
        const int gap = 16, n = list.size();
        int cols = qBound(1, (area.width() + gap) / (180 + gap), qMax(1, n));
        const int rows = qBound(1, (area.height() + gap) / (120 + gap), qMax(1, (n + cols - 1) / cols));
        cols = qMin(cols, (n + rows - 1) / rows);
        const int fw = (area.width() - gap * (cols - 1)) / cols;
        const int fh = qMin((area.height() - gap * (rows - 1)) / rows, fw * 6 / 5);
        const int y0 = area.top() + (area.height() - (rows * fh + (rows - 1) * gap)) / 2;
        const QColor back = dark ? QColor(0x30, 0x30, 0x30) : QColor(0xe4, 0xdf, 0xd2);
        const QColor front = dark ? QColor(0x45, 0x45, 0x45) : QColor(0xf4, 0xf0, 0xe6);
        for (int i = 0; i < qMin(n, rows * cols); i++) {
            const NHUICollection &c = list[i];
            const QRect f(area.left() + (i % cols) * (fw + gap), y0 + (i / cols) * (fh + gap), fw, fh);
            hits.add(f, c.id);
            const int tabH = qBound(12, fh / 9, 22), tabW = fw * 2 / 5;
            QPainterPath shape;
            shape.addRoundedRect(QRectF(f.left() + 1, f.top() + tabH, f.width() - 2, f.height() - tabH - 1), 8, 8);
            QPainterPath tab;
            tab.addRoundedRect(QRectF(f.left() + 1, f.top() + 1, tabW, tabH * 2), 6, 6);
            shape = shape.united(tab);
            p.save();
            p.setRenderHint(QPainter::Antialiasing);
            p.setPen(QPen(fg, 2));
            p.setBrush(back);
            p.drawPath(shape);
            if (mk != fg) { // the tab takes the colour; without one it stays as it was
                QPainterPath above;
                above.addRect(QRectF(f.left(), f.top(), f.width(), tabH));
                p.fillPath(tab.intersected(above), mk);
                p.strokePath(shape, QPen(fg, 2));
            }
            p.restore();
            const int frontTop = f.top() + tabH + (f.height() - tabH) * 45 / 100;
            const int ch = qMax(24, (frontTop - f.top() - tabH - 6) + (f.bottom() - frontTop) / 2), cw = ch * 2 / 3;
            const int k = qMin(3, int(c.books.size()));
            const int spread = k > 1 ? qMin(cw * 4 / 5, (f.width() - 24 - cw) / (k - 1)) : 0;
            for (int b = 0; b < k; b++)
                if (NHUICoverArt *a = arts.value(c.name + QLatin1Char('\n') + c.books[b].id))
                    a->paint(p, QRect(f.left() + 12 + b * spread, f.top() + tabH + 8 + (b % 2) * 5, cw, ch));
            const QRectF fr(f.left() + 1, frontTop, f.width() - 2, f.bottom() - frontTop);
            p.save();
            p.setRenderHint(QPainter::Antialiasing);
            p.setPen(QPen(fg, 2));
            p.setBrush(front);
            p.drawRoundedRect(fr, 8, 8);
            p.restore();
            const QRect tr = fr.toRect().adjusted(12, 6, -12, -6);
            const QFont nf = nhui_font(true, qBound(16, tr.height() / 3, NHUI_TITLE), true), cf = nhui_font(false, NHUI_SMALL);
            const int nh = QFontMetrics(nf).height();
            const int chh = tr.height() >= nh + QFontMetrics(cf).height() ? QFontMetrics(cf).height() : 0;
            const int ty = tr.top() + (tr.height() - nh - chh) / 2;
            p.setPen(fg);
            p.setFont(nf);
            p.drawText(QRect(tr.left(), ty, tr.width(), nh), Qt::AlignLeft | Qt::AlignVCenter,
                       QFontMetrics(nf).elidedText(c.name, Qt::ElideRight, tr.width()));
            if (chh) {
                p.setFont(cf);
                p.drawText(QRect(tr.left(), ty + nh, tr.width(), chh), Qt::AlignLeft | Qt::AlignVCenter,
                           nhui_trn("%1 books", "1 book", c.count));
            }
        }
    }

    void paintDefault() {
        QPainter p(this);
        const QRect in = paintFrame(p, rect(), look, qBound(16, qMin(width(), height()) / 12, 26));
        const QColor fg = look.fg();
        int top = in.top();
        if (!heading.isEmpty())
            top += nhui_draw_kicker(p, in, heading, fg) + 10;
        p.setPen(fg);
        if (list.isEmpty()) {
            p.setFont(nhui_font(false, NHUI_BODY));
            nhui_draw_wrapped(p, QRect(in.left(), top, in.width(), in.bottom() - top),
                              nhui_tr("Make collections in My Books, and they will show here."));
            return;
        }
        // Rows of about 110px; two columns when wide.
        const int cols = in.width() >= 700 ? 2 : 1, colGap = 28;
        const int colW = (in.width() - colGap * (cols - 1)) / cols;
        const int rows = qMax(1, (in.bottom() - top) / 104);
        const int rowH = (in.bottom() - top) / rows;
        const int n = qMin(int(list.size()), rows * cols);
        for (int i = 0; i < n; i++) {
            const NHUICollection &c = list[i];
            const QRect row(in.left() + (i / rows) * (colW + colGap), top + (i % rows) * rowH, colW, rowH);
            hits.add(row, c.id);
            if (i % rows > 0) {
                p.setPen(QPen(fg, 1));
                p.drawLine(row.left(), row.top(), row.right(), row.top());
            }
            // Up to three covers, fanned.
            const int ch = rowH - 16, cw = ch * 2 / 3;
            const int fan = cw / 3;
            int artW = c.books.isEmpty() ? 0 : cw + fan * (c.books.size() - 1);
            if (colW - artW - 18 < 130)
                artW = 0; // too narrow for covers and a readable name: just the name
            for (int k = artW ? c.books.size() - 1 : -1; k >= 0; k--)
                if (NHUICoverArt *a = arts.value(c.name + QLatin1Char('\n') + c.books[k].id))
                    a->paint(p, QRect(row.left() + k * fan, row.top() + 8, cw, ch));
            const QRect text = row.adjusted(artW + (artW ? 18 : 0), 8, 0, -8);
            const QFont nf = nhui_font(true, qMin(NHUI_TITLE, qMax(18, rowH / 3)), true);
            const QFont cf = nhui_font(false, NHUI_SMALL);
            const int nh = QFontMetrics(nf).height(), chh = QFontMetrics(cf).height();
            const int y = text.top() + (text.height() - nh - chh - 2) / 2;
            p.setPen(fg);
            p.setFont(nf);
            p.drawText(QRect(text.left(), y, text.width(), nh), Qt::AlignLeft | Qt::AlignVCenter,
                       QFontMetrics(nf).elidedText(c.name, Qt::ElideRight, text.width()));
            p.setFont(cf);
            p.drawText(QRect(text.left(), y + nh + 2, text.width(), chh), Qt::AlignLeft | Qt::AlignVCenter,
                       nhui_trn("%1 books", "1 book", c.count));
        }
    }

    void mousePressEvent(QMouseEvent *ev) override {
        const QPoint at = ev->position().toPoint();
        pressed = hits.at(at);
        tap.press(rect(), at);
        ev->accept();
    }
    void mouseReleaseEvent(QMouseEvent *ev) override {
        ev->accept();
        const QPoint at = ev->position().toPoint();
        if (tap.release(at) && hits.at(at) == pressed)
            nhui_open_collection(pressed, this);
    }

private:
    int limit;
    bool byName;
    QString heading, pressed;
    NHUIHits hits; // the collections, by id
    QList<NHUICollection> list;
    QHash<QString, NHUICoverArt*> arts;
    NHUITapTracker tap;
};

// --- author spotlight

// An author ("author": a name, "current" for the current book's author, or
// "top" for the one with the most books), with their books' covers.
class NHUIAuthorWidget : public NHUIGridWidget {
public:
    NHUIAuthorWidget(QWidget *parent, const QJsonObject &o) : NHUIGridWidget(parent) {
        which   = o.value(QStringLiteral("author")).toString(QStringLiteral("current"));
        heading = nhui_title(o, QString());
    }

    void refresh(NHUIData &data) override {
        a = NHUIAuthor();
        has = data.author(which, a);
        grid.setBooks(has ? data.books(QStringLiteral("author"), a.name, 12) : QList<NHUIBook>());
        update();
    }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        const QRect in = paintFrame(p, rect(), look, qBound(16, qMin(width(), height()) / 12, 28));
        const QColor fg = look.fg();
        int y = in.top() + (heading.isEmpty() ? 0 : nhui_draw_kicker(p, in, heading, fg) + 8);
        p.setPen(fg);
        if (!has) {
            p.setFont(nhui_font(false, NHUI_BODY));
            nhui_draw_wrapped(p, QRect(in.left(), y, in.width(), in.bottom() - y), nhui_tr("No author to show yet."));
            return;
        }
        const QFont nf = nhui_font(true, nhui_fit(a.name, nhui_font(true, 0, true), in.width(), qBound(24, in.width() / 12, nhui_cap(48)), 18), true);
        const int nh = QFontMetrics(nf).height();
        QStringList parts { nhui_trn("%1 books", "1 book", a.total) };
        if (a.finished) parts << nhui_trn("%1 finished", "%1 finished", a.finished);
        if (a.reading)  parts << nhui_trn("%1 in progress", "%1 in progress", a.reading);
        const QFont sf = nhui_font(false, NHUI_BODY);
        const int sh = QFontMetrics(sf).height(), textY = y;
        y += nh + 2 + sh + 14;
        QRect text = in;
        // Covers under the name when there is height for them, else beside it.
        const int textW = qMax(QFontMetrics(nf).horizontalAdvance(a.name),
                               QFontMetrics(sf).horizontalAdvance(parts.join(QStringLiteral(" \u00b7 ")))) + 32;
        if (in.bottom() - y >= 100) {
            grid.layoutAll(QRect(in.left(), y, in.width(), in.bottom() - y), 16, nhui_side(), false);
            grid.paint(p);
        } else if (in.width() - textW >= in.height() * 2 / 3) {
            // The words and the covers move together.
            QRect covers(in.left() + textW, in.top(), in.width() - textW, in.height());
            grid.layoutAll(covers, 16, Qt::AlignLeft, false);
            const int dx = nhui_side_x(in, textW + grid.usedWidth()) - in.left();
            if (dx > 0) grid.layoutAll(covers.adjusted(dx, 0, 0, 0), 16, Qt::AlignLeft, false);
            text = QRect(in.left() + dx, in.top(), textW - 32, in.height());
            grid.paint(p);
        } else {
            grid.layoutRow(QRect(), 0);
        }
        p.setPen(fg);
        p.setFont(nf);
        p.drawText(QRect(text.left(), textY, text.width(), nh), nhui_side() | Qt::AlignVCenter, a.name);
        p.setFont(sf);
        p.drawText(QRect(text.left(), textY + nh + 2, text.width(), sh), nhui_side() | Qt::AlignVCenter,
                   QFontMetrics(sf).elidedText(parts.join(QStringLiteral(" \u00b7 ")), Qt::ElideRight, text.width()));
    }

private:
    QString which, heading;
    bool has = false;
    NHUIAuthor a;
};

NHUI_MAKER(shelf) { return new NHUIShelf(parent, o); }
NHUI_MAKER(mosaic) { return new NHUIMosaic(parent, o); }
NHUI_MAKER(collections) { return new NHUICollections(parent, o); }
NHUI_MAKER(author) { return new NHUIAuthorWidget(parent, o); }
