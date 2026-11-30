#!/usr/bin/env python3
"""Bundle GAZE-1 home page, CSS, JS, 82KB C-compiled WASM emulator, and 598KB .fwsc
firmware package into a single self-contained HTML file."""
import base64
import gzip
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
WEB = ROOT / "web"
DOCS = ROOT / "docs"

sys.path.insert(0, str(WEB))
from build_site import md_to_html

html_tpl = (WEB / "index.html").read_text(encoding="utf-8")
manual_html = md_to_html((DOCS / "MANUAL.md").read_text(encoding="utf-8"))
cheat_html = md_to_html((DOCS / "CHEATSHEET.md").read_text(encoding="utf-8"))
html_tpl = html_tpl.replace("<!-- FULL_MANUAL_BODY -->", manual_html)
html_tpl = html_tpl.replace("<!-- FULL_CHEATSHEET_BODY -->", cheat_html)
css = (WEB / "style.css").read_text(encoding="utf-8")
js = (WEB / "app.js").read_text(encoding="utf-8")
wasm_gz_b64 = base64.b64encode(gzip.compress((WEB / "gaze-fm1.wasm").read_bytes(), compresslevel=9)).decode("ascii")
fwsc_gz_b64 = base64.b64encode(gzip.compress((ROOT / "build" / "gaze-fm1.fwsc").read_bytes(), compresslevel=9)).decode("ascii")

def trim_for_preview(h: str, c: str, j: str):
    # Drop static #styles editorial cards (zero JS references); keep #signal & #install intact
    s0 = h.find('<section id="styles"')
    s1 = h.find('<section id="signal"')
    if s0 != -1 and s1 != -1 and s1 > s0:
        h = h[:s0] + h[s1:]
    # Strip CSS comments and leading whitespace while preserving normal newlines (never mangle calc())
    c = re.sub(r"/\*.*?\*/", "", c, flags=re.S)
    c = "\n".join(ln.strip() for ln in c.splitlines() if ln.strip())
    # Strip full-line // comments and leading whitespace in JS
    j = "\n".join(ln.strip() for ln in j.splitlines() if ln.strip() and not ln.strip().startswith("//"))
    return h, c, j

def make_plain(include_fwsc: bool, preview: bool = False) -> str:
    h0, c0, j0 = trim_for_preview(html_tpl, css, js) if preview else (html_tpl, css, js)
    h = h0.replace('<link rel="manifest" href="manifest.webmanifest" />\n', '')
    h = h.replace('<link rel="apple-touch-icon" href="icons/apple-touch-icon.png" />\n', '')
    h = h.replace('<link rel="stylesheet" href="style.css" />', f"<style>\n{c0}\n</style>")
    fw = f'window.GAZE_FWSC_GZ_B64="{fwsc_gz_b64}";' if include_fwsc else ""
    payload = f'<script>window.GAZE_WASM_GZ_B64="{wasm_gz_b64}";{fw}</script>\n<script>\n{j0}\n</script>'
    return h.replace('<script src="app.js"></script>', payload)

# Full portable standalone file (includes embedded .fwsc firmware download)
full_out = WEB / "gaze-fm1-standalone.html"
full_html = make_plain(include_fwsc=True, preview=False)
full_out.write_text(full_html, encoding="utf-8")
print(f"Wrote {full_out} ({len(full_html):,} bytes)")

# Clean plain-inline preview artifact (~205 KB, unmangled multi-line CSS/JS, omits .fwsc)
if len(sys.argv) > 1:
    art_out = Path(sys.argv[1])
    art_out.parent.mkdir(parents=True, exist_ok=True)
    art_html = make_plain(include_fwsc=False, preview=True)
    art_out.write_text(art_html, encoding="utf-8")
    print(f"Wrote {art_out} ({len(art_html):,} bytes)")
