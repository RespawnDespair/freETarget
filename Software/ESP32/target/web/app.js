import { connect } from './api.js';
import { button, fill, h, lang, setLang, t, toast } from './ui.js';
import { showCardEdit } from './card_edit.js';
import { duoStatus, modeOf, showDuo, targetName } from './duo.js';
import { showFigureEdit } from './figure_edit.js';
import { showHistory } from './history.js';
import { showMics } from './mics.js';
import { photosFrom } from './photos.js';
import { showAlign, showSettings } from './settings.js';
import { showSession } from './session.js';
import { showShoot } from './shoot.js';

const main = document.getElementById('main'), head = document.getElementById('head'), notice = document.getElementById('notice'), which = document.getElementById('which');
const VIEWS = { shoot: showShoot, history: showHistory, settings: showSettings, session: showSession, edit: showCardEdit, figures: showFigureEdit, mics: showMics, align: showAlign };
const TITLES = { history: () => t('history'), settings: () => t('settings'), session: () => t('new_session'), edit: () => t('card_edit'), figures: () => t('figure_card'), mics: () => t('microphones'), align: () => t('align') };
const FOR_EITHER = ['history', 'settings', 'session'];            // here you can go to the same page of the other target
const builtIn = new Map();                                       // cards of the firmware: the same on both targets

// Everything a view needs to know of one target.
function makeTarget(base) {
  const { ask, act, follow } = connect(base);
  const app = {
    base, ask, follow, send: act, state: null, cards: new Map(builtIn), own: new Set(), ownRev: undefined, connected: true, partner: null,
    // Tells the target; shows what went wrong, if anything. True when it worked.
    async act(what, more) {
      const error = await act(what, more);
      if (error) toast(t('error_' + error));
      return !error;
    },
    go: (name) => go(app, name),
    cardName: (card) => card?.name?.[lang()] ?? card?.id ?? '',
    // The cards the user made: only fetched when they have changed.
    async loadOwn(rev) {
      if (rev === app.ownRev) return;
      const cards = await ask('/api/cards');
      for (const id of app.own) app.cards.delete(id);
      app.own = new Set(cards.map((c) => c.id));
      for (const c of cards) app.cards.set(c.id, c);
      app.ownRev = rev;
    },
  };
  return app;
}

const first = makeTarget('');
let current = first, name = '', view = null, duo = false, endPartner = () => {};

function go(app, to) {
  current = app;
  if (location.hash.slice(1) !== to) { location.hash = to; return; }
  view?.leave?.();
  name = to;
  duo = name === 'shoot' && !!first.partner;
  main.replaceChildren();
  main.className = duo ? 'duo' : name;
  view = duo ? showDuo([first, first.partner], main) : VIEWS[name](current, main);
  scrollTo(0, 0);
  render();
}

const otherLanguage = () => {
  const change = (l) => { setLang(l); go(current, name); };
  return lang() === 'nl' ? button('English', () => change('en'), { class: 'plain', lang: 'en' }) : button('Nederlands', () => change('nl'), { class: 'plain', lang: 'nl' });
};

// from: the target with news. Its own page need not be on the screen.
function render(from) {
  const s = current.state;
  document.title = t('title');
  const { mode, text } = duo ? duoStatus(first) : { mode: modeOf(current), text: !current.connected ? t('no_connection') : s ? t('mode_' + modeOf(current)) : t('connecting') };
  document.body.dataset.mode = mode;
  const status = h('p', { class: 'status', role: 'status' }, h('span', { class: 'light', 'aria-hidden': 'true' }), text);
  fill(head, name && name !== 'shoot'
    ? [button(t('back'), () => go(current, ['mics', 'align', 'edit', 'figures'].includes(name) ? 'settings' : 'shoot'), { class: 'plain' }), h('h1', {}, TITLES[name]()), name === 'settings' && otherLanguage()]
    : [status, h('nav', {}, button(t('history'), () => go(current, 'history'), { class: 'plain' }), button(t('settings'), () => go(current, 'settings'), { class: 'plain' }))]);
  const both = first.partner && !duo && name ? [first, first.partner] : [];
  fill(which, FOR_EITHER.includes(name)
    ? both.map((x, i) => button(targetName(x), () => go(x, name), { 'aria-pressed': String(x === current), 'data-key': `target${i}` }))
    : both.length > 0 && name !== 'shoot' && h('strong', {}, targetName(current)));
  const messages = [];
  if (name !== 'shoot' && ['lost', 'stopped'].includes(mode)) messages.push([status, mode]);
  for (const x of duo ? [first, first.partner] : [current]) {
    const say = (words) => (duo ? `${targetName(x)}: ${words}` : words);
    if (x.state?.fault) messages.push([say(t('fault_' + x.state.fault.code, { mic: [...x.state.fault.mic].map((c) => t('corner_' + c)).join(', ') })), 'fault']);
    if (x.state?.history_full) messages.push([say(t('history_full')), 'fault']);
  }
  fill(notice, messages.map(([words, kind]) => h('p', { class: 'notice ' + kind }, words)));
  if (s && (!from || duo || from === current)) view?.update();
}

function watch(app, then) {
  return app.follow(async (state) => { await app.loadOwn(state.cards); app.state = state; then?.(); render(app); }, (ok) => { if (ok !== app.connected) { app.connected = ok; render(app); } });
}

// The target next to this one comes and goes.
function findPartner() {
  const link = first.state.link, base = link?.role === 'leader' ? `//${link.address}` : null;
  if (base === (first.partner?.base ?? null)) return;
  const old = first.partner;
  endPartner();
  first.partner = base && makeTarget(base);
  photosFrom(base ? ['', base] : ['']);
  endPartner = base ? watch(first.partner) : () => {};
  if (name === 'shoot' || current === old) go(current === old && first.partner ? first.partner : first, name);
}

setLang(lang());
const wanted = () => (location.hash.slice(1) in VIEWS ? location.hash.slice(1) : 'shoot');
addEventListener('hashchange', () => { if (location.hash.slice(1) !== wanted()) history.replaceState(null, '', '#' + wanted()); go(current, wanted()); });
render();
(async () => {
  for (;;) {
    try {
      for (const id of await first.ask('/cards/index.json')) builtIn.set(id, await first.ask(`/cards/${id}.json`));
      break;
    } catch { await new Promise((r) => setTimeout(r, 1000)); }
  }
  first.cards = new Map(builtIn);
  if (location.hash.slice(1) !== wanted()) history.replaceState(null, '', '#' + wanted());
  go(first, wanted());
  watch(first, findPartner);
})();
