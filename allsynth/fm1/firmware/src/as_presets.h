/* SPDX-License-Identifier: GPL-3.0-only */
/* The sounds: four of each kind, in the order of the kinds. Names: capitals, 15 letters at most (the big font's width). */
#pragma once
#include "as_dsp.h"

typedef struct { const char *name; as_patch_t p; } as_preset_t;
#define AS_NPRESETS (4u * K_COUNT)
/*                         kind     shape tone move len  fx space atk sus level oct, then rel lfo_rate lfo_to lfo_wave effect */
static const as_preset_t AS_PRESETS[AS_NPRESETS] = {
    {"WARM PAD",        {K_ANALOG,  64,  44,  40, 104,  90,  70,  84, 110, 58,  0}},
    {"SOFT BASS",       {K_ANALOG,  40,  36,   6,  64,   0,   8,   2,  90,  63, -1}},
    {"SINGING LEAD",    {K_ANALOG,  70,  78,  46,  56,  30,  44,  12, 116,  54,  0}},
    {"HOLLOW PULSE",    {K_ANALOG, 122,  60,  30,  60,  50,  40,   6,  84,  40,  0}},
    {"SUPER SAW",       {K_SUPER,   90,  76,  20,  70,  50,  50,   4, 110,  66,  0}},
    {"STADIUM PAD",     {K_SUPER,  120,  50,  60, 104,  60,  90,  78, 116,  58,  0}},
    {"TRANCE GATE",     {K_SUPER,   84,  70, 120,  60,  70,  50,   4, 120,  64,  0, 0, 14, LFO_LOUD, LW_SQUARE, FX_ECHO}},
    {"FUZZ STACK",      {K_SUPER,   50,  60,  10,  60,  70,  30,   2, 110,  64, -1, 0, 0, 0, 0, FX_DRIVE}},
    {"GAME HERO",       {K_CHIP,    60,  90,  30,  50,  50,  16,   0,  96,  78,  0, 0, 0, 0, 0, FX_ECHO}},
    {"CAVE TRIANGLE",   {K_CHIP,     0, 100,  10,  50,  40,  50,   0, 110,  64,  0, 0, 0, 0, 0, FX_ECHO}},
    {"COIN",            {K_CHIP,   127,  90,   0,  40,  40,  10,   0,  40,  78,  1, 0, 0, 0, 0, FX_ECHO}},
    {"BROKEN HANDHELD", {K_CHIP,    90,  80,  30,  60,  80,  10,   0,  90, 110,  0, 0, 0, 0, 0, FX_CRUSH}},
    {"WAVE JOURNEY",    {K_WAVE,    50,  70, 110, 100,  60,  70,  50, 116,  64,  0}},
    {"GLASS KEYS",      {K_WAVE,   112,  80,  30,  80,  50,  60,   0,  30,  82,  0, 0, 0, 0, 0, FX_ECHO}},
    {"VOWEL BASS",      {K_WAVE,    74,  60,  60,  60,  30,  10,   2, 100,  58, -1, 0, -20, LFO_SHAPE, LW_SMOOTH, FX_DRIVE}},
    {"RANDOM ROBOT",    {K_WAVE,    64,  84, 110,  60,  50,  40,   2, 110,  76,  0, 0, 10, LFO_SHAPE, LW_RANDOM, FX_ECHO}},
    {"ELECTRIC PIANO",  {K_FM,      20,  50,  24,  76,  60,  34,   0,  24,  58,  0}},
    {"BRASS",           {K_FM,      52,  64,   6,  50,  30,  36,  34, 112,  83,  0}},
    {"GLASS BELL",      {K_FM,      84,  60,   0, 104,  40,  80,   0,   0,  58,  0}},
    {"MELLOW ORGAN",    {K_FM,       4,  40,  30,  30,  70,  40,   8, 127,  57,  0}},
    {"HARP",            {K_PLUCK,   40,  70,   0, 110,  14,  64,   0,   0,  77,  0}},
    {"NYLON GUITAR",    {K_PLUCK,   58,  52,   0,  84,   0,  30,   0,   0,  88,  0}},
    {"HARPSICHORD",     {K_PLUCK,  120, 118,   0,  92,   0,  34,   0,   0, 110,  0}},
    {"MUTED BASS",      {K_PLUCK,   30,  34,   0,  56,   0,   6,   0,   0, 101, -1}},
    {"SOLO VIOLIN",     {K_BOWED,   80,  80,  56,  60,   0,  60,  34, 120,  80,  0}},
    {"DARK CELLO",      {K_BOWED,   40,  50,  40,  70,   0,  56,  40, 120,  64, -1}},
    {"STRING ENSEMBLE", {K_BOWED,   60,  60,  40,  96,  90,  80,  70, 116,  64,  0}},
    {"FIDDLE ECHO",     {K_BOWED,  110,  90,  40,  40,  80,  40,   8, 110,  92,  0, 0, 0, 0, 0, FX_ECHO}},
    {"MARIMBA",         {K_MODAL,   10,  60,   0,  64,   0,  40,   0,   0,  84,  0}},
    {"VIBRAPHONE",      {K_MODAL,   32,  56,  60,  92,  10,  56,   0,   0,  68,  0}},
    {"SINGING BOWL",    {K_MODAL,   52,  50,  30, 118,  20,  84,   0,   0,  53,  0}},
    {"GREAT GONG",      {K_MODAL,  120,  70,  20, 127,  30,  90,   0,   0,  26, -2}},
    {"AH CHOIR",        {K_VOICE,   64,  60,  40,  80,  60,  84,  70, 120,  56,  0}},
    {"OO CHOIR",        {K_VOICE,    4,  50,  34,  84,  60,  90,  76, 120,  32,  0}},
    {"LOW MONKS",       {K_VOICE,   34,  44,  16,  90,  40, 100,  66, 120,  48, -1}},
    {"TALKING ROBOT",   {K_VOICE,   76, 110, 127,  40,   0,  16,   6, 127,  52,  0}},
    {"DRUM MACHINE",    {K_DRUMS,   64,  70,  64,  64,   0,  12,   0,   0,  90,  0}},
    {"DUSTY KIT",       {K_DRUMS,   44,  40,  50,  50,  10,  30,   0,   0,  95,  0}},
    {"TINY KIT",        {K_DRUMS,  110,  90,  90,  30,   0,   4,   0,   0, 110,  0}},
    {"THUNDER DRUMS",   {K_DRUMS,   14,  50, 110, 118,  20, 100,   0,   0,  78,  0}},
};
static const char *const AS_KIND_NAME[K_COUNT] = {"ANALOG", "SUPER SAW", "GAME CHIP", "WAVETABLE", "FM", "PLUCKED STRING", "BOWED STRING", "STRUCK OBJECT", "VOICE", "DRUMS"};
static const char *const AS_KIND_WHAT[K_COUNT] = {
    "bright wave, soft filter", "five waves, slightly apart", "an old video game", "a trip through 16 waves", "waves that shake waves", "a string in memory",
    "a bow and a wooden body", "a bar, a bowl, a bell", "a throat and a mouth", "each key is a drum"};
static const char *const AS_DRUM_NAME[12] = {"KICK", "RIM", "SNARE", "CLAP", "BRUSH", "LOW TOM", "CLOSED HAT", "MIDDLE TOM", "SHAKER", "HIGH TOM", "OPEN HAT", "COWBELL"};
