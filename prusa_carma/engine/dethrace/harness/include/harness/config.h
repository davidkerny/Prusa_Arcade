#ifndef HARNESS_CONFIG_H
#define HARNESS_CONFIG_H

/* prusa_carma: const on tables nothing writes (flash on the printer); empty upstream */
#ifndef CARMA_CONST
#ifdef PRUSA_CARMA
#define CARMA_CONST const
#else
#define CARMA_CONST
#endif
#endif

#define MAX_PATH 1024

typedef enum tHarness_game_type {
    eGame_none,
    eGame_carmageddon,
    eGame_splatpack,
    eGame_carmageddon_demo,
    eGame_splatpack_demo,
    eGame_splatpack_xmas_demo,
} tHarness_game_type;

typedef enum {
    eGameLocalization_none,
    eGameLocalization_german,
    eGameLocalization_polish,
    eGameLocalization_french,
} tHarness_game_localization;

typedef struct tHarness_game_info {
    tHarness_game_type mode;
    tHarness_game_localization localization;
    struct {
        // different between carmageddon and splatpack
        char* INTRO_SMK_FILE;
        // different between demo and full game
        char* GERMAN_LOADSCRN;
        // some versions have an ascii table built-in, others provide it through KEYBOARD.COK
        int requires_ascii_table;
        // built-in keyboard look-up table for certain localized Carmageddon releases
        CARMA_CONST int* ascii_table;
        // built-in shifted keyboard look-up table for certain localized Carmageddon releases
        CARMA_CONST int* ascii_shift_table;
    } defines;
    int data_dir_has_3dfx_assets;
} tHarness_game_info;

#ifdef PRUSA_CARMA
/* No dethrace.ini on the printer: small fixed buffers (12.6 KB less RAM than upstream). */
#define HARNESS_NAME_LEN 32
#define HARNESS_DIR_LEN 128
#define HARNESS_GAME_DIRS 1
#else
#define HARNESS_NAME_LEN 256
#define HARNESS_DIR_LEN MAX_PATH
#define HARNESS_GAME_DIRS 10
#endif

typedef struct tHarness_game_dir {
    char name[HARNESS_NAME_LEN];
    char directory[HARNESS_DIR_LEN];
} tHarness_game_dir;

typedef struct tHarness_game_config {
    int enable_cd_check;
    int physics_per_frame;
    float fps;
    int freeze_timer;
    unsigned demo_timeout;
    int enable_diagnostics;
    float volume_multiplier;
    int start_full_screen;
    int gore_check;
    int sound_options;

    int verbose;
    int opengl_3dfx_mode;
    int game_completed;

    int install_signalhandler;
    int no_bind;
    char network_adapter_name[HARNESS_NAME_LEN];
    char platform_name[HARNESS_NAME_LEN];

    char selected_dir[HARNESS_DIR_LEN];
    int game_dirs_count;
    tHarness_game_dir game_dirs[HARNESS_GAME_DIRS];
    char default_game[HARNESS_NAME_LEN];
} tHarness_game_config;

extern tHarness_game_info harness_game_info;
extern tHarness_game_config harness_game_config;

#endif
