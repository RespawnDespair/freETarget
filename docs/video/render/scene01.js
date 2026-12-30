import * as THREE from 'three';
import { RoomEnvironment } from 'three/addons/environments/RoomEnvironment.js';
import { build, setCard, LIGHT, CY, CARD_Z, TRAP_Z, D } from './box.js';
import { sky, field } from './field.js';
import { W, HH, C, SANS, clamp, lerp, smooth, on, win, text, drawCard, dot, pictures } from './lib.js';
import { device } from './device.js';
export const lead = 1.9, tail = 1.5;
const SHOTS = [{ t: -.9, x: 8.1, y: 10.9 }, { t: 5.35, x: -5.1, y: 4.1 }];
export const sfx = SHOTS.map((s, i) => ({ t: s.t, kind: 'shot', gain: i ? .45 : .9 }));
let page, r3, sc, cam, model, wind, tex = [], rings = [], mics = [], esp, gl;
const cardTexture = n => { const S = 1400, c = document.createElement('canvas'); c.width = c.height = S; const g = c.getContext('2d'); g.translate(S / 2, S / 2); drawCard(g, S / 140); for (const { x, y } of SHOTS.slice(0, n)) { g.fillStyle = '#050505'; g.beginPath(); g.arc(x * S / 140, -y * S / 140, 2.4 * S / 140, 0, 7); g.fill(); } const t = new THREE.CanvasTexture(c); t.colorSpace = THREE.SRGBColorSpace; t.anisotropy = 8; return t; };
export async function init() {
  page = await pictures({ a: 'assets/phone/s1_1.png', b: 'assets/phone/s1_2.png' });
  gl = document.createElement('canvas'); gl.width = W; gl.height = HH; r3 = new THREE.WebGLRenderer({ canvas: gl, antialias: true, preserveDrawingBuffer: true, logarithmicDepthBuffer: true }); r3.setSize(W, HH, false); r3.shadowMap.enabled = true; r3.shadowMap.type = THREE.PCFSoftShadowMap; r3.toneMapping = THREE.ACESFilmicToneMapping; r3.toneMappingExposure = 1.02;
  sc = new THREE.Scene(); sc.environment = new THREE.PMREMGenerator(r3).fromScene(new RoomEnvironment(), .04).texture; sc.environmentIntensity = .55; sc.fog = new THREE.Fog(0xcfdbdd, 20000, 520000); sc.add(sky());
  const f = field(); wind = f.userData.wind; sc.add(f); tex = [0, 1, 2].map(cardTexture); setCard(tex[0]); model = build('soft'); sc.add(model.root);
  const sun = new THREE.DirectionalLight(0xfff0d2, 3.1); sun.position.set(-2600, 3000, 2600); sun.castShadow = true; sun.shadow.mapSize.set(4096, 4096); Object.assign(sun.shadow.camera, { left: -2200, right: 2200, top: 2200, bottom: -2200, near: 100, far: 9000 }); sun.shadow.bias = -.0004; sun.shadow.normalBias = 2; sc.add(sun); sc.add(new THREE.HemisphereLight(0xcfe2f2, 0x6d7a45, .8));
  cam = new THREE.PerspectiveCamera(30, W / HH, 60, 500000);
  for (let i = 0; i < 4; i++) { const m = new THREE.Mesh(new THREE.RingGeometry(.97, 1, 160), new THREE.MeshBasicMaterial({ color: 0xff7a33, transparent: true, side: THREE.DoubleSide, depthWrite: false, depthTest: false, fog: false, toneMapped: false })); m.position.set(SHOTS[1].x, CY + SHOTS[1].y, CARD_Z + 40); m.renderOrder = 9; sc.add(m); rings.push(m); }
  mics = [[-1, 1], [1, 1], [1, -1], [-1, -1]].map(([a, b]) => new THREE.Vector3(a * 106, CY + b * 106, TRAP_Z + 13)); esp = new THREE.Vector3(-42, 45, -D / 2 + 14);
}
const KEY = [[-1.9, -.5, 1.47, 4300, 420, 70], [4.4, -.36, 1.45, 2300, 170, 20], [6.9, -.3, 1.45, 2000, 170, 20], [8.3, -1.12, 1.3, 1500, 60, 0], [12, -1.24, 1.27, 1500, 60, 0], [13.2, -1.3, 1.3, 1950, 330, 0], [18, -1.36, 1.32, 2100, 350, 0]];
const kv = (t, i) => { let n = 0; while (n < KEY.length - 2 && t > KEY[n + 1][0]) n++; const a = KEY[n], b = KEY[n + 1]; return lerp(a[i], b[i], smooth((t - a[0]) / (b[0] - a[0]))); };
function project(v) { const p = v.clone().project(cam); return [(p.x + 1) / 2 * W, (1 - p.y) / 2 * HH]; }

export function draw(g, t) {
  const n = SHOTS.filter(s => t >= s.t).length, last = SHOTS[n - 1], since = last ? t - last.t : 99, { parts } = model;
  // Light: white, then green from just after a shot until the paper has moved
  const grn = smooth((since - .12) / .1) * (1 - smooth((since - 1.7) / .35)), w = LIGHT.white, v = LIGHT.green, mix = (a, b) => new THREE.Color(a).lerp(new THREE.Color(b), grn);
  parts.ledMat.color.copy(mix(w[0], v[0])); parts.carrierMat.emissive.copy(mix(w[1], v[1])); parts.cardMat.emissive.copy(mix(w[1], v[1])); parts.cardMat.emissiveIntensity = lerp(.5, .95, grn); parts.cardMat.color.copy(mix(w[3], v[3])); parts.cardMat.map = parts.cardMat.emissiveMap = tex[n];
  const x = smooth((t - 7) / 1.1); parts.shell.forEach(m => { const tr = x > 0; if (m.material.transparent !== tr) m.material.needsUpdate = true; m.material.transparent = tr; m.material.opacity = lerp(1, .22, x); m.material.depthWrite = x < .5; m.castShadow = x < .5; });
  const az = kv(t, 1), pol = kv(t, 2), side = kv(t, 4), tgt = new THREE.Vector3(Math.cos(az) * side, kv(t, 5), -Math.sin(az) * side); cam.position.setFromSphericalCoords(kv(t, 3), pol, az).add(tgt); cam.lookAt(tgt);
  rings.forEach((m, i) => { const u = (t - 5.4 - i * .16) / 1.5, R = 10 + 420 * u; m.visible = u > 0 && u < 1; m.scale.set(R, R, 1); m.material.opacity = .95 * (1 - u) ** 1.5; });
  wind.value = t; cam.updateMatrixWorld(); r3.render(sc, cam); g.drawImage(gl, 0, 0);

  // Words
  const big = (s, at, y) => { const a = win(t, at, 4.35, .3); if (a > 0) { g.save(); g.shadowColor = 'rgba(0,0,0,.45)'; g.shadowBlur = 18; text(g, s, 1160 + 24 * (1 - on(t, at, .35)), y, { size: 88, weight: 600, color: '#fff', alpha: a }); g.restore(); } };
  big('No camera.', .7, 400); big('No laptop.', 1.95, 510); big('No internet.', 3.2, 620);
  phone(g, t);
  const lab = (p, dx, dy, s, sub, a, right) => { if (a <= 0) return; const [px, py] = project(p), ex = px + dx, ey = py + dy; g.save(); g.globalAlpha = a; g.strokeStyle = '#fff'; g.lineWidth = 3; g.beginPath(); g.moveTo(px, py); g.lineTo(ex, ey); g.stroke(); g.strokeStyle = C.wave; g.lineWidth = 6; g.beginPath(); g.arc(px, py, 20, 0, 7); g.stroke(); if (s) { g.font = `600 34px ${SANS}`; const w1 = g.measureText(s).width; g.font = `400 26px ${SANS}`; const ww = Math.max(w1, sub ? g.measureText(sub).width : 0) + 36, x0 = right ? ex - ww : ex; g.fillStyle = 'rgba(20,22,24,.86)'; g.beginPath(); g.roundRect(x0, ey - 32, ww, sub ? 100 : 62, 8); g.fill(); text(g, s, x0 + 18, ey + 12, { size: 34, weight: 600, color: '#fff' }); if (sub) text(g, sub, x0 + 18, ey + 50, { size: 26, color: '#E8C9B4' }); } g.restore(); };
  const am = win(t, 7.7, 12.0, .3), ae = win(t, 10.2, 12.0, .3); mics.forEach((p, i) => i !== 1 && lab(p, 0, 0, '', '', am * on(t, 7.7 + i * .12, .2))); lab(mics[1], 130, -120, '4 microphones', 'KY-037, about $2 each', am); lab(esp, -150, 120, '1 ESP32-S3', '', ae, true);
  // Title
  const a = on(t, 12.2, .5); if (a > 0) { const l = g.createLinearGradient(700, 0, 1920, 0); l.addColorStop(0, 'rgba(16,18,20,0)'); l.addColorStop(.35, `rgba(16,18,20,${.72 * a})`); l.addColorStop(1, `rgba(16,18,20,${.82 * a})`); g.fillStyle = l; g.fillRect(700, 0, 1220, HH);
    text(g, 'Four $2 microphones,', 1130, 330, { size: 68, weight: 600, color: '#fff', alpha: a }); text(g, 'one ESP32', 1130, 410, { size: 68, weight: 600, color: '#fff', alpha: a }); text(g, 'A standalone air rifle target', 1130, 470, { size: 34, color: '#D9D4C8', alpha: a });
    [['How it works', 12.6], ['What went wrong', 13.8], ['What we are building', 14.8]].forEach(([s, at], i) => text(g, s, 1130, 590 + i * 62, { size: 40, weight: 500, color: '#F2A27A', alpha: on(t, at, .3) })); }
 
}
function phone(g, t) {
  const a = on(t, 4.45, .7) * (1 - smooth((t - 6.95) / .45)); if (a <= 0) return;
  device(g, 1330, 70 + (1 - a) * 160, 410, [[page.a, 1], [page.b, on(t, SHOTS[1].t + .35, .15)]], { a: Math.min(1, a * 1.4) });
  const u = (t - SHOTS[1].t - .35) / .7; if (u > 0 && u < 1) { const k = 410 / 390; dot(g, 1330 + (195 - 5.1 * 2.614) * k, 70 + (252 - 4.1 * 2.614) * k, 14 + 50 * u, { stroke: C.hit, lw: 5, a: a * (1 - u) }); }
}
