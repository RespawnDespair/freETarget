// The card he shot at: 140 x 140 mm, ten rings, sizes read from his photo. The print sits .6 mm right and 2.7 mm low on the card.
export function drawCard(g, k, { numbers = true, ink = '#17181A', bg = '#F6F3EA' } = {}) {
  const R = i => 65 - 6.45 * i; g.save(); g.fillStyle = bg; g.fillRect(-70 * k, -70 * k, 140 * k, 140 * k); g.translate(.6 * k, 2.7 * k); g.lineWidth = .4 * k; g.fillStyle = ink;
  g.beginPath(); g.arc(0, 0, R(6) * k, 0, 7); g.fill(); for (let i = 0; i < 10; i++) { g.strokeStyle = i > 5 ? bg : ink; g.beginPath(); g.arc(0, 0, R(i) * k, 0, 7); g.stroke(); }
  if (numbers) { g.font = `500 ${3.2 * k}px "IBM Plex Sans"`; g.textAlign = 'center'; g.textBaseline = 'middle'; for (let i = 0; i < 8; i++) { const r = (R(i) + R(i + 1)) / 2 * k; g.fillStyle = i > 5 ? bg : ink; for (const [x, y] of [[r, 0], [-r, 0], [0, r], [0, -r]]) g.fillText(i + 1, x, y); } }
  g.restore();
}
