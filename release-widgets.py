#!/usr/bin/env python3
"""Puts the example widgets on the website, as packs the installer can add.

    python release-widgets.py [website folder]

Copies each widget in examples/widgets/packs.json to files/widgets/<name>/ in
the website's checkout (../nickelgrid.github.io by default), makes a zip of
each pack for browsers that can't write to the Kobo, and writes
files/widgets/packs.json with every file's size and checksum. "needs" in
packs.json is the first version of NickelGrid that can run them.
"""
import hashlib
import json
import pathlib
import shutil
import sys
import zipfile

here = pathlib.Path(__file__).resolve().parent
source = here / "examples" / "widgets"
site = pathlib.Path(sys.argv[1]) if len(sys.argv) > 1 else here.parent / "nickelgrid.github.io"
if not (site / "install.html").is_file():
    sys.exit(f"no website checkout at {site}")
out = site / "files" / "widgets"

index = json.loads((source / "packs.json").read_text("utf-8"))
shutil.rmtree(out, ignore_errors=True)
out.mkdir(parents=True)

for pack in index["packs"]:
    widgets = []
    with zipfile.ZipFile(out / f"{pack['id']}.zip", "w", zipfile.ZIP_DEFLATED) as z:
        for name in pack["widgets"]:
            files = []
            (out / name).mkdir()
            for f in ("widget.json", "widget.js"):
                # Always LF, so the checksums don't depend on the checkout.
                data = (source / name / f).read_bytes().replace(b"\r\n", b"\n")
                (out / name / f).write_bytes(data)
                z.writestr(zipfile.ZipInfo(f"{name}/{f}", (2026, 1, 1, 0, 0, 0)), data, zipfile.ZIP_DEFLATED)
                files.append({"name": f, "size": len(data), "sha256": hashlib.sha256(data).hexdigest()})
            title = json.loads((source / name / "widget.json").read_text("utf-8"))["name"]
            widgets.append({"id": name, "name": title, "files": files})
    pack["widgets"] = widgets
    print(f"{pack['name']}: {', '.join(w['name'] for w in widgets)}")

(out / "packs.json").write_bytes((json.dumps(index, indent=2) + "\n").encode())
