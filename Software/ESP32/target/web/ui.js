// Small helpers to build the page. Texts always go in as text, never as HTML.
import { translate } from './texts.js';

const stored = () => { try { return localStorage.getItem('language'); } catch { return null; } };
let language = stored() === 'nl' ? 'nl' : 'en';
export const lang = () => language;
export function setLang(l) {
  language = l;
  document.documentElement.lang = l;
  try { localStorage.setItem('language', l); } catch { /* private window: only for this visit */ }
}
export const t = (key, values) => translate(language, key, values);

export function h(name, attributes = {}, ...children) {
  const e = document.createElement(name);
  for (const [k, v] of Object.entries(attributes)) {
    if (k.startsWith('on')) e.addEventListener(k.slice(2), v);
    else if (k === 'value' || k === 'checked' || k === 'disabled') e[k] = v;
    else if (v === true) e.setAttribute(k, '');
    else if (v !== false && v != null) e.setAttribute(k, v);
  }
  e.append(...children.flat().filter((c) => c != null && c !== false));
  return e;
}

export const button = (text, onclick, more = {}) => h('button', { type: 'button', onclick, 'data-key': text, ...more }, text);
export const number = (v, digits = 1) => new Intl.NumberFormat(language, { maximumFractionDigits: digits, useGrouping: false }).format(v);
export const points = (n) => (n === 1 ? t('one_point') : t('points', { n }));
export const shotCount = (n) => (n === 1 ? t('one_shot') : t('shots', { n }));
export const date = (ms) => (ms > 0 ? new Intl.DateTimeFormat(language, { dateStyle: 'medium', timeStyle: 'short' }).format(ms) : t('date_unknown'));

// Replaces the content, but keeps the keyboard focus where it was.
export function fill(place, ...nodes) {
  const key = place.contains(document.activeElement) ? document.activeElement.dataset.key : null;
  place.replaceChildren(...nodes.flat().filter(Boolean));
  if (key) [...place.querySelectorAll('[data-key]')].find((e) => e.dataset.key === key)?.focus({ preventScroll: true });
}

export const parse = (text) => (text.trim() === '' ? NaN : Number(text.trim().replace(',', '.')));
export const field = (label, input, note) => h('label', { class: 'field' }, h('span', {}, label), input, note && h('small', {}, note));
// What it is in small letters, what it is now in large ones.
export const pairButton = (label, value, onclick, more = {}) => h('button', { type: 'button', class: 'pair', onclick, ...more }, h('small', {}, label), h('span', {}, value));

// Redraws a page with fields, but never takes a field or a button away from under someone's fingers: then it waits.
export function gently(main, draw) {
  let behind = false, pressed = false;
  function update(force) {
    const typing = main.contains(document.activeElement) && document.activeElement.matches('input:not([type=checkbox])');
    behind = (typing || pressed) && force !== true;
    if (!behind) draw();
  }
  const catchUp = () => setTimeout(() => behind && update(), 100);        // after the click that may follow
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

let toastTimer = 0;
export function toast(text, action) {
  const place = document.getElementById('toast');
  clearTimeout(toastTimer);
  const hide = () => { place.hidden = true; place.replaceChildren(); };
  place.replaceChildren(h('span', {}, text), action ? button(action.text, () => { hide(); action.run(); }) : '');
  place.hidden = false;
  toastTimer = setTimeout(hide, action ? 8000 : 2500);
}

// make(close) returns the content.
export function dialog(title, make) {
  const d = h('dialog', { 'aria-label': title });
  const close = () => d.close();
  d.append(h('h2', {}, title), ...[make(close)].flat().filter(Boolean));
  d.addEventListener('close', () => d.remove());
  d.addEventListener('click', (e) => { if (e.target === d) close(); });
  document.body.append(d);
  d.showModal();
  return d;
}

export function confirm(question, yes, run) {
  dialog(question, (close) => h('div', { class: 'stack' },
    button(yes, () => { close(); run(); }, { class: 'danger' }), button(t('cancel'), close)));
}
