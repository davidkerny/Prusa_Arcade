// USB host on the xBuddy's USB-A port: TinyUSB on OTG_HS (internal full-speed PHY,
// PB14 = D-, PB15 = D+, AF12), port power switch on PD8 (low = on), as in Prusa's
// usbh_conf.cpp / usb_host.cpp. Through a hub: one flash drive (FatFs), keyboards,
// mice and HID gamepads.
#include "usb.h"

#include <stdio.h>
#include <string.h>

#include "board.h"
#include "ff.h"
#include "diskio.h"
#include "hidpad.h"
#include "input.h"
#include "tusb.h"
#include "host/hcd.h"

#define RHPORT 1
#define USB_OTG_HS_HPRT (*(volatile uint32_t *)(USB_OTG_HS_PERIPH_BASE + 0x440))

// ---------------------------------------------------------------------------
// Hardware
// ---------------------------------------------------------------------------

static volatile uint32_t n_irq;
static uint32_t power_on_ms;
static bool attach_kicked;

void OTG_HS_IRQHandler(void) { n_irq++; tusb_int_handler(RHPORT, true); }

uint32_t tusb_time_millis_api(void) { return g_ms; }

void usb_init(void) {
    RCC->AHB1ENR |= RCC_AHB1ENR_GPIOBEN | RCC_AHB1ENR_GPIODEN;
    __DSB();
    // port power off while the host starts (as Prusa's usbh_conf.cpp / usb_host.cpp)
    pin_set(GPIOD, 8);
    pin_setup(GPIOD, 8, PIN_OUT, 0);

    pin_setup(GPIOB, 14, PIN_AF, 12);
    pin_setup(GPIOB, 15, PIN_AF, 12);
    RCC->AHB1ENR |= RCC_AHB1ENR_OTGHSEN; // not OTGHSULPIEN: the internal PHY is used
    __DSB();
    NVIC_SetPriority(OTG_HS_IRQn, 4);

    const tusb_rhport_init_t host_init = { .role = TUSB_ROLE_HOST, .speed = TUSB_SPEED_FULL };
    tusb_init(RHPORT, &host_init);
    // No VBUS sensing pin on the xBuddy: tell the core VBUS is always valid (what ST's HAL
    // does for a host without sensing). Without it the core may drop the session.
    USB_OTG_HS->GCCFG |= USB_OTG_GCCFG_NOVBUSSENS;
    USB_OTG_HS->GCCFG &= ~(USB_OTG_GCCFG_VBUSASEN | USB_OTG_GCCFG_VBUSBSEN);

    // Power on only now that the host runs: a drive already plugged in then raises a fresh
    // "connected" interrupt (powered before, TinyUSB's init cleared it and it never came).
    board_delay_ms(200);
    pin_clr(GPIOD, 8);
    power_on_ms = g_ms;
}


// ---------------------------------------------------------------------------
// Flash drive (first one found) -> FatFs volume 0
// ---------------------------------------------------------------------------

static FATFS fatfs;
static volatile bool mount_pending;
static uint8_t msc_addr;   // 0 = none
static volatile bool msc_ready;
static volatile bool disk_busy, disk_failed;
static scsi_inquiry_resp_t inquiry;
static uint8_t n_dev, n_msc;      // diagnostics for the status line
static int8_t last_mount = -1;     // FRESULT of the last f_mount, -1 = none yet
static uint16_t io_errors;

void tuh_mount_cb(uint8_t dev_addr) { (void)dev_addr; n_dev++; }
void tuh_umount_cb(uint8_t dev_addr) { (void)dev_addr; if (n_dev) n_dev--; }

bool usb_drive_ready(void) { return msc_ready; }

static bool inquiry_done(uint8_t dev_addr, const tuh_msc_complete_data_t *cb) {
    if (cb->csw->status != 0 || dev_addr != msc_addr) {
        io_errors++;
        return false;
    }
    mount_pending = true; // usb_task() mounts it
    return true;
}

void usb_task(void) {
    tuh_task();
    // Safety net: 1 s after power-on the port says "connected" but was never enabled (no
    // enumeration started) -> report the attach ourselves, once.
    if (!attach_kicked && g_ms - power_on_ms > 1000) {
        attach_kicked = true;
        const uint32_t hprt = USB_OTG_HS_HPRT;
        if ((hprt & USB_OTG_HPRT_PCSTS) && !(hprt & USB_OTG_HPRT_PENA))
            hcd_event_device_attach(RHPORT, false);
    }
    // FatFs reads sectors and waits for them by running tuh_task() itself: so the volume is
    // mounted out here, never from inside a TinyUSB callback.
    static bool in_mount;
    if (mount_pending && !in_mount) {
        in_mount = true;
        mount_pending = false;
        const FRESULT r = f_mount(&fatfs, "", 1);
        last_mount = (int8_t)r;
        if (r == FR_OK)
            msc_ready = true;
        in_mount = false;
    }
}

void tuh_msc_mount_cb(uint8_t dev_addr) {
    if (msc_addr)
        return; // already have a drive
    msc_addr = dev_addr;
    n_msc++;
    tuh_msc_inquiry(dev_addr, 0, &inquiry, inquiry_done, 0);
}

void tuh_msc_umount_cb(uint8_t dev_addr) {
    if (dev_addr != msc_addr)
        return;
    msc_ready = false;
    msc_addr = 0;
    mount_pending = false;
    // no f_unmount() here: this can run inside a FatFs call (wait_io pumps tuh_task). Files
    // still open fail from now on; the next drive gets a fresh f_mount().
}

static bool io_done(uint8_t dev_addr, const tuh_msc_complete_data_t *cb) {
    (void)dev_addr;
    disk_failed = cb->csw == NULL || cb->csw->status != MSC_CSW_STATUS_PASSED;
    disk_busy = false;
    if (disk_failed)
        io_errors++;
    return true;
}

static bool wait_io(void) {
    const uint32_t t0 = g_ms;
    while (disk_busy) {
        tuh_task();
        board_kick_watchdog();
        if (!msc_addr || g_ms - t0 > 5000) {
            disk_busy = false;
            return false;
        }
    }
    return !disk_failed;
}

DSTATUS disk_status(BYTE pdrv) { return (pdrv == 0 && msc_addr && tuh_msc_mounted(msc_addr)) ? 0 : STA_NODISK; }

DSTATUS disk_initialize(BYTE pdrv) {
    if (pdrv != 0 || !msc_addr)
        return STA_NOINIT;
    const uint32_t bs = tuh_msc_get_block_size(msc_addr, 0);
    return (bs >= FF_MIN_SS && bs <= FF_MAX_SS) ? 0 : STA_NOINIT;
}

DRESULT disk_read(BYTE pdrv, BYTE *buff, LBA_t sector, UINT count) {
    if (pdrv != 0 || !msc_addr)
        return RES_NOTRDY;
    disk_busy = true;
    if (!tuh_msc_read10(msc_addr, 0, buff, (uint32_t)sector, (uint16_t)count, io_done, 0)) {
        disk_busy = false;
        return RES_ERROR;
    }
    return wait_io() ? RES_OK : RES_ERROR;
}

DRESULT disk_write(BYTE pdrv, const BYTE *buff, LBA_t sector, UINT count) {
    if (pdrv != 0 || !msc_addr)
        return RES_NOTRDY;
    disk_busy = true;
    if (!tuh_msc_write10(msc_addr, 0, buff, (uint32_t)sector, (uint16_t)count, io_done, 0)) {
        disk_busy = false;
        return RES_ERROR;
    }
    return wait_io() ? RES_OK : RES_ERROR;
}

DRESULT disk_ioctl(BYTE pdrv, BYTE cmd, void *buff) {
    if (pdrv != 0 || !msc_addr)
        return RES_NOTRDY;
    switch (cmd) {
    case CTRL_SYNC: return RES_OK;
    case GET_SECTOR_COUNT: *(LBA_t *)buff = tuh_msc_get_block_count(msc_addr, 0); return RES_OK;
    case GET_SECTOR_SIZE: *(WORD *)buff = (WORD)tuh_msc_get_block_size(msc_addr, 0); return RES_OK;
    case GET_BLOCK_SIZE: *(DWORD *)buff = 1; return RES_OK;
    default: return RES_PARERR;
    }
}

// ---------------------------------------------------------------------------
// HID: keyboards, mice, gamepads
// ---------------------------------------------------------------------------

typedef enum { H_NONE, H_KBD, H_MOUSE, H_PAD } htype_t;

typedef struct {
    uint8_t addr, idx;
    htype_t type;
    uint8_t pad_slot;
    hidpad_layout_t pad;
} hslot_t;

static hslot_t hs[CFG_TUH_HID];
static uint8_t n_kbd, n_mouse;

static hslot_t *find(uint8_t addr, uint8_t idx) {
    for (int i = 0; i < CFG_TUH_HID; i++)
        if (hs[i].type != H_NONE && hs[i].addr == addr && hs[i].idx == idx)
            return &hs[i];
    return 0;
}

static int free_pad_slot(void) {
    for (int s = 0; s < 2; s++) {
        bool used = false;
        for (int i = 0; i < CFG_TUH_HID; i++)
            if (hs[i].type == H_PAD && hs[i].pad_slot == s)
                used = true;
        if (!used)
            return s;
    }
    return -1;
}

void tuh_hid_mount_cb(uint8_t addr, uint8_t idx, const uint8_t *desc, uint16_t len) {
    hslot_t *h = 0;
    for (int i = 0; i < CFG_TUH_HID && !h; i++)
        if (hs[i].type == H_NONE)
            h = &hs[i];
    if (!h)
        return;
    const uint8_t proto = tuh_hid_interface_protocol(addr, idx);
    h->addr = addr;
    h->idx = idx;
    if (proto == HID_ITF_PROTOCOL_KEYBOARD) {
        h->type = H_KBD;
        n_kbd++;
        static uint8_t leds = KEYBOARD_LED_NUMLOCK; // lit Num Lock = the keyboard talks to us
        tuh_hid_set_report(addr, idx, 0, HID_REPORT_TYPE_OUTPUT, &leds, 1);
    } else if (proto == HID_ITF_PROTOCOL_MOUSE) {
        h->type = H_MOUSE;
        n_mouse++;
    } else if (hidpad_parse(desc, len, &h->pad)) {
        const int s = free_pad_slot();
        if (s < 0)
            return;
        h->type = H_PAD;
        h->pad_slot = (uint8_t)s;
    } else {
        return; // something else (consumer keys, vendor): ignore
    }
    tuh_hid_receive_report(addr, idx);
}

void tuh_hid_umount_cb(uint8_t addr, uint8_t idx) {
    hslot_t *h = find(addr, idx);
    if (!h)
        return;
    if (h->type == H_KBD && n_kbd && --n_kbd == 0)
        input_kbd_gone();
    if (h->type == H_MOUSE && n_mouse && --n_mouse == 0)
        input_mouse_gone();
    if (h->type == H_PAD)
        input_pad_gone(h->pad_slot);
    h->type = H_NONE;
}

void tuh_hid_report_received_cb(uint8_t addr, uint8_t idx, const uint8_t *r, uint16_t len) {
    hslot_t *h = find(addr, idx);
    if (h) {
        switch (h->type) {
        case H_KBD:
            if (len >= 8)
                input_kbd_report(r[0], r + 2);
            break;
        case H_MOUSE:
            if (len >= 3)
                input_mouse((int8_t)r[1], (int8_t)r[2], len >= 4 ? (int8_t)r[3] : 0, r[0]);
            break;
        case H_PAD: {
            uint8_t joy;
            uint16_t buttons;
            if (hidpad_decode(&h->pad, r, len, &joy, &buttons))
                input_pad(h->pad_slot, joy, buttons);
            break;
        }
        default: break;
        }
    }
    tuh_hid_receive_report(addr, idx);
}

const char *usb_info(void) {
    static char s[100];
    s[0] = 0;
    if (msc_ready) strcat(s, "disk ");
    if (n_kbd) strcat(s, "klav. ");
    if (n_mouse) strcat(s, "mys ");
    if (input_pads_present()) strcat(s, "gamepad ");
    if (!msc_ready) {
        // why there is no drive: port connection, devices, flash drives, f_mount result, I/O errors
        const uint32_t hprt = *(volatile uint32_t *)(USB_OTG_HS_PERIPH_BASE + 0x440);
        char d[64];
        snprintf(d, sizeof d, "[USB p%lu d%u m%u f%d e%u i%lu h%05lx]", (unsigned long)(hprt & 1), n_dev, n_msc,
                 last_mount, io_errors, (unsigned long)n_irq, (unsigned long)(hprt & 0x7FFFF));
        strcat(s, d);
    }
    return s;
}
