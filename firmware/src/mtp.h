/* SPDX-License-Identifier: GPL-3.0-only */
/* (Faded Signal 3.9) A phone as the sample source: MTP (Media Transfer Protocol, PTP's container format) over the
 * host's bulk pair. Android shares its files this way once "File transfer" is picked on the phone; an iPhone
 * shows only its photos, so it is not one. Included by usbh.c after uh_out / uh_in (tests/mtp_test.c stands a
 * phone in for them).
 *
 * A transaction: a command container out (12 bytes + 4 a parameter), maybe a data container in, a response in.
 * A container that ends on a 64-byte packet's edge is followed by a zero-length packet.
 *
 *   mtp_open()                        a session (0, or < 0)
 *   mtp_tx(op, np, p.., buf, max, &n) one transaction with a data phase in: n its payload's bytes (what did
 *                                     not fit in max is read and dropped). Returns the response code, or < 0
 *   mtp_read(h, lba, ns, buf)         a file's 512-byte "sectors" [lba, lba + ns) (GetPartialObject), as uh_read */
enum { MTP_OK = 0x2001, MTP_SESSION_OPEN = 0x201E };
enum { MTP_OPEN_SESSION = 0x1002, MTP_STORAGE_IDS = 0x1004, MTP_HANDLES = 0x1007, MTP_INFO = 0x1008,
       MTP_PARTIAL = 0x101B };
#define MTP_FOLDER 0x3001u                              /* an "association": a folder */
static uint32_t mtp_tid;
static uint8_t mtp_pk[64];
static uint32_t mtp_p1;
static int mtp_pkn;                                     /* mtp_pk's bytes (a response that came instead of data) */                                 /* the last response's first parameter */

static void mtp_put32(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24); }
static uint32_t mtp_le16(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8; }

static int mtp_cmd(uint32_t op, uint32_t np, uint32_t a, uint32_t b, uint32_t c)
{
    uint8_t w[24];
    uint32_t len = 12u + 4u * np;
    mtp_put32(w, len);
    w[4] = 1; w[5] = 0;                                 /* a command */
    w[6] = (uint8_t)op; w[7] = (uint8_t)(op >> 8);
    mtp_put32(w + 8, ++mtp_tid);
    mtp_put32(w + 12, a); mtp_put32(w + 16, b); mtp_put32(w + 20, c);
    return uh_out(w, len);
}
static int mtp_resp(const uint8_t *p, int r)            /* a response container in p (r bytes): its code */
{
    if (r < 12 || mtp_le16(p + 4) != 3u) return UH_ERR;
    mtp_p1 = r >= 16 ? uh_le32(p + 12) : 0u;
    return (int)mtp_le16(p + 6);
}
/* the data phase: the payload into buf (max bytes kept). 0 and *n, or 1 when the phone answered at once
 * (no data: its response is in mtp_pk), or < 0 */
static int mtp_data(uint8_t *buf, uint32_t max, uint32_t *n)
{
    uint32_t clen, pay, got, keep, i;
    int r = uh_in(mtp_pk, 64);
    *n = 0;
    if (r < 12) return r < 0 ? r : UH_ERR;
    if (mtp_le16(mtp_pk + 4) == 3u) { mtp_pkn = r; return 1; }
    if (mtp_le16(mtp_pk + 4) != 2u) return UH_ERR;
    clen = uh_le32(mtp_pk);
    if (clen < 12u) return UH_ERR;
    pay = clen - 12u;
    got = (uint32_t)r - 12u;                            /* in the first packet */
    if (got > pay) got = pay;
    keep = got < max ? got : max;
    for (i = 0; i < keep; i++) buf[i] = mtp_pk[12u + i];
    if (r == 64 && got < pay) {
        if (keep == got && max > got) {                 /* the rest straight in, whole packets while it fits */
            uint32_t want = pay - got;
            if (want > max - got) want = (max - got) & ~63u;
            if (want) {
                r = uh_in(buf + got, want);
                if (r < 0) return r;
                got += (uint32_t)r;
                keep = got;
                if ((uint32_t)r < want) goto end;       /* a short packet: the container ended early */
            }
        }
        while (got < pay) {                             /* what does not fit: read, dropped */
            r = uh_in(mtp_pk, 64);
            if (r < 0) return r;
            got += (uint32_t)r;
            if (r < 64) goto end;
        }
    } else if (r < 64)
        goto end;
    if ((clen & 63u) == 0u) {                           /* on a packet's edge: its zero-length packet */
        r = uh_in(mtp_pk, 64);
        if (r < 0) return r;
    }
end:
    *n = keep;
    return 0;
}
static int mtp_tx(uint32_t op, uint32_t np, uint32_t a, uint32_t b, uint32_t c, uint8_t *buf, uint32_t max, uint32_t *n)
{
    int r = mtp_cmd(op, np, a, b, c);
    uint32_t dummy;
    if (!n) n = &dummy;
    *n = 0;
    if (r) return r;
    if (buf) {
        r = mtp_data(buf, max, n);
        if (r < 0) return r;
        if (r == 1) return mtp_resp(mtp_pk, mtp_pkn);   /* (answered at once: an error, no data) */
    }
    r = uh_in(mtp_pk, 64);
    return r < 0 ? r : mtp_resp(mtp_pk, r);
}
static int mtp_open(void)
{
    int r;
    mtp_tid = 0xFFFFFFFFu;                              /* OpenSession's transaction is 0 */
    r = mtp_tx(MTP_OPEN_SESSION, 1, 1, 0, 0, 0, 0, 0);
    return r == MTP_OK || r == MTP_SESSION_OPEN ? 0 : r < 0 ? r : UH_ERR;
}
static int mtp_read(uint32_t h, uint32_t lba, uint32_t ns, uint8_t *buf)
{
    uint32_t n, i, want = ns * 512u;
    int r = mtp_tx(MTP_PARTIAL, 3, h, lba * 512u, want, buf, want, &n);
    if (r != MTP_OK) return r < 0 ? r : UH_ERR;
    for (i = n; i < want; i++) buf[i] = 0;              /* (past the file's end) */
    return 0;
}
