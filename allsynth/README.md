# All Synth

A web synthesizer with many kinds of synthesis and few controls. It does not use the FM-1 and is separate from the GAZE-1 studio in `web/`.

It is **not deployed**: `web/build_site.py` does not include this folder.

## Try it

    node tools/build.js

Then open `build/all-synth.html`. It is one file, works offline and needs no server.
To work on the source, serve this folder (`python3 -m http.server`) and open it at `http://localhost:8000/`.

## What is in it

- 24 kinds of synthesis with several versions each, 17 effects, 10 spaces, and a second sound that can be blended in.
- 100 preset sounds, matched for loudness, and 4 more that play your own recording.
- 25 generative song styles that compose a new song each time, and 9 written pieces. *Grand tour of synthesis* plays all 24 kinds.
- Six main sliders: Shape, Tone, Movement, Length, Effect, Space. Everything else is folded away.
- Keys, chords, drum pads, a glide pad and one big button; arpeggiator, four-layer looper, MIDI in, MP3 and WAV recording, links to share sounds and songs.

## Hearing and speaker safety

Every sound goes through the guard (`Guard` in `src/effects.js`), which cannot be turned off. It drops broken samples, removes rumble and DC, turns down harsh treble and steady loudness, eases in after silence, and holds every peak at or below -6 dBFS (-14 in gentle mode). The volume slider can only turn down from there. A web page cannot know how loud the device itself is set, so start low.

## Accessibility

Native controls with names, full keyboard use, screen reader announcements, one-button and scanning play, captions, a light per part, vibration, larger sizes, high contrast, dark and light looks, less motion, mono and balance. Escape stops all sound.

## Files

`src/` runs unchanged in the audio thread, the page and Node. `synth.js` holds voices, parts, songs, looper and arpeggiator; `engines.js` the kinds of synthesis; `effects.js` effects, spaces and guard; `music.js` styles; `pieces.js` written pieces; `presets.js` sounds; `levels.js` is generated.

## Tests

    node tests/safety.js              # tries to get something dangerous past the guard
    node tests/songs.js 40            # plays 40 seconds of every song
    node tests/browser.js [axe.min.js]  # drives the page in Chromium (needs Playwright); axe-core adds the accessibility checks
    node tests/levels.js              # after changing a sound: measures loudness again, rewrites src/levels.js
    node tests/tune.js                # after changing the pipe models: rewrites their tuning table

## The FM-1 trial

`fm1/` is a small firmware sibling of this page for the M-VAVE FM-1, under its own licence (GPL-3.0-only). See `fm1/README.md`.

## Licences

Except for `fm1/`, the code follows this repository's `LICENSE`. `vendor/` holds the Atkinson Hyperlegible Next font (SIL OFL 1.1) and lamejs (see `vendor/LAME-LICENSE.txt`). The written pieces are traditional or in the public domain, except those made for All Synth.
