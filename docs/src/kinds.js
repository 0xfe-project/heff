document.addEventListener('DOMContentLoaded', () => {
  document.querySelectorAll('starlight-toc a[href^="#"], mobile-starlight-toc a[href^="#"]').forEach((link) => {
    const heading = document.getElementById(decodeURIComponent(link.hash.slice(1)));
    const kind = heading && heading.dataset.kind;
    if (!kind) return;
    const label = document.createElement('span');
    label.className = 'hf-kind';
    label.textContent = kind;
    link.append(label);
  });
});
