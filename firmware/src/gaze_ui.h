/* SPDX-License-Identifier: GPL-3.0-only */
/* GAZE-1 240x240 TFT Display UI — Loveless Darkroom Crimson-Rose Aesthetic.
 * Drawn in four <=64px horizontal canvas strips (fits CV_MAX = 240*64) for
 * zero-flicker SPI DMA blits on M-VAVE FM-1, Host CLI, and WebAssembly. */
#pragma once
#include <stdint.h>
#include "gaze_presets.h"
#include "gaze_dsp.h"
#include "gaze_song.h"

/* UI Pages mapped directly to M-VAVE FM-1 panel buttons */
enum {
    PAGE_HOME = 0,
    PAGE_FX_A,
    PAGE_FX_B,
    PAGE_FX_C,
    PAGE_ENV,
    PAGE_LFO,
    PAGE_EDIT,
    PAGE_SEQ,      /*  7: SEQ (BPM, Song, Drum Groove, Fills) */
    PAGE_ARP,
    PAGE_GLO,
    PAGE_HOME_2,   /* 10: BAND (Guitar, Lead Voice, Drum Kit, Drum Level) */
    PAGE_FX_BYP1,  /* 11: BYP1 (Bypass Rev, Fuzz, Trem, Chorus) */
    PAGE_FX_BYP2,  /* 12: BYP2 (Bypass Chorus, Delay, Hall, Shimmer) */
    PAGE_FX_PADS,  /* 13: PADS (Live Chord Pad, Strum, Release, Root Key) */
    PAGE_SEQ_2,    /* 14: SEQ2 (Slot S1..S8, Drum Kit, Lead Oct, Lead Voice) */
    PAGE_ARP_2,    /* 15: MYCH (Write Your Own 4-Bar Chords B1..B4) */
    PAGE_GLO_2,    /* 16: STUD (Stereo Width, Live Solo, Feedback, Scene) */
    PAGE_SEQ_3,    /* 17: SONG (Mode Slot/Chain/Sect, Backing Band, Chain+, Clear) */
    PAGE_SEQ_4,    /* 18: SMAP (4-Section Map: Intro, Verse, Wall, Haze -> S1..S8) */
    PAGE_COUNT
};

static const char *const PAGE_NAMES[PAGE_COUNT] = {
    "HOME", "FX-A", "FX-B", "GTR+", "ENV", "LFO", "EDIT", "SEQ", "ARP", "GLO",
    "BAND", "BYP",  "BYP2", "PADS", "SEQ2", "MYCH", "STUD", "SONG", "SMAP"
};

/* Loveless Crimson-Rose Darkroom RGB565 palette */
#define CG_BG       RGB(14, 7, 11)
#define CG_CARD     RGB(28, 12, 20)
#define CG_BORDER   RGB(82, 22, 46)
#define CG_ROSE_LO  RGB(128, 28, 66)
#define CG_ROSE     RGB(224, 52, 112)
#define CG_ROSE_HI  RGB(255, 118, 166)
#define CG_BLUSH    RGB(255, 204, 220)
#define CG_CREAM    RGB(246, 234, 228)
#define CG_AMBER    RGB(255, 152, 68)
#define CG_DIM      RGB(132, 94, 108)
#define CG_KEY_W    RGB(204, 190, 196)
#define CG_KEY_B    RGB(22, 10, 16)

typedef struct {
    uint8_t page;
    uint8_t preset_idx;
    int8_t  oct;
    uint8_t midi_ch;
    uint8_t sel_held;
    uint8_t hw_beat_tpl;
    uint8_t hw_pad_idx;
    uint8_t hw_byp_sel;
    uint32_t toast_until_ms;
    char toast_msg[24];
    uint32_t dirty_mask;    /* bit0=header, bit1=center, bit2=knobs, bit3=keys */
    uint32_t last_anim_ms;
} gaze_ui_t;

static gaze_ui_t g_ui;

static void ui_fmt_u(char *dst, uint32_t v)
{
    char tmp[12];
    uint32_t n = 0u, i;
    if (!v) { dst[0] = '0'; dst[1] = 0; return; }
    while (v && n < 10u) { tmp[n++] = (char)('0' + (v % 10u)); v /= 10u; }
    for (i = 0u; i < n; i++) dst[i] = tmp[n - 1u - i];
    dst[n] = 0;
}

static void ui_str_cat(char *dst, const char *src, uint32_t max_len)
{
    uint32_t i = 0u;
    while (dst[i] && i + 1u < max_len) i++;
    while (*src && i + 1u < max_len) dst[i++] = *src++;
    dst[i] = 0;
}

static void ui_toast(const char *msg, uint32_t now_ms)
{
    uint32_t i = 0u;
    while (msg[i] && i < 23u) { g_ui.toast_msg[i] = msg[i]; i++; }
    g_ui.toast_msg[i] = 0;
    g_ui.toast_until_ms = now_ms + 1600u;
    g_ui.dirty_mask |= 8u;
#ifdef FM1_LIVE_SUPPORT
    fm1_live_sr_say(1u, g_ui.toast_msg);
#endif
}

/* Strip 0 (y=0..41): Header — Preset Name, Page Badge, Song Section & BPM */
static void ui_draw_header(void)
{
    char line[32], num[8];
    cv_begin(240u, 42u, CG_BG);

    /* Subtle darkroom top accent bar */
    cv_rect(0, 0, 240, 2, CG_ROSE);

    /* Active Preset Song (P1..P12) or Manual Preset (01..16) on left — always matches UI! */
    if (g_song.preset_song < GAZE_NSONGS) {
        line[0] = 'P';
        ui_fmt_u(num, (uint32_t)g_song.preset_song + 1u);
        line[1] = 0;
        ui_str_cat(line, num, sizeof line);
        ui_str_cat(line, " ", sizeof line);
        ui_str_cat(line, GAZE_PRESET_SONGS[g_song.preset_song].title, 18u);
    } else {
        line[0] = (char)('0' + ((g_ui.preset_idx + 1u) / 10u));
        line[1] = (char)('0' + ((g_ui.preset_idx + 1u) % 10u));
        line[2] = ' ';
        line[3] = 0;
        ui_str_cat(line, g_patch.name, sizeof line);
    }
    cv_text(6, 5, &FONT_S, line, CG_CREAM);

    /* Persistent FM-1 hardware battery icon (x=158..177, y=8..16, every screen) */
#ifndef DINGHY_WASM
    {
        uint32_t bw = ((uint32_t)g_batt_pct * 13u + 50u) / 100u;
        uint16_t bc = (g_batt_pct < 20u) ? RGB(240, 64, 72)
                    : (g_batt_pct < 40u) ? CG_AMBER
                    : CG_BLUSH;
        if (bw > 13u) bw = 13u;
        cv_rect(158, 8, 17, 9, CG_BORDER);
        cv_rect(159, 9, 15, 7, CG_BG);
        cv_rect(175, 10, 2, 5, CG_BORDER);
        if (bw > 0u) cv_rect(160, 10, (int32_t)bw, 5, bc);
    }
#endif

    /* Page pill on top right */
    cv_rect(182, 3, 52, 19, CG_CARD);
    cv_rect(182, 3, 52, 1, CG_ROSE);
    cv_rect(182, 21, 52, 1, CG_BORDER);
    {
        uint8_t pg = g_ui.page % PAGE_COUNT;
        const char *pn = PAGE_NAMES[pg];
        int32_t tw = text_w(&FONT_S, pn);
        cv_text(182 + (52 - tw) / 2, 4, &FONT_S, pn, CG_ROSE_HI);
        /* Tiny sub-page breadcrumb dots for multi-press buttons (HOME:2, FX:4, SEQ:4, ARP:3, GLO:2) */
        uint8_t p_tot = 1u, p_idx = 0u;
        if (pg == PAGE_HOME)           { p_tot = 2u; p_idx = 0u; }
        else if (pg == PAGE_HOME_2)    { p_tot = 2u; p_idx = 1u; }
        else if (pg == PAGE_FX_A)      { p_tot = 4u; p_idx = 0u; }
        else if (pg == PAGE_FX_B)      { p_tot = 4u; p_idx = 1u; }
        else if (pg == PAGE_FX_C)      { p_tot = 4u; p_idx = 2u; }
        else if (pg == PAGE_FX_BYP1)   { p_tot = 4u; p_idx = 3u; }
        else if (pg == PAGE_SEQ)       { p_tot = 4u; p_idx = 0u; }
        else if (pg == PAGE_SEQ_2)     { p_tot = 4u; p_idx = 1u; }
        else if (pg == PAGE_SEQ_3)     { p_tot = 4u; p_idx = 2u; }
        else if (pg == PAGE_SEQ_4)     { p_tot = 4u; p_idx = 3u; }
        else if (pg == PAGE_ARP)       { p_tot = 3u; p_idx = 0u; }
        else if (pg == PAGE_ARP_2)     { p_tot = 3u; p_idx = 1u; }
        else if (pg == PAGE_FX_PADS)   { p_tot = 3u; p_idx = 2u; }
        else if (pg == PAGE_GLO)       { p_tot = 2u; p_idx = 0u; }
        else if (pg == PAGE_GLO_2)     { p_tot = 2u; p_idx = 1u; }
        if (p_tot > 1u) {
            int32_t d_w = (int32_t)p_tot * 7 - 3;
            int32_t dx0 = 182 + (52 - d_w) / 2;
            uint8_t di;
            for (di = 0u; di < p_tot; di++) {
                cv_rect(dx0 + (int32_t)di * 7, 18, 4, 2, (di == p_idx) ? CG_AMBER : CG_BORDER);
            }
        }
    }

    /* Second row: Style name + Song Section / Play status + BPM */
    cv_text(6, 23, &FONT_S, STYLE_NAMES[g_patch.style & 7u], CG_DIM);

    /* Beat pulse dot */
    if (g_song.playing) {
        uint16_t dc = g_song.beat_flash ? CG_BLUSH : CG_ROSE;
        cv_rect(108, 28, 7, 7, dc);
        cv_text(119, 23, &FONT_S, SEC_NAMES[g_song.section & 3u],
                g_song.section == SEC_WALL ? CG_AMBER : CG_ROSE_HI);
    } else {
        cv_rect(108, 28, 7, 7, CG_BORDER);
        cv_text(119, 23, &FONT_S, "SYNTH", CG_DIM);
    }

    /* BPM right-aligned */
    ui_fmt_u(num, g_patch.bpm);
    line[0] = 0;
    ui_str_cat(line, num, sizeof line);
    ui_str_cat(line, "B", sizeof line);
    {
        int32_t tw = text_w(&FONT_S, line);
        cv_text(234 - tw, 23, &FONT_S, line, CG_BLUSH);
    }

    cv_rect(0, 41, 240, 1, CG_BORDER);
    cv_blit(0u, 0u);
}

/* Strip 1 (y=42..105, h=64): Contextual Page Visualizer */
static void ui_draw_center(void)
{
    uint32_t i;
    cv_begin(240u, 64u, CG_BG);

    if ((g_rec_armed && !g_rec_chord_mode) || (g_user_seq_mode && g_rec_len > 0u)) {
        /* Live Step-Sequencer Display: shows recorded steps, note names, and live playhead/cursor! */
        uint8_t cur = g_rec_armed ? g_rec_step : (g_user_seq_pos ? (uint8_t)((g_user_seq_pos - 1u) % g_rec_len) : 0u);
        uint8_t base_s = (cur >= 16u) ? 16u : 0u;
        char hdr[32], nb[8];
        cv_rect(4, 3, 232, 58, CG_CARD);
        cv_rect(4, 3, 232, 1, g_rec_armed ? CG_AMBER : CG_ROSE);
        cv_rect(4, 60, 232, 1, CG_BORDER);

        hdr[0] = 'S';
        hdr[1] = (char)('1' + (g_seq_slot_idx & 7u));
        hdr[2] = ' ';
        hdr[3] = 0;
        ui_str_cat(hdr, g_rec_armed ? "REC " : (g_seq_play_mode == SEQ_MODE_CHAIN ? "CHN " : g_seq_play_mode == SEQ_MODE_SECTIONS ? "SEC " : "SEQ "), sizeof hdr);
        ui_fmt_u(nb, g_rec_len);
        ui_str_cat(hdr, nb, sizeof hdr);
        if (!g_rec_armed && g_seq_queued < GAZE_NSEQ_SLOTS) {
            char q[6] = " >S1";
            q[3] = (char)('1' + (g_seq_queued & 7u));
            ui_str_cat(hdr, q, sizeof hdr);
        } else {
            ui_str_cat(hdr, g_rec_armed ? "  SEL=RST" : (g_song.playing ? "  PLAY" : "  READY"), sizeof hdr);
        }
        cv_text(10, 6, &FONT_S, hdr, g_rec_armed ? CG_AMBER : CG_BLUSH);

        /* 16 step boxes (page 1 = steps 1..16, page 2 = steps 17..32) */
        for (i = 0u; i < 16u; i++) {
            uint8_t idx = (uint8_t)(base_s + i);
            uint32_t b = (idx >> 3) & 3u;
            uint32_t s = (idx & 7u) << 1;
            int8_t cell = (idx < g_rec_len) ? g_song.lead_a[b][s] : LEAD_REST;
            int is_cur = (idx == cur) && (g_rec_armed || g_song.playing);
            int32_t bx = 8 + (int32_t)i * 14;
            uint16_t col = is_cur ? CG_AMBER
                         : (cell >= 24 ? CG_ROSE_HI
                         : (cell == LEAD_HOLD ? CG_BLUSH
                         : (idx < g_rec_len ? CG_BORDER : CG_BG)));
            cv_rect(bx, 24, 11, 16, col);
            if (cell == LEAD_HOLD && i > 0u) cv_rect(bx - 3, 30, 5, 4, is_cur ? CG_AMBER : CG_BLUSH);
            if ((i & 3u) == 0u) cv_rect(bx, 22, 11, 2, CG_DIM);
        }

        /* Active/last step note name readout */
        {
            uint8_t show_idx = g_rec_armed ? (g_rec_len > 0u ? (uint8_t)(g_rec_len - 1u) : 0u) : cur;
            uint32_t sb = (show_idx >> 3) & 3u;
            uint32_t ss = (show_idx & 7u) << 1;
            int8_t scell = (g_rec_len > 0u && show_idx < g_rec_len) ? g_song.lead_a[sb][ss] : LEAD_REST;
            char foot[32];
            foot[0] = 0;
            ui_str_cat(foot, "S", sizeof foot);
            ui_fmt_u(nb, show_idx + 1u);
            ui_str_cat(foot, nb, sizeof foot);
            ui_str_cat(foot, ": ", sizeof foot);
            if (scell >= 24) {
                uint32_t n = (uint32_t)scell;
                ui_str_cat(foot, NOTE_NAMES[n % 12u], sizeof foot);
                ui_fmt_u(nb, (n / 12u) - 1u);
                ui_str_cat(foot, nb, sizeof foot);
            } else if (scell == LEAD_HOLD) {
                ui_str_cat(foot, "TIE", sizeof foot);
            } else {
                ui_str_cat(foot, g_rec_len > 0u ? "REST" : "PLAY KEYS", sizeof foot);
            }
            ui_str_cat(foot, g_seq_rate_div ? " 1/2x" : " PLAY=GO", sizeof foot);
            cv_text(10, 44, &FONT_S, foot, CG_CREAM);
        }
        cv_blit(0u, 42u);
        return;
    }

    if (g_ui.page == PAGE_HOME || g_ui.page == PAGE_HOME_2) {
        /* Left: Live Crimson-Rose Oscilloscope (144 x 56) */
        cv_rect(4, 4, 146, 56, CG_CARD);
        cv_rect(4, 4, 146, 1, CG_BORDER);
        cv_rect(4, 59, 146, 1, CG_BORDER);
        cv_line(5, 32, 148, 32, RGB(48, 16, 30));

        uint32_t r = g_scope_w;
        int32_t prev_x = 6, prev_y = 32;
        for (i = 0u; i < SCOPE_N; i++) {
            int32_t s = g_scope[(r + i) & (SCOPE_N - 1u)];
            int32_t y = 32 - (s * 24) / 64;
            if (y < 6) y = 6;
            if (y > 57) y = 57;
            int32_t x0 = 6 + (int32_t)((i * 140u) / (SCOPE_N - 1u));
            if (i > 0u) cv_line(prev_x, prev_y, x0, y, g_song.section == SEC_WALL ? CG_AMBER : CG_ROSE_HI);
            cv_pset(x0, y, CG_BLUSH);
            prev_x = x0;
            prev_y = y;
        }

        /* Right: Live Chord Name + ALGO / OP2 role + Punch-In indicator */
        cv_rect(154, 4, 82, 56, CG_CARD);
        cv_rect(154, 4, 82, 1, CG_BORDER);
        cv_rect(154, 59, 82, 1, CG_BORDER);

        const char *ch_lbl = g_song.active_chord_name[0] ? g_song.active_chord_name : "Eadd9";
        cv_text(160, 8, &FONT_S, ch_lbl, CG_BLUSH);

        /* ALGO + OP2 role (honoring user's Gemini prototype!) */
        char a_str[16] = "A1 OP2:M";
        a_str[1] = (char)('1' + (g_patch.algo & 7u));
        a_str[7] = algo_op2_is_carrier(g_patch.algo) ? 'C' : 'M';
        cv_text(160, 26, &FONT_S, a_str, algo_op2_is_carrier(g_patch.algo) ? CG_AMBER : CG_ROSE_HI);

        if (g_punch_fx) {
            const char *p_lbl = (g_punch_fx & PUNCH_TAPE_STOP) ? "TAPE!"
                              : (g_punch_fx & PUNCH_BLOOM_MAX) ? "BLOOM!"
                              : (g_punch_fx & PUNCH_OCTAVIA)   ? "OCTAV!"
                              : (g_punch_fx & PUNCH_TREM_GATE) ? "TREM!"
                              : (g_punch_fx & PUNCH_LPF_WASH)  ? "LPF!"
                              : "DROP!";
            cv_text(160, 42, &FONT_S, p_lbl, CG_AMBER);
        } else {
            cv_text(160, 42, &FONT_S, g_patch.fx_order ? "POST-FZ" : "REV>FUZ", CG_DIM);
        }
    } else if (g_ui.page == PAGE_FX_A || g_ui.page == PAGE_FX_B || g_ui.page == PAGE_FX_BYP1 || g_ui.page == PAGE_FX_BYP2) {
        /* Signal Chain Visualizer showing PRE-FUZZ vs POST-FUZZ order! */
        static const char *const PRE_N[6]  = {"REV", "FUZ", "CAB", "CHO", "DLY", "HLL"};
        static const char *const POST_N[6] = {"FUZ", "CAB", "REV", "CHO", "DLY", "HLL"};
        uint8_t vals_pre[6]  = {g_patch.rev_bloom, g_patch.fuzz, g_patch.cab_lp, g_patch.chorus, g_patch.delay, g_patch.hall};
        uint8_t vals_post[6] = {g_patch.fuzz, g_patch.cab_lp, g_patch.rev_bloom, g_patch.chorus, g_patch.delay, g_patch.hall};
        const char *const *names = g_patch.fx_order ? POST_N : PRE_N;
        const uint8_t *vals = g_patch.fx_order ? vals_post : vals_pre;

        static const uint8_t BYP_PRE[6]  = {BYP_REV, BYP_FUZZ, 255, BYP_CHOR, BYP_DLY, BYP_HALL};
        static const uint8_t BYP_POST[6] = {BYP_FUZZ, 255, BYP_REV, BYP_CHOR, BYP_DLY, BYP_HALL};
        const uint8_t *bmap = g_patch.fx_order ? BYP_POST : BYP_PRE;
        cv_text(6, 3, &FONT_S, (g_ui.page == PAGE_FX_BYP1 || g_ui.page == PAGE_FX_BYP2) ? "PEDALBOARD BYPASS" : (g_patch.fx_order ? "CHAIN: INDIE POST-FUZZ" : "CHAIN: WASH REV>FUZ"), CG_BLUSH);
        for (i = 0u; i < 6u; i++) {
            int32_t bx = 5 + (int32_t)i * 39;
            int is_off = (bmap[i] < BYP_N) && ((g_fx_bypass >> bmap[i]) & 1u);
            uint8_t active_grp = (g_ui.page == PAGE_FX_A || g_ui.page == PAGE_FX_BYP1) ? (i < 3u) : (i >= 3u);
            cv_rect(bx, 22, 35, 36, is_off ? CG_BG : CG_CARD);
            cv_rect(bx, 22, 35, 2, is_off ? CG_BORDER : (active_grp ? CG_ROSE_HI : CG_BORDER));
            /* Vertical intensity fill bar */
            int32_t fh = is_off ? 0 : (vals[i] * 14) / 100;
            if (fh > 0) cv_rect(bx + 3, 55 - fh, 29, fh, active_grp ? CG_ROSE : CG_ROSE_LO);
            cv_text(bx + 3, 25, &FONT_S, names[i], is_off ? CG_BORDER : (active_grp ? CG_CREAM : CG_DIM));
            if (i < 5u) cv_line(bx + 35, 39, bx + 38, 39, CG_ROSE_HI);
        }
    } else if (g_ui.page == PAGE_FX_C || g_ui.page == PAGE_FX_PADS) {
        /* Guitar Model + Reverse Reverb Mode/Time + Analog Tremolo + Whammy Bar Meter */
        char line[32], nb[8];
        cv_rect(4, 3, 232, 58, CG_CARD);
        cv_rect(4, 3, 232, 1, CG_ROSE);
        cv_rect(4, 60, 232, 1, CG_BORDER);

        /* Row 1: Guitar Model + Tremolo Shape */
        line[0] = 0;
        ui_str_cat(line, "GTR:", sizeof line);
        ui_str_cat(line, GTR_NAMES[g_patch.guitar_model % GTR_NMODELS], sizeof line);
        cv_text(10, 6, &FONT_S, line, CG_BLUSH);

        line[0] = 0;
        ui_str_cat(line, "TRM:", sizeof line);
        ui_str_cat(line, TREM_NAMES[g_patch.trem_shape % TREM_NMODES], sizeof line);
        {
            int32_t tw = text_w(&FONT_S, line);
            cv_text(230 - tw, 6, &FONT_S, line, CG_AMBER);
        }

        /* Row 2: Reverse Reverb Mode + Time ms (154..689 ms!) */
        line[0] = 0;
        ui_str_cat(line, "REV:", sizeof line);
        ui_str_cat(line, REV_MODE_NAMES[g_patch.rev_mode % REV_NMODES], sizeof line);
        ui_str_cat(line, " ", sizeof line);
        ui_fmt_u(nb, 154u + ((uint32_t)g_patch.rev_time * 535u) / 100u);
        ui_str_cat(line, nb, sizeof line);
        ui_str_cat(line, "ms", sizeof line);
        cv_text(10, 24, &FONT_S, line, CG_CREAM);

        /* Row 3: Live Jazzmaster Whammy Bar Deflection Meter (-3.0 .. +1.5 st) */
        cv_text(10, 42, &FONT_S, "WHAM", CG_DIM);
        cv_rect(54, 45, 174, 9, CG_BG);
        /* Zero-detent marker at 2/3 of bar (1000 / 1500 = 116px) */
        {
            int32_t z0 = 54 + 116;
            int32_t wv = g_whammy_cur; /* -1000 .. +500 */
            int32_t wx = z0 + (wv * 114) / 1000;
            if (wx < 55) wx = 55;
            if (wx > 226) wx = 226;
            if (wx < z0) cv_rect(wx, 46, z0 - wx, 7, CG_ROSE_HI);
            else if (wx > z0) cv_rect(z0, 46, wx - z0, 7, CG_AMBER);
            cv_rect(z0, 44, 2, 11, CG_CREAM);
        }
    } else if (g_ui.page == PAGE_SEQ || g_ui.page == PAGE_SEQ_2 || g_ui.page == PAGE_SEQ_3 || g_ui.page == PAGE_SEQ_4) {
        /* Generative Shoegaze Song Creator View: Preset Song title OR GEN+Seed + 4-bar chords + Form */
        const gaze_prog_t *pr = &GAZE_PROGS[g_song.cur_prog_id % GAZE_NPROGS];
        char hdr[32];
        char nb[8];
        if (g_song.preset_song < GAZE_NSONGS) {
            hdr[0] = 'P';
            hdr[1] = 0;
            ui_fmt_u(nb, g_song.preset_song + 1u);
            ui_str_cat(hdr, nb, sizeof hdr);
            ui_str_cat(hdr, ": ", sizeof hdr);
            ui_str_cat(hdr, GAZE_PRESET_SONGS[g_song.preset_song].title, sizeof hdr);
            cv_text(6, 2, &FONT_S, hdr, CG_AMBER);
        } else {
            hdr[0] = 0;
            ui_str_cat(hdr, "GEN:", sizeof hdr);
            ui_str_cat(hdr, GEN_NAMES[g_song.gen_mode % GEN_NMODES], sizeof hdr);
            ui_str_cat(hdr, g_song.evolve_on ? "  EVL:ON  #" : "  EVL:--  #", sizeof hdr);
            ui_fmt_u(nb, g_patch.seed);
            ui_str_cat(hdr, nb, sizeof hdr);
            cv_text(6, 2, &FONT_S, hdr, CG_BLUSH);
        }

        /* 4-bar chord progression cards */
        for (i = 0u; i < 4u; i++) {
            int32_t cx = 4 + (int32_t)i * 59;
            int is_cur = (g_song.playing && g_song.chord_idx == i);
            char cname[10];
            uint32_t rpc = ((uint32_t)g_patch.root_key + (uint32_t)pr->c[i].root_off) % 12u;
            format_chord_name(cname, rpc, pr->c[i].tag);
            cv_rect(cx, 20, 55, 24, is_cur ? CG_ROSE_LO : CG_CARD);
            cv_rect(cx, 20, 55, 2, is_cur ? CG_BLUSH : CG_BORDER);
            cv_text(cx + 3, 24, &FONT_S, cname, is_cur ? CG_CREAM : CG_DIM);
        }

        /* 4-Section Song Form Arc: INTRO | VERSE | WALL | HAZE */
        for (i = 0u; i < 4u; i++) {
            int32_t sx = 4 + (int32_t)i * 59;
            int is_s = (g_song.playing && g_song.section == i);
            cv_rect(sx, 47, 55, 16, is_s ? (i == SEC_WALL ? CG_AMBER : CG_ROSE) : CG_CARD);
            cv_rect(sx, 47, 55, 1, CG_BORDER);
            if (is_s && g_song.part_len && g_song.part_bar != 255u) {
                /* v0.95: how far through this part of the song */
                int32_t pw = (55 * ((int32_t)g_song.part_bar + 1)) / (int32_t)g_song.part_len;
                cv_rect(sx, 61, pw, 2, CG_CREAM);
            }
            {
                const char *sn = SEC_NAMES[i];
                int32_t tw = text_w(&FONT_S, sn);
                cv_text(sx + (55 - tw) / 2, 47, &FONT_S, sn, is_s ? CG_BG : CG_DIM);
            }
        }
    } else if (g_ui.page == PAGE_ENV) {
        /* Plotted ADSR Envelope Curve */
        cv_rect(6, 4, 228, 56, CG_CARD);
        cv_rect(6, 4, 228, 1, CG_BORDER);
        cv_rect(6, 59, 228, 1, CG_BORDER);
        int32_t ax = 12 + (g_patch.attack * 54) / 100;
        int32_t dx = ax + 10 + (g_patch.decay * 48) / 100;
        int32_t sy = 55 - (g_patch.sustain * 44) / 100;
        int32_t sx2 = dx + 38;
        int32_t rx = sx2 + 10 + (g_patch.release * 56) / 100;
        if (rx > 230) rx = 230;
        cv_line(12, 55, ax, 10, CG_ROSE_HI);
        cv_line(ax, 10, dx, sy, CG_ROSE);
        cv_line(dx, sy, sx2, sy, CG_BLUSH);
        cv_line(sx2, sy, rx, 55, CG_AMBER);
        cv_text(14, 7, &FONT_S, "ADSR ENVELOPE", CG_DIM);
    } else if (g_ui.page == PAGE_LFO) {
        /* Glide Whammy & Tape Wobble Wave Visualizer + OP2 Role */
        cv_rect(6, 4, 228, 56, CG_CARD);
        cv_rect(6, 4, 228, 1, CG_BORDER);
        cv_rect(6, 59, 228, 1, CG_BORDER);
        int32_t prev_y = 32;
        uint32_t step_ph = 32000000u + (uint32_t)g_patch.lfo_rate * 1200000u;
        uint32_t ph = 0u;
        for (i = 0u; i < 110u; i++) {
            int32_t y = 32 - ((gaze_sine(ph) * (6 + g_patch.lfo_depth / 5)) >> 15);
            if (y < 8) y = 8;
            if (y > 55) y = 55;
            if (i > 0u) cv_line(10 + (int32_t)(i - 1u) * 2, prev_y, 10 + (int32_t)i * 2, y, CG_ROSE_HI);
            prev_y = y;
            ph += step_ph;
        }
        cv_text(12, 7, &FONT_S, algo_op2_is_carrier(g_patch.algo) ? "WHAMMY LFO   OP2:CAR" : "WHAMMY LFO   OP2:MOD", CG_BLUSH);
    } else if (g_ui.page == PAGE_EDIT) {
        /* 4-Op FM Algorithm Box Diagram showing OP1..OP4 + OP2 Role */
        char hdr[28] = "4-OP FM  ALGO 1  OP2:MOD";
        hdr[14] = (char)('1' + (g_patch.algo & 7u));
        if (algo_op2_is_carrier(g_patch.algo)) { hdr[21] = 'C'; hdr[22] = 'A'; hdr[23] = 'R'; }
        cv_text(6, 2, &FONT_S, hdr, CG_BLUSH);

        /* Draw OP4, OP3, OP2, OP1 boxes with carrier/modulator highlighting */
        static const char *const OPL[4] = {"OP4", "OP3", "OP2", "OP1"};
        for (i = 0u; i < 4u; i++) {
            int32_t ox = 10 + (int32_t)i * 57;
            int is_car = (i == 3u) || (i == 2u && algo_op2_is_carrier(g_patch.algo))
                      || (i == 1u && (g_patch.algo >= 3u)) || (i == 0u && g_patch.algo == 7u);
            cv_rect(ox, 22, 46, 36, is_car ? CG_ROSE_LO : CG_CARD);
            cv_rect(ox, 22, 46, 2, (i == 2u) ? CG_AMBER : (is_car ? CG_BLUSH : CG_BORDER));
            cv_text(ox + 7, 26, &FONT_S, OPL[i], CG_CREAM);
            cv_text(ox + 9, 41, &FONT_S, is_car ? "CAR" : "MOD", is_car ? CG_AMBER : CG_DIM);
            if (i < 3u && !is_car) cv_line(ox + 46, 40, ox + 56, 40, CG_ROSE_HI);
        }
    } else if (g_ui.page == PAGE_ARP || g_ui.page == PAGE_ARP_2) {
        /* Strum stagger bars + Single-Key Shoegaze Chord Assist display */
        cv_rect(6, 4, 228, 56, CG_CARD);
        cv_rect(6, 4, 228, 1, CG_BORDER);
        cv_rect(6, 59, 228, 1, CG_BORDER);
        if (g_ui.page == PAGE_ARP_2) {
            char line[28] = "MY 4-BAR CHORDS: ";
            ui_str_cat(line, g_custom_prog_on ? "ON" : "OFF", sizeof line);
            cv_text(12, 10, &FONT_S, line, g_custom_prog_on ? CG_AMBER : CG_BLUSH);
            cv_text(12, 32, &FONT_S, "TURN K1-K4 FOR BARS 1-4", CG_DIM);
        } else {
            char line[28] = "CHORD: ";
            ui_str_cat(line, CHORD_MODE_NAMES[g_patch.chord_mode % CHORD_NMODES], sizeof line);
            ui_str_cat(line, "  ARP: ", sizeof line);
            ui_str_cat(line, ARP_MODE_NAMES[g_patch.arp_mode % ARP_NMODES], sizeof line);
            cv_text(12, 8, &FONT_S, line, CG_BLUSH);
            /* 4 guitar string stagger visualization bars */
            for (i = 0u; i < 4u; i++) {
                int32_t sy = 28 + (int32_t)i * 7;
                int32_t x0 = 16 + (int32_t)i * (4 + g_patch.strum / 6);
                cv_rect(x0, sy, 224 - x0, 4, (i == 0u) ? CG_AMBER : CG_ROSE_HI);
            }
        }
    } else {
        /* GLO / STUD page: Stereo VU meters + Routing + Key + DSP load */
        cv_rect(6, 4, 228, 56, CG_CARD);
        cv_rect(6, 4, 228, 1, CG_BORDER);
        cv_rect(6, 59, 228, 1, CG_BORDER);
        cv_text(12, 8, &FONT_S, g_patch.fx_order ? "ROUTE: POST-FUZZ (INDIE)" : "ROUTE: PRE-FUZZ (WASH)", CG_BLUSH);
        int32_t vl = (g_peak_l * 180) >> 15;
        int32_t vr = (g_peak_r * 180) >> 15;
        if (vl > 180) vl = 180;
        if (vr > 180) vr = 180;
        cv_text(12, 26, &FONT_S, "L", CG_DIM);
        cv_rect(26, 29, 180, 7, CG_BG);
        if (vl > 0) cv_rect(26, 29, vl, 7, vl > 155 ? CG_AMBER : CG_ROSE_HI);
        cv_text(12, 41, &FONT_S, "R", CG_DIM);
        cv_rect(26, 44, 180, 7, CG_BG);
        if (vr > 0) cv_rect(26, 44, vr, 7, vr > 155 ? CG_AMBER : CG_ROSE_HI);
    }

    cv_blit(0u, 42u);
}

/* Helper: draw one of the 4 knob cards inside the 240x64 knob strip */
static void ui_draw_knob_card(uint32_t idx, const char *label, const char *val_str, uint32_t pct, int hi)
{
    int32_t x = 4 + (int32_t)idx * 59;
    cv_rect(x, 3, 55, 58, CG_CARD);
    cv_rect(x, 3, 55, 2, hi ? CG_AMBER : CG_ROSE);
    cv_rect(x, 60, 55, 1, CG_BORDER);

    {
        int32_t tw = text_w(&FONT_S, label);
        cv_text(x + (55 - tw) / 2, 7, &FONT_S, label, hi ? CG_AMBER : CG_DIM);
    }
    {
        int32_t tw = text_w(&FONT_S, val_str);
        cv_text(x + (55 - tw) / 2, 25, &FONT_S, val_str, CG_CREAM);
    }
    /* Value bar */
    cv_rect(x + 5, 48, 45, 7, CG_BG);
    if (pct > 100u) pct = 100u;
    {
        int32_t bw = (int32_t)(pct * 45u / 100u);
        if (bw > 0) cv_rect(x + 5, 48, bw, 7, hi ? CG_AMBER : CG_ROSE_HI);
    }
}

/* Strip 2 (y=108..171, h=64): 4 Tactile Knob Cards (K1..K4) */
static const char *g_sr_lbl[4];
static char g_sr_val[4][10];

static void ui_draw_knobs(void)
{
    const char *lbl[4];
    char vstr[4][10];
    uint32_t pct[4];
    int hi[4] = {0, 0, 0, 0};
    uint32_t i;

    cv_begin(240u, 64u, CG_BG);

    switch (g_ui.page) {
        case PAGE_HOME:
            lbl[0] = "GLIDE"; ui_fmt_u(vstr[0], g_patch.glide);   pct[0] = g_patch.glide;
            lbl[1] = "FUZZ";  ui_fmt_u(vstr[1], g_patch.fuzz);    pct[1] = g_patch.fuzz;
            lbl[2] = "OP2";   ui_fmt_u(vstr[2], g_patch.op2_lvl); pct[2] = g_patch.op2_lvl; hi[2] = 1;
            lbl[3] = "WASH";  ui_fmt_u(vstr[3], g_patch.wash);    pct[3] = g_patch.wash;
            break;
        case PAGE_HOME_2: {
            lbl[0] = "GTR";  vstr[0][0] = 0; ui_str_cat(vstr[0], GTR_SHORT[g_patch.guitar_model % GTR_NMODELS], 10u);
            pct[0] = ((g_patch.guitar_model % GTR_NMODELS) * 100u) / (GTR_NMODELS - 1u); hi[0] = 1;
            lbl[1] = "LVOC"; vstr[1][0] = 0; ui_str_cat(vstr[1], LEAD_SHORT[g_patch.lead_voice % LEAD_NVOICES], 10u);
            pct[1] = ((g_patch.lead_voice % LEAD_NVOICES) * 100u) / (LEAD_NVOICES - 1u);
            lbl[2] = "KIT";  vstr[2][0] = 0; ui_str_cat(vstr[2], DKIT_SHORT[g_patch.drum_kit % DKIT_NMODES], 10u);
            pct[2] = ((g_patch.drum_kit % DKIT_NMODES) * 100u) / 7u;
            lbl[3] = "DRUMS"; ui_fmt_u(vstr[3], g_patch.drums); pct[3] = g_patch.drums;
            break;
        }
        case PAGE_FX_A:
            lbl[0] = "REV-B"; ui_fmt_u(vstr[0], g_patch.rev_bloom); pct[0] = g_patch.rev_bloom;
            lbl[1] = "FUZZ";  ui_fmt_u(vstr[1], g_patch.fuzz);      pct[1] = g_patch.fuzz; hi[1] = 1;
            lbl[2] = "OCTAV"; ui_fmt_u(vstr[2], g_patch.octavia);   pct[2] = g_patch.octavia;
            lbl[3] = "CABLP"; ui_fmt_u(vstr[3], g_patch.cab_lp);    pct[3] = g_patch.cab_lp;
            break;
        case PAGE_FX_B:
            lbl[0] = "CHOR";  ui_fmt_u(vstr[0], g_patch.chorus);  pct[0] = g_patch.chorus;
            lbl[1] = "DELAY"; ui_fmt_u(vstr[1], g_patch.delay);   pct[1] = g_patch.delay;
            lbl[2] = "HALL";  ui_fmt_u(vstr[2], g_patch.hall);    pct[2] = g_patch.hall; hi[2] = 1;
            lbl[3] = "SHIMR"; ui_fmt_u(vstr[3], g_patch.shimmer); pct[3] = g_patch.shimmer;
            break;
        case PAGE_FX_C:
            lbl[0] = "GTR";   vstr[0][0] = 0; ui_str_cat(vstr[0], GTR_SHORT[g_patch.guitar_model % GTR_NMODELS], 10u);
            pct[0] = ((g_patch.guitar_model % GTR_NMODELS) * 100u) / (GTR_NMODELS - 1u); hi[0] = 1;
            lbl[1] = "REVM";  vstr[1][0] = 0; ui_str_cat(vstr[1], REV_MODE_SHORT[g_patch.rev_mode % REV_NMODES], 10u);
            pct[1] = ((g_patch.rev_mode % REV_NMODES) * 100u) / (REV_NMODES - 1u);
            lbl[2] = "TRMD";  ui_fmt_u(vstr[2], g_patch.trem_depth); pct[2] = g_patch.trem_depth;
            lbl[3] = "TRMR";  ui_fmt_u(vstr[3], g_patch.trem_rate);  pct[3] = g_patch.trem_rate;
            break;
        case PAGE_FX_BYP1: {
            static const char *const BPN[7] = { "REV", "FUZZ", "TREM", "CHOR", "DLY", "HALL", "SHIM" };
            uint8_t sel = g_ui.hw_byp_sel % 7u;
            int on = !((g_fx_bypass >> sel) & 1u);
            lbl[0] = "PEDAL"; vstr[0][0] = 0; ui_str_cat(vstr[0], BPN[sel], 10u); pct[0] = (sel * 100u) / 6u; hi[0] = 1;
            lbl[1] = "STATE"; vstr[1][0] = 0; ui_str_cat(vstr[1], on ? "ON" : "BYP", 10u); pct[1] = on ? 100u : 0u; hi[1] = on;
            lbl[2] = "ALL";   vstr[2][0] = 0; ui_str_cat(vstr[2], g_fx_bypass ? "ENAB" : "ALL1", 10u); pct[2] = g_fx_bypass ? 0u : 100u;
            lbl[3] = "ORDER"; vstr[3][0] = 0; ui_str_cat(vstr[3], g_patch.fx_order ? "FZ>RV" : "RV>FZ", 10u); pct[3] = g_patch.fx_order ? 100u : 0u;
            break;
        }
        case PAGE_FX_BYP2: {
            static const char *const BN2[4] = { "CHOR", "DLY", "HALL", "SHIM" };
            for (i = 0u; i < 4u; i++) {
                int on = !((g_fx_bypass >> (i + 3u)) & 1u);
                lbl[i] = BN2[i]; vstr[i][0] = 0; ui_str_cat(vstr[i], on ? "ON" : "BYP", 10u);
                pct[i] = on ? 100u : 0u; hi[i] = on;
            }
            break;
        }
        case PAGE_FX_PADS: {
            static const char *const PD_S[6] = { "I+9", "iiim", "IV7", "Vsus", "vim", "bVII" };
            lbl[0] = "PAD";  vstr[0][0] = 0; ui_str_cat(vstr[0], PD_S[g_ui.hw_pad_idx % 6u], 10u); pct[0] = ((g_ui.hw_pad_idx % 6u) * 100u) / 5u; hi[0] = 1;
            lbl[1] = "STRM"; vstr[1][0] = 0; ui_str_cat(vstr[1], "PLAY", 10u); pct[1] = 100u;
            lbl[2] = "STOP"; vstr[2][0] = 0; ui_str_cat(vstr[2], "REL", 10u);  pct[2] = 0u;
            lbl[3] = "KEY";  vstr[3][0] = 0; ui_str_cat(vstr[3], NOTE_NAMES[g_patch.root_key % 12u], 10u); pct[3] = ((g_patch.root_key % 12u) * 100u) / 11u;
            break;
        }
        case PAGE_ENV:
            lbl[0] = "ATK";   ui_fmt_u(vstr[0], g_patch.attack);  pct[0] = g_patch.attack;
            lbl[1] = "DEC";   ui_fmt_u(vstr[1], g_patch.decay);   pct[1] = g_patch.decay;
            lbl[2] = "SUS";   ui_fmt_u(vstr[2], g_patch.sustain); pct[2] = g_patch.sustain;
            lbl[3] = "REL";   ui_fmt_u(vstr[3], g_patch.release); pct[3] = g_patch.release; hi[3] = 1;
            break;
        case PAGE_LFO:
            lbl[0] = "RATE";  ui_fmt_u(vstr[0], g_patch.lfo_rate);  pct[0] = g_patch.lfo_rate;
            lbl[1] = "DEPTH"; ui_fmt_u(vstr[1], g_patch.lfo_depth); pct[1] = g_patch.lfo_depth;
            lbl[2] = "OP2";   ui_fmt_u(vstr[2], g_patch.op2_lvl);   pct[2] = g_patch.op2_lvl; hi[2] = 1;
            lbl[3] = "WOBBL"; ui_fmt_u(vstr[3], g_patch.wobble);    pct[3] = g_patch.wobble;
            break;
        case PAGE_EDIT:
            lbl[0] = "DETUN"; ui_fmt_u(vstr[0], g_patch.detune); pct[0] = g_patch.detune;
            lbl[1] = "OP2RT"; vstr[1][0] = 0; ui_str_cat(vstr[1], FM_RATIO_STR[g_patch.op2_ratio & 7u], 10u); pct[1] = (g_patch.op2_ratio * 100u) / 7u; hi[1] = 1;
            lbl[2] = "OP3LV"; ui_fmt_u(vstr[2], g_patch.op3_lvl); pct[2] = g_patch.op3_lvl;
            lbl[3] = "OP4FB"; ui_fmt_u(vstr[3], g_patch.op4_fb);  pct[3] = g_patch.op4_fb;
            break;
        case PAGE_SEQ: {
            lbl[0] = "BPM";   ui_fmt_u(vstr[0], g_patch.bpm);     pct[0] = ((g_patch.bpm - 60u) * 100u) / 110u;
            lbl[1] = "SONG";
            if (g_song.preset_song < GAZE_NSONGS) {
                vstr[1][0] = 'P';
                ui_fmt_u(vstr[1] + 1, g_song.preset_song + 1u);
                pct[1] = ((g_song.preset_song + 1u) * 100u) / GAZE_NSONGS;
            } else {
                vstr[1][0] = '#';
                ui_fmt_u(vstr[1] + 1, g_patch.seed);
                pct[1] = g_patch.seed;
            }
            hi[1] = 1;
            lbl[2] = "GROOV"; vstr[2][0] = 0; ui_str_cat(vstr[2], GRV_SHORT[g_patch.drum_groove % GRV_NMODES], 10u);
            pct[2] = ((g_patch.drum_groove % GRV_NMODES) * 100u) / (GRV_NMODES - 1u); hi[2] = (g_patch.drum_groove % GRV_NMODES) != GRV_AUTO;
            lbl[3] = "FILLS"; vstr[3][0] = 0; ui_str_cat(vstr[3], FILL_SHORT[g_patch.drum_fill % FILL_NMODES], 10u);
            pct[3] = ((g_patch.drum_fill % FILL_NMODES) * 100u) / (FILL_NMODES - 1u);
            break;
        }
        case PAGE_SEQ_2: {
            static const char *const LO_S[3] = { "LOW", "MID", "HIGH" };
            lbl[0] = "SLOT"; vstr[0][0] = 'S'; vstr[0][1] = (char)('1' + (g_seq_slot_idx & 7u)); vstr[0][2] = 0; pct[0] = ((g_seq_slot_idx & 7u) * 100u) / 7u; hi[0] = (g_seq_slots[g_seq_slot_idx & 7u].len > 0u);
            lbl[1] = "LLVL"; ui_fmt_u(vstr[1], g_patch.lead); pct[1] = g_patch.lead;
            lbl[2] = "LOCT"; vstr[2][0] = 0; ui_str_cat(vstr[2], LO_S[g_patch.lead_oct % 3u], 10u); pct[2] = ((g_patch.lead_oct % 3u) * 100u) / 2u;
            lbl[3] = "LVOC"; vstr[3][0] = 0; ui_str_cat(vstr[3], LEAD_SHORT[g_patch.lead_voice % LEAD_NVOICES], 10u); pct[3] = ((g_patch.lead_voice % LEAD_NVOICES) * 100u) / (LEAD_NVOICES - 1u); hi[3] = 1;
            break;
        }
        case PAGE_SEQ_3: {
            static const char *const SM_S[3] = { "SLOT", "CHN", "SECT" };
            lbl[0] = "MODE"; vstr[0][0] = 0; ui_str_cat(vstr[0], SM_S[g_seq_play_mode % 3u], 10u); pct[0] = ((g_seq_play_mode % 3u) * 100u) / 2u; hi[0] = 1;
            lbl[1] = "BAND"; vstr[1][0] = 0; ui_str_cat(vstr[1], g_seq_backing ? "BAND" : "SOLO", 10u); pct[1] = g_seq_backing ? 100u : 0u; hi[1] = g_seq_backing ? 1 : 0;
            lbl[2] = "CHN+"; ui_fmt_u(vstr[2], g_seq_chain_len); pct[2] = (g_seq_chain_len * 100u) / GAZE_SEQ_CHAIN_MAX;
            lbl[3] = "CLR";  vstr[3][0] = 0; ui_str_cat(vstr[3], "RST", 10u); pct[3] = 0u;
            break;
        }
        case PAGE_SEQ_4: {
            static const char *const SL_L[4] = { "INTR", "VRSE", "WALL", "HAZE" };
            for (i = 0u; i < 4u; i++) {
                uint8_t m = g_seq_sec_map[i];
                lbl[i] = SL_L[i];
                if (m < GAZE_NSEQ_SLOTS) {
                    vstr[i][0] = 'S'; vstr[i][1] = (char)('1' + m); vstr[i][2] = 0;
                    pct[i] = (m * 100u) / 7u; hi[i] = (g_seq_slots[m].len > 0u);
                } else {
                    vstr[i][0] = 0; ui_str_cat(vstr[i], "AUTO", 10u);
                    pct[i] = 0u;
                }
            }
            break;
        }
        case PAGE_ARP:
            lbl[0] = "STRUM"; ui_fmt_u(vstr[0], g_patch.strum); pct[0] = g_patch.strum;
            lbl[1] = "CHORD"; vstr[1][0] = 0; ui_str_cat(vstr[1], CHORD_MODE_NAMES[g_patch.chord_mode % CHORD_NMODES], 10u); pct[1] = (g_patch.chord_mode * 100u) / 5u; hi[1] = 1;
            lbl[2] = "ARP";   vstr[2][0] = 0; ui_str_cat(vstr[2], ARP_MODE_NAMES[g_patch.arp_mode % ARP_NMODES], 10u); pct[2] = (g_patch.arp_mode * 100u) / 4u;
            lbl[3] = "SWING"; ui_fmt_u(vstr[3], g_patch.swing); pct[3] = g_patch.swing;
            break;
        case PAGE_ARP_2: {
            static const char *const BL[4] = { "BAR1", "BAR2", "BAR3", "BAR4" };
            static const char *const CN[8] = { "I+9", "iim9", "iiim", "IV7", "Vsus", "vim", "bVII", "Imaj" };
            for (i = 0u; i < 4u; i++) {
                uint8_t c = g_custom_prog[i] & 7u;
                lbl[i] = BL[i]; vstr[i][0] = 0; ui_str_cat(vstr[i], CN[c], 10u);
                pct[i] = (c * 100u) / 7u; hi[i] = g_custom_prog_on ? 1 : 0;
            }
            break;
        }
        case PAGE_GLO_2: {
            static const char *const SC_S[4] = { "AUTO", "VRSE", "WALL", "BRDG" };
            int fb_on = (g_punch_fx & PUNCH_FEEDBACK) != 0u;
            lbl[0] = "WIDE"; ui_fmt_u(vstr[0], g_stereo_width); pct[0] = g_stereo_width; hi[0] = 1;
            lbl[1] = "SOLO"; vstr[1][0] = 0; ui_str_cat(vstr[1], g_live_lead_mode ? "ON" : "OFF", 10u); pct[1] = g_live_lead_mode ? 100u : 0u;
            lbl[2] = "FDBK"; vstr[2][0] = 0; ui_str_cat(vstr[2], fb_on ? "ON" : "OFF", 10u); pct[2] = fb_on ? 100u : 0u;
            lbl[3] = "SCEN"; vstr[3][0] = 0; ui_str_cat(vstr[3], SC_S[g_song.scene & 3u], 10u); pct[3] = ((g_song.scene & 3u) * 100u) / 3u;
            break;
        }
        default: /* PAGE_GLO */
            lbl[0] = "WALL";  ui_fmt_u(vstr[0], g_patch.wall_lvl); pct[0] = g_patch.wall_lvl;
            lbl[1] = "BASS";  ui_fmt_u(vstr[1], g_patch.bass_lvl); pct[1] = g_patch.bass_lvl;
            lbl[2] = "MIDI";
            if (!g_ui.midi_ch) { vstr[2][0] = 'O'; vstr[2][1] = 'M'; vstr[2][2] = 'N'; vstr[2][3] = 'I'; vstr[2][4] = 0; }
            else { ui_fmt_u(vstr[2], g_ui.midi_ch); }
            pct[2] = (g_ui.midi_ch * 100u) / 16u;
            lbl[3] = "ORDER";
            vstr[3][0] = 0; ui_str_cat(vstr[3], g_patch.fx_order ? "POST" : "PRE", 10u);
            pct[3] = g_patch.fx_order ? 100u : 25u; hi[3] = 1;
            break;
    }

    for (i = 0u; i < 4u; i++) {
        uint32_t k = 0u;
        g_sr_lbl[i] = lbl[i];
        while (vstr[i][k] && k < 9u) { g_sr_val[i][k] = vstr[i][k]; k++; }
        g_sr_val[i][k] = 0;
        ui_draw_knob_card(i, lbl[i], vstr[i], pct[i], hi[i]);
    }

    cv_blit(0u, 108u);
}

static void ui_format_where(char *dst, uint32_t max_len)
{
    uint32_t i;
    char num[8];
    dst[0] = 0;
    ui_str_cat(dst, PAGE_NAMES[g_ui.page % PAGE_COUNT], max_len);
    ui_str_cat(dst, ", ", max_len);
    if (g_song.preset_song < GAZE_NSONGS) {
        ui_str_cat(dst, "P", max_len);
        ui_fmt_u(num, (uint32_t)g_song.preset_song + 1u);
        ui_str_cat(dst, num, max_len);
        ui_str_cat(dst, " ", max_len);
        ui_str_cat(dst, GAZE_PRESET_SONGS[g_song.preset_song].title, max_len);
    } else {
        ui_str_cat(dst, g_patch.name, max_len);
    }
    for (i = 0u; i < 4u; i++) {
        if (g_sr_lbl[i] && g_sr_lbl[i][0]) {
            ui_str_cat(dst, ", ", max_len);
            ui_str_cat(dst, g_sr_lbl[i], max_len);
            ui_str_cat(dst, " ", max_len);
            ui_str_cat(dst, g_sr_val[i], max_len);
        }
    }
}

/* Strip 3 (y=176..239, h=64): Live 27-Key Keyboard + Bottom Status / Toast */
static inline int ui_is_black(uint32_t note) { return (1354u >> (note % 12u)) & 1u; }

static void ui_draw_keys(uint32_t live_lit, uint32_t song_lit, uint32_t now_ms)
{
    uint32_t k, w = 0u;
    cv_begin(240u, 64u, CG_BG);

    /* 27-key keyboard (y=2..40) */
    for (k = 0u; k < 27u; k++) {
        if (!ui_is_black(53u + k)) {
            uint16_t c = (live_lit >> k & 1u) ? CG_BLUSH
                       : (song_lit >> k & 1u) ? CG_ROSE
                       : CG_KEY_W;
            cv_rect(8 + (int32_t)w * 14, 2, 13, 38, c);
            w++;
        }
    }
    for (k = 0u, w = 0u; k < 27u; k++) {
        if (ui_is_black(53u + k)) {
            uint16_t c = (live_lit >> k & 1u) ? CG_AMBER
                       : (song_lit >> k & 1u) ? CG_ROSE_HI
                       : CG_KEY_B;
            cv_rect(8 + (int32_t)w * 14 - 5, 2, 9, 24, c);
        } else {
            w++;
        }
    }

    /* Bottom status line or temporary toast message */
    if (g_ui.toast_until_ms && now_ms < g_ui.toast_until_ms) {
        cv_rect(4, 44, 232, 18, CG_ROSE_LO);
        int32_t tw = text_w(&FONT_S, g_ui.toast_msg);
        cv_text((240 - tw) / 2, 45, &FONT_S, g_ui.toast_msg, CG_CREAM);
    } else {
        char st[32] = "OCT +0  KEY ";
        char nb[8];
        st[4] = g_ui.oct < 0 ? '-' : '+';
        st[5] = (char)('0' + (g_ui.oct < 0 ? -g_ui.oct : g_ui.oct));
        ui_str_cat(st, NOTE_NAMES[g_patch.root_key % 12u], sizeof st);
        ui_str_cat(st, "  SEED ", sizeof st);
        ui_fmt_u(nb, g_patch.seed);
        ui_str_cat(st, nb, sizeof st);
        if (g_ui.sel_held) {
            cv_text(6, 45, &FONT_S, "SEL+KEY: FX / B3: FREEZE", CG_AMBER);
        } else if (g_punch_fx & PUNCH_FREEZE) {
            int32_t tw = text_w(&FONT_S, "CLOUD FREEZE ACTIVE");
            cv_text((240 - tw) / 2, 45, &FONT_S, "CLOUD FREEZE ACTIVE", CG_BLUSH);
        } else if (g_ui.page == PAGE_GLO_2) {
            char cpu_st[32] = "CPU ";
            uint32_t pct_now = (g_dsp_us * 100u) / 5805u;
            uint32_t pct_pk  = (g_dsp_peak_us * 100u) / 5805u;
            if (pct_now > 99u) pct_now = 99u;
            if (pct_pk > 99u) pct_pk = 99u;
            ui_fmt_u(nb, pct_now); ui_str_cat(cpu_st, nb, sizeof cpu_st);
            ui_str_cat(cpu_st, "%  PK ", sizeof cpu_st);
            ui_fmt_u(nb, pct_pk); ui_str_cat(cpu_st, nb, sizeof cpu_st);
            ui_str_cat(cpu_st, "%", sizeof cpu_st);
            int32_t tw = text_w(&FONT_S, cpu_st);
            cv_text((240 - tw) / 2, 45, &FONT_S, cpu_st, pct_pk > 85u ? CG_AMBER : CG_BLUSH);
        } else {
            int32_t tw = text_w(&FONT_S, st);
            cv_text((240 - tw) / 2, 45, &FONT_S, st, CG_DIM);
        }
    }

    cv_blit(0u, 176u);
}

#ifndef DINGHY_WASM
/* Crisp crimson-obsidian GAZE-1 hardware boot splash on the 240x240 TFT */
static void ui_boot_splash(void)
{
    uint32_t x;
    lcd_fill(0u, 0u, 240u, 240u, CG_BG);

    /* Double-tracked shoegaze glide waveform (y=52..116) */
    cv_begin(240u, 64u, CG_BG);
    for (x = 24u; x < 216u; x += 2u) {
        uint32_t ph = (x - 24u) * 33554432u;
        int32_t s = gaze_sine(ph);
        int32_t env = (x < 64u) ? (int32_t)(x - 24u) : (x > 176u) ? (int32_t)(216u - x) : 40;
        int32_t dy = ((s * env) >> 15) / 2;
        int32_t y_main = 32 - dy;
        int32_t y_echo = 36 - ((dy * 3) >> 2);
        if (y_echo >= 2 && y_echo < 60) cv_rect((int32_t)x, y_echo, 3, 3, CG_ROSE_LO);
        if (y_main >= 2 && y_main < 60) cv_rect((int32_t)x, y_main, 4, 4, CG_BLUSH);
    }
    cv_blit(0u, 52u);

    /* Wordmark + subtitle strip */
    cv_begin(240u, 64u, CG_BG);
    {
        const char *t1 = "GAZE-1";
        const char *t2 = "SHOEGAZE SYNTH v0.95 BETA";
        int32_t w1 = text_w(&FONT_L, t1);
        int32_t w2 = text_w(&FONT_S, t2);
        cv_text((240 - w1) / 2, 8,  &FONT_L, t1, CG_CREAM);
        cv_text((240 - w2) / 2, 42, &FONT_S, t2, CG_ROSE);
    }
    cv_blit(0u, 132u);

    /* Continuous unbroken crimson bloom frame drawn AFTER blits */
    lcd_fill(12u, 12u, 216u, 2u, CG_ROSE_LO);
    lcd_fill(12u, 226u, 216u, 2u, CG_ROSE_LO);
    lcd_fill(12u, 12u, 2u, 216u, CG_ROSE_LO);
    lcd_fill(226u, 12u, 2u, 216u, CG_ROSE_LO);
}

/* Ambient shoegaze oscilloscope screensaver (2 min idle; playback keeps running!) */
static void ui_draw_screensaver(uint32_t now_ms)
{
    uint32_t i;
    /* Subtle top bar: dim GAZE-1 wordmark + persistent battery icon */
    cv_begin(240u, 24u, CG_BG);
    cv_text(10, 4, &FONT_S, g_song.playing ? "GAZE-1  LIVE" : "GAZE-1", CG_DIM);
    {
        uint32_t bw = ((uint32_t)g_batt_pct * 13u + 50u) / 100u;
        uint16_t bc = (g_batt_pct < 20u) ? RGB(240, 64, 72)
                    : (g_batt_pct < 40u) ? CG_AMBER
                    : CG_ROSE_LO;
        if (bw > 13u) bw = 13u;
        cv_rect(210, 7, 17, 9, CG_BORDER);
        cv_rect(211, 8, 15, 7, CG_BG);
        cv_rect(227, 9, 2, 5, CG_BORDER);
        if (bw > 0u) cv_rect(212, 9, (int32_t)bw, 5, bc);
    }
    cv_blit(0u, 4u);

    /* Center 240x64 floating shoegaze oscilloscope */
    cv_begin(240u, 64u, CG_BG);
    int32_t live = (g_song.playing || g_peak_l > 64 || g_peak_r > 64) ? 1 : 0;
    if (live) {
        uint32_t base = g_scope_w;
        for (i = 0u; i < 60u; i++) {
            int32_t s = (int32_t)g_scope[(base + i) & (SCOPE_N - 1u)];
            int32_t y = 32 - ((s * 24) >> 7);
            if (y < 4) y = 4;
            if (y > 58) y = 58;
            int32_t x = (int32_t)i * 4;
            cv_rect(x, y + 3, 3, 2, CG_ROSE_LO);
            cv_rect(x, y,     3, 3, CG_BLUSH);
        }
    } else {
        uint32_t tph = now_ms * 1200000u;
        for (i = 0u; i < 60u; i++) {
            uint32_t ph = tph + i * 110000000u;
            int32_t s = gaze_sine(ph);
            int32_t y = 32 - ((s * 14) >> 15);
            int32_t x = (int32_t)i * 4;
            cv_rect(x, y, 3, 2, CG_ROSE_LO);
        }
    }
    cv_blit(0u, 88u);
}
#endif
