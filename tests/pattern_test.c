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
    fs_bpm = 120; set.bpm = 120; fs_play = 0; run(256);   /* (3.4) the tempo: the tests time in 16ths at 120, so the global tempo is 120 too */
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
      CHECK(song_save(2) == 0, "song save"); CHECK(song_read(2) == 5, "song kind 5");
      printf("song: %d bytes in the slot\n", (int)slot_rlen(2));
      memset(pat, 0, sizeof pat); pat_chain = 0; pat_rep = 1; set.bpm = 90; blank();
      CHECK(song_load(2) == 0, "song load");
      CHECK(pat_chain == 3u && pat_rep == 4u && set.bpm == 133u && pat_used == used, "song header");
      for (k = 0; k < NPAT; k++) if (used >> k & 1u) CHECK(!memcmp(&pat[k], &keep[k], sizeof pat[k]), "song pattern bytes");
      set.bpm = bpm; }
    /* (v2.9) the 7-track saves: v2.5's song (one pattern), v2.8's groove blobs, pattern bank and song all widened */
    {   static song2_t o; static uint8_t img[PAT7_SIZE]; fs_lane_v3_t l7;
        fs_groove_v3_t *g7 = (fs_groove_v3_t *)(void *)img;
        uint8_t *lk7 = img + sizeof(fs_groove_v3_t), *st7 = lk7 + LK7_BYTES;
        uint32_t m;
        /* an old pattern: METAL steps, HEX (old track 4) steps and a lock, FM muted (old bit 6), CHORD's VELO (old 5) */
        memset(img, 0, sizeof img);
        g7->ver = 3; g7->swing = 55; g7->pages = 2; g7->mute = 1u << 6 | 1u << 5; g7->steps[M_METAL][0] = 0x0F0Fu; g7->steps[4][1] = 0x1234u;
        g7->prm[4][G_VOL] = 99; g7->prm[2][G_PAN] = 30; g7->note[0][5] = 70; g7->deflen[0] = 3; g7->deflen[1] = 8; g7->deflen[2] = 2;
        lk7[(4u * G_NS + 7u) * G_NLK + G_PITCH] = 61;
        m = FS_ST_MAGIC; memcpy(st7, &m, 4); st7[4 + 2u * G_NT7 * G_NS + 5u * G_NS + 3u] = 50;   /* vel[5][3] */
        memset(&l7, 0, sizeof l7); l7.magic = FS_LANE_MAGIC; for (k = 0; k < G_NT7; k++) l7.spd[k] = 1; l7.spd[6] = 3; l7.spd[5] = 2;
#define CHECK7(where, what) do { const pat_t *q_ = (where); \
        CHECK(q_->g.ver == G_VER && q_->g.swing == 55u && q_->g.pages == 2u && q_->g.mute == (1u << M_CHORD) && q_->g.steps[M_METAL][0] == 0x0F0Fu && q_->g.steps[M_SYN][1] == 0x1234u \
              && q_->g.steps[M_DR5][1] == 0u && q_->g.prm[M_SYN][G_VOL] == 99u && q_->g.prm[M_METAL][G_PAN] == 30u && q_->g.note[0][5] == 70u \
              && q_->lk[M_SYN][7][G_PITCH] == 61u && q_->lk[M_DR5][7][G_PITCH] == 0u && q_->stx[4 + 2u * G_NT * G_NS + M_CHORD * G_NS + 3u] == 50u, what); } while (0)
        /* v2.5's song */
        memset(&o, 0, sizeof o); o.a.magic = SONG2_MAGIC; memcpy(o.a.setb, &set, sizeof set); memcpy(o.a.engb, &eng, sizeof eng);
        memcpy(o.a.laneb, &l7, sizeof l7); memcpy(&o.a.g, g7, sizeof o.a.g); memcpy(o.a.lk, lk7, LK7_BYTES); memcpy(o.stx, st7, STX7_SIZE);
        slot_save(5, &o, sizeof o); blank();
        CHECK(song_read(5) == 2 && song_load(5) == 0, "v2.5 song");
        CHECK(pat_cur == 0u && pat_used == 1u && fs_lane.spd[M_CHORD] == 2u, "v2.5 song as A");
        CHECK7(&pat[0], "v2.5 song widened");
        /* v2.8's blobs 0, 2, 5 */
        blob_save(0, g7, sizeof *g7);
        { static uint8_t b[LKF7_SIZE]; m = FS_LK_MAGIC; memcpy(b, &m, 4); memcpy(b + 4, lk7, LK7_BYTES); blob_save(2, b, sizeof b); }
        blob_save(5, st7, STX7_SIZE);
        blob_save(6, "none", 4);
        blank(); set_load(); pat_store(pat_cur);
        CHECK7(&pat[pat_cur], "v2.8 blobs 0 2 5 widened");
        /* v2.8's pattern bank: A playing, B in the bank */
        { pat_hdr_t h = {0, 3, 0, 1}; m = PB_MAGIC;
          memcpy(pb_buf, &m, 4); pb_buf[4] = 1; pb_buf[5] = pb_buf[6] = pb_buf[7] = 0;
          pb_n = 8; pb_part = 0; pb_bad = 0; pk_sink = pb_sink; pk_nl = pk_nz = 0;
          pk_bytes(&h, sizeof h); pk_end(); pk_bytes(img, sizeof img); pk_end();
          while (pb_n < SECTOR_MAX) pb_buf[pb_n++] = 0;
          blob_save(6, pb_buf, SECTOR_MAX); }
        memset(pat, 0x55, sizeof pat); pat_used = 0;
        pat_bank_load();
        CHECK(pat_used == 3u, "v2.8 bank header");
        CHECK7(&pat[1], "v2.8 bank pattern widened");
        /* v2.8's song (SNG3): A and C */
        { song3_hdr_t h3; memset(&h3, 0, sizeof h3); memcpy(h3.setb, &set, sizeof set); memcpy(h3.engb, &eng, sizeof eng); memcpy(h3.laneb, &l7, sizeof l7);
          h3.p.cur = 2; h3.p.used = 5; h3.p.chain = 0; h3.p.rep = 1; m = SONG3_MAGIC;
          slot_wbegin(6); slot_wput((const uint8_t *)&m, 4);
          ss_n = 0; ss_bad = 0; pk_sink = ss_sink; pk_nl = pk_nz = 0;
          pk_bytes(&h3, sizeof h3); pk_end(); pk_bytes(img, sizeof img); pk_end(); pk_bytes(img, sizeof img); pk_end();
          if (ss_n) slot_wput(ss_buf, ss_n);
          slot_wend(); }
        blank();
        CHECK(song_read(6) == 3 && song_load(6) == 0, "v2.8 song");
        CHECK(pat_cur == 2u && pat_used == 5u && fs_lane.spd[M_CHORD] == 2u, "v2.8 song header");
        CHECK7(&pat[0], "v2.8 song A widened");
        pat_store(pat_cur);
        CHECK7(&pat[2], "v2.8 song C widened, playing");
    }
    /* (v2.9) a lane's own length: KICK on step 1 of a 3-step lane, in a 16-step pattern: 0 3 6 9 12 15 */
    {   uint32_t kicks = 0, snares = 0;
        fs_play = 0; run(256);
        set.bpm = 120; fs_bpm = 120;   /* (3.4) the song tests before this one leave the global tempo elsewhere */
        blank(); pat_chain = 0; pat_next = -1; fs_g.steps[M_KICK][0] = 1u; fs_g.steps[M_SNARE][0] = 1u; fs_g.llen[M_KICK] = 3;
        g_fire_n = 0; g_hs = 0; fs_play = 1; run(BAR - 300);
        for (i = 0; i < g_fire_n; i++) { if (g_fire_t[i] == M_KICK) kicks++; if (g_fire_t[i] == M_SNARE) snares++; }
        printf("lane length 3 over a bar: %u kicks, %u snare\n", (unsigned)kicks, (unsigned)snares);
        CHECK(kicks == 6u && snares == 1u, "lane length");
        fs_play = 0; run(256); fs_g.llen[M_KICK] = 0;
    }
    puts(fails ? "FAILED" : "all pattern tests pass");
    return (int)fails;
}
