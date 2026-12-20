// Willow branches hanging from the top of the page, in the muted greens and
// sands of the Morris wallpaper. Still, faint and purely decorative: they
// scroll away with the page and are hidden from screen readers.
(() => {
  const NS = 'http://www.w3.org/2000/svg';

  // One willow leaf, pointing right from (0,0), length len, width w.
  const leaf = (len, w, fill) =>
    `<path d="M0 0C${len * .2} ${-w} ${len * .6} ${-w * .9} ${len} 0C${len * .6} ${w * .9} ${len * .2} ${w} 0 0Z" fill="${fill}"/>` +
    `<path d="M${len * .04} 0Q${len * .5} ${-w * .12} ${len * .93} 0" stroke="#f6f3ec" stroke-opacity=".55" stroke-width="${w * .14}" fill="none"/>`;

  // A branch hanging from (x, 0): a stem that leans by `lean` as it falls
  // `len` pixels, with leaves alternating down both sides, longest mid-way.
  const branch = (x, len, lean, fill) => {
    const cx = x + lean * .2, ex = x + lean;
    let s = `<path d="M${x} -10Q${cx} ${len * .55} ${ex} ${len}" stroke="${fill}" stroke-width="2" fill="none" stroke-linecap="round"/>`;
    const n = Math.round(len / 26);
    for (let i = 1; i <= n; i++) {
      const t = i / (n + 1);
      // point on the quadratic stem
      const px = (1 - t) ** 2 * x + 2 * (1 - t) * t * cx + t * t * ex;
      const py = (1 - t) ** 2 * -10 + 2 * (1 - t) * t * len * .55 + t * t * len;
      const side = i % 2 ? 1 : -1;
      const l = 30 + 26 * Math.sin(Math.PI * t);
      // leaves hang down and outward, steeper further down the branch
      const a = 90 - side * (62 - 34 * t);
      s += `<g transform="translate(${px.toFixed(1)} ${py.toFixed(1)}) rotate(${a.toFixed(1)})">${leaf(l, 6 + 2 * Math.sin(Math.PI * t), fill)}</g>`;
    }
    // a last leaf at the tip
    s += `<g transform="translate(${ex} ${len}) rotate(${90 - lean / 8})">${leaf(40, 6, fill)}</g>`;
    return s;
  };

  // Fuller at the sides, sparse over the middle, so the heading stays clear.
  // [x as a share of the width, length, lean, colour, opacity]
  const BRANCHES = [
    [.02, 300, 18, '#8fa27e', .42], [.07, 210, -12, '#a3ab84', .36], [.12, 340, 24, '#7f9473', .32],
    [.19, 170, -8, '#bfae86', .34], [.27, 120, 10, '#9fb093', .28],
    [.55, 110, -10, '#a3ab84', .24], [.68, 150, 12, '#9fb093', .3],
    [.8, 260, -20, '#8fa27e', .36], [.87, 190, 14, '#bfae86', .32], [.93, 320, -16, '#7f9473', .4], [.985, 230, 8, '#a3ab84', .34],
  ];

  const draw = () => {
    const w = document.documentElement.clientWidth;
    const narrow = w < 760;
    let s = '';
    for (const [fx, len, lean, c, o] of BRANCHES) {
      if (narrow && fx > .3 && fx < .7) continue;
      s += `<g opacity="${o}">${branch(fx * w, len * (narrow ? .6 : 1), lean, c)}</g>`;
    }
    svg.setAttribute('viewBox', `0 0 ${w} 420`);
    svg.setAttribute('width', w);
    svg.innerHTML = s;
  };

  const svg = document.createElementNS(NS, 'svg');
  svg.setAttribute('class', 'leaves');
  svg.setAttribute('aria-hidden', 'true');
  svg.setAttribute('height', 420);
  draw();
  document.body.prepend(svg);
  let t;
  addEventListener('resize', () => { clearTimeout(t); t = setTimeout(draw, 150); });
})();
