// Widgets that show text from books: highlights, chapters, word of the day.

#include "common.h"

// --- highlight

// A passage you highlighted, set large in serif type, with the book below.
// Tapping it opens the book.
class NHUIHighlightWidget : public NHUIBookWidget {
public:
    NHUIHighlightWidget(QWidget *parent, const QJsonObject &o) : NHUIBookWidget(parent) {
        pick      = o.value(QStringLiteral("pick")).toString(QStringLiteral("daily"));
        maxLength = qBound(40, o.value(QStringLiteral("max_length")).toInt(400), 2000);
        heading   = o.contains(QStringLiteral("title")) ? o.value(QStringLiteral("title")).toString()
                                                         : QString();
    }

    void refresh(NHUIData &data) override {
        has = data.highlight(pick, maxLength, h);
        tapBook = has ? h.book.id : QString();
        update();
    }

protected:
    void paintEvent(QPaintEvent*) override {
        if (has && variant == QLatin1String("card")) { paintCard(); return; }
        if (has && variant == QLatin1String("pull")) { paintPull(); return; }
        paintDefault();
    }

    QString source() const {
        return h.book.author.isEmpty() ? h.book.title : QStringLiteral("%1, %2").arg(h.book.title, h.book.author);
    }

    // An index card: the source over a red rule, the passage on blue lines.
    void paintCard() {
        QPainter p(this);
        const QRect in = paintFrame(p, rect(), look, qBound(18, width() / 16, 34));
        const QColor fg = look.fg();
        const QFont sf = nhui_font(false, NHUI_SMALL);
        const int sh = QFontMetrics(sf).height();
        const int x0 = look.framed() ? look.border + 2 : 0, x1 = width() - x0;
        p.setPen(fg);
        p.setFont(sf);
        p.drawText(QRect(in.left(), in.top(), in.width(), sh), nhui_side() | Qt::AlignVCenter,
                   QFontMetrics(sf).elidedText(source(), Qt::ElideRight, in.width()));
        const int rule = in.top() + sh + 6;
        const QRect textR(in.left(), rule + 4, in.width(), in.bottom() - rule - 4);
        const int px = nhui_fit_wrapped(h.text, nhui_font(true, 0), textR, qMin(textR.height() / 3, 34), 16);
        const QFont tf = nhui_font(true, px);
        const int lh = QFontMetrics(tf).height();
        p.save();
        p.setPen(QPen(QColor(0x8f, 0xa8, 0xc8), 1.5));
        for (int y = textR.top() + lh - 3; y < height() - x0 - 4; y += lh)
            p.drawLine(x0, y, x1, y);
        p.setPen(QPen(nhui_accent().lighter(125), 2));
        p.drawLine(x0, rule, x1, rule);
        p.restore();
        p.setPen(fg);
        p.setFont(tf);
        nhui_draw_lines(p, textR, h.text, textR.height() / lh);
    }

    // A large opening quotation mark, the passage beside or under it.
    void paintPull() {
        QPainter p(this);
        const QRect in = paintFrame(p, rect(), look, qBound(18, width() / 16, 34));
        const QColor fg = look.fg();
        const QFont sf = nhui_font(false, NHUI_SMALL);
        const int sh = QFontMetrics(sf).height();
        const int m = qBound(36, qMin(in.height() * 7 / 10, in.width() / 3), 200);
        const QFont mf = nhui_font(true, m, true);
        const QString mark = QStringLiteral("\u201c");
        const int mw = QFontMetrics(mf).horizontalAdvance(mark);
        const bool wide = in.width() > in.height() * 3 / 2;
        p.setPen(nhui_accent());
        p.setFont(mf);
        p.drawText(QRect(in.left() - m / 30, in.top() - m / 5, mw + 10, m), Qt::AlignLeft | Qt::AlignTop, mark);
        const QRect textR = wide ? in.adjusted(mw + 12, 0, 0, -sh - 10) : in.adjusted(0, m * 9 / 20, 0, -sh - 10);
        const int px = nhui_fit_wrapped(h.text, nhui_font(true, 0, true), textR, qMin(textR.height() / 2, 44), 12);
        QFont tf = nhui_font(true, px, true);
        tf.setItalic(true);
        p.setPen(fg);
        p.setFont(tf);
        p.drawText(textR, nhui_side() | Qt::AlignVCenter | Qt::TextWordWrap, h.text);
        p.setFont(sf);
        p.drawText(QRect(textR.left(), in.bottom() - sh, in.right() - textR.left(), sh), nhui_side() | Qt::AlignVCenter,
                   QFontMetrics(sf).elidedText(QStringLiteral("\u2014 ") + source(), Qt::ElideRight, in.right() - textR.left()));
    }

    void paintDefault() {
        QPainter p(this);
        const QRect in = paintFrame(p, rect(), look, qBound(18, width() / 16, 34));
        const QColor fg = look.fg();
        int top = in.top();
        if (!heading.isEmpty())
            top += nhui_draw_kicker(p, in, heading, fg) + 14;

        p.setPen(fg);
        if (!has) {
            p.setFont(nhui_font(false, NHUI_BODY));
            p.drawText(QRect(in.left(), top, in.width(), in.bottom() - top), nhui_side() | Qt::AlignTop | Qt::TextWordWrap,
                       nhui_tr("Highlight passages while you read, and they will show up here."));
            return;
        }

        // The source line at the bottom, the passage fills the rest.
        const QString source = h.book.author.isEmpty() ? h.book.title
                             : QStringLiteral("%1, %2").arg(h.book.title, h.book.author);
        const QFont sf = nhui_font(false, NHUI_BODY);
        const int sh = QFontMetrics(sf).height();
        const QRect textR(in.left(), top, in.width(), in.bottom() - top - sh - 16);
        const QString quote = QStringLiteral("\u201c%1\u201d").arg(h.text);
        const int px = nhui_fit_wrapped(quote, nhui_font(true, 0), textR, qMin(textR.height() / 3, 46), 16);
        p.setFont(nhui_font(true, px));
        p.drawText(textR, nhui_side() | Qt::AlignTop | Qt::TextWordWrap, quote);
        p.setFont(sf);
        p.drawText(QRect(in.left(), in.bottom() - sh, in.width(), sh), nhui_side() | Qt::AlignVCenter,
                   QFontMetrics(sf).elidedText(QStringLiteral("\u2014 ") + source, Qt::ElideRight, in.width()));
    }

private:
    QString pick, heading;
    int maxLength;
    bool has = false;
    NHUIHighlight h;
};

// --- chapter

// Where you are in the current book: the chapter, how far through it, and a
// map of the book with one segment per chapter. Tapping opens the book.
class NHUIChapterWidget : public NHUIBookWidget {
public:
    NHUIChapterWidget(QWidget *parent, const QJsonObject &) : NHUIBookWidget(parent) {}

    void refresh(NHUIData &data) override {
        c = NHUIChapter();
        has = data.chapter(c);
        tapBook = has ? c.book.id : QString();
        update();
    }

protected:
    void paintEvent(QPaintEvent*) override {
        if (has && variant == QLatin1String("route")) { paintRoute(); return; }
        if (has && variant == QLatin1String("ruler")) { paintRuler(); return; }
        paintDefault();
    }

    // The chapter's name, as large as fits nameR.
    void paintName(QPainter &p, const QRect &nameR, const QColor &fg) {
        if (nameR.height() < 20) return;
        const QString name = c.title.isEmpty() ? c.book.title : c.title;
        const int px = nhui_fit_wrapped(name, nhui_font(true, 0, true), nameR, qMin(nameR.height() * 10 / 14, 44), 18);
        p.setFont(nhui_font(true, px, true));
        p.setPen(fg);
        nhui_draw_wrapped(p, nameR, name);
    }

    // The book as a route: a stop at each chapter, "you are here" where you are.
    void paintRoute() {
        QPainter p(this);
        const QRect in = paintFrame(p, rect(), look, qBound(16, qMin(width(), height()) / 10, 28));
        const QColor fg = look.fg(), mk = look.mark(), bg = look.kind == NHUILook::Inverted ? Qt::black : Qt::white;
        const int kh = nhui_draw_header(p, in, nhui_tr("Chapter %1 of %2").arg(c.index).arg(c.count),
                                        QStringLiteral("%1%").arg(c.book.percent), fg);
        const QFont cf = nhui_font(false, NHUI_SMALL);
        const int ch = QFontMetrics(cf).height();
        const int rb = qBound(26, in.height() / 5, 44);
        const bool caption = c.secondsLeft > 0 && in.height() - kh > rb + ch + 40;
        const int cy = in.bottom() - (caption ? ch + 8 : 0) - rb / 2;
        if (caption) {
            p.setFont(cf);
            p.setPen(fg);
            p.drawText(QRect(in.left(), in.bottom() - ch, in.width(), ch), nhui_side() | Qt::AlignVCenter,
                       QFontMetrics(cf).elidedText(nhui_tr("%1 left in this chapter").arg(nhui_duration(c.secondsLeft)),
                                                   Qt::ElideRight, in.width()));
        }
        paintName(p, QRect(in.left(), in.top() + kh + 8, in.width(), cy - rb / 2 - 8 - (in.top() + kh + 8)), fg);
        const qreal x0 = in.left() + rb / 2.0, x1 = in.right() - rb / 2.0;
        const qreal here = x0 + (x1 - x0) * c.book.percent / 100.0;
        p.save();
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(QPen(fg, 2, Qt::DashLine));
        p.drawLine(QPointF(here, cy), QPointF(x1, cy));
        p.setPen(QPen(mk, qMax(4, rb / 7), Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(x0, cy), QPointF(here, cy));
        const int n = c.starts.size();
        const qreal stop = qBound(3.0, (x1 - x0) / qMax(1, n) / 4, qMax(3.0, rb / 5.0));
        const int every = qMax(1, int(n * stop * 3 / (x1 - x0)) + 1);
        for (int i = 0; i < n; i += every) {
            const qreal x = x0 + (x1 - x0) * c.starts[i] / 100.0;
            p.setPen(QPen(fg, 2));
            p.setBrush(c.starts[i] <= c.book.percent ? QBrush(mk) : QBrush(bg));
            p.drawEllipse(QPointF(x, cy), stop, stop);
        }
        // The end: a small flag.
        p.setPen(QPen(fg, 2));
        p.drawLine(QPointF(x1, cy), QPointF(x1, cy - rb / 2.0));
        p.setBrush(fg);
        p.drawPolygon(QPolygonF() << QPointF(x1, cy - rb / 2.0) << QPointF(x1 + rb / 3.0, cy - rb / 2.0 + rb / 8.0)
                                  << QPointF(x1, cy - rb / 4.0));
        const qreal hr = rb / 2.6;
        p.setPen(QPen(mk, 3));
        p.setBrush(bg);
        p.drawEllipse(QPointF(here, cy), hr, hr);
        p.setPen(Qt::NoPen);
        p.setBrush(mk);
        p.drawEllipse(QPointF(here, cy), hr / 2.2, hr / 2.2);
        p.restore();
    }

    // The book as a ruler: a long tick at each chapter, a pointer where you are.
    void paintRuler() {
        QPainter p(this);
        const QRect in = paintFrame(p, rect(), look, qBound(16, qMin(width(), height()) / 10, 28));
        const QColor fg = look.fg(), bg = look.kind == NHUILook::Inverted ? Qt::black : Qt::white;
        const int kh = nhui_draw_header(p, in, nhui_tr("Chapter %1 of %2").arg(c.index).arg(c.count),
                                        QStringLiteral("%1%").arg(c.book.percent), fg);
        const int pointer = 14, rh = qMax(20, qMin(qBound(34, (in.height() - kh) / 3, 72), in.height() - kh - pointer));
        const QRectF ruler(in.left() + 1, in.bottom() - rh, in.width() - 2, rh);
        paintName(p, QRect(in.left(), in.top() + kh + 8, in.width(), int(ruler.top()) - pointer - 8 - (in.top() + kh + 8)), fg);
        const qreal L = ruler.left() + 8, W = ruler.width() - 16;
        auto at = [&](qreal pct) { return L + W * pct / 100.0; };
        p.save();
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(QPen(fg, 2));
        p.setBrush(bg);
        p.drawRoundedRect(ruler, 4, 4);
        // This chapter's stretch, shaded.
        const int i = c.index - 1;
        if (i >= 0 && i < c.starts.size()) {
            const qreal a = at(c.starts[i]), b = at(i + 1 < c.starts.size() ? c.starts[i + 1] : 100);
            p.fillRect(QRectF(a, ruler.top() + rh * 0.55, b - a, rh * 0.45 - 2), QColor(200, 200, 200));
        }
        const int minor = W / 100 >= 5 ? 1 : W / 100 >= 2 ? 2 : 5;
        p.setPen(QPen(fg, 1));
        for (int k = 0; k <= 100; k += minor) {
            const qreal len = rh * (k % 10 == 0 ? 0.32 : k % 5 == 0 ? 0.22 : 0.13);
            p.drawLine(QPointF(at(k), ruler.top()), QPointF(at(k), ruler.top() + len));
        }
        p.setFont(nhui_font(false, qBound(12, rh / 4, 16)));
        const qreal gap = c.starts.size() > 1 ? W / c.starts.size() : W;
        for (int k = 0; k < c.starts.size(); k++) {
            const qreal x = at(c.starts[k]);
            p.setPen(QPen(fg, 2.5));
            p.drawLine(QPointF(x, ruler.top()), QPointF(x, ruler.top() + rh * 0.55));
            if (gap >= 22 && rh >= 40) {
                p.setPen(fg);
                p.drawText(QRectF(x + 3, ruler.top() + rh * 0.55, 40, rh * 0.45), Qt::AlignLeft | Qt::AlignVCenter,
                           QString::number(k + 1));
            }
        }
        const qreal x = at(c.book.percent);
        p.setPen(Qt::NoPen);
        p.setBrush(nhui_accent());
        p.drawPolygon(QPolygonF() << QPointF(x - pointer * 0.7, ruler.top() - pointer) << QPointF(x + pointer * 0.7, ruler.top() - pointer)
                                  << QPointF(x, ruler.top() + 2));
        p.setPen(QPen(nhui_accent(), 2));
        p.drawLine(QPointF(x, ruler.top()), QPointF(x, ruler.bottom() - 2));
        p.restore();
    }

    void paintDefault() {
        QPainter p(this);
        const QRect in = paintFrame(p, rect(), look, qBound(16, qMin(width(), height()) / 10, 28));
        const QColor fg = look.fg(), bg = look.kind == NHUILook::Inverted ? Qt::black : Qt::white;
        if (!has) {
            const int kh = nhui_draw_kicker(p, in, nhui_tr("Chapter"), fg);
            p.setFont(nhui_font(false, NHUI_BODY));
            nhui_draw_wrapped(p, in.adjusted(0, kh + 10, 0, 0), nhui_tr("Open a book, and the chapter you are in will show here."));
            return;
        }
        const int kh = nhui_draw_header(p, in, nhui_tr("Chapter %1 of %2").arg(c.index).arg(c.count),
                                        nhui_tr("%1% of book").arg(c.book.percent), fg);

        // Bottom up: caption, chapter bar, book map.
        const QFont cf = nhui_font(false, NHUI_BODY);
        const int ch = QFontMetrics(cf).height();
        const int barH = 22, mapH = qBound(10, in.height() / 14, 18);
        int y = in.bottom() - ch;
        QString caption = nhui_tr("%1% of this chapter").arg(c.percent);
        if (c.secondsLeft > 0)
            caption += QStringLiteral(" \u00b7 ") + nhui_tr("%1 left").arg(nhui_duration(c.secondsLeft));
        p.setFont(cf);
        if (y - 8 - barH < in.top() + kh + 4) { // too short for the caption: beside the bar, or its number
            const QFontMetrics fm(cf);
            if (fm.horizontalAdvance(caption) > in.width() / 2) caption = QStringLiteral("%1%").arg(c.percent);
            const int cw = fm.horizontalAdvance(caption) + 12;
            const QRect row(in.left(), in.top() + kh, in.width(), in.height() - kh);
            nhui_draw_bar(p, QRectF(row.left() + 1, row.center().y() - barH / 2, qMax(20, row.width() - cw - 2), barH),
                          c.percent, look.fg(), bg, look.mark());
            p.setPen(fg);
            p.drawText(row, Qt::AlignRight | Qt::AlignVCenter, caption);
            return;
        }
        p.drawText(QRect(in.left(), y, in.width(), ch), nhui_side() | Qt::AlignVCenter,
                   QFontMetrics(cf).elidedText(caption, Qt::ElideRight, in.width()));
        y -= 8 + barH;
        nhui_draw_bar(p, QRectF(in.left() + 1, y, in.width() - 2, barH), c.percent, look.fg(), bg, look.mark());
        y -= 12 + mapH;
        const bool map = y > in.top() + kh + 40;
        if (map)
            paintMap(p, QRect(in.left(), y, in.width(), mapH), fg);

        // The chapter's name (or the book's) fills what is left, the book's
        // title under it.
        const QString name = c.title.isEmpty() ? c.book.title : c.title;
        const QFont bf = nhui_font(false, NHUI_BODY);
        const int bh = c.title.isEmpty() ? 0 : QFontMetrics(bf).height() + 6;
        const int nameBottom = (map ? y : y + 12 + mapH) - 12;
        const QRect nameR(in.left(), in.top() + kh + 10, in.width(), nameBottom - bh - (in.top() + kh + 10));
        if (bh && nameR.height() > 20) {
            p.setFont(bf);
            p.setPen(fg);
            p.drawText(QRect(in.left(), nameBottom - bh + 6, in.width(), bh - 6), nhui_side() | Qt::AlignVCenter,
                       QFontMetrics(bf).elidedText(nhui_tr("in %1").arg(c.book.title), Qt::ElideRight, in.width()));
        }
        if (nameR.height() > 20) {
            // On one line when it fits at a good size, wrapped otherwise.
            const int cap = qMin(nameR.height() * 10 / 14, nhui_cap(48));
            const int one = nhui_fit(name, nhui_font(true, 0, true), nameR.width(), cap, 18);
            const bool fitsOne = QFontMetrics(nhui_font(true, one, true)).horizontalAdvance(name) <= nameR.width();
            const int px = fitsOne && one >= qMin(cap, 30) ? one
                         : nhui_fit_wrapped(name, nhui_font(true, 0, true), nameR, cap, 18);
            p.setFont(nhui_font(true, px, true));
            p.setPen(fg);
            nhui_draw_wrapped(p, nameR, name);
        }
    }

private:
    // One segment per chapter: filled when read, half filled for this one.
    void paintMap(QPainter &p, const QRect &r, const QColor &fg) {
        const int n = c.starts.size();
        const int gap = 3;
        const qreal w = (r.width() - gap * (n - 1)) / qreal(qMax(1, n));
        const QColor mk = look.mark();
        p.save();
        p.setRenderHint(QPainter::Antialiasing);
        if (w < 5) { // too many chapters for segments: a plain bar with this one marked
            nhui_draw_bar(p, QRectF(r).adjusted(1, 0, -1, 0), c.book.percent, look.fg(),
                          look.kind == NHUILook::Inverted ? Qt::black : Qt::white, mk);
            p.restore();
            return;
        }
        for (int i = 0; i < n; i++) {
            const QRectF s(r.left() + i * (w + gap), r.top(), w, r.height());
            p.setPen(QPen(fg, i + 1 == c.index ? 2.5 : 1.5));
            if (i + 1 < c.index)       p.setBrush(mk);
            else if (i + 1 == c.index) p.setBrush(QBrush(mk, Qt::BDiagPattern));
            else                       p.setBrush(Qt::NoBrush);
            p.drawRoundedRect(s.adjusted(0.75, 0.75, -0.75, -0.75), 3, 3);
        }
        p.restore();
    }

    bool has = false;
    NHUIChapter c;
};

// --- word of the day

// A word you looked up in the dictionary, one each day, with the book you
// met it in. Tapping opens that book.
class NHUIWordWidget : public NHUIBookWidget {
public:
    NHUIWordWidget(QWidget *parent, const QJsonObject &o) : NHUIBookWidget(parent) {
        pick    = o.value(QStringLiteral("pick")).toString(QStringLiteral("daily"));
        heading = nhui_title(o, QString());
    }

    void refresh(NHUIData &data) override {
        w = NHUIWord();
        has = data.word(pick, w);
        flipped = false;
        tapBook = has ? w.book.id : QString();
        update();
    }

protected:
    void paintEvent(QPaintEvent*) override {
        if (has && variant == QLatin1String("entry")) { paintEntry(); return; }
        if (has && variant == QLatin1String("flash")) { paintFlash(); return; }
        paintDefault();
    }

    // Set like a dictionary entry: the word in bold, a dot leader, the book.
    void paintEntry() {
        QPainter p(this);
        const QRect in = paintFrame(p, rect(), look, qBound(16, qMin(width(), height()) / 10, 30));
        const QColor fg = look.fg();
        const QFont sf = nhui_font(false, NHUI_SMALL);
        QFont bk = nhui_font(true, NHUI_BODY);
        bk.setItalic(true);
        const int sh = QFontMetrics(sf).height();
        const QString book = w.book.id.isEmpty() ? QString() : w.book.title;
        const QString when = w.when.isValid() ? nhui_tr("looked up %1").arg(nhui_ago(w.when)) : QString();
        const int bw = book.isEmpty() ? 0 : qMin(QFontMetrics(bk).horizontalAdvance(book), in.width() / 2);
        const int wpx = nhui_fit(w.text, nhui_font(true, 0, true), in.width(), qMin(in.height() * 10 / 24, nhui_cap(56)), 18);
        const QFont wf = nhui_font(true, wpx, true);
        const QFontMetrics wm(wf);
        const bool oneLine = bw && wm.horizontalAdvance(w.text) + 40 + bw <= in.width();
        const int bkh = QFontMetrics(bk).height();
        const int blockH = wm.height() + (!oneLine && !book.isEmpty() ? bkh : 0) + (when.isEmpty() ? 0 : sh + 4);
        const int top = in.top() + qMax(0, (in.height() - blockH) / 2);
        const int base = top + wm.ascent();
        p.setPen(look.mark());
        p.setFont(wf);
        p.drawText(QPoint(oneLine ? in.left() : nhui_side_x(in, wm.horizontalAdvance(w.text)), base), w.text);
        p.setPen(fg);
        int y = top + wm.height();
        if (oneLine) {
            p.setFont(bk);
            p.drawText(QPoint(in.right() - bw, base), QFontMetrics(bk).elidedText(book, Qt::ElideRight, bw));
            p.save();
            p.setRenderHint(QPainter::Antialiasing);
            p.setPen(Qt::NoPen);
            p.setBrush(fg);
            for (qreal x = in.left() + wm.horizontalAdvance(w.text) + 14; x < in.right() - bw - 10; x += 9)
                p.drawEllipse(QPointF(x, base - 2), 1.6, 1.6);
            p.restore();
        } else if (!book.isEmpty()) {
            p.setFont(bk);
            p.drawText(QRect(in.left(), y, in.width(), bkh), nhui_side() | Qt::AlignVCenter,
                       QFontMetrics(bk).elidedText(book, Qt::ElideRight, in.width()));
            y += bkh;
        }
        if (!when.isEmpty()) {
            p.setFont(sf);
            p.drawText(QRect(in.left(), y + 4, in.width(), sh), nhui_side() | Qt::AlignVCenter,
                       QFontMetrics(sf).elidedText(when, Qt::ElideRight, in.width()));
        }
    }

    // A flash card: the word alone. A tap turns it over; another opens the book.
    void paintFlash() {
        QPainter p(this);
        const QRect in = paintFrame(p, rect(), look, qBound(16, qMin(width(), height()) / 10, 30));
        const QColor fg = look.fg();
        const QFont hf = nhui_font(false, NHUI_SMALL);
        const int hh = in.height() > 150 ? QFontMetrics(hf).height() : 0;
        const QRect body = in.adjusted(0, 0, 0, -hh);
        p.setPen(fg);
        if (!flipped) {
            p.setFont(nhui_font(true, nhui_fit(w.text, nhui_font(true, 0, true), body.width(), qMin(body.height() * 10 / 14, 110), 18), true));
            p.setPen(look.mark());
            p.drawText(body, Qt::AlignCenter, w.text);
        } else {
            const QString book = w.book.id.isEmpty() ? nhui_tr("a book no longer here") : w.book.title;
            const QFont sf = nhui_font(false, NHUI_BODY);
            const int sh = QFontMetrics(sf).height();
            const QRect tr = body.adjusted(0, sh, 0, w.when.isValid() ? -sh : 0);
            const int px = nhui_fit_wrapped(book, nhui_font(true, 0, true), tr, qMin(tr.height() / 2, 40), 16);
            p.setFont(sf);
            p.drawText(QRect(body.left(), body.top(), body.width(), sh), Qt::AlignCenter, QStringLiteral("from"));
            p.setFont(nhui_font(true, px, true));
            p.drawText(tr, Qt::AlignCenter | Qt::TextWordWrap, book);
            if (w.when.isValid()) {
                p.setFont(sf);
                p.drawText(QRect(body.left(), body.bottom() - sh, body.width(), sh), Qt::AlignCenter,
                           nhui_tr("looked up %1").arg(nhui_ago(w.when)));
            }
        }
        if (hh) {
            p.setPen(QColor(130, 130, 130));
            p.setFont(hf);
            p.drawText(QRect(in.left(), in.bottom() - hh, in.width(), hh), Qt::AlignCenter,
                       !flipped ? nhui_tr("Tap to turn over") : w.book.id.isEmpty() ? QString() : nhui_tr("Tap to open"));
        }
    }

    void mouseReleaseEvent(QMouseEvent *ev) override {
        if (has && variant == QLatin1String("flash") && !flipped && rect().contains(ev->position().toPoint())) {
            ev->accept();
            flipped = true;
            update();
            QTimer::singleShot(30000, this, [this] { flipped = false; update(); });
            return;
        }
        NHUIBookWidget::mouseReleaseEvent(ev);
    }

    void paintDefault() {
        QPainter p(this);
        const QRect in = paintFrame(p, rect(), look, qBound(16, qMin(width(), height()) / 10, 30));
        const QColor fg = look.fg();
        const int top = in.top() + (heading.isEmpty() ? 0 : nhui_draw_kicker(p, in, heading, fg) + 10);
        p.setPen(fg);
        if (!has) {
            p.setFont(nhui_font(false, NHUI_BODY));
            nhui_draw_wrapped(p, QRect(in.left(), top, in.width(), in.bottom() - top),
                              nhui_tr("Look up words in the dictionary while you read, and one will show here each day."));
            return;
        }
        QString where = w.book.id.isEmpty() ? QString() : nhui_tr("from %1").arg(w.book.title);
        if (w.when.isValid())
            where += where.isEmpty() ? nhui_tr("looked up %1").arg(nhui_ago(w.when)) : QStringLiteral(", ") + nhui_ago(w.when);
        const QFont sf = nhui_font(false, NHUI_BODY);
        const int sh = where.isEmpty() ? 0 : QFontMetrics(sf).height();
        const QRect big(in.left(), top, in.width(), in.bottom() - top - sh - (sh ? 8 : 0));
        p.setFont(nhui_font(true, nhui_fit(w.text, nhui_font(true, 0, true), big.width(), qMin(big.height() * 10 / 12, nhui_cap(96)), 18), true));
        p.setPen(look.mark());
        p.drawText(big, nhui_side() | Qt::AlignVCenter, w.text);
        p.setPen(fg);
        if (sh) {
            p.setFont(sf);
            p.drawText(QRect(in.left(), in.bottom() - sh, in.width(), sh), nhui_side() | Qt::AlignVCenter,
                       QFontMetrics(sf).elidedText(where, Qt::ElideRight, in.width()));
        }
    }

private:
    QString pick, heading;
    bool has = false, flipped = false;
    NHUIWord w;
};

NHUI_MAKER(highlight) { return new NHUIHighlightWidget(parent, o); }
NHUI_MAKER(chapter) { return new NHUIChapterWidget(parent, o); }
NHUI_MAKER(word) { return new NHUIWordWidget(parent, o); }
