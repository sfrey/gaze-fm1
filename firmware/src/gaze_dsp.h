/* SPDX-License-Identifier: GPL-3.0-only */
/* GAZE-1 Fixed-Point Shoegaze Synth & Effects DSP Engine (v1.2 Click-Free Studio Edition).
 * Zero float, zero double, zero 64-bit division, zero sawtooth wrap clicks,
 * zero shimmer wrap clicks (dual triangle-windowed pitch grain), zero voice-steal pops,
 * per-sample envelope smoothing & 2x-oversampled unconditionally-stable Cabinet SVF. */
#pragma once
#include <stdint.h>
#include "gaze_presets.h"

#if defined(DINGHY_HOST) || defined(DINGHY_WASM)
#define GAZE_POOL
#else
#define GAZE_POOL __attribute__((section(".pool")))
#endif

#define GAZE_NV 6u                  /* 6 polyphonic shoegaze FM/glide voices */

/* MIDI 120..131 (C9..B9) phase increment at 44100 Hz: f * 2^32 / 44100 */
static const uint32_t GAZE_INC_C9[12] = {
    815363807u, 863847862u, 915214929u, 969636441u, 1027294024u, 1088380105u,
    1153098554u, 1221665363u, 1294309365u, 1371273005u, 1452813141u, 1539201906u
};

static inline uint32_t midi_to_inc(uint32_t note)
{
    uint32_t oct;
    if (note > 127u) note = 127u;
    oct = note / 12u;
    if (oct >= 10u) return GAZE_INC_C9[note % 12u];
    return GAZE_INC_C9[note % 12u] >> (10u - oct);
}

static inline int32_t clamp16(int32_t x)
{
    if (x > 32767) return 32767;
    if (x < -32767) return -32767;
    return x;
}

/* Refined parabolic sine: 32-bit phase -> -32767..32767 (~0.1% accuracy, C1 continuous) */
static inline int32_t gaze_sine(uint32_t ph)
{
    int32_t x = (int32_t)ph >> 16;
    int32_t ax = x < 0 ? -x : x;
    int32_t y = (x * (32768 - ax)) >> 13;
    int32_t ay = y < 0 ? -y : y;
    y += ((((y * ay) >> 15) - y) * 7373) >> 15;
    return clamp16(y);
}

/* Zero-aliasing integer PolyBLEP band-limited sawtooth (Q15: -32767..32767).
 * Eliminates all sawtooth wrap clicks & high-frequency aliasing while delivering full
 * electric-guitar harmonic richness into the fuzz pedal! */
static inline int32_t gaze_polyblep_saw(uint32_t ph, uint32_t dt, uint32_t inv_dt)
{
    int32_t saw = (int32_t)(ph >> 16) - 32768;
    if (ph < dt) {
        uint32_t t = ((ph >> 10) * inv_dt) >> 12; /* 0..4095 Q12 */
        if (t > 4096u) t = 4096u;
        int32_t blep = (int32_t)(t + t) - (int32_t)((t * t) >> 12) - 4096;
        saw -= blep << 3;
    } else {
        uint32_t rem = 0u - ph;
        if (rem < dt) {
            uint32_t t = ((rem >> 10) * inv_dt) >> 12;
            if (t > 4096u) t = 4096u;
            int32_t u = 4096 - (int32_t)t;
            int32_t blep = (u * u) >> 12;
            saw -= blep << 3;
        }
    }
    return clamp16(saw);
}

/* Band-limited 6-Model Electric & Acoustic Guitar Pickup Engine:
 * Physical pickup-position comb filtering (saw(ph) - saw(ph + beta)) creates the exact
 * hollow harmonic notches of magnetic guitar pickups instead of raw synthesizer sawtooths! */
static inline int32_t gaze_guitar_model(uint32_t ph, uint32_t dt, uint32_t inv_dt, uint8_t model)
{
    int32_t saw = gaze_polyblep_saw(ph, dt, inv_dt);
    switch (model) {
        case GTR_JAGUAR: {
            /* Panther short-scale bright bridge pickup (beta ~ 0.14): crisp jangle comb + biting 3rd harmonic */
            int32_t comb = saw - gaze_polyblep_saw(ph + 601295421u, dt, inv_dt);
            int32_t s3 = gaze_sine(ph * 3u);
            return clamp16((comb * 20 + saw * 6 + s3 * 6) >> 5);
        }
        case GTR_RICK12: {
            /* Chime 12-Str octave-paired pickup (beta ~ 0.19): hollow chime comb + true octave-up saw/sine pair */
            int32_t comb = saw - gaze_polyblep_saw(ph + 816043786u, dt, inv_dt);
            int32_t oct_saw = gaze_polyblep_saw(ph << 1, dt << 1, inv_dt >> 1);
            int32_t s2 = gaze_sine(ph << 1);
            return clamp16((comb * 13 + oct_saw * 11 + s2 * 8) >> 5);
        }
        case GTR_ACOUSTIC: {
            /* Warm flat-top acoustic steel-string: woody hollow fundamental + gentle 2nd harmonic */
            int32_t comb = saw - gaze_polyblep_saw(ph + 773094113u, dt, inv_dt);
            int32_t s1 = gaze_sine(ph);
            int32_t s2 = gaze_sine(ph << 1);
            return clamp16((s1 * 15 + comb * 10 + s2 * 7) >> 5);
        }
        case GTR_TELE: {
            /* Twang Bridge angled pickup (beta ~ 0.11): taut nasal comb + punchy woody midrange bark */
            int32_t comb = saw - gaze_polyblep_saw(ph + 472446403u, dt, inv_dt);
            return clamp16((comb * 26 + saw * 6) >> 5);
        }
        case GTR_BARITONE: {
            /* Heavy Baritone neck pickup (beta ~ 0.27): deep hollow fundamental + thick low-mid body */
            int32_t comb = saw - gaze_polyblep_saw(ph + 1159641170u, dt, inv_dt);
            int32_t s1 = gaze_sine(ph);
            return clamp16((comb * 14 + s1 * 16 + saw * 2) >> 5);
        }
        default: {
            /* Glidemaster wide-bobbin neck/middle single-coil (beta ~ 0.22): warm hollow velvety midrange */
            int32_t comb = saw - gaze_polyblep_saw(ph + 944892805u, dt, inv_dt);
            int32_t s1 = gaze_sine(ph);
            return clamp16((comb * 20 + s1 * 9 + saw * 4) >> 5);
        }
    }
}

/* Smooth soft-knee saturation curve (cubic tanh-like in Q15, C1 continuous, zero division) */
static inline int32_t soft_sat(int32_t x)
{
    int32_t ax, t, y;
    if (x > 49152) return 32767;
    if (x < -49152) return -32767;
    t = (x * 21845) >> 15;
    ax = (t * t) >> 15;
    y = ((t * (49152 - ((ax * 16384) >> 15))) >> 15);
    return clamp16(y);
}

/* Silky velvety Big-Muff / Tone-Bender fuzz waveshaper:
 * Combines smooth rational overdrive compression (k*x / (1 + a*|x|)) with subtle asymmetric
 * even-harmonic warmth and optional C1-continuous Roger Mayer Octavia rectifier! */
static inline int32_t shoegaze_fuzz(int32_t x, int32_t drive_q12, int32_t octavia_q12)
{
    int32_t ax = x < 0 ? -x : x;
    /* Stage 1: Classic C-infinity rational guitar fuzz curve -> lush velvet sustain, zero harsh edges! */
    int32_t num = (int32_t)(((int64_t)x * (drive_q12 + 2800)) >> 11);
    int32_t den = 2048 + (int32_t)(((int64_t)ax * drive_q12) >> 14);
    int32_t s1 = (num * 2048) / den;
    /* Subtle tube/transistor asymmetry (exact 0 at silence -> zero idle DC/crackle!) */
    int32_t s2 = soft_sat(s1 + 1900) - soft_sat(1900);
    s2 = soft_sat((s2 * 5) >> 2);
    if (octavia_q12 > 32) {
        int32_t as2 = s2 < 0 ? -s2 : s2;
        int32_t oct_s = ((s2 * s2) >> 14) - (as2 >> 1);
        s2 = s2 + (((oct_s - s2) * octavia_q12) >> 12);
    }
    return clamp16(s2);
}

/* Fast deterministic xorshift32 noise */
static uint32_t dsp_rng = 2463534242u;
static inline int32_t dsp_noise(void)
{
    uint32_t x = dsp_rng;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    dsp_rng = x;
    return (int32_t)(x >> 16) - 32768;
}

/* ---- Polyphonic Shoegaze Triple-Osc Guitar & 4-Op FM Voices ---- */
enum { ENV_OFF = 0, ENV_ATK, ENV_DEC, ENV_SUS, ENV_REL, ENV_STEAL };

typedef struct {
    volatile uint32_t pend_inc;
    volatile uint16_t pend_delay;
    volatile uint8_t  pend_vel;
    volatile uint8_t  pend_trig;
    volatile uint8_t  note;
    volatile uint8_t  gate;
    uint8_t  is_song;
    uint8_t  env_st;
    uint8_t  cur_vel;
    uint32_t age;
    uint32_t cur_inc;
    int32_t  env;                   /* 0..32767 Q15 */
    int32_t  amp_smooth;            /* per-sample smoothed amplitude (zero zipper!) */
    int32_t  pick_env;              /* Karplus-Strong style pick-attack transient burst */
    int32_t  pick_lp, pick_lp2;     /* bandpass plectrum-on-wound-string scrape */
    int32_t  damp_env;              /* physical steel-string harmonic damping (bright pick -> warm sustain) */
    int32_t  str_lp_l, str_lp_r;    /* per-voice string damping filter */
    int32_t  glide_env;
    uint32_t ph1, ph2, ph3, ph4;
    uint32_t ph_twin;               /* +8c detuned twin (or +12st Rick12 / -12st Baritone) */
    uint32_t ph_tri;                /* -8c third detuned string for massive 3-osc guitar width! */
    uint32_t lfo_ph;
    int32_t  op4_prev;
    uint16_t ks_w, ks_exc_cnt;      /* Karplus-Strong physical plucked guitar string waveguide */
    int16_t  ks_prev;
    int32_t  ks_exc_lp;
} gaze_voice_t;

static gaze_voice_t g_voices[GAZE_NV];

/* ---- 8-Instrument Shoegaze Counter-Lead Engine (4 Human Vocals + EBow/Cello/FuzzG/GlideG) ---- */
typedef struct {
    volatile uint32_t target_inc;
    volatile uint8_t gate;
    volatile uint8_t vel;
    volatile uint8_t trig;
    volatile uint8_t note;
    volatile uint8_t vowel_tgt;     /* 0=closed oo/mm (verse), 1=oh, 2=open ah (chorus) */
    uint32_t cur_inc;
    uint32_t ph_car, ph_mod, ph_twin, vib_ph;
    volatile uint32_t harm_target_inc;  /* true chord-tone vocal harmony duet pitch */
    volatile uint16_t harm_lvl_tgt;     /* 0..4096 harmony swell (blooms on WALL! choruses) */
    uint32_t harm_cur_inc, ph_harm;
    int32_t  harm_lvl_sm;
    int32_t env, env_smooth;
    int32_t chiff_env, bell_env, glide_env;
    int32_t vib_env, vowel_sm;      /* delayed human vibrato ramp 0..32767, smoothed vowel 0..4096 */
    int32_t glot_lp, breath_lp;     /* warm glottal tilt + filtered vocal breath noise */
    int32_t f1_lp, f1_bp;
    int32_t f2_lp, f2_bp;
    int32_t f3_lp, f3_bp;           /* 3rd vocal air/shimmer formant (~2.4 kHz) */
    int32_t lp_z;
    uint16_t ks_w, ks_exc_cnt;      /* Dedicated Karplus-Strong plucked lead guitar string */
    int16_t  ks_prev;
    int32_t  ks_exc_lp;
} gaze_lead_t;

static gaze_lead_t g_lead;

/* ---- Warm Clean Portamento Sub-Bass (sine + detuned triangle -> 320 Hz LP) ---- */
typedef struct {
    volatile uint32_t inc;
    volatile uint8_t gate;
    volatile uint8_t vel;
    volatile uint8_t trig;
    volatile uint8_t note;
    uint32_t ph, ph_tri, cur_inc;
    int32_t env, env_target;
    int32_t lp_z;
} gaze_bass_t;

static gaze_bass_t g_bass;

/* ---- Heavy Shoegaze Drum Kit (Sub-Layered Kick, Dual-Body Snare, Fill Toms, Hat/Crash) ---- */
typedef struct {
    volatile uint8_t kick_trig;
    volatile uint8_t snare_trig;
    volatile uint8_t hat_trig;
    volatile uint8_t tom_trig;
    volatile uint8_t tamb_trig;     /* airy tambourine / brushed shaker trigger */
    volatile uint8_t tom_pitch;     /* 0=low 106Hz, 1=mid 150Hz, 2=hi 185Hz */
    uint32_t k_ph, k_sub_ph, k_clk_ph;
    int32_t  k_env, k_sub_env, k_clk_env, k_target, k_pitch_env, k_beater_lp;
    uint32_t s_ph, s_ph2;
    int32_t  s_env, s_body_env, s_target, s_bp, s_lp, s_nz_lp, s_pitch_env, s_pitch_jit;
    uint32_t t_ph, t_base_inc;
    int32_t  t_env, t_target, t_pitch_env;
    uint32_t m_ph[4];               /* 4 prime-ratio bronze metallic cymbal/hat oscillators */
    int32_t  h_env, h_target, h_hp_prev, h_hp_y, h_nz_lp;
    int32_t  tamb_env, tamb_target, tamb_bp, tamb_lp, d_lp_z;
    uint8_t  h_is_crash;
} gaze_drums_t;

static gaze_drums_t g_drums;

/* ---- Massive Shoegaze FX Buffers in .pool (~210 KiB of 336 KiB available!) ---- */
#define REV_LEN    32768u           /* 743 ms billowing reverse reverb & backward grains! */
#define REV_MASK   (REV_LEN - 1u)
#define CHO_LEN    2048u
#define CHO_MASK   (CHO_LEN - 1u)
#define DLY_LEN    16384u
#define DLY_MASK   (DLY_LEN - 1u)

/* Expanded 4-Line Prime Hadamard Cathedral Hall (4-6 sec lush Slowdive/Loveless wash!) */
#define FDN0_LEN   3301u
#define FDN1_LEN   4127u
#define FDN2_LEN   4951u
#define FDN3_LEN   5807u
#define AP0_LEN    389u
#define AP1_LEN    563u

static int16_t rev_buf[REV_LEN] GAZE_POOL;
static int16_t cho_l[CHO_LEN] GAZE_POOL;
static int16_t cho_r[CHO_LEN] GAZE_POOL;
static int16_t dly_l[DLY_LEN] GAZE_POOL;
static int16_t dly_r[DLY_LEN] GAZE_POOL;
static int16_t fdn0[FDN0_LEN] GAZE_POOL;
static int16_t fdn1[FDN1_LEN] GAZE_POOL;
static int16_t fdn2[FDN2_LEN] GAZE_POOL;
static int16_t fdn3[FDN3_LEN] GAZE_POOL;
static int16_t ap0_buf[AP0_LEN] GAZE_POOL;
static int16_t ap1_buf[AP1_LEN] GAZE_POOL;

/* Physical Karplus-Strong Plucked Electric Guitar Waveguides (14 KiB in .pool) */
#define KS_LEN     1024u
#define KS_MASK    (KS_LEN - 1u)
static int16_t ks_buf[GAZE_NV][KS_LEN] GAZE_POOL;

/* Dedicated Diffused Stairwell Boom Chamber for Booming Drum Kits (8 KiB in .pool)
 * Layout: [0..511] Allpass 1 (311 smp), [512..1023] Allpass 2 (467 smp), [1024..3071] Boom Chamber (2048 smp) */
#define DROOM_LEN    4096u
#define DROOM_AP_M   511u
#define DROOM_CH_OFF 1024u
#define DROOM_CH_M   2047u
static int16_t  droom_buf[DROOM_LEN] GAZE_POOL;
static uint32_t droom_ap1_w = 0u, droom_ap2_w = 0u, droom_w = 0u;
static int32_t  droom_lp_l = 0, droom_lp_r = 0;
static int32_t  droom_hp_x = 0, droom_hp_y = 0;

/* Pure 32-bit fractional string period (Q8 samples) from phase_inc (<1 cent accuracy, zero 64-bit div) */
static inline uint32_t ks_period_q8(uint32_t step)
{
    uint32_t s8 = step >> 8;
    if (s8 < 4500u) s8 = 4500u;
    uint32_t pq8 = 0xFFFFFFFFu / s8;
    if (pq8 > 250000u) pq8 = 250000u;  /* ~976 samples (~45 Hz) */
    if (pq8 < 5120u)   pq8 = 5120u;    /* 20 samples (~2205 Hz) */
    return pq8 - 64u;                  /* compensate 0.25-sample 75/25 loop filter delay */
}

/* One sample of a physical plucked steel guitar string + magnetic pickup differential tap */
static inline int32_t ks_string_step(int16_t *buf, uint16_t *wp, int16_t *prevp,
                                     int32_t *exc_lp, uint16_t *exc_cnt,
                                     uint32_t pq8, uint32_t beta_q8,
                                     int32_t fb_q12, int32_t exc_cut_q12, int32_t vel)
{
    uint32_t w = *wp;
    uint32_t d_int = pq8 >> 8;
    int32_t  d_frc = (int32_t)(pq8 & 255u);
    int32_t s0 = buf[(w - d_int) & KS_MASK];
    int32_t s1 = buf[(w - d_int - 1u) & KS_MASK];
    int32_t rd = s0 + (((s1 - s0) * d_frc) >> 8);
    int32_t lp = (rd * 3 + (int32_t)(*prevp)) >> 2;
    *prevp = (int16_t)rd;
    int32_t exc = 0;
    if (*exc_cnt > 0u) {
        int32_t nz = dsp_noise();
        *exc_lp += ((nz - *exc_lp) * exc_cut_q12) >> 12;
        exc = (*exc_lp * (72 + vel)) >> 7;
        (*exc_cnt)--;
    }
    int32_t wr = clamp16(((lp * fb_q12) >> 12) + exc);
    buf[w] = (int16_t)wr;
    uint32_t pk_off = (d_int * beta_q8) >> 8;
    if (pk_off < 2u) pk_off = 2u;
    int32_t pk_s = buf[(w - pk_off) & KS_MASK];
    *wp = (uint16_t)((w + 1u) & KS_MASK);
    return soft_sat((rd - pk_s) * 2);
}

/* FX pointers & filter states */
static uint32_t rev_w, cho_w, dly_w;
static uint32_t fdn_p0, fdn_p1, fdn_p2, fdn_p3, ap0_p, ap1_p;
static uint32_t shim_ph;
static uint32_t rev_grain_ph;
static uint32_t amp_trem_ph;
static int32_t  amp_trem_sm_l = 32767, amp_trem_sm_r = 32767;
static uint32_t cho_lfo_ph, wow_lfo_ph, flutter_lfo_ph;
static int32_t pre_hpf_x, pre_hpf_y;
static int32_t gtr_lp_z;            /* warm 2.4 kHz guitar body lowpass before wash/fuzz */
static int32_t cab_lp, cab_bp;
static int32_t dly_lp_l, dly_lp_r;
static int32_t fdn_lp[4];
static int32_t dc_x_l, dc_y_l, dc_x_r, dc_y_r;
static int32_t rev_lp;
static int32_t sm_cab_f = 1600, sm_fuzz_drv = 2000;
static int32_t sm_dly_l_q8 = 12000 << 8, sm_dly_r_q8 = 9000 << 8;

/* ---- v2.0: Dual-tracked stereo amp chains (L guitarist / R guitarist) ---- */
typedef struct {
    int32_t body_lp;                /* pre-fuzz 3 kHz body lowpass */
    int32_t hpx, hpy;               /* pre-fuzz DC/rumble high-pass */
    int32_t lp, bp;                 /* 2x-oversampled cabinet SVF */
    int32_t pres_lp;                /* presence shelf split */
    int32_t thump_lp;               /* cabinet low-end thump */
} gaze_amp_t;
static gaze_amp_t g_amp[2];

/* Click-free pedalboard bypass: bit set = pedal OFF.
 *   bit0 REV  bit1 FUZZ  bit2 TREM  bit3 CHOR  bit4 DLY  bit5 HALL  bit6 SHIM */
enum { BYP_REV = 0, BYP_FUZZ, BYP_TREM, BYP_CHOR, BYP_DLY, BYP_HALL, BYP_SHIM, BYP_N };
static volatile uint32_t g_fx_bypass = 0u;
static int32_t g_byp_gain[BYP_N] = {4096, 4096, 4096, 4096, 4096, 4096, 4096};

/* Modulated FDN (two lines chorus slowly -> no metallic ringing) */
static uint32_t fdn_mod_ph1, fdn_mod_ph3;
static uint32_t lead_morph_ph, lead_pan_ph;

/* Studio bus glue: feed-forward peak compressor + soft maximizer */
static int32_t bus_env = 0;
static int32_t bus_gain_q12 = 4096;
static volatile int32_t g_bus_gr_db10 = 0;   /* gain reduction for the meter, 0.1 dB */

/* Live tactile Jazzmaster Whammy Bar:
 * g_whammy_target in [-1000..+500]: -1000 = -3.0 semitones dive, 0 = rest, +500 = +1.5 st pull-up! */
static volatile int32_t g_whammy_target = 0;
static int32_t g_whammy_cur = 0;
/* Strum-coupled continuous Jazzmaster tremolo arm ("glide guitar" hand sway) */
static volatile int32_t g_ks_arm_tgt = 0;
static int32_t g_ks_arm_cur = 0;
static uint32_t g_ks_arm_ph = 0u;

/* Active live patch + dynamic section modulation */
static gaze_patch_t g_patch;
static volatile uint32_t g_bend_q16 = 65536u;
static volatile int32_t g_section_fuzz_boost = 0;
static volatile int32_t g_section_wash_boost = 0;
static volatile int32_t g_section_cab_boost  = 0;
static volatile int32_t g_section_wall_scale = 100;
static volatile int32_t g_rand_fuzz_off      = 0;
static volatile int32_t g_rand_cab_off       = 0;
static volatile int32_t g_rand_trem_dp_off   = 0;
static volatile int32_t g_rand_trem_rt_off   = 0;
static volatile int32_t g_rand_rev_off       = 0;
static volatile int32_t g_rand_cho_off       = 0;
static volatile int32_t g_rand_dly_off       = 0;
static volatile int32_t g_rand_hall_off      = 0;
static volatile int32_t g_rand_shim_off      = 0;
static volatile int32_t g_rand_wow_off       = 0;
static volatile uint32_t g_dsp_us = 0;
static volatile uint32_t g_dsp_peak_us = 0;

/* SLOOP-inspired live performance punch-in FX bitmask */
enum {
    PUNCH_TAPE_STOP = 1u << 0,
    PUNCH_BLOOM_MAX = 1u << 1,
    PUNCH_OCTAVIA   = 1u << 2,
    PUNCH_TREM_GATE = 1u << 3,
    PUNCH_LPF_WASH  = 1u << 4,
    PUNCH_DRUM_DROP = 1u << 5,
    PUNCH_FEEDBACK  = 1u << 6,
    PUNCH_FREEZE    = 1u << 7
};
static volatile uint32_t g_punch_fx = 0u;
static int32_t g_tape_speed_q16 = 65536;
static uint32_t g_trem_ph = 0u;
static int32_t g_fb_env = 0;
static uint32_t g_fb_ph1 = 0u, g_fb_ph2 = 0u;
static volatile uint8_t g_stereo_width = 75u; /* 0=vintage mono wall, 75=studio stereo, 100=widescreen */

/* Live oscilloscope ring for the 240x240 TFT screen */
#define SCOPE_N 64u
static volatile int8_t g_scope[SCOPE_N];
static uint32_t g_scope_w, g_scope_div;
static volatile int32_t g_peak_l, g_peak_r;

static void dsp_clear_fx(void)
{
    uint32_t i, v;
    for (i = 0; i < REV_LEN; i++) rev_buf[i] = 0;
    for (i = 0; i < CHO_LEN; i++) { cho_l[i] = 0; cho_r[i] = 0; }
    for (i = 0; i < DLY_LEN; i++) { dly_l[i] = 0; dly_r[i] = 0; }
    for (i = 0; i < FDN0_LEN; i++) fdn0[i] = 0;
    for (i = 0; i < FDN1_LEN; i++) fdn1[i] = 0;
    for (i = 0; i < FDN2_LEN; i++) fdn2[i] = 0;
    for (i = 0; i < FDN3_LEN; i++) fdn3[i] = 0;
    for (i = 0; i < AP0_LEN; i++) ap0_buf[i] = 0;
    for (i = 0; i < AP1_LEN; i++) ap1_buf[i] = 0;
    for (v = 0; v < GAZE_NV; v++)
        for (i = 0; i < KS_LEN; i++) ks_buf[v][i] = 0;
    for (i = 0; i < DROOM_LEN; i++) droom_buf[i] = 0;
    droom_ap1_w = droom_ap2_w = droom_w = 0u;
    droom_lp_l = droom_lp_r = 0;
    droom_hp_x = droom_hp_y = 0;
    pre_hpf_x = pre_hpf_y = 0;
    gtr_lp_z = 0;
    cab_lp = cab_bp = 0;
    dly_lp_l = dly_lp_r = 0;
    fdn_lp[0] = fdn_lp[1] = fdn_lp[2] = fdn_lp[3] = 0;
    dc_x_l = dc_y_l = dc_x_r = dc_y_r = 0;
    rev_lp = 0;
    shim_ph = 0;
    rev_grain_ph = 0;
    for (i = 0; i < 2u; i++) {
        g_amp[i].body_lp = g_amp[i].hpx = g_amp[i].hpy = 0;
        g_amp[i].lp = g_amp[i].bp = g_amp[i].pres_lp = g_amp[i].thump_lp = 0;
    }
    bus_env = 0;
    bus_gain_q12 = 4096;
}

static inline int32_t delay_read_q8(const int16_t *buf, uint32_t mask, uint32_t w, uint32_t d_q8)
{
    uint32_t di = d_q8 >> 8;
    uint32_t frac = d_q8 & 255u;
    int32_t a = buf[(w - di) & mask];
    int32_t b = buf[(w - di - 1u) & mask];
    return a + (((b - a) * (int32_t)frac) >> 8);
}

/* Dedicated 3-Mode 743ms Shoegaze Reverse Reverb Engine (shares 32768-sample rev_buf):
 *   REV_SPX90   : Yamaha SPX90 10-tap steep backward-exponential gate rush
 *   REV_BLOOM   : Alesis Midiverb II diffused billowing cloud with lush feedback
 *   REV_BACKGRN : True click-free dual-head time-reversed grain playback! */
static inline int32_t gaze_reverse_reverb_step(int32_t in_s, uint8_t mode, uint32_t win_len)
{
    int32_t rb;
    if (mode == REV_BACKGRN) {
        uint32_t glen = win_len & ~1u;
        if (glen < 6144u) glen = 6144u;
        if (glen > 29000u) glen = 29000u;
        uint32_t half = glen >> 1;
        if (rev_grain_ph >= glen) rev_grain_ph = 0u;
        uint32_t pA = rev_grain_ph;
        uint32_t pB = pA + half;
        if (pB >= glen) pB -= glen;
        int32_t wA = (pA < half) ? (int32_t)pA : (int32_t)(glen - 1u - pA);
        int32_t wB = (int32_t)half - wA;
        int32_t sA = rev_buf[(rev_w - 64u - pA) & REV_MASK];
        int32_t sB = rev_buf[(rev_w - 64u - pB) & REV_MASK];
        rb = (sA * wA + sB * wB) / (int32_t)half;
        rev_grain_ph += 2u;
        if (rev_grain_ph >= glen) rev_grain_ph -= glen;

        rev_lp += ((rb - rev_lp) * 2300) >> 12;
        rev_buf[rev_w] = (int16_t)soft_sat(in_s + ((rev_lp * 1150) >> 12));
        rev_w = (rev_w + 1u) & REV_MASK;
        return rev_lp;
    } else if (mode == REV_SPX90) {
        uint32_t t1 = (win_len * 14u) >> 7;
        uint32_t t2 = (win_len * 26u) >> 7;
        uint32_t t3 = (win_len * 39u) >> 7;
        uint32_t t4 = (win_len * 53u) >> 7;
        uint32_t t5 = (win_len * 67u) >> 7;
        uint32_t t6 = (win_len * 81u) >> 7;
        uint32_t t7 = (win_len * 94u) >> 7;
        uint32_t t8 = (win_len * 106u) >> 7;
        uint32_t t9 = (win_len * 117u) >> 7;
        uint32_t t10 = (win_len * 127u) >> 7;
        rb = (
            (int32_t)rev_buf[(rev_w - t1)  & REV_MASK] * 1 +
            (int32_t)rev_buf[(rev_w - t2)  & REV_MASK] * 2 +
            (int32_t)rev_buf[(rev_w - t3)  & REV_MASK] * 3 +
            (int32_t)rev_buf[(rev_w - t4)  & REV_MASK] * 5 +
            (int32_t)rev_buf[(rev_w - t5)  & REV_MASK] * 7 +
            (int32_t)rev_buf[(rev_w - t6)  & REV_MASK] * 10 +
            (int32_t)rev_buf[(rev_w - t7)  & REV_MASK] * 13 +
            (int32_t)rev_buf[(rev_w - t8)  & REV_MASK] * 17 +
            (int32_t)rev_buf[(rev_w - t9)  & REV_MASK] * 21 +
            (int32_t)rev_buf[(rev_w - t10) & REV_MASK] * 26
        ) / 105;
        rev_lp += ((rb - rev_lp) * 2100) >> 12;
        rev_buf[rev_w] = (int16_t)soft_sat(in_s + ((rev_lp * 1450) >> 12));
        rev_w = (rev_w + 1u) & REV_MASK;
        return rev_lp;
    } else {
        uint32_t t1 = (win_len * 18u) >> 7;
        uint32_t t2 = (win_len * 37u) >> 7;
        uint32_t t3 = (win_len * 59u) >> 7;
        uint32_t t4 = (win_len * 82u) >> 7;
        uint32_t t5 = (win_len * 105u) >> 7;
        uint32_t t6 = (win_len * 126u) >> 7;
        rb = (
            (int32_t)rev_buf[(rev_w - t1) & REV_MASK] * 2 +
            (int32_t)rev_buf[(rev_w - t2) & REV_MASK] * 4 +
            (int32_t)rev_buf[(rev_w - t3) & REV_MASK] * 6 +
            (int32_t)rev_buf[(rev_w - t4) & REV_MASK] * 9 +
            (int32_t)rev_buf[(rev_w - t5) & REV_MASK] * 12 +
            (int32_t)rev_buf[(rev_w - t6) & REV_MASK] * 15
        ) / 48;
        rev_lp += ((rb - rev_lp) * 1750) >> 12;
        rev_buf[rev_w] = (int16_t)soft_sat(in_s + ((rev_lp * 1950) >> 12));
        rev_w = (rev_w + 1u) & REV_MASK;
        return rev_lp;
    }
}

/* 4-Line Expanded Hadamard FDN Cathedral Hall + Dual-Grain Octave Shimmer.
 * Runs BEFORE the fuzz in Loveless Wash mode (fx_order==0) and AFTER delay in Indie/Slowdive mode! */
static inline int32_t fdn_read_mod(const int16_t *buf, uint32_t len, uint32_t p, uint32_t m_q8)
{
    uint32_t i0 = p + (m_q8 >> 8);
    uint32_t i1;
    int32_t frac = (int32_t)(m_q8 & 255u);
    if (i0 >= len) i0 -= len;
    i1 = i0 + 1u;
    if (i1 >= len) i1 -= len;
    int32_t a = buf[i0];
    int32_t b = buf[i1];
    return a + (((b - a) * frac) >> 8);
}

static inline void gaze_hall_step(int32_t h_in, int32_t hall_damp_q12, int32_t hall_fb_q12,
                                  int32_t shim_q12, uint32_t mod1_q8, uint32_t mod3_q8,
                                  int32_t *out_l, int32_t *out_r)
{
    int32_t ap0_d = ap0_buf[ap0_p];
    int32_t ap0_w = soft_sat((h_in * 3 >> 2) + (ap0_d >> 1));
    ap0_buf[ap0_p] = (int16_t)ap0_w;
    int32_t ap0_o = ap0_d - (ap0_w >> 1);
    if (++ap0_p >= AP0_LEN) ap0_p = 0;

    int32_t ap1_d = ap1_buf[ap1_p];
    int32_t ap1_w = soft_sat(ap0_o + (ap1_d >> 1));
    ap1_buf[ap1_p] = (int16_t)ap1_w;
    int32_t diff_in = ap1_d - (ap1_w >> 1);
    if (++ap1_p >= AP1_LEN) ap1_p = 0;

    int32_t d0 = fdn0[fdn_p0];
    int32_t d1 = fdn_read_mod(fdn1, FDN1_LEN, fdn_p1, mod1_q8);
    int32_t d2 = fdn2[fdn_p2];
    int32_t d3 = fdn_read_mod(fdn3, FDN3_LEN, fdn_p3, mod3_q8);
    fdn_lp[0] += ((d0 - fdn_lp[0]) * hall_damp_q12) >> 12;
    fdn_lp[1] += ((d1 - fdn_lp[1]) * hall_damp_q12) >> 12;
    fdn_lp[2] += ((d2 - fdn_lp[2]) * hall_damp_q12) >> 12;
    fdn_lp[3] += ((d3 - fdn_lp[3]) * hall_damp_q12) >> 12;

    int32_t sh_s = 0;
    if (shim_q12 > 32) {
        uint32_t pA = shim_ph;
        uint32_t pB = (shim_ph + 512u) & 1023u;
        int32_t wA = (pA < 512u) ? (int32_t)pA : (int32_t)(1023u - pA);
        int32_t wB = 511 - wA;
        uint32_t idxA = (fdn_p0 + FDN0_LEN - 1u - pA);
        if (idxA >= FDN0_LEN) idxA -= FDN0_LEN;
        uint32_t idxB = (fdn_p0 + FDN0_LEN - 1u - pB);
        if (idxB >= FDN0_LEN) idxB -= FDN0_LEN;
        int32_t grain = ((int32_t)fdn0[idxA] * wA + (int32_t)fdn0[idxB] * wB) >> 9;
        sh_s = (grain * shim_q12) >> 13;
        shim_ph = (shim_ph - 1u) & 1023u;
    }

    int32_t a0 = fdn_lp[0], a1 = fdn_lp[1], a2 = fdn_lp[2], a3 = fdn_lp[3];
    int32_t m0 = (a0 + a1 + a2 + a3) >> 1;
    int32_t m1 = (a0 - a1 + a2 - a3) >> 1;
    int32_t m2 = (a0 + a1 - a2 - a3) >> 1;
    int32_t m3 = (a0 - a1 - a2 + a3) >> 1;

    int32_t inj = (diff_in >> 1) + sh_s;
    fdn0[fdn_p0] = (int16_t)soft_sat(inj + ((m0 * hall_fb_q12) >> 12));
    fdn1[fdn_p1] = (int16_t)soft_sat(inj + ((m1 * hall_fb_q12) >> 12));
    fdn2[fdn_p2] = (int16_t)soft_sat(-inj + ((m2 * hall_fb_q12) >> 12));
    fdn3[fdn_p3] = (int16_t)soft_sat(-inj + ((m3 * hall_fb_q12) >> 12));
    if (++fdn_p0 >= FDN0_LEN) fdn_p0 = 0;
    if (++fdn_p1 >= FDN1_LEN) fdn_p1 = 0;
    if (++fdn_p2 >= FDN2_LEN) fdn_p2 = 0;
    if (++fdn_p3 >= FDN3_LEN) fdn_p3 = 0;

    *out_l = (d0 + d2) >> 1;
    *out_r = (d1 + d3) >> 1;
}

static inline uint32_t calc_inv_dt(uint32_t dt)
{
    uint32_t ds = dt >> 12;
    return 4194304u / (ds ? ds : 1u);
}

static void song_audio_tick(uint32_t n_frames);

/* One guitar amp channel (run twice = dual-tracked L/R wall):
 *   pre-HPF -> rational Muff fuzz (blend_q12 crossfades clean<->fuzz, so the bypass is click-free)
 *   -> 2x-oversampled resonant cab SVF -> low "thump" + 1.6 kHz presence shelf. */
static inline int32_t gaze_amp_run(gaze_amp_t *a, int32_t in, int32_t drv, int32_t oct_q12,
                                   int32_t blend_q12, int32_t clean_q2, int32_t bp_q5,
                                   int32_t cab_f, int32_t cab_q, int32_t pres_q12)
{
    a->hpy = ((a->hpy + in - a->hpx) * 3995) >> 12;
    a->hpx = in;
    int32_t x = a->hpy;
    int32_t cln = soft_sat((x * clean_q2) >> 2);
    int32_t y = cln;
    if (blend_q12 > 0) {
        int32_t fz = shoegaze_fuzz(x, drv, oct_q12);
        y = cln + (((fz - cln) * blend_q12) >> 12);
    }
    int32_t hp = y - a->lp - ((a->bp * cab_q) >> 12);
    a->bp = clamp16(a->bp + ((hp * cab_f) >> 12));
    a->lp = clamp16(a->lp + ((a->bp * cab_f) >> 12));
    hp = y - a->lp - ((a->bp * cab_q) >> 12);
    a->bp = clamp16(a->bp + ((hp * cab_f) >> 12));
    a->lp = clamp16(a->lp + ((a->bp * cab_f) >> 12));
    int32_t c = a->lp + ((a->bp * bp_q5) >> 5);
    /* 4x12 cabinet low thump (~110 Hz resonance feel) */
    a->thump_lp += ((c - a->thump_lp) * 64) >> 12;
    c += a->thump_lp >> 2;
    /* presence shelf: lift the 1.6 kHz+ pick definition that dense fuzz walls bury */
    a->pres_lp += ((c - a->pres_lp) * 900) >> 12;
    c += ((c - a->pres_lp) * pres_q12) >> 12;
    return (clamp16(c) * 7) >> 4;
}

/* ---- Main Audio Callback (stereo Q15 int32 L/R) ---- */
static void app_audio(int32_t *out, uint32_t n)
{
#ifndef DINGHY_WASM
    uint32_t dsp_t0 = fm1_ticks();
#endif
    uint32_t i, v;
    uint8_t algo = g_patch.algo & 7u;
    int32_t p_glide = g_patch.glide;
    int32_t p_fuzz = g_patch.fuzz + g_section_fuzz_boost + g_rand_fuzz_off;
    int32_t p_op2 = g_patch.op2_lvl;
    int32_t p_wash = g_patch.wash + g_section_wash_boost;
    int32_t p_rev = g_patch.rev_bloom + g_rand_rev_off;
    int32_t p_oct = g_patch.octavia;
    int32_t p_cab = g_patch.cab_lp + g_section_cab_boost + g_rand_cab_off;
    int32_t p_cho = g_patch.chorus + g_rand_cho_off;
    int32_t p_dly = g_patch.delay + g_rand_dly_off;
    int32_t p_hall = g_patch.hall + g_rand_hall_off;
    int32_t p_shim = g_patch.shimmer + g_rand_shim_off;
    int32_t p_detune = g_patch.detune;
    uint32_t op2_rq4 = FM_RATIO_Q4[g_patch.op2_ratio & 7u];
    int32_t p_op3 = g_patch.op3_lvl;
    int32_t p_op4fb = g_patch.op4_fb;
    int32_t p_lfo_r = g_patch.lfo_rate;
    int32_t p_lfo_d = g_patch.lfo_depth;
    int32_t p_wow = g_patch.wobble + g_rand_wow_off;
    int32_t p_wall_lv = (g_patch.wall_lvl * g_section_wall_scale) / 100;
    int32_t p_bass_lv = g_patch.bass_lvl;
    int32_t p_lead_lv = g_patch.lead;
    int32_t p_drum_lv = g_patch.drums;
    uint8_t fx_order = g_patch.fx_order;
    uint8_t gtr_model = g_patch.guitar_model % GTR_NMODELS;
    uint8_t rev_mode  = g_patch.rev_mode % REV_NMODES;
    uint32_t rev_win  = 6800u + (uint32_t)g_patch.rev_time * 236u; /* 154 ms .. 689 ms! */
    int32_t p_trem_dp = g_patch.trem_depth + g_rand_trem_dp_off;
    int32_t p_trem_rt = g_patch.trem_rate + g_rand_trem_rt_off;
    if (p_trem_dp < 0) p_trem_dp = 0; else if (p_trem_dp > 100) p_trem_dp = 100;
    if (p_trem_rt < 0) p_trem_rt = 0; else if (p_trem_rt > 100) p_trem_rt = 100;
    uint8_t trem_sh   = g_patch.trem_shape % TREM_NMODES;
    uint32_t amp_trem_inc = (uint32_t)(1600000u + p_trem_rt * 195000u);

    uint32_t pfx = g_punch_fx;
    int cloud_freeze = (pfx & PUNCH_FREEZE) != 0u;
    if (pfx & PUNCH_BLOOM_MAX) { p_rev = 100; p_wash = 100; p_hall = 98; }
    if (pfx & PUNCH_OCTAVIA)   { p_oct = 100; p_fuzz = 100; }
    if (pfx & PUNCH_LPF_WASH)  { p_cab = 12; }
    if (pfx & PUNCH_DRUM_DROP) { p_drum_lv = 0; }
    if (pfx & PUNCH_TAPE_STOP) {
        g_tape_speed_q16 -= 1400;
        if (g_tape_speed_q16 < 10000) g_tape_speed_q16 = 10000;
    } else if (g_tape_speed_q16 < 65536) {
        g_tape_speed_q16 += 3800;
        if (g_tape_speed_q16 > 65536) g_tape_speed_q16 = 65536;
    }
    if (pfx & PUNCH_FEEDBACK) {
        if (g_fb_env < 32767) { g_fb_env += 540; if (g_fb_env > 32767) g_fb_env = 32767; }
    } else if (g_fb_env > 0) {
        g_fb_env -= 420;
        if (g_fb_env < 0) g_fb_env = 0;
    }

    if (p_fuzz < 0) p_fuzz = 0; else if (p_fuzz > 100) p_fuzz = 100;
    if (p_wash < 0) p_wash = 0; else if (p_wash > 100) p_wash = 100;
    if (p_cab < 8)  p_cab = 8;  else if (p_cab > 100)  p_cab = 100;
    if (p_rev < 0)  p_rev = 0;  else if (p_rev > 100)  p_rev = 100;
    if (p_cho < 0)  p_cho = 0;  else if (p_cho > 100)  p_cho = 100;
    if (p_dly < 0)  p_dly = 0;  else if (p_dly > 100)  p_dly = 100;
    if (p_hall < 0) p_hall = 0; else if (p_hall > 100) p_hall = 100;
    if (p_shim < 0) p_shim = 0; else if (p_shim > 100) p_shim = 100;
    if (p_wow < 0)  p_wow = 0;  else if (p_wow > 100)  p_wow = 100;

    song_audio_tick(n);

    /* Smooth ADSR rates per 16-sample sub-block (min ~5ms attack -> ZERO note-on pops!) */
    int32_t atk_step = 2800 / (1 + (g_patch.attack * g_patch.attack) / 28);
    int32_t dec_step = 2000 / (1 + (g_patch.decay * g_patch.decay) / 16);
    int32_t sus_lvl  = (g_patch.sustain * 320);
    int32_t rel_step = 1600 / (1 + (g_patch.release * g_patch.release) / 10);
    if (atk_step < 6) atk_step = 6;
    if (dec_step < 4) dec_step = 4;
    if (rel_step < 3) rel_step = 3;

    int32_t glide_decay = 992 - (p_glide >> 2);
    if (glide_decay < 942) glide_decay = 942;
    if (glide_decay > 996) glide_decay = 996;
    uint32_t vib_inc = (uint32_t)(120000 + p_lfo_r * 16000);

    int32_t wash_q8 = 78 + ((p_wash * 212) / 100);
    int32_t rev_wet_q12 = ((p_rev * wash_q8) >> 8) * 34;
    if (rev_wet_q12 > 3850) rev_wet_q12 = 3850;
    int32_t target_fuzz_drv = 900 + (p_fuzz * p_fuzz * 46) / 100 + p_fuzz * 26;
    int32_t oct_q12 = p_oct * 18;

    /* 2x-oversampled SVF half-step cutoff: silky 2.2-6.2 kHz Celestion cabinet roll-off */
    int32_t target_cab_f = 520 + p_cab * 16;
    if (target_cab_f > 2100) target_cab_f = 2100;
    int32_t cab_q = 2450;

    int32_t cho_mix_q12 = ((p_cho * wash_q8) >> 8) * 35;
    if (cho_mix_q12 > 3700) cho_mix_q12 = 3700;
    int32_t cho_depth_q8 = 260 + p_cho * 12;
    uint32_t cho_lfo_inc = (uint32_t)(52000 + p_cho * 1600);
    /* Dual-layer tape warble: 0.5 Hz slow wow + 6.0 Hz cassette flutter! */
    uint32_t wow_lfo_inc = (uint32_t)(38000 + p_wow * 520);
    uint32_t flt_lfo_inc = (uint32_t)(540000 + p_wow * 2200);

    uint32_t bpm = g_patch.bpm < 60u ? 60u : g_patch.bpm;
    uint32_t dly_samples = (44100u * 45u) / bpm;
    if (dly_samples > DLY_LEN - 1200u) dly_samples = (44100u * 30u) / bpm;
    if (dly_samples > DLY_LEN - 1200u) dly_samples = DLY_LEN - 1200u;
    if (dly_samples < 1400u) dly_samples = 1400u;
    int32_t dly_wet_q12 = ((p_dly * wash_q8) >> 8) * 26;
    if (dly_wet_q12 > 3100) dly_wet_q12 = 3100;
    int32_t dly_fb_q12 = 900 + p_dly * 21;
    if (dly_fb_q12 > 3050) dly_fb_q12 = 3050;

    int32_t hall_wet_q12 = ((p_hall * wash_q8) >> 8) * 32;
    if (hall_wet_q12 > 3800) hall_wet_q12 = 3800;
    int32_t hall_fb_q12 = 1750 + p_hall * 19;
    if (hall_fb_q12 > 3760) hall_fb_q12 = 3760;
    int32_t hall_damp_q12 = 1650 + p_cab * 17;
    if (hall_damp_q12 > 3450) hall_damp_q12 = 3450;
    int32_t shim_q12 = p_shim * 22;

    /* Stereo amp parameters (PRE-FUZZ wash vs POST-FUZZ indie voicing) */
    int32_t fuzz_blend_base = fx_order ? (p_fuzz < 38 ? p_fuzz * 107 : 4096)
                                       : (p_fuzz < 30 ? p_fuzz * 136 : 4096);
    int32_t amp_clean_q2 = fx_order ? 6 : 5;
    int32_t amp_bp_q5 = fx_order ? 10 : 13; /* 13/32 = woody 4x12 upper-mid bark */
    /* presence: brighter when the cab is open, tamer for heavy fuzz, subtly voiced per guitar model */
    int32_t amp_pres_q12 = 2500 + p_cab * 16 - p_fuzz * 8;
    if (gtr_model == GTR_JAGUAR)        { amp_pres_q12 += 450; }
    else if (gtr_model == GTR_RICK12)   { amp_pres_q12 += 650; amp_bp_q5 -= 2; }
    else if (gtr_model == GTR_TELE)     { amp_bp_q5 += 4; }
    else if (gtr_model == GTR_ACOUSTIC) { amp_bp_q5 -= 3; amp_pres_q12 -= 200; }
    else if (gtr_model == GTR_BARITONE) { amp_pres_q12 -= 550; }
    if (amp_pres_q12 < 600) amp_pres_q12 = 600;
    else if (amp_pres_q12 > 3800) amp_pres_q12 = 3800;
    uint32_t byp = g_fx_bypass;

    /* Consume fresh heavy shoegaze drum & bass triggers smoothly */
    uint8_t dkit_cur = g_patch.drum_kit % DKIT_NMODES;
    int dkit_ac = (dkit_cur >= DKIT_ROOM);
#ifdef GAZE_AUDIT_SOLO
    GAZE_AUDIT_SOLO();                             /* tests/gaze_audit.c: solo one drum */
#endif
    if (g_drums.kick_trig) {
        int32_t kt = 10500 + (int32_t)g_drums.kick_trig * 135 + (dsp_noise() >> 6); /* humanized */
        g_drums.k_target = kt;
        g_drums.k_sub_env = (dkit_cur >= DKIT_SLAM) ? ((kt * 11) >> 4) : ((kt * 4) >> 4); /* v0.95: less 40 Hz rumble */
        g_drums.k_clk_env = (dkit_cur < DKIT_BRUSH) ? ((kt * 5) >> 3) : (kt >> 2); /* v0.95: every light kit knocks */
        g_drums.k_pitch_env = 32767;
        g_drums.kick_trig = 0;
    }
    if (g_drums.snare_trig) {
        int32_t st = 9000 + (int32_t)g_drums.snare_trig * 145 + (dsp_noise() >> 6);
        g_drums.s_target = st;
        g_drums.s_body_env = st;
        g_drums.s_pitch_env = 32767;
        g_drums.s_pitch_jit = (dsp_noise() >> 7); /* subtle +-2.5% per-hit acoustic head variation */
        g_drums.snare_trig = 0;
    }
    if (g_drums.tom_trig) {
        static const uint32_t TOM_INC[3] = { 10324000u, 14610000u, 18020000u }; /* 106, 150, 185 Hz */
        g_drums.t_target = 9500 + (int32_t)g_drums.tom_trig * 135;
        g_drums.t_base_inc = TOM_INC[g_drums.tom_pitch % 3u];
        g_drums.t_pitch_env = 32767;
        g_drums.tom_trig = 0;
    }
    if (g_drums.hat_trig) {
        uint8_t ht = g_drums.hat_trig;
        int32_t hum = dkit_ac ? (dsp_noise() >> 6) : 0;
        g_drums.h_is_crash = (ht >= 128u) ? 1u : 0u;
        g_drums.h_target = g_drums.h_is_crash ? (11000 + (int32_t)(ht & 127u) * 125 + hum)
                                              : (5200 + (int32_t)ht * 105 + hum);
        g_drums.hat_trig = 0;
    }
    if (g_drums.tamb_trig) {
        int32_t hum = dkit_ac ? (dsp_noise() >> 6) : 0;
        g_drums.tamb_target = 4800 + (int32_t)g_drums.tamb_trig * 120 + hum;
        g_drums.tamb_trig = 0;
    }
    if (g_bass.trig) {
        g_bass.env_target = 11500 + (int32_t)g_bass.vel * 145;
        if (!g_bass.cur_inc) g_bass.cur_inc = g_bass.inc;
        g_bass.trig = 0;
    }

    int32_t pk_l = 0, pk_r = 0;

    for (uint32_t blk = 0; blk < n; blk += 16u) {
        uint32_t b_end = blk + 16u;
        if (b_end > n) b_end = n;

        sm_cab_f += (target_cab_f - sm_cab_f) >> 3;
        sm_fuzz_drv += (target_fuzz_drv - sm_fuzz_drv) >> 3;
        g_whammy_cur += (g_whammy_target - g_whammy_cur) >> 2;
        int32_t wham_q16 = (g_whammy_cur * 11);

        /* Click-free pedalboard: each pedal fades in/out over ~23 ms */
        for (v = 0; v < BYP_N; v++) {
            int32_t tg = ((byp >> v) & 1u) ? 0 : 4096;
            if (g_byp_gain[v] < tg) { g_byp_gain[v] += 64; if (g_byp_gain[v] > tg) g_byp_gain[v] = tg; }
            else if (g_byp_gain[v] > tg) { g_byp_gain[v] -= 64; if (g_byp_gain[v] < tg) g_byp_gain[v] = tg; }
        }
        int32_t b_rev_wet  = (rev_wet_q12  * g_byp_gain[BYP_REV])  >> 12;
        int32_t b_blend    = (fuzz_blend_base * g_byp_gain[BYP_FUZZ]) >> 12;
        int32_t b_cho_mix  = (cho_mix_q12  * g_byp_gain[BYP_CHOR]) >> 12;
        int32_t b_dly_wet  = (dly_wet_q12  * g_byp_gain[BYP_DLY])  >> 12;
        int32_t b_hall_wet = (hall_wet_q12 * g_byp_gain[BYP_HALL]) >> 12;
        int32_t b_shim     = (shim_q12     * g_byp_gain[BYP_SHIM]) >> 12;
        /* With the fuzz off the amp runs clean: drive the clean path a little harder */
        int32_t b_drv = sm_fuzz_drv;

        /* Slow quadrature FDN tap modulation (0.31 Hz / 0.47 Hz, +/-5 samples) */
        fdn_mod_ph1 += 113000u * 16u;
        fdn_mod_ph3 += 171000u * 16u;
        uint32_t fdn_m1 = (uint32_t)(1536 + ((gaze_sine(fdn_mod_ph1) * 1300) >> 15));
        uint32_t fdn_m3 = (uint32_t)(1536 + ((gaze_sine(fdn_mod_ph3 + 1073741824u) * 1300) >> 15));

        /* Vocal lead: slow "ooh" <-> "aah" formant morph + gentle pan drift */
        lead_morph_ph += 19500u * 16u;    /* ~0.2 Hz */
        lead_pan_ph   += 7800u * 16u;     /* ~0.08 Hz */
        int32_t morph = (gaze_sine(lead_morph_ph) + 32768) >> 1;   /* 0..32767 */
        int32_t lpan = (gaze_sine(lead_pan_ph) * 7) >> 5;           /* +/- 22% */

        /* Bus glue: 3:1 above -9 dBFS, +3.4 dB makeup (gain target per block) */
        int32_t bus_gain_tgt = 6900;
        if (bus_env > 9500) {
            int32_t gq = 9500 + (bus_env - 9500) / 3;
            int32_t g12 = (int32_t)(((uint32_t)gq << 12) / (uint32_t)bus_env);
            bus_gain_tgt = (g12 * 6900) >> 12;
            g_bus_gr_db10 = 4096 - g12;
        } else {
            g_bus_gr_db10 = 0;
        }

        /* Dedicated Analog Amp Tremolo LFO */
        amp_trem_ph += amp_trem_inc;
        int32_t trem_tgt_l = 32767, trem_tgt_r = 32767;
        if (p_trem_dp > 0) {
            int32_t w_l = 0, w_r = 0;
            if (trem_sh == TREM_SINE) {
                w_l = (gaze_sine(amp_trem_ph) + 32768) >> 1;
                w_r = w_l;
            } else if (trem_sh == TREM_TRI) {
                int32_t s = (int32_t)amp_trem_ph >> 16;
                w_l = (s < 0 ? -s : s);
                w_r = w_l;
            } else if (trem_sh == TREM_CHOP) {
                int32_t s = gaze_sine(amp_trem_ph);
                w_l = (s > 0) ? 32767 : 3200;
                w_r = w_l;
            } else {
                w_l = (gaze_sine(amp_trem_ph) + 32768) >> 1;
                w_r = 32767 - w_l;
            }
            int32_t tdp = (p_trem_dp * g_byp_gain[BYP_TREM]) >> 12;
            trem_tgt_l = 32767 - (((32767 - w_l) * tdp) / 100);
            trem_tgt_r = 32767 - (((32767 - w_r) * tdp) / 100);
        }

        uint32_t v_step1[GAZE_NV], v_step2[GAZE_NV], v_step3[GAZE_NV], v_step4[GAZE_NV];
        uint32_t v_twin[GAZE_NV], v_tri[GAZE_NV], v_ks_pq8[GAZE_NV];
        uint32_t v_inv1[GAZE_NV], v_inv_tw[GAZE_NV], v_inv_tr[GAZE_NV];
        int32_t v_amp_tgt[GAZE_NV], v_pick[GAZE_NV], v_str_f[GAZE_NV], v_op2_eff[GAZE_NV], v_ks_fb[GAZE_NV];
        uint8_t v_active[GAZE_NV];

        /* Dual-layer Tape Warble: 0.5 Hz slow wow (+/-14c) + 6 Hz cassette flutter (+/-5c)! */
        wow_lfo_ph += wow_lfo_inc * 16u;
        flutter_lfo_ph += flt_lfo_inc * 16u;
        int32_t wow_mod = ((gaze_sine(wow_lfo_ph) * p_wow) >> 13)
                        + ((gaze_sine(flutter_lfo_ph) * p_wow) >> 15);

        /* Gentle zero-centered Jazzmaster arm sway (returns dead-in-tune with bass & lead!) */
        g_ks_arm_ph += 63300u * 16u; /* ~0.65 Hz languid vibrato-arm hand sway */
        g_ks_arm_cur += (g_ks_arm_tgt - g_ks_arm_cur) >> 3;
        g_ks_arm_tgt = (g_ks_arm_tgt * 945) >> 10; /* snaps cleanly back to concert pitch */
        int32_t ks_arm_sway = (p_glide >= 25) ? ((gaze_sine(g_ks_arm_ph) * p_glide) >> 13) : 0;
        int32_t ks_arm_mod = g_ks_arm_cur + ks_arm_sway;

        int32_t str_base_f = (gtr_model == GTR_RICK12)   ? 1520
                           : (gtr_model == GTR_JAGUAR)   ? 1380
                           : (gtr_model == GTR_TELE)     ? 1280
                           : (gtr_model == GTR_ACOUSTIC) ? 840
                           : (gtr_model == GTR_BARITONE) ? 640 : 940;
        /* Magnetic pickup position beta along string (Q8) & warm strum plectrum filter per Guitar Model */
        static const uint8_t KS_BETA[6] = { 56u, 36u, 49u, 46u, 28u, 69u };
        uint32_t ks_beta_q8 = KS_BETA[gtr_model];
        int32_t ks_exc_cut = (gtr_model == GTR_JAGUAR || gtr_model == GTR_TELE) ? 1450
                           : (gtr_model == GTR_RICK12) ? 1380
                           : (gtr_model == GTR_BARITONE) ? 980 : 1120;
        /* Quieter clean songs let individual strings breathe; fuzzy/washy patches fuse into velvety chord blooms! */
        uint8_t quiet_st = ((g_patch.style == STYLE_AMBIENT || g_patch.style == STYLE_SOUVLAKI || g_patch.style == STYLE_SOMETIMES) && p_fuzz < 60) ? 1u : 0u;
        int32_t ks_mix_q5 = quiet_st ? 10 : (p_fuzz >= 75 ? 5 : 7);
        uint32_t n_active = 0u;

        for (v = 0; v < GAZE_NV; v++) {
            gaze_voice_t *vc = &g_voices[v];

            if (vc->pend_trig) {
                if (vc->pend_delay > 16u) {
                    vc->pend_delay -= 16u;
                } else {
                    vc->pend_delay = 0u;
                    if (vc->env > 1200) {
                        vc->env_st = ENV_STEAL;
                    } else {
                        vc->pend_trig = 0u;
                        vc->cur_inc = vc->pend_inc;
                        vc->cur_vel = vc->pend_vel;
                        vc->env_st = ENV_ATK;
                        vc->pick_env = 28000;
                        vc->damp_env = 32767;
                        vc->glide_env = -(p_glide * 44 + 350);
                        vc->lfo_ph = v * 715827883u + (dsp_rng & 65535u);
                        {
                            uint32_t d_ex = ks_period_q8(vc->cur_inc) >> 8;
                            vc->ks_exc_cnt = (uint16_t)(d_ex < 220u ? d_ex : 220u);
                        }
                    }
                }
            }

            if (vc->env_st == ENV_STEAL) {
                vc->env -= 4500;
                if (vc->env <= 0) {
                    vc->env = 0;
                    vc->pend_trig = 0u;
                    vc->cur_inc = vc->pend_inc;
                    vc->cur_vel = vc->pend_vel;
                    vc->env_st = ENV_ATK;
                    vc->pick_env = 28000;
                    vc->damp_env = 32767;
                    vc->glide_env = -(p_glide * 44 + 350);
                    vc->lfo_ph = v * 715827883u + (dsp_rng & 65535u);
                    {
                        uint32_t d_ex = ks_period_q8(vc->cur_inc) >> 8;
                        vc->ks_exc_cnt = (uint16_t)(d_ex < 220u ? d_ex : 220u);
                    }
                }
            } else {
                if (!vc->gate && vc->env_st != ENV_OFF) vc->env_st = ENV_REL;
                switch (vc->env_st) {
                    case ENV_ATK:
                        vc->env += atk_step;
                        if (vc->env >= 32767) { vc->env = 32767; vc->env_st = ENV_DEC; }
                        break;
                    case ENV_DEC:
                        vc->env -= dec_step;
                        if (vc->env <= sus_lvl) { vc->env = sus_lvl; vc->env_st = ENV_SUS; }
                        break;
                    case ENV_SUS:
                        if (vc->env < sus_lvl) { vc->env += 64; if (vc->env > sus_lvl) vc->env = sus_lvl; }
                        else if (vc->env > sus_lvl) { vc->env -= 64; if (vc->env < sus_lvl) vc->env = sus_lvl; }
                        break;
                    case ENV_REL:
                        vc->env -= rel_step;
                        if (vc->env <= 0) { vc->env = 0; vc->env_st = ENV_OFF; }
                        break;
                    default:
                        vc->env = 0;
                        break;
                }
            }

            if (vc->env <= 0 && vc->amp_smooth <= 4) { vc->amp_smooth = 0; v_active[v] = 0; continue; }
            v_active[v] = 1;
            n_active++;

            vc->pick_env = (vc->pick_env * 830) >> 10; /* ~25ms realistic pick attack snap! */
            vc->damp_env = (vc->damp_env * 988) >> 10; /* ~290ms steel-string harmonic damping! */
            vc->glide_env = (vc->glide_env * glide_decay) >> 10;
            vc->lfo_ph += vib_inc;
            int32_t vib = (gaze_sine(vc->lfo_ph) * p_lfo_d) >> 12;

            /* Subtle analog string shimmer (+/-1.5..2c) so chords stay sweet & in tune! */
            static const int32_t CHORD_DET[GAZE_NV] = { -36, 30, -48, 42, -28, 38 };
            int32_t cdet = (CHORD_DET[v] * (20 + p_detune)) >> 6;
            int32_t pluck_snap = (quiet_st && p_glide < 30) ? (vc->pick_env >> 5) : 0;
            int32_t pitch_mod = (int32_t)g_bend_q16 + vc->glide_env + ks_arm_mod + cdet + pluck_snap + vib + wow_mod + wham_q16;
            if (g_tape_speed_q16 < 65536)
                pitch_mod = (int32_t)(((int64_t)pitch_mod * g_tape_speed_q16) >> 16);
            if (pitch_mod < 12000) pitch_mod = 12000;
            if (pitch_mod > 131072) pitch_mod = 131072;

            uint32_t s1 = (uint32_t)(((uint64_t)vc->cur_inc * (uint32_t)pitch_mod) >> 16);
            if (s1 < 65536u) s1 = 65536u;
            v_step1[v] = s1;
            v_inv1[v]  = calc_inv_dt(s1);
            v_ks_pq8[v] = ks_period_q8(s1);
            v_ks_fb[v]  = vc->gate ? 4092 : 4010;
            v_step2[v] = (s1 >> 4) * op2_rq4;
            v_step3[v] = s1 + (s1 >> 1);
            v_step4[v] = s1 << 1;

            /* Lush open-tuned detuned guitar chord spread (zero extra divisions for twin/tri inv_dt!) */
            uint32_t det_off = (s1 >> 11) * (uint32_t)(2 + (p_detune >> 3));
            if (gtr_model == GTR_RICK12) {
                v_twin[v]   = (s1 << 1) + det_off;     /* +12st shimmering 12-string octave pair */
                v_tri[v]    = s1 - det_off;
                v_inv_tw[v] = v_inv1[v] >> 1;
                v_inv_tr[v] = v_inv1[v];
            } else if (gtr_model == GTR_BARITONE) {
                v_twin[v]   = (s1 >> 1) + (det_off >> 1); /* -12st sub-octave baritone pair */
                v_tri[v]    = s1 + det_off;
                v_inv_tw[v] = v_inv1[v] << 1;
                v_inv_tr[v] = v_inv1[v];
            } else {
                v_twin[v]   = s1 + det_off;
                v_tri[v]    = s1 - det_off;
                v_inv_tw[v] = v_inv1[v];
                v_inv_tr[v] = v_inv1[v];
            }
            v_amp_tgt[v] = (vc->env * (int32_t)(32 + vc->cur_vel)) >> 10;
            v_pick[v] = vc->pick_env;
            /* Per-string damping cutoff: wide open on pick strike -> warm woody sustain */
            int32_t sf = str_base_f + ((vc->damp_env * 2200) >> 15) + (vc->cur_vel << 2);
            if (sf > 3600) sf = 3600;
            v_str_f[v] = sf;
            /* OP2 FM tapers from bright pick-harmonic chime into warm sustain (not static DX7 buzz!) */
            int32_t op2e = ((p_op2 * (1200 + (vc->damp_env >> 4))) >> 12) + (vc->pick_env >> 9);
            if (op2e > 125) op2e = 125;
            v_op2_eff[v] = op2e;
        }

        /* 8-Voice Human Shoegaze Vocal Lead Control (DREAM OOH / HAZE AAH / CHOIR AHH / ANGEL VOX / SOFT HUM / DUSK VOX / VELVET OH / SIGH ECHO) */
        uint8_t lead_v = g_patch.lead_voice % LEAD_NVOICES;
        if (g_lead.trig) {
            g_lead.chiff_env = 28000;
            g_lead.bell_env  = 32767;
            g_lead.glide_env = (lead_v == LEAD_GLIDE) ? -1800   /* dreamy ~50c upward sigh glide */
                             : (lead_v == LEAD_EBOW)  ? -850    /* ~24c gentle choir ensemble scoop */
                             : (lead_v == LEAD_CELLO) ? -1000   /* ~28c warm baritone croon scoop */
                             : -1250;                           /* ~35c upward human vocal scoop */
            g_lead.vib_env = 0;                                 /* delayed human vibrato on ALL 8 vocals */
            g_lead.trig = 0u;
        }
        g_lead.chiff_env = (g_lead.chiff_env * 880) >> 10;
        g_lead.bell_env  = (g_lead.bell_env * 994) >> 10;
        g_lead.glide_env = (g_lead.glide_env * ((lead_v == LEAD_GLIDE) ? 965 : 950)) >> 10;

        int32_t v_tgt_q12 = (int32_t)(g_lead.vowel_tgt > 2u ? 2u : g_lead.vowel_tgt) * 2048;
        g_lead.vowel_sm += (v_tgt_q12 - g_lead.vowel_sm) >> 5;
        if (g_lead.gate) {
            if (g_lead.vib_env < 32767) { g_lead.vib_env += 36; if (g_lead.vib_env > 32767) g_lead.vib_env = 32767; }
        } else {
            g_lead.vib_env = (g_lead.vib_env * 960) >> 10;
        }

        int32_t l_atk = (lead_v == LEAD_EBOW)  ? 280            /* slow blooming cathedral choir swell */
                      : (lead_v == LEAD_CELLO) ? 360            /* warm baritone onset */
                      : (lead_v == LEAD_GLIDE) ? 320 : 420;
        int32_t l_rel = (lead_v == LEAD_EBOW)  ? 155
                      : (lead_v == LEAD_CELLO) ? 165
                      : (lead_v == LEAD_GLIDE) ? 150 : 185;
        if (g_lead.gate) {
            if (g_lead.env < 32767) { g_lead.env += l_atk; if (g_lead.env > 32767) g_lead.env = 32767; }
        } else {
            if (g_lead.env > 0) { g_lead.env -= l_rel; if (g_lead.env < 0) g_lead.env = 0; }
        }
        if (g_lead.target_inc) {
            if (!g_lead.cur_inc) g_lead.cur_inc = g_lead.target_inc;
            else {
                int32_t diff = (int32_t)(g_lead.target_inc - g_lead.cur_inc);
                g_lead.cur_inc += (uint32_t)(diff >> 4);
            }
        }
        g_lead.vib_ph += (lead_v == LEAD_CELLO || lead_v == LEAD_EBOW) ? 455000u : 495000u; /* ~4.6-5.1 Hz natural human vibrato */
        int32_t vib_amt = (((lead_v == LEAD_CELLO || lead_v == LEAD_EBOW) ? 16 : 20) + (p_lfo_d >> 3)) * g_lead.vib_env >> 15;
        int32_t lead_vib = (gaze_sine(g_lead.vib_ph) * vib_amt) >> 12;
        int32_t lead_pm = 65536 + g_lead.glide_env + lead_vib + wow_mod + (wham_q16 >> 1);
        if (lead_pm < 16384) lead_pm = 16384;
        uint32_t lead_inc = (uint32_t)(((uint64_t)g_lead.cur_inc * (uint32_t)lead_pm) >> 16);
        if (lead_inc < 65536u) lead_inc = 65536u;
        uint32_t lead_inv = calc_inv_dt(lead_inc);
        uint32_t lead_twin_inc = lead_inc + (lead_inc >> 8); /* +7c double-tracked vocal twin */
        uint32_t lead_twin_inv = calc_inv_dt(lead_twin_inc);
        /* 3rd oscillator: -7c choir ensemble voice for CHOIR AHH, sub-octave chest warmth for DUSK VOX */
        uint32_t lead_mod_inc = (lead_v == LEAD_EBOW)  ? (lead_inc - (lead_inc >> 8))
                              : (lead_v == LEAD_CELLO) ? (lead_inc >> 1)
                              : (lead_inc << 1);
        uint32_t lead_mod_inv = calc_inv_dt(lead_mod_inc);

        /* Companion Chord-Tone Vocal Harmony Duet (shares vibrato, tape wobble & glide!) */
        if (g_lead.harm_target_inc) {
            if (!g_lead.harm_cur_inc) g_lead.harm_cur_inc = g_lead.harm_target_inc;
            else {
                int32_t hdiff = (int32_t)(g_lead.harm_target_inc - g_lead.harm_cur_inc);
                g_lead.harm_cur_inc += (uint32_t)(hdiff >> 4);
            }
        }
        g_lead.harm_lvl_sm += ((int32_t)g_lead.harm_lvl_tgt - g_lead.harm_lvl_sm) >> 5;
        uint32_t harm_inc = 0u, harm_inv = 0u;
        if (g_lead.harm_lvl_sm > 32 && g_lead.harm_cur_inc) {
            harm_inc = (uint32_t)(((uint64_t)g_lead.harm_cur_inc * (uint32_t)lead_pm) >> 16);
            if (harm_inc < 65536u) harm_inc = 65536u;
            harm_inv = calc_inv_dt(harm_inc);
        }

        /* 3-Formant Vocal Tract targets (f_q12 ~= fc * 0.5836 @ 44.1 kHz) driven by vowel_sm + slow mouth drift */
        int32_t v_open = g_lead.vowel_sm + ((morph - 16384) >> 5);
        if (v_open < 0) v_open = 0;
        if (v_open > 4096) v_open = 4096;
        int32_t vf1 = 184, vf2 = 420, vf3 = 1400, v_f3_mix = 6, v_breath = 5, v_f1_lp_mix = 6;
        if (lead_v == LEAD_VOX) {          /* DREAM OOH: whispered "oo" (315/720 Hz) -> "oh" in chorus */
            vf1 = 184 + ((v_open * 84) >> 12);
            vf2 = 420 + ((v_open * 135) >> 12);
            vf3 = 1380; v_f3_mix = 6; v_breath = 6;
        } else if (lead_v == LEAD_FLUTE) { /* HAZE AAH: breathy "oh" -> open "ah" (610/1180 Hz) on chorus peaks */
            vf1 = 250 + ((v_open * 106) >> 12);
            vf2 = 520 + ((v_open * 169) >> 12);
            vf3 = 1420; v_f3_mix = 8; v_breath = 7;
        } else if (lead_v == LEAD_EBOW) {  /* CHOIR AHH: lush 3-voice (-7c/0c/+7c) tape choir "uh" -> "ah" */
            vf1 = 265 + ((v_open * 80) >> 12);
            vf2 = 600 + ((v_open * 140) >> 12);
            vf3 = 1440; v_f3_mix = 9; v_breath = 7;
        } else if (lead_v == LEAD_BELL) {  /* ANGEL VOX: ethereal high "oo" -> airy "ee" (1750 Hz) + F3 shimmer */
            vf1 = 180 + ((v_open * 34) >> 12);
            vf2 = 450 + ((v_open * 571) >> 12);
            vf3 = 1480; v_f3_mix = 12; v_breath = 8;
        } else if (lead_v == LEAD_REED) {  /* SOFT HUM: intimate closed "mm" (260/620 Hz) -> soft "oo" */
            vf1 = 152 + ((v_open * 40) >> 12);
            vf2 = 362 + ((v_open * 68) >> 12);
            vf3 = 1320; v_f3_mix = 4; v_breath = 4;
        } else if (lead_v == LEAD_CELLO) { /* DUSK VOX: warm low baritone "oo" -> "aw" with chest resonance */
            vf1 = 198 + ((v_open * 72) >> 12);
            vf2 = 445 + ((v_open * 95) >> 12);
            vf3 = 1300; v_f3_mix = 4; v_breath = 5; v_f1_lp_mix = 9;
        } else if (lead_v == LEAD_FUZZG) { /* VELVET OH: warm chest-register "oh" -> "aw" (390..520 / 780..940 Hz) */
            vf1 = 228 + ((v_open * 76) >> 12);
            vf2 = 455 + ((v_open * 94) >> 12);
            vf3 = 1340; v_f3_mix = 5; v_breath = 7;
        } else if (lead_v == LEAD_GLIDE) { /* SIGH ECHO: airy whisper-soft "hh-oo" -> "hh-eh" with extra breath */
            vf1 = 195 + ((v_open * 110) >> 12);
            vf2 = 480 + ((v_open * 360) >> 12);
            vf3 = 1460; v_f3_mix = 11; v_breath = 11;
        }

        /* Warm Portamento Shoegaze Bass with subtle per-song tonal character (4 vintage flavors) */
        uint8_t b_char = (uint8_t)((g_patch.style + (g_patch.seed & 3u)) & 3u);
        if (g_bass.inc) {
            if (!g_bass.cur_inc) g_bass.cur_inc = g_bass.inc;
            else {
                uint32_t b_glide_sh = (b_char == 0u) ? 4u : (b_char == 2u) ? 2u : 3u;
                g_bass.cur_inc += (uint32_t)((int32_t)(g_bass.inc - g_bass.cur_inc) >> b_glide_sh);
            }
        }
        uint32_t bass_inc = (uint32_t)(((uint64_t)g_bass.cur_inc * (uint32_t)(65536 + (wow_mod >> 1))) >> 16);
        uint32_t bass_tri_inc = bass_inc + (bass_inc >> ((b_char == 2u) ? 8u : 9u)); /* +4c or +7c woody warmth */
        if (g_bass.env_target > 0) {
            g_bass.env += (g_bass.env_target - g_bass.env) >> 2;
            if (g_bass.env >= g_bass.env_target - 128) g_bass.env_target = 0;
        } else if (g_bass.gate) {
            if (g_bass.env > 15500) g_bass.env = (g_bass.env * 1018) >> 10;
        } else {
            g_bass.env = (g_bass.env * 968) >> 10;
            if (g_bass.env < 20) g_bass.env = 0;
        }

        /* Heavy Shoegaze Drum Envelopes (Sub-Kick, Dual-Body Snare, Toms, Hat/Crash) */
        uint32_t k_step = 0, k_sub_step = 0, t_step = 0;
        if (g_drums.k_target > 0) {
            g_drums.k_env += (g_drums.k_target - g_drums.k_env) >> 1;
            if (g_drums.k_env >= g_drums.k_target - 256) g_drums.k_target = 0;
        }
        if (g_drums.k_env > 16 || g_drums.k_sub_env > 16) {
            int32_t k_boom = (dkit_cur >= DKIT_SLAM);
            if (k_boom) {
                /* Warm vintage 26" felt kick (~66 Hz fundamental, controlled sub, zero headphone ear-pressure) */
                g_drums.k_pitch_env = (g_drums.k_pitch_env * 3950) >> 12;
                if (!g_drums.k_target) g_drums.k_env = (g_drums.k_env * 4062) >> 12; /* ~100 ms warm body */
                g_drums.k_sub_env = (g_drums.k_sub_env * ((dkit_cur == DKIT_SLAM) ? 4076 : 4072)) >> 12; /* ~175 ms / ~145 ms gentle tail */
                g_drums.k_clk_env = (g_drums.k_clk_env * 700) >> 10;               /* soft felt beater, no slap */
                k_step     = 6400000u + (uint32_t)(g_drums.k_pitch_env * 250);     /* 155 -> 66 Hz warm wood kick */
                k_sub_step = 5450000u + (uint32_t)(g_drums.k_pitch_env * 32);      /* 56 Hz controlled low warmth */
            } else {
                g_drums.k_pitch_env = (g_drums.k_pitch_env * 952) >> 10; /* v0.95: a slower drop you hear as a thump */
                /* v0.95: a kick with a body (~45 ms to -20 dB, the sub ~70 ms), not an 8 ms click */
                if (!g_drums.k_target) g_drums.k_env = (g_drums.k_env * 1004) >> 10;
                g_drums.k_sub_env = (g_drums.k_sub_env * 1010) >> 10;
                g_drums.k_clk_env = (g_drums.k_clk_env * 910) >> 10;       /* v0.95: a ~4 ms knock, was ~1.4 ms */
                /* v0.95: the body settles at 58 / 55 Hz (was 52 / 40 Hz, felt more than heard) */
                k_step = (dkit_cur == DKIT_STD)
                       ? (5650000u + (uint32_t)(g_drums.k_pitch_env * 390)) /* 180 -> 58 Hz driving punch */
                       : (5350000u + (uint32_t)(g_drums.k_pitch_env * 340)); /* 160 -> 55 Hz */
                k_sub_step = 4300000u + (uint32_t)(g_drums.k_pitch_env * 42);
            }
        } else {
            g_drums.k_env = 0; g_drums.k_sub_env = 0; g_drums.k_clk_env = 0;
        }

        uint32_t s_step1 = 18500000u, s_step2 = 17200000u;
        if (g_drums.s_target > 0) {
            g_drums.s_env += (g_drums.s_target - g_drums.s_env) >> 1;
            if (g_drums.s_env >= g_drums.s_target - 256) g_drums.s_target = 0;
        } else if (g_drums.s_env > 16) {
            if (dkit_cur >= DKIT_SLAM) {
                /* Lush ~130 ms room-blooming snare wire sustain */
                g_drums.s_env = (g_drums.s_env * ((dkit_cur == DKIT_SLAM) ? 4070 : 4064)) >> 12;
            } else {
                /* v0.95: snare wires that ring (~40 ms to -20 dB) instead of a 6 ms tick */
                int32_t s_dec = (dkit_cur == DKIT_ROOM) ? 1000
                              : (dkit_cur == DKIT_BRUSH) ? 1002 : 998;
                g_drums.s_env = (g_drums.s_env * s_dec) >> 10;
            }
        } else g_drums.s_env = 0;
        if (g_drums.s_body_env > 16) {
            if (dkit_cur >= DKIT_SLAM) {
                /* Deep 14x6.5" resonant snare shell: ~175 ms / ~150 ms warm ringing shell */
                g_drums.s_body_env  = (g_drums.s_body_env * ((dkit_cur == DKIT_SLAM) ? 4076 : 4072)) >> 12;
                g_drums.s_pitch_env = (g_drums.s_pitch_env * 3910) >> 12;
            } else {
                g_drums.s_body_env  = (g_drums.s_body_env * 996) >> 10;     /* v0.95: the shell rings ~35 ms */
                g_drums.s_pitch_env = (g_drums.s_pitch_env * 820) >> 10;
            }
            if (dkit_ac) {
                uint32_t base_s = (dkit_cur == DKIT_BRUSH)   ? 14200000u
                                : (dkit_cur == DKIT_SLAM)    ? 14200000u /* ~146 Hz warm resonant snare shell */
                                : (dkit_cur == DKIT_THUNDER) ? 15200000u /* ~156 Hz woody thunder snare */
                                : 17100000u;
                int32_t jit = g_drums.s_pitch_jit * 1600;
                s_step1 = (uint32_t)((int32_t)base_s + jit) + (uint32_t)(g_drums.s_pitch_env * 220);
                s_step2 = s_step1 - (s_step1 >> 4);
            }
        } else {
            g_drums.s_body_env = 0;
            g_drums.s_pitch_env = 0;
        }

        if (g_drums.t_target > 0) {
            g_drums.t_env += (g_drums.t_target - g_drums.t_env) >> 1;
            if (g_drums.t_env >= g_drums.t_target - 256) g_drums.t_target = 0;
        } else if (g_drums.t_env > 16) {
            if (dkit_cur >= DKIT_SLAM) {
                g_drums.t_env = (g_drums.t_env * 4072) >> 12; /* ~145 ms warm woody resonant floor/rack toms */
            } else {
                g_drums.t_env = (g_drums.t_env * 964) >> 10;
            }
        } else g_drums.t_env = 0;
        if (g_drums.t_env > 16) {
            if (dkit_cur >= DKIT_SLAM) {
                /* Settle at woody ~80 / 112 / 139 Hz tom fundamentals (no 43 Hz sub-sine headphone pressure!) */
                g_drums.t_pitch_env = (g_drums.t_pitch_env * 3955) >> 12;
                uint32_t tb = g_drums.t_base_inc;
                t_step = ((tb * 3u) >> 2) + (uint32_t)(((uint64_t)(tb >> 1) * (uint32_t)g_drums.t_pitch_env) >> 15);
            } else {
                g_drums.t_pitch_env = (g_drums.t_pitch_env * 930) >> 10;
                uint32_t tb = g_drums.t_base_inc;
                t_step = (tb >> 1) + (uint32_t)(((uint64_t)(tb >> 1) * (uint32_t)g_drums.t_pitch_env) >> 15);
            }
        }

        if (g_drums.h_target > 0) {
            g_drums.h_env += (g_drums.h_target - g_drums.h_env) >> 1;
            if (g_drums.h_env >= g_drums.h_target - 256) g_drums.h_target = 0;
        } else if (g_drums.h_env > 16) {
            int32_t h_dec = g_drums.h_is_crash ? ((dkit_cur == DKIT_BRUSH || dkit_cur == DKIT_SLAM) ? 997 : 995)
                                               : ((dkit_cur == DKIT_BRUSH) ? 944 : (dkit_cur >= DKIT_SLAM) ? 938 : 918);
            g_drums.h_env = (g_drums.h_env * h_dec) >> 10;
        } else g_drums.h_env = 0;

        if (g_drums.tamb_target > 0) {
            g_drums.tamb_env += (g_drums.tamb_target - g_drums.tamb_env) >> 2; /* soft brushed attack */
            if (g_drums.tamb_env >= g_drums.tamb_target - 256) g_drums.tamb_target = 0;
        } else if (g_drums.tamb_env > 16) {
            g_drums.tamb_env = (g_drums.tamb_env * 968) >> 10; /* airy ~80 ms tambourine shimmer */
        } else g_drums.tamb_env = 0;

        /* Chorus & Tape Delay smooth LFO targets */
        cho_lfo_ph += cho_lfo_inc * 16u;
        int32_t clfo_l = gaze_sine(cho_lfo_ph);
        int32_t clfo_r = gaze_sine(cho_lfo_ph + 1073741824u);
        uint32_t cho_d_l = (uint32_t)(1800 + ((clfo_l * cho_depth_q8) >> 15));
        uint32_t cho_d_r = (uint32_t)(1800 + ((clfo_r * cho_depth_q8) >> 15));
        int32_t dly_wow_q8 = (gaze_sine(wow_lfo_ph) * p_wow) >> 11;
        int32_t tgt_dly_l = (int32_t)(dly_samples << 8) + dly_wow_q8;
        int32_t tgt_dly_r = (int32_t)((dly_samples * 3u / 4u) << 8) - dly_wow_q8;
        sm_dly_l_q8 += (tgt_dly_l - sm_dly_l_q8) >> 4;
        sm_dly_r_q8 += (tgt_dly_r - sm_dly_r_q8) >> 4;

        for (i = blk; i < b_end; i++) {
            int32_t wall_l = 0, wall_r = 0;

            /* 1) Polyphonic Band-Limited Triple-Osc Electric Guitar + 4-Op FM + Pick Burst */
            for (v = 0; v < GAZE_NV; v++) {
                if (!v_active[v]) continue;
                gaze_voice_t *vc = &g_voices[v];
                vc->amp_smooth += (v_amp_tgt[v] - vc->amp_smooth) >> 4;

                vc->ph1 += v_step1[v];
                vc->ph2 += v_step2[v];
                vc->ph3 += v_step3[v];
                vc->ph4 += v_step4[v];
                vc->ph_twin += v_twin[v];
                vc->ph_tri  += v_tri[v];

                uint32_t fb_pm = (uint32_t)((vc->op4_prev * p_op4fb) << 7);
                int32_t o4 = gaze_sine(vc->ph4 + fb_pm);
                vc->op4_prev = o4;
                int32_t o3, o2, o1, v_out;

                int32_t op2_eff = v_op2_eff[v];

                switch (algo) {
                    case 0:
                        o3 = gaze_sine(vc->ph3 + (uint32_t)((o4 * p_op3) << 8));
                        o2 = gaze_sine(vc->ph2 + (uint32_t)((o3 * p_op3) << 8));
                        o1 = gaze_guitar_model(vc->ph1 + (uint32_t)((o2 * op2_eff) << 8), v_step1[v], v_inv1[v], gtr_model);
                        v_out = o1;
                        break;
                    case 1:
                        o3 = gaze_sine(vc->ph3);
                        o2 = gaze_sine(vc->ph2 + (uint32_t)(((o4 + o3) * p_op3) << 7));
                        o1 = gaze_guitar_model(vc->ph1 + (uint32_t)((o2 * op2_eff) << 8), v_step1[v], v_inv1[v], gtr_model);
                        v_out = o1;
                        break;
                    case 2:
                        o3 = gaze_sine(vc->ph3 + (uint32_t)((o4 * p_op3) << 8));
                        o2 = gaze_sine(vc->ph2 + (uint32_t)((o4 * p_op3) << 7));
                        o1 = gaze_guitar_model(vc->ph1 + (uint32_t)((o2 * op2_eff) << 8) + (uint32_t)((o3 * p_op3) << 7), v_step1[v], v_inv1[v], gtr_model);
                        v_out = o1;
                        break;
                    case 3:
                        o3 = gaze_sine(vc->ph3 + (uint32_t)((o4 * p_op3) << 8));
                        o2 = gaze_sine(vc->ph2);
                        o1 = gaze_guitar_model(vc->ph1 + (uint32_t)((o2 * op2_eff) << 8), v_step1[v], v_inv1[v], gtr_model);
                        v_out = (o1 * 20 + o3 * 12) >> 5;
                        break;
                    case 4:
                        o3 = gaze_sine(vc->ph3 + (uint32_t)((o4 * p_op3) << 7));
                        o2 = gaze_sine(vc->ph2 + (uint32_t)((o4 * p_op2) << 6));
                        o1 = gaze_guitar_model(vc->ph1 + (uint32_t)((o2 * op2_eff) << 7), v_step1[v], v_inv1[v], gtr_model);
                        v_out = (o1 * 22 + o3 * 10) >> 5;
                        break;
                    case 5:
                        o3 = gaze_sine(vc->ph3 + (uint32_t)((o4 * p_op3) << 8));
                        o2 = gaze_sine(vc->ph2);
                        o1 = gaze_guitar_model(vc->ph1, v_step1[v], v_inv1[v], gtr_model);
                        v_out = ((o1 * 17) + ((o2 * p_op2) >> 2) + ((o3 * p_op3) >> 3)) >> 5;
                        break;
                    case 6:
                        o3 = gaze_sine(vc->ph3 + (uint32_t)((o4 * p_op3) << 8));
                        o2 = gaze_sine(vc->ph2 + (uint32_t)((o4 * p_op3) << 8));
                        o1 = gaze_guitar_model(vc->ph1 + (uint32_t)((o2 * op2_eff) << 8), v_step1[v], v_inv1[v], gtr_model);
                        v_out = (o1 * 20 + o3 * 12) >> 5;
                        break;
                    default:
                        o3 = gaze_sine(vc->ph3);
                        o2 = gaze_sine(vc->ph2);
                        o1 = gaze_guitar_model(vc->ph1, v_step1[v], v_inv1[v], gtr_model);
                        v_out = ((o1 * 14) + ((o2 * p_op2) >> 2) + ((o3 * p_op3) >> 3) + (o4 * 5)) >> 5;
                        break;
                }

                /* Physical Karplus-Strong plucked electric guitar string + pickup-combed sustain body! */
                int32_t ks_s = ks_string_step(ks_buf[v], &vc->ks_w, &vc->ks_prev, &vc->ks_exc_lp,
                                              &vc->ks_exc_cnt, v_ks_pq8[v], ks_beta_q8,
                                              v_ks_fb[v], ks_exc_cut, vc->cur_vel);
                int32_t twin = gaze_polyblep_saw(vc->ph_twin, v_twin[v], v_inv_tw[v]);
                int32_t tri  = gaze_polyblep_saw(vc->ph_tri,  v_tri[v],  v_inv_tr[v]);
                int32_t raw_l = (v_out * 22 + twin * 7 + tri * 3) >> 5;
                int32_t raw_r = (v_out * 22 + twin * 3 + tri * 7) >> 5;
                int32_t sf = v_str_f[v];
                vc->str_lp_l += ((raw_l - vc->str_lp_l) * sf) >> 12;
                vc->str_lp_r += ((raw_r - vc->str_lp_r) * sf) >> 12;
                int32_t sus_m = 32 - ks_mix_q5;
                int32_t vo_l = (ks_s * ks_mix_q5 + vc->str_lp_l * sus_m) >> 5;
                int32_t vo_r = (ks_s * ks_mix_q5 + vc->str_lp_r * sus_m) >> 5;
                if (v_pick[v] > 180) {
                    /* Soft warm felt/celluloid pick touch (subdued on fuzzy/washy patches so strings never scrape!) */
                    int32_t pn = dsp_noise();
                    vc->pick_lp  += ((pn - vc->pick_lp) * 1350) >> 12;
                    vc->pick_lp2 += ((vc->pick_lp - vc->pick_lp2) * 580) >> 12;
                    int32_t pk = ((vc->pick_lp - vc->pick_lp2) * v_pick[v]) >> ((p_fuzz >= 65 || p_wash >= 80) ? 19 : 18);
                    vo_l += pk;
                    vo_r += pk;
                }
                {
                    static const int32_t VP_WIDE[GAZE_NV] = {45, 19, 42, 22, 44, 20};
                    static const int32_t VP_WALL[GAZE_NV] = {36, 28, 35, 29, 34, 30};
                    int32_t vpl = quiet_st ? VP_WIDE[v] : VP_WALL[v];
                    int32_t a_l = (vo_l * vc->amp_smooth) >> 14;
                    int32_t a_r = (vo_r * vc->amp_smooth) >> 14;
                    wall_l += (a_l * vpl) >> 5;
                    wall_r += (a_r * (64 - vpl)) >> 5;
                }
            }
            /* Warm guitar body lowpass + asymmetric tube preamp chord crunch before wash/fuzz!
             * Division-free scaling (~1/136 for 1-4 voices, ~1/164 when 5-6 voices stack live over song). */
            {
                int32_t wg = p_wall_lv * (n_active > 4u ? 25 : 30);
                wall_l = (wall_l * wg) >> 12;
                wall_r = (wall_r * wg) >> 12;
            }
            g_amp[0].body_lp += ((wall_l - g_amp[0].body_lp) * 2100) >> 12;
            g_amp[1].body_lp += ((wall_r - g_amp[1].body_lp) * 2100) >> 12;
            int32_t gb_l = g_amp[0].body_lp;
            int32_t gb_r = g_amp[1].body_lp;
            if (!quiet_st) {
                /* 12AX7 tube guitar preamp intermodulation: fuses root+5th+3rd into crunchy electric guitar chords! */
                int32_t drv_l = (gb_l * 7) >> 2;
                int32_t drv_r = (gb_r * 7) >> 2;
                int32_t z1100 = soft_sat(1100);
                gb_l = ((soft_sat(drv_l + 1100) - z1100) * 11) >> 4;
                gb_r = ((soft_sat(drv_r + 1100) - z1100) * 11) >> 4;
            }
            int32_t gtr_body = (gb_l + gb_r) >> 1;

            /* 2) 8-Voice Human Shoegaze Vocal Counter-Lead (DREAM OOH / HAZE AAH / CHOIR AHH / ANGEL VOX / SOFT HUM / DUSK VOX / VELVET OH / SIGH ECHO) */
            int32_t lead_s = 0;
            g_lead.env_smooth += (g_lead.env - g_lead.env_smooth) >> 4;
            if (g_lead.env_smooth > 8 && p_lead_lv > 0) {
                g_lead.ph_car += lead_inc;
                g_lead.ph_mod += lead_mod_inc;
                g_lead.ph_twin += lead_twin_inc;
                /* Warm glottal source: double-tracked (or 3-voice -7c/0c/+7c choir for CHOIR AHH, + chest sub for DUSK VOX) */
                int32_t g1 = gaze_polyblep_saw(g_lead.ph_car, lead_inc, lead_inv);
                int32_t g2 = gaze_polyblep_saw(g_lead.ph_twin, lead_twin_inc, lead_twin_inv);
                int32_t f0 = gaze_sine(g_lead.ph_car);
                int32_t glot_in;
                if (lead_v == LEAD_EBOW) {
                    int32_t g3 = gaze_polyblep_saw(g_lead.ph_mod, lead_mod_inc, lead_mod_inv);
                    glot_in = (g1 * 8 + g2 * 8 + g3 * 8 + f0 * 8) >> 5;
                } else if (lead_v == LEAD_CELLO) {
                    int32_t f_sub = gaze_sine(g_lead.ph_mod);
                    glot_in = (g1 * 9 + g2 * 9 + f0 * 9 + f_sub * 5) >> 5;
                } else {
                    glot_in = (g1 * 10 + g2 * 10 + f0 * 12) >> 5;
                }
                if (harm_inc) {
                    g_lead.ph_harm += harm_inc;
                    int32_t h_saw = gaze_polyblep_saw(g_lead.ph_harm, harm_inc, harm_inv);
                    int32_t h_sin = gaze_sine(g_lead.ph_harm);
                    int32_t h_src = (h_sin * 20 + h_saw * 12) >> 5;
                    glot_in = clamp16(glot_in + ((h_src * g_lead.harm_lvl_sm) >> 14));
                }
                g_lead.glot_lp += ((glot_in - g_lead.glot_lp) * 680) >> 12;
                int32_t nz = dsp_noise();
                g_lead.breath_lp += ((nz - g_lead.breath_lp) * 1800) >> 12;
                int32_t breath = (g_lead.breath_lp * (v_breath + (g_lead.chiff_env >> 12))) >> 7;
                int32_t src = clamp16(g_lead.glot_lp + breath);

                int32_t hp1 = src - g_lead.f1_lp - ((g_lead.f1_bp * 720) >> 12);
                g_lead.f1_bp = clamp16(g_lead.f1_bp + ((hp1 * vf1) >> 12));
                g_lead.f1_lp = clamp16(g_lead.f1_lp + ((g_lead.f1_bp * vf1) >> 12));

                int32_t hp2 = src - g_lead.f2_lp - ((g_lead.f2_bp * 820) >> 12);
                g_lead.f2_bp = clamp16(g_lead.f2_bp + ((hp2 * vf2) >> 12));
                g_lead.f2_lp = clamp16(g_lead.f2_lp + ((g_lead.f2_bp * vf2) >> 12));

                int32_t hp3 = src - g_lead.f3_lp - ((g_lead.f3_bp * 980) >> 12);
                g_lead.f3_bp = clamp16(g_lead.f3_bp + ((hp3 * vf3) >> 12));
                g_lead.f3_lp = clamp16(g_lead.f3_lp + ((g_lead.f3_bp * vf3) >> 12));

                int32_t vsum = (g_lead.f1_bp * 16 + g_lead.f2_bp * 13 + g_lead.f3_bp * v_f3_mix + g_lead.f1_lp * v_f1_lp_mix) >> 5;
                g_lead.lp_z += ((vsum - g_lead.lp_z) * 1380) >> 12; /* warm shoegaze tape vocal roll-off */
                int32_t tone = soft_sat(g_lead.lp_z);
                lead_s = (((tone * g_lead.env_smooth) >> 15) * p_lead_lv) / 238;
            }
            int32_t lead_l = lead_s + ((lead_s * lpan) >> 15);
            int32_t lead_r = lead_s - ((lead_s * lpan) >> 15);

            /* 3) Warm Portamento Shoegaze Bass (subtle per-song character: dub sub / P-bass / woody / warm tube) */
            int32_t bass_s = 0;
            if (g_bass.env > 8 && p_bass_lv > 0) {
                static const int32_t B_SIN[4] = { 25, 20, 15, 18 };
                static const int32_t B_TRI[4] = {  7, 12, 17, 14 };
                static const int32_t B_DRV[4] = { 10, 11, 11, 13 }; /* Q3 drive: 1.25x .. 1.625x */
                static const int32_t B_LP[4]  = { 175, 220, 285, 255 }; /* ~250 .. 410 Hz LP */
                g_bass.ph += bass_inc;
                g_bass.ph_tri += bass_tri_inc;
                int32_t tri_raw = (int32_t)g_bass.ph_tri >> 16;
                tri_raw = (tri_raw < 0 ? -tri_raw : tri_raw) * 2 - 32768;
                int32_t s1 = gaze_sine(g_bass.ph);
                int32_t b_raw = (s1 * B_SIN[b_char] + tri_raw * B_TRI[b_char]) >> 5;
                int32_t b_sat = soft_sat((b_raw * B_DRV[b_char]) >> 3);
                g_bass.lp_z += ((b_sat - g_bass.lp_z) * B_LP[b_char]) >> 12;
                bass_s = (((g_bass.lp_z * g_bass.env) >> 15) * p_bass_lv) / 285;
            }

            /* 4) Heavy Shoegaze Drums (Sub-Layered Kick, Dual-Body Snare, Fill Toms, Hat/Crash + Glue) */
            int32_t drum_dry = 0, drum_rev_send = 0, drum_boom_send = 0, hat_side = 0;
            if (p_drum_lv > 0) {
                if (g_drums.k_env || g_drums.k_sub_env) {
                    g_drums.k_ph += k_step;
                    g_drums.k_sub_ph += k_sub_step;
                    int32_t km = (gaze_sine(g_drums.k_ph) * g_drums.k_env) >> 16;
                    int32_t ks = (gaze_sine(g_drums.k_sub_ph) * g_drums.k_sub_env) >> 16;
                    int32_t kc = 0;
                    if (g_drums.k_clk_env > 32) {
                        if (dkit_ac) {
                            /* Felt-beater acoustic kick transient (short low-passed noise thud, zero electronic beep) */
                            int32_t bnz = dsp_noise();
                            g_drums.k_beater_lp += ((bnz - g_drums.k_beater_lp) * 1350) >> 12;
                            kc = (g_drums.k_beater_lp * g_drums.k_clk_env) >> 16;
                        } else {
                            /* v0.95: the knock rides 3x the body's falling pitch (~540 -> 170 Hz), with a soft
                             * beater on it: the part of a kick small speakers and a loud band let through */
                            g_drums.k_clk_ph += k_step * 3u;
                            int32_t kc_raw = (gaze_sine(g_drums.k_clk_ph) * g_drums.k_clk_env) >> 16;
                            int32_t bnz = dsp_noise();
                            g_drums.k_beater_lp += ((bnz - g_drums.k_beater_lp) * 1350) >> 12;
                            kc_raw += (g_drums.k_beater_lp * g_drums.k_clk_env) >> 17;
                            kc = (kc_raw * (g_drums.k_env >> 7)) >> 8; /* smooth 1 ms attack follows k_env */
                        }
                    }
                    if (dkit_cur >= DKIT_SLAM) {
                        /* Warm 26" felt kick: controlled low end for comfortable headphone listening */
                        int32_t k_big = soft_sat(km + (ks >> 1));
                        drum_dry += k_big + (kc >> 1);
                        drum_rev_send += k_big >> 1;
                        drum_boom_send += k_big >> 1;
                    } else {
                        drum_dry += ((km * 3) >> 2) + ks + kc * 3;
                    }
                }
                if (g_drums.s_env || g_drums.s_body_env) {
                    g_drums.s_ph  += s_step1; /* fixed 190 Hz on classic kits; 265->175 / 215->145 Hz drop on acoustic kits */
                    g_drums.s_ph2 += s_step2;
                    int32_t nz = dsp_noise();
                    g_drums.s_nz_lp += ((nz - g_drums.s_nz_lp) * ((dkit_cur >= DKIT_SLAM) ? 1650 : (dkit_cur == DKIT_STD || dkit_cur == DKIT_ROOM) ? 2450 : 2150)) >> 12;
                    int32_t sh_hp = g_drums.s_nz_lp - g_drums.s_lp - ((g_drums.s_bp * 2200) >> 12);
                    /* v0.95: the wires' band sits at ~1.4 kHz (was ~2.5 kHz) on the lighter kits: a snare with a
                     * crack and a middle, not a hiss */
                    int32_t s_fq = (dkit_cur >= DKIT_SLAM || dkit_cur == DKIT_ROOM) ? 1450 : 820;
                    g_drums.s_bp = clamp16(g_drums.s_bp + ((sh_hp * s_fq) >> 12));
                    g_drums.s_lp = clamp16(g_drums.s_lp + ((g_drums.s_bp * s_fq) >> 12));
                    int32_t body = ((gaze_sine(g_drums.s_ph) * 18 + gaze_sine(g_drums.s_ph2) * 14) >> 5);
                    int32_t crack = (dkit_cur >= DKIT_SLAM)
                                  ? (((g_drums.s_nz_lp - g_drums.s_lp) * g_drums.s_env) >> 19) /* warm, never a sharp slap */
                                  : (((g_drums.s_nz_lp - g_drums.s_lp) * g_drums.s_env) >> ((dkit_cur == DKIT_ROOM) ? 17 : 18));
                    int32_t sn_body = (body * g_drums.s_body_env) >> 16;
                    if (dkit_cur >= DKIT_SLAM) {
                        sn_body = soft_sat((sn_body * 3) >> 1); /* warm 14x6.5" resonant snare shell without thump fatigue */
                        int32_t sn_wire = (g_drums.s_bp * g_drums.s_env) >> 17;
                        int32_t sn_a = soft_sat(sn_body + sn_wire + crack);
                        drum_dry += sn_a;
                        drum_rev_send += sn_a >> 1;
                        drum_boom_send += sn_body + (sn_wire >> 1);
                    } else {
                        int32_t sn_a = ((g_drums.s_bp * g_drums.s_env) >> 16) + sn_body + crack;
                        drum_dry += sn_a;
                        drum_rev_send += sn_a;
                    }
                }
                if (g_drums.t_env) {
                    g_drums.t_ph += t_step;
                    int32_t tm = (gaze_sine(g_drums.t_ph) * g_drums.t_env) >> 16;
                    if (dkit_cur >= DKIT_SLAM) {
                        /* Warm woody resonant floor/rack toms (controlled low end on headphones) */
                        tm = soft_sat((tm * 5) >> 2);
                        drum_dry += tm;
                        drum_rev_send += tm >> 1;
                        drum_boom_send += (tm * 3) >> 2;
                    } else {
                        drum_dry += tm;
                        drum_rev_send += tm >> 1;
                    }
                }
                if (g_drums.h_env) {
                    int32_t nz = dsp_noise();
                    if (dkit_ac) {
                        /* 4 prime-ratio inharmonic bronze metallic partials XORed & blended with air noise */
                        g_drums.m_ph[0] += 30880000u; /* ~317 Hz */
                        g_drums.m_ph[1] += 45100000u; /* ~463 Hz */
                        g_drums.m_ph[2] += 60300000u; /* ~619 Hz */
                        g_drums.m_ph[3] += 80550000u; /* ~827 Hz */
                        uint32_t mb = (g_drums.m_ph[0] ^ g_drums.m_ph[1] ^ g_drums.m_ph[2] ^ g_drums.m_ph[3]) >> 31;
                        int32_t metal = mb ? 24000 : -24000;
                        nz = (nz * 18 + metal * 14) >> 5;
                    }
                    g_drums.h_nz_lp += ((nz - g_drums.h_nz_lp) * 2550) >> 12;
                    g_drums.h_hp_y = ((g_drums.h_hp_y + g_drums.h_nz_lp - g_drums.h_hp_prev) * 3200) >> 12;
                    g_drums.h_hp_prev = g_drums.h_nz_lp;
                    int32_t cy = (g_drums.h_hp_y * g_drums.h_env) >> 16;
                    drum_dry += cy;
                    hat_side = cy >> (dkit_ac ? 1 : 2);
                    drum_rev_send += cy >> (dkit_cur == DKIT_BRUSH ? 0 : 1);
                }
                int32_t tamb_s = 0;
                if (g_drums.tamb_env) {
                    /* Airy metallic tambourine / brushed shaker (~6.2 kHz silky bandpass shimmer) */
                    int32_t nz = dsp_noise();
                    int32_t thp = nz - g_drums.tamb_lp - ((g_drums.tamb_bp * 1350) >> 12);
                    g_drums.tamb_bp = clamp16(g_drums.tamb_bp + ((thp * 2650) >> 12));
                    g_drums.tamb_lp = clamp16(g_drums.tamb_lp + ((g_drums.tamb_bp * 2650) >> 12));
                    tamb_s = (g_drums.tamb_bp * g_drums.tamb_env) >> 16;
                    hat_side -= tamb_s >> 2; /* sits opposite hi-hat for wide stereo percussion haze */
                }
                /* Shape percussion according to active Percussion Style (0..3 classic untouched + 4..7 acoustic/booming) */
                uint8_t dkit = dkit_cur;
                if (dkit == DKIT_TAPE) {
                    /* Lo-fi 1991 sampled tape loop: warm 2.8 kHz muffled kit + boosted wash + tambourine */
                    /* v0.95: the tambourine goes through the tape too (it ticked on top of the loop) */
                    g_drums.d_lp_z += ((drum_dry + (tamb_s >> 1) - g_drums.d_lp_z) * 1450) >> 12;
                    drum_dry = soft_sat((g_drums.d_lp_z * 3 >> 2) * p_drum_lv / 185);
                    drum_dry = (drum_dry * 13) >> 4;              /* v0.95: (9) as loud to the ear as the ticking loop was */
                    drum_rev_send = ((drum_rev_send + tamb_s) * p_drum_lv) / 160;
                } else if (dkit == DKIT_TAMB) {
                    /* Percussion-only haze: soft muffled heartbeat + lush tambourine & brushed shaker in wash */
                    g_drums.d_lp_z += ((drum_dry - g_drums.d_lp_z) * 1100) >> 12; /* v0.95: (620) lets the kick's knock through */
                    /* v0.95: the heartbeat is heard (was a quarter), the shaker no longer ticks over it */
                    drum_dry = soft_sat((g_drums.d_lp_z + (tamb_s >> 1)) * p_drum_lv / 180);
                    drum_dry = (drum_dry * 11) >> 4;              /* v0.95: (8) the heartbeat carries the loop */
                    drum_rev_send = (((g_drums.d_lp_z >> 1) + (tamb_s * 2)) * p_drum_lv) / 150;
                } else if (dkit == DKIT_SUBM) {
                    /* Ultra-distant cathedral/warehouse drums: pulled back dry, drenched in FDN hall! */
                    g_drums.d_lp_z += ((drum_dry - g_drums.d_lp_z) * 1650) >> 12;
                    drum_dry = soft_sat((g_drums.d_lp_z * p_drum_lv) / 260);
                    drum_dry = (drum_dry * 5) >> 4;               /* v0.95: (7) its fuller kick stays as distant */
                    drum_rev_send = ((drum_rev_send + tamb_s) * p_drum_lv) / 125;
                } else if (dkit == DKIT_ROOM) {
                    /* 90s Live Room acoustic kit: warm felt-beater kick, pitch-drop snare, bronze cymbals + lively room */
                    drum_dry = soft_sat(((drum_dry + (tamb_s >> 1)) * p_drum_lv) / 138);
                    drum_dry = (drum_dry * 10) >> 4;              /* v0.95: (13) the fuller kit at the same level */
                    drum_rev_send = ((drum_rev_send + tamb_s) * p_drum_lv) / 148;
                } else if (dkit == DKIT_BRUSH) {
                    /* Bronze Wash atmospheric kit: deep resonant snare + long shimmering bronze cymbals drenched in hall */
                    g_drums.d_lp_z += ((drum_dry - g_drums.d_lp_z) * 2150) >> 12;
                    drum_dry = soft_sat(((g_drums.d_lp_z * 3 >> 2) + tamb_s) * p_drum_lv / 175);
                    drum_dry = (drum_dry * 10) >> 4;
                    drum_rev_send = ((drum_rev_send + tamb_s) * p_drum_lv) / 128;
                } else if (dkit == DKIT_SLAM) {
                    /* Slam Room: spacious half-time stairwell bloom, headphone-balanced so it hugs rather than pounds */
                    g_drums.d_lp_z += ((drum_dry - g_drums.d_lp_z) * 1650) >> 12;
                    drum_dry = (soft_sat((g_drums.d_lp_z + (tamb_s >> 1)) * p_drum_lv / 142) * 11) >> 4;
                    drum_rev_send = ((drum_rev_send + tamb_s) * p_drum_lv) / 148;
                    drum_boom_send = (drum_boom_send * p_drum_lv) / 128;
                } else if (dkit == DKIT_THUNDER) {
                    /* Thunder Wall: rolling stairwell tom-wall, headphone-balanced so it never pounds eardrums */
                    g_drums.d_lp_z += ((drum_dry - g_drums.d_lp_z) * 1550) >> 12;
                    drum_dry = (soft_sat((g_drums.d_lp_z + (tamb_s >> 1)) * p_drum_lv / 140) * 11) >> 4;
                    drum_rev_send = ((drum_rev_send + tamb_s) * p_drum_lv) / 145;
                    drum_boom_send = (drum_boom_send * p_drum_lv) / 125;
                } else {
                    /* DKIT_STD: driving shoegaze kit — punchy room-compressed kick/snare + crisp hat momentum */
                    drum_dry = soft_sat(((drum_dry + (tamb_s >> 1)) * p_drum_lv) / 132);
                    drum_dry = (drum_dry * 11) >> 4;              /* v0.95: (14) the fuller kit at the same level */
                    drum_rev_send = ((drum_rev_send + (tamb_s >> 1)) * p_drum_lv) / 185;
                }
                hat_side = (hat_side * p_drum_lv) / (dkit >= DKIT_SLAM ? 175 : 185);
            }

            /* Dedicated Diffused Stairwell Boom Chamber (active only on Slam Room & Thunder Wall!)
             * ~117 Hz Abbey Road chamber high-pass + ~860 Hz low-pass: roomy woody bloom, ZERO headphone sub pressure! */
            int32_t droom_l = 0, droom_r = 0;
            if (dkit_cur >= DKIT_SLAM && p_drum_lv > 0) {
                droom_hp_y = ((droom_hp_y + drum_boom_send - droom_hp_x) * 4028) >> 12;
                droom_hp_x = drum_boom_send;

                /* Stage 1: Allpass diffuser (311 smp ~7.0 ms, g = 9/16) */
                int32_t ap1_d = droom_buf[(droom_ap1_w - 311u) & DROOM_AP_M];
                int32_t ap1_v = soft_sat(droom_hp_y + ((ap1_d * 9) >> 4));
                droom_buf[droom_ap1_w] = (int16_t)ap1_v;
                droom_ap1_w = (droom_ap1_w + 1u) & DROOM_AP_M;
                int32_t ap1_out = ap1_d - ((ap1_v * 9) >> 4);

                /* Stage 2: Allpass diffuser (467 smp ~10.6 ms, g = 9/16) */
                int32_t ap2_d = droom_buf[512u + ((droom_ap2_w - 467u) & DROOM_AP_M)];
                int32_t ap2_v = soft_sat(ap1_out + ((ap2_d * 9) >> 4));
                droom_buf[512u + droom_ap2_w] = (int16_t)ap2_v;
                droom_ap2_w = (droom_ap2_w + 1u) & DROOM_AP_M;
                int32_t diff_in = ap2_d - ((ap2_v * 9) >> 4);

                /* Stage 3: Dense stone-stairwell chamber (117..860 Hz woody air, smooth decay) */
                int32_t t1 = droom_buf[DROOM_CH_OFF + ((droom_w - 613u)  & DROOM_CH_M)];
                int32_t t2 = droom_buf[DROOM_CH_OFF + ((droom_w - 997u)  & DROOM_CH_M)];
                int32_t t3 = droom_buf[DROOM_CH_OFF + ((droom_w - 1481u) & DROOM_CH_M)];
                int32_t t4 = droom_buf[DROOM_CH_OFF + ((droom_w - 1993u) & DROOM_CH_M)];
                int32_t raw_l = (t1 + t3) >> 1;
                int32_t raw_r = (t2 + t4) >> 1;
                droom_lp_l += ((raw_l - droom_lp_l) * 540) >> 12; /* ~860 Hz warm woody stairwell air */
                droom_lp_r += ((raw_r - droom_lp_r) * 540) >> 12;
                int32_t fb_sum = ((droom_lp_l + droom_lp_r) * ((dkit_cur == DKIT_SLAM) ? 11 : 10)) >> 5;
                droom_buf[DROOM_CH_OFF + droom_w] = (int16_t)soft_sat(diff_in + fb_sum);
                droom_w = (droom_w + 1u) & DROOM_CH_M;

                /* Spacious stereo room bloom sitting comfortably around the guitars on headphones */
                droom_l = (soft_sat((droom_lp_l * 3) >> 1) * 7) >> 4;
                droom_r = (soft_sat((droom_lp_r * 3) >> 1) * 7) >> 4;
            }

            /* 5) Signal Chain (now dual-tracked stereo through the amps):
             *    WASH  : Hall + Reverse -> L/R Fuzz -> L/R Cab -> Trem -> Chorus -> Delay
             *    INDIE : L/R Fuzz -> L/R Cab -> Trem -> Chorus -> Delay -> Reverse + Hall */
            int32_t mix_l, mix_r;

            /* Smooth Analog Amp Tremolo envelope */
            amp_trem_sm_l += (trem_tgt_l - amp_trem_sm_l) >> 4;
            amp_trem_sm_r += (trem_tgt_r - amp_trem_sm_r) >> 4;

            int32_t hall_l, hall_r, rev_out;
            int32_t amp_l, amp_r;
            int32_t h_fb_eff  = cloud_freeze ? 4094 : hall_fb_q12;
            int32_t h_wet_eff = (cloud_freeze && b_hall_wet < 3200) ? 3200 : b_hall_wet;
            if (fx_order == 0u) {
                int32_t lead_hall = (lead_s * 7) >> 3;
                int32_t h_in = cloud_freeze ? 0 : (gtr_body + (drum_rev_send >> 1) + lead_hall);
                gaze_hall_step(h_in, hall_damp_q12, h_fb_eff, b_shim,
                               fdn_m1, fdn_m3, &hall_l, &hall_r);
                rev_out = gaze_reverse_reverb_step(gtr_body + (lead_s >> 2), rev_mode, rev_win);
                int32_t rv = (rev_out * b_rev_wet) >> 12;
                int32_t in_l = soft_sat(((gb_l * 5) >> 2) + rv + ((hall_l * h_wet_eff) >> 13));
                int32_t in_r = soft_sat(((gb_r * 5) >> 2) + rv + ((hall_r * h_wet_eff) >> 13));
                amp_l = gaze_amp_run(&g_amp[0], in_l, b_drv, oct_q12, b_blend, amp_clean_q2, amp_bp_q5, sm_cab_f, cab_q, amp_pres_q12);
                amp_r = gaze_amp_run(&g_amp[1], in_r, b_drv, oct_q12, b_blend, amp_clean_q2, amp_bp_q5, sm_cab_f, cab_q, amp_pres_q12);
            } else {
                amp_l = gaze_amp_run(&g_amp[0], gb_l, b_drv, oct_q12, b_blend, amp_clean_q2, amp_bp_q5, sm_cab_f, cab_q, amp_pres_q12);
                amp_r = gaze_amp_run(&g_amp[1], gb_r, b_drv, oct_q12, b_blend, amp_clean_q2, amp_bp_q5, sm_cab_f, cab_q, amp_pres_q12);
                hall_l = hall_r = rev_out = 0;
            }

            /* Analog Amp Tremolo + Stereo Quadrature Chorus (vocals tucked into wall with 25% amp-tremolo glue) */
            int32_t v_tr_l = (((lead_l * (24576 + (amp_trem_sm_l >> 2))) >> 15) * 13) >> 4;
            int32_t v_tr_r = (((lead_r * (24576 + (amp_trem_sm_r >> 2))) >> 15) * 13) >> 4;
            int32_t tr_l = ((amp_l * amp_trem_sm_l) >> 15) + v_tr_l;
            int32_t tr_r = ((amp_r * amp_trem_sm_r) >> 15) + v_tr_r;
            if (pfx & PUNCH_TREM_GATE) {
                g_trem_ph += bpm * 6500u;
                int32_t tg = (gaze_sine(g_trem_ph) + 32768) >> 1;
                tr_l = (tr_l * tg) >> 15;
                tr_r = (tr_r * tg) >> 15;
            }
            int32_t drum_cho = drum_rev_send >> 3;
            cho_l[cho_w] = (int16_t)soft_sat(tr_l + drum_cho);
            cho_r[cho_w] = (int16_t)soft_sat(tr_r - (drum_cho >> 1));
            int32_t c_tap_l = delay_read_q8(cho_l, CHO_MASK, cho_w, cho_d_l);
            int32_t c_tap_r = delay_read_q8(cho_r, CHO_MASK, cho_w, cho_d_r);
            cho_w = (cho_w + 1u) & CHO_MASK;

            int32_t cho_w_eff = (b_cho_mix * 5) >> 2; /* ~+25% lusher stereo chorus bloom for vocals & drums */
            int32_t st_l = tr_l + (((c_tap_l - tr_l) * cho_w_eff) >> 13);
            int32_t st_r = tr_r + (((c_tap_r - tr_r) * cho_w_eff) >> 13);

            int32_t dl = delay_read_q8(dly_l, DLY_MASK, dly_w, (uint32_t)sm_dly_l_q8);
            int32_t dr = delay_read_q8(dly_r, DLY_MASK, dly_w, (uint32_t)sm_dly_r_q8);
            dly_lp_l += ((dl - dly_lp_l) * 2050) >> 12;
            dly_lp_r += ((dr - dly_lp_r) * 2050) >> 12;
            dly_l[dly_w] = (int16_t)soft_sat((st_l * 3 >> 2) + ((dly_lp_r * dly_fb_q12) >> 12));
            dly_r[dly_w] = (int16_t)soft_sat((st_r * 3 >> 2) + ((dly_lp_l * dly_fb_q12) >> 12));
            dly_w = (dly_w + 1u) & DLY_MASK;

            st_l += (dly_lp_l * b_dly_wet) >> 12;
            st_r += (dly_lp_r * b_dly_wet) >> 12;

            if (fx_order == 0u) {
                /* Lush stereo cathedral air so vocals sit naturally inside the reverb haze */
                int32_t air_l = (hall_l * h_wet_eff) >> 13;
                int32_t air_r = (hall_r * h_wet_eff) >> 13;
                mix_l = st_l + air_l + (gb_l >> 3) + bass_s + drum_dry + droom_l - hat_side;
                mix_r = st_r + air_r + (gb_r >> 3) + bass_s + drum_dry + droom_r + hat_side;
            } else {
                int32_t mono_post = (st_l + st_r) >> 1;
                rev_out = gaze_reverse_reverb_step(mono_post, rev_mode, rev_win);
                int32_t rev_add = (rev_out * b_rev_wet) >> 13;
                int32_t h_in_post = cloud_freeze ? 0 : (mono_post + drum_rev_send);
                gaze_hall_step(h_in_post, hall_damp_q12, h_fb_eff, b_shim,
                               fdn_m1, fdn_m3, &hall_l, &hall_r);
                mix_l = st_l + rev_add + ((hall_l * h_wet_eff) >> 12) + bass_s + drum_dry + droom_l - hat_side;
                mix_r = st_r + rev_add + ((hall_r * h_wet_eff) >> 12) + bass_s + drum_dry + droom_r + hat_side;
            }
#ifdef GAZE_AUDIT_STEM
            GAZE_AUDIT_STEM(drum_dry + ((droom_l + droom_r) >> 1), (mix_l + mix_r) >> 1); /* tests/gaze_audit.c: drum stem */
#endif

            /* Harmonic Guitar Amp Feedback Swell (PUNCH_FEEDBACK): sings at chord root octave + 12th! */
            if (g_fb_env > 16) {
                uint32_t fb_inc1 = midi_to_inc(60u + (uint32_t)(g_patch.root_key % 12u));
                uint32_t fb_inc2 = fb_inc1 + (fb_inc1 >> 1); /* singing 5th/12th harmonic bloom */
                g_fb_ph1 += (uint32_t)(((uint64_t)fb_inc1 * (uint32_t)(65536 + (wham_q16 >> 1) + wow_mod)) >> 16);
                g_fb_ph2 += (uint32_t)(((uint64_t)fb_inc2 * (uint32_t)(65536 + (wham_q16 >> 1) + wow_mod)) >> 16);
                int32_t fbs = soft_sat(((gaze_sine(g_fb_ph1) * 18 + gaze_sine(g_fb_ph2) * 14) >> 5) * 3 >> 1);
                int32_t fb_out = (fbs * g_fb_env) >> 17;
                mix_l += fb_out;
                mix_r -= fb_out >> 1;
            }

            /* Mid/Side Stereo Width Control (0=vintage mono wall, 75=studio stereo, 100=widescreen) */
            {
                int32_t mid  = (mix_l + mix_r) >> 1;
                int32_t side = ((mix_l - mix_r) >> 1) * (int32_t)g_stereo_width / 75;
                mix_l = mid + side;
                mix_r = mid - side;
            }

            /* 6) Master Bus: DC blocker -> feed-forward glue compressor -> soft maximizer */
            dc_y_l = ((dc_y_l + mix_l - dc_x_l) * 4088) >> 12;
            dc_x_l = mix_l;
            dc_y_r = ((dc_y_r + mix_r - dc_x_r) * 4088) >> 12;
            dc_x_r = mix_r;

            {
                int32_t al0 = dc_y_l < 0 ? -dc_y_l : dc_y_l;
                int32_t ar0 = dc_y_r < 0 ? -dc_y_r : dc_y_r;
                int32_t lvl = al0 > ar0 ? al0 : ar0;
                if (lvl > bus_env) bus_env += (lvl - bus_env) >> 6;        /* ~1.5 ms attack */
                else               bus_env -= (bus_env - lvl) >> 13;       /* ~190 ms release */
            }
            bus_gain_q12 += (bus_gain_tgt - bus_gain_q12) >> 7;
            int32_t gl = (dc_y_l * bus_gain_q12) >> 12;
            int32_t gr = (dc_y_r * bus_gain_q12) >> 12;

            int32_t out_l = (soft_sat(gl) * 14) >> 4;
            int32_t out_r = (soft_sat(gr) * 14) >> 4;

            out[2u * i]      += out_l;
            out[2u * i + 1u] += out_r;

            int32_t al = out_l < 0 ? -out_l : out_l;
            int32_t ar = out_r < 0 ? -out_r : out_r;
            if (al > pk_l) pk_l = al;
            if (ar > pk_r) pk_r = ar;
            if (++g_scope_div >= 6u) {
                g_scope_div = 0;
                g_scope[g_scope_w] = (int8_t)((out_l + out_r) >> 9);
                g_scope_w = (g_scope_w + 1u) & (SCOPE_N - 1u);
            }
        }
    }
    g_peak_l = pk_l;
    g_peak_r = pk_r;
#ifndef DINGHY_WASM
    {
        uint32_t us = (uint32_t)(fm1_ticks() - dsp_t0) / FM1_TICKS_PER_US;
        g_dsp_us = (g_dsp_us * 7u + us) >> 3;
        if (us > g_dsp_peak_us) g_dsp_peak_us = us;
        else if (g_dsp_peak_us > g_dsp_us) g_dsp_peak_us--;
    }
#endif
}
