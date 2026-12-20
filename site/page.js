// The header turns into a paper strip once the page is scrolled.
(() => {
  const top = document.querySelector('.top');
  if (!top) return;
  const update = () => top.classList.toggle('stuck', scrollY > 8);
  addEventListener('scroll', update, { passive: true });
  update();
})();
