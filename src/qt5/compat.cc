#include "compat.h"
#undef QImageReader // Qt's own, to call from ours

QRandomGenerator *QRandomGenerator::global() { static QRandomGenerator g; return &g; }

int QRandomGenerator::bounded(int below) {
    if (below < 2) return 0;
    quint32 n = quint32(QDateTime::currentMSecsSinceEpoch());
    QFile f(QStringLiteral("/dev/urandom"));
    if (f.open(QIODevice::ReadOnly | QIODevice::Unbuffered)) f.read(reinterpret_cast<char *>(&n), sizeof n);
    return int(n % quint32(below));
}

// The orientation in a JPEG's EXIF block, 1 to 8; 1 when it has none.
static int exifOrientation(const QString &file) {
    QFile f(file);
    if (!f.open(QIODevice::ReadOnly)) return 1;
    const QByteArray d = f.read(128 * 1024);
    const uchar *b = reinterpret_cast<const uchar *>(d.constData());
    const qint64 size = d.size();
    if (size < 4 || b[0] != 0xff || b[1] != 0xd8) return 1;
    for (qint64 at = 2; at + 4 <= size && b[at] == 0xff;) {
        const int marker = b[at + 1], len = b[at + 2] << 8 | b[at + 3];
        if (marker == 0xda || len < 2) return 1; // the picture itself starts
        const qint64 tiff = at + 10, end = qMin(size, at + 2 + len);
        if (marker == 0xe1 && tiff + 8 <= end && !memcmp(b + at + 4, "Exif\0\0", 6)) {
            const bool little = b[tiff] == 'I';
            const auto u16 = [&](qint64 o) { return little ? b[o] | b[o + 1] << 8 : b[o] << 8 | b[o + 1]; };
            const auto u32 = [&](qint64 o) { return little ? quint32(u16(o)) | quint32(u16(o + 2)) << 16
                                                           : quint32(u16(o)) << 16 | quint32(u16(o + 2)); };
            const qint64 ifd = tiff + u32(tiff + 4);
            if (ifd + 2 > end) return 1;
            const int n = u16(ifd);
            for (int i = 0; i < n; i++) {
                const qint64 e = ifd + 2 + 12 * i;
                if (e + 12 > end) return 1;
                if (u16(e) == 0x0112) return qBound(1, int(u16(e + 8)), 8);
            }
            return 1;
        }
        at += 2 + len;
    }
    return 1;
}

int NHUIImageReader5::transformation() const {
    static const int as[] = { 0, 0, 1, 3, 2, 6, 4, 5, 7 }; // EXIF's numbers, as mirror 1 + flip 2 + rotate 4
    return as[exifOrientation(fileName())];
}

QImage NHUIImageReader5::read() {
    QImage img = QImageReader::read();
    const int t = automatic ? transformation() : 0;
    if (t == 0 || img.isNull()) return img;
    if (t == 7) return img.transformed(QTransform().rotate(270));
    if (t & 3) img = img.mirrored(t & 1, t & 2);
    return t & 4 ? img.transformed(QTransform().rotate(90)) : img;
}

// NickelHook calls this after removing the mod, when it exists. This toolchain
// gives a missing one the address 1, not 0, so without this one uninstalling
// crashes Nickel.
extern "C" __attribute__((visibility("hidden"))) void nh_resources_uninstalled(void) {}
