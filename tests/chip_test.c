/* SPDX-License-Identifier: GPL-3.0-only */
/* (3.4.9) the CHIP engine: 8-bit GBA squares (two detuned, duty from WAVE, a square sub).
 * A CHIP preset sounds, differs from the ANALOG engine, and two duty cycles sound different. */
#define main faded_main
#include "../firmware/src/faded.c"
#undef main
#include <string.h>
static int32_t out_[512];
static uint32_t fails;
#define CHECK(c, m) do { if (!(c)) { printf("FAIL %s\n", m); fails++; } } while (0)
static int find(const char *n) { uint32_t i; for (i = 0; i < NPRESET; i++) if (!strcmp(PRESET[i].name, n)) return (int)i; return -1; }
static int32_t render_note(uint32_t lane, uint32_t note, uint32_t nblocks)
{
    uint32_t i, k;
    int32_t peak = 0;
    for (i = 0; i < nblocks; i++) {
        for (k = 0; k < 512u; k++) out_[k] = 0;
        if (i == 0) fs_seq_note((uint16_t)((lane == M_FM ? G_FM_ID : G_HEX_ID) + 0), (uint8_t)note, ONE, 200, 0, 0, ONE, ONE, lane == M_FM ? 3u : 1u);
        fs_audio(out_, 256);
        for (k = 0; k < 512u; k++) { int32_t a = out_[k] < 0 ? -out_[k] : out_[k]; if (a > peak) peak = a; }
    }
    return peak;
}
int main(void)
{
    int chip = find("CHIP LEAD"), thin = find("CHIP THIN"), bass = find("CHIP BASS");
    uint32_t i;
    int32_t pc, pa, pt;
    CHECK(chip >= 0 && PRESET[chip].eng == 4u, "a CHIP preset exists with eng 4");
    CHECK(thin >= 0 && PRESET[thin].eng == 4u, "a second CHIP preset exists");
    CHECK(bass >= 0 && PRESET[bass].eng == 4u, "a CHIP bass exists");
    { uint32_t found = 0; for (i = 0; i < NPRESET; i++) if (PRESET[i].eng == 4u) { found = 1; break; } CHECK(found, "an eng-4 preset is findable"); }
    fs_bpm = 100; fs_play = 1; fs_groove_default();
    /* CHIP sounds: the FM lane on a CHIP preset, a note, rendered */
    lane_sound(M_FM - M_HEX, (uint32_t)chip);
    CHECK(fs_lane.eng[M_FM - M_HEX] == 4u, "the FM lane takes eng 4");
    pc = render_note(M_FM, 60, 40);
    printf("CHIP note peak %d\n", (int)pc);
    CHECK(pc > 1000, "CHIP renders sound");
    /* a thin duty (12.5%) sounds different from a 50% square */
    lane_sound(M_FM - M_HEX, (uint32_t)thin);
    pt = render_note(M_FM, 60, 40);
    printf("CHIP thin peak %d\n", (int)pt);
    CHECK(pt > 1000, "CHIP thin renders");
    CHECK(pt != pc, "duty changes the sound");
    /* a CHIP bass renders */
    lane_sound(M_FM - M_HEX, (uint32_t)bass);
    { int32_t pk = render_note(M_FM, 48, 40); printf("CHIP bass peak %d\n", (int)pk); CHECK(pk > 1000, "CHIP bass renders"); }
    /* the same note on ANALOG (a saw) is not the CHIP square */
    lane_sound(M_FM - M_HEX, 0u);
    CHECK(fs_lane.eng[M_FM - M_HEX] == 0u, "the FM lane takes eng 0");
    pa = render_note(M_FM, 60, 40);
    printf("ANALOG note peak %d\n", (int)pa);
    CHECK(pa > 1000, "ANALOG renders sound");
    CHECK(pa != pc, "CHIP differs from ANALOG");
    puts(fails ? "FAILED" : "all CHIP tests pass");
    return (int)fails;
}
