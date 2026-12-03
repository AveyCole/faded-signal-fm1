/* SPDX-License-Identifier: GPL-3.0-only */
/* (3.9) FILTER: each type does what its name says. A held C3 saw through each, the cutoff at the middle: its level
 * below the cutoff (the fundamental, 131 Hz) and well above it (5 kHz, the saw's harmonics there), measured by
 * Goertzel (a band of harmonics: the two oscillators drift, one harmonic alone beats), against the saw unfiltered; then the ladder at full resonance stays bounded and sings, and LP 12 is what the sound played before.
 *   cc -O1 -DDINGHY_HOST -Ifirmware/hal -Ifirmware/src -Ifirmware/gen -lm -o build/host/filter_test tests/filter_test.c */
#define main faded_main
#include "../firmware/src/faded.c"
#undef main
#include <math.h>
static int32_t ob[512];
static float pcm[44100];
static uint32_t fails;
#define CHECK(c, m) do { if (!(c)) { printf("FAIL %s\n", m); fails++; } } while (0)
static double goertzel(const float *x, uint32_t n, double hz)   /* the level at hz (any harmonic near it: the band's max) */
{
    double best = 0, f;
    for (f = hz * 0.97; f <= hz * 1.03; f += hz * 0.004) {
        double w = 2 * M_PI * f / 44100.0, c = 2 * cos(w), s1 = 0, s2 = 0, p;
        uint32_t i;
        for (i = 0; i < n; i++) { double s0 = x[i] + c * s1 - s2; s2 = s1; s1 = s0; }
        p = sqrt(s1 * s1 + s2 * s2 - c * s1 * s2) / n;
        if (p > best) best = p;
    }
    return best;
}
static double band(uint32_t k0, uint32_t k1)   /* the power over harmonics k0..k1 of C3 (two oscillators drift: a band, not one) */
{
    double e = 0, v;
    uint32_t k;
    for (k = k0; k <= k1; k++) { v = goertzel(pcm, 22050, 130.81 * k); e += v * v; }
    return sqrt(e);
}
static double peak;
static void render(uint32_t ft, uint32_t cutoff, uint32_t reso)
{
    uint32_t i, k, n = 0;
    for (i = 0; i < FS_NV; i++) fs_v[i].active = 0;
    fs_p[P_WAVE] = 0; fs_p[P_DETUNE] = 0; fs_p[P_SUB] = 0; fs_p[P_CUTOFF] = (uint8_t)cutoff; fs_p[P_RESO] = (uint8_t)reso;
    fs_p[P_ENVAMT] = 0; fs_p[P_ATTACK] = 0; fs_p[P_SUS] = 127; fs_p[P_RELEASE] = 10; fs_p[P_WOBBLE] = 0; fs_p[P_AGE] = 0;
    fs_p[P_SPACE] = 0; fs_p[P_CHORUS] = 0;
    fs_eng = 0; fs_ftype[0] = (uint8_t)ft;
    fs_on(1, 48);
    peak = 0;
    fs_audio(ob, 256);                          /* (the note in, the sounds' banks worked out) */
    for (i = 0; i < 44100u * 2u / 256u; i++) {  /* then the voices alone: the filter, not the FX after it */
        static int32_t sl[256], sr[256], ds[256], rs[256];
        for (k = 0; k < 256u; k++) sl[k] = sr[k] = ds[k] = rs[k] = 0;
        fs_vn = 256;
        fs_voices(0, FS_NV, sl, sr, ds, rs);
        if (i >= 44100u / 256u) for (k = 0; k < 256u && n < 44100u; k++) { pcm[n++] = (float)sl[k]; if (fabs(sl[k]) > peak) peak = fabs(sl[k]); }
    }
    fs_off(1);
    for (i = 0; i < 100u; i++) fs_audio(ob, 256);
}
static void dump(const char *fn) { FILE *f = fopen(fn, "wb"); fwrite(pcm, 4, 44100, f); fclose(f); }
int main(void)
{
    if (getenv("DUMP")) { uint32_t t2; char fn[64]; for (t2 = 0; t2 < FS_NFT; t2++) { render(t2, 64, (uint32_t)atoi(getenv("DUMP"))); sprintf(fn, "build/host/f%u.raw", (unsigned)t2); dump(fn); } return 0; }
    double lo[FS_NFT], hi[FS_NFT], mid[FS_NFT], hm[FS_NFT], rlo, rmid, rhi, rhm;
    uint32_t t;
    fs_bpm = 100; fs_groove_default(); fs_play = 0;
    render(0, 127, 0);                          /* the saw as it is: LP 12 wide open, no resonance */
    rlo = band(1, 2); rmid = band(4, 5); rhi = band(16, 30); rhm = band(8, 12);
    printf("C3 saw, cutoff 64 (~600 Hz), reso 40: dB against the open saw at 131-262 Hz, 523-654 Hz, 1-1.6 kHz, 2.1-3.9 kHz\n");
    for (t = 0; t < FS_NFT; t++) {
        render(t, 64, 40);
        lo[t] = band(1, 2); mid[t] = band(4, 5); hi[t] = band(16, 30); hm[t] = band(8, 12);
        printf("  %-8s %6.1f %6.1f %6.1f %6.1f   peak %6.0f\n", FS_FT_NAME[t], 20 * log10(lo[t] / rlo), 20 * log10(mid[t] / rmid),
               20 * log10(hm[t] / rhm), 20 * log10(hi[t] / rhi), peak);
    }
    CHECK(lo[0] > rlo / 2 && hi[0] < rhi / 30, "LP 12: the lows through, the highs well down");
    CHECK(lo[1] < rlo / 3 && hi[1] > rhi / 2, "HP 12: the lows down, the highs through");
    CHECK(lo[2] < lo[0] && hi[2] < hi[1] / 10 && mid[2] > rmid / 3, "BP 12: the band at the cutoff through, less low than LP 12, far less high than HP 12");
    CHECK(mid[3] < rmid / 6 && lo[3] > rlo / 2 && hi[3] > rhi / 4, "NOTCH: a hole at the cutoff, the rest through (the drift: +-6 dB)");
    CHECK(hm[4] > hm[5] * 1.5 && hm[5] > hm[6] * 1.5 && hm[6] > hm[7] * 1.5 && lo[7] > rlo / 3, "LADDER 6 / 12 / 18 / 24: each steeper, the lows through");
    CHECK(lo[7] > lo[0] / 3 && lo[7] < lo[0] * 3, "LADDER 24's level near LP 12's (switching types does not jump)");
    render(7, 64, 127);
    printf("LADR 24 at full resonance: peak %.0f, around the cutoff %.1f dB\n", peak, 20 * log10(band(3, 6) / lo[0]));
    CHECK(peak < 32768 * 4 && peak > 100, "full resonance: bounded");
    CHECK(band(3, 6) > band(1, 2) * 2, "and it sings: around the cutoff over the lows");
    render(7, 127, 127);
    CHECK(peak < 32768 * 4, "the cutoff at the top, full resonance: bounded");
    render(4, 0, 127);
    CHECK(peak < 32768 * 4, "the cutoff at the bottom, full resonance: bounded");
    puts(fails ? "FAILED" : "filter_test: ok");
    return (int)fails;
}
