/* SPDX-License-Identifier: GPL-3.0-only */
/* (3.2-fix) the crackle fix: a hot last block caps new voices at 12 (they steal
 * instead of adding) and fades the two quietest tails. Drives fs_note_on
 * directly with fs_render_raw set by hand, as app_audio sets it on device. */
#define main faded_main
#include "../firmware/src/faded.c"
#undef main
#include <stdio.h>
static uint32_t fails;
#define CHECK(c, m) do { if (!(c)) { printf("FAIL %s\n", m); fails++; } } while (0)
static uint32_t n_active(void) { uint32_t i, n = 0; for (i = 0; i < FS_NV; i++) n += fs_v[i].active; return n; }
static void reset_voices(void) { uint32_t i; for (i = 0; i < FS_NV; i++) { fs_v[i].active = 0; fs_v[i].stage = 0; fs_v[i].env = 0; fs_v[i].id = 0xFFFFu; } }
int main(void)
{
    uint32_t i;
    fs_groove_default();
    fs_steals = 0;

    /* a cool block lets all 16 voices sound */
    fs_vmax = FS_NV; fs_render_raw = 50u; reset_voices();
    for (i = 0; i < 16u; i++) fs_note_on((uint16_t)(100 + i), (uint8_t)(60 + i), 0);
    printf("cool block, 16 notes: %u voices\n", n_active());
    CHECK(n_active() == 16u, "cool block reaches 16 voices");

    /* a hot block caps new voices at 12: the 13th steals instead of adding */
    fs_vmax = FS_NV; fs_render_raw = 90u; reset_voices();
    for (i = 0; i < 16u; i++) fs_note_on((uint16_t)(100 + i), (uint8_t)(60 + i), 0);
    printf("hot block, 16 notes: %u voices\n", n_active());
    CHECK(n_active() == 12u, "hot block caps at 12 voices");

    /* a warm block (76%) still caps, a 75% block does not */
    fs_vmax = FS_NV; fs_render_raw = 76u; reset_voices();
    for (i = 0; i < 16u; i++) fs_note_on((uint16_t)(100 + i), (uint8_t)(60 + i), 0);
    CHECK(n_active() == 12u, "76% caps at 12");
    fs_vmax = FS_NV; fs_render_raw = 75u; reset_voices();
    for (i = 0; i < 16u; i++) fs_note_on((uint16_t)(100 + i), (uint8_t)(60 + i), 0);
    CHECK(n_active() == 16u, "75% does not cap");

    /* the shed fades the two quietest tails and leaves the rest alone */
    fs_vmax = FS_NV; fs_render_raw = 50u; reset_voices();
    for (i = 0; i < 4u; i++) fs_note_on((uint16_t)(100 + i), (uint8_t)(60 + i), 0);
    fs_note_off(100); fs_note_off(101); fs_note_off(102);
    { uint32_t k, seen = 0; for (k = 0; k < FS_NV; k++) if (fs_v[k].active && fs_v[k].stage == 2u) {
        fs_v[k].env = (int32_t)(100000u * (seen + 1u)); seen++; } }
    { int32_t before[3]; uint32_t k, n = 0;
      for (k = 0; k < FS_NV; k++) if (fs_v[k].active && fs_v[k].stage == 2u) before[n++] = fs_v[k].env;
      fs_shed_tails();
      { uint32_t m = 0; for (k = 0; k < FS_NV; k++) if (fs_v[k].active && fs_v[k].stage == 2u) {
            int32_t e = fs_v[k].env;
            if (m < 2u) CHECK(e == before[m] / 4, "the two quietest tails fade to a quarter");
            else CHECK(e == before[m], "the loudest tail is untouched");
            m++; } } }
    printf("shed: quietest tails quartered, loudest untouched\n");

    /* no tails at all: the shed is a no-op, not a crash */
    reset_voices();
    fs_shed_tails();
    CHECK(n_active() == 0u, "shed with no tails is a no-op");

    puts(fails ? "FAILED" : "all fix tests pass");
    return (int)fails;
}
