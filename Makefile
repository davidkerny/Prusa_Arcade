# Doom for Prusa xBuddy printers (MK3.5, MK3.9, MK4, MK4S, CORE One).
#
#   make                         -> build/doom-xbuddy.elf / .bin (engine only, no WAD)
#   make IWAD=doom1.wad bbf      -> build/doom-<printer>-<version>.bbf for every printer:
#                                   strip_wad.py (MAPS) -> prusa_face.py -> gba_wad.py
#                                   -> attach -> pack
#   make IWAD=doom1.wad face-preview
#                                -> build/face-preview.png, the status bar faces before/after
#   make IWAD=doom1.wad host-test
#                                -> plays the firmware's engine + WAD on the PC (smoke test)
#   make WAD=processed.wad bbf   -> same with a WAD already converted by tools/gba_wad.py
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
TARGET  := $(BUILD)/doom-xbuddy
VERSION := $(shell cat VERSION)

ENGINE_SRC := $(filter-out engine/source/i_main.c,$(wildcard engine/source/*.c))
PLAT_SRC   := $(wildcard platform/xbuddy/*.c)

CPU     := -mcpu=cortex-m4 -mthumb -mfpu=fpv4-sp-d16 -mfloat-abi=hard
DEFS    := -DXBUDDY -DSTM32F427xx -DXB_VERSION=\"$(VERSION)\"
INC     := -Iengine/include -Iengine/source -Iplatform/xbuddy -Ithird_party/cmsis
WARN    := -Wall -Wno-unused-function -Wno-override-init -Wno-unused-but-set-variable
CFLAGS  := $(CPU) $(DEFS) $(INC) $(WARN) -std=gnu2x -O2 -g -ffunction-sections -fdata-sections \
           -fno-common -fno-strict-aliasing $(CFLAGS_EXTRA)
LDFLAGS := $(CPU) -T platform/xbuddy/xbuddy.ld -nostartfiles --specs=nano.specs \
           -Wl,--gc-sections -Wl,-Map=$(TARGET).map -Wl,--print-memory-usage

OBJS := $(patsubst %.c,$(BUILD)/%.o,$(ENGINE_SRC) $(PLAT_SRC)) $(BUILD)/engine/source/i_main.o

all: $(TARGET).bin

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

$(TARGET).elf: $(OBJS) platform/xbuddy/xbuddy.ld
	$(CC) $(LDFLAGS) $(OBJS) -lm -o $@
	$(SIZE) $@

$(TARGET).bin: $(TARGET).elf
	$(OBJCOPY) -O binary $< $@

# --- WAD: original IWAD -> the maps that fit -> GBADoom's processed format --------
MAPS        ?= E1M1,E1M9
FACE        ?= prusa
STRIP_FLAGS ?=
GBAWAD      := $(BUILD)/gbawad
GBAWAD_CFLAGS := $(CPU) $(DEFS) -Iengine/include -Itools/gbawad -O2 -fdata-sections

# The dehackable tables, compiled for the engine's ARM layout; gba_wad.py copies the bytes.
$(GBAWAD)/infotables.o: tools/gbawad/infotables.cpp tools/gbawad/infotables.h
	@mkdir -p $(dir $@)
	$(CROSS)g++ $(GBAWAD_CFLAGS) -std=gnu++17 -c $< -o $@

$(GBAWAD)/texts.o: tools/gbawad/texts.c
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

$(BUILD)/doom-gba.wad: $(FACE_WAD) tools/gba_wad.py $(GBAWAD)/infotables.o $(GBAWAD)/texts.o
	$(PYTHON) tools/gba_wad.py $< $@ --tables $(GBAWAD)/infotables.o --texts $(GBAWAD)/texts.o

face-preview: $(BUILD)/doom-strip.wad
	$(PYTHON) tools/prusa_face.py $< $(BUILD)/face-preview.wad --preview $(BUILD)/face-preview.png
	@rm -f $(BUILD)/face-preview.wad
endif

wad: $(WAD)

# Engine + WAD -> one image, checked against the 1919 KB the bootloader gives us.
$(BUILD)/doom-xbuddy-wad.bin: $(TARGET).bin $(WAD)
	@test -n "$(WAD)" || (echo "Set IWAD=<original doom1.wad> (or WAD=<processed WAD>)"; exit 1)
	$(PYTHON) tools/attach_wad.py $(TARGET).bin $(WAD) $@

bbf: $(BUILD)/doom-xbuddy-wad.bin
	rm -f $(BUILD)/doom-*.bbf
	$(PYTHON) tools/pack_bbf.py $< $(BUILD) $(VERSION)

# Hear the music player on a PC: renders what the speaker would get into WAV files,
# the song alone and with a pistol shot every second. Prints the sound per 10 s window
# (the song loops, so no window may drop to 0 %).
#   make IWAD=doom1.wad SONG=D_E1M1 audio-preview
HOSTCC  ?= gcc
SONG    ?= D_E1M1
SECONDS ?= 240
audio-preview:
	@test -n "$(IWAD)" || (echo "Set IWAD=<original doom1.wad>"; exit 1)
	@mkdir -p $(BUILD)/preview/src
	cp tools/audio_preview/board.h tools/audio_preview/preview.c platform/xbuddy/audio.c platform/xbuddy/audio.h $(BUILD)/preview/src/
	$(HOSTCC) -O2 -Wall -o $(BUILD)/preview/preview $(BUILD)/preview/src/preview.c $(BUILD)/preview/src/audio.c -lm
	$(PYTHON) tools/audio_preview/mus2mid.py $(IWAD) $(SONG) $(BUILD)/preview/$(SONG).mid
	$(PYTHON) tools/audio_preview/extract_lump.py $(IWAD) DPPISTOL $(BUILD)/preview/DPPISTOL.lmp
	$(BUILD)/preview/preview $(BUILD)/preview/$(SONG).mid $(BUILD)/preview/$(SONG).wav $(SECONDS)
	$(BUILD)/preview/preview $(BUILD)/preview/$(SONG).mid $(BUILD)/preview/$(SONG)-pistol.wav 30 $(BUILD)/preview/DPPISTOL.lmp 1000

# --- PC smoke test (needs gcc-multilib) --------------------------------------------
# The same -DXBUDDY engine sources built for 32-bit x86, the WAD linked in like in
# flash, the zone heap capped at the board's (XB_ZONE). A script plays the title,
# the menu, every map in the WAD (incl. a door opened by a click), the intermissions
# and the finale; screenshots in build/host/shots. Any I_Error fails the test.
HOST        := $(BUILD)/host
HOST_CFLAGS := -m32 -O1 -g -DXBUDDY -DXB_VERSION=\"$(VERSION)\" -include stddef.h $(INC) -std=gnu2x -fno-strict-aliasing -fno-common -w
HOST_SRC    := $(filter-out engine/source/z_zone.c,$(ENGINE_SRC)) platform/xbuddy/sound_glue.c tools/host_test/host.c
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
	    grep -E "^(level|exit|door|music|snap|OK|\*\*\*)" $(HOST)/run.log; exit $$s

clean:
	rm -rf $(BUILD)

FORCE:

# --- PC unit test of the knob, fan and LED logic (input.c, fans.c, leds.c) ----------
unit-test:
	@mkdir -p $(BUILD)/unit/src
	cp tools/unit_test/platform_test.c tools/unit_test/fake/board.h tools/unit_test/fake/touch.h \
	    platform/xbuddy/input.c platform/xbuddy/input.h platform/xbuddy/fans.c platform/xbuddy/fans.h \
	    platform/xbuddy/leds.c platform/xbuddy/leds.h platform/xbuddy/lcd.h $(BUILD)/unit/src/
	$(HOSTCC) -O1 -g -Wall -Wextra -Iengine/include '-DOTP_BASE=((unsigned long)fake_otp)' \
	    -o $(BUILD)/unit/platform_test $(BUILD)/unit/src/platform_test.c $(BUILD)/unit/src/input.c \
	    $(BUILD)/unit/src/fans.c $(BUILD)/unit/src/leds.c
	$(BUILD)/unit/platform_test

.PHONY: all bbf wad clean audio-preview host-test unit-test face-preview FORCE
-include $(OBJS:.o=.d) $(HOST_OBJS:.o=.d)
