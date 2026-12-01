#define main faded_main
#include "../firmware/src/faded.c"
#undef main
#include <string.h>
static int find(const char *n) { uint32_t i; for (i = 0; i < NPRESET; i++) if (!strcmp(PRESET[i].name, n)) return (int)i; return -1; }
static void stamp(const char *name, uint32_t n) { uint32_t h = name_hash(name); eng.pad[0] = (uint8_t)h; eng.pad[1] = (uint8_t)(h >> 8); eng.pad[2] = (uint8_t)n; }
int main(void)
{
    int b = find("FM BELLS"), hp = find("FM HARP"), fail = 0;
    uint32_t i, nfm = 0;
    if (b < 0 || hp < 0 || find("DX GARUDAYDRE") >= 0 || find("DX SWISSYNTH") >= 0) { puts("FAIL names"); return 1; }   /* (3.4.6) the DX presets are gone */
    for (i = 0; i < NPRESET; i++) {
        if (!strncmp(PRESET[i].name, "FM ", 3)) nfm++;
        if (PRESET[i].eng != 1u && !strncmp(PRESET[i].name, "FM ", 3)) fail = 1;
    }
    if (nfm != 32u || NPRESET != 72u) { printf("FAIL the list: %u FM of %u\n", nfm, (unsigned)NPRESET); fail = 1; }
    /* 1: an old save (no stamp): index points at HARP, p[] from something else -> HARP's sound loaded */
    memset(&eng, 0, sizeof eng); set.preset = (uint8_t)hp; memset(set.p, 7, sizeof set.p);
    preset_refind();
    if (set.preset != hp || set.p[0] != PRESET[hp].p[0] || eng.live != PRESET[hp].eng) { puts("FAIL old save"); fail = 1; }
    /* 2: a stamped save of FM BELLS from a shorter list: found by name, p[] kept */
    set.preset = 5; memset(set.p, 9, sizeof set.p); stamp("FM BELLS", 40);
    preset_refind();
    if (set.preset != b || set.p[0] != 9) { puts("FAIL moved"); fail = 1; }
    /* 3: user slot 2 saved when the list had 40 presets -> slot 2 now */
    set.preset = 42; eng.pad[0] = eng.pad[1] = 0; eng.pad[2] = 40; set.p[0] = 9;
    preset_refind();
    if (set.preset != NPRESET + 2u || set.p[0] != 9) { puts("FAIL user"); fail = 1; }
    /* 4: a current stamped save: left alone */
    set.preset = (uint8_t)b; set.p[0] = 3; eng_stamp(); preset_refind();
    if (set.preset != b || set.p[0] != 3) { puts("FAIL same"); fail = 1; }
    /* 5 (v2.7 -> v2.8, DX gone): the keys on a gone FM reduction -> preset 0, no twin left */
    set.preset = 49; memset(set.p, 9, sizeof set.p); stamp("FM GARUDA DREAM", 95);
    preset_refind();
    if (set.preset != 0 || eng.live != PRESET[0].eng || set.p[0] != PRESET[0].p[0]) { printf("FAIL gone -> 0 (%u)\n", set.preset); fail = 1; }
    /* 6: v2.7's lanes: HARP (v2.7 index 62 = 31 now), FM SWISSYNTH (33: its twin is gone, 0), a user slot (95 + 1), DX SWISSYNTH (94: gone, 0) */
    fs_g.preset[0] = 63; fs_g.preset[1] = 34; fs_g.preset[2] = 97; pat[1].g.preset[0] = 95;
    stamp("FM BELLS", 95); set.preset = (uint8_t)b;
    preset_refind();
    if (fs_g.preset[0] != hp + 1 || fs_g.preset[1] != 1 || fs_g.preset[2] != NPRESET + 2u || pat[1].g.preset[0] != 1)
        { printf("FAIL lanes %u %u %u %u\n", fs_g.preset[0], fs_g.preset[1], fs_g.preset[2], pat[1].g.preset[0]); fail = 1; }
    /* 7: a v2.8 save (64 presets): lanes keep their factory places, a user slot moves to after the new ones */
    fs_g.preset[0] = (uint8_t)(hp + 1); fs_g.preset[1] = 64u + 3u; fs_g.preset[2] = 0;
    stamp("FM BELLS", 64); set.preset = (uint8_t)b;
    preset_refind();
    if (fs_g.preset[0] != hp + 1 || fs_g.preset[1] != NPRESET + 3u) { printf("FAIL v2.8 lanes %u %u\n", fs_g.preset[0], fs_g.preset[1]); fail = 1; }
    printf("%s (NPRESET %u)\n", fail ? "FAILED" : "all 7 cases pass", (unsigned)NPRESET);
    return fail;
}
