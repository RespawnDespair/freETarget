// Points of a shot on a card. All sizes in mm; a shot's x and y already include the x/y correction.

const EPSILON = 1e-9;

// How far a point is from a figure: 0 inside it. outline: x and y of each corner in turn. line: the distance to the line itself, also inside.
export function distanceTo(outline, x, y, line = false) {
  const n = outline.length;
  let inside = false, nearest = Infinity;
  for (let i = 0; i < n; i += 2) {
    const ax = outline[i], ay = outline[i + 1], bx = outline[(i + 2) % n], by = outline[(i + 3) % n], dx = bx - ax, dy = by - ay;
    if ((ay > y) !== (by > y) && x < ax + ((y - ay) / dy) * dx) inside = !inside;
    const f = Math.max(0, Math.min(1, ((x - ax) * dx + (y - ay) * dy) / (dx * dx + dy * dy || 1)));
    nearest = Math.min(nearest, Math.hypot(x - ax - f * dx, y - ay - f * dy));
  }
  return inside && !line ? 0 : nearest;
}

// The highest ring the edge of the hole touches on the nearest target with rings, or the highest figure it touches.
export function score(card, shot, calibre) {
  let target = 0, distance = Infinity, points = 0;
  const touches = (d) => d - calibre / 2 <= EPSILON;
  card.targets.forEach((t, i) => {
    if (!t.rings) return;
    const d = Math.hypot(shot.x - t.x, shot.y - t.y);
    if (d < distance) [target, distance] = [i, d];
  });
  for (const ring of card.targets[target].rings ?? []) {
    if (touches(distance - ring.diameter / 2)) points = Math.max(points, ring.points);
  }
  card.targets.forEach((t, i) => {
    if (t.outline && t.points > points && touches(distanceTo(t.outline, shot.x - t.x, shot.y - t.y))) [target, points] = [i, t.points];
  });
  return { target, points };
}

export function total(card, shots, calibre) {
  return shots.filter((s) => s.counted && !s.removed && s.outcome !== 'none')
    .reduce((sum, s) => sum + score(card, s, calibre).points, 0);
}

// margins: distance from the centre of the print to the four edges of the paper, as measured by the user.
export function shiftCard(card, margins) {
  if (!margins) return card;
  const middle = (axis) => card.targets.reduce((sum, t) => sum + t[axis], 0) / card.targets.length;
  const dx = (margins.left - margins.right) / 2 - middle('x');
  const dy = (margins.bottom - margins.top) / 2 - middle('y');
  return { ...card, targets: card.targets.map((t) => ({ ...t, x: t.x + dx, y: t.y + dy })) };
}

// Codes of everything wrong with a card file; empty if it can be used.
export function checkCard(card) {
  if (!card || card.format !== 1) return ['format'];
  const wrong = new Set();
  const positive = (v) => Number.isFinite(v) && v > 0;
  if (!card.name?.en || !card.name?.nl) wrong.add('name');
  if (!positive(card.width) || !positive(card.height)) wrong.add('size');
  if (!Array.isArray(card.targets) || card.targets.length === 0) return [...wrong, 'no_targets'];
  for (const t of card.targets) {
    if (!Number.isFinite(t.x) || !Number.isFinite(t.y)) wrong.add('position');
    if (t.outline !== undefined) {
      if (!Array.isArray(t.outline) || t.outline.length < 6 || t.outline.length % 2 || !t.outline.every(Number.isFinite)) wrong.add('outline');
      if (!(Number.isInteger(t.points) && t.points > 0)) wrong.add('points');
      continue;
    }
    if (!Array.isArray(t.rings) || t.rings.length === 0) { wrong.add('no_rings'); continue; }
    if (!t.rings.every((r) => positive(r.diameter))) wrong.add('diameter');
    if (!t.rings.every((r) => Number.isInteger(r.points) && r.points > 0)) wrong.add('points');
    if (new Set(t.rings.map((r) => r.points)).size !== t.rings.length) wrong.add('same_points');
  }
  return [...wrong];
}

// Everything needed to show a card: moved print, corrected places, points (null without a position) and total.
export function evaluate({ card, margins, calibre, dx, dy, shots }) {
  const moved = shiftCard(card, margins);
  const placed = shots.map((s) => {
    const at = { ...s, x: s.x + dx, y: s.y + dy };
    return { ...at, points: s.outcome === 'none' ? null : score(moved, at, calibre).points };
  });
  return { card: moved, shots: placed, total: total(moved, placed, calibre), fired: shots.filter((s) => !s.removed).length };
}
