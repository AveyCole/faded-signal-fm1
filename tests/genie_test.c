/* The Genie crash: opening the Genie while ALGORITHM sits on a chord map
 * (set.scale 18-25) faulted in gn_value row 2, which read SCALE[set.scale]
 * -- SCALE has only 18 entries. Fixed by using scale_name() (and eff_root()
 * for the HOME key), both bounds-safe and map-aware.
 *   cc -O1 -Wall -Wno-unused-function -DDINGHY_HOST -Ifirmware/hal -Ifirmware/src -Ifirmware/gen -o /tmp/genie_test tests/genie_test.c -lm */
#define main faded_main
#include "../firmware/src/faded.c"
#undef main
#include <stdio.h>
#include <string.h>
static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } } while (0)
int main(void)
{
    char v[24];
    chordbank_default();
    /* a named chord map in slot 0, IONIAN/D, all MAJ7 on the white keys */
    memcpy(chordbank.map[0].name, "MAJ7MAP", 7);
    chordbank.map[0].scale = 2; chordbank.map[0].root = 2;
    gn_init();
    gn.config.scale = GN_HOME;

    /* on a chord map: the SCALE row must show the map's name, not read SCALE[18] */
    set.scale = 18; set_apply();
    gn_value(2, v); printf("row2 on map: [%s]\n", v);
    CHECK(!strcmp(v, "HOME MAJ7MAP"));
    gn_value(3, v); printf("row3 on map: [%s]\n", v);
    CHECK(!strcmp(v, "D (HOME)"));

    /* on a built-in scale: still the scale name and the set key */
    set.scale = 2; set.root = 2; set_apply();
    gn_value(2, v); printf("row2 on scale: [%s]\n", v);
    CHECK(!strcmp(v, "HOME IONIAN"));
    gn_value(3, v); printf("row3 on scale: [%s]\n", v);
    CHECK(!strcmp(v, "D (HOME)"));

    /* every map slot 18..25, and every built-in scale 0..17, must not crash */
    {
        uint32_t s;
        for (s = 0; s < NSCALE + NCHORDMAP; s++) {
            set.scale = (uint8_t)s; set_apply();
            gn_value(2, v); gn_value(3, v);
            CHECK(v[0] != 0);
        }
    }
    printf(fails ? "genie_test: %d failed\n" : "genie_test: all passed\n", fails);
    return fails != 0;
}
