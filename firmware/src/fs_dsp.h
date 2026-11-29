/* SPDX-License-Identifier: GPL-3.0-only */
/* Faded Signal for FM-1: the sound. Faded Signal's synth (the 3DS app's synth.c) in integers, for a chip with no FPU:
 *
 *   voices   2 detuned saw/pulse oscillators (polyBLEP, WAVE morphs saw -> pulse, slow PWM), a triangle sub an octave
 *            down, analog slop and drift, a resonant state-variable lowpass (key tracked, its own envelope), an
 *            attack / decay / sustain / release envelope; 8 of them (the 3DS has 16)
 *   beat     the lo-fi drums under PLAY: kick, snare, hats, humanised each bar, swung
 *   master   Juno-ish chorus, ping-pong tape echo on the tempo, a small Freeverb, AGE (sample hold, crush, cassette
 *            rolloff, hiss, crackle), tape wow and flutter (WOBBLE), the soft clip
 *
 * The same constants as the 3DS app, rescaled from its 32 kHz to 44.1 kHz. Signals are Q16 (65536 = 1.0) in int32,
 * products in int64 (multiplies only: no 64-bit division on this chip). Coefficients once per FS_CTL frames.
 * Runs in the audio ISR (fs_audio): no flash, no screen. The main loop talks to it through fs_on / fs_off (a ring)
 * and the fs_p parameters (one writer each side). */
#pragma once
#include "fs_tables.h"

#define FS_NV 8u                                /* voices */
#define FS_CTL 16u                              /* frames per coefficient update */
#define ONE 65536                               /* Q16 */

/* the sound's parameters, 0..127 each (the 3DS app's 0..1, x127) */
enum { P_WAVE, P_DETUNE, P_CUTOFF, P_RESO, P_ENVAMT, P_ATTACK, P_RELEASE, P_WOBBLE, P_AGE, P_SPACE,
       P_SUB, P_CHORUS, P_SUS, P_DECAY, P_NPARAM };
static volatile uint8_t fs_p[P_NPARAM];
static volatile uint32_t fs_bpm = 84;           /* the echo's and the beat's tempo */
static volatile uint32_t fs_beat_on;            /* the drums run */
static volatile uint32_t fs_step;               /* the beat's step now (the screen) */
static volatile int32_t fs_level;               /* the output's level, Q15 (the screen) */
#define FS_SCOPE_N 256u
static int16_t fs_scope[FS_SCOPE_N];            /* the last output, every 4th frame (the screen) */
static volatile uint32_t fs_scope_w;

/* ---- the event ring: the main loop writes, the ISR reads */
typedef struct { uint8_t type, note; uint16_t id; } fs_ev_t;
enum { EV_ON = 1, EV_OFF, EV_ALL_OFF };
#define FS_EVN 64u
static fs_ev_t fs_evq[FS_EVN];
static volatile uint32_t fs_ev_w, fs_ev_r;
static void fs_push(uint8_t type, uint16_t id, uint8_t note)
{
    uint32_t w = fs_ev_w;
    if (w - fs_ev_r >= FS_EVN) return;          /* full: dropped */
    fs_evq[w % FS_EVN].type = type;
    fs_evq[w % FS_EVN].id = id;
    fs_evq[w % FS_EVN].note = note;
    fs_ev_w = w + 1u;
}
static void fs_on(uint16_t id, uint8_t note) { fs_push(EV_ON, id, note); }
static void fs_off(uint16_t id) { fs_push(EV_OFF, id, 0); }
static void fs_all_off(void) { fs_push(EV_ALL_OFF, 0, 0); }

/* ---- utilities */
static uint32_t fs_rng = 0x9E3779B9u;
static uint32_t fs_xr(void) { fs_rng ^= fs_rng << 13; fs_rng ^= fs_rng >> 17; fs_rng ^= fs_rng << 5; return fs_rng; }
static int32_t fs_noise(void) { return (int32_t)fs_xr() >> 15; }   /* -1..1, Q16 */

static int32_t fs_sin(uint32_t ph)              /* a cycle over 2^32 -> Q15 (Dinghy's refined parabola, ~0.1 %) */
{
    int32_t x = (int32_t)ph >> 16, ax = x < 0 ? -x : x, y, ay;
    y = (x * (32768 - ax)) >> 13;
    ay = y < 0 ? -y : y;
    y += ((((y * ay) >> 15) - y) * 7373) >> 15;
    return y > 32767 ? 32767 : y < -32767 ? -32767 : y;
}
static int32_t mul16(int32_t a, int32_t b) { return (int32_t)(((int64_t)a * b) >> 16); }

/* polyBLEP, Q16: t the phase, dt its step (both 0..65535) */
static int32_t fs_blep(int32_t t, int32_t dt)
{
    if (dt <= 0) return 0;
    if (t < dt) {
        int32_t x = (int32_t)(((uint32_t)t << 15) / (uint32_t)dt) << 1;    /* t / dt, Q16 */
        return x + x - mul16(x, x) - ONE;
    }
    if (t > ONE - dt) {
        int32_t x = -(int32_t)(((uint32_t)(ONE - t) << 15) / (uint32_t)dt << 1);   /* (t - 1) / dt, Q16 */
        return mul16(x, x) + x + x + ONE;
    }
    return 0;
}

/* ---- the voices */
typedef struct {
    uint8_t active, stage, note, pad;
    uint16_t id;
    uint32_t start, ph1, ph2, ph3;
    int32_t env;                                /* Q28: 1.0 = 1 << 28 */
    int32_t ic1, ic2;                           /* the filter's state, Q16 */
    int32_t slop, drift, drift_t;               /* 1/4096 semitone */
    int32_t gl, gr;                             /* Q16 */
} fs_voice_t;
static fs_voice_t fs_v[FS_NV];
static uint32_t fs_vcount;

static const uint32_t FS_INC_C9[12] = {         /* MIDI 120..131 (C9..B9) at 44.1 kHz: f * 2^32 / 44100 (Dinghy's) */
    815363807u, 863847862u, 915214929u, 969636441u, 1027294024u, 1088380105u,
    1153098554u, 1221665363u, 1294309365u, 1371273005u, 1452813141u, 1539201906u};
static uint32_t fs_note_inc(uint32_t note) { return note > 131u ? FS_INC_C9[11] : FS_INC_C9[note % 12u] >> (10u - note / 12u); }

static void fs_note_on(uint16_t id, uint8_t note)
{
    uint32_t i, best = FS_NV, old = 0xFFFFFFFFu;
    int32_t lo = 0x7FFFFFFF;
    for (i = 0; i < FS_NV; i++) if (!fs_v[i].active) { best = i; break; }
    if (best == FS_NV)                          /* the quietest releasing voice */
        for (i = 0; i < FS_NV; i++) if (fs_v[i].stage == 2u && fs_v[i].env < lo) { lo = fs_v[i].env; best = i; }
    if (best == FS_NV)                          /* the oldest */
        for (i = 0; i < FS_NV; i++) if (fs_v[i].start < old) { old = fs_v[i].start; best = i; }
    {
        fs_voice_t *v = &fs_v[best];
        int32_t pan;
        if (!v->active) {
            v->env = 0; v->ic1 = v->ic2 = 0;
            v->ph1 = fs_xr(); v->ph2 = fs_xr(); v->ph3 = fs_xr();
            v->drift = 0;
        }
        v->active = 1; v->id = id; v->stage = 0; v->note = note;
        v->start = ++fs_vcount;
        v->slop = (int32_t)(fs_xr() % 355u) - 177;   /* analog tuning slop, ~+-4 cents */
        v->drift_t = (int32_t)(fs_xr() % 213u) - 106;
        pan = (int32_t)((best & 1u) ? 19661 : -19661);   /* +-0.3, */
        pan = mul16(pan, 32768 + (int32_t)(fs_xr() >> 17));   /* x 0.5 .. 1 */
        v->gl = ONE - pan; v->gr = ONE + pan;
    }
}
static void fs_note_off(uint16_t id)
{
    uint32_t i;
    for (i = 0; i < FS_NV; i++)
        if (fs_v[i].active && fs_v[i].id == id && fs_v[i].stage != 2u) { fs_v[i].stage = 2; fs_v[i].id = 0xFFFFu; }
}
static int fs_quiet(void)
{
    uint32_t i;
    for (i = 0; i < FS_NV; i++) if (fs_v[i].active) return 0;
    return 1;
}

/* an envelope's rate: 2^30 / samples (~1 - exp(-1 / samples) for the times here) */
static int32_t fs_rate(uint32_t samples) { return samples < 2u ? (1 << 29) : (int32_t)((1u << 30) / samples); }

/* ---- the drums (Faded Signal's beat; its decays rescaled to 44.1 kHz) */
static int32_t k_env, k_penv, s_env, s_tenv, h_env, h_dec = 16764730;   /* Q24 */
static uint32_t k_ph, s_ph;
static int32_t n_lp, sn_hp, h_lp, d_lp;
static uint32_t d_step, d_prev_on;
static int32_t d_left;                          /* samples to the next step, Q8 */
static int32_t kick_extra, ghost15, ghost9, open_hat;
static int32_t fs_rnd16(void) { return (int32_t)(fs_xr() >> 16); }   /* 0..65535 */
static void fs_drum_step(uint32_t s)
{
    int32_t k = 0, sn = 0, h = 0;
    if (s == 0u) {                              /* a new bar: some humanised variations */
        kick_extra = fs_rnd16() < 19661 ? 10066330 : 0;    /* 30 %: 0.6 (Q24) */
        ghost15 = fs_rnd16() < 22938 ? 4194304 : 0;        /* 35 %: 0.25 */
        ghost9 = fs_rnd16() < 11796 ? 3355443 : 0;         /* 18 %: 0.2 */
        open_hat = fs_rnd16() < 22938;
    }
    if (s == 0u) k = 16777216; else if (s == 7u) k = 11744051; else if (s == 10u) k = 14260634; else if (s == 14u) k = kick_extra;
    if (k > 0) { k_env = k; k_penv = 16777216; k_ph = 0; }
    if (s == 4u || s == 12u) sn = 15938355 + (fs_rnd16() * 13);   /* 0.95 + 0.05 rnd */
    else if (s == 15u) sn = ghost15; else if (s == 9u) sn = ghost9;
    if (sn > 0) { s_env = sn; s_tenv = sn; s_ph = 0; }
    if ((s & 1u) == 0u) h = 7549747 + ((s & 3u) == 0u ? 2516582 : 0) + fs_rnd16() * 25;   /* 0.45 + 0.15 + 0.1 rnd */
    else if (fs_rnd16() < 13107) h = 3019898;                                            /* 20 %: 0.18 */
    if (h > 0) { h_env = h; h_dec = (s == 14u && open_hat) ? 16774660 : 16764546; }
}
static int32_t dec24(int32_t e, int32_t m) { return (int32_t)(((int64_t)e * m) >> 24); }

/* ---- the master's buffers (in the pool: 336 KB there) */
#define CH_N 1024u
#define DLY_N 32768u
#define TAPE_N 2048u
static int32_t ch_buf[CH_N] __attribute__((section(".pool")));
static int16_t dly_l[DLY_N] __attribute__((section(".pool")));   /* Q14: the echo (2.0 = 32767) */
static int16_t dly_r[DLY_N] __attribute__((section(".pool")));
static int32_t tape_l[TAPE_N] __attribute__((section(".pool")));
static int32_t tape_r[TAPE_N] __attribute__((section(".pool")));
static const uint16_t COMB_LEN[4] = {1116, 1188, 1278, 1356};    /* Freeverb-lite, scaled to 44.1 kHz */
static const uint16_t AP_LEN[2] = {555, 441};
#define SPREAD 23u
#define COMB_MAX 1400u
#define AP_MAX 600u
static int16_t comb_l[4][COMB_MAX] __attribute__((section(".pool")));
static int16_t comb_r[4][COMB_MAX] __attribute__((section(".pool")));
static int16_t ap_l[2][AP_MAX] __attribute__((section(".pool")));
static int16_t ap_r[2][AP_MAX] __attribute__((section(".pool")));
static uint32_t comb_il[4], comb_ir[4], ap_il[2], ap_ir[2];
static int32_t comb_sl[4], comb_sr[4];
static uint32_t ch_w, ch_ph, d_w, t_w;
static int32_t dlp_l, dlp_r;
static int32_t hold_l, hold_r, a_l1, a_l2, a_r1, a_r2, crk;
static uint32_t hold_cnt, wow_ph, fl_ph, pwm_ph;
static int32_t t_drift, t_drift_t, prev_d = 413 << 16;   /* the tape's delay, Q16 samples */
static int32_t lvl;

static int16_t sat16(int32_t x) { return (int16_t)(x > 32767 ? 32767 : x < -32767 ? -32767 : x); }
static int32_t comb(int32_t in, int16_t *buf, uint32_t *idx, uint32_t len, int32_t *st)   /* Q14 in the buffer */
{
    int32_t out = buf[*idx];
    *st = mul16(out, 42598) + mul16(*st, 22938);                  /* damp 0.35 */
    buf[*idx] = sat16(in + mul16(*st, 55706));                    /* feedback 0.85 */
    if (++*idx >= len) *idx = 0;
    return out;
}
static int32_t allpass(int32_t in, int16_t *buf, uint32_t *idx, uint32_t len)
{
    int32_t b = buf[*idx];
    buf[*idx] = sat16(in + (b >> 1));
    if (++*idx >= len) *idx = 0;
    return b - in;
}
static int32_t read_frac32(const int32_t *buf, uint32_t mask, uint32_t pos16)   /* pos in Q16 samples */
{
    uint32_t i = pos16 >> 16;
    int32_t a = buf[i & mask], b = buf[(i + 1u) & mask], f = (int32_t)(pos16 & 0xFFFFu);
    return a + mul16(b - a, f);
}
static int32_t fs_clip(int32_t x)                /* Q16 in -> Faded Signal's soft clip of 1.1 x, Q15 out */
{
    uint32_t u = (uint32_t)(x < 0 ? -x : x), i, f;
    int32_t y;
    u = u + u / 10u;                            /* x 1.1 */
    i = u / 768u;                               /* the table: 256 steps over 3.0 */
    if (i >= 256u) y = 32767;
    else { f = u % 768u; y = FS_CLIP[i] + (int32_t)(((FS_CLIP[i + 1u] - FS_CLIP[i]) * (int32_t)f) / 768); }
    return x < 0 ? -y : y;
}

/* ---- the render: one ISR block (n frames), added into out (Q15 L R) */
static void fs_audio(int32_t *out, uint32_t n)
{
    static int32_t syn_l[256], syn_r[256], drm[256];
    uint32_t i, vi, b;
    /* the events the main loop queued */
    while (fs_ev_r != fs_ev_w) {
        fs_ev_t e = fs_evq[fs_ev_r % FS_EVN];
        fs_ev_r++;
        if (e.type == EV_ON) fs_note_on(e.id, e.note);
        else if (e.type == EV_OFF) fs_note_off(e.id);
        else for (vi = 0; vi < FS_NV; vi++) if (fs_v[vi].active) { fs_v[vi].stage = 2; fs_v[vi].id = 0xFFFFu; }
    }
    if (n > 256u) n = 256u;
    for (i = 0; i < n; i++) syn_l[i] = syn_r[i] = drm[i] = 0;

    {   /* ---- the voices */
        const int32_t wave = fs_p[P_WAVE] * 516;                     /* Q16 */
        const int32_t sub = fs_p[P_SUB] * 516;
        const int32_t sus = (int32_t)fs_p[P_SUS] << 21;              /* Q28 */
        const int32_t att_p = fs_p[P_ATTACK], rel_p = fs_p[P_RELEASE];
        /* the 3DS app: attack 0.003 + p^2 x 4 s, release 0.03 + p^2 x 6 s, decay its own seconds (0.02 a step here) */
        const int32_t a_c = fs_rate(132u + (uint32_t)(att_p * att_p) * 10937u / 1000u);
        const int32_t r_c = fs_rate(1323u + (uint32_t)(rel_p * rel_p) * 16406u / 1000u);
        const int32_t d_c = fs_rate(441u + (uint32_t)fs_p[P_DECAY] * 882u);
        const int32_t k_q16 = 131072 - fs_p[P_RESO] * 1001;          /* 2 - 1.94 reso */
        const int32_t cut0 = (27 << 8) + 128 + fs_p[P_CUTOFF] * 206; /* 40 Hz x 2^(8.5 cutoff), Q8 semitones */
        const int32_t env_amt = fs_p[P_ENVAMT] * 157;                /* 6.5 octaves at full: Q8 semitones per 1.0 */
        const uint32_t det_q16 = pitch_q16((int32_t)fs_p[P_DETUNE] * 1230 / 127);   /* up to 30 cents */
        const int32_t bend = bend_q12();
        int32_t pw;
        pwm_ph += n * 26295u;                   /* 0.27 Hz (2^32 x 0.27 / 44100 a frame) */
        pw = 32768 + ((fs_sin(pwm_ph) * 20972) >> 15);   /* 0.5 + 0.32 sin */
        for (vi = 0; vi < FS_NV; vi++) {
            fs_voice_t *v = &fs_v[vi];
            uint32_t base_inc;
            if (!v->active) continue;
            base_inc = fs_note_inc(v->note);
            for (b = 0; b < n; b += FS_CTL) {
                uint32_t inc1, inc2, inc3, m = n - b < FS_CTL ? n - b : FS_CTL, j;
                int32_t cut, g, a1, a2, a3, f, env = v->env, ic1 = v->ic1, ic2 = v->ic2, dt1, dt2;
                uint32_t p1 = v->ph1, p2 = v->ph2, p3 = v->ph3;
                uint8_t st = v->stage;
                v->drift += (v->drift_t - v->drift) >> 9;
                if ((fs_xr() & 255u) == 0u) v->drift_t = (int32_t)(fs_xr() % 213u) - 106;
                inc1 = (uint32_t)(((uint64_t)base_inc * pitch_q16(bend + v->slop + v->drift)) >> 16);
                inc2 = (uint32_t)(((uint64_t)inc1 * det_q16) >> 16);
                inc3 = inc1 >> 1;
                dt1 = (int32_t)(inc1 >> 16); dt2 = (int32_t)(inc2 >> 16);
                /* the cutoff: base, the envelope, key tracking (sqrt(f / 261.6): half a semitone a semitone) */
                cut = cut0 + (int32_t)(((int64_t)env_amt * (env >> 12)) >> 16) + ((int32_t)v->note - 60) * 128;
                if (cut < (15 << 8) + 128) cut = (15 << 8) + 128;
                if (cut > (139 << 8)) cut = 139 << 8;
                f = cut & 255;
                g = FS_SVF_G[cut >> 8] + (((FS_SVF_G[(cut >> 8) + 1] - FS_SVF_G[cut >> 8]) * f) >> 8);
                a1 = (int32_t)((0x80000000u / (uint32_t)(ONE + mul16(g, g + k_q16))) << 1);   /* 1 / (1 + g (g + k)) */
                a2 = mul16(g, a1);
                a3 = mul16(g, a2);
                for (j = 0; j < m; j++) {
                    int32_t t1, t2, s1, s2, u1, u2, q, o, tri, x, v1, v2, v3, y, e15;
                    if (st == 0u) { env += (int32_t)(((int64_t)(335544320 - env) * a_c) >> 30); if (env >= (1 << 28)) { env = 1 << 28; st = 1; } }
                    else if (st == 1u) env += (int32_t)(((int64_t)(sus - env) * d_c) >> 30);
                    else env -= (int32_t)(((int64_t)env * r_c) >> 30);
                    t1 = (int32_t)(p1 >> 16); t2 = (int32_t)(p2 >> 16);
                    s1 = t1 + t1 - ONE - fs_blep(t1, dt1);
                    q = (t1 + pw) & 0xFFFF; u1 = s1 - (q + q - ONE - fs_blep(q, dt1));
                    s2 = t2 + t2 - ONE - fs_blep(t2, dt2);
                    q = (t2 + pw) & 0xFFFF; u2 = s2 - (q + q - ONE - fs_blep(q, dt2));
                    o = ((s1 + mul16(u1 - s1, wave)) + (s2 + mul16(u2 - s2, wave))) >> 1;
                    tri = (int32_t)(p3 >> 16) - 32768; tri = (tri < 0 ? -tri : tri) * 4 - ONE;
                    x = o + mul16(tri, sub);
                    v3 = x - ic2;                           /* the state-variable filter (Simper's) */
                    v1 = mul16(a1, ic1) + mul16(a2, v3);
                    v2 = ic2 + mul16(a2, ic1) + mul16(a3, v3);
                    ic1 = v1 + v1 - ic1;
                    ic2 = v2 + v2 - ic2;
                    e15 = env >> 13;                        /* Q15 */
                    y = (int32_t)(((int64_t)v2 * e15) >> 15);
                    y = mul16(y, 13107);                    /* x 0.2 */
                    syn_l[b + j] += mul16(y, v->gl);
                    syn_r[b + j] += mul16(y, v->gr);
                    p1 += inc1; p2 += inc2; p3 += inc3;
                }
                v->env = env; v->ic1 = ic1; v->ic2 = ic2; v->ph1 = p1; v->ph2 = p2; v->ph3 = p3;
                v->stage = st;                          /* (a release arrives between blocks: the events above) */
            }
            if (v->stage == 2u && v->env < 80000) { v->active = 0; v->id = 0xFFFFu; }   /* (~0.0003) */
        }
    }

    {   /* ---- the beat */
        uint32_t on = fs_beat_on, bpm = fs_bpm < 60u ? 60u : fs_bpm;
        int32_t sps8 = (int32_t)((44100u * 60u * 256u / 4u) / bpm);   /* a 16th, Q8 samples */
        if (on && !d_prev_on) { d_step = 0; d_left = 0; }
        d_prev_on = on;
        for (i = 0; i < n; i++) {
            int32_t d = 0, nz;
            if (on) {
                d_left -= 256;
                if (d_left <= 0) {
                    fs_drum_step(d_step);
                    fs_step = d_step;
                    d_left += (d_step & 1u) ? mul16(sps8, 55050) : mul16(sps8, 76022);   /* swing 0.16 */
                    d_step = (d_step + 1u) & 15u;
                }
            }
            if (k_env > 8389) {                     /* (0.0005, Q24) */
                d += (int32_t)(((int64_t)fs_sin(k_ph) * (k_env >> 8)) >> 15) * 95 / 100;
                k_ph += 4479926u + (uint32_t)(((int64_t)12660966 * (k_penv >> 8)) >> 16);   /* 46 + 130 penv Hz */
                k_env = dec24(k_env, 16773330); k_penv = dec24(k_penv, 16758954);
            }
            nz = fs_noise();
            if (s_env > 8389) {
                int32_t bp;
                n_lp += mul16(nz - n_lp, 17564);
                bp = n_lp - sn_hp; sn_hp += mul16(n_lp - sn_hp, 2877);
                d += mul16(mul16(bp, s_env >> 8), 45875) + mul16((fs_sin(s_ph) << 1), mul16(s_tenv >> 8, 29491));
                s_ph += 18017524u;                  /* 185 Hz */
                s_env = dec24(s_env, 16774046); s_tenv = dec24(s_tenv, 16769667);
            }
            if (h_env > 8389) {
                int32_t hp = nz - h_lp;
                h_lp += mul16(nz - h_lp, 25887);
                d += mul16(mul16(hp, h_env >> 8), 18350);
                h_env = dec24(h_env, h_dec);
            }
            d_lp += mul16(d - d_lp, 21365);         /* the dusty rolloff */
            drm[i] = mul16(d_lp, 52429);            /* x 0.8 */
        }
    }

    {   /* ---- the master */
        const uint32_t bpm = fs_bpm < 40u ? 40u : fs_bpm;
        uint32_t d_t = (44100u * 45u) / bpm;    /* 0.75 beats */
        const int32_t space = fs_p[P_SPACE] * 516, chorus = fs_p[P_CHORUS] * 516, wob = fs_p[P_WOBBLE] * 516;
        const int32_t age_p = fs_p[P_AGE], d_send = mul16(space, 36045);
        const int32_t age_c = FS_AGE_LP[age_p];
        const uint32_t hold_n = age_p > 89 ? 1u : 0u;
        const int32_t crush = age_p > 44 ? 1 + (age_p - 44) * 9 / 127 : 0;   /* the crush's bits off */
        const int32_t hiss = age_p * 3;          /* Q16: age x 0.006 */
        const uint32_t crack_p = (uint32_t)(age_p * age_p) * 40u / 16129u;
        int32_t d0 = prev_d, d1, d_inc, wow, flt;
        if (d_t > DLY_N - 1u) d_t = DLY_N - 1u;
        t_drift += (t_drift_t - t_drift) >> 9;
        if ((fs_xr() & 127u) == 0u) t_drift_t = fs_noise();
        wow_ph += n * (48695u + (uint32_t)(mul16(14609, t_drift)));   /* 0.5 Hz x (1 + 0.3 drift) */
        fl_ph += n * 613589u;                     /* 6.3 Hz */
        wow = fs_sin(wow_ph); flt = fs_sin(fl_ph);
        /* the tape's delay: 300 + wob x (90 wow + 2 flutter + 96 drift) samples at 32 kHz, x 1.378 here */
        d1 = (413 << 16) + mul16(wob, (124 * wow + 3 * flt) * 2 + 132 * t_drift);
        prev_d = d1;
        d_inc = (d1 - d0) / (int32_t)n;
        for (i = 0; i < n; i++) {
            int32_t sl = syn_l[i], sr = syn_r[i], mono, tri, tap_l, tap_r, rd_l, rd_r, rin, rl = 0, rr = 0, L, R, c;
            uint32_t chd, dd;
            /* Juno-ish chorus: (3.2 +- 1.6 tri) ms */
            mono = (sl + sr) >> 1;
            ch_buf[ch_w] = mono;
            ch_ph += 43826u;                      /* 0.45 Hz */
            tri = (int32_t)(ch_ph >> 16) - 32768; tri = (tri < 0 ? -tri : tri) * 4 - ONE;
            chd = (uint32_t)(141 * ONE + mul16(tri, 71 * ONE)) ;   /* 3.2 ms + 1.6 tri, Q16 samples */
            tap_l = read_frac32(ch_buf, CH_N - 1u, ((ch_w + CH_N) << 16) - chd);
            chd = (uint32_t)(141 * ONE - mul16(tri, 71 * ONE));
            tap_r = read_frac32(ch_buf, CH_N - 1u, ((ch_w + CH_N) << 16) - chd);
            ch_w = (ch_w + 1u) & (CH_N - 1u);
            sl = mul16(sl, ONE - mul16(chorus, 22938)) + mul16(mul16(tap_l, 52429), chorus);
            sr = mul16(sr, ONE - mul16(chorus, 22938)) + mul16(mul16(tap_r, 52429), chorus);
            /* the ping-pong tape echo */
            rd_l = (int32_t)dly_l[(d_w - d_t) & (DLY_N - 1u)] << 2;
            rd_r = (int32_t)dly_r[(d_w - d_t) & (DLY_N - 1u)] << 2;
            dlp_l += mul16(rd_r - dlp_l, 14942); dlp_r += mul16(rd_l - dlp_r, 14942);   /* 0.3 at 32 kHz */
            dly_l[d_w] = sat16((mul16((sl + sr) >> 1, d_send) + mul16(dlp_l, 40632)) >> 2);   /* feedback 0.62 */
            dly_r[d_w] = sat16(mul16(dlp_r, 40632) >> 2);
            d_w = (d_w + 1u) & (DLY_N - 1u);
            /* the reverb */
            rin = mul16(mul16((sl + sr) >> 1, space) + mul16(drm[i], 3932) + mul16(rd_l + rd_r, 9830), 1966) >> 2;
            for (c = 0; c < 4; c++) {
                rl += comb(rin, comb_l[c], &comb_il[c], COMB_LEN[c], &comb_sl[c]);
                rr += comb(rin, comb_r[c], &comb_ir[c], COMB_LEN[c] + SPREAD, &comb_sr[c]);
            }
            for (c = 0; c < 2; c++) {
                rl = allpass(rl, ap_l[c], &ap_il[c], AP_LEN[c]);
                rr = allpass(rr, ap_r[c], &ap_ir[c], AP_LEN[c] + SPREAD);
            }
            rl <<= 2; rr <<= 2;
            L = sl + drm[i] + mul16(mul16(rd_l, space), 39322) + mul16(mul16(rl, space), 58982);
            R = sr + drm[i] + mul16(mul16(rd_r, space), 39322) + mul16(mul16(rr, space), 58982);
            /* AGE: the sampler's hold and crush, the cassette's rolloff, hiss, crackle */
            if (hold_cnt++ >= hold_n) { hold_cnt = 0; hold_l = L; hold_r = R; }
            L = hold_l; R = hold_r;
            if (crush) {
                int32_t h = 1 << (crush - 1), mask = ~((1 << crush) - 1);
                L = (L + h) & mask; R = (R + h) & mask;
            }
            a_l1 += mul16(L - a_l1, age_c); a_l2 += mul16(a_l1 - a_l2, age_c);
            a_r1 += mul16(R - a_r1, age_c); a_r2 += mul16(a_r1 - a_r2, age_c);
            L = a_l2; R = a_r2;
            if ((fs_xr() & 0xFFFFu) < crack_p) crk = mul16(fs_noise(), age_p * 155);   /* 0.3 x age */
            L += mul16(fs_noise(), hiss) + crk; R += mul16(fs_noise(), hiss) + crk;
            crk = mul16(crk, 42487);                /* x 0.55 a sample at 32 kHz */
            /* the tape's wow and flutter: a moving read of a short delay */
            tape_l[t_w] = L; tape_r[t_w] = R;
            dd = (uint32_t)d0;
            d0 += d_inc;                            /* (across the block, a step a frame: no 64-bit division) */
            L = read_frac32(tape_l, TAPE_N - 1u, ((t_w + TAPE_N) << 16) - dd);
            R = read_frac32(tape_r, TAPE_N - 1u, ((t_w + TAPE_N) << 16) - dd);
            t_w = (t_w + 1u) & (TAPE_N - 1u);
            /* the soft clip, to the DAC (x 32000 / 32767) */
            L = fs_clip(L) * 32000 / 32767; R = fs_clip(R) * 32000 / 32767;
            out[2u * i] += L;
            out[2u * i + 1u] += R;
            c = (L + R) >> 1;
            if ((i & 3u) == 0u) { fs_scope[fs_scope_w % FS_SCOPE_N] = (int16_t)c; fs_scope_w++; }
            lvl += ((c < 0 ? -c : c) - lvl) >> 10;
        }
        fs_level = lvl;
    }
}
