// The main loop: file browser -> game -> menu, on the printer (and in the PC build).
#include "app.h"

#include <string.h>

#include "emu.h"
#include "input.h"
#include "lcd.h"
#include "plat.h"
#include "settings.h"
#include "sound.h"
#include "tape.h"
#include "ui.h"
#include "video.h"

#define FRAME_SAMPLES 625u // 31250 Hz / 50 Hz

static bool choose_and_start(void) {
    for (;;) {
        char path[160];
        if (!ui_browse(path, sizeof path))
            return false; // back at the root: nothing chosen
        ui_message("Spoustim", path, UI_FG);
        if (emu_launch(path, settings.model)) {
            settings_load_game();
            return true;
        }
        ui_alert("Nejde spustit", emu_error());
    }
}

static void enter_game(void) {
    lcd_fill(0, 0, VID_W, VID_H, 0x000000);
    video_invalidate();
    input_set_ui_mode(false);
    sound_flush();
}

static void leave_game(void) {
    video_stop();
    sound_flush();
    input_set_ui_mode(true);
}

static void show_osk_if_needed(void) {
    if (input_osk_dirty() && video_idle()) {
        video_stop();
        input_osk_draw();
    }
}

void app_run(void) {
    input_init();
    ui_wait_for_drive();
    settings_load();

    // Main menu = the browser. "Back" at the top folder asks whether to quit.
    while (!choose_and_start()) {
        if (ui_confirm("Konec", "Restartovat do bootloaderu?\n\nTam lze z USB nahrat oficialni\nfirmware tiskarny (.bbf)."))
            plat_quit();
    }
    enter_game();

    uint32_t frame = 0, led_ms = 0;
    for (;;) {
        plat_poll();

        ui_event_t e;
        while (input_event(&e)) {
            if (e.type == EV_OSK) {
                input_osk_show(!input_osk_visible());
                if (!input_osk_visible())
                    video_invalidate();
            } else if (e.type == EV_QSAVE || e.type == EV_QLOAD || e.type == EV_MENU) {
                leave_game();
                if (e.type == EV_QSAVE) {
                    ui_message("Ukladam", "Ukladam pozici na USB disk...", UI_FG);
                    if (!emu_quick_save())
                        ui_alert("Chyba", "Pozici se nepodarilo ulozit.");
                } else if (e.type == EV_QLOAD) {
                    if (!emu_quick_load())
                        ui_alert("Nahrat pozici", "Pro tuto hru neni ulozena pozice.");
                } else {
                    const ui_result_t r = ui_game_menu();
                    if (r == UI_QUIT)
                        plat_quit();
                    if (r == UI_NEW_GAME)
                        choose_and_start(); // "back" from the browser returns to the game
                }
                enter_game();
                if (input_osk_visible())
                    input_osk_show(false), input_osk_show(true); // redraw it
                break;
            }
        }

        if (!plat_drive_ready() && tape_inserted()) {
            // the drive went away under a tape: stop reading it
            tape_eject();
        }

        show_osk_if_needed();

        const bool fast_before = tape_loader_active();
        if (!fast_before) {
            // pace on the audio clock: keep about two frames queued
            while (sound_buffered() > 2 * FRAME_SAMPLES)
                plat_poll();
        }

        input_build_matrix();
        emu_apply_typed_keys();
        const bool fast = emu_frame();
        frame++;
        if (fast) {
            sound_flush();
            if (frame % 8 == 0)
                video_frame_end(); // the loading screen and stripes, now and then
        } else {
            video_frame_end();
        }

        // status LEDs: the border colour, dimmed (only when the SPI is free)
        const uint32_t now = plat_ms();
        if (now - led_ms > 200 && video_idle()) {
            led_ms = now;
            const uint8_t b = zx.border;
            const uint8_t v = fast ? 255 : 48;
            plat_leds((b & 2) ? v : 0, (b & 4) ? v : 0, (b & 1) ? v : 0);
        }
    }
}
