// Lets the mod build for Kobo software 4, whose Qt is 5.2.1 and whose compiler
// (NickelTC) is GCC 4.9. Included before every source file of that build, and
// only of that one: the rest of src/ is written for Qt 6.
//
// Qt's headers come first, so the names redefined below can't touch them.

#ifndef NHUI_QT5_COMPAT_H
#define NHUI_QT5_COMPAT_H
#define NHUI_QT5 1

#include <QtCore>
#include <QtGui>
#include <QtSql>
#include <QtWidgets>
#include <functional>
#include <initializer_list>

// --- renamed since

#define horizontalAdvance width                    // QFontMetrics
#define capHeight()       tightBoundingRect(QStringLiteral("H")).height()
#define isValidColorName  isValidColor             // QColor
#define position()        localPos()               // QMouseEvent
#define globalPosition()  screenPos()              // QMouseEvent and touch points
#define points()          touchPoints()            // QTouchEvent
#define sizeInBytes()     byteCount()              // QImage
#define QByteArrayView(data, size) (data), int(size) // for QCryptographicHash::addData

typedef int qsizetype;

namespace Qt {
const QString::SplitBehavior SkipEmptyParts = QString::SkipEmptyParts;
const DateFormat ISODateWithMs = ISODate; // reads the milliseconds too
}

inline QRgb qPremultiply(QRgb c) {
    const uint a = qAlpha(c);
    const auto by = [a](uint v) { v = v * a + 128; return (v + (v >> 8)) >> 8; };
    return qRgba(by(qRed(c)), by(qGreen(c)), by(qBlue(c)), a);
}
inline QRgb qUnpremultiply(QRgb c) {
    const int a = qAlpha(c);
    if (a == 0) return 0;
    const auto by = [a](int v) { return qMin(255, (v * 255 + a / 2) / a); };
    return qRgba(by(qRed(c)), by(qGreen(c)), by(qBlue(c)), a);
}

// --- added since

// { { key, value }, ... }
class NHUIJsonObject5 : public QJsonObject {
public:
    NHUIJsonObject5() {}
    NHUIJsonObject5(const QJsonObject &o) : QJsonObject(o) {}
    NHUIJsonObject5(std::initializer_list<QPair<QString, QJsonValue>> list) {
        for (const auto &p : list) insert(p.first, p.second);
    }
};
#define QJsonObject NHUIJsonObject5

// singleShot() with a function.
class NHUITimer5 : public QTimer {
public:
    explicit NHUITimer5(QObject *parent = nullptr) : QTimer(parent) {}
    template <typename F> static void singleShot(int ms, QObject *context, F f) {
        QTimer *t = new QTimer(context);
        t->setSingleShot(true);
        QObject::connect(t, &QTimer::timeout, context, [t, f] {
            F run(f); // f goes with the timer, and it may delete the context
            t->deleteLater();
            run();
        });
        t->start(ms);
    }
    template <typename F> static void singleShot(int ms, F f) { singleShot(ms, QCoreApplication::instance(), f); }
};
#define QTimer NHUITimer5

class QRandomGenerator {
public:
    static QRandomGenerator *global();
    int bounded(int below); // 0 to below - 1
};

// Turns photos the way the camera was held (EXIF).
class NHUIImageReader5 : public QImageReader {
public:
    NHUIImageReader5() : automatic(false) {}
    explicit NHUIImageReader5(const QString &file) : QImageReader(file), automatic(false) {}
    void setAutoTransform(bool on) { automatic = on; }
    int transformation() const; // mirror 1 + flip 2 + rotate by 90 degrees 4, as in Qt 6
    QImage read();
private:
    bool automatic;
};
#define QImageReader NHUIImageReader5

#endif
