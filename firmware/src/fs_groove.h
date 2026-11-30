/* SPDX-License-Identifier: GPL-3.0-only */
/* Faded Signal for FM-1: the groove. The 3DS app's engine.c (from Groovebox 3DS) in integers:
 *
 *   tracks   KICK SNARE METAL PERC (synthesised here), HEX (a note) and CHORD (a chord) on Faded Signal's synth
 *   steps    16, swung (50..75 %), the tempo the echo's (fs_bpm); HEX / CHORD steps: their own note and length,
 *            CHORD steps: a played chord's voicing (SEQ REC) or the SHAPE's chord (the last: IN KEY, the scale's)
 *   kits     six: the drums' sounds and the drum bus's character (saturation, the sampler's crush, the lowpass)
 *
 * Runs in the audio ISR (fs_audio, before the voices: its notes start voices for the block). The main loop edits
 * fs_g (bytes: no tearing that matters) and sets fs_play; the ISR reports fs_gstep / fs_gfrac. */
#pragma once

#define G_NT 7u                                 /* tracks (6 until v2.0) */
#define G_NSYN 3u                               /* the synth lanes: HEX, CHORD, FM */
#define G_NS 64u                                /* steps: 4 pages of 16 */
#define G_PS 16u                                /* a page's */
#define G_CHORD_MAX 5u                          /* a played chord's notes (the FM-1 has 8 voices) */
#define G_NKIT 14u
#define G_VER 3u                                /* 2: 64 steps, HEX / CHORD sounds of their own; 3: the FM lane */
enum { G_PITCH, G_DECAY, G_COLOR, G_SHAPE, G_VOL, G_PAN, G_NPARAM };
enum { M_KICK, M_SNARE, M_METAL, M_PERC, M_HEX, M_CHORD, M_FM };   /* M_FM: a second HEX, its own sound (FM's) */

typedef struct {
    uint8_t ver, kit, swing, mute;              /* mute: bit t */
    uint16_t steps[G_NT][4];                    /* page p, bit s: step 16 p + s plays */
    uint8_t pages, snd_ok;                      /* the pattern's length in pages (1..4); snd_ok: bit h, lane h has its sound */
    uint8_t snd[G_NSYN][14];                    /* HEX, CHORD, FM: the synth sound each plays (fs_p's 14) */
    uint8_t prm[G_NT][G_NPARAM];                /* PITCH DECAY COLOR SHAPE VOL PAN, 0..127 */
    uint8_t note[G_NSYN][G_NS];                 /* the synth lanes: the step's note (0 = the track's PITCH) */
    uint8_t len[G_NSYN][G_NS];                  /* ... the step's length in steps (0 = deflen) */
    uint8_t deflen[G_NSYN];
    uint8_t nv[G_NS];                           /* CHORD: a played chord's notes (0 = the SHAPE's chord) */
    int8_t iv[G_NS][G_CHORD_MAX];               /* ... above the step's note */
    uint8_t preset[G_NSYN];                     /* the synth lanes: the preset they play + 1 (0: recorded / the keys') */
    uint8_t pad[3];
} fs_groove_t;
typedef struct {                                /* the groove as saved up to v1.9 (G_VER 2): 6 tracks, 2 synth lanes */
    uint8_t ver, kit, swing, mute;
    uint16_t steps[6][4];
    uint8_t pages, snd_ok;
    uint8_t snd[2][14];
    uint8_t prm[6][G_NPARAM];
    uint8_t note[2][G_NS], len[2][G_NS], deflen[2], nv[G_NS];
    int8_t iv[G_NS][G_CHORD_MAX];
    uint8_t pad[2];
} fs_groove_v2_t;
static fs_groove_t fs_g;
static uint32_t g_on(uint32_t t, uint32_t s) { return fs_g.steps[t][s >> 4] >> (s & 15u) & 1u; }
static void g_set(uint32_t t, uint32_t s, uint32_t on)
{
    if (on) fs_g.steps[t][s >> 4] |= (uint16_t)(1u << (s & 15u));
    else fs_g.steps[t][s >> 4] &= (uint16_t)~(1u << (s & 15u));
}
static uint32_t g_len(void) { return (fs_g.pages < 1u ? 1u : fs_g.pages > 4u ? 4u : fs_g.pages) * G_PS; }

/* p-locks: a step's own PITCH DECAY COLOR SHAPE VOL PAN (0 = the track's, else the value + 1). Saved apart (blob 2), so a
 * groove from before them loads as it was. */
#define G_NLK 6u                                /* PITCH DECAY COLOR SHAPE VOL PAN */
#define FS_LK_MAGIC 0x4B4C5346u                 /* "FSLK": blob 2 is the locks only with it (not another firmware's data) */
static struct { uint32_t magic; uint8_t lk[G_NT][G_NS][G_NLK]; } fs_lkf;
#define fs_lk fs_lkf.lk
static uint32_t g_locked(uint32_t t, uint32_t s)
{
    uint32_t k;
    for (k = 0; k < G_NLK; k++) if (fs_lk[t][s][k]) return 1;
    return 0;
}
static void g_unlock(uint32_t t, uint32_t s) { uint32_t k; for (k = 0; k < G_NLK; k++) fs_lk[t][s][k] = 0; }
static void g_params(uint32_t t, uint32_t s, uint8_t *p)   /* the track's six, with the step's locks */
{
    uint32_t k;
    for (k = 0; k < G_NPARAM; k++) p[k] = fs_g.prm[t][k];
    for (k = 0; k < G_NLK; k++) if (fs_lk[t][s][k]) p[k] = (uint8_t)(fs_lk[t][s][k] - 1u);
}
static void fs_lk_check(void)
{
    uint32_t t, s, k;
    for (t = 0; t < G_NT; t++) for (s = 0; s < G_NS; s++) for (k = 0; k < G_NLK; k++) if (fs_lk[t][s][k] > 128u) fs_lk[t][s][k] = 0;
}
static volatile uint32_t fs_play;               /* the main loop: the groove runs */
static volatile int32_t fs_gstep = -1;          /* the ISR: the step now (-1 = stopped) */
static volatile uint32_t fs_gfrac;              /* ... and how far into it, 0..1023 */
/* each lane's speed (Model:Cycles-style): it steps every G_DIV 32nds, 2x .. 1/8. Saved apart (blob 3). */
#define G_NSPD 5u
static const uint8_t G_DIV[G_NSPD] = {1, 2, 4, 8, 16};
static const char *const G_SPD_NAME[G_NSPD] = {"2X", "1X", "1/2", "1/4", "1/8"};
#define FS_LANE_MAGIC 0x4E4C5346u               /* "FSLN" */
static struct { uint32_t magic; uint8_t spd[G_NT], eng[G_NSYN], pad[2]; } fs_lane = {FS_LANE_MAGIC, {1, 1, 1, 1, 1, 1, 1}, {0, 0, 1}, {0, 0}};   /* eng: the synth lanes' engines */
typedef struct { uint32_t magic; uint8_t spd[6], eng[2]; } fs_lane_v2_t;   /* (as saved up to v1.9) */
static uint32_t g_div(uint32_t t) { return G_DIV[fs_lane.spd[t] < G_NSPD ? fs_lane.spd[t] : 1u]; }
static volatile int32_t fs_tstep[G_NT] = {-1, -1, -1, -1, -1, -1, -1};   /* the ISR: each lane's step now */
static volatile int32_t fs_gq = -1;             /* the ISR: 32nds since PLAY */
static volatile uint32_t fs_qfrac;              /* ... how far into the 32nd, 0..1023 */
static volatile int8_t fs_skip[G_NT] = {-1, -1, -1, -1, -1, -1, -1};   /* a step not to play once (just played live) */
static volatile uint8_t fs_dia_root = 2, fs_dia_n = 7;   /* IN KEY's scale (the main loop's key and scale) */
static volatile uint8_t fs_dia_iv[7] = {0, 2, 3, 5, 7, 9, 10};

/* ---- the kits (engine.c's KITS) */
typedef struct {
    const char *name;
    uint8_t p[4][G_NPARAM];                     /* KICK SNARE METAL PERC */
    int32_t drive, back;                        /* Q16: the saturation, and 1.3 / drive after it */
    uint8_t bits, hold;                         /* the sampler's bits, its sample hold */
    uint16_t det;                               /* Q16: random pitch a hit */
} fs_kit_t;
static const fs_kit_t FS_KIT[G_NKIT] = {
    {"DUSTY MPC", {{28, 75, 45, 45, 115, 64}, {40, 48, 72, 35, 95, 62}, {60, 18, 40, 35, 55, 80}, {45, 40, 55, 40, 70, 44}},
     104858, 53248, 12, 0, 393},
    {"TAPE 808", {{18, 105, 25, 15, 120, 64}, {55, 45, 90, 55, 85, 64}, {70, 14, 55, 20, 50, 84}, {70, 35, 20, 20, 70, 40}},
     78643, 70997, 16, 0, 786},
    {"LO-FI RIM", {{35, 55, 50, 60, 110, 64}, {95, 18, 15, 80, 85, 58}, {50, 22, 30, 70, 55, 76}, {85, 25, 60, 10, 65, 46}},
     117965, 47332, 9, 1, 524},
    {"MUFFLED", {{30, 80, 55, 70, 120, 64}, {45, 60, 80, 90, 100, 64}, {64, 30, 70, 45, 60, 80}, {40, 50, 45, 50, 75, 44}},
     157286, 35499, 11, 0, 262},
    {"FIELD REC", {{25, 60, 20, 10, 100, 64}, {50, 80, 95, 25, 70, 60}, {40, 40, 20, 90, 45, 82}, {60, 30, 30, 30, 70, 40}},
     65536, 65536, 14, 0, 983},
    {"CLEAN", {{30, 70, 60, 30, 110, 64}, {50, 55, 75, 70, 95, 64}, {64, 25, 80, 20, 70, 76}, {50, 50, 50, 40, 85, 48}},
     65536, 65536, 16, 0, 0},
    /* v1.8: eight more (back = 1.3 / drive, Q16) */
    {"BROKEN 909", {{40, 65, 70, 60, 115, 64}, {60, 40, 65, 95, 90, 62}, {85, 10, 90, 15, 55, 80}, {55, 30, 40, 30, 65, 46}},
     91750, 60855, 14, 0, 200},
    {"VHS DUB", {{15, 120, 35, 40, 120, 64}, {35, 90, 60, 30, 80, 60}, {50, 45, 25, 70, 45, 82}, {30, 80, 70, 60, 75, 42}},
     117965, 47332, 10, 1, 1100},
    {"CHIP 8BIT", {{50, 40, 90, 90, 110, 64}, {90, 25, 30, 100, 85, 64}, {100, 8, 100, 0, 50, 78}, {100, 20, 90, 110, 70, 48}},
     65536, 65536, 6, 2, 0},
    {"BRUSHES", {{22, 55, 20, 10, 112, 64}, {30, 100, 120, 20, 102, 56}, {30, 60, 15, 120, 40, 86}, {40, 35, 15, 20, 60, 44}},
     65536, 65536, 16, 0, 262},
    {"INDUSTRIAL", {{35, 70, 90, 127, 120, 64}, {70, 50, 110, 70, 100, 64}, {20, 70, 110, 100, 70, 74}, {20, 60, 127, 100, 80, 50}},
     196608, 28399, 12, 0, 300},
    {"SUB 808", {{10, 127, 15, 20, 112, 64}, {65, 35, 95, 60, 80, 64}, {90, 6, 85, 10, 55, 84}, {75, 15, 40, 15, 60, 40}},
     72090, 77455, 16, 0, 0},
    {"WOODEN", {{55, 25, 30, 20, 118, 64}, {100, 15, 10, 40, 92, 60}, {75, 12, 20, 5, 55, 80}, {95, 30, 50, 70, 102, 46}},
     65536, 65536, 15, 0, 500},
    {"DREAMY", {{25, 90, 30, 30, 105, 64}, {40, 110, 85, 15, 70, 58}, {55, 90, 30, 110, 40, 84}, {45, 90, 60, 50, 65, 42}},
     85197, 65536, 13, 0, 1500},
};
static void fs_groove_kit(uint32_t k)            /* the kit's drum sounds */
{
    uint32_t t, j;
    fs_g.kit = (uint8_t)(k % G_NKIT);
    for (t = 0; t < 4u; t++) for (j = 0; j < G_NPARAM; j++) fs_g.prm[t][j] = FS_KIT[fs_g.kit].p[t][j];
}

/* the 3DS app's default pattern: a hazy little line in D dorian */
static void fs_groove_default(void)
{
    static const uint8_t DEF[G_NT][G_NPARAM] = {
        {30, 70, 40, 40, 110, 64}, {45, 50, 70, 40, 90, 64}, {64, 20, 50, 30, 55, 80},
        {50, 45, 50, 40, 70, 44}, {62, 45, 64, 64, 90, 64}, {50, 100, 64, 127, 80, 64}, {69, 60, 64, 64, 85, 72}};
    static const char *const GRID[G_NT] = {
        "x......x..x.....", "....x.......x...", "x.x.x.x.x.x.x.x.",
        ".......x.....x..", "x...x..x..x...x.", "x.......x.......", "................"};
    uint8_t *b = (uint8_t *)&fs_g;
    uint32_t i, t, s;
    for (i = 0; i < sizeof fs_g; i++) b[i] = 0;
    fs_g.ver = G_VER; fs_g.swing = 60; fs_g.pages = 1;
    for (t = 0; t < G_NT; t++) {
        for (i = 0; i < G_NPARAM; i++) fs_g.prm[t][i] = DEF[t][i];
        for (s = 0; s < G_PS; s++) if (GRID[t][s] == 'x') g_set(t, s, 1);
    }
    fs_g.note[0][4] = 65; fs_g.note[0][7] = 69; fs_g.note[0][10] = 67; fs_g.note[0][14] = 64;
    fs_g.note[1][8] = 48;                       /* C maj7 in D dorian */
    fs_g.deflen[0] = 2; fs_g.deflen[1] = 8; fs_g.deflen[2] = 2;
    fs_g.len[0][0] = 3; fs_g.len[0][4] = 2; fs_g.len[0][7] = 3; fs_g.len[0][10] = 4; fs_g.len[0][14] = 2;
    fs_g.len[1][0] = 8; fs_g.len[1][8] = 8;
    fs_groove_kit(0);
}
/* a groove saved by v1.9 or before (6 tracks): into this one, the FM lane empty (its sound: faded.c's default) */
static void fs_groove_from_v2(const fs_groove_v2_t *o)
{
    uint32_t t, k, s;
    fs_groove_default();
    for (t = 0; t < G_NT; t++) for (k = 0; k < 4u; k++) fs_g.steps[t][k] = 0;   /* (the default's steps off) */
    fs_g.kit = o->kit; fs_g.swing = o->swing; fs_g.mute = o->mute; fs_g.pages = o->pages; fs_g.snd_ok = o->snd_ok & 3u;
    for (t = 0; t < 6u; t++) {
        for (k = 0; k < 4u; k++) fs_g.steps[t][k] = o->steps[t][k];
        for (k = 0; k < G_NPARAM; k++) fs_g.prm[t][k] = o->prm[t][k];
    }
    for (t = 0; t < 2u; t++) {
        for (k = 0; k < 14u; k++) fs_g.snd[t][k] = o->snd[t][k];
        for (s = 0; s < G_NS; s++) { fs_g.note[t][s] = o->note[t][s]; fs_g.len[t][s] = o->len[t][s]; }
        fs_g.deflen[t] = o->deflen[t];
        fs_g.preset[t] = o->pad[t];
    }
    for (s = 0; s < G_NS; s++) { fs_g.nv[s] = o->nv[s]; for (k = 0; k < G_CHORD_MAX; k++) fs_g.iv[s][k] = o->iv[s][k]; }
}
static void fs_groove_check(void)                /* (a loaded pattern: in range) */
{
    uint32_t t, s, k;
    if (fs_g.kit >= G_NKIT) fs_g.kit = 0;
    if (fs_g.swing < 50u || fs_g.swing > 75u) fs_g.swing = 60;
    fs_g.mute &= 0x7Fu;
    if (fs_g.pages < 1u || fs_g.pages > 4u) fs_g.pages = 1;
    for (t = 0; t < G_NSYN; t++) for (k = 0; k < 14u; k++) if (fs_g.snd[t][k] > 127u) fs_g.snd[t][k] = 64;
    for (t = 0; t < G_NT; t++) for (k = 0; k < G_NPARAM; k++) if (fs_g.prm[t][k] > 127u) fs_g.prm[t][k] = 64;
    for (t = 0; t < G_NSYN; t++) {
        if (fs_g.deflen[t] < 1u || fs_g.deflen[t] > G_NS) fs_g.deflen[t] = t ? 8 : 2;
        for (s = 0; s < G_NS; s++) {
            if (fs_g.note[t][s] > 120u) fs_g.note[t][s] = 0;
            if (fs_g.len[t][s] > G_NS) fs_g.len[t][s] = 0;
        }
    }
    for (s = 0; s < G_NS; s++) {
        if (fs_g.nv[s] > G_CHORD_MAX) fs_g.nv[s] = 0;
        for (k = 0; k < G_CHORD_MAX; k++) if (fs_g.iv[s][k] < 0 || fs_g.iv[s][k] > 48) fs_g.iv[s][k] = 0;
    }
}

/* ---- HEX / CHORD -> the synth (engine.c's trigger_synth) */
static int32_t g_clamp(int32_t v, int32_t lo, int32_t hi) { return v < lo ? lo : v > hi ? hi : v; }
static int32_t fs_step_note(uint32_t t, uint32_t s)   /* t: M_HEX or M_CHORD */
{
    uint32_t n = fs_g.note[t - M_HEX][s];
    return n ? (int32_t)n : fs_lk[t][s][G_PITCH] ? (int32_t)fs_lk[t][s][G_PITCH] - 1 : (int32_t)fs_g.prm[t][G_PITCH];
}
static uint32_t fs_step_len(uint32_t t, uint32_t s)
{
    uint32_t l = fs_g.len[t - M_HEX][s];
    if (!l) l = fs_g.deflen[t - M_HEX];
    return l < 1u ? 1u : l > G_NS ? G_NS : l;
}
static const int8_t FS_CHORDS[8][4] = {
    {0, 4, 7, 12}, {0, 3, 7, 12}, {0, 4, 7, 11}, {0, 3, 7, 10}, {0, 4, 7, 10}, {0, 2, 7, 12}, {0, 5, 7, 12}, {0, 3, 10, 14}};
static const char *const FS_CHORD_NAME[9] = {"MAJ", "MIN", "MAJ7", "MIN7", "DOM7", "SUS2", "SUS4", "MIN9", "IN KEY"};
static uint32_t fs_chord(int32_t root, uint32_t shape, int32_t *out)   /* the SHAPE's chord: 4 or 5 notes */
{
    uint32_t type = shape * 9u / 128u, k, n = fs_dia_n ? fs_dia_n : 7u, r = 0, i;
    int32_t pc, tonic;
    if (type < 8u) { for (k = 0; k < 4u; k++) out[k] = root + FS_CHORDS[type][k]; return 4; }
    pc = (root - (int32_t)fs_dia_root + 120) % 12;   /* IN KEY: the root snapped to the scale, 1-3-5-7 + a low root */
    for (i = 0; i < n; i++) if ((int32_t)fs_dia_iv[i] <= pc) r = i;
    tonic = root - pc;
    for (k = 0; k < 4u; k++) { uint32_t d = r + k * 2u; out[k] = tonic + fs_dia_iv[d % n] + 12 * (int32_t)(d / n); }
    out[4] = tonic + fs_dia_iv[r] - 12;
    return 5;
}
static uint32_t fs_step_samples(void) { return 661500u / (fs_bpm < 40u ? 40u : fs_bpm); }   /* a 16th */
static uint32_t g_hex_slot, g_chord_slot;
#define G_HEX_ID 0x100u                         /* 32 ids: long notes overlap */
#define G_FM_ID 0x300u                          /* the FM lane's 32 */
static uint32_t g_fm_slot;
#define G_CHORD_ID 0x200u                       /* 8 chords x 8 */
static void g_trigger_synth(uint32_t t, uint32_t s)
{
    uint8_t p[G_NPARAM];
    g_params(t, s, p);
    int32_t vol = (int32_t)(p[G_VOL] * p[G_VOL]) * 4;               /* (vol / 127)^2, Q16 */
    int32_t amp = mul16(vol, 65011);                                 /* x 1.6 x the 3DS app's master (100 / 127)^2 */
    int32_t pan = ((int32_t)p[G_PAN] * 2 - 127) * 413;               /* +-0.8 */
    int32_t bright = ((int32_t)p[G_COLOR] - 64) * 96;                /* +-2 octaves, Q8 semitones */
    uint32_t rel = pitch_q16(((int32_t)p[G_DECAY] - 64) * 1536);     /* 4^((decay - 64) / 64) */
    int32_t gate = (int32_t)(fs_step_len(t, s) * fs_step_samples() * g_div(t) / 2u) - 176, note = fs_step_note(t, s);   /* (a lane's steps: its speed's) */
    if (gate < 441) gate = 441;
    if (t != M_CHORD) {                         /* HEX and FM: a note (bank 1 HEX's sound, 3 FM's) */
        uint32_t atk = pitch_q16(((int32_t)p[G_SHAPE] - 64) * 1536), *slot = t == M_FM ? &g_fm_slot : &g_hex_slot;
        fs_seq_note((uint16_t)((t == M_FM ? G_FM_ID : G_HEX_ID) + *slot), (uint8_t)g_clamp(note, 12, 120), amp, gate, pan,
                    bright, atk, rel, t == M_FM ? 3u : 1u);
        *slot = (*slot + 1u) & 31u;
    } else {
        int32_t nn[G_CHORD_MAX];
        uint32_t n, k;
        if (fs_g.nv[s]) {                       /* a played chord: the notes as played */
            n = fs_g.nv[s] > G_CHORD_MAX ? G_CHORD_MAX : fs_g.nv[s];
            for (k = 0; k < n; k++) nn[k] = note + fs_g.iv[s][k];
        } else
            n = fs_chord(g_clamp(note, 24, 100), p[G_SHAPE], nn);
        amp = mul16(amp, 36045);                /* x 0.55 a note */
        for (k = 0; k < n; k++)
            fs_seq_note((uint16_t)(G_CHORD_ID + g_chord_slot * 8u + k), (uint8_t)g_clamp(nn[k], 12, 120), amp, gate,
                        pan + ((int32_t)(2u * k) - (int32_t)(n - 1u)) * 3932, bright, ONE, rel, 2);
        g_chord_slot = (g_chord_slot + 1u) & 7u;
    }
}

/* ---- the drums (engine.c's voices) */
typedef struct {
    uint8_t on, type;
    uint16_t age;
    int32_t env, emul, env2, emul2, penv, pmul; /* Q24 */
    uint32_t ph[6], inc[6], ratio;
    int32_t sweep, drive, mix, idx, a1, z1, z2, gl, gr;   /* Q16 */
} fs_dv_t;
static fs_dv_t g_dv[4];
/* exp(-6.9 / samples), Q24 (1 - 6.9 / samples: within 0.6 % for the times here) */
static int32_t fs_ecoef(uint32_t samples) { if (samples < 64u) samples = 64u; return 16777216 - (int32_t)(115762790u / samples); }
static uint32_t fs_hz_inc(uint32_t hz_q8) { return (uint32_t)(((uint64_t)hz_q8 * 24348u) >> 6); }   /* Hz (Q8) -> a phase step */
static uint32_t g_scale(uint32_t inc, int32_t m) { return (uint32_t)(((uint64_t)inc * (uint32_t)m) >> 16); }
static const uint32_t PERC_RATIO[8] = {32768, 65536, 92406, 131072, 180879, 229376, 275251, 353894};
static const uint32_t METAL_RATIO[6] = {65536, 97172, 117992, 166882, 172374, 255398};
static int32_t fs_softclip(int32_t x)            /* engine.c's x (27 + x^2) / (27 + 9 x^2), Q16 */
{
    int32_t x12, x2;
    if (x > 3 * ONE) x = 3 * ONE; else if (x < -3 * ONE) x = -3 * ONE;
    x12 = x >> 4; x2 = (x12 * x12) >> 12;
    return ((x12 * ((110592 + x2) >> 4)) / ((110592 + 9 * x2) >> 4)) << 4;
}
static void g_trigger_drum(uint32_t t, uint32_t st)
{
    uint8_t p[G_NPARAM];
    const fs_kit_t *kit = &FS_KIT[fs_g.kit % G_NKIT];
    fs_dv_t *v = &g_dv[t];
    int32_t drift, vol, c, s;
    uint32_t dec, i;
    g_params(t, st, p);                          /* the track's, with the step's locks: before anything reads p */
    drift = ONE + mul16(fs_noise(), kit->det);
    vol = (int32_t)(p[G_VOL] * p[G_VOL]) * 4;
    c = p[G_COLOR] * 516; s = p[G_SHAPE] * 516;  /* 0..1, Q16 */
    dec = FS_DECAY_SAMP[p[G_DECAY]];
    v->on = 0;                                 /* (the ISR is the only reader: no race, but be tidy) */
    v->type = (uint8_t)t; v->age = 0;
    v->env = v->env2 = v->penv = 1 << 24;
    v->emul = fs_ecoef(dec);
    v->gl = mul16(vol, FS_PAN[p[G_PAN]]); v->gr = mul16(vol, FS_PAN[127u - p[G_PAN]]);
    for (i = 0; i < 6u; i++) v->ph[i] = 0;
    v->z1 = v->z2 = 0;
    switch (t) {
    case M_KICK:
        v->inc[0] = g_scale(fs_hz_inc(7680u + p[G_PITCH] * 179u), drift);   /* 30 + 0.7 pitch Hz */
        v->sweep = c * 8; v->pmul = fs_ecoef(3969);                          /* the pitch's fall: 0.09 s */
        v->drive = ONE + s * 5;
        break;
    case M_SNARE:
        v->inc[0] = g_scale(fs_hz_inc(25600u + p[G_PITCH] * 640u), drift);  /* 100 + 2.5 pitch Hz */
        v->inc[1] = g_scale(v->inc[0], 96338);                               /* x 1.47 */
        v->sweep = 32768; v->pmul = fs_ecoef(2205);
        v->emul2 = fs_ecoef(dec * 2u / 5u + 441u);
        v->mix = c; v->a1 = FS_SNARE_HP[p[G_SHAPE]];
        break;
    case M_METAL: {
        uint32_t k = g_scale(FS_METAL_INC[p[G_PITCH]], drift);
        for (i = 0; i < 6u; i++) v->inc[i] = g_scale(k, (int32_t)METAL_RATIO[i]);
        v->a1 = FS_METAL_HP[p[G_COLOR]]; v->mix = s;
        break; }
    default:                                    /* M_PERC: 2-op FM */
        v->inc[0] = g_scale(FS_PERC_INC[p[G_PITCH]], drift);
        v->ratio = PERC_RATIO[p[G_SHAPE] * 8u / 128u];
        v->idx = p[G_COLOR] * 493;              /* 6 radians at full, in cycles */
        v->emul2 = fs_ecoef(dec * 3u / 10u + 441u);
        v->sweep = 39322; v->pmul = fs_ecoef(2646);
        break;
    }
    v->on = 1;
}
static int32_t g_tick(fs_dv_t *v)
{
    int32_t out, e8 = v->env >> 8;              /* Q16 */
    if (v->type == M_KICK) {
        uint32_t inc = v->inc[0] + g_scale(v->inc[0], mul16(v->sweep, v->penv >> 8));
        v->penv = dec24(v->penv, v->pmul);
        v->ph[0] += inc;
        out = mul16(fs_softclip(mul16(mul16(fs_sin(v->ph[0]) << 1, e8), v->drive)), 62259);   /* x 0.95 */
    } else if (v->type == M_SNARE) {
        int32_t m = mul16(v->sweep, v->penv >> 8), tone, n, hp;
        v->penv = dec24(v->penv, v->pmul);
        v->ph[0] += v->inc[0] + g_scale(v->inc[0], m);
        v->ph[1] += v->inc[1] + g_scale(v->inc[1], m);
        tone = mul16(mul16((fs_sin(v->ph[0]) << 1) + fs_sin(v->ph[1]), 43909), v->env2 >> 8);   /* (a + b / 2) x 0.67 */
        v->env2 = dec24(v->env2, v->emul2);
        n = fs_noise();
        v->z1 += mul16(v->a1, n - v->z1); hp = n - v->z1;
        out = mul16(tone, ONE - v->mix) + mul16(mul16(hp, v->mix), mul16(e8, 85197));          /* x 1.3 */
    } else if (v->type == M_METAL) {
        int32_t sum = 0, x, h1, h2;
        uint32_t i;
        for (i = 0; i < 6u; i++) { v->ph[i] += v->inc[i]; sum += (v->ph[i] & 0x80000000u) ? -1 : 1; }
        x = mul16(sum * 10923, ONE - v->mix) + mul16(fs_noise(), v->mix);
        v->z1 += mul16(v->a1, x - v->z1); h1 = x - v->z1;
        v->z2 += mul16(v->a1, h1 - v->z2); h2 = h1 - v->z2;
        out = mul16(mul16(h2, e8), 104858);     /* x 1.6 */
    } else {
        int32_t m = mul16(v->sweep, v->penv >> 8), mod;
        uint32_t inc = v->inc[0] + g_scale(v->inc[0], m);
        v->penv = dec24(v->penv, v->pmul);
        v->ph[0] += inc;
        v->ph[1] += g_scale(inc, (int32_t)v->ratio);
        mod = mul16(mul16(v->idx, v->env2 >> 8), fs_sin(v->ph[1]) << 1);   /* cycles, Q16 */
        v->env2 = dec24(v->env2, v->emul2);
        out = mul16(fs_sin(v->ph[0] + ((uint32_t)mod << 16)) << 1, e8);
    }
    if (v->age < 11u) { out = out * (int32_t)v->age / 11; v->age++; }   /* a 0.25 ms attack */
    v->env = dec24(v->env, v->emul);
    if (v->env < 5033 && v->age >= 11u) v->on = 0;   /* (0.0003) */
    return out;
}

/* ---- the sequencer and the drum bus: one ISR block into dl / dr (Q16) */
static int32_t g_left;                          /* Q8 samples to the next step */
static uint32_t g_prev_play, g_hold_n;
static int32_t g_l1, g_l2, g_r1, g_r2, g_hl, g_hr;
static int32_t g_steplen8(uint32_t s)            /* swung: the even steps long, the odd short */
{
    int32_t sps2 = (int32_t)(169344000u / (fs_bpm < 40u ? 40u : fs_bpm)) * 2 / 100;   /* 2 x a 16th / 100, Q8 */
    return sps2 * (int32_t)((s & 1u) ? 100u - fs_g.swing : fs_g.swing);
}
static void g_release_all(void)
{
    uint32_t k;
    for (k = 0; k < 32u; k++) { fs_seq_release((uint16_t)(G_HEX_ID + k)); fs_seq_release((uint16_t)(G_FM_ID + k)); }
    for (k = 0; k < 64u; k++) fs_seq_release((uint16_t)(G_CHORD_ID + k));
}
static void fs_groove(int32_t *dl, int32_t *dr, uint32_t n)
{
    const uint32_t kn = fs_g.kit % G_NKIT;
    const fs_kit_t *kit = &FS_KIT[kn];
    const int32_t lp = FS_KIT_LP[kn];
    const uint32_t sh = kit->bits < 16u ? 17u - kit->bits : 0u;   /* the crush: bits off a Q16 sample */
    uint32_t play = fs_play, i, t;
    if (play && !g_prev_play) { fs_gstep = -1; fs_gq = -1; g_left = 0; for (t = 0; t < G_NT; t++) { fs_skip[t] = -1; fs_tstep[t] = -1; } }
    if (!play && g_prev_play) { g_release_all(); fs_gstep = -1; fs_gq = -1; for (t = 0; t < G_NT; t++) fs_tstep[t] = -1; }
    g_prev_play = play;
    for (i = 0; i < n; i++) {
        int32_t l = 0, r = 0;
        if (play) {
            g_left -= 256;
            if (g_left <= 0) {                  /* a 32nd: the lanes whose step it is */
                uint32_t q = (uint32_t)(fs_gq + 1), len = g_len();
                for (t = 0; t < G_NT; t++) {
                    uint32_t d = g_div(t), st;
                    if (q % d) continue;
                    st = (q / d) % len;
                    fs_tstep[t] = (int32_t)st;
                    if (fs_skip[t] == (int8_t)st) { fs_skip[t] = -1; continue; }
                    if (g_on(t, st) && !(fs_g.mute >> t & 1u)) {
                        if (t >= M_HEX) g_trigger_synth(t, st); else g_trigger_drum(t, st);
                    }
                }
                g_left += g_steplen8(q >> 1) / 2;   /* (swing: on the 16ths) */
                if (!(q & 1u)) fs_gstep = (int32_t)((q >> 1) % len);   /* the 1X step */
                fs_gq = (int32_t)q;
            }
        }
        for (t = 0; t < 4u; t++)
            if (g_dv[t].on) { int32_t s = g_tick(&g_dv[t]); l += mul16(s, g_dv[t].gl); r += mul16(s, g_dv[t].gr); }
        if (kit->drive > ONE) {                 /* the kit: saturation -> the sampler's crush -> the lowpass */
            l = mul16(fs_softclip(mul16(l, kit->drive)), kit->back);
            r = mul16(fs_softclip(mul16(r, kit->drive)), kit->back);
        }
        if (g_hold_n++ >= kit->hold) {
            g_hold_n = 0; g_hl = l; g_hr = r;
            if (sh) { int32_t h = 1 << (sh - 1u), m = ~((1 << sh) - 1); g_hl = (g_hl + h) & m; g_hr = (g_hr + h) & m; }
        }
        g_l1 += mul16(lp, g_hl - g_l1); g_l2 += mul16(lp, g_l1 - g_l2);
        g_r1 += mul16(lp, g_hr - g_r1); g_r2 += mul16(lp, g_r1 - g_r2);
        dl[i] = mul16(g_l2, 30474);             /* x 0.75 x the 3DS app's master (100 / 127)^2 */
        dr[i] = mul16(g_r2, 30474);
    }
    if (play && fs_gq >= 0) {
        int32_t len = (g_steplen8((uint32_t)fs_gq >> 1) / 2) >> 8, f = 1024 - (g_left >> 8) * 1024 / (len + 1);
        f = f < 0 ? 0 : f > 1023 ? 1023 : f;
        fs_qfrac = (uint32_t)f;
        fs_gfrac = (uint32_t)(((uint32_t)fs_gq & 1u) * 512u + (uint32_t)f / 2u);   /* how far into the 1X step */
    }
}
