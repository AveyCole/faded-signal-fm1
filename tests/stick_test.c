/* SPDX-License-Identifier: GPL-3.0-only */
/* (3.9) The stick kit (fs_stick.h) against a FAT32 image (tests/mkfat32.py), USB stood in for: the disk's sectors
 * come from the file. Listing (long names, 8.3, litter skipped), the WAVs' formats, fragmented files (pieces kept,
 * too many refused), and the stream: a voice reading frames as the audio ISR does while the main loop refills,
 * at several speeds, with a hit again mid-file; every frame must be the file's.
 *   python3 tests/mkfat32.py build/host/stick.img && cc -o build/host/stick_test tests/stick_test.c && build/host/stick_test build/host/stick.img */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define FELUCCA_USBH 1
#define FELUCCA_UAC 0
static volatile uint32_t fm1_ms;
static void fm1_irq_off(void) {}
static void fm1_irq_on(void) {}
static FILE *disk;
static uint32_t reads;
/* the host driver's surface (usbh.c) */
enum { UH_TIMEOUT = -1, UH_ERR = -3, UH_NODEV = -5, UH_NOTMSC = -7 };
static uint8_t ep0buf[68];
static struct { uint8_t config, detached; } usb;
static int plugged = 1;
static uint32_t uh_le32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
static int uh_read(uint32_t lba, uint32_t n, uint8_t *buf)
{
    if (!plugged || n == 0 || n > 8) return -4;
    reads++;
    fseek(disk, (long)lba * 512, SEEK_SET);
    return fread(buf, 512, n, disk) == n ? 0 : -3;
}
static int uh_attach(uint8_t *b) { (void)b; return plugged ? 0 : UH_NODEV; }
static int uh_out(const uint8_t *p, uint32_t n) { (void)p; (void)n; return UH_ERR; }   /* (no phone here: phone_test.c) */
static int uh_in(uint8_t *p, uint32_t n) { (void)p; (void)n; return UH_ERR; }
#include "../firmware/src/mtp.h"
static uint32_t fm1_usbh_se0(void) { return !plugged; }
static void fm1_usbh_phy_on(void *p) { (void)p; }
static void fm1_usb_off(void) {}
static void usb_detach(void) { usb.detached = 1; }
static void usb_start(void) {}
#define DLY_N 32768u
static int16_t dly_l[DLY_N] __attribute__((aligned(32))), dly_r[DLY_N] __attribute__((aligned(32)));
#include "../firmware/src/fs_stick.h"
#define SS ((stk_t *)(void *)(dly_l + STK_ST))
/* the voices, as fs_groove.h keeps them: on, and where they read */
static uint32_t v_on[STK_ND], v_pos[STK_ND];
static uint32_t stk_voice_pos(uint32_t t) { return v_on[t] ? v_pos[t] : 0u; }
static void stk_voice_off(uint32_t t) { v_on[t] = 0; }

static uint32_t fails;
#define CHECK(c, m) do { if (!(c)) { printf("FAIL %s\n", m); fails++; } } while (0)
static int16_t want(uint32_t i, uint32_t ch, uint32_t seed)   /* mkfat32.py's ramp, mixed to mono */
{
    int32_t l = (int32_t)((i * 7u + seed) % 60000u) - 30000, r = (int32_t)((i * 7u + seed + 1000u) % 60000u) - 30000;
    return (int16_t)(ch == 2u ? (l + r) >> 1 : l);
}
static int find(const char *n) { uint32_t i; for (i = 0; i < SS->nf; i++) if (!strcmp(SS->f[i].name, n)) return (int)i + 1; return 0; }
static void service(uint32_t passes) { while (passes--) { fm1_ms += 400; stk_service(); } }
static void pick(uint32_t t, int f) { stk_trk = (uint8_t)t; SS->t[t].sel = (uint8_t)f; SS->sel_t = fm1_ms; service(2); }
/* play drum t from the top at speed inc (Q16), the main loop filling every `every` frames; frames checked */
static uint32_t play(uint32_t t, uint32_t inc, uint32_t every, uint32_t ch, uint32_t seed, uint32_t rehit_at)
{
    uint32_t ph = 0, n = SS->t[t].n, bad = 0, waits = 0, k = 0, hit2 = 0;
    stk_hit(t); v_on[t] = 1; v_pos[t] = 0;
    while (v_pos[t] + 1u < n) {
        int32_t a = stk_at(t, v_pos[t]);
        if (a == -(1 << 30)) waits++;
        else {
            if (a != want(v_pos[t], ch, seed)) bad++;
            ph += inc; v_pos[t] += ph >> 16; ph &= 0xFFFFu;
        }
        if (++k % every == 0u) stk_service();
        if (rehit_at && !hit2 && v_pos[t] >= rehit_at) { hit2 = 1; stk_hit(t); v_pos[t] = 0; ph = 0; }
        if (waits > 10000000u) break;
    }
    v_on[t] = 0;
    printf("  drum %u: %u frames at x%.2f, refill every %u: %u wrong, %u waits%s\n", (unsigned)t, (unsigned)n,
           inc / 65536.0, (unsigned)every, (unsigned)bad, (unsigned)waits, rehit_at ? " (hit again mid-way)" : "");
    return bad;
}
int main(int argc, char **argv)
{
    uint32_t i, ok = 1;
    int kick, snare, hat, frag, vfrag, eight;
    if (argc < 2 || !(disk = fopen(argv[1], "rb"))) { printf("usage: stick_test IMAGE\n"); return 2; }
    stk_host(1);
    CHECK(stk_on && usb.detached, "HOST: the device side off, the echo's lines the stick's");
    service(2);
    printf("mounted: FAT%s, %u WAVs:", SS->fat32 ? "32" : "16", (unsigned)SS->nf);
    for (i = 0; i < SS->nf; i++) printf(" [%s]", SS->f[i].name);
    printf("\n");
    CHECK(SS->st == 1u && SS->fat32, "a FAT32 stick behind an MBR is ready");
    kick = find("KICK LONG ONE"); snare = find("SNARE STEREO"); hat = find("HAT22K");
    frag = find("FRAG PAD"); vfrag = find("VERY FRAG"); eight = find("EIGHTBIT");
    CHECK(kick && snare && hat && frag && vfrag && eight, "long names (no .WAV, upper case) and an 8.3 one");
    CHECK(SS->nf == 6u, "README.TXT, the macOS ._ file and the deleted entry are not listed");
    pick(0, kick);
    CHECK(SS->t[0].ok && SS->t[0].n == 200000u && SS->t[0].rate == 44100u && SS->t[0].ch == 1u, "the kick: 200000 frames, 44.1 kHz mono");
    for (i = 0; i < STK_PRE; i++) if (stk_pre(0)[i] != want(i, 1, 1)) ok = 0;
    CHECK(ok, "its first 3072 frames held");
    pick(1, snare);
    CHECK(SS->t[1].ok && SS->t[1].ch == 2u && SS->t[1].n == 30000u, "stereo: 30000 frames (the LIST chunk skipped)");
    pick(2, hat);
    CHECK(SS->t[2].ok && SS->t[2].rate == 22050u, "22.05 kHz");
    pick(3, frag);
    printf("FRAG PAD: %u pieces\n", (unsigned)SS->t[3].nrun);
    CHECK(SS->t[3].ok && SS->t[3].nrun > 10u && SS->t[3].nrun <= STK_NRUN, "a fragmented file, its pieces kept");
    pick(4, vfrag);
    CHECK(!SS->t[4].ok && SS->t[4].err == 2u, "too many pieces: FRAG");
    pick(5, eight);
    CHECK(!SS->t[5].ok && SS->t[5].err == 1u, "8-bit: refused");
    { char s[12]; stk_trk = 5; stk_status(s); printf("status of drum 6: %s\n", s); CHECK(!strcmp(s, "NOT 16B"), "the screen says why"); }
    service(3);                                   /* idle: the rings fill ahead */
    CHECK(SS->t[0].wr == STK_PRE + STK_RING - 64u, "idle, the kick's ring is filled a lap ahead");
    printf("streaming:\n");
    CHECK(play(0, 65536, 64, 1, 1, 0) == 0, "the kick, every frame right (x1, refilled every 64 frames)");
    CHECK(play(0, 4 * 65536, 256, 1, 1, 0) == 0, "x4 (+2 octaves), refilled every 256");
    CHECK(play(0, 32768, 2000, 1, 1, 0) == 0, "x0.5, a slow main loop (every 2000 frames)");
    CHECK(play(0, 65536, 128, 1, 1, 50000) == 0, "hit again mid-file: from the top, right");
    CHECK(play(1, 65536, 64, 2, 5, 0) == 0, "stereo, mixed to mono, right");
    CHECK(play(3, 90000, 100, 1, 3, 0) == 0, "the fragmented file across its pieces");
    printf("%u sector reads\n", (unsigned)reads);
    plugged = 0; service(1);
    CHECK(SS->st == 0u && !SS->t[0].ok, "pulled out: nothing plays from it");
    { char s[12]; stk_trk = 0; stk_status(s); CHECK(!strcmp(s, "PWR HUB?"), "and the screen says so"); }
    plugged = 1; service(3);
    CHECK(SS->st == 1u && SS->nf == 6u, "plugged back in: listed again");
    stk_host(0);
    CHECK(!stk_on && !usb.detached, "DEVICE again: the computer's link back");
    for (i = 0; i < DLY_N; i++) if (dly_l[i] || dly_r[i]) { ok = 0; break; }
    CHECK(ok, "the echo's lines cleared for it");
    printf(fails ? "stick_test: %u FAILED\n" : "stick_test: ok\n", (unsigned)fails);
    return fails != 0;
}
