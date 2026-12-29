// The small photos the target keeps with cards, by number. Fetched when first needed; a number always means the same photo.
import { h } from './ui.js';

const LONGEST = 640, LARGEST = 60000;                                   // pixels, bytes
const known = new Map(), busy = new Map();
let places = [''];                                                      // of the targets: every target begins its numbers somewhere else

export function photosFrom(bases) { places = bases; }

const asText = (blob) => new Promise((done, fail) => { const r = new FileReader(); r.onload = () => done(r.result); r.onerror = fail; r.readAsDataURL(blob); });

// The photo as a data: address, or null when it is gone.
export function loadPhoto(id) {
  if (known.has(id)) return Promise.resolve(known.get(id));
  if (!busy.has(id)) {
    busy.set(id, (async () => {
      let gone = 0;
      for (const base of places) {
        try {
          const r = await fetch(`${base}/api/photo?id=${id}`, { signal: AbortSignal.timeout(10000) });
          if (r.ok) { known.set(id, await asText(await r.blob())); break; }
          if (r.status === 404) gone++;
        } catch { /* no connection: tried again next time */ }
      }
      if (gone === places.length) known.set(id, null);
      busy.delete(id);
      return known.get(id) ?? null;
    })());
  }
  return busy.get(id);
}

// undefined: not here yet.
export const photoNow = (id) => known.get(id);

export async function openImage(source) {
  const img = new Image();
  img.src = source;
  await img.decode();
  return img;
}

export async function toCanvas(source, longest) {
  const img = await openImage(source), f = Math.min(1, longest / Math.max(img.naturalWidth, img.naturalHeight));
  return paint(img, Math.round(img.naturalWidth * f), Math.round(img.naturalHeight * f));
}

export function paint(image, width, height) {
  const canvas = h('canvas', { width, height });
  canvas.getContext('2d', { willReadFrequently: true }).drawImage(image, 0, 0, width, height);
  return canvas;
}

// Makes a small JPEG and gives it to the target: { id } or { error }.
export async function sendPhoto(app, canvas) {
  const f = Math.min(1, LONGEST / Math.max(canvas.width, canvas.height)), small = paint(canvas, Math.round(canvas.width * f), Math.round(canvas.height * f));
  let blob;
  for (const quality of [0.75, 0.6, 0.45, 0.3]) {
    blob = await new Promise((done) => small.toBlob(done, 'image/jpeg', quality));
    if (blob && blob.size <= LARGEST) break;
  }
  try {
    const r = await fetch(`${app.base}/api/photo`, { method: 'POST', body: blob, signal: AbortSignal.timeout(15000) }), answer = await r.json();
    if (!answer.ok) return { error: answer.error };
    known.set(answer.id, await asText(blob));
    return { id: answer.id };
  } catch { return { error: 'connection' }; }
}
