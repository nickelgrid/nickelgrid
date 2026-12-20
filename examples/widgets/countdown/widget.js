// Days until a date you set, as a big number or a sentence.

function draw(g, data, options) {
  var m = /^(\d{4})-(\d{1,2})-(\d{1,2})$/.exec(String(options.date).trim());
  if (!m) {
    g.text(0, 0, g.width, g.height, 'Set a date like 2026-12-24 in Options', { size: 'body', wrap: true });
    return;
  }
  var now = new Date();
  var today = Date.UTC(now.getFullYear(), now.getMonth(), now.getDate());
  var days = Math.round((Date.UTC(+m[1], +m[2] - 1, +m[3]) - today) / 86400000);
  var event = options.event || 'The day';
  var unit = Math.abs(days) === 1 ? 'day' : 'days';
  var caption = days > 0 ? unit + ' until ' + event
              : days < 0 ? unit + ' since ' + event
              : event + ' is today';

  if (g.variant === 'sentence' || days === 0) {
    var s = days === 0 ? event + ' is today' : days > 0 ? days + ' ' + caption : Math.abs(days) + ' ' + caption;
    g.text(0, 0, g.width, g.height, s, { size: g.height / 2.2, serif: true, bold: true, wrap: true, fit: true });
    return;
  }
  var lh = g.lineHeight({ size: 'body' });
  var big = Math.min(g.height - lh - 4, 96);
  var top = (g.height - big * 1.2 - lh) / 2;
  g.text(0, top, g.width, big * 1.2, String(Math.abs(days)), { size: big, bold: true, color: 'mark', fit: true });
  g.text(0, top + big * 1.2, g.width, lh, caption, { size: 'body' });
}
