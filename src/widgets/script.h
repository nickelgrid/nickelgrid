#ifndef NHUI_WIDGETS_SCRIPT_H
#define NHUI_WIDGETS_SCRIPT_H

// The few calls a widget script makes back into the mod while it runs
// (measuring text). Everything else it draws is recorded and painted after
// the script returns; see script.cc.

#include "../qt5/jsengine.h"
#include <QObject>
#include <QString>

class NHUIScriptNative : public QObject {
public:
    using QObject::QObject;
    Q_INVOKABLE double measure(const QString &text, const QJSValue &opts) const;
    Q_INVOKABLE double lineHeight(const QJSValue &opts) const;
    QString date(int year, int month, int day, const QString &format) const;
};

#endif
