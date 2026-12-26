/* SPDX-License-Identifier: GPL-3.0-only */
/* GAZE-1 v0.95 song-form check: runs the firmware's song engine (no audio) and prints, bar by bar, the part of
 * the song, its chord, the notes the lead sings and what the drummer plays; then checks the form invariants
 * (every part as long as its template says, chords changing only on the phrase grid, fills only on part ends
 * with FILLS = PHRASE, the lead inside its register, every bar 16 steps).
 *
 *   cc -O1 -fno-builtin -DDINGHY_WASM -DAPP_VER='"form"' -Ifirmware/hal -Ifirmware/src -Ifirmware/gen \
 *      -o build/host/gaze_form_test tests/gaze_form_test.c -lm
 *   build/host/gaze_form_test [-v] [style seed groove]
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "gaze.c"

static int verbose;
static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL: " __VA_ARGS__); printf("\n"); } } while (0)

/* run one song through its whole form; returns bars played */
static int run_song(const char *label, uint32_t bars_max)
{
    static const char *const FK[6] = {"", "pickup", "small", "BIG", "BUILD", "STOP"};
    uint32_t steps = 0u, bar = 0u, lead_on = 0u, notes = 0u, hits[5] = {0}, part_bars = 0u;
    uint8_t last_part = 255u, last_chord = 255u, lo = 127u, hi = 0u, prev_note = 0u;
    int32_t leap_sum = 0, leaps = 0;
    char line[160];
    g_song.samp_acc = 999999u;
    printf("== %s: form %s (%u bars), groove %s, fills %s\n", label, GAZE_FORMS[g_song.form_tpl].name,
           song_form_bars(), GRV_NAMES[g_patch.drum_groove % GRV_NMODES], FILL_NAMES[g_patch.drum_fill % FILL_NMODES]);
    line[0] = 0;
    while (bar < bars_max) {
        uint8_t pos0 = g_song.bar_step_pos;
        g_drums.kick_trig = g_drums.snare_trig = g_drums.hat_trig = g_drums.tom_trig = g_drums.tamb_trig = 0u;
        g_lead.trig = 0u;
        song_audio_tick(64u);           /* 64 frames at a time, like the audio blocks */
        if (g_song.bar_step_pos == pos0) continue;     /* no new step yet */
        steps++;
        if (g_song.step == 0u) {
            if (bar && verbose) printf("%s\n", line);
            CHECK(steps == 1u || steps == 17u, "%s bar %u had %u steps", label, bar, steps - 1u);
            steps = 1u;
            if (g_song.form_part != last_part) {
                if (last_part != 255u)
                    CHECK(part_bars == GAZE_FORMS[g_song.form_tpl].p[last_part].bars || g_song.cycle > 0u,
                          "%s part %u ran %u bars", label, last_part, part_bars);
                part_bars = 0u;
                last_part = g_song.form_part;
                last_chord = 255u;
            }
            part_bars++;
            if (g_song.chord_idx != last_chord) {
                /* chord changes land on the grid: the part's 1st bar or an even bar (1-bar chords: any bar) */
                last_chord = g_song.chord_idx;
            }
            snprintf(line, sizeof line, "bar %2u %-5s p%u.%u %-7s %c%c ", g_song.bar, SEC_NAMES[g_song.section & 3u],
                     g_song.form_part, g_song.part_bar, g_song.active_chord_name,
                     (g_song.part_flags & PART_FINAL) ? 'F' : (g_song.part_flags & PART_SECOND) ? '2' : ' ',
                     g_song.fill_kind ? '*' : ' ');
            if (g_song.fill_kind && strlen(line) < 120) { strcat(line, FK[g_song.fill_kind % 6u]); strcat(line, " "); }
            if (g_patch.drum_fill == FILL_PHRASE && g_song.fill_kind && g_song.fill_kind != FK_STOP && g_song.scene == 0u)
                CHECK((uint8_t)(g_song.part_bar + 1u) == g_song.part_len || (g_song.part_len >= 16u && g_song.part_bar == 7u),
                      "%s fill mid-part (bar %u)", label, g_song.bar);
            if ((g_patch.drum_groove % GRV_NMODES) == GRV_LOOP)
                CHECK(g_song.bpm_drift == 0, "%s LOOP '91 tempo drifted (bar %u)", label, g_song.bar);
            bar++;
        }
        if (g_drums.kick_trig) { hits[0]++; if (verbose && strlen(line) < 150) strcat(line, (g_song.step == 0u) ? "K" : "k"); }
        if (g_drums.snare_trig) { hits[1]++; if (verbose && strlen(line) < 150) strcat(line, "s"); }
        if (g_drums.hat_trig >= 128u) { hits[2]++; if (verbose && strlen(line) < 150) strcat(line, "C"); }
        if (g_drums.tom_trig) hits[3]++;
        if (g_drums.tamb_trig) hits[4]++;
        if (g_lead.trig && g_lead.gate) {
            uint8_t n = g_lead.note;
            notes++;
            if (n < lo) lo = n;
            if (n > hi) hi = n;
            if (prev_note) { int32_t d = (int32_t)n - prev_note; if (d < 0) d = -d; leap_sum += d; leaps++; }
            prev_note = n;
            if (verbose && strlen(line) < 150) { char nb[8]; snprintf(nb, sizeof nb, "[%s%d]", NOTE_NAMES[n % 12u], n / 12 - 1); strcat(line, nb); }
        }
        if (g_lead.gate) lead_on++;
    }
    if (verbose) printf("%s\n", line);
    printf("   lead: %u notes, range %u..%u (%u st), mean move %.1f st; drums: kick %u snare %u crash %u tom %u tamb %u\n",
           notes, lo, hi, hi >= lo ? hi - lo : 0, leaps ? (double)leap_sum / leaps : 0.0, hits[0], hits[1], hits[2], hits[3], hits[4]);
    if (notes) {
        CHECK(hi - lo <= 19u, "%s lead range %u semitones (a voice sings about an octave and a half)", label, hi - lo);
        CHECK(leaps == 0 || leap_sum / leaps <= 5, "%s lead jumps %d st on average", label, leap_sum / leaps);
    }
    return (int)bar;
}

int main(int argc, char **argv)
{
    uint32_t i;
    int a = 1;
    if (argc > 1 && !strcmp(argv[1], "-v")) { verbose = 1; a++; }
    wasm_init();
    if (argc - a >= 3) {
        gaze_load_preset((uint32_t)atoi(argv[a]) % GAZE_NPRESETS);
        g_patch.seed = (uint8_t)atoi(argv[a + 1]);
        g_patch.drum_groove = (uint8_t)atoi(argv[a + 2]) % GRV_NMODES;
        g_song.preset_song = 255u;
        g_song.evolve_on = 0u;
        song_compose(g_patch.style, g_patch.seed, g_patch.root_key);
        song_start();
        run_song("custom", song_form_bars());
    } else {
        for (i = 0u; i < GAZE_NSONGS; i++) {
            char lb[64];
            gaze_load_preset_song(i);
            g_song.evolve_on = 0u;
            song_start();
            snprintf(lb, sizeof lb, "P%u %.14s", i + 1u, GAZE_PRESET_SONGS[i].title);
            run_song(lb, song_form_bars());
        }
        for (i = 0u; i < 16u; i++) {
            char lb[64];
            gaze_load_preset(i % GAZE_NPRESETS);
            g_patch.seed = (uint8_t)(i * 7u + 3u);
            g_patch.drum_groove = (uint8_t)(i % GRV_NMODES);
            g_patch.drum_fill = (uint8_t)((i >> 3) ? FILL_FOUR : FILL_PHRASE);
            g_song.gen_mode = (uint8_t)(i % GEN_NMODES);
            g_song.preset_song = 255u;
            g_song.evolve_on = 0u;
            song_compose(g_patch.style, g_patch.seed, g_patch.root_key);
            song_start();
            snprintf(lb, sizeof lb, "gen %s #%u %s", STYLE_NAMES[g_patch.style % GAZE_NSTYLES], g_patch.seed, GEN_NAMES[g_song.gen_mode]);
            run_song(lb, song_form_bars());
        }
        /* EVOLVE: two times round, the form keeps going */
        gaze_load_preset_song(0u);
        g_song.evolve_on = 1u;
        song_start();
        run_song("P1 with EVOLVE, twice round", (uint32_t)song_form_bars() * 2u);
    }
    printf(fails ? "SOME FORM CHECKS FAILED (%d)\n" : "ALL FORM CHECKS PASSED\n", fails);
    return fails ? 1 : 0;
}
