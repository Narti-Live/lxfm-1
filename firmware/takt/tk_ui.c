/* SPDX-License-Identifier: GPL-3.0-only
 * TAKT: 2026 */
/* The panel. What every control does:
 *   PLAY start / stop          SEQ triplets on / off for both synths (hold SEQ + tap PLAY: tap tempo)           HOME undo            SAVE save the settings (tap, stopped)
 *   OCT-  new drums            OCT+ new melody (the synth in focus)         FX (hold) fill       EDIT vary
 *   ARP  focus: SYN A (Nyx) / SYN B (T-8 bass): K3 K4 SELECT ALGORITHM ENV OCT+ SCL and the tuner follow it
 *   SCL  mute the synth in focus / hold + any key: root       ENV gate SHORT MID LONG LEGATO
 *   LFO  evolve (a variation every 8 bars)       GLO settings (scales, root, channels, octaves, the jack)
 *   REC  the tuner: the synth's audio into MIDI IN; while stopped it holds the root for it
 *   white keys 1-8   new pattern for that drum (KICK D1 D2 MULTI SNARE HAT1 HAT2 CLAP)
 *   white keys 9-16  mute that drum
 *   black keys 1-10  style, chill to hard: TRIP HOP DUB DEEP MINIMAL HOUSE ELECTRO BREAKS HYPNO PEAK GROOVE
 *   black key 11     HIGH ENERGY on/off: the whole pattern, hats on every 16th, the bass rolling on 16ths
 *   SEQ held + K2    TENSION: builds (16 bars) or lets go (8 bars) by itself
 *   K1 drum energy   K2 drum probability   K3 melody energy   K4 melody probability
 *   SELECT melody division   ALGORITHM melody length   PRESETS tempo 80-160
 * The platform (takt.c on the FM-1, web/takt_sim.c in the browser) gives plat_* below. */

/* matrix ids (Felucca panel.c's defaults) */
enum { MB_OCTDN = 0, MB_OCTUP = 1, MB_FX = 2, MB_SCL = 3, MB_ENV = 4, MB_LFO = 5, MB_EDIT = 6, MB_GLO = 7, MB_HOME = 8,
       MB_SAVE = 9, MB_ARP = 10, MB_SEQ = 11, MB_PLAY = 12, MB_REC = 13 };
enum { ME_SELECT = 0, ME_ALGO = 1, ME_K1 = 2, ME_K2 = 3, ME_K3 = 4, ME_K4 = 5, ME_PRESET = 6 };
static const uint8_t WHITE[16] = {0, 2, 4, 6, 7, 9, 11, 12, 14, 16, 18, 19, 21, 23, 24, 26};
static const uint8_t BLACK[11] = {1, 3, 5, 8, 10, 13, 15, 17, 20, 22, 25};
#define KEY_NOTE0 5u                                /* key 0 is F */

static uint32_t plat_btn_edges(uint32_t *released);
static uint32_t plat_btn_down(void);
static uint32_t plat_note_edges(void);
static int32_t plat_enc(uint32_t e);
static void plat_led(uint32_t id, int on);
static uint32_t plat_ms(void);
static uint32_t plat_lock(void);
static void plat_unlock(uint32_t f);
static int plat_playing_save_ok(void);
static void plat_tune_view(uint32_t lane, uint32_t *note, uint32_t *seq, uint32_t *t_on);   /* the lane as it sounds now */
static void plat_flash_sync(void);                  /* returns just after an audio block: a page write has the most room */
#ifndef TK_NOINIT
#define TK_NOINIT                                   /* (the firmware keeps the rescue copy where a reset leaves it) */
#endif

/* the settings MO_ and TEST live here (GLO) */
typedef struct {
    uint8_t out_usb_only, pol, level, test, edge_p3;   /* edge -3..+6 stored +3 */
    uint8_t a4;                                     /* the tuner's A4: 400 + a4 Hz (430 .. 450) */
} tk_out_t;

#include "tk_gig.inc"

typedef struct {
    tk_pat_t cur;                                   /* the latest pattern (what the next one is made from) */
    tk_pat_t undo[TK_UNDO];
    uint32_t nundo;
    tk_out_t out;
    tk_gig_t gig;                                   /* GIG MODE's rules (GLO) */
    uint32_t seed;
    uint8_t page;                                   /* 0 main, 1 GLO, 3 tuner, 4 a set to resume */
    uint8_t focus;                                  /* the melody lane the knobs act on */
    uint8_t glo_row, glo_top;                       /* GLO: the row chosen, the first line shown */
    uint8_t gfilled;                                /* GIG: the fill is ours (it ends with the bar) */
    uint8_t scl_down, scl_used, save_down, save_used, seq_down, seq_used;
    char toast[24];
    uint32_t toast_ms;
    const char *thint;                              /* a small third line under the toast's value, or 0 */
    uint8_t tsplit;                                 /* the toast's title length (the rest is its value) */
    int8_t tbar;                                    /* a knob's place 0-100 for the pop-up's bar, or -1 */
    uint32_t tap_ms[4];
    uint32_t ntap;
    uint8_t dirty;
    uint8_t flashed;                                /* the drums lit by the last steps (LEDs) */
    uint32_t flash_ms;
    /* SYNTH MOVES and the GIG safety (saved in the flags byte) */
    uint8_t nyxf;                                   /* NYX FILTER: CC 1 moves the Nyx's filter (MOD -> CUT) */
    uint8_t ntsmv;                                  /* NTS-1 MOVES: its SHAPE, CUTOFF, DELAY and REVERB drift slowly */
    uint8_t slowev;                                 /* SLOW EVOLVE: one small detail every 16 bars, and back */
    uint8_t acid;                                   /* ACID MOVES: in a GIG, SYN B's accents and slides follow the set */
    uint8_t hstop;                                  /* HOLD TO STOP: 0 in a GIG, 1 always, 2 off */
    uint8_t sguard;                                 /* STYLE KEYS: 0 twice in a GIG, 1 once */
    uint8_t stop_arm, style_arm, cue_state;         /* PLAY held to stop; a style key waiting for its second press */
    uint32_t stop_t0, style_t0;
} ui_t;
static ui_t ui TK_BIG;
static const uint16_t TK_SCREEN_INK[3] = {RGB(236, 236, 228), RGB(255, 176, 40), RGB(230, 30, 40)};
static const char *const TK_SCREEN_NAME[3] = {"WHITE", "AMBER", "RED"};
static uint32_t ui_npat;                            /* patterns made since power-on: the header's PTN number */

static void ui_say(const char *a, const char *b)
{
    uint32_t i = 0, j = 0;
    while (a && a[j] && i < sizeof ui.toast - 1u)
        ui.toast[i++] = a[j++];
    ui.tsplit = (uint8_t)(b && b[0] ? i : 0u);
    ui.tbar = -1;
    ui.thint = 0;
    j = 0;
    while (b && b[j] && i < sizeof ui.toast - 1u)
        ui.toast[i++] = b[j++];
    ui.toast[i] = 0;
    ui.toast_ms = plat_ms();
    ui.dirty = 1;
}

/* ------------------------------------------------------------------ patterns */
static void ui_push_undo(void)
{
    ui.undo[ui.nundo % TK_UNDO] = ui.cur;
    ui.nundo++;
}
/* hand ui.cur to the sequencer: at once (1) or on the next bar (2) */
static void ui_commit(uint32_t when)
{
    uint32_t f = plat_lock();
    sq.next = ui.cur;
    sq.next_ready = (uint8_t)when;
    plat_unlock(f);
    if (!sq.playing) {                              /* stopped: it is the pattern now */
        f = plat_lock();
        sq_nts_track(&sq.pat, &ui.cur);
        sq.pat = ui.cur;
        sq.next_ready = 0;
        plat_unlock(f);
    }
    ui.dirty = 1;
}
static uint32_t ui_newseed(void) { return ui.seed = ui.seed * 1664525u + 1013904223u + plat_ms(); }

/* TRIP: a pattern is as long as it needs (two or four bars, tk_gen_trip.inc), so its loop sets the drum steps and
 * both synths' lengths when it is made (ALGORITHM and GLO can still change them). Leaving TRIP puts back the
 * lengths that were set before it. */
static struct { uint8_t ok, dlen, mlen[TK_NL]; } ui_pre_trip;
static void ui_trip_lengths(void)
{
    uint32_t L = ui.cur.d[V_KICK].len == 32u ? 32u : 64u;
    uint32_t l;
    if (ui.cur.style != ST_TRIP)
        return;
    if (sq.k.dlen != TK_DLEN_AUTO)                  /* (AUTO already plays the pattern's own loop) */
        sq.k.dlen = 3;                              /* 64: every track's own loop plays whole */
    for (l = 0; l < TK_NL; l++)
        if (sq.k.l[l].len != TK_MLEN_AUTO)
            sq.k.l[l].len = (uint8_t)(L == 32u ? 9u : 10u);   /* TK_MLENS: 32 / 64 */
}
/* The tempo is the player's alone (master BPM): no style changes it. The style's pop-up only suggests one. */
static void ui_trip_enter_leave(uint32_t from, uint32_t to)
{
    if (to == ST_TRIP && from != ST_TRIP) {
        ui_pre_trip.ok = 1;
        ui_pre_trip.dlen = sq.k.dlen;
        ui_pre_trip.mlen[0] = sq.k.l[0].len, ui_pre_trip.mlen[1] = sq.k.l[1].len;
    } else if (from == ST_TRIP && to != ST_TRIP && ui_pre_trip.ok) {
        sq.k.dlen = ui_pre_trip.dlen;
        sq.k.l[0].len = ui_pre_trip.mlen[0], sq.k.l[1].len = ui_pre_trip.mlen[1];
        ui_pre_trip.ok = 0;
    }
}

static void ui_dice_voice(uint32_t v)
{
    ui_push_undo();
    tk_gen_voice(&ui.cur, v, ui_newseed());
    if ((ui.cur.style == ST_ELECTRO || ui.cur.style == ST_BREAKS) && (v == V_KICK || v == V_SNARE))
        tk_gen_melody(&ui.cur, 1, ui_newseed());   /* the bass is locked to the kick in these */
    ui_commit(1);
    ui_say("NEW ", TK_VOICE_NAME[v]);
}
static void ui_dice_drums(void)
{
    ui_push_undo();
    tk_gen_drums(&ui.cur, ui_newseed());
    if (ui.cur.style == ST_ELECTRO || ui.cur.style == ST_BREAKS)
        tk_gen_melody(&ui.cur, 1, ui_newseed());
    ui_commit(1);
    ui_npat++;
    gr.drums_ms = gig_now_ms();                     /* GIG: your new drums restart its count */
    ui_trip_lengths();
    if (ui.cur.style == ST_TRIP)
        ui_say(TR_FLAVOUR[tr_flav % TF_N], 0);      /* TRIP: which way this pattern leans */
    else if (ui.cur.style == ST_HOUSE && tk_groove_last < 0)
        ui_say(HS_FLAVOUR[hs_flav_of(&ui.cur)], 0);   /* HOUSE: which way this pattern leans */
    else if (ui.cur.style == ST_DEEP && tk_groove_last < 0)
        ui_say(DP_FLAVOUR[dp_flav % DF_N], 0);      /* DEEP: which way this pattern leans */
    else if (tk_groove_last >= 0)
        ui_say("GRID ", TK_GROOVE[tk_groove_last].name);   /* a transcribed groove: say which */
    else
        ui_say("NEW DRUMS", 0);
}
static void ui_dice_melody(void)
{
    ui_push_undo();
    tk_gen_melody(&ui.cur, ui.focus, ui_newseed());
    if ((ui.cur.style == ST_TRIP || ui.cur.style == ST_HOUSE) && ui.focus == 0u)
        tk_gen_melody(&ui.cur, 1, ui_newseed());   /* TRIP, HOUSE: a new progression, so the bass follows it */
    ui_commit(1);
    gr.synth_ms = gig_now_ms();
    if (!ui.focus && tk_cell_of(&ui.cur))
        ui_say("CELL: ", TK_CELL_NAME[(ui.cur.var >> 4) - 1u]);   /* techno: the few pitches both lines play */
    else
        ui_say("NEW ", ui.focus ? "SYN B LINE" : "SYN A LINE");
}
static void ui_style(uint32_t st)
{
    ui_push_undo();
    ui_trip_enter_leave(ui.cur.style, st);
    ui.cur.style = (uint8_t)st;
    tk_gen_drums(&ui.cur, ui_newseed());
    tk_gen_melody(&ui.cur, 0, ui_newseed());
    tk_gen_melody(&ui.cur, 1, ui_newseed());
    ui_trip_lengths();
    ui_commit(2);
    ui_npat++;
    gr.drums_ms = gr.synth_ms = gig_now_ms();
    ui_say(TK_STYLE_NAME[st], TK_STYLE_BPM[st]);
    ui.thint = "SUGGESTED BPM";                 /* a hint: the tempo stays where it is */
}
static void ui_vary(void)
{
    ui_push_undo();
    tk_vary(&ui.cur, ui_newseed(), 3);
    ui_commit(1);
    ui_say("VARY", 0);
}
static void ui_undo(void)
{
    if (!ui.nundo) {
        ui_say("NOTHING TO UNDO", 0);
        return;
    }
    ui.nundo--;
    ui.cur = ui.undo[ui.nundo % TK_UNDO];
    ui_commit(1);
    ui_say("UNDO", 0);
}
/* ------------------------------------------------------------------ output settings -> tk_mout.c */
static void ui_apply_out(void)
{
    mo.usb = 1;
    mo.phones = (uint8_t)!ui.out.out_usb_only;
    mo.pol = ui.out.pol;
    mo_level(ui.out.level);
    mo_trim((int32_t)ui.out.edge_p3 - 3);
    sq.test = ui.out.test;
    if (ui.out.a4 < 30u || ui.out.a4 > 50u)
        ui.out.a4 = 40;
    tt_a4 = 400u + ui.out.a4;
}

/* ------------------------------------------------------------------ save / load */
typedef struct {
    uint32_t magic, ver;
    tk_knobs_t k;
    tk_out_t out;
    uint8_t syn;                                    /* (was the slots' flag, always saved 0) the flags byte, see
                                                     * ui_syn_flags; 0 = every default */
    tk_pat_t cur;
    tk_gig_t gig;                                   /* (version 7) */
    uint8_t x[4];                                   /* (version 8) x[0] T-8 SIDECHAIN's channel (0 off); x[1] the second
                                                     * flags byte (ui_syn_flags2); the rest 0 */
} tk_save0_t;                                       /* object 0 */
static union {
    tk_save0_t s0;
    tk_pat_t p;
} ui_sv TK_BIG;
#define TK_SAVE_MAGIC 0x54414B54u
/* the saved flags byte (0 = every default): bit 0 SYN A one note, 1 SYN B two notes, 2 NYX FILTER, 3 ACID MOVES,
 * 4-5 HOLD TO STOP (0 in a GIG, 1 always, 2 off), 6 STYLE KEYS once, 7 NTS-1 MOVES off */
static void ui_syn_flags(uint8_t f)
{
    sq.voices[0] = (f & 1u) ? 1u : 2u;
    sq.voices[1] = (f & 2u) ? 2u : 1u;
    ui.nyxf = (uint8_t)((f >> 2) & 1u);
    ui.acid = (uint8_t)((f >> 3) & 1u);
    ui.hstop = (uint8_t)((f >> 4) & 3u) > 2u ? 0u : (uint8_t)((f >> 4) & 3u);
    ui.sguard = (uint8_t)((f >> 6) & 1u);
    ui.ntsmv = (uint8_t)!((f >> 7) & 1u);
}
static uint8_t ui_flags(void)
{
    return (uint8_t)((sq.voices[0] < 2u ? 1u : 0u) | (sq.voices[1] >= 2u ? 2u : 0u) | (ui.nyxf ? 4u : 0u) |
                     (ui.acid ? 8u : 0u) | ((ui.hstop & 3u) << 4) | (ui.sguard ? 64u : 0u) | (ui.ntsmv ? 0u : 128u));
}
/* the second flags byte (0 = every default): bits 0-1 NTS-1 MOVES' depth (0 MID, 1 LOW, 2 HIGH), 2 SLOW EVOLVE off,
 * 3 NTS-1 ALONE, 4-7 NTS-1 SOUND (0 AUTO) */
static void ui_syn_flags2(uint8_t f)
{
    sq.ntsmv_depth = (uint8_t)((f & 3u) > 2u ? 0u : f & 3u);
    ui.slowev = (uint8_t)!((f >> 2) & 1u);
    sq.nts_alone = (uint8_t)((f >> 3) & 1u);
    sq.nts_snd = (uint8_t)((f >> 4) > TK_NSND ? 0u : f >> 4);
}
static uint8_t ui_flags2(void) { return (uint8_t)((sq.ntsmv_depth & 3u) | (ui.slowev ? 0u : 4u) | (sq.nts_alone ? 8u : 0u) | (uint32_t)sq.nts_snd << 4); }
static uint8_t ui_mode0;                            /* the mode the power-on page starts at: the one SAVE was pressed in */
static void ui_save_stash(tk_knobs_t *k);
static int ui_save(void)
{
    tk_save0_t *s0 = &ui_sv.s0;
    s0->magic = TK_SAVE_MAGIC;
    s0->ver = 8;
    s0->k = sq.k;
    ui_save_stash(&s0->k);                          /* (in REC: GEN's own knobs) */
    s0->out = ui.out;
    s0->syn = ui_flags();
    s0->cur = ui.cur;
    s0->gig = ui.gig;
    s0->gig.on = 0;                                 /* GIG MODE is switched on for the night, not saved on */
    s0->x[0] = sq.sc_ch, s0->x[1] = ui_flags2(), s0->x[2] = sq.rec, s0->x[3] = sq.nts_sc;   /* (x[2]: the mode chosen first) */
    return ts_save(0, s0, sizeof *s0);
}
static int ui_load(void)
{
    tk_save0_t *s0 = &ui_sv.s0;
    int n = ts_load(0, s0, sizeof *s0);
    if (n >= 8 && s0->magic == TK_SAVE_MAGIC && s0->ver == 5u) {
        /* version 5 (no TUNER A4): the same, one byte shorter after the output settings */
        static tk_pat_t cur5;
        const uint8_t *r = (const uint8_t *)s0;
        uint32_t o = (uint32_t)((const uint8_t *)&s0->out - r);
        tk_out_t out;
        memcpy(&out, r + o, 5);
        out.a4 = 40;
        sq.k = s0->k;
        memcpy(&cur5, r + o + 6u, sizeof cur5);
        ui.out = out;
        ui.cur = cur5;
    } else if (n == (int)(sizeof *s0 - sizeof s0->gig) && s0->magic == TK_SAVE_MAGIC && s0->ver == 6u) {
        sq.k = s0->k;                               /* version 6: no GIG rules yet (the defaults stay) */
        ui.out = s0->out;
        ui.cur = s0->cur;
        ui_syn_flags(s0->syn);
    } else if (s0->magic != TK_SAVE_MAGIC || !((n == (int)sizeof *s0 && s0->ver == 8u) ||
                                                 (n == (int)(sizeof *s0 - sizeof s0->x) && s0->ver == 7u)))
        return -1;
    else {
        sq.sc_ch = (uint8_t)(s0->ver >= 8u && s0->x[0] <= 16u ? s0->x[0] : 0u);   /* (version 7: off) */
        sq.k = s0->k;
        ui.out = s0->out;
        ui.cur = s0->cur;
        ui.gig = s0->gig;
        ui.gig.on = 0;
        ui_syn_flags(s0->syn);
        ui_syn_flags2(s0->ver >= 8u ? s0->x[1] : 0u);
        ui_mode0 = s0->ver >= 8u && s0->x[2] == 1u;
        sq.nts_sc = s0->ver >= 8u ? s0->x[3] & 3u : 0u;
        if (ui.gig.len5 < 6u || ui.gig.len5 > 72u || ui.gig.bpm0 < 80u || ui.gig.bpm1 < 80u)
        {
            uint8_t scr = (uint8_t)(s0->gig.screen % 3u);
            gig_default(&ui.gig);
            ui.gig.screen = scr;
        }
    }
    ui.out.test = 0;                                /* the tests never start by themselves */
    if (ui.cur.style >= TK_NSTYLE)
        ui.cur.style = ST_HYPNO;
    return 0;
}

/* set time (Q8 samples) as "1:23:45" */
static void ui_clock_txt(char *b, uint64_t el_q8)
{
    uint32_t t = (uint32_t)(el_q8 / 256u / MO_FS), m = (t / 60u) % 60u, sec = t % 60u;
    fmt_int(b, (int32_t)(t / 3600u));
    b += str_len(b);
    *b++ = ':', *b++ = (char)('0' + m / 10u), *b++ = (char)('0' + m % 10u);
    *b++ = ':', *b++ = (char)('0' + sec / 10u), *b++ = (char)('0' + sec % 10u), *b = 0;
}

/* ------------------------------------------------------------------ recovery
 * A set must survive a crash and a power cut.
 * CRASH (the FM-1 restarts, the power stays): every bar the main loop copies what plays (the pattern, the knobs, the
 * GIG rules and where the set is) into RAM a reset leaves alone. The restart finds it and plays on from the next bar,
 * a second or two later, by itself. If it crashes again within a minute of that, it does not go round in circles:
 * it asks (PLAY goes on).
 * POWER CUT (RAM lost): once a minute a 128-byte record goes into flash, written just after an audio block so the
 * page write (up to 3 ms with interrupts off) never starves the jack. At power-on the newest record of a set that
 * did not stop asks: PLAY goes on from that minute, same style, tempo, key, knobs and GIG rules, a new pattern; HOME
 * starts fresh. The log's 8 sectors (the old pattern slots) are erased while stopped and idle: an erase stops the
 * audio for ~50 ms, so never while playing. A 4-hour log; a longer set keeps its last record.
 * And at every power-on: note-offs for every note on both synths' channels and All Notes Off (sq.panic), so nothing
 * hangs on from before. */
#include "tk_line.inc"
typedef struct {
    uint8_t on, slot, dirty, syn, gstyle, lock, chord, rmute;
    int8_t kshift[RC_NL];
    uint8_t rsv;
    uint8_t stash[8];                               /* GEN's knobs (rc_stash_t) */
    uint32_t rz;                                    /* the drum step the pattern began on */
    rc_pat_t p;
} rc_rescue_t;
static void rc_rescue_put(rc_rescue_t *r);          /* tk_rec_mode.inc */
static void rc_rescue_get(const rc_rescue_t *r);
static uint32_t rc_log_byte(void);
static void rc_log_resume(uint32_t b, const tk_knobs_t *k);
static void rc_choice_at(uint32_t rec);
static uint8_t ui_ask;                              /* 1: power-on asks GEN or REC (page 5) */
#define TK_RESCUE_MAGIC 0x52534355u                 /* "UCSR" */
typedef struct {
    uint32_t magic, ver, crc;                       /* crc: everything after it */
    uint32_t armed;                                 /* a set was playing */
    uint32_t resumes, ds;                           /* resumes so far; where it was: the drum step */
    uint64_t el_resumed, el_q8;                     /* the set time (Q8 samples) of the last resume, and now */
    tk_knobs_t k;
    tk_gig_t gig;
    gig_run_t run;
    uint8_t focus, flags, nyx_range, flags2;
    tk_pat_t pat;
    int32_t tl_org;                                 /* THE LINE's start and its track */
    uint32_t tl_n;
    rc_rescue_t rec;                                /* REC: its pattern and where it was (tk_rec_mode.inc) */
} tk_rescue_t;
static tk_rescue_t ui_rescue TK_NOINIT;
#define TK_RESCUE_VER (0x01010000u ^ (uint32_t)sizeof(tk_rescue_t))
static uint32_t ui_rescue_crc(void)
{
    return ts_crc32((const uint8_t *)&ui_rescue + 12u, (uint32_t)sizeof ui_rescue - 12u);
}
static void ui_rescue_save(uint32_t armed)
{
    tk_rescue_t *R = &ui_rescue;
    uint32_t resumes = R->magic == TK_RESCUE_MAGIC && R->armed ? R->resumes : 0u;
    uint64_t el_res = resumes ? R->el_resumed : 0u;
    R->magic = 0;                                   /* (half-written: not a copy) */
    R->ver = TK_RESCUE_VER;
    R->armed = armed;
    R->resumes = resumes;
    R->el_resumed = el_res;
    R->el_q8 = sq.el_q8;
    R->ds = sq.ds;
    R->k = sq.k;
    R->gig = ui.gig;
    R->run = gr;
    R->focus = (uint8_t)(ui.focus | sq.nts_sc << 4);   /* (bits 4-5: NTS-1 SIDECHAIN) */
    R->flags = ui_flags();
    R->flags2 = ui_flags2();
    R->pat = ui.cur;
    R->tl_org = tl.org, R->tl_n = tl.n0;
    rc_rescue_put(&R->rec);
    R->crc = ui_rescue_crc();
    R->magic = TK_RESCUE_MAGIC;
}
static void ui_rescue_disarm(void)
{
    ui_rescue.magic = 0;
    ui_rescue.armed = 0;
}

/* the next bar's drum step and set time, from a place in a set */
static void ui_resume_at(uint32_t ds, uint64_t el_q8)
{
    uint32_t nds = (ds + 15u) / 16u * 16u;
    sq.res_ds = nds;
    sq.res_el = el_q8 + (uint64_t)(nds - ds) * sq_tick_q8() * 6u;
    sq.res_rz = nds;
    sq.resume = 1;
}
/* GIG after a jump in time: what was due in the bars it skipped happens on the first one */
static void ui_resume_gig(uint32_t first_bar)
{
    if (!gr.live)
        return;
    gr.seen = 0xFFFFFFFFu;
    if (gr.pending && gr.bar < first_bar)
        gr.bar = first_bar;
    if (gr.brk_bars && first_bar + 1u >= gr.brk_start + gr.brk_bars)
        gr.pending |= GP_DROP, gr.bar = first_bar;  /* a breakdown never stays out past its end */
}
static void ui_rescue_resume(void)                  /* the RAM copy: exactly where it was */
{
    tk_rescue_t *R = &ui_rescue;
    char b[16];
    sq.k = R->k;
    ui.gig = R->gig;
    gr = R->run;
    ui.focus = R->focus & 1u;
    sq.nts_sc = (R->focus >> 4) & 3u;
    ui_syn_flags(R->flags);
    ui_syn_flags2(R->flags2);
    ui.cur = R->pat;
    sq.pat = ui.cur;
    if (R->rec.on)
        rc_rescue_get(&R->rec);
    ui_resume_at(R->ds, R->el_q8);
    tl.org = R->tl_org, tl.n0 = R->tl_n, tl.ask = 0;
    if (R->rec.on)
        sq.res_rz = R->rec.rz;
    ui_resume_gig(sq.res_ds / 16u);
    R->resumes++;
    R->el_resumed = sq.res_el;
    sq.req_start = 1;
    ui.page = 0;
    ui_clock_txt(b, sq.res_el);
    ui_say("RECOVERED ", b);
}

/* ---- the power-cut log */
#define LG_BASE 0xD6000u                            /* the old pattern slots: 8 sectors */
#define LG_SECT 8u
#define LG_REC 128u
#define LG_N (LG_SECT * 4096u / LG_REC)             /* 256 records: 4 h 16 min at one a minute */
#define LG_MAGIC 0x314C4B54u                        /* "TKL1" */
typedef struct {
    uint32_t magic, sess, seq, crc;                 /* crc: everything after it */
    uint64_t el_q8;
    uint32_t ds, drums_ms, synth_ms, brk_ms;
    uint8_t playing, style, focus, flags, gig_live, nyx_range, flags2;
    uint8_t rec;                                    /* 0 GEN (1.0 left it 0); REC: 0x80, 0x40 changed since saved, the
                                                     * pattern's number */
    tk_knobs_t k;
    tk_gig_t gig;
    uint8_t tl_pos, tl_n;                           /* THE LINE: its bar and its track */
} tk_logrec_t;
typedef char lg_fits_[sizeof(tk_logrec_t) <= LG_REC ? 1 : -1];
static struct {
    uint32_t next;                                  /* the slot the next record goes to; LG_N: full */
    uint32_t sess, seq;                             /* this set's session; its records so far */
    uint64_t last_el;                               /* set time of the last record */
    uint32_t erase_i, erase_ms;                     /* erasing: the next sector, when the last went */
    uint8_t erasing;                                /* 1: the log is to be erased (while stopped and idle) */
    uint8_t was_playing;
    uint8_t last_rec;                               /* REC: the pattern in the last record */
    tk_logrec_t offer;                              /* the set a power cut stopped (page 4) */
    uint8_t offer_src;                              /* 0 none, 1 the log, 2 the RAM copy (crashed twice) */
} lg;
static uint32_t lg_crc(const tk_logrec_t *r) { return ts_crc32((const uint8_t *)r + 16u, (uint32_t)sizeof *r - 16u); }
static int lg_erased(uint32_t slot)
{
    uint32_t w[LG_REC / 4u], i;
    if (ts_read(LG_BASE + slot * LG_REC, w, LG_REC))
        return 0;
    for (i = 0; i < LG_REC / 4u; i++)
        if (w[i] != 0xFFFFFFFFu)
            return 0;
    return 1;
}
/* power-on: the newest record; the next free slot after it; a set that did not stop is offered */
static void lg_scan(void)
{
    uint32_t i, best = LG_N;
    tk_logrec_t r, nb;
    int any = 0;
    memset(&nb, 0, sizeof nb);
    lg.next = LG_N;
    for (i = 0; i < LG_N; i++) {
        if (ts_read(LG_BASE + i * LG_REC, &r, sizeof r) || r.magic != LG_MAGIC || r.crc != lg_crc(&r))
            continue;
        if (!any || r.sess > nb.sess || (r.sess == nb.sess && r.seq > nb.seq))
            nb = r, best = i, any = 1;
    }
    if (!any) {
        lg.sess = 1;
        if (lg_erased(0))
            lg.next = 0;
        else
            lg.erasing = 1;                         /* old slot data: clear it */
        return;
    }
    lg.sess = nb.sess + 1u;
    if (best + 1u < LG_N && lg_erased(best + 1u))
        lg.next = best + 1u;
    if (nb.playing)
        lg.offer = nb, lg.offer_src = 1;            /* a set stopped by a power cut */
    else
        lg.erasing = 1;                             /* the last set ended well: a clean log for the next */
}
static void lg_write(uint32_t playing)
{
    tk_logrec_t r;
    if (lg.next >= LG_N)
        return;
    memset(&r, 0, sizeof r);
    r.magic = LG_MAGIC;
    r.sess = lg.sess;
    r.seq = ++lg.seq;
    r.el_q8 = sq.el_q8;
    r.ds = sq.ds;
    r.drums_ms = gr.drums_ms, r.synth_ms = gr.synth_ms, r.brk_ms = gr.brk_ms;
    r.playing = (uint8_t)playing;
    r.style = ui.cur.style;
    r.focus = (uint8_t)(ui.focus | sq.nts_sc << 4);
    r.flags = ui_flags();
    r.flags2 = ui_flags2();
    r.gig_live = gr.live;
    {
        uint32_t n;
        r.tl_pos = (uint8_t)tl_pos(tl_bar(), &n);
        r.tl_n = (uint8_t)(n % TL_NCOL);
    }
    r.rec = lg.last_rec = (uint8_t)rc_log_byte();
    r.nyx_range = ui.gig.spare[0];
    r.k = sq.k;
    r.gig = ui.gig;
    r.crc = lg_crc(&r);
    if ((lg.next * LG_REC) % 4096u == 0u && !lg_erased(lg.next)) {
        lg.next = LG_N;                             /* (that sector was not erased: the log is full) */
        return;
    }
    plat_flash_sync();
    if (ts_prog(LG_BASE + lg.next * LG_REC, &r, sizeof r) == 0)
        lg.next++;
    else
        lg.next = LG_N;
    lg.last_el = sq.el_q8;
}
/* the main loop: a record at PLAY, every minute, at the stop; the erase while stopped and idle */
static void lg_poll(void)
{
    uint32_t now = plat_ms();
    if (sq.playing && !sq.req_stop) {
        uint64_t min_q8 = 60ull * MO_FS * 256u;     /* (one minute of set time, Q8 samples) */
        if (!lg.was_playing) {
            lg.was_playing = 1;
            lg.seq = 0;
            if (lg.erasing && lg.erase_i)           /* (started again while the log was being cleared: this set goes
                                                     * where it is clear already, the rest at the next stop) */
                lg.next = 0, lg.erase_i = 0;
            if (lg.offer_src == 0u && lg.erasing == 0u && lg.next == 0u)
                lg.sess++;                          /* (a fresh log: a new session from the first record) */
            lg_write(1);
        } else if (sq.rec) {                        /* REC: every two minutes, and ten seconds into another pattern,
                                                     * so a power cut brings back the right one (as long as the log
                                                     * has room for five hours of the others) */
            uint64_t el = sq.el_q8 - lg.last_el;
            uint32_t left = LG_N - lg.next, due = (uint32_t)(sq.el_q8 / min_q8) / 2u;
            if (el >= 2u * min_q8 || (el >= min_q8 / 6u && lg.last_rec != rc_log_byte() && left + due > 150u))
                lg_write(1);
        } else if (sq.el_q8 - lg.last_el >= min_q8)
            lg_write(1);
        return;
    }
    if (lg.was_playing && !sq.playing) {
        lg.was_playing = 0;
        lg_write(0);                                /* it ended well */
        lg.sess++;
        lg.erasing = 1;
    }
    if (lg.erasing && lg.offer_src == 0u && ui.page != 4u && !sq.playing && !sq.req_start && !sq.test && !sq.learn && !sq.slearn &&
        !sq.panic && !sq.tune_req && !sq.tune_on && sq.nev == 0u && mo_idle() && now - lg.erase_ms >= 250u) {
        ts_erase(LG_BASE + lg.erase_i * 4096u);     /* ~50 ms, the audio held silent: stopped, so nothing to hear */
        lg.erase_ms = plat_ms();
        if (++lg.erase_i >= LG_SECT) {
            lg.erase_i = 0;
            lg.erasing = 0;
            lg.next = 0;
        }
    }
}
/* page 4: PLAY goes on from the record (or the RAM copy), HOME starts fresh */
static void ui_offer_resume(void)
{
    const tk_logrec_t *r = &lg.offer;
    char b[16];
    if (lg.offer_src == 2u) {
        lg.offer_src = 0;
        ui_rescue_resume();
        return;
    }
    if (!(r->rec & 0x80u))
        sq.k = r->k;
    ui.gig = r->gig;
    ui_syn_flags(r->flags);
    ui_syn_flags2(r->flags2);
    ui.focus = r->focus & 1u;
    sq.nts_sc = (r->focus >> 4) & 3u;
    {   /* (the set goes on from the next bar's one: so does the line) */
        uint32_t b = r->ds ? (r->ds - 1u) / 16u : 0u;
        tl_resume((r->ds + 15u) / 16u, r->tl_pos + (r->ds + 15u) / 16u - b, r->tl_n);
        if (r->tl_pos + (r->ds + 15u) / 16u - b >= TL_BARS)
            tl.n0++;
    }
    if (r->rec & 0x80u) {                           /* REC: the pattern itself is in the bank */
        rc_log_resume(r->rec, &r->k);
        ui_resume_at(r->ds, r->el_q8);
        sq.req_start = 1;
        lg.offer_src = 0;
        ui.page = 0;
        ui_clock_txt(b, sq.res_el);
        ui_say("GOING ON ", b);
        return;
    }
    ui.cur.style = r->style < TK_NSTYLE ? r->style : ST_HYPNO;
    tk_gen_drums(&ui.cur, ui_newseed());            /* the pattern itself did not survive: a new one, same style */
    tk_gen_melody(&ui.cur, 0, ui_newseed());
    tk_gen_melody(&ui.cur, 1, ui_newseed());
    ui_trip_lengths();
    sq.pat = ui.cur;
    memset(&gr, 0, sizeof gr);
    if (r->gig_live) {
        ui.gig.on = 1;
        gr.live = 1;
        gr.d = sq.k.denergy, gr.a = sq.k.l[0].energy, gr.b = sq.k.l[1].energy;
        gr.drums_ms = r->drums_ms, gr.synth_ms = r->synth_ms, gr.brk_ms = r->brk_ms;
        gr.state = GS_RISE;
    }
    ui_resume_at(r->ds, r->el_q8);
    ui_resume_gig(sq.res_ds / 16u);
    sq.req_start = 1;
    lg.offer_src = 0;
    ui.page = 0;
    ui_clock_txt(b, sq.res_el);
    ui_say("GOING ON ", b);
}
/* the main loop: the RAM copy every bar while a set plays; disarmed when it stops */
static void ui_rescue_poll(void)
{
    static uint32_t last_bar = 0xFFFFFFFFu;
    if (sq.playing && !sq.req_stop) {
        uint32_t bar = sq.ds / 16u;
        if (bar != last_bar) {
            last_bar = bar;
            ui_rescue_save(1);
        }
    } else if (!sq.playing && !sq.req_start && !sq.resume && ui_rescue.armed && lg.offer_src != 2u) {
        ui_rescue_save(0);
        last_bar = 0xFFFFFFFFu;
    }
}
static void ui_offer_drop(void)
{
    lg.offer_src = 0;
    lg.erasing = 1;
    ui_rescue_disarm();
    ui.page = ui_ask ? 5u : 0u;
    ui_say("FRESH START", 0);
}
/* NTS-1 CHORDS, kept in the GIG rules' other spare byte (0 = off, octave 0): bits 0-4 the channel (0 off),
 * bits 5-7 the octave -2..+2 stored as (oct + 2) ^ 2 */
static uint32_t ui_nts_ch(void) { return (ui.gig.spare[1] & 31u) > 16u ? 0u : ui.gig.spare[1] & 31u; }
static int32_t ui_nts_oct(void)
{
    int32_t o = (int32_t)(((ui.gig.spare[1] >> 5) & 7u) ^ 2u) - 2;
    return o < -2 ? -2 : o > 2 ? 2 : o;
}
static void ui_nts_set(uint32_t ch, int32_t oct)
{
    ui.gig.spare[1] = (uint8_t)((ch & 31u) | ((((uint32_t)(oct + 2) ^ 2u) & 7u) << 5));
    sq.nts_ch = (uint8_t)ch;
    sq.nts_oct = (int8_t)oct;
}

/* power-on: the RAM copy first (a crash), then the log (a power cut) */
static void ui_recover(void)
{
    tk_rescue_t *R = &ui_rescue;
    sq.nts_ch = (uint8_t)ui_nts_ch();              /* (the sweep covers the NTS-1 too) */
    sq.nts_oct = (int8_t)ui_nts_oct();
    sq.panic = 1;                                   /* nothing hangs on from before */
    lg_scan();
    if (R->magic == TK_RESCUE_MAGIC && R->ver == TK_RESCUE_VER && R->armed && R->crc == ui_rescue_crc()) {
        lg.offer_src = 0;                           /* (the RAM copy is newer than any log record) */
        if (R->resumes && R->el_q8 - R->el_resumed < 60ull * MO_FS * 256u) {
            lg.offer_src = 2;                       /* crashed again within a minute: ask */
            ui.page = 4;
        } else
            ui_rescue_resume();
        return;
    }
    ui_rescue_disarm();
    if (lg.offer_src == 1u)
        ui.page = 4;
}

static void ui_init(uint32_t seed)
{
    ui.seed = seed;
    ui.out.level = 100;
    ui.out.edge_p3 = 3;
    ui.out.a4 = 40;
    gig_default(&ui.gig);
    tk_knobs_default(&sq.k);
    ui_syn_flags(0);
    ui_syn_flags2(0);
    if (ui_load() != 0) {                           /* nothing saved: a fresh hypnotic pattern */
        ui.cur.style = ST_HYPNO;
        tk_gen_drums(&ui.cur, ui_newseed());
        tk_gen_melody(&ui.cur, 0, ui_newseed());
        tk_gen_melody(&ui.cur, 1, ui_newseed());
    }
    sq.k.l[1].energy = sq.k.l[0].energy;           /* K3, K4: one value for both synths (an older save may differ) */
    sq.k.l[1].prob = sq.k.l[0].prob;
    sq.pat = ui.cur;
    ui_recover();
    ui_apply_out();
    if (ui_ask && !ui.page && !sq.req_start)
        ui.page = 5;                                /* GEN or REC? */
    rc_choice_at(ui_mode0);
    ui.dirty = 1;
}

/* NYX FILTER's range, % of the MOD jack's 0-5 V (kept in the GIG rules' spare byte: 0 = the default, 50) */
static uint32_t ui_nyx_range(void) { return ui.gig.spare[0] ? ui.gig.spare[0] : 50u; }
/* ------------------------------------------------------------------ GLO settings
 * One list in sections, read in big letters: SELECT moves, ALGORITHM changes; under the list the row chosen is
 * explained in two lines. */
enum { G_MODE, G_RDEL, G_GIG, G_GLEN, G_GBPM0, G_GBPM1, G_GE0, G_GE1, G_GE2, G_GPEAK, G_GPHR, G_GDRUM, G_GSYN, G_GBRK, G_GBLEN, G_GBUILD,
       G_GFILL, G_GDROP, G_GEVO, G_GFOL, G_GEND, G_GHAND, G_GSTOP, G_GSTYLE,
       G_STYLE, G_ROOT, G_SCALE, G_SWING, G_DSTEPS, G_SLOWEV,
       G_CR, G_CRSPAN, G_ACH, G_AOCT, G_AVOX, G_BCH, G_BOCT, G_BVOX, G_NTS, G_NTSPT, G_NTSSND, G_NTSSC, G_NTSOCT, G_T8SC,
       G_NYXF, G_NYXR, G_ACID, G_NTSMV,
       G_DCH, G_OUT, G_CLOCK, G_POL, G_LEVEL, G_EDGE,
       G_TUNER, G_SC, G_TEST, G_LEARN, G_SLEARN, G_A4, G_SCREEN, G_N };
enum { GS_MODE, GS_GIG, GS_SOUND, GS_SYN, GS_MOVES, GS_MIDI, GS_CHECK, GS_N };
static const char *const GSEC_NAME[GS_N] = {"MODE", "GIG (LIVE SET)", "SOUND", "SYNTHS", "SYNTH MOVES", "MIDI + JACK", "CHECKS"};
typedef struct { const char *name; uint8_t sec; const char *h1, *h2; } g_row_t;
static const g_row_t G_ROW[G_N] = {
    {"MODE", GS_MODE, "GEN: TAKT MAKES PATTERNS", "REC: YOU RECORD YOUR OWN"},
    {"DELETE PATTERN", GS_MODE, "REC: THE ONE LOADED GOES", "(TURN TWICE)"},
    {"GIG MODE", GS_GIG, "ON: PLAY RUNS A WHOLE SET", "BY ITSELF, DJ STYLE"},
    {"SET LENGTH", GS_GIG, "HOW LONG YOU PLAY,", "COUNTED FROM PLAY"},
    {"START BPM", GS_GIG, "THE TEMPO THE SET", "BEGINS AT"},
    {"PEAK BPM", GS_GIG, "THE TEMPO AT PEAK TIME,", "REACHED SLOWLY, THEN HELD"},
    {"START ENERGY", GS_GIG, "DRUM + SYNTH ENERGY", "AT THE START"},
    {"PEAK ENERGY", GS_GIG, "ENERGY AT PEAK TIME", ""},
    {"END ENERGY", GS_GIG, "ENERGY AT THE END", "OF THE SET"},
    {"PEAK AT", GS_GIG, "WHEN THE PEAK COMES", "(SHARE OF THE SET)"},
    {"PHRASE", GS_GIG, "EVERY CHANGE LANDS ON", "A PHRASE OF THIS LENGTH"},
    {"NEW DRUMS", GS_GIG, "A NEW DRUM PATTERN", "EVERY SO MANY MINUTES"},
    {"NEW SYNTH LINE", GS_GIG, "A NEW LINE, SYN A AND", "SYN B IN TURN"},
    {"BREAKDOWN", GS_GIG, "A PART TAKEN OUT", "EVERY SO MANY MINUTES"},
    {"BREAKDOWN BARS", GS_GIG, "HOW LONG A BREAKDOWN", "LASTS"},
    {"BREAKDOWN STYLE", GS_GIG, "STRIPS: HATS, BASS OR KICK", "OUT. CLASSIC: BUILD + DROP"},
    {"FILLS", GS_GIG, "A FILL IN THE BAR", "BEFORE EVERY CHANGE"},
    {"NEW ON DROP", GS_GIG, "NEW DRUMS WHEN THE KICK", "COMES BACK"},
    {"VARIATIONS", GS_GIG, "A LIGHT VARIATION", "EVERY 8 BARS (EVOLVE)"},
    {"SYNTHS FOLLOW", GS_GIG, "ON: THE SYNTH ENERGY", "FOLLOWS THE SET TOO"},
    {"ENDING", GS_GIG, "WHAT HAPPENS WHEN", "THE TIME IS UP"},
    {"KNOB TAKEOVER", GS_GIG, "TURN K1 K3 OR TEMPO: YOURS", "FOR THIS LONG, THEN BACK"},
    {"HOLD TO STOP", GS_GIG, "PLAY HELD 1 S STOPS: IN A", "GIG + REC, ALWAYS, OR OFF"},
    {"STYLE KEYS", GS_GIG, "IN A GIG: PRESS A STYLE", "KEY TWICE (NO ACCIDENTS)"},
    {"STYLE", GS_SOUND, "THE GENRE, CHILL TO HARD", "(OR BLACK KEYS 1-10)"},
    {"KEY", GS_SOUND, "THE ROOT NOTE OF", "BOTH SYNTHS"},
    {"SCALE", GS_SOUND, "THE NOTES THE", "SYNTHS USE"},
    {"SWING", GS_SOUND, "DRUMS + SYNTHS TOGETHER", "AUTO: THE STYLE'S OWN"},
    {"DRUM LOOP", GS_SOUND, "STEPS BEFORE THE DRUMS REPEAT", "AUTO: AS LONG AS THE PATTERN"},
    {"SLOW EVOLVE", GS_SOUND, "ONE SMALL DETAIL EVERY", "16 BARS, THEN BACK AGAIN"},
    {"CALL + RESPONSE", GS_SYN, "HOW SYN A AND SYN B", "ANSWER EACH OTHER"},
    {"CALL LENGTH", GS_SYN, "HOW LONG ONE", "SYNTH TALKS"},
    {"SYN A CHANNEL", GS_SYN, "MIDI CHANNEL OF", "SYN A (NYX: 1)"},
    {"SYN A OCTAVE", GS_SYN, "SYN A'S LOWEST", "ROOT NOTE"},
    {"SYN A NOTES", GS_SYN, "2: CHORDS (NYX ON DUO)", "1: ONE NOTE (NYX ON MONO)"},
    {"SYN B CHANNEL", GS_SYN, "MIDI CHANNEL OF", "SYN B (T-8: 2)"},
    {"SYN B OCTAVE", GS_SYN, "SYN B'S LOWEST", "ROOT NOTE"},
    {"SYN B NOTES", GS_SYN, "1: ONE NOTE (T-8)", "2: CHORDS (A 2-VOICE SYNTH)"},
    {"NTS-1 CHORDS", GS_SYN, "SYN A'S CHORDS AS FULL", "CHORDS ON THE NTS-1"},
    {"NTS-1 PART", GS_SYN, "WITH NYX: ITS CHORDS", "ALONE: ONLY DRM1 + NTS-1"},
    {"NTS-1 SOUND", GS_SYN, "CHORDWAVE 5. MORPH: KNOB A", "GOES FROM SMALL TO WIDE"},
    {"NTS-1 SIDECHAIN", GS_SYN, "THE DRM1'S KICK DUCKS THE", "NTS-1, OVER MIDI"},
    {"NTS-1 OCTAVE", GS_SYN, "THE NTS-1'S CHORDS, UP", "OR DOWN FROM SYN A"},
    {"T-8 SIDECHAIN", GS_SYN, "DRM1 KICK TO THE T-8'S BD", "(ITS RHYTHM CH, BD LEVEL 0)"},
    {"NYX FILTER", GS_MOVES, "PATCH NYX MOD TO CUT:", "TAKT MOVES ITS FILTER"},
    {"FILTER RANGE", GS_MOVES, "HOW FAR TAKT OPENS IT", "OVER YOUR CUTOFF KNOB"},
    {"ACID MOVES", GS_MOVES, "GIG: T-8 ACCENTS + SLIDES", "FOLLOW THE SET; RIDE CUTOFF"},
    {"NTS-1 MOVES", GS_MOVES, "CUTOFF, DELAY AND REVERB", "DRIFT: HOW FAR"},
    {"DRUM CHANNEL", GS_MIDI, "MIDI CHANNEL OF", "THE DRM1 (10)"},
    {"MIDI OUT", GS_MIDI, "HEADPHONE JACK + USB,", "OR USB ONLY"},
    {"CLOCK OUT", GS_MIDI, "CLOCK ONLY: TEMPO, NO", "START (T-8 DELAY SYNC)"},
    {"JACK POLARITY", GS_MIDI, "NOTHING PLAYS? TRY", "THE OTHER ONE"},
    {"JACK LEVEL", GS_MIDI, "STRENGTH OF THE", "JACK'S MIDI SIGNAL"},
    {"JACK EDGE", GS_MIDI, "TIMING TRIM IF NOTES", "ARE MISSED"},
    {"TUNER", GS_CHECK, "OPENS THE TUNER (GEN: THE", "REC BUTTON DOES TOO)"},
    {"SOUNDCHECK", GS_CHECK, "PLAYS EVERY DRUM, BOTH", "SYNTHS, THEN ALL TOGETHER"},
    {"CABLE TEST", GS_CHECK, "BEAT TEST: A KICK", "DRUM CHECK: EACH DRUM"},
    {"DRM1 LEARN", GS_CHECK, "DRM1: HOLD DRUM 1 + CLAP,", "PRESS TRIG, PICK IT HERE"},
    {"SYNTH LEARN", GS_CHECK, "ONLY ITS NOTES: NYX TO OMNI,", "THEN TO CHAN WHILE IT PLAYS"},
    {"TUNER A4", GS_CHECK, "THE TUNER'S PITCH", "REFERENCE"},
    {"SCREEN", GS_CHECK, "THE SCREEN'S COLOUR", "(WHITE: LIKE AN OLED)"},
};
/* SOUNDCHECK, what each beat of the script is (tk_seq.c) */
static void ui_sc_what(char *b, uint32_t i)
{
    if (i < 10u)
        str_cpy(b, TK_CHECK_NAME[i], 16);
    else if (i < 14u)
        str_cpy(b, "SYN B (T-8)", 16);
    else if (i < 20u)
        str_cpy(b, "SYN A (NYX)", 16);
    else
        str_cpy(b, "ALL TOGETHER", 16);
}
static void ui_note_name(char *b, uint32_t n)       /* "G#2" */
{
    uint32_t i;
    str_cpy(b, TK_NOTE_NAME[n % 12u], 4);
    i = str_len(b);
    if (n >= 12u)
        fmt_int(b + i, (int32_t)(n / 12u) - 1);
    else
        str_cpy(b + i, "-1", 3);
}
static uint32_t ui_lane_root(uint32_t l) { return 12u * (sq.k.l[l].oct + 1u) + sq.k.root; }
static void ui_hm(char *b, uint32_t min)            /* "3:00" (h:mm) */
{
    fmt_int(b, (int32_t)(min / 60u));
    str_cpy(b + str_len(b), min % 60u < 10u ? ":0" : ":", 3);
    fmt_int(b + str_len(b), (int32_t)(min % 60u));
}
static void ui_onoff(char *b, uint32_t v) { str_cpy(b, v ? "ON" : "OFF", 4); }
static void ui_every(char *b, uint32_t m)
{
    if (!m) {
        str_cpy(b, "OFF", 4);
        return;
    }
    fmt_int(b, (int32_t)m);
    str_cpy(b + str_len(b), " MIN", 5);
}
static void ui_pct(char *b, uint32_t v)
{
    fmt_int(b, (int32_t)v);
    str_cpy(b + str_len(b), " %", 3);
}
static void ui_rdel_value(char *b);
static uint32_t ui_rec_style(void);
static void ui_rec_glo(uint32_t row, int32_t d);
static void ui_glo_value(uint32_t row, char *b)
{
    const tk_gig_t *g = &ui.gig;
    b[0] = 0;
    switch (row) {
    case G_MODE: str_cpy(b, sq.rec ? "REC" : "GEN", 4); break;
    case G_RDEL: ui_rdel_value(b); break;
    case G_TUNER: str_cpy(b, "OPEN >", 8); break;
    case G_GIG: ui_onoff(b, g->on); break;
    case G_GLEN: ui_hm(b, g->len5 * 5u); break;
    case G_GBPM0: fmt_int(b, g->bpm0); break;
    case G_GBPM1: fmt_int(b, g->bpm1); break;
    case G_GE0: ui_pct(b, g->e0); break;
    case G_GE1: ui_pct(b, g->e1); break;
    case G_GE2: ui_pct(b, g->e2); break;
    case G_GPEAK:                                   /* "75% 2:15" */
        fmt_int(b, g->peak);
        str_cpy(b + str_len(b), "% ", 3);
        ui_hm(b + str_len(b), g->len5 * 5u * g->peak / 100u);
        break;
    case G_GPHR: str_cpy(b, g->phrase ? "32 BARS" : "16 BARS", 8); break;
    case G_GDRUM: ui_every(b, g->drums); break;
    case G_GSYN: ui_every(b, g->synth); break;
    case G_GBRK: ui_every(b, g->brk); break;
    case G_GBLEN: fmt_int(b, (int32_t)gig_brk_len(g, 0)); break;
    case G_GBUILD: str_cpy(b, g->strips ? "STRIPS" : "CLASSIC", 8); break;
    case G_GFILL: ui_onoff(b, g->fills); break;
    case G_GDROP: ui_onoff(b, g->dropnew); break;
    case G_GEVO: ui_onoff(b, g->evolve); break;
    case G_GFOL: ui_onoff(b, g->follow); break;
    case G_GEND: str_cpy(b, g->ending == 0u ? "KEEP PLAYING" : g->ending == 1u ? "FADE OUT" : "STOP", 14); break;
    case G_GHAND: str_cpy(b, g->hand == 0u ? "1 PHRASE" : g->hand == 1u ? "4 PHRASES" : "REST OF SET", 12); break;
    case G_STYLE: str_cpy(b, TK_STYLE_NAME[ui_rec_style() % TK_NSTYLE], 16); break;
    case G_ROOT: str_cpy(b, TK_NOTE_NAME[sq.k.root], 16); break;
    case G_SCALE: str_cpy(b, TK_SCALE_NAME[sq.k.scale % TK_NSCALE], 14); break;
    case G_CR: str_cpy(b, TK_CR_NAME[sq.k.cr % 3u], 16); break;
    case G_CRSPAN: str_cpy(b, TK_CRSPAN_NAME[sq.k.crspan % 3u], 16); break;
    case G_DSTEPS:
        if (sq.k.dlen == TK_DLEN_AUTO) {
            str_cpy(b, "AUTO ", 8);
            fmt_int(b + 5, (int32_t)sq_dlen());
        } else
            fmt_int(b, TK_DLENS[sq.k.dlen]);
        break;
    case G_SWING:
        if (sq.k.swing < 50u) {
            str_cpy(b, "AUTO ", 6);
            fmt_int(b + 5, TK_STYLE_SWING[(sq.rec ? sq.pat.style : ui.cur.style) % TK_NSTYLE]);
        } else
            fmt_int(b, sq.k.swing);
        break;
    case G_DCH: fmt_int(b, sq.k.dch); break;
    case G_ACH: fmt_int(b, sq.k.l[0].ch); break;
    case G_AOCT: ui_note_name(b, ui_lane_root(0)); break;
    case G_BCH: fmt_int(b, sq.k.l[1].ch); break;
    case G_BOCT: ui_note_name(b, ui_lane_root(1)); break;
    case G_AVOX: fmt_int(b, sq.voices[0]); break;
    case G_GSTOP: str_cpy(b, ui.hstop == 0u ? "GIG + REC" : ui.hstop == 1u ? "ALWAYS" : "OFF", 16); break;
    case G_GSTYLE: str_cpy(b, ui.sguard ? "ONCE" : "TWICE", 16); break;
    case G_NYXF: ui_onoff(b, ui.nyxf); break;
    case G_NYXR:
        fmt_int(b, ui_nyx_range());
        str_cpy(b + str_len(b), " %", 3);
        break;
    case G_ACID: str_cpy(b, ui.acid ? "IN A GIG" : "OFF", 16); break;
    case G_SLOWEV: ui_onoff(b, ui.slowev); break;
    case G_NTSMV: str_cpy(b, !ui.ntsmv ? "OFF" : sq.ntsmv_depth == 1u ? "LOW" : sq.ntsmv_depth == 2u ? "HIGH" : "MID", 8); break;
    case G_BVOX: fmt_int(b, sq.voices[1]); break;
    case G_NTS:                                     /* "OFF", "CH 3", "CH 1 TAKEN" (another synth or the drums) */
        if (!ui_nts_ch()) {
            str_cpy(b, "OFF", 16);
            break;
        }
        str_cpy(b, "CH ", 16);
        fmt_int(b + 3, (int32_t)ui_nts_ch());
        if (!sq_nts_on())
            str_cpy(b + str_len(b), " TAKEN", 8);
        break;
    case G_T8SC:                                    /* "OFF", "CH 11", "CH 2 TAKEN" */
        if (!sq.sc_ch) {
            str_cpy(b, "OFF", 16);
            break;
        }
        str_cpy(b, "CH ", 16);
        fmt_int(b + 3, sq.sc_ch);
        if (!sq_sc_on())
            str_cpy(b + str_len(b), " TAKEN", 8);
        break;
    case G_NTSPT: str_cpy(b, sq.nts_alone ? "ALONE" : "WITH NYX", 16); break;
    case G_NTSSND: str_cpy(b, TK_SND_NAME[sq.nts_snd % (TK_NSND + 1u)], 16); break;
    case G_NTSSC: { static const char *const N[4] = {"LIGHT", "OFF", "MID", "DEEP"}; str_cpy(b, N[sq.nts_sc & 3u], 16); break; }
    case G_NTSOCT:
        if (ui_nts_oct() > 0)
            str_cpy(b, "+", 2), fmt_int(b + 1, ui_nts_oct());
        else
            fmt_int(b, ui_nts_oct());
        break;
    case G_SLEARN:                                  /* "SYN A CH 1", "NTS-1 CH 3" */
        if (!sq.slearn) {
            str_cpy(b, "OFF", 16);
            break;
        }
        if (sq.slearn == 3u) {
            str_cpy(b, "NTS-1 CH ", 16);
            fmt_int(b + 9, sq.nts_ch);
            break;
        }
        str_cpy(b, sq.slearn == 1u ? "SYN A CH " : "SYN B CH ", 16);
        fmt_int(b + 9, sq.k.l[sq.slearn - 1u].ch);
        break;
    case G_OUT: str_cpy(b, ui.out.out_usb_only ? "USB ONLY" : "JACK + USB", 16); break;
    case G_POL: str_cpy(b, ui.out.pol ? "B (TIP +)" : "A (RING +)", 16); break;
    case G_LEVEL: fmt_int(b, ui.out.level); break;
    case G_EDGE: fmt_int(b, (int32_t)ui.out.edge_p3 - 3); break;
    case G_CLOCK: str_cpy(b, sq.k.clock == 2u ? "CLOCK ONLY" : sq.k.clock ? "ON" : "OFF", 16); break;
    case G_SCREEN: str_cpy(b, TK_SCREEN_NAME[ui.gig.screen % 3u], 8); break;
    case G_A4:
        fmt_int(b, 400 + ui.out.a4);
        str_cpy(b + str_len(b), " HZ", 4);
        break;
    case G_SC:
        if (ui.out.test == 3u)
            ui_sc_what(b, sq.test_i ? sq.test_i - 1u : 0u);
        else
            str_cpy(b, "START >", 8);
        break;
    case G_LEARN:                                   /* "SNARE 38" */
        if (!sq.learn) {
            str_cpy(b, "OFF", 16);
            break;
        }
        str_cpy(b, TK_VOICE_NAME[(sq.learn - 1u) % TK_NV], 10);
        str_cpy(b + str_len(b), " ", 2);
        fmt_int(b + str_len(b), TK_NOTE[(sq.learn - 1u) % TK_NV]);
        break;
    default:                                        /* G_TEST */
        if (ui.out.test == 2u) {                    /* "SNARE 38": the drum the DRM1 should play now */
            uint32_t i = sq.test_i % 10u;
            str_cpy(b, TK_CHECK_NAME[i], 12);
            str_cpy(b + str_len(b), " ", 2);
            fmt_int(b + str_len(b), TK_CHECK_NOTE[i]);
        } else
            str_cpy(b, ui.out.test == 1u ? "BEAT TEST" : "OFF", 16);
        break;
    }
}
static int32_t ui_clampi(int32_t v, int32_t lo, int32_t hi) { return v < lo ? lo : v > hi ? hi : v; }
static uint8_t ui_step8(uint8_t v, int32_t d, int32_t lo, int32_t hi) { return (uint8_t)ui_clampi((int32_t)v + d, lo, hi); }
static void ui_tests_stop_play(void)
{
    if (sq.playing)
        sq.req_stop = 1;                            /* the tests play only while the music is stopped */
}
static void ui_glo_change(uint32_t row, int32_t d)
{
    tk_gig_t *g = &ui.gig;
    if (row == G_MODE || row == G_RDEL || row == G_TUNER || (sq.rec && (G_ROW[row].sec == GS_GIG || row == G_STYLE || row == G_DSTEPS || row == G_SLOWEV ||
                                                                                  row == G_CR || row == G_CRSPAN))) {
        ui_rec_glo(row, d);
        return;
    }
    switch (row) {
    case G_GIG:
        g->on = ui_step8(g->on, d, 0, 1);
        ui_say("GIG MODE ", g->on ? (sq.playing ? "ON: FROM THE NEXT PLAY" : "ON: PRESS PLAY") : "OFF");
        break;
    case G_GLEN: g->len5 = ui_step8(g->len5, d * 3, 6, 72); break;          /* 15-minute steps */
    case G_GBPM0: g->bpm0 = ui_step8(g->bpm0, d, 80, 160); break;
    case G_GBPM1: g->bpm1 = ui_step8(g->bpm1, d, 80, 160); break;
    case G_GE0: g->e0 = ui_step8(g->e0, d * 5, 0, 100); break;
    case G_GE1: g->e1 = ui_step8(g->e1, d * 5, 0, 100); break;
    case G_GE2: g->e2 = ui_step8(g->e2, d * 5, 0, 100); break;
    case G_GPEAK: g->peak = ui_step8(g->peak, d * 5, 30, 95); break;
    case G_GPHR: g->phrase = ui_step8(g->phrase, d, 0, 1); break;
    case G_GDRUM: g->drums = ui_step8(g->drums, d, 0, 16); break;
    case G_GSYN: g->synth = ui_step8(g->synth, d, 0, 16); break;
    case G_GBRK: g->brk = ui_step8(g->brk, d * 2, 0, 40); break;
    case G_GBLEN: g->blen = ui_step8(g->blen, d, 0, 2); break;
    case G_GBUILD: g->strips = (uint8_t)!ui_step8(!g->strips, d, 0, 1); break;
    case G_GFILL: g->fills = ui_step8(g->fills, d, 0, 1); break;
    case G_GDROP: g->dropnew = ui_step8(g->dropnew, d, 0, 1); break;
    case G_GEVO: g->evolve = ui_step8(g->evolve, d, 0, 1); break;
    case G_GFOL: g->follow = ui_step8(g->follow, d, 0, 1); break;
    case G_GEND: g->ending = ui_step8(g->ending, d, 0, 2); break;
    case G_GHAND: g->hand = ui_step8(g->hand, d, 0, 2); break;
    case G_STYLE: {
        int32_t i = 0;
        while (i < (int32_t)TK_NSTYLE - 1 && TK_KEY_STYLE[i] != ui.cur.style)
            i++;
        i = ui_clampi(i + d, 0, TK_NSTYLE - 1);
        if (TK_KEY_STYLE[i] != ui.cur.style)
            ui_style(TK_KEY_STYLE[i]);
        break;
    }
    case G_ROOT: sq.k.root = (uint8_t)((sq.k.root + 12 + d % 12) % 12); break;
    case G_SCALE: sq.k.scale = (uint8_t)ui_clampi(sq.k.scale + d, 0, TK_NSCALE - 1); break;
    case G_DSTEPS: sq.k.dlen = (uint8_t)ui_clampi(sq.k.dlen + d, 0, TK_DLEN_AUTO); break;
    case G_SWING: sq.k.swing = (uint8_t)ui_clampi(sq.k.swing + d, 49, 75); break;   /* 49: AUTO */
    case G_CR: sq.k.cr = (uint8_t)ui_clampi(sq.k.cr + d, 0, 2); break;
    case G_CRSPAN: sq.k.crspan = (uint8_t)ui_clampi(sq.k.crspan + d, 0, 2); break;
    case G_DCH: sq.k.dch = (uint8_t)ui_clampi(sq.k.dch + d, 1, 16); break;
    case G_ACH: sq.k.l[0].ch = (uint8_t)ui_clampi(sq.k.l[0].ch + d, 1, 16); break;
    case G_AOCT: sq.k.l[0].oct = (uint8_t)ui_clampi(sq.k.l[0].oct + d, 0, 5); break;
    case G_BCH: sq.k.l[1].ch = (uint8_t)ui_clampi(sq.k.l[1].ch + d, 1, 16); break;
    case G_BOCT: sq.k.l[1].oct = (uint8_t)ui_clampi(sq.k.l[1].oct + d, 0, 5); break;
    case G_AVOX: sq.voices[0] = ui_step8(sq.voices[0], d, 1, 2); break;
    case G_GSTOP: ui.hstop = ui_step8(ui.hstop, d, 0, 2); break;
    case G_GSTYLE: ui.sguard = ui_step8(ui.sguard, d, 0, 1); break;
    case G_NYXF:
        ui.nyxf = ui_step8(ui.nyxf, d, 0, 1);
        ui_say("NYX FILTER ", ui.nyxf ? "ON: MOD TO CUT" : "OFF");
        break;
    case G_NYXR: ui.gig.spare[0] = ui_step8(ui_nyx_range(), d * 5, 10, 100); break;
    case G_ACID: ui.acid = ui_step8(ui.acid, d, 0, 1); break;
    case G_SLOWEV: ui.slowev = ui_step8(ui.slowev, d, 0, 1); break;
    case G_NTSMV: {                                 /* OFF, LOW, MID, HIGH */
        static const uint8_t DEP[4] = {0, 1, 0, 2};
        uint8_t v = ui_step8((uint8_t)(!ui.ntsmv ? 0u : sq.ntsmv_depth == 1u ? 1u : sq.ntsmv_depth == 2u ? 3u : 2u), d, 0, 3);
        ui.ntsmv = v != 0u;
        if (v)
            sq.ntsmv_depth = DEP[v];
        break;
    }
    case G_BVOX: sq.voices[1] = ui_step8(sq.voices[1], d, 1, 2); break;
    case G_NTS: {                                   /* OFF, CH 1..16: a channel another synth or the drums use is
                                                     * skipped */
        int32_t was = (int32_t)ui_nts_ch(), c = was;
        do
            c += d < 0 ? -1 : 1;
        while (c >= 1 && c <= 16 && (c == sq.k.l[0].ch || c == sq.k.l[1].ch || c == sq.k.dch || c == sq.sc_ch));
        if (c > 16)
            c = was;                                /* nothing free above */
        if (c < 0)
            c = 0;
        if (!c && sq.slearn == 3u)
            sq.slearn = 0;
        ui_nts_set((uint32_t)c, ui_nts_oct());
        break;
    }
    case G_NTSPT: sq.nts_alone = ui_step8(sq.nts_alone, d, 0, 1); break;
    case G_NTSSND: sq.nts_snd = ui_step8(sq.nts_snd, d, 0, TK_NSND); break;
    case G_NTSSC: {                                 /* OFF, LIGHT, MID, DEEP (kept as LIGHT 0, OFF 1: 1.3 had none) */
        static const uint8_t POS[4] = {1, 0, 2, 3};
        sq.nts_sc = POS[ui_step8(POS[sq.nts_sc & 3u], d, 0, 3)];
        break;
    }
    case G_NTSOCT: ui_nts_set(ui_nts_ch(), ui_clampi(ui_nts_oct() + d, -2, 2)); break;
    case G_T8SC: {                                  /* OFF, CH 1..16, skipping channels in use */
        int32_t was = sq.sc_ch, c = was;
        do
            c += d < 0 ? -1 : 1;
        while (c >= 1 && c <= 16 && (c == sq.k.l[0].ch || c == sq.k.l[1].ch || c == sq.k.dch || c == sq.nts_ch));
        if (c > 16)
            c = was;
        if (c < 0)
            c = 0;
        sq.sc_ch = (uint8_t)c;
        break;
    }
    case G_SLEARN:                                  /* OFF, SYN A, SYN B (NTS-1 too when it is on): stops the music,
                                                     * sends that synth's root */
        sq.slearn = (uint8_t)ui_clampi(sq.slearn + d, 0, sq_nts_on() ? 3 : 2);
        if (sq.slearn) {
            sq.learn = 0;
            ui.out.test = 0;
            ui_tests_stop_play();
        }
        break;
    case G_OUT: ui.out.out_usb_only = (uint8_t)ui_clampi(ui.out.out_usb_only + d, 0, 1); break;
    case G_POL: ui.out.pol = (uint8_t)ui_clampi(ui.out.pol + d, 0, 1); break;
    case G_LEVEL: ui.out.level = (uint8_t)ui_clampi(ui.out.level + d * 5, 30, 100); break;
    case G_EDGE: ui.out.edge_p3 = (uint8_t)ui_clampi(ui.out.edge_p3 + d, 0, 9); break;
    case G_CLOCK: sq.k.clock = (uint8_t)ui_clampi(sq.k.clock + d, 0, 2); break;   /* OFF, ON (+ start/stop), CLOCK
                                                                                      * ONLY */
    case G_A4: ui.out.a4 = (uint8_t)ui_clampi(ui.out.a4 + d, 30, 50); tt_a4 = 400u + ui.out.a4; break;
    case G_SCREEN: ui.gig.screen = ui_step8(ui.gig.screen, d, 0, 2); break;
    case G_SC:                                      /* turn right: start (again); left: stop */
        sq.learn = 0, sq.slearn = 0;
        if (d > 0) {
            ui_tests_stop_play();
            sq.test_i = 0;
            sq.sc_done = 0;
            ui.out.test = 3;
        } else if (ui.out.test == 3u)
            ui.out.test = 0;
        break;
    case G_LEARN:                                   /* OFF, KICK ... CLAP: stops the music, sends that note each beat */
        sq.learn = (uint8_t)ui_clampi(sq.learn + d, 0, TK_NV);
        if (sq.learn) {
            sq.slearn = 0;
            ui.out.test = 0;
            ui_tests_stop_play();
        }
        break;
    default:                                        /* G_TEST: OFF, BEAT TEST, DRUM CHECK */
        if (d > 0)
            sq.learn = 0, sq.slearn = 0;
        ui.out.test = (uint8_t)ui_clampi(ui.out.test == 3u ? 0 : ui.out.test + d, 0, 2);
        if (ui.out.test)
            ui_tests_stop_play();
        break;
    }
    ui_apply_out();
}

/* ------------------------------------------------------------------ GIG: the planner (see tk_gig.inc) */
static uint32_t gig_bar_now(void) { return sq.ds ? (sq.ds - 1u) / 16u : 0u; }
static uint32_t gig_hand_until(uint32_t bar)
{
    uint32_t P = gig_phrase(&ui.gig);
    return ui.gig.hand == 2u ? 0xFFFFFFFFu : bar + (ui.gig.hand ? 4u * P : P);
}
/* PLAY with GIG MODE on: the set starts from its first bar */
static void gig_start(void)
{
    tk_gig_t *g = &ui.gig;
    memset(&gr, 0, sizeof gr);
    gr.live = 1;
    gr.seen = 0xFFFFFFFFu;
    gr.d = sq.k.denergy = (uint8_t)g->e0;
    if (g->follow)
        gr.a = sq.k.l[0].energy = (uint8_t)g->e0, gr.b = sq.k.l[1].energy = (uint8_t)g->e0;
    else
        gr.a = sq.k.l[0].energy, gr.b = sq.k.l[1].energy;
    sq.k.bpm = g->bpm0;
    sq.k.evolve = g->evolve;
    gr.state = GS_WARM;
}
static void gig_new_drums(void)
{
    ui_push_undo();
    tk_gen_drums(&ui.cur, ui_newseed());
    if (ui.cur.style == ST_ELECTRO || ui.cur.style == ST_BREAKS)
        tk_gen_melody(&ui.cur, 1, ui_newseed());
    ui_trip_lengths();
    ui_commit(2);                                   /* on the next bar: the phrase's first */
    ui_npat++;
    gr.drums_ms = gig_now_ms();
}
static void gig_new_synth(void)
{
    ui_push_undo();
    tk_gen_melody(&ui.cur, gr.next_lane, ui_newseed());
    if ((ui.cur.style == ST_TRIP || ui.cur.style == ST_HOUSE) && gr.next_lane == 0u)
        tk_gen_melody(&ui.cur, 1, ui_newseed());   /* TRIP, HOUSE: the bass follows the new progression */
    ui_commit(2);
    gr.next_lane ^= 1u;
    gr.synth_ms = gig_now_ms();
}
/* the coming phrase (it starts at bar s, set time ts): what changes */
static uint8_t gig_decide(uint32_t s, uint32_t ts)
{
    const tk_gig_t *g = &ui.gig;
    uint32_t len = gig_len_ms(g), bm = gig_bar_ms(sq.k.bpm), blen = gig_brk_len(g, 0);
    if (g->ending && ts >= len)
        return GP_END;
    if (g->brk && ts >= 5u * 60000u && ts >= gr.brk_ms + g->brk * 60000u &&
        ts + (blen + 2u * gig_phrase(g)) * bm < len)
        return GP_BREAK;                            /* (none in the first 5 minutes or the last two phrases) */
    if (g->drums && ts >= gr.drums_ms + g->drums * 60000u)
        return GP_DRUMS;
    if (g->synth && ts >= gr.synth_ms + g->synth * 60000u)
        return GP_SYNTH;
    (void)s;
    return 0;
}
static void gig_poll(void)
{
    tk_gig_t *g = &ui.gig;
    uint32_t P, cur, n, now, t, bm, e, len, pk, lock;
    uint32_t d, a, b, bpm, jump = 0, kick_off = 0, strip = 0;
    if (!sq.playing && sq.req_start)
        return;                                     /* (PLAY pressed, the sequencer starts on its next block) */
    if (!g->on || !sq.playing || !gr.live) {
        if (gr.live && (!g->on || !sq.playing)) {   /* the set ended (STOP, or GIG MODE off) */
            gr.live = 0;
            sq.gig_kick_off = 0;
            sq.gig_strip = 0;
            gr.strip = 0;
            sq.gn.valid = 0;
            if (ui.gfilled)
                sq.fill = 0, ui.gfilled = 0;
            ui.dirty = 1;
        }
        return;
    }
    cur = gig_bar_now();
    if (cur == gr.seen)
        return;
    gr.seen = cur;
    ui.dirty = 1;
    P = gig_phrase(g);
    now = gig_now_ms();
    len = gig_len_ms(g);
    bm = gig_bar_ms(sq.k.bpm);
    if (ui.gfilled)
        sq.fill = 0, ui.gfilled = 0;                /* our fill had its bar */
    /* 1. this is the bar before a change: do it now (it lands on the next bar), the fill plays in this one */
    if (gr.pending && cur == gr.bar) {
        uint8_t p = gr.pending;
        gr.pending = 0;
        if (g->fills && ((p & (GP_DRUMS | GP_DROP | GP_END)) || ((p & GP_BREAK) && !g->strips)))
            sq.fill = 1, ui.gfilled = 1;            /* the drop-out fill (a strip just starts, on the one) */
        if (p & GP_DRUMS)
            gig_new_drums(), ui_say("GIG: NEW DRUMS", 0);
        if (p & GP_SYNTH)
            gig_new_synth(), ui_say("GIG: NEW SYNTH LINE", 0);
        if (p & GP_BREAK) {
            static const uint8_t ROT[3] = {SQ_STRIP_HATS, SQ_STRIP_BASS, SQ_STRIP_KICK};
            gr.brk_start = cur + 1u;
            gr.brk_ms = now;
            if (!g->strips) {
                gr.strip = 0;
                gr.brk_bars = gig_brk_len(g, 0);
                ui_say("GIG: BREAKDOWN", 0);
            } else {
                gr.strip = ROT[gr.strip_next % 3u];
                gr.strip_next = (uint8_t)((gr.strip_next + 1u) % 3u);
                gr.brk_bars = gig_brk_len(g, gr.strip);
                ui_say(gr.strip == SQ_STRIP_HATS ? "GIG: HATS OUT" : gr.strip == SQ_STRIP_BASS ? "GIG: BASS OUT" :
                       "GIG: KICK OUT", 0);
            }
        }
        if (p & GP_DROP) {
            gr.brk_bars = 0;
            if (gr.strip) {                         /* a strip ends: the part back on the one, nothing else */
                gr.strip = 0;
                ui_say("GIG: BACK IN", 0);
            } else {
                gr.drop_bar = cur + 1u;
                if (g->dropnew)
                    gig_new_drums();
                ui_say("GIG: DROP", 0);
            }
        }
        if (p & GP_END)
            gr.stopping = 1;
    }
    /* 2. plan bar n */
    n = cur + 1u;
    t = now + bm;                                   /* (about when bar n starts) */
    if (gr.brk_bars && n + 1u == gr.brk_start + gr.brk_bars)
        gr.pending = GP_DROP, gr.bar = n;           /* the breakdown's last bar: the drop follows */
    else if (!gr.brk_bars && !gr.stopping && (n + 1u) % P == 0u) {
        gr.pending = gig_decide(n + 1u, t + bm);
        gr.bar = n;
    }
    e = gig_energy(g, t, sq.k.bpm);
    d = e, a = b = e;
    if (gr.brk_bars && n >= gr.brk_start && gr.strip) {   /* a strip: one part out, the energy as the curve has it */
        strip = gr.strip;
        gr.state = GS_STRIP;
    } else if (gr.brk_bars && n >= gr.brk_start) {  /* CLASSIC: kick out, drums down, the build at its end */
        uint32_t end = gr.brk_start + gr.brk_bars, B = gr.brk_bars < 16u ? 4u : 8u;
        uint32_t up = e + 10u > 100u ? 100u : e + 10u;
        kick_off = 1;
        if (B && n + B >= end)
            d = gig_lerp(20u, up, n + B + 1u - end, B), gr.state = GS_BUILD;
        else
            d = 20u, gr.state = GS_BREAK;
        a = b = e * 7u / 10u;
        if (n == gr.brk_start)
            jump = 1;
    } else if (gr.drop_bar && n >= gr.drop_bar && n < gr.drop_bar + P) {
        d = e + 10u > 100u ? 100u : e + 10u;        /* the drop: a phrase over the curve */
        gr.state = GS_DROP;
        if (n == gr.drop_bar)
            jump = 1;
    } else {
        pk = len / 100u * g->peak;
        gr.state = t >= len ? GS_OVER : (g->ending == 1u && t + 2u * P * bm >= len) ? GS_FADE :
                   t < pk * 3u / 10u ? GS_WARM : t < pk * 85u / 100u ? GS_RISE : t < pk + (len - pk) / 2u ? GS_PEAK : GS_COOL;
    }
    bpm = gig_bpm(g, t);
    lock = plat_lock();
    sq.gn.set_d = n >= gr.hand_d;
    if (sq.gn.set_d)
        sq.gn.denergy = gr.d = gig_glide(gr.d, d, jump ? 100u : 4u);
    else
        gr.d = sq.k.denergy;
    sq.gn.set_a = sq.gn.set_b = g->follow && n >= gr.hand_s;
    if (sq.gn.set_a) {
        sq.gn.aen = gr.a = gig_glide(gr.a, a, jump ? 100u : 4u);
        sq.gn.ben = gr.b = gig_glide(gr.b, b, jump ? 100u : 4u);
    } else
        gr.a = sq.k.l[0].energy, gr.b = sq.k.l[1].energy;
    sq.gn.set_bpm = n >= gr.hand_t;
    sq.gn.bpm = gig_glide(sq.k.bpm, bpm, 1u);
    sq.gn.kick_off = (uint8_t)kick_off;
    sq.gn.strip = (uint8_t)strip;
    sq.gn.stop = gr.stopping && n % P == 0u;
    sq.gn.valid = 1;
    plat_unlock(lock);
    if (n < gr.hand_d || n < gr.hand_s || n < gr.hand_t)
        if (gr.state != GS_BREAK && gr.state != GS_BUILD && gr.state != GS_DROP && gr.state != GS_STRIP)
            gr.state = GS_HAND;
}

/* ------------------------------------------------------------------ SLOW EVOLVE
 * Every 16 bars one small detail changes (tk_evolve_one); after four of them they go again, one at a time, until the
 * pattern is itself: away and home in 128 bars, then a different way out. Yours comes first: a pattern you made,
 * varied or recalled since is the new home. Not with EVOLVE (LFO) on, which is the quick version */
static tk_pat_t ev_home TK_BIG;
static struct { uint32_t bar, crc, seed[4]; uint8_t thr[4], k, back; } ev;
static uint32_t ev_crc(void) { return ts_crc32(&ui.cur, (uint32_t)sizeof ui.cur); }
static void ui_evolve_poll(void)
{
    uint32_t bar = gig_bar_now(), i;                /* (the bar being heard) */
    if (!sq.playing || !ui.slowev || sq.k.evolve) {
        ev.crc = 0, ev.bar = bar;
        return;
    }
    if (bar == ev.bar)
        return;
    ev.bar = bar;
    if (bar % 16u != 15u || sq.next_ready)          /* (made in the bar before, heard on the one) */
        return;
    if (!ev.crc || ev.crc != ev_crc())
        ev_home = ui.cur, ev.k = ev.back = 0;
    if (!ev.back) {
        ev.seed[ev.k] = ui_newseed();
        ev.thr[ev.k] = (uint8_t)(25u + sq.k.denergy * 230u / 100u);
        if (++ev.k >= 4u)
            ev.back = 1;
    } else if (--ev.k == 0u)
        ev.back = 0;
    ui.cur = ev_home;
    for (i = 0; i < ev.k; i++)
        tk_evolve_one(&ui.cur, ev.seed[i], ev.thr[i]);
    ev.crc = ev_crc();
    ui_commit(2);
}

/* ------------------------------------------------------------------ SYNTH MOVES
 * NYX FILTER: CC 1 on SYN A's channel, 0 .. RANGE % of 127; the Nyx turns it into 0-5 V on its MOD jack, patched to
 * CUT it opens the filter over where the CUTOFF knob sits. It follows SYN A's energy (K3), breathing a little over
 * 16 bars; in a GIG it closes for a breakdown, opens through the build-up and stands wide open for the drop.
 * ACID MOVES (a GIG only): the T-8 takes no controller messages (its MIDI chart), so its acid comes from the notes:
 * accents and slides thin out for the warm-up, rise with the night, slide long in a breakdown, pile up through the
 * build-up, and hit on every note in the drop. Its filter is yours: the screen says when to open it. */
static void ui_moves_poll(void)
{
    uint32_t lvl, st = gr.live ? gr.state : GS_OFF, acc = 0, sld = 0;
    int32_t breath = 0;
    sq.cc1_on = ui.nyxf;
    sq.ntsmv_on = ui.ntsmv;
    sq.nts_ch = (uint8_t)ui_nts_ch();              /* (the GIG rules can be loaded or reset anywhere) */
    sq.nts_oct = (int8_t)ui_nts_oct();
    lvl = sq.k.l[0].energy;
    switch (st) {
    case GS_BREAK: lvl = 25u; break;
    case GS_BUILD: lvl = gr.d; break;
    case GS_DROP: lvl = 100u; break;
    default: {
        uint32_t ph = (sq.ds / 16u) % 16u;          /* a triangle over 16 bars, -8 .. +8 % */
        breath = (int32_t)(ph < 8u ? ph : 16u - ph) * 2 - 8;
        break;
    }
    }
    {
        int32_t v = (int32_t)lvl + breath + (int32_t)sq_ten() * 35 / 100;   /* (TENSION opens it too) */
        v = v < 0 ? 0 : v > 100 ? 100 : v;
        sq.cc1_target = (uint8_t)((uint32_t)v * ui_nyx_range() * 127u / 10000u);
    }
    if (ui.acid && gr.live) {
        switch (st) {
        case GS_WARM: acc = 0, sld = 0; break;
        case GS_RISE: acc = 25, sld = 20; break;
        case GS_PEAK: acc = 60, sld = 40; break;
        case GS_COOL: acc = 20, sld = 30; break;
        case GS_FADE: case GS_OVER: acc = 0, sld = 20; break;
        case GS_BREAK: acc = 0, sld = 90; break;
        case GS_BUILD: {
            uint32_t p = gr.d > 20u ? (gr.d - 20u) * 100u / 80u : 0u;
            acc = 40u + p * 16u / 10u, sld = 30u + p;
            break;
        }
        case GS_DROP: acc = 200, sld = 100; break;
        default: acc = sq.acid_acc, sld = sq.acid_sld; break;   /* YOUR HANDS: as it was */
        }
    }
    sq.acid_acc = (uint8_t)(acc > 254u ? 254u : acc);
    sq.acid_sld = (uint8_t)(sld > 254u ? 254u : sld);
    if (st != ui.cue_state) {                       /* the moments a hand on the synths makes the difference */
        if (st == GS_DROP)
            sq.cc1_jump = 1;
        if (ui.acid && st == GS_BUILD)
            ui_say("T-8: OPEN CUTOFF", 0);
        else if (ui.acid && st == GS_DROP && ui.cue_state == GS_BUILD)
            ui_say("DROP: T-8 CUTOFF BACK", 0);
        ui.cue_state = (uint8_t)st;
    }
}

/* ------------------------------------------------------------------ input */
static void ui_knob(uint8_t *v, int32_t d, int32_t step, int32_t lo, int32_t hi, const char *name)
{
    char b[8];
    if (!d)
        return;
    *v = (uint8_t)ui_clampi((int32_t)*v + d * step, lo, hi);
    fmt_int(b, *v);
    ui_say(name, b);
    ui.tbar = (int8_t)((*v - lo) * 100 / (hi - lo));
}

/* K3 / K4: both synths at once, one value (0 energy, 1 probability) */
static void ui_knob2(uint32_t which, int32_t d, const char *name)
{
    uint8_t *a = which ? &sq.k.l[0].prob : &sq.k.l[0].energy, *c = which ? &sq.k.l[1].prob : &sq.k.l[1].energy;
    if (!d)
        return;
    ui_knob(a, d, 2, 0, 100, name);
    *c = *a;
}

static void ui_tap(void)                            /* tap tempo: the average of the last taps */
{
    uint32_t now = plat_ms();
    if (ui.ntap && now - ui.tap_ms[(ui.ntap - 1u) % 4u] > 2000u)
        ui.ntap = 0;
    ui.tap_ms[ui.ntap % 4u] = now;
    ui.ntap++;
    if (ui.ntap >= 2u) {
        uint32_t n = ui.ntap > 4u ? 4u : ui.ntap, span = now - ui.tap_ms[(ui.ntap - n) % 4u];
        uint32_t bpm = 60000u * (n - 1u) / (span ? span : 1u);
        char b[8];
        sq.k.bpm = (uint8_t)ui_clampi((int32_t)bpm, 80, 160);
        fmt_int(b, sq.k.bpm);
        ui_say("TEMPO ", b);
    }
}

static void ui_play_button(void)
{
    if (sq.playing) {
        if (ui.hstop == 1u || (ui.hstop == 0u && (gr.live || sq.rec))) {   /* HOLD TO STOP: a tap never ends the set */
            ui.stop_arm = 1;
            ui.stop_t0 = plat_ms();
            ui_say("HOLD TO STOP", 0);
            ui.tbar = 0;
        } else
            sq.req_stop = 1;
    } else {
        if (ui.gig.on) {
            gig_start();
            ui_say("GIG STARTS", 0);
        }
        if (ui.out.test || sq.learn || sq.slearn)   /* PLAY ends a test */
            ui.out.test = 0, sq.learn = 0, sq.slearn = 0, ui_apply_out();
        sq.req_start = 1;
    }
    ui.dirty = 1;
}
static void ui_bass_kill(int on)                    /* ARP held: the kick and the T-8 out at once */
{
    if (on) {
        uint32_t f = plat_lock();
        sq.bkill = 1;
        if (sq.playing)
            sq_mel_release(1, sq.next_q8, 0);       /* (its note stops now) */
        plat_unlock(f);
        ui_say("BASS KILL", 0);
    } else if (sq.bkill == 1u) {
        sq.bkill = sq.playing ? 2u : 0u;            /* let go: back on the next bar's one */
        ui.dirty = 1;
    }
}
static void ui_stop_poll(uint32_t down)             /* HOLD TO STOP: a second of PLAY held */
{
    uint32_t el = plat_ms() - ui.stop_t0;
    if (!ui.stop_arm)
        return;
    if (!((down >> MB_PLAY) & 1u) || !sq.playing) {
        ui.stop_arm = 0;
        if (sq.playing)
            ui_say("STILL PLAYING", 0);
    } else if (el >= 1000u) {
        ui.stop_arm = 0;
        sq.req_stop = 1;
        ui_say("STOPPED", 0);
    } else {
        ui.tbar = (int8_t)(el / 10u);
        ui.toast_ms = plat_ms();
        ui.dirty = 1;
    }
}
static void ui_tail(void);
static int ui_toast_on(void);
#include "tk_rec.inc"
#include "tk_rec_mode.inc"

static void ui_input(void)
{
    if (sq.rec && ui.page != 4u && ui.page != 5u) { /* REC: its own panel (tk_rec.inc) */
        ui_stop_poll(plat_btn_down());
        rc_input(plat_btn_down());
        ui_tail();
        return;
    }
    uint32_t rel, pr = plat_btn_edges(&rel), keys = plat_note_edges(), down = plat_btn_down(), i;
    if (ui.page == 5u) {                            /* power-on: GEN or REC */
        rc_choice_input(pr);
        ui_tail();
        return;
    }
    if (ui.page == 4u) {                            /* a set to resume: PLAY or HOME, nothing else */
        for (i = 0; i < 7u; i++)
            (void)plat_enc(i);
        if ((pr >> MB_PLAY) & 1u)
            ui_offer_resume();
        else if ((pr >> MB_HOME) & 1u)
            ui_offer_drop();
        ui.dirty = 1;
        return;
    }
    ui_stop_poll(down);
    int32_t d;
    /* encoders */
    if (ui.page == 1) {                             /* GLO: SELECT moves, ALGORITHM changes (the K knobs stay) */
        d = plat_enc(ME_SELECT);
        if (d)
            ui.glo_row = (uint8_t)ui_clampi((int32_t)ui.glo_row + d, 0, G_N - 1), ui.dirty = 1;
        d = plat_enc(ME_ALGO);
        if (d)
            ui_glo_change(ui.glo_row, d), ui.dirty = 1;
        if (sq.rec)
            return;                                 /* (MODE: REC from here on) */
    } else {
        tk_lane_t *L = &sq.k.l[ui.focus];
        d = plat_enc(ME_SELECT);
        if (d) {
            L->div = (uint8_t)ui_clampi((int32_t)L->div + d, 0, TK_NDIV - 1);
            ui_say(ui.focus ? "B DIVISION " : "A DIVISION ", (sq.k.trip ? TK_DIV_NAME_T : TK_DIV_NAME)[L->div]);
        }
        d = plat_enc(ME_ALGO);
        if (d) {
            char b[8];
            L->len = (uint8_t)ui_clampi((int32_t)L->len + d, 0, TK_MLEN_AUTO);   /* (past 64: AUTO) */
            if (L->len == TK_MLEN_AUTO) {
                str_cpy(b, "AUTO ", 8);
                fmt_int(b + 5, (int32_t)sq_mlen(ui.focus));
            } else
                fmt_int(b, TK_MLENS[L->len]);
            ui_say(ui.focus ? "B STEPS " : "A STEPS ", b);
        }
    }
    {   /* K1, K3 and PRESETS during a GIG: that part is yours for KNOB TAKEOVER */
        int32_t dt = plat_enc(ME_PRESET), d1 = plat_enc(ME_K1), d3 = plat_enc(ME_K3);
        if (gr.live) {
            uint32_t until = gig_hand_until(gig_bar_now());
            if (dt)
                gr.hand_t = until;
            if (d1)
                gr.hand_d = until;
            if (d3)
                gr.hand_s = until;
        }
        ui_knob(&sq.k.bpm, dt, 1, 80, 160, "TEMPO ");
        ui_knob(&sq.k.denergy, d1, 2, 0, 100, "DRUM ENERGY ");
        ui_knob2(0, d3, "SYN ENERGY ");             /* K3, K4: both synths, always the same */
    }
    if (ui.seq_down) {                              /* SEQ held + K2: TENSION, reached slowly (tk_seq.c) */
        int32_t dk = plat_enc(ME_K2);
        uint8_t v = sq.ten_t;
        if (dk) {
            ui.seq_used = 1;
            ui_knob(&v, dk, 5, 0, 100, ui_clampi((int32_t)v + dk * 5, 0, 100) > (int32_t)sq_ten() ? "TENSION UP " :
                    "TENSION DOWN ");
            sq.ten_t = v;
        }
    } else
        ui_knob(&sq.k.dprob, plat_enc(ME_K2), 2, 0, 100, "DRUM PROB ");
    ui_knob2(1, plat_enc(ME_K4), "SYN PROB ");

    /* hold-modifiers */
    if ((pr >> MB_SCL) & 1u)
        ui.scl_down = 1, ui.scl_used = 0;
    if ((pr >> MB_SAVE) & 1u)
        ui.save_down = 1, ui.save_used = 0;
    if ((pr >> MB_FX) & 1u)
        sq.fill = 1, ui.dirty = 1;
    if ((rel >> MB_FX) & 1u)
        sq.fill = 0, ui.dirty = 1;

    /* keys */
    for (i = 0; i < 27u && keys; i++) {
        uint32_t k;
        if (!((keys >> i) & 1u))
            continue;
        if (ui.scl_down) {                          /* SCL held: the key is the root */
            sq.k.root = (uint8_t)((KEY_NOTE0 + i) % 12u);
            ui.scl_used = 1;
            ui_say("ROOT ", TK_NOTE_NAME[sq.k.root]);
            continue;
        }
        for (k = 0; k < 16u; k++)
            if (WHITE[k] == i) {
                if (k < 8u)
                    ui_dice_voice(k);
                else {
                    sq.k.mutes ^= (uint8_t)(1u << (k - 8u));
                    ui_say(TK_VOICE_NAME[k - 8u], (sq.k.mutes >> (k - 8u)) & 1u ? " MUTED" : " ON");
                }
            }
        for (k = 0; k < 11u; k++)
            if (BLACK[k] == i) {
                if (k < TK_NSTYLE) {            /* left to right: the most chill to the hardest */
                    uint32_t st = TK_KEY_STYLE[k], now = plat_ms();
                    if (gr.live && !ui.sguard && st != ui.cur.style &&
                        !(ui.style_arm == k + 1u && now - ui.style_t0 < 2000u)) {
                        ui.style_arm = (uint8_t)(k + 1u);   /* in a GIG: the same key again within 2 s */
                        ui.style_t0 = now;
                        ui_say("PRESS AGAIN ", TK_STYLE_NAME[st]);
                    } else {
                        ui.style_arm = 0;
                        ui_style(st);
                    }
                }
                else if (k == 10u) {            /* key 11: HIGH ENERGY */
                    sq.drive ^= 1u;
                    ui_say("HIGH ENERGY ", sq.drive ? "ON" : "OFF");
                }
            }
    }

    /* buttons */
    if ((pr >> MB_SEQ) & 1u)
        ui.seq_down = 1, ui.seq_used = 0;
    if (((pr >> MB_PLAY) & 1u) && ui.seq_down) {   /* SEQ held: PLAY taps the tempo */
        pr &= ~(1u << MB_PLAY);
        ui.seq_used = 1;
        ui_tap();
    }
    if ((pr >> MB_PLAY) & 1u)
        ui_play_button();
    if ((pr >> MB_OCTDN) & 1u)
        ui_dice_drums();
    if ((pr >> MB_OCTUP) & 1u)
        ui_dice_melody();
    if (((pr >> MB_HOME) & 1u) && ui.seq_down)      /* SEQ held + HOME: a new track begins (THE LINE) */
        ui.seq_used = 1, tl_restart();
    else if ((pr >> MB_HOME) & 1u)
        ui_undo();
    if ((pr >> MB_EDIT) & 1u)
        ui_vary();
    if (((pr >> MB_ARP) & 1u) && ui.seq_down) {     /* SEQ held + ARP: which synth the synth controls act on */
        pr &= ~(1u << MB_ARP);
        ui.seq_used = 1;
        ui.focus ^= 1u;
        ui_say(ui.focus ? "FOCUS SYN B" : "FOCUS SYN A", 0);
    }
    if ((pr >> MB_ARP) & 1u)
        ui_bass_kill(1);
    if ((rel >> MB_ARP) & 1u)
        ui_bass_kill(0);
    if ((pr >> MB_ENV) & 1u) {
        tk_lane_t *L = &sq.k.l[ui.focus];
        L->gate = (uint8_t)((L->gate + 1u) & 3u);
        ui_say(ui.focus ? "B GATE " : "A GATE ", TK_GATE_NAME[L->gate]);
    }
    if ((pr >> MB_LFO) & 1u) {
        sq.k.evolve ^= 1u;
        ui_say("EVOLVE ", sq.k.evolve ? "ON" : "OFF");
    }
    if ((pr >> MB_GLO) & 1u) {
        ui.page = ui.page == 1u ? 0u : 1u, ui.dirty = 1;
        if (ui.page != 1u)
            sq.learn = 0, sq.slearn = 0;            /* leaving GLO ends DRM1 LEARN and SYNTH LEARN */
    }
    if ((pr >> MB_REC) & 1u) {
        ui.page = ui.page == 3u ? 0u : 3u, ui.dirty = 1;
        if (ui.page == 3u)
            tt_reset();
    }
    if ((rel >> MB_SEQ) & 1u) {
        if (!ui.seq_used) {
            sq.k.trip ^= 1u;
            ui_say("SYNTH TRIPLETS ", sq.k.trip ? "ON" : "OFF");
        }
        ui.seq_down = 0;
    }
    if ((rel >> MB_SCL) & 1u) {
        if (!ui.scl_used) {
            tk_lane_t *L = &sq.k.l[ui.focus];
            L->mute ^= 1u;
            ui_say(ui.focus ? "SYN B " : "SYN A ", L->mute ? "MUTED" : "ON");
        }
        ui.scl_down = 0;
    }
    if ((rel >> MB_SAVE) & 1u) {
        if (!ui.save_used) {
            if (!plat_playing_save_ok())
                ui_say("STOP TO SAVE", 0);
            else
                ui_say(ui_save() == 0 ? "SAVED" : "SAVE FAILED", 0);
        }
        ui.save_down = 0;
    }
    ui_tail();
}
/* what every pass does, whatever the mode */
static void ui_tail(void)
{
    {   /* the tuner: the held root while stopped, a measure of what the synth in focus plays */
        uint32_t l = ui.focus, note, seq, t;
        sq.tune_lane = (uint8_t)l;
        sq.tune_req = (uint8_t)(ui.page == 3u ? ui_lane_root(l) : 0u);
        plat_tune_view(l, &note, &seq, &t);
        if (ui.page == 3u)
            tt_poll(note, seq, t);
    }
    if (!sq.rec) {
        gig_poll();
        ui_evolve_poll();                           /* (after the GIG: its changes come first) */
    }
    ui_moves_poll();
    tl_poll();
    ui_rescue_poll();
    lg_poll();
    if (sq.rec)
        rc_bank_poll();
    if (sq.sc_done) {                               /* SOUNDCHECK ran through */
        sq.sc_done = 0;
        ui.out.test = 0;
        ui_say("SOUNDCHECK DONE", 0);
    }
    if (sq.evolve_req && !sq.rec) {                            /* the sequencer's 8 bars: a light variation */
        sq.evolve_req = 0;
        ui_push_undo();
        tk_vary(&ui.cur, ui_newseed(), 2);
        ui_commit(1);
    }
}

/* ------------------------------------------------------------------ LEDs */
static void rc_leds(void);
static void ui_leds(void)
{
    uint32_t k, now = plat_ms();
    uint8_t f = sq.flash;
    if (f) {
        sq.flash = 0;
        ui.flashed |= f;
        ui.flash_ms = now;
        if (ui.page == 1u && ui.out.test >= 2u)
            ui.dirty = 1;                           /* DRUM CHECK: show the drum that should sound now */
    }
    if (now - ui.flash_ms > 60u)
        ui.flashed = 0;
    for (k = 0; k < 8u; k++) {
        plat_led(14u + WHITE[k], (ui.flashed >> k) & 1u);                  /* drums: flash on their hits */
        plat_led(14u + WHITE[8u + k], (sq.k.mutes >> k) & 1u);             /* mutes: lit = muted */
    }
    if (sq.rec || ui.page == 5u) {
        rc_leds();
        return;
    }
    for (k = 0; k < TK_NSTYLE; k++)
        plat_led(14u + BLACK[k], ui.cur.style == TK_KEY_STYLE[k]);
    for (k = TK_NSTYLE; k < 10u; k++)
        plat_led(14u + BLACK[k], 0);
    plat_led(14u + BLACK[10], sq.drive);            /* key 11: HIGH ENERGY */
    plat_led(MB_PLAY, sq.playing && ((sq.ds & 3u) < 2u));
    plat_led(MB_ARP, sq.bkill != 0u);
    plat_led(MB_SCL, sq.k.l[ui.focus].mute);
    plat_led(MB_REC, ui.page == 3u);
    plat_led(MB_LFO, sq.k.evolve);
    plat_led(MB_FX, sq.fill);
    plat_led(MB_GLO, ui.page == 1u);
    plat_led(MB_SEQ, sq.k.trip);
}

/* ------------------------------------------------------------------ screen: 240 x 240 on 1.54 inches
 * The FM-1's screen is about 28 mm square: a pixel is 0.115 mm, a quarter of a 128 x 64 groovebox OLED's. So the
 * pages borrow that OLED's grammar, not its sizes: few things per page, each big enough to read at arm's length.
 *   - three bold faces (tk_fonts.h): 16 px (caps 1.3 mm) for labels, 24 px (2 mm) for names and values, 32 px
 *     (2.5 mm) for the one number that matters; nothing smaller carries words;
 *   - one light colour on black (GLO SCREEN: white, amber, red), inverted rounded tabs for what is chosen;
 *   - a header on every page: where you are on the left, the tempo (or the page's key fact) on the right;
 *   - the knobs' boxes in the order of K1 K2 K3 K4 under the screen; turning one opens a big pop-up with its
 *     name, value and a bar; messages are pop-ups too;
 *   - menus as a short list with the chosen row inverted and an inspector under it: the value large, what it does
 *     in two lines. */
#include "tk_fonts.h"
static uint16_t tk_ink, tk_bg, tk_dimc;
#define TK_DIM tk_dimc
static uint16_t tk_mix(uint32_t num)                /* num/8 ink over the background */
{
    uint32_t r = ((tk_ink >> 11) * num + (tk_bg >> 11) * (8u - num)) / 8u;
    uint32_t g = (((tk_ink >> 5) & 63u) * num + ((tk_bg >> 5) & 63u) * (8u - num)) / 8u;
    uint32_t b = ((tk_ink & 31u) * num + (tk_bg & 31u) * (8u - num)) / 8u;
    return (uint16_t)((r << 11) | (g << 5) | b);
}
static uint16_t tk_mid(void) { return tk_mix(5); }
/* the bold faces: k times, the caps' top at y */
static uint32_t tk_gap(const tk_font_t *f, uint32_t k) { return (f->h >= 19u ? 2u : 1u) * k; }
static int32_t tk_tw(const tk_font_t *f, uint32_t k, const char *s)
{
    int32_t w = 0;
    for (; *s; s++) {
        uint32_t c = (uint8_t)*s;
        if (c < 32u || c > 126u)
            continue;
        w += (int32_t)(f->w[c - 32u] * k + tk_gap(f, k));
    }
    return w ? w - (int32_t)tk_gap(f, k) : 0;
}
static int32_t tk_t(int32_t x, int32_t y, const tk_font_t *f, uint32_t k, const char *s, uint16_t col)
{
    for (; *s; s++) {
        uint32_t c = (uint8_t)*s, r, w;
        const uint16_t *R;
        if (c < 32u || c > 126u)
            continue;
        w = f->w[c - 32u];
        R = f->rows + (c - 32u) * f->h;
        for (r = 0; r < f->h; r++) {
            uint32_t bits = R[r], cx = 0;
            while (cx < w) {                        /* runs of lit pixels */
                uint32_t x0;
                if (!((bits >> (w - 1u - cx)) & 1u)) {
                    cx++;
                    continue;
                }
                x0 = cx;
                while (cx < w && ((bits >> (w - 1u - cx)) & 1u))
                    cx++;
                cv_rect(x + (int32_t)(x0 * k), y + (int32_t)(r * k), (int32_t)((cx - x0) * k), (int32_t)k, col);
            }
        }
        x += (int32_t)(w * k + tk_gap(f, k));
    }
    return x;
}
static void tk_tc(int32_t cx, int32_t y, const tk_font_t *f, uint32_t k, const char *s, uint16_t col)
{
    tk_t(cx - tk_tw(f, k, s) / 2, y, f, k, s, col);
}
static void tk_tr(int32_t rx, int32_t y, const tk_font_t *f, uint32_t k, const char *s, uint16_t col)
{
    tk_t(rx - tk_tw(f, k, s), y, f, k, s, col);
}
/* a rounded box (the corners cut by a pixel or two), filled or framed */
static void tk_rbox(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t c)
{
    cv_rect(x + 2, y, w - 4, h, c);
    cv_rect(x + 1, y + 1, 1, h - 2, c);
    cv_rect(x + w - 2, y + 1, 1, h - 2, c);
    cv_rect(x, y + 2, 1, h - 4, c);
    cv_rect(x + w - 1, y + 2, 1, h - 4, c);
}
static void tk_rframe(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t c)
{
    cv_rect(x + 2, y, w - 4, 1, c);
    cv_rect(x + 2, y + h - 1, w - 4, 1, c);
    cv_rect(x, y + 2, 1, h - 4, c);
    cv_rect(x + w - 1, y + 2, 1, h - 4, c);
    cv_rect(x + 1, y + 1, 1, 1, c);
    cv_rect(x + w - 2, y + 1, 1, 1, c);
    cv_rect(x + 1, y + h - 2, 1, 1, c);
    cv_rect(x + w - 2, y + h - 2, 1, 1, c);
}
/* an inverted tab with a word in it (16 or 24 px face); returns its width */
static int32_t tk_tab(int32_t x, int32_t y, const tk_font_t *f, const char *s, int inv)
{
    int32_t w = tk_tw(f, 1, s) + (f->h >= 19u ? 12 : 10), h = (int32_t)f->cap + (f->h >= 19u ? 9 : 7);
    if (inv)
        tk_rbox(x, y, w, h, tk_ink);
    else
        tk_rframe(x, y, w, h, tk_ink);
    tk_t(x + (f->h >= 19u ? 6 : 5), y + (f->h >= 19u ? 5 : 4), f, 1, s, inv ? tk_bg : tk_ink);
    return w;
}
/* the old small faces stay for the few places that only need a mark (no words) */
static void ui_text(int32_t x, int32_t y, uint32_t sc, const char *s, uint16_t c)
{
    tk_t(x, y, sc <= 1u ? &TK_B16 : &TK_B24, 1, s, c);
}
static int32_t ui_textw(uint32_t sc, const char *s) { return tk_tw(sc <= 1u ? &TK_B16 : &TK_B24, 1, s); }
static int ui_toast_on(void)                        /* (shorter in REC: the grid under it is what you play on) */
{
    return ui.toast[0] && plat_ms() - ui.toast_ms < (sq.rec && !ui.thint ? 900u : 1500u);
}

/* the pop-up: a framed card in the middle; a knob's shows its name, its value big and a bar. oy: the strip's
 * offset (it is drawn into each strip that holds part of it) */
static void ui_popup(int32_t oy)
{
    char t[24], v[24];
    uint32_t i, n;
    int32_t y = (ui.page ? 66 : 82) + oy, h = 108;    /* (the main page: under THE LINE, which stays in sight) */
    const tk_font_t *fv;
    if (!ui_toast_on())
        return;
    n = ui.tsplit < str_len(ui.toast) ? ui.tsplit : 0u;
    for (i = 0; i < n && i < sizeof t - 1u; i++)
        t[i] = ui.toast[i];
    while (i && t[i - 1u] == ' ')
        i--;
    t[i] = 0;
    str_cpy(v, ui.toast + n, sizeof v);
    if (!n) {                                       /* a message alone: split it on a space if it is long */
        int32_t cut = -1;
        if (tk_tw(&TK_B24, 1, v) > 208) {
            for (i = 0; v[i]; i++)
                if (v[i] == ' ' && tk_tw(&TK_B24, 1, v) / 2 >= 0 && i <= str_len(v) / 2u + 3u)
                    cut = (int32_t)i;
        }
        if (cut > 0) {
            for (i = 0; i < (uint32_t)cut; i++)
                t[i] = v[i];
            t[cut] = 0;
            str_cpy(v, ui.toast + cut + 1, sizeof v);
        } else
            t[0] = 0;
    }
    fv = tk_tw(&TK_B32, 1, v) <= 208 && n ? &TK_B32 : tk_tw(&TK_B24, 1, v) <= 208 ? &TK_B24 : &TK_B16;
    cv_rect(10, y - 2, 220, h + 4, tk_bg);
    tk_rbox(12, y, 216, h, tk_ink);
    tk_rbox(14, y + 2, 212, h - 4, tk_bg);
    tk_rframe(17, y + 5, 206, h - 10, tk_mix(3));
    if (t[0]) {
        tk_tc(120, y + 18, &TK_B24, 1, t, tk_ink);
        tk_tc(120, y + (ui.tbar >= 0 ? 48 : ui.thint ? 46 : 56), fv, 1, v, tk_ink);
        if (ui.thint)
            tk_tc(120, y + 80, &TK_B16, 1, ui.thint, tk_mid());
    } else
        tk_tc(120, y + h / 2 - (int32_t)fv->cap / 2, fv, 1, v, tk_ink);
    if (ui.tbar >= 0) {                             /* the knob's place */
        cv_rect(32, y + 82, 176, 8, tk_mix(2));
        cv_rect(32, y + 82, 176 * ui.tbar / 100, 8, tk_ink);
    }
}

/* ---- the main page */
static void ui_main_header(int32_t oy)
{
    char b[12];
    int32_t x, w;
    int pend = sq.next_ready == 2u && ((plat_ms() / 200u) & 1u);
    /* the pattern number tab, the style's name (blinking while a change waits for the bar) */
    fmt_int(b, (int32_t)((ui_npat + 1u) % 100u));
    if ((ui_npat + 1u) % 100u < 10u)
        b[1] = b[0], b[0] = '0', b[2] = 0;
    x = tk_tab(0, 2 + oy, &TK_B16, b, 1) + 6;
    tk_t(x, 3 + oy, &TK_B24, 1, TK_STYLE_NAME[(sq.next_ready == 2u ? sq.next.style : sq.pat.style) % TK_NSTYLE],
         pend ? tk_mix(3) : tk_ink);
    x += tk_tw(&TK_B24, 1, TK_STYLE_NAME[(sq.next_ready == 2u ? sq.next.style : sq.pat.style) % TK_NSTYLE]);
    /* the tempo bar: play state and BPM, inverted */
    fmt_int(b, sq.k.bpm);
    w = tk_tw(&TK_B24, 1, b) + 30;
    if (sq.drive) {                                 /* HIGH ENERGY: an inverted HI tab left of the tempo (when it fits) */
        int32_t hw = tk_tw(&TK_B16, 1, "HI") + 10;
        if (x + 4 < 240 - w - 4 - hw)
            tk_tab(240 - w - 4 - hw, 2 + oy, &TK_B16, "HI", 1);
    }
    tk_rbox(240 - w, oy, w, 27, tk_ink);
    tk_tr(236, 5 + oy, &TK_B24, 1, b, tk_bg);
    x = 240 - w + 6;
    if (sq.playing) {
        uint32_t k;
        for (k = 0; k < 7u; k++)
            cv_rect(x + (int32_t)k, 6 + (int32_t)k + oy, 1, 15 - 2 * (int32_t)k, tk_bg);
    } else
        cv_rect(x, 8 + oy, 11, 11, tk_bg);
}
/* the trig grid, 16 steps a row, the eight drums top (kick) to bottom (clap): a solid trig plays, a hatched one
 * is soft, an outlined one waits for more energy, a dash is an empty step; the playing step's column is lit */
static void ui_main_grid(int32_t oy)
{
    if (!sq.playing)
        sq_auto_lengths();                          /* (stopped: AUTO shows the pattern in hand) */
    uint32_t v, s, dl = sq_dlen(), pages = dl > 16u ? dl / 16u : 1u, cols = dl > 16u ? 16u : dl;
    uint32_t cw = 236u / cols, bw = cw > 4u ? cw - 3u : cw, here = sq.ds ? (sq.ds - 1u) % dl : 0u;
    uint32_t page = sq.playing ? here / 16u : 0u;   /* longer than a bar: the bar playing, as a page of 16 */
    uint32_t kthr = sq.k.denergy >= 50u ? 255u : sq.k.denergy * 255u / 50u, thr = 25u + sq.k.denergy * 230u / 100u;
    int32_t gy = 34 + oy, gx = 2 + (int32_t)(236u - cw * cols) / 2;
    if (sq.drive && !sq.gig_kick_off)
        kthr = thr = 255u;                          /* HIGH ENERGY: every trig plays (as tk_seq.c) */
    if (pages > 1u) {                               /* the page bar: which of the loop's bars this is */
        uint32_t i, pw = 236u / pages;
        for (i = 0; i < pages; i++)
            cv_rect(2 + (int32_t)(i * pw), 29 + oy, (int32_t)pw - 3, 2, i == page ? tk_ink : tk_mix(2));
    }
    if (sq.playing)
        tk_rbox(gx + (int32_t)((here % cols) * cw) - 1, gy - 2, (int32_t)bw + 2, 8 * 12 + 1, tk_mix(2));
    for (v = 0; v < TK_NV; v++) {
        const tk_dtrk_t *t = &sq.pat.d[v];
        uint32_t len = t->len && t->len < dl ? t->len : dl;
        int32_t y = gy + (int32_t)v * 12;
        int muted = (sq.k.mutes >> v) & 1u;
        for (s = 0; s < cols; s++) {
            uint32_t at = page * 16u + s;
            const tk_dstep_t *st;
            int32_t xs = gx + (int32_t)(s * cw);
            if (at >= dl)
                continue;
            at %= len;                              /* a track with a loop of its own wraps inside the page */
            st = &t->s[at];
            if (st->vel) {
                uint32_t live = !muted && st->prio <= (v == V_KICK ? kthr : thr);
                if (muted)
                    cv_rect(xs, y, (int32_t)bw, 9, tk_mix(2));
                else if (live && st->vel >= 72u)
                    tk_rbox(xs, y, (int32_t)bw, 9, tk_ink);
                else if (live)
                    cv_dither(xs, y, (int32_t)bw, 9, tk_ink);
                else
                    tk_rframe(xs, y, (int32_t)bw, 9, tk_mix(4));
            } else if (bw >= 5u)
                cv_rect(xs + (int32_t)bw / 2 - 1, y + 4, 3, 1, (s & 3u) ? tk_mix(2) : tk_mix(4));
        }
    }
}
/* one synth line as a small roll, its tab at the left (inverted: the synth the knobs and keys act on) */
static void ui_main_lane(uint32_t l, int32_t y, int32_t h)
{
    const tk_lane_t *L = &sq.k.l[l];
    uint32_t len = sq_mlen(l), s, cols = len > 16u ? 16u : len, cw = 216u / cols;
    uint32_t page = len > 16u && sq.playing ? sq.pos_m[l] / 16u : 0u;   /* longer than a bar: the bar playing */
    uint32_t e255 = L->energy * 255u / 100u, thr = 25u + L->energy * 230u / 100u;
    int foc = ui.focus == l;
    if (foc)
        tk_rbox(0, y, 20, h, tk_ink);
    else
        tk_rframe(0, y, 20, h, tk_mix(4));
    tk_tc(10, y + h / 2 - 5, &TK_B16, 1, L->mute ? "M" : l ? "B" : "A", foc ? tk_bg : tk_ink);
    for (s = 0; s < cols; s++) {
        const tk_mstep_t *m = &sq.pat.m[l][(page * 16u + s) % len];
        int32_t x = (int32_t)(24u + s * cw), yy, w = (int32_t)cw - 2;
        if (w < 1)
            w = 1;
        if (sq.playing && page * 16u + s == sq.pos_m[l])
            cv_rect(x - 1, y, w + 2, h, tk_mix(2));
        if (!m->on)
            continue;
        yy = y + h - 5 - ((int32_t)m->deg + 7 * (m->oct + (m->jmp <= e255 ? 1 : 0))) * (h - 6) / 16;
        if (yy < y + 1)
            yy = y + 1;
        if (yy > y + h - 5)
            yy = y + h - 5;
        if (m->prio <= thr && !L->mute)
            cv_rect(x, yy, w, 4, tk_ink);
        else
            cv_rect(x, yy + 1, w, 2, tk_mix(3));
    }
}
static void ui_clock(char *b, uint32_t ms)         /* "1:23:45" */
{
    uint32_t s = ms / 1000u;
    fmt_int(b, (int32_t)(s / 3600u));
    str_cpy(b + str_len(b), (s / 60u) % 60u < 10u ? ":0" : ":", 3);
    fmt_int(b + str_len(b), (int32_t)((s / 60u) % 60u));
    str_cpy(b + str_len(b), s % 60u < 10u ? ":0" : ":", 3);
    fmt_int(b + str_len(b), (int32_t)(s % 60u));
}
static void ui_mmss(char *b, uint32_t ms)           /* "2:05" */
{
    uint32_t s = (ms + 999u) / 1000u;
    fmt_int(b, (int32_t)(s / 60u));
    str_cpy(b + str_len(b), s % 60u < 10u ? ":0" : ":", 3);
    fmt_int(b + str_len(b), (int32_t)(s % 60u));
}
/* what the set does next, and in how long: "DROP 0:12" */
static void gig_next_text(char *b)
{
    const tk_gig_t *g = &ui.gig;
    uint32_t now = gig_now_ms(), bm = gig_bar_ms(sq.k.bpm), cur = gig_bar_now(), best = 0xFFFFFFFFu, w;
    const char *what = "";
    if (gr.brk_bars) {
        uint32_t end = gr.brk_start + gr.brk_bars;
        best = end > cur ? (end - cur - 1u) * bm + bm - (now % bm) : 0u, what = gr.strip ? "BACK " : "DROP ";
    } else {
        uint32_t len = gig_len_ms(g);
        if (g->brk && (w = gr.brk_ms + g->brk * 60000u) < best) {
            if (w < 5u * 60000u)
                w = 5u * 60000u;
            best = w, what = "BREAK ";
        }
        if (g->drums && (w = gr.drums_ms + g->drums * 60000u) < best)
            best = w, what = "DRUMS ";
        if (g->synth && (w = gr.synth_ms + g->synth * 60000u) < best)
            best = w, what = "SYNTH ";
        if (len < best || (g->ending && len <= best))
            best = len, what = g->ending ? "END " : "TIME ";
        best = best > now ? best - now : 0u;
    }
    str_cpy(b, what, 8);
    ui_mmss(b + str_len(b), best);
}
/* GIG: where the lines are, the set's clock, its part of the night, the bar, what comes next */
static void ui_main_gig(int32_t y0)
{
    const tk_gig_t *g = &ui.gig;
    uint32_t len = gig_len_ms(g), now = gig_now_ms(), x, pk = len / 100u * g->peak;
    char b[28];
    if (!gr.live) {
        tk_tab(0, y0, &TK_B16, "GIG", 1);
        ui_hm(b, g->len5 * 5u);
        tk_t(50, y0, &TK_B24, 1, b, tk_ink);
        fmt_int(b, g->bpm0);
        str_cpy(b + str_len(b), ">", 2);
        fmt_int(b + str_len(b), g->bpm1);
        tk_tr(238, y0, &TK_B24, 1, b, tk_ink);
        tk_tc(120, y0 + 25, &TK_B16, 1, "PLAY STARTS THE SET", tk_mid());
        return;
    }
    ui_clock(b, now);
    tk_t(4, y0, &TK_B24, 1, b, tk_ink);
    tk_tab(238 - tk_tw(&TK_B16, 1, gig_state_name()) - 10, y0 - 1, &TK_B16, gig_state_name(), 1);
    gig_next_text(b);
    tk_t(4, y0 + 25, &TK_B16, 1, b, tk_ink);
    tk_rframe(118, y0 + 26, 122, 9, tk_mix(4));     /* the set so far, the peak marked */
    x = now >= len ? 118u : (uint32_t)((uint64_t)now * 118u / len);
    cv_rect(120, y0 + 28, (int32_t)x, 5, tk_ink);
    cv_rect(120 + (int32_t)((uint64_t)pk * 118u / len), y0 + 24, 2, 13, tk_ink);
}
/* the four knobs in one row, left to right as K1 K2 K3 K4 under the screen: the value and a bar (turning one opens the
 * pop-up with its name) */
static void ui_main_knobs(int32_t y0)
{
    uint8_t kv[4];
    uint32_t i;
    char b[8];
    kv[0] = sq.k.denergy, kv[1] = sq.k.dprob, kv[2] = sq.k.l[0].energy, kv[3] = sq.k.l[0].prob;
    cv_rect(0, y0, 240, 1, tk_mix(2));
    for (i = 0; i < 4u; i++) {
        int32_t x0 = (int32_t)i * 60;
        fmt_int(b, kv[i]);
        tk_tr(x0 + 27, y0 + 5, &TK_B16, 1, b, tk_ink);
        cv_rect(x0 + 31, y0 + 8, 24, 5, tk_mix(2));
        cv_rect(x0 + 31, y0 + 8, 24 * kv[i] / 100, 5, tk_ink);
    }
}
#include "tk_line_page.inc"
#define MAIN_DY 46                                  /* the rows THE LINE takes */
static void ui_main(int32_t oy)
{
    ui_main_header(oy);
    ui_line(oy);
    ui_main_grid(oy + MAIN_DY);
    if (ui.gig.on)
        ui_main_gig(180 + oy);
    else {
        ui_main_lane(0, 179 + oy, 17);
        ui_main_lane(1, 199 + oy, 17);
    }
    ui_main_knobs(220 + oy);
}
/* a page is drawn into the two 120-px strips in turn, the pop-up over it */
static void ui_render(void (*page)(int32_t))
{
    uint32_t half;
    for (half = 0; half < 2u; half++) {
        int32_t oy = -(int32_t)half * 120;
        if (sq.rec) {                               /* REC: while the last strip goes out (38 ms), the keys are live */
            uint32_t t0 = plat_ms();
            do
                rc_fast();
            while (plat_lcd_busy() && plat_ms() - t0 < 100u);
        }
        cv_begin(240, 120, tk_bg);
        page(oy);
        ui_popup(oy);
        cv_blit(0, half * 120u);
    }
}

/* GLO: the header (the section as a tab, the row's number), six rows in the 16-px face with the chosen one
 * inverted and a scroll track at the right edge, then the inspector: the value large and what it does */
#define GLO_Y0 31
#define GLO_DY 22
#define GLO_LINES 6
static void ui_glo_page(int32_t oy)
{
    uint32_t r, top;
    char b[24];
    if (ui.glo_row < ui.glo_top)
        ui.glo_top = ui.glo_row;
    if (ui.glo_row >= ui.glo_top + GLO_LINES)
        ui.glo_top = (uint8_t)(ui.glo_row + 1u - GLO_LINES);
    top = ui.glo_top;
    tk_tab(0, oy, &TK_B16, "SETTINGS", 1);
    tk_t(tk_tw(&TK_B16, 1, "SETTINGS") + 16, 4 + oy, &TK_B16, 1, GSEC_NAME[G_ROW[ui.glo_row].sec], tk_ink);
    cv_rect(0, 24 + oy, 240, 1, tk_mix(3));
    for (r = top; r < top + GLO_LINES && r < G_N; r++) {
        int32_t y = GLO_Y0 + (int32_t)(r - top) * GLO_DY + oy;
        int sel = r == ui.glo_row;
        uint16_t c = sel ? tk_bg : tk_ink;
        if (sel)
            tk_rbox(0, y - 5, 232, 21, tk_ink);
        else if (r && G_ROW[r].sec != G_ROW[r - 1u].sec)
            cv_rect(0, y - 6, 232, 1, tk_mix(3));  /* a new section begins */
        tk_t(5, y, &TK_B16, 1, G_ROW[r].name, c);
        ui_glo_value(r, b);
        tk_tr(227, y, &TK_B16, 1, b, sel ? tk_bg : tk_mid());
    }
    /* the scroll track: dotted, the thumb solid */
    {
        int32_t ty = 26 + oy, th = GLO_LINES * GLO_DY, hh = th * GLO_LINES / G_N, yy = ty + th * (int32_t)top / G_N;
        for (r = 0; r < (uint32_t)th; r += 3u)
            cv_rect(236, ty + (int32_t)r, 2, 1, tk_mix(3));
        cv_rect(235, yy, 4, hh, tk_ink);
    }
    /* the inspector */
    cv_rect(0, 165 + oy, 240, 1, tk_mix(3));
    ui_glo_value(ui.glo_row, b);
    tk_t(4, 172 + oy, tk_tw(&TK_B24, 1, b) <= 232 ? &TK_B24 : &TK_B16, 1, b, tk_ink);
    tk_t(4, 199 + oy, &TK_B16, 1, G_ROW[ui.glo_row].h1, tk_mid());
    tk_t(4, 217 + oy, &TK_B16, 1, G_ROW[ui.glo_row].h2, tk_mid());
}
static void ui_draw_glo(void) { ui_render(ui_glo_page); }

/* ------------------------------------------------------------------ the tuner page (REC) */
static void ui_fix1(char *b, int32_t v10, int plus)  /* "+12.3" */
{
    uint32_t i = 0;
    if (plus && v10 >= 0)
        b[i++] = '+';
    fmt_fix(b + i, v10, 1);
}
static void ui_hz(char *b, uint32_t hz10)
{
    fmt_fix(b, (int32_t)hz10, 1);
    str_cpy(b + str_len(b), " HZ", 4);
}
static uint32_t ui_note_hz10(uint32_t n) { return (uint32_t)(61440000000ull / tt_ref_q8(n)); }

/* Tuner colours, as LED and app tuners show them: green in tune (within 3 cents, the usual strict window),
 * yellow a little off (3-8), orange more off (8-20), red far off (over 20 cents, or a wrong note). */
#define TU_GREEN RGB(40, 230, 80)
#define TU_YELLOW RGB(255, 220, 0)
#define TU_ORANGE RGB(255, 130, 0)
#define TU_RED RGB(255, 30, 30)
static uint16_t tu_col(int32_t c10)
{
    int32_t a = c10 < 0 ? -c10 : c10;
    return a < 30 ? TU_GREEN : a < 80 ? TU_YELLOW : a < 200 ? TU_ORANGE : TU_RED;
}

/* the tuner: the note your synth plays, big, in its colour; how far off; the meter with its coloured zones; the
 * strobe; the message; the precision. An octave off counts as in tune (the patch's octave, shown small); a wrong
 * note gets a meter in semitones and what to turn; readings that disagree say UNSTEADY and what to turn down.
 * Underneath, small: the note sent and the drift of the last minute. */
static void ui_tuner_page(int32_t oy)
{
    char b[32];
    uint32_t l = ui.focus, now = plat_ms(), i;
    uint32_t sending, sq_n, sq_t;
    int sig = tt_signal(), fresh = tt.valid && now - tt.at_ms < 4000u;
    int32_t c = tt.ema_ok ? tt.ema10 : 0, x;
    plat_tune_view(l, &sending, &sq_n, &sq_t);
    tk_tab(0, oy, &TK_B16, "TUNER", 1);
    tk_t(tk_tw(&TK_B16, 1, "TUNER") + 16, 4 + oy, &TK_B16, 1, l ? "SYN B" : "SYN A", tk_ink);
    fmt_int(b, 400 + ui.out.a4);
    {
        char a4[12] = "A4 ";
        str_cpy(a4 + 3, b, 8);
        tk_tr(238, 4 + oy, &TK_B16, 1, a4, tk_mid());
    }
    cv_rect(0, 24 + oy, 240, 1, tk_mix(3));
    if (!sig && !fresh) {
        tk_tc(120, 42 + oy, &TK_B24, 1, "NO SIGNAL", tk_ink);
        tk_tc(120, 80 + oy, &TK_B16, 1, "SYNTH OUT TO MIDI IN", tk_ink);
        tk_tc(120, 100 + oy, &TK_B16, 1, "MONO (TS) CABLE, NOT STEREO", tk_ink);
        tk_tc(120, 120 + oy, &TK_B16, 1, "RAISE THE SYNTH'S VOLUME", tk_mid());
        tk_tc(120, 150 + oy, &TK_B16, 1, sq.playing ? "IT MEASURES AS IT PLAYS" : "STOPPED: IT HOLDS THE ROOT", tk_mid());
    } else if (tt.valid) {
        tt_verdict_t vd;
        uint16_t col;
        int32_t a;
        tt_verdict(&vd);
        if (vd.state == TT_OK)
            col = tu_col(c);
        else
            col = vd.state == TT_WRONG ? TU_RED : TU_ORANGE;
        a = c < 0 ? -c : c;
        /* the note played, big; the cents beside it */
        ui_note_name(b, (uint32_t)((int32_t)tt.sent + tt.semi));
        tk_t(4, 32 + oy, &TK_B32, 2, b, col);
        ui_fix1(b, tt.cents10, 1);
        tk_tr(238, 34 + oy, &TK_B24, 1, b, col);
        tk_tr(238, 58 + oy, &TK_B16, 1, "CENT", tk_mid());
        if (vd.state == TT_WRONG) {
            /* a wrong note: the meter in semitones (-5 .. +5, 20 px each), so the needle walks home while the
             * tuning knob turns, and the fine meter takes over within half a semitone */
            int32_t my = 112 + oy, t10 = vd.total10;
            cv_rect(20, my, 200, 1, tk_ink);
            for (i = 0; i <= 10u; i++) {
                int32_t tx = 20 + (int32_t)i * 20, th = i == 5u ? 12 : 6;
                cv_rect(tx, my - th, 1, th, tk_ink);
            }
            cv_rect(110, my + 2, 21, 4, TU_GREEN);
            if (t10 < -5500) t10 = -5500;
            if (t10 > 5500) t10 = 5500;
            x = 120 + t10 * 20 / 1000;
            tk_rbox(x - 2, my - 24, 5, 30, col);
        } else {   /* the meter: -50 .. +50 cents, 2 px a cent, the zones coloured under it, the needle */
            static const int8_t ZE[4] = {3, 8, 20, 50};
            int32_t z, prev = 0, my = 112 + oy;
            for (z = 0; z < 4; z++) {
                uint16_t zc = z == 0 ? TU_GREEN : z == 1 ? TU_YELLOW : z == 2 ? TU_ORANGE : TU_RED;
                cv_rect(120 + prev * 2, my + 2, (ZE[z] - prev) * 2, 4, zc);
                cv_rect(120 - ZE[z] * 2, my + 2, (ZE[z] - prev) * 2, 4, zc);
                prev = ZE[z];
            }
            cv_rect(20, my, 200, 1, tk_ink);
            for (i = 0; i <= 10u; i++) {
                int32_t tx = 20 + (int32_t)i * 20, th = i == 5u ? 12 : i % 5u ? 4 : 8;
                cv_rect(tx, my - th, 1, th, tk_ink);
            }
            if (c < -500) c = -500;
            if (c > 500) c = 500;
            x = 120 + c / 5;
            tk_rbox(x - 2, my - 24, 5, 30, col);
            if (a < 30 && vd.state == TT_OK)
                tk_rframe(100, my - 27, 41, 36, TU_GREEN);
        }
        if (vd.state == TT_OK) {
            /* the strobe: bars drift right when sharp, left when flat, stand still in tune (8 px a second a cent) */
            static uint32_t last_ms;
            static int32_t ph;
            uint32_t dt = now - last_ms;
            int32_t off, bx, sy = 126 + oy;
            if (dt > 200u)
                dt = 200u;
            if (oy == 0)
                last_ms = now, ph += c * (int32_t)dt * 8 / 10 * 1024 / 1000;
            off = (ph >> 10) % 16;
            if (off < 0)
                off += 16;
            tk_rframe(20, sy, 200, 14, tk_mix(3));
            for (bx = -16 + off; bx < 196; bx += 16) {
                int32_t x0 = bx < 0 ? 0 : bx, x1 = bx + 8 > 196 ? 196 : bx + 8;
                if (x1 > x0)
                    cv_rect(22 + x0, sy + 3, x1 - x0, 8, col);
            }
        } else   /* what to turn: the Nyx's second oscillator is the usual cause on SYN A */
            tk_tc(120, 128 + oy, &TK_B16, 1,
                  vd.state == TT_WRONG ? (l ? "TURN THE SYNTH'S TUNE" : "OSC 2 LVL 0, THEN TUNE")
                                       : (l ? "VIBRATO / FX OFF" : "2 OSCS? OSC 2 LVL 0"), tk_ink);
        /* the message */
        if (vd.state == TT_WRONG) {
            int32_t st = vd.semi;
            str_cpy(b, "WRONG NOTE ", sizeof b);
            b[11] = st > 0 ? '+' : '-';
            fmt_int(b + 12, st > 0 ? st : -st);
        } else if (vd.state == TT_UNSTEADY)
            str_cpy(b, "UNSTEADY", sizeof b);
        else
            str_cpy(b, a < 30 ? "IN TUNE" : a < 80 ? (c > 0 ? "A BIT SHARP" : "A BIT FLAT") : (c > 0 ? "TUNE DOWN" : "TUNE UP"),
                    sizeof b);
        tk_tc(120, 150 + oy, &TK_B24, 1, b, col);
        /* precision: the window grows while the note holds; the octave the synth plays in, if not the sent one */
        {
            uint32_t w = tt.win_ms >= 2000u ? 2000u : tt.win_ms;
            str_cpy(b, "+-", 3);
            str_cpy(b + 2, w >= 1900u ? "0.1" : w >= 900u ? "0.5" : w >= 450u ? "1.5" : "3", 8);
            tk_t(4, 178 + oy, &TK_B16, 1, b, tk_mid());
            if (w >= 1900u && vd.state == TT_OK)
                tk_tab(60, 174 + oy, &TK_B16, "LOCK", 1);
            if (vd.oct && vd.state == TT_OK) {
                str_cpy(b, "OCT ", sizeof b);
                b[4] = vd.oct > 0 ? '+' : '-';
                fmt_int(b + 5, vd.oct > 0 ? vd.oct : -vd.oct);
                tk_t(112, 178 + oy, &TK_B16, 1, b, tk_mid());
            }
        }
        ui_hz(b, tt.hz10);
        tk_tr(238, 178 + oy, &TK_B16, 1, b, tk_mid());
    } else
        tk_tc(120, 80 + oy, &TK_B24, 1, "LISTENING", tk_ink);
    /* underneath: the note sent, the drift of the last minute */
    cv_rect(0, 197 + oy, 240, 1, tk_mix(3));
    str_cpy(b, "SENT ", sizeof b);
    if (sending)
        ui_note_name(b + 5, sending);
    else
        str_cpy(b + 5, "-", 2);
    tk_t(4, 205 + oy, &TK_B16, 1, b, tk_ink);
    {
        int32_t v;
        str_cpy(b, "DRIFT ", sizeof b);
        if (tt_drift(&v)) {
            ui_fix1(b + 6, v, 1);
            str_cpy(b + str_len(b), "/MIN", 5);
        } else
            str_cpy(b + 6, "...", 4);
        tk_tr(238, 205 + oy, &TK_B16, 1, b, tk_ink);
    }
    {   /* the last minute's readings as a dotted strip, each in its colour */
        int32_t gy = 226 + oy;
        cv_rect(4, gy, 232, 1, tk_mix(2));
        for (i = 0; i < TT_HIST && i < tt.hw; i++) {
            uint32_t age = now - tt.h_t[i];
            int32_t px, py, v = tt.h_c[i];
            if (age > 60000u)
                continue;
            if (v > 250) v = 250;
            if (v < -250) v = -250;
            px = 236 - (int32_t)(age * 232u / 60000u);
            py = gy - v * 8 / 250;
            cv_rect(px - 1, py - 1, 3, 3, tu_col(v));
        }
    }
    (void)fresh;
}
static void ui_draw_tuner(void) { ui_render(ui_tuner_page); }

/* redraw when something changed or the playhead moved */
/* page 4: a set a power cut (or two crashes) stopped, and what PLAY does */
static void ui_offer_page(int32_t oy)
{
    char b[24];
    uint64_t el;
    uint32_t bpm, style, root, rec;
    if (lg.offer_src == 2u)
        el = ui_rescue.el_q8, bpm = ui_rescue.k.bpm, style = ui_rescue.pat.style, root = ui_rescue.k.root;
    else
        el = lg.offer.el_q8, bpm = lg.offer.k.bpm, style = lg.offer.style, root = lg.offer.k.root;
    tk_tab(0, oy, &TK_B16, lg.offer_src == 2u ? "CRASHED TWICE" : "SET INTERRUPTED", 1);
    ui_clock_txt(b, el);
    tk_tc(120, 34 + oy, &TK_B32, 1, b, tk_ink);
    {
        uint32_t rb = lg.offer_src == 2u ? (ui_rescue.rec.on ? 0x80u | ui_rescue.rec.slot : 0u) : lg.offer.rec;
        char v[24];
        str_cpy(v, TK_STYLE_NAME[style % TK_NSTYLE], 16);
        if (rb & 0x80u) {
            str_cpy(v, "REC PATTERN ", 16);
            rc_num(v + 12, rb & 63u);
        }
        tk_tc(120, 76 + oy, &TK_B24, 1, v, tk_ink);
        rec = (rb & 0x80u) != 0u;
    }
    fmt_int(b, (int32_t)bpm);
    str_cpy(b + str_len(b), " BPM  KEY ", 11);
    str_cpy(b + str_len(b), TK_NOTE_NAME[root % 12u], 4);
    tk_tc(120, 106 + oy, &TK_B16, 1, b, tk_mid());
    cv_rect(0, 132 + oy, 240, 1, tk_mix(3));
    tk_tc(120, 146 + oy, &TK_B24, 1, "PLAY: GO ON", tk_ink);
    tk_tc(120, 178 + oy, &TK_B16, 1, lg.offer_src == 2u ? "FROM WHERE IT STOPPED" : rec ? "FROM THAT MINUTE" : "FROM THAT MINUTE, NEW PATTERN",
          tk_mid());
    tk_tc(120, 210 + oy, &TK_B16, 1, "HOME: START FRESH", tk_mid());
}

#include "tk_rec_page.inc"

static void ui_draw(void)
{
    static uint32_t last_d = 0xFFFFFFFFu, last_m = 0xFFFFFFFFu, last_toast, last_tune, last_s;
    int toast_on = ui_toast_on();
    uint32_t mm = (sq.pos_m[0] * 64u + sq.pos_m[1]) * 64u + (sq.rec ? sq.pos_n : 0u), sec = gig_now_ms() / 1000u;
    tk_ink = TK_SCREEN_INK[ui.gig.screen % 3u];
    tk_bg = 0;
    tk_dimc = tk_mix(3);
    if (ui.page == 5u) {
        if (ui.dirty || toast_on != (int)last_toast)
            ui_render(rc_choice_page);
    } else if (ui.page == 4u) {
        if (ui.dirty || toast_on != (int)last_toast)
            ui_render(ui_offer_page);
    } else if (ui.page == 1u) {
        if (ui.dirty || toast_on != (int)last_toast)
            ui_draw_glo();
    } else if (ui.page == 3u) {
        if (ui.dirty || plat_ms() - last_tune > 60u)
            ui_draw_tuner(), last_tune = plat_ms();
    } else if (ui.dirty || sq.ds != last_d || mm != last_m || toast_on != (int)last_toast || sq.next_ready == 2u ||
               (gr.live && sec != last_s))
        ui_render(sq.rec ? rc_main : ui_main);
    last_d = sq.ds;
    last_m = mm;
    last_s = sec;
    last_toast = (uint32_t)toast_on;
    ui.dirty = 0;
}
