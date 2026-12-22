// A pixel pet that grows with your reading streak: an egg at first, a baby
// after 2 days, half grown after a week and fully grown after 30. It's happy
// once you've read today, waits when you haven't, and naps when a streak ends.
// It never shrinks back: the longest streak it has seen is remembered.

// Sprites are the left half and the middle column; the rest is a mirror image.
// # outline, a body, b markings, c belly, d blush, e and f extra colours,
// n nose, t tongue (when happy). eyes is where the left eye goes.
var EGG = { eyes: [3, 5], rows: [
  '...###',
  '..#ccc',
  '.#caac',
  '.#caac',
  '#ccccc',
  '#ccccc',
  '#ccccc',
  '#cddcc',
  '#acccc',
  '.#accc',
  '..####' ] };

var PETS = {
  cat: {
    name: 'Miso',
    colours: { a: '#f0a04b', b: '#c8702a', c: '#fff6e6', d: '#f29a94', e: '#4f8fa8', f: '#f6cf55', n: '#d9645f' },
    stages: [
      { eyes: [3, 4], rows: [
        '.##...',
        '#da###',
        '#aaaba',
        '#aaaaa',
        '#aaaaa',
        '#aaaaa',
        '#ddacn',
        '#aaccc',
        '.#cc##',
        '..##..' ] },
      { eyes: [3, 5], tail: [[10, 11], [11, 11], [12, 11], [12, 10], [13, 10], [13, 9], [13, 8, 'c']], rows: [
        '.##....',
        '#da#...',
        '#daa###',
        '#aaabab',
        '#aaaaaa',
        '#aaaaaa',
        '#aaaaaa',
        '#ddaccn',
        '.#acccc',
        '..#bbbb',
        '..#aacc',
        '..#aacc',
        '..#cc#c',
        '...####' ] },
      { eyes: [4, 6], tail: [[13, 15], [14, 15], [15, 15], [15, 14], [16, 14], [16, 13], [16, 12, 'c'], [16, 11, 'c']], rows: [
        '.##.....',
        '#da#....',
        '#daa####',
        '#aaaabab',
        '#aaaabab',
        '#aaaaaaa',
        '#aaaaaaa',
        '#aaaaaaa',
        '#dddaccn',
        '#aaacccc',
        '.#aaaccc',
        '..#eeeee',
        '..#aaaff',
        '..#aaccc',
        '.#aaaccc',
        '.#baaccc',
        '.#aaa#cc',
        '.#ccc#cc',
        '..######' ] }
    ]
  },
  dog: {
    name: 'Biscuit',
    colours: { a: '#e6b578', b: '#99602f', c: '#fff6e6', d: '#f29a94', e: '#c94f4a', f: '#f6cf55', n: '#3a2a22' },
    stages: [
      { eyes: [4, 3], rows: [
        '..#####',
        '.#aaaac',
        '##aaaac',
        '#bbaaac',
        '#bbaaac',
        '#bbddcn',
        '.##accc',
        '..#cc##',
        '...##..' ] },
      { eyes: [5, 4], tail: [[11, 11], [12, 11], [13, 11], [13, 10], [13, 9, 'c']], rows: [
        '...#####',
        '..#aaaac',
        '.##aaaac',
        '#bb#aaac',
        '#bbbaaac',
        '#bbbaaac',
        '#bbbddcn',
        '.###accc',
        '...#acct',
        '...#bbbb',
        '...#aacc',
        '...#aacc',
        '...#cc#c',
        '....####' ] },
      { eyes: [5, 5], tail: [[14, 14], [15, 14], [16, 14], [16, 13], [17, 13], [17, 12, 'c'], [17, 11, 'c']], rows: [
        '...######',
        '..#aaaaac',
        '.##aaaaac',
        '#bb#aaaac',
        '#bbbaaaac',
        '#bbbaaaac',
        '#bbbaaaac',
        '#bbbddcnn',
        '#bb#dcccn',
        '.##aacccc',
        '..#aaacct',
        '...#eeeee',
        '..#aaaaff',
        '..#aaaccc',
        '..#aaaccc',
        '..#aaaccc',
        '..#aaa#cc',
        '..#ccc#cc',
        '...######' ] }
    ]
  },
  frog: {
    name: 'Fern',
    colours: { a: '#8ecb6b', b: '#5f9f47', c: '#f3f8d4', d: '#f4a3a0', e: '#f6cf55', f: '#e8868a', n: '#2b2320' },
    stages: [
      { eyes: [3, 2], rows: [
        '..###..',
        '.#aaa##',
        '.#aaaaa',
        '#aaaaaa',
        '#ddaana',
        '#ddaaan',
        '#aacccc',
        '.#acccc',
        '..#####' ] },
      { eyes: [3, 2], rows: [
        '..###...',
        '.#aaa#..',
        '.#aaa###',
        '#aaaaaaa',
        '#aaaaaaa',
        '#dddaana',
        '#ddaaaan',
        '.#aaaaaa',
        '..#acccc',
        '.#aacccc',
        '#aaa#ccc',
        '#aaaa#cc',
        '.#######' ] },
      { eyes: [3, 6], rows: [
        '........e',
        '......e.e',
        '......eee',
        '......eef',
        '..###.eee',
        '.#aaa#eee',
        '.#aaa####',
        '#aaaaaaaa',
        '#aaaaaaaa',
        '#dddaaana',
        '#dddaaaan',
        '.#aaaaaaa',
        '..#aacccc',
        '..#accccc',
        '.#aaccccc',
        '#aba#cccc',
        '#aaaa#ccc',
        '#aaaaa#cc',
        '.########' ] }
    ]
  },
  dragon: {
    name: 'Ember',
    colours: { a: '#a996dd', b: '#7a63bb', c: '#fbeecb', d: '#f29ab0', e: '#f6c555', f: '#f6c555', n: '#8a6f5a' },
    stages: [
      { eyes: [3, 5], rows: [
        '.##....',
        '.#e#..#',
        '..#e##b',
        '.#aaaab',
        '#aaaaaa',
        '#aaaaaa',
        '#aaaaaa',
        '#ddccnc',
        '.#acccc',
        '..#aa##',
        '...##..' ] },
      { eyes: [3, 6], tail: [[13, 13], [14, 13], [15, 13], [16, 13], [16, 12], [16, 11, 'e'], [17, 11, 'e'], [16, 10, 'e']], rows: [
        '.##.....',
        '.#e#...#',
        '..#ee##b',
        '.#aaaaab',
        '#aaaaaab',
        '#aaaaaaa',
        '#aaaaaaa',
        '#aaaaaaa',
        '#ddaccnc',
        '.#aacccc',
        '..#aaaaa',
        '..#aaccc',
        '.#aaaeee',
        '.#aaaccc',
        '.#aaa#cc',
        '..######' ] },
      { eyes: [6, 6], rows: [
        '....##.....',
        '....#e#...#',
        '.....#ee##b',
        '....#aaaabb',
        '...#aaaaaab',
        '...#aaaaaaa',
        '...#aaaaaaa',
        '...#aaaaaaa',
        '#..#dddaccc',
        '##.#ddaccnc',
        '#b#.#aacccc',
        '#bb#.#aaaaa',
        '#bbb##aaccc',
        '.#bb#aaaeee',
        '..##aaaaccc',
        '...#aaaaeee',
        '...#aaa#ccc',
        '...#aaa#ccc',
        '....#######' ] }
    ]
  },
  worm: {
    name: 'Paige',
    colours: { a: '#c5dc6c', b: '#93b048', c: '#f3f8d4', d: '#f4a3a0', e: '#c94f4a', f: '#33527a', w: '#fffaf0', n: '#2b2320' },
    stages: [
      { eyes: [3, 5], rows: [
        '..b....',
        '...b...',
        '..#####',
        '.#aaaaa',
        '#aaaaaa',
        '#aaaaaa',
        '#aaaaaa',
        '#ddaaan',
        '.#aaaaa',
        '#######',
        '#wwwwww',
        '#eeeeee',
        '#######' ] },
      { eyes: [4, 5], rows: [
        '...b....',
        '....b...',
        '...#####',
        '..#aaaaa',
        '.#aaaaaa',
        '.#aaaaaa',
        '.#aaaaaa',
        '.#ddaaan',
        '..#aaaaa',
        '..#bbbbb',
        '.#aaaaaa',
        '.#bbbbbb',
        '########',
        '#wwwwwww',
        '#eeeeeee',
        '########' ] },
      { eyes: [4, 5], glasses: true, rows: [
        '...b.....',
        '....b....',
        '...######',
        '..#aaaaaa',
        '.#aaaaaaa',
        '.#aaaaaaa',
        '.#aaaaaaa',
        '.#aaaaaaa',
        '.#aaaaaaa',
        '.#dddaaan',
        '..#aaaaaa',
        '..#eeeeee',
        '.#aaaaaee',
        '.#bbbbbbb',
        '.#aaaaaaa',
        '#########',
        '#wwwwwwww',
        '#eeeeeeee',
        '#########' ] }
    ]
  }
};

var HEART = ['.d.d.', 'ddddd', 'ddddd', '.ddd.', '..d..'];
var ZED = ['zzzz', '..z.', '.z..', 'zzzz'];
var ZED_SMALL = ['zzz', '.z.', 'zzz'];

function spaces(n) { return n > 0 ? new Array(n + 1).join('.') : ''; }

function stamp(rows, art, x, y) {
  art.forEach(function (r, j) {
    for (var i = 0; i < r.length; i++) if (r[i] !== '.') put(rows, x + i, y + j, r[i]);
  });
}

function put(rows, x, y, c) {
  if (y >= 0 && y < rows.length && x >= 0 && x < rows[y].length)
    rows[y] = rows[y].slice(0, x) + c + rows[y].slice(x + 1);
}

// On both sides of the middle.
function pair(rows, x, y, c) { put(rows, x, y, c); put(rows, rows[0].length - 1 - x, y, c); }

function sprite(pet, stage, mood) {
  var s = stage === 0 ? EGG : pet.stages[stage - 1], x = s.eyes[0], y = s.eyes[1];
  var rows = s.rows.map(function (r) { return r + r.slice(0, -1).split('').reverse().join(''); });
  if (s.glasses)
    for (var i = -2; i <= 2; i++) for (var j = -1; j <= 3; j++) {
      var rim = Math.abs(i) === 2 || j === -1 || j === 3;
      if (!(Math.abs(i) === 2 && (j === -1 || j === 3))) pair(rows, x + i, y + j, rim ? 'f' : 'w');
    }
  // Open, smiling, or shut.
  (mood === 'happy' ? [[-1, 1], [0, 0], [1, 1]] : mood === 'asleep' ? [[-1, 0], [0, 1], [1, 0]] : [[0, 0], [0, 1]])
    .forEach(function (p) { pair(rows, x + p[0], y + p[1], '#'); });
  if (s.glasses) { pair(rows, x + 3, y + 1, 'f'); put(rows, (rows[0].length - 1) / 2, y + 1, 'f'); }
  if (mood !== 'happy') rows = rows.map(function (r) { return r.replace(/t/g, 'c'); });
  if (s.tail) {
    rows = rows.map(function (r) { return r + '....'; });
    s.tail.forEach(function (p) { put(rows, p[0], p[1], p[2] || 'a'); });
    // Outline the tail wherever it meets nothing.
    s.tail.forEach(function (p) {
      [[1, 0], [-1, 0], [0, 1], [0, -1]].forEach(function (d) {
        var tx = p[0] + d[0], ty = p[1] + d[1];
        if (rows[ty] && rows[ty][tx] === '.') put(rows, tx, ty, '#');
      });
    });
  }
  return rows;
}

function draw(g, data, options, state) {
  var streak = data.stats ? data.stats.streak : 0;
  var today = data.stats ? data.stats.todayMinutes : 0;
  if (!(state.best >= streak)) state.best = streak;

  var pet = PETS[options.pet] || PETS.cat;
  var stage = state.best >= 30 ? 3 : state.best >= 7 ? 2 : state.best >= 2 ? 1 : 0;
  var mood = today > 0 ? 'happy' : streak > 0 ? 'waiting' : 'asleep';

  var body = { size: 'body' }, lh = g.lineHeight(body);
  var wide = g.width > g.height * 1.35;
  var words = options.show !== 'pet' && (wide ? g.width - g.height > 130 : g.height > 200 && g.width > 130);
  var px = 0, py = 0, pw = g.width, ph = g.height;
  if (words && wide) pw = Math.min(g.height * 1.25, g.width * 0.55);
  else if (words) ph = g.height - lh * 2 - 8;

  var palette = { '#': '#2b2320', z: 'fg', t: '#f0808a' };
  for (var k in pet.colours) palette[k] = pet.colours[k];
  var rows = sprite(pet, stage, mood);
  // Every stage sits on the same canvas, so growing up shows; the hearts and
  // the snores get a few columns of their own on the right.
  var grown = sprite(pet, 3, mood), wide2 = grown[0].length, own = rows[0].length;
  var left = Math.floor((wide2 - own) / 2), top = grown.length - rows.length;
  rows = rows.map(function (r) { return spaces(left) + r + spaces(wide2 - left - own + 5); });
  while (rows.length < grown.length) rows.unshift(spaces(wide2 + 5));
  var hx = Math.min(left + own + 1, wide2), hy = Math.max(0, top - 1);
  if (mood === 'happy') stamp(rows, HEART, hx, hy);
  if (mood === 'asleep') { stamp(rows, ZED, hx, hy + 4); stamp(rows, ZED_SMALL, hx + 2, hy); }
  g.pixels(px, py, pw, ph, rows, palette);
  if (!words) return;

  var name = options.name || pet.name;
  var line = streak > 0 ? streak + (streak === 1 ? ' day' : ' days') : stage === 0 ? 'An egg' : 'Napping';
  if (wide) {
    var x = pw + 14, w = g.width - x;
    var third = g.height >= lh * 3 + 20;
    var bigH = third ? Math.min(64, g.height - lh * 2) : lh;
    var y = (g.height - lh - bigH - (third ? lh : 0)) / 2;
    g.text(x, y, w, lh, name, { size: 'body', bold: true });
    y += lh;
    if (options.show === 'week') {
      week(g, x, y, w, bigH, data);
    } else {
      g.text(x, y, w, bigH, line, { size: third ? 44 : 22, bold: third, color: third ? 'mark' : 'fg', fit: true });
    }
    if (third)
      g.text(x, y + bigH, w, lh, mood === 'happy' ? 'Read today' : mood === 'waiting' ? 'Not read yet' : stage === 0 ? 'Read to hatch me' : 'Read to wake me',
             { size: 'body', fit: true });
  } else {
    g.text(0, g.height - lh * 2, g.width, lh, name, { size: 'body', bold: true, align: 'center', fit: true });
    if (options.show === 'week') week(g, 0, g.height - lh, g.width, lh, data);
    else g.text(0, g.height - lh, g.width, lh, line, { size: 'body', align: 'center', fit: true });
  }
}

// The last seven days as paw-sized dots, filled when you read.
function week(g, x, y, w, h, data) {
  var days = (data.days || []).slice(-7);
  var step = Math.min(w / 7, 34), r = Math.min(step * 0.36, h * 0.4);
  var left = x === 0 ? (w - step * 7) / 2 : x;
  for (var i = 0; i < days.length; i++)
    g.circle(left + step * (i + 0.5), y + h / 2, r,
             days[i].minutes > 0 ? { fill: 'mark' } : { stroke: 'fg', width: 2 });
}
