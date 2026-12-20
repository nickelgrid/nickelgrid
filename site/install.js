// The NickelGrid installer.
//
// Chrome and Edge can write to a drive the user picks (the File System Access
// API), so the whole install happens here: check the Kobo, copy the mod to
// .kobo/Kobo.tgz (Kobo software 6 installs it under /usr/local/Kobo and
// restarts), and write a starting config to .adds/nickelgrid. Other
// browsers get the file and instructions to copy it by hand.
//
// The mod itself reads these files in .adds/nickelgrid (see src/safety.cc):
//   uninstall-now   NickelHook removes the mod at the next start
//   disable         the mod stays installed but off
//   safe-mode       written by the mod when Home failed to start 3 times
//   .starts, .safe-mode-build   its crash counter and the build it stopped
// The payload and its checksum come from files/manifest.json, written by
// site/release.sh, so everything is served from this site (no CORS).

'use strict';

const MOD_DIR = ['.adds', 'nickelgrid'];
const PACKAGE = ['.kobo', 'Kobo.tgz'];

// The last part of the hardware id in .kobo/version, and the model it is.
const MODELS = {
  '310': 'Kobo Touch A/B', '320': 'Kobo Touch C', '330': 'Kobo Glo', '340': 'Kobo Mini',
  '350': 'Kobo Aura HD', '360': 'Kobo Aura', '370': 'Kobo Aura H2O', '371': 'Kobo Glo HD',
  '372': 'Kobo Touch 2.0', '373': 'Kobo Aura ONE', '374': 'Kobo Aura H2O Edition 2',
  '375': 'Kobo Aura Edition 2', '376': 'Kobo Clara HD', '377': 'Kobo Forma',
  '378': 'Kobo Aura H2O Edition 2', '379': 'Kobo Aura Edition 2', '380': 'Kobo Forma',
  '381': 'Kobo Aura ONE Limited Edition', '382': 'Kobo Nia', '383': 'Kobo Sage',
  '384': 'Kobo Libra H2O', '386': 'Kobo Clara 2E', '387': 'Kobo Elipsa', '388': 'Kobo Libra 2',
  '389': 'Kobo Elipsa 2E', '390': 'Kobo Libra Colour', '391': 'Kobo Clara BW',
  '393': 'Kobo Clara Colour', '395': 'Kobo Clara BW',
};
const COLOUR_MODELS = new Set(['390', '393']);

const state = {
  manifest: null,  // files/manifest.json
  root: null,      // the Kobo's drive
  kobo: null,      // what inspect() found
  wallpaper: null, // a File, when the user picked one
};

const $ = (id) => document.getElementById(id);

// --- steps

const STEPS = ['ready', 'connect', 'device', 'working', 'done', 'manual'];
const STEPPER = ['ready', 'connect', 'device', 'working', 'done'];

function show(step) {
  for (const s of STEPS) $('step-' + s).hidden = s !== step;
  const at = STEPPER.indexOf(step);
  $('stepper').hidden = at < 0;
  for (const li of $('stepper').children) {
    const i = STEPPER.indexOf(li.dataset.step);
    li.className = i < at ? 'done' : i === at ? 'now' : '';
  }
  window.scrollTo({ top: 0, behavior: 'smooth' });
}

function setError(id, message) {
  const el = $(id);
  el.textContent = message || '';
  el.hidden = !message;
}

// --- files on the Kobo

async function dirAt(root, parts, create) {
  let dir = root;
  for (const part of parts) dir = await dir.getDirectoryHandle(part, { create });
  return dir;
}

// The file at path, or null when it (or a folder on the way) is missing.
async function fileAt(root, path) {
  try {
    const dir = await dirAt(root, path.slice(0, -1), false);
    const handle = await dir.getFileHandle(path[path.length - 1]);
    return await handle.getFile();
  } catch (e) {
    if (e.name === 'NotFoundError' || e.name === 'TypeMismatchError') return null;
    throw e;
  }
}

async function readText(root, path) {
  const f = await fileAt(root, path);
  return f ? await f.text() : null;
}

async function exists(root, path) {
  try {
    const dir = await dirAt(root, path.slice(0, -1), false);
    const name = path[path.length - 1];
    for await (const key of dir.keys()) if (key === name) return true;
    return false;
  } catch (e) {
    if (e.name === 'NotFoundError') return false;
    throw e;
  }
}

// Writes data (a string, Blob or ArrayBuffer) to path, making folders as
// needed. The browser writes a temporary file and swaps it in on close, so a
// failed write leaves the old file as it was.
async function writeFile(root, path, data) {
  const dir = await dirAt(root, path.slice(0, -1), true);
  const handle = await dir.getFileHandle(path[path.length - 1], { create: true });
  const out = await handle.createWritable();
  try {
    await out.write(data);
    await out.close();
  } catch (e) {
    await out.abort().catch(() => {});
    throw e;
  }
}

async function removeFile(root, path) {
  try {
    const dir = await dirAt(root, path.slice(0, -1), false);
    await dir.removeEntry(path[path.length - 1]);
  } catch (e) {
    if (e.name !== 'NotFoundError') throw e;
  }
}

// Removes a folder's contents one by one: removeEntry's recursive option can
// fail on the Kobo's FAT drive. keep: names to leave in place.
async function clearDir(dir, keep = []) {
  const names = [];
  for await (const [name] of dir.entries()) if (!keep.includes(name)) names.push(name);
  for (const name of names) {
    let sub = null;
    try { sub = await dir.getDirectoryHandle(name); } catch { /* a file */ }
    if (sub) await clearDir(sub);
    await dir.removeEntry(name);
  }
}

async function sha256(buffer) {
  const digest = await crypto.subtle.digest('SHA-256', buffer);
  return [...new Uint8Array(digest)].map((b) => b.toString(16).padStart(2, '0')).join('');
}

// --- the mod's config (an ini file without an extension)

// Sets key=value in [section] of an ini text, adding either when missing.
function iniSet(text, section, key, value) {
  const lines = text ? text.replace(/\r\n/g, '\n').split('\n') : [];
  let start = -1;
  for (let i = 0; i < lines.length; i++) {
    if (lines[i].trim().toLowerCase() === `[${section}]`) { start = i; break; }
  }
  if (start < 0) {
    while (lines.length && lines[lines.length - 1].trim() === '') lines.pop();
    if (lines.length) lines.push('');
    lines.push(`[${section}]`, `${key}=${value}`, '');
    return lines.join('\n');
  }
  let end = lines.length;
  for (let i = start + 1; i < lines.length; i++) {
    if (/^\s*\[/.test(lines[i])) { end = i; break; }
  }
  for (let i = start + 1; i < end; i++) {
    const m = lines[i].match(/^\s*([^=;#\s]+)\s*=/);
    if (m && m[1].toLowerCase() === key) {
      lines[i] = `${key}=${value}`;
      return lines.join('\n');
    }
  }
  let at = end;
  while (at > start + 1 && lines[at - 1].trim() === '') at--;
  lines.splice(at, 0, `${key}=${value}`);
  return lines.join('\n');
}

// --- the Kobo

function parseVersion(text) {
  const f = text.trim().split(',');
  if (f.length < 6) return null;
  const id = f[5].trim().slice(-3);
  return {
    firmware: f[2].trim(),
    major: parseInt(f[2], 10),
    model: MODELS[id] || 'An unknown Kobo',
    colour: COLOUR_MODELS.has(id),
  };
}

async function inspect(root) {
  const version = await readText(root, ['.kobo', 'version']);
  if (version === null) return { error: 'notkobo' };
  const v = parseVersion(version);
  if (!v) return { error: 'notkobo' };

  const k = { ...v };
  k.modFolder = await exists(root, MOD_DIR);
  k.installedVersion = (await readText(root, [...MOD_DIR, 'installed-version']))?.trim() || null;
  k.disabled = await exists(root, [...MOD_DIR, 'disable']);
  k.safeMode = await readText(root, [...MOD_DIR, 'safe-mode']);
  k.removing = await exists(root, [...MOD_DIR, 'uninstall-now']);
  k.hasConfig = await exists(root, [...MOD_DIR, 'config']);

  // A package already waiting in .kobo: ours (just eject), or someone else's.
  const pending = await fileAt(root, PACKAGE);
  k.pending = null;
  if (pending) {
    const same = state.manifest && pending.size === state.manifest.size
      && await sha256(await pending.arrayBuffer()) === state.manifest.sha256;
    k.pending = same ? 'ours' : 'other';
  }
  return k;
}

// --- rendering what we found

const ICONS = {
  good: '<svg viewBox="0 0 26 26" aria-hidden="true" fill="none" stroke="#1f6b3a" stroke-width="2.2"><circle cx="13" cy="13" r="11"/><path d="M8 13.5l3.5 3.5L18.5 9.5"/></svg>',
  warn: '<svg viewBox="0 0 26 26" aria-hidden="true" fill="none" stroke="#b77900" stroke-width="2.2"><path d="M13 3l11 20H2z"/><path d="M13 10v6M13 19.5v.5"/></svg>',
  bad: '<svg viewBox="0 0 26 26" aria-hidden="true" fill="none" stroke="#a3140f" stroke-width="2.2"><circle cx="13" cy="13" r="11"/><path d="M9 9l8 8M17 9l-8 8"/></svg>',
};

function status(kind, title, text) {
  const box = document.createElement('div');
  box.className = 'status ' + kind;
  box.innerHTML = ICONS[kind];
  const p = document.createElement('p');
  const strong = document.createElement('strong');
  strong.textContent = title;
  p.append(strong);
  if (text) p.append(document.createTextNode(text));
  box.append(p);
  return box;
}

function renderDevice() {
  const k = state.kobo;
  const m = state.manifest;
  $('fact-model').textContent = k.model + (k.colour ? ' (colour screen)' : '');
  $('fact-firmware').textContent = k.firmware;
  $('fact-mod').textContent = k.removing ? 'Being removed at the next restart'
    : k.installedVersion ? `Version ${k.installedVersion}${k.disabled || k.safeMode ? ', turned off' : ''}`
    : k.modFolder ? 'Set up before' : 'Not installed';

  const box = $('device-status');
  box.replaceChildren();
  let canInstall = true;

  if (k.major < 6 || Number.isNaN(k.major)) {
    canInstall = false;
    box.append(status('bad', `This Kobo's software is too old.`,
      ` NickelGrid needs Kobo software 6. Update the Kobo first (More, Settings, Device information), then come back. Some older Kobos can't go past version 4 or 5, and can't run it.`));
  } else if (m && !m.tested_firmware.includes(k.firmware)) {
    box.append(status('warn', `Not tested on ${k.firmware} yet.`,
      ` It may work, but some parts could be missing if Kobo changed Home in this version. Opening books from widgets and the book menu stay off until it has been checked. If Home fails to start, the mod switches itself off.`));
  } else if (m) {
    box.append(status('good', `Ready for this Kobo.`, ` Tested on Kobo software ${k.firmware}. Kobo software 6 is still in beta, so keep a backup of your books.`));
  }

  if (k.pending === 'ours') {
    canInstall = false;
    box.append(status('good', 'NickelGrid is copied and waiting.',
      ' Eject the Kobo and unplug it to finish: it installs the mod and restarts.'));
  } else if (k.pending === 'other') {
    canInstall = false;
    box.append(status('warn', 'Another add-on is waiting to be installed.',
      ' There is already a Kobo.tgz in the .kobo folder. Eject the Kobo, let it install that and restart, then connect it again.'));
  }

  if (k.safeMode) {
    box.append(status('bad', 'NickelGrid switched itself off.',
      ' Home failed to start three times in a row, so the mod turned itself off to keep the Kobo usable. Installing this version, or turning it back on below, tries again.'));
  } else if (k.disabled) {
    box.append(status('warn', 'NickelGrid is turned off.', ' It stays off until you turn it back on below.'));
  }
  if (k.removing) {
    box.append(status('warn', 'NickelGrid is set to be removed.',
      ' Restart the Kobo to finish removing it, or install it again to keep it.'));
  }

  const update = !!k.installedVersion;
  $('install').textContent = update ? (m && k.installedVersion === m.version ? 'Install again' : 'Update') : 'Install';
  $('install').disabled = !canInstall || !m;
  $('start-choice').hidden = k.hasConfig || !canInstall;
  $('install-options').querySelectorAll('fieldset').forEach((f) => { if (f.id !== 'start-choice') f.hidden = !canInstall; });

  const off = k.disabled || !!k.safeMode;
  $('manage').hidden = !k.modFolder || k.removing;
  $('toggle-title').textContent = off ? 'Turn it back on' : 'Turn it off for now';
  $('toggle-text').textContent = off
    ? 'Your Home comes back after a restart, with your layout and settings.'
    : "Kobo's own Home comes back after a restart. Your layout and settings stay as they are.";
  $('toggle').textContent = off ? 'Turn on' : 'Turn off';
  $('remove-confirm').hidden = true;
  setError('device-error', '');
}

// --- actions

function progress() {
  const list = $('progress');
  list.replaceChildren();
  return (text) => {
    for (const li of list.querySelectorAll('li.run')) li.className = 'ok';
    const li = document.createElement('li');
    li.className = 'run';
    li.textContent = text;
    list.append(li);
    return li;
  };
}

function finishProgress(failed) {
  for (const li of $('progress').querySelectorAll('li.run')) li.className = failed ? 'fail' : 'ok';
}

function done(title, steps) {
  $('done-title').textContent = title;
  const list = $('done-steps');
  list.replaceChildren();
  for (const [strong, text] of steps) {
    const li = document.createElement('li');
    const s = document.createElement('strong');
    s.textContent = strong;
    const t = document.createElement('span');
    t.textContent = text;
    li.append(s, t);
    list.append(li);
  }
  show('done');
}

const RESTART = [
  ['Eject the Kobo', 'Eject its drive in your file manager, then unplug the cable.'],
  ['Restart it', 'Hold the power button, choose Power off, then turn it back on.'],
];

// Runs work() on the working step; shows what failed, and a way back.
async function run(title, work) {
  $('working-title').textContent = title;
  setError('working-error', '');
  $('working-back').hidden = true;
  show('working');
  const step = progress();
  try {
    await work(step);
    finishProgress(false);
    return true;
  } catch (e) {
    finishProgress(true);
    console.error(e);
    setError('working-error', explain(e));
    $('working-back').hidden = false;
    return false;
  }
}

function explain(e) {
  if (e && e.name === 'NotAllowedError')
    return "The browser wasn't allowed to change the Kobo's drive. Go back, choose the drive again and allow changes.";
  if (e && e.name === 'NotFoundError')
    return 'The Kobo seems to have been disconnected. Connect it again and choose its drive.';
  if (e && e.name === 'QuotaExceededError')
    return "The Kobo's drive is full. Make some room on it and try again.";
  return (e && e.message) || 'Something went wrong while writing to the Kobo.';
}

async function install() {
  const k = state.kobo;
  const m = state.manifest;
  const root = state.root;
  const update = !!k.installedVersion;
  const start = document.querySelector('input[name="start"]:checked')?.value || 'custom';
  const wallpaper = state.wallpaper;

  const ok = await run(update ? 'Updating' : 'Installing', async (step) => {
    step(`Downloading NickelGrid ${m.version}…`);
    const res = await fetch('files/' + encodeURIComponent(m.file), { cache: 'no-cache' });
    if (!res.ok) throw new Error(`Couldn't download the mod (error ${res.status}). Reload the page and try again.`);
    const payload = await res.arrayBuffer();
    if (payload.byteLength !== m.size || await sha256(payload) !== m.sha256)
      throw new Error("The download didn't arrive intact. Reload the page and try again.");

    // Settings first: if the package write fails, nothing installs.
    if (!k.hasConfig || wallpaper) {
      step('Writing your settings…');
      let config = (await readText(root, [...MOD_DIR, 'config'])) || '';
      if (!k.hasConfig && start === 'custom') config = iniSet(config, 'layout', 'style', 'custom');
      if (wallpaper) {
        const name = wallpaper.type === 'image/png' ? 'wallpaper.png' : 'wallpaper.jpg';
        await writeFile(root, [...MOD_DIR, name], wallpaper);
        config = iniSet(config, 'wallpaper', 'file', name);
      }
      if (config.trim()) await writeFile(root, [...MOD_DIR, 'config'], config.endsWith('\n') ? config : config + '\n');
    }
    if (k.removing) await removeFile(root, [...MOD_DIR, 'uninstall-now']);

    step('Copying the mod to .kobo/Kobo.tgz…');
    await writeFile(root, PACKAGE, payload);
    await writeFile(root, [...MOD_DIR, 'installed-version'], m.version + '\n');
  });
  if (!ok) return;

  const steps = [
    ['Eject the Kobo', 'Eject its drive in your file manager, then unplug the cable.'],
    ['Let it restart', 'The Kobo installs the mod by itself and restarts. It takes about a minute.'],
  ];
  if (k.disabled || k.safeMode)
    steps.push(['Turn it back on', 'NickelGrid is still turned off. Connect the Kobo here again and choose Turn on when you\u2019re ready.']);
  else if (update)
    steps.push(['That\u2019s it', 'Your layout and settings are just as you left them.']);
  else
    steps.push(['Tap the cog on Home', 'It\u2019s in the status bar. From there you can add widgets, style them, and pick a wallpaper and colours.']);
  done(update ? 'Updated' : 'Almost there', steps);
}

async function toggle() {
  const k = state.kobo;
  const off = k.disabled || !!k.safeMode;
  const ok = await run(off ? 'Turning it on' : 'Turning it off', async (step) => {
    if (off) {
      step('Clearing the off switch…');
      await removeFile(state.root, [...MOD_DIR, 'disable']);
      await removeFile(state.root, [...MOD_DIR, 'safe-mode']);
      await removeFile(state.root, [...MOD_DIR, '.safe-mode-build']);
      await removeFile(state.root, [...MOD_DIR, '.starts']);
    } else {
      step('Setting the off switch…');
      await writeFile(state.root, [...MOD_DIR, 'disable'], '');
    }
  });
  if (!ok) return;
  done(off ? 'Turned on' : 'Turned off', [
    ...RESTART,
    off ? ['Your Home is back', 'With your layout and settings, just as you left them.']
        : ['Kobo\u2019s own Home is back', 'To turn NickelGrid on again, connect the Kobo here and choose Turn on.'],
  ]);
}

async function remove() {
  const wipe = $('remove-settings').checked;
  const ok = await run('Removing', async (step) => {
    // Our own package still waiting would install the mod again.
    if (state.kobo.pending === 'ours') {
      step('Removing the package that was waiting…');
      await removeFile(state.root, PACKAGE);
    }
    step('Marking NickelGrid for removal…');
    await writeFile(state.root, [...MOD_DIR, 'uninstall-now'], '');
    if (wipe) {
      step('Deleting your layout, settings and pictures…');
      await clearDir(await dirAt(state.root, MOD_DIR, false), ['uninstall-now']);
    }
  });
  if (!ok) return;
  done('Removed at the next restart', [
    ...RESTART,
    ['Kobo\u2019s own Home is back', wipe ? 'The mod and its settings are gone.'
      : 'Your layout and settings stay in .adds/nickelgrid, in case you install it again.'],
  ]);
}

// --- connecting

async function choose() {
  setError('connect-error', '');
  let root;
  try {
    root = await window.showDirectoryPicker({ id: 'kobo', mode: 'readwrite' });
  } catch (e) {
    if (e.name === 'AbortError') return; // closed the picker
    setError('connect-error', e.name === 'SecurityError'
      ? "The browser won't share that drive. On Linux, Chrome can refuse drives under /run/media: try mounting the Kobo elsewhere, or install by hand."
      : "Couldn't open that drive: " + e.message);
    return;
  }
  if (root.requestPermission && await root.requestPermission({ mode: 'readwrite' }) !== 'granted') {
    setError('connect-error', "The browser wasn't allowed to change the Kobo's drive. Choose it again and allow changes.");
    return;
  }
  const k = await inspect(root).catch((e) => ({ error: 'read', message: e.message }));
  if (k.error === 'notkobo') {
    setError('connect-error', "That doesn't look like a Kobo: there's no .kobo/version on it. Choose the Kobo's drive itself (KOBOeReader), not a folder on it.");
    return;
  }
  if (k.error) {
    setError('connect-error', "Couldn't read the Kobo's drive: " + k.message);
    return;
  }
  state.root = root;
  state.kobo = k;
  renderDevice();
  show('device');
}

async function refresh() {
  if (!state.root) return show('connect');
  try {
    state.kobo = await inspect(state.root);
    if (state.kobo.error) return show('connect');
    renderDevice();
    show('device');
  } catch {
    show('connect');
  }
}

// --- start

async function loadManifest() {
  try {
    const res = await fetch('files/manifest.json', { cache: 'no-cache' });
    if (!res.ok) throw new Error(String(res.status));
    const m = await res.json();
    m.tested_firmware = m.tested_firmware || [];
    state.manifest = m;
    $('latest').textContent = `Version ${m.version}, for Kobo software 6. It installs in about a minute.`;
    $('manual-download').href = 'files/' + encodeURIComponent(m.file);
    $('manual-size').textContent = `(${Math.round(m.size / 1024)} KB)`;
  } catch {
    $('latest').textContent = "Couldn't load the mod's files. Reload the page to try again.";
  }
}

function wire() {
  $('ready').addEventListener('click', () => show('connect'));
  $('choose').addEventListener('click', choose);
  $('other-kobo').addEventListener('click', () => { state.root = null; show('connect'); });
  $('install').addEventListener('click', install);
  $('toggle').addEventListener('click', toggle);
  $('remove-start').addEventListener('click', () => { $('remove-confirm').hidden = false; });
  $('remove-cancel').addEventListener('click', () => { $('remove-confirm').hidden = true; });
  $('remove').addEventListener('click', remove);
  $('back').addEventListener('click', refresh);

  $('wallpaper-file').addEventListener('change', (e) => {
    const f = e.target.files[0] || null;
    state.wallpaper = f && /^image\/(png|jpeg)$/.test(f.type) ? f : null;
    setError('device-error', f && !state.wallpaper ? 'Choose a PNG or JPEG picture.' : '');
    const img = $('wallpaper-preview');
    if (img.src) URL.revokeObjectURL(img.src);
    img.src = state.wallpaper ? URL.createObjectURL(state.wallpaper) : '';
    img.hidden = !state.wallpaper;
    $('wallpaper-pick').classList.toggle('chosen', !!state.wallpaper);
    $('wallpaper-name').textContent = state.wallpaper ? state.wallpaper.name : 'Choose a picture, or drop one here';
    $('wallpaper-hint').textContent = state.wallpaper ? 'Click to choose another' : 'PNG or JPEG, ideally 1072 × 1448 on a Clara or 1264 × 1680 on a Libra';
    $('wallpaper-clear').hidden = !state.wallpaper;
  });
  $('wallpaper-clear').addEventListener('click', (e) => {
    e.preventDefault();
    $('wallpaper-file').value = '';
    $('wallpaper-file').dispatchEvent(new Event('change'));
  });
  // Dropping a picture on the picker works like choosing it.
  const pick = $('wallpaper-pick');
  pick.addEventListener('dragover', (e) => { e.preventDefault(); pick.classList.add('over'); });
  pick.addEventListener('dragleave', () => pick.classList.remove('over'));
  pick.addEventListener('drop', (e) => {
    e.preventDefault(); pick.classList.remove('over');
    if (!e.dataTransfer.files.length) return;
    $('wallpaper-file').files = e.dataTransfer.files;
    $('wallpaper-file').dispatchEvent(new Event('change'));
  });
}

wire();
loadManifest();
show(('showDirectoryPicker' in window) && window.isSecureContext ? 'ready' : 'manual');
