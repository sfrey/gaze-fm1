/* All Synth: small signal-processing helpers shared by every engine and effect.
 * Every src/ file up to core.js is a plain script that hangs its parts on globalThis.AS, so the same source runs in the
 * AudioWorklet, on the page (as a fallback and for names and lists) and in Node (for the tests). */
(() => {
  'use strict';
  const AS = globalThis.AS = globalThis.AS || {};
  const BLOCK = 64;                              // everything is rendered in blocks of up to 64 samples
  const TAU = Math.PI * 2;

  // one cycle of a sine; sin1(phase) takes its phase in turns (0..1), any size, any sign
  const SN = 4096, SINE = new Float32Array(SN + 1);
  for (let i = 0; i <= SN; i++) SINE[i] = Math.sin(TAU * i / SN);
  function sin1(p) {
    p = (p - Math.floor(p)) * SN;
    const i = p | 0;
    return SINE[i] + (SINE[i + 1] - SINE[i]) * (p - i);
  }

  const clamp = (x, a, b) => (x < a ? a : x > b ? b : x);
  const lerp = (a, b, t) => a + (b - a) * t;
  const xlerp = (a, b, t) => a * Math.pow(b / a, t);   // even steps to the ear
  const mtof = (m) => 440 * Math.pow(2, (m - 69) / 12);
  const db = (d) => Math.pow(10, d / 20);
  // a smooth, bounded saturator (exact at 0, reaches 1 at |x| = 3)
  const soft = (x) => (x > 3 ? 1 : x < -3 ? -1 : x * (27 + x * x) / (27 + 9 * x * x));
  // read a table of numbers at a fractional index 0..1
  const tab = (a, t) => { const x = clamp(t, 0, 1) * (a.length - 1), i = Math.min(a.length - 2, x | 0); return a[i] + (a[i + 1] - a[i]) * (x - i); };

  // the anti-aliasing correction for a unit step (p: phase, d: phase step)
  function blep(p, d) {
    if (p < d) { p /= d; return p + p - p * p - 1; }
    if (p > 1 - d) { p = (p - 1) / d; return p * p + p + p + 1; }
    return 0;
  }

  // a small seeded random generator (mulberry32): the same seed always gives the same tune
  class Rand {
    constructor(seed) { this.s = seed >>> 0; }
    next() {
      this.s = (this.s + 0x6D2B79F5) >>> 0;
      let t = this.s;
      t = Math.imul(t ^ (t >>> 15), t | 1);
      t ^= t + Math.imul(t ^ (t >>> 7), t | 61);
      return ((t ^ (t >>> 14)) >>> 0) / 4294967296;
    }
    bi() { return this.next() * 2 - 1; }
    int(n) { return Math.floor(this.next() * n); }
    range(a, b) { return a + (b - a) * this.next(); }
    pick(a) { return a[this.int(a.length)]; }
    chance(p) { return this.next() < p; }
  }
  // fast white noise for the audio loops
  let ns = 22222;
  const noise = () => { ns = (Math.imul(ns, 1664525) + 1013904223) | 0; return ns / 2147483648; };

  // a state-variable filter (trapezoidal, stable at every setting while its cutoff moves)
  class SVF {
    constructor() { this.a = 0; this.b = 0; this.g = 0.1; this.k = 1; this.c = 1; }
    set(f, q, sr) {
      this.g = Math.tan(Math.PI * clamp(f, 10, sr * 0.45) / sr); this.k = 1 / q;
      this.c = 1 / (1 + this.g * (this.g + this.k));
    }
    lp(x) { const h = (x - (this.g + this.k) * this.a - this.b) * this.c, bd = this.g * h + this.a, l = this.g * bd + this.b; this.a = this.g * h + bd; this.b = this.g * bd + l; return l; }
    bp(x) { const h = (x - (this.g + this.k) * this.a - this.b) * this.c, bd = this.g * h + this.a, l = this.g * bd + this.b; this.a = this.g * h + bd; this.b = this.g * bd + l; return bd * this.k; }
    hp(x) { const h = (x - (this.g + this.k) * this.a - this.b) * this.c, bd = this.g * h + this.a, l = this.g * bd + this.b; this.a = this.g * h + bd; this.b = this.g * bd + l; return h; }
    clear() { this.a = this.b = 0; }
  }

  // ---- wavetables: a list of harmonic amplitudes becomes one cycle for each octave, with no harmonic above the limit
  const WN = 1024, WM = 9;
  function makeWave(amps) {                      // -> Float32Array of WM cycles of WN + 1 samples
    const out = new Float32Array(WM * (WN + 1));
    let peak = 0;
    for (let m = WM - 1; m >= 0; m--) {          // table m holds harmonics 1..(512 >> m)
      const o = m * (WN + 1), hi = Math.min(amps.length, 512 >> m), lo = m === WM - 1 ? 0 : Math.min(amps.length, 512 >> (m + 1));
      if (m < WM - 1) out.set(out.subarray(o + WN + 1, o + 2 * (WN + 1)), o);
      for (let h = lo; h < hi; h++) {
        const a = amps[h]; if (Math.abs(a) < 1e-5) continue;
        const st = (h + 1) * (SN / WN);
        for (let i = 0; i <= WN; i++) out[o + i] += a * SINE[(i * st) % SN];
      }
    }
    let sum = 0;
    for (let i = 0; i < WN; i++) { sum += out[i] * out[i]; peak = Math.max(peak, Math.abs(out[i])); }
    const g = Math.min(0.5 / Math.sqrt(sum / WN || 1), 1.6 / (peak || 1));    // equal power, bounded peak
    for (let i = 0; i < out.length; i++) out[i] *= g;
    return out;
  }
  const waveMip = (step) => { let m = 0, h = 0.5 / step; while (m < WM - 1 && (512 >> m) > h) m++; return m * (WN + 1); };
  function waveAt(t, o, p) { const x = p * WN, i = x | 0; return t[o + i] + (t[o + i + 1] - t[o + i]) * (x - i); }

  Object.assign(AS, { BLOCK, TAU, sin1, clamp, lerp, xlerp, mtof, db, soft, tab, blep, Rand, noise, SVF, makeWave, waveMip, waveAt, WN });
})();
