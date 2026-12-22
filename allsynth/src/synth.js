/* All Synth: the instrument. Parts (a sound with its own effect), a pool of voices, the arpeggiator, the looper, the song
 * player and the guard. Everything here is sample-timed and free of the page, so it can run anywhere. */
(() => {
  'use strict';
  const AS = globalThis.AS;
  const { BLOCK, sin1, clamp, lerp, xlerp, mtof, Rand, SVF, State, Insert, Space, Guard } = AS;

  /* A patch: everything about one sound. Six macros (0..1) that mean the same everywhere, then a few finer settings. */
  const PATCH = {
    name: 'Untitled', e: 'analog', k: 0, shape: 0.5, tone: 0.6, move: 0.2, length: 0.5, amount: 0.3, space: 0.3,
    fx: 'none', sp: 'hall', mv: 'vibrato', rate: 0.5, attack: 0.5, release: 0.5, edge: 0.15, thick: 0, bite: 0.3, glide: 0, octave: 0, filter: 'low', level: 0,
  };
  const MOVES = [
    { id: 'vibrato', name: 'Vibrato', what: 'the pitch wavers' }, { id: 'tremolo', name: 'Pulse', what: 'the loudness pulses' }, { id: 'sweep', name: 'Sweep', what: 'the tone opens and closes' },
    { id: 'morph', name: 'Morph', what: 'the shape keeps changing' }, { id: 'drift', name: 'Drift', what: 'pitch, tone and shape wander slowly, like an old machine' }, { id: 'steps', name: 'Random steps', what: 'the tone jumps in rhythm' }];
  const FILTERS = [{ id: 'low', name: 'Low-pass', what: 'darker as Tone goes down' }, { id: 'band', name: 'Band-pass', what: 'thin and focused, like a telephone' }, { id: 'high', name: 'High-pass', what: 'removes the bottom' }];
  const patch = (p) => { const o = Object.assign({}, PATCH, p); for (const k of ['shape', 'tone', 'move', 'length', 'amount', 'space', 'rate', 'attack', 'release', 'edge', 'thick', 'bite', 'glide']) o[k] = clamp(+o[k] || 0, 0, 1); o.octave = clamp(Math.round(+o.octave || 0), -2, 2); if (!AS.engineBy(o.e)) o.e = 'analog'; const en = AS.engineBy(o.e); o.k = clamp(o.k | 0, 0, en.kinds.length - 1); return o; };

  // Length sets the whole loudness curve: attack, fall, the level it holds, and the release, all in seconds
  function curve(p, en) {
    const L = p.length, am = Math.pow(12, (p.attack - 0.5) * 2), rm = Math.pow(8, (p.release - 0.5) * 2);
    let a = L < 0.6 ? xlerp(0.002, 0.012, L / 0.6) : xlerp(0.012, 1.5, (L - 0.6) / 0.4), d = xlerp(0.09, 3, L), s = L < 0.25 ? 0 : clamp((L - 0.25) * 1.9, 0, 0.9), r = L < 0.5 ? xlerp(0.06, 0.22, L * 2) : xlerp(0.22, 3.2, (L - 0.5) * 2);
    if (en.nat) { a = L < 0.85 ? 0.001 : xlerp(0.001, 0.4, (L - 0.85) / 0.15); s = 1; r = en.drum ? 4 : xlerp(0.06, 1.6, L); }
    return { a: clamp(a * am, 0.0015, 6), d, s, r: clamp(r * (en.drum ? 1 : rm), 0.02, 9) };
  }

  class Voice {
    constructor() { this.on = false; this.A = new State(); this.B = new State(); this.fl = new SVF(); this.fr = new SVF(); this.r = new Rand(9); this.reset(); }
    reset() { this.part = null; this.note = 60; this.id = 0; this.held = false; this.age = 0; this.env = 0; this.stage = 0; this.f = 0; this.tf = 0; this.vel = 1; this.off = Infinity; this.kill = 0; this.cut = 0; this.fe = 1; this.lp = 0; this.sh = 0; this.step = 0; this.dl = this.dr = 0; this.xl = this.xr = 0; this.quiet = 0; this.dr1 = 0; this.dr2 = 0; this.en = null; this.pan = 0; this.k = 0; this.two = false; }
  }
  class Part {
    constructor(sr, id) { this.id = id; this.p = patch({}); this.en = AS.engineBy(this.p.e); this.m = { shape: 0.5, tone: 0.6, move: 0.2 }; this.ins = new Insert(sr); this.L = new Float32Array(BLOCK); this.R = new Float32Array(BLOCK); this.gain = 1; this.g = 1; this.pan = 0; this.mute = false; this.bend = 0; this.bendTo = 0; this.press = 0; this.last = 0; this.active = 0; this.env = curve(this.p, this.en); this.lv = 0; this.trim = 1; this.solo = 1; this.hot = 0; }
    set(p, jump) { this.p = patch(p); this.en = AS.engineBy(this.p.e); this.ins.set(this.p.fx); this.env = curve(this.p, this.en); this.trim = AS.trim ? AS.trim(this.p) : 1; if (jump) { this.m.shape = this.p.shape; this.m.tone = this.p.tone; this.m.move = this.p.move; } }
  }

  const LIVE = 0, LAYER = 1, LOOP = 2, LOOPS = 4, SONG = 6, SONGS = 8, PADS = SONG + SONGS, PARTS = PADS + 1;
  class Synth {
    constructor(sr) {
      AS.prepare(sr); this.sr = sr; this.parts = Array.from({ length: PARTS }, (_, i) => new Part(sr, i)); this.pool = Array.from({ length: 40 }, () => new Voice()); this.max = 24; this.nid = 1;
      this.live = new Space(sr); this.hall = new Space(sr); this.sl = [0, 1, 2, 3].map(() => new Float32Array(BLOCK)); this.guard = new Guard(sr); this.tl = new Float32Array(BLOCK); this.tr = new Float32Array(BLOCK); this.xr = new Float32Array(BLOCK); this.tl2 = new Float32Array(BLOCK); this.xr2 = new Float32Array(BLOCK); this.q = { sh: 0, co: 0, len: 0, mv: 0, k: 0, sr, vel: 1, note: 60 };
      this.time = 0; this.bpm = 100; this.beat = 0; this.song = null; this.playing = false; this.ev = []; this.ei = 0; this.barAt = 0; this.bar = 0; this.barLen = 4; this.fade = 1; this.fadeTo = 1; this.next = null; this.info = null; this.songVol = 1; this.mutes = new Array(SONGS).fill(false); this.vols = new Array(SONGS).fill(1); this.ended = false; this.marks = [];
      this.arp = { mode: 'off', rate: 4, held: [], i: 0, next: 0, dir: 1, id: 0 }; this.hold = false; this.holding = new Map(); this.layerMix = 0; this.loops = Array.from({ length: LOOPS }, () => ({ ev: [], on: false, bus: 'live' })); this.rec = null; this.loopLen = 0; this.loopAt = 0; this.metro = false; this.clickAt = 0; this.out = []; this.sus = false;
      this.parts[LIVE].set({}, true); this.parts[LAYER].set({}, true); this.parts[PADS].set(AS.sound ? AS.sound('punchy-drum-machine') : { e: 'drums' }, true);
    }

    /* ---- notes */
    alloc() {
      let n = 0, best = null, bs = Infinity, free = null;
      for (const v of this.pool) { if (!v.on) { free = free || v; continue; } if (v.kill) continue; n++; const s = v.env * (v.held ? 4 : 1) * (v.part.id < SONG ? 8 : 1) + (v.age < 2000 ? 5 : 0); if (s < bs) { bs = s; best = v; } }
      if (n >= this.max && best) best.kill = 1;  // the least noticed voice fades out in a few milliseconds
      if (!free) { free = this.pool.reduce((a, b) => (a.env < b.env ? a : b)); }
      return free;
    }
    start(pi, note, vel, off) {                  // -> the voice's number
      const P = this.parts[pi], p = P.p, en = P.en; const f = clamp(mtof(note + (en.drum ? 0 : p.octave * 12)), 24, 4600);
      const v = this.alloc(); v.reset(); v.on = true; v.part = P; v.en = en; v.note = note; v.held = true; v.id = this.nid++; v.vel = clamp(vel, 0.02, 1); v.off = off; v.tf = f; v.f = p.glide > 0.02 && P.last ? P.last : f; P.last = f; v.lp = v.r.next(); v.dr1 = v.r.bi(); v.fl.clear(); v.fr.clear(); v.pan = en.drum ? clamp(((note * 7) % 11 - 5) / 14, -0.4, 0.4) * (note > 38 ? 1 : 0) : 0;
      const q = this.q; q.sh = clamp(P.m.shape, 0, 1); q.co = P.m.tone; q.len = p.length; q.mv = P.m.move; q.k = p.k; q.vel = v.vel; q.note = note; v.A.clear(); en.start(v.A, f, q); v.k = p.k; v.two = !!en.dup && p.thick > 0.03; if (v.two) { v.B.clear(); en.start(v.B, f, q); }
      if (en.drum && (note === 42 || note === 44)) for (const o of this.pool) if (o.on && o !== v && o.part === P && o.note === 46) o.kill = 1;   // a closed hat stops an open one
      return v.id;
    }
    release(id) { for (const v of this.pool) if (v.on && v.id === id) v.held = false; }
    noteOn(note, vel = 0.8, tag = note) {        // the player's own notes; tag tells two sources of one pitch apart
      note = clamp(+note || 0, 12, 120); if (this.arp.mode !== 'off' && !this.parts[LIVE].en.drum) { if (!this.arp.held.length) { this.arp.i = 0; this.arp.dir = 1; this.arp.next = this.playing ? Math.ceil(this.beat * this.arp.rate - 0.12) / this.arp.rate : this.beat; } if (!this.arp.held.some((h) => h.tag === tag)) this.arp.held.push({ note, vel, tag }); else if (this.hold) this.arp.held = this.arp.held.filter((h) => h.tag !== tag); return; }
      if (this.hold && this.holding.has(tag)) { const o = this.holding.get(tag); this.holding.delete(tag); this.stop(o); return; }
      this.noteOff(tag, true); this.holding.set(tag, this.fire(note, vel));
    }
    fire(note, vel) {
      const ids = [], m = this.layerMix; ids.push(this.start(LIVE, note, vel * (m > 0.5 ? lerp(1, 0.25, (m - 0.5) * 2) : 1), Infinity)); if (m > 0.01) ids.push(this.start(LAYER, note, vel * Math.min(1, m * 2), Infinity));
      if (this.rec) ids.rec = this.recNote(note, vel); return ids;
    }
    stop(ids) { for (const i of ids) this.release(i); if (ids.rec) ids.rec.d = Math.max(0.05, this.loopPos() - ids.rec.t + (this.loopPos() < ids.rec.t ? this.loopLen || 0 : 0)); }
    noteOff(tag, force) {
      const a = this.arp; if (!this.hold || force) a.held = a.held.filter((h) => h.tag !== tag);
      if ((this.hold || this.sus) && !force) return; const o = this.holding.get(tag); if (o) { this.holding.delete(tag); this.stop(o); }
    }
    letGo() { for (const o of this.holding.values()) this.stop(o); this.holding.clear(); this.arp.held = []; }
    panic() { this.letGo(); for (const v of this.pool) v.kill = 1; this.stopSong(true); this.loops.forEach((l) => { l.on = false; }); this.rec = null; this.live.clear(); this.hall.clear(); for (const p of this.parts) p.ins.clear(); }

    /* ---- the looper: remembers notes, not audio, so each layer keeps its own sound */
    loopPos() { return this.beat - this.loopAt; }
    recNote(note, vel) { const e = { t: this.loopPos(), n: note, v: vel, d: 0.25, fresh: true }; if (this.loopLen) e.t %= this.loopLen; this.rec.ev.push(e); return e; }
    loopStart(li) { const P = this.parts[LOOP + li]; P.set(this.parts[LIVE].p, true); this.rec = { li, ev: [] }; if (!this.loopLen) this.loopAt = this.beat; }
    loopStop() {
      const r = this.rec; if (!r) return false; this.rec = null; if (!r.ev.length) return false;
      if (!this.loopLen) { const raw = this.loopPos(); this.loopLen = Math.max(4, Math.round(raw / 4) * 4); if (this.loopLen > 64) this.loopLen = 64; for (const e of r.ev) e.t %= this.loopLen; }
      r.ev.sort((a, b) => a.t - b.t); this.loops[r.li] = { ev: r.ev, on: true }; return true;
    }
    loopClear() { this.rec = null; this.loopLen = 0; this.loops = this.loops.map(() => ({ ev: [], on: false })); for (const v of this.pool) if (v.on && v.part.id >= LOOP && v.part.id < SONG) v.held = false; }

    /* ---- songs: a song object makes one bar at a time (see music.js) */
    startSong(song) { if (this.playing && this.song) { this.next = song; this.later = []; this.fadeTo = 0; return; } this.begin(song); }
    begin(song) {
      for (const v of this.pool) if (v.on && v.part.id >= SONG && v.part.id < PADS) v.kill = 1;
      this.song = song; this.next = null; this.playing = true; this.ended = false; this.fade = 1; this.fadeTo = 1; this.bar = 0; this.ev = []; this.ei = 0; this.barLen = 0; this.bpm = song.bpm; this.barAt = Math.ceil(this.beat + 0.05); this.beat = this.barAt - 0.12 * song.bpm / 60; this.mutes.fill(false); this.vols.fill(1); this.hall.set(song.space || 'hall'); this.info = null; this.marks = [];
      song.parts.forEach((s, i) => { const P = this.parts[SONG + i]; P.set(s.patch, true); P.pan = s.pan || 0; P.gain = s.vol === undefined ? 1 : s.vol; P.g = P.gain; P.sendK = s.sp === undefined ? 1 : s.sp; P.bend = P.bendTo = 0; P.last = 0; });
      const late = this.later || []; this.later = []; for (const m of late) this.msg(m);   // changes made while the last song was still fading
    }
    stopSong(now) { if (!this.playing) return; if (now) { this.playing = false; this.song = null; this.next = null; for (const v of this.pool) if (v.on && v.part.id >= SONG && v.part.id < PADS) v.held = false; } else { this.next = null; this.fadeTo = 0; } }
    sequence(n) {
      const step = n / this.sr * this.bpm / 60;
      if (this.playing) {
        const s = this.song;
        while (this.playing && this.beat + step >= this.barAt + this.barLen && this.ei >= this.ev.length) {
          this.barAt += this.barLen; const b = s.bar(this.bar++);
          if (!b) { this.playing = false; this.ended = true; this.out.push({ t: 'ended' }); break; }
          this.ev = b.ev.sort((x, y) => x.t - y.t); this.ei = 0; this.barLen = b.len; if (b.bpm) this.bpm = b.bpm; this.marks.push({ at: this.barAt, info: { chord: b.chord || '', section: b.section || '', bar: this.bar, root: b.root, scale: b.scale, note: b.note || '', bpm: this.bpm } });
        }
        while (this.ei < this.ev.length && this.barAt + this.ev[this.ei].t <= this.beat + step) {
          const e = this.ev[this.ei++], pi = SONG + e.p; if (e.patch) { this.parts[pi].set(e.patch, true); continue; }
          if (!this.mutes[e.p]) { this.start(pi, e.n, e.v, this.barAt + e.t + e.d); this.parts[pi].hot = 1; }
        }
        while (this.marks.length && this.marks[0].at <= this.beat + step) { this.info = this.marks.shift().info; this.out.push({ t: 'bar', info: this.info }); }
      }
      const a = this.arp;                        // the player's arpeggio
      if (a.held.length && a.mode !== 'off') {
        if (a.next <= this.beat + step) {
          const h = a.mode === 'order' ? a.held.slice() : a.held.slice().sort((x, y) => x.note - y.note); let list = h.concat(h.map((x) => ({ note: x.note + 12, vel: x.vel }))); if (a.mode === 'order') list = h; const M = list.length; let i;
          if (a.mode === 'up' || a.mode === 'order') i = a.i++ % M; else if (a.mode === 'down') i = M - 1 - (a.i++ % M); else if (a.mode === 'updown') { const c = Math.max(1, 2 * M - 2), x = a.i++ % c; i = x < M ? x : c - x; } else i = (a.i++, Math.floor(this.pool[0].r.next() * M));
          const hit = a.mode === 'chord' ? h : [list[i]]; for (const x of hit) { const ids = this.fire(clamp(x.note, 12, 115), x.vel); if (ids.rec) ids.rec.d = 0.7 / a.rate; for (const v of this.pool) if (v.on && ids.includes(v.id)) v.off = this.beat + 0.7 / a.rate; }
          a.next = Math.max(a.next + 1 / a.rate, this.beat + 0.01);
        }
      }
      if (this.loopLen) for (let li = 0; li < LOOPS; li++) { const l = this.loops[li]; if (!l.on) continue; const x = ((this.loopPos() % this.loopLen) + this.loopLen) % this.loopLen, y = x + step; for (const e of l.ev) { if ((e.t >= x && e.t < y) || (y > this.loopLen && e.t < y - this.loopLen)) this.start(e.pad ? PADS : LOOP + li, e.n, e.v, this.beat + e.d); } }
      if (this.metro && Math.floor(this.beat + step) > Math.floor(this.beat) && this.rec) this.clickAt = 1;
      this.beat += step;
      for (const v of this.pool) if (v.on && v.held && v.off <= this.beat) v.held = false;
    }

    /* ---- sound */
    voice(v, n) {
      const P = v.part, p = P.p, en = v.en, sr = this.sr, q = this.q, tl = this.tl, tr = this.xr, env = P.env, dt = n / sr, m = P.m; tl.fill(0, 0, n);
      const rate = p.mv === 'drift' ? xlerp(0.05, 0.9, p.rate) : xlerp(0.12, 11, p.rate), mv = m.move, sync = p.mv === 'steps';
      v.lp += rate * dt; if (v.lp >= 1) { v.lp--; v.dr2 = v.dr1; v.dr1 = v.r.bi(); } let lfo = sin1(v.lp), pitch = P.bend, tone = clamp(m.tone + P.press * 0.4, 0, 1), sh = m.shape, gain = 1; const late = clamp(v.age / sr / 0.5, 0, 1);
      if (p.mv === 'vibrato') pitch += lfo * mv * mv * 0.9 * late; else if (p.mv === 'tremolo') gain = 1 - mv * 0.8 * (0.5 - 0.5 * lfo); else if (p.mv === 'sweep') tone = clamp(tone + lfo * mv * 0.4, 0, 1); else if (p.mv === 'morph') sh = clamp(sh + lfo * mv * 0.5, 0, 1); else if (p.mv === 'drift') { const u = v.lp * v.lp * (3 - 2 * v.lp); lfo = v.dr2 + (v.dr1 - v.dr2) * u; pitch += lfo * mv * 0.22; tone = clamp(tone + lfo * mv * 0.22, 0, 1); sh = clamp(sh - lfo * mv * 0.25, 0, 1); } else if (sync) { const st = Math.floor(this.beat * 4); if (st !== v.step) { v.step = st; v.dr1 = v.r.bi(); } tone = clamp(tone + v.dr1 * mv * 0.5, 0, 1); }
      if (v.f !== v.tf) { const k = 1 - Math.exp(-dt / (0.004 + p.glide * p.glide * 0.35)); v.f *= Math.pow(v.tf / v.f, k); if (Math.abs(v.f / v.tf - 1) < 1e-4) v.f = v.tf; }
      const f = clamp(v.f * Math.pow(2, pitch / 12), 20, 5000); q.sh = sh; q.co = tone; q.len = p.length; q.mv = mv; q.k = p.k; q.vel = v.vel; q.note = v.note; let st;
      if (en !== P.en) q.k = v.k;                 // (the sound was changed while this note rang: it finishes as it began)
      if (v.two) {                               // two copies, a little apart in pitch and place
        const dtn = Math.pow(2, p.thick * p.thick * 0.28 / 12), a = this.tl2, b = this.xr2; a.fill(0, 0, n); b.fill(0, 0, n); en.render(v.A, f * dtn, n, q, a, b); b.fill(0, 0, n); tr.fill(0, 0, n); en.render(v.B, f / dtn, n, q, b, tr); const x = 0.72, w = 0.72 * (1 - 0.75 * p.thick); for (let i = 0; i < n; i++) { tl[i] = a[i] * x + b[i] * w; tr[i] = b[i] * x + a[i] * w; } st = true;
      } else { tr.fill(0, 0, n); st = en.render(v.A, f, n, q, tl, tr); }
      let sum = 0; for (let i = 0; i < n; i++) sum += tl[i] + tr[i]; if (!(sum > -1e4 && sum < 1e4)) { v.on = false; v.A.clear(); v.B.clear(); return; }   // a voice that has run away is dropped, not heard
      v.fe *= Math.exp(-dt / xlerp(0.05, 1.1, p.length)); const kt = Math.pow(f / 261.63, 0.45); let cut;    // the filter: Tone, the note, how hard, and a quick opening at the start (Bite)
      if (p.filter === 'high') cut = xlerp(30, 3200, 1 - tone) * kt; else if (en.drum) cut = xlerp(900, 20000, tone); else cut = xlerp(p.filter === 'band' ? 160 : 110, p.filter === 'band' ? 5200 : 17000, tone) * kt * Math.pow(2, p.bite * 3.6 * v.fe * (0.4 + 0.6 * v.vel) + (v.vel - 0.7) * 1.1);
      cut = clamp(cut, 40, 17500); if (!v.cut) v.cut = cut; const c0 = v.cut; v.cut += (cut - c0) * 0.6; const Q = p.filter === 'band' ? 0.9 + p.edge * 5 : 0.6 + p.edge * p.edge * 11, comp = 1 / (1 + p.edge * p.edge * 1.1), F = v.fl, G = v.fr, ty = p.filter; F.set(v.cut, Q, sr); G.set(v.cut, Q, sr);
      const L = P.L, R = P.R, vg = P.trim * gain * (0.3 + 0.7 * v.vel) * comp * (ty === 'band' ? 1.7 : 1); let e = v.env, s = v.stage, pk = 0; const ai = 1 / (env.a * sr), dk = 1 - Math.exp(-1 / (env.d * 0.4 * sr)), rk = 1 - Math.exp(-1 / (env.r * 0.22 * sr)), kd = 1 / (0.006 * sr), pl = Math.min(1, 1 - v.pan), pr = Math.min(1, 1 + v.pan);
      for (let i = 0; i < n; i++) {
        if (v.kill) { v.kill -= kd; if (v.kill <= 0) { v.on = false; break; } }
        if (v.held || (en.drum && s < 1)) { if (s === 0) { e += ai; if (e >= 1) { e = 1; s = 1; } } else e += (env.s - e) * dk; } else { s = 2; e -= e * rk; }
        let l = tl[i]; const dl = l - v.xl + 0.9985 * v.dl; v.xl = l; v.dl = dl; l = ty === 'low' ? F.lp(dl) : ty === 'band' ? F.bp(dl) : F.hp(dl); const g = e * vg * (v.kill ? v.kill : 1); let r = l;
        if (st) { r = tr[i]; const dr = r - v.xr + 0.9985 * v.dr; v.xr = r; v.dr = dr; r = ty === 'low' ? G.lp(dr) : ty === 'band' ? G.bp(dr) : G.hp(dr); }
        L[i] += l * g * pl; R[i] += r * g * pr; pk = Math.max(pk, Math.abs(l) * e);
      }
      v.env = e; v.stage = s; v.age += n; v.quiet = pk < 2e-4 ? v.quiet + n : 0; if ((v.quiet > sr * 0.12 && (en.nat || !v.held) && v.age > sr * 0.1) || (s === 2 && e < 2e-4)) v.on = false;
      P.active++;
    }
    render(outL, outR, n) {                      // n up to BLOCK samples
      const sr = this.sr; this.sequence(n); const [al, ar, bl, br] = this.sl; for (const b of this.sl) b.fill(0, 0, n); outL.fill(0, 0, n); outR.fill(0, 0, n); const bps = this.bpm / 60, sm = 1 - Math.exp(-n / (sr * 0.03));
      if (this.fade !== this.fadeTo) { this.fade += Math.sign(this.fadeTo - this.fade) * n / (sr * (this.next ? 0.5 : 1.4)); if (this.fade <= 0) { this.fade = 0; this.fadeTo = 1; const nx = this.next; if (nx) this.begin(nx); else { this.stopSong(true); this.fade = 1; this.out.push({ t: 'stopped' }); } } if (this.fade > 1) this.fade = 1; }
      for (const P of this.parts) { P.L.fill(0, 0, n); P.R.fill(0, 0, n); P.active = 0; const m = P.m, p = P.p; m.shape += (p.shape - m.shape) * sm; m.tone += (p.tone - m.tone) * sm; m.move += (p.move - m.move) * sm; P.bend += (P.bendTo - P.bend) * sm; P.hot *= 0.985; }
      for (const v of this.pool) if (v.on) this.voice(v, n);
      for (const P of this.parts) {
        const i = P.id; P.idle = P.active ? 0 : (P.idle || 0) + n; if (P.idle > sr * 2) { P.lv *= 0.9; continue; }
        P.ins.run(P.L, P.R, n, P.p.amount, this.beat, bps); if (!(Math.abs(P.L[n - 1]) + Math.abs(P.R[n - 1]) < 1e3)) { P.ins.clear(); P.L.fill(0); P.R.fill(0); } const song = i >= SONG && i < PADS, to = song ? P.gain * this.vols[i - SONG] * (this.mutes[i - SONG] ? 0 : 1) * this.songVol * this.fade : i >= LOOP ? 0.8 : 1, g0 = P.g; P.g += (to - g0) * sm; const pl = Math.min(1, 1 - P.pan), pr = Math.min(1, 1 + P.pan), sd = P.p.space * P.p.space * 1.3 * (song ? P.sendK : 1), dry = 1 - P.p.space * 0.35, SL = song ? bl : al, SR = song ? br : ar; let pk = 0;
        for (let k = 0; k < n; k++) { const g = g0 + (P.g - g0) * (k + 1) / n, l = P.L[k] * g * pl, r = P.R[k] * g * pr; outL[k] += l * dry; outR[k] += r * dry; SL[k] += l * sd; SR[k] += r * sd; pk = Math.max(pk, Math.abs(l), Math.abs(r)); } P.lv = Math.max(pk, P.lv * 0.94);
      }
      this.live.run(al, ar, outL, outR, n, bps); this.hall.run(bl, br, outL, outR, n, bps); if (this.clickAt) { this.click = 1; this.clickAt = 0; } if (this.click > 0.001) for (let k = 0; k < n; k++) { outL[k] += sin1(k * 0.021) * 0.06 * this.click; outR[k] += sin1(k * 0.021) * 0.06 * this.click; this.click *= 0.997; }
      this.guard.run(outL, outR, n); this.time += n;
    }
    count() { let n = 0; for (const v of this.pool) if (v.on) n++; return n; }

    /* ---- messages from the page (the same whether they cross to an AudioWorklet or not) */
    msg(m) {
      const L = this.parts[LIVE];
      switch (m.t) {
        case 'on': this.noteOn(m.n, m.v, m.tag); break; case 'off': this.noteOff(m.tag === undefined ? m.n : m.tag); break; case 'let': this.letGo(); break; case 'panic': this.panic(); break;
        case 'patch': { const en = L.en; L.set(m.p); if (L.en !== en) { L.m.shape = L.p.shape; for (const v of this.pool) if (v.on && v.part === L) v.held = false; } this.live.set(L.p.sp); break; }
        case 'layer': if (m.p) this.parts[LAYER].set(m.p); this.layerMix = clamp(m.mix || 0, 0, 1); break;
        case 'pad': this.start(PADS, m.n, m.v, this.beat + 0.2); if (this.rec) { const e = this.recNote(m.n, m.v); e.pad = true; e.d = 0.2; } break; case 'kit': this.parts[PADS].set(m.p, true); break;
        case 'bend': L.bendTo = this.parts[LAYER].bendTo = clamp(m.v, -24, 24); break; case 'press': L.press = clamp(m.v, -1, 1); break;
        case 'hold': this.hold = !!m.on; if (!m.on) this.letGo(); break; case 'sustain': this.sus = !!m.on; if (!m.on) for (const [k, o] of [...this.holding]) { this.stop(o); this.holding.delete(k); } break;
        case 'arp': this.arp.mode = m.mode; if (m.rate) this.arp.rate = m.rate; this.arp.held = []; this.letGo(); break;
        case 'song': this.startSong(AS.makeSong(m.s)); break; case 'stop': this.stopSong(false); break; case 'tweak': if (this.song && this.song.tweak) this.song.tweak(m.s); if (m.s.bpm && this.song) { this.bpm = m.s.bpm; } break;
        case 'mix': if (this.next) { this.later.push(m); break; } if (m.vol !== undefined) this.vols[m.p] = clamp(m.vol, 0, 1.5); if (m.mute !== undefined) this.mutes[m.p] = !!m.mute; break; case 'songvol': this.songVol = clamp(m.v, 0, 1); break; case 'bpm': if (!this.playing) this.bpm = clamp(m.v, 30, 240); break;
        case 'swap': if (this.next) { this.later.push(m); break; } if (this.playing && this.song.parts[m.p]) { this.song.parts[m.p].patch = m.patch; this.song.parts[m.p].name = m.patch.name; this.parts[SONG + m.p].set(m.patch, true); } break;
        case 'guard': this.guard.set(m); break; case 'user': AS.user = m.data; AS.userRoot = m.root || 261.63; break;
        case 'rec': { if (this.rec) { const ok = this.loopStop(); this.out.push({ t: 'loop', state: this.loopState(), ok }); } else { const li = this.loops.findIndex((l) => !l.on); if (li >= 0) this.loopStart(li); this.out.push({ t: 'loop', state: this.loopState(), ok: li >= 0 }); } break; }
        case 'unloop': this.loopClear(); this.out.push({ t: 'loop', state: this.loopState(), ok: true }); break; case 'metro': this.metro = !!m.on; break; case 'max': this.max = clamp(m.v, 6, 32); break;
        default:
      }
    }
    loopState() { return { rec: !!this.rec, layers: this.loops.filter((l) => l.on).length, max: LOOPS, beats: this.loopLen }; }
  }
  Object.assign(AS, { Synth, patch, PATCH, MOVES, FILTERS, SONG, SONGS, PADS, curve });
})();
