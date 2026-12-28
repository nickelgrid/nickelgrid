#include "jsengine.h"
#include <QElapsedTimer>
#include <QJsonDocument>
#include <QRegularExpression>
#include <NickelHook.h>
#include <cmath>
#include <ctime>

static JSContext *ctx = nullptr;

static qint64 nowMs() {
    timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return qint64(t.tv_sec) * 1000 + t.tv_nsec / 1000000;
}

static JSValue newString(const QString &s) {
    const QByteArray u = s.toUtf8();
    return ctx ? JS_NewStringLen(ctx, u.constData(), size_t(u.size())) : JS_UNDEFINED;
}

// What was thrown, as an Error whatever it was.
static QJSValue thrown() {
    QJSValue e = QJSValue::take(JS_GetException(ctx));
    if (e.isError()) return e;
    JSValue err = JS_NewError(ctx);
    JS_SetPropertyStr(ctx, err, "message", newString(e.toString()));
    return QJSValue::take(err);
}

static QJSValue result(JSValue v) { return JS_IsException(v) ? thrown() : QJSValue::take(v); }

// --- values

QJSValue::QJSValue() : v(JS_UNDEFINED) {}
QJSValue::QJSValue(int n) : v(JS_NewInt32(ctx, n)) {}
QJSValue::QJSValue(double n) : v(JS_NewFloat64(ctx, n)) {}
QJSValue::QJSValue(bool b) : v(JS_NewBool(ctx, b)) {}
QJSValue::QJSValue(const QString &s) : v(newString(s)) {}
QJSValue::QJSValue(QLatin1String s) : v(newString(QString(s))) {}
QJSValue::QJSValue(const QJSValue &o) : v(ctx ? JS_DupValue(ctx, o.v) : o.v) {}
QJSValue::~QJSValue() { if (ctx) JS_FreeValue(ctx, v); }

QJSValue &QJSValue::operator=(const QJSValue &o) {
    const JSValue had = v;
    v = ctx ? JS_DupValue(ctx, o.v) : o.v;
    if (ctx) JS_FreeValue(ctx, had);
    return *this;
}

QJSValue QJSValue::take(JSValue v) {
    QJSValue r;
    r.v = v;
    return r;
}

bool QJSValue::isError() const { return JS_IsError(v); }
bool QJSValue::isNumber() const { return JS_IsNumber(v); }
bool QJSValue::isString() const { return JS_IsString(v); }
bool QJSValue::isCallable() const { return ctx && JS_IsFunction(ctx, v); }

QString QJSValue::toString() const {
    if (!ctx) return QString();
    size_t n = 0;
    const char *s = JS_ToCStringLen(ctx, &n, v);
    if (!s) { JS_FreeValue(ctx, JS_GetException(ctx)); return QString(); }
    const QString out = QString::fromUtf8(s, int(n));
    JS_FreeCString(ctx, s);
    return out;
}

double QJSValue::toNumber() const {
    double d = NAN;
    if (ctx && JS_ToFloat64(ctx, &d, v) < 0) { JS_FreeValue(ctx, JS_GetException(ctx)); d = NAN; }
    return d;
}

int QJSValue::toInt() const {
    const double d = toNumber();
    return d > -2147483649.0 && d < 2147483648.0 ? int(d) : 0; // 0 for NaN too
}

bool QJSValue::toBool() const { return ctx && JS_ToBool(ctx, v) > 0; }

QJSValue QJSValue::property(const QString &name) const {
    if (!JS_IsObject(v)) return QJSValue();
    if (name == QLatin1String("lineNumber") && isError()) {
        // Only the stack says where: the first place in a widget's own file.
        static const QRegularExpression place(QStringLiteral("(?:\\(|at )([^\\s(<][^\\s(]*):(\\d+):\\d+"));
        const QRegularExpressionMatch m = place.match(property(QStringLiteral("stack")).toString());
        return m.hasMatch() ? QJSValue(m.captured(2).toInt()) : QJSValue();
    }
    return result(JS_GetPropertyStr(ctx, v, name.toUtf8().constData()));
}

QJSValue QJSValue::property(quint32 index) const {
    return JS_IsObject(v) ? result(JS_GetPropertyUint32(ctx, v, index)) : QJSValue();
}

bool QJSValue::hasProperty(const QString &name) const {
    if (!JS_IsObject(v)) return false;
    const JSAtom a = JS_NewAtom(ctx, name.toUtf8().constData());
    const bool has = JS_HasProperty(ctx, v, a) > 0;
    JS_FreeAtom(ctx, a);
    return has;
}

void QJSValue::setProperty(const QString &name, const QJSValue &value) {
    if (JS_IsObject(v)) JS_SetPropertyStr(ctx, v, name.toUtf8().constData(), JS_DupValue(ctx, value.v));
}

QJSValue QJSValue::call(const QJSValueList &args) const {
    if (!isCallable()) return QJSValue();
    QVector<JSValue> a;
    for (const QJSValue &x : args) a.append(x.v);
    return result(JS_Call(ctx, v, JS_UNDEFINED, a.size(), a.data()));
}

// --- the engine

QJSEngine::QJSEngine() : deadline(0), interrupted(false) {
    JSRuntime *rt = JS_NewRuntime();
    JS_SetMemoryLimit(rt, 48 * 1024 * 1024); // a runaway script gets an error, not Nickel
    JS_SetMaxStackSize(rt, 512 * 1024);
    JS_SetInterruptHandler(rt, onInterrupt, this);
    ctx = JS_NewContext(rt);
}

int QJSEngine::onInterrupt(JSContext *, void *self) {
    QJSEngine *e = static_cast<QJSEngine *>(self);
    if (e->deadline && nowMs() >= e->deadline) e->interrupted = true;
    return e->interrupted;
}

void QJSEngine::setTimeLimit(int ms) { deadline = ms ? nowMs() + ms : 0; }

QJSValue QJSEngine::evaluate(const QString &code, const QString &file, int line) {
    const QByteArray c = code.toUtf8(), f = file.isEmpty() ? QByteArray("<mod>") : file.toUtf8();
    JSEvalOptions o;
    memset(&o, 0, sizeof o);
    o.version = JS_EVAL_OPTIONS_VERSION;
    o.eval_flags = JS_EVAL_TYPE_GLOBAL;
    o.filename = f.constData();
    o.line_num = line;
    return result(JS_Eval2(ctx, c.constData(), size_t(c.size()), &o));
}

QJSValue QJSEngine::newObject() { return QJSValue::take(JS_NewObject(ctx)); }

static QList<QJSEngine::Native> &natives() { static QList<QJSEngine::Native> l; return l; }

static JSValue callNative(JSContext *, JSValueConst, int argc, JSValueConst *argv, int which) {
    QJSValueList args;
    for (int i = 0; i < argc; i++) args.append(QJSValue::take(JS_DupValue(ctx, argv[i])));
    const QJSValue r = natives().at(which)(args); // all of the mod's return numbers or text
    if (r.isString()) return newString(r.toString());
    const double n = r.toNumber();
    return std::isnan(n) ? JS_UNDEFINED : JS_NewFloat64(ctx, n);
}

QJSValue QJSEngine::newFunction(const Native &f) {
    natives().append(f);
    return QJSValue::take(JS_NewCFunctionMagic(ctx, callNative, "native", 0, JS_CFUNC_generic_magic, natives().size() - 1));
}

QJSValue QJSEngine::newErrorObject(QJSValue::ErrorType type, const QString &message) {
    const JSValue e = JS_NewError(ctx);
    JS_SetPropertyStr(ctx, e, "message", newString(message));
    if (type == QJSValue::ReferenceError) JS_SetPropertyStr(ctx, e, "name", JS_NewString(ctx, "ReferenceError"));
    return QJSValue::take(e);
}

QJSValue QJSEngine::toScriptValue(const QJsonObject &o) {
    const QByteArray json = QJsonDocument(o).toJson(QJsonDocument::Compact);
    return result(JS_ParseJSON(ctx, json.constData(), size_t(json.size()), "<data>"));
}

void QJSEngine::installExtensions(Extension) {
    const QJSValue log = newFunction([](const QJSValueList &args) {
        QStringList l;
        for (const QJSValue &a : args) l << a.toString();
        nh_log("widgets: %s", l.join(QLatin1String(" ")).toUtf8().constData());
        return QJSValue();
    });
    QJSValue console = newObject();
    for (const char *name : { "log", "info", "warn", "error", "debug" })
        console.setProperty(QLatin1String(name), log);
    QJSValue::take(JS_GetGlobalObject(ctx)).setProperty(QStringLiteral("console"), console);
}
