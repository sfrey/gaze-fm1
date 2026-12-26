/* SPDX-License-Identifier: GPL-3.0-only */
/* GAZE-1 drum engine (v0.95). Replaces the one-sine-and-a-hiss drums of v0.9, whose kick and snare lived almost
 * entirely below 200 Hz: on the FM-1's speaker, a phone or a laptop only their hiss was left (tick-tick-tick).
 *
 * The approach follows the drum voices of Valvette and 6 Snowflake 7 (sfrey/valvette vt_dsp.h,
 * sfrey/6snowflake7 sf_dsp.h): every drum is a few layers from a table, each with its own pitch or filter sweep
 * and its own decay, played by a pool of voices so a hit never cuts off the one before (a drum only chokes
 * itself, with a short fade), and the level moves sample by sample inside each block (no 16-sample steps).
 * Gaze adds what a shoegaze kit needs to read on a small speaker under a wall of guitars:
 *   - the kick's body is driven into a soft clip, so its 3rd and 5th harmonics (150..400 Hz) carry it, and a
 *     knock (a second, higher falling tone) and a beater (a short band of noise) give it a front;
 *   - the snare is two shell modes (~200 and ~330 Hz) plus wires (band-passed noise that rings ~100 ms and
 *     falls in pitch) and a crack;
 *   - hats, crash and tambourine are six square waves at inharmonic ratios (a metal cluster) through a filter,
 *     not plain hiss, and they sit lower in the mix;
 *   - the kit goes through a drum bus: a compressor (glue: more body at the same peak), a little drive and the
 *     kit's tone filter (the Tape Loop kit is muffled, Submerged is far away).
 * Interface (unchanged): the song sets g_drums.kick_trig / snare_trig / tom_trig (+ tom_pitch) / hat_trig
 * (>= 128: a crash, velocity in the low 7 bits) / tamb_trig; gaze_audio_process() calls gd_block() once per
 * 16-sample block and adds the block's dry / side / reverb / boom buffers to the mix.
 * Levels: v0.9's kick sat ~40 dB under the guitars and its snare ~20 dB, so only their top end poked out of the
 * wall. Here the median kick and snare are ~4..12 dB under the band (A-weighted, 60 ms from each hit), hats and
 * tambourine 20..40 dB under it. When retuning, compare hits with the band around them, not with the old kit.
 * Host checks: tests/gaze_audit.c (-DGAZE_AUDIT_STEM=audit_stem, AUDIT_SOLO=mask). */
#ifndef GAZE_DRUMS_H
#define GAZE_DRUMS_H

#define GD_BLK 16u
#define GD_NV  8u                                 /* drum voices */
#define GD_NL  3u                                 /* layers per drum */

/* exponential decays per 16-sample block, Q24: tau = 0.35 ms * 1.125^i.
 * index for tau (ms): 2:15 3:18 5:23 8:27 10:28 12:30 15:32 20:34 25:36 30:38 40:40 50:42 60:44 80:46
 * 100:48 120:50 150:51 200:54 300:57 400:60 600:63 800:66 1200:69 */
static const uint32_t GD_DECAY_Q24[72] = {
    5950151u, 6676507u, 7396270u, 8100946u, 8783494u, 9438335u, 10061290u, 10649463u,
    11201087u, 11715361u, 12192283u, 12632489u, 13037107u, 13407636u, 13745826u, 14053594u,
    14332946u, 14585917u, 14814525u, 15020740u, 15206450u, 15373452u, 15523437u, 15657986u,
    15778563u, 15886522u, 15983106u, 16069451u, 16146593u, 16215475u, 16276950u, 16331790u,
    16380692u, 16424284u, 16463129u, 16497735u, 16528557u, 16556003u, 16580437u, 16602187u,
    16621544u, 16638770u, 16654096u, 16667731u, 16679861u, 16690650u, 16700246u, 16708781u,
    16716371u, 16723121u, 16729123u, 16734460u, 16739205u, 16743424u, 16747175u, 16750511u,
    16753476u, 16756112u, 16758456u, 16760539u, 16762391u, 16764038u, 16765501u, 16766803u,
    16767959u, 16768988u, 16769902u, 16770714u, 16771437u, 16772079u, 16772649u, 16773157u,
};

enum { GL_OFF, GL_SINE, GL_NOISE_BP, GL_NOISE_HP, GL_METAL_BP, GL_METAL_HP };
typedef struct {
    uint8_t type;
    uint16_t f0, f1;     /* sine: pitch from f0 falling (or rising) to f1, Hz. noise: filter from f0 to f1.
                          * metal: f0 = the cluster's lowest square, f1 = the filter */
    uint8_t sweep;       /* GD_DECAY index of the glide from f0 to f1 */
    uint8_t atk;         /* blocks of linear attack (0: one block, ~0.4 ms) */
    uint8_t dec;         /* GD_DECAY index of the level */
    uint8_t q;           /* band-pass damping, Q7 (128: Q = 1; lower rings more) */
    uint8_t drive;       /* sine: soft-clip drive (0 clean .. 255: ~5x into the clip) */
    uint16_t gain;       /* Q12 */
} gd_layer_t;
enum { GD_KICK, GD_SNARE, GD_TOM, GD_HAT, GD_CRASH, GD_TAMB, GD_N };
typedef struct { gd_layer_t l[GD_NL]; int8_t pan; uint8_t rev; } gd_drum_t;   /* pan -64..64; rev: send, Q7 */
typedef struct {
    gd_drum_t d[GD_N];
    uint16_t lp_hz;      /* the kit's tone filter (0: open) */
    uint16_t comp_th;    /* compressor threshold (Q15 peak); ratio 3:1 */
    uint8_t drive;       /* drum-bus drive into the soft clip (0: none) */
    uint16_t out;        /* the kit's output level, Q12 (each hit under the band's loudness) */
    uint16_t rev;        /* the kit's reverb send, Q12 */
    uint16_t boom;       /* the stairwell boom chamber send (Slam Room, Thunder Wall), Q12 */
} gd_kit_t;

#define S_(f0, f1, sw, atk, dec, drv, g)       {GL_SINE, f0, f1, sw, atk, dec, 0, drv, g}
#define NB(f0, f1, sw, atk, dec, q, g)         {GL_NOISE_BP, f0, f1, sw, atk, dec, q, 0, g}
#define NH(f0, f1, sw, atk, dec, g)            {GL_NOISE_HP, f0, f1, sw, atk, dec, 0, 0, g}
#define MB(f0, f1, atk, dec, q, g)             {GL_METAL_BP, f0, f1, 0, atk, dec, q, 0, g}
#define MH(f0, f1, atk, dec, g)                {GL_METAL_HP, f0, f1, 0, atk, dec, 0, 0, g}
#define NO_                                     {GL_OFF, 0, 0, 0, 0, 0, 0, 0, 0}

/* Order of each kit: KICK, SNARE, TOM (its f0/f1 for the low tom; mid x1.41, high x1.78), HAT, CRASH, TAMB */
static const gd_kit_t GD_KITS[8] = {
    /* 0 STANDARD: a driving, punchy rock kit */
    {{{{S_(170, 56, 30, 0, 45, 90, 2800), S_(544, 195, 27, 0, 32, 140, 2970), NB(3120, 1800, 23, 0, 22, 110, 13000)}, 0, 10},
      {{S_(250, 196, 28, 0, 39, 70, 1564), NB(2400, 1500, 40, 0, 44, 150, 2244), S_(360, 330, 30, 0, 33, 0, 612)}, 2, 40},
      {{S_(165, 98, 36, 0, 47, 70, 2640), NB(1100, 700, 30, 0, 26, 120, 560), NO_}, 0, 30},
      {{MH(410, 7000, 0, 29, 1805), NH(7000, 7000, 63, 0, 24, 950), NO_}, 18, 24},
      {{MB(380, 5200, 0, 61, 170, 900), NH(6000, 5000, 50, 0, 64, 900), NO_}, -14, 70},
      {{NB(6200, 6200, 63, 2, 35, 70, 1300), MH(700, 7000, 1, 32, 500), NO_}, -22, 30}},
     8000, 14000, 40, 4096, 3000, 0},
    /* 1 TAPE LOOP: a 1991 sampled loop: fat, compressed, mid-heavy and muffled; the tambourine inside it */
    {{{{S_(150, 60, 31, 0, 44, 150, 2900), S_(448, 172, 28, 0, 34, 140, 3780), NB(2040, 1200, 23, 0, 23, 130, 15000)}, 0, 10},
      {{S_(230, 182, 30, 0, 41, 120, 1836), NB(2000, 1150, 42, 0, 46, 170, 2448), S_(400, 335, 30, 0, 34, 40, 748)}, 0, 40},
      {{S_(150, 92, 36, 0, 47, 90, 2640), NB(900, 600, 30, 0, 26, 120, 560), NO_}, 0, 30},
      {{MB(380, 6000, 0, 28, 140, 1520), NB(7000, 7000, 63, 0, 24, 120, 665), NO_}, 14, 30},
      {{MB(360, 4800, 0, 58, 170, 900), NH(5000, 4200, 50, 0, 60, 800), NO_}, -10, 70},
      {{NB(5400, 5400, 63, 2, 34, 80, 1100), MB(650, 6500, 1, 30, 150, 450), NO_}, -16, 40}},
     3600, 11000, 70, 4096, 3600, 0},
    /* 2 TAMBOURINE: percussion haze: a soft heartbeat, brushes, shaker and tambourine (no backbeat) */
    {{{{S_(120, 58, 32, 0, 46, 110, 2600), S_(368, 161, 30, 0, 36, 140, 2970), NB(1500, 1000, 23, 1, 24, 130, 6000)}, 0, 20},
      {{NB(2600, 1500, 42, 3, 44, 200, 1768), S_(200, 180, 30, 0, 38, 30, 680), NO_}, 0, 60},
      {{S_(140, 90, 36, 0, 47, 70, 2240), NO_, NO_}, 0, 40},
      {{NB(5200, 4600, 40, 4, 30, 100, 1710), NO_, NO_}, 20, 40},
      {{MB(360, 5000, 0, 60, 170, 700), NH(5500, 4500, 50, 0, 62, 700), NO_}, -12, 80},
      {{NB(6000, 6000, 63, 2, 37, 70, 1300), MB(700, 6800, 1, 33, 150, 450), NO_}, -20, 50}},
     4200, 12000, 40, 4096, 4200, 0},
    /* 3 SUBMERGED: far-away cathedral drums: soft, dark, mostly reverb */
    {{{{S_(140, 55, 31, 0, 46, 110, 2900), S_(432, 172, 28, 0, 34, 140, 3510), NB(1500, 1000, 23, 1, 24, 130, 6000)}, 0, 40},
      {{S_(220, 185, 30, 0, 41, 90, 1768), NB(1600, 1000, 42, 1, 46, 170, 2176), NO_}, 0, 100},
      {{S_(140, 88, 36, 0, 48, 80, 2640), NO_, NO_}, 0, 90},
      {{MB(380, 5000, 0, 28, 150, 1330), NO_, NO_}, 10, 100},
      {{MB(360, 4000, 0, 62, 170, 900), NB(3500, 2500, 50, 2, 63, 150, 700), NO_}, -10, 120},
      {{NB(5000, 5000, 63, 2, 34, 80, 1000), NO_, NO_}, -14, 100}},
     2000, 11000, 60, 2900, 4096, 0},
    /* 4 LIVE ROOM: a 90s acoustic kit in a lively room */
    {{{{S_(130, 58, 31, 0, 46, 80, 2800), S_(416, 161, 28, 0, 34, 140, 3240), NB(1680, 900, 23, 0, 24, 120, 15000)}, 0, 20},
      {{S_(225, 180, 30, 0, 41, 80, 1700), NB(2300, 1400, 42, 0, 46, 150, 2380), S_(345, 320, 30, 0, 36, 20, 680)}, 2, 60},
      {{S_(150, 94, 36, 0, 48, 70, 2640), NB(1000, 650, 30, 0, 27, 120, 640), NO_}, 0, 50},
      {{MB(420, 7000, 0, 30, 130, 1710), NH(7000, 7000, 63, 0, 25, 760), NO_}, 18, 40},
      {{MB(400, 5600, 0, 62, 160, 900), NH(6200, 5200, 50, 0, 64, 800), NO_}, -14, 80},
      {{NB(6200, 6200, 63, 2, 35, 70, 1200), MH(720, 7000, 1, 32, 450), NO_}, -22, 50}},
     6000, 12500, 30, 3700, 3800, 0},
    /* 5 BRONZE WASH: brushes and long shimmering cymbals in the hall */
    {{{{S_(125, 56, 32, 0, 46, 80, 2600), S_(384, 161, 29, 0, 34, 140, 2835), NB(1440, 800, 23, 1, 24, 130, 10000)}, 0, 40},
      {{NB(2500, 1400, 44, 4, 48, 190, 2244), S_(205, 182, 30, 0, 40, 40, 1088), NO_}, 0, 90},
      {{S_(140, 90, 37, 0, 48, 60, 2480), NO_, NO_}, 0, 70},
      {{MB(400, 6500, 1, 34, 140, 1615), NO_, NO_}, 18, 80},
      {{MB(380, 5200, 1, 66, 150, 900), NH(5500, 4800, 54, 2, 66, 800), NO_}, -14, 110},
      {{NB(5800, 5800, 63, 3, 37, 70, 1100), MB(700, 6800, 1, 34, 150, 400), NO_}, -22, 80}},
     5000, 12500, 30, 4096, 4096, 0},
    /* 6 SLAM ROOM: a big half-time kit in a stairwell */
    {{{{S_(150, 58, 32, 0, 50, 110, 2900), S_(384, 138, 30, 0, 38, 140, 3780), NB(1560, 900, 23, 0, 24, 120, 12000)}, 0, 30},
      {{S_(205, 150, 32, 0, 44, 110, 1972), NB(1700, 950, 44, 0, 50, 160, 2312), S_(320, 280, 32, 0, 38, 40, 748)}, 0, 70},
      {{S_(130, 80, 38, 0, 50, 100, 2880), NB(800, 500, 30, 0, 28, 120, 560), NO_}, 0, 60},
      {{MB(380, 6000, 0, 31, 140, 1520), NB(7000, 7000, 63, 0, 26, 120, 665), NO_}, 16, 50},
      {{MB(360, 5000, 0, 63, 170, 900), NH(5500, 4500, 52, 0, 65, 900), NO_}, -12, 90},
      {{NB(5800, 5800, 63, 2, 35, 80, 1100), MB(680, 6500, 1, 31, 150, 400), NO_}, -18, 70}},
     5200, 12000, 60, 3500, 3000, 3600},
    /* 7 THUNDER WALL: a booming tom-wall, heavy kick, diffused chamber */
    {{{{S_(150, 56, 32, 0, 51, 120, 2900), S_(400, 138, 30, 0, 38, 140, 3780), NB(1440, 850, 23, 0, 24, 120, 11000)}, 0, 30},
      {{S_(210, 156, 32, 0, 44, 110, 1904), NB(1800, 1000, 44, 0, 49, 160, 2244), S_(330, 290, 32, 0, 38, 40, 680)}, 0, 70},
      {{S_(135, 78, 39, 0, 52, 120, 3120), NB(750, 480, 30, 0, 28, 120, 640), NO_}, 0, 70},
      {{MB(380, 6000, 0, 31, 140, 1425), NB(7000, 7000, 63, 0, 26, 120, 570), NO_}, 16, 50},
      {{MB(350, 4800, 0, 64, 170, 900), NH(5200, 4300, 52, 0, 65, 900), NO_}, -12, 90},
      {{NB(5800, 5800, 63, 2, 35, 80, 1000), MB(680, 6500, 1, 31, 150, 400), NO_}, -18, 70}},
     4800, 11500, 70, 3700, 3000, 4096},
};
#undef S_
#undef NB
#undef NH
#undef MB
#undef MH
#undef NO_

typedef struct {
    uint32_t ph, inc, inc_end;
    int32_t f, f_end;                             /* filter coefficient, Q15 */
    int32_t lo, bd;                               /* filter state */
    int32_t amp;                                  /* Q15 level (the block's start) */
    uint32_t mph[6];                              /* metal cluster phases */
    uint32_t minc[6];
    uint8_t on;
} gd_lvoice_t;
typedef struct {
    gd_lvoice_t l[GD_NL];
    int32_t gain;                                 /* Q12, from the velocity */
    uint16_t age;                                 /* blocks since the hit */
    uint8_t which, stage;                         /* stage: 0 free, 1 sounding, 2 choked (fading out) */
} gd_voice_t;
static gd_voice_t gd_v[GD_NV];
static uint32_t gd_rng = 0x6A09E667u;             /* the drums' own noise (the rest of the synth keeps its own) */
static int32_t gd_lp_l, gd_lp_2, gd_comp_env, gd_comp_g = 4096;
static uint8_t gd_kit_last = 255u;

static inline int32_t gd_noise(void)
{
    uint32_t x = gd_rng;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    gd_rng = x;
    return (int32_t)(x >> 16) - 32768;
}
static inline uint32_t gd_hz_inc(uint32_t hz) { return hz * 97392u; }           /* 2^32 / 44100 */
static inline int32_t gd_hz_svf(uint32_t hz)                                       /* ~2 sin(pi f / fs), Q15 */
{
    if (hz > 7000u) hz = 7000u;                    /* (the SVF is stable below ~fs/6) */
    return (int32_t)((hz * 4669u) >> 10);
}
static inline int32_t gd_hz_onepole(uint32_t hz)                                   /* one-pole coefficient, Q15 */
{
    int32_t w = (int32_t)((hz * 4669u) >> 10);
    return (int32_t)(((int64_t)w << 15) / (32768 + w));
}

static const uint16_t GD_METAL_Q12[6] = {4096, 6074, 7373, 10428, 10773, 15962};    /* 808 cluster ratios */
static const uint16_t GD_TOM_Q12[3] = {4096, 5793, 7300};                          /* low, mid, high tom */

static void gd_hit(uint32_t kit, uint32_t which, uint32_t vel, uint32_t pitch_q12)
{
    const gd_drum_t *d = &GD_KITS[kit & 7u].d[which];
    gd_voice_t *v;
    uint32_t i, k, best;
    if (vel > 127u) vel = 127u;
    if (!vel) return;
    for (i = 0; i < GD_NV; i++)                    /* a drum chokes itself (a fast fade, no click) */
        if (gd_v[i].stage == 1u && gd_v[i].which == which && (which != GD_TOM || gd_v[i].age > 40u)) gd_v[i].stage = 2;
    for (i = 0; i < GD_NV; i++) if (!gd_v[i].stage) break;
    if (i == GD_NV) {                              /* none free: the quietest goes */
        int32_t lo = 0x7FFFFFFF;
        for (best = 0, k = 0; k < GD_NV; k++) {
            int32_t a = gd_v[k].l[0].amp + (gd_v[k].stage == 2u ? -100000 : 0);
            if (a < lo) { lo = a; best = k; }
        }
        i = best;
    }
    v = &gd_v[i];
    v->which = (uint8_t)which;
    v->stage = 1;
    v->age = 0;
    /* velocity curve between linear and square, and a tiny per-hit variation (a drummer, not a sampler) */
    v->gain = (int32_t)((vel * (vel + 127u)) >> 3) + (gd_noise() >> 9);            /* 0..~1.0, Q12 */
    for (k = 0; k < GD_NL; k++) {
        const gd_layer_t *l = &d->l[k];
        gd_lvoice_t *s = &v->l[k];
        uint32_t f0 = l->f0, f1 = l->f1, j;
        s->on = l->type != GL_OFF;
        if (!s->on) continue;
        if (pitch_q12 != 4096u && l->type == GL_SINE) { f0 = (f0 * pitch_q12) >> 12; f1 = (f1 * pitch_q12) >> 12; }
        if (l->type == GL_SINE && (which == GD_SNARE || which == GD_TOM)) {
            int32_t jit = gd_noise() >> 10;                                          /* +-1.5% head tuning */
            f0 = (uint32_t)((int32_t)f0 + (((int32_t)f0 * jit) >> 11));
            f1 = (uint32_t)((int32_t)f1 + (((int32_t)f1 * jit) >> 11));
        }
        s->inc = gd_hz_inc(f0);
        s->inc_end = gd_hz_inc(f1);
        s->ph = (l->type == GL_SINE) ? 0u : (uint32_t)gd_noise() << 16;
        if (l->type == GL_NOISE_HP || l->type == GL_METAL_HP) {
            s->f = gd_hz_onepole(l->type == GL_METAL_HP ? f1 : f0);
            s->f_end = gd_hz_onepole(f1);
        } else {
            s->f = gd_hz_svf(l->type == GL_METAL_BP ? f1 : f0);
            s->f_end = gd_hz_svf(f1);
        }
        s->lo = s->bd = 0;
        s->amp = 0;
        if (l->type == GL_METAL_BP || l->type == GL_METAL_HP)
            for (j = 0; j < 6u; j++) {
                s->minc[j] = gd_hz_inc((f0 * GD_METAL_Q12[j]) >> 12);
                s->mph[j] = (uint32_t)gd_noise() << 16;
            }
    }
}

/* One block: renders every sounding voice through the drum bus into dry (mono), side (R - L) / 2, rev and boom.
 * lvl: the patch's drum level 0..100. */
static void gd_block(uint32_t kit, int32_t lvl, uint32_t n,
                     int32_t *dry, int32_t *side, int32_t *rev, int32_t *boom)
{
    const gd_kit_t *K = &GD_KITS[kit & 7u];
    int32_t bus[GD_BLK], sd[GD_BLK], rv[GD_BLK];
    uint32_t i, k, j, vi;
    int32_t peak = 0;
    if (kit != gd_kit_last) { gd_kit_last = (uint8_t)kit; gd_lp_l = gd_lp_2 = 0; }

    /* the song's hits for this block */
    if (g_drums.kick_trig)  { gd_hit(kit, GD_KICK, g_drums.kick_trig, 4096u); g_drums.kick_trig = 0; }
    if (g_drums.snare_trig) { gd_hit(kit, GD_SNARE, g_drums.snare_trig, 4096u); g_drums.snare_trig = 0; }
    if (g_drums.tom_trig)   { gd_hit(kit, GD_TOM, g_drums.tom_trig, GD_TOM_Q12[g_drums.tom_pitch % 3u]); g_drums.tom_trig = 0; }
    if (g_drums.hat_trig) {
        uint8_t ht = g_drums.hat_trig;
        if (ht >= 128u) gd_hit(kit, GD_CRASH, 40u + ((uint32_t)(ht & 127u) * 87u >> 7), 4096u);
        else gd_hit(kit, GD_HAT, ht, 4096u);
        g_drums.hat_trig = 0;
    }
    if (g_drums.tamb_trig)  { gd_hit(kit, GD_TAMB, g_drums.tamb_trig, 4096u); g_drums.tamb_trig = 0; }

    for (i = 0; i < n; i++) { bus[i] = 0; sd[i] = 0; rv[i] = 0; }
    for (vi = 0; vi < GD_NV; vi++) {
        gd_voice_t *v = &gd_v[vi];
        const gd_drum_t *d;
        int32_t mono[GD_BLK], live = 0;
        if (!v->stage) continue;
        d = &K->d[v->which];
        for (i = 0; i < n; i++) mono[i] = 0;
        for (k = 0; k < GD_NL; k++) {
            gd_lvoice_t *s = &v->l[k];
            const gd_layer_t *l = &d->l[k];
            int32_t a, a_end, da, f, q, g;
            uint32_t inc;
            if (!s->on) continue;
            /* the level: a linear attack over atk + 1 blocks, then the decay; a choke fades in ~1.5 ms */
            a = s->amp;
            if (v->stage == 2u) a_end = a >> 2;
            else if (v->age <= l->atk) a_end = (int32_t)(32767u * (v->age + 1u) / ((uint32_t)l->atk + 1u));
            else a_end = (int32_t)(((int64_t)a * GD_DECAY_Q24[l->dec]) >> 24);
            da = (a_end - a) / (int32_t)GD_BLK;
            /* the glide from f0 to f1 */
            if (l->sweep < 63u) {
                uint32_t m = GD_DECAY_Q24[l->sweep] >> 8;                             /* Q16 */
                if (s->inc > s->inc_end) s->inc = s->inc_end + (uint32_t)(((uint64_t)(s->inc - s->inc_end) * m) >> 16);
                else s->inc = s->inc_end - (uint32_t)(((uint64_t)(s->inc_end - s->inc) * m) >> 16);
                s->f = s->f_end + (int32_t)(((int64_t)(s->f - s->f_end) * (int32_t)m) >> 16);
            }
            inc = s->inc; f = s->f; q = (int32_t)l->q << 8; g = l->gain;
            for (i = 0; i < n; i++) {
                int32_t x;
                switch (l->type) {
                case GL_SINE:
                    x = gaze_sine(s->ph);
                    s->ph += inc;
                    if (l->drive) x = soft_sat((x * (64 + (int32_t)l->drive)) >> 6);
                    break;
                case GL_METAL_BP: case GL_METAL_HP:
                    x = 0;
                    for (j = 0; j < 6u; j++) { s->mph[j] += s->minc[j]; x += (s->mph[j] & 0x80000000u) ? 5000 : -5000; }
                    goto filt;
                default:
                    x = gd_noise();
                filt:
                    if (l->type == GL_NOISE_HP || l->type == GL_METAL_HP) {
                        s->lo += (int32_t)(((int64_t)(x - s->lo) * f) >> 15);
                        x = x - s->lo;
                    } else {                                                         /* Chamberlin band-pass */
                        int32_t hi;
                        s->lo += (f * s->bd) >> 15;
                        hi = x - s->lo - ((q * s->bd) >> 15);
                        s->bd += (int32_t)(((int64_t)f * hi) >> 15);
                        if (s->bd > 60000) s->bd = 60000; else if (s->bd < -60000) s->bd = -60000;
                        if (s->lo > 60000) s->lo = 60000; else if (s->lo < -60000) s->lo = -60000;
                        x = s->bd;
                    }
                    break;
                }
                mono[i] += (((x * (a >> 3)) >> 12) * g) >> 12;
                a += da;
            }
            s->amp = a_end;
            if (a_end < 8 && v->age > l->atk) s->on = 0; else live = 1;
        }
        if (v->age < 65535u) v->age++;
        if (!live) { v->stage = 0; continue; }
        {
            int32_t vg = v->gain, pan = d->pan, rs = d->rev;
            for (i = 0; i < n; i++) {
                int32_t x = (mono[i] * vg) >> 12;
                bus[i] += x;
                sd[i] += (x * pan) >> 7;
                rv[i] += (x * rs) >> 7;
            }
        }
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
