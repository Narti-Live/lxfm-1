/* SPDX-License-Identifier: GPL-3.0-only
 * TAKT: 2026 */
/* ------------------------------------------------------------------ REC, the sequencer's side (tk_rec.h)
 * The NTS-1's own track, and what your fingers play. The rc_live_* functions are called by the main loop with the
 * audio interrupt held off (a few microseconds); everything they send goes through the same time-ordered list as the
 * pattern, so nothing can come out of order or be left hanging. */

/* the NTS-1's track, a 16th */
static void rc_nts_step(uint32_t t, uint32_t six_q8)
{
    uint32_t len = sq.rx.len[RL_NTS] ? sq.rx.len[RL_NTS] : 16u, now = sq.tick / 6u, s = (now - sq.rz) % len, thr;
    const tk_mstep_t *m = &sq.rx.n[s];
    sq.pos_n = s;
    if ((sq.rpunch >> (8u + RL_NTS)) & 1u) {        /* HOME + a black key: this step goes */
        sq.rpunched_m[RL_NTS] = (uint8_t)(s + 1u);
        if (!sq.rlive[RL_NTS])
            sq_nts_release(t);
        return;
    }
    if (!sq_nts_on() || sq.rlive[RL_NTS] || (int32_t)(now - sq.r_until[RL_NTS]) < 0)
        return;
    thr = 25u + sq.k.l[0].energy * 230u / 100u + sq_ten() * 6u / 10u;
    if (!m->on || sq.rmute_n || m->prio > thr || (sq_rand() % 25500u) >= (uint32_t)m->prob * sq.k.l[0].prob)
        return;
    sq_nts_chord(t, m, sq_note_of(0, m, 0, 0), m->acc ? 100u : 120u, six_q8, 1);
}

/* Which 16th a press belongs to. p_q8: when the key closed, on the clock of what was heard then. A press up to 42 % of
 * a 16th late is that 16th's (it sounds at once); from there on it is the next one's, and plays exactly on it. So a
 * finger a little ahead of the beat, as fingers are, is heard on the beat. Returns the 16th; *t when it sounds,
 * *late: the sequencer has been there already */
#define RC_ONGRID (18u * 44u * 256u)                /* 18 ms: a hit this close after its 16th is heard as on it */
static uint32_t rc_next16(void)                     /* when the next 16th is (Q8 samples), at the tempo of now */
{
    uint32_t tq = sq_tick_q8();
    return sq.next_q8 + (6u - sq.tick % 6u) % 6u * tq + ((sq.r_ds & 1u) ? 0u : tq * 6u * sq.sw_pct / 50u);
}
static uint32_t rc_live_step(uint32_t p_q8, uint32_t *t, int *late)
{
    /* (when the next 16th comes is worked out now, not when the last one was made: the tempo may have moved since) */
    uint32_t s = sq.r_ds, t1 = rc_next16();
    int32_t d = (int32_t)(p_q8 - sq.r_t0), next = (int32_t)(t1 - sq.r_t0), prev = (int32_t)(sq.r_t0 - sq.r_tp);
    *t = sq.now_q8;
    *late = 1;
    if (d >= next / 100 * 42) {                     /* (after a block that ran long it may be past the next one too) */
        *late = 0;
        *t = (int32_t)(t1 - sq.now_q8) > 0 ? t1 : sq.now_q8;
        return s + 1u;
    }
    while (d < -(prev / 100 * 58) && s && sq.r_ds - s < 8u)   /* (the web page works a little ahead) */
        d += prev, s--;
    if ((int32_t)s < 0) {                           /* (before the very first 16th: it is the first) */
        *late = 0;
        *t = (int32_t)(t1 - sq.now_q8) > 0 ? t1 : sq.now_q8;
        return 0;
    }
    if (s == sq.r_ds && (int32_t)(sq.r_t0 - sq.now_q8) > 0)
        *t = sq.r_t0;                               /* (a swung 16th is made before its time comes) */
    else if (s != sq.r_ds || (int32_t)(sq.now_q8 - sq.r_t0) > (int32_t)RC_ONGRID) {
        *late = 2;                                  /* too late to sound on its line: recorded there, heard from the next
                                                     * round on. (Locked, with nothing recorded: on the next line, t) */
        *t = (int32_t)(t1 - sq.now_q8) > 0 ? t1 : sq.now_q8;
    }
    return s;
}

/* a drum, now or at t */
static void rc_live_drum(uint32_t v, uint32_t t, uint32_t vel, uint32_t open)
{
    if ((sq.k.mutes >> v) & 1u)
        return;
    sq_push(t, EV_MSG, 0x90u | ((sq.k.dch - 1u) & 15u), open ? TK_NOTE_OPEN[v] : TK_NOTE[v], sq_dvel(v, vel));
    if (v == V_KICK)
        sq_nts_kick(t);
    if (v == V_KICK && sq_sc_on())
        sq_push(t, EV_MSG, 0x90u | ((sq.sc_ch - 1u) & 15u), 36u, vel);
    sq.flash |= (uint8_t)(1u << v);
}

/* note-ons not sent yet on a channel go (a swung step still on its way when your finger takes the track over) */
static void rc_drop_pending(uint32_t ch)
{
    uint32_t i, j;
    for (i = 0; i < sq.nev; i++)
        if (sq.ev[i].kind == EV_MSG && sq.ev[i].st == (0x90u | ch) && sq.ev[i].d2) {
            for (j = i; j + 1u < sq.nev; j++)
                sq.ev[j] = sq.ev[j + 1u];
            sq.nev--;
            i--;
        }
}
#define RC_HOLD_MAX 64u                             /* 16ths: a held note ends by itself after four bars, whatever happens */
/* a synth's key goes down: track l plays n (and n2 with it, 0 none) from t on, until rc_live_off. slide: into it from
 * the note before (the T-8's glide). type: the NTS-1's chord */
static void rc_live_on(uint32_t l, uint32_t t, uint32_t n, uint32_t n2, uint32_t vel, int slide, uint32_t type)
{
    uint32_t far = sq_tick_q8() * 6u * RC_HOLD_MAX, ch;
    if (l == RL_NTS) {
        tk_mstep_t m = {0};
        if (!sq_nts_on() || sq.rmute_n)
            return;
        rc_drop_pending((sq.nts_ch - 1u) & 15u);
        m.on = 1, m.chord = (uint8_t)type, m.gate = 255;
        sq_nts_chord(t, &m, n, vel, sq_tick_q8() * 6u, 1);   /* (its own end is as far off as RC_HOLD_MAX) */
        sq.rlive[l] = 1;
        return;
    }
    if (sq.k.l[l].mute || (l == RL_T8 && sq_bass_out()))
        return;
    ch = sq_ch(l);
    if (!(slide && sq.held[l][0]))
        rc_drop_pending(ch);
    sq_end_others(l, t);
    sq_mel_release(l, t, slide && sq.held[l][0] != n);
    sq_note_on(l, t, n, vel);
    sq.held[l][0] = (uint8_t)n;
    sq_push(t + far, EV_MOFF, 0x90u | ch, n, 0);
    if (n2 && n2 != n) {
        sq_push(t, EV_MSG, 0x90u | ch, n2, vel);
        sq.held[l][1] = (uint8_t)n2;
        sq_push(t + far, EV_MOFF, 0x90u | ch, n2, 0);
    }
    sq.held_slide[l] = 0;
    sq.last_n[l] = (uint8_t)n;
    sq.m_end[l] = t + far;
    sq.rlive[l] = 1;
    sq.mflash |= (uint8_t)(1u << l);
}
/* a second key within the same 16th: the NYX's second note joins the one that sounds */
static void rc_live_add(uint32_t l, uint32_t t, uint32_t n2, uint32_t vel)
{
    if (!sq.rlive[l] || !sq.held[l][0] || sq.held[l][1] || n2 == sq.held[l][0])
        return;
    if ((int32_t)(sq.held_t[l] - t) > 0)
        t = sq.held_t[l];
    sq_push(t, EV_MSG, 0x90u | sq.held_ch[l], n2, vel);
    sq.held[l][1] = (uint8_t)n2;
    sq_push(t + sq_tick_q8() * 6u * RC_HOLD_MAX, EV_MOFF, 0x90u | sq.held_ch[l], n2, 0);
}
/* the end of a held note is known now: its note-off moves to t. The note stays held until then, so the pattern's next
 * one cuts it if it comes first */
static void rc_end_at(uint32_t ch, uint32_t n, uint32_t t)
{
    uint32_t j;
    for (j = 0; n && j < sq.nev; j++)
        if (sq.ev[j].kind == EV_MOFF && sq.ev[j].d1 == n && (sq.ev[j].st & 15u) == ch) {
            for (; j + 1u < sq.nev; j++)
                sq.ev[j] = sq.ev[j + 1u];
            sq.nev--;
            sq_push(t, EV_MOFF, 0x90u | ch, n, 0);
            return;
        }
}
/* the key comes up after dur (Q8 samples): the note ends that long after it began, now at the soonest */
static void rc_live_off(uint32_t l, uint32_t dur)
{
    uint32_t t = sq.now_q8, min = sq_tick_q8() * 6u / 4u;
    if (dur > min)
        min = dur > sq_tick_q8() * 6u * RC_HOLD_MAX ? sq_tick_q8() * 6u * RC_HOLD_MAX : dur;
    if (!sq.rlive[l])
        return;
    sq.rlive[l] = 0;
    if (l == RL_NTS) {
        if ((int32_t)(sq.nts_t + min - t) > 0)
            t = sq.nts_t + min;
        rc_end_at((sq.nts_ch - 1u) & 15u, sq.nts_held, t);
        return;
    }
    if ((int32_t)(sq.held_t[l] + min - t) > 0)
        t = sq.held_t[l] + min;
    sq.held_slide[l] = 0;
    rc_end_at(sq.held_ch[l], sq.held[l][0], t);
    rc_end_at(sq.held_ch[l], sq.held[l][1], t);
    sq.m_end[l] = t;
}
