/* All Synth: the audio thread. It renders the instrument, watches its own workload, and reports what the page needs to draw. */
class AllSynthProcessor extends AudioWorkletProcessor {
  constructor() {
    super(); const AS = globalThis.AS; this.s = new AS.Synth(sampleRate); this.l = new Float32Array(AS.BLOCK); this.r = new Float32Array(AS.BLOCK); this.n = 0; this.scope = new Float32Array(512); this.sp = 0; this.dec = 0;
    this.t0 = Date.now(); this.busy = 0; this.slow = 0; this.rec = false; this.recBuf = null; this.recN = 0;
    this.port.onmessage = (e) => { const m = e.data; if (m.t === 'record') { if (this.rec && !m.on) this.flush(); this.rec = m.on; this.port.postMessage({ t: 'recording', on: m.on }); } else { try { this.s.msg(m); } catch (err) { this.port.postMessage({ t: 'error', message: String(err && err.message || err) }); } } };
    this.port.postMessage({ t: 'ready' });
  }
  oops(err, n) { // silence instead of a dead engine
    this.l.fill(0, 0, n); this.r.fill(0, 0, n); for (const v of this.s.pool) v.on = false; if (!this.told) { this.told = true; this.port.postMessage({ t: 'error', message: String(err && err.stack || err) }); }
  }
  flush() { if (this.recN) this.port.postMessage({ t: 'pcm', data: this.recBuf.slice(0, this.recN) }); this.recN = 0; }
  process(_, outs) {
    const L = outs[0][0], R = outs[0][1] || L, N = L.length, B = this.l.length, a = Date.now();
    for (let o = 0; o < N; o += B) { const n = Math.min(B, N - o); try { this.s.render(this.l, this.r, n); } catch (err) { this.oops(err, n); } L.set(n === B ? this.l : this.l.subarray(0, n), o); R.set(n === B ? this.r : this.r.subarray(0, n), o); }
    this.busy += Date.now() - a;                 // whole milliseconds, but right on average over a second
    for (let i = 0; i < N; i += 2) { this.scope[this.sp] = (L[i] + R[i]) * 0.5; this.sp = (this.sp + 1) & 511; }
    if (this.rec) { if (!this.recBuf) this.recBuf = new Float32Array(16384); for (let i = 0; i < N; i++) { this.recBuf[this.recN++] = L[i]; this.recBuf[this.recN++] = R[i]; if (this.recN >= 16384) this.flush(); } }
    this.n += N;
    if (this.n >= sampleRate / 30) { this.n = 0; this.port.postMessage(globalThis.AS.report(this.s, this.scope, this.sp)); }
    const now = Date.now(); if (now - this.t0 > 1000) {   // too much work for this device: allow fewer notes at once, rather than crackle
      const load = this.busy / (now - this.t0); this.busy = 0; this.t0 = now; if (load > 0.68) this.s.max = Math.max(8, this.s.max - 4); else if (load < 0.35 && this.s.max < 24) this.s.max++; this.s.load = load;
    }
    return true;
  }
}
registerProcessor('all-synth', AllSynthProcessor);
