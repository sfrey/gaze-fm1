/* Builds build/all-synth.html: the whole studio in one file that works offline, from a disk, or on any host. node tools/build.js */
'use strict';
const fs = require('fs'), path = require('path'), R = path.join(__dirname, '..'), rd = (f) => fs.readFileSync(path.join(R, f), 'utf8');
const CORE = ['dsp', 'engines', 'effects', 'synth', 'presets', 'levels', 'levels-fn', 'music', 'pieces', 'report', 'worklet'], safe = (s) => s.replace(/<\/script/gi, '<\\/script').replace(/<!--/g, '<\\!--');
let h = rd('index.html'); const font = fs.readFileSync(path.join(R, 'vendor/atkinson-hyperlegible-next-latin-wght-normal.woff2')).toString('base64');
h = h.replace('<link rel="stylesheet" href="src/style.css">', () => `<style>\n${rd('src/style.css').replace(/url\("\.\.\/vendor[^)]*\)/, () => `url("data:font/woff2;base64,${font}")`)}</style>`);
h = h.replace('<title>All Synth</title>', '<title>All Synth</title>\n<meta name="claude:search" content="A playable web synthesizer with 24 kinds of synthesis, 100 preset sounds, written pieces and songs that compose themselves. Six sliders shape any sound; play by keys, chord buttons, a glide pad, drum pads or a single button. Red, white and black like a stage keyboard. Also called a virtual synth, groovebox or generative music maker.">');
const core = CORE.map((f) => `/* ${f}.js */\n${rd(`src/${f}.js`)}`).join('\n;\n');
// the instrument's source is kept once, as text: the page runs it for names and lists, and hands the same text to the audio thread
h = h.replace(/<script src="src\/dsp\.js"><\/script>[\s\S]*<script src="src\/report\.js"><\/script>/, () => `<script type="text/plain" id="core">\n${safe(core)}\n</script>\n<script>window.ALLSYNTH_CORE = document.getElementById('core').textContent;{ const s = document.createElement('script'); s.textContent = window.ALLSYNTH_CORE.split('/* worklet.js */')[0]; document.head.append(s); }</script>\n<script>${safe(rd('vendor/lame.min.js'))}</script>`);
for (const f of ['audio', 'surface', 'app']) h = h.replace(`<script src="src/${f}.js"></script>`, () => `<script>\n${safe(rd(`src/${f}.js`))}</script>`);
if (/src="(src|vendor)\//.test(h.replace(/s\.src = 'vendor[^;]*;/, ''))) throw new Error('something is not inlined');
fs.mkdirSync(path.join(R, 'build'), { recursive: true }); fs.writeFileSync(path.join(R, 'build/all-synth.html'), h); console.log(`build/all-synth.html ${(h.length / 1024).toFixed(0)} KB`);
