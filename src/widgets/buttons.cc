// The quick-action buttons widget, with Nickel's own icons.

#include "../input.h"
#include "common.h"
#include "../koreader_icon.h"

// --- quick actions

// A row (or column, or grid) of buttons: "actions" lists them, in order, from
// books, discover, notebooks, activity, more, sync, wifi and sleep. "labels":
// false shows icons only.
class NHUIActions : public NHUIWidget {
public:
    NHUIActions(QWidget *parent, const QJsonObject &o) : NHUIWidget(parent) {
        for (const QJsonValue &v : o.value(QStringLiteral("actions")).toArray())
            if (nhui_action_known(v.toString()))
                actions.append(v.toString());
            else
                nh_log("actions: unknown action \"%s\"", qPrintable(v.toString()));
        if (actions.isEmpty())
            actions = { QStringLiteral("books"), QStringLiteral("sync"), QStringLiteral("wifi"), QStringLiteral("sleep") };
        labels = o.value(QStringLiteral("labels")).toBool(true);
    }

    void refresh(NHUIData &) override { update(); }

protected:
    // Buttons in the grid that best keeps them square.
    QList<QRect> buttons() const {
        if (variant == QLatin1String("dock"))  return dockSlots();
        if (variant == QLatin1String("chips")) return chipRects();
        QList<QRect> out;
        const int n = actions.size(), gap = 16;
        int bestCols = n, best = -1;
        for (int c = 1; c <= n; c++) {
            const int rows = (n + c - 1) / c;
            const int w = (width() - gap * (c - 1)) / c, h = (height() - gap * (rows - 1)) / rows;
            const int score = qMin(w, h);
            if (score > best) { best = score; bestCols = c; }
        }
        const int rows = (n + bestCols - 1) / bestCols;
        const int w = (width() - gap * (bestCols - 1)) / bestCols, h = (height() - gap * (rows - 1)) / rows;
        for (int i = 0; i < n; i++)
            out.append(QRect((i % bestCols) * (w + gap), (i / bestCols) * (h + gap), w, h));
        return out;
    }

    // Dock: equal slots along one bar.
    QList<QRect> dockSlots() const {
        QList<QRect> out;
        const int n = actions.size();
        // The rows and columns that give each icon the most room.
        int cols = n, best = -1;
        for (int c = 1; c <= n; c++) {
            const int r = (n + c - 1) / c;
            const int s = qMin(width() / c, height() / r);
            if (s > best) { best = s; cols = c; }
        }
        const int rows = (n + cols - 1) / cols;
        for (int i = 0; i < n; i++) {
            const int row = i / cols, inRow = qMin(cols, n - row * cols);
            // A short last row is centred.
            const int x0 = (width() - inRow * width() / cols) / 2;
            out.append(QRect(x0 + (i % cols) * width() / cols, row * height() / rows, width() / cols, height() / rows));
        }
        return out;
    }

    int chipWidth(int i, int ch, bool label) const {
        if (!label) return ch;
        const int s = ch * 55 / 100;
        return ch / 2 + s + 10 + QFontMetrics(nhui_font(false, NHUI_BODY)).horizontalAdvance(nhui_action_label(actions[i])) + ch / 2;
    }

    // Chips: pills sized to their names, in centred rows; the names go when
    // they do not fit.
    QList<QRect> chipRects(bool *labelled = nullptr) const {
        const int gap = 12;
        for (int pass = 0; pass < 2; pass++) {
            const bool label = pass == 0 && labels;
            for (int ch = qBound(40, height(), 64); ch >= 40; ch -= 4) {
                QList<QList<int>> rows{ {} };
                int x = 0;
                for (int i = 0; i < actions.size(); i++) {
                    const int w = qMin(chipWidth(i, ch, label), width());
                    if (x > 0 && x + w > width()) { rows.append(QList<int>()); x = 0; }
                    rows.last().append(i);
                    x += w + gap;
                }
                const int usedH = rows.size() * ch + (rows.size() - 1) * gap;
                if (usedH > height() && (ch > 40 || label)) continue;
                QList<QRect> out;
                while (out.size() < actions.size()) out.append(QRect());
                int y = qMax(0, (height() - usedH) / 2);
                for (const QList<int> &row : rows) {
                    int rw = -gap;
                    for (int i : row) rw += qMin(chipWidth(i, ch, label), width()) + gap;
                    int xx = (width() - rw) / 2;
                    for (int i : row) {
                        const int w = qMin(chipWidth(i, ch, label), width());
                        out[i] = QRect(xx, y, w, ch);
                        xx += w + gap;
                    }
                    y += ch + gap;
                }
                if (labelled) *labelled = label;
                return out;
            }
        }
        if (labelled) *labelled = false;
        return dockSlots();
    }

    void paintEvent(QPaintEvent*) override {
        if (variant == QLatin1String("dock"))  { paintDock(); return; }
        if (variant == QLatin1String("chips")) { paintChips(); return; }
        paintDefault();
    }

    void paintDock() {
        QPainter p(this);
        const QColor fg = look.fg();
        const qreal rr = qMin(28, qMin(width(), height()) / 2);
        if (look.framed()) {
            NHUILook l = look;
            l.radius = int(rr);
            paintFrame(p, rect(), l, 0, true);
        } else {
            p.save();
            p.setRenderHint(QPainter::Antialiasing);
            p.setPen(QPen(fg, 2));
            p.setBrush(Qt::NoBrush);
            p.drawRoundedRect(QRectF(rect()).adjusted(1, 1, -1, -1), rr, rr);
            p.restore();
        }
        const QList<QRect> rs = dockSlots();
        for (int i = 0; i < rs.size(); i++) {
            const int s = qMin(qMin(rs[i].width(), rs[i].height()) * 6 / 10, 88);
            paintIcon(p, actions[i], QRect(rs[i].center().x() - s / 2, rs[i].center().y() - s / 2, s, s), look.mark());
        }
    }

    void paintChips() {
        QPainter p(this);
        bool label = false;
        const QList<QRect> rs = chipRects(&label);
        const bool dark = look.kind == NHUILook::Inverted;
        const QColor fg = dark ? Qt::white : Qt::black, bg = dark ? Qt::black : Qt::white;
        // Chips draw their own fill, so a card colour does not reach them.
        const QColor mk = look.cardTinted() ? fg : look.mark();
        const QFont bf = nhui_font(false, NHUI_BODY);
        for (int i = 0; i < rs.size(); i++) {
            const QRect c = rs[i];
            p.save();
            p.setRenderHint(QPainter::Antialiasing);
            p.setPen(QPen(Qt::black, 2));
            p.setBrush(bg);
            p.drawRoundedRect(QRectF(c).adjusted(1, 1, -1, -1), c.height() / 2.0, c.height() / 2.0);
            p.restore();
            const int s = c.height() * 55 / 100;
            if (!label) {
                paintIcon(p, actions[i], QRect(c.center().x() - s / 2, c.center().y() - s / 2, s, s), mk);
                continue;
            }
            paintIcon(p, actions[i], QRect(c.left() + c.height() / 2 - 4, c.center().y() - s / 2, s, s), mk);
            const QRect tr = c.adjusted(c.height() / 2 - 4 + s + 10, 0, -c.height() / 2 + 4, 0);
            p.setPen(fg);
            p.setFont(bf);
            p.drawText(tr, Qt::AlignLeft | Qt::AlignVCenter,
                       QFontMetrics(bf).elidedText(nhui_action_label(actions[i]), Qt::ElideRight, tr.width()));
        }
    }

    void paintDefault() {
        QPainter p(this);
        const QList<QRect> rs = buttons();
        for (int i = 0; i < rs.size(); i++) {
            const QRect in = paintFrame(p, rs[i], look, qBound(8, qMin(rs[i].width(), rs[i].height()) / 10, 18));
            const QColor fg = look.fg();
            // A wide, short button: the icon on the left, its name beside it.
            if (labels && in.width() >= in.height() * 2 && in.height() >= 40) {
                const int s = qMin(in.height() * 7 / 10, 56);
                paintIcon(p, actions[i], QRect(in.left(), in.center().y() - s / 2, s, s), look.mark());
                const QFont bf = nhui_font(false, NHUI_BODY);
                p.setPen(fg);
                p.setFont(bf);
                const QRect tr = in.adjusted(s + 16, 0, 0, 0);
                p.drawText(tr, Qt::AlignLeft | Qt::AlignVCenter,
                           QFontMetrics(bf).elidedText(nhui_action_label(actions[i]), Qt::ElideRight, tr.width()));
                continue;
            }
            // Otherwise the icon over its name; the name is left out when it
            // would be too small to read.
            const QFont lf = nhui_font(false, NHUI_SMALL);
            const bool label = labels && in.height() >= 90;
            const int lh = label ? QFontMetrics(lf).height() : 0;
            // Without a name the icon can take more of the button.
            const int s = qMin(qMin(in.width(), in.height() - lh - (lh ? 6 : 0)) * (label ? 7 : 9) / 10, 88);
            const QRect icon(in.center().x() - s / 2, in.top() + (in.height() - lh - (lh ? 6 : 0) - s) / 2, s, s);
            paintIcon(p, actions[i], icon, look.mark());
            if (label) {
                p.setPen(fg);
                p.setFont(lf);
                p.drawText(QRect(in.left(), in.bottom() - lh, in.width(), lh), Qt::AlignCenter,
                           QFontMetrics(lf).elidedText(nhui_action_label(actions[i]), Qt::ElideRight, in.width()));
            }
        }
    }

    void mousePressEvent(QMouseEvent *ev) override {
        pressed = -1;
        const QList<QRect> rs = buttons();
        for (int i = 0; i < rs.size(); i++)
            if (rs[i].contains(ev->position().toPoint())) pressed = i;
        ev->accept();
    }
    void mouseReleaseEvent(QMouseEvent *ev) override {
        ev->accept();
        const QList<QRect> rs = buttons();
        if (pressed >= 0 && pressed < rs.size() && rs[pressed].contains(ev->position().toPoint())) {
            const QString a = actions[pressed];
            nhui_run_action(a, this);
            if (a == QLatin1String("wifi")) // show the new state once Nickel has switched
                QTimer::singleShot(1500, this, [this] { update(); });
        }
        pressed = -1;
    }

private:
    // Nickel's own icon for an action, cropped to its ink, scaled to fit
    // size and drawn in fg. Null when this firmware has none of the names.
    struct NickelIcon { QImage img; int dx; };
    // Where Nickel keeps an icon, by its file name. The folders of the usual ones
    // first: going through all of Nickel's files takes a while.
    static QString nickelFile(const QString &name) {
        static QHash<QString, QString> usual;
        const auto it = usual.constFind(name);
        if (it != usual.constEnd()) return *it;
        for (const char *dir : { ":/images/home/", ":/images/statusbar/", ":/images/light/" })
            if (QFile::exists(QLatin1String(dir) + name)) return usual[name] = QLatin1String(dir) + name;
        static QHash<QString, QString> index; // file name -> resource path
        if (index.isEmpty()) {
            QDirIterator it(QStringLiteral(":/"), QDirIterator::Subdirectories);
            while (it.hasNext()) {
                it.next();
                index.insert(it.fileName(), it.filePath());
            }
            index.insert(QStringLiteral("."), QString()); // indexed, even if empty
        }
        return index.value(name);
    }

    static NickelIcon nickelIcon(const QString &a, const QSize &size, const QColor &fg) {
        QStringList names;
        if (a == QLatin1String("books"))          names = { "main_nav_books.png" };
        else if (a == QLatin1String("discover"))  names = { "main_nav_discover.png" };
        else if (a == QLatin1String("more"))      names = { "main_nav_more.png" };
        else if (a == QLatin1String("notebooks")) names = { "my_notebooks_book.png" };
        else if (a == QLatin1String("activity"))  names = { "activity.png" };
        else if (a == QLatin1String("sync"))      names = { "sync.png" };
        else if (a == QLatin1String("sleep"))     names = { "statusbar_control_moon.svg", "statusbar_control_moon.png" };
        else if (a == QLatin1String("wifi"))
            names = nhui_action_state(a) == 0 ? QStringList{ "wifi_disabled.png" } : QStringList{ "wifi05.png", "statusbar_wifi_4.png" };

        // KOReader and custom buttons name their own file: a path, a file
        // in the mod's folder, or one of Nickel's icons by name.
        const QString nickel = QStringLiteral("nickel:"); // looked for when it is its turn
        QStringList paths;
        if (a == QLatin1String("koreader"))
            paths.append(QStringLiteral("builtin:koreader.png")); // KOReader's mark, redrawn as line art
        for (const QString &n : names)
            paths.append(nickel + n);
        const QString own = nhui_action_icon(a);
        if (!own.isEmpty()) {
            if (own.startsWith(QLatin1Char('/')))           paths.append(own);
            else if (QFileInfo::exists(QStringLiteral(NHUI_HOME_DIR) + QLatin1Char('/') + own))
                                                            paths.append(QStringLiteral(NHUI_HOME_DIR) + QLatin1Char('/') + own);
            else                                            paths.append(nickel + own);
        }

        static QHash<QString, NickelIcon> cache;
        for (const QString &wanted : paths) {
            const QString path = wanted.startsWith(nickel) ? nickelFile(wanted.mid(nickel.size())) : wanted;
            if (path.isEmpty())
                continue;
            const QString n = QFileInfo(path).fileName();
            const QString key = QStringLiteral("%1|%2x%3|%4").arg(path).arg(size.width()).arg(size.height()).arg(fg.name());
            auto hit = cache.constFind(key);
            if (hit != cache.constEnd())
                return *hit;
            // SVGs are rendered big, then cropped and scaled like PNGs.
            QBuffer builtin;
            QImageReader reader;
            if (path == QLatin1String("builtin:koreader.png")) {
                builtin.setData(QByteArray::fromRawData(reinterpret_cast<const char*>(nhui_koreader_png), sizeof nhui_koreader_png));
                builtin.open(QIODevice::ReadOnly);
                reader.setDevice(&builtin);
                reader.setFormat("png");
            } else {
                reader.setFileName(path);
                if (!NHUIInput::image(reader)) continue;
            }
            if (n.endsWith(QLatin1String(".svg")))
                reader.setScaledSize(QSize(size.width() * 2, size.width() * 2));
            QImage src = reader.read().convertToFormat(QImage::Format_ARGB32_Premultiplied);
            if (src.isNull())
                continue;
            // Crop to what is drawn: Nickel pads its icons for its own bars.
            int x0 = src.width(), y0 = src.height(), x1 = -1, y1 = -1;
            for (int y = 0; y < src.height(); y++) {
                const QRgb *row = reinterpret_cast<const QRgb*>(src.constScanLine(y));
                for (int x = 0; x < src.width(); x++) {
                    const QRgb c = row[x];
                    if (qAlpha(c) > 24 && qGray(c) < 200) {
                        x0 = qMin(x0, x); x1 = qMax(x1, x);
                        y0 = qMin(y0, y); y1 = qMax(y1, y);
                    }
                }
            }
            if (x1 < x0)
                continue;
            src = src.copy(x0, y0, x1 - x0 + 1, y1 - y0 + 1);
            const int iw = src.width(), ih = src.height();
            // Sized by area rather than by the longer side, so a wide icon
            // (Wi-Fi) and a tall one (the moon) look as big as a round one;
            // never past the box. Some shapes look bigger or smaller than
            // their area says, so they get a nudge.
            qreal weight = 1.0;
            if (a == QLatin1String("sync"))           weight = 0.93; // a full circle reads large
            else if (a == QLatin1String("more"))      weight = 0.8;  // three long lines
            else if (a == QLatin1String("activity"))  weight = 0.9;
            else if (a == QLatin1String("notebooks")) weight = 0.93;
            else if (a == QLatin1String("sleep"))     weight = 0.95;
            else if (a == QLatin1String("koreader"))  weight = 0.88; // solid K and O
            const qreal box = qMin(size.width(), size.height());
            const qreal f = qMin(box * 0.9 * weight / qSqrt(qreal(iw) * ih), qMin(size.width() / qreal(iw), size.height() / qreal(ih)));
            QImage img = src.scaled(qMax(1, qRound(iw * f)), qMax(1, qRound(ih * f)), Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
            // Centred on its weight as much as on its box: half way between,
            // so a crescent sits where the eye expects.
            qreal sum = 0, sx = 0;
            for (int y = 0; y < ih; y++) {
                const QRgb *row = reinterpret_cast<const QRgb*>(src.constScanLine(y));
                for (int x = 0; x < iw; x++) {
                    const qreal ink = qAlpha(row[x]) * (255 - qGray(qUnpremultiply(row[x]))) / 255.0;
                    sum += ink;
                    sx += ink * (x + 0.5);
                }
            }
            const int dx = sum > 0 ? qRound((iw / 2.0 - sx / sum) * f * 0.5) : 0;
            // A small PNG blown up goes soft; steepen its edges so strokes
            // stay crisp on e-ink.
            const bool sharpen = img.width() > src.width() * 6 / 5;
            // Keep only the dark strokes, in the widget's colour.
            for (int y = 0; y < img.height(); y++) {
                QRgb *row = reinterpret_cast<QRgb*>(img.scanLine(y));
                for (int x = 0; x < img.width(); x++) {
                    const QRgb c = row[x];
                    int ink = qAlpha(c) * (255 - qGray(qUnpremultiply(c))) / 255;
                    if (sharpen)
                        ink = qBound(0, (ink - 60) * 255 / 130, 255);
                    row[x] = qPremultiply(qRgba(fg.red(), fg.green(), fg.blue(), ink));
                }
            }
            nh_log("buttons: %s uses Nickel's %s (%dx%d)", qPrintable(a), qPrintable(path), iw, ih);
            const NickelIcon out{ img, dx };
            cache.insert(key, out);
            return out;
        }
        return NickelIcon{ QImage(), 0 };
    }

    static void paintIcon(QPainter &p, const QString &a, const QRect &r, const QColor &fg) {
        const NickelIcon icon = nickelIcon(a, r.size(), fg);
        if (!icon.img.isNull()) {
            const QRectF c = QRectF(r);
            p.drawImage(QPointF(qRound(c.center().x() - icon.img.width() / 2.0) + icon.dx,
                                qRound(c.center().y() - icon.img.height() / 2.0)), icon.img);
            return;
        }
        p.save();
        p.setRenderHint(QPainter::Antialiasing);
        const qreal lw = qMax<qreal>(2, r.width() / 14.0);
        p.setPen(QPen(fg, lw, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);
        const QRectF b = QRectF(r).adjusted(lw, lw, -lw, -lw);
        const qreal W = b.width(), H = b.height();
        if (a == QLatin1String("books")) {
            // Three spines, the last one leaning.
            const qreal w = W / 4.2;
            p.drawRoundedRect(QRectF(b.left(), b.top() + H * 0.1, w, H * 0.9), 2, 2);
            p.drawRoundedRect(QRectF(b.left() + w * 1.15, b.top(), w, H), 2, 2);
            p.save();
            p.translate(b.left() + w * 2.5, b.bottom());
            p.rotate(-14);
            p.drawRoundedRect(QRectF(0, -H * 0.85, w, H * 0.85), 2, 2);
            p.restore();
        } else if (a == QLatin1String("sync")) {
            const QRectF c = b.adjusted(W * 0.08, H * 0.08, -W * 0.08, -H * 0.08);
            p.drawArc(c, 30 * 16, 140 * 16);
            p.drawArc(c, 210 * 16, 140 * 16);
            const auto head = [&](qreal deg, qreal dir) {
                const qreal rad = qDegreesToRadians(deg);
                const QPointF t(c.center().x() + c.width() / 2 * qCos(rad), c.center().y() - c.height() / 2 * qSin(rad));
                const qreal k = W * 0.18;
                const qreal tr = rad + dir * M_PI / 2; // tangent
                p.drawLine(t, t + QPointF(k * qCos(tr + 0.5), -k * qSin(tr + 0.5)));
                p.drawLine(t, t + QPointF(k * qCos(tr - 0.5), -k * qSin(tr - 0.5)));
            };
            head(170, -1);
            head(350, -1);
        } else if (a == QLatin1String("wifi")) {
            const QPointF base(b.center().x(), b.bottom() - H * 0.08);
            for (int k = 1; k <= 3; k++) {
                const qreal rr = H * 0.28 * k;
                p.drawArc(QRectF(base.x() - rr, base.y() - rr, 2 * rr, 2 * rr), 45 * 16, 90 * 16);
            }
            p.setBrush(fg);
            p.drawEllipse(base, lw, lw);
            if (nhui_action_state(a) == 0)
                p.drawLine(b.topLeft() + QPointF(W * 0.08, H * 0.08), b.bottomRight() - QPointF(W * 0.08, H * 0.08));
        } else if (a == QLatin1String("sleep")) {
            QPainterPath moon;
            moon.addEllipse(b.adjusted(W * 0.08, H * 0.08, -W * 0.08, -H * 0.08));
            QPainterPath bite;
            bite.addEllipse(b.adjusted(W * 0.08, H * 0.08, -W * 0.08, -H * 0.08).translated(W * 0.32, -H * 0.22));
            p.setBrush(fg);
            p.drawPath(moon.subtracted(bite));
        } else if (a == QLatin1String("discover")) {
            p.drawEllipse(b.adjusted(W * 0.05, H * 0.05, -W * 0.05, -H * 0.05));
            const QPointF c = b.center();
            QPolygonF needle;
            needle << QPointF(c.x() + W * 0.22, c.y() - H * 0.22) << QPointF(c.x() + W * 0.07, c.y() + H * 0.07)
                   << QPointF(c.x() - W * 0.22, c.y() + H * 0.22) << QPointF(c.x() - W * 0.07, c.y() - H * 0.07);
            p.setBrush(fg);
            p.drawPolygon(needle);
        } else if (a == QLatin1String("notebooks")) {
            const QRectF page(b.left() + W * 0.18, b.top(), W * 0.7, H);
            p.drawRoundedRect(page, 3, 3);
            for (int k = 1; k <= 3; k++)
                p.drawLine(QPointF(page.left() + W * 0.14, page.top() + H * 0.25 * k),
                           QPointF(page.right() - W * 0.12, page.top() + H * 0.25 * k));
            for (int k = 0; k < 4; k++)
                p.drawLine(QPointF(b.left() + W * 0.06, b.top() + H * (0.15 + 0.23 * k)),
                           QPointF(b.left() + W * 0.26, b.top() + H * (0.15 + 0.23 * k)));
        } else if (a == QLatin1String("activity")) {
            const qreal w = W / 5;
            p.setBrush(fg);
            p.drawRect(QRectF(b.left() + w * 0.5, b.top() + H * 0.55, w, H * 0.45));
            p.drawRect(QRectF(b.left() + w * 2, b.top() + H * 0.25, w, H * 0.75));
            p.drawRect(QRectF(b.left() + w * 3.5, b.top() + H * 0.05, w, H * 0.95));
        } else if (a == QLatin1String("koreader") || a.startsWith(QLatin1String("button:"))) {
            // No icon file: the name's first letter in a ring.
            const QRectF c = b.adjusted(W * 0.06, H * 0.06, -W * 0.06, -H * 0.06);
            p.drawEllipse(c);
            QFont f = nhui_font(false, qMax(10, int(H * 0.5)), true);
            p.setFont(f);
            p.setPen(fg);
            const QString name = nhui_action_label(a);
            p.drawText(c, Qt::AlignCenter, name.isEmpty() ? QStringLiteral("?") : name.left(1).toUpper());
        } else { // more
            p.setBrush(fg);
            for (int k = -1; k <= 1; k++)
                p.drawEllipse(QPointF(b.center().x() + k * W * 0.32, b.center().y()), W * 0.09, W * 0.09);
        }
        p.restore();
    }

    QStringList actions;
    bool labels;
    int pressed = -1;
};

NHUI_MAKER(actions) { return new NHUIActions(parent, o); }
