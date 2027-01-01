# Configuring NickelGrid

Most people never need this: everything below can be changed on the Kobo
with the cog on Home. This is the reference for the files behind it.

Everything lives in `KOBOeReader/.adds/nickelgrid/`. The simplest setup is
to drop in `wallpaper.png` or `wallpaper.jpg` and reboot. For more control, add
a `config` file:

```ini
[wallpaper]
file=wallpaper.png   ; relative to this folder, an absolute path, or current-book for its cover
mode=fill            ; fill (crop to cover), fit, stretch, center or tile
opacity=100          ; 0-100, lower fades the image towards white for readability
statusbar=true       ; let the wallpaper show through the status bar on Home
tabbar=false         ; also continue it under the bottom tab bar on Home

[layout]
style=classic        ; classic (Nickel's Home), clock, focus, shelf or custom
file=home.json       ; the grid for style=custom, relative to this folder

[look]
accent=red           ; red (Kobo's own), tolino (Tolino's own blue), black, blue, teal, green, purple, pink,
                     ; orange, navy, sky, olive, brown, amber, wine, slate, or any
                     ; #rrggbb. Used everywhere in Nickel, not only Home
text_size=100        ; 100, 115, 130 or 150: the size of the mod's widget text, in %
font=                ; serif, sans or a font's name, for the mod's widgets; empty is Kobo's own mix
language=            ; en, es or your own (translating.md); empty follows the Kobo

[statusbar]
hide=                ; status bar parts to hide, comma-separated: clock, light,
                     ; wifi, bluetooth, battery, sync, search

[debug]
dump_tree=false      ; true writes home-tree.txt each time Home is built
rescan_books=false   ; emulator only: import books copied in without USB
screen=              ; bw or colour pretends to be that kind of Kobo; empty detects it
gallery=false        ; true renders every widget at nine sizes into gallery/
```

### Limits

A file over its limit is skipped, never cut short or overwritten.

| File | Limit |
|---|---|
| JPEG | 32 MB and 64 megapixels |
| Other pictures | 16 MB, 16 megapixels and 8192 pixels a side |
| `config` | 64 KB |
| `home.json` | 1 MB and 32 pages |
| `quotes.txt` | 2 MB |
| `paper-books.txt` | 1 MB |
| a widget's `widget.json` | 64 KB |
| a language file | 256 KB |

## Layouts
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

### More pages

Add `pages` for more Home pages, after the one above. Each has its own grid and
widgets:

```json
{
  "columns": 4, "rows": 6,
  "widgets": [ { "type": "clock", "x": 0, "y": 0, "w": 4, "h": 2 } ],
  "pages": [
    { "columns": 4, "rows": 6, "widgets": [ { "type": "calendar", "x": 0, "y": 0, "w": 4, "h": 3 } ] }
  ]
}
```

Swipe left or right on Home to change page; the dots at the bottom show which
one you're on. Home stays on that page until a restart.

A restart opens the default page, and so does tapping the **Home** tab while
Home is already up. That's the first page unless you set another next to
`columns` at the top, such as `"default": 2` for the second. Its dot is a house.

A page can have its own wallpaper: put `"wallpaper": { "file": "dawn.png" }`
next to its `columns`. `opacity` and `mode` work there too, and `"file": "none"`
is plain white. Anything left out follows `config`.

The accent, font and text size are the same on every page, and each of Nickel's
tiles can only be on one. Pages you aren't looking at don't refresh
or tick, and only the ones next to the current page stay loaded.

The mod's own widgets draw to whatever size they get, and change their layout to suit it: a book card puts its cover beside the text when wide, on top when tall, and drops it at 1×1; stat cards shrink to one line each; text that does not fit ends in an ellipsis rather than being cut off. To see every widget at nine sizes, set `gallery=true` under `[debug]` (or a list of types, such as `gallery=shelf,clock`): about 8 seconds after Home appears, one sheet per widget and variant is written to `.adds/nickelgrid/gallery/`.

| type | what | options |
|---|---|---|
| `clock` | time and date, sized to fill the widget | `date` (true), `time` (true; false makes it a date widget) |
| `stats` | stat cards side by side, or stacked when the widget is tall | `metrics`: any of `finished`, `in_progress`, `time`, `library`, `year` (finished this year), `streak`, `today` (default the first three); `dark_last` (true when more than one) |
| `current` | the book in progress: cover when the widget is wide, title, author, progress, time left in the book and chapter. Tap to open it | `cover` (true, false; default when there is room); `book_title` (false hides the title); `description` (true fills the space under the author with the book's description, on the card only) |
| `highlight` | one of your highlights, set large in serif type, with its book. Tap to open the book | `pick`: `daily` (one per day, default), `random`, `latest`; `max_length` (400 characters); `title` |
| `goal` | books finished against a goal, as a ring or a bar | `goal` (12), `period` (`year`, `month`), `display` (`ring`, `bar`; default ring unless the widget is wide). Its options also count the books you read on paper, see [Paper books](#paper-books) |
| `week` | one box per day: filled when you read at least `goal_minutes`, hatched when you read less, today drawn heavier, with your streak. Without `days` it shows as many weeks as fit; at 1×1 it is the streak as a big number over this week's dots | `days` (as many weeks as fit; e.g. 28 for four), `goal_minutes` (15), `title` |
| `series` | the next unfinished book in the series you read most recently. Tap to open it | `cover` (as for `current`) |
| `upnext` | the book to read next, with the ones after it numbered where there is room. The queue is a collection of yours, the book you added first at the top; books leave it when you start them. With no collection, or nothing unread in it, it shows the next book in your series and then the unread books you have had longest. Tap a book to open it | `collection` (a collection name; default none); `title` |
| `shelf` | as many covers as fit, in whichever rows and columns fill the widget best, with progress under them when there is room. Tap a cover to open it | `source`: `recent`, `reading`, `new`, `unread`, `finished` or `collection`; `collection` (a collection name; implies that source); `title` (default from the source; `""` for none); `status` (of a collection's books: `unread`, `reading`, `finished`); `progress` (under a book you are reading: leave out for the percentage, or `time` for Nickel's estimate of the time left, where it has one); `limit` (the most covers to show); `columns`; `exclude_current` (false) |
| `chapter` | the current book's chapter: its name, how far through it you are, the time Nickel estimates is left in it, and a map of the book with one segment per chapter. Tap to open the book | none |
| `pace` | the day you will finish the current book at your recent pace (your average reading time per day, from the reading history), with that pace and the time left. Tap to open the book | `days` (14: how many recent days make the average), `cover` |
| `mosaic` | covers of every book finished this year, packed as large as they fit, with the count. Tap a cover to open it | `source` (`year`, or any `shelf` source), `collection`, `status` (as for `shelf`), `author`, `limit` (60), `title` |
| `rediscover` | one book picked for you each day: unread, put down more than a month ago, or any unfinished one, with when it arrived or was last opened. Tap to open it | `source`: `unread` (default), `forgotten`, `unfinished`; `pick`: `daily`, `random`, `oldest`; `cover`; `title` |
| `collections` | your collections, the last opened first or by name, each with a fan of covers and its book count. Tap one to open it, or anywhere else to go to My Books | `limit` (6), `order` (leave out for the last opened first, or `name`), `title` |
| `word` | a word you looked up in the dictionary while reading, with the book and when. Tap to open the book | `pick`: `daily` (default), `random`, `latest`; `title` |
| `author` | an author's name, how many of their books you have, finished and are reading, and their covers: under the name, or beside it in a short widget. Tap a cover to open it | `author`: a name, `current` (the current book's author, default) or `top` (the author you have most books by); `title` |
| `battery` | charge level with a battery icon, and whether it is charging. Rechecked every 5 minutes while Home is showing | `path` (the kernel's battery folder; found automatically) |
| `calendar` | this month, Monday first, today circled, with a mark under each day you read: solid when you met `goal_minutes`, hollow when you read less. Too short for the month it shows this week; too narrow, just today's date | `goal_minutes` (15), `marks` (true) |
| `quote` | a quote from a text file you keep, a new one each day. In the file, quotes are separated by blank lines, a last line starting with a dash names the source, and lines starting with `#` are ignored | `file` (`quotes.txt` in `.adds/nickelgrid/`), `pick` (`daily`, `random`), `title` |
| `actions` | buttons, laid out to stay as square as possible; names are left off when buttons are too small to read them, and wide buttons put the name beside the icon. Tap one to run it | `actions`: any of `books`, `discover`, `notebooks`, `activity`, `more` (Nickel's tabs), `sync`, `wifi` (turns airplane mode on or off; the icon shows the state), `sleep`, `koreader` (only when KOReader is installed), `button:NAME` (a custom button; see below) (default `books`, `sync`, `wifi`, `sleep`); `labels` (true) |
| `image` | a picture from a file (PNG, JPEG, GIF or BMP). Transparent PNGs keep their transparency: the wallpaper, or the card's fill when the style has one, shows through, with clean soft edges. Tap to run `action`, if set | `file` (`image.png`; relative to `.adds/nickelgrid/` unless it starts with `/`), `mode`: `fit` (default, whole image), `fill` (cover and crop), `stretch`, `center` (natural size), `tile`; `opacity` (0-100, 100); `padding` (px; default none when bare, a little when framed); `align` (for `fit` and `center`); `action` (any `actions` action) |
| `label` | text | `text`, `size` (px, 32), `bold` |

**Headings.** A heading is one line of plain bold text, written as given.
Widgets only show one by default when it says something the content doesn't:
`shelf` (which shelf), `mosaic` ("2026 in books"), `chapter`, `pace` ("At your
pace"), `series` ("Next in The Orchard Cycle"), `calendar` (the month) and
`rediscover` with the `forgotten` or `unfinished` source. Any widget with a
`title` option takes your own heading; `""` removes it.

**Text.** These work on every built-in widget they make a difference to:

| option | what |
|---|---|
| `align` | `left`, `center` or `right`. Not for calendars, weeks, collections, the battery and buttons |
| `font` | `serif`, `sans` or a font's name; without it, the one from **Look** |
| `text_size` | 50 to 200, in %, instead of the one from **Look**. Big numbers follow it as far as their space allows. A label has `size` instead |

Fonts are the ones Nickel offers for reading and any you put in the `fonts`
folder. The editor lists them, each drawn in itself.
One that isn't there falls back to Kobo's own.

Every widget also takes a `style`, plus `radius` and `border` (px) to fine-tune it:

| style | look | default for |
|---|---|---|
| `card` | white, black border, rounded corners | `stats`, `current`, `goal`, `week`, `upnext`, `series`, `chapter`, `pace`, `rediscover`, `collections`, `author`, `battery`, `calendar`, `actions` |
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
| | `cover` | only the cover, whole and as large as it fits, without a card unless you pick a style |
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
| | `bars` | the books you read, each a bar in its cover's colour across the days you read it. Tap a bar to open the book |
| | `covers` | the cover of the book you read most each day, with the day's reading time (`marks` false hides it) and a second book showing behind it. Tap a cover to open it |
| `battery` | `segments` | five bars, like a signal meter |
| `actions` | `dock` | icons only, in one row |
| | `chips` | pill buttons with icon and name |
| `highlight` | `card` | an index card with ruled lines |
| | `pull` | a pull quote with a large red quotation mark |
| `word` | `entry` | set like a dictionary entry, with a dot leader to the book |
| | `flash` | a flash card with the word alone; tap to turn it over (book and date), it turns back after 30 seconds, and a tap on the back opens the book |

**What counts as finished.** The numbers match My Books: books you own but
haven't downloaded count, archived ones and ones from another account don't. A
book's year is when you read it to the end, or when it was last open if you
marked it as finished or another app did.

<a id="paper-books"></a>
**Paper books.** Select a `goal`, then **Options** > **Paper books**, and tap
**+** for each book you finish on paper. They count in every `goal` and in the
finished books in `stats`, and start over each year. `mosaic` has no covers for
them, so it leaves them out. **-** takes back the last one. They are kept in
`.adds/nickelgrid/paper-books.txt`, one line a book, starting with the day you
finished it (`2027-01-15`). Change a day there if you added a book late; anything
after the day, such as the title, is yours to write.

**Total reading time** (`time`) is the one from Nickel's own Reading Stats.

**Reading history.** Nickel only keeps a running total of reading time per
book, not a daily log, so the mod keeps its own in
`.adds/nickelgrid/history.json`. It credits each book's
growth to the day you read it, when Home appears and when Nickel saves your
reading while a book is open (as the Kobo goes to sleep). `week`, `calendar`, `pace`, `streak` and `today` are built from
it, so they start empty when the mod is installed and fill in from then on.
Reading done while the mod isn't installed is credited to the day you last had
the book open. Reading in KOReader isn't counted, as it keeps its own log.

If you read in [Kobalt](https://github.com/nicoverbruggen/kobalt), the days it
has kept count too, including those from before NickelGrid was installed. Its
history is read from a copy, only while Kobalt has it closed, and never
changed. Reading in Kobalt that Nickel also knows about counts once.

It also keeps each book's time per day, for the calendar's `bars` and
`covers`. That starts with the version that added them: earlier days only have
a total, so they get the usual mark instead of a book. A small copy of each
cover is kept in `.adds/nickelgrid/covers`, so books you remove from the Kobo
still show theirs. The books and covers of a day are kept for 400 days, its
total for good. Books removed before 0.8.1 show their title.

**Where the actions come from.** The tab buttons emit the same signals as
Nickel's own tab bar, so they need no private Nickel functions. `sync`, `wifi`
and `sleep` call Nickel's own sync, airplane-mode and sleep functions; if a firmware update
renames them, the button stays but does nothing, and the log says so.
`collections` opens a collection the way Nickel's own tile does, or My Books if
that function is gone.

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
The mod looks up what it needs for this in Nickel when it starts, so it isn't
tied to a list of versions. If a version has changed too much, the widgets
still show, taps do nothing, and the log says why. Covers come from Nickel's
own thumbnails in `.kobo-images`.

Hold a book for Nickel's menu. **Remove**, then **Remove from Home**, takes the
book off the widgets as well as Nickel's own tiles, until you read it again. It
still counts in the stats and the calendar, and stays in lists of finished books.

Widget data comes from `.kobo/KoboReader.sqlite`, read through one short
read-only connection each time Home is shown. The look is black on white with
solid borders, so it stays readable over a wallpaper and refreshes cleanly on
e-ink. If a firmware builds Home differently, the mod logs it and leaves
Nickel's Home as is.

With `file=current-book` the wallpaper is the cover of the book you are reading,
or of the one you read last when none is in progress, and it changes with the
book. Covers are cropped a little to fill the screen; one with a very different
shape, such as a square one, is shown whole on its own average colour.

Nickel lists pictures and text files as books, even in hidden folders. So that
yours don't end up in My Books, the mod takes its own folder off that list and
adds it to `ExcludeSyncFolders` in `.kobo/Kobo/Kobo eReader.conf`, next to
anything already there. Pictures in other folders are still listed. Don't add
folders to that setting by hand on software 4: Nickel deletes the files it had
already listed from them.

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

## Look: accent colour, text and status bar
- **Accent** replaces Nickel's red (blue on a Tolino) everywhere: the active tab's line, label and
  icon, buttons and highlights in Nickel's own screens, and the mod's widgets.
  It works by swapping `#bf0000` (`#007dcb` on a Tolino) in Nickel's style sheets and named colours,
  and by recolouring small icons (up to 160 px). Book covers and
  photos are never touched. A colour Nickel worked out before the change may
  stay red until that screen is rebuilt, or after a restart.
- **Text size** scales headings, body text and captions in the mod's widgets, on
  top of Kobo's own text size setting, which the editor follows too.
  Nickel's own screens keep their size (use Nickel's own font settings there).
- **Font** changes the mod's widgets, JavaScript ones included. Nickel's own
  screens keep theirs.
- **Hidden status bar parts** are hidden on Home only; My Books, the reader and
  every other screen show the full status bar. On Home they keep their space for
  the clock, so the icons stay on the right, and hiding brightness or search also
  removes that shortcut there.

## KOReader and custom buttons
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

A cog sits first in the status bar, before brightness (or Wi-Fi, without a light), while Home is showing. Tap it to edit Home:

- **Free cells** show as dashed boxes. Nickel's own tiles get a dotted outline, and an empty dynamic tile says "Empty for now", so blank ones can still be found.
- **Tap a widget** to select it: a heavy outline, its size in cells and a corner handle. The bottom bar then holds **Style**, **Options** and **Remove**. Tap the widget again, or outside the grid, to deselect.
- **Move:** tap a free cell, or drag the widget. While dragging, only the target outline is redrawn.
- **Resize:** drag the corner handle, or tap the handle and then the cell for the new corner.
- **Add:** with nothing selected, tap a free cell (the widget goes there) or **Add** in the bar. The sheet shows each widget as it would look, with your own data, in groups: Reading, Library, Device, Nickel (Nickel's tiles that are not on any page) and Yours (JavaScript widgets, if there are any).
- **Pages:** swipe to change page. Swiping past the last one gives you a new page, and pages left empty are dropped when you finish. To move a widget to another page, select it, swipe (starting outside the widget, unless it's as wide as the page), then tap a free cell or **Place here**.
- **Style** shows the selected widget in all six looks, then its colour: none, the accent (marked **A**) or a palette colour, and whether it colours the marks or the whole card. **Options** shows its few choices as rows of buttons, switches, tick boxes, lists and steppers. **Advanced** opens the rest: alignment, font, text size and, for covers, how many.
- **Page** has arrows to go to another page, the bin to remove this one and **+** to add one. Tap **Page 1 of 3** between the arrows to move the page earlier or later, or to make it the default, which a house marks. It also sets this page's grid size (3 × 5, 4 × 6 or 4 × 8), the wallpaper and its strength (100, 80, 60 or 40%). **Advanced** has a switch to use the wallpaper only on this page, and whether wallpapers run under the status bar, both bars, or neither, and **Reset**, which takes every page and the wallpaper away and goes back to Nickel's Home once you confirm. The layout is kept as `home-old.json`, and Look stays as it is. Apart from a page's own wallpaper, which is saved with the layout, these apply straight away by editing `config`. The thumbnails are none, the current book's cover, images in `.adds/nickelgrid/`, and the current picture if it lives elsewhere. The folder tile opens a browser for the whole Kobo storage: folders first, then pictures (PNG, JPEG, GIF, BMP), twelve to a page, with a back arrow to go up. Hidden folders (starting with a dot) are skipped, except the mod's own `.adds/nickelgrid/`, which is pinned first as "Home screen" so every picture there can be picked even when the row only has room for three. The browser opens in the folder of the current wallpaper. Picking a picture outside the mod's folder saves its full path, for example `file=/mnt/onboard/Pictures/dawn.png`. Changing the grid size scales every widget to the new grid; one that no longer fits moves to the nearest free space, shrinking if it must, and is only dropped when nothing is left (Undo brings it back).
- **Look** (with nothing selected) sets the text size, the font, the accent colour and which status bar parts show. The accent has fifteen colours plus a **#** swatch that opens Nickel's keyboard for any `#rrggbb` (the `#` can be left out). Each applies straight away, everywhere. Ticked status bar parts are shown.
- **Typing:** a label's text and the heading of shelf, highlight, week, collections, word, author, quote and similar widgets are fields under **Options**. Tapping one opens Nickel's own text dialog and keyboard (the same ones Nickel uses for renaming, with its accents and symbol pages); **Save** or **Go** keeps the text, **Cancel** leaves it. For headings, the switch beside the field turns the heading off (on again brings back the automatic one), and saving an empty field goes back to the widget's own. If a firmware lacks Nickel's dialog, the sheet falls back to a simple keyboard of its own.
- **Undo** steps back through layout changes, on every page. **Done**, or the cog again, saves.

Saving writes `home.json` (one widget per line) and sets `style=custom` in `config`; comments in `config` are kept. Leaving with nothing changed writes nothing. Editing from the classic style starts from Nickel's own tiles on the grid, and leaving without changes puts Nickel's Home back exactly as Nickel built it.

Not yet: a way to discard every change at once (use Undo).

