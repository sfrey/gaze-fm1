#!/usr/bin/env python3
"""Build the complete static GitHub Pages site in site/:
- index.html (Interactive GAZE-1 Studio + nav links to Manual, Cheat Sheet, Download)
- style.css, app.js, gaze-fm1.wasm, gaze-fm1.fwsc
- download.html (Dedicated firmware download + SHA-256 + USB flashing guide)
- manual.html (Rendered User Manual from docs/MANUAL.md)
- cheatsheet.html (1-Page Printable Hardware & Keyboard Cheat Sheet from docs/CHEATSHEET.md)
"""
import hashlib
import html
import re
import shutil
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
WEB = ROOT / "web"
DOCS = ROOT / "docs"
SITE = ROOT / "site"

DOC_CSS = """
:root { color-scheme: dark; }
* { box-sizing: border-box; }
body {
  margin: 0; background: radial-gradient(circle at top, #281321 0%, #12090e 65%);
  color: #f6eae4; font-family: system-ui, -apple-system, Segoe UI, Roboto, sans-serif;
  line-height: 1.6;
}
header {
  position: sticky; top: 0; z-index: 10; backdrop-filter: blur(12px);
  background: rgba(18, 9, 14, 0.88); border-bottom: 1px solid rgba(255, 118, 168, 0.2);
}
.bar {
  max-width: 960px; margin: 0 auto; padding: 12px 20px;
  display: flex; flex-wrap: wrap; align-items: center; justify-content: space-between; gap: 12px;
}
.brand { font-weight: 800; letter-spacing: 0.08em; color: #ff8fb8; text-decoration: none; }
nav { display: flex; flex-wrap: wrap; gap: 14px; font-size: 14px; }
nav a { color: #d9c6cf; text-decoration: none; padding: 4px 8px; border-radius: 6px; }
nav a:hover, nav a.active { color: #fff; background: rgba(255, 118, 168, 0.16); }
main { max-width: 960px; margin: 28px auto 64px; padding: 0 20px; }
h1 { font-size: 28px; margin: 0 0 12px; color: #fff; }
h2 { font-size: 20px; margin: 28px 0 10px; color: #ff9ec2; border-bottom: 1px solid rgba(255,255,255,0.1); padding-bottom: 6px; }
h3 { font-size: 16px; margin: 18px 0 8px; color: #f5b982; }
p, li { color: #dfd0d7; font-size: 15px; }
ul, ol { padding-left: 22px; }
li { margin: 5px 0; }
code {
  background: rgba(255,255,255,0.08); color: #ffd4e5; padding: 1px 5px;
  border-radius: 4px; font-family: ui-monospace, SFMono-Regular, Menlo, monospace; font-size: 0.9em;
}
pre {
  background: rgba(10, 5, 8, 0.85); border: 1px solid rgba(255,255,255,0.12);
  border-radius: 10px; padding: 14px; overflow-x: auto;
}
pre code { background: none; padding: 0; }
table { width: 100%; border-collapse: collapse; margin: 14px 0 22px; font-size: 13.5px; }
th, td {
  text-align: left; padding: 8px 10px; border: 1px solid rgba(255,255,255,0.12);
  vertical-align: top;
}
th { background: rgba(255, 86, 148, 0.14); color: #ffd4e5; font-weight: 700; }
tr:nth-child(even) td { background: rgba(255,255,255,0.02); }
.card {
  background: rgba(24, 14, 20, 0.92); border: 1px solid rgba(255, 118, 168, 0.28);
  border-radius: 14px; padding: 24px; max-width: 600px;
}
.dl-btn {
  display: inline-block; margin-top: 14px; padding: 12px 22px; border-radius: 10px;
  background: linear-gradient(135deg, #ff4b8b, #f59445); color: #160910;
  font-weight: 700; text-decoration: none;
}
.meta {
  display: grid; grid-template-columns: auto 1fr; gap: 6px 14px; margin: 14px 0;
  font-family: ui-monospace, SFMono-Regular, Menlo, monospace; font-size: 13px;
}
.meta .k { color: #9c8892; }
@media print {
  body { background: #fff; color: #111; }
  header { display: none; }
  h1, h2, h3, p, li, th, td, code { color: #111 !important; border-color: #bbb !important; background: transparent !important; }
  th { background: #eee !important; }
}
"""

def md_inline(text: str) -> str:
    s = html.escape(text)
    s = re.sub(r"`([^`]+)`", r"<code>\1</code>", s)
    s = re.sub(r"\*\*([^*]+)\*\*", r"<strong>\1</strong>", s)
    s = re.sub(r"\*([^*]+)\*", r"<em>\1</em>", s)
    s = re.sub(r"\[([^\]]+)\]\(([^)]+)\)", r'<a href="\2" style="color:#ff8fb8;">\1</a>', s)
    return s

def md_to_html(md: str) -> str:
    lines = md.splitlines()
    out = []
    i = 0
    in_ul = False
    in_ol = False
    in_code = False
    def close_lists():
        nonlocal in_ul, in_ol
        if in_ul: out.append("</ul>"); in_ul = False
        if in_ol: out.append("</ol>"); in_ol = False
    while i < len(lines):
        line = lines[i]
        if line.startswith("```"):
            close_lists()
            if not in_code:
                out.append("<pre><code>")
                in_code = True
            else:
                out.append("</code></pre>")
                in_code = False
            i += 1
            continue
        if in_code:
            out.append(html.escape(line))
            i += 1
            continue
        st = line.strip()
        if not st or st == "---":
            close_lists()
            if st == "---":
                out.append('<hr style="border:0;border-top:1px solid rgba(255,255,255,0.1);margin:24px 0;" />')
            i += 1
            continue
        # Table
        if st.startswith("|") and i + 1 < len(lines) and re.match(r"^\|[\s\-:|]+\|$", lines[i + 1].strip()):
            close_lists()
            headers = [c.strip() for c in st.strip("|").split("|")]
            out.append("<table><thead><tr>" + "".join(f"<th>{md_inline(h)}</th>" for h in headers) + "</tr></thead><tbody>")
            i += 2
            while i < len(lines) and lines[i].strip().startswith("|"):
                cols = [c.strip() for c in lines[i].strip().strip("|").split("|")]
                out.append("<tr>" + "".join(f"<td>{md_inline(c)}</td>" for c in cols) + "</tr>")
                i += 1
            out.append("</tbody></table>")
            continue
        if st.startswith("### "):
            close_lists(); out.append(f"<h3>{md_inline(st[4:])}</h3>"); i += 1; continue
        if st.startswith("## "):
            close_lists(); out.append(f"<h2>{md_inline(st[3:])}</h2>"); i += 1; continue
        if st.startswith("# "):
            close_lists(); out.append(f"<h1>{md_inline(st[2:])}</h1>"); i += 1; continue
        if st.startswith("- "):
            if in_ol: out.append("</ol>"); in_ol = False
            if not in_ul: out.append("<ul>"); in_ul = True
            out.append(f"<li>{md_inline(st[2:])}</li>"); i += 1; continue
        m_ol = re.match(r"^\d+\.\s+(.*)$", st)
        if m_ol:
            if in_ul: out.append("</ul>"); in_ul = False
            if not in_ol: out.append("<ol>"); in_ol = True
            out.append(f"<li>{md_inline(m_ol.group(1))}</li>"); i += 1; continue
        close_lists()
        out.append(f"<p>{md_inline(st)}</p>")
        i += 1
    close_lists()
    return "\n".join(out)

def page_shell(title: str, active: str, body: str) -> str:
    def cls(name: str) -> str:
        return ' class="active"' if active == name else ""
    return f"""<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8" />
<meta name="viewport" content="width=device-width,initial-scale=1" />
<title>{html.escape(title)} — GAZE-1 v0.95 beta</title>
<style>{DOC_CSS}</style>
</head>
<body>
<header><div class="bar">
  <a class="brand" href="index.html">GAZE-1 v0.95 beta · FM-1_960</a>
  <nav>
    <a href="index.html"{cls("home")}>Studio &amp; Emulator</a>
    <a href="download.html"{cls("download")}>Download .fwsc</a>
    <a href="manual.html"{cls("manual")}>User Manual</a>
    <a href="cheatsheet.html"{cls("cheatsheet")}>Cheat Sheet</a>
  </nav>
</div></header>
<main>{body}</main>
</body>
</html>
"""

def main():
    if SITE.exists():
        shutil.rmtree(SITE)
    SITE.mkdir(parents=True)

    # Copy core web studio + WASM + flashable firmware + PWA manifest, SW & icons
    for fn in ("style.css", "app.js", "gaze-fm1.wasm", "gaze-fm1.fwsc", "manifest.webmanifest", "sw.js"):
        shutil.copy2(WEB / fn, SITE / fn)
    if (WEB / "icons").is_dir():
        shutil.copytree(WEB / "icons", SITE / "icons")

    # Inject site navigation links into index.html (wire prominent doc buttons directly to full pages)
    idx = (WEB / "index.html").read_text(encoding="utf-8")
    idx = idx.replace(
        '<a href="#install">Flash Hardware</a>',
        '<a href="download.html">Download</a>'
    )
    idx = idx.replace(
        '<button type="button" class="btn-doc" id="btn-open-manual">Full Manual</button>',
        '<a class="btn-doc" id="btn-open-manual" href="manual.html">Full Manual</a>'
    )
    idx = idx.replace(
        '<button type="button" class="btn-doc" id="btn-open-cheatsheet">Cheat Sheet</button>',
        '<a class="btn-doc" id="btn-open-cheatsheet" href="cheatsheet.html">Cheat Sheet</a>'
    )
    idx = idx.replace(
        '<button type="button" class="btn-doc" id="btn-open-manual-foot">Full User Manual</button>',
        '<a class="btn-doc" id="btn-open-manual-foot" href="manual.html">Full User Manual</a>'
    )
    idx = idx.replace(
        '<button type="button" class="btn-doc" id="btn-open-cheatsheet-foot">Full 1-Page Cheat Sheet</button>',
        '<a class="btn-doc" id="btn-open-cheatsheet-foot" href="cheatsheet.html">Full 1-Page Cheat Sheet</a>'
    )
    manual_md = (DOCS / "MANUAL.md").read_text(encoding="utf-8")
    cheat_md = (DOCS / "CHEATSHEET.md").read_text(encoding="utf-8")
    idx = idx.replace("<!-- FULL_MANUAL_BODY -->", md_to_html(manual_md))
    idx = idx.replace("<!-- FULL_CHEATSHEET_BODY -->", md_to_html(cheat_md))
    (SITE / "index.html").write_text(idx, encoding="utf-8")

    # Render Manual and Cheat Sheet
    (SITE / "manual.html").write_text(page_shell("User Manual", "manual", md_to_html(manual_md)), encoding="utf-8")
    (SITE / "cheatsheet.html").write_text(page_shell("1-Page Cheat Sheet", "cheatsheet", md_to_html(cheat_md)), encoding="utf-8")

    # Build dedicated Firmware Download page
    fw_bytes = (WEB / "gaze-fm1.fwsc").read_bytes()
    sha = hashlib.sha256(fw_bytes).hexdigest()
    dl_body = f"""
    <h1>Download GAZE-1 v0.95 beta Firmware</h1>
    <div class="card">
      <p>Flashable M-VAVE FM-1 firmware package (<code>FM-1_960</code>) with whole-song shoegaze forms (intro, verses, choruses, bridge, a bigger last chorus, outro), melodies written as motif, answer and cadence, a drummer with 8 grooves and 4 fill modes, full FM-1 Live support (Screen Reader, Big Screen Mirror, Key Lights &amp; Remote Panel, PANEL OUT), 6 distinct guitar models, 4 vintage bass flavors, 8-slot Sequence Song Composer, and streamlined 4-page FX + <code>BAND</code> &amp; <code>PADS</code> controls.</p>
      <div class="meta">
        <span class="k">File</span><span>gaze-fm1-0.95-beta.fwsc</span>
        <span class="k">Size</span><span>{len(fw_bytes):,} bytes ({len(fw_bytes)/1024:.1f} KB)</span>
        <span class="k">SHA-256</span><span style="word-break:break-all;">{sha}</span>
      </div>
      <a class="dl-btn" href="gaze-fm1.fwsc" download="gaze-fm1-0.95-beta.fwsc">Download gaze-fm1-0.95-beta.fwsc</a>
    </div>
    <h2>Flashing Instructions</h2>
    <ol>
      <li>Back up your M-VAVE FM-1 factory flash first (e.g. with <code>MvaveFM1Unbricker</code>).</li>
      <li>Connect your FM-1 over USB and run <code>python3 tools/fm1_install.py gaze-fm1.fwsc</code> (or flash via Chrome/Edge on the FM-1 Firmware Hub).</li>
      <li>See the <a href="manual.html" style="color:#ff8fb8;">User Manual</a> and <a href="cheatsheet.html" style="color:#ff8fb8;">1-Page Cheat Sheet</a> for controls.</li>
    </ol>
    """
    (SITE / "download.html").write_text(page_shell("Firmware Download", "download", dl_body), encoding="utf-8")
    words_src = WEB / "words"
    if words_src.is_dir():
        words_dst = SITE / "words"
        words_dst.mkdir(parents=True, exist_ok=True)
        for wf in words_src.glob("*.json"):
            shutil.copy2(wf, words_dst / wf.name)
    print(f"Built GitHub Pages site in {SITE} ({len(list(SITE.iterdir()))} files)")

if __name__ == "__main__":
    main()
