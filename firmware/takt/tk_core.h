/* SPDX-License-Identifier: GPL-3.0-only
 * TAKT: 2026 */
/* TAKT: the generative techno MIDI sequencer firmware for the M-VAVE FM-1. Shared definitions. Plain C, no hardware:
 * the firmware, the host tests and the web simulator (WebAssembly) compile the same tk_gen.c / tk_seq.c. */
#pragma once
#include <stdint.h>

#ifndef TK_A_OCT                                   /* the synths' default octaves (the web page's are one lower) */
#define TK_A_OCT 3
#endif
#ifndef TK_B_OCT
#define TK_B_OCT 2
#endif
#define TK_NV 8u                    /* drum voices = the Vermona DRM1 MKIV's eight channels */
#define TK_DMAX 64u                 /* drum steps generated: a 4-bar phrase (GLO: 8 / 16 / 32 / 64 played) */
#define TK_MMAX 64u                 /* melody steps generated (ALGORITHM: 2 .. 64 played) */
#define TK_NSTYLE 10u
#define TK_NSCALE 15u
#define TK_NL 2u                    /* melody lanes: SYN A (the Nyx), SYN B (the T-8's bass) */
#define TK_UNDO 8u

enum { V_KICK, V_DRUM1, V_DRUM2, V_MULTI, V_SNARE, V_HH1, V_HH2, V_CLAP };
enum { ST_HYPNO, ST_PEAK, ST_DUB, ST_MINIMAL, ST_ELECTRO, ST_HOUSE, ST_BREAKS, ST_GROOVE, ST_DEEP, ST_TRIP };
/* the black keys, left to right: from the most chill to the hardest */
static const uint8_t TK_KEY_STYLE[10] = {ST_TRIP, ST_DUB, ST_DEEP, ST_MINIMAL, ST_HOUSE, ST_ELECTRO, ST_BREAKS, ST_HYPNO, ST_PEAK, ST_GROOVE};

/* a drum step: vel 0 = off; prio 0 = the core of the groove .. 255 = the last thing energy adds; prob 0..255 = how
 * likely it plays at full PROBABILITY; flag: bits 0-1 ratchet (hits - 1), bit 2 the hat's open note */
typedef struct {
    uint8_t vel, prio, prob, flag;
} tk_dstep_t;
#define DF_RAT 3u
#define DF_OPEN 4u

typedef struct {
    tk_dstep_t s[TK_DMAX];
    uint8_t len;                    /* its own loop (polymeter), <= TK_DMAX; the GLO length caps it */
} tk_dtrk_t;

/* a melody step: deg = scale degree 0..13 (two octaves), oct -1..+1 (energy's jumps), gate 1..16 quarter steps,
 * acc / sld / jmp = the energy at which it gets an accent / slides into the next / jumps an octave (255 never),
 * chord = scale degrees above it played with it (dub stabs, the Nyx's second voice), 0 none */
typedef struct {
    uint8_t on, deg, prio, prob;
    int8_t oct;
    uint8_t gate, acc, sld, jmp, chord;
} tk_mstep_t;

typedef struct {
    tk_dtrk_t d[TK_NV];
    tk_mstep_t m[TK_NL][TK_MMAX];
    uint8_t style;
    uint8_t var;                    /* the kick + snare figure both follow (electro / breaks: they are one idea) */
} tk_pat_t;

/* one melody lane's settings: K3 / K4 / SELECT / ALGORITHM / ENV act on the lane in focus (ARP) */
typedef struct {
    uint8_t energy, prob;           /* K3, K4: 0..100 % */
    uint8_t div;                    /* SELECT: TK_DIVS index */
    uint8_t len;                    /* ALGORITHM: TK_MLENS index, TK_MLEN_AUTO the pattern's own */
    uint8_t gate;                   /* ENV: 0 SHORT 1 MID 2 LONG 3 LEGATO */
    uint8_t oct;                    /* GLO: octave of the root, 0..5 (2: G2 = 43) */
    uint8_t ch;                     /* GLO: MIDI channel 1..16 */
    uint8_t mute;                   /* SCL */
} tk_lane_t;

/* what the knobs, encoders and GLO set */
typedef struct {
    uint8_t denergy, dprob;         /* K1, K2: 0..100 % */
    tk_lane_t l[TK_NL];             /* the melodies */
    uint8_t bpm;                    /* PRESETS: 80 .. 160 */
    uint8_t dlen;                   /* GLO: drums 8 / 16 / 32 / 64 (0 .. 3), 4 AUTO */
    uint8_t swing;                  /* GLO: 49 = AUTO (the genre's own), 50 .. 75 % */
    uint8_t root;                   /* GLO (or SCL held + key): 0 = C .. 11, both lanes */
    uint8_t scale;                  /* GLO: TK_SCALES, both lanes */
    uint8_t dch;                    /* GLO: the drums' MIDI channel (DRM1 10) */
    uint8_t clock;                  /* GLO: MIDI clock out */
    uint8_t evolve;                 /* LFO: a light variation every 8 bars */
    uint8_t mutes;                  /* bit v: drum v muted (white keys 9..16) */
    uint8_t cr;                     /* GLO: call and response between the synths: 0 OFF, 1 TRADE, 2 ECHO */
    uint8_t crspan;                 /* GLO: the call's length: 0 half a bar, 1 a bar, 2 two bars */
    uint8_t trip;                   /* SEQ: both synths in triplets (1/16 -> 1/16T, 1/8 -> 1/8T ...), from the next beat */
} tk_knobs_t;

static const char *const TK_STYLE_NAME[TK_NSTYLE] = {"HYPNO", "PEAK", "DUB", "MINIMAL", "ELECTRO", "HOUSE", "BREAKS", "GROOVE", "DEEP", "TRIP HOP"};
static const char *const TK_VOICE_NAME[TK_NV] = {"KICK", "DRUM 1", "DRUM 2", "MULTI", "SNARE", "HAT 1", "HAT 2", "CLAP"};
static const char *const TK_VOICE_SHORT[TK_NV] = {"BD", "D1", "D2", "MU", "SD", "H1", "H2", "CP"};
/* the DRM1 MKIV's factory notes (its manual, channel 10): hats closed / open */
static const uint8_t TK_NOTE[TK_NV] = {36, 45, 50, 56, 38, 44, 49, 39};
static const uint8_t TK_NOTE_OPEN[TK_NV] = {36, 45, 50, 56, 38, 46, 51, 39};
/* GLO CABLE TEST "DRUM CHECK": every note TAKT sends the DRM1, in its panel's order */
static const uint8_t TK_CHECK_NOTE[10] = {36, 45, 50, 56, 38, 44, 46, 49, 51, 39};
static const char *const TK_CHECK_NAME[10] = {"KICK", "DRUM 1", "DRUM 2", "MULTI", "SNARE", "HH1 CLOSED", "HH1 OPEN",
                                              "HH2 CLOSED", "HH2 OPEN", "CLAP"};
/* melody divisions in 1/96 notes (a 16th = 6): 1/32, 1/16T, 1/16, 1/8T, 1/8, 1/4T, 1/4, 1/2 */
#define TK_NDIV 8u
static const uint8_t TK_DIVS[TK_NDIV] = {3, 4, 6, 8, 12, 16, 24, 48};
static const char *const TK_DIV_NAME[TK_NDIV] = {"1/32", "1/16T", "1/16", "1/8T", "1/8", "1/4T", "1/4", "1/2"};
/* TRIPLETS (SEQ): what each division plays as: a straight one becomes its triplet (2/3 the ticks), a triplet stays */
static const uint8_t TK_DIVS_T[TK_NDIV] = {2, 4, 4, 8, 8, 16, 16, 32};
static const char *const TK_DIV_NAME_T[TK_NDIV] = {"1/32T", "1/16T", "1/16T", "1/8T", "1/8T", "1/4T", "1/4T", "1/2T"};
#define TK_NMLEN 11u
static const uint8_t TK_MLENS[TK_NMLEN] = {2, 3, 4, 5, 6, 7, 8, 12, 16, 32, 64};
#define TK_NDLEN 4u
static const uint8_t TK_DLENS[TK_NDLEN] = {8, 16, 32, 64};
/* AUTO lengths: one past each table (DRUM LOOP and ALGORITHM): the pattern's own loop, as long as it needs */
#define TK_DLEN_AUTO TK_NDLEN
#define TK_MLEN_AUTO TK_NMLEN
#ifndef TK_BIG
#define TK_BIG                      /* (the firmware puts the big tables in its pool RAM) */
#endif
/* scales as 7 degrees: 0 root, 1 2nd, 2 3rd, 3 4th, 4 5th, 5 6th, 6 7th (the generators think in these; a scale with
 * fewer notes gives a missing degree its neighbour, so the fifth stays the fifth) */
static const char *const TK_SCALE_NAME[TK_NSCALE] = {
    "MINOR", "PHRYGIAN", "DORIAN", "HARMONIC", "MELODIC", "MINOR PENTA", "LOCRIAN", "PHRYG DOM",
    "HUNGARIAN", "IN (JAPAN)", "DBL HARMONIC", "MAJOR", "MIXOLYDIAN", "LYDIAN", "MAJOR PENTA"};
static const uint8_t TK_SCALES[TK_NSCALE][7] = {
    {0, 2, 3, 5, 7, 8, 10}, {0, 1, 3, 5, 7, 8, 10}, {0, 2, 3, 5, 7, 9, 10}, {0, 2, 3, 5, 7, 8, 11},
    {0, 2, 3, 5, 7, 9, 11}, {0, 3, 3, 5, 7, 7, 10}, {0, 1, 3, 5, 6, 8, 10}, {0, 1, 4, 5, 7, 8, 10},
    {0, 2, 3, 6, 7, 8, 11}, {0, 1, 1, 5, 7, 8, 8}, {0, 1, 4, 5, 7, 8, 11}, {0, 2, 4, 5, 7, 9, 11},
    {0, 2, 4, 5, 7, 9, 10}, {0, 2, 4, 6, 7, 9, 11}, {0, 2, 4, 4, 7, 9, 9}};
/* PITCH CELLS: the techno styles' lines often leave the scale for a few pitches (one to four), dissonant ones among
 * them (the minor 2nd, the tritone, the flat 9th), and let the sound carry the track: groove, space and movement in
 * place of a tune (Sleeparchive's single tones, Basic Channel's two-note sub, Rrose's overtones). Each maps a line's
 * scale degrees 0..6 onto the cell's pitches (semitones over the root); the pattern keeps its cell in var's high
 * nibble (1..TK_NCELL, 0 = the scale) */
#define TK_NCELL 8u
static const uint8_t TK_CELLS[TK_NCELL][7] = {
    {0, 0, 0, 0, 0, 0, 0},      /* ONE TONE: the pitch never moves, the filter and the accents do */
    {0, 0, 0, 7, 7, 7, 7},      /* ROOT + FIFTH: the dub techno sub */
    {0, 1, 1, 7, 7, 1, 7},      /* FLAT 2: root, minor 2nd, fifth */
    {0, 1, 1, 6, 6, 1, 6},      /* TRITONE: root, minor 2nd, tritone */
    {0, 3, 3, 6, 6, 3, 6},      /* DIMINISHED: root, minor 3rd, tritone */
    {0, 1, 1, 10, 10, 1, 10},   /* FLAT 9: root, minor 2nd, minor 7th */
    {0, 6, 6, 7, 7, 6, 7},      /* TT + 5: root, tritone, fifth (the fifth's shadow) */
    {0, 1, 3, 3, 7, 1, 3}};     /* PHRYGIAN 4: root, minor 2nd, minor 3rd, fifth */
static const char *const TK_CELL_NAME[TK_NCELL] = {"ONE TONE", "ROOT + FIFTH", "FLAT 2", "TRITONE", "DIMINISHED",
                                                  "FLAT 9", "TT + 5", "PHRYGIAN 4"};
static int tk_cell_style(uint32_t st)
{
    return st == ST_HYPNO || st == ST_PEAK || st == ST_DUB || st == ST_MINIMAL || st == ST_GROOVE;
}
/* the pattern's cell's degree map, 0 when it plays its scale */
static const uint8_t *tk_cell_of(const tk_pat_t *p)
{
    uint32_t c = (uint32_t)p->var >> 4;
    return tk_cell_style(p->style) && c && c <= TK_NCELL ? TK_CELLS[c - 1u] : 0;
}
static const char *const TK_LANE_NAME[TK_NL] = {"SYN A", "SYN B"};
/* NTS-1 CHORDS: the chord types of the NTS-1 oscillator CHORDWAVE (nts1/chordwave/chordwave_core.h, the same order;
 * tests/takt/nts_test.c checks they match). TAKT sends the type ahead of the note, as a code on CC 55 (sq_nts_code). */
enum { CW_ROOT, CW_FIFTH, CW_MINOR, CW_MAJOR, CW_SUS2, CW_SUS4, CW_MIN7, CW_MAJ7, CW_DOM7, CW_M7B5, CW_MIN9, CW_DUB,
       CW_FLAT2, CW_TRITONE, CW_FLAT9,              /* (these three: CHORDWAVE 1.1; the rest: 2) */
       CW_ADD9, CW_QUART, CW_SUS7, CW_MAJ9, CW_MIN11, CW_MIN6, CW_NCH };
static const int8_t TK_CW_CHORDS[CW_NCH][4] = {
    {0, 99, 99, 99}, {0, 7, 12, 99}, {0, 3, 7, 12}, {0, 4, 7, 12}, {0, 2, 7, 12}, {0, 5, 7, 12},
    {0, 3, 7, 10}, {0, 4, 7, 11}, {0, 4, 7, 10}, {0, 3, 6, 10}, {0, 3, 10, 14}, {0, 7, 10, 15},
    {0, 7, 13, 99}, {0, 6, 12, 99}, {0, 10, 13, 99},
    {0, 3, 7, 14}, {0, 5, 10, 15}, {0, 5, 10, 12}, {0, 4, 11, 14}, {0, 3, 10, 17}, {0, 7, 9, 15}};
static const char *const TK_CW_NAME[CW_NCH] = {"ROOT", "FIFTH", "MINOR", "MAJOR", "SUS2", "SUS4", "MIN7", "MAJ7",
                                               "DOM7", "M7B5", "MIN9", "DUB", "FLAT 2", "TRITONE", "FLAT 9",
                                               "ADD 9", "QUART", "SUS7", "MAJ9", "MIN11", "MIN6"};
/* the last value of a chord's code: CHORDWAVE 1's own number for it (for the newer chords, a relative's) */
static const uint8_t TK_CW_CCS[CW_NCH] = {5, 16, 26, 37, 48, 58, 69, 80, 90, 101, 112, 122, 20, 105, 73, 30, 62, 94, 84,
                                          116, 126};
#define TK_CW_CC(i) ((uint32_t)TK_CW_CCS[(i) % CW_NCH])
/* CHORDWAVE 2's sounds, and the four each genre lives in (NTS-1 SOUND on AUTO: a new track, another of them) */
#define TK_NSND 8u
enum { SND_DUB, SND_POLY, SND_BRASS, SND_STRING, SND_WAVE, SND_VOX, SND_GLASS, SND_METAL };
static const char *const TK_SND_NAME[TK_NSND + 1u] = {"AUTO", "DUB", "POLY", "BRASS", "STRING", "WAVE", "VOX", "GLASS",
                                                      "METAL"};
static const uint8_t TK_STYLE_SND[TK_NSTYLE][4] = {
    {SND_WAVE, SND_METAL, SND_VOX, SND_DUB}, {SND_METAL, SND_BRASS, SND_WAVE, SND_DUB},
    {SND_DUB, SND_POLY, SND_STRING, SND_VOX}, {SND_GLASS, SND_WAVE, SND_DUB, SND_METAL},
    {SND_WAVE, SND_POLY, SND_METAL, SND_STRING}, {SND_POLY, SND_GLASS, SND_BRASS, SND_DUB},
    {SND_STRING, SND_VOX, SND_WAVE, SND_POLY}, {SND_DUB, SND_BRASS, SND_METAL, SND_GLASS},
    {SND_POLY, SND_STRING, SND_GLASS, SND_VOX}, {SND_GLASS, SND_VOX, SND_STRING, SND_DUB}};
/* SWING AUTO: each genre's own (50 straight): dub's groove is in the delays, house shuffles, breaks lean a little */
static const uint8_t TK_STYLE_SWING[TK_NSTYLE] = {50, 52, 50, 58, 50, 60, 56, 56, 58, 60};
/* the tempo each genre lives at (shown when it is chosen; PRESETS sets it) */
static const char *const TK_STYLE_BPM[TK_NSTYLE] = {"132-138", "128-135", "118-128", "123-130", "125-135", "120-126", "130-140", "140-148", "120-126", "80-92"};
static const char *const TK_CR_NAME[3] = {"OFF", "TRADE", "ECHO"};
static const char *const TK_CRSPAN_NAME[3] = {"1/2 BAR", "1 BAR", "2 BARS"};
static const char *const TK_NOTE_NAME[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
static const char *const TK_GATE_NAME[4] = {"SHORT", "MID", "LONG", "LEGATO"};

static void tk_knobs_default(tk_knobs_t *k)
{
    uint32_t i;
    k->denergy = 60; k->dprob = 100;
    for (i = 0; i < TK_NL; i++) {
        tk_lane_t *l = &k->l[i];
        l->energy = 55; l->prob = 100; l->div = 2; l->len = TK_MLEN_AUTO; l->gate = 1; l->mute = 0;
    }
    k->l[0].oct = TK_A_OCT; k->l[0].ch = 1;                /* SYN A: the Nyx, G3 and up */
    k->l[1].oct = TK_B_OCT; k->l[1].ch = 2;                /* SYN B: the T-8's bass (its factory channel 2), G2 */
    k->bpm = 132; k->dlen = TK_DLEN_AUTO; k->swing = 49; k->cr = 1; k->crspan = 1;
    k->root = 7; k->scale = 0;
    k->dch = 10; k->clock = 0; k->evolve = 0; k->mutes = 0; k->trip = 0;
}
#include "tk_rec.h"
