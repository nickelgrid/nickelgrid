# Writing your own widgets

A widget is a folder with two files. Put it in `.adds/nickelgrid/widgets/` on
your Kobo and it shows up in the editor's Add sheet under **Yours**. No
rebuilding, no reinstalling.

```
.adds/nickelgrid/widgets/moon/
  widget.json   what it's called, its size and its options
  widget.js     draws it
```

The folder name (letters, digits, `-` and `_`) becomes the widget's type,
`user:moon`. Three examples to copy are in [examples/widgets](../examples/widgets):
a moon phase, a countdown, and the book you're reading.

NickelGrid notices new and changed widgets within a few seconds of Home
showing again, so you can edit a script over USB, eject, and look.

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
| `refresh` | `minute` or `hour` to redraw on the clock while Home shows. Otherwise it redraws when Home is shown. |
| `data` | Extra data to load: `books` (recent; or `books:reading`, `books:unread`, `books:finished`, `books:new`), `highlight`, `word`. |
| `variants` | Ways to draw it, offered in the Style sheet. The first is the default. Your script reads `g.variant`. |
| `options` | Choices offered in the Options sheet, passed to your script. |
| `script` | The script's file name, if not `widget.js`. |

### Options

Each option has a `key`, a `type` and a `default`. The key can't be one the
layout uses (`type`, `x`, `y`, `w`, `h`, `style`, `variant`, `radius`,
`border`, `color`, `color_on`).

| Type | Extra keys | Shown as |
|---|---|---|
| `choice` | `choices`: `[{ "value": "north", "label": "North" }, …]` | A row of buttons |
| `bool` | `labels`: `["On label", "Off label"]` | Two buttons |
| `number` | `min`, `max`, `step`, `format` (like `"%1 days"`) | A stepper |
| `text` | `placeholder` | A text field with Nickel's keyboard |

A `text` option with the key `title` also gets a **None** button.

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
| `g.tap(x, y, w, h, action)` | Makes an area tappable. A book opens it (holding shows its menu); otherwise a button action: `books`, `discover`, `notebooks`, `activity`, `more`, `sync`, `wifi`, `sleep`, `koreader`. |
| `g.measure(text, opts)` | The width of text, in pixels. |
| `g.lineHeight(opts)` | The height of a line of text. |

Shapes take `fill`, `stroke` and `width` (2 by default). With neither `fill`
nor `stroke`, a shape is filled. Lines, arcs, rings and bars take `color`.
Anything takes `opacity`, 0 to 100.

Text options:

- `size`: `head` (the default), `body`, `small`, `title` (serif bold), or a
  pixel size. The named sizes follow the text size setting.
- `bold`, `serif`: true or false.
- `align`: `left`, `center` or `right`. `valign`: `top`, `middle` (the
  default) or `bottom`.
- `wrap: true` wraps onto as many lines as fit; `lines: 2` caps it. Text that
  doesn't fit ends in an ellipsis.
- `fit: true` shrinks the text until it fits.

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
`g.colour` whether the screen shows colour.

### Data

Always there:

```js
data.book      // the book you're reading, or null:
               // { id, title, author, percent, status, minutesLeft,
               //   chapterMinutesLeft, minutesSpent }
data.stats     // { finished, reading, library, minutesRead, streak,
               //   todayMinutes, finishedThisYear }
data.days      // the last 35 days, oldest first: [{ date: "2026-12-20", minutes }]
data.battery   // { level, charging }
```

With `data` in widget.json:

```js
data.books     // [{ id, title, author, percent, status }], up to 24
data.highlight // { text, book } or null, one a day
data.word      // { text, book } or null, a word you looked up, one a day
```

Books from the data work with `g.cover` and `g.tap`. For the time and date,
use JavaScript's own `new Date()`.

## What scripts can't do

Scripts run in Qt's JavaScript engine, which is part of Kobo's software.
They can't read or write files, use the network, or run programs. They only
draw.

Each `draw` gets 300 milliseconds, and up to 5,000 shapes. A script that
fails or runs too long shows a short message in its place, and the message
is also written to `error.log` in the widget's folder. The rest of Home
carries on. `console.log` goes to the Kobo's system log.

Keep in mind it's an e-ink screen: draw once, clearly, and use `refresh` only
when the widget shows the time.
