/* SPDX-License-Identifier: GPL-3.0-only */
/* (3.2) SCRAMBLE (GLO + EDIT): the current groove track's six get fresh values
 * once, the level stays audible, and the word shows over the whole screen
 * (each letter tilted its own way, the rounded outline) for a moment. */
#define main faded_main
#include "../firmware/src/faded.c"
#undef main
#include <stdio.h>
static uint32_t fails;
#define CHECK(c, m) do { if (!(c)) { printf("FAIL %s\n", m); fails++; } } while (0)
static uint32_t nonbg(uint32_t x0, uint32_t y0, uint32_t x1, uint32_t y1)
{
    uint32_t n = 0, x, y;
    for (y = y0; y <= y1; y++) for (x = x0; x <= x1; x++) if (fb[y * 240u + x] != C_BG) n++;
    return n;
}
int main(void)
{
    uint8_t before[6], after1[6], after2[6];
    uint32_t k;
    fs_play = 0;
    fs_groove_default(); fs_stx_clear();
    /* a drum track: known values first */
    g_track = M_KICK;
    for (k = 0; k < G_NPARAM; k++) { before[k] = fs_g.prm[g_track][k]; fs_g.prm[g_track][k] = 64; }
    scramble_track();
    for (k = 0; k < G_NPARAM; k++) after1[k] = fs_g.prm[g_track][k];
    printf("kick scramble: %u %u %u %u %u %u\n", after1[0], after1[1], after1[2], after1[3], after1[4], after1[5]);
    for (k = 0; k < G_NPARAM; k++) CHECK(after1[k] <= 127u, "a scrambled value stays in 0..127");
    CHECK(after1[G_VOL] >= 80u && after1[G_VOL] <= 127u, "the scrambled level stays audible (80..127)");
    { uint32_t changed = 0; for (k = 0; k < G_NPARAM; k++) if (after1[k] != 64u) changed++; CHECK(changed >= 4u, "most of the six change"); }
    CHECK(scramble_t != 0u, "the screen is showing (scramble_t set)");
    CHECK(g_dirty == 1u, "the pattern is marked to save");
    scramble_track();
    for (k = 0; k < G_NPARAM; k++) after2[k] = fs_g.prm[g_track][k];
    { uint32_t diff = 0; for (k = 0; k < G_NPARAM; k++) if (after2[k] != after1[k]) diff++; CHECK(diff >= 3u, "a second scramble gives fresh values"); }
    /* a synth lane too */
    g_track = M_HEX;
    for (k = 0; k < G_NPARAM; k++) fs_g.prm[g_track][k] = 64;
    scramble_track();
    CHECK(fs_g.prm[g_track][G_VOL] >= 80u, "the synth lane's level stays audible too");
    /* the screen: the letters and the outline are really drawn, the corners stay dark */
    draw_scramble();
    printf("S region: %u non-bg, top edge: %u, left edge: %u, corner: %u\n",
           nonbg(55, 62, 85, 92), nonbg(80, 49, 160, 52), nonbg(35, 100, 38, 150), nonbg(0, 0, 10, 10));
    CHECK(nonbg(55, 62, 85, 92) > 20u, "the S is drawn");
    CHECK(nonbg(105, 62, 135, 92) > 20u, "the C is drawn");
    CHECK(nonbg(155, 62, 185, 92) > 20u, "the R is drawn");
    CHECK(nonbg(80, 106, 110, 136) > 20u, "the A is drawn");
    CHECK(nonbg(55, 148, 85, 178) > 20u, "the B is drawn");
    CHECK(nonbg(80, 49, 160, 52) > 20u, "the outline's top edge is drawn");
    CHECK(nonbg(35, 100, 38, 150) > 10u, "the outline's left edge is drawn");
    CHECK(nonbg(0, 0, 10, 10) == 0u, "the corner stays dark");
    CHECK(nonbg(0, 230, 10, 239) == 0u, "the bottom corner stays dark");
    puts(fails ? "FAILED" : "all scramble tests pass");
    return (int)fails;
}
