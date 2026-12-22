/* All Synth: the gain that brings any patch to the same loudness, read from the measured table in levels.js */
(() => {
  'use strict';
  const AS = globalThis.AS;
  AS.trim = (p) => {
    const t = AS.TRIM && AS.TRIM[`${p.e}.${p.k}`]; if (!t) return AS.db(p.level || 0);
    const y = AS.clamp((p.tone - 0.25) / 0.35, 0, 2), j = Math.min(1, y | 0);
    return AS.db(AS.lerp(AS.tab(t[j], p.shape), AS.tab(t[j + 1], p.shape), y - j) + (p.level || 0));
  };
})();
