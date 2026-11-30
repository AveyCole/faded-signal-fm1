/* SPDX-License-Identifier: GPL-3.0-only */
/* (v2.8) the voices: playing live over all seven tracks no longer cuts notes short (16 voices, the cores' halves in
 * turn); the governor gives voices back under load. Prints the render's host time per voice count, for scale. */
#define main faded_main
#include "../firmware/src/faded.c"
#undef main
#include <time.h>
static int32_t out_[512];
static uint32_t fails;
#define CHECK(c, m) do { if (!(c)) { printf("FAIL %s\n", m); fails++; } } while (0)
static uint32_t n_active(void) { uint32_t i, n = 0; for (i = 0; i < FS_NV; i++) n += fs_v[i].active; return n; }
int main(void)
{
    uint32_t i, t, s, peak = 0, half_lo = 0, half_hi = 0;
    clock_t c0;
    fs_bpm = 100;
    fs_groove_default();
    for (t = 0; t < G_NT; t++) for (s = 0; s < 4u; s++) fs_g.steps[t][s] = 0;
    for (s = 0; s < 16u; s++) { g_set(M_KICK, s, !(s & 3u)); g_set(M_HEX, s, !(s & 1u)); g_set(M_CHORD, s, !(s & 3u)); g_set(M_FM, s, (s & 1u)); }
    fs_g.deflen[0] = 3; fs_g.deflen[1] = 6; fs_g.deflen[2] = 3;   /* long, overlapping notes and chords */
    fs_on(1, 60); fs_on(2, 64); fs_on(3, 67); fs_on(4, 71);        /* four keys held */
    fs_play = 1;
    fs_steals = 0;
    c0 = clock();
    for (i = 0; i < 44100u * 8u / 256u; i++) {
        uint32_t k, a = n_active();
        for (k = 0; k < 512u; k++) out_[k] = 0;
        fs_audio(out_, 256);
        if (a > peak) peak = a;
        for (k = 0; k < FS_NV; k++) if (fs_v[k].active) { if (k < FS_NV / 2u) half_lo++; else half_hi++; }
    }
    printf("8 s, 7 tracks + 4 keys: %u voices at most, %u notes cut short, render %.1f ms on this computer\n",
           peak, fs_steals, (clock() - c0) * 1000.0 / CLOCKS_PER_SEC);
    printf("voice-blocks on core 0's half %u, core 1's %u\n", half_lo, half_hi);
    CHECK(FS_NV == 8u || fs_steals * 3u < 117u, "a third or less cut short than with 8 voices (117 in the -DFS_NV=8u build)");
    CHECK(peak <= FS_NV && (FS_NV == 8u || peak > 8u), "more than 8 voices in use");
    CHECK(half_hi * 3u > half_lo && half_lo * 3u > half_hi, "the load shared between the halves");
    { uint32_t k, held = 0; for (k = 0; k < FS_NV; k++) if (fs_v[k].active && fs_v[k].id >= 1u && fs_v[k].id <= 4u && fs_v[k].stage != 2u) held++;
      CHECK(held == 4u, "the held keys still sound"); }
    /* the governor's floor: at 8, notes are stolen again (as before) but nothing breaks */
    fs_vmax = FS_NV_MIN; fs_steals = 0;
    for (i = 0; i < 44100u * 4u / 256u; i++) fs_audio(out_, 256);
    printf("held to 8 by the governor: %u cut short\n", fs_steals);
    CHECK(n_active() <= FS_NV, "in range");
    puts(fails ? "FAILED" : "all voice tests pass");
    return (int)fails;
}
