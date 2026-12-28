# Developing NickelGrid

How the mod is put together and how to build it. Kobo software 6 (6.1.286258) is tested on a real Kobo and in an
emulator. Software 5.18 on Kobo (5.18.270971) and Tolino (5.18.264769)
uses the same package, and Kobo software 4 (4.38.23852, 4.40.23081 and 4.46.23852) builds from the same
source. Those are tested in the emulator only.

## Layout
| Path | What |
|---|---|
| `src/nickelgrid.cc` | the mod: hook, config, wallpaper |
| `src/lang.cc`, `languages/` | the text in other languages, built into the mod (see [Translating](translating.md)). Text in the code goes through `nhui_tr()` or, with a number, `nhui_trn()`, and is added to `languages/en.json` |
| `src/layouts.cc` | the grid: home.json loading, built-in grids, placing widgets and Nickel tiles, and Home's pages |
| `src/swipe.h` | the page dots, turning pages with a swipe, and the Home tab going to the default page |
| `src/widgets/common.h`, `common.cc` | shared by all widgets: looks, the type scale, drawing helpers, covers, tap and hold, the variant list |
| `src/widgets/data.cc` | what widgets read: Kobo's database, the reading history, quotes |
| `src/widgets/kobalt.cc` | the reading days kept by Kobalt, read from its database |
| `src/widgets/factory.cc` | creates a widget from its `home.json` entry |
| `src/widgets/time.cc` | clock, calendar, battery |
| `src/widgets/progress.cc` | stats, reading goal, week strip |
| `src/widgets/reading.cc` | current read, up next, series next, pace, rediscover |
| `src/widgets/notes.cc` | highlight, chapter, word of the day |
| `src/widgets/library.cc` | shelf, year in books, collections, author |
| `src/widgets/buttons.cc` | the quick-action buttons |
| `src/widgets/decor.cc` | quote, image, label |
| `src/widgets/script.cc` | widgets people write in JavaScript: the engine, its time limit, their saved state, painting what scripts draw, and a fix for a crash in the firmware's JavaScript memory |
| `src/books.cc` | opens a book through Nickel, and shows its book menu |
| `src/actions.cc` | the quick actions: Nickel's tab signals, sync, Wi-Fi and sleep |
| `src/editor/common.h` | shared by the editor: widget kinds and options, drawing helpers, the cog, the editor and the sheet base |
| `src/editor/session.cc` | starting and finishing an edit, opening sheets, the cogs, and the debug gallery |
| `src/editor/overlay.h`, `bar.h` | the edit overlay over Home and the bar over the tab bar |
| `src/editor/sheet_*.cc` | the Add and Style, Options, Page and Look sheets, drawn with Nickel's fonts, sizes and icons |
| `src/look.cc` | the accent colour across Nickel, the text size, and hiding status bar parts |
| `src/safety.cc` | crash protection: the start counter, safe mode and the `disable` switch |
| `src/userwidgets.cc` | finds the widgets people write in `.adds/nickelgrid/widgets/` and reads their `widget.json` |
| `src/qt5/` | `jsengine` puts QuickJS behind the same names as Qt's JavaScript engine, for both builds; the rest is only in the version 4 build, for what Qt 5.2 lacks |
| `src/input.h` | size limits for the files and pictures people add |
| `dependencies.sh` | gets NickelHook and QuickJS for both builds, checking them against their SHA-256 |
| `build.sh` | cross-compiles for version 6 and packages `dist/Kobo.tgz` |
| `build4.sh` | the same for version 4, as `dist/KoboRoot.tgz` |

## Toolchain (WSL Ubuntu 24.04, once)
```sh
apt-get install g++-arm-linux-gnueabihf python3-venv make curl unzip zstd
python3 -m venv /opt/aqt && /opt/aqt/bin/pip install aqtinstall
/opt/aqt/bin/aqt install-qt -b https://mirrors.ocf.berkeley.edu/qt/ linux desktop 6.5.2 gcc_64 -O /opt/qt --archives qtbase
```
These are Qt 6.5.2's headers and moc, to match the firmware's Qt. The plugin
links against the firmware's own Qt libraries in `/opt/kobo/root`, from a
version 6 update zip:
```sh
unzip kobo-update-6*.zip update.tar && tar xf update.tar rootfs.img && zstd -d rootfs.img -o rootfs.raw
mkdir -p /opt/kobo/root && mount -o loop,ro rootfs.raw /opt/kobo/root
```
`build.sh` fails a build that needs a newer glibc than 2.35 or
libstdc++ than GLIBCXX_3.4.29.

## Build
```powershell
wsl -d Ubuntu-24.04 -u root --cd . -- bash build.sh
```
The downloads are kept in `.downloads/` and checked again on every build, so
later builds work offline.

## What differs on a Tolino
- One font for everything (Bariol), and a blue accent (`#007dcb`).
- Covers are one full-size JPEG per book, `.kobo-images/<ImageId>`.

## Kobo software 4
Version 4 has Qt 5.2 and an older compiler, so it gets its own build. It needs
NickelTC's `/tc` folder in WSL:
```sh
docker create --name tc ghcr.io/pgaskin/nickeltc:1.0 && docker cp tc:/tc /tc
```
```powershell
wsl -d Ubuntu-24.04 -u root --cd . -- bash build4.sh
```

Both builds share the object files, so run one build at a time. Code that only
version 4 needs is inside `#ifdef NHUI_QT5`. What differs there:
- Nickel paints every widget white, so Home, the status bar and the tab bar
  get a see-through rule for the wallpaper to show.
- Widgets only get touches, never mouse events. `src/swipe.h` turns touches on
  the mod's own widgets into the mouse events they expect.
- Most style sheets don't pass through the hook that recolours Nickel's red, so
  `src/look.cc` looks at each widget as it shows.
- Save in Nickel's text dialog doesn't close it, so the mod does.

On a Kobo with version 4 the package goes in `KOBOeReader/.kobo/` as
`KoboRoot.tgz`. The web installer picks the right package by itself.

## On a device
Copy `dist/Kobo.tgz` to `KOBOeReader/.kobo/` and eject, or use the web
installer at [nickelgrid.github.io](https://nickelgrid.github.io) (source:
[nickelgrid/nickelgrid.github.io](https://github.com/nickelgrid/nickelgrid.github.io)),
which does this from Chrome or Edge and can also turn the mod off or remove it.
On version 6 a firmware update
removes the mod (it replaces `/usr/local/Kobo`) but keeps its folder in
`.adds`; version 4 keeps both. After an update that removed it, copy `Kobo.tgz` in again, or let NickelModManager
restore it.

NickelGrid was called NickelHomeUI before. On its first start it deletes
the old `libnickelhomeui.so` if that is still installed (if the old one
already loaded, NickelGrid sits that one start out), and moves
`.adds/nickelhomeui` to `.adds/nickelgrid`, fixing full paths in `config`
and `home.json`. If both folders exist, it keeps `.adds/nickelgrid`.

### If something goes wrong
All of these files go in `KOBOeReader/.adds/nickelgrid/`, over USB:

| To | Do |
|---|---|
| turn the mod off, keeping it and your settings | create an empty file `disable` and restart; delete it and restart to turn it back on |
| leave safe mode | delete `safe-mode` and restart, or install a different build |
| uninstall | create `uninstall-now` and restart |

- **Startup:** NickelHook moves the library out of Qt's plugin folder while it
  loads, to `/usr/local/Kobo/libnickelgrid.so.failsafe`, and only puts it
  back 3 seconds later. A crash during that time leaves it out, so the next
  boot is plain Nickel.
- **Firmware mismatch:** if Nickel's Home page can't be hooked, NickelHook
  undoes what it did and leaves the mod parked until a new build is
  installed. Every other Nickel function the mod uses is optional, and turns
  off only its own feature if it is missing.
- **Crash loops:** NickelHook's failsafe ends before Home is built, so the mod
  guards the rest itself. Each start counts up in `.starts`; once Home has run
  for 45 seconds, or Nickel shuts down cleanly, the count goes back to 0.
  After 3 starts in a row that never got that far, the next start goes into
  safe mode: it writes `safe-mode` saying why and stays off, showing Nickel's
  own Home, until that file is deleted or a different build is installed
  (told apart by the library's size and date, in `.safe-mode-build`).
- **Off** (disabled or safe mode) means loaded but doing nothing. This is checked
  before NickelHook sets any hook, so none are.
- **Saves:** `home.json`, `config` and the reading history are written to a
  temporary file and renamed into place, so a crash or flat battery mid-save
  leaves the old file. A `home.json` that doesn't parse keeps Nickel's Home. A
  `config` that can't be read is never written over, and a damaged
  `history.json` is kept as `history.json.damaged`.

### Memory and speed
- **Covers** are read when first painted, so books that don't fit cost nothing,
  and no finer than about twice the size they are drawn at. Every widget shares
  them: up to 12 MB as read, let go 8 seconds after the last one is read, and
  up to 8 MB at the size they are drawn, for pages that are built again.
- **The library** is read once per refresh: the first book query copies the
  books into a table in memory, and the widgets and the reading history use
  that. Nickel's own table also holds every chapter. Books are the rows without
  a `BookID`, which Nickel keeps an index on, so ask for that (`nhui_books_where`)
  to skip the chapters.
- **The status bar** is made see-through with a widget attribute, not a
  stylesheet: changing its stylesheet restyles the whole bar on every visit.
- **Nickel's icons** are looked for in three folders first. Going through all of
  Nickel's files by name is slow, and only happens for an icon that isn't there.
- **JavaScript** starts just after Home first shows, a step at a time, and those
  widgets then appear together. Later refreshes keep a widget's last drawing
  while nothing it uses has changed (`stillGood()` in `script.cc`).
- **Saved pictures** of the JavaScript widgets, in `.adds/nickelgrid/.pictures/`,
  fill in after a restart until the engine is up. They are written a few
  seconds after a drawing changes, and deleted once no widget uses them.
  Clocks have none.
- **Wallpaper and image widget** pictures are decoded no bigger than the
  screen needs (a 4000x3000 photo as wallpaper: 1931x1448, about 11 MB,
  instead of being decoded whole and kept at 3360 px). When pages have their own
  wallpaper, the ones beside the current page are made ready in the background,
  and at most three are kept.
- **Timers** run only while Home is on screen: one a minute, shared by every
  widget that follows the clock so they change in one screen update, and the
  battery every 5 minutes. Nothing runs while the Kobo sleeps.
- **Reading history** is also recorded while a book is open, when the kernel
  reports that Nickel wrote to its database (`NHUIReadingWatch` in `layouts.cc`).
  Nothing runs in between.
- **Timing** is logged on every build and refresh of Home, so a slow library
  shows up in the syslog of a real device:
  `timing: Home built in 346 ms (layout and widgets 239, wallpaper 107)` and
  `timing: refreshed 8 widgets in 170 ms (database and history 32, slowest shelf 81)`
  (figures from the emulator, which is slower than a Kobo).
