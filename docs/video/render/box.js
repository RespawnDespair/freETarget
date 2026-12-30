// Box model from the e-target housing concept (design-v6 in workshop-designs), sizes in mm.
import * as THREE from 'three';
export const H = 410, D = 290, CY = 8, CAP = 16, FZ = D / 2, CARD_Z = 115, PAPER_Z = 110, TRAP_Z = 81;
const state = { step: 0, view: 'iso', ring: 'soft', light: 'white' };
export const LIGHT = { white: [0xffdca6, 0xffe2b4, .42, 0xffffff], green: [0x35ff6a, 0x18ff50, .6, 0x8fd9a0], red: [0xff3a2a, 0xff2010, .7, 0xe89a90] };   // strip, gloed, sterkte, kaart

export const std = (color, roughness = .72, o = {}) => new THREE.MeshStandardMaterial({ color, roughness, ...o });
const LAC = 0x202226, PRN = 0x303236;
export function rr(w, h, r, x = 0, y = 0, P = THREE.Shape) {
  const s = new P(), a = x - w / 2, b = y - h / 2;
  s.moveTo(a + r, b); s.lineTo(a + w - r, b); s.absarc(a + w - r, b + r, r, -Math.PI / 2, 0);
  s.lineTo(a + w, b + h - r); s.absarc(a + w - r, b + h - r, r, 0, Math.PI / 2);
  s.lineTo(a + r, b + h); s.absarc(a + r, b + h - r, r, Math.PI / 2, Math.PI);
  s.lineTo(a, b + r); s.absarc(a + r, b + r, r, Math.PI, Math.PI * 1.5);
  return s;
}
const circ = (r, x = 0, y = 0, P = THREE.Path) => { const p = new P(); p.absarc(x, y, r, 0, Math.PI * 2); return p; };
const ext = (s, depth, bevel = 0) => new THREE.ExtrudeGeometry(s, { depth, curveSegments: 48, bevelEnabled: bevel > 0, bevelSize: bevel, bevelThickness: bevel, bevelOffset: -bevel, bevelSegments: 4 });

let cardTex = null;
export const setCard = t => { cardTex = t; };

export function build(ringKind) {
  const W = ringKind === 'round' ? 320 : 300, p = 30, root = new THREE.Group();
  const parts = { lid: new THREE.Group(), ring: new THREE.Group(), roll: new THREE.Group(), strip: new THREE.Group(), pinch: new THREE.Group(), door: new THREE.Group(), trap: new THREE.Group(), shell: [] };
  root.add(parts.lid, parts.ring, parts.roll, parts.strip, parts.pinch, parts.door, parts.trap);
  const add = (geo, mat, x = 0, y = 0, z = 0, rx = 0, ry = 0, rz = 0, to = root) => { const m = new THREE.Mesh(geo, mat); m.position.set(x, y, z); m.rotation.set(rx, ry, rz); m.castShadow = m.receiveShadow = true; to.add(m); return m; };
  const shell = m => { parts.shell.push(m); return m; };
  const colH = H - 2 * CAP, gap = .6, fw = W - 2 * p - 2 * gap, fh = colH - 2 * gap;

  // Hoekprofielen in twee delen (printbed 250); de naad ligt op de hoogte van het hart van de ring
  const q = new THREE.Shape(); q.moveTo(p, 0); q.absarc(0, 0, p, 0, Math.PI / 2); q.lineTo(0, p - 4); q.absarc(0, 0, p - 4, Math.PI / 2, 0, true); q.lineTo(p, 0);
  for (const [sx, sz, rot] of [[1, 1, 0], [-1, 1, -Math.PI / 2], [-1, -1, Math.PI], [1, -1, Math.PI / 2]])
    for (const [y0, y1] of [[-colH / 2, CY - .7], [CY + .7, colH / 2]]) {
      const geo = ext(q, y1 - y0); geo.rotateX(-Math.PI / 2);
      shell(add(geo, std(PRN), sx * (W / 2 - p), y0, sz * (D / 2 - p), 0, rot - Math.PI / 2, 0));
    }
  // Zijwanden met handgrepen
  const side = new THREE.Shape(rr(D - 2 * p - 2 * gap, fh, 1).getPoints(4)); side.holes.push(rr(104, 28, 13.9, -10, 128, THREE.Path));
  for (const s of [1, -1]) { const geo = ext(side, 3); geo.translate(0, 0, -3); shell(add(geo, std(LAC, .6), s * W / 2, 0, 0, 0, s * Math.PI / 2, 0)); }
  // Bodem en deksel
  const cap = () => { const g = ext(rr(W, D, p), CAP - 8, 4); g.rotateX(-Math.PI / 2); return g; };
  add(cap(), std(PRN), 0, -H / 2 + 4, 0);
  shell(add(cap(), std(PRN), 0, H / 2 - CAP + 4, 0, 0, 0, 0, parts.lid));
  const under = ext(rr(W - 14, D - 14, p - 7), 5); under.rotateX(-Math.PI / 2); shell(add(under, std(0x26282b), 0, H / 2 - CAP - 5, 0, 0, 0, 0, parts.lid));

  // Front met gat
  const front = new THREE.Shape(rr(fw, fh, 1).getPoints(4));
  const hole = P => ringKind === 'round' ? circ(121.5, 0, CY, P) : rr(188, 188, 20, 0, CY, P);
  front.holes.push(hole(THREE.Path));
  const fg = ext(front, 3); fg.translate(0, 0, FZ - 3); shell(add(fg, std(LAC, .6)));
  // Ledstrip aan de binnenrand van het gat; blijft in de kist, dus geen draad naar de ring
  const led = hole(THREE.Shape).getPoints(24).map(v => new THREE.Vector2(v.x, v.y));
  const lp = []; for (let i = 0; i < led.length - 1; i++) { const a = led[i], b = led[i + 1]; lp.push(a.x, a.y, FZ - 5, b.x, b.y, FZ - 5, b.x, b.y, FZ - 14, a.x, a.y, FZ - 5, b.x, b.y, FZ - 14, a.x, a.y, FZ - 14); }
  const lg = new THREE.BufferGeometry(); lg.setAttribute('position', new THREE.Float32BufferAttribute(lp, 3)); lg.computeVertexNormals();
  const ledMesh = add(lg, new THREE.MeshBasicMaterial({ color: 0xffdca6, side: THREE.DoubleSide })); ledMesh.castShadow = false; parts.ledMat = ledMesh.material;

  // Achterdeur: scharniert van achteren gezien links, elektronica op dragers aan de binnenkant
  const dr = parts.door, hx = fw / 2; dr.position.set(hx, 0, -D / 2 - 4.5);
  const dadd = (geo, mat, x, y, z, rx = 0, ry = 0, rz = 0) => add(geo, mat, x - hx, y, z + 4.5, rx, ry, rz, dr);
  shell(dadd(ext(rr(fw, fh, 1), 3), std(LAC, .6), 0, 0, 0));
  // Oled in de deur, 130 boven het hart
  shell(dadd(ext(rr(30, 19, 3), 1.2, .4), std(PRN), 0, CY + 130, -1)); shell(dadd(ext(rr(24, 13, 1), .4), new THREE.MeshBasicMaterial({ color: 0x0b1a2a }), 0, CY + 130, -1.7));
  for (const [y, w] of [[3, 17], [0, 14], [-3, 9]]) shell(dadd(new THREE.BoxGeometry(w, 1.1, .3), new THREE.MeshBasicMaterial({ color: 0x9fdcff }), 9 - w / 2, CY + 130 + y, -1.9));
  dadd(ext(rr(34, 34, 3), 5), std(0xd08a2e, .7), 0, CY + 129, 3);
  // Geprinte scharnieren: onderhelft aan de kist, bovenhelft aan de deur
  for (const y of [-145, 0, 145]) {
    shell(add(new THREE.CylinderGeometry(4.5, 4.5, 19, 32), std(PRN), hx, y - 10, -D / 2 - 4.5)); shell(add(new THREE.BoxGeometry(9, 19, 8), std(PRN), hx + 5, y - 10, -D / 2 - 1));
    shell(dadd(new THREE.CylinderGeometry(4.5, 4.5, 19, 32), std(PRN), hx, y + 10, -4.5)); shell(dadd(new THREE.BoxGeometry(32, 19, 3), std(PRN), hx - 16, y + 10, -1.5));
    for (const x of [14, 26]) shell(dadd(new THREE.CylinderGeometry(2.7, 2.7, 1.6, 24), std(0x55585d, .4, { metalness: .8 }), hx - x, y + 10, -3.6, Math.PI / 2));
  }
  // Magneetsluiting en greepje
  for (const y of [-172, -148, 126, 150]) for (const [f, z, zm] of [[dadd, 6, 9.2], [(g, m, x, yy, zz, a = 0) => add(g, m, x, yy, zz - D / 2, a), 13, 9.8]]) { f(new THREE.BoxGeometry(17, 23, 6), std(0xd08a2e, .7), -111, y, z); f(new THREE.CylinderGeometry(5, 5, .6, 32), std(0xc9ccd0, .3, { metalness: .9 }), -111, y, zm, Math.PI / 2); }
  shell(dadd(new THREE.BoxGeometry(5, 64, 12), std(PRN), -hx + 9, 0, -6)); shell(dadd(new THREE.BoxGeometry(14, 64, 2.5), std(PRN), -hx + 9, 0, -1.2));
  shell(dadd(ext(rr(28, 20, 5), 1.6, .6), std(PRN), 60, -150, -1.4));
  shell(dadd(ext(rr(9.2, 3.4, 1.6), .4), std(0xa8abb0, .35, { metalness: .9 }), 60, -150, -2.6));
  shell(dadd(ext(rr(7.6, 2, 1), .4), new THREE.MeshBasicMaterial({ color: 0 }), 60, -150, -2.9));
  const board = (x, y, w, h, c) => { dadd(ext(rr(w + 14, h + 14, 4), 3), std(0xd08a2e, .7), x, y, 5);
    for (const a of [-1, 1]) for (const b of [-1, 1]) dadd(new THREE.CylinderGeometry(2.6, 2.6, 6, 20), std(0xb9bcc0, .35, { metalness: .9 }), x + a * (w / 2 + 3.5), y + b * (h / 2 + 3.5), 9, Math.PI / 2);
    dadd(new THREE.BoxGeometry(w, h, 5), std(c, .55), x, y, 10.4); };
  dadd(ext(rr(170, 176, 5), 2), std(0x3a3d42, .8), 0, 20, 3);
  board(-42, 38, 28, 62, 0x15171a); dadd(new THREE.BoxGeometry(18, 25, 3), std(0xb9bcc0, .35, { metalness: .8 }), -42, 52, 14);
  board(36, 60, 44, 28, 0x1d6b45); board(36, 6, 44, 28, 0x1d3f6b);
  for (let i = 0; i < 4; i++) dadd(new THREE.BoxGeometry(12, 7, 8), std(0xe9e6dd, .6), -52 + i * 30, -42, 9);

  // Ring: ronde schotel, buitenrand rond of zacht vierkant. Kaart zit op de achterkant.
  const dish = r => { const pts = [[r, 9], [r - 2, 7], [96, 1], [80, -6], [79, -8], [70, -10], [70, -12], [74, -12]].filter((a, i) => i < 2 || a[0] < r - 2); const g = new THREE.LatheGeometry(pts.map(a => new THREE.Vector2(...a)), 128); g.rotateX(Math.PI / 2); return g; };
  const ringMat = std(PRN, .72, { side: THREE.DoubleSide });
  if (ringKind === 'round') {
    const g = new THREE.LatheGeometry([[124, 0], [124, 7], [122, 9], [114, 9]].map(a => new THREE.Vector2(...a)), 128); g.rotateX(Math.PI / 2);
    add(g, ringMat, 0, CY, FZ, 0, 0, 0, parts.ring); add(dish(114), ringMat, 0, CY, FZ, 0, 0, 0, parts.ring);
  } else {
    const o = rr(208, 208, 36, 0, CY); o.holes.push(circ(92, 0, CY));
    add(ext(o, 5, 2), ringMat, 0, 0, FZ + 2, 0, 0, 0, parts.ring); add(dish(94), ringMat, 0, CY, FZ, 0, 0, 0, parts.ring);
  }
  const tr = ringKind === 'round' ? 118.5 : 99, off = ringKind === 'round' ? 9 : 9;
  for (let i = 0; i < 4; i++) { const a = i * Math.PI / 2, l = ringKind === 'round' ? 9 : 5; add(new THREE.BoxGeometry(i % 2 ? 1.6 : l, i % 2 ? l : 1.6, .8), std(0xd9d2c2, .6), Math.cos(a) * tr, CY + Math.sin(a) * tr, FZ + off, 0, 0, 0, parts.ring); }
  const carrier = rr(172, 172, 3, 0, CY); carrier.holes.push(rr(126, 126, 3, 0, CY, THREE.Path));
  parts.carrierMat = std(0x8b8578, .9, { emissive: 0xffe2b4, emissiveIntensity: .12 }); parts.cardMat = std(0xffffff, .9, { map: cardTex, emissiveMap: cardTex, emissive: 0xffe2b4, emissiveIntensity: .42, side: THREE.DoubleSide });
  add(ext(carrier, 2), parts.carrierMat, 0, 0, CARD_Z - 2.5, 0, 0, 0, parts.ring);
  add(new THREE.PlaneGeometry(140, 140), parts.cardMat, 0, CY, CARD_Z, 0, 0, 0, parts.ring);
  for (const [x, y] of [[-1, -1], [1, -1], [-1, 1], [1, 1]]) add(new THREE.CylinderGeometry(4, 4, 24, 20), std(PRN), x * 78, CY + y * 78, CARD_Z + 11, Math.PI / 2, 0, 0, parts.ring);

  // Microfoonplaat met vier microfoons op de diagonalen
  const pw = W / 2 - 12, plate = new THREE.Shape();
  [[-pw, -189], [-62, -189], [-62, CY - 86], [62, CY - 86], [62, -189], [pw, -189], [pw, 170], [64, 170], [64, CY + 86], [-64, CY + 86], [-64, 170], [-pw, 170]].forEach(([x, y], i) => i ? plate.lineTo(x, y) : plate.moveTo(x, y)); plate.holes.push(rr(163, 145, 3, 0, CY, THREE.Path));
  add(ext(plate, 3), std(0xb08d5d, .85), 0, 0, TRAP_Z + 1);
  for (const [sx, sy] of [[1, 1], [-1, 1], [-1, -1], [1, -1]]) {
    const m = new THREE.Group(), a = Math.atan2(sy, sx); m.position.set(sx * 106, CY + sy * 106, 0); m.rotation.z = a; root.add(m);
    add(new THREE.BoxGeometry(33, 15, 1.6), std(0xa3262a, .6), 17, 0, TRAP_Z + 9, 0, 0, 0, m);
    add(new THREE.CylinderGeometry(4.9, 4.9, 8, 32), std(0xc3c6ca, .3, { metalness: .9 }), 1, 0, TRAP_Z + 13, 0, 0, Math.PI / 2, m);
  }
  // Steunen: alles zit via plaat B, de zijwanden of het front aan de bodem
  const pr = () => std(0xd08a2e, .7);
  for (const [sx, sy] of [[1, 1], [-1, 1], [-1, -1], [1, -1]]) { const m = new THREE.Group(); m.position.set(sx * 106, CY + sy * 106, 0); m.rotation.z = Math.atan2(sy, sx); root.add(m); add(new THREE.BoxGeometry(28, 17, 4.4), pr(), 19, 0, TRAP_Z + 6.1, 0, 0, 0, m); }
  const ff = rr(236, 236, 8, 0, CY); ff.holes.push(rr(190, 190, 21, 0, CY, THREE.Path)); add(ext(ff, 13), pr(), 0, 0, FZ - 16);              // frontframe
  for (const s of [1, -1]) {
    for (const [x, y] of [[108, 35], [108, -35], [75, 108], [75, -108]]) add(new THREE.CylinderGeometry(4.5, 4.5, 45, 24), pr(), s * x, CY + y, 107, Math.PI / 2);   // afstandsbussen
    add(new THREE.BoxGeometry(22, 356, 3), pr(), s * 136, -9, TRAP_Z - .5); add(new THREE.BoxGeometry(3, 356, 16), pr(), s * 145.5, -9, TRAP_Z - 7);                  // hoeklijst plaat B
    add(new THREE.BoxGeometry(16, 3, 176), pr(), s * 139, -187.5, -30); add(new THREE.BoxGeometry(3, 16, 176), pr(), s * 145.5, -181, -30);                           // hoeklijst bodem
    for (const z of [TRAP_Z - 10, TRAP_Z - 188]) add(new THREE.BoxGeometry(12, 14, 20), pr(), s * 123.4, -182, z);                                                   // hoekblokken wangen
    add(new THREE.BoxGeometry(26, 40, 4), pr(), s * 67, CY + 120, TRAP_Z - 1); add(new THREE.BoxGeometry(4, 26, 42), pr(), s * 54, CY + 100, 91);                      // armen rolhouder
    add(new THREE.BoxGeometry(4, 104, 56), pr(), s * 58, -133, 108); add(new THREE.BoxGeometry(24, 44, 6), pr(), s * 68, -160, TRAP_Z - 2);                          // zijplaat en oor aandrijfmodule
  }
  add(new THREE.BoxGeometry(114, 4, 40), pr(), 0, -183, 108);
  // Papierbak onder de slede
  add(new THREE.BoxGeometry(196, 2, 190), std(PRN), 0, -188, -24); for (const s of [1, -1]) { add(new THREE.BoxGeometry(2, 34, 190), std(PRN), s * 97, -171, -24); add(new THREE.BoxGeometry(196, 34, 2), std(PRN), 0, -171, -24 + s * 94); }
  // Stalen vanger op een slede met klemwangen en aanslag
  const tg = parts.trap, st = () => std(0x6e7378, .5, { metalness: .65 }), ty = CY - 112.5 + 96.5, tz = TRAP_Z - 85;
  const tadd = (geo, mat, x, y, z, rx = 0, ry = 0, rz = 0) => add(geo, mat, x, y, z, rx, ry, rz, tg);
  for (const s of [1, -1]) { tadd(new THREE.BoxGeometry(3, 193, 170), st(), s * 83.5, ty, tz); tadd(new THREE.BoxGeometry(164, 3, 170), st(), 0, ty + s * 95, tz); }
  tadd(new THREE.BoxGeometry(164, 190, 3), st(), 0, ty, TRAP_Z - 168.5); tadd(new THREE.BoxGeometry(164, 40, 3), st(), 0, CY - 92.5, TRAP_Z - 1.5);
  const ply = () => std(0xb08d5d, .85), or2 = () => std(0xd08a2e, .7);
  tadd(new THREE.BoxGeometry(214, 6, 196), ply(), 0, CY - 128, TRAP_Z - 98);                      // sledeblad 2 x 3 mm
  tadd(new THREE.BoxGeometry(160, 12, 160), std(0xc9a671, .85), 0, CY - 119, tz);                  // vulplaten
  for (const s of [1, -1]) {
    tadd(new THREE.BoxGeometry(8, 62, 120), or2(), s * 89.5, CY - 94, tz); tadd(new THREE.BoxGeometry(18, 6, 120), or2(), s * 97, CY - 122, tz);
    for (const z of [-40, 40]) tadd(new THREE.CylinderGeometry(7, 7, 8, 24), std(0x26282b), s * 100, CY - 115, tz + z);
    add(new THREE.BoxGeometry(8, 8, 200), std(PRN), s * 112, CY - 128, TRAP_Z - 100); add(new THREE.BoxGeometry(3, 66, 200), ply(), s * 116, CY - 164, TRAP_Z - 100);
  }
  add(new THREE.BoxGeometry(14, 20, 12), or2(), -108, CY - 158, TRAP_Z - 192); add(new THREE.BoxGeometry(9, 42, 4), or2(), -107, CY - 142, TRAP_Z - 200); add(new THREE.CylinderGeometry(6, 6, 6, 28), std(0x26282b), -107, CY - 157, TRAP_Z - 204, Math.PI / 2);
  tadd(new THREE.BoxGeometry(100, 34, 6), or2(), 0, CY - 108, TRAP_Z - 173.5);
  tadd(new THREE.BoxGeometry(70, 6, 14), or2(), 0, CY - 128, TRAP_Z - 202);                        // greep

  // Papierrol op een as in twee open gleuven
  const RY = CY + 134, RZ = 78, RR = 29;
  for (const s of [1, -1]) { const y = new THREE.Shape(); y.moveTo(-20, 0); y.lineTo(20, 0); y.lineTo(16, 48); y.lineTo(5, 48); y.lineTo(5, 34); y.absarc(0, 34, 5, 0, Math.PI, true); y.lineTo(-5, 48); y.lineTo(-16, 48);
    const g = ext(y, 4); g.translate(0, 0, -2); add(g, std(0xd08a2e, .7), s * 54, RY - 34, RZ, 0, Math.PI / 2, 0); }
  add(new THREE.CylinderGeometry(RR, RR, 90, 64), std(0x17181a, .95), 0, RY, RZ, 0, 0, Math.PI / 2, parts.roll);
  add(new THREE.CylinderGeometry(4.5, 4.5, 118, 24), std(0xd08a2e, .7), 0, RY, RZ, 0, 0, Math.PI / 2, parts.roll);
  // Strook: van de rol omlaag achter de kaart, door de aandrijving, naar de opvangla onder de vanger
  const path = [[RZ + RR, RY], [PAPER_Z, RY - 30], [PAPER_Z, 55], [PAPER_Z, 0], [PAPER_Z, -80], [PAPER_Z, -112], [PAPER_Z - 6, -130], [PAPER_Z - 22, -143], [45, -153], [-25, -166], [-85, -178]];
  const curve = new THREE.CatmullRomCurve3(path.map(([z, y]) => new THREE.Vector3(0, y, z)), false, 'centripetal'), N = 160, pos = [], idx = [];
  for (let i = 0; i <= N; i++) { const v = curve.getPointAt(i / N); pos.push(-45, v.y, v.z, 45, v.y, v.z); if (i < N) { const a = i * 2; idx.push(a, a + 2, a + 1, a + 1, a + 2, a + 3); } }
  const sg = new THREE.BufferGeometry(); sg.setAttribute('position', new THREE.Float32BufferAttribute(pos, 3)); sg.setIndex(idx); sg.computeVertexNormals();
  const strip = add(sg, std(0x2b2c2f, .95, { side: THREE.DoubleSide }), 0, 0, 0, 0, 0, 0, parts.strip); parts.stripGeo = sg; parts.stripN = idx.length;
  // Aandrijving: rubberrol achter de strook, oranje aandrukrol ervoor, motor onder de vanger
  add(new THREE.CylinderGeometry(3, 3, 116, 24), std(0xa8abb0, .35, { metalness: .9 }), 0, CY - 100, PAPER_Z + 7, 0, 0, Math.PI / 2);
  add(new THREE.CylinderGeometry(8, 8, 113, 40), std(0x3b3d41, .95), 0, CY - 100, PAPER_Z - 8.5, 0, 0, Math.PI / 2);
  add(new THREE.CylinderGeometry(14, 14, 19, 48), std(0xa8abb0, .35, { metalness: .9 }), 46.5, -127, 127, 0, 0, Math.PI / 2);                                     // stappenmotor 28BYJ-48
  for (const [y, z, g] of [[-127, 127, 13.2], [-120.7, 105.5, 10], [CY - 100, PAPER_Z - 8.5, 19.6]]) add(new THREE.CylinderGeometry(g, g, 2, 48), std(0xe9e6dd, .6), 61, y, z, 0, 0, Math.PI / 2);       // tandwielen
  const or = () => std(0xd08a2e, .7);
  add(new THREE.CylinderGeometry(6.5, 6.5, 96, 40), std(0x3b3d41, .95), 0, CY - 100, PAPER_Z + 7, 0, 0, Math.PI / 2);
  add(new THREE.CylinderGeometry(3, 3, 108, 24), std(0xa8abb0, .35, { metalness: .9 }), 0, CY + 94, PAPER_Z - 3.5, 0, 0, Math.PI / 2);
  // Trechter onder de kaarthouder: mond van strook tot vlak achter het front
  const fs = new THREE.Shape(); fs.moveTo(PAPER_Z + 1.5, CY - 97); fs.lineTo(PAPER_Z + 18, CY - 89); fs.lineTo(PAPER_Z + 19.5, CY - 90.5); fs.lineTo(PAPER_Z + 3, CY - 99);
  const fg2 = ext(fs, 112); fg2.translate(0, 0, -56); fg2.rotateY(-Math.PI / 2); add(fg2, or());
  for (const s of [1, -1]) add(new THREE.BoxGeometry(3, 12, 20), or(), s * 57, CY - 95, PAPER_Z + 9);
  add(new THREE.CylinderGeometry(5, 5, 6, 32), or(), 78, CY - 83, TRAP_Z + 6, Math.PI / 2);
  // Voetjes
  for (const x of [-1, 1]) for (const z of [-1, 1]) add(new THREE.CylinderGeometry(11, 11, 8, 32), std(0x0a0a0a, 1), x * (W / 2 - 40), -H / 2 - 4, z * 100);
  return { root, parts };
}

