// Three gentle clocks: a cat lying on the time, a snail that takes an hour to
// cross, and a sleepy sun and moon. All redraw once a minute.

function clock(g, options) {
  var d = new Date(), h = d.getHours(), m = d.getMinutes();
  var h24 = options.hours === '24' || (options.hours !== '12' && g.clock24);
  var hour = h24 ? h : (h % 12 || 12);
  return { h: h, m: m, hour: hour, h24: h24, next: h24 ? (h + 1) % 24 : (h % 12) + 1,
           text: hour + ':' + (m < 10 ? '0' : '') + m, half: h24 ? '' : (h < 12 ? 'am' : 'pm') };
}

function draw(g, data, options) {
  var t = clock(g, options);
  if (g.variant === 'snail') snail(g, t);
  else if (g.variant === 'sky') sky(g, t);
  else cat(g, t);
}

function at(cx, cy, r, deg) {
  var a = (deg - 90) * Math.PI / 180;
  return [cx + r * Math.cos(a), cy + r * Math.sin(a)];
}

var DIGITS = {
  '0': ['.#####.', '#######', '##...##', '##...##', '##...##', '##...##', '##...##', '##...##', '##...##', '#######', '.#####.'],
  '1': ['..###..', '.####..', '.####..', '...##..', '...##..', '...##..', '...##..', '...##..', '...##..', '.######', '.######'],
  '2': ['.#####.', '#######', '##...##', '.....##', '....###', '...###.', '..###..', '.###...', '###....', '#######', '#######'],
  '3': ['.#####.', '#######', '##...##', '.....##', '..####.', '..####.', '.....##', '.....##', '##...##', '#######', '.#####.'],
  '4': ['##...##', '##...##', '##...##', '##...##', '##...##', '#######', '.######', '.....##', '.....##', '.....##', '.....##'],
  '5': ['#######', '#######', '##.....', '##.....', '######.', '#######', '.....##', '.....##', '##...##', '#######', '.#####.'],
  '6': ['.#####.', '#######', '##...##', '##.....', '######.', '#######', '##...##', '##...##', '##...##', '#######', '.#####.'],
  '7': ['#######', '#######', '.....##', '....###', '....##.', '...###.', '...##..', '...##..', '..###..', '..##...', '..##...'],
  '8': ['.#####.', '#######', '##...##', '##...##', '.#####.', '#######', '##...##', '##...##', '##...##', '#######', '.#####.'],
  '9': ['.#####.', '#######', '##...##', '##...##', '##...##', '#######', '.######', '.....##', '##...##', '#######', '.#####.'],
  ':': ['..', '..', '..', '##', '##', '..', '..', '##', '##', '..', '..']
};

// Lies right on top of the numbers, paws and tail clear of them.
var CAT = [
  '.kk.....kk...........',
  'kopk...kpok..........',
  'koookkkoook..........',
  'koododododk..........',
  'kooooooooookkkkk.....',
  'koeoooooeokoodookk...',
  'koeoooooeokoodoodok..',
  'kppwwnwwppkoodoodook.',
  'kowwwwwwwokoooooooook',
  '.dwwwdddwwwdddddddddd'
];
var TAILS = [
  ['.kk..', 'kwwk.', 'kook.', 'kodk.', 'kook.', 'kodk.', 'oook.', 'ddd..'],
  ['..kk.', '.kwwk', '.kook', 'kodk.', 'kook.', 'kodk.', 'oook.', 'ddd..']
];

function digits(text) {
  var rows = [];
  for (var r = 0; r < 11; r++) {
    var line = '';
    for (var i = 0; i < text.length; i++) line += (i ? '.' : '') + DIGITS[text[i]][r];
    rows.push(line);
  }
  return rows;
}

// The cat shuffles along the numbers over the hour, and its tail swings every
// minute. Beside the time when there's more width than height.
function cat(g, t) {
  var num = digits(t.text), nw = num[0].length;
  var tallW = Math.max(nw, 25), tallH = 21, wideW = 25 + 4 + nw, wideH = 11;
  var wide = Math.min(g.width / wideW, g.height / wideH) > 1.25 * Math.min(g.width / tallW, g.height / tallH);
  var W = wide ? wideW : tallW, H = wide ? wideH : tallH, grid = [];
  for (var y = 0; y < H; y++) grid.push(new Array(W + 1).join('.').split(''));
  function stamp(art, x, y) {
    art.forEach(function (l, j) {
      for (var k = 0; k < l.length; k++) if (l[k] !== '.') grid[y + j][x + k] = l[k];
    });
  }

  var top = wide ? 1 : 0; // beside the time, both stand on the same line
  var x = wide ? 0 : Math.round((W - 25) * t.m / 59);
  stamp(CAT, x, top);
  stamp(TAILS[t.m % 2], x + 19, top + 2);
  if (t.h < 7 || t.h >= 23) { // asleep
    stamp(['..o.....o', '..kk...kk'], x, top + 5);
    stamp(['zzzz', '..z.', '.z..', 'zzzz'], x + 13, top);
  }
  if (wide) stamp(num, 29, 0);
  else stamp(num, Math.floor((W - nw) / 2), 10);
  g.pixels(0, 0, g.width, g.height, grid.map(function (l) { return l.join(''); }),
           { '#': 'mark', k: '#1c1a17', o: '#f0a04b', d: '#c8702a', w: '#fff6e6', p: '#ee9a94', n: '#d9645f', e: '#1c1a17', z: 'fg' });
}

var SNAIL = [
  '......####........#..#',
  '....##bbbb##......#..#',
  '...#bbaaaabb#....##.##',
  '..#bbaabbbabb#..#cccc#',
  '..#baabaabbab#..#c#c#c#',
  '.#bbabbaaabbab#.#cccc#',
  '.#bbabbbbabbab#.#cddc#',
  '.#bbaabbbabbab##ccccc#',
  '..#bbaaaaabbb#ccccccc#',
  '.###bbbbbbbb#ccccccc#.',
  '#ccc########cccccccc#.',
  '#cccccccccccccccccc#..',
  '.##################...'
];

// Left edge: this hour. Right edge: the next. The snail is on its way.
function snail(g, t) {
  var tall = g.height > 150;
  var lab = Math.min(44, g.width * 0.13);
  var ground = g.height - (tall ? 34 : 14);
  var sh = Math.min(tall ? g.height * 0.42 : g.height - 20, g.width * 0.3);
  var cell = Math.max(1, Math.floor(sh / SNAIL.length)), sw = cell * 23;
  var x0 = lab, x1 = g.width - lab - sw, x = x0 + (x1 - x0) * t.m / 60;

  if (tall) {
    var big = Math.min(g.height * 0.32, g.width * 0.24, 96);
    g.text(0, 0, g.width, big * 1.25, t.text, { size: big, bold: true, align: 'center', color: 'mark', fit: true });
  }
  g.line(0, ground, g.width, ground, { width: 2 });
  for (var i = 0; i < x; i += 14) // the trail
    if (i > lab * 0.8) g.line(i, ground - 5, Math.min(i + 6, x), ground - 5, { color: 'muted', width: 2 });
  if (tall)
    for (var q = 0; q <= 4; q++) {
      var gx = x0 + sw / 2 + (x1 - x0) * q / 4;
      g.line(gx, ground, gx, ground + (q % 2 ? 6 : 10));
    }
  var ls = Math.min(lab * 0.9, 34);
  g.text(0, ground - ls * 1.5, lab, ls * 1.4, t.hour, { size: ls, bold: true, fit: true });
  g.text(g.width - lab, ground - ls * 1.5, lab, ls * 1.4, t.next, { size: ls, bold: true, align: 'right', color: 'muted', fit: true });
  g.pixels(x, ground - cell * SNAIL.length, sw, cell * SNAIL.length, SNAIL,
           { '#': 'fg', a: '#b8693f', b: '#eeb27c', c: '#d9e3a4', d: '#ee9a94' }, { align: 'left' });
}

// The sun crosses from 6 to 20, the moon the rest.
function sky(g, t) {
  var now = t.h + t.m / 60, day = now >= 6 && now < 20;
  var p = day ? (now - 6) / 14 : ((now + 4) % 24) / 10;
  var side = g.width > g.height * 2.6;
  var w = side ? g.width * 0.55 : g.width;
  var ground = side ? g.height - 4 : g.height * 0.66;
  var r = Math.min(ground * 0.24, w * 0.11, 46);
  var rx = w / 2 - r - 6, ry = ground - r * 2.5 - 4;
  var cx = w / 2 - Math.cos(Math.PI * p) * rx, cy = ground - r - Math.sin(Math.PI * p) * ry;
  var i, a, lw = Math.max(2, r / 14), ink = '#1c1a17';

  for (i = 0; i <= 24; i++) { // the path it takes
    a = Math.PI * i / 24;
    g.circle(w / 2 - Math.cos(a) * rx, ground - r - Math.sin(a) * ry, 1.6, { fill: 'muted' });
  }
  if (day) {
    for (i = 0; i < 12; i++) {
      var p1 = at(cx, cy, r * 1.14, i * 30), p2 = at(cx, cy, r * (i % 2 ? 1.28 : 1.4), i * 30);
      if (p2[1] > ground - 4) continue;
      g.line(p1[0], p1[1], p2[0], p2[1], { color: 'fg', width: lw * 1.3 });
    }
    g.circle(cx, cy, r, { fill: '#f8cf5a', stroke: 'fg', width: lw });
  } else {
    [[0.14, 0.3], [0.3, 0.12], [0.52, 0.42], [0.72, 0.16], [0.88, 0.36]].forEach(function (s, n) {
      var sx = w * s[0], sy = ground * s[1], q = n % 2 ? 5 : 8;
      if (Math.abs(sx - cx) < r * 1.4 && Math.abs(sy - cy) < r * 1.4) return;
      g.path([[sx, sy - q], [sx + q / 3, sy - q / 3], [sx + q, sy], [sx + q / 3, sy + q / 3], [sx, sy + q],
              [sx - q / 3, sy + q / 3], [sx - q, sy], [sx - q / 3, sy - q / 3]], { closed: true, fill: 'fg' });
    });
    g.circle(cx, cy, r, { fill: '#dfe3f2', stroke: 'fg', width: lw });
    g.circle(cx + r * 0.5, cy - r * 0.52, r * 0.13, { fill: '#b9bfd8' });
    g.circle(cx - r * 0.55, cy - r * 0.42, r * 0.09, { fill: '#b9bfd8' });
  }
  [-1, 1].forEach(function (s) {
    if (day && now > 7.5 && now < 18.5) g.circle(cx + s * r * 0.34, cy - r * 0.05, r * 0.1, { fill: ink });
    else g.arc(cx + s * r * 0.34, cy - r * 0.1, r * 0.15, 90, 180, { color: ink, width: lw });
    g.circle(cx + s * r * 0.58, cy + r * 0.22, r * 0.11, { fill: '#ee9a94' });
  });
  g.arc(cx, cy + r * 0.12, r * 0.16, 90, 180, { color: ink, width: lw });

  // Hills in front, so it rises and sets behind them.
  var pts = [[-40, ground + 3]];
  for (i = 0; i <= 40; i++)
    pts.push([w * i / 40, ground - r * 0.6 - Math.sin(i / 40 * Math.PI * 3 + 0.6) * r * 0.3]);
  pts.push([w, ground + 3]); pts[0][0] = 0;
  g.path(pts, { closed: true, fill: day ? '#a9c77e' : '#6f8a72', stroke: 'fg', width: lw });

  var tx = side ? w + 16 : 0, ty = side ? 0 : ground + 4, th = g.height - ty;
  g.text(tx, ty, g.width - tx, th, t.text, { size: Math.min(th * 0.78, 96), bold: true, align: side ? 'left' : 'center', color: 'mark', fit: true });
}
