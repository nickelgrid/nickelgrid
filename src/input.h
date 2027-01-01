#pragma once

#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <NickelHook.h>

namespace NHUIInput {
constexpr int config = 64 * 1024;
constexpr int layout = 1024 * 1024;
constexpr int paper = 1024 * 1024;
constexpr int history = 4 * 1024 * 1024;
constexpr int pages = 32;

// Return a null array for a failed read and a non-null array for an empty
// file. Never parse a truncated prefix or treat an unreadable config as new.
inline QByteArray read(QFile &file, int limit) {
    if (!QFileInfo(file).isFile() || !file.open(QIODevice::ReadOnly)) return {};
    const qint64 size = file.size();
    if (size < 0 || size > limit) return {};
    QByteArray bytes = file.read(limit + 1);
    if (file.error() != QFile::NoError || bytes.size() != size) return {};
    return bytes.isEmpty() ? QByteArray("") : bytes;
}

// Whether a picture is safe to decode. Most decoders need memory for the whole
// source even when asked for a smaller one. JPEG shrinks as it decodes, so
// photos straight from a phone (up to 50 megapixels) are fine.
inline bool image(QImageReader &reader) {
    const QFileInfo file(reader.fileName());
    if (!file.isFile() || file.size() <= 0) return false;
    const QSize s = reader.size();
    const bool jpeg = reader.format() == "jpeg";
    const int mb = jpeg ? 32 : 16, side = jpeg ? 16384 : 8192, megapixels = jpeg ? 64 : 16;
    if (!s.isEmpty() && file.size() <= mb * 1024 * 1024 && s.width() <= side && s.height() <= side &&
        qint64(s.width()) * s.height() <= qint64(megapixels) * 1024 * 1024) return true;
    nh_log("image: %s is too big or unreadable (%dx%d, %lld bytes), skipped", qPrintable(file.fileName()),
           s.width(), s.height(), (long long)file.size());
    return false;
}
}
