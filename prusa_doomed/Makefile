# Doom for Prusa printers with an xBuddy board (MK3.5, MK3.9, MK4, MK4S, CORE One,
# CORE One L) or an XLBuddy board (XL).
#
#   make                         -> build/doom-xbuddy.elf and build/doom-xl.elf (no WAD)
#   make IWAD=doom1.wad bbf      -> build/prusa_doomed-<printer>-<version>.bbf for every printer:
#                                   strip_wad.py (MAPS) -> prusa_face.py -> prusament.py
#                                   -> gba_wad.py -> attach -> pack
#   make IWAD=doom1.wad face-preview
#                                -> build/face-preview.png, the status bar faces before/after
#   make IWAD=doom1.wad spool-preview
#                                -> build/spool-preview.png, the frames of a story sprite (spoilers)
#   make IWAD=doom1.wad host-test
#                                -> plays the firmware's engine + WAD on the PC (smoke test)
#   make WAD=processed.wad bbf   -> same with a WAD already converted by tools/gba_wad.py
#   make HIRES=1 IWAD=doom1.wad bbf (or host-test)
#                                -> the hi-res build in build-hires/ (DETAILS.md)
#
# MAPS=E1M1,E1M9 by default: two maps are what fits next to the engine (see README.md).
# FACE=prusa by default: the status bar face gets Josef Prusa's cap, glasses and beard;
# FACE=doomguy keeps the original marine.
# The version comes from the file VERSION: in the .bbf names and header, in the main menu.

CROSS   ?= arm-none-eabi-
CC      := $(CROSS)gcc
OBJCOPY := $(CROSS)objcopy
SIZE    := $(CROSS)size
PYTHON  ?= python3

BUILD   := build
VERSION := $(shell cat VERSION)
# HIRES=1: the hi-res build, the 3D view at the display's 480 x 256 (DETAILS.md),
# into build-hires/: prusa_doomed-hires-<printer>-<version>.bbf, version <version>-hires in game.
ifdef HIRES
BUILD      := build-hires
HIRES_DEFS := -DXB_HIRES
VERSION_IN_GAME := $(VERSION)-hires
BBF_NAME   := prusa_doomed-hires
else
VERSION_IN_GAME := $(VERSION)
BBF_NAME   := prusa_doomed
endif
# Two images: the engine objects are shared, the platform is compiled once per board.
#   doom-xbuddy: MK3.5, MK3.9, MK4, MK4S, CORE One, CORE One L
#   doom-xl:     XL (platform built with -DXB_XL=1 into build/platform-xl)
IMAGES  := $(BUILD)/doom-xbuddy $(BUILD)/doom-xl

# __DATE__ (version.c) is the date of the last commit here, not of the build: the same
# commit gives the same .bbf. Without git, set SOURCE_DATE_EPOCH yourself.
SOURCE_DATE_EPOCH ?= $(shell git log -1 --format=%ct -- . 2>/dev/null)
ifneq ($(SOURCE_DATE_EPOCH),)
export SOURCE_DATE_EPOCH
endif

ENGINE_SRC := $(filter-out engine/source/i_main.c,$(wildcard engine/source/*.c))
PLAT_SRC   := $(wildcard platform/xbuddy/*.c)

CPU     := -mcpu=cortex-m4 -mthumb -mfpu=fpv4-sp-d16 -mfloat-abi=hard
DEFS    := -DXBUDDY -DSTM32F427xx -DXB_VERSION=\"$(VERSION_IN_GAME)\" $(HIRES_DEFS)
INC     := -Iengine/include -Iengine/source -Iplatform/xbuddy -Ithird_party/cmsis
WARN    := -Wall -Wno-unused-function -Wno-override-init -Wno-unused-but-set-variable
CFLAGS  := $(CPU) $(DEFS) $(INC) $(WARN) -std=gnu2x -O2 -g -ffunction-sections -fdata-sections \
           -fno-common -fno-strict-aliasing $(CFLAGS_EXTRA)
LDFLAGS := $(CPU) -T platform/xbuddy/xbuddy.ld -nostartfiles --specs=nano.specs \
           -Wl,--gc-sections -Wl,--print-memory-usage

ENGINE_OBJS := $(patsubst %.c,$(BUILD)/%.o,$(ENGINE_SRC)) $(BUILD)/engine/source/i_main.o
XBUDDY_OBJS := $(patsubst %.c,$(BUILD)/%.o,$(PLAT_SRC))
XL_OBJS     := $(patsubst platform/xbuddy/%.c,$(BUILD)/platform-xl/%.o,$(PLAT_SRC))
OBJS        := $(ENGINE_OBJS) $(XBUDDY_OBJS) $(XL_OBJS)

all: $(addsuffix .bin,$(IMAGES))

# Recompile everything when the flags change, e.g. CFLAGS_EXTRA=-DLEDS=0.
$(BUILD)/cflags.txt: FORCE
	@mkdir -p $(BUILD)
	@echo "$(CFLAGS)" | cmp -s - $@ || echo "$(CFLAGS)" > $@

$(BUILD)/%.o: %.c $(BUILD)/cflags.txt
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -MMD -MP -c $< -o $@

# The engine's main() becomes doom_main(); platform/xbuddy/system_glue.c owns main().
$(BUILD)/engine/source/i_main.o: engine/source/i_main.c $(BUILD)/cflags.txt
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -Dmain=doom_main -MMD -MP -c $< -o $@

$(BUILD)/platform-xl/%.o: platform/xbuddy/%.c $(BUILD)/cflags.txt
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -DXB_XL=1 -MMD -MP -c $< -o $@

$(BUILD)/doom-xbuddy.elf: $(ENGINE_OBJS) $(XBUDDY_OBJS) platform/xbuddy/xbuddy.ld
	$(CC) $(LDFLAGS) -Wl,-Map=$(@:.elf=.map) $(ENGINE_OBJS) $(XBUDDY_OBJS) -lm -o $@
	$(SIZE) $@

$(BUILD)/doom-xl.elf: $(ENGINE_OBJS) $(XL_OBJS) platform/xbuddy/xbuddy.ld
	$(CC) $(LDFLAGS) -Wl,-Map=$(@:.elf=.map) $(ENGINE_OBJS) $(XL_OBJS) -lm -o $@
	$(SIZE) $@

%.bin: %.elf
	$(OBJCOPY) -O binary $< $@

# --- WAD: original IWAD -> the maps that fit -> GBADoom's processed format --------
MAPS        ?= E1M1,E1M9
FACE        ?= prusa
STRIP_FLAGS ?=
GBAWAD      := $(BUILD)/gbawad
GBAWAD_CFLAGS := $(CPU) $(DEFS) -Iengine/include -Itools/gbawad -O2 -fdata-sections

# The dehackable tables, compiled for the engine's ARM layout; gba_wad.py copies the bytes.
$(GBAWAD)/infotables.o: tools/gbawad/infotables.cpp tools/gbawad/infotables.h \
                        engine/include/info.h engine/include/sounds.h
	@mkdir -p $(dir $@)
	$(CROSS)g++ $(GBAWAD_CFLAGS) -std=gnu++17 -c $< -o $@

$(GBAWAD)/texts.o: tools/gbawad/texts.c engine/include/deh_text.h
	@mkdir -p $(dir $@)
	$(CC) $(GBAWAD_CFLAGS) -std=gnu2x -c $< -o $@

ifneq ($(IWAD),)
WAD ?= $(BUILD)/doom-gba.wad

# Rebuild the WAD when IWAD, MAPS, STRIP_FLAGS or FACE change.
$(BUILD)/wad-config.txt: FORCE
	@mkdir -p $(BUILD)
	@echo "$(IWAD) $(MAPS) $(STRIP_FLAGS) $(FACE)" | cmp -s - $@ || echo "$(IWAD) $(MAPS) $(STRIP_FLAGS) $(FACE)" > $@

$(BUILD)/doom-strip.wad: $(IWAD) tools/strip_wad.py $(BUILD)/wad-config.txt
	$(PYTHON) tools/strip_wad.py $(IWAD) $@ --maps $(MAPS) $(STRIP_FLAGS)

$(BUILD)/doom-face.wad: $(BUILD)/doom-strip.wad tools/prusa_face.py
	$(PYTHON) tools/prusa_face.py $< $@

FACE_WAD := $(if $(filter doomguy,$(FACE)),$(BUILD)/doom-strip.wad,$(BUILD)/doom-face.wad)

# The Prusament spool of the easter egg (engine/source/p_prusament.c), with either face.
$(BUILD)/doom-spool.wad: $(FACE_WAD) tools/prusament.py tools/prusa_face.py
	$(PYTHON) tools/prusament.py $< $@

$(BUILD)/doom-gba.wad: $(BUILD)/doom-spool.wad tools/gba_wad.py $(GBAWAD)/infotables.o $(GBAWAD)/texts.o
	$(PYTHON) tools/gba_wad.py $< $@ --tables $(GBAWAD)/infotables.o --texts $(GBAWAD)/texts.o

face-preview: $(BUILD)/doom-strip.wad
	$(PYTHON) tools/prusa_face.py $< $(BUILD)/face-preview.wad --preview $(BUILD)/face-preview.png
	@rm -f $(BUILD)/face-preview.wad

spool-preview: $(BUILD)/doom-strip.wad
	$(PYTHON) tools/prusament.py $< $(BUILD)/spool-preview.wad --preview $(BUILD)/spool-preview.png
	@rm -f $(BUILD)/spool-preview.wad
endif

wad: $(WAD)

# Engine + WAD -> one image per board, checked against the 1919 KB the bootloader gives us.
$(BUILD)/%-wad.bin: $(BUILD)/%.bin $(WAD)
	@test -n "$(WAD)" || (echo "Set IWAD=<original doom1.wad> (or WAD=<processed WAD>)"; exit 1)
	$(PYTHON) tools/attach_wad.py $< $(WAD) $@

bbf: $(BUILD)/doom-xbuddy-wad.bin $(BUILD)/doom-xl-wad.bin
	rm -f $(BUILD)/*.bbf
	BBF_NAME=$(BBF_NAME) $(PYTHON) tools/pack_bbf.py $(BUILD)/doom-xbuddy-wad.bin $(BUILD) $(VERSION) mk4 mk3.5 coreone coreonel
	BBF_NAME=$(BBF_NAME) $(PYTHON) tools/pack_bbf.py $(BUILD)/doom-xl-wad.bin $(BUILD) $(VERSION) xl

# Hear the music player on a PC: renders what the speaker would get into WAV files,
# the song alone, with a pistol shot every second, and with the fanfare at 8 s. Prints
# the sound per 10 s window (the song loops, so no window may drop to 0 %), and fails if
# the fanfare's tones are no longer the approved ones (tools/audio_preview/fanfare.txt).
#   make IWAD=doom1.wad SONG=D_E1M1 audio-preview
HOSTCC  ?= gcc
SONG    ?= D_E1M1
SECONDS ?= 240
audio-preview:
	@test -n "$(IWAD)" || (echo "Set IWAD=<original doom1.wad>"; exit 1)
	@mkdir -p $(BUILD)/preview/src
	cp tools/audio_preview/board.h tools/audio_preview/preview.c platform/xbuddy/audio.c platform/xbuddy/audio.h \
	    platform/xbuddy/sfx_synth.c platform/xbuddy/sfx_synth.h $(BUILD)/preview/src/
	$(HOSTCC) -O2 -Wall -o $(BUILD)/preview/preview $(BUILD)/preview/src/preview.c $(BUILD)/preview/src/audio.c \
	    $(BUILD)/preview/src/sfx_synth.c -lm
	$(PYTHON) tools/audio_preview/mus2mid.py $(IWAD) $(SONG) $(BUILD)/preview/$(SONG).mid
	$(BUILD)/preview/preview $(BUILD)/preview/$(SONG).mid $(BUILD)/preview/$(SONG).wav $(SECONDS)
	$(BUILD)/preview/preview $(BUILD)/preview/$(SONG).mid $(BUILD)/preview/$(SONG)-weapons.wav 30 weapons 2000
	$(BUILD)/preview/preview - - 6 fanfare 0 > $(BUILD)/preview/fanfare.log
	grep '^tone' $(BUILD)/preview/fanfare.log | diff tools/audio_preview/fanfare.txt - \
	    || { echo "*** the fanfare's tones differ from the approved ones"; exit 1; }
	$(BUILD)/preview/preview $(BUILD)/preview/$(SONG).mid $(BUILD)/preview/$(SONG)-fanfare.wav 20 fanfare 8000

# --- PC smoke test (needs gcc-multilib) --------------------------------------------
# The same -DXBUDDY engine sources built for 32-bit x86, the WAD linked in like in
# flash, the zone heap capped at the board's (XB_ZONE). A script plays the title,
# the menu, every map in the WAD (incl. a door opened by a click), the intermissions
# and the finale; screenshots in build/host/shots. Any I_Error fails the test.
HOST        := $(BUILD)/host
HOST_CFLAGS := -m32 -O1 -g -DXBUDDY -DXB_VERSION=\"$(VERSION_IN_GAME)\" $(HIRES_DEFS) -include stddef.h $(INC) -std=gnu2x -fno-strict-aliasing -fno-common -w
HOST_SRC    := $(filter-out engine/source/z_zone.c,$(ENGINE_SRC)) platform/xbuddy/sound_glue.c platform/xbuddy/sfx_synth.c \
               tools/host_test/host.c
HOST_OBJS   := $(patsubst %.c,$(HOST)/%.o,$(HOST_SRC)) $(HOST)/engine/source/i_main.o \
               $(HOST)/engine/source/z_zone.o $(HOST)/iwad.o

$(HOST)/%.o: %.c
	@mkdir -p $(dir $@)
	$(HOSTCC) $(HOST_CFLAGS) -MMD -MP -c $< -o $@

$(HOST)/engine/source/i_main.o: engine/source/i_main.c
	@mkdir -p $(dir $@)
	$(HOSTCC) $(HOST_CFLAGS) -Dmain=doom_main -c $< -o $@

$(HOST)/engine/source/z_zone.o: engine/source/z_zone.c
	@mkdir -p $(dir $@)
	$(HOSTCC) $(HOST_CFLAGS) -Dmalloc=host_zone_malloc -c $< -o $@

$(HOST)/iwad.o: tools/host_test/iwad.S $(WAD)
	@test -n "$(WAD)" || (echo "Set IWAD=<original doom1.wad> (or WAD=<processed WAD>)"; exit 1)
	@mkdir -p $(dir $@)
	$(HOSTCC) -m32 -c -DWAD_FILE='"$(abspath $(WAD))"' $< -o $@

$(HOST)/doom-host: $(HOST_OBJS)
	$(HOSTCC) -m32 -o $@ $^ -lm

host-test: $(HOST)/doom-host
	rm -rf $(HOST)/shots && mkdir -p $(HOST)/shots
	(cd $(HOST) && ./doom-host shots > run.log 2>&1); s=$$?; \
	    $(PYTHON) tools/host_test/ppm2png.py $(HOST)/shots; \
	    grep -E "^(level|exit|door|cheat|music|snap|easter|OK|\*\*\*)" $(HOST)/run.log; exit $$s

clean:
	rm -rf $(BUILD)

FORCE:

# --- PC unit test of the knob, fan, LED and safe state logic --------------------------
# input.c, fans.c, otp.c, leds.c and safe_state.c (twice: xBuddy and XLBuddy) unchanged,
# against the fake registers in tools/unit_test/fake.
UNIT     := $(BUILD)/unit
UNIT_CC  := $(HOSTCC) -O1 -g -Wall -Wextra -Iengine/include '-DOTP_BASE=((unsigned long)fake_otp)'
unit-test:
	@mkdir -p $(UNIT)/src
	cp tools/unit_test/platform_test.c tools/unit_test/fake/board.h tools/unit_test/fake/touch.h \
	    platform/xbuddy/input.c platform/xbuddy/input.h platform/xbuddy/fans.c platform/xbuddy/fans.h \
	    platform/xbuddy/otp.c platform/xbuddy/otp.h platform/xbuddy/safe_state.c \
	    platform/xbuddy/leds.c platform/xbuddy/leds.h platform/xbuddy/lcd.h $(UNIT)/src/
	$(UNIT_CC) -DXB_XL=0 -Dboard_safe_state=board_safe_state_xbuddy -Dboard_describe=board_describe_xbuddy \
	    -c $(UNIT)/src/safe_state.c -o $(UNIT)/safe_xbuddy.o
	$(UNIT_CC) -DXB_XL=1 -Dboard_safe_state=board_safe_state_xl -Dboard_describe=board_describe_xl \
	    -c $(UNIT)/src/safe_state.c -o $(UNIT)/safe_xl.o
	$(UNIT_CC) -o $(UNIT)/platform_test $(UNIT)/src/platform_test.c $(UNIT)/src/input.c \
	    $(UNIT)/src/fans.c $(UNIT)/src/otp.c $(UNIT)/src/leds.c $(UNIT)/safe_xbuddy.o $(UNIT)/safe_xl.o
	$(UNIT)/platform_test

.PHONY: all bbf wad clean audio-preview host-test unit-test face-preview spool-preview FORCE
-include $(OBJS:.o=.d) $(HOST_OBJS:.o=.d)
