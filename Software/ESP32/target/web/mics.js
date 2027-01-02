import { button, fill, h, t } from './ui.js';

export function showMics(app, main) {
  const intro = h('p', { class: 'hint' }), control = h('div', {}), corners = h('div', { class: 'corners' }), below = h('div', { class: 'stack' });
  let here = true, sounds = null, flash = {};
  main.append(intro, control, corners, below);
  const ky = () => app.state?.settings.MIC === 'KY-037';        // counts pulses; the INMP441 measures how loud it was
  const testing = () => app.state?.mode === 'testing';

  async function poll() {
    if (!here) return;
    try {
      const m = await app.ask('/api/mics'), now = Date.now();
      if (sounds !== null && m.sounds > sounds) for (const x of m.mics) if (ky() ? x.pulses : x.first) flash[x.corner] = now;
      sounds = m.sounds;
      fill(corners, ['N', 'E', 'W', 'S'].map((c) => {              // as seen from the front: top row, then bottom row
        const x = m.mics.find((y) => y.corner === c), on = x.active || now - (flash[c] ?? 0) < 1000;
        return h('div', { class: on ? 'mic on' : 'mic' }, h('strong', {}, t('corner_' + c)), h('span', {}, !on ? t('mic_quiet') : ky() ? t('mic_active') : t('mic_first')),
          h('small', {}, ky() ? t('mic_pulses', { n: x.pulses }) : t('mic_loud', { n: x.pulses })), h('small', {}, t('mic_missing', { n: x.missing })), h('small', {}, t('mic_alone', { n: x.alone })));
      }));
      fill(below, m.soft > 0 && h('p', { class: 'hint' }, t('mics_soft', { n: m.soft })), h('h2', {}, t('recordings')), h('p', { class: 'hint' }, t('recordings_hint')), h('a', { class: 'button', href: `${app.base}/api/recordings`, download: 'recordings.jsonl', 'data-key': 'recordings' }, t('download_recordings')),
        m.restarts > 0 && h('p', { class: 'warning' }, t('restarts', { n: m.restarts, why: t('reset_' + m.last_reset) })));
    } catch { /* the top of the page says that there is no connection */ }
    setTimeout(poll, 300);
  }
  poll();
  return {
    update() {
      intro.textContent = testing() ? (ky() ? t('test_hint_ky') : t('test_hint')) : t('mics_idle_hint');
      fill(control, testing() ? button(t('stop_test'), () => app.act('stop'), { class: 'main' }) : button(t('test_mics'), () => { sounds = null; app.act('test'); }, { class: 'main' }));
    },
    leave() { here = false; if (testing()) app.act('stop'); },
  };
}
