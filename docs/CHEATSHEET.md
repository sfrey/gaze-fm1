# GAZE-1 v0.95 beta — 1-Page Cheat Sheet

## FM-1 Hardware Pages & 4 Knobs

| Button | Page | Knob 1 | Knob 2 | Knob 3 | Knob 4 |
|---|---|---|---|---|---|
| **HOME** (1×) | `HOME` | `GLIDE` (whammy) | `FUZZ` (drive) | `OP2` (Mod/Car) | `WASH` (macro) |
| **HOME** (2×) | `BAND` | `GTR` (6 models) | `LVOC` (8 vocals) | `KIT` (8 kits: `KIT/TAPE/TAMB/SUBM/ROOM/BRNZ/SLAM/THDR`) | `DRUMS` (level) |
| **FX** (1×) | `FX-A` | `REV-B` (reverse) | `FUZZ` (drive) | `OCTAV` (octave) | `CABLP` (cab LP) |
| **FX** (2×) | `FX-B` | `CHOR` (chorus) | `DELAY` (echo) | `HALL` (reverb) | `SHIMR` (shimmer) |
| **FX** (3×) | `GTR+` | `GTR` (6 models) | `REVM` (3 rev modes) | `TRMD` (trem dep) | `TRMR` (trem rate) |
| **FX** (4×) | `BYP` | `PEDAL` (1–7) | `STATE` (ON/BYP) | `ALL` (enable all) | `ORDER` (RV>FZ) |
| **ENV** | `ENV` | `ATK` | `DEC` | `SUS` | `REL` |
| **LFO** | `LFO` | `RATE` | `DEPTH` | `OP2` (Mod/Car) | `WOBBL` (tape) |
| **EDIT** | `EDIT` | `DETUN` | `OP2RT` (ratio) | `OP3LV` | `OP4FB` |
| **SEQ** (1×) | `SEQ` | `BPM` | `SONG` (P1–12/#) | `GROOV` (`AUTO/DRIV/HALF/MOTR/BAGY/TOMS/BLST/BALD/LOOP`) | `FILLS` (`PHRS/OFF/4BAR/BUSY`) |
| **SEQ** (2×) | `SEQ2` | `SLOT` (`S1–S8`) | `LLVL` (lead vol) | `LOCT` (octave) | `LVOC` (`OOH/AAH/CHR/ANG/HUM/DSK/VEL/SGH`) |
| **SEQ** (3×) | `SONG` | `MODE` (SLOT/CHN/SEC) | `BAND` (SOLO/BAND) | `CHN+` (add/pop) | `CLR` (reset) |
| **SEQ** (4×) | `SMAP` | `INTR` (`S1–S8`/AUTO) | `VRSE` (`S1–S8`/AUTO) | `WALL` (`S1–S8`/AUTO) | `HAZE` (`S1–S8`/AUTO) |
| **ARP** (1×) | `ARP` | `STRUM` | `CHORD` | `ARP` (mode) | `SWING` |
| **ARP** (2×) | `MYCH` | `BAR1` | `BAR2` | `BAR3` | `BAR4` |
| **ARP** (3×) | `PADS` | `PAD` (6 chords) | `STRM` (strum) | `STOP` (release) | `KEY` (root) |
| **GLO** (1×) | `GLO` | `WALL` (level) | `BASS` (level) | `MIDI` (channel) | `ORDER` (FX) |
| **GLO** (2×) | `STUD` | `WIDE` (stereo) | `SOLO` (live lead) | `FDBK` (self-osc) | `SCEN` (scene) |

---

## Hardware Shortcuts & Combos

| Action | Shortcut |
|---|---|
| **Generate New Song** | **Long-press `OCT+`** (~0.45 s) |
| **Step-Record Melody** | While stopped: **`REC`** → play keys → **`PLAY`** |
| **Step-Rec: Rest / Tie / Undo** | **`SEL`** = Rest · **`ARP`** = Tie/Hold · **`OCT-`** = Undo |
| **Live Queue Next Slot** | While playing (`SLOT` mode): turn `SEQ` (2×) Knob 1 **`SLOT`** |
| **Tap Tempo** | On `SEQ`: tap **`SEL`** repeatedly (`350–1200 ms`) |
| **Toggle `EVOLVE`** | On `SEQ`: single tap **`SEL`** |
| **Toggle Pre/Post-Fuzz** | On `FX-A` or `FX-B`: tap **`SEL`** |
| **Cycle Tremolo Shape** | On `GTR+`: tap **`SEL`** |
| **6 Punch-In FX** | Hold **`SEL`** + keys `F3` (Tape Stop), `F#3` (Bloom), `G3` (Octave Fuzz), `G#3` (Trem Gate), `A3` (LPF Wash), `A#3` (Drum Drop) |
| **Cloud Freeze (Latch)** | Hold **`SEL`** + tap **`B3`** — freezes infinite cathedral reverb cloud so you can play live keys/vocals over it |
| **CPU Headroom Meter** | Press **`GLO`** (2× `STUD`) — bottom status bar shows live `CPU XX% PK YY%` |
| **4 Performance Scenes** | Hold **`SEL`** + **`HOME`** (Auto) / **`FX`** (Verse) / **`ENV`** (Wall!) / **`LFO`** (Bridge) |
| **Save All to Flash** | Press **`SAVE`** (saves patch, `S1–S8`, rates, chain & 4-sec map) |

---

## Web Studio Keyboard & Step-Grid Shortcuts

| Control | Action |
|---|---|
| **`Z–M`** / **`Q–O`** | Play 27-key keyboard (`F3–E4` / `F4–G5`) |
| **`Space`** | Play / Stop |
| **`Enter`** | Strum active chord |
| **`↓` / `↑`** | Glide Whammy Bar dip / pull-up |
| **`Shift + R`** | Generate New Song |
| **Step Pill Click** | Cycle **Note → Tie (`—`) → Rest (`·`)** |
| **Step Pill `Shift + Click`** | Clear step to Rest (`·`) |
| **Step Pill Scroll Wheel** | Nudge pitch **±1 semitone** (`Shift + Scroll` = **±1 octave**) |
| **Cloud Freeze** | Click **`Cloud Freeze`** (or MIDI **CC 66**) to latch infinite reverb drone |
| **Song Pack Backup** | **`Save .gaze.json`** / **`Load .gaze.json`** (full patch + `S1–S8` + chain + 4-sec map) |
| **Web MIDI** | Click **MIDI** (hot-plug): Notes, Pitch Bend → Whammy, CC 1/71/74/64/66, 24 PPQN Clock |
