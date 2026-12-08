// USB host on the xBuddy's USB-A port: TinyUSB on OTG_HS (internal full-speed PHY,
// PB14 = D-, PB15 = D+, AF12), port power switch on PD8 (low = on), as in Prusa's
// usbh_conf.cpp / usb_host.cpp. Through a hub: one flash drive (FatFs, read only) and
// keyboards. Copied from ZX_Spectrum_Emulator 0.1.5 (mice and gamepads left out).
#include "usb.h"

#include <stdio.h>
#include <string.h>

#include "board.h"
#include "ff.h"
#include "diskio.h"
#include "tusb.h"
#include "host/hcd.h"

#define RHPORT 1
// USB-A port power switch, low = on (Prusa usbh_conf.cpp): xBuddy PD8, XLBuddy PF13
#if XB_XL
#define VBUS_PORT GPIOF
#define VBUS_PIN 13
#else
#define VBUS_PORT GPIOD
#define VBUS_PIN 8
#endif
#define USB_OTG_HS_HOST_PORT (*(volatile uint32_t *)(USB_OTG_HS_PERIPH_BASE + 0x440)) // HPRT

// ---------------------------------------------------------------------------
// Hardware
// ---------------------------------------------------------------------------

static volatile uint32_t n_irq;
void OTG_HS_IRQHandler(void) { n_irq++; tusb_int_handler(RHPORT, true); }
uint32_t usb_irq_count(void) { return n_irq; }

uint32_t tusb_time_millis_api(void) { return g_ms; }

static volatile bool attach_seen; // the core reported a connect (see usb_task)
static uint32_t init_ms;

// TinyUSB calls this for every queued event (also from the interrupt)
void tuh_event_hook_cb(uint8_t rhport, uint32_t eventid, bool in_isr) {
    (void)rhport;
    (void)in_isr;
    if (eventid == HCD_EVENT_DEVICE_ATTACH)
        attach_seen = true;
}

void usb_init(void) {
    RCC->AHB1ENR |= RCC_AHB1ENR_GPIOBEN | RCC_AHB1ENR_GPIODEN | RCC_AHB1ENR_GPIOFEN;
    __DSB();
    // Port power off (PD8 high) while the host stack starts. Like Prusa's USBH_Start(), VBUS goes
    // on only after the controller is in host mode: a drive inserted before power-on then
    // connects to a running host and raises a normal connect interrupt.
    pin_set(VBUS_PORT, VBUS_PIN);
    pin_setup(VBUS_PORT, VBUS_PIN, PIN_OUT, 0);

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

    board_delay_ms(200); // off long enough for the device to reset (the official FW: 200 ms)
    pin_clr(VBUS_PORT, VBUS_PIN);   // VBUS on
    init_ms = g_ms;
}

// A device that was already connected when hcd_init() cleared the port's connect-detect flag
// never raises a connect interrupt. If the port shows a connection but no attach came within
// 1 s of start, report it once ourselves.
static void attach_fallback(void) {
    static bool done;
    if (done || g_ms - init_ms < 1000)
        return;
    done = true;
    const uint32_t hprt = USB_OTG_HS_HOST_PORT;
    if (!attach_seen && (hprt & USB_OTG_HPRT_PCSTS))
        hcd_event_device_attach(RHPORT, false);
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

static void kbd_leds_task(void);

void usb_task(void) {
    tuh_task();
    attach_fallback();
    kbd_leds_task();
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

// HID (keyboards): left out for RAM in 0.1.0 (see HANDOFF next steps).
static void kbd_leds_task(void) {}
static uint8_t n_kbd;
const char *usb_info(void) {
    static char s[80];
    const uint32_t hprt = USB_OTG_HS_HOST_PORT;
    snprintf(s, sizeof s, "port %lu, devices %u, drives %u, mount %d, I/O errors %u, kbd %u",
             (unsigned long)(hprt & 1), n_dev, n_msc, last_mount, io_errors, n_kbd);
    return s;
}
