/* SPDX-License-Identifier: GPL-3.0-only */
/* (3.2) GLIDE: a new note slides from the previous note of the same sound.
 * The voice starts at the old note's pitch and its step moves to the new
 * note's over the glide's blocks; glide off (or the first note) jumps. */
#define main faded_main
#include "../firmware/src/faded.c"
#undef main
#include <stdio.h>
static int32_t out_[512];
static void run(uint32_t blocks) { uint32_t i; for (i = 0; i < blocks; i++) { uint32_t k; for (k = 0; k < 512u; k++) out_[k] = 0; fs_audio(out_, 256); } }
static uint32_t fails;
#define CHECK(c, m) do { if (!(c)) { printf("FAIL %s\n", m); fails++; } } while (0)
int main(void)
{
    fs_voice_t *v;
    uint32_t inc60 = fs_note_inc(60), inc72 = fs_note_inc(72), inc48 = fs_note_inc(48);
    fs_play = 0; run(1);
    fs_groove_default(); fs_stx_clear();
    fs_keys_glide = 10;                       /* ten blocks, 60 -> 72 */
    /* the first note: no previous note, so no glide */
    v = fs_note_on(100, 60, 0);
    CHECK(v->glide_step == 0, "first note: no glide");
    run(2);
    /* the second note: it starts at 60's pitch and slides to 72's */
    v = fs_note_on(101, 72, 0);
    printf("glide start: inc %u (60: %u, 72: %u), step %d\n", (unsigned)v->glide_inc, (unsigned)inc60, (unsigned)inc72, (int)v->glide_step);
    CHECK(v->glide_step != 0, "second note: gliding");
    CHECK(v->glide_inc == inc60, "glide starts at the old note's pitch");
    run(5);
    printf("after 5 blocks: inc %u (between %u and %u)\n", (unsigned)v->glide_inc, (unsigned)inc60, (unsigned)inc72);
    CHECK(v->glide_inc > inc60 && v->glide_inc < inc72, "glide is part-way after 5 blocks");
    CHECK(v->glide_step != 0, "still gliding after 5 blocks");
    run(10);
    printf("after 15 blocks: inc %u, step %d\n", (unsigned)v->glide_inc, (int)v->glide_step);
    CHECK(v->glide_inc == inc72, "glide reaches the new note's pitch");
    CHECK(v->glide_step == 0, "glide done");
    /* gliding down: 72 -> 48 */
    v = fs_note_on(102, 48, 0);
    CHECK(v->glide_inc == inc72, "glide down starts at the old note's pitch");
    CHECK(v->glide_step < 0, "gliding down");
    run(12);
    CHECK(v->glide_inc == inc48 && v->glide_step == 0, "glide down reaches the new note");
    /* glide off: the next note jumps straight to its pitch */
    fs_keys_glide = 0;
    v = fs_note_on(103, 72, 0);
    CHECK(v->glide_step == 0, "glide off: no glide");
    run(1);
    /* a lane's glide: HEX (bank 1) uses the pattern's glide, not the keys' */
    fs_keys_glide = 0; fs_g.glide[0] = 8;
    v = fs_note_on(200, 60, 1);
    CHECK(v->glide_step == 0, "lane's first note: no glide");
    v = fs_note_on(201, 72, 1);
    CHECK(v->glide_step != 0 && v->glide_inc == inc60, "lane glides from its own previous note");
    /* the same note again: no glide even with glide on */
    fs_g.glide[0] = 8;
    v = fs_note_on(202, 72, 1);
    CHECK(v->glide_step == 0, "the same note: no glide");
    puts(fails ? "FAILED" : "all glide tests pass");
    return (int)fails;
}
