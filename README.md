<p align="center">
  <img src="assets/social-preview.png" alt="NickelGrid: make your Kobo's Home yours. Shown on a Kobo Clara Colour: a clock, a reading goal, the current book, a week of reading, a tear-off calendar, stats and a shelf, over a William Morris wallpaper">
</p>

<p align="center">
  <a href="https://nickelgrid.github.io"><b>Install it from nickelgrid.github.io</b></a>
  &nbsp;·&nbsp;
  <a href="https://github.com/nickelgrid/nickelgrid/releases/latest">Latest release</a>
</p>

## A few ideas

<table>
  <tr>
    <td><img src="https://nickelgrid.github.io/img/home-bw.jpg" alt="A paper-style layout over a Van Gogh drawing, as a black-and-white Kobo shows it"></td>
    <td><img src="https://nickelgrid.github.io/img/home-morris.jpg" alt="A transparent picture of warblers, a flip clock, a quote and a shelf of covers over a floral wallpaper"></td>
    <td><img src="https://nickelgrid.github.io/img/home-minimal.jpg" alt="A minimal layout: a big clock, the current book, a word of the day, the battery and buttons"></td>
    <td><img src="https://nickelgrid.github.io/img/home-stats.jpg" alt="A stats layout: totals, a tally towards a goal, a finish date, two weeks of reading, a bookcase and a calendar"></td>
  </tr>
</table>

## What it does

- **Over twenty widgets:** your current book, reading goals and streaks, highlights, shelves, a clock, a calendar, stats and more.
- **Edit on the Kobo:** tap the cog in the status bar to add, move and resize widgets. No computer needed.
- **Six styles** for every widget, plus variants like a tear-off calendar or a flip clock.
- **Several pages** to swipe between.
- **Your own wallpaper,** running behind the status bar too.
- **Your colours:** swap Kobo's red accent for any colour, on colour Kobos.
- **In English and Spanish,** following the Kobo's language, and [easy to translate](docs/translating.md).
- **Your own widgets:** write one in JavaScript, drop its folder on the Kobo, and it shows up in the editor. [Nine are ready to use](examples/widgets): clocks, a streak pet, a window, a critter to look after.

## Will it work on my Kobo?

- **Works on** the Clara Colour, Libra Colour and Clara BW.
- **Needs** Kobo software 4.23 or later. Find yours in More, Settings, Device information.
- **Tested on** 6.1.286258. In an emulator only: 4.38.23852, 4.40.23081, 4.46.23852, 5.18.270971 and, on a Tolino Vision Color, 5.18.264769. Other versions are untested.
- **Incompatible** with other Home screen mods like NickelHome.

## Installing

The easiest way is the installer at **[nickelgrid.github.io](https://nickelgrid.github.io)**, in Chrome or Edge on a computer. It checks your Kobo, installs the mod, and can turn it off or remove it later.

By hand: download `KoboRoot.tgz` (software 4) or `Kobo.tgz` (5.18 and later) from the [latest release](https://github.com/nickelgrid/nickelgrid/releases/latest), copy it into the hidden `.kobo` folder on your Kobo, then eject. The Kobo installs it and restarts.

To remove it, run the installer again and choose Remove, or create an empty file named `uninstall-now` in `.adds/nickelgrid` and restart. If Home ever fails to start three times in a row, NickelGrid switches itself off and Kobo's own Home comes back.

## More

- [Configuring NickelGrid](docs/configuration.md): the files behind the editor, every widget and option.
- [Writing your own widgets](docs/widgets.md): a folder with a JSON file and a script, and examples to start from.
- [Translating NickelGrid](docs/translating.md): one text file, which you can try on your own Kobo.
- [Developing NickelGrid](docs/development.md): building, the emulator, and how it works.
- [The website and installer](https://github.com/nickelgrid/nickelgrid.github.io).

NickelGrid is MIT licensed and built on [NickelHook](https://github.com/pgaskin/NickelHook). It is not made by or affiliated with Rakuten Kobo. Wallpapers in the screenshots: William Morris, John James Audubon and Vincent van Gogh, public domain, from [The Met's Open Access collection](https://www.metmuseum.org/hubs/open-access).
