/*
 * prusa_carma on the printer: what the game shows and what it reads, for the game's platform
 * layer. The game's 8-bit picture scaled to the display, the printer's own HUD in the margins
 * around it (the game's needs 320x200), a menu box over it, and the touchscreen and the knob as
 * the controls (MEETINGS.md, Controls). It knows nothing of BRender or Dethrace.
 *
 * The board is up before the first call (lcd_init(), touch_init(), the knob's pull-ups:
 * port/xb_demo.c, main()), then xgio_init(). A frame of the race:
 *
 *     xgio_input(&in, g_ms);
 *     ...the game's frame...
 *     xgio_present(pixels, 192, 120, 192);
 *     xgio_hud(&hud);
 *
 * A menu (after in.menu; the last frame presented once more first leaves a clean still picture
 * where pictures are interlaced):
 *
 *     do {
 *         xgio_message_box("PAUSE", lines, 3, selected);
 *         xgio_input(&in, g_ms);
 *         selected = ...moved by in.detents...;
 *     } while (!in.click);
 */
#ifndef XB_GAME_IO_H
#define XB_GAME_IO_H

#include <stdbool.h>
#include <stdint.h>

/* --------------------------------------------------------------------------------------- */
/* Switches (-D...)                                                                         */
/* --------------------------------------------------------------------------------------- */

/* The game's 192x120 on the 480x320 display: 2 = 384x240, 3 = 1.5x (288x180; of three pixels the
 * middle one is the mean of its neighbours, so all stay equally wide), 1 = 1:1. */
#ifndef XGIO_SCALE
#define XGIO_SCALE 2
#endif

/* What xgio_interlace() starts with. 1: a call pushes every other display row, the even ones, the
 * next call the odd ones: half the time on the SPI, and whatever moves looks combed (Kerny on the XL:
 * "proužkovaně"). 0: whole pictures; at 2x and 192x120 only what changed of each row is sent. */
#ifndef XGIO_INTERLACE
#define XGIO_INTERLACE 0
#endif

/* 1: the DMA's interrupt sends a picture piece by piece (xgio_push() returns at once): needs
 * xgio_dma_irq() in the vector table instead of lcd.c's handler (tools/printer/build_image.py).
 * 0: whoever waits for it does (tests). */
#ifndef XGIO_IRQ
#ifdef CARMA_PRINTER_IMAGE
#define XGIO_IRQ 1
#else
#define XGIO_IRQ 0
#endif
#endif

/* Display pixels a DMA transfer (a multiple of 6), two buffers of them (3 bytes a pixel) in RAM the
 * DMA can read: SRAM, not CCM. A transfer more costs ~1 us: 96 pixels against a whole row of 384
 * save 1.7 KB for 0.4 ms a frame (2x, interlaced). */
#ifndef XGIO_PIECE
#define XGIO_PIECE 96
#endif

/* Steering: a knob detent holds the steering key this long, further ones the same way add as much
 * each, up to XGIO_STEER_MAX_MS from the last one; a detent back drops what is left and steers the
 * other way.
 *
 * Why 100 ms: the car counts the key's frames, not its time. While it is down the wheels turn
 * faster every frame, after one frame without it they start again at 0 (car.c, ControlCar4): two
 * frames in a row turn them 3 times as far as one, four frames 10 times. So a detent has to cover
 * two frames at any frame time to expect (50-99 ms: 10-20 fps); 80 ms would make it one frame, a
 * third of the turn, as soon as a frame takes longer than that. On the engine's formulas at
 * 60 km/h one detent turns the car by ~1 degree, four quick ones by ~9, eight by ~35.
 * Why 400 ms: enough to take a new grip of the knob in a long corner (a twist is ~7 detents)
 * without a frame of straight wheels, and the car does not go on turning longer than that when
 * the hand stops; one detent back cuts it to about a third. */
#ifndef XGIO_STEER_MS
#define XGIO_STEER_MS 100
#endif
#ifndef XGIO_STEER_MAX_MS
#define XGIO_STEER_MAX_MS 400
#endif

/* The knob held this long opens the menu; shorter is the handbrake (MEETINGS.md, Kerny). */
#ifndef XGIO_MENU_MS
#define XGIO_MENU_MS 4000
#endif

/* A finger is down until the touch controller reports it lifted, as in the official firmware: one that
 * keeps still may go unreported for longer than 0.5 s (0.0.11 on the XL let the throttle go). Only
 * when the controller does not answer at all for this long are the pedals let go. */
#ifndef XGIO_TOUCH_LOST_MS
#define XGIO_TOUCH_LOST_MS 500
#endif

/* --------------------------------------------------------------------------------------- */
/* Display                                                                                  */
/* --------------------------------------------------------------------------------------- */

/* A black display, the HUD to be drawn anew, no control held (a press of the knob already going on
 * does nothing). At the start and whenever something else has drawn on the display. */
void xgio_init(void);

/* 256 colours, 0x00RRGGBB; copied. They show with the next picture. */
void xgio_set_palette(const uint32_t rgb[256]);

/* Pushes the picture (pitch bytes from row to row) scaled and centred; one too big for the display
 * loses its edges. Returns when the last byte is out: at 2x up to ~54 ms, less where the picture stays
 * the same, ~27 ms interlaced. A menu box goes: the first picture after it is pushed whole. */
void xgio_present(const uint8_t* pixels, int width, int height, int pitch);

/* The same without waiting: the pixels must stay as they are until xgio_wait(). Every function here
 * that draws waits first; anything else that uses the display (leds.c) must call xgio_wait(). */
void xgio_push(const uint8_t* pixels, int width, int height, int pitch);

/* Every other row a push from now on, or whole pictures (XGIO_INTERLACE above) */
void xgio_interlace(bool on);
bool xgio_interlaced(void);
void xgio_wait(void);
#if XGIO_IRQ
void xgio_dma_irq(void);
void xgio_stop(void); /* for the error screen: the push going on is dropped */
#endif

#define XGIO_MESSAGE_MAX 64 /* characters */

typedef struct {
    uint32_t clock_ms; /* shown as mm:ss.t, from 100 minutes on as mmm:ss */
    int32_t credits;
    uint16_t laps, laps_total;
    uint16_t peds, peds_total; /* killed, of how many */
    uint16_t speed;            /* km/h */
    uint8_t damage;            /* 0-99 % */
    uint8_t rivals;            /* cars still in the race */
    const char* message;       /* up to XGIO_MESSAGE_MAX characters; NULL or "": none */
    uint32_t message_until;    /* the time (now_ms) it goes; 0: stays until replaced */
    uint32_t now_ms;           /* for message_until */
} xgio_hud_t;

/* Draws what changed since the last call, character by character: ~0.16 ms each (~0.35 ms the
 * time's big ones). */
void xgio_hud(const xgio_hud_t* hud);

/* A box in the middle of the display: a title and up to 9 lines of up to 28 characters, line
 * `selected` marked (-1: none). Called again with other lines it is drawn again, with another
 * selection only the two lines are. It stays until the next xgio_present(). */
void xgio_message_box(const char* title, const char* const* lines, int n, int selected);

/* --------------------------------------------------------------------------------------- */
/* Controls                                                                                 */
/* --------------------------------------------------------------------------------------- */

typedef struct {
    /* held */
    bool accelerate; /* a finger on the left half of the screen, its upper half */
    bool brake;      /* ... its lower half (reverse at a standstill) */
    bool repair;     /* a finger on the right half, its lower half */
    bool handbrake;  /* the knob down, for less than XGIO_MENU_MS */
    int8_t steer;    /* the knob turned: -1 left, 1 right, 0 straight */
    /* in one call only */
    bool recover;   /* a finger came down on the right half, its upper half */
    bool menu;      /* the knob is down for XGIO_MENU_MS */
    bool click;     /* the knob let go before that: "select" in a menu */
    int8_t detents; /* the knob's turn since the last call, + = clockwise: moves in a menu */
} xgio_input_t;

/* Once a frame, now_ms from the board's clock. Two fingers at most (the touch controller's setting).
 * A finger keeps the job of the half it came down on until it is lifted: a thumb on the pedals may
 * slide from one to the other, and drifting over the middle it neither lets go nor calls a
 * recovery (which costs credits). While a menu box is shown the knob does not steer.
 * The knob's turns come from input_take_detents() (platform/xbuddy/input.c): input_update() takes
 * them too, so call only one of the two.
 * Reading the touch controller blocks for ~0.5 ms, ~2 ms with a finger down (its I2C is bit-banged). */
void xgio_input(xgio_input_t* in, uint32_t now_ms);

/* For the pause menu, since the start: the longest time a finger was down without a report, and how
 * often the touch controller did not answer. */
void xgio_touch_stats(uint32_t* silent_ms, uint32_t* errors);

#endif
