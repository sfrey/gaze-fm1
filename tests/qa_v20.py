#!/usr/bin/env python3
"""Playwright Chromium QA for GAZE-1 v2.0 (HTTP AudioWorklet + standalone file://)."""
import http.server, socketserver, threading, time
from pathlib import Path
from playwright.sync_api import sync_playwright

ROOT = Path("/home/antigravity/gaze-fm1")
STANDALONE = Path("/home/antigravity/.gemini/jetski/brain/v1/default/jetski_remote_agents_3p_devbox/528e1493-74d6-4aff-9827-0be3870f1fec/gaze-fm1-home.html")
OUT = ROOT / "build" / "audit"
OUT.mkdir(parents=True, exist_ok=True)


class QuietHandler(http.server.SimpleHTTPRequestHandler):
    def __init__(self, *a, **kw):
        super().__init__(*a, directory=str(ROOT / "web"), **kw)
    def log_message(self, *a):
        pass


def start_server():
    httpd = socketserver.TCPServer(("127.0.0.1", 0), QuietHandler)
    port = httpd.server_address[1]
    t = threading.Thread(target=httpd.serve_forever, daemon=True)
    t.start()
    return httpd, port


def test_page(page, url, label, take_shots=False):
    errs = []
    page.on("pageerror", lambda e: errs.append(f"pageerror: {e}"))
    page.on("console", lambda m: errs.append(f"console.{m.type}: {m.text}") if m.type == "error" else None)

    page.goto(url, wait_until="domcontentloaded")
    page.wait_for_selector("#fm1-lcd")
    time.sleep(0.5)

    # Start song
    page.click("#btn-start-song")
    time.sleep(0.6)
    status = page.text_content("#audio-status") or ""

    # Test Live Chord Pads + Key Selector
    page.select_option("#sel-root-key", "7")  # G
    time.sleep(0.15)
    pad0_txt = page.text_content("#chord-pads .pad-btn[data-pad='0'] strong")
    assert pad0_txt == "Gadd9", f"Expected Gadd9, got {pad0_txt}"
    page.dispatch_event("#chord-pads .pad-btn[data-pad='2']", "pointerdown", {"pointerId": 1, "buttons": 1})
    time.sleep(0.15)
    page.dispatch_event("#chord-pads .pad-btn[data-pad='2']", "pointerup", {"pointerId": 1, "buttons": 0})

    # Test Live Rig Scenes
    page.click("#scene-chips .chip[data-scene='2']")  # Wall!
    time.sleep(0.2)
    scene_txt = page.text_content("#scene-badge")
    assert scene_txt == "WALL!", f"Expected WALL!, got {scene_txt}"
    page.click("#scene-chips .chip[data-scene='0']")  # Auto Form

    # Test Click-Free Pedalboard Bypass Stomps
    page.click("#stomp-chips .stomp[data-byp='1']")  # Toggle Fuzz OFF
    time.sleep(0.2)
    pb_txt = page.text_content("#pb-status")
    assert "6 / 7" in pb_txt, f"Expected 6 / 7, got {pb_txt}"
    page.click("#stomp-chips .stomp[data-byp='1']")  # Toggle Fuzz back ON
    time.sleep(0.15)

    # Test Live Mix Slider
    page.eval_on_selector(".pb-sl[data-pid='4']", "el => { el.value = '88'; el.dispatchEvent(new Event('input')); }")
    time.sleep(0.15)
    assert page.text_content("#lbl-p-4") == "88%", "Hall slider label did not update"

    # Test Lead Voice & Pitch Register chips
    page.click("#lead-voice-chips .chip[data-lv='5']")  # Bowed Cello
    page.click("#lead-oct-chips .chip[data-lo='0']")    # Low -1
    time.sleep(0.2)
    lv_txt = page.text_content("#rig-lead-val")
    assert "DUSK VOX" in lv_txt and "LOW -1" in lv_txt, f"Expected DUSK VOX · LOW -1, got {lv_txt}"

    # Test Preset Song + Generate New Song
    page.click("#song-chips .chip[data-song='4']")  # P5 Soulhaze Sky
    time.sleep(0.2)
    page.click("#btn-mutate")
    time.sleep(0.2)

    # Test Shareable Rig Link
    page.click("#btn-share-rig")
    time.sleep(0.2)
    assert "#r=" in page.url, f"Expected #r= in URL, got {page.url}"

    if take_shots:
        page.set_viewport_size({"width": 1280, "height": 900})
        page.locator("#emulator").scroll_into_view_if_needed()
        time.sleep(0.25)
        page.screenshot(path=str(OUT / "qa_v20_desktop_top.png"))
        page.locator(".pads-scenes-deck").scroll_into_view_if_needed()
        time.sleep(0.25)
        page.screenshot(path=str(OUT / "qa_v20_desktop_workbench.png"))

        page.set_viewport_size({"width": 412, "height": 915})
        page.locator(".pads-scenes-deck").scroll_into_view_if_needed()
        time.sleep(0.25)
        page.screenshot(path=str(OUT / "qa_v20_mobile.png"))

    print(f"[{label}] status='{status}' pad0='{pad0_txt}' scene='{scene_txt}' pb='{pb_txt}' errs={len(errs)}")
    for e in errs:
        print("  ERR:", e)
    assert len(errs) == 0, f"{label} had {len(errs)} errors"


def main():
    httpd, port = start_server()
    try:
        with sync_playwright() as p:
            browser = p.chromium.launch(headless=True, args=["--autoplay-policy=no-user-gesture-required"])
            ctx = browser.new_context(viewport={"width": 1280, "height": 900})
            page = ctx.new_page()
            test_page(page, f"http://127.0.0.1:{port}/index.html", "HTTP-Worklet", take_shots=True)
            page2 = ctx.new_page()
            test_page(page2, f"file://{STANDALONE}", "Standalone-file://", take_shots=False)
            browser.close()
    finally:
        httpd.shutdown()


if __name__ == "__main__":
    main()
