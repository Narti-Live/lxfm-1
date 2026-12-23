/* TAKT host test: the generators and the sequencer. Knob rules checked, MIDI files written for listening.
 *   seq_test [outdir] */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define MAXEV 200000
static struct { uint32_t t; uint32_t pkt; } evs[MAXEV];
static uint32_t nevs, cur_s;
#define MO_USB(P_) (nevs < MAXEV ? (evs[nevs].t = cur_s, evs[nevs++].pkt = (P_)) : 0)
#include "../../firmware/takt/tk_core.h"
#include "../../firmware/takt/tk_mout.c"
#include "../../firmware/takt/tk_gen.c"
#include "../../firmware/takt/tk_seq.c"

static int32_t buf[512];
static void run_bars(uint32_t bars)
{
    uint32_t s = cur_s, end;
    sq.req_start = 1;
    end = s + (uint32_t)((uint64_t)bars * 4u * 60u * MO_FS / sq.k.bpm);
    for (; s < end; s += 256) { cur_s = s; sq_block(s, 256); mo_render(buf, 256, s); }
    sq.req_stop = 1;
    for (uint32_t k = 0; k < 40; k++, s += 256) { cur_s = s; sq_block(s, 256); mo_render(buf, 256, s); }
    cur_s = s;
}
static uint32_t count(uint32_t ch, uint32_t note, int on)
{
    uint32_t i, c = 0;
    for (i = 0; i < nevs; i++) {
        uint32_t p = evs[i].pkt, st = (p >> 8) & 0xFF, n = (p >> 16) & 0x7F, v = p >> 24;
        if ((st & 0xF0) == 0x90 && (st & 15) == ch - 1 && (note == 999 || n == note) && (on ? v > 0 : v == 0))
            c++;
    }
    return c;
}
static void write_mid(const char *path, uint32_t bpm)
{
    FILE *f = fopen(path, "wb");
    uint8_t trk[1 << 20];
    uint32_t n = 0, i, last = 0, tempo = 60000000u / bpm;
    #define B(x) (trk[n++] = (uint8_t)(x))
    B(0); B(0xFF); B(0x51); B(3); B(tempo >> 16); B(tempo >> 8); B(tempo);
    for (i = 0; i < nevs && n < sizeof trk - 16; i++) {
        uint32_t p = evs[i].pkt, st = (p >> 8) & 0xFF;
        if (st >= 0xF0) continue;
        uint32_t tk = (uint32_t)((uint64_t)evs[i].t * 960u * bpm / (60u * MO_FS)), d = tk - last, k;
        uint8_t vb[5]; int m = 0;
        last = tk;
        vb[m++] = d & 0x7F;
        while (d >>= 7) vb[m++] = 0x80 | (d & 0x7F);
        for (k = m; k-- > 0;) B(vb[k]);
        B(st); B((p >> 16) & 0x7F); B((p >> 24) & 0x7F);
    }
    B(0); B(0xFF); B(0x2F); B(0);
    uint8_t hd[22] = {'M','T','h','d',0,0,0,6,0,0,0,1,960>>8,960&255,'M','T','r','k',n>>24,n>>16,n>>8,n};
    fwrite(hd, 1, 22, f); fwrite(trk, 1, n, f); fclose(f);
}
static int fails;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL: "); printf(__VA_ARGS__); printf("\n"); fails++; } } while (0)

int main(int argc, char **argv)
{
    const char *out = argc > 1 ? argv[1] : "/tmp";
    uint32_t st;
    mo_init();
    tk_knobs_default(&sq.k);
    sq.k.cr = 0;                                    /* (the style runs: each synth on its own; C&R tested below) */
    /* every style: MIDI file + sanity */
    for (st = 0; st < TK_NSTYLE; st++) {
        sq.k.swing = st == ST_HOUSE ? 57 : 50;
        char path[256];
        nevs = 0;
        sq.pat.style = (uint8_t)st;
        tk_gen_drums(&sq.pat, 1000 + st);
        tk_gen_melody(&sq.pat, 0, 2000 + st);
        tk_gen_melody(&sq.pat, 1, 3000 + st);
        sq.k.dlen = 3; sq.k.l[0].len = sq.k.l[1].len = 10; sq.k.denergy = 70; sq.k.l[0].energy = sq.k.l[1].energy = 65; sq.k.bpm = st == ST_DUB ? 122 : st == ST_ELECTRO ? 128 : st == ST_HOUSE ? 123 : st == ST_BREAKS ? 130 : st == ST_GROOVE ? 144 : st == ST_DEEP ? 123 : st == ST_TRIP ? 86 : 132;
        run_bars(16);
        snprintf(path, sizeof path, "%s/takt_%s.mid", out, TK_STYLE_NAME[st]);
        write_mid(path, sq.k.bpm);
        printf("%-8s kicks %3u snares %3u claps %3u hats %3u/%3u perc %3u/%3u/%3u A on %3u off %3u B on %3u off %3u | queue max %u drops %u\n",
               TK_STYLE_NAME[st], count(10, 36, 1), count(10, 38, 1), count(10, 39, 1), count(10, 44, 1) + count(10, 46, 1),
               count(10, 49, 1) + count(10, 51, 1), count(10, 45, 1), count(10, 50, 1), count(10, 56, 1), count(1, 999, 1),
               count(1, 999, 0), count(2, 999, 1), count(2, 999, 0), mo.peak_q, mo.drops);
        CHECK(count(10, 36, 1) >= 16, "%s: kick plays", TK_STYLE_NAME[st]);
        CHECK(count(10, 38, 1) + count(10, 39, 1) >= 16 || tk_hypno_family(st), "%s: a backbeat"   /* (techno: often no clap at all) */, TK_STYLE_NAME[st]);
        CHECK(count(1, 999, 1) <= count(1, 999, 0), "%s: every SYN A note ends (on %u off %u)", TK_STYLE_NAME[st], count(1, 999, 1), count(1, 999, 0));
        CHECK(count(2, 999, 1) <= count(2, 999, 0), "%s: every SYN B note ends (on %u off %u)", TK_STYLE_NAME[st], count(2, 999, 1), count(2, 999, 0));
        CHECK(count(1, 999, 1) > 8 && count(2, 999, 1) > 8, "%s: both synths play", TK_STYLE_NAME[st]);
    }
    /* GROOVE: a straight kick on every quarter, the off-beat hat, the backbeat clap, congas, over 30 patterns */
    {
        uint32_t i, s, straight = 0, offhat = 0, back = 0, conga = 0;
        for (i = 0; i < 30u; i++) {
            sq.pat.style = ST_GROOVE;
            tk_gen_drums(&sq.pat, 9100 + i * 13u);
            uint32_t ok = 1, oh = 0, cl = 0, cg = 0;
            for (s = 0; s < TK_DMAX; s++) {
                if ((s & 3u) == 0u && !sq.pat.d[V_KICK].s[s].vel) ok = 0;
                if ((s & 3u) == 2u && sq.pat.d[V_HH1].s[s].vel) oh++;
                if ((s & 15u) == 12u && sq.pat.d[V_CLAP].s[s].vel) cl++;
                if (sq.pat.d[V_DRUM1].s[s].vel || sq.pat.d[V_DRUM2].s[s].vel || sq.pat.d[V_MULTI].s[s].vel) cg++;
            }
            straight += ok; offhat += oh >= 12u; back += cl >= 3u || sq.pat.d[V_SNARE].s[12].vel; conga += cg >= 8u;
        }
        printf("GROOVE   30 patterns: straight kick %u, off-beat hat %u, backbeat %u, percussion %u\n", straight, offhat, back, conga);
        CHECK(straight >= 27, "GROOVE: the kick on every quarter (%u of 30)", straight);
        CHECK(offhat >= 20, "GROOVE: the off-beat hat (%u of 30)", offhat);
        CHECK(conga >= 25, "GROOVE: the percussion grooves (%u of 30)", conga);
    }
    /* knob rules on PEAK */
    sq.pat.style = ST_PEAK; tk_gen_drums(&sq.pat, 77); tk_gen_melody(&sq.pat, 0, 78); tk_gen_melody(&sq.pat, 1, 79);
    sq.k.dlen = 1; sq.k.l[0].len = sq.k.l[1].len = 8; sq.k.bpm = 130;
    {
        uint32_t k50, k100, k25, k0, h100, hp0, kp0, sn100, sn0, m100, m20;
        sq.k.dprob = 100;
        sq.k.denergy = 50; nevs = 0; run_bars(8); k50 = count(10, 36, 1);
        sq.k.denergy = 100; nevs = 0; run_bars(8); k100 = count(10, 36, 1); h100 = count(10, 44, 1) + count(10, 46, 1); sn100 = count(10, 39, 1);
        sq.k.denergy = 25; nevs = 0; run_bars(8); k25 = count(10, 36, 1);
        sq.k.denergy = 0; nevs = 0; run_bars(8); k0 = count(10, 36, 1);
        printf("kick by energy: 100%% %u, 50%% %u, 25%% %u, 0%% %u\n", k100, k50, k25, k0);
        CHECK(k50 == k100, "kick untouched above 12 o'clock (%u vs %u)", k50, k100);
        CHECK(k25 < k50 && k25 > 0, "kick thins below 12 o'clock (%u)", k25);
        sq.k.denergy = 100; sq.k.dprob = 0; nevs = 0; run_bars(8);
        kp0 = count(10, 36, 1); hp0 = count(10, 44, 1) + count(10, 46, 1); sn0 = count(10, 39, 1);
        printf("probability 0: kick %u (was %u) hats %u (was %u) clap %u (was %u)\n", kp0, k100, hp0, h100, sn0, sn100);
        CHECK(kp0 == k100 && hp0 == h100, "probability never touches kick or hats");
        CHECK(sn0 == 0, "probability 0 silences the others");
        sq.k.dprob = 100;
        sq.k.l[1].energy = 100; sq.k.l[1].prob = 100; nevs = 0; run_bars(8); m100 = count(2, 999, 1);
        uint32_t a100 = count(1, 999, 1);
        sq.k.l[1].prob = 20; nevs = 0; run_bars(8); m20 = count(2, 999, 1);
        printf("SYN B notes: prob 100%% %u, 20%% %u (SYN A meanwhile %u, %u)\n", m100, m20, a100, count(1, 999, 1));
        CHECK(m20 < m100 / 2, "melody probability thins");
        CHECK(count(1, 999, 1) * 10 > a100 * 7, "SYN B's knob leaves SYN A alone");
        sq.k.l[1].mute = 1; nevs = 0; run_bars(4);
        CHECK(count(2, 999, 1) == 0 && count(1, 999, 1) > 0, "SYN B muted alone");
        sq.k.l[1].mute = 0;
        /* divisions and lengths */
        sq.k.l[1].prob = 100; sq.k.l[1].energy = 100;
        for (uint32_t d = 0; d < TK_NDIV; d++) {
            sq.k.l[1].div = (uint8_t)d; nevs = 0; run_bars(4);
            printf("SYN B div %-5s notes in 4 bars %u\n", TK_DIV_NAME[d], count(2, 999, 1));
        }
        sq.k.l[1].div = 2;
        {   /* TRIPLETS: 1/16 -> 1/16T: 3 notes where 2 were */
            uint32_t straight, trip;
            sq.k.l[1].len = 9; sq.k.trip = 0; nevs = 0; run_bars(4); straight = count(2, 999, 1);
            sq.k.trip = 1; nevs = 0; run_bars(4); trip = count(2, 999, 1);
            sq.k.trip = 0;
            printf("SYN B 1/16 vs triplets, 4 bars: %u / %u notes\n", straight, trip);
            CHECK(trip * 10u > straight * 12u, "triplets play more steps in the same time");
        }
    }
    {   /* CALL AND RESPONSE: A silent in B's windows; ECHO: B answers with A's rhythm */
        uint32_t i, a_in_b = 0, a_tot = 0, b_in_b = 0, b_tot = 0;
        memset(&tk_set, 0, sizeof tk_set);          /* (a fresh set: the same melodies whatever played before) */
        sq.k.l[0].energy = sq.k.l[1].energy = 100; sq.k.l[0].prob = sq.k.l[1].prob = 100;
        sq.k.l[0].div = sq.k.l[1].div = 2; sq.k.trip = 0;
        for (uint32_t mode = 1; mode <= 2; mode++) {
            uint32_t bar = (uint32_t)((uint64_t)4u * 60u * MO_FS / 130u), s0, seed;
            a_in_b = a_tot = b_in_b = b_tot = 0;
            for (seed = 0; seed < 6u; seed++) {     /* six PEAK patterns: the property, not one melody's luck */
                sq.pat.style = ST_PEAK; tk_gen_drums(&sq.pat, 5 + seed * 10u);
                tk_gen_melody(&sq.pat, 0, 6 + seed * 10u); tk_gen_melody(&sq.pat, 1, 7 + seed * 10u);
                sq.k.cr = (uint8_t)mode; sq.k.crspan = 1; sq.k.bpm = 130;
                nevs = 0; s0 = cur_s + 64; run_bars(8);
                for (i = 0; i < nevs; i++) {
                    uint32_t p = evs[i].pkt, st = (p >> 8) & 0xFF, v = p >> 24, rel = evs[i].t - s0, odd = (rel / bar) & 1u;
                    if ((st & 0xF0) != 0x90 || !v) continue;
                    if ((st & 15) == 0) { a_tot++; a_in_b += odd; }
                    if ((st & 15) == 1) { b_tot++; b_in_b += odd; }
                }
            }
            printf("call & response %s (6 patterns): SYN A %u notes (%u in B's bars), SYN B %u notes (%u in its own bars)\n",
                   TK_CR_NAME[mode], a_tot, a_in_b, b_tot, b_in_b);
            CHECK(a_tot > 40 && a_in_b * 10 < a_tot, "A rests while B answers");
            CHECK(b_in_b * 10 > b_tot * 6, "B mostly answers in its own bars");
        }
        {   /* HYPNO: the call never stops, SYN B answers one bar in four */
            uint32_t bar = (uint32_t)((uint64_t)4u * 60u * MO_FS / 130u), s0, aw[4] = {0}, bw[4] = {0};
            sq.pat.style = ST_HYPNO; tk_gen_melody(&sq.pat, 0, 16); tk_gen_melody(&sq.pat, 1, 17);
            sq.k.cr = 1;
            nevs = 0; s0 = cur_s + 64; run_bars(8);
            for (i = 0; i < nevs; i++) {
                uint32_t p = evs[i].pkt, st = (p >> 8) & 0xFF, v = p >> 24, w = ((evs[i].t - s0) / bar) & 3u;
                if ((st & 0xF0) != 0x90 || !v) continue;
                if ((st & 15) == 0) aw[w]++;
                if ((st & 15) == 1) bw[w]++;
            }
            printf("HYPNO call & response: SYN A per bar of 4: %u %u %u %u, SYN B: %u %u %u %u\n", aw[0], aw[1], aw[2], aw[3],
                   bw[0], bw[1], bw[2], bw[3]);
            CHECK(aw[0] && aw[1] && aw[2] && aw[3], "HYPNO: SYN A keeps turning in every bar");
        }
        sq.k.cr = 0;
    }
    {   /* every new pattern differs: 20 dice of the hats, the distance to the one before */
        uint32_t i, mind = 999;
        for (uint32_t st2 = 0; st2 < TK_NSTYLE; st2++) {
            sq.pat.style = (uint8_t)st2;
            tk_gen_drums(&sq.pat, 1);
            mind = 999;
            for (i = 0; i < 20; i++) {
                tk_pat_t before = sq.pat;
                uint32_t d = 0, v;
                tk_gen_drums(&sq.pat, 100 + i);
                for (v = 0; v < TK_NV; v++)
                    d += trk_dist(&before.d[v], &sq.pat.d[v]);
                if (d < mind) mind = d;
            }
            printf("%-8s new drums: the smallest change over 20 presses %u\n", TK_STYLE_NAME[st2], mind);
            CHECK(mind >= 120, "%s: a new pattern is a new idea", TK_STYLE_NAME[st2]);
        }
        sq.pat.style = ST_BREAKS;
        for (i = 0; i < 10; i++) {
            uint32_t v0 = sq.pat.var;
            tk_gen_voice(&sq.pat, V_KICK, 300 + i);
            CHECK(sq.pat.var != v0, "breaks: a new figure every time");
        }
    }
    {   /* the groove library: every grid lays where it was transcribed; NEW DRUMS uses them, and not twice running */
        uint32_t g, i, v, s, bad = 0, used[TK_NSTYLE] = {0}, rep = 0;
        tk_dtrk_t t;
        for (g = 0; g < TK_NGROOVE; g++) {
            for (v = 0; v < TK_NV; v++) {
                uint32_t m[2] = {0, 0}, gh[2] = {0, 0}, nm[2] = {0, 0};
                if (!lib_has(g, v)) continue;
                for (i = 0; i < TK_GROOVE[g].n; i++) {
                    const tk_lent_t *e = &TK_LENT[TK_GROOVE[g].first + i];
                    if (e->v != v) continue;
                    m[0] |= e->b[0], m[1] |= e->b[1];
                    if (e->fl & LF_GHOST) gh[0] |= e->b[0], gh[1] |= e->b[1];
                    else nm[0] |= e->b[0], nm[1] |= e->b[1];
                }
                lib_st = ST_HOUSE;                  /* (the grids as written; techno softens its backbeat:
                                                     * cheese_test checks that) */
                lib_voice(g, v, &t);
                for (s = 0; s < 32u; s++) {
                    uint32_t want = (m[s >> 4] >> (s & 15u)) & 1u, ghost = ((gh[s >> 4] & ~nm[s >> 4]) >> (s & 15u)) & 1u;
                    if ((t.s[s].vel != 0) != want || (want && ghost && (t.s[s].vel > 70 || t.s[s].prio <= 100)) || (want && !ghost && t.s[s].vel < 80)) printf("  %s v%u step %u vel %u prio %u ghost %u\n", TK_GROOVE[g].name, v, s, t.s[s].vel, t.s[s].prio, ghost);
                    if ((t.s[s].vel != 0) != want) bad++;
                    if (want && ghost && (t.s[s].vel > 70 || t.s[s].prio <= 100)) bad++;
                    if (want && !ghost && t.s[s].vel < 80) bad++;
                }
                if (v == V_KICK && (m[0] & 1u) && t.s[0].prio != 0) bad++;   /* the one is the core */
            }
        }
        printf("groove library: %u grooves, %u wrong steps\n", TK_NGROOVE, bad);
        CHECK(bad == 0, "every transcribed grid lays as written");
        for (uint32_t st2 = 1; st2 < TK_NSTYLE; st2++) {   /* (HYPNO makes its own polymetric loops) */
            int last = -2;
            uint64_t seen = 0;
            uint32_t nfit = 0, nseen = 0;
            sq.pat.style = (uint8_t)st2;
            for (g = 0; g < TK_NGROOVE; g++) nfit += (uint32_t)lib_fits(g, st2);
            if (!nfit)                              /* (a style with only its own grammar: TRIP) */
                continue;
            for (i = 0; i < 30; i++) {
                tk_gen_drums(&sq.pat, 900 + i * 13);
                if (tk_groove_last >= 0) {
                    if (!(seen & LIB_BIT(tk_groove_last))) nseen++;
                    seen |= LIB_BIT(tk_groove_last);
                    used[st2]++;
                    CHECK(lib_fits((uint32_t)tk_groove_last, st2), "a groove of the style");
                    if (tk_groove_last == last) rep++;
                }
                last = tk_groove_last;
            }
            printf("%-8s NEW DRUMS: %u of 30 presses a transcribed groove, %u of its %u grooves heard\n",
                   TK_STYLE_NAME[st2], used[st2], nseen, nfit);
            CHECK(st2 == ST_GROOVE ? nseen >= 3u : (st2 == ST_HOUSE || nseen * 2 >= nfit) && nseen >= (nfit < 5u ? nfit - 1u : 5u),
                  "the library of the style comes round");   /* (HOUSE: its own grammar first, the grids now and then) */
            CHECK(used[st2] >= (st2 == ST_HOUSE || st2 == ST_GROOVE ? 3 : 8) && used[st2] <= 26, "grooves and generated patterns both come");
        }
        CHECK(rep == 0, "never the same groove twice running");
    }
    {   /* DRUM CHECK: every DRM1 note in turn, one a beat, on the drum channel */
        uint32_t s = cur_s, end = s + (uint32_t)(11u * 60u * MO_FS / sq.k.bpm), i, seen = 0, other = 0, k;
        sq.test = 2; sq.playing = 0;
        uint32_t n0 = nevs;
        for (; s < end; s += 256) { cur_s = s; sq_block(s, 256); mo_render(buf, 256, s); }
        for (i = n0; i < nevs; i++) {
            uint32_t p = evs[i].pkt, st = (p >> 8) & 0xFF, n = (p >> 16) & 0x7F, vel = p >> 24;
            if ((st & 0xF0) != 0x90 || !vel) continue;
            for (k = 0; k < 10; k++) if (n == TK_CHECK_NOTE[k] && (st & 15) == sq.k.dch - 1u) { seen |= 1u << k; break; }
            if (k == 10) other++;
        }
        sq.test = 0; cur_s = s;
        printf("drum check: notes heard 0x%03X, others %u\n", seen, other);
        CHECK(seen == 0x3FF && !other, "DRUM CHECK plays all ten DRM1 notes and nothing else");
    }
    {   /* DRM1 LEARN: stopped, only the chosen voice's note, on the drum channel, once a beat */
        uint32_t s = cur_s, end, v, bad = 0;
        for (v = 0; v < TK_NV; v++) {
            uint32_t n0 = nevs, i, mine = 0, other = 0;
            sq.learn = (uint8_t)(v + 1u);
            end = s + (uint32_t)(4u * 60u * MO_FS / sq.k.bpm);   /* one bar */
            for (; s < end; s += 256) { cur_s = s; sq_block(s, 256); mo_render(buf, 256, s); }
            for (i = n0; i < nevs; i++) {
                uint32_t p = evs[i].pkt, st = (p >> 8) & 0xFF, n = (p >> 16) & 0x7F, vel = p >> 24;
                if ((st & 0xF0) != 0x90 || !vel) continue;
                if ((st & 15) == sq.k.dch - 1u && n == TK_NOTE[v]) mine++; else other++;
            }
            if (mine < 3 || mine > 5 || other) bad++;
        }
        sq.learn = 0;
        cur_s = s;
        printf("DRM1 learn: %u voices wrong\n", bad);
        CHECK(bad == 0, "DRM1 LEARN sends only the chosen voice's note, once a beat");
    }
    {   /* HYPNO energy: breakdown, ambient beat, opening, build, peak */
        static const uint8_t EN[5] = {5, 15, 30, 55, 100};
        uint32_t e, v, bad = 0, polys = 0, tries;
        for (tries = 0; tries < 6; tries++) {
            sq.pat.style = ST_HYPNO; tk_gen_drums(&sq.pat, 300 + tries);
            for (v = 1; v < TK_NV; v++) polys += sq.pat.d[v].len && sq.pat.d[v].len < 16u && sq.pat.d[v].s[0].vel + 1u;
        }
        printf("HYPNO: %u polymetric loops in 6 patterns\n", polys);
        CHECK(polys >= 8, "HYPNO: percussion on loops of their own lengths");
        sq.pat.style = ST_HYPNO; tk_gen_drums(&sq.pat, 321);
        sq.k.dprob = 100; sq.k.mutes = 0;
        printf("HYPNO energy  kick(vel)  hat1  hat2  perc(d1 d2 multi)  snare clap\n");
        for (e = 0; e < 5; e++) {
            uint32_t c[TK_NV] = {0}, kv = 0, i;
            sq.k.denergy = EN[e];
            nevs = 0; run_bars(4);
            for (i = 0; i < nevs; i++) {
                uint32_t p2 = evs[i].pkt, st = (p2 >> 8) & 0xFF, n = (p2 >> 16) & 0x7F, vel = p2 >> 24;
                if ((st & 0xF0) != 0x90 || !vel || (st & 15) != sq.k.dch - 1u) continue;
                for (v = 0; v < TK_NV; v++)
                    if (n == TK_NOTE[v] || n == TK_NOTE_OPEN[v]) { c[v]++; if (v == V_KICK) kv = vel; break; }
            }
            printf("  %3u %%       %3u(%3u)  %4u  %4u  %4u %3u %3u          %3u %3u\n", EN[e], c[V_KICK], kv, c[V_HH1], c[V_HH2],
                   c[V_DRUM1], c[V_DRUM2], c[V_MULTI], c[V_SNARE], c[V_CLAP]);
            if (EN[e] < 10 && c[V_KICK]) bad++;
            if (EN[e] >= 10 && EN[e] < 20 && (c[V_KICK] < 15 || kv > 95)) bad++;
            if (EN[e] >= 20 && c[V_KICK] < 15) bad++;
            if (EN[e] <= 30 && (c[V_SNARE] > 4 || c[V_HH1] > 20)) bad++;
            if (EN[e] == 100 && c[V_HH1] < 30) bad++;
        }
        sq.k.denergy = 100;
        CHECK(bad == 0, "HYPNO: the energy knob walks breakdown -> ambient -> opening -> build -> peak");
    }
    printf("encoder: %u bytes drawn, queue max %u, drops %u\n", mo.sent, mo.peak_q, mo.drops);
    CHECK(mo.drops == 0, "no MIDI bytes dropped");
    /* DEEP: four to the floor, the off-beat hat, 2 and 4 (or the microhouse single clap), room left: fewer hits
     * than GROOVE; every flavour comes up */
    {
        uint32_t i, s, straight = 0, offhat = 0, back = 0, flav = 0, hits_d = 0, hits_g = 0;
        for (i = 0; i < 40u; i++) {
            uint32_t ok = 1, oh = 0, cl = 0, v;
            sq.pat.style = ST_DEEP;
            tk_gen_drums(&sq.pat, 7100 + i * 17u);
            if (tk_groove_last < 0)
                flav |= 1u << dp_flav;
            for (s = 0; s < TK_DMAX; s++) {
                if ((s & 3u) == 0u && !sq.pat.d[V_KICK].s[s].vel) ok = 0;
                if ((s & 3u) == 2u && sq.pat.d[V_HH1].s[s].vel) oh++;
                if (((s & 15u) == 12u || (s & 15u) == 13u) && (sq.pat.d[V_CLAP].s[s].vel || sq.pat.d[V_SNARE].s[s].vel > 60u))
                    cl++;                           /* (a leftfield clap comes a 16th late; some grooves use the snare) */
                for (v = 0; v < TK_NV; v++)
                    hits_d += sq.pat.d[v].s[s].vel && sq.pat.d[v].s[s].prio <= 140u;
            }
            straight += ok; offhat += oh >= 12u; back += cl >= 3u;
            sq.pat.style = ST_GROOVE;
            tk_gen_drums(&sq.pat, 7100 + i * 17u);
            for (s = 0; s < TK_DMAX; s++)
                for (v = 0; v < TK_NV; v++)
                    hits_g += sq.pat.d[v].s[s].vel && sq.pat.d[v].s[s].prio <= 140u;
        }
        printf("DEEP     40 patterns: straight kick %u, off-beat hat %u, backbeat %u, flavours %x, hits at half energy %u vs GROOVE %u\n",
               straight, offhat, back, flav, hits_d, hits_g);
        CHECK(straight >= 36, "DEEP: four to the floor (%u of 40)", straight);
        CHECK(offhat >= 30, "DEEP: the off-beat hat (%u of 40)", offhat);
        CHECK(back >= 34, "DEEP: the backbeat on 4 (%u of 40)", back);
        CHECK(flav == 0x1Fu, "DEEP: all five flavours come up (%x)", flav);
        CHECK(hits_d < hits_g, "DEEP leaves more room than GROOVE (%u / %u)", hits_d, hits_g);
    }
    /* TRIP: the backbeat (or the half-time 3), loops of 2 and 4 bars, every flavour; the synths on one progression:
     * the bass's and the chords' first note in each bar on that bar's chord root */
    {
        uint32_t i, b, back = 0, l32 = 0, l64 = 0, flav = 0, agree = 0, bars = 0, four = 0;
        for (i = 0; i < 40u; i++) {
            uint32_t sn = 0, L, k4 = 1;
            sq.pat.style = ST_TRIP;
            tk_gen_drums(&sq.pat, 9300 + i * 19u);
            tk_gen_melody(&sq.pat, 0, 9400 + i * 7u);
            tk_gen_melody(&sq.pat, 1, 9500 + i * 7u);
            flav |= 1u << tr_flav;
            L = sq.pat.d[V_KICK].len;
            l32 += L == 32u, l64 += L == 64u;
            for (b = 0; b < L / 16u; b++) {
                const uint8_t *P = TR_PROG[sq.pat.var % TR_NPROG];
                uint32_t s, ra = 99, rb = 99;
                sn += sq.pat.d[V_SNARE].s[b * 16u + 12u].vel > 90u || sq.pat.d[V_SNARE].s[b * 16u + 8u].vel > 90u;
                for (s = 0; s < 4u; s++)
                    k4 &= sq.pat.d[V_KICK].s[b * 16u + s * 4u].vel != 0;
                for (s = 0; s < 16u && (ra == 99u || rb == 99u); s++) {
                    const tk_mstep_t *a = &sq.pat.m[0][b * 16u + s], *c = &sq.pat.m[1][b * 16u + s];
                    if (ra == 99u && a->on) ra = (a->deg + 7u * 3u) % 7u;
                    if (rb == 99u && c->on) rb = (uint32_t)((int32_t)c->deg + 7 * 3) % 7u;
                }
                bars++;
                agree += (ra == 99u || ra == P[b & 3u] || ra == (P[b & 3u] + 2u) % 7u || ra == (P[b & 3u] + 4u) % 7u ||
                          ra == (P[b & 3u] + 7u) % 7u) && (rb == 99u || rb == P[b & 3u]);
            }
            back += sn == L / 16u;
            four += k4;
        }
        printf("TRIP     40 patterns: backbeat %u, 2-bar loops %u, 4-bar loops %u, flavours %x, synths on the chord %u of %u bars, four-floor %u\n",
               back, l32, l64, flav, agree, bars, four);
        CHECK(back == 40u, "TRIP: the snare's backbeat in every bar (%u of 40)", back);
        CHECK(l32 >= 6u && l64 >= 20u, "TRIP: loops of 2 and of 4 bars (%u / %u)", l32, l64);
        CHECK(flav == 0x1Fu, "TRIP: all five flavours come up (%x)", flav);
        CHECK(agree * 100u >= bars * 95u, "TRIP: bass and chords agree with the progression (%u of %u bars)", agree, bars);
        CHECK(four == 0u, "TRIP: no four-to-the-floor (%u)", four);
    }
    printf(fails ? "%d FAILED\n" : "all passed\n", fails);
    return fails != 0;
}
