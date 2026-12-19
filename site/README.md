# The NickelGrid website

A static site: `index.html` (what the mod is) and `install.html` (the
installer). No build step, no external requests; host the folder as it is,
for example with GitHub Pages.

## The installer

In Chrome or Edge on a computer, `install.js` uses the File System Access API
(`showDirectoryPicker`) on the Kobo's drive:

- **Checks** `.kobo/version` for the model, the Kobo software version (6.x
  only, with a warning for versions not in `tested_firmware`) and a colour
  screen; whether a `Kobo.tgz` is already waiting in `.kobo` (ours: just eject;
  another one: eject and let it install first); and the mod's state in
  `.adds/nickelgrid` (installed version, `disable`, `safe-mode`,
  `uninstall-now`).
- **Install / Update** downloads `files/Kobo.tgz`, checks its size and SHA-256
  against `files/manifest.json`, writes it to `.kobo/Kobo.tgz` and records the
  version in `.adds/nickelgrid/installed-version`. On a first install it can
  write a `config` that starts with the widget grid (`[layout] style=custom`;
  the mod then writes its starting `home.json`) and copy a picture as the
  wallpaper. An existing `config` is only changed for the wallpaper line.
- **Turn off / on** creates or deletes `disable`. Turning on also clears
  safe mode (`safe-mode`, `.safe-mode-build`, `.starts`).
- **Remove** writes `uninstall-now` (NickelHook removes the mod at the next
  start), deletes our own package if it is still waiting in `.kobo`, and can
  delete everything else in `.adds/nickelgrid`.

Other browsers get the manual steps and a link to `files/Kobo.tgz`.

## Releasing

```
wsl -d Ubuntu-24.04 -u root --cd . -- bash site/release.sh 0.1.0
```

builds with that version, checks the package holds only
`imageformats/libnickelgrid.so`, and writes `files/Kobo.tgz` and
`files/manifest.json`. Add Kobo software versions a release was checked on to
`TESTED_FIRMWARE` in `release.sh`. `--no-build` packages the existing
`dist/Kobo.tgz`.

## Trying it locally

The File System Access API needs a secure context; `localhost` counts:

```
python -m http.server 8000 --directory site
```

then open <http://localhost:8000/install.html> in Chrome or Edge.
