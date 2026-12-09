// Mouse, keyboard and the double tap forward -> the game's 16 keys (XK_*) and turning. See
// controls.h. The player's view of it: README.md, Controls.
#include "controls.h"

#include <string.h>

#include "duke_port.h"

// Double tap forward: a touch of the forward zone at most TAP_MS long, then the next one at most
// GAP_MS after it: a jump, held while that touch lasts (swims or flies up), at least JUMP_FRAMES.
#define TAP_MS 300
#define GAP_MS 300
#define JUMP_FRAMES 3
// Steps (a wheel notch, a menu move, a click in a menu): the key down PULSE frames, then up
// PULSE frames, so the game sees every press. A weapon key waits until the game takes it
// (xb_weapon_ready(): not during a weapon change or a shot), at most WAIT frames. At most QUEUE
// steps wait.
#define PULSE 2
#define WAIT 30
#define QUEUE 4
#define MENU_DY 40     // mouse counts forward / back per menu step
#define KEY_TURN 28800 // arrow keys, per second: 158 degrees, Duke's own running turn

enum { MB_LEFT = 1, MB_RIGHT = 2, MB_MIDDLE = 4, MB_BACK = 8, MB_FORWARD = 16 };
enum { MOD_LCTRL = 0x01, MOD_LSHIFT = 0x02, MOD_RCTRL = 0x10, MOD_RSHIFT = 0x20 };
enum { HID_LEFT = 0x50, HID_RIGHT = 0x4F };

// HID key code -> the key in the game, the key in a menu (0 = none). Duke's own keys are in
// engine/game/_functio.h; the XK_* names in port/duke_port.h say what each does in the game.
static const struct { uint8_t code; uint16_t game, menu; } keymap[] = {
    { 0x1A, XK_UP, XK_UP },             // W: walk forward
    { 0x52, XK_UP, XK_UP },             // up arrow
    { 0x16, XK_DOWN, XK_DOWN },         // S: walk backward
    { 0x51, XK_DOWN, XK_DOWN },         // down arrow
    { 0x04, XK_LEFT, XK_LEFT },         // A: strafe left
    { 0x07, XK_RIGHT, XK_RIGHT },       // D: strafe right
    { HID_LEFT, 0, XK_LEFT },           // arrows left / right: turn (controls_frame)
    { HID_RIGHT, 0, XK_RIGHT },
    { 0x2C, XK_JUMP, XK_ENTER },        // space: jump
    { 0x06, XK_CROUCH, 0 },             // C: crouch
    { 0x08, XK_USE, 0 },                // E: open / use
    { 0x28, XK_ENTER, XK_ENTER },       // Enter: use the inventory item
    { 0x58, XK_ENTER, XK_ENTER },       // keypad Enter
    { 0x29, XK_ESC, XK_ESC },           // Esc: menu / back
    { 0x2A, 0, XK_ESC },                // Backspace: back
    { 0x2B, XK_MAP, 0 },                // Tab: map
    { 0x30, XK_INVNEXT, 0 },            // ]: next inventory item
    { 0x34, XK_NEXTWEAPON, 0 },         // ': next weapon
    { 0x33, XK_PREVWEAPON, 0 },         // ;: previous weapon
};

static struct {
    int32_t dx, dy, wheel; // summed since the last frame
    uint8_t held;          // buttons down now
    uint8_t hit;           // pressed since the last frame: a click shorter than a frame counts
    uint8_t mask;          // held across a menu <-> game switch: ignored until released
} mouse;

static struct {
    uint8_t mods, keys[6]; // the last report
    uint8_t hit[6];        // pressed since the last frame
    uint8_t mask[6];       // held across a menu <-> game switch
} kbd;

static struct { uint16_t key[QUEUE]; uint8_t n, phase, left, wait; } steps; // phase: 0 idle, 1 down, 2 up
static struct { bool prev, tap, jump; uint8_t min; uint32_t down_ms, up_ms; } dtap;
static int32_t menu_dy, turn_rest;
static uint32_t last_ms;
static bool was_menu;

static bool listed(const uint8_t *l, uint8_t c)
{
    for (int i = 0; i < 6; i++)
        if (l[i] == c) return true;
    return false;
}

void controls_mouse(uint8_t buttons, int dx, int dy, int wheel)
{
    mouse.hit |= buttons & ~mouse.held;
    mouse.mask &= buttons;
    mouse.held = buttons;
    mouse.dx += dx;
    mouse.dy += dy;
    mouse.wheel += wheel;
}

void controls_mouse_gone(void) { memset(&mouse, 0, sizeof mouse); }

void controls_keyboard(uint8_t modifiers, const uint8_t keys[6])
{
    if (keys[0] == 1) return; // more keys than the report holds (ErrorRollOver): keep the last
    for (int i = 0; i < 6; i++) {
        if (keys[i] >= 4 && !listed(kbd.keys, keys[i]) && !listed(kbd.hit, keys[i]))
            for (int j = 0; j < 6; j++)
                if (!kbd.hit[j]) { kbd.hit[j] = keys[i]; break; }
        if (kbd.mask[i] && !listed(keys, kbd.mask[i])) kbd.mask[i] = 0;
    }
    kbd.mods = modifiers;
    memcpy(kbd.keys, keys, 6);
}

void controls_keyboard_gone(void) { memset(&kbd, 0, sizeof kbd); }

static void queue(uint16_t key)
{
    if (steps.n < QUEUE) steps.key[steps.n++] = key;
}

static uint16_t step(void)
{
    if (steps.phase == 0 && steps.n && (steps.key[0] & (XK_NEXTWEAPON | XK_PREVWEAPON)) && !xb_weapon_ready() &&
        ++steps.wait < WAIT)
        return 0;
    if (steps.phase == 0 && steps.n) {
        steps.phase = 1;
        steps.left = PULSE;
        steps.wait = 0;
    }
    if (steps.phase == 1) {
        const uint16_t k = steps.key[0];
        if (--steps.left == 0) {
            steps.phase = 2;
            steps.left = PULSE;
            steps.n--;
            memmove(steps.key, steps.key + 1, steps.n * sizeof steps.key[0]);
        }
        return k;
    }
    if (steps.phase == 2 && --steps.left == 0) steps.phase = 0;
    return 0;
}

static uint16_t double_tap(bool fwd, uint32_t now)
{
    if (fwd && !dtap.prev) { // touched
        if (dtap.tap && now - dtap.up_ms <= GAP_MS) {
            dtap.jump = true;
            dtap.min = JUMP_FRAMES;
        }
        dtap.tap = false;
        dtap.down_ms = now;
    } else if (!fwd && dtap.prev) { // let go: a tap, unless this touch was the jump
        dtap.tap = !dtap.jump && now - dtap.down_ms <= TAP_MS;
        dtap.up_ms = now;
        dtap.jump = false;
    }
    dtap.prev = fwd;
    if (!dtap.jump && !dtap.min) return 0;
    if (dtap.min) dtap.min--;
    return XK_JUMP;
}

uint16_t controls_frame(uint16_t keys, bool menu, uint32_t now_ms, int32_t *turn)
{
    uint32_t dt = now_ms - last_ms;
    last_ms = now_ms;
    if (dt > 100) dt = 100;
    if (menu != was_menu) { // what is held now acts again only once let go
        was_menu = menu;
        mouse.mask = mouse.held;
        mouse.hit = 0;
        mouse.dx = mouse.dy = mouse.wheel = 0;
        memcpy(kbd.mask, kbd.keys, 6);
        memset(kbd.hit, 0, 6);
        memset(&steps, 0, sizeof steps);
        memset(&dtap, 0, sizeof dtap);
        menu_dy = turn_rest = 0;
    }
    if (!menu) keys |= double_tap(keys & XK_UP, now_ms);

    // mouse
    const uint8_t mb = (mouse.held | mouse.hit) & ~mouse.mask, mb_new = mouse.hit & ~mouse.mask;
    int32_t w = mouse.wheel;
    if (menu) {
        if (mb_new & MB_LEFT) queue(XK_ENTER);
        if (mb_new & MB_RIGHT) queue(XK_ESC);
        menu_dy += mouse.dy;
        for (; menu_dy >= MENU_DY; menu_dy -= MENU_DY) queue(XK_DOWN);
        for (; menu_dy <= -MENU_DY; menu_dy += MENU_DY) queue(XK_UP);
        for (; w > 0; w--) queue(XK_UP);
        for (; w < 0; w++) queue(XK_DOWN);
    } else {
        *turn -= mouse.dx * CONTROLS_MOUSE_TURN;
        if (mb & MB_LEFT) keys |= XK_FIRE;
        if (mb & MB_RIGHT) keys |= XK_USE;
        if (mb & MB_MIDDLE) keys |= XK_CROUCH;
        if (mb & MB_BACK) keys |= XK_ENTER;      // use the inventory item
        if (mb & MB_FORWARD) keys |= XK_INVNEXT; // next inventory item
        for (; w > 0; w--) queue(XK_PREVWEAPON); // wheel away from the player
        for (; w < 0; w++) queue(XK_NEXTWEAPON);
    }
    mouse.hit = 0;
    mouse.dx = mouse.dy = mouse.wheel = 0;

    // keyboard: what is held and what was pressed since the last frame
    int turn_dir = 0;
    for (int l = 0; l < 2; l++) {
        const uint8_t *codes = l ? kbd.hit : kbd.keys;
        for (int i = 0; i < 6; i++) {
            const uint8_t c = codes[i];
            if (c < 4 || listed(kbd.mask, c)) continue;
            for (unsigned m = 0; m < sizeof keymap / sizeof keymap[0]; m++)
                if (keymap[m].code == c) keys |= menu ? keymap[m].menu : keymap[m].game;
            if (!menu && !l && c == HID_LEFT) turn_dir++;
            if (!menu && !l && c == HID_RIGHT) turn_dir--;
        }
    }
    memset(kbd.hit, 0, 6);
    if (!menu) {
        if (kbd.mods & MOD_LCTRL) keys |= XK_CROUCH;
        if (kbd.mods & MOD_RCTRL) keys |= XK_FIRE;
        if (kbd.mods & (MOD_LSHIFT | MOD_RSHIFT)) keys &= (uint16_t)~XK_RUN; // walk
        turn_rest += turn_dir * KEY_TURN * (int32_t)dt;
        *turn += turn_rest / 1000;
        turn_rest %= 1000;
    }
    return keys | step();
}
