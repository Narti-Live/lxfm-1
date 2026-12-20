/* SPDX-License-Identifier: GPL-3.0-only
 * TAKT: 2026, after Felucca's storage.c (Leo Kuroshita, Hügelton Instruments) */
/* What SAVE keeps: the knobs and settings, the pattern playing and the four slots, in five objects. Each object
 * has an A/B sector pair: a save erases the copy that is not current, programs the payload, then the 32-byte commit
 * record last (magic, sequence, length, CRCs); a cut at any point leaves the previous copy in charge.
 * Sectors 0xD4000 .. 0xDDFFF (the drum firmware's lock banks; its own magic is different, so if you install it
 * again it finds no valid lock bank there, nothing it would misread). */
#define TS_MAGIC 0x544B4154u                        /* "TAKT" */
#define TS_SECTOR 4096u
#define TS_PAY 256u
#define TS_BASE 0xD4000u
#define TS_NOBJ 5u                          /* settings + the pattern playing, slots A .. D */

typedef struct {
    uint32_t magic, obj, seq, len, crc, rsv[2], hcrc;
} ts_hdr_t;

static int ts_read(uint32_t off, void *dst, uint32_t n);
static int ts_erase(uint32_t off);
static int ts_prog(uint32_t off, const void *src, uint32_t n);

static uint32_t ts_crc32(const void *p, uint32_t n)
{
    static const uint32_t T[16] = {
        0x00000000u, 0x1DB71064u, 0x3B6E20C8u, 0x26D930ACu, 0x76DC4190u, 0x6B6B51F4u, 0x4DB26158u, 0x5005713Cu,
        0xEDB88320u, 0xF00F9344u, 0xD6D6A3E8u, 0xCB61B38Cu, 0x9B64C2B0u, 0x86D3D2D4u, 0xA00AE278u, 0xBDBDF21Cu};
    const uint8_t *b = p;
    uint32_t c = 0xFFFFFFFFu;
    while (n--) {
        c ^= *b++;
        c = (c >> 4) ^ T[c & 15u];
        c = (c >> 4) ^ T[c & 15u];
    }
    return ~c;
}
static uint32_t ts_sector(uint32_t obj, uint32_t copy) { return TS_BASE + (obj * 2u + copy) * TS_SECTOR; }

static uint8_t ts_buf[TS_SECTOR - TS_PAY] __attribute__((aligned(4)));

static int ts_head(uint32_t obj, uint32_t copy, ts_hdr_t *h)
{
    if (ts_read(ts_sector(obj, copy), h, sizeof *h))
        return -1;
    if (h->magic != TS_MAGIC || h->obj != obj || h->len > sizeof ts_buf || h->hcrc != ts_crc32(h, sizeof *h - 4u))
        return -1;
    return 0;
}
static int ts_body(uint32_t obj, uint32_t copy, const ts_hdr_t *h)
{
    if (ts_read(ts_sector(obj, copy) + TS_PAY, ts_buf, h->len) || ts_crc32(ts_buf, h->len) != h->crc)
        return -1;
    return 0;
}
static int ts_current(uint32_t obj, ts_hdr_t *h)    /* the newest valid copy into ts_buf: 0 / 1, or -1 */
{
    ts_hdr_t a, b;
    int va = ts_head(obj, 0, &a) == 0, vb = ts_head(obj, 1, &b) == 0;
    if (vb && (!va || (b.seq != a.seq && b.seq - a.seq < 0x80000000u)) && ts_body(obj, 1, &b) == 0) {
        *h = b;
        return 1;
    }
    if (va && ts_body(obj, 0, &a) == 0) {
        *h = a;
        return 0;
    }
    if (vb && ts_body(obj, 1, &b) == 0) {
        *h = b;
        return 1;
    }
    return -1;
}
static int ts_load(uint32_t obj, void *dst, uint32_t max)
{
    uint32_t i;
    ts_hdr_t h;
    if (obj >= TS_NOBJ || ts_current(obj, &h) < 0 || h.len > max)
        return -1;
    for (i = 0; i < h.len; i++)
        ((uint8_t *)dst)[i] = ts_buf[i];
    return (int)h.len;
}
static int ts_save(uint32_t obj, const void *src, uint32_t len)
{
    uint32_t off, seq;
    int cur, rc;
    ts_hdr_t h, chk;
    if (obj >= TS_NOBJ || len > sizeof ts_buf)
        return -1;
    cur = ts_current(obj, &h);
    seq = cur < 0 ? 0u : h.seq;
    for (off = 0; off < len; off++)
        ts_buf[off] = ((const uint8_t *)src)[off];
    if ((rc = ts_erase(ts_sector(obj, cur == 0 ? 1u : 0u))) != 0)
        return rc;
    for (off = 0; off < len; off += 256u)
        if ((rc = ts_prog(ts_sector(obj, cur == 0 ? 1u : 0u) + TS_PAY + off, ts_buf + off, len - off > 256u ? 256u : len - off)) != 0)
            return rc;
    h.magic = TS_MAGIC;
    h.obj = obj;
    h.seq = seq + 1u;
    h.len = len;
    h.crc = ts_crc32(ts_buf, len);
    h.rsv[0] = h.rsv[1] = 0xFFFFFFFFu;
    h.hcrc = ts_crc32(&h, sizeof h - 4u);
    if ((rc = ts_prog(ts_sector(obj, cur == 0 ? 1u : 0u), &h, sizeof h)) != 0)
        return rc;
    if (ts_head(obj, cur == 0 ? 1u : 0u, &chk) || chk.seq != h.seq)   /* read back: never "SAVED" when it is not */
        return -9;
    return 0;
}
