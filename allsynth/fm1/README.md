# All Synth for the FM-1 (trial)

A small sibling of the All Synth web page for the M-VAVE FM-1: six kinds of synthesis, 24 sounds, a chorus, a hall and one style of generative song. This trial is for finding out how much fits the FM-1's processor. **It has not run on a real FM-1 yet.**

## Before you install

1. **Back up your FM-1's factory flash first**, for example with [MvaveFM1Unbricker](https://github.com/Quixotic7/MvaveFM1Unbricker). The FM-1 has one flash bank and no recovery button.
2. Have the `.fwsc` file of the firmware you use now, so that you can go back.

## Install

On a computer, with the FM-1 on a USB data cable:

    pip install mido python-rtmidi
    python3 tools/fm1_install.py allsynth-fm1.fwsc

Don't unplug it while it writes. If an install is interrupted, run the same command again: the update loader stays on the FM-1 and finishes. (Holding OCT− at power-on is meant to open a USB rescue mode, but it does not appear on every FM-1.) To go back, install your previous firmware's `.fwsc` the same way.

Its identity is `FM-1_848`. No other FM-1 firmware found on GitHub in December 2026 uses it.

## Controls

| Control | What it does |
| --- | --- |
| PRESETS | chooses one of 24 sounds |
| ALGORITHM | chooses the kind of synthesis |
| Knobs 1 to 4 | Shape, Tone, Move, Length |
| FX, then knobs 1 to 4 | Effect, Space, Speed, Song level (HOME goes back) |
| SELECT | the song's speed |
| PLAY | starts and stops the song; play along on the keys |
| REC | a new song |
| SEL | a surprise sound |
| EDIT | undoes your changes to the sound |
| OCT− / OCT+ | lower and higher |
| SAVE | keeps the sound for the next power-on |
| GLO | the processor page; REC there runs the processor test |

ENV, LFO, ARP and SEQ do nothing in this trial.

## The processor test

Press **GLO**, then **REC**. It is silent for about six seconds, then lists what one voice of each kind, the chorus, the hall and the guard cost, in percent. The page before the test shows the load now, the highest load, and how often the sound was late. If time runs short, the firmware lets the quietest voices go (12 down to 5).

## Safety

Every sound goes through a guard that removes rumble, turns down harsh treble and steady loudness, and holds peaks at or below -3 dB of what the platform allows. It cannot know how loud your headphones or amplifier are set, so start low.

## Build and test

    sh tools/get_toolchain.sh        # JieLi's compiler
    git clone --depth 1 --branch AC79NN_SDK_V1.2.1_2023-12-13 https://gitee.com/Jieli-Tech/fw-AC79_AIoT_SDK.git ~/fw-AC79_AIoT_SDK
    sh build.sh                      # build/allsynth-fm1.fwsc
    sh tests/run_tests.sh

The sound is `firmware/src/as_dsp.h`, the song `as_song.h`, the sounds `as_presets.h`, the screens and controls `allsynth.c`. `tools/gen_tables.py` writes `as_tables.h`. The rest is the platform; see `docs/API.md` and `docs/RULES.md`.

## Licences and credits

This folder is GPL-3.0-only (`LICENSE`). If you give someone the firmware, give them its source under the same licence.

- The platform (`firmware/hal`, `firmware/loader`, `platform.c`, the USB, update and screen code, `tools/`): (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments ([Felucca](https://github.com/hugelton/Felucca)), with changes from [SLOOP](https://github.com/isod89/sloop-fm1) (isod89), M. Geisler (genkigenki, SMK-37 parts) and zvenson (OberVave and Dinghy: storage, wiring, the update loader's screen, host mode, docs; the loader screen's idea and letters come from [Skiff](https://github.com/illuminus5/skiff) by illuminus5). The MIDI input's ring reading is from Felucca Salt by ChanceTheMaker. Taken here from Valvette (sfrey).
- FM-1 Live support comes from GAZE-1 (sfrey).
- All Synth's own files: (C) 2026 sfrey, written with Claude (Anthropic).
- The Terminus font is under the SIL OFL 1.1 (`assets/fonts/Terminus-LICENSE.txt`). JieLi's boot files (Apache-2.0) are read from the SDK at build time and are part of the package, not of this tree.

Not made or endorsed by M-VAVE or Hügelton Instruments.
