/* SPDX-License-Identifier: GPL-3.0-only */
/* (3.2) the v3.1 groove (G_VER 4) migrates into the new struct: WARP and GLIDE
 * off, the FX sends all 0 (3.4.1: the sends default to off, not the song's
 * SPACE or a small reverb). (3.3) HUMANIZE off too. */
#define main faded_main
#include "../firmware/src/faded.c"
#undef main
#include <stdio.h>
static uint32_t fails;
#define CHECK(c, m) do { if (!(c)) { printf("FAIL %s\n", m); fails++; } } while (0)
int main(void)
{
    fs_groove_v4_t old;
    fs_groove_t g;
    uint32_t t;
    memset(&old, 0, sizeof old);
    old.ver = 4; old.kit = 2; old.swing = 62; old.pages = 2;
    old.llen[M_SYN] = 3; old.llen[M_KICK] = 5;
    old.prm[M_SYN][G_VOL] = 100; old.note[0][4] = 65;
    { static fs_groove9_t g9; g_groove_from_v4(&g9, &old, 90); g_groove_narrow(&g, &g9); }
    printf("migrated: ver %u kit %u swing %u pages %u\n", (unsigned)g.ver, (unsigned)g.kit, (unsigned)g.swing, (unsigned)g.pages);
    CHECK(g.ver == G_VER, "version bumped to 7");
    CHECK(g.kit == 2u && g.swing == 62u && g.pages == 2u, "the old fields survive");
    CHECK(g.llen[M_SYN] == 3u && g.llen[M_KICK] == 5u, "the lane lengths survive");
    CHECK(g.prm[M_SYN][G_VOL] == 100u && g.note[0][4] == 65u, "the params and notes survive");
    for (t = 0; t < G_NT; t++) {
        CHECK(g.warp[t] == 0u, "WARP off after migration");
        if (t < M_SYN) { CHECK(g.send_d[t] == 0u, "drums: no delay send"); CHECK(g.send_r[t] == 0u, "drums: no reverb send"); }
        else { CHECK(g.send_d[t] == 0u, "synths: no delay send"); CHECK(g.send_r[t] == 0u, "synths: no reverb send"); }
    }
    for (t = 0; t < G_NSYN; t++) CHECK(g.glide[t] == 0u, "GLIDE off after migration");
    for (t = 0; t < G_NT; t++) CHECK(g.hum[t] == 0u, "HUMANIZE off after migration");
    CHECK(g.bpm == 0u, "no tempo of its own after migration");
    /* the struct grew by exactly the new fields (30 for 3.2, 9 humanize and a pad byte), so a v4 blob is a prefix */
    printf("sizeof v4 %u, sizeof v7 %u\n", (unsigned)sizeof(fs_groove_v4_t), (unsigned)sizeof(fs_groove9_t));
    CHECK(sizeof(fs_groove9_t) == sizeof(fs_groove_v4_t) + 50u, "v8 is v4 plus 50 bytes");
    puts(fails ? "FAILED" : "all migration tests pass");
    return (int)fails;
}
