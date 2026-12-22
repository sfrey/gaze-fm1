/* All Synth: the playing area. Five ways to play the same instrument, each usable by touch, mouse, keyboard, switch or screen reader. */
(() => {
  'use strict';
  const AS = globalThis.AS, NN = AS.NOTE_NAMES, $ = (id) => document.getElementById(id);
  const LETTERS = ['KeyA', 'KeyW', 'KeyS', 'KeyE', 'KeyD', 'KeyF', 'KeyT', 'KeyG', 'KeyY', 'KeyH', 'KeyU', 'KeyJ', 'KeyK', 'KeyO', 'KeyL', 'KeyP', 'Semicolon'], ROW = ['KeyA', 'KeyS', 'KeyD', 'KeyF', 'KeyG', 'KeyH', 'KeyJ', 'KeyK', 'KeyL', 'Semicolon'];
  const say = (m) => NN[((Math.round(m) % 12) + 12) % 12] + (Math.floor(Math.round(m) / 12) - 1), words = (m) => say(m).replace('♯', ' sharp ').replace('♭', ' flat ');
  const PADS = [['kick', 'Kick'], ['snare', 'Snare'], ['clap', 'Clap'], ['hat', 'Hi-hat'], ['open', 'Open hat'], ['shaker', 'Shaker'], ['tomL', 'Low tom'], ['tomH', 'High tom'], ['congaL', 'Low conga'], ['congaH', 'High conga'], ['cow', 'Cowbell'], ['crash', 'Crash']];
  const K = AS.surface = { mode: 'keys', oct: 0, right: false, hold: false, arp: 'off', root: 0, scale: 'major', names: true, typing: true, steady: false, scan: 2000, chordRoot: null, send: () => {}, wake: () => {}, tell: () => {}, onOct: () => {} };
  const lit = new Map(), box = () => $('surf'); let els = new Map(), timers = [];

  const seven = () => { const s = AS.SCALES[K.scale]; return s.length === 7 ? s : s[1] === 3 || K.scale === 'chromatic' ? AS.SCALES.minor : AS.SCALES.major; };
  const inScale = () => (K.scale === 'chromatic' ? AS.SCALES.minorpent : AS.SCALES[K.scale]);
  function base() { const c = 60 + K.root, r = c > 65 ? c - 12 : c; return r + K.oct * 12; }
  const chord = (i) => { const s = seven(), d = [0, 1, 2, 3, 4, 5, 6, 7][i], r = base() - (base() > 63 ? 12 : 0); return [0, 2, 4].map((x) => r + AS.scaleDeg(s, d + x)); };
  const chordTag = (i) => { const c = chord(i); return AS.chordName(c); };

  const vel = (v) => (K.steady ? 0.75 : Math.max(0.15, Math.min(1, v)));
  function press(tag, note, v) { K.wake(); const was = lit.has(tag); if (K.hold && was) { lit.delete(tag); } else lit.set(tag, performance.now()); K.send({ t: 'on', n: note, v: vel(v), tag }); paint(); }
  function lift(tag) { if (K.hold) return; const t = lit.get(tag); if (t === undefined) return; const go = () => { lit.delete(tag); K.send({ t: 'off', tag }); paint(); }, left = 110 - (performance.now() - t); if (left > 0) { const id = lit.get(tag); setTimeout(() => { if (lit.get(tag) === id) go(); }, left); } else go(); }   // (a very quick tap still makes a note)
  K.quiet = () => { lit.clear(); paint(); if (K.dot) K.dot.classList.remove('on'); K.glideOn = false; };
  function paint() { for (const [tag, el] of els) { const on = lit.has(tag) || (el.dataset.chord !== undefined && lit.has(`ch${el.dataset.chord}-0`)); el.classList.toggle('on', on); if (K.hold && el.dataset.hold !== undefined) el.setAttribute('aria-pressed', on); else el.removeAttribute('aria-pressed'); } }

  // one set of handlers for every kind of button: pointers (many at once), Space and Enter, and a screen reader's click
  function wire(root, down, up, slide) {
    const at = new Map(); const hit = (x, y) => { const e = document.elementFromPoint(x, y); const b = e && e.closest('[data-tag]'); return b && root.contains(b) ? b : null; };
    const force = (e, b) => { const r = b.getBoundingClientRect(); return 0.35 + 0.65 * Math.max(0, Math.min(1, (e.clientY - r.top) / r.height)); };
    root.onpointerdown = (e) => { const b = e.target.closest('[data-tag]'); if (!b || e.button > 0) return; e.preventDefault(); b.focus({ preventScroll: true }); try { root.setPointerCapture(e.pointerId); } catch (x) { /* fine */ } at.set(e.pointerId, b); down(b, force(e, b), e.pointerId); };
    root.onpointermove = (e) => { const b = at.get(e.pointerId); if (!b || !slide) return; const n = hit(e.clientX, e.clientY); if (n && n !== b) { up(b, e.pointerId); at.set(e.pointerId, n); down(n, force(e, n), e.pointerId); } };
    root.onpointerup = root.onpointercancel = (e) => { const b = at.get(e.pointerId); if (b) { at.delete(e.pointerId); up(b, e.pointerId); } };
    root.onkeydown = (e) => { const b = e.target.closest('[data-tag]'); if (!b) return; if (e.key === ' ' || e.key === 'Enter') { e.preventDefault(); if (!e.repeat) down(b, 0.8, 'k'); return; } const list = [...root.querySelectorAll('[data-tag]')], i = list.indexOf(b), n = { ArrowRight: i + 1, ArrowLeft: i - 1, ArrowUp: i + 1, ArrowDown: i - 1, Home: 0, End: list.length - 1 }[e.key]; if (n === undefined || !list[n]) return; e.preventDefault(); up(b, 'k'); b.tabIndex = -1; list[n].tabIndex = 0; list[n].focus(); };
    root.onkeyup = (e) => { const b = e.target.closest('[data-tag]'); if (b && (e.key === ' ' || e.key === 'Enter')) { e.preventDefault(); up(b, 'k'); } }; root.addEventListener('focusout', (e) => { const b = e.target.closest('[data-tag]'); if (b) up(b, 'k'); }, { signal: ctl.signal });
    root.onclick = (e) => { if (e.detail !== 0) return; const b = e.target.closest('[data-tag]'); if (b) { down(b, 0.8, 'c'); setTimeout(() => up(b, 'c'), 450); } };
  }
  let ctl = new AbortController();

  const BUILD = {
    keys(el) {
      const W = el.clientWidth, whites = W >= 1000 ? 22 : W >= 560 ? 15 : 8, lo0 = 60 + K.oct * 12 - (whites > 8 ? 12 : 0), hint = K.typing && matchMedia('(hover: hover)').matches;
      if (K.right) {
        const s = inScale(), n = s.length, count = Math.max(8, Math.min(22, Math.floor(W / 58))), b = base() - (count > 14 ? 12 : 0), off = count > 14 ? n : 0; let h = ''; for (let i = 0; i < count; i++) { const m = b + AS.scaleDeg(s, i), k = hint && i - off >= 0 ? ROW[i - off] : '', home = i % n === 0; h += `<button type="button" class="key s${home ? ' home' : ''}" data-tag="s${i}" data-hold data-n="${m}" tabindex="${i === off ? 0 : -1}" style="left:${i * 100 / count}%;width:calc(${100 / count}% - 3px)"><i class="vh">${words(m)}${home ? ', home note' : ''}</i><span aria-hidden="true">${K.names ? say(m) : ''}${k ? `<kbd>${k === 'Semicolon' ? ';' : k.slice(3)}</kbd>` : ''}</span></button>`; } el.innerHTML = h; el.dataset.low = say(b); K.map = ROW.map((c, i) => [c, `s${i + off}`]);
      } else {
        let h = '', w = 0; const top = lo0 + Math.floor((whites - 1) / 7) * 12, ww = 100 / whites; for (let m = lo0; m <= top; m++) { const bl = [1, 3, 6, 8, 10].includes(m % 12), k = LETTERS[m - (60 + K.oct * 12)], t = hint && k ? `<kbd>${k === 'Semicolon' ? ';' : k.slice(3)}</kbd>` : ''; h += `<button type="button" class="key ${bl ? 'b' : 'w'}" data-tag="n${m}" data-hold data-n="${m}" tabindex="${m === 60 + K.oct * 12 ? 0 : -1}" style="${bl ? `left:${(w - 0.31) * ww}%;width:${ww * 0.62}%` : `left:${w++ * ww}%;width:${ww}%`}"><i class="vh">${words(m)}</i><span aria-hidden="true">${t}${K.names && (!bl || W > 700) ? (bl ? NN[m % 12] : say(m)) : ''}</span></button>`; } el.innerHTML = h; el.dataset.low = say(lo0); K.map = LETTERS.map((c, i) => [c, `n${60 + K.oct * 12 + i}`, 60 + K.oct * 12 + i]);
      }
      wire(el, (b, v) => press(b.dataset.tag, +b.dataset.n, v), (b) => lift(b.dataset.tag), true);
    },
    chords(el) {
      el.innerHTML = `<div class="pads">${Array.from({ length: 8 }, (_, i) => { const c = chordTag(i); return `<button type="button" class="pad" data-tag="ch${i}" data-chord="${i}" data-hold tabindex="${i ? -1 : 0}"><i class="vh">${AS.chordWords(c)}${i === 0 ? ', home' : i === 7 ? ', home, higher' : ''}</i><span aria-hidden="true">${c}<small>${i === 0 ? 'home' : i === 7 ? 'home, higher' : AS.chordWords(c).split(' ').slice(-1)}</small></span></button>`; }).join('')}</div>`;
      wire(el, (b, v) => K.playChord(+b.dataset.chord, v), (b) => K.liftChord(+b.dataset.chord), true);
    },
    drums(el) {
      el.innerHTML = `<div class="pads p12">${PADS.map(([id, name], i) => `<button type="button" class="pad" data-tag="d${i}" tabindex="${i ? -1 : 0}">${name}</button>`).join('')}</div>`;
      wire(el, (b, v) => { K.wake(); const i = +b.dataset.tag.slice(1); K.send({ t: 'pad', n: AS.DRUM[PADS[i][0]], v: vel(v) }); lit.set(b.dataset.tag, 1); paint(); }, (b) => { lit.delete(b.dataset.tag); paint(); }, true);
    },
    glide(el) {
      const lo = base() - 12, span = 24, s = K.right ? inScale() : AS.SCALES.major; let h = ''; for (let i = 0; i <= span; i++) { const d = ((i % 12) + 12) % 12; if (s.some((x) => Math.round(x) === d)) h += `<i style="left:${i * 100 / span}%">${K.names && (el.clientWidth > 700 || d === 0) && i < span ? NN[(lo + i) % 12] : ''}</i>`; }
      el.innerHTML = `<div class="glide" id="glidepad" tabindex="0" role="application" aria-roledescription="glide pad" aria-label="Glide pad. Space starts and stops the sound. Left and right arrows change the pitch, up and down the brightness."><b style="left:50%;top:50%"></b></div>`; const g = el.firstChild, dot = K.dot = g.querySelector('b'); g.insertAdjacentHTML('afterbegin', h); let x = 0.5, y = 0.5, on = null, note = 0;
      const pitch = () => { let p = lo + x * span; if (K.right) { let best = p, bd = 9; for (let o = -1; o < 3; o++) for (const q of s) { const m = lo + o * 12 + q; if (Math.abs(m - p) < bd) { bd = Math.abs(m - p); best = m; } } p = bd < 0.9 ? best + Math.sign(p - best) * Math.max(0, Math.abs(p - best) - 0.35) * 0.6 : p; } return p; };
      const move = () => { dot.style.left = `${x * 100}%`; dot.style.top = `${y * 100}%`; if (on !== null) K.send({ t: 'bend', v: pitch() - note }); K.send({ t: 'press', v: (0.5 - y) * 2 }); }, start = (id) => { K.wake(); note = pitch(); on = id; K.glideOn = true; K.send({ t: 'bend', v: 0 }); lit.delete('gl'); K.send({ t: 'off', tag: 'gl' }); K.send({ t: 'on', n: note, v: 0.8, tag: 'gl' }); lit.set('gl', 1); dot.classList.add('on'); move(); }, stop = () => { if (on === null) return; on = null; K.glideOn = false; lit.delete('gl'); K.send({ t: 'off', tag: 'gl' }); K.send({ t: 'press', v: 0 }); setTimeout(() => { if (on === null) K.send({ t: 'bend', v: 0 }); }, 900); dot.classList.remove('on'); };
      const from = (e) => { const r = g.getBoundingClientRect(); x = Math.max(0, Math.min(1, (e.clientX - r.left) / r.width)); y = Math.max(0, Math.min(1, (e.clientY - r.top) / r.height)); };
      g.onpointerdown = (e) => { if (on !== null && on !== 'k') return; e.preventDefault(); g.focus({ preventScroll: true }); g.setPointerCapture(e.pointerId); from(e); if (on === 'k') { on = null; } start(e.pointerId); }; g.onpointermove = (e) => { if (on === e.pointerId) { from(e); move(); } }; g.onpointerup = g.onpointercancel = (e) => { if (on === e.pointerId && !K.hold) stop(); else if (on === e.pointerId) on = 'k'; };
      g.onkeydown = (e) => { const st = e.shiftKey ? 12 : 1, d = { ArrowLeft: [-st, 0], ArrowRight: [st, 0], ArrowUp: [0, -1], ArrowDown: [0, 1] }[e.key]; if (d) { e.preventDefault(); x = Math.max(0, Math.min(1, x + d[0] / span)); y = Math.max(0, Math.min(1, y + d[1] * 0.1)); move(); if (on === null) K.tell(d[0] ? words(pitch()) : `Brightness ${Math.round((1 - y) * 100)} percent`); } else if (e.key === ' ' || e.key === 'Enter') { e.preventDefault(); if (e.repeat) return; if (on === null) start('k'); else stop(); } }; g.onclick = (e) => { if (e.detail === 0) { if (on === null) start('k'); else stop(); } }; g.onblur = () => { if (on === 'k' && !K.hold) stop(); };
    },
    one(el) {
      el.innerHTML = `<div class="onebox"><div class="btns"><label class="chk"><input type="radio" name="one" value="tune" id="one-tune"> Next note of a tune</label><label class="chk"><input type="radio" name="one" value="scan" id="one-scan"> The chord that is lit</label></div><button type="button" class="pad" data-tag="one" data-hold>Press, tap or Space</button></div>`; const pad = el.querySelector('.pad'); const set = () => { K.oneScan = $('one-scan').checked; timers.forEach(clearInterval); timers = []; K.next = 0; if (K.oneScan) { const show = () => { if (lit.has('one')) return; K.next = (K.next + 1) % 8; pad.textContent = chordTag(K.next); K.tell(AS.chordWords(chordTag(K.next))); }; pad.textContent = chordTag(0); timers.push(setInterval(show, K.scan)); } else pad.textContent = 'Press, tap or Space'; };
      $(K.oneScan ? 'one-scan' : 'one-tune').checked = true; el.querySelectorAll('input').forEach((i) => { i.onchange = set; }); set(); wire(el, (b, v) => K.oneDown(v), () => K.oneUp(), false);
    },
  };
  K.playChord = (i, v = 0.7) => { const c = chord(i); c.concat([c[0] + 12]).forEach((n, k) => press(`ch${i}-${k}`, n, v * 0.85)); };
  K.liftChord = (i) => { for (let k = 0; k < 4; k++) lift(`ch${i}-${k}`); };
  const tune = { d: 0, i: 0, r: new AS.Rand(Date.now() & 0xffff), shape: [] };
  K.oneDown = (v = 0.8) => {                     // a tune made as you go: phrases of eight notes that set out and come home
    if (K.oneScan) { lit.set('one', 1); K.oneCh = K.next; K.playChord(K.next, v); return; } const s = inScale(), n = s.length, r = tune.r; if (tune.i % 8 === 0 && (tune.i % 16 === 0 || !tune.shape.length)) tune.shape = Array.from({ length: 8 }, (_, i) => (i === 0 ? r.pick([0, 0, 2, 4]) : r.pick([1, 1, -1, -1, 2, -2, 0]))); const st = tune.shape[tune.i % 8]; tune.d = tune.i % 8 === 0 ? st : tune.d + st; if (tune.d > n + 3) tune.d -= 3; if (tune.d < -3) tune.d += 3; if (tune.i % 16 === 15) tune.d = tune.d > n / 2 ? n : 0; tune.i++; const m = base() + AS.scaleDeg(s, tune.d); lit.set('one', 1); K.oneTag = `o${tune.i}`; if (K.hold) { K.send({ t: 'let' }); lit.clear(); lit.set('one', 1); } K.send({ t: 'on', n: m, v: vel(v), tag: K.oneTag }); K.wake(); const p = document.querySelector('.onebox .pad'); if (p) p.textContent = K.names ? say(m) : '♪'; paint();
  };
  K.oneUp = () => { if (!lit.has('one')) return; lit.delete('one'); if (K.oneScan) K.liftChord(K.oneCh); else { const t = K.oneTag; if (!K.hold) setTimeout(() => K.send({ t: 'off', tag: t }), 90); } paint(); };
  K.draw = () => { const el = box(); timers.forEach(clearInterval); timers = []; ctl.abort(); ctl = new AbortController(); for (const h of ['onpointerdown', 'onpointermove', 'onpointerup', 'onpointercancel', 'onkeydown', 'onkeyup', 'onclick']) el[h] = null; K.map = []; K.dot = null; const f = el.contains(document.activeElement); el.dataset.low = say(60 + K.oct * 12); BUILD[K.mode](el); els = new Map([...el.querySelectorAll('[data-tag]')].map((b) => [b.dataset.tag, b])); paint(); K.onOct(el.dataset.low); if (f) { const t = el.querySelector('[tabindex="0"], .pad'); if (t) t.focus({ preventScroll: true }); } };

  // typing: letters play notes, numbers play chords
  const held = new Map();
  K.typeDown = (e) => {
    if (e.repeat && held.has(e.code)) return true; const d = /^Digit([1-8])$/.exec(e.code); if (d) { held.set(e.code, () => K.liftChord(d[1] - 1)); K.playChord(d[1] - 1, 0.8); return true; } if (e.code === 'KeyZ' || e.code === 'KeyX') { K.shift(e.code === 'KeyZ' ? -1 : 1); return true; }
    if (K.mode === 'drums') { const i = ROW.concat(['KeyQ', 'KeyW']).indexOf(e.code); if (i < 0) return false; K.send({ t: 'pad', n: AS.DRUM[PADS[i][0]], v: 0.8 }); K.wake(); lit.set(`d${i}`, 1); paint(); held.set(e.code, () => { lit.delete(`d${i}`); paint(); }); return true; }
    const map = K.map.length ? K.map : LETTERS.map((c, i) => [c, `n${60 + K.oct * 12 + i}`, 60 + K.oct * 12 + i]), m = map.find((x) => x[0] === e.code); if (!m) return false; const el = els.get(m[1]), n = el ? +el.dataset.n : m[2]; if (n === undefined) return false; press(m[1], n, 0.78); held.set(e.code, () => lift(m[1])); return true;
  };
  K.typeUp = (e) => { const f = held.get(e.code); if (f) { held.delete(e.code); f(); } }; K.typeClear = () => { for (const f of held.values()) f(); held.clear(); };
  K.shift = (d) => { const o = Math.max(-2, Math.min(2, K.oct + d)); if (o === K.oct) return; K.typeClear(); if (!K.hold) { K.send({ t: 'let' }); lit.clear(); } K.oct = o; K.draw(); K.tell(`Lowest key is now ${words(60 + o * 12)}`); };
  K.say = say; K.words = words; K.PADS = PADS; K.lit = lit;
})();
