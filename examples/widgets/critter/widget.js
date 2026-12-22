// Blot, a drop of ink that lives between your books. Reading earns it snacks
// (one for every 10 minutes), finishing a book earns it something to wear.
//
// Nothing runs while you're away. The state holds each need and when it was
// last topped up, and what's left is worked out from the clock when Home is
// drawn. Needs run down over days and stop at a low point: it never dies.

var DAY = 86400000;
var LASTS = { food: 5, fun: 4, love: 3 }; // days from full to low
var LOW = 10;

// Things to wear, in the order they come: [row, first column, colours] on the
// left half, mirrored onto the right. _ is see-through.
var OUTFITS = [
  { says: 'Very dapper.', bits: [[13, 6, 'rr'], [14, 6, 'rrry'], [15, 6, 'rr']] },
  { says: 'Very well read.', bits: [[8, 3, 'yyy'], [9, 2, 'y...y'], [10, 2, 'y...yyyy'], [11, 2, 'y...y'], [12, 3, 'yyy']] },
  { says: 'Toasty.', bits: [[13, 1, 'rwrrwrrwr'], [14, 2, 'wrrwrrwr']] },
  { says: 'At your service.', bits: [[0, 6, 'kkkk'], [1, 6, 'kkkk'], [2, 6, 'rrrr'], [3, 4, 'kkkkkk']] },
  { says: 'Kneel, reader.', bits: [[0, 8, '_y'], [1, 5, 'y_y_y'], [2, 5, 'yyyyr'], [3, 5, 'yyyyy']] }
];

function level(state, need) {
  var n = state[need];
  return Math.max(LOW, Math.round(n.v - Math.max(0, Date.now() - n.at) / DAY / LASTS[need] * (100 - LOW)));
}

function add(state, need, amount) {
  state[need] = { v: Math.min(100, level(state, need) + amount), at: Date.now() };
}

// Sets it up the first time, then notices whatever you've read or finished.
function catchUp(state, data) {
  var s = data.stats || { minutesRead: 0, finished: 0 }, now = Date.now();
  if (!state.food) {
    state.food = { v: 60, at: now }; state.fun = { v: 60, at: now }; state.love = { v: 60, at: now };
    state.snacks = 3; state.eaten = 0; state.crumbs = 0; state.outfits = 0; state.wear = 0;
    state.minutes = s.minutesRead; state.finished = s.finished;
    say(state, "Hello! I'm hungry for stories.");
  }
  if (s.minutesRead !== state.minutes) {
    state.crumbs += Math.max(0, s.minutesRead - state.minutes);
    state.minutes = s.minutesRead;
    var got = Math.floor(state.crumbs / 10);
    state.crumbs -= got * 10;
    if (got > 0) {
      state.snacks = Math.min(99, state.snacks + got);
      say(state, 'You read! That made ' + got + (got === 1 ? ' snack.' : ' snacks.'));
    }
  }
  if (s.finished !== state.finished) {
    if (s.finished > state.finished) {
      state.outfits = Math.min(OUTFITS.length, state.outfits + s.finished - state.finished);
      state.wear = state.outfits;
      add(state, 'fun', 50); add(state, 'love', 50);
      say(state, 'You finished a book! Look what I got.');
    }
    state.finished = s.finished;
  }
}

function say(state, text, face) { state.say = text; state.face = face || 'happy'; state.saidAt = Date.now(); }

function pick(list) { return list[Math.floor(Math.random() * list.length)]; }

function tap(name, state, data, options) {
  catchUp(state, data);
  if (name === 'care') name = state.snacks > 0 && level(state, 'food') < 70 ? 'feed' : 'pet';
  if (name === 'feed') {
    if (state.snacks < 1) say(state, 'All gone. Ten minutes of reading makes a snack.', 'sad');
    else if (level(state, 'food') > 92) say(state, "I'm full to the brim!");
    else {
      state.snacks--; state.eaten++;
      add(state, 'food', 22);
      say(state, pick(['Mmm, chapter one.', 'Crunchy consonants!', 'That one had a plot twist.', 'Delicious. Slightly tragic.', 'More vowels, please.']), 'eat');
    }
  } else if (name === 'pet') {
    add(state, 'love', 25);
    say(state, pick(['Purr. Do drops purr?', 'Careful, I smudge.', 'Again, again!', 'You have warm hands.']));
  } else if (name === 'play') {
    state.game = { spot: Math.floor(Math.random() * 3), at: Date.now() };
  } else if (name.indexOf('guess') === 0 && state.game) {
    var right = +name.slice(5) === state.game.spot;
    add(state, 'fun', right ? 45 : 25);
    say(state, right ? 'You found me!' : 'Hee hee! I was behind the ' + ['first', 'middle', 'last'][state.game.spot] + ' one.');
    delete state.game;
  } else if (name === 'wear') {
    state.wear = (state.wear + 1) % (state.outfits + 1);
    say(state, state.wear ? 'How do I look? ' + OUTFITS[state.wear - 1].says : 'Just me!');
  }
}

// The left half of Blot and its middle column; the rest is a mirror image.
// # outline, a ink, b darker ink.
var BODY = [
  '.........#',
  '........#a',
  '.......#aa',
  '.....##aaa',
  '...##aaaaa',
  '..#aaaaaaa',
  '.#aaaaaaaa',
  '.#aaaaaaaa',
  '#aaaaaaaaa',
  '#aaaaaaaaa',
  '#aaaaaaaaa',
  '#aaaaaaaaa',
  '#aaaaaaaaa',
  '#aaaaaaaaa',
  '.#aaaaaaaa',
  '.#bbaaaabb',
  '..#bbbb###',
  '...####...'
];

function put(rows, x, y, c) {
  var W = rows[y].length;
  [x, W - 1 - x].forEach(function (i) { rows[y] = rows[y].slice(0, i) + c + rows[y].slice(i + 1); });
}

function sprite(face, wear) {
  var rows = BODY.map(function (r) { return r + r.slice(0, -1).split('').reverse().join(''); }), y = 9;
  [[4, 5], [3, 6], [4, 6]].forEach(function (p) { // a shine, on one side only
    rows[p[1]] = rows[p[1]].slice(0, p[0]) + 'h' + rows[p[1]].slice(p[0] + 1);
  });
  put(rows, 2, y + 3, 'd'); put(rows, 3, y + 3, 'd');
  if (wear) OUTFITS[wear - 1].bits.forEach(function (b) {
    for (var i = 0; i < b[2].length; i++) if (b[2][i] !== '.') put(rows, b[1] + i, b[0], b[2][i]);
  });
  function dot(p) { put(rows, p[0], y + p[1], 'e'); }
  (face === 'happy' ? [[3, 1], [4, 0], [5, 1]]
   : face === 'asleep' ? [[3, 1], [4, 2], [5, 1]]
   : [[4, 0], [5, 0], [4, 1], [5, 1], [4, 2], [5, 2]]).forEach(dot);
  if (face !== 'happy' && face !== 'asleep') put(rows, 5, y, 'p');
  if (face === 'eat') { [[8, 2], [9, 2], [8, 3]].forEach(dot); put(rows, 9, y + 3, 'r'); }
  else (face === 'sad' ? [[8, 4], [9, 3]] : [[8, 2], [9, 3]]).forEach(dot);
  return rows;
}

var ICONS = {
  feed: { colours: { a: '#e2a868', b: '#7a4a2a' }, rows: [
    '...#####...',
    '..#aaaaa#..',
    '.#aabaaaa#.',
    '#aaaaaabaa#',
    '#abaaaaaaa#',
    '#aaaabaaaa#',
    '#aabaaaaba#',
    '.#aaaabaa#.',
    '..#aaaaa#..',
    '...#####...' ] },
  play: { colours: { a: '#fff6e6', b: '#6aa9d8', r: '#e8736c', y: '#f6cf55' }, rows: [
    '...#####...',
    '..#aarrr#..',
    '.#aaarrrr#.',
    '#baaarrrra#',
    '#bbaarrraa#',
    '#bbbaaraaa#',
    '#bbbbyyaaa#',
    '.#bbyyyya#.',
    '..#yyyyy#..',
    '...#####...' ] },
  pet: { colours: { a: '#f0868e', b: '#fbd0d0' }, rows: [
    '..##...##..',
    '.#aa#.#aa#.',
    '#abaa#aaaa#',
    '#abaaaaaaa#',
    '#aaaaaaaaa#',
    '.#aaaaaaa#.',
    '..#aaaaa#..',
    '...#aaa#...',
    '....#a#....',
    '.....#.....' ] },
  wear: { colours: { a: '#b79be0', b: '#8b6cc0', y: '#f6cf55' }, rows: [
    '...........',
    '.##.....##.',
    '#aa##.##aa#',
    '#aaab#baaa#',
    '#aab#y#baa#',
    '#aab#y#baa#',
    '#aaab#baaa#',
    '#aa##.##aa#',
    '.##.....##.',
    '...........' ] }
};

function mix(a, b, t) {
  return '#' + [1, 3, 5].map(function (i) {
    var v = Math.round(parseInt(a.substr(i, 2), 16) * (1 - t) + parseInt(b.substr(i, 2), 16) * t);
    return (v < 16 ? '0' : '') + v.toString(16);
  }).join('');
}

// An icon is its own meter: it fades from the top as the need runs down.
function icon(g, name, value, x, y, size) {
  var art = ICONS[name], palette = { '#': 'fg' };
  for (var k in art.colours) {
    palette[k] = art.colours[k];
    palette[k.toUpperCase()] = mix(art.colours[k], g.dark ? '#000000' : '#ffffff', 0.78);
  }
  var empty = value < 0 ? 0 : Math.round((100 - value) / 100 * 8);
  g.pixels(x, y, size, size, art.rows.map(function (r, i) {
    return i <= empty ? r.toUpperCase() : r;
  }), palette);
}

var IDLE = ['Read to me?', 'I found a comma under the bed.', 'I dreamt in italics.', 'Do you smell old paper?', "I counted all the e's. So many.",
            'One more chapter?', 'I tried to bookmark myself.', 'Footnotes tickle.'];

function draw(g, data, options, state) {
  catchUp(state, data);
  if (state.game && Date.now() - state.game.at > 10 * 60000) delete state.game;
  var food = level(state, 'food'), fun = level(state, 'fun'), love = level(state, 'love');
  var hour = new Date().getHours(), night = hour >= 22 || hour < 7;
  var fresh = state.saidAt && Date.now() - state.saidAt < 5 * 60000;

  var line, face;
  if (fresh) { line = state.say; face = state.face; }
  else if (night) { line = 'Zzz\u2026'; face = 'asleep'; }
  else if (food <= 30) { line = state.snacks ? 'My tummy is a blank page.' : 'Hungry! Read me something?'; face = 'sad'; }
  else if (fun <= 30) { line = 'Bored. Hide and seek?'; face = 'open'; }
  else if (love <= 30) { line = 'I missed you.'; face = 'sad'; }
  else {
    var n = (new Date().getDate() * 24 + hour) % (IDLE.length + 2);
    line = n >= IDLE.length && data.book ? 'Is \u201c' + data.book.title + '\u201d any good?' : IDLE[n % IDLE.length];
    face = Math.min(food, fun, love) > 55 ? 'happy' : 'open';
  }

  var buttons = g.height > 150 && g.width > 280;
  if (state.game && buttons) { hide(g); return; }

  // Blot on the left with the words and icons beside it, or all in a column.
  var W = g.width, H = g.height, lh = g.lineHeight({ size: 'body' });
  var wide = W > H * 1.5 && W > 260, words = wide || H > 230;
  var size = !buttons ? 0 : wide ? (H > 300 ? 66 : 44) : Math.min(77, Math.max(44, Math.floor(H / 66) * 11));
  var pw = wide ? Math.min(H * 1.05, W * 0.42) : W;
  var ph = wide || !words ? H : H - lh * 3 - (buttons ? size + 24 : 0);

  var ink = { black: ['#565b75', '#40445a', '#8f95b3'], blue: ['#8dbbe6', '#6a9bca', '#c4e0f7'],
              green: ['#93cfa0', '#6dae7d', '#c9ecd0'], plum: ['#c3a0dc', '#a07dbd', '#e5d1f3'] }[options.ink || 'black'];
  var plain = !options.ink || options.ink === 'black';
  var palette = { '#': '#2b2320', a: ink[0], b: ink[1], h: ink[2],
                  e: plain ? '#fff6e6' : '#2b2320', p: plain ? '#fff6e6' : '#ffffff',
                  d: '#f29a94', r: '#d9534f', y: '#f6cf55', w: '#fff3d8', k: '#7a7088' };
  // It grows with what it eats: a few empty rows shrink a young one.
  var rows = sprite(face, state.wear), pad = state.eaten < 10 ? 7 : state.eaten < 40 ? 3 : 0;
  for (var i = 0; i < pad; i++) rows.unshift('...................');
  g.pixels(0, 0, pw, ph, rows, palette, { valign: wide || !words ? 'middle' : 'bottom' });
  g.tap(0, 0, W, H, buttons ? 'do:pet' : 'do:care');

  var x = wide ? pw + 16 : 0, w = W - x;
  if (words) {
    var lines = wide ? Math.max(1, Math.min(3, Math.floor((H - (buttons ? size + 8 : 0)) / lh) - 1)) : 2;
    var top = wide ? Math.max(0, (H - (buttons ? size + 8 : 0) - lh * (lines + 1)) / 2) : ph + 8, align = wide ? 'left' : 'center';
    g.text(x, top, w, lh, options.name || 'Blot', { size: 'body', bold: true, align: align });
    g.text(x, top + lh, w, lh * lines, line, { size: 'body', align: align, lines: lines, valign: 'top' });
  }
  if (!buttons) return;

  var list = [['feed', food], ['play', fun], ['pet', love]];
  if (state.outfits > 0) list.push(['wear', -1]);
  var count = { size: 'small', bold: true }, cw = g.measure(state.snacks, count) + 4;
  var gap = Math.min(size * 0.6, (w - cw - size * list.length) / (list.length - 1)), y = H - size;
  if (!wide) x = (W - cw - size * list.length - gap * (list.length - 1)) / 2;
  list.forEach(function (b, i) {
    var bw = size + (i ? 0 : cw);
    icon(g, b[0], b[1], x, y, size);
    if (!i) g.text(x + size + 4, y, cw, size, state.snacks, count);
    g.tap(x - gap / 2, y - 10, bw + gap, size + 20, 'do:' + b[0]);
    x += bw + gap;
  });
}

var BOOK = [
  '.###########.',
  '#baaaaaaaaaa#',
  '#baaaaaaaaaa#',
  '#baawwwwwaaa#',
  '#baww###wwaa#',
  '#bawwwww#waa#',
  '#bawww##wwaa#',
  '#bawwwwwwwaa#',
  '#bawww#wwwaa#',
  '#baawwwwwaaa#',
  '#baaaaaaaaaa#',
  '#baaaaaaaaaa#',
  '#bbbbbbbbbbb#',
  '#bwwwwwwwwww#',
  '.###########.'
];

// Hide and seek: three books, and Blot behind one of them.
function hide(g) {
  var lh = g.lineHeight({ size: 'body' }), top = lh + 10, w = g.width / 3;
  g.text(0, 0, g.width, lh, 'Where am I hiding?', { size: 'body', bold: true, align: 'center' });
  [['#e8857c', '#c4605a'], ['#8dbbe6', '#6a9bca'], ['#93cfa0', '#6dae7d']].forEach(function (c, i) {
    g.pixels(i * w, top, w, g.height - top, BOOK, { '#': '#2b2320', a: c[0], b: c[1], w: '#fff6e6' });
    g.tap(i * w, top - 6, w, g.height - top + 6, 'do:guess' + i);
  });
}
