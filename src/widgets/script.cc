// Widgets people write themselves, in JavaScript (docs/widgets.md).
//
// Each widget's widget.js defines draw(g, data, options). It runs in QuickJS
// (qt5/jsengine.h), which has no file or network access and a limit on memory.
// draw() only records shapes and text on g; they are painted after it
// returns, in the widget's style, so a script never touches the painter. A
// watchdog stops a script that runs too long, and any error turns that widget
// into a small notice instead of taking Nickel down.
//
// A script can also keep a little state between draws (draw's fourth argument,
// saved as state.json in the widget's folder) and define tap(name, state,
// data, options), called for areas marked with g.tap(.., "do:name").

#include "../input.h"
#include "common.h"
#include "script.h"
#include "../layouts.h"
#include "../userwidgets.h"
#include <QCryptographicHash>
#include <QSet>
#include <algorithm>
#include <functional>
#include <iterator>


namespace {

const int NHUI_SCRIPT_COMPILE_MS = 1500;
const int NHUI_SCRIPT_DRAW_MS    = 800;
const int NHUI_SCRIPT_MAX_OPS    = 5000;
const int NHUI_SCRIPT_MAX_STATE  = 16 * 1024;
#define NHUI_PICTURES NHUI_HOME_DIR "/.pictures" // the last drawing of each widget

class Watchdog { // the engine looks at the clock itself
public:
    explicit Watchdog(QJSEngine *e) : engine(e) {}
    void arm(int ms) { engine->setTimeLimit(ms); }
    void disarm() { engine->setTimeLimit(0); }
private:
    QJSEngine *engine;
};


// What g offers a script. Everything but measure() and lineHeight() just
// records; the C++ side reads the list back after draw() returns.
const char *const prelude = R"JS(
(function (native, maxOps) {
  'use strict';
  function num(v, d) { v = Number(v); return isFinite(v) ? v : d; }
  function G(w, h, info) {
    this.width = w; this.height = h;
    for (var k in info) this[k] = info[k];
    this._ops = [];
  }
  G.prototype._push = function (op, x, y, w, h, s, o) {
    if (this._ops.length >= maxOps) throw new Error('too many shapes (' + maxOps + ' at most)');
    this._ops.push({ op: op, x: num(x, 0), y: num(y, 0), w: num(w, 0), h: num(h, 0),
                     s: s == null ? '' : String(s), o: o || {} });
    return this;
  };
  G.prototype.text   = function (x, y, w, h, s, o) { return this._push('text', x, y, w, h, s, o); };
  G.prototype.line   = function (x1, y1, x2, y2, o) { return this._push('line', x1, y1, x2, y2, '', o); };
  G.prototype.rect   = function (x, y, w, h, o) { return this._push('rect', x, y, w, h, '', o); };
  G.prototype.circle = function (cx, cy, r, o) { return this._push('circle', cx, cy, r, 0, '', o); };
  G.prototype.arc = function (cx, cy, r, start, sweep, o) {
    o = Object.assign({}, o || {}); o.start = num(start, 0); o.sweep = num(sweep, 360);
    return this._push('arc', cx, cy, r, 0, '', o);
  };
  G.prototype.path = function (points, o) {
    o = Object.assign({}, o || {});
    var flat = [];
    for (var i = 0; i < (points || []).length; i++) {
      var p = points[i];
      flat.push(num(p.x !== undefined ? p.x : p[0], 0), num(p.y !== undefined ? p.y : p[1], 0));
    }
    o.points = flat;
    return this._push('path', 0, 0, 0, 0, '', o);
  };
  G.prototype.bar   = function (x, y, w, h, percent, o) { return this._push('bar', x, y, w, h, num(percent, 0), o); };
  G.prototype.ring  = function (cx, cy, r, percent, o) { return this._push('ring', cx, cy, r, 0, num(percent, 0), o); };
  G.prototype.image = function (x, y, w, h, file, o) { return this._push('image', x, y, w, h, file, o); };
  G.prototype.cover = function (x, y, w, h, book, o) {
    return this._push('cover', x, y, w, h, book && book.id !== undefined ? book.id : book, o);
  };
  G.prototype.tap = function (x, y, w, h, action) {
    if (action && typeof action === 'object' && action.id !== undefined) action = 'book:' + action.id;
    return this._push('tap', x, y, w, h, action, null);
  };
  // Pixel art: rows of characters, each a colour in palette. Pixels are whole
  // and square; the picture is centred in the box unless align/valign say
  // otherwise. Returns where it went: { x, y, w, h, cell }.
  G.prototype.pixels = function (x, y, w, h, rows, palette, o) {
    o = Object.assign({}, o || {});
    var cols = 0, i;
    for (i = 0; i < rows.length; i++) cols = Math.max(cols, rows[i].length);
    if (!cols) return { x: x, y: y, w: 0, h: 0, cell: 0 };
    if (cols > 256 || rows.length > 256) throw new Error('pixel art can be 256 by 256 at most');
    var cell = Math.max(1, Math.floor(Math.min(w / cols, h / rows.length)));
    var pw = cell * cols, ph = cell * rows.length;
    x = Math.round(o.align === 'left' ? x : o.align === 'right' ? x + w - pw : x + (w - pw) / 2);
    y = Math.round(o.valign === 'top' ? y : o.valign === 'bottom' ? y + h - ph : y + (h - ph) / 2);
    o.keys = ''; o.colours = [];
    for (var k in palette) if (k.length === 1) { o.keys += k; o.colours.push(String(palette[k])); }
    this._push('pixels', x, y, pw, ph, rows.join('\n'), o);
    return { x: x, y: y, w: pw, h: ph, cell: cell };
  };
  G.prototype.measure    = function (s, o) { return native.measure(String(s), o || {}); };
  G.prototype.lineHeight = function (o) { return native.lineHeight(o || {}); };
  // A date in the Kobo's language: a Date, or a day as the data has them.
  G.prototype.date = function (d, format) {
    var m = typeof d === 'string' && /^(\d{4})-(\d\d)-(\d\d)/.exec(d);
    if (m) d = new Date(+m[1], m[2] - 1, +m[3]);
    if (!(d instanceof Date) || isNaN(d)) return '';
    return native.date(d.getFullYear(), d.getMonth() + 1, d.getDate(), format == null ? 'd MMMM' : String(format));
  };
  G.prototype.heading = function (s, o) {
    var h = native.lineHeight({ size: 'head' });
    this.text(0, 0, this.width, h, s, Object.assign({ size: 'head' }, o || {}));
    return h;
  };
  function parse(text) {
    try { var s = JSON.parse(text); if (s && typeof s === 'object') return s; } catch (e) {}
    return {};
  }
  return {
    draw: function (fns, w, h, info, data, opts, saved) {
      var g = new G(w, h, info), state = parse(saved);
      fns.draw(g, data, opts, state);
      return { ops: g._ops, state: JSON.stringify(state) };
    },
    tap: function (fns, name, data, opts, saved) {
      var state = parse(saved);
      if (fns.tap) fns.tap(name, state, data, opts);
      return JSON.stringify(state);
    }
  };
})
)JS";

struct Engine {
    QJSEngine js;
    Watchdog dog{ &js };
    NHUIScriptNative native;
    QJSValue runner;
    QHash<const NHUIUserWidget *, QJSValue> compiled; // { draw, tap }, or an Error
    QHash<const NHUIUserWidget *, qint64> compiledAt;  // the script's mtime when compiled
    QHash<const NHUIUserWidget *, int> uses;           // Uses flags
};

// What a script's text mentions that can change its drawing on its own.
enum Uses { UsesClock = 1, UsesChance = 2 };

qint64 scriptTime(const NHUIUserWidget *kind) { return QFileInfo(kind->script).lastModified().toMSecsSinceEpoch(); }

Engine *theEngine = nullptr;

Engine *engine() {
    Engine *&e = theEngine;
    if (!e) {
        e = new Engine;
        e->js.installExtensions(QJSEngine::ConsoleExtension);
        QJSValue native = e->js.newObject();
        native.setProperty(QStringLiteral("measure"), e->js.newFunction([](const QJSValueList &a) {
            return QJSValue(theEngine->native.measure(a.value(0).toString(), a.value(1))); }));
        native.setProperty(QStringLiteral("lineHeight"), e->js.newFunction([](const QJSValueList &a) {
            return QJSValue(theEngine->native.lineHeight(a.value(0))); }));
        native.setProperty(QStringLiteral("date"), e->js.newFunction([](const QJSValueList &a) {
            return QJSValue(theEngine->native.date(a.value(0).toInt(), a.value(1).toInt(), a.value(2).toInt(), a.value(3).toString())); }));

        e->runner = e->js.evaluate(QString::fromUtf8(prelude)).call({ native, NHUI_SCRIPT_MAX_OPS });
        if (e->runner.isError())
            nh_log("widgets: prelude failed: %s", qPrintable(e->runner.toString()));
    }
    return e;
}

// Calls fn with a time limit. A stopped call comes back as an Error.
QJSValue callLimited(Engine *e, QJSValue fn, const QJSValueList &args, int ms) {
    e->js.setInterrupted(false);
    e->dog.arm(ms);
    QJSValue r = fn.call(args);
    e->dog.disarm();
    if (e->js.isInterrupted()) {
        e->js.setInterrupted(false);
        return e->js.newErrorObject(QJSValue::GenericError, QStringLiteral("took longer than %1 ms").arg(ms));
    }
    return r;
}

QString describe(const QJSValue &err, const NHUIUserWidget *kind) {
    QString s = err.toString();
    if (s.startsWith(QLatin1String("Error: "))) s = s.mid(7);
    const int line = err.property(QStringLiteral("lineNumber")).toInt();
    if (line > 0) s = QFileInfo(kind->script).fileName() + QLatin1Char(':') + QString::number(line) + QStringLiteral(": ") + s;
    return s;
}

// { draw, tap } for kind, compiling it the first time or after the file changed.
QJSValue functionsOf(Engine *e, const NHUIUserWidget *kind) {
    const qint64 mtime = scriptTime(kind);
    auto it = e->compiled.find(kind);
    if (it != e->compiled.end() && e->compiledAt.value(kind) == mtime)
        return *it;
    QFile f(kind->script);
    QJSValue fn;
    const QByteArray text = NHUIInput::read(f, 512 * 1024);
    if (text.isNull()) {
        fn = e->js.newErrorObject(QJSValue::GenericError, QStringLiteral("can't read %1").arg(QFileInfo(kind->script).fileName()));
    } else {
        // Its own scope, so widgets can't trip over each other's names. The
        // wrapper's first line is line 0, so errors keep the file's numbering.
        e->uses.insert(kind, (text.contains("Date") ? UsesClock : 0) | (text.contains("random") ? UsesChance : 0));
        const QString src = QStringLiteral("(function () { ") + QString::fromUtf8(text)
                          + QStringLiteral("\n;return { draw: typeof draw === 'function' ? draw : null,"
                                           " tap: typeof tap === 'function' ? tap : null };\n})");
        e->js.setInterrupted(false);
        e->dog.arm(NHUI_SCRIPT_COMPILE_MS);
        QJSValue factory = e->js.evaluate(src, kind->script, 1);
        e->dog.disarm();
        if (e->js.isInterrupted()) {
            e->js.setInterrupted(false);
            factory = e->js.newErrorObject(QJSValue::GenericError, QStringLiteral("took too long to load"));
        }
        fn = factory.isError() ? factory : callLimited(e, factory, {}, NHUI_SCRIPT_COMPILE_MS);
        if (!fn.isError() && !fn.property(QStringLiteral("draw")).isCallable())
            fn = e->js.newErrorObject(QJSValue::ReferenceError, QStringLiteral("no draw(g, data, options) function"));
    }
    e->compiled.insert(kind, fn);
    e->compiledAt.insert(kind, mtime);
    return fn;
}

QFont fontFrom(const QJSValue &o) {
    const QJSValue sz = o.property(QStringLiteral("size"));
    const QString name = sz.isString() ? sz.toString() : QString();
    int px = NHUI_HEAD;
    bool serif = false, bold = false;
    if (sz.isNumber())                       px = qBound(8, qRound(sz.toNumber()), 400);
    else if (name == QLatin1String("small")) px = NHUI_SMALL;
    else if (name == QLatin1String("body"))  px = NHUI_BODY;
    else if (name == QLatin1String("title")) { px = NHUI_TITLE; serif = bold = true; }
    if (o.hasProperty(QStringLiteral("serif"))) serif = o.property(QStringLiteral("serif")).toBool();
    if (o.hasProperty(QStringLiteral("bold")))  bold  = o.property(QStringLiteral("bold")).toBool();
    return nhui_font(serif, px, bold);
}

// Lines of text that fit width, at most maxLines, the last one elided.
QStringList wrapLines(const QFontMetrics &fm, const QString &text, int width, int maxLines) {
    QStringList out;
    for (const QString &para : text.split(QLatin1Char('\n'))) {
        const QStringList words = para.split(QLatin1Char(' '), Qt::SkipEmptyParts);
        QString cur;
        for (const QString &w : words) {
            const QString t = cur.isEmpty() ? w : cur + QLatin1Char(' ') + w;
            if (cur.isEmpty() || fm.horizontalAdvance(t) <= width) { cur = t; continue; }
            out << cur;
            cur = w;
        }
        out << cur;
    }
    if (out.size() > maxLines) {
        QStringList rest = out.mid(maxLines - 1);
        out = out.mid(0, maxLines - 1);
        out << rest.join(QLatin1Char(' ')) + QStringLiteral(" \u2026");
    }
    for (QString &l : out) l = fm.elidedText(l, Qt::ElideRight, width);
    return out;
}

// What each widget remembers, by type: the JSON text and the date of the file
// it came from, so a state.json changed or deleted over USB is noticed.
struct Saved { QString text; qint64 mtime = -1; };
QHash<QString, Saved> &savedStates() { static QHash<QString, Saved> h; return h; }

QString stateFile(const NHUIUserWidget *kind) { return kind->dir + QStringLiteral("/state.json"); }

QString loadState(const NHUIUserWidget *kind) {
    Saved &s = savedStates()[kind->type];
    const QFileInfo fi(stateFile(kind));
    const qint64 mtime = fi.exists() ? fi.lastModified().toMSecsSinceEpoch() : 0;
    if (s.mtime == mtime) return s.text;
    s.mtime = mtime;
    s.text = QStringLiteral("{}");
    QFile f(fi.filePath());
    const auto bytes = NHUIInput::read(f, NHUI_SCRIPT_MAX_STATE);
    if (!bytes.isNull()) s.text = QString::fromUtf8(bytes);
    return s.text;
}

// Written only when it changed, and in one go, so a crash can't leave half.
bool saveState(const NHUIUserWidget *kind, const QString &text) {
    if (text == loadState(kind)) return false;
    const QByteArray bytes = text.toUtf8();
    if (bytes.size() > NHUI_SCRIPT_MAX_STATE) {
        nh_log("widgets: %s: state is over %d bytes, not saved", qPrintable(kind->type), NHUI_SCRIPT_MAX_STATE);
        return false;
    }
    QSaveFile f(stateFile(kind));
    if (!f.open(QIODevice::WriteOnly) || f.write(bytes) != bytes.size() || !f.commit()) {
        nh_log("widgets: %s: can't save its state", qPrintable(kind->type));
        return false;
    }
    Saved &s = savedStates()[kind->type];
    s.text = text;
    s.mtime = QFileInfo(stateFile(kind)).lastModified().toMSecsSinceEpoch();
    return true;
}

} // namespace

double NHUIScriptNative::measure(const QString &text, const QJSValue &opts) const {
    return QFontMetrics(fontFrom(opts)).horizontalAdvance(text);
}

double NHUIScriptNative::lineHeight(const QJSValue &opts) const {
    return QFontMetrics(fontFrom(opts)).height();
}

QString NHUIScriptNative::date(int year, int month, int day, const QString &format) const {
    const QDate d(year, month, day);
    return d.isValid() ? nhui_date(d, format.toUtf8().constData()) : QString();
}

namespace {

class NHUIScript : public NHUIWidget {
public:
    NHUIScript(QWidget *parent, const QJsonObject &o) : NHUIWidget(parent), entry(o) {
        type = o.value(QStringLiteral("type")).toString();
        kind = nhui_user_widget(type);
        instances().insert(this);
    }

    ~NHUIScript() override { instances().remove(this); NHUIMinute::leave(this); }

    void refresh(NHUIData &d) override {
        const NHUIUserWidget *before = kind;
        kind = nhui_user_widget(type); // it may have been edited since
        const QJsonObject had = data;
        data = QJsonObject();
        books.clear();
        if (kind) collect(d);
        for (auto it = covers.begin(); it != covers.end(); ++it) // looks again for missing thumbnails
            it->set(books.value(it.key().section(QLatin1Char('\n'), 1)));
        if (kind == before && data == had && stillGood()) return;
        dirty = true;
        update();
    }

protected:
    void showEvent(QShowEvent *ev) override { NHUIWidget::showEvent(ev); follow(); if (unsaved) saveSoon(); }
    void hideEvent(QHideEvent *ev) override { NHUIWidget::hideEvent(ev); NHUIMinute::leave(this); }
    void resizeEvent(QResizeEvent *ev) override { NHUIWidget::resizeEvent(ev); dirty = true; }

    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const QRect in = paintFrame(p, rect(), look, qBound(12, qMin(width(), height()) / 8, 24));
        if (dirty || lastLook != lookKey() || in.size() != box) {
            box = in.size();
            origin = in.topLeft();
            lastLook = lookKey();
            dirty = true;
            if (live() && kind && !warm()) { // drawn once Home is on screen
                waiting = true;
                warmUp();
                if (pictureName() != shownName) loadPicture();
                if (!picture.isNull()) p.drawImage(0, 0, picture);
                return;
            }
            run();
        }
        if (!error.isEmpty()) {
            paintError(p, in);
            return;
        }
        paintOps(p);
    }

    void mousePressEvent(QMouseEvent *ev) override {
        const QPoint pos = ev->position().toPoint();
        pressed = -1;
        for (int i = taps.size() - 1; i >= 0; i--)
            if (taps[i].first.contains(pos)) { pressed = i; break; }
        const QRect r = pressed < 0 ? QRect() : taps[pressed].first;
        tapper.press(r, pos);
        const QString a = pressed < 0 ? QString() : taps[pressed].second;
        hold.press(this, a.startsWith(QLatin1String("book:")) ? a.mid(5) : QString(), r);
        ev->accept();
    }
    void mouseReleaseEvent(QMouseEvent *ev) override {
        ev->accept();
        const bool held = hold.release();
        if (!tapper.release(ev->position().toPoint()) || held || pressed < 0 || pressed >= taps.size()) return;
        const QString a = taps[pressed].second;
        if (a.startsWith(QLatin1String("book:"))) nhui_open_book(a.mid(5), this);
        else if (a.startsWith(QLatin1String("do:"))) runTap(a.mid(3));
        else if (nhui_action_known(a))           nhui_run_action(a, this);
    }

private:
    // Only widgets on Home save state, not the editor's previews.
    bool live() const { return property("nhuiType").isValid(); }

    void runTap(const QString &name) {
        Engine *e = engine();
        if (!kind || !live() || e->runner.isError()) return;
        const QJSValue fns = functionsOf(e, kind);
        if (fns.isError()) return;
        const QJSValue r = callLimited(e, e->runner.property(QStringLiteral("tap")),
            { fns, name, e->js.toScriptValue(data), e->js.toScriptValue(options()), loadState(kind) }, NHUI_SCRIPT_DRAW_MS);
        if (r.isError()) {
            setError(describe(r, kind));
            update();
            return;
        }
        saveState(kind, r.toString());
        // Every copy of this widget shares the state.
        for (NHUIScript *w : instances())
            if (w->type == type) { w->dirty = true; w->update(); }
    }

    // Starting the engine and loading the scripts takes a while, so the first
    // time, Home shows without waiting for it. It's done in steps, so taps get
    // through in between, and the widgets then appear together, in one update.
    static bool &warm() { static bool w = false; return w; }
    static void warmUp() {
        static bool started = false;
        if (started) return;
        started = true;
        QTimer::singleShot(100, qApp, [] { warmStep(); });
    }
    static void warmStep() {
        if (!theEngine) {
            engine();
            QTimer::singleShot(0, qApp, [] { warmStep(); });
            return;
        }
        for (NHUIScript *w : instances()) {
            if (!w->waiting) continue;
            w->waiting = false;
            if (w->dirty) w->run();
            QTimer::singleShot(0, qApp, [] { warmStep(); });
            return;
        }
        warm() = true;
        for (NHUIScript *w : instances()) {
            // The saved picture stays when it's still right: no need to update the screen.
            if (w->picture.isNull() || w->dirty || !w->error.isEmpty() || digest(w->draw()) != w->savedDigest) w->update();
            w->picture = QImage();
        }
        saveSoon();
    }

    // The last drawing of each widget on Home is kept as a picture, to show
    // after a restart until the engine is up. Not for clocks, or scripts that
    // may show the time or something random: an old one would be wrong.
    bool keepsPicture() const {
        if (!kind || !error.isEmpty() || !theEngine) return false;
        return kind->tickMinutes ? kind->tickMinutes > 1 : theEngine->uses.value(kind) == 0;
    }
    // The same widget at the same size, with the same options and look.
    QString pictureName() const {
        const QByteArray id = lookKey().toUtf8() + QByteArray::number(width()) + 'x' + QByteArray::number(height());
        return entryName(entry) + QString::fromLatin1(QCryptographicHash::hash(id, QCryptographicHash::Sha1).toHex().left(12)) + QStringLiteral(".png");
    }
    // The first part of the name: all that's known of a page that isn't built.
    static QString entryName(QJsonObject o) {
        for (const char *k : { "x", "y", "w", "h" }) o.remove(QLatin1String(k));
        const QByteArray id = QJsonDocument(o).toJson(QJsonDocument::Compact);
        return QString::fromLatin1(QCryptographicHash::hash(id, QCryptographicHash::Sha1).toHex().left(12)) + QLatin1Char('-');
    }
    static QByteArray digest(const QImage &img) {
        QCryptographicHash h(QCryptographicHash::Sha1);
        for (int y = 0; y < img.height(); y++)
            h.addData(QByteArrayView(reinterpret_cast<const char *>(img.constScanLine(y)), img.width() * 4));
        return h.result().toHex();
    }
    void loadPicture() {
        shownName = pictureName();
        picture = QImage(QStringLiteral(NHUI_PICTURES "/") + shownName);
        if (picture.size() != size()) picture = QImage();
        savedDigest = picture.text(QStringLiteral("digest")).toLatin1(); // of the drawing itself: PNG rounds soft edges
    }
    QImage draw() {
        QImage img(size(), QImage::Format_ARGB32_Premultiplied);
        img.fill(Qt::transparent);
        QPainter p(&img);
        p.setRenderHint(QPainter::Antialiasing);
        paintOps(p);
        return img;
    }

    // Saves what changed a little after the drawing, one widget at a time, and
    // only while Home shows (over USB the folder belongs to the computer).
    static void saveSoon() {
        static QTimer *t = nullptr;
        if (!t) {
            t = new QTimer(qApp);
            t->setSingleShot(true);
            QObject::connect(t, &QTimer::timeout, qApp, [] { if (saveOne()) t->start(50); });
        }
        t->start(5000);
    }
    static bool saveOne() {
        QSet<QString> inUse;
        for (NHUIScript *w : instances()) {
            if (!w->live() || !w->isVisible()) continue;
            if (w->unsaved && !w->dirty) { w->savePicture(); return true; }
            inUse.insert(w->pictureName());
        }
        if (inUse.isEmpty()) return false;
        QSet<QString> elsewhere; // on the other pages
        for (const QJsonValue &v : nhui_widgets_elsewhere()) elsewhere.insert(entryName(v.toObject()));
        QDir dir(QStringLiteral(NHUI_PICTURES)); // of widgets since removed, resized or changed
        for (const QString &f : dir.entryList(QDir::Files))
            if (!inUse.contains(f) && !elsewhere.contains(f.left(13))) dir.remove(f);
        return false;
    }
    void savePicture() {
        unsaved = false;
        const QString name = pictureName();
        if (!keepsPicture()) return;
        QImage img = draw();
        const QByteArray d = digest(img);
        if (name == shownName && d == savedDigest) return;
        QDir(QStringLiteral(NHUI_HOME_DIR)).mkdir(QStringLiteral(".pictures"));
        img.setText(QStringLiteral("digest"), QString::fromLatin1(d));
        QSaveFile f(QStringLiteral(NHUI_PICTURES "/") + name);
        if (!f.open(QIODevice::WriteOnly) || !img.save(&f, "PNG") || !f.commit()) return;
        shownName = name;
        savedDigest = d;
    }

    void paintOps(QPainter &p) {
        p.setClipRect(rect());
        p.translate(origin);
        for (const Op &op : ops) paintOp(p, op);
    }

    // Whether the last drawing would come out the same, given the same data.
    // Scripts that ask for a refresh are drawn again after that long (at most
    // ten minutes); others by what they use.
    bool stillGood() const {
        if (dirty || !error.isEmpty() || !theEngine || theEngine->compiledAt.value(kind, -1) != scriptTime(kind)) return false;
        if (loadState(kind) != drawnState) return false;
        const QDateTime now = QDateTime::currentDateTime();
        const int uses = theEngine->uses.value(kind);
        const auto sameMinute = [&] {
            return now.date() == drawnAt.date() && now.time().hour() == drawnAt.time().hour()
                && now.time().minute() == drawnAt.time().minute();
        };
        if (kind->tickMinutes == 1) return sameMinute();
        if (kind->tickMinutes)
            return now.date() == drawnAt.date() && now.time().hour() == drawnAt.time().hour() && qAbs(drawnAt.secsTo(now)) < 600;
        if (uses & UsesChance) return false;
        return !(uses & UsesClock) || sameMinute();
    }

    static QSet<NHUIScript *> &instances() { static QSet<NHUIScript *> s; return s; }

    struct Op {
        QString kind, s;
        QRectF r;
        QPolygonF pts;
        QFont font;
        QStringList text; // the lines, fitted and wrapped
        QColor colour, fill, stroke;
        qreal width = 2, radius = 0, start = 0, sweep = 360, opacity = 1;
        int align = Qt::AlignLeft | Qt::AlignVCenter;
        bool closed = false;
        QString mode;
        QImage img;        // pixel art, one pixel per character
        qreal rotate = 0;  // degrees clockwise about the box's centre
    };

    QString lookKey() const {
        return QString::number(look.kind) + look.tint + QString::number(look.tintCard) + variant + QLatin1Char(' ')
             + nhui_accent().name() + QString::number(nhui_text_pct()) + QString::number(nhui_accessibility_scale()) + nhui_look_font()
             + nhui_locale().name();
    }

    void follow() {
        if (!kind || !kind->tickMinutes) return;
        NHUIMinute::follow(this, [this] {
            if (!kind || !kind->tickMinutes) return;
            const QDateTime now = QDateTime::currentDateTime();
            if (kind->tickMinutes > 1 && now.date() == drawnAt.date() && now.time().hour() == drawnAt.time().hour()) return;
            dirty = true;
            update();
        });
    }

    static QJsonObject bookJson(const NHUIBook &b) {
        static const char *const status[] = { "unread", "reading", "finished" };
        return { { QStringLiteral("id"), b.id }, { QStringLiteral("title"), b.title },
                 { QStringLiteral("author"), b.author }, { QStringLiteral("percent"), b.percent },
                 { QStringLiteral("status"), QLatin1String(status[qBound(0, b.status, 2)]) },
                 { QStringLiteral("added"), day(nhui_nickel_date(b.added)) },
                 { QStringLiteral("lastRead"), day(nhui_nickel_date(b.lastRead)) },
                 { QStringLiteral("finished"), day(nhui_nickel_date(b.finishedAt)) } };
    }
    static QJsonValue day(const QDate &d) { return d.isValid() ? QJsonValue(d.toString(Qt::ISODate)) : QJsonValue(QJsonValue::Null); }

    QJsonObject keep(const NHUIBook &b) {
        if (!b.id.isEmpty()) books.insert(b.id, b);
        return bookJson(b);
    }
    // For a highlight's or a word's book, which come without their dates.
    QJsonObject keepWhole(NHUIData &d, const NHUIBook &b) {
        return keep(b.id.isEmpty() ? b : d.booksById({ b.id }).value(b.id));
    }

    // The same for every widget, so only the first in a refresh works it out.
    static QJsonObject common(NHUIData &d) {
        QJsonObject data;
        const NHUIReading &r = d.reading();
        if (r.hasCurrent) {
            QJsonObject b = bookJson(r.current);
            b[QStringLiteral("minutesLeft")] = r.secondsLeft / 60;
            b[QStringLiteral("chapterMinutesLeft")] = r.chapterSecondsLeft / 60;
            b[QStringLiteral("minutesSpent")] = r.currentSpent / 60;
            data[QStringLiteral("book")] = b;
        } else {
            data[QStringLiteral("book")] = QJsonValue::Null;
        }
        const QMap<QDate, int> &hist = d.history();
        const QDate today = QDate::currentDate();
        data[QStringLiteral("stats")] = QJsonObject{
            { QStringLiteral("finished"), r.finished }, { QStringLiteral("reading"), r.inProgress },
            { QStringLiteral("library"), r.library }, { QStringLiteral("minutesRead"), double(d.secondsRead() / 60) },
            { QStringLiteral("streak"), nhui_streak(hist) }, { QStringLiteral("todayMinutes"), hist.value(today) / 60 },
            { QStringLiteral("finishedThisYear"), d.finishedSince(QDate(today.year(), 1, 1)) },
        };
        data[QStringLiteral("days")] = lastDays(hist, DefaultDays);
        data[QStringLiteral("battery")] = battery();
        return data;
    }

    enum { DefaultDays = 35, MaxDays = 400 }; // the history goes back no further
    static QJsonArray lastDays(const QMap<QDate, int> &hist, int n) {
        const QDate today = QDate::currentDate();
        QJsonArray days;
        for (int i = n - 1; i >= 0; i--) {
            const QDate day = today.addDays(-i);
            days.append(QJsonObject{ { QStringLiteral("date"), day.toString(Qt::ISODate) },
                                     { QStringLiteral("minutes"), hist.value(day) / 60 } });
        }
        return days;
    }

    // The books read on each of the last n days, the longest first.
    QJsonArray booksByDay(NHUIData &d, int n) {
        const QMap<QDate, QMap<QString, int>> read = d.bookHistory(QDate::currentDate().addDays(1 - n));
        QStringList ids;
        for (const QMap<QString, int> &one : read) ids += one.keys();
        ids.removeDuplicates();
        const QHash<QString, NHUIBook> known = d.booksById(ids);
        QJsonArray out;
        for (auto it = read.constBegin(); it != read.constEnd(); ++it) {
            QList<QPair<int, QString>> order;
            for (auto b = it.value().constBegin(); b != it.value().constEnd(); ++b)
                if (b.value() >= 60) order.append({ -b.value(), b.key() });
            if (order.isEmpty()) continue;
            std::sort(order.begin(), order.end());
            QJsonArray list;
            for (const QPair<int, QString> &b : order)
                list.append(QJsonObject{ { QStringLiteral("book"), keep(known.value(b.second)) }, { QStringLiteral("minutes"), -b.first / 60 } });
            out.append(QJsonObject{ { QStringLiteral("date"), it.key().toString(Qt::ISODate) }, { QStringLiteral("books"), list } });
        }
        return out;
    }

    void collect(NHUIData &d) {
        if (d.scriptData.isEmpty()) d.scriptData = common(d);
        data = d.scriptData;
        if (d.reading().hasCurrent) keep(d.reading().current);

        if (kind->picksBooks) { // whatever is chosen under Options
            const QJsonObject o = options();
            QJsonArray list;
            for (const NHUIBook &b : d.books(o.value(QStringLiteral("source")).toString(),
                                             o.value(QStringLiteral("collection")).toString(), 24, nhui_book_status(o)))
                list.append(keep(b));
            data[QStringLiteral("books")] = list;
        }
        for (const QString &need : kind->needs) {
            if (kind->picksBooks && need.startsWith(QLatin1String("books"))) continue;
            // "name" or "name:how"
            const QString what = need.section(QLatin1Char(':'), 0, 0), how = need.section(QLatin1Char(':'), 1);
            const int days = how.isEmpty() ? int(DefaultDays) : qBound(1, how.toInt(), int(MaxDays));
            if (what == QLatin1String("books")) {
                const QString source = how.isEmpty() ? QStringLiteral("recent") : how;
                QJsonArray list;
                for (const NHUIBook &b : d.books(source, QString(), 24)) list.append(keep(b));
                data[QStringLiteral("books")] = list;
            } else if (what == QLatin1String("description")) {
                data[QStringLiteral("description")] = d.description(d.reading().current.id);
            } else if (what == QLatin1String("highlight")) { // daily, latest or random
                NHUIHighlight h;
                data[what] = d.highlight(how, 400, h)
                    ? QJsonValue(QJsonObject{ { QStringLiteral("text"), h.text }, { QStringLiteral("book"), keepWhole(d, h.book) } })
                    : QJsonValue(QJsonValue::Null);
            } else if (what == QLatin1String("word")) { // the same
                NHUIWord w;
                data[what] = d.word(how, w)
                    ? QJsonValue(QJsonObject{ { QStringLiteral("text"), w.text }, { QStringLiteral("book"), keepWhole(d, w.book) },
                                              { QStringLiteral("date"), day(w.when.toLocalTime().date()) } })
                    : QJsonValue(QJsonValue::Null);
            } else if (what == QLatin1String("series")) {
                NHUISeriesNext s;
                const bool next = d.seriesNext(s);
                data[what] = s.series.isEmpty() ? QJsonValue(QJsonValue::Null)
                    : QJsonValue(QJsonObject{ { QStringLiteral("name"), s.series }, { QStringLiteral("number"), s.number },
                                              { QStringLiteral("book"), next ? QJsonValue(keep(s.book)) : QJsonValue(QJsonValue::Null) } });
            } else if (what == QLatin1String("upnext")) { // of the collection picked under Options, if any
                QString series;
                QJsonArray list;
                for (const NHUIBook &b : d.upNext(kind->picksBooks ? options().value(QStringLiteral("collection")).toString() : QString(), 24, series))
                    list.append(keep(b));
                data[what] = list;
            } else if (what == QLatin1String("chapter")) {
                NHUIChapter c;
                if (!d.chapter(c)) {
                    data[what] = QJsonValue(QJsonValue::Null);
                    continue;
                }
                QJsonArray starts;
                for (const qreal at : c.starts) starts.append(double(at));
                data[what] = QJsonObject{ { QStringLiteral("title"), c.title }, { QStringLiteral("number"), c.index },
                                          { QStringLiteral("count"), c.count }, { QStringLiteral("percent"), c.percent },
                                          { QStringLiteral("minutesLeft"), c.secondsLeft / 60 }, { QStringLiteral("starts"), starts } };
            } else if (what == QLatin1String("collections")) {
                QJsonArray list;
                for (const NHUICollection &c : d.collections(1000, 0))
                    list.append(QJsonObject{ { QStringLiteral("name"), c.name }, { QStringLiteral("count"), c.count } });
                data[what] = list;
            } else if (what == QLatin1String("days")) {
                data[what] = lastDays(d.history(), days);
            } else if (what == QLatin1String("history")) {
                data[what] = booksByDay(d, days);
            }
        }
    }

    static QJsonObject battery() {
        auto readLine = [](const QString &file) {
            QFile f(file);
            return f.open(QIODevice::ReadOnly) ? QString::fromLatin1(f.readLine()).trimmed() : QString();
        };
        QString dir = QStringLiteral("/sys/class/power_supply/battery");
        if (readLine(dir + QStringLiteral("/capacity")).isEmpty()) {
            const QDir ps(QStringLiteral("/sys/class/power_supply"));
            for (const QString &e : ps.entryList(QDir::Dirs | QDir::NoDotAndDotDot))
                if (readLine(ps.filePath(e) + QStringLiteral("/type")) == QLatin1String("Battery")) { dir = ps.filePath(e); break; }
        }
        bool ok = false;
        const int level = readLine(dir + QStringLiteral("/capacity")).toInt(&ok);
        return { { QStringLiteral("level"), ok ? QJsonValue(level) : QJsonValue(QJsonValue::Null) },
                 { QStringLiteral("charging"), readLine(dir + QStringLiteral("/status")) == QLatin1String("Charging") } };
    }

    // The widget's options, with each declared option's default filled in.
    QJsonObject options() const {
        QJsonObject o = entry;
        for (const NHUIUserWidget::Opt &opt : kind->opts) {
            const QString key = QString::fromUtf8(opt.key);
            if (o.contains(key)) continue;
            if (opt.kind == "bool")        o[key] = opt.def == "true";
            else if (opt.kind == "number") o[key] = opt.def.toInt();
            else                           o[key] = QString::fromUtf8(opt.def);
        }
        return o;
    }

    void setError(const QString &e) {
        if (e == error) return;
        error = e;
        if (!kind) return;
        const QString log = kind->dir + QStringLiteral("/error.log");
        if (e.isEmpty()) {
            QFile::remove(log);
            return;
        }
        nh_log("widgets: %s: %s", qPrintable(type), qPrintable(e));
        QFile f(log);
        if (f.open(QIODevice::WriteOnly | QIODevice::Truncate))
            f.write((QDateTime::currentDateTime().toString(Qt::ISODate) + QLatin1Char(' ') + e + QLatin1Char('\n')).toUtf8());
    }

    void run() {
        const NHUITextScope scope(textStyle()); // it also runs outside a paint, once the engine is up
        dirty = false;
        ops.clear();
        taps.clear();
        if (!kind) { error = nhui_tr("This widget's folder is gone"); return; }
        Engine *e = engine();
        if (e->runner.isError()) { setError(e->runner.toString()); return; }
        QJSValue fn = functionsOf(e, kind);
        if (fn.isError()) { setError(describe(fn, kind)); return; }

        const QColor fg = look.fg();
        static const char *const styles[] = { "bare", "card", "inverted", "outline", "paper", "badge" };
        QJSValue info = e->js.newObject();
        info.setProperty(QStringLiteral("variant"), variant);
        info.setProperty(QStringLiteral("style"), QLatin1String(styles[look.kind]));
        info.setProperty(QStringLiteral("dark"), fg.lightness() > 128);
        info.setProperty(QStringLiteral("colour"), nhui_colour_screen());
        info.setProperty(QStringLiteral("color"), nhui_colour_screen());
        info.setProperty(QStringLiteral("clock24"),
            !nhui_locale().timeFormat(QLocale::ShortFormat).contains(QLatin1Char('a'), Qt::CaseInsensitive));
        info.setProperty(QStringLiteral("language"), nhui_locale().name().section(QLatin1Char('_'), 0, 0));
        const Qt::Alignment side = kind->aligns ? nhui_side() : Qt::Alignment(Qt::AlignLeft);
        info.setProperty(QStringLiteral("align"), side & Qt::AlignRight ? QLatin1String("right")
                                                : side & Qt::AlignHCenter ? QLatin1String("center") : QLatin1String("left"));
        drawnState = loadState(kind);
        drawnAt = QDateTime::currentDateTime();
        const QJSValue result = callLimited(e, e->runner.property(QStringLiteral("draw")),
            { fn, box.width(), box.height(), info, e->js.toScriptValue(data), e->js.toScriptValue(options()), drawnState },
            NHUI_SCRIPT_DRAW_MS);
        if (result.isError()) { setError(describe(result, kind)); return; }
        const QJSValue list = result.property(QStringLiteral("ops"));
        const int n = list.property(QStringLiteral("length")).toInt();
        for (int i = 0; i < n; i++) read(list.property(quint32(i)));
        keepUsed();
        if (live() && kind->tickMinutes != 1) {
            unsaved = true;
            if (warm()) saveSoon();
        }
        if (live()) saveState(kind, result.property(QStringLiteral("state")).toString());
        setError(QString());
    }

    // Drops the covers and pictures this drawing no longer shows. A cover is
    // kept per size, so one book drawn twice isn't scaled again on each paint.
    static QString coverKey(const Op &op) {
        const QSize s = op.r.toRect().size();
        return QStringLiteral("%1x%2\n").arg(s.width()).arg(s.height()) + op.s;
    }
    void keepUsed() {
        QSet<QString> used, files;
        for (const Op &op : ops) {
            if (op.kind == QLatin1String("image")) files.insert(op.s);
            if (op.kind != QLatin1String("cover") || !books.contains(op.s)) continue;
            const QString key = coverKey(op);
            used.insert(key);
            if (!covers.contains(key)) covers[key].set(books.value(op.s));
        }
        for (auto it = covers.begin(); it != covers.end();) it = used.contains(it.key()) ? std::next(it) : covers.erase(it);
        for (auto it = images.begin(); it != images.end();) it = files.contains(it.key()) && !it.value().isNull() ? std::next(it) : images.erase(it);
    }

    QColor colour(const QJSValue &v, const QColor &def) const {
        if (!v.isString()) return def;
        const QString s = v.toString().trimmed().toLower();
        const QColor fg = look.fg();
        QColor bg = look.bg();
        if (!bg.isValid() || bg.alpha() == 0) bg = fg.lightness() > 128 ? QColor(Qt::black) : QColor(Qt::white);
        if (s == QLatin1String("fg"))     return fg;
        if (s == QLatin1String("bg"))     return bg;
        if (s == QLatin1String("mark"))   return look.mark();
        if (s == QLatin1String("muted"))  return QColor((fg.red() + bg.red()) / 2, (fg.green() + bg.green()) / 2, (fg.blue() + bg.blue()) / 2);
        if (s == QLatin1String("none") || s == QLatin1String("transparent")) return QColor(Qt::transparent);
        if (s == QLatin1String("accent")) return nhui_colour_screen() ? nhui_accent() : fg;
        const QColor named = nhui_named_colour(s);
        if (named.isValid()) return named;
        const QColor raw(s);
        return raw.isValid() ? raw : def;
    }

    void read(const QJSValue &v) {
        Op op;
        op.kind = v.property(QStringLiteral("op")).toString();
        const qreal x = v.property(QStringLiteral("x")).toNumber(), y = v.property(QStringLiteral("y")).toNumber();
        const qreal w = v.property(QStringLiteral("w")).toNumber(), h = v.property(QStringLiteral("h")).toNumber();
        op.s = v.property(QStringLiteral("s")).toString();
        const QJSValue o = v.property(QStringLiteral("o"));
        auto numOr = [&](const char *k, qreal d) {
            const QJSValue p = o.property(QLatin1String(k));
            return p.isNumber() ? p.toNumber() : d;
        };
        const QColor fg = look.fg(), mark = look.mark();
        op.colour = colour(o.property(QStringLiteral("color")), op.kind == QLatin1String("arc") || op.kind == QLatin1String("ring")
                                                                || op.kind == QLatin1String("bar") ? mark : fg);
        op.fill   = colour(o.property(QStringLiteral("fill")), QColor());
        op.stroke = colour(o.property(QStringLiteral("stroke")), QColor());
        op.width  = qBound(0.5, numOr("width", 2), 200.0);
        op.radius = qMax(0.0, numOr("radius", 0));
        op.rotate = numOr("rotate", 0);
        op.opacity = qBound(0.0, numOr("opacity", 100) / 100.0, 1.0);

        if (op.kind == QLatin1String("text")) {
            op.r = QRectF(x, y, w, h);
            op.font = fontFrom(o);
            const QString a = o.property(QStringLiteral("align")).toString();
            const QString va = o.property(QStringLiteral("valign")).toString();
            const Qt::Alignment side = a == QLatin1String("center") || a == QLatin1String("centre") ? Qt::AlignHCenter
                      : a == QLatin1String("right") ? Qt::AlignRight : a == QLatin1String("left") || !kind->aligns ? Qt::AlignLeft : nhui_side();
            op.align = int(side)
                     | (va == QLatin1String("top") ? Qt::AlignTop : va == QLatin1String("bottom") ? Qt::AlignBottom : Qt::AlignVCenter);
            const int lines = qBound(1, int(numOr("lines", o.property(QStringLiteral("wrap")).toBool() ? 99 : 1)), 99);
            const int width = qMax(1, qRound(op.r.width())), px = op.font.pixelSize();
            if (o.property(QStringLiteral("fit")).toBool())
                op.font.setPixelSize(lines == 1 ? nhui_fit(op.s, op.font, width, px, qMax(10, px / 4))
                                                : nhui_fit_wrapped(op.s, op.font, op.r.toRect(), px, qMax(10, px / 4)));
            const QFontMetrics fm(op.font);
            const int maxLines = qMax(1, qMin(lines, int(op.r.height()) / qMax(1, fm.height())));
            op.text = lines == 1 ? QStringList{ fm.elidedText(op.s, Qt::ElideRight, width) } : wrapLines(fm, op.s, width, maxLines);
        } else if (op.kind == QLatin1String("line")) {
            op.pts << QPointF(x, y) << QPointF(w, h);
        } else if (op.kind == QLatin1String("circle") || op.kind == QLatin1String("arc") || op.kind == QLatin1String("ring")) {
            op.r = QRectF(x - w, y - w, 2 * w, 2 * w);
            op.start = numOr("start", 0);
            op.sweep = numOr("sweep", 360);
            if (op.kind == QLatin1String("ring")) op.width = qBound(1.0, numOr("width", qMax(4.0, w / 7)), w);
        } else if (op.kind == QLatin1String("path")) {
            const QJSValue pts = o.property(QStringLiteral("points"));
            const int n = pts.property(QStringLiteral("length")).toInt();
            for (int i = 0; i + 1 < n && i < 4000; i += 2)
                op.pts << QPointF(pts.property(quint32(i)).toNumber(), pts.property(quint32(i + 1)).toNumber());
            op.closed = o.property(QStringLiteral("closed")).toBool();
        } else if (op.kind == QLatin1String("pixels")) {
            op.r = QRectF(x, y, w, h);
            const QString keys = o.property(QStringLiteral("keys")).toString();
            const QJSValue cols = o.property(QStringLiteral("colours"));
            QHash<QChar, QRgb> palette;
            for (int i = 0; i < keys.size(); i++)
                palette.insert(keys[i], qPremultiply(colour(cols.property(quint32(i)), Qt::transparent).rgba()));
            const QStringList rows = op.s.split(QLatin1Char('\n'));
            int wide = 1;
            for (const QString &row : rows) wide = qMax(wide, int(row.size()));
            op.s.clear();
            op.img = QImage(wide, rows.size(), QImage::Format_ARGB32_Premultiplied);
            op.img.fill(Qt::transparent);
            for (int py = 0; py < rows.size(); py++) {
                QRgb *line = reinterpret_cast<QRgb *>(op.img.scanLine(py));
                for (int px = 0; px < rows[py].size(); px++) line[px] = palette.value(rows[py][px], 0);
            }
        } else if (op.kind == QLatin1String("tap")) {
            if (!op.s.isEmpty()) taps.append({ QRectF(x, y, w, h).translated(origin).toAlignedRect(), op.s });
            return;
        } else {
            op.r = QRectF(x, y, w, h);
            op.mode = o.property(QStringLiteral("mode")).toString();
        }
        ops.append(op);
    }

    void shape(QPainter &p, const Op &op, const std::function<void()> &draw) {
        // Fill and outline as given; a solid fg shape when neither is.
        const bool any = op.fill.isValid() || op.stroke.isValid();
        p.setBrush(op.fill.isValid() ? QBrush(op.fill) : any ? QBrush(Qt::NoBrush) : QBrush(op.colour));
        p.setPen(op.stroke.isValid() ? QPen(op.stroke, op.width) : QPen(Qt::NoPen));
        draw();
    }

    void paintOp(QPainter &p, const Op &op) {
        p.save();
        p.setOpacity(op.opacity);
        if (op.rotate != 0) {
            p.translate(op.r.center());
            p.rotate(op.rotate);
            p.translate(-op.r.center());
        }
        if (op.kind == QLatin1String("text")) {
            p.setFont(op.font);
            p.setPen(op.colour);
            const QFontMetrics fm(op.font);
            const qreal total = op.text.size() * fm.height();
            qreal top = op.align & Qt::AlignTop ? op.r.top() : op.align & Qt::AlignBottom ? op.r.bottom() - total
                      : op.r.top() + (op.r.height() - total) / 2;
            for (const QString &l : op.text) {
                p.drawText(QRectF(op.r.left(), top, op.r.width(), fm.height()),
                           (op.align & Qt::AlignHorizontal_Mask) | Qt::AlignVCenter, l);
                top += fm.height();
            }
        } else if (op.kind == QLatin1String("line")) {
            p.setPen(QPen(op.colour, op.width, Qt::SolidLine, Qt::RoundCap));
            p.drawLine(op.pts[0], op.pts[1]);
        } else if (op.kind == QLatin1String("rect")) {
            shape(p, op, [&] { p.drawRoundedRect(op.r, op.radius, op.radius); });
        } else if (op.kind == QLatin1String("circle")) {
            shape(p, op, [&] { p.drawEllipse(op.r); });
        } else if (op.kind == QLatin1String("arc")) {
            p.setPen(QPen(op.colour, op.width, Qt::SolidLine, Qt::RoundCap));
            p.drawArc(op.r, qRound((90 - op.start) * 16), qRound(-op.sweep * 16));
        } else if (op.kind == QLatin1String("ring")) {
            const QRectF r = op.r.adjusted(op.width / 2, op.width / 2, -op.width / 2, -op.width / 2);
            p.setPen(QPen(look.fg(), qMax(1.5, op.width / 3)));
            p.setBrush(Qt::NoBrush);
            p.drawEllipse(r);
            const qreal pct = qBound(0.0, op.s.toDouble(), 100.0);
            if (pct > 0) {
                p.setPen(QPen(op.colour, op.width, Qt::SolidLine, Qt::RoundCap));
                p.drawArc(r, 90 * 16, qRound(-pct * 3.6 * 16));
            }
        } else if (op.kind == QLatin1String("path")) {
            if (op.pts.size() >= 2) {
                QPainterPath path;
                path.addPolygon(op.pts);
                if (op.closed) path.closeSubpath();
                if (!op.fill.isValid() && !op.stroke.isValid()) {
                    p.setPen(QPen(op.colour, op.width, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
                    p.setBrush(Qt::NoBrush);
                } else {
                    p.setPen(op.stroke.isValid() ? QPen(op.stroke, op.width, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin) : QPen(Qt::NoPen));
                    p.setBrush(op.fill.isValid() ? QBrush(op.fill) : QBrush(Qt::NoBrush));
                }
                p.drawPath(path);
            }
        } else if (op.kind == QLatin1String("bar")) {
            QColor bg = look.bg();
            if (!bg.isValid() || bg.alpha() == 0) bg = look.fg().lightness() > 128 ? QColor(Qt::black) : QColor(Qt::white);
            nhui_draw_bar(p, op.r, qRound(op.s.toDouble()), look.fg(), bg, op.colour);
        } else if (op.kind == QLatin1String("image")) {
            paintImage(p, op);
        } else if (op.kind == QLatin1String("pixels")) {
            p.setRenderHint(QPainter::Antialiasing, op.rotate != 0);
            p.setRenderHint(QPainter::SmoothPixmapTransform, false);
            p.drawImage(op.r, op.img);
        } else if (op.kind == QLatin1String("cover")) {
            const auto it = covers.find(coverKey(op));
            if (it != covers.end()) it->paint(p, op.r.toRect());
        }
        p.restore();
    }

    void paintImage(QPainter &p, const Op &op) {
        const bool tried = images.contains(op.s);
        QImage &img = images[op.s];
        if (tried && img.isNull()) return;
        if (img.isNull()) {
            const QString path = QDir(kind->dir).absoluteFilePath(op.s);
            if (QFileInfo(path).canonicalFilePath().startsWith(QFileInfo(kind->dir).canonicalFilePath() + QLatin1Char('/'))) {
                QImageReader r(path);
                if (!NHUIInput::image(r)) return;
                r.setAutoTransform(true);
                const QSize s = r.size();
                if (s.isValid() && s.width() * s.height() > 1600 * 1600) r.setScaledSize(s.scaled(1600, 1600, Qt::KeepAspectRatio));
                img = r.read();
            }
            if (img.isNull()) return;
        }
        const QRectF r = op.r;
        QSizeF s = img.size();
        if (op.mode == QLatin1String("stretch"))      s = r.size();
        else if (op.mode == QLatin1String("fill"))    s.scale(r.size(), Qt::KeepAspectRatioByExpanding);
        else if (op.mode != QLatin1String("center"))  s.scale(r.size(), Qt::KeepAspectRatio);
        const QRectF target(r.center().x() - s.width() / 2, r.center().y() - s.height() / 2, s.width(), s.height());
        p.setClipRect(r, Qt::IntersectClip);
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        p.drawImage(target, img);
    }

    void paintError(QPainter &p, const QRect &in) {
        p.setPen(look.fg());
        p.setFont(nhui_font(false, NHUI_SMALL));
        const QString name = kind ? nhui_tr(kind->label.constData()) : type.mid(5);
        nhui_draw_lines(p, in, nhui_tr("%1 couldn't draw: %2").arg(name, error), 12);
    }

    QJsonObject entry, data;
    QString type, error, lastLook;
    const NHUIUserWidget *kind = nullptr;
    QHash<QString, NHUIBook> books;
    QHash<QString, NHUICoverArt> covers; // by coverKey()
    QHash<QString, QImage> images;
    QList<Op> ops;
    QList<QPair<QRect, QString>> taps;
    QSize box;
    QPoint origin;
    bool dirty = true, waiting = false; // waiting: for the engine to start
    bool unsaved = false;      // drawn since its picture was saved
    QImage picture;            // the saved one, until the engine is up
    QString shownName;         // its file, and the digest of what it shows
    QByteArray savedDigest;
    QString drawnState; // what it remembered when last drawn, and when that was
    QDateTime drawnAt;
    int pressed = -1;
    NHUITapTracker tapper;
    NHUIHold hold;
};

} // namespace

NHUI_MAKER(script) { return new NHUIScript(parent, o); }
