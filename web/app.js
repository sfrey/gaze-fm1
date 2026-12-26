/* GAZE-1 Browser Hardware Emulator & AudioWorklet Engine Bridge
 * Runs the exact C firmware (gaze-fm1.wasm) bit-for-bit on a dedicated real-time
 * AudioWorklet thread (with automatic 4096-sample ScriptProcessor fallback). */
(() => {
  'use strict';

  const PRESET_NAMES = [
    '01 LOVELORN', '02 SWOON-DUB', '03 SOULHAZE', '04 ELSEWHERE',
    '05 SOMEWHEN', '06 BLACKGAZE', '07 DRIFTCLOUD', '08 NEOGAZE',
    '09 WHILE ASLP', '10 FROM HERE', '11 ALYSIA', '12 MIST TRAIL',
    '13 SUNDRENCH', '14 HALO VEGA', '15 SWIRL HAZE', '16 ALL U NEED'
  ];
  const STATE_N = 80; // wasm_get_state slots 0..79 (v0.95: 71..79 song form & drummer)
  const STYLE_NAMES = ['LOVELORN', 'SWOON-DUB', 'SOULHAZE', 'ELSEWHERE', 'SOMEWHEN', 'BLACKGAZE', 'AMBIENT', 'NEOGAZE'];
  const PRESET_SONG_TITLES = [
    'P1: HOLLOW WALL', 'P2: CRIMSON DOZE', 'P3: SWOON TRANCE', 'P4: DRIFTS WHEN',
    'P5: SOULHAZE SKY', 'P6: MIST TRAIL', 'P7: WARM TAPE HUG', 'P8: SUNLIT ABYSS',
    'P9: VELVET LOOM', 'P10: SUGAR BLUR', 'P11: PINK STATIC', 'P12: SOFT TREMOR'
  ];
  const GTR_NAMES = ['GLIDEMASTER', 'PANTHER', 'CHIME 12-STR', 'ACOUSTIC', 'TWANG BRIDGE', 'BARITONE'];
  const REV_NAMES = ['GATE REV', 'CLOUD BLOOM', 'TRUE BACKWARD'];
  const TREM_NAMES = ['SINE', 'TRIANGLE', 'OPTICAL CHOP', 'STEREO PAN'];

  const PAGE_KNOB_LABELS = [
    ['GLIDE', 'FUZZ', 'OP2', 'WASH'],         // 0 HOME
    ['REV-B', 'FUZZ', 'OCTAV', 'CABLP'],      // 1 FX-A
    ['CHOR', 'DELAY', 'HALL', 'SHIMR'],       // 2 FX-B
    ['GTR', 'REVM', 'TRMD', 'TRMR'],          // 3 GTR+
    ['ATK', 'DEC', 'SUS', 'REL'],             // 4 ENV
    ['RATE', 'DEPTH', 'OP2', 'WOBBL'],        // 5 LFO
    ['DETUN', 'OP2RT', 'OP3LV', 'OP4FB'],     // 6 EDIT
    ['BPM', 'SONG', 'GROOV', 'FILLS'],        // 7 SEQ
    ['STRUM', 'CHORD', 'ARP', 'SWING'],       // 8 ARP
    ['WALL', 'BASS', 'MIDI', 'ORDER'],        // 9 GLO
    ['GTR', 'LVOC', 'KIT', 'DRUMS'],          // 10 BAND (HOME 2)
    ['PEDAL', 'STATE', 'ALL', 'ORDER'],       // 11 BYP (FX 4)
    ['CHOR', 'DLY', 'HALL', 'SHIM'],          // 12 BYP2 (unused)
    ['PAD', 'STRM', 'STOP', 'KEY'],           // 13 PADS (ARP 3)
    ['SLOT', 'LLVL', 'LOCT', 'LVOC'],         // 14 SEQ2 (SEQ 2)
    ['BAR1', 'BAR2', 'BAR3', 'BAR4'],         // 15 MYCH (ARP 2)
    ['WIDE', 'SOLO', 'FDBK', 'SCEN'],         // 16 STUD (GLO 2)
    ['MODE', 'BAND', 'CHN+', 'CLR'],          // 17 SONG (SEQ 3)
    ['INTR', 'VRSE', 'WALL', 'HAZE']          // 18 SMAP (SEQ 4)
  ];

  // 27 keys F3 (MIDI 53) .. G5 (MIDI 79)
  const KEY_NAMES = [
    'F3','F#3','G3','G#3','A3','A#3','B3',
    'C4','C#4','D4','D#4','E4','F4','F#4','G4','G#4','A4','A#4','B4',
    'C5','C#5','D5','D#5','E5','F5','F#5','G5'
  ];
  const IS_BLACK = k => ((1354 >> ((53 + k) % 12)) & 1) === 1;

  const QWERTY_MAP = {
    KeyZ: 0, KeyS: 1, KeyX: 2, KeyD: 3, KeyC: 4, KeyF: 5, KeyV: 6,
    KeyB: 7, KeyH: 8, KeyN: 9, KeyJ: 10, KeyM: 11, Comma: 12,
    KeyQ: 12, Digit2: 13, KeyW: 14, Digit3: 15, KeyE: 16, Digit4: 17, KeyR: 18,
    KeyT: 19, Digit6: 20, KeyY: 21, Digit7: 22, KeyU: 23, KeyI: 24, Digit9: 25, KeyO: 26
  };

  // ---- Inline Real-Time AudioWorkletProcessor (zero main-thread audio jitter!) ----
  const WORKLET_CODE = `
class GazeAudioWorklet extends AudioWorkletProcessor {
  constructor(opts) {
    super();
    this.ready = false;
    this.wasm = null;
    this.mem = null;
    this.fifoCap = 4096;
    this.fifoMask = 4095;
    this.fifoL = new Float32Array(this.fifoCap);
    this.fifoR = new Float32Array(this.fifoCap);
    this.fifoWrite = 0;
    this.fifoRead = 0.0;
    this.stepRatio = 44100 / sampleRate;
    this.sampElapsed = 0;
    this.lastUiMs = 0;
    this.recording = false;
    this.pending = [];
    this.stateArr = new Uint32Array(29);

    this.port.onmessage = ev => {
      const m = ev.data;
      if (!this.ready) { this.pending.push(m); return; }
      this.handleCmd(m);
    };

    const bytes = opts.processorOptions.wasmBytes;
    const initMaster = opts.processorOptions.masterVol;
    WebAssembly.instantiate(bytes, {}).then(({ instance }) => {
      this.wasm = instance.exports;
      this.mem = this.wasm.memory;
      this.wasm.wasm_init();
      this.wasm.wasm_set_master(initMaster);
      this.ready = true;
      for (const m of this.pending) this.handleCmd(m);
      this.pending.length = 0;
      this.wasm.wasm_step(0);
      this.postFrame(true);
      this.port.postMessage({ type: 'ready', sampleRate });
    }).catch(err => {
      this.port.postMessage({ type: 'error', message: String(err) });
    });
  }

  handleCmd(m) {
    const w = this.wasm;
    switch (m.cmd) {
      case 'keys': w.wasm_set_keys(m.v >>> 0); break;
      case 'btn': w.wasm_set_btn(m.id, m.down); break;
      case 'enc': w.wasm_turn_enc(m.id, m.d); break;
      case 'master': w.wasm_set_master(m.v); break;
      case 'preset': w.wasm_select_preset(m.v); break;
      case 'song': w.wasm_load_preset_song(m.v); break;
      case 'cueSong': w.wasm_cue_preset_song(m.v); break;
      case 'jumpSec': w.wasm_jump_section(m.v >>> 0); break;
      case 'customChord': w.wasm_set_custom_chord(m.slot >>> 0, m.v >>> 0); break;
      case 'customProgOn': w.wasm_set_custom_prog_on(m.v ? 1 : 0); break;
      case 'setStep': w.wasm_set_step(m.r >>> 0, m.s >>> 0, m.v >>> 0); break;
      case 'liveLead': w.wasm_set_live_lead(m.v ? 1 : 0); break;
      case 'seqSlot': w.wasm_select_seq_slot(m.v >>> 0); break;
      case 'clearSeqSlot': w.wasm_clear_seq_slot(m.v >>> 0); break;
      case 'seqMode': w.wasm_set_seq_mode(m.v >>> 0); break;
      case 'userSeqMode': w.wasm_set_user_seq_mode(m.v ? 1 : 0); break;
      case 'seqBacking': w.wasm_set_seq_backing(m.v ? 1 : 0); break;
      case 'seqRateDiv': w.wasm_set_seq_rate_div(m.v ? 1 : 0); break;
      case 'seqTie': w.wasm_seq_record_tie(); break;
      case 'seqBackspace': w.wasm_seq_backspace(); break;
      case 'seqCopySlot': w.wasm_seq_copy_slot(m.v >>> 0); break;
      case 'seqSetStep': w.wasm_seq_set_step(m.idx >>> 0, m.v | 0); break;
      case 'chainPush': w.wasm_seq_chain_push(m.v >>> 0); break;
      case 'chainPop': w.wasm_seq_chain_pop(); break;
      case 'chainClear': w.wasm_seq_chain_clear(); break;
      case 'secMap': w.wasm_seq_set_sec_map(m.sec >>> 0, m.v >>> 0); break;
      case 'dumpSeqSong': {
        const clen = w.wasm_get_state(65) >>> 0;
        const chain = [];
        for (let i = 0; i < clen; i++) chain.push(w.wasm_get_seq_chain_item(i) & 7);
        const smap = [0,1,2,3].map(i => w.wasm_get_seq_sec_map(i) >>> 0);
        this.port.postMessage({ type: 'seqSongDump', mode: w.wasm_get_state(62) >>> 0, backing: w.wasm_get_state(63) >>> 0, chain, smap });
        break;
      }
      case 'restoreSeqSlots':
        if (Array.isArray(m.slots)) {
          for (let sl = 0; sl < Math.min(8, m.slots.length); sl++) {
            const o = m.slots[sl];
            if (o && Array.isArray(o.notes)) {
              const len = o.len >>> 0;
              for (let k = 0; k < 32; k++) w.wasm_set_seq_slot_note(sl, k, (o.notes[k] | 0), len);
              if (typeof o.rate === 'number') w.wasm_set_seq_slot_rate(sl, o.rate ? 1 : 0);
            }
          }
        }
        break;
      case 'dumpSeqSlots': {
        const slots = [];
        for (let sl = 0; sl < 8; sl++) {
          const len = w.wasm_get_seq_slot_len(sl) >>> 0;
          const rate = w.wasm_get_seq_slot_rate(sl) >>> 0;
          const notes = [];
          for (let k = 0; k < 32; k++) notes.push(w.wasm_get_seq_slot_note(sl, k) | 0);
          slots.push({ len, rate, notes });
        }
        this.port.postMessage({ type: 'seqSlotsDump', slots });
        break;
      }
      case 'dumpMidi': {
        const bpm = w.wasm_get_state(4) >>> 0;
        const userMode = w.wasm_get_state(68) >>> 0;
        const seqMode = w.wasm_get_state(62) >>> 0;
        const backing = w.wasm_get_state(63) >>> 0;
        const activeSlot = w.wasm_get_state(59) & 7;
        const clen = w.wasm_get_state(65) >>> 0;
        const chain = [];
        for (let i = 0; i < clen; i++) chain.push(w.wasm_get_seq_chain_item(i) & 7);
        const smap = [0,1,2,3].map(i => w.wasm_get_seq_sec_map(i) >>> 0);
        const slots = [];
        for (let sl = 0; sl < 8; sl++) {
          const len = w.wasm_get_seq_slot_len(sl) >>> 0;
          const rate = w.wasm_get_seq_slot_rate(sl) >>> 0;
          const notes = [];
          for (let k = 0; k < 32; k++) notes.push(w.wasm_get_seq_slot_note(sl, k) | 0);
          slots.push({ len, rate, notes });
        }
        const chords = [];
        const genLead = [];
        for (let b = 0; b < 4; b++) {
          const cv = [];
          for (let v = 0; v < 5; v++) { const mn = w.wasm_get_song_chord_midi(b, v) >>> 0; if (mn) cv.push(mn); }
          chords.push(cv);
          for (let s = 0; s < 16; s++) genLead.push(w.wasm_get_song_lead_note(b, s) | 0);
        }
        this.port.postMessage({ type: 'midiDump', bpm, userMode, seqMode, backing, activeSlot, chain, smap, slots, chords, genLead });
        break;
      }
      case 'gen': w.wasm_select_gen(m.v); break;
      case 'evolve': w.wasm_toggle_evolve(); break;
      case 'fxOrder': w.wasm_set_fx_order(m.v); break;
      case 'guitar': w.wasm_set_guitar(m.v); break;
      case 'revMode': w.wasm_set_rev_mode(m.v); break;
      case 'revTime': w.wasm_set_rev_time(m.v); break;
      case 'revMix': w.wasm_set_rev_mix(m.v); break;
      case 'trem': w.wasm_set_trem(m.d, m.r, m.s); break;
      case 'whammy': w.wasm_set_whammy(m.v | 0); break;
      case 'strum': w.wasm_strum_chord(m.down ? 1 : 0); break;
      case 'bypass': w.wasm_set_bypass(m.v >>> 0); break;
      case 'scene': w.wasm_set_scene(m.v >>> 0); break;
      case 'pad': w.wasm_chord_pad(m.p >>> 0, m.down ? 1 : 0); break;
      case 'param': w.wasm_set_param(m.id >>> 0, m.v >>> 0); break;
      case 'leadVoice': w.wasm_set_lead_voice(m.v >>> 0); break;
      case 'leadOct': w.wasm_set_lead_oct(m.v >>> 0); break;
      case 'drumKit': w.wasm_set_drum_kit(m.v >>> 0); break;
      case 'drumGroove': w.wasm_set_drum_groove(m.v >>> 0); break;
      case 'drumFill': w.wasm_set_drum_fill(m.v >>> 0); break;
      case 'punch': w.wasm_set_punch(m.v >>> 0); break;
      case 'play': w.wasm_toggle_play(); break;
      case 'mutate': w.wasm_mutate(); break;
      case 'midi': w.wasm_midi_in(m.s, m.d1, m.d2); break;
      case 'rec': this.recording = !!m.on; break;
    }
  }

  postFrame(force) {
    const w = this.wasm;
    const rgbaPtr = w.wasm_fb_rgba();
    const pixels = new Uint8ClampedArray(this.mem.buffer, rgbaPtr, 240 * 240 * 4);
    const copy = new Uint8ClampedArray(pixels);
    const st = new Uint32Array(80);
    for (let i = 0; i < 80; i++) st[i] = w.wasm_get_state(i) >>> 0;
    this.port.postMessage({
      type: 'frame',
      state: st,
      ledsLo: w.wasm_leds_lo() >>> 0,
      ledsHi: w.wasm_leds_hi() >>> 0,
      glowLo: w.wasm_glow_lo() >>> 0,
      glowHi: w.wasm_glow_hi() >>> 0,
      rgba: copy
    }, [copy.buffer, st.buffer]);
  }

  fillFifoTo(minAvail) {
    const w = this.wasm;
    while ((this.fifoWrite - this.fifoRead) < minAvail) {
      const chunk = 256;
      const ptr = w.wasm_audio_process(chunk);
      const i16 = new Int16Array(this.mem.buffer, ptr, chunk * 2);
      for (let i = 0; i < chunk; i++) {
        const idx = (this.fifoWrite + i) & this.fifoMask;
        this.fifoL[idx] = i16[i * 2] / 32768;
        this.fifoR[idx] = i16[i * 2 + 1] / 32768;
      }
      this.fifoWrite += chunk;
      if (this.recording) {
        const pcmCopy = new Int16Array(i16);
        this.port.postMessage({ type: 'pcm', pcm: pcmCopy }, [pcmCopy.buffer]);
      }
    }
  }

  process(inputs, outputs) {
    const out = outputs[0];
    const outL = out[0];
    const outR = out[1] || outL;
    const len = outL.length;

    if (!this.ready) {
      outL.fill(0);
      if (outR !== outL) outR.fill(0);
      return true;
    }

    const step = this.stepRatio;
    this.fillFifoTo(Math.ceil(len * step) + 4);

    if (Math.abs(step - 1.0) < 1e-5) {
      let r = Math.floor(this.fifoRead);
      for (let i = 0; i < len; i++) {
        const idx = r & this.fifoMask;
        outL[i] = this.fifoL[idx];
        outR[i] = this.fifoR[idx];
        r++;
      }
      this.fifoRead = r;
    } else {
      let rp = this.fifoRead;
      for (let i = 0; i < len; i++) {
        const i0 = Math.floor(rp);
        const frac = rp - i0;
        const a = i0 & this.fifoMask;
        const b = (i0 + 1) & this.fifoMask;
        outL[i] = this.fifoL[a] + (this.fifoL[b] - this.fifoL[a]) * frac;
        outR[i] = this.fifoR[a] + (this.fifoR[b] - this.fifoR[a]) * frac;
        rp += step;
      }
      this.fifoRead = rp;
    }

    if (this.fifoRead > 1048576) {
      const shift = Math.floor(this.fifoRead / this.fifoCap) * this.fifoCap;
      this.fifoRead -= shift;
      this.fifoWrite -= shift;
    }

    this.sampElapsed += len;
    const nowMs = Math.floor((this.sampElapsed * 1000) / sampleRate) >>> 0;
    if (nowMs - this.lastUiMs >= 33) {
      this.lastUiMs = nowMs;
      this.wasm.wasm_step(nowMs);
      this.postFrame(false);
    }
    return true;
  }
}
registerProcessor('gaze-audio-worklet', GazeAudioWorklet);
`;

  // ---- Engine State ----
  let wasmBytesBuf = null;
  let mainWasm = null;
  let mainMem = null;
  let audioCtx = null;
  let workletNode = null;
  let scriptNode = null;
  let engineMode = 'idle'; // 'idle' | 'starting' | 'worklet' | 'script'
  const preStartQueue = [];
  let bootT0 = performance.now();

  let mouseKeysMask = 0;
  let kbdKeysMask = 0;
  let latchedKeysMask = 0;
  let kbdLatchOn = false;
  let activePunchMask = 0;
  let masterVol = 86;
  const encAngles = [0, -40, 20, 40, 0, 50, -90];

  // Cached firmware state snapshot (STATE_N uint32 slots matching wasm_get_state)
  const liveState = new Uint32Array(STATE_N);
  let lastState = {
    page: -1, preset: -1, style: -1, algo: -1, bpm: -1, playing: -1,
    gen: -1, evolve: -1, fxOrder: -1, presetSong: -1, seed: -1, rootKey: -1,
    guitar: -1, revMode: -1, revTime: -1, revMix: -1,
    tremDepth: -1, tremRate: -1, tremShape: -1,
    bypass: -1, scene: -1, leadVoice: -1, leadOct: -1, drumKit: -1, drumGroove: -1, drumFill: -1
  };

  // Whammy bar UI state
  let whammyLatch = false;
  let whammyTarget = 0; // -1000 .. +500
  let whammyDragging = false;

  // WAV recording state
  let isRecording = false;
  let recChunks = [];
  let recSamples = 0;

  // ---- Cached DOM References (ZERO querySelectorAll inside renderFrame!) ----
  const lcdCanvas = document.getElementById('fm1-lcd');
  const lcdCtx = lcdCanvas.getContext('2d', { alpha: false });
  const btnStart = document.getElementById('btn-start-song');
  const btnMutate = document.getElementById('btn-mutate');
  const btnRecWav = document.getElementById('btn-rec-wav');
  const btnMidi = document.getElementById('btn-midi');
  const statusEl = document.getElementById('audio-status');
  const vuL = document.getElementById('vu-l');
  const vuR = document.getElementById('vu-r');
  const lcdMetaLeft = document.getElementById('lcd-meta-left');
  const lcdMetaRight = document.getElementById('lcd-meta-right');
  const presetHint = document.getElementById('preset-hint');
  const altSelect = document.getElementById('alt-preset-select');
  const btnEvolve = document.getElementById('btn-evolve-toggle');
  const chainLabel = document.getElementById('chain-mode-label');
  const chainNodes = document.getElementById('chain-nodes');
  const songBadge = document.getElementById('song-mode-badge');
  const btnKbdLatch = document.getElementById('btn-kbd-latch');
  const btnStrumPad = document.getElementById('btn-strum-pad');

  const subK = [
    document.getElementById('sub-k1'),
    document.getElementById('sub-k2'),
    document.getElementById('sub-k3'),
    document.getElementById('sub-k4')
  ];
  const subEnc1 = document.getElementById('sub-enc-1');

  const hwBtnEls = Array.from(document.querySelectorAll('.hw-btn')).map(el => ({
    el, id: Number(el.dataset.btn)
  }));
  const styleChipEls = Array.from(document.querySelectorAll('#style-chips .chip')).map(el => ({
    el, v: Number(el.dataset.preset)
  }));
  const genChipEls = Array.from(document.querySelectorAll('#gen-chips .chip')).map(el => ({
    el, v: Number(el.dataset.gen)
  }));
  const songChipEls = Array.from(document.querySelectorAll('#song-chips .chip')).map(el => ({
    el, v: Number(el.dataset.song)
  }));
  const gtrChipEls = Array.from(document.querySelectorAll('#gtr-chips .chip')).map(el => ({
    el, v: Number(el.dataset.gtr)
  }));
  const revChipEls = Array.from(document.querySelectorAll('#rev-chips .chip')).map(el => ({
    el, v: Number(el.dataset.rev)
  }));
  const tremChipEls = Array.from(document.querySelectorAll('#trem-chips .chip')).map(el => ({
    el, v: Number(el.dataset.trem)
  }));

  /* v2.0 Workbench DOM refs */
  const NOTE_PC = ['C', 'C#', 'D', 'D#', 'E', 'F', 'F#', 'G', 'G#', 'A', 'A#', 'B'];
  const PAD_SPEC = [
    { off: 0, tag: 'add9', deg: 'I' },
    { off: 4, tag: 'm9',   deg: 'iii' },
    { off: 5, tag: 'maj7', deg: 'IV' },
    { off: 7, tag: 'sus4', deg: 'V' },
    { off: 9, tag: 'm11',  deg: 'vi' },
    { off: 10, tag: '6/9', deg: 'bVII' }
  ];
  const SCENE_NAMES = ['AUTO FORM', 'VERSE', 'WALL!', 'BRIDGE'];
  const LEAD_VOICE_NAMES = ['DREAM OOH', 'HAZE AAH', 'CHOIR AHH', 'ANGEL VOX', 'SOFT HUM', 'DUSK VOX', 'VELVET OH', 'SIGH ECHO'];
  const LEAD_OCT_NAMES = ['LOW -1', 'MID 0', 'HIGH +1'];
  const DKIT_NAMES = ['SHOEGAZE KIT', 'TAPE LOOP', 'TAMB + SHAKER', 'SUBMERGED', 'LIVE ROOM', 'BRONZE WASH', 'SLAM ROOM', 'THUNDER WALL'];
  const GRV_NAMES = ['AUTO', 'DRIVE', 'HALF-TIME', 'MOTORIK', 'BAGGY', 'FLOOR TOMS', 'BLAST', 'BALLAD', "LOOP '91"];
  const FILL_NAMES = ['PHRASE', 'OFF', 'EVERY 4', 'BUSY'];
  const FORM_NAMES = ['SONG', 'SLOW BUILD', 'TWO PEAKS', 'DRONE'];
  const dgrvVal = document.getElementById('dgrv-val');
  const dgrvChipEls = Array.from(document.querySelectorAll('#dgrv-chips .chip')).map(el => ({ el, v: Number(el.dataset.dgrv) }));
  const dfillVal = document.getElementById('dfill-val');
  const dfillChipEls = Array.from(document.querySelectorAll('#dfill-chips .chip')).map(el => ({ el, v: Number(el.dataset.dfill) }));
  const formReadout = document.getElementById('form-readout');
  const dkitVal = document.getElementById('dkit-val');
  const dkitChipEls = Array.from(document.querySelectorAll('#dkit-chips .chip')).map(el => ({
    el, v: Number(el.dataset.dkit)
  }));
  const rigLeadVal = document.getElementById('rig-lead-val');
  const leadVoiceChipEls = Array.from(document.querySelectorAll('#lead-voice-chips .chip')).map(el => ({
    el, v: Number(el.dataset.lv)
  }));
  const leadOctChipEls = Array.from(document.querySelectorAll('#lead-oct-chips .chip')).map(el => ({
    el, v: Number(el.dataset.lo)
  }));
  const selRootKey = document.getElementById('sel-root-key');
  const sceneBadge = document.getElementById('scene-badge');
  const pbStatus = document.getElementById('pb-status');
  const btnShareRig = document.getElementById('btn-share-rig');
  const chordPadEls = Array.from(document.querySelectorAll('#chord-pads .pad-btn')).map(el => ({
    el, p: Number(el.dataset.pad), strong: el.querySelector('strong')
  }));
  const sceneChipEls = Array.from(document.querySelectorAll('#scene-chips .chip')).map(el => ({
    el, v: Number(el.dataset.scene)
  }));
  const stompChipEls = Array.from(document.querySelectorAll('#stomp-chips .stomp')).map(el => ({
    el, v: Number(el.dataset.byp)
  }));
  const PID_TO_STATE = { 0: 17, 1: 31, 2: 32, 3: 33, 4: 34, 5: 35, 6: 36, 7: 37, 8: 38, 9: 39, 10: 40, 11: 4, 17: 46 };
  const pbSliderEls = Array.from(document.querySelectorAll('.pb-sl')).map(el => {
    const pid = Number(el.dataset.pid);
    const field = el.closest('.slider-field');
    const lbl = (field && field.querySelector('strong')) || document.getElementById(`lbl-p-${pid}`);
    return { el, pid, stIdx: PID_TO_STATE[pid], lbl, isBpm: pid === 11, last: -1 };
  });
  const CUSTOM_CHORD_PALETTE = [
    { off: 0,  tag: 'add9', deg: 'I' },
    { off: 2,  tag: 'm9',   deg: 'ii' },
    { off: 4,  tag: 'm9',   deg: 'iii' },
    { off: 5,  tag: 'maj7', deg: 'IV' },
    { off: 7,  tag: 'sus4', deg: 'V' },
    { off: 9,  tag: 'm11',  deg: 'vi' },
    { off: 10, tag: '6/9',  deg: 'bVII' },
    { off: 0,  tag: 'maj9', deg: 'I' }
  ];
  const customChSels = Array.from(document.querySelectorAll('.custom-ch-sel'));
  const customProgVals = [0, 3, 4, 7];
  function updateChordPadLabels(rk) {
    for (const c of chordPadEls) {
      const sp = PAD_SPEC[c.p];
      if (sp && c.strong) c.strong.textContent = NOTE_PC[(rk + sp.off) % 12] + sp.tag;
    }
    for (let s = 0; s < customChSels.length; s++) {
      const sel = customChSels[s];
      sel.innerHTML = CUSTOM_CHORD_PALETTE.map((cp, idx) =>
        `<option value="${idx}">B${s + 1}: ${NOTE_PC[(rk + cp.off) % 12]}${cp.tag} (${cp.deg})</option>`
      ).join('');
      sel.value = String(customProgVals[s]);
    }
  }

  // Rig readouts & sliders
  const rigGtrVal = document.getElementById('rig-gtr-val');
  const rigRevVal = document.getElementById('rig-rev-val');
  const rigTremVal = document.getElementById('rig-trem-val');
  const slRevMix = document.getElementById('sl-rev-mix');
  const slRevTime = document.getElementById('sl-rev-time');
  const lblRevMix = document.getElementById('lbl-rev-mix');
  const lblRevTime = document.getElementById('lbl-rev-time');
  const slTremDepth = document.getElementById('sl-trem-depth');
  const slTremRate = document.getElementById('sl-trem-rate');
  const lblTremDepth = document.getElementById('lbl-trem-depth');
  const lblTremRate = document.getElementById('lbl-trem-rate');

  // Whammy bar, Feedback Swell, Song Timeline & Saved Rigs DOM
  const whammyStage = document.getElementById('whammy-stage');
  const whammyArm = document.getElementById('whammy-arm');
  const whammyBadge = document.getElementById('whammy-badge');
  const whammyReadout = document.getElementById('whammy-readout');
  const btnWhammyDip = document.getElementById('btn-whammy-dip');
  const btnFbSwell = document.getElementById('btn-fb-swell');
  const btnWhammyLatch = document.getElementById('btn-whammy-latch');
  const formSegEls = Array.from(document.querySelectorAll('#form-timeline .form-seg')).map(el => ({
    el, sec: Number(el.dataset.jump), fill: el.querySelector('.seg-fill')
  }));
  const savedRigsList = document.getElementById('saved-rigs-list');
  const btnSaveRig = document.getElementById('btn-save-rig');
  const btnExportRigs = document.getElementById('btn-export-rigs');
  const btnImportRigs = document.getElementById('btn-import-rigs');
  const seqGridEl = document.getElementById('seq-grid');
  const seqCells = [];

  // ---- Command Dispatch (works identically on Idle, AudioWorklet, or ScriptProcessor) ----
  function applyLocalCmd(m) {
    const w = mainWasm;
    if (!w) return;
    switch (m.cmd) {
      case 'keys': w.wasm_set_keys(m.v >>> 0); break;
      case 'btn': w.wasm_set_btn(m.id, m.down); break;
      case 'enc': w.wasm_turn_enc(m.id, m.d); break;
      case 'master': w.wasm_set_master(m.v); break;
      case 'preset': w.wasm_select_preset(m.v); break;
      case 'song': w.wasm_load_preset_song(m.v); break;
      case 'cueSong': w.wasm_cue_preset_song(m.v); break;
      case 'jumpSec': w.wasm_jump_section(m.v >>> 0); break;
      case 'customChord': w.wasm_set_custom_chord(m.slot >>> 0, m.v >>> 0); break;
      case 'customProgOn': w.wasm_set_custom_prog_on(m.v ? 1 : 0); break;
      case 'setStep': w.wasm_set_step(m.r >>> 0, m.s >>> 0, m.v >>> 0); break;
      case 'liveLead': w.wasm_set_live_lead(m.v ? 1 : 0); break;
      case 'seqSlot': w.wasm_select_seq_slot(m.v >>> 0); break;
      case 'clearSeqSlot': w.wasm_clear_seq_slot(m.v >>> 0); break;
      case 'seqMode': w.wasm_set_seq_mode(m.v >>> 0); break;
      case 'userSeqMode': w.wasm_set_user_seq_mode(m.v ? 1 : 0); break;
      case 'seqBacking': w.wasm_set_seq_backing(m.v ? 1 : 0); break;
      case 'seqRateDiv': w.wasm_set_seq_rate_div(m.v ? 1 : 0); break;
      case 'seqTie': w.wasm_seq_record_tie(); break;
      case 'seqBackspace': w.wasm_seq_backspace(); break;
      case 'seqCopySlot': w.wasm_seq_copy_slot(m.v >>> 0); break;
      case 'seqSetStep': w.wasm_seq_set_step(m.idx >>> 0, m.v | 0); break;
      case 'chainPush': w.wasm_seq_chain_push(m.v >>> 0); break;
      case 'chainPop': w.wasm_seq_chain_pop(); break;
      case 'chainClear': w.wasm_seq_chain_clear(); break;
      case 'secMap': w.wasm_seq_set_sec_map(m.sec >>> 0, m.v >>> 0); break;
      case 'dumpSeqSong': {
        const clen = w.wasm_get_state(65) >>> 0;
        const chain = [];
        for (let i = 0; i < clen; i++) chain.push(w.wasm_get_seq_chain_item(i) & 7);
        const smap = [0,1,2,3].map(i => w.wasm_get_seq_sec_map(i) >>> 0);
        renderAndSaveSeqSong({ mode: w.wasm_get_state(62) >>> 0, backing: w.wasm_get_state(63) >>> 0, chain, smap });
        break;
      }
      case 'restoreSeqSlots':
        if (Array.isArray(m.slots)) {
          for (let sl = 0; sl < Math.min(8, m.slots.length); sl++) {
            const o = m.slots[sl];
            if (o && Array.isArray(o.notes)) {
              const len = o.len >>> 0;
              for (let k = 0; k < 32; k++) w.wasm_set_seq_slot_note(sl, k, (o.notes[k] | 0), len);
              if (typeof o.rate === 'number') w.wasm_set_seq_slot_rate(sl, o.rate ? 1 : 0);
            }
          }
        }
        break;
      case 'dumpSeqSlots': {
        const slots = [];
        for (let sl = 0; sl < 8; sl++) {
          const len = w.wasm_get_seq_slot_len(sl) >>> 0;
          const rate = w.wasm_get_seq_slot_rate(sl) >>> 0;
          const notes = [];
          for (let k = 0; k < 32; k++) notes.push(w.wasm_get_seq_slot_note(sl, k) | 0);
          slots.push({ len, rate, notes });
        }
        saveSeqSlotsToStorage(slots);
        break;
      }
      case 'dumpMidi': {
        const bpm = w.wasm_get_state(4) >>> 0;
        const userMode = w.wasm_get_state(68) >>> 0;
        const seqMode = w.wasm_get_state(62) >>> 0;
        const backing = w.wasm_get_state(63) >>> 0;
        const activeSlot = w.wasm_get_state(59) & 7;
        const clen = w.wasm_get_state(65) >>> 0;
        const chain = [];
        for (let i = 0; i < clen; i++) chain.push(w.wasm_get_seq_chain_item(i) & 7);
        const smap = [0,1,2,3].map(i => w.wasm_get_seq_sec_map(i) >>> 0);
        const slots = [];
        for (let sl = 0; sl < 8; sl++) {
          const len = w.wasm_get_seq_slot_len(sl) >>> 0;
          const rate = w.wasm_get_seq_slot_rate(sl) >>> 0;
          const notes = [];
          for (let k = 0; k < 32; k++) notes.push(w.wasm_get_seq_slot_note(sl, k) | 0);
          slots.push({ len, rate, notes });
        }
        const chords = [];
        const genLead = [];
        for (let b = 0; b < 4; b++) {
          const cv = [];
          for (let v = 0; v < 5; v++) { const mn = w.wasm_get_song_chord_midi(b, v) >>> 0; if (mn) cv.push(mn); }
          chords.push(cv);
          for (let s = 0; s < 16; s++) genLead.push(w.wasm_get_song_lead_note(b, s) | 0);
        }
        exportMidiFromDump({ bpm, userMode, seqMode, backing, activeSlot, chain, smap, slots, chords, genLead });
        break;
      }
      case 'gen': w.wasm_select_gen(m.v); break;
      case 'evolve': w.wasm_toggle_evolve(); break;
      case 'fxOrder': w.wasm_set_fx_order(m.v); break;
      case 'guitar': w.wasm_set_guitar(m.v); break;
      case 'revMode': w.wasm_set_rev_mode(m.v); break;
      case 'revTime': w.wasm_set_rev_time(m.v); break;
      case 'revMix': w.wasm_set_rev_mix(m.v); break;
      case 'trem': w.wasm_set_trem(m.d, m.r, m.s); break;
      case 'whammy': w.wasm_set_whammy(m.v | 0); break;
      case 'strum': w.wasm_strum_chord(m.down ? 1 : 0); break;
      case 'bypass': w.wasm_set_bypass(m.v >>> 0); break;
      case 'scene': w.wasm_set_scene(m.v >>> 0); break;
      case 'pad': w.wasm_chord_pad(m.p >>> 0, m.down ? 1 : 0); break;
      case 'param': w.wasm_set_param(m.id >>> 0, m.v >>> 0); break;
      case 'leadVoice': w.wasm_set_lead_voice(m.v >>> 0); break;
      case 'leadOct': w.wasm_set_lead_oct(m.v >>> 0); break;
      case 'drumKit': w.wasm_set_drum_kit(m.v >>> 0); break;
      case 'drumGroove': w.wasm_set_drum_groove(m.v >>> 0); break;
      case 'drumFill': w.wasm_set_drum_fill(m.v >>> 0); break;
      case 'punch': w.wasm_set_punch(m.v >>> 0); break;
      case 'play': w.wasm_toggle_play(); break;
      case 'mutate': w.wasm_mutate(); break;
      case 'midi': w.wasm_midi_in(m.s, m.d1, m.d2); break;
    }
  }

  function sendCmd(m) {
    if (engineMode === 'worklet' && workletNode) {
      workletNode.port.postMessage(m);
    } else if (engineMode === 'starting') {
      preStartQueue.push(m);
      applyLocalCmd(m);
    } else {
      applyLocalCmd(m);
      if (engineMode === 'idle') preStartQueue.push(m);
    }
  }

  // ---- Build 27-Key FM-1 Silicone Keyboard DOM ----
  const keyEls = [];
  function buildKeyboard() {
    const kb = document.getElementById('fm1-keyboard');
    kb.innerHTML = '';
    let whiteIdx = 0;
    const whiteCount = 16;
    for (let k = 0; k < 27; k++) {
      const el = document.createElement('div');
      const black = IS_BLACK(k);
      el.className = black ? 'bkey' : 'wkey';
      el.dataset.key = String(k);
      el.innerHTML = `<span class="kled"></span><span>${black ? '' : KEY_NAMES[k]}</span>`;
      if (black) {
        const leftPct = (whiteIdx / whiteCount) * 100 - (100 / whiteCount) * 0.31;
        el.style.left = `${leftPct.toFixed(3)}%`;
      } else {
        whiteIdx++;
      }
      el.addEventListener('pointerdown', e => {
        e.preventDefault();
        ensureAudio();
        if (kbdLatchOn) {
          latchedKeysMask ^= (1 << k);
          syncKeys();
          return;
        }
        try { el.setPointerCapture(e.pointerId); } catch {}
        mouseKeysMask |= (1 << k);
        syncKeys();
      });
      const release = () => {
        if (mouseKeysMask & (1 << k)) {
          mouseKeysMask &= ~(1 << k);
          syncKeys();
        }
      };
      el.addEventListener('pointerup', release);
      el.addEventListener('pointercancel', release);
      kb.appendChild(el);
      keyEls[k] = el;
    }
  }

  function syncKeys() {
    sendCmd({ cmd: 'keys', v: (mouseKeysMask | kbdKeysMask | latchedKeysMask) >>> 0 });
  }

  function b64ToU8(b64) {
    const bin = atob(b64);
    const u8 = new Uint8Array(bin.length);
    for (let i = 0; i < bin.length; i++) u8[i] = bin.charCodeAt(i);
    return u8;
  }
  async function gunzipB64(b64) {
    const ds = new DecompressionStream('gzip');
    const stream = new Blob([b64ToU8(b64)]).stream().pipeThrough(ds);
    return await new Response(stream).arrayBuffer();
  }

  // ---- Load WASM Bytes (Gzipped Base64 inline for standalone HTML or fetch) ----
  async function loadWasmBytes() {
    if (window.GAZE_WASM_GZ_B64) return await gunzipB64(window.GAZE_WASM_GZ_B64);
    if (window.GAZE_WASM_B64) return b64ToU8(window.GAZE_WASM_B64).buffer;
    const resp = await fetch('gaze-fm1.wasm');
    if (!resp.ok) throw new Error(`HTTP ${resp.status}`);
    return await resp.arrayBuffer();
  }

  async function initWasm() {
    try {
      wasmBytesBuf = await loadWasmBytes();
      const { instance } = await WebAssembly.instantiate(wasmBytesBuf.slice(0), {});
      mainWasm = instance.exports;
      mainMem = mainWasm.memory;
      mainWasm.wasm_init();
      mainWasm.wasm_set_master(masterVol);
      mainWasm.wasm_step(0);
      renderLocalSnapshot();
      statusEl.textContent = 'WASM Ready · Click Play or any key';
      requestAnimationFrame(fallbackUiLoop);
    } catch (err) {
      statusEl.textContent = 'WASM load error: ' + err.message;
      console.error(err);
    }
  }

  // ---- Fallback ScriptProcessorNode (4096-sample ~92ms ring buffer if AudioWorklet blocked) ----
  const FIFO_CAP = 8192;
  const FIFO_MASK = FIFO_CAP - 1;
  const fifoL = new Float32Array(FIFO_CAP);
  const fifoR = new Float32Array(FIFO_CAP);
  let fifoWrite = 0;
  let fifoReadPos = 0.0;

  function fillFallbackFifo(minAvailable) {
    while ((fifoWrite - fifoReadPos) < minAvailable) {
      const chunk = 256;
      const ptr = mainWasm.wasm_audio_process(chunk);
      const i16 = new Int16Array(mainMem.buffer, ptr, chunk * 2);
      for (let i = 0; i < chunk; i++) {
        const w = (fifoWrite + i) & FIFO_MASK;
        fifoL[w] = i16[i * 2] / 32768;
        fifoR[w] = i16[i * 2 + 1] / 32768;
      }
      fifoWrite += chunk;
      if (isRecording) {
        recChunks.push(new Int16Array(i16));
        recSamples += chunk;
      }
    }
  }

  function startScriptFallback() {
    const ctxRate = audioCtx.sampleRate;
    const step = 44100 / ctxRate;
    fifoWrite = 0;
    fifoReadPos = 0.0;
    scriptNode = audioCtx.createScriptProcessor(4096, 0, 2);
    scriptNode.onaudioprocess = ev => {
      const outL = ev.outputBuffer.getChannelData(0);
      const outR = ev.outputBuffer.getChannelData(1);
      const outLen = outL.length;
      fillFallbackFifo(Math.ceil(outLen * step) + 4);
      if (Math.abs(step - 1.0) < 1e-5) {
        let r = Math.floor(fifoReadPos);
        for (let i = 0; i < outLen; i++) {
          const idx = r & FIFO_MASK;
          outL[i] = fifoL[idx];
          outR[i] = fifoR[idx];
          r++;
        }
        fifoReadPos = r;
      } else {
        let rp = fifoReadPos;
        for (let i = 0; i < outLen; i++) {
          const i0 = Math.floor(rp);
          const frac = rp - i0;
          const a = i0 & FIFO_MASK;
          const b = (i0 + 1) & FIFO_MASK;
          outL[i] = fifoL[a] + (fifoL[b] - fifoL[a]) * frac;
          outR[i] = fifoR[a] + (fifoR[b] - fifoR[a]) * frac;
          rp += step;
        }
        fifoReadPos = rp;
      }
      if (fifoReadPos > 1048576) {
        const shift = Math.floor(fifoReadPos / FIFO_CAP) * FIFO_CAP;
        fifoReadPos -= shift;
        fifoWrite -= shift;
      }
    };
    scriptNode.connect(audioCtx.destination);
    engineMode = 'script';
    preStartQueue.length = 0;
    statusEl.textContent = `Audio Live · ${ctxRate} Hz Stereo`;
  }

  function ensureAudio() {
    if (!wasmBytesBuf || !mainWasm) return;
    if (!audioCtx) {
      const AC = window.AudioContext || window.webkitAudioContext;
      try {
        audioCtx = new AC({ sampleRate: 44100, latencyHint: 'playback' });
      } catch {
        audioCtx = new AC();
      }
      engineMode = 'starting';

      if (audioCtx.audioWorklet) {
        const blob = new Blob([WORKLET_CODE], { type: 'application/javascript' });
        const url = URL.createObjectURL(blob);
        audioCtx.audioWorklet.addModule(url).then(() => {
          URL.revokeObjectURL(url);
          const wasmCopy = wasmBytesBuf.slice(0);
          workletNode = new AudioWorkletNode(audioCtx, 'gaze-audio-worklet', {
            numberOfInputs: 0,
            numberOfOutputs: 1,
            outputChannelCount: [2],
            processorOptions: { wasmBytes: wasmCopy, masterVol }
          });
          workletNode.port.onmessage = ev => {
            const d = ev.data;
            if (d.type === 'ready') {
              engineMode = 'worklet';
              while (preStartQueue.length) {
                workletNode.port.postMessage(preStartQueue.shift());
              }
              if (isRecording) workletNode.port.postMessage({ cmd: 'rec', on: true });
              statusEl.textContent = `AudioWorklet Live · ${d.sampleRate} Hz Stereo`;
            } else if (d.type === 'frame') {
              paintFrame(d.rgba, d.ledsLo, d.ledsHi, d.glowLo, d.glowHi, d.state);
            } else if (d.type === 'seqSlotsDump') {
              saveSeqSlotsToStorage(d.slots);
            } else if (d.type === 'seqSongDump') {
              renderAndSaveSeqSong(d);
            } else if (d.type === 'midiDump') {
              exportMidiFromDump(d);
            } else if (d.type === 'pcm' && isRecording) {
              recChunks.push(d.pcm);
              recSamples += d.pcm.length / 2;
            } else if (d.type === 'error') {
              console.warn('Worklet error, falling back:', d.message);
              startScriptFallback();
            }
          };
          workletNode.connect(audioCtx.destination);
        }).catch(() => {
          URL.revokeObjectURL(url);
          startScriptFallback();
        });
      } else {
        startScriptFallback();
      }
    }
    if (audioCtx.state === 'suspended') {
      audioCtx.resume();
    }
  }

  // ---- Zero-GC Canvas + Dirty-Checked UI Painter ----
  let cachedImg = null;
  let lastRenderMs = 0;

  function paintFrame(rgba, ledsLo, ledsHi, glowLo, glowHi, st) {
    if (!cachedImg) cachedImg = lcdCtx.createImageData(240, 240);
    cachedImg.data.set(rgba);
    lcdCtx.putImageData(cachedImg, 0, 0);

    // Sync 14 panel button LEDs (cached array)
    for (let i = 0; i < hwBtnEls.length; i++) {
      const { el, id } = hwBtnEls[i];
      const on = ((ledsLo >>> id) & 1) === 1;
      const gl = ((glowLo >>> id) & 1) === 1;
      el.classList.toggle('led-on', on);
      el.classList.toggle('led-glow', !on && gl);
    }

    // Sync 27 key LEDs
    const heldMask = (mouseKeysMask | kbdKeysMask | latchedKeysMask) >>> 0;
    for (let k = 0; k < 27; k++) {
      const ledId = 14 + k;
      const on = ledId < 32 ? (((ledsLo >>> ledId) & 1) === 1) : (((ledsHi >>> (ledId - 32)) & 1) === 1);
      const gl = ledId < 32 ? (((glowLo >>> ledId) & 1) === 1) : (((glowHi >>> (ledId - 32)) & 1) === 1);
      const userHeld = ((heldMask >>> k) & 1) === 1;
      keyEls[k].classList.toggle('active', userHeld || on);
      keyEls[k].classList.toggle('song-lit', !userHeld && !on && gl);
    }

    liveState.set(st);

    // VU meters
    vuL.style.width = `${Math.min(100, (st[14] / 32768) * 118).toFixed(1)}%`;
    vuR.style.width = `${Math.min(100, (st[15] / 32768) * 118).toFixed(1)}%`;

    const page = st[0], preset = st[1], style = st[2], algo = st[3], bpm = st[4],
          playing = st[5], gen = st[8], evolve = st[9], fxOrder = st[10],
          seed = st[11], presetSong = st[20],
          guitar = st[21], revMode = st[22], revTime = st[23], revMix = st[24],
          tremDepth = st[25], tremRate = st[26], tremShape = st[27];

    if (page !== lastState.page) {
      lastState.page = page;
      const kLabels = PAGE_KNOB_LABELS[page] || PAGE_KNOB_LABELS[0];
      for (let i = 0; i < 4; i++) subK[i].textContent = kLabels[i];
    }
    if (algo !== lastState.algo) {
      lastState.algo = algo;
      subEnc1.textContent = `ALGO ${algo + 1}`;
    }
    if (preset !== lastState.preset) {
      lastState.preset = preset;
      lcdMetaLeft.textContent = PRESET_NAMES[preset] || '01 LOVELORN';
      if (Number(altSelect.value) !== preset) altSelect.value = String(preset);
      for (const c of styleChipEls) c.el.classList.toggle('active', c.v === preset);
    }
    if (style !== lastState.style) {
      lastState.style = style;
      presetHint.textContent = `Style: ${STYLE_NAMES[style] || 'LOVELORN'}`;
    }
    if (fxOrder !== lastState.fxOrder || bpm !== lastState.bpm) {
      lastState.bpm = bpm;
      lcdMetaRight.textContent = `${fxOrder ? 'POST-FUZZ' : 'PRE-FUZZ'} · ${bpm} BPM`;
    }
    if (fxOrder !== lastState.fxOrder) {
      lastState.fxOrder = fxOrder;
      chainLabel.textContent = fxOrder
        ? 'Active Routing: INDIE POST-FUZZ (Fuzz → Cab → Reverse + 5s Hall)'
        : 'Active Routing: CRIMSON WASH (5s Hall + 690ms Reverse → Fuzz → Cab)';
      if (chainNodes && chainNodes.children.length === 6) {
        const ch = chainNodes.children;
        ch[0].style.order = '1';
        ch[1].style.order = fxOrder ? '4' : '2';
        ch[2].style.order = fxOrder ? '2' : '3';
        ch[3].style.order = fxOrder ? '3' : '4';
        ch[4].style.order = '5';
        ch[5].style.order = '6';
      }
    }
    if (playing !== lastState.playing) {
      lastState.playing = playing;
      btnStart.textContent = playing ? 'Stop Song' : 'Play Shoegaze';
      btnStart.classList.toggle('playing', playing === 1);
    }
    if (evolve !== lastState.evolve) {
      lastState.evolve = evolve;
      btnEvolve.textContent = evolve ? 'EVOLVE: ON' : 'EVOLVE: OFF';
      btnEvolve.classList.toggle('active', evolve === 1);
    }
    if (gen !== lastState.gen) {
      lastState.gen = gen;
      for (const c of genChipEls) c.el.classList.toggle('active', c.v === gen);
    }
    if (presetSong !== lastState.presetSong || seed !== lastState.seed) {
      lastState.presetSong = presetSong;
      lastState.seed = seed;
      if (songBadge) {
        songBadge.textContent = presetSong < PRESET_SONG_TITLES.length
          ? PRESET_SONG_TITLES[presetSong]
          : `GENERATED SONG #${String(seed).padStart(2, '0')}`;
      }
      for (const c of songChipEls) c.el.classList.toggle('active', c.v === presetSong);
    }

    // Sync Guitar Rig, Reverse Reverb & Analog Amp Tremolo UI
    if (guitar !== lastState.guitar) {
      lastState.guitar = guitar;
      rigGtrVal.textContent = GTR_NAMES[guitar] || 'GLIDEMASTER';
      for (const c of gtrChipEls) c.el.classList.toggle('active', c.v === guitar);
    }
    if (revMode !== lastState.revMode || revTime !== lastState.revTime) {
      lastState.revMode = revMode;
      lastState.revTime = revTime;
      const ms = Math.round(154 + (revTime * 535) / 100);
      rigRevVal.textContent = `${REV_NAMES[revMode] || 'GATE REV'} · ${ms} ms`;
      lblRevTime.textContent = `${ms} ms`;
      if (document.activeElement !== slRevTime) slRevTime.value = String(revTime);
      for (const c of revChipEls) c.el.classList.toggle('active', c.v === revMode);
    }
    if (revMix !== lastState.revMix) {
      lastState.revMix = revMix;
      lblRevMix.textContent = `${revMix}%`;
      if (document.activeElement !== slRevMix) slRevMix.value = String(revMix);
    }
    if (tremDepth !== lastState.tremDepth || tremRate !== lastState.tremRate || tremShape !== lastState.tremShape) {
      lastState.tremDepth = tremDepth;
      lastState.tremRate = tremRate;
      lastState.tremShape = tremShape;
      const hz = (1.03 + tremRate * 0.125).toFixed(1);
      rigTremVal.textContent = `${TREM_NAMES[tremShape] || 'SINE'} · ${tremDepth}%`;
      lblTremDepth.textContent = `${tremDepth}%`;
      lblTremRate.textContent = `${hz} Hz`;
      if (document.activeElement !== slTremDepth) slTremDepth.value = String(tremDepth);
      if (document.activeElement !== slTremRate) slTremRate.value = String(tremRate);
      for (const c of tremChipEls) c.el.classList.toggle('active', c.v === tremShape);
    }

    /* v2.0 Bi-directional sync: Key + Chord Pad labels, Scenes, Pedalboard Stomps, Live Mix Sliders */
    const rootKey = st[12], bypassMask = st[29], scene = st[30];
    if (rootKey !== lastState.rootKey) {
      lastState.rootKey = rootKey;
      if (selRootKey && document.activeElement !== selRootKey) selRootKey.value = String(rootKey);
      updateChordPadLabels(rootKey);
    }
    if (scene !== lastState.scene) {
      lastState.scene = scene;
      if (sceneBadge) sceneBadge.textContent = SCENE_NAMES[scene] || 'AUTO FORM';
      for (const c of sceneChipEls) c.el.classList.toggle('active', c.v === scene);
    }
    if (bypassMask !== lastState.bypass) {
      lastState.bypass = bypassMask;
      let activeCnt = 0;
      for (const c of stompChipEls) {
        const on = ((bypassMask >> c.v) & 1) === 0;
        if (on) activeCnt++;
        c.el.classList.toggle('active', on);
      }
      if (pbStatus) pbStatus.textContent = activeCnt === 7 ? 'ALL 7 PEDALS ACTIVE' : `${activeCnt} / 7 PEDALS ACTIVE`;
    }
    const leadVoice = st[43], leadOct = st[44];
    if (leadVoice !== lastState.leadVoice || leadOct !== lastState.leadOct) {
      lastState.leadVoice = leadVoice;
      lastState.leadOct = leadOct;
      if (rigLeadVal) rigLeadVal.textContent = `${LEAD_VOICE_NAMES[leadVoice] || 'DREAM OOH'} · ${LEAD_OCT_NAMES[leadOct] || 'MID 0'}`;
      for (const c of leadVoiceChipEls) c.el.classList.toggle('active', c.v === leadVoice);
      for (const c of leadOctChipEls) c.el.classList.toggle('active', c.v === leadOct);
    }
    const drumKit = st[45];
    if (drumKit !== lastState.drumKit) {
      lastState.drumKit = drumKit;
      if (dkitVal) dkitVal.textContent = DKIT_NAMES[drumKit] || 'TAPE LOOP';
      for (const c of dkitChipEls) c.el.classList.toggle('active', c.v === drumKit);
    }
    const drumGroove = st[75], drumFill = st[76];
    if (drumGroove !== lastState.drumGroove) {
      lastState.drumGroove = drumGroove;
      if (dgrvVal) dgrvVal.textContent = GRV_NAMES[drumGroove] || 'AUTO';
      for (const c of dgrvChipEls) c.el.classList.toggle('active', c.v === drumGroove);
    }
    if (drumFill !== lastState.drumFill) {
      lastState.drumFill = drumFill;
      if (dfillVal) dfillVal.textContent = FILL_NAMES[drumFill] || 'PHRASE';
      for (const c of dfillChipEls) c.el.classList.toggle('active', c.v === drumFill);
    }
    /* v0.95 Song Form Timeline: the section playing, how far through its part, and the whole form */
    const curSec = st[6], curBar = st[7];
    const partBar = st[71], partLen = st[72] || 1, formPart = st[73], formParts = st[74], formTpl = st[77], formBars = st[78], partFlags = st[79];
    if (formSegEls.length === 4) {
      for (const fs of formSegEls) {
        fs.el.classList.toggle('active', fs.sec === curSec);
        if (fs.fill) {
          const pct = (playing && fs.sec === curSec) ? Math.min(100, Math.round(((partBar + 1) / partLen) * 100)) : 0;
          fs.fill.style.width = `${pct}%`;
        }
      }
    }
    if (formReadout) {
      const secName = ['INTRO', 'VERSE', 'WALL!', 'HAZE'][curSec & 3];
      const tag = (partFlags & 2) ? ' (last chorus)' : (partFlags & 8) ? ' (outro)' : (partFlags & 4) ? ' (bridge)' : (partFlags & 1) ? ' 2' : '';
      const txt = playing
        ? `Form: ${FORM_NAMES[formTpl] || 'SONG'} · part ${formPart + 1}/${formParts} · ${secName}${tag} · bar ${partBar + 1}/${partLen} · song bar ${curBar + 1}/${formBars}`
        : `Form: ${FORM_NAMES[formTpl] || 'SONG'} · ${formParts} parts · ${formBars} bars`;
      if (formReadout.textContent !== txt) formReadout.textContent = txt;
    }
    for (const ps of pbSliderEls) {
      const val = st[ps.stIdx];
      if (val !== ps.last) {
        ps.last = val;
        if (document.activeElement !== ps.el) ps.el.value = String(val);
        if (ps.lbl) ps.lbl.textContent = ps.isBpm ? `${val} BPM` : `${val}%`;
      }
    }
    /* Sync 16-Step Beat & Loop Studio grid cells and live playhead */
    if (seqCells.length === 5) {
      const curStep = playing ? (st[47] & 15) : -1;
      for (let r = 0; r < 5; r++) {
        const mask = st[48 + r] >>> 0;
        const rowEls = seqCells[r];
        for (let s = 0; s < 16; s++) {
          rowEls[s].classList.toggle('on', ((mask >> s) & 1) !== 0);
          rowEls[s].classList.toggle('playhead', s === curStep);
        }
      }
    }
    /* Sync Custom 4-Bar Chords & Live Lead Solo from hardware faceplate */
    const cprogOn = !!st[53];
    if (cprogOn !== lastState.cprogOn) {
      lastState.cprogOn = cprogOn;
      customProgOn = cprogOn;
      if (btnCustomProg) {
        btnCustomProg.textContent = cprogOn ? 'My Chords: ON' : 'My Chords: OFF';
        btnCustomProg.classList.toggle('active', cprogOn);
      }
    }
    const leadSolo = !!st[54];
    if (leadSolo !== lastState.leadSolo) {
      lastState.leadSolo = leadSolo;
      liveLeadOn = leadSolo;
      if (btnKbdLead) {
        btnKbdLead.textContent = leadSolo ? 'Live Lead Solo: ON' : 'Live Lead Solo: OFF';
        btnKbdLead.classList.toggle('active', leadSolo);
      }
    }
    for (let s = 0; s < 4; s++) {
      const cv = st[55 + s] & 7;
      if (cv !== customProgVals[s]) {
        customProgVals[s] = cv;
        if (customChSels[s] && document.activeElement !== customChSels[s]) {
          customChSels[s].value = String(cv);
        }
      }
    }
    /* Sync 8 Sequence Slots (S1..S8) & auto-save to localStorage on change */
    const seqSlot = st[59] & 7;
    const seqMask = st[60] & 255;
    const seqLen  = st[61] & 63;
    const seqRate = st[67] ? 1 : 0;
    const userSeq = !!st[68];
    const seqPlayPos = st[69] & 31;
    const seqRecPos  = st[70] & 31;
    if (seqSlot !== lastState.seqSlot || seqMask !== lastState.seqMask) {
      lastState.seqSlot = seqSlot;
      lastState.seqMask = seqMask;
      for (const sb of seqSlotBtns) {
        const filled = ((seqMask >> sb.v) & 1) !== 0;
        sb.el.classList.toggle('active', sb.v === seqSlot);
        sb.el.textContent = filled ? `S${sb.v + 1}•` : `S${sb.v + 1}`;
      }
      sendCmd({ cmd: 'dumpSeqSlots' });
    }
    if (seqLen !== lastState.seqLen || seqMask !== lastState.seqMaskSaved || seqRate !== lastState.seqRateSaved) {
      if (lastState.seqLen !== undefined) sendCmd({ cmd: 'dumpSeqSlots' });
      lastState.seqLen = seqLen;
      lastState.seqMaskSaved = seqMask;
      lastState.seqRateSaved = seqRate;
      if (btnSeqRate) {
        btnSeqRate.textContent = seqRate ? 'Rate: ½×' : 'Rate: 1×';
        btnSeqRate.classList.toggle('active', !!seqRate);
      }
    }
    const seqMode = st[62] % 3;
    const seqBack = !!st[63];
    const seqQ    = st[64];
    const chLen   = st[65] & 31;
    const chPos   = st[66] & 31;
    if (seqMode !== lastState.seqMode || userSeq !== lastState.userSeq) {
      lastState.seqMode = seqMode;
      lastState.userSeq = userSeq;
      for (const mb of seqModeBtns) {
        const isAct = mb.v === 'gen' ? !userSeq : (userSeq && mb.v === seqMode);
        mb.el.classList.toggle('active', isAct);
      }
    }
    if (seqBack !== lastState.seqBack) {
      lastState.seqBack = seqBack;
      if (btnSeqBacking) {
        btnSeqBacking.textContent = seqBack ? 'Backing Band: ON (+Band)' : 'Backing Band: OFF (Solo)';
        btnSeqBacking.classList.toggle('active', seqBack);
      }
    }
    if (seqQ !== lastState.seqQ) {
      lastState.seqQ = seqQ;
      if (seqQueueBadge) seqQueueBadge.textContent = seqQ < 8 ? `Queued: S${seqQ + 1}` : '';
    }
    if (chLen !== lastState.chLen || chPos !== lastState.chPos) {
      lastState.chLen = chLen;
      lastState.chPos = chPos;
      sendCmd({ cmd: 'dumpSeqSong' });
    }
    if (seqPlayPos !== lastState.seqPlayPos || seqRecPos !== lastState.seqRecPos || playing !== lastState.seqPlayHighlight) {
      lastState.seqPlayPos = seqPlayPos;
      lastState.seqRecPos = seqRecPos;
      lastState.seqPlayHighlight = playing;
      updateSeqStepHighlight(playing && userSeq ? seqPlayPos : -1, seqRecPos);
    }
  }

  const localStateBuf = new Uint32Array(STATE_N);
  function renderLocalSnapshot() {
    if (!mainWasm) return;
    const rgbaPtr = mainWasm.wasm_fb_rgba();
    const pixels = new Uint8ClampedArray(mainMem.buffer, rgbaPtr, 240 * 240 * 4);
    for (let i = 0; i < STATE_N; i++) localStateBuf[i] = mainWasm.wasm_get_state(i) >>> 0;
    paintFrame(
      pixels,
      mainWasm.wasm_leds_lo() >>> 0,
      mainWasm.wasm_leds_hi() >>> 0,
      mainWasm.wasm_glow_lo() >>> 0,
      mainWasm.wasm_glow_hi() >>> 0,
      localStateBuf
    );
  }

  function fallbackUiLoop(ts) {
    if (engineMode !== 'worklet' && mainWasm && (ts - lastRenderMs >= 33)) {
      lastRenderMs = ts;
      const nowMs = Math.floor(performance.now() - bootT0) >>> 0;
      mainWasm.wasm_step(nowMs);
      renderLocalSnapshot();
    }
    requestAnimationFrame(fallbackUiLoop);
  }

  // ---- Interactive Spring-Loaded Glide Whammy Bar ----
  function setWhammyVisual(val) {
    const clamped = Math.max(-1000, Math.min(500, Math.round(val)));
    whammyTarget = clamped;
    const st = (clamped * 3.0) / 1000;
    const sign = st > 0.04 ? '+' : '';
    whammyBadge.textContent = `${sign}${st.toFixed(1)} st`;
    whammyReadout.textContent = Math.abs(clamped) < 15
      ? 'Drag arm or hold ↓ / ↑'
      : (clamped < 0 ? `Glide dip ${st.toFixed(1)} semitones` : `Pull up +${st.toFixed(1)} semitones`);
    // Rotate arm: +500 -> -18 deg (up), 0 -> 0 deg, -1000 -> +36 deg (down)
    const deg = -(clamped / 1000) * 36;
    whammyArm.style.transform = `rotate(${deg.toFixed(1)}deg)`;
    sendCmd({ cmd: 'whammy', v: clamped });
  }

  function whammyFromPointerY(clientY) {
    const rect = whammyStage.getBoundingClientRect();
    const yNorm = Math.max(0, Math.min(1, (clientY - rect.top) / rect.height));
    // top (0.0) = +500 (+1.5 st), 1/3 (0.333) = 0 (0.0 st), bottom (1.0) = -1000 (-3.0 st)
    return Math.round(500 - yNorm * 1500);
  }

  whammyStage.addEventListener('pointerdown', e => {
    e.preventDefault();
    ensureAudio();
    whammyDragging = true;
    try { whammyStage.setPointerCapture(e.pointerId); } catch {}
    setWhammyVisual(whammyFromPointerY(e.clientY));
  });
  whammyStage.addEventListener('pointermove', e => {
    if (!whammyDragging) return;
    setWhammyVisual(whammyFromPointerY(e.clientY));
  });
  const endWhammyDrag = () => {
    if (!whammyDragging) return;
    whammyDragging = false;
    if (!whammyLatch) setWhammyVisual(0);
  };
  whammyStage.addEventListener('pointerup', endWhammyDrag);
  whammyStage.addEventListener('pointercancel', endWhammyDrag);

  // Momentary Crimson Glide Dip button
  btnWhammyDip.addEventListener('pointerdown', e => {
    e.preventDefault();
    ensureAudio();
    btnWhammyDip.classList.add('punch-active');
    setWhammyVisual(-460); // classic ~-1.4 semitone glide dip
  });
  const releaseDip = () => {
    if (btnWhammyDip.classList.contains('punch-active')) {
      btnWhammyDip.classList.remove('punch-active');
      if (!whammyLatch) setWhammyVisual(0);
    }
  };
  btnWhammyDip.addEventListener('pointerup', releaseDip);
  btnWhammyDip.addEventListener('pointerleave', releaseDip);
  btnWhammyDip.addEventListener('pointercancel', releaseDip);

  btnWhammyLatch.addEventListener('click', () => {
    whammyLatch = !whammyLatch;
    btnWhammyLatch.textContent = whammyLatch ? 'Latch: ON' : 'Latch: OFF';
    btnWhammyLatch.classList.toggle('active', whammyLatch);
    if (!whammyLatch && !whammyDragging) setWhammyVisual(0);
  });

  // Keyboard Sustain Latch toggle
  if (btnKbdLatch) {
    btnKbdLatch.addEventListener('click', () => {
      kbdLatchOn = !kbdLatchOn;
      btnKbdLatch.textContent = kbdLatchOn ? 'Key Latch: ON' : 'Key Latch: OFF';
      btnKbdLatch.classList.toggle('active', kbdLatchOn);
      if (!kbdLatchOn && latchedKeysMask) {
        latchedKeysMask = 0;
        syncKeys();
      }
    });
  }

  // Interactive Tap / Drag Electric Guitar Strum Strip
  if (btnStrumPad) {
    let strumAnchor = null;
    let strumRelTimer = null;
    const triggerStrum = () => {
      ensureAudio();
      btnStrumPad.classList.add('strumming');
      sendCmd({ cmd: 'strum', down: 1 });
      clearTimeout(strumRelTimer);
      strumRelTimer = setTimeout(() => {
        btnStrumPad.classList.remove('strumming');
        sendCmd({ cmd: 'strum', down: 0 });
      }, 950);
    };
    btnStrumPad.addEventListener('pointerdown', e => {
      e.preventDefault();
      try { btnStrumPad.setPointerCapture(e.pointerId); } catch {}
      strumAnchor = { x: e.clientX, y: e.clientY };
      triggerStrum();
    });
    btnStrumPad.addEventListener('pointermove', e => {
      if (!strumAnchor || !e.buttons) return;
      if (Math.hypot(e.clientX - strumAnchor.x, e.clientY - strumAnchor.y) >= 34) {
        strumAnchor = { x: e.clientX, y: e.clientY };
        triggerStrum();
      }
    });
    const endStrum = () => { strumAnchor = null; };
    btnStrumPad.addEventListener('pointerup', endStrum);
    btnStrumPad.addEventListener('pointercancel', endStrum);
  }

  // ---- Wire Guitar Models, 3-Mode Reverse Reverb & Analog Amp Tremolo ----
  for (const { el, v } of gtrChipEls) {
    el.addEventListener('click', () => {
      ensureAudio();
      sendCmd({ cmd: 'guitar', v });
    });
  }
  for (const { el, v } of revChipEls) {
    el.addEventListener('click', () => {
      ensureAudio();
      sendCmd({ cmd: 'revMode', v });
    });
  }
  slRevMix.addEventListener('input', () => {
    ensureAudio();
    const v = Number(slRevMix.value);
    lblRevMix.textContent = `${v}%`;
    sendCmd({ cmd: 'revMix', v });
  });
  slRevTime.addEventListener('input', () => {
    ensureAudio();
    const v = Number(slRevTime.value);
    const ms = Math.round(154 + (v * 535) / 100);
    lblRevTime.textContent = `${ms} ms`;
    sendCmd({ cmd: 'revTime', v });
  });

  function pushTrem(depth, rate, shape) {
    sendCmd({ cmd: 'trem', d: depth, r: rate, s: shape });
  }
  for (const { el, v } of tremChipEls) {
    el.addEventListener('click', () => {
      ensureAudio();
      const curD = Number(slTremDepth.value);
      const nextD = curD < 10 ? 48 : curD; // auto-raise depth if user clicks a shape while at 0%
      slTremDepth.value = String(nextD);
      pushTrem(nextD, Number(slTremRate.value), v);
    });
  }
  slTremDepth.addEventListener('input', () => {
    ensureAudio();
    const d = Number(slTremDepth.value);
    lblTremDepth.textContent = `${d}%`;
    pushTrem(d, Number(slTremRate.value), liveState[27]);
  });
  slTremRate.addEventListener('input', () => {
    ensureAudio();
    const r = Number(slTremRate.value);
    lblTremRate.textContent = `${(1.03 + r * 0.125).toFixed(1)} Hz`;
    pushTrem(Number(slTremDepth.value), r, liveState[27]);
  });

  // ---- Wire FM-1 Panel Buttons, 7 Encoders, Master Volume & Performance Deck ----
  for (const { el, id } of hwBtnEls) {
    el.addEventListener('pointerdown', e => {
      e.preventDefault();
      ensureAudio();
      el.classList.add('pressed');
      sendCmd({ cmd: 'btn', id, down: 1 });
    });
    const up = () => {
      if (el.classList.contains('pressed')) {
        el.classList.remove('pressed');
        sendCmd({ cmd: 'btn', id, down: 0 });
      }
    };
    el.addEventListener('pointerup', up);
    el.addEventListener('pointerleave', up);
    el.addEventListener('pointercancel', up);
  }

  document.querySelectorAll('.knob.enc').forEach(el => {
    const encId = Number(el.dataset.enc);
    const ind = el.querySelector('.knob-indicator');
    const applyDelta = detents => {
      if (!detents) return;
      ensureAudio();
      sendCmd({ cmd: 'enc', id: encId, d: detents });
      encAngles[encId] = (encAngles[encId] + detents * 18) % 360;
      ind.style.transform = `rotate(${encAngles[encId]}deg)`;
    };
    let dragging = false, startY = 0, accum = 0;
    el.addEventListener('pointerdown', e => {
      e.preventDefault();
      ensureAudio();
      dragging = true;
      startY = e.clientY;
      accum = 0;
      try { el.setPointerCapture(e.pointerId); } catch {}
    });
    el.addEventListener('pointermove', e => {
      if (!dragging) return;
      const dy = startY - e.clientY;
      startY = e.clientY;
      accum += dy;
      const det = Math.trunc(accum / 7);
      if (det !== 0) {
        accum -= det * 7;
        applyDelta(det);
      }
    });
    const end = () => { dragging = false; };
    el.addEventListener('pointerup', end);
    el.addEventListener('pointercancel', end);
    el.addEventListener('wheel', e => {
      e.preventDefault();
      applyDelta(e.deltaY < 0 ? 1 : -1);
    }, { passive: false });
  });

  // Master Volume Knob
  {
    const mk = document.getElementById('knob-master');
    const ind = document.getElementById('ind-master');
    const lbl = document.getElementById('lbl-master');
    const setMaster = v => {
      masterVol = Math.max(0, Math.min(100, Math.round(v)));
      const deg = -135 + (masterVol / 100) * 270;
      ind.style.transform = `rotate(${deg}deg)`;
      lbl.textContent = `${masterVol}%`;
      sendCmd({ cmd: 'master', v: masterVol });
    };
    setMaster(86);
    let dragging = false, sy = 0;
    mk.addEventListener('pointerdown', e => {
      e.preventDefault();
      ensureAudio();
      dragging = true;
      sy = e.clientY;
      try { mk.setPointerCapture(e.pointerId); } catch {}
    });
    mk.addEventListener('pointermove', e => {
      if (!dragging) return;
      setMaster(masterVol + (sy - e.clientY) * 0.7);
      sy = e.clientY;
    });
    mk.addEventListener('pointerup', () => { dragging = false; });
    mk.addEventListener('wheel', e => {
      e.preventDefault();
      setMaster(masterVol + (e.deltaY < 0 ? 4 : -4));
    }, { passive: false });
  }

  btnStart.addEventListener('click', () => {
    ensureAudio();
    sendCmd({ cmd: 'play' });
  });
  btnMutate.addEventListener('click', () => {
    ensureAudio();
    sendCmd({ cmd: 'mutate' });
  });

  for (const { el, v } of songChipEls) {
    el.addEventListener('click', () => {
      ensureAudio();
      sendCmd({ cmd: 'song', v });
    });
  }
  for (const { el, v } of styleChipEls) {
    el.addEventListener('click', () => {
      ensureAudio();
      sendCmd({ cmd: 'preset', v });
    });
  }
  altSelect.addEventListener('change', () => {
    ensureAudio();
    sendCmd({ cmd: 'preset', v: Number(altSelect.value) });
  });

  document.querySelectorAll('[data-load-play]').forEach(btn => {
    btn.addEventListener('click', () => {
      ensureAudio();
      sendCmd({ cmd: 'preset', v: Number(btn.dataset.loadPlay) });
      if (!liveState[5]) sendCmd({ cmd: 'play' });
      document.getElementById('emulator').scrollIntoView({ behavior: 'smooth' });
    });
  });

  for (const { el, v } of genChipEls) {
    el.addEventListener('click', () => {
      ensureAudio();
      sendCmd({ cmd: 'gen', v });
    });
  }
  btnEvolve.addEventListener('click', () => {
    ensureAudio();
    sendCmd({ cmd: 'evolve' });
  });

  document.getElementById('btn-toggle-chain').addEventListener('click', () => {
    ensureAudio();
    sendCmd({ cmd: 'fxOrder', v: liveState[10] ? 0 : 1 });
  });

  // Live Punch-In FX pads + latched Cloud Freeze
  const btnCloudFreeze = document.getElementById('btn-cloud-freeze');
  function syncCloudFreezeUI() {
    if (!btnCloudFreeze) return;
    const on = (activePunchMask & 128) !== 0;
    btnCloudFreeze.classList.toggle('punch-active', on);
    btnCloudFreeze.classList.toggle('active', on);
    btnCloudFreeze.textContent = on ? 'Cloud Freeze: ON (Frozen)' : 'Cloud Freeze: OFF';
  }
  if (btnCloudFreeze) {
    btnCloudFreeze.addEventListener('click', () => {
      ensureAudio();
      activePunchMask ^= 128;
      syncCloudFreezeUI();
      sendCmd({ cmd: 'punch', v: activePunchMask });
    });
  }
  document.querySelectorAll('#punch-chips .chip').forEach(chip => {
    const bit = Number(chip.dataset.punch);
    const down = e => {
      e.preventDefault();
      ensureAudio();
      activePunchMask |= bit;
      chip.classList.add('punch-active');
      sendCmd({ cmd: 'punch', v: activePunchMask });
    };
    const up = () => {
      if (activePunchMask & bit) {
        activePunchMask &= ~bit;
        chip.classList.remove('punch-active');
        sendCmd({ cmd: 'punch', v: activePunchMask });
      }
    };
    chip.addEventListener('pointerdown', down);
    chip.addEventListener('pointerup', up);
    chip.addEventListener('pointerleave', up);
    chip.addEventListener('pointercancel', up);
  });

  // Stereo 16-bit WAV Recorder
  function exportWav() {
    const dataBytes = recSamples * 4;
    const buf = new ArrayBuffer(44 + dataBytes);
    const dv = new DataView(buf);
    const ws = (off, s) => { for (let i = 0; i < s.length; i++) dv.setUint8(off + i, s.charCodeAt(i)); };
    ws(0, 'RIFF'); dv.setUint32(4, 36 + dataBytes, true);
    ws(8, 'WAVE'); ws(12, 'fmt '); dv.setUint32(16, 16, true);
    dv.setUint16(20, 1, true); dv.setUint16(22, 2, true);
    dv.setUint32(24, 44100, true); dv.setUint32(28, 44100 * 4, true);
    dv.setUint16(32, 4, true); dv.setUint16(34, 16, true);
    ws(36, 'data'); dv.setUint32(40, dataBytes, true);
    const pcmOut = new Int16Array(buf, 44);
    let offset = 0;
    for (const chunk of recChunks) {
      pcmOut.set(chunk, offset);
      offset += chunk.length;
    }
    const blob = new Blob([buf], { type: 'audio/wav' });
    const url = URL.createObjectURL(blob);
    const a = document.createElement('a');
    a.href = url;
    a.download = `gaze-fm1-session-${Date.now()}.wav`;
    a.click();
    setTimeout(() => URL.revokeObjectURL(url), 4000);
  }

  btnRecWav.addEventListener('click', () => {
    ensureAudio();
    if (!isRecording) {
      recChunks = [];
      recSamples = 0;
      isRecording = true;
      if (workletNode) workletNode.port.postMessage({ cmd: 'rec', on: true });
      btnRecWav.textContent = 'Stop & Save WAV';
      btnRecWav.classList.add('recording');
    } else {
      isRecording = false;
      if (workletNode) workletNode.port.postMessage({ cmd: 'rec', on: false });
      btnRecWav.textContent = 'Record WAV';
      btnRecWav.classList.remove('recording');
      if (recSamples > 0) exportWav();
    }
  });

  // Enhanced Web MIDI Support (Hot-Plug + Notes + Pitch Bend -> Whammy + CC 1/71/74/64/66 + MIDI Clock Sync)
  let midiClkLast = 0, midiClkCnt = 0, midiClkSum = 0;
  function bindMidiInputs(access) {
    let count = 0;
    for (const inp of access.inputs.values()) {
      if (inp.state && inp.state !== 'connected') continue;
      count++;
      inp.onmidimessage = msg => {
        const d = msg.data;
        if (!d || d.length === 0) return;
        const stByte = d[0];
        if (stByte === 0xF8) { /* 24 PPQN MIDI Clock Sync */
          const now = performance.now();
          if (midiClkLast > 0) {
            const dt = now - midiClkLast;
            if (dt > 5 && dt < 120) {
              midiClkSum += dt;
              if (++midiClkCnt >= 24) {
                const bpm = Math.max(60, Math.min(170, Math.round(60000 / midiClkSum)));
                sendCmd({ cmd: 'param', id: 11, v: bpm });
                midiClkCnt = 0; midiClkSum = 0;
              }
            }
          }
          midiClkLast = now;
          return;
        }
        if (d.length < 2) return;
        const type = stByte & 0xF0;
        if (type === 0xE0 && d.length >= 3) { /* Pitch Bend -> Glide Whammy Bar */
          const pb = ((d[2] << 7) | d[1]) - 8192;
          const wv = pb < 0 ? Math.round((pb / 8192) * 1000) : Math.round((pb / 8191) * 500);
          setWhammyVisual(wv);
        } else if (type === 0xB0 && d.length >= 3) { /* CC 1=Wash, 71=Fuzz, 74=Cab, 64=Feedback, 66=Cloud Freeze */
          const cc = d[1], v100 = Math.round((d[2] / 127) * 100);
          if (cc === 1)       sendCmd({ cmd: 'param', id: 15, v: v100 });
          else if (cc === 71) sendCmd({ cmd: 'param', id: 0,  v: v100 });
          else if (cc === 74) sendCmd({ cmd: 'param', id: 1,  v: v100 });
          else if (cc === 64) {
            if (d[2] >= 64) activePunchMask |= 64; else activePunchMask &= ~64;
            sendCmd({ cmd: 'punch', v: activePunchMask });
          } else if (cc === 66) {
            if (d[2] >= 64) activePunchMask |= 128; else activePunchMask &= ~128;
            syncCloudFreezeUI();
            sendCmd({ cmd: 'punch', v: activePunchMask });
          }
        }
        sendCmd({ cmd: 'midi', s: stByte, d1: d[1], d2: d[2] || 0 });
      };
    }
    btnMidi.textContent = count ? `MIDI (${count})` : 'No MIDI Found';
    statusEl.textContent = count ? `Connected ${count} MIDI input(s) · Clock/Bend/CC Ready` : 'No MIDI device detected';
  }
  btnMidi.addEventListener('click', async () => {
    ensureAudio();
    if (!navigator.requestMIDIAccess) {
      statusEl.textContent = 'Web MIDI not supported in this browser';
      return;
    }
    try {
      const access = await navigator.requestMIDIAccess();
      bindMidiInputs(access);
      access.onstatechange = () => bindMidiInputs(access);
    } catch {
      statusEl.textContent = 'MIDI access denied';
    }
  });

  // Computer Keyboard + Enter Strum + ArrowDown/ArrowUp Whammy Bar + Space + Shift+R
  window.addEventListener('keydown', e => {
    if (e.repeat || e.target.tagName === 'INPUT' || e.target.tagName === 'SELECT') return;
    if (e.code === 'Space') {
      e.preventDefault();
      ensureAudio();
      sendCmd({ cmd: 'play' });
      return;
    }
    if (e.code === 'Enter') {
      e.preventDefault();
      ensureAudio();
      if (btnStrumPad) btnStrumPad.classList.add('strumming');
      sendCmd({ cmd: 'strum', down: 1 });
      return;
    }
    if (e.code === 'ArrowDown') {
      e.preventDefault();
      ensureAudio();
      setWhammyVisual(-560);
      return;
    }
    if (e.code === 'ArrowUp') {
      e.preventDefault();
      ensureAudio();
      setWhammyVisual(340);
      return;
    }
    if (e.code === 'KeyR' && !e.metaKey && !e.ctrlKey && e.shiftKey) {
      e.preventDefault();
      ensureAudio();
      sendCmd({ cmd: 'mutate' });
      return;
    }
    if (e.code in QWERTY_MAP) {
      ensureAudio();
      const k = QWERTY_MAP[e.code];
      if (kbdLatchOn) {
        latchedKeysMask ^= (1 << k);
        syncKeys();
      } else {
        kbdKeysMask |= (1 << k);
        syncKeys();
      }
    }
  });
  window.addEventListener('keyup', e => {
    if (e.code === 'Enter') {
      if (btnStrumPad) btnStrumPad.classList.remove('strumming');
      sendCmd({ cmd: 'strum', down: 0 });
      return;
    }
    if ((e.code === 'ArrowDown' || e.code === 'ArrowUp') && !whammyLatch) {
      setWhammyVisual(0);
      return;
    }
    if (e.code in QWERTY_MAP && !kbdLatchOn) {
      kbdKeysMask &= ~(1 << QWERTY_MAP[e.code]);
      syncKeys();
    }
  });

  // Standalone single-file HTML support for downloading embedded gaze-fm1.fwsc
  const b1 = document.getElementById('top-dl-btn');
  const b2 = document.getElementById('bottom-dl-btn');
  if (window.GAZE_FWSC_GZ_B64 || window.GAZE_FWSC_B64) {
    const dlHandler = async e => {
      e.preventDefault();
      const buf = window.GAZE_FWSC_GZ_B64
        ? await gunzipB64(window.GAZE_FWSC_GZ_B64)
        : b64ToU8(window.GAZE_FWSC_B64).buffer;
      const blob = new Blob([buf], { type: 'application/octet-stream' });
      const url = URL.createObjectURL(blob);
      const a = document.createElement('a');
      a.href = url;
      a.download = 'gaze-fm1-0.8-beta.fwsc';
      a.click();
      setTimeout(() => URL.revokeObjectURL(url), 4000);
    };
    if (b1) b1.addEventListener('click', dlHandler);
    if (b2) b2.addEventListener('click', dlHandler);
  } else if (window.GAZE_WASM_GZ_B64) {
    // Compact preview artifact omits the 323 KB .fwsc payload; point honestly to the dedicated download artifact
    const previewHint = e => {
      e.preventDefault();
      statusEl.textContent = 'Open gaze-fm1-firmware-download.html artifact to download gaze-fm1.fwsc';
    };
    if (b1) { b1.textContent = '.fwsc in Download Artifact'; b1.title = 'Open gaze-fm1-firmware-download.html to download gaze-fm1.fwsc'; b1.addEventListener('click', previewHint); }
    if (b2) { b2.textContent = 'Open Firmware Download Artifact'; b2.title = 'Open gaze-fm1-firmware-download.html to download gaze-fm1.fwsc'; b2.addEventListener('click', previewHint); }
  }

  // ---- v2.0 Live Chord Pads, Key Selector, Rig Scenes, Pedalboard Stomps & Live Mix ----
  let activePad = -1;
  for (const { el, p } of chordPadEls) {
    const down = e => {
      e.preventDefault();
      ensureAudio();
      activePad = p;
      el.classList.add('active');
      try { el.setPointerCapture(e.pointerId); } catch {}
      sendCmd({ cmd: 'pad', p, down: 1 });
    };
    const up = () => {
      if (!el.classList.contains('active')) return;
      el.classList.remove('active');
      if (activePad === p) { activePad = -1; sendCmd({ cmd: 'pad', p, down: 0 }); }
    };
    el.addEventListener('pointerdown', down);
    el.addEventListener('pointerup', up);
    el.addEventListener('pointercancel', up);
    el.addEventListener('pointerleave', e => { if (e.buttons === 0) up(); });
  }

  if (selRootKey) {
    selRootKey.addEventListener('change', () => {
      ensureAudio();
      const rk = Number(selRootKey.value) % 12;
      updateChordPadLabels(rk);
      sendCmd({ cmd: 'param', id: 12, v: rk });
    });
  }

  for (const { el, v } of sceneChipEls) {
    el.addEventListener('click', () => {
      ensureAudio();
      sendCmd({ cmd: 'scene', v });
    });
  }

  for (const { el, v } of stompChipEls) {
    el.addEventListener('click', () => {
      ensureAudio();
      const cur = (lastState.bypass >= 0 ? lastState.bypass : 0) ^ (1 << v);
      sendCmd({ cmd: 'bypass', v: cur });
    });
  }

  for (const ps of pbSliderEls) {
    ps.el.addEventListener('input', () => {
      ensureAudio();
      const val = Number(ps.el.value);
      for (const peer of pbSliderEls) {
        if (peer.pid === ps.pid) {
          peer.last = val;
          if (peer.el !== ps.el) peer.el.value = String(val);
          if (peer.lbl) peer.lbl.textContent = peer.isBpm ? `${val} BPM` : `${val}%`;
        }
      }
      sendCmd({ cmd: 'param', id: ps.pid, v: val });
    });
  }

  for (const { el, v } of leadVoiceChipEls) {
    el.addEventListener('click', () => {
      ensureAudio();
      sendCmd({ cmd: 'leadVoice', v });
    });
  }
  for (const { el, v } of leadOctChipEls) {
    el.addEventListener('click', () => {
      ensureAudio();
      sendCmd({ cmd: 'leadOct', v });
    });
  }
  for (const { el, v } of dkitChipEls) {
    el.addEventListener('click', () => {
      ensureAudio();
      sendCmd({ cmd: 'drumKit', v });
    });
  }
  for (const { el, v } of dgrvChipEls) {
    el.addEventListener('click', () => { ensureAudio(); sendCmd({ cmd: 'drumGroove', v }); });
  }
  for (const { el, v } of dfillChipEls) {
    el.addEventListener('click', () => { ensureAudio(); sendCmd({ cmd: 'drumFill', v }); });
  }

  // Holdable Harmonic Guitar Feedback Swell Pad (bit 6 = PUNCH_FEEDBACK)
  if (btnFbSwell) {
    const setFb = on => {
      ensureAudio();
      if (on) punchMask |= 64; else punchMask &= ~64;
      btnFbSwell.classList.toggle('active', on);
      sendCmd({ cmd: 'punch', v: punchMask });
    };
    btnFbSwell.addEventListener('pointerdown', e => { e.preventDefault(); setFb(true); });
    btnFbSwell.addEventListener('pointerup', () => setFb(false));
    btnFbSwell.addEventListener('pointerleave', () => { if (punchMask & 64) setFb(false); });
    btnFbSwell.addEventListener('pointercancel', () => setFb(false));
  }

  // Clickable 24-Bar Song Form Timeline
  for (const fs of formSegEls) {
    fs.el.addEventListener('click', () => {
      ensureAudio();
      sendCmd({ cmd: 'jumpSec', v: fs.sec });
    });
  }

  // Shareable Rig Link + User Saved Rigs (localStorage + JSON Export/Import)
  function captureRigObj() {
    const s = liveState;
    return {
      ps: s[20], pr: s[1], gt: s[21], rm: s[22], rt: s[23], rx: s[24],
      td: s[25], tr: s[26], ts: s[27], fo: s[10], by: s[29], sc: s[30],
      rk: s[12], bp: s[4], fz: s[17], cb: s[31], ch: s[32], dl: s[33],
      hl: s[34], sh: s[35], wb: s[36], wl: s[37], bs: s[38], ld: s[39], dr: s[40],
      lv: s[43], lo: s[44], dk: s[45], sw: s[46], dg: s[75], df: s[76]
    };
  }
  function applyRigObj(o) {
    if (!o || typeof o !== 'object') return false;
    if (typeof o.ps === 'number' && o.ps < PRESET_SONG_TITLES.length) sendCmd({ cmd: 'cueSong', v: o.ps });
    else if (typeof o.pr === 'number') sendCmd({ cmd: 'preset', v: o.pr });
    if (typeof o.gt === 'number') sendCmd({ cmd: 'guitar', v: o.gt });
    if (typeof o.rm === 'number') sendCmd({ cmd: 'revMode', v: o.rm });
    if (typeof o.rt === 'number') sendCmd({ cmd: 'revTime', v: o.rt });
    if (typeof o.rx === 'number') sendCmd({ cmd: 'revMix', v: o.rx });
    if (typeof o.td === 'number') sendCmd({ cmd: 'trem', d: o.td, r: o.tr || 30, s: o.ts || 0 });
    if (typeof o.fo === 'number') sendCmd({ cmd: 'fxOrder', v: o.fo });
    if (typeof o.by === 'number') sendCmd({ cmd: 'bypass', v: o.by });
    if (typeof o.sc === 'number') sendCmd({ cmd: 'scene', v: o.sc });
    if (typeof o.lv === 'number') sendCmd({ cmd: 'leadVoice', v: o.lv });
    if (typeof o.lo === 'number') sendCmd({ cmd: 'leadOct', v: o.lo });
    if (typeof o.dk === 'number') sendCmd({ cmd: 'drumKit', v: o.dk });
    if (typeof o.dg === 'number') sendCmd({ cmd: 'drumGroove', v: o.dg });
    if (typeof o.df === 'number') sendCmd({ cmd: 'drumFill', v: o.df });
    const map = { fz: 0, cb: 1, ch: 2, dl: 3, hl: 4, sh: 5, wb: 6, wl: 7, bs: 8, ld: 9, dr: 10, bp: 11, rk: 12, sw: 17 };
    for (const [k, pid] of Object.entries(map)) {
      if (typeof o[k] === 'number') sendCmd({ cmd: 'param', id: pid, v: o[k] });
    }
    return true;
  }
  function encodeRigHash() {
    return '#r=' + btoa(JSON.stringify(captureRigObj()));
  }
  function applyRigFromHash() {
    const h = location.hash || '';
    if (!h.startsWith('#r=')) return false;
    try { return applyRigObj(JSON.parse(atob(h.slice(3)))); } catch { return false; }
  }
  if (btnShareRig) {
    btnShareRig.addEventListener('click', async () => {
      const hash = encodeRigHash();
      try { history.replaceState(null, '', hash); } catch {}
      const fullUrl = location.href;
      let copied = false;
      try {
        if (navigator.clipboard && navigator.clipboard.writeText) {
          await navigator.clipboard.writeText(fullUrl);
          copied = true;
        }
      } catch {}
      btnShareRig.textContent = copied ? 'Rig Link Copied!' : 'Rig Saved in URL';
      setTimeout(() => { btnShareRig.textContent = 'Copy Rig Link'; }, 1800);
    });
  }

  // My Saved Rigs (Browser localStorage + Export/Import JSON)
  const RIG_STORE_KEY = 'gaze1_saved_rigs_v1';
  function loadSavedRigs() {
    try {
      const raw = localStorage.getItem(RIG_STORE_KEY);
      const arr = raw ? JSON.parse(raw) : [];
      return Array.isArray(arr) ? arr : [];
    } catch { return []; }
  }
  function storeSavedRigs(arr) {
    try { localStorage.setItem(RIG_STORE_KEY, JSON.stringify(arr)); } catch {}
  }
  function renderSavedRigs() {
    if (!savedRigsList) return;
    const rigs = loadSavedRigs();
    savedRigsList.innerHTML = '';
    if (!rigs.length) {
      const empty = document.createElement('span');
      empty.style.cssText = 'font-size:0.68rem;color:var(--muted);';
      empty.textContent = 'No custom rigs saved yet — tweak any guitar/lead/drums/FX and click "+ Save Current Rig".';
      savedRigsList.appendChild(empty);
      return;
    }
    rigs.forEach((r, idx) => {
      const pill = document.createElement('div');
      pill.className = 'saved-rig-pill';
      const lbl = document.createElement('span');
      lbl.textContent = r.name || `Rig ${idx + 1}`;
      lbl.addEventListener('click', () => {
        ensureAudio();
        applyRigObj(r.rig);
      });
      const del = document.createElement('button');
      del.type = 'button';
      del.className = 'saved-rig-del';
      del.textContent = '×';
      del.title = 'Delete saved rig';
      del.addEventListener('click', e => {
        e.stopPropagation();
        const cur = loadSavedRigs();
        cur.splice(idx, 1);
        storeSavedRigs(cur);
        renderSavedRigs();
      });
      pill.appendChild(lbl);
      pill.appendChild(del);
      savedRigsList.appendChild(pill);
    });
  }
  if (btnSaveRig) {
    btnSaveRig.addEventListener('click', () => {
      const rigs = loadSavedRigs();
      const songIdx = liveState[20];
      const baseName = songIdx < PRESET_SONG_TITLES.length ? PRESET_SONG_TITLES[songIdx].replace(/^P\d+:\s*/, '') : 'Custom Gaze';
      const name = prompt('Name this saved rig:', `${baseName} #${rigs.length + 1}`);
      if (!name) return;
      rigs.push({ name: name.trim().slice(0, 32), rig: captureRigObj() });
      storeSavedRigs(rigs);
      renderSavedRigs();
    });
  }
  if (btnExportRigs) {
    btnExportRigs.addEventListener('click', () => {
      const blob = new Blob([JSON.stringify(loadSavedRigs(), null, 2)], { type: 'application/json' });
      const a = document.createElement('a');
      a.href = URL.createObjectURL(blob);
      a.download = 'gaze-fm1-rigs.json';
      a.click();
      setTimeout(() => URL.revokeObjectURL(a.href), 1500);
    });
  }
  if (btnImportRigs) {
    btnImportRigs.addEventListener('click', () => {
      const inp = document.createElement('input');
      inp.type = 'file';
      inp.accept = '.json,application/json';
      inp.onchange = () => {
        const f = inp.files && inp.files[0];
        if (!f) return;
        f.text().then(txt => {
          const parsed = JSON.parse(txt);
          if (Array.isArray(parsed)) {
            storeSavedRigs(loadSavedRigs().concat(parsed));
            renderSavedRigs();
          }
        }).catch(() => {});
      };
      inp.click();
    });
  }
  renderSavedRigs();

  // Write Your Own 4-Bar Shoegaze Progression Builder
  let customProgOn = false;
  const btnCustomProg = document.getElementById('btn-custom-prog');
  function setCustomProgActive(on) {
    customProgOn = !!on;
    if (btnCustomProg) {
      btnCustomProg.textContent = customProgOn ? 'My Chords: ON' : 'My Chords: OFF';
      btnCustomProg.classList.toggle('active', customProgOn);
    }
    sendCmd({ cmd: 'customProgOn', v: customProgOn ? 1 : 0 });
  }
  function applyCustomTemplate(arr) {
    ensureAudio();
    for (let s = 0; s < 4; s++) {
      customProgVals[s] = arr[s];
      if (customChSels[s]) customChSels[s].value = String(arr[s]);
      sendCmd({ cmd: 'customChord', slot: s, v: arr[s] });
    }
    setCustomProgActive(true);
  }
  customChSels.forEach((sel, s) => {
    sel.addEventListener('change', () => {
      ensureAudio();
      const v = Number(sel.value) & 7;
      customProgVals[s] = v;
      sendCmd({ cmd: 'customChord', slot: s, v });
      setCustomProgActive(true);
    });
  });
  if (btnCustomProg) {
    btnCustomProg.addEventListener('click', () => {
      ensureAudio();
      setCustomProgActive(!customProgOn);
    });
  }
  const btnTplMajor = document.getElementById('btn-tpl-major');
  const btnTplDream = document.getElementById('btn-tpl-dream');
  const btnTplGlide = document.getElementById('btn-tpl-glide');
  if (btnTplMajor) btnTplMajor.addEventListener('click', () => applyCustomTemplate([0, 3, 4, 7]));
  if (btnTplDream) btnTplDream.addEventListener('click', () => applyCustomTemplate([7, 5, 3, 4]));
  if (btnTplGlide) btnTplGlide.addEventListener('click', () => applyCustomTemplate([0, 6, 3, 7]));

  // 16-Step Beat, Guitar Strum & Bass Loop Studio
  const SEQ_ROWS = ['Strum', 'Bass', 'Kick', 'Snare', 'Hat'];
  function buildSeqGrid() {
    if (!seqGridEl) return;
    seqGridEl.innerHTML = '';
    seqCells.length = 0;
    for (let r = 0; r < 5; r++) {
      const rowDiv = document.createElement('div');
      rowDiv.className = 'seq-row';
      const lbl = document.createElement('span');
      lbl.className = 'seq-lbl';
      lbl.textContent = SEQ_ROWS[r];
      rowDiv.appendChild(lbl);
      const rowCells = [];
      for (let s = 0; s < 16; s++) {
        const cell = document.createElement('button');
        cell.type = 'button';
        cell.className = 'seq-cell' + ((s & 3) === 0 ? ' beat-start' : '');
        cell.dataset.r = String(r);
        cell.dataset.s = String(s);
        cell.title = `${SEQ_ROWS[r]} · Step ${s + 1}`;
        cell.addEventListener('click', () => {
          ensureAudio();
          const curOn = cell.classList.contains('on');
          const nextVal = curOn ? 0 : 1;
          cell.classList.toggle('on', nextVal === 1);
          sendCmd({ cmd: 'setStep', r, s, v: nextVal });
        });
        rowDiv.appendChild(cell);
        rowCells.push(cell);
      }
      seqGridEl.appendChild(rowDiv);
      seqCells.push(rowCells);
    }
  }
  function applySeqMasks(masks) {
    ensureAudio();
    for (let r = 0; r < 5; r++) {
      const m = masks[r] >>> 0;
      for (let s = 0; s < 16; s++) {
        sendCmd({ cmd: 'setStep', r, s, v: (m >> s) & 1 });
      }
    }
  }
  const btnSeqGaze = document.getElementById('btn-seq-gaze');
  const btnSeqHaze = document.getElementById('btn-seq-haze');
  const btnSeqClear = document.getElementById('btn-seq-clear');
  // Bitmasks (bit 0 = step 1 .. bit 15 = step 16): [Strum, Bass, Kick, Snare, Hat]
  if (btnSeqGaze)  btnSeqGaze.addEventListener('click',  () => applySeqMasks([0x5555, 0x5555, 0x4541, 0x1010, 0x5555]));
  if (btnSeqHaze)  btnSeqHaze.addEventListener('click',  () => applySeqMasks([0x0101, 0x0101, 0x0001, 0x0100, 0x5555]));
  if (btnSeqClear) btnSeqClear.addEventListener('click', () => applySeqMasks([0x0001, 0x0000, 0x0000, 0x0000, 0x0000]));

  const btnKbdLead = document.getElementById('btn-kbd-lead');
  let liveLeadOn = false;
  if (btnKbdLead) {
    btnKbdLead.addEventListener('click', () => {
      ensureAudio();
      liveLeadOn = !liveLeadOn;
      btnKbdLead.textContent = liveLeadOn ? 'Live Lead Solo: ON' : 'Live Lead Solo: OFF';
      btnKbdLead.classList.toggle('active', liveLeadOn);
      sendCmd({ cmd: 'liveLead', v: liveLeadOn ? 1 : 0 });
    });
  }

  const SEQ_SLOTS_KEY = 'gaze_fm1_seq_slots_v1';
  const seqSlotBtns = Array.from(document.querySelectorAll('#seq-slot-btns [data-seq-slot]')).map(el => ({
    el, v: Number(el.dataset.seqSlot) & 7
  }));
  const btnSeqTie = document.getElementById('btn-seq-tie');
  const btnSeqUndo = document.getElementById('btn-seq-undo');
  const btnSeqRate = document.getElementById('btn-seq-rate');
  const btnSeqCopy = document.getElementById('btn-seq-copy');
  const seqStepGridEl = document.getElementById('seq-step-grid');
  const MIDI_NAMES = ['C','C#','D','D#','E','F','F#','G','G#','A','A#','B'];
  let cachedSeqSlots = Array.from({ length: 8 }, () => ({ len: 0, rate: 0, notes: new Array(32).fill(-1) }));
  const seqStepBtns = [];

  function midiName(n) {
    if (n === 10) return '—';
    if (n < 24) return '·';
    return MIDI_NAMES[n % 12] + (Math.floor(n / 12) - 1);
  }

  function buildSeqStepEditor() {
    if (!seqStepGridEl) return;
    seqStepGridEl.innerHTML = '';
    for (let i = 0; i < 16; i++) {
      const b = document.createElement('button');
      b.type = 'button';
      b.className = 'chip';
      b.dataset.stepIdx = String(i);
      b.style.cssText = 'padding:2px 5px;min-width:29px;font-size:0.58rem;font-family:var(--font-mono);text-align:center;';
      b.textContent = '·';
      b.title = `Step ${i + 1}: Click = Note/Tie/Rest · Shift+Click = Rest · Scroll = Pitch ±1st (Shift = ±1 oct)`;
      b.addEventListener('click', e => {
        ensureAudio();
        const sl = cachedSeqSlots[liveState[59] & 7] || { len: 0, notes: [] };
        const cur = (i < sl.len && sl.notes) ? (sl.notes[i] | 0) : -1;
        let nextVal = -1;
        if (e.shiftKey) {
          nextVal = -1;
        } else if (cur >= 24) {
          nextVal = 10; // Tie (LEAD_HOLD)
        } else if (cur === 10) {
          nextVal = -1; // Rest (LEAD_REST)
        } else {
          // Rest -> insert root note (or previous note)
          let defNote = 60 + (liveState[12] % 12);
          for (let j = i - 1; j >= 0; j--) {
            if (sl.notes && sl.notes[j] >= 24) { defNote = sl.notes[j]; break; }
          }
          nextVal = defNote;
        }
        sendCmd({ cmd: 'seqSetStep', idx: i, v: nextVal });
        sendCmd({ cmd: 'dumpSeqSlots' });
      });
      b.addEventListener('wheel', e => {
        e.preventDefault();
        ensureAudio();
        const sl = cachedSeqSlots[liveState[59] & 7] || { len: 0, notes: [] };
        const cur = (i < sl.len && sl.notes) ? (sl.notes[i] | 0) : -1;
        const base = cur >= 24 ? cur : (60 + (liveState[12] % 12));
        const delta = (e.deltaY < 0 ? 1 : -1) * (e.shiftKey ? 12 : 1);
        const nextVal = Math.max(36, Math.min(96, base + delta));
        sendCmd({ cmd: 'seqSetStep', idx: i, v: nextVal });
        sendCmd({ cmd: 'dumpSeqSlots' });
      }, { passive: false });
      seqStepGridEl.appendChild(b);
      seqStepBtns.push(b);
    }
  }

  function renderSeqStepEditor() {
    if (!seqStepBtns.length) return;
    const sl = cachedSeqSlots[liveState[59] & 7] || { len: 0, notes: [] };
    for (let i = 0; i < 16; i++) {
      const b = seqStepBtns[i];
      const v = (i < sl.len && sl.notes) ? (sl.notes[i] | 0) : -1;
      b.textContent = midiName(v);
      b.style.color = v >= 24 ? '#f6eae4' : (v === 10 ? '#f59445' : '#6c5a63');
      b.style.borderColor = v >= 24 ? 'rgba(224,52,112,0.55)' : (v === 10 ? 'rgba(245,148,69,0.55)' : 'rgba(255,255,255,0.08)');
    }
  }

  function updateSeqStepHighlight(playPos, recPos) {
    if (!seqStepBtns.length) return;
    for (let i = 0; i < 16; i++) {
      const isPlay = (playPos >= 0 && (playPos & 15) === i);
      seqStepBtns[i].style.background = isPlay ? 'rgba(245,148,69,0.38)' : '';
    }
  }

  function saveSeqSlotsToStorage(slots) {
    if (Array.isArray(slots)) {
      cachedSeqSlots = slots;
      renderSeqStepEditor();
    }
    try { localStorage.setItem(SEQ_SLOTS_KEY, JSON.stringify(slots)); } catch {}
  }
  function loadSeqSlotsFromStorage() {
    try {
      const raw = localStorage.getItem(SEQ_SLOTS_KEY);
      if (!raw) return null;
      const arr = JSON.parse(raw);
      return Array.isArray(arr) ? arr : null;
    } catch { return null; }
  }
  for (const sb of seqSlotBtns) {
    sb.el.addEventListener('click', () => {
      ensureAudio();
      sendCmd({ cmd: 'seqSlot', v: sb.v });
      sendCmd({ cmd: 'dumpSeqSlots' });
    });
  }
  if (btnSeqTie) btnSeqTie.addEventListener('click', () => { ensureAudio(); sendCmd({ cmd: 'seqTie' }); sendCmd({ cmd: 'dumpSeqSlots' }); });
  if (btnSeqUndo) btnSeqUndo.addEventListener('click', () => { ensureAudio(); sendCmd({ cmd: 'seqBackspace' }); sendCmd({ cmd: 'dumpSeqSlots' }); });
  if (btnSeqRate) btnSeqRate.addEventListener('click', () => { ensureAudio(); sendCmd({ cmd: 'seqRateDiv', v: liveState[67] ? 0 : 1 }); sendCmd({ cmd: 'dumpSeqSlots' }); });
  if (btnSeqCopy) btnSeqCopy.addEventListener('click', () => {
    ensureAudio();
    const nextSlot = ((liveState[59] & 7) + 1) & 7;
    sendCmd({ cmd: 'seqCopySlot', v: nextSlot });
    sendCmd({ cmd: 'seqSlot', v: nextSlot });
    sendCmd({ cmd: 'dumpSeqSlots' });
    statusEl.textContent = `Copied slot S${(liveState[59] & 7) + 1} → S${nextSlot + 1}`;
  });
  const btnSeqSlotClear = document.getElementById('btn-seq-slot-clear');
  if (btnSeqSlotClear) {
    btnSeqSlotClear.addEventListener('click', () => {
      ensureAudio();
      sendCmd({ cmd: 'clearSeqSlot', v: liveState[59] & 7 });
      sendCmd({ cmd: 'dumpSeqSlots' });
    });
  }

  // ---- Tap Tempo (averages last 4 taps, 60..160 BPM) ----
  const btnTapTempo = document.getElementById('btn-tap-tempo');
  let tapTimes = [];
  if (btnTapTempo) {
    btnTapTempo.addEventListener('click', () => {
      ensureAudio();
      const now = performance.now();
      if (tapTimes.length && now - tapTimes[tapTimes.length - 1] > 2000) tapTimes = [];
      tapTimes.push(now);
      if (tapTimes.length > 5) tapTimes.shift();
      if (tapTimes.length >= 2) {
        let sum = 0;
        for (let i = 1; i < tapTimes.length; i++) sum += tapTimes[i] - tapTimes[i - 1];
        const avgMs = sum / (tapTimes.length - 1);
        const bpm = Math.max(60, Math.min(160, Math.round(60000 / avgMs)));
        sendCmd({ cmd: 'param', id: 11, v: bpm });
        btnTapTempo.textContent = `Tap: ${bpm}`;
      } else {
        btnTapTempo.textContent = 'Tap…';
      }
    });
  }

  // ---- Standard MIDI File (SMF Type 1) Exporter ----
  function vlq(n) {
    const out = [n & 0x7f];
    let v = n >>> 7;
    while (v > 0) { out.push((v & 0x7f) | 0x80); v >>>= 7; }
    return out.reverse();
  }
  function buildMidiTrack(events) {
    events.sort((a, b) => a.t - b.t || a.ord - b.ord);
    const bytes = [];
    let prev = 0;
    for (const ev of events) {
      const dt = Math.max(0, ev.t - prev);
      prev = ev.t;
      bytes.push(...vlq(dt), ...ev.data);
    }
    bytes.push(0x00, 0xff, 0x2f, 0x00); // End of track
    const len = bytes.length;
    return [0x4d,0x54,0x72,0x6b, (len>>>24)&255, (len>>>16)&255, (len>>>8)&255, len&255, ...bytes];
  }
  function exportMidiFromDump(d) {
    const tpq = 480;
    const bpm = Math.max(60, Math.min(170, d.bpm || 112));
    const mpq = Math.round(60000000 / bpm);
    const tracks = [];
    // Track 0: Tempo
    tracks.push(buildMidiTrack([{ t: 0, ord: 0, data: [0xff, 0x51, 0x03, (mpq>>>16)&255, (mpq>>>8)&255, mpq&255] }]));

    // Track 1: Lead / User Sequence (Channel 0)
    const leadEv = [];
    const pushSlot = (sl, startTick) => {
      if (!sl || !sl.len) return startTick;
      const stepTicks = sl.rate ? tpq : (tpq >>> 1); // 1/2x = quarter, 1x = 8th
      let curNote = -1, curStart = 0;
      for (let i = 0; i < sl.len; i++) {
        const t = startTick + i * stepTicks;
        const v = sl.notes[i] | 0;
        if (v === 10) continue; // Tie / sustain
        if (curNote >= 24) {
          leadEv.push({ t: Math.max(curStart + 10, t - 10), ord: 1, data: [0x80, curNote, 0] });
          curNote = -1;
        }
        if (v >= 24) {
          leadEv.push({ t, ord: 2, data: [0x90, v, 104] });
          curNote = v; curStart = t;
        }
      }
      const endTick = startTick + sl.len * stepTicks;
      if (curNote >= 24) leadEv.push({ t: Math.max(curStart + 10, endTick - 10), ord: 1, data: [0x80, curNote, 0] });
      return endTick;
    };

    let totalTicks = 0;
    if (d.userMode) {
      if (d.seqMode === 1 && d.chain && d.chain.length) {
        for (const sIdx of d.chain) totalTicks = pushSlot(d.slots[sIdx & 7], totalTicks);
      } else if (d.seqMode === 2 && d.smap) {
        for (let sec = 0; sec < 4; sec++) {
          const sIdx = d.smap[sec];
          if (sIdx < 8 && d.slots[sIdx] && d.slots[sIdx].len) totalTicks = pushSlot(d.slots[sIdx], totalTicks);
          else totalTicks += tpq * 16;
        }
      } else {
        totalTicks = pushSlot(d.slots[d.activeSlot & 7], 0);
      }
    } else {
      // Generative song 4-bar lead (16th-note grid)
      const st16 = tpq >>> 2;
      let curNote = -1, curStart = 0;
      for (let i = 0; i < 64; i++) {
        const t = i * st16;
        const v = d.genLead[i] | 0;
        if (v === 10) continue;
        if (curNote >= 24) { leadEv.push({ t: Math.max(curStart + 10, t - 10), ord: 1, data: [0x80, curNote, 0] }); curNote = -1; }
        if (v >= 24) { leadEv.push({ t, ord: 2, data: [0x90, v, 100] }); curNote = v; curStart = t; }
      }
      totalTicks = 64 * st16;
      if (curNote >= 24) leadEv.push({ t: totalTicks - 10, ord: 1, data: [0x80, curNote, 0] });
    }
    tracks.push(buildMidiTrack(leadEv));

    // Track 2: Shoegaze Chords (Channel 1) when generative or +Backing Band
    if (!d.userMode || d.backing) {
      const chEv = [];
      const barTicks = tpq * 4;
      const nBars = Math.max(4, Math.ceil(totalTicks / barTicks));
      for (let b = 0; b < nBars; b++) {
        const t0 = b * barTicks;
        const notes = d.chords[b & 3] || [];
        for (const mn of notes) {
          chEv.push({ t: t0, ord: 2, data: [0x91, mn & 127, 86] });
          chEv.push({ t: t0 + barTicks - 20, ord: 1, data: [0x81, mn & 127, 0] });
        }
      }
      tracks.push(buildMidiTrack(chEv));
    }

    const nTrk = tracks.length;
    const hdr = [0x4d,0x54,0x68,0x64, 0,0,0,6, 0,1, (nTrk>>>8)&255, nTrk&255, (tpq>>>8)&255, tpq&255];
    const all = new Uint8Array(hdr.length + tracks.reduce((a, t) => a + t.length, 0));
    let off = 0;
    all.set(hdr, off); off += hdr.length;
    for (const tr of tracks) { all.set(tr, off); off += tr.length; }
    const blob = new Blob([all], { type: 'audio/midi' });
    const url = URL.createObjectURL(blob);
    const a = document.createElement('a');
    a.href = url;
    a.download = `gaze-fm1-${d.userMode ? 'sequence' : 'song'}-${bpm}bpm.mid`;
    a.click();
    setTimeout(() => URL.revokeObjectURL(url), 4000);
    statusEl.textContent = `Exported ${a.download} (${all.byteLength.toLocaleString()} B)`;
  }

  const btnExportMidi = document.getElementById('btn-export-midi');
  if (btnExportMidi) {
    btnExportMidi.addEventListener('click', () => {
      ensureAudio();
      sendCmd({ cmd: 'dumpMidi' });
    });
  }

  const SEQ_SONG_KEY = 'gaze_fm1_seq_song_v1';
  const seqModeBtns = Array.from(document.querySelectorAll('#seq-mode-btns [data-seq-mode]')).map(el => ({
    el, v: el.dataset.seqMode === 'gen' ? 'gen' : (Number(el.dataset.seqMode) % 3)
  }));
  const btnSeqBacking = document.getElementById('btn-seq-backing');
  const seqQueueBadge = document.getElementById('seq-queue-badge');
  const seqChainListEl = document.getElementById('seq-chain-list');
  const seqSmapSels = Array.from(document.querySelectorAll('#seq-smap-row [data-smap]'));

  function renderAndSaveSeqSong(d) {
    if (!d) return;
    if (seqChainListEl) {
      if (d.chain && d.chain.length > 0) {
        const curPos = liveState[66] & 31;
        seqChainListEl.innerHTML = d.chain.map((s, i) =>
          `<span style="padding:1px 5px;border-radius:4px;margin-right:3px;background:${(liveState[5] && liveState[62] === 1 && i === curPos) ? 'rgba(245,148,69,0.35)' : 'rgba(224,52,112,0.18)'};">S${s + 1}</span>`
        ).join('→ ');
      } else {
        seqChainListEl.textContent = 'Empty — tap + Add Slot';
      }
    }
    if (d.smap) {
      seqSmapSels.forEach(sel => {
        const sec = Number(sel.dataset.smap) & 3;
        if (document.activeElement !== sel) sel.value = String(d.smap[sec]);
      });
    }
    try { localStorage.setItem(SEQ_SONG_KEY, JSON.stringify(d)); } catch {}
  }

  for (const mb of seqModeBtns) {
    mb.el.addEventListener('click', () => {
      ensureAudio();
      if (mb.v === 'gen') {
        sendCmd({ cmd: 'userSeqMode', v: 0 });
      } else {
        sendCmd({ cmd: 'seqMode', v: mb.v });
        sendCmd({ cmd: 'userSeqMode', v: 1 });
        sendCmd({ cmd: 'dumpSeqSong' });
      }
    });
  }
  if (btnSeqBacking) {
    btnSeqBacking.addEventListener('click', () => {
      ensureAudio();
      sendCmd({ cmd: 'seqBacking', v: liveState[63] ? 0 : 1 });
      sendCmd({ cmd: 'dumpSeqSong' });
    });
  }
  const btnChainAdd = document.getElementById('btn-chain-add');
  const btnChainPop = document.getElementById('btn-chain-pop');
  const btnChainClr = document.getElementById('btn-chain-clear');
  if (btnChainAdd) btnChainAdd.addEventListener('click', () => { ensureAudio(); sendCmd({ cmd: 'chainPush', v: liveState[59] & 7 }); sendCmd({ cmd: 'dumpSeqSong' }); });
  if (btnChainPop) btnChainPop.addEventListener('click', () => { ensureAudio(); sendCmd({ cmd: 'chainPop' }); sendCmd({ cmd: 'dumpSeqSong' }); });
  if (btnChainClr) btnChainClr.addEventListener('click', () => { ensureAudio(); sendCmd({ cmd: 'chainClear' }); sendCmd({ cmd: 'dumpSeqSong' }); });
  for (const sel of seqSmapSels) {
    sel.addEventListener('change', () => {
      ensureAudio();
      sendCmd({ cmd: 'secMap', sec: Number(sel.dataset.smap) & 3, v: Number(sel.value) });
      sendCmd({ cmd: 'seqMode', v: 2 });
      sendCmd({ cmd: 'userSeqMode', v: 1 });
      sendCmd({ cmd: 'dumpSeqSong' });
    });
  }

  buildSeqGrid();
  buildSeqStepEditor();
  buildKeyboard();
  initWasm().then(() => {
    const savedSlots = loadSeqSlotsFromStorage();
    if (savedSlots) {
      cachedSeqSlots = savedSlots;
      sendCmd({ cmd: 'restoreSeqSlots', slots: savedSlots });
      renderSeqStepEditor();
    }
    try {
      const rawSong = localStorage.getItem(SEQ_SONG_KEY);
      if (rawSong) {
        const sd = JSON.parse(rawSong);
        if (sd && Array.isArray(sd.smap)) sd.smap.forEach((v, i) => sendCmd({ cmd: 'secMap', sec: i, v }));
        if (sd && Array.isArray(sd.chain)) sd.chain.forEach(s => sendCmd({ cmd: 'chainPush', v: s }));
        if (sd && typeof sd.backing === 'number') sendCmd({ cmd: 'seqBacking', v: sd.backing });
        if (sd && typeof sd.mode === 'number') sendCmd({ cmd: 'seqMode', v: sd.mode });
        renderAndSaveSeqSong(sd);
      }
    } catch {}
    if (!applyRigFromHash()) {
      const startSong = Math.floor(Math.random() * PRESET_SONG_TITLES.length);
      sendCmd({ cmd: 'cueSong', v: startSong });
    }
  });

  const manualModal = document.getElementById('manual-modal');
  const paneManual = document.getElementById('tab-pane-manual');
  const paneCheat = document.getElementById('tab-pane-cheatsheet');
  const tabBtnManual = document.getElementById('doc-tab-manual');
  const tabBtnCheat = document.getElementById('doc-tab-cheatsheet');
  const modalBody = document.getElementById('manual-modal-body');
  const setDocTab = (which) => {
    const isCheat = which === 'cheatsheet';
    if (paneManual) paneManual.style.display = isCheat ? 'none' : '';
    if (paneCheat) paneCheat.style.display = isCheat ? '' : 'none';
    if (tabBtnManual) tabBtnManual.classList.toggle('active', !isCheat);
    if (tabBtnCheat) tabBtnCheat.classList.toggle('active', isCheat);
    if (modalBody) modalBody.scrollTop = 0;
  };
  const openManual = (which) => {
    setDocTab(which || 'manual');
    if (manualModal && manualModal.showModal) manualModal.showModal();
  };
  const closeManual = () => { if (manualModal && manualModal.close) manualModal.close(); };
  ['btn-open-manual', 'btn-hero-manual', 'btn-open-manual-foot'].forEach(id => {
    const el = document.getElementById(id);
    if (el && el.tagName === 'BUTTON') el.addEventListener('click', () => openManual('manual'));
  });
  ['btn-open-cheatsheet', 'btn-hero-cheatsheet', 'btn-open-cheatsheet-foot'].forEach(id => {
    const el = document.getElementById(id);
    if (el && el.tagName === 'BUTTON') el.addEventListener('click', () => openManual('cheatsheet'));
  });
  if (tabBtnManual) tabBtnManual.addEventListener('click', () => setDocTab('manual'));
  if (tabBtnCheat) tabBtnCheat.addEventListener('click', () => setDocTab('cheatsheet'));
  const btnManualClose = document.getElementById('btn-close-manual');
  if (btnManualClose) btnManualClose.addEventListener('click', closeManual);
  if (manualModal) manualModal.addEventListener('click', e => { if (e.target === manualModal) closeManual(); });

  // Portable .gaze.json Song & Sequence Bank Export / Import
  const btnExportJson = document.getElementById('btn-export-json');
  const btnImportJson = document.getElementById('btn-import-json');
  const inpImportJson = document.getElementById('inp-import-json');
  if (btnExportJson) {
    btnExportJson.addEventListener('click', () => {
      let songData = null;
      try { songData = JSON.parse(localStorage.getItem(SEQ_SONG_KEY) || 'null'); } catch {}
      const pack = {
        app: 'GAZE-1',
        version: 1,
        exportedAt: new Date().toISOString(),
        rigHash: encodeRigHash(),
        slots: cachedSeqSlots || loadSeqSlotsFromStorage() || [],
        song: songData
      };
      const blob = new Blob([JSON.stringify(pack, null, 2)], { type: 'application/json' });
      const a = document.createElement('a');
      a.href = URL.createObjectURL(blob);
      const world = (WORLD_NAMES[liveState[2]] || 'shoegaze').toLowerCase().replace(/[^a-z0-9]+/g, '-');
      a.download = `gaze-fm1-${world}.gaze.json`;
      a.click();
      setTimeout(() => URL.revokeObjectURL(a.href), 5000);
      if (statusEl) statusEl.textContent = 'Exported .gaze.json song & 8-slot bank';
    });
  }
  if (btnImportJson && inpImportJson) {
    btnImportJson.addEventListener('click', () => inpImportJson.click());
    inpImportJson.addEventListener('change', async () => {
      const file = inpImportJson.files && inpImportJson.files[0];
      inpImportJson.value = '';
      if (!file) return;
      try {
        const pack = JSON.parse(await file.text());
        if (!pack || pack.app !== 'GAZE-1') throw new Error('Invalid GAZE-1 file');
        ensureAudio();
        if (typeof pack.rigHash === 'string' && pack.rigHash.startsWith('#')) {
          try { history.replaceState(null, '', pack.rigHash); } catch { location.hash = pack.rigHash; }
          applyRigFromHash();
        }
        if (Array.isArray(pack.slots) && pack.slots.length > 0) {
          cachedSeqSlots = pack.slots;
          saveSeqSlotsToStorage(pack.slots);
          sendCmd({ cmd: 'restoreSeqSlots', slots: pack.slots });
          renderSeqStepEditor();
        }
        if (pack.song && typeof pack.song === 'object') {
          const sd = pack.song;
          sendCmd({ cmd: 'chainClear' });
          if (Array.isArray(sd.smap)) sd.smap.forEach((v, i) => sendCmd({ cmd: 'secMap', sec: i, v }));
          if (Array.isArray(sd.chain)) sd.chain.forEach(s => sendCmd({ cmd: 'chainPush', v: s }));
          if (typeof sd.backing === 'number') sendCmd({ cmd: 'seqBacking', v: sd.backing });
          if (typeof sd.mode === 'number') sendCmd({ cmd: 'seqMode', v: sd.mode });
          renderAndSaveSeqSong(sd);
        }
        if (statusEl) statusEl.textContent = `Loaded ${file.name} (patch + 8 slots + song map)`;
      } catch {
        if (statusEl) statusEl.textContent = 'Could not load .gaze.json (invalid format)';
      }
    });
  }

  // PWA Service Worker + Install App prompt (HTTPS / localhost only; skipped in file:// standalone bundle)
  const isPwaHost = !window.GAZE_WASM_GZ_B64 && (location.protocol === 'https:' || location.hostname === 'localhost' || location.hostname === '127.0.0.1');
  if (isPwaHost && 'serviceWorker' in navigator) {
    window.addEventListener('load', () => {
      navigator.serviceWorker.register('./sw.js').catch(() => {});
    });
  }
  const btnInstallPwa = document.getElementById('btn-install-pwa');
  let deferredInstallPrompt = null;
  window.addEventListener('beforeinstallprompt', (e) => {
    e.preventDefault();
    deferredInstallPrompt = e;
    if (btnInstallPwa) btnInstallPwa.style.display = '';
  });
  if (btnInstallPwa) {
    btnInstallPwa.addEventListener('click', async () => {
      if (!deferredInstallPrompt) return;
      deferredInstallPrompt.prompt();
      try { await deferredInstallPrompt.userChoice; } catch {}
      deferredInstallPrompt = null;
      btnInstallPwa.style.display = 'none';
    });
  }
  window.addEventListener('appinstalled', () => {
    deferredInstallPrompt = null;
    if (btnInstallPwa) btnInstallPwa.style.display = 'none';
  });
})();
