// Before shooting: who takes part, each with a weapon and a card, and the circumstances. Filled in as it was last time.
import { shooterLabel } from './card_view.js';
import { pickCard } from './shoot.js';
import { button, field, fill, gently, h, number, pairButton, parse, t, toast } from './ui.js';
import { addShooter, editWeapon, pickWeapon, weaponLabel } from './weapons.js';

export function showSession(app, main) {
  const rows = new Map(), typed = {};

  function draw() {
    const s = app.state;
    for (const id of rows.keys()) if (!s.shooters.some((x) => x.id === id)) rows.delete(id);
    for (const x of s.shooters) if (!rows.has(x.id)) rows.set(x.id, { on: !x.away, weapon: x.weapon, card: x.card.id });
    const input = (key, value) => h('input', { inputmode: 'decimal', autocomplete: 'off', 'data-key': key, value: typed[key] ?? number(value, 2), onfocus: (e) => e.target.select(), oninput: (e) => { typed[key] = e.target.value; } });
    const magazine = input('magazine', s.magazine), temperature = input('temperature', s.settings.TEMPERATURE);
    const together = s.shooters.filter((x) => rows.get(x.id).on);

    async function begin() {
      const values = { magazine: parse(magazine.value), temperature: parse(temperature.value) };
      if (!Object.values(values).every(Number.isFinite)) { toast(t('error_bad_value')); return; }
      const shooters = together.map((x) => ({ id: x.id, weapon: rows.get(x.id).weapon, card: rows.get(x.id).card }));
      if (await app.act('session', { shooters, ...values })) app.go('shoot');
    }

    fill(main,
      h('section', {}, h('h2', {}, t('who_shoots')), h('ul', { class: 'stack' }, s.shooters.map((x) => {
        const r = rows.get(x.id), label = shooterLabel(x, t), weapon = s.weapons.find((w) => w.id === r.weapon) ?? s.weapons[0];
        r.weapon = weapon.id;
        const set = (key) => (value) => { r[key] = value; page.update(true); };
        return h('li', { class: 'joins' },
          h('label', { class: 'check wide' }, h('input', { type: 'checkbox', checked: r.on, 'data-key': `joins${x.id}`, onchange: (e) => { r.on = e.target.checked; page.update(true); } }), h('strong', {}, label)),
          r.on && h('div', { class: 'grid' },
            pairButton(t('weapon'), weaponLabel(weapon), () => pickWeapon(app, r.weapon, set('weapon')), { 'data-key': `with${x.id}`, 'aria-label': `${label}, ${t('weapon')}: ${weaponLabel(weapon)}` }),
            pairButton(t('card'), app.cardName(app.cards.get(r.card)) || r.card, () => pickCard(app, r.card, set('card')), { 'data-key': `at${x.id}`, 'aria-label': `${label}, ${t('card')}: ${app.cardName(app.cards.get(r.card))}` })));
      })),
      h('div', { class: 'grid' }, button(t('add_shooter'), () => addShooter(app)), button(t('add_weapon'), () => editWeapon(app, null)))),
      h('section', {}, together.length > 1 && field(t('magazine_size'), magazine, t('magazine_hint')), field(t('temperature'), temperature, t('temperature_hint'))),
      s.shooters.some((x) => x.card.shots.some((y) => !y.removed)) && h('p', { class: 'hint' }, t('session_saves')),
      button(t('begin'), begin, { class: 'main', disabled: together.length === 0 }));
  }
  const page = gently(main, draw);
  return page;
}
