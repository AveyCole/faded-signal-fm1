/* SPDX-License-Identifier: GPL-3.0-only */
/* (v2.8) names for the user's sounds and the songs: the backup protocol's 5 NAMES / 6 RENAME, blob 1 (v2.7's still
 * loads), and where they show */
#define main faded_main
#include "../firmware/src/faded.c"
#undef main
static uint32_t fails;
#define CHECK(c, m) do { if (!(c)) { printf("FAIL %s\n", m); fails++; } } while (0)
static uint8_t o[400];
static uint32_t ask(const uint8_t *p, uint32_t n) { return names_ext(p, n, o, 0); }
int main(void)
{
    char s[24];
    uint32_t w;
    /* v2.7's blob 1 (the sounds alone): loads, no names */
    memset(&user, 0, sizeof user); user.ver = USER_VER; user.used = 3; user.p[1][0] = 77;
    blob_save(1, &user, sizeof user);
    memset(&user, 0, sizeof user); set_load();
    CHECK(user.used == 3u && user.p[1][0] == 77u && !uname[0][0] && !sname[0][0], "v2.7 blob 1");
    preset_name(s, NPRESET + 1u); CHECK(!strcmp(s, "USER 2"), "no name: USER 2");
    /* RENAME a sound and a song (lower case: upper; past 12: cut; bad index: 1) */
    { const uint8_t r[] = {0x7D, 'D', 'Y', 6, 1, 1, 'd', 'u', 's', 't', 'y', ' ', 'k', 'e', 'y', 's'}; w = ask(r, sizeof r);
      CHECK(w == 3u && o[2] == 0u, "rename sound ok"); }
    { const uint8_t r[] = {0x7D, 'D', 'Y', 6, 0, 7, 'N', 'I', 'G', 'H', 'T', ' ', 'S', 'E', 'T', ' ', 'O', 'N', 'E'}; w = ask(r, sizeof r);
      CHECK(w == 3u && o[2] == 0u, "rename song ok"); }
    { const uint8_t r[] = {0x7D, 'D', 'Y', 6, 0, 8, 'X'}; w = ask(r, sizeof r); CHECK(o[2] == 1u, "song 9: no such"); }
    preset_name(s, NPRESET + 1u); CHECK(!strcmp(s, "DUSTY KEYS"), "the sound's name");
    CHECK(!memcmp(sname[7], "NIGHT SET ON", 12), "the song's name, 12 at most");
    /* NAMES */
    { const uint8_t r[] = {0x7D, 'D', 'Y', 5}; w = ask(r, sizeof r);
      CHECK(w == 16u * 13u, "16 entries");
      CHECK(o[8 * 13 + 13] == 1u && !memcmp(o + 8 * 13 + 14, "DUSTY KEYS", 10), "sound 2 used and named");
      CHECK(!memcmp(o + 7 * 13 + 1, "NIGHT SET ON", 12), "song 8 named"); }
    /* saved with blob 1, back after a power-off */
    user_blob_save(); memset(uname, 0, sizeof uname); memset(sname, 0, sizeof sname); user.used = 0; set_load();
    CHECK(user.used == 3u && !strcmp(uname[1], "DUSTY KEYS") && !memcmp(sname[7], "NIGHT SET ON", 12), "kept in blob 1");
    puts(fails ? "FAILED" : "all name tests pass");
    return (int)fails;
}
