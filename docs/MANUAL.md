# GAZE-1 v0.9 beta User Manual

GAZE-1 is a complete shoegaze synthesizer, stereo effects rig, generative song engine, and 8-slot sequence song composer for the **M-VAVE FM-1** hardware (`FM-1_960`) and its bit-exact **WebAssembly Studio**.

---

## 1. Hardware vs. Web Studio — What's Identical & What Differs

Both the M-VAVE FM-1 hardware and the Web Studio run the **exact same C firmware** (`gaze.c`, `gaze_dsp.h`, `gaze_song.h`, `gaze_ui.h`, `gaze_presets.h`), so the synthesis, effects, generative songs, and sequence playback are bit-for-bit identical.

| Feature | M-VAVE FM-1 Hardware | Web Studio / Standalone HTML |
|---|---|---|
| **Audio & DSP Engine** | Native 44.1 kHz fixed-point C on AC791N | Bit-exact same C compiled to `gaze-fm1.wasm` |
| **Controls** | 14 physical buttons, 7 rotary encoders, 27 silicone keys, 240×240 TFT | Interactive faceplate + QWERTY keys, clickable sliders, Whammy Bar, Chord Pads, Lead Volume next to Lead Octave |
| **Step Sequence Editing** | Step-record via `REC` + keys (`SEL`=Rest, `ARP`=Tie, `OCT-`=Undo) | Step-record **plus** clickable 16-step grid (click Note/Tie/Rest, scroll wheel ±1st / Shift+scroll ±1 oct), `+ Tie`, `Undo`, `Rate`, `Copy→Next` |
| **Storage & Persistence** | Internal SPI NOR flash (`SAVE` button; supports P25Q80 & UC25HQ80) | Browser `localStorage` (auto-saves `S1–S8`, rates, Song Chain & 4-Section Map) |
| **Audio / MIDI / Rig Export** | Live stereo audio out + USB/TRS MIDI I/O; full flash backup via USB tools | **Record WAV** (44.1 kHz stereo), **Export .mid** (Type 1 MIDI), **Export/Import Rigs (.json)**, **Share Link (`#rig=`)**, Web MIDI input |
| **Firmware Updates / Rescue** | USB flash (`fm1_install.py` / Firmware Hub); hold `OCT-` at power-on for USB rescue | Embedded `gaze-fm1.fwsc` download (in `gaze-fm1-standalone.html` or `download.html`) |

---

## 2. Hardware & Panel Overview

### Left Side
- **MASTER**: Output volume.
- **DATA / PRESET** encoder: Cycles factory shoegaze patches.
- **OCT- / OCT+**:
  - Quick tap **OCT-** / **OCT+**: Shift keyboard octave (`-2` to `+2`).
  - **Long-press OCT+ (~0.45 s)**: Generate a brand-new shoegaze song (new style, key, progression, rhythm, and lead) and start playback.
  - **During Step-Record**: **OCT-** acts as **Undo / Backspace** for the last recorded step.

### Right Side (2×6 Button Grid)
| Top Row | Function | Bottom Row | Function |
|---|---|---|---|
| **FX** | Cycle 4 FX pages (`FX-A → FX-B → GTR+ → BYP`) | **HOME** | Cycle `HOME ↔ BAND` (Guitar, Vocal, Drum Kit, Scene) |
| **SEL** | Tap: Rest (Step-Rec) / Tap Tempo or `EVOLVE` (`SEQ`) / FX Order (`FX-A/B`) / Trem Shape (`GTR+`). Hold + keys: Punch-In FX | **SAVE** | Save patch, 8 sequence slots, Song Chain & 4-Section Map to flash |
| **ENV** | ADSR Envelope (`ATK · DEC · SUS · REL`) | **ARP** | Cycle 3 Chord pages (`ARP → MYCH → PADS`). In Step-Rec: insert **Tie/Hold** |
| **LFO** | Pitch/Wobble LFO (`RATE · DEPTH · OP2 · WOBBL`) | **SEQ** | Cycle 4 Sequencer pages (`SEQ → SEQ2 → SONG → SMAP`) |
| **EDIT** | FM Operators (`DETUN · OP2RT · OP3LV · OP4FB`) | **PLAY** | Play / Stop song or user sequence (auto-disarms `REC`) |
| **GLO** | Cycle `GLO ↔ STUD` | **REC** | Step-Record (stopped), Live Overdub (playing), or 4-Bar Chords (`MYCH`) |

---

## 3. Sound, Human Vocal Leads & 7-Pedal Effects Rig

### Oscillators & Guitar Models
- **FM Engine**: 8 FM algorithms (`ALGO 1–8`). **Knob 3 on `HOME` and `LFO`** always controls **`OP2`** (modulator depth in algorithms 1–5 & 7; carrier level in algorithms 6 & 8).
- **6 Guitar Pickup Models** (`GTR+` Knob 1): Glidemaster, Panther, Chime 12-Str, Acoustic, Twang Bridge, Baritone.

### 8 Counter-Lead Voices (Human Shoegaze Vocal Ensemble)
Control Lead Volume (`LLVL`, Knob 2), Lead Octave (`LOCT`, Knob 3), and Lead Voice (`LVOC`, Knob 4) together on **`SEQ` (2× `SEQ2`)**—or in the **Counter-Lead** panel in the Web Studio (where **Lead Volume** sits right next to **Lead Octave**). All 8 voices run through a 3-formant parallel vocal tract (`F1/F2/F3`), warm glottal + filtered breath source, smooth voice-leading, **chord-following 2-part harmony duet** (blooming on `WALL!` choruses and live solos backed by the band), gentle upward onset pitch scoop, delayed ~4.6–5.1 Hz vibrato bloom, shared tape wobble, and boosted cathedral hall + reverse-reverb wall glue:
- **`DREAM OOH`** (`OOH`): Whispered breathy `"ooh"` morphing toward `"oh"` in choruses.
- **`HAZE AAH`** (`AAH`): Breathy `"oh"` opening to soaring `"ah"` on chorus peaks.
- **`CHOIR AHH`** (`CHR`): Lush 3-voice (`-7c / 0c / +7c`) tape choir `"uh"` blooming to `"ah"` with slow cathedral swell.
- **`ANGEL VOX`** (`ANG`): Ethereal high `"oo"` morphing toward airy `"ee"` with shimmering F3 breath air.
- **`SOFT HUM`** (`HUM`): Intimate closed `"mm"` opening to soft `"oo"`.
- **`DUSK VOX`** (`DSK`): Warm low-register baritone `"oo"` to `"aw"` croon with velvety chest sub-resonance.
- **`VELVET OH`** (`VEL`): Warm mid-register `"oh"` opening to `"aw"` with husky breath.
- **`SIGH ECHO`** (`SGH`): Airy whisper-soft `"hh-oo"` to `"hh-eh"` dreamy sigh with slow ~50-cent glide.

### 7-Pedal Stereo Effects Rig
1. **Reverse Reverb** (`FX-A` K1, `GTR+` K2): 3 modes — *Reverse Gate*, *Cloud Bloom*, *True Backward* (up to 689 ms).
2. **Asymmetric / Octave Fuzz** (`FX-A` K2/K3): Tube-style asymmetric clipping + octave-up fuzz.
3. **Cabinet Low-Pass** (`FX-A` K4): Smooths fuzz top-end without losing sparkle.
4. **Analog Amp Tremolo** (`GTR+` K3/K4): Depth, Rate, and Waveform (tap `SEL` on `GTR+`).
5. **Chorus, Delay, Hall, Shimmer** (`FX-B` K1–K4): Lush stereo modulation and ambient tail.
6. **Routing Order**: Toggle **Pre-Fuzz (Wash)** (`REV > FUZZ`) vs. **Post-Fuzz (Indie)** (`FUZZ > REV`) by tapping `SEL` on `FX-A`/`FX-B` or Knob 4 on `BYP`/`GLO`.
7. **Unified Bypass (`BYP` page, `FX` 4×)**: Knob 1 `PEDAL` (1–7), Knob 2 `STATE` (`ON/BYP`), Knob 3 `ALL` (enable all), Knob 4 `ORDER` (`RV>FZ` / `FZ>RV`).

### 8 Percussion Kits (`SEQ` Knob 4 `KIT`)
All 8 kits feed subtle upper-percussion stereo chorus bloom while keeping the kick solid in the center:
- **4 Classic Subtle Kits**: **`SHOEGAZE`** (`KIT`, balanced driving kit), **`TAPE LOOP`** (`TAPE`, lo-fi 1991 muffled loop + 16th tambourine), **`TAMB+SHKR`** (`TAMB`, airy percussion-only haze), **`SUBMERGED`** (`SUBM`, distant cathedral-washed drums).
- **2 Acoustic Room / Bronze Kits**: **`LIVE ROOM`** (`ROOM`, 90s studio room kit with felt-beater kick, ~15 ms snare head pitch drop, and 4-oscillator bronze metallic hats/cymbals) and **`BRONZE WASH`** (`BRNZ`, atmospheric deep pitch-drop snare + long shimmering bronze ride/crash wash + tambourine).
- **2 Booming Stairwell Powerhouse Kits**: **`SLAM ROOM`** (`SLAM`, spacious slow-breathing half-time boom groove with a heavy 26" kick, deep cavernous beat-3 snare bloom, rolling floor-tom swells, and a headphone-balanced 117–860 Hz diffused stairwell chamber) and **`THUNDER WALL`** (`THDR`, relentless rolling floor/rack tom motorik wall locked with a warm 26" kick, deep snare, and the diffused stereo stairwell chamber).

---

## 4. Generative Song Engine & Sung Phrasing

GAZE-1 builds full 4-section shoegaze songs (**INTRO → VERSE → WALL! → HAZE**) with dynamic filter/fuzz/wash contrast:
- **Instrumental vs. Sung Sections**: **`INTRO`** (bars 0–3) and **`HAZE`** (bars 20–23) are **100% instrumental** so the guitar wall and reverb wash breathe freely. Vocals/leads enter for **VERSE** (intimate stepwise syllables, closed `oo`/`oh` formants, breathing rests at Bar 2 & Bar 4) and soar in **WALL!** (sustained 5–8 step hooks opening to `ah`, preceded by a half-bar breath at the end of bar 11).
- **Generate New Song**: Long-press **OCT+** on hardware, press **Shift+R**, or click **Generate New Song** in the studio — picks a new shoegaze style, key, random generative engine (`GAZE / EUCLID / MARKOV / TURING / DRIFT / ANSWER`), vocal lead, and percussion kit.
- **Cycle Evolution (`EVOLVE: ON`)**: On Cycle 2+, progressions, lead phrases, strum accents, and texture mutate on Bar 0 and flow straight into `VERSE` so songs keep evolving.
- **Tap Tempo**: Tap **SEL** repeatedly on `SEQ` (`350–1200 ms`, hardware) or click **Tap Tempo** (web) to lock BPM (`60–160`).
- **Custom 4-Bar Chords (`MYCH`, `ARP` 2×)**: Turn Knobs 1–4 for Bars 1–4, or press **REC** on `MYCH` and play 4 root notes. Enable `MY CHORDS` on `PERF` (`HOME` 2×, Knob 2).

---

## 5. Recording & Sequence Song Composer (8 Slots: `S1–S8`)

### Step-Recording a Sequence
1. Stop playback and select a slot (`S1–S8` in Web Studio, or `SEQ` 2× Knob 1 **`SLOT`** on hardware).
2. Press **REC** (`STEP REC: PLAY KEYS`). The LCD displays the live 16-step grid.
3. Enter up to **32 steps**:
   - **Play a key**: Records that note and advances.
   - **Rest**: Tap **SEL** (hardware) or click a step pill to `·` (web).
   - **Tie / Sustain**: Tap **ARP** (hardware) or click **`+ Tie`** (web) to sustain the previous note smoothly.
   - **Undo / Backspace**: Tap **OCT-** (hardware) or click **`Undo`** (web).
4. Press **PLAY** — `REC` auto-disarms and your sequence plays immediately.

### Editing & Copying Slots (Web Studio)
- **Clickable 16-Step Grid**: Click any step to cycle **Note → Tie (`—`) → Rest (`·`)** (`Shift + Click` = Rest). **Scroll wheel** nudges pitch **±1 semitone** (**Shift + Scroll** = **±1 octave**).
- **Step Rate (`1×` / `½×`)**: Toggle per-slot speed between 8th-note steps and slower quarter-note phrasing.
- **Copy Slot**: Click **`Copy→Next`** to duplicate the current slot into the next slot (`S1 → S2`) for B-section variations.

### Composing a Full Song from `S1–S8`
Choose playback mode in **`PLAYBACK:`** (Web) or on **`SEQ` 3× (`SONG`)**:
1. **Generative**: Plays the generative/preset song while keeping all 8 saved slots intact.
2. **Single + Live Queue (`SLOT`)**: Loops the active slot; selecting another slot while playing queues it (`Queued: S2` / `>S2`) for the next loop downbeat.
3. **Song Chain (`CHN`)**: Chain up to **16 steps** (`S1 → S1 → S2 → S3…`). Web: **`+ Add Slot`** / `Undo` / `Clear`. Hardware (`SEQ` 3×): Knob 3 **`CHN+`** / Knob 4 **`CLR`**.
4. **4-Section Map (`SECT`)**: Assign `INTRO`, `VERSE`, `WALL!`, and `HAZE` to `S1–S8` or **`Auto`**. Web: **`4-SEC MAP`** dropdowns. Hardware (`SEQ` 4× `SMAP`): Knobs 1–4.
5. **Solo vs. `+ Backing Band`**: Toggle **`Backing Band: OFF (Solo)` / `ON (+Band)`** (or Knob 2 **`BAND`** on `SEQ` 3×).

---

## 6. Saving, Loading & Exporting (Hardware vs. Web Studio)

### On M-VAVE FM-1 Hardware
- **Save**: Press **`SAVE`**. If playback is stopped, GAZE-1 writes your active patch, all **8 sequence slots (`S1–S8`)**, per-slot `1× / ½×` rates, Song Chain, 4-Section Map, and Backing Band toggle immediately to internal SPI NOR flash (`SAVED TO FLASH`). If audio is playing, it displays `WILL SAVE ON STOP` and writes cleanly as soon as you stop playback so there is never an audio glitch.
- **Load**: Everything saved to flash loads automatically on power-on.
- **Export / Back Up Hardware Flash**: Connect the FM-1 over USB and use `MvaveFM1Unbricker` or the FM-1 Firmware Hub backup tool to dump your unit's flash image to your computer.

### In the Web Studio & Standalone HTML
- **Auto-Save & Auto-Load (Sequences & Song Arrangements)**: All 8 sequence slots (`S1–S8`), step rates, Song Chain, 4-Section Map, and Backing Band state **auto-save** to browser `localStorage` (`gaze_fm1_seq_slots_v1` and `gaze_fm1_seq_song_v1`) whenever you record or edit, and **auto-load** the next time you open the page in the same browser.
- **Save / Load / Export Full Song Packs (`.gaze.json`)**: Click **`Save .gaze.json`** in the composer bar to download a portable file containing your active rig, all **8 sequence slots (`S1–S8`)**, step rates, Song Chain, 4-Section Map, and Backing Band state; click **`Load .gaze.json`** to restore it on any device or browser.
- **Save / Load / Export Custom Rigs (`.json`)**: In the **Rig Presets** panel, save named rigs, click **Export Rigs JSON** to download `gaze-fm1-rigs.json`, and click **Import Rigs JSON** to load them on another device or browser.
- **Share a Rig via URL**: Click **Copy Share Link** to encode your current synth, guitar, and pedalboard rig into a `#rig=...` URL hash.
- **Export Stereo Audio (`.wav`)**: Click **Record WAV** to start/stop capturing 44.1 kHz 16-bit stereo audio directly from the WASM DSP engine; stopping downloads `gaze-fm1-session-*.wav`.
- **Export MIDI (`.mid`)**: Click **`Export .mid`** in the composer bar to download a Standard MIDI File (Type 1) at your current BPM containing your active sequence, Song Chain, 4-Section Map, or generative song (plus the 4-bar chord track when in Generative or `+Band` mode).
- **Offline PWA Installation**: When hosted over HTTPS, the Web Studio includes a `manifest.webmanifest`, GAZE-1 icon set, and offline Service Worker — click **`Install App`** (or browser "Add to Home Screen") to run GAZE-1 offline as a standalone app.

---

## 7. Performance Tools, MIDI & Diagnostics
- **6 Live Punch-In FX**: Hold **SEL** + keys `F3–A#3` (or click Punch-In pads in Web Studio) for momentary *Tape Stop*, *Bloom Max*, *Octave Fuzz*, *Trem Gate*, *LPF Wash*, and *Drum Drop*.
- **Infinite Cloud Freeze (Latch)**: Hold **SEL** + tap **`B3`** on hardware (or click **`Cloud Freeze`** in Web Studio / send MIDI **CC 66**) to lock the FDN cathedral reverb buffer into a self-sustaining shoegaze drone cloud so you can play live keys or vocal leads over it.
- **4 Scenes**: Hold **SEL** + **HOME / FX / ENV / LFO** to lock *Auto Form / Verse / Wall! / Bridge*.
- **Web MIDI Controller Support**: Click **MIDI** in the Web Studio to connect any USB MIDI keyboard (including your FM-1) with hot-plug support: Notes, **Pitch Bend → Whammy Bar**, **CC 1 → Wash**, **CC 71 → Fuzz**, **CC 74 → Cab LP**, **CC 64 → Feedback Swell**, **CC 66 → Cloud Freeze**, and **24 PPQN MIDI Clock Sync**.
- **Hardware Battery Icon, CPU Meter, Boot Splash & Screensaver**: On the physical FM-1, GAZE-1 displays a 1.8 s crimson waveform boot splash on power-on (press any key or button to skip immediately), shows a **persistent battery icon** in the top bar on every screen (rose-cream / amber / red), enters a dark **ambient oscilloscope screensaver** after 2 minutes of idle (playback keeps running uninterrupted; press any key/button or turn any knob to wake), and pressing **`GLO` (2× `STUD`)** shows live **`CPU XX%  PK YY%`** headroom (out of the 5.8 ms audio IRQ budget) in the bottom status bar.
- **FM-1 Live Companion App Support (USB-MIDI)**: GAZE-1 enumerates as **`GAZE-1 FM-1`** and implements all four FM-1 Live protocols (silent until an app sends `HELLO`): **Screen Reader** (`F0 7D 53 52`, with GAZE-1's hosted words dictionary), **Big Screen Mirror** (`F0 7D 46 53 00/01`, RLE-encoded 240×240 RGB565), **Key Lights & Remote Panel** (`F0 7D 46 53 04/05/06/07`), and **PANEL OUT** (`F0 7D 50 4F`).
