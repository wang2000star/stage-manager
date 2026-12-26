const demo = document.querySelector('.demo');
const label = demo.querySelector('b');
const buttons = demo.querySelectorAll('button');
for (const button of buttons) {
  button.addEventListener('click', () => {
    if (demo.dataset.scene === button.dataset.i) return;
    for (const item of buttons) item.setAttribute('aria-pressed', String(item === button));
    demo.dataset.scene = button.dataset.i;
    label.textContent = button.textContent;
    if (!matchMedia('(prefers-reduced-motion: reduce)').matches) {
      const stage = demo.querySelector('.stage');
      stage.getAnimations().forEach(a => a.cancel());
      stage.animate([{opacity: .3, transform:'translateX(-22%) scale(.78)'},{opacity:1,transform:'none'}],
        {duration: 270, easing: 'cubic-bezier(.18,.78,.22,1)'});
    }
  });
}
