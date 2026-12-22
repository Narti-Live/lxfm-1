/* SPDX-License-Identifier: GPL-3.0-only
 * TAKT: 2026 */
/* ------------------------------------------------------------------ REC on the screen */
static void rc_leds(void)
{
    uint32_t k, l = rc.syn, n = 0;
    if (ui.page == 5u) {
        for (k = 0; k < 11u; k++)
            plat_led(14u + BLACK[k], 0);
        for (k = 0; k < 14u; k++)
            plat_led(k, (k == MB_OCTDN && !rc.choice) || ((k == MB_OCTUP || k == MB_REC) && rc.choice) || k == MB_PLAY);
        return;
    }
    /* the black keys: the note the current synth plays now */
    if (l == RL_NTS)
        n = sq.nts_held ? (uint32_t)((int32_t)sq.nts_held - 12 * (int32_t)sq.nts_oct) : 0u;
    else
        n = sq.held[l == RL_T8 ? 1u : 0u][0];
    for (k = 0; k < 10u; k++)
        plat_led(14u + BLACK[k], n && rc_midi(l, (uint32_t)ui_clampi(rc_key_semi(k) + 12 * rc.kshift[l] + RC_N0, 1, 127)) == n);
    plat_led(14u + BLACK[10], sq.drive);
    plat_led(MB_PLAY, sq.playing && ((sq.ds & 3u) < 2u));
    plat_led(MB_ARP, sq.bkill != 0u);
    plat_led(MB_SCL, rc_syn_muted(l));
    plat_led(MB_REC, rc.dirty);                     /* lit: something here is not saved yet */
    plat_led(MB_LFO, !rc.lock);                     /* lit: the keys record */
    plat_led(MB_FX, sq.fill);
    plat_led(MB_GLO, ui.page == 1u);
    plat_led(MB_SEQ, 0);
}
static void rc_header(int32_t oy)
{
    char b[12];
    int32_t x, w;
    int pend = sq.next_ready == 2u && ((plat_ms() / 200u) & 1u);
    rc_num(b, rc.slot);
    if (rc.dirty)
        str_cpy(b + str_len(b), "*", 2);            /* (changed since it was saved) */
    x = tk_tab(0, 2 + oy, &TK_B16, b, !pend) + 6;
    /* the pattern plays in its own style's swing; the name is the style the double presses use */
    if (rc.lock)
        tk_t(x, 3 + oy, &TK_B24, 1, "LOCKED", tk_ink);
    else
        tk_t(x, 3 + oy, &TK_B24, 1, TK_STYLE_NAME[rc.gstyle % TK_NSTYLE], tk_ink);
    fmt_int(b, sq.k.bpm);
    w = tk_tw(&TK_B24, 1, b) + 30;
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
/* the drums, 16 steps, on the same columns as the synths under them: a solid trig plays, a hatched one is soft, an
 * outlined one waits for more energy (K1), a muted drum's are grey; its name lights when it is hit */
#define RC_X0 38
static void rc_grid(int32_t oy)
{
    uint32_t v, s, here = sq.ds ? (sq.ds - 1u) % 16u : 0u, thr = 25u + sq.k.denergy * 230u / 100u;
    uint32_t kthr = sq.k.denergy >= 50u ? 255u : sq.k.denergy * 255u / 50u;
    if (sq.drive)
        kthr = thr = 255u;
    if (sq.playing)
        tk_rbox(RC_X0 + (int32_t)here * 12 - 1, 31 + oy, 12, 8 * 12 + 1, tk_mix(2));
    for (v = 0; v < TK_NV; v++) {
        int32_t y = 33 + (int32_t)v * 12 + oy;
        int muted = (sq.k.mutes >> v) & 1u;
        tk_tc(17, y - 1, &TK_B16, 1, TK_VOICE_SHORT[v], muted ? tk_mix(2) : (ui.flashed >> v) & 1u ? tk_ink : tk_mix(5));
        for (s = 0; s < 16u; s++) {
            const tk_dstep_t *st = &sq.pat.d[v].s[s];
            int32_t x = RC_X0 + (int32_t)s * 12;
            if (!st->vel)
                cv_rect(x + 4, y + 4, 3, 1, (s & 3u) ? tk_mix(2) : tk_mix(4));
            else if (muted)
                cv_rect(x, y, 10, 9, tk_mix(2));
            else if (st->prio > (v == V_KICK ? kthr : thr))
                tk_rframe(x, y, 10, 9, tk_mix(4));
            else if (st->vel >= 72u)
                tk_rbox(x, y, 10, 9, tk_ink);
            else
                cv_dither(x, y, 10, 9, tk_ink);
            if (st->vel && (st->flag & DF_OPEN) && (v == V_HH1 || v == V_HH2) && !muted)
                cv_rect(x + 3, y + 3, 4, 3, tk_bg);  /* (an open hat: a hole) */
        }
    }
}
/* a synth's track: its tab (inverted: the one the black keys record), its steps; a line longer than a bar shows the bar
 * that plays, with one dot a bar at the right */
static void rc_lane(uint32_t l, int32_t y, int32_t h)
{
    static const char *const TAB[RC_NL] = {"NYX", "T8", "NTS"};
    const tk_mstep_t *M = l == RL_NTS ? sq.rx.n : sq.pat.m[l];
    uint32_t len = sq.rx.len[l] ? sq.rx.len[l] : 16u, pos = (l == RL_NTS ? sq.pos_n : sq.pos_m[l]) % len, s;
    uint32_t page = sq.playing ? pos / 16u : 0u, cols = len > 16u ? 16u : len, cw = 192u / cols;
    uint32_t thr = 25u + sq.k.l[0].energy * 230u / 100u;
    int32_t lo = 127, hi = 0;
    int foc = rc.syn == l, mute = rc_syn_muted(l) || (l == RL_NTS && !sq_nts_on());
    if (foc)
        tk_rbox(0, y, 34, h, tk_ink);
    else
        tk_rframe(0, y, 34, h, tk_mix(4));
    tk_tc(17, y + h / 2 - 5, &TK_B16, 1, l == RL_NTS && !sq_nts_on() ? "OFF" : mute ? "-M-" : TAB[l], foc ? tk_bg : tk_ink);
    for (s = 0; s < len; s++)
        if (M[s].on) {
            lo = M[s].deg < lo ? M[s].deg : lo;
            hi = M[s].deg > hi ? M[s].deg : hi;
        }
    for (s = 0; s < cols; s++) {
        const tk_mstep_t *m = &M[(page * 16u + s) % len];
        int32_t x = RC_X0 + (int32_t)(s * cw), w = (int32_t)cw - 2, yy;
        if (sq.playing && page * 16u + s == pos)
            cv_rect(x - 1, y, w + 2, h, tk_mix(2));
        if (!m->on) {
            cv_rect(x + w / 2 - 1, y + h / 2, 3, 1, (s & 3u) ? tk_mix(2) : tk_mix(4));
            continue;
        }
        yy = hi > lo ? y + h - 4 - ((int32_t)m->deg - lo) * (h - 4) / (hi - lo) : y + h / 2 - 2;
        if (yy > y + h - 4)
            yy = y + h - 4;
        w = (int32_t)cw * (m->gate > 4u ? m->gate : 4) / 4 - 2;
        if (x + w > RC_X0 + (int32_t)(cw * cols))
            w = RC_X0 + (int32_t)(cw * cols) - x;
        cv_rect(x, yy, w, 4, mute || m->prio > thr ? tk_mix(3) : tk_ink);
        if (m->chord && l == RL_NYX)
            cv_rect(x, yy - 4 < y ? yy + 5 : yy - 5, (int32_t)cw - 3, 2, mute ? tk_mix(3) : tk_ink);
    }
    if (len > 16u)
        for (s = 0; s < len / 16u; s++)
            cv_rect(236, y + (int32_t)(s * (uint32_t)h / (len / 16u)), 4, h / (int32_t)(len / 16u) - 1, s == page ? tk_ink : tk_mix(2));
}
static void rc_main(int32_t oy)
{
    rc_header(oy);
    rc_fast();
    rc_grid(oy);
    rc_fast();
    rc_lane(RL_T8, 133 + oy, 18);
    rc_lane(RL_NYX, 153 + oy, 18);
    rc_lane(RL_NTS, 173 + oy, 18);
    cv_rect(0, 193 + oy, 240, 1, tk_mix(2));
    ui_main_knobs(196 + oy);
}
/* power-on: which of the two machines this is tonight */
static void rc_choice_box(int32_t y, const char *name, const char *l1, const char *l2, int on)
{
    if (on)
        tk_rbox(0, y, 240, 78, tk_ink);
    else
        tk_rframe(0, y, 240, 78, tk_mix(4));
    tk_t(12, y + 12, &TK_B32, 1, name, on ? tk_bg : tk_ink);
    tk_t(12, y + 44, &TK_B16, 1, l1, on ? tk_bg : tk_mid());
    tk_t(12, y + 60, &TK_B16, 1, l2, on ? tk_bg : tk_mid());
}
#ifndef TAKT_VERSION
#define TAKT_VERSION ""
#endif
static void rc_choice_page(int32_t oy)
{
    tk_tab(0, oy, &TK_B16, "TAKT", 1);
    tk_tr(238, 4 + oy, &TK_B16, 1, TAKT_VERSION, tk_mid());
    rc_choice_box(28 + oy, "GEN", "TAKT MAKES THE PATTERNS", "(OCT-)", !rc.choice);
    rc_choice_box(112 + oy, "REC", "YOU RECORD YOUR OWN", "(OCT+)", rc.choice);
    tk_tc(120, 202 + oy, &TK_B16, 1, "SELECT CHOOSES", tk_mid());
    tk_tc(120, 221 + oy, &TK_B16, 1, "PLAY STARTS IT", tk_ink);
}
