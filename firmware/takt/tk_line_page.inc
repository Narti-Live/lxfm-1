/* SPDX-License-Identifier: GPL-3.0-only
 * TAKT: 2026 */
/* THE LINE on the screen (tk_line.inc): 45 rows under the header */
#define TL_X0 10
#define TL_W 220
static void tk_disc(int32_t cx, int32_t cy, int32_t r, uint16_t c)
{
    int32_t dy, w = r;
    for (dy = 0; dy <= r; dy++) {
        while (w > 0 && w * w + dy * dy > r * r + r)
            w--;
        cv_rect(cx - w, cy + dy, 2 * w + 1, 1, c);
        if (dy)
            cv_rect(cx - w, cy - dy, 2 * w + 1, 1, c);
    }
}
static uint16_t tl_shade(uint16_t c, uint32_t e)     /* e eighths of a colour */
{
    return (uint16_t)((((c >> 11) * e / 8u) << 11) | ((((c >> 5) & 63u) * e / 8u) << 5) | ((c & 31u) * e / 8u));
}
static void ui_line(int32_t oy)
{
    uint32_t n, st = sq.playing && sq.ds ? (sq.ds - 1u) % 16u : 0u, pos = sq.playing ? tl_pos(tl_bar(), &n) : (n = 0u), i;
    uint32_t beat = sq.playing ? (pos % 4u) * 4u + st / 4u : 0u, on = (st & 3u) < 2u;
    uint16_t c = TL_COL[n % TL_NCOL], dim = tl_shade(c, 2);
    int32_t y = 41 + oy, x;
    int all = sq.playing && n && !pos && on;         /* a new track: the whole line flashes on the first bar's beats */
    x = all ? TL_W : (int32_t)((pos * 16u + st) * (uint32_t)TL_W / (TL_BARS * 16u));
    cv_rect(TL_X0, y - 1, TL_W, 3, dim);
    cv_rect(TL_X0, y - 1, x, 3, c);
    for (i = 0; i <= TL_BARS / 8u; i++) {            /* a mark every 8 bars, big ones every 32 */
        int lit = all || (sq.playing && pos >= i * 8u);
        x = TL_X0 + (int32_t)(i * (uint32_t)TL_W / (TL_BARS / 8u));
        if (i & 3u)
            tk_disc(x, y, lit ? 4 : 3, lit ? c : tl_shade(c, 3));
        else {
            int soon = sq.playing && i && pos >= i * 8u - 8u && pos < i * 8u;
            tk_disc(x, y, 10, tk_bg);
            tk_disc(x, y, 9, lit || (soon && on) ? c : tl_shade(c, 4));
            if (!lit && !(soon && on))
                tk_disc(x, y, 6, tk_bg);
        }
    }
    y = 64 + oy;                                    /* these four bars, beat by beat */
    cv_rect(TL_X0, y - 1, TL_W, 2, tk_mix(2));
    for (i = 0; i < 16u; i++) {
        int bar1 = (i & 3u) == 0u, now = sq.playing && i == beat, lit = sq.playing && i <= beat;
        x = TL_X0 + (int32_t)(i * (uint32_t)TL_W / 15u);
        tk_disc(x, y, bar1 ? 8 : 5, tk_bg);
        if (bar1) {
            tk_disc(x, y, now ? 7 : 6, lit ? tk_ink : tk_mix(3));
            if (!lit)
                tk_disc(x, y, 4, tk_bg);
        } else
            tk_disc(x, y, now ? 5 : 3, lit ? (now ? tk_ink : tk_mix(5)) : tk_mix(2));
    }
}
