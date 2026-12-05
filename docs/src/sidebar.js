document.addEventListener('DOMContentLoaded', () => {
  const scroller = document.getElementById('starlight__sidebar');
  const current = scroller && scroller.querySelector('[aria-current="page"]');
  if (!current) return;
  const box = scroller.getBoundingClientRect();
  const at = current.getBoundingClientRect();
  if (at.top >= box.top && at.bottom <= box.bottom) return;
  scroller.scrollTop += at.top - box.top - (box.height - at.height) / 2;
});
