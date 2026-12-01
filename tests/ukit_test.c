#define main faded_main
#include "../firmware/src/faded.c"
#undef main
#include <math.h>
static int32_t L_[256], R_[256];
static uint32_t crc(const uint8_t *p, uint32_t n) { uint32_t c = 0xFFFFFFFFu, k; while (n--) { c ^= *p++; for (k = 0; k < 8u; k++) c = c & 1u ? (c >> 1) ^ 0xEDB88320u : c >> 1; } return ~c; }
int main(void)
{
    uk_hdr_t h; int16_t *d = (int16_t *)(void *)(host_ukit + UK_HDR); uint32_t i, t, fails = 0, n = 0, len[4] = {4410, 2205, 1102, 3000}, off = 0;
    int32_t pk = 0, tail = 0;
    memset(&h, 0, sizeof h); h.magic = UK_MAGIC; h.ver = 1; h.rate = 22050; memcpy(h.name, "MY KIT", 6);
    for (t = 0; t < 4u; t++) { h.s[t].off = off; h.s[t].len = len[t]; for (i = 0; i < len[t]; i++) d[off / 2u + i] = (int16_t)(20000.0 * sin(i * 0.2 * (t + 1))); off += len[t] * 2u; }
    h.data_len = off; h.crc = crc(host_ukit + UK_HDR, off); memcpy(host_ukit, &h, sizeof h);
    g_uk_check(); printf("kit ok %u name %s\n", g_uk_ok, g_uk_name); if (!g_uk_ok || strcmp(g_uk_name, "MY KIT")) fails++;
    printf("kit step from 13: %u, from 14 back: %u\n", (unsigned)g_kit_step(13, 1), (unsigned)g_kit_step(14, -1)); if (g_kit_step(13, 1) != G_KIT_USER) fails++;
    host_ukit[UK_HDR + 5] ^= 1; g_uk_check(); printf("corrupt -> ok %u, step from 13: %u\n", g_uk_ok, (unsigned)g_kit_step(13, 1)); if (g_uk_ok || g_kit_step(13, 1) != 0u) fails++;
    host_ukit[UK_HDR + 5] ^= 1; g_uk_check();
    fs_groove_default(); fs_groove_kit(G_KIT_USER); fs_play = 0; g_xvel = ONE;
    g_trigger_drum(M_KICK, 0);                         /* 4410 samples at 22050: 0.2 s, 8820 at 44100 */
    for (i = 0; i < 40u; i++) { uint32_t j; g_dv[M_KICK].on ? (void)0 : (void)0;
        for (j = 0; j < 256u; j++) { if (g_dv[M_KICK].on) { int32_t s = g_tick(&g_dv[M_KICK]); if (s < 0) s = -s; if (s > pk) pk = s; n++; } } }
    printf("kick sample: %u output samples (want ~8820), peak %d\n", (unsigned)n, (int)pk);
    if (n < 8700u || n > 8830u || pk < 20000) fails++;
    fs_g.prm[M_KICK][G_PITCH] = 64 + 32; g_trigger_drum(M_KICK, 0); n = 0;   /* +1 octave: half as long */
    while (g_dv[M_KICK].on && n < 20000u) { g_tick(&g_dv[M_KICK]); n++; }
    printf("an octave up: %u (want ~4410)\n", (unsigned)n); if (n < 4350u || n > 4420u) fails++;
    fs_g.prm[M_KICK][G_PITCH] = 64; fs_g.prm[M_KICK][G_DECAY] = 20; g_trigger_drum(M_KICK, 0); n = 0;
    while (g_dv[M_KICK].on && n < 20000u) { g_tick(&g_dv[M_KICK]); n++; }
    printf("DECAY 20: ends after %u\n", (unsigned)n); if (n >= 8800u) fails++;
    /* (v2.9) a v1 kit (four): DR5 / DR6 have nothing; a v2 kit (six): DR6 plays its sample */
    if (g_uk.s[4].len || g_uk.s[5].len) { puts("FAIL v1 kit: samples 5 6"); fails++; }
    g_trigger_drum(M_DR6, 0); if (g_dv[M_DR6].on && g_dv[M_DR6].type == G_DV_SMP) { puts("FAIL v1 kit: DR6 a sample"); fails++; }
    memset(&h, 0, sizeof h); h.magic = UK_MAGIC; h.ver = 2; h.rate = 22050; memcpy(h.name, "SIX", 3); off = 0;
    for (t = 0; t < G_ND; t++) { h.s[t].off = off; h.s[t].len = 1000u + t * 100u; for (i = 0; i < h.s[t].len; i++) d[off / 2u + i] = (int16_t)(15000.0 * sin(i * 0.1 * (t + 1))); off += h.s[t].len * 2u; }
    h.data_len = off; h.crc = crc(host_ukit + UK_HDR, off); memcpy(host_ukit, &h, sizeof h);
    g_uk_check(); fs_groove_kit(G_KIT_USER);
    g_trigger_drum(M_DR6, 0); n = 0;
    while (g_dv[M_DR6].on && n < 20000u) { g_tick(&g_dv[M_DR6]); n++; }
    printf("v2 kit ok %u, DR6 sample: %u output samples (want ~3000)\n", g_uk_ok, (unsigned)n);
    if (!g_uk_ok || n < 2900u || n > 3010u) fails++;
    /* the kits' own DR5 (a clap) and DR6 (a tom) sound */
    fs_groove_kit(0);
    for (t = M_DR5; t <= M_DR6; t++) {
        pk = 0; n = 0; g_trigger_drum(t, 0);
        while (g_dv[t].on && n < 88200u) { int32_t s = g_tick(&g_dv[t]); if (s < 0) s = -s; if (s > pk) pk = s; n++; }
        printf("%s: %u samples, peak %d\n", t == M_DR5 ? "clap" : "tom", (unsigned)n, (int)pk);
        if (pk < 4000 || n < 500u || n >= 88200u) fails++;
    }
    (void)tail; (void)L_; (void)R_;
    puts(fails ? "FAILED" : "all kit tests pass");
    return (int)fails;
}
