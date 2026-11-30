/* SPDX-License-Identifier: GPL-3.0-only */
/* Faded Signal for FM-1: the DX engine, six operators a voice as a DX7 patch has them (fs_dx7.h, from a cart by
 * tools/dx7_to_fs.py --header): the 32 algorithms, feedback, each operator's ratio or fixed frequency, detune, output
 * level and 4-rate / 4-level envelope. Not here: keyboard scaling, velocity, the LFO and the pitch envelope. Levels:
 * 0.75 dB a step, as the DX7's (2^(-steps / 8)), its curve below 20 as the DX7 scales it; a modulator at full swings the
 * phase a cycle, as the DX7's. The patch's transpose; velocity as a medium touch (each operator's sensitivity).
 * Called from fs_audio's voice loop: fs_dx_block once a block (the envelopes, the steps), fs_dx_tick a sample. */
#pragma once
#include "fs_dx7.h"

/* the algorithms: mod[i] the operators (bit 0 = operator 1) that modulate operator i + 1, car the carriers, fbs / fbd
 * feedback from operator fbs into fbd (the same operator but in 4 and 6, the DX7's loops) */
typedef struct { uint8_t mod[6], car, fbs, fbd; } fs_dxalg_t;
static const fs_dxalg_t FS_DXALG[32] = {
    {{0x02, 0, 0x08, 0x10, 0x20, 0}, 0x05, 6, 6},          /* 1 */
    {{0x02, 0, 0x08, 0x10, 0x20, 0}, 0x05, 2, 2},          /* 2 */
    {{0x02, 0x04, 0, 0x10, 0x20, 0}, 0x09, 6, 6},          /* 3 */
    {{0x02, 0x04, 0, 0x10, 0x20, 0}, 0x09, 4, 6},          /* 4 */
    {{0x02, 0, 0x08, 0, 0x20, 0}, 0x15, 6, 6},             /* 5 */
    {{0x02, 0, 0x08, 0, 0x20, 0}, 0x15, 5, 6},             /* 6 */
    {{0x02, 0, 0x18, 0, 0x20, 0}, 0x05, 6, 6},             /* 7 */
    {{0x02, 0, 0x18, 0, 0x20, 0}, 0x05, 4, 4},             /* 8 */
    {{0x02, 0, 0x18, 0, 0x20, 0}, 0x05, 2, 2},             /* 9 */
    {{0x02, 0x04, 0, 0x30, 0, 0}, 0x09, 3, 3},             /* 10 */
    {{0x02, 0x04, 0, 0x30, 0, 0}, 0x09, 6, 6},             /* 11 */
    {{0x02, 0, 0x38, 0, 0, 0}, 0x05, 2, 2},                /* 12 */
    {{0x02, 0, 0x38, 0, 0, 0}, 0x05, 6, 6},                /* 13 */
    {{0x02, 0, 0x08, 0x30, 0, 0}, 0x05, 6, 6},             /* 14 */
    {{0x02, 0, 0x08, 0x30, 0, 0}, 0x05, 2, 2},             /* 15 */
    {{0x16, 0, 0x08, 0, 0x20, 0}, 0x01, 6, 6},             /* 16 */
    {{0x16, 0, 0x08, 0, 0x20, 0}, 0x01, 2, 2},             /* 17 */
    {{0x0E, 0, 0, 0x10, 0x20, 0}, 0x01, 3, 3},             /* 18 */
    {{0x02, 0x04, 0, 0x20, 0x20, 0}, 0x19, 6, 6},          /* 19 */
    {{0x04, 0x04, 0, 0x30, 0, 0}, 0x0B, 3, 3},             /* 20 */
    {{0x04, 0x04, 0, 0x20, 0x20, 0}, 0x1B, 3, 3},          /* 21 */
    {{0x02, 0, 0x20, 0x20, 0x20, 0}, 0x1D, 6, 6},          /* 22 */
    {{0, 0x04, 0, 0x20, 0x20, 0}, 0x1B, 6, 6},             /* 23 */
    {{0, 0, 0x20, 0x20, 0x20, 0}, 0x1F, 6, 6},             /* 24 */
    {{0, 0, 0, 0x20, 0x20, 0}, 0x1F, 6, 6},                /* 25 */
    {{0, 0x04, 0, 0x30, 0, 0}, 0x0B, 6, 6},                /* 26 */
    {{0, 0x04, 0, 0x30, 0, 0}, 0x0B, 3, 3},                /* 27 */
    {{0x02, 0, 0x08, 0x10, 0, 0}, 0x25, 5, 5},             /* 28 */
    {{0, 0, 0x08, 0, 0x20, 0}, 0x17, 6, 6},                /* 29 */
    {{0, 0, 0x08, 0x10, 0, 0}, 0x27, 5, 5},                /* 30 */
    {{0, 0, 0, 0, 0x20, 0}, 0x1F, 6, 6},                   /* 31 */
    {{0, 0, 0, 0, 0, 0}, 0x3F, 6, 6},                      /* 32 */
};
static const int32_t FS_DX_CARSCALE[7] = {0, 65536, 46341, 37837, 32768, 29309, 26755};   /* 1 / sqrt(carriers) */

typedef struct {
    uint32_t ph[6];
    int32_t lvl[6];                             /* the envelopes, Q16 level units (99 << 16 full) */
    int32_t amp[6];                             /* the levels the last block ended at, Q16 */
    uint8_t st[6];                              /* 0..2 toward L1..L3 (L3 held), 3 the release toward L4 */
    int32_t fb1, fb2;                           /* feedback: the last two outputs */
} fs_dxv_t;
static fs_dxv_t fs_dxv[FS_NV];

static void fs_dx_on(uint32_t vi, const fs_dxpatch_t *p)   /* a new note: from L4, phases at 0 */
{
    fs_dxv_t *d = &fs_dxv[vi];
    uint32_t i;
    for (i = 0; i < 6u; i++) { d->ph[i] = 0; d->st[i] = 0; d->lvl[i] = p ? (int32_t)p->op[i].l[3] << 16 : 0; d->amp[i] = 0; }
    d->fb1 = d->fb2 = 0;
}

/* the block's per-operator state, for fs_dx_tick (one voice at a time) */
static int32_t dx_amp[6], dx_damp[6], dx_fbscale, dx_carscale;
static uint32_t dx_inc[6], dx_n[6];
static uint8_t dx_src[6][4], dx_car, dx_fbs, dx_fbd;

/* a level 0..99 (Q16) -> its attenuation in DX steps (Q16): 99 - level above 20, the DX7's steeper curve below
 * (its output level table: 0 5 9 .. 46 for 0..19, then level + 28, of 127) */
static const uint8_t FS_DX_LO[21] = {0, 5, 9, 13, 17, 20, 23, 25, 27, 29, 31, 33, 35, 37, 39, 41, 42, 43, 45, 46, 48};
static int32_t fs_dx_att(int32_t l_q16)
{
    int32_t i, f;
    if (l_q16 >= (20 << 16)) return (99 << 16) - l_q16;
    if (l_q16 < 0) l_q16 = 0;
    i = l_q16 >> 16; f = l_q16 & 0xFFFF;
    return (127 << 16) - (((int32_t)FS_DX_LO[i] << 16) + (int32_t)(FS_DX_LO[i + 1] - FS_DX_LO[i]) * f);
}
static int32_t fs_dx_level(int32_t att_q16)      /* attenuation in DX steps (Q16) -> amplitude, Q16 */
{
    int32_t oct_q8;
    if (att_q16 <= 0) return 65536;
    oct_q8 = att_q16 >> 11;                      /* steps / 8 = octaves, Q8 */
    if ((oct_q8 >> 8) >= 16) return 0;
    return (int32_t)(FS_EXP2N[oct_q8 & 255] >> (oct_q8 >> 8));
}

/* once a block: the envelopes over m samples, the levels' ramps, the steps. released: the voice's key is up */
static void fs_dx_block(uint32_t vi, const fs_dxpatch_t *p, uint32_t m, uint32_t base_inc, uint32_t fm_amt, uint32_t released)
{
    fs_dxv_t *d = &fs_dxv[vi];
    const fs_dxalg_t *al = &FS_DXALG[(p->alg - 1u) & 31u];
    uint32_t i, j, ncar = 0;
    const int32_t mod_cut = (int32_t)(127u - fm_amt) << 14;   /* FM AMT down: the modulators quieter (up to 32 steps) */
    for (i = 0; i < 6u; i++) {
        const fs_dxop_t *o = &p->op[i];
        uint32_t st = d->st[i], k;
        int32_t target, step, att, a;
        if (released && st < 3u) st = d->st[i] = 3;
        target = (int32_t)o->l[st] << 16;
        step = (int32_t)(FS_DX_RATE[o->r[st] > 99u ? 99u : o->r[st]] * m);
        if (d->lvl[i] < target) { d->lvl[i] += step; if (d->lvl[i] >= target) { d->lvl[i] = target; if (st < 2u) d->st[i] = (uint8_t)(st + 1u); } }
        else if (d->lvl[i] > target) { d->lvl[i] -= step; if (d->lvl[i] <= target) { d->lvl[i] = target; if (st < 2u) d->st[i] = (uint8_t)(st + 1u); } }
        else if (st < 2u) d->st[i] = (uint8_t)(st + 1u);
        att = fs_dx_att(d->lvl[i]) + fs_dx_att((int32_t)o->ol << 16) + (int32_t)o->kvs * 106496;   /* (velocity: 1.6 steps a unit) */
        if (!(al->car >> i & 1u)) att += mod_cut;
        else ncar++;
        a = fs_dx_level(att);
        dx_amp[i] = d->amp[i];
        dx_damp[i] = (a - d->amp[i]) / (int32_t)m;
        d->amp[i] = a;
        dx_inc[i] = o->fixed ? o->inc : (uint32_t)(((((uint64_t)base_inc * p->tmul) >> 16) * o->ratio) >> 16);
        if (o->det != 7u) dx_inc[i] = (uint32_t)(((uint64_t)dx_inc[i] * pitch_q16(((int32_t)o->det - 7) * 41)) >> 16);
        for (j = 0, k = 0; j < 6u; j++) if (al->mod[i] >> j & 1u) dx_src[i][k++] = (uint8_t)j;
        dx_n[i] = k;
    }
    dx_car = al->car;
    dx_fbs = (uint8_t)(al->fbs - 1u); dx_fbd = (uint8_t)(al->fbd - 1u);
    dx_fbscale = p->fb ? (32768 >> (7u - p->fb)) : 0;   /* 7: a half (half a cycle at full, as the DX7's) */
    dx_carscale = FS_DX_CARSCALE[ncar ? ncar : 1u];
}

static int32_t fs_dx_tick(uint32_t vi)           /* a sample, Q16 */
{
    fs_dxv_t *d = &fs_dxv[vi];
    int32_t o[6], sum = 0;
    uint32_t i, k;
    for (i = 6u; i-- > 0u;) {                    /* operator 6 first: the modulators before what they modulate */
        int32_t m = 0;
        for (k = 0; k < dx_n[i]; k++) m += o[dx_src[i][k]];
        if (i == dx_fbd) m += mul16((d->fb1 + d->fb2) >> 1, dx_fbscale);
        o[i] = (FS_SINE[(d->ph[i] + ((uint32_t)m << 16)) >> 20] * (dx_amp[i] >> 1)) >> 14;   /* (a modulator at full: a cycle; a table: x 6 a voice) */
        dx_amp[i] += dx_damp[i];
        d->ph[i] += dx_inc[i];
        if (dx_car >> i & 1u) sum += o[i];
    }
    d->fb2 = d->fb1; d->fb1 = o[dx_fbs];
    return mul16(sum, dx_carscale);
}
