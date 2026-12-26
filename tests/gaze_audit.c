/* SPDX-License-Identifier: GPL-3.0-only */
/* GAZE-1 offline audio audit: runs the exact firmware C (gaze.c, WASM platform shim) natively,
 * renders songs / live-play scenarios to 16-bit stereo WAV and reports clip / headroom stats.
 *
 *   cc -O2 -fno-builtin -DDINGHY_WASM -DAPP_VER='"audit"' -Ifirmware/hal -Ifirmware/src -Ifirmware/gen \
 *      -o build/host/gaze_audit tests/gaze_audit.c
 *   build/host/gaze_audit song 0 40 out.wav          preset song P1, 40 s
 *   build/host/gaze_audit gen  <style> <seed> 40 out.wav [groove [kit]]   generative song
 *   build/host/gaze_audit live <gtr> 20 out.wav       strums + whammy + chord pads + bypass toggles
 *   add -DGAZE_AUDIT_STEM=audit_stem for a drums/mix stem (out.wav.stem.wav); AUDIT_SOLO=mask to solo drums
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
/* With -DGAZE_AUDIT_STEM=audit_stem the drums' dry sum (mono) and the mix before the master go to a 2-channel
 * stem WAV next to the output (out.wav.stem.wav: left = drums, right = whole mix), for measuring the drums. */
#ifdef GAZE_AUDIT_STEM
#include <stdint.h>
static FILE *g_stem_f;
static uint32_t g_stem_n;
static void audit_stem(int32_t d, int32_t m)
{
    if (!g_stem_f) return;
    int16_t s[2];
    s[0] = (int16_t)(d > 32767 ? 32767 : d < -32768 ? -32768 : d);
    s[1] = (int16_t)(m > 32767 ? 32767 : m < -32768 ? -32768 : m);
    fwrite(s, 2, 2, g_stem_f);
    g_stem_n++;
}
/* AUDIT_SOLO=mask: only these drums play (1 kick, 2 snare, 4 tom, 8 hat/crash, 16 tambourine) */
#define GAZE_AUDIT_SOLO() audit_solo()
static void audit_solo(void);
#endif
#include "gaze.c"
#ifdef GAZE_AUDIT_STEM
static void audit_solo(void)
{
    static int solo = -2;
    if (solo == -2) solo = getenv("AUDIT_SOLO") ? atoi(getenv("AUDIT_SOLO")) : -1;
    if (solo < 0) return;
    if (!(solo & 1)) g_drums.kick_trig = 0;
    if (!(solo & 2)) g_drums.snare_trig = 0;
    if (!(solo & 4)) g_drums.tom_trig = 0;
    if (!(solo & 8)) g_drums.hat_trig = 0;
    if (!(solo & 16)) g_drums.tamb_trig = 0;
}
#endif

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

int main(int argc, char **argv)
{
    if (argc < 2) { fprintf(stderr, "usage: see header\n"); return 2; }
    const char *mode = argv[1];
    uint32_t secs = 30, i;
    const char *out = "audit.wav";
    int live_gtr = -1;

    wasm_init();
    if (!strcmp(mode, "song") && argc >= 5) {
        secs = (uint32_t)atoi(argv[3]); out = argv[4];
        wasm_load_preset_song((uint32_t)atoi(argv[2]));
    } else if (!strcmp(mode, "gen") && argc >= 6) {
        uint32_t style = (uint32_t)atoi(argv[2]), seed = (uint32_t)atoi(argv[3]);
        secs = (uint32_t)atoi(argv[4]); out = argv[5];
        gaze_load_preset(style % GAZE_NPRESETS);
        g_patch.seed = (uint8_t)seed;
        if (argc >= 7) g_patch.drum_groove = (uint8_t)(atoi(argv[6]) % GRV_NMODES);   /* v0.95: optional groove */
        if (argc >= 8) g_patch.drum_kit = (uint8_t)(atoi(argv[7]) % DKIT_NMODES);     /* and kit */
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
#ifdef GAZE_AUDIT_STEM
    char stem_path[512];
    snprintf(stem_path, sizeof stem_path, "%s.stem.wav", out);
    g_stem_f = wav_open(stem_path);
#endif
    uint32_t total = secs * 44100u, done = 0, clips = 0, ms = 0;
    int32_t peak = 0, prev_l = 0, prev_r = 0, maxjump = 0;
    uint64_t hot_rev = 0, hot_dly = 0, hot_fdn = 0, hot_cho = 0;
    double acc = 0.0;
    while (done < total) {
        uint32_t n = 256u;
        if (done + n > total) n = total - done;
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
            if (al >= 32767 || ar >= 32767) clips++;
            if (al > peak) peak = al;
            if (ar > peak) peak = ar;
            int32_t jl = l - prev_l, jr = r - prev_r;
            if (jl < 0) jl = -jl;
            if (jr < 0) jr = -jr;
            if (jl > maxjump) maxjump = jl;
            if (jr > maxjump) maxjump = jr;
            prev_l = l; prev_r = r;
            acc += (double)l * l + (double)r * r;
        }
        fwrite(pcm, 4, n, f);
        done += n;
        /* main loop at ~ every 5.8 ms (UI, song composing, LEDs) */
        ms += (n * 1000u) / 44100u;
        wasm_step(done / 44u);
        if ((done & 16383u) < 256u) {
            hot_rev += buf_hot(rev_buf, REV_LEN);
            hot_dly += buf_hot(dly_l, DLY_LEN) + buf_hot(dly_r, DLY_LEN);
            hot_cho += buf_hot(cho_l, CHO_LEN) + buf_hot(cho_r, CHO_LEN);
            hot_fdn += buf_hot(fdn0, FDN0_LEN) + buf_hot(fdn1, FDN1_LEN) + buf_hot(fdn2, FDN2_LEN) + buf_hot(fdn3, FDN3_LEN);
        }
    }
    wav_close(f, total);
#ifdef GAZE_AUDIT_STEM
    wav_close(g_stem_f, g_stem_n);
    fprintf(stderr, "kit %u groove %u drums %u\n", g_patch.drum_kit, g_patch.drum_groove, g_patch.drums);
    g_stem_f = 0;
#endif
    double rms = acc / (2.0 * total);
    printf("%s clips=%u peak=%d maxjump=%d rms_lin=%.1f hot(rev=%llu cho=%llu dly=%llu fdn=%llu)\n",
           out, clips, peak, maxjump, rms > 0 ? __builtin_sqrt(rms) : 0.0,
           (unsigned long long)hot_rev, (unsigned long long)hot_cho, (unsigned long long)hot_dly, (unsigned long long)hot_fdn);
    return 0;
}
