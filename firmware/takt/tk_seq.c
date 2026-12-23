/* SPDX-License-Identifier: GPL-3.0-only
 * TAKT: 2026 */
/* The sequencer: one clock of 24 ticks a quarter note (the MIDI clock's), drums on 16ths (6 ticks, swung), the
 * melody on its own division (SELECT) and length (ALGORITHM). Runs in the audio interrupt, a block of samples at a
 * time: what falls in the block goes into a time-ordered list, which hands it to tk_mout.c in order.
 * The knobs act on every hit as it comes up (nothing is generated again):
 *   K1 drum ENERGY   hits whose priority is under it play; the kick only below 12 o'clock (beat 1 stays longest)
 *   K2 drum PROB.    each hit's chance; never the kick or the hats
 *   K3 melody ENERGY notes under it play; accents, slides and octave jumps arrive as it rises
 *   K4 melody PROB.  each note's chance */

#define SQ_PQ 64u                                   /* pending events */
#define SQ_TPQ 24u                                  /* ticks a quarter note */

#define SQ_NMV 4u                                   /* NTS-1 MOVES: the controllers it turns (SQ_MV_CC) */
enum { EV_MSG, EV_RT, EV_MOFF };                    /* a channel message, a realtime byte, a melody note-off */
typedef struct {
    uint32_t t;                                     /* Q8 samples */
    uint8_t kind, st, d1, d2;
} sq_ev_t;

typedef struct {
    tk_pat_t pat;                                   /* playing */
    tk_pat_t next;                                  /* the main loop's next pattern */
    volatile uint8_t next_ready;                    /* 1: take it at the next drum step, 2: at the next bar */
    tk_knobs_t k;
    volatile uint8_t playing, fill;
    volatile uint8_t req_start, req_stop;
    volatile uint8_t evolve_req;                    /* the ISR asks the main loop for a variation (every 8 bars) */
    volatile uint8_t test;                          /* GLO CABLE TEST: stopped, a kick (and a melody note) each beat;
                                                     * 2: DRUM CHECK, each DRM1 note in turn, one a beat */
    volatile uint8_t test_i;                        /* DRUM CHECK: the note playing (0..9) */
    volatile uint8_t learn;                         /* GLO DRM1 LEARN: 0 off, else voice + 1: stopped, only its note */
    volatile uint8_t slearn;                        /* GLO SYNTH LEARN: 0 off, else lane + 1: stopped, only that synth's
                                                     * root on its channel each beat (a synth learning its channel in
                                                     * OMNI hears nothing else) */
    volatile uint8_t voices[TK_NL];                 /* GLO SYN A / B NOTES: 1 one note, 2 the chords' second note too */
    /* GLO NTS-1 CHORDS: SYN A's chord steps also go to the NTS-1 (CHORDWAVE) as a full chord: 0 off, else its channel;
     * nts_oct moves it by octaves; nts_held is its note sounding (0 none) */
    volatile uint8_t nts_ch;
    volatile int8_t nts_oct;
    uint8_t nts_held;
    volatile uint8_t nts_last;                      /* the chord type of the last chord step */
    uint8_t nts_cc;                                 /* the chord type the NTS-1 was last sent (255 none since PLAY) */
    uint32_t nts_cc_ds;                             /* the drum step the last code was sent at */
    volatile uint8_t nts_snd;                       /* NTS-1 SOUND: 0 MORPH, else CHORDWAVE's family + 1 */
    volatile uint8_t nts_sc;                        /* NTS-1 SIDECHAIN: 0 LIGHT, 1 OFF, 2 MID, 3 DEEP */
    uint8_t nts_kq;                                 /* a kick at nts_kt still to be told to the NTS-1 */
    uint32_t nts_kt;
    uint32_t nts_c_free;                            /* CC 55 carries one code at a time: when the last one is through */
    volatile uint8_t nts_alone;                     /* NTS-1 PART: 1 = the drums and the NTS-1 play alone: it plays
                                                     * both synths' lines, chords, single notes and bass */
    uint8_t nts_c[8];                               /* the sound, voicing, duck, energy and scale last sent (255 none since PLAY) */
    uint8_t nts_b6;                                 /* SYN A's line has the flat 6th: a chord under it leaves room for it */
    uint8_t nts_thin;                               /* no chord of SYN A's line sounds now: the NTS-1 (with the Nyx) lays one
                                                     * under it every two bars */
    uint32_t nts_bar2;                              /* the two bars it last did */
    uint32_t nts_h;                                 /* the track's own number: its sound and chord colours */
    /* NO MAJOR CHORDS: what sounds or still rings (tk_dark.inc): each synth's last note or two and when they began, the
     * NTS-1's last chord, its end */
    uint8_t dk_n[TK_NL][2], dk_c, dk_ty;
    uint32_t dk_t[TK_NL], dk_ct, dk_ce;
    /* NYX FILTER: CC 1 (the mod wheel) on SYN A's channel; the Nyx's MOD jack, patched to CUT, moves its filter */
    volatile uint8_t cc1_on, cc1_target, cc1_jump;
    volatile uint8_t ntsmv_on;                      /* NTS-1 MOVES: TAKT turns the NTS-1's SHAPE and CUTOFF */
    volatile uint8_t ntsmv_depth;                   /* how far: 0 MID, 1 LOW, 2 HIGH */
    uint8_t ntsmv_v[SQ_NMV];                        /* the values last sent, 255 none since PLAY */
    uint8_t cc1_cur;                                /* the value last sent, 255 none since PLAY */
    /* ACID MOVES (GIG): added to SYN B's accent and slide thresholds, the set's shape on the T-8 */
    volatile uint8_t acid_acc, acid_sld;
    /* note-offs for every note on both synths' channels, then All Notes Off: at power-on (a synth may hold a note
     * from before a crash or a power cut); 0 idle, else the next item + 1 */
    volatile uint16_t panic;
    /* the next start continues a set (crash or power cut): from this drum step and set time */
    volatile uint8_t resume;
    uint32_t res_ds;
    uint64_t res_el;
    uint32_t test_q8;
    uint32_t tick;                                  /* ticks since PLAY */
    uint32_t next_q8;                               /* the next tick's time */
    uint32_t ds, ms[TK_NL];                         /* drum steps / each melody's steps since PLAY */
    sq_ev_t ev[SQ_PQ];
    uint32_t nev;
    volatile uint8_t held[TK_NL][2];                /* each melody's notes sounding (0 none) */
    /* HIGH ENERGY (black key 11): every pattern hit plays, closed hats on each 16th, SYN B rolls on 16ths and SYN A
     * fills its gaps on 8ths, from the last note each played (sq_drive_fill) */
    volatile uint8_t drive;
    /* GLO T-8 SIDECHAIN: every DRM1 kick that plays also goes to this channel as note 36 (the T-8's rhythm channel,
     * its BD level at 0, side chain from BD): the T-8's bass ducks on the DRM1's kick. 0 off */
    volatile uint8_t sc_ch;
    uint8_t last_n[TK_NL];                          /* each melody's last real note (0 none since PLAY) */
    uint32_t m_end[TK_NL];                          /* when its last note (or fill) ends */
    uint32_t drive_n[TK_NL];                        /* fills played since power-on (the tests count them) */
    uint8_t held_ch[TK_NL];                         /* the channel (0-15) those notes went out on: their note-offs go
                                                     * there too, even when GLO has moved the synth since */
    uint32_t sw_q8;                                 /* the swing now: how late the odd 16ths are, Q8 samples */
    /* TENSION (SEQ held + K2): ten_t where it is going (0-100 %), ten where it is (Q8 %). It creeps there, 16 bars
     * from nothing to full, 8 bars back. No riser, no roll: the bass is held back to its anchors, SYN A's line fills in
     * and rings longer, the percussion thickens, the open hats close; let go and it all comes back */
    volatile uint8_t ten_t;
    volatile uint32_t ten;
    uint8_t held_slide[TK_NL];
    uint32_t held_t[TK_NL];                         /* when the note held started (a note-off at or before it is an
                                                       older note's) */                      /* the note sounding slides into the next */
    volatile uint32_t mel_n[TK_NL];                 /* note-ons so far (the tuner sees a new note) */
    volatile uint32_t mel_t[TK_NL];                 /* the last note-on's time, samples (+ MO_LAT: at the jack) */
    volatile uint8_t tune_lane, tune_req;           /* the tuner's held note while stopped (0 none) */
    uint8_t tune_on, tune_on_lane;
    volatile uint8_t flash;                         /* bit v: drum v hit (the LEDs) */
    volatile uint8_t mflash;                        /* bit l: lane l played a note */
    volatile uint32_t pos_d, pos_m[TK_NL];          /* what the screen shows */
    uint32_t rs;                                    /* the live dice (probability) */
    uint8_t trip;                                   /* the triplet switch as it plays (taken on a beat) */
    struct { uint16_t off; uint8_t deg; int8_t oct; } echo[24];   /* ECHO: SYN A's call, for SYN B to answer */
    uint32_t echo_n, echo_i;
    uint64_t el_q8;                                 /* GIG: playing time since PLAY, Q8 samples */
    struct {                                        /* GIG: what the next bar brings, set by the main loop during the
                                                     * bar before, taken on the bar's first 16th */
        volatile uint8_t valid, stop, kick_off, strip, set_d, set_a, set_b, set_bpm;
        uint8_t denergy, aen, ben, bpm;
    } gn;
    volatile uint8_t gig_kick_off;                  /* GIG classic breakdown: the kick out (a fill still plays) */
    uint32_t kick_tick;                             /* the tick (+1) a kick last went out on: the bass keeps off it */
    uint8_t dauto, mauto[TK_NL];                    /* AUTO lengths of the pattern in play (sq_auto_lengths) */
    volatile uint8_t gig_strip;                     /* GIG strip: SQ_STRIP_* parts out for a few bars, the rest as is */
    volatile uint8_t bkill;                         /* ARP held: BASS KILL, the kick and SYN B out (2: let go, back
                                                     * on the next bar's one) */
    volatile uint8_t sc_done;                       /* SOUNDCHECK finished */
    /* REC (tk_rec.h, tk_rec_seq.inc): the patterns are yours. rec is set only while stopped */
    volatile uint8_t rec;
    rc_ext_t rx, rxn;                               /* with pat and next */
    uint32_t rz;                                    /* the drum step the pattern in play began on */
    volatile uint32_t r_ds;                         /* the last 16th made, its time and its neighbours' (swung) */
    uint32_t r_tp, r_t0;
    uint8_t sw_pct;                                 /* the swing in play, % over straight */
    uint32_t now_q8;                                /* the end of the last block: the soonest a new event can be */
    volatile uint8_t rlive[RC_NL];                  /* a key holds that track's note: its pattern waits */
    uint32_t r_until[RC_NL];                        /* ... and until this 16th (a note played just ahead of its step) */
    volatile uint8_t rmute_n;                       /* the NTS-1's mute (the other two: k.l[].mute) */
    volatile uint32_t pos_n;                        /* its step, for the screen */
    uint32_t nts_t;                                 /* when its last note began */
    volatile uint16_t rpunch;                       /* HOME + a key: bit v that drum's hits, bit 8 + l that synth's
                                                     * notes go as they pass */
    volatile uint16_t rpunched[TK_NV];              /* the drums' steps that went by */
    volatile uint8_t rpunched_m[RC_NL];             /* the synth's: its step + 1 */
    uint32_t res_rz;                                /* resume: where that set's pattern began */
} sq_t;
static sq_t sq;
enum { SQ_STRIP_HATS = 1, SQ_STRIP_BASS = 2, SQ_STRIP_KICK = 4 };
static int sq_bass_out(void) { return sq.bkill || (sq.gig_strip & SQ_STRIP_BASS); }
/* LOW END: in techno the kick and the bass never start on the same 16th (two subs at the same millisecond fight on a
 * club system): SYN B rolls between the kicks, kick - bass - bass - bass. ELECTRO and BREAKS lock their bass to the
 * kick by design, HOUSE and DEEP swing round it, TRIP is a band */
static int sq_bass_off_kick(void)
{
    uint32_t st = sq.pat.style;
    return sq.kick_tick == sq.tick + 1u &&
           (st == ST_HYPNO || st == ST_PEAK || st == ST_MINIMAL || st == ST_GROOVE || st == ST_DUB || st == ST_HOUSE);
}

static uint32_t sq_ten(void) { return sq.ten >> 8; }    /* TENSION now, 0-100 % */
static uint32_t sq_rand(void)
{
    uint32_t x = sq.rs ? sq.rs : 0x2545F491u;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    return sq.rs = x;
}

static uint32_t sq_tick_q8(void)                   /* samples a tick, Q8 */
{
    uint32_t bpm = sq.k.bpm < 80u ? 80u : sq.k.bpm > 160u ? 160u : sq.k.bpm;
    return (uint32_t)(((uint64_t)MO_FS * 60u * 256u) / (bpm * SQ_TPQ));
}

/* SWING is everyone's: how late this tick is, for the drums, both synths, the NTS-1 and the echoes alike. The 16ths
 * on the odd places go late by the whole amount, the 32nds either side by half; triplets stay straight */
static uint32_t sq_swing_at(uint32_t tick)
{
    uint32_t p = tick % 12u;
    if (sq.trip || p % 3u)
        return 0;
    return p == 6u ? sq.sw_q8 : p ? sq.sw_q8 / 2u : 0u;
}
/* time-ordered insert (stable: same time keeps the order of arrival) */
/* a note's end, 1.5 ms before the step its gate reaches: the note-offs leave the burst on the next step (the
 * kick, the hats, the next notes) for the quiet just before it; the ear cannot tell, the MIDI line can. (A slide's
 * overlap is made by sq_mel_release and keeps its own timing) */
static uint32_t sq_off_t(uint32_t t, uint32_t gate)
{
    return t + (gate > (256u << 8) ? gate - (64u << 8) : gate);
}
static uint32_t sq_rank(uint32_t kind, uint32_t st)
{
    if (kind == EV_RT)
        return 0;
    if (st == (0x90u | ((sq.k.dch - 1u) & 15u)))
        return 1;
    return 2u + (st & 15u);                         /* (then by channel: a channel's messages together, in the order
                                                     * made: a chord's CC before its notes, a note's off before on) */
}
static void sq_push(uint32_t t, uint32_t kind, uint32_t st, uint32_t d1, uint32_t d2)
{
    uint32_t i;
    if (sq.nev >= SQ_PQ)
        return;
    i = sq.nev++;
    /* in time order; at the same instant grouped (the clock first, then the drums' notes, then each channel
     * together), so running status saves status bytes and a burst on the one is shorter on the line */
    while (i && ((int32_t)(sq.ev[i - 1].t - t) > 0 ||
                 (sq.ev[i - 1].t == t && sq_rank(sq.ev[i - 1].kind, sq.ev[i - 1].st) > sq_rank(kind, st)))) {
        sq.ev[i] = sq.ev[i - 1];
        i--;
    }
    sq.ev[i].t = t;
    sq.ev[i].kind = (uint8_t)kind;
    sq.ev[i].st = (uint8_t)st;
    sq.ev[i].d1 = (uint8_t)d1;
    sq.ev[i].d2 = (uint8_t)d2;
}

/* The NTS-1's own keyboard plays the notes 45-62 and nothing else, so TAKT's never use them: they go out 64 higher and
 * CHORDWAVE 5 takes that off again. That is how it knows a finger from the FM-1 */
static uint32_t sq_wire(uint32_t ch, uint32_t n)
{
    return n >= 45u && n <= 62u && sq.nts_ch && ch == sq.nts_ch - 1u ? n + 64u : n;
}
static void sq_send(const sq_ev_t *e)
{
    if (e->kind == EV_RT)
        mo_realtime(e->t, e->st);
    else
        mo_msg(e->t, e->st, (e->st & 0xF0u) == 0x90u ? sq_wire(e->st & 15u, e->d1) : e->d1, e->d2, 3);
}

/* ---------------------------------------------------------------- drums */
/* AUTO lengths: how long the pattern in play really is. Drums: the shortest of 16 / 32 / 64 steps after which every
 * track (each with its own loop) repeats exactly; a synth line: its own cycle when it is one (2-16 steps: a 3, 5 or
 * 7 step motif turns against the bar, true polymeter), else 16 / 32 / 64 the same way. Worked out at every bar,
 * cheap (a few thousand byte compares) */
static int sq_deq(const tk_dstep_t *a, const tk_dstep_t *b)
{
    return a->vel == b->vel && (!a->vel || (a->prio == b->prio && a->prob == b->prob && a->flag == b->flag));
}
static int sq_meq(const tk_mstep_t *a, const tk_mstep_t *b)
{
    return a->on == b->on && (!a->on || (a->deg == b->deg && a->prio == b->prio && a->prob == b->prob &&
                                         a->gate == b->gate && a->acc == b->acc && a->sld == b->sld &&
                                         a->jmp == b->jmp && a->chord == b->chord));
}
static void sq_auto_lengths(void)
{
    static const uint8_t DL[2] = {16, 32};
    uint32_t i, v, s, l, p;
    sq.dauto = 64;
    for (i = 0; i < 2u && sq.dauto == 64u; i++) {
        uint32_t ok = 1;
        for (v = 0; v < TK_NV && ok; v++) {
            uint32_t tl = sq.pat.d[v].len ? sq.pat.d[v].len : TK_DMAX;
            for (s = DL[i]; s < TK_DMAX && ok; s++)
                ok = sq_deq(&sq.pat.d[v].s[s % tl], &sq.pat.d[v].s[(s - DL[i]) % tl]);
        }
        if (ok)
            sq.dauto = DL[i];
    }
    for (l = 0; l < TK_NL; l++) {
        const tk_mstep_t *M = sq.pat.m[l];
        sq.mauto[l] = 64;
        for (p = 2; p <= 32u; p = p < 16u ? p + 1u : p * 2u) {
            uint32_t ok = 1;
            for (s = 0; s + p < TK_MMAX && ok; s++)
                ok = sq_meq(&M[s], &M[s + p]);
            if (ok) {
                sq.mauto[l] = (uint8_t)p;
                break;
            }
        }
        for (s = 0; s < TK_MMAX && !M[s].on; s++)
            ;
        if (s == TK_MMAX)
            sq.mauto[l] = 16;                       /* (an empty line: a bar) */
    }
}
static uint32_t sq_dlen(void)
{
    if (sq.rec)
        return RC_NS;
    return sq.k.dlen == TK_DLEN_AUTO ? sq.dauto : TK_DLENS[sq.k.dlen < TK_NDLEN ? sq.k.dlen : 1u];
}
static uint32_t sq_mlen(uint32_t lane)
{
    if (sq.rec)
        return sq.rx.len[lane] ? sq.rx.len[lane] : 16u;
    uint32_t i = sq.k.l[lane].len;
    return i == TK_MLEN_AUTO ? sq.mauto[lane] : TK_MLENS[i % TK_NMLEN];
}

/* T-8 SIDECHAIN's channel, 0 when off or when it would land on a channel the synths, the drums or the NTS-1 use */
static uint32_t sq_sc_on(void)
{
    uint32_t c = sq.sc_ch;
    if (!c || c > 16u || c == sq.k.l[0].ch || c == sq.k.l[1].ch || c == sq.k.dch || c == sq.nts_ch)
        return 0;
    return c;
}
/* MICRO-TIMING: the groove leans back by the same small amount at the same place in every bar (a consistent lean
 * is a groove; scatter is sloppiness): the off-beat hat the most, the 16th hats less, percussion a touch, each hit
 * within +-0.2 ms of its place. Kick, snare and clap stay on the grid (house lays its clap back 2-3 ms). In tenths
 * of a ms: off-beat hat, other hats, percussion */
static const uint8_t SQ_LATE[TK_NSTYLE][3] = {
    {12, 6, 5}, {10, 5, 5}, {15, 8, 6}, {12, 6, 6}, {3, 2, 2},   /* HYPNO PEAK DUB MINIMAL ELECTRO */
    {18, 9, 8}, {8, 4, 4}, {12, 6, 6}, {15, 8, 8}, {15, 8, 8}    /* HOUSE BREAKS GROOVE DEEP TRIP */
};
static uint32_t sq_late_q8(uint32_t v)
{
    const uint8_t *L = SQ_LATE[sq.pat.style % TK_NSTYLE];
    uint32_t tenth, j = sq_rand() % 19u;            /* (jitter: 0..18 samples, about 0.4 ms wide) */
    if (sq.fill)
        return 0;
    if (v == V_CLAP && (sq.pat.style == ST_HOUSE || sq.pat.style == ST_DEEP))
        tenth = 25;                                 /* house: the clap laid back 2.5 ms */
    else if (v == V_KICK || v == V_SNARE || v == V_CLAP)
        return 0;
    else if (v == V_HH1 || v == V_HH2)
        tenth = (sq.ds & 3u) == 2u ? L[0] : L[1];
    else
        tenth = L[2];
    tenth = tenth * 441u / 100u;                    /* in samples at 44.1 kHz (0.1 ms = 4.41 samples) */
    return (tenth > 9u ? tenth - 9u + j : j / 2u) << 8;
}
/* a drum's velocity as it goes out. MULTI cuts through everything on the DRM1, so it is played very softly: about a third,
 * its accents still above its ghosts (the soundcheck and the learn page keep their full hit, to set levels by) */
static uint32_t sq_dvel(uint32_t v, uint32_t vel) { return v == V_MULTI && vel ? 4u + vel * 3u / 10u : vel; }
static void sq_drum(uint32_t v, uint32_t t, uint32_t vel, uint32_t open, uint32_t rat, uint32_t step_q8)
{
    uint32_t note = open ? TK_NOTE_OPEN[v] : TK_NOTE[v], ch = (sq.k.dch - 1u) & 15u, i;
    if (v == V_KICK)
        sq.kick_tick = sq.tick + 1u;
    vel = sq_dvel(v, vel);
    t += sq_late_q8(v);
    sq_push(t, EV_MSG, 0x90u | ch, note, vel);
    if (v == V_KICK)
        sq.nts_kq = 1, sq.nts_kt = t;               /* NTS-1 SIDECHAIN: after this step's notes (sq_nts_kick) */
    if (v == V_KICK && sq_sc_on())                  /* T-8 SIDECHAIN: the same kick on the T-8's BD */
        sq_push(t, EV_MSG, 0x90u | ((sq.sc_ch - 1u) & 15u), 36u, vel);
    for (i = 1; i <= rat; i++)                      /* a ratchet: the step split evenly, each a little softer */
        sq_push(t + step_q8 / (rat + 1u) * i, EV_MSG, 0x90u | ch, note, vel * (8u - i) / 8u);
    sq.flash |= (uint8_t)(1u << v);
}

/* FX held: a DROP-OUT fill, the underground way: no snare roll, no crescendo, no clap ratchet. The groove thins in
 * the last beats (hats from beat 4, the kick for the last two 16ths) so the one lands in space: a soft snare ghost,
 * two low toms and one open hat are all that speak */
static int sq_fill(uint32_t v, uint32_t b, uint32_t *vel, uint32_t *open, uint32_t *rat)
{
    *open = 0;
    *rat = 0;
    switch (v) {
    case V_KICK: return b >= 14u ? 0 : -1;
    case V_SNARE: if (b == 13u) { *vel = 46u; return 1; } return b >= 12u ? 0 : -1;
    case V_DRUM1: if (b == 10u) { *vel = 78u; return 1; } return b >= 10u ? 0 : -1;
    case V_DRUM2: if (b == 14u) { *vel = 70u; return 1; } return b >= 10u ? 0 : -1;
    case V_HH1: if (b == 14u) { *vel = 72u; *open = 1; return 1; } return b >= 12u ? 0 : -1;
    case V_HH2: case V_CLAP: return b >= 12u ? 0 : -1;
    default: return -1;                             /* -1: the pattern as it is */
    }
}

static void sq_drum_step(uint32_t t, uint32_t step_q8)
{
    static const uint8_t ORDER[TK_NV] = {V_KICK, V_CLAP, V_SNARE, V_HH1, V_DRUM1, V_DRUM2, V_MULTI, V_HH2};
    uint32_t dl = sq_dlen(), k, b = sq.ds % 16u;
    uint32_t kthr = sq.k.denergy >= 50u ? 255u : sq.k.denergy * 255u / 50u;
    uint32_t thr = 25u + sq.k.denergy * 230u / 100u, hat = 0;
    if (sq.drive && !sq.gig_kick_off)
        kthr = thr = 255u;                          /* HIGH ENERGY: the whole pattern */
    sq.pos_d = sq.ds % dl;
    for (k = 0; k < TK_NV; k++) {
        uint32_t v = ORDER[k], len, s, vel, open, rat;
        const tk_dstep_t *st;
        int f;
        if ((sq.rpunch >> v) & 1u) {                /* REC: HOME + this drum's key: this step goes */
            sq.rpunched[v] |= (uint16_t)(1u << b);
            continue;
        }
        if ((sq.k.mutes >> v) & 1u)
            continue;
        if (v == V_KICK && (sq.gig_kick_off || sq.bkill || (sq.gig_strip & SQ_STRIP_KICK)))
            continue;                               /* GIG: the breakdown or a strip; ARP: the bass kill */
        if ((v == V_HH1 || v == V_HH2) && (sq.gig_strip & SQ_STRIP_HATS))
            continue;                               /* GIG: the hats stripped */
        if (sq.fill && (f = sq_fill(v, b, &vel, &open, &rat)) >= 0) {
            if (f)
                sq_drum(v, t, vel, open, rat, step_q8);
            continue;
        }
        len = sq.pat.d[v].len ? sq.pat.d[v].len : TK_DMAX;
        if (len > dl)
            len = dl;
        s = sq.ds % len;
        st = &sq.pat.d[v].s[s];
        if (!st->vel)
            continue;
        vel = st->vel;
        if (v == V_KICK && sq.pat.style == ST_HYPNO && !sq.rec) {
            /* HYPNO: the kick never thins: below 10 % it is gone (the breakdown), 10-20 % it comes back soft (the
             * ambient beat), above that it is the steady four */
            if (sq.k.denergy < 10u)
                continue;
            if (sq.k.denergy < 20u)
                vel = 50u + (sq.k.denergy - 10u) * 4u;
        } else if (st->prio > (v == V_KICK ? kthr : v == V_DRUM1 || v == V_DRUM2 || v == V_MULTI || v == V_HH2 ?
                                   thr + sq_ten() / 2u : thr))   /* (TENSION: the percussion thickens) */
            continue;                               /* ENERGY */
        if (v != V_KICK && v != V_HH1 && v != V_HH2 && !(sq.drive && !sq.gig_kick_off) &&
            (sq_rand() % 25500u) >= (uint32_t)st->prob * sq.k.dprob)
            continue;                               /* PROBABILITY (never the kick or the hats; HIGH ENERGY: all) */
        if (v == V_HH1)
            hat = 1;
        sq_drum(v, t, vel, sq_ten() > 60u ? 0u : st->flag & DF_OPEN,   /* (TENSION: the hats close) */ st->flag & DF_RAT, step_q8);
    }
    /* HIGH ENERGY: a closed hat on every 16th the pattern leaves empty, the 8ths louder (not in a breakdown, not with
     * HAT 1 muted, not over FILL) */
    if (sq.drive && !hat && !sq.fill && !sq.gig_kick_off && !(sq.gig_strip & SQ_STRIP_HATS) &&
        !((sq.k.mutes >> V_HH1) & 1u))
        sq_drum(V_HH1, t, (b & 3u) == 0u ? 100u : (b & 1u) == 0u ? 84u : 62u, 0, 0, step_q8);
}

/* ---------------------------------------------------------------- melody (two lanes, each its own channel) */
/* a generated step's pitch in semitones over the root, in pattern p's scale or cell */
static int32_t sq_semi_of(const tk_pat_t *p, const tk_mstep_t *m, uint32_t extra_deg, int32_t jump)
{
    uint32_t d = m->deg + extra_deg, o = d / 7u;
    const uint8_t *cell = tk_cell_of(p), *sc = cell ? cell : TK_SCALES[sq.k.scale % TK_NSCALE];
    int32_t n = (int32_t)(sc[d % 7u] + 12u * o) + 12 * (m->oct + jump);
    if (cell && extra_deg && sc[d % 7u] == sc[m->deg % 7u] && o == m->deg / 7u) {   /* a cell's chord voice in
                                                     * unison: the cell's next tone up instead (ONE TONE: the octave) */
        uint32_t k, base = sc[m->deg % 7u];
        for (k = 1; k < 7u && sc[(m->deg + k) % 7u] == base; k++)
            ;
        n += k < 7u ? (int32_t)((sc[(m->deg + k) % 7u] + 12u - base) % 12u) : 12;
    }
    return n;
}
/* a pitch as a MIDI note, by octaves into 12 .. 127 (note 0 means "none" in the lists of what sounds) */
static uint32_t sq_fold(int32_t n)
{
    while (n < 12)
        n += 12;
    while (n > 127)
        n -= 12;
    return (uint32_t)n;
}
static uint32_t sq_note_of(uint32_t lane, const tk_mstep_t *m, uint32_t extra_deg, int32_t jump)
{
    if (sq.rec) {                                   /* REC: semitones over the root, as recorded (extra: too) */
        int32_t r = (int32_t)(12u * (sq.k.l[lane].oct + 1u) + sq.k.root) + (int32_t)m->deg - RC_DEG0 + (int32_t)extra_deg;
        return sq_fold(r);
    }
    return sq_fold((int32_t)(12u * (sq.k.l[lane].oct + 1u) + sq.k.root) + sq_semi_of(&sq.pat, m, extra_deg, jump));
}
static uint32_t sq_ch(uint32_t lane) { return (sq.k.l[lane].ch - 1u) & 15u; }
static void sq_note_on(uint32_t lane, uint32_t t, uint32_t n, uint32_t vel)
{
    sq.held_t[lane] = t;
    sq.held_ch[lane] = (uint8_t)sq_ch(lane);
    sq_push(t, EV_MSG, 0x90u | sq_ch(lane), n, vel);
    sq.mel_t[lane] = (t >> 8) + MO_LAT;
    sq.mel_n[lane]++;
}

/* NTS-1 CHORDS: the NTS-1's channel, 0 when off or when it would land on a channel another synth or the drums use */
static uint32_t sq_nts_on(void)
{
    uint32_t c = sq.nts_ch;
    if (!c || c > 16u || c == sq.k.l[0].ch || c == sq.k.l[1].ch || c == sq.k.dch)
        return 0;
    return c;
}
/* the chord for a chord step: the first type in a list whose notes are all in the scale (so it is always in key).
 * The list follows the step (a 7th on top or a triad) and the style: DUB plays open minor 7ths, DEEP / HOUSE /
 * GROOVE 9ths. A diminished degree gets the half-diminished 7th; where no type fits (an augmented degree of the
 * harmonic scales, a pentatonic's gap) the NTS-1 plays the root alone rather than a note out of key */
static uint32_t sq_nts_type_of(const tk_pat_t *p, const tk_mstep_t *m)
{
    /* No bright major colours (the "uplifting" tell): the in-key lists hold only minor, suspended, half-diminished
     * and open shapes. DUB, DEEP, HOUSE and GROOVE play one chord SHAPE moved in parallel up and down the scale, as
     * the dub stab is played (one fixed hand on the keys), so the colour stays the same dark one wherever it goes */
    static const uint8_t L_SEV[] = {CW_MIN7, CW_M7B5, CW_SUS4, CW_MINOR, CW_SUS2, CW_FIFTH, CW_ROOT};
    static const uint8_t L_TRI[] = {CW_MINOR, CW_SUS4, CW_SUS2, CW_FIFTH, CW_M7B5, CW_ROOT};
    const uint8_t *sc = TK_SCALES[sq.k.scale % TK_NSCALE], *l;
    uint32_t mask = 0, root = sc[m->deg % 7u], i, n, st = p->style;
    if (st == ST_DUB)
        return CW_DUB;
    if (tk_cell_of(p)) {                            /* a pitch cell: on the cell's own root its dissonant chord, once
                                                     * SYN A's energy is up (from 35 %); below that and on its other
                                                     * tones the bare tone, which CHORDWAVE 1.1 plays as a wide drone.
                                                     * So the clash comes and goes, and never leaves the cell */
        static const uint8_t CC[TK_NCELL] = {CW_ROOT, CW_FIFTH, CW_FLAT2, CW_TRITONE, CW_TRITONE, CW_FLAT9, CW_TRITONE,
                                             CW_MINOR, CW_FIFTH, CW_ADD9};
        uint32_t c = (p->var >> 4) - 1u;
        if (c == 1u)                                /* (ROOT + FIFTH: always an open fifth) */
            return CW_FIFTH;
        return TK_CELLS[c][m->deg % 7u] == 0u && sq.k.l[0].energy >= 35u ? CC[c] : CW_ROOT;
    }
    if (st == ST_DEEP)
        return CW_MIN9;
    if (st == ST_HOUSE)                             /* (the pattern's flavour: deep 9ths, the dub chord, else 7ths) */
        return ((p->var >> 4) & 3u) == 1u ? CW_MIN9 : ((p->var >> 4) & 3u) == 2u ? CW_DUB : CW_MIN7;
    if (st == ST_GROOVE)
        return CW_MIN7;
    for (i = 0; i < 7u; i++)
        mask |= 1u << sc[i];
    if (m->chord >= 6u)
        l = L_SEV, n = sizeof L_SEV;
    else
        l = L_TRI, n = sizeof L_TRI;
    for (i = 0; i < n; i++) {
        uint32_t v, ok = 1;
        for (v = 0; v < 4u; v++) {
            int32_t iv = TK_CW_CHORDS[l[i]][v];
            if (iv != 99 && !((mask >> ((root + (uint32_t)iv) % 12u)) & 1u))
                ok = 0;
        }
        if (ok)
            return l[i];
    }
    return CW_ROOT;
}
/* the chord a step gets now. Every 16 bars the track may lean to a relative of its chord (the bare fifth, the fifth under
 * a flat 6th, in a scale with a flat 2nd a flat 9th): the same root and the same mood, another light. Minor families only, and in the keyed genres only notes of
 * the scale. A step without a chord (the NTS-1 ALONE): the bare tone. ds: the 16th it plays on */
static uint32_t sq_nts_type(const tk_mstep_t *m, uint32_t ds)
{
    static const uint8_t REL[6][4] = {{CW_MIN7, CW_FIFTH, CW_FLAT6, CW_MIN11}, {CW_DUB, CW_FIFTH, CW_FLAT6, CW_MIN11},
                                      {CW_MIN9, CW_FIFTH, CW_MIN11, CW_FLAT6}, {CW_MINOR, CW_FIFTH, CW_FLAT6, CW_ADD9},
                                      {CW_SUS4, CW_FIFTH, CW_QUART, CW_FLAT6}, {CW_FIFTH, CW_FLAT6, CW_FIFTH, CW_OPEN11}};
    uint32_t ty, i, v, k, r, st = sq.pat.style;
    /* a line of single notes, ALONE: for 32 bars of every 48 its core notes open into chords, dark ones */
    ty = m->chord || !sq.nts_alone || (m->prio == 0u && ((sq.nts_h >> 3) + ds / 256u) % 3u) ?
             sq_nts_type_of(&sq.pat, m) : CW_ROOT;
    if (tk_cell_of(&sq.pat))
        return ty;
    if (sq.nts_thin && sq.nts_b6 && !sq.nts_alone && !m->chord)
        return CW_MIN11;                            /* (with the 4th in it the flat 6th stays minor: iv over i) */
    k = (sq.nts_h >> 5) + ds / 256u;                /* 16 bars each: home, away, home, further, .. */
    r = (k & 1u) ? 1u + (k >> 1) % 3u : 0u;
    for (i = 0; i < 6u && REL[i][0] != ty; i++)
        ;
    if (i >= 6u || !r)
        return ty;
    i = REL[i][r];
    if (i == CW_FLAT6 && TK_SCALES[sq.k.scale % TK_NSCALE][1] == 1u && m->deg % 7u == 0u)
        i = CW_FLAT9;
    if (i == CW_FLAT6 || i == CW_FLAT9 || (st != ST_DUB && st != ST_DEEP && st != ST_HOUSE && st != ST_GROOVE)) {   /* (those move one shape in parallel) */
        const uint8_t *sc = TK_SCALES[sq.k.scale % TK_NSCALE];
        uint32_t mask = 0;
        for (v = 0; v < 7u; v++)
            mask |= 1u << sc[v];
        for (v = 0; v < 4u; v++)
            if (!((mask >> ((sc[m->deg % 7u] + (uint32_t)TK_CW_CHORDS[i][v]) % 12u)) & 1u))
                return ty;
    }
    return i;
}
/* the chord step a SYN A step means on the NTS-1: under a line of single notes, the root */
static tk_mstep_t sq_nts_step(const tk_mstep_t *m)
{
    tk_mstep_t c = *m;
    if (!m->chord && !sq.nts_alone && sq.nts_thin)
        c.deg = 0;
    return c;
}
#include "tk_dark.inc"
/* does this SYN A step go to the NTS-1? */
static int sq_nts_takes(const tk_mstep_t *m)
{
    return m->chord || sq.nts_alone || sq.nts_thin;
}
/* a track's own number, from its SYN A line and its genre; a new one when most of the line is new (a dice, a style, a
 * pattern recalled), not when it evolves */
static void sq_nts_track(const tk_pat_t *was, const tk_pat_t *p)
{
    uint32_t i, n = 0, diff = 0, h = 2166136261u + p->style;
    for (i = 0; i < TK_MMAX; i++) {
        const tk_mstep_t *a = &was->m[0][i], *b = &p->m[0][i];
        n += a->on || b->on;
        diff += (a->on != 0) != (b->on != 0) || (b->on && a->deg != b->deg);
        h = (h ^ (b->on ? b->deg + 1u : 0u)) * 16777619u;
    }
    if (diff * 2u > n || was->style != p->style || !sq.nts_h)
        sq.nts_h = (h ^ (h >> 15)) | 1u;
}
/* a note to be stopped at t that has not begun by then (a swung step's, or a key's just ahead of its 16th, still in the
 * list): it goes from the list, or it would sound after its own end and hang. 1: it was there */
static int sq_unsent(uint32_t ch, uint32_t n, uint32_t t)
{
    uint32_t i;
    for (i = 0; i < sq.nev; i++)
        if (sq.ev[i].kind == EV_MSG && sq.ev[i].st == (0x90u | ch) && sq.ev[i].d1 == n && sq.ev[i].d2 &&
            (int32_t)(sq.ev[i].t - t) > 0) {
            for (; i + 1u < sq.nev; i++)
                sq.ev[i] = sq.ev[i + 1u];
            sq.nev--;
            return 1;
        }
    return 0;
}
/* the NTS-1's note stops at t: its scheduled note-off comes now instead (none pending: it has ended already, nothing
 * to send; the jack's bursts stay short) */
static void sq_nts_release(uint32_t t)
{
    uint32_t j, ch = (sq.nts_ch - 1u) & 15u;
    if (!sq.nts_held)
        return;
    (void)sq_unsent(ch, sq.nts_held, t);
    for (j = 0; j < sq.nev; j++)
        if (sq.ev[j].kind == EV_MOFF && sq.ev[j].d1 == sq.nts_held && (sq.ev[j].st & 15u) == ch) {
            for (; j + 1u < sq.nev; j++)
                sq.ev[j] = sq.ev[j + 1u];
            sq.nev--;
            sq_push(t, EV_MOFF, 0x90u | ch, sq.nts_held, 0);
            break;
        }
    sq.nts_held = 0;
}
/* CHORDWAVE 5's codes on CC 55, which is also its knob B: a hand cannot go from one end to the other between two
 * readings, so 0, 127, v is a chord and 127, 0, 4 v + 2 a command (0-7 one family, 8-11 the voicing, 12-15 the
 * energy, 16-22 the whole row of waves, a little darker or brighter, 24-31 how deep a kick ducks), and the knob stays yours. 6 ms apart, so the NTS-1 takes each for a change of its own. It may start with a note: the
 * oscillator still gives that note the chord */
#define SQ_CODE_GAP (MO_FS * 6u / 1000u * 256u)
/* cmd 0 a chord, 1 a command, 2 a quarter of the scale (95, 32, 4 v + 2) for the NTS-1's own keyboard */
static void sq_nts_code(uint32_t t, int cmd, uint32_t v)
{
    uint32_t st = 0xB0u | ((sq.nts_ch - 1u) & 15u);
    if (sq.nev + 3u > SQ_PQ - 16u)
        return;                                     /* (never in the way of a note) */
    if (sq.nts_c_free - t < SQ_CODE_GAP * 32u)      /* (after those still on their way) */
        t = sq.nts_c_free;
    sq.nts_c_free = t + SQ_CODE_GAP * 3u;
    sq_push(t, EV_MSG, st, 55u, cmd == 2 ? 95u : cmd ? 127u : 0u);
    sq_push(t + SQ_CODE_GAP, EV_MSG, st, 55u, cmd == 2 ? 32u : cmd ? 0u : 127u);
    sq_push(t + SQ_CODE_GAP * 2u, EV_MSG, st, 55u, cmd ? 4u * v + 2u : TK_CW_CC(v));
    sq.nts_cc_ds = sq.ds;
    if (!cmd)
        sq.nts_cc = (uint8_t)v;
}
/* NTS-1 SIDECHAIN: a kick the DRM1 plays (never a muted, killed or stripped one) goes to the NTS-1 as 32, 95 at the
 * same moment, and it ducks 6 ms later, under the kick's body. It never waits: a code on its way (a chord that
 * could not be told ahead) wins */
static void sq_nts_kick(uint32_t t)
{
    uint32_t st = 0xB0u | ((sq.nts_ch - 1u) & 15u);
    if (!sq_nts_on() || sq.nts_sc == 1u || sq.nev + 2u > SQ_PQ - 16u || sq.nts_c_free - t - 1u < SQ_CODE_GAP * 32u)
        return;
    sq_push(t, EV_MSG, st, 55u, 32u);
    sq_push(t + SQ_CODE_GAP, EV_MSG, st, 55u, 95u);
    sq.nts_c_free = t + SQ_CODE_GAP * 2u;
}
/* where the NTS-1 plays: one family, or the whole row, each track a little darker or brighter than the last */
static uint32_t sq_nts_sound(void)
{
    uint32_t h = sq.rec ? (uint32_t)sq.pat.var ^ sq.pat.var >> 4 : sq.nts_h;
    return sq.nts_snd ? (sq.nts_snd - 1u) % TK_NSND : 16u + h % 7u;
}
/* the pitch classes for the NTS-1's own keyboard: the scale without its flat 6th (over the root's chord that one note
 * would make a major chord) */
static uint32_t sq_nts_mask(void)
{
    const uint8_t *sc = TK_SCALES[sq.k.scale % TK_NSCALE];
    uint32_t k, m = 0;
    for (k = 0; k < 7u; k++)
        if (sc[k] != 8u)
            m |= 1u << ((sc[k] + sq.k.root) % 12u);
    return m;
}
/* after each 16th: the NTS-1 told what comes next, one code a 16th at most: the next chord's type, else the sound, how
 * wide the chords lie (another way every 32 bars) and how deep a kick ducks. All of it
 * again every 8 bars, in case the NTS-1 was switched on later */
static void sq_nts_feed(uint32_t t)
{
    static const uint8_t VOI[4][4] = {{0, 1, 0, 2}, {1, 0, 1, 3}, {0, 2, 0, 1}, {0, 3, 1, 0}};
    static const uint8_t DUCK[4] = {3, 0, 5, 7};    /* 3.5, 0, 6, 10 dB */
    uint32_t k, len, want[8], e = sq.k.l[0].energy;
    if (!sq_nts_on())
        return;
    if (sq.ds % 128u == 0u)
        memset(sq.nts_c, 255, sizeof sq.nts_c), sq.nts_cc = 255u;
    if (t - sq.nts_t < MO_FS * 60u / 1000u * 256u)  /* (a note just began: a chord told now would be taken for its own) */
        return;
    if (sq.ds % 16u == 1u && !sq.rec) {
        for (k = 0, len = sq_mlen(0); k < len && !(sq.pat.m[0][k].on && sq.pat.m[0][k].chord &&
                                                  sq.pat.m[0][k].prio <= 25u + sq.k.l[0].energy * 230u / 100u); k++)
            ;
        sq.nts_thin = k >= len;
        for (k = 0, sq.nts_b6 = 0; k < len; k++)
            sq.nts_b6 |= sq.pat.m[0][k].on && (sq_semi_of(&sq.pat, &sq.pat.m[0][k], 0, 0) + 1200) % 12 == 8;
    }
    if (sq.rec) {
        uint32_t now = sq.tick / 6u - sq.rz;
        len = sq.rx.len[RL_NTS] ? sq.rx.len[RL_NTS] : 16u;
        for (k = 1; k <= len; k++) {
            const tk_mstep_t *m = &sq.rx.n[(now + k) % len];
            if (!m->on)
                continue;
            if (m->chord % CW_NCH != sq.nts_cc) {
                sq_nts_code(t, 0, m->chord % CW_NCH);
                return;
            }
            break;
        }
    } else {
        uint32_t from = sq.ms[0] + 1u, di = sq.k.l[0].div % TK_NDIV, div = sq.trip ? TK_DIVS_T[di] : TK_DIVS[di];
        uint32_t at = sq.tick / div + 1u;
        len = sq_mlen(0);
        if (sq.nts_thin && !sq.nts_alone) {         /* (the next one is the first note of the next two bars) */
            if (sq.nts_bar2 == sq.tick / (SQ_TPQ * 8u))
                from = at = (sq.nts_bar2 + 1u) * SQ_TPQ * 8u / div;
        }
        for (k = 0; k < len; k++) {
            const tk_mstep_t *m = &sq.pat.m[0][(from + k) % len];
            uint32_t ty;
            if (!m->on || !sq_nts_takes(m) || m->prio > 25u + sq.k.l[0].energy * 230u / 100u)
                continue;
            {
                const tk_mstep_t c = sq_nts_step(m);
                ty = sq_nts_type(&c, (at + k) * div / 6u);
            }
            if (ty != sq.nts_cc) {
                sq_nts_code(t, 0, ty);
                return;
            }
            break;
        }
    }
    want[0] = sq_nts_sound();
    want[1] = sq.rec ? 0u : VOI[(sq.nts_h >> 9) & 3u][(sq.ds / 512u) & 3u];
    want[2] = 24u + DUCK[sq.nts_sc & 3u];
    want[3] = e < 30u ? 12u : e < 55u ? 13u : e < 80u ? 14u : 15u;   /* SYN A's energy: wider, more open */
    {
        uint32_t m = sq_nts_mask();
        for (k = 0; k < 4u; k++)
            want[4u + k] = k << 3 | (m >> (3u * k) & 7u);
    }
    for (k = 0; k < 8u; k++)
        if (want[k] != sq.nts_c[k]) {
            sq_nts_code(t, k < 4u ? 1 : 2, want[k] + (k == 1u ? 8u : 0u));
            sq.nts_c[k] = (uint8_t)want[k];
            return;
        }
}
/* a note on the NTS-1: the old one's end, then the root (the note-off and note-on share one
 * status byte), with SYN A's gate (LEGATO: LONG) */
static uint32_t sq_nts_note(uint32_t n1)
{
    int32_t n = (int32_t)n1 + 12 * (int32_t)sq.nts_oct;
    while (n > 103)
        n -= 12;                                    /* (the chord's top stays under 127) */
    while (n < 40)
        n += 12;                                    /* (under E2 CHORDWAVE plays a bass) */
    return (uint32_t)n;
}
static void sq_nts_chord(uint32_t t, const tk_mstep_t *m, uint32_t n1, uint32_t vel, uint32_t div_q8, uint32_t lgate)
{
    static const uint8_t GPCT[4] = {45, 85, 160, 160};
    uint32_t ch, type, gate;
    uint32_t n = sq_nts_note(n1);
    if (!sq_nts_on())
        return;
    ch = (sq.nts_ch - 1u) & 15u;
    type = sq.rec ? m->chord % CW_NCH : sq_nts_type(m, sq.tick / 6u);
    if (type != sq.nts_cc)                          /* (it is told ahead; this is a key, or a pattern just changed) */
        sq_nts_code(t + SQ_CODE_GAP / 2u, 0, type);
    sq_nts_release(t);
    sq_push(t, EV_MSG, 0x90u | ch, (uint32_t)n, vel);
    sq.nts_held = (uint8_t)n;
    sq.nts_last = (uint8_t)type;
    sq.nts_t = t;
    gate = (sq.rec ? 100u : GPCT[lgate & 3u]) * (m->gate ? m->gate : 2u);
    gate = (uint32_t)(((uint64_t)div_q8 * gate) / 400u);
    if (gate < 256u * 40u)
        gate = 256u * 40u;
    sq_push(sq_off_t(t, gate), EV_MOFF, 0x90u | ch, (uint32_t)n, 0);
    sq.dk_c = (uint8_t)n, sq.dk_ty = (uint8_t)type, sq.dk_ct = t, sq.dk_ce = t + gate;
}

/* the NTS-1 ALONE plays SYN B's line too: an octave down, where CHORDWAVE 2 is a bass, between SYN A's notes (one that
 * lands with a chord is left to the chord, whose sub is there). The chord before rings on over it */
static void sq_nts_bass(uint32_t t, uint32_t n1, uint32_t vel, uint32_t gate)
{
    uint32_t ch = (sq.nts_ch - 1u) & 15u, n = n1;
    if (!sq_nts_on() || (sq.nts_held && sq.nts_t == t))
        return;
    while (n >= 40u)
        n -= 12u;
    while (n < 28u)
        n += 12u;
    sq_nts_release(t);
    sq_push(t, EV_MSG, 0x90u | ch, n, vel);
    sq.nts_held = (uint8_t)n;
    sq.nts_t = t;
    sq_push(sq_off_t(t, gate), EV_MOFF, 0x90u | ch, n, 0);
}

/* the notes sounding stop at t; a slide plays the next note first and stops the old one right after it */
static void sq_mel_release(uint32_t lane, uint32_t t, int slide)
{
    uint32_t i, j, ch = sq.held_ch[lane];
    for (i = 0; i < 2u; i++) {
        if (!sq.held[lane][i])
            continue;
        (void)sq_unsent(ch, sq.held[lane][i], t);
        for (j = 0; j < sq.nev; j++)                /* its scheduled note-off goes */
            if (sq.ev[j].kind == EV_MOFF && sq.ev[j].d1 == sq.held[lane][i] && (sq.ev[j].st & 15u) == ch) {
                for (; j + 1u < sq.nev; j++)
                    sq.ev[j] = sq.ev[j + 1u];
                sq.nev--;
                break;
            }
        sq_push(slide ? t + 64u : t, EV_MOFF, 0x90u | ch, sq.held[lane][i], 0);   /* (velocity 0: running status) */
        sq.held[lane][i] = 0;
    }
}

/* what else sounds on a channel (a HIGH ENERGY fill, on its way to its own end) ends at t */
static void sq_end_others(uint32_t l, uint32_t t)
{
    uint32_t i, ch = sq_ch(l), n = sq.nev;
    for (i = 0; i < sq.nev && n; i++) {
        sq_ev_t e = sq.ev[i];
        if (e.kind != EV_MOFF || (e.st & 15u) != ch || e.d1 == sq.held[l][0] || e.d1 == sq.held[l][1] ||
            (int32_t)(e.t - t) <= 0)
            continue;
        for (; i + 1u < sq.nev; i++)
            sq.ev[i] = sq.ev[i + 1u];
        sq.nev--;
        if (!sq_unsent(ch, e.d1, t))                /* (one that has not begun yet does not begin) */
            sq_push(t, EV_MOFF, e.st, e.d1, 0);
        i = 0xFFFFFFFFu, n--;                       /* (from the top: the list has moved) */
    }
}
static uint32_t sq_cr_span(void) { return 48u << (sq.k.crspan > 2u ? 2u : sq.k.crspan); }   /* ticks */
/* 0: SYN A's call, 1: SYN B's answer, 2: no call and response (off, or a synth muted) */
static uint32_t sq_cr_window(void)
{
    if (sq.rec)
        return 2u;
    if (!sq.k.cr || sq.k.l[0].mute || sq.k.l[1].mute || sq.pat.style == ST_TRIP || sq.pat.style == ST_HOUSE)
        return 2u;                                  /* (TRIP, HOUSE: the bass and the chords play together, a band) */
    if (sq.pat.style == ST_HYPNO)                   /* HYPNO: SYN B answers one window in four, the call never stops */
        return (sq.tick / sq_cr_span()) % 4u == 3u ? 1u : 0u;
    return (sq.tick / sq_cr_span()) & 1u;
}
static void sq_mel_step(uint32_t lane, uint32_t t, uint32_t div_q8);
/* ECHO: in B's window, A's call played back by B at the same places, in B's register; 1/16 notes */
static void sq_echo_tick(uint32_t t, uint32_t tq)
{
    uint32_t span = sq_cr_span(), off = sq.tick % span, w = sq_cr_window();
    if (off == 0u) {
        if (w == 0u)
            sq.echo_n = 0;                          /* a new call */
        sq.echo_i = 0;
    }
    if (w != 1u || sq.k.cr != 2u || sq_bass_out())
        return;
    while (sq.echo_i < sq.echo_n && sq.echo[sq.echo_i].off <= off) {
        if (sq.echo[sq.echo_i].off == off && !sq_bass_off_kick()) {
            tk_mstep_t e = {0};
            uint32_t n;
            e.deg = sq.echo[sq.echo_i].deg;
            e.oct = sq.echo[sq.echo_i].oct;
            n = dk_bass(sq_note_of(1, &e, 0, 0), t);
            sq_mel_release(1, t, 0);
            sq_note_on(1, t, n, 104);
            sq.held[1][0] = (uint8_t)n;
            sq.held_slide[1] = 0;
            sq_push(t + tq * 5u, EV_MOFF, 0x90u | sq_ch(1), n, 0);
            sq.m_end[1] = t + tq * 5u;
            dk_note(1, n, 0, t);
            sq.mflash |= 2u;
        }
        sq.echo_i++;
    }
}

static void sq_mel_step(uint32_t lane, uint32_t t, uint32_t div_q8)
{
    static const uint8_t GATE_PCT[4] = {45, 85, 160, 0}, REC_PCT[4] = {50, 100, 200, 0};   /* (REC: 100 % as played) */
    const tk_lane_t *L = &sq.k.l[lane];
    uint32_t len = sq_mlen(lane), s = sq.ms[lane] % len;
    /* (e255 stops at 254: 255 in a step's accent / jump means never, even at full energy) */
    uint32_t e255 = L->energy >= 100u ? 254u : L->energy * 255u / 100u, thr = 25u + L->energy * 230u / 100u;
    const tk_mstep_t *m = &sq.pat.m[lane][s];
    uint32_t n1, n2 = 0, vel, gate, acc_thr, sld_thr;
    int slide;
    sq.pos_m[lane] = s;
    if (sq.rec) {
        if ((sq.rpunch >> (8u + lane)) & 1u) {      /* HOME + a black key: this step goes */
            sq.rpunched_m[lane] = (uint8_t)(s + 1u);
            if (sq.held[lane][0] && !sq.rlive[lane])
                sq_mel_release(lane, t, 0);
            return;
        }
        if (sq.rlive[lane] || (int32_t)(sq.tick / 6u - sq.r_until[lane]) < 0)
            return;                                 /* your finger plays this track now */
    }
    {   /* CALL AND RESPONSE: SYN A calls, SYN B answers. While A calls, B keeps only its anchor notes, softer; while
         * B answers, A rests and B plays more (TRADE) or plays A's call back in its own register (ECHO) */
        uint32_t w = sq_cr_window();
        if (w == 1u && lane == 0u && sq.pat.style != ST_HYPNO) {   /* A rests (in HYPNO it keeps turning) */
            if (sq.held[0][0] && sq.held_slide[0])
                sq_mel_release(0, t, 0);
            return;
        }
        if (w == 0u && lane == 1u && m->on && m->prio > 0u)
            return;                                 /* B: anchors only under the call */
        if (w == 1u && lane == 1u) {
            if (sq.k.cr == 2u)
                return;                             /* ECHO: the answer comes from sq_echo_tick */
            thr = thr + 70u > 255u ? 255u : thr + 70u;
        }
    }
    if (sq.ten) {                                   /* TENSION: the bass held back to its anchors, SYN A filling in */
        thr = lane ? thr * (100u - sq_ten() * 7u / 10u) / 100u : thr + sq_ten() * 6u / 10u;
        thr = thr > 255u ? 255u : thr;
    }
    if (!m->on || L->mute || (lane == 1u && sq_bass_out()) || m->prio > thr ||
        (sq_rand() % 25500u) >= (uint32_t)m->prob * L->prob) {
        if (sq.held[lane][0] && sq.held_slide[lane] &&
            (!sq.rec || L->mute || (lane == 1u && sq_bass_out()) || (int32_t)(t - sq.m_end[lane]) >= 0))
            sq_mel_release(lane, t, 0);             /* a slide into nothing ends there (REC: a slide holds over the
                                                     * steps between, to the note it goes to) */
        return;
    }
    if (lane == 1u && !sq.rec && sq_bass_off_kick()) {   /* LOW END: a bass note on the kick moves a 16th later, into the
                                                     * gap (or goes, if the line has its own note there) */
        uint32_t six = div_q8 / (sq.trip ? TK_DIVS_T[L->div % TK_NDIV] : TK_DIVS[L->div % TK_NDIV]) * 6u;
        uint32_t dt = sq.trip ? TK_DIVS_T[L->div % TK_NDIV] : TK_DIVS[L->div % TK_NDIV];
        if (dt <= 6u && sq.pat.m[1][(s + 1u) % len].on) {
            if (sq.held[1][0] && sq.held_slide[1])
                sq_mel_release(1, t, 0);
            return;
        }
        t = t - sq_swing_at(sq.tick) + six + sq_swing_at(sq.tick + 6u);   /* (swung like the hat it lands with) */
        div_q8 = div_q8 > six + six / 2u ? div_q8 - six : six / 2u;
    }
    if (sq.held[lane][0] && (int32_t)(sq.held_t[lane] - t) >= 0)
        return;                                     /* a note already starts here (one moved off the kick, or the old
                                                     * pattern's last as the new one comes in): a mono synth gets one */
    n1 = sq_note_of(lane, m, 0, m->jmp <= e255 ? 1 : 0);
    if (m->chord && sq.voices[lane] >= 2u)          /* (a mono synth would play the chord's top note instead) */
        n2 = sq_note_of(lane, m, m->chord, 0);
    if (!sq.rec) {                                  /* NO MAJOR CHORDS (REC: your own notes play as you played them) */
        if (lane == 1u)
            n1 = dk_bass(n1, t);
        else
            dk_lead(&n1, &n2, m, t, sq_nts_on() && sq_nts_takes(m) &&
                    (m->chord || sq.nts_alone || sq.tick / (SQ_TPQ * 8u) != sq.nts_bar2));
        dk_note(lane, n1, n2, t);
    }
    {   /* ACID MOVES: SYN B's accents and slides follow the set (255 in a step means never) */
        uint32_t at = e255, st = e255 * 7u / 10u;
        if (lane == 1u && (sq.acid_acc || sq.acid_sld)) {
            at = at + sq.acid_acc > 254u ? 254u : at + sq.acid_acc;
            st = st + sq.acid_sld > 254u ? 254u : st + sq.acid_sld;
        }
        acc_thr = at, sld_thr = st;
    }
    vel = m->acc <= acc_thr ? 127u : 96u;
    if (sq_cr_window() == 0u && lane == 1u)
        vel = 80u;                                  /* under the call: B stays back */
    if (sq_cr_window() == 0u && lane == 0u && sq.k.cr == 2u && sq.echo_n < 24u) {   /* ECHO: remember the call */
        sq.echo[sq.echo_n].off = (uint16_t)(sq.tick % sq_cr_span());
        sq.echo[sq.echo_n].deg = m->deg;
        sq.echo[sq.echo_n].oct = (int8_t)(m->oct + (m->jmp <= e255 ? 1 : 0));
        sq.echo_n++;
    }
    slide = sq.held_slide[lane] || L->gate == 3u;
    if (slide && n1 == sq.held[lane][0])
        slide = 0;                                  /* the same note again: no slide (its note-off would end it) */
    sq_end_others(lane, t);                         /* (a HIGH ENERGY fill still sounding: the T-8 would slide out of it) */
    sq_mel_release(lane, t, slide);
    sq_note_on(lane, t, n1, vel);
    sq.held[lane][0] = (uint8_t)n1;
    sq.last_n[lane] = (uint8_t)n1;
    sq.m_end[lane] = t + div_q8 * 64u;              /* (a slide: until the next note; set again below if not) */
    if (n2 && n2 != n1) {
        sq_push(t, EV_MSG, 0x90u | sq_ch(lane), n2, vel);
        sq.held[lane][1] = (uint8_t)n2;
    }
    if (lane == 0u && sq.nts_ch && !sq.rec && sq_nts_takes(m)) {   /* (REC: the NTS-1 has its own track) */
        uint32_t b2 = sq.tick / (SQ_TPQ * 8u);
        if (m->chord || sq.nts_alone)
            sq_nts_chord(t, m, n1, vel, div_q8, L->gate);
        else if (b2 != sq.nts_bar2) {               /* one long chord under a line of single notes */
            tk_mstep_t p = sq_nts_step(m);          /* (on the root: SYN A moves over it) */
            p.gate = 16;
            sq_nts_chord(t, &p, sq_note_of(0, &p, 0, 0), 90u, sq_tick_q8() * 24u, 1);
        }
        sq.nts_bar2 = b2;
    }
    if (lane == 1u && sq.nts_alone && sq.nts_ch && !sq.rec)
        sq_nts_bass(t, n1, vel, div_q8 * (m->gate ? m->gate : 2u) / 4u);
    sq.held_slide[lane] = (uint8_t)(m->sld <= sld_thr || L->gate == 3u);
    if (sq.rec)                                     /* a slide: held to where it was played to; LEGATO: to the next
                                                     * note, once round the pattern at most */
        sq.m_end[lane] = t + (L->gate == 3u ? div_q8 * len : div_q8 * m->gate / 4u) - div_q8 / 4u;
    if (!sq.held_slide[lane]) {                     /* its own note-off (a slide's comes with the next note) */
        gate = (sq.rec ? REC_PCT : GATE_PCT)[L->gate & 3u] * (m->gate ? m->gate : 2u);
        if (lane == 0u)
            gate += gate * sq_ten() / 100u;         /* TENSION: SYN A rings up to twice as long */
        gate = (uint32_t)(((uint64_t)div_q8 * gate) / 400u);
        if (gate < 256u * 40u)
            gate = 256u * 40u;                      /* ~1 ms at least */
        sq_push(sq_off_t(t, gate), EV_MOFF, 0x90u | sq_ch(lane), n1, 0);
        sq.m_end[lane] = t + gate;
        if (sq.held[lane][1])
            sq_push(sq_off_t(t, gate), EV_MOFF, 0x90u | sq_ch(lane), sq.held[lane][1], 0);
    }
    sq.mflash |= (uint8_t)(1u << lane);
}

/* HIGH ENERGY: a 16th (drum step b of the bar, at t, swung as the drums) where a melody has nothing sounding gets a
 * short note: SYN B (the bass) on every 16th, one note, the off-beat 8ths accented, a breath before the one every
 * fourth bar and two 16ths left out every other bar so it still grooves; a long bass note ends for it, a sliding
 * one slides into it (the T-8's acid); through call and response too. SYN A on the 8ths only, softer, only where nothing sounds, and not in its
 * quiet window. From the last note each played, so it stays in key and in the phrase. Not in triplets, a breakdown,
 * BASS KILL or a mute */
static void sq_drive_fill(uint32_t ds, uint32_t t, uint32_t tq)
{
    static const uint16_t MASK_B[4] = {0xFFFFu, 0xFDFDu, 0xFFFFu, 0x7FFFu}, MASK_A[4] = {0x5555u, 0x5555u, 0x5555u,
                                                                                        0x1555u};
    uint32_t b = ds % 16u, bar = (ds / 16u) % 4u, l, w = sq_cr_window();
    if (!sq.drive || sq.trip || sq.gig_kick_off)
        return;
    for (l = 0; l < TK_NL; l++) {
        uint32_t n = sq.last_n[l], gate, vel;
        int sl = 0;
        if (!n || sq.rlive[l] || sq.k.l[l].mute || (l == 1u && (sq_bass_out() || sq_bass_off_kick())))
            continue;                               /* nothing played yet, or silenced */
        if (l == 0u && (w == 1u || sq.held_slide[0] || (int32_t)(t - sq.m_end[0]) < 0))
            continue;                               /* the Nyx: its quiet window, or a note still sounding */
        if (!(((l ? MASK_B[bar] : MASK_A[bar]) >> b) & 1u))
            continue;
        if (l == 1u && sq_ten() >= 50u && (b & 3u) != 2u)
            continue;                               /* TENSION: the roll thins to the off-beats */
        if (l == 1u && (uint32_t)(t - sq.held_t[1]) < tq * 4u)
            continue;                               /* this 16th has its own bass note */
        if (!sq.rec) {                              /* (no major chords: the harmony may have moved on since) */
            if (l == 1u)
                n = dk_bass(n, t);
            else if (dk_clash(0, n, 0, t))
                continue;
        }
        if (l == 1u && sq.held[1][0] && (sq.held_slide[1] || (int32_t)(t - sq.m_end[1]) < 0)) {
            sl = sq.held_slide[1] && sq.held[1][0] != n;   /* a slide slides into the fill (the T-8's acid) */
            if (!sl)
                sq_mel_release(1, t, 0);            /* a long bass note ends here for the roll */
        }
        /* the bass rolls on one note (no octave bouncing): the dynamics carry it, the off-beat 8th pushed, the
         * 16ths between back */
        vel = l ? ((b & 3u) == 2u ? 104u : (b & 3u) == 0u ? 92u : 70u + sq_rand() % 10u) : 76u;
        gate = tq * 6u * 45u / 100u;
        sq_push(t, EV_MSG, 0x90u | sq_ch(l), n, vel);   /* (not sq_note_on: held_t stays the real note's) */
        if (sl)
            sq_mel_release(1, t, 1);                /* the old note ends right after: a slide */
        if (l == 1u)
            sq.held_slide[1] = 0;                   /* (the fill ends with its own note-off) */
        sq_push(sq_off_t(t, gate), EV_MOFF, 0x90u | sq_ch(l), n, 0);
        sq.mel_t[l] = (t >> 8) + MO_LAT;
        sq.mel_n[l]++;
        sq.m_end[l] = t + gate;
        dk_note(l, n, 0, t);
        sq.drive_n[l]++;
        sq.mflash |= (uint8_t)(1u << l);
    }
}

#include "tk_rec_seq.inc"

/* ---------------------------------------------------------------- the clock */
static void sq_start(uint32_t now_q8)
{
    uint32_t l;
    for (l = 0; l < TK_NL; l++)                     /* (REC: a key held through PLAY: its note ends here) */
        if (sq.rlive[l])
            sq_mel_release(l, now_q8, 0);
    if (sq.rlive[RL_NTS])
        sq_nts_release(now_q8);
    sq.tick = sq.ds = 0;
    sq.el_q8 = 0;
    sq.rz = 0;
    if (sq.resume) {                                /* a set goes on: its bar count and its clock */
        sq.ds = sq.res_ds;
        sq.tick = sq.res_ds * 6u;
        sq.el_q8 = sq.res_el;
        sq.rz = sq.res_rz;
        sq.resume = 0;
    }
    sq.cc1_cur = 255;
    for (l = 0; l < SQ_NMV; l++)
        sq.ntsmv_v[l] = 255;
    sq.ten = sq.ten_t = 0;
    sq.nts_c_free = sq.now_q8;
    sq.nts_cc = 255;                                /* the NTS-1 is told everything again */
    if (!sq.nts_h)
        sq_nts_track(&sq.pat, &sq.pat);
    memset(sq.nts_c, 255, sizeof sq.nts_c);
    sq.nts_bar2 = ~0u;
    sq.dk_c = sq.dk_n[0][0] = sq.dk_n[1][0] = 0;
    sq.gn.valid = 0;
    sq.gig_kick_off = 0;
    sq.gig_strip = 0;
    sq.r_ds = sq.ds - 1u;                           /* (none yet: the 16th before the first, for an early press) */
    sq.r_t0 = now_q8 + 256u * 64u - sq_tick_q8() * 6u;
    sq.r_tp = sq.r_t0 - sq_tick_q8() * 6u;
    for (l = 0; l < RC_NL; l++)
        sq.rlive[l] = 0, sq.r_until[l] = 0;
    sq.trip = sq.rec ? 0u : sq.k.trip;
    for (l = 0; l < TK_NL; l++)
        sq.ms[l] = 0;
    sq.next_q8 = now_q8 + 256u * 64u;
    for (l = 0; l < TK_NL; l++)
        sq.last_n[l] = 0, sq.m_end[l] = sq.next_q8;
    if (sq.k.clock == 1u)                           /* (CLOCK ONLY: no start or stop, the T-8's own sequencer stays
                                                     * still while its delay follows the tempo) */
        sq_push(sq.next_q8, EV_RT, 0xFAu, 0, 0);
    sq.playing = 1;
}
static void sq_stop(uint32_t now_q8)
{
    uint32_t i;
    for (i = 0; i < TK_NL; i++) {
        sq_mel_release(i, now_q8, 0);
        sq.held_slide[i] = 0;
    }
    sq_nts_release(now_q8);
    for (i = 0; i < RC_NL; i++)
        sq.rlive[i] = 0;
    for (i = 0; i < sq.nev; i++)                    /* pending hits go; note-offs stay */
        if (sq.ev[i].kind != EV_MOFF) {
            uint32_t j;
            for (j = i; j + 1u < sq.nev; j++)
                sq.ev[j] = sq.ev[j + 1u];
            sq.nev--;
            i--;
        }
    if (sq.k.clock == 1u)
        sq_push(now_q8, EV_RT, 0xFCu, 0, 0);
    sq.playing = 0;
}

/* SOUNDCHECK, one beat i of the script at t (q: a beat), 0 when it is over:
 *   beats 0-9    every DRM1 note in turn (as DRUM CHECK)
 *   beats 10-13  SYN B: root, octave, fifth, root
 *   beats 14-19  SYN A: root, third, fifth, octave, then root + fifth held two beats
 *   beats 20-35  everything: kick, off-beat open hat, clap on 2 and 4, the bass on the off-beat 8ths, SYN A's fifth
 *                held each bar (four bars) */
#define SQ_SC_BEATS 36u
static uint32_t sq_sc_note(uint32_t l, uint32_t deg, uint32_t oct)
{
    return 12u * (sq.k.l[l].oct + 1u + oct) + sq.k.root + TK_SCALES[sq.k.scale % TK_NSCALE][deg % 7u];
}
static void sq_sc_play(uint32_t l, uint32_t t, uint32_t n, uint32_t len)
{
    sq_push(t, EV_MSG, 0x90u | sq_ch(l), n, 100);
    sq_push(t + len, EV_MSG, 0x90u | sq_ch(l), n, 0);
    sq.mflash |= (uint8_t)(1u << l);
}
static int sq_sc_beat(uint32_t i, uint32_t t, uint32_t q)
{
    uint32_t ch = (sq.k.dch - 1u) & 15u;
    static const uint8_t BD[4] = {0, 0, 4, 0}, BO[4] = {0, 1, 0, 0};    /* SYN B: root, octave, fifth, root */
    static const uint8_t AD[4] = {0, 2, 4, 0}, AO[4] = {0, 0, 0, 1};    /* SYN A: root, third, fifth, octave */
    if (i >= SQ_SC_BEATS)
        return 0;
    if (i < 10u) {
        sq_push(t, EV_MSG, 0x90u | ch, TK_CHECK_NOTE[i], 110);
        sq_push(t + q / 4u, EV_MSG, 0x90u | ch, TK_CHECK_NOTE[i], 0);
        sq.flash |= 1u;
    } else if (i < 14u)
        sq_sc_play(1, t, sq_sc_note(1, BD[i - 10u], BO[i - 10u]), q * 3u / 4u);
    else if (i < 18u)
        sq_sc_play(0, t, sq_sc_note(0, AD[i - 14u], AO[i - 14u]), q * 3u / 4u);
    else if (i == 18u) {                            /* root + fifth: two notes on the Nyx in DUO, the root alone on 1 */
        sq_sc_play(0, t, sq_sc_note(0, 0, 0), q * 2u - q / 8u);
        if (sq.voices[0] >= 2u)
            sq_sc_play(0, t, sq_sc_note(0, 4, 0), q * 2u - q / 8u);
    } else if (i >= 20u) {
        uint32_t b = i - 20u;
        sq_push(t, EV_MSG, 0x90u | ch, TK_NOTE[V_KICK], 120);
        sq_push(t + q / 2u, EV_MSG, 0x90u | ch, TK_NOTE_OPEN[V_HH1], 90);
        if (b & 1u)
            sq_push(t, EV_MSG, 0x90u | ch, TK_NOTE[V_CLAP], 110);
        sq_sc_play(1, t + q / 2u, sq_sc_note(1, 0, 0), q / 3u);
        if (!(b & 3u))
            sq_sc_play(0, t, sq_sc_note(0, 4, 0), q * 4u - q / 8u);
        sq.flash |= 1u;
    }
    return 1;
}

/* NYX FILTER on each 16th: glide towards the target, 2 a step (a sweep over a few bars), at once on a drop; off:
 * back to 0 once, so the filter rests where its CUTOFF knob is */
static void sq_cc1_step(uint32_t t)
{
    uint32_t c = sq.cc1_cur, tg = sq.cc1_target > 127u ? 127u : sq.cc1_target;
    if (!sq.cc1_on) {
        if (c == 255u || c == 0u)
            return;
        c = 0;
    } else if (c == 255u || (sq.cc1_jump && sq.ds % 16u == 0u))
        c = tg, sq.cc1_jump = 0;                    /* (a drop opens on its downbeat) */
    else if (sq.cc1_jump)
        return;
    else if (c + 2u < tg)
        c += 2u;
    else if (c > tg + 2u)
        c -= 2u;
    else
        c = tg;
    if (c != sq.cc1_cur) {
        sq_push(t, EV_MSG, 0xB0u | sq_ch(0), 1u, c);
        sq.cc1_cur = (uint8_t)c;
    }
}
/* NTS-1 MOVES: the pulse is the anchor, the sound is what moves. On each 16th one controller at most creeps a step
 * towards its target and goes out in the middle of the 16th (away from the notes on it):
 *   CUTOFF (CC 43) follows SYN A's energy and breathes over 64 bars (CHORDWAVE 2 has a filter of its own before it, so
 *   it stays on the open side); SHAPE (CC 54, the WAVE knob) is left to your hand: the oscillator wanders by itself; the DELAY's feedback (CC 31) and mix (CC 33) and the REVERB's mix (CC 36) drift over 40, 56 and
 *   72 bars, so the three are never in the same place twice in a set. The delay's time stays yours (moving it bends the
 *   pitch). The mixes stay under half and the feedback under 85: it never runs away.
 * Per style: CUTOFF closed, open; then how wet the style is (%). DEPTH scales every excursion */
enum { MV_CUT, MV_DFB, MV_DMIX, MV_RMIX };
static const uint8_t SQ_MV_CC[SQ_NMV] = {43, 31, 33, 36};
static const uint8_t SQ_NTSMV[TK_NSTYLE][3] = {
    {58, 112, 100}, {64, 120, 70}, {50, 106, 130}, {56, 112, 80}, {66, 118, 60},
    {66, 118, 70}, {62, 120, 60}, {62, 116, 70}, {56, 108, 100}, {58, 110, 90}};
static uint32_t sq_tri(uint32_t x, uint32_t period)   /* 0 .. 256 .. 0 over period */
{
    x %= period;
    return (x < period / 2u ? x : period - x) * 512u / period;
}
/* lo .. hi at x/256, the excursion scaled by DEPTH around its middle */
static int32_t sq_mv_at(int32_t lo, int32_t hi, uint32_t x)
{
    static const uint8_t DEPTH[3] = {4, 2, 6};      /* quarters: MID, LOW, HIGH */
    int32_t mid = (lo + hi) / 2, off = (int32_t)x * (hi - lo) / 256 - (hi - lo) / 2;
    return mid + off * (int32_t)DEPTH[sq.ntsmv_depth % 3u] / 4;
}
static void sq_nts_moves(uint32_t t, uint32_t sixteenth)
{
    static const uint8_t TURN[8] = {MV_CUT, MV_DFB, MV_CUT, MV_DMIX, MV_CUT, MV_DFB, MV_CUT, MV_RMIX};
    uint32_t ch = sq_nts_on(), i, c, tg, step;
    const uint8_t *P = SQ_NTSMV[sq.pat.style % TK_NSTYLE];
    int32_t v, wet = P[2], ten = (int32_t)sq_ten();
    if (!ch || !sq.ntsmv_on)
        return;
    if (sq.ds & 1u)
        return;
    i = TURN[(sq.ds / 2u) % 8u];
    switch (i) {
    case MV_CUT:
        v = P[0] + (int32_t)(P[1] - P[0]) * sq.k.l[0].energy / 100 + sq_mv_at(-8, 8, sq_tri(sq.ds, 64u * 16u)) + ten / 5;
        break;
    case MV_DFB:
        v = sq_mv_at(25, 65, sq_tri(sq.ds, 40u * 16u)) * wet / 100 + ten / 5;
        v = v > 84 ? 84 : v;
        break;
    case MV_DMIX:
        v = sq_mv_at(12, 48, sq_tri(sq.ds + 9u * 16u, 56u * 16u)) * wet / 100;
        v = v > 60 ? 60 : v;
        break;
    default:
        v = sq_mv_at(12, 44, sq_tri(sq.ds + 23u * 16u, 72u * 16u)) * wet / 100 + ten / 8;
        v = v > 60 ? 60 : v;
        break;
    }
    tg = v < 0 ? 0u : v > 127 ? 127u : (uint32_t)v;
    c = sq.ntsmv_v[i];
    step = i >= MV_DFB ? 2u : 1u;                   /* (the effects get their turn less often) */
    c = c == 255u ? tg : c + step < tg ? c + step : c > tg + step ? c - step : tg;
    if (c != sq.ntsmv_v[i]) {
        sq_push(t + sixteenth / 2u, EV_MSG, 0xB0u | ((ch - 1u) & 15u), SQ_MV_CC[i], c);
        sq.ntsmv_v[i] = (uint8_t)c;
    }
}
/* the power-on sweep: 16 messages a block (the line carries about 18 bytes a block) */
#define SQ_PANIC_N (3u * 128u + 3u)                /* both synths, then the NTS-1 if NTS-1 CHORDS is on */
static void sq_panic_block(uint32_t t)
{
    uint32_t k;
    for (k = 0; k < 16u && sq.panic && sq.panic <= SQ_PANIC_N; k++) {
        uint32_t i = sq.panic - 1u;
        if (i < 256u)
            mo_msg(t, 0x90u | sq_ch(i >> 7), i & 127u, 0, 3);
        else if (i < 258u)
            mo_msg(t, 0xB0u | sq_ch(i - 256u), 123u, 0, 3);   /* All Notes Off (the T-8 takes it) */
        else if (!sq_nts_on()) {
            sq.panic = SQ_PANIC_N + 1u;             /* no NTS-1: done */
            break;
        } else if (i < 386u)
            mo_msg(t, 0x90u | ((sq.nts_ch - 1u) & 15u), i - 258u, 0, 3);
        else
            mo_msg(t, 0xB0u | ((sq.nts_ch - 1u) & 15u), 123u, 0, 3);
        sq.panic++;
    }
    if (sq.panic > SQ_PANIC_N && mo.w - mo.r <= 8u)
        sq.panic = 0;                               /* sent, and nearly out of the jack: the music may start */
}

/* one audio block: [s0, s0 + n) samples. Ticks that fall in it make their events, then every event due before the
 * block's end goes to tk_mout.c in time order (it draws them MO_LAT later) */
static void sq_block(uint32_t s0, uint32_t n)
{
    uint32_t end = (s0 + n) << 8;
    sq.now_q8 = end;
    if (sq.panic) {
        sq_panic_block(s0 << 8);
        return;                                     /* (a start waits for the sweep to go out) */
    }
    if (!sq.playing && !sq.cc1_on && sq.cc1_cur != 255u && sq.cc1_cur) {
        sq_push(s0 << 8, EV_MSG, 0xB0u | sq_ch(0), 1u, 0);   /* NYX FILTER switched off while stopped */
        sq.cc1_cur = 0;
    }
    if (sq.req_start) {
        sq.req_start = 0;
        sq_start(s0 << 8);
    }
    if (sq.req_stop) {
        sq.req_stop = 0;
        if (sq.playing)
            sq_stop(s0 << 8);
    }
    if (sq.slearn && !sq.playing) {                 /* SYNTH LEARN: that synth's root each beat, half a beat long */
        uint32_t q = sq_tick_q8() * SQ_TPQ, l = (sq.slearn - 1u) & 1u, n = 12u * (sq.k.l[l].oct + 1u) + sq.k.root;
        uint32_t ch = sq_ch(l);
        if (sq.slearn == 3u) {                      /* the NTS-1: a minor 7th chord (CHORDWAVE) on its channel */
            int32_t nn = (int32_t)(12u * (sq.k.l[0].oct + 1u) + sq.k.root) + 12 * (int32_t)sq.nts_oct;
            while (nn < 12)
                nn += 12;
            while (nn > 115)
                nn -= 12;
            n = (uint32_t)nn, ch = (sq.nts_ch - 1u) & 15u, l = 0;
        }
        if ((int32_t)(sq.test_q8 - (s0 << 8)) < 0 || (int32_t)(sq.test_q8 - end) > (int32_t)(q * 2u))
            sq.test_q8 = s0 << 8;
        while ((int32_t)(sq.test_q8 - end) < 0) {
            if (sq.slearn == 3u)
                sq_nts_code(sq.test_q8, 0, CW_MIN7);
            sq_push(sq.test_q8, EV_MSG, 0x90u | ch, n, 100);
            sq_push(sq.test_q8 + q / 2u, EV_MSG, 0x90u | ch, n, 0);
            sq.mflash |= (uint8_t)(1u << l);
            sq.test_q8 += q;
        }
    } else if (sq.learn && !sq.playing) {           /* DRM1 LEARN: one voice's note each beat, nothing else: the DRM1
                                                     * takes the first note (and its channel) for the voice whose TRIG
                                                     * was pressed in learn mode, then plays it, so you hear it worked.
                                                     * The hats get the closed note; the DRM1 puts open two above. */
        uint32_t q = sq_tick_q8() * SQ_TPQ, v = (sq.learn - 1u) % TK_NV;
        if ((int32_t)(sq.test_q8 - (s0 << 8)) < 0 || (int32_t)(sq.test_q8 - end) > (int32_t)(q * 2u))
            sq.test_q8 = s0 << 8;
        while ((int32_t)(sq.test_q8 - end) < 0) {
            uint32_t ch = (sq.k.dch - 1u) & 15u;
            sq_push(sq.test_q8, EV_MSG, 0x90u | ch, TK_NOTE[v], 110);
            sq_push(sq.test_q8 + q / 4u, EV_MSG, 0x90u | ch, TK_NOTE[v], 0);
            sq.flash |= 1u;
            sq.test_q8 += q;
        }
    } else if (sq.test && !sq.playing) {            /* CABLE TEST: the same message every beat, to tune the jack */
        uint32_t q = sq_tick_q8() * SQ_TPQ;
        if ((int32_t)(sq.test_q8 - (s0 << 8)) < 0 || (int32_t)(sq.test_q8 - end) > (int32_t)(q * 2u))
            sq.test_q8 = s0 << 8;
        while ((int32_t)(sq.test_q8 - end) < 0) {
            uint32_t ch = (sq.k.dch - 1u) & 15u, l;
            if (sq.test == 3u) {                    /* SOUNDCHECK: the script, a beat at a time, then it stops */
                if (!sq_sc_beat(sq.test_i, sq.test_q8, q)) {
                    sq.test = 0;
                    sq.sc_done = 1;
                    break;
                }
                sq.test_i++;
                sq.test_q8 += q;
                continue;
            }
            if (sq.test == 2u) {                    /* DRUM CHECK: kick, drum 1 ... clap, the open hats too */
                uint32_t i = sq.test_i = (uint8_t)((sq.test_i + 1u) % 10u);
                sq_push(sq.test_q8, EV_MSG, 0x90u | ch, TK_CHECK_NOTE[i], 110);
                sq_push(sq.test_q8 + q / 4u, EV_MSG, 0x90u | ch, TK_CHECK_NOTE[i], 0);
                sq.flash |= 1u;
                sq.test_q8 += q;
                continue;
            }
            sq_push(sq.test_q8, EV_MSG, 0x90u | ch, TK_NOTE[V_KICK], 127);
            for (l = 0; l < TK_NL; l++) {
                uint32_t mc = sq_ch(l), n = 12u * (sq.k.l[l].oct + 1u) + sq.k.root;
                sq_push(sq.test_q8, EV_MSG, 0x90u | mc, n, 100);
                sq_push(sq.test_q8 + q / 4u, EV_MSG, 0x90u | mc, n, 0);
            }
            sq.flash |= 1u;
            sq.test_q8 += q;
        }
    }
    {   /* the tuner's note while stopped: held as long as it is asked for, one lane */
        uint32_t want = sq.playing ? 0u : sq.tune_req, l = sq.tune_lane & 1u;
        if (sq.tune_on != want || (want && sq.tune_on_lane != l)) {
            if (sq.tune_on) {
                sq_push(s0 << 8, EV_MOFF, 0x90u | sq.held_ch[sq.tune_on_lane], sq.tune_on, 0);
                sq.held[sq.tune_on_lane][0] = 0;
            }
            sq.tune_on_lane = (uint8_t)l;
            if (want) {
                sq_note_on(l, s0 << 8, want, 100);
                sq.held[l][0] = (uint8_t)want;
            }
            sq.tune_on = (uint8_t)want;
        }
    }
    while (sq.playing && (int32_t)(sq.next_q8 - end) < 0) {
        uint32_t t = sq.next_q8, tq = sq_tick_q8(), l, ds16 = sq.ds, t16 = t, is16 = sq.tick % 6u == 0u;
        if (sq.k.clock)
            sq_push(t, EV_RT, 0xF8u, 0, 0);
        if (is16) {                                 /* a 16th: drums */
            uint32_t sw = sq.k.swing < 50u ? TK_STYLE_SWING[sq.pat.style % TK_NSTYLE] : sq.k.swing > 75u ? 75u : sq.k.swing;
            uint32_t td;
            sq.sw_pct = (uint8_t)(sw - 50u);
            sq.sw_q8 = tq * 6u * (sw - 50u) / 50u;
            td = (sq.ds & 1u) ? t + sq.sw_q8 : t;   /* (the drums keep their swing under the synths' TRIPLETS) */
            if (sq.ds % 16u == 0u && sq.gn.valid) {   /* GIG: this bar's plan */
                if (sq.gn.stop) {
                    sq.gn.valid = 0;
                    sq.fill = 0;
                    sq_stop(t);
                    break;
                }
                if (sq.gn.set_d)
                    sq.k.denergy = sq.gn.denergy;
                if (sq.gn.set_a)
                    sq.k.l[0].energy = sq.gn.aen;
                if (sq.gn.set_b)
                    sq.k.l[1].energy = sq.gn.ben;
                if (sq.gn.set_bpm)
                    sq.k.bpm = sq.gn.bpm, tq = sq_tick_q8();
                sq.gig_kick_off = sq.gn.kick_off;
                if ((sq.gn.strip & SQ_STRIP_BASS) && !(sq.gig_strip & SQ_STRIP_BASS) && sq.held[1][0])
                    sq_mel_release(1, t, 0);        /* the bass stripped: its note ends on the one */
                sq.gig_strip = sq.gn.strip;
                sq.gn.valid = 0;
            }
            if (sq.ds % 16u == 0u && sq.bkill == 2u)
                sq.bkill = 0;                       /* BASS KILL let go: back on the one */
            if (sq.ds % 16u == 0u && sq.next_ready == 2u) {
                sq_nts_track(&sq.pat, &sq.next);
                sq.pat = sq.next;                   /* a pattern recalled / a style: on the bar */
                if (sq.rec)
                    sq.rx = sq.rxn, sq.rz = sq.ds;  /* (REC: its long lines from their first step) */
                sq.next_ready = 0;
            }
            if (sq.next_ready == 1u) {
                sq_nts_track(&sq.pat, &sq.next);
                sq.pat = sq.next;                   /* a dice: at once */
                if (sq.rec)
                    sq.rx = sq.rxn;
                sq.next_ready = 0;
            }
            if (sq.ds % 16u == 0u)
                for (l = 0; l < TK_NL; l++) {       /* (times wrap every 6 min: a synth silent for long keeps up) */
                    if ((int32_t)(t - sq.m_end[l]) > 0)
                        sq.m_end[l] = t;
                    if ((int32_t)(t - sq.held_t[l]) > (int32_t)(MO_FS * 60u * 256u))
                        sq.held_t[l] = t - MO_FS * 60u * 256u;
                }
            if (sq.ds % 16u == 0u)
                sq_auto_lengths();                  /* (the pattern may have changed: dice, recall, EVOLVE) */
            if (sq.k.evolve && !sq.rec && sq.ds && sq.ds % 128u == 0u)
                sq.evolve_req = 1;                  /* every 8 bars */
            {   /* TENSION: a 16th's worth towards where the knob asks */
                uint32_t want = (uint32_t)sq.ten_t << 8, now = sq.ten;
                sq.ten = now + 100u < want ? now + 100u : now > want + 200u ? now - 200u : want;
            }
            if (sq.rec) {                           /* REC: what a key press is measured against */
                sq.r_tp = sq.r_t0;
                sq.r_t0 = td;
                sq.r_ds = sq.ds;
            }
            sq_drum_step(td, tq * 6u);
            t16 = td;
            sq_cc1_step(t);
            sq_nts_moves(td, tq * 6u);
            sq.ds++;
        }
        if (sq.tick % SQ_TPQ == 0u && !sq.rec && sq.trip != sq.k.trip) {
            sq.trip = sq.k.trip;                    /* TRIPLETS switch on a beat */
        }
        sq_echo_tick(t + sq_swing_at(sq.tick), tq);
        if (sq.rec && is16) {                       /* REC: every synth on 16ths, from where the pattern began */
            uint32_t ts = t + sq_swing_at(sq.tick);
            for (l = 0; l < TK_NL; l++) {
                sq.ms[l] = sq.tick / 6u - sq.rz;
                sq_mel_step(l, ts, tq * 6u);
            }
            rc_nts_step(ts, tq * 6u);
        }
        for (l = 0; l < TK_NL && !sq.rec; l++) {
            uint32_t di = sq.k.l[l].div % TK_NDIV, div = sq.trip ? TK_DIVS_T[di] : TK_DIVS[di];
            if (sq.tick % div == 0u) {              /* each melody on its own division. Its step is worked out from
                                                     * the bar count, so its one stays on the bar's one whatever
                                                     * SELECT, TRIPLETS or a set going on again does (every division
                                                     * fits a whole number of times in a bar) */
                sq.ms[l] = sq.tick / div;
                sq_mel_step(l, t + sq_swing_at(sq.tick), tq * div);
            }
        }
        if (is16) {
            sq_drive_fill(ds16, t16, tq);
            if (sq.nts_kq)
                sq_nts_kick(sq.nts_kt);
            sq.nts_kq = 0;
            sq_nts_feed(t16 + tq * 2u);
        }
        sq.tick++;
        sq.el_q8 += tq;
        sq.next_q8 += tq;
    }
    while (sq.nev && (int32_t)(sq.ev[0].t - end) < 0) {
        uint32_t j;
        sq_send(&sq.ev[0]);
        if (sq.ev[0].kind == EV_MOFF)               /* that note is no longer sounding */
            for (j = 0; j < 2u * TK_NL; j++)
                if (sq.held[j >> 1][j & 1u] == sq.ev[0].d1 && sq.held_ch[j >> 1] == (sq.ev[0].st & 15u) &&
                    (int32_t)(sq.ev[0].t - sq.held_t[j >> 1]) > 0)
                    sq.held[j >> 1][j & 1u] = 0;
        if (sq.rec && sq.ev[0].kind == EV_MOFF && sq.ev[0].d1 == sq.nts_held && sq.nts_held &&
            (sq.ev[0].st & 15u) == ((sq.nts_ch - 1u) & 15u) && (int32_t)(sq.ev[0].t - sq.nts_t) > 0)
            sq.nts_held = 0;
        for (j = 0; j + 1u < sq.nev; j++)
            sq.ev[j] = sq.ev[j + 1u];
        sq.nev--;
    }
}
