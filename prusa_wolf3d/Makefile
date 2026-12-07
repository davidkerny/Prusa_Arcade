# Wolfenstein 3D for Prusa printers with an xBuddy board (MK3.5, MK3.9, MK4, MK4S, CORE One,
# CORE One L) or an XLBuddy board (XL).
#
#   make DATA=path/to/wl1 bbf   -> build/prusa_wolf3d-<printer>-<version>.bbf for every printer:
#                                  tools/wolf_data.py (the data folder -> one pack) -> attach
#                                  to the firmware -> pack
#   make DATA=path/to/wl1 host-test
#                               -> the engine with the data on a PC, scripted through every map:
#                                  screenshots in build/host/shots, a contact sheet
#   make unit-test              -> knob, touch, fans, LEDs and safe state on a PC
#
# DATA is a folder with the original files of Wolfenstein 3D 1.4: the shareware episode
# (VSWAP.WL1, MAPHEAD.WL1, GAMEMAPS.WL1, VGAHEAD/VGADICT/VGAGRAPH.WL1, AUDIOHED/AUDIOT.WL1)
# or the full game (*.WL6). The engine is compiled for the version found there.
# MUSIC=off leaves the songs out; MAPS=0-9 keeps only some maps (wolf_data.py --maps).
# The version comes from the file VERSION: in the .bbf names and header, in the menu.

CROSS   ?= arm-none-eabi-
CC      := $(CROSS)gcc
OBJCOPY := $(CROSS)objcopy
SIZE    := $(CROSS)size
PYTHON  ?= python3
HOSTCC  ?= gcc

BUILD   := build
VERSION := $(shell cat VERSION)
MUSIC   ?= on
MAPS    ?=

ENGINE_SRC := $(filter-out engine/wl_debug.c,$(wildcard engine/*.c))
PORT_SRC   := port/ca.c port/in.c port/pm.c port/sd.c port/vh.c port/vl.c
BOARD_SRC  := port/board_glue.c
PLAT_SRC   := $(wildcard platform/xbuddy/*.c)

# The data decides the version the engine is built for (tools/wolf_data.py --flags).
DATAFLAGS = $(shell cat $(BUILD)/data-flags.txt 2>/dev/null)

CPU     := -mcpu=cortex-m4 -mthumb -mfpu=fpv4-sp-d16 -mfloat-abi=hard
DEFS     = -DXBUDDY -DSTM32F427xx -DXB_VERSION=\"$(VERSION)\" -DVERSIONALREADYCHOSEN $(DATAFLAGS)
INC     := -Iport -Iengine -Iplatform/xbuddy -Ithird_party/cmsis
WARN    := -Wall -Wno-unused-function -Wno-unused-but-set-variable -Wno-misleading-indentation \
           -Wno-address-of-packed-member -Wno-char-subscripts -Wno-unused-variable \
           -Wno-dangling-else -Wno-parentheses
CFLAGS   = $(CPU) $(DEFS) $(INC) $(WARN) -std=gnu11 -O2 -g -ffunction-sections -fdata-sections \
           -fno-common -fno-strict-aliasing $(CFLAGS_EXTRA)
LDFLAGS := $(CPU) -T platform/xbuddy/xbuddy.ld -nostartfiles --specs=nano.specs \
           -Wl,--gc-sections -Wl,--print-memory-usage

ARM_ENGINE := $(patsubst %.c,$(BUILD)/arm/%.o,$(ENGINE_SRC) $(PORT_SRC) $(BOARD_SRC))
ARM_XBUDDY := $(patsubst %.c,$(BUILD)/arm/%.o,$(PLAT_SRC))
ARM_XL     := $(patsubst platform/xbuddy/%.c,$(BUILD)/arm/platform-xl/%.o,$(PLAT_SRC))

all: $(BUILD)/wolf-xbuddy.bin $(BUILD)/wolf-xl.bin

# --- game data ------------------------------------------------------------------------
ifneq ($(DATA),)
$(BUILD)/data-config.txt: FORCE
	@mkdir -p $(BUILD)
	@echo "$(abspath $(DATA)) $(MUSIC) $(MAPS)" | cmp -s - $@ || echo "$(abspath $(DATA)) $(MUSIC) $(MAPS)" > $@

$(BUILD)/wolf.pack $(BUILD)/data-flags.txt &: $(BUILD)/data-config.txt tools/wolf_data.py
	$(PYTHON) tools/wolf_data.py $(DATA) $(BUILD)/wolf.pack --flags $(BUILD)/data-flags.txt \
	    --music $(MUSIC) $(if $(MAPS),--maps $(MAPS))
else
$(BUILD)/data-flags.txt:
	@echo "Set DATA=<folder with the Wolfenstein 3D files (VSWAP.WL1 ...)>"; exit 1
endif

# Recompile everything when the flags change (another data version, CFLAGS_EXTRA).
$(BUILD)/cflags.txt: $(BUILD)/data-flags.txt FORCE
	@echo "$(CFLAGS)" | cmp -s - $@ || echo "$(CFLAGS)" > $@

$(BUILD)/arm/%.o: %.c $(BUILD)/cflags.txt
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -MMD -MP -c $< -o $@

$(BUILD)/arm/platform-xl/%.o: platform/xbuddy/%.c $(BUILD)/cflags.txt
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -DXB_XL=1 -MMD -MP -c $< -o $@

$(BUILD)/wolf-xbuddy.elf: $(ARM_ENGINE) $(ARM_XBUDDY) platform/xbuddy/xbuddy.ld
	$(CC) $(LDFLAGS) -Wl,-Map=$(@:.elf=.map) $(ARM_ENGINE) $(ARM_XBUDDY) -lm -o $@
	$(SIZE) $@

$(BUILD)/wolf-xl.elf: $(ARM_ENGINE) $(ARM_XL) platform/xbuddy/xbuddy.ld
	$(CC) $(LDFLAGS) -Wl,-Map=$(@:.elf=.map) $(ARM_ENGINE) $(ARM_XL) -lm -o $@
	$(SIZE) $@

%.bin: %.elf
	$(OBJCOPY) -O binary $< $@

# Firmware + data -> one image per board, checked against the 1919 KB the bootloader gives us.
$(BUILD)/%-data.bin: $(BUILD)/%.bin $(BUILD)/wolf.pack tools/attach_data.py
	$(PYTHON) tools/attach_data.py $< $(BUILD)/wolf.pack $@

bbf: $(BUILD)/wolf-xbuddy-data.bin $(BUILD)/wolf-xl-data.bin
	rm -f $(BUILD)/*.bbf
	$(PYTHON) tools/pack_bbf.py $(BUILD)/wolf-xbuddy-data.bin $(BUILD) $(VERSION) mk4 mk3.5 coreone coreonel
	$(PYTHON) tools/pack_bbf.py $(BUILD)/wolf-xl-data.bin $(BUILD) $(VERSION) xl

# --- PC test ----------------------------------------------------------------------------
# The same engine and port sources and the board's input.c (fake pins) built for the PC;
# the data pack is read from the file. A script plays through every map in the data
# (tools/host_test/host.c); screenshots in build/host/shots, a contact sheet in
# build/host/contact-sheet.png. Any error fails the test.
HOST        := $(BUILD)/host
HOST_CFLAGS  = -O1 -g -DXBUDDY -DXB_HOST -DXB_VERSION=\"$(VERSION)\" -DVERSIONALREADYCHOSEN $(DATAFLAGS) \
               -Iport -Iengine -Itools/host_test -Itools/unit_test/fake -Iplatform/xbuddy \
               -std=gnu11 -fno-strict-aliasing -fno-common -w -fsanitize=address,undefined -fno-sanitize=shift-base # the engine shifts negative fixed-point values, as gcc does fine
HOST_SRC    := $(ENGINE_SRC) $(PORT_SRC) tools/host_test/host.c
HOST_OBJS   := $(patsubst %.c,$(HOST)/%.o,$(HOST_SRC)) $(HOST)/src/input.o

$(HOST)/%.o: %.c $(BUILD)/cflags.txt
	@mkdir -p $(dir $@)
	$(HOSTCC) $(HOST_CFLAGS) -MMD -MP -c $< -o $@

# input.c is compiled from a copy, so that it finds the fake board.h and touch.h
$(HOST)/src/input.o: platform/xbuddy/input.c platform/xbuddy/input.h $(BUILD)/cflags.txt
	@mkdir -p $(HOST)/src
	cp platform/xbuddy/input.c platform/xbuddy/input.h $(HOST)/src/
	$(HOSTCC) $(HOST_CFLAGS) -c $(HOST)/src/input.c -o $@

$(HOST)/wolf-host: $(HOST_OBJS)
	$(HOSTCC) -fsanitize=address,undefined -o $@ $^ -lm

host-test: $(HOST)/wolf-host $(BUILD)/wolf.pack
	rm -rf $(HOST)/shots && mkdir -p $(HOST)/shots
	(cd $(HOST) && ./wolf-host ../wolf.pack shots > run.log 2>&1); s=$$?; \
	    grep -E "^(level|intermission|door|shot|secret|cheat|music|snap|quit|OK|\*\*\*)" $(HOST)/run.log; \
	    $(PYTHON) tools/host_test/contact_sheet.py $(HOST)/shots $(HOST)/contact-sheet.png; exit $$s

# --- PC unit test of the knob, fan, LED and safe state logic --------------------------
UNIT     := $(BUILD)/unit
UNIT_CC  := $(HOSTCC) -O1 -g -Wall -Wextra -Iport '-DOTP_BASE=((unsigned long)fake_otp)'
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

clean:
	rm -rf $(BUILD)

FORCE:

.PHONY: all bbf clean host-test unit-test FORCE
-include $(ARM_ENGINE:.o=.d) $(ARM_XBUDDY:.o=.d) $(ARM_XL:.o=.d) $(HOST_OBJS:.o=.d)
