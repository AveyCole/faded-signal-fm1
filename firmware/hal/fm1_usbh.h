/* SPDX-License-Identifier: GPL-3.0-only */
/* FM-1 USB0 as a full-speed HOST, register level only (Faded Signal 3.9). The protocol (enumeration, hubs,
 * mass storage, FAT) is src/usbh.c. Read from JieLi's AC79 SDK (cpu/wl82/liba/cpu.a, shipped as LLVM bitcode:
 * usb.c's usb_h_sie_init, usb_h_chirp_and_reset, usb_h_dev_status, usb0_h_ep_read, usb_h_ep_write; gpio.c's
 * usb_set_die / usb_set_pull_up / usb_set_pull_down for the USB pins, 148 = D+ and 149 = D-).
 *
 * The SIE is the device's (fm1_usb.h: the MUSB byte map through CON1), plus the host's own registers:
 * DEVCTL 15 (bit 0 session, 2 host mode, 5 a low-speed device, 6 a full-speed one), TXTYPE 24, RXTYPE 26
 * ((2 << 4) | endpoint: bulk), FADDR 0 (the device's address, for every endpoint), POWER bit 3 the bus reset.
 * The endpoints' data goes through the same DMA buffers and counts as in device mode.
 *
 *   fm1_usbh_phy_on(ep0)   D+ / D- inputs with the host's pull-downs, the controller on as a host
 *   fm1_usbh_se0()         both lines low: nothing attached (or it has gone)
 *   fm1_usbh_low_speed(on) the controller's low-speed bit (CON0 bit 1)
 *
 * The FM-1 does NOT source 5 V on its USB-C port (the controller's VBUS-valid bit is only the session's):
 * a bus-powered stick or reader needs a powered hub (or powered OTG adapter) between it and the FM-1. */
#pragma once
#include <stdint.h>
#include "fm1_usb.h"
#include "fm1_time.h"

#define FM1_USB_IO_CON1 (*(volatile uint32_t *)0x51004u)

FM1_INLINE void fm1_usbh_phy_on(void *ep0)
{
    FM1_CLK_CON1 &= ~3u;                                /* USB clock = PLL48M (as the device) */
    FM1_USB_IO_CON0 = 0;
    FM1_USB_IO_CON1 = 0;
    FM1_USB_CON0 = 0;
    FM1_USB_CON1 = 0;
    fm1_delay_ms(25);                                   /* (as the BSP's host init) */
    FM1_USB_IO_CON0 |= (1u << 9) | (1u << 10);          /* D+ D-: digital inputs (usb_set_die: bit gpio - 139) */
    FM1_USB_IO_CON0 &= ~((1u << 6) | (1u << 7));        /* no pull-ups (gpio - 142) */
    FM1_USB_IO_CON0 |= (1u << 4) | (1u << 5);           /* the host's pull-downs (gpio - 144) */
    FM1_USB_IO_CON0 &= ~((1u << 8) | (1u << 11));
    FM1_USB_EP0_ADR = (uint32_t)(uintptr_t)ep0;
    FM1_USB_CON0 |= 0x25u;                              /* PHY on, SIE out of reset, host */
    fm1_delay_ms(1);
}

/* usb_read_dp_se / usb_read_dm_se: CON0 bits 17 (D+) and 16 (D-) */
FM1_INLINE uint32_t fm1_usbh_se0(void) { return (FM1_USB_CON0 & (3u << 16)) == 0u; }

FM1_INLINE void fm1_usbh_low_speed(uint32_t on)
{
    if (on)
        FM1_USB_CON0 |= 2u;
    else
        FM1_USB_CON0 &= ~2u;
}
