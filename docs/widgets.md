# Writing your own widgets

A widget is a folder with two files. Put it in `.adds/nickelgrid/widgets/` on
your Kobo and it shows up in the editor's Add sheet under **Yours**. No
rebuilding, no reinstalling.

```
.adds/nickelgrid/widgets/moon/
  widget.json   what it's called, its size and its options
  widget.js     draws it
```

A folder of several widgets works too, such as an unzipped pack:
`.adds/nickelgrid/widgets/pets/critter/`.

The folder name (letters, digits, `-` and `_`) becomes the widget's type,
`user:moon`. There are nine to use or copy in [examples/widgets](../examples/widgets).
Start with the short ones: `moon`, `countdown` and `reading-now`.

| Folder | Is |
|---|---|
| `moon`, `countdown`, `reading-now` | A moon phase, a countdown, and the book you're reading |
| `cute-clock` | A cat lying on the time, a snail that crosses the hour, a sleepy sun and moon |
| `book-clock` | A library date stamp, a page that fills in, a ribbon down the day |
| `bold-clock` | A number too big for its box, a ransom note, blackletter pixels |
| `streak-pet` | A pixel pet that grows with your reading streak |
| `window` | A view that follows the time of day, the season and the moon |
| `critter` | Blot, an ink drop you feed by reading |

NickelGrid notices new and changed widgets within a few seconds of Home
showing again, so you can edit a script over USB, eject, and look.

## Why JavaScript?

The built-in widgets are C++, compiled into the mod. That suits them: they show
as soon as Home does, and can read anything in Kobo's library, where a script
only gets the data listed below. But changing one means setting up a
cross-compiler, rebuilding the mod and installing it again.

A script is only text. You can write one in any editor, copy it over and share
the folder. It's safer too: a script with a mistake, an endless loop or too much
memory in use is stopped and shows an error in its own card, while a bug in C++
could take Nickel down with it.

The price is a slower start. The engine takes a moment to load after a restart,
so scripts start once Home is up. That's why the built-in widgets aren't written
this way: a Home without scripts never loads the engine.

## widget.json

```json
{
  "name": "Countdown",
  "size": [2, 1],
  "style": "card",
  "refresh": "hour",
  "data": ["books"],
  "variants": [
    { "value": "", "label": "Number" },
    { "value": "sentence", "label": "Sentence" }
  ],
  "options": [
    { "key": "event", "type": "text", "placeholder": "What's coming", "default": "Holidays" },
    { "key": "date", "type": "text", "placeholder": "Date, like 2026-12-24", "default": "2026-12-24" }
  ]
}
```

Everything but `name` is optional.

| Key | Meaning |
|---|---|
| `name` | Shown in the Add sheet, up to 24 characters. |
| `size` | `[columns, rows]` it's added at. People can resize it, so draw for any size. |
| `style` | The default look: `card`, `bare`, `inverted`, `outline`, `paper` or `badge`. |
| `refresh` | `minute` or `hour` to redraw on the clock while Home shows. Otherwise it redraws when Home is shown. Set it if your widget shows the time. |
| `data` | Extra data to load, listed under [Data](#data). |
| `align` | `true` offers **Align** under Advanced. Text you draw without an `align` then follows it. |
| `variants` | Ways to draw it, offered in the Style sheet. The first is the default. Your script reads `g.variant`. |
| `options` | Choices offered in the Options sheet, passed to your script. |
| `script` | The script's file name, if not `widget.js`. |

### Options

Each option has a `key`, a `type` and a `default`. The key can't be one the
layout uses (`type`, `x`, `y`, `w`, `h`, `style`, `variant`, `radius`,
`border`, `color`, `color_on`). Add a `label` to name its row; otherwise the
key is used, so `hemisphere` shows as "Hemisphere".

| Type | Extra keys | Shown as |
|---|---|---|
| `choice` | `choices`: `[{ "value": "north", "label": "North" }, …]` | A row of buttons, or a drop-down list if they don't fit |
| `bool` | `labels`: `["On label", "Off label"]` | A switch, named by its `label` or else the on label |
| `number` | `min`, `max`, `step`, `format` (like `"%1 days"`) | A stepper |
| `text` | `placeholder` | A text field with Nickel's keyboard |
| `books` | none | A list to pick from: recent, reading, new, unread, finished, or one of your collections |

A `text` option with the key `title` also gets a switch
to turn the heading off.

A widget can have one `books` option, and it needs no `key`:

```json
"options": [{ "type": "books", "default": "unread" }]
```

`data.books` then holds the books picked there. With a collection, a second row
narrows it to unread, reading or finished books. Your script can read the choice
from `options.source`, `options.collection` (the name) and `options.status`, so
those three keys are taken. `default` is `recent`, `reading`, `new`, `unread` or
`finished`.

### Advanced

A widget that draws text also gets **Font** under Advanced, and **Text size**
if it uses the named sizes. You don't have to do anything for those: measure
with `g.lineHeight` and `g.measure` instead of assuming a height, and your
layout follows. An option of your own with the key `font`, `text_size` or
`align` takes that row's place.

## widget.js

Define a `draw` function. NickelGrid calls it with the canvas, the data and
the options:

```js
function draw(g, data, options) {
  var h = g.heading('Today');
  g.text(0, h, g.width, g.height - h, data.stats.todayMinutes + ' min',
         { size: 64, bold: true, color: 'mark', fit: true });
}
```

The canvas is the space inside the widget's frame, `g.width` by `g.height`
pixels, with 0, 0 at its top left. Drawing is recorded and painted after
`draw` returns, in the order you drew.

### Drawing

| Call | Draws |
|---|---|
| `g.text(x, y, w, h, text, opts)` | Text in a box. |
| `g.heading(text)` | A heading at the top, like the built-in widgets. Returns its height. |
| `g.rect(x, y, w, h, opts)` | A rectangle. `radius` rounds it. |
| `g.circle(cx, cy, r, opts)` | A circle. |
| `g.line(x1, y1, x2, y2, opts)` | A line. |
| `g.path(points, opts)` | Lines through `[[x, y], …]`. `closed: true` joins the ends. |
| `g.arc(cx, cy, r, start, sweep, opts)` | An arc. Degrees, clockwise from the top. |
| `g.ring(cx, cy, r, percent, opts)` | A progress ring, like the goal widget. |
| `g.bar(x, y, w, h, percent, opts)` | A progress bar, like the current-read widget. |
| `g.cover(x, y, w, h, book)` | A book's cover, from the data. |
| `g.image(x, y, w, h, file, opts)` | An image from the widget's folder. `mode`: `fit`, `fill`, `stretch` or `center`. |
| `g.pixels(x, y, w, h, rows, palette, opts)` | Pixel art, below. |
| `g.tap(x, y, w, h, action)` | Makes an area tappable. A book opens it (holding shows its menu); otherwise a button action: `books`, `discover`, `notebooks`, `activity`, `more`, `sync`, `wifi`, `sleep`, `koreader`, or `do:` and a name to call your own `tap`, below. |
| `g.measure(text, opts)` | The width of text, in pixels. |
| `g.lineHeight(opts)` | The height of a line of text. |

Shapes take `fill`, `stroke` and `width` (2 by default). With neither `fill`
nor `stroke`, a shape is filled. Lines, arcs, rings and bars take `color`.
Anything takes `opacity`, 0 to 100. Text, rectangles, images and pixel art
take `rotate`, in degrees about the middle of the box.

Text options:

- `size`: `head` (the default), `body`, `small`, `title` (serif bold), or a
  pixel size. The named sizes follow the text size setting and Kobo's own.
- `bold`, `serif`: true or false.
- `align`: `left`, `center` or `right`. `valign`: `top`, `middle` (the
  default) or `bottom`.
- `wrap: true` wraps onto as many lines as fit; `lines: 2` caps it. Text that
  doesn't fit ends in an ellipsis.
- `fit: true` shrinks the text until it fits.

### Pixel art

`g.pixels` takes rows of characters and a colour for each one. Characters
without a colour are see-through:

```js
g.pixels(0, 0, g.width, g.height,
         ['.##.##.', '#rr#rr#', '#rrrrr#', '.#rrr#.', '..#r#..', '...#...'],
         { '#': 'fg', r: '#c8443c' });
```

It's drawn as large as fits in whole, square pixels, in the middle of the box
or where `align` and `valign` say. It returns where it went, as
`{ x, y, w, h, cell }`. Art can be up to 256 by 256.

### Colours

Use roles, so your widget works in every style, including Dark:

| Colour | Is |
|---|---|
| `fg` | Text and lines. The default. White on dark cards. |
| `bg` | The card's fill. |
| `mark` | Highlights: big numbers, rings, bars. Takes the widget's colour when one is set. |
| `muted` | Halfway between `fg` and `bg`, for secondary text and shading. |
| `accent` | The accent colour. |
| `none` | Nothing. |

Palette names (`blue`, `teal`, …) and `#rrggbb` work too. On black-and-white
Kobos colours show as greys.

`g.variant`, `g.style` and `g.dark` say how the widget is being drawn, and
`g.colour` whether the screen shows colour. `g.clock24` is true when the Kobo
uses a 24-hour clock. `g.align` is `left`, `center` or `right`.

### Language

`g.language` is the language NickelGrid shows, such as `en` or `es`.
`g.date(date, format)` writes a date in it, from a `Date` or a day in the data:

```js
g.date(new Date(), 'dddd, d MMMM')  // "Monday, 28 December", "Lunes, 28 de diciembre"
g.date(data.book.added, 'd MMM')    // "4 Dec"
```

`d`, `M` and `yyyy` are numbers, `ddd` and `MMM` short names, `dddd` and `MMMM`
whole ones. `d MMMM`, `dddd, d MMMM`, `dddd, d MMMM yyyy` and `MMMM yyyy` also
take each language's own wording, like the "de" above.

### Data

Always there:

```js
data.book      // the book you're reading, or null:
               // { id, title, author, percent, status, added, lastRead,
               //   finished, minutesLeft, chapterMinutesLeft, minutesSpent }
data.stats     // { finished, reading, library, minutesRead, streak,
               //   todayMinutes, finishedThisYear }
data.days      // the last 35 days, oldest first: [{ date: "2026-12-20", minutes }]
data.battery   // { level, charging }
```

Every book has `id`, `title`, `author`, `percent`, `status` (`unread`,
`reading` or `finished`) and the days it was `added`, `lastRead` and `finished`,
like `"2026-12-20"`, or null when that isn't known.

Ask for the rest with `data` in widget.json, such as `"data": ["books:new", "chapter"]`.
Only what you ask for is loaded.

| Ask for | You get |
|---|---|
| `books` | `data.books`: up to 24 books, the last read first. Or `books:reading`, `books:unread`, `books:new`, `books:finished`, `books:year` (finished this year) or `books:forgotten` (not opened for a month). To let people choose, use the `books` option above instead |
| `upnext` | `data.upnext`: the books to read next, as in the Up next widget. With a `books` option set to a collection, that collection is the queue |
| `series` | `data.series`: `{ name, number, book }`, the next book in the series you read last. `book` is null when there isn't one, and `data.series` when you aren't reading a series |
| `chapter` | `data.chapter`: `{ title, number, count, percent, minutesLeft, starts }` for the current book, or null. `starts` is where each chapter begins, from 0 to 100 |
| `description` | `data.description`: the current book's description as plain text, or `""` |
| `collections` | `data.collections`: `[{ name, count }]`, the last used first |
| `highlight` | `data.highlight`: `{ text, book }` or null, a new one each day. Or `highlight:latest`, `highlight:random` |
| `word` | `data.word`: `{ text, book, date }` or null, a word you looked up, a new one each day. Or `word:latest`, `word:random` |
| `days:90` | More days in `data.days`, up to 400 |
| `history` | `data.history`: the books read on each of the last 35 days, `[{ date, books: [{ book, minutes }] }]`, oldest first and without the days you didn't read. `history:90` goes further back, up to 400 |

Books from the data work with `g.cover` and `g.tap`. For the time and date,
use JavaScript's own `new Date()`.

## Remembering things, and taps

`draw` gets a fourth argument, `state`: an object that's kept between draws
and restarts. Change it and it's saved. Define `tap` to handle taps on areas
marked `do:`:

```js
function draw(g, data, options, state) {
  g.text(0, 0, g.width, g.height, state.count || 0, { size: 80, align: 'center' });
  g.tap(0, 0, g.width, g.height, 'do:add');
}

function tap(name, state, data, options) {
  if (name === 'add') state.count = (state.count || 0) + 1;
}
```

After a tap the widget draws again. Every copy of it on Home shares one state,
saved as `state.json` in its folder (16 KB at most). Delete that file to start
over.

For things that change with time, save when they last happened and work out
the rest from the clock in `draw`. `critter` does this: nothing runs while the
Kobo sleeps, so it costs no battery.

## What scripts can't do

Scripts run in QuickJS, which is built into the mod, on every version of Kobo's
software. They share one engine with 48 MB of memory. They can't read or write files (besides their state), use the network, or run
programs.

Each `draw` or `tap` gets 800 milliseconds, and up to 5,000 shapes. A script that
fails or runs too long shows a short message in its place, and the message
is also written to `error.log` in the widget's folder. The rest of Home
carries on. `console.log` goes to the Kobo's system log.

Coming back to Home doesn't always run `draw` again: the last drawing is kept
while the data, options and `state` are the same. A `minute` widget is still
drawn again each minute, and an `hour` widget after ten minutes. Without
`refresh`, a script that uses `Date` is drawn again after a minute, and one
that uses `Math.random` every time.

After a restart, Home shows a picture of the widget's last drawing until the
JavaScript engine is ready. `minute` widgets, and scripts without `refresh`
that use `Date` or `Math.random`, stay blank instead, since an old picture
would be wrong.

If your widget draws pixel by pixel, build each row as a plain array of
numbers and turn it into text with `String.fromCharCode.apply(null, row)`.
That is much faster than joining characters. Don't use a `Uint8Array` there: a
bug in this version of Qt gives you empty text.

Keep in mind it's an e-ink screen: draw once, clearly, and use `refresh` only
when the widget shows the time.
