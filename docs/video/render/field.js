// The meadow around the box. Millimetres; the box stands on a table, its centre at the origin.
import * as THREE from 'three';
import { mergeVertices } from 'three/addons/utils/BufferGeometryUtils.js';
import { std } from './box.js';
export const GROUND = -213 - 750;
const rng = s => () => (s = (s * 16807) % 2147483647) / 2147483647;
export function sky() { const c = document.createElement('canvas'); c.width = 4; c.height = 512; const g = c.getContext('2d'), l = g.createLinearGradient(0, 0, 0, 512);
  l.addColorStop(0, '#3f7fc0'); l.addColorStop(.36, '#5f9bd2'); l.addColorStop(.46, '#9cc4e2'); l.addColorStop(.495, '#e3e8df'); l.addColorStop(.5, '#e6e4d2'); l.addColorStop(1, '#d9d6bf'); g.fillStyle = l; g.fillRect(0, 0, 4, 512); const t = new THREE.CanvasTexture(c); t.colorSpace = THREE.SRGBColorSpace;
  return new THREE.Mesh(new THREE.SphereGeometry(380000, 32, 32), new THREE.MeshBasicMaterial({ map: t, side: THREE.BackSide, fog: false, depthWrite: false })); }
const bump = (x, z) => { const u = x / 2600, v = (z + 3700) / 1000; return 1900 * Math.exp(-(u ** 4) - v * v) ; };   // earth bank behind the target
export function field() {
  const root = new THREE.Group(), r = rng(11), H = (x, z) => GROUND + bump(x, z);
  const geo = new THREE.PlaneGeometry(500000, 500000, 1, 1); geo.rotateX(-Math.PI / 2);
  const c = document.createElement('canvas'); c.width = c.height = 512; const g = c.getContext('2d'); g.fillStyle = '#6d7f48'; g.fillRect(0, 0, 512, 512); for (let i = 0; i < 14000; i++) { g.fillStyle = `hsla(${72 + r() * 28},${20 + r() * 18}%,${27 + r() * 18}%,.5)`; g.fillRect(r() * 512, r() * 512, 2, 2 + r() * 7); }
  const tx = new THREE.CanvasTexture(c); tx.colorSpace = THREE.SRGBColorSpace; tx.wrapS = tx.wrapT = THREE.RepeatWrapping; tx.repeat.set(260, 260); tx.anisotropy = 16;
  const mat = new THREE.MeshLambertMaterial({ map: tx }), ground = new THREE.Mesh(geo, mat); ground.position.y = GROUND; ground.receiveShadow = true; root.add(ground);
  const bg = new THREE.PlaneGeometry(9000, 6000, 90, 60); bg.rotateX(-Math.PI / 2); const p = bg.attributes.position; for (let i = 0; i < p.count; i++) { const x = p.getX(i), z = p.getZ(i) - 3700; p.setXYZ(i, x, H(x, z) - 14 + (r() - .5) * 30, z); } bg.computeVertexNormals(); const t2 = tx.clone(); t2.repeat.set(5, 3.4); const bank = new THREE.Mesh(bg, new THREE.MeshLambertMaterial({ map: t2 })); bank.receiveShadow = true; root.add(bank);
  // Grass blades, bending in the wind
  const N = 150000, b = new THREE.BufferGeometry(); b.setAttribute('position', new THREE.Float32BufferAttribute([-1, 0, 0, 1, 0, 0, -.7, .5, 0, .7, .5, 0, 0, 1, 0], 3)); b.setIndex([0, 1, 2, 2, 1, 3, 2, 3, 4]); b.setAttribute('normal', new THREE.Float32BufferAttribute([0, 1, 0, 0, 1, 0, 0, 1, 0, 0, 1, 0, 0, 1, 0], 3));
  const gm = new THREE.MeshLambertMaterial({ side: THREE.DoubleSide }), u = { t: { value: 0 } };
  gm.onBeforeCompile = s => { s.uniforms.uT = u.t; s.vertexShader = 'uniform float uT;\n' + s.vertexShader.replace('#include <project_vertex>', `vec4 wp = instanceMatrix * vec4(transformed, 1.); float hh = position.y * position.y; wp.x += hh * (26. * sin(uT * 1.7 + wp.x * .0011 + wp.z * .0007) + 9. * sin(uT * 4.3 + wp.x * .01)); wp.z += hh * 12. * cos(uT * 1.3 + wp.x * .001); vec4 mvPosition = modelViewMatrix * wp; gl_Position = projectionMatrix * mvPosition;`); };
  const grass = new THREE.InstancedMesh(b, gm, N), m = new THREE.Matrix4(), q = new THREE.Quaternion(), e = new THREE.Euler(), col = new THREE.Color();
  for (let i = 0; i < N; i++) { const x = (r() - .5) * 11000, z = -4600 + Math.pow(r(), .8) * 11200, tall = 45 + r() * 95; e.set((r() - .5) * .5, r() * 6.3, (r() - .5) * .5); q.setFromEuler(e); m.compose(new THREE.Vector3(x, H(x, z) - 8, z), q, new THREE.Vector3(3 + r() * 3, tall, 1)); grass.setMatrixAt(i, m); grass.setColorAt(i, col.setHSL(.2 + r() * .07, .3 + r() * .18, .16 + r() * .14)); }
  grass.receiveShadow = true; grass.frustumCulled = false; root.add(grass);
  // Tree line
  let tg = new THREE.IcosahedronGeometry(1, 4); tg.deleteAttribute('normal'); tg.deleteAttribute('uv'); tg = mergeVertices(tg, 1e-3); const tp = tg.attributes.position; for (let i = 0; i < tp.count; i++) { const k = .86 + .28 * Math.abs(Math.sin(tp.getX(i) * 7 + tp.getY(i) * 11 + tp.getZ(i) * 5)); tp.setXYZ(i, tp.getX(i) * k, tp.getY(i) * k, tp.getZ(i) * k); } tg.computeVertexNormals();
  const trees = new THREE.InstancedMesh(tg, new THREE.MeshLambertMaterial(), 900);
  for (let i = 0; i < 900; i++) { const a = (r() - .5) * 2.6, d = 120000 + r() * 45000, s = 1500 + r() * 2900; m.compose(new THREE.Vector3(Math.sin(a) * d, GROUND + s * (.6 + r() * .9), -Math.cos(a) * d), q.identity(), new THREE.Vector3(s * 1.1, s, s)); trees.setMatrixAt(i, m); trees.setColorAt(i, col.setHSL(.25 + r() * .05, .34, .07 + r() * .06)); } trees.frustumCulled = false; root.add(trees);
  // Table
  const wood = () => std(0x9c7a4e, .9), box = (w, h, d, x, y, z) => { const o = new THREE.Mesh(new THREE.BoxGeometry(w, h, d), wood()); o.position.set(x, y, z); o.castShadow = o.receiveShadow = true; root.add(o); };
  for (let i = 0; i < 5; i++) box(700, 28, 86, 0, -213 - 14, -180 + i * 90); for (const x of [-290, 290]) for (const z of [-160, 160]) box(55, 730, 55, x, GROUND + 360, z); for (const z of [-160, 160]) box(580, 70, 24, 0, -213 - 70, z); for (const x of [-290, 290]) box(24, 70, 320, x, -213 - 70, 0);
  root.userData.wind = u.t; return root;
}
