/* SPDX-License-Identifier: GPL-3.0-only */
/* GAZE-1 drum engine (v0.95): recorded drums. Eight kits, each from its own set of real drums (CC0 libraries, picked,
 * mixed and packed by tools/gen_drum_samples.py into gaze_drum_pcm.h as 4-bit ADPCM).
 *   - eight voices: hits ring over each other; a drum only chokes itself, with a ~2 ms fade;
 *   - round robins (two takes of most kicks, snares and hats) and a separate soft snare for ghost notes;
 *   - soft hits are darker as well as quieter; small random changes of pitch and level from hit to hit.
 *     The LOOP '91 groove turns those off: a sampled loop is the same every bar;
 *   - a drum bus per kit: a compressor, a little drive and a tone filter.
 * Nothing sounds between hits: a voice stops at its sample's end, and every sample fades to zero.
 * Interface: the song sets g_drums.kick_trig / snare_trig / tom_trig (+ tom_pitch) / hat_trig (>= 128: a crash,
 * velocity in the low 7 bits) / tamb_trig; gaze_audio_process() calls gd_block() once per 16-sample block and adds
 * the block's dry / side / reverb / boom buffers to the mix.
 * Levels: when retuning, compare each hit with the band around it (tests/gaze_audit.c, -DGAZE_AUDIT_STEM=audit_stem,
 * AUDIT_SOLO=mask): the median kick and snare sit under the band, hats and tambourine well under it. */
#ifndef GAZE_DRUMS_H
#define GAZE_DRUMS_H
#include "gaze_drum_pcm.h"

#define GD_BLK 16u
#define GD_NV  8u                                 /* drum voices */

enum { GD_KICK, GD_SNARE, GD_TOM, GD_HAT, GD_CRASH, GD_TAMB, GD_N, GD_GHOST = GD_N };
typedef struct { uint16_t gain; int8_t pan; uint8_t rev; } gd_drum_t;   /* Q12; -64..64; reverb send, Q7 */
typedef struct {
    gd_drum_t d[GD_N];
    uint16_t lp_hz;      /* the kit's tone filter (0: open) */
    uint16_t comp_th;    /* compressor threshold (Q15 peak); ratio 3:1 */
    uint8_t drive;       /* drum-bus drive into the soft clip (0: none) */
    uint16_t out;        /* the kit's output level, Q12 */
    uint16_t rev;        /* the kit's reverb send, Q12 */
    uint16_t boom;       /* the stairwell boom chamber send (Slam Room, Thunder Wall), Q12 */
} gd_kit_t;

/* KICK, SNARE, TOM, HAT, CRASH, TAMB */
static const gd_kit_t GD_KITS[8] = {
    /* 0 SHOEGAZE */    {{{3440, 0, 8}, {2850, 2, 40}, {2860, 0, 30}, {720, 18, 24}, {1330, -14, 70}, {560, -22, 30}}, 0, 15000, 20, 4096, 3000, 0},
    /* 1 TAPE LOOP */   {{{1950, 0, 8}, {1400, 0, 30}, {2530, 0, 30}, {320, 12, 24}, {930, -8, 60}, {450, -12, 30}}, 0, 12000, 60, 4096, 3000, 0},
    /* 2 TAMB+SHKR */   {{{3640, 0, 20}, {1380, 4, 50}, {2300, 10, 40}, {450, 22, 40}, {700, -14, 80}, {440, -22, 50}}, 0, 15000, 0, 4096, 3600, 0},
    /* 3 SUBMERGED */   {{{2020, 0, 60}, {2020, 0, 110}, {1440, 0, 100}, {360, 14, 110}, {1060, -12, 120}, {480, -18, 110}}, 0, 12000, 20, 3400, 4096, 0},
    /* 4 LIVE ROOM */   {{{2700, 0, 20}, {2320, 3, 50}, {2750, 0, 50}, {700, 22, 40}, {1050, -16, 70}, {480, -24, 50}}, 0, 15000, 0, 4096, 3400, 0},
    /* 5 BRONZE WASH */ {{{2900, 0, 40}, {2900, 0, 90}, {2500, 0, 80}, {720, 24, 90}, {1320, -18, 110}, {480, -24, 90}}, 0, 15000, 0, 4096, 4096, 0},
    /* 6 SLAM ROOM */   {{{3380, 0, 30}, {1750, 0, 60}, {3640, 0, 60}, {480, 18, 50}, {1330, -14, 80}, {560, -20, 60}}, 0, 12000, 50, 3800, 3000, 3000},
    /* 7 THUNDER WALL */{{{3500, 0, 30}, {2260, 0, 60}, {3370, 0, 60}, {490, 18, 50}, {1170, -14, 80}, {560, -20, 60}}, 0, 12000, 40, 3800, 3000, 3000},
};

static const int16_t GD_STEP[89] = {
    7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97, 107,
    118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796, 876, 963,
    1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894,
    6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767};
static const int8_t GD_STEP_MOVE[8] = {-1, -1, -1, -1, 2, 4, 6, 8};

typedef struct {
    const uint8_t *src;
    uint32_t pos, n;                              /* the next sample to decode, the sample's length */
    uint32_t frac, inc;                           /* Q16 position between s0 and s1, Q16 speed */
    int32_t pred, idx;                            /* ADPCM state */
    int32_t s0, s1;                               /* the two samples being interpolated */
    int32_t lp, lp_a;                             /* velocity tone: one-pole low-pass, Q15 (0: open) */
    int32_t gain, fade;                           /* Q12; the choke's fade, Q12 */
    uint8_t which, stage;                         /* stage: 0 free, 1 sounding, 2 choked (fading out) */
} gd_voice_t;
static gd_voice_t gd_v[GD_NV];
static uint32_t gd_rng = 0x6A09E667u;             /* the drums' own random numbers (the synth keeps its own) */
static uint8_t gd_rr[GD_N + 1];                   /* round-robin counters */
static int32_t gd_lp_l, gd_lp_2, gd_comp_env, gd_comp_g = 4096;
static uint8_t gd_kit_last = 255u;
static uint8_t gd_loop;                            /* LOOP '91 plays: every bar alike */

static inline int32_t gd_rand(void)               /* -32768..32767 */
{
    uint32_t x = gd_rng;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    gd_rng = x;
    return (int32_t)(x >> 16) - 32768;
}
static inline int32_t gd_hz_onepole(uint32_t hz)  /* one-pole coefficient, Q15 */
{
    int32_t w = (int32_t)((hz * 4669u) >> 10);    /* 2 pi f / fs, Q15 */
    return (int32_t)(((int64_t)w << 15) / (32768 + w));
}
static inline int32_t gd_next(gd_voice_t *v)      /* decode one ADPCM sample (0 past the end) */
{
    int32_t code, step, d;
    if (v->pos >= v->n) { v->pos++; return 0; }
    code = (v->src[v->pos >> 1] >> ((v->pos & 1u) << 2)) & 15;
    v->pos++;
    step = GD_STEP[v->idx];
    d = step >> 3;
    if (code & 4) d += step;
    if (code & 2) d += step >> 1;
    if (code & 1) d += step >> 2;
    v->pred += (code & 8) ? -d : d;
    if (v->pred > 32767) v->pred = 32767; else if (v->pred < -32768) v->pred = -32768;
    v->idx += GD_STEP_MOVE[code & 7];
    if (v->idx < 0) v->idx = 0; else if (v->idx > 88) v->idx = 88;
    return v->pred;
}

static const uint16_t GD_TOM_Q12[3] = {4096, 5160, 6502};                          /* low, mid, high tom */

static void gd_hit(uint32_t kit, uint32_t which, uint32_t vel, uint32_t pitch_q12)
{
    const gd_drum_t *d = &GD_KITS[kit & 7u].d[which];
    const gd_pcm_t *s;
    gd_voice_t *v;
    int32_t gain;
    uint32_t i, k, set = which, nrr, loop = gd_loop;
    if (vel > 127u) vel = 127u;
    if (!vel) return;
    gain = (int32_t)(((vel * (vel + 127u)) >> 3) * d->gain >> 12);
    for (i = 0; i < GD_NV; i++)                    /* a drum chokes itself, but riding a cymbal softly leaves its crash ringing */
        if (gd_v[i].stage == 1u && gd_v[i].which == which && (which != GD_CRASH || gd_v[i].gain < 2 * gain)) gd_v[i].stage = 2;
    for (i = 0; i < GD_NV; i++) if (!gd_v[i].stage) break;
    if (i == GD_NV)                                /* none free: a fading one goes, else the one nearest its end */
        for (i = 0, k = 1; k < GD_NV; k++) {
            uint32_t a = gd_v[i].stage == 2u ? 0u : gd_v[i].n - gd_v[i].pos, b = gd_v[k].stage == 2u ? 0u : gd_v[k].n - gd_v[k].pos;
            if (b < a) i = k;
        }
    v = &gd_v[i];
    if (which == GD_SNARE && vel < 72u && GD_PCM_MAP[kit & 7u][GD_GHOST][0] != GD_PCM_MAP[kit & 7u][GD_SNARE][0]) {
        set = GD_GHOST;
        gain += gain >> 1;                         /* (its darker tone already says soft) */
    }
    nrr = GD_PCM_MAP[kit & 7u][set][1];
    k = (loop && set != GD_HAT && set != GD_TAMB) ? 0u : gd_rr[set]++ % nrr;
    s = &GD_PCM[GD_PCM_MAP[kit & 7u][set][0] + k];
    v->src = (const uint8_t *)GD_PCM_DATA + s->off;
    v->n = s->n;
    v->pos = 0;
    v->pred = 0;
    v->idx = (int32_t)s->idx0;
    v->inc = (uint32_t)(((uint64_t)s->inc * pitch_q12) >> 12);
    v->frac = 0;
    v->s0 = 0;
    v->s1 = gd_next(v);
    v->lp = 0;
    v->lp_a = vel >= 112u ? 0 : gd_hz_onepole(2500u + vel * 110u);                   /* softer: darker */
    v->gain = gain;
    if (!loop) {
        v->inc = (uint32_t)((int32_t)v->inc + (((int32_t)(v->inc >> 4) * (gd_rand() >> 9)) >> 8));   /* +-1.5 % */
        v->gain += (v->gain * (gd_rand() >> 9)) >> 10;                               /* +-0.5 dB */
    }
    v->fade = 4096;
    v->which = (uint8_t)which;
    v->stage = 1;
}

/* One block: renders every sounding voice through the drum bus into dry (mono), side (R - L) / 2, rev and boom.
 * lvl: the patch's drum level 0..100. loop: the LOOP '91 groove plays (no variation from hit to hit). */
static void gd_block(uint32_t kit, int32_t lvl, int loop, uint32_t n,
                     int32_t *dry, int32_t *side, int32_t *rev, int32_t *boom)
{
    const gd_kit_t *K = &GD_KITS[kit & 7u];
    int32_t bus[GD_BLK], sd[GD_BLK], rv[GD_BLK];
    uint32_t i, vi;
    int32_t peak = 0;
    gd_loop = loop != 0;
    if (kit != gd_kit_last) { gd_kit_last = (uint8_t)kit; gd_lp_l = gd_lp_2 = 0; }

    /* the song's hits for this block */
    if (g_drums.kick_trig)  { gd_hit(kit, GD_KICK, g_drums.kick_trig, 4096u); g_drums.kick_trig = 0; }
    if (g_drums.snare_trig) { gd_hit(kit, GD_SNARE, g_drums.snare_trig, 4096u); g_drums.snare_trig = 0; }
    if (g_drums.tom_trig)   { gd_hit(kit, GD_TOM, g_drums.tom_trig, GD_TOM_Q12[g_drums.tom_pitch % 3u]); g_drums.tom_trig = 0; }
    if (g_drums.hat_trig) {
        uint8_t ht = g_drums.hat_trig;
        if (ht >= 128u) gd_hit(kit, GD_CRASH, ht & 127u, 4096u);
        else gd_hit(kit, GD_HAT, ht, 4096u);
        g_drums.hat_trig = 0;
    }
    if (g_drums.tamb_trig)  { gd_hit(kit, GD_TAMB, g_drums.tamb_trig, 4096u); g_drums.tamb_trig = 0; }

    for (i = 0; i < n; i++) { bus[i] = 0; sd[i] = 0; rv[i] = 0; }
    for (vi = 0; vi < GD_NV; vi++) {
        gd_voice_t *v = &gd_v[vi];
        const gd_drum_t *d;
        int32_t vg, f, df, pan, rs;
        if (!v->stage) continue;
        d = &K->d[v->which];
        vg = v->gain; pan = d->pan; rs = d->rev;
        f = v->fade;
        df = v->stage == 2u ? -64 : 0;             /* choked: to nothing in 4 blocks (1.5 ms) */
        for (i = 0; i < n; i++) {
            int32_t x = v->s0 + (int32_t)(((int64_t)(v->s1 - v->s0) * v->frac) >> 16);
            v->frac += v->inc;
            while (v->frac >= 65536u) { v->frac -= 65536u; v->s0 = v->s1; v->s1 = gd_next(v); }
            if (v->lp_a) { v->lp += (int32_t)(((int64_t)(x - v->lp) * v->lp_a) >> 15); x = v->lp; }
            x = (int32_t)(((int64_t)x * vg) >> 12);
            if (df) { x = (x * f) >> 12; f += df; if (f < 0) f = 0; }
            bus[i] += x;
            sd[i] += (x * pan) >> 7;
            rv[i] += (x * rs) >> 7;
        }
        v->fade = f;
        if ((v->stage == 2u && f == 0) || v->pos > v->n + 2u) v->stage = 0;
    }

    /* the drum bus: compressor (3:1 over the kit's threshold; fast attack, ~45 ms release), drive, tone */
    for (i = 0; i < n; i++) { int32_t a = bus[i] < 0 ? -bus[i] : bus[i]; if (a > peak) peak = a; }
    if (peak > gd_comp_env) gd_comp_env += (peak - gd_comp_env) >> 1;
    else gd_comp_env -= gd_comp_env >> 7;
    {
        int32_t th = K->comp_th, gt = 4096, g0 = gd_comp_g, dg;
        if (gd_comp_env > th) gt = (int32_t)(((int64_t)(th + (gd_comp_env - th) / 3) << 12) / gd_comp_env);
        dg = (gt - g0) / (int32_t)GD_BLK;
        {
            int32_t lpa = K->lp_hz ? gd_hz_onepole(K->lp_hz) : 0;
            int32_t out = (int32_t)K->out * lvl / 100;                                /* Q12 */
            int32_t dr = 64 + K->drive;
            for (i = 0; i < n; i++) {
                int32_t x = (int32_t)(((int64_t)bus[i] * g0) >> 12);
                g0 += dg;
                x = soft_sat((x * dr) >> 6);
                x = x * 64 / dr;                                                    /* drive adds harmonics, not level */
                if (lpa) {
                    gd_lp_l += (int32_t)(((int64_t)(x - gd_lp_l) * lpa) >> 15);
                    gd_lp_2 += (int32_t)(((int64_t)(gd_lp_l - gd_lp_2) * lpa) >> 15);       /* 12 dB / octave */
                    x = gd_lp_2;
                }
                dry[i] = (x * out) >> 12;
                side[i] = (int32_t)(((int64_t)sd[i] * g0 >> 12) * out >> 12);
                rev[i] = (int32_t)(((int64_t)rv[i] * gd_comp_g >> 12) * ((K->rev * lvl) / 100) >> 12);
                boom[i] = K->boom ? (int32_t)(((int64_t)bus[i] * gd_comp_g >> 12) * ((K->boom * lvl) / 100) >> 12) : 0;
            }
            gd_comp_g = gt;
        }
    }
}

#endif
