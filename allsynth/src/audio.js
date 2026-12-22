/* All Synth: the wire between the page and the sound. Normally the instrument runs on the audio thread (AudioWorklet); where a browser
 * has none, the same code runs on the page instead. Messages are the same either way. */
(() => {
  'use strict';
  const AS = globalThis.AS;
  const FILES = ['dsp', 'engines', 'effects', 'synth', 'presets', 'levels', 'levels-fn', 'music', 'pieces', 'report', 'worklet'];
  const A = AS.audio = { ctx: null, on: () => {}, sync: () => {}, ready: false, wait: [], node: null, local: null, failed: false };
  async function make() {
    const AC = window.AudioContext || window.webkitAudioContext; if (!AC) { A.failed = true; return; }
    try { if (navigator.audioSession) navigator.audioSession.type = 'playback'; } catch (e) { /* an iPhone with its ringer off would stay silent */ }
    try { A.ctx = new AC({ latencyHint: 'interactive', sampleRate: 48000 }); } catch (e) { A.ctx = new AC(); }
    const c = A.ctx;
    try {
      if (!c.audioWorklet) throw new Error('no AudioWorklet');
      if (window.ALLSYNTH_CORE) { const u = URL.createObjectURL(new Blob([window.ALLSYNTH_CORE], { type: 'text/javascript' })); try { await c.audioWorklet.addModule(u); } catch (e) { await c.audioWorklet.addModule(`data:text/javascript;charset=utf-8,${encodeURIComponent(window.ALLSYNTH_CORE)}`); } finally { URL.revokeObjectURL(u); } } else for (const f of FILES) await c.audioWorklet.addModule(new URL(`src/${f}.js`, document.baseURI).href);
      A.node = new AudioWorkletNode(c, 'all-synth', { numberOfInputs: 0, outputChannelCount: [2] }); A.node.port.onmessage = (e) => A.on(e.data); A.node.onprocessorerror = () => { A.on({ t: 'error', message: 'The sound engine stopped. Reload the page to start it again.' }); }; A.node.connect(c.destination);
    } catch (err) {
      console.warn('All Synth: running without an AudioWorklet.', err); const s = A.local = new AS.Synth(c.sampleRate), sp = c.createScriptProcessor(2048, 0, 2), l = new Float32Array(64), r = new Float32Array(64), scope = new Float32Array(512); let at = 0, n = 0; s.max = 12;
      sp.onaudioprocess = (e) => { const L = e.outputBuffer.getChannelData(0), R = e.outputBuffer.getChannelData(1); for (let o = 0; o < L.length; o += 64) { s.render(l, r, 64); L.set(l, o); R.set(r, o); for (let i = 0; i < 64; i += 2) { scope[at] = (l[i] + r[i]) * 0.5; at = (at + 1) & 511; } } if (A.recording) { const d = new Float32Array(L.length * 2); for (let i = 0; i < L.length; i++) { d[i * 2] = L[i]; d[i * 2 + 1] = R[i]; } A.on({ t: 'pcm', data: d }); } n += L.length; if (n > c.sampleRate / 30) { n = 0; A.on(AS.report(s, scope, at)); } }; sp.connect(c.destination); A.sp = sp;
    }
    A.ready = true; A.sync(); for (const m of A.wait) post(m); A.wait = [];
  }
  function post(m) { if (A.node) A.node.port.postMessage(m); else if (A.local) { if (m.t === 'record') { A.recording = m.on; A.on({ t: 'recording', on: m.on }); } else A.local.msg(m); } }
  A.prepare = () => (A.making = A.making || make());
  // browsers allow sound only after a touch, click or key: every such action comes through here
  A.wake = () => { A.prepare(); if (A.ctx && A.ctx.state !== 'running') return A.ctx.resume().catch(() => {}); return Promise.resolve(); };
  const KEEP = new Set(['on', 'off', 'song', 'pad', 'stop', 'let', 'panic', 'rec', 'unloop', 'record', 'hold', 'arp', 'user']);
  A.send = (m) => { if (A.ready) post(m); else if (KEEP.has(m.t)) A.wait.push(m); };   // (settings are all sent again by sync)

  // ---- files from what was heard
  A.wav = (chunks, rate) => {
    let n = 0; for (const c of chunks) n += c.length; const b = new DataView(new ArrayBuffer(44 + n * 2)), w = (o, s) => { for (let i = 0; i < s.length; i++) b.setUint8(o + i, s.charCodeAt(i)); }; w(0, 'RIFF'); b.setUint32(4, 36 + n * 2, true); w(8, 'WAVEfmt '); b.setUint32(16, 16, true); b.setUint16(20, 1, true); b.setUint16(22, 2, true); b.setUint32(24, rate, true); b.setUint32(28, rate * 4, true); b.setUint16(32, 4, true); b.setUint16(34, 16, true); w(36, 'data'); b.setUint32(40, n * 2, true);
    let o = 44; for (const c of chunks) for (let i = 0; i < c.length; i++, o += 2) b.setInt16(o, Math.max(-1, Math.min(1, c[i])) * 32767, true); return new Blob([b.buffer], { type: 'audio/wav' });
  };
  A.mp3 = async (chunks, rate, progress) => {
    if (!window.lamejs) await new Promise((ok, no) => { const s = document.createElement('script'); s.src = 'vendor/lame.min.js'; s.onload = ok; s.onerror = no; document.head.append(s); });
    const enc = new window.lamejs.Mp3Encoder(2, rate, 192), out = []; let k = 0; for (const c of chunks) { const n = c.length / 2, l = new Int16Array(n), r = new Int16Array(n); for (let i = 0; i < n; i++) { l[i] = Math.max(-1, Math.min(1, c[i * 2])) * 32767; r[i] = Math.max(-1, Math.min(1, c[i * 2 + 1])) * 32767; } for (let i = 0; i < n; i += 1152) { const d = enc.encodeBuffer(l.subarray(i, i + 1152), r.subarray(i, i + 1152)); if (d.length) out.push(new Uint8Array(d)); } if (++k % 12 === 0) { progress(k / chunks.length); await new Promise((f) => setTimeout(f)); } }
    const e = enc.flush(); if (e.length) out.push(new Uint8Array(e)); return new Blob(out, { type: 'audio/mpeg' });
  };

  // ---- the player's own sound: mix to one channel, trim the silence, even out the level, find its pitch
  A.own = async (data) => {
    await A.prepare(); const buf = await A.ctx.decodeAudioData(data), sr = buf.sampleRate, N = buf.length, x = new Float32Array(N); for (let c = 0; c < buf.numberOfChannels; c++) { const d = buf.getChannelData(c); for (let i = 0; i < N; i++) x[i] += d[i] / buf.numberOfChannels; }
    let pk = 0, dc = 0; for (const v of x) dc += v; dc /= N; for (let i = 0; i < N; i++) { x[i] -= dc; pk = Math.max(pk, Math.abs(x[i])); } if (pk < 0.003) throw new Error('That recording is silent.');
    let a = 0, b = N - 1; while (a < b && Math.abs(x[a]) < pk * 0.04) a++; while (b > a && Math.abs(x[b]) < pk * 0.02) b--; a = Math.max(0, a - 200); b = Math.min(N, Math.min(b + 1500, a + sr * 8)); if (b - a < sr * 0.05) throw new Error('That sound is too short.');
    const y = x.slice(a, b); let e = 0; for (const v of y) e += v * v; const g = Math.min(0.9 / pk, 0.2 / Math.sqrt(e / y.length)); for (let i = 0; i < y.length; i++) y[i] *= g * Math.min(1, i / 100, (y.length - 1 - i) / 800);
    return { data: y, root: findPitch(y, sr), secs: y.length / sr };
  };
  function findPitch(y, sr) {                    // the strongest repeat between 70 and 900 Hz in the loudest stretch; middle C if there is none
    const W = Math.min(4096, y.length >> 1); if (W < 1200) return 261.63; let best = 0, at = 0; for (let i = 0; i + W * 2 <= y.length; i += W >> 1) { let e = 0; for (let j = 0; j < W; j += 4) e += y[i + j] ** 2; if (e > best) { best = e; at = i; } }
    const r = []; let top = 0; for (let l = Math.floor(sr / 900); l < Math.min(W, sr / 70); l++) { let s = 0, p = 0, q = 0; for (let j = 0; j < W; j += 2) { const u = y[at + j], v = y[at + j + l] || 0; s += u * v; p += u * u; q += v * v; } r[l] = s / Math.sqrt(p * q + 1e-9); top = Math.max(top, r[l]); } if (top < 0.6) return 261.63; for (let l = Math.floor(sr / 900) + 1; l < r.length - 1; l++) if (r[l] > top * 0.93 && r[l] >= r[l - 1] && r[l] >= r[l + 1]) { const d = (r[l - 1] - r[l + 1]) / (2 * (r[l - 1] - 2 * r[l] + r[l + 1]) || 1); return sr / (l + d); } return 261.63;
  }
  A.findPitch = findPitch;
})();
