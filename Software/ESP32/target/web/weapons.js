// Weapons: how they are called, choosing one, adding and changing them.
import { act } from './api.js';
import { button, confirm, dialog, h, number, parse, t } from './ui.js';

const TYPES = ['break_barrel', 'pcp', 'co2', 'pump', 'other'], CALIBRES = [4.5, 5.5, 6.35];

export const weaponLabel = (w) => w.name || `${number(w.calibre, 2)} mm`;
export const weaponDetail = (w) => `${t('type_' + w.type)} · ${number(w.calibre, 2)} mm`;
export const weaponOf = (state, shooter) => state.weapons.find((w) => w.id === shooter.weapon) ?? state.weapons[0];

// Sends a new shooter or weapon, and waits until it is in the state: only then its number is known.
async function add(app, list, what, more) {
  const known = new Set(app.state[list].map((x) => x.id)), error = await act(what, more);
  for (let i = 0; !error && i < 60; i++) {
    const fresh = app.state[list].find((x) => !known.has(x.id));
    if (fresh) return { id: fresh.id };
    await new Promise((r) => setTimeout(r, 50));
  }
  return { error: error ?? 'connection' };
}

// A dialog with a form that stays open, with what you typed, until the target has accepted it.
function formDialog(title, fields, send, more = []) {
  dialog(title, (close) => {
    const wrong = h('p', { class: 'warning', role: 'alert', hidden: true });
    return h('form', { class: 'stack', onsubmit: async (e) => {
      e.preventDefault();
      const error = await send();
      if (!error) { close(); return; }
      wrong.textContent = t('error_' + error);
      wrong.hidden = false;
    } }, fields, wrong, h('button', { class: 'main' }, t('save')), more.map((make) => make(close)), button(t('cancel'), close));
  });
}
const field = (label, input) => h('label', { class: 'field' }, h('span', {}, label), input);

export function addShooter(app, done) {
  const name = h('input', { maxlength: 24, autocomplete: 'off', 'data-key': 'shooter_name' });
  formDialog(t('add_shooter'), [field(t('name'), name)], async () => {
    const { id, error } = await add(app, 'shooters', 'shooter_add', { name: name.value.trim() });
    if (id) done?.(id);
    return error;
  });
}

// Without a weapon: a new one.
export function editWeapon(app, w, done) {
  const name = h('input', { value: w?.name ?? '', maxlength: 24, autocomplete: 'off', 'data-key': 'weapon_name' });
  const type = h('select', { 'data-key': 'weapon_type' }, TYPES.map((x) => h('option', { value: x, selected: x === (w?.type ?? TYPES[0]) }, t('type_' + x))));
  const usual = !w || CALIBRES.includes(w.calibre), own = h('input', { inputmode: 'decimal', value: usual ? '' : number(w.calibre, 2), autocomplete: 'off', 'data-key': 'own_calibre' });
  const ownField = field(t('own_calibre'), own);
  ownField.hidden = usual;
  const calibre = h('select', { 'data-key': 'weapon_calibre', onchange: () => { ownField.hidden = calibre.value !== 'own'; } },
    CALIBRES.map((c) => h('option', { value: c, selected: c === (w?.calibre ?? CALIBRES[0]) }, `${number(c, 2)} mm`)), h('option', { value: 'own', selected: !usual }, t('own_calibre')));
  formDialog(w ? t('edit_weapon') : t('add_weapon'), [field(t('name'), name), field(t('weapon_type'), type), field(t('calibre'), calibre), ownField], async () => {
    const value = { name: name.value.trim(), type: type.value, calibre: calibre.value === 'own' ? parse(own.value) : Number(calibre.value) };
    if (w) return act('weapon_edit', { weapon: w.id, ...value });
    const { id, error } = await add(app, 'weapons', 'weapon_add', value);
    if (id) done?.(id);
    return error;
  }, w && app.state.weapons.length > 1 ? [(close) => button(t('remove_weapon'), () => { close(); confirm(t('remove_weapon_sure', { name: weaponLabel(w) }), t('remove_weapon'), () => app.act('weapon_remove', { weapon: w.id })); })] : []);
}

export const weaponButton = (w, onclick, more = {}) => h('button', { type: 'button', class: 'choice', 'data-key': `weapon${w.id}`, onclick, ...more }, h('span', {}, weaponLabel(w), h('small', {}, weaponDetail(w))));

// One tap chooses. note: what choosing does, if that needs saying.
export function pickWeapon(app, current, pick, note) {
  const choose = (id) => { if (id !== current) pick(id); };
  dialog(t('which_weapon'), (close) => h('div', { class: 'stack' },
    app.state.weapons.map((w) => weaponButton(w, () => { close(); choose(w.id); }, { 'aria-pressed': String(w.id === current) })),
    note && h('p', { class: 'hint' }, note),
    button(t('add_weapon'), () => { close(); editWeapon(app, null, choose); }), button(t('cancel'), close)));
}
