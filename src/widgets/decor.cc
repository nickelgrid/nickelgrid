// Widgets for decoration: quote, image, label.

#include "../input.h"
#include "common.h"

// --- quote

// A quote from a text file you keep ("file", by default quotes.txt next to
// the config): quotes are separated by blank lines, and a last line starting
// with a dash names the source. A new one each day ("pick": daily or random).
class NHUIQuote : public NHUIWidget {
public:
    NHUIQuote(QWidget *parent, const QJsonObject &o) : NHUIWidget(parent) {
        file    = o.value(QStringLiteral("file")).toString(QStringLiteral(NHUI_QUOTES));
        if (!file.startsWith(QLatin1Char('/')))
            file = QStringLiteral(NHUI_DATA_DIR "/") + file;
        pick    = o.value(QStringLiteral("pick")).toString(QStringLiteral("daily"));
        heading = nhui_title(o, QString());
    }

    void refresh(NHUIData &) override {
        QFile f(file);
        quotes.clear();
        const auto bytes = NHUIInput::read(f, 2 * 1024 * 1024);
        if (!bytes.isNull()) {
            QStringList block;
            const auto flush = [&] {
                if (block.isEmpty()) return;
                Q q;
                const QString last = block.last().trimmed();
                if (block.size() > 1 && (last.startsWith(QChar(0x2014)) || last.startsWith(QChar(0x2013))
                                         || last.startsWith(QLatin1Char('-')) || last.startsWith(QLatin1Char('~')))) {
                    q.source = last.mid(1).trimmed();
                    while (q.source.startsWith(QLatin1Char('-'))) q.source = q.source.mid(1).trimmed();
                    block.removeLast();
                }
                q.text = block.join(QLatin1Char(' ')).simplified();
                if (!q.text.isEmpty()) quotes.append(q);
                block.clear();
            };
            for (const auto &raw : bytes.split('\n')) {
                const QString line = QString::fromUtf8(raw).trimmed();
                if (line.isEmpty()) flush();
                else if (!line.startsWith(QLatin1Char('#'))) block.append(line);
            }
            flush();
        }
        if (quotes.isEmpty())
            index = -1;
        else if (pick == QLatin1String("random"))
            index = int(QRandomGenerator::global()->bounded(quotes.size()));
        else
            index = int(QDate::currentDate().toJulianDay() % quotes.size());
        update();
    }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        const QRect in = paintFrame(p, rect(), look, qBound(18, width() / 16, 34));
        const QColor fg = look.fg();
        const int top = in.top() + (heading.isEmpty() ? 0 : nhui_draw_kicker(p, in, heading, fg) + 14);
        p.setPen(fg);
        if (index < 0) {
            p.setFont(nhui_font(false, NHUI_BODY));
            nhui_draw_wrapped(p, QRect(in.left(), top, in.width(), in.bottom() - top),
                              nhui_tr("Add quotes to %1, separated by blank lines.").arg(file.section(QLatin1Char('/'), -3)));
            return;
        }
        const Q &q = quotes[index];
        const QFont sf = nhui_font(false, NHUI_BODY);
        const int sh = q.source.isEmpty() ? 0 : QFontMetrics(sf).height();
        const QRect textR(in.left(), top, in.width(), in.bottom() - top - (sh ? sh + 16 : 0));
        const QString text = QStringLiteral("\u201c%1\u201d").arg(q.text);
        const int px = nhui_fit_wrapped(text, nhui_font(true, 0), textR, qMin(textR.height() / 3, 46), 16);
        p.setFont(nhui_font(true, px));
        p.drawText(textR, nhui_side() | Qt::AlignVCenter | Qt::TextWordWrap, text);
        if (sh) {
            p.setFont(sf);
            p.drawText(QRect(in.left(), in.bottom() - sh, in.width(), sh), nhui_side() | Qt::AlignVCenter,
                       QFontMetrics(sf).elidedText(QStringLiteral("\u2014 ") + q.source, Qt::ElideRight, in.width()));
        }
    }

private:
    struct Q { QString text, source; };
    QString file, pick, heading;
    QList<Q> quotes;
    int index = -1;
};

// --- image

// A picture from a file ("file", relative to .adds/nickelgrid/ unless it
// starts with /). Transparency is kept: the image is converted to
// premultiplied alpha before it is scaled, so soft edges blend into whatever
// is behind them (the wallpaper when bare or outlined, the card's fill when
// framed) without dark fringes. "mode": fit (default), fill, stretch, center
// or tile; "opacity" 0-100; "padding" px; "action" runs a quick action on tap.
class NHUIImage : public NHUIWidget {
public:
    NHUIImage(QWidget *parent, const QJsonObject &o) : NHUIWidget(parent) {
        file = o.value(QStringLiteral("file")).toString(QStringLiteral("image.png"));
        if (!file.startsWith(QLatin1Char('/')))
            file = QStringLiteral(NHUI_DATA_DIR "/") + file;
        const QString m = o.value(QStringLiteral("mode")).toString(QStringLiteral("fit"));
        mode = m == QLatin1String("fill") ? Fill : m == QLatin1String("stretch") ? Stretch
             : m == QLatin1String("center") ? Center : m == QLatin1String("tile") ? Tile : Fit;
        opacity = qBound(0, o.value(QStringLiteral("opacity")).toInt(100), 100);
        padding = o.value(QStringLiteral("padding")).toInt(-1);
        align   = nhui_align(o, Qt::AlignHCenter);
        action  = o.value(QStringLiteral("action")).toString();
        if (!action.isEmpty() && !nhui_action_known(action)) {
            nh_log("image: unknown action \"%s\"", qPrintable(action));
            action.clear();
        }
    }

    void refresh(NHUIData &) override {
        // Reload only when the file changed, so Home stays quick.
        const QFileInfo fi(file);
        const QDateTime mtime = fi.exists() ? fi.lastModified() : QDateTime();
        if (loaded && mtime == stamp)
            return;
        loaded = true;
        stamp = mtime;
        image = QImage();
        scaled = QImage();
        tooBig = false;
        if (fi.exists()) {
            QImageReader reader(file);
            tooBig = !NHUIInput::image(reader);
            if (tooBig) { update(); return; }
            reader.setAutoTransform(true); // honour JPEG orientation
            // A widget is never bigger than the screen: decode big photos down.
            const QSize size = reader.size();
            if (size.width() > 1448 || size.height() > 1448)
                reader.setScaledSize(size.scaled(1448, 1448, Qt::KeepAspectRatio));
            image = reader.read();
            if (image.isNull())
                nh_log("image: could not read %s: %s", qPrintable(file), qPrintable(reader.errorString()));
            else
                image = image.convertToFormat(QImage::Format_ARGB32_Premultiplied);
        } else {
            nh_log("image: %s not found", qPrintable(file));
        }
        update();
    }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        const int pad = padding >= 0 ? padding : look.framed() ? qBound(8, qMin(width(), height()) / 16, 20) : 0;
        const QRect in = paintFrame(p, rect(), look, pad, padding >= 0);
        if (image.isNull()) {
            p.setRenderHint(QPainter::Antialiasing);
            p.setPen(QPen(look.fg(), 2, Qt::DashLine));
            p.setBrush(Qt::NoBrush);
            p.drawRoundedRect(QRectF(in).adjusted(1, 1, -1, -1), 8, 8);
            p.setPen(look.fg());
            p.setFont(nhui_font(false, NHUI_SMALL));
            p.drawText(in.adjusted(12, 12, -12, -12), Qt::AlignCenter | Qt::TextWordWrap,
                       (tooBig ? nhui_tr("Can't open this image, or it's too big:\n%1") : nhui_tr("Image not found:\n%1")).arg(file.section(QLatin1Char('/'), -1)));
            return;
        }

        p.setRenderHint(QPainter::SmoothPixmapTransform);
        p.setOpacity(opacity / 100.0);
        if (look.framed()) { // keep the picture inside the frame's rounded corners
            QPainterPath clip;
            const qreal r = qMax(0, look.radius - pad);
            clip.addRoundedRect(QRectF(in), r, r);
            p.setClipPath(clip);
        }
        if (mode == Tile) {
            p.setBrushOrigin(in.topLeft());
            p.fillRect(in, QBrush(QPixmap::fromImage(image)));
            return;
        }
        const QRect target = targetRect(in);
        if (scaled.size() != target.size())
            scaled = target.size() == image.size() ? image
                   : image.scaled(target.size(), Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        p.drawImage(target, scaled);
    }

    void mousePressEvent(QMouseEvent *ev) override {
        tap.press(action.isEmpty() ? QRect() : rect(), ev->position().toPoint());
        ev->accept();
    }
    void mouseReleaseEvent(QMouseEvent *ev) override {
        ev->accept();
        if (tap.release(ev->position().toPoint()))
            nhui_run_action(action, this);
    }

private:
    enum Mode { Fit, Fill, Stretch, Center, Tile };

    // Where the (scaled) image goes; Fill and Center may overflow and are clipped.
    QRect targetRect(const QRect &in) const {
        QSize s = image.size();
        if (mode == Stretch)
            return in;
        if (mode == Fit)
            s.scale(in.size(), Qt::KeepAspectRatio);
        else if (mode == Fill)
            s.scale(in.size(), Qt::KeepAspectRatioByExpanding);
        // Center: natural size.
        int x = in.left() + (in.width() - s.width()) / 2;
        if (mode == Fit || mode == Center) {
            if (align & Qt::AlignLeft)  x = in.left();
            if (align & Qt::AlignRight) x = in.right() + 1 - s.width();
        }
        return QRect(QPoint(x, in.top() + (in.height() - s.height()) / 2), s);
    }

    QString file, action;
    Mode mode;
    int opacity, padding;
    Qt::Alignment align;
    bool loaded = false, tooBig = false;
    QDateTime stamp;
    QImage image, scaled;
    NHUITapTracker tap;
};

// --- label

// A line or paragraph of text: "text", "size" (px), "bold", "serif", "align".
class NHUILabel : public NHUIWidget {
public:
    NHUILabel(QWidget *parent, const QJsonObject &o) : NHUIWidget(parent) {
        text  = o.value(QStringLiteral("text")).toString();
        size  = o.value(QStringLiteral("size")).toInt(32);
        bold  = o.value(QStringLiteral("bold")).toBool(false);
        serif = o.value(QStringLiteral("serif")).toBool(true);
        align = nhui_align(o, Qt::AlignLeft);
    }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        const QRect in = paintFrame(p, rect(), look, 20);
        p.setPen(look.mark());
        p.setFont(nhui_font(serif, size, bold));
        p.drawText(in, align | Qt::AlignVCenter | Qt::TextWordWrap, text);
    }

private:
    QString text;
    int size;
    bool bold, serif;
    Qt::Alignment align;
};

NHUI_MAKER(quote) { return new NHUIQuote(parent, o); }
NHUI_MAKER(image) { return new NHUIImage(parent, o); }
NHUI_MAKER(label) { return new NHUILabel(parent, o); }
