/* SPDX-License-Identifier: GPL-3.0-only */
/* (3.4) PAGE LENGTH, per track: a track's page is plen[t] steps (1..16, 0 = 16).
 * The pattern still has 4 pages; a track plays its page for plen[t] steps, then
 * the next page. Its cycle is pages * plen[t], so tracks drift (polymeter).
 * On the grid the page's 16 boxes stay put; past the track's length they darken. */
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
    uint32_t i, s;
    /* the page length is per track: 4 pages of 6 steps is a 24-step cycle for that track */
    reset();
    fs_g.plen[M_KICK] = 6; fs_g.pages = 4;
    CHECK(g_plen(M_KICK) == 6u, "plen 6: the kick's page is 6 steps");
    CHECK(g_plen(M_SNARE) == 16u, "plen 0: the snare's page is the whole 16");
    CHECK(g_llen(M_KICK) == 24u, "plen 6, pages 4: the kick's cycle is 24");
    CHECK(g_llen(M_SNARE) == 64u, "plen 16, pages 4: the snare's cycle is 64");
    CHECK(g_len() == 64u, "the pattern is still 4 pages of 16 (the master grid)");
    fs_g.plen[M_KICK] = 0; CHECK(g_plen(M_KICK) == 16u, "plen 0: the whole page");
    /* a 6-step kick, 4 pages, every step set: 24 hits over its 24-step cycle */
    reset();
    fs_g.plen[M_KICK] = 6; fs_g.pages = 4;
    for (s = 0; s < 24u; s++) g_set(M_KICK, s, 1);
    fs_play = 1; run((uint32_t)(S * 24 - 256));
    printf("plen 6 kick, 4 pages, all set: %u hits over one cycle\n", (unsigned)g_fire_n);
    CHECK(g_fire_n == 24u, "plen 6: 24 hits over one 24-step cycle");
    /* polymeter: a 6-step kick against a 16-step snare (only step 0 each) */
    reset();
    fs_g.plen[M_KICK] = 6; fs_g.pages = 4;
    g_set(M_KICK, 0, 1);
    g_set(M_SNARE, 0, 1);
    fs_play = 1; run((uint32_t)(S * 48 - 256));
    {
        uint32_t kh = 0, sh = 0;
        for (i = 0; i < g_fire_n; i++) {
            if (g_fire_t[i] == M_KICK) kh++;
            if (g_fire_t[i] == M_SNARE) sh++;
        }
        printf("polymeter 48 steps: kick %u hits, snare %u hits\n", (unsigned)kh, (unsigned)sh);
        CHECK(kh == 2u, "polymeter: the 6-step kick hits at 0 and 24 over 48 steps");
        CHECK(sh == 1u, "polymeter: the 16-step snare hits once over 48 steps");
    }
    /* WARP with a per-track page: a 3-step lane on a 6-step page hits at 0, 2, 4 */
    reset();
    fs_g.plen[M_KICK] = 6; fs_g.pages = 1;
    fs_g.steps[M_KICK][0] = 1u | 1u << 1 | 1u << 2;
    fs_g.llen[M_KICK] = 3; fs_g.warp[M_KICK] = 1;
    fs_play = 1; run((uint32_t)(S * 6 * 2 - 256));
    printf("plen 6, warp 3-step, 2 pages: %u hits at", (unsigned)g_fire_n);
    for (i = 0; i < g_fire_n; i++) printf(" %u", (unsigned)(g_fire_at[i] / (uint32_t)S));
    printf(" (16ths)\n");
    CHECK(g_fire_n == 6u, "plen 6 warp: 6 hits over 2 pages");
    if (g_fire_n == 6u) {
        static const uint32_t want[6] = {0, 2, 4, 6, 8, 10};
        for (i = 0; i < 6u; i++) {
            int32_t got = (int32_t)(g_fire_at[i] / (uint32_t)S), w = (int32_t)want[i];
            CHECK(got >= w - 1 && got <= w + 1, "plen 6 warp: hits at 0, 2, 4 per page");
        }
    }
    /* a lane already the page (6 steps) with WARP on: as it is, no spreading */
    reset();
    fs_g.plen[M_KICK] = 6; fs_g.pages = 1;
    for (s = 0; s < 6u; s++) g_set(M_KICK, s, 1);
    fs_g.llen[M_KICK] = 6; fs_g.warp[M_KICK] = 1;
    fs_play = 1; run((uint32_t)(S * 6 - 256));
    CHECK(g_fire_n == 6u, "plen 6 warp, 6-step lane: 6 hits, no spreading");
    /* v7 -> v8 migration: every track's page is the whole 16 steps, the tempo follows */
    reset();
    {
        fs_groove_v7_t v7;
        memset(&v7, 0, sizeof v7);
        v7.ver = 7; v7.pages = 2; v7.bpm = 100;
        { static fs_groove9_t g9; g_groove_from_v7(&g9, &v7); CHECK(g9.ver == 8u, "v7->v8: ver is 8"); g_groove_narrow(&fs_g, &g9); }
        CHECK(fs_g.ver == G_VER, "-> 3.10: ver is 9");
        for (s = 0; s < G_NT; s++) CHECK(fs_g.plen[s] == 0u, "v7->v8: every track's plen is 0 (the whole page)");
        CHECK(fs_g.bpm == 100u, "v7->v8: the tempo carries over");
        CHECK(g_len() == 32u, "v7->v8: 2 pages of 16 is 32 steps");
    }
    /* a page duplicated with a 6-step kick: the new page copies the old one's 6 steps */
    reset();
    fs_g.plen[M_KICK] = 6; fs_g.pages = 2;
    for (s = 0; s < 6u; s++) g_set(M_KICK, s, 1);
    g_page_dup(1);
    for (s = 0; s < 6u; s++) CHECK(g_on(M_KICK, 6u + s), "plen 6 page dup: the new page copies the old one's steps");
    if (fails) printf("plen: %u FAILURES\n", (unsigned)fails);
    else printf("all plen tests pass\n");
    return fails ? 1 : 0;
}
