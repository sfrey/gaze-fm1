/* SPDX-License-Identifier: GPL-3.0-only */
/* GAZE-1 Generative Shoegaze Song Creator, 4-Bar Phrase Composer & Preset Song Player.
 * Features:
 *   - 8-bar Verse A + 8-bar Wall/Chorus B melodies built like songs: a 2-bar motif, its answer,
 *     the motif again and a cadence; stepwise passing tones between chord tones (v0.95)
 *   - Whole-song forms (v0.95): intro, verse, chorus, verse, chorus, bridge, a bigger last chorus,
 *     outro (four templates, 48..64 bars), chords locked to the 4- and 8-bar phrases
 *   - A drummer (v0.95): 8 grooves, fills into each new part, snare builds into the last chorus,
 *     crash-riding walls; passing-note bass walks
 *   - 8 Handcrafted Preset Songs (P1..P8) + 99 rich Generative Songs (#01..#99)
 *   - 6 Tessera-inspired generators (GAZE, EUCLID, MARKOV, TURING, DRIFT, ANSWER) + EVOLVE & DEVELOP
 * Pure integer arithmetic — zero float, zero 64-bit division. */
#pragma once
#include <stdint.h>
#include "gaze_presets.h"
#include "gaze_dsp.h"

enum {
    SEC_INTRO = 0,
    SEC_VERSE = 1,
    SEC_WALL  = 2,
    SEC_HAZE  = 3
};

static const char *const SEC_NAMES[4] = {"INTRO", "VERSE", "WALL", "HAZE"};

enum {
    GEN_GAZE   = 0,
    GEN_EUCLID = 1,
    GEN_MARKOV = 2,
    GEN_TURING = 3,
    GEN_DRIFT  = 4,
    GEN_ANSWER = 5,
    GEN_NMODES = 6
};

static const char *const GEN_NAMES[GEN_NMODES] = {
    "GAZE", "EUCLID", "MARKOV", "TURING", "DRIFT", "ANSWER"
};

/* Lead cell encoding:
 *   -1   = rest (release lead)
 *   0..3 = trigger chord tone index (0=root, 1=5th, 2=7th/9th, 3=top extension)
 *   4..7 = trigger chord tone index (0..3) +12 semitones (soaring octave lift!)
 *   10   = hold/tie previous note
 *   11   = passing tone a step above the previous sung note (v0.95)
 *   12   = passing tone a step below the previous sung note (v0.95) */
#define LEAD_REST (-1)
#define LEAD_HOLD 10
#define LEAD_STEP_UP 11
#define LEAD_STEP_DN 12

/* Harmonic form & repetition pacing variety (not all the time — mixed across songs!) */
enum {
    FORM_CLASSIC   = 0, /* Standard 3-progression arc (Verse -> Wall -> Bridge) */
    FORM_HYPNOTIC  = 1, /* Longer passages on same chords (2-bar holds + 4-bar Intro/Haze drone) */
    FORM_REPRISE   = 2, /* Returns to main progression in Verse & Wall (texture/melody shift) */
    FORM_TWO_CHORD = 3  /* Hypnotic 2-chord pendulum in Intro/Verse/Haze, opens up in Wall */
};

/* Breathing / space / dynamic rest variety across songs (not all the time!) */
enum {
    BREATH_DRIVING  = 0, /* Full-energy shoegaze pocket & fills */
    BREATH_AIRY     = 1, /* Open bar-4 tails, gentle Intro/Haze, lead rests */
    BREATH_FLOATING = 2  /* Lush held-chord blooms, drumless Intro/Haze & pre-Wall hush */
};

typedef struct {
    volatile uint8_t playing;
    volatile uint8_t section;       /* 0..3 */
    volatile uint8_t bar;           /* 0..23 within song cycle */
    volatile uint8_t step;          /* 0..15 16th-note step in bar */
    volatile uint8_t chord_idx;     /* 0..3 current bar chord in progression */
    volatile uint8_t prog_verse;    /* index into GAZE_PROGS (0..19) */
    volatile uint8_t prog_wall;     /* complementary progression for WALL */
    volatile uint8_t prog_bridge;   /* 3rd harmonic section for HAZE/BRIDGE */
    volatile uint8_t pick_mode;     /* PICK_WALL / PICK_ARP_UP / PICK_POWER / PICK_DRIFT */
    volatile uint8_t chord_bars;    /* 1 or 2 bars per chord */
    volatile uint8_t form_style;    /* FORM_CLASSIC / FORM_HYPNOTIC / FORM_REPRISE / FORM_TWO_CHORD */
    volatile uint8_t breath_mode;   /* BREATH_DRIVING / BREATH_AIRY / BREATH_FLOATING */
    volatile uint8_t prev_chord_idx;/* chord_idx of previous bar (to let held chords ring!) */
    volatile uint8_t scene;         /* 0=AUTO, 1=VERSE, 2=WALL, 3=BRIDGE */
    volatile uint8_t arp_idx;       /* rolling string index for PICK_ARP_UP */
    volatile uint8_t beat_flash;    /* countdown frames for PLAY LED pulse */
    volatile uint8_t gen_mode;      /* 0..5 */
    volatile uint8_t evolve_on;     /* 1 = EVOLVE + DEVELOP active */
    volatile uint8_t cycle;         /* completed 24-bar cycles */
    volatile uint8_t preset_song;   /* 0..7 = handcrafted preset song, 255 = generative */
    volatile uint8_t active_chord_root;
    volatile uint8_t active_chord_notes[4];
    char active_chord_name[10];

    /* Rich 4-bar musical arrangement (distinct Verse A vs Wall B melodies + rhythmic variety!) */
    uint8_t strum_a[16];            /* Verse strum rhythm */
    uint8_t strum_b[16];            /* Wall/Chorus fuller strum rhythm */
    uint8_t bass_mask[16];          /* 0=rest, 1=root, 2=octave, 3=fifth */
    int8_t  lead_a[4][16];          /* 4-bar (64-step) Verse melodic phrase (Call/Answer/Lift/Cadence) */
    int8_t  lead_b[4][16];          /* 4-bar (64-step) Wall/Chorus soaring hook */
    uint8_t drum_kick[16];
    uint8_t drum_snare[16];
    uint8_t drum_hat[16];
    uint16_t turing_reg;

    uint32_t samp_acc;
    uint32_t rng_state;
    uint8_t  cur_prog_id;
    int8_t   bpm_drift;             /* organic per-bar tempo drift (-4..+4 BPM) */
    uint8_t  bar_steps;             /* active bar length: 16 (4/4), 12 (3/4), 14 (7/8), or 20 (5/4) */
    uint8_t  bar_step_pos;          /* 0..bar_steps-1 raw step position in current bar */
    uint8_t  pick_var;              /* 0..3 temporary per-bar playing-style variation, 255 = home pick_mode */
    uint8_t  chord_hold_cnt;        /* consecutive bars held on current chord */

    /* v0.95 whole-song form */
    uint8_t  form_tpl;              /* 0..GAZE_NFORMS-1: which song form template */
    uint8_t  form_part;             /* index of the current part in the template */
    uint8_t  part_bar;              /* bar within the current part (255 = before the first bar) */
    uint8_t  part_len;              /* bars in the current part */
    uint8_t  part_flags;            /* PART_* of the current part */
    uint8_t  next_sec;              /* section of the next part (255 = the song loops) */
    uint8_t  fill_kind;             /* this bar's drum fill: FK_* */
    uint8_t  sec_prog;              /* 0..3: how far through the current part */
    uint8_t  fill_var;              /* which fill of each kind (0..3) */
} gaze_song_t;

static gaze_song_t g_song;

/* ---- v0.95 Song forms ----
 * A part is a section (INTRO / VERSE / WALL / HAZE) for a number of bars; a HAZE part is either the
 * bridge (the 3rd progression) or the outro (the verse chords again, thinning out). */
#define PART_SECOND 1u              /* the second verse / chorus */
#define PART_FINAL  2u              /* the last chorus: biggest wall, a snare build into it */
#define PART_BRIDGE 4u              /* the middle-eight breakdown */
#define PART_OUTRO  8u              /* the song's tail */
typedef struct { uint8_t sec, bars, flags; } gaze_part_t;
#define GAZE_FORM_MAXP 8u
typedef struct { const char *name; uint8_t n; gaze_part_t p[GAZE_FORM_MAXP]; } gaze_form_t;
#define GAZE_NFORMS 4u
static const gaze_form_t GAZE_FORMS[GAZE_NFORMS] = {
    /* SONG (56 bars): the classic verse/chorus record */
    {"SONG", 8, {{SEC_INTRO, 4, 0}, {SEC_VERSE, 8, 0}, {SEC_WALL, 8, 0}, {SEC_VERSE, 8, PART_SECOND},
                 {SEC_WALL, 8, PART_SECOND}, {SEC_HAZE, 8, PART_BRIDGE}, {SEC_WALL, 8, PART_FINAL}, {SEC_HAZE, 4, PART_OUTRO}}},
    /* SLOW BUILD (64 bars): long intro, two verses before the first wall, a doubled last wall */
    {"SLOW BUILD", 7, {{SEC_INTRO, 8, 0}, {SEC_VERSE, 8, 0}, {SEC_VERSE, 8, PART_SECOND}, {SEC_WALL, 8, 0},
                       {SEC_HAZE, 8, PART_BRIDGE}, {SEC_WALL, 16, PART_FINAL}, {SEC_HAZE, 8, PART_OUTRO}}},
    /* TWO PEAKS (64 bars): short bridge, then the second chorus runs straight into a 16-bar finale */
    {"TWO PEAKS", 8, {{SEC_INTRO, 4, 0}, {SEC_VERSE, 8, 0}, {SEC_WALL, 8, 0}, {SEC_HAZE, 4, PART_BRIDGE},
                      {SEC_VERSE, 8, PART_SECOND}, {SEC_WALL, 8, PART_SECOND}, {SEC_WALL, 16, PART_FINAL}, {SEC_HAZE, 8, PART_OUTRO}}},
    /* DRONE (48 bars): one long swell for the ambient styles */
    {"DRONE", 6, {{SEC_INTRO, 8, 0}, {SEC_VERSE, 8, 0}, {SEC_WALL, 8, 0}, {SEC_HAZE, 8, PART_BRIDGE},
                  {SEC_WALL, 8, PART_FINAL}, {SEC_HAZE, 8, PART_OUTRO}}}
};

/* Drum fill kinds (chosen on each bar's downbeat) */
enum { FK_NONE = 0, FK_PICKUP, FK_SMALL, FK_BIG, FK_BUILD, FK_STOP };

static inline const gaze_part_t *song_cur_part(void)
{
    const gaze_form_t *f = &GAZE_FORMS[g_song.form_tpl % GAZE_NFORMS];
    return &f->p[g_song.form_part % f->n];
}

/* Load the bookkeeping for the current part (length, flags, what comes next) */
static void song_enter_part(void)
{
    const gaze_form_t *f = &GAZE_FORMS[g_song.form_tpl % GAZE_NFORMS];
    const gaze_part_t *pt;
    if (g_song.form_part >= f->n) g_song.form_part = 0u;
    pt = &f->p[g_song.form_part];
    g_song.part_len = pt->bars ? pt->bars : 4u;
    g_song.part_flags = pt->flags;
    g_song.next_sec = (g_song.form_part + 1u < f->n) ? f->p[g_song.form_part + 1u].sec : 255u;
}

/* Bars before part p of the current form (for the absolute bar counter) */
static uint8_t song_part_start_bar(uint8_t p)
{
    const gaze_form_t *f = &GAZE_FORMS[g_song.form_tpl % GAZE_NFORMS];
    uint32_t i, b = 0u;
    for (i = 0u; i < p && i < f->n; i++) b += f->p[i].bars;
    return (uint8_t)b;
}

static uint8_t song_form_bars(void)
{
    return song_part_start_bar(GAZE_FORM_MAXP);
}

/* Pick a song form to suit the style and the harmonic pacing */
static uint8_t song_pick_form(uint8_t style, uint8_t form_style, uint32_t r)
{
    if (style == STYLE_AMBIENT) return 3u;
    if (form_style == FORM_HYPNOTIC) return (r & 3u) ? 1u : 3u;
    if (form_style == FORM_REPRISE) return 2u;
    if (style == STYLE_BLACKGAZE || style == STYLE_NOWHERE) return (r & 1u) ? 2u : 0u;
    return (r % 5u == 0u) ? 1u : 0u;
}

static uint32_t g_voice_age = 1u;
static uint8_t  g_custom_prog[4] = {0u, 3u, 4u, 7u}; /* Default: bright Major Iadd9 -> IVmaj7 -> Vsus4 -> Imaj9 */
static uint8_t  g_custom_prog_on = 0u;
static volatile uint8_t g_live_lead_mode = 0u; /* 1 = keyboard solos live on Counter-Lead voice over song */
static volatile uint8_t g_rec_armed = 0u;      /* 1 = REC armed (step-seq when stopped, live overdub when playing) */
static uint8_t  g_rec_chord_mode = 0u;         /* 1 = recording 4-bar custom chords on MYCH page */
static uint8_t  g_rec_chord_slot = 0u;         /* 0..3 next custom chord bar slot */
static uint8_t  g_rec_step = 0u;               /* 0..31 current step in 4-bar step-entry sequencer */
static uint8_t  g_rec_cleared = 0u;            /* 1 once old lead has been cleared on first recorded note */
static volatile uint8_t g_user_seq_mode = 0u;  /* 1 = PLAY plays user's step-recorded sequence solo */
static uint8_t  g_rec_len = 0u;                /* number of recorded 8th-note steps (1..32) */
static uint8_t  g_user_seq_pos = 0u;           /* playback cursor in user sequence */
static uint8_t  g_user_seq_last_note = 0u;     /* last played user sequence MIDI note */

#define GAZE_NSEQ_SLOTS 8u
typedef struct {
    uint8_t len;                               /* 0 = empty, 1..32 = recorded steps */
    uint8_t rate_div;                          /* 0 = 1x (8th notes), 1 = 1/2x (quarter notes) */
    int8_t  notes[32];                         /* LEAD_REST (-1), LEAD_HOLD (10 = Tie), or MIDI 24..108 */
} gaze_seq_slot_t;
static gaze_seq_slot_t g_seq_slots[GAZE_NSEQ_SLOTS];
static uint8_t  g_seq_slot_idx = 0u;           /* active sequence slot 0..7 (S1..S8) */
static uint8_t  g_seq_rate_div = 0u;           /* active slot step rate: 0 = 1x, 1 = 1/2x */

/* Sequence Song Composer: 3 modes + Backing Band + Bar-Quantized Live Queueing */
enum {
    SEQ_MODE_SLOT     = 0, /* Single slot (with bar-quantized live queueing while playing!) */
    SEQ_MODE_CHAIN    = 1, /* Pattern Chain arranger (g_seq_chain[0..len-1]) */
    SEQ_MODE_SECTIONS = 2  /* 4-Section Song Mapper (INTRO/VERSE/WALL/HAZE -> S1..S8) */
};
#define GAZE_SEQ_CHAIN_MAX 16u
static volatile uint8_t g_seq_play_mode = SEQ_MODE_SLOT;
static volatile uint8_t g_seq_backing   = 0u;    /* 0 = Solo sequence, 1 = + Backing Band */
static volatile uint8_t g_seq_queued    = 255u;  /* 0..7 queued next slot for live switch, 255 = none */
static uint8_t g_seq_chain[GAZE_SEQ_CHAIN_MAX];  /* slot indices 0..7 */
static uint8_t g_seq_chain_len = 0u;             /* 0..16 */
static uint8_t g_seq_chain_pos = 0u;             /* current index in chain */
static uint8_t g_seq_sec_map[4] = { 0u, 1u, 2u, 3u }; /* INTRO/VERSE/WALL/HAZE -> 0..7 (S1..S8) or 8 (AUTO) */

static void gaze_seq_save_slot(uint8_t slot)
{
    uint32_t i;
    gaze_seq_slot_t *sl = &g_seq_slots[slot & 7u];
    sl->len = g_rec_len > 32u ? 32u : g_rec_len;
    sl->rate_div = g_seq_rate_div ? 1u : 0u;
    for (i = 0u; i < 32u; i++) {
        uint32_t b = (i >> 3) & 3u;
        uint32_t s = (i & 7u) << 1;
        sl->notes[i] = (i < sl->len) ? g_song.lead_a[b][s] : LEAD_REST;
    }
}

static void gaze_seq_apply_slot_now(uint8_t slot)
{
    uint32_t i;
    g_seq_slot_idx = slot & 7u;
    gaze_seq_slot_t *sl = &g_seq_slots[g_seq_slot_idx];
    g_rec_len = sl->len > 32u ? 32u : sl->len;
    g_seq_rate_div = sl->rate_div ? 1u : 0u;
    g_rec_step = 0u;
    g_user_seq_pos = 0u;
    g_user_seq_last_note = 0u;
    if (g_rec_len > 0u) {
        for (i = 0u; i < 32u; i++) {
            uint32_t b = (i >> 3) & 3u;
            uint32_t s = (i & 7u) << 1;
            int8_t n = (i < g_rec_len) ? sl->notes[i] : LEAD_REST;
            g_song.lead_a[b][s] = n;
            g_song.lead_b[b][s] = n;
            g_song.lead_a[b][s + 1u] = (n >= 24 || n == LEAD_HOLD) ? LEAD_HOLD : LEAD_REST;
            g_song.lead_b[b][s + 1u] = (n >= 24 || n == LEAD_HOLD) ? LEAD_HOLD : LEAD_REST;
        }
        g_user_seq_mode = 1u;
        g_rec_cleared = 1u;
    } else {
        g_user_seq_mode = 0u;
        g_rec_cleared = 0u;
    }
}

static void gaze_seq_load_slot(uint8_t slot)
{
    uint8_t s = slot & 7u;
    /* Bar-quantized live queueing when already playing a user sequence in SLOT mode! */
    if (g_song.playing && g_user_seq_mode && g_seq_play_mode == SEQ_MODE_SLOT && g_seq_slots[s].len > 0u && s != g_seq_slot_idx) {
        g_seq_queued = s;
        return;
    }
    g_seq_queued = 255u;
    gaze_seq_apply_slot_now(s);
}

static void gaze_seq_chain_push(uint8_t slot)
{
    if (g_seq_chain_len < GAZE_SEQ_CHAIN_MAX) {
        g_seq_chain[g_seq_chain_len++] = slot & 7u;
        g_seq_play_mode = SEQ_MODE_CHAIN;
        g_user_seq_mode = 1u;
    }
}

static void gaze_seq_chain_pop(void)
{
    if (g_seq_chain_len > 0u) g_seq_chain_len--;
    if (g_seq_chain_pos >= g_seq_chain_len) g_seq_chain_pos = 0u;
}

static void gaze_seq_clear_slot(uint8_t slot)
{
    uint32_t i;
    gaze_seq_slot_t *sl = &g_seq_slots[slot & 7u];
    sl->len = 0u;
    sl->rate_div = 0u;
    for (i = 0u; i < 32u; i++) sl->notes[i] = LEAD_REST;
    if ((slot & 7u) == g_seq_slot_idx) {
        g_rec_len = 0u;
        g_seq_rate_div = 0u;
        g_rec_step = 0u;
        g_user_seq_mode = 0u;
        g_rec_cleared = 0u;
    }
}

static void gaze_seq_set_step(uint8_t idx, int8_t val)
{
    uint32_t i;
    if (idx >= 32u) return;
    if (!g_rec_cleared) {
        for (i = 0u; i < 32u; i++) {
            uint32_t bb = (i >> 3) & 3u, ss = (i & 7u) << 1;
            g_song.lead_a[bb][ss] = LEAD_REST; g_song.lead_b[bb][ss] = LEAD_REST;
            g_song.lead_a[bb][ss + 1u] = LEAD_REST; g_song.lead_b[bb][ss + 1u] = LEAD_REST;
        }
        g_rec_cleared = 1u;
    }
    uint32_t b = (idx >> 3) & 3u;
    uint32_t s = (idx & 7u) << 1;
    g_song.lead_a[b][s] = val;
    g_song.lead_b[b][s] = val;
    g_song.lead_a[b][s + 1u] = (val >= 24 || val == LEAD_HOLD) ? LEAD_HOLD : LEAD_REST;
    g_song.lead_b[b][s + 1u] = (val >= 24 || val == LEAD_HOLD) ? LEAD_HOLD : LEAD_REST;
    if ((uint8_t)(idx + 1u) > g_rec_len && val != LEAD_REST) g_rec_len = (uint8_t)(idx + 1u);
    if (g_rec_len > 0u) g_user_seq_mode = 1u;
    gaze_seq_save_slot(g_seq_slot_idx);
}

static void gaze_seq_record_tie(void)
{
    uint8_t pos = g_rec_step & 31u;
    gaze_seq_set_step(pos, LEAD_HOLD);
    g_rec_step = (uint8_t)((pos + 1u) & 31u);
    if (g_rec_len < pos + 1u) g_rec_len = (uint8_t)(pos + 1u);
    gaze_seq_save_slot(g_seq_slot_idx);
}

static void gaze_seq_backspace(void)
{
    if (g_rec_len == 0u) return;
    uint8_t pos = (g_rec_step > 0u) ? (uint8_t)(g_rec_step - 1u) : (uint8_t)(g_rec_len - 1u);
    uint32_t b = (pos >> 3) & 3u;
    uint32_t s = (pos & 7u) << 1;
    g_song.lead_a[b][s] = LEAD_REST;
    g_song.lead_b[b][s] = LEAD_REST;
    g_song.lead_a[b][s + 1u] = LEAD_REST;
    g_song.lead_b[b][s + 1u] = LEAD_REST;
    g_rec_step = pos;
    if (pos + 1u >= g_rec_len) g_rec_len = pos;
    if (g_rec_len == 0u) g_user_seq_mode = 0u;
    gaze_seq_save_slot(g_seq_slot_idx);
}

static void gaze_seq_copy_slot(uint8_t dst)
{
    uint8_t d = dst & 7u;
    if (d == g_seq_slot_idx) return;
    gaze_seq_save_slot(g_seq_slot_idx);
    g_seq_slots[d] = g_seq_slots[g_seq_slot_idx];
}

static void gaze_seq_set_rate_div(uint8_t div)
{
    g_seq_rate_div = div ? 1u : 0u;
    g_seq_slots[g_seq_slot_idx].rate_div = g_seq_rate_div;
}

static uint32_t gaze_seq_slots_mask(void)
{
    uint32_t i, m = 0u;
    for (i = 0u; i < GAZE_NSEQ_SLOTS; i++)
        if (g_seq_slots[i].len > 0u) m |= (1u << i);
    return m;
}

static inline const gaze_chord_t *song_get_chord(uint8_t idx)
{
    if (g_custom_prog_on) return &GAZE_CUSTOM_PALETTE[g_custom_prog[idx & 3u] & 7u];
    return &GAZE_PROGS[g_song.cur_prog_id % GAZE_NPROGS].c[idx & 3u];
}

static void gaze_note_on(uint32_t note, uint32_t vel, uint16_t strum_delay, uint8_t is_song)
{
    uint32_t v, lo = 0u, hi = GAZE_NV, pick = 0u, best = 0xFFFFFFFFu;
    if (note > 115u || !vel) return;
    if (g_song.playing) {
        if (is_song) { lo = 0u; hi = 4u; }
        else         { lo = 4u; hi = GAZE_NV; }
    }
    pick = lo;
    for (v = lo; v < hi; v++) {
        uint32_t sc = (g_voices[v].note == note && g_voices[v].gate) ? 0u
                    : g_voices[v].gate ? (2147483648u + g_voices[v].age)
                    : (uint32_t)g_voices[v].env + 1u;
        if (sc < best) { best = sc; pick = v; }
    }
    g_voices[pick].pend_trig = 0u;
    __asm__ volatile("" ::: "memory");
    g_voices[pick].note = (uint8_t)note;
    g_voices[pick].pend_vel = (uint8_t)(vel > 127u ? 127u : vel);
    g_voices[pick].is_song = is_song;
    g_voices[pick].age = ++g_voice_age;
    g_voices[pick].pend_inc = midi_to_inc(note);
    g_voices[pick].pend_delay = strum_delay;
    g_voices[pick].gate = 1u;
    __asm__ volatile("" ::: "memory");
    g_voices[pick].pend_trig = 1u;
}

static void gaze_note_off(uint32_t note, uint8_t is_song)
{
    uint32_t v;
    for (v = 0; v < GAZE_NV; v++) {
        if (g_voices[v].note == note && g_voices[v].is_song == is_song)
            g_voices[v].gate = 0u;
    }
}

static void gaze_release_song_voices(void)
{
    uint32_t v;
    for (v = 0; v < GAZE_NV; v++)
        if (g_voices[v].is_song) g_voices[v].gate = 0u;
    g_lead.gate = 0u;
    g_bass.gate = 0u;
}

static int gaze_is_quiet(void)
{
    uint32_t v;
    if (g_song.playing) return 0;
    for (v = 0; v < GAZE_NV; v++)
        if (g_voices[v].gate || g_voices[v].env) return 0;
    if (g_lead.env || g_bass.env) return 0;
    return 1;
}

static inline uint32_t song_rand(void)
{
    uint32_t x = g_song.rng_state;
    if (!x) x = 1357924681u;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    g_song.rng_state = x;
    return x;
}

static void format_chord_name(char dst[10], uint32_t root_pc, const char *tag)
{
    const char *rn = NOTE_NAMES[root_pc % 12u];
    uint32_t i = 0u;
    while (*rn && i < 8u) dst[i++] = *rn++;
    while (*tag && i < 9u) dst[i++] = *tag++;
    dst[i] = 0;
}

/* ---- v0.95 Melody writer ----
 * A cell is an 8th note; one row of dst is 2 bars (16 eighths); 4 rows are an 8-bar section.
 * Written the way songs are: a 2-bar motif (row 0), its answer (row 1: same rhythm, the line moved),
 * the motif again (row 2), and a cadence (row 3: one or two long notes and a breath).
 * Strong / long notes sit on chord tones; short notes between them are passing tones a step from
 * the last note (LEAD_STEP_UP / LEAD_STEP_DN), so the line moves like a voice instead of jumping
 * around the chord. Shoegaze vocals stay narrow and hold long "ooh"s: the rhythms below are sparse. */
typedef struct { uint8_t n; uint8_t on[5]; uint8_t len[5]; } gaze_mrhy_t;
static const gaze_mrhy_t VERSE_RHY[8] = {
    {3, {0, 4, 6},     {4, 2, 6}},
    {3, {1, 4, 8},     {3, 3, 6}},
    {3, {0, 2, 4},     {2, 2, 8}},
    {4, {2, 4, 6, 8},  {2, 2, 2, 6}},
    {3, {0, 8, 10},    {6, 2, 4}},
    {4, {3, 4, 8, 10}, {1, 4, 2, 4}},
    {4, {0, 2, 3, 4},  {2, 1, 1, 8}},
    {3, {2, 6, 8},     {3, 2, 6}}
};
static const gaze_mrhy_t WALL_RHY[6] = {
    {2, {0, 8},     {8, 6}},
    {1, {0},        {13}},
    {2, {0, 4},     {4, 10}},
    {2, {2, 8},     {6, 7}},
    {3, {0, 6, 8},  {6, 2, 6}},
    {2, {0, 10},    {10, 4}}
};

/* One 2-bar row from a rhythm and a list of tones (tones[k] < 0 means "a passing step") */
static void mel_write_row(int8_t row[16], const gaze_mrhy_t *rh, const int8_t *tones, uint8_t max_end)
{
    uint32_t k, s;
    for (s = 0u; s < 16u; s++) row[s] = LEAD_REST;
    for (k = 0u; k < rh->n; k++) {
        uint32_t on = rh->on[k], len = rh->len[k];
        if (on >= max_end) break;
        if (on + len > max_end) len = max_end - on;
        row[on] = tones[k];
        for (s = on + 1u; s < on + len && s < 16u; s++) row[s] = LEAD_HOLD;
    }
}

/* Compose a singing, breathing 8-bar melodic phrase (Sung Verse vs. Soaring Chorus/Wall) */
static void compose_4bar_melody(int8_t dst[4][16], uint8_t style, uint8_t gen_mode, int is_wall)
{
    gaze_mrhy_t rh;
    int8_t tones[5] = {0, 0, 0, 0, 0}, ans[5] = {0, 0, 0, 0, 0};
    uint32_t k, b, s, r = song_rand();
    uint8_t lo_t = is_wall ? 1u : 0u;                 /* the wall sings higher in the chord */

    /* the motif's rhythm */
    if (gen_mode == GEN_DRIFT || style == STYLE_AMBIENT)
        rh = WALL_RHY[r % 6u];                        /* long held tones only */
    else if (is_wall)
        rh = WALL_RHY[r % 6u];
    else
        rh = VERSE_RHY[r % 8u];
    if (gen_mode == GEN_EUCLID && !is_wall) {
        /* Euclidean onsets: 3 or 4 notes spread evenly over 2 bars */
        uint32_t hits = 3u + ((r >> 4) & 1u), acc = 0u;
        rh.n = 0u;
        for (s = 0u; s < 12u && rh.n < 5u; s++) {
            acc += hits;
            if (acc >= 12u) { acc -= 12u; rh.on[rh.n++] = (uint8_t)s; }
        }
        for (k = 0u; k < rh.n; k++)
            rh.len[k] = (uint8_t)(((k + 1u < rh.n) ? rh.on[k + 1u] : 14u) - rh.on[k]);
    } else if (gen_mode == GEN_TURING) {
        /* the shift register picks the onsets (even eighths), 2..4 of them */
        rh.n = 0u;
        for (s = 0u; s < 12u && rh.n < 4u; s += 2u)
            if ((g_song.turing_reg >> s) & 1u) rh.on[rh.n++] = (uint8_t)s;
        if (rh.n < 2u) { rh.n = 2u; rh.on[0] = 0u; rh.on[1] = 8u; }
        for (k = 0u; k < rh.n; k++)
            rh.len[k] = (uint8_t)(((k + 1u < rh.n) ? rh.on[k + 1u] : 14u) - rh.on[k]);
    }

    /* the motif's tones: long notes on chord tones moving by one chord tone at a time, short notes
     * passing steps toward the next long note */
    {
        int8_t cur = (int8_t)(lo_t + (r >> 8) % 2u);
        int8_t prev_long = cur;
        for (k = 0u; k < rh.n; k++) {
            uint32_t rk = song_rand();
            uint32_t next_on = (k + 1u < rh.n) ? rh.on[k + 1u] : 16u;
            int is_short = (rh.len[k] <= 2u) && (k + 1u < rh.n) && (next_on - rh.on[k] <= 2u);
            if (k > 0u && is_short && (rk & 3u) != 0u) {
                tones[k] = (rk & 4u) ? LEAD_STEP_UP : LEAD_STEP_DN;
            } else {
                if (k > 0u) {
                    int8_t mv = (rk & 1u) ? 1 : -1;
                    if ((rk & 6u) == 0u) mv = 0;      /* sometimes the same note again: a chant */
                    cur = (int8_t)(prev_long + mv);
                    if (cur < (int8_t)lo_t) cur = (int8_t)(lo_t + 1u);
                    if (cur > 3) cur = 2;
                }
                tones[k] = cur;
                prev_long = cur;
            }
        }
        if (tones[0] < 0) tones[0] = (int8_t)lo_t;
    }
    /* the answer: same rhythm, the line a chord tone higher at the start and resolving down */
    for (k = 0u; k < rh.n; k++) {
        ans[k] = tones[k];
        if (tones[k] >= 0) {
            int8_t t = (int8_t)(tones[k] + ((k == 0u) ? 1 : 0));
            if (k + 1u == rh.n) t = (int8_t)(tones[k] > 0 ? tones[k] - 1 : 1);
            if (t > 3) t = 3;
            ans[k] = t;
        }
    }

    /* rows: motif, answer, motif (or a variation), cadence */
    mel_write_row(dst[0], &rh, tones, 15u);
    if (gen_mode == GEN_ANSWER && !is_wall) {
        /* call and space: the band answers the voice */
        for (s = 0u; s < 16u; s++) dst[1][s] = LEAD_REST;
    } else {
        mel_write_row(dst[1], &rh, ans, 14u);
    }
    if (gen_mode == GEN_MARKOV) {
        /* the third phrase wanders: each long tone moves by a chord tone */
        int8_t var[5];
        for (k = 0u; k < rh.n; k++) {
            uint32_t rk = song_rand();
            var[k] = tones[k];
            if (tones[k] >= 0) {
                int8_t t = (int8_t)(tones[k] + ((rk & 1u) ? 1 : -1));
                if (t < 0) t = 1;
                if (t > 3) t = 2;
                var[k] = t;
            }
        }
        mel_write_row(dst[2], &rh, var, 15u);
    } else {
        mel_write_row(dst[2], &rh, tones, 15u);
    }
    /* the walls lift the third phrase (an octave on the High register) */
    if (is_wall)
        for (s = 0u; s < 16u; s++)
            if (dst[2][s] >= 0 && dst[2][s] < 4) dst[2][s] = (int8_t)(dst[2][s] + 4);
    /* cadence: lead into a long home note (root in the wall, the 5th at a verse's end: it stays open) */
    for (s = 0u; s < 16u; s++) dst[3][s] = LEAD_REST;
    b = song_rand();
    {
        int8_t home = is_wall ? 0 : 1;
        if (b & 1u) {
            /* two notes: a step into the home note */
            dst[3][0] = (int8_t)(home + 1);
            dst[3][1] = LEAD_HOLD; dst[3][2] = LEAD_HOLD;
            dst[3][3] = (b & 2u) ? LEAD_STEP_DN : LEAD_HOLD;
            dst[3][4] = home;
            for (s = 5u; s < 11u; s++) dst[3][s] = LEAD_HOLD;
        } else {
            dst[3][0] = home;
            for (s = 1u; s < 10u; s++) dst[3][s] = LEAD_HOLD;
        }
    }
}

/* Compose a cohesive, distinctive generative shoegaze song from (style, seed, root_key) */
static void song_compose(uint8_t style, uint8_t seed, uint8_t root_key)
{
    uint32_t s, p_v, p_w;
    g_song.rng_state = ((uint32_t)seed * 2654435761u) ^ ((uint32_t)style * 2246822519u)
                     ^ ((uint32_t)root_key * 3266489917u) ^ 19911104u;

    /* Pick complementary Verse & Wall progressions with wide variety across seeds! */
    switch (style) {
        case STYLE_LOVELESS:  p_v = song_rand() & 3u; p_w = (p_v + 1u + (song_rand() % 3u)) & 3u; break;
        case STYLE_SOON_DUB:  p_v = 4u + (song_rand() & 1u); p_w = (p_v == 4u) ? 5u : 2u; break;
        case STYLE_SOUVLAKI:  p_v = 6u + (song_rand() & 1u); p_w = (p_v == 6u) ? 7u : 15u; break;
        case STYLE_NOWHERE:   p_v = 8u + (song_rand() & 1u); p_w = (p_v == 8u) ? 9u : 0u; break;
        case STYLE_SOMETIMES: p_v = 10u + (song_rand() & 1u); p_w = (p_v == 10u) ? 11u : 3u; break;
        case STYLE_BLACKGAZE: p_v = 12u + (song_rand() & 1u); p_w = (p_v == 12u) ? 13u : 1u; break;
        case STYLE_AMBIENT:   p_v = (song_rand() & 1u) ? 14u : 3u; p_w = (p_v == 14u) ? 6u : 14u; break;
        default:              p_v = (song_rand() & 1u) ? 15u : 0u; p_w = (p_v == 15u) ? 1u : 15u; break;
    }
    /* Mix in sunlit Major-key shoegaze progressions (16..19) ~35% of the time (never all the time!) */
    if ((song_rand() % 3u) == 0u && style != STYLE_AMBIENT) {
        uint32_t maj_p = 16u + (song_rand() & 3u);
        if (song_rand() & 1u) p_v = maj_p;
        p_w = 16u + ((maj_p + 1u) & 3u);
    } else if ((seed % 3u) == 0u && style != STYLE_AMBIENT) {
        p_w = (p_v + 1u + (song_rand() % 7u)) % GAZE_NPROGS;
    }
    g_song.prog_verse = (uint8_t)p_v;
    g_song.prog_wall = (uint8_t)p_w;
    g_song.prog_bridge = (uint8_t)((p_w + 3u + (song_rand() % 5u)) % GAZE_NPROGS);
    g_song.cur_prog_id = g_song.prog_verse;
    g_user_seq_mode = 0u;
    g_song.cycle = 0u;
    g_song.arp_idx = 0u;
    g_song.turing_reg = (uint16_t)((song_rand() & 65535u) | 41221u);
    /* Pick a guitar texture & harmonic rhythm suited to the style and seed */
    if (style == STYLE_SOUVLAKI || style == STYLE_NOWHERE)
        g_song.pick_mode = (song_rand() & 1u) ? PICK_ARP_UP : PICK_WALL;
    else if (style == STYLE_AMBIENT || style == STYLE_SOMETIMES)
        g_song.pick_mode = PICK_DRIFT;
    else if (style == STYLE_BLACKGAZE || style == STYLE_LOVELESS)
        g_song.pick_mode = (song_rand() & 1u) ? PICK_POWER : PICK_WALL;
    else
        g_song.pick_mode = (uint8_t)(song_rand() & 3u);
    /* Varied harmonic pacing & repetition across generated songs (not all the time!) */
    {
        uint32_t fr = song_rand() % 20u;
        if (style == STYLE_AMBIENT || style == STYLE_SOON_DUB) {
            g_song.form_style = (fr < 9u) ? FORM_HYPNOTIC : (fr < 14u) ? FORM_TWO_CHORD : (fr < 17u) ? FORM_REPRISE : FORM_CLASSIC;
        } else {
            /* ~40% Classic, ~25% Hypnotic (longer holds), ~20% Reprise (return to main prog), ~15% Two-Chord vamp */
            g_song.form_style = (fr < 8u) ? FORM_CLASSIC : (fr < 13u) ? FORM_HYPNOTIC : (fr < 17u) ? FORM_REPRISE : FORM_TWO_CHORD;
        }
    }
    g_song.form_tpl = song_pick_form(style, g_song.form_style, song_rand());
    if (g_song.form_style == FORM_HYPNOTIC)
        g_song.chord_bars = 2u;
    else if (g_song.form_style == FORM_TWO_CHORD)
        g_song.chord_bars = (song_rand() & 1u) ? 2u : 1u;
    else
        g_song.chord_bars = (style == STYLE_SOON_DUB || style == STYLE_AMBIENT || (song_rand() % 5u) == 0u) ? 2u : 1u;

    /* Breathing & space variety: ambient/dreamy styles breathe often; driving styles mostly push */
    {
        uint32_t br = song_rand() % 20u;
        if (style == STYLE_AMBIENT || style == STYLE_SOMETIMES) {
            g_song.breath_mode = (br < 11u) ? BREATH_FLOATING : (br < 18u) ? BREATH_AIRY : BREATH_DRIVING;
        } else if (style == STYLE_SOUVLAKI || style == STYLE_SOON_DUB) {
            g_song.breath_mode = (br < 7u) ? BREATH_FLOATING : (br < 14u) ? BREATH_AIRY : BREATH_DRIVING;
        } else {
            /* Driving styles still occasionally get airy/floating contrast (~35%) */
            g_song.breath_mode = (br < 13u) ? BREATH_DRIVING : (br < 17u) ? BREATH_AIRY : BREATH_FLOATING;
        }
        g_song.prev_chord_idx = 255u;
    }

    for (s = 0u; s < 16u; s++) {
        g_song.strum_a[s] = 0; g_song.strum_b[s] = 0;
        g_song.bass_mask[s] = 0;
        g_song.drum_kick[s] = 0; g_song.drum_snare[s] = 0; g_song.drum_hat[s] = 0;
    }

    uint32_t groove_var = song_rand() & 1u;
    switch (style) {
        case STYLE_LOVELESS:
            g_song.strum_a[0] = 3; g_song.strum_a[6] = 2; g_song.strum_a[8] = 1; g_song.strum_a[14] = 2;
            g_song.strum_b[0] = 3; g_song.strum_b[3] = 2; g_song.strum_b[4] = 1; g_song.strum_b[6] = 2;
            g_song.strum_b[8] = 3; g_song.strum_b[11] = 2; g_song.strum_b[12] = 1; g_song.strum_b[14] = 2;
            for (s = 0u; s < 16u; s += 2u) g_song.bass_mask[s] = (s == 14u && groove_var) ? 3u : 1u;
            g_song.drum_kick[0] = 118; g_song.drum_kick[6] = 88; g_song.drum_kick[8] = 108;
            if (groove_var) g_song.drum_kick[10] = 86; else g_song.drum_kick[14] = 84;
            g_song.drum_snare[4] = 118; g_song.drum_snare[12] = 122;
            for (s = 0u; s < 16u; s += 2u) g_song.drum_hat[s] = (s == 0u) ? 205u : 78u;
            break;

        case STYLE_SOON_DUB:
            g_song.strum_a[0] = 3; g_song.strum_a[10] = 2;
            g_song.strum_b[0] = 3; g_song.strum_b[6] = 2; g_song.strum_b[10] = 1; g_song.strum_b[14] = 2;
            g_song.bass_mask[0] = 1; g_song.bass_mask[3] = 2; g_song.bass_mask[6] = 1;
            g_song.bass_mask[8] = 1; g_song.bass_mask[10] = 3; g_song.bass_mask[14] = 2;
            g_song.drum_kick[0] = 122; g_song.drum_kick[7] = 88; g_song.drum_kick[10] = 112;
            g_song.drum_snare[4] = 118; g_song.drum_snare[12] = 120;
            for (s = 0u; s < 16u; s++) g_song.drum_hat[s] = (s & 1u) ? 62u : 94u;
            break;

        case STYLE_SOUVLAKI:
            g_song.strum_a[0] = 3; g_song.strum_a[8] = 2;
            g_song.strum_b[0] = 3; g_song.strum_b[6] = 2; g_song.strum_b[8] = 1; g_song.strum_b[14] = 2;
            g_song.bass_mask[0] = 1; g_song.bass_mask[6] = 1; g_song.bass_mask[8] = 1; g_song.bass_mask[12] = 3;
            g_song.drum_kick[0] = 110; g_song.drum_kick[10] = 96;
            if (groove_var) g_song.drum_kick[6] = 74;
            g_song.drum_snare[4] = 104; g_song.drum_snare[12] = 112;
            for (s = 0u; s < 16u; s += 2u) g_song.drum_hat[s] = (s == 0u) ? 195u : 68u;
            break;

        case STYLE_NOWHERE:
            g_song.strum_a[0] = 3; g_song.strum_a[4] = 2; g_song.strum_a[8] = 3; g_song.strum_a[12] = 2;
            g_song.strum_b[0] = 3; g_song.strum_b[2] = 1; g_song.strum_b[4] = 2; g_song.strum_b[6] = 1;
            g_song.strum_b[8] = 3; g_song.strum_b[10] = 2; g_song.strum_b[12] = 1; g_song.strum_b[14] = 2;
            for (s = 0u; s < 16u; s += 2u) g_song.bass_mask[s] = (s == 12u) ? 3u : 1u;
            g_song.drum_kick[0] = 120; g_song.drum_kick[8] = 114; g_song.drum_kick[10] = 90;
            g_song.drum_snare[4] = 122; g_song.drum_snare[12] = 124;
            for (s = 0u; s < 16u; s += 2u) g_song.drum_hat[s] = (s == 0u) ? 215u : 88u;
            break;

        case STYLE_SOMETIMES:
            g_song.strum_a[0] = 3; g_song.strum_a[8] = 1;
            g_song.strum_b[0] = 3; g_song.strum_b[8] = 1; g_song.strum_b[12] = 2;
            g_song.bass_mask[0] = 1; g_song.bass_mask[4] = 1; g_song.bass_mask[8] = 1; g_song.bass_mask[12] = 1;
            g_song.drum_kick[0] = 118; g_song.drum_kick[6] = 84; g_song.drum_kick[10] = 96;
            g_song.drum_snare[8] = 116; /* dreamy half-time backbeat */
            for (s = 0u; s < 16u; s += 4u) g_song.drum_hat[s] = (s == 0u) ? 188u : 68u;
            break;

        case STYLE_BLACKGAZE:
            g_song.strum_a[0] = 3; g_song.strum_a[8] = 3;
            g_song.strum_b[0] = 3; g_song.strum_b[4] = 1; g_song.strum_b[8] = 3; g_song.strum_b[12] = 1;
            for (s = 0u; s < 16u; s += 2u) g_song.bass_mask[s] = 1u;
            g_song.drum_kick[0] = 124; g_song.drum_kick[2] = 94; g_song.drum_kick[6] = 104;
            g_song.drum_kick[8] = 124; g_song.drum_kick[10] = 94; g_song.drum_kick[14] = 100;
            g_song.drum_snare[4] = 124; g_song.drum_snare[12] = 124;
            for (s = 0u; s < 16u; s += 2u) g_song.drum_hat[s] = (s == 0u || s == 8u) ? 228u : 90u;
            break;

        case STYLE_AMBIENT:
            g_song.strum_a[0] = 3;
            g_song.strum_b[0] = 3; g_song.strum_b[8] = 2;
            g_song.bass_mask[0] = 1;
            g_song.drum_kick[0] = 72;
            g_song.drum_snare[8] = 68;
            g_song.drum_hat[0] = 155;
            break;

        default: /* STYLE_NUGAZE */
            g_song.strum_a[0] = 3; g_song.strum_a[6] = 1; g_song.strum_a[8] = 3; g_song.strum_a[14] = 2;
            g_song.strum_b[0] = 3; g_song.strum_b[3] = 2; g_song.strum_b[6] = 1;
            g_song.strum_b[8] = 3; g_song.strum_b[11] = 2; g_song.strum_b[14] = 1;
            for (s = 0u; s < 16u; s += 2u) g_song.bass_mask[s] = (s == 6u || s == 14u) ? 2u : 1u;
            g_song.drum_kick[0] = 120; g_song.drum_kick[6] = 96; g_song.drum_kick[8] = 112; g_song.drum_kick[14] = 90;
            g_song.drum_snare[4] = 120; g_song.drum_snare[12] = 122;
            for (s = 0u; s < 16u; s += 2u) g_song.drum_hat[s] = (s == 0u) ? 205u : 82u;
            break;
    }

    if (g_song.gen_mode == GEN_EUCLID) {
        uint32_t hits = (style == STYLE_AMBIENT || style == STYLE_SOMETIMES) ? 5u : 7u;
        uint32_t acc = 0u;
        for (s = 0u; s < 16u; s++) {
            acc += hits;
            if (acc >= 16u) {
                acc -= 16u;
                g_song.strum_b[s] = (s == 0u) ? 3u : ((s & 1u) ? 2u : 1u);
                g_song.strum_a[s] = (s == 0u || s == 8u || (s % 5u == 0u)) ? g_song.strum_b[s] : 0u;
            } else {
                g_song.strum_b[s] = 0u; g_song.strum_a[s] = 0u;
            }
        }
        g_song.strum_a[0] = 3u; g_song.strum_b[0] = 3u;
    } else if (g_song.gen_mode == GEN_DRIFT) {
        for (s = 1u; s < 16u; s++) { g_song.strum_a[s] = 0u; g_song.strum_b[s] = (s == 8u) ? 2u : 0u; }
        g_song.strum_a[0] = 3u; g_song.strum_b[0] = 3u;
    }

    /* Compose BOTH a 4-bar Verse A melody and a distinct 4-bar Wall/Chorus B melody! */
    compose_4bar_melody(g_song.lead_a, style, g_song.gen_mode, 0);
    compose_4bar_melody(g_song.lead_b, style, g_song.gen_mode, 1);

    g_song.preset_song = 255u;
    {
        const gaze_chord_t *ch = &GAZE_PROGS[g_song.cur_prog_id].c[0];
        uint32_t r_pc = ((uint32_t)root_key + (uint32_t)ch->root_off) % 12u;
        g_song.active_chord_root = (uint8_t)r_pc;
        format_chord_name(g_song.active_chord_name, r_pc, ch->tag);
    }
}

/* Load one of the 8 handcrafted Preset Shoegaze Songs (0..7) with rich 4-bar Verse & Wall melodies! */
static void song_apply_preset_song(uint8_t idx)
{
    uint32_t b, s;
    const gaze_preset_song_t *ps = &GAZE_PRESET_SONGS[idx % GAZE_NSONGS];
    g_song.preset_song = (uint8_t)(idx % GAZE_NSONGS);
    g_custom_prog_on = 0u;
    g_user_seq_mode = 0u;
    g_song.prog_verse = ps->prog_verse;
    g_song.prog_wall = ps->prog_wall;
    g_song.prog_bridge = ps->prog_bridge;
    g_song.pick_mode = ps->pick_mode;
    g_song.chord_bars = ps->chord_bars ? ps->chord_bars : 1u;
    /* Curated form variety across the 12 preset songs (some hypnotic holds, some reprise, some 2-chord vamp) */
    {
        static const uint8_t PS_FORM[12] = {
            FORM_CLASSIC,   FORM_REPRISE,   FORM_HYPNOTIC, FORM_CLASSIC,
            FORM_TWO_CHORD, FORM_HYPNOTIC,  FORM_REPRISE,  FORM_CLASSIC,
            FORM_HYPNOTIC,  FORM_TWO_CHORD, FORM_REPRISE,  FORM_CLASSIC
        };
        static const uint8_t PS_BREATH[12] = {
            BREATH_DRIVING,  BREATH_AIRY,     BREATH_FLOATING, BREATH_DRIVING,
            BREATH_AIRY,     BREATH_FLOATING, BREATH_DRIVING,  BREATH_AIRY,
            BREATH_FLOATING, BREATH_AIRY,     BREATH_DRIVING,  BREATH_FLOATING
        };
        g_song.form_style = PS_FORM[idx % 12u];
        g_song.breath_mode = PS_BREATH[idx % 12u];
        g_song.prev_chord_idx = 255u;
        if (g_song.form_style == FORM_HYPNOTIC) g_song.chord_bars = 2u;
        g_song.form_tpl = song_pick_form(GAZE_PRESETS[ps->preset_idx % GAZE_NPRESETS].style, g_song.form_style, idx * 7u + 3u);
    }
    g_song.cur_prog_id = ps->prog_verse;
    g_song.cycle = 0u;
    g_song.arp_idx = 0u;
    g_song.rng_state = ((uint32_t)(idx + 1u) * 2654435761u) ^ 19911104u;
    g_song.turing_reg = 43690u;

    for (s = 0u; s < 16u; s++) {
        g_song.strum_b[s] = ps->strum[s];
        /* Verse strum breathes slightly more than the full Wall chorus */
        g_song.strum_a[s] = (s == 0u || s == 6u || s == 8u || s == 10u || s == 14u) ? ps->strum[s] : 0u;
        if (!g_song.strum_a[0]) g_song.strum_a[0] = 3u;
        g_song.bass_mask[s]  = ps->bass[s];
        g_song.drum_kick[s]  = ps->kick[s];
        g_song.drum_snare[s] = ps->snare[s];
        g_song.drum_hat[s]   = ps->hat[s];
    }

    /* Expand the song's signature hook into a living 4-bar Call-Answer-Lift-Cadence Verse A
     * and a soaring octave-lifted 4-bar Wall/Chorus B phrase! */
    for (b = 0u; b < 4u; b++) {
        for (s = 0u; s < 16u; s++) {
            int8_t v = ps->lead[s];
            int8_t va = v, vb = v;
            if (b == 1u) {
                /* Bar 2 Answer: warm gentle resolution shift */
                if (v >= 0 && v < 4) va = (int8_t)((v + 2) % 3 + 1);
                if (s >= 12u) va = LEAD_REST; /* breath before Bar 3 */
            } else if (b == 2u) {
                /* Bar 3 Lift: reach toward top extension */
                if (v >= 0 && v < 4) { va = (v < 3) ? (int8_t)(v + 1) : 3; vb = (int8_t)(va + 4); }
            } else if (b == 3u) {
                /* Bar 4 Cadence: resolve gently and leave space before next bar 1 */
                if (s >= 8u) { va = LEAD_REST; vb = (s >= 12u) ? LEAD_REST : v; }
                else if (v >= 0 && v < 4) { va = 1; vb = 2; }
            }
            /* Wall B lifts opening downbeat and bar 2 answer for big chorus emotion */
            if (b == 0u && s <= 4u && vb >= 0 && vb < 4) vb = (int8_t)(vb + 4);
            if (b == 1u && vb >= 0 && vb < 4) vb = (int8_t)((vb + 1) % 3 + 1);
            g_song.lead_a[b][s] = va;
            g_song.lead_b[b][s] = vb;
        }
    }

    {
        const gaze_chord_t *ch = &GAZE_PROGS[g_song.cur_prog_id].c[0];
        uint32_t r_pc = ((uint32_t)g_patch.root_key + (uint32_t)ch->root_off) % 12u;
        g_song.active_chord_root = (uint8_t)r_pc;
        format_chord_name(g_song.active_chord_name, r_pc, ch->tag);
    }
}

/* Tessera-inspired EVOLVE: gently evolves 1 melodic nuance every 4 bars */
static void song_evolve_step(void)
{
    uint32_t r = song_rand();
    uint32_t b = (r >> 5) & 3u;
    uint32_t idx = (r >> 1) & 15u;
    if (g_song.gen_mode == GEN_TURING)
        g_song.turing_reg ^= (uint16_t)(1u << idx);
    if (idx > 0u && idx < 12u) {
        int8_t cur = g_song.lead_a[b][idx];
        if (cur >= 0 && cur < 4)
            g_song.lead_a[b][idx] = (int8_t)((cur % 3) + 1);
        else if (cur == LEAD_REST && (r & 3u) == 0u)
            g_song.lead_a[b][idx] = (int8_t)(1 + (r % 3u));
    }
}

/* Evolve song into a fresh musical movement when a 24-bar cycle completes (EVOLVE: ON) */
static void song_evolve_cycle(void)
{
    uint32_t r = song_rand();
    uint32_t b, s;
    int has_user_lead = 0;

    if (g_user_seq_mode || g_custom_prog_on) return;

    /* Preserve any user live-recorded melody notes (>= 24) */
    for (b = 0u; b < 4u; b++)
        for (s = 0u; s < 16u; s++)
            if (g_song.lead_a[b][s] >= 24 || g_song.lead_b[b][s] >= 24) has_user_lead = 1;

    /* 1) Immediate harmonic development right from Bar 0 of the new cycle! */
    if ((r % 3u) == 0u && g_patch.style != STYLE_AMBIENT) {
        /* Sunlit Major movement lift */
        uint32_t maj = 16u + (r & 3u);
        if (maj == g_song.prog_verse) maj = 16u + ((maj + 1u) & 3u);
        g_song.prog_verse  = (uint8_t)maj;
        g_song.prog_wall   = (uint8_t)(16u + ((maj + 1u + ((r >> 2) & 1u)) & 3u));
        g_song.prog_bridge = (uint8_t)((g_song.prog_bridge + 3u) % GAZE_NPROGS);
    } else {
        g_song.prog_verse  = (uint8_t)((g_song.prog_verse + 1u + (r % 4u)) % GAZE_NPROGS);
        g_song.prog_wall   = (uint8_t)((g_song.prog_verse + 2u + ((r >> 3) % 5u)) % GAZE_NPROGS);
        g_song.prog_bridge = (uint8_t)((g_song.prog_wall  + 3u + ((r >> 6) % 4u)) % GAZE_NPROGS);
    }
    g_song.cur_prog_id = g_song.prog_verse;

    /* 2) Develop guitar texture, harmonic pacing & breathing space across movements */
    g_song.pick_mode   = (uint8_t)((g_song.pick_mode + 1u + (r & 1u)) & 3u);
    g_song.form_style  = (uint8_t)((g_song.form_style + 1u + ((r >> 2) & 1u)) & 3u);
    g_song.breath_mode = (uint8_t)((g_song.breath_mode + 1u) % 3u);
    g_song.chord_bars  = (g_song.form_style == FORM_HYPNOTIC || ((r >> 6) & 3u) == 0u) ? 2u : 1u;
    g_song.form_tpl    = song_pick_form(g_patch.style, g_song.form_style, r >> 9);

    /* 3) Compose fresh counter-lead melodies for BOTH Verse A and Wall B (unless user recorded lead) */
    if (!has_user_lead) {
        compose_4bar_melody(g_song.lead_a, g_patch.style, g_song.gen_mode, 0);
        compose_4bar_melody(g_song.lead_b, g_patch.style, g_song.gen_mode, 1);
    }

    /* 4) Evolve guitar strum & drum accent pocket so the new movement feels alive immediately */
    for (s = 2u; s < 16u; s += 2u) {
        if (((r >> (s >> 1)) & 1u) != 0u)
            g_song.strum_a[s] = g_song.strum_a[s] ? 0u : ((s == 8u) ? 3u : 1u);
    }
    g_song.drum_kick[6]  = (r & 1u) ? 92u : 0u;
    g_song.drum_kick[10] = (r & 2u) ? 98u : 0u;
    g_song.drum_kick[14] = (r & 4u) ? 84u : 0u;
    g_song.prev_chord_idx = 255u;
}

static void song_start(void)
{
    if (!g_user_seq_mode) {
        if (g_song.preset_song < GAZE_NSONGS)
            song_apply_preset_song(g_song.preset_song);
        else
            song_compose(g_patch.style, g_patch.seed, g_patch.root_key);
    }
    g_song.bar = 0;
    g_song.step = 15;
    g_song.bar_steps = 16u;
    g_song.bar_step_pos = 15u;
    g_song.bpm_drift = 0;
    g_song.pick_var = 255u;
    g_song.chord_hold_cnt = 0u;
    g_song.form_part = 0u;
    g_song.part_bar = 255u;   /* the first downbeat lands on bar 0 of the intro */
    g_song.fill_kind = FK_NONE;
    g_song.sec_prog = 0u;
    song_enter_part();
    g_rand_fuzz_off = 0;
    g_rand_cab_off = 0;
    g_rand_trem_dp_off = 0;
    g_rand_trem_rt_off = 0;
    g_rand_rev_off = 0;
    g_rand_cho_off = 0;
    g_rand_dly_off = 0;
    g_rand_hall_off = 0;
    g_rand_shim_off = 0;
    g_rand_wow_off = 0;
    g_song.section = SEC_INTRO;
    g_user_seq_pos = 0u;
    g_user_seq_last_note = 0u;
    g_seq_chain_pos = 0u;
    g_seq_queued = 255u;
    if (g_user_seq_mode && g_seq_play_mode == SEQ_MODE_CHAIN && g_seq_chain_len > 0u) {
        gaze_seq_apply_slot_now(g_seq_chain[0]);
    } else if (g_user_seq_mode && g_seq_play_mode == SEQ_MODE_SECTIONS && g_seq_sec_map[SEC_INTRO] < GAZE_NSEQ_SLOTS) {
        if (g_seq_slots[g_seq_sec_map[SEC_INTRO]].len > 0u)
            gaze_seq_apply_slot_now(g_seq_sec_map[SEC_INTRO]);
    }
    g_song.samp_acc = 999999u;
    g_song.playing = 1u;
}

static void song_stop(void)
{
    g_song.playing = 0u;
    g_song.bpm_drift = 0;
    g_song.bar_steps = 16u;
    g_song.bar_step_pos = 0u;
    g_song.pick_var = 255u;
    g_song.chord_hold_cnt = 0u;
    g_section_fuzz_boost = 0;
    g_section_wash_boost = 0;
    g_section_cab_boost  = 0;
    g_section_wall_scale = 100;
    g_rand_fuzz_off      = 0;
    g_rand_cab_off       = 0;
    g_rand_trem_dp_off   = 0;
    g_rand_trem_rt_off   = 0;
    g_rand_rev_off       = 0;
    g_rand_cho_off       = 0;
    g_rand_dly_off       = 0;
    g_rand_hall_off      = 0;
    g_rand_shim_off      = 0;
    g_rand_wow_off       = 0;
    g_lead.harm_lvl_tgt  = 0u;
    gaze_release_song_voices();
}

static void song_mutate(void)
{
    uint32_t r = song_rand();
    uint8_t ns = (uint8_t)(((g_patch.seed + 13u + (r & 15u)) % 99u) + 1u);
    /* Pick a different shoegaze style world (0..7) so Generate New Song explores every style! */
    uint8_t next_style = (uint8_t)((g_patch.style + 1u + ((r >> 4) % 7u)) % 8u);
    g_patch = GAZE_PRESETS[next_style];
    g_patch.seed = ns;
    g_song.preset_song = 255u;
    /* Vary key, lead instrument, register & percussion character for rich generative variety */
    static const uint8_t KEYS[8] = {4, 2, 7, 9, 5, 0, 11, 6};
    g_patch.root_key = KEYS[(ns + next_style) & 7u];
    /* Feature all 8 human shoegaze vocal leads across generated songs */
    static const uint8_t GEN_VOICES[8] = {
        LEAD_VOX, LEAD_FLUTE, LEAD_EBOW, LEAD_BELL,
        LEAD_REED, LEAD_CELLO, LEAD_FUZZG, LEAD_GLIDE
    };
    g_patch.lead_voice = GEN_VOICES[(ns + next_style + ((r >> 10) & 7u)) & 7u];
    g_patch.lead_oct = (g_patch.lead_voice == LEAD_CELLO) ? 0u
                     : (g_patch.lead_voice == LEAD_BELL) ? 2u
                     : (uint8_t)(1u + ((r >> 8) & 1u)); /* Mid (0) or High (+1) vocal register */
    if (g_patch.lead < 78u) g_patch.lead = 78u;
    if (g_patch.chorus < 64u) g_patch.chorus = 64u;
    g_patch.drum_kit = (uint8_t)((r >> 12) % DKIT_NMODES);
    /* A drummer who suits the style (AUTO keeps the style's own beat) */
    {
        static const uint8_t STYLE_GRV[8][4] = {
            {GRV_LOOP,    GRV_LOOP,    GRV_DRIVE,   GRV_BAGGY},   /* LOVELORN */
            {GRV_BAGGY,   GRV_BAGGY,   GRV_LOOP,    GRV_MOTORIK}, /* SWOON-DUB */
            {GRV_HALF,    GRV_BALLAD,  GRV_AUTO,    GRV_TOMS},    /* SOULHAZE */
            {GRV_DRIVE,   GRV_MOTORIK, GRV_AUTO,    GRV_DRIVE},   /* ELSEWHERE */
            {GRV_HALF,    GRV_BALLAD,  GRV_TOMS,    GRV_AUTO},    /* SOMEWHEN */
            {GRV_BLAST,   GRV_BLAST,   GRV_DRIVE,   GRV_AUTO},    /* BLACKGAZE */
            {GRV_BALLAD,  GRV_AUTO,    GRV_TOMS,    GRV_HALF},    /* AMBIENT */
            {GRV_DRIVE,   GRV_MOTORIK, GRV_LOOP,    GRV_AUTO}     /* NEOGAZE */
        };
        g_patch.drum_groove = STYLE_GRV[next_style & 7u][(r >> 20) & 3u];
        /* the loop mostly comes off the muffled tape-loop kit, as it did in 1991 */
        if (g_patch.drum_groove == GRV_LOOP && ((r >> 25) & 3u) != 0u) g_patch.drum_kit = DKIT_TAPE;
        g_patch.drum_fill = ((r >> 22) & 7u) == 0u ? FILL_FOUR : FILL_PHRASE;
    }
    g_song.gen_mode = (uint8_t)((g_song.gen_mode + 1u + ((r >> 16) % (GEN_NMODES - 1u))) % GEN_NMODES);
    song_compose(g_patch.style, g_patch.seed, g_patch.root_key);
}

/* Place pitch class pc (0..11) at or above floor_note while preserving exact pitch class (note % 12 == pc) */
static inline uint32_t pitch_above(uint32_t floor_note, uint32_t pc)
{
    return floor_note + (((pc % 12u) + 12u - (floor_note % 12u)) % 12u);
}

/* Trigger a guitar-strummed or arpeggiated shoegaze chord in true open-tuned register (E3..E5)! */
static void song_strum_chord(const gaze_chord_t *ch, uint32_t root_key, uint8_t strum_type, uint8_t section, uint8_t density, uint8_t st)
{
    uint32_t airy_reg = (g_patch.style == STYLE_AMBIENT || g_patch.style == STYLE_SOUVLAKI) ? 1u : 0u;
    uint32_t r_pc = (root_key + (uint32_t)ch->root_off) % 12u;
    uint32_t gtr_floor = (g_patch.guitar_model == GTR_BARITONE) ? 41u : (airy_reg ? 49u : 46u);
    uint32_t base_note = pitch_above(gtr_floor, r_pc);
    uint32_t quiet_song = (g_patch.style == STYLE_AMBIENT || g_patch.style == STYLE_SOUVLAKI || (g_patch.style == STYLE_SOMETIMES && g_patch.fuzz < 60u) || section == SEC_HAZE) ? 1u : 0u;
    uint32_t hr = song_rand();
    uint16_t stagger = quiet_song ? (uint16_t)(72u + (uint16_t)g_patch.strum * 2u + (uint16_t)(hr & 23u))
                                  : (uint16_t)(20u + (uint16_t)(g_patch.strum >> 2) + (uint16_t)(hr & 7u));
    uint32_t k, vel_base = (strum_type == 3u) ? 110u : (strum_type == 1u) ? 92u : 78u;
    vel_base = (uint32_t)((int32_t)vel_base + (int32_t)((hr >> 8) % 11u) - 5); /* subtle +-5 human strum dynamics */
    if (section == SEC_INTRO) vel_base = (vel_base * 78u) / 100u;
    if (section == SEC_WALL)  vel_base = (vel_base * 110u) / 100u;
    if (vel_base > 124u) vel_base = 124u;

    /* Gentle strum-coupled Jazzmaster arm dip that returns cleanly in tune with bass & lead */
    if (g_patch.glide >= 25u) {
        if (strum_type == 2u) g_ks_arm_tgt = (int32_t)g_patch.glide * 4;
        else                  g_ks_arm_tgt = -((int32_t)g_patch.glide * 14);
    }

    uint8_t pm = (g_song.pick_var < 4u) ? g_song.pick_var : g_song.pick_mode;
    if (quiet_song && pm == PICK_ARP_UP && section != SEC_WALL && st != 0u) {
        /* Glistening 12-string / dream-pop picking on quieter songs only */
        uint32_t idx = g_song.arp_idx & 3u;
        g_song.arp_idx = (uint8_t)((g_song.arp_idx + 1u) & 3u);
        uint32_t n = base_note + (uint32_t)ch->iv[idx];
        if (n > 86u) n -= 12u;
        g_song.active_chord_notes[idx] = (uint8_t)n;
        gaze_note_on(n, vel_base, 0u, 1u);
        /* Add a quiet high shimmer pair on off-beats */
        uint32_t idx2 = (idx + 2u) & 3u;
        uint32_t n2 = base_note + (uint32_t)ch->iv[idx2];
        if (n2 > 86u) n2 -= 12u;
        gaze_note_on(n2, (vel_base * 72u) / 100u, (uint16_t)(stagger >> 1), 1u);
    } else if (pm == PICK_POWER && section == SEC_VERSE && st != 0u) {
        /* Tight driving root-5th-octave chord pulse in Verse -> opens to full 9th wall on Chorus! */
        static const uint8_t P_IDX[3] = {0u, 1u, 3u};
        for (k = 0u; k < 3u; k++) {
            uint32_t idx = P_IDX[k];
            uint32_t n = base_note + (uint32_t)ch->iv[idx];
            if (n > 84u) n -= 12u;
            g_song.active_chord_notes[idx] = (uint8_t)n;
            gaze_note_on(n, vel_base - k * 3u, (uint16_t)(k * (stagger >> 1)), 1u);
        }
    } else {
        /* Full 4-note unified shoegaze electric chord (wider spread only on quieter PICK_DRIFT songs) */
        if (quiet_song && pm == PICK_DRIFT) stagger = (uint16_t)(stagger + 220u);
        for (k = 0u; k < 4u; k++) {
            uint32_t idx = (strum_type == 2u) ? (3u - k) : k;
            uint32_t n = base_note + (uint32_t)ch->iv[idx];
            if (section == SEC_WALL && idx == 3u && n < 78u && density > 50u) n += 12u;
            if (n > 86u) n -= 12u;
            g_song.active_chord_notes[idx] = (uint8_t)n;
            gaze_note_on(n, vel_base - k * 3u, (uint16_t)(k * stagger), 1u);
        }
    }
    g_song.active_chord_root = (uint8_t)(base_note % 12u);
    format_chord_name(g_song.active_chord_name, base_note % 12u, ch->tag);
}

/* Chord-following companion harmony for live solos & user sequences:
 * When backed by the band, sings the most consonant chord tone 3..9 st below ln;
 * when unaccompanied, cleanly zeroes harmony so live notes stay pure single-voice. */
static void song_update_lead_harmony(uint32_t ln, int with_band, uint8_t sec)
{
    if (!with_band) {
        g_lead.harm_lvl_tgt = 0u;
        return;
    }
    const gaze_chord_t *ch = song_get_chord(g_song.chord_idx);
    uint32_t base_c = 36u + (((uint32_t)g_patch.root_key + (uint32_t)ch->root_off) % 12u);
    uint32_t best_h = (ln > 45u) ? (ln - 5u) : (ln + 7u);
    int32_t  best_err = 9999;
    uint32_t ti;
    for (ti = 0u; ti < 4u; ti++) {
        int32_t cn = (int32_t)(base_c + (uint32_t)ch->iv[ti]);
        while (cn < (int32_t)ln - 10) cn += 12;
        while (cn >= (int32_t)ln - 2) cn -= 12;
        if (cn < 36) continue;
        int32_t gap = (int32_t)ln - cn; /* 3..10 semitones below */
        int32_t err = gap - 5;          /* sweet spot: 4..7 st below (3rd/4th/5th) */
        if (err < 0) err = -err;
        if (err < best_err) {
            best_err = err;
            best_h = (uint32_t)cn;
        }
    }
    g_lead.harm_target_inc = midi_to_inc(best_h);
    g_lead.harm_lvl_tgt = (sec == SEC_WALL) ? 3600u : 1800u;
}

/* Organic mean-reverting integer random walk for living shoegaze playback */
static int32_t song_drift_walk(int32_t cur, uint32_t r, int32_t step_sz, int32_t lim)
{
    int32_t d = (int32_t)(r % 3u) - 1; /* -1, 0, +1 */
    cur += d * step_sz;
    if ((r & 4u) && cur > (lim >> 1)) cur -= 1;
    else if ((r & 4u) && cur < -(lim >> 1)) cur += 1;
    if (cur > lim) cur = lim;
    if (cur < -lim) cur = -lim;
    return cur;
}

/* v0.95: a passing tone a whole or half step from prev in dir that does not rub a semitone against the
 * chord (or a chord tone itself); if both steps rub, the nearest chord tone that way */
static uint32_t song_passing_tone(uint32_t prev, int32_t dir, const gaze_chord_t *ch, uint32_t r_pc)
{
    uint32_t pcs = 0u, k, step;
    for (k = 0u; k < 4u; k++) pcs |= 1u << ((r_pc + (uint32_t)ch->iv[k]) % 12u);
    for (step = 2u; step >= 1u; step--) {
        uint32_t cand = (uint32_t)((int32_t)prev + dir * (int32_t)step), pc = cand % 12u;
        if (pcs & (1u << pc)) return cand;
        if (!(pcs & ((1u << ((pc + 1u) % 12u)) | (1u << ((pc + 11u) % 12u))))) return cand;
    }
    for (step = 1u; step <= 5u; step++) {
        uint32_t cand = (uint32_t)((int32_t)prev + dir * (int32_t)step);
        if (pcs & (1u << (cand % 12u))) return cand;
    }
    return prev;
}

/* v0.95: choose this bar's drum fill from where we are in the song form and the FILLS setting */
static uint8_t song_pick_fill(uint32_t r)
{
    uint8_t fm = g_patch.drum_fill % FILL_NMODES;
    uint8_t last = (uint8_t)(g_song.part_bar + 1u) == g_song.part_len;
    uint8_t sec = g_song.section, nxt = g_song.next_sec;
    if (fm == FILL_OFF) return FK_NONE;
    if (g_song.scene != 0u) {
        /* a scene held live loops one section: fill at the end of every 8 bars (and every 4 on EVERY 4 / BUSY) */
        if ((g_song.part_bar & 7u) == 7u) return FK_BIG;
        if (fm != FILL_PHRASE && (g_song.part_bar & 3u) == 3u) return FK_SMALL;
        return (fm == FILL_BUSY && (g_song.part_bar & 1u)) ? FK_PICKUP : FK_NONE;
    }
    if ((g_patch.drum_groove % GRV_NMODES) == GRV_LOOP) {
        /* a sampled loop doesn't fill: it gets cut. A dead stop before a wall, the loop dropping out for a beat
         * between parts, a snare build only into the last chorus; EVERY 4 / BUSY add a snare pickup */
        if (last && nxt != 255u) {
            const gaze_form_t *f = &GAZE_FORMS[g_song.form_tpl % GAZE_NFORMS];
            if (nxt == SEC_WALL && sec != SEC_WALL && (f->p[(g_song.form_part + 1u) % f->n].flags & PART_FINAL)) return FK_BUILD;
            if (nxt == SEC_WALL && sec != SEC_WALL) return FK_STOP;
            return (r & 1u) ? FK_STOP : FK_PICKUP;
        }
        if (fm != FILL_PHRASE && (g_song.part_bar & 3u) == 3u && !(g_song.part_flags & PART_OUTRO)) return FK_PICKUP;
        return FK_NONE;
    }
    if (last && nxt != 255u) {
        const gaze_form_t *f = &GAZE_FORMS[g_song.form_tpl % GAZE_NFORMS];
        uint8_t nflags = f->p[(g_song.form_part + 1u) % f->n].flags;
        if (nxt == SEC_WALL && sec != SEC_WALL) {
            /* into a wall: a snare build into the last chorus (or out of the bridge), else a big fill;
             * now and then the whole band stops dead for a beat instead */
            if ((nflags & PART_FINAL) || (g_song.part_flags & PART_BRIDGE)) return FK_BUILD;
            return ((r & 7u) == 0u) ? FK_STOP : FK_BIG;
        }
        if (nxt == SEC_WALL) return FK_SMALL;              /* wall into a bigger wall */
        if (sec == SEC_WALL) return FK_BIG;                /* out of a wall */
        return FK_SMALL;
    }
    if (g_song.part_flags & PART_OUTRO) return FK_NONE;
    /* halfway through a 16-bar wall: mark the phrase */
    if (g_song.part_len >= 16u && g_song.part_bar == 7u) return FK_SMALL;
    if (fm == FILL_FOUR && (g_song.part_bar & 3u) == 3u && sec != SEC_INTRO) return FK_SMALL;
    if (fm == FILL_BUSY) {
        if ((g_song.part_bar & 3u) == 3u) return FK_SMALL;
        if (g_song.part_bar & 1u) return FK_PICKUP;
    }
    return FK_NONE;
}

/* ---- v0.95 Drummer: 7 grooves beyond AUTO ----
 * Each groove has a verse and a wall bar (bit s = step s): kick, snare, ghost snare, hats, floor tom,
 * tambourine; ride = 1 plays the hats as a crash-ride on the wall (the shoegaze chorus wash). */
typedef struct { uint16_t k, s, g, h, t, tb; uint8_t ride; } gaze_grv_bar_t;
static const gaze_grv_bar_t GRV_BARS[GRV_NMODES][2] = {
    /* AUTO (unused: the style's own beat) */
    {{0x0101, 0x1010, 0, 0x5555, 0, 0, 0}, {0x0101, 0x1010, 0, 0x1111, 0, 0, 1}},
    /* DRIVE: kick 1, 3, 3-and; snare 2 & 4; 8th hats, ghosts on 2-and/4-and -> wall: kick on 2-and too, crash-ride, tamb on the backbeat */
    {{0x0501, 0x1010, 0x8080, 0x5555, 0, 0, 0},      {0x0541, 0x1010, 0, 0x1111, 0, 0x1010, 1}},
    /* HALF-TIME: snare on 3 -> wall: a push on 2-and, crash-ride, off-beat tambourine */
    {{0x0401, 0x0100, 0x4000, 0x1111, 0, 0, 0},      {0x0441, 0x0100, 0, 0x1111, 0, 0x4444, 1}},
    /* MOTORIK: four on the floor, 8th hats leaning on the off-beats -> wall: 16th tambourine */
    {{0x1111, 0x1010, 0, 0x5555, 0, 0, 0},           {0x1111, 0x1010, 0, 0x5555, 0, 0xFFFF, 0}},
    /* BAGGY: the shuffle: kick 1, 2-e-and... ghosts, 16th hats, off-beat tambourine */
    {{0x0481, 0x1010, 0x8204, 0xFFFF, 0, 0x4444, 0}, {0x0481, 0x1010, 0x8200, 0xFFFF, 0, 0x4444, 0}},
    /* FLOOR TOMS: a 3-3-2 floor-tom pulse, no hats -> wall: snare on 4, crash-ride, quarter tambourine */
    {{0x0101, 0, 0, 0, 0x4949, 0, 0},                {0x4141, 0x1000, 0, 0x1111, 0x4949, 0x1111, 1}},
    /* BLAST: half-time verse on the hats -> wall: kick and snare alternating 16ths under a crash-ride */
    {{0x0401, 0x0100, 0, 0x1111, 0, 0, 0},           {0x5555, 0xAAAA, 0, 0x1111, 0, 0, 1}},
    /* BALLAD: cross-stick on 3, shaker 8ths -> wall: soft backbeat, ride, shaker */
    {{0x0401, 0x0100, 0, 0, 0, 0x5555, 0},           {0x0441, 0x1010, 0, 0x1111, 0, 0x5555, 1}},
    /* LOOP '91: kick 1, 1-a, 3, 3-and; a big snare on 2 and 4 with a ghost on 4-a; no hats, a 16th tambourine
     * loop -> wall: the same loop (a sample doesn't change) with one more kick on 4-and */
    {{0x0509, 0x1010, 0x8000, 0, 0, 0xFFFF, 0},      {0x4509, 0x1010, 0x8000, 0, 0, 0xFFFF, 0}}
};

/* The groove's hits on step st (deterministic: the beat grid shows it too).
 * out: 0 kick, 1 snare, 2 hat (128+ = crash), 3 tom, 4 tom pitch, 5 tambourine */
static void song_groove_hits(uint8_t grv, uint8_t st, uint8_t sec, uint8_t pflags, uint8_t sprog, uint8_t out[6])
{
    uint32_t b = 1u << (st & 15u), k;
    const gaze_grv_bar_t *gb;
    int wall = (sec == SEC_WALL);
    for (k = 0u; k < 6u; k++) out[k] = 0u;
    grv %= GRV_NMODES;
    if (sec == SEC_HAZE) {
        if (pflags & PART_OUTRO) {
            /* outro: a heartbeat on 1 under the wash */
            if (st == 0u) out[0] = 84u;
            if (grv == GRV_TOMS && st == 8u) { out[3] = 70u; out[4] = 0u; }
            return;
        }
        /* bridge: everything half-time and quiet: kick on 1, snare on 3, the hats (or toms, or shaker) on quarters */
        if (st == 0u) out[0] = 92u;
        if (st == 10u && grv != GRV_BALLAD) out[0] = 70u;
        if (st == 8u) out[1] = (grv == GRV_BALLAD) ? 52u : 78u;
        if ((st & 3u) == 0u) {
            if (grv == GRV_TOMS) { out[3] = 72u; out[4] = 0u; }
            else if (grv == GRV_BALLAD || grv == GRV_LOOP) out[5] = 50u;
            else out[2] = 60u;
        }
        return;
    }
    if (sec == SEC_INTRO && sprog < 2u) {
        /* the drummer comes in on the cymbals (or toms, or shaker) before the beat */
        if ((st & 3u) == 0u) {
            if (grv == GRV_TOMS) { out[3] = (uint8_t)(60u + sprog * 10u); out[4] = 0u; }
            else if (grv == GRV_LOOP) out[5] = (uint8_t)((st & 3u) == 2u ? 60u + sprog * 8u : 34u + sprog * 6u);
            else if (grv == GRV_BALLAD || grv == GRV_BAGGY) out[5] = (uint8_t)(44u + sprog * 8u);
            else out[2] = (uint8_t)(54u + sprog * 8u);
        }
        return;
    }
    gb = &GRV_BARS[grv][wall ? 1 : 0];
    if (gb->k & b) out[0] = (st == 0u) ? 118u : (st == 8u) ? 108u : (grv == GRV_BLAST && wall) ? 98u
                          : (grv == GRV_LOOP) ? ((st == 3u) ? 74u : 92u) : 96u;
    if (gb->s & b) out[1] = (grv == GRV_BALLAD && !wall) ? 56u : (grv == GRV_BALLAD) ? 92u
                          : (grv == GRV_BLAST && wall) ? 90u : 114u;
    else if (gb->g & b) out[1] = 38u;
    if (gb->h & b) {
        if (gb->ride) {
            out[2] = (uint8_t)(128u + ((st == 0u) ? 70u : 40u));      /* crash-ride */
        } else if (grv == GRV_MOTORIK) {
            out[2] = ((st & 3u) == 2u) ? 92u : 66u;                     /* off-beat lean */
            if (wall) out[2] = (uint8_t)(out[2] + 10u);
        } else {
            out[2] = ((st & 3u) == 0u) ? 86u : (st & 1u) ? 50u : 70u;
        }
    }
    if (gb->t & b) {
        out[3] = (st == 0u || st == 8u) ? 96u : 82u;
        out[4] = (wall && (st == 14u || st == 6u)) ? 1u : 0u;
        if (wall) out[3] = (uint8_t)(out[3] + 8u);
    }
    if (gb->tb & b) {
        out[5] = (st == 4u || st == 12u) ? 92u : ((st & 1u) ? 40u : 58u);
        /* the loop's tambourine leans on the off-beat 8ths and rises a little in the wall */
        if (grv == GRV_LOOP) out[5] = (uint8_t)(((st & 3u) == 2u ? 82u : (st & 1u) ? 44u : 60u) + (wall ? 12u : 0u));
    }
    if (grv == GRV_LOOP && gb->s & b) out[1] = 122u;   /* one fat, thuddy, compressed snare */
}

/* Play the groove on this step, with a drummer's dynamics and a little human unevenness */
static void song_play_groove(uint8_t grv, uint8_t st, uint8_t sec, uint8_t pflags, uint8_t bar_in_4, uint8_t sprog, uint8_t dkit)
{
    uint8_t h[6];
    uint32_t sc, r = song_rand(), k;
    (void)bar_in_4;
    song_groove_hits(grv, st, sec, pflags, sprog, h);
    /* section dynamics (% of the written velocity); a sampled loop plays at one level, only faded in and out */
    if (grv == GRV_LOOP && (sec == SEC_VERSE || sec == SEC_WALL)) sc = 98u;
    else sc = (sec == SEC_WALL) ? ((pflags & PART_FINAL) ? 106u : 100u)
       : (sec == SEC_VERSE) ? ((pflags & PART_SECOND) ? 92u : 88u)
       : (sec == SEC_INTRO) ? (70u + sprog * 7u)
       : (pflags & PART_OUTRO) ? (80u - sprog * 10u) : 76u;
    for (k = 0u; k < 6u; k++) {
        uint32_t v, crash;
        if (k == 4u || !h[k]) continue;
        crash = (k == 2u && h[k] >= 128u);
        v = crash ? (h[k] & 127u) : h[k];
        v = (v * sc) / 100u;
        if (grv != GRV_LOOP) v = v + (r & 7u);  /* 0..7 louder: no two hits the same (a sample is always the same) */
        r >>= 3;
        if (v > 127u) v = 127u;
        if (v < 8u) v = 8u;
        h[k] = crash ? (uint8_t)(128u + v) : (uint8_t)v;
    }
    if (dkit == DKIT_TAMB) {
        /* the percussion-only kit: snare -> accented tambourine, hats -> brushed shaker, kick soft */
        if (h[1] > h[5]) h[5] = h[1];
        if (h[2] && h[2] < 128u && h[2] > h[5]) h[5] = (uint8_t)(h[2] * 3u / 4u);
        h[1] = 0u;
        if (h[2] < 128u) h[2] = 0u;
        h[0] = (uint8_t)(h[0] >> 1);
    }
    if (h[0]) g_drums.kick_trig = h[0];
    if (h[1]) g_drums.snare_trig = h[1];
    if (h[2]) g_drums.hat_trig = h[2];
    if (h[3]) { g_drums.tom_pitch = h[4]; g_drums.tom_trig = h[3]; }
    if (h[5]) g_drums.tamb_trig = h[5];
}

/* Fills, builds, stops and section-start crashes over whatever beat is playing */
static void song_drum_overlay(uint8_t st, uint8_t sec, uint8_t pflags, int crash_pt, uint8_t dkit)
{
    uint8_t fk = g_song.fill_kind, fv = g_song.fill_var & 3u;
    uint32_t sc = (sec == SEC_WALL) ? 100u : (sec == SEC_VERSE) ? 92u : 84u;
    uint8_t sn = 0u, tm = 0u, tp = 0u, kk = 0u, quiet = 0u;

    /* the downbeat of a new part: a crash and a solid kick (soft on the outro) */
    if (crash_pt && g_song.part_bar == 0u && ((g_patch.drum_groove % GRV_NMODES) != GRV_LOOP || sec == SEC_WALL)) {
        uint8_t cv = (sec == SEC_WALL) ? ((pflags & PART_FINAL) ? 250u : 240u) : (pflags & PART_OUTRO) ? 196u : 214u;
        if (g_drums.hat_trig < cv) g_drums.hat_trig = cv;
        if (g_drums.kick_trig < 104u) g_drums.kick_trig = (pflags & PART_OUTRO) ? 92u : 112u;
    }
    if (fk == FK_NONE) return;
    switch (fk) {
        case FK_PICKUP:
            if (st == 14u) sn = 66u;
            else if (st == 15u) sn = 88u;
            break;
        case FK_SMALL:
            if (st < 12u) break;
            quiet = 1u;
            if (fv == 0u)      { if (st == 12u) sn = 96u; else if (st == 13u) sn = 70u; else if (st == 14u) { tm = 100u; tp = 2u; } else { tm = 112u; tp = 0u; } }
            else if (fv == 1u) { tm = (uint8_t)(90u + (st - 12u) * 8u); tp = (st < 14u) ? 2u : (st == 14u) ? 1u : 0u; }
            else if (fv == 2u) { if (st == 12u) kk = 96u; else if (st == 14u) sn = 98u; else if (st == 15u) sn = 116u; }
            else               { if (st == 12u) sn = 100u; else if (st == 14u) { tm = 104u; tp = 1u; } else if (st == 15u) { tm = 116u; tp = 0u; kk = 100u; } }
            break;
        case FK_BIG:
            if (st < 8u) break;
            quiet = 1u;
            if (fv & 1u) {
                /* a 16th snare run, getting louder */
                sn = (uint8_t)(62u + (st - 8u) * 8u);
                if (st == 15u) kk = 104u;
            } else if (st < 12u) {
                if (st == 8u || st == 10u) sn = (st == 8u) ? 100u : 106u;
                if (st == 11u) sn = 70u;
            } else {
                tm = (uint8_t)(96u + (st - 12u) * 8u);
                tp = (st == 12u) ? 2u : (st == 13u) ? 2u : (st == 14u) ? 1u : 0u;
                if (st == 15u) kk = 108u;
            }
            break;
        case FK_BUILD:
            /* the snare build into the last chorus: 8ths, then 16ths, getting louder; kick on the beats */
            quiet = 1u;
            if (st < 8u) { if ((st & 1u) == 0u) sn = (uint8_t)(54u + st * 4u); }
            else sn = (uint8_t)(80u + (st - 8u) * 6u);
            if ((st & 3u) == 0u) kk = 100u;
            break;
        case FK_STOP:
            /* the band stops dead on beat 4; the snare counts it back in */
            if (st >= 12u) {
                g_drums.kick_trig = 0u; g_drums.snare_trig = 0u; g_drums.hat_trig = 0u;
                g_drums.tom_trig = 0u; g_drums.tamb_trig = 0u;
                if (st == 15u) g_drums.snare_trig = 112u;
            }
            return;
        default: break;
    }
    if (quiet) { if (g_drums.hat_trig < 128u) g_drums.hat_trig = 0u; g_drums.tamb_trig = 0u; }
    if (sn) {
        sn = (uint8_t)((sn * sc) / 100u);
        if (dkit == DKIT_TAMB) g_drums.tamb_trig = sn; else g_drums.snare_trig = sn;
    }
    if (tm) { g_drums.tom_pitch = tp; g_drums.tom_trig = (uint8_t)((tm * sc) / 100u); }
    if (kk) g_drums.kick_trig = kk;
}

/* Sample-accurate generative & preset song tick */
static void song_audio_tick(uint32_t n_frames)
{
    if (!g_song.playing) return;

    int32_t eff_bpm = (int32_t)g_patch.bpm + (g_user_seq_mode ? 0 : (int32_t)g_song.bpm_drift);
    if (eff_bpm < 55) eff_bpm = 55;
    if (eff_bpm > 175) eff_bpm = 175;
    uint32_t bpm = (uint32_t)eff_bpm;
    uint32_t base_step = 661500u / bpm;
    int32_t swing_off = (int32_t)((base_step * (uint32_t)g_patch.swing) / 420u);
    uint32_t cur_len = (g_song.step & 1u) ? (base_step - (uint32_t)swing_off) : (base_step + (uint32_t)swing_off);
    if (cur_len < 1200u) cur_len = 1200u;

    g_song.samp_acc += n_frames;
    if (g_song.samp_acc < cur_len) {
        if (g_song.beat_flash) g_song.beat_flash--;
        return;
    }
    g_song.samp_acc -= cur_len;
    if (g_song.samp_acc > cur_len) g_song.samp_acc = 0u;

    /* v0.95: every bar is 4/4 (a band doesn't slip into 7/8 by accident); the 16 steps index all tables */
    uint8_t bpos = (uint8_t)(g_song.bar_step_pos + 1u);
    if (bpos >= 16u) bpos = 0u;
    g_song.bar_step_pos = bpos;
    g_song.bar_steps = 16u;
    uint8_t st = bpos;
    g_song.step = st;
    uint8_t held_chord_bar = 0u;
    if (bpos == 0u) {
        uint8_t old_ch = g_song.chord_idx;
        uint8_t old_pr = g_song.cur_prog_id;
        uint8_t new_part = 0u;

        /* Walk the song form: next bar, next part, and round to the top (EVOLVE: a new movement) */
        if (g_song.part_bar == 255u) {
            g_song.part_bar = 0u;
            new_part = 1u;
        } else if ((uint8_t)(g_song.part_bar + 1u) >= g_song.part_len) {
            g_song.part_bar = 0u;
            g_song.form_part++;
            new_part = 1u;
            if (g_song.form_part >= GAZE_FORMS[g_song.form_tpl % GAZE_NFORMS].n) {
                g_song.form_part = 0u;
                g_song.cycle++;
                if (g_song.evolve_on)
                    song_evolve_cycle();
            }
        } else {
            g_song.part_bar++;
        }
        song_enter_part();
        g_song.bar = (uint8_t)(song_part_start_bar(g_song.form_part) + g_song.part_bar);
        g_song.sec_prog = (uint8_t)(((uint32_t)g_song.part_bar * 4u) / g_song.part_len);

        /* EVOLVE: the second verse sings the melody with one small change, like a second verse does */
        if (new_part && g_song.evolve_on && (g_song.part_flags & PART_SECOND) && song_cur_part()->sec == SEC_VERSE)
            song_evolve_step();

        if (g_song.scene == 1u)      g_song.section = SEC_VERSE;
        else if (g_song.scene == 2u) g_song.section = SEC_WALL;
        else if (g_song.scene == 3u) g_song.section = SEC_HAZE;
        else {
            uint8_t ps = song_cur_part()->sec;
            /* after the first time round, EVOLVE goes straight back into a verse */
            if (ps == SEC_INTRO && g_song.cycle > 0u && g_song.evolve_on) ps = SEC_VERSE;
            g_song.section = ps;
        }

        /* Organic per-bar micro-variation:
         * Smooth pedalboard drift (fuzz/cab/trem/rev/chorus/delay/hall/shimmer/wobble), locked on bar downbeats */
        uint32_t rv  = song_rand();
        uint32_t rv2 = song_rand();
        g_rand_fuzz_off    = song_drift_walk(g_rand_fuzz_off,    rv,       2,  8);
        g_rand_cab_off     = song_drift_walk(g_rand_cab_off,     rv >> 3,  2,  6);
        g_rand_trem_dp_off = song_drift_walk(g_rand_trem_dp_off, rv >> 6,  3, 10);
        g_rand_trem_rt_off = song_drift_walk(g_rand_trem_rt_off, rv >> 9,  2,  8);
        g_rand_rev_off     = song_drift_walk(g_rand_rev_off,     rv2,      3,  9);
        g_rand_cho_off     = song_drift_walk(g_rand_cho_off,     rv2 >> 3, 2,  8);
        g_rand_dly_off     = song_drift_walk(g_rand_dly_off,     rv2 >> 6, 2,  8);
        g_rand_hall_off    = song_drift_walk(g_rand_hall_off,    rv2 >> 9, 2,  7);
        g_rand_shim_off    = song_drift_walk(g_rand_shim_off,    rv2 >> 12,2,  8);
        g_rand_wow_off     = song_drift_walk(g_rand_wow_off,     rv2 >> 15,2,  6);

        /* A guitarist keeps one way of playing for a whole part: the second verse may change it */
        if (new_part) {
            if (g_song.section == SEC_VERSE && (g_song.part_flags & PART_SECOND) && ((rv2 >> 18) & 3u) == 0u)
                g_song.pick_var = (uint8_t)((g_song.pick_mode + 1u + ((rv2 >> 23) % 3u)) & 3u);
            else
                g_song.pick_var = 255u;
        }

        if (!g_user_seq_mode) {
            /* a live band breathes a beat or two either way, and pushes a little in the walls */
            g_song.bpm_drift = (int8_t)song_drift_walk(g_song.bpm_drift, rv >> 12, 1, 2);
            if (g_song.section == SEC_WALL && g_song.bpm_drift < 1) g_song.bpm_drift = 1;
            /* a sampled loop is locked to the clock: the band plays to it */
            if ((g_patch.drum_groove % GRV_NMODES) == GRV_LOOP) g_song.bpm_drift = 0;
        } else {
            /* Keep tempo strictly locked when accompanying a user sequence */
            g_song.bpm_drift = 0;
        }

        if (g_custom_prog_on) {
            /* User's custom 4-bar chord loop: hold each chord for 2 bars */
            g_song.chord_idx = (uint8_t)((g_song.part_bar >> 1) & 3u);
            g_song.cur_prog_id = g_song.prog_verse;
        } else {
            uint8_t fs = g_song.form_style;
            uint8_t cb = 1u;
            if (fs == FORM_HYPNOTIC) {
                /* Longer passages on same chords: 4-bar drone in Intro/Haze, 2-bar holds in Verse & Wall */
                cb = (g_song.section == SEC_INTRO || g_song.section == SEC_HAZE) ? 4u : 2u;
            } else if (g_song.chord_bars == 2u && g_song.section != SEC_WALL) {
                cb = 2u;
            }
            /* chords change on the phrase grid: 1, 2 or 4 bars each, always starting a part on chord 1 */
            uint8_t cmask = (fs == FORM_TWO_CHORD && g_song.section != SEC_WALL) ? 1u : 3u;
            g_song.chord_idx = (uint8_t)((g_song.part_bar / cb) & cmask);

            if (fs == FORM_REPRISE) {
                /* Return to main progression across Intro/Verse/Wall; the bridge departs, then home */
                g_song.cur_prog_id = (g_song.section == SEC_HAZE && !(g_song.part_flags & PART_OUTRO))
                                   ? g_song.prog_bridge : g_song.prog_verse;
            } else {
                /* Classic: the walls shift a little on odd movements */
                uint8_t wall_p = (fs == FORM_CLASSIC && (g_song.cycle & 1u))
                               ? (uint8_t)((g_song.prog_wall + 2u) % GAZE_NPROGS)
                               : g_song.prog_wall;
                if (g_song.section == SEC_WALL)
                    g_song.cur_prog_id = wall_p;
                else if (g_song.section == SEC_HAZE)
                    g_song.cur_prog_id = (fs == FORM_TWO_CHORD || (g_song.part_flags & PART_OUTRO)) ? g_song.prog_verse : g_song.prog_bridge;
                else
                    g_song.cur_prog_id = g_song.prog_verse;
            }
        }
        if (g_song.prev_chord_idx != 255u && g_song.chord_idx == old_ch && g_song.cur_prog_id == old_pr) {
            held_chord_bar = 1u;
            if (g_song.chord_hold_cnt < 8u) g_song.chord_hold_cnt++;
        } else {
            g_song.chord_hold_cnt = 1u;
        }
        g_song.prev_chord_idx = g_song.chord_idx;

        /* This bar's drum fill */
        g_song.fill_kind = song_pick_fill((rv >> 24) & 255u);
        g_song.fill_var = (uint8_t)((rv2 >> 26) & 3u);
    }

    if ((st & 3u) == 0u) g_song.beat_flash = 14u;

    /* User Sequence Composer Playback: Single Slot (with Live Queue), Song Chain, or 4-Section Map! */
    if (g_user_seq_mode) {
        /* In 4-Section Map mode, switch to the section's mapped slot on section boundary (bar downbeat) */
        if (g_seq_play_mode == SEQ_MODE_SECTIONS && st == 0u) {
            uint8_t ms = g_seq_sec_map[g_song.section & 3u];
            if (ms < GAZE_NSEQ_SLOTS && ms != g_seq_slot_idx && g_seq_slots[ms].len > 0u) {
                gaze_seq_apply_slot_now(ms);
            }
        }
        /* 2x longer sequence notes synced to the 2-bar chord grid: quarter notes at 1x, half notes at 1/2x */
        uint8_t step_mask = g_seq_rate_div ? 7u : 3u;
        if ((st & step_mask) == 0u && g_rec_len > 0u) {
            uint8_t pos = g_user_seq_pos % g_rec_len;
            uint32_t b = (pos >> 3) & 3u;
            uint32_t s = (pos & 7u) << 1;
            int8_t cell = g_song.lead_a[b][s];
            if (cell == LEAD_HOLD) {
                /* Tie / Sustain: keep previous note sounding smoothly! */
            } else if (cell >= 24) {
                if (!g_seq_backing && g_user_seq_last_note) {
                    gaze_note_off(g_user_seq_last_note, 1u);
                    g_user_seq_last_note = 0u;
                }
                uint32_t ln = (uint32_t)cell;
                if (!g_seq_backing) {
                    gaze_note_on(ln, 112u, 0u, 1u);
                    g_user_seq_last_note = (uint8_t)ln;
                }
                g_lead.note = (uint8_t)ln;
                g_lead.target_inc = midi_to_inc(ln);
                song_update_lead_harmony(ln, g_seq_backing, g_song.section);
                g_lead.vel = (g_song.section == SEC_WALL) ? 118u : 106u;
                g_lead.gate = 1u;
                g_lead.trig = 1u;
            } else {
                if (!g_seq_backing && g_user_seq_last_note) {
                    gaze_note_off(g_user_seq_last_note, 1u);
                    g_user_seq_last_note = 0u;
                }
                g_lead.gate = 0u;
            }
            /* Advance cursor; at end of slot, handle Live Queue or Song Chain advancement! */
            if (pos + 1u >= g_rec_len) {
                if (g_seq_play_mode == SEQ_MODE_CHAIN && g_seq_chain_len > 0u) {
                    g_seq_chain_pos = (uint8_t)((g_seq_chain_pos + 1u) % g_seq_chain_len);
                    uint8_t nxt = g_seq_chain[g_seq_chain_pos] & 7u;
                    if (g_seq_slots[nxt].len > 0u) gaze_seq_apply_slot_now(nxt);
                    else g_user_seq_pos = 0u;
                } else if (g_seq_play_mode == SEQ_MODE_SLOT && g_seq_queued < GAZE_NSEQ_SLOTS) {
                    uint8_t nxt = g_seq_queued;
                    g_seq_queued = 255u;
                    gaze_seq_apply_slot_now(nxt);
                } else {
                    g_user_seq_pos = 0u;
                }
            } else {
                g_user_seq_pos = (uint8_t)(pos + 1u);
            }
        }
        /* Solo mode returns immediately; +Backing Band continues below for chords/bass/drums! */
        if (!g_seq_backing) return;
    }

    /* Real dynamic section contrast:
     * INTRO swells filter open bar by bar (0->3) -> VERSE settles into pocket ->
     * WALL explodes brighter & fuzzier -> HAZE floats in dream wash! */
    uint8_t sec = g_song.section;
    uint8_t bar_in_4 = g_song.part_bar & 3u;
    uint8_t sprog = g_song.sec_prog;         /* 0..3 through the current part */
    uint8_t pflags = (g_song.scene == 0u) ? g_song.part_flags : 0u;
    uint8_t bm_mode = g_song.breath_mode;
    /* the last bar before a wall: the band takes a breath */
    int pre_wall = (g_song.scene == 0u && g_song.next_sec == SEC_WALL && sec != SEC_WALL
                    && (uint8_t)(g_song.part_bar + 1u) == g_song.part_len);
    switch (sec) {
        case SEC_INTRO:
            g_section_fuzz_boost = -22 + (int32_t)sprog * 5;
            g_section_cab_boost  = -18 + (int32_t)sprog * 6;
            g_section_wash_boost =  12;
            g_section_wall_scale =  76 + (int32_t)sprog * 6;
            break;
        case SEC_VERSE:
            g_section_fuzz_boost =  -2;
            g_section_cab_boost  =   0;
            g_section_wash_boost =   0;
            g_section_wall_scale =  94;
            break;
        case SEC_WALL:
            /* the last chorus is the biggest wall of the song */
            g_section_fuzz_boost = (pflags & PART_FINAL) ? 22 : 16;
            g_section_cab_boost  = (pflags & PART_FINAL) ? 16 : 12;
            g_section_wash_boost = (pflags & PART_FINAL) ? 16 : 12;
            g_section_wall_scale = (pflags & PART_FINAL) ? 112 : 108;
            break;
        default: /* SEC_HAZE: the bridge, or the outro dissolving into wash */
            g_section_fuzz_boost = -14;
            g_section_cab_boost  = (pflags & PART_OUTRO) ? -8 - (int32_t)sprog * 4 : -8;
            g_section_wash_boost = (pflags & PART_OUTRO) ? 20 + (int32_t)sprog * 4 : 20;
            g_section_wall_scale = (pflags & PART_OUTRO) ? 86 - (int32_t)sprog * 5 : 86;
            break;
    }

    const gaze_chord_t *ch = song_get_chord(g_song.chord_idx);
    uint8_t dens = g_patch.density;
    uint32_t r_pc = ((uint32_t)g_patch.root_key + (uint32_t)ch->root_off) % 12u;

    /* 1) Guitar / Glide Wall Strumming OR Live Arpeggiator / Blackgaze Tremolo Picking */
    if (g_patch.arp_mode != ARP_OFF) {
        uint8_t am = g_patch.arp_mode % ARP_NMODES;
        uint32_t base_note = pitch_above(49u, r_pc);
        if (st == 0u) {
            /* Anchor bar downbeat with full chord name + root/5th foundation */
            g_song.active_chord_root = (uint8_t)(base_note % 12u);
            format_chord_name(g_song.active_chord_name, base_note % 12u, ch->tag);
        }
        if (am == ARP_TREMOLO) {
            /* Driving 16th-note shoegaze/blackgaze tremolo picking across chord voicings */
            if (st == 0u || st == 8u) {
                song_strum_chord(ch, g_patch.root_key, 3u, sec, dens, st);
            } else if ((st & 1u) == 0u || sec == SEC_WALL) {
                uint32_t idx = (st & 2u) ? 3u : 1u;
                uint32_t n = base_note + (uint32_t)ch->iv[idx];
                if (sec == SEC_WALL && n < 76u) n += 12u;
                if (n > 86u) n -= 12u;
                gaze_note_on(n, (sec == SEC_WALL) ? 98u : 82u, 0u, 1u);
            }
        } else if ((st & 1u) == 0u || sec == SEC_WALL) {
            /* ARP_UP / ARP_DOWN / ARP_DRIFT melodic shoegaze guitar arpeggio */
            uint32_t idx;
            if (am == ARP_UP)        idx = (g_song.arp_idx++) & 3u;
            else if (am == ARP_DOWN) idx = (3u - ((g_song.arp_idx++) & 3u)) & 3u;
            else                     idx = ((g_song.arp_idx += 1u) ^ (g_song.bar + st)) & 3u;
            uint32_t n = base_note + (uint32_t)ch->iv[idx];
            if (am == ARP_DRIFT && (st & 4u) && n < 74u) n += 12u;
            if (n > 86u) n -= 12u;
            g_song.active_chord_notes[idx] = (uint8_t)n;
            gaze_note_on(n, (st == 0u) ? 108u : 90u, 0u, 1u);
        }
    } else {
        uint8_t sm = (sec == SEC_WALL) ? g_song.strum_b[st] : g_song.strum_a[st];
        if (sm) {
            int do_strum = 0;
            if (st == 0u) do_strum = 1;
            else if (sec == SEC_INTRO && sprog >= 2u && st == 8u) do_strum = 1;
            else if (sec == SEC_HAZE && st == 8u && dens > 55u) do_strum = 1;
            else if (sec == SEC_VERSE || sec == SEC_WALL) {
                if (sm == 3u) do_strum = 1;
                else if (sm == 1u && dens >= 35u) do_strum = 1;
                else if (sm == 2u && dens >= 58u) do_strum = 1;
            }
            /* Breathing modes: let chord blooms ring out without choking the tail! */
            if (bm_mode == BREATH_FLOATING) {
                /* On held-chord bars in Intro/Haze/Verse, let the previous bar's chord keep ringing! */
                if (sec != SEC_WALL && held_chord_bar && st == 0u) do_strum = 0;
                /* In Intro & Haze, only strum beat 1 so reverb/hall wash floats freely */
                if ((sec == SEC_INTRO || sec == SEC_HAZE) && st > 0u) do_strum = 0;
                /* In Verse, let beats 3-4 breathe open */
                if (sec == SEC_VERSE && st >= 10u) do_strum = 0;
            } else if (bm_mode == BREATH_AIRY) {
                /* In Intro & Haze, single unhurried downbeat strum */
                if ((sec == SEC_INTRO || sec == SEC_HAZE) && st > 0u) do_strum = 0;
                /* In Verse, leave beat 4 open so the reverb blooms before the next chord */
                if (sec == SEC_VERSE && st >= 12u) do_strum = 0;
            }
            if (do_strum) song_strum_chord(ch, g_patch.root_key, sm, sec, dens, st);
        }
    }

    /* 2) Motorik / Baggy Bass with Bar-4 Passing-Note Turnaround! */
    uint8_t bm = g_song.bass_mask[st];
    int bass_rest = (bm_mode == BREATH_FLOATING && (sec == SEC_HAZE || (sec == SEC_INTRO && sprog < 2u)))
                 || (bm_mode == BREATH_AIRY && sec == SEC_HAZE && bar_in_4 < 2u)
                 || (bm_mode == BREATH_FLOATING && pre_wall && st >= 8u)       /* pre-Wall breath */
                 || (g_song.fill_kind == FK_STOP && st >= 12u)                 /* the band stops with the drums */
                 || ((pflags & PART_OUTRO) && (uint8_t)(g_song.part_bar + 2u) >= g_song.part_len && st > 0u);
    if (!bass_rest && bm && (sec != SEC_INTRO || (sprog >= 2u && (st == 0u || st == 8u))) && (sec != SEC_HAZE || st == 0u)) {
        if (st == 0u || dens >= 30u) {
            uint32_t bn = pitch_above(38u, r_pc); /* D2..C#3, exact chord root pitch class */
            if (bm == 2u) bn += 12u;
            else if (bm == 3u) bn += 7u;
            /* Musical passing-note walk on Bar 4 steps 14-15 leading into next Bar 1! */
            if (bar_in_4 == 3u && st >= 14u && g_song.part_len >= 4u) bn += 2u;
            g_bass.note = (uint8_t)bn;
            g_bass.inc = midi_to_inc(bn);
            g_bass.vel = (st == 0u) ? 112u : 90u;
            g_bass.gate = 1u;
            g_bass.trig = 1u;
        }
    } else if (st == 15u || bass_rest) {
        g_bass.gate = 0u;
    }

    /* 3) 8-Bar Stretched Phrased Counter-Lead Melody (2x longer notes synced to 2-bar chord holds!) */
    uint8_t p_bar = (uint8_t)((g_song.part_bar >> 1) & 3u);
    uint8_t p_st  = (uint8_t)(((g_song.part_bar & 1u) << 3) | (st >> 1));
    int inst_only = (sec == SEC_INTRO || sec == SEC_HAZE);
    int pre_wall_breath = (pre_wall && st >= 8u);
    int lead_rest = inst_only || pre_wall_breath
                 || (bm_mode == BREATH_FLOATING && ((sec == SEC_VERSE && g_song.part_bar < 2u && !(pflags & PART_SECOND))
                                                    || (sec != SEC_WALL && p_bar >= 2u)));
    /* Drive vocal formant openness from active section (closed oo/oh in Verse, open ah/oh in Chorus/Wall) */
    g_lead.vowel_tgt = (sec == SEC_WALL) ? ((p_bar == 3u) ? 1u : 2u)
                     : (p_bar >= 2u) ? 1u : 0u;
    if (g_live_lead_mode || g_user_seq_mode) {
        /* Player performs live or user sequence drives g_lead over the backing band */
    } else {
        int8_t cell = ((st & 1u) == 0u)
                    ? ((sec == SEC_WALL) ? g_song.lead_b[p_bar][p_st] : g_song.lead_a[p_bar][p_st])
                    : (g_lead.gate ? LEAD_HOLD : LEAD_REST);
        if (cell >= 24) {
            /* User live-recorded melody note (exact MIDI note 24..108 — never muted by breath rests!) */
            uint32_t ln = (uint32_t)cell;
            g_lead.note = (uint8_t)ln;
            g_lead.target_inc = midi_to_inc(ln);
            song_update_lead_harmony(ln, 1, sec);
            g_lead.vel = (sec == SEC_WALL) ? 118u : 104u;
            g_lead.gate = 1u;
            g_lead.trig = 1u;
        } else if (g_rec_armed) {
            /* While REC is armed, mute the old auto-generated melody so you only hear backing + your notes */
            if (cell != LEAD_HOLD) g_lead.gate = 0u;
        } else if (lead_rest) {
            g_lead.gate = 0u;
        } else if (cell == LEAD_HOLD) {
            /* Keep singing current note cleanly; refresh harmony swell on section transitions */
            g_lead.harm_lvl_tgt = (sec == SEC_WALL) ? 4096u : 1800u;
        } else if (cell == LEAD_STEP_UP || cell == LEAD_STEP_DN) {
            /* v0.95 passing tone: a step from the last sung note that doesn't rub against the chord.
             * The harmony voice holds its note under it (oblique motion), as a backing singer would. */
            uint32_t prev_n = g_lead.note;
            if (prev_n >= 36u && prev_n <= 96u && g_lead.gate) {
                uint32_t lo_l = (g_patch.lead_oct == 0u) ? 46u : (g_patch.lead_oct == 2u) ? 62u : 53u;
                uint32_t hi_l = (g_patch.lead_oct == 0u) ? 65u : (g_patch.lead_oct == 2u) ? 81u : 72u;
                int32_t dir = (cell == LEAD_STEP_UP) ? 1 : -1;
                if (dir > 0 && prev_n + 2u > hi_l) dir = -1;
                if (dir < 0 && prev_n < lo_l + 2u) dir = 1;
                uint32_t ln = song_passing_tone(prev_n, dir, ch, r_pc);
                g_lead.note = (uint8_t)ln;
                g_lead.target_inc = midi_to_inc(ln);
                g_lead.vel = (sec == SEC_WALL) ? 106u : 86u;
                g_lead.gate = 1u;
                g_lead.trig = 1u;
            }
        } else if (cell >= 0) {
            /* Base register driven by g_patch.lead_oct: 0=Low (-1 Oct), 1=Mid (0), 2=High (+1 Oct) */
            uint32_t oct_base = (g_patch.lead_oct == 0u) ? 46u : (g_patch.lead_oct == 2u) ? 62u : 53u;
            uint32_t min_l    = oct_base;
            uint32_t max_l    = (g_patch.lead_oct == 0u) ? 65u : (g_patch.lead_oct == 2u) ? 81u : 72u;
            uint32_t base_l   = pitch_above(oct_base, r_pc);
            uint32_t tone_idx = (uint32_t)(cell & 3);
            uint32_t ln       = base_l + (uint32_t)ch->iv[tone_idx];
            if (cell >= 4 && g_patch.lead_oct == 2u) ln += 12u; /* soaring octave lift on High (+1) only */
            while (ln > max_l) ln -= 12u;

            /* Smooth Voice-Leading: prefer chord tones close to the previous sung note (common tones & stepwise motion!) */
            uint32_t prev_n = g_lead.note;
            if (prev_n >= 36u && prev_n <= 90u) {
                int32_t best_score = 9999;
                uint32_t best_n = ln;
                uint32_t best_ti = tone_idx;
                uint32_t ti;
                for (ti = 0u; ti < 4u; ti++) {
                    uint32_t cn = base_l + (uint32_t)ch->iv[ti];
                    while (cn > max_l) cn -= 12u;
                    while (cn < min_l) cn += 12u;
                    /* Check both cn and cn-12 / cn+12 within vocal range */
                    int32_t oct_s;
                    for (oct_s = -12; oct_s <= 12; oct_s += 12) {
                        int32_t cand = (int32_t)cn + oct_s;
                        if (cand < (int32_t)min_l || cand > (int32_t)max_l) continue;
                        int32_t dist = cand - (int32_t)prev_n;
                        if (dist < 0) dist = -dist;
                        /* v0.95: the written tone wins (that is the melody's shape); among its octaves, and
                         * between near-equal choices, the closest to the last note (smooth voice-leading) */
                        int32_t score = dist * 2 + (ti == tone_idx ? 0 : 11);
                        if (score < best_score) {
                            best_score = score;
                            best_n = (uint32_t)cand;
                            best_ti = ti;
                        }
                    }
                }
                ln = best_n;
                tone_idx = best_ti;
            }

            /* Companion Chord-Tone Harmony Voice (3rd/5th/7th inside active chord, 3..9 st below main melody!) */
            uint32_t h_ti = (tone_idx + 2u) & 3u;
            uint32_t hn = base_l + (uint32_t)ch->iv[h_ti];
            while (hn >= ln && hn > 40u) hn -= 12u;
            while (hn + 10u < ln) hn += 12u;
            if (hn == ln) hn = (ln > 45u) ? (ln - 5u) : (ln + 7u);

            int same_legato = (g_lead.gate && g_lead.note == (uint8_t)ln);
            g_lead.note = (uint8_t)ln;
            g_lead.target_inc = midi_to_inc(ln);
            g_lead.harm_target_inc = midi_to_inc(hn);
            g_lead.harm_lvl_tgt = (sec == SEC_WALL) ? 4096u : 1800u;
            g_lead.vel = (sec == SEC_WALL) ? 116u : 94u;
            g_lead.gate = 1u;
            if (!same_legato) g_lead.trig = 1u;
        } else {
            g_lead.gate = 0u;
        }
    }

    /* 4) Shoegaze Drums & Atmospheric Percussion (Shoegaze Kit / Tape Loop / Tamb+Shaker / Submerged) */
    int drum_hush = (bm_mode == BREATH_FLOATING && (sec == SEC_INTRO || sec == SEC_HAZE || (pre_wall && st >= 4u)))
                 || (bm_mode == BREATH_AIRY && sec == SEC_INTRO && sprog < 2u)
                 || ((pflags & PART_OUTRO) && sprog >= 3u && !(g_song.part_bar + 1u == g_song.part_len && st == 0u));
    if (g_patch.drums > 0u && !drum_hush) {
        uint8_t dk = g_song.drum_kick[st];
        uint8_t ds = g_song.drum_snare[st];
        uint8_t dh = g_song.drum_hat[st];
        uint8_t dkit = g_patch.drum_kit % DKIT_NMODES;
        uint8_t grv = g_patch.drum_groove % GRV_NMODES;
        /* crash on the downbeat of each new part, and of each 4-bar phrase in a wall */
        int crash_pt = (st == 0u) && ((g_song.part_bar == 0u && (g_song.form_part > 0u || g_song.cycle > 0u))
                                      || (sec == SEC_WALL && bar_in_4 == 0u));

        if (grv != GRV_AUTO) {
            song_play_groove(grv, st, sec, pflags, bar_in_4, sprog, dkit);
        } else
        /* Hypnotic tambourine & brushed shaker shimmer */
        if (dkit == DKIT_TAMB) {
            /* Percussion-only haze: soft 16th brushed pulse + accented tambourine on beats 2 & 4,
             * plus a gentle low distant heartbeat on beat 1 (no conventional rock snare/fills!) */
            if (st == 0u && dk) g_drums.kick_trig = (uint8_t)(dk >> 1);
            if (st == 4u || st == 12u) g_drums.tamb_trig = (sec == SEC_WALL) ? 118u : 96u;
            else if ((st & 1u) == 0u)  g_drums.tamb_trig = (sec == SEC_INTRO) ? 46u : 68u;
            else if (sec == SEC_WALL)  g_drums.tamb_trig = 44u;
            if (crash_pt) g_drums.hat_trig = 185u; /* soft wash swell */
        } else if (dkit == DKIT_SLAM) {
            /* Spacious, slow-breathing half-time stairwell boom groove (headphone-friendly warm air around kick & beat-3 snare) */
            if (sec == SEC_INTRO) {
                if (bar_in_4 < 2u) {
                    if (st == 0u) { g_drums.kick_trig = 76u; g_drums.tom_pitch = 0u; g_drums.tom_trig = 58u; }
                    if (st == 0u || st == 8u) g_drums.hat_trig = 56u;
                } else {
                    if (st == 0u)  { g_drums.kick_trig = 86u; g_drums.tom_pitch = 0u; g_drums.tom_trig = 64u; }
                    if (st == 8u)  g_drums.snare_trig = 88u;
                    if (st == 10u) g_drums.kick_trig = 70u;
                    if ((st & 3u) == 0u) g_drums.hat_trig = 62u;
                    if (bar_in_4 == 3u) {
                        if (st == 12u) { g_drums.tom_pitch = 1u; g_drums.tom_trig = 78u; }
                        else if (st == 14u) { g_drums.tom_pitch = 0u; g_drums.tom_trig = 90u; }
                    }
                }
            } else if (sec == SEC_HAZE) {
                if (crash_pt) g_drums.hat_trig = 200u;
                if (st == 0u) { g_drums.kick_trig = 68u; g_drums.tom_pitch = 0u; g_drums.tom_trig = 60u; }
                if ((bar_in_4 & 1u) && st == 8u) g_drums.snare_trig = 68u;
            } else {
                if (st == 0u)  { g_drums.kick_trig = (sec == SEC_WALL) ? 104u : 94u; g_drums.tom_pitch = 0u; g_drums.tom_trig = (sec == SEC_WALL) ? 74u : 60u; }
                if (st == 8u)  { g_drums.snare_trig = (sec == SEC_WALL) ? 112u : 98u; g_drums.tamb_trig = (sec == SEC_WALL) ? 80u : 58u; }
                if (st == 10u) g_drums.kick_trig = (sec == SEC_WALL) ? 90u : 78u;
                if ((bar_in_4 & 1u) && st == 14u) g_drums.kick_trig = (sec == SEC_WALL) ? 78u : 68u;
                if (sec == SEC_WALL && (bar_in_4 & 1u) && st == 2u) g_drums.kick_trig = 74u;
                if (bar_in_4 & 1u) {
                    if (st == 12u) { g_drums.tom_pitch = 1u; g_drums.tom_trig = (sec == SEC_WALL) ? 86u : 74u; }
                    else if (st == 14u) { g_drums.tom_pitch = 0u; g_drums.tom_trig = (sec == SEC_WALL) ? 96u : 82u; }
                }
                if ((st & 3u) == 0u) {
                    g_drums.hat_trig = crash_pt ? 220u : (sec == SEC_WALL ? 82u : 68u);
                }
            }
        } else {
            int dkit_drive = (dkit == DKIT_STD || dkit == DKIT_ROOM || dkit == DKIT_THUNDER);
            if ((dkit == DKIT_TAPE || dkit == DKIT_BRUSH) && (sec == SEC_VERSE || sec == SEC_WALL)) {
                /* 1991 sampled-loop & bronze wash tambourine riding inside the wash */
                if (st == 4u || st == 12u) g_drums.tamb_trig = 94u;
                else if ((st & 1u) == 0u)  g_drums.tamb_trig = 52u;
            } else if (dkit == DKIT_THUNDER && (sec == SEC_VERSE || sec == SEC_WALL)) {
                /* Hypnotic 8th/16th tambourine shimmer riding atop the thunder tom wall */
                if (st == 4u || st == 12u) g_drums.tamb_trig = 84u;
                else if ((st & 1u) == 0u)  g_drums.tamb_trig = 54u;
            } else if (dkit_drive && sec == SEC_WALL && (st == 4u || st == 12u)) {
                g_drums.tamb_trig = 72u;
            }

            if (sec == SEC_INTRO) {
                if (dkit == DKIT_THUNDER) {
                    /* Hypnotic rolling floor/mid tom motorik intro (balanced for headphones) */
                    if (st == 0u || st == 8u) { g_drums.kick_trig = 92u; g_drums.tom_pitch = 0u; g_drums.tom_trig = 84u; }
                    else if (st == 2u || st == 6u || st == 10u || st == 14u) { g_drums.tom_pitch = (st == 6u || st == 14u) ? 1u : 0u; g_drums.tom_trig = 74u; }
                    if (bar_in_4 >= 2u && (st == 4u || st == 12u)) g_drums.snare_trig = 88u;
                    if ((st & 1u) == 0u) g_drums.hat_trig = 72u;
                } else if (dkit_drive && g_patch.style != STYLE_AMBIENT && bm_mode == BREATH_DRIVING) {
                    if (bar_in_4 >= 1u && (st == 0u || st == 8u)) g_drums.kick_trig = dk ? dk : 92u;
                    if (bar_in_4 >= 2u && (st == 4u || st == 12u)) g_drums.snare_trig = ds ? (uint8_t)(ds * 3u / 4u) : 84u;
                    if ((st & 1u) == 0u) g_drums.hat_trig = (st == 0u || st == 8u) ? 94u : 68u;
                } else {
                    if (bar_in_4 >= 2u && st == 0u && dk) g_drums.kick_trig = (uint8_t)(dk * 2u / 3u);
                    if (bar_in_4 >= 1u && dh && dh < 128u && (st & 3u) == 0u) g_drums.hat_trig = (uint8_t)(dh * 2u / 3u);
                }
            } else if (sec == SEC_HAZE) {
                if (crash_pt) g_drums.hat_trig = 220u;
                if (st == 0u && dk) g_drums.kick_trig = (uint8_t)(dk * 2u / 3u);
                if (dkit == DKIT_THUNDER) {
                    if (st == 0u || st == 8u) { g_drums.tom_pitch = 0u; g_drums.tom_trig = 80u; }
                    else if (st == 4u || st == 12u) { g_drums.tom_pitch = 1u; g_drums.tom_trig = 66u; }
                }
            } else {
                if (dk) g_drums.kick_trig = (dkit_drive && sec == SEC_WALL) ? (uint8_t)(dk > 115u ? 127u : dk + 12u) : dk;
                else if (dkit_drive && bm_mode == BREATH_DRIVING && g_patch.style != STYLE_AMBIENT && ((sec == SEC_WALL && (st == 6u || st == 10u || st == 14u)) || ((bar_in_4 == 1u || bar_in_4 == 3u) && st == 14u)))
                    g_drums.kick_trig = (sec == SEC_WALL) ? 96u : 82u;
                else if ((bar_in_4 == 1u || bar_in_4 == 3u) && st == 14u && dens > 60u && bm_mode == BREATH_DRIVING)
                    g_drums.kick_trig = 72u;
                if (ds) g_drums.snare_trig = (sec == SEC_WALL) ? (uint8_t)(ds > 107u ? 127u : ds + 20u) : ds;
                else if (dkit_drive && g_patch.style != STYLE_AMBIENT && (st == 4u || st == 12u))
                    g_drums.snare_trig = (sec == SEC_WALL) ? 118u : 102u;
                else if ((bar_in_4 & 1u) && (st == 7u || st == 15u) && g_patch.style != STYLE_SOMETIMES && bm_mode == BREATH_DRIVING)
                    g_drums.snare_trig = (st == 7u) ? 46u : 54u;

                /* Powerhouse kit signature: Thunder Wall (hypnotic motorik floor & rack tom wall, balanced for headphones) */
                if (dkit == DKIT_THUNDER) {
                    /* Rolling hypnotic floor & rack tom pattern locking smoothly into the kick */
                    if (st == 0u || st == 8u) { g_drums.kick_trig = (sec == SEC_WALL) ? 106u : 96u; g_drums.tom_pitch = 0u; g_drums.tom_trig = (sec == SEC_WALL) ? 92u : 82u; }
                    else if (st == 2u || st == 10u) { g_drums.tom_pitch = 0u; g_drums.tom_trig = (sec == SEC_WALL) ? 90u : 78u; }
                    else if (st == 6u || st == 14u) { g_drums.tom_pitch = 1u; g_drums.tom_trig = (sec == SEC_WALL) ? 94u : 82u; g_drums.kick_trig = 82u; }
                    else if (sec == SEC_WALL && (st == 3u || st == 11u)) { g_drums.tom_pitch = 2u; g_drums.tom_trig = 78u; }
                    if (st == 4u || st == 12u) g_drums.snare_trig = (sec == SEC_WALL) ? 110u : 98u;
                }

                if (dh) {
                    if (crash_pt)
                        g_drums.hat_trig = 240u;
                    else if (dh >= 128u && sec != SEC_WALL)
                        g_drums.hat_trig = 76u;   /* a closed hat: the verse saves the cymbals for the wall */
                    else
                        g_drums.hat_trig = (dkit_drive && dh < 110u) ? (uint8_t)(dh + 16u) : dh;
                } else if (dkit_drive && g_patch.style != STYLE_AMBIENT && (st & 1u) == 0u) {
                    /* Driving 8th-note hi-hat / ride-crash momentum */
                    g_drums.hat_trig = crash_pt ? 228u : (sec == SEC_WALL ? 104u : 82u);
                }
            }
        }
        song_drum_overlay(st, sec, pflags, crash_pt, dkit);
    }
}

/* Instant Live Scene recall: 0=AUTO form, 1=VERSE, 2=WALL, 3=BRIDGE (Haze) */
static void gaze_apply_scene(uint8_t sc)
{
    g_song.scene = sc & 3u;
    if (g_song.scene == 1u) {
        g_song.section = SEC_VERSE;
        g_song.cur_prog_id = g_song.prog_verse;
        g_section_fuzz_boost = -2; g_section_cab_boost = 0; g_section_wash_boost = 0; g_section_wall_scale = 94;
    } else if (g_song.scene == 2u) {
        g_song.section = SEC_WALL;
        g_song.cur_prog_id = g_song.prog_wall;
        g_section_fuzz_boost = 16; g_section_cab_boost = 12; g_section_wash_boost = 12; g_section_wall_scale = 108;
    } else if (g_song.scene == 3u) {
        g_song.section = SEC_HAZE;
        g_song.cur_prog_id = g_song.prog_bridge;
        g_section_fuzz_boost = -14; g_section_cab_boost = -8; g_section_wash_boost = 20; g_section_wall_scale = 86;
    } else if (!g_song.playing) {
        g_section_fuzz_boost = 0; g_section_cab_boost = 0; g_section_wash_boost = 0; g_section_wall_scale = 100;
    }
}

/* Helper: strum any gaze_chord_t live on the player voices + clean sub-bass */
static void gaze_strum_chord_obj(const gaze_chord_t *ch, uint32_t vel)
{
    uint32_t airy_reg = (g_patch.style == STYLE_AMBIENT || g_patch.style == STYLE_SOUVLAKI) ? 1u : 0u;
    uint32_t r_pc = ((uint32_t)g_patch.root_key + (uint32_t)ch->root_off) % 12u;
    uint32_t base_note = pitch_above(airy_reg ? 49u : 46u, r_pc);
    uint16_t stag = airy_reg ? (uint16_t)(90u + (uint16_t)g_patch.strum * 4u)
                             : (uint16_t)(22u + (uint16_t)(g_patch.strum >> 2));
    uint32_t k;
    for (k = 0u; k < 4u; k++) {
        uint32_t n = base_note + (uint32_t)ch->iv[k];
        if (n > 84u) n -= 12u;
        gaze_note_on(n, vel > k * 5u ? vel - k * 5u : 70u, (uint16_t)(k * stag), 0u);
    }
    if (!g_song.playing) {
        uint32_t bn = base_note - 12u;
        g_bass.note = (uint8_t)bn;
        g_bass.inc = midi_to_inc(bn);
        g_bass.vel = 112u;
        g_bass.gate = 1u;
        g_bass.trig = 1u;
    }
    g_song.active_chord_root = (uint8_t)(base_note % 12u);
    format_chord_name(g_song.active_chord_name, base_note % 12u, ch->tag);
}

/* One-tap / drag unified Electric Guitar Strum Pad (root + 5th + 9th/octave + bass root!) */
static void gaze_strum_power_chord(uint32_t vel)
{
    const gaze_chord_t *ch = song_get_chord(g_song.chord_idx);
    gaze_strum_chord_obj(ch, vel);
}

static void gaze_release_strum_chord(void)
{
    uint32_t v;
    for (v = 0u; v < GAZE_NV; v++) {
        if (!g_voices[v].is_song) g_voices[v].gate = 0u;
    }
    if (!g_song.playing) g_bass.gate = 0u;
}

/* 6 Live Diatonic Shoegaze Chord Pads (0..5 = Iadd9, iiim9, IVmaj7, Vsus4, vim11, bVII6/9) */
static void gaze_pad_trigger(uint32_t pad_idx, uint32_t down)
{
    if (down) gaze_strum_chord_obj(&GAZE_PADS[pad_idx % GAZE_NPADS], 114u);
    else      gaze_release_strum_chord();
}

static void gaze_live_key_on(uint32_t root_note, uint32_t vel)
{
    if (g_rec_armed) {
        if (g_rec_chord_mode) {
            /* Record 4-bar custom chord progression from played keys (scale degree -> 8-chord palette) */
            static const uint8_t DEG_TO_PAL[12] = { 0u, 1u, 1u, 2u, 2u, 3u, 3u, 4u, 5u, 5u, 6u, 7u };
            uint32_t rel_pc = (root_note + 12u - (g_patch.root_key % 12u)) % 12u;
            uint8_t pal = DEG_TO_PAL[rel_pc];
            g_custom_prog[g_rec_chord_slot & 3u] = pal;
            g_custom_prog_on = 1u;
            g_song.preset_song = 255u;
            g_rec_chord_slot = (uint8_t)((g_rec_chord_slot + 1u) & 3u);
            gaze_strum_chord_obj(&GAZE_CUSTOM_PALETTE[pal], vel > 114u ? 114u : vel);
            return;
        } else {
            /* Clear old auto-generated melody on first recorded note */
            if (!g_rec_cleared) {
                uint32_t bb, ss;
                for (bb = 0u; bb < 4u; bb++)
                    for (ss = 0u; ss < 16u; ss++) { g_song.lead_a[bb][ss] = LEAD_REST; g_song.lead_b[bb][ss] = LEAD_REST; }
                g_rec_cleared = 1u;
            }
            uint32_t rn = root_note;
            if (rn < 24u) rn = 24u;
            if (rn > 108u) rn = 108u;
            if (g_song.playing) {
                /* Live-overdub quantized to running 4-bar x 16-step beat */
                uint32_t b = g_song.bar & 3u;
                uint32_t s = g_song.step & 15u;
                g_song.lead_a[b][s] = (int8_t)rn;
                g_song.lead_b[b][s] = (int8_t)rn;
                if (s + 1u < 16u) { g_song.lead_a[b][s + 1u] = LEAD_HOLD; g_song.lead_b[b][s + 1u] = LEAD_HOLD; }
                if (s + 2u < 16u) { g_song.lead_a[b][s + 2u] = LEAD_HOLD; g_song.lead_b[b][s + 2u] = LEAD_HOLD; }
            } else {
                /* Step-entry sequencer (when song is stopped): enter 8th-note steps across 4 bars */
                uint32_t b = (g_rec_step >> 3) & 3u;
                uint32_t s = (g_rec_step & 7u) << 1;
                g_song.lead_a[b][s] = (int8_t)rn;
                g_song.lead_b[b][s] = (int8_t)rn;
                g_song.lead_a[b][s + 1u] = LEAD_HOLD;
                g_song.lead_b[b][s + 1u] = LEAD_HOLD;
                g_rec_step = (uint8_t)((g_rec_step + 1u) & 31u);
                if (g_rec_len < 32u) g_rec_len++;
                g_user_seq_mode = 1u;
                gaze_seq_save_slot(g_seq_slot_idx);
            }
            g_lead.note = (uint8_t)rn;
            g_lead.target_inc = midi_to_inc(rn);
            song_update_lead_harmony(rn, g_song.playing, g_song.section);
            g_lead.vel = (uint8_t)(vel > 127u ? 127u : vel);
            g_lead.gate = 1u;
            g_lead.trig = 1u;
            return;
        }
    }
    if (g_live_lead_mode) {
        g_lead.note = (uint8_t)root_note;
        g_lead.target_inc = midi_to_inc(root_note);
        song_update_lead_harmony(root_note, g_song.playing, g_song.section);
        g_lead.vel = (uint8_t)(vel > 127u ? 127u : vel);
        g_lead.gate = 1u;
        g_lead.trig = 1u;
        return;
    }
    uint16_t stag = (uint16_t)(120u + (uint16_t)g_patch.strum * 6u);
    gaze_note_on(root_note, vel, 0u, 0u);
    if (g_song.playing) {
        /* Only 2 live slots (v=4,5) are reserved during song playback: add clean 5th without self-stealing root! */
        if (g_patch.chord_mode != CHORD_OFF)
            gaze_note_on(root_note + 7u, vel * 85u / 100u, stag, 0u);
    } else {
        switch (g_patch.chord_mode) {
            case CHORD_SUS2:
                gaze_note_on(root_note + 7u, vel * 9u / 10u, stag, 0u);
                gaze_note_on(root_note + 14u, vel * 8u / 10u, (uint16_t)(stag * 2u), 0u);
                break;
            case CHORD_MAJ7:
                gaze_note_on(root_note + 7u, vel * 9u / 10u, stag, 0u);
                gaze_note_on(root_note + 11u, vel * 8u / 10u, (uint16_t)(stag * 2u), 0u);
                gaze_note_on(root_note + 16u, vel * 7u / 10u, (uint16_t)(stag * 3u), 0u);
                break;
            case CHORD_ADD9:
                gaze_note_on(root_note + 7u, vel * 9u / 10u, stag, 0u);
                gaze_note_on(root_note + 14u, vel * 8u / 10u, (uint16_t)(stag * 2u), 0u);
                gaze_note_on(root_note + 16u, vel * 7u / 10u, (uint16_t)(stag * 3u), 0u);
                break;
            case CHORD_MIN11:
                gaze_note_on(root_note + 7u, vel * 9u / 10u, stag, 0u);
                gaze_note_on(root_note + 10u, vel * 8u / 10u, (uint16_t)(stag * 2u), 0u);
                gaze_note_on(root_note + 17u, vel * 7u / 10u, (uint16_t)(stag * 3u), 0u);
                break;
            case CHORD_OPEN5:
                gaze_note_on(root_note + 7u, vel * 9u / 10u, stag, 0u);
                gaze_note_on(root_note + 12u, vel * 8u / 10u, (uint16_t)(stag * 2u), 0u);
                gaze_note_on(root_note + 19u, vel * 7u / 10u, (uint16_t)(stag * 3u), 0u);
                break;
            default:
                break;
        }
    }
    if (!g_song.playing) {
        uint32_t bn = root_note >= 48u ? root_note - 12u : root_note;
        g_bass.note = (uint8_t)bn;
        g_bass.inc = midi_to_inc(bn);
        g_bass.vel = (uint8_t)(vel > 105u ? 105u : vel);
        g_bass.gate = 1u;
        g_bass.trig = 1u;
    }
}

static void gaze_live_key_off(uint32_t root_note)
{
    if (g_live_lead_mode) {
        if (g_lead.note == (uint8_t)root_note) g_lead.gate = 0u;
        return;
    }
    gaze_note_off(root_note, 0u);
    if (g_patch.chord_mode != CHORD_OFF) {
        gaze_note_off(root_note + 7u, 0u);
        gaze_note_off(root_note + 10u, 0u);
        gaze_note_off(root_note + 11u, 0u);
        gaze_note_off(root_note + 12u, 0u);
        gaze_note_off(root_note + 14u, 0u);
        gaze_note_off(root_note + 16u, 0u);
        gaze_note_off(root_note + 17u, 0u);
        gaze_note_off(root_note + 19u, 0u);
    }
    if (!g_song.playing) {
        uint32_t v, any_live = 0u;
        for (v = 0u; v < GAZE_NV; v++) if (!g_voices[v].is_song && g_voices[v].gate) any_live = 1u;
        if (!any_live) g_bass.gate = 0u;
    }
}
