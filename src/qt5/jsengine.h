// The part of Qt's QJSEngine and QJSValue that script.cc uses, on top of
// QuickJS. Kobo software 4 has no QtQml, and its older QtScript doesn't know
// today's JavaScript, so widgets written on software 6 wouldn't run on it.
//
// There is one engine, never freed, and only the main thread uses it.

#ifndef NHUI_QT5_JSENGINE_H
#define NHUI_QT5_JSENGINE_H

#include <QJsonObject>
#include <QList>
#include <QString>
#include <functional>
#include <quickjs.h>

class QJSValue;
typedef QList<QJSValue> QJSValueList;

class QJSValue {
public:
    enum ErrorType { GenericError, ReferenceError };

    QJSValue();
    QJSValue(int n);
    QJSValue(double n);
    QJSValue(bool b);
    QJSValue(const QString &s);
    QJSValue(QLatin1String s);
    QJSValue(const QJSValue &o);
    QJSValue &operator=(const QJSValue &o);
    ~QJSValue();
    static QJSValue take(JSValue v); // owns v

    bool isError() const;
    bool isNumber() const;
    bool isString() const;
    bool isCallable() const;

    QString toString() const;
    double toNumber() const;
    int toInt() const;
    bool toBool() const;

    QJSValue property(const QString &name) const;
    QJSValue property(quint32 index) const;
    bool hasProperty(const QString &name) const;
    void setProperty(const QString &name, const QJSValue &value);

    QJSValue call(const QJSValueList &args = QJSValueList()) const; // what it threw, if it did

private:
    friend class QJSEngine;
    JSValue v;
};

class QJSEngine {
public:
    typedef std::function<QJSValue(const QJSValueList &)> Native;
    enum Extension { ConsoleExtension };

    QJSEngine();
    void installExtensions(Extension); // console.log and friends, to the system log
    QJSValue evaluate(const QString &code, const QString &file = QString(), int line = 1);
    QJSValue newObject();
    QJSValue newFunction(const Native &f);
    QJSValue newErrorObject(QJSValue::ErrorType type, const QString &message);
    QJSValue toScriptValue(const QJsonObject &o);

    // Stops whatever runs for longer than ms from now on; 0 for no limit.
    void setTimeLimit(int ms);
    void setInterrupted(bool on) { interrupted = on; }
    bool isInterrupted() const { return interrupted; }

private:
    static int onInterrupt(JSContext *, void *self);
    qint64 deadline;
    bool interrupted;
};

#endif
