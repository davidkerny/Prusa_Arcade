# Duke Nukem 3D for Prusa printers with an xBuddy board (MK3.5, MK3.9, MK4, MK4S, CORE One,
# CORE One L) or an XLBuddy board (XL). EARLY SCAFFOLD: the engine in engine/ is not built yet.
#
#   make bbf          -> build/prusa_duke3d-<printer>-<version>.bbf: the board test stub
#                        (port/main.c), no game data
#   make unit-test    -> knob, touch, fans, LEDs and safe state on a PC (from prusa_wolf3d)
#   make GRP=path/to/DUKE3D.GRP grp-report
#                     -> what of the GRP would have to fit in the 1919 KB of internal flash
#
# The version comes from the file VERSION: in the .bbf names and header, on the screen.

CROSS   ?= arm-none-eabi-
CC      := $(CROSS)gcc
OBJCOPY := $(CROSS)objcopy
SIZE    := $(CROSS)size
PYTHON  ?= python3
HOSTCC  ?= gcc

BUILD   := build
VERSION := $(shell cat VERSION)

PORT_SRC   := port/main.c
PLAT_SRC   := $(wildcard platform/xbuddy/*.c)

CPU     := -mcpu=cortex-m4 -mthumb -mfpu=fpv4-sp-d16 -mfloat-abi=hard
DEFS     = -DXBUDDY -DSTM32F427xx -DXB_VERSION=\"$(VERSION)\"
INC     := -Iport -Iplatform/xbuddy -Ithird_party/cmsis
WARN    := -Wall -Wno-unused-function
CFLAGS   = $(CPU) $(DEFS) $(INC) $(WARN) -std=gnu11 -O2 -g -ffunction-sections -fdata-sections \
           -fno-common -fno-strict-aliasing $(CFLAGS_EXTRA)
LDFLAGS := $(CPU) -T platform/xbuddy/xbuddy.ld -nostartfiles --specs=nano.specs \
           -Wl,--gc-sections -Wl,--print-memory-usage

ARM_PORT   := $(patsubst %.c,$(BUILD)/arm/%.o,$(PORT_SRC))
ARM_XBUDDY := $(patsubst %.c,$(BUILD)/arm/%.o,$(PLAT_SRC))
ARM_XL     := $(patsubst platform/xbuddy/%.c,$(BUILD)/arm/platform-xl/%.o,$(PLAT_SRC))

all: $(BUILD)/duke-xbuddy.bin $(BUILD)/duke-xl.bin

$(BUILD)/cflags.txt: FORCE
	@mkdir -p $(BUILD)
	@echo "$(CFLAGS)" | cmp -s - $@ || echo "$(CFLAGS)" > $@

$(BUILD)/arm/%.o: %.c $(BUILD)/cflags.txt
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -MMD -MP -c $< -o $@

$(BUILD)/arm/platform-xl/%.o: platform/xbuddy/%.c $(BUILD)/cflags.txt
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -DXB_XL=1 -MMD -MP -c $< -o $@

$(BUILD)/duke-xbuddy.elf: $(ARM_PORT) $(ARM_XBUDDY) platform/xbuddy/xbuddy.ld
	$(CC) $(LDFLAGS) -Wl,-Map=$(@:.elf=.map) $(ARM_PORT) $(ARM_XBUDDY) -lm -o $@
	$(SIZE) $@

$(BUILD)/duke-xl.elf: $(ARM_PORT) $(ARM_XL) platform/xbuddy/xbuddy.ld
	$(CC) $(LDFLAGS) -Wl,-Map=$(@:.elf=.map) $(ARM_PORT) $(ARM_XL) -lm -o $@
	$(SIZE) $@

%.bin: %.elf
	$(OBJCOPY) -O binary $< $@

bbf: $(BUILD)/duke-xbuddy.bin $(BUILD)/duke-xl.bin
	rm -f $(BUILD)/*.bbf
	$(PYTHON) tools/pack_bbf.py $(BUILD)/duke-xbuddy.bin $(BUILD) $(VERSION) mk4 mk3.5 coreone coreonel
	$(PYTHON) tools/pack_bbf.py $(BUILD)/duke-xl.bin $(BUILD) $(VERSION) xl

grp-report:
	@test -n "$(GRP)" || { echo "Set GRP=<path to DUKE3D.GRP>"; exit 1; }
	$(PYTHON) tools/grp_report.py $(GRP)

# --- PC unit test of the knob, fan, LED and safe state logic (prusa_wolf3d's, unchanged) --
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

.PHONY: all bbf clean grp-report unit-test FORCE
-include $(ARM_PORT:.o=.d) $(ARM_XBUDDY:.o=.d) $(ARM_XL:.o=.d)
