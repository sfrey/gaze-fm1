/* All Synth: the kinds of synthesis. Each engine makes the raw sound of one note from a few plain inputs:
 *   q.sh  Shape 0..1 (what it changes is different for every engine and is named in `shape`)
 *   q.co  Tone 0..1 (dark to bright)      q.len  Length 0..1 (short to long)
 *   q.mv  Movement 0..1                   q.k    which variation of the engine (an index into `kinds`)
 *   q.sr  sample rate                     q.vel  how hard the note was played 0..1
 * start(s, f, q) prepares a note; render(s, f, n, q, L, R) writes n samples (and returns true if it wrote stereo).
 * `nat` engines die away by themselves, as a struck or plucked thing does. `dup` engines can be doubled for thickness. */
(() => {
  'use strict';
  const AS = globalThis.AS;
  const { TAU, sin1, clamp, lerp, xlerp, soft, tab, blep, Rand, noise, SVF, makeWave, waveMip, waveAt, db } = AS;
  const DN = 8192, DM = DN - 1;

  // the memory of one sounding note: plain numbers and arrays, reused from note to note so that playing makes no garbage
  let seed = 1;
  class State {
    constructor() {
      this.ph = new Float64Array(24); this.z = new Float64Array(96);
      this.d1 = null; this.d2 = null; this.f1 = new SVF(); this.f2 = new SVF(); this.f3 = new SVF(); this.f4 = new SVF();
      this.i = 0; this.j = 0; this.t = 0; this.a = 0; this.b = 0; this.c = 0; this.e = 0; this.g = 0; this.r = new Rand(seed++);
    }
    clear() {
      this.ph.fill(0); this.z.fill(0); this.i = this.j = 0; this.t = this.a = this.b = this.c = this.e = this.g = 0;
      this.f1.clear(); this.f2.clear(); this.f3.clear(); this.f4.clear();
    }
    line1() { if (!this.d1) this.d1 = new Float32Array(DN); else this.d1.fill(0); return this.d1; }
    line2() { if (!this.d2) this.d2 = new Float32Array(DN); else this.d2.fill(0); return this.d2; }
  }
  const rd = (d, i, len) => { const p = i - len + DN * 2, a = Math.floor(p), fr = p - a; return d[a & DM] + (d[(a + 1) & DM] - d[a & DM]) * fr; };

  // ---- tables, made once
  const T = {};
  const harm = (n, fn) => { const a = new Float32Array(n); for (let h = 1; h <= n; h++) a[h - 1] = fn(h); return a; };
  const FORM = {                                  // [frequency, level dB, bandwidth] of four formants, for A E I O U
    high: [[[800, 0, 80], [1150, -6, 90], [2900, -28, 120], [3900, -20, 130]], [[350, 0, 60], [2000, -18, 100], [2800, -15, 120], [3600, -36, 150]],
      [[270, 0, 60], [2140, -12, 90], [2950, -26, 100], [3900, -26, 120]], [[450, 0, 70], [800, -11, 80], [2830, -22, 100], [3800, -22, 130]],
      [[325, 0, 50], [700, -16, 60], [2700, -35, 170], [3800, -40, 180]]],
    low: [[[600, 0, 60], [1040, -7, 70], [2250, -9, 110], [2450, -9, 120]], [[400, 0, 40], [1620, -12, 80], [2400, -9, 100], [2800, -12, 120]],
      [[250, 0, 60], [1750, -24, 90], [2600, -16, 100], [3050, -22, 120]], [[400, 0, 40], [750, -11, 80], [2400, -21, 100], [2600, -20, 120]],
      [[350, 0, 40], [600, -20, 80], [2400, -32, 100], [2675, -28, 120]]],
  };
  function tables() {
    if (T.banks) return;
    const saw = (h) => 1 / h, bump = (h, c, w) => Math.exp(-(((h - c) / w) ** 2));
    const bank = (n, fn) => Array.from({ length: n }, (_, i) => makeWave(harm(256, (h) => fn(h, i / (n - 1)))));
    T.banks = [
      bank(7, (h, t) => saw(h) * lerp(h === 1 ? 1 : 0.02, 1, t ** 0.7) * (h > 2 + t * 254 ? 0 : 1)),                // Swell: harmonics arrive one by one
      bank(9, (h, t) => bump(h, 1 + t * 15, 1.2 + t * 1.5) + (h === 1 ? 0.5 : 0)),                                  // Glass: one bright band climbs
      bank(9, (h, t) => { const v = t * 4, a = Math.min(3, v | 0), g = (F) => F.reduce((s, x) => s + db(x[1]) * bump(h * 130, x[0], x[2] * 1.6), 0); return (g(FORM.low[a]) * (1 - v + a) + g(FORM.low[a + 1]) * (v - a) + 0.03) * h ** -0.4; }),   // Speech
      bank(9, (h, t) => Math.sin(Math.PI * h * (0.5 - 0.46 * t)) / h * (h % 5 === 0 ? 1 - t : 1)),                  // Reeds: pulse widths
      bank(9, (h, t) => (((h * 7919 + Math.round(t * 8) * 104729) % 97) / 97) ** 3 / h ** 0.7),                     // Digital: seeded odd spectra
    ];
    T.sine = makeWave([1]); T.saw = makeWave(harm(400, saw)); T.organ = makeWave(harm(16, (h) => ({ 1: 1, 2: 0.8, 3: 0.6, 4: 0.5, 6: 0.3, 8: 0.35 }[h] || 0)));
    T.voice = makeWave(harm(64, (h) => FORM.low[0].reduce((s, x) => s + db(x[1]) * bump(h * 130, x[0], x[2] * 1.6), 0) + 0.02));
    T.square = makeWave(harm(400, (h) => (h & 1 ? 1 / h : 0)));
  }

  // two seconds or so of raw material for the grain cloud, made by drawing with sines (pitch: middle C)
  AS.SRC = 65536; AS.src = null; AS.user = null; AS.userRoot = 261.63;
  function sources(sr) {
    if (AS.src) return;
    tables();
    const N = AS.SRC, r = new Rand(77), C = 261.63;
    const make = (fn) => { const b = new Float32Array(N); fn(b); let p = 0; for (const x of b) p = Math.max(p, Math.abs(x)); for (let i = 0; i < N; i++) b[i] *= 0.7 / p; return b; };
    const voices = (b, wave, list, vib) => { for (const [ratio, g] of list) { let p = r.next(); const vr = 4 + r.next() * 2, st0 = C * ratio / sr, m = waveMip(st0); for (let i = 0; i < N; i++) { p += st0 * (1 + vib * sin1(i * vr / sr + g)); p -= p | 0; b[i] += g * waveAt(wave, m, p); } } };
    AS.src = [
      make((b) => { voices(b, T.banks[2][0], [[1, 1], [1.004, 0.8], [0.997, 0.8], [2.003, 0.3]], 0.006); }),
      make((b) => { voices(b, T.saw, [[1, 1], [1.005, 0.9], [0.995, 0.9], [2.004, 0.4], [0.501, 0.5]], 0.003); }),
      make((b) => { for (let g = 0; g < 26; g++) { const at = r.int(N - 9000), f = C * r.pick([1, 2, 3, 4, 5, 6]) * (1 + r.bi() * 0.003), a = r.range(0.3, 1); for (let i = 0; i < 9000; i++) b[at + i] += a * sin1(f * i / sr) * Math.exp(-i / 2600) * Math.min(1, i / 40); } }),
      make((b) => { const F = [new SVF(), new SVF()]; let p = 0, V = FORM.low[0], w = 0; for (let i = 0; i < N; i++) { if (i % 5200 === 0) { V = FORM.low[r.int(5)]; w = r.chance(0.25) ? 0 : 1; F[0].set(V[0][0], 7, sr); F[1].set(V[1][0], 9, sr); } p += C / 2 / sr; p -= p | 0; const e = w * Math.sin(Math.PI * (i % 5200) / 5200), x = (waveAt(T.saw, waveMip(C / 2 / sr), p) + noise() * 0.12) * e; b[i] = F[0].bp(x) + F[1].bp(x) * 0.6; } }),
    ];
  }
  AS.prepare = (sr) => { tables(); sources(sr); };

  const E = [];
  const add = (e) => { e.i = E.length; E.push(e); };

  /* ================================================================ electronic: from a bright wave, take away */
  add({
    id: 'analog', name: 'Analog', family: 'Electronic', dup: true,
    what: 'Subtractive synthesis: a bright wave with a filter that takes sound away, as in the classic 1970s synths.',
    shape: ['smooth', 'buzzy'], kinds: ['Plain', 'With a low octave'],
    start(s) { s.ph[0] = s.r.next(); s.ph[1] = 0; },
    render(s, f, n, q, L) {
      const d = f / q.sr, x = q.sh * 4, seg = Math.min(3, x | 0), t = x - seg; let p = s.ph[0], sp = s.ph[1];
      const pw = seg === 3 ? 0.5 - t * 0.4 : 0.5, sub = q.k === 1 ? 0.6 : 0;
      for (let i = 0; i < n; i++) {
        p += d; if (p >= 1) p--;
        const sn = seg === 0 ? sin1(p) : 0; let o;
        if (seg <= 1) { const tr = 1 - 4 * Math.abs(p - 0.5); if (seg === 0) o = sn + (tr - sn) * t; else o = tr + ((2 * p - 1 - blep(p, d)) * 0.8 - tr) * t; } else {
          const saw = 2 * p - 1 - blep(p, d); let p2 = p + pw; if (p2 >= 1) p2--;
          const sq = saw - (2 * p2 - 1 - blep(p2, d)); o = seg === 2 ? saw * 0.8 * (1 - t) + sq * 0.7 * t : sq * 0.7;
        }
        if (sub) { sp += d * 0.5; if (sp >= 1) sp--; o = o * 0.75 + sub * sin1(sp); }
        L[i] = o;
      }
      s.ph[0] = p; s.ph[1] = sp;
    },
  });
  const SPREAD = [0, -1, 1, -0.62, 0.62, -0.27, 0.27];
  add({
    id: 'super', name: 'Super stack', family: 'Electronic',
    what: 'Seven slightly different copies of one wave at once, for huge trance and film chords.',
    shape: ['tight', 'wide'], kinds: ['Saws', 'Squares'],
    start(s) { for (let i = 0; i < 7; i++) s.ph[i] = s.r.next(); },
    render(s, f, n, q, L, R) {
      const det = 0.0008 + q.sh * q.sh * 0.022;
      for (let v = 0; v < 7; v++) {
        const d = f * (1 + det * SPREAD[v]) / q.sr, pan = SPREAD[v] * (0.35 + 0.6 * q.sh), gl = 0.42 * Math.sqrt((1 - pan) / 2) * (v ? 0.8 : 1), gr = 0.42 * Math.sqrt((1 + pan) / 2) * (v ? 0.8 : 1);
        let p = s.ph[v];
        if (q.k === 0) for (let i = 0; i < n; i++) { p += d; if (p >= 1) p--; const o = 2 * p - 1 - blep(p, d); L[i] += o * gl; R[i] += o * gr; }
        else for (let i = 0; i < n; i++) { p += d; if (p >= 1) p--; let p2 = p + 0.5; if (p2 >= 1) p2--; const o = 2 * (p - p2) - blep(p, d) + blep(p2, d); L[i] += o * gl; R[i] += o * gr; }
        s.ph[v] = p;
      }
      return true;
    },
  });
  add({
    id: 'sync', name: 'Hard sync', family: 'Electronic', dup: true,
    what: 'One wave keeps restarting another, for a tearing, vocal lead sound.',
    shape: ['mellow', 'tearing'], kinds: ['Saw', 'Sine'],
    start(s) { s.ph[0] = s.r.next(); s.ph[1] = 0; },
    render(s, f, n, q, L) {
      const d = f / q.sr, ratio = 1 + q.sh * 5.5, ds = d * ratio; let p = s.ph[0], w = s.ph[1], hold = s.a;
      if (q.k === 1) {                            // a windowed sine: sync without the hard edge
        for (let i = 0; i < n; i++) { p += d; if (p >= 1) p--; L[i] = sin1(p * ratio) * (1 - p) * 1.5 + sin1(p) * 0.3; }
        s.ph[0] = p; return;
      }
      for (let i = 0; i < n; i++) {               // every step is smoothed over the two samples around it (so: one late)
        let cur = 0, prev = 0; p += d; w += ds;
        const step = (h, fr) => { prev += h * fr * fr * 0.5; cur -= h * (1 - fr) * (1 - fr) * 0.5; };
        if (w >= 1) { w--; step(-2, w / ds); }
        if (p >= 1) { p--; const fr = p / d; let at = w - fr * ds; if (at < 0) at++; step(-2 * at, fr); w = fr * ds; }
        L[i] = (hold + prev) * 0.8; hold = 2 * w - 1 + cur;
      }
      s.ph[0] = p; s.ph[1] = w; s.a = hold;
    },
  });
  add({
    id: 'pd', name: 'Phase bend', family: 'Electronic', dup: true,
    what: 'Phase distortion: a sine read unevenly, so it sharpens without a filter, as in 1980s digital synths.',
    shape: ['round', 'sharp'], kinds: ['Saw', 'Square', 'Ringing'],
    start(s) { s.ph[0] = 0; },
    render(s, f, n, q, L) {
      const d = f / q.sr, lim = clamp(1.25 - d * 14, 0, 1), sh = q.sh * lim; let p = s.ph[0];
      const k = 0.5 - sh * 0.47, r = 1 + sh * 11;
      for (let i = 0; i < n; i++) {
        p += d; if (p >= 1) p--;
        if (q.k === 0) L[i] = -sin1((p < k ? p * 0.5 / k : 0.5 + (p - k) * 0.5 / (1 - k)) + 0.25);
        else if (q.k === 1) { const h = p < 0.5 ? p * 2 : p * 2 - 1, kk = 1 - sh * 0.9, w = h < kk ? h / kk : 1; L[i] = -sin1((p < 0.5 ? w * 0.5 : 0.5 + w * 0.5) + 0.25); } else { const w = 1 - p; L[i] = (1 - sin1(p * r + 0.25)) * w * 0.9 - 0.45; }
      }
      s.ph[0] = p;
    },
  });
  add({
    id: 'fold', name: 'Wave folder', family: 'Electronic', dup: true,
    what: 'West Coast synthesis: a plain wave folded back on itself, adding harmonics as it gets busier.',
    shape: ['plain', 'folded'], kinds: ['Even', 'Lopsided'],
    start(s) { s.ph[0] = s.r.next(); },
    render(s, f, n, q, L) {
      const d = f / q.sr, g = (0.22 + q.sh * 1.5 * clamp(1.2 - d * 12, 0.1, 1)) * (0.6 + 0.4 * q.vel), bias = q.k ? 0.14 + 0.1 * q.sh : 0; let p = s.ph[0];
      for (let i = 0; i < n; i++) { p += d; if (p >= 1) p--; L[i] = sin1(sin1(p) * g + bias); }
      s.ph[0] = p;
    },
  });
  add({
    id: 'chip', name: 'Game chip', family: 'Electronic',
    what: 'The square, stepped waves of 1980s game consoles and home computers.',
    shape: ['full', 'thin'], kinds: ['Pulse', 'Triangle', 'Fast arpeggio', 'Noise'],
    start(s) { s.ph[0] = 0; s.t = 0; s.b = 1; },
    render(s, f, n, q, L) {
      let p = s.ph[0]; const step = Math.floor(s.t * 50) % 3, m = q.k === 2 ? [1, 1.5, 2][step] : 1, d = f * m / q.sr, w = [0.5, 0.25, 0.125][Math.min(2, q.sh * 3 | 0)];
      if (q.k === 1) for (let i = 0; i < n; i++) { p += d; if (p >= 1) p--; L[i] = Math.round((1 - 4 * Math.abs(p - 0.5)) * 7.5) / 7.5 * 1.2; }
      else if (q.k === 3) { const dn = d * lerp(4, 24, 1 - q.sh); for (let i = 0; i < n; i++) { p += Math.min(1, dn); if (p >= 1) { p--; s.b = noise() > 0 ? 0.8 : -0.8; } L[i] = s.b; } } else for (let i = 0; i < n; i++) { p += d; if (p >= 1) p--; let p2 = p + w; if (p2 >= 1) p2--; L[i] = (2 * (p - p2) - blep(p, d) + blep(p2, d)) * 0.8; }
      s.ph[0] = p; s.t += n / q.sr;
    },
  });

  /* ================================================================ digital: build it up from sines and tables */
  const FMK = [                                   // carrier and modulator ratios, their depths, how fast the bite fades, feedback
    { r: [1, 1, 1, 14], i: [0.32, 0.12], d: [1.3, 0.22], m: [0.8, 0.5], fb: 0 }, { r: [1, 3.5, 1.003, 2.756], i: [0.6, 0.45], d: [1.6, 0.9], m: [0.7, 0.5], fb: 0 },
    { r: [1, 1, 1.002, 1], i: [0.65, 0.5], d: [0, 0], m: [0.6, 0.5], fb: 0.12, rise: 0.07 }, { r: [1, 1, 0.5, 1], i: [0.7, 0.5], d: [0.35, 0.5], m: [0.6, 0.7], fb: 0.1 },
    { r: [1, 2, 3, 1], i: [0.25, 0.2], d: [0, 0], m: [0.8, 0.35], fb: 0.03 }, { r: [2, 7.13, 1, 5.41], i: [0.25, 0.3], d: [0.5, 1.2], m: [0.4, 0.75], fb: 0 },
    { r: [1, 1.414, 1.5, 2.83], i: [0.9, 0.6], d: [0.8, 0.5], m: [0.65, 0.45], fb: 0.1 }];
  add({
    id: 'fm', name: 'FM', family: 'Digital', dup: true,
    what: 'Frequency modulation: sines that shake other sines very fast. Electric pianos, bells, brass and basses of the 1980s.',
    shape: ['pure', 'complex'], kinds: ['Electric piano', 'Bell', 'Brass', 'Bass', 'Organ', 'Glass', 'Clang'],
    start(s) { s.t = 0; },
    render(s, f, n, q, L) {
      const K = FMK[q.k] || FMK[0], d = f / q.sr, P = s.ph, x = q.sh * 2.1, vel = 0.45 + 0.55 * q.vel, br = 0.4 + q.co * 0.8;
      const ix = (o, tm) => { const e = K.d[o] ? Math.exp(-tm / (K.d[o] * (0.4 + q.len * 1.8))) : K.rise ? 1 - Math.exp(-tm / K.rise) : 1, cap = Math.max(0, (0.42 / d - K.r[o * 2]) / K.r[o * 2 + 1] - 1) / TAU; return Math.min(K.i[o] * x * vel * br * (0.12 + 0.88 * e), cap); };
      const a0 = ix(0, s.t), b0 = ix(1, s.t); s.t += n / q.sr; const a1 = ix(0, s.t), b1 = ix(1, s.t); let fb = s.a;
      for (let i = 0; i < n; i++) {
        const u = i / n; P[0] += d * K.r[0]; P[1] += d * K.r[1]; P[2] += d * K.r[2]; P[3] += d * K.r[3];
        const m1 = sin1(P[1] + fb * K.fb * q.sh); fb = (fb + m1) * 0.5;
        L[i] = sin1(P[0] + m1 * (a0 + (a1 - a0) * u)) * K.m[0] + sin1(P[2] + sin1(P[3]) * (b0 + (b1 - b0) * u)) * K.m[1];
      }
      for (let o = 0; o < 4; o++) P[o] -= Math.floor(P[o]);
      s.a = fb;
    },
  });
  add({
    id: 'wavetable', name: 'Wavetable', family: 'Digital', dup: true,
    what: 'A row of drawn waves. Shape slides along the row, so one note can change colour as it sounds.',
    shape: ['first wave', 'last wave'], kinds: ['Swell', 'Glass', 'Speech', 'Reeds', 'Digital'],
    start(s) { s.ph[0] = s.r.next(); s.a = -1; },
    render(s, f, n, q, L) {
      const B = T.banks[q.k] || T.banks[0], d = f / q.sr, o = waveMip(d), to = q.sh * (B.length - 1.001); let p = s.ph[0], x = s.a < 0 ? to : Math.min(s.a, B.length - 1.001); const dx = (to - x) / n;
      for (let i = 0; i < n; i++) { p += d; if (p >= 1) p--; x += dx; const j = x | 0, a = waveAt(B[j], o, p); L[i] = a + (waveAt(B[j + 1], o, p) - a) * (x - j); }
      s.ph[0] = p; s.a = to;
    },
  });
  add({
    id: 'vector', name: 'Vector', family: 'Digital', dup: true,
    what: 'Four sounds at the corners of a square. Shape travels around it and Movement makes it orbit.',
    shape: ['flute, organ', 'saw, voice'], kinds: ['Slow orbit', 'Fast orbit'],
    start(s) { s.ph[0] = s.r.next(); s.t = 0; },
    render(s, f, n, q, L) {
      const d = f / q.sr, o = waveMip(d); let p = s.ph[0]; s.t += n / q.sr;
      const an = q.sh * 0.75 + s.t * (q.k ? 1.1 : 0.17) * q.mv, x = 0.5 + 0.5 * sin1(an + 0.25), y = 0.5 + 0.5 * sin1(an);
      const g = [x * y, (1 - x) * y, (1 - x) * (1 - y), x * (1 - y)], pg = s.z, W = [T.sine, T.organ, T.saw, T.voice];
      if (!pg[4]) { pg.set(g); pg[4] = 1; }
      for (let i = 0; i < n; i++) { const u = i / n; p += d; if (p >= 1) p--; let y1 = 0; for (let w = 0; w < 4; w++) y1 += waveAt(W[w], o, p) * (pg[w] + (g[w] - pg[w]) * u); L[i] = y1 * 1.3; }
      pg.set(g); s.ph[0] = p;
    },
  });
  add({
    id: 'additive', name: 'Additive', family: 'Digital',
    what: 'Twenty pure tones stacked into one sound. Shape moves from hollow, to full, to stretched like a bell.',
    shape: ['hollow', 'stretched'], kinds: ['Steady', 'Shimmering'],
    start(s) { for (let i = 0; i < 20; i++) { s.ph[i] = s.r.next(); s.z[i] = 0; s.z[i + 40] = s.r.next(); } s.t = 0; },
    render(s, f, n, q, L) {
      const tilt = 2.4 - q.co * 1.7, even = clamp(q.sh * 2.5, 0, 1), st = clamp((q.sh - 0.5) * 2, 0, 1) ** 2 * 0.035; s.t += n / q.sr; let sum = 0;
      const A = s.a ? null : 1; s.a = 1;
      for (let h = 1; h <= 20; h++) sum += (h & 1 ? 1 : even) * h ** -tilt;
      for (let h = 1; h <= 20; h++) {
        const fr = f * h * Math.sqrt(1 + st * h * h), z = h - 1; let to = fr > q.sr * 0.42 ? 0 : (h & 1 ? 1 : even) * h ** -tilt / Math.sqrt(sum) * 0.95;
        if (q.k === 1 && h > 1) to *= 0.55 + 0.9 * Math.max(0, sin1(s.t * (0.1 + 0.23 * s.z[h + 39]) * (0.4 + 2 * q.mv) + s.z[h + 39] * 7)) ** 2 * 1.6;
        let g = A ? to : s.z[z]; if (to < 1e-4 && g < 1e-4) continue;
        const dg = (to - g) / n, d = fr / q.sr; let p = s.ph[z];
        for (let i = 0; i < n; i++) { p += d; g += dg; L[i] += sin1(p) * g; }
        s.ph[z] = p - Math.floor(p); s.z[z] = to;
      }
    },
  });
  const BARS = [0.5, 1.5, 1, 2, 3, 4, 5, 6, 8];   // the drawbars' pitches, and settings from mellow to all out
  const REG = [[0.2, 0, 1, 0.1, 0, 0, 0, 0, 0], [0.8, 0.6, 1, 0.2, 0.1, 0, 0, 0, 0], [1, 1, 1, 0, 0, 0, 0, 0, 0.5], [0.8, 0.4, 1, 0.8, 0.5, 0.6, 0.2, 0.2, 0.4], [1, 1, 1, 1, 1, 1, 1, 1, 1]];
  add({
    id: 'organ', name: 'Organ', family: 'Digital',
    what: 'Nine drawbars, each adding one pure pitch, from a soft flute stop to all out. Church pipes or a club organ.',
    shape: ['one stop', 'all stops'], kinds: ['Club', 'Church', 'Percussive'],
    start(s) { for (let i = 0; i < 9; i++) s.ph[i] = s.r.next(); s.t = 0; },
    render(s, f, n, q, L) {
      const t = q.sh * 3.999, j = t | 0, u = t - j, k = q.k; let nrm = 0;
      for (let b = 0; b < 9; b++) { const g = REG[j][b] + (REG[j + 1][b] - REG[j][b]) * u; nrm += g * g; }
      nrm = 0.95 / Math.sqrt(nrm);
      for (let b = 0; b < 9; b++) {
        const r = k === 1 && b === 1 ? 1.002 : BARS[b], fr = f * r, g = fr > q.sr * 0.42 ? 0 : (REG[j][b] + (REG[j + 1][b] - REG[j][b]) * u) * nrm * (b > 3 ? 0.45 + q.co * 0.75 : 1); if (g < 0.002) continue;
        let p = s.ph[b]; const d = fr / q.sr, ch = k === 1 ? 0.18 : 0;
        for (let i = 0; i < n; i++) { p += d; const x = sin1(p); L[i] += g * (x + ch * sin1(p * 2 + 0.1)); }
        s.ph[b] = p - Math.floor(p);
      }
      if (k !== 1 && s.t < 0.6) { const am = k === 2 ? 0.7 : 0; for (let i = 0; i < n; i++) { const tm = s.t + i / q.sr; L[i] += noise() * 0.12 * Math.exp(-tm * 500) + am * sin1(tm * f * 3) * Math.exp(-tm * 9) * Math.min(1, tm * 800); } } else if (k === 1) { s.f1.set(f * 3, 1.2, q.sr); for (let i = 0; i < n; i++) L[i] += s.f1.bp(noise()) * 0.05; }
      s.t += n / q.sr;
    },
  });
  add({
    id: 'ring', name: 'Ring', family: 'Digital', dup: true,
    what: 'Ring modulation: two tones multiplied together, leaving metallic sums and differences.',
    shape: ['close', 'clashing'], kinds: ['Harmonic', 'Robotic'],
    start(s) { s.ph[0] = 0; s.ph[1] = 0.25; },
    render(s, f, n, q, L) {
      const R0 = [1, 1.5, 2, 3, 4, 5, 7], r = q.k ? 0.5 + q.sh * 5.13 : tab(R0, Math.round(q.sh * 6) / 6), d = f / q.sr, m = 0.35 + q.co * 0.6; let a = s.ph[0], b = s.ph[1];
      for (let i = 0; i < n; i++) { a += d; if (a >= 1) a--; b += d * r; if (b >= 1) b--; const c = sin1(a) * 0.8 + 0.25 * sin1(a * 2); L[i] = c * (1 - m) + 1.5 * c * sin1(b) * m; }
      s.ph[0] = a; s.ph[1] = b;
    },
  });
  add({
    id: 'pulsar', name: 'Pulsar', family: 'Digital', dup: true,
    what: 'Tiny bursts of tone repeated so fast that they fuse into a pitch with a voice-like colour.',
    shape: ['low burst', 'high burst'], kinds: ['Smooth', 'Two bursts'],
    start(s) { s.ph[0] = 0; },
    render(s, f, n, q, L) {
      const d = f / q.sr, F = clamp(xlerp(1.5, 18, q.sh), 1, 0.38 / d), w = clamp(3 / F, 0.12, 1); let p = s.ph[0];
      for (let i = 0; i < n; i++) {
        p += d; if (p >= 1) p--;
        let x = 0; if (p < w) x = sin1(p * F) * (0.5 - 0.5 * sin1(p / w + 0.25)) * 1.7;
        if (q.k === 1) { let p2 = p + 0.5; if (p2 >= 1) p2--; if (p2 < w) x -= sin1(p2 * F * 0.667) * (0.5 - 0.5 * sin1(p2 / w + 0.25)) * 1.2; }
        L[i] = x;
      }
      s.ph[0] = p;
    },
  });

  /* ================================================================ physical models: strings, bars, pipes and the voice */
  const PLK = [ // brightness, how long it rings, position of the pluck, buzz, hammer
    { b: 0.45, t: 1, p: 0.18, z: 0, h: 0 }, { b: 0.8, t: 1.5, p: 0.12, z: 0, h: 0 }, { b: 0.4, t: 1.4, p: 0.32, z: 0, h: 0 }, { b: 0.55, t: 1.3, p: 0.11, z: 0, h: 1 },
    { b: 0.92, t: 0.8, p: 0.07, z: 0, h: 0 }, { b: 0.85, t: 1.6, p: 0.08, z: 1, h: 0 }, { b: 0.5, t: 0.9, p: 0.2, z: 0.25, h: 0 }];
  add({
    id: 'pluck', name: 'Plucked string', family: 'Strings and bars', nat: true, dup: true,
    what: 'A physical model of a string: a burst of noise runs round a loop and settles into a note.',
    shape: ['at the middle', 'at the end'], kinds: ['Nylon guitar', 'Steel guitar', 'Harp', 'Soft piano', 'Harpsichord', 'Buzzing string', 'Bass guitar'],
    start(s, f, q) {
      const K = PLK[q.k] || PLK[0], N = Math.min(4000, Math.round(q.sr / f)), x = s.line2(); s.line1(); s.i = 0; s.j = 0; s.a = s.b = s.c = 0;
      const c = clamp((K.h ? 0.12 : 0.2) + K.b * 0.35 + q.co * 0.35 + q.vel * 0.18 - (K.h ? 0.12 : 0), 0.05, 0.98), P = Math.max(1, Math.round(N * clamp(K.p + (0.5 - q.sh) * 0.3, 0.03, 0.5)));
      let y = 0, m = 0;
      for (let i = 0; i < N; i++) { y += ((K.h ? 0.35 : 1) * s.r.bi() + (K.h ? 1.6 * (0.5 - 0.5 * Math.cos(TAU * Math.min(1, i / (N * 0.45)))) : 0) - y) * c; x[i] = y; m += y; }
      m /= N; let e = 0; for (let i = 0; i < N; i++) { x[i] -= m; }
      for (let i = N - 1; i >= 0; i--) { x[i] -= 0.95 * (i >= P ? x[i - P] : x[i - P + N]) * (i >= P ? 1 : 0.9); }
      m = 0; for (let i = 0; i < N; i++) m += x[i]; m /= N; for (let i = 0; i < N; i++) { x[i] -= m; e += x[i] * x[i]; }
      const g = 0.42 / Math.sqrt(e / N + 1e-9); let pk = 0; for (let i = 0; i < N; i++) { x[i] *= g; pk = Math.max(pk, Math.abs(x[i])); }
      if (pk > 1.6) for (let i = 0; i < N; i++) x[i] *= 1.6 / pk; s.j = N;
    },
    render(s, f, n, q, L) {
      const K = PLK[q.k] || PLK[0], d = s.d1, x = s.d2, S = clamp(0.5 - (K.b * 0.55 + q.co * 0.45) * 0.5, 0.02, 0.5), t60 = K.t * xlerp(0.25, 11, q.len) * clamp(Math.sqrt(220 / f), 0.35, 1.5), rho = Math.pow(10, -3 / (f * t60)), N = Math.max(4, q.sr / f - S); let w = s.i, y1 = s.b;
      for (let i = 0; i < n; i++) {
        const N1 = K.z ? N * (1 - K.z * 0.0045 * clamp(s.a * 6, 0, 1)) : N, y = rd(d, w, N1), v = ((1 - S) * y + S * y1) * rho; y1 = y; s.a = v;
        d[w & DM] = v + (w < s.j ? x[w] : 0); w++;
        L[i] = v * 1.25;
      }
      if (w > 1 << 28) w = (w & DM) + DN; s.i = w; s.b = y1;
    },
  });
  const MOD = [ // ratio, level, how long it rings
    [[1, 1, 1], [3.93, 0.45, 0.3], [9.2, 0.2, 0.12]], [[1, 1, 3], [3.98, 0.35, 1.4], [10.1, 0.12, 0.4]], [[1, 1, 2.2], [2.32, 0.5, 1.5], [4.25, 0.35, 1], [6.63, 0.2, 0.6], [9.38, 0.12, 0.35]],
    [[0.5, 0.5, 6], [1, 1, 4.5], [1.19, 0.6, 3.5], [1.5, 0.3, 2.6], [2, 0.7, 2.2], [2.52, 0.3, 1.4], [2.66, 0.25, 1.2], [3.01, 0.3, 1], [4.17, 0.2, 0.7], [5.43, 0.12, 0.4]],
    [[1, 0.8, 7], [1.47, 0.7, 6], [1.73, 0.5, 5], [2.09, 0.6, 4.5], [2.43, 0.5, 4], [2.76, 0.45, 3], [3.36, 0.4, 2.6], [4.1, 0.35, 2], [5.2, 0.25, 1.4], [6.3, 0.2, 1]],
    [[1, 1, 1.4], [2, 0.6, 1.1], [3.01, 0.35, 0.8], [4.1, 0.25, 0.5], [5.36, 0.15, 0.3]], [[1, 1, 1.3], [5.42, 0.3, 0.25], [12.1, 0.1, 0.08]],
    [[1, 1, 8], [1.004, 0.8, 8], [2.71, 0.5, 6], [2.722, 0.4, 6], [5.03, 0.22, 3], [5.05, 0.2, 3], [7.8, 0.1, 1.5]]];
  add({
    id: 'modal', name: 'Struck bars and bells', family: 'Strings and bars', nat: true,
    what: 'Modal synthesis: the separate ringing tones of wood, metal and glass when something hits them.',
    shape: ['soft mallet', 'hard mallet'], kinds: ['Marimba', 'Vibraphone', 'Glass', 'Church bell', 'Gong', 'Steel pan', 'Thumb piano', 'Singing bowl'],
    start(s, f, q) {
      const M = MOD[q.k] || MOD[0], z = s.z; let e = 0; s.t = 0;
      for (let m = 0; m < M.length; m++) { const a = M[m][1] * Math.pow(0.12 + 0.88 * clamp(q.sh * 0.75 + q.vel * 0.35 + q.co * 0.2, 0, 1), m * 0.55); z[m * 3 + 2] = a; e += a * a; }
      for (let m = 0; m < M.length; m++) { const g = z[m * 3 + 2] * 0.75 / Math.sqrt(e); z[m * 3] = 0; z[m * 3 + 1] = g; }
      if (q.k === 4 || q.k === 7) s.g = 1;        // gongs and bowls bloom instead of clicking
    },
    render(s, f, n, q, L) {
      const M = MOD[q.k] || MOD[0], z = s.z, tl = xlerp(0.12, 1.9, q.len);
      for (let m = 0; m < M.length; m++) {
        const fr = f * M[m][0]; if (fr > q.sr * 0.42) continue;
        const w = TAU * fr / q.sr, r = Math.exp(-6.9 / (M[m][2] * tl * clamp(Math.sqrt(300 / f), 0.4, 1.4) * q.sr)), c = Math.cos(w) * r, sn = Math.sin(w) * r; let x = z[m * 3], y = z[m * 3 + 1];
        if (x * x + y * y < 1e-10) continue;
        for (let i = 0; i < n; i++) { const X = x * c + y * sn; y = y * c - x * sn; x = X; L[i] += x; }
        z[m * 3] = x; z[m * 3 + 1] = y;
      }
      if (s.t < 0.3) for (let i = 0; i < n; i++) { const tm = s.t + i / q.sr; if (s.g) L[i] *= Math.min(1, 0.15 + tm * 9); else L[i] += noise() * 0.1 * q.sh * q.vel * Math.exp(-tm * 220); }
      s.t += n / q.sr;
    },
  });
  add({
    id: 'bowed', name: 'Bowed string', family: 'Strings and bars',
    what: 'A physical model of a bow catching and releasing a string: violin, cello and stranger things.',
    shape: ['light bow', 'pressed bow'], kinds: ['Violin', 'Cello', 'Glassy'],
    start(s) { s.line1(); s.line2(); s.i = 0; s.t = 0; s.a = s.b = 0; },
    render(s, f, n, q, L) {
      const A = s.d1, B = s.d2, sr = q.sr, beta = q.k === 2 ? 0.06 : 0.127, base = Math.max(8, sr / f - 0.95), slope = 5 - 4 * (0.15 + q.sh * 0.75), pole = 0.6 - 0.1 * 22050 / sr - (q.co - 0.5) * 0.35, g = 0.95 * (1 - pole);
      let w = s.i, lp = s.a, t = s.t; const vmax = 0.05 + 0.17 * (0.45 + 0.55 * q.vel);
      s.f1.set(q.k === 1 ? 220 : 460, 1.6, sr); s.f2.set(q.k === 1 ? 700 : 1350, 1.4, sr);
      for (let i = 0; i < n; i++) {
        t += 1 / sr; const bv = vmax * (t < 0.09 ? t / 0.09 : 1) * (1 + noise() * 0.015), br = rd(B, w, base * beta), nk = rd(A, w, base * (1 - beta)); lp = br * g + lp * pole; const bR = -lp, nR = -nk, dv = bv - (bR + nR);
        let tb = Math.abs(dv * slope) + 0.75; tb = 1 / (tb * tb * tb * tb); if (tb > 1) tb = 1; const nv = dv * tb;
        A[w & DM] = bR + nv; B[w & DM] = nR + nv; w++;
        const o = br; L[i] = (o * 0.7 + s.f1.bp(o) * 0.8 + s.f2.bp(o) * 0.7) * 1.6;
      }
      if (w > 1 << 28) w = (w & DM) + DN; s.i = w; s.a = lp; s.t = t;
    },
  });
  // a blown pipe sounds a little sharp of its length, more so in short pipes and strong breath: these lengths correct it
  // (measured by tests/tune.js: rows are gentle, medium and strong breath; columns every 7 semitones from MIDI 36)
  const PIPE = /*PIPE*/[[1.0123, 1.0127, 1.012, 1.015, 1.0126, 1.0261, 1.0164, 0.9911, 0.9834, 0.9611], [1.0125, 1.0131, 1.0134, 1.0125, 1.0127, 1.0271, 1.0176, 1.0078, 0.926, 0.9556], [1.0126, 1.0129, 1.0137, 1.0163, 1.0133, 1.0278, 1.0187, 0.9394, 0.9093, 0.9221]]/*END*/;
  AS.PIPE = PIPE;
  function pipeTune(f, sh) { const m = clamp((12 * Math.log2(f / 440) + 69 - 36) / 63, 0, 1), x = sh * 2, j = Math.min(1, x | 0); return lerp(tab(PIPE[j], m), tab(PIPE[j + 1], m), x - j); }
  add({
    id: 'blown', name: 'Blown pipe', family: 'Voice and wind',
    what: 'Physical models of breath in a tube: across an edge like a flute, or past a reed like a clarinet.',
    shape: ['gentle breath', 'strong breath'], kinds: ['Flute', 'Clarinet', 'Pan pipe'],
    start(s) { s.line1(); s.line2(); s.i = 0; s.t = 0; s.a = s.b = s.c = 0; },
    render(s, f, n, q, L) {
      const A = s.d1, B = s.d2, sr = q.sr; let w = s.i, lp = s.a, t = s.t, dc = s.b, dp = s.c;
      if (q.k === 1) {
        const D = Math.max(3, sr / f * 0.5 - 0.5), br = 0.62 + 0.3 * q.sh, off = 0.7, sl = -0.36 + q.co * 0.12;
        for (let i = 0; i < n; i++) { t += 1 / sr; const e = br * (t < 0.035 ? t / 0.035 : 1), p = e * (1 + noise() * (0.02 + 0.04 * q.sh)), x = rd(A, w, D); const fl = 0.5 * (x + lp); lp = x; const pd = -0.95 * fl - p, rf = clamp(off + sl * pd, -1, 1); A[w & DM] = clamp(p + pd * rf, -2, 2); w++; L[i] = x * 0.62; }
      } else {
        const N = sr / f, D = Math.max(6, N * pipeTune(f, q.sh)), jet = D * 0.32, br = 0.92 + 0.05 * q.sh, nz = q.k === 2 ? 0.2 + 0.25 * q.sh : 0.03 + 0.07 * q.sh, pole = 0.6;
        for (let i = 0; i < n; i++) {
          t += 1 / sr; const e = br * (t < 0.05 ? t / 0.05 : 1), p = e * (1 + noise() * nz), x = rd(A, w, D * 0.6667); lp = x * (1 - pole) + lp * pole; const tm = -lp; dc = tm - dp + 0.995 * dc; dp = tm;
          B[w & DM] = p - 0.5 * dc; let j = rd(B, w, jet); j = clamp(j * (j * j - 1), -1, 1); A[w & DM] = clamp(j + 0.5 * dc, -2, 2); w++; L[i] = x * 0.85;
        }
        const top = clamp((f - 720) / 160, 0, 1);  // very short pipes: a real flute is nearly a sine up there, and the model is not dependable
        if (top) { const d = f / sr; s.f1.set(f * 2, 3, sr); for (let i = 0; i < n; i++) { s.ph[0] += d; const e = Math.min(1, (s.t + i / sr) / 0.05); L[i] = L[i] * (1 - top) + top * (sin1(s.ph[0]) * 0.8 + sin1(s.ph[0] * 2) * 0.13 * (0.5 + q.sh) + s.f1.bp(noise()) * nz * 0.6) * e; } s.ph[0] -= Math.floor(s.ph[0]); }
      }
      if (w > 1 << 28) w = (w & DM) + DN; s.i = w; s.a = lp; s.t = t; s.b = dc; s.c = dp;
    },
  });
  add({
    id: 'vocal', name: 'Singing voice', family: 'Voice and wind', dup: true,
    what: 'Formant synthesis: a buzz shaped by a mouth. Shape moves through the vowels Ah, Eh, Ee, Oh and Oo.',
    shape: ['Ah', 'Oo'], kinds: ['Choir', 'Deep voice', 'Robot', 'Whisper'],
    start(s) { s.ph[0] = s.r.next(); s.a = 0; },
    render(s, f, n, q, L) {
      const F = q.k === 1 || q.k === 2 ? FORM.low : FORM.high, x = q.sh * 3.999, j = x | 0, u = x - j, d = f / q.sr, fl = [s.f1, s.f2, s.f3, s.f4], G = s.z; let p = s.ph[0], lp = s.a;
      for (let k = 0; k < 4; k++) { const A = F[j][k], B = F[j + 1][k], fr = Math.max(xlerp(A[0], B[0], u), k ? 0 : f * 1.02), bw = lerp(A[2], B[2], u) * (q.k === 3 ? 1.5 : 1.25); fl[k].set(fr, fr / bw, q.sr); G[k] = db(lerp(A[1], B[1], u) + (k ? (q.co - 0.35) * 14 : 0)); }
      const nz = q.k === 3 ? 0.8 : q.k === 2 ? 0 : 0.05, bz = q.k === 3 ? 0 : 1, c = q.k === 2 ? 0.9 : 0.35;
      for (let i = 0; i < n; i++) {
        p += d; if (p >= 1) p--; let o = bz * (2 * p - 1 - blep(p, d)); lp += (o - lp) * c; o = lp + noise() * nz;
        L[i] = (fl[0].bp(o) * G[0] + fl[1].bp(o) * G[1] + fl[2].bp(o) * G[2] + fl[3].bp(o) * G[3]) * 2.2 + lp * 0.05;
      }
      s.ph[0] = p; s.a = lp;
    },
  });

  /* ================================================================ textures: noise, clouds, chaos and illusions */
  add({
    id: 'noise', name: 'Weather and nature', family: 'Textures',
    what: 'Shaped noise: wind, sea, rain, fire, birds, or a breathy tuned hiss.',
    shape: ['calm', 'wild'], kinds: ['Wind', 'Sea', 'Rain', 'Fire', 'Birds', 'Tuned breath'],
    start(s) { s.t = s.r.next() * 5; s.a = 0.5; s.b = 0.5; s.e = 0; s.c = 0; s.g = 0; s.j = 0; },
    render(s, f, n, q, L) {
      const sr = q.sr, dt = n / sr, r = s.r, sh = q.sh; s.t += dt;
      if (q.k === 0) {
        if (r.chance(dt * 1.5)) s.c = r.next(); s.a += (s.c - s.a) * dt * (0.4 + sh * 1.6); const fr = f * (0.8 + s.a * (0.8 + sh * 2)); s.f1.set(fr, 3 + 5 * sh, sr); s.f2.set(fr * 0.5, 1, sr); const g = (0.35 + s.a * 0.9) * 2.6;
        for (let i = 0; i < n; i++) { const x = noise(); L[i] = (s.f1.bp(x) * 1.2 + s.f2.bp(x) * 0.6) * g; }
      } else if (q.k === 1) {
        const w = 0.5 + 0.5 * sin1(s.t * (0.07 + sh * 0.12)), to = 0.12 + w * w * w * (0.5 + sh * 0.5), a0 = s.a; s.a += (to - s.a) * Math.min(1, dt * 3); s.f1.set(300 + 3500 * s.a * s.a, 0.6, sr);
        for (let i = 0; i < n; i++) L[i] = s.f1.lp(noise()) * (a0 + (s.a - a0) * i / n) * 2.2;
      } else if (q.k === 2) {
        s.f1.set(6500, 0.5, sr); s.f2.set(s.g || 2500, 14, sr); const pr = (6 + sh * sh * 160) / sr;
        for (let i = 0; i < n; i++) { let x = 0; if (r.next() < pr) { x = (0.3 + r.next()) * 9; s.g = xlerp(900, 5200, r.next()); s.f2.set(s.g, 14, sr); } L[i] = s.f2.bp(x) * 0.9 + s.f1.bp(noise()) * (0.05 + sh * 0.3); }
      } else if (q.k === 3) {
        s.f1.set(140, 0.7, sr); s.f2.set(s.g || 1800, 3, sr); const pr = (3 + sh * 38) / sr;
        for (let i = 0; i < n; i++) { if (r.next() < pr) { s.e = 0.2 + r.next() * r.next(); s.g = xlerp(700, 4500, r.next()); s.f2.set(s.g, 3, sr); } s.e *= 0.996; L[i] = s.f1.lp(noise()) * 1.7 + s.f2.bp(noise()) * s.e * 3; }
      } else if (q.k === 4) {                     // each bird call: a few quick chirps, each a gliding whistle
        if (s.e <= 0 && r.chance(dt * (0.5 + sh * 4))) { s.j = 1 + r.int(5); s.e = 1; s.b = xlerp(1700, 3800, r.next()); s.c = r.bi() * 0.5; s.g = r.range(0.05, 0.16); s.a = 0; }
        let p = s.ph[0]; for (let i = 0; i < n; i++) { if (s.e > 0) { s.a += 1 / (sr * s.g); if (s.a >= 1.35) { s.a = 0; if (--s.j <= 0) s.e = 0; } const u = s.a < 1 ? s.a : 1, en = s.a < 1 ? Math.sin(Math.PI * u) : 0; p += s.b * (1 + s.c * (u - 0.5) + 0.05 * sin1(u * 4)) / sr; L[i] = sin1(p) * en * en * 0.55 * s.e; } } s.ph[0] = p - Math.floor(p);
      } else {
        const Q = xlerp(60, 3, sh); s.f1.set(f, Q, sr); s.f2.set(f * 2, Q, sr); s.f3.set(f * 3, Q * 0.7, sr); const g = Math.sqrt(Q) * 0.9 * clamp(Math.sqrt(400 / f), 0.5, 2.5);
        for (let i = 0; i < n; i++) { const x = noise() * g; L[i] = s.f1.bp(x) + s.f2.bp(x) * 0.4 + s.f3.bp(x) * 0.2 * q.co; }
      }
    },
  });
  add({
    id: 'grain', name: 'Grain cloud', family: 'Textures',
    what: 'Granular synthesis: a sound cut into tiny overlapping grains and scattered into a cloud.',
    shape: ['start of the sound', 'end of the sound'], kinds: ['Choir', 'Strings', 'Glass', 'Chatter', 'Your sound'],
    start(s) { for (let g = 0; g < 7; g++) s.z[g * 6] = -g * 0.143; },
    render(s, f, n, q, L, R) {
      const src = q.k === 4 ? AS.user || AS.src[0] : AS.src[q.k], root = q.k === 4 && AS.user ? AS.userRoot : 261.63, N = src.length, z = s.z, r = s.r, dur = 0.09 + q.len * 0.2, dt = 1 / (q.sr * dur);
      for (let g = 0; g < 7; g++) {
        const o = g * 6; let t = z[o], pos = z[o + 1], sp = z[o + 2], pan = z[o + 3], first = z[o + 4];
        for (let i = 0; i < n; i++) {
          t += dt;
          if (t >= 1 || (t >= 0 && !first)) { if (t >= 1) t -= 1; first = 1; const sc = 0.02 + q.mv * 0.35; pos = clamp(q.sh * 0.85 + r.bi() * sc, 0, 0.9) * (N - 1) * (1 - 0.05); sp = f / root * (1 + r.bi() * q.mv * 0.006) * (q.mv > 0.75 && r.chance(0.25) ? 2 : 1); pan = r.bi() * (0.3 + 0.6 * q.mv); }
          if (t < 0) continue;
          pos += sp; while (pos >= N - 2) pos -= N - 2;
          const j = pos | 0, x = (src[j] + (src[j + 1] - src[j]) * (pos - j)) * (0.5 - 0.5 * sin1(t + 0.25)) * 0.72; L[i] += x * (1 - pan); R[i] += x * (1 + pan);
        }
        z[o] = t; z[o + 1] = pos; z[o + 2] = sp; z[o + 3] = pan; z[o + 4] = first;
      }
      return true;
    },
  });
  add({
    id: 'chaos', name: 'Chaos', family: 'Textures',
    what: 'A tone that listens to itself. Low Shape is calm; high Shape breaks up into roars and noise.',
    shape: ['calm', 'broken up'], kinds: ['Feedback', 'Strange attractor', 'Circle map'],
    start(s) { s.ph[0] = 0; s.a = 0.1; s.b = 0; s.c = 0; s.z[0] = 1 + s.r.next(); s.z[1] = 1; s.z[2] = 20; },
    render(s, f, n, q, L) {
      const d = f / q.sr; let p = s.ph[0];
      if (q.k === 0) { const k = q.sh * 0.52; let a = s.a, b = s.b; for (let i = 0; i < n; i++) { p += d; if (p >= 1) p--; const y = sin1(p + k * (a + b) * 0.5); b = a; a = y; L[i] = y; } s.a = a; s.b = b; } else if (q.k === 1) {
        let x = s.z[0], y = s.z[1], z = s.z[2]; const m = Math.min(4, Math.ceil(d * 0.72 / 0.005)), h = Math.min(0.005, d * 0.72 / m), rho = 160 - q.sh * 125;
        for (let i = 0; i < n; i++) { for (let u = 0; u < m; u++) { const dx = 10 * (y - x), dy = x * (rho - z) - y, dz = x * y - 2.667 * z, X = x + dx * h * 0.5, Y = y + dy * h * 0.5, Z = z + dz * h * 0.5; x += 10 * (Y - X) * h; y += (X * (rho - Z) - Y) * h; z += (X * Y - 2.667 * Z) * h; } if (!(Math.abs(x) < 400)) { x = 1; y = 1; z = 20; } L[i] = x * 0.022; }
        s.z[0] = x; s.z[1] = y; s.z[2] = z;
      } else { const k = q.sh * 2.4; let th = s.a, y = s.b, dd = d * 24; let c = s.c; for (let i = 0; i < n; i++) { c += dd; if (c >= 1) { c--; th += 1 / 24 + k / TAU * 0.28 * sin1(th * 3); th -= Math.floor(th); } const o = sin1(th); y += (o - y) * 0.45; L[i] = y; } s.a = th; s.b = y; s.c = c; }
      s.ph[0] = p;
    },
  });
  add({
    id: 'endless', name: 'Endless rise and fall', family: 'Textures',
    what: 'The Shepard illusion: a tone that seems to climb, or sink, for ever without getting anywhere.',
    shape: ['sinking', 'rising'], kinds: ['Pure', 'Rich'],
    start(s) { for (let i = 0; i < 9; i++) s.ph[i] = s.r.next(); s.a = 0; },
    render(s, f, n, q, L) {
      const rate = (q.sh - 0.5) * 0.7, a0 = s.a; let base = f; while (base > 27.5 * 2) base /= 2; let a = a0 + rate * n / q.sr;
      for (let k = 0; k < 9; k++) {
        const w = (x) => Math.exp(-(((x - 3.6) / 1.5) ** 2)) * 0.62, g0 = w(k + a0), g1 = w(k + a), fr = base * Math.pow(2, k + a), d = fr / q.sr; let p = s.ph[k];
        if (g1 > 0.002 && fr < q.sr * 0.4) for (let i = 0; i < n; i++) { p += d; const g = g0 + (g1 - g0) * i / n; L[i] += g * (sin1(p) + (q.k ? 0.35 * sin1(p * 2) + 0.25 * sin1(p * 3) : 0)); }
        s.ph[k] = p - Math.floor(p);
      }
      if (a >= 1) { a -= 1; s.ph.copyWithin(1, 0, 8); s.ph[0] = 0; } else if (a < 0) { a += 1; s.ph.copyWithin(0, 1, 9); s.ph[8] = 0; }
      s.a = a;
    },
  });
  add({
    id: 'sample', name: 'Your own sound', family: 'Textures',
    what: 'Record anything with the microphone, or open a sound file, and play it on the keys.',
    shape: ['from the start', 'from later on'], kinds: ['Once', 'Looped', 'Backwards'],
    start(s, f, q) { const N = (AS.user || AS.src[0]).length; s.a = q.k === 2 ? N - 3 - q.sh * 0.9 * N : q.sh * 0.9 * N; if (s.a < 1) s.a = 1; s.t = 0; },
    render(s, f, n, q, L) {
      const src = AS.user || AS.src[0], N = src.length, sp = f / (AS.user ? AS.userRoot : 261.63); let x = s.a; const at = q.sh * 0.9 * N, X = Math.min(2400, (N - at) * 0.25); if (!(x >= 0 && x < N)) x = at + 1;
      for (let i = 0; i < n; i++) {
        let y = 0;
        if (q.k === 1) { x += sp; if (x >= N - 2) x -= N - 2 - at - X; const j = x | 0; y = src[j] + (src[j + 1] - src[j]) * (x - j); const e = x - (N - 2 - X); if (e > 0) { const u = e / X, x2 = at + e, k = x2 | 0; y = y * (1 - u) + u * (src[k] + (src[k + 1] - src[k]) * (x2 - k)); } } else if (x > 0 && x < N - 2) { const j = x | 0; y = src[j] + (src[j + 1] - src[j]) * (x - j); y *= Math.min(1, (N - 2 - x) / 300, x / 100 + (q.k ? 0 : 1)); x += q.k === 2 ? -sp : sp; }
        L[i] = y;
      }
      s.a = x;
    },
  });

  /* ================================================================ drums: every key is a different one */
  // tone: pitch, start pitch multiple, pitch fall s, fade s, level · noise: level, filter Hz, sharpness, high-pass?, fade s · metal level, fade s
  const D = {
    kick: { f: 52, x: 5, p: 0.032, a: 0.32, t: 1.35, n: 0.12, nf: 2600, q: 0.7, nd: 0.008 }, snare: { f: 185, x: 1.7, p: 0.02, a: 0.11, t: 0.6, n: 0.75, nf: 1900, q: 0.6, hp: 1, nd: 0.13 },
    clap: { f: 0, n: 1, nf: 1300, q: 1.6, nd: 0.12, clap: 1 }, rim: { f: 820, x: 1.3, p: 0.004, a: 0.02, t: 0.7, n: 0.3, nf: 2400, q: 2, nd: 0.012 },
    hat: { f: 0, n: 0.3, nf: 7200, q: 0.8, hp: 1, nd: 0.03, m: 0.32, md: 0.035 }, open: { f: 0, n: 0.3, nf: 7000, q: 0.8, hp: 1, nd: 0.22, m: 0.32, md: 0.26 },
    tomL: { f: 88, x: 1.9, p: 0.06, a: 0.28, t: 1, n: 0.12, nf: 900, q: 0.7, nd: 0.05 }, tomM: { f: 128, x: 1.8, p: 0.05, a: 0.24, t: 1, n: 0.12, nf: 1100, q: 0.7, nd: 0.05 }, tomH: { f: 178, x: 1.7, p: 0.045, a: 0.2, t: 1, n: 0.12, nf: 1400, q: 0.7, nd: 0.05 },
    crash: { f: 0, n: 0.42, nf: 5200, q: 0.6, hp: 1, nd: 0.9, m: 0.3, md: 1.1 }, ride: { f: 0, n: 0.1, nf: 7000, q: 0.7, hp: 1, nd: 0.3, m: 0.42, md: 0.7 }, shaker: { f: 0, n: 0.5, nf: 5600, q: 1.3, nd: 0.045, soft: 0.012 },
    cow: { f: 0, n: 0, nf: 1000, q: 1, nd: 0.01, cow: 1, md: 0.22, m: 0.55 }, congaL: { f: 196, x: 1.25, p: 0.02, a: 0.2, t: 0.95, n: 0.15, nf: 1500, q: 1, nd: 0.012 }, congaH: { f: 290, x: 1.2, p: 0.015, a: 0.13, t: 0.95, n: 0.2, nf: 2000, q: 1, nd: 0.01 },
    clave: { f: 2100, x: 1, p: 0.01, a: 0.045, t: 0.62, n: 0, nf: 1000, q: 1, nd: 0.01 }, block: { f: 780, x: 1.1, p: 0.006, a: 0.05, t: 0.85, n: 0.1, nf: 1800, q: 1, nd: 0.006 }, tri: { f: 3150, x: 1, p: 0.01, a: 0.7, t: 0.26, n: 0, nf: 1000, q: 1, nd: 0.01, bell: 1 },
  };
  AS.DRUM = { kick: 36, rim: 37, snare: 38, clap: 39, tomL: 41, hat: 42, tomM: 45, open: 46, tomH: 48, crash: 49, ride: 51, shaker: 54, cow: 56, congaH: 62, congaL: 63, clave: 75, block: 76, tri: 81 };
  const DN2 = Object.keys(AS.DRUM), byNote = {}; DN2.forEach((k) => { byNote[AS.DRUM[k]] = k; });
  const FILL = { 40: 'snare', 43: 'tomL', 44: 'hat', 47: 'tomM', 50: 'tomH', 52: 'crash', 53: 'ride', 55: 'crash', 57: 'crash', 58: 'shaker', 59: 'ride', 35: 'kick' };
  AS.drumName = (m) => byNote[m] || FILL[m] || DN2[((m % DN2.length) + DN2.length) % DN2.length];
  const KIT = [ // how each kit changes them: pitch, fades, noise, metal, square wave?, grit
    { f: 1, a: 1.35, n: 0.85, m: 1, g: 0 }, { f: 1.12, a: 0.75, n: 1.15, m: 0.8, g: 0.35 }, { f: 1.02, a: 0.9, n: 1.1, m: 1.1, g: 0.7 }, { f: 1.2, a: 0.6, n: 1, m: 0.7, sq: 1, g: 0 }, { f: 1.35, a: 0.9, n: 0.55, m: 0.45, g: 0.1 }];
  const MET = [2.0, 3.01, 4.17, 5.43, 6.79, 8.21];
  add({
    id: 'drums', name: 'Drum machine', family: 'Drums', nat: true, drum: true,
    what: 'Synthesized drums: falling tones, bursts of noise and clashing metal. Every key is a different drum.',
    shape: ['low', 'high'], kinds: ['Round', 'Dusty', 'Punchy', 'Game chip', 'Hand drums'],
    start(s, f, q) { const nm = AS.drumName(q.note | 0), d = D[nm]; s.def = d; s.t = 0; s.ph.fill(0); s.a = 0; s.c = 0; },
    render(s, f, n, q, L) {
      const d = s.def, K = KIT[q.k] || KIT[0], sr = q.sr, tune = K.f * Math.pow(2, (q.sh - 0.5) * 1.6), len = K.a * xlerp(0.35, 2.4, q.len); let p = s.ph[0], t = s.t; const dt = 1 / sr;
      s.f1.set(Math.min(9500, d.nf * (0.7 + 0.6 * tune) * (0.6 + q.co * 0.8)), d.q, sr); s.f2.set(6400, 0.7, sr);
      const ae = Math.exp(-dt / ((d.a || 0.1) * len)), ne = Math.exp(-dt / (d.nd * (d.nd > 0.02 ? len : 1))), me = Math.exp(-dt / ((d.md || 0.1) * len)); let A = t ? s.z[0] : 1, N = t ? s.z[1] : 1, M = t ? s.z[2] : 1;
      for (let i = 0; i < n; i++) {
        let o = 0; t += dt; A *= ae; N *= ne; M *= me;
        if (d.f) { const fr = d.f * tune * (1 + (d.x - 1) * Math.exp(-t / d.p)); p += fr * dt; let x = K.sq ? (sin1(p) > 0 ? 0.7 : -0.7) : sin1(p); if (d.bell) x = (x + sin1(p * 2.76) * 0.5 + sin1(p * 1.51) * 0.4) * 0.6; o += x * A * d.t; }
        if (d.n) { let e = N; if (d.clap) e = t < 0.03 ? Math.exp(-((t % 0.01) * 320)) : N * 1.2; if (d.soft) e *= Math.min(1, t / d.soft); if (K.sq) { s.c += 0.35; if (s.c >= 1) { s.c--; s.b = noise(); } } const w = K.sq ? s.b : noise(); o += (d.hp ? s.f1.hp(w) : s.f1.bp(w) * 1.4) * e * d.n * K.n; }
        if (d.m) { let x = 0; if (d.cow) { x = (sin1(t * 562 * tune) > 0 ? 0.5 : -0.5) + (sin1(t * 845 * tune) > 0 ? 0.5 : -0.5); s.a += (x - s.a) * 0.35; x = s.a; } else { const u = t * 840 * tune; for (let h = 0; h < 6; h++) { const y = u * MET[h]; x += y - (y | 0) < 0.5 ? 0.3 : -0.3; } x = s.f2.hp(x); } o += x * M * d.m * K.m; }
        if (K.g) o = lerp(o, soft(o * 2.2) * 0.8, K.g);
        L[i] = o * Math.min(1, t * 2200);
      }
      s.ph[0] = p - Math.floor(p); s.t = t; s.z[0] = A; s.z[1] = N; s.z[2] = M;
    },
  });

  AS.ENGINES = E; AS.State = State; AS.engineBy = (id) => E.find((e) => e.id === id);
})();
