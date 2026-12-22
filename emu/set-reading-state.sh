#!/bin/bash
# Give the emulator's sample books some reading history, so Home has a
# current read and stats to show. Run with Nickel stopped, after the books
# have been imported (debug/rescan_books=true for one boot).
#
# Also stops Nickel importing the mod's own files from .adds (it turned
# wallpaper.png and home-tree.txt into "books"): sets ExcludeSyncFolders and
# removes what was already imported from there.
set -euo pipefail
ON=${KOBO:-/opt/kobo}/onboard
CONF="$ON/.kobo/Kobo/Kobo eReader.conf"
EXCLUDE='ExcludeSyncFolders=(\\.(?!kobo|adobe|calibre).+|([^.][^/]*/)+\\..+)'

# Not with sed, which eats the backslashes: without them the pattern matches
# every folder, and Nickel 4 deletes the books in folders it skips.
python3 - "$CONF" "$EXCLUDE" <<'PY'
import sys
path, line = sys.argv[1:]
old = open(path).read().splitlines()
new = [l for l in old if not l.startswith("ExcludeSyncFolders=")]
if "[FeatureSettings]" not in new: new += ["", "[FeatureSettings]"]
new.insert(new.index("[FeatureSettings]") + 1, line)
if new != old: open(path, "w").write("\n".join(new) + "\n")
PY
grep -A1 '^\[FeatureSettings\]' "$CONF" | head -3
rm -f "$ON"/.adds/nickelgrid/*.epub

python3 - "$ON/.kobo/KoboReader.sqlite" <<'PY'
import sqlite3, sys, datetime
db = sqlite3.connect(sys.argv[1])
gone = db.execute("delete from content where ContentID like 'file:///mnt/onboard/.adds/%' "
                  "or BookID like 'file:///mnt/onboard/.adds/%'").rowcount
print(f"removed {gone} rows imported from .adds")

now = datetime.datetime.now(datetime.timezone.utc)
iso = lambda d: d.strftime("%Y-%m-%dT%H:%M:%S.000")
book = lambda name: f"file:///mnt/onboard/Books/{name}.epub"
state = [  # file, status (1 reading, 2 finished), percent, last read, seconds read, seconds left
    ("the-lantern-keeper", 1, 37, now - datetime.timedelta(hours=1), 5 * 3600 + 20 * 60, 8 * 3600 + 40 * 60),
    ("salt-and-iron", 1, 12, now - datetime.timedelta(days=3), 1 * 3600 + 5 * 60, 11 * 3600),
    ("paper-moons", 2, 100, now - datetime.timedelta(days=12), 9 * 3600, 0),
    ("northbound", 2, 100, now - datetime.timedelta(days=30), 7 * 3600 + 30 * 60, 0),
]
for name, status, pct, last, spent, left in state:
    n = db.execute("update content set ReadStatus=?, ___PercentRead=?, DateLastRead=?, "
                   "TimeSpentReading=?, RestOfBookEstimate=?, FirstTimeReading='false', "
                   "LastTimeFinishedReading=? where ContentID=?",
                   (status, pct, iso(last), spent, left, iso(last) if status == 2 else None, book(name))).rowcount
    print(f"{name}: {'reading' if status == 1 else 'finished'} {pct}% ({n} row)")
db.commit()
PY

# A "Favourites" collection for collection shelves.
python3 - "$ON/.kobo/KoboReader.sqlite" <<'PY'
import sqlite3, sys
db = sqlite3.connect(sys.argv[1])
now = "2026-12-18T12:00:00Z"
db.execute("delete from Shelf where Name='Favourites'")
db.execute("delete from ShelfContent where ShelfName='Favourites'")
db.execute("insert into Shelf (CreationDate, Id, InternalName, LastModified, Name, Type, _IsDeleted, _IsVisible, _IsSynced)"
           " values (?, 'nhui-favourites', 'Favourites', ?, 'Favourites', 'UserTag', 'false', 'true', 'false')", (now, now))
for name in ("the-quiet-orchard", "paper-moons", "northbound"):
    db.execute("insert into ShelfContent (ShelfName, ContentId, DateModified, _IsDeleted, _IsSynced)"
               " values ('Favourites', ?, ?, 'false', 'false')", (f"file:///mnt/onboard/Books/{name}.epub", now))
db.commit()
print("collection Favourites: 3 books")
PY

# Highlights, a series and some reading history, for the highlight, series
# and week widgets.
python3 - "$ON/.kobo/KoboReader.sqlite" <<'PY'
import sqlite3, sys, datetime
db = sqlite3.connect(sys.argv[1])
book = lambda name: f"file:///mnt/onboard/Books/{name}.epub"
cols = {r[1]: r for r in db.execute("pragma table_info(Bookmark)")}
db.execute("delete from Bookmark where BookmarkID like 'nhui-%'")
quotes = [
    ("the-lantern-keeper", "The light was never for the ships. It was for whoever stood watch, so the night would have a shape."),
    ("the-lantern-keeper", "She learned that patience is mostly a matter of where you choose to look."),
    ("a-field-guide-to-clouds", "Every cloud is a record of the air it passed through, written once and erased within the hour."),
]
for i, (name, text) in enumerate(quotes):
    row = {"BookmarkID": f"nhui-{i}", "VolumeID": book(name), "ContentID": book(name), "Text": text,
           "DateCreated": f"2026-12-{10 + i:02d}T20:00:00.000", "Hidden": "false", "Type": "highlight"}
    # Fill any other NOT NULL column without a default.
    for c, (_, cname, ctype, notnull, default, _pk) in cols.items():
        if notnull and default is None and c not in row:
            row[c] = 0 if "INT" in (ctype or "").upper() else ""
    row = {k: v for k, v in row.items() if k in cols}
    db.execute(f"insert into Bookmark ({','.join(row)}) values ({','.join('?' * len(row))})", list(row.values()))
print(f"highlights: {len(quotes)}")

series = [("paper-moons", "1"), ("the-lantern-keeper", "2"), ("the-quiet-orchard", "3")]
for name, n in series:
    db.execute("update content set Series='The Orchard Cycle', SeriesNumber=?, SeriesNumberFloat=? where ContentID=?",
               (n, float(n), book(name)))
print("series: The Orchard Cycle, books 1-3")
db.commit()

# history.json with a baseline at today's total, so the next Home visit
# credits nothing extra; past days are made up.
import json
total = db.execute("select sum(TimeSpentReading) from content where ContentType=6").fetchone()[0] or 0
today = datetime.date.today()
mins = {1: 42, 2: 8, 3: 25, 4: 0, 5: 31, 6: 55, 8: 20, 9: 12, 10: 0, 11: 18, 13: 40, 15: 22, 16: 5, 18: 30}
days = {(today - datetime.timedelta(days=d)).isoformat(): m * 60 for d, m in mins.items() if m}
days[today.isoformat()] = 17 * 60
open(sys.argv[1].replace(".kobo/KoboReader.sqlite", ".adds/nickelgrid/history.json"), "w").write(
    json.dumps({"total": total, "days": days}))
print(f"history: {len(days)} days")
PY

# Data for the second widget batch: looked-up words, a book set aside for
# over a month, a second collection, chapter time, a quotes file and a fake
# battery (the emulator has none; layouts point "path" at it).
python3 - "$ON/.kobo/KoboReader.sqlite" <<'PY'
import sqlite3, sys, datetime
db = sqlite3.connect(sys.argv[1])
book = lambda name: f"file:///mnt/onboard/Books/{name}.epub"
now = datetime.datetime.now(datetime.timezone.utc)
iso = lambda d: d.strftime("%Y-%m-%dT%H:%M:%S.000")
db.execute("delete from WordList")
words = [("lambent", "the-lantern-keeper", 2), ("petrichor", "a-field-guide-to-clouds", 5),
         ("susurrus", "the-quiet-orchard", 9), ("gloaming", "the-lantern-keeper", 14)]
for w, name, ago in words:
    db.execute("insert into WordList (Text, VolumeId, DictSuffix, DateCreated) values (?, ?, '-en', ?)",
               (w, book(name), iso(now - datetime.timedelta(days=ago))))
print(f"words: {len(words)}")
db.execute("update content set DateLastRead=? where ContentID=?", (iso(now - datetime.timedelta(days=45)), book("salt-and-iron")))
print("salt-and-iron: last read 45 days ago")
db.execute("update content set CurrentChapterEstimate=?, ChapterIDBookmarked=? where ContentID=?", (14 * 60, "OEBPS/c1.xhtml#point(/1/4/2/1:0)", book("the-lantern-keeper")))
db.execute("delete from Shelf where Name='Holiday reads'")
db.execute("delete from ShelfContent where ShelfName='Holiday reads'")
t = "2026-12-17T12:00:00Z"
db.execute("insert into Shelf (CreationDate, Id, InternalName, LastModified, Name, Type, _IsDeleted, _IsVisible, _IsSynced, LastAccessed)"
           " values (?, 'nhui-holiday', 'Holiday reads', ?, 'Holiday reads', 'UserTag', 'false', 'true', 'false', ?)", (t, t, t))
for name in ("salt-and-iron", "a-field-guide-to-clouds"):
    db.execute("insert into ShelfContent (ShelfName, ContentId, DateModified, _IsDeleted, _IsSynced)"
               " values ('Holiday reads', ?, ?, 'false', 'false')", (book(name), t))
db.commit()
print("collection Holiday reads: 2 books")
PY
D="$ON/.adds/nickelgrid"
cat > "$D/quotes.txt" <<'Q'
# One quote per paragraph; a last line starting with a dash names the source.
A reader lives a thousand lives before he dies. The man who never reads lives only one.
— George R. R. Martin

There is no friend as loyal as a book.
— Ernest Hemingway

Sleep is good, he said, and books are better.
— George R. R. Martin
Q
mkdir -p "$D/fake-battery"
echo 64 > "$D/fake-battery/capacity"
echo Charging > "$D/fake-battery/status"
echo "quotes.txt: 3 quotes; fake battery: 64% charging"
