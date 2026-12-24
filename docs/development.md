# Developing NickelGrid

How the mod is put together, how to build it, and how to test it in the
emulator. Kobo software 6 (6.1.286258) is tested on a real Kobo and in the QEMU
emulator (`emu/`). Software 5.18 on Kobo (5.18.270971) and Tolino (5.18.264769)
uses the same package, and Kobo software 4 (4.40.23081 and 4.46.23852) builds from the same
source. Those are tested in the emulator only.

## Layout
| Path | What |
|---|---|
| `src/nickelgrid.cc` | the mod: hook, config, wallpaper |
| `src/layouts.cc` | the grid: home.json loading, built-in grids, placing widgets and Nickel tiles, and Home's pages |
| `src/swipe.h` | the page dots, turning pages with a swipe, and the Home tab going to the default page |
| `src/widgets/common.h`, `common.cc` | shared by all widgets: looks, the type scale, drawing helpers, covers, tap and hold, the variant list |
| `src/widgets/data.cc` | what widgets read: Kobo's database, the reading history, quotes |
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
| `src/qt5/` | only in the version 4 build: stand-ins for what Qt 5.2 lacks, and QuickJS behind the same names as Qt's JavaScript engine |
| `NickelHook/` | vendored `nicoverbruggen/NickelHook` qt6-support (commit in `NickelHook/UPSTREAM`) |
| `build.sh` | cross-compiles for version 6 and packages `dist/Kobo.tgz` |
| `build4.sh` | the same for version 4, as `dist/KoboRoot.tgz` |
| `emu/install-mod.sh` | installs the built package into the emulator (`--remove` to take it out) |
| `emu/modlog.sh` | the mod's syslog lines (`--wait N` to wait for the tree dump) |
| `emu/modcheck.sh` | failsafe state, tree summary and a VNC snapshot after a boot |
| `emu/rebuild-boot.sh` | builds, stops the emulator and installs the mod in one step |
| `emu/tab-roundtrip.sh` | snapshots Home, My Books, then Home again (`logs/rt-*.jpg`) |
| `emu/test-wallpaper.sh` | puts a generated test wallpaper and a config in the emulator (`[mode] [opacity] [tabbar]`; env `LAYOUT=clock\|focus\|shelf`, `RESCAN=true`) |
| `emu/make-sample-books.py`, `emu/add-sample-books.sh` | six generated EPUBs with covers, copied into the emulator's `Books/` |
| `emu/set-reading-state.sh` | with Nickel stopped: gives the sample books reading state, a "Favourites" collection, three highlights, a series ("The Orchard Cycle", books 1-3), two weeks of `history.json`, looked-up words, a second collection, a book last opened 45 days ago, a `quotes.txt` and a fake battery folder, and excludes `.adds` from Nickel's book scan |
| `emu/test-layout.sh` | sets the layout style (`custom` takes an optional JSON file to install as `home.json`) |
| `emu/snap-layouts.sh` | boots once per style given and snapshots Home to `logs/grid-<style>.jpg` |
| `emu/make-test-pictures.py` | writes test pictures into `<dir>/Pictures` and `<dir>/Pictures/Trips`, for the wallpaper browser |
| `emu/window.sh` | opens a scaled, clickable window on the running emulator (`emu/window.sh 1/2`); port 5900 stays full size |
| `emu/tapseq.sh` | runs taps, drags, waits and snapshots against the running emulator (`"tap X Y"`, `"drag X1 Y1 X2 Y2"`, `"wait N"`, `"snap NAME"`) |
| `emu/snap-custom.sh` | boots once per custom layout file given and snapshots Home to `logs/<name>.jpg`, without tapping anything |
| `emu/layouts/sample-custom.json` | a custom grid using the first widget types, a Nickel tile and one deliberate overlap |
| `emu/layouts/sample-widgets.json`, `sample-widgets-2.json` | custom grids using the highlight, goal, week and series widgets and every style |
| `emu/make-test-images.py` | writes `emblem.png` and `fade.png`, transparent test images, into a folder (`/opt/kobo/onboard/.adds/nickelgrid`) |
| `emu/layouts/sample-image.json` | the image widget in every mode and several styles, a missing file and a tap action |
| `emu/layouts/sample-widgets-3.json`, `sample-widgets-4.json` | custom grids using the chapter, pace, mosaic, rediscover, collections, word, author, battery, calendar, quote and actions widgets |

## Toolchain (WSL Ubuntu 24.04, once)
```sh
apt-get install g++-arm-linux-gnueabihf python3-venv make
python3 -m venv /opt/aqt && /opt/aqt/bin/pip install aqtinstall
/opt/aqt/bin/aqt install-qt -b https://mirrors.ocf.berkeley.edu/qt/ linux desktop 6.5.2 gcc_64 -O /opt/qt --archives qtbase qtdeclarative
```
These are Qt 6.5.2's headers and moc, to match the firmware's Qt. The plugin
links against the firmware's own Qt libraries in `/opt/kobo/root`
(`emu/setup.sh`). `build.sh` fails a build that needs a newer glibc than 2.35 or
libstdc++ than GLIBCXX_3.4.29.

## Build and test loop
```powershell
wsl -d Ubuntu-24.04 -u root --cd . -- bash build.sh
wsl -d Ubuntu-24.04 -u root --cd . -- bash emu/stop.sh
wsl -d Ubuntu-24.04 -u root --cd . -- bash emu/install-mod.sh
wsl -d Ubuntu-24.04 -u root --cd . -- bash emu/run-nickel.sh
wsl -d Ubuntu-24.04 -u root --cd . -- bash emu/modlog.sh --wait 120
```
Don't boot with `KOBO_SIDELOADED=1`: sideloaded mode has no Home tab.

## Software 5.18 and Tolinos
5.18 runs the version 6 package. Give it its own folder with `KOBO`, and pass
its firmware zip to `emu/setup.sh`. `skip-setup.sh` needs one start first, which
makes the database. `KOBO_MODEL=vision` makes the emulator a
Tolino Vision Color; leave it out for a Clara Colour. Its reader needs other
Chromium flags than version 6.
```powershell
wsl -d Ubuntu-24.04 -u root --cd . -- env KOBO=/opt/tolino518 bash emu/setup.sh /path/to/kobo-update-5.18.264769.zip
wsl -d Ubuntu-24.04 -u root --cd . -- env KOBO=/opt/tolino518 bash emu/skip-setup.sh
wsl -d Ubuntu-24.04 -u root --cd . -- env KOBO=/opt/tolino518 bash emu/install-mod.sh
wsl -d Ubuntu-24.04 -u root --cd . -- env KOBO=/opt/tolino518 KOBO_MODEL=vision "KOBO_CHROMIUM=--no-sandbox --no-zygote --disable-gpu" bash emu/run-nickel.sh
```
What differs on a Tolino:
- One font for everything (Bariol), and a blue accent (`#007dcb`).
- Covers are one full-size JPEG per book, `.kobo-images/<ImageId>`.
- In the emulator, taps are upside down once a book has been opened: Nickel
  turns the screen for reading and the emulated one doesn't follow.

## Kobo software 4
Version 4 has Qt 5.2 and an older compiler, so it gets its own build and its
own emulator, next to the version 6 ones. `emu/setup4.sh` downloads the
software and the toolchain (NickelTC) once; `build4.sh` downloads QuickJS.
```powershell
wsl -d Ubuntu-24.04 -u root --cd . -- bash emu/setup4.sh
wsl -d Ubuntu-24.04 -u root --cd . -- bash build4.sh
wsl -d Ubuntu-24.04 -u root --cd . -- env KOBO=/opt/kobo4 bash emu/stop.sh
wsl -d Ubuntu-24.04 -u root --cd . -- env KOBO=/opt/kobo4 bash emu/install-mod.sh
wsl -d Ubuntu-24.04 -u root --cd . -- bash emu/run-nickel4.sh
```
For another 4.x version, give `emu/setup4.sh` its zip and set `KOBO` to another
folder starting with `/opt/kobo4` in every command, such as `/opt/kobo440`.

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
`release.sh` builds a release for both versions and puts it in a checkout of the website next to
this folder (`SITE_DIR` to change that). On version 6 a firmware update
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
- **Off** (disabled or safe mode) means loaded but doing nothing: every hook
  passes straight to Nickel, and nothing is drawn or changed.
- **Saves:** `home.json`, `config` and the reading history are written to a
  temporary file and renamed into place, so a crash or flat battery mid-save
  leaves the old file. A `home.json` that doesn't parse keeps Nickel's Home.

### Memory and speed
- **Covers** are decoded once and shared by every widget showing them, up to
  about 12 MB in all; large thumbnails are decoded at most 600 px tall.
  A cover is read when it is first painted, so books that don't fit cost nothing.
- **The library** is read once per refresh: the first book query copies the
  books into a table in memory and the rest use that. Nickel's own table also
  holds every chapter, and each query would go through all of it.
- **JavaScript** starts just after Home first shows, a step at a time, and those
  widgets then appear together. Later refreshes keep a widget's last drawing
  while nothing it uses has changed (`stillGood()` in `script.cc`).
- **Saved pictures** of the JavaScript widgets, in `.adds/nickelgrid/.pictures/`,
  fill in after a restart until the engine is up. They are written a few
  seconds after a drawing changes, and deleted once no widget uses them.
  Clocks have none.
- **Wallpaper and image widget** pictures are decoded no bigger than the
  screen needs (a 4000x3000 photo as wallpaper: 1931x1448, about 11 MB,
  instead of being decoded whole and kept at 3360 px).
- **Timers** run only while Home is on screen: one a minute, shared by every
  widget that follows the clock so they change in one screen update, and the
  battery every 5 minutes. Nothing runs while the Kobo sleeps.
- **Timing** is logged on every build and refresh of Home, so a slow library
  shows up in the syslog of a real device:
  `timing: Home built in 346 ms (layout and widgets 239, wallpaper 107)` and
  `timing: refreshed 8 widgets in 170 ms (database and history 32, slowest shelf 81)`
  (figures from the emulator, which is slower than a Kobo).
