import { cardPicture, createCardView, shooterLabel } from './card_view.js';
import { openCard, readCardFile, saveCardFile } from './card_edit.js';
import { openFigures } from './figure_edit.js';
import { figuresOf } from './figures.js';
import { partsOf } from './make_card.js';
import { shiftCard } from './scoring.js';
import { scoreOf } from './shoot.js';
import { button, confirm, field, fill, gently, h, number, parse, t, toast } from './ui.js';
import { editWeapon, weaponButton, weaponOf } from './weapons.js';

// The test frame belongs to the kind of microphone: each was wired and mounted in its own way (the same numbers as Settings::use_mic).
const TEST_FRAMES = { 'INMP441': { SENSOR: 260, Z_OFFSET: 8.5, OPENING: 130, ROUND: false, MIC_ORDER: 'NESW' }, 'KY-037': { SENSOR: 260, Z_OFFSET: 13, OPENING: 130, ROUND: false, MIC_ORDER: 'ENSW' } };
const BOX = { SENSOR: 260, Z_OFFSET: 13, OPENING: 140, ROUND: false, MIC_ORDER: 'NESW' };

const LINE_MM = 25;                            // as in settings.cpp: farther from half of SENSOR does not count
const NO_LINES = { LINE: 0, LINE_N: 0, LINE_E: 0, LINE_S: 0, LINE_W: 0 };      // measured on one frame: gone with another

const TABS = { shooters: () => t('shooters'), weapons: () => t('weapons'), cards: () => t('card_types'), target: () => t('title') };
let tab = 'shooters';                          // stays the same when you come back from Align or the microphones

const section = (title, ...content) => h('section', {}, title && h('h2', {}, title), ...content);
const hint = (text) => h('p', { class: 'hint' }, text);

export function showSettings(app, main) {
  let card = null;
  const drafts = {};                          // typed but not sent yet: survives a redraw
  const draft = (key, value = '') => ({ value: drafts[key] ?? value, 'data-key': key, oninput: (e) => { drafts[key] = e.target.value; } });

  // A number that is saved when you leave the field. Not accepted: the old value comes back.
  // Optional: 0 is shown as an empty field, and an empty field is saved as 0.
  function numberField(label, value, save, note, key = label, optional = false) {
    const shown = () => (optional && !value ? '' : number(value, 2));
    const input = h('input', { inputmode: 'decimal', value: shown(), 'data-key': key, autocomplete: 'off', onfocus: () => input.select(),
      onchange: async () => {
        const v = optional && !input.value.trim() ? 0 : parse(input.value);
        if (Number.isFinite(v) ? await save(v) : (toast(t('error_bad_value')), false)) toast(t('saved'));
        else input.value = shown();
      } });
    return field(label, input, note);
  }
  const setting = (key, label, note, optional) => numberField(label, app.state.settings[key], (v) => app.act('set', { [key]: v }), note, key, optional);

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
        name, h('button', {}, t('add_shooter'))));
  }

  function print(c) {
    const s = app.state, near = { left: 0, right: 0, top: 0, bottom: 0 }, first = c.targets[0];
    const now = s.margins[card] ?? { ...near, left: c.width / 2 + first.x, right: c.width / 2 - first.x, top: c.height / 2 - first.y, bottom: c.height / 2 + first.y };
    const side = (key, label) => numberField(label, now[key], (v) => app.act('margins', { card, [key]: v }), null, 'side' + key);
    return h('div', { class: 'stack' }, hint(t('card_print_hint')),
      h('div', { class: 'grid' }, side('left', t('left')), side('right', t('right')), side('top', t('top')), side('bottom', t('bottom'))));
  }

  // A card made here has its own place on the paper already.
  function own(c) {
    const change = figuresOf(c, 'en') ? openFigures : partsOf(c, 'en') && openCard;
    return h('div', { class: 'grid' }, change && button(t('change_own_card'), () => change(app, c)), button(t('card_to_file'), () => saveCardFile(app, c)),
      button(t('remove_card'), () => confirm(t('remove_card_sure', { name: app.cardName(c) }), t('remove_card'), () => app.act('card_remove', { id: c.id }))));
  }

  // All cards the target knows; the chosen one shows where its print is on the paper.
  function cards() {
    const file = h('input', { type: 'file', accept: '.json,application/json', onchange: () => file.files[0] && readCardFile(app, file.files[0]) });
    return section(null, hint(t('card_types_hint')), [...app.cards.values()].flatMap((c) => [
      h('button', { type: 'button', class: 'choice', 'aria-expanded': String(c.id === card), 'data-key': c.id, onclick: () => { card = c.id; show(); } },
        cardPicture(shiftCard(c, app.state.margins[c.id])), h('span', {}, app.cardName(c), h('small', {}, `${number(c.width, 0)} × ${number(c.height, 0)} mm`))),
      c.id === card && (app.own.has(c.id) ? own(c) : print(c))]),
      button(t('add_card'), () => openCard(app), { class: 'main' }), button(t('add_figures'), () => openFigures(app), { class: 'main' }), button(t('card_from_file'), () => file.click()));
  }

  // Leaving a field saves it, also when the tap goes to another tab or card.
  function show() {
    if (main.contains(document.activeElement) && document.activeElement.matches('input')) document.activeElement.blur();
    update(true);
  }

  // Two targets next to each other: the second one is told whom to follow, on its own page.
  function beside() {
    const s = app.state, link = s.link, title = t('second_target');
    if (link?.role === 'leader') {
      const leave = async () => { if (await (app.state.link?.connected && app.partner ? app.partner.act('set', { LINK_TO: '' }) : app.act('unlink'))) toast(t('saved')); };
      return section(title, h('p', {}, link.connected ? t('linked_with', { name: link.name }) : t('linked_lost', { name: link.name })), h('p', { class: 'label' }, t('way_of_shooting')),
        h('div', { class: 'row' }, [false, true].map((on) => button(on ? t('at_the_same_time') : t('in_turns'), async () => { if (on !== s.settings.TOGETHER && (await app.act('set', { TOGETHER: on }))) toast(t('saved')); },
          { 'aria-pressed': String(on === s.settings.TOGETHER), 'data-key': on ? 'together' : 'turns' }))),
        s.settings.TOGETHER ? hint(t('together_hint')) : setting('TURN_SHOTS', t('turn_shots'), t('turn_shots_hint')), hint(t('not_safe')),
        button(t('unlink'), () => confirm(t('unlink_sure', { name: link.name }), t('unlink'), leave), { 'data-key': 'unlink' }));
    }
    if (link) {
      return section(title, h('p', {}, link.connected ? t('follows', { name: link.name }) : t('follows_lost', { name: link.name })),
        button(t('unlink'), () => confirm(t('unlink_sure', { name: s.settings.NAME_TEXT }), t('unlink'), () => app.act('set', { LINK_TO: '' })), { 'data-key': 'unlink' }));
    }
    const words = { autocomplete: 'off', autocapitalize: 'none', spellcheck: 'false' };
    const leader = h('input', { ...draft('leader'), ...words, maxlength: 20 }), password = h('input', { ...draft('leader_password'), ...words, maxlength: 63 });
    const name = h('input', { ...draft('second', s.settings.NAME_TEXT === 'TARGET' ? 'TARGET-2' : s.settings.NAME_TEXT), ...words, maxlength: 20 });
    return section(title, hint(t('second_hint')), h('details', { open: 'leader' in drafts }, h('summary', {}, t('second_begin')), h('form', { class: 'stack', onsubmit: (e) => {
      e.preventDefault();
      const to = leader.value.trim(), values = { LINK_TO: to, LINK_PWD: password.value, NAME_TEXT: name.value.trim() };
      if (!to) { leader.focus(); return; }
      confirm(t('link_sure', { name: to }), t('link'), () => app.act('set', values));
    } }, field(t('leader_name'), leader, t('leader_name_hint')), field(t('leader_password'), password), field(t('own_name'), name), h('button', { class: 'main' }, t('link')))));
  }

  function wifi() {
    const s = app.state, name = h('input', { ...draft('target', s.settings.NAME_TEXT), maxlength: 20, autocomplete: 'off', autocapitalize: 'characters' });
    const password = h('input', { ...draft('password'), type: 'text', maxlength: 63, autocomplete: 'off', autocapitalize: 'none', spellcheck: 'false' });
    const change = (more) => confirm(t('wifi_sure', { name: more.NAME_TEXT ?? s.settings.NAME_TEXT }), t('change_wifi'), async () => { if (await app.act('set', more)) { delete drafts.password; delete drafts.target; toast(t('saved')); update(true); } });
    const place = section(t('wifi'), s.link?.role === 'leader' && hint(t('link_wifi')), s.open ? h('p', { class: 'warning' }, t('wifi_open')) : hint(t('wifi_closed')),
      h('form', { class: 'stack', onsubmit: (e) => { e.preventDefault(); change({ NAME_TEXT: name.value.trim(), ...(password.value && { WIFI_PWD: password.value }) }); } },
        field(t('target_name'), name), field(s.open ? t('password') : t('password_new'), password, t('password_hint')), h('button', {}, t('change_wifi'))),
      !s.open && button(t('remove_password'), () => change({ WIFI_PWD: '' })));
    place.className = 'wifi';
    return place;
  }

  function frame() {
    const s = app.state.settings, test = TEST_FRAMES[s.MIC] ?? TEST_FRAMES['KY-037'], same = (f) => Object.entries(f).every(([k, v]) => s[k] === v), measured = Object.keys(NO_LINES).some((k) => s[k] > 0);
    const use = (values) => () => {
      const send = async () => { if (await app.act('set', same(values) ? values : { ...values, ...NO_LINES })) toast(t('saved')); };
      if (measured && !same(values)) confirm(t('other_frame_sure'), t('other_frame'), send); else send();
    };
    const order = h('input', { value: s.MIC_ORDER, maxlength: 4, autocapitalize: 'characters', autocomplete: 'off', 'data-key': 'order',
      onchange: async () => { if (await app.act('set', { MIC_ORDER: order.value.trim().toUpperCase() })) toast(t('saved')); else order.value = s.MIC_ORDER; } });
    return section(t('frame'), hint(t('frame_hint')),
      h('div', { class: 'row' }, button(t('test_frame'), use(test), { 'aria-pressed': String(same(test)) }), button(t('box'), use(BOX), { 'aria-pressed': String(same(BOX)) })),
      setting('SENSOR', t('sensor')), setting('Z_OFFSET', t('depth')), setting('OPENING', t('opening')),
      h('label', { class: 'check wide' }, h('input', { type: 'checkbox', checked: s.ROUND, 'data-key': 'round', onchange: (e) => app.act('set', { ROUND: e.target.checked }) }), t('round')), field(t('order'), order), ...lines(measured));
  }

  // How far each microphone really is from the centre: measured from its front to a line on the frame.
  function lines(measured) {
    const s = app.state.settings, corners = { N: t('corner_N'), E: t('corner_E'), W: t('corner_W'), S: t('corner_S') };      // as seen from the front
    const place = (c) => {                                          // the same rule as Settings::frame()
      const half = s.SENSOR / 2, mm = s.LINE - s['LINE_' + c];
      return t('from_centre', { mm: number(s.LINE > 0 && s['LINE_' + c] > 0 && Math.abs(mm - half) <= LINE_MM ? mm : half) });
    };
    return [h('h3', {}, t('lines')), hint(t('lines_hint')), setting('LINE', t('line'), t('line_hint'), true),
      measured && h('div', { class: 'grid' }, Object.entries(corners).map(([c, name]) => setting('LINE_' + c, `${c}, ${name.toLowerCase()} (mm)`, place(c), true))),
      measured && hint(t('lines_after'))];
  }

  function draw() {
    const s = app.state, me = s.shooters.find((x) => x.id === s.active), counted = me.card.shots.filter((x) => x.counted && !x.removed).length;
    const content = {
      shooters: () => [shooters()],
      weapons: () => [section(null, app.state.weapons.map((w) => weaponButton(w, () => editWeapon(app, w))), button(t('add_weapon'), () => editWeapon(app, null)))],
      cards: () => [cards()],
      target: () => [section(t('microphones'), button(t('test_mics'), () => app.go('mics'))),
        section(t('align'), hint(t('align_hint')), counted < 5 && hint(t('align_needs', { n: counted })), button(t('align'), () => app.go('align'), { disabled: counted < 5 }),
          h('div', { class: 'grid' }, setting('X_OFFSET', t('x_offset')), setting('Y_OFFSET', t('y_offset'))), hint(t('accuracy_hint'))),
        frame(), wifi(), beside(), hint(t('version', { v: s.version, mic: s.settings.MIC }))],
    };
    card ??= me.card.id;
    if (!app.cards.has(card)) card = app.cards.keys().next().value;
    fill(main,
      h('nav', { class: 'tabs', 'aria-label': t('settings') }, Object.entries(TABS).map(([id, label]) => button(label(), () => { tab = id; show(); scrollTo(0, 0); }, { 'aria-current': id === tab && 'page', 'data-key': 'tab' + id }))),
      content[tab]());
  }
  const { update, leave } = gently(main, draw);
  return { update, leave };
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
    view.show(r.card, shots, weaponOf(s, s.shooters.find((x) => x.id === s.active)).calibre, t('card_picture', { n: shots.length }), 'align');
    shift.textContent = t('align_shift', { x: number(dx + 0), y: number(dy + 0) });
  }
  return { update };
}
