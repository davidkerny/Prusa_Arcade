// prusa_duke3d: replaces next-hack's Port/main.h (MGM240 board config) for xBuddy and the PC host test.
#ifndef MAIN_H
#define MAIN_H
#include <stdbool.h>
#include <stdint.h>
#include "macros.h"
#ifndef __ASM
#define __ASM __asm
#endif
#define FULL_FRAMEBUFFER                  1
#define DISABLE_CACHING_TEXTURE_TO_FLASH  0
#define TEST_DISABLE_ASYNCH_LOAD          0
#define FAST_CPU_SMALL_FLASH              0
#define CORRECT_TABLE_ERROR               1
#define CACHE_ALL_COLORMAP_TO_RAM         0
#define DEMO_SUPPORT                      0
#define HAS_NETWORK                       0
#define MG24                              1
#define DEBUG_SETUP                       0
#define DEBUG_OUT_PRINTF                  1
#define USE_SHARED_USART                  0
#define ENABLE_MUSIC                      0
#define MUSIC_NUM_SAMPLES                 1024
// next-hack's gamepad: its key table (engine/game/keyboard.c), bindings (_functio.h) and
// joystick (game.c). Was 0 with BOARD_THEGAMEPAD_ARDUINONANOMATTER undefined (so 0 too).
#include "boards.h"
#define BOARD                             BOARD_THEGAMEPAD_ARDUINONANOMATTER
#define SCREEN_WIDTH                      320
#define SCREEN_HEIGHT                     240
#define DRAW_BUFFER_HEIGHT                240
#define SET_FLASH_MODE()
unsigned int I_GetTimeMicrosecs(void);
#include <assert.h>
void xb_engine_error(void) __attribute__((noreturn)); // the engine's Error(): message already printed
#undef NVIC_SystemReset // CMSIS's, when core_cm4.h came first
#define NVIC_SystemReset() xb_engine_error()
// display.c reads TICK_TIMER->CNT: a 1 MHz counter here (I_GetTimeMicrosecs).
typedef struct { uint32_t CNT; } xb_tick_timer_t;
#define TICK_TIMER                        (&(xb_tick_timer_t){ I_GetTimeMicrosecs() })
#define TICK_TIMER_FREQUENCY_HZ           1000000UL
#define TIMER_TICKS_PER_MILLISECOND       1000UL
#endif
