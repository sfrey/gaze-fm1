/* All Synth: what the audio side tells the page, thirty times a second: levels, the wave to draw, the beat, and any news. */
(() => {
  'use strict';
  const AS = globalThis.AS;
  AS.report = (s, scope, at) => {
    const w = new Float32Array(256), g = s.guard; let j = at; for (let k = 0; k < 256; k++) { if (scope[(at + k) & 511] <= 0 && scope[(at + k + 1) & 511] > 0) { j = at + k; break; } } for (let i = 0; i < 256; i++) w[i] = scope[(j + i) & 511];
    const m = { t: 'state', wave: w, peak: g.peak, act: g.act, beat: s.beat, barAt: s.barAt, playing: s.playing, bpm: s.bpm, levels: s.parts.map((p) => p.lv), voices: s.count(), max: s.max, load: s.load || 0, news: s.out, rec: !!s.rec, loopPos: s.loopLen ? (((s.loopPos() % s.loopLen) + s.loopLen) % s.loopLen) / s.loopLen : 0 };
    s.out = []; g.peak = 0; g.act = 0; return m;
  };
})();
