/* SPDX-License-Identifier: GPL-3.0-only */
/* The DX engine alone (fs_dx.h, MSFA's core), no Faded Signal after it: a patch, a note held then let go, to a WAV.
 * Output as MSFA's synth_unit makes its int16 (>> 13, clipped).
 *   cc -O2 -Ifirmware/src -Ifirmware/gen tests/dx_raw.c -o dx_raw && ./dx_raw PATCH NOTE OUT.wav */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#define FS_NV 8u
#include "fs_dx.h"

int main(int argc, char **argv)
{
    int pi = argc > 1 ? atoi(argv[1]) : 15, note = argc > 2 ? atoi(argv[2]) : 60, i, j;
    const char *out = argc > 3 ? argv[3] : "dx.wav";
    const int hold = 44100 * 5 / 2 / DX_N, total = 44100 * 4 / DX_N;
    FILE *f = fopen(out, "wb");
    int32_t buf[DX_N];
    uint32_t n = (uint32_t)total * DX_N, b;
    if (!f) return 1;
    b = n * 2u + 36u;
    fwrite("RIFF", 1, 4, f); fwrite(&b, 4, 1, f); fwrite("WAVEfmt ", 1, 8, f);
    { uint32_t x = 16; uint16_t fmt = 1, ch = 1, bits = 16, al = 2; uint32_t sr = 44100, br = 88200;
      fwrite(&x, 4, 1, f); fwrite(&fmt, 2, 1, f); fwrite(&ch, 2, 1, f); fwrite(&sr, 4, 1, f); fwrite(&br, 4, 1, f);
      fwrite(&al, 2, 1, f); fwrite(&bits, 2, 1, f); }
    fwrite("data", 1, 4, f); b = n * 2u; fwrite(&b, 4, 1, f);
    fs_dx_on(0, 0);
    for (i = 0; i < total; i++) {
        fs_dx_block(0, (uint32_t)pi, note, i >= hold, 0, 127, buf);
        for (j = 0; j < DX_N; j++) {
            int32_t v = buf[j] >> 4;             /* synth_unit: >> 4, then the clip, then >> 9 */
            int16_t s = v < -(1 << 24) ? (int16_t)-32768 : v >= (1 << 24) ? (int16_t)32767 : (int16_t)(v >> 9);
            fwrite(&s, 2, 1, f);
        }
    }
    fclose(f);
    printf("%s: patch %d (%s), note %d\n", out, pi, FS_DX_NAME[pi % FS_DX_N], note);
    return 0;
}
