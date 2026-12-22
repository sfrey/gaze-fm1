/* A loudness meter much like the ear: less below 60 Hz, more above 2 kHz. Returns the loudest 400 ms, in dB. */
'use strict';
require('../src/dsp.js');
const AS = globalThis.AS, sr = 48000;
exports.loud = (L, R) => {
  const w = 19200, h = 4800, hp = [new AS.SVF(), new AS.SVF()], lo = [0, 0], sq = new Float64Array(L.length); hp.forEach((f) => f.set(60, 0.6, sr));
  for (let i = 0; i < L.length; i++) for (let c = 0; c < 2; c++) { let x = hp[c].hp(c ? R[i] : L[i]); lo[c] += (x - lo[c]) * 0.18; x += (x - lo[c]) * 0.6; sq[i] += x * x; }
  let best = 0; for (let a = 0; a + w <= L.length; a += h) { let s = 0; for (let i = 0; i < w; i++) s += sq[a + i]; best = Math.max(best, s / w / 2); } return 10 * Math.log10(best + 1e-12);
};
