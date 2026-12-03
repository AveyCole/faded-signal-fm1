/* SPDX-License-Identifier: GPL-3.0-only */
/* (3.10) the FM lane is gone: v2.9 .. 3.9's 9-track saves load as 8 tracks. Blobs 0 2 3 5, the pattern bank (FSP8) and
 * a song (SNG4, G_VER 8 patterns): CHORD and everything before it keep their values, FM's row is dropped, the
 * sidechain's FM source / target become SYNTH's, KEYS moves up */
#define main faded_main
#include "../firmware/src/faded.c"
#undef main
#include <stdio.h>
static uint32_t fails;
#define CHECK(c, m) do { if (!(c)) { printf("FAIL %s\n", m); fails++; } } while (0)
static pat9_t p9;
static void make9(void)
{
    fs_stx9_t *x = (fs_stx9_t *)(void *)p9.stx;
    uint32_t m = FS_ST_MAGIC;
    memset(&p9, 0, sizeof p9);
    p9.g.ver = 8; p9.g.swing = 57; p9.g.pages = 2; p9.g.mute = 1u << 7 | 1u << 8; p9.g.snd_ok = 7;
    p9.g.steps[M_CHORD][0] = 0xABCDu; p9.g.steps[8][0] = 0xFFFFu; p9.g.steps[M_SYN][3] = 0x1111u;
    p9.g.prm[M_CHORD][G_VOL] = 77; p9.g.prm[8][G_VOL] = 11;
    p9.g.note[1][3] = 50; p9.g.note[2][3] = 99; p9.g.len[1][3] = 4; p9.g.deflen[1] = 8; p9.g.deflen[2] = 1;
    p9.g.nv[5] = 3; p9.g.iv[5][1] = 7; p9.g.preset[1] = 5; p9.g.preset[2] = 9;
    p9.g.llen[M_CHORD] = 12; p9.g.warp[M_CHORD] = 1; p9.g.send_d[M_CHORD] = 21; p9.g.send_r[M_CHORD] = 22;
    p9.g.glide[1] = 33; p9.g.glide[2] = 99; p9.g.hum[M_CHORD] = 44; p9.g.bpm = 120; p9.g.plen[M_CHORD] = 12; p9.g.plen[8] = 3;
    p9.lk[M_CHORD][2][0] = 40; p9.lk[8][2][0] = 90;
    memcpy(x, &m, 4); x->vel[M_CHORD][3] = 60; x->vel[8][3] = 99; x->lcha[M_CHORD] = 5; x->lcha[8] = 7;
}
static void check8(const fs_groove_t *g, const uint8_t (*lk)[G_NS][G_NLK], const uint8_t *stx, const char *what)
{
    char m[96];
    const uint8_t *vel = stx + 4u + 2u * G_NT * G_NS, *lcha = stx + 4u + 4u * G_NT * G_NS;
    snprintf(m, sizeof m, "%s: the groove", what);
    CHECK(g->ver == G_VER && g->swing == 57u && g->pages == 2u && g->mute == (1u << M_CHORD) && g->snd_ok == 3u
          && g->steps[M_CHORD][0] == 0xABCDu && g->steps[M_SYN][3] == 0x1111u && g->prm[M_CHORD][G_VOL] == 77u
          && g->note[1][3] == 50u && g->len[1][3] == 4u && g->deflen[1] == 8u && g->nv[5] == 3u && g->iv[5][1] == 7
          && g->preset[1] == 5u && g->llen[M_CHORD] == 12u && g->warp[M_CHORD] == 1u && g->send_d[M_CHORD] == 21u
          && g->send_r[M_CHORD] == 22u && g->glide[1] == 33u && g->hum[M_CHORD] == 44u && g->bpm == 120u && g->plen[M_CHORD] == 12u, m);
    snprintf(m, sizeof m, "%s: the locks and step settings", what);
    CHECK(lk[M_CHORD][2][0] == 40u && vel[M_CHORD * G_NS + 3u] == 60u && lcha[M_CHORD] == 5u, m);
}
int main(void)
{
    uint32_t t, m;
    /* the narrowing's field list matches the two structs */
    { static fs_groove9_t a; static fs_groove_t b; uint32_t od = g_narrow((uint8_t *)&b, (const uint8_t *)&a, G9_SEG, 21), os = 0;
      for (t = 0; t < 21u; t++) os += G9_SEG[t].n * G9_SEG[t].r;
      CHECK(os == (uint32_t)((uint8_t *)&a.plen[G_NT9] - (uint8_t *)&a), "the 9-track groove's fields, all of them");
      CHECK(od == (uint32_t)((uint8_t *)&b.plen[G_NT] - (uint8_t *)&b), "the 8-track groove's fields, all of them"); }
    make9();
    /* blobs 0 2 5, blob 3 with the old magics, as 3.9 kept them */
    blob_save(0, &p9.g, sizeof p9.g);
    { static uint8_t b[LKF9_SIZE]; m = FS_LK_MAGIC; memcpy(b, &m, 4); memcpy(b + 4, p9.lk, sizeof p9.lk); blob_save(2, b, sizeof b); }
    blob_save(5, p9.stx, sizeof(fs_stx9_t));
    { fs_lane9_t l9; fs_midi9_t m9; static uint8_t b3[sizeof l9 + sizeof m9 + sizeof fs_mod];
      memset(&l9, 0, sizeof l9); l9.magic = FS_LANE_MAGIC; for (t = 0; t < G_NT9; t++) l9.spd[t] = 1; l9.spd[M_CHORD] = 3; l9.spd[8] = 4; l9.eng[1] = 4; l9.eng[2] = 1;
      memset(&m9, 0, sizeof m9); m9.magic = FS_MIDI9_MAGIC; m9.och = 2; m9.ch[M_CHORD] = 9; m9.ch[8] = 5; m9.note[5] = 45;
      mod_default(); fs_mod.sc[0] = 9; fs_mod.sc[1] = 7;   /* KEYS ducks ALL */
      memcpy(b3, &l9, sizeof l9); memcpy(b3 + sizeof l9, &m9, sizeof m9); memcpy(b3 + sizeof l9 + sizeof m9, &fs_mod, sizeof fs_mod);
      blob_save(3, b3, sizeof b3); }
    blob_save(6, "none", 4);
    memset(&fs_g, 0, sizeof fs_g); memset(&fs_lkf, 0, sizeof fs_lkf); memset(&fs_stx, 0, sizeof fs_stx);
    set_load(); mod_apply();
    check8(&fs_g, fs_lk, (const uint8_t *)&fs_stx, "3.9 blobs");
    CHECK(fs_lane.magic == FS_LANE8_MAGIC && fs_lane.spd[M_CHORD] == 3u && fs_lane.eng[1] == 4u, "3.9 blob 3: the lanes");
    CHECK(fs_midi.magic == FS_MIDI_MAGIC && fs_midi.och == 2u && fs_midi.ch[M_CHORD] == 9u && fs_midi.note[5] == 45u, "3.9 blob 3: MIDI");
    CHECK(fs_mod.sc[0] == 8u && fs_mod.sc[1] == 6u, "3.9 blob 3: the sidechain, KEYS -> ALL moved up");
    fs_mod.sc[0] = 8; fs_mod.sc[1] = 4; mod_from_9(); CHECK(fs_mod.sc[0] == 6u && fs_mod.sc[1] == 2u, "FM's source / target: SYNTH's");
    /* the 3.10 layout round-trips (the same blob 3 size: the new magics tell it apart) */
    { static uint8_t b3[sizeof fs_lane + sizeof fs_midi + sizeof fs_mod]; mod_default();
      memcpy(b3, &fs_lane, sizeof fs_lane); memcpy(b3 + sizeof fs_lane, &fs_midi, sizeof fs_midi); memcpy(b3 + sizeof fs_lane + sizeof fs_midi, &fs_mod, sizeof fs_mod);
      blob_save(3, b3, sizeof b3); blob_save(0, &fs_g, sizeof fs_g); fs_lkf.magic = FS_LK_MAGIC; blob_save(2, &fs_lkf, sizeof fs_lkf); blob_save(5, &fs_stx, sizeof fs_stx); }
    memset(&fs_lane, 0, sizeof fs_lane); memset(&fs_midi, 0, sizeof fs_midi); memset(&fs_g, 0, sizeof fs_g);
    set_load();
    check8(&fs_g, fs_lk, (const uint8_t *)&fs_stx, "3.10 blobs round trip");
    CHECK(fs_lane.spd[M_CHORD] == 3u && fs_midi.ch[M_CHORD] == 9u, "3.10 blob 3 round trip");
    /* 3.9's pattern bank (FSP8): A playing, B in the bank */
    { pat_hdr_t h = {0, 3, 0, 1}; m = PB8_MAGIC;
      memcpy(pb_buf, &m, 4); pb_buf[4] = 1; pb_buf[5] = pb_buf[6] = pb_buf[7] = 0;
      pb_n = 8; pb_part = 0; pb_bad = 0; pk_sink = pb_sink; pk_nl = pk_nz = 0;
      pk_bytes(&h, sizeof h); pk_end(); pk_bytes(&p9, sizeof p9); pk_end();
      while (pb_n < SECTOR_MAX) pb_buf[pb_n++] = 0;
      blob_save(6, pb_buf, SECTOR_MAX); }
    memset(pat, 0x55, sizeof pat); pat_used = 0;
    pat_bank_load();
    CHECK(pat_used == 3u, "3.9 bank header");
    check8(&pat[1].g, (const uint8_t (*)[G_NS][G_NLK])pat[1].lk, pat[1].stx, "3.9 bank pattern B");
    /* 3.9's song (SNG4): A and D, 9 tracks; D the last pattern (its 9-track image runs into the spare room) */
    { song4_hdr_t h; fs_lane9_t l9;
      memset(&h, 0, sizeof h); memcpy(h.setb, &set, sizeof set); memcpy(h.engb, &eng, sizeof eng);
      memset(&l9, 0, sizeof l9); l9.magic = FS_LANE_MAGIC; for (t = 0; t < G_NT9; t++) l9.spd[t] = 1; l9.spd[M_CHORD] = 2; l9.eng[1] = 3;
      memcpy(h.laneb, &l9, sizeof l9);
      h.p.cur = 3; h.p.used = 9; h.p.chain = 0; h.p.rep = 1; m = SONG4_MAGIC;
      slot_wbegin(4); slot_wput((const uint8_t *)&m, 4);
      ss_n = 0; ss_bad = 0; pk_sink = ss_sink; pk_nl = pk_nz = 0;
      pk_bytes(&h, sizeof h); pk_end(); pk_bytes(&p9, sizeof p9); pk_end(); pk_bytes(&p9, sizeof p9); pk_end();
      if (ss_n) slot_wput(ss_buf, ss_n);
      slot_wend(); }
    CHECK(song_read(4) == 4, "SNG4 read");
    CHECK(song_load(4) == 0, "SNG4 loads");
    CHECK(pat_cur == 3u && pat_used == 9u && fs_lane.spd[M_CHORD] == 2u && fs_lane.eng[1] == 3u, "SNG4 header, its lanes narrowed");
    check8(&pat[0].g, (const uint8_t (*)[G_NS][G_NLK])pat[0].lk, pat[0].stx, "SNG4 pattern A");
    check8(&fs_g, fs_lk, (const uint8_t *)&fs_stx, "SNG4 pattern D, playing");
    /* and a 3.10 song round-trips as SNG5 */
    CHECK(song_save(5) == 0 && song_read(5) == 5, "SNG5 saved");
    memset(&fs_g, 0, sizeof fs_g); CHECK(song_load(5) == 0, "SNG5 loads");
    check8(&fs_g, fs_lk, (const uint8_t *)&fs_stx, "SNG5 round trip");
    /* blob 4: 3.9's filters (three lanes, then npre) and test build 4's (three, no npre); then 3.10's round trip */
    { static uint8_t b[sizeof eng + 20u]; uint8_t *f = b + sizeof eng; uint32_t k;
      eng.magic = ENG_MAGIC; eng.live = 3; memcpy(b, &eng, sizeof eng);
      m = FILT9_MAGIC; memcpy(f, &m, 4); f[4] = 5; for (k = 0; k < NUSER; k++) f[5 + k] = (uint8_t)k; f[5 + NUSER] = 1; f[6 + NUSER] = 2; f[7 + NUSER] = 6; f[8 + NUSER] = 84;
      blob_save(4, b, sizeof b); memset(&filt, 0, sizeof filt); eng.live = 0; set_load();
      CHECK(filt.magic == FILT_MAGIC && filt.live == 5u && filt.user[7] == 7u && filt.lane[0] == 1u && filt.lane[1] == 2u && eng.live == 3u, "3.9 blob 4: the filters, FM's dropped");
      blob_save(4, b, sizeof eng + 16u); memset(&filt, 0, sizeof filt); eng.live = 0; set_load();
      CHECK(filt.magic == FILT_MAGIC && filt.live == 5u && filt.lane[1] == 2u && eng.live == 3u, "test build 4's blob 4");
      filt.lane[0] = 7; eng_blob_save(); memset(&filt, 0, sizeof filt); set_load();
      CHECK(filt.magic == FILT_MAGIC && filt.lane[0] == 7u && filt.lane[1] == 2u && eng.live == 3u, "3.10 blob 4 round trip"); }
    puts(fails ? "FAILED" : "all 9 -> 8 track tests pass");
    return (int)fails;
}
