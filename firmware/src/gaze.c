/* SPDX-License-Identifier: GPL-3.0-only */
/* GAZE-1: Shoegaze Synthesizer & Generative Song Machine for M-VAVE FM-1.
 * Built on the Dinghy / Felucca / SLOOP platform (Leo Kuroshita, isod89, zvenson).
 *
 * Features:
 *   - 6-voice Shoegaze Synth: 4-Op 8-Algorithm FM (OP2 Mod in 1-5,7 / Carrier in 6,8)
 *     layered with twin-detuned Jazzmaster glide-arm voices & guitar strum stagger
 *   - Authentic Loveless Signal Chain: Pre-Fuzz Reverse-Gate Bloom -> Asymmetric Fuzz
 *     + Octavia -> 12dB Resonant Warm Cab -> Stereo Quadrature Chorus -> Ping-Pong
 *     Tape Delay -> 4-Line Hadamard FDN Cathedral Hall + Octave Shimmer
 *     (plus switchable POST-FUZZ indie/Slowdive routing!)
 *   - 16 Curated Presets across 8 Shoegaze Subgenres (Loveless, Soon-Dub, Souvlaki,
 *     Nowhere, Sometimes, Blackgaze, Ambient, Nu-Gaze)
 *   - Generative Shoegaze Song Creator (6 Tessera-inspired generators: GAZE, EUCLID,
 *     MARKOV, TURING, DRIFT, ANSWER; 24-bar INTRO/VERSE/WALL/HAZE form with EVOLVE
 *     & DEVELOP on repeat; fuzzy motorik bass; vocal-formant dream lead; shoegaze drums)
 *   - SLOOP-inspired Live Punch-In FX (hold SEL + keys F3..A#3: Tape Stop, Bloom Max,
 *     Octavia Scream, Tremolo Gate, LPF Wash, Drum Drop)
 *   - Full USB + TRS MIDI, USB Audio, Flash Save/Load, and SMK-37 support.
 *
 * Rules of the road: integers only, zero float/double, zero 64-bit division. */

#define APP_NAME "GAZE-1"
static void app_idle(void);
#define LCD_IDLE app_idle
#include "platform.c"
#if BOARD_SMK37
#include "smk_wheel.h"
#endif

#include "gaze_presets.h"
#include "gaze_dsp.h"
#include "gaze_song.h"
static uint8_t  g_batt_pct = 100u;
#include "gaze_ui.h"

/* Persistent flash settings (up to SECTOR_MAX bytes) */
typedef struct {
    uint8_t version;
    uint8_t preset_idx;
    int8_t  oct;
    uint8_t midi_ch;
    uint8_t gen_mode;
    uint8_t evolve_on;
    uint8_t stereo_width;
    uint8_t custom_prog_on;
    uint8_t custom_prog[4];
    uint8_t seq_slot_idx;
    gaze_seq_slot_t seq_slots[GAZE_NSEQ_SLOTS];
    uint8_t seq_play_mode;
    uint8_t seq_backing;
    uint8_t seq_chain_len;
    uint8_t seq_chain[GAZE_SEQ_CHAIN_MAX];
    uint8_t seq_sec_map[4];
    gaze_patch_t patch;
} gaze_store_t;

static gaze_store_t g_store;
/* the v0.9 save loads as the first sizeof - 2 bytes: the two new patch bytes must be the store's last */
_Static_assert(__builtin_offsetof(gaze_store_t, patch) + __builtin_offsetof(gaze_patch_t, drum_groove) + 2u == sizeof(gaze_store_t),
               "drum_groove/drum_fill must be the last bytes of the store");
static uint32_t g_idle_ok;
static uint32_t g_prev_keys;

#ifndef DINGHY_WASM
static void gaze_batt_poll(uint32_t now_ms, int force)
{
    static uint32_t s_batt_ms = 0u;
    static int32_t  s_batt_avg = -1;
    if (!force && (uint32_t)(now_ms - s_batt_ms) < 2000u) return;
    s_batt_ms = now_ms;
    int32_t raw = fm1_adc_read(FM1_ADC_BATT);
    if (raw < 0) return;
    if (s_batt_avg < 0) s_batt_avg = raw * 16;
    else s_batt_avg += (raw * 16 - s_batt_avg) >> 3;
    int32_t v = s_batt_avg >> 4;
    /* Standard 1:2 Li-Po divider (~512 = 3.3V empty .. ~650 = 4.2V full) */
    int32_t pct = ((v - 512) * 100) / 138;
    if (pct < 0) pct = 0;
    if (pct > 100) pct = 100;
    if (force || (uint8_t)pct != g_batt_pct) {
        g_batt_pct = (uint8_t)pct;
        g_ui.dirty_mask |= 1u;
    }
}
#endif

static uint8_t  g_held_notes[27];
static uint32_t g_lit_live_drawn = 0xFFFFFFFFu;
static uint32_t g_lit_song_drawn = 0xFFFFFFFFu;
static uint32_t g_flash_dirty_ms = 0u;
static uint8_t  g_flash_dirty = 0u;
static uint8_t  g_last_song_sec = 255u;
static uint8_t  g_last_song_chord = 255u;
static uint8_t  g_last_song_play = 255u;
static uint8_t  g_last_beat_flash = 255u;

#if BOARD_SMK37
static const uint8_t SMK_WHITE[16] = {0, 2, 4, 6, 7, 9, 11, 12, 14, 16, 18, 19, 21, 23, 24, 26};
static uint8_t g_pad_note[16];
static uint8_t g_ext_note[FM1_NKEY];
static smk_pw_t g_smk_wheel;
#endif

static inline uint8_t clamp_u8(int32_t v, int32_t lo, int32_t hi)
{
    if (v < lo) return (uint8_t)lo;
    if (v > hi) return (uint8_t)hi;
    return (uint8_t)v;
}

static void gaze_load_preset(uint32_t idx)
{
    uint32_t i;
    idx %= GAZE_NPRESETS;
    g_ui.preset_idx = (uint8_t)idx;
    /* Copy factory preset into live patch */
    {
        const uint8_t *s = (const uint8_t *)&GAZE_PRESETS[idx];
        uint8_t *d = (uint8_t *)&g_patch;
        for (i = 0u; i < sizeof(gaze_patch_t); i++) d[i] = s[i];
    }
    song_compose(g_patch.style, g_patch.seed, g_patch.root_key);
    g_ui.dirty_mask = 15u;
}

static void gaze_load_preset_song(uint32_t song_idx)
{
    const gaze_preset_song_t *ps = &GAZE_PRESET_SONGS[song_idx % GAZE_NSONGS];
    uint32_t i;
    g_ui.preset_idx = ps->preset_idx % GAZE_NPRESETS;
    {
        const uint8_t *s = (const uint8_t *)&GAZE_PRESETS[g_ui.preset_idx];
        uint8_t *d = (uint8_t *)&g_patch;
        for (i = 0u; i < sizeof(gaze_patch_t); i++) d[i] = s[i];
    }
    g_patch.bpm = ps->bpm;
    g_patch.root_key = ps->root_key;
    song_apply_preset_song((uint8_t)(song_idx % GAZE_NSONGS));
    g_ui.dirty_mask = 15u;
}

/* Unified song knob: slots 0..7 = Preset Songs P1..P8, slots 8..106 = Generative Seeds #01..#99 */
static void gaze_turn_song_knob(int32_t delta)
{
    int32_t cur = (g_song.preset_song < GAZE_NSONGS)
                ? (int32_t)g_song.preset_song
                : ((int32_t)GAZE_NSONGS + (int32_t)(g_patch.seed > 0u ? g_patch.seed - 1u : 0u));
    int32_t total = (int32_t)GAZE_NSONGS + 99;
    int32_t nxt = (cur + delta) % total;
    if (nxt < 0) nxt += total;
    if (nxt < (int32_t)GAZE_NSONGS) {
        gaze_load_preset_song((uint32_t)nxt);
    } else {
        g_patch.seed = (uint8_t)(nxt - (int32_t)GAZE_NSONGS + 1);
        g_song.preset_song = 255u;
        song_compose(g_patch.style, g_patch.seed, g_patch.root_key);
        g_ui.dirty_mask = 15u;
    }
}

/* ---- MIDI In (called from main loop and LCD_IDLE during SPI DMA) ---- */
static void gaze_midi_in(void)
{
    uint8_t st, d1, d2;
    int src;
    while ((src = midi_get(&st, &d1, &d2)) != 0) {
        uint32_t ty = st & 0xF0u;
        (void)src;
        if (st == 0xFAu || st == 0xFBu) { if (!g_song.playing) song_start(); g_ui.dirty_mask |= 3u; continue; }
        if (st == 0xFCu) { if (g_song.playing) song_stop(); g_ui.dirty_mask |= 3u; continue; }
        if (g_ui.midi_ch && (st & 15u) != (uint32_t)(g_ui.midi_ch - 1u)) continue;
        if (ty == 0x90u && d2) {
            gaze_live_key_on(d1, d2);
        } else if (ty == 0x80u || ty == 0x90u) {
            gaze_live_key_off(d1);
        } else if (ty == 0xB0u) {
            /* Useful MIDI CCs: CC1=Glide, CC74=Cab LP, CC71=Fuzz, CC91=Wash, CC16=OP2 */
            uint8_t pct = (uint8_t)((d2 * 100u) / 127u);
            if (d1 == 1u)       { g_patch.glide = pct;   g_ui.dirty_mask |= 6u; }
            else if (d1 == 71u) { g_patch.fuzz = pct;    g_ui.dirty_mask |= 6u; }
            else if (d1 == 74u) { g_patch.cab_lp = pct;  g_ui.dirty_mask |= 6u; }
            else if (d1 == 91u) { g_patch.wash = pct;    g_ui.dirty_mask |= 6u; }
            else if (d1 == 16u) { g_patch.op2_lvl = pct; g_ui.dirty_mask |= 6u; }
        } else if (ty == 0xE0u) {
            /* MIDI Pitch Bend (+/- 2 semitones) */
            int32_t pb = (int32_t)((uint32_t)d1 | ((uint32_t)d2 << 7)) - 8192;
            g_bend_q16 = (uint32_t)(65536 + ((pb * 7570) >> 13));
        } else if (ty == 0xC0u) {
            gaze_load_preset(d1 % GAZE_NPRESETS);
        }
    }
}

static void app_idle(void)
{
    if (g_idle_ok) gaze_midi_in();
}

/* Adjust one of the 4 page knobs (k = 0..3, delta = encoder detents) */
static void gaze_hw_apply_beat(uint8_t tpl)
{
    static const uint16_t MASKS[3][5] = {
        { 0x5555u, 0x5555u, 0x4541u, 0x1010u, 0x5555u }, /* 0: Shoegaze Beat */
        { 0x0101u, 0x0101u, 0x0001u, 0x0100u, 0x5555u }, /* 1: Minimal Haze */
        { 0x0001u, 0x0000u, 0x0000u, 0x0000u, 0x0000u }  /* 2: Clear Loop */
    };
    uint32_t s;
    const uint16_t *m = MASKS[tpl % 3u];
    for (s = 0u; s < 16u; s++) {
        g_song.strum_a[s] = g_song.strum_b[s] = ((m[0] >> s) & 1u) ? 3u : 0u;
        g_song.bass_mask[s]  = ((m[1] >> s) & 1u) ? 1u : 0u;
        g_song.drum_kick[s]  = ((m[2] >> s) & 1u) ? 116u : 0u;
        g_song.drum_snare[s] = ((m[3] >> s) & 1u) ? 114u : 0u;
        g_song.drum_hat[s]   = ((m[4] >> s) & 1u) ? 92u : 0u;
    }
    g_song.preset_song = 255u;
}

static void gaze_turn_knob(uint32_t k, int32_t d)
{
    int32_t step = d * 2; /* 2% per detent for crisp tactile feel */
    switch (g_ui.page) {
        case PAGE_HOME:
            if (k == 0u) g_patch.glide   = clamp_u8(g_patch.glide + step, 0, 100);
            if (k == 1u) g_patch.fuzz    = clamp_u8(g_patch.fuzz + step, 0, 100);
            if (k == 2u) g_patch.op2_lvl = clamp_u8(g_patch.op2_lvl + step, 0, 100);
            if (k == 3u) g_patch.wash    = clamp_u8(g_patch.wash + step, 0, 100);
            break;
        case PAGE_HOME_2:
            /* HOME 2x (BAND): Quick Band & Character page (Guitar / Vocal / Drum Kit / Scene) */
            if (k == 0u) {
                int32_t ng = ((int32_t)g_patch.guitar_model + d) % (int32_t)GTR_NMODELS;
                if (ng < 0) ng += (int32_t)GTR_NMODELS;
                g_patch.guitar_model = (uint8_t)ng;
                ui_toast(GTR_NAMES[g_patch.guitar_model], fm1_ms);
            } else if (k == 1u) {
                int32_t nv = ((int32_t)g_patch.lead_voice + d) % (int32_t)LEAD_NVOICES;
                if (nv < 0) nv += (int32_t)LEAD_NVOICES;
                g_patch.lead_voice = (uint8_t)nv;
                ui_toast(LEAD_NAMES[g_patch.lead_voice], fm1_ms);
            } else if (k == 2u) {
                int32_t nk = ((int32_t)g_patch.drum_kit + d) % (int32_t)DKIT_NMODES;
                if (nk < 0) nk += (int32_t)DKIT_NMODES;
                g_patch.drum_kit = (uint8_t)nk;
                ui_toast(DKIT_NAMES[g_patch.drum_kit], fm1_ms);
            } else if (k == 3u) {
                /* v0.95: drum level sits with the kit (SCENE stays on GLO 2x) */
                g_patch.drums = clamp_u8(g_patch.drums + step, 0, 100);
            }
            break;
        case PAGE_FX_A:
            if (k == 0u) g_patch.rev_bloom = clamp_u8(g_patch.rev_bloom + step, 0, 100);
            if (k == 1u) g_patch.fuzz      = clamp_u8(g_patch.fuzz + step, 0, 100);
            if (k == 2u) g_patch.octavia   = clamp_u8(g_patch.octavia + step, 0, 100);
            if (k == 3u) g_patch.cab_lp    = clamp_u8(g_patch.cab_lp + step, 0, 100);
            break;
        case PAGE_FX_B:
            if (k == 0u) g_patch.chorus  = clamp_u8(g_patch.chorus + step, 0, 100);
            if (k == 1u) g_patch.delay   = clamp_u8(g_patch.delay + step, 0, 100);
            if (k == 2u) g_patch.hall    = clamp_u8(g_patch.hall + step, 0, 100);
            if (k == 3u) g_patch.shimmer = clamp_u8(g_patch.shimmer + step, 0, 100);
            break;
        case PAGE_FX_C:
            if (k == 0u) {
                int32_t ng = ((int32_t)g_patch.guitar_model + d) % (int32_t)GTR_NMODELS;
                if (ng < 0) ng += (int32_t)GTR_NMODELS;
                g_patch.guitar_model = (uint8_t)ng;
            }
            if (k == 1u) {
                int32_t nr = ((int32_t)g_patch.rev_mode + d) % (int32_t)REV_NMODES;
                if (nr < 0) nr += (int32_t)REV_NMODES;
                g_patch.rev_mode = (uint8_t)nr;
            }
            if (k == 2u) g_patch.trem_depth = clamp_u8(g_patch.trem_depth + step, 0, 100);
            if (k == 3u) g_patch.trem_rate  = clamp_u8(g_patch.trem_rate + step, 0, 100);
            break;
        case PAGE_FX_BYP1: {
            /* Unified 7-Pedal Bypass Controller (PEDAL / STATE / ALL / ORDER) */
            static const char *const BN[7] = { "REV", "FUZZ", "TREM", "CHOR", "DLY", "HALL", "SHIM" };
            if (k == 0u) {
                int32_t ns = ((int32_t)g_ui.hw_byp_sel + d) % 7;
                if (ns < 0) ns += 7;
                g_ui.hw_byp_sel = (uint8_t)ns;
            } else if (k == 1u) {
                uint32_t bit = 1u << (g_ui.hw_byp_sel % 7u);
                if (d > 0) g_fx_bypass &= ~bit; else g_fx_bypass |= bit;
                char tb[20]; tb[0] = 0;
                ui_str_cat(tb, BN[g_ui.hw_byp_sel % 7u], sizeof tb);
                ui_str_cat(tb, (g_fx_bypass & bit) ? ": BYPASS" : ": ACTIVE", sizeof tb);
                ui_toast(tb, fm1_ms);
            } else if (k == 2u) {
                g_fx_bypass = 0u;
                ui_toast("ALL PEDALS ON", fm1_ms);
            } else if (k == 3u) {
                g_patch.fx_order = (d > 0) ? 1u : 0u;
                ui_toast(g_patch.fx_order ? "POST-FUZZ (INDIE)" : "PRE-FUZZ (WASH)", fm1_ms);
            }
            break;
        }
        case PAGE_FX_BYP2: {
            /* Click-Free Pedalboard Bypass (CHOR/DLY/HALL/SHIM) */
            static const char *const BN2[4] = { "CHOR", "DLY", "HALL", "SHIM" };
            uint32_t bit = 1u << ((k & 3u) + 3u);
            if (d > 0) g_fx_bypass &= ~bit; else g_fx_bypass |= bit;
            {
                char tb[20]; tb[0] = 0;
                ui_str_cat(tb, BN2[k & 3u], sizeof tb);
                ui_str_cat(tb, (g_fx_bypass & bit) ? ": BYPASS" : ": ACTIVE", sizeof tb);
                ui_toast(tb, fm1_ms);
            }
            break;
        }
        case PAGE_FX_PADS:
            if (k == 0u) {
                /* Cycle & Strum 6 Live Diatonic Shoegaze Chord Pads */
                static const char *const PN[6] = { "PAD I add9", "PAD iii m9", "PAD IV maj7", "PAD V sus4", "PAD vi m11", "PAD bVII 6/9" };
                int32_t np = ((int32_t)g_ui.hw_pad_idx + d) % (int32_t)GAZE_NPADS;
                if (np < 0) np += (int32_t)GAZE_NPADS;
                g_ui.hw_pad_idx = (uint8_t)np;
                gaze_pad_trigger(g_ui.hw_pad_idx, 1u);
                ui_toast(PN[g_ui.hw_pad_idx], fm1_ms);
            } else if (k == 1u) {
                gaze_strum_power_chord(116u);
                ui_toast("STRUM CHORD", fm1_ms);
            } else if (k == 2u) {
                gaze_release_strum_chord();
                ui_toast("RELEASE CHORD", fm1_ms);
            } else if (k == 3u) {
                int32_t nk = ((int32_t)g_patch.root_key + d) % 12;
                if (nk < 0) nk += 12;
                g_patch.root_key = (uint8_t)nk;
                g_ui.dirty_mask |= 9u;
                {
                    char tb[16] = "KEY: ";
                    ui_str_cat(tb, NOTE_NAMES[g_patch.root_key % 12u], sizeof tb);
                    ui_toast(tb, fm1_ms);
                }
            }
            break;
        case PAGE_ENV:
            if (k == 0u) g_patch.attack  = clamp_u8(g_patch.attack + step, 0, 100);
            if (k == 1u) g_patch.decay   = clamp_u8(g_patch.decay + step, 0, 100);
            if (k == 2u) g_patch.sustain = clamp_u8(g_patch.sustain + step, 0, 100);
            if (k == 3u) g_patch.release = clamp_u8(g_patch.release + step, 0, 100);
            break;
        case PAGE_LFO:
            if (k == 0u) g_patch.lfo_rate  = clamp_u8(g_patch.lfo_rate + step, 0, 100);
            if (k == 1u) g_patch.lfo_depth = clamp_u8(g_patch.lfo_depth + step, 0, 100);
            if (k == 2u) g_patch.op2_lvl   = clamp_u8(g_patch.op2_lvl + step, 0, 100);
            if (k == 3u) g_patch.wobble    = clamp_u8(g_patch.wobble + step, 0, 100);
            break;
        case PAGE_EDIT:
            if (k == 0u) g_patch.detune    = clamp_u8(g_patch.detune + step, 0, 100);
            if (k == 1u) g_patch.op2_ratio = clamp_u8((int32_t)g_patch.op2_ratio + d, 0, 7);
            if (k == 2u) g_patch.op3_lvl   = clamp_u8(g_patch.op3_lvl + step, 0, 100);
            if (k == 3u) g_patch.op4_fb    = clamp_u8(g_patch.op4_fb + step, 0, 100);
            break;
        case PAGE_SEQ:
            if (k == 0u) { g_patch.bpm = clamp_u8((int32_t)g_patch.bpm + d, 60, 170); g_ui.dirty_mask |= 1u; }
            if (k == 1u) gaze_turn_song_knob(d);
            if (k == 2u) {
                /* v0.95: the drummer's groove */
                int32_t ng = ((int32_t)g_patch.drum_groove + d) % (int32_t)GRV_NMODES;
                if (ng < 0) ng += (int32_t)GRV_NMODES;
                g_patch.drum_groove = (uint8_t)ng;
                {
                    char tb[20];
                    tb[0] = 0;
                    ui_str_cat(tb, "GROOVE: ", sizeof tb);
                    ui_str_cat(tb, GRV_NAMES[g_patch.drum_groove], sizeof tb);
                    ui_toast(tb, fm1_ms);
                }
            }
            if (k == 3u) {
                /* v0.95: when the drummer fills */
                int32_t nf = ((int32_t)g_patch.drum_fill + d) % (int32_t)FILL_NMODES;
                if (nf < 0) nf += (int32_t)FILL_NMODES;
                g_patch.drum_fill = (uint8_t)nf;
                {
                    char tb[20];
                    tb[0] = 0;
                    ui_str_cat(tb, "FILLS: ", sizeof tb);
                    ui_str_cat(tb, FILL_NAMES[g_patch.drum_fill], sizeof tb);
                    ui_toast(tb, fm1_ms);
                }
            }
            break;
        case PAGE_SEQ_2:
            if (k == 0u) {
                /* Select & recall one of 8 persistent sequence slots (S1..S8) */
                int32_t ns = ((int32_t)g_seq_slot_idx + d) & 7;
                gaze_seq_load_slot((uint8_t)ns);
                {
                    char tb[20], nb[8];
                    tb[0] = 'S'; tb[1] = 'E'; tb[2] = 'Q'; tb[3] = ' ';
                    tb[4] = 'S'; tb[5] = (char)('1' + (ns & 7)); tb[6] = 0;
                    if (g_rec_len > 0u) {
                        ui_str_cat(tb, " (", sizeof tb);
                        ui_fmt_u(nb, g_rec_len);
                        ui_str_cat(tb, nb, sizeof tb);
                        ui_str_cat(tb, " ST)", sizeof tb);
                    } else {
                        ui_str_cat(tb, " (EMPTY)", sizeof tb);
                    }
                    ui_toast(tb, fm1_ms);
                }
                g_ui.dirty_mask |= 15u;
            } else if (k == 1u) {
                g_patch.lead = clamp_u8(g_patch.lead + step, 0, 100);
            } else if (k == 2u) {
                int32_t no = ((int32_t)g_patch.lead_oct + d) % 3;
                if (no < 0) no += 3;
                g_patch.lead_oct = (uint8_t)no;
                ui_toast(LEAD_OCT_NAMES[g_patch.lead_oct], fm1_ms);
            } else if (k == 3u) {
                int32_t nl = ((int32_t)g_patch.lead_voice + d) % (int32_t)LEAD_NVOICES;
                if (nl < 0) nl += (int32_t)LEAD_NVOICES;
                g_patch.lead_voice = (uint8_t)nl;
                ui_toast(LEAD_NAMES[g_patch.lead_voice], fm1_ms);
            }
            break;
        case PAGE_SEQ_3:
            if (k == 0u) {
                static const char *const MT[3] = { "MODE: SINGLE SLOT", "MODE: SONG CHAIN", "MODE: 4-SEC MAP" };
                int32_t nm = ((int32_t)g_seq_play_mode + d) % 3;
                if (nm < 0) nm += 3;
                g_seq_play_mode = (uint8_t)nm;
                if (g_seq_play_mode != SEQ_MODE_SLOT && gaze_seq_slots_mask() != 0u) g_user_seq_mode = 1u;
                ui_toast(MT[g_seq_play_mode], fm1_ms);
            } else if (k == 1u) {
                g_seq_backing = (d > 0) ? 1u : 0u;
                ui_toast(g_seq_backing ? "SEQ + BACKING BAND" : "SEQ: SOLO MODE", fm1_ms);
            } else if (k == 2u) {
                if (d > 0) {
                    gaze_seq_chain_push(g_seq_slot_idx);
                    ui_toast("ADDED TO CHAIN", fm1_ms);
                } else {
                    gaze_seq_chain_pop();
                    ui_toast("REMOVED LAST", fm1_ms);
                }
            } else if (k == 3u) {
                g_seq_chain_len = 0u;
                g_seq_chain_pos = 0u;
                ui_toast("CHAIN CLEARED", fm1_ms);
            }
            g_ui.dirty_mask |= 15u;
            break;
        case PAGE_SEQ_4: {
            static const char *const SL[4] = { "INTRO: ", "VERSE: ", "WALL!: ", "HAZE: " };
            int32_t nm = ((int32_t)g_seq_sec_map[k & 3u] + d) % 9;
            if (nm < 0) nm += 9;
            g_seq_sec_map[k & 3u] = (uint8_t)nm;
            g_seq_play_mode = SEQ_MODE_SECTIONS;
            if (gaze_seq_slots_mask() != 0u) g_user_seq_mode = 1u;
            {
                char tb[20]; tb[0] = 0;
                ui_str_cat(tb, SL[k & 3u], sizeof tb);
                if (nm < 8) {
                    char s[3] = { 'S', (char)('1' + nm), 0 };
                    ui_str_cat(tb, s, sizeof tb);
                } else {
                    ui_str_cat(tb, "AUTO", sizeof tb);
                }
                ui_toast(tb, fm1_ms);
            }
            g_ui.dirty_mask |= 15u;
            break;
        }
        case PAGE_ARP:
            if (k == 0u) g_patch.strum      = clamp_u8(g_patch.strum + step, 0, 100);
            if (k == 1u) g_patch.chord_mode = clamp_u8((int32_t)g_patch.chord_mode + d, 0, (int32_t)CHORD_NMODES - 1);
            if (k == 2u) g_patch.arp_mode   = clamp_u8((int32_t)g_patch.arp_mode + d, 0, (int32_t)ARP_NMODES - 1);
            if (k == 3u) g_patch.swing      = clamp_u8(g_patch.swing + step, 0, 100);
            break;
        case PAGE_ARP_2: {
            /* Write Your Own 4-Bar Custom Chord Progression */
            static const char *const CN[8] = { "I add9", "ii m9", "iii m9", "IV maj7", "V sus4", "vi m11", "bVII 6/9", "I maj9" };
            int32_t nc = ((int32_t)g_custom_prog[k & 3u] + d) & 7;
            g_custom_prog[k & 3u] = (uint8_t)nc;
            g_custom_prog_on = 1u;
            g_song.preset_song = 255u;
            {
                char tb[20];
                tb[0] = 'B'; tb[1] = (char)('1' + (k & 3u)); tb[2] = ':'; tb[3] = ' '; tb[4] = 0;
                ui_str_cat(tb, CN[nc], sizeof tb);
                ui_toast(tb, fm1_ms);
            }
            break;
        }
        case PAGE_GLO_2:
            if (k == 0u) {
                g_stereo_width = clamp_u8((int32_t)g_stereo_width + step * 2, 0, 100);
                {
                    char tb[20], nb[8];
                    tb[0] = 0;
                    ui_str_cat(tb, "WIDTH: ", sizeof tb);
                    ui_fmt_u(nb, g_stereo_width);
                    ui_str_cat(tb, nb, sizeof tb);
                    ui_str_cat(tb, "%", sizeof tb);
                    ui_toast(tb, fm1_ms);
                }
            } else if (k == 1u) {
                g_live_lead_mode = (d > 0) ? 1u : 0u;
                if (g_live_lead_mode) g_lead.gate = 0u;
                ui_toast(g_live_lead_mode ? "LIVE LEAD: ON" : "LIVE LEAD: OFF", fm1_ms);
            } else if (k == 2u) {
                if (d > 0) g_punch_fx |= PUNCH_FEEDBACK; else g_punch_fx &= ~PUNCH_FEEDBACK;
                ui_toast((g_punch_fx & PUNCH_FEEDBACK) ? "FEEDBACK: ON" : "FEEDBACK: OFF", fm1_ms);
            } else if (k == 3u) {
                static const char *const SN[4] = { "SCENE: AUTO", "SCENE: VERSE", "SCENE: WALL!", "SCENE: BRIDGE" };
                int32_t ns = ((int32_t)g_song.scene + d) & 3;
                gaze_apply_scene((uint8_t)ns);
                ui_toast(SN[ns], fm1_ms);
            }
            break;
        default: /* PAGE_GLO */
            if (k == 0u) g_patch.wall_lvl = clamp_u8(g_patch.wall_lvl + step, 0, 100);
            if (k == 1u) g_patch.bass_lvl = clamp_u8(g_patch.bass_lvl + step, 0, 100);
            if (k == 2u) g_ui.midi_ch     = clamp_u8((int32_t)g_ui.midi_ch + d, 0, 16);
            if (k == 3u) g_patch.fx_order = (d > 0) ? 1u : 0u;
            break;
    }
    g_ui.dirty_mask |= 6u; /* redraw center + knobs */
}

static void gaze_save_flash(void)
{
    uint32_t i;
    g_store.version = 9u;
    g_store.preset_idx = g_ui.preset_idx;
    g_store.oct = g_ui.oct;
    g_store.midi_ch = g_ui.midi_ch;
    g_store.gen_mode = g_song.gen_mode;
    g_store.evolve_on = g_song.evolve_on;
    g_store.stereo_width = g_stereo_width;
    g_store.custom_prog_on = g_custom_prog_on;
    for (i = 0u; i < 4u; i++) g_store.custom_prog[i] = g_custom_prog[i];
    g_store.seq_slot_idx = g_seq_slot_idx & 7u;
    for (i = 0u; i < GAZE_NSEQ_SLOTS; i++) g_store.seq_slots[i] = g_seq_slots[i];
    g_store.seq_play_mode = g_seq_play_mode % 3u;
    g_store.seq_backing = g_seq_backing ? 1u : 0u;
    g_store.seq_chain_len = g_seq_chain_len > GAZE_SEQ_CHAIN_MAX ? GAZE_SEQ_CHAIN_MAX : g_seq_chain_len;
    for (i = 0u; i < GAZE_SEQ_CHAIN_MAX; i++) g_store.seq_chain[i] = g_seq_chain[i] & 7u;
    for (i = 0u; i < 4u; i++) g_store.seq_sec_map[i] = g_seq_sec_map[i] <= 8u ? g_seq_sec_map[i] : 8u;
    g_store.patch = g_patch;
    settings_save(&g_store, sizeof g_store);
    g_flash_dirty = 0u;
}

static void gaze_app_init(void)
{
    uint32_t i;
    dsp_clear_fx();
    for (i = 0u; i < GAZE_NV; i++) {
        g_voices[i].gate = 0u;
        g_voices[i].env = 0;
        g_voices[i].env_st = ENV_OFF;
    }
    g_song.gen_mode = GEN_GAZE;
    g_song.evolve_on = 1u;
    g_ui.page = PAGE_HOME;
    g_ui.oct = 0;
    g_ui.midi_ch = 0;
    g_ui.sel_held = 0;
    g_ui.toast_until_ms = 0;
    g_prev_keys = 0u;
    g_punch_fx = 0u;
    g_fx_bypass = 0u;
    g_song.scene = 0u;
    g_tape_speed_q16 = 65536;
    g_whammy_target = 0;
    g_whammy_cur = 0;

    /* Load saved settings from flash if valid, otherwise boot into a random preset song! */
    /* v0.95 appended drum_groove & drum_fill to the patch: a v0.9 save (2 bytes shorter) still loads */
    int st_ok = (settings_load(&g_store, sizeof g_store) == 0 && g_store.version == 9u);
    if (!st_ok && settings_load(&g_store, sizeof g_store - 2u) == 0 && g_store.version == 8u) {
        g_store.patch.drum_groove = GRV_AUTO;
        g_store.patch.drum_fill = FILL_PHRASE;
        st_ok = 1;
    }
    if (st_ok && g_store.preset_idx < GAZE_NPRESETS) {
        g_ui.preset_idx = g_store.preset_idx;
        g_ui.oct = (g_store.oct < -2 || g_store.oct > 2) ? 0 : g_store.oct;
        g_ui.midi_ch = g_store.midi_ch > 16u ? 0u : g_store.midi_ch;
        g_song.gen_mode = g_store.gen_mode % GEN_NMODES;
        g_song.evolve_on = g_store.evolve_on ? 1u : 0u;
        g_stereo_width = g_store.stereo_width <= 100u ? g_store.stereo_width : 75u;
        g_custom_prog_on = g_store.custom_prog_on ? 1u : 0u;
        for (i = 0u; i < 4u; i++) g_custom_prog[i] = g_store.custom_prog[i] & 7u;
        g_seq_slot_idx = g_store.seq_slot_idx & 7u;
        for (i = 0u; i < GAZE_NSEQ_SLOTS; i++) g_seq_slots[i] = g_store.seq_slots[i];
        g_seq_play_mode = g_store.seq_play_mode % 3u;
        g_seq_backing = g_store.seq_backing ? 1u : 0u;
        g_seq_chain_len = g_store.seq_chain_len > GAZE_SEQ_CHAIN_MAX ? GAZE_SEQ_CHAIN_MAX : g_store.seq_chain_len;
        for (i = 0u; i < GAZE_SEQ_CHAIN_MAX; i++) g_seq_chain[i] = g_store.seq_chain[i] & 7u;
        for (i = 0u; i < 4u; i++) g_seq_sec_map[i] = g_store.seq_sec_map[i] <= 8u ? g_store.seq_sec_map[i] : 8u;
        g_patch = g_store.patch;
        g_patch.drum_groove %= GRV_NMODES;
        g_patch.drum_fill %= FILL_NMODES;
        song_compose(g_patch.style, g_patch.seed, g_patch.root_key);
    } else {
#ifdef DINGHY_WASM
        gaze_load_preset_song(0u); /* Web app picks random preset song on startup */
#else
        uint32_t t_ent = fm1_ticks();
        gaze_load_preset_song((t_ent ^ (t_ent >> 5) ^ (t_ent >> 11)) % GAZE_NSONGS);
#endif
    }

#if BOARD_SMK37
    smk_pad_events = 1;
#endif

#ifndef DINGHY_WASM
    ui_boot_splash();
    {
        uint32_t t0 = fm1_ticks();
        while ((uint32_t)(fm1_ticks() - t0) < 1800u * 1000u * FM1_TICKS_PER_US) {
            fm1_wdt_feed();
            if (fm1_in.notes || fm1_in.buttons) break;
        }
    }
    gaze_batt_poll(fm1_ms, 1);
#endif
    lcd_fill(0u, 0u, 240u, 240u, CG_BG);
    g_ui.dirty_mask = 15u;
    g_lit_live_drawn = 0xFFFFFFFFu;
    g_lit_song_drawn = 0xFFFFFFFFu;
}

static uint32_t g_last_input_ms = 0u;
static uint8_t  g_screensaver = 0u;
static uint32_t g_ss_anim_ms = 0u;

static void gaze_app_step(void)
{
    uint32_t keys, down, up, b, rel, k;
    uint32_t live_lit = 0u, song_lit = 0u;
    uint32_t out_ch = g_ui.midi_ch ? (uint32_t)(g_ui.midi_ch - 1u) : 0u;
    uint32_t base = (uint32_t)(53 + 12 * (int32_t)g_ui.oct);
    int32_t e;
    uint32_t now = fm1_ms;

#ifndef DINGHY_WASM
    gaze_batt_poll(now, 0);
    {
        uint32_t enc_moved = 0u;
        for (k = 0u; k < FM1_NENC; k++) if (fm1_in.enc_steps[k] != 0) enc_moved = 1u;
        if (fm1_in.notes || fm1_in.buttons || enc_moved) {
            g_last_input_ms = now;
            if (g_screensaver) {
                g_screensaver = 0u;
                lcd_fill(0u, 0u, 240u, 240u, CG_BG);
                g_ui.dirty_mask = 15u;
                g_lit_live_drawn = 0xFFFFFFFFu;
                g_lit_song_drawn = 0xFFFFFFFFu;
            }
        } else if (!g_screensaver && (uint32_t)(now - g_last_input_ms) >= 120000u) {
            g_screensaver = 1u;
            lcd_fill(0u, 0u, 240u, 240u, CG_BG);
            g_ss_anim_ms = 0u;
        }
    }
#endif

    /* 1) Read 27 silicone keys (or SEL + lower keys = SLOOP Live Punch-In FX!) */
    keys = fm1_in.notes;
#ifdef FM1_LIVE_SUPPORT
    keys |= g_live.rem_keys;
#endif
    down = (keys & ~g_prev_keys) | fm1_input_note_edges();
    up   = (g_prev_keys & ~keys) | (down & ~keys);
    g_prev_keys = keys;

#ifdef FM1_LIVE_SUPPORT
    g_ui.sel_held = ((fm1_in.buttons | g_live.rem_btns) >> BTN_SEL) & 1u;
#else
    g_ui.sel_held = (fm1_in.buttons >> BTN_SEL) & 1u;
#endif
    if (g_ui.sel_held) {
        /* Hold SEL + lower 6 keys (F3..A#3) for momentary Punch-In FX,
         * SEL + B3 (key 6) to toggle latched Cloud Freeze,
         * or SEL + upper keys (C4..B4, keys 7..18) to transpose the song key live! */
        uint32_t latch_bits = g_punch_fx & (PUNCH_FEEDBACK | PUNCH_FREEZE);
        if (down & (1u << 6)) {
            latch_bits ^= PUNCH_FREEZE;
            ui_toast((latch_bits & PUNCH_FREEZE) ? "CLOUD FREEZE ON" : "CLOUD FREEZE OFF", now);
            g_ui.dirty_mask |= 10u;
        }
        uint32_t new_pfx = (keys & 63u) | latch_bits;
        if (new_pfx != g_punch_fx) {
            g_punch_fx = new_pfx;
            g_ui.dirty_mask |= 2u;
        }
        for (k = 7u; k < 19u; k++) {
            if (down >> k & 1u) {
                g_patch.root_key = (uint8_t)((53u + k) % 12u);
                song_compose(g_patch.style, g_patch.seed, g_patch.root_key);
                ui_toast("KEY TRANSPOSED", now);
                g_ui.dirty_mask |= 15u;
            }
        }
    } else {
        uint32_t latch_bits = g_punch_fx & (PUNCH_FEEDBACK | PUNCH_FREEZE);
        if (g_punch_fx != latch_bits) { g_punch_fx = latch_bits; g_ui.dirty_mask |= 2u; }
        for (k = 0u; k < 27u; k++) {
#if BOARD_SMK37
            uint32_t vel = fm1_in.key_vel[SMK_KEY_F3 + k];
#else
            uint32_t vel = 104u;
#endif
            if (down >> k & 1u) {
                g_held_notes[k] = (uint8_t)(base + k);
                gaze_live_key_on(g_held_notes[k], vel);
                midi_send(0x90u | out_ch, g_held_notes[k], vel);
            }
            if (up >> k & 1u) {
                gaze_live_key_off(g_held_notes[k]);
                midi_send(0x80u | out_ch, g_held_notes[k], 0u);
            }
        }
    }

#if BOARD_SMK37
    while ((e = smk_extkey_take()) >= 0) {
        uint32_t key = (uint32_t)e >> 8, vel = (uint32_t)e & 127u;
        if (key >= FM1_NKEY) continue;
        if (vel) { g_ext_note[key] = (uint8_t)(base + key - SMK_KEY_F3); gaze_live_key_on(g_ext_note[key], vel); midi_send(0x90u | out_ch, g_ext_note[key], vel); }
        else if (g_ext_note[key]) { gaze_live_key_off(g_ext_note[key]); midi_send(0x80u | out_ch, g_ext_note[key], 0u); g_ext_note[key] = 0; }
    }
    while ((e = smk_pad_take()) >= 0) {
        uint32_t pad = ((uint32_t)e >> 8) & 15u, vel = (uint32_t)e & 127u;
        uint32_t w = pad < 8u ? pad + 8u : pad - 8u;
        if (vel) { g_pad_note[pad] = (uint8_t)(base + SMK_WHITE[w]); gaze_live_key_on(g_pad_note[pad], vel); midi_send(0x90u | out_ch, g_pad_note[pad], vel); }
        else if (g_pad_note[pad]) { gaze_live_key_off(g_pad_note[pad]); midi_send(0x80u | out_ch, g_pad_note[pad], 0u); g_pad_note[pad] = 0; }
    }
    {
        int32_t bd = smk_pw_bend(&g_smk_wheel, fm1_in.wheel[0], now);
        g_bend_q16 = (uint32_t)(65536 + ((bd * 3785) >> 12) + ((((bd * bd) >> 12) * 109) >> 12));
    }
#endif

    /* 2) Read 14 tactile panel buttons */
    {
        static uint32_t s_oct_up_ms = 0u;
        static uint8_t  s_oct_up_held = 0u;
        static uint8_t  s_oct_up_fired = 0u;
        b = fm1_input_edges(&rel);
#ifdef FM1_LIVE_SUPPORT
        {
            uint16_t rem_rel = 0u;
            b |= fm1_live_take_btn_edges(&rem_rel);
            rel |= rem_rel;
        }
#endif
        if (b & (1u << BTN_OCT_DOWN)) {
            if (g_rec_armed && !g_rec_chord_mode && !g_song.playing) {
                gaze_seq_backspace();
                ui_toast("STEP: UNDO", now);
                g_ui.dirty_mask |= 10u;
            } else if (g_ui.oct > -2) {
                g_ui.oct--;
                g_ui.dirty_mask |= 8u;
            }
        }
        /* OCT+: quick tap = Octave +1, long-press (~0.45s) = Generate New Song! */
        if (b & (1u << BTN_OCT_UP)) {
            s_oct_up_ms = now;
            s_oct_up_held = 1u;
            s_oct_up_fired = 0u;
        }
        if (s_oct_up_held && ((fm1_in.buttons >> BTN_OCT_UP) & 1u) && !s_oct_up_fired && (now - s_oct_up_ms >= 450u)) {
            s_oct_up_fired = 1u;
            g_rec_armed = 0u;
            song_mutate();
            if (!g_song.playing) song_start();
            ui_toast("NEW SHOEGAZE SONG!", now);
            g_ui.dirty_mask |= 15u;
        }
        if (rel & (1u << BTN_OCT_UP)) {
            if (!s_oct_up_fired && g_ui.oct < 2) { g_ui.oct++; g_ui.dirty_mask |= 8u; }
            s_oct_up_held = 0u;
        }
    }
    if (g_ui.sel_held && (b & ((1u << BTN_HOME) | (1u << BTN_FX) | (1u << BTN_ENV) | (1u << BTN_LFO)))) {
        uint8_t sc = (b & (1u << BTN_HOME)) ? 0u : (b & (1u << BTN_FX)) ? 1u : (b & (1u << BTN_ENV)) ? 2u : 3u;
        static const char *const SC_MSG[4] = {"SCENE: AUTO FORM", "SCENE: VERSE", "SCENE: WALL!", "SCENE: BRIDGE"};
        gaze_apply_scene(sc);
        ui_toast(SC_MSG[sc], now);
        g_ui.dirty_mask |= 15u;
    } else {
        if (b & (1u << BTN_HOME)) {
            g_ui.page = (g_ui.page == PAGE_HOME) ? PAGE_HOME_2 : PAGE_HOME;
            g_ui.dirty_mask |= 7u;
        }
        if (b & (1u << BTN_FX))   {
            g_ui.page = (g_ui.page == PAGE_FX_A)    ? PAGE_FX_B
                      : (g_ui.page == PAGE_FX_B)    ? PAGE_FX_C
                      : (g_ui.page == PAGE_FX_C)    ? PAGE_FX_BYP1
                      : PAGE_FX_A;
            g_ui.dirty_mask |= 7u;
        }
        if (b & (1u << BTN_ENV))  { g_ui.page = PAGE_ENV;  g_ui.dirty_mask |= 7u; }
        if (b & (1u << BTN_LFO))  { g_ui.page = PAGE_LFO;  g_ui.dirty_mask |= 7u; }
    }
    if (b & (1u << BTN_EDIT)) { g_ui.page = PAGE_EDIT; g_ui.dirty_mask |= 7u; }
    if (b & (1u << BTN_SEQ))  {
        g_ui.page = (g_ui.page == PAGE_SEQ)   ? PAGE_SEQ_2
                  : (g_ui.page == PAGE_SEQ_2) ? PAGE_SEQ_3
                  : (g_ui.page == PAGE_SEQ_3) ? PAGE_SEQ_4
                  : PAGE_SEQ;
        g_ui.dirty_mask |= 7u;
    }
    if (b & (1u << BTN_ARP))  {
        if (g_rec_armed && !g_rec_chord_mode && !g_song.playing) {
            gaze_seq_record_tie();
            ui_toast("STEP: TIE", now);
            g_ui.dirty_mask |= 10u;
        } else {
            g_ui.page = (g_ui.page == PAGE_ARP)   ? PAGE_ARP_2
                      : (g_ui.page == PAGE_ARP_2) ? PAGE_FX_PADS
                      : PAGE_ARP;
            g_ui.dirty_mask |= 7u;
        }
    }
    if (b & (1u << BTN_GLO))  { g_ui.page = (g_ui.page == PAGE_GLO) ? PAGE_GLO_2 : PAGE_GLO; g_ui.dirty_mask |= 7u; }

    /* PLAY: Start/Stop Generative Shoegaze Song (auto-disarms step-rec and plays recorded sequence!) */
    if (b & (1u << BTN_PLAY)) {
        if (g_song.playing) {
            g_rec_armed = 0u;
            song_stop();
            ui_toast("SONG STOPPED", now);
        } else {
            g_rec_armed = 0u;
            song_start();
            const char *msg = "GENERATIVE GAZE ON";
            if (g_user_seq_mode) {
                if (g_seq_play_mode == SEQ_MODE_CHAIN && g_seq_chain_len > 0u)
                    msg = g_seq_backing ? "CHAIN + BAND" : "PLAYING SONG CHAIN";
                else if (g_seq_play_mode == SEQ_MODE_SECTIONS)
                    msg = "4-SEC SEQ SONG";
                else
                    msg = g_seq_backing ? "SEQUENCE + BAND" : "PLAYING SEQUENCE";
            }
            ui_toast(msg, now);
        }
        g_ui.dirty_mask |= 15u;
    }

    /* REC: Arm/Disarm Sequencer Recording (Step-Seq when stopped, Live Overdub when playing, 4-Bar Chords on MYCH!) */
    if (b & (1u << BTN_REC)) {
        if (g_rec_armed) {
            g_rec_armed = 0u;
            g_lead.gate = 0u;
            ui_toast("REC STOPPED", now);
        } else {
            g_rec_armed = 1u;
            g_rec_chord_mode = (g_ui.page == PAGE_ARP_2) ? 1u : 0u;
            g_rec_chord_slot = 0u;
            g_rec_step = 0u;
            g_rec_len = 0u;
            g_rec_cleared = 0u;
            g_lead.gate = 0u;
            ui_toast(g_rec_chord_mode ? "REC: PLAY 4 CHORDS"
                   : (g_song.playing ? "LIVE REC: PLAY KEYS" : "STEP REC: PLAY KEYS"), now);
        }
        g_ui.dirty_mask |= 15u;
    }

    /* SEL tap (on release when no punch-in used): insert REST in step-rec, Tap Tempo / EVOLVE on SEQ, FX routing */
    if (rel & (1u << BTN_SEL)) {
        static uint32_t s_tap_ms = 0u;
        if (g_rec_armed && !g_rec_chord_mode && !g_song.playing) {
            if (!g_rec_cleared) {
                uint32_t bb, ss;
                for (bb = 0u; bb < 4u; bb++)
                    for (ss = 0u; ss < 16u; ss++) { g_song.lead_a[bb][ss] = LEAD_REST; g_song.lead_b[bb][ss] = LEAD_REST; }
                g_rec_cleared = 1u;
            }
            g_rec_step = (uint8_t)((g_rec_step + 1u) & 31u);
            if (g_rec_len < 32u) g_rec_len++;
            g_user_seq_mode = 1u;
            gaze_seq_save_slot(g_seq_slot_idx);
            ui_toast("STEP: REST", now);
            g_ui.dirty_mask |= 10u;
        } else if (g_ui.page == PAGE_SEQ) {
            uint32_t dt = now - s_tap_ms;
            s_tap_ms = now;
            if (dt >= 350u && dt <= 1200u) {
                uint32_t nbpm = 60000u / dt;
                g_patch.bpm = clamp_u8((int32_t)nbpm, 60, 160);
                char tb[20], num[8];
                tb[0] = 0; ui_str_cat(tb, "TAP BPM: ", sizeof tb);
                ui_fmt_u(num, g_patch.bpm); ui_str_cat(tb, num, sizeof tb);
                ui_toast(tb, now);
                g_ui.dirty_mask |= 15u;
            } else {
                g_song.evolve_on = g_song.evolve_on ? 0u : 1u;
                ui_toast(g_song.evolve_on ? "EVOLVE: ON" : "EVOLVE: OFF", now);
                g_ui.dirty_mask |= 10u;
            }
        } else if (g_ui.page == PAGE_FX_A || g_ui.page == PAGE_FX_B) {
            g_patch.fx_order = g_patch.fx_order ? 0u : 1u;
            ui_toast(g_patch.fx_order ? "POST-FUZZ (INDIE)" : "PRE-FUZZ (WASH)", now);
            g_ui.dirty_mask |= 14u;
        } else if (g_ui.page == PAGE_FX_C) {
            g_patch.trem_shape = (uint8_t)((g_patch.trem_shape + 1u) % TREM_NMODES);
            ui_toast(TREM_NAMES[g_patch.trem_shape], now);
            g_ui.dirty_mask |= 14u;
        }
    }

    /* SAVE: Persist current shoegaze patch + song settings to FM-1 flash */
    if (b & (1u << BTN_SAVE)) {
        g_flash_dirty = 1u;
        g_flash_dirty_ms = now;
        if (gaze_is_quiet()) {
            gaze_save_flash();
            ui_toast("SAVED TO FLASH", now);
        } else {
            ui_toast("WILL SAVE ON STOP", now);
        }
    }
    if (g_flash_dirty && gaze_is_quiet() && (now - g_flash_dirty_ms > 200u)) {
        gaze_save_flash();
        ui_toast("SAVED TO FLASH", now);
    }

    /* 3) Read 7 rotary encoders (physical + Big Screen remote panel) */
    {
        int8_t sr_knob_idx = -1;
        uint8_t prev_page = g_ui.page;
        uint8_t prev_preset = g_ui.preset_idx;
        int32_t pe;

        pe = fm1_enc_take(ENC_PRESETS);
#ifdef FM1_LIVE_SUPPORT
        fm1_live_po_knob(6u, pe);
        e = pe + fm1_live_take_enc(6u);
#else
        e = pe;
#endif
        if (e != 0) {
            int32_t np = ((int32_t)g_ui.preset_idx + e) % (int32_t)GAZE_NPRESETS;
            if (np < 0) np += (int32_t)GAZE_NPRESETS;
            gaze_load_preset((uint32_t)np);
        }

        pe = fm1_enc_take(ENC_ALGORITHM);
#ifdef FM1_LIVE_SUPPORT
        fm1_live_po_knob(5u, pe);
        e = pe + fm1_live_take_enc(1u);
#else
        e = pe;
#endif
        if (e != 0) {
            if (g_ui.page == PAGE_SEQ) {
                /* On SEQ page, ALGO encoder changes Song Key (C..B) */
                int32_t nk = ((int32_t)g_patch.root_key + e) % 12;
                if (nk < 0) nk += 12;
                g_patch.root_key = (uint8_t)nk;
                song_compose(g_patch.style, g_patch.seed, g_patch.root_key);
                g_ui.dirty_mask |= 15u;
#ifdef FM1_LIVE_SUPPORT
                fm1_live_sr_knob("KEY", NOTE_NAMES[g_patch.root_key % 12u], now);
#endif
            } else if (g_ui.page == PAGE_FX_C) {
                /* On GTR+ page, ALGO encoder adjusts Reverse Reverb Time (109..345 ms) */
                g_patch.rev_time = clamp_u8((int32_t)g_patch.rev_time + e * 3, 0, 100);
                g_ui.dirty_mask |= 6u;
#ifdef FM1_LIVE_SUPPORT
                { char nb[8]; ui_fmt_u(nb, g_patch.rev_time); fm1_live_sr_knob("REV TIME", nb, now); }
#endif
            } else {
                /* On Synth pages, ALGO encoder selects FM Algorithm 1..8! */
                int32_t na = ((int32_t)g_patch.algo + e) & 7;
                g_patch.algo = (uint8_t)na;
                g_ui.dirty_mask |= 6u;
#ifdef FM1_LIVE_SUPPORT
                { char nb[8]; ui_fmt_u(nb, (uint32_t)g_patch.algo + 1u); fm1_live_sr_knob("ALGO", nb, now); }
#endif
            }
        }

        pe = fm1_enc_take(ENC_SELECT);
#ifdef FM1_LIVE_SUPPORT
        fm1_live_po_knob(4u, pe);
        e = pe + fm1_live_take_enc(0u);
#else
        e = pe;
#endif
        if (e != 0) {
            if (g_ui.page == PAGE_SEQ) {
                /* On SEQ page, SELECT cycles Tessera-inspired Generator (GAZE/EUCLID/MARKOV/TURING/DRIFT/ANSWER) */
                int32_t ng = ((int32_t)g_song.gen_mode + e) % (int32_t)GEN_NMODES;
                if (ng < 0) ng += (int32_t)GEN_NMODES;
                g_song.gen_mode = (uint8_t)ng;
                song_compose(g_patch.style, g_patch.seed, g_patch.root_key);
                g_ui.dirty_mask |= 7u;
#ifdef FM1_LIVE_SUPPORT
                fm1_live_sr_knob("GEN", GEN_NAMES[g_song.gen_mode % GEN_NMODES], now);
#endif
            } else {
                /* Elsewhere, SELECT cycles pages smoothly */
                int32_t np = ((int32_t)g_ui.page + e) % (int32_t)PAGE_COUNT;
                if (np < 0) np += (int32_t)PAGE_COUNT;
                g_ui.page = (uint8_t)np;
                g_ui.dirty_mask |= 7u;
            }
        }

        {
            static const uint8_t K_ENC[4] = { ENC_KNOB1, ENC_KNOB2, ENC_KNOB3, ENC_KNOB4 };
            uint32_t ki;
            for (ki = 0u; ki < 4u; ki++) {
                pe = fm1_enc_take(K_ENC[ki]);
#ifdef FM1_LIVE_SUPPORT
                fm1_live_po_knob((uint8_t)ki, pe);
                e = pe + fm1_live_take_enc((uint8_t)(2u + ki));
#else
                e = pe;
#endif
                if (e != 0) {
                    gaze_turn_knob(ki, e);
                    sr_knob_idx = (int8_t)ki;
                }
            }
        }

        /* 4) Pump MIDI in */
        gaze_midi_in();

        /* 5) Update LEDs for keys & 14 buttons */
        base = (uint32_t)(53 + 12 * (int32_t)g_ui.oct);
        for (k = 0u; k < GAZE_NV; k++) {
            if (g_voices[k].gate && g_voices[k].note >= base && g_voices[k].note < base + 27u) {
                uint32_t bit = 1u << (g_voices[k].note - base);
                if (g_voices[k].is_song) song_lit |= bit;
                else                     live_lit |= bit;
            }
        }
        for (k = 0u; k < 27u; k++) {
            fm1_led_key(KEY_LED(k), (live_lit >> k) & 1u);
            fm1_led_key_glow(KEY_LED(k), (song_lit >> k) & 1u);
        }
        {
            uint16_t b_lit = 0u, b_glow = 0u;
            int on_oct_d = g_ui.oct < 0;
            int on_oct_u = g_ui.oct > 0;
            int on_home  = g_ui.page == PAGE_HOME || g_ui.page == PAGE_HOME_2;
            int on_fx    = g_ui.page == PAGE_FX_A || g_ui.page == PAGE_FX_B || g_ui.page == PAGE_FX_C ||
                           g_ui.page == PAGE_FX_BYP1 || g_ui.page == PAGE_FX_BYP2;
            int on_env   = g_ui.page == PAGE_ENV;
            int on_lfo   = g_ui.page == PAGE_LFO;
            int on_edit  = g_ui.page == PAGE_EDIT;
            int on_seq   = g_ui.page == PAGE_SEQ || g_ui.page == PAGE_SEQ_2 || g_ui.page == PAGE_SEQ_3 || g_ui.page == PAGE_SEQ_4;
            int on_arp   = g_ui.page == PAGE_ARP || g_ui.page == PAGE_ARP_2 || g_ui.page == PAGE_FX_PADS;
            int on_glo   = g_ui.page == PAGE_GLO || g_ui.page == PAGE_GLO_2;
            int on_sel   = g_ui.sel_held || g_punch_fx != 0u;
            int on_play  = g_song.playing && (g_song.beat_flash > 0u);
            int gl_play  = g_song.playing != 0u;
            int on_rec   = g_rec_armed && (!g_song.playing || g_song.beat_flash == 0u);
            int gl_rec   = g_rec_armed != 0u;
            int on_save  = g_flash_dirty != 0u;

            fm1_led_key(BTN_OCT_DOWN, on_oct_d);
            fm1_led_key(BTN_OCT_UP,   on_oct_u);
            fm1_led_key(BTN_HOME,     on_home);
            fm1_led_key(BTN_FX,       on_fx);
            fm1_led_key(BTN_ENV,      on_env);
            fm1_led_key(BTN_LFO,      on_lfo);
            fm1_led_key(BTN_EDIT,     on_edit);
            fm1_led_key(BTN_SEQ,      on_seq);
            fm1_led_key(BTN_ARP,      on_arp);
            fm1_led_key(BTN_GLO,      on_glo);
            fm1_led_key(BTN_SEL,      on_sel);
            fm1_led_key(BTN_PLAY,     on_play);
            fm1_led_key_glow(BTN_PLAY, gl_play);
            fm1_led_key(BTN_REC,      on_rec);
            fm1_led_key_glow(BTN_REC,  gl_rec);
            fm1_led_key(BTN_SAVE,     on_save);

#if !BOARD_SMK37 && defined(FM1_LIVE_SUPPORT)
            if (on_oct_d) b_lit |= (uint16_t)(1u << 0);
            if (on_oct_u) b_lit |= (uint16_t)(1u << 1);
            if (on_fx)    b_lit |= (uint16_t)(1u << 2);
            if (on_sel)   b_lit |= (uint16_t)(1u << 3);
            if (on_env)   b_lit |= (uint16_t)(1u << 4);
            if (on_lfo)   b_lit |= (uint16_t)(1u << 5);
            if (on_edit)  b_lit |= (uint16_t)(1u << 6);
            if (on_glo)   b_lit |= (uint16_t)(1u << 7);
            if (on_home)  b_lit |= (uint16_t)(1u << 8);
            if (on_save)  b_lit |= (uint16_t)(1u << 9);
            if (on_arp)   b_lit |= (uint16_t)(1u << 10);
            if (on_seq)   b_lit |= (uint16_t)(1u << 11);
            if (on_play)  b_lit |= (uint16_t)(1u << 12);
            if (on_rec)   b_lit |= (uint16_t)(1u << 13);
            if (gl_play)  b_glow |= (uint16_t)(1u << 12);
            if (gl_rec)   b_glow |= (uint16_t)(1u << 13);
            {
                uint8_t want_full = 0u, want_where = 0u;
                fm1_live_tick(now, (uint16_t)fm1_in.buttons, fm1_in.notes, g_ui.oct,
                              g_master_7bit, live_lit, song_lit, b_lit, b_glow,
                              &want_full, &want_where);
                if (want_full) {
                    g_screensaver = 0u;
                    g_ui.dirty_mask = 15u;
                }
                if (want_where) {
                    char wb[220];
                    if (g_ui.dirty_mask & 4u) { ui_draw_knobs(); g_ui.dirty_mask &= ~4u; }
                    ui_format_where(wb, sizeof wb);
                    fm1_live_sr_say(1u, wb);
                }
            }
#else
            (void)b_lit; (void)b_glow;
#endif
        }

#if BOARD_SMK37
        for (k = 0u; k < 16u; k++) {
            uint32_t w = k < 8u ? k + 8u : k - 8u;
            uint32_t on_l = (live_lit >> SMK_WHITE[w]) & 1u;
            uint32_t on_s = (song_lit >> SMK_WHITE[w]) & 1u;
            padled_set(k, on_l ? 220 : on_s ? 140 : 12, on_l ? 90 : on_s ? 24 : 3, on_l ? 140 : on_s ? 68 : 8);
        }
        padled_flush();
#endif

        /* 6) Periodic animation & song-change dirty checks (throttled ~15 fps for snappy SPI!) */
        if (g_song.playing != g_last_song_play || g_song.section != g_last_song_sec ||
            (g_song.beat_flash > 0u) != g_last_beat_flash) {
            g_last_song_play = g_song.playing;
            g_last_song_sec = g_song.section;
            g_last_beat_flash = (g_song.beat_flash > 0u) ? 1u : 0u;
            g_ui.dirty_mask |= 3u;
        }
        if (g_song.chord_idx != g_last_song_chord) {
            g_last_song_chord = g_song.chord_idx;
            g_ui.dirty_mask |= 2u;
        }
        if (live_lit != g_lit_live_drawn || song_lit != g_lit_song_drawn) {
            g_lit_live_drawn = live_lit;
            g_lit_song_drawn = song_lit;
            g_ui.dirty_mask |= 8u;
        }
        if (g_ui.toast_until_ms && now >= g_ui.toast_until_ms) {
            g_ui.toast_until_ms = 0u;
            g_ui.dirty_mask |= 8u;
        }
        /* Refresh live oscilloscope / VU meters / Whammy bar meter / Step-Seq playhead ~15 fps */
        if ((g_ui.page == PAGE_HOME || g_ui.page == PAGE_HOME_2 ||
             g_ui.page == PAGE_GLO  || g_ui.page == PAGE_GLO_2  ||
             g_ui.page == PAGE_FX_C || g_ui.page == PAGE_FX_PADS ||
             g_rec_armed || g_user_seq_mode) && (now - g_ui.last_anim_ms >= 66u)) {
            g_ui.last_anim_ms = now;
            g_ui.dirty_mask |= 2u;
        }

        /* 7) Redraw only dirty strips (or ambient oscilloscope screensaver when idle 2+ min) */
        g_idle_ok = 1u;
#ifndef DINGHY_WASM
        if (g_screensaver) {
            if (g_ss_anim_ms == 0u || (uint32_t)(now - g_ss_anim_ms) >= 80u) {
                g_ss_anim_ms = now;
                ui_draw_screensaver(now);
            }
            g_ui.dirty_mask = 0u;
        } else
#endif
        {
            if (g_ui.dirty_mask & 1u) ui_draw_header();
            if (g_ui.dirty_mask & 2u) ui_draw_center();
            if (g_ui.dirty_mask & 4u) ui_draw_knobs();
            if (g_ui.dirty_mask & 8u) ui_draw_keys(live_lit, song_lit, now);
            g_ui.dirty_mask = 0u;
        }
        g_idle_ok = 0u;

#ifdef FM1_LIVE_SUPPORT
        if (sr_knob_idx >= 0 && sr_knob_idx < 4 && g_sr_lbl[sr_knob_idx]) {
            fm1_live_sr_knob(g_sr_lbl[sr_knob_idx], g_sr_val[sr_knob_idx], now);
        } else if (g_ui.page != prev_page) {
            fm1_live_sr_say(1u, PAGE_NAMES[g_ui.page % PAGE_COUNT]);
        } else if (g_ui.preset_idx != prev_preset) {
            fm1_live_sr_say(1u, g_patch.name);
        }
#else
        (void)sr_knob_idx; (void)prev_page; (void)prev_preset;
#endif
    }
}

static void app_main(void)
{
    gaze_app_init();
    for (;;) {
        platform_poll();
        gaze_app_step();
    }
}

#ifdef DINGHY_WASM
WASM_EXPORT void wasm_select_preset(uint32_t idx) { gaze_load_preset(idx); }
WASM_EXPORT void wasm_cue_preset_song(uint32_t idx)
{
    gaze_load_preset_song(idx);
    g_ui.dirty_mask = 15u;
}
WASM_EXPORT void wasm_load_preset_song(uint32_t idx)
{
    gaze_load_preset_song(idx);
    if (!g_song.playing) song_start();
    else {
        g_song.bar = 0;
        g_song.step = 15;
        g_song.bar_step_pos = 15u;
        g_song.form_part = 0u;
        g_song.part_bar = 255u;
        song_enter_part();
        g_song.section = SEC_INTRO;
        g_song.samp_acc = 999999u;
    }
    g_ui.dirty_mask = 15u;
}
/* Jump to the first part of the song form with that section (HAZE: the bridge) */
WASM_EXPORT void wasm_jump_section(uint32_t sec)
{
    const gaze_form_t *f = &GAZE_FORMS[g_song.form_tpl % GAZE_NFORMS];
    uint32_t s = sec & 3u, i, pick = 0u;
    for (i = 0u; i < f->n; i++)
        if (f->p[i].sec == s && (s != SEC_HAZE || (f->p[i].flags & PART_BRIDGE))) { pick = i; break; }
    if (!g_song.playing) song_start();
    g_song.scene = 0u; /* return to AUTO progression from jumped section */
    g_song.form_part = (uint8_t)pick;
    g_song.part_bar = 255u;
    song_enter_part();
    g_song.bar = song_part_start_bar(g_song.form_part);
    g_song.step = 15u;
    g_song.bar_step_pos = 15u;
    g_song.section = (uint8_t)s;
    g_song.cur_prog_id = (s == SEC_WALL) ? g_song.prog_wall : (s == SEC_HAZE) ? g_song.prog_bridge : g_song.prog_verse;
    g_song.samp_acc = 999999u;
    g_ui.dirty_mask |= 15u;
}
WASM_EXPORT void wasm_set_custom_chord(uint32_t slot, uint32_t pal_idx)
{
    g_custom_prog[slot & 3u] = (uint8_t)(pal_idx & 7u);
    g_custom_prog_on = 1u;
    g_song.preset_song = 255u;
    g_ui.dirty_mask |= 15u;
}
WASM_EXPORT void wasm_set_custom_prog_on(uint32_t on)
{
    g_custom_prog_on = on ? 1u : 0u;
    if (g_custom_prog_on) g_song.preset_song = 255u;
    g_ui.dirty_mask |= 15u;
}
WASM_EXPORT void wasm_set_step(uint32_t row, uint32_t step, uint32_t val)
{
    uint32_t s = step & 15u;
    switch (row) {
        case 0u: g_song.strum_a[s] = g_song.strum_b[s] = (uint8_t)(val ? 3u : 0u); break;
        case 1u: g_song.bass_mask[s]  = (uint8_t)(val ? 1u : 0u); break;
        case 2u: g_song.drum_kick[s]  = (uint8_t)(val ? 116u : 0u); g_patch.drum_groove = GRV_AUTO; break;
        case 3u: g_song.drum_snare[s] = (uint8_t)(val ? 114u : 0u); g_patch.drum_groove = GRV_AUTO; break;
        case 4u: g_song.drum_hat[s]   = (uint8_t)(val ? 92u : 0u); g_patch.drum_groove = GRV_AUTO; break;
        default: break;
    }
    g_song.preset_song = 255u;
}
WASM_EXPORT uint32_t wasm_get_step_mask(uint32_t row)
{
    uint32_t m = 0u, s;
    if (row >= 2u && (g_patch.drum_groove % GRV_NMODES) != GRV_AUTO) {
        /* a chosen groove: show what the drummer plays in this section (the verse when stopped) */
        uint8_t sec = g_song.playing ? g_song.section : SEC_VERSE, h[6];
        for (s = 0u; s < 16u; s++) {
            song_groove_hits(g_patch.drum_groove, (uint8_t)s, sec, g_song.playing ? g_song.part_flags : 0u, 3u, h);
            if ((row == 2u && h[0]) || (row == 3u && h[1] > 40u) || (row == 4u && (h[2] || h[3] || h[5]))) m |= (1u << s);
        }
        return m;
    }
    for (s = 0u; s < 16u; s++) {
        uint8_t v = (row == 0u) ? g_song.strum_b[s]
                  : (row == 1u) ? g_song.bass_mask[s]
                  : (row == 2u) ? g_song.drum_kick[s]
                  : (row == 3u) ? g_song.drum_snare[s]
                  : g_song.drum_hat[s];
        if (v) m |= (1u << s);
    }
    return m;
}
WASM_EXPORT void wasm_set_live_lead(uint32_t on)
{
    g_live_lead_mode = on ? 1u : 0u;
    if (g_live_lead_mode) g_lead.gate = 0u;
}
WASM_EXPORT void wasm_select_gen(uint32_t mode)
{
    g_song.gen_mode = (uint8_t)(mode % GEN_NMODES);
    g_song.preset_song = 255u;
    song_compose(g_patch.style, g_patch.seed, g_patch.root_key);
    g_ui.dirty_mask |= 15u;
}
WASM_EXPORT void wasm_toggle_evolve(void)
{
    g_song.evolve_on = g_song.evolve_on ? 0u : 1u;
    g_ui.dirty_mask |= 7u;
}
WASM_EXPORT void wasm_set_fx_order(uint32_t post)
{
    g_patch.fx_order = post ? 1u : 0u;
    g_ui.dirty_mask |= 15u;
}
WASM_EXPORT void wasm_set_guitar(uint32_t model)
{
    g_patch.guitar_model = (uint8_t)(model % GTR_NMODELS);
    g_ui.dirty_mask |= 7u;
}
WASM_EXPORT void wasm_set_rev_mode(uint32_t mode)
{
    g_patch.rev_mode = (uint8_t)(mode % REV_NMODES);
    g_ui.dirty_mask |= 7u;
}
WASM_EXPORT void wasm_set_rev_time(uint32_t v)
{
    g_patch.rev_time = clamp_u8((int32_t)v, 0, 100);
    g_ui.dirty_mask |= 7u;
}
WASM_EXPORT void wasm_set_rev_mix(uint32_t v)
{
    g_patch.rev_bloom = clamp_u8((int32_t)v, 0, 100);
    g_ui.dirty_mask |= 7u;
}
WASM_EXPORT void wasm_set_trem(uint32_t depth, uint32_t rate, uint32_t shape)
{
    g_patch.trem_depth = clamp_u8((int32_t)depth, 0, 100);
    g_patch.trem_rate  = clamp_u8((int32_t)rate, 0, 100);
    g_patch.trem_shape = (uint8_t)(shape % TREM_NMODES);
    g_ui.dirty_mask |= 7u;
}
WASM_EXPORT void wasm_set_whammy(int32_t val)
{
    if (val < -1000) val = -1000;
    if (val > 500) val = 500;
    g_whammy_target = val;
    g_ui.dirty_mask |= 2u;
}
WASM_EXPORT void wasm_strum_chord(uint32_t down)
{
    if (down) gaze_strum_power_chord(116u);
    else      gaze_release_strum_chord();
    g_ui.dirty_mask |= 10u;
}
WASM_EXPORT void wasm_set_punch(uint32_t mask)
{
    g_punch_fx = mask & 63u;
    g_ui.dirty_mask |= 2u;
}
WASM_EXPORT void wasm_toggle_play(void)
{
    g_rec_armed = 0u;
    if (g_song.playing) song_stop();
    else                song_start();
    g_ui.dirty_mask |= 15u;
}
WASM_EXPORT void wasm_set_bypass(uint32_t mask)
{
    g_fx_bypass = mask & 127u;
    g_ui.dirty_mask |= 6u;
}
WASM_EXPORT void wasm_set_scene(uint32_t sc)
{
    gaze_apply_scene((uint8_t)(sc & 3u));
    g_ui.dirty_mask |= 15u;
}
WASM_EXPORT void wasm_chord_pad(uint32_t pad, uint32_t down)
{
    gaze_pad_trigger(pad, down);
    g_ui.dirty_mask |= 10u;
}
WASM_EXPORT void wasm_set_param(uint32_t id, uint32_t val)
{
    uint8_t v = clamp_u8((int32_t)val, 0, 100);
    switch (id) {
        case 0u:  g_patch.fuzz = v; break;
        case 1u:  g_patch.cab_lp = v; break;
        case 2u:  g_patch.chorus = v; break;
        case 3u:  g_patch.delay = v; break;
        case 4u:  g_patch.hall = v; break;
        case 5u:  g_patch.shimmer = v; break;
        case 6u:  g_patch.wobble = v; break;
        case 7u:  g_patch.wall_lvl = v; break;
        case 8u:  g_patch.bass_lvl = v; break;
        case 9u:  g_patch.lead = v; break;
        case 10u: g_patch.drums = v; break;
        case 11u: g_patch.bpm = clamp_u8((int32_t)val, 60, 170); break;
        case 12u:
            g_patch.root_key = (uint8_t)(val % 12u);
            if (g_song.preset_song >= GAZE_NSONGS)
                song_compose(g_patch.style, g_patch.seed, g_patch.root_key);
            break;
        case 13u: g_patch.glide = v; break;
        case 14u: g_patch.op2_lvl = v; break;
        case 15u: g_patch.wash = v; break;
        case 16u: g_patch.octavia = v; break;
        case 17u: g_stereo_width = v; break;
        default: break;
    }
    g_ui.dirty_mask |= 15u;
}
WASM_EXPORT void wasm_set_lead_voice(uint32_t v)
{
    g_patch.lead_voice = (uint8_t)(v % LEAD_NVOICES);
    g_ui.dirty_mask |= 7u;
}
WASM_EXPORT void wasm_set_lead_oct(uint32_t o)
{
    g_patch.lead_oct = (uint8_t)(o % 3u);
    g_ui.dirty_mask |= 7u;
}
WASM_EXPORT void wasm_set_drum_kit(uint32_t k)
{
    g_patch.drum_kit = (uint8_t)(k % DKIT_NMODES);
    g_ui.dirty_mask |= 7u;
}
WASM_EXPORT void wasm_set_drum_groove(uint32_t g)
{
    g_patch.drum_groove = (uint8_t)(g % GRV_NMODES);
    g_ui.dirty_mask |= 7u;
}
WASM_EXPORT void wasm_set_drum_fill(uint32_t f)
{
    g_patch.drum_fill = (uint8_t)(f % FILL_NMODES);
    g_ui.dirty_mask |= 7u;
}
WASM_EXPORT void wasm_mutate(void)
{
    song_mutate();
    g_ui.preset_idx = g_patch.style;
    if (!g_song.playing) song_start();
    g_ui.dirty_mask |= 15u;
}
WASM_EXPORT uint32_t wasm_get_state(uint32_t which)
{
    switch (which) {
        case 0u: return g_ui.page;
        case 1u: return g_ui.preset_idx;
        case 2u: return g_patch.style;
        case 3u: return g_patch.algo;
        case 4u: return g_patch.bpm;
        case 5u: return g_song.playing;
        case 6u: return g_song.section;
        case 7u: return g_song.bar;
        case 8u: return g_song.gen_mode;
        case 9u: return g_song.evolve_on;
        case 10u: return g_patch.fx_order;
        case 11u: return g_patch.seed;
        case 12u: return g_patch.root_key;
        case 13u: return g_punch_fx;
        case 14u: return (uint32_t)g_peak_l;
        case 15u: return (uint32_t)g_peak_r;
        case 16u: return g_patch.glide;
        case 17u: return g_patch.fuzz;
        case 18u: return g_patch.op2_lvl;
        case 19u: return g_patch.wash;
        case 20u: return g_song.preset_song;
        case 21u: return g_patch.guitar_model;
        case 22u: return g_patch.rev_mode;
        case 23u: return g_patch.rev_time;
        case 24u: return g_patch.rev_bloom;
        case 25u: return g_patch.trem_depth;
        case 26u: return g_patch.trem_rate;
        case 27u: return g_patch.trem_shape;
        case 28u: return (uint32_t)(g_whammy_cur + 1000);
        case 29u: return g_fx_bypass;
        case 30u: return g_song.scene;
        case 31u: return g_patch.cab_lp;
        case 32u: return g_patch.chorus;
        case 33u: return g_patch.delay;
        case 34u: return g_patch.hall;
        case 35u: return g_patch.shimmer;
        case 36u: return g_patch.wobble;
        case 37u: return g_patch.wall_lvl;
        case 38u: return g_patch.bass_lvl;
        case 39u: return g_patch.lead;
        case 40u: return g_patch.drums;
        case 41u: return g_patch.octavia;
        case 42u: return (uint32_t)g_bus_gr_db10;
        case 43u: return g_patch.lead_voice;
        case 44u: return g_patch.lead_oct;
        case 45u: return g_patch.drum_kit;
        case 46u: return g_stereo_width;
        case 47u: return g_song.step;
        case 48u: return wasm_get_step_mask(0u);
        case 49u: return wasm_get_step_mask(1u);
        case 50u: return wasm_get_step_mask(2u);
        case 51u: return wasm_get_step_mask(3u);
        case 52u: return wasm_get_step_mask(4u);
        case 53u: return g_custom_prog_on;
        case 54u: return g_live_lead_mode;
        case 55u: return g_custom_prog[0];
        case 56u: return g_custom_prog[1];
        case 57u: return g_custom_prog[2];
        case 58u: return g_custom_prog[3];
        case 59u: return g_seq_slot_idx;
        case 60u: return gaze_seq_slots_mask();
        case 61u: return g_rec_len;
        case 62u: return g_seq_play_mode;
        case 63u: return g_seq_backing;
        case 64u: return g_seq_queued;
        case 65u: return g_seq_chain_len;
        case 66u: return g_seq_chain_pos;
        case 67u: return g_seq_rate_div;
        case 68u: return g_user_seq_mode;
        case 69u: return g_user_seq_pos;
        case 70u: return g_rec_step;
        case 71u: return g_song.part_bar == 255u ? 0u : g_song.part_bar;
        case 72u: return g_song.part_len;
        case 73u: return g_song.form_part;
        case 74u: return GAZE_FORMS[g_song.form_tpl % GAZE_NFORMS].n;
        case 75u: return g_patch.drum_groove % GRV_NMODES;
        case 76u: return g_patch.drum_fill % FILL_NMODES;
        case 77u: return g_song.form_tpl % GAZE_NFORMS;
        case 78u: return song_form_bars();
        case 79u: return g_song.part_flags;
        default: return 0u;
    }
}

WASM_EXPORT void wasm_select_seq_slot(uint32_t slot)
{
    g_rec_armed = 0u;
    gaze_seq_load_slot((uint8_t)(slot & 7u));
    g_ui.dirty_mask |= 15u;
}

WASM_EXPORT void wasm_clear_seq_slot(uint32_t slot)
{
    g_rec_armed = 0u;
    gaze_seq_clear_slot((uint8_t)(slot & 7u));
    g_ui.dirty_mask |= 15u;
}

WASM_EXPORT uint32_t wasm_get_seq_slot_len(uint32_t slot)
{
    return g_seq_slots[slot & 7u].len;
}

WASM_EXPORT int32_t wasm_get_seq_slot_note(uint32_t slot, uint32_t step)
{
    return (int32_t)g_seq_slots[slot & 7u].notes[step & 31u];
}

WASM_EXPORT void wasm_set_seq_slot_note(uint32_t slot, uint32_t step, int32_t note, uint32_t len)
{
    gaze_seq_slot_t *sl = &g_seq_slots[slot & 7u];
    sl->len = len > 32u ? 32u : (uint8_t)len;
    sl->notes[step & 31u] = (int8_t)note;
    g_ui.dirty_mask |= 6u;
}

WASM_EXPORT void wasm_set_seq_mode(uint32_t mode)
{
    g_seq_play_mode = (uint8_t)(mode % 3u);
    if (g_seq_play_mode != SEQ_MODE_SLOT && gaze_seq_slots_mask() != 0u) g_user_seq_mode = 1u;
    g_ui.dirty_mask |= 15u;
}

WASM_EXPORT void wasm_set_user_seq_mode(uint32_t on)
{
    if (on) {
        if (g_seq_slots[g_seq_slot_idx].len > 0u) gaze_seq_apply_slot_now(g_seq_slot_idx);
        else if (gaze_seq_slots_mask() != 0u) g_user_seq_mode = 1u;
    } else {
        g_user_seq_mode = 0u;
    }
    g_ui.dirty_mask |= 15u;
}

WASM_EXPORT void wasm_set_seq_backing(uint32_t on)
{
    g_seq_backing = on ? 1u : 0u;
    g_ui.dirty_mask |= 6u;
}

WASM_EXPORT void wasm_set_seq_rate_div(uint32_t div)
{
    gaze_seq_set_rate_div((uint8_t)(div ? 1u : 0u));
    g_ui.dirty_mask |= 15u;
}

WASM_EXPORT uint32_t wasm_get_seq_slot_rate(uint32_t slot)
{
    return g_seq_slots[slot & 7u].rate_div;
}

WASM_EXPORT void wasm_set_seq_slot_rate(uint32_t slot, uint32_t div)
{
    g_seq_slots[slot & 7u].rate_div = div ? 1u : 0u;
    if ((slot & 7u) == g_seq_slot_idx) g_seq_rate_div = div ? 1u : 0u;
}

WASM_EXPORT void wasm_seq_record_tie(void)
{
    gaze_seq_record_tie();
    g_ui.dirty_mask |= 15u;
}

WASM_EXPORT void wasm_seq_backspace(void)
{
    gaze_seq_backspace();
    g_ui.dirty_mask |= 15u;
}

WASM_EXPORT void wasm_seq_copy_slot(uint32_t dst)
{
    gaze_seq_copy_slot((uint8_t)(dst & 7u));
    g_ui.dirty_mask |= 15u;
}

WASM_EXPORT void wasm_seq_set_step(uint32_t idx, int32_t val)
{
    gaze_seq_set_step((uint8_t)(idx & 31u), (int8_t)val);
    g_ui.dirty_mask |= 15u;
}

WASM_EXPORT void wasm_seq_chain_push(uint32_t slot)
{
    gaze_seq_chain_push((uint8_t)(slot & 7u));
    g_ui.dirty_mask |= 15u;
}

WASM_EXPORT void wasm_seq_chain_pop(void)
{
    gaze_seq_chain_pop();
    g_ui.dirty_mask |= 15u;
}

WASM_EXPORT void wasm_seq_chain_clear(void)
{
    g_seq_chain_len = 0u;
    g_seq_chain_pos = 0u;
    g_ui.dirty_mask |= 15u;
}

WASM_EXPORT void wasm_seq_set_sec_map(uint32_t sec, uint32_t slot)
{
    g_seq_sec_map[sec & 3u] = (slot <= 8u) ? (uint8_t)slot : 8u;
    g_ui.dirty_mask |= 15u;
}

WASM_EXPORT uint32_t wasm_get_seq_chain_item(uint32_t idx)
{
    return (idx < g_seq_chain_len) ? (uint32_t)g_seq_chain[idx] : 255u;
}

WASM_EXPORT uint32_t wasm_get_seq_sec_map(uint32_t sec)
{
    return g_seq_sec_map[sec & 3u];
}

WASM_EXPORT int32_t wasm_get_song_lead_note(uint32_t bar, uint32_t step)
{
    return (int32_t)g_song.lead_a[bar & 3u][step & 15u];
}

WASM_EXPORT uint32_t wasm_get_song_chord_midi(uint32_t bar, uint32_t voice)
{
    const gaze_chord_t *ch = song_get_chord((uint8_t)(bar & 3u));
    if (voice >= 4u) return 0u;
    uint32_t base = 48u + (((uint32_t)g_patch.root_key + (uint32_t)(int32_t)ch->root_off + 12u) % 12u);
    return (uint32_t)((int32_t)base + (int32_t)ch->iv[voice]);
}
#endif

