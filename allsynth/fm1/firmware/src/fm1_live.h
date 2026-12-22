/* SPDX-License-Identifier: GPL-3.0-only */
/* FM-1 Live Companion App Protocol Suite (as in GAZE-1, sfrey/gaze-fm1):
 *   1) Screen Reader (fm1-reader v1, F0 7D 53 52 ...) — Charles Vestal
 *   2) Big Screen Mirror (F0 7D 46 53 00/01 ...)      — Patrick F. Kellogg (MIT)
 *   3) Key Lights & Remote Panel (F0 7D 46 53 04/05/06/07) — Patrick F. Kellogg (MIT)
 *   4) PANEL OUT (F0 7D 50 4F 01/02/03/10/11 ...)     — PolarPatch (CC0/MIT)
 *
 * Pure integer C, completely silent until an app sends HELLO, non-blocking USB TX. */
#pragma once
#include <stdint.h>
#include "app_words_url.h"

#define FM1_LIVE_FW_STR APP_NAME " " APP_VER

#if !defined(DINGHY_WASM) && !defined(DINGHY_HOST)

/* ---- Shared state across all FM-1 Live protocols ---- */
typedef struct {
    /* Big Screen + Key Lights + Remote Panel (F0 7D 46 53) */
    uint8_t  bs_active;
    uint32_t bs_last_ms;
    uint8_t  bs_want_full;
    uint32_t kl_last_ms;
    uint32_t kl_lit_k, kl_glow_k;
    uint16_t kl_lit_b, kl_glow_b;
    uint8_t  kl_sent_once;
    /* Remote panel inputs (app -> FM-1) */
    int8_t   rem_enc[7];
    uint16_t rem_btns;
    uint16_t rem_btns_prev;
    uint32_t rem_keys;
    uint8_t  rem_master_on;
    uint16_t rem_master_val; /* 0..1023 */

    /* PANEL OUT (F0 7D 50 4F) */
    uint8_t  po_active;
    uint32_t po_last_ms;
    uint8_t  po_want_hello;
    uint8_t  po_want_state;
    uint16_t po_last_btns;
    uint32_t po_last_keys;
    int8_t   po_last_oct;
    int16_t  po_enc_acc[7]; /* 0..3 KNOB1..4, 4 SEL, 5 ALGO, 6 PRESETS */
    uint32_t po_knob_ms;
    uint8_t  po_last_master7;
    uint8_t  po_want_master;

    /* Screen Reader (F0 7D 53 52) */
    uint8_t  sr_active;
    uint32_t sr_last_ms;
    uint8_t  sr_want_hello;
    uint8_t  sr_want_where;
    uint8_t  sr_knob_pend;
    uint32_t sr_knob_change_ms;
    uint32_t sr_knob_first_ms;
    char     sr_knob_text[48];
} fm1_live_t;

static fm1_live_t g_live;

/* Forward declarations provided by usb.c & platform.c */
static int usb_sysex_try_send(const uint8_t *p, uint32_t n);

/* ---- Incoming SysEx dispatcher (called from ota_take() before M-UPGRADE) ---- */
static void fm1_live_rx(const uint8_t *p, uint32_t n)
{
    uint32_t now = fm1_ms;
    if (n < 4u || p[0] != 0x7Du) return;

    /* 1) Big Screen & Remote Panel: 7D 'F' 'S' <cmd> ... */
    if (p[1] == 0x46u && p[2] == 0x53u) {
        uint8_t cmd = p[3];
        if (cmd == 0x00u || cmd == 0x01u) {
            if (!g_live.bs_active || cmd == 0x01u) {
                g_live.bs_want_full = 1u;
                g_live.kl_sent_once = 0u;
            }
            g_live.bs_active = 1u;
            g_live.bs_last_ms = now;
        } else if (cmd == 0x04u && n >= 6u) {
            uint8_t enc = p[4];
            uint8_t raw = p[5] & 0x7Fu;
            if (enc < 7u && raw != 0u && raw != 64u) {
                int32_t d = (raw < 64u) ? (int32_t)raw : (int32_t)raw - 128;
                int32_t acc = (int32_t)g_live.rem_enc[enc] + d;
                if (acc > 63) acc = 63;
                if (acc < -63) acc = -63;
                g_live.rem_enc[enc] = (int8_t)acc;
            }
        } else if (cmd == 0x06u && n >= 6u) {
            uint16_t v = (uint16_t)((p[4] & 0x7Fu) | ((uint16_t)(p[5] & 0x7Fu) << 7));
            if (v > 1023u) v = 1023u;
            g_live.rem_master_val = v;
            g_live.rem_master_on = 1u;
        } else if (cmd == 0x07u && n >= 6u) {
            uint8_t id = p[4] & 0x7Fu;
            uint8_t down = p[5] ? 1u : 0u;
            if (id < 14u) {
                if (down) g_live.rem_btns |= (uint16_t)(1u << id);
                else      g_live.rem_btns &= (uint16_t)~(1u << id);
            } else if (id < 41u) {
                uint32_t k = (uint32_t)(id - 14u);
                if (down) g_live.rem_keys |= (1u << k);
                else      g_live.rem_keys &= ~(1u << k);
            }
        }
        return;
    }

    /* 2) PANEL OUT: 7D 'P' 'O' <cmd> ... */
    if (p[1] == 0x50u && p[2] == 0x4Fu) {
        uint8_t cmd = p[3];
        if (cmd == 1u) {
            g_live.po_active = 1u;
            g_live.po_last_ms = now;
            g_live.po_want_hello = 1u;
            g_live.po_want_state = 1u;
            g_live.po_want_master = 1u;
        } else if (cmd == 2u) {
            g_live.po_active = 0u;
        } else if (cmd == 3u && g_live.po_active) {
            g_live.po_last_ms = now;
            g_live.po_want_state = 1u;
        }
        return;
    }

    /* 3) Screen Reader (fm1-reader): 7D 'S' 'R' <cmd> ... */
    if (p[1] == 0x53u && p[2] == 0x52u) {
        uint8_t cmd = p[3];
        if (cmd == 1u) {
            uint8_t was = g_live.sr_active;
            g_live.sr_active = 1u;
            g_live.sr_last_ms = now;
            g_live.sr_want_hello = 1u;
            if (!was) g_live.sr_want_where = 1u;
        } else if (cmd == 2u) {
            g_live.sr_active = 0u;
            g_live.sr_knob_pend = 0u;
        } else if (cmd == 3u && g_live.sr_active) {
            g_live.sr_last_ms = now;
            g_live.sr_want_where = 1u;
        }
        return;
    }
}

/* ---- Big Screen RLE row sender (called from lcd_blit / lcd_fill) ---- */
static void fm1_live_mirror_row(uint32_t x, uint32_t y, uint32_t w, const uint16_t *px_be, int is_solid, uint16_t solid_rgb565)
{
    static uint8_t pkt[256];
    uint32_t col = 0u;
    if (!g_live.bs_active || y >= 240u || x >= 240u || !w) return;
    if (x + w > 240u) w = 240u - x;

    while (col < w) {
        uint32_t start_x = x + col;
        uint32_t pos = 0u;
        pkt[pos++] = 0xF0u;
        pkt[pos++] = 0x7Du;
        pkt[pos++] = 0x46u;
        pkt[pos++] = 0x53u;
        pkt[pos++] = 0x01u;
        pkt[pos++] = (uint8_t)(y & 0x7Fu);
        pkt[pos++] = (uint8_t)((y >> 7) & 0x7Fu);
        pkt[pos++] = (uint8_t)(start_x & 0x7Fu);
        pkt[pos++] = (uint8_t)((start_x >> 7) & 0x7Fu);

        while (col < w && pos + 5u < sizeof pkt) {
            uint16_t c;
            uint32_t run = 1u;
            if (is_solid) {
                c = solid_rgb565;
                run = w - col;
                if (run > 127u) run = 127u;
            } else {
                uint16_t raw = px_be[col];
                c = (uint16_t)((raw >> 8) | (raw << 8));
                while (col + run < w && run < 127u && px_be[col + run] == raw)
                    run++;
            }
            pkt[pos++] = (uint8_t)run;
            pkt[pos++] = (uint8_t)(c & 0x7Fu);
            pkt[pos++] = (uint8_t)((c >> 7) & 0x7Fu);
            pkt[pos++] = (uint8_t)((c >> 14) & 0x03u);
            col += run;
        }
        pkt[pos++] = 0xF7u;
        {
            uint32_t t0 = fm1_ms;
            while (!usb_sysex_try_send(pkt, pos)) {
                fm1_wdt_feed();
                if ((uint32_t)(fm1_ms - t0) >= 6u) return;
            }
        }
    }
}

static void fm1_live_mirror_blit(uint32_t x, uint32_t y, uint32_t w, uint32_t h, const uint16_t *px_be)
{
    uint32_t r;
    if (!g_live.bs_active) return;
    for (r = 0u; r < h; r++)
        fm1_live_mirror_row(x, y + r, w, px_be + r * w, 0, 0u);
}

static void fm1_live_mirror_fill(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint16_t rgb565)
{
    uint32_t r;
    if (!g_live.bs_active) return;
    for (r = 0u; r < h; r++)
        fm1_live_mirror_row(x, y + r, w, 0, 1, rgb565);
}

/* ---- Screen Reader SAY helper ---- */
static void fm1_live_sr_say(uint8_t flags, const char *text)
{
    static uint8_t pkt[248];
    uint32_t pos = 0u, i = 0u;
    if (!g_live.sr_active || !text || !text[0]) return;
    pkt[pos++] = 0xF0u;
    pkt[pos++] = 0x7Du;
    pkt[pos++] = 0x53u;
    pkt[pos++] = 0x52u;
    pkt[pos++] = 16u; /* SAY */
    pkt[pos++] = flags & 0x7Fu;
    while (text[i] && pos < 246u) {
        uint8_t ch = (uint8_t)text[i++];
        if (ch >= 0x20u && ch < 0x7Fu) pkt[pos++] = ch;
    }
    pkt[pos++] = 0xF7u;
    (void)usb_sysex_try_send(pkt, pos);
}

static void fm1_live_sr_knob(const char *label, const char *val, uint32_t now_ms)
{
    uint32_t i = 0u, j = 0u;
    if (!g_live.sr_active) return;
    while (label && label[j] && i + 2u < sizeof g_live.sr_knob_text)
        g_live.sr_knob_text[i++] = label[j++];
    if (val && val[0] && i + 2u < sizeof g_live.sr_knob_text) {
        g_live.sr_knob_text[i++] = ' ';
        j = 0u;
        while (val[j] && i + 1u < sizeof g_live.sr_knob_text)
            g_live.sr_knob_text[i++] = val[j++];
    }
    g_live.sr_knob_text[i] = 0;
    if (!g_live.sr_knob_pend) g_live.sr_knob_first_ms = now_ms;
    g_live.sr_knob_change_ms = now_ms;
    g_live.sr_knob_pend = 1u;
}

/* ---- PANEL OUT knob accumulation ---- */
static void fm1_live_po_knob(uint8_t po_id, int32_t delta)
{
    if (!g_live.po_active || po_id >= 7u || !delta) return;
    g_live.po_enc_acc[po_id] = (int16_t)(g_live.po_enc_acc[po_id] + delta);
}

/* ---- Remote panel accessors for the app step (sf_app_step) ---- */
static int32_t fm1_live_take_enc(uint8_t enc)
{
    int32_t d;
    if (enc >= 7u) return 0;
    d = g_live.rem_enc[enc];
    g_live.rem_enc[enc] = 0;
    return d;
}

static uint16_t fm1_live_take_btn_edges(uint16_t *rel_out)
{
    uint16_t cur = g_live.rem_btns;
    uint16_t prev = g_live.rem_btns_prev;
    g_live.rem_btns_prev = cur;
    if (rel_out) *rel_out = (uint16_t)(prev & ~cur);
    return (uint16_t)(cur & ~prev);
}

/* ---- Periodic tick (called every main-loop iteration) ---- */
static void fm1_live_tick(uint32_t now_ms, uint16_t phys_btns, uint32_t phys_keys, int8_t oct,
                          uint8_t master7, uint32_t lit_k, uint32_t glow_k, uint16_t lit_b, uint16_t glow_b,
                          uint8_t *want_full_screen, uint8_t *want_sr_where)
{
    /* 1) Timeouts */
    if (g_live.bs_active && (uint32_t)(now_ms - g_live.bs_last_ms) >= 3000u) {
        g_live.bs_active = 0u;
        g_live.rem_btns = 0u;
        g_live.rem_keys = 0u;
        g_live.rem_master_on = 0u;
    }
    if (g_live.po_active && (uint32_t)(now_ms - g_live.po_last_ms) >= 5000u)
        g_live.po_active = 0u;
    if (g_live.sr_active && (uint32_t)(now_ms - g_live.sr_last_ms) >= 5000u) {
        g_live.sr_active = 0u;
        g_live.sr_knob_pend = 0u;
    }

    /* 2) Big Screen full-redraw trigger + Key Lights (05) */
    if (g_live.bs_want_full) {
        g_live.bs_want_full = 0u;
        if (want_full_screen) *want_full_screen = 1u;
    }
    if (g_live.bs_active) {
        int changed = !g_live.kl_sent_once || lit_k != g_live.kl_lit_k || glow_k != g_live.kl_glow_k ||
                      lit_b != g_live.kl_lit_b || glow_b != g_live.kl_glow_b;
        uint32_t dt = (uint32_t)(now_ms - g_live.kl_last_ms);
        if ((changed && dt >= 20u) || dt >= 1000u) {
            uint8_t pkt[18];
            pkt[0] = 0xF0u; pkt[1] = 0x7Du; pkt[2] = 0x46u; pkt[3] = 0x53u; pkt[4] = 0x05u;
            pkt[5]  = (uint8_t)(lit_k & 0x7Fu);
            pkt[6]  = (uint8_t)((lit_k >> 7) & 0x7Fu);
            pkt[7]  = (uint8_t)((lit_k >> 14) & 0x7Fu);
            pkt[8]  = (uint8_t)((lit_k >> 21) & 0x3Fu);
            pkt[9]  = (uint8_t)(lit_b & 0x7Fu);
            pkt[10] = (uint8_t)((lit_b >> 7) & 0x7Fu);
            pkt[11] = (uint8_t)(glow_k & 0x7Fu);
            pkt[12] = (uint8_t)((glow_k >> 7) & 0x7Fu);
            pkt[13] = (uint8_t)((glow_k >> 14) & 0x7Fu);
            pkt[14] = (uint8_t)((glow_k >> 21) & 0x3Fu);
            pkt[15] = (uint8_t)(glow_b & 0x7Fu);
            pkt[16] = (uint8_t)((glow_b >> 7) & 0x7Fu);
            pkt[17] = 0xF7u;
            if (usb_sysex_try_send(pkt, 18u)) {
                g_live.kl_lit_k = lit_k; g_live.kl_glow_k = glow_k;
                g_live.kl_lit_b = lit_b; g_live.kl_glow_b = glow_b;
                g_live.kl_last_ms = now_ms;
                g_live.kl_sent_once = 1u;
            }
        }
    }

    /* 3) PANEL OUT (F0 7D 50 4F) */
    if (g_live.po_active) {
        if (g_live.po_want_hello) {
            uint8_t pkt[40];
            uint32_t pos = 0u, i = 0u;
            int32_t k0 = 53 + 12 * (int32_t)oct;
            if (k0 < 0) k0 = 0;
            if (k0 > 127) k0 = 127;
            pkt[pos++] = 0xF0u; pkt[pos++] = 0x7Du; pkt[pos++] = 0x50u; pkt[pos++] = 0x4Fu;
            pkt[pos++] = 1u; /* HELLO */
            pkt[pos++] = 1u; /* ver 1 */
            pkt[pos++] = (uint8_t)k0;
            pkt[pos++] = (uint8_t)((int32_t)oct + 64);
            pkt[pos++] = 27u; /* keys */
            pkt[pos++] = 14u; /* buttons */
            while (FM1_LIVE_FW_STR[i] && pos + 1u < sizeof pkt)
                pkt[pos++] = (uint8_t)FM1_LIVE_FW_STR[i++];
            pkt[pos++] = 0xF7u;
            if (usb_sysex_try_send(pkt, pos))
                g_live.po_want_hello = 0u;
        }
        if (g_live.po_want_state || phys_btns != g_live.po_last_btns ||
            phys_keys != g_live.po_last_keys || oct != g_live.po_last_oct) {
            uint8_t pkt[13];
            pkt[0] = 0xF0u; pkt[1] = 0x7Du; pkt[2] = 0x50u; pkt[3] = 0x4Fu; pkt[4] = 16u; /* STATE */
            pkt[5] = (uint8_t)(phys_btns & 0x7Fu);
            pkt[6] = (uint8_t)((phys_btns >> 7) & 0x7Fu);
            pkt[7] = (uint8_t)(phys_keys & 0x7Fu);
            pkt[8] = (uint8_t)((phys_keys >> 7) & 0x7Fu);
            pkt[9] = (uint8_t)((phys_keys >> 14) & 0x7Fu);
            pkt[10] = (uint8_t)((phys_keys >> 21) & 0x3Fu);
            pkt[11] = (uint8_t)((int32_t)oct + 64);
            pkt[12] = 0xF7u;
            if (usb_sysex_try_send(pkt, 13u)) {
                g_live.po_want_state = 0u;
                g_live.po_last_btns = phys_btns;
                g_live.po_last_keys = phys_keys;
                g_live.po_last_oct = oct;
            }
        }
        if ((uint32_t)(now_ms - g_live.po_knob_ms) >= 20u) {
            uint8_t id;
            int sent_any = 0;
            for (id = 0u; id < 7u; id++) {
                int32_t acc = g_live.po_enc_acc[id];
                if (acc) {
                    int32_t d = acc > 63 ? 63 : acc < -63 ? -63 : acc;
                    uint8_t pkt[9] = {0xF0u, 0x7Du, 0x50u, 0x4Fu, 17u, id, 0u, (uint8_t)(d + 64), 0xF7u};
                    if (usb_sysex_try_send(pkt, 9u)) {
                        g_live.po_enc_acc[id] = (int16_t)(acc - d);
                        sent_any = 1;
                    }
                }
            }
            if (g_live.po_want_master || master7 != g_live.po_last_master7) {
                uint8_t pkt[9] = {0xF0u, 0x7Du, 0x50u, 0x4Fu, 17u, 7u, 1u, (uint8_t)(master7 & 0x7Fu), 0xF7u};
                if (usb_sysex_try_send(pkt, 9u)) {
                    g_live.po_last_master7 = master7;
                    g_live.po_want_master = 0u;
                    sent_any = 1;
                }
            }
            if (sent_any) g_live.po_knob_ms = now_ms;
        }
    }

    /* 4) Screen Reader (F0 7D 53 52) */
    if (g_live.sr_active) {
        if (g_live.sr_want_hello) {
            static uint8_t pkt[128];
            uint32_t pos = 0u, i = 0u;
            pkt[pos++] = 0xF0u; pkt[pos++] = 0x7Du; pkt[pos++] = 0x53u; pkt[pos++] = 0x52u;
            pkt[pos++] = 1u; /* HELLO */
            pkt[pos++] = 1u; /* ver 1 */
            while (FM1_LIVE_FW_STR[i] && pos + 2u < sizeof pkt)
                pkt[pos++] = (uint8_t)FM1_LIVE_FW_STR[i++];
            pkt[pos++] = 0u;
            i = 0u;
            while (APP_WORDS_URL[i] && pos + 1u < sizeof pkt)
                pkt[pos++] = (uint8_t)APP_WORDS_URL[i++];
            pkt[pos++] = 0xF7u;
            if (usb_sysex_try_send(pkt, pos))
                g_live.sr_want_hello = 0u;
        }
        if (g_live.sr_want_where && !g_live.sr_want_hello) {
            g_live.sr_want_where = 0u;
            if (want_sr_where) *want_sr_where = 1u;
        }
        if (g_live.sr_knob_pend) {
            uint32_t since_chg = (uint32_t)(now_ms - g_live.sr_knob_change_ms);
            uint32_t since_fst = (uint32_t)(now_ms - g_live.sr_knob_first_ms);
            if (since_chg >= 120u || since_fst >= 500u) {
                g_live.sr_knob_pend = 0u;
                fm1_live_sr_say(1u, g_live.sr_knob_text);
            }
        }
    }
}

#else /* WASM / Host build: no-op stubs */
static void fm1_live_rx(const uint8_t *p, uint32_t n) { (void)p; (void)n; }
static void fm1_live_mirror_blit(uint32_t x, uint32_t y, uint32_t w, uint32_t h, const uint16_t *px) { (void)x; (void)y; (void)w; (void)h; (void)px; }
static void fm1_live_mirror_fill(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint16_t c) { (void)x; (void)y; (void)w; (void)h; (void)c; }
static void fm1_live_sr_say(uint8_t f, const char *t) { (void)f; (void)t; }
static void fm1_live_sr_knob(const char *l, const char *v, uint32_t ms) { (void)l; (void)v; (void)ms; }
static void fm1_live_po_knob(uint8_t id, int32_t d) { (void)id; (void)d; }
static int32_t fm1_live_take_enc(uint8_t e) { (void)e; return 0; }
static uint16_t fm1_live_take_btn_edges(uint16_t *r) { if (r) *r = 0; return 0; }
#endif
