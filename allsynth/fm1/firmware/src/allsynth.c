/* SPDX-License-Identifier: GPL-3.0-only */
/* All Synth for the M-VAVE FM-1: ten kinds of synthesis, four effects, four spaces, eight generative song styles, an
 * arpeggio, a step sequence, and a processor test that says how much more would fit. The bigger sibling is the web page
 * in ../..; this shares its ideas, not its code (the chip has no floating point). Built on the Dinghy / Felucca / SLOOP
 * platform (platform.c).
 *
 *   power-on   a new song begins (FX twice, knob 4: QUIET, then SAVE, for a silent start)
 *   keys       play; with a drum sound each key is a drum
 *   PRESETS    the sound (40, then your own)   ALGORITHM  the kind of synthesis (10)
 *   KNOB 1-4   what the screen says: HOME the sound; FX effect and song, FX again their kinds; ENV; LFO; ARP; SEQ
 *   SELECT     the speed
 *   PLAY       the song on or off
 *   REC        a new song; on the SEQ page: records steps      OCT+ held   a new song, on any page
 *   SEL        surprise me: a new sound; while recording: a rest   EDIT    this sound as it was
 *   ARP, SEQ   the page, and once there on or off
 *   GLO        the processor page; there REC runs the test
 *   OCT- OCT+  the octave
 *   SAVE       choose a place with PRESETS, SAVE again: keeps the sound there, and every setting for the next power-on
 *
 * Rules of the road: integers only, no float, no 64-bit division (docs/RULES.md). */
#define APP_NAME "ALL SYNTH"
static void app_idle(void);
#define LCD_IDLE app_idle
#define CV_MAX (240u * 90u)
#include "platform.c"

#if defined(DINGHY_HOST)
/* (on a computer there is no FM-1 Live: the calls do nothing) */
static struct { uint32_t rem_keys; } g_live;
static uint8_t g_master_7bit = 127;
static void fm1_live_sr_say(uint8_t f, const char *t) { (void)f; (void)t; }
static void fm1_live_sr_knob(const char *l, const char *v, uint32_t ms) { (void)l; (void)v; (void)ms; }
static int32_t fm1_live_take_enc(uint8_t e) { (void)e; return 0; }
static uint16_t fm1_live_take_btn_edges(uint16_t *r) { *r = 0; return 0; }
static void fm1_live_tick(uint32_t ms, uint16_t pb, uint32_t pk, int8_t oct, uint8_t m, uint32_t lk, uint32_t gk, uint16_t lb, uint16_t gb, uint8_t *full, uint8_t *where)
{ (void)ms; (void)pb; (void)pk; (void)oct; (void)m; (void)lk; (void)gk; (void)lb; (void)gb; (void)full; (void)where; }
#define AS_POOL
static uint32_t as_ticks(void) { return 0; }
#define AS_TICKS_US 24u
#else
#define AS_POOL __attribute__((section(".pool")))
static uint32_t as_ticks(void) { return fm1_ticks(); }
#define AS_TICKS_US FM1_TICKS_PER_US
#endif
#include "as_dsp.h"
#include "as_song.h"
#include "as_presets.h"

/* ------------------------------------------------------------------------------------------------ the audio interrupt */

typedef struct { uint8_t on, note, vel; } as_ev_t;
static as_ev_t as_evq[64];                      /* your notes, main loop -> audio */
static volatile uint32_t as_evw, as_evr;
static volatile uint8_t as_panic;
static void live_note(uint32_t on, uint32_t note, uint32_t vel)
{
    uint32_t w = as_evw;
    if (w - as_evr >= 64u) return;
    as_evq[w & 63u].on = (uint8_t)on; as_evq[w & 63u].note = (uint8_t)note; as_evq[w & 63u].vel = (uint8_t)vel;
    __asm__ volatile("" ::: "memory");
    as_evw = w + 1u;
}

/* the load: percent of the time there is; a render that takes all of it crackles */
static volatile uint32_t cpu_now, cpu_peak, cpu_over;

/* the processor test: each kind alone with four voices, then the effect, the space and the guard. The output is silent
 * meanwhile. Results in 1/100 percent of the processor (for the kinds: per voice) */
enum { T_KINDS = K_COUNT, T_FX = K_COUNT, T_ECHO, T_SPACE, T_GUARD, T_COUNT };
#define T_WARM 48u
#define T_RUN 256u
static volatile uint8_t test_on, test_done;     /* test_on: 1 + the step */
static volatile uint32_t test_res[T_COUNT];
static uint32_t test_n, test_sum;
static as_patch_t test_keep;
static void test_block(int32_t *out)
{
    static const uint8_t PRE[K_COUNT] = {0, 4, 8, 12, 16, 20, 24, 29, 32, 36};
    uint32_t s = test_on - 1u, i, t0;
    if (test_n == 0u) {
        for (i = 0; i < AS_NV; i++) { as_v[i].stage = V_OFF; as_v[i].next = 0; as_v[i].off = 0; }
        if (s == 0u) test_keep = as_part[P_LIVE];
        if (s < T_KINDS) as_part[P_LIVE] = AS_PRESETS[PRE[s]].p;
        test_sum = 0;
    }
    if (s < T_KINDS && (s == K_DRUMS || s == K_MODAL || s == K_PLUCK ? test_n % 64u == 0u : test_n == 0u)) {
        for (i = 0; i < 4u; i++) { as_v[i].stage = V_OFF; as_v[i].next = 0; as_v[i].off = 0; as_begin(&as_v[i], P_LIVE, s == K_DRUMS ? 36u + i * 2u : 48u + i * 5u, 100); }
    }
    for (i = 0; i < AS_BLK; i++) { as_mixl[i] = as_mixr[i] = 0; as_sendc[i] = as_sende[i] = as_sends[i] = (int32_t)(as_noise() >> 3); }
    t0 = as_ticks();
    if (s < T_KINDS) for (i = 0; i < 4u; i++) as_voice_render(i);
    else if (s == T_FX) as_chorus();
    else if (s == T_ECHO) as_echo();
    else if (s == T_SPACE) as_space();
    else as_guard(out);
    t0 = as_ticks() - t0;
    if (test_n >= T_WARM) test_sum += t0;
    for (i = 0; i < 2u * AS_BLK; i++) out[i] = 0;
    if (++test_n < T_WARM + T_RUN) return;
    test_n = 0;
    {   /* the time for that many frames, in ticks, and our share of it */
        uint32_t have = T_RUN * AS_BLK * 1000u / 441u * (AS_TICKS_US * 10u);
        test_res[s] = (uint32_t)(((uint64_t)test_sum * 10000u) >> 10) / (have >> 10) / (s < T_KINDS ? 4u : 1u);
    }
    if (s + 1u < T_COUNT) { test_on = (uint8_t)(s + 2u); return; }
    for (i = 0; i < AS_NV; i++) as_v[i].stage = V_OFF;
    as_part[P_LIVE] = test_keep;
    test_on = 0; test_done = 1;
}

/* a save stops the chip for a moment: before one the sound fades out and time stands still, after it all goes on */
static volatile uint8_t as_hush, as_hushed;      /* hushed: silent halves sent so far */

static void app_audio(int32_t *out, uint32_t n)
{
    static int32_t hush_g = 32767;
    uint32_t b, i, t0 = as_ticks();
    if (as_hush && hush_g == 0) { if (as_hushed < 100u) as_hushed++; return; }   /* (out is silent already) */
    for (b = 0; b + AS_BLK <= n; b += AS_BLK) {
        if (test_on) {
            if (test_n % 4u == 0u && b) break;   /* (one measured stretch an interrupt: never late) */
            test_block(out + 2u * b);
            continue;
        }
        while (as_evr != as_evw) {
            as_ev_t e = as_evq[as_evr & 63u];
            as_evr++;
            as_arp_key(e.on, e.note);
            if (!e.on) as_note_off(P_LIVE, e.note);
            else if (!as_arp_mode) as_note_on(P_LIVE, e.note, e.vel, 0);
        }
        if (as_panic) { as_panic = 0; as_part_off(P_LIVE); as_arp_cnt = 0; for (i = 0; i < 4u; i++) as_arp_down[i] = 0; }
        as_song_block();
        as_block(out + 2u * b);
        if (as_hush || hush_g < 32767) {        /* 23 ms down, 23 ms up */
            int32_t to = as_clamp(hush_g + (as_hush ? -512 : 512), 0, 32767), d = to - hush_g;
            for (i = 0; i < AS_BLK; i++) {
                int32_t q = hush_g + d * (int32_t)i / (int32_t)AS_BLK;
                out[2u * (b + i)] = as_mul(out[2u * (b + i)], q); out[2u * (b + i) + 1u] = as_mul(out[2u * (b + i) + 1u], q);
            }
            hush_g = to;
        }
    }
    {
        static uint32_t calm;
        uint32_t pct = (as_ticks() - t0) * 100u / (n * (AS_TICKS_US * 1000u) / 441u * 10u);
        cpu_now = (uint32_t)((int32_t)cpu_now + (((int32_t)(pct << 4) - (int32_t)cpu_now) / 8));
        if (pct > cpu_peak) cpu_peak = pct;
        if (pct >= 100u) cpu_over++;
        /* the governor: short of time, one voice fewer; with time to spare for four seconds, one back */
        if (pct >= 80u) { if (as_cap > (pct >= 100u ? 2u : AS_CAP_MIN)) as_cap--; calm = 0; }   /* (late: whatever it takes) */
        else if (pct >= 60u) calm = 0;
        else if (++calm > 700u) { calm = 0; if (as_cap < AS_NV) as_cap++; }
    }
}

/* ------------------------------------------------------------------------------------------------ state */

enum { PG_SOUND, PG_MIX, PG_KINDS, PG_ENV, PG_LFO, PG_ARP, PG_SEQ, PG_KNOBS, PG_SAVE = PG_KNOBS, PG_CPU };
#define NUSER 16u
typedef struct {
    uint8_t version, preset, song, quiet;       /* quiet: no song at power-on */
    int8_t oct;
    uint8_t space, style, arp_mode, arp_last, arp_rate, arp_oct, arp_latch;
    as_patch_t p;
    as_seq_t seq;
} store_t;
#define STORE_VERSION 2u
typedef struct { uint8_t used[NUSER]; as_patch_t p[NUSER]; } user_t;       /* your own sounds: blob 1 */
#define BLOB_BOOTS 0u                           /* how many power-ons: the first song's dice */
#define BLOB_USER 1u
static store_t g;
static user_t user;
static uint8_t page, save_at, rec_on, rec_join;
static uint8_t touched;                          /* the sound differs from its preset */
enum { D_TOP = 1, D_NAME = 2, D_KNOBS = 4, D_FOOT = 8, D_ALL = 15 };
static uint32_t dirty = D_ALL, idle_ok, toast_ms, prev_keys, lit_keys, rnd = 0x1234ABCDu;
static char toast[32];
static uint8_t held[27];

#define C_RED   RGB(196, 24, 44)
#define C_DEEP  RGB(110, 8, 24)
#define C_YEL   RGB(255, 212, 48)
#define C_SOFT  RGB(200, 200, 200)
#undef C_LINE
#define C_LINE  RGB(96, 96, 96)

static uint32_t rand_m(uint32_t n) { rnd ^= rnd << 13; rnd ^= rnd >> 17; rnd ^= rnd << 5; return (rnd >> 8) % n; }
static void cat(char *d, const char *s, uint32_t cap)
{
    uint32_t n = 0;
    while (d[n]) n++;
    while (*s && n + 1u < cap) d[n++] = *s++;
    d[n] = 0;
}
static void cat_u(char *d, uint32_t v, uint32_t cap)
{
    char t[12];
    uint32_t n = 11;
    t[11] = 0;
    do { t[--n] = (char)('0' + v % 10u); v /= 10u; } while (v && n);
    cat(d, t + n, cap);
}
static void say(const char *s)                  /* a short message in the bottom line, and to a screen reader */
{
    toast[0] = 0;
    cat(toast, s, sizeof toast);
    toast_ms = fm1_ms | 1u;
    dirty |= D_FOOT;
    fm1_live_sr_say(1u, s);
}
static void apply(void)
{
    as_part[P_LIVE] = g.p;
    as_hall = g.p.space;
}
static const char *sound_name(uint32_t i)       /* a preset's, or "MY SOUND 3" */
{
    static char s[16];
    if (i < AS_NPRESETS) return AS_PRESETS[i].name;
    s[0] = 0;
    cat(s, "MY SOUND ", sizeof s); cat_u(s, i - AS_NPRESETS + 1u, sizeof s);
    return s;
}
static const as_patch_t *sound_patch(uint32_t i) { return i < AS_NPRESETS ? &AS_PRESETS[i].p : &user.p[i - AS_NPRESETS]; }
static void load_preset(uint32_t i)
{
    g.preset = (uint8_t)i;
    g.p = *sound_patch(i);
    touched = 0;
    apply();
    dirty |= D_ALL;
    fm1_live_sr_say(1u, sound_name(i));
}
static void step_preset(int32_t e)              /* round and round, past your empty places */
{
    uint32_t i = g.preset, all = AS_NPRESETS + NUSER;
    int32_t left = as_clamp(as_abs(e), 0, 8);
    while (left--) do i = (i + (e > 0 ? 1u : all - 1u)) % all; while (i >= AS_NPRESETS && !user.used[i - AS_NPRESETS]);
    load_preset(i);
}
static uint32_t patch_bad(const as_patch_t *p)
{
    return p->kind >= K_COUNT || p->fxk >= FX_COUNT || p->lfo_to >= LFO_COUNT || p->lfo_wave >= LW_COUNT || p->oct < -2 || p->oct > 2 ||
           (p->shape | p->tone | p->move | p->len | p->fx | p->space | p->atk | p->sus | p->level) > 127;
}

/* ------------------------------------------------------------------------------------------------ the knob pages */

/* a knob: what it turns, its range, and its words (or a number) */
enum { VU, VS, VW, VBPM };                       /* 0..127 as percent; around zero; words; beats a minute */
typedef struct { const char *name; uint8_t type, lo, hi; const char *const *w; } knob_t;
static const char *const W_FX[] = {"CHORUS", "ECHO", "DRIVE", "CRUSH"};
static const char *const W_SP[] = {"ROOM", "PLATE", "HALL", "CAVE"};
static const char *const W_STYLE[] = {"ANY", "CAFE", "DAWN", "CLUB", "ARCADE", "PULSES", "WALTZ", "DUB", "NEON"};
static const char *const W_START[] = {"SONG", "QUIET"};
static const char *const W_TO[] = {"AUTO", "PITCH", "TONE", "LOUD", "SHAPE"};
static const char *const W_WAVE[] = {"SMOOTH", "SQUARE", "FALL", "RANDOM"};
static const char *const W_ARP[] = {"OFF", "UP", "DOWN", "UP-DOWN", "RANDOM", "CHORD"};
static const char *const W_RATE[] = {"1/4", "1/8", "1/16", "1/32"};
static const char *const W_OCT[] = {"1", "2", "3"};
static const char *const W_HOLD[] = {"OFF", "ON"};
static const knob_t KNOB[PG_KNOBS][4] = {
    {{"SHAPE", VU, 0, 127, 0}, {"TONE", VU, 0, 127, 0}, {"MOVE", VU, 0, 127, 0}, {"LENGTH", VU, 0, 127, 0}},
    {{"EFFECT", VU, 0, 127, 0}, {"SPACE", VU, 0, 127, 0}, {"SPEED", VBPM, 50, 140, 0}, {"SONG", VU, 0, 127, 0}},
    {{"EFFECT", VW, 0, FX_COUNT - 1, W_FX}, {"SPACE", VW, 0, SP_COUNT - 1, W_SP}, {"STYLE", VW, 0, AS_NSTYLES, W_STYLE}, {"START", VW, 0, 1, W_START}},
    {{"ATTACK", VU, 0, 127, 0}, {"DECAY", VU, 0, 127, 0}, {"SUSTAIN", VU, 0, 127, 0}, {"RELEASE", VS, 0, 127, 0}},
    {{"SPEED", VS, 0, 127, 0}, {"DEPTH", VU, 0, 127, 0}, {"MOVES", VW, 0, LFO_COUNT - 1, W_TO}, {"WAVE", VW, 0, LW_COUNT - 1, W_WAVE}},
    {{"ORDER", VW, 0, ARP_COUNT - 1, W_ARP}, {"SPEED", VW, 0, RT_COUNT - 1, W_RATE}, {"OCTAVES", VW, 0, 2, W_OCT}, {"HOLD", VW, 0, 1, W_HOLD}},
    {{"SPEED", VW, 0, RT_COUNT - 1, W_RATE}, {"GATE", VU, 0, 127, 0}, {"CHANGE", VU, 0, 127, 0}, {"KEY", VS, 52, 76, 0}},
};
static const char *const PAGE_WHAT[PG_KNOBS] = {0, "effect and song", "which effect, space, song", "how a note comes and goes", "a slow wave moves the sound", "plays held keys in turn", 0};

static uint32_t knob_get(uint32_t k)            /* (around zero: 64 is zero) */
{
    const as_patch_t *p = &g.p;
    switch (page * 4u + k) {
    case PG_SOUND * 4: return p->shape;
    case PG_SOUND * 4 + 1: return p->tone;
    case PG_SOUND * 4 + 2: case PG_LFO * 4 + 1: return p->move;
    case PG_SOUND * 4 + 3: case PG_ENV * 4 + 1: return p->len;
    case PG_MIX * 4: return p->fx;
    case PG_MIX * 4 + 1: return p->space;
    case PG_MIX * 4 + 2: return as_bpm;
    case PG_MIX * 4 + 3: return as_sg_level;
    case PG_KINDS * 4: return p->fxk;
    case PG_KINDS * 4 + 1: return as_sp_kind;
    case PG_KINDS * 4 + 2: return as_sg_want;
    case PG_KINDS * 4 + 3: return g.quiet;
    case PG_ENV * 4: return p->atk;
    case PG_ENV * 4 + 2: return p->sus;
    case PG_ENV * 4 + 3: return (uint32_t)(p->rel + 64);
    case PG_LFO * 4: return (uint32_t)(p->lfo_rate + 64);
    case PG_LFO * 4 + 2: return p->lfo_to;
    case PG_LFO * 4 + 3: return p->lfo_wave;
    case PG_ARP * 4: return as_arp_mode;
    case PG_ARP * 4 + 1: return as_arp_rate;
    case PG_ARP * 4 + 2: return as_arp_oct;
    case PG_ARP * 4 + 3: return as_arp_latch;
    case PG_SEQ * 4: return as_seq.rate;
    case PG_SEQ * 4 + 1: return as_seq.gate;
    case PG_SEQ * 4 + 2: return as_seq.change;
    case PG_SEQ * 4 + 3: return (uint32_t)(as_seq.key + 64);
    default: return 0;
    }
}
static void knob_set(uint32_t k, uint8_t v)
{
    as_patch_t *p = &g.p;
    switch (page * 4u + k) {
    case PG_SOUND * 4: p->shape = v; break;
    case PG_SOUND * 4 + 1: p->tone = v; break;
    case PG_SOUND * 4 + 2: case PG_LFO * 4 + 1: p->move = v; break;
    case PG_SOUND * 4 + 3: case PG_ENV * 4 + 1: p->len = v; break;
    case PG_MIX * 4: p->fx = v; break;
    case PG_MIX * 4 + 1: p->space = v; break;
    case PG_MIX * 4 + 2: as_bpm = v; return;
    case PG_MIX * 4 + 3: as_sg_level = v; return;
    case PG_KINDS * 4: p->fxk = v; break;
    case PG_KINDS * 4 + 1: as_sp_kind = v; return;
    case PG_KINDS * 4 + 2: as_sg_want = v; return;
    case PG_KINDS * 4 + 3: g.quiet = v; return;
    case PG_ENV * 4: p->atk = v; break;
    case PG_ENV * 4 + 2: p->sus = v; break;
    case PG_ENV * 4 + 3: p->rel = (int8_t)(v - 64); break;
    case PG_LFO * 4: p->lfo_rate = (int8_t)(v - 64); break;
    case PG_LFO * 4 + 2: p->lfo_to = v; break;
    case PG_LFO * 4 + 3: p->lfo_wave = v; break;
    case PG_ARP * 4: as_arp_mode = v; if (v) as_arp_last = v; return;
    case PG_ARP * 4 + 1: as_arp_rate = v; return;
    case PG_ARP * 4 + 2: as_arp_oct = v; return;
    case PG_ARP * 4 + 3: as_arp_latch = v; return;
    case PG_SEQ * 4: as_seq.rate = v; return;
    case PG_SEQ * 4 + 1: as_seq.gate = v; return;
    case PG_SEQ * 4 + 2: as_seq.change = v; return;
    case PG_SEQ * 4 + 3: as_seq.key = (int8_t)(v - 64); return;
    default: return;
    }
    if (!touched) { touched = 1; dirty |= D_NAME; }                        /* (all of these belong to the sound) */
    apply();
}
static void knob_text(char *s, const knob_t *n, uint32_t v, uint32_t cap)
{
    s[0] = 0;
    if (n->type == VW) cat(s, n->w[v], cap);
    else if (n->type == VS) { cat(s, v > 64u ? "+" : v < 64u ? "-" : "", cap); cat_u(s, v > 64u ? v - 64u : 64u - v, cap); }
    else cat_u(s, n->type == VBPM ? v : (v * 100u + 63u) / 127u, cap);
}

/* ------------------------------------------------------------------------------------------------ the screen */

static void draw_top(void)                      /* 0..25: where you are, and the processor */
{
    char s[32] = "";
    cv_begin(240, 26, C_RED);
    if (page == PG_CPU) cat(s, "PROCESSOR", sizeof s);
    else if (page == PG_SAVE) cat(s, "SAVE THIS SOUND", sizeof s);
    else {
        if (g.preset < AS_NPRESETS) { cat_u(s, g.preset + 1u, sizeof s); cat(s, " OF 40  ", sizeof s); }
        else cat(s, "MINE  ", sizeof s);
        cat(s, AS_KIND_NAME[g.p.kind], sizeof s);
    }
    cv_text(8, 5, &FONT_S, s, C_WHITE);
    s[0] = 0;
    cat_u(s, (cpu_now + 8u) >> 4, sizeof s); cat(s, "%", sizeof s);
    cv_text(232 - text_w(&FONT_S, s), 5, &FONT_S, s, C_WHITE);
    cv_blit(0, 0);
}
static void mid(int32_t y, const char *s, uint32_t big, uint16_t c)        /* a line in the middle */
{
    if (big) cv_text(120 - text_w(&FONT_L, s) / 2, y, &FONT_L, s, c);
    else cv_text(120 - text_w(&FONT_S, s) / 2, y, &FONT_S, s, c);
}
static void draw_name(void)                     /* 28..95 */
{
    char s[32] = "";
    uint32_t i;
    cv_begin(240, 68, C_BLACK);
    if (page == PG_SEQ) {                       /* the sixteen steps */
        uint32_t len = as_seq.len;
        for (i = 0; i < SEQ_STEPS; i++) {
            int32_t x = 8 + (int32_t)(i % 8u) * 28, y = i < 8u ? 2 : 22;
            uint32_t now = as_seq_on && len && as_seq_at == i;
            cv_rect(x, y, 26, 17, i < len ? (now ? C_YEL : C_LINE) : RGB(40, 40, 40));
            if (i < len && as_seq.n[i][0]) cv_rect(x + 3, y + 3, 20, 11, now ? C_BLACK : C_WHITE);
        }
        if (rec_on) cat(s, "REC ends it, SEL is a rest", sizeof s);
        else if (len) cat(s, as_seq_on ? "SEQ stops it" : "SEQ plays it", sizeof s);
        else cat(s, "REC, then play some keys", sizeof s);
        mid(44, s, 0, rec_on ? C_YEL : C_SOFT);
        cv_blit(0, 28);
        return;
    }
    if (page == PG_SAVE) {
        uint32_t used = user.used[save_at];
        mid(4, sound_name(AS_NPRESETS + save_at), 1, C_WHITE);
        if (used) { cat(s, "replaces ", sizeof s); cat(s, AS_KIND_NAME[user.p[save_at].kind], sizeof s); }
        else cat(s, "an empty place", sizeof s);
        mid(42, s, 0, used ? C_YEL : C_SOFT);
        cv_blit(0, 28);
        return;
    }
    mid(4, sound_name(g.preset), 1, C_WHITE);
    mid(42, PAGE_WHAT[page] ? PAGE_WHAT[page] : touched ? "changed; EDIT undoes it" : AS_KIND_WHAT[g.p.kind], 0, !PAGE_WHAT[page] && touched ? C_YEL : C_SOFT);
    cv_blit(0, 28);
}
static void draw_knobs(void)                    /* 96..185: four bars, their names above and their values below */
{
    uint32_t k;
    cv_begin(240, 90, C_BLACK);
    if (page == PG_SAVE) {
        mid(6, "PRESETS picks a place", 0, C_WHITE);
        mid(30, "SAVE keeps it there", 0, C_WHITE);
        mid(54, "HOME leaves", 0, C_WHITE);
        cv_blit(0, 96);
        return;
    }
    for (k = 0; k < 4u; k++) {
        const knob_t *n = &KNOB[page][k];
        uint32_t v = knob_get(k), h;
        int32_t x = 2 + (int32_t)k * 60;
        char s[12];
        cv_text(x + 28 - text_w(&FONT_S, n->name) / 2, 0, &FONT_S, n->name, C_WHITE);
        cv_rect(x + 14, 20, 28, 50, C_LINE);
        cv_rect(x + 15, 21, 26, 48, C_BLACK);
        if (n->type == VS) {                    /* from the middle, up or down */
            h = (v > 64u ? v - 64u : 64u - v) * 24u / (n->hi - 64u);
            if (h > 24u) h = 24u;
            cv_rect(x + 15, 44, 26, 2, C_LINE);
            if (h) cv_rect(x + 15, v > 64u ? 45 - (int32_t)h : 45, 26, (int32_t)h, C_YEL);
        } else if (n->type == VW) {             /* a mark for each choice */
            uint32_t all = n->hi + 1u;
            cv_rect(x + 15, 69 - (int32_t)(48u * (v + 1u) / all), 26, (int32_t)(48u / all), C_YEL);
        } else {
            h = (v - n->lo) * 48u / (uint32_t)(n->hi - n->lo);
            cv_rect(x + 15, 69 - (int32_t)h, 26, (int32_t)h, C_YEL);
        }
        knob_text(s, n, v, sizeof s);
        cv_text(x + 28 - text_w(&FONT_S, s) / 2, 73, &FONT_S, s, n->type == VW ? C_WHITE : C_SOFT);
    }
    cv_blit(0, 96);
}
static void draw_foot(void)                     /* 190..239: the song, and what the buttons do or a message */
{
    static const char *const NOTE[12] = {"C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B"};
    char s[40] = "";
    cv_begin(240, 48, as_sg_on ? C_DEEP : C_BLACK);
    if (as_sg_on) {
        cat(s, AS_STYLE[as_sg_style].name, sizeof s); cat(s, " ", sizeof s);
        cat(s, as_sg_section(), sizeof s); cat(s, "  ", sizeof s);
        cat(s, NOTE[as_sg_root % 12u], sizeof s); cat(s, as_sg_minor ? " MINOR " : " MAJOR ", sizeof s);
        cat_u(s, as_bpm, sizeof s);
    } else cat(s, "PLAY starts a song", sizeof s);
    mid(6, s, 0, C_WHITE);
    mid(27, toast_ms ? toast : "hold OCT+ for a new song", 0, toast_ms ? C_YEL : C_SOFT);
    cv_blit(0, 190);
}
static void hundredths(char *s, uint32_t v, uint32_t cap)
{
    cat_u(s, v / 100u, cap); cat(s, ".", cap);
    cat_u(s, v / 10u % 10u, cap);
}
static void draw_cpu(void)                      /* 28..187, in two strips: the load now, or the test's results */
{
    static const char *const ROW[T_COUNT] = {"Analog", "Super", "Chip", "Wave", "FM", "Pluck", "Bowed", "Struck", "Voice", "Drums", "Chorus", "Echo", "Space", "Guard"};
    char s[40];
    uint32_t i;
    cv_begin(240, 80, C_BLACK);
    if (test_on) {
        cv_text(12, 10, &FONT_S, "Testing. It is silent for", C_WHITE);
        cv_text(12, 28, &FONT_S, "about ten seconds.", C_WHITE);
        cv_rect(12, 56, 216, 14, C_LINE);
        cv_rect(13, 57, (int32_t)(214u * test_on / T_COUNT), 12, C_YEL);
        cv_blit(0, 28);
        cv_begin(240, 80, C_BLACK);
        cv_blit(0, 108);
        return;
    }
    if (!test_done) {
        s[0] = 0; cat(s, "Now ", sizeof s); cat_u(s, (cpu_now + 8u) >> 4, sizeof s); cat(s, "%   peak ", sizeof s); cat_u(s, cpu_peak, sizeof s); cat(s, "%", sizeof s);
        cv_text(12, 6, &FONT_S, s, C_WHITE);
        s[0] = 0; cat(s, "Voices ", sizeof s); cat_u(s, as_active, sizeof s); cat(s, " of ", sizeof s); cat_u(s, as_cap, sizeof s);
        cv_text(12, 28, &FONT_S, s, C_WHITE);
        s[0] = 0; cat(s, "Times late ", sizeof s); cat_u(s, cpu_over, sizeof s);
        cv_text(12, 50, &FONT_S, s, cpu_over ? C_YEL : C_WHITE);
        cv_blit(0, 28);
        cv_begin(240, 80, C_BLACK);
        cv_text(12, 10, &FONT_S, "REC runs a test of every", C_SOFT);
        cv_text(12, 28, &FONT_S, "part (about 10 seconds).", C_SOFT);
        cv_text(12, 50, &FONT_S, "HOME goes back.", C_SOFT);
        cv_blit(0, 108);
        return;
    }
    cv_text(8, 2, &FONT_S, "Percent; kinds: a voice", C_SOFT);
    {                                           /* two columns of seven; the second strip begins with the fourth row */
        uint32_t strip, row, col;
        for (strip = 0; strip < 2u; strip++) {
            if (strip) { cv_blit(0, 28); cv_begin(240, 80, C_BLACK); }
            for (row = strip ? 3u : 0u; row < (strip ? 7u : 3u); row++)
                for (col = 0; col < 2u; col++) {
                    int32_t x = (int32_t)col * 120, y = strip ? (int32_t)(row - 3u) * 20 : 20 + (int32_t)row * 20;
                    i = col * 7u + row;
                    cv_text(x + 8, y, &FONT_S, ROW[i], C_WHITE);
                    s[0] = 0;
                    hundredths(s, test_res[i], sizeof s);
                    cv_text(x + 112 - text_w(&FONT_S, s), y, &FONT_S, s, C_YEL);
                }
        }
    }
    cv_blit(0, 108);
}

/* ------------------------------------------------------------------------------------------------ input */

static uint8_t want_save;                        /* 1 asked, 2 fading */
static void sound_cc(uint8_t *v, uint8_t to) { *v = to; touched = 1; apply(); dirty |= D_KNOBS | D_NAME; }
static void midi_in(void)
{
    uint8_t st, d1, d2;
    while (midi_get(&st, &d1, &d2)) {
        uint32_t ty = st & 0xF0u;
        if (st >= 0xF0u) continue;
        if (ty == 0x90u && d2) live_note(1, d1, d2);
        else if (ty == 0x80u || ty == 0x90u) live_note(0, d1, 0);
        else if (ty == 0xB0u && d1 == 123u) as_panic = 1;
        else if (ty == 0xB0u && d1 == 1u) sound_cc(&g.p.move, d2);
        else if (ty == 0xB0u && d1 == 74u) sound_cc(&g.p.tone, d2);
        else if (ty == 0xB0u && d1 == 73u) sound_cc(&g.p.atk, d2);
        else if (ty == 0xC0u && d1 < AS_NPRESETS) load_preset(d1);
    }
}
static void app_idle(void) { if (idle_ok) midi_in(); }

static void knob(uint32_t k, int32_t e)
{
    static int32_t rest[4];                      /* (a choice moves one place for every two clicks) */
    static uint8_t rest_page;
    char s[12];
    const knob_t *n;
    int32_t v;
    if (page >= PG_KNOBS) { page = PG_SOUND; dirty |= D_ALL; }
    if (rest_page != page) { rest_page = page; rest[0] = rest[1] = rest[2] = rest[3] = 0; }
    n = &KNOB[page][k];
    v = (int32_t)knob_get(k);
    if (n->type == VW) { rest[k] += e; e = rest[k] / 2; rest[k] -= e * 2; if (!e) return; }
    else if (n->type == VU || (n->type == VS && n->lo == 0u)) e *= as_abs(e) > 2 ? 6 : 3;          /* (a quick turn goes further) */
    knob_set(k, (uint8_t)as_clamp(v + e, n->lo, n->hi));
    dirty |= D_KNOBS;
    knob_text(s, n, knob_get(k), sizeof s);
    fm1_live_sr_knob(n->name, s, fm1_ms);
}
static int32_t enc(uint32_t id) { return fm1_enc_take(id) + fm1_live_take_enc((uint8_t)id); }
static void go(uint32_t to, const char *name) { page = (uint8_t)to; test_done = 0; dirty = D_ALL; say(name); }
static void new_song(void)
{
    if (test_on) return;
    as_sg_seed = fm1_ms ^ rnd ^ as_ticks();
    as_sg_req = 1;
    say("A NEW SONG");
}

/* recording steps: each key you press is the next step; keys pressed while another is down join it */
static void rec_end(void)
{
    if (!rec_on) return;
    rec_on = 0;
    if (as_seq.len) { as_seq.p = g.p; as_part[P_SEQ] = g.p; as_seq_on = 1; say("SEQUENCE PLAYS"); }
    else say("NOTHING RECORDED");
    dirty |= D_NAME;
}
static void rec_step(uint32_t note, uint32_t join)   /* note 0: a rest */
{
    uint32_t i;
    if (join && as_seq.len) {
        for (i = 0; i < SEQ_NOTES; i++) if (!as_seq.n[as_seq.len - 1u][i]) { as_seq.n[as_seq.len - 1u][i] = (uint8_t)note; break; }
        return;
    }
    if (as_seq.len >= SEQ_STEPS) return;
    for (i = 0; i < SEQ_NOTES; i++) as_seq.n[as_seq.len][i] = 0;
    as_seq.n[as_seq.len][0] = (uint8_t)note;
    as_seq.len++;
    dirty |= D_NAME;
}

static void save_now(void)                       /* the sound to its place, and everything for the next power-on */
{
    uint32_t bad;
    user.used[save_at] = 1; user.p[save_at] = g.p;
    g.preset = (uint8_t)(AS_NPRESETS + save_at);
    touched = 0;
    g.version = STORE_VERSION;
    g.song = as_sg_level; g.space = as_sp_kind; g.style = as_sg_want;
    g.arp_mode = as_arp_mode; g.arp_last = as_arp_last; g.arp_rate = as_arp_rate; g.arp_oct = as_arp_oct; g.arp_latch = as_arp_latch;
    g.seq = as_seq;
    bad = (uint32_t)(blob_save(BLOB_USER, &user, sizeof user) != 0);
    bad |= (uint32_t)(settings_save(&g, sizeof g) != 0);
    page = PG_SOUND;
    dirty = D_ALL;
    say(bad ? "NOT SAVED" : "SAVED");
}

static void app_step(void)
{
    static uint32_t t_draw, t_slow, drawn_song = ~0u, was_test, up_ms, up_long, drawn_step;
    uint32_t keys, down, up, b, rel, k, base, now = fm1_ms, glow = 0, song, lamps;
    uint16_t rr = 0;
    int32_t e;

    /* the keys */
    keys = fm1_in.notes | g_live.rem_keys;
    down = (keys & ~prev_keys) | fm1_input_note_edges();
    up = (prev_keys & ~keys) | (down & ~keys);
    base = (uint32_t)(53 + 12 * g.oct);
    for (k = 0; k < 27u; k++) {
        if (down >> k & 1u) {
            held[k] = (uint8_t)(base + k);
            live_note(1, held[k], 100);
            midi_send(0x90u, held[k], 100);
            if (rec_on) { rec_step(held[k], rec_join); rec_join = 1; }
            if (g.p.kind == K_DRUMS) say(AS_DRUM_NAME[held[k] % 12u]);
        }
        if (up >> k & 1u) { live_note(0, held[k], 0); midi_send(0x80u, held[k], 0); }
    }
    prev_keys = keys;
    if (!keys) {
        rec_join = 0;
        if (rec_on && as_seq.len >= SEQ_STEPS) rec_end();
    }

    /* the buttons */
    b = fm1_input_edges(&rel) | fm1_live_take_btn_edges(&rr);
    rnd += b * 7919u + down + now * (b || down);   /* (your timing is the dice) */
    if (!rnd) rnd = 1;
    /* OCT+: a tap (when you let go) the octave, held 0.7 s a new song */
    if (b & (1u << BTN_OCT_UP)) { up_ms = now | 1u; up_long = 0; }
    if (up_ms && !up_long && (int32_t)(now - up_ms) >= 700) { up_long = 1; new_song(); }
    if (up_ms && !(fm1_in.buttons >> BTN_OCT_UP & 1u) && (((rel | rr) >> BTN_OCT_UP & 1u) || (int32_t)(now - up_ms) > 1500)) {
        if (!up_long && g.oct < 2) { g.oct++; say("OCTAVE UP"); }
        up_ms = 0;
    }
    if (b & (1u << BTN_OCT_DOWN) && g.oct > -2) { g.oct--; say("OCTAVE DOWN"); }
    if (b & (1u << BTN_HOME)) go(PG_SOUND, "SOUND KNOBS");
    if (b & (1u << BTN_FX)) { if (page == PG_MIX) go(PG_KINDS, "KINDS OF EFFECT AND SONG"); else go(PG_MIX, "EFFECT AND SONG KNOBS"); }
    if (b & (1u << BTN_ENV)) go(PG_ENV, "ENVELOPE");
    if (b & (1u << BTN_LFO)) go(PG_LFO, "SLOW WAVE");
    if (b & (1u << BTN_ARP)) {                   /* the page (and on), then on or off */
        uint32_t there = page == PG_ARP;
        as_arp_mode = there && as_arp_mode ? ARP_OFF : as_arp_last;
        go(PG_ARP, as_arp_mode ? "ARPEGGIO ON" : "ARPEGGIO OFF");
    }
    if (b & (1u << BTN_SEQ)) {                   /* the page, then on or off */
        if (page != PG_SEQ) go(PG_SEQ, "SEQUENCE");
        else if (rec_on) rec_end();
        else if (as_seq.len) { as_seq_on = !as_seq_on; say(as_seq_on ? "SEQUENCE PLAYS" : "SEQUENCE STOPS"); }
        else say("REC, THEN PLAY SOME KEYS");
    }
    if (page != PG_SEQ && rec_on) rec_end();
    if (b & (1u << BTN_GLO)) { cpu_peak = 0; cpu_over = 0; go(PG_CPU, "PROCESSOR"); }
    if (b & (1u << BTN_EDIT) && touched) { load_preset(g.preset); say("AS IT WAS"); }
    if (b & (1u << BTN_SEL)) {
        if (rec_on) { rec_step(0, 0); say("A REST"); if (as_seq.len >= SEQ_STEPS) rec_end(); }
        else {                                   /* surprise: another preset, its knobs moved */
            load_preset(rand_m(AS_NPRESETS));
            g.p.shape = (uint8_t)as_clamp(g.p.shape + (int32_t)rand_m(61) - 30, 0, 127);
            g.p.tone = (uint8_t)as_clamp(g.p.tone + (int32_t)rand_m(51) - 25, 0, 127);
            g.p.move = (uint8_t)as_clamp(g.p.move + (int32_t)rand_m(51) - 25, 0, 127);
            g.p.fxk = (uint8_t)rand_m(5) % FX_COUNT;
            g.p.fx = (uint8_t)rand_m(g.p.fxk >= FX_DRIVE ? 70u : 100u);
            g.p.space = (uint8_t)rand_m(110);
            touched = 1;
            apply();
            say("SURPRISE");
        }
    }
    if (!test_on) {
        if (b & (1u << BTN_PLAY)) {
            say(as_sg_on ? "SONG STOPS" : "SONG PLAYS");
            as_sg_req = as_sg_on ? 2u : 1u;
        }
        if (b & (1u << BTN_REC)) {
            if (page == PG_CPU) { as_sg_on = 0; as_seq_on = 0; test_done = 0; test_n = 0; test_on = 1; say("TESTING"); }
            else if (page != PG_SEQ) new_song();
            else if (rec_on) rec_end();
            else { as_seq_on = 0; as_seq.len = 0; rec_on = 1; rec_join = 0; dirty |= D_NAME; say("PLAY THE STEPS"); }
        }
        if (b & (1u << BTN_SAVE) && !want_save) {
            if (page == PG_SAVE) want_save = 1;
            else {                               /* the place it came from, else the first empty one */
                rec_end();
                save_at = 0;
                if (g.preset >= AS_NPRESETS) save_at = (uint8_t)(g.preset - AS_NPRESETS);
                else while (save_at < NUSER - 1u && user.used[save_at]) save_at++;
                go(PG_SAVE, "CHOOSE A PLACE");
            }
        }
    }

    /* the encoders */
    if ((e = enc(ENC_PRESETS)) != 0) {
        if (page == PG_SAVE) { save_at = (uint8_t)(((int32_t)save_at + e + 160) % (int32_t)NUSER); dirty |= D_NAME; fm1_live_sr_say(1u, sound_name(AS_NPRESETS + save_at)); }
        else step_preset(e);
    }
    if ((e = enc(ENC_ALGORITHM)) != 0) load_preset((g.p.kind + (e > 0 ? 1u : K_COUNT - 1u)) % K_COUNT * 4u);
    if ((e = enc(ENC_SELECT)) != 0) {
        char s[24] = "SPEED ";
        as_bpm = (uint8_t)as_clamp((int32_t)as_bpm + e, 50, 140);
        cat_u(s, as_bpm, sizeof s);
        say(s);
        if (page == PG_MIX) dirty |= D_KNOBS;
    }
    for (k = 0; k < 4u; k++) if ((e = enc(ENC_KNOB1 + k)) != 0) knob(k, e);
    midi_in();

    if (want_save == 1u) { want_save = 2; as_hushed = 0; as_hush = 1; }
    if (want_save == 2u && as_hushed >= 4u) { save_now(); want_save = 0; as_hush = 0; }

    /* the lights: keys held are lit; keys of the song's scale glow, so you can play along */
    lit_keys = keys;
    if (as_sg_on && g.p.kind != K_DRUMS)
        for (k = 0; k < 27u; k++) {
            uint32_t pc = (base + k + 120u - as_sg_root) % 12u, i;
            for (i = 0; i < 5u; i++) if (AS_PENTA[as_sg_minor][i] == pc) glow |= 1u << k;
        }
    for (k = 0; k < 27u; k++) { fm1_led_key(KEY_LED(k), lit_keys >> k & 1u); fm1_led_key_glow(KEY_LED(k), glow >> k & 1u); }
    lamps = (uint32_t)(as_sg_on != 0) << BTN_PLAY | (uint32_t)rec_on << BTN_REC | (uint32_t)touched << BTN_EDIT | (uint32_t)(g.oct < 0) << BTN_OCT_DOWN | (uint32_t)(g.oct > 0) << BTN_OCT_UP |
            (uint32_t)(page == PG_SOUND) << BTN_HOME | (uint32_t)(page == PG_MIX || page == PG_KINDS) << BTN_FX | (uint32_t)(page == PG_ENV) << BTN_ENV | (uint32_t)(page == PG_LFO) << BTN_LFO |
            (uint32_t)(as_arp_mode != 0) << BTN_ARP | (uint32_t)(as_seq_on != 0) << BTN_SEQ | (uint32_t)(page == PG_SAVE) << BTN_SAVE | (uint32_t)(page == PG_CPU) << BTN_GLO;
    for (k = 0; k < 14u; k++) if (k != BTN_SEL) fm1_led_key(k, lamps >> k & 1u);
    {
        uint8_t full = 0, where = 0;
        fm1_live_tick(now, (uint16_t)fm1_in.buttons, fm1_in.notes, g.oct, g_master_7bit, lit_keys, glow, (uint16_t)lamps, 0, &full, &where);
        if (full) dirty = D_ALL;
        if (where) fm1_live_sr_say(1u, sound_name(g.preset));
    }

    /* the screen: what changed, at most 25 times a second */
    if (toast_ms && (int32_t)(now - toast_ms) > 1800) { toast_ms = 0; dirty |= D_FOOT; }
    song = as_sg_on ? 1u + as_sg_sect + ((uint32_t)as_bpm << 8) + ((uint32_t)as_sg_root << 16) + ((uint32_t)as_sg_minor << 24) + ((uint32_t)as_sg_style << 25) : 0u;
    if (song != drawn_song) { drawn_song = song; dirty |= D_FOOT; if (page == PG_MIX) dirty |= D_KNOBS; }
    if (page == PG_SEQ && as_seq_on && as_seq_at != drawn_step) { drawn_step = as_seq_at; dirty |= D_NAME; }
    if (now - t_slow >= 500u) { t_slow = now; dirty |= D_TOP; if (page == PG_CPU && !test_done) dirty |= D_KNOBS; }
    if (was_test != test_on) { was_test = test_on; if (!test_on && test_done) say("TEST DONE"); dirty |= D_KNOBS; }
    if (dirty && now - t_draw >= 40u) {
        uint32_t d = dirty;
        t_draw = now;
        dirty = 0;
        idle_ok = 1;                            /* (the drawing may read MIDI meanwhile) */
        if (d & D_TOP) draw_top();
        if (page == PG_CPU) { if (d & (D_NAME | D_KNOBS)) draw_cpu(); }
        else {
            if (d & D_NAME) draw_name();
            if (d & D_KNOBS) draw_knobs();
        }
        if (d & D_FOOT) draw_foot();
        idle_ok = 0;
    }
}

static void app_init(void)
{
    uint32_t i, j, bad, boots = 0;
    if (blob_load(BLOB_USER, &user, sizeof user)) for (i = 0; i < sizeof user; i++) ((uint8_t *)&user)[i] = 0;
    for (i = 0; i < NUSER; i++) if (user.used[i] > 1u || patch_bad(&user.p[i])) user.used[i] = 0;
    bad = (uint32_t)(settings_load(&g, sizeof g) != 0) || g.version != STORE_VERSION || g.preset >= AS_NPRESETS + NUSER || patch_bad(&g.p) || g.oct < -2 || g.oct > 2 ||
          (g.preset >= AS_NPRESETS && !user.used[g.preset - AS_NPRESETS]) || g.space >= SP_COUNT || g.style > AS_NSTYLES || g.arp_mode >= ARP_COUNT || g.arp_last >= ARP_COUNT ||
          g.arp_rate >= RT_COUNT || g.arp_oct > 2u || g.seq.len > SEQ_STEPS || g.seq.rate >= RT_COUNT || g.seq.key < -12 || g.seq.key > 12 || patch_bad(&g.seq.p);
    for (i = 0; i < SEQ_STEPS && !bad; i++) for (j = 0; j < SEQ_NOTES; j++) bad |= g.seq.n[i][j] > 127u;
    if (bad) {
        for (i = 0; i < sizeof g; i++) ((uint8_t *)&g)[i] = 0;
        g.song = 100; g.space = SP_HALL; g.arp_last = ARP_UP; g.arp_rate = RT_16;
        g.seq = as_seq;
        load_preset(16);
    } else {
        const uint8_t *a = (const uint8_t *)&g.p, *b = (const uint8_t *)sound_patch(g.preset);
        for (i = 0; i < sizeof g.p; i++) if (a[i] != b[i]) touched = 1;
        apply();
    }
    as_sg_level = g.song; as_sp_kind = g.space; as_sg_want = g.style;
    as_arp_mode = g.arp_mode; as_arp_last = g.arp_last; as_arp_rate = g.arp_rate; as_arp_oct = g.arp_oct; as_arp_latch = g.arp_latch;
    as_seq = g.seq;
    as_part[P_SEQ] = as_seq.p;
    page = PG_SOUND;
    /* the first song: never the one from last time, so the power-ons are counted in flash */
    if (blob_load(BLOB_BOOTS, &boots, sizeof boots)) boots = 0;
    boots++;
    (void)blob_save(BLOB_BOOTS, &boots, sizeof boots);
    rnd = (boots * 2654435761u) ^ 0x1234ABCDu ^ as_ticks();
    if (!rnd) rnd = 1;
    lcd_fill(0, 0, 240, 240, C_BLACK);
    say("VERSION " APP_VER);
    if (!g.quiet) { rand_m(2); as_sg_seed = rnd; as_sg_req = 1; }
}
static void app_main(void)
{
    app_init();
    for (;;) { platform_poll(); app_step(); }
}
