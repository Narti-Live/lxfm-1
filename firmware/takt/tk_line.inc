/* SPDX-License-Identifier: GPL-3.0-only
 * TAKT: 2026 */
/* ------------------------------------------------------------------ THE LINE: where you are in the track you play
 * No numbers: two lines of dots, on the main page of GEN and REC.
 *   - The long one is a track: 128 bars, about four minutes. Five big dots stand at its start and at 32, 64, 96 and 128
 *     bars, a small one at every 8 between them. What has been played is solid, what is to come is hollow or dim. The
 *     next big dot blinks with the beat through the 8 bars before it. After 128 bars it starts again in another colour,
 *     the whole line flashing on the beats of its first bar: time for a new track.
 *   - The one under it is the four bars you are in: a big dot for each bar's first beat, small ones for beats 2, 3, 4.
 * It only shows the time: nothing in the music follows it. SEQ held + HOME starts it again from the bar's one (in the
 * first beat of a bar: this bar; later: the next). PLAY starts it from the beginning; a crash or a power cut does not
 * lose the place. */
#define TL_BARS 128u
#define TL_NCOL 6u
static const uint16_t TL_COL[TL_NCOL] = {RGB(0, 210, 255), RGB(255, 120, 0), RGB(70, 255, 70), RGB(255, 60, 210),
                                         RGB(255, 230, 0), RGB(110, 130, 255)};   /* (each far from the one before) */
static struct {
    int32_t org;                                    /* the set's bar the line in play began on */
    uint32_t n0;                                    /* the track number of that one */
    int32_t at;                                     /* a restart asked for: its bar */
    uint8_t ask;
} tl;
static int32_t tl_bar(void) { return sq.ds ? (int32_t)((sq.ds - 1u) / 16u) : 0; }
/* the bar in the line (0 .. 127) and which track it is */
static uint32_t tl_pos(int32_t bar, uint32_t *n)
{
    int32_t b = bar - tl.org;
    if (b < 0)
        b = 0;
    *n = tl.n0 + (uint32_t)b / TL_BARS;
    return (uint32_t)b % TL_BARS;
}
static void tl_restart(void)
{
    if (!sq.playing) {
        ui_say("NEW TRACK ", "WITH PLAY");
        return;
    }
    tl.at = tl_bar() + ((sq.ds - 1u) % 16u >= 4u);
    tl.ask = 1;
    ui_say("NEW TRACK", 0);
}
static void tl_poll(void)
{
    uint32_t n;
    if (!sq.playing && !sq.req_start && !sq.resume)
        tl.org = 0, tl.n0 = 0, tl.ask = 0;
    if (tl.ask && tl_bar() >= tl.at) {
        if (tl.at > tl.org) {                       /* (on a line's very first bar: it has just begun) */
            (void)tl_pos(tl.at - 1, &n);
            tl.n0 = n + 1u, tl.org = tl.at;
        }
        tl.ask = 0, ui.dirty = 1;
    }
}
/* a set goes on (at bar first): the line goes on at pos of track n */
static void tl_resume(uint32_t first, uint32_t pos, uint32_t n)
{
    tl.org = (int32_t)first - (int32_t)(pos % TL_BARS);
    tl.n0 = n;
    tl.ask = 0;
}
