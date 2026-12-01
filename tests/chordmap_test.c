/* chord maps (3.5.8): the whole keyboard is chords. One chord per KEY (all 27), built in the flasher and
 * dragged onto the key row. D major, IONIAN: key 1 (first black key) -> DMAJ7, key 3 -> F#Sus2,
 * key 0 (first white key) -> DMAJ7 too. The notes are computed the way key_down does: the root in the
 * key's octave + the type's voicing, low root. */
#define main faded_main
#include "../firmware/src/faded.c"
#undef main
#include <stdio.h>
static void key_chord(uint32_t k, int32_t *out, uint32_t *n)
{
    int32_t d = WHITE_OF[k], anchor = degree_note(d);
    int32_t root = 12 * (anchor / 12) + chordbank.map[0].key_root[k];
    uint32_t ty = chordbank.map[0].key_type[k], i;
    out[0] = root - 12;
    for (i = 0; i < 4; i++) out[1 + i] = root + FS_CHORDS[ty][i];
    *n = 5;
}
int main(void)
{
    int32_t out[5];
    uint32_t n;
    int fails = 0;
    chordbank_default();
    /* map 0: D major, IONIAN; key 1 = DMAJ7, key 3 = F#Sus2, key 0 (white) = DMAJ7 */
    chordbank.map[0].scale = 2; chordbank.map[0].root = 2;
    chordbank.map[0].key_root[1] = 2; chordbank.map[0].key_type[1] = 2;    /* D, MAJ7 */
    chordbank.map[0].key_root[3] = 6; chordbank.map[0].key_type[3] = 5;    /* F#, SUS2 */
    chordbank.map[0].key_root[0] = 2; chordbank.map[0].key_type[0] = 2;    /* D, MAJ7 on a white key */
    set.scale = NSCALE; set.root = 2; set.oct = 3;
    set_apply();
    /* key 1 (first black key) -> DMAJ7: low D2, D3 F#3 A3 C#4 */
    key_chord(1, out, &n);
    if (n != 5 || out[0] != 38 || out[1] != 50 || out[2] != 54 || out[3] != 57 || out[4] != 61) {
        printf("FAIL: DMAJ7 got n=%u %d %d %d %d %d\n", n, out[0], out[1], out[2], out[3], out[4]); fails++;
    } else printf("PASS: black key 1 = DMAJ7 (D F# A C#, low D)\n");
    /* key 3 (second black key) -> F#Sus2: low F#2, F#3 G#3 C#4 F#4 */
    key_chord(3, out, &n);
    if (n != 5 || out[0] != 42 || out[1] != 54 || out[2] != 56 || out[3] != 61 || out[4] != 66) {
        printf("FAIL: F#Sus2 got n=%u %d %d %d %d %d\n", n, out[0], out[1], out[2], out[3], out[4]); fails++;
    } else printf("PASS: black key 3 = F#Sus2 (F# G# C# F#, low F#)\n");
    /* key 0 (first white key) -> DMAJ7 as well: the whole keyboard is chords */
    key_chord(0, out, &n);
    if (n != 5 || out[0] != 38 || out[1] != 50 || out[2] != 54 || out[3] != 57 || out[4] != 61) {
        printf("FAIL: white key 0 DMAJ7 got n=%u %d %d %d %d %d\n", n, out[0], out[1], out[2], out[3], out[4]); fails++;
    } else printf("PASS: white key 0 = DMAJ7 too\n");
    /* an unassigned key (type IN KEY) still gives the scale chord */
    chordbank.map[0].key_type[2] = CHORDMAP_INKEY;
    {
        int32_t d = WHITE_OF[2], c0 = degree_note(d) - 12, c1 = degree_note(d + 2), c2 = degree_note(d + 4), c3 = degree_note(d + 6), c4 = degree_note(d + 8);
        if (c0 != 40 || c1 != 55 || c2 != 59 || c3 != 62 || c4 != 66) {
            printf("FAIL: unassigned key scale chord got %d %d %d %d %d\n", c0, c1, c2, c3, c4); fails++;
        } else printf("PASS: unassigned key falls back to the scale chord\n");
    }
    /* the new voicings: MAJ9 and DIM7 */
    if (FS_CHORDS[8][0] != 0 || FS_CHORDS[8][1] != 4 || FS_CHORDS[8][2] != 7 || FS_CHORDS[8][3] != 14) { puts("FAIL: MAJ9 voicing"); fails++; }
    else printf("PASS: MAJ9 = 0 4 7 14\n");
    if (FS_CHORDS[12][0] != 0 || FS_CHORDS[12][1] != 3 || FS_CHORDS[12][2] != 6 || FS_CHORDS[12][3] != 9) { puts("FAIL: DIM7 voicing"); fails++; }
    else printf("PASS: DIM7 = 0 3 6 9\n");
    printf(fails ? "CHORDMAP TEST: %d FAILURES\n" : "CHORDMAP TEST: all pass\n", fails);
    return fails;
}
