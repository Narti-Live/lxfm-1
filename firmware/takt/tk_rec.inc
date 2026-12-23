/* SPDX-License-Identifier: GPL-3.0-only
 * TAKT: 2026 */
/* ------------------------------------------------------------------ REC on the panel
 *   white keys 1-8    a press records that drum on the nearest 16th (and plays it); held 0.8 s erases that drum
 *   white keys 9-16   mutes, as in GEN
 *   black keys 1-10   the notes of the scale on the current synth: a press records, as long as it is held. Two at once
 *                     on the NYX: a chord; one into the next on the T-8: a slide; the NTS-1: a dark chord in key
 *   black key 11      HIGH ENERGY, as in GEN
 *   OCT-              the basic beat; twice: new drums in the style chosen
 *   OCT+              the next synth: T-8, NYX, NTS-1; twice: a new line for it; held: its line is deleted
 *   ALGORITHM         the style for those two; PRESETS: the current synth's length
 *   SELECT            pattern 00 (always the basic beat), then the recorded ones; REC: records this pattern as a new one;
 *                     held: over the one it was loaded from
 *   HOME undo; LFO lock (the keys only play); EDIT held: an accent (hats: open; NTS-1: one bare tone)
 *   HOME held + a key: that drum (or, a black key, that synth) is erased while the playhead passes
 * Presses are timed by the key scan itself (0.1 ms) and polled while the screen is being sent, so a redraw (77 ms) never
 * makes a drum late. */
#include "tk_bank.inc"

#define RC_UNDO 32u
#define RC_HOLD_SHOW 300u                           /* ms: a hold starts to show */
#define RC_HOLD_MS 800u                             /* ... and acts */
#define RC_DBL_MS 300u                              /* two presses this close: a double press */
#define RC_AUTO 15u                                 /* the NTS-1's keys: the chord chosen from the scale */
static uint32_t plat_notes_down(void);              /* the note keys that are down */
static uint32_t plat_key_q8(uint32_t k);            /* what was being heard when key k closed (Q8 samples) */
static uint32_t plat_now_q8(void);                  /* what is being heard now */
static int plat_lcd_busy(void);                     /* the screen's DMA still runs: there is time */

typedef struct {
    rc_pat_t p;
    uint8_t slot, dirty;
} rc_und_t;
typedef struct {                                    /* what GEN had, kept while REC plays */
    uint8_t denergy, dprob, aen, aprob, ben, bprob, evolve, trip;
} rc_stash_t;
static struct {
    rc_pat_t p;                                     /* the pattern in hand: it plays, or it will on the next bar */
    uint8_t slot;                                   /* where it came from: 0 the start pattern, 1 .. 40, 41 LAST */
    uint8_t dirty;                                  /* changed since */
    uint8_t syn, gstyle, lock, chord;
    int8_t kshift[RC_NL];                           /* the black keys' octave for each synth */
    rc_stash_t stash;
    uint32_t nundo;
    rc_und_t undo[RC_UNDO];
    /* the fingers */
    struct { uint32_t ms, s16, line; uint8_t down, done, pushed; } dk[TK_NV];
    struct {
        uint16_t keys;                              /* the black keys holding this synth's note */
        uint8_t rec, idx, n;                        /* it is recorded: at step idx, as n */
        uint32_t s16, p_q8, ms;
    } lk[RC_NL];
    uint32_t apr, arel;                             /* button edges seen while drawing, for rc_input */
    struct { uint32_t ms; uint8_t down, used, taps; } oct[2];
    uint8_t prev_syn;                               /* (a double press of OCT+ goes back to it) */
    uint8_t do_basic, do_drums, do_line, do_clear;  /* for rc_input: too long to do while drawing */
    uint8_t home_down, home_used, rec_down, rec_done, edit_down, edit_used, lfo_down, note_led;
    uint32_t rec_ms, punch_on;
    uint8_t want_slot;                              /* a save whose arrival in flash is to be told, + 1 */
    uint32_t auto_ms, auto_crc;                     /* the unsaved work's own copy */
    uint32_t del_ms;
    uint8_t choice;                                 /* page 5 */
} rc TK_BIG;
#define RC_LAST (BK_WORK + 1u)
static tk_pat_t rc_tp TK_BIG;
static rc_ext_t rc_tx TK_BIG;
static const char *const RC_SYN_NAME[RC_NL] = {"NYX", "T-8", "NTS-1"};
static const uint8_t RC_SYN_NEXT[RC_NL] = {RL_NTS, RL_NYX, RL_T8};      /* T-8, NYX, NTS-1 */
static const uint8_t RC_CHORDS[15] = {RC_AUTO, CW_ROOT, CW_FIFTH, CW_MINOR, CW_MIN7, CW_SUS4, CW_MIN9, CW_DUB, CW_FLAT2,
                                      CW_TRITONE, CW_FLAT9, CW_ADD9, CW_MIN11, CW_SUS7, CW_QUART};

/* ---- the pattern in hand */
static void rc_undo_push(void)
{
    rc_und_t *u = &rc.undo[rc.nundo % RC_UNDO];
    u->p = rc.p;
    u->slot = rc.slot, u->dirty = rc.dirty;
    rc.nundo++;
}
/* rc.p to the sequencer: from its next 16th (1), or as a new pattern on the next bar (2). While one waits for its bar,
 * changes to it wait with it. Returns the last 16th already made when it was handed over */
static uint32_t rc_commit(uint32_t when)
{
    uint32_t f, at;
    rc_expand(&rc.p, &rc_tp, &rc_tx);
    f = plat_lock();
    at = sq.r_ds;
    if (sq.playing || sq.req_start) {
        sq.next = rc_tp;
        sq.rxn = rc_tx;
        sq.next_ready = (uint8_t)(when == 2u || sq.next_ready == 2u ? 2u : 1u);
    }
    if (!sq.playing) {
        sq.pat = rc_tp;
        sq.rx = rc_tx;
        if (!sq.req_start)
            sq.next_ready = 0;
    }
    plat_unlock(f);
    ui.dirty = 1;
    return at;
}
/* the fingers' notes no longer belong to a step (another pattern came in under them) */
static void rc_let_go_steps(void)
{
    uint32_t l;
    for (l = 0; l < RC_NL; l++)
        rc.lk[l].rec = 0;
}
static uint32_t rc_len_i(uint32_t l)                /* its length's place in RC_LENS */
{
    uint32_t i;
    for (i = 0; i < RC_NLEN - 1u && RC_LENS[i] != rc.p.len[l]; i++)
        ;
    return i;
}
/* before a synth's steps change: a line that repeats over a longer length is written out first */
static void rc_write_out(uint32_t l)
{
    uint32_t s, b = rc.p.base[l];
    if (rc.p.len[l] <= b)
        return;
    for (s = b; s < rc.p.len[l]; s++)
        rc.p.s[l][s] = rc.p.s[l][s % b];
    rc.p.base[l] = rc.p.len[l];
}
/* a 16th of the set as a step of a synth's line (the pattern waiting for the bar begins there) */
static uint32_t rc_step_of(uint32_t l, uint32_t s16)
{
    uint32_t z = sq.next_ready == 2u ? (sq.r_ds / 16u + 1u) * 16u : sq.rz, len = rc.p.len[l];
    int32_t d = (int32_t)(s16 - z) % (int32_t)len;
    return (uint32_t)(d < 0 ? d + (int32_t)len : d);
}

/* ---- drums by hand */
static const uint8_t RC_VEL[TK_NV] = {123, 103, 99, 95, 107, 95, 91, 107};
static uint32_t rc_play_vel(uint32_t v, uint32_t s) /* the 16ths between a little back: a row of hits grooves */
{
    uint32_t vel = RC_VEL[v];
    return (s & 1u) && v != V_KICK && v != V_SNARE && v != V_CLAP ? vel - 16u : vel;
}
static int rc_sounds(uint32_t v, uint32_t idx, uint32_t s16, int late)   /* does the pattern itself play this step? */
{
    const tk_pat_t *P = !late && (sq.next_ready == 1u || (sq.next_ready == 2u && s16 % 16u == 0u)) ? &sq.next : &sq.pat;
    const tk_dstep_t *d = &P->d[v].s[idx];
    uint32_t thr = v == V_KICK ? (sq.k.denergy >= 50u ? 255u : sq.k.denergy * 255u / 50u) : 25u + sq.k.denergy * 230u / 100u;
    if (v == V_DRUM1 || v == V_DRUM2 || v == V_MULTI || v == V_HH2)
        thr += sq_ten() / 2u;                       /* (as sq_drum_step: TENSION thickens the percussion) */
    if (sq.drive)
        thr = 255;
    if (v == V_KICK && (sq.bkill == 1u || (sq.bkill && (late || s16 % 16u))))
        return 0;                                   /* (BASS KILL let go: it is back on the bar) */
    if (v == V_HH1 && sq.drive)
        return 1;                                   /* (HIGH ENERGY plays it on every 16th) */
    return d->vel && d->prio <= thr;
}
static void rc_first_key(void)                      /* a key recorded while stopped: PLAY comes with it */
{
    rc_commit(1);
    if (!sq.req_start)
        ui_play_button();
}
static void rc_drum_down(uint32_t v, uint32_t k)
{
    uint32_t f, t, s, idx, vel, open, p_q8 = plat_key_q8(k), at;
    int late = 1, acc = (int)((plat_btn_down() >> MB_EDIT) & 1u), was, rec;
    rc.dk[v].down = 1, rc.dk[v].done = 0, rc.dk[v].pushed = 0;
    rc.dk[v].ms = plat_ms();
    if (acc)
        rc.edit_used = 1;
    open = acc && (v == V_HH1 || v == V_HH2) ? (uint32_t)DF_OPEN : 0u;
    f = plat_lock();
    if (!sq.playing && rc.lock) {                   /* stopped and locked: only to hear it */
        rc_live_drum(v, sq.now_q8, acc ? 123u : rc_play_vel(v, 0), open);
        plat_unlock(f);
        return;
    }
    if (!sq.playing) {                              /* stopped: the pattern starts with this hit on its first step */
        plat_unlock(f);
        rc_undo_push();
        rc.dk[v].pushed = 1;
        rc.dk[v].s16 = 1;
        rc.p.d[v][0].vel = (uint8_t)rc_vel(acc ? 123u : rc_play_vel(v, 0));
        rc.p.d[v][0].flag = (uint8_t)open;
        rc.dirty = 1;
        rc_first_key();
        return;
    }
    s = rc_live_step(p_q8, &t, &late);
    idx = s % RC_NS;
    was = rc_sounds(v, idx, s, late) || rc.dk[v].s16 == s + 1u;   /* (a second press on the same 16th: one hit) */
    rc.dk[v].s16 = s + 1u;
    if (!(late == 2 && !rc.lock)) {                 /* (or on the line an earlier, late press sounds on: one hit) */
        uint32_t line = late == 2 ? sq.r_ds + 2u : s + 1u;
        was |= rc.dk[v].line == line;
        rc.dk[v].line = line;
    }
    if (late && ((s < sq.r_ds && rc_sounds(v, sq.r_ds % RC_NS, sq.r_ds, 1)) ||
                 ((late == 2 || (int32_t)(rc_next16() - sq.now_q8) < 20 * 44 * 256) && rc_sounds(v, (sq.r_ds + 1u) % RC_NS, sq.r_ds + 1u, 0))))
        was = 1;                                    /* (seen so late that its next hit is on its way: not two) */
    plat_unlock(f);
    vel = acc ? 123u : rc_play_vel(v, idx);
    rec = !rc.lock && (!rc.p.d[v][idx].vel || acc);
    if (rec) {
        rc_undo_push();
        rc.dk[v].pushed = 1;
        rc.p.d[v][idx].vel = (uint8_t)rc_vel(vel);
        rc.p.d[v][idx].flag = (uint8_t)open;
        rc.dirty = 1;
        at = rc_commit(1);
        if (rc_dprio(v, idx) > (v == V_KICK ? (sq.k.denergy >= 50u ? 255u : sq.k.denergy * 255u / 50u) :
                                              25u + sq.k.denergy * 230u / 100u) && !sq.drive) {
            ui_say("RECORDED: ", "TURN K1 UP");     /* (it is there, but the energy thins it out) */
            ui.thint = "K1 LOW: IT IS SILENT";
        }
    } else
        at = s - 1u;
    if (was || (late == 2 && !rc.lock)) {           /* the pattern has it already: one hit, not two; or it came too late
                                                     * for its line: never off the grid, the next round plays it */
        sq.flash |= (uint8_t)(1u << v);
        return;
    }
    f = plat_lock();
    /* a press of this drum still waiting for its line gives way: one hit on it */
    (void)sq_unsent((sq.k.dch - 1u) & 15u, TK_NOTE[v], sq.now_q8);
    (void)sq_unsent((sq.k.dch - 1u) & 15u, TK_NOTE_OPEN[v], sq.now_q8);
    if (v == V_KICK && sq_sc_on())
        (void)sq_unsent((sq.sc_ch - 1u) & 15u, 36u, sq.now_q8);
    if (!late && rec && (int32_t)(at - s) < 0 && rc_sounds(v, idx, s, 0))
        ;                                           /* the sequencer plays it, exactly on its step */
    else {
        if ((int32_t)(sq.now_q8 - t) > 0)
            t = sq.now_q8;
        rc_live_drum(v, t, vel, open);
    }
    plat_unlock(f);
}
static void rc_drum_erase(uint32_t v)
{
    uint32_t s;
    if (rc.lock)
        return;
    if (!rc.dk[v].pushed)
        rc_undo_push();
    for (s = 0; s < RC_NS; s++)
        rc.p.d[v][s].vel = rc.p.d[v][s].flag = 0;
    rc.dirty = 1;
    rc_commit(1);
    ui_say("ERASED ", TK_VOICE_NAME[v]);
}

/* ---- synths by hand */
static int32_t rc_key_semi(uint32_t i)              /* black key i (0 .. 9): the i-th note of the scale */
{
    const uint8_t *sc = TK_SCALES[sq.k.scale % TK_NSCALE];
    uint8_t u[7];
    uint32_t k, n = 0;
    for (k = 0; k < 7u; k++)
        if (!n || sc[k] != u[n - 1u])
            u[n++] = sc[k];                         /* (a pentatonic has fewer than seven) */
    return (int32_t)(u[i % n] + 12u * (i / n));
}
static uint32_t rc_auto_chord(uint32_t semi)        /* the darkest chord of the scale on that note */
{
    static const uint8_t L[7] = {CW_MIN7, CW_M7B5, CW_MINOR, CW_SUS4, CW_SUS2, CW_FIFTH, CW_ROOT};
    const uint8_t *sc = TK_SCALES[sq.k.scale % TK_NSCALE];
    uint32_t i, v, mask = 0;
    for (i = 0; i < 7u; i++)
        mask |= 1u << sc[i];
    for (i = 0; i < 6u; i++) {
        uint32_t ok = 1;
        for (v = 0; v < 4u; v++) {
            int32_t iv = TK_CW_CHORDS[L[i]][v];
            if (iv != 99 && !((mask >> ((semi + (uint32_t)iv) % 12u)) & 1u))
                ok = 0;
        }
        if (ok)
            return L[i];
    }
    return CW_ROOT;
}
static uint32_t rc_midi(uint32_t l, uint32_t n)     /* a stored note on that synth */
{
    uint32_t lane = l == RL_T8 ? 1u : 0u;
    return sq_fold((int32_t)(12u * (sq.k.l[lane].oct + 1u) + sq.k.root) + (int32_t)n - RC_N0);
}
static int rc_syn_muted(uint32_t l) { return l == RL_NTS ? sq.rmute_n : sq.k.l[l == RL_T8 ? 1u : 0u].mute; }
static void rc_note_down(uint32_t i, uint32_t k)
{
    uint32_t l = rc.syn, f, t, s = 0, idx = 0, n, vel, type = CW_ROOT, p_q8 = plat_key_q8(k), semi, now = plat_ms();
    int late = 1, acc = (int)((plat_btn_down() >> MB_EDIT) & 1u), join, slide, rec;
    int32_t nn;
    if (acc)
        rc.edit_used = 1;
    semi = (uint32_t)rc_key_semi(i);
    nn = (int32_t)semi + 12 * rc.kshift[l] + RC_N0;
    n = (uint32_t)(nn < 1 ? 1 : nn > 127 ? 127 : nn);
    if (l == RL_NTS)
        type = acc ? (uint32_t)CW_ROOT : rc.chord == RC_AUTO ? rc_auto_chord(semi % 12u) : rc.chord;
    vel = acc ? 127u : l == RL_NTS ? 100u : 96u;
    if (!sq.playing && !rc.lock) {                  /* stopped: the pattern starts with this note on its first step */
        rc_sstep_t *st;
        rc_undo_push();
        rc_write_out(l);
        st = &rc.p.s[l][0];
        st->n = (uint8_t)n, st->gate = 4;
        st->fl = (uint8_t)((acc && l != RL_NTS ? RF_ACC : 0u) | (l == RL_NTS ? type << 2 : 0u));
        rc.lk[l].keys = (uint16_t)(1u << i), rc.lk[l].rec = 1, rc.lk[l].idx = 0, rc.lk[l].n = (uint8_t)n;
        rc.lk[l].p_q8 = p_q8, rc.lk[l].s16 = 0, rc.lk[l].ms = now;
        rc.dirty = 1;
        rc_first_key();
        return;
    }
    f = plat_lock();
    t = sq.now_q8;
    if (sq.playing) {
        s = rc_live_step(p_q8, &t, &late);
        idx = rc_step_of(l, s);
    }
    rec = sq.playing && !rc.lock;
    join = l == RL_NYX && rc.lk[l].keys && sq.voices[0] >= 2u && sq.held[0][0] && !sq.held[0][1] &&
           (sq.playing ? rc.lk[l].s16 == s : now - rc.lk[l].ms < 60u);
    slide = l == RL_T8 && rc.lk[l].keys && !(sq.playing && rc.lk[l].s16 == s);
    if (late == 2 && !rc.lock)
        join = join && rc.lk[l].rec;                /* too late for its line: silent now, the next round plays it */
    else if (join)
        rc_live_add(l, late ? sq.now_q8 : t, rc_midi(l, n), vel);
    else
        rc_live_on(l, t, rc_midi(l, n), 0, vel, slide, type);
    if (sq.playing && !(late == 2 && !rc.lock))
        sq.r_until[l] = late == 2 ? sq.r_ds + 2u : s + 1u;   /* (this 16th is your finger's, not the pattern's too) */
    plat_unlock(f);
    if (rec) {
        rc_sstep_t *st;
        if (!join || !rc.lk[l].rec)
            rc_undo_push();
        rc_write_out(l);
        st = &rc.p.s[l][idx];
        if (join && rc.lk[l].rec) {                 /* the NYX's second note: the lower one is the step's */
            uint32_t a = st->n < n ? st->n : n, b = st->n < n ? n : st->n;
            if (b > a && b - a < 64u) {
                st->n = (uint8_t)a;
                st->fl = (uint8_t)((st->fl & 3u) | (b - a) << 2);
                rc.lk[l].n = (uint8_t)a;
            }
        } else {
            if (slide && rc.lk[l].rec && s - rc.lk[l].s16 < rc.p.len[l]) {   /* the note before slides into this one */
                rc_sstep_t *pr = &rc.p.s[l][rc.lk[l].idx];
                uint32_t j, d = s - rc.lk[l].s16;
                pr->gate = (uint8_t)(d * 4u > 255u ? 255u : d * 4u);
                pr->fl |= RF_SLD;
                for (j = 1; j < d; j++)
                    rc.p.s[l][(rc.lk[l].idx + j) % rc.p.len[l]].n = 0;
            }
            st->n = (uint8_t)n;
            st->gate = 2;
            st->fl = (uint8_t)((acc && l != RL_NTS ? RF_ACC : 0u) | (l == RL_NTS ? type << 2 : 0u));
            rc.lk[l].n = (uint8_t)n;
        }
        rc.lk[l].idx = (uint8_t)idx;
        rc.dirty = 1;
        rc_commit(1);
    }
    if (!join) {
        rc.lk[l].keys = 0;
        rc.lk[l].p_q8 = p_q8;
        rc.lk[l].s16 = s;
        rc.lk[l].ms = now;
        rc.lk[l].rec = (uint8_t)rec;
    }
    rc.lk[l].keys |= (uint16_t)(1u << i);
}
static void rc_note_up(uint32_t l)                  /* the last key of that synth's note came up */
{
    uint32_t f, six = sq_tick_q8() * 6u, dur = plat_now_q8() - rc.lk[l].p_q8, g, cov, j, len = rc.p.len[l];
    dur = (int32_t)dur < 0 ? 0u : dur > 8u * 44u * 256u ? dur - 8u * 44u * 256u : 0u;   /* (a release is seen 9 ms late) */
    f = plat_lock();
    rc_live_off(l, dur);
    plat_unlock(f);
    if (!rc.lk[l].rec)
        return;
    rc.lk[l].rec = 0;
    if (rc.p.s[l][rc.lk[l].idx].n != rc.lk[l].n)
        return;                                     /* (undone or erased meanwhile) */
    g = dur / (six / 4u) + (dur % (six / 4u) >= six / 8u);
    g = g < 1u ? 1u : g > 255u ? 255u : g;
    if (g > len * 4u)
        g = len * 4u;
    cov = (g + 1u) / 4u;                            /* what lay under a held note is gone */
    for (j = 1; j < cov && j < len; j++)
        rc.p.s[l][(rc.lk[l].idx + j) % len].n = 0;
    rc.p.s[l][rc.lk[l].idx].gate = (uint8_t)g;
    rc_commit(1);
}

/* ---- every key, as soon as it is seen. Called by the main loop and, while the screen is being drawn, in between */
static void rc_fast(void)
{
    uint32_t rel, pr = plat_btn_edges(&rel), keys = plat_note_edges(), down = plat_notes_down(), btn = plat_btn_down(), i, k,
             now = plat_ms();
    rc.apr |= pr, rc.arel |= rel;
    /* OCT- and OCT+: once, twice, held */
    if ((pr >> MB_HOME) & 1u)
        rc.home_down = 1, rc.home_used = (btn >> MB_SEQ) & 1u;
    if ((pr >> MB_EDIT) & 1u)
        rc.edit_down = 1, rc.edit_used = 0;
    if ((pr >> MB_SCL) & 1u)
        ui.scl_down = 1, ui.scl_used = 0;
    if ((pr >> MB_SEQ) & 1u)
        ui.seq_down = 1, ui.seq_used = 0;
    if (ui.page == 3u && !sq.playing)
        keys = 0;                                   /* (the tuner holds the synth's note) */
    if ((btn & 3u) == 3u)                           /* both: the way to the updater (takt.c), nothing here */
        rc.oct[0].used = rc.oct[1].used = 1, rc.oct[0].taps = rc.oct[1].taps = 0;
    for (i = 0; i < 2u; i++) {
        uint32_t p = (pr >> i) & 1u, r = (rel >> i) & 1u;
        if (p && ((btn >> MB_EDIT) & 1u)) {         /* EDIT held: the black keys' octave */
            int32_t o = rc.kshift[rc.syn] + (i ? 1 : -1);
            char b[4];
            rc.kshift[rc.syn] = (int8_t)ui_clampi(o, -2, 2);
            rc.edit_used = 1;
            rc.oct[i].down = 1, rc.oct[i].used = 1, rc.oct[i].taps = 0;
            str_cpy(b, rc.kshift[rc.syn] > 0 ? "+" : "", 2);
            fmt_int(b + str_len(b), rc.kshift[rc.syn]);
            ui_say("KEYS OCTAVE ", b);
            continue;
        }
        if (p) {
            if (rc.oct[i].taps && now - rc.oct[i].ms < RC_DBL_MS) {   /* the second press */
                rc.oct[i].taps = 0;
                rc.oct[i].used = 1;
                if (i)
                    rc.do_line = 1;
                else
                    rc.do_drums = 1;
            } else
                rc.oct[i].used = 0;
            rc.oct[i].down = 1;
            rc.oct[i].ms = now;
        }
        if (rc.oct[i].down && !rc.oct[i].used && ((btn >> i) & 1u) && i && !rc.lock) {   /* OCT+ held: delete */
            uint32_t el = now - rc.oct[i].ms;
            if (el >= RC_HOLD_MS)
                rc.oct[i].used = 1, rc.do_clear = 1;
            else if (el >= RC_HOLD_SHOW) {
                ui_say("HOLD: DELETE ", RC_SYN_NAME[rc.syn]);
                ui.tbar = (int8_t)((el - RC_HOLD_SHOW) * 100u / (RC_HOLD_MS - RC_HOLD_SHOW));
            }
        }
        if (r && rc.oct[i].down) {
            rc.oct[i].down = 0;
            if (!rc.oct[i].used) {
                if (i && now - rc.oct[i].ms >= RC_HOLD_SHOW)
                    ui_say("KEPT", 0);              /* let go in time */
                else {
                    rc.oct[i].taps = 1;
                    if (i) {                        /* the next synth, at once (a second press takes it back) */
                        rc.prev_syn = rc.syn;
                        rc.syn = RC_SYN_NEXT[rc.syn];
                        ui_say("SYNTH: ", RC_SYN_NAME[rc.syn]);
                    }
                }
            }
        }
        if (rc.oct[i].taps && now - rc.oct[i].ms >= RC_DBL_MS) {   /* it stayed at one */
            rc.oct[i].taps = 0;
            if (!i)
                rc.do_basic = 1;
        }
    }
    /* the keys that came up */
    for (i = 0; i < RC_NL; i++)
        for (k = 0; k < 10u && rc.lk[i].keys; k++)
            if (((rc.lk[i].keys >> k) & 1u) && !((down >> BLACK[k]) & 1u)) {
                rc.lk[i].keys &= (uint16_t)~(1u << k);
                if (!rc.lk[i].keys)
                    rc_note_up(i);
            }
    for (k = 0; k < TK_NV; k++) {
        uint32_t el = now - rc.dk[k].ms;
        if (!rc.dk[k].down)
            continue;
        if (!((down >> WHITE[k]) & 1u)) {
            rc.dk[k].down = 0;
            if (!rc.dk[k].done && !rc.lock && el >= RC_HOLD_SHOW)
                ui.toast[0] = 0, ui.dirty = 1;      /* let go in time: the warning goes */
        } else if (!rc.dk[k].done && !rc.lock) {
            if (el >= RC_HOLD_MS)
                rc.dk[k].done = 1, rc_drum_erase(k);
            else if (el >= RC_HOLD_SHOW) {
                ui_say("HOLD: ERASE ", TK_VOICE_NAME[k]);
                ui.tbar = (int8_t)((el - RC_HOLD_SHOW) * 100u / (RC_HOLD_MS - RC_HOLD_SHOW));
            }
        }
    }
    /* the keys that went down */
    if (keys && ((btn >> MB_SCL) & 1u)) {           /* SCL held: the key is the root */
        for (i = 0; i < 27u; i++)
            if ((keys >> i) & 1u) {
                sq.k.root = (uint8_t)((KEY_NOTE0 + i) % 12u);
                ui.scl_used = 1;
                ui_say("ROOT ", TK_NOTE_NAME[sq.k.root]);
            }
        keys = 0;
    }
    if (keys && ((btn >> MB_HOME) & 1u) && sq.playing && !rc.lock) {   /* HOME held: erase as the playhead passes */
        uint32_t m = 0;
        for (k = 0; k < TK_NV; k++)
            if ((keys >> WHITE[k]) & 1u)
                m |= 1u << k, keys &= ~(1u << WHITE[k]);
        for (k = 0; k < 10u; k++)
            if ((keys >> BLACK[k]) & 1u)
                m |= 1u << (8u + rc.syn), keys &= ~(1u << BLACK[k]);
        if (m) {
            if (!rc.punch_on)
                rc_undo_push();
            rc.home_used = 1;
            rc.punch_on |= m;
            sq.rpunch = (uint16_t)rc.punch_on;
            ui_say("ERASING...", 0);
        }
    }
    for (k = 0; k < TK_NV; k++) {
        if ((keys >> WHITE[k]) & 1u)
            rc_drum_down(k, WHITE[k]);
        if ((keys >> WHITE[8u + k]) & 1u) {
            sq.k.mutes ^= (uint8_t)(1u << k);
            ui_say(TK_VOICE_NAME[k], (sq.k.mutes >> k) & 1u ? " MUTED" : " ON");
        }
    }
    for (k = 0; k < 10u; k++)
        if ((keys >> BLACK[k]) & 1u) {
            rc_note_down(k, BLACK[k]);
            if (!((down >> BLACK[k]) & 1u)) {       /* (already up again) */
                rc.lk[rc.syn].keys = 0;
                rc_note_up(rc.syn);
            }
        }
    if ((keys >> BLACK[10]) & 1u) {
        sq.drive ^= 1u;
        ui_say("HIGH ENERGY ", sq.drive ? "ON" : "OFF");
    }
}
/* what HOME + key erased in the sequencer goes from the pattern too; let go: over */
static void rc_punch_poll(void)
{
    uint32_t v, s, ch = 0, down = plat_notes_down(), m = 0;
    if (!rc.punch_on)
        return;
    for (v = 0; v < TK_NV; v++) {
        uint32_t f = plat_lock(), w = sq.rpunched[v];
        sq.rpunched[v] = 0;
        plat_unlock(f);
        for (s = 0; s < RC_NS; s++)
            if (((w >> s) & 1u) && rc.p.d[v][s].vel)
                rc.p.d[v][s].vel = rc.p.d[v][s].flag = 0, ch = 1;
        if (((down >> WHITE[v]) & 1u))
            m |= 1u << v;
    }
    for (v = 0; v < RC_NL; v++) {
        uint32_t w = sq.rpunched_m[v];
        sq.rpunched_m[v] = 0;
        if (w && w <= rc.p.len[v]) {
            rc_write_out(v);
            if (rc.p.s[v][w - 1u].n)
                rc.p.s[v][w - 1u].n = 0, ch = 1;
        }
    }
    for (v = 0; v < 10u; v++)
        if ((down >> BLACK[v]) & 1u)
            m |= 0x700u;
    if (ch) {
        rc.dirty = 1;
        rc_commit(1);
    }
    rc.punch_on &= m;
    if (!((plat_btn_down() >> MB_HOME) & 1u) || !sq.playing)
        rc.punch_on = 0;
    sq.rpunch = (uint16_t)rc.punch_on;
}

/* ---- the generator's help: GEN's own patterns, laid out on your steps */
static int rc_other_synths(uint32_t l)              /* does another synth play something? */
{
    uint32_t i, n = 0;
    for (i = 0; i < RC_NL; i++)
        n += i != l && !rc_synth_empty(&rc.p, i);
    return n != 0u;
}
static void rc_gen_drums(void)
{
    uint32_t v, s, e = sq.k.denergy < 50u ? 50u : sq.k.denergy, thr = 25u + e * 230u / 100u, n = 0, tries;
    rc_undo_push();
    for (tries = 0; tries < 4u && n < 6u; tries++) {
        n = 0;
        rc_expand(&rc.p, &rc_tp, &rc_tx);
        rc_tp.style = rc.gstyle;
        rc_tp.var = rc.p.vst == rc.gstyle + 1u ? rc.p.var : 0u;
        tk_gen_drums(&rc_tp, ui_newseed());
        for (v = 0; v < TK_NV; v++) {
            uint32_t len = rc_tp.d[v].len ? rc_tp.d[v].len : TK_DMAX;
            for (s = 0; s < RC_NS; s++) {
                const tk_dstep_t *d = &rc_tp.d[v].s[s % len];
                uint32_t on = d->vel && (v == V_KICK || d->prio <= thr) && (d->prob >= 128u || tk_chance(d->prob * 100u / 255u));
                rc.p.d[v][s].vel = (uint8_t)(on ? rc_vel(d->vel) : 0u);
                rc.p.d[v][s].flag = (uint8_t)(on ? d->flag & 7u : 0u);
                n += on;
            }
        }
    }
    if (!rc_other_synths(RC_NL))                    /* (no synths yet: their harmony starts from these drums' idea) */
        rc.p.var = rc_tp.var, rc.p.vst = (uint8_t)(rc.gstyle + 1u);
    rc.p.style = rc.gstyle;
    rc.dirty = 1;
    rc_commit(1);
    ui_say("NEW DRUMS ", TK_STYLE_NAME[rc.gstyle]);
}
/* NO MAJOR CHORDS (tk_dark.inc), for a line the dice made: the four bars walked through, a bit for every 16th at which the
 * three tracks together are major. Notes you played stay as they are: only the new line gives way */
static uint32_t rc_major(const rc_pat_t *p, uint32_t bad[2])
{
    uint32_t s, l, n = 0;
    bad[0] = bad[1] = 0;
    for (s = 0; s < TK_MMAX; s++) {
        dk_t d[3];
        uint32_t ty = CW_ROOT;
        for (l = 0; l < 3u; l++) {
            uint32_t back, len = p->len[l] ? p->len[l] : 16u, k = l == RL_T8 ? 1u : l == RL_NTS ? 2u : 0u;
            d[k].pc = 0, d[k].lo = 255;
            if (l == RL_NTS && !sq_nts_on())
                continue;
            for (back = 0; back < 32u; back++) {    /* the last note of the track, if it still sounds */
                const rc_sstep_t *a = &p->s[l][rc_at(p, l, (s + len * 32u - back) % len)];
                if (!a->n)
                    continue;
                if (back * 4u < (l == RL_NTS && a->gate < 48u ? 48u : a->gate)) {
                    uint32_t m = rc_midi(l, a->n);
                    if (l == RL_NTS)
                        ty = (a->fl >> 2) % CW_NCH, d[k] = dk_chord(sq_nts_note(m), ty);
                    else {
                        dk_add(&d[k], m);
                        if (l == RL_NYX && a->fl >> 2)
                            dk_add(&d[k], m + (a->fl >> 2));
                    }
                }
                break;
            }
        }
        if (dk_bad(d, ty))
            bad[s >> 5] |= 1u << (s & 31u), n++;
    }
    return n;
}
static void rc_darken(uint32_t l)
{
    static const uint8_t TY[6] = {CW_MIN11, CW_DUB, CW_SUS7, CW_QUART, CW_FIFTH, CW_ROOT};
    uint32_t bad[2], b2[2], n = rc_major(&rc.p, bad), i, k, sc = dk_scale(), left = 12u;
    while (n && left--) {
        rc_sstep_t *o = 0, was, best;
        uint32_t s, bn = n, len = rc.p.len[l] ? rc.p.len[l] : 16u, more = l == RL_NTS ? 6u : l == RL_NYX ? 1u : 0u;
        for (s = 0; s < TK_MMAX && !((bad[s >> 5] >> (s & 31u)) & 1u); s++)
            ;
        for (i = 0; i < 32u; i++) {                 /* the line's note that sounds there */
            o = &rc.p.s[l][rc_at(&rc.p, l, (s + len * 32u - i) % len)];
            if (o->n)
                break;
        }
        if (!o || !o->n)
            return;
        was = best = *o;
        for (k = 0; k < 12u + more; k++) {
            uint32_t m;
            *o = was;
            if (k < more) {
                o->fl = (uint8_t)((o->fl & 3u) | (l == RL_NTS ? TY[k] << 2 : 0u));   /* another colour; one voice */
            } else {
                int32_t d = (int32_t)((k - more) / 2u + 1u) * ((k - more) & 1u ? 1 : -1);
                o->n = (uint8_t)ui_clampi((int32_t)was.n + d, 1, 127);
                if (l != RL_NTS && !((sc >> (rc_midi(l, o->n) % 12u)) & 1u))
                    continue;
                if (l == RL_NTS)
                    o->fl = (uint8_t)((o->fl & 3u) | (CW_FIFTH << 2));
            }
            m = rc_major(&rc.p, b2);
            if (m < bn) {
                bn = m, best = *o;
                if (!m)
                    break;
            }
        }
        *o = best;
        if (bn == n)                                /* nothing fits there: a rest, and what was before it rings no longer */
            o->n = 0;
        n = rc_major(&rc.p, bad);
    }
}
static void rc_gen_line(uint32_t l)
{
    uint32_t lane = l == RL_T8 ? 1u : 0u, len = rc.p.len[l], tries, s, n = 0, start, i;
    uint32_t en = sq.k.l[0].energy < 50u ? 50u : sq.k.l[0].energy, e255 = en >= 100u ? 254u : en * 255u / 100u;
    uint32_t thr = 25u + en * 230u / 100u, others = (uint32_t)rc_other_synths(l) && rc.p.vst == rc.gstyle + 1u;
    int nts_any = 0;
    rc_undo_push();
    for (tries = 0; tries < 6u && !n; tries++) {
        uint32_t seed = ui_newseed();
        rc_expand(&rc.p, &rc_tp, &rc_tx);
        rc_tp.style = rc.gstyle;
        rc_tp.var = rc.p.vst == rc.gstyle + 1u ? rc.p.var : 0u;
        tk_hold_var = (uint8_t)others;              /* another synth plays: the new line keeps their pitches */
        if (lane && !others)
            tk_gen_melody(&rc_tp, 0, seed ^ 0x5A5Au);   /* the first line: a harmony of its own */
        tk_gen_melody(&rc_tp, lane, seed);
        tk_hold_var = 0;
        for (s = 0; s < TK_MMAX; s++)               /* what plays at this energy; the rest goes */
            if (rc_tp.m[lane][s].on && (rc_tp.m[lane][s].prio > thr || rc_tp.m[lane][s].prob < 96u))
                rc_tp.m[lane][s].on = 0;
        for (s = 0, nts_any = 0; s < TK_MMAX; s++)
            nts_any |= rc_tp.m[lane][s].on && rc_tp.m[lane][s].chord;
        for (start = 0; start < TK_MMAX; start += 16u) {   /* the first bar of it with something to play */
            for (s = 0, i = 0; s < len; s++) {
                const tk_mstep_t *m = &rc_tp.m[lane][(start + s) % TK_MMAX];
                i += m->on && (l != RL_NTS || !nts_any || m->chord);
            }
            if (i)
                break;
        }
        if (start >= TK_MMAX)
            continue;
        rc.p.base[l] = (uint8_t)len;
        for (s = 0; s < len; s++) {
            tk_mstep_t *m = &rc_tp.m[lane][(start + s) % TK_MMAX];
            const tk_mstep_t *nx = &rc_tp.m[lane][(start + (s + 1u) % len) % TK_MMAX];
            rc_sstep_t *o = &rc.p.s[l][s];
            int32_t semi, up;
            uint32_t g;
            o->n = o->gate = o->fl = 0;
            if (!m->on || (l == RL_NTS && nts_any && !m->chord))
                continue;
            if (l == RL_NTS && !nts_any && (n >= 1u + len / 16u || (n && s % 8u)))
                continue;                           /* (a line without chords: one long one a bar) */
            semi = sq_semi_of(&rc_tp, m, 0, l != RL_NTS && m->jmp <= e255 ? 1 : 0) + RC_N0;
            o->n = (uint8_t)ui_clampi(semi, 1, 127);
            g = (m->gate ? m->gate : 2u) * (l == RL_NTS ? 160u : 85u) / 100u;
            o->gate = (uint8_t)(g < 1u ? 1u : g > len * 4u ? len * 4u : g);
            if (l == RL_NTS) {
                if (!m->chord)
                    m->chord = 6, o->gate = (uint8_t)(len < 4u ? len * 4u : 14u);
                o->fl = (uint8_t)(sq_nts_type_of(&rc_tp, m) << 2);
            } else {
                if (m->acc <= e255)
                    o->fl |= RF_ACC;
                if (m->sld <= e255 * 7u / 10u && nx->on)
                    o->fl |= RF_SLD, o->gate = 4;
                up = m->chord ? sq_semi_of(&rc_tp, m, m->chord, 0) - sq_semi_of(&rc_tp, m, 0, 0) : 0;
                if (l == RL_NYX && up > 0 && up < 64)
                    o->fl |= (uint8_t)(up << 2);
            }
            n++;
        }
    }
    rc_darken(l);
    rc.p.var = rc_tp.var, rc.p.vst = (uint8_t)(rc.gstyle + 1u);
    rc.dirty = 1;
    rc_let_go_steps();
    rc_commit(1);
    ui_say("NEW LINE ", RC_SYN_NAME[l]);
}
/* a synth's line goes, and its note with it */
static void rc_clear_line(uint32_t l)
{
    uint32_t f;
    rc_undo_push();
    rc_clear_synth(&rc.p, l);
    rc.lk[l].rec = 0;
    rc.dirty = 1;
    rc_commit(1);
    f = plat_lock();
    if (!sq.rlive[l]) {
        if (l == RL_NTS)
            sq_nts_release(sq.now_q8);
        else {
            sq.held_slide[l] = 0;
            sq_mel_release(l, sq.now_q8, 0);
            sq.last_n[l] = 0;                       /* (HIGH ENERGY rolls on its last note: none now) */
        }
    }
    plat_unlock(f);
    ui_say("DELETED ", RC_SYN_NAME[l]);
}

/* ---- the bank on the panel */
static void rc_num(char *b, uint32_t slot)          /* "00", "07", "LAST" */
{
    if (slot == RC_LAST) {
        str_cpy(b, "LAST", 5);
        return;
    }
    b[0] = (char)('0' + slot / 10u), b[1] = (char)('0' + slot % 10u), b[2] = 0;
}
static uint32_t rc_work_crc(void) { return ts_crc32(&rc.p, (uint32_t)sizeof rc.p); }
/* unsaved work gets a copy of its own in the bank: every two minutes, at a stop, when REC is left. SELECT left of 00
 * brings it back (LAST) */
static void rc_autosave(void)
{
    uint32_t c = rc_work_crc();
    rc.auto_ms = plat_ms();
    if (!rc.dirty || c == rc.auto_crc || (sq.playing && bk_free_units() < 24u))
        return;                                     /* (in a set the last units are for REC) */
    rc.auto_crc = c;
    bk_store(BK_WORK, &rc.p, rc.slot == RC_LAST ? 0u : rc.slot);
}
static void rc_load(uint32_t slot)                  /* 0: the start pattern */
{
    char b[8];
    if (rc.dirty)
        rc_undo_push();                             /* HOME brings the unsaved work back */
    if (!slot)
        rc_basic(&rc.p);
    else
        rc.p = bk.pat[slot - 1u];
    ui.thint = 0;
    rc_let_go_steps();
    rc.slot = (uint8_t)slot;
    rc_commit(2);
    rc_num(b, slot);
    ui_say(slot == RC_LAST ? "" : "PATTERN ", slot == RC_LAST ? "LAST UNSAVED" : b);
    ui.thint = rc.dirty ? "HOME: BACK TO YOUR EDIT" : sq.playing ? "ON THE NEXT BAR" : 0;
    rc.dirty = slot == RC_LAST;
    rc.auto_crc = rc.dirty ? rc_work_crc() : 0u;
}
static void rc_select(int32_t d)                    /* LAST, 00, then the ones there are */
{
    int32_t at = rc.slot == RC_LAST ? -1 : (int32_t)rc.slot, step = d < 0 ? -1 : 1, to = at;
    while (d) {
        int32_t i = at + step;
        while (i >= 1 && i <= (int32_t)BK_NPAT && !bk.have[i - 1])
            i += step;
        if (i > (int32_t)BK_NPAT || i < -1 || (i == -1 && !bk.have[BK_WORK]))
            break;
        at = to = i;
        d -= step;
    }
    if (to == (rc.slot == RC_LAST ? -1 : (int32_t)rc.slot)) {
        ui_say(bk_count() ? "NO MORE PATTERNS" : "NOTHING RECORDED YET", 0);
        if (!bk_count())
            ui.thint = 0;
        return;
    }
    rc_load(to < 0 ? RC_LAST : (uint32_t)to);
}
static void rc_undo(void)
{
    const rc_und_t *u;
    int other;
    if (!rc.nundo) {
        ui_say("NOTHING TO UNDO", 0);
        return;
    }
    rc.nundo--;
    u = &rc.undo[rc.nundo % RC_UNDO];
    other = u->slot != rc.slot;
    rc.p = u->p;
    rc.slot = u->slot, rc.dirty = u->dirty;
    rc_let_go_steps();
    rc_commit(other ? 2u : 1u);
    ui_say("UNDO", 0);
    if (other) {
        char b[8];
        rc_num(b, rc.slot);
        ui_say("BACK TO ", b);
    }
}
/* the pattern in hand has a new number: its earlier states too, so HOME stays with it */
static void rc_undo_moved(uint32_t from, uint32_t to)
{
    uint32_t i;
    for (i = 0; i < RC_UNDO; i++)
        if (rc.undo[i].slot == from)
            rc.undo[i].slot = (uint8_t)to, rc.undo[i].dirty = 1;
}
static void rc_save(int over)
{
    uint32_t slot;
    char b[8];
    if (over && rc.slot >= 1u && rc.slot <= BK_NPAT)
        slot = rc.slot - 1u;
    else if (!rc.dirty && rc.slot != RC_LAST) {     /* nothing new in it */
        rc_num(b, rc.slot);
        ui_say(rc.slot ? "ALREADY SAVED " : "THIS IS PATTERN ", b);
        return;
    } else if ((slot = bk_new_slot()) == 255u) {
        ui_say("ALL 40 USED", 0);
        ui.toast_ms = plat_ms();
        return;
    }
    bk_store(slot, &rc.p, 0);
    rc_undo_moved(rc.slot, slot + 1u);
    if (bk.have[BK_WORK] && (rc.dirty || rc.slot == RC_LAST))
        bk_delete(BK_WORK);                         /* (the unsaved work is saved now) */
    rc.slot = (uint8_t)(slot + 1u);
    rc.dirty = 0;
    rc.auto_crc = 0;
    rc.want_slot = (uint8_t)(slot + 1u);
    rc_num(b, slot + 1u);
    ui_say(over ? "SAVED OVER " : "SAVED AS ", b);
    ui.thint = !bk.on ? "IN MEMORY ONLY (NO FLASH)" : 0;
}
static void rc_delete_slot(void)                    /* GLO: the pattern loaded goes from the bank; it stays in hand */
{
    char b[8];
    if (rc.slot < 1u || rc.slot > BK_NPAT) {
        ui_say("LOAD ONE FIRST", 0);
        return;
    }
    if (plat_ms() - rc.del_ms > 3000u || !rc.del_ms) {
        rc.del_ms = plat_ms() | 1u;
        rc_num(b, rc.slot);
        ui_say("TURN AGAIN: DELETE ", b);
        return;
    }
    if (plat_ms() - rc.del_ms < 300u)
        return;                                     /* (one turn is one turn) */
    rc.del_ms = 0;
    rc_num(b, rc.slot);
    bk_delete(rc.slot - 1u);
    rc_undo_moved(rc.slot, 0);
    rc.slot = 0;
    rc.dirty = 1;
    ui_say("DELETED ", b);
}

/* ---- in and out of REC (only while stopped) */
static void rc_stash_put(tk_knobs_t *k)             /* GEN's knobs back into k */
{
    k->denergy = rc.stash.denergy, k->dprob = rc.stash.dprob;
    k->l[0].energy = rc.stash.aen, k->l[0].prob = rc.stash.aprob;
    k->l[1].energy = rc.stash.ben, k->l[1].prob = rc.stash.bprob;
    k->evolve = rc.stash.evolve, k->trip = rc.stash.trip;
}
static void rc_enter(void)
{
    uint32_t f, l;
    if (sq.rec)
        return;
    rc.stash.denergy = sq.k.denergy, rc.stash.dprob = sq.k.dprob;
    rc.stash.aen = sq.k.l[0].energy, rc.stash.aprob = sq.k.l[0].prob;
    rc.stash.ben = sq.k.l[1].energy, rc.stash.bprob = sq.k.l[1].prob;
    rc.stash.evolve = sq.k.evolve, rc.stash.trip = sq.k.trip;
    f = plat_lock();
    sq.rec = 1;
    sq.k.evolve = sq.k.trip = 0, sq.trip = 0;
    sq.fill = 0, sq.gig_kick_off = 0, sq.gig_strip = 0, sq.gn.valid = 0, sq.evolve_req = 0;
    sq.acid_acc = sq.acid_sld = 0;
    sq.next_ready = 0;
    if (sq.k.denergy < 60u)
        sq.k.denergy = 60;                          /* everything you record is heard */
    if (sq.k.l[0].energy < 60u)
        sq.k.l[0].energy = 60;
    sq.k.l[1].energy = sq.k.l[0].energy;
    sq.k.dprob = sq.k.l[0].prob = sq.k.l[1].prob = 100;
    plat_unlock(f);
    memset(&gr, 0, sizeof gr);
    ui.gig.on = 0;
    rc.syn = RL_T8, rc.gstyle = ui.cur.style < TK_NSTYLE ? ui.cur.style : (uint8_t)ST_HYPNO, rc.lock = 0, rc.chord = RC_AUTO;
    for (l = 0; l < RC_NL; l++)
        rc.kshift[l] = 0, rc.lk[l].keys = 0, rc.lk[l].rec = 0;
    rc.nundo = 0, rc.slot = 0, rc.dirty = 0, rc.punch_on = 0, rc.auto_crc = 0;
    rc.apr = rc.arel = 0;
    memset(rc.oct, 0, sizeof rc.oct);
    memset(rc.dk, 0, sizeof rc.dk);
    rc.do_basic = rc.do_drums = rc.do_line = rc.do_clear = 0;
    rc.home_down = rc.rec_down = rc.edit_down = 0;
    bk_scan();
    rc_basic(&rc.p);
    rc_commit(1);
    ui.focus = 1;
}
static void rc_leave(void)
{
    uint32_t f;
    if (!sq.rec)
        return;
    rc_autosave();
    while (bk.on && (bk.busy || (bk.pend[BK_WORK] && bk_alloc(bk_units_of(BK_WORK), 0) != 255u)))
        (void)bk_poll(0);                           /* (a few pages: written before GEN takes over) */
    f = plat_lock();
    sq.rec = 0;
    sq.rpunch = 0;
    rc_stash_put(&sq.k);
    sq.next_ready = 0;
    sq.pat = ui.cur;
    plat_unlock(f);
    ui.focus = 0;
    ui.dirty = 1;
}
static void rc_bank_poll(void)
{
    static uint32_t was_playing;
    int idle = !sq.playing && !sq.req_start && !sq.panic && !sq.tune_on && !sq.tune_req && !sq.test && !sq.learn &&
               !sq.slearn && sq.nev == 0u && mo_idle() && !plat_notes_down() && !lg.erasing, r;
    if (sq.playing && plat_ms() - rc.auto_ms > 120000u)
        rc_autosave();
    if (was_playing && !sq.playing)
        rc_autosave();
    was_playing = sq.playing;
    r = bk_poll(idle);
    if (r > 0 && rc.want_slot && bk.bslot + 1u == rc.want_slot)
        rc.want_slot = 0;
    if (rc.want_slot && bk.on && !bk.busy && sq.playing && ui_toast_on() && !ui.thint && bk.pend[rc.want_slot - 1u] &&
        bk_alloc(bk_units_of(rc.want_slot - 1u), 0) == 255u)
        ui.thint = "KEPT; ON FLASH AT STOP", ui.dirty = 1;
    if (r < 0 && !bk.on)
        ui_say("FLASH: MEMORY ONLY", 0);
}

/* ---- the buttons and knobs in REC */
static void rc_next_synth(void)
{
    rc.syn = RC_SYN_NEXT[rc.syn];
    ui_say("SYNTH: ", RC_SYN_NAME[rc.syn]);
}
static void rc_input(uint32_t down)
{
    uint32_t pr, rel, l;
    int32_t d;
    uint8_t syn0 = rc.syn;
    char b[12];
    rc_fast();
    pr = rc.apr, rel = rc.arel;
    rc.apr = rc.arel = 0;
    /* what the OCT buttons asked for */
    if (rc.do_basic) {
        rc.do_basic = 0;
        if (rc.lock)
            ui_say("LOCKED ", "LFO: UNLOCK");
        else {
            rc_undo_push();
            rc_basic_drums(&rc.p);
            rc.dirty = 1;
            rc_commit(1);
            ui_say("BASIC BEAT", 0);
        }
    }
    if (rc.do_line || rc.do_drums || rc.do_clear) {
        if (rc.do_line)
            rc.syn = rc.prev_syn;
        if (rc.lock)
            ui_say("LOCKED ", "LFO: UNLOCK");
        else {
            if (rc.do_drums)
                rc_gen_drums();
            if (rc.do_line)
                rc_gen_line(rc.syn);
            if (rc.do_clear)
                rc_clear_line(rc.syn);
        }
        rc.do_line = rc.do_drums = rc.do_clear = 0;
    }
    /* knobs */
    if (ui.page == 1u) {
        d = plat_enc(ME_SELECT);
        if (d)
            ui.glo_row = (uint8_t)ui_clampi((int32_t)ui.glo_row + d, 0, G_N - 1), ui.dirty = 1;
        d = plat_enc(ME_ALGO);
        if (d)
            ui_glo_change(ui.glo_row, d), ui.dirty = 1;
        if (!sq.rec)
            return;                                 /* (MODE: back to GEN) */
    } else {
        if ((d = plat_enc(ME_SELECT)) != 0)
            rc_select(d);
        if ((d = plat_enc(ME_ALGO)) != 0) {         /* the style the double presses play in */
            int32_t i = 0;
            while (i < (int32_t)TK_NSTYLE - 1 && TK_KEY_STYLE[i] != rc.gstyle)
                i++;
            rc.gstyle = TK_KEY_STYLE[ui_clampi(i + d, 0, TK_NSTYLE - 1)];
            ui_say("STYLE ", TK_STYLE_NAME[rc.gstyle]);
            ui.thint = "OCT TWICE: NEW ONE";
        }
    }
    d = plat_enc(ME_PRESET);
    if (d && ui.seq_down) {                         /* SEQ held: the tempo */
        ui.seq_used = 1;
        ui_knob(&sq.k.bpm, d, 1, 80, 160, "TEMPO ");
    } else if (d) {
        uint32_t i = (uint32_t)ui_clampi((int32_t)rc_len_i(rc.syn) + d, 0, RC_NLEN - 1);
        if (!rc.lock && RC_LENS[i] != rc.p.len[rc.syn]) {
            rc.p.len[rc.syn] = RC_LENS[i];          /* (nothing is lost: shorter plays less of it, longer repeats it) */
            rc.lk[rc.syn].rec = 0;
            rc.dirty = 1;
            rc_commit(1);
        }
        str_cpy(b, RC_SYN_NAME[rc.syn], 8);
        str_cpy(b + str_len(b), " ", 2);
        {
            char v[12];
            fmt_int(v, rc.p.len[rc.syn]);
            str_cpy(v + str_len(v), " STEPS", 7);
            ui_say(b, v);
        }
    }
    ui_knob(&sq.k.denergy, plat_enc(ME_K1), 2, 0, 100, "DRUM ENERGY ");
    ui_knob2(0, plat_enc(ME_K3), "SYN ENERGY ");
    d = plat_enc(ME_K2);
    if (d && ui.seq_down) {                         /* SEQ held + K2: TENSION */
        uint8_t v = sq.ten_t;
        ui.seq_used = 1;
        ui_knob(&v, d, 5, 0, 100, ui_clampi((int32_t)v + d * 5, 0, 100) > (int32_t)sq_ten() ? "TENSION UP " : "TENSION DOWN ");
        sq.ten_t = v;
    } else
        ui_knob(&sq.k.dprob, d, 2, 0, 100, "DRUM PROB ");
    ui_knob2(1, plat_enc(ME_K4), "SYN PROB ");
    /* buttons */
    if ((pr >> MB_FX) & 1u)
        sq.fill = 1, ui.dirty = 1;
    if ((rel >> MB_FX) & 1u)
        sq.fill = 0, ui.dirty = 1;
    if (((pr >> MB_PLAY) & 1u) && ui.seq_down) {
        ui.seq_used = 1;
        ui_tap();
    } else if ((pr >> MB_PLAY) & 1u)
        ui_play_button();
    if (((pr >> MB_ARP) & 1u) && ui.seq_down) {
        ui.seq_used = 1;
        rc_next_synth();
    } else if ((pr >> MB_ARP) & 1u)
        ui_bass_kill(1);
    if ((rel >> MB_ARP) & 1u)
        ui_bass_kill(0);
    if (((pr >> MB_ENV) & 1u) && rc.syn == RL_NTS)
    {
        ui_say("NTS-1 ", "AS PLAYED");
        ui.thint = "HOLD A KEY: LONGER";
    }
    else if ((pr >> MB_ENV) & 1u) {
        tk_lane_t *L = &sq.k.l[rc.syn == RL_T8 ? 1u : 0u];
        L->gate = (uint8_t)((L->gate + 1u) & 3u);
        str_cpy(b, RC_SYN_NAME[rc.syn], 8);
        str_cpy(b + str_len(b), " GATE ", 7);
        ui_say(b, L->gate == 1u ? "AS PLAYED" : TK_GATE_NAME[L->gate]);
    }
    if ((pr >> MB_LFO) & 1u) {                      /* LOCK: the keys play, nothing in the pattern can change */
        rc.lock ^= 1u;
        rc_let_go_steps();
        ui_say(rc.lock ? "LOCKED: " : "RECORDING: ", rc.lock ? "PLAY ONLY" : "ON");
        ui.thint = rc.lock ? "THE PATTERN IS SAFE" : 0;
    }
    if ((rel >> MB_EDIT) & 1u) {
        if (rc.edit_down && !rc.edit_used && rc.syn == RL_NTS) {   /* the NTS-1's chord for the keys */
            uint32_t i = 0;
            while (i < sizeof RC_CHORDS - 1u && RC_CHORDS[i] != rc.chord)
                i++;
            rc.chord = RC_CHORDS[(i + 1u) % sizeof RC_CHORDS];
            ui_say("KEYS PLAY ", rc.chord == RC_AUTO ? "AUTO CHORD" : TK_CW_NAME[rc.chord]);
        } else if (rc.edit_down && !rc.edit_used)
            ui_say("HOLD EDIT: ", "ACCENT");
        rc.edit_down = 0;
    }
    if (((pr >> MB_HOME) & 1u) && ui.seq_down)      /* SEQ held + HOME: a new track begins (THE LINE) */
        ui.seq_used = 1, tl_restart();
    if ((rel >> MB_HOME) & 1u) {
        if (rc.home_down && !rc.home_used)
            rc_undo();
        rc.home_down = 0;
    }
    if ((pr >> MB_REC) & 1u) {
        if (ui.page == 3u)
            ui.page = 0, ui.dirty = 1;              /* (out of the tuner) */
        else
            rc.rec_down = 1, rc.rec_done = 0, rc.rec_ms = plat_ms();
    }
    if (rc.rec_down) {                              /* REC: a new pattern; held: over the one loaded */
        uint32_t el = plat_ms() - rc.rec_ms;
        int over = rc.slot >= 1u && rc.slot <= BK_NPAT && rc.dirty;
        if ((rel >> MB_REC) & 1u) {
            rc.rec_down = 0;
            if (!rc.rec_done && (el < RC_HOLD_SHOW || !over))
                rc_save(0);
            else if (!rc.rec_done)
                ui_say("KEPT", 0);
        } else if (over && !rc.rec_done && el >= RC_HOLD_MS)
            rc.rec_done = 1, rc_save(1);
        else if (over && !rc.rec_done && el >= RC_HOLD_SHOW) {
            char v[8];
            rc_num(v, rc.slot);
            ui_say("HOLD: SAVE OVER ", v);
            ui.tbar = (int8_t)((el - RC_HOLD_SHOW) * 100u / (RC_HOLD_MS - RC_HOLD_SHOW));
        }
    }
    if ((pr >> MB_GLO) & 1u) {
        ui.page = ui.page == 1u ? 0u : 1u, ui.dirty = 1;
        if (ui.page != 1u)
            sq.learn = 0, sq.slearn = 0;
    }
    if ((rel >> MB_SEQ) & 1u) {
        if (!ui.seq_used) {
            ui_say("SEQ HELD: ", "TEMPO");
            ui.thint = "TURN PRESETS, OR TAP PLAY";
        }
        ui.seq_down = 0;
    }
    if ((rel >> MB_SCL) & 1u) {
        if (!ui.scl_used && ui.scl_down) {
            if (rc.syn == RL_NTS) {
                uint32_t f = plat_lock();
                sq.rmute_n ^= 1u;
                if (sq.rmute_n)
                    sq_nts_release(sq.now_q8), sq.rlive[RL_NTS] = 0;
                plat_unlock(f);
            } else
                sq.k.l[rc.syn == RL_T8 ? 1u : 0u].mute ^= 1u;
            ui_say(RC_SYN_NAME[rc.syn], rc_syn_muted(rc.syn) ? " MUTED" : " ON");
        }
        ui.scl_down = 0;
    }
    if ((pr >> MB_SAVE) & 1u) {
        if (!plat_playing_save_ok())
            ui_say("STOP TO SAVE SETTINGS", 0);
        else
            ui_say(ui_save() == 0 ? "SETTINGS SAVED" : "SAVE FAILED", 0);
        if (plat_playing_save_ok())
            ui.thint = "REC SAVES PATTERNS";
    }
    (void)down;
    if (rc.syn != syn0 && rc.syn == RL_NTS && !ui_nts_ch()) {   /* the NTS-1 off in GLO: on, if channel 3 is free */
        if (sq.k.l[0].ch != 3u && sq.k.l[1].ch != 3u && sq.k.dch != 3u && sq.sc_ch != 3u) {
            ui_nts_set(3, ui_nts_oct());
            ui.thint = "NOW ON, MIDI CHANNEL 3";
        } else
            ui.thint = "OFF: SEE GLO, NTS-1 CHORDS";
    }
    ui.focus = rc.syn == RL_T8;
    for (l = 0; l < TK_NL; l++)                     /* a muted synth's note ends now, not when its key or slide would */
        if (sq.k.l[l].mute && sq.held[l][0] && (sq.rlive[l] || sq.held_slide[l])) {
            uint32_t f = plat_lock();
            sq.rlive[l] = 0, sq.held_slide[l] = 0;
            sq_mel_release(l, sq.now_q8, 0);
            plat_unlock(f);
        }
    for (l = 0; l < TK_NV && !sq.playing && !sq.req_start; l++)
        rc.dk[l].s16 = rc.dk[l].line = 0;           /* (stopped: the count starts anew) */
    rc_punch_poll();
    if (!sq.playing && !sq.req_start && sq.next_ready)
        rc_commit(1);                               /* (stopped with a pattern waiting: it is the pattern now) */
}
