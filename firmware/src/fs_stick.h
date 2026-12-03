/* SPDX-License-Identifier: GPL-3.0-only */
/* (3.9) The stick kit: WAV files from a USB stick or SD card reader on the six drum tracks, streamed while they
 * play, any length. GLOBAL's third set (SEL): USB DEVICE / HOST, then a file for the drum the GROOVE page has
 * selected. A drum with a file plays it whatever the kit (PITCH DECAY COLOR SHAPE as the user kit's samples).
 *
 * USB as a host is usb.c's usbh.c; this is the main loop's side (the disk, FAT16/32, the WAVs) and the audio
 * ISR's (g_trigger_drum, g_tick in fs_groove.h). Its memory is the tape echo's two lines (128 KiB, fs_dsp.h):
 * the echo is off while USB is a host, and its lines are cleared on the way back.
 *   dly_l: each drum's first STK_PRE frames (they play at once), the read buffer, this state, drums 0-1's rings
 *   dly_r: drums 2-5's rings
 * A ring holds STK_RING frames ahead of the voice; the main loop keeps it filled (stk_service). Frame f of a
 * file sits at pre[f] below STK_PRE, at ring[f % STK_RING] above, and plays once f < wr (the ISR waits for it).
 * Files: 16-bit PCM, mono or stereo (mixed to mono), 8..48 kHz, in the disk's top folder; a file in more than
 * STK_NRUN pieces is refused (FRAG). Nothing is kept over a power-off: USB starts as a DEVICE every time.
 * An Android phone works too (MTP, mtp.h), in "File transfer": the WAVs in a folder named FM1 at the top of
 * its storage. A phone's file is read by its offset, so it has one "piece" and is never FRAG. */
#if FELUCCA_USBH && !defined(DINGHY_HOST)
#define STK 1
#else
#define STK 0
#endif
static volatile uint8_t stk_on;                 /* USB is a host: the echo's lines are the stick's */
#define G_DV_STK 16u                            /* (fs_groove.h) a drum voice playing a stick file */
#define STK_ND 6u                               /* the drums (fs_groove.h G_ND, checked there) */

#if STK
#define STK_PRE 3072u                           /* frames held from each file's start (70 ms at 44.1 kHz) */
#define STK_RING 4096u                          /* frames streamed ahead (93 ms) */
#define STK_NRUN 24u                            /* a file's contiguous pieces */
#define STK_NF 48u                              /* WAVs listed */
#define STK_SCR (STK_ND * STK_PRE)                /* dly_l, in int16: the read buffer (4 KiB) */
#define STK_ST (STK_SCR + 2048u)                /*                    the state (6 KiB) */
#define STK_R01 (STK_ST + 3072u)                /*                    drums 0-1's rings */
_Static_assert(STK_R01 + 2u * STK_RING <= DLY_N && 4u * STK_RING <= DLY_N, "the stick kit fits the echo's lines");
typedef struct { uint32_t lba, n; } stk_run_t;  /* sectors */
typedef struct {
    volatile uint32_t wr;                       /* frames [0, wr) are there (the ISR moves it back on a new hit) */
    volatile uint32_t gen;                      /* hits (the ISR counts them) */
    volatile uint8_t ok;                        /* ready to play */
    uint8_t ch, file, sel, nrun, err;           /* file / sel: loaded / wanted, 1-based (0 none) */
    uint32_t h;                                 /* a phone's: the file's object handle */
    uint32_t n, rate, data_off;                 /* frames, Hz, the samples' first byte in the file */
    stk_run_t run[STK_NRUN];
} stk_trk_t;
typedef struct { char name[16]; uint32_t clus, size; } stk_file_t;
typedef struct {
    stk_trk_t t[STK_ND];
    stk_file_t f[STK_NF];
    uint8_t sec[512];                           /* the FAT's sector, cached */
    uint32_t sec_lba;
    uint32_t nf, sel_t, poll_t;
    uint32_t fat_lba, data_lba, root, root_n, nclus, spc;   /* root: FAT32 its cluster, FAT16 its first sector */
    uint8_t st, fat32, lost, mtp;               /* st: 0 waiting for a disk, 1 ready, 2 a disk we cannot read; mtp a phone */
    uint8_t why;                                /* st 2: what (STK_W_*) */
} stk_t;
_Static_assert(sizeof(stk_t) <= 6144u, "the stick's state fits its place");
enum { STK_W_USB = 1, STK_W_DISK, STK_W_FAT, STK_W_NOTMSC, STK_W_LOCK, STK_W_NODIR };   /* (from NOTMSC on: tried again) */
#define S ((stk_t *)(void *)(dly_l + STK_ST))
#define STK_BUF ((uint8_t *)(void *)(dly_l + STK_SCR))
static int16_t *stk_pre(uint32_t t) { return dly_l + t * STK_PRE; }
static int16_t *stk_ring(uint32_t t) { return t < 2u ? dly_l + STK_R01 + t * STK_RING : dly_r + (t - 2u) * STK_RING; }
static uint8_t stk_trk = 0;                     /* the drum the FILE knob sets (the GROOVE page's, when a drum) */

/* ---- the audio ISR's side */
static int stk_ready(uint32_t t) { return stk_on && t < STK_ND && S->t[t].ok && S->t[t].n > 1u; }
static void stk_hit(uint32_t t)                 /* (g_trigger_drum) from the top: keep what the ring holds if it can */
{
    stk_trk_t *k = &S->t[t];
    uint32_t pre = k->n < STK_PRE ? k->n : STK_PRE;
    k->gen++;
    if (k->wr > pre + STK_RING) k->wr = pre;    /* the ring went on past its first lap: start it again */
}
/* frame i, or -1 << 30 when it is not there yet */
static int32_t stk_at(uint32_t t, uint32_t i)
{
    if (i < STK_PRE) return stk_pre(t)[i];
    if (i >= S->t[t].wr) return -(1 << 30);
    return stk_ring(t)[i & (STK_RING - 1u)];
}

/* ---- the main loop's: the voice (fs_groove.h has them) */
static uint32_t stk_voice_pos(uint32_t t);      /* the frame a drum's stick voice reads, 0 when it is not one */
static void stk_voice_off(uint32_t t);

static uint16_t stk_le16(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }

/* ---- FAT16 / FAT32, read only */
static int stk_sector(uint32_t lba)             /* the cached sector (S->sec) */
{
    if (S->sec_lba == lba) return 0;
    S->sec_lba = 0xFFFFFFFFu;
    if (uh_read(lba, 1, STK_BUF) != 0) return -1;
    memcpy(S->sec, STK_BUF, 512);
    S->sec_lba = lba;
    return 0;
}
static uint32_t stk_next(uint32_t c)            /* the cluster after c; >= 0x0FFFFFF8 the end, 0 an error */
{
    uint32_t v;
    if (S->fat32) {
        if (stk_sector(S->fat_lba + (c >> 7))) return 0;
        v = uh_le32(S->sec + (c & 127u) * 4u) & 0x0FFFFFFFu;
        return v;
    }
    if (stk_sector(S->fat_lba + (c >> 8))) return 0;
    v = stk_le16(S->sec + (c & 255u) * 2u);
    return v >= 0xFFF8u ? 0x0FFFFFFFu : v;
}
static uint32_t stk_clus_lba(uint32_t c) { return S->data_lba + (c - 2u) * S->spc; }
static int stk_clus_ok(uint32_t c) { return c >= 2u && c < S->nclus + 2u; }

static int stk_mount(void)
{
    uint8_t *b = STK_BUF;
    uint32_t vol = 0, rsv, nfat, rootent, tot, fsz, rootsec, i;
    if (uh_read(0, 1, b)) return -1;
    if (b[510] != 0x55u || b[511] != 0xAAu) return -2;
    if (!((b[0] == 0xEBu || b[0] == 0xE9u) && stk_le16(b + 11) == 512u && b[13])) {   /* not a volume: a partition table */
        for (i = 0; i < 4u; i++) {
            const uint8_t *p = b + 446u + i * 16u;
            if ((p[4] == 0x0Bu || p[4] == 0x0Cu || p[4] == 0x0Eu || p[4] == 0x06u || p[4] == 0x04u) && uh_le32(p + 8)) {
                vol = uh_le32(p + 8);
                break;
            }
        }
        if (!vol) return -3;
        if (uh_read(vol, 1, b)) return -1;
    }
    if (stk_le16(b + 11) != 512u || !b[13] || !b[16]) return -4;
    S->spc = b[13];
    rsv = stk_le16(b + 14);
    nfat = b[16];
    rootent = stk_le16(b + 17);
    tot = stk_le16(b + 19) ? stk_le16(b + 19) : uh_le32(b + 32);
    fsz = stk_le16(b + 22) ? stk_le16(b + 22) : uh_le32(b + 36);
    rootsec = (rootent * 32u + 511u) / 512u;
    S->fat_lba = vol + rsv;
    S->data_lba = S->fat_lba + nfat * fsz + rootsec;
    if (tot <= rsv + nfat * fsz + rootsec) return -4;
    S->nclus = (tot - rsv - nfat * fsz - rootsec) / S->spc;
    if (S->nclus < 4085u) return -5;            /* FAT12: a floppy's */
    S->fat32 = S->nclus >= 65525u;
    if (S->fat32) { S->root = uh_le32(b + 44); S->root_n = 0; }
    else { S->root = S->fat_lba + nfat * fsz; S->root_n = rootsec; }
    S->sec_lba = 0xFFFFFFFFu;
    return 0;
}

static char stk_up(uint32_t c) { return c >= 'a' && c <= 'z' ? (char)(c - 32u) : c >= 32u && c < 127u ? (char)c : '_'; }
static void stk_list(void)                      /* the top folder's WAVs, in S->f */
{
    static const uint8_t LFN_AT[13] = {1, 3, 5, 7, 9, 14, 16, 18, 20, 22, 24, 28, 30};
    char lfn[32];
    uint32_t c = S->root, sec = 0, e, i, n, lfn_ok = 0, guard = 0;
    S->nf = 0;
    for (;;) {
        uint32_t lba;
        if (S->fat32) {
            if (!stk_clus_ok(c)) return;
            lba = stk_clus_lba(c) + sec;
        } else {
            if (sec >= S->root_n) return;
            lba = S->root + sec;
        }
        if (uh_read(lba, 1, STK_BUF)) return;
        for (e = 0; e < 16u; e++) {
            const uint8_t *d = STK_BUF + e * 32u;
            if (d[0] == 0) return;              /* the folder's end */
            if (d[0] == 0xE5u) { lfn_ok = 0; continue; }
            if (d[11] == 0x0Fu) {               /* a long name's piece: 13 characters (ASCII kept) */
                uint32_t q = ((d[0] & 0x1Fu) - 1u) * 13u;
                if (d[0] & 0x40u) { for (i = 0; i < 32u; i++) lfn[i] = 0; lfn_ok = 1; }
                for (i = 0; i < 13u && q + i < 31u; i++) {
                    uint32_t ch = stk_le16(d + LFN_AT[i]);
                    if (ch == 0 || ch == 0xFFFFu) break;
                    lfn[q + i] = stk_up(ch < 128u ? ch : '_');
                }
                continue;
            }
            if ((d[11] & 0x18u) || d[8] != 'W' || d[9] != 'A' || d[10] != 'V' || d[0] == '.' ||
                (lfn_ok && lfn[0] == '.') || S->nf >= STK_NF) { lfn_ok = 0; continue; }
            {
                stk_file_t *f = &S->f[S->nf];
                f->clus = (uint32_t)stk_le16(d + 26) | (S->fat32 ? (uint32_t)stk_le16(d + 20) << 16 : 0u);
                f->size = uh_le32(d + 28);
                n = 0;
                if (lfn_ok && lfn[0]) {         /* the long name, without ".WAV" (cut after that) */
                    for (i = 0; lfn[i]; i++) {}
                    if (i >= 4u && lfn[i - 4u] == '.' && lfn[i - 3u] == 'W') lfn[i - 4u] = 0;
                    for (i = 0; lfn[i] && n < 15u; i++) f->name[n++] = lfn[i];
                } else
                    for (i = 0; i < 8u && d[i] != ' '; i++) f->name[n++] = stk_up(d[i]);
                f->name[n] = 0;
                if (f->size > 44u && stk_clus_ok(f->clus)) S->nf++;
            }
            lfn_ok = 0;
        }
        if (++sec >= S->spc && S->fat32) {
            sec = 0;
            c = stk_next(c);
            if (++guard > 256u) return;
        }
    }
}

/* ---- a phone (MTP): the top of each storage for a folder FM1, its WAVs listed. < 0: none (S->why says) */
#if FELUCCA_USBH
static int stk_name_is(const uint8_t *s16, uint32_t n, const char *w)   /* an MTP string (UTF-16) == w, any case */
{
    uint32_t i;
    for (i = 0; w[i]; i++) if (i >= n || stk_up(stk_le16(s16 + 2u * i)) != w[i]) return 0;
    return i + 1u == n;                         /* (n counts the closing 0) */
}
static uint32_t stk_mtp_handles(uint32_t store, uint32_t parent)   /* into S->sec (<= 128), how many */
{
    uint32_t n = 0, c;
    if (mtp_tx(MTP_HANDLES, 3, store, 0, parent, STK_BUF, 4096u, &n) != MTP_OK || n < 4u) return 0;
    c = uh_le32(STK_BUF);
    if (c > (n - 4u) / 4u) c = (n - 4u) / 4u;
    if (c > 128u) c = 128u;
    memcpy(S->sec, STK_BUF + 4, c * 4u);
    S->sec_lba = 0xFFFFFFFFu;
    return c;
}
static int stk_mtp_list(void)
{
    uint32_t ids[4], ns = 0, si, c, i, j, n, dir = 0, store = 0, fmt, size, len;
    S->nf = 0; S->why = 0;
    if (mtp_tx(MTP_STORAGE_IDS, 0, 0, 0, 0, STK_BUF, 4096u, &n) != MTP_OK || n < 4u) return -1;
    ns = uh_le32(STK_BUF);
    if (ns > 4u) ns = 4u;
    if (ns > (n - 4u) / 4u) ns = (n - 4u) / 4u;
    for (i = 0; i < ns; i++) ids[i] = uh_le32(STK_BUF + 4u + 4u * i);
    if (!ns) { S->why = STK_W_LOCK; return -1; }   /* (a locked phone shows no storage) */
    for (si = 0; si < ns && !dir; si++) {
        c = stk_mtp_handles(ids[si], 0xFFFFFFFFu);
        for (i = 0; i < c && !dir; i++) {
            uint32_t h = uh_le32(S->sec + 4u * i);
            if (mtp_tx(MTP_INFO, 1, h, 0, 0, STK_BUF, 4096u, &n) != MTP_OK || n < 53u) continue;
            len = STK_BUF[52];
            if (stk_le16(STK_BUF + 4) == MTP_FOLDER && n >= 53u + 2u * len && stk_name_is(STK_BUF + 53, len, "FM1")) {
                dir = h; store = ids[si];
            }
        }
    }
    if (!dir) { S->why = STK_W_NODIR; return -1; }
    c = stk_mtp_handles(store, dir);
    for (i = 0; i < c && S->nf < STK_NF; i++) {
        uint32_t h = uh_le32(S->sec + 4u * i);
        char nm[32];
        stk_file_t *f = &S->f[S->nf];
        if (mtp_tx(MTP_INFO, 1, h, 0, 0, STK_BUF, 4096u, &n) != MTP_OK || n < 53u) continue;
        fmt = stk_le16(STK_BUF + 4); size = uh_le32(STK_BUF + 8); len = STK_BUF[52];
        if (fmt == MTP_FOLDER || size <= 44u || size == 0xFFFFFFFFu || !len || n < 53u + 2u * len) continue;
        for (j = 0; j + 1u < len && j < 31u; j++) nm[j] = stk_up(stk_le16(STK_BUF + 53u + 2u * j));
        nm[j] = 0;
        if (j < 5u || nm[0] == '.' || nm[j - 4u] != '.' || nm[j - 3u] != 'W' || nm[j - 2u] != 'A' || nm[j - 1u] != 'V') continue;
        nm[j - 4u] = 0;
        for (j = 0; nm[j] && j < 15u; j++) f->name[j] = nm[j];
        f->name[j] = 0;
        f->clus = h; f->size = size;
        S->nf++;
    }
    return 0;
}
static int stk_rd(const stk_trk_t *k, uint32_t lba, uint32_t ns, uint8_t *b)
{
    return S->mtp ? mtp_read(k->h, lba, ns, b) : uh_read(lba, ns, b);
}
#endif

/* ---- a file on a drum */
static int stk_runs(stk_trk_t *k, const stk_file_t *f)
{
    uint32_t need = (f->size + 511u) >> 9, have = 0, c = f->clus, nr = 0, lba;
    if (S->mtp) { k->run[0].lba = 0; k->run[0].n = need; k->nrun = 1; k->h = f->clus; return 0; }   /* (by offset) */
    while (have < need) {
        if (!stk_clus_ok(c)) return -1;
        lba = stk_clus_lba(c);
        if (nr && k->run[nr - 1u].lba + k->run[nr - 1u].n == lba) k->run[nr - 1u].n += S->spc;
        else {
            if (nr == STK_NRUN) return -2;      /* in too many pieces */
            k->run[nr].lba = lba; k->run[nr].n = S->spc; nr++;
        }
        have += S->spc;
        if (have < need) c = stk_next(c);
    }
    k->nrun = (uint8_t)nr;
    return 0;
}
static int stk_map(const stk_trk_t *k, uint32_t s, uint32_t *lba, uint32_t *ns)   /* the file's sector s: where */
{
    uint32_t i, base = 0;
    for (i = 0; i < k->nrun; base += k->run[i].n, i++)
        if (s < base + k->run[i].n) {
            *lba = k->run[i].lba + (s - base);
            if (*ns > base + k->run[i].n - s) *ns = base + k->run[i].n - s;
            return 1;
        }
    return 0;
}
static int stk_wav(stk_trk_t *k, const uint8_t *b, uint32_t nb, uint32_t fsize)
{
    uint32_t p = 12, sz, fmt = 0, tag = 0, bits = 0;
    if (nb < 44u || memcmp(b, "RIFF", 4) || memcmp(b + 8, "WAVE", 4)) return -1;
    while (p + 8u <= nb) {
        sz = uh_le32(b + p + 4u);
        if (!memcmp(b + p, "fmt ", 4) && p + 24u <= nb) {
            tag = stk_le16(b + p + 8u); k->ch = (uint8_t)stk_le16(b + p + 10u);
            k->rate = uh_le32(b + p + 12u); bits = stk_le16(b + p + 22u); fmt = 1;
        } else if (!memcmp(b + p, "data", 4)) {
            if (!fmt || (tag != 1u && tag != 0xFFFEu) || bits != 16u || k->ch < 1u || k->ch > 2u ||
                k->rate < 8000u || k->rate > 48000u) return -2;
            k->data_off = p + 8u;
            if (sz > fsize - k->data_off) sz = fsize - k->data_off;
            k->n = sz / (2u * k->ch);
            return k->n > 1u ? 0 : -1;
        }
        if (sz > 0x10000000u) return -1;
        p += 8u + sz + (sz & 1u);
    }
    return -1;                                  /* (no "data" in its first 4 KiB) */
}
/* frames [f, f + want) of drum t's file, into dst[(f + i) & mask]: what one read (<= 8 sectors) brings */
static uint32_t stk_load(uint32_t t, uint32_t f, uint32_t want, int16_t *dst, uint32_t mask)
{
    stk_trk_t *k = &S->t[t];
    uint32_t bpf = 2u * k->ch, byte = k->data_off + f * bpf, off = byte & 511u, ns, lba, n, i;
    const uint8_t *b = STK_BUF;
    ns = (off + want * bpf + 511u) >> 9;
    if (ns > 8u) ns = 8u;
    if (!stk_map(k, byte >> 9, &lba, &ns)) return 0;
    if (stk_rd(k, lba, ns, STK_BUF)) { S->lost = 1; return 0; }
    n = (ns * 512u - off) / bpf;
    if (n > want) n = want;
    b += off;
    for (i = 0; i < n; i++, b += bpf) {
        int32_t x = (int16_t)stk_le16(b);
        if (bpf == 4u) x = (x + (int16_t)stk_le16(b + 2)) >> 1;
        dst[(f + i) & mask] = (int16_t)x;
    }
    return n;
}
static void stk_assign(uint32_t t)              /* the wanted file onto drum t: its pieces, its format, its start */
{
    stk_trk_t *k = &S->t[t];
    const stk_file_t *f;
    uint32_t pre, got, ns = 8u, lba;
    fm1_irq_off(); k->ok = 0; fm1_irq_on();
    stk_voice_off(t);
    k->file = k->sel; k->err = 0;
    if (!k->sel || k->sel > S->nf) { k->file = 0; return; }
    f = &S->f[k->sel - 1u];
    if (stk_runs(k, f)) { k->err = 2; return; }                 /* FRAG */
    if (!stk_map(k, 0, &lba, &ns) || stk_rd(k, lba, ns, STK_BUF)) { S->lost = 1; return; }
    if (stk_wav(k, STK_BUF, ns * 512u, f->size)) { k->err = 1; return; }   /* not a WAV we play */
    pre = k->n < STK_PRE ? k->n : STK_PRE;
    for (got = 0; got < pre;) {
        uint32_t n = stk_load(t, got, pre - got, stk_pre(t), 0xFFFFFFFFu);
        if (!n) return;
        got += n;
    }
    k->gen = 0; k->wr = pre;
    k->ok = 1;
}
static int stk_fill(uint32_t t)                 /* one read ahead for drum t, if it wants one: 1 = read */
{
    stk_trk_t *k = &S->t[t];
    uint32_t g = k->gen, w = k->wr, rd = stk_voice_pos(t), from = rd > STK_PRE ? rd : STK_PRE, room, n;
    if (!k->ok || w >= k->n || w < STK_PRE) return 0;
    room = from + STK_RING - 64u;               /* (a little short of a lap: the voice's interpolation) */
    if (w + 256u > room) return 0;              /* full enough */
    n = stk_load(t, w, room - w > 2048u ? 2048u : room - w, stk_ring(t), STK_RING - 1u);
    if (!n) return 0;
    fm1_irq_off();
    if (k->gen == g && k->wr == w) k->wr = w + n;   /* (a hit meanwhile: the ring is the ISR's to judge again) */
    fm1_irq_on();
    return 1;
}

/* ---- USB HOST on and off (GLOBAL) */
static void stk_drop(void)                      /* the disk is gone: nothing plays from it */
{
    uint32_t t;
    for (t = 0; t < STK_ND; t++) { S->t[t].ok = 0; stk_voice_off(t); S->t[t].file = S->t[t].sel = 0; }
    S->nf = 0; S->st = 0; S->lost = 0;
    fm1_usbh_phy_on(ep0buf);                    /* (from scratch for the next one) */
}
static void stk_host(uint32_t on)
{
    uint32_t t;
    if (on == stk_on) return;
    if (on) {
        stk_on = 1;                             /* from the next block the echo leaves its lines alone */
        usb_detach();                           /* the device side: off (MIDI, audio, the computer's link) */
        usb.config = 0;
#if FELUCCA_UAC
        uac_stream(0);
#endif
        memset(dly_l, 0, sizeof dly_l);
        memset(dly_r, 0, sizeof dly_r);
        S->sec_lba = 0xFFFFFFFFu;
        fm1_usbh_phy_on(ep0buf);
        S->poll_t = fm1_ms;
        return;
    }
    for (t = 0; t < STK_ND; t++) { S->t[t].ok = 0; stk_voice_off(t); }
    fm1_usb_off();
    memset(dly_l, 0, sizeof dly_l);             /* the echo starts from silence */
    memset(dly_r, 0, sizeof dly_r);
    stk_on = 0;
    usb.detached = 0;
    usb_start();                                /* the device again: the computer sees it */
}

static void stk_service(void)                   /* the main loop, every pass */
{
    uint32_t t, t0, any;
    int r;
    if (!stk_on) return;
    if (S->st != 1u) {                          /* waiting for a disk (or one we cannot read) */
        if (fm1_usbh_se0()) { S->st = 0; S->why = 0; return; }
        if (fm1_ms - S->poll_t < 500u) return;
        if (S->st == 2u && (S->why < STK_W_NOTMSC || fm1_ms - S->poll_t < 3000u)) return;   /* (a disk: until it is
                                                   pulled out; a phone not yet in File transfer, locked, no FM1: again) */
        S->poll_t = fm1_ms;
        r = uh_attach(STK_BUF);
        if (r == UH_NODEV) return;
        if (r < 0) { S->st = 2; S->why = r == UH_NOTMSC ? STK_W_NOTMSC : STK_W_USB; return; }
        S->mtp = r == 1;
        if (S->mtp) {
            if (stk_mtp_list()) { S->st = 2; if (S->why < STK_W_LOCK) S->why = STK_W_USB; return; }
        } else {
            if ((r = stk_mount()) != 0) { S->st = 2; S->why = r == -1 ? STK_W_DISK : STK_W_FAT; return; }
            stk_list();
        }
        S->st = 1;
        return;
    }
    if (fm1_usbh_se0() || S->lost) { stk_drop(); return; }
    t = stk_trk;
    if (S->t[t].sel != S->t[t].file && fm1_ms - S->sel_t > 300u) stk_assign(t);
    t0 = fm1_ms;
    do {                                        /* the rings: round the drums until they are full (<= ~6 ms) */
        any = 0;
        for (t = 0; t < STK_ND; t++) any |= (uint32_t)stk_fill(t);
    } while (any && !S->lost && fm1_ms - t0 < 6u);
}

/* ---- GLOBAL's words */
static void stk_status(char *s)                 /* the FILE column: the drum's file, or the state */
{
    const stk_trk_t *k = &S->t[stk_trk];
    const char *w;
    uint32_t i;
    if (!stk_on) w = "--";
    else if (S->st == 2u) w = S->why == STK_W_FAT ? "NO FAT" : S->why == STK_W_DISK ? "NO DISK" : S->why == STK_W_NOTMSC ? "XFER ON?" :
                             S->why == STK_W_LOCK ? "UNLOCK" : S->why == STK_W_NODIR ? "NO FM1" : "USB ERR";
    else if (S->st != 1u) w = "PWR HUB?";
    else if (!S->nf) w = "NO WAV";
    else if (k->sel != k->file) { w = S->f[k->sel ? k->sel - 1u : 0].name; if (!k->sel) w = "NONE"; }
    else if (k->err) w = k->err == 2u ? "FRAG" : "NOT 16B";
    else if (!k->file) w = "NONE";
    else w = S->f[k->file - 1u].name;
    for (i = 0; i < 8u && w[i]; i++) s[i] = w[i];
    s[i] = 0;
}
static uint32_t stk_sig(void)
{
    const stk_trk_t *k = &S->t[stk_trk];
    if (!stk_on) return 1u;
    return (uint32_t)S->st | S->why << 2 | S->nf << 5 | (uint32_t)k->sel << 12 | (uint32_t)k->file << 18 |
           (uint32_t)k->err << 24 | stk_trk << 26 | (uint32_t)k->ok << 30;
}
static void stk_turn(int32_t e)                 /* the FILE knob */
{
    stk_trk_t *k = &S->t[stk_trk];
    int32_t v;
    if (!stk_on || S->st != 1u || !S->nf) return;
    v = (int32_t)k->sel + e;
    k->sel = (uint8_t)(v < 0 ? 0 : v > (int32_t)S->nf ? S->nf : (uint32_t)v);
    S->sel_t = fm1_ms;
}
static uint32_t stk_knob(void) { const stk_trk_t *k = &S->t[stk_trk]; return stk_on && S->nf ? k->sel * 127u / S->nf : 0u; }
#undef S
#else
static int stk_ready(uint32_t t) { (void)t; return 0; }
static void stk_hit(uint32_t t) { (void)t; }
static int32_t stk_at(uint32_t t, uint32_t i) { (void)t; (void)i; return 0; }
static void stk_service(void) {}
#endif
