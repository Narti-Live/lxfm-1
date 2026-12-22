/* SPDX-License-Identifier: GPL-3.0-only
 * TAKT: REC's pattern bank (tk_bank.inc) against power cuts: random saves, changes and deletions, the music playing or
 * stopped, the power gone at every single flash operation, torn writes and torn erases. After each cut every slot must
 * hold what was last told to be stored, or something newer; never anything else.
 *   (build as rec_test.c) */
#include "../../web/takt/takt_sim.c"
int printf(const char *, ...);
static uint32_t fails, rs = 1;
#define CHECK(c, ...) do { if (!(c)) { if (fails++ < 20) { printf("FAIL %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } } while (0)
static uint32_t rnd(uint32_t n) { rs ^= rs << 13, rs ^= rs >> 17, rs ^= rs << 5; return rs % n; }
static void rand_pat(rc_pat_t *p)
{
    uint32_t v, s, l;
    memset(p, 0, sizeof *p);
    for (v = 0; v < TK_NV; v++)
        for (s = 0; s < RC_NS; s++)
            if (rnd(3) == 0)
                p->d[v][s].vel = rc_vel(1 + rnd(127)), p->d[v][s].flag = rnd(8);
    for (l = 0; l < RC_NL; l++) {
        p->base[l] = RC_LENS[rnd(rnd(3) ? 6 : 8)], p->len[l] = RC_LENS[rnd(8)];
        for (s = 0; s < p->base[l]; s++)
            if (rnd(2))
                p->s[l][s].n = 1 + rnd(127), p->s[l][s].gate = 1 + rnd(255), p->s[l][s].fl = rnd(256);
    }
    p->style = rnd(TK_NSTYLE), p->var = rnd(256), p->vst = rnd(11);
}
/* the model: every state a slot may come back as (the last one known to be in flash, and all since) */
#define NH 24u
static rc_pat_t hist[BK_NSLOT][NH];
static uint8_t hdel[BK_NSLOT][NH], nh[BK_NSLOT];
static void model(uint32_t s, const rc_pat_t *p)
{
    if (nh[s] == NH) {                              /* (never: the test settles before) */
        fails++;
        return;
    }
    if (p) hist[s][nh[s]] = *p, hdel[s][nh[s]] = 0; else hdel[s][nh[s]] = 1;
    nh[s]++;
}
static void settle(uint32_t s)                      /* the flash has the newest: only that may come back */
{
    hist[s][0] = hist[s][nh[s] - 1u], hdel[s][0] = hdel[s][nh[s] - 1u], nh[s] = 1;
}
static void model_poll(uint32_t playing)
{
    uint8_t was[BK_NSLOT];
    uint32_t s;
    memcpy(was, bk.pend, sizeof was);
    sim_ms += 16;
    sq.playing = playing;
    bk_poll(!playing);
    for (s = 0; s < BK_NSLOT; s++)
        if (was[s] && !bk.pend[s])
            settle(s);
}
/* (a slot's content seen by anyone: only the steps written count) */
static int same(const rc_pat_t *a, const rc_pat_t *b)
{
    uint32_t l, s;
    if (memcmp(a->d, b->d, sizeof a->d) || a->style != b->style || a->var != b->var || a->vst != b->vst)
        return 0;
    for (l = 0; l < RC_NL; l++) {
        if (a->len[l] != b->len[l] || a->base[l] != b->base[l])
            return 0;
        for (s = 0; s < a->base[l]; s++)
            if (memcmp(&a->s[l][s], &b->s[l][s], sizeof a->s[l][s]))
                return 0;
    }
    return 1;
}
static void check_all(const char *what, uint32_t seed, int32_t cut)
{
    uint32_t s, i;
    memset(&bk, 0, sizeof bk);
    bk_scan();
    for (s = 0; s < BK_NSLOT; s++) {
        uint32_t ok = 0;
        for (i = 0; i < nh[s]; i++)
            ok |= hdel[s][i] ? !bk.have[s] : bk.have[s] && same(&hist[s][i], &bk.pat[s]);
        CHECK(ok, "%s seed %u cut %d: slot %u came back %s (%u states possible)", what, seed, cut, s, bk.have[s] ? "as something else" : "empty", nh[s]);
        /* what came back is the state now */
        if (bk.have[s]) hist[s][0] = bk.pat[s];
        hdel[s][0] = !bk.have[s], nh[s] = 1;
    }
}
static uint32_t ops;                                /* flash operations so far */
static void scenario(uint32_t steps, uint32_t *playing)
{
    uint32_t i, k;
    for (i = 0; i < steps; i++) {
        uint32_t s = rnd(rnd(4) ? 12 : BK_NSLOT), r = rnd(100);
        rc_pat_t p;
        if (r < 12 && nh[s] < NH - 1u)
            rand_pat(&p), bk_store(s, &p, 0), model(s, &p);
        else if (r < 15 && nh[s] < NH - 1u && (bk.have[s] || bk.home[s] != 255u))
            bk_delete(s), model(s, 0);
        else if (r < 17)
            *playing ^= 1u;
        for (k = rnd(12); k; k--)
            model_poll(*playing);
    }
}
int main(int argc, char **argv)
{
    uint32_t seed, i, s, playing, nseed = argc > 1 ? 400 : 120, total_erase = 0, maxpend = 0;
    int32_t cut;
    /* a flash with something else in it: cleared while stopped, then all of it is there */
    for (i = 0; i < sizeof flash_img; i++) flash_img[i] = (uint8_t)(i * 37u + (i >> 9));
    sq.dauto = 16;
    bk_scan();
    CHECK(bk.on && !bk_count() && bk_free_units() == 0u, "a foreign flash reads as patterns");
    for (s = 0; s < BK_NSLOT; s++) hdel[s][0] = 1, nh[s] = 1;
    {
        rc_pat_t p;
        rand_pat(&p), bk_store(3, &p, 0), model(3, &p);
        for (i = 0; i < 400u; i++) model_poll(1);
        CHECK(bk.pend[3] && !bk.nerase, "no room while playing: kept in RAM, nothing erased");
        for (i = 0; i < 400u; i++) model_poll(0);
        CHECK(!bk.pend[3] && bk_free_units() >= BK_NU - 2u, "stopped: cleared and stored (free %u)", bk_free_units());
        check_all("foreign", 0, -1);
    }
    /* no cuts: long random use, everything reaches the flash, room comes back */
    for (seed = 1; seed <= 40u; seed++) {
        rs = seed * 7919u, playing = 0;
        scenario(400, &playing);
        for (i = 0; i < 3000u; i++) model_poll(0);
        for (s = 0; s < BK_NSLOT; s++) CHECK(!bk.pend[s], "seed %u: slot %u never reached the flash", seed, s);
        CHECK(bk.on && !bk.victim, "seed %u: bank off or stuck", seed);
        {
            uint32_t live = 0, k, l, d, empty = 0, dead = 0;
            for (k = 0; k < BK_SECT; k++) bk_sector(k, &l, &d), live += l, dead += d, empty += bk_sector_free(k) == BK_UPS;
            CHECK(empty >= 1u, "seed %u: no erased sector kept back", seed);
            CHECK(bk_free_units() >= BK_FREE_WANT || !dead, "seed %u: %u free, %u to clear left", seed, bk_free_units(), dead);
        }
        total_erase += bk.nerase;
        check_all("no cut", seed, -1);
    }
    printf("  40 long sessions: %u sector erases\n", total_erase);
    /* 40 long patterns (two units each) and changes to them all the time */
    for (s = 0; s < BK_NPAT; s++) {
        rc_pat_t p;
        rand_pat(&p), p.base[0] = p.base[1] = p.base[2] = p.len[0] = 64;
        bk_store(s, &p, 0), model(s, &p);
        for (i = 0; i < 60u; i++) model_poll(0);
    }
    for (i = 0; i < 4000u; i++) model_poll(0);
    for (s = 0; s < BK_NPAT; s++) CHECK(!bk.pend[s], "the biggest bank: slot %u is not in flash", s);
    for (seed = 0; seed < 200u; seed++) {
        rc_pat_t p;
        s = rnd(BK_NPAT);
        rand_pat(&p), p.base[0] = p.base[1] = p.base[2] = 64;
        bk_store(s, &p, 0), model(s, &p);
        for (i = 0; i < 400u; i++) model_poll(0);
        CHECK(!bk.pend[s], "the biggest bank, change %u: slot %u stuck (free %u)", seed, s, bk_free_units());
    }
    check_all("biggest", 0, -1);
    /* the cuts */
    for (seed = 1; seed <= nseed; seed++) {
        static uint8_t img0[sizeof flash_img];
        static rc_pat_t h0[BK_NSLOT];
        static uint8_t d0[BK_NSLOT];
        memcpy(img0, flash_img, sizeof img0);
        for (s = 0; s < BK_NSLOT; s++) h0[s] = hist[s][0], d0[s] = hdel[s][0];
        for (cut = 1; cut < 200; cut += seed % 4u ? 1 + (int32_t)(seed % 7u) : 1) {
            memcpy(flash_img, img0, sizeof img0);
            for (s = 0; s < BK_NSLOT; s++) hist[s][0] = h0[s], hdel[s][0] = d0[s], nh[s] = 1;
            memset(&bk, 0, sizeof bk);
            sim_cut = -1;
            bk_scan();
            rs = seed * 104729u;
            playing = seed & 1u;
            sim_cut = cut;
            for (i = 0; i < 40u && sim_cut; i++) {
                scenario(1, &playing);
                for (s = 0; s < BK_NSLOT; s++) if (nh[s] > maxpend) maxpend = nh[s];
            }
            /* (after the cut nothing works any more; what the RAM did since does not count, but the model keeps every
             * state it saw, so the check is on what came before and at the cut) */
            sim_cut = -1;
            check_all("cut", seed, cut);
            if (i == 40u)
                break;                              /* the scenario was over before the cut */
            /* and the bank works on from there */
            if (cut % 9 == 0) {
                rc_pat_t p;
                rand_pat(&p), bk_store(5, &p, 0), model(5, &p);
                for (i = 0; i < 2500u; i++) model_poll(0);
                CHECK(!bk.pend[5], "seed %u cut %d: the bank is stuck after it", seed, cut);
                check_all("after the cut", seed, cut);
            }
            ops++;
        }
    }
    printf("bank_test: %u power cuts, %u failed\n", ops, fails);
    return fails != 0u;
}
