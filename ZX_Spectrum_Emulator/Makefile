# ZX Spectrum emulator for Prusa MK4 / MK3.5 / Core One (xBuddy board).
#
#   make            firmware: build/zx-mk4.elf/.bin and build/zx-<printer>-<version>.bbf
#   make host       PC test runner (build/zxhost): runs games headless, takes screenshots
#   make test       host build + the tests in tests/
#   make clean

VERSION := $(shell cat VERSION)
BUILD   := build

# ---------------------------------------------------------------------------
# Firmware
# ---------------------------------------------------------------------------

CC      := arm-none-eabi-gcc
OBJCOPY := arm-none-eabi-objcopy
SIZE    := arm-none-eabi-size

TUSB := third_party/tinyusb/src

FW_SRC := \
	third_party/z80emu/z80emu.c \
	$(wildcard src/zx/*.c) \
	$(wildcard src/app/*.c) \
	$(wildcard src/ui/*.c) \
	$(wildcard platform/xbuddy/*.c) \
	third_party/fatfs/ff.c third_party/fatfs/ffunicode.c \
	$(TUSB)/tusb.c $(TUSB)/common/tusb_fifo.c \
	$(TUSB)/host/usbh.c $(TUSB)/host/hub.c \
	$(TUSB)/class/hid/hid_host.c $(TUSB)/class/msc/msc_host.c \
	$(TUSB)/portable/synopsys/dwc2/hcd_dwc2.c $(TUSB)/portable/synopsys/dwc2/dwc2_common.c

FW_INC := -Isrc/zx -Isrc/app -Isrc/fs -Isrc/ui -Iplatform/xbuddy -Ithird_party/z80emu \
	-Ithird_party/cmsis -Ithird_party/fatfs -I$(TUSB)

ARCH    := -mcpu=cortex-m4 -mthumb -mfpu=fpv4-sp-d16 -mfloat-abi=hard
FW_CFLAGS := $(ARCH) -std=gnu11 -O2 -g -Wall -Wextra -Wno-unused-parameter \
	-ffunction-sections -fdata-sections -fno-common -fno-strict-aliasing -DSTM32F427xx $(FW_INC)
FW_LDFLAGS := $(ARCH) -T platform/xbuddy/xbuddy.ld -Wl,--gc-sections -Wl,-Map=$(BUILD)/zx-mk4.map \
	--specs=nano.specs -nostartfiles -Wl,--no-warn-rwx-segments

FW_OBJ := $(patsubst %.c,$(BUILD)/fw/%.o,$(FW_SRC))

all: $(BUILD)/zx-mk4.bin bbf

$(BUILD)/fw/%.o: %.c
	@mkdir -p $(dir $@)
	$(CC) $(FW_CFLAGS) -MMD -MP -c $< -o $@

# third-party code: their warnings are not ours
$(BUILD)/fw/third_party/%.o: FW_CFLAGS += -w
$(BUILD)/fw/platform/xbuddy/board.o: FW_CFLAGS += -Wno-override-init # vector table defaults

$(BUILD)/zx-mk4.elf: $(FW_OBJ) platform/xbuddy/xbuddy.ld
	$(CC) $(FW_LDFLAGS) $(FW_OBJ) -lc -lm -o $@
	$(SIZE) $@

$(BUILD)/zx-mk4.bin: $(BUILD)/zx-mk4.elf
	$(OBJCOPY) -O binary $< $@

bbf: $(BUILD)/zx-mk4.bin
	python3 tools/pack_bbf.py $< $(BUILD) $(VERSION)

# ---------------------------------------------------------------------------
# PC test build
# ---------------------------------------------------------------------------

HOST_SRC := third_party/z80emu/z80emu.c $(wildcard src/zx/*.c) $(wildcard src/app/*.c) \
	$(wildcard src/ui/*.c) $(wildcard platform/host/*.c)
HOST_CFLAGS := -O2 -g -Wall -Wextra -Wno-unused-parameter -Isrc/zx -Isrc/app -Isrc/fs -Isrc/ui \
	-Iplatform/host -Ithird_party/z80emu

host: $(BUILD)/zxhost

$(BUILD)/zxhost: $(HOST_SRC) $(wildcard src/*/*.h platform/host/*.h)
	@mkdir -p $(BUILD)
	gcc $(HOST_CFLAGS) $(HOST_SRC) -o $@

test: host
	python3 tests/run_tests.py $(BUILD)/zxhost

clean:
	rm -rf $(BUILD)

.PHONY: all bbf host test clean

-include $(FW_OBJ:.o=.d)
