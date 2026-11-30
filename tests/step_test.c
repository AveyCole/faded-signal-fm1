#define main faded_main
#include "../firmware/src/faded.c"
#undef main
static int32_t L_[256], R_[256];
static void run(uint32_t samples) { uint32_t i; for (i = 0; i < samples; i += 256u) fs_groove(L_, R_, 256); }
static void reset(void)
{
    uint32_t t, s;
    fs_play = 0; run(256);
    fs_groove_default(); fs_stx_clear();
    for (t = 0; t < G_NT; t++) for (s = 0; s < 4u; s++) fs_g.steps[t][s] = 0;
    fs_g.swing = 50; fs_g.pages = 1; fs_bpm = 120; fs_g.mute = 0;
    for (t = 0; t < G_NT; t++) fs_lane.spd[t] = 1;
    g_fire_n = 0; g_hs = 0; g_rt_n[0] = g_rt_n[1] = g_rt_n[2] = 0;
}
int main(void)
{
    const int32_t S = 661500 / 120;            /* a 16th at 120: 5512 samples */
    uint32_t i, n, fail = 0, d;
    printf("lane step div %u (2 = 16ths)\n", (unsigned)g_div(M_KICK));
    /* 1 ratchet 4 on step 0 */
    reset(); fs_g.steps[M_KICK][0] = 1u; fs_stx.rat[M_KICK][0] = 4;
    fs_play = 1; run(S * 16);
    printf("ratchet 4:"); for (i = 0; i < g_fire_n; i++) printf(" %u", (unsigned)g_fire_at[i]); printf("\n");
    if (g_fire_n < 4u || g_fire_at[1] - g_fire_at[0] < (uint32_t)(S / 4 - 3) || g_fire_at[1] - g_fire_at[0] > (uint32_t)(S / 4 + 3)) { puts("FAIL ratchet"); fail = 1; }
    /* 2 nudge +6 on step 4, -6 on step 8 */
    reset(); fs_g.steps[M_KICK][0] = 1u << 4 | 1u << 8; fs_stx.nud[M_KICK][4] = 6; fs_stx.nud[M_KICK][8] = -6;
    fs_play = 1; run(S * 16);
    printf("nudge:"); for (i = 0; i < g_fire_n; i++) printf(" %u", (unsigned)g_fire_at[i]); printf("  (grid: %d, %d)\n", 4 * S, 8 * S);
    if (g_fire_n < 2u || (int32_t)g_fire_at[0] - 4 * S < S / 4 - 4 || (int32_t)g_fire_at[0] - 4 * S > S / 4 + 4 ||
        8 * S - (int32_t)g_fire_at[1] < S / 4 - 4 || 8 * S - (int32_t)g_fire_at[1] > S / 4 + 4) { puts("FAIL nudge"); fail = 1; }
    /* 3 chance 1:2 on step 0: plays on loops 0, 2, 4 of 6 */
    reset(); fs_g.steps[M_KICK][0] = 1u; fs_stx.cha[M_KICK][0] = 100;   /* 1:2 */
    fs_play = 1; run(S * 16 * 6 - 100);
    printf("1:2 over 6 loops: %u hits\n", (unsigned)g_fire_n);
    if (g_fire_n != 3u) { puts("FAIL 1:2"); fail = 1; }
    /* 4 chance 50 % on all 16 steps over 8 loops: about half */
    reset(); fs_g.steps[M_KICK][0] = 0xFFFFu; for (i = 0; i < 16u; i++) fs_stx.cha[M_KICK][i] = 50;
    fs_play = 1; run(S * 16 * 8 - 100); n = g_fire_n;
    printf("50%% over 128 steps: %u hits\n", (unsigned)n);
    if (n < 40u || n > 88u) { puts("FAIL 50%"); fail = 1; }
    /* 5 velocity: the kick's level at 32 vs full */
    reset(); fs_g.steps[M_KICK][0] = 1u; fs_play = 1; run(256); d = (uint32_t)(g_dv[M_KICK].gl);
    reset(); fs_g.steps[M_KICK][0] = 1u; fs_stx.vel[M_KICK][0] = 32; fs_play = 1; run(256);
    printf("velocity 32: level %d of %u\n", (int)g_dv[M_KICK].gl, (unsigned)d);
    if (!(g_dv[M_KICK].gl * 10 < (int32_t)d && g_dv[M_KICK].gl > 0)) { puts("FAIL velocity"); fail = 1; }
    /* 6 clock: 4 quarters -> 96 F8, one FA, one FC */
    reset(); fs_play = 1; run(S * 16 - 300); fs_play = 0; run(256);
    printf("clock: F8 %u FA %u FC %u\n", (unsigned)g_rt_n[0], (unsigned)g_rt_n[1], (unsigned)g_rt_n[2]);
    if (g_rt_n[0] != 96u || g_rt_n[1] != 1u || g_rt_n[2] != 1u) { puts("FAIL clock"); fail = 1; }
    /* 7 chance 2:3 on step 0 over 9 loops: loops 1, 4, 7 */
    { uint32_t a, b, c; for (c = 100u; c < G_NCHA; c++) { g_cha_ab(c, &a, &b); if (a == 2u && b == 3u) break; }
      reset(); fs_g.steps[M_KICK][0] = 1u; fs_stx.cha[M_KICK][0] = (uint8_t)c; fs_play = 1; run(S * 16 * 9 - 300);
      printf("2:3 over 9 loops: %u hits at", (unsigned)g_fire_n); for (i = 0; i < g_fire_n; i++) printf(" %u", (unsigned)(g_fire_at[i] / (uint32_t)(S * 16))); printf("\n");
      if (g_fire_n != 3u || g_fire_at[0] / (uint32_t)(S * 16) != 1u) { puts("FAIL 2:3"); fail = 1; }
      g_cha_ab(G_NCHA - 1u, &a, &b); printf("last condition %u:%u\n", (unsigned)a, (unsigned)b); if (a != 8u || b != 8u) { puts("FAIL table"); fail = 1; } }
    /* 8 the lane's 1:2 on steps 0 and 8; step 8 its own 100 %-off? no: its own 4:4 -> over 4 loops step 0 twice, step 8 once */
    { uint32_t a, b, c, c44 = 0, c12 = 0, n0 = 0, n8 = 0;
      for (c = 100u; c < G_NCHA; c++) { g_cha_ab(c, &a, &b); if (a == 1u && b == 2u) c12 = c; if (a == 4u && b == 4u) c44 = c; }
      reset(); fs_g.steps[M_KICK][0] = 1u | 1u << 8; fs_stx.lcha[M_KICK] = (uint8_t)c12; fs_stx.cha[M_KICK][8] = (uint8_t)c44;
      fs_play = 1; run(S * 16 * 4 - 300);
      for (i = 0; i < g_fire_n; i++) { if ((g_fire_at[i] % (uint32_t)(S * 16)) < (uint32_t)S) n0++; else n8++; }
      printf("lane 1:2, step 8 own 4:4, 4 loops: step 0 %u, step 8 %u\n", (unsigned)n0, (unsigned)n8);
      if (n0 != 2u || n8 != 1u) { puts("FAIL lane chance"); fail = 1; } }
    puts(fail ? "FAILED" : "all step tests pass");
    return (int)fail;
}
