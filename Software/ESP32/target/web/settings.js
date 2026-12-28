import { cardPicture, createCardView, shooterLabel } from './card_view.js';
import { shiftCard } from './scoring.js';
import { scoreOf } from './shoot.js';
import { button, confirm, fill, h, number, t, toast } from './ui.js';

const TEST_FRAME = { SENSOR: 260, Z_OFFSET: 13, OPENING: 130, ROUND: false, MIC_ORDER: 'ENSW' };
const BOX = { SENSOR: 300, Z_OFFSET: 13, OPENING: 140, ROUND: true, MIC_ORDER: 'NESW' };

// Ordered by how often you need them: every time first, once and for all last.
const TABS = { shooters: () => t('shooters'), measuring: () => t('shooting'), cards: () => t('card_types'), target: () => t('title') };
let tab = 'shooters';                          // stays the same when you come back from Align or the microphones

const section = (title, ...content) => h('section', {}, title && h('h2', {}, title), ...content);
const hint = (text) => h('p', { class: 'hint' }, text);
const field = (label, input, note) => h('label', { class: 'field' }, h('span', {}, label), input, note && h('small', {}, note));
const parse = (text) => (text.trim() === '' ? NaN : Number(text.trim().replace(',', '.')));

export function showSettings(app, main) {
  let card = null, behind = false, pressed = false;
  const drafts = {};                          // typed but not sent yet: survives a redraw
  const draft = (key, value = '') => ({ value: drafts[key] ?? value, 'data-key': key, oninput: (e) => { drafts[key] = e.target.value; } });

  // A number that is saved when you leave the field. Not accepted: the old value comes back.
  function numberField(label, value, save, note, key = label) {
    const input = h('input', { inputmode: 'decimal', value: number(value, 2), 'data-key': key, autocomplete: 'off', onfocus: () => input.select(),
      onchange: async () => {
        const v = parse(input.value);
        if (Number.isFinite(v) ? await save(v) : (toast(t('error_bad_value')), false)) toast(t('saved'));
        else input.value = number(value, 2);
      } });
    return field(label, input, note);
  }
  const setting = (key, label, note) => numberField(label, app.state.settings[key], (v) => app.act('set', { [key]: v }), note, key);

  function shooters() {
    const s = app.state, name = h('input', { ...draft('new'), maxlength: 24, 'aria-label': t('name'), placeholder: t('name'), autocomplete: 'off' });
    return section(null,
      h('ul', { class: 'rows' }, s.shooters.map((x) => {
        const label = shooterLabel(x, t);
        const rename = h('input', { value: x.name, maxlength: 24, placeholder: label, 'aria-label': `${t('name')} ${x.id}`, 'data-key': `name${x.id}`, autocomplete: 'off',
          onchange: async () => { if (!(await app.act('shooter_rename', { shooter: x.id, name: rename.value.trim() }))) rename.value = x.name; } });
        return h('li', {}, rename, s.shooters.length > 1 && h('label', { class: 'check' }, h('input', { type: 'checkbox', checked: !x.away, 'data-key': `away${x.id}`, 'aria-label': t('joins_in', { name: label }),
          onchange: (e) => app.act('shooter_away', { shooter: x.id, on: !e.target.checked }) })),
        s.shooters.length > 1 && button('×', () => confirm(t('remove_shooter_sure', { name: label }), t('remove_shooter', { name: label }), () => app.act('shooter_remove', { shooter: x.id })), { 'aria-label': t('remove_shooter', { name: label }), 'data-key': `del${x.id}` }));
      })),
      s.shooters.length > 1 && hint(t('tick_hint')),
      h('form', { class: 'row', onsubmit: async (e) => { e.preventDefault(); if (name.value.trim() && (await app.act('shooter_add', { name: name.value.trim() }))) { delete drafts.new; name.blur(); update(true); } } },
        name, h('button', {}, t('add_shooter'))),
      s.shooters.length > 1 && numberField(t('magazine_size'), s.magazine, (v) => app.act('magazine', { size: v }), t('magazine_hint'), 'magazine'));
  }

  function print(c) {
    const s = app.state, near = { left: 0, right: 0, top: 0, bottom: 0 }, first = c.targets[0];
    const now = s.margins[card] ?? { ...near, left: c.width / 2 + first.x, right: c.width / 2 - first.x, top: c.height / 2 - first.y, bottom: c.height / 2 + first.y };
    const side = (key, label) => numberField(label, now[key], (v) => app.act('margins', { card, [key]: v }), null, 'side' + key);
    return h('div', { class: 'stack' }, hint(t('card_print_hint')),
      h('div', { class: 'grid' }, side('left', t('left')), side('right', t('right')), side('top', t('top')), side('bottom', t('bottom'))));
  }

  // All cards the target knows; the chosen one shows where its print is on the paper.
  function cards() {
    return section(null, hint(t('card_types_hint')), [...app.cards.values()].flatMap((c) => [
      h('button', { type: 'button', class: 'choice', 'aria-expanded': String(c.id === card), 'data-key': c.id, onclick: () => { card = c.id; show(); } },
        cardPicture(shiftCard(c, app.state.margins[c.id])), h('span', {}, app.cardName(c), h('small', {}, `${number(c.width, 0)} × ${number(c.height, 0)} mm`))),
      c.id === card && print(c)]));
  }

  // Leaving a field saves it, also when the tap goes to another tab or card.
  function show() {
    if (main.contains(document.activeElement) && document.activeElement.matches('input')) document.activeElement.blur();
    update(true);
  }

  function wifi() {
    const s = app.state, name = h('input', { ...draft('target', s.settings.NAME_TEXT), maxlength: 20, autocomplete: 'off', autocapitalize: 'characters' });
    const password = h('input', { ...draft('password'), type: 'text', maxlength: 63, autocomplete: 'off', autocapitalize: 'none', spellcheck: 'false' });
    const change = (more) => confirm(t('wifi_sure', { name: more.NAME_TEXT ?? s.settings.NAME_TEXT }), t('change_wifi'), async () => { if (await app.act('set', more)) { delete drafts.password; delete drafts.target; toast(t('saved')); update(true); } });
    const place = section(t('wifi'), s.open ? h('p', { class: 'warning' }, t('wifi_open')) : hint(t('wifi_closed')),
      h('form', { class: 'stack', onsubmit: (e) => { e.preventDefault(); change({ NAME_TEXT: name.value.trim(), ...(password.value && { WIFI_PWD: password.value }) }); } },
        field(t('target_name'), name), field(s.open ? t('password') : t('password_new'), password, t('password_hint')), h('button', {}, t('change_wifi'))),
      !s.open && button(t('remove_password'), () => change({ WIFI_PWD: '' })));
    place.className = 'wifi';
    return place;
  }

  function frame() {
    const s = app.state.settings, use = (values) => async () => { if (await app.act('set', values)) toast(t('saved')); };
    const same = (f) => Object.entries(f).every(([k, v]) => s[k] === v);
    const order = h('input', { value: s.MIC_ORDER, maxlength: 4, autocapitalize: 'characters', autocomplete: 'off', 'data-key': 'order',
      onchange: async () => { if (await app.act('set', { MIC_ORDER: order.value.trim().toUpperCase() })) toast(t('saved')); else order.value = s.MIC_ORDER; } });
    return section(t('frame'), hint(t('frame_hint')),
      h('div', { class: 'row' }, button(t('test_frame'), use(TEST_FRAME), { 'aria-pressed': String(same(TEST_FRAME)) }), button(t('box'), use(BOX), { 'aria-pressed': String(same(BOX)) })),
      setting('SENSOR', t('sensor')), setting('Z_OFFSET', t('depth')), setting('OPENING', t('opening')),
      h('label', { class: 'check wide' }, h('input', { type: 'checkbox', checked: s.ROUND, 'data-key': 'round', onchange: (e) => app.act('set', { ROUND: e.target.checked }) }), t('round')), field(t('order'), order));
  }

  function update(force) {
    const typing = main.contains(document.activeElement) && document.activeElement.matches('input:not([type=checkbox])');
    behind = (typing || pressed) && force !== true;       // do not take a field or a button away from under someone's fingers
    if (behind) return;
    const s = app.state, me = s.shooters.find((x) => x.id === s.active), counted = me.card.shots.filter((x) => x.counted && !x.removed).length;
    const content = {
      shooters: () => [shooters()],
      measuring: () => [section(null, setting('TEMPERATURE', t('temperature'), t('temperature_hint')), setting('CALIBRE', t('calibre'))),
        section(t('align'), hint(t('align_hint')), counted < 5 && hint(t('align_needs', { n: counted })), button(t('align'), () => app.go('align'), { disabled: counted < 5 }),
          h('div', { class: 'grid' }, setting('X_OFFSET', t('x_offset')), setting('Y_OFFSET', t('y_offset')))), hint(t('accuracy_hint'))],
      cards: () => [cards()],
      target: () => [section(t('microphones'), button(t('test_mics'), () => app.go('mics'))), frame(), wifi(), hint(t('version', { v: s.version }))],
    };
    card ??= me.card.id;
    if (!app.cards.has(card)) card = app.cards.keys().next().value;
    fill(main,
      h('nav', { class: 'tabs', 'aria-label': t('settings') }, Object.entries(TABS).map(([id, label]) => button(label(), () => { tab = id; show(); scrollTo(0, 0); }, { 'aria-current': id === tab && 'page', 'data-key': 'tab' + id }))),
      content[tab]());
  }
  const catchUp = () => setTimeout(() => behind && app.state && update(), 100);        // after the click that may follow
  const press = () => { pressed = true; }, release = () => { pressed = false; catchUp(); };
  main.addEventListener('focusout', catchUp);
  main.addEventListener('pointerdown', press);
  for (const e of ['pointerup', 'pointercancel']) addEventListener(e, release);
  return { update, leave() {
    behind = false;
    main.removeEventListener('focusout', catchUp);
    main.removeEventListener('pointerdown', press);
    for (const e of ['pointerup', 'pointercancel']) removeEventListener(e, release);
  } };
}

// Drag all dots together onto the holes of the paper card.
export function showAlign(app, main) {
  let dx = 0, dy = 0;
  const shift = h('p', { class: 'shift', 'aria-live': 'polite' }), place = h('div', { class: 'paper' });
  const move = (x, y) => { dx += x; dy += y; update(); };
  const view = createCardView({ onDrag: move });
  place.append(view.svg);
  main.append(hint(t('align_how')), place, shift,
    h('div', { class: 'grid' }, button(t('move_left'), () => move(-0.5, 0)), button(t('move_right'), () => move(0.5, 0)), button(t('move_up'), () => move(0, 0.5)), button(t('move_down'), () => move(0, -0.5))),
    h('div', { class: 'row' }, button(t('save'), async () => {
      const s = app.state.settings, round = (v) => Math.round(v * 100) / 100;
      if (await app.act('set', { X_OFFSET: round(s.X_OFFSET + dx), Y_OFFSET: round(s.Y_OFFSET + dy) })) { toast(t('saved')); app.go('shoot'); }
    }, { class: 'main' }), button(t('cancel'), () => app.go('settings'))));
  function update() {
    const s = app.state, r = scoreOf(app, s.shooters.find((x) => x.id === s.active));
    const shots = r.shots.filter((x) => x.counted && !x.removed).map((x) => ({ ...x, x: x.x + dx, y: x.y + dy }));
    view.show(r.card, shots, s.settings.CALIBRE, t('card_picture', { n: shots.length }), 'align');
    shift.textContent = t('align_shift', { x: number(dx + 0), y: number(dy + 0) });
  }
  return { update };
}
