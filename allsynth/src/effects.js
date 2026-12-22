/* All Synth: one effect for each part, the space around it (echo and reverb), and the guard on the way out. */
(() => {
  'use strict';
  const AS = globalThis.AS;
  const { sin1, clamp, lerp, xlerp, soft, db, SVF } = AS;
  const LN = 16384, LM = LN - 1;
  const rdl = (d, w, len) => { const p = w - len + LN * 4, a = Math.floor(p), f = p - a; return d[a & LM] + (d[(a + 1) & LM] - d[a & LM]) * f; };

  /* Every effect has one control, its amount: 0 leaves the sound alone. */
  const FX = [
    { id: 'none', name: 'No effect', what: 'The plain sound.' },
    { id: 'chorus', name: 'Chorus', what: 'Several slightly wavering copies: wide and warm.' },
    { id: 'flanger', name: 'Flanger', what: 'A sweeping, jet-like whoosh.' },
    { id: 'phaser', name: 'Phaser', what: 'Soft notches that swirl through the sound.' },
    { id: 'rotary', name: 'Rotating speaker', what: 'The spinning horn of an organ cabinet. More amount spins faster.' },
    { id: 'tremolo', name: 'Tremolo', what: 'The volume pulses, in time with the song.' },
    { id: 'autopan', name: 'Side to side', what: 'The sound drifts between left and right.' },
    { id: 'wah', name: 'Auto-wah', what: 'A filter opens each time you play, like a talking pedal.' },
    { id: 'drive', name: 'Warm drive', what: 'A tube amplifier pushed until it glows.' },
    { id: 'fuzz', name: 'Fuzz', what: 'Thick, torn distortion, held at a safe level.' },
    { id: 'crush', name: 'Lo-fi crusher', what: 'Fewer bits and samples: gritty, like an old sampler.' },
    { id: 'tape', name: 'Worn tape', what: 'The pitch wavers and the top is softened, like an old cassette.' },
    { id: 'ringmod', name: 'Robot', what: 'Multiplied by a low tone, for robot and radio voices.' },
    { id: 'shift', name: 'Frequency shift', what: 'Every partial moves by the same number of cycles, so harmony turns strange.' },
    { id: 'comb', name: 'Resonator', what: 'The sound passes through a ringing tube.' },
    { id: 'harmony', name: 'Harmony', what: 'Adds the same sound a fifth and an octave up.' },
    { id: 'stutter', name: 'Stutter gate', what: 'Chops the sound into a rhythm, in time with the song.' },
    { id: 'talk', name: 'Talk box', what: 'A moving mouth shape: ow, ee, ow.' },
  ];
  class Insert {
    constructor(sr) { this.sr = sr; this.type = 0; this.next = 0; this.fade = 1; this.amt = 0; this.dl = null; this.dr = null; this.w = 0; this.p = 0; this.p2 = 0; this.e = 0; this.z = new Float64Array(40); this.f = [new SVF(), new SVF(), new SVF(), new SVF()]; }
    set(id) { const i = Math.max(0, FX.findIndex((f) => f.id === id)); if (i !== this.next) { this.next = i; } }
    clear() { if (this.dl) { this.dl.fill(0); this.dr.fill(0); } this.z.fill(0); for (const f of this.f) f.clear(); this.e = 0; }
    run(L, R, n, amtTo, beat, bps) {              // beat: the song position in beats, bps: beats a second
      if (this.next !== this.type) {              // change effects through a short fade, so it never clicks
        this.fade -= n / (this.sr * 0.02); if (this.fade <= 0) { this.type = this.next; this.clear(); this.fade = 0; }
      } else if (this.fade < 1) this.fade = Math.min(1, this.fade + n / (this.sr * 0.03));
      const a0 = this.amt; this.amt += (amtTo - this.amt) * Math.min(1, n / (this.sr * 0.03)); const a = this.amt;
      if (this.type === 0 || (a < 0.004 && a0 < 0.004)) return;
      if (!this.dl) { this.dl = new Float32Array(LN); this.dr = new Float32Array(LN); }
      const sr = this.sr, z = this.z, dl = this.dl, dr = this.dr, ms = sr / 1000, wet = Math.min(1, a * 1.2) * this.fade; let w = this.w, p = this.p, p2 = this.p2;
      switch (FX[this.type].id) {
        case 'chorus': for (let i = 0; i < n; i++) {
          p += 0.55 / sr; dl[w & LM] = L[i]; dr[w & LM] = R[i];
          const dp = (1.2 + 3 * a) * ms, l = rdl(dl, w, 14 * ms + dp * sin1(p)) + rdl(dr, w, 19 * ms + dp * sin1(p * 1.31 + 0.3)), r = rdl(dr, w, 15 * ms + dp * sin1(p + 0.5)) + rdl(dl, w, 21 * ms + dp * sin1(p * 1.27 + 0.8)); w++;
          L[i] = L[i] * (1 - wet * 0.45) + l * wet * 0.55; R[i] = R[i] * (1 - wet * 0.45) + r * wet * 0.55;
        } break;
        case 'flanger': for (let i = 0; i < n; i++) {
          p += 0.16 / sr; const d1 = (0.6 + 4.2 * (0.5 + 0.5 * sin1(p))) * ms, d2 = (0.6 + 4.2 * (0.5 + 0.5 * sin1(p + 0.2))) * ms, l = rdl(dl, w, d1), r = rdl(dr, w, d2);
          dl[w & LM] = L[i] + soft(l) * 0.68 * a; dr[w & LM] = R[i] + soft(r) * 0.68 * a; w++; L[i] = (L[i] + l * wet * 0.8) * (1 - 0.3 * wet); R[i] = (R[i] + r * wet * 0.8) * (1 - 0.3 * wet);
        } break;
        case 'phaser': { const g = []; for (let c = 0; c < 2; c++) { const fr = xlerp(280, 2600, 0.5 + 0.5 * sin1(p + c * 0.12)), t = Math.tan(Math.PI * fr / sr); g[c] = (t - 1) / (t + 1); } p += 0.32 * n / sr;
          for (let i = 0; i < n; i++) for (let c = 0; c < 2; c++) { const B = c ? R : L, o = c * 14; let x = B[i] + soft(z[o + 12]) * 0.6 * a; for (let k = 0; k < 6; k++) { const y = g[c] * x + z[o + k * 2]; z[o + k * 2] = x - g[c] * y; x = y; } z[o + 12] = x; B[i] = B[i] * (1 - wet * 0.4) + x * wet * 0.6; } break; }
        case 'rotary': { const sp = 0.8 + a * 6; for (let i = 0; i < n; i++) {
          p += sp / sr; p2 += sp * 0.87 / sr; const m = (L[i] + R[i]) * 0.5; z[0] += (m - z[0]) * 0.1; dl[w & LM] = m - z[0]; const s = sin1(p), c = sin1(p + 0.25), h1 = rdl(dl, w, (1.2 + 0.45 * s) * ms + 1) * (0.72 + 0.28 * c), h2 = rdl(dl, w, (1.2 - 0.45 * s) * ms + 1) * (0.72 - 0.28 * c), lo = z[0] * (0.88 + 0.12 * sin1(p2)); w++;
          L[i] += (h1 + lo - L[i]) * wet; R[i] += (h2 + lo - R[i]) * wet; } break; }
        case 'tremolo': case 'autopan': { const pan = FX[this.type].id === 'autopan', rate = pan ? 0.5 : 2; for (let i = 0; i < n; i++) { const s = sin1((beat + i * bps / sr) * rate), g = pan ? 0 : wet * (0.5 + 0.5 * s) * 0.9; if (pan) { L[i] *= 1 + wet * 0.85 * s * (s > 0 ? 0.3 : 1); R[i] *= 1 - wet * 0.85 * s * (s > 0 ? 1 : 0.3); } else { L[i] *= 1 - g; R[i] *= 1 - g; } } break; }
        case 'wah': { for (let i = 0; i < n; i++) { const m = Math.abs(L[i] + R[i]); this.e += (m - this.e) * (m > this.e ? 0.004 : 0.00022); } const fr = xlerp(320, 2600, clamp(this.e * 2.4, 0, 1)), q = 1.5 + 4 * a; this.f[0].set(fr, q, sr); this.f[1].set(fr, q, sr); for (let i = 0; i < n; i++) { L[i] += (this.f[0].bp(L[i]) * 2.4 - L[i]) * wet; R[i] += (this.f[1].bp(R[i]) * 2.4 - R[i]) * wet; } break; }
        case 'drive': { const g = 1 + a * a * 14, k = 1 / Math.pow(g, 0.62); for (let i = 0; i < n; i++) { const l = soft(L[i] * g + 0.12 * a) - soft(0.12 * a), r = soft(R[i] * g + 0.12 * a) - soft(0.12 * a); z[0] += (l - z[0]) * (1 - 0.5 * a); z[1] += (r - z[1]) * (1 - 0.5 * a); L[i] += (z[0] * k * 1.1 - L[i]) * this.fade; R[i] += (z[1] * k * 1.1 - R[i]) * this.fade; } break; }
        case 'fuzz': { const g = 3 + a * a * 60, k = 0.42 / Math.pow(g, 0.12); this.f[0].set(3800, 0.7, sr); this.f[1].set(3800, 0.7, sr); for (let i = 0; i < n; i++) { L[i] += (this.f[0].lp(clamp(L[i] * g, -0.8, 1) * k) - L[i]) * wet; R[i] += (this.f[1].lp(clamp(R[i] * g, -0.8, 1) * k) - R[i]) * wet; } break; }
        case 'crush': { const st = sr / xlerp(22000, 3400, a), lv = Math.pow(2, lerp(10, 3.6, a)); for (let i = 0; i < n; i++) { if (++z[2] >= st) { z[2] -= st; z[0] = Math.round(L[i] * lv) / lv; z[1] = Math.round(R[i] * lv) / lv; } L[i] += (z[0] - L[i]) * wet; R[i] += (z[1] - R[i]) * wet; } break; }
        case 'tape': { for (let i = 0; i < n; i++) { p += 0.7 / sr; p2 += 6.3 / sr; const dd = (9 + a * (3.2 * sin1(p) + 1.4 * sin1(p * 0.37) + 0.16 * sin1(p2))) * ms; dl[w & LM] = L[i]; dr[w & LM] = R[i]; const c = lerp(0.9, 0.22, a), l = soft(rdl(dl, w, dd) * (1 + a)) / (1 + a * 0.7), r = soft(rdl(dr, w, dd) * (1 + a)) / (1 + a * 0.7); w++; z[0] += (l - z[0]) * c; z[1] += (r - z[1]) * c; L[i] += (z[0] - L[i]) * this.fade; R[i] += (z[1] - R[i]) * this.fade; } break; }
        case 'ringmod': { const fr = xlerp(30, 420, a); for (let i = 0; i < n; i++) { p += fr / sr; const s = sin1(p) * 1.35; L[i] += (L[i] * s - L[i]) * Math.min(1, wet * 1.5); R[i] += (R[i] * s - R[i]) * Math.min(1, wet * 1.5); } break; }
        case 'shift': { // two chains of all-pass filters a quarter turn apart make a one-sided (frequency) shift
          const A = [0.6923878, 0.9360654322959, 0.9882295226860, 0.9987488452737], B = [0.4021921162426, 0.8561710882420, 0.9722909545651, 0.9952884791278], fr = a * a * 260; for (let i = 0; i < n; i++) { p += fr / sr; const m = (L[i] + R[i]) * 0.5; let x = m, y = z[36]; z[36] = m; for (let k = 0; k < 4; k++) { const o = k * 4, c = A[k] * A[k], v = c * (x + z[o + 3]) - z[o + 1]; z[o + 1] = z[o]; z[o] = x; z[o + 3] = z[o + 2]; z[o + 2] = v; x = v; const o2 = 16 + k * 4, c2 = B[k] * B[k], v2 = c2 * (y + z[o2 + 3]) - z[o2 + 1]; z[o2 + 1] = z[o2]; z[o2] = y; z[o2 + 3] = z[o2 + 2]; z[o2 + 2] = v2; y = v2; } const c = sin1(p + 0.25), s = sin1(p); L[i] += (x * c - y * s - L[i]) * wet; R[i] += (x * c + y * s - R[i]) * wet; } break; }
        case 'comb': { const d1 = 6.8 * ms, d2 = 5.1 * ms, fb = 0.55 + 0.38 * a; for (let i = 0; i < n; i++) { const l = rdl(dl, w, d1), r = rdl(dr, w, d2); z[0] += (l - z[0]) * 0.55; z[1] += (r - z[1]) * 0.55; dl[w & LM] = L[i] * 0.5 + soft(z[0] * fb); dr[w & LM] = R[i] * 0.5 + soft(z[1] * fb); w++; L[i] += (l - L[i] * 0.4) * wet * 0.8; R[i] += (r - R[i] * 0.4) * wet * 0.8; } break; }
        case 'harmony': { const G = 2400; for (let i = 0; i < n; i++) { const m = (L[i] + R[i]) * 0.5; dl[w & LM] = m; let a1 = 0, a2 = 0; p += 0.5 / G; p2 += 1 / G; p -= p | 0; p2 -= p2 | 0; for (let k = 0; k < 2; k++) { const u = (p + k * 0.5) % 1, v = (p2 + k * 0.5) % 1; a1 += rdl(dl, w, (1 - u) * G + 2) * (0.5 - 0.5 * sin1(u + 0.25)); a2 += rdl(dl, w, (1 - v) * G + 2) * (0.5 - 0.5 * sin1(v + 0.25)); } w++; L[i] = L[i] * (1 - 0.3 * wet) + (a1 * 0.6 + a2 * 0.25) * wet; R[i] = R[i] * (1 - 0.3 * wet) + (a2 * 0.5 + a1 * 0.35) * wet; } break; }
        case 'stutter': { const pat = a < 0.34 ? 0xF7DF : a < 0.67 ? 0xB6DB : 0x5AD6; for (let i = 0; i < n; i++) { const st = Math.floor((beat + i * bps / sr) * 4) & 15, on = pat >> st & 1; z[0] += (on - z[0]) * (on ? 0.01 : 0.004); const g = 1 - wet * (1 - z[0]); L[i] *= g; R[i] *= g; } break; }
        case 'talk': { const u = 0.5 + 0.5 * sin1(p); p += 0.9 * n / sr; const f1 = xlerp(300, 780, u), f2 = xlerp(2200, 1050, u); for (let c = 0; c < 2; c++) { this.f[c * 2].set(f1, 5, sr); this.f[c * 2 + 1].set(f2, 8, sr); const B = c ? R : L; for (let i = 0; i < n; i++) { const x = soft(B[i] * 1.6); B[i] += ((this.f[c * 2].bp(x) * 1.9 + this.f[c * 2 + 1].bp(x) * 1.5) - B[i]) * wet; } } break; }
        default:
      }
      if (w > 1 << 28) w &= LM; this.w = w; this.p = p > 1e4 ? p - 1e4 : p; this.p2 = p2 > 1e4 ? p2 - 1e4 : p2;
    }
  }

  /* Spaces: one control again. rv: reverb level, size, dec: seconds to die away, damp: how dull, dl: echo level, tm: echo time in beats,
   * fb: how much repeats, pp: ping-pong, up: shimmer (an octave higher in the tail) */
  const SPACES = [
    { id: 'room', name: 'Small room', what: 'Close walls: natural and near.', rv: 0.5, size: 0.42, dec: 0.7, damp: 0.45 },
    { id: 'hall', name: 'Concert hall', what: 'A big, smooth hall.', rv: 0.62, size: 1, dec: 2.8, damp: 0.38 },
    { id: 'cathedral', name: 'Cathedral', what: 'Stone, and a very long tail.', rv: 0.7, size: 1.5, dec: 7, damp: 0.5 },
    { id: 'plate', name: 'Bright plate', what: 'A ringing steel sheet, as on old records.', rv: 0.6, size: 0.55, dec: 1.7, damp: 0.08 },
    { id: 'spring', name: 'Spring', what: 'The splashy reverb of a guitar amplifier.', rv: 0.6, size: 0.3, dec: 1.6, damp: 0.6, boing: 1 },
    { id: 'shimmer', name: 'Shimmer', what: 'A tail that climbs by octaves, like light.', rv: 0.75, size: 1.3, dec: 5, damp: 0.25, up: 0.5 },
    { id: 'echo', name: 'Echo', what: 'Clear repeats, in time with the song.', rv: 0.12, size: 0.6, dec: 1, damp: 0.4, dl: 0.75, tm: 0.75, fb: 0.45, tone: 0.5 },
    { id: 'pingpong', name: 'Ping-pong echo', what: 'Repeats that bounce from side to side.', rv: 0.15, size: 0.7, dec: 1.2, damp: 0.3, dl: 0.8, tm: 0.5, fb: 0.55, pp: 1, tone: 0.6 },
    { id: 'dub', name: 'Dub echo', what: 'Dark repeats that feed on themselves.', rv: 0.35, size: 0.9, dec: 2, damp: 0.6, dl: 0.95, tm: 0.75, fb: 0.74, pp: 1, tone: 0.18 },
    { id: 'space', name: 'Outer space', what: 'Echoes inside an enormous, almost endless tail.', rv: 0.8, size: 1.7, dec: 14, damp: 0.35, dl: 0.5, tm: 1.5, fb: 0.6, pp: 1, tone: 0.35, up: 0.18 },
  ];
  const TAPS = [1031, 1327, 1523, 1871, 2053, 2311, 2539, 2803];
  class Space {
    constructor(sr) {
      this.sr = sr; this.k = SPACES[1]; this.nk = this.k; this.fade = 1; this.d = TAPS.map(() => new Float32Array(LN)); this.lp = new Float64Array(8); this.w = 0; this.p = 0; this.q = 0;
      this.EN = 131072; this.el = new Float32Array(this.EN); this.er = new Float32Array(this.EN); this.et = 0; this.fl = 0; this.fr = 0; this.sh = new Float32Array(LN); this.ap = [new Float32Array(2048), new Float32Array(2048), new Float32Array(2048), new Float32Array(2048)]; this.dc = 0; this.idle = 1e9;
    }
    set(id) { const k = SPACES.find((s) => s.id === id); if (k && k !== this.nk) this.nk = k; }
    clear() { for (const d of this.d) d.fill(0); this.lp.fill(0); this.el.fill(0); this.er.fill(0); this.sh.fill(0); for (const a of this.ap) a.fill(0); this.fl = this.fr = this.dc = 0; this.et = 0; }
    run(inL, inR, L, R, n, bps) {                 // adds the space around in* to L and R
      const sr = this.sr; let on = 0; for (let i = 0; i < n; i += 4) on = Math.max(on, Math.abs(inL[i]), Math.abs(inR[i]));
      if (this.nk !== this.k) { this.fade -= n / (sr * 0.06); if (this.fade <= 0) { this.fade = 0; this.k = this.nk; this.clear(); } } else if (this.fade < 1) this.fade = Math.min(1, this.fade + n / (sr * 0.06));
      this.idle = on > 1e-5 ? 0 : this.idle + n; if (this.idle > sr * (this.k.dec * 1.5 + 12)) return;   // silent: rest
      const k = this.k, d = this.d, lp = this.lp, EM = this.EN - 1, sc = k.size * sr / 48000 * 2.1, len = this.len || (this.len = new Float64Array(8)), g = this.g8 || (this.g8 = new Float64Array(8));
      for (let j = 0; j < 8; j++) { len[j] = Math.min(LN - 80, TAPS[j] * sc); g[j] = Math.pow(10, -3 * len[j] / (k.dec * sr)); }
      const damp = 1 - k.damp * 0.75, dl = k.dl || 0, up = k.up || 0, fd = this.fade, tgt = dl ? clamp((k.tm / Math.max(0.5, bps)) * sr, 2000, this.EN - 100) : 2000; if (!this.et) this.et = tgt; let w = this.w;
      const AL = [142, 379, 107, 277];
      for (let i = 0; i < n; i++) {
        let xl = inL[i], xr = inR[i], ol = 0, or = 0;
        if (dl) {
          this.et += (tgt - this.et) * 0.00012; const p = w - this.et + this.EN * 2, a = Math.floor(p), f = p - a, l = this.el[a & EM] + (this.el[(a + 1) & EM] - this.el[a & EM]) * f, r = this.er[a & EM] + (this.er[(a + 1) & EM] - this.er[a & EM]) * f, c = 0.08 + k.tone * 0.6;
          this.fl += (l - this.fl) * c; this.fr += (r - this.fr) * c; const bl = soft(this.fl * k.fb), br = soft(this.fr * k.fb);
          if (k.pp) { this.el[w & EM] = (xl + xr) * 0.6 + br; this.er[w & EM] = bl; } else { this.el[w & EM] = xl + bl; this.er[w & EM] = xr + br; }
          ol = this.fl * dl; or = this.fr * dl; xl = xl * 0.8 + ol * 0.35; xr = xr * 0.8 + or * 0.35;
        }
        let m1 = xl, m2 = xr;                    // smear the input, then eight cross-mixed delay lines
        for (let a = 0; a < 4; a++) { const A = this.ap[a], o = (w - AL[a]) & 2047, z = A[o], x = a & 1 ? m2 : m1, y = z - 0.62 * x; A[w & 2047] = x + 0.62 * y; if (a & 1) m2 = y; else m1 = y; }
        if (up) { this.q += 1 / 3000; if (this.q >= 1) this.q--; const u = this.q, v = (u + 0.5) % 1, s = rdl(this.sh, w, (1 - u) * 3000 + 2) * (0.5 - 0.5 * sin1(u + 0.25)) + rdl(this.sh, w, (1 - v) * 3000 + 2) * (0.5 - 0.5 * sin1(v + 0.25)); this.dc += (s - this.dc) * 0.02; const hs = (s - this.dc) * up * 0.55; m1 += hs; m2 += hs; }
        this.p += 0.6 / sr; let sum = 0; const t = this.t8 || (this.t8 = new Float64Array(8)), mo = 9 * sin1(this.p);
        for (let j = 0; j < 8; j++) { const y = rdl(d[j], w, len[j] + (j < 2 ? mo * (j ? -1 : 1) + 10 : 0)); lp[j] += (y - lp[j]) * damp; t[j] = lp[j] * g[j]; sum += t[j]; }
        sum *= 0.25; for (let j = 0; j < 8; j++) d[j][w & LM] = soft((t[j] - sum) * 0.33) * 3.03 + (j & 1 ? m2 : m1) * 0.3;
        const rl = t[0] - t[2] + t[4] - t[6], rr = t[1] - t[3] + t[5] - t[7]; if (up) this.sh[w & LM] = (rl + rr) * 0.5;
        L[i] += (rl * k.rv + ol) * fd; R[i] += (rr * k.rv + or) * fd; w++;
      }
      if (w > 1 << 28) w &= EM; this.w = w; if (this.p > 1e4) this.p -= 1e4;
      if (!(Math.abs(this.d[0][(w - 1) & LM]) < 50)) this.clear();
    }
  }

  /* The guard: the last thing before the speakers. It cannot be switched off, only made gentler.
   *  1. anything that is not a number, or absurdly large, is thrown away
   *  2. a steep filter removes rumble below 30 Hz (which can overheat or bottom out a speaker) and any DC
   *  3. harsh treble (above about 3 kHz, where ears are most easily hurt) is turned down when it gets strong
   *  4. a slow leveller holds the average loudness under a target, so long loud passages settle down
   *  5. sound that begins after a silence eases in over half a second instead of startling
   *  6. a look-ahead limiter keeps every peak under a ceiling, before the wave gets there, so it does not distort
   *  7. the volume control comes after all that and can only turn down */
  const MODES = { standard: { ceil: db(-6), target: db(-18), hi: db(-25) }, gentle: { ceil: db(-14), target: db(-28), hi: db(-36) } };
  class Guard {
    constructor(sr) {
      this.sr = sr; this.mode = MODES.standard; this.vol = 0; this.volTo = 0.5; this.hp = [new SVF(), new SVF(), new SVF(), new SVF()]; this.lo = [0, 0, 0, 0]; this.LA = Math.round(sr * 0.003); this.bl = new Float32Array(1024); this.br = new Float32Array(1024); this.pk = new Float32Array(1024);
      this.w = 0; this.eh = 0; this.gh = 1; this.ms = 0; this.lv = 1; this.g = 1; this.held = 1; this.quiet = 1e9; this.ease = 0; this.mono = false; this.small = false; this.bal = 0; this.bad = 0; this.act = 0; this.peak = 0; this.kl = 0;
    }
    set(o) { if (o.mode && MODES[o.mode]) this.mode = MODES[o.mode]; if (o.volume !== undefined) this.volTo = clamp(o.volume, 0, 1) ** 2; if (o.small !== undefined) this.small = !!o.small; if (o.mono !== undefined) this.mono = !!o.mono; if (o.balance !== undefined) this.bal = clamp(o.balance, -1, 1); }
    run(L, R, n) {
      const sr = this.sr, M = this.mode, LA = this.LA, lo = this.lo, hf = this.small ? 105 : 30; for (let c = 0; c < 4; c++) this.hp[c].set(hf, c < 2 ? 0.54 : 1.31, sr);
      const c3 = 1 - Math.exp(-2 * Math.PI * 3000 / sr), ah = 1 - Math.exp(-1 / (sr * 0.0015)), rh = 1 - Math.exp(-1 / (sr * 0.15)), cm = 1 - Math.exp(-1 / (sr * 0.35)), la = 1 - Math.exp(-n / (sr * 0.12)), lr = 1 - Math.exp(-n / (sr * 1.6)), rel = 1 - Math.exp(-1 / (sr * 0.09)), att = 1 - Math.exp(-5 / LA), vs = 1 - Math.exp(-1 / (sr * 0.03)); let w = this.w, pk = 0;
      const lt = Math.min(1, M.target / Math.sqrt(this.ms + 1e-12)); this.lv += (lt - this.lv) * (lt < this.lv ? la : lr); const lvl = this.lv;
      for (let i = 0; i < n; i++) {
        let l = L[i], r = R[i]; if (!(l > -64 && l < 64)) { l = 0; this.bad++; } if (!(r > -64 && r < 64)) { r = 0; this.bad++; }
        l = this.hp[2].hp(this.hp[0].hp(l)); r = this.hp[3].hp(this.hp[1].hp(r));
        lo[0] += (l - lo[0]) * c3; lo[1] += (r - lo[1]) * c3; const hl = l - lo[0], hr = r - lo[1], ha = Math.max(Math.abs(hl), Math.abs(hr)) * lvl; this.eh += (ha - this.eh) * (ha > this.eh ? ah : rh);
        const th = M.hi * 2.2, gh = this.eh > th ? Math.pow(this.eh / th, -0.9) : 1; this.gh = gh; l = lo[0] + hl * gh; r = lo[1] + hr * gh;
        const kk = l * l + r * r + 3.6 * gh * gh * (hl * hl + hr * hr); this.ms += (kk * 0.5 - this.ms) * cm;   // treble counts for more, as it does to the ear
        if (kk < 1e-7) { if (this.quiet < 1e9) this.quiet++; } else { if (this.quiet > sr * 4) this.ease = 0; this.quiet = 0; } if (this.ease < 1) this.ease = Math.min(1, this.ease + 1 / (sr * 0.5)); const es = 0.45 + 0.55 * this.ease;
        l *= lvl * es; r *= lvl * es;
        if (this.mono) l = r = (l + r) * 0.5;
        const bi = w & 1023, a = Math.max(Math.abs(l), Math.abs(r)); this.bl[bi] = l; this.br[bi] = r; this.pk[bi] = a;
        const need = a > M.ceil ? M.ceil / a : 1;  // hold the lowest gain wanted by any peak that is still on its way
        if (need <= this.held) { this.held = need; this.hs = w; } else if (w - this.hs >= LA) { let mx = 0, at = w; for (let j = 0; j < LA; j++) { const v = this.pk[(w - j) & 1023]; if (v > mx) { mx = v; at = w - j; } } this.held = mx > M.ceil ? M.ceil / mx : 1; this.hs = mx > M.ceil ? at : w; }
        this.g += (this.held - this.g) * (this.held < this.g ? att : rel);
        const o = (w - LA + 1) & 1023; this.vol += (this.volTo - this.vol) * vs; w++;
        l = clamp(this.bl[o] * this.g, -M.ceil, M.ceil) * this.vol; r = clamp(this.br[o] * this.g, -M.ceil, M.ceil) * this.vol;   // (the clamp is only a belt on top of the braces)
        if (this.bal > 0) l *= 1 - this.bal; else r *= 1 + this.bal;
        L[i] = l; R[i] = r; pk = Math.max(pk, Math.abs(l), Math.abs(r));
      }
      if (w > 1 << 28) { const sh = (w >> 10) << 10; w -= sh; this.hs -= sh; } this.w = w; this.peak = Math.max(this.peak, pk); this.act = Math.max(this.act, 1 - this.g * this.gh * lvl);
    }
  }
  Object.assign(AS, { FX, SPACES, Insert, Space, Guard, GUARD: MODES });
})();
