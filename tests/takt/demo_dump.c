/* writes TAKT's MIDI for a style to stdout: ./demo style alone bars bpm seed */
#include "../../web/takt/takt_sim.c"
int printf(const char *, ...); int atoi(const char *);
int main(int c, char **v)
{
    uint32_t n, i, st = atoi(v[1]), bars = atoi(v[3]), bpm = atoi(v[4]);
    sim_boot(atoi(v[5])); sq.panic = 0;
    ui_nts_set(3, 0); ui_style(st); sq.nts_alone = atoi(v[2]); sq.k.bpm = bpm;
    sq.k.l[0].energy = sq.k.l[1].energy = 65; sq.k.denergy = 60; sq.req_start = 1;
    for (n = 0; n < bars * 4u * 60u * 44100u / bpm / 256u; n++) {
        sim_block();
        for (i = 0; i < ev_n; i++) printf("%u %u %u %u %u\n", n, (ev_t[i] >> 8), (ev_p[i] >> 8) & 255u, (ev_p[i] >> 16) & 255u, ev_p[i] >> 24);
        ev_n = 0;
        if (!(n & 3u)) sim_ui(sim_ms += 23);
    }
}
