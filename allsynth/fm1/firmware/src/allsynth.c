/* SPDX-License-Identifier: GPL-3.0-only */
/* All Synth for the M-VAVE FM-1, a trial: six kinds of synthesis, a chorus, a hall, one generative song style, and a
 * processor test that says how much more would fit. The bigger sibling is the web page in ../..; this shares its ideas,
 * not its code (the chip has no floating point). Built on the Dinghy / Felucca / SLOOP platform (platform.c).
 *
 *   keys       play; with a drum sound each key is a drum
 *   PRESETS    the sound (24)            ALGORITHM  the kind of synthesis (6)
 *   KNOB 1-4   SHAPE TONE MOVE LENGTH, or after FX: EFFECT SPACE SPEED SONG
 *   SELECT     the song's speed
 *   PLAY       the song on or off        REC        compose a new one
 *   SEL        surprise me: a new sound  EDIT       this sound as it was
 *   HOME FX    the two knob pages        GLO        the processor page; there REC runs the test
 *   OCT- OCT+  the octave                SAVE       keep everything for the next power-on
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
enum { T_KINDS = K_COUNT, T_FX = K_COUNT, T_SPACE, T_GUARD, T_COUNT };
#define T_WARM 48u
#define T_RUN 256u
static volatile uint8_t test_on, test_done;     /* test_on: 1 + the step */
static volatile uint32_t test_res[T_COUNT];
static uint32_t test_n, test_sum;
static as_patch_t test_keep;
static void test_block(int32_t *out)
{
    static const uint8_t PRE[K_COUNT] = {0, 4, 8, 13, 16, 20};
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
    for (i = 0; i < AS_BLK; i++) { as_mixl[i] = as_mixr[i] = 0; as_sendc[i] = as_sends[i] = (int32_t)(as_noise() >> 3); }
    t0 = as_ticks();
    if (s < T_KINDS) for (i = 0; i < 4u; i++) as_voice_render(i);
    else if (s == T_FX) as_chorus();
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

static void app_audio(int32_t *out, uint32_t n)
{
    uint32_t b, t0 = as_ticks();
    for (b = 0; b + AS_BLK <= n; b += AS_BLK) {
        if (test_on) {
            if (test_n % 4u == 0u && b) break;   /* (one measured stretch an interrupt: never late) */
            test_block(out + 2u * b);
            continue;
        }
        while (as_evr != as_evw) {
            as_ev_t e = as_evq[as_evr & 63u];
            as_evr++;
            if (e.on) as_note_on(P_LIVE, e.note, e.vel, 0);
            else as_note_off(P_LIVE, e.note);
        }
        if (as_panic) { as_panic = 0; as_part_off(P_LIVE); }
        as_song_block();
        as_block(out + 2u * b);
    }
    {
        static uint32_t calm;
        uint32_t pct = (as_ticks() - t0) * 100u / (n * (AS_TICKS_US * 1000u) / 441u * 10u);
        cpu_now = (uint32_t)((int32_t)cpu_now + (((int32_t)(pct << 4) - (int32_t)cpu_now) / 8));
        if (pct > cpu_peak) cpu_peak = pct;
        if (pct >= 100u) cpu_over++;
        /* the governor: short of time, one voice fewer; with time to spare for four seconds, one back */
        if (pct >= 80u) { if (as_cap > AS_CAP_MIN) as_cap--; calm = 0; }
        else if (pct >= 60u) calm = 0;
        else if (++calm > 700u) { calm = 0; if (as_cap < AS_NV) as_cap++; }
    }
}

/* ------------------------------------------------------------------------------------------------ state */

enum { PG_SOUND, PG_MIX, PG_CPU };
typedef struct {
    uint8_t version, preset, page, song;
    int8_t oct;
    uint8_t pad[3];
    as_patch_t p;
} store_t;
#define STORE_VERSION 1u
static store_t g;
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
static void load_preset(uint32_t i)
{
    g.preset = (uint8_t)(i % AS_NPRESETS);
    g.p = AS_PRESETS[g.preset].p;
    touched = 0;
    apply();
    dirty |= D_ALL;
    fm1_live_sr_say(1u, AS_PRESETS[g.preset].name);
}

/* ------------------------------------------------------------------------------------------------ the screen */

static void draw_top(void)                      /* 0..25: where you are, and the processor */
{
    char s[32] = "";
    cv_begin(240, 26, C_RED);
    if (g.page == PG_CPU) cat(s, "PROCESSOR", sizeof s);
    else { cat_u(s, g.preset + 1u, sizeof s); cat(s, " OF 24  ", sizeof s); cat(s, AS_KIND_NAME[g.p.kind], sizeof s); }
    cv_text(8, 5, &FONT_S, s, C_WHITE);
    s[0] = 0;
    cat_u(s, (cpu_now + 8u) >> 4, sizeof s); cat(s, "%", sizeof s);
    cv_text(232 - text_w(&FONT_S, s), 5, &FONT_S, s, C_WHITE);
    cv_blit(0, 0);
}
static void draw_name(void)                     /* 30..93 */
{
    char s[32] = "";
    cv_begin(240, 64, C_BLACK);
    cat(s, AS_PRESETS[g.preset].name, sizeof s);
    cv_text(120 - text_w(&FONT_L, s) / 2, 4, &FONT_L, s, C_WHITE);
    s[0] = 0;
    cat(s, touched ? "changed; EDIT undoes it" : AS_KIND_WHAT[g.p.kind], sizeof s);
    cv_text(120 - text_w(&FONT_S, s) / 2, 42, &FONT_S, s, touched ? C_YEL : C_SOFT);
    cv_blit(0, 28);
}
static const char *const LBL[2][4] = {{"SHAPE", "TONE", "MOVE", "LENGTH"}, {"EFFECT", "SPACE", "SPEED", "SONG"}};
static uint32_t knob_val(uint32_t k)
{
    if (g.page == PG_MIX) return k == 0u ? g.p.fx : k == 1u ? g.p.space : k == 2u ? as_bpm : as_sg_level;
    return k == 0u ? g.p.shape : k == 1u ? g.p.tone : k == 2u ? g.p.move : g.p.len;
}
static void draw_knobs(void)                    /* 96..185: four bars, their names above and their values below */
{
    uint32_t k;
    cv_begin(240, 90, C_BLACK);
    for (k = 0; k < 4u; k++) {
        uint32_t v = knob_val(k), speed = g.page == PG_MIX && k == 2u, h;
        int32_t x = 2 + (int32_t)k * 60;
        char s[8] = "";
        cv_text(x + 28 - text_w(&FONT_S, LBL[g.page == PG_MIX][k]) / 2, 0, &FONT_S, LBL[g.page == PG_MIX][k], C_WHITE);
        h = speed ? (v - 50u) * 48u / 90u : v * 48u / 127u;
        cv_rect(x + 14, 20, 28, 50, C_LINE);
        cv_rect(x + 15, 21, 26, 48, C_BLACK);
        cv_rect(x + 15, 69 - (int32_t)h, 26, (int32_t)h, C_YEL);
        cat_u(s, speed ? v : (v * 100u + 63u) / 127u, sizeof s);
        cv_text(x + 28 - text_w(&FONT_S, s) / 2, 73, &FONT_S, s, C_SOFT);
    }
    cv_blit(0, 96);
}
static void draw_foot(void)                     /* 190..239: the song, and what the buttons do or a message */
{
    static const char *const NOTE[12] = {"C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B"};
    char s[40] = "";
    cv_begin(240, 48, as_sg_on ? C_DEEP : C_BLACK);
    if (as_sg_on) {
        cat(s, AS_SECTION[as_sg_sect % 10u], sizeof s); cat(s, "  ", sizeof s);
        cat(s, NOTE[as_sg_root % 12u], sizeof s); cat(s, as_sg_minor ? " MINOR  " : " MAJOR  ", sizeof s);
        cat_u(s, as_bpm, sizeof s); cat(s, " BPM", sizeof s);
    } else cat(s, "PLAY starts a song", sizeof s);
    cv_text(120 - text_w(&FONT_S, s) / 2, 6, &FONT_S, s, C_WHITE);
    cv_text(120 - text_w(&FONT_S, toast_ms ? toast : "SEL surprise  FX more knobs") / 2, 27, &FONT_S, toast_ms ? toast : "SEL surprise  FX more knobs", toast_ms ? C_YEL : C_SOFT);
    cv_blit(0, 190);
}
static void hundredths(char *s, uint32_t v, uint32_t cap)
{
    cat_u(s, v / 100u, cap); cat(s, ".", cap);
    cat_u(s, v / 10u % 10u, cap);
    cat(s, "%", cap);
}
static void draw_cpu(void)                      /* 28..185, in two strips: the load now, or the test's results */
{
    static const char *const ROW[T_COUNT] = {"Analog voice", "FM voice", "Plucked voice", "Struck voice", "Singing voice", "Drum voice", "Chorus", "Hall", "Mix and guard"};
    char s[40];
    uint32_t i;
    cv_begin(240, 80, C_BLACK);
    if (test_on) {
        cv_text(12, 10, &FONT_S, "Testing. It is silent for", C_WHITE);
        cv_text(12, 28, &FONT_S, "a few seconds.", C_WHITE);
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
        cv_text(12, 28, &FONT_S, "part (about 6 seconds).", C_SOFT);
        cv_text(12, 50, &FONT_S, "HOME goes back.", C_SOFT);
        cv_blit(0, 108);
        return;
    }
    for (i = 0; i < T_COUNT; i++) {
        if (i == 5u) { cv_blit(0, 28); cv_begin(240, 80, C_BLACK); }
        cv_text(12, (int32_t)(i % 5u) * 16, &FONT_S, ROW[i], C_WHITE);
        s[0] = 0;
        hundredths(s, test_res[i], sizeof s);
        cv_text(228 - text_w(&FONT_S, s), (int32_t)(i % 5u) * 16, &FONT_S, s, C_YEL);
    }
    cv_blit(0, 108);
}

/* ------------------------------------------------------------------------------------------------ input */

static uint8_t want_save;
static void midi_in(void)
{
    uint8_t st, d1, d2;
    while (midi_get(&st, &d1, &d2)) {
        uint32_t ty = st & 0xF0u;
        if (st >= 0xF0u) continue;
        if (ty == 0x90u && d2) live_note(1, d1, d2);
        else if (ty == 0x80u || ty == 0x90u) live_note(0, d1, 0);
        else if (ty == 0xB0u && d1 == 123u) as_panic = 1;
        else if (ty == 0xB0u && d1 == 1u) { g.p.move = d2; touched = 1; apply(); dirty |= D_KNOBS | D_NAME; }
        else if (ty == 0xB0u && d1 == 74u) { g.p.tone = d2; touched = 1; apply(); dirty |= D_KNOBS | D_NAME; }
        else if (ty == 0xC0u && d1 < AS_NPRESETS) load_preset(d1);
    }
}
static void app_idle(void) { if (idle_ok) midi_in(); }

static uint8_t turn(uint32_t v, int32_t e, int32_t lo, int32_t hi)
{
    int32_t step = as_abs(e) > 2 ? e * 6 : e * 3;                           /* (a quick turn goes further) */
    return (uint8_t)as_clamp((int32_t)v + step, lo, hi);
}
static void set_speed(int32_t e)
{
    char s[24] = "SPEED ";
    as_bpm = (uint8_t)as_clamp((int32_t)as_bpm + e, 50, 140);
    cat_u(s, as_bpm, sizeof s);
    say(s);
    if (g.page == PG_MIX) dirty |= D_KNOBS;
}
static void knob(uint32_t k, int32_t e)
{
    char s[12] = "";
    if (g.page == PG_CPU) { g.page = PG_SOUND; dirty |= D_ALL; }
    if (g.page == PG_MIX) {
        if (k == 0u) g.p.fx = turn(g.p.fx, e, 0, 127);
        if (k == 1u) g.p.space = turn(g.p.space, e, 0, 127);
        if (k == 2u) { set_speed(e); return; }
        if (k == 3u) as_sg_level = turn(as_sg_level, e, 0, 127);
    } else {
        uint8_t *v = k == 0u ? &g.p.shape : k == 1u ? &g.p.tone : k == 2u ? &g.p.move : &g.p.len;
        *v = turn(*v, e, 0, 127);
    }
    if (!(g.page == PG_MIX && k == 3u) && !touched) { touched = 1; dirty |= D_NAME; }
    apply();
    dirty |= D_KNOBS;
    cat_u(s, (knob_val(k) * 100u + 63u) / 127u, sizeof s);
    fm1_live_sr_knob(LBL[g.page == PG_MIX][k], s, fm1_ms);
}
static int32_t enc(uint32_t id) { return fm1_enc_take(id) + fm1_live_take_enc((uint8_t)id); }

static void app_step(void)
{
    static uint32_t t_draw, t_slow, was_active, drawn_song = ~0u, was_test;
    uint32_t keys, down, up, b, rel, k, base, now = fm1_ms, glow = 0, song;
    uint16_t rr = 0;
    int32_t e;

    /* the keys */
    keys = fm1_in.notes | g_live.rem_keys;
    down = (keys & ~prev_keys) | fm1_input_note_edges();
    up = (prev_keys & ~keys) | (down & ~keys);
    prev_keys = keys;
    base = (uint32_t)(53 + 12 * g.oct);
    for (k = 0; k < 27u; k++) {
        if (down >> k & 1u) {
            held[k] = (uint8_t)(base + k);
            live_note(1, held[k], 100);
            midi_send(0x90u, held[k], 100);
            if (g.p.kind == K_DRUMS) say(AS_DRUM_NAME[held[k] % 12u]);
        }
        if (up >> k & 1u) { live_note(0, held[k], 0); midi_send(0x80u, held[k], 0); }
    }

    /* the buttons */
    b = fm1_input_edges(&rel) | fm1_live_take_btn_edges(&rr);
    rnd += b * 7919u + down + now * (b || down);   /* (your timing is the dice) */
    if (!rnd) rnd = 1;
    if (b & (1u << BTN_OCT_DOWN) && g.oct > -2) { g.oct--; say("OCTAVE DOWN"); }
    if (b & (1u << BTN_OCT_UP) && g.oct < 2) { g.oct++; say("OCTAVE UP"); }
    if (b & (1u << BTN_HOME)) { g.page = PG_SOUND; test_done = 0; dirty = D_ALL; say("SOUND KNOBS"); }
    if (b & (1u << BTN_FX)) { g.page = PG_MIX; dirty = D_ALL; say("EFFECT AND SONG KNOBS"); }
    if (b & (1u << BTN_GLO)) { g.page = PG_CPU; test_done = 0; cpu_peak = 0; cpu_over = 0; dirty = D_ALL; say("PROCESSOR"); }
    if (b & (1u << BTN_EDIT) && touched) { load_preset(g.preset); say("AS IT WAS"); }
    if (b & (1u << BTN_SEL)) {                   /* surprise: another preset, its knobs moved */
        load_preset(rand_m(AS_NPRESETS));
        g.p.shape = (uint8_t)as_clamp(g.p.shape + (int32_t)rand_m(61) - 30, 0, 127);
        g.p.tone = (uint8_t)as_clamp(g.p.tone + (int32_t)rand_m(51) - 25, 0, 127);
        g.p.move = (uint8_t)as_clamp(g.p.move + (int32_t)rand_m(51) - 25, 0, 127);
        g.p.fx = (uint8_t)rand_m(100);
        g.p.space = (uint8_t)rand_m(110);
        touched = 1;
        apply();
        say("SURPRISE");
    }
    if (!test_on) {
        if (b & (1u << BTN_PLAY)) {
            if (as_sg_seed == 1u) as_sg_seed = now ^ rnd;   /* (another song after each power-on) */
            as_sg_req = as_sg_on ? 2u : 1u;
            say(as_sg_on ? "SONG STOPS" : "SONG PLAYS");
        }
        if (b & (1u << BTN_REC)) {
            if (g.page == PG_CPU) { as_sg_on = 0; test_done = 0; test_n = 0; test_on = 1; say("TESTING"); }
            else { as_sg_seed = now ^ rnd; as_sg_req = 3; say("A NEW SONG"); }
        }
    }
    if (b & (1u << BTN_SAVE)) {                  /* (a save stops the sound for a moment, so not while it plays) */
        want_save = 1;
        say(as_sg_on || as_active ? "SAVES WHEN SILENT" : "SAVING");
    }
    if (b & (1u << BTN_ENV | 1u << BTN_LFO | 1u << BTN_ARP | 1u << BTN_SEQ)) say("NOT USED IN THIS TRIAL");

    /* the encoders */
    if ((e = enc(ENC_PRESETS)) != 0) load_preset((uint32_t)((int32_t)(g.preset + AS_NPRESETS * 8u) + e));
    if ((e = enc(ENC_ALGORITHM)) != 0) load_preset((uint32_t)(((int32_t)g.preset / 4 + (e > 0 ? 1 : 5)) % 6) * 4u);
    if ((e = enc(ENC_SELECT)) != 0) set_speed(e);
    for (k = 0; k < 4u; k++) if ((e = enc(ENC_KNOB1 + k)) != 0) knob(k, e);
    midi_in();

    if (want_save && !as_sg_on && !as_active && !test_on) {
        want_save = 0;
        g.version = STORE_VERSION;
        g.song = as_sg_level;
        say(settings_save(&g, sizeof g) ? "NOT SAVED" : "SAVED");
    }

    /* the lights: keys held are lit; keys of the song's scale glow, so you can play along */
    lit_keys = keys;
    if (as_sg_on && g.p.kind != K_DRUMS)
        for (k = 0; k < 27u; k++) {
            uint32_t pc = (base + k + 120u - as_sg_root) % 12u, i;
            for (i = 0; i < 5u; i++) if (AS_PENTA[as_sg_minor][i] == pc) glow |= 1u << k;
        }
    for (k = 0; k < 27u; k++) { fm1_led_key(KEY_LED(k), lit_keys >> k & 1u); fm1_led_key_glow(KEY_LED(k), glow >> k & 1u); }
    fm1_led_key(BTN_PLAY, as_sg_on);
    fm1_led_key(BTN_OCT_DOWN, g.oct < 0);
    fm1_led_key(BTN_OCT_UP, g.oct > 0);
    fm1_led_key(BTN_HOME, g.page == PG_SOUND);
    fm1_led_key(BTN_FX, g.page == PG_MIX);
    fm1_led_key(BTN_GLO, g.page == PG_CPU);
    fm1_led_key(BTN_EDIT, touched);
    {
        uint8_t full = 0, where = 0;
        fm1_live_tick(now, (uint16_t)fm1_in.buttons, fm1_in.notes, g.oct, g_master_7bit, lit_keys, glow,
                      (uint16_t)((uint32_t)as_sg_on << BTN_PLAY | (uint32_t)touched << BTN_EDIT | 1u << (g.page == PG_SOUND ? BTN_HOME : g.page == PG_MIX ? BTN_FX : BTN_GLO)), 0, &full, &where);
        if (full) dirty = D_ALL;
        if (where) fm1_live_sr_say(1u, AS_PRESETS[g.preset].name);
    }

    /* the screen: what changed, at most 25 times a second */
    if (toast_ms && now - toast_ms > 1800u) { toast_ms = 0; dirty |= D_FOOT; }
    song = as_sg_on ? 1u + as_sg_sect + ((uint32_t)as_bpm << 8) + ((uint32_t)as_sg_root << 16) + ((uint32_t)as_sg_minor << 24) : 0u;
    if (song != drawn_song) { drawn_song = song; dirty |= D_FOOT; if (g.page == PG_MIX) dirty |= D_KNOBS; }
    if (now - t_slow >= 500u) { t_slow = now; dirty |= D_TOP; if (g.page == PG_CPU && !test_done) dirty |= D_KNOBS; }
    if (was_test != test_on) { was_test = test_on; if (!test_on && test_done) say("TEST DONE"); dirty |= D_KNOBS; }
    (void)was_active;
    if (dirty && now - t_draw >= 40u) {
        uint32_t d = dirty;
        t_draw = now;
        dirty = 0;
        idle_ok = 1;                            /* (the drawing may read MIDI meanwhile) */
        if (d & D_TOP) draw_top();
        if (g.page == PG_CPU) { if (d & (D_NAME | D_KNOBS)) draw_cpu(); }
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
    if (settings_load(&g, sizeof g) || g.version != STORE_VERSION || g.preset >= AS_NPRESETS || g.p.kind >= K_COUNT || g.oct < -2 || g.oct > 2) {
        g.oct = 0; g.song = 100;
        load_preset(4);
    } else {
        const uint8_t *a = (const uint8_t *)&g.p, *b = (const uint8_t *)&AS_PRESETS[g.preset].p;
        uint32_t i;
        for (i = 0; i < sizeof g.p; i++) if (a[i] != b[i]) touched = 1;
        apply();
    }
    as_sg_level = g.song;
    g.page = PG_SOUND;
    lcd_fill(0, 0, 240, 240, C_BLACK);
    say("VERSION " APP_VER);
}
static void app_main(void)
{
    app_init();
    for (;;) { platform_poll(); app_step(); }
}
