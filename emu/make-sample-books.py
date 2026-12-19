#!/usr/bin/env python3
"""Write a few small sample EPUBs (standard library only) for the emulator.

Each book has a generated cover (a coloured pattern), proper metadata and a
couple of chapters of filler text, which is enough for Nickel to import it,
show it on Home and track reading progress.
Usage: python3 make-sample-books.py OUTDIR
"""
import math
import os
import struct
import sys
import zipfile
import zlib

BOOKS = [  # title, author, cover colour (r, g, b), pattern
    ("The Lantern Keeper", "Mara Ellison", (38, 70, 83), "rings"),
    ("Salt and Iron", "Tomas Reyes", (150, 40, 40), "stripes"),
    ("A Field Guide to Clouds", "June Okafor", (70, 120, 170), "dots"),
    ("The Quiet Orchard", "Ines Varga", (60, 110, 60), "rings"),
    ("Northbound", "Peter Hale", (200, 150, 40), "stripes"),
    ("Paper Moons", "Lena Strand", (90, 60, 120), "dots"),
]


def png(w, h, pixel):
    rows = bytearray()
    for y in range(h):
        rows.append(0)
        for x in range(w):
            rows.extend(pixel(x, y))

    def chunk(kind, data):
        c = kind + data
        return struct.pack(">I", len(data)) + c + struct.pack(">I", zlib.crc32(c) & 0xFFFFFFFF)

    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0))
            + chunk(b"IDAT", zlib.compress(bytes(rows), 6)) + chunk(b"IEND", b""))


def cover(colour, pattern, w=600, h=900):
    r, g, b = colour
    light = tuple(min(255, c + 70) for c in colour)

    def pixel(x, y):
        if pattern == "rings":
            on = math.sin(math.hypot(x - w / 2, y - h * 0.4) / 14) > 0.7
        elif pattern == "stripes":
            on = ((x + y) // 40) % 2 == 0
        else:
            on = math.hypot((x % 60) - 30, (y % 60) - 30) < 10
        band = h * 0.62 < y < h * 0.80  # a title band
        if band:
            return (245, 240, 230)
        return light if on else (r, g, b)

    return png(w, h, pixel)


def xhtml(title, body):
    return f"""<?xml version="1.0" encoding="utf-8"?>
<!DOCTYPE html>
<html xmlns="http://www.w3.org/1999/xhtml"><head><title>{title}</title></head>
<body>{body}</body></html>
"""


def epub(path, title, author, colour, pattern, ident):
    para = ("<p>The morning came slowly over the hills, and with it the long work of the day. "
            "There were letters to answer, a fence to mend, and a story that would not finish "
            "itself no matter how often it was set aside.</p>")
    chapters = [(f"Chapter {i}", f"<h1>Chapter {i}</h1>" + para * 40) for i in range(1, 6)]
    with zipfile.ZipFile(path, "w") as z:
        z.writestr("mimetype", "application/epub+zip", compress_type=zipfile.ZIP_STORED)
        z.writestr("META-INF/container.xml", """<?xml version="1.0"?>
<container version="1.0" xmlns="urn:oasis:names:tc:opendocument:xmlns:container">
<rootfiles><rootfile full-path="OEBPS/content.opf" media-type="application/oebps-package+xml"/></rootfiles>
</container>""")
        z.writestr("OEBPS/cover.png", cover(colour, pattern))
        items = "\n".join(f'<item id="c{i}" href="c{i}.xhtml" media-type="application/xhtml+xml"/>'
                          for i in range(len(chapters)))
        spine = "\n".join(f'<itemref idref="c{i}"/>' for i in range(len(chapters)))
        z.writestr("OEBPS/content.opf", f"""<?xml version="1.0" encoding="utf-8"?>
<package xmlns="http://www.idpf.org/2007/opf" version="3.0" unique-identifier="id">
<metadata xmlns:dc="http://purl.org/dc/elements/1.1/">
<dc:identifier id="id">urn:uuid:nhui-sample-{ident}</dc:identifier>
<dc:title>{title}</dc:title><dc:creator>{author}</dc:creator><dc:language>en</dc:language>
<dc:description>A sample book generated for testing NickelHomeUI layouts.</dc:description>
<meta property="dcterms:modified">2026-01-01T00:00:00Z</meta>
<meta name="cover" content="cover"/>
</metadata>
<manifest>
<item id="cover" href="cover.png" media-type="image/png" properties="cover-image"/>
<item id="nav" href="nav.xhtml" media-type="application/xhtml+xml" properties="nav"/>
{items}
</manifest>
<spine>{spine}</spine>
</package>""")
        nav = "".join(f'<li><a href="c{i}.xhtml">{t}</a></li>' for i, (t, _) in enumerate(chapters))
        z.writestr("OEBPS/nav.xhtml", xhtml(title, f'<nav xmlns:epub="http://www.idpf.org/2007/ops" epub:type="toc"><ol>{nav}</ol></nav>'))
        for i, (t, body) in enumerate(chapters):
            z.writestr(f"OEBPS/c{i}.xhtml", xhtml(t, body))


def main():
    out = sys.argv[1]
    os.makedirs(out, exist_ok=True)
    for i, (title, author, colour, pattern) in enumerate(BOOKS):
        name = title.lower().replace(" ", "-") + ".epub"
        epub(os.path.join(out, name), title, author, colour, pattern, i)
        print(name)


if __name__ == "__main__":
    main()
