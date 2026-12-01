/* SPDX-License-Identifier: GPL-3.0-only */
/* (3.1) the USB audio input's resampler (uac_asrc_core.h): its response at 48 and 44.1 kHz, a sine's purity
 * through it, and its loop holding a ring's fill when the render's clock is off by 0.4 % or so, with no
 * packet-sized steps: every host packet the size its rate says. Prints figures; fails on the limits. */
#include <stdint.h>
#include <stdio.h>
#include <math.h>
#include "../firmware/src/uac_asrc_core.h"
static uint32_t fails;
#define CHECK(c, m) do { if (!(c)) { printf("FAIL %s\n", m); fails++; } } while (0)
static uint32_t ob[300000];
/* a sine at hz, amp (Q15), n render frames at fs_render -> the outputs; returns their count */
static uint32_t run(double hz, double amp, uint32_t n, double fs_render)
{
    uint32_t i, k = 0;
    for (i = 0; i < n; i++) {
        int16_t v = (int16_t)lrint(amp * sin(2 * M_PI * hz * i / fs_render));
        k += as_push(v, v, ob + k);
        if (k > 290000u) break;
    }
    return k;
}
/* the level and the residual of a sine fitted at hz in outputs [a, b) at fs */
static void fit(uint32_t a, uint32_t b, double hz, double fs, double *lvl, double *res)
{
    double sc = 0, ss = 0, cc = 0, sx = 0, cx = 0, e = 0, A, B;
    uint32_t i;
    for (i = a; i < b; i++) {
        double x = (int16_t)(ob[i] & 0xFFFFu), s = sin(2 * M_PI * hz * i / fs), c = cos(2 * M_PI * hz * i / fs);
        ss += s * s; cc += c * c; sc += s * c; sx += s * x; cx += c * x;
    }
    A = (sx * cc - cx * sc) / (ss * cc - sc * sc); B = (cx * ss - sx * sc) / (ss * cc - sc * sc);
    for (i = a; i < b; i++) {
        double x = (int16_t)(ob[i] & 0xFFFFu), y = A * sin(2 * M_PI * hz * i / fs) + B * cos(2 * M_PI * hz * i / fs);
        e += (x - y) * (x - y);
    }
    *lvl = sqrt(A * A + B * B); *res = sqrt(e / (b - a));
}
int main(void)
{
    static const double F[] = {1000, 5000, 10000, 15000, 17000, 18000, 19000, 20000};
    const double FSR = 44117.6;
    uint32_t i, rate;
    for (rate = 44100; rate <= 48000; rate += 3900) {
        printf("--- %u Hz out\n", rate);
        for (i = 0; i < sizeof F / sizeof F[0]; i++) {
            double lvl, res, db;
            uint32_t n;
            as_reset(rate);
            n = run(F[i], 16000, 20000, FSR);
            fit(200, n - 50, F[i] * FSR / FSR, (double)rate * (AS_FS_RENDER / 10.0) / FSR * FSR / (AS_FS_RENDER / 10.0), &lvl, &res);
            db = 20 * log10(lvl / 16000);
            printf("%6.0f Hz: %+6.2f dB, residual %6.1f dB below\n", F[i], db, 20 * log10(res / (lvl / sqrt(2)) + 1e-9));
            if (F[i] <= 19000) CHECK(db > -0.5 && db < 0.3, "flat to 19 kHz");
            if (F[i] <= 10000) CHECK(20 * log10(res / (lvl / sqrt(2))) < -70, "clean to 10 kHz");
        }
    }
    /* the loop: the render's clock 0.4 % off its nominal; the ring drained at the host's rate, 48 a ms; the fill
     * held near its target with no step bigger than the loop's own smooth trim */
    {
        double fs_true = 44117.6 * 1.004, t = 0;
        uint32_t ring = 113, target = 113, worst = 0, k, ms, settle_ok = 1;
        int16_t ph = 0;
        as_reset(48000);
        for (ms = 0; ms < 20000; ms++) {       /* 20 s: 1 ms at a time; a render every 128 frames of the true clock */
            t += fs_true / 1000.0;
            while (t >= 128.0) {
                uint32_t j;
                t -= 128.0;
                as_steer(ring, target);
                for (j = 0; j < 128u; j++) { uint32_t o[3]; ring += as_push(ph, ph, o); ph += 7; }
            }
            ring = ring >= 48u ? ring - 48u : 0u;     /* the host takes 48 frames, always */
            k = ring > target ? ring - target : target - ring;
            if (ms > 5000u && k > worst) worst = k;
            if (ms > 5000u && (ring < 40u || ring > 400u)) settle_ok = 0;
        }
        printf("clock +0.4 %%: after 5 s the fill stays within %u frames of its target\n", (unsigned)worst);
        CHECK(settle_ok, "the loop holds the fill (no underrun, no runaway)");
    }
    /* the input stage: -1 dB, and a soft knee instead of a hard clip */
    CHECK(as_in(16384) == (16384 * 29205) >> 15 && as_in(60000) < 32767 && as_in(60000) > 30000 && as_in(-60000) == -as_in(60000), "the soft knee");
    puts(fails ? "FAILED" : "all resampler tests pass");
    return (int)fails;
}

