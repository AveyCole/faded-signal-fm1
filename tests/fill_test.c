/* SPDX-License-Identifier: GPL-3.0-only */
/* (3.4) NOTE REPEAT, per-pattern TEMPO and PERFORMANCE FILL.
 * TEMPO: a pattern keeps its own BPM (0: follow the global one); a 3.3
 * groove (G_VER 6) migrates with bpm 0. FILL: while g_fill counts down, a
 * step fires whatever its CHANCE says and gains one ratchet hit. NOTE REPEAT
 * is nr_poll (a held drum key re-struck at the rate), host-tested below. */
#define main faded_main
#include "../firmware/src/faded.c"
#undef main
#include <stdio.h>
static int32_t L_[256], R_[256];
static void run(uint32_t samples) { uint32_t i; for (i = 0; i < samples; i += 256u) fs_groove(L_, R_, 256); }
static uint32_t fails;
#define CHECK(c, m) do { if (!(c)) { printf("FAIL %s\n", m); fails++; } } while (0)
static void reset(void)
{
    uint32_t t, s;
    fs_play = 0; run(256);
    fs_groove_default(); fs_stx_clear();
    for (t = 0; t < G_NT; t++) for (s = 0; s < 4u; s++) fs_g.steps[t][s] = 0;
    fs_g.swing = 50; fs_g.pages = 1; fs_bpm = 120; fs_g.mute = 0;
    for (t = 0; t < G_NT; t++) fs_lane.spd[t] = 1;
    g_fire_n = 0; g_hs = 0; g_rt_n[0] = g_rt_n[1] = g_rt_n[2] = 0;
    g_fill = 0;
}
int main(void)
{
    const int32_t S = 661500 / 120;            /* a 16th at 120: 5512 samples */
    /* migration: a 3.3 groove (G_VER 6) comes in with no tempo of its own
     * (bpm 0: follow the global one), and the struct grew by the bpm byte */
    {
        fs_groove_v6_t old;
        fs_groove_t g;
        uint32_t t;
        memset(&old, 0, sizeof old);
        old.ver = 6; old.kit = 2; old.swing = 62; old.pages = 2;
        old.llen[M_SYN] = 3; old.llen[M_KICK] = 5;
        old.prm[M_SYN][G_VOL] = 100; old.note[0][4] = 65;
        for (t = 0; t < G_NT; t++) old.hum[t] = 40;
        { static fs_groove9_t g9; g_groove_from_v6(&g9, &old); g_groove_narrow(&g, &g9); }
        printf("migrated: ver %u kit %u bpm %u\n", (unsigned)g.ver, (unsigned)g.kit, (unsigned)g.bpm);
        CHECK(g.ver == G_VER, "version bumped to 7");
        CHECK(g.kit == 2u && g.swing == 62u && g.pages == 2u, "the old fields survive");
        CHECK(g.llen[M_SYN] == 3u && g.llen[M_KICK] == 5u, "the lane lengths survive");
        CHECK(g.prm[M_SYN][G_VOL] == 100u && g.note[0][4] == 65u, "the params and notes survive");
        for (t = 0; t < G_NT; t++) CHECK(g.hum[t] == 40u, "HUMANIZE survives migration");
        CHECK(g.bpm == 0u, "no tempo of its own: follow the global one");
        printf("sizeof v6 %u, sizeof v7 %u\n", (unsigned)sizeof(fs_groove_v6_t), (unsigned)sizeof(fs_groove9_t));
        CHECK(sizeof(fs_groove9_t) == sizeof(fs_groove_v6_t) + 10u, "v8 is v6 plus the tempo and page-length bytes");
        /* a bad tempo in a loaded groove: follow the global one */
        g.bpm = 250; fs_g = g; fs_groove_check();
        CHECK(fs_g.bpm == 0u, "a tempo outside 40..200 is dropped");
    }
    /* FILL, chance: 1:2 on step 0 plays on loops 0, 2, 4 of 6; with a fill
     * running it plays on all six (twice a loop: the fill adds a ratchet hit) */
    reset(); fs_g.steps[M_KICK][0] = 1u; fs_stx.cha[M_KICK][0] = 100;   /* 1:2 */
    fs_play = 1; run(S * 16 * 6 - 100);
    printf("1:2 over 6 loops, no fill: %u hits\n", (unsigned)g_fire_n);
    CHECK(g_fire_n == 3u, "1:2 plays on loops 0, 2, 4");
    reset(); fs_g.steps[M_KICK][0] = 1u; fs_stx.cha[M_KICK][0] = 100;
    g_fill = 200u; fs_play = 1; run(S * 16 * 6 - 100);
    printf("1:2 over 6 loops, fill: %u hits\n", (unsigned)g_fire_n);
    CHECK(g_fire_n == 12u, "a fill plays every loop whatever CHANCE says (x2 a loop, ratchet +1)");
    /* FILL, ratchet: rat 1 on step 0 is one hit; with a fill it is two
     * (a short run, so the step fires exactly once) */
    reset(); fs_g.steps[M_KICK][0] = 1u; fs_stx.rat[M_KICK][0] = 1;
    fs_play = 1; run(S * 2);
    printf("rat 1, no fill: %u hits\n", (unsigned)g_fire_n);
    CHECK(g_fire_n == 1u, "rat 1 is one hit");
    reset(); fs_g.steps[M_KICK][0] = 1u; fs_stx.rat[M_KICK][0] = 1;
    g_fill = 200u; fs_play = 1; run(S * 2);
    printf("rat 1, fill: %u hits\n", (unsigned)g_fire_n);
    CHECK(g_fire_n == 2u, "a fill adds one ratchet hit");
    /* FILL, ratchet 4: four hits, not five (the fill caps at 4) */
    reset(); fs_g.steps[M_KICK][0] = 1u; fs_stx.rat[M_KICK][0] = 4;
    g_fill = 200u; fs_play = 1; run(S * 2);
    printf("rat 4, fill: %u hits\n", (unsigned)g_fire_n);
    CHECK(g_fire_n == 4u, "a fill never pushes past 4 ratchets");
    /* FILL, countdown: 16 steps in, a 16-step fill is spent */
    reset(); fs_g.steps[M_KICK][0] = 1u;
    g_fill = 16u; fs_play = 1; run(S * 17);
    printf("fill left after 17 steps: %u\n", (unsigned)g_fill);
    CHECK(g_fill == 0u, "the fill counts down a step at a time");
    /* NOTE REPEAT (nr_poll): a held drum key re-struck at the rate, only
     * while playing and only when repeat is on */
    {
        uint32_t keys = 1u << 0, hits = 0, i;   /* key 0: a white key, drum 0 */
        reset();
        nr_on = 0; nr_rate = 2u; nr_gq = -1; drum_keys = 1;
        fs_play = 1; run(S * 2);   /* let fs_gq start */
        fs_drum_live = 0; nr_poll(keys, PG_TONE);
        CHECK(fs_drum_live == 0u, "repeat off: a held key does not roll");
        nr_on = 1; nr_gq = -1;
        /* 1/16 (div 2): a roll on every even 32nd. Run a 32nd at a time and
         * count how many nr_poll calls light the drum. */
        for (i = 0; i < 8u; i++) {
            run(S / 2);   /* a 32nd */
            fs_drum_live = 0; nr_poll(keys, PG_TONE);
            if (fs_drum_live & 1u) hits++;
        }
        printf("1/16 over 8 32nds: %u rolls\n", (unsigned)hits);
        CHECK(hits == 4u, "1/16 rolls on every other 32nd");
        /* 1/4 (div 8): a roll on every eighth 32nd */
        reset(); nr_on = 1; nr_rate = 0u; nr_gq = -1; drum_keys = 1;
        fs_play = 1; run(S * 2); hits = 0;
        for (i = 0; i < 16u; i++) {
            run(S / 2);
            fs_drum_live = 0; nr_poll(keys, PG_TONE);
            if (fs_drum_live & 1u) hits++;
        }
        printf("1/4 over 16 32nds: %u rolls\n", (unsigned)hits);
        CHECK(hits == 2u, "1/4 rolls on every eighth 32nd");
        /* stopped: it free-runs on the tempo (a held key rolls even when
         * the groove is not running) */
        reset(); nr_on = 1; nr_rate = 2u; nr_gq = -1; drum_keys = 1; nr_t = 0;
        fs_play = 0; fs_bpm = 120; fm1_ms = 1000u;   /* 1/16 at 120: a roll every 125 ms */
        fs_drum_live = 0; nr_poll(keys, PG_TONE);
        CHECK(fs_drum_live == 1u, "stopped: a held key rolls (free-running)");
        fm1_ms = 1100u;   /* 100 ms on: not yet time for the next roll */
        fs_drum_live = 0; nr_poll(keys, PG_TONE);
        CHECK(fs_drum_live == 0u, "stopped: no roll before the interval is up");
        fm1_ms = 1130u;   /* 130 ms on: past the 125 ms interval */
        fs_drum_live = 0; nr_poll(keys, PG_TONE);
        CHECK(fs_drum_live == 1u, "stopped: the next roll lands after the interval");
        /* drum_keys off: no roll (the keys are synth notes) */
        reset(); nr_on = 1; nr_rate = 2u; nr_gq = -1; drum_keys = 0;
        fs_play = 1; run(S * 2);
        fs_drum_live = 0; nr_poll(keys, PG_TONE);
        CHECK(fs_drum_live == 0u, "drum_keys off: a held key does not roll");
    }
    puts(fails ? "FAILED" : "all fill/tempo tests pass");
    return (int)fails;
}
