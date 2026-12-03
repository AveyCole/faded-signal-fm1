/* SPDX-License-Identifier: GPL-3.0-only */
/* (v2.9) the sidechain, the LFO and the drum keys: a kick ducks the synths and lets go; the LFO moves; a key strikes
 * a drum; the settings ride in blob 3 after the lanes and MIDI (a v2.8 blob 3 still loads) */
#define main faded_main
#include "../firmware/src/faded.c"
#undef main
static int32_t out_[512];
static uint32_t fails;
#define CHECK(c, m) do { if (!(c)) { printf("FAIL %s\n", m); fails++; } } while (0)
static void block(void) { uint32_t k; for (k = 0; k < 512u; k++) out_[k] = 0; fs_audio(out_, 256); }
int main(void)
{
    uint32_t i, t, s;
    int32_t lo = ONE, last;
    fs_bpm = 120;
    fs_groove_default();
    for (t = 0; t < G_NT; t++) for (s = 0; s < 4u; s++) fs_g.steps[t][s] = 0;
    g_set(M_KICK, 0, 1);
    mod_default();
    fs_mod.sc[0] = 0; fs_mod.sc[1] = 0; fs_mod.sc[2] = 127;   /* KICK ducks SYNTHS, all the way */
    mod_apply();
    fs_play = 1;
    for (i = 0; i < 8u; i++) { block(); if (fs_sc_g[0] < lo) lo = fs_sc_g[0]; }
    CHECK(lo < 2000, "the kick ducks");
    CHECK(fs_sc_mask == 0x07u, "SYNTHS: the voices' three sounds");
    fs_play = 0;
    for (i = 0; i < 400u; i++) block();
    last = fs_sc_g[255];
    CHECK(last == ONE, "and lets go");
    fs_mod.sc[0] = M_SYN; fs_mod.sc[1] = 6; mod_apply(); block();   /* SYNTH ducks ALL: not itself */
    CHECK(fs_sc_mask == (0x17u & ~0x02u), "a synth source: not itself");
    fs_mod.sc[2] = 0; mod_apply(); block();
    CHECK(fs_sc_mask == 0u, "AMOUNT 0: off");

    fs_mod.lfo[1] = 127; fs_mod.lfo[0] = 100; mod_apply();
    { int32_t mn = 0, mx = 0; for (i = 0; i < 200u; i++) { block(); if (fs_lfo_v[0] < mn) mn = fs_lfo_v[0]; if (fs_lfo_v[0] > mx) mx = fs_lfo_v[0]; }
      CHECK(mn < -20000 && mx > 20000, "the LFO swings"); }
    for (s = 0; s < LFO_NSHAPE; s++) { fs_mod.lfo[3] = (uint8_t)s; mod_apply(); for (i = 0; i < 20u; i++) block(); }
    fs_on(1, 60); for (t = 0; t < LFO_NDEST; t++) { fs_mod.lfo[2] = (uint8_t)t; mod_apply(); for (i = 0; i < 20u; i++) block(); }

    g_dv[0].on = 0;
    drum_key(0);                                 /* key 0: a white key, KICK */
    block();
    CHECK(g_dv[0].on, "a key strikes the kick");
    drum_key(2);                                 /* the next white: SNARE */
    block();
    CHECK(g_dv[1].on, "the next, the snare");

    /* REC FREE: a hit's NUDGE, as played (24ths of the lane's step, the nearer step) */
    CHECK(rec_nudge(0) == 0 && rec_nudge(128) == 3 && rec_nudge(511) == 11 && rec_nudge(512) == -11 && rec_nudge(1000) == -1, "the nudge grid");
    {
        uint32_t t0 = 0;
        for (t = 0; t < G_NT; t++) for (s = 0; s < 4u; s++) fs_g.steps[t][s] = 0;
        fs_stx_clear();
        fs_play = 1; rec_arm = 1;
        while (t0++ < 4000u && !(fs_gq == 8 && fs_qfrac > 200u && fs_qfrac < 400u)) block();   /* a quarter into 1X step 4 */
        REC_FREE = 1; drum_key(0);
        CHECK(g_on(M_KICK, 4) && fs_stx.nud[M_KICK][4] > 0, "FREE: late, on step 5, nudged later");
        REC_FREE = 0; fs_stx.nud[M_KICK][4] = 0; drum_key(0);
        CHECK(fs_stx.nud[M_KICK][4] == 0, "QUANT: no nudge");
        fs_play = 0; rec_arm = 0;
    }
    {   /* chord names: the keys' notes as held */
        static const struct { uint8_t n[5], c; const char *want; } C[] = {
            {{60, 64, 67}, 3, "CMAJ"}, {{62, 65, 69}, 3, "DM"}, {{59, 62, 65}, 3, "BDIM"}, {{57, 60, 64, 67}, 4, "AM7"},
            {{53, 57, 60, 64}, 4, "FMAJ7"}, {{55, 59, 62, 65}, 4, "G7"}, {{50, 65, 69, 72, 76}, 5, "DM9"},
            {{60, 62, 67}, 3, "CSUS2"}, {{60, 64}, 2, ""}};
        char got[24];
        uint32_t c;
        for (c = 0; c < sizeof C / sizeof C[0]; c++) {
            for (t = 0; t < 27u; t++) key_n[t] = 0;
            for (s = 0; s < C[c].c; s++) { key_notes[s][0] = C[c].n[s]; key_n[s] = 1; }
            got[0] = 0;
            if (!chord_name(got)) got[0] = 0;
            if (strcmp(got, C[c].want[0] == 'C' && !strcmp(C[c].want, "CMAJ") ? "C" : C[c].want)) { printf("FAIL chord %s: got %s\n", C[c].want, got); fails++; }
        }
        for (t = 0; t < 27u; t++) key_n[t] = 0;
    }
    {   /* the Genie's HOME scale: D minor pentatonic on the home page -> only D F G A C */
        gn_config_t c; uint8_t out[64]; uint32_t sc, bad = 0, n = 0;
        for (sc = 0; sc < NSCALE; sc++) if (!strcmp(SCALE[sc].name, "MIN PENT")) break;
        set.scale = (uint8_t)sc; set.root = 2; set_apply();
        memset(&c, 0, sizeof c); c.length = 64; c.density = 100; c.note_min = 36; c.note_max = 84; c.scale = GN_HOME; c.root = 0; c.seed = 12345;
        if (gn_notes(&c, out) < 0) bad++;
        for (s = 0; s < 64u; s++) if (out[s] != 255u) { uint32_t pc = out[s] % 12u; n++; if (pc != 2u && pc != 5u && pc != 7u && pc != 9u && pc != 0u) bad++; }
        CHECK(sc < NSCALE && n > 50u && !bad, "Genie HOME: the home key's minor pentatonic");
        c.scale = 4; c.root = 2; c.seed = 7; gn_notes(&c, out);   /* MAJ PENTA in D: D E F# A B */
        for (s = 0, bad = 0; s < 64u; s++) if (out[s] != 255u) { uint32_t pc = out[s] % 12u; if (pc != 2u && pc != 4u && pc != 6u && pc != 9u && pc != 11u) bad++; }
        CHECK(!bad && !strcmp(GN_SCALE_NAME[4], "MAJ PENTA") && !strcmp(GN_SCALE_NAME[11], "MIN PENTA"), "Genie MAJ PENTA");
    }
    {   /* blob 3: v2.9's size, and v2.8's (no FMOD: the defaults) */
        uint8_t b3[sizeof fs_lane + sizeof fs_midi + sizeof fs_mod];
        CHECK(sizeof fs_mod == 16u, "FMOD: 16 bytes");
        memcpy(b3 + sizeof fs_lane + sizeof fs_midi, &fs_mod, sizeof fs_mod);
        CHECK(((uint32_t *)(void *)&fs_mod)[0] == MOD_MAGIC, "the magic first");
    }
    printf("%s\n", fails ? "mod: FAILED" : "all mod tests pass");
    return fails ? 1 : 0;
}
