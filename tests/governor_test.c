/* SPDX-License-Identifier: GPL-3.0-only */
/* (3.7.1) the load governor: new voices fill core 1's slots first (core 0 carries the drums, FX, master and USB),
 * and the cap holds the voices already sounding (fs_enforce_cap), quietest extras first, held keys last */
#define main faded_main
#include "../firmware/src/faded.c"
#undef main
#include <stdio.h>
static uint32_t fails;
#define CHECK(c, m) do { if (!(c)) { printf("FAIL %s\n", m); fails++; } } while (0)
static uint32_t n_active(void) { uint32_t i, n = 0; for (i = 0; i < FS_NV; i++) n += fs_v[i].active; return n; }
int main(void)
{
    uint32_t i;
    fs_vmax = FS_NV;
    for (i = 0; i < FS_NV / 2u; i++) fs_note_on((uint16_t)(0x400u + i), (uint8_t)(60u + i), 1);
    for (i = 0; i < FS_NV / 2u; i++) CHECK(!fs_v[i].active && fs_v[FS_NV / 2u + i].active, "the first 8 voices go to core 1");
    fs_note_on(0x500u, 72, 0);
    CHECK(fs_v[0].active, "the 9th goes to core 0");
    /* the cap: 9 sounding, cap 5: four go, the groove's (bank 1) before the held key (bank 0) */
    for (i = 0; i < FS_NV; i++) if (fs_v[i].active) { fs_v[i].env = 1 << 26; fs_v[i].stage = 1; }
    fs_v[9].stage = 2; fs_v[9].env = 1 << 27;            /* a tail, even a loud one, goes first */
    for (i = 0; i < FS_NBANK; i++) fs_bk[i].rel_s = 20000u;   /* (a release of ~0.45 s: the fast one is shorter) */
    fs_vmax = 5;
    fs_enforce_cap();
    {
        uint32_t rel = 0;
        for (i = 0; i < FS_NV; i++) rel += fs_v[i].active && fs_v[i].stage == 2u;
        printf("released %u of %u\n", (unsigned)rel, (unsigned)n_active());
        CHECK(rel == 4u, "four released to meet the cap of five");
    }
    CHECK(fs_v[9].stage == 2u && fs_v[9].env == (1 << 27) && fs_v[9].rel_mul < ONE, "the tail went first, let go fast (no step in its level)");
    CHECK(fs_v[0].stage == 1u, "the held key is kept");
    fs_vmax = FS_NV; fs_v[0].stage = 1;
    fs_enforce_cap();
    CHECK(fs_v[0].stage == 1u, "under the cap nothing is touched");
    printf(fails ? "governor_test: %u FAILED\n" : "governor_test: ok\n", (unsigned)fails);
    return fails != 0;
}
