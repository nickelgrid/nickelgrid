# Translating NickelGrid

NickelGrid follows the language set on the Kobo. It comes in English and
Spanish. Everything else shows in English, with days and months in the Kobo's
language.

Each language is one text file. You can try yours on your own Kobo, with
nothing to build:

1. Copy [languages/en.json](../languages/en.json), and name it after your
   language: `de.json`, `fr.json`, or `pt_BR.json` for one region.
2. Translate the right side of each line, and leave the left side as it is.
   ```json
   "Up next": "Als Nächstes",
   "%1 left": "noch %1",
   ```
3. Put the file in `.adds/nickelgrid/languages/` on the Kobo, and eject. The
   words are read when Nickel starts, so restart the Kobo to see a change.

Lines you leave out show in English, so you can stop and share it at any
point. To fix a language NickelGrid already has, a file with only the lines
you want to change is enough.

To share it, open a pull request that adds the file to `languages/`, or attach
it to an [issue](https://github.com/nickelgrid/nickelgrid/issues).

## Good to know

- **`%1` and `%2`** stand for a number, a time or a title. Keep them, in
  whatever order your language needs.
- **`"Finished|book"`**: the part after the bar only says what the word is
  about. Here it is one book, while `"Finished"` is a list of them.
- **Plurals** have a line for each form your language uses: `one`, `few`,
  `many` and `other`, as
  [Unicode names them](https://www.unicode.org/cldr/charts/latest/supplemental/language_plural_rules.html).
  Polish, for example:
  ```json
  "%1 books": { "one": "1 książka", "few": "%1 książki", "many": "%1 książek" }
  ```
- **Dates** like `"dddd, d MMMM"` are patterns: `dddd` is the day's name, `d`
  its number, `MMMM` the month and `yyyy` the year. Other words go in single
  quotes. Spanish has `"dddd, d 'de' MMMM"`.
- **The clock in words** puts the hour in place of `%1`: `"half past %1"` is
  `"%1 y media"`. If your language counts towards the next hour, `%2` is the
  hour after it: `"halb %2"`.
- **Keep it short.** The buttons at the bottom of the editor and small widgets
  have little room.

If the file has a mistake in it, the words stay in English.
