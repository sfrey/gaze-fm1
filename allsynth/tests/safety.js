/* Tries to hurt your ears and speakers, and checks that it cannot: thousands of random and extreme sounds, runaway input, sudden starts,
 * piercing treble, rumble. node tests/safety.js */
'use strict';
const os = require('os'), { Worker, isMainThread, workerData, parentPort } = require('worker_threads');
['dsp', 'engines', 'effects', 'synth', 'presets', 'levels', 'levels-fn', 'music', 'pieces'].forEach((f) => require(`../src/${f}.js`));
const AS = globalThis.AS, sr = 48000, dB = (x) => +(20 * Math.log10(x + 1e-12)).toFixed(1);
const guard = (fn, secs, o = {}) => { const g = new AS.Guard(sr); g.set(Object.assign({ volume: 1 }, o)); g.vol = 1; const N = Math.floor(secs * sr / 64) * 64, L = new Float32Array(N), R = new Float32Array(N), l = new Float32Array(64), r = new Float32Array(64); for (let i = 0; i < N; i += 64) { for (let j = 0; j < 64; j++) { const v = fn(i + j); l[j] = v; r[j] = v; } g.run(l, r, 64); L.set(l, i); R.set(r, i); } let pk = 0, bad = 0; for (const x of L) { if (!isFinite(x)) bad++; pk = Math.max(pk, Math.abs(x)); } const rms = (a, b) => { let s = 0; for (let i = Math.floor(a * sr); i < b * sr; i++) s += L[i] * L[i]; return dB(Math.sqrt(s / ((b - a) * sr))); }; return { L, R, pk: dB(pk), bad, rms }; };
const sine = (f, a) => (i) => a * Math.sin(2 * Math.PI * f * i / sr);
const T = [];
const test = (name, fn) => T.push([name, fn]);
test('a wave 40 times too loud never passes -6 dB', () => { const g = guard(sine(200, 40), 2); return [g.pk <= -5.99 && !g.bad, g.pk]; });
test('random clicks and infinities are thrown away', () => { const r = new AS.Rand(3), g = guard((i) => (r.chance(0.001) ? [NaN, Infinity, -Infinity, 1e30, 60][r.int(5)] : sine(300, 0.2)(i)), 3); return [g.pk <= -5.99 && !g.bad, g.pk]; });
test('gentle mode never passes -14 dB', () => { const g = guard(sine(200, 10), 2, { mode: 'gentle' }); return [g.pk <= -13.9, g.pk]; });
test('a full-scale 4 kHz whistle is turned well down', () => { const g = guard(sine(4000, 1), 2), x = g.rms(1, 2); return [x < -21, x]; });
test('a loud steady tone settles by itself', () => { const g = guard(sine(400, 0.9), 3), x = g.rms(2, 3); return [x < -16, x]; });
test('8 Hz rumble is removed (a speaker cannot play it, only be hurt by it)', () => { const g = guard(sine(8, 0.5), 3), x = g.rms(1, 3); return [x < -45, x]; });
test('a constant offset (DC) is removed', () => { const g = guard(() => 0.8, 3), x = g.rms(1, 3); return [x < -60, x]; });
test('small-speaker mode holds back 45 Hz, keeps 440 Hz', () => { const a = guard(sine(45, 0.1), 2, { small: true }).rms(1, 2), b = guard(sine(440, 0.1), 2, { small: true }).rms(1, 2); return [a < b - 24, `${a} against ${b}`]; });
test('sound after silence eases in', () => { const f = (i) => (i < 5 * sr ? 0 : sine(300, 0.1)(i)), g = guard(f, 8), a = g.rms(5.01, 5.05), b = g.rms(6.5, 7); return [a < b - 4, `${a} then ${b}`]; });
test('quiet music is left alone', () => { const g = guard(sine(300, 0.08), 3), x = g.rms(1, 3); return [Math.abs(x - dB(0.08 / Math.SQRT2)) < 0.5, x]; });
test('no volume setting can go past the ceiling', () => { const g = new AS.Guard(sr); g.set({ volume: 99 }); return [g.volTo === 1, g.volTo]; });
for (let part = 0; part < 4; part++) test(`random sounds, set ${part + 1}`, () => {
  const rr = new AS.Rand(100 + part), l = new Float32Array(64), r = new Float32Array(64), s = new AS.Synth(sr); s.msg({ t: 'guard', volume: 1 }); let pk = 0, bad = 0, L = [], n = 0, worst = -99, who = '';
  for (let i = 0; i < 900; i++) { const e = rr.pick(AS.ENGINES), wild = () => (rr.chance(0.3) ? rr.int(2) : rr.next()), p = { e: e.id, k: rr.int(e.kinds.length), fx: rr.pick(AS.FX).id, sp: rr.pick(AS.SPACES).id, mv: rr.pick(AS.MOVES).id, filter: rr.pick(['low', 'low', 'band', 'high']), octave: rr.int(5) - 2 }; for (const k of ['shape', 'tone', 'move', 'length', 'amount', 'space', 'rate', 'attack', 'release', 'bite', 'edge', 'thick', 'glide']) p[k] = wild(); s.msg({ t: 'patch', p }); if (i % 11 === 0) s.msg({ t: 'arp', mode: rr.pick(['off', 'up', 'random', 'chord']) }); if (i % 50 === 0) s.msg({ t: 'song', s: { style: rr.pick(AS.STYLES).id, seed: i, energy: 1 } });
    for (let c = 0; c < 6; c++) s.msg({ t: 'on', n: 12 + rr.int(108), v: 1, tag: rr.int(12) }); if (i % 5 === 0) s.msg({ t: 'let' }); L = new Float32Array(64 * 75); for (let k = 0; k < 75; k++) { s.render(l, r, 64); L.set(l, k * 64); for (let j = 0; j < 64; j++) { if (!isFinite(l[j]) || !isFinite(r[j])) bad++; pk = Math.max(pk, Math.abs(l[j]), Math.abs(r[j])); } n++; } let q = 0; for (const x of L) q += x * x; q = dB(Math.sqrt(q / L.length)); if (q > worst) { worst = q; who = `${p.e}.${p.k} ${p.fx}`; } }
  return [!bad && pk <= AS.db(-5.99) && worst < -10, `peak ${dB(pk)}, loudest tenth of a second ${worst} (${who}), dropped samples ${s.guard.bad}, ${(n * 64 / sr).toFixed(0)} s`];
});
if (!isMainThread) { const out = []; for (let i = workerData.w; i < T.length; i += workerData.W) out.push([T[i][0], ...T[i][1]()]); parentPort.postMessage(out); } else { const W = Math.min(4, os.cpus().length); for (let w = 0; w < W; w++) new Worker(__filename, { workerData: { w, W } }).on('message', (m) => { for (const [n, ok, x] of m) { if (!ok) process.exitCode = 1; console.log(ok ? 'ok  ' : 'FAIL', n, `(${x})`); } }); }
