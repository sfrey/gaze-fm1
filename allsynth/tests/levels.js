/* Measures how loud every engine and preset is and writes src/levels.js, so that changing sounds never jumps in loudness.
 * Run it after changing an engine or a preset: node tests/levels.js */
'use strict';
const fs = require('fs'), path = require('path'), os = require('os'), { Worker, isMainThread, workerData, parentPort } = require('worker_threads');
const load = (f) => require(path.join('..', 'src', f));
['dsp.js', 'engines.js', 'effects.js', 'synth.js', 'presets.js'].forEach(load);
const AS = globalThis.AS, sr = 48000, TARGET = -23;
AS.trim = null; AS.LEVELS = null;
const { loud } = require('./meter.js');
function render(p, notes, secs, vel = 0.8, hold = 0.7, fx = true) {   // one part, before the guard
  const s = new AS.Synth(sr); s.guard.run = () => {}; const q = Object.assign({}, p); if (!fx) { q.fx = 'none'; q.space = 0; } s.msg({ t: 'patch', p: q }); s.parts[0].m.shape = q.shape; s.parts[0].m.tone = q.tone; s.parts[0].m.move = q.move; if (fx) s.live.k = s.live.nk; s.parts[0].ins.type = s.parts[0].ins.next;
  const N = Math.floor(secs * sr / 64) * 64, L = new Float32Array(N), R = new Float32Array(N), l = new Float32Array(64), r = new Float32Array(64); let i = 0; for (const n of notes) s.noteOn(n, vel);
  for (; i < N; i += 64) { if (i >= N * hold) s.letGo(); s.render(l, r, 64); L.set(l, i); R.set(r, i); } return [L, R];
}
const drumLoud = (p, fx) => Math.max(...[36, 38, 42].map((n) => loud(...render(p, [n], 1, 0.8, 0.7, fx)))) + 5;   // short sounds may peak a little higher
const one = (p, fx, secs = 1.6) => (p.e === 'drums' ? drumLoud(p, fx) : Math.max(loud(...render(p, [60], secs, 0.8, 0.7, fx)), loud(...render(p, [72], secs, 0.8, 0.7, fx)) - 1));
module.exports = { loud, render, one };
const SH = [0, 0.25, 0.5, 0.75, 1], TO = [0.25, 0.6, 0.95], round = (x, m) => +Math.max(-m, Math.min(m === 24 ? 34 : m, x)).toFixed(1);
const kinds = AS.ENGINES.flatMap((e) => e.kinds.map((_, k) => [e, k]));
const tableOf = ([e, k]) => TO.map((tone) => SH.map((shape) => round(TARGET - one({ e: e.id, k, shape, tone, move: 0, length: e.nat ? 0.6 : 0.5, space: 0, bite: 0.1 }, false, e.id === 'noise' ? 6 : 1.6), 24)));
const levelOf = (p) => round(TARGET - one(p, true, p.e === 'noise' ? 8 : p.length > 0.7 ? 4 : 1.8), 14);
function share(job, n, extra) {                  // spread n jobs over the processor's cores
  const W = Math.min(4, os.cpus().length), out = []; let left = W;
  return new Promise((ok, no) => { for (let w = 0; w < W; w++) new Worker(__filename, { workerData: { job, n, w, W, extra } }).on('message', (m) => { for (const [i, v] of m) out[i] = v; if (!--left) ok(out); }).on('error', no); });
}
if (!isMainThread && workerData && workerData.job) {
  const { job, n, w, W, extra } = workerData, out = []; if (extra) { AS.TRIM = extra; load('levels-fn.js'); }
  for (let i = w; i < n; i += W) out.push([i, job === 'table' ? tableOf(kinds[i]) : levelOf(AS.PRESETS[i])]); parentPort.postMessage(out);
} else if (require.main === module) (async () => {
  const t = await share('table', kinds.length), T = {}, LV = {}; kinds.forEach(([e, k], i) => { T[`${e.id}.${k}`] = t[i]; });
  T['noise.4'] = TO.map(() => SH.map(() => Math.min(...T['noise.4'].flat())));   // (birds: the silence between calls is not quietness)
  (await share('level', AS.PRESETS.length, T)).forEach((x, i) => { LV[AS.PRESETS[i].id] = x; });
  fs.writeFileSync(path.join(__dirname, '../src/levels.js'), `/* Written by tests/levels.js: how many dB to add so that every sound is equally loud. Do not edit by hand. */\nglobalThis.AS.TRIM = ${JSON.stringify(T).replace(/"([^"]+)":/g, "\n'$1': ")}\n;\nglobalThis.AS.LEVELS = ${JSON.stringify(LV).replace(/"([^"]+)":/g, "\n'$1': ")}\n;\n`);
  console.log(Object.entries(LV).map(([k, v]) => `${k} ${v}`).join(' · '));
})();
