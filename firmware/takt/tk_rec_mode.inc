/* SPDX-License-Identifier: GPL-3.0-only
 * TAKT: 2026 */
/* ------------------------------------------------------------------ GEN or REC: the choice, the settings, recovery */
static void rc_mode(uint32_t rec)
{
    uint32_t k;
    for (k = 0; k < 14u; k++)
        plat_led(k, 0);                             /* (each mode lights its own) */
    if (rec)
        rc_enter();
    else
        rc_leave();
    ui.page = 0;
    ui_say("MODE ", rec ? "REC" : "GEN");
    if (rec)
        ui.thint = "PLAY, THEN HIT THE KEYS";
}
/* page 5, at power-on: SELECT (or any knob) moves, PLAY takes it; OCT- is GEN, OCT+ or REC is REC, at once */
static void rc_choice_input(uint32_t pr)
{
    uint32_t i;
    int32_t d = 0;
    for (i = 0; i < 7u; i++)
        d += plat_enc(i);
    if (d)
        rc.choice = d > 0, ui.dirty = 1;
    if ((pr >> MB_OCTDN) & 1u)
        rc_mode(0);
    else if (((pr >> MB_OCTUP) & 1u) || ((pr >> MB_REC) & 1u))
        rc_mode(1);
    else if ((pr >> MB_PLAY) & 1u)
        rc_mode(rc.choice);
    if (sq.rec) {                                   /* (the button that chose does nothing else: its release is not a
                                                     * press of REC or OCT+) */
        rc.apr = rc.arel = 0;
        rc.oct[0].down = rc.oct[1].down = rc.rec_down = 0;
    }
}
static void rc_choice_at(uint32_t rec)              /* power-on: the box chosen first */
{
    rc.choice = rec != 0u;
    ui.glo_row = G_GIG;                             /* (SETTINGS open there; MODE is above it) */
}
static void ui_save_stash(tk_knobs_t *k)
{
    if (sq.rec)
        rc_stash_put(k);
}
static uint32_t ui_rec_style(void) { return sq.rec ? rc.gstyle : ui.cur.style; }
static void ui_rdel_value(char *b)                  /* "07 OF 12"; "-" */
{
    str_cpy(b, "-", 2);
    if (!sq.rec)
        return;
    rc_num(b, rc.slot);
    str_cpy(b + str_len(b), " OF ", 5);
    fmt_int(b + str_len(b), (int32_t)bk_count());
}
static void ui_rec_glo(uint32_t row, int32_t d)
{
    if (row == G_MODE) {
        if ((d > 0) == (sq.rec != 0u))
            return;
        if (sq.playing || sq.req_start)
            ui_say("STOP FIRST", 0);
        else
            rc_mode(d > 0);
    } else if (row == G_TUNER) {
        if (d > 0)
            ui.page = 3, sq.learn = 0, sq.slearn = 0, tt_reset();
    } else if (row == G_RDEL) {
        if (!sq.rec)
            ui_say("IN REC ONLY", 0);
        else if (d > 0)
            rc_delete_slot();
    } else if (row == G_STYLE) {
        int32_t i = 0;
        while (i < (int32_t)TK_NSTYLE - 1 && TK_KEY_STYLE[i] != rc.gstyle)
            i++;
        rc.gstyle = TK_KEY_STYLE[ui_clampi(i + d, 0, TK_NSTYLE - 1)];
    } else if (row == G_GSTOP)
        ui.hstop = ui_step8(ui.hstop, d, 0, 2);
    else
        ui_say("IN GEN ONLY", 0);
}

/* ---- a crash: exactly where it was, the pattern in hand with everything in it */
typedef char rc_stash_fits_[sizeof(rc_stash_t) == 8u ? 1 : -1];
static void rc_rescue_put(rc_rescue_t *r)
{
    uint32_t l;
    memset(r, 0, sizeof *r);
    r->on = sq.rec;
    if (!sq.rec)
        return;
    r->slot = rc.slot, r->dirty = rc.dirty, r->syn = rc.syn, r->gstyle = rc.gstyle, r->lock = rc.lock, r->chord = rc.chord;
    r->rmute = sq.rmute_n;
    for (l = 0; l < RC_NL; l++)
        r->kshift[l] = rc.kshift[l];
    memcpy(r->stash, &rc.stash, sizeof r->stash);
    r->rz = sq.next_ready == 2u ? (sq.ds + 15u) / 16u * 16u : sq.rz;
    r->p = rc.p;
}
static void rc_rescue_get(const rc_rescue_t *r)
{
    tk_knobs_t k = sq.k;
    uint32_t l;
    rc_enter();
    sq.k = k;
    memcpy(&rc.stash, r->stash, sizeof rc.stash);
    rc.syn = r->syn % RC_NL, rc.gstyle = r->gstyle % TK_NSTYLE, rc.lock = r->lock & 1u, rc.chord = r->chord;
    sq.rmute_n = r->rmute & 1u;
    for (l = 0; l < RC_NL; l++)
        rc.kshift[l] = r->kshift[l];
    if (rc_valid(&r->p))
        rc.p = r->p, rc.slot = r->slot > RC_LAST ? 0u : r->slot, rc.dirty = r->dirty;
    rc_commit(1);
    ui.focus = rc.syn == RL_T8;
}
/* ---- a power cut: the log knows the number, the bank has the pattern (the unsaved work as of its last copy) */
static uint32_t rc_log_byte(void) { return sq.rec ? 0x80u | (rc.dirty ? 0x40u : 0u) | (rc.slot & 63u) : 0u; }
static void rc_log_resume(uint32_t b, const tk_knobs_t *k)
{
    uint32_t slot = b & 63u;
    rc_enter();
    sq.k = *k;
    if ((b & 0x40u) && bk.have[BK_WORK])
        rc.p = bk.pat[BK_WORK], rc.slot = (uint8_t)(slot >= RC_LAST ? RC_LAST : slot), rc.dirty = 1;
    else if (slot >= 1u && slot <= BK_NSLOT && bk.have[slot - 1u])
        rc.p = bk.pat[slot - 1u], rc.slot = (uint8_t)slot, rc.dirty = slot == RC_LAST;
    rc_commit(1);
}
