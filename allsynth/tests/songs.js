/* Renders every written piece and generative style through the whole instrument, guard included, and reports loudness, peaks, how hard the
 * guard is working, each part's level and the processor time. node tests/songs.js [seconds] [id ...] */
'use strict';
const os = require('os'), { Worker, isMainThread, workerData, parentPort } = require('worker_threads');
['dsp', 'engines', 'effects', 'synth', 'presets', 'levels', 'levels-fn', 'music', 'pieces'].forEach((f) => require(`../src/${f}.js`));
const { loud } = require('./meter.js'), AS = globalThis.AS, sr = 48000;
function run(id, secs) {
  const s = new AS.Synth(sr); s.msg({ t: 'guard', volume: 1 }); const song = AS.makeSong({ style: id, seed: 7, energy: 0.65, mood: 0.5 }); s.startSong(song); s.guard.vol = 1;
  const N = Math.floor(secs * sr / 64), L = new Float32Array(N * 64), R = new Float32Array(N * 64), l = new Float32Array(64), r = new Float32Array(64), lv = song.parts.map(() => [0, 0]); let act = 0, voices = 0, red = 0; const t = process.cpuUsage();
  for (let i = 0; i < N; i++) { s.render(l, r, 64); L.set(l, i * 64); R.set(r, i * 64); voices = Math.max(voices, s.count()); red += s.guard.lv; if (i % 750 === 749) { act = Math.max(act, s.guard.act); s.guard.act = 0; } song.parts.forEach((_, k) => { const P = s.parts[AS.SONG + k]; if (P.active) { let e = 0; for (let j = 0; j < 64; j++) e += P.L[j] ** 2 + P.R[j] ** 2; lv[k][0] += e / 128 * P.g * P.g; lv[k][1]++; } }); }
  const cpu = process.cpuUsage(t); let pk = 0, bad = s.guard.bad; for (let i = 0; i < L.length; i++) { pk = Math.max(pk, Math.abs(L[i]), Math.abs(R[i])); if (!isFinite(L[i])) bad++; }
  return { id, peak: +(20 * Math.log10(pk)).toFixed(1), loud: +loud(L, R).toFixed(1), leveller: +(20 * Math.log10(red / N)).toFixed(1), voices, cpu: +(100 * (cpu.user / 1e6) / secs).toFixed(1), bad, parts: song.parts.map((p, k) => `${p.role} ${lv[k][1] ? (10 * Math.log10(lv[k][0] / N + 1e-9)).toFixed(0) : '-'}`).join(', ') };
}
if (!isMainThread) { parentPort.on('message', (m) => { if (!m) process.exit(0); parentPort.postMessage(run(m, workerData.secs)); }); parentPort.postMessage(null); } else if (require.main === module) {
  const secs = +process.argv[2] || 40, ids = process.argv.slice(3).length ? process.argv.slice(3) : AS.PIECES.map((p) => p.id).concat(AS.STYLES.map((s) => s.id)); let fail = 0;
  for (let w = 0; w < Math.min(4, os.cpus().length); w++) { const k = new Worker(__filename, { workerData: { secs } }); k.on('message', (m) => { if (m) { const ok = m.peak <= -5.9 && !m.bad && m.loud < -13; if (!ok) { fail++; process.exitCode = 1; } console.log(ok ? 'ok  ' : 'FAIL', m.id.padEnd(12), `peak ${m.peak} loudest ${m.loud} leveller ${m.leveller} voices ${m.voices} cpu ${m.cpu}% bad ${m.bad} | ${m.parts}`); } k.postMessage(ids.shift() || null); }); }
}
module.exports = { run };
