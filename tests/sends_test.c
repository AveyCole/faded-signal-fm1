/* SPDX-License-Identifier: GPL-3.0-only */
/* (3.2) per-track sends: a lane's delay / reverb send puts its signal into the
 * effect buses, scaled by the send; 0 sends nothing. The keys use SPACE.
 * The MIXER's pages (LEVEL / DELAY / REVERB) read and write the sends.
 * Each measurement re-triggers the note, so the voice's level is the same. */
#define main faded_main
#include "../firmware/src/faded.c"
#undef main
#include <stdio.h>
static int32_t out_[512];
static void run(uint32_t blocks) { uint32_t i; for (i = 0; i < blocks; i++) { uint32_t k; for (k = 0; k < 512u; k++) out_[k] = 0; fs_audio(out_, 256); } }
static uint32_t fails;
#define CHECK(c, m) do { if (!(c)) { printf("FAIL %s\n", m); fails++; } } while (0)
static int64_t bus_energy(int32_t *b) { int64_t e = 0; uint32_t i; for (i = 0; i < 256u; i++) { int32_t v = b[i]; e += v < 0 ? -(int64_t)v : (int64_t)v; } return e; }
static int64_t hex_delay(uint8_t send)
{
    fs_g.send_d[M_HEX] = send; fs_g.send_r[M_HEX] = 0;
    fs_seq_note(G_HEX_ID, 60, 65536, 100000, 0, 0, ONE, ONE, 1);
    run(4);
    return bus_energy(fs_dsend[0]) + bus_energy(fs_dsend[1]);
}
static int64_t hex_reverb(uint8_t send)
{
    fs_g.send_r[M_HEX] = send; fs_g.send_d[M_HEX] = 0;
    fs_seq_note(G_HEX_ID, 60, 65536, 100000, 0, 0, ONE, ONE, 1);
    run(4);
    return bus_energy(fs_rsend[0]) + bus_energy(fs_rsend[1]);
}
int main(void)
{
    int64_t e_full, e_half, e_none, e_drum;
    fs_play = 0; run(1);
    fs_groove_default(); fs_stx_clear();
    fs_p[P_SPACE] = 90;
    e_full = hex_delay(127);
    printf("HEX delay send 127: bus energy %lld\n", (long long)e_full);
    CHECK(e_full > 1000, "full delay send reaches the delay bus");
    e_half = hex_delay(64);
    printf("HEX delay send 64: bus energy %lld\n", (long long)e_half);
    CHECK(e_half > e_full / 4 && e_half < e_full * 3 / 4, "half delay send is about half");
    e_none = hex_delay(0);
    printf("HEX delay send 0: bus energy %lld\n", (long long)e_none);
    CHECK(e_none < e_full / 20, "no delay send reaches the delay bus");
    e_full = hex_reverb(127);
    printf("HEX reverb send 127: bus energy %lld\n", (long long)e_full);
    CHECK(e_full > 1000, "full reverb send reaches the reverb bus");
    e_none = hex_reverb(0);
    printf("HEX reverb send 0: bus energy %lld\n", (long long)e_none);
    CHECK(e_none < e_full / 20, "no reverb send reaches the reverb bus");
    /* the keys use SPACE: a key note's sends follow it */
    fs_p[P_SPACE] = 127;
    fs_note_on(300, 60, 0); run(4);
    e_full = bus_energy(fs_dsend[0]) + bus_energy(fs_dsend[1]);
    printf("keys, SPACE 127: delay bus energy %lld\n", (long long)e_full);
    CHECK(e_full > 1000, "the keys' delay send follows SPACE");
    fs_p[P_SPACE] = 0;
    fs_note_on(301, 60, 0); run(4);
    e_none = bus_energy(fs_dsend[0]) + bus_energy(fs_dsend[1]);
    printf("keys, SPACE 0: delay bus energy %lld\n", (long long)e_none);
    CHECK(e_none < e_full / 20, "the keys' delay send is off with SPACE 0");
    /* a drum's reverb send */
    fs_groove_default(); fs_stx_clear(); fs_p[P_SPACE] = 90;
    fs_g.send_r[M_KICK] = 127; fs_g.send_d[M_KICK] = 0;
    g_trigger_drum(M_KICK, 0);
    run(2); e_drum = bus_energy(fs_rsend[0]) + bus_energy(fs_rsend[1]);
    printf("kick reverb send 127: bus energy %lld\n", (long long)e_drum);
    CHECK(e_drum > 1000, "a drum's reverb send reaches the reverb bus");
    fs_g.send_r[M_KICK] = 0;
    g_trigger_drum(M_KICK, 0);
    run(2); e_none = bus_energy(fs_rsend[0]) + bus_energy(fs_rsend[1]);
    printf("kick reverb send 0: bus energy %lld\n", (long long)e_none);
    CHECK(e_none < e_drum / 20, "a drum's reverb send off sends nothing");
    /* the MIXER pages: LEVEL writes VOL, DELAY writes send_d, REVERB writes send_r */
    mix_page = 0; mix_set(M_HEX, 10);
    CHECK(fs_g.prm[M_HEX][G_VOL] != 0, "LEVEL page writes the volume");
    mix_page = 1; fs_g.send_d[M_HEX] = 50; mix_set(M_HEX, 10);
    CHECK(fs_g.send_d[M_HEX] > 50u, "DELAY page writes the delay send");
    mix_page = 2; fs_g.send_r[M_HEX] = 50; mix_set(M_HEX, 10);
    CHECK(fs_g.send_r[M_HEX] > 50u, "REVERB page writes the reverb send");
    mix_page = 1; mix_set(G_NT, 10);          /* LIV on the DELAY page: SPACE */
    CHECK(set.p[P_SPACE] != 0, "LIV on a send page writes SPACE");
    puts(fails ? "FAILED" : "all send tests pass");
    return (int)fails;
}
