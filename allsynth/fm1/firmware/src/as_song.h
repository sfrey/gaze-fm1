/* SPDX-License-Identifier: GPL-3.0-only */
/* The clock and everything that follows it, inside app_audio():
 *   the song      eight generative styles. It composes as it plays, one bar at a time, from a seed: a chord progression,
 *                 a two-bar tune that comes back changed, a bass and a kit
 *   the arpeggio  your held keys, one by one
 *   the sequence  up to 16 steps you record, with the sound you recorded them with */
#pragma once
#include "as_dsp.h"

typedef struct { uint8_t deg[4]; } as_prog_t;    /* four chords, as steps of the scale (0 = home) */
static const as_prog_t AS_PROG[8] = {{{0, 5, 3, 4}}, {{0, 3, 4, 0}}, {{5, 3, 0, 4}}, {{0, 2, 5, 3}}, {{3, 4, 2, 5}}, {{0, 5, 1, 4}}, {{0, 0, 5, 5}}, {{0, 4, 5, 3}}};
static const uint8_t AS_SCALE[2][7] = {{0, 2, 4, 5, 7, 9, 11}, {0, 2, 3, 5, 7, 8, 10}};   /* major, minor */
static const uint8_t AS_PENTA[2][5] = {{0, 2, 4, 7, 9}, {0, 3, 5, 7, 10}};

/* the plan: which parts play in each four bars. Bits: 1 bass, 2 chords, 4 tune, 8 drums, 16 the pad takes the chords */
static const uint8_t AS_PLAN[3][10] = {
    {2, 2 | 8, 1 | 2 | 8, 1 | 2 | 4 | 8, 1 | 2 | 4 | 8, 1 | 16 | 8, 16 | 4, 1 | 2 | 4 | 8, 1 | 2 | 4 | 8, 2 | 4},     /* a song */
    {16, 16 | 4, 1 | 16, 1 | 16 | 4, 1 | 2 | 16 | 4, 2 | 16, 1 | 2 | 16, 1 | 2 | 16 | 4, 16 | 4, 16},                 /* drifting */
    {2 | 8, 1 | 2 | 8, 1 | 2 | 4 | 8, 1 | 2 | 4 | 8, 2 | 16, 16 | 4, 1 | 2 | 8, 1 | 2 | 4 | 8, 1 | 2 | 4 | 8, 1 | 2}, /* for dancing */
};

/* a style. Rhythms are bits, the first sixteenth lowest; two masks where odd and even bars differ */
enum { CH_BLOCK, CH_ROLL };                      /* chords together, or one note a hit */
typedef struct {
    const char *name;
    uint8_t bpm, bpm_more, swing, steps, minor, plan;   /* swing: 24ths of a step late; minor: percent */
    uint16_t kick[2], snare, clap, hat, open, perc;
    uint8_t perc_note;
    uint16_t bass, bass_maybe, bass_alt, bass_walk;     /* the root; most of the time; the fifth or octave; towards the next chord */
    uint8_t bass_len;                                   /* sixteenths */
    uint16_t ch, ch_maybe;
    uint8_t ch_mode, ch_len, ch_long;                   /* (the hit on one rings for ch_long) */
    uint8_t every, strong, weak, tune_len;              /* the tune: a note each 1 or 2 sixteenths; how likely, percent */
    as_patch_t p_bass, p_chords, p_pad, p_kit, p_tune[2];
} as_style_t;
#define B1(a) (1u << (a))
#define B2(a, b) (B1(a) | B1(b))
#define B4(a, b, c, d) (B2(a, b) | B2(c, d))
#define EV8 0x5555u                              /* every eighth */
#define OFF8 B4(2, 6, 10, 14)                    /* the off beats */
#define AS_NSTYLES 8u
static const as_style_t AS_STYLE[AS_NSTYLES] = {
    {"CAFE", 70, 17, 4, 16, 55, 0, {B2(0, 7), B2(0, 10)}, B2(4, 12), 0, EV8, B1(14), 0xAAAAu, 44, B1(0), B1(7), B1(10), B1(14), 3,
     B1(0), B2(7, 10), CH_BLOCK, 4, 11, 2, 72, 42, 3,
     {K_ANALOG, 60, 34, 6, 60, 0, 6, 2, 90, 74, 0}, {K_FM, 20, 40, 26, 74, 60, 44, 0, 20, 52, 0}, {K_VOICE, 60, 50, 40, 90, 50, 80, 78, 110, 46, 0},
     {K_DRUMS, 60, 56, 60, 60, 0, 14, 0, 0, 72, 0}, {{K_MODAL, 10, 60, 10, 70, 20, 60, 0, 0, 80, 0}, {K_PLUCK, 70, 66, 10, 80, 30, 56, 0, 0, 80, 0}}},
    {"DAWN", 56, 14, 0, 16, 40, 1, {0, 0}, 0, 0, 0, 0, 0, 44, B1(0), 0, 0, 0, 14,
     B4(0, 3, 6, 9) | B1(12), 0, CH_ROLL, 5, 6, 2, 40, 16, 6,
     {K_ANALOG, 20, 30, 10, 100, 20, 40, 40, 110, 62, 0}, {K_MODAL, 50, 46, 20, 110, 90, 90, 0, 0, 44, 0, 0, 0, 0, 0, FX_ECHO}, {K_WAVE, 60, 44, 70, 110, 90, 100, 96, 120, 52, 0},
     {K_DRUMS, 60, 56, 60, 60, 0, 60, 0, 0, 60, 0}, {{K_VOICE, 20, 50, 40, 90, 40, 100, 70, 110, 44, 0}, {K_FM, 84, 40, 10, 110, 80, 100, 0, 0, 44, 0, 0, 0, 0, 0, FX_ECHO}}},
    {"CLUB", 118, 11, 1, 16, 75, 2, {B4(0, 4, 8, 12), B4(0, 4, 8, 12)}, 0, B2(4, 12), 0xAAAAu, OFF8, B2(7, 15), 37, B2(2, 6), B1(14), B1(10), 0, 2,
     B2(3, 6) | B1(11), B1(14), CH_BLOCK, 1, 2, 1, 40, 22, 1,
     {K_ANALOG, 100, 40, 0, 40, 0, 0, 0, 90, 74, 0}, {K_SUPER, 60, 66, 10, 50, 40, 40, 0, 60, 62, 0}, {K_SUPER, 90, 40, 40, 90, 40, 70, 70, 110, 52, 0},
     {K_DRUMS, 56, 70, 70, 56, 0, 8, 0, 0, 96, 0}, {{K_WAVE, 88, 80, 30, 50, 70, 40, 0, 50, 60, 0, 0, 0, 0, 0, FX_ECHO}, {K_FM, 40, 50, 0, 46, 70, 40, 0, 20, 66, 0, 0, 0, 0, 0, FX_ECHO}}},
    {"ARCADE", 120, 20, 0, 16, 35, 0, {B2(0, 8), B4(0, 6, 8, 11)}, B2(4, 12), 0, EV8, 0, 0, 44, EV8 & 0x0F0Fu, 0, EV8 & 0xF0F0u, 0, 2,
     0xFFFFu, 0, CH_ROLL, 1, 1, 2, 88, 62, 2,
     {K_CHIP, 0, 90, 0, 40, 0, 0, 0, 127, 100, 0}, {K_CHIP, 60, 70, 0, 20, 30, 20, 0, 30, 46, 0, 0, 0, 0, 0, FX_ECHO}, {K_CHIP, 35, 60, 30, 70, 40, 40, 30, 110, 34, 0},
     {K_DRUMS, 90, 80, 70, 30, 60, 0, 0, 0, 96, 0, 0, 0, 0, 0, FX_CRUSH}, {{K_CHIP, 90, 90, 20, 60, 50, 20, 0, 90, 66, 1, 0, 0, 0, 0, FX_ECHO}, {K_CHIP, 40, 90, 24, 60, 50, 20, 0, 90, 66, 1, 0, 0, 0, 0, FX_ECHO}}},
    {"PULSES", 100, 16, 0, 16, 40, 1, {0, 0}, 0, 0, 0, 0, 0, 44, B1(0), 0, B1(8), 0, 7,
     B4(0, 2, 3, 5) | B4(7, 8, 10, 12) | B1(14), B2(6, 15), CH_ROLL, 2, 2, 1, 56, 40, 2,
     {K_BOWED, 40, 40, 10, 70, 10, 40, 30, 110, 66, 0}, {K_MODAL, 10, 60, 0, 64, 0, 50, 0, 0, 70, 0}, {K_VOICE, 10, 40, 20, 80, 40, 80, 70, 110, 40, 0},
     {K_DRUMS, 60, 56, 60, 60, 0, 20, 0, 0, 60, 0}, {{K_MODAL, 32, 60, 20, 70, 0, 60, 0, 0, 62, 0}, {K_PLUCK, 50, 80, 0, 70, 0, 50, 0, 0, 76, 0}}},
    {"WALTZ", 88, 22, 1, 12, 60, 0, {B1(0), B1(0)}, 0, 0, B2(4, 8), 0, B1(10), 40, B1(0), 0, 0, B1(8), 4,
     B2(4, 8), 0, CH_BLOCK, 3, 3, 2, 80, 46, 4,
     {K_BOWED, 30, 40, 10, 40, 0, 40, 6, 100, 78, 0}, {K_PLUCK, 50, 60, 0, 60, 0, 50, 0, 0, 90, 0}, {K_BOWED, 60, 50, 40, 90, 50, 80, 70, 110, 44, 0},
     {K_DRUMS, 50, 40, 40, 50, 0, 30, 0, 0, 46, 0}, {{K_BOWED, 70, 70, 60, 70, 10, 70, 30, 120, 86, 1}, {K_MODAL, 32, 60, 30, 90, 0, 60, 0, 0, 70, 0}}},
    {"DUB", 66, 12, 2, 16, 85, 2, {B1(8), B1(8)}, B1(8), 0, OFF8 | EV8, 0, B1(13), 37, B2(0, 3), B1(6), B1(10), B1(14), 3,
     OFF8 & 0x4444u, 0, CH_BLOCK, 1, 1, 2, 34, 18, 2,
     {K_ANALOG, 6, 40, 0, 60, 0, 0, 2, 110, 92, 0}, {K_FM, 4, 60, 0, 30, 90, 40, 0, 60, 60, 0, 0, 0, 0, 0, FX_ECHO}, {K_WAVE, 40, 30, 60, 100, 70, 90, 80, 110, 50, 0},
     {K_DRUMS, 50, 50, 50, 60, 40, 24, 0, 0, 80, 0, 0, 0, 0, 0, FX_ECHO}, {{K_FM, 72, 50, 20, 60, 100, 50, 10, 90, 56, 0, 0, 0, 0, 0, FX_ECHO}, {K_PLUCK, 90, 60, 0, 60, 100, 50, 0, 0, 76, 0, 0, 0, 0, 0, FX_ECHO}}},
    {"NEON", 84, 24, 0, 16, 80, 0, {B2(0, 8), B2(0, 10)}, B2(4, 12), 0, EV8, 0, 0, 44, EV8 & 0x3333u, 0, EV8 & 0xCCCCu, 0, 2,
     B1(0), 0, CH_BLOCK, 14, 14, 2, 66, 34, 4,
     {K_ANALOG, 60, 46, 0, 40, 0, 0, 0, 70, 74, 0}, {K_SUPER, 80, 54, 30, 80, 40, 60, 30, 110, 56, 0}, {K_SUPER, 110, 40, 60, 100, 50, 90, 80, 110, 50, 0},
     {K_DRUMS, 50, 60, 60, 76, 0, 50, 0, 0, 80, 0}, {{K_ANALOG, 120, 70, 40, 70, 70, 60, 6, 100, 42, 0, 0, 0, 0, 0, FX_ECHO}, {K_FM, 52, 60, 10, 60, 70, 60, 10, 100, 66, 0, 0, 0, 0, 0, FX_ECHO}}},
};

/* what the main loop asks, what the song says back */
static volatile uint8_t as_sg_on, as_sg_req, as_sg_bar, as_sg_sect, as_sg_root, as_sg_chord, as_sg_minor;   /* req: 1 play a new one, 2 stop, 3 go on */
static volatile uint8_t as_sg_level = 100, as_sg_want, as_sg_style;      /* want: 0 any style, else 1 + the one */
static volatile uint32_t as_sg_seed = 1;
static uint32_t as_sg_rng, as_sg_acc, as_sg_step, as_sg_bars, as_tick;   /* as_tick: sixteenths since the clock began */
static int8_t as_sg_motif[16];                  /* a step of the pentatonic per place; -1: a rest */
static uint8_t as_sg_prog, as_sg_tune;

static uint32_t as_sg_rand(uint32_t n)
{
    uint32_t x = as_sg_rng;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    as_sg_rng = x;
    return (x >> 8) % n;
}
static const char *as_sg_section(void)
{
    uint32_t i = as_sg_sect, p = AS_PLAN[AS_STYLE[as_sg_style].plan][i];
    return i == 0u ? "INTRO" : i == 9u ? "OUTRO" : p & 4u ? "TUNE" : p & 16u ? "PAD" : p & 1u ? "GROOVE" : "BEAT";
}
static void as_sg_new_motif(const as_style_t *t)
{
    uint32_t i;
    int32_t at = 5 + (int32_t)as_sg_rand(4);
    for (i = 0; i < 16u; i++) {
        at += (int32_t)as_sg_rand(5) - 2;
        at = at < 2 ? 3 : at > 11 ? 10 : at;
        as_sg_motif[i] = (int8_t)(as_sg_rand(100) < (i % 4u == 0u ? t->strong : t->weak) && i % 8u != 7u ? at : -1);
    }
    as_sg_motif[0] = (int8_t)(5 * (at / 5));     /* begins at home */
}
static void as_sg_begin(void)
{
    const as_style_t *t;
    static uint32_t last;
    uint32_t was = as_sg_style, n;
    as_sg_rng = as_sg_seed * 2654435761u ^ 0x5A17C0DEu;
    if (!as_sg_rng) as_sg_rng = 1;
    as_sg_rand(2);
    n = as_sg_rand(AS_NSTYLES);
    if (as_sg_seed == last) n = was;             /* (the same song again) */
    else if (last && n == was) n = (n + 1u) % AS_NSTYLES;   /* (never the same style twice running, unless you chose it) */
    last = as_sg_seed;
    if (as_sg_want) n = (as_sg_want - 1u) % AS_NSTYLES;
    as_sg_style = (uint8_t)n;
    t = &AS_STYLE[n];
    as_sg_root = (uint8_t)as_sg_rand(12);
    as_sg_minor = (uint8_t)(as_sg_rand(100) < t->minor);
    as_sg_prog = (uint8_t)as_sg_rand(8);
    as_sg_tune = (uint8_t)as_sg_rand(2);
    as_bpm = (uint8_t)(t->bpm + as_sg_rand(t->bpm_more));
    as_part[P_BASS] = t->p_bass; as_part[P_CHORDS] = t->p_chords; as_part[P_DRUMS] = t->p_kit;
    as_part[P_TUNE] = t->p_tune[as_sg_tune];
    as_sg_new_motif(t);
    as_sg_acc = 0; as_sg_step = 0; as_sg_bars = 0; as_sg_bar = 0; as_sg_sect = 0; as_tick = 0;
}
static uint32_t as_sg_deg(int32_t d, uint32_t from)   /* a step of the scale -> a note at or above "from" */
{
    uint32_t n = as_sg_root + AS_SCALE[as_sg_minor][d % 7] + 12u * (uint32_t)(d / 7);
    while (n < from) n += 12u;
    while (n >= from + 12u) n -= 12u;
    return n;
}

static void as_sg_play16(uint32_t st, uint32_t len)   /* one sixteenth of the bar; len: its length in blocks */
{
    const as_style_t *t = &AS_STYLE[as_sg_style];
    uint32_t sect = (as_sg_bars / 4u) % 10u, plan = AS_PLAN[t->plan][sect], bar = as_sg_bars % 4u, i, hit = 1u << st;
    uint32_t deg = AS_PROG[as_sg_prog].deg[bar], lv = as_sg_level, next = AS_PROG[as_sg_prog].deg[(bar + 1u) & 3u];
#define VEL(x) ((x) * lv / 127u)
    if (st == 0u) { as_sg_sect = (uint8_t)sect; as_sg_bar = (uint8_t)(as_sg_bars & 127u); as_sg_chord = (uint8_t)deg; }
    if (!lv) return;
    if ((plan & 16u) && st == 0u) {              /* the pad: three notes for the whole bar */
        if (!(plan & 2u)) as_part[P_CHORDS] = t->p_pad;
        if (!(plan & 2u) || bar == 0u)
            for (i = 0; i < 3u; i++) as_note_on(P_CHORDS, as_sg_deg((int32_t)(deg + 2u * i), 57u), VEL(70u), len * (t->steps - 1u));
    }
    if (plan & 2u) {
        uint32_t on = (t->ch & hit) != 0u || ((t->ch_maybe & hit) && as_sg_rand(2)), l = len * (st ? t->ch_len : t->ch_long);
        if (st == 0u) as_part[P_CHORDS] = t->p_chords;
        if (on && t->ch_mode == CH_BLOCK) {      /* a seventh chord; the root is left to the bass */
            for (i = 0; i < 4u; i++)
                if (i || !(plan & 1u))
                    as_note_on(P_CHORDS, as_sg_deg((int32_t)(deg + 2u * i), 57u - (i == 3u ? 2u : 0u)), VEL((st ? 60u : 82u) + as_sg_rand(12)), l);
        } else if (on) {                         /* rolling up and down the chord */
            static const uint8_t UP[6] = {0, 2, 4, 7, 4, 2};
            uint32_t d = UP[(st + as_sg_bars * t->steps) % 6u];
            as_note_on(P_CHORDS, as_sg_deg((int32_t)(deg + d % 7u), 60u) + (d >= 7u ? 12u : 0u), VEL((st & 3u ? 62u : 80u) + as_sg_rand(10)), l);
        }
    }
    if (plan & 1u) {
        uint32_t root = as_sg_deg((int32_t)deg, 33u), l = len * t->bass_len;
        if (t->bass & hit) as_note_on(P_BASS, root, VEL(st ? 92u : 104u), l);
        else if ((t->bass_maybe & hit) && as_sg_rand(4)) as_note_on(P_BASS, root, VEL(84u), l);
        else if (t->bass_alt & hit) as_note_on(P_BASS, as_sg_rand(3) && !(t->bass_alt & (t->bass_alt - 1u)) ? root + 7u : root + 12u, VEL(88u), l);
        else if ((t->bass_walk & hit) && as_sg_rand(2)) as_note_on(P_BASS, as_sg_deg((int32_t)next + 6, 33u), VEL(78u), len * 2u);
    }
    if ((plan & 4u) && st % t->every == 0u) {    /* the tune: two bars, then again with something changed */
        uint32_t half = t->steps / t->every, at = ((bar & 1u) * half + st / t->every) & 15u;
        int32_t n = as_sg_motif[at];
        if (bar >= 2u && at >= half * 3u / 2u && as_sg_rand(2)) n = n < 0 ? 5 + (int32_t)as_sg_rand(5) : n + 1;
        if (n >= 0) as_note_on(P_TUNE, 60u + as_sg_root % 12u - (as_sg_root > 6u ? 12u : 0u) + AS_PENTA[as_sg_minor][n % 5] + 12u * (uint32_t)(n / 5), VEL(72u + as_sg_rand(24) + (st == 0u ? 14u : 0u)), len * t->tune_len);
    }
    if (plan & 8u) {                             /* the kit: kick C, snare D, clap D#, hats F# and A# */
        if ((t->kick[bar & 1u] & hit) || (st == 15u && !as_sg_rand(5))) as_note_on(P_DRUMS, 36u, VEL(st % 4u ? 86u : 108u), 2u);
        if (t->snare & hit) as_note_on(P_DRUMS, 38u, VEL(92u), 2u);
        if (t->clap & hit) as_note_on(P_DRUMS, 39u, VEL(84u), 2u);
        if (st == 14u && bar == 3u && t->snare) as_note_on(P_DRUMS, 38u, VEL(48u), 2u);
        if ((t->open & hit) && (t->clap || (bar & 1u))) as_note_on(P_DRUMS, 46u, VEL(60u), 2u);
        else if (t->hat & hit) as_note_on(P_DRUMS, 42u, VEL((st & 3u ? 58u : 44u) + as_sg_rand(12)), 2u);
        if ((t->perc & hit) && !as_sg_rand(t->perc == 0xAAAAu ? 6u : 2u)) as_note_on(P_DRUMS, t->perc_note, VEL(t->perc_note == 44u ? 34u : 54u), 2u);
    }
#undef VEL
}

/* ------------------------------------------------------------------------------------------------ the arpeggio */
enum { ARP_OFF, ARP_UP, ARP_DOWN, ARP_BOTH, ARP_RANDOM, ARP_CHORD, ARP_COUNT };
enum { RT_4, RT_8, RT_16, RT_32, RT_COUNT };    /* a quarter .. a thirty-second */
static volatile uint8_t as_arp_mode, as_arp_last = ARP_UP, as_arp_rate = RT_16, as_arp_oct, as_arp_latch;   /* oct: 0..2 more octaves */
static uint8_t as_arp_n[16], as_arp_cnt;        /* the keys, lowest first */
static uint32_t as_arp_down[4], as_arp_at;
static uint8_t as_arp_was;

static void as_arp_drop(uint32_t i) { as_arp_cnt--; for (; i < as_arp_cnt; i++) as_arp_n[i] = as_arp_n[i + 1u]; }
static uint32_t as_arp_keys(void) { return as_arp_down[0] | as_arp_down[1] | as_arp_down[2] | as_arp_down[3]; }
static void as_arp_key(uint32_t on, uint32_t note)
{
    uint32_t i, j;
    if (on) {
        if (as_arp_latch && !as_arp_keys()) as_arp_cnt = 0;                 /* (held: new keys begin a new chord) */
        as_arp_down[note >> 5 & 3u] |= 1u << (note & 31u);
        for (i = 0; i < as_arp_cnt && as_arp_n[i] < note; i++) {}
        if ((i < as_arp_cnt && as_arp_n[i] == note) || as_arp_cnt >= 16u) return;
        for (j = as_arp_cnt; j > i; j--) as_arp_n[j] = as_arp_n[j - 1u];
        as_arp_n[i] = (uint8_t)note; as_arp_cnt++;
    } else {
        as_arp_down[note >> 5 & 3u] &= ~(1u << (note & 31u));
        if (as_arp_latch && as_arp_mode) return;
        for (i = 0; i < as_arp_cnt; i++) if (as_arp_n[i] == note) { as_arp_drop(i); break; }
    }
}
static void as_arp_tidy(void)                    /* when "hold" goes off, only the keys still down stay */
{
    uint32_t i = 0;
    if (as_arp_latch && as_arp_mode) return;
    while (i < as_arp_cnt) if (as_arp_down[as_arp_n[i] >> 5 & 3u] >> (as_arp_n[i] & 31u) & 1u) i++; else as_arp_drop(i);
}
static void as_arp_play(uint32_t len)            /* one note of it; len: blocks until the next */
{
    uint32_t n = as_arp_cnt, all = n * (as_arp_oct + 1u), i, k, note;
    if (!n) { as_arp_at = 0; return; }
    if (as_arp_mode == ARP_CHORD) {
        for (i = 0; i < n && i < 5u; i++) as_note_on(P_LIVE, as_arp_n[i] + 12u * (as_arp_at % (as_arp_oct + 1u)), 92, len * 3u / 4u + 1u);
        as_arp_at++;
        return;
    }
    i = as_arp_at++;
    k = as_arp_mode == ARP_DOWN ? all - 1u - i % all : i % all;
    if (as_arp_mode == ARP_RANDOM) k = (uint32_t)(as_noise() + 32768) % all;
    if (as_arp_mode == ARP_BOTH && all > 1u) { k = i % (2u * all - 2u); if (k >= all) k = 2u * all - 2u - k; }
    note = as_arp_n[k % n] + 12u * (k / n);
    as_note_on(P_LIVE, note > 120u ? note - 12u : note, 96, len * 3u / 4u + 1u);
}

/* ------------------------------------------------------------------------------------------------ the sequence */
#define SEQ_STEPS 16u
#define SEQ_NOTES 4u
typedef struct {
    uint8_t len, rate, gate, change;            /* steps used; RT_...; how long a note, how often one is changed: 0..127 */
    int8_t key;                                 /* semitones up or down */
    uint8_t n[SEQ_STEPS][SEQ_NOTES];            /* notes (0: none) */
    as_patch_t p;                               /* the sound it was recorded with */
} as_seq_t;
static as_seq_t as_seq = {0, RT_8, 80, 0, 0, {{0}}, {0}};
static volatile uint8_t as_seq_on, as_seq_at;   /* at: the step now */
static uint32_t as_seq_i;
static uint8_t as_seq_was;
static void as_seq_play(uint32_t len)
{
    uint32_t i, at, l = len * (as_seq.gate + 6u) / 100u + 1u;
    if (!as_seq.len) return;
    at = as_seq_i++ % as_seq.len;
    as_seq_at = (uint8_t)at;
    for (i = 0; i < SEQ_NOTES; i++) {
        int32_t n = as_seq.n[at][i];
        if (!n) continue;
        n += as_seq.key;
        if ((uint32_t)(as_noise() + 32768) >> 9 < as_seq.change) {           /* (0..127) another octave, a neighbour's note, or a rest */
            uint32_t r = (uint32_t)(as_noise() + 32768) >> 8 & 3u;
            if (r == 0u) continue;
            if (r == 1u) n += 12;
            else if (r == 2u) n -= 12;
            else { uint32_t o = as_seq.n[(uint32_t)(as_noise() + 32768) % as_seq.len][0]; if (o) n = (int32_t)o + as_seq.key; }
        }
        as_note_on(P_SEQ, (uint32_t)as_clamp(n, 1, 126), i ? 84u : 98u, l);
    }
}

/* ------------------------------------------------------------------------------------------------ the clock */
static void as_song_block(void)
{
    uint32_t p, req = as_sg_req, step16, dur, swing, half, len, arp;
    if (req) {
        as_sg_req = 0;
        for (p = P_BASS; p <= P_DRUMS; p++) as_part_off(p);
        as_sg_on = 0;
        if (req == 1u) { as_sg_begin(); as_sg_on = 1; as_seq_i = 0; }
    }
    if (as_arp_mode && !as_arp_was) { as_part_off(P_LIVE); as_arp_at = 0; }
    as_arp_was = as_arp_mode;
    as_arp_tidy();
    if (as_seq_on != as_seq_was) { as_part_off(P_SEQ); as_seq_i = 0; as_seq_was = as_seq_on; }
    arp = as_arp_mode && as_arp_cnt;
    if (!as_sg_on && !as_seq_on && !arp) { as_sg_acc = 0; as_sg_step = 0; as_tick = 0; as_arp_at = 0; return; }

    /* a sixteenth in 1/256 blocks: 44100 * 60 / bpm / 4 / 16 frames; the off ones come late (swing) */
    step16 = 10584000u / as_bpm;
    swing = as_sg_on ? step16 * AS_STYLE[as_sg_style].swing / 24u : 0u;
    dur = as_tick & 1u ? step16 - swing : step16 + swing;
    len = step16 >> 8;
    if (as_sg_acc < 256u) {                      /* (this step has just begun) */
        if (as_sg_on) as_sg_play16(as_sg_step, len);
        p = as_tick;
        if (arp && (as_arp_rate == RT_32 || p % (4u >> as_arp_rate) == 0u)) as_arp_play(as_arp_rate == RT_32 ? len / 2u : len * (4u >> as_arp_rate));
        if (as_seq_on && (as_seq.rate == RT_32 || p % (4u >> as_seq.rate) == 0u)) as_seq_play(as_seq.rate == RT_32 ? len / 2u : len * (4u >> as_seq.rate));
    }
    half = dur / 2u;
    if (as_sg_acc >= half && as_sg_acc - half < 256u) {
        if (arp && as_arp_rate == RT_32) as_arp_play(len / 2u);
        if (as_seq_on && as_seq.rate == RT_32) as_seq_play(len / 2u);
    }
    as_sg_acc += 256u;
    if (as_sg_acc >= dur) {
        as_sg_acc -= dur;
        if (as_sg_acc >= 256u) as_sg_acc = 255u;
        as_tick++;
        if (as_sg_on && ++as_sg_step >= AS_STYLE[as_sg_style].steps) {
            as_sg_step = 0;
            as_sg_bars++;
            if (as_sg_bars % 40u == 0u) {        /* round again: new chords, a new tune, the other instrument */
                as_sg_prog = (uint8_t)as_sg_rand(8);
                as_sg_tune ^= 1u;
                as_part[P_TUNE] = AS_STYLE[as_sg_style].p_tune[as_sg_tune];
                as_sg_new_motif(&AS_STYLE[as_sg_style]);
            }
        }
    }
}
