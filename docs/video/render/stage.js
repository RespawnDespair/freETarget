// The box in 3D, in the field or on a plain background, for scenes 9 to 16.
import * as THREE from 'three';
import { RoomEnvironment } from 'three/addons/environments/RoomEnvironment.js';
import { build, setCard, LIGHT, H, D, CY, CARD_Z, TRAP_Z, std, rr } from './box.js';
import { sky, field } from './field.js';
import { W, HH, C, SANS, lerp, smooth, clamp, text, drawCard, label } from './lib.js';
export { THREE, D, CY, CARD_Z, TRAP_Z, std };
export function cardTexture(holes = [], paint) { const S = 1400, c = document.createElement('canvas'); c.width = c.height = S; const g = c.getContext('2d'); g.translate(S / 2, S / 2); drawCard(g, S / 140); g.fillStyle = '#050505'; for (const [x, y] of holes) { g.beginPath(); g.arc(x * S / 140, -y * S / 140, 2.4 * S / 140, 0, 7); g.fill(); } paint?.(g, S / 140); const t = new THREE.CanvasTexture(c); t.colorSpace = THREE.SRGBColorSpace; t.anisotropy = 8; return t; }
export function stage({ outside = false, evening = 0, holes = [], bg = '#ECE8DF' } = {}) {
  const gl = document.createElement('canvas'); gl.width = W; gl.height = HH; const r3 = new THREE.WebGLRenderer({ canvas: gl, antialias: true, alpha: true, preserveDrawingBuffer: true, logarithmicDepthBuffer: true }); r3.setSize(W, HH, false); r3.shadowMap.enabled = true; r3.shadowMap.type = THREE.PCFSoftShadowMap; r3.toneMapping = THREE.ACESFilmicToneMapping; r3.toneMappingExposure = outside ? lerp(1.02, 1.12, evening) : 1.08;
  const sc = new THREE.Scene(); sc.environment = new THREE.PMREMGenerator(r3).fromScene(new RoomEnvironment(), .04).texture; sc.environmentIntensity = outside ? lerp(.55, .26, evening) : .7; let wind;
  if (outside) { sc.fog = new THREE.Fog(evening ? 0xd9b49a : 0xcfdbdd, 20000, evening ? 380000 : 520000); const s = sky(); if (evening) { const c = document.createElement('canvas'); c.width = 4; c.height = 512; const g = c.getContext('2d'), l = g.createLinearGradient(0, 0, 0, 512); [[0, '#2c4272'], [.3, '#6b6f9c'], [.42, '#c98f86'], [.485, '#f3b98a'], [.5, '#f6cfa0'], [1, '#c9a98a']].forEach(a => l.addColorStop(...a)); g.fillStyle = l; g.fillRect(0, 0, 4, 512); s.material.map = new THREE.CanvasTexture(c); s.material.map.colorSpace = THREE.SRGBColorSpace; } sc.add(s); const f = field(); wind = f.userData.wind; sc.add(f); }
  else { const f = new THREE.Mesh(new THREE.PlaneGeometry(8000, 8000), new THREE.ShadowMaterial({ opacity: .22 })); f.rotation.x = -Math.PI / 2; f.position.y = -H / 2 - 8; f.receiveShadow = true; sc.add(f); }
  let tex = cardTexture(holes); setCard(tex); const model = build('soft'), { parts } = model; sc.add(model.root);
  const sun = new THREE.DirectionalLight(evening ? 0xffbd85 : 0xfff0d2, outside ? lerp(3.1, 3.4, evening) : 2.1); sun.position.set(...(evening ? [-3400, 1100, 2400] : outside ? [-2600, 3000, 2600] : [-900, 1700, 1500])); sun.castShadow = true; sun.shadow.mapSize.set(4096, 4096); const q = outside ? 2200 : 700; Object.assign(sun.shadow.camera, { left: -q, right: q, top: q, bottom: -q, near: 100, far: 9000 }); sun.shadow.bias = -.0004; sun.shadow.normalBias = 2; sc.add(sun); if (!outside) { const back = sun.clone(); back.castShadow = false; back.intensity = 1.2; back.position.set(1100, 900, -1500); sc.add(back); } sc.add(new THREE.HemisphereLight(evening ? 0xc7b4d6 : 0xcfe2f2, outside ? 0x6d7a45 : 0xd8d2c4, outside ? lerp(.8, 1, evening) : .9));
  const cam = new THREE.PerspectiveCamera(30, W / HH, 60, 500000);
  const api = { sc, cam, model, parts, r3,
    /** Light around the card: amounts of white, green and red. */
    light(mode, to = mode, k = 1) { const a = LIGHT[mode], b = LIGHT[to], mix = i => new THREE.Color(a[i]).lerp(new THREE.Color(b[i]), k); parts.ledMat.color.copy(mix(0)); parts.carrierMat.emissive.copy(mix(1)); parts.cardMat.emissive.copy(mix(1)); parts.cardMat.emissiveIntensity = lerp(to === 'white' && mode === 'white' ? .5 : .85, to === 'white' ? .5 : .95, k); parts.cardMat.color.copy(mix(3)); },
    card(t) { parts.cardMat.map = parts.cardMat.emissiveMap = t; },
    /** 0 = solid, 1 = see-through. */
    ghost(x, low = .2) { parts.shell.forEach(m => { const tr = x > 0; if (m.material.transparent !== tr) m.material.needsUpdate = true; m.material.transparent = tr; m.material.opacity = lerp(1, low, x); m.material.depthWrite = x < .5; m.castShadow = x < .5; }); },
    pose({ lid = 0, ring = 0, side = 0, door = 0, trap = 0 } = {}) { parts.lid.position.y = 200 * lid; parts.ring.position.set(side, 0, ring); parts.door.rotation.y = -1.95 * door; parts.trap.position.z = -trap; },
    /** Camera from keys [t, azimuth, polar, distance, aim x, aim y, aim z, fov, shift]; eased between keys. Shift moves the picture sideways, in parts of the width. */
    look(T, KEY) { let n = 0; while (n < KEY.length - 2 && T > KEY[n + 1][0]) n++; const a = KEY[n], b = KEY[Math.min(n + 1, KEY.length - 1)], k = b === a ? 0 : smooth((T - a[0]) / (b[0] - a[0])), v = i => lerp(a[i] ?? (i === 7 ? 30 : 0), b[i] ?? (i === 7 ? 30 : 0), k), tgt = new THREE.Vector3(v(4), v(5), v(6)); cam.fov = v(7); const sh = v(8); if (sh) cam.setViewOffset(W, HH, -sh * W, 0, W, HH); else cam.clearViewOffset(); cam.updateProjectionMatrix(); cam.position.setFromSphericalCoords(v(3), v(2), v(1)).add(tgt); cam.lookAt(tgt); cam.updateMatrixWorld(); },
    render(g, T) { if (wind) wind.value = T; if (!outside) { g.fillStyle = bg; g.fillRect(0, 0, W, HH); } r3.render(sc, cam); g.drawImage(gl, 0, 0); },
    at(x, y, z) { const p = new THREE.Vector3(x, y, z).project(cam); return [(p.x + 1) / 2 * W, (1 - p.y) / 2 * HH]; },
    in(obj, x, y, z) { obj.updateWorldMatrix(true, false); const p = obj.localToWorld(new THREE.Vector3(x, y, z)); return api.at(p.x, p.y, p.z); } };
  api.light('white'); return api;
}
/** Label with a line to a point on the screen. */
export function callout(g, [px, py], dx, dy, s, sub, a) {
  if (a <= 0) return; const ex = px + dx * Math.min(1, a * 1.4), ey = py + dy * Math.min(1, a * 1.4); g.save(); g.globalAlpha = a; g.strokeStyle = C.ink; g.lineWidth = 6; g.beginPath(); g.moveTo(px, py); g.lineTo(ex, ey); g.stroke(); g.strokeStyle = '#fff'; g.lineWidth = 2.5; g.stroke(); g.fillStyle = C.wave; g.strokeStyle = '#fff'; g.lineWidth = 3; g.beginPath(); g.arc(px, py, 10, 0, 7); g.fill(); g.stroke();
  g.font = `600 34px ${SANS}`; const w1 = g.measureText(s).width; g.font = `400 26px ${SANS}`; const w = Math.max(w1, sub ? g.measureText(sub).width : 0) + 36, x0 = dx < 0 ? ex - w : ex, h = sub ? 100 : 62; g.fillStyle = 'rgba(20,22,24,.9)'; g.beginPath(); g.roundRect(x0, ey - 32, w, h, 8); g.fill(); text(g, s, x0 + 18, ey + 12, { size: 34, weight: 600, color: '#fff' }); if (sub) text(g, sub, x0 + 18, ey + 50, { size: 26, color: '#E8C9B4' }); g.restore();
}
/** Dark band on the right for text over a 3D picture. */
export function shade(g, x, a) { if (a <= 0) return; const l = g.createLinearGradient(x, 0, W, 0); l.addColorStop(0, 'rgba(16,18,20,0)'); l.addColorStop(.3, `rgba(16,18,20,${.72 * a})`); l.addColorStop(1, `rgba(16,18,20,${.84 * a})`); g.fillStyle = l; g.fillRect(x, 0, W - x, HH); }
