/* SPDX-License-Identifier: GPL-3.0-only */
/* (Faded Signal 3.9) USB host: a USB stick or SD reader, plugged in directly or behind a hub, read as a disk.
 * Included at the end of usb.c (FELUCCA_USBH): it borrows the device driver's SIE access (sie_wr / sie_rd) and
 * its endpoint buffers (ep0buf, ep1tx, ep1rx), which nothing else touches while USB is a host. The device side
 * is detached the whole time (usb_detach), so the TIMER5 ISR's usb_poll and uac_service stay quiet.
 *
 * Everything here is polled from the MAIN LOOP and blocks (timeouts on fm1_ms): the audio ISR keeps running.
 * The transfers follow JieLi's AC79 SDK (apps/common/usb/host/usb_ctrl_transfer.c, and cpu.a's usb.c read as
 * LLVM IR: usb_h_chirp_and_reset, usb0_h_ep_read, usb_h_ep_write); the register layer is hal/fm1_usbh.h.
 *
 *   uh_attach(b)            something on the port: bus reset, enumerate (through a hub too), mass storage
 *                           ready (INQUIRY, TEST UNIT READY, READ CAPACITY); b: 512 bytes of scratch. 0 = a disk
 *                           ready, 1 = a phone (MTP, mtp.h) with its session open
 *   uh_read(lba, n, buf)    n 512-byte sectors (n <= 8: buf holds 4 KiB). 0 = read
 *   uh.stage, uh.code       where the last attach failed (the screen shows it) */
#include "fm1_usbh.h"

enum { S_DEVCTL = 15, S_TXTYPE = 24, S_RXTYPE = 26 };
enum { UH_TIMEOUT = -1, UH_STALL = -2, UH_ERR = -3, UH_GONE = -4, UH_NODEV = -5, UH_BADDEV = -6, UH_NOTMSC = -7,
       UH_BLOCK = -8 };
enum { UHS_RESET = 1, UHS_ENUM, UHS_HUB, UHS_MSC };     /* uh.stage */
typedef struct { uint8_t addr, mp0, in, out; } uh_dev_t;
static struct {
    uh_dev_t d;                                         /* the disk */
    uint32_t tag, blocks;
    int8_t code;
    uint8_t stage;
    uint8_t mtp;                                        /* the device is a phone (MTP), not a disk */
} uh;

static uint32_t uh_le32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
static uint32_t uh_be32(const uint8_t *p) { return (uint32_t)p[3] | (uint32_t)p[2] << 8 | (uint32_t)p[1] << 16 | (uint32_t)p[0] << 24; }

/* usb_h_chirp_and_reset: a session, the host bit, a device's speed on the lines; then the bus reset */
static int uh_bus_reset(void)
{
    uint32_t t0 = fm1_ms, d, p;
    sie_wr(S_INTRUSBE, 0);
    sie_wr(S_INTRTX1E, 0);
    sie_wr(S_INTRTX2E, 0);
    sie_wr(S_INTRRX1E, 0);
    sie_wr(S_INTRRX2E, 0);
    fm1_usbh_low_speed(0);
    sie_wr(S_DEVCTL, 3);
    for (;;) {
        d = sie_rd(S_DEVCTL);
        if (d & 0x40u)                                  /* full speed */
            break;
        if (d & 0x20u) {                                /* low speed: no disk is; a hub never is */
            fm1_usbh_low_speed(1);
            break;
        }
        if (fm1_ms - t0 > 300u)
            return (d & 4u) ? UH_NODEV : UH_GONE;       /* (no host bit: the controller refused the session) */
        fm1_delay_ms(1);
    }
    p = sie_rd(S_POWER);
    sie_wr(S_POWER, (p & ~8u) | 8u);
    fm1_delay_ms(50);
    p = sie_rd(S_POWER);
    sie_wr(S_POWER, p & ~8u);
    fm1_delay_ms(30);                                   /* the reset's recovery */
    return 0;
}

static int uh_online(void) { return (sie_rd(S_DEVCTL) & 4u) && !fm1_usbh_se0(); }

/* ---- endpoint 0 (usb_ctlXfer): after a CSR0 command, its end */
static int uh_ep0_wait(uint32_t rx)
{
    uint32_t t0 = fm1_ms, c;
    for (;;) {
        sie_wr(S_INDEX, 0);
        c = sie_rd(S_CSR0);
        if (c & 0x04u) {                                /* RxStall */
            sie_wr(S_CSR0, 0);
            return UH_STALL;
        }
        if (c & 0x10u) {                                /* Error: three tries got nothing */
            sie_wr(S_CSR0, 0);
            return UH_ERR;
        }
        if (rx ? (c & 0x01u) : !(c & 0x02u))
            return 0;
        if (fm1_ms - t0 > 500u || !uh_online()) {
            sie_wr(S_CSR0, 0);
            return fm1_ms - t0 > 500u ? UH_TIMEOUT : UH_GONE;
        }
    }
}

/* a control transfer: setup, data (len bytes in or out of buf), status. Returns the bytes moved, or < 0 */
static int uh_ctl(const uh_dev_t *d, uint32_t rt, uint32_t req, uint32_t val, uint32_t idx, uint32_t len, uint8_t *buf)
{
    uint32_t got = 0, n, i;
    int r;
    sie_wr(S_FADDR, d->addr);
    ep0buf[0] = (uint8_t)rt; ep0buf[1] = (uint8_t)req;
    ep0buf[2] = (uint8_t)val; ep0buf[3] = (uint8_t)(val >> 8);
    ep0buf[4] = (uint8_t)idx; ep0buf[5] = (uint8_t)(idx >> 8);
    ep0buf[6] = (uint8_t)len; ep0buf[7] = (uint8_t)(len >> 8);
    fm1_usb_ep0_send(ep0buf, 8);
    sie_wr(S_INDEX, 0);
    sie_wr(S_CSR0, 0x0Au);                              /* SetupPkt | TxPktRdy */
    if ((r = uh_ep0_wait(0)) != 0)
        return r;
    if (rt & 0x80u) {
        while (got < len) {
            sie_wr(S_INDEX, 0);
            sie_wr(S_CSR0, 0x20u);                      /* ReqPkt */
            if ((r = uh_ep0_wait(1)) != 0)
                return r;
            n = sie_rd(S_COUNT0);
            fm1_usb_rx_sync();
            if (n > len - got)
                n = len - got;
            for (i = 0; i < n; i++)
                buf[got + i] = ep0buf[i];
            got += n;
            sie_wr(S_CSR0, 0);                          /* RxPktRdy off */
            if (n < d->mp0)
                break;                                  /* a short packet: all there is */
        }
        fm1_usb_ep0_send(ep0buf, 0);                    /* status: a zero-length OUT */
        sie_wr(S_INDEX, 0);
        sie_wr(S_CSR0, 0x42u);                          /* StatusPkt | TxPktRdy */
        return (r = uh_ep0_wait(0)) != 0 ? r : (int)got;
    }
    while (got < len) {
        n = len - got < d->mp0 ? len - got : d->mp0;
        for (i = 0; i < n; i++)
            ep0buf[i] = buf[got + i];
        fm1_usb_ep0_send(ep0buf, n);
        sie_wr(S_INDEX, 0);
        sie_wr(S_CSR0, 0x02u);
        if ((r = uh_ep0_wait(0)) != 0)
            return r;
        got += n;
    }
    sie_wr(S_INDEX, 0);
    sie_wr(S_CSR0, 0x60u);                              /* status: a zero-length IN (StatusPkt | ReqPkt) */
    if ((r = uh_ep0_wait(1)) != 0)
        return r;
    sie_wr(S_CSR0, 0);
    return (int)got;
}

/* ---- the disk's bulk endpoints, both on our endpoint 1 (its TX and RX halves, each with its own toggle) */
static void uh_bulk_setup(void)
{
    sie_wr(S_INDEX, 1);
    fm1_usb_ep_txbuf(1, ep1tx);
    fm1_usb_ep_rxbuf(1, ep1rx);
    sie_wr(S_TXMAXP, 0xFF);
    sie_wr(S_TXCSR1, 0x48u);                            /* ClrDataTog | FlushFIFO */
    sie_wr(S_TXCSR2, 0);
    sie_wr(S_RXMAXP, 0xFF);
    sie_wr(S_RXCSR1, 0x90u);                            /* ClrDataTog | FlushFIFO */
    sie_wr(S_RXCSR2, 0);
}

static int uh_out(const uint8_t *p, uint32_t len)      /* usb_h_ep_write: 64 bytes a packet; NAKs are sent again */
{
    uint32_t n, i, c, t0;
    while (len) {
        n = len > 64u ? 64u : len;
        for (i = 0; i < n; i++)
            ep1tx[i] = p[i];
        t0 = fm1_ms;
        for (;;) {
            sie_wr(S_INDEX, 1);
            sie_wr(S_TXTYPE, 0x20u | (uh.d.out & 15u));
            fm1_usb_ep_send(1, ep1tx, n);
            sie_wr(S_TXCSR1, 0x01u);                    /* TxPktRdy */
            for (;;) {
                c = sie_rd(S_TXCSR1);
                if (c & 0x20u) {                        /* RxStall */
                    sie_wr(S_TXCSR1, c & ~0x21u);
                    return UH_STALL;
                }
                if (c & 0x84u) {                        /* NAK limit or Error: this packet again */
                    sie_wr(S_TXCSR1, c & ~0x85u);
                    break;
                }
                if (!(c & 0x01u))
                    goto sent;
                if (fm1_ms - t0 > 1000u || fm1_usbh_se0()) {
                    sie_wr(S_TXCSR1, 0x08u);            /* flush */
                    return fm1_usbh_se0() ? UH_GONE : UH_TIMEOUT;
                }
            }
            if (fm1_ms - t0 > 1000u)
                return UH_TIMEOUT;
        }
    sent:
        p += n;
        len -= n;
    }
    return 0;
}

static int uh_in(uint8_t *p, uint32_t len)             /* usb0_h_ep_read: returns the bytes read, or < 0 */
{
    uint32_t got = 0, n, i, c, t0 = fm1_ms;
    sie_wr(S_INDEX, 1);
    sie_wr(S_RXTYPE, 0x20u | (uh.d.in & 15u));
    sie_wr(S_RXCSR1, 0x20u);                            /* ReqPkt */
    for (;;) {
        sie_wr(S_INDEX, 1);
        c = sie_rd(S_RXCSR1);
        if (c & 0x40u) {                                /* RxStall */
            sie_wr(S_RXCSR1, c & ~0x41u);
            return UH_STALL;
        }
        if (c & 0x0Cu) {                                /* Error / NAK timeout: ask again */
            sie_wr(S_RXCSR1, c & ~0x0Cu);
            sie_wr(S_RXTYPE, 0x20u | (uh.d.in & 15u));
            sie_wr(S_RXCSR1, 0x20u);
        } else if (c & 0x01u) {                         /* a packet */
            n = sie_rd(S_RXCOUNT1) | sie_rd(S_RXCOUNT2) << 8;
            fm1_usb_rx_sync();
            if (n > len - got)
                n = len - got;
            for (i = 0; i < n; i++)
                p[got + i] = ep1rx[i];
            got += n;
            sie_wr(S_RXCSR1, 0x10u);                    /* (as the SDK: the packet let go) */
            if (n < 64u || got >= len)
                return (int)got;
            sie_wr(S_RXTYPE, 0x20u | (uh.d.in & 15u));
            sie_wr(S_RXCSR1, 0x20u);
            t0 = fm1_ms;
        }
        if (fm1_ms - t0 > 2000u || fm1_usbh_se0()) {
            sie_wr(S_RXCSR1, 0);
            return fm1_usbh_se0() ? UH_GONE : UH_TIMEOUT;
        }
    }
}

static void uh_clear_halt(uint32_t ep)                  /* CLEAR_FEATURE(ENDPOINT_HALT), and our toggle with it */
{
    uh_ctl(&uh.d, 0x02u, 1u, 0u, ep, 0, 0);
    sie_wr(S_INDEX, 1);
    if (ep & 0x80u)
        sie_wr(S_RXCSR1, 0x80u);
    else
        sie_wr(S_TXCSR1, 0x40u);
}

#include "mtp.h"

/* ---- mass storage, bulk-only: CBW, data, CSW */
static int uh_scsi(const uint8_t *cb, uint32_t cblen, uint8_t *buf, uint32_t len, uint32_t in)
{
    uint8_t w[32];
    uint32_t i;
    int r;
    for (i = 0; i < 31u; i++)
        w[i] = 0;
    w[0] = 'U'; w[1] = 'S'; w[2] = 'B'; w[3] = 'C';
    uh.tag++;
    w[4] = (uint8_t)uh.tag; w[5] = (uint8_t)(uh.tag >> 8); w[6] = (uint8_t)(uh.tag >> 16); w[7] = (uint8_t)(uh.tag >> 24);
    w[8] = (uint8_t)len; w[9] = (uint8_t)(len >> 8); w[10] = (uint8_t)(len >> 16); w[11] = (uint8_t)(len >> 24);
    w[12] = in ? 0x80u : 0u;
    w[14] = (uint8_t)cblen;
    for (i = 0; i < cblen; i++)
        w[15 + i] = cb[i];
    if ((r = uh_out(w, 31)) != 0)
        return r;
    if (len) {
        r = in ? uh_in(buf, len) : uh_out(buf, len);
        if (r == UH_STALL)
            uh_clear_halt(in ? uh.d.in : uh.d.out);
        else if (r < 0)
            return r;
    }
    r = uh_in(w, 13);
    if (r == UH_STALL) {
        uh_clear_halt(uh.d.in);
        r = uh_in(w, 13);
    }
    if (r < 0)
        return r;
    if (r != 13 || uh_le32(w) != 0x53425355u)
        return UH_ERR;
    return w[12] ? UH_ERR : 0;
}

static int uh_read(uint32_t lba, uint32_t n, uint8_t *buf)
{
    uint8_t cb[10] = {0x28, 0, (uint8_t)(lba >> 24), (uint8_t)(lba >> 16), (uint8_t)(lba >> 8), (uint8_t)lba, 0,
                      (uint8_t)(n >> 8), (uint8_t)n, 0};
    int r = uh_scsi(cb, 10, buf, n * 512u, 1);
    if (r < 0 && r != UH_GONE)
        r = uh_scsi(cb, 10, buf, n * 512u, 1);          /* once more (a busy stick) */
    return r < 0 ? r : 0;
}

/* ---- enumeration: 1 a disk (its bulk endpoints in uh.d), 2 a hub, 3 a phone (MTP), < 0 none of them */
static int uh_enum(uh_dev_t *d, uint32_t addr, uint8_t *b)
{
    int n, i, msc = 0, mtp = 0, hub;
    uint32_t cfg, cls, sub, pro;
    uint8_t m_in = 0, m_out = 0;
    d->addr = 0; d->mp0 = 8; d->in = d->out = 0;
    if (uh_ctl(d, 0x80u, 6u, 0x0100u, 0, 8, b) < 8)
        return UH_BADDEV;
    d->mp0 = b[7] >= 8u && b[7] <= 64u ? b[7] : 8u;
    if (uh_ctl(d, 0x00u, 5u, addr, 0, 0, 0) < 0)        /* SET_ADDRESS */
        return UH_BADDEV;
    fm1_delay_ms(5);
    d->addr = (uint8_t)addr;
    if (uh_ctl(d, 0x80u, 6u, 0x0100u, 0, 18, b) < 18)
        return UH_BADDEV;
    hub = b[4] == 9u;
    if ((n = uh_ctl(d, 0x80u, 6u, 0x0200u, 0, 255, b)) < 9)
        return UH_BADDEV;
    cfg = b[5];
    for (i = 0; i + 1 < n && b[i] >= 2u; i += b[i]) {
        if (b[i + 1] == 4u && i + 7 < n) {              /* an interface: mass storage, bulk-only (any subclass); */
            cls = b[i + 5]; sub = b[i + 6]; pro = b[i + 7];   /* or MTP: still image 6/1/1 (Android now), */
            msc = cls == 8u && pro == 0x50u;                    /* vendor FF/FF/0 (older Android) */
            mtp = (cls == 6u && sub == 1u && pro == 1u) || (cls == 0xFFu && sub == 0xFFu && pro == 0u);
            if (cls == 9u)
                hub = 1;
        } else if (b[i + 1] == 5u && i + 3 < n && (b[i + 3] & 3u) == 2u) {
            if (msc) {
                if (b[i + 2] & 0x80u) d->in = b[i + 2]; else d->out = b[i + 2];
            } else if (mtp && !(d->in && d->out)) {
                if (b[i + 2] & 0x80u) m_in = b[i + 2]; else m_out = b[i + 2];
            }
        }
    }
    if (uh_ctl(d, 0x00u, 9u, cfg, 0, 0, 0) < 0)         /* SET_CONFIGURATION */
        return UH_BADDEV;
    if (d->in && d->out)
        return 1;                                       /* (a disk first, if it is both) */
    if (m_in && m_out) {
        d->in = m_in; d->out = m_out;
        return 3;
    }
    return hub ? 2 : UH_NOTMSC;
}

/* a hub (address 1): power its ports, reset the first with something on it, enumerate that at address 2 */
static int uh_hub(uh_dev_t *h, uint8_t *b)
{
    uint32_t np, p, st = 0, t0, pg;
    int r = UH_NODEV;
    if (uh_ctl(h, 0xA0u, 6u, 0x2900u, 0, 9, b) < 7)     /* the hub's descriptor */
        return UH_BADDEV;
    np = b[2] > 7u ? 7u : b[2];
    pg = (uint32_t)b[5] * 2u;
    for (p = 1; p <= np; p++)
        uh_ctl(h, 0x23u, 3u, 8u, p, 0, 0);              /* SET_FEATURE PORT_POWER */
    fm1_delay_ms((pg > 100u ? pg : 100u) + 150u);
    for (p = 1; p <= np; p++) {
        if (uh_ctl(h, 0xA3u, 0u, 0u, p, 4, b) < 4 || !(b[0] & 1u))
            continue;                                   /* nothing there */
        fm1_delay_ms(100);                              /* the connection settles */
        uh_ctl(h, 0x23u, 3u, 4u, p, 0, 0);              /* SET_FEATURE PORT_RESET */
        for (t0 = fm1_ms; fm1_ms - t0 < 500u;) {
            fm1_delay_ms(10);
            if (uh_ctl(h, 0xA3u, 0u, 0u, p, 4, b) == 4 && !((st = (uint32_t)b[0] | (uint32_t)b[1] << 8) & 0x10u))
                break;
        }
        uh_ctl(h, 0x23u, 1u, 20u, p, 0, 0);             /* CLEAR_FEATURE C_PORT_RESET */
        uh_ctl(h, 0x23u, 1u, 16u, p, 0, 0);             /*               C_PORT_CONNECTION */
        if (st & 0x200u)
            continue;                                   /* low speed: a keyboard, a mouse; not a disk */
        fm1_delay_ms(20);
        if ((r = uh_enum(&uh.d, 2, b)) == 1 || r == 3)
            return r;
    }
    return r;
}

static int uh_fail(uint8_t stage, int code)
{
    uh.stage = stage;
    uh.code = (int8_t)code;
    return code;
}

static int uh_attach(uint8_t *b)
{
    uh_dev_t h;
    uint32_t i;
    int r;
    static const uint8_t INQ[6] = {0x12, 0, 0, 0, 36, 0}, TUR[6] = {0, 0, 0, 0, 0, 0}, SENSE[6] = {0x03, 0, 0, 0, 18, 0},
                         CAP[10] = {0x25, 0, 0, 0, 0, 0, 0, 0, 0, 0};
    uh.stage = 0;
    uh.code = 0;
    if (fm1_usbh_se0())
        return UH_NODEV;
    fm1_delay_ms(100);                                  /* the plug settles */
    if ((r = uh_bus_reset()) != 0)
        return uh_fail(UHS_RESET, r);
    r = uh_enum(&h, 1, b);
    if (r == 1 || r == 3)
        uh.d = h;
    else if (r == 2) {
        if ((r = uh_hub(&h, b)) != 1 && r != 3)
            return uh_fail(UHS_HUB, r);
    } else
        return uh_fail(UHS_ENUM, r);
    uh_bulk_setup();
    uh.mtp = r == 3;
    if (uh.mtp) {                                       /* a phone: a session, and that is all */
        fm1_delay_ms(200);
        if ((r = mtp_open()) != 0)
            return uh_fail(UHS_MSC, r);
        return 1;
    }
    uh_scsi(INQ, 6, b, 36, 1);                          /* (some sticks want it before anything else) */
    for (i = 0; i < 30u; i++) {                         /* up to ~3 s: a card reader's card wakes up */
        if (uh_scsi(TUR, 6, 0, 0, 0) == 0)
            break;
        uh_scsi(SENSE, 6, b, 18, 1);
        if (!uh_online())
            return uh_fail(UHS_MSC, UH_GONE);
        fm1_delay_ms(100);
    }
    if ((r = uh_scsi(CAP, 10, b, 8, 1)) != 0)
        return uh_fail(UHS_MSC, r);
    uh.blocks = uh_be32(b) + 1u;
    if (uh_be32(b + 4) != 512u)
        return uh_fail(UHS_MSC, UH_BLOCK);
    return 0;
}
