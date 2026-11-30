#define main faded_main
#include "../firmware/src/faded.c"
#undef main
#include <string.h>
static int find(const char *n) { uint32_t i; for (i = 0; i < NPRESET; i++) if (!strcmp(PRESET[i].name, n)) return (int)i; return -1; }
int main(void)
{
    int g = find("FM GARUDA DREAM"), s = find("FM SWISSYNTH"), fail = 0;
    uint32_t h;
    /* 1: an old save (no stamp): index points at GARUDA, p[] from something else -> GARUDA's sound loaded */
    memset(&eng, 0, sizeof eng); set.preset = (uint8_t)g; memset(set.p, 7, sizeof set.p);
    preset_refind();
    if (set.preset != g || set.p[0] != PRESET[g].p[0] || eng.live != PRESET[g].eng) { puts("FAIL old save"); fail = 1; }
    /* 2: a stamped save of SWISSYNTH from a shorter list (index 5 then): found by name, p[] kept */
    set.preset = 5; memset(set.p, 9, sizeof set.p); h = name_hash("FM SWISSYNTH");
    eng.pad[0] = (uint8_t)h; eng.pad[1] = (uint8_t)(h >> 8); eng.pad[2] = 40;
    preset_refind();
    if (set.preset != s || set.p[0] != 9) { puts("FAIL moved"); fail = 1; }
    /* 3: user slot 2 saved when the list had 40 presets -> slot 2 now */
    set.preset = 42; eng.pad[0] = eng.pad[1] = 0; eng.pad[2] = 40; set.p[0] = 9;
    preset_refind();
    if (set.preset != NPRESET + 2u || set.p[0] != 9) { puts("FAIL user"); fail = 1; }
    /* 4: a current stamped save: left alone */
    set.preset = (uint8_t)s; set.p[0] = 3; eng_stamp(); preset_refind();
    if (set.preset != s || set.p[0] != 3) { puts("FAIL same"); fail = 1; }
    printf("%s (NPRESET %u)\n", fail ? "FAILED" : "all 4 cases pass", (unsigned)NPRESET);
    return fail;
}
