/* SPDX-License-Identifier: GPL-3.0-only */
/* GAZE-1 offline audio audit: runs the exact firmware C (gaze.c, WASM platform shim) natively,
 * renders songs / live-play scenarios and checks them for clipping and headroom.
 *
 *   cc -O2 -fno-builtin -DDINGHY_WASM -DAPP_VER='"audit"' -Ifirmware/hal -Ifirmware/src -Ifirmware/gen \
 *      -o build/host/gaze_audit tests/gaze_audit.c -lm
 *   build/host/gaze_audit check [secs] [--ceil=-1.4] [-jN] [-v]          (tests/run_audit.sh runs this)
 *                    pass/fail over every factory preset x drum kit, every preset song x drum kit and every
 *                    guitar model live (230 cases, default 90 s each, one process per case, N in parallel,
 *                    default all cores). Fails, exit 1, on any clipped sample (see AUDIT_CLIP) or a peak over
 *                    the ceiling in dBFS, or a silent render (peak under AUDIT_SILENT). -v prints every case.
 *   build/host/gaze_audit song 0 40 out.wav          preset song P1, 40 s, to 16-bit stereo WAV
 *   build/host/gaze_audit gen  <style> <seed> 40 out.wav   generative song
 *   build/host/gaze_audit live <gtr> 20 out.wav       strums + whammy + chord pads + bypass toggles
 *   All renders run at unity master. The single renders also exit 1 on a clip, a peak over the ceiling or silence.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/wait.h>
#include "gaze.c"

static FILE *wav_open(const char *path)
{
    FILE *f = fopen(path, "wb");
    if (!f) { perror(path); exit(1); }
    unsigned char hdr[44] = {0};
    fwrite(hdr, 1, 44, f);
    return f;
}

static void wav_close(FILE *f, uint32_t frames)
{
    uint32_t data = frames * 4u, riff = 36u + data, sr = 44100u, br = 44100u * 4u;
    unsigned char h[44];
    memcpy(h, "RIFF", 4); memcpy(h + 4, &riff, 4); memcpy(h + 8, "WAVEfmt ", 8);
    uint32_t fmt = 16; uint16_t pcm = 1, ch = 2, ba = 4, bits = 16;
    memcpy(h + 16, &fmt, 4); memcpy(h + 20, &pcm, 2); memcpy(h + 22, &ch, 2);
    memcpy(h + 24, &sr, 4); memcpy(h + 28, &br, 4); memcpy(h + 32, &ba, 2); memcpy(h + 34, &bits, 2);
    memcpy(h + 36, "data", 4); memcpy(h + 40, &data, 4);
    fseek(f, 0, SEEK_SET);
    fwrite(h, 1, 44, f);
    fclose(f);
}

static uint32_t buf_hot(const int16_t *b, uint32_t n)
{
    uint32_t i, c = 0;
    for (i = 0; i < n; i++) if (b[i] >= 32700 || b[i] <= -32700) c++;
    return c;
}

/* The master bus ends in soft_sat() * 14/16, so at unity master its hardest flat-topped output is 28671
 * (-1.16 dBFS): a sample there means the bus maximizer ran out and clipped. Full scale (32767) means something
 * got past the bus. Either counts as a clip. Renders run at unity master (wasm_set_master(100)), the FM-1's
 * loudest volume knob setting (platform.c master_q12 tops out at ~1.0). */
#define AUDIT_CLIP ((32767 * 14) >> 4)
/* Headroom ceiling. The bus squeezes every preset into a narrow band just under AUDIT_CLIP: on 2026-12-09 the
 * factory set peaked at -1.55 dBFS over 90 s and a preset with every level and drive at 100 reached -1.36,
 * so -1.4 passes the shipped presets and fails one pushed that hot. */
#define AUDIT_CEIL_DB (-1.4)
/* A render that never gets this loud (about -30 dBFS) is broken, not quiet. */
#define AUDIT_SILENT 1000

typedef struct {
    uint32_t clips;
    int32_t  peak, maxjump;
    double   rms;
    uint64_t hot_rev, hot_cho, hot_dly, hot_fdn;
} audit_stats_t;

/* Render secs of audio from the current state. live_gtr >= 0 runs the live-play script, force_kit >= 0 pins the
 * drum kit for the whole render (a song can change it), wav may be NULL. */
static void audit_render(uint32_t secs, int live_gtr, int force_kit, FILE *wav, audit_stats_t *st)
{
    uint32_t total = secs * 44100u, done = 0, i;
    int32_t prev_l = 0, prev_r = 0;
    double acc = 0.0;
    memset(st, 0, sizeof *st);
    while (done < total) {
        uint32_t n = 256u;
        if (done + n > total) n = total - done;
        if (force_kit >= 0) g_patch.drum_kit = (uint8_t)force_kit;
        /* live scenario script: strum / whammy / pads / bypass every few hundred ms */
        if (live_gtr >= 0) {
            uint32_t t = done / 441u; /* 10 ms ticks */
            uint32_t ph = t % 400u;
            if (ph == 0u) wasm_strum_chord(1);
            if (ph == 150u) wasm_strum_chord(0);
            if (ph >= 60u && ph < 140u) wasm_set_whammy(-(int32_t)((ph - 60u) * 12u));
            if (ph == 140u) wasm_set_whammy(0);
#ifdef GAZE_HAS_PADS
            if (ph == 200u) wasm_chord_pad((t / 400u) % 7u, 1);
            if (ph == 330u) wasm_chord_pad((t / 400u) % 7u, 0);
            if (ph == 250u) wasm_set_bypass((t / 400u) & 1u ? 0x55u : 0x2Au);
            if (ph == 380u) wasm_set_bypass(0u);
#endif
        }
        int16_t *pcm = wasm_audio_process(n);
        for (i = 0; i < n; i++) {
            int32_t l = pcm[2 * i], r = pcm[2 * i + 1];
            int32_t al = l < 0 ? -l : l, ar = r < 0 ? -r : r;
            if (al >= AUDIT_CLIP || ar >= AUDIT_CLIP) st->clips++;
            if (al > st->peak) st->peak = al;
            if (ar > st->peak) st->peak = ar;
            int32_t jl = l - prev_l, jr = r - prev_r;
            if (jl < 0) jl = -jl;
            if (jr < 0) jr = -jr;
            if (jl > st->maxjump) st->maxjump = jl;
            if (jr > st->maxjump) st->maxjump = jr;
            prev_l = l; prev_r = r;
            acc += (double)l * l + (double)r * r;
        }
        if (wav) fwrite(pcm, 4, n, wav);
        done += n;
        /* main loop at ~ every 5.8 ms (UI, song composing, LEDs) */
        wasm_step(done / 44u);
        if ((done & 16383u) < 256u) {
            st->hot_rev += buf_hot(rev_buf, REV_LEN);
            st->hot_dly += buf_hot(dly_l, DLY_LEN) + buf_hot(dly_r, DLY_LEN);
            st->hot_cho += buf_hot(cho_l, CHO_LEN) + buf_hot(cho_r, CHO_LEN);
            st->hot_fdn += buf_hot(fdn0, FDN0_LEN) + buf_hot(fdn1, FDN1_LEN) + buf_hot(fdn2, FDN2_LEN) + buf_hot(fdn3, FDN3_LEN);
        }
    }
    st->rms = total ? sqrt(acc / (2.0 * total)) : 0.0;
}

static double dbfs(int32_t v) { return v > 0 ? 20.0 * log10((double)v / 32767.0) : -200.0; }

/* Pass/fail: no clipped sample (see AUDIT_CLIP), the peak at or under the headroom ceiling, and not silent. */
static int audit_verdict(const audit_stats_t *st, int32_t ceil_peak)
{
    return st->clips == 0u && st->peak <= ceil_peak && st->peak >= AUDIT_SILENT;
}

static void audit_print(const char *name, const audit_stats_t *st)
{
    printf("%s clips=%u peak=%d (%.2f dBFS) maxjump=%d rms_lin=%.1f hot(rev=%llu cho=%llu dly=%llu fdn=%llu)",
           name, st->clips, st->peak, dbfs(st->peak), st->maxjump, st->rms,
           (unsigned long long)st->hot_rev, (unsigned long long)st->hot_cho, (unsigned long long)st->hot_dly,
           (unsigned long long)st->hot_fdn);
}

/* ---- check: every factory preset x every drum kit, every preset song x every drum kit, every guitar live ---- */
enum { CASE_PRESET, CASE_SONG, CASE_LIVE };
typedef struct { uint8_t kind, idx; int8_t kit; } audit_case_t;

static void case_name(const audit_case_t *c, char *buf, size_t n)
{
    if (c->kind == CASE_PRESET)
        snprintf(buf, n, "preset %2u %-10s kit %u %-4s", c->idx, GAZE_PRESETS[c->idx].name, (unsigned)c->kit, DKIT_SHORT[c->kit]);
    else if (c->kind == CASE_SONG)
        snprintf(buf, n, "song   %2u %-10s kit %u %-4s", c->idx, GAZE_PRESET_SONGS[c->idx].title, (unsigned)c->kit, DKIT_SHORT[c->kit]);
    else
        snprintf(buf, n, "live   %2u %-10s           ", c->idx, GTR_SHORT[c->idx]);
}

/* Runs in a fresh child process, so every case starts from the power-on state. */
static void case_run(const audit_case_t *c, uint32_t secs, audit_stats_t *st)
{
    wasm_init();
    wasm_set_master(100u);
    if (c->kind == CASE_PRESET) {
        gaze_load_preset(c->idx);
        g_patch.drum_kit = (uint8_t)c->kit;
        g_song.preset_song = 255u;
        song_compose(g_patch.style, g_patch.seed, g_patch.root_key);
        song_start();
        audit_render(secs, -1, c->kit, NULL, st);
    } else if (c->kind == CASE_SONG) {
        wasm_load_preset_song(c->idx);
        audit_render(secs, -1, c->kit, NULL, st);
    } else {
        if (g_song.playing) song_stop();
        g_patch.guitar_model = (uint8_t)(c->idx % GTR_NMODELS);
        audit_render(secs, (int)c->idx, -1, NULL, st);
    }
}

static int audit_check(uint32_t secs, double ceil_db, int jobs, int verbose)
{
    static audit_case_t cases[GAZE_NPRESETS * DKIT_NMODES + GAZE_NSONGS * DKIT_NMODES + GTR_NMODELS];
    static audit_stats_t res[sizeof cases / sizeof cases[0]];
    static int fds[sizeof cases / sizeof cases[0]];
    static pid_t pids[sizeof cases / sizeof cases[0]];
    uint32_t nc = 0, p, k, next = 0, reaped = 0, fails = 0, worst = 0;
    int32_t ceil_peak = (int32_t)floor(32767.0 * pow(10.0, ceil_db / 20.0));
    char name[64];

    for (p = 0; p < GAZE_NPRESETS; p++)
        for (k = 0; k < DKIT_NMODES; k++) cases[nc++] = (audit_case_t){CASE_PRESET, (uint8_t)p, (int8_t)k};
    for (p = 0; p < GAZE_NSONGS; p++)
        for (k = 0; k < DKIT_NMODES; k++) cases[nc++] = (audit_case_t){CASE_SONG, (uint8_t)p, (int8_t)k};
    for (p = 0; p < GTR_NMODELS; p++) cases[nc++] = (audit_case_t){CASE_LIVE, (uint8_t)p, -1};

    printf("audit check: %u cases x %u s at unity master, fail on any sample >= %d (bus ceiling, %.2f dBFS) or peak > %d (%.1f dBFS), %d jobs\n",
           nc, secs, AUDIT_CLIP, dbfs(AUDIT_CLIP), ceil_peak, ceil_db, jobs);
    fflush(stdout);
    int running = 0;
    while (reaped < nc) {
        while (next < nc && running < jobs) {
            int pfd[2];
            if (pipe(pfd)) { perror("pipe"); return 2; }
            pid_t pid = fork();
            if (pid < 0) { perror("fork"); return 2; }
            if (pid == 0) {
                audit_stats_t st;
                close(pfd[0]);
                case_run(&cases[next], secs, &st);
                if (write(pfd[1], &st, sizeof st) != (ssize_t)sizeof st) _exit(3);
                _exit(0);
            }
            close(pfd[1]);
            fds[next] = pfd[0]; pids[next] = pid;
            next++; running++;
        }
        /* reap in order, so the report reads in a stable order */
        audit_stats_t *st = &res[reaped];
        int status = 0;
        ssize_t got = read(fds[reaped], st, sizeof *st);
        close(fds[reaped]);
        waitpid(pids[reaped], &status, 0);
        running--;
        case_name(&cases[reaped], name, sizeof name);
        if (got != (ssize_t)sizeof *st || !WIFEXITED(status) || WEXITSTATUS(status) != 0) {
            printf("FAIL %s render crashed (status %d)\n", name, status);
            fails++;
        } else {
            int ok = audit_verdict(st, ceil_peak);
            if (!ok) fails++;
            if (st->peak > res[worst].peak) worst = reaped;
            if (!ok || verbose) {
                printf("%s ", ok ? "ok  " : "FAIL");
                audit_print(name, st);
                printf("\n");
            }
        }
        fflush(stdout);
        reaped++;
    }
    case_name(&cases[worst], name, sizeof name);
    printf("loudest: %s peak=%d (%.2f dBFS, %.2f dB headroom left to the ceiling)\n",
           name, res[worst].peak, dbfs(res[worst].peak), ceil_db - dbfs(res[worst].peak));
    printf("%s: %u of %u cases failed\n", fails ? "FAIL" : "PASS", fails, nc);
    return fails ? 1 : 0;
}

int main(int argc, char **argv)
{
    if (argc < 2) { fprintf(stderr, "usage: see header\n"); return 2; }
    const char *mode = argv[1];
    uint32_t secs = 30;
    const char *out = "audit.wav";
    int live_gtr = -1;

    if (!strcmp(mode, "check")) {
        double ceil_db = AUDIT_CEIL_DB;
        int jobs = (int)sysconf(_SC_NPROCESSORS_ONLN), verbose = 0, a;
        secs = 90;
        for (a = 2; a < argc; a++) {
            if (!strcmp(argv[a], "-v")) verbose = 1;
            else if (!strncmp(argv[a], "-j", 2)) jobs = atoi(argv[a] + 2);
            else if (!strncmp(argv[a], "--ceil=", 7)) ceil_db = atof(argv[a] + 7);
            else secs = (uint32_t)atoi(argv[a]);
        }
        if (jobs < 1) jobs = 1;
        if (secs < 1) secs = 1;
        return audit_check(secs, ceil_db, jobs, verbose);
    }

    wasm_init();
    wasm_set_master(100u);
    if (!strcmp(mode, "song") && argc >= 5) {
        secs = (uint32_t)atoi(argv[3]); out = argv[4];
        wasm_load_preset_song((uint32_t)atoi(argv[2]));
    } else if (!strcmp(mode, "gen") && argc >= 6) {
        uint32_t style = (uint32_t)atoi(argv[2]), seed = (uint32_t)atoi(argv[3]);
        secs = (uint32_t)atoi(argv[4]); out = argv[5];
        gaze_load_preset(style % GAZE_NPRESETS);
        g_patch.seed = (uint8_t)seed;
        g_song.preset_song = 255u;
        song_compose(g_patch.style, g_patch.seed, g_patch.root_key);
        song_start();
    } else if (!strcmp(mode, "live") && argc >= 5) {
        live_gtr = atoi(argv[2]);
        secs = (uint32_t)atoi(argv[3]); out = argv[4];
        if (g_song.playing) song_stop();
        g_patch.guitar_model = (uint8_t)(live_gtr % GTR_NMODELS);
    } else {
        fprintf(stderr, "bad args\n");
        return 2;
    }

    FILE *f = wav_open(out);
    audit_stats_t st;
    audit_render(secs, live_gtr, -1, f, &st);
    wav_close(f, secs * 44100u);
    int ok = audit_verdict(&st, (int32_t)floor(32767.0 * pow(10.0, AUDIT_CEIL_DB / 20.0)));
    audit_print(out, &st);
    printf(" %s\n", ok ? "ok" : "FAIL");
    return ok ? 0 : 1;
}
