/* SPDX-License-Identifier: GPL-3.0-only */
/* (3.2) WARP: a lane's LENGTH steps spread evenly across one 16-step page.
 * A 3-step lane plays at 0, 1/3 and 2/3 of the page (steps 0, 6, 11); a 4-step
 * lane at 0, 4, 8, 12. Warp off loops the lane on its own length. */
#define main faded_main
#include "../firmware/src/faded.c"
#undef main
#include <stdio.h>
static int32_t L_[256], R_[256];
static void run(uint32_t samples) { uint32_t i; for (i = 0; i < samples; i += 256u) fs_groove(L_, R_, 256); }
static uint32_t fails;
#define CHECK(c, m) do { if (!(c)) { printf("FAIL %s\n", m); fails++; } } while (0)
static void reset(void)
{
    uint32_t t, s;
    fs_play = 0; run(256);
    fs_groove_default(); fs_stx_clear();
    for (t = 0; t < G_NT; t++) for (s = 0; s < 4u; s++) fs_g.steps[t][s] = 0;
    fs_g.swing = 50; fs_g.pages = 1; fs_bpm = 120; fs_g.mute = 0;
    for (t = 0; t < G_NT; t++) fs_lane.spd[t] = 1;
    g_fire_n = 0; g_hs = 0; g_rt_n[0] = g_rt_n[1] = g_rt_n[2] = 0;
}
int main(void)
{
    const int32_t S = 661500 / 120;            /* a 16th at 120: 5512 samples */
    uint32_t i;
    /* a 3-step lane, warp on: three even hits per page, at 0, 6 and 11 */
    reset();
    fs_g.steps[M_KICK][0] = 1u | 1u << 1 | 1u << 2;
    fs_g.llen[M_KICK] = 3; fs_g.warp[M_KICK] = 1;
    fs_play = 1; run((uint32_t)(S * 16 * 2));
    printf("warp 3-step, 2 pages: %u hits at", (unsigned)g_fire_n);
    for (i = 0; i < g_fire_n; i++) printf(" %u", (unsigned)(g_fire_at[i] / (uint32_t)S));
    printf(" (16ths)\n");
    CHECK(g_fire_n == 6u, "3-step warp: 6 hits over 2 pages");
    if (g_fire_n == 6u) {
        static const uint32_t want[6] = {0, 6, 11, 16, 22, 27};
        for (i = 0; i < 6u; i++) {
            int32_t got = (int32_t)(g_fire_at[i] / (uint32_t)S), w = (int32_t)want[i];
            CHECK(got >= w - 1 && got <= w + 1, "3-step warp: hits at 0, 6, 11 per page");
        }
    }
    /* a 4-step lane, warp on: four even hits per page, at 0, 4, 8 and 12 (just under a page, so the next page's 0 isn't counted) */
    reset();
    fs_g.steps[M_KICK][0] = 1u | 1u << 1 | 1u << 2 | 1u << 3;
    fs_g.llen[M_KICK] = 4; fs_g.warp[M_KICK] = 1;
    fs_play = 1; run((uint32_t)(S * 16 - 256));
    printf("warp 4-step, 1 page: %u hits at", (unsigned)g_fire_n);
    for (i = 0; i < g_fire_n; i++) printf(" %u", (unsigned)(g_fire_at[i] / (uint32_t)S));
    printf(" (16ths)\n");
    CHECK(g_fire_n == 4u, "4-step warp: 4 hits per page");
    if (g_fire_n == 4u) {
        static const uint32_t want[4] = {0, 4, 8, 12};
        for (i = 0; i < 4u; i++) {
            int32_t got = (int32_t)(g_fire_at[i] / (uint32_t)S), w = (int32_t)want[i];
            CHECK(got >= w - 1 && got <= w + 1, "4-step warp: hits at 0, 4, 8, 12");
        }
    }
    /* the same 3-step lane, warp off: it loops on its own length, every step */
    reset();
    fs_g.steps[M_KICK][0] = 1u | 1u << 1 | 1u << 2;
    fs_g.llen[M_KICK] = 3; fs_g.warp[M_KICK] = 0;
    fs_play = 1; run((uint32_t)(S * 16 - 256));
    printf("no warp, 3-step, 1 page: %u hits\n", (unsigned)g_fire_n);
    CHECK(g_fire_n == 16u, "no warp: a 3-step lane with all steps set plays every step");
    /* a 3-step lane with only step 0 set, warp on: one hit per page, at 0 */
    reset();
    fs_g.steps[M_KICK][0] = 1u;
    fs_g.llen[M_KICK] = 3; fs_g.warp[M_KICK] = 1;
    fs_play = 1; run((uint32_t)(S * 16 * 2));
    printf("warp 3-step, only step 0: %u hits\n", (unsigned)g_fire_n);
    CHECK(g_fire_n == 2u, "warp with only step 0 set: one hit per page");
    /* (3.4) WARP on a lane already a multiple of 16: nothing changes. A
     * 32-step lane with every step set plays all 32 steps over 2 pages,
     * warp on or off (before the fix it skipped every other step). */
    reset();
    fs_g.pages = 2;
    fs_g.steps[M_KICK][0] = 0xFFFFu; fs_g.steps[M_KICK][1] = 0xFFFFu;
    fs_g.llen[M_KICK] = 32; fs_g.warp[M_KICK] = 1;
    fs_play = 1; run((uint32_t)(S * 32 - 256));
    printf("warp 32-step, 2 pages: %u hits\n", (unsigned)g_fire_n);
    CHECK(g_fire_n == 32u, "warp on a 32-step lane: all 32 steps play, none skipped");
    reset();
    fs_g.pages = 2;
    fs_g.steps[M_KICK][0] = 0xFFFFu; fs_g.steps[M_KICK][1] = 0xFFFFu;
    fs_g.llen[M_KICK] = 32; fs_g.warp[M_KICK] = 0;
    fs_play = 1; run((uint32_t)(S * 32 - 256));
    printf("no warp, 32-step, 2 pages: %u hits\n", (unsigned)g_fire_n);
    CHECK(g_fire_n == 32u, "no warp, 32-step: the same 32 hits (warp is a no-op here)");
    /* (3.4) WARP on a 16-step lane: a no-op (the same hits, warp on or off) */
    reset();
    fs_g.steps[M_KICK][0] = 0xFFFFu;
    fs_g.llen[M_KICK] = 16; fs_g.warp[M_KICK] = 1;
    fs_play = 1; run((uint32_t)(S * 16 - 256));
    printf("warp 16-step, 1 page: %u hits\n", (unsigned)g_fire_n);
    CHECK(g_fire_n == 16u, "warp on a 16-step lane: all 16 steps play");
    /* (3.4) POLYMETER: a track loops on its own length, whatever the page
     * is. A 12-step snare with only step 0 set hits at 0, 12, 24, 36 over
     * three 16-step pages, not on the page's own grid. */
    reset();
    fs_g.pages = 3;
    fs_g.steps[M_SNARE][0] = 1u;
    fs_g.llen[M_SNARE] = 12;
    fs_play = 1; run((uint32_t)(S * 48 - 256));
    printf("12-step snare, 3 pages: %u hits at", (unsigned)g_fire_n);
    for (i = 0; i < g_fire_n; i++) printf(" %u", (unsigned)(g_fire_at[i] / (uint32_t)S));
    printf(" (16ths)\n");
    CHECK(g_fire_n == 4u, "a 12-step track hits once per own loop, 4 times over 48 steps");
    if (g_fire_n == 4u) {
        static const uint32_t want[4] = {0, 12, 24, 36};
        for (i = 0; i < 4u; i++) {
            int32_t got = (int32_t)(g_fire_at[i] / (uint32_t)S), w = (int32_t)want[i];
            CHECK(got >= w - 1 && got <= w + 1, "a 12-step track's hits land off the 16-step grid");
        }
    }
    puts(fails ? "FAILED" : "all warp tests pass");
    return (int)fails;
}
