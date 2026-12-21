/* SPDX-License-Identifier: GPL-3.0-only
 * TAKT: 2026 */
/* ------------------------------------------------------------------ GIG: the set plays itself like a DJ set
 * With GIG MODE on, PLAY starts the set clock. Every bar the main loop plans the next one (the sequencer takes the
 * plan on its first 16th), and every change lands on a phrase (16 or 32 bars), the way a DJ mixes:
 *   - the energy curve: START ENERGY -> PEAK ENERGY at PEAK AT (a share of the set), then down to END ENERGY;
 *     the drums follow it (K1) and, with SYNTHS FOLLOW, the synths too (K3 of both);
 *   - the tempo: START BPM -> PEAK BPM by PEAK AT, a BPM at a time on the bar, then held;
 *   - NEW DRUMS / NEW SYNTH LINE every so many minutes, on the phrase, with a fill in the bar before;
 *   - BREAKDOWN every so many minutes, in one of two BREAKDOWN STYLEs:
 *     STRIPS (the default, the underground way): one part taken out for BREAKDOWN BARS (2, 4 or 8), the rest
 *     playing on at the same energy: the hats, then next time the bass (SYN B), then the kick (4 bars at most), in
 *     turn. No riser, no energy climb: the part simply comes back on the one, as a DJ pulls one EQ band;
 *     CLASSIC: the kick out and the drums down for 8, 16 or 32 bars, a build-up over its last bars (the energy
 *     climbing, the fill on the last bar), then the DROP: the kick back on the one, the energy a little over the
 *     curve for a phrase, new drums if NEW ON DROP;
 *   - VARIATIONS: the light variation every 8 bars (the LFO button's EVOLVE);
 *   - the end: KEEP PLAYING (the clock runs on, at the end energy), FADE OUT (the last two phrases fall to nothing,
 *     then it stops on the phrase) or STOP ON PHRASE (a fill, then it stops);
 *   - your hands win: you can still press anything. A NEW DRUMS / style / synth press of yours restarts that
 *     change's count. Turning K1, K3 or PRESETS hands that part to you for KNOB TAKEOVER (a phrase, 4 phrases, or
 *     the rest of the set); after it the automation glides back from where you left it. */
typedef struct {
    uint8_t on;                                     /* GIG MODE */
    uint8_t len5;                                   /* set length, 5-minute units: 6 .. 72 (30 min .. 6 h) */
    uint8_t bpm0, bpm1;                             /* START / PEAK BPM */
    uint8_t e0, e1, e2;                             /* START / PEAK / END energy % */
    uint8_t peak;                                   /* PEAK AT: % of the set (30 .. 95) */
    uint8_t phrase;                                 /* 0: 16 bars, 1: 32 bars */
    uint8_t drums, synth;                           /* NEW DRUMS / NEW SYNTH LINE every n minutes (0 off) */
    uint8_t brk;                                    /* BREAKDOWN every n minutes (0 off) */
    uint8_t blen;                                   /* BREAKDOWN BARS: STRIPS 0 2, 1 4, 2 8 bars; CLASSIC 8 / 16 / 32 */
    uint8_t strips, fills, dropnew, evolve, follow; /* on / off. strips: BREAKDOWN STYLE, 1 STRIPS, 0 CLASSIC (the byte
                                                     * was BUILD-UP, on by default: a set saved before 0.99.8 gets
                                                     * STRIPS) */
    uint8_t ending;                                 /* 0 KEEP PLAYING, 1 FADE OUT, 2 STOP ON PHRASE */
    uint8_t hand;                                   /* KNOB TAKEOVER: 0 a phrase, 1 4 phrases, 2 the rest of the set */
    uint8_t screen;                                 /* (not a GIG rule: GLO SCREEN, the screen's colour, kept here) */
    uint8_t spare[2];                               /* (0: NYX FILTER's range, 1: NTS-1 CHORDS) */
} tk_gig_t;

static void gig_default(tk_gig_t *g)
{
    memset(g, 0, sizeof *g);
    g->len5 = 36;                                   /* 3 hours */
    g->bpm0 = 132, g->bpm1 = 138;
    g->e0 = 35, g->e1 = 95, g->e2 = 60;
    g->peak = 75;
    g->phrase = 1;
    g->drums = 4, g->synth = 6, g->brk = 8, g->blen = 1;   /* a 4-bar strip every 8 minutes */
    g->strips = g->fills = g->dropnew = g->follow = 1;
    g->ending = 1;
}

/* the running set (not saved) */
typedef struct {
    uint8_t live;                                   /* the set is playing */
    uint32_t bar;                                   /* the bar planned last (the next one to play) */
    uint32_t seen;                                  /* the bar that was playing when we last looked */
    uint32_t drums_ms, synth_ms, brk_ms;            /* set time of the last change of each kind */
    uint32_t brk_start, brk_bars;                   /* breakdown: its first bar and length (0: none) */
    uint8_t strip, strip_next;                      /* STRIPS: the parts out now (SQ_STRIP_*), the kind that is next */
    uint32_t drop_bar;                              /* the bar the last drop came on (a phrase of boost) */
    uint32_t hand_d, hand_s, hand_t;                /* takeover: the bar each part comes back (~0: never) */
    uint8_t next_lane;                              /* the synth whose line changes next */
    uint8_t pending;                                /* what the coming phrase brings: GP_* bits, done in its last bar */
    uint8_t stopping;                               /* the stop is planned */
    uint8_t state;                                  /* what the screen says: GS_* */
    uint8_t d, a, b;                                /* the energies the plan gave last (the glide's start) */
} gig_run_t;
enum { GP_DRUMS = 1, GP_SYNTH = 2, GP_BREAK = 4, GP_DROP = 8, GP_END = 16 };
enum { GS_OFF, GS_WARM, GS_RISE, GS_PEAK, GS_COOL, GS_BREAK, GS_BUILD, GS_DROP, GS_FADE, GS_OVER, GS_HAND, GS_STRIP };
static const char *const GS_NAME[] = {"", "WARM UP", "RISING", "PEAK TIME", "COOL DOWN", "BREAKDOWN", "BUILD-UP",
                                      "DROP", "FADE OUT", "OVERTIME", "YOUR HANDS", "STRIPPED"};
static gig_run_t gr;
static const char *gig_state_name(void)
{
    if (gr.state == GS_STRIP)
        return gr.strip & SQ_STRIP_HATS ? "NO HATS" : gr.strip & SQ_STRIP_BASS ? "NO BASS" : "NO KICK";
    return GS_NAME[gr.state];
}

/* a breakdown's bars: STRIPS 2 / 4 / 8 (a kick strip 4 at most), CLASSIC 8 / 16 / 32 */
static uint32_t gig_brk_len(const tk_gig_t *g, uint32_t strip)
{
    uint32_t n = !g->strips ? 8u << g->blen : 2u << g->blen;
    return g->strips && strip == SQ_STRIP_KICK && n > 4u ? 4u : n;
}
static uint32_t gig_phrase(const tk_gig_t *g) { return g->phrase ? 32u : 16u; }
static uint32_t gig_len_ms(const tk_gig_t *g) { return (uint32_t)g->len5 * 5u * 60000u; }
static uint32_t gig_bar_ms(uint32_t bpm) { return 240000u / (bpm ? bpm : 120u); }
static uint32_t gig_now_ms(void) { return (uint32_t)(sq.el_q8 / 256u * 1000u / MO_FS); }
static uint32_t gig_lerp(uint32_t a, uint32_t b, uint32_t num, uint32_t den)
{
    if (!den || num >= den)
        return b;
    return (uint32_t)((int32_t)a + ((int32_t)b - (int32_t)a) * (int32_t)num / (int32_t)den);
}
/* the curve at set time t: start -> peak (at PEAK AT) -> end; a fade takes the last two phrases to 0 */
static uint32_t gig_energy(const tk_gig_t *g, uint32_t t, uint32_t bpm)
{
    uint32_t len = gig_len_ms(g), pk = len / 100u * g->peak, e;
    if (t < pk)
        e = gig_lerp(g->e0, g->e1, t, pk);
    else
        e = gig_lerp(g->e1, g->e2, t - pk, len - pk);
    if (g->ending == 1u) {
        uint32_t fade = 2u * gig_phrase(g) * gig_bar_ms(bpm);
        if (t + fade >= len)
            e = t >= len ? 0u : e * (len - t) / fade;
    }
    return e > 100u ? 100u : e;
}
static uint32_t gig_bpm(const tk_gig_t *g, uint32_t t)
{
    return gig_lerp(g->bpm0, g->bpm1, t, gig_len_ms(g) / 100u * g->peak);
}
/* the part's value moves at most `step` a bar towards the target (a glide back after your hands) */
static uint8_t gig_glide(uint32_t cur, uint32_t want, uint32_t step)
{
    if (want > cur + step)
        return (uint8_t)(cur + step);
    if (want + step < cur)
        return (uint8_t)(cur - step);
    return (uint8_t)want;
}
