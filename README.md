# NickelGrid

A NickelHook mod for Kobo firmware 6 (Qt 6.5.2) that customizes the home
screen. It hooks `HomePageView`'s constructor and:

- draws a **wallpaper** behind Nickel's home widgets (milestone 2);
- optionally dumps the home view's widget tree to the syslog and to
  `.adds/nickelgrid/home-tree.txt` (milestone 1).

Alternate layouts are next. Tested only in the QEMU emulator (`emu/`, firmware
6.1.286258), not yet on a device.

## Configuration
Everything lives in `KOBOeReader/.adds/nickelgrid/`. The simplest setup is
to drop in `wallpaper.png` or `wallpaper.jpg` and reboot. For more control, add
a `config` file:

```ini
[wallpaper]
file=wallpaper.png   ; relative to this folder, or an absolute path
mode=fill            ; fill (crop to cover), fit, stretch, center or tile
opacity=100          ; 0-100, lower fades the image towards white for readability
statusbar=true       ; let the wallpaper show through the status bar on Home
tabbar=false         ; also continue it under the bottom tab bar on Home

[layout]
style=classic        ; classic (Nickel's Home), clock, focus, shelf or custom
file=home.json       ; the grid for style=custom, relative to this folder

[look]
accent=red           ; red (Nickel's own), black, blue, teal, green, purple, pink,
                     ; orange, navy, sky, olive, brown, amber, wine, slate, or any
                     ; #rrggbb. Used everywhere in Nickel, not only Home
text_size=100        ; 100, 115, 130 or 150: the size of the mod's widget text, in %

[statusbar]
hide=                ; status bar parts to hide, comma-separated: clock, light,
                     ; wifi, bluetooth, battery, sync, search

[debug]
dump_tree=false      ; true writes home-tree.txt each time Home is built
rescan_books=false   ; emulator only: import books copied in without USB
screen=              ; bw or colour pretends to be that kind of Kobo; empty detects it
gallery=false        ; true renders every widget at nine sizes into gallery/
```

### Layouts
Home becomes a grid of widgets, like a phone's home screen. `classic` leaves
Nickel's Home alone. `clock`, `focus` and `shelf` are built-in grids, and
`custom` reads your own grid from `home.json`. The first boot with
`style=custom` and no `home.json` writes the `shelf` grid there as a starting
point.

```json
{
  "columns": 4, "rows": 6,
  "gap": 24,
  "widgets": [
    { "type": "clock",          "x": 0, "y": 0, "w": 2, "h": 1, "align": "left" },
    { "type": "stats",          "x": 2, "y": 0, "w": 2, "h": 1, "metrics": ["finished", "time"] },
    { "type": "current",        "x": 0, "y": 1, "w": 2, "h": 2 },
    { "type": "nickel:mybooks", "x": 2, "y": 1, "w": 2, "h": 2 },
    { "type": "shelf",          "x": 0, "y": 3, "w": 4, "h": 2, "collection": "Favourites" },
    { "type": "label",          "x": 0, "y": 5, "w": 4, "h": 1, "text": "Read something good today." }
  ]
}
```

`columns` and `rows` set the grid (default 4 x 6) and `gap` the space between
cells in pixels (default 24). Each widget covers the cells from `x, y` (0-based,
from the top left) across `w` columns and `h` rows. A widget that runs off the
grid or overlaps an earlier one is skipped, and the log says which. Cells left
empty show the wallpaper.

The mod's own widgets draw to whatever size they get, and change their layout to suit it: a book card puts its cover beside the text when wide, on top when tall, and drops it at 1×1; stat cards shrink to one line each; text that does not fit ends in an ellipsis rather than being cut off. To see every widget at nine sizes, set `gallery=true` under `[debug]` (or a list of types, such as `gallery=shelf,clock`): about 8 seconds after Home appears, one sheet per widget and variant is written to `.adds/nickelgrid/gallery/`.

| type | what | options |
|---|---|---|
| `clock` | time and date, sized to fill the widget | `date` (true), `time` (true; false makes it a date widget), `align` (`center`, `left`, `right`) |
| `stats` | stat cards side by side, or stacked when the widget is tall | `metrics`: any of `finished`, `in_progress`, `time`, `library`, `year` (finished this year), `streak`, `today` (default the first three); `dark_last` (true when more than one) |
| `current` | the book in progress: cover when the widget is wide, title, author, progress, time left in the book and chapter. Tap to open it | `cover` (true, false; default when there is room); `book_title` (false hides the title) |
| `highlight` | one of your highlights, set large in serif type, with its book. Tap to open the book | `pick`: `daily` (one per day, default), `random`, `latest`; `max_length` (400 characters); `title` |
| `goal` | books finished against a goal, as a ring or a bar | `goal` (12), `period` (`year`, `month`), `display` (`ring`, `bar`; default ring unless the widget is wide) |
| `week` | one box per day: filled when you read at least `goal_minutes`, hatched when you read less, today drawn heavier, with your streak. Without `days` it shows as many weeks as fit; at 1×1 it is the streak as a big number over this week's dots | `days` (as many weeks as fit; e.g. 28 for four), `goal_minutes` (15), `title` |
| `series` | the next unfinished book in the series you read most recently. Tap to open it | `cover` (as for `current`) |
| `shelf` | as many covers as fit, in whichever rows and columns fill the widget best, with progress under them when there is room. Tap a cover to open it | `source`: `recent`, `reading`, `new`, `unread`, `finished` or `collection`; `collection` (a collection name; implies that source); `title` (default from the source; `""` for none); `columns`; `exclude_current` (false) |
| `chapter` | the current book's chapter: its name, how far through it you are, the time Nickel estimates is left in it, and a map of the book with one segment per chapter. Tap to open the book | none |
| `pace` | the day you will finish the current book at your recent pace (your average reading time per day, from the reading history), with that pace and the time left. Tap to open the book | `days` (14: how many recent days make the average), `cover` |
| `mosaic` | covers of every book finished this year, packed as large as they fit, with the count. Tap a cover to open it | `source` (`year`, or any `shelf` source), `collection`, `author`, `limit` (60), `title` |
| `rediscover` | one book picked for you each day: unread, put down more than a month ago, or any unfinished one, with when it arrived or was last opened. Tap to open it | `source`: `unread` (default), `forgotten`, `unfinished`; `pick`: `daily`, `random`, `oldest`; `cover`; `title` |
| `collections` | your collections, most recently used first, each with a fan of covers and its book count. Tap to go to My Books | `limit` (6), `title` |
| `word` | a word you looked up in the dictionary while reading, with the book and when. Tap to open the book | `pick`: `daily` (default), `random`, `latest`; `title` |
| `author` | an author's name, how many of their books you have, finished and are reading, and their covers: under the name, or beside it in a short widget. Tap a cover to open it | `author`: a name, `current` (the current book's author, default) or `top` (the author you have most books by); `title` |
| `battery` | charge level with a battery icon, and whether it is charging. Rechecked every 5 minutes while Home is showing | `path` (the kernel's battery folder; found automatically) |
| `calendar` | this month, Monday first, today circled, with a mark under each day you read: solid when you met `goal_minutes`, hollow when you read less. Too short for the month it shows this week; too narrow, just today's date | `goal_minutes` (15), `marks` (true) |
| `quote` | a quote from a text file you keep, a new one each day. In the file, quotes are separated by blank lines, a last line starting with a dash names the source, and lines starting with `#` are ignored | `file` (`quotes.txt` in `.adds/nickelgrid/`), `pick` (`daily`, `random`), `title` |
| `actions` | buttons, laid out to stay as square as possible; names are left off when buttons are too small to read them, and wide buttons put the name beside the icon. Tap one to run it | `actions`: any of `books`, `discover`, `notebooks`, `activity`, `more` (Nickel's tabs), `sync`, `wifi` (turns airplane mode on or off; the icon shows the state), `sleep`, `koreader` (only when KOReader is installed), `button:NAME` (a custom button; see below) (default `books`, `sync`, `wifi`, `sleep`); `labels` (true) |
| `image` | a picture from a file (PNG, JPEG, GIF or BMP). Transparent PNGs keep their transparency: the wallpaper, or the card's fill when the style has one, shows through, with clean soft edges. Tap to run `action`, if set | `file` (`image.png`; relative to `.adds/nickelgrid/` unless it starts with `/`), `mode`: `fit` (default, whole image), `fill` (cover and crop), `stretch`, `center` (natural size), `tile`; `opacity` (0-100, 100); `padding` (px; default none when bare, a little when framed); `align` (for `fit` and `center`); `action` (any `actions` action) |
| `label` | text | `text`, `size` (px, 32), `bold`, `serif` (true), `align` |

**Headings.** A heading is one line of plain bold text, written as given.
Widgets only show one by default when it says something the content doesn't:
`shelf` (which shelf), `mosaic` ("2026 in books"), `chapter`, `pace` ("At your
pace"), `series` ("Next in The Orchard Cycle"), `calendar` (the month) and
`rediscover` with the `forgotten` or `unfinished` source. Any widget with a
`title` option takes your own heading; `""` removes it.

Every widget also takes a `style`, plus `radius` and `border` (px) to fine-tune it:

| style | look | default for |
|---|---|---|
| `card` | white, black border, rounded corners | `stats`, `current`, `goal`, `week`, `series`, `chapter`, `pace`, `rediscover`, `collections`, `author`, `battery`, `calendar`, `actions` |
| `bare` | no box, text straight on the wallpaper | `clock`, `shelf`, `label`, `mosaic`, `image` |
| `inverted` | white on black; one per screen makes a strong focal point | |
| `outline` | border only, the wallpaper shows through; needs a calm wallpaper | |
| `paper` | off-white with slightly square corners; suits serif text | `highlight`, `word`, `quote` |
| `badge` | pill-shaped when short, very rounded when tall | |

All of them are solid black and white with 2px lines and no shadows, which keep
their shape through e-ink partial refreshes.

A widget can also have its own colour:

| option | values |
|---|---|
| `color` | `accent` (follows the Look accent), a palette name (`blue`, `teal`, `green`, `purple`, `pink`, `orange`, …) or `#rrggbb`; leave out for black and white |
| `color_on` | leave out to colour the marks; `card` to fill the card with it (not for `bare`) |

The marks are what carries the widget's data: big numbers, rings and bars,
filled days and streak boxes, clock hands, the battery level, shelf planks,
button icons, a label's text. Headings, captions, outlines and empty tracks
stay black (or white on a dark card), so the colour reads as emphasis. On a
coloured card the text turns white, or black on light colours like amber and
sky. Book covers always keep their own colours.

On black-and-white Kobos (Clara BW, Libra 2 and older) the colours would only
be greys, so the Style sheet has no colour row, `color` is ignored, and the
Look sheet has no Accent row: Nickel keeps its own. An accent in `config` is
kept but not applied. The mod asks Nickel whether the screen is colour
(`Device::hasColorDisplay`), or reads the model from `.kobo/version` if that
is missing.

**Variants.** Many widgets can also be drawn a different way with `variant`.
The style still decides the box around it; the variant changes what's inside.
In the editor, the Style sheet shows a row of variant previews above the
styles. Leave `variant` out for the usual look.

| type | `variant` | look |
|---|---|---|
| `shelf` | `spines` | books standing on a shelf, spine out; spine thickness follows the book's length, colour comes from its cover |
| | `plank` | covers standing face-out on a plank, with a ribbon on books in progress placed at your progress |
| | `stack` | books lying in a pile, titles along the spines |
| | `fan` | covers fanned out like a hand of cards |
| | `list` | a list: small cover, title, progress bar |
| `current` | `open` | an open book. With a cover (when there is room, or `cover: true`) the left page takes the cover's shape and the cover fills it, and the title heads the right page; without one, the title and author are on the left page. The percentage and time left are on the right, with the page edges thicker on the side you have read (falls back to the card when narrower than 300px) |
| | `bookmark` | the cover with a ribbon bookmark hanging at your progress |
| | `big` | the percentage huge, with the title under it |
| `mosaic` | `bookcase` | this year's books as spines on bookcase shelves |
| `collections` | `folders` | each collection as a folder with a few covers peeking out and its count |
| `goal` | `slots` | one spine per book of the goal; finished ones filled in, the rest dashed outlines |
| | `tally` | tally marks in fives |
| `week` | `chain` | linked rings, solid when you met the goal |
| | `bars` | a bar per day, with the goal as a dashed line |
| | `year` | the whole year as a grid of small squares |
| `chapter` | `route` | the book as a route with a stop per chapter and a flag at the end |
| | `ruler` | a ruler with a mark per chapter and a red pointer at your place |
| `pace` | `countdown` | the days left, huge |
| | `circled` | the finish date circled in red on a month calendar |
| `clock` | `analog` | a plain clock face with hands |
| | `words` | "quarter past nine" in serif |
| | `flip` | split number cards like a flip clock |
| `calendar` | `tearoff` | a desk-calendar page: month strip with binding rings, the date huge |
| `battery` | `segments` | five bars, like a signal meter |
| `actions` | `dock` | icons only, in one row |
| | `chips` | pill buttons with icon and name |
| `highlight` | `card` | an index card with ruled lines |
| | `pull` | a pull quote with a large red quotation mark |
| `word` | `entry` | set like a dictionary entry, with a dot leader to the book |
| | `flash` | a flash card with the word alone; tap to turn it over (book and date), it turns back after 30 seconds, and a tap on the back opens the book |

**Reading history.** Nickel only keeps a running total of reading time per
book, not a daily log, so the mod keeps its own in
`.adds/nickelgrid/history.json`. Each time Home appears, it credits the
growth in Nickel's total to today. `week`, `calendar`, `pace`, `streak` and `today` are built from
it, so they start empty when the mod is installed and fill in from then on.
Reading done while the mod isn't installed is credited to the day Home next
appears.

**Where the actions come from.** The tab buttons emit the same signals as
Nickel's own tab bar, so they need no private Nickel functions. `sync`, `wifi`
and `sleep` call Nickel's own sync, airplane-mode and sleep functions; if a firmware update
renames them, the button stays but does nothing, and the log says so. Nickel
offers no safe way to open one particular collection, so `collections` goes to
My Books instead.

Nickel's own Home tiles can go on the grid too. Nickel keeps filling them and
handling their taps, exactly as on its own Home:

| type | Nickel tile |
|---|---|
| `nickel:current` | the current read (one or more covers) |
| `nickel:mybooks` | My Books |
| `nickel:slot1`, `nickel:slot2` | the dynamic tiles Nickel puts beside them (empty at times) |
| `nickel:discover`, `nickel:smartlink` | the bottom prompts |

Each Nickel tile can be placed once. They look best at their natural size of
about 2 x 3 cells.

The built-in grids:
- **clock**: a big clock and date (4 x 2), `nickel:current` and
  `nickel:mybooks` (2 x 3 each), and the stat cards.
- **focus**: a large `current` card (4 x 3), an "Up next" shelf of recent books
  without the current one, and the stat cards.
- **shelf**: a compact clock, a "Recently read" shelf of eight covers, and the
  stat cards.

Opening a book from `current` or `shelf` creates Nickel's `ReadBookActionProxy`
for it and calls its `onSelected()`, the same path as Nickel's "Read" action.
That is only turned on for firmware whose object sizes have been checked
(currently 6.1.286258, in `src/books.cc`). On any other firmware the widgets
still show, taps do nothing, and the log says why. Covers come from Nickel's
own thumbnails in `.kobo-images`.

Widget data comes from `.kobo/KoboReader.sqlite`, read through one short
read-only connection each time Home is shown. The look is black on white with
solid borders, so it stays readable over a wallpaper and refreshes cleanly on
e-ink. If a firmware builds Home differently, the mod logs it and leaves
Nickel's Home as is.

The wallpaper fills the screen from the top edge down to the tab bar. Home's
view already reaches under the status bar, so while Home is showing the mod
makes the status bar's background transparent. It restores the background when
you leave Home, because My Books, the reader and the other views share that
status bar. Set `statusbar=false` to keep it white.

The tab bar at the bottom stays white unless you set `tabbar=true`. The mod
then lays the image out over the whole screen, not just the area above the tab
bar, and draws the bottom strip of it behind the tab buttons, on Home only.
This option is off by default because the tab labels and icons are harder to
read on a busy image.

With `dump_tree=true`, `home-tree.txt` also lists every distinct stylesheet
Nickel set in the window. Those are the rules any restyling has to outrank. A panel-sized image
(1072x1448 on the Clara Colour) avoids scaling. Busy or dark images make
Nickel's text hard to read; `opacity=50`-`70` helps. Changes apply after a reboot.

### Look: accent colour, text size and status bar
- **Accent** replaces Nickel's red everywhere: the active tab's line, label and
  icon, buttons and highlights in Nickel's own screens, and the mod's widgets.
  It works by swapping `#bf0000` in Nickel's style sheets and named colours,
  and by recolouring the red in small icons (up to 160 px). Book covers and
  photos are never touched. A colour Nickel worked out before the change may
  stay red until that screen is rebuilt, or after a restart.
- **Text size** scales headings, body text and captions in the mod's widgets.
  Nickel's own screens keep their size (use Nickel's own font settings there).
- **Hidden status bar parts** are hidden on Home only; My Books, the reader and
  every other screen show the full status bar. On Home they keep their space for
  the clock, so the icons stay on the right, and hiding brightness or search also
  removes that shortcut there.

### KOReader and custom buttons
The buttons widget uses Nickel's own icons. When KOReader is installed
(`.adds/koreader/koreader.sh` exists), a **KOReader** button is offered too.
It starts KOReader the way NickelMenu does, and KOReader brings Nickel back
when it exits. Its icon is KOReader's logo mark (the K and O on a book) redrawn
as line art to match Nickel's icons. It is built into the mod from
`assets/koreader.svg`, rendered to a PNG in `src/koreader_icon.h` (Qt 6.5
ignores the SVG's clip paths). After editing the SVG, regenerate the header
with `rsvg-convert -h 384`.

Custom buttons are sections in `config`, one per button:

```ini
[button kterm]
label=Terminal
icon=kterm.png
run=/mnt/onboard/.adds/kterm/kterm.sh
```

- `run` is a shell command, started apart from Nickel. It is kept whole, `;` and
  `#` included.
- `icon` is a file in `.adds/nickelgrid/`, a full path, or the name of one of
  Nickel's own icons (for example `settings_gear.png`). Without one, the
  button shows the label's first letter in a ring.
- Icons are drawn as line art in the widget's colour: dark parts become the
  lines, light parts drop out.
- A layout lists the button as `button:kterm`, and it appears in the editor's
  Buttons choices with the built-in ones. A button whose section is gone is
  left out.

## Editing Home on the device

A cog sits first in the status bar, before brightness, while Home is showing. Tap it to edit Home:

- **Free cells** show as dashed boxes. Nickel's own tiles get a dotted outline, and an empty dynamic tile says "Empty for now", so blank ones can still be found.
- **Tap a widget** to select it: a heavy outline, its size in cells and a corner handle. The bottom bar then holds **Style**, **Options** and **Remove**. Tap the widget again, or outside the grid, to deselect.
- **Move:** tap a free cell, or drag the widget. While dragging, only the target outline is redrawn.
- **Resize:** drag the corner handle, or tap the handle and then the cell for the new corner.
- **Add:** with nothing selected, tap a free cell (the widget goes there) or **Add** in the bar. The sheet shows each widget as it would look, with your own data, in four groups: Reading, Library, Device and Nickel (Nickel's tiles that are not on Home).
- **Style** shows the selected widget in all six looks, then its colour: none, the accent (marked **A**) or a palette colour, and whether it colours the marks or the whole card. **Options** shows its few choices as buttons, chips and steppers.
- **Page** sets the grid size (3 × 5, 4 × 6 or 4 × 8), the wallpaper, its strength (100, 80, 60 or 40%), and whether it runs under the status bar, both bars, or neither. These apply straight away, by editing `config`. The thumbnails are none, images in `.adds/nickelgrid/`, and the current picture if it lives elsewhere. The folder tile opens a browser for the whole Kobo storage: folders first, then pictures (PNG, JPEG, GIF, BMP), twelve to a page, with a back arrow to go up. Hidden folders (starting with a dot) are skipped, except the mod's own `.adds/nickelgrid/`, which is pinned first as "Home screen" so every picture there can be picked even when the row only has room for four. The browser opens in the folder of the current wallpaper. Picking a picture outside the mod's folder saves its full path, for example `file=/mnt/onboard/Pictures/dawn.png`. Changing the grid size scales every widget to the new grid; one that no longer fits moves to the nearest free space, shrinking if it must, and is only dropped when nothing is left (Undo brings it back).
- **Look** (with nothing selected) sets the text size, the accent colour and which status bar parts show. The accent has fifteen colours plus a **#** swatch that opens Nickel's keyboard for any `#rrggbb` (the `#` can be left out). Each applies straight away, everywhere. The status bar tiles show Nickel's own icons; a hidden one is dashed and crossed out.
- **Typing:** a label's text and the heading of shelf, highlight, week, collections, word, author, quote and similar widgets are fields under **Options**. Tapping one opens Nickel's own text dialog and keyboard (the same ones Nickel uses for renaming, with its accents and symbol pages); **Save** or **Go** keeps the text, **Cancel** leaves it. For headings, the **None** button beside the field removes the heading (tap it again for the automatic one), and saving an empty field goes back to the widget's own. If a firmware lacks Nickel's dialog, the sheet falls back to a simple keyboard of its own.
- **Undo** steps back through layout changes. **Done**, or the cog again, saves.

Saving writes `home.json` (one widget per line) and sets `style=custom` in `config`; comments in `config` are kept. Leaving with nothing changed writes nothing. Editing from the classic style starts from Nickel's own tiles on the grid, and leaving without changes puts Nickel's Home back exactly as Nickel built it.

Not yet: a way to discard every change at once (use Undo).

## Layout
| Path | What |
|---|---|
| `src/nickelgrid.cc` | the mod: hook, config, wallpaper |
| `src/layouts.cc` | the grid: home.json loading, built-in grids, placing widgets and Nickel tiles |
| `src/widgets/common.h`, `common.cc` | shared by all widgets: looks, the type scale, drawing helpers, covers, tap and hold, the variant list |
| `src/widgets/data.cc` | what widgets read: Kobo's database, the reading history, quotes |
| `src/widgets/factory.cc` | creates a widget from its `home.json` entry |
| `src/widgets/time.cc` | clock, calendar, battery |
| `src/widgets/progress.cc` | stats, reading goal, week strip |
| `src/widgets/reading.cc` | current read, series next, pace, rediscover |
| `src/widgets/notes.cc` | highlight, chapter, word of the day |
| `src/widgets/library.cc` | shelf, year in books, collections, author |
| `src/widgets/buttons.cc` | the quick-action buttons |
| `src/widgets/decor.cc` | quote, image, label |
| `src/books.cc` | opens a book through Nickel, with the per-firmware size table |
| `src/actions.cc` | the quick actions: Nickel's tab signals, sync, Wi-Fi and sleep |
| `src/editor/common.h` | shared by the editor: widget kinds and options, drawing helpers, the cog, the editor and the sheet base |
| `src/editor/session.cc` | starting and finishing an edit, opening sheets, the cogs, and the debug gallery |
| `src/editor/overlay.h`, `bar.h` | the edit overlay over Home and the bar over the tab bar |
| `src/editor/sheet_*.cc` | the Add and Style, Options, Page and Look sheets |
| `src/look.cc` | the accent colour across Nickel, the text size, and hiding status bar parts |
| `src/safety.cc` | crash protection: the start counter, safe mode and the `disable` switch |
| `NickelHook/` | vendored `nicoverbruggen/NickelHook` qt6-support (commit in `NickelHook/UPSTREAM`) |
| `build.sh` | cross-compiles and packages `dist/Kobo.tgz` |
| `emu/install-mod.sh` | installs `dist/Kobo.tgz` into the emulator (`--remove` to take it out) |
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
/opt/aqt/bin/aqt install-qt -b https://mirrors.ocf.berkeley.edu/qt/ linux desktop 6.5.2 gcc_64 -O /opt/qt --archives qtbase
```
These are Qt 6.5.2's headers and moc, to match the firmware's Qt. The plugin
links against the firmware's own Qt libraries in `/opt/kobo/root`
(`emu/setup.sh`). `build.sh` fails a build that needs a newer glibc than 2.35 or
libstdc++ than GLIBCXX_3.4.29.

## Build and test loop
```powershell
wsl -d Ubuntu-24.04 -u root --cd C:\Users\bronya\Documents\nickelgrid -- bash build.sh
wsl -d Ubuntu-24.04 -u root --cd C:\Users\bronya\Documents\nickelgrid -- bash emu/stop.sh
wsl -d Ubuntu-24.04 -u root --cd C:\Users\bronya\Documents\nickelgrid -- bash emu/install-mod.sh
wsl -d Ubuntu-24.04 -u root --cd C:\Users\bronya\Documents\nickelgrid -- bash emu/run-nickel.sh
wsl -d Ubuntu-24.04 -u root --cd C:\Users\bronya\Documents\nickelgrid -- bash emu/modlog.sh --wait 120
```
Don't boot with `KOBO_SIDELOADED=1`: sideloaded mode has no Home tab.

## On a device
Copy `dist/Kobo.tgz` to `KOBOeReader/.kobo/` and eject, or use the web
installer in [`site/`](site/README.md), which does this from Chrome or Edge
and can also turn the mod off or remove it. `site/release.sh` puts a build on
the site. A firmware update
removes the mod (it replaces `/usr/local/Kobo`) but keeps its folder in
`.adds`, so after an update copy `Kobo.tgz` in again, or let NickelModManager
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
- **Wallpaper and image widget** pictures are decoded no bigger than the
  screen needs (a 4000x3000 photo as wallpaper: 1931x1448, about 11 MB,
  instead of being decoded whole and kept at 3360 px).
- **Timers** run only while Home is on screen: the clock once a minute, the
  battery every 5 minutes. Nothing runs while the Kobo sleeps.
- **Timing** is logged on every build and refresh of Home, so a slow library
  shows up in the syslog of a real device:
  `timing: Home built in 346 ms (layout and widgets 239, wallpaper 107)` and
  `timing: refreshed 8 widgets in 170 ms (database and history 32, slowest shelf 81)`
  (figures from the emulator, which is slower than a Kobo).
