// Menus on the 480x320 display: file browser, in-game menu, messages, help.
#pragma once

#include <stdbool.h>
#include <stdint.h>

// Colours (0xRRGGBB)
#define UI_BG     0x000000
#define UI_FG     0xE0E0E0
#define UI_DIM    0x808080
#define UI_HEAD   0x0000B0
#define UI_SEL    0x00B0B0
#define UI_SEL_FG 0x000000
#define UI_WARN   0xFFD000
#define UI_ERR    0xFF4040

void ui_header(const char *title);
void ui_footer(const char *text);
void ui_message(const char *title, const char *text, uint32_t colour); // stays until redrawn
// Shows text and waits for any key / click / tap.
void ui_alert(const char *title, const char *text);
// Yes / no question: true = yes (click, Enter, tap).
bool ui_confirm(const char *title, const char *text);
// Waits for a USB drive; returns when one is mounted.
void ui_wait_for_drive(void);
// File browser. Returns true with the chosen file in out.
bool ui_browse(char *out, unsigned out_size);
// In-game menu. Returns what to do next.
typedef enum { UI_RESUME, UI_NEW_GAME, UI_QUIT } ui_result_t;
ui_result_t ui_game_menu(void);
void ui_help(void);
