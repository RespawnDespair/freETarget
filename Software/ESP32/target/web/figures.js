// The arithmetic of a card with figures. While it is being made, a figure is { points, outline: [[left, top], ...] } in mm from the edges of the paper.
import { distanceTo } from './scoring.js';

export const MOST_FIGURES = 20, MOST_POINTS = 32;
const round = (v) => Math.round(v * 10) / 10 + 0;                       // + 0: no minus zero
const middle = (list) => round((Math.min(...list) + Math.max(...list)) / 2);

export function buildFigures({ name, width, height, figures }) {
  return { format: 1, name: typeof name === 'string' ? { en: name, nl: name } : name, width, height, targets: figures.map(({ points, outline }) => {
    const left = middle(outline.map((p) => p[0])), top = middle(outline.map((p) => p[1]));
    return { x: Math.round((left - width / 2) * 100) / 100, y: Math.round((height / 2 - top) * 100) / 100, points, outline: outline.flatMap((p) => [round(p[0] - left), round(top - p[1])]) };
  }) };
}

// null: not a card of only figures.
export function figuresOf(card, lang) {
  if (!card.targets.every((x) => x.outline)) return null;
  return { name: card.name[lang], width: card.width, height: card.height, figures: card.targets.map((x) => ({ points: x.points,
    outline: Array.from({ length: x.outline.length / 2 }, (_, i) => [round(x.x + card.width / 2 + x.outline[2 * i]), round(card.height / 2 - x.y - x.outline[2 * i + 1])]) })) };
}

// What still has to be done before it can be saved, or null.
export function ready(figures) {
  if (!figures.length) return 'none';
  return figures.every((f) => Number.isInteger(f.points) && f.points >= 1 && f.points <= 100) ? null : 'points';
}

// The place in a figure with the most room around it, for its number.
export function labelPlace(outline) {
  const xs = outline.filter((_, i) => i % 2 === 0), ys = outline.filter((_, i) => i % 2 === 1), N = 24;
  const [x0, x1, y0, y1] = [Math.min(...xs), Math.max(...xs), Math.min(...ys), Math.max(...ys)];
  let best = { x: 0, y: 0, room: 0 };
  for (let i = 1; i < N; i++) {
    for (let j = 1; j < N; j++) {
      const x = x0 + ((x1 - x0) * i) / N, y = y0 + ((y1 - y0) * j) / N;
      if (distanceTo(outline, x, y) > 0) continue;
      const room = distanceTo(outline, x, y, true);
      if (room > best.room + 1e-6) best = { x, y, room };
    }
  }
  return best;
}
