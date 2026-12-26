const demo = document.querySelector('.demo');
const buttons = [...demo.querySelectorAll('button')];
const groups = [...demo.querySelectorAll('.stage')];
const reduced = matchMedia('(prefers-reduced-motion: reduce)');
const running = new Map();

function move(index, expand) {
  const view = groups[index];
  const previous = running.get(view);
  let current;
  if (previous) {
    // A quick second click starts from the visible frame, including its opacity.
    const style = getComputedStyle(view);
    current = { transform: style.transform, opacity: style.opacity };
    previous.cancel();
    running.delete(view);
  }
  if (reduced.matches || !view.animate) {
    view.hidden = !expand;
    return;
  }
  view.hidden = false;
  const from = buttons[index].querySelector('span').getBoundingClientRect();
  const to = view.getBoundingClientRect();
  const dx = from.left - to.left + (from.width - to.width) / 2;
  const dy = from.top - to.top + (from.height - to.height) / 2;
  const scale = Math.min(from.width / to.width, from.height / to.height);
  const small = { transform: 'translate(' + dx + 'px,' + dy + 'px) scale(' + scale + ')', opacity: 0 };
  const full = { transform: 'none', opacity: 1 };
  const animation = view.animate([current || (expand ? small : full), expand ? full : small], {
    duration: expand ? 235 : 210,
    easing: expand ? 'cubic-bezier(.18,.76,.24,1)' : 'cubic-bezier(.36,0,.42,1)',
    fill: 'both'
  });
  running.set(view, animation);
  animation.onfinish = () => {
    if (running.get(view) !== animation) return;
    view.hidden = !expand;
    running.delete(view);
    animation.cancel();
  };
}

for (const [index, button] of buttons.entries()) {
  button.addEventListener('click', () => {
    const old = Number(demo.dataset.scene);
    if (old === index) return;
    buttons[old].setAttribute('aria-pressed', 'false');
    button.setAttribute('aria-pressed', 'true');
    demo.dataset.scene = String(index);
    move(old, false);
    move(index, true);
  });
}
