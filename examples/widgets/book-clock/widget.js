// Clocks out of a library: a date card with the time stamped on it, a page
// whose number is the minute, and a ribbon that slides down the day.

var MONTHS = ['Jan', 'Feb', 'Mar', 'Apr', 'May', 'Jun', 'Jul', 'Aug', 'Sep', 'Oct', 'Nov', 'Dec'];
var WORDS = ['Zero', 'One', 'Two', 'Three', 'Four', 'Five', 'Six', 'Seven', 'Eight', 'Nine', 'Ten', 'Eleven', 'Twelve',
             'Thirteen', 'Fourteen', 'Fifteen', 'Sixteen', 'Seventeen', 'Eighteen', 'Nineteen', 'Twenty',
             'Twenty-one', 'Twenty-two', 'Twenty-three'];

function is24(g, options) { return options.hours === '24' || (options.hours !== '12' && g.clock24); }

function format(h, m, h24) {
  return (h24 ? h : (h % 12 || 12)) + ':' + (m < 10 ? '0' : '') + m + (h24 ? '' : h < 12 ? ' am' : ' pm');
}

function draw(g, data, options) {
  var d = new Date(), h24 = is24(g, options);
  if (g.variant === 'page') page(g, d, h24, data);
  else if (g.variant === 'ribbon') ribbon(g, d, h24);
  else stamp(g, d, h24);
}

// Always the same small jitter for the same hour, so nothing jumps around.
function wobble(n) { return ((n * 7919) % 13) / 13 - 0.5; }

function stamp(g, d, h24) {
  var red = g.colour ? '#b3262b' : 'fg';
  var small = g.height < 150, head = small ? 0 : g.heading('Date due');
  var top = head ? head + 6 : 0, h = g.height - top;
  var cols = g.width > 330 ? 2 : 1, cw = g.width / cols;
  var rows = Math.max(1, Math.floor(h / 46)), rh = h / rows;
  if (!small) {
    for (var r = 0; r <= rows; r++) g.line(0, top + r * rh, g.width, top + r * rh, { color: 'muted', width: 1 });
    if (cols === 2) g.line(cw, top, cw, g.height, { color: 'muted', width: 1 });
    // Earlier hours, stamped and faded, down the first column.
    for (r = 0; r < rows; r++) {
      var e = new Date(d.getTime() - (rows - r) * 3600000);
      if (cols === 2)
        g.text(8, top + r * rh, cw - 16, rh, format(e.getHours(), 0, h24),
               { size: Math.min(rh * 0.52, 26), serif: true, color: 'muted', align: 'center', rotate: wobble(e.getHours()) * 7 });
    }
  }
  // Now, in red, a little crooked.
  var time = format(d.getHours(), d.getMinutes(), h24);
  var x = cols === 2 && !small ? cw : 0, w = g.width - x;
  var bw = Math.min(w * 0.9, h * 3.2), bh = Math.min(h * 0.82, bw * 0.62), bx = x + (w - bw) / 2, by = top + (h - bh) / 2;
  var tilt = small ? -2 : -5 + wobble(d.getHours()) * 4;
  g.rect(bx, by, bw, bh, { fill: 'bg', stroke: red, width: 4, radius: 8, rotate: tilt });
  if (bh > 90) {
    g.rect(bx + 7, by + 7, bw - 14, bh - 14, { fill: 'none', stroke: red, width: 1.5, radius: 4, rotate: tilt });
    // One text box as tall as the stamp keeps the turn about the same centre.
    g.text(bx + 14, by, bw - 28, bh, time + '\n' + d.getDate() + ' ' + MONTHS[d.getMonth()],
           { size: Math.min(bh * 0.3, bw * 0.17), bold: true, serif: true, color: red, align: 'center', lines: 2, rotate: tilt });
  } else {
    g.text(bx + 10, by, bw - 20, bh, time,
           { size: bh * 0.6, bold: true, serif: true, color: red, align: 'center', fit: true, rotate: tilt });
  }
}

// "Chapter Seven", and the minute as the page number. The lines of the page
// fill in as the hour goes by.
function page(g, d, h24) {
  var h = d.getHours(), m = d.getMinutes(), name = WORDS[h24 ? h : (h % 12 || 12)];
  if (g.height < 150) {
    g.text(0, 0, g.width, g.height * 0.62, 'Chapter ' + name, { size: g.height * 0.42, serif: true, bold: true, align: 'center', fit: true });
    g.text(0, g.height * 0.6, g.width, g.height * 0.4, 'page ' + m, { size: 'body', serif: true, align: 'center' });
    return;
  }
  var ts = Math.min(g.height * 0.15, g.width * 0.13, 54), y = ts * 0.2;
  g.text(0, y, g.width, ts * 0.8, 'Chapter', { size: ts * 0.55, serif: true, align: 'center' });
  y += ts * 0.8;
  g.text(0, y, g.width, ts * 1.35, name, { size: ts, serif: true, bold: true, align: 'center', color: 'mark', fit: true });
  y += ts * 1.5;
  var foot = g.lineHeight({ size: 'head' }), end = g.height - foot - 8;
  var n = Math.max(2, Math.floor((end - y) / 15)), done = m / 60 * n, inset = g.width * 0.06;
  for (var i = 0; i < n; i++) {
    var ly = y + (end - y) * (i + 0.5) / n, w = (g.width - inset * 2) * (i === n - 1 ? 0.6 : 1 - (i * 37 % 9) / 90);
    var x = inset + (i === 0 ? 24 : 0);
    if (i === 0) w -= 24;
    g.line(x, ly, inset + (i === 0 ? 24 : 0) + w, ly, { color: 'muted', width: 1.5, opacity: 45 });
    var f = Math.max(0, Math.min(1, done - i));
    if (f > 0) g.line(x, ly, x + w * f, ly, { width: 4 });
  }
  g.text(0, g.height - foot, g.width, foot, '\u2013 ' + m + ' \u2013', { size: 'head', serif: true, align: 'center' });
}

// The day as a page: hours down the margin, a ribbon hanging to now.
function ribbon(g, d, h24) {
  var h = d.getHours(), m = d.getMinutes(), now = h + m / 60, time = format(h, m, h24);
  var red = g.colour ? 'accent' : 'fg';
  if (g.height < 150) { // on its side
    var y = g.height * 0.72, x1 = g.width * now / 24;
    g.text(0, 0, g.width, y - 14, time, { size: Math.min(y - 14, 56) * 0.85, serif: true, bold: true, fit: true });
    g.line(0, y, g.width, y, { color: 'muted' });
    for (var t = 0; t <= 24; t += 3) g.line(g.width * t / 24, y - 5, g.width * t / 24, y + 5, { color: 'muted' });
    g.path([[0, y - 7], [x1, y - 7], [x1 - 9, y], [x1, y + 7], [0, y + 7]], { closed: true, fill: red });
    return;
  }
  var rw = Math.max(20, Math.min(g.width * 0.13, 44)), top = 10, len = g.height - top - 12;
  var tip = Math.max(top + rw, top + len * now / 24);
  for (var i = 0; i <= 24; i += 3) {
    var ly = top + len * i / 24;
    g.line(rw + 12, ly, rw + (i % 6 ? 20 : 28), ly, { color: 'muted' });
    if (i % 6 === 0 && g.width > 200)
      g.text(rw + 34, ly - 12, 60, 24, h24 ? i % 24 : i % 24 === 0 ? '12 am' : i === 12 ? '12 pm' : i < 12 ? i + ' am' : i - 12 + ' pm',
             { size: 'small', color: 'muted' });
  }
  g.path([[2, -24], [rw, -24], [rw, tip], [rw / 2 + 1, tip - rw * 0.45], [2, tip]], { closed: true, fill: red, stroke: 'fg', width: 2 });
  var x = g.width > 200 ? rw + 100 : rw + 34, w = g.width - x;
  var big = Math.min(w * 0.32, g.height * 0.34, 90);
  g.text(x, (g.height - big * 1.3) / 2 - 12, w, big * 1.3, time, { size: big, serif: true, bold: true, fit: true });
  var left = Math.floor(24 - now);
  g.text(x, (g.height + big * 1.3) / 2 - 12, w, 30, left > 0 ? left + (left === 1 ? ' hour left' : ' hours left') : 'Nearly tomorrow', { size: 'body', fit: true });
}
