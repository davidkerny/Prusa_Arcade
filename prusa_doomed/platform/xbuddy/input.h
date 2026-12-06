// Controls for Doom on a Prusa: jog knob + (optional) GT911 touch screen.
//
// Knob (all machines):
//   turn           = turn the player left/right (direct angle, like a mouse)
//   click          = fire one shot (when the knob comes back up; holding never autofires)
//                    "smart click": with a closed door or a switch right ahead (and no
//                    monster in the way) the click opens / presses it instead; when
//                    dead it restarts the level
//   hold 1 s       = menu (on the title screen a click is enough)
//   in menus:  turn = up/down, click = select, hold 1 s = back (closes the main menu)
//   hold 10 s      = "quit to the bootloader?" (click = yes, hold = no)
//
// Touch (left hand):
//   left half, hold in the TOP half    = walk forward
//   left half, hold in the BOTTOM half = walk backward
//   right half, tap                    = next weapon
//
// No touch screen found: double click toggles walking forward.
//
// Test cheat, on purpose not on the controls page: tap the right and left halves by
// turns, 20 times each, every tap at most 0.5 s after the one before = god mode on/off.
//
// "Always run" is on by default (Options menu can turn it off).
// Main menu > READ THIS! shows these controls on the printer.
#pragma once

#include <stdbool.h>
#include <stdint.h>

enum {
    VK_A = 1 << 0,
    VK_B = 1 << 1,
    VK_L = 1 << 2,
    VK_R = 1 << 3,
    VK_UP = 1 << 4,
    VK_DOWN = 1 << 5,
    VK_LEFT = 1 << 6,
    VK_RIGHT = 1 << 7,
    VK_START = 1 << 8,
    VK_SELECT = 1 << 9,
};

void input_init(bool has_touch);
// Call once per frame. attract = title screen / demo playing (a click opens the menu).
// Returns the virtual key bitmask (walking, menu navigation).
uint32_t input_update(bool menu_active, bool attract);
bool input_has_touch(void);
// true once after the knob has been held for 10 s: ask "quit to the bootloader?"
bool input_take_quit_prompt(void);
// Knob turns since the last call, in raw detents.
int input_take_detents(void);
