/* SPDX-License-Identifier: GPL-3.0-only */
/* GAZE-1 WebAssembly Platform Bridge (included by platform.c when DINGHY_WASM is defined).
 * Runs the EXACT SAME C firmware (gaze.c, gaze_dsp.h, gaze_song.h, gaze_ui.h, gfx.c)
 * bit-for-bit in the browser with zero float, zero libc, zero Asyncify. */
#include <stdint.h>

#ifndef APP_NAME
#define APP_NAME "GAZE-1"
#endif
#ifndef APP_VER
#define APP_VER "1.0"
#endif
#define FS 44100u
#define HALF_FRAMES 256u

/* Minimal freestanding memcpy/memset for wasm32 -nostdlib */
void *memcpy(void *dst, const void *src, unsigned long n)
{
    uint8_t *d = (uint8_t *)dst;
    const uint8_t *s = (const uint8_t *)src;
    while (n--) *d++ = *s++;
    return dst;
}
void *memset(void *dst, int c, unsigned long n)
{
    uint8_t *d = (uint8_t *)dst;
    while (n--) *d++ = (uint8_t)c;
    return dst;
}

static volatile uint32_t fm1_ms;
static struct { uint32_t notes, buttons; } fm1_in;

static uint32_t wasm_edges, wasm_rel;
static uint32_t fm1_input_edges(uint32_t *released)
{
    uint32_t b = wasm_edges;
    wasm_edges = 0u;
    *released = wasm_rel;
    wasm_rel = 0u;
    return b;
}
static uint32_t wasm_note_edges = 0u;
static uint32_t fm1_input_note_edges(void)
{
    uint32_t e = wasm_note_edges;
    wasm_note_edges = 0u;
    return e;
}

static int32_t wasm_enc[7];
static int32_t fm1_enc_take(uint32_t e)
{
    int32_t v = wasm_enc[e % 7u];
    wasm_enc[e % 7u] = 0;
    return v;
}

static uint64_t wasm_leds, wasm_glow;
static void fm1_irq_off(void) {}
static void fm1_irq_on(void) {}
static void fm1_led_key(uint32_t id, int on)
{
    if (on) wasm_leds |= ((uint64_t)1u << id);
    else    wasm_leds &= ~((uint64_t)1u << id);
}
static void fm1_led_key_glow(uint32_t id, int on)
{
    if (on) wasm_glow |= ((uint64_t)1u << id);
    else    wasm_glow &= ~((uint64_t)1u << id);
}

/* 240x240 RGB565 framebuffer + RGBA8888 mirror for direct JS Canvas ImageData */
static uint16_t fb[240u * 240u];
static uint8_t  fb_rgba[240u * 240u * 4u];
static uint8_t  fb_dirty = 1u;

static void lcd_sync(void) {}
static void lcd_fill(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint16_t c)
{
    uint32_t i, j;
    for (j = y; j < y + h && j < 240u; j++)
        for (i = x; i < x + w && i < 240u; i++)
            fb[j * 240u + i] = c;
    fb_dirty = 1u;
}
static void lcd_blit(uint32_t x, uint32_t y, uint32_t w, uint32_t h, const uint16_t *px)
{
    uint32_t i, j;
    for (j = 0u; j < h; j++)
        for (i = 0u; i < w; i++)
            if (x + i < 240u && y + j < 240u) {
                uint16_t c = px[j * w + i];
                fb[(y + j) * 240u + x + i] = (uint16_t)((c >> 8) | (c << 8));
            }
    fb_dirty = 1u;
}

#ifndef CV_MAX
#define CV_MAX (240u * 64u)
#endif
#include "gfx.c"

/* In-RAM settings store (persisted via browser localStorage if desired) */
#include "store.h"
static uint8_t wasm_set[SECTOR_MAX + 4u];
static int settings_load(void *p, uint32_t n)
{
    if (!wasm_set[0] || n > SECTOR_MAX) return -1;
    uint32_t sz = (uint32_t)wasm_set[1] | ((uint32_t)wasm_set[2] << 8) | ((uint32_t)wasm_set[3] << 16);
    if (sz != n) return -1;
    memcpy(p, wasm_set + 4u, n);
    return 0;
}
static int settings_save(const void *p, uint32_t n)
{
    if (n > SECTOR_MAX) return -1;
    wasm_set[0] = 1u;
    wasm_set[1] = (uint8_t)n;
    wasm_set[2] = (uint8_t)(n >> 8);
    wasm_set[3] = (uint8_t)(n >> 16);
    memcpy(wasm_set + 4u, p, n);
    return 0;
}
static int blob_load(uint32_t i, void *p, uint32_t n) { (void)i; (void)p; (void)n; return -1; }
static int blob_save(uint32_t i, const void *p, uint32_t n) { (void)i; (void)p; (void)n; return 0; }
static int slot_load(uint32_t i, void *p, uint32_t n) { (void)i; (void)p; (void)n; return -1; }
static int slot_save(uint32_t i, const void *p, uint32_t n) { (void)i; (void)p; (void)n; return 0; }

/* MIDI ring */
static uint8_t wasm_mq[64][3];
static uint32_t wasm_mq_w, wasm_mq_r;
static int midi_get(uint8_t *st, uint8_t *d1, uint8_t *d2)
{
    if (wasm_mq_r == wasm_mq_w) return 0;
    *st = wasm_mq[wasm_mq_r & 63u][0];
    *d1 = wasm_mq[wasm_mq_r & 63u][1];
    *d2 = wasm_mq[wasm_mq_r & 63u][2];
    wasm_mq_r++;
    return 1;
}
static void midi_send(uint32_t st, uint32_t d1, uint32_t d2) { (void)st; (void)d1; (void)d2; }
static void platform_poll(void) {}

/* Audio output staging buffers */
#define WASM_MAX_FRAMES 512u
static int32_t wasm_mix_buf[WASM_MAX_FRAMES * 2u];
static int16_t wasm_pcm_buf[WASM_MAX_FRAMES * 2u];
static uint32_t wasm_master_q10 = 880u; /* ~86% default master knob */

/* Forward declarations fulfilled by gaze.c (included after platform.c) */
static void app_audio(int32_t *out, uint32_t n);
static void gaze_app_init(void);
static void gaze_app_step(void);
static void gaze_load_preset(uint32_t idx);
static void song_start(void);
static void song_stop(void);
static void song_mutate(void);
static void song_compose(uint8_t style, uint8_t seed, uint8_t root_key);
static void gaze_turn_knob(uint32_t k, int32_t d);

/* Exported WebAssembly API */
#define WASM_EXPORT __attribute__((visibility("default")))

WASM_EXPORT void wasm_init(void)
{
    fm1_ms = 0u;
    fm1_in.notes = 0u;
    fm1_in.buttons = 0u;
    wasm_edges = 0u;
    wasm_rel = 0u;
    wasm_note_edges = 0u;
    gaze_app_init();
}

WASM_EXPORT void wasm_step(uint32_t now_ms)
{
    fm1_ms = now_ms;
    gaze_app_step();
}

WASM_EXPORT int16_t *wasm_audio_process(uint32_t n_frames)
{
    uint32_t i;
    if (n_frames > WASM_MAX_FRAMES) n_frames = WASM_MAX_FRAMES;
    for (i = 0u; i < n_frames * 2u; i++) wasm_mix_buf[i] = 0;
    app_audio(wasm_mix_buf, n_frames);
    for (i = 0u; i < n_frames * 2u; i++) {
        int32_t s = (wasm_mix_buf[i] * (int32_t)wasm_master_q10) >> 10;
        if (s > 32767) s = 32767;
        if (s < -32767) s = -32767;
        wasm_pcm_buf[i] = (int16_t)s;
    }
    return wasm_pcm_buf;
}

WASM_EXPORT uint8_t *wasm_fb_rgba(void)
{
    if (fb_dirty) {
        uint32_t i;
        for (i = 0u; i < 240u * 240u; i++) {
            uint16_t c = fb[i];
            uint32_t r = (c >> 11) & 31u;
            uint32_t g = (c >> 5) & 63u;
            uint32_t b = c & 31u;
            fb_rgba[i * 4u + 0u] = (uint8_t)((r << 3) | (r >> 2));
            fb_rgba[i * 4u + 1u] = (uint8_t)((g << 2) | (g >> 4));
            fb_rgba[i * 4u + 2u] = (uint8_t)((b << 3) | (b >> 2));
            fb_rgba[i * 4u + 3u] = 255u;
        }
        fb_dirty = 0u;
    }
    return fb_rgba;
}

WASM_EXPORT void wasm_set_keys(uint32_t mask)
{
    uint32_t m = mask & 0x07FFFFFFu;
    wasm_note_edges |= (m & ~fm1_in.notes);
    fm1_in.notes = m;
}

WASM_EXPORT void wasm_set_btn(uint32_t id, uint32_t down)
{
    if (id >= 14u) return;
    uint32_t bit = 1u << id;
    if (down) {
        if (!(fm1_in.buttons & bit)) wasm_edges |= bit;
        fm1_in.buttons |= bit;
    } else {
        if (fm1_in.buttons & bit) wasm_rel |= bit;
        fm1_in.buttons &= ~bit;
    }
}

WASM_EXPORT void wasm_tap_btn(uint32_t id)
{
    if (id >= 14u) return;
    uint32_t bit = 1u << id;
    wasm_edges |= bit;
    wasm_rel |= bit;
}

WASM_EXPORT void wasm_turn_enc(uint32_t id, int32_t delta)
{
    if (id < 7u) wasm_enc[id] += delta;
}

WASM_EXPORT void wasm_set_master(uint32_t pct)
{
    if (pct > 100u) pct = 100u;
    wasm_master_q10 = (pct * 1024u) / 100u;
}

WASM_EXPORT void wasm_midi_in(uint32_t st, uint32_t d1, uint32_t d2)
{
    wasm_mq[wasm_mq_w & 63u][0] = (uint8_t)st;
    wasm_mq[wasm_mq_w & 63u][1] = (uint8_t)d1;
    wasm_mq[wasm_mq_w & 63u][2] = (uint8_t)d2;
    wasm_mq_w++;
}

WASM_EXPORT uint32_t wasm_leds_lo(void) { return (uint32_t)(wasm_leds & 0xFFFFFFFFu); }
WASM_EXPORT uint32_t wasm_leds_hi(void) { return (uint32_t)(wasm_leds >> 32); }
WASM_EXPORT uint32_t wasm_glow_lo(void) { return (uint32_t)(wasm_glow & 0xFFFFFFFFu); }
WASM_EXPORT uint32_t wasm_glow_hi(void) { return (uint32_t)(wasm_glow >> 32); }
