// Clocks with an edge: numbers too big for their box, a ransom note, and
// blackletter numerals drawn pixel by pixel.

function draw(g, data, options) {
  var d = new Date(), h = d.getHours(), m = d.getMinutes();
  var h24 = options.hours === '24' || (options.hours !== '12' && g.clock24);
  var hh = String(h24 ? h : (h % 12 || 12)), mm = (m < 10 ? '0' : '') + m;
  if (g.variant === 'ransom') ransom(g, hh, mm, h * 60 + m);
  else if (g.variant === 'gothic') gothic(g, hh, mm);
  else big(g, hh, mm);
}

// Hours run off the edge; the minutes sit in a block across them.
function big(g, hh, mm) {
  var tall = g.height > g.width * 0.95;
  var size = tall ? g.width * (hh.length > 1 ? 0.86 : 1.3) : g.height * 1.45;
  var hw = g.measure(hh, { size: Math.min(400, size), bold: true });
  size = Math.min(400, size);
  g.text(-size * 0.09, (tall ? g.height * 0.36 : g.height * 0.46) - size * 0.7, hw + 20, size * 1.4, hh, { size: size, bold: true, color: 'mark' });
  var bh = tall ? g.height * 0.3 : g.height * 0.62, bw = bh * 1.5;
  var x = tall ? g.width - bw + 6 : Math.min(hw - size * 0.16, g.width - bw + 6);
  bw = g.width + 6 - x;
  var y = g.height - bh + 6;
  g.rect(x - 6, y - 6, bw + 12, bh + 12, { fill: 'bg' });
  g.rect(x, y, bw, bh, { fill: 'fg' });
  var wide = bw > bh * 3; // a long bar keeps the minutes next to the hour
  g.text(wide ? x + bh * 0.3 : x, y, bw, bh, mm, { size: bh * 0.92, bold: true, color: 'bg', align: wide ? 'left' : 'center' });
}

var ONES = ['', 'one', 'two', 'three', 'four', 'five', 'six', 'seven', 'eight', 'nine', 'ten', 'eleven', 'twelve', 'thirteen',
            'fourteen', 'fifteen', 'sixteen', 'seventeen', 'eighteen', 'nineteen'];
var TENS = ['', '', 'twenty', 'thirty', 'forty', 'fifty'];

function spell(n) { return n < 20 ? ONES[n] : TENS[Math.floor(n / 10)] + (n % 10 ? ' ' + ONES[n % 10] : ''); }

// The time in words, each letter cut from somewhere else.
function ransom(g, hh, mm, seed) {
  var h = +hh, m = +mm, text;
  if (g.height < 150 && g.width < 700) text = hh + ':' + mm;
  else text = (h === 0 ? 'midnight' : spell(h)) + ' ' + (m === 0 ? (h === 0 ? '' : "o'clock") : m < 10 ? 'oh ' + spell(m) : spell(m));
  var words = text.trim().split(' '), longest = 0;
  // Pack the words on lines, picking the line count with the biggest letters.
  var best = null;
  for (var n = 1; n <= words.length; n++) {
    var lines = [[]], cap = Math.ceil(text.length / n) + 1;
    words.forEach(function (w) {
      var l = lines[lines.length - 1];
      if (l.length && l.join(' ').length + 1 + w.length > cap) lines.push([w]); else l.push(w);
    });
    longest = Math.max.apply(null, lines.map(function (l) { return l.join(' ').length; }));
    var s = Math.min(g.width / (longest * 0.8), g.height / (lines.length * 1.14));
    if (!best || s > best.s) best = { s: s, lines: lines };
  }
  var s0 = best.s, rnd = seed + 1;
  function next() { rnd = (rnd * 16807) % 2147483647; return rnd / 2147483647; }
  next(); next();
  var paper = ['#ffffff', '#1c1a17', '#e8dcc0', '#c0392b', '#f0c94a', '#d5d5d5', '#5b7fa3'], ink = ['#1c1a17', '#ffffff', '#1c1a17', '#ffffff', '#1c1a17', '#1c1a17', '#ffffff'];
  var y = (g.height - best.lines.length * s0 * 1.14) / 2, last = -1;
  best.lines.forEach(function (l) {
    var str = l.join(' '), step = s0 * 0.8, x = (g.width - str.length * step) / 2;
    for (var i = 0; i < str.length; i++, x += step) {
      if (str[i] === ' ') continue;
      var k = Math.floor(next() * paper.length); if (k === last) k = (k + 1) % paper.length; last = k;
      var ch = next() < 0.5 ? str[i].toUpperCase() : str[i], tilt = (next() - 0.5) * 18, up = (next() - 0.5) * s0 * 0.1;
      var bh = s0 * (0.88 + next() * 0.14), bw = step * 1.02, by = y + (s0 * 1.14 - bh) / 2 + up;
      g.rect(x, by, bw, bh, { fill: paper[k], stroke: '#1c1a17', width: 1.5, rotate: tilt });
      g.text(x - 10, by, bw + 20, bh, ch, { size: s0 * (0.66 + next() * 0.1), bold: next() < 0.75, serif: next() < 0.5, color: ink[k], align: 'center', rotate: tilt });
    }
    y += s0 * 1.14;
  });
}

// Blackletter: heavy slanted strokes, hairline joins and diamond feet.
var DIGITS = {
  '0': ['...##..', '..####.', '.##.###', '##...##', '##.#.##', '##.#.##', '##.#.##', '##.#.##', '##...##', '###.##.', '.####..', '..##...'],
  '1': ['...#...', '..###..', '.####..', '#.###..', '..###..', '..###..', '..###..', '..###..', '..###..', '..###..', '.#####.', '...#...'],
  '2': ['..##...', '.#####.', '##.####', '#...###', '....###', '...###.', '..###..', '.##....', '##....#', '######.', '.#####.', '#..##..'],
  '3': ['..###..', '.#####.', '##..###', '....###', '...###.', '..####.', '....###', '.....##', '#....##', '##..###', '.#####.', '..##...'],
  '4': ['....##.', '...###.', '..####.', '.##.##.', '##..##.', '#...##.', '#######', '.######', '....##.', '....##.', '...####', '....#..'],
  '5': ['.#...#.', '.#####.', '.####..', '.#.....', '.###...', '.#####.', '...####', '.....##', '#....##', '##..##.', '.####..', '..#....'],
  '6': ['...##..', '..###..', '.##..#.', '##.....', '##.##..', '######.', '##.####', '##...##', '##...##', '###.##.', '.####..', '..##...'],
  '7': ['#..##..', '#######', '.######', '#....##', '....##.', '...###.', '..###..', '..###..', '..###..', '..###..', '..###..', '...#...'],
  '8': ['..###..', '.##.##.', '##...##', '###..#.', '.####..', '..####.', '.#..###', '##...##', '##...##', '###.##.', '.####..', '..##...'],
  '9': ['...##..', '..####.', '.##.###', '##...##', '##...##', '####.##', '.######', '..##.##', '.....##', '.#..##.', '..###..', '..##...'],
  ':': ['...', '...', '...', '.#.', '###', '.#.', '...', '.#.', '###', '.#.', '...', '...']
};

function gothic(g, hh, mm) {
  var text = hh + ':' + mm, rows = ['', '', '', '', '', '', '', '', '', '', '', ''];
  for (var i = 0; i < text.length; i++)
    for (var r = 0; r < 12; r++) rows[r] += (i ? '.' : '') + DIGITS[text[i]][r];
  var tall = g.height > 150, edge = tall ? 26 : 0;
  g.pixels(0, edge, g.width, g.height - edge * 2, rows, { '#': 'mark' });
  if (!tall) return;
  // A rule of diamonds above and below.
  [10, g.height - 10].forEach(function (y) {
    g.line(0, y, g.width / 2 - 34, y); g.line(g.width / 2 + 34, y, g.width, y);
    [-20, 0, 20].forEach(function (dx) {
      var s = dx ? 5 : 9, x = g.width / 2 + dx;
      g.path([[x, y - s], [x + s, y], [x, y + s], [x - s, y]], { closed: true, fill: 'mark' });
    });
  });
}
