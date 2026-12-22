/* SPDX-License-Identifier: GPL-3.0-only
 * TAKT: 2026 */
/* ------------------------------------------------------------------ REC's pattern bank
 * 40 patterns (01 .. 40) and one more place for unsaved work (BK_WORK). All of them live in RAM, so SELECT never waits
 * for the flash; the flash keeps a copy that a power cut at any moment cannot spoil:
 *   - 12 sectors (0xC8000 .. 0xD3FFF, the drum firmware's third user sample), in units of 512 bytes. A pattern takes
 *     one unit, or two when its synth lines are long. A record is written to erased units only, checked by reading it
 *     back, and only then is the older one struck out (its first word programmed to 0). So a cut leaves the new one or
 *     the old one, never neither; if both are left, the higher number wins.
 *   - Saving works while the music plays: one page (up to 3 ms with interrupts off) at a time, right after an audio
 *     block, as the power-cut log does. Erasing stops the audio for ~50 ms, so it happens only while stopped and idle,
 *     and one erased sector is always kept back to move patterns into while the others are cleared.
 *   - Out of erased units in the middle of a set (after 30 saves or more): the pattern is safe in RAM and goes to flash
 *     at the next stop; the screen says so.
 * Nothing here is touched while the FM-1 is in GEN. */
#define BK_BASE 0xC8000u
#define BK_SECT 12u
#define BK_UNIT 512u
#define BK_UPS (4096u / BK_UNIT)
#define BK_NU (BK_SECT * BK_UPS)
#define BK_NPAT 40u
#define BK_WORK BK_NPAT                             /* the slot of the unsaved work */
#define BK_NSLOT (BK_NPAT + 1u)
#define BK_MAGIC 0x31505254u                        /* "TRP1"; 0: struck out; all ones: erased */
#define BK_FREE_WANT 48u                            /* erased units a set should start with */
enum { BU_FREE = 255, BU_DEAD = 254, BU_CONT = 253 };   /* a unit's state; else the slot of the record it starts */
typedef struct {
    uint32_t magic, crc, seq;                       /* crc: from seq to the payload's end */
    uint8_t slot, units;
    uint16_t len;                                   /* the payload's bytes */
} bk_hdr_t;
#define BK_HEAD 12u                                 /* the payload's fixed part */
#define BK_BUF 1024u
static struct {
    rc_pat_t pat[BK_NSLOT];
    uint8_t from[BK_NSLOT];                         /* (BK_WORK: which pattern it was made from) */
    uint8_t have[BK_NSLOT];                         /* the RAM has a pattern there */
    uint8_t pend[BK_NSLOT];                         /* the flash is behind the RAM (a change or a deletion) */
    uint8_t u[BK_NU];                               /* each unit's state */
    uint32_t useq[BK_NU];                           /* the record's number */
    uint8_t home[BK_NSLOT];                         /* the unit of the record in charge, 255 none */
    uint32_t seq;
    uint8_t on;                                     /* the flash has been read and answers */
    uint8_t fails;                                  /* writes that did not read back in a row */
    uint8_t busy, bslot, bunit, bunits, bver;       /* a record being written */
    uint32_t boff, blen;
    uint8_t ver[BK_NSLOT];                          /* counts each slot's changes (one made during its own write) */
    uint8_t victim;                                 /* a sector being emptied + 1 */
    uint32_t last_ms;
    uint32_t nerase, nprog;                         /* (for the tests) */
    uint8_t buf[BK_BUF] __attribute__((aligned(4)));
} bk TK_BIG;

static uint32_t bk_pack(uint32_t slot)              /* pattern -> bk.buf, header and all; its length */
{
    const rc_pat_t *p = &bk.pat[slot];
    uint8_t *b = bk.buf + sizeof(bk_hdr_t);
    uint32_t i, l, s;
    bk_hdr_t *h = (bk_hdr_t *)bk.buf;
    for (i = 0; i < BK_BUF; i++)
        bk.buf[i] = 0xFF;
    *b++ = 1, *b++ = p->style, *b++ = p->var, *b++ = p->vst;
    for (l = 0; l < RC_NL; l++)
        *b++ = p->len[l];
    for (l = 0; l < RC_NL; l++)
        *b++ = p->base[l];
    *b++ = bk.from[slot], *b++ = 0;
    for (l = 0; l < TK_NV; l++)
        for (s = 0; s < RC_NS; s++)
            *b++ = (uint8_t)(((p->d[l][s].vel >> 2) << 3) | (p->d[l][s].flag & 7u));
    for (l = 0; l < RC_NL; l++)
        for (s = 0; s < p->base[l]; s++)
            *b++ = p->s[l][s].n, *b++ = p->s[l][s].gate, *b++ = p->s[l][s].fl;
    h->magic = BK_MAGIC;
    h->seq = ++bk.seq;
    h->slot = (uint8_t)slot;
    h->len = (uint16_t)(b - (bk.buf + sizeof(bk_hdr_t)));
    i = (uint32_t)sizeof *h + h->len;
    h->units = (uint8_t)((i + BK_UNIT - 1u) / BK_UNIT);
    h->crc = ts_crc32(bk.buf + 8u, i - 8u);
    return i;
}
static int bk_unpack(const uint8_t *b, uint32_t len, rc_pat_t *p, uint8_t *from)
{
    uint32_t l, s;
    const uint8_t *e = b + len;
    if (len < BK_HEAD + TK_NV * RC_NS || b[0] != 1u)
        return -1;
    memset(p, 0, sizeof *p);
    p->style = b[1], p->var = b[2], p->vst = b[3];
    for (l = 0; l < RC_NL; l++)
        p->len[l] = b[4u + l], p->base[l] = b[7u + l];
    *from = b[10];
    if (!rc_valid(p))
        return -1;
    b += BK_HEAD;
    for (l = 0; l < TK_NV; l++)
        for (s = 0; s < RC_NS; s++, b++)
            p->d[l][s].vel = (uint8_t)((*b >> 3) ? ((*b >> 3) << 2) | 3u : 0u), p->d[l][s].flag = *b & 7u;
    for (l = 0; l < RC_NL; l++)
        for (s = 0; s < p->base[l]; s++, b += 3) {
            if (b + 3 > e)
                return -1;
            p->s[l][s].n = b[0] & 127u, p->s[l][s].gate = b[1], p->s[l][s].fl = b[2];
        }
    return 0;
}
/* a record at unit u into bk.buf: its header if it is whole, 0 if not */
static const bk_hdr_t *bk_read(uint32_t u)
{
    const bk_hdr_t *h = (const bk_hdr_t *)bk.buf;
    uint32_t n;
    if (ts_read(BK_BASE + u * BK_UNIT, bk.buf, BK_UNIT) || h->magic != BK_MAGIC || h->slot >= BK_NSLOT ||
        !h->units || h->units > 2u || u % BK_UPS + h->units > BK_UPS)
        return 0;
    n = (uint32_t)sizeof *h + h->len;
    if (n > h->units * BK_UNIT || (h->units == 2u && ts_read(BK_BASE + (u + 1u) * BK_UNIT, bk.buf + BK_UNIT, BK_UNIT)) ||
        ts_crc32(bk.buf + 8u, n - 8u) != h->crc)
        return 0;
    return h;
}
static int bk_blank(uint32_t u)
{
    uint32_t w[64], i, k;
    for (k = 0; k < BK_UNIT; k += sizeof w) {
        if (ts_read(BK_BASE + u * BK_UNIT + k, w, sizeof w))
            return 0;
        for (i = 0; i < 64u; i++)
            if (w[i] != 0xFFFFFFFFu)
                return 0;
    }
    return 1;
}
/* REC starts: what the flash holds. (A sample or anything else found there counts as used: it is cleared, sector by
 * sector, while stopped) */
static void bk_scan(void)
{
    uint32_t u, i, probe;
    for (i = 0; i < BK_NSLOT; i++)
        bk.home[i] = 255, bk.have[i] = bk.pend[i] = 0;
    bk.seq = 0, bk.busy = 0, bk.victim = 0, bk.fails = 0;
    bk.on = ts_read(BK_BASE, &probe, sizeof probe) == 0;
    for (u = 0; u < BK_NU; u++)
        bk.u[u] = BU_DEAD;
    if (!bk.on)
        return;
    for (u = 0; u < BK_NU; u++) {
        const bk_hdr_t *h = bk_read(u);
        uint32_t n, s, seq;
        static rc_pat_t p;
        uint8_t from;
        if (!h) {
            bk.u[u] = bk_blank(u) ? BU_FREE : BU_DEAD;
            continue;
        }
        n = h->units, s = h->slot, seq = h->seq;
        if (seq > bk.seq)
            bk.seq = seq;
        if (bk_unpack(bk.buf + sizeof *h, h->len, &p, &from) == 0) {
            bk.u[u] = (uint8_t)s;
            bk.useq[u] = seq;
            if (bk.home[s] == 255u || seq > bk.useq[bk.home[s]])
                bk.home[s] = (uint8_t)u, bk.pat[s] = p, bk.from[s] = from, bk.have[s] = 1;
        }
        if (n == 2u)
            bk.u[++u] = BU_CONT;
    }
}
static uint32_t bk_units_of(uint32_t slot)          /* what a slot's pattern takes */
{
    const rc_pat_t *p = &bk.pat[slot];
    return (uint32_t)sizeof(bk_hdr_t) + BK_HEAD + TK_NV * RC_NS + 3u * ((uint32_t)p->base[0] + p->base[1] + p->base[2]) > BK_UNIT ?
               2u : 1u;
}
static uint32_t bk_sector_free(uint32_t k)
{
    uint32_t u, n = 0;
    for (u = 0; u < BK_UPS; u++)
        n += bk.u[k * BK_UPS + u] == BU_FREE;
    return n;
}
/* what stands in sector k: units of records in charge (live), units to be cleared (dead) */
static void bk_sector(uint32_t k, uint32_t *live, uint32_t *dead)
{
    uint32_t u, on = 0;
    *live = *dead = 0;
    for (u = k * BK_UPS; u < (k + 1u) * BK_UPS; u++) {
        uint32_t s = bk.u[u];
        if (s == BU_FREE)
            continue;
        if (s < BK_NSLOT)
            on = bk.home[s] == u;
        else if (s == BU_DEAD)
            on = 0;
        if (on)
            (*live)++;
        else
            (*dead)++;
    }
}
/* erased units in a row for a record: in the sector already in use that fits it most tightly, never in the last erased
 * sector (that one is for moving patterns: mv). 255: none */
static uint32_t bk_alloc(uint32_t n, int mv)
{
    uint32_t k, empty = 0, best = 255, bestf = 99;
    for (k = 0; k < BK_SECT; k++)
        empty += bk_sector_free(k) == BK_UPS;
    for (k = 0; k < BK_SECT; k++) {
        uint32_t f = bk_sector_free(k), u;
        if (f < n || (bk.victim && bk.victim == k + 1u) || (f == BK_UPS && empty <= 1u && !mv))
            continue;
        if (f >= bestf)
            continue;
        for (u = k * BK_UPS; u + n <= (k + 1u) * BK_UPS; u++)
            if (bk.u[u] == BU_FREE && (n == 1u || bk.u[u + 1u] == BU_FREE)) {
                best = u, bestf = f;
                break;
            }
    }
    return best;
}
static uint32_t bk_free_units(void)
{
    uint32_t u, n = 0;
    for (u = 0; u < BK_NU; u++)
        n += bk.u[u] == BU_FREE;
    return n;
}
/* the record at u is struck out: its first word to 0 */
static int bk_strike(uint32_t u)
{
    uint32_t z = 0, back = 1;
    plat_flash_sync();
    bk.nprog++;
    if (ts_prog(BK_BASE + u * BK_UNIT, &z, sizeof z) || ts_read(BK_BASE + u * BK_UNIT, &back, sizeof back) || back)
        return -1;
    bk.u[u] = BU_DEAD;
    if ((u + 1u) % BK_UPS && u + 1u < BK_NU && bk.u[u + 1u] == BU_CONT)
        bk.u[u + 1u] = BU_DEAD;
    return 0;
}
/* the main loop, in REC: one flash operation at a time. idle: stopped and nothing sounding (erasing is allowed).
 * Returns 1 when a slot's flash copy has just caught up (bk.bslot), -1 when a write failed */
static int bk_poll(int idle)
{
    uint32_t i, k, u, slot;
    if (!bk.on)
        return 0;
    if (bk.busy) {                                  /* the next page of the record */
        uint32_t n = bk.blen - bk.boff > 256u ? 256u : bk.blen - bk.boff;
        plat_flash_sync();
        bk.nprog++;
        slot = bk.bslot;
        if (ts_prog(BK_BASE + bk.bunit * BK_UNIT + bk.boff, bk.buf + bk.boff, n) != 0)
            goto failed;
        bk.boff += n;
        if (bk.boff < bk.blen)
            return 0;
        bk.busy = 0;
        {
            uint32_t want = ((const bk_hdr_t *)bk.buf)->crc;
            const bk_hdr_t *h = bk_read(bk.bunit);  /* read back: never "SAVED" when it is not */
            if (!h || h->crc != want || h->seq != bk.useq[bk.bunit])
                goto failed;
        }
        bk.fails = 0;
        bk.u[bk.bunit] = (uint8_t)slot;
        if (bk.bunits == 2u)
            bk.u[bk.bunit + 1u] = BU_CONT;
        bk.home[slot] = bk.bunit;                   /* (the older record is struck out below, on the next passes) */
        if (bk.bver == bk.ver[slot])
            bk.pend[slot] = 0;
        return bk.pend[slot] ? 0 : 1;
failed:
        bk.busy = 0;
        bk.u[bk.bunit] = BU_DEAD;
        if (bk.bunits == 2u)
            bk.u[bk.bunit + 1u] = BU_DEAD;
        if (++bk.fails >= 4u)
            bk.on = 0;                              /* this flash does not take it: the RAM keeps the patterns */
        return -1;
    }
    for (u = 0; u < BK_NU; u++)                     /* older records of a slot: struck out */
        if (bk.u[u] < BK_NSLOT && bk.home[bk.u[u]] != u) {
            uint32_t s = bk.u[u], w, old = u;
            for (w = u + 1u; w < BK_NU; w++)        /* (the oldest first) */
                if (bk.u[w] == s && bk.home[s] != w && bk.useq[w] < bk.useq[old])
                    old = w;
            if (bk_strike(old) && ++bk.fails >= 4u)
                bk.on = 0;
            return 0;
        }
    for (i = 0; i < 2u * BK_NSLOT; i++) {
        int mv;
        slot = i % BK_NSLOT;
        mv = bk.victim && bk.home[slot] != 255u && bk.home[slot] / BK_UPS + 1u == bk.victim;
        if (!bk.pend[slot] || (i < BK_NSLOT && !mv))
            continue;                               /* (first the patterns that wait to leave a sector: they fit) */
        if (!bk.have[slot]) {                       /* deleted: its record goes (older ones are gone already) */
            if (bk.home[slot] != 255u) {
                if (bk_strike(bk.home[slot])) {
                    if (++bk.fails >= 4u)
                        bk.on = 0;
                    return -1;
                }
                bk.home[slot] = 255;
            }
            bk.pend[slot] = 0;
            return 0;
        }
        k = bk_units_of(slot);
        u = bk_alloc(k, mv);
        if (u == 255u)
            break;                                  /* no room now: at the next stop */
        bk.blen = bk_pack(slot);
        bk.boff = 0;
        bk.bslot = (uint8_t)slot, bk.bunit = (uint8_t)u, bk.bunits = (uint8_t)k, bk.bver = bk.ver[slot];
        bk.useq[u] = bk.seq;
        bk.busy = 1;
        return 0;
    }
    if (!idle || plat_ms() - bk.last_ms < 120u)
        return 0;
    for (i = 0; i < BK_SECT; i++) {                 /* a sector with nothing in charge in it: cleared */
        uint32_t live, dead;
        bk_sector(i, &live, &dead);
        if (live || !dead)
            continue;
        bk.nerase++;
        k = ts_erase(BK_BASE + i * 4096u) == 0;
        for (u = i * BK_UPS; u < (i + 1u) * BK_UPS; u++)
            bk.u[u] = k && bk_blank(u) ? BU_FREE : BU_DEAD;
        if (bk.victim == i + 1u)
            bk.victim = 0;
        if (!k || bk.u[i * BK_UPS] != BU_FREE)
            if (++bk.fails >= 4u)
                bk.on = 0;
        bk.last_ms = plat_ms();
        return 0;
    }
    if (bk.victim) {                                /* (its patterns are written elsewhere by the passes above) */
        bk.victim = 0;
        return 0;
    }
    if (bk_free_units() < BK_FREE_WANT) {           /* room for the next set: the sector with the most to clear, its
                                                     * patterns moved out first (they are all in RAM) */
        uint32_t best = 0, at = 255;
        for (i = 0; i < BK_SECT; i++) {
            uint32_t live, dead;
            bk_sector(i, &live, &dead);
            if (dead > best)
                best = dead, at = i;
        }
        if (at != 255u) {
            bk.victim = (uint8_t)(at + 1u);
            for (slot = 0; slot < BK_NSLOT; slot++)
                if (bk.home[slot] != 255u && bk.home[slot] / BK_UPS == at)
                    bk.pend[slot] = 1;
        }
    }
    return 0;
}
/* the RAM's copy changes; the flash follows by itself */
static void bk_store(uint32_t slot, const rc_pat_t *p, uint32_t from)
{
    bk.pat[slot] = *p;
    bk.from[slot] = (uint8_t)from;
    bk.have[slot] = 1, bk.pend[slot] = 1, bk.ver[slot]++;
}
static void bk_delete(uint32_t slot)
{
    if (!bk.have[slot] && bk.home[slot] == 255u)
        return;
    bk.have[slot] = 0, bk.pend[slot] = 1, bk.ver[slot]++;
}
static uint32_t bk_count(void)
{
    uint32_t i, n = 0;
    for (i = 0; i < BK_NPAT; i++)
        n += bk.have[i];
    return n;
}
/* the place a new pattern gets: after the last one, then the gaps; 255: all 40 taken */
static uint32_t bk_new_slot(void)
{
    uint32_t i, last = 0;
    for (i = 0; i < BK_NPAT; i++)
        if (bk.have[i])
            last = i + 1u;
    if (last < BK_NPAT)
        return last;
    for (i = 0; i < BK_NPAT && bk.have[i]; i++)
        ;
    return i < BK_NPAT ? i : 255u;
}
