// The arithmetic of making a ring card. Sizes in mm; a target is placed by the distance of its centre from the left and top edge.
const round = (v) => Math.round(v * 100) / 100;

// measured: Map from points to diameter. Rings in between are evenly spaced between their measured neighbours.
export function ringsBetween(measured) {
  const known = [...measured].sort((a, b) => a[0] - b[0]), rings = [];
  known.forEach(([points, diameter], i) => {
    rings.push({ points, diameter: round(diameter) });
    const next = known[i + 1];
    for (let p = points + 1; next && p < next[0]; p++) rings.push({ points: p, diameter: round(diameter + ((next[1] - diameter) * (p - points)) / (next[0] - points)) });
  });
  return rings;
}

// The other way round: the fewest rings from which the others follow, to within a rounding.
export function measuredOf(rings) {
  const r = [...rings].sort((a, b) => a.points - b.points), keep = new Set([0, r.length - 1]);
  const split = (from, to) => {
    let worst = 0.1, at = -1;
    for (let i = from + 1; i < to; i++) {
      const even = r[from].diameter + ((r[to].diameter - r[from].diameter) * (r[i].points - r[from].points)) / (r[to].points - r[from].points), off = Math.abs(even - r[i].diameter);
      if (off > worst) [worst, at] = [off, i];
    }
    if (at >= 0) { keep.add(at); split(from, at); split(at, to); }
  };
  split(0, r.length - 1);
  return new Map([...keep].sort((a, b) => a - b).map((i) => [r[i].points, r[i].diameter]));
}

// A usual place for each target.
export function layout(n, width, height) {
  const at = (x, y) => ({ left: round(width * x), top: round(height * y) });
  if (n === 5) return [at(0.25, 0.25), at(0.75, 0.25), at(0.25, 0.75), at(0.75, 0.75), at(0.5, 0.5)];
  const columns = Math.ceil(Math.sqrt(n)), rows = Math.ceil(n / columns);
  return Array.from({ length: n }, (_, i) => {
    const row = Math.floor(i / columns), here = row === rows - 1 ? n - columns * row : columns;
    return at(((i % columns) + 0.5) / here, (row + 0.5) / rows);
  });
}

// name: a text, or an object with a text per language.
export function buildCard({ name, width, height, black, white, measured, targets }) {
  const rings = ringsBetween(measured);
  return { format: 1, name: typeof name === 'string' ? { en: name, nl: name } : name, width, height,
    targets: targets.map((p) => ({ x: round(p.left - width / 2), y: round(height / 2 - p.top), ...(black > 0 && { black }), ...(white > 0 && { white }), rings })) };
}

// null: made elsewhere, in a way this screen cannot show.
export function partsOf(card, lang) {
  if (!card.targets.every((x) => x.rings)) return null;
  const first = card.targets[0], same = (t) => t.black === first.black && t.white === first.white && JSON.stringify(t.rings) === JSON.stringify(first.rings);
  const points = first.rings.map((r) => r.points).sort((a, b) => a - b);
  if (!card.targets.every(same) || points.some((p, i) => p !== points[0] + i)) return null;
  return { name: card.name[lang], width: card.width, height: card.height, black: first.black, white: first.white, measured: measuredOf(first.rings),
    targets: card.targets.map((t) => ({ left: round(t.x + card.width / 2), top: round(card.height / 2 - t.y) })) };
}

// Is there a ring or a figure, partly, where the target does not measure?
export function outside(card, opening, isRound) {
  return card.targets.some((t) => {
    if (t.outline) return t.outline.some((v, i, all) => i % 2 === 0 && (isRound ? Math.hypot(t.x + v, t.y + all[i + 1]) : Math.max(Math.abs(t.x + v), Math.abs(t.y + all[i + 1]))) > opening / 2);
    const r = Math.max(...t.rings.map((x) => x.diameter)) / 2;
    return (isRound ? Math.hypot(t.x, t.y) : Math.max(Math.abs(t.x), Math.abs(t.y))) + r > opening / 2;
  });
}
