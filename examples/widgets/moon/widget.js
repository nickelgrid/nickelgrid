// Tonight's moon: the lit part drawn on a shaded disc, with the phase's name.

var SYNODIC = 29.530588853; // days from one new moon to the next
var NAMES = ['New moon', 'Waxing crescent', 'First quarter', 'Waxing gibbous',
             'Full moon', 'Waning gibbous', 'Last quarter', 'Waning crescent'];

// 0 at new moon, 0.5 at full, counted from the new moon of 6 January 2000.
function phase(date) {
  var days = (date.getTime() - Date.UTC(2000, 0, 6, 18, 14)) / 86400000;
  return (((days % SYNODIC) + SYNODIC) % SYNODIC) / SYNODIC;
}

function draw(g, data, options) {
  var p = phase(new Date());
  var name = NAMES[Math.floor(p * 8 + 0.5) % 8];
  var lit = Math.round((1 - Math.cos(2 * Math.PI * p)) / 2 * 100);
  var toFull = Math.round(((0.5 - p + 1) % 1) * SYNODIC);

  var lh = g.lineHeight({ size: 'body' });
  var wide = g.width > g.height * 1.5;
  // The name only where it fits: beside the moon when wide, under it when tall.
  var labels = options.labels && (wide ? g.width - g.height > 180 : g.height - lh * 2 > g.width * 0.6);
  var textH = labels && !wide ? lh * 2 + 10 : 0;
  var r, cx, cy;
  if (wide) {
    r = Math.min(g.height, g.width / 3) / 2 - 2;
    cx = labels ? r + 2 : g.width / 2;
    cy = g.height / 2;
  } else {
    r = Math.min(g.width, g.height - textH) / 2 - 2;
    cx = g.width / 2;
    cy = (g.height - textH) / 2;
  }

  // The lit part: the bright limb, then back along the terminator.
  var side = (p < 0.5) === (options.hemisphere !== 'south') ? 1 : -1;
  var k = Math.cos(2 * Math.PI * p);
  var pts = [], n = 48, i, a;
  for (i = 0; i <= n; i++) {
    a = -Math.PI / 2 + Math.PI * i / n;
    pts.push([cx + side * r * Math.cos(a), cy + r * Math.sin(a)]);
  }
  for (i = n; i >= 0; i--) {
    a = -Math.PI / 2 + Math.PI * i / n;
    pts.push([cx + side * k * r * Math.cos(a), cy + r * Math.sin(a)]);
  }
  g.circle(cx, cy, r, { fill: 'muted' });
  g.path(pts, { closed: true, fill: 'bg' });
  g.circle(cx, cy, r, { stroke: 'fg', width: 2 });

  if (!labels) return;
  var detail = lit + '% lit' + (toFull > 0 && toFull < 15 ? ', full in ' + toFull + (toFull === 1 ? ' day' : ' days') : '');
  if (wide) {
    var x = cx + r + 20, w = g.width - x;
    g.text(x, g.height / 2 - lh, w, lh, name, { size: 'body', bold: true, fit: true });
    g.text(x, g.height / 2, w, lh, detail, { size: 'body', fit: true });
  } else {
    g.text(0, g.height - lh * 2 - 2, g.width, lh, name, { size: 'body', bold: true, align: 'center', fit: true });
    g.text(0, g.height - lh, g.width, lh, detail, { size: 'body', align: 'center', fit: true });
  }
}
