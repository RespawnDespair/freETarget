import { act, ask, follow } from './api.js';
import { button, fill, h, lang, setLang, t, toast } from './ui.js';
import { showCardEdit } from './card_edit.js';
import { showFigureEdit } from './figure_edit.js';
import { showHistory } from './history.js';
import { showMics } from './mics.js';
import { showAlign, showSettings } from './settings.js';
import { showSession } from './session.js';
import { showShoot } from './shoot.js';

const main = document.getElementById('main'), head = document.getElementById('head'), notice = document.getElementById('notice');
const VIEWS = { shoot: showShoot, history: showHistory, settings: showSettings, session: showSession, edit: showCardEdit, figures: showFigureEdit, mics: showMics, align: showAlign };
const TITLES = { history: () => t('history'), settings: () => t('settings'), session: () => t('new_session'), edit: () => t('card_edit'), figures: () => t('figure_card'), mics: () => t('microphones'), align: () => t('align') };

const app = {
  state: null, cards: new Map(), own: new Set(), ownRev: undefined, connected: true, name: '', view: null,
  // Tells the target; shows what went wrong, if anything. True when it worked.
  async act(what, more) {
    const error = await act(what, more);
    if (error) toast(t('error_' + error));
    return !error;
  },
  go(name) {
    if (location.hash.slice(1) !== name) { location.hash = name; return; }
    app.view?.leave?.();
    app.name = name;
    main.replaceChildren();
    main.className = name;
    app.view = VIEWS[name](app, main);
    scrollTo(0, 0);
    render();
  },
};

const otherLanguage = () => (lang() === 'nl' ? button('English', () => app.setLang('en'), { class: 'plain', lang: 'en' }) : button('Nederlands', () => app.setLang('nl'), { class: 'plain', lang: 'nl' }));

function render() {
  const s = app.state;
  document.title = t('title');
  const mode = !app.connected ? 'lost' : s ? s.mode : 'lost';
  document.body.dataset.mode = mode;
  const status = h('p', { class: 'status', role: 'status' }, h('span', { class: 'light', 'aria-hidden': 'true' }),
    !app.connected ? t('no_connection') : s ? t('mode_' + s.mode) : t('connecting'));
  fill(head, app.name && app.name !== 'shoot'
    ? [button(t('back'), () => app.go(['mics', 'align', 'edit', 'figures'].includes(app.name) ? 'settings' : 'shoot'), { class: 'plain' }), h('h1', {}, TITLES[app.name]()), app.name === 'settings' && otherLanguage()]
    : [status, h('nav', {}, button(t('history'), () => app.go('history'), { class: 'plain' }), button(t('settings'), () => app.go('settings'), { class: 'plain' }))]);
  const messages = [];
  if (app.name !== 'shoot' && (mode === 'lost' || mode === 'stopped')) messages.push([status, mode]);
  if (s?.fault) messages.push([t('fault_' + s.fault.code, { mic: [...s.fault.mic].map((c) => t('corner_' + c)).join(', ') }), 'fault']);
  if (s?.history_full) messages.push([t('history_full'), 'fault']);
  fill(notice, messages.map(([text, kind]) => h('p', { class: 'notice ' + kind }, text)));
  if (s) app.view?.update();
}

async function load() {
  const ids = await ask('/cards/index.json');
  for (const id of ids) app.cards.set(id, await ask(`/cards/${id}.json`));
}

// The cards the user made: only fetched when they have changed.
async function loadOwn(rev) {
  if (rev === app.ownRev) return;
  const cards = await ask('/api/cards');
  for (const id of app.own) app.cards.delete(id);
  app.own = new Set(cards.map((c) => c.id));
  for (const c of cards) app.cards.set(c.id, c);
  app.ownRev = rev;
}

app.cardName = (card) => card?.name?.[lang()] ?? card?.id ?? '';
app.setLang = (l) => { setLang(l); app.go(app.name); };
setLang(lang());
addEventListener('hashchange', () => app.go(location.hash.slice(1) in VIEWS ? location.hash.slice(1) : 'shoot'));
render();
(async () => {
  for (;;) {
    try { await load(); break; } catch { await new Promise((r) => setTimeout(r, 1000)); }
  }
  app.name = location.hash.slice(1) in VIEWS ? location.hash.slice(1) : 'shoot';
  if (location.hash.slice(1) !== app.name) history.replaceState(null, '', '#' + app.name);
  app.go(app.name);
  follow(async (state) => { await loadOwn(state.cards); app.state = state; render(); }, (ok) => { if (ok !== app.connected) { app.connected = ok; render(); } });
})();
