/* SPDX-License-Identifier: GPL-3.0-only */
/* One generative song style: slow, warm and swung. It composes as it plays, one bar at a time, from a seed: a chord
 * progression, a two-bar tune that comes back changed, a bass and a kit. Runs inside app_audio(). */
#pragma once
#include "as_dsp.h"

typedef struct { uint8_t deg[4]; } as_prog_t;    /* four chords, as steps of the scale (0 = home) */
static const as_prog_t AS_PROG[6] = {{{0, 5, 3, 4}}, {{0, 3, 4, 0}}, {{5, 3, 0, 4}}, {{0, 2, 5, 3}}, {{3, 4, 2, 5}}, {{0, 5, 1, 4}}};
static const uint8_t AS_SCALE[2][7] = {{0, 2, 4, 5, 7, 9, 11}, {0, 2, 3, 5, 7, 8, 10}};   /* major, minor */
static const uint8_t AS_PENTA[2][5] = {{0, 2, 4, 7, 9}, {0, 3, 5, 7, 10}};

/* the bar-by-bar plan: which parts play in each four bars. Bits: 1 bass, 2 chords, 4 tune, 8 drums, 16 the choir takes the chords */
static const uint8_t AS_PLAN[10] = {2, 2 | 8, 1 | 2 | 8, 1 | 2 | 4 | 8, 1 | 2 | 4 | 8, 1 | 16 | 8, 16 | 4, 1 | 2 | 4 | 8, 1 | 2 | 4 | 8, 2 | 4};
static const char *const AS_SECTION[10] = {"INTRO", "BEAT IN", "BASS IN", "TUNE", "TUNE", "CHOIR", "BREAK", "TUNE", "TUNE", "OUTRO"};

static const as_patch_t AS_P_BASS = {K_ANALOG, 60, 34, 6, 60, 0, 6, 2, 90, 74, 0};
static const as_patch_t AS_P_EPIANO = {K_FM, 20, 40, 26, 74, 60, 44, 0, 20, 52, 0};
static const as_patch_t AS_P_CHOIR = {K_VOICE, 60, 50, 40, 90, 50, 80, 78, 110, 46, 0};
static const as_patch_t AS_P_KIT = {K_DRUMS, 60, 56, 60, 60, 0, 14, 0, 0, 72, 0};
static const as_patch_t AS_P_TUNES[3] = {
    {K_MODAL, 10, 60, 10, 70, 20, 60, 0, 0, 80, 0},                     /* marimba */
    {K_PLUCK, 70, 66, 10, 80, 30, 56, 0, 0, 80, 0},                      /* harp */
    {K_MODAL, 30, 60, 50, 90, 10, 70, 0, 0, 74, 0},                      /* vibraphone */
};

/* what the main loop asks, what the song says back */
static volatile uint8_t as_sg_on, as_sg_req, as_sg_bar, as_sg_sect, as_sg_root, as_sg_chord, as_sg_minor;   /* req: 1 play, 2 stop, 3 a new one */
static volatile uint8_t as_sg_level = 100, as_bpm = 78;
static volatile uint32_t as_sg_seed = 1;
static uint32_t as_sg_rng, as_sg_acc, as_sg_step, as_sg_bars;
static int8_t as_sg_motif[16];                  /* a step of the pentatonic per eighth note; -1: a rest */
static uint8_t as_sg_prog, as_sg_tune;

static uint32_t as_sg_rand(uint32_t n)
{
    uint32_t x = as_sg_rng;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    as_sg_rng = x;
    return (x >> 8) % n;
}
static void as_sg_new_motif(void)
{
    uint32_t i;
    int32_t at = 5 + (int32_t)as_sg_rand(4);
    for (i = 0; i < 16u; i++) {
        uint32_t strong = i % 4u == 0u;
        at += (int32_t)as_sg_rand(5) - 2;
        at = at < 2 ? 3 : at > 11 ? 10 : at;
        as_sg_motif[i] = (int8_t)(as_sg_rand(100) < (strong ? 72u : 42u) && i % 8u != 7u ? at : -1);
    }
    as_sg_motif[0] = (int8_t)(5 * (at / 5));     /* begins at home */
}
static void as_sg_begin(void)
{
    as_sg_rng = as_sg_seed * 2654435761u ^ 0x5A17C0DEu;
    if (!as_sg_rng) as_sg_rng = 1;
    as_sg_rand(2);
    as_sg_root = (uint8_t)as_sg_rand(12);
    as_sg_minor = (uint8_t)(as_sg_rand(100) < 55u);
    as_sg_prog = (uint8_t)as_sg_rand(6);
    as_sg_tune = (uint8_t)as_sg_rand(3);
    as_bpm = (uint8_t)(70u + as_sg_rand(17));
    as_part[P_BASS] = AS_P_BASS; as_part[P_CHORDS] = AS_P_EPIANO; as_part[P_DRUMS] = AS_P_KIT;
    as_part[P_TUNE] = AS_P_TUNES[as_sg_tune];
    as_sg_new_motif();
    as_sg_acc = 0; as_sg_step = 0; as_sg_bars = 0; as_sg_bar = 0; as_sg_sect = 0;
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
    uint32_t sect = (as_sg_bars / 4u) % 10u, plan = AS_PLAN[sect], bar = as_sg_bars % 4u, i;
    uint32_t deg = AS_PROG[as_sg_prog].deg[bar], lv = as_sg_level;
#define VEL(x) ((x) * lv / 127u)
    if (!lv) return;
    if (st == 0u) {
        as_sg_sect = (uint8_t)sect; as_sg_bar = (uint8_t)(as_sg_bars & 127u);
        as_sg_chord = (uint8_t)deg;
        if (bar == 0u) as_part[P_CHORDS] = plan & 16u ? AS_P_CHOIR : AS_P_EPIANO;
    }
    if (plan & 18u) {                            /* the chords: on one, and an answer off the beat */
        uint32_t choir = plan & 16u, hit = choir ? st == 0u : st == 0u || (st == 7u && as_sg_rand(3)) || (st == 10u && !as_sg_rand(3));
        if (hit)
            for (i = 0; i < 4u; i++)             /* a seventh chord; the root is left to the bass */
                if (choir ? i != 3u : i || !(plan & 1u))
                    as_note_on(P_CHORDS, as_sg_deg((int32_t)(deg + 2u * i), 57u - (i == 3u ? 2u : 0u)), VEL(choir ? 70u : (st ? 58u : 82u) + as_sg_rand(12)), choir ? len * 15u : st ? len * 4u : len * 11u);
    }
    if (plan & 1u) {                             /* the bass: the root, a push, now and then a walk */
        uint32_t root = as_sg_deg((int32_t)deg, 33u);
        if (st == 0u) as_note_on(P_BASS, root, VEL(104u), len * 5u);
        else if (st == 7u && as_sg_rand(4)) as_note_on(P_BASS, root, VEL(84u), len * 2u);
        else if (st == 10u) as_note_on(P_BASS, as_sg_rand(3) ? root + 7u : root + 12u, VEL(88u), len * 3u);
        else if (st == 14u && as_sg_rand(2)) as_note_on(P_BASS, as_sg_deg((int32_t)AS_PROG[as_sg_prog].deg[(bar + 1u) & 3u] + 6, 33u), VEL(78u), len * 2u);
    }
    if ((plan & 4u) && !(st & 1u)) {             /* the tune: two bars, then again with something changed */
        uint32_t at = (bar & 1u) * 8u + st / 2u;
        int32_t n = as_sg_motif[at];
        if (bar >= 2u && at >= 12u && as_sg_rand(2)) n = n < 0 ? 5 + (int32_t)as_sg_rand(5) : n + 1;
        if (n >= 0) as_note_on(P_TUNE, 60u + as_sg_root % 12u - (as_sg_root > 6u ? 12u : 0u) + AS_PENTA[as_sg_minor][n % 5] + 12u * (uint32_t)(n / 5), VEL(72u + as_sg_rand(24) + (st == 0u ? 14u : 0u)), len * 3u);
    }
    if (plan & 8u) {                             /* the kit: kick C, snare D, hats F# and A# */
        if (st == 0u || st == 7u + (bar & 1u) * 3u || (st == 15u && !as_sg_rand(5))) as_note_on(P_DRUMS, 36u, VEL(st ? 86u : 108u), 2u);
        if (st == 4u || st == 12u) as_note_on(P_DRUMS, 38u, VEL(92u), 2u);
        if (st == 14u && bar == 3u) as_note_on(P_DRUMS, 38u, VEL(48u), 2u);
        if (!(st & 1u)) as_note_on(P_DRUMS, st == 14u && (bar & 1u) ? 46u : 42u, VEL((st & 3u ? 60u : 44u) + as_sg_rand(12)), 2u);
        else if (!as_sg_rand(6)) as_note_on(P_DRUMS, 44u, VEL(34u), 2u);
    }
#undef VEL
}

static void as_song_block(void)
{
    uint32_t p, req = as_sg_req, step16, dur;
    if (req) {
        as_sg_req = 0;
        for (p = P_BASS; p <= P_DRUMS; p++) as_part_off(p);
        if (req == 2u) { as_sg_on = 0; return; }
        as_sg_begin();
        as_sg_on = 1;
    }
    if (!as_sg_on) return;
    /* a sixteenth in 1/256 blocks: 44100 * 60 / bpm / 4 / 16 frames; the off ones come late (swing) */
    step16 = 10584000u / as_bpm;
    dur = as_sg_step & 1u ? step16 - step16 / 6u : step16 + step16 / 6u;
    if (as_sg_acc < 256u) {                      /* (this step has just begun) */
        as_sg_play16(as_sg_step & 15u, step16 >> 8);
    }
    as_sg_acc += 256u;
    if (as_sg_acc >= dur) {
        as_sg_acc -= dur;
        if (as_sg_acc >= 256u) as_sg_acc = 255u;
        if ((++as_sg_step & 15u) == 0u) {
            as_sg_bars++;
            if (as_sg_bars % 40u == 0u) {        /* round again: new chords, a new tune, another instrument */
                as_sg_prog = (uint8_t)as_sg_rand(6);
                as_sg_tune = (uint8_t)((as_sg_tune + 1u + as_sg_rand(2)) % 3u);
                as_part[P_TUNE] = AS_P_TUNES[as_sg_tune];
                as_sg_new_motif();
            }
        }
    }
}
