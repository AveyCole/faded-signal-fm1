/* SPDX-License-Identifier: GPL-3.0-only */
/* (Faded Signal 3.1) the USB audio input's resampler: the render's frames (its own clock, ~44,117.6 Hz) to the
 * host's 44.1 or 48 kHz, at a ratio that follows the ring's fill, so every packet is the size its rate says and
 * the host never sees a frame more or less (3.0 and before: +-1 frame packets ~18 times a second, which some
 * hosts heard as a waver). A 32-tap windowed sinc (uac_asrc.h), interpolated between 128 fractional positions:
 * flat to ~19 kHz.
 *
 *   as_reset(rate)          a stream (re)starts at rate (44100 or 48000)
 *   as_steer(fill, target)  each render: the ring's fill against its target nudges the ratio (a PI loop)
 *   as_in(v)                a render's sample (Q15, any level) -> 16 bits: -1 dB, a soft knee from -2.5 dBFS
 *   as_push(l, r, out)      one render frame in; 0..2 output frames (L | R << 16) to out; returns how many */
#pragma once
#include "uac_asrc.h"

#define AS_H 32u                                  /* history, frames (a power of two >= ASRC_NT), twice over */
#define AS_ONE ((uint64_t)1 << 32)
#define AS_FS_RENDER 441176u                      /* the render's rate, 0.1 Hz (the I2S clock: ~44,117.6 Hz) */
static struct {
    int16_t l[2u * AS_H], r[2u * AS_H];
    uint32_t h;                                   /* frames in */
    uint64_t fr;                                  /* the next output's place past the window's anchor, Q32 frames */
    int64_t base, step_i, lim;                    /* render frames an output frame, Q32: nominal, with the loop's I; I's room */
    uint64_t step;                                /* ... and with its P: what as_push steps by */
    int32_t ef;                                   /* the fill's error, filtered, Q8 frames */
} as;

static void as_reset(uint32_t rate)
{
    uint32_t i;
    for (i = 0; i < 2u * AS_H; i++) as.l[i] = as.r[i] = 0;
    as.h = 0; as.fr = 0; as.ef = 0;
    /* 441176 / 441000 and / 480000, x 2^32 (the device has no 64-bit division); I's room: 0.5 % */
    as.base = rate == 48000u ? 3947576024ll : 4296681387ll;
    as.lim = rate == 48000u ? 19737880ll : 21483406ll;
    as.step_i = as.base;
    as.step = (uint64_t)as.base;
}

/* the loop: P 4e-5, I 1.2e-7 a render (~344 a second) per frame of error; the ratio stays within 0.5 % of nominal.
 * A 10-frame error moves the pitch by 0.0004 (0.7 cent), settling in about a second, so the steering is inaudible */
#define AS_KP 671                                 /* Q32 per Q8 frame: 4e-5 x 2^32 / 256 */
#define AS_KI 2                                   /* ~1.2e-7 x 2^32 / 256 */
static void as_steer(uint32_t fill, uint32_t target)
{
    int32_t err = ((int32_t)fill - (int32_t)target) * 256;
    const int64_t lim = as.lim;
    as.ef += (err - as.ef) / 16;
    as.step_i += (int64_t)as.ef * AS_KI;
    if (as.step_i > as.base + lim) as.step_i = as.base + lim;
    if (as.step_i < as.base - lim) as.step_i = as.base - lim;
    as.step = (uint64_t)(as.step_i + (int64_t)as.ef * AS_KP);
}

static inline int16_t as_in(int32_t v)             /* -1 dB, then a soft knee: 24576 + e * 8191 / (e + 8191) */
{
    int32_t a;
    v = v > 65535 ? 65535 : v < -65535 ? -65535 : v;   /* (32-bit sums only) */
    v = (v * 29205) >> 15;
    a = v < 0 ? -v : v;
    if (a > 24576) { int32_t e = a - 24576; a = 24576 + e * 8191 / (e + 8191); v = v < 0 ? -a : a; }
    return (int16_t)v;
}

static inline uint32_t as_push(int16_t l, int16_t r, uint32_t *out)
{
    uint32_t s = as.h & (AS_H - 1u), n = 0;
    as.l[s] = as.l[s + AS_H] = l;
    as.r[s] = as.r[s + AS_H] = r;
    as.h++;
    s = (as.h - ASRC_NT) & (AS_H - 1u);           /* the window: oldest .. newest */
    while (as.fr < AS_ONE) {
        const uint32_t f = (uint32_t)as.fr, p = f >> 25, fq = (f >> 10) & 0x7FFFu;   /* row, and Q15 between rows */
        const int16_t *c0 = ASRC_TAB[p], *c1 = ASRC_TAB[p + 1u], *xl = &as.l[s], *xr = &as.r[s];
        int32_t al = 1 << 14, ar = 1 << 14, k, yl, yr;
        for (k = 0; k < (int32_t)ASRC_NT; k++) {
            int32_t c = c0[k] + (((c1[k] - c0[k]) * (int32_t)fq) >> 15);
            al += c * xl[k];
            ar += c * xr[k];
        }
        yl = al >> 15; yr = ar >> 15;
        yl = yl > 32767 ? 32767 : yl < -32768 ? -32768 : yl;
        yr = yr > 32767 ? 32767 : yr < -32768 ? -32768 : yr;
        out[n++] = (uint32_t)(uint16_t)yl | (uint32_t)(uint16_t)yr << 16;
        as.fr += as.step;
    }
    as.fr -= AS_ONE;
    return n;
}

