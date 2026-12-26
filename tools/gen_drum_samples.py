#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""GAZE-1's recorded drums: picks hits from six CC0 drum libraries, mixes their microphones, shapes them and packs
them as 4-bit IMA ADPCM into firmware/src/gaze_drum_pcm.h (committed: nobody needs this script to build Gaze).

    python3 tools/gen_drum_samples.py [CACHE_DIR]        needs git, ffmpeg, cc and numpy

All six libraries carry a CC0 1.0 licence file in their repository (github.com/sfzinstruments):
Big Rusty Drums, Frankensnare, Gogodze Phu Vol II, Swirly Drums, Unruly Drums (Karoryfer Samples) and
Virtuosity Drums (Versilian Studios / Virtuosity Musical Instruments). Pinned below."""
import ctypes, multiprocessing, os, subprocess, sys, tempfile
import numpy as np

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
CACHE = sys.argv[1] if len(sys.argv) > 1 else os.path.join(ROOT, "build", "drum-src")
OUT = os.path.join(ROOT, "firmware", "src", "gaze_drum_pcm.h")
SR = 44100
REPOS = {
    "rusty": ("karoryfer.big-rusty-drums", "f07ce00df34a46b6b08375be56fe116cf15782bc"),
    "frank": ("karoryfer.frankensnare", "9151c2d79fcbb73c65d63f78918d4ba7abc91a81"),
    "gogodze": ("karoryfer.gogodze-phu-vol-ii", "69a0274cdc39c99c3098cde1bc3789690de86d62"),
    "swirly": ("karoryfer.swirly-drums", "c40dafe0011cb2e54c0c220ff0fa308a11fc60f5"),
    "unruly": ("karoryfer.unruly-drums", "9bf75c2a1392f190cd1c264645653629f0b3a097"),
    "virt": ("virtuosity_drums", "9f04cf9a734527edfbb0a4eee1f674e45bbf71bc"),
}

def repo_dir(key):
    name, rev = REPOS[key]
    d = os.path.join(CACHE, name)
    if not os.path.isdir(d):
        os.makedirs(CACHE, exist_ok=True)
        subprocess.run(["git", "clone", "-q", "--filter=blob:none", "--no-checkout", "https://github.com/sfzinstruments/" + name, d], check=True)
    return d, rev

def load(key, path):
    d, rev = repo_dir(key)
    blob = subprocess.run(["git", "-C", d, "show", f"{rev}:Samples/{path}"], capture_output=True, check=True).stdout
    pcm = subprocess.run(["ffmpeg", "-loglevel", "error", "-i", "-", "-ac", "1", "-ar", str(SR), "-f", "f32le", "-"],
                         input=blob, capture_output=True, check=True).stdout
    return np.frombuffer(pcm, np.float32).astype(np.float64)

def eq(x, curve):
    """zero-phase-free magnitude EQ: curve is [(Hz, dB), ...], interpolated on a log axis (minimum phase, so no pre-ring)"""
    n = 1 << int(np.ceil(np.log2(len(x) * 2)))
    f = np.fft.rfftfreq(n, 1 / SR)
    fx = np.log2(np.maximum(f, 10))
    db = np.interp(fx, [np.log2(c[0]) for c in curve], [c[1] for c in curve])
    lm = db * np.log(10) / 20
    cep = np.fft.irfft(lm, n)                       # the real cepstrum folded: minimum phase
    w = np.zeros(n); w[0] = 1; w[1:n // 2] = 2; w[n // 2] = 1
    H = np.exp(np.fft.rfft(cep * w))
    return np.fft.irfft(np.fft.rfft(x, n) * H, n)[:len(x)]

def compress(x, thr_db, ratio, rel_ms, atk_ms=1.5):
    """a peak compressor: more of the shell and the room behind the stick"""
    pk = np.abs(x).max(); thr = pk * 10 ** (thr_db / 20)
    a, r = np.exp(-1 / (SR * atk_ms / 1000)), np.exp(-1 / (SR * rel_ms / 1000))
    e = 0.0; g = np.empty(len(x))
    for i, v in enumerate(np.abs(x)):
        e = v + (e - v) * (a if v > e else r)
        g[i] = 1.0 if e <= thr else (e / thr) ** (1 / ratio - 1)
    return x * g

def shape(mics, ms, rate, curve=None, comp=None, drive=0.0, speed=1.0, fade=0.45):
    """mics [(repo, path, gain)] -> mono at `rate`, trimmed to the hit, `ms` long, its end faded into silence"""
    parts = [(load(k, p), g) for k, p, g in mics]
    n = max(len(p) for p, _ in parts)
    x = np.zeros(n)
    for p, g in parts:
        x[:len(p)] += p * g / (np.abs(p).max() + 1e-9)
    on = int(np.argmax(np.abs(x) > np.abs(x).max() * 0.03))
    x = x[max(0, on - 30):][: int(SR * (ms / 1000 * speed + 0.05))]
    if speed != 1.0:                                # retuned like a tape or a sampler
        x = np.interp(np.arange(int(len(x) / speed)) * speed, np.arange(len(x)), x)
    x = eq(x, curve or [(20, -24), (32, -3), (45, 0), (20000, 0)])
    if comp:
        x = compress(x, *comp)
    if drive:
        x = x / np.abs(x).max(); x = np.tanh(x * (1 + drive)) / np.tanh(1 + drive)
    n = int(SR * ms / 1000); x = x[:n]
    f = int(len(x) * fade)
    x[-f:] *= np.cos(np.linspace(0, np.pi / 2, f)) ** 2.5
    x[:20] *= np.linspace(0, 1, 20)
    m = int(len(x) * rate / SR)                     # band-limited resample
    if rate != SR:
        pad = 2048; X = np.fft.rfft(np.concatenate([x, np.zeros(pad)])); L = len(x) + pad
        M = int(round(L * rate / SR)); Y = X[: M // 2 + 1].copy()
        k = int(len(Y) * 0.94); Y[k:] *= np.linspace(1, 0, len(Y) - k)
        x = np.fft.irfft(Y, M)[:m] * M / L
    x = x - np.linspace(x[0], x[-1], len(x))
    return x / np.abs(x).max() * 31000

ENC = r"""
#include <stdint.h>
#include <string.h>
static const int16_t ST[89]={7,8,9,10,11,12,13,14,16,17,19,21,23,25,28,31,34,37,41,45,50,55,60,66,73,80,88,97,107,118,130,143,157,173,190,209,230,253,279,307,337,371,408,449,494,544,598,658,724,796,876,963,1060,1166,1282,1411,1552,1707,1878,2066,2272,2499,2749,3024,3327,3660,4026,4428,4871,5358,5894,6484,7132,7845,8630,9493,10442,11487,12635,13899,15289,16818,18500,20350,22385,24623,27086,29794,32767};
static const int8_t IX[8]={-1,-1,-1,-1,2,4,6,8};
typedef struct{double e;int p,i,from;uint8_t c;}N;
#define W 24
/* beam search over the codes: a few dB less noise than the greedy coder */
double enc(const double*x,int n,int i0,uint8_t*out,double*dec){static N b[1<<17][W];N c[W*16];int nb=1,k,j,m;
 N cur[W];memset(cur,0,sizeof cur);cur[0].i=i0;
 for(k=0;k<n;k++){int nc=0;for(j=0;j<nb;j++)for(m=0;m<16;m++){int s=ST[cur[j].i],d=s>>3;if(m&4)d+=s;if(m&2)d+=s>>1;if(m&1)d+=s>>2;
   int p=cur[j].p+((m&8)?-d:d);if(p>32767)p=32767;if(p<-32768)p=-32768;int ix=cur[j].i+IX[m&7];if(ix<0)ix=0;if(ix>88)ix=88;
   double r=x[k]-p;N q={cur[j].e+r*r,p,ix,j,(uint8_t)m};
   int dup=0,t;for(t=0;t<nc;t++)if(c[t].p==p&&c[t].i==ix){dup=1;if(q.e<c[t].e){c[t]=q;}break;}
   if(!dup)c[nc++]=q;}
  if(nc>W){int a;for(a=0;a<W;a++){int z=a,t;for(t=a+1;t<nc;t++)if(c[t].e<c[z].e)z=t;N h=c[a];c[a]=c[z];c[z]=h;}nc=W;}
  nb=nc;for(j=0;j<nb;j++){cur[j]=c[j];b[k][j]=c[j];}}
 int z=0;for(j=1;j<nb;j++)if(cur[j].e<cur[z].e)z=j;double e=cur[z].e;
 for(k=n-1;k>=0;k--){out[k]=b[k][z].c;dec[k]=b[k][z].p;z=b[k][z].from;}return e;}
"""
def encoder():
    d = tempfile.mkdtemp(); c = os.path.join(d, "e.c"); so = os.path.join(d, "e.so")
    open(c, "w").write(ENC)
    subprocess.run(["cc", "-O2", "-shared", "-fPIC", "-w", "-o", so, c], check=True)
    f = ctypes.CDLL(so).enc; f.restype = ctypes.c_double
    return f

# ---- the kits ------------------------------------------------------------------------------------------------
B, F, G, S, U, V = "rusty", "frank", "gogodze", "swirly", "unruly", "virt"
K22, S29, H44 = 22050, 29400, 44100
def vm(mics, inst, tail):                           # Virtuosity: the same hit through several microphones
    return [(V, f"{m}/{inst}/{m}_{tail}.flac", g) for m, g in mics]
def big(inst, mics, f):
    return [(B, f"{inst}/{m}/{f}.flac", g) for m, g in mics]
KICK_ROCK = [(20, -24), (35, -6), (55, -2), (110, 3), (250, 4), (700, 6), (2500, 10), (6000, 4), (12000, -8)]
KICK_WOOD = [(20, -24), (40, -8), (60, -4), (110, 1), (250, 6), (700, 10), (2500, 10), (6000, 2), (12000, -8)]
TOM_ROCK = [(20, -24), (45, -3), (80, 0), (160, 3), (400, 3), (1000, 5), (3000, 7), (8000, 0)]
SN_FAT = [(20, -30), (90, -8), (180, 3), (400, 0), (1500, 2), (5000, 3), (14000, -2)]
DARK = [(20, -24), (35, -2), (80, 1), (250, 3), (900, 1), (2200, -3), (4500, -14), (9000, -30)]
TAPE = [(20, -30), (45, -6), (90, 2), (220, 3), (800, 2), (2500, 2), (5000, -4), (9000, -16)]
AIR = [(20, -40), (200, -24), (500, -8), (1800, 1), (5000, 0), (8000, -3), (12000, -12), (17000, -26)]
CYM = [(20, -40), (150, -18), (400, -4), (1200, 1), (5000, 0), (8000, -2), (14000, -12)]
KITS = [
  ("SHOEGAZE", "a big, rusty 1980s rock kit, close and overhead microphones", {
    "kick": [dict(mics=big("kick_24/kick", [("kick", 1), ("oh", .45)], f"k_vl12_rr{r}"), ms=330, rate=K22, curve=KICK_ROCK, comp=(-14, 3, 60), drive=.5) for r in (1, 3)],
    "snare": [dict(mics=big("snare_14/center", [("top", .8), ("btm", .5), ("oh", .8)], f"sn_center_vl9_rr{r}"), ms=340, rate=S29, curve=SN_FAT, comp=(-16, 3.5, 90), drive=.4) for r in (1, 2)],
    "ghost": [dict(mics=big("snare_14/center", [("top", .8), ("btm", .5), ("oh", .5)], "sn_center_vl4_rr1"), ms=180, rate=S29, curve=SN_FAT)],
    "tom": [dict(mics=big("tom_18/center", [("cl", 1), ("oh", .6)], "t18_vl6_rr1"), ms=560, rate=K22, curve=TOM_ROCK, comp=(-14, 2.5, 90), speed=1.12)],
    "hat": [dict(mics=big("hihat_14/tc", [("cl", .7), ("oh", .7)], f"ht_tc_vl6_rr{r}"), ms=95, rate=H44, curve=AIR) for r in (1, 2)],
    "crash": [dict(mics=big("crash_17/cr", [("oh", 1), ("cl", .4)], "cr_vl4_rr1"), ms=1250, rate=S29, curve=CYM, comp=(-18, 3, 200), fade=.7)]}),
  ("TAPE LOOP", "a small 1970s-style kit through one old microphone, saturated: a sampled loop", {
    "kick": [dict(mics=[(G, f"retro_mic/ks_vl6_rr{r}.wav", 1), (G, f"kick_mic/ks_vl6_rr{r}.wav", .7)], ms=300, rate=K22, curve=TAPE, comp=(-18, 4, 90), drive=1.4, speed=.94) for r in (1, 2)],
    "snare": [dict(mics=[(G, f"retro_mic/sc_vl6_rr{r}.wav", 1), (G, f"snare_mic/sc_vl6_rr{r}.wav", .5), (G, f"wndw_mic/sc_vl6_rr{r}.wav", .4)], ms=300, rate=K22, curve=TAPE, comp=(-20, 4.5, 110), drive=1.6, speed=.93) for r in (1, 3)],
    "ghost": [dict(mics=[(G, "retro_mic/sc_vl3_rr1.wav", 1)], ms=150, rate=K22, curve=TAPE, drive=.8, speed=.93)],
    "tom": [dict(mics=[(G, "retro_mic/tl_vl5_rr1.wav", 1), (G, "front_mic/tl_vl5_rr1.wav", .5)], ms=420, rate=K22, curve=TAPE, comp=(-16, 3, 90), drive=1.2, speed=.92)],
    "hat": [dict(mics=[(G, f"retro_mic/hc_vl4_rr{r}.wav", 1)], ms=110, rate=S29, curve=[(20, -40), (300, -14), (900, 0), (5000, 0), (10000, -8)], drive=.8) for r in (1, 2)],
    "crash": [dict(mics=[(S, "crash_broken/crash_vl10_rr1.wav", 1)], ms=1000, rate=K22, curve=[(20, -40), (200, -10), (700, 0), (5000, 0), (9000, -8)], comp=(-20, 4, 200), drive=1.2, speed=.9, fade=.7)]}),
  ("TAMB+SHKR", "hands and brushes: a cajon, a djembe, a shaker, a tambourine", {
    "kick": [dict(mics=[(S, f"cajon_kick/cajon_kick_vl9_rr{r}_front.wav", .6), (S, f"cajon_kick/cajon_kick_vl9_rr{r}_rear.wav", 1)], ms=300, rate=K22, curve=KICK_WOOD, comp=(-16, 3, 80), drive=.4) for r in (1, 2)],
    "snare": [dict(mics=[(F, f"14d_brush/top/sb_vl4_rr{r}.flac", .6), (F, f"14d_brush/oh/sb_vl4_rr{r}.flac", 1)], ms=240, rate=S29, curve=SN_FAT) for r in (1, 2)],
    "ghost": [dict(mics=[(F, "14d_brush/oh/sb_vl2_rr1.flac", 1)], ms=150, rate=S29, curve=SN_FAT)],
    "tom": [dict(mics=[(S, "djembe/djembe_vl10_rr1.wav", 1)], ms=380, rate=S29, speed=.85)],
    "hat": [dict(mics=[(V, f"perc/close/shaker/LShaker_Shake1{d}_rr2_Close.wav", 1)], ms=150, rate=H44, curve=AIR, fade=.6) for d in "DU"],
    "crash": [dict(mics=[(S, "splash/splash_vl10_rr1.wav", 1)], ms=750, rate=S29, curve=CYM, fade=.7)]}),
  ("SUBMERGED", "a marching bass drum and brushed drums heard from the far end of a hall", {
    "kick": [dict(mics=[(S, f"wetter/marching_kick/marching_kick_vl18_rr{r}_reso.wav", 1)], ms=520, rate=K22, curve=DARK, comp=(-16, 3, 160)) for r in (1,)],
    "snare": [dict(mics=[(S, f"wetter/snare_main/snare_hit_vl11_rr{r}_top.wav", 1), (S, f"wetter/snare_main/snare_hit_vl11_rr{r}_btm.wav", .7)], ms=520, rate=K22, curve=DARK, comp=(-18, 3, 200), speed=.8) for r in (1,)],
    "tom": [dict(mics=[(S, "wetter/tom_floor/tom_floor_vl11_rr1.wav", 1)], ms=620, rate=K22, curve=DARK, comp=(-16, 3, 160), speed=.9)],
    "hat": [dict(mics=[(S, "wetter/ride/ride_vl12_rr1.wav", 1)], ms=300, rate=K22, curve=[(20, -40), (300, -14), (900, 0), (4000, -2), (8000, -14)], speed=.8, fade=.7)],
    "crash": [dict(mics=[(S, "wetter/crash/crash_vl11_rr1.wav", 1)], ms=1300, rate=K22, curve=[(20, -40), (200, -8), (700, 0), (3500, -2), (8000, -14)], comp=(-20, 3, 300), speed=.75, fade=.8)]}),
  ("LIVE ROOM", "a small jazz-club kit, sticks, mostly the room microphones", {
    "kick": [dict(mics=vm([("kickmic", .8), ("room", 1), ("mid", .5)], "kick", f"kick_snon_vl4_rr{r}"), ms=360, rate=K22, comp=(-16, 3, 120), drive=.2) for r in (1, 2)],
    "snare": [dict(mics=vm([("snaremic", .6), ("room", 1), ("oh", .6)], "snare", f"snare_center_vl{v}"), ms=420, rate=S29, curve=SN_FAT, comp=(-20, 4, 160), drive=.2) for v in (33, 31)],
    "ghost": [dict(mics=vm([("snaremic", .8), ("oh", .6)], "snare", "snare_center_vl14"), ms=170, rate=S29)],
    "tom": [dict(mics=vm([("oh", .7), ("room", 1), ("mid", .5)], "ltom", "ltom_center_vl14"), ms=560, rate=K22, comp=(-16, 3, 140))],
    "hat": [dict(mics=vm([("oh", 1), ("room", .5)], "hh", f"hh_closed_vl3_rr{r}"), ms=120, rate=H44, curve=AIR) for r in (1, 2)],
    "crash": [dict(mics=vm([("oh", 1), ("room", .7)], "crash", "crash_crash_vl3_rr1"), ms=1350, rate=S29, curve=CYM, comp=(-20, 3, 250), fade=.75)]}),
  ("BRONZE WASH", "a brushed 20-inch snare, a buzzing kick, a sizzle ride and a mallet-struck cymbal", {
    "kick": [dict(mics=[(U, f"k20/out/rr{r}/kick_dirty_vl5_rr{r}.flac", 1), (U, f"k20/oh/rr{r}/kick_dirty_vl5_rr{r}.flac", .5)], ms=380, rate=K22) for r in (1, 2)],
    "snare": [dict(mics=[(F, f"20_brush/top/sn_vl6_rr{r}.flac", .6), (F, f"20_brush/oh/sn_vl6_rr{r}.flac", 1)], ms=440, rate=S29, comp=(-16, 2.5, 160)) for r in (1, 2)],
    "tom": [dict(mics=big("tom_14/brush", [("cl", .7), ("oh", 1)], "t14_b_vl5_rr1"), ms=460, rate=K22)],
    "hat": [dict(mics=big("ride_sizzle_19/rd", [("oh", 1), ("cl", .4)], f"rds_vl5_rr{r}"), ms=420, rate=S29, curve=AIR, fade=.8) for r in (1,)],
    "crash": [dict(mics=big("crash_sizzle_17/mallet", [("oh", 1), ("cl", .4)], "crs_m_vl4_rr1"), ms=1700, rate=K22, curve=CYM, comp=(-14, 2, 400), fade=.8)]}),
  ("SLAM ROOM", "every drum is a snare drum: a 20-inch kick with wires and a 22-inch snare, crushed", {
    "kick": [dict(mics=[(U, f"k20/in/rr{r}/kick_dirtiest_vl8_rr{r}.flac", 1), (U, f"k20/oh/rr{r}/kick_dirtiest_vl8_rr{r}.flac", .8)], ms=420, rate=K22, curve=KICK_WOOD, comp=(-20, 5, 160), drive=1.2, speed=.88) for r in (1, 2)],
    "snare": [dict(mics=[(F, f"22_basic/top/sn_vl7_rr{r}.flac", .6), (F, f"22_basic/oh/sn_vl7_rr{r}.flac", 1)], ms=560, rate=S29, curve=SN_FAT, comp=(-22, 5, 220), drive=1.0, speed=.92) for r in (1, 2)],
    "tom": [dict(mics=[(U, "s22/top/rr1/s22_tom_dirty_vl6_rr1.flac", .7), (U, "s22/ohl/rr1/s22_tom_dirty_vl6_rr1.flac", 1)], ms=600, rate=K22, curve=TOM_ROCK, comp=(-18, 4, 200), drive=.8, speed=.85)],
    "hat": [dict(mics=[(U, f"h14/cl/rr{r}/hh_loose_shank_vl4_rr{r}.flac", .6), (U, f"h14/ohl/rr{r}/hh_loose_shank_vl4_rr{r}.flac", 1)], ms=210, rate=S29, curve=AIR, fade=.6) for r in (1,)],
    "crash": [dict(mics=big("china_18/cn", [("oh", 1), ("cl", .4)], "cn_vl4_rr1"), ms=1300, rate=S29, curve=CYM, comp=(-20, 4, 250), drive=.6, fade=.75)]}),
  ("THUNDER WALL", "an undamped 24-inch kick, a stack of snares and an 18-inch floor tom tuned down", {
    "kick": [dict(mics=big("kick_24_nodamp/kick", [("kick", .8), ("oh", 1), ("sn", .4)], f"k_nodamp_vl6_rr{r}"), ms=560, rate=K22, curve=KICK_ROCK, comp=(-20, 4, 200), drive=.8) for r in (1, 2)],
    "snare": [dict(mics=[(F, f"ziggurat_lev1/top/sn_vl7_rr{r}.flac", .6), (F, f"ziggurat_lev1/oh/sn_vl7_rr{r}.flac", 1)], ms=480, rate=S29, curve=SN_FAT, comp=(-20, 4, 180), drive=.8) for r in (1, 2)],
    "tom": [dict(mics=big("tom_18/center", [("cl", .7), ("oh", 1), ("sn", .4)], f"t18_vl8_rr{r}"), ms=720, rate=K22, curve=TOM_ROCK, comp=(-20, 4, 220), drive=.8, speed=.84) for r in (1, 2)],
    "hat": [dict(mics=big("hihat_14/qo", [("cl", .5), ("oh", 1)], f"ht_qo_vl4_rr{r}"), ms=230, rate=S29, curve=AIR, fade=.6) for r in (1,)],
    "crash": [dict(mics=[(U, "c16/oh/rr1/cr_edge_vl5_rr1.flac", 1), (U, "c16/cl/rr1/cr_edge_vl5_rr1.flac", .4)], ms=1500, rate=S29, curve=CYM, comp=(-20, 4, 300), drive=.4, fade=.75)]}),
]
TAMBS = {                                           # shared by the kits
    "jingle": [dict(mics=[(F, f"xtra_tamb/tamb_vl4_rr{r}.flac", 1)], ms=170, rate=H44, curve=AIR, fade=.6) for r in (1, 2)],
    "shake": [dict(mics=[(V, f"perc/close/tambourine/Tamb1_Shake_rr{r}_Close.wav", 1)], ms=150, rate=S29, curve=TAPE, drive=.8, fade=.6) for r in (2, 3)],
    "bells": [dict(mics=[(V, f"perc/room/sleighbells/Sleighbells_Hit_rr{r}_Far.wav", 1)], ms=260, rate=S29, curve=AIR, fade=.7) for r in (2,)],
}
KIT_TAMB = ["jingle", "shake", "jingle", "bells", "jingle", "bells", "jingle", "shake"]
DRUMS = ["kick", "snare", "ghost", "tom", "hat", "crash"]

def render(spec):
    global _enc
    if "_enc" not in globals(): _enc = encoder()
    x = shape(**spec); n = len(x) & ~1; x = np.ascontiguousarray(x[:n])
    best = None
    for i0 in range(0, 80, 8):
        c = np.zeros(n, np.uint8); d = np.zeros(n)
        e = _enc(x.ctypes.data_as(ctypes.c_void_p), n, i0, c.ctypes.data_as(ctypes.c_void_p), d.ctypes.data_as(ctypes.c_void_p))
        if best is None or e < best[0]: best = (e, i0, c, d)
    return x, best

def main():
    data = bytearray(); table = []; notes = []
    specs = [v for t in TAMBS.values() for v in t] + [v for _, _, dr in KITS for d in DRUMS for v in dr.get(d, [])]
    for k in REPOS: repo_dir(k)                     # (clone before the workers start)
    with multiprocessing.Pool() as pool: done = iter(pool.map(render, specs, 1))
    def add(spec, label):
        x, (e, i0, c, d) = next(done); n = len(x)
        off = len(data); data.extend((c[0::2] | (c[1::2] << 4)).tobytes())
        while len(data) & 3: data.append(0)
        rate = spec["rate"]; table.append((off, n, round(rate * 65536 / SR), i0))
        notes.append(f"{label}: {spec['mics'][0][0]} {spec['mics'][0][1]}")
        print(f"{label:22s} {n / rate * 1000:5.0f} ms {n // 2:6d} B  SNR {10 * np.log10((x ** 2).sum() / e):5.1f} dB  rms {20 * np.log10(np.sqrt((x ** 2).mean()) / 32768):6.1f}")
        if os.environ.get("DUMP"):
            import wave
            w = wave.open(os.path.join(os.environ["DUMP"], label.replace(" ", "_").replace("+", "") + ".wav"), "wb"); w.setnchannels(1); w.setsampwidth(2); w.setframerate(rate); w.writeframes(np.clip(d, -32768, 32767).astype(np.int16).tobytes()); w.close()
        return len(table) - 1
    tamb = {k: (len(table), len(v), [add(s, f"tamb {k} {i + 1}") for i, s in enumerate(v)])[:2] for k, v in TAMBS.items()}
    maps = []
    for ki, (name, _, dr) in enumerate(KITS):
        row = {}
        for d in DRUMS:
            if d in dr:
                first = len(table)
                for i, s in enumerate(dr[d]): add(s, f"{name} {d} {i + 1}")
                row[d] = (first, len(dr[d]))
            else: row[d] = (row["snare"][0], 1)
        row["tamb"] = tamb[KIT_TAMB[ki]]; maps.append(row)
    print("total", len(data), "bytes,", len(table), "sounds")
    L = ["/* SPDX-License-Identifier: GPL-3.0-only (this file); the recordings: CC0 1.0 */",
         "/* Generated by tools/gen_drum_samples.py: do not edit. GAZE-1's recorded drums, 4-bit IMA ADPCM, low nibble first.",
         " * Sources (each with a CC0 1.0 licence file in its repository, github.com/sfzinstruments):"]
    L += [f" *   {REPOS[k][0]} @ {REPOS[k][1][:12]}" for k in REPOS]
    L += [f" * Kit {i} {n}: {t}" for i, (n, t, _) in enumerate(KITS)] + [" */", "#ifndef GAZE_DRUM_PCM_H", "#define GAZE_DRUM_PCM_H", ""]
    L += ["typedef struct { uint32_t off; uint16_t n; uint16_t idx0; uint32_t inc; } gd_pcm_t;   /* bytes, samples, first ADPCM step index, Q16 speed at 44.1 kHz */",
          f"static const gd_pcm_t GD_PCM[{len(table)}] = {{"]
    L += [f"    {{{o}u, {n}u, {i}u, {r}u}},   /* {k}: {t} */" for k, ((o, n, r, i), t) in enumerate(zip(table, notes))] + ["};"]
    L += ["/* per kit: first sound and number of round robins of KICK, SNARE, TOM, HAT, CRASH, TAMB, GHOST (a soft snare) */",
          "static const uint8_t GD_PCM_MAP[8][7][2] = {"]
    for (n, _, _), r in zip(KITS, maps):
        L.append("    {" + ", ".join("{%d, %d}" % r[d] for d in ("kick", "snare", "tom", "hat", "crash", "tamb", "ghost")) + "},   /* " + n + " */")
    w = np.frombuffer(bytes(data), "<u4")
    L += ["};", f"static const uint32_t GD_PCM_DATA[{len(w)}] = {{"]
    L += ["    " + ",".join("0x%xu" % v for v in w[i:i + 14]) + "," for i in range(0, len(w), 14)]
    L += ["};", "", "#endif", ""]
    open(OUT, "w").write("\n".join(L))

if __name__ == "__main__":
    main()
