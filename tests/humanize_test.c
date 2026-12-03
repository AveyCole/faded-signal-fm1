/* SPDX-License-Identifier: GPL-3.0-only */
/* (3.3) HUMANIZE: a lane's amount (0..127, saved per pattern) gives its steps
 * a fresh late push (up to a quarter step) and a fresh softer hit (down to
 * half) each time they fire. Off (0) the groove is exactly as before. */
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
    int32_t iv[64];
    uint32_t niv = 0, varied = 0;
    int32_t gl[32];
    uint32_t ngl = 0;
    /* migration: a 3.2 groove (G_VER 5) comes in with HUMANIZE off, and the
     * struct grew by exactly the nine humanize bytes, so a v5 blob is a prefix */
    {
        fs_groove_v5_t old;
        fs_groove_t g;
        uint32_t t;
        memset(&old, 0, sizeof old);
        old.ver = 5; old.kit = 2; old.swing = 62; old.pages = 2;
        old.llen[M_SYN] = 3; old.llen[M_KICK] = 5;
        old.prm[M_SYN][G_VOL] = 100; old.note[0][4] = 65;
        old.warp[M_KICK] = 1; old.send_d[M_SYN] = 90; old.send_r[M_SYN] = 90; old.glide[0] = 40;
        { static fs_groove9_t g9; g_groove_from_v5(&g9, &old); g_groove_narrow(&g, &g9); }
        printf("migrated: ver %u kit %u swing %u pages %u\n", (unsigned)g.ver, (unsigned)g.kit, (unsigned)g.swing, (unsigned)g.pages);
        CHECK(g.ver == G_VER, "version bumped to 6");
        CHECK(g.kit == 2u && g.swing == 62u && g.pages == 2u, "the old fields survive");
        CHECK(g.llen[M_SYN] == 3u && g.llen[M_KICK] == 5u, "the lane lengths survive");
        CHECK(g.prm[M_SYN][G_VOL] == 100u && g.note[0][4] == 65u, "the params and notes survive");
        CHECK(g.warp[M_KICK] == 1u && g.send_d[M_SYN] == 90u && g.send_r[M_SYN] == 90u && g.glide[0] == 40u, "the 3.2 fields survive");
        for (t = 0; t < G_NT; t++) CHECK(g.hum[t] == 0u, "HUMANIZE off after migration");
        printf("sizeof v5 %u, sizeof v6 %u\n", (unsigned)sizeof(fs_groove_v5_t), (unsigned)sizeof(fs_groove9_t));
        CHECK(sizeof(fs_groove9_t) == sizeof(fs_groove_v5_t) + 20u, "v8 is v5 plus 20 bytes");
    }
    /* timing: a one-step kick, humanize off, fires exactly on the step */
    reset();
    fs_g.steps[M_KICK][0] = 1u;
    fs_play = 1; run((uint32_t)(S * 16 * 4));
    printf("hum off: %u hits at", (unsigned)g_fire_n);
    for (i = 0; i < g_fire_n; i++) printf(" %u", (unsigned)g_fire_at[i]);
    printf("\n");
    CHECK(g_fire_n == 4u, "hum off: 4 hits over 4 pages");
    niv = 0;
    for (i = 1; i < g_fire_n && niv < 64u; i++) iv[niv++] = (int32_t)(g_fire_at[i] - g_fire_at[i - 1u]);
    printf("hum off: intervals");
    for (i = 0; i < niv; i++) printf(" %d", (int)iv[i]);
    printf(" (a page is %d)\n", (int)(S * 16));
    for (i = 2; i < niv; i++) CHECK(iv[i] == iv[1], "hum off: the intervals are identical after the first");
    /* timing: the same kick, humanize at max, fires at varying late offsets */
    reset();
    fs_g.steps[M_KICK][0] = 1u;
    fs_g.hum[M_KICK] = 127;
    fs_play = 1; run((uint32_t)(S * 16 * 8));
    printf("hum 127: %u hits, intervals:", (unsigned)g_fire_n);
    niv = 0;
    for (i = 1; i < g_fire_n && niv < 64u; i++) { iv[niv++] = (int32_t)(g_fire_at[i] - g_fire_at[i - 1u]); printf(" %d", (int)iv[niv - 1u]); }
    printf("\n");
    CHECK(g_fire_n == 8u, "hum 127: 8 hits over 8 pages");
    varied = 0;
    for (i = 1; i < niv; i++) if (iv[i] != iv[0]) varied = 1;
    CHECK(varied, "hum 127: the intervals vary");
    for (i = 0; i < niv; i++) CHECK(iv[i] >= (int32_t)S * 16 - (int32_t)S && iv[i] <= (int32_t)S * 16 + (int32_t)S, "hum 127: no hit more than a 16th off the grid");
    /* timing: a small amount wobbles less than the max (the spread stays small) */
    reset();
    fs_g.steps[M_KICK][0] = 1u;
    fs_g.hum[M_KICK] = 16;
    fs_play = 1; run((uint32_t)(S * 16 * 8));
    niv = 0;
    for (i = 1; i < g_fire_n && niv < 64u; i++) iv[niv++] = (int32_t)(g_fire_at[i] - g_fire_at[i - 1u]);
    {
        int32_t lo = iv[0], hi = iv[0];
        for (i = 1; i < niv; i++) { if (iv[i] < lo) lo = iv[i]; if (iv[i] > hi) hi = iv[i]; }
        printf("hum 16: spread %d samples (a 16th is %d)\n", (int)(hi - lo), (int)S);
        CHECK(hi - lo > 10, "hum 16: the intervals do vary");
        CHECK(hi - lo <= (int32_t)S / 4, "hum 16: the spread stays well under a quarter step");
    }
    /* velocity: the same kick fired by hand, humanize off, always the same level */
    reset();
    for (i = 0; i < 8u; i++) { g_fire(M_KICK, 0, 1); gl[ngl++] = g_dv[M_KICK].gl; }
    printf("hum off: levels");
    for (i = 0; i < ngl; i++) printf(" %d", (int)gl[i]);
    printf("\n");
    for (i = 1; i < ngl; i++) CHECK(gl[i] == gl[0], "hum off: the levels are identical");
    /* velocity: humanize at max, the levels vary and stay between half and full */
    reset();
    fs_g.hum[M_KICK] = 127;
    {
        int32_t full = gl[0];
        ngl = 0;
        for (i = 0; i < 16u; i++) { g_fire(M_KICK, 0, 1); gl[ngl++] = g_dv[M_KICK].gl; }
        printf("hum 127: levels (full %d)", (int)full);
        for (i = 0; i < ngl; i++) printf(" %d", (int)gl[i]);
        printf("\n");
        varied = 0;
        for (i = 1; i < ngl; i++) if (gl[i] != gl[0]) varied = 1;
        CHECK(varied, "hum 127: the levels vary");
        for (i = 0; i < ngl; i++) CHECK(gl[i] >= full / 2 && gl[i] <= full, "hum 127: the levels stay between half and full");
    }
    /* the mixer: a fourth page, HUMANIZE, per track (the keys and SWING: none) */
    reset();
    fs_g.hum[M_KICK] = 40; fs_g.hum[M_SYN] = 90;
    mix_page = 3;
    CHECK(mix_get(M_KICK) == 40u, "mixer human: the kick reads 40");
    CHECK(mix_get(M_SYN) == 90u, "mixer human: HEX reads 90");
    CHECK(mix_get(G_NT) == 0u && mix_get(MIX_N - 1u) == 0u, "mixer human: the keys and SWING read 0");
    mix_set(M_KICK, 5);
    CHECK(fs_g.hum[M_KICK] == 50u, "mixer human: the knob turns the kick up");
    mix_set(M_SYN, -50);
    CHECK(fs_g.hum[M_SYN] == 0u, "mixer human: the knob clamps at 0");
    mix_page = 0;
    CHECK(mix_get(M_KICK) == fs_g.prm[M_KICK][G_VOL], "mixer level: unchanged by the human page");
    puts(fails ? "FAILED" : "all humanize tests pass");
    return (int)fails;
}
