/* SPDX-License-Identifier: GPL-3.0-only */
/* GAZE-1 Shoegaze Presets, Styles, FM Algorithms & Chord Progressions.
 * Pure integer tables — zero float, zero libc. */
#pragma once
#include <stdint.h>

#define GAZE_NPRESETS 16u
#define GAZE_NSTYLES  8u
#define GAZE_NALGO    8u

/* Shoegaze style IDs (govern generative song grammar, drum groove, strum style) */
enum {
    STYLE_LOVELESS  = 0,
    STYLE_SOON_DUB  = 1,
    STYLE_SOUVLAKI  = 2,
    STYLE_NOWHERE   = 3,
    STYLE_SOMETIMES = 4,
    STYLE_BLACKGAZE = 5,
    STYLE_AMBIENT   = 6,
    STYLE_NUGAZE    = 7
};

/* Chord assist modes on ARP page */
enum {
    CHORD_OFF = 0,
    CHORD_SUS2,
    CHORD_MAJ7,
    CHORD_ADD9,
    CHORD_MIN11,
    CHORD_OPEN5,
    CHORD_NMODES
};

/* Arp modes */
enum {
    ARP_OFF = 0,
    ARP_UP,
    ARP_DOWN,
    ARP_DRIFT,
    ARP_TREMOLO,
    ARP_NMODES
};

/* 6 Shoegaze Guitar Models */
enum {
    GTR_JAZZMASTER = 0,  /* Glidemaster: warm woody offset single-coil + 3.2kHz chime */
    GTR_JAGUAR     = 1,  /* Panther: tight short-scale offset bridge bite */
    GTR_RICK12     = 2,  /* Chime 12-Str: glassy 12-string octave chime (+12st twin!) */
    GTR_ACOUSTIC   = 3,  /* Acoustic: warm flat-top acoustic pushed into fuzz */
    GTR_TELE       = 4,  /* Twang Bridge: bright snappy angled bridge-pickup twang */
    GTR_BARITONE   = 5,  /* Baritone: sub-octave baritone wall (-12st twin!) */
    GTR_NMODELS    = 6
};

static const char *const GTR_NAMES[GTR_NMODELS] = {
    "GLIDEMSTR", "PANTHER", "CHIME 12", "ACOUSTIC", "TWANG BRG", "BARITONE"
};
static const char *const GTR_SHORT[GTR_NMODELS] = {
    "GLID", "PANT", "C12", "ACOU", "TWNG", "BARI"
};

/* 3 Dedicated Reverse Reverb Algorithms */
enum {
    REV_SPX90   = 0,  /* Reverse Gate: steep 10-tap rising backward rush */
    REV_BLOOM   = 1,  /* Cloud Bloom: diffused billowing cloud into fuzz */
    REV_BACKGRN = 2,  /* True Backward Grain: dual-head click-free time-reversed audio! */
    REV_NMODES  = 3
};

static const char *const REV_MODE_NAMES[REV_NMODES] = {
    "GATE REV", "CLD BLOOM", "TRUE BACK"
};
static const char *const REV_MODE_SHORT[REV_NMODES] = {
    "GATE", "BLOOM", "BACK"
};

/* 4 Dedicated Analog Amp Tremolo Waveforms */
enum {
    TREM_SINE  = 0,  /* Tube-amp optical bias tremolo */
    TREM_TRI   = 1,  /* Smooth linear triangle shimmer */
    TREM_CHOP  = 2,  /* Soft-edged rhythmic optical chopper */
    TREM_PAN   = 3,  /* Wide L/R stereo auto-pan tremolo swirl */
    TREM_NMODES = 4
};

static const char *const TREM_NAMES[TREM_NMODES] = {
    "SINE", "TRI", "CHOP", "PAN"
};

/* 8 Expressive Shoegaze Human Vocal Lead Voices (enum indices preserved for flash save compatibility) */
enum {
    LEAD_VOX   = 0,  /* DREAM OOH: whispered "ooh" morphing toward "oh" in choruses */
    LEAD_FLUTE = 1,  /* HAZE AAH:  breathy "oh" opening to soaring "ah" on chorus peaks */
    LEAD_EBOW  = 2,  /* CHOIR AHH: lush 3-voice (-7c/0c/+7c) tape choir "uh" -> "ah" bloom */
    LEAD_BELL  = 3,  /* ANGEL VOX: ethereal high "ooh" morphing toward airy "ee" with F3 shimmer */
    LEAD_REED  = 4,  /* SOFT HUM:  intimate closed "mm" to soft "ooh" */
    LEAD_CELLO = 5,  /* DUSK VOX:  warm low-register baritone "ooh" -> "aw" chest croon */
    LEAD_FUZZG = 6,  /* VELVET OH: warm chest-register "oh"/"aw" shoegaze vocal with husky breath */
    LEAD_GLIDE = 7,  /* SIGH ECHO: airy whisper-soft "hh-ooh" -> "hh-eh" dreamy sigh vocal */
    LEAD_NVOICES = 8
};

static const char *const LEAD_NAMES[LEAD_NVOICES] = {
    "DREAM OOH", "HAZE AAH", "CHOIR AHH", "ANGEL VOX",
    "SOFT HUM", "DUSK VOX", "VELVET OH", "SIGH ECHO"
};
static const char *const LEAD_SHORT[LEAD_NVOICES] = {
    "OOH", "AAH", "CHR", "ANG", "HUM", "DSK", "VEL", "SGH"
};
static const char *const LEAD_OCT_NAMES[3] = {
    "LOW -1", "MID 0", "HI +1"
};

/* 8 Shoegaze Percussion Styles (0..3 classic + 4..5 acoustic + 6..7 prominent wall kits) */
enum {
    DKIT_STD    = 0,  /* Full balanced shoegaze kit (kick, dual-body snare, toms, cymbals) */
    DKIT_TAPE   = 1,  /* Lo-fi 1991 sampled tape loop: muffled 2.8 kHz kit + heavy wash + 16th tambourine */
    DKIT_TAMB   = 2,  /* Percussion-only haze: airy tambourine, brushed shaker & soft distant pulse (no rock backbeat!) */
    DKIT_SUBM   = 3,  /* Ultra-distant cathedral/warehouse drums: pulled back dry, drenched in FDN hall */
    DKIT_ROOM   = 4,  /* 90s Live Room acoustic kit: felt-beater kick, pitch-drop snare, bronze metallic hats/cymbals */
    DKIT_BRUSH  = 5,  /* Bronze Wash atmospheric kit: deep pitch-drop snare, long shimmering bronze cymbals & hall wash */
    DKIT_SLAM    = 6,  /* Slam Room: spacious half-time stairwell boom groove, 26" kick, beat-3 snare bloom & tom swells */
    DKIT_THUNDER = 7,  /* Thunder Wall: relentless booming motorik tom-wall, heavy 26" kick & diffused boom chamber */
    DKIT_NMODES  = 8
};

static const char *const DKIT_NAMES[DKIT_NMODES] = {
    "SHOEGAZE", "TAPE LOOP", "TAMB+SHKR", "SUBMERGED", "LIVE ROOM", "BRONZE WASH", "SLAM ROOM", "THUNDER WLL"
};
static const char *const DKIT_SHORT[DKIT_NMODES] = {
    "KIT", "TAPE", "TAMB", "SUBM", "ROOM", "BRNZ", "SLAM", "THDR"
};

/* v0.95 Drum Grooves: what the drummer plays (the kit above is what the drums sound like).
 * AUTO keeps each style's own hand-written beat; the others are whole-song drummer parts with
 * verse / chorus / bridge / outro variations, crash-riding walls and phrase-end fills. */
enum {
    GRV_AUTO    = 0,  /* the style's own beat (and each kit's signature groove) */
    GRV_DRIVE   = 1,  /* straight 8ths rock: kick 1 & 3-and, snare 2 & 4, crash-ride in the wall */
    GRV_HALF    = 2,  /* half-time: snare on 3, slow and heavy, washes of crash in the wall */
    GRV_MOTORIK = 3,  /* krautrock pulse: four-on-the-floor kick, steady 8ths, tambourine wall */
    GRV_BAGGY   = 4,  /* Madchester shuffle: 16th hats, ghost snares, off-beat tambourine */
    GRV_TOMS    = 5,  /* floor-tom 3-3-2 pulse instead of hats: the tribal swirl */
    GRV_BLAST   = 6,  /* blackgaze: half-time verse, blast beat under the wall */
    GRV_BALLAD  = 7,  /* slow dream-pop: cross-stick, shaker, soft ride, the wall barely lifts */
    GRV_LOOP    = 8,  /* 1991 sampled loop (the Loveless way): one fat kick/snare bar + a 16th tambourine loop, played
                       * identically every bar at a dead-steady tempo, almost no cymbals, edits instead of fills */
    GRV_NMODES  = 9
};
static const char *const GRV_NAMES[GRV_NMODES] = {
    "AUTO", "DRIVE", "HALF-TIME", "MOTORIK", "BAGGY", "FLOOR TOMS", "BLAST", "BALLAD", "LOOP '91"
};
static const char *const GRV_SHORT[GRV_NMODES] = {
    "AUTO", "DRIV", "HALF", "MOTR", "BAGY", "TOMS", "BLST", "BALD", "LOOP"
};

/* v0.95 Drum Fills: when the drummer fills */
enum {
    FILL_PHRASE = 0,  /* into each new part of the song (a big one, or a snare build, into the walls) */
    FILL_OFF    = 1,  /* never: the beat just keeps going */
    FILL_FOUR   = 2,  /* also a short fill every 4 bars */
    FILL_BUSY   = 3,  /* a pickup every 2 bars and a fill every 4 */
    FILL_NMODES = 4
};
static const char *const FILL_NAMES[FILL_NMODES] = { "PHRASE", "OFF", "EVERY 4", "BUSY" };
static const char *const FILL_SHORT[FILL_NMODES] = { "PHRS", "OFF", "4BAR", "BUSY" };

/* Complete editable patch (all params 0..100 unless noted) */
typedef struct {
    char name[12];
    uint8_t style;          /* 0..7 shoegaze style */
    uint8_t algo;           /* 0..7 -> ALGO 1..8 (OP2 is Mod in 1-5,7; Carrier in 6,8) */
    uint8_t glide;          /* HOME K1: Jazzmaster whammy glide depth 0..100 */
    uint8_t fuzz;           /* HOME K2 / FXA K2: Asymmetric fuzz drive 0..100 */
    uint8_t op2_lvl;        /* HOME K3 / LFO K3: Operator 2 level 0..100 */
    uint8_t wash;           /* HOME K4: Master shoegaze wash macro 0..100 */

    /* FX Sub-page A (Pre-fuzz / Wall & Reverse Reverb) */
    uint8_t rev_bloom;      /* FXA K1: Reverse reverb wet mix 0..100 */
    uint8_t octavia;        /* FXA K3: Octave-up fuzz rectifier blend 0..100 */
    uint8_t cab_lp;         /* FXA K4: Warm cabinet LP cutoff 0..100 */

    /* FX Sub-page B (Post-fuzz / Space) */
    uint8_t chorus;         /* FXB K1: Stereo JC-120/CE-2 chorus depth 0..100 */
    uint8_t delay;          /* FXB K2: Stereo tape delay wet/fb 0..100 */
    uint8_t hall;           /* FXB K3: Post-fuzz 4-line Hadamard FDN hall 0..100 */
    uint8_t shimmer;        /* FXB K4: Octave shimmer / tape haze 0..100 */

    /* ENV page */
    uint8_t attack;         /* 0..100 */
    uint8_t decay;          /* 0..100 */
    uint8_t sustain;        /* 0..100 */
    uint8_t release;        /* 0..100 */

    /* LFO page */
    uint8_t lfo_rate;       /* 0..100 glide/whammy LFO speed */
    uint8_t lfo_depth;      /* 0..100 continuous pitch vibrato depth */
    uint8_t wobble;         /* 0..100 analog tape wow & flutter */

    /* EDIT page (4-Op FM + detune) */
    uint8_t detune;         /* 0..100 twin unison guitar/synth detune */
    uint8_t op2_ratio;      /* 0..7 index into FM ratio table */
    uint8_t op3_lvl;        /* 0..100 Operator 3 shimmer/harmonic level */
    uint8_t op4_fb;         /* 0..100 Operator 4 self-feedback grit */

    /* SEQ / Generative song defaults */
    uint8_t bpm;            /* 60..170 */
    uint8_t density;        /* 0..100 */
    uint8_t drums;          /* 0..100 */
    uint8_t lead;           /* 0..100 counter-lead level */
    uint8_t root_key;       /* 0..11 (C..B) */
    uint8_t seed;           /* 1..99 */

    /* ARP / Global */
    uint8_t strum;          /* 0..100 guitar strum stagger speed */
    uint8_t chord_mode;     /* 0..5 single-key shoegaze chord assist */
    uint8_t arp_mode;       /* 0..4 */
    uint8_t swing;          /* 0..100 */
    uint8_t wall_lvl;       /* 0..100 guitar/synth mix */
    uint8_t bass_lvl;       /* 0..100 bass mix */
    uint8_t fx_order;       /* 0 = PRE-FUZZ (iconic rev->fuzz), 1 = POST-FUZZ */

    /* FX Sub-page C: Dedicated Guitar Rig, Reverse Reverb Engine & Analog Amp Tremolo */
    uint8_t guitar_model;   /* 0..5 GTR_JAZZMASTER..GTR_BARITONE */
    uint8_t rev_mode;       /* 0..2 REV_SPX90 / REV_BLOOM / REV_BACKGRN */
    uint8_t rev_time;       /* 0..100 reverse reverb window */
    uint8_t trem_depth;     /* 0..100 analog amp tremolo depth */
    uint8_t trem_rate;      /* 0..100 tremolo rate (1.2..14 Hz) */
    uint8_t trem_shape;     /* 0..3 TREM_SINE / TRI / CHOP / PAN */

    /* Lead Instrument, Pitch Register & Percussion Character */
    uint8_t lead_voice;     /* 0..7 LEAD_VOX..LEAD_GLIDE */
    uint8_t lead_oct;       /* 0 = Low (-1 Oct), 1 = Mid (0), 2 = High (+1 Oct) */
    uint8_t drum_kit;       /* 0..7 DKIT_STD..DKIT_THUNDER */

    /* v0.95: the drummer's part (appended: older saves load with AUTO / PHRASE) */
    uint8_t drum_groove;    /* 0..8 GRV_AUTO..GRV_LOOP */
    uint8_t drum_fill;      /* 0..3 FILL_PHRASE..FILL_BUSY */
} gaze_patch_t;

/* OP2 ratio multipliers in Q4 (16 = 1.0x): 0.5, 1.0, 1.5, 2.0, 3.0, 4.0, 5.0, 7.0 */
static const uint8_t FM_RATIO_Q4[8] = {8, 16, 24, 32, 48, 64, 80, 112};
static const char *const FM_RATIO_STR[8] = {"0.5", "1.0", "1.5", "2.0", "3.0", "4.0", "5.0", "7.0"};

/* Exact 8-Algorithm topology:
 * ALGO 1..5, 7: OP2 is Modulator (modulates OP1's phase)
 * ALGO 6, 8:    OP2 is Carrier (direct into audio mix) */
static inline int algo_op2_is_carrier(uint8_t algo)
{
    return (algo == 5u || algo == 7u); /* 0-indexed: ALGO 6 (5) and ALGO 8 (7) */
}

static const char *const STYLE_NAMES[GAZE_NSTYLES] = {
    "LOVELORN", "SWOON-DUB", "SOULHAZE", "ELSEWHERE",
    "SOMEWHEN", "BLACKGAZE", "AMBIENT", "NEOGAZE"
};

static const char *const NOTE_NAMES[12] = {
    "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"
};

static const char *const CHORD_MODE_NAMES[CHORD_NMODES] = {
    "OFF", "SUS2", "MAJ7", "ADD9", "M11", "OPEN5"
};

static const char *const ARP_MODE_NAMES[ARP_NMODES] = {
    "OFF", "UP", "DOWN", "DRIFT", "TREM"
};

/* 16 curated factory shoegaze presets (diverse lead voices, registers & all 8 percussion characters) */
static const gaze_patch_t GAZE_PRESETS[GAZE_NPRESETS] = {
    /* 0: LOVELORN — Velvet Oh vocal (Mid) + Lo-fi Tape Loop drums */
    {"LOVELORN",   STYLE_LOVELESS,  2, 74, 78, 56, 82,  76, 36, 46,  68, 48, 72, 26,  14, 58, 86, 68,  34, 52, 42,  66, 3, 44, 58,  118, 76, 74, 72,  4, 11,  48, 0, 0, 12,  86, 80, 0,  GTR_JAZZMASTER, REV_SPX90,   72, 18, 38, TREM_SINE, LEAD_FUZZG, 1, DKIT_TAPE, GRV_LOOP, FILL_PHRASE},
    /* 1: SWOON-DUB — Haze Aah vocal (Mid) + Tape Loop + 16th tambourine */
    {"SWOON-DUB",  STYLE_SOON_DUB,  3, 62, 64, 62, 78,  68, 22, 56,  86, 64, 66, 30,  10, 52, 82, 60,  46, 44, 34,  58, 1, 50, 44,  112, 82, 84, 82,  2, 23,  42, 0, 0, 56,  82, 86, 0,  GTR_JAZZMASTER, REV_BLOOM,   66, 38, 46, TREM_PAN,  LEAD_FLUTE, 1, DKIT_TAPE, GRV_AUTO, FILL_PHRASE},
    /* 2: SOULHAZE — Angel Vox (Mid) + Submerged cathedral drums */
    {"SOULHAZE",   STYLE_SOUVLAKI,  5, 42, 34, 74, 90,  52, 10, 68,  84, 82, 92, 72,  26, 64, 88, 82,  28, 36, 36,  72, 3, 62, 26,   94, 66, 62, 78,  7, 37,  58, 0, 0,  8,  84, 72, 1,  GTR_JAZZMASTER, REV_BLOOM,   78, 32, 32, TREM_PAN,  LEAD_BELL,  1, DKIT_SUBM, GRV_AUTO, FILL_PHRASE},
    /* 3: ELSEWHERE — Soft Hum vocal (Mid) + 90s Live Room acoustic kit (paired w/ P6 MIST TRAIL) */
    {"ELSEWHERE",  STYLE_NOWHERE,   1, 32, 68, 72, 66,  42, 18, 72,  58, 44, 62, 18,   6, 46, 78, 52,  42, 24, 22,  52, 3, 48, 52,  122, 84, 82, 62,  9, 41,  32, 0, 0,  6,  86, 82, 1,  GTR_RICK12,     REV_SPX90,   54, 14, 52, TREM_TRI,  LEAD_REED,  1, DKIT_ROOM, GRV_AUTO, FILL_PHRASE},
    /* 4: SOMEWHEN — Dusk Vox baritone (Low -1) + Submerged distant heartbeat */
    {"SOMEWHEN",   STYLE_SOMETIMES, 4, 68, 84, 42, 84,  82, 24, 34,  56, 52, 78, 22,  32, 66, 92, 78,  22, 48, 68,  78, 1, 36, 64,   80, 58, 56, 70,  4, 53,  62, 0, 0, 10,  90, 84, 0,  GTR_ACOUSTIC,   REV_BLOOM,   84, 22, 24, TREM_SINE, LEAD_CELLO, 0, DKIT_SUBM, GRV_AUTO, FILL_PHRASE},
    /* 5: BLACKGAZE — Soaring Choir Ahh (High +1) + Booming Thunder Wall drums (paired w/ P8 SUNLIT ABYSS) */
    {"BLACKGAZE",  STYLE_BLACKGAZE, 0, 38, 88, 68, 86,  64, 44, 58,  52, 56, 88, 64,   8, 50, 90, 74,  52, 28, 26,  64, 3, 66, 74,  132, 90, 80, 76,  5, 67,  24, 0, 4,  0,  88, 78, 0,  GTR_JAGUAR,     REV_SPX90,   68, 26, 76, TREM_TRI,  LEAD_EBOW,  2, DKIT_THUNDER, GRV_AUTO, FILL_PHRASE},
    /* 6: DRIFTCLOUD — Dusk Vox cloud (Low -1) + Tambourine/Shaker haze */
    {"DRIFTCLOUD", STYLE_AMBIENT,   7, 58, 46, 66, 96,  94, 12, 44,  76, 74, 96, 68,  68, 74, 94, 94,  16, 46, 72,  82, 2, 58, 28,   66, 44, 42, 68,  1, 79,  84, 0, 0,  0,  92, 54, 0,  GTR_JAZZMASTER, REV_BACKGRN, 96, 44, 18, TREM_PAN,  LEAD_CELLO, 0, DKIT_TAMB, GRV_AUTO, FILL_PHRASE},
    /* 7: NEOGAZE — Sigh Echo vocal (Mid) + Shoegaze kit */
    {"NEOGAZE",    STYLE_NUGAZE,    3, 52, 76, 64, 76,  58, 30, 62,  72, 68, 74, 38,  10, 54, 82, 62,  38, 40, 48,  84, 3, 52, 56,  116, 80, 82, 74,  5, 89,  38, 0, 0, 14,  86, 82, 0,  GTR_TELE,       REV_SPX90,   62, 16, 48, TREM_SINE, LEAD_GLIDE, 1, DKIT_STD, GRV_AUTO, FILL_PHRASE},

    /* 8..15: Alternate Shoegaze Voicings */
    /* 8: WHILE ASLP — Warm alto Dream Ooh (Mid) + Tape Loop drums */
    {"WHILE ASLP", STYLE_LOVELESS,  2, 82, 80, 60, 84,  80, 40, 50,  72, 50, 74, 32,  12, 56, 88, 68,  38, 60, 44,  70, 3, 54, 60,  112, 80, 78, 74,  2, 17,  44, 0, 0, 10,  86, 82, 0,  GTR_JAZZMASTER, REV_SPX90,   74, 24, 42, TREM_SINE, LEAD_VOX,   1, DKIT_TAPE, GRV_LOOP, FILL_PHRASE},
    /* 9: FROM HERE — Submerged alto Dream Ooh (Low -1) + Tambourine & Shaker haze */
    {"FROM HERE",  STYLE_LOVELESS,  6, 92, 86, 48, 94,  96, 48, 40,  78, 60, 86, 34,  34, 68, 94, 86,  24, 74, 62,  80, 1, 46, 66,   88, 64, 64, 62,  6, 29,  74, 0, 0, 18,  90, 76, 0,  GTR_JAZZMASTER, REV_BACKGRN, 94, 36, 28, TREM_PAN,  LEAD_VOX,   0, DKIT_TAMB, GRV_LOOP, FILL_PHRASE},
    /* 10: ALYSIA — Breathy Haze Aah (Mid) + Shimmering Bronze Wash kit */
    {"ALYSIA",     STYLE_SOUVLAKI,  5, 36, 28, 78, 86,  44,  6, 74,  88, 80, 88, 56,  18, 60, 84, 76,  30, 32, 30,  64, 3, 60, 20,  102, 72, 68, 68,  9, 43,  50, 0, 0,  8,  84, 76, 1,  GTR_RICK12,     REV_BLOOM,   70, 28, 34, TREM_SINE, LEAD_FLUTE, 1, DKIT_BRUSH, GRV_AUTO, FILL_PHRASE},
    /* 11: MIST TRAIL — Angel Vox (Mid) + 90s Live Room acoustic kit */
    {"MIST TRAIL", STYLE_NOWHERE,   1, 28, 58, 76, 72,  42, 14, 76,  68, 54, 70, 28,   8, 48, 80, 58,  40, 26, 24,  58, 3, 52, 42,  118, 82, 80, 60,  4, 47,  36, 0, 0,  6,  84, 80, 1,  GTR_RICK12,     REV_SPX90,   58, 20, 44, TREM_TRI,  LEAD_BELL,  1, DKIT_ROOM, GRV_AUTO, FILL_PHRASE},
    /* 12: SUNDRENCH — Singing Choir Ahh (Mid) + Shoegaze kit */
    {"SUNDRENCH",  STYLE_BLACKGAZE, 2, 44, 86, 74, 88,  68, 38, 64,  62, 62, 92, 74,   8, 52, 92, 78,  48, 30, 28,  72, 3, 72, 68,  138, 92, 84, 72,  7, 61,  22, 0, 4,  0,  88, 76, 0,  GTR_JAGUAR,     REV_BLOOM,   72, 22, 72, TREM_TRI,  LEAD_EBOW,  1, DKIT_STD, GRV_AUTO, FILL_PHRASE},
    /* 13: HALO VEGA — Ethereal Angel Vox (+1) + Tambourine/Shaker haze */
    {"HALO VEGA",  STYLE_SOUVLAKI,  7, 46, 24, 84, 92,  48,  8, 78,  94, 78, 94, 80,  22, 62, 88, 84,  34, 42, 38,  76, 4, 76, 18,  108, 74, 66, 72, 11, 71,  54, 0, 0, 12,  82, 74, 1,  GTR_RICK12,     REV_BLOOM,   82, 42, 36, TREM_PAN,  LEAD_BELL,  2, DKIT_TAMB, GRV_AUTO, FILL_PHRASE},
    /* 14: SWIRL HAZE — Lush Sigh Echo (Mid) + Spacious Half-Time Slam Room boom (paired w/ P12 SOFT TREMOR) */
    {"SWIRL HAZE", STYLE_SOMETIMES, 0, 48, 86, 56, 86,  82, 28, 42,  64, 58, 82, 26,  30, 62, 90, 76,  24, 24, 36,  84, 1, 44, 72,   98, 72, 72, 58,  2, 83,  28, 0, 0,  8,  90, 84, 0,  GTR_JAZZMASTER, REV_BLOOM,   84, 26, 30, TREM_SINE, LEAD_GLIDE, 1, DKIT_SLAM, GRV_AUTO, FILL_PHRASE},
    /* 15: ALL U NEED — Velvet Oh vocal (Mid) + Booming Thunder Wall drums (paired w/ P10 SUGAR BLUR) */
    {"ALL U NEED", STYLE_LOVELESS,  3, 78, 84, 66, 82,  76, 46, 54,  66, 46, 72, 30,  10, 54, 86, 64,  44, 56, 40,  68, 3, 56, 62,  126, 86, 84, 70,  9, 97,  36, 0, 0, 10,  88, 82, 0,  GTR_JAGUAR,     REV_SPX90,   68, 48, 64, TREM_CHOP, LEAD_FUZZG, 1, DKIT_THUNDER, GRV_LOOP, FILL_PHRASE},
};

/* ---- Guitar-authentic Shoegaze Chord Voicings ----
 * Each chord has a root offset (semitones from song key), 4 guitar-spread intervals
 * (in semitones above chord root, spanning an octave+ for open-tuning magic), and a label. */
typedef struct {
    int8_t root_off;        /* semitones from song key (0..11) */
    int8_t iv[4];           /* 4 chord tones relative to chord root (e.g. 0, 7, 11, 14 = maj9!) */
    char tag[6];            /* e.g. "add9", "m11", "maj7", "sus2" */
} gaze_chord_t;

typedef struct {
    gaze_chord_t c[4];      /* 4-bar chord progression */
} gaze_prog_t;

#define GAZE_NPROGS 20u

static const gaze_prog_t GAZE_PROGS[GAZE_NPROGS] = {
    /* 0: Classic Glide — Iadd9 -> vi11 -> IVmaj7 -> Vsus4 */
    {{{0,  {0, 7, 14, 16}, "add9"}, {9,  {0, 7, 10, 17}, "m11"},  {5,  {0, 7, 11, 16}, "maj7"}, {7,  {0, 5, 12, 14}, "sus4"}}},
    /* 1: Chromatic Mediant Glide — Imaj9 -> bIIImaj7 -> VImaj7 -> Vsus2 */
    {{{0,  {0, 7, 11, 14}, "maj9"}, {3,  {0, 7, 11, 14}, "maj9"}, {8,  {0, 7, 11, 16}, "maj7"}, {7,  {0, 7, 14, 19}, "sus2"}}},
    /* 2: Heavy Mixolydian Glide — I5add9 -> bVII6 -> IVadd9 -> Isus2 */
    {{{0,  {0, 7, 12, 14}, "add9"}, {10, {0, 7, 9,  16}, "6"},    {5,  {0, 7, 14, 16}, "add9"}, {0,  {0, 7, 14, 19}, "sus2"}}},
    /* 3: Dreamy Drifting Drone — Isus2 -> IVmaj7#11 -> bVIImaj7 -> vi9 */
    {{{0,  {0, 7, 14, 19}, "sus2"}, {5,  {0, 6, 11, 16}, "m7#"},  {10, {0, 7, 11, 14}, "maj9"}, {9,  {0, 7, 10, 14}, "m9"}}},

    /* 4: Swoon-Dub — Hypnotic Baggy Mixolydian: I9sus4 -> bVIImaj7 -> I9sus4 -> IV6/9 */
    {{{0,  {0, 5, 10, 14}, "9sus"}, {10, {0, 7, 11, 14}, "maj9"}, {0,  {0, 7, 10, 14}, "9"},    {5,  {0, 9, 14, 16}, "6/9"}}},
    /* 5: Swoon-Dub Alt — Baggy Trance: Iadd9 -> bVIIadd9 -> IVmaj7 -> bVII6 */
    {{{0,  {0, 7, 14, 16}, "add9"}, {10, {0, 7, 14, 16}, "add9"}, {5,  {0, 7, 11, 14}, "maj9"}, {10, {0, 7, 9,  14}, "6/9"}}},

    /* 6: Ethereal Lydian — Imaj7 -> vi9 -> IVmaj7#11 -> V6 */
    {{{0,  {0, 7, 11, 16}, "maj7"}, {9,  {0, 7, 10, 14}, "m9"},   {5,  {0, 7, 11, 18}, "Lyd"},  {7,  {0, 9, 14, 16}, "6/9"}}},
    /* 7: Cathedral Dream — IVmaj9 -> Vadd9 -> iii7 -> vi9 */
    {{{5,  {0, 7, 11, 14}, "maj9"}, {7,  {0, 7, 14, 16}, "add9"}, {4,  {0, 7, 10, 14}, "m9"},   {9,  {0, 7, 10, 17}, "m11"}}},

    /* 8: Jangle Fuzz — Iadd9 -> bVII6 -> IVadd9 -> V7sus4 */
    {{{0,  {0, 7, 14, 16}, "add9"}, {10, {0, 7, 9,  16}, "6"},    {5,  {0, 7, 14, 16}, "add9"}, {7,  {0, 5, 10, 14}, "7sus"}}},
    /* 9: Mist Trail — Imaj7 -> Vadd9 -> vi11 -> IVmaj7 */
    {{{0,  {0, 7, 11, 16}, "maj7"}, {7,  {0, 7, 14, 16}, "add9"}, {9,  {0, 7, 10, 17}, "m11"},  {5,  {0, 7, 11, 16}, "maj7"}}},

    /* 10: Warm Tape — Slow Bittersweet Descending: Imaj7 -> vi9 -> IVsus2 -> V6 */
    {{{0,  {0, 7, 11, 16}, "maj7"}, {9,  {0, 7, 10, 14}, "m9"},   {5,  {0, 7, 14, 19}, "sus2"}, {7,  {0, 7, 9,  16}, "6"}}},
    /* 11: Heavy Dark Haze — i9 -> bVImaj7 -> iv11 -> bVIIadd9 */
    {{{0,  {0, 7, 10, 14}, "m9"},   {8,  {0, 7, 11, 14}, "maj9"}, {5,  {0, 7, 10, 17}, "m11"},  {10, {0, 7, 14, 16}, "add9"}}},

    /* 12: Blackgaze — Euphoric Minor->Major: i9 -> bVImaj7 -> bIIIadd9 -> bVII6 */
    {{{0,  {0, 7, 10, 14}, "m9"},   {8,  {0, 7, 11, 16}, "maj7"}, {3,  {0, 7, 14, 16}, "add9"}, {10, {0, 7, 9,  16}, "6"}}},
    /* 13: Sunlit Post-Blackgaze — Soaring Major: Imaj9 -> Vadd9 -> vi9 -> IVmaj7 */
    {{{0,  {0, 7, 11, 14}, "maj9"}, {7,  {0, 7, 14, 16}, "add9"}, {9,  {0, 7, 10, 14}, "m9"},   {5,  {0, 7, 11, 14}, "maj9"}}},

    /* 14: Ambient — Beatless Quartal/Suspended Drift: Isus2 -> bVII6/9 -> bVImaj7#11 -> v11 */
    {{{0,  {0, 7, 14, 19}, "sus2"}, {10, {0, 9, 14, 19}, "6/9"},  {8,  {0, 7, 11, 18}, "Lyd"},  {7,  {0, 5, 10, 14}, "m11"}}},
    /* 15: Neogaze — Emotional 9ths: IVmaj9 -> vi9 -> V6 -> iii7 */
    {{{5,  {0, 7, 11, 14}, "maj9"}, {9,  {0, 7, 10, 14}, "m9"},   {7,  {0, 7, 9,  14}, "6/9"},  {4,  {0, 7, 10, 14}, "m9"}}},

    /* 16..19: Sunlit Euphoric Major-Key Shoegaze Progressions! */
    /* 16: Sunlit Major — Imaj9 -> IVmaj7 -> Vadd9 -> Iadd9 */
    {{{0,  {0, 7, 11, 14}, "maj9"}, {5,  {0, 7, 11, 16}, "maj7"}, {7,  {0, 7, 14, 16}, "add9"}, {0,  {0, 7, 14, 16}, "add9"}}},
    /* 17: Dream-Pop Major — Iadd9 -> V6/9 -> vi9 -> IVmaj9 */
    {{{0,  {0, 7, 14, 16}, "add9"}, {7,  {0, 9, 14, 16}, "6/9"},  {9,  {0, 7, 10, 14}, "m9"},   {5,  {0, 7, 11, 14}, "maj9"}}},
    /* 18: Radiant Major Glide — IVmaj9 -> Imaj9 -> Vadd9 -> IVmaj7 */
    {{{5,  {0, 7, 11, 14}, "maj9"}, {0,  {0, 7, 11, 14}, "maj9"}, {7,  {0, 7, 14, 16}, "add9"}, {5,  {0, 7, 11, 16}, "maj7"}}},
    /* 19: Euphoric Major Wall — Imaj7 -> ii9 -> IVmaj9 -> Vsus4 */
    {{{0,  {0, 7, 11, 16}, "maj7"}, {2,  {0, 7, 10, 14}, "m9"},   {5,  {0, 7, 11, 14}, "maj9"}, {7,  {0, 5, 12, 14}, "sus4"}}},
};

/* 8-Chord Palette for the User's "Write Your Own 4-Bar Shoegaze Progression" Builder */
static const gaze_chord_t GAZE_CUSTOM_PALETTE[8] = {
    {0,  {0, 7, 14, 16}, "add9"}, /* 0: I add9  (bright major) */
    {2,  {0, 7, 10, 14}, "m9"},   /* 1: ii m9   (warm minor 9) */
    {4,  {0, 7, 10, 14}, "m9"},   /* 2: iii m9  (bittersweet) */
    {5,  {0, 7, 11, 16}, "maj7"}, /* 3: IV maj7 (lush major 7) */
    {7,  {0, 5, 12, 14}, "sus4"}, /* 4: V sus4  (soaring V) */
    {9,  {0, 7, 10, 17}, "m11"},  /* 5: vi m11  (emotional vi) */
    {10, {0, 9, 14, 16}, "6/9"},  /* 6: bVII 6/9 (shoegaze glide) */
    {0,  {0, 7, 11, 14}, "maj9"}  /* 7: I maj9  (sunlit major 9) */
};

/* Guitar strumming / picking texture modes for songs */
enum {
    PICK_WALL   = 0,  /* Classic full 4-note staggered shoegaze wall strum */
    PICK_ARP_UP = 1,  /* Glistening arpeggiated picking in Verse -> full wall in Chorus */
    PICK_POWER  = 2,  /* Tight root-5th-octave pulse in Verse -> full 9th wall in Chorus */
    PICK_DRIFT  = 3   /* Ultra-wide slow bowed/bloomed swell */
};

/* 6 Live Diatonic Shoegaze Chord Pads (transposed live by g_patch.root_key C..B) */
#define GAZE_NPADS 6u
static const gaze_chord_t GAZE_PADS[GAZE_NPADS] = {
    { 0, {0, 7, 14, 16}, "add9"},  /* I add9    */
    { 4, {0, 7, 10, 14}, "m9"  },  /* iii m9    */
    { 5, {0, 7, 11, 16}, "maj7"},  /* IV maj7   */
    { 7, {0, 5, 12, 14}, "sus4"},  /* V sus4    */
    { 9, {0, 7, 10, 17}, "m11" },  /* vi m11    */
    {10, {0, 7,  9, 14}, "6/9" }   /* bVII 6/9  */
};

/* ---- 8 Handcrafted Preset Shoegaze Songs ----
 * Each song specifies its paired synth preset, BPM, root key, 3-section harmony
 * (verse, wall/chorus, bridge/haze), guitar picking texture, harmonic rhythm,
 * plus a hand-composed iconic vocal-flute hook and strum/bass/drum arrangement. */
#define GAZE_NSONGS 12u

typedef struct {
    char title[14];
    uint8_t preset_idx;         /* paired synth patch 0..15 */
    uint8_t bpm;                /* song tempo */
    uint8_t root_key;           /* 0..11 (C..B) */
    uint8_t prog_verse;         /* 0..15 */
    uint8_t prog_wall;          /* 0..15 */
    uint8_t prog_bridge;        /* 0..15 (SEC_HAZE 3rd harmonic section!) */
    uint8_t pick_mode;          /* PICK_WALL / PICK_ARP_UP / PICK_POWER / PICK_DRIFT */
    uint8_t chord_bars;         /* 1 = 1 bar/chord, 2 = hypnotic 2 bars/chord */
    uint8_t strum[16];          /* 0=rest, 1=down, 2=up, 3=accent down */
    uint8_t bass[16];           /* 0=rest, 1=root, 2=octave, 3=fifth */
    int8_t  lead[16];           /* -1=rest, 0..3=chord tone, 10=tie/hold previous */
    uint8_t kick[16];           /* velocity 0..127 */
    uint8_t snare[16];          /* velocity 0..127 */
    uint8_t hat[16];            /* 0=none, 1..127=hat/shaker, 128..255=crash/ride */
} gaze_preset_song_t;

static const gaze_preset_song_t GAZE_PRESET_SONGS[GAZE_NSONGS] = {
    /* 0: HOLLOW WALL — vacuum glide anthem (E, 120 BPM, driving power->wall) */
    {
        "HOLLOW WALL", 0, 120, 4, 2, 1, 3, PICK_POWER, 1,
        {3,0,0,2, 1,0,2,0, 3,0,0,2, 1,0,2,0},
        {1,0,1,0, 1,0,1,0, 1,0,1,0, 1,0,3,0},
        {3,10,10,10, 2,10,-1,-1, 3,10,10,2, 1,10,10,-1},
        {120,0,0,0, 0,0,94,0, 112,0,90,0, 0,0,0,0},
        {0,0,0,0, 120,0,0,0, 0,0,0,0, 124,0,0,66},
        {215,0,78,0, 82,0,78,0, 96,0,78,0, 84,0,78,0}
    },
    /* 1: CRIMSON DOZE — euphoric chromatic-mediant wall (D, 112 BPM, full strum) */
    {
        "CRIMSON DOZE", 8, 112, 2, 1, 0, 7, PICK_WALL, 1,
        {3,0,1,2, 3,0,2,0, 3,0,1,2, 1,0,2,0},
        {1,0,1,0, 1,0,2,0, 1,0,1,0, 1,0,3,0},
        {3,10,2,10, 1,10,10,-1, 2,10,3,10, 2,10,1,10},
        {118,0,0,0, 0,0,92,0, 110,0,0,86, 0,0,0,0},
        {0,0,0,0, 118,0,0,0, 0,0,0,0, 122,0,0,0},
        {210,0,84,0, 84,0,84,0, 92,0,84,0, 84,0,84,0}
    },
    /* 2: SWOON TRANCE — swung 16th baggy dance-gaze groove (D, 112 BPM, hypnotic 2-bar vamp) */
    {
        "SWOON TRANCE", 1, 112, 2, 4, 5, 14, PICK_WALL, 2,
        {3,0,0,0, 0,0,2,0, 0,0,1,0, 0,0,2,0},
        {1,0,0,2, 0,0,1,0, 1,0,3,0, 0,0,2,0},
        {-1,-1,3,10, 10,10,2,10, -1,-1,1,10, 2,10,3,10},
        {122,0,0,0, 0,0,0,90, 0,0,112,0, 0,0,0,0},
        {0,0,0,0, 118,0,0,0, 0,0,0,0, 120,0,0,62},
        {96,60,92,62, 96,60,92,62, 96,60,92,62, 96,60,92,62}
    },
    /* 3: DRIFTS WHEN — 96% reverse-bloom swirl (F#, 88 BPM, bowed drift) */
    {
        "DRIFTS WHEN", 9, 88, 6, 3, 14, 6, PICK_DRIFT, 2,
        {3,0,0,0, 0,0,2,0, 1,0,0,0, 0,0,2,0},
        {1,0,0,0, 1,0,0,0, 1,0,0,0, 3,0,0,0},
        {2,10,10,10, 10,10,3,10, 10,10,10,2, 1,10,10,-1},
        {106,0,0,0, 0,0,0,0, 98,0,76,0, 0,0,0,0},
        {0,0,0,0, 100,0,0,0, 0,0,0,0, 104,0,0,0},
        {190,0,0,0, 66,0,0,0, 74,0,0,0, 66,0,0,0}
    },
    /* 4: SOULHAZE SKY — cathedral dream haze (G, 96 BPM, glistening verse arp -> wall!) */
    {
        "SOULHAZE SKY", 2, 96, 7, 6, 7, 15, PICK_ARP_UP, 1,
        {3,0,1,0, 2,0,1,0, 3,0,2,0, 1,0,2,0},
        {1,0,0,0, 0,0,1,0, 1,0,0,0, 3,0,0,0},
        {3,10,10,2, 10,10,1,10, 10,-1,2,10, 3,10,10,-1},
        {110,0,0,0, 0,0,0,0, 0,0,98,0, 0,0,0,0},
        {0,0,0,0, 106,0,0,0, 0,0,0,0, 112,0,0,0},
        {195,0,66,0, 70,0,66,0, 74,0,66,0, 70,0,66,0}
    },
    /* 5: MIST TRAIL — bright 12-string jangle-fuzz rush (A, 122 BPM, jangle arp -> wall) */
    {
        "MIST TRAIL", 3, 122, 9, 8, 9, 6, PICK_ARP_UP, 1,
        {3,0,1,0, 2,0,1,0, 3,0,2,0, 1,0,2,0},
        {1,0,1,0, 1,0,1,0, 1,0,1,0, 3,0,1,0},
        {1,10,2,10, 3,10,2,10, -1,-1,3,10, 2,10,1,10},
        {120,0,0,0, 60,0,0,0, 114,0,92,0, 0,0,0,0},
        {0,0,0,0, 122,0,0,0, 0,0,0,0, 124,0,0,0},
        {215,0,90,0, 90,0,90,0, 96,0,90,0, 90,0,90,0}
    },
    /* 6: WARM TAPE HUG — slow woolly analog embrace (E, 80 BPM, bowed acoustic drift) */
    {
        "WARM TAPE HUG", 4, 80, 4, 10, 11, 3, PICK_DRIFT, 1,
        {3,0,0,0, 0,0,0,0, 1,0,0,0, 2,0,0,0},
        {1,0,0,0, 1,0,0,0, 1,0,0,0, 1,0,0,0},
        {1,10,10,10, 2,10,10,10, 3,10,10,-1, 2,10,10,-1},
        {118,0,0,0, 0,0,84,0, 0,0,96,0, 0,0,0,0},
        {0,0,0,0, 0,0,0,0, 116,0,0,0, 0,0,0,0},
        {188,0,0,0, 68,0,0,0, 72,0,0,0, 68,0,0,0}
    },
    /* 7: SUNLIT ABYSS — euphoric post-blackgaze wall (F, 134 BPM, driving power->wall) */
    {
        "SUNLIT ABYSS", 5, 134, 5, 12, 13, 15, PICK_POWER, 1,
        {3,0,0,0, 1,0,0,0, 3,0,0,0, 1,0,0,0},
        {1,0,1,0, 1,0,1,0, 1,0,1,0, 1,0,1,0},
        {3,10,2,10, 3,10,1,10, 2,10,3,10, 2,10,1,10},
        {124,0,96,0, 0,0,106,0, 124,0,96,0, 0,0,102,0},
        {0,0,0,0, 124,0,0,0, 0,0,0,0, 124,0,0,0},
        {228,0,92,0, 92,0,92,0, 224,0,92,0, 92,0,92,0}
    },
    /* 8: VELVET LOOM — slow drifting crimson glide-fuzz haze (Eb, 92 BPM, lush choir vox) */
    {
        "VELVET LOOM", 8, 92, 3, 3, 1, 10, PICK_DRIFT, 1,
        {3,0,0,0, 2,0,0,0, 3,0,0,0, 1,0,2,0},
        {1,0,0,0, 1,0,0,0, 1,0,0,0, 3,0,0,0},
        {2,10,10,3, 10,10,2,10, 1,10,10,-1, 3,10,2,10},
        {112,0,0,0, 0,0,86,0, 104,0,0,0, 0,0,0,0},
        {0,0,0,0, 110,0,0,0, 0,0,0,0, 114,0,0,0},
        {196,0,62,0, 68,0,62,0, 74,0,62,0, 68,0,62,0}
    },
    /* 9: SUGAR BLUR — fast breathless octave-fuzz & choppy tremolo rush (A, 128 BPM) */
    {
        "SUGAR BLUR", 15, 128, 9, 0, 2, 1, PICK_POWER, 1,
        {3,0,2,0, 1,0,2,0, 3,0,2,0, 1,0,2,0},
        {1,0,1,0, 1,0,1,0, 1,0,1,0, 2,0,3,0},
        {3,10,3,2, 1,10,-1,-1, 2,10,3,10, 2,10,1,-1},
        {122,0,0,0, 0,0,98,0, 118,0,96,0, 0,0,0,0},
        {0,0,0,0, 124,0,0,0, 0,0,0,0, 126,0,0,72},
        {222,0,88,0, 88,0,88,0, 96,0,88,0, 88,0,88,0}
    },
    /* 10: PINK STATIC — sun-bleached tape-warble acoustic-fuzz drift (G, 104 BPM) */
    {
        "PINK STATIC", 4, 104, 7, 10, 0, 6, PICK_WALL, 1,
        {3,0,0,2, 0,0,1,0, 3,0,0,2, 0,0,1,0},
        {1,0,0,0, 1,0,3,0, 1,0,0,0, 1,0,2,0},
        {1,10,2,10, 3,10,10,-1, 2,10,1,10, 10,-1,-1,-1},
        {108,0,0,0, 0,0,80,0, 102,0,0,0, 0,0,0,0},
        {0,0,0,0, 104,0,0,0, 0,0,0,0, 108,0,0,0},
        {182,0,58,0, 64,0,58,0, 68,0,58,0, 64,0,58,0}
    },
    /* 11: SOFT TREMOR — heavy baritone-fuzz glide drone & reverse swells (D, 84 BPM) */
    {
        "SOFT TREMOR", 14, 84, 2, 11, 3, 14, PICK_DRIFT, 2,
        {3,0,0,0, 0,0,0,0, 2,0,0,0, 0,0,0,0},
        {1,0,0,0, 1,0,0,0, 1,0,0,0, 1,0,3,0},
        {2,10,10,10, 3,10,10,10, 1,10,10,10, 2,10,-1,-1},
        {120,0,0,0, 0,0,0,0, 110,0,88,0, 0,0,0,0},
        {0,0,0,0, 0,0,0,0, 118,0,0,0, 0,0,0,0},
        {194,0,0,0, 64,0,0,0, 72,0,0,0, 64,0,0,0}
    }
};


