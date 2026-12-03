/* SPDX-License-Identifier: GPL-3.0-only */
/* The groove's MIDI out (channels, notes, velocity, note-offs, stop), blob 3's two layouts, THRU */
#define main faded_main
#include "../firmware/src/faded.c"
#undef main
static int32_t L_[256], R_[256];
static void run(uint32_t samples) { uint32_t i; for (i = 0; i < samples; i += 256u) fs_groove(L_, R_, 256); }
static uint32_t fails;
#define CHECK(c, m) do { if (!(c)) { printf("FAIL %s\n", m); fails++; } } while (0)
static void blank(void)
{
    uint32_t t, s;
    fs_play = 0; run(256);
    fs_groove_default(); fs_stx_clear(); memset(fs_lk, 0, sizeof fs_lk);
    for (t = 0; t < G_NT; t++) for (s = 0; s < 4u; s++) fs_g.steps[t][s] = 0;
    fs_g.swing = 50; fs_g.pages = 1; fs_g.mute = 0;
    for (t = 0; t < G_NT; t++) { fs_lane.spd[t] = 1; fs_midi.ch[t] = 0; }
    g_mout_n = 0;
}
int main(void)
{
    const uint32_t S = 661500u / 120u;
    uint32_t i, ons = 0, offs = 0, k;
    fs_bpm = 120; fs_play = 0; run(256);
    /* nothing set: nothing out */
    blank(); fs_g.steps[M_KICK][0] = 0xFFFFu; fs_play = 1; run(S * 4); fs_play = 0; run(256);
    CHECK(g_mout_n == 0u, "channels OFF: nothing out");
    /* the kick on 10 (note 36), the HEX on 2: on, then off at its length; a VELO 50 step */
    blank(); fs_midi.ch[M_KICK] = 10; fs_midi.ch[M_SYN] = 2;
    fs_g.steps[M_KICK][0] = 1u; fs_g.steps[M_SYN][0] = 1u << 4; fs_g.note[M_SYN - M_SYN][4] = 60; fs_g.len[0][4] = 2;
    fs_stx.vel[M_KICK][0] = 50;
    fs_play = 1; run(S * 8);
    printf("out:"); for (i = 0; i < g_mout_n && i < 64u; i++) printf(" %02X/%u/%u", g_mout[i][0], g_mout[i][1], g_mout[i][2]); printf("\n");
    CHECK(g_mout_n >= 4u, "four messages");
    CHECK(g_mout[0][0] == 0x99u && g_mout[0][1] == 36u && g_mout[0][2] == 50u, "kick on: ch 10, note 36, velocity 50");
    CHECK(g_mout[1][0] == 0x89u && g_mout[1][1] == 36u, "kick off");
    CHECK(g_mout[2][0] == 0x91u && g_mout[2][1] == 60u && g_mout[2][2] == 100u, "HEX on: ch 2, note 60, velocity 100");
    CHECK(g_mout[3][0] == 0x81u && g_mout[3][1] == 60u, "HEX off");
    /* stop: whatever is held ends */
    blank(); fs_midi.ch[M_SYN] = 3; fs_g.steps[M_SYN][0] = 1u; fs_g.note[0][0] = 64; fs_g.len[0][0] = 16;
    fs_play = 1; run(S); fs_play = 0; run(256);
    for (i = 0; i < g_mout_n; i++) { if ((g_mout[i][0] & 0xF0u) == 0x90u) ons++; if ((g_mout[i][0] & 0xF0u) == 0x80u) offs++; }
    printf("stop mid-note: %u on, %u off\n", ons, offs);
    CHECK(ons == 1u && offs == 1u && g_moff_n == 0u, "stop ends the held note");
    /* blob 3: v2.6's lanes alone (7 tracks) still load, widened (MIDI as default); v2.7's lanes + MIDI widened; (v2.9) the
     * nine-track layout round-trips */
    { fs_lane_v3_t l7; fs_midi_v3_t m7; static uint8_t b7[sizeof l7 + sizeof m7]; uint32_t t;
      memset(&l7, 0, sizeof l7); l7.magic = FS_LANE_MAGIC; for (t = 0; t < G_NT7; t++) l7.spd[t] = 1; l7.spd[5] = 3; l7.spd[4] = 2; l7.spd[6] = 4;
      blob_save(3, &l7, sizeof l7);
      memset(&fs_lane, 0, sizeof fs_lane); fs_midi.ch[2] = 0; set_load();
      CHECK(fs_lane.magic == FS_LANE8_MAGIC && fs_lane.spd[M_CHORD] == 3u && fs_lane.spd[M_SYN] == 2u && fs_lane.spd[M_DR5] == 1u && fs_midi.note[0] == 36u && fs_midi.note[M_DR6] == 45u, "v2.6 blob 3");
      memset(&m7, 0, sizeof m7); m7.magic = FS_MIDI_MAGIC; m7.och = 5; m7.thru = 1; m7.ch[2] = 7; m7.ch[5] = 9; m7.note[3] = 50;
      memcpy(b7, &l7, sizeof l7); memcpy(b7 + sizeof l7, &m7, sizeof m7); blob_save(3, b7, sizeof b7);
      memset(&fs_midi, 0, sizeof fs_midi); memset(&fs_lane, 0, sizeof fs_lane); set_load();
      CHECK(fs_midi.ch[2] == 7u && fs_midi.ch[M_CHORD] == 9u && fs_midi.ch[M_DR5] == 0u && fs_midi.note[3] == 50u && fs_midi.och == 5u && fs_midi.thru == 1u && fs_lane.spd[M_CHORD] == 3u, "v2.7 blob 3, widened");
      fs_midi.ch[M_DR6] = 11; fs_lane.spd[M_DR5] = 4;
      { static uint8_t b3[sizeof fs_lane + sizeof fs_midi + sizeof fs_mod]; mod_default(); memcpy(b3, &fs_lane, sizeof fs_lane); memcpy(b3 + sizeof fs_lane, &fs_midi, sizeof fs_midi); memcpy(b3 + sizeof fs_lane + sizeof fs_midi, &fs_mod, sizeof fs_mod); blob_save(3, b3, sizeof b3); }
      memset(&fs_midi, 0, sizeof fs_midi); memset(&fs_lane, 0, sizeof fs_lane); set_load();
      CHECK(fs_midi.ch[M_DR6] == 11u && fs_lane.spd[M_DR5] == 4u && fs_midi.ch[M_CHORD] == 9u, "v2.9 blob 3 round trip"); }
    /* the keys' OUT channel */
    midi_ch = 3; midi_och = 0; k = midi_out_ch(); CHECK(k == 2u, "OUT as IN");
    midi_och = 12; k = midi_out_ch(); CHECK(k == 11u, "OUT on its own");
    /* THRU (the host prints what midi_send sends) */
    fs_midi.thru = 1; puts("thru on, from TRS (should print one line):"); fs_midi_thru(2, 0x92, 61, 99);
    puts("from USB (nothing):"); fs_midi_thru(1, 0x92, 61, 99);
    fs_midi.thru = 0; puts("thru off (nothing):"); fs_midi_thru(2, 0x92, 61, 99);
    puts(fails ? "FAILED" : "all MIDI tests pass");
    return (int)fails;
}
