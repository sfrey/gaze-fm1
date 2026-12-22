/* Measures how far the blown pipe model strays from pitch and writes the correction table back into src/engines.js.
 * Run it again only if the pipe model changes: node tests/tune.js */
'use strict';
const fs = require('fs'), path = require('path');
require('../src/dsp.js'); require('../src/engines.js');
const AS = globalThis.AS, sr = 48000, e = AS.engineBy('blown');
AS.prepare(sr);
function render(f, sh, k) {
  const s = new AS.State(); s.clear(); const q = { sh, co: 0.5, len: 0.6, mv: 0, k, sr, vel: 0.8, note: 60 };
  e.start(s, f, q); const out = new Float32Array(40000), l = new Float32Array(64), r = new Float32Array(64);
  for (let i = 0; i + 64 <= out.length; i += 64) { l.fill(0); e.render(s, f, 64, q, l, r); out.set(l, i); }
  return out.subarray(12000);
}
function period(x, f) {
  const c = (l) => { let s = 0, a = 0, b = 0; for (let i = 0; i < 12000; i++) { s += x[i] * x[i + l]; a += x[i] * x[i]; b += x[i + l] * x[i + l]; } return s / Math.sqrt(a * b + 1e-9); };
  let best = -1, bl = 0; const v = {}; for (let l = Math.floor(sr / f * 0.75); l < sr / f * 1.35; l++) { v[l] = c(l); if (v[l] > best) { best = v[l]; bl = l; } }
  const a = v[bl - 1] || 0, b = v[bl], d = v[bl + 1] || 0; return [bl + (a - d) / (2 * (a - 2 * b + d) || 1), best];
}
if (require.main === module) {
  let worst = 0;
  for (let j = 0; j < 3; j++) for (let n = 0; n < 10; n++) {
    const f = AS.mtof(36 + n * 7); let err = 0, q = 0;
    for (let it = 0; it < 14; it++) { const [p, c] = period(render(f, j / 2, 0), f); err = 1200 * Math.log2(sr / p / f); q = c; AS.PIPE[j][n] = Math.min(1.25, Math.max(0.8, AS.PIPE[j][n] * Math.pow(2, 0.8 * err / 1200))); }
    worst = Math.max(worst, Math.abs(err)); console.log(j, 36 + n * 7, AS.PIPE[j][n].toFixed(4), err.toFixed(1), q.toFixed(2));
  }
  const p = path.join(__dirname, '../src/engines.js'), t = fs.readFileSync(p, 'utf8');
  fs.writeFileSync(p, t.replace(/\/\*PIPE\*\/.*?\/\*END\*\//, `/*PIPE*/${JSON.stringify(AS.PIPE.map((r) => r.map((x) => +x.toFixed(4)))).replace(/,/g, ', ')}/*END*/`));
  console.log('worst', worst.toFixed(1), 'cents');
}
module.exports = { period };
