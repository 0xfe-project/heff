(() => {
  let pop = null;
  let shown = null;
  const hide = () => {
    if (!shown) return;
    document.querySelectorAll('.hf-same').forEach((el) => el.classList.remove('hf-same'));
    if (pop) pop.hidden = true;
    shown = null;
  };
  const show = (el) => {
    shown = el;
    const key = el.dataset.key;
    document.querySelectorAll('.heff-code .hf-ref').forEach((other) => {
      if (other.dataset.key === key) other.classList.add('hf-same');
    });
    if (!el.dataset.sig) return;
    if (!pop) {
      pop = document.createElement('div');
      pop.className = 'hf-pop';
      pop.setAttribute('role', 'tooltip');
      document.body.append(pop);
    }
    pop.textContent = el.dataset.sig;
    pop.hidden = false;
    const at = el.getBoundingClientRect();
    const width = pop.offsetWidth;
    const left = Math.max(8, Math.min(at.left, document.documentElement.clientWidth - width - 8));
    const below = at.bottom + 6 + pop.offsetHeight < window.innerHeight;
    pop.style.left = `${left + window.scrollX}px`;
    pop.style.top = `${(below ? at.bottom + 6 : at.top - 6 - pop.offsetHeight) + window.scrollY}px`;
  };
  const follow = (event) => {
    const el = event.target instanceof Element ? event.target.closest('.heff-code .hf-ref') : null;
    if (el === shown) return;
    hide();
    if (el) show(el);
  };
  document.addEventListener('mouseover', follow);
  document.addEventListener('focusin', follow);
  document.addEventListener('scroll', hide, { passive: true });
})();
