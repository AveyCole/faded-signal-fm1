/* SPDX-License-Identifier: GPL-3.0-only */
/* (3.9) An Android phone as the stick kit's source (fs_stick.h + mtp.h), the phone stood in for at the bulk
 * pipe: it answers MTP commands with containers cut into 64-byte packets (a zero-length one after a container
 * that ends on a packet's edge), as a phone does at full speed. Its storage: a few folders at the top, one "fm1"
 * with two WAVs, a text file and a hidden ._ WAV, and a WAV outside it. The WAVs are streamed and checked frame
 * by frame; then a phone with no FM1 folder, a locked one, and one not in File transfer.
 *   cc -o build/host/phone_test tests/phone_test.c && build/host/phone_test */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define FELUCCA_USBH 1
#define FELUCCA_UAC 0
static volatile uint32_t fm1_ms;
static void fm1_irq_off(void) {}
static void fm1_irq_on(void) {}
enum { UH_TIMEOUT = -1, UH_ERR = -3, UH_NODEV = -5, UH_NOTMSC = -7 };
static uint8_t ep0buf[68];
static struct { uint8_t config, detached; } usb;
static int plugged = 1, phone_mode = 1;         /* 1 File transfer, 0 charging only (no MTP interface) */
static int locked;
static uint32_t uh_le32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
static int uh_read(uint32_t lba, uint32_t n, uint8_t *buf) { (void)lba; (void)n; (void)buf; return UH_ERR; }   /* (no disk) */
static uint32_t fm1_usbh_se0(void) { return !plugged; }
static void fm1_usbh_phy_on(void *p) { (void)p; }
static void fm1_usb_off(void) {}
static void usb_detach(void) { usb.detached = 1; }
static void usb_start(void) {}

/* ---- the phone */
typedef struct { uint32_t h, parent, fmt; const char *name; uint8_t *data; uint32_t size; } obj_t;
static obj_t ob[32];
static uint32_t nob, session, partial_reads, zlps;
static uint8_t q[1 << 16];                      /* what the phone has to send: packets, each its length first */
static uint32_t qh, qt;
static uint8_t *wav(uint32_t n, uint32_t ch, uint32_t rate, uint32_t seed, uint32_t *size)
{
    uint32_t i, c, ds = n * ch * 2u, sz = 44u + 10u + ds;
    uint8_t *b = calloc(1, sz), *p;
    memcpy(b, "RIFF", 4); *(uint32_t *)(b + 4) = sz - 8u; memcpy(b + 8, "WAVEfmt ", 8); *(uint32_t *)(b + 16) = 16;
    *(uint16_t *)(b + 20) = 1; *(uint16_t *)(b + 22) = (uint16_t)ch; *(uint32_t *)(b + 24) = rate;
    *(uint32_t *)(b + 28) = rate * ch * 2u; *(uint16_t *)(b + 32) = (uint16_t)(ch * 2u); *(uint16_t *)(b + 34) = 16;
    memcpy(b + 36, "LIST", 4); *(uint32_t *)(b + 40) = 2; memcpy(b + 46, "data", 4); *(uint32_t *)(b + 50) = ds;
    p = b + 54;
    for (i = 0; i < n; i++)
        for (c = 0; c < ch; c++, p += 2) *(int16_t *)p = (int16_t)((int32_t)((i * 7u + seed + c * 1000u) % 60000u) - 30000);
    *size = sz;
    return b;
}
static void add(uint32_t parent, uint32_t fmt, const char *name, uint8_t *data, uint32_t size)
{
    obj_t *o = &ob[nob++];
    o->h = 0x100u + nob; o->parent = parent; o->fmt = fmt; o->name = name; o->data = data; o->size = size;
}
static void send(const uint8_t *c, uint32_t len)   /* a container, in packets */
{
    uint32_t o = 0, n;
    do {
        n = len - o > 64u ? 64u : len - o;
        q[qt++] = (uint8_t)n; memcpy(q + qt, c + o, n); qt += n; o += n;
        if (n == 0u) zlps++;
    } while (n == 64u || (o < len));
    (void)0;
}
static uint8_t cont[1 << 17];
static void reply(uint32_t type, uint32_t code, uint32_t tid, const uint8_t *pay, uint32_t n, uint32_t np, uint32_t p1)
{
    uint32_t len = 12u + (type == 2u ? n : 4u * np);
    *(uint32_t *)cont = len; *(uint16_t *)(cont + 4) = (uint16_t)type; *(uint16_t *)(cont + 6) = (uint16_t)code;
    *(uint32_t *)(cont + 8) = tid;
    if (type == 2u) memcpy(cont + 12, pay, n); else if (np) *(uint32_t *)(cont + 12) = p1;
    send(cont, len);
}
static uint8_t pay[1 << 16];
static int uh_out(const uint8_t *p, uint32_t len)
{
    uint32_t op = p[6] | p[7] << 8, tid = uh_le32(p + 8), a = uh_le32(p + 12), b = uh_le32(p + 16), c = uh_le32(p + 20), n = 0, i, k;
    (void)len;
    if (!plugged) return UH_TIMEOUT;
    if (op == 0x1002) { reply(3, session ? 0x201E : 0x2001, tid, 0, 0, 0, 0); session = 1; return 0; }
    if (!session) { reply(3, 0x2003, tid, 0, 0, 0, 0); return 0; }
    if (op == 0x1004) {
        *(uint32_t *)pay = locked ? 0u : 1u; *(uint32_t *)(pay + 4) = 0x10001u;
        reply(2, op, tid, pay, locked ? 4u : 8u, 0, 0); reply(3, 0x2001, tid, 0, 0, 0, 0); return 0;
    }
    if (op == 0x1007) {
        for (i = 0, k = 0; i < nob; i++) if (ob[i].parent == (c == 0xFFFFFFFFu ? 0u : c)) { *(uint32_t *)(pay + 4 + 4 * k) = ob[i].h; k++; }
        *(uint32_t *)pay = k;
        if (a != 0x10001u) { reply(3, 0x2008, tid, 0, 0, 0, 0); return 0; }   /* InvalidStorageID: no data */
        (void)b;
        reply(2, op, tid, pay, 4u + 4u * k, 0, 0); reply(3, 0x2001, tid, 0, 0, 0, 0); return 0;
    }
    for (i = 0; i < nob && ob[i].h != a; i++) {}
    if (i == nob) { reply(3, 0x2009, tid, 0, 0, 0, 0); return 0; }   /* InvalidObjectHandle */
    if (op == 0x1008) {
        const char *s = ob[i].name;
        memset(pay, 0, 52);
        *(uint32_t *)pay = 0x10001u; *(uint16_t *)(pay + 4) = (uint16_t)ob[i].fmt; *(uint32_t *)(pay + 8) = ob[i].size;
        *(uint32_t *)(pay + 38) = ob[i].parent;
        n = 52; pay[n++] = (uint8_t)(strlen(s) + 1u);
        for (k = 0; k <= strlen(s); k++) { pay[n++] = (uint8_t)s[k]; pay[n++] = 0; }
        pay[n++] = 0; pay[n++] = 0; pay[n++] = 0;     /* dates, keywords: empty */
        reply(2, op, tid, pay, n, 0, 0); reply(3, 0x2001, tid, 0, 0, 0, 0); return 0;
    }
    if (op == 0x101B) {
        partial_reads++;
        n = b >= ob[i].size ? 0u : ob[i].size - b < c ? ob[i].size - b : c;
        reply(2, op, tid, ob[i].data + b, n, 0, 0); reply(3, 0x2001, tid, 0, 0, 1, n); return 0;
    }
    reply(3, 0x2005, tid, 0, 0, 0, 0);          /* OperationNotSupported */
    return 0;
}
static int uh_in(uint8_t *p, uint32_t len)      /* as usbh.c's: packets until a short one, or len */
{
    uint32_t got = 0, n, m;
    for (;;) {
        if (qh >= qt) return got ? (int)got : UH_TIMEOUT;
        n = q[qh++];
        m = n > len - got ? len - got : n;
        memcpy(p + got, q + qh, m); qh += n; got += m;
        if (qh >= qt) qh = qt = 0;
        if (n < 64u || got >= len) return (int)got;
    }
}
#include "../firmware/src/mtp.h"
static int uh_attach(uint8_t *b)
{
    int r;
    (void)b;
    if (!plugged) return UH_NODEV;
    qh = qt = 0; session = 0;                   /* (the bus reset: a new session) */
    if (!phone_mode) return UH_NOTMSC;
    r = mtp_open();
    return r ? r : 1;
}
#define DLY_N 32768u
static int16_t dly_l[DLY_N] __attribute__((aligned(32))), dly_r[DLY_N] __attribute__((aligned(32)));
#include "../firmware/src/fs_stick.h"
#define SS ((stk_t *)(void *)(dly_l + STK_ST))
static uint32_t v_on[STK_ND], v_pos[STK_ND];
static uint32_t stk_voice_pos(uint32_t t) { return v_on[t] ? v_pos[t] : 0u; }
static void stk_voice_off(uint32_t t) { v_on[t] = 0; }

static uint32_t fails;
#define CHECK(c, m) do { if (!(c)) { printf("FAIL %s\n", m); fails++; } } while (0)
static int16_t want(uint32_t i, uint32_t ch, uint32_t seed)
{
    int32_t l = (int32_t)((i * 7u + seed) % 60000u) - 30000, r = (int32_t)((i * 7u + seed + 1000u) % 60000u) - 30000;
    return (int16_t)(ch == 2u ? (l + r) >> 1 : l);
}
static int find(const char *n) { uint32_t i; for (i = 0; i < SS->nf; i++) if (!strcmp(SS->f[i].name, n)) return (int)i + 1; return 0; }
static void service(uint32_t passes) { while (passes--) { fm1_ms += 3100; stk_service(); } }
static void pick(uint32_t t, int f) { stk_trk = (uint8_t)t; SS->t[t].sel = (uint8_t)f; SS->sel_t = fm1_ms; fm1_ms += 400; stk_service(); }
static uint32_t play(uint32_t t, uint32_t inc, uint32_t every, uint32_t ch, uint32_t seed)
{
    uint32_t ph = 0, n = SS->t[t].n, bad = 0, waits = 0, k = 0;
    stk_hit(t); v_on[t] = 1; v_pos[t] = 0;
    while (v_pos[t] + 1u < n) {
        int32_t a = stk_at(t, v_pos[t]);
        if (a == -(1 << 30)) waits++;
        else { if (a != want(v_pos[t], ch, seed)) bad++; ph += inc; v_pos[t] += ph >> 16; ph &= 0xFFFFu; }
        if (++k % every == 0u) stk_service();
        if (waits > 10000000u) break;
    }
    v_on[t] = 0;
    printf("  drum %u: %u frames at x%.2f: %u wrong, %u waits\n", (unsigned)t, (unsigned)n, inc / 65536.0, (unsigned)bad, (unsigned)waits);
    return bad;
}
static void status(const char *w, const char *m) { char s[12]; stk_status(s); printf("  screen: %s\n", s); CHECK(!strcmp(s, w), m); }
int main(void)
{
    uint32_t sz, i, fm1 = 0;
    uint8_t *k, *sn, *o;
    char *fill[9];
    for (i = 0; i < 9u; i++) { fill[i] = malloc(12); sprintf(fill[i], "Folder%u", (unsigned)i); add(0, 0x3001, fill[i], 0, 0); }
    add(0, 0x3001, "Music", 0, 0);
    add(0, 0x3001, "fm1", 0, 0); fm1 = ob[nob - 1].h;
    o = wav(1000, 1, 44100, 2, &sz); add(0, 0x3008, "outside.wav", o, sz);   /* 12 at the top: a list on a packet's edge */
    k = wav(200000, 1, 44100, 1, &sz); add(fm1, 0x3008, "Kick Long One.wav", k, sz);
    sn = wav(30000, 2, 48000, 5, &sz); add(fm1, 0x3008, "snare stereo.WAV", sn, sz);
    add(fm1, 0x3004, "notes.txt", (uint8_t *)"hello", 5);
    add(fm1, 0x3008, "._Kick Long One.wav", k, 4096);
    add(fm1, 0x3001, "sub", 0, 0);

    stk_host(1);
    service(1);
    printf("phone: %u WAVs:", (unsigned)SS->nf);
    for (i = 0; i < SS->nf; i++) printf(" [%s]", SS->f[i].name);
    printf(" (%u zero-length packets so far)\n", (unsigned)zlps);
    CHECK(SS->st == 1u && SS->mtp, "a phone in File transfer: ready");
    CHECK(SS->nf == 2u && find("KICK LONG ONE") && find("SNARE STEREO"), "FM1's two WAVs (any case), nothing else");
    CHECK(zlps > 0u, "a container on a packet's edge was read with its zero-length packet");
    pick(0, find("KICK LONG ONE"));
    CHECK(SS->t[0].ok && SS->t[0].n == 200000u && SS->t[0].nrun == 1u, "the kick on drum 1, read by offset");
    pick(1, find("SNARE STEREO"));
    CHECK(SS->t[1].ok && SS->t[1].ch == 2u && SS->t[1].rate == 48000u, "the stereo 48 kHz snare");
    printf("streaming:\n");
    CHECK(play(0, 65536, 64, 1, 1) == 0, "the kick from the phone, every frame right");
    CHECK(play(0, 3 * 65536, 300, 1, 1) == 0, "x3");
    CHECK(play(1, 65536, 64, 2, 5) == 0, "the snare, mixed to mono, right");
    printf("%u partial reads\n", (unsigned)partial_reads);

    plugged = 0; stk_service();
    CHECK(SS->st == 0u && !SS->t[0].ok, "unplugged: nothing plays from it");
    status("PWR HUB?", "and the screen says so");
    phone_mode = 0; plugged = 1; service(1);
    status("XFER ON?", "charging only: the screen asks for File transfer");
    phone_mode = 1; service(1);
    CHECK(SS->st == 1u && SS->nf == 2u, "File transfer picked: listed, without a replug");
    plugged = 0; stk_service(); plugged = 1; locked = 1; service(1);
    status("UNLOCK", "a locked phone shows no storage: the screen says so");
    locked = 0; service(1);
    CHECK(SS->st == 1u, "unlocked: listed");
    plugged = 0; stk_service(); plugged = 1; ob[10].name = "Samples"; service(1);
    status("NO FM1", "no FM1 folder: the screen says so");
    ob[10].name = "FM1"; service(1);
    CHECK(SS->st == 1u && SS->nf == 2u, "the folder made: listed");
    stk_host(0);
    CHECK(!stk_on && !usb.detached, "DEVICE again");
    printf(fails ? "phone_test: %u FAILED\n" : "phone_test: ok\n", (unsigned)fails);
    return fails != 0;
}
