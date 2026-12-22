/* All Synth: the preset sounds. Each line is one patch:
 *  name | engine.kind | shape tone movement length | effect amount | space amount | finer settings */
(() => {
  'use strict';
  const AS = globalThis.AS;
  const TXT = `
# Keys
Midnight electric piano | fm.0 | 42 60 18 58 | tremolo 25 | room 30 | rate=62 mv=tremolo
Felt piano | pluck.3 | 40 40 6 66 | none 0 | hall 34 | thick=22
Bright stage piano | pluck.3 | 72 78 5 62 | chorus 25 | room 25 | thick=30
Harpsichord | pluck.4 | 70 86 0 52 | none 0 | room 40 | thick=18
Club organ | organ.0 | 60 72 10 45 | rotary 60 | room 20 |
Percussion organ | organ.2 | 28 60 8 44 | rotary 30 | spring 22 |
Cathedral organ | organ.1 | 88 82 0 58 | none 0 | cathedral 55 |
Toy piano | modal.0 | 90 85 0 60 | none 0 | room 22 | octave=1
Clavi funk | sync.1 | 30 66 0 30 | wah 60 | room 15 | bite=70 edge=35
Accordion | analog.0 | 78 62 14 48 | tremolo 12 | room 25 | thick=62 attack=60
# Plucks and mallets
Nylon guitar | pluck.0 | 45 55 5 58 | none 0 | room 34 |
Steel twelve-string | pluck.1 | 66 78 6 66 | chorus 45 | hall 30 | thick=45
Concert harp | pluck.2 | 35 60 0 66 | none 0 | hall 45 |
Buzzing strings | pluck.5 | 60 74 10 70 | none 0 | hall 36 |
Marimba | modal.0 | 42 60 0 62 | none 0 | room 34 |
Vibraphone | modal.1 | 40 58 46 62 | none 0 | hall 34 | mv=tremolo rate=78
Thumb piano | modal.6 | 55 62 0 66 | none 0 | room 38 |
Steel pan | modal.5 | 52 70 22 64 | none 0 | plate 34 | rate=78
Trance pluck | super.0 | 55 58 0 20 | none 0 | pingpong 46 | bite=85 edge=20
Digital pluck | wavetable.4 | 45 62 12 22 | none 0 | echo 40 | bite=70 mv=morph
Rubber band | pd.2 | 34 46 0 24 | none 0 | room 22 | bite=90
# Bells and glass
Temple bell | modal.3 | 48 70 0 78 | none 0 | cathedral 40 |
Crystal glass | modal.2 | 40 72 0 74 | none 0 | shimmer 40 | octave=1
Singing bowl | modal.7 | 30 60 0 86 | none 0 | hall 45 |
Great gong | modal.4 | 60 60 0 92 | none 0 | cathedral 45 | octave=-1
Digital bell | fm.1 | 55 70 8 70 | chorus 25 | hall 45 |
Frozen glass | fm.5 | 46 74 10 74 | none 0 | shimmer 50 |
Music box | modal.6 | 82 88 0 60 | none 0 | room 40 | octave=1
Robot chimes | ring.0 | 78 70 0 56 | none 0 | pingpong 40 | bite=50
# Bass
Deep sub | analog.1 | 12 34 0 45 | drive 22 | room 0 | octave=-1
Acid line | analog.0 | 50 34 0 28 | drive 45 | echo 18 | octave=-1 edge=82 bite=78 glide=22
Rubber FM bass | fm.3 | 48 52 0 40 | none 0 | room 6 | octave=-1
Picked bass guitar | pluck.6 | 55 58 0 60 | drive 14 | room 10 | octave=-1
Growl bass | sync.0 | 36 44 46 45 | drive 40 | room 8 | octave=-1 mv=sweep rate=66
Reese bass | analog.0 | 50 42 25 50 | phaser 30 | room 8 | octave=-1 thick=92 mv=drift
Game bass | chip.1 | 0 80 0 32 | none 0 | room 0 | octave=-1
Bent wave bass | pd.0 | 52 50 0 38 | none 0 | room 6 | octave=-1 bite=60
Folded bass | fold.1 | 46 50 10 42 | none 0 | room 8 | octave=-1 bite=50 mv=morph
# Leads
Singing saw | analog.0 | 50 62 34 52 | none 0 | echo 38 | glide=30 thick=28
Whistle | analog.0 | 2 60 38 52 | none 0 | hall 42 | glide=40 octave=1
Tearing sync | sync.0 | 62 68 32 48 | none 0 | pingpong 32 | mv=morph rate=30 glide=20
Vector lead | vector.1 | 55 66 30 50 | chorus 25 | echo 32 | glide=18
Game hero | chip.0 | 45 90 24 42 | none 0 | echo 26 | rate=60
Game arpeggio | chip.2 | 10 88 0 40 | none 0 | echo 22 |
Brass section | fm.2 | 52 62 12 48 | chorus 18 | hall 32 | thick=35 bite=40
Synth brass | super.0 | 30 46 8 48 | none 0 | hall 34 | bite=62 attack=62
Fuzz guitar | pluck.1 | 62 66 14 76 | fuzz 55 | echo 26 |
Theremin | additive.0 | 6 48 52 60 | none 0 | hall 48 | glide=82 rate=58
Robot solo | ring.1 | 34 60 26 48 | ringmod 30 | echo 26 | glide=20
# Pads
Warm analog pad | analog.0 | 62 42 34 84 | chorus 40 | hall 52 | thick=62 mv=drift
Hyper strings | super.0 | 70 60 12 80 | none 0 | hall 52 | mv=drift
Glass horizon | wavetable.1 | 40 62 48 88 | chorus 30 | shimmer 60 | mv=morph rate=25
Slow orbit | vector.0 | 30 58 70 86 | none 0 | space 40 | thick=40 mv=drift
Northern lights | additive.1 | 58 62 60 90 | none 0 | shimmer 62 | mv=drift
String machine | super.1 | 42 54 10 74 | phaser 55 | hall 40 |
Phase dawn | pd.2 | 38 48 55 88 | flanger 30 | hall 55 | mv=morph rate=18 thick=40
Pulsar haze | pulsar.1 | 30 50 50 86 | chorus 45 | space 40 | mv=morph rate=15
Worn cassette pad | wavetable.0 | 60 46 30 84 | tape 70 | hall 45 | mv=drift thick=45
# Strings and wind
Solo violin | bowed.0 | 45 62 34 60 | none 0 | hall 42 | rate=66
Cello | bowed.1 | 45 52 30 62 | none 0 | hall 38 | octave=-1 rate=64
Glassy bow | bowed.2 | 38 66 20 76 | none 0 | shimmer 45 |
Wooden flute | blown.0 | 40 60 28 58 | none 0 | hall 40 | rate=62 octave=1
Clarinet | blown.1 | 40 52 16 56 | none 0 | room 36 | rate=62
Breathy pipes | blown.2 | 60 64 14 54 | none 0 | hall 46 | octave=1
Reed organ | wavetable.3 | 62 50 12 60 | none 0 | room 36 | thick=35 mv=tremolo
# Voices
Ah choir | vocal.0 | 4 56 24 80 | chorus 45 | cathedral 46 | thick=55 rate=58
Oo choir | vocal.0 | 96 50 20 80 | chorus 40 | hall 52 | thick=50 rate=56
Low monks | vocal.1 | 74 48 16 84 | none 0 | cathedral 56 | octave=-1 thick=45
Talking robot | vocal.2 | 40 64 78 46 | ringmod 18 | room 22 | mv=steps
Vowel wobble | vocal.1 | 40 62 80 50 | none 0 | echo 26 | mv=morph rate=46
Whispers | vocal.3 | 30 62 70 72 | none 0 | cathedral 48 | mv=morph rate=30
Speaking table | wavetable.2 | 50 60 78 50 | none 0 | echo 26 | mv=morph rate=42
# Textures and nature
Wind | noise.0 | 45 60 0 88 | none 0 | hall 30 |
Sea | noise.1 | 45 70 0 90 | none 0 | hall 15 |
Rain | noise.2 | 50 80 0 88 | none 0 | room 25 |
Campfire | noise.3 | 45 70 0 86 | none 0 | room 12 |
Birds | noise.4 | 45 90 0 88 | none 0 | hall 34 |
Breath tone | noise.5 | 25 66 20 78 | none 0 | cathedral 50 | mv=drift
Choir cloud | grain.0 | 40 60 60 84 | none 0 | shimmer 52 |
Glass cloud | grain.2 | 40 70 80 82 | none 0 | space 48 |
Crowd chatter | grain.3 | 50 60 50 80 | none 0 | hall 45 | octave=1
Broken radio | chaos.0 | 82 54 50 60 | crush 45 | echo 28 | mv=steps
Strange attractor | chaos.1 | 40 52 30 62 | none 0 | dub 32 | mv=drift
Endless climb | endless.0 | 78 70 0 86 | none 0 | hall 40 |
Endless fall | endless.1 | 24 60 0 86 | phaser 35 | hall 40 |
# Effects showcase
Dub siren | sync.1 | 45 54 88 48 | none 0 | dub 56 | mv=vibrato rate=36
Jet strings | super.0 | 60 62 10 78 | flanger 75 | hall 38 |
Stutter chords | super.0 | 50 66 0 72 | stutter 80 | pingpong 34 |
Talk box | analog.0 | 58 72 10 52 | talk 90 | room 18 | glide=18
Tilted bells | fm.1 | 45 66 0 70 | shift 34 | hall 40 |
Ringing tube | noise.5 | 60 70 0 40 | comb 80 | plate 40 |
Fifths and octaves | wavetable.0 | 45 56 20 60 | harmony 80 | hall 42 |
Old sampler choir | grain.0 | 45 58 30 66 | crush 55 | plate 30 |
Side-to-side piano | fm.0 | 34 66 0 62 | autopan 80 | echo 28 |
# Drums
Round drum machine | drums.0 | 50 72 0 50 | none 0 | room 14 |
Dusty drum kit | drums.1 | 46 58 0 46 | tape 40 | room 26 |
Punchy drum machine | drums.2 | 50 80 0 46 | none 0 | room 12 |
Game drums | drums.3 | 50 90 0 42 | none 0 | room 0 |
Hand drums | drums.4 | 50 70 0 52 | none 0 | room 34 |
Distant thunder drums | drums.0 | 24 52 0 80 | none 0 | cathedral 46 |
# Your sounds
My recording | sample.0 | 0 90 0 66 | none 0 | room 20 |
My recording, looped | sample.1 | 0 80 10 66 | none 0 | hall 28 |
My recording, backwards | sample.2 | 0 80 0 66 | none 0 | hall 34 |
My recording, as a cloud | grain.4 | 30 70 50 80 | none 0 | shimmer 44 |`;
  const list = []; let group = '';
  for (const line of TXT.trim().split('\n')) {
    if (line[0] === '#') { group = line.slice(2); continue; }
    const [name, eng, mac, fx, sp, fine] = line.split('|').map((x) => x.trim()), [e, k] = eng.split('.'), m = mac.split(/\s+/).map((x) => x / 100), [f, fa] = fx.split(' '), [s, sa] = sp.split(' ');
    const p = { name, e, k: +k, shape: m[0], tone: m[1], move: m[2], length: m[3], fx: f, amount: fa / 100, sp: s, space: sa / 100 };
    for (const t of (fine || '').split(/\s+/).filter(Boolean)) { const [a, b] = t.split('='); p[a] = a === 'mv' || a === 'filter' ? b : a === 'octave' ? +b : b / 100; }
    p.id = name.toLowerCase().replace(/[^a-z0-9]+/g, '-'); p.group = group; list.push(p);
  }
  AS.PRESETS = list;
  AS.presetBy = (id) => list.find((p) => p.id === id);
  AS.sound = (id, over) => { const p = AS.presetBy(id); if (!p) throw new Error(`no preset ${id}`); const o = Object.assign({}, p, over); if (AS.LEVELS && o.level === undefined) o.level = AS.LEVELS[id] || 0; return o; };
})();
