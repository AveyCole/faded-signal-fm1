/* SPDX-License-Identifier: GPL-3.0-only */
/* The manual's screens (docs/manual.html), drawn by the firmware's own code: each page as the FM-1 shows it, to
 * argv[1]/NAME.ppm (tools/manual.py turns them into the manual's pictures) */
#define main faded_main
#include "../firmware/src/faded.c"
#undef main
static const char *dir;
static void dump(const char *name)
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
static int32_t out_[512];
static void sound(void) { uint32_t i, k; for (i = 0; i < 40u; i++) { for (k = 0; k < 512u; k++) out_[k] = 0; fs_audio(out_, 256); } }
static void page(uint32_t pg, const char *name)
{
    toast_t = 0;
    draw_head(); draw_name(pg); draw_info(); draw_page(pg); draw_scope(0, -1);
    dump(name);
}
static int find(const char *n) { uint32_t i; for (i = 0; i < NPRESET; i++) if (!strcmp(PRESET[i].name, n)) return (int)i; return 0; }
static void groove(uint32_t bank, int32_t held, const char *name)
{
    toast_t = 0; g_bank = bank; g_held = held;
    draw_head(); draw_name(PG_GROOVE); draw_gparams(); draw_groove(-1);
    dump(name);
    g_held = -1;
}
int main(int argc, char **argv)
{
    uint32_t s;
    dir = argc > 1 ? argv[1] : ".";
    set_load(); set.root = 2; set.scale = 0; set.oct = 3; set.bpm = 88; set.live = 100;
    load_preset((uint32_t)find("FADED PAD")); set_apply();
    fs_on(1, 62); fs_on(2, 65); fs_on(3, 69); sound();       /* (a chord in the scope) */

    /* HOME and the sound pages */
    draw_home(); dump("home");
    drum_keys = 1; draw_home(); dump("home_drums"); drum_keys = 0;
    { char cn[24]; key_n[0] = 3; key_notes[0][0] = 62; key_notes[0][1] = 65; key_notes[0][2] = 69;   /* a chord: its name */
      chord_name(cn); say(cn, ""); draw_home(); dump("home_chord"); key_n[0] = 0; toast_t = 0; }
    page(PG_FILTER, "filter"); page(PG_ENV, "envelope"); page(PG_TAPE, "tape");
    glob_bank = 0; page(PG_GLOBAL, "global"); glob_bank = 1; page(PG_GLOBAL, "global2"); glob_bank = 0;
    fs_mod.lfo[0] = 70; fs_mod.lfo[1] = 50; fs_mod.lfo[2] = LFO_CUT; fs_mod.lfo[3] = LS_TRI; mod_apply();
    page(PG_LFO, "lfo");
    fs_mod.sc[0] = M_KICK; fs_mod.sc[1] = 0; fs_mod.sc[2] = 90; fs_mod.sc[5] = 50; mod_apply();
    side_bank = 0; page(PG_SIDE, "sidechain"); side_bank = 1; page(PG_SIDE, "sidechain2"); side_bank = 0;

    /* FX, the mixer */
    toast_t = 0; fx_on = (1u << 0) | (1u << 8); fx_focus = 0; draw_head(); draw_name(PG_FX); draw_info(); draw_fx(); dump("fx"); fx_on = 0;
    fs_groove_default();
    mix_bank = 0; mix_knob = 0; draw_head(); draw_name(PG_MIX); draw_info(); draw_mix(); dump("mixer");

    /* GROOVE and its knob sets (DR5: a clap, DR6: a tom) */
    g_set(M_DR5, 4, 1); g_set(M_DR5, 12, 1); g_set(M_DR6, 14, 1); g_set(M_DR6, 15, 1);
    fs_lk[M_HEX][4][G_PITCH] = 70; fs_g.mute = 1u << M_METAL;
    g_track = M_KICK; groove(0, -1, "groove");
    g_track = M_HEX; groove(0, 4, "gs1");
    g_track = M_SNARE; groove(1, -1, "gs2");
    fs_stx.cha[M_SNARE][4] = 108; fs_stx.vel[M_SNARE][4] = 90; fs_stx.nud[M_SNARE][4] = 3; groove(2, 4, "gs3");
    fs_stx.lcha[M_SNARE] = 80; groove(2, -1, "steps");
    g_track = M_DR6; fs_g.llen[M_DR6] = 12; groove(3, -1, "gs4");
    g_track = M_KICK; pat_used = 3; pat_chain = 1; pat_rep = 3; pat_next = 1; groove(4, -1, "patterns"); pat_next = -1;

    /* the Genie, SONGS */
    draw_genie_intro(); dump("genie_intro");
    gn_init(); gn.config.root = set.root; gn.config.scale = GN_HOME;   /* (as app_main starts it) */
    g_track = M_HEX; gn_focus = 2; gn_intro = 0; toast_t = 0;
    draw_head(); draw_name(PG_GENIE); draw_info(); draw_genie(); dump("genie");
    memcpy(sname[0], "NIGHT DRIVE", 11); memcpy(sname[2], "TAPE HISS", 9); song_used = 0x0Du; song_sel = 2;
    toast_t = 0; draw_head(); draw_name(PG_SONG); draw_info(); draw_songs(); dump("songs");
    (void)s;
    puts("shots drawn");
    return 0;
}
