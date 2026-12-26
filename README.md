# GAZE-1 v0.95 beta — Shoegaze Synthesizer, Effects Rig & Song Creator for M-VAVE FM-1

**GAZE-1** (firmware identity `FM-1_960`) is an open-source, pure-integer shoegaze synthesizer, 7-pedal stereo effects rig, generative song engine, and 8-slot sequence song composer for the **M-VAVE FM-1** handheld synth—plus a bit-exact **WebAssembly browser studio** running the exact same C firmware.

- **Live Web Studio (GitHub Pages):** https://sfrey.github.io/gaze-fm1/
- **Firmware Download (`v0.95 beta`):** https://sfrey.github.io/gaze-fm1/download.html
- **Full User Manual:** [docs/MANUAL.md](docs/MANUAL.md) · https://sfrey.github.io/gaze-fm1/manual.html
- **1-Page Printable Cheat Sheet:** [docs/CHEATSHEET.md](docs/CHEATSHEET.md) · https://sfrey.github.io/gaze-fm1/cheatsheet.html

---

> [!WARNING]
> **Hardware Safety & Flash Chip Compatibility — Read Before Flashing**
> - **Tested on physical M-VAVE FM-1 hardware (old `P25Q80` chip):** GAZE-1 has been flashed and played on real FM-1 hardware equipped with the original **Puya `P25Q80` (`0x856014`)** flash chip, as well as verified in WebAssembly and passing all `pi32v2` link, `.ram_text`, and HAL boundary checks.
> - **Newer `UC25HQ80` chip is whitelisted in code, not yet tested on physical hardware:** `FL_JEDEC_OK` in `firmware/hal/fm1_flash_map.h` accepts both **Puya `P25Q80` (`0x856014`)** and **UC25HQ80 (`0xB36014`)** across the app, OTA loader, and `OCT-` USB rescue mode, and GAZE-1 runs single-core to avoid second-core RAM instability reported on some units. If you have a newer `UC25HQ80` unit, test `build/gaze-fm1.fwsc` in Joakim Eriksson's chip-level emulator (`fm1-emu?chip=uc25hq80`) first and back up your factory flash before flashing.
> - **Back up your factory flash first:** The FM-1 has a single flash bank and no hardware recovery button. Always back up your unit's flash (e.g. with `MvaveFM1Unbricker`), use a reliable USB data cable, and do not unplug while flashing. If an install is interrupted, hold **`OCT-`** while powering on for USB rescue mode (or use the chip's `WL80UBOOT` mask-ROM mode as a fallback). Flashing custom firmware is at your own risk.

---

## 60-Second Quick Start

### Option A — Play in Your Browser (No Hardware Needed)
Open the [Live Web Studio](https://sfrey.github.io/gaze-fm1/) or [web/gaze-fm1-standalone.html](web/gaze-fm1-standalone.html) in any modern browser (or serve `web/` over HTTP for AudioWorklet mode):
1. Press **Space** or click **PLAY** to start a shoegaze song.
2. Play the 27-key keyboard (`Z–M` for `F3–E4`, `Q–O` for `F4–G5`), drag the **Whammy Bar** (or hold `↓` / `↑`), or tap the **6 Chord Pads**.
3. Long-press **OCT+** (or press **Shift+R**) to generate a brand-new shoegaze song.
4. To record your own melody: stop playback, click **REC**, tap keys (or click the 16 **STEPS** pills), and press **PLAY**.

### Option B — Flash onto an M-VAVE FM-1
1. Back up your FM-1's factory flash first and read the safety notice above.
2. Connect your M-VAVE FM-1 over USB.
3. Flash `build/gaze-fm1.fwsc` (identity `FM-1_960`, `612,235 B`) using the included installer:
   ```bash
   python3 tools/fm1_install.py build/gaze-fm1.fwsc
   ```
4. Press **PLAY** to audition, turn **Knobs 1–4** on `HOME` (`GLIDE · FUZZ · OP2 · WASH`), and press **SAVE** to store your patch, sequences, and song arrangement to flash.

---

## What's New in v0.95 beta
- **Whole songs, not loops**: four song forms (`SONG`, `SLOW BUILD`, `TWO PEAKS`, `DRONE`, 48–64 bars) with intro, verses, choruses, a bridge, a bigger last chorus and an outro that dissolves; chords change on the 4- and 8-bar phrase grid; every bar is 4/4.
- **Melodies built like songs**: a 2-bar motif, its answer, the motif again and a cadence, with stepwise passing tones between chord tones (ideas from the tune maker in the sibling Valvette firmware); the second verse sings the same tune.
- **New drum engine** (`firmware/src/gaze_drums.h`): layered, polyphonic drums with a drum-bus compressor, 8 re-voiced kits, and a kick and snare you can hear on small speakers through a wall of guitars.
- **A drummer**: 9 grooves (`AUTO`, `DRIVE`, `HALF-TIME`, `MOTORIK`, `BAGGY`, `FLOOR TOMS`, `BLAST`, `BALLAD`, and `LOOP '91`, the *Loveless*-style sampled loop that the `LOVELORN` patches now use) × 8 kits, and 4 fill modes (`PHRASE`, `OFF`, `EVERY 4`, `BUSY`): crashes on each new part, crash-riding walls, big fills and dead stops into choruses, a snare build into the last one. `SEQ` Knobs 3–4 on the FM-1 (drum level moved to `BAND` Knob 4), or the **Drummer** chips in the Web Studio.
- v0.9 saves still load (groove `AUTO`, fills `PHRASE`).

## Highlights
- **Sound, Vocal Harmony & Drum Engine**: 4-operator FM + 6 triple-oscillator guitar pickup models (`Glidemaster`, `Panther`, `Chime 12-Str`, `Acoustic`, `Twang Bridge`, `Baritone`) + **8 human shoegaze vocal leads** with smooth voice-leading, **chord-following 2-part harmony duet** (for songs & live solos backed by the band), and reverb/tremolo wall glue + **9 drummer grooves × 4 fill modes** over **8 percussion kits** (`Shoegaze Kit`, `Tape Loop`, `Tamb + Shaker`, `Submerged`, `Live Room`, `Bronze Wash`, plus booming stairwell kits `Slam Room` & `Thunder Wall`), zero-DC idle DSP, 100% fixed-point integer arithmetic.
- **7-Pedal Shoegaze Rig + Cloud Freeze**: 3-mode Reverse Reverb (`Reverse Gate`, `Cloud Bloom`, `True Backward`), Asymmetric/Octave Fuzz, Analog Amp Tremolo, Chorus, Delay, Hall, Shimmer, Pre/Post-Fuzz routing toggle, spring-loaded Glide Whammy Bar, and latched **Infinite Cloud Freeze** (`SEL + B3` / Web / MIDI CC 66).
- **Generative Song Engine & Living-Band Variation**: 8 shoegaze styles, 6 generative engines, 4 harmonic form pacing styles, 3 breathing & space modes, automatic Cycle 2+ evolution (`EVOLVE`), and organic per-bar micro-variation (subtle BPM rubato that pushes in the walls, tremolo, and fuzz/cabinet drift).
- **8-Slot Sequence Song Composer**: Step-record or live-overdub into `S1–S8` with Note Ties, Undo, `1× / ½×` step rate, Slot Copy, **Bar-Quantized Live Queueing**, **16-Step Song Chain**, **4-Section Song Mapper** (`INTRO / VERSE / WALL! / HAZE`), and **Solo vs. `+ Backing Band`** toggle.
- **Hardware, FM-1 Live & Offline PWA Studio**: Custom crimson waveform boot splash, sub-page LCD breadcrumb dots, and real-time `CPU XX% PK YY%` headroom meter (`GLO` 2×) on the FM-1 TFT; full **FM-1 Live** USB-MIDI companion support (Screen Reader with `words/` dictionary, Big Screen RLE Mirror, Key Lights & Remote Panel, and PANEL OUT); installable offline PWA Web Studio with hot-plug Web MIDI, Tap Tempo, Stereo WAV recorder, Type 1 `.mid` export, and portable `.gaze.json` song-bank save/load.

---

## Building from Source
```bash
# Build flashable FM-1 firmware (build/gaze-fm1.fwsc)
./build.sh

# Build WebAssembly emulator (web/gaze-fm1.wasm)
./web/build_wasm.sh

# Build self-contained standalone HTML (web/gaze-fm1-standalone.html)
python3 web/build_standalone.py

# Run automated browser & audio QA
python3 tests/qa_v20.py
```

## A Note from the Creator

Shoegaze has limitless variety — from whisper-quiet ambient haze to towering walls of fuzz — and GAZE-1 simply hopes to capture some of it in a pocket synth. I am neither a professional coder nor a shoegaze master; this project is an experiment built out of love for the sound. Suggestions, bug reports, issues, and forks from this repository are always warmly welcome.

## Contributors

- **sfrey** — Creator & direction
- **Gemini** — Co-contributor
- **Muse** — Co-contributor
- **Claude** — Co-contributor

See [CONTRIBUTORS.md](CONTRIBUTORS.md). Built on top of the open-source M-VAVE FM-1 bare-metal SDK (`zvenson/dinghy`).
