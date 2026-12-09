// USB host on the xBuddy's USB-A port (MK3.5, MK3.9, MK4, MK4S, CORE One): a mouse and a
// keyboard, their reports to port/controls.c. TinyUSB on OTG_HS with its internal full-speed
// PHY (PB14 = D-, PB15 = D+, AF12); the port's power switch on PD8 (low = on), its over-current
// flag on PD9 (low = fault), as Prusa's hwio_pindef.h, usbh_conf.cpp and advanced_power.cpp.
// From ZX_Spectrum_Emulator's usb.c (runs on an MK4: keyboard, flash drive) without the flash
// drive and the gamepads, plus the over-current check.
//
// Mice and keyboards in the boot protocol (TinyUSB asks for it while it enumerates them): a
// mouse report is buttons, X, Y and, on most mice, the wheel (Linux's usbmouse reads the same
// bytes); a keyboard report is the modifiers and 6 key codes.
//
// XLBuddy: stubs. Its port has other pins (power PF13, over-current PG8) and is not used yet.
#include "usb.h"

#if !XB_XL

#include "board.h"
#include "controls.h"
#include "tusb.h"
#include "host/hcd.h"

#define RHPORT 1
#define USB_OTG_HS_HPRT (*(volatile uint32_t *)(USB_OTG_HS_PERIPH_BASE + 0x440))

uint32_t SystemCoreClock = SYSCLK_HZ; // read by TinyUSB's dwc2 driver

static bool started, attach_kicked, over_current;
static uint8_t oc_reads;
static uint32_t power_on_ms;

void OTG_HS_IRQHandler(void) { tusb_int_handler(RHPORT, true); }

uint32_t tusb_time_millis_api(void) { return g_ms; }

void usb_init(void) {
    RCC->AHB1ENR |= RCC_AHB1ENR_GPIOBEN | RCC_AHB1ENR_GPIODEN;
    __DSB();
    // port power off while the host starts (as Prusa's usbh_conf.cpp / usb_host.cpp)
    pin_set(GPIOD, 8);
    pin_setup(GPIOD, 8, PIN_OUT, 0);
    pin_setup(GPIOD, 9, PIN_IN, 0); // the switch's fault flag, pulled up on the board

    pin_setup(GPIOB, 14, PIN_AF, 12);
    pin_setup(GPIOB, 15, PIN_AF, 12);
    RCC->AHB1ENR |= RCC_AHB1ENR_OTGHSEN; // not OTGHSULPIEN: the internal PHY is used
    __DSB();
    NVIC_SetPriority(OTG_HS_IRQn, 4); // below the display DMA, the beeper (1) and SysTick (2)

    const tusb_rhport_init_t host_init = { .role = TUSB_ROLE_HOST, .speed = TUSB_SPEED_FULL };
    tusb_init(RHPORT, &host_init);
    // No VBUS sensing pin on the xBuddy: VBUS is always valid (what ST's HAL does for a host
    // without sensing). Without it the core may drop the session.
    USB_OTG_HS->GCCFG |= USB_OTG_GCCFG_NOVBUSSENS;
    USB_OTG_HS->GCCFG &= ~(USB_OTG_GCCFG_VBUSASEN | USB_OTG_GCCFG_VBUSBSEN);

    // Power on only now that the host runs: a device already plugged in then raises a fresh
    // "connected" interrupt (powered before, TinyUSB's init cleared it and it never came).
    board_delay_ms(200);
    pin_clr(GPIOD, 8);
    power_on_ms = g_ms;
    started = true;
}

void usb_task(void) {
    if (!started || over_current)
        return;
    // Over-current (a short, a device that draws too much): the switch limits the current and
    // pulls PD9 low; the port goes off for good, as the official firmware does. Two reads in a
    // row, from 100 ms after power-on (inrush).
    if (g_ms - power_on_ms > 100 && !pin_read(GPIOD, 9)) {
        if (++oc_reads >= 2) {
            pin_set(GPIOD, 8);
            over_current = true;
            return;
        }
    } else {
        oc_reads = 0;
    }
    tuh_task();
    // Safety net: 1 s after power-on the port says "connected" but was never enabled (no
    // enumeration started): report the attach ourselves, once.
    if (!attach_kicked && g_ms - power_on_ms > 1000) {
        attach_kicked = true;
        const uint32_t hprt = USB_OTG_HS_HPRT;
        if ((hprt & USB_OTG_HPRT_PCSTS) && !(hprt & USB_OTG_HPRT_PENA))
            hcd_event_device_attach(RHPORT, false);
    }
}

bool usb_over_current(void) { return over_current; }

// ---------------------------------------------------------------------------
// HID: mice and keyboards (a combo receiver has both, plus interfaces that are ignored)
// ---------------------------------------------------------------------------

typedef struct {
    uint8_t addr, idx, type; // type: HID_ITF_PROTOCOL_KEYBOARD / _MOUSE, 0 = free
} hslot_t;

static hslot_t hs[CFG_TUH_HID];
static uint8_t n_kbd, n_mouse;

uint8_t usb_mice(void) { return n_mouse; }
uint8_t usb_keyboards(void) { return n_kbd; }

static hslot_t *find(uint8_t addr, uint8_t idx) {
    for (int i = 0; i < CFG_TUH_HID; i++)
        if (hs[i].type && hs[i].addr == addr && hs[i].idx == idx)
            return &hs[i];
    return 0;
}

void tuh_hid_mount_cb(uint8_t addr, uint8_t idx, const uint8_t *desc, uint16_t len) {
    (void)desc;
    (void)len;
    const uint8_t proto = tuh_hid_interface_protocol(addr, idx);
    if (proto != HID_ITF_PROTOCOL_KEYBOARD && proto != HID_ITF_PROTOCOL_MOUSE)
        return; // media keys, vendor interfaces, gamepads: not used
    // A mouse that refused the boot protocol sends reports in its own layout: not used.
    if (proto == HID_ITF_PROTOCOL_MOUSE && tuh_hid_get_protocol(addr, idx) != HID_PROTOCOL_BOOT)
        return;
    hslot_t *h = 0;
    for (int i = 0; i < CFG_TUH_HID && !h; i++)
        if (!hs[i].type)
            h = &hs[i];
    if (!h)
        return;
    h->addr = addr;
    h->idx = idx;
    h->type = proto;
    if (proto == HID_ITF_PROTOCOL_KEYBOARD) {
        n_kbd++;
        static uint8_t leds = KEYBOARD_LED_NUMLOCK; // lit Num Lock = the keyboard talks to us
        tuh_hid_set_report(addr, idx, 0, HID_REPORT_TYPE_OUTPUT, &leds, 1);
    } else {
        n_mouse++;
    }
    tuh_hid_receive_report(addr, idx);
}

void tuh_hid_umount_cb(uint8_t addr, uint8_t idx) {
    hslot_t *h = find(addr, idx);
    if (!h)
        return;
    if (h->type == HID_ITF_PROTOCOL_KEYBOARD && n_kbd && --n_kbd == 0)
        controls_keyboard_gone();
    if (h->type == HID_ITF_PROTOCOL_MOUSE && n_mouse && --n_mouse == 0)
        controls_mouse_gone();
    h->type = 0;
}

void tuh_hid_report_received_cb(uint8_t addr, uint8_t idx, const uint8_t *r, uint16_t len) {
    const hslot_t *h = find(addr, idx);
    if (h && h->type == HID_ITF_PROTOCOL_MOUSE && len >= 3)
        controls_mouse(r[0], (int8_t)r[1], (int8_t)r[2], len >= 4 ? (int8_t)r[3] : 0);
    else if (h && h->type == HID_ITF_PROTOCOL_KEYBOARD && len >= 8)
        controls_keyboard(r[0], r + 2);
    tuh_hid_receive_report(addr, idx);
}

#else // XLBuddy

void usb_init(void) {}
void usb_task(void) {}
bool usb_over_current(void) { return false; }
uint8_t usb_mice(void) { return 0; }
uint8_t usb_keyboards(void) { return 0; }

#endif
