// A window that keeps up with the day: the sun and the real moon cross the
// sky, the light and the seasons change, and it sometimes rains (the weather
// is made up, a new one each day). The books on the sill are the ones you've
// finished this year.

var SYNODIC = 29.530588853;

// 4 by 4 ordered dither, for soft skies out of flat colours.
var BAYER = [[0, 8, 2, 10], [12, 4, 14, 6], [3, 11, 1, 9], [15, 7, 13, 5]];

var SKIES = {
  night: ['#1f2a4a', '#2c3a63', '#43517d'],
  dawn:  ['#8fa6cf', '#e8b7b0', '#f8dca0'],
  day:   ['#7fb5dc', '#a5cfe8', '#d5ebf2'],
  dusk:  ['#6d6aa5', '#d98f8a', '#f5bf76'],
  grey:  ['#93a1ae', '#acb7c0', '#c6cdd2']
};

// The same numbers for the same seed, so the scene holds still all day.
function random(seed) {
  var n = (seed * 48271) % 2147483647;
  return function () { n = (n * 16807) % 2147483647; return n / 2147483647; };
}

// Pixels are kept as the character codes g.pixels takes, one for each colour
// used. Plain arrays of numbers are the fastest thing in this engine, and
// calls are slow, so the loops below do their work in place.
var sheets = {}; // kept for the next draw, by size; the sky and the frame cover all of the last one
function Canvas(w, h) {
  this.w = w; this.h = h; this.keys = {}; this.palette = {}; this.next = 48;
  this.px = sheets[w + 'x' + h];
  if (this.px) return;
  this.px = sheets[w + 'x' + h] = [];
  for (var y = 0; y < h; y++) this.px.push(new Array(w));
}
Canvas.prototype.ink = function (colour) {
  var k = this.keys[colour];
  if (!k) { k = this.keys[colour] = this.next++; this.palette[String.fromCharCode(k)] = colour; }
  return k;
};
Canvas.prototype.set = function (x, y, c) {
  x = Math.round(x); y = Math.round(y);
  if (x >= 0 && y >= 0 && x < this.w && y < this.h) this.px[y][x] = this.ink(c);
};
Canvas.prototype.box = function (x, y, w, h, c) {
  fill(this, x, y, x + w, y + h, c);
};
function fill(c, x0, y0, x1, y1, col) {
  x0 = Math.max(0, x0); y0 = Math.max(0, y0); x1 = Math.min(c.w, x1); y1 = Math.min(c.h, y1);
  if (x0 >= x1 || y0 >= y1) return;
  col = c.ink(col);
  for (var y = y0; y < y1; y++) { var row = c.px[y]; for (var x = x0; x < x1; x++) row[x] = col; }
}
Canvas.prototype.disc = function (cx, cy, r, c) {
  for (var y = -r; y <= r; y++) {
    var e = Math.floor(Math.sqrt(Math.max(0, r * r + r * 0.6 - y * y)));
    if (e <= r) fill(this, cx - e, cy + y, cx + e + 1, cy + y + 1, c);
    else fill(this, cx - r, cy + y, cx + r + 1, cy + y + 1, c);
  }
};

function draw(g, data, options) {
  var now = new Date(), t = now.getHours() + now.getMinutes() / 60;
  var south = options.hemisphere === 'south';
  var doy = Math.floor((Date.UTC(now.getFullYear(), now.getMonth(), now.getDate()) - Date.UTC(now.getFullYear(), 0, 1)) / 86400000);
  var warmth = Math.cos(2 * Math.PI * (doy - 172) / 365) * (south ? -1 : 1); // 1 midsummer, -1 midwinter
  var season = ['winter', 'spring', 'summer', 'autumn'][(Math.floor(((now.getMonth() + 1) % 12) / 3) + (south ? 2 : 0)) % 4];
  var rise = 6.3 - 1.5 * warmth, set = 18.7 + 2 * warmth;
  var light = t < rise - 0.7 || t > set + 0.9 ? 'night' : t < rise + 1 ? 'dawn' : t > set - 1 ? 'dusk' : 'day';

  var dice = random(now.getFullYear() * 400 + doy + 7), w0 = dice();
  var weather = w0 < 0.5 ? 'clear' : w0 < 0.78 ? 'cloudy' : season === 'winter' ? 'snow' : 'rain';

  // Big square pixels: about 44 across the shorter side.
  var cell = Math.max(3, Math.round(Math.min(g.width, g.height) / 44), Math.ceil(g.width / 240));
  var W = Math.min(240, Math.floor(g.width / cell)), H = Math.min(240, Math.floor(g.height / cell));
  var c = new Canvas(W, H), sillH = Math.max(3, Math.round(H * 0.1));
  var sky = { x: 3, y: 3, w: W - 6, h: H - sillH - 5 };
  var horizon = sky.y + Math.round(sky.h * 0.72);

  paintSky(c, sky, weather === 'rain' && light === 'day' ? 'grey' : light, horizon);
  if (light === 'night' && weather !== 'rain') stars(c, sky, horizon, dice);
  heavens(c, sky, horizon, t, rise, set, now, south);
  if (weather !== 'clear') clouds(c, sky, dice, weather === 'rain' ? 5 : 3, light);
  else if (light !== 'night') clouds(c, sky, dice, 1, light);

  if (g.variant === 'town') town(c, sky, light, season, dice);
  else if (g.variant === 'sea') sea(c, sky, horizon, light, dice, t);
  else hills(c, sky, horizon, light, season, dice);

  if (weather === 'rain' || weather === 'snow') fall(c, sky, dice, weather);

  frame(c, sky, W, H, sillH);
  books(c, W, H - sillH - 2, data);

  var at = g.pixels(0, 0, g.width, g.height, c.px.map(function (row) { return String.fromCharCode.apply(null, row); }), c.palette);
  things(g, at, W, H - sillH - 2, options.cat, light);
}

function paintSky(c, s, light, horizon) {
  var cols = SKIES[light], x1 = s.x + s.w;
  for (var y = 0; y < s.h; y++) {
    var p = Math.min(1.999, y / Math.max(1, horizon - s.y) * 2), k = Math.floor(p);
    var row = c.px[s.y + y], dots = BAYER[y % 4], mix = (p - k) * 16 - 0.5, a = c.ink(cols[k]), b = c.ink(cols[Math.min(2, k + 1)]);
    // The dither repeats every four pixels.
    var c0 = mix > dots[0] ? b : a, c1 = mix > dots[1] ? b : a, c2 = mix > dots[2] ? b : a, c3 = mix > dots[3] ? b : a;
    for (var x = s.x; x < x1; x += 4) { row[x] = c0; row[x + 1] = c1; row[x + 2] = c2; row[x + 3] = c3; }
  }
}

function stars(c, s, horizon, dice) {
  for (var i = 0; i < s.w * s.h / 75; i++)
    c.set(s.x + dice() * s.w, s.y + dice() * (horizon - s.y - 4), dice() < 0.3 ? '#fff3c4' : '#c9d3ee');
}

function heavens(c, s, horizon, t, rise, set, now, south) {
  var day = t >= rise && t <= set, len = day ? set - rise : 24 - set + rise;
  var p = (day ? t - rise : (t - set + 24) % 24) / len;
  if (south) p = 1 - p;
  var r = Math.max(3, Math.round(Math.min(s.w, s.h) * 0.085));
  var cx = Math.round(s.x + r + 1 + p * (s.w - 2 * r - 2)), cy = Math.round(horizon - Math.sin(Math.PI * p) * (horizon - s.y - r - 1));
  if (day) {
    var low = p < 0.12 || p > 0.88;
    c.disc(cx, cy, r, low ? '#f08a4b' : '#fbd75e');
    c.disc(cx, cy, r - 1, low ? '#f7a65c' : '#ffe88f');
    return;
  }
  var age = (now.getTime() - Date.UTC(2000, 0, 6, 18, 14)) / 86400000 / SYNODIC;
  age -= Math.floor(age);
  var k = Math.cos(2 * Math.PI * age), side = (age < 0.5) === !south ? 1 : -1;
  c.disc(cx, cy, r, '#55628d');
  for (var y = -r; y <= r; y++) for (var x = -r; x <= r; x++) {
    var e = Math.sqrt(Math.max(0, r * r + r * 0.6 - y * y));
    if (Math.abs(x) <= e && x * side >= k * e) c.set(cx + x, cy + y, '#f5efd2');
  }
}

function clouds(c, s, dice, n, light) {
  var top = light === 'night' ? '#6a769c' : light === 'day' ? '#ffffff' : '#fbe3dc';
  var under = light === 'night' ? '#56628a' : light === 'day' ? '#d9e4ea' : '#e6bcb8';
  for (var i = 0; i < n; i++) {
    var w = Math.round(9 + dice() * 9), x = Math.round(s.x + dice() * (s.w - w * 0.5)), y = Math.round(s.y + 3 + dice() * s.h * 0.3);
    inside(c, s, x, y, w, 2, top); inside(c, s, x + 2, y - 1, w - 5, 1, top);
    inside(c, s, x + 3, y - 2, Math.round(w * 0.35), 1, top); inside(c, s, x + 1, y + 2, w - 2, 1, under);
  }
}

// A box, kept within the glass.
function inside(c, s, x, y, w, h, col) {
  var x1 = x + w, y1 = y + h, right = s.x + s.w, bottom = s.y + s.h;
  if (x < s.x) x = s.x;
  if (y < s.y) y = s.y;
  if (x1 > right) x1 = right;
  if (y1 > bottom) y1 = bottom;
  if (x >= x1 || y >= y1) return;
  var ch = c.keys[col] || c.ink(col);
  for (; y < y1; y++) { var row = c.px[y]; for (var i = x; i < x1; i++) row[i] = ch; }
}

function hills(c, s, horizon, light, season, dice) {
  var night = light === 'night';
  var far = night ? '#3a4a5e' : { winter: '#cfdbe4', spring: '#a9c98e', summer: '#8fb873', autumn: '#c9a566' }[season];
  var near = night ? '#2b3a42' : { winter: '#eef3f6', spring: '#8dbb6b', summer: '#6d9f55', autumn: '#b58543' }[season];
  var leaf = night ? '#22303a' : { winter: '#8b7565', spring: '#f0a9ba', summer: '#4c7f41', autumn: '#d9692f' }[season];
  var leaf2 = night ? '#2c3c48' : { winter: '#ffffff', spring: '#f8ccd5', summer: '#649a52', autumn: '#ee9340' }[season];
  var bottom = s.y + s.h, a = dice() * 6;
  var f = c.ink(far), n1 = c.ink(near), x0 = s.x, x1 = s.x + s.w, tops = [], mids = [], first = bottom, last = 0, x, y;
  for (x = x0; x < x1; x++) {
    var top = Math.round(horizon - 3 - Math.sin(x / 9 + a) * 3), mid = Math.round(horizon + 4 + Math.sin(x / 13 + a * 2) * 2);
    tops.push(top); mids.push(mid);
    if (top < first) first = top;
    if (mid > last) last = mid;
  }
  for (y = Math.max(s.y, first); y < bottom; y++) {
    var row = c.px[y];
    if (y >= last) for (x = x0; x < x1; x++) row[x] = n1;
    else for (x = x0; x < x1; x++) if (y >= mids[x - x0]) row[x] = n1; else if (y >= tops[x - x0]) row[x] = f;
  }
  // A cottage with a light on after dark, and a few trees.
  var hx = s.x + Math.round(s.w * 0.62), hy = Math.round(horizon + 4 + Math.sin(hx / 13 + a * 2) * 2);
  inside(c, s, hx, hy - 4, 7, 5, night ? '#57504e' : '#f1e2c6');
  for (var i = 0; i < 4; i++)
    inside(c, s, hx - 1 + i, hy - 5 - i, 9 - 2 * i, 1, night ? '#40302f' : season === 'winter' ? '#ffffff' : '#a5493a');
  inside(c, s, hx + 1, hy - 3, 2, 2, night || light === 'dusk' ? '#ffd95a' : '#6f8fa3');
  inside(c, s, hx + 4, hy - 2, 2, 3, night ? '#2f2626' : '#7a4b32');
  [0.12, 0.3, 0.9].forEach(function (f, n) {
    var tx = s.x + Math.round(s.w * f), ty = Math.round(horizon + 6 + Math.sin(tx / 13 + a * 2) * 2), r = n === 1 ? 3 : 4;
    inside(c, s, tx, ty - 5, 1, 6, night ? '#1a2228' : '#6b4a35');
    if (season === 'winter') {
      for (var k = 1; k < 5; k++) { inside(c, s, tx - k, ty - 5 - k, 1, 1, leaf); inside(c, s, tx + k, ty - 5 - k, 1, 1, leaf); }
      inside(c, s, tx, ty - 10, 1, 5, leaf);
      return;
    }
    for (var y = -r; y <= r; y++) for (var x = -r; x <= r; x++)
      if (x * x + y * y <= r * r + 1) inside(c, s, tx + x, ty - 5 - r + y, 1, 1, (x + 2 * y + 9) % 5 === 0 || y < -r + 2 ? leaf2 : leaf);
  });
}

// A street where the houses are books on a shelf.
function town(c, s, light, season, dice) {
  var night = light === 'night', ground = s.y + s.h - 4, x = s.x;
  var day = ['#a5483c', '#33527a', '#c99a3b', '#4f7a5a', '#7a5a8c', '#c7b08a', '#8c4a5e'];
  var dark = ['#4c3036', '#232f4a', '#554633', '#2c4038', '#3a3048', '#544b46', '#40293a'];
  var last = -1;
  while (x < s.x + s.w) {
    var w = 6 + Math.floor(dice() * 5), h = Math.round(s.h * (0.3 + dice() * 0.32)), k = Math.floor(dice() * day.length);
    if (k === last) k = (k + 1) % day.length;
    last = k;
    var y = ground - h, band = night ? '#7d7352' : '#f0dca0';
    inside(c, s, x, y, w, h, night ? dark[k] : day[k]);
    inside(c, s, x + w - 1, y, 1, h, night ? '#171c2e' : '#2c2622');
    inside(c, s, x, y + 2, w - 1, 1, band); inside(c, s, x, ground - 3, w - 1, 1, band);
    if (season === 'winter') inside(c, s, x, y - 1, w, 1, night ? '#aab4cc' : '#ffffff');
    for (var wy = y + 5; wy < ground - 5; wy += 4) for (var wx = x + 1; wx < x + w - 2; wx += 3) {
      var lit = (night || light === 'dusk') && dice() < 0.55;
      inside(c, s, wx, wy, 2, 2, lit ? '#ffd95a' : night ? '#141a2c' : '#dfe9ee');
    }
    x += w;
  }
  inside(c, s, s.x, ground, s.w, 4, night ? '#4a3a30' : '#b58a5c');
  inside(c, s, s.x, ground, s.w, 1, night ? '#5f4b3d' : '#d2a876');
}

function sea(c, s, horizon, light, dice, t) {
  var night = light === 'night', warm = light === 'dawn' || light === 'dusk';
  var water = night ? '#223253' : warm ? '#7c7fa8' : '#4d8fb5', shine = night ? '#4a5f8c' : warm ? '#f0b48c' : '#a9d6e6';
  var top = horizon - 1, i, j, k;
  inside(c, s, s.x, top, s.w, s.y + s.h - top, water);
  for (i = 0; i < s.w * 0.9; i++) {
    var y = top + 1 + Math.floor(dice() * (s.y + s.h - top - 1));
    inside(c, s, Math.round(s.x + dice() * s.w), y, 2 + Math.floor((y - top) / 4), 1, shine);
  }
  // A lighthouse on its rock, and a boat that crosses over the day.
  var lx = s.x + Math.round(s.w * 0.8), rock = night ? '#2a2c38' : '#6d6a68';
  inside(c, s, lx - 3, top, 11, 3, rock); inside(c, s, lx - 1, top - 1, 7, 1, rock);
  for (i = 0; i < 12; i++)
    inside(c, s, lx, top - 2 - i, 5, 1, Math.floor(i / 3) % 2 ? (night ? '#7a3535' : '#c8443c') : (night ? '#a9adba' : '#ffffff'));
  inside(c, s, lx - 1, top - 14, 7, 1, '#2c2622');
  inside(c, s, lx + 1, top - 17, 3, 3, night || warm ? '#ffd95a' : '#dfe9ee');
  inside(c, s, lx, top - 18, 5, 1, night ? '#5c2a2a' : '#a5322c');
  if (night)
    for (k = 1; k < s.w * 0.5; k += 2) inside(c, s, lx - k, top - 16 - Math.floor(k / 9), 1, 1 + Math.floor(k / 6), '#d8c56a');
  var bx = s.x + Math.round(s.w * (0.06 + 0.5 * t / 24)), by = top + 5;
  inside(c, s, bx, by, 11, 1, '#5b3a29'); inside(c, s, bx + 1, by + 1, 9, 2, night ? '#4a3024' : '#a5483c');
  inside(c, s, bx + 5, by - 10, 1, 10, '#3b2a22');
  for (j = 0; j < 8; j++) {
    inside(c, s, bx + 6, by - 9 + j, 1 + Math.floor(j / 1.8), 1, night ? '#9aa2b8' : '#fffaf0');
    if (j > 2) inside(c, s, bx + 5 - Math.floor(j / 2), by - 9 + j, Math.floor(j / 2), 1, night ? '#8890a8' : '#efe3cd');
  }
}

function fall(c, s, dice, kind) {
  for (var i = 0; i < s.w * s.h / (kind === 'rain' ? 26 : 32); i++) {
    var x = Math.round(s.x + dice() * s.w), y = Math.round(s.y + dice() * s.h);
    inside(c, s, x, y, 1, kind === 'rain' ? 2 : 1, kind === 'rain' ? '#e3edf4' : '#ffffff');
  }
}

function frame(c, s, W, H, sillH) {
  var line = '#2c2018', wood = '#b98552', lit = '#d9aa72', b = H - sillH - 2;
  c.box(0, 0, W, 1, line); c.box(0, 0, 1, b, line); c.box(W - 1, 0, 1, b, line);
  c.box(1, 1, W - 2, 1, lit); c.box(1, 1, 1, b - 1, lit); c.box(W - 2, 1, 1, b - 1, wood);
  c.box(2, 2, W - 4, 1, line); c.box(2, 2, 1, b - 2, line); c.box(W - 3, 2, 1, b - 2, line);
  // Glazing bars: one across, and uprights about every 34 pixels.
  var n = s.w < 26 ? 0 : Math.max(1, Math.round(s.w / 34)), y = s.y + Math.round(s.h * 0.4);
  for (var i = 1; i <= n; i++) {
    var x = Math.round(s.x + s.w * i / (n + 1));
    c.box(x - 1, 3, 1, b - 3, line); c.box(x, 3, 1, b - 3, lit); c.box(x + 1, 3, 1, b - 3, line);
  }
  c.box(3, y - 1, W - 6, 1, line); c.box(3, y, W - 6, 1, lit); c.box(3, y + 1, W - 6, 1, line);
  // The sill.
  c.box(0, b, W, 1, line); c.box(0, b + 1, W, H - b - 1, wood); c.box(1, b + 1, W - 2, 1, lit);
  c.box(0, b, 1, H - b, line); c.box(W - 1, b, 1, H - b, line); c.box(0, H - 1, W, 1, line);
}

var CAT_AWAKE = [
  '.#...#.......',
  '###.###......',
  '#######......',
  '#y###y#......',
  '#######....##',
  '.#####.....##',
  '..#####....##',
  '.########..#.',
  '.#########.#.',
  '.##########..',
  '.##########..',
  '.##.##.####..'
];
var CAT_ASLEEP = [
  '......#####....',
  '.#.#.########..',
  '#############..',
  '#g#g##########.',
  '##############.',
  '.###########gg.',
  '..############.'
];
var PLANT = [
  '..g...g..',
  '.gGg.gGg.',
  '..gGgGg..',
  'ggg.G.ggg',
  '.gGgGgGg.',
  '...gGg...',
  '#########',
  '#ooooooo#',
  '.#ooooo#.',
  '.#oooOO#.',
  '..#####..'
];

// The plant and the cat on the sill, its edge at b, each as a layer over the
// picture (whose place is at).
function things(g, at, W, b, cat, light) {
  function put(x, rows, map) {
    var cell = at.cell;
    g.pixels(at.x + x * cell, at.y + (b - rows.length + 1) * cell, rows[0].length * cell, rows.length * cell, rows, map);
  }
  put(5, PLANT, { g: '#5d9a50', G: '#3f7440', o: '#cf7748', O: '#b0592f', '#': '#2c2018' });
  if (!cat || W <= 34) return;
  var art = light === 'night' ? CAT_ASLEEP : CAT_AWAKE, cw = art[0].length;
  put(W > 60 ? Math.round(W * 0.5) - Math.round(cw / 2) : W - cw - 5, art, { '#': '#26201f', y: '#f2c43d', g: '#6b605c' });
}

// Finished books lying on the sill, in a pile, or two when there are many.
function books(c, W, b, data) {
  if (W <= 48) return;
  var n = Math.min(data.stats ? data.stats.finishedThisYear : 0, 12), cols = ['#a5483c', '#33527a', '#c99a3b', '#4f7a5a', '#7a5a8c', '#c7b08a'];
  for (var i = 0; i < n; i++) {
    var pile = Math.floor(i / 6), bw = 12 - (i * 5 % 4), px = W - 6 - bw - (i * 3 % 3) - pile * 16;
    if (px < W * 0.5 + 9) break;
    var y = b - 1 - (i % 6) * 3;
    c.box(px, y - 1, bw, 3, '#2c2018');
    c.box(px + 1, y, bw - 2, 1, cols[i % cols.length]);
    c.box(px + bw - 1, y, 1, 1, '#f5ead2');
  }
}
