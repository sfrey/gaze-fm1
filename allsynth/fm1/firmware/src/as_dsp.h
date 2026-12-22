/* SPDX-License-Identifier: GPL-3.0-only */
/* All Synth's sound engine for the FM-1: six kinds of synthesis, one effect, one space, and a guard for ears and
 * speakers. Integers only (Q15 levels, 32-bit phases), rendered in blocks of 16 frames inside app_audio().
 *
 *   voices   AS_NV voices; any voice can play any kind. Each part (your keys, and the song's four) has a patch
 *   effect   a stereo chorus     space   a hall (four crossed delay lines)
 *   guard    rumble and offset out, harsh treble turned down, steady loudness evened, every peak held under -3 dBFS
 *
 * The four sound knobs mean the same in every kind: SHAPE the character, TONE dark to bright, MOVE how much it
 * wavers, LENGTH short to long. */
#pragma once
#include <stdint.h>
#include "as_tables.h"

#ifndef AS_POOL
#define AS_POOL
#endif

#define AS_BLK 16u                              /* frames per control block */
#define AS_NV 12u                               /* voices */
#define AS_CAP_MIN 5u                           /* the governor never goes below this many */
#define AS_KS 2048u                             /* a plucked string's delay line, frames */
#define AS_VPEAK 7000                           /* a voice's usual peak, before the mix */

enum { K_ANALOG, K_FM, K_PLUCK, K_MODAL, K_VOICE, K_DRUMS, K_COUNT };
enum { P_LIVE, P_BASS, P_CHORDS, P_TUNE, P_DRUMS, P_COUNT };

typedef struct {
    uint8_t kind, shape, tone, move, len;       /* 0..127 each (kind: K_...) */
    uint8_t fx, space;                          /* how much goes to the effect and the space */
    uint8_t atk, sus;                           /* attack time; the level a held note keeps (0: it dies away) */
    uint8_t level;                              /* 64 = as made */
    int8_t oct;
} as_patch_t;

static as_patch_t as_part[P_COUNT];             /* (byte writes from the main loop; read once a block) */

static inline int32_t as_clamp(int32_t v, int32_t lo, int32_t hi) { return v < lo ? lo : v > hi ? hi : v; }
static inline int32_t as_abs(int32_t v) { return v < 0 ? -v : v; }
static inline int32_t as_mul(int32_t a, int32_t b) { return (int32_t)(((int64_t)a * b) >> 15); }   /* Q15 */
static inline int32_t as_mulz(int32_t a, int32_t b) { int32_t p = a * b; return (p + ((p >> 31) & 32767)) >> 15; }   /* toward 0: |a b| < 2^31 */
static inline int32_t as_sin(uint32_t ph)
{
    uint32_t i = ph >> 22;
    int32_t a = AS_SINE[i], b = AS_SINE[i + 1u];
    return a + (((b - a) * (int32_t)((ph >> 12) & 1023u)) >> 10);
}
static uint32_t as_seed = 0x9E3779B9u;          /* the audio thread's noise */
static inline int32_t as_noise(void)
{
    uint32_t x = as_seed;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    as_seed = x;
    return (int32_t)(x >> 16) - 32768;
}
static uint32_t as_inc(int32_t p)               /* 1/64 semitone -> phase step */
{
    p = as_clamp(p, 0, 127 * 64);
    return (uint32_t)(((uint64_t)AS_INC[p >> 6] * AS_FINE[p & 63]) >> 16);
}

/* a step's correction near a jump (PolyBLEP): t, dt in Q16 of a cycle, rdt = 2^30 / dt. Q15 out */
static inline int32_t as_blep(int32_t t, int32_t dt, int32_t rdt)
{
    if (t < dt) {
        int32_t x = (t * rdt) >> 14;
        return (2 * x - ((x * (x >> 1)) >> 15) - 65536) >> 1;
    }
    if (t > 65536 - dt) {
        int32_t x = ((t - 65536) * rdt) >> 14;
        return (((x * (x >> 1)) >> 15) + 2 * x + 65536) >> 1;
    }
    return 0;
}
static inline int32_t as_saw(uint32_t ph, int32_t dt, int32_t rdt)
{
    int32_t t = (int32_t)(ph >> 16);
    return t - 32768 - as_blep(t, dt, rdt);
}

/* a state variable filter: f Q14 (up to 1.0), d = 1/Q in Q14. No product leaves 32 bits */
typedef struct { int32_t lp, bp; } as_svf_t;
static inline int32_t as_svf(as_svf_t *s, int32_t x, int32_t f, int32_t d)
{
    int32_t hp;
    s->lp = as_clamp(s->lp + ((f * (s->bp >> 2)) >> 12), -120000, 120000);
    hp = as_clamp(x - s->lp - ((d * (s->bp >> 2)) >> 12), -240000, 240000);
    s->bp = as_clamp(s->bp + ((f * (hp >> 2)) >> 12), -120000, 120000);
    return hp;
}

/* ------------------------------------------------------------------------------------------------ voices */

enum { V_OFF, V_ATK, V_HOLD, V_REL };
typedef struct {
    uint8_t stage, held, part, kind, note, drum, bursts;
    uint8_t key;                                /* the key that plays it (note: the pitch, with the patch's octave) */
    uint8_t fade;                               /* blocks left of a quick fade, before next_* starts */
    uint8_t next, next_part, next_note, next_vel;
    uint32_t age, born, off;                    /* off: blocks until the song lets go (0: a key holds it) */
    int32_t vel, env, amp;                      /* env: the envelope; amp: the level at the end of the last block */
    uint32_t ph[6], lfo;
    int32_t m[6];                               /* decays: FM's modulators, the modes, the drum's parts */
    as_svf_t f[3];
    uint32_t w;                                 /* the string: write place */
    int32_t x1, y1, z1;
} as_voice_t;

static as_voice_t as_v[AS_NV];
static int16_t as_ks[AS_NV][AS_KS] AS_POOL;
static uint32_t as_clock;                       /* blocks since power-on */
static volatile uint32_t as_cap = AS_NV;        /* the governor: how many may sound now */
static volatile uint32_t as_active;             /* how many do */
static volatile uint32_t as_hits;               /* bit per drum key struck, for the lights (the main loop clears it) */

/* FM: two pairs, each a wave that shakes another. Ratios in 1/16, the shake's depth in 1/16 radian at TONE full */
typedef struct { uint8_t c1, m1, d1, c2, m2, d2, mix2, fast; } as_fm_t;
static const as_fm_t AS_FM[8] = {
    {16, 16, 18, 32, 16, 10, 60, 0},            /* mellow organ */
    {16, 16, 26, 16, 224, 16, 70, 10},          /* electric piano: the second pair is the tine */
    {16, 48, 34, 16, 16, 40, 50, 6},            /* picked: clavinet, bass */
    {16, 16, 74, 16, 17, 60, 60, 0},            /* brass */
    {16, 32, 50, 32, 48, 30, 40, 0},            /* reed */
    {16, 56, 40, 32, 113, 24, 56, 3},           /* bell */
    {16, 23, 46, 44, 62, 34, 60, 2},            /* tubular */
    {16, 36, 80, 54, 83, 60, 64, 4},            /* metal */
};
/* struck objects: five partials (ratio in 1/256) and their levels */
typedef struct { uint16_t r[5]; uint8_t a[5]; uint8_t ring; } as_modal_t;
static const as_modal_t AS_MODAL[6] = {
    {{256, 1009, 2355, 4137, 6400}, {127, 40, 22, 10, 6}, 0},           /* wood: marimba */
    {{256, 1024, 2560, 4300, 6700}, {127, 34, 12, 8, 4}, 14},          /* metal bar: vibraphone */
    {{256, 706, 1384, 2243, 3270}, {120, 80, 50, 30, 20}, 18},         /* bowl */
    {{256, 512, 614, 768, 1024}, {90, 110, 70, 60, 70}, 20},            /* church bell */
    {{256, 580, 1080, 1740, 2560}, {127, 100, 70, 50, 40}, 14},         /* glass */
    {{256, 379, 512, 681, 891}, {100, 110, 90, 90, 80}, 22},            /* gong */
};
/* the mouth: three formants (Hz) and their levels, from oo to ee */
typedef struct { uint16_t hz[3]; uint8_t a[3]; } as_vowel_t;
static const as_vowel_t AS_VOWEL[5] = {
    {{320, 800, 2500}, {127, 40, 8}},           /* oo */
    {{450, 850, 2600}, {127, 70, 14}},          /* oh */
    {{780, 1200, 2800}, {127, 95, 34}},         /* ah */
    {{520, 1750, 2600}, {127, 70, 50}},         /* eh */
    {{320, 2200, 3000}, {127, 60, 52}},         /* ee */
};
/* the drums, by key from C: a falling tone, and noise through a filter */
typedef struct { uint8_t note, sweep, pd, td, tl, nf, nd, nl, mode, metal, bursts; } as_drum_t;
enum { DM_BP, DM_HP, DM_LP };
static const as_drum_t AS_DRUM[12] = {
    {33, 44, 13, 27, 127, 88, 8, 34, DM_LP, 0, 0},      /* C   kick */
    {72, 6, 6, 15, 90, 96, 10, 60, DM_BP, 0, 0},       /* C#  rim */
    {55, 14, 9, 22, 84, 95, 26, 104, DM_BP, 0, 0},      /* D   snare */
    {60, 0, 0, 0, 0, 86, 25, 127, DM_BP, 0, 3},         /* D#  clap */
    {60, 12, 9, 20, 60, 104, 29, 110, DM_HP, 0, 0},     /* E   brush */
    {41, 14, 18, 28, 100, 80, 12, 20, DM_LP, 0, 0},     /* F   low tom */
    {110, 0, 0, 0, 0, 122, 17, 80, DM_HP, 70, 0},       /* F#  closed hat */
    {46, 14, 18, 27, 98, 82, 12, 20, DM_LP, 0, 0},     /* G   middle tom */
    {110, 0, 0, 0, 0, 118, 14, 84, DM_HP, 20, 0},       /* G#  shaker */
    {51, 14, 18, 26, 96, 84, 12, 20, DM_LP, 0, 0},     /* A   high tom */
    {110, 0, 0, 0, 0, 122, 31, 74, DM_HP, 80, 0},       /* A#  open hat */
    {79, 0, 0, 27, 70, 120, 8, 20, DM_BP, 110, 0},      /* B   cowbell */
};

static void as_ks_fill(as_voice_t *v, const as_patch_t *p, uint32_t per)   /* the pick: noise, softened and combed */
{
    int16_t *b = as_ks[v - as_v];
    uint32_t i, n = per >> 8, pos;
    int32_t y = 0, k = 6000 + p->tone * 200, dc = 0, peak = 1;
    if (n > AS_KS - 8u) n = AS_KS - 8u;
    pos = n * (6u + (uint32_t)(127 - p->shape) / 3u) / 100u + 1u;    /* SHAPE: from the middle of the string to the bridge */
    for (i = 0; i < n; i++) { y += ((as_noise() - y) * (k >> 2)) >> 13; b[i] = (int16_t)as_clamp(y, -32767, 32767); }
    for (i = n; i-- > pos;) b[i] = (int16_t)((b[i] - b[i - pos]) >> 1);
    for (i = 0; i < n; i++) dc += b[i];
    dc /= (int32_t)n;
    for (i = 0; i < n; i++) { y = as_abs(b[i] - dc); if (y > peak) peak = y; }
    k = (int32_t)(((uint32_t)14000 << 12) / (uint32_t)peak);        /* every pick equally strong */
    for (i = 0; i < n; i++) b[i] = (int16_t)as_clamp(((b[i] - dc) * k) >> 12, -20000, 20000);
    v->w = n;
    v->x1 = v->y1 = v->z1 = 0;
}

static void as_begin(as_voice_t *v, uint32_t part, uint32_t note, uint32_t vel)
{
    const as_patch_t *p = &as_part[part];
    uint32_t i, off = v->off, w = v->w;
    int32_t n = (int32_t)note + 12 * p->oct;
    for (i = 0; i < 6u; i++) { v->ph[i] = 0; v->m[i] = 32767; }
    for (i = 0; i < 3u; i++) v->f[i].lp = v->f[i].bp = 0;
    while (n < 12) n += 12;
    while (n > 115) n -= 12;
    v->part = (uint8_t)part; v->kind = p->kind; v->note = (uint8_t)n; v->key = (uint8_t)note;
    v->stage = V_ATK; v->held = 1; v->fade = 0; v->next = 0;
    v->age = 0; v->born = as_clock; v->off = off; v->w = w;
    v->vel = 9000 + (int32_t)vel * 187;
    v->env = 0; v->amp = 0;
    v->lfo = (uint32_t)as_noise() << 15;
    v->ph[1] = (uint32_t)as_noise() << 14;       /* (two oscillators never start in step) */
    if (v->kind == K_PLUCK) as_ks_fill(v, p, 0xFFFFFFFFu / (as_inc(n * 64) >> 8));
    if (v->kind == K_DRUMS) {
        v->drum = (uint8_t)(note % 12u);
        v->bursts = AS_DRUM[v->drum].bursts;
        v->ph[1] = 0;
        if (part == P_LIVE) as_hits |= 1u << v->drum;
    }
}

/* start a note: a free voice, else the quietest one let go, else the oldest of the song's, else the oldest */
static as_voice_t *as_note_on(uint32_t part, uint32_t note, uint32_t vel, uint32_t off)
{
    uint32_t i, best = 0xFFFFFFFFu, on = 0;
    as_voice_t *v = 0, *spare = 0;
    for (i = 0; i < AS_NV; i++) {
        as_voice_t *u = &as_v[i];
        uint32_t s;
        if (u->stage == V_OFF && !u->next) { if (!spare) spare = u; continue; }
        on++;
        if (u->next) continue;                  /* (already on its way to another note) */
        if (part == P_LIVE && u->part == P_LIVE && u->held && u->key == note) { v = u; best = 0; continue; }
        s = u->stage == V_REL ? (uint32_t)as_clamp(as_abs(u->amp), 0, 32767)
          : u->part != P_LIVE ? (1u << 16) + ((u->born - as_clock) & 0xFFFFFFu)
          : (1u << 25) + ((u->born - as_clock) & 0xFFFFFFu);
        if (u->kind == K_DRUMS) s = (uint32_t)as_clamp(u->amp, 0, 32767);
        if (s < best) { best = s; v = u; }
    }
    if (best && spare && on < as_cap) v = spare;
    if (!v) return 0;
    if (v->stage == V_OFF) { v->off = off; as_begin(v, part, note, vel); return v; }
    v->next = 1; v->next_part = (uint8_t)part; v->next_note = (uint8_t)note; v->next_vel = (uint8_t)vel;
    v->fade = 4; v->off = off;                  /* 1.5 ms: no click */
    return v;
}
static void as_note_off(uint32_t part, uint32_t note)
{
    uint32_t i;
    for (i = 0; i < AS_NV; i++) {
        as_voice_t *v = &as_v[i];
        if (v->next && v->next_part == part && v->next_note == note) { v->off = 1; continue; }   /* let go as soon as it starts */
        if (v->stage != V_OFF && v->part == part && v->held && !v->off && v->key == note) {
            v->held = 0;
            if (v->kind != K_DRUMS) v->stage = V_REL;
        }
    }
}
static void as_part_off(uint32_t part)          /* everything a part holds, let go */
{
    uint32_t i;
    for (i = 0; i < AS_NV; i++) {
        as_voice_t *v = &as_v[i];
        if (v->next && v->next_part == part) v->off = 1;
        else if (v->stage != V_OFF && v->part == part && v->kind != K_DRUMS) { v->held = 0; v->stage = V_REL; }
    }
}

static int32_t as_buf[AS_BLK];                  /* one voice's block */

static void as_r_analog(as_voice_t *v, const as_patch_t *p, uint32_t inc, int32_t cents)
{
    int32_t sh = p->shape, wsin, wpul, dt = (int32_t)(inc >> 16), rdt, cut, f, d, i, dt2, rdt2;
    uint32_t inc2 = inc + (inc >> 9) + (inc >> 11) * (uint32_t)(p->move >> 5), a = v->ph[0], b = v->ph[1];
    uint32_t pw = 0x80000000u - ((uint32_t)(as_sin(v->lfo) * (p->move + 20)) << 5);   /* the pulse breathes with MOVE */
    if (dt < 1) dt = 1;
    rdt = (1 << 30) / dt; dt2 = (int32_t)(inc2 >> 16); if (dt2 < 1) dt2 = 1; rdt2 = (1 << 30) / dt2;
    wsin = sh < 48 ? 32767 - sh * 682 : 0;      /* SHAPE: a pure wave, a saw, a hollow pulse */
    wpul = sh > 80 ? (sh - 80) * 697 : 0;
    cut = 40 + (p->tone * 88 >> 7) + ((int32_t)(v->note - 60) >> 2) + ((v->m[0] >> 8) * (12 + (p->tone >> 3)) >> 7) + ((as_sin(v->lfo + 0x40000000u) * p->move) >> 19);
    f = AS_CUT[as_clamp(cut, 12, 127)];
    d = 16384 - p->tone * 40;
    v->m[0] = (int32_t)(((uint32_t)v->m[0] * AS_DECAY[14 + (p->len >> 2)]) >> 16);
    for (i = 0; i < (int32_t)AS_BLK; i++) {
        int32_t x, s = as_saw(a, dt, rdt);
        if (wpul) s -= (as_saw(a + pw, dt, rdt) * (wpul >> 3)) >> 12;
        x = (s * 9 >> 4) + (as_saw(b, dt2, rdt2) * 7 >> 4);
        if (wsin) x = x + (((as_sin(a) - (x >> 1)) >> 1) * (wsin >> 3) >> 11);
        as_svf(&v->f[0], x >> 1, f, d);
        as_buf[i] = v->f[0].lp;
        a += inc; b += inc2;
    }
    v->ph[0] = a; v->ph[1] = b;
    (void)cents;
}

static void as_r_fm(as_voice_t *v, const as_patch_t *p, uint32_t inc)
{
    const as_fm_t *t = &AS_FM[(uint32_t)p->shape >> 4];
    uint32_t a = v->ph[0], b = v->ph[1], c = v->ph[2], d = v->ph[3];
    uint32_t ia = (inc >> 4) * t->c1, ib = (inc >> 4) * t->m1, ic = (inc >> 4) * t->c2, id = (inc >> 4) * t->m2;
    int32_t key = as_clamp(118 - v->note, 8, 64);                         /* high notes shake less: no harsh fold-over */
    int32_t tone = 14 + p->tone, k1, k2, i, m2 = t->mix2;
    if (id > 0x60000000u) { id = 0; }                                     /* (past what 44.1 kHz can hold) */
    if (ic > 0x60000000u) { ic = 0; m2 = 0; }
    k1 = (((t->d1 * tone) >> 5) * key >> 6) * (v->m[0] >> 7);              /* 1/64 radian, Q8 */
    k2 = (((t->d2 * tone) >> 5) * key >> 6) * (v->m[1] >> 7);
    k1 = (k1 >> 6) * 82; k2 = (k2 >> 6) * 82;                             /* -> cycles, for a Q15 wave in 32 bits */
    v->m[0] = as_clamp((int32_t)(((uint32_t)v->m[0] * AS_DECAY[24 + (p->len >> 2)]) >> 16), p->sus * 200, 32767);
    v->m[1] = as_clamp((int32_t)(((uint32_t)v->m[1] * AS_DECAY[24 + (p->len >> 2) - t->fast]) >> 16), p->sus * 160, 32767);
    for (i = 0; i < (int32_t)AS_BLK; i++) {
        int32_t s1 = as_sin(a + (uint32_t)as_sin(b) * (uint32_t)k1), s2 = as_sin(c + (uint32_t)as_sin(d) * (uint32_t)k2);
        as_buf[i] = (s1 * (127 - (m2 >> 1)) + s2 * m2) >> 8;
        a += ia; b += ib; c += ic; d += id;
    }
    v->ph[0] = a; v->ph[1] = b; v->ph[2] = c; v->ph[3] = d;
}

static void as_r_pluck(as_voice_t *v, const as_patch_t *p, uint32_t inc)
{
    int16_t *b = as_ks[v - as_v];
    int32_t per = (int32_t)(0xFFFFFFFFu / (inc >> 8));                    /* the period, 1/256 frame */
    int32_t s = 128 - p->tone * 100 / 127, fr, g, ms, i, c, x1 = v->x1, y1 = v->y1, z1 = v->z1;
    uint32_t w = v->w, n;
    ms = v->stage == V_REL ? 90 + p->len * 6 : 260 + p->len * p->len / 2;   /* how long it rings: to -60 dB */
    fr = per - s;                               /* (the loop's filter delays by s / 256) */
    n = (uint32_t)(fr - 26) >> 8;
    fr -= (int32_t)(n << 8);                    /* 0.1 .. 1.1 frames: an all-pass tunes the rest */
    if (n > AS_KS - 1u) n = AS_KS - 1u;
    c = ((256 - fr) * 32768) / (256 + fr);
    g = as_clamp(32768 - (per >> 4) * 320 / ms, 14000, 32760);
    for (i = 0; i < (int32_t)AS_BLK; i++) {
        int32_t x = b[(w - n) & (AS_KS - 1u)], y = x + (((x1 - x) * s) >> 8), z;
        x1 = x;
        y = as_mulz(y, g);
        z = as_mulz(y - z1, c) + y1;
        y1 = y; z1 = z;
        b[w & (AS_KS - 1u)] = (int16_t)as_clamp(z, -32767, 32767);
        as_buf[i] = z;
        w++;
    }
    v->w = w; v->x1 = x1; v->y1 = y1; v->z1 = z1;
}

static void as_r_modal(as_voice_t *v, const as_patch_t *p, uint32_t inc)
{
    const as_modal_t *t = &AS_MODAL[(uint32_t)p->shape * 6u >> 7];
    int32_t i, base = 26 + t->ring / 2 + (p->len >> 2) - ((int32_t)v->note - 48) / 8;
    uint32_t k;
    if (v->stage == V_REL && p->len < 90) base -= 10;
    for (i = 0; i < (int32_t)AS_BLK; i++) as_buf[i] = 0;
    for (k = 0; k < 5u; k++) {
        uint64_t st = ((uint64_t)inc * t->r[k]) >> 8;
        uint32_t ph = v->ph[k], stp = (uint32_t)st;
        int32_t a0, a1, da;
        if (st > 0x50000000u || v->m[k] < 8) continue;
        a0 = (v->m[k] >> 3) * t->a[k] >> 7;
        if (k) a0 = a0 * (20 + p->tone + (int32_t)(p->tone * (4 - k) >> 3)) >> 7;       /* TONE: how much of the upper partials */
        v->m[k] = (int32_t)(((uint32_t)v->m[k] * AS_DECAY[as_clamp(base - (int32_t)k * (t->ring > 16 ? 2 : 4), 4, 63)]) >> 16);
        a1 = (v->m[k] >> 3) * t->a[k] >> 7;
        if (k) a1 = a1 * (20 + p->tone + (int32_t)(p->tone * (4 - k) >> 3)) >> 7;
        a0 <<= 4; da = ((a1 << 4) - a0) / (int32_t)AS_BLK;
        for (i = 0; i < (int32_t)AS_BLK; i++) { as_buf[i] += (as_sin(ph) * (a0 >> 4)) >> 12; a0 += da; ph += stp; }
        v->ph[k] = ph;
    }
    if (v->age < 24u) {                          /* the stick: a short soft knock */
        int32_t a = (int32_t)(24u - v->age) * (20 + p->tone);
        for (i = 0; i < (int32_t)AS_BLK; i++) { v->x1 += (as_noise() - v->x1) >> 2; as_buf[i] += (v->x1 * a) >> 14; }
    }
}

static void as_r_voice(as_voice_t *v, const as_patch_t *p, uint32_t inc)
{
    int32_t pos = as_clamp(p->shape * 516 + ((as_sin(v->lfo >> 1) >> 5) * p->move >> 4), 0, 65535), i, k;   /* Q14: 0..4 vowels */
    const as_vowel_t *a = &AS_VOWEL[pos >> 14], *b = a + 1;
    int32_t t = (pos & 16383) >> 6, f[3], g[3], d[3], dt = (int32_t)(inc >> 16), rdt, hz = (int32_t)(inc >> 13) * 11 >> 7;
    uint32_t inc2 = inc + (inc >> 9), pa = v->ph[0], pb = v->ph[1];
    static const uint8_t BW[3] = {90, 110, 150};
    int32_t wide = as_clamp((hz - 200) / 2, 0, 300);                      /* (a high voice: soft edges, or one harmonic would shout) */
    inc -= inc >> 9;                             /* two singers, 7 cents apart */
    if (dt < 1) dt = 1;
    rdt = (1 << 30) / dt;
    for (k = 0; k < 3; k++) {
        int32_t h = a->hz[k] + ((b->hz[k] - a->hz[k]) * t >> 8);
        if (k == 0 && h < hz) h = hz;           /* a high note opens the mouth, as singers do */
        if (k == 1 && h < hz * 2) h = as_clamp(hz * 2, 0, 3200);
        f[k] = h * 2390 >> 10;                  /* 2 pi h / 44100, Q14 */
        d[k] = as_clamp(((BW[k] + wide) << 14) / h, 0, 16384);
        g[k] = (a->a[k] + ((b->a[k] - a->a[k]) * t >> 8)) * (k ? 30 + p->tone : 127) >> 7;
        g[k] = g[k] * d[k] >> 8;                /* (a narrow filter rings louder: even that out), Q13 */
    }
    for (i = 0; i < (int32_t)AS_BLK; i++) {
        int32_t x = (as_saw(pa, dt, rdt) + as_saw(pb, dt, rdt)) >> 2, y;
        x += as_noise() * (140 - p->tone) >> 11;                            /* breath */
        y = 0;
        for (k = 0; k < 3; k++) { as_svf(&v->f[k], x, f[k], d[k]); y += (v->f[k].bp >> 3) * g[k] >> 8; }
        as_buf[i] = as_clamp(y, -60000, 60000);
        pa += inc; pb += inc2;
    }
    v->ph[0] = pa; v->ph[1] = pb;
}

static void as_r_drums(as_voice_t *v, const as_patch_t *p)
{
    const as_drum_t *t = &AS_DRUM[v->drum];
    int32_t tune = (p->shape - 64) * 12, len = (p->len - 64) >> 3, i, pitch, f, d, a0, a1, n0, n1;
    uint32_t inc;
    v->m[0] = (int32_t)(((uint32_t)v->m[0] * AS_DECAY[t->pd]) >> 16);       /* the falling pitch */
    a0 = v->m[1]; n0 = v->m[2];
    v->m[1] = t->tl ? (int32_t)(((uint32_t)v->m[1] * AS_DECAY[as_clamp(t->td + len, 4, 50)]) >> 16) : 0;
    v->m[2] = (int32_t)(((uint32_t)v->m[2] * AS_DECAY[as_clamp(t->nd + len, 4, 50)]) >> 16);
    a1 = v->m[1]; n1 = v->m[2];
    if (!t->tl) a0 = 0;
    if (v->bursts && (v->age == 24u || v->age == 50u || v->age == 80u)) { v->m[2] = 32767; v->bursts--; }   /* clapping hands */
    pitch = t->note * 64 + tune + (((v->m[0] >> 7) * t->sweep * (40 + p->move)) >> 8);
    inc = as_inc(pitch);
    f = AS_CUT[as_clamp(t->nf + (p->tone - 70) / 5, 40, 127)];
    d = t->mode == DM_BP ? 12000 : 15000;
    for (i = 0; i < (int32_t)AS_BLK; i++) {
        int32_t ta = a0 + (((a1 - a0) * i) >> 4), na = n0 + (((n1 - n0) * i) >> 4), x = as_noise() >> 1, y, hp;
        if (t->metal) {                         /* six clashing square waves make a cymbal; two make a cowbell */
            int32_t q = 0;
            uint32_t base = as_inc(t->note * 64 + tune) >> (t->nd < 10 ? 0 : 1);
            v->ph[2] += base; v->ph[3] += base + (base >> 1) - (base >> 6);
            q += (int32_t)(v->ph[2] >> 31) + (int32_t)(v->ph[3] >> 31);
            if (t->nd >= 10) { v->ph[4] += base * 2u + (base >> 2); v->ph[5] += base * 3u - (base >> 3); q += (int32_t)(v->ph[4] >> 31) + (int32_t)(v->ph[5] >> 31) - 1; }
            q = (q - 1) * 14000;
            if (t->tl) { as_buf[i] = ((as_svf(&v->f[1], q, AS_CUT[84], 6000), v->f[1].bp) * (ta >> 3) >> 12) * t->tl >> 7; continue; }
            x += (q * t->metal) >> 7;
        }
        hp = as_svf(&v->f[0], x, f, d);
        y = t->mode == DM_HP ? hp : t->mode == DM_BP ? v->f[0].bp : v->f[0].lp;
        y = (as_clamp(y, -60000, 60000) * (na >> 3) >> 12) * t->nl >> (t->bursts ? 6 : 7);
        v->ph[0] += inc;
        if (ta) y += (as_sin(v->ph[0]) * (ta >> 3) >> 12) * t->tl >> 7;
        as_buf[i] = y;
    }
}

/* each kind's own loudness, so that they sit together (tests/lab.c "levels" measures it), Q8 */
static const uint16_t AS_TRIM[K_COUNT] = {430, 256, 980, 130, 640, 240};

static int32_t as_mixl[AS_BLK], as_mixr[AS_BLK], as_sendc[AS_BLK], as_sends[AS_BLK];

static void as_voice_render(uint32_t vi)
{
    as_voice_t *v = &as_v[vi];
    const as_patch_t *p = &as_part[v->part];
    int32_t amp0 = v->amp, amp1, da, i, pitch, cents = 0, rate, sc, ss, pl, pr;
    if (v->stage == V_OFF) {
        if (v->next) as_begin(v, v->next_part, v->next_note, v->next_vel);
        else return;
    }
    if (v->off && --v->off == 0u) { v->held = 0; if (v->kind != K_DRUMS) v->stage = V_REL; }

    /* the envelope, once a block; the level glides within it */
    if (v->kind == K_DRUMS) {
        v->env = 32767;
        if (v->age > 8u && v->m[1] < 24 && v->m[2] < 24 && !v->bursts) v->env = 0;
    } else if (v->stage == V_ATK) {
        rate = 65536 - AS_DECAY[(uint32_t)p->atk >> 1];
        v->env += (int32_t)(((uint32_t)(36000 - v->env) * (uint32_t)rate) >> 16) + 1;
        if (v->env >= 32000) { v->env = 32000; v->stage = V_HOLD; }
    } else if (v->stage == V_HOLD) {
        int32_t s = p->kind == K_PLUCK || p->kind == K_MODAL ? 32000 : p->sus * 252;   /* (strings and bars die away by themselves) */
        v->env = s + (int32_t)(((uint32_t)as_clamp(v->env - s, 0, 32767) * AS_DECAY[24 + (p->len >> 2)]) >> 16);
    } else {
        rate = AS_DECAY[(v->kind == K_MODAL ? 26 : 14) + (p->len >> 2)];
        v->env = (int32_t)(((uint32_t)v->env * (uint32_t)rate) >> 16);
    }
    v->lfo += 6000000u + (uint32_t)p->move * 4000u;                       /* about 4 to 5 turns a second */
    amp1 = as_mul(v->env, v->vel);
    pitch = v->note * 64;
    if (v->kind == K_ANALOG || v->kind == K_VOICE) {
        int32_t late = as_clamp((int32_t)v->age - 150, 0, 500);           /* vibrato comes in late, as a player's does */
        cents = ((as_sin(v->lfo) * p->move) >> 15) * late * (v->kind == K_VOICE ? 3 : 2) >> 11;
        pitch += cents;
    } else if (v->kind != K_DRUMS) amp1 = as_mul(amp1, 32767 - (((as_sin(v->lfo) + 32767) >> 1) * p->move >> 8));   /* tremolo */
    amp1 = (amp1 * p->level >> 6) * AS_TRIM[v->kind] >> 8;
    amp1 = as_clamp(amp1, 0, 200000);
    if (v->kind == K_VOICE && v->note > 48) amp1 = amp1 * 14 / (v->note - 34);   /* (high singers would drown the low) */
    if (v->fade) { v->fade--; amp1 = amp0 * v->fade / (v->fade + 1); }

    switch (v->kind) {
    case K_ANALOG: as_r_analog(v, p, as_inc(pitch), cents); break;
    case K_FM: as_r_fm(v, p, as_inc(pitch)); break;
    case K_PLUCK: as_r_pluck(v, p, as_inc(pitch)); break;
    case K_MODAL: as_r_modal(v, p, as_inc(pitch)); break;
    case K_VOICE: as_r_voice(v, p, as_inc(pitch)); break;
    default: as_r_drums(v, p); break;
    }

    /* into the mix: a place between left and right by pitch, and the two sends */
    da = (amp1 - amp0) / (int32_t)AS_BLK;
    pl = 64 - as_clamp(((int32_t)v->note - 62) >> 1, -14, 14);
    if (v->kind == K_DRUMS) pl = 64 - ((int32_t)(v->drum * 5u % 12u) - 5) * (v->drum == 0u || v->drum == 2u ? 0 : 3);
    pr = 128 - pl;
    sc = p->fx; ss = p->space;
    for (i = 0; i < (int32_t)AS_BLK; i++) {
        int32_t x = (as_buf[i] >> 2) * (amp0 >> 3) >> 12;                   /* a full voice: about +-8000 */
        as_mixl[i] += x * pl >> 6; as_mixr[i] += x * pr >> 6;
        as_sendc[i] += x * sc >> 7; as_sends[i] += x * ss >> 7;
        amp0 += da;
    }
    v->amp = amp1;
    v->age++;
    if ((v->fade == 0u && v->next) || (!v->next && v->age > 4u && amp1 < 4 && v->stage != V_ATK)) { v->stage = V_OFF; v->amp = 0; v->held = 0; }
}

/* ------------------------------------------------------------------------------------------------ the effect: a chorus */
#define AS_CH 1024u
static int16_t as_ch_buf[AS_CH] AS_POOL;
static uint32_t as_ch_w, as_ch_ph;
static void as_chorus(void)
{
    uint32_t i, k;
    int32_t at[2], step[2];
    for (k = 0; k < 2u; k++) {                   /* two taps, 6 to 13 ms back, a quarter turn apart */
        uint32_t q = as_ch_ph + k * 0x40000000u;
        at[k] = (420 << 8) + (as_sin(q) * 150 >> 7);
        step[k] = ((420 << 8) + (as_sin(q + 330000u) * 150 >> 7) - at[k]) / (int32_t)AS_BLK;
    }
    as_ch_ph += 330000u;                        /* 0.2 turns a second */
    for (i = 0; i < AS_BLK; i++) {
        int32_t o[2];
        as_ch_buf[as_ch_w & (AS_CH - 1u)] = (int16_t)as_clamp(as_sendc[i], -32767, 32767);
        for (k = 0; k < 2u; k++) {
            uint32_t d = (uint32_t)at[k] >> 8;
            int32_t f = at[k] & 255, a = as_ch_buf[(as_ch_w - d) & (AS_CH - 1u)], b = as_ch_buf[(as_ch_w - d - 1u) & (AS_CH - 1u)];
            o[k] = a + ((b - a) * f >> 8);
            at[k] += step[k];
        }
        as_ch_w++;
        as_mixl[i] += o[0]; as_mixr[i] += o[1];
        as_sends[i] += (o[0] + o[1]) >> 3;
    }
}

/* ------------------------------------------------------------------------------------------------ the space: a hall */
static const uint16_t AS_FDN_N[4] = {2053, 2687, 3251, 3907};
static const uint16_t AS_AP_N[2] = {347, 557};
static int16_t as_fdn[4][4096] AS_POOL, as_ap[2][1024] AS_POOL;
static int32_t as_fdn_lp[4];
static uint32_t as_sp_w;
static volatile uint8_t as_hall = 64;           /* how long it rings: follows the SPACE knob */
static void as_space(void)
{
    uint32_t i, k;
    int32_t g = 23500 + as_hall * 40;           /* about 1.2 to 3 seconds */
    for (i = 0; i < AS_BLK; i++) {
        int32_t x = as_clamp(as_sends[i], -30000, 30000), o[4], s;
        for (k = 0; k < 2u; k++) {
            int32_t z = as_ap[k][(as_sp_w - AS_AP_N[k]) & 1023u], y = x - (z * 5 >> 3);
            y = as_clamp(y, -32767, 32767);
            as_ap[k][as_sp_w & 1023u] = (int16_t)y;
            x = z + (y * 5 >> 3);
        }
        for (k = 0; k < 4u; k++) {
            int32_t z = as_fdn[k][(as_sp_w - AS_FDN_N[k]) & 4095u];
            as_fdn_lp[k] += (z - as_fdn_lp[k]) * 5 / 8;                     /* the highs die first */
            o[k] = as_mulz(as_clamp(as_fdn_lp[k], -40000, 40000), g);
        }
        s = (o[0] + o[1] + o[2] + o[3]) / 2;    /* (a Householder matrix: every line feeds the others, no energy added) */
        for (k = 0; k < 4u; k++) as_fdn[k][as_sp_w & 4095u] = (int16_t)as_clamp((x >> 1) + o[k] - s, -32767, 32767);
        as_mixl[i] += o[0] - o[2]; as_mixr[i] += o[1] - o[3];
        as_sp_w++;
    }
}

/* ------------------------------------------------------------------------------------------------ the guard */
#define AS_CEIL 23196                           /* -3 dBFS: no peak ever passes it */
#define AS_LOOK 5u                              /* blocks the limiter looks ahead: 1.8 ms */
static int32_t as_g_hp[4], as_g_lo[2], as_g_hi, as_g_ms, as_g_lvl = 32768, as_g_gain = 32768;
static int32_t as_g_line[AS_LOOK][2u * AS_BLK], as_g_need[AS_LOOK];
static uint32_t as_g_at;
static volatile uint32_t as_peak;               /* the loudest peak since the meter last looked */
static volatile uint32_t as_turned;             /* how much the guard holds back now, percent */
static void as_guard(int32_t *out)
{
    uint32_t i, c, k, now = as_g_at, first;
    int32_t peak = 0, hpk = 0, g0, g1, dg, ms, th, gh, want;
    int64_t sum = 0;
    int32_t *line = as_g_line[now];
    /* 1) offset and rumble out (30 Hz, twice), the highs apart */
    for (i = 0; i < AS_BLK; i++)
        for (c = 0; c < 2u; c++) {
            int32_t x = as_clamp(c ? as_mixr[i] : as_mixl[i], -262143, 262143), h;
            as_g_hp[c] += (x * 256 - as_g_hp[c]) >> 8; x -= as_g_hp[c] >> 8;
            as_g_hp[2u + c] += (x * 256 - as_g_hp[2u + c]) >> 8; x -= as_g_hp[2u + c] >> 8;
            as_g_lo[c] += (x - as_g_lo[c]) >> 2;                           /* ~2 kHz */
            h = as_abs(x - as_g_lo[c]);
            if (h > hpk) hpk = h;
            line[2u * i + c] = x;
        }
    /* 2) harsh treble: the more there is, the more it is turned down (as the web version) */
    as_g_hi = hpk > as_g_hi ? hpk : as_g_hi - (as_g_hi >> 8);
    th = 5200;
    gh = as_g_hi > th ? (int32_t)(((uint32_t)th << 15) / (uint32_t)as_g_hi) : 32768;
    for (i = 0; i < AS_BLK && gh < 32768; i++)
        for (c = 0; c < 2u; c++) {               /* (a gentle one-pole shelf of its own, so no step between blocks) */
            static int32_t lo[2], gs = 32768;
            int32_t x = line[2u * i + c];
            gs += (gh - gs) >> 6;
            lo[c] += (x - lo[c]) >> 2;
            line[2u * i + c] = lo[c] + as_mul(x - lo[c], gs);
        }
    /* 3) steady loudness: too much for too long comes down, and slowly back up */
    for (i = 0; i < 2u * AS_BLK; i++) { int32_t x = line[i] >> 2; sum += (int64_t)x * x; }
    ms = (int32_t)(sum >> 7);                    /* (/32, /4) */
    i = (uint32_t)as_mul(as_clamp(as_g_hi, 0, 32767), gh) >> 2;
    ms += (int32_t)(i * i + (i * i >> 1));                /* treble counts for more, as it does to the ear */
    as_g_ms += (ms - as_g_ms) / 900;             /* 0.3 s */
    want = 32768;
    if (as_g_ms > 520000) {                      /* rms ~5800, -15 dBFS: want = sqrt(520000 / ms) by Newton, from the last */
        int32_t r = as_clamp(as_g_lvl, 3000, 32768);
        for (k = 0; k < 3u; k++) {
            int32_t q = (int32_t)(520000u / ((uint32_t)as_g_ms >> 12));   /* 520000 / ms, Q12 */
            r = (r + (int32_t)(((uint32_t)q << 18) / (uint32_t)r)) >> 1;    /* sqrt(q Q12 << 18) = Q15 */
        }
        want = as_clamp(r, 3000, 32768);
    }
    g0 = as_g_lvl;
    as_g_lvl += (want - as_g_lvl) / (want < as_g_lvl ? 400 : 4400);
    if (want < as_g_lvl && want - as_g_lvl > -400) as_g_lvl--;
    if (want > as_g_lvl) as_g_lvl++;
    for (i = 0; i < 2u * AS_BLK; i++) {
        int32_t x = as_mul(line[i], g0), a = as_abs(x);
        if (a > peak) peak = a;
        line[i] = x;
    }
    as_g_need[now] = peak > AS_CEIL - 8 ? (int32_t)(((uint32_t)(AS_CEIL - 8) << 15) / (uint32_t)peak) : 32768;
    /* 4) the limiter: the oldest block goes out; its gain ends where the coming peaks need it, eased in ahead of them */
    as_g_at = (now + 1u) % AS_LOOK;
    first = as_g_at;                            /* the oldest */
    g0 = as_g_gain;
    g1 = g0 + ((32768 - g0) >> 8) + (g0 < 32768 ? 1 : 0);
    if (g1 > 32768) g1 = 32768;
    if (as_g_need[first] < g1) g1 = as_g_need[first];
    for (k = 1; k < AS_LOOK; k++) {
        int32_t need = as_g_need[(first + k) % AS_LOOK], t = need < g0 ? g0 + (need - g0) / (int32_t)k : need;
        if (k == 1u) t = need;
        if (t < g1) g1 = t;
    }
    dg = (g1 - g0) / (int32_t)AS_BLK;
    line = as_g_line[first];
    peak = 0;
    for (i = 0; i < AS_BLK; i++)
        for (c = 0; c < 2u; c++) {
            int32_t x = as_clamp(as_mul(line[2u * i + c], g0 + dg * (int32_t)i), -AS_CEIL, AS_CEIL), a = as_abs(x);
            if (a > peak) peak = a;
            out[2u * i + c] = x;
        }
    as_g_gain = g1;
    if ((uint32_t)peak > as_peak) as_peak = (uint32_t)peak;
    as_turned = (uint32_t)(100 - (int32_t)((((int64_t)g1 * as_g_lvl >> 15) * gh >> 15) * 100 >> 15));
}

/* more voices sounding than there is time for: the quietest fades out in 1.5 ms (one a block) */
static void as_shed(void)
{
    as_voice_t *q = 0;
    uint32_t i, on = 0;
    for (i = 0; i < AS_NV; i++) {
        as_voice_t *v = &as_v[i];
        if (v->stage == V_OFF || v->fade || v->next) continue;
        on++;
        if (v->age > 8u && (!q || v->amp < q->amp)) q = v;
    }
    if (on > as_cap && q) { q->stage = V_REL; q->held = 0; q->off = 0; q->fade = 4; }
}

static void as_block(int32_t *out)              /* 16 stereo frames, everything */
{
    uint32_t i, on = 0;
    for (i = 0; i < AS_BLK; i++) as_mixl[i] = as_mixr[i] = as_sendc[i] = as_sends[i] = 0;
    as_shed();
    for (i = 0; i < AS_NV; i++) { as_voice_render(i); on += as_v[i].stage != V_OFF; }
    as_active = on;
    as_chorus();
    as_space();
    as_guard(out);
    as_clock++;
}
