#define main faded_main
#include "../firmware/src/faded.c"
#undef main
#include <stdio.h>
static uint8_t tgt[16];
static uint32_t canary;
static const uint8_t *stream; static uint32_t stream_n, stream_i;
static int test_src(void) { return stream_i < stream_n ? stream[stream_i++] : -1; }
/* a literal run of 20 bytes into a 16-byte target: must fail cleanly, canary intact */
static const uint8_t over[] = { 19, 1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20 };
/* exact fit: a literal run of 16 into 16: must succeed */
static const uint8_t exact[] = { 15, 1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16 };
int main(void) {
    uint32_t fails = 0;
    uint8_t *d[1]; uint32_t len[1];
    /* overrun case */
    for (uint32_t i = 0; i < sizeof tgt; i++) tgt[i] = 0;
    canary = 0xDEADBEEFu;
    stream = over; stream_n = sizeof over; stream_i = 0;
    uk_src = test_src;
    d[0] = tgt; len[0] = sizeof tgt; uk_to(d, len, 1);
    int r = uk_run();
    if (r != -1) { printf("FAIL overrun: uk_run returned %d, want -1\n", r); fails++; }
    if (canary != 0xDEADBEEFu) { printf("FAIL overrun: canary clobbered 0x%08x\n", canary); fails++; }
    /* exact-fit case */
    for (uint32_t i = 0; i < sizeof tgt; i++) tgt[i] = 0;
    canary = 0xDEADBEEFu;
    stream = exact; stream_n = sizeof exact; stream_i = 0;
    uk_src = test_src;
    d[0] = tgt; len[0] = sizeof tgt; uk_to(d, len, 1);
    r = uk_run();
    if (r != 0) { printf("FAIL exact: uk_run returned %d, want 0\n", r); fails++; }
    if (tgt[15] != 16) { printf("FAIL exact: last byte %u, want 16\n", tgt[15]); fails++; }
    if (canary != 0xDEADBEEFu) { printf("FAIL exact: canary clobbered\n"); fails++; }
    printf(fails ? "%u ukover FAILs\n" : "all ukover tests pass\n", fails);
    return fails ? 1 : 0;
}
