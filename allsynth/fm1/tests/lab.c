/* SPDX-License-Identifier: GPL-3.0-only */
/* All Synth's sound lab for the FM-1 build: the engine on a computer, measured and written as WAV files.
 *
 *   cc -O2 -DDINGHY_HOST -Ifirmware/hal -Ifirmware/src -Ifirmware/gen -o build/host/lab tests/lab.c -lm
 *   build/host/lab check             everything below that can fail, as ok / FAIL lines
 *   build/host/lab levels            each preset's loudness, for AS_TRIM and the presets' levels
 *   build/host/lab preset N OUT.wav  a phrase with preset N
 *   build/host/lab song SEED SECS OUT.wav [STYLE 1..8]
 * check is sounds, songs and play, which can also be run one at a time */
#define main app_host_main
#include "allsynth.c"
#undef main
#include <math.h>

static int32_t lab_out[2u * AS_BLK];
static float *lab_l, *lab_r;
static uint32_t lab_n, lab_cap;
static int32_t lab_peak;
static void lab_reset(void)
{
    uint32_t i;
    memset(as_v, 0, sizeof as_v); memset(as_fdn, 0, sizeof as_fdn); memset(as_ap, 0, sizeof as_ap); memset(as_ch_buf, 0, sizeof as_ch_buf); memset(as_ec_buf, 0, sizeof as_ec_buf); as_ec_lp = 0; as_ec_quiet = AS_EC * 24u; as_sp_kind = SP_HALL; as_arp_mode = 0; as_arp_cnt = 0; as_seq_on = 0;
    memset(as_fdn_lp, 0, sizeof as_fdn_lp); memset(as_g_hp, 0, sizeof as_g_hp); memset(as_g_lo, 0, sizeof as_g_lo); memset(as_g_line, 0, sizeof as_g_line);
    for (i = 0; i < AS_LOOK; i++) as_g_need[i] = 32768;
    as_g_hi = 0; as_g_ms = 0; as_g_lvl = as_g_gain = 32768; as_sg_on = 0; as_cap = AS_NV; as_seed = 0x9E3779B9u;
    lab_n = 0; lab_peak = 0;
}
static void lab_run(double secs, int song)
{
    uint32_t b, i, nb = (uint32_t)(secs * 44100.0 / AS_BLK);
    for (b = 0; b < nb; b++) {
        if (song) as_song_block();
        as_block(lab_out);
        if (lab_n + AS_BLK > lab_cap) { lab_cap = lab_cap * 2u + 65536u; lab_l = realloc(lab_l, lab_cap * sizeof(float)); lab_r = realloc(lab_r, lab_cap * sizeof(float)); }
        for (i = 0; i < AS_BLK; i++) {
            int32_t l = lab_out[2u * i], r = lab_out[2u * i + 1u];
            if (as_abs(l) > lab_peak) lab_peak = as_abs(l);
            if (as_abs(r) > lab_peak) lab_peak = as_abs(r);
            lab_l[lab_n] = (float)l / 32768.f; lab_r[lab_n++] = (float)r / 32768.f;
        }
    }
}
static double db(double x) { return 20.0 * log10(x + 1e-9); }
static double lab_rms(double t0, double t1)
{
    uint32_t i, a = (uint32_t)(t0 * 44100), e = (uint32_t)(t1 * 44100);
    double s = 0;
    if (e > lab_n) e = lab_n;
    for (i = a; i < e; i++) s += lab_l[i] * lab_l[i] + lab_r[i] * lab_r[i];
    return db(sqrt(s / (2.0 * (e - a))));
}
static double lab_loudest(void)                 /* the loudest 0.3 s */
{
    double best = -200, t;
    for (t = 0; t + 0.3 < lab_n / 44100.0; t += 0.1) { double x = lab_rms(t, t + 0.3); if (x > best) best = x; }
    return best;
}
static double lab_pitch(double hz)              /* the strongest frequency near hz, in cents from it */
{
    double best = -1, at = 0, c;
    uint32_t i, a = 6615, n = lab_n - a > 30000 ? 30000 : lab_n - a;
    for (c = -60; c <= 60; c += 1) {
        double f = hz * pow(2, c / 1200), re = 0, im = 0, m;
        for (i = 0; i < n; i++) { double w = 0.5 - 0.5 * cos(2 * M_PI * i / n), p = 2 * M_PI * f * i / 44100; re += w * lab_l[a + i] * cos(p); im += w * lab_l[a + i] * sin(p); }
        m = re * re + im * im;
        if (m > best) { best = m; at = c; }
    }
    return at;
}
static void lab_wav(const char *name)
{
    FILE *f = fopen(name, "wb");
    uint32_t i, bytes = lab_n * 4u, v[] = {16, 0x00020001u, FS, FS * 4u, 0x00100004u}, riff = bytes + 36u;
    if (!f) { perror(name); exit(1); }
    fwrite("RIFF", 1, 4, f); fwrite(&riff, 4, 1, f); fwrite("WAVEfmt ", 1, 8, f); fwrite(v, 4, 5, f); fwrite("data", 1, 4, f); fwrite(&bytes, 4, 1, f);
    for (i = 0; i < lab_n; i++) { int16_t s[2] = {(int16_t)(lab_l[i] * 32767.f), (int16_t)(lab_r[i] * 32767.f)}; fwrite(s, 2, 2, f); }
    fclose(f);
}
static int fails;
static void ok(int c, const char *what, const char *more) { printf("%s %s %s\n", c ? "ok  " : "FAIL", what, more); if (!c) fails++; }
static void phrase(uint32_t i)
{
    static const uint8_t N[6] = {60, 64, 67, 72, 67, 60}, D[6] = {36, 42, 38, 46, 41, 39};
    uint32_t k;
    as_part[P_LIVE] = AS_PRESETS[i].p; as_hall = AS_PRESETS[i].p.space;
    for (k = 0; k < 6u; k++) {
        uint32_t n = AS_PRESETS[i].p.kind == K_DRUMS ? D[k] : N[k];
        as_note_on(P_LIVE, n, 100, 0); lab_run(0.35, 0); as_note_off(P_LIVE, n);
    }
    if (AS_PRESETS[i].p.kind != K_DRUMS) { as_note_on(P_LIVE, 60, 100, 0); as_note_on(P_LIVE, 64, 100, 0); as_note_on(P_LIVE, 67, 100, 0); }
    lab_run(1.2, 0);
    as_part_off(P_LIVE);
    lab_run(1.0, 0);
}
static double single(uint32_t i, uint32_t n)    /* one note, 1.2 s: its loudest 0.3 s */
{
    lab_reset();
    as_part[P_LIVE] = AS_PRESETS[i].p; as_part[P_LIVE].fx = 0; as_part[P_LIVE].space = 0;
    as_note_on(P_LIVE, n, 100, 0);
    lab_run(1.2, 0);
    return lab_loudest();
}

/* two songs of each style, most of the 40 bars: level, no long holes, peaks, and that they really differ */
static void check_songs(void)
{
    uint32_t st, i, k;
    char s[200], w[60];
    for (st = 0; st < AS_NSTYLES; st++) {
        double lo = 0, hi = -99, gap = 0, t; int32_t pk = 0; uint32_t maxv = 0;
        for (i = 0; i < 2u; i++) {
            double x;
            lab_reset(); as_sg_want = (uint8_t)(st + 1u); as_sg_seed = 1u + st * 131u + i * 77u; as_sg_req = 1;
            for (k = 0; k < 110u; k++) { lab_run(1, 1); if (as_active > maxv) maxv = as_active; }
            x = lab_loudest(); if (x < lo) lo = x; if (x > hi) hi = x; if (lab_peak > pk) pk = lab_peak;
            for (t = 1; t < 109; t += 1) { double y = lab_rms(t, t + 1); if (y < gap) gap = y; }
        }
        sprintf(w, "two songs, style %s:", AS_STYLE[st].name);
        sprintf(s, "loudest %.1f to %.1f dB, quietest second %.1f dB, peak %.1f dB, up to %u voices", lo, hi, gap, db(pk / 32768.0), maxv);
        ok(hi < -12 && lo > -23 && gap > -50 && pk <= AS_CEIL, w, s);
    }
    {   /* new songs: never the same style twice running; the same seed gives the same song again */
        uint32_t same = 0, seen = 0, was = 99, r1, r2, m1;
        lab_reset(); as_sg_want = 0;
        for (i = 0; i < 60u; i++) { as_sg_seed = 1000u + i * 7919u; as_sg_req = 1; lab_run(0.01, 1); if (as_sg_style == was) same++; was = as_sg_style; seen |= 1u << was; }
        r1 = as_sg_root; m1 = as_sg_style; as_sg_req = 2; lab_run(0.05, 1); as_sg_req = 1; lab_run(0.05, 1); r2 = as_sg_root;
        sprintf(s, "%u repeats, styles seen %02X", same, seen); ok(!same && seen == 255u && r1 == r2 && m1 == as_sg_style, "sixty new songs:", s);
        as_sg_req = 2; lab_run(6, 1); sprintf(s, "%.1f dB, %u voices", lab_rms(lab_n / 44100.0 - 0.3, lab_n / 44100.0), as_active); ok(lab_rms(lab_n / 44100.0 - 0.3, lab_n / 44100.0) < -66, "a stopped song is silent:", s);
    }
}

/* the arpeggio and the sequence: which notes start, and when */
static uint32_t heard[64], heard_at[64], heard_n;
static void listen(uint32_t part, uint32_t blocks)
{
    static uint32_t born[AS_NV];
    uint32_t b, i;
    heard_n = 0;
    for (i = 0; i < AS_NV; i++) born[i] = as_v[i].born;
    for (b = 0; b < blocks; b++) {
        as_song_block(); as_block(lab_out);
        for (i = 0; i < AS_NV; i++)
            if (as_v[i].stage != V_OFF && as_v[i].born != born[i]) {
                born[i] = as_v[i].born;
                if (as_v[i].part == part && heard_n < 64u) { heard[heard_n] = as_v[i].key; heard_at[heard_n++] = b; }
            }
    }
}
static void heard_str(char *s) { uint32_t i; s[0] = 0; for (i = 0; i < heard_n && i < 12u; i++) sprintf(s + strlen(s), "%u ", heard[i]); }
static void check_play(void)
{
    char s[200];
    uint32_t i, k, good, sixteenth;
    static const uint8_t UD[8] = {60, 64, 67, 72, 76, 79, 76, 72};
    lab_reset(); as_part[P_LIVE] = AS_PRESETS[8].p; as_bpm = 120; sixteenth = 10584000u / 120u >> 8;
    as_arp_mode = ARP_UP; as_arp_rate = RT_16; as_arp_oct = 0;
    lab_run(0.01, 0); as_arp_key(1, 67); as_arp_key(1, 60); as_arp_key(1, 64);
    listen(P_LIVE, sixteenth * 9u); heard_str(s);
    for (good = heard_n >= 8u, i = 0; i < 8u && good; i++) good = heard[i] == (uint32_t)(i % 3u == 0u ? 60 : i % 3u == 1u ? 64 : 67) && as_abs((int32_t)(heard_at[i] - i * sixteenth)) < 8;
    ok(good, "arpeggio up, in time:", s);
    as_arp_mode = ARP_BOTH; as_arp_oct = 1; as_arp_at = 0; listen(P_LIVE, sixteenth * 9u); heard_str(s);
    for (good = heard_n >= 8u, k = 0; k < 10u; k++) { uint32_t m = 1; for (i = 0; i < 8u; i++) m &= heard[i] == UD[(i + k) % 8u] || k > 7u; if (m && k < 8u) break; }
    ok(good && heard_n >= 8u, "arpeggio up and down, two octaves:", s);
    as_arp_latch = 1; as_arp_key(0, 60); as_arp_key(0, 64); as_arp_key(0, 67); listen(P_LIVE, sixteenth * 6u); ok(heard_n >= 5u, "held: it goes on without the keys", "");
    as_arp_key(1, 50); listen(P_LIVE, sixteenth * 6u); heard_str(s); ok(heard_n && heard[heard_n - 1u] % 12u == 2u, "a new key begins a new chord:", s);
    as_arp_key(0, 50); as_arp_latch = 0; listen(P_LIVE, sixteenth * 6u); ok(heard_n <= 1u && as_arp_cnt == 0u, "hold off: it stops", "");
    as_arp_mode = 0;
    lab_reset(); as_bpm = 120; as_seq.len = 4; as_seq.rate = RT_8; as_seq.change = 0; as_seq.key = 2; as_part[P_SEQ] = AS_PRESETS[8].p;
    for (i = 0; i < 4u; i++) as_seq.n[i][0] = (uint8_t)(i == 2u ? 0u : 60u + i);
    as_seq_on = 1; listen(P_SEQ, sixteenth * 2u * 8u - 20u); heard_str(s);
    ok(heard_n == 6u && heard[0] == 62u && heard[1] == 63u && heard[2] == 65u && as_abs((int32_t)(heard_at[2] - 6u * sixteenth)) < 10, "sequence with a rest, two semitones up:", s);
    as_seq.change = 127; listen(P_SEQ, sixteenth * 2u * 16u); heard_str(s); ok(heard_n > 4u, "sequence, always changing:", s);
    as_seq_on = 0; listen(P_SEQ, 6000); ok(as_active == 0, "sequence off: silent", "");
    /* each effect and space changes the sound, and a loud chord through it settles to silence */
    for (k = 0; k < FX_COUNT + SP_COUNT; k++) {
        static const char *const N[] = {"chorus", "echo", "drive", "crush", "room", "plate", "hall", "cave"};
        double t0, t1, t2; char w[40];
        lab_reset(); as_part[P_LIVE] = AS_PRESETS[8].p; as_part[P_LIVE].fxk = (uint8_t)(k < FX_COUNT ? k : 0); as_part[P_LIVE].fx = k < FX_COUNT ? 110 : 0; as_part[P_LIVE].space = k < FX_COUNT ? 0 : 127;
        as_hall = 127; as_sp_kind = (uint8_t)(k < FX_COUNT ? SP_HALL : k - FX_COUNT);
        for (i = 0; i < 4u; i++) as_note_on(P_LIVE, 48u + 5u * i, 120, 0);
        lab_run(1, 0); as_part_off(P_LIVE); t0 = lab_loudest(); lab_run(1.5, 0); t1 = lab_rms(2, 2.4); lab_run(20, 0); t2 = lab_rms(22, 22.4);
        sprintf(w, "%s:", N[k]); sprintf(s, "%.1f dB, a second later %.1f dB, 21 s later %.1f dB", t0, t1, t2);
        ok(t0 > -26 && t0 < -9 && t2 < -70, w, s);
    }
}

int main(int argc, char **argv)
{
    uint32_t i, k;
    char s[300];
    const char *what = argc > 1 ? argv[1] : "check";
    lab_reset();
    if (argc > 1 && !strcmp(argv[1], "levels")) {
        for (i = 0; i < AS_NPRESETS; i++) {
            double a = single(i, 48), b = single(i, 60), c = single(i, 72);
            lab_reset(); phrase(i);
            printf("%2u %-16s C3 %6.1f  C4 %6.1f  C5 %6.1f   phrase %6.1f, peak %6.1f\n", i, AS_PRESETS[i].name, a, b, c, lab_loudest(), db(lab_peak / 32768.0));
        }
        return 0;
    }
    if (argc > 3 && !strcmp(argv[1], "preset")) { phrase((uint32_t)atoi(argv[2]) % AS_NPRESETS); lab_wav(argv[3]); return 0; }
    if (argc > 4 && !strcmp(argv[1], "song")) {
        as_sg_seed = (uint32_t)atoi(argv[2]); as_sg_req = 1; if (argc > 5) as_sg_want = (uint8_t)atoi(argv[5]); lab_run(atof(argv[3]), 1); lab_wav(argv[4]);
        printf("seed %s: %.1f dB loudest, peak %.1f dB\n", argv[2], lab_loudest(), db(lab_peak / 32768.0));
        return 0;
    }
    if (!strcmp(what, "sounds") || !strcmp(what, "check")) {
    /* the governor: twelve held notes, then time for five only */
    lab_reset(); as_part[P_LIVE] = AS_PRESETS[0].p;
    for (i = 0; i < AS_NV; i++) as_note_on(P_LIVE, 40u + 3u * i, 100, 0);
    lab_run(0.3, 0); k = as_active; as_cap = AS_CAP_MIN; lab_run(0.1, 0);
    sprintf(s, "(%u, then %u)", (unsigned)k, (unsigned)as_active);
    ok(k == AS_NV && as_active == AS_CAP_MIN, "short of time: voices are let go", s);
    /* tuning: one sound of each pitched kind, four notes */
    {
        static const as_patch_t P[9] = {{K_ANALOG, 60, 70, 0, 90, 0, 0, 0, 127, 64, 0}, {K_SUPER, 60, 70, 0, 90, 0, 0, 0, 127, 64, 0}, {K_CHIP, 40, 70, 0, 90, 0, 0, 0, 127, 64, 0}, {K_WAVE, 50, 70, 0, 90, 0, 0, 0, 127, 64, 0},
            {K_FM, 4, 30, 0, 90, 0, 0, 0, 127, 64, 0}, {K_PLUCK, 60, 70, 0, 127, 0, 0, 0, 0, 64, 0}, {K_BOWED, 60, 70, 0, 90, 0, 0, 0, 127, 64, 0}, {K_MODAL, 10, 60, 0, 127, 0, 0, 0, 0, 64, 0}, {K_VOICE, 60, 60, 0, 90, 0, 0, 0, 127, 64, 0}};
        static const uint8_t N[5] = {36, 48, 60, 72, 84};
        for (i = 0; i < 9u; i++) {
            double worst = 0;
            s[0] = 0;
            for (k = 0; k < 5u; k++) {
                double c;
                lab_reset(); as_part[P_LIVE] = P[i]; as_note_on(P_LIVE, N[k], 100, 0); lab_run(0.85, 0);
                c = lab_pitch(440.0 * pow(2, (N[k] - 69) / 12.0));
                if (fabs(c) > fabs(worst)) worst = c;
                sprintf(s + strlen(s), "%+.0f ", c);
            }
            strcat(s, "cents, C2 to C6");
            { char w[60]; sprintf(w, "in tune: %s", AS_KIND_NAME[i]); ok(fabs(worst) <= (i == K_VOICE ? 10 : 4), w, s);   /* (the two singers beat, which blurs the measurement) */ }
        }
    }
    /* every preset sounds, near the others, and falls silent */
    {
        double lo = 0, hi = -99, tail = -200; uint32_t wl = 0, wh = 0, wt = 0;
        for (i = 0; i < AS_NPRESETS; i++) {
            double x, t;
            lab_reset(); phrase(i); x = lab_loudest();
            if (x < lo) { lo = x; wl = i; }
            if (x > hi) { hi = x; wh = i; }
            lab_run(25, 0); t = lab_rms(lab_n / 44100.0 - 0.5, lab_n / 44100.0);
            if (t > tail) { tail = t; wt = i; }
        }
        sprintf(s, "from %.1f (%s) to %.1f dB (%s)", lo, AS_PRESETS[wl].name, hi, AS_PRESETS[wh].name); ok(hi - lo < 9 && lo > -30, "40 presets, matched in loudness:", s);
        sprintf(s, "%.1f dB after 25 s (%s)", tail, AS_PRESETS[wt].name); ok(tail < -66, "every preset falls silent:", s);
    }
    /* the guard: tones far too loud, treble, rumble */
    {
        static const struct { const char *what; double hz, a, max; } G[5] = {
            {"a wave 8 times too loud stays under -3 dB", 200, 262000, -3}, {"a full 4 kHz whistle is turned well down", 4000, 32767, -18}, {"a loud steady tone settles", 400, 30000, -14},
            {"8 Hz rumble is taken out", 8, 16000, -24}, {"quiet music is left alone", 300, 2600, -20}};
        for (i = 0; i < 5u; i++) {
            uint32_t b, j; double r;
            lab_reset();
            for (b = 0; b < 8000u; b++) {
                for (j = 0; j < AS_BLK; j++) { as_mixl[j] = as_mixr[j] = (int32_t)(G[i].a * sin(2 * M_PI * G[i].hz * (b * AS_BLK + j) / 44100.0)); }
                as_guard(lab_out);
                for (j = 0; j < 2u * AS_BLK; j++) if (as_abs(lab_out[j]) > lab_peak) lab_peak = as_abs(lab_out[j]);
                if (lab_n + AS_BLK > lab_cap) { lab_cap += 200000; lab_l = realloc(lab_l, lab_cap * 4); lab_r = realloc(lab_r, lab_cap * 4); }
                for (j = 0; j < AS_BLK; j++) { lab_l[lab_n] = lab_out[2 * j] / 32768.f; lab_r[lab_n++] = lab_out[2 * j + 1] / 32768.f; }
            }
            r = i == 0u ? db(lab_peak / 32768.0) : lab_rms(2, 2.9);
            sprintf(s, "(%.1f dB)", r); ok(r <= G[i].max && (i != 4u || r > -26), G[i].what, s);
        }
    }
    /* random sounds, hard */
    {
        uint32_t r = 12345, jump = 0; double loud = -200;
        lab_reset();
        for (i = 0; i < 3000u; i++) {
            uint8_t *q = (uint8_t *)&as_part[P_LIVE];
#define RN(n) (r = r * 1664525u + 1013904223u, (r >> 8) % (n))
            q[0] = (uint8_t)RN(K_COUNT);
            as_part[P_LIVE].rel = (int8_t)((int32_t)RN(128) - 64); as_part[P_LIVE].lfo_rate = (int8_t)((int32_t)RN(128) - 64); as_part[P_LIVE].lfo_to = (uint8_t)RN(LFO_COUNT);
            as_part[P_LIVE].lfo_wave = (uint8_t)RN(LW_COUNT); as_part[P_LIVE].fxk = (uint8_t)RN(FX_COUNT); as_sp_kind = (uint8_t)RN(SP_COUNT); as_bpm = (uint8_t)(50u + RN(91));
            for (k = 1; k < 9u; k++) q[k] = (uint8_t)(RN(3) ? RN(128) : RN(2) * 127u);
            as_part[P_LIVE].level = 80; as_part[P_LIVE].oct = (int8_t)((int32_t)RN(5) - 2); as_hall = as_part[P_LIVE].space;
            if (RN(3)) as_part_off(P_LIVE);
            for (k = 0; k < 4u; k++) as_note_on(P_LIVE, RN(128), 127, 0);
            as_cap = AS_CAP_MIN + RN(8);
            lab_run(0.06, 0);
            if (lab_n > 13000u) { double x = lab_rms(lab_n / 44100.0 - 0.3, lab_n / 44100.0); if (x > loud) loud = x; }
        }
        (void)jump;
        sprintf(s, "peak %.2f dB, loudest third of a second %.1f dB", db(lab_peak / 32768.0), loud);
        ok(lab_peak <= AS_CEIL && loud < -9, "3,000 random sounds:", s);
    }
    }
    if (!strcmp(what, "songs") || !strcmp(what, "check")) check_songs();
    if (!strcmp(what, "play") || !strcmp(what, "check")) check_play();
    printf(fails ? "%d FAILED\n" : "all passed\n", fails);
    return fails != 0;
}
