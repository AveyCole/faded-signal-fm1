/* SPDX-License-Identifier: GPL-3.0-only */
/* A kit image made by docs/kit.html (saved to build/host/kit.bin) against the firmware's own check (g_uk_check) */
#define main faded_main
#include "../firmware/src/faded.c"
#undef main
int main(void)
{
    FILE *f = fopen("build/host/kit.bin", "rb");
    size_t n;
    uint32_t t, i, fails = 0;
    if (!f) { puts("no build/host/kit.bin"); return 2; }
    n = fread(host_ukit, 1, sizeof host_ukit, f);
    fclose(f);
    g_uk_check();
    printf("page image %u B: ok %u, name \"%s\", rate %u\n", (unsigned)n, g_uk_ok, g_uk_name, g_uk.rate);
    if (!g_uk_ok || strcmp(g_uk_name, "MY KIT")) fails++;
    for (t = 0; t < 4u; t++) {
        const int16_t *d = (const int16_t *)(const void *)(host_ukit + UK_HDR + g_uk.s[t].off);
        int32_t pk = 0;
        for (i = 0; i < g_uk.s[t].len; i++) { int32_t v = d[i] < 0 ? -d[i] : d[i]; if (v > pk) pk = v; }
        printf("  %.3s: %u samples (%.2f s), peak %d\n", g_uk.s[t].name, (unsigned)g_uk.s[t].len, g_uk.s[t].len / 22050.0, (int)pk);
        if (t < 3u && (pk < 30000 || pk > 32000)) fails++;
        if (t == 3u && g_uk.s[t].len) fails++;
    }
    puts(fails ? "FAILED" : "the page's kit passes the firmware's check");
    return (int)fails;
}
