/* SPDX-License-Identifier: GPL-3.0-only */
/* (v2.9) HOME: draws the big-type TONE screen for a few sounds and writes each as a PPM (argv[1]: the folder) */
#define main faded_main
#include "../firmware/src/faded.c"
#undef main
static void dump(const char *dir, const char *name)
{
    char path[512];
    FILE *f;
    uint32_t i;
    snprintf(path, sizeof path, "%s/%s.ppm", dir, name);
    f = fopen(path, "wb");
    if (!f) return;
    fprintf(f, "P6 240 240 255\n");
    for (i = 0; i < 240u * 240u; i++) {
        uint16_t c = fb[i];
        uint8_t rgb[3] = {(uint8_t)((c >> 11) << 3), (uint8_t)(((c >> 5) & 63u) << 2), (uint8_t)((c & 31u) << 3)};
        fwrite(rgb, 1, 3, f);
    }
    fclose(f);
}
static int find(const char *n) { uint32_t i; for (i = 0; i < NPRESET; i++) if (!strcmp(PRESET[i].name, n)) return (int)i; return 0; }
int main(int argc, char **argv)
{
    const char *dir = argc > 1 ? argv[1] : ".";
    uint32_t lit = 0, i;
    set.root = 2; set.scale = 0; set.oct = 3; set.bpm = 88;
    load_preset(0); draw_home(); dump(dir, "home_faded_pad");
    for (i = 0; i < 240u * 240u; i++) lit += fb[i] != C_BG;
    load_preset((uint32_t)find("FM DUSTY EPIANO")); fs_play = 1; draw_home(); dump(dir, "home_fm_long");
    load_preset((uint32_t)find("DX SWISSYNTH")); rec_arm = 1; set.arp = 1; drum_keys = 1; draw_home(); dump(dir, "home_dx");
    draw_genie_intro(); dump(dir, "genie_intro");
    fs_groove_default(); g_set(M_DR5, 4, 1); g_set(M_DR5, 12, 1); g_set(M_DR6, 14, 1); g_set(M_DR6, 15, 1); fs_g.mute = 1u << M_METAL;
    g_track = M_DR5; draw_head(); draw_name(PG_GROOVE); draw_groove(-1); draw_gparams(); dump(dir, "groove9");
    mix_bank = 1; draw_head(); draw_name(PG_MIX); draw_mix(); dump(dir, "mixer11");
    printf("%s (%u px drawn)\n", lit > 2000u ? "home drawn" : "home: FAILED, nothing drawn", lit);
    return lit > 2000u ? 0 : 1;
}
