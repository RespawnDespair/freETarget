// Finished cards: newest first, and one of them large, to look at or to save as a picture.
import { act, ask } from './api.js';
import { createCardView, drawCard } from './card_view.js';
import { loadPhoto, openImage } from './photos.js';
import { evaluate } from './scoring.js';
import { shotList } from './shoot.js';
import { weaponDetail } from './weapons.js';
import { button, confirm, date, dialog, h, lang, shotCount, t, toast } from './ui.js';

const PAGE = 20;
const score = (c) => evaluate({ ...c, dx: c.dx, dy: c.dy });

async function pictureOf(app, c) {
  const url = c.card.photo ? await loadPhoto(c.card.photo) : null, photo = url && await openImage(url);
  const r = score(c), W = 1080, H = Math.round((W * r.card.height) / r.card.width), svg = document.createElementNS('http://www.w3.org/2000/svg', 'svg');
  svg.setAttribute('viewBox', `${-r.card.width / 2} ${-r.card.height / 2} ${r.card.width} ${r.card.height}`);
  svg.setAttribute('width', W);
  svg.setAttribute('height', H);
  svg.setAttribute('font-family', 'system-ui, sans-serif');
  drawCard(svg, r.card, r.shots, { calibre: c.calibre, px: W / 2.4, labels: true, over: !!photo });
  return new Promise((done, fail) => {
    const image = new Image();
    image.onload = () => {
      const canvas = h('canvas', { width: W, height: H + 200 }), g = canvas.getContext('2d');
      g.fillStyle = '#ffffff';
      g.fillRect(0, 0, W, H + 200);
      if (photo) g.drawImage(photo, 0, 0, W, H);                      // not inside the drawing: some phones leave it out there
      g.drawImage(image, 0, 0, W, H);
      g.fillStyle = '#16181a';
      g.font = '700 58px system-ui, sans-serif';
      g.fillText([c.shooter, `${t('total')} ${r.total}`].filter(Boolean).join('  ·  '), 48, H + 86, W - 96);
      g.font = '36px system-ui, sans-serif';
      g.fillText([date(c.started), app.cardName(c.card), c.weapon?.name, shotCount(r.fired)].filter(Boolean).join('  ·  '), 48, H + 146, W - 96);
      done(canvas.toDataURL('image/png'));
    };
    image.onerror = fail;
    image.src = 'data:image/svg+xml;charset=utf-8,' + encodeURIComponent(new XMLSerializer().serializeToString(svg));
  });
}

function open(app, c, onDelete) {
  const r = score(c), view = createCardView();
  const d = dialog(c.shooter || app.cardName(c.card), (close) => h('div', { class: 'stack' },
    h('p', {}, `${date(c.started)} · ${app.cardName(c.card)}`), c.weapon && h('p', {}, [c.weapon.name, weaponDetail({ ...c.weapon, calibre: c.calibre })].filter(Boolean).join(' · ')), h('div', { class: 'paper' }, view.svg),
    h('p', { class: 'score' }, h('span', {}, t('total')), h('strong', {}, r.total), h('small', {}, shotCount(r.fired))),
    button(t('save_picture'), async () => {
      const png = await pictureOf(app, c);
      close();
      dialog(t('save_picture'), (done) => h('div', { class: 'stack' }, h('img', { src: png, alt: t('card_picture', { n: r.fired }) }), h('p', { class: 'hint' }, t('picture_hint')),
        h('a', { class: 'button main', href: png, download: `card-${c.id}.png` }, t('download')), button(t('close'), done)));
    }, { class: 'main' }),
    shotList(r),
    button(t('delete_card'), () => { close(); confirm(t('delete_sure'), t('delete'), onDelete); }), button(t('close'), close)));
  d.classList.add('large');
  view.show(r.card, r.shots, c.calibre, t('card_picture', { n: r.fired }), c.id);
}

export function showHistory(app, main) {
  const list = h('ul', { class: 'cards' }), deaf = h('p', { class: 'hint' }, t('history_deaf')), more = button(t('load_more'), () => load(), { hidden: true }), empty = h('p', { class: 'hint', hidden: true }, t('no_history'));
  let oldest = 0;
  main.append(deaf, empty, list, more);

  async function load() {
    let cards;
    try { cards = await ask(`/api/history?before=${oldest}&limit=${PAGE}`, { patience: 8000 }); } catch { toast(t('error_connection')); more.hidden = false; return; }
    for (const c of cards.filter((x) => x.card)) {
      const r = score(c);
      const item = h('li', {}, h('button', { type: 'button', onclick: () => open(app, c, async () => {
        const error = await act('history_delete', { id: c.id });
        if (error) toast(t('error_' + error));
        else { item.remove(); empty.hidden = list.childElementCount > 0; }
      }) }, h('span', { class: 'who' }, h('strong', {}, c.shooter || app.cardName(c.card)), h('small', { lang: lang() }, date(c.started)), h('small', {}, [c.shooter && app.cardName(c.card), c.weapon?.name, shotCount(r.fired)].filter(Boolean).join(' · '))),
      h('strong', { class: 'sum' }, r.total)));
      list.append(item);
    }
    oldest = cards.at(-1)?.id ?? oldest;
    more.hidden = cards.length < PAGE;
    empty.hidden = list.childElementCount > 0;
  }
  load();
  return { update() {} };
}
