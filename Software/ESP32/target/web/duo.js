// Two targets next to each other: both cards at once, and whose turn it is. Only that one listens, or both when they shoot at the same time.
import { shooterLabel } from './card_view.js';
import { scoreOf, showShoot } from './shoot.js';
import { button, fill, h, t } from './ui.js';

export const targetName = (app) => app.state?.settings.NAME_TEXT ?? app.leader?.state?.link?.name ?? t('title');

const shooterOf = (app) => app.state?.shooters.find((x) => x.id === app.state.active);
const person = (app) => shooterOf(app)?.name || targetName(app);

// lost, stopped, testing, ready (it listens), hit (counted, the turn is passing on), heard (no position) or waiting.
export function modeOf(app) {
  const s = app.state;
  if (!app.connected || !s) return 'lost';
  if (s.mode !== 'ready' || !s.link || s.link.phase === 'listen') return s.mode;
  return s.link.phase === 'wait' ? 'waiting' : s.link.phase;
}

// White: it listens. Green: counted. Red: it does not listen, whatever the reason.
const COLOUR = { ready: 'white', hit: 'green' };

const together = (first) => first.state?.link?.together === true;
const turnOf = (first) => (first.state?.link?.mine === false ? first.partner : first);

export function duoStatus(first) {
  const modes = [first, first.partner].map(modeOf);
  if (modes[0] === 'lost') return { mode: 'lost', text: t('no_connection') };
  if (modes.every((m) => m === 'stopped')) return { mode: 'stopped', text: t('both_stopped') };
  if (together(first)) {
    const out = [first, first.partner].filter((x, i) => modes[i] === 'lost' || modes[i] === 'stopped');
    if (out.length === 2) return { mode: 'stopped', text: t('both_stopped') };
    if (out.length === 1) return { mode: 'waiting', text: `${targetName(out[0])}: ${t('duo_' + modeOf(out[0]))}` };
    return { mode: 'ready', text: t('both_shoot') };
  }
  const next = turnOf(first), mode = modeOf(next);                // nobody listens when that one is away or stopped
  if (mode === 'lost' || mode === 'stopped') return { mode: 'waiting', text: `${targetName(next)}: ${t('duo_' + mode)}` };
  return { mode: 'ready', text: t('turn_of', { name: person(next) }) };
}

let chosen = 0;                                  // on a phone: the card you are looking at

export function showDuo(apps, main) {
  const [first, second] = apps;
  second.leader = first;
  const panes = apps.map((app) => {
    const strip = h('div', { class: 'strip' }), body = h('div', { class: 'body' });
    return { app, strip, body, view: showShoot(app, body, true), place: h('section', { class: 'pane' }, strip, body) };
  });
  const choose = h('div', { class: 'choose' }), bar = h('div', { class: 'bar' });
  main.append(choose, h('div', { class: 'panes' }, panes.map((p) => p.place)), bar);

  function words(app, mode) {
    const link = app.state?.link;
    if (mode === 'lost') return first.state?.link?.connected === false || app === first ? t('duo_lost') : t('connecting');
    if (mode === 'ready') return t('duo_shoot');
    if (mode === 'hit') return t('duo_counted');
    if (mode === 'heard') return t('duo_heard');
    if (mode !== 'waiting') return mode === 'stopped' ? t('duo_stopped') : t('mode_' + mode);
    if (app === second && !link.connected) return t('duo_lost');
    return link.mine || link.together ? t('duo_quiet') : t('duo_wait', { name: person(app === first ? second : first) });
  }

  function update() {
    for (const { app, strip, body, view } of panes) {
      const mode = modeOf(app), mine = turnOf(first) === app;
      strip.className = `strip ${COLOUR[mode] ?? 'red'}`;
      fill(strip, h('span', { class: 'light', 'aria-hidden': 'true' }), h('div', { role: 'status' }, h('strong', {}, targetName(app)), h('span', {}, words(app, mode))),
        !mine && !together(first) && (app === first || first.state?.link?.connected) && button(t('give_turn'), () => first.act('turn', { mine: app === first }), { 'aria-label': t('give_turn_to', { name: person(app) }) }));
      body.hidden = !app.state;
      if (app.state) view.update();
    }
    fill(choose, panes.map(({ app, place }, i) => {
      place.classList.toggle('chosen', i === chosen);
      const shooter = shooterOf(app);
      return h('button', { type: 'button', 'aria-pressed': String(i === chosen), 'data-key': `pane${i}`, onclick: () => { chosen = i; update(); } },
        h('span', { class: `light ${COLOUR[modeOf(app)] ?? 'red'}`, 'aria-hidden': 'true' }), h('span', {}, shooter?.name ? shooterLabel(shooter, t) : targetName(app)), shooter && h('strong', {}, scoreOf(app, shooter).total));
    }));
    const live = apps.filter((x) => x.connected && x.state), all = (what) => () => Promise.all(live.map((x) => x.act(what)));
    fill(bar, live.some((x) => x.state.mode !== 'stopped') ? button(t('stop_both'), all('stop'), { class: 'stop' })
      : live.length > 0 && [h('p', { class: 'careful' }, t('not_safe')), button(t('start_both'), all('start'), { class: 'main' })]);
  }
  return { update };
}
