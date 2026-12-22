#ifndef NHUI_WIDGETS_SCRIPT_H
#define NHUI_WIDGETS_SCRIPT_H

// The few calls a widget script makes back into the mod while it runs
// (measuring text). Everything else it draws is recorded and painted after
// the script returns; see script.cc.

#include <QJSValue>
#include <QObject>
#include <QString>

class NHUIScriptNative : public QObject {
#ifndef NHUI_QT5
    Q_OBJECT
#endif
public:
    using QObject::QObject;
    Q_INVOKABLE double measure(const QString &text, const QJSValue &opts) const;
    Q_INVOKABLE double lineHeight(const QJSValue &opts) const;
};

#endif
