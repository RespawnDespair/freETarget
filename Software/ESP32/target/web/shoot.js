// The page while shooting: who shoots, the card, the last shot, the list, Stop and New card.
import { cardPicture, createCardView, shooterLabel } from './card_view.js';
import { evaluate, shiftCard } from './scoring.js';
import { button, dialog, fill, h, number, points, shotCount, t, toast } from './ui.js';

export function scoreOf(app, shooter) {
  const s = app.state, card = app.cards.get(shooter.card.id) ?? app.cards.values().next().value;
  return evaluate({ card, margins: s.margins[shooter.card.id], calibre: s.settings.CALIBRE, dx: s.settings.X_OFFSET, dy: s.settings.Y_OFFSET, shots: shooter.card.shots });
}

const describe = (shot) => (shot.outcome === 'none' ? t('no_position') : points(shot.points) + (shot.counted ? '' : `, ${t('not_counted')}`));

// Picture, name and size of a card, as it is printed on this user's paper.
const sample = (app, c) => [cardPicture(shiftCard(c, app.state.margins[c.id])), h('span', {}, app.cardName(c), h('small', {}, `${number(c.width, 0)} × ${number(c.height, 0)} mm`))];

// Another type for the open card: one tap, the shots stay.
function changeCard(app, me) {
  dialog(t('which_card'), (close) => h('div', { class: 'stack' },
    [...app.cards.values()].map((c) => h('button', { type: 'button', class: 'choice', 'aria-pressed': String(c.id === me.card.id), 'data-key': c.id,
      onclick: () => { close(); if (c.id !== me.card.id) app.act('change_card', { card: c.id, shooter: me.id }); } }, sample(app, c))),
    me.card.shots.some((s) => !s.removed) && h('p', { class: 'hint' }, t('change_keeps')),
    button(t('cancel'), close)));
}

export function chooseCard(app) {
  const me = app.state.shooters.find((x) => x.id === app.state.active);
  const full = me.card.shots.some((s) => !s.removed);
  dialog(t('which_card'), (close) => {
    const form = h('form', { class: 'stack', onsubmit: async (e) => {
      e.preventDefault();
      const card = new FormData(form).get('card');
      close();
      await app.act('new_card', { card, shooter: me.id });
    } },
    [...app.cards.values()].map((c) => h('label', { class: 'choice' }, h('input', { type: 'radio', name: 'card', value: c.id, checked: c.id === me.card.id }), sample(app, c))),
    h('p', { class: 'hint' }, full ? `${t('new_card_saves')} ` : '', t('distance_hint')),
    h('button', { class: 'main' }, full ? t('save_and_start') : t('start')), button(t('cancel'), close));
    return form;
  });
}

function shotDialog(app, shooter, shot) {
  const s = app.state, who = { shooter: shooter.id, n: shot.n };
  dialog(t('shot_n', { n: shot.n }), (close) => {
    const go = (what, more, done) => async () => { close(); if (await app.act(what, more)) done?.(); };
    const others = s.shooters.filter((x) => x.id !== shooter.id);
    return h('div', { class: 'stack' },
      h('p', {}, describe(shot)),
      shot.outcome === 'none' && h('p', { class: 'hint' }, t('reason_' + shot.reason)),
      shot.outcome === 'corrected' && h('p', { class: 'hint' }, t('about_corrected')),
      shot.outcome === 'uncertain' && h('p', { class: 'hint' }, t('about_uncertain')),
      shot.outcome === 'uncertain' && !shot.removed && button(shot.counted ? t('do_not_count') : t('count_shot'), go('count', { ...who, on: !shot.counted }), { class: 'main' }),
      shot.removed
        ? button(t('put_back'), go('remove', { ...who, on: false }), { class: 'main' })
        : button(t('remove_shot'), go('remove', { ...who, on: true }, () => toast(t('shot_removed', { n: shot.n }), { text: t('undo'), run: () => app.act('remove', { ...who, on: false }) }))),
      others.length > 0 && !shot.removed && h('p', { class: 'label' }, t('fired_by')),
      !shot.removed && others.map((x) => button(t('give_to', { name: shooterLabel(x, t) }), go('move', { from: shooter.id, n: shot.n, to: x.id },
        () => toast(t('shot_moved', { n: shot.n, name: shooterLabel(x, t) }))))),
      button(t('close'), close));
  });
}

export function shotList(result, onTap) {
  return h('ol', { class: 'shots' }, [...result.shots].reverse().map((s) => {
    const about = s.removed ? t('removed') : s.outcome === 'hit' ? '' : s.outcome === 'uncertain' && !s.counted ? `${t('outcome_uncertain')}, ${t('not_counted')}` : t('outcome_' + s.outcome);
    const cells = [h('span', { class: 'n' }, s.n), h('strong', {}, s.points ?? '–'), h('span', { class: 'about' }, about)];
    return h('li', { class: s.removed ? 'removed' : s.counted ? '' : 'open' },
      onTap ? h('button', { type: 'button', 'data-key': `shot${s.n}`, onclick: () => onTap(s) }, cells) : h('div', {}, cells));
  }));
}

export function showShoot(app, main) {
  let me, result, said = '';
  const zoomOut = button(t('zoom_out'), () => view.whole(), { class: 'whole', hidden: true });
  const view = createCardView({ onTap: (shot) => shotDialog(app, me, shot), onZoom: (z) => { zoomOut.hidden = !z; } });
  const people = h('div', { class: 'people' }), score = h('div', { class: 'score' }), list = h('div', { class: 'list' }), bar = h('div', { class: 'bar' });
  const kind = h('button', { type: 'button', class: 'cardname', onclick: () => changeCard(app, me) });
  const voice = h('p', { class: 'unseen', 'aria-live': 'polite' });
  main.append(h('div', { class: 'left' }, people, h('div', { class: 'paper' }, view.svg, zoomOut), kind), h('div', { class: 'right' }, score, list), bar, voice);

  function update() {
    const s = app.state;
    me = s.shooters.find((x) => x.id === s.active);
    result = scoreOf(app, me);
    const several = s.shooters.length > 1, name = shooterLabel(me, t);

    people.hidden = !several && !me.name;            // one shooter: only the name, there is nothing to switch
    fill(people, !several ? h('h2', {}, me.name) : s.shooters.map((x) => {
      const label = shooterLabel(x, t), n = scoreOf(app, x).total;
      return h('button', { type: 'button', class: x.away ? 'away' : '', 'aria-pressed': String(x.id === s.active), 'data-key': `who${x.id}`, 'aria-label': t('points_of', { name: label, n }),
        onclick: () => app.act('switch', { shooter: x.id }) }, h('span', {}, label), h('strong', {}, n));
    }));

    view.show(result.card, result.shots, s.settings.CALIBRE, t('card_picture', { n: result.fired }), `${me.id} ${me.card.id} ${me.card.started}`);

    fill(kind, h('span', {}, app.cardName(result.card)), h('span', { class: 'change' }, t('change')));

    const last = result.shots.filter((x) => !x.removed).at(-1);
    fill(score, last
      ? [h('p', {}, h('span', {}, t('last_shot')), h('strong', { class: last.counted ? 'last' : 'last open' }, last.points == null ? '–' : last.points + (last.counted ? '' : '?'))),
        h('p', {}, h('span', {}, t('total')), h('strong', {}, result.total), h('small', {}, shotCount(result.fired)))]
      : h('p', { class: 'hint' }, t('no_shots'), s.mode === 'ready' ? `. ${t('ready_hint')}` : ''));
    const say = last ? t('said_shot', { n: last.n, what: describe(last) }) : '';
    if (say !== said) voice.textContent = said = say;

    fill(list, shotList(result, (shot) => shotDialog(app, me, shot)));

    const next = s.shooters.find((x) => x.id === s.proposed), begun = result.fired > 0;
    const renew = (cls) => button(t('new_card'), () => chooseCard(app), { class: cls });
    if (s.mode === 'ready') fill(bar, button(t('stop'), () => app.act('stop'), { class: 'stop' }), renew(''));
    else if (s.mode === 'testing') fill(bar, button(t('stop_test'), () => app.act('stop'), { class: 'main' }));
    else if (s.card_full && !next) fill(bar, h('p', {}, t('card_full')), renew('main'));
    else if (next) {
      const nextName = shooterLabel(next, t);
      fill(bar, h('p', {}, t('magazine_done', { name, next: nextName })), button(t('next_turn', { name: nextName }), () => app.act('switch', { shooter: next.id }), { class: 'main' }),
        button(t('carry_on', { name }), () => app.act('start')));
    } else {
      fill(bar, several && h('p', {}, t('hang_card', { name })), button(several && begun ? t('continue_card') : t('start'), () => app.act('start'), { class: 'main' }), (begun || !several) && renew(''));
    }
  }
  return { update };
}
