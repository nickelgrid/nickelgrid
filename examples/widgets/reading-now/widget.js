// The book you're reading: cover, title and how far along you are. Tap it to
// carry on reading; hold it for the book's menu.

function draw(g, data, options) {
  var book = data.book;
  if (!book) {
    g.text(0, 0, g.width, g.height, 'Nothing on the go', { size: 'body', wrap: true });
    return;
  }
  g.tap(0, 0, g.width, g.height, book);

  var x = 0;
  if (options.cover) {
    var ch = g.height, cw = Math.round(ch * 2 / 3);
    if (cw > g.width * 0.45) { cw = Math.round(g.width * 0.45); ch = Math.round(cw * 3 / 2); }
    g.cover(0, (g.height - ch) / 2, cw, ch, book);
    x = cw + 20;
  }
  var w = g.width - x;
  if (w < 90) return; // only room for the cover

  var th = g.lineHeight({ size: 'title' }), bh = g.lineHeight({ size: 'body' });
  var author = g.height >= th + bh + bh + 8;
  var total = th + (author ? bh : 0) + bh;
  var y = Math.max(0, (g.height - total) / 2);
  g.text(x, y, w, th, book.title, { size: 'title' });
  y += th;
  if (author) {
    g.text(x, y, w, bh, book.author, { size: 'body', color: 'muted' });
    y += bh;
  }
  var pct = book.percent + '%', pw = g.measure(pct, { size: 'body' });
  g.bar(x, y + bh / 2 - 8, Math.max(20, w - pw - 14), 16, book.percent);
  g.text(x + w - pw, y, pw, bh, pct, { size: 'body' });
}
