#define main faded_main
#include "../firmware/src/faded.c"
#undef main
static int32_t L_[256], R_[256];
static void run(uint32_t samples) { uint32_t i; for (i = 0; i < samples; i += 256u) fs_groove(L_, R_, 256); }
static uint32_t fails;
#define CHECK(c, m) do { if (!(c)) { printf("FAIL %s\n", m); fails++; } } while (0)
static void blank(void) { uint32_t t, s; fs_groove_default(); fs_stx_clear(); for (t = 0; t < G_NT; t++) for (s = 0; s < 4u; s++) fs_g.steps[t][s] = 0;
    fs_g.swing = 50; fs_g.pages = 1; fs_g.mute = 0; memset(fs_lk, 0, sizeof fs_lk); for (t = 0; t < G_NT; t++) fs_lane.spd[t] = 1; }
int main(void)
{
    const uint32_t S = 661500u / 120u, BAR = S * 16u;
    uint32_t i, k;
    fs_bpm = 120; fs_play = 0; run(256);
    blank(); pat_cur = 0; pat_used = 1; pat_chain = 0; pat_rep = 1; pat_next = -1; pat_store(0);
    fs_g.steps[M_KICK][0] = 1u;                         /* A: kick on 1 */
    pat_pick(1);                                        /* stopped: B now, a copy of A */
    CHECK(pat_cur == 1u && (pat_used & 2u) && fs_g.steps[M_KICK][0] == 1u, "B a copy of A");
    fs_g.steps[M_KICK][0] = 0; fs_g.steps[M_SNARE][0] = 1u; fs_lk[M_SNARE][0][G_PITCH] = 77; fs_stx.cha[M_SNARE][0] = 0;
    pat_pick(0);
    CHECK(pat_cur == 0u && fs_g.steps[M_KICK][0] == 1u && fs_g.steps[M_SNARE][0] == 0u, "back to A");
    /* chain A-B, repeat 2: K K S S K */
    pat_chain = 1; pat_rep = 2; g_fire_n = 0; g_hs = 0; fs_play = 1; run(BAR * 5 - 300);
    printf("chain A-B x2:"); for (i = 0; i < g_fire_n; i++) printf(" %c@%u", g_fire_t[i] == M_KICK ? 'K' : 'S', (unsigned)(g_fire_at[i] / BAR)); printf("\n");
    CHECK(g_fire_n == 5u && g_fire_t[0] == M_KICK && g_fire_t[1] == M_KICK && g_fire_t[2] == M_SNARE && g_fire_t[3] == M_SNARE && g_fire_t[4] == M_KICK, "chain order");
    fs_play = 0; run(256);
    /* queued while playing: at the end */
    pat_chain = 0; if (pat_cur != 0u) pat_pick(0); g_fire_n = 0; g_hs = 0; fs_play = 1; run(BAR / 2);
    pat_pick(1); CHECK(pat_cur == 0u && pat_next == 1, "queued, not yet");
    run(BAR * 2 - BAR / 2 - 300);
    CHECK(pat_cur == 1u && pat_next == -1 && g_fire_n == 2u && g_fire_t[0] == M_KICK && g_fire_t[1] == M_SNARE, "queued switch at the end");
    fs_play = 0; run(256);
    /* the bank over a power-off: packed in blobs 6/7, back */
    { static pat_t keep[NPAT]; uint8_t cur = pat_cur, used = pat_used;
      pat_store(pat_cur); memcpy(keep, pat, sizeof pat);
      CHECK(pat_bank_save() == 0, "bank save");
      memset(pat, 0x55, sizeof pat); pat_used = 0;
      pat_bank_load();
      CHECK(pat_cur == cur && pat_used == used, "bank header");
      for (k = 0; k < NPAT; k++) if (used >> k & 1u) CHECK(!memcmp(&pat[k], &keep[k], sizeof pat[k]), "bank pattern bytes");
      printf("bank packed into %u part(s)\n", (unsigned)(pb_part + 1u)); }
    /* a song: all patterns, packed, back */
    { static pat_t keep[NPAT]; uint8_t used; uint8_t bpm = set.bpm;
      pat_chain = 3; pat_rep = 4; set.bpm = 133; pat_store(pat_cur); memcpy(keep, pat, sizeof pat); used = pat_used;
      CHECK(song_save(2) == 0, "song save"); CHECK(song_read(2) == 3, "song kind 3");
      printf("song: %d bytes in the slot\n", (int)slot_rlen(2));
      memset(pat, 0, sizeof pat); pat_chain = 0; pat_rep = 1; set.bpm = 90; blank();
      CHECK(song_load(2) == 0, "song load");
      CHECK(pat_chain == 3u && pat_rep == 4u && set.bpm == 133u && pat_used == used, "song header");
      for (k = 0; k < NPAT; k++) if (used >> k & 1u) CHECK(!memcmp(&pat[k], &keep[k], sizeof pat[k]), "song pattern bytes");
      set.bpm = bpm; }
    /* a v2.5 song (one pattern) still loads, as A */
    { static song2_t o; memset(&o, 0, sizeof o); o.a.magic = SONG2_MAGIC; memcpy(o.a.setb, &set, sizeof set); memcpy(o.a.engb, &eng, sizeof eng);
      memcpy(o.a.laneb, &fs_lane, sizeof fs_lane); blank(); fs_g.steps[M_METAL][0] = 0x0F0Fu; o.a.g = fs_g; fs_stx_clear(); fs_stx.vel[M_METAL][3] = 50; memcpy(o.stx, &fs_stx, sizeof fs_stx);
      slot_save(5, &o, sizeof o); blank();
      CHECK(song_read(5) == 2 && song_load(5) == 0, "v2.5 song");
      CHECK(pat_cur == 0u && pat_used == 1u && fs_g.steps[M_METAL][0] == 0x0F0Fu && fs_stx.vel[M_METAL][3] == 50u && pat[0].g.steps[M_METAL][0] == 0x0F0Fu, "v2.5 song as A"); }
    puts(fails ? "FAILED" : "all pattern tests pass");
    return (int)fails;
}
