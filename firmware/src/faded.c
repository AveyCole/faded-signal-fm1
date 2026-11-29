/* SPDX-License-Identifier: GPL-3.0-only */
/* Faded Signal for the M-VAVE FM-1: the 3DS synth (github.com/AveyCole/faded-signal) as FM-1 firmware, on Dinghy's
 * platform (platform.c: updates, the USB rescue, MIDI, USB audio, the panel, the screen, flash storage).
 *
 *   keys       SCALE mode (SEL): the white keys play the scale's degrees, the black keys its chords (stacked thirds
 *              with a low root, as the 3DS app's chord mode); CHROM mode: a plain keyboard
 *   PRESETS    the sound: Faded Pad, Tape Lead, Hexagon Bells, Sunday Organ, Broken VHS, Low Sun Bass
 *   ALGORITHM  the scale (18, as the 3DS app)      SELECT  the page
 *   KNOB 1-4   the page's four: TONE (EDIT), FILTER (LFO), ENVELOPE (ENV), TAPE (FX); GLOBAL (GLO): key, tempo, MIDI
 *   PLAY       the lo-fi beat on / off            OCT- OCT+  the octave        SAVE  save now (else 2 s after a change)
 *   MIDI in    notes (chromatic), the pedal, the bend, the mod wheel; USB audio out
 *
 * The sound is fs_dsp.h: Faded Signal's synth in integers (the chip has no FPU). tests/host.c runs this on a computer:
 * the screen as a PNG, the sound as a WAV. */
#include <stdint.h>
#ifndef APP_NAME
#define APP_NAME "FADED SIGNAL"
#endif
static void app_idle(void);
#define LCD_IDLE app_idle                       /* while the screen's DMA runs: MIDI in (platform.c) */
#define LCD_MIRROR 1                            /* what is painted also goes to FM-1 Mirror: kit_mirror.h */
#define CV_MAX (240u * 96u)                     /* the canvas: the page's strip is 240 x 92 */
#define STORE_MAGIC 0x47534146u                 /* "FASG": Faded Signal's settings (never another firmware's) */
#include "platform.c"

/* the kit's MIDI in: notes play the synth chromatically (the pedal and the channel already applied) */
static void fs_midi_note(uint32_t on, uint32_t note);
#define MIDI_NOTE(on, note, vel) fs_midi_note(on, note)
#define MIDI_PANIC() fs_all_off()
static void fs_all_off(void);
#include "kit_midi.h"
#include "fs_dsp.h"
static void fs_midi_note(uint32_t on, uint32_t note)
{
    if (note > 127u) return;
    if (on) fs_on((uint16_t)(0x400u + note), (uint8_t)note);
    else fs_off((uint16_t)(0x400u + note));
}

static volatile uint32_t render_pct;            /* the render's share of a block's time, % (GLOBAL shows it) */
static void app_audio(int32_t *out, uint32_t n)
{
#ifndef DINGHY_HOST
    uint32_t t0 = fm1_ticks(), us;
#endif
    fs_audio(out, n);
#ifndef DINGHY_HOST
    us = (fm1_ticks() - t0) / FM1_TICKS_PER_US;
    render_pct = (render_pct * 7u + us * 100u / (n * 1000u / 44u)) / 8u;   /* of the block's time (n / 44.1 kHz), smoothed */
#endif
}

#include "kit_mirror.h"                         /* FM-1 Mirror: the screen on a computer */
#define BACKUP_STOP() fs_all_off()
#include "kit_backup.h"                         /* the backup page: settings, blobs, slots to a file and back */

/* ---- the music (the 3DS app's presets and scales) */
typedef struct { const char *name; uint8_t p[P_NPARAM]; uint8_t bpm; } preset_t;
static const preset_t PRESET[] = {
    /*                 wave det cut reso env att rel wob age spc sub chor sus dec */
    {"FADED PAD",     {25, 70, 57, 19, 44, 70, 76, 70, 51, 76, 32, 108, 102, 75}, 84},
    {"TAPE LEAD",     {76, 32, 64, 44, 57, 10, 44, 89, 44, 57, 38, 64, 89, 40}, 90},
    {"HEXAGON BELLS", {127, 19, 76, 25, 70, 0, 70, 51, 38, 89, 13, 76, 0, 35}, 80},
    {"SUNDAY ORGAN",  {108, 13, 70, 6, 13, 4, 25, 64, 64, 51, 64, 83, 127, 50}, 86},
    {"BROKEN VHS",    {38, 89, 44, 57, 76, 25, 64, 127, 108, 70, 25, 127, 95, 60}, 76},
    {"LOW SUN BASS",  {64, 25, 32, 51, 64, 0, 32, 38, 51, 19, 102, 25, 64, 20}, 88},
};
#define NPRESET (sizeof PRESET / sizeof PRESET[0])
typedef struct { const char *name; uint8_t iv[7], n; } scale_t;
static const scale_t SCALE[] = {
    {"DORIAN", {0, 2, 3, 5, 7, 9, 10}, 7},     {"AEOLIAN", {0, 2, 3, 5, 7, 8, 10}, 7},
    {"IONIAN", {0, 2, 4, 5, 7, 9, 11}, 7},     {"LYDIAN", {0, 2, 4, 6, 7, 9, 11}, 7},
    {"MIXOLYDIAN", {0, 2, 4, 5, 7, 9, 10}, 7}, {"PHRYGIAN", {0, 1, 3, 5, 7, 8, 10}, 7},
    {"LOCRIAN", {0, 1, 3, 5, 6, 8, 10}, 7},    {"HARM MINOR", {0, 2, 3, 5, 7, 8, 11}, 7},
    {"MEL MINOR", {0, 2, 3, 5, 7, 9, 11}, 7},  {"PHRYG DOM", {0, 1, 4, 5, 7, 8, 10}, 7},
    {"LYDIAN DOM", {0, 2, 4, 6, 7, 9, 10}, 7}, {"HUNG MINOR", {0, 2, 3, 6, 7, 8, 11}, 7},
    {"MAJ PENT", {0, 2, 4, 7, 9}, 5},          {"MIN PENT", {0, 3, 5, 7, 10}, 5},
    {"BLUES", {0, 3, 5, 6, 7, 10}, 6},         {"HIRAJOSHI", {0, 2, 3, 7, 8}, 5},
    {"IN SEN", {0, 1, 5, 7, 10}, 5},           {"WHOLE TONE", {0, 2, 4, 6, 8, 10}, 6},
};
#define NSCALE (sizeof SCALE / sizeof SCALE[0])
static const char *const NOTE_NAME[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};

/* the pages: four parameters each (GLOBAL: its own) */
enum { PG_TONE, PG_FILTER, PG_ENV, PG_TAPE, PG_GLOBAL, NPAGE };
static const char *const PAGE_NAME[NPAGE] = {"TONE", "FILTER", "ENVELOPE", "TAPE", "GLOBAL"};
static const int8_t PAGE_P[4][4] = {
    {P_WAVE, P_DETUNE, P_SUB, P_CHORUS},
    {P_CUTOFF, P_RESO, P_ENVAMT, -1},
    {P_ATTACK, P_DECAY, P_SUS, P_RELEASE},
    {P_WOBBLE, P_AGE, P_SPACE, -1},
};
static const char *const P_NAME[P_NPARAM] = {"WAVE", "DETUNE", "CUTOFF", "RESO", "ENV", "ATK", "REL", "WOBBLE",
                                             "AGE", "SPACE", "SUB", "CHORUS", "SUS", "DECAY"};

/* ---- what survives a power-off: the sound as it is, the scale, the key, the tempo */
#define SET_VER 1u
static struct {
    uint8_t ver, preset, scale, root, oct, mode, bpm, ch;
    uint8_t p[P_NPARAM], pad[2];
} set;

static void load_preset(uint32_t i)
{
    uint32_t k;
    set.preset = (uint8_t)(i % NPRESET);
    for (k = 0; k < P_NPARAM; k++) set.p[k] = PRESET[set.preset].p[k];
    set.bpm = PRESET[set.preset].bpm;
}
static void set_check(void)
{
    uint32_t k;
    if (set.preset >= NPRESET) set.preset = 0;
    if (set.scale >= NSCALE) set.scale = 0;
    if (set.root > 11u) set.root = 2;
    if (set.oct < 1u || set.oct > 6u) set.oct = 3;
    set.mode &= 1u;
    if (set.bpm < 40u || set.bpm > 200u) set.bpm = 84;
    if (set.ch > 16u) set.ch = 0;
    for (k = 0; k < P_NPARAM; k++) if (set.p[k] > 127u) set.p[k] = 64;
}
static void set_load(void)
{
    if (settings_load(&set, sizeof set) || set.ver != SET_VER) {
        set.ver = SET_VER; set.scale = 0; set.root = 2; set.oct = 3; set.mode = 0; set.ch = 0;
        load_preset(0);
    }
    set_check();
}
static void set_apply(void)                      /* the settings into the sound */
{
    uint32_t k;
    for (k = 0; k < P_NPARAM; k++) fs_p[k] = set.p[k];
    fs_bpm = set.bpm;
    midi_ch = set.ch;
}

/* ---- the keys */
static int32_t degree_note(int32_t d)            /* the 3DS app's degreeNote */
{
    const scale_t *s = &SCALE[set.scale];
    int32_t o = d / s->n, r = d % s->n;
    if (r < 0) { r += s->n; o--; }
    return 12 * ((int32_t)set.oct + 1) + set.root + s->iv[r] + 12 * o;
}
/* key k (F3 .. G5) -> its white key's index (a black key: the white one left of it) */
static const uint8_t WHITE_OF[27] = {0, 0, 1, 1, 2, 2, 3, 4, 4, 5, 5, 6, 7, 7, 8, 8, 9, 9, 10, 11, 11, 12, 12, 13, 14, 14, 15};
static int black_key(uint32_t k) { return (0x54Au >> ((53u + k) % 12u)) & 1u; }   /* key 0 = F3 */
static uint8_t key_notes[27][5], key_n[27];

static void key_down(uint32_t k)
{
    uint32_t j;
    key_n[k] = 0;
    if (set.mode) {                              /* CHROM */
        int32_t n = 53 + 12 * ((int32_t)set.oct - 3) + (int32_t)k;
        if (n >= 0 && n < 128) key_notes[k][key_n[k]++] = (uint8_t)n;
    } else if (!black_key(k)) {                  /* a white key: a degree */
        int32_t n = degree_note(WHITE_OF[k]);
        if (n >= 0 && n < 128) key_notes[k][key_n[k]++] = (uint8_t)n;
    } else {                                     /* a black key: the chord on the degree left of it, 1-3-5-7-9, low root */
        int32_t d = WHITE_OF[k], c[5], i;
        c[0] = degree_note(d) - 12; c[1] = degree_note(d + 2); c[2] = degree_note(d + 4);
        c[3] = degree_note(d + 6); c[4] = degree_note(d + 8);
        for (i = 0; i < 5; i++) if (c[i] >= 0 && c[i] < 128) key_notes[k][key_n[k]++] = (uint8_t)c[i];
    }
    for (j = 0; j < key_n[k]; j++) key_note(1, key_notes[k][j], 100);
}
static void key_up(uint32_t k)
{
    uint32_t j;
    for (j = 0; j < key_n[k]; j++) key_note(0, key_notes[k][j], 0);
    key_n[k] = 0;
}

/* ---- the screen: the name, the key and scale, the page's four, the scope and the beat */
#define C_BG    RGB(14, 16, 24)
#define C_CREAM RGB(240, 228, 200)
#define C_ACC   RGB(242, 140, 110)               /* the faded salmon */
#define C_TEAL  RGB(96, 196, 186)
#define C_FAINT RGB(110, 112, 128)
#define C_BAR   RGB(52, 56, 72)

static char *put(char *p, const char *a) { while (*a) *p++ = *a++; *p = 0; return p; }
static char *put_u(char *p, uint32_t v)
{
    char b[10];
    uint32_t n = 0;
    do { b[n++] = (char)('0' + v % 10u); v /= 10u; } while (v);
    while (n) *p++ = b[--n];
    *p = 0;
    return p;
}

static void strip_text(uint32_t y, uint32_t h, const felucca_font_t *f, const char *s, uint16_t c)   /* centred, on C_BG */
{
    cv_begin(240, h, C_BG);
    cv_text((240 - text_w(f, s)) / 2, 0, f, s, c);
    cv_blit(0, y);
}
static void draw_head(void)
{
    lcd_fill(0, 0, 240, 240, C_BG);
    strip_text(4, 18, &FONT_S, "FADED  SIGNAL", C_TEAL);
}
static void draw_name(void)
{
    const char *n = PRESET[set.preset].name;
    strip_text(24, 34, text_w(&FONT_L, n) <= 236 ? &FONT_L : &FONT_S, n, C_CREAM);   /* (too wide: the small face) */
}
static void draw_info(void)
{
    char s[48], *p = s;
    p = put(p, NOTE_NAME[set.root]); p = put(p, " "); p = put(p, SCALE[set.scale].name);
    p = put(p, "  OCT "); p = put_u(p, set.oct);
    p = put(p, set.mode ? "  CHROM" : "  SCALE");
    strip_text(60, 18, &FONT_S, s, C_FAINT);
}
static void draw_page(uint32_t pg)
{
    uint32_t c;
    char s[24];
    cv_begin(240, 92, C_BG);
    {   /* the page's name between the pages' dots */
        int32_t w = text_w(&FONT_S, PAGE_NAME[pg]);
        cv_text((240 - w) / 2, 0, &FONT_S, PAGE_NAME[pg], C_ACC);
        for (c = 0; c < NPAGE; c++)
            cv_rect(96 + (int32_t)c * 10, 22, 6, 3, c == pg ? C_ACC : C_BAR);
    }
    for (c = 0; c < 4u; c++) {
        int32_t x = (int32_t)c * 60;
        const char *name = "";
        uint32_t v = 0, show = 1;
        s[0] = 0;
        if (pg == PG_GLOBAL) {
            static const char *const G[4] = {"KEY", "TEMPO", "MIDI", "CPU"};
            name = G[c];
            if (c == 0u) put(s, NOTE_NAME[set.root]), v = set.root * 127u / 11u;
            else if (c == 1u) put_u(s, set.bpm), v = (set.bpm - 40u) * 127u / 160u;
            else if (c == 2u) { if (set.ch) put_u(s, set.ch); else put(s, "OMNI"); v = set.ch * 127u / 16u; }
            else {                               /* the render's time, of the 5.8 ms a block has (device only) */
                uint32_t pct = render_pct > 100u ? 100u : render_pct;
#ifdef DINGHY_HOST
                put(s, "--");
#else
                put(put_u(s, pct), "%");
#endif
                v = pct * 127u / 100u;
            }
        } else if (PAGE_P[pg][c] >= 0) {
            name = P_NAME[PAGE_P[pg][c]];
            v = set.p[PAGE_P[pg][c]];
            put_u(s, v);
        } else
            show = 0;
        if (!show) continue;
        cv_text(x + (60 - text_w(&FONT_S, name)) / 2, 34, &FONT_S, name, C_FAINT);
        cv_text(x + (60 - text_w(&FONT_S, s)) / 2, 54, &FONT_S, s, C_CREAM);
        cv_rect(x + 8, 78, 44, 6, C_BAR);
        cv_rect(x + 8, 78, (int32_t)(v * 44u / 127u), 6, C_TEAL);
    }
    cv_blit(0, 84);
}
static void draw_scope(uint32_t beat_on, uint32_t step)
{
    uint32_t i, w = fs_scope_w;
    int32_t prev = 0;
    cv_begin(240, 60, C_BG);
    for (i = 0; i < 16u && beat_on; i++)         /* the beat's steps */
        cv_rect(8 + (int32_t)i * 14, 54, 10, 4, i == step ? C_ACC : C_BAR);
    for (i = 0; i < 232u; i++) {                 /* the last ~21 ms, the scope */
        int32_t y = 26 - (fs_scope[(w - 232u + i) % FS_SCOPE_N] * 24) / 32768;
        if (y < 2) y = 2; if (y > 50) y = 50;
        if (i) cv_line(4 + (int32_t)i - 1, prev, 4 + (int32_t)i, y, C_TEAL);
        prev = y;
    }
    cv_blit(0, 178);
}

/* ---- MIDI in: from the main loop, and from app_idle while the screen draws (idle_ok) */
static uint32_t idle_ok;
static void app_idle(void)
{
    if (idle_ok) midi_poll(1);
}

static int32_t clampi(int32_t v, int32_t lo, int32_t hi) { return v < lo ? lo : v > hi ? hi : v; }

static void app_main(void)
{
    uint32_t prev = 0, k, t_change = 0, dirty = 0, page = PG_TONE, scope_t = 0;
    uint32_t name_drawn = ~0u, info_drawn = ~0u, page_drawn = ~0u, page_sig = ~0u;
    set_load();
    set_apply();
    draw_head();

    for (;;) {
        uint32_t keys, down, up, b, rel, chg = 0, info, sig;
        int32_t e;
        if (mirror_poll()) { draw_head(); name_drawn = info_drawn = page_drawn = ~0u; }
        if (backup_poll()) { platform_poll(); continue; }
        platform_poll();

        keys = fm1_in.notes;                     /* bit k: key k (0 = F3 .. 26 = G5) */
        down = keys & ~prev;
        up = prev & ~keys;
        prev = keys;
        for (k = 0; k < 27u; k++) {
            if (up >> k & 1u) key_up(k);
            if (down >> k & 1u) key_down(k);
        }

        b = fm1_input_edges(&rel);               /* buttons pressed since the last call */
        if (b & (1u << BTN_OCT_DOWN) && set.oct > 1u) { set.oct--; chg = 1; }
        if (b & (1u << BTN_OCT_UP) && set.oct < 6u) { set.oct++; chg = 1; }
        if (b & (1u << BTN_SEL)) { set.mode ^= 1u; chg = 1; }
        if (b & (1u << BTN_PLAY)) fs_beat_on ^= 1u;
        if (b & (1u << BTN_EDIT)) page = PG_TONE;
        if (b & (1u << BTN_LFO)) page = PG_FILTER;
        if (b & (1u << BTN_ENV)) page = PG_ENV;
        if (b & (1u << BTN_FX)) page = PG_TAPE;
        if (b & (1u << BTN_GLO)) page = page == PG_GLOBAL ? PG_TONE : PG_GLOBAL;
        if (b & (1u << BTN_HOME)) page = PG_TONE;
        if (b & (1u << BTN_SAVE)) { t_change = fm1_ms - 2001u; dirty = 1; }
        if ((e = fm1_enc_take(ENC_SELECT)) != 0) page = (uint32_t)clampi((int32_t)page + e, 0, NPAGE - 1);
        if ((e = fm1_enc_take(ENC_PRESETS)) != 0) {
            load_preset((uint32_t)(((int32_t)set.preset + e) % (int32_t)NPRESET + (int32_t)NPRESET));
            chg = 1;
        }
        if ((e = fm1_enc_take(ENC_ALGORITHM)) != 0) {
            set.scale = (uint8_t)(((int32_t)set.scale + e) % (int32_t)NSCALE + (int32_t)NSCALE) % NSCALE;
            chg = 1;
        }
        for (k = 0; k < 4u; k++) {
            if ((e = fm1_enc_take(ENC_KNOB1 + k)) == 0) continue;
            if (page == PG_GLOBAL) {
                if (k == 0u) set.root = (uint8_t)(((int32_t)set.root + e) % 12 + 12) % 12;
                else if (k == 1u) set.bpm = (uint8_t)clampi((int32_t)set.bpm + e, 40, 200);
                else if (k == 2u) set.ch = (uint8_t)clampi((int32_t)set.ch + e, 0, 16);
            } else if (PAGE_P[page][k] >= 0) {
                uint8_t *p = &set.p[PAGE_P[page][k]];
                *p = (uint8_t)clampi((int32_t)*p + e * 2, 0, 127);
            }
            chg = 1;
        }
        if (chg) { set_apply(); dirty = 1; t_change = fm1_ms; }

        midi_poll(0);

        for (k = 0; k < 27u; k++)                /* the keys held, lit */
            fm1_led_key(KEY_LED(k), keys >> k & 1u);
        fm1_led_key(BTN_OCT_DOWN, set.oct < 3u);
        fm1_led_key(BTN_OCT_UP, set.oct > 3u);
        fm1_led_key(BTN_SEL, set.mode);
        fm1_led_key(BTN_EDIT, page == PG_TONE);
        fm1_led_key(BTN_LFO, page == PG_FILTER);
        fm1_led_key(BTN_ENV, page == PG_ENV);
        fm1_led_key(BTN_FX, page == PG_TAPE);
        fm1_led_key(BTN_GLO, page == PG_GLOBAL);
        fm1_led_key(BTN_PLAY, fs_beat_on && (fs_step & 3u) != 3u);

        idle_ok = 1;                             /* the drawing below may read MIDI meanwhile (LCD_IDLE) */
        if (set.preset != name_drawn) { name_drawn = set.preset; draw_name(); }
        info = set.root | set.scale << 4 | set.oct << 9 | set.mode << 12;
        if (info != info_drawn) { info_drawn = info; draw_info(); }
        sig = page | (uint32_t)set.bpm << 4 | (uint32_t)set.ch << 12 | (uint32_t)set.root << 17;
        if (page == PG_GLOBAL) sig ^= (render_pct > 100u ? 100u : render_pct) << 22;   /* (the CPU figure, as it moves) */
        for (k = 0; k < P_NPARAM; k++) sig = sig * 31u + set.p[k];
        if (page != page_drawn || sig != page_sig) { page_drawn = page; page_sig = sig; draw_page(page); }
        if (fm1_ms - scope_t >= 66u) { scope_t = fm1_ms; draw_scope(fs_beat_on, fs_step); }   /* ~15 a second */
        idle_ok = 0;

        if (dirty && fs_quiet() && !fs_beat_on && fm1_ms - t_change > 2000u) {   /* silent and stopped (an erase
                                                 * stalls the sound) */
            set_check();
            settings_save(&set, sizeof set);
            dirty = 0;
        }
    }
}
