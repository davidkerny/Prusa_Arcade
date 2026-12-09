# Quake (MG24Quake engine) for Prusa printers with an xBuddy board.
#
#   make DATA=path/to/id1 data      -> build/pak0conv.pak (tools/pakconv: sounds dropped,
#                                     models/maps in the MCU layout)
#   make DATA=path/to/id1 host-test -> the engine on a PC (ASan/UBSan, 32-bit like the MCU),
#                                     scripted through every map: build/host/run.log,
#                                     screenshots, contact sheet, per-level data sizes
#   make bbf                        -> build/prusa_quake-<printer>-<version>.bbf
#   make unit-test                  -> the board logic (knob, touch, fans, safe state) on a PC
#
# DATA is the folder with pak0.pak of Quake 1.06 shareware (or your registered id1).

CROSS   ?= arm-none-eabi-
CC      := $(CROSS)gcc
OBJCOPY := $(CROSS)objcopy
SIZE    := $(CROSS)size
PYTHON  ?= python3
HOSTCC  ?= gcc
BUILD   := build
VERSION := $(shell cat VERSION)

# 32-bit host build (pointer size as the MCU). Needs gcc multilib (Debian: gcc-multilib;
# Arch: lib32-glibc lib32-gcc-libs) or LIB32=<root of extracted lib32 packages>, see HANDOFF.md.
LIB32   ?=
ifneq ($(LIB32),)
M32     := -m32 -isystem $(LIB32)/usr/include -B$(LIB32)/usr/lib32 -L$(LIB32)/usr/lib32 \
           -Wl,--dynamic-linker=$(LIB32)/usr/lib32/ld-linux.so.2 -Wl,-rpath-link,$(LIB32)/usr/lib32
RUN32   := LD_LIBRARY_PATH=$(LIB32)/usr/lib32
else
M32     := -m32
RUN32   :=
endif

ENGINE_SRC := $(wildcard engine/*.c)
PORT_SRC   := port/sys_port.c port/snd_beep.c port/pcache.c port/data_port.c

# --- data -------------------------------------------------------------------------------
PAKCONV := $(BUILD)/pakconv
$(PAKCONV): $(wildcard tools/pakconv/*.c tools/pakconv/*.h)
	@mkdir -p $(BUILD)
	$(HOSTCC) -O2 -w -o $@ $(filter %.c,$^) -lm

$(BUILD)/pak0conv.pak: $(PAKCONV) $(DATA)/pak0.pak
	$(PAKCONV) $(DATA)/pak0.pak $@ > $(BUILD)/pakconv.log

# The stick file: pakprep (no sounds, no mip 0, half-size skins), then the MCU layout.
$(BUILD)/pak0prep.pak: $(DATA)/pak0.pak tools/pakprep.py
	@mkdir -p $(BUILD)
	$(PYTHON) tools/pakprep.py $< $@
$(BUILD)/PAK0SLIM.PAK: $(PAKCONV) $(BUILD)/pak0prep.pak
	$(PAKCONV) $(BUILD)/pak0prep.pak $@ > $(BUILD)/pakconv.log 2> $(BUILD)/pakconv.err

# -xflash builds: full animation, skins at 1/2 (the level data goes to the xFLASH cache)
$(BUILD)/pak0prepxf.pak: $(DATA)/pak0.pak tools/pakprep.py
	$(PYTHON) tools/pakprep.py $< $@ --full-frames --half-skins
$(BUILD)/PAK0XF.PAK: $(PAKCONV) $(BUILD)/pak0prepxf.pak
	$(PAKCONV) $(BUILD)/pak0prepxf.pak $@ > $(BUILD)/pakconvxf.log 2> $(BUILD)/pakconvxf.err

data: $(BUILD)/PAK0SLIM.PAK $(BUILD)/PAK0XF.PAK

# --- PC test ----------------------------------------------------------------------------
HOST       := $(BUILD)/host
LFS_FLAGS  := -Ithird_party/littlefs -DLFS_NO_MALLOC -DLFS_NO_DEBUG -DLFS_NO_WARN -DLFS_NO_ERROR
LFS_SRC    := port/xcache.c port/lfs_glue.c third_party/littlefs/lfs_util.c
HOST_FLAGS := $(M32) -O1 -g -std=gnu99 -fpermissive -w -DWIN32=1 -DXB_HOST -DPRUSA_QUAKE -DQUAKE_XFLASH $(LFS_FLAGS) -DXB_VERSION=\"$(VERSION)\" \
              -Iengine -Iport -Itools/host_test -fno-strict-aliasing -fno-common \
              -fsanitize=address,undefined -fno-sanitize=shift-base,alignment
HOST_SRC   := $(ENGINE_SRC) $(PORT_SRC) $(LFS_SRC) tools/host_test/host.c tools/host_test/host_plat.c
HOST_OBJS  := $(patsubst %.c,$(HOST)/%.o,$(HOST_SRC))

$(HOST)/%.o: %.c
	@mkdir -p $(dir $@)
	$(HOSTCC) $(HOST_FLAGS) -MMD -MP -c $< -o $@

$(HOST)/qhost: $(HOST_OBJS)
	$(HOSTCC) $(M32) -fsanitize=address,undefined -o $@ $^ -lm

host: $(HOST)/qhost $(HOST)/mkxflash

$(HOST)/mkxflash: tools/host_test/mkxflash.c third_party/littlefs/lfs.c third_party/littlefs/lfs_util.c
	$(HOSTCC) -O1 -g -w -Ithird_party/littlefs -o $@ $^

# the xFLASH cache on an emulated chip with an official-like littlefs (needs DATA=..., LIB32=...)
xflash-test: host $(BUILD)/PAK0XF.PAK
	tools/host_test/xflash_test.sh

# the flash cache heals itself after power cuts, garbage, failed writes (needs DATA=..., LIB32=...)
cache-test: host $(BUILD)/PAK0SLIM.PAK
	tools/host_test/cache_cut_test.sh 10

# play.txt: every shareware map (walk, shoot, screenshots, "mem" lines); demos.txt: timedemos.
# The flash cache region is emulated as on the printer (sectors 10-23, QHOST_REGION).
SCRIPT ?= play.txt
host-test: $(HOST)/qhost $(BUILD)/PAK0SLIM.PAK
	rm -rf $(HOST)/shots && mkdir -p $(HOST)/shots
	(cd $(HOST) && ASAN_OPTIONS=detect_leaks=0 $(RUN32) ./qhost ../PAK0SLIM.PAK shots ../../tools/host_test/$(SCRIPT) > run.log 2>&1); s=$$?; \
	    grep -E "^(level|snap|quit|OK|mem|\*\*\*)|runtime error|ERROR: AddressSanitizer" $(HOST)/run.log; \
	    $(PYTHON) tools/host_test/contact_sheet.py $(HOST)/shots $(HOST)/contact-sheet.png; exit $$s

# --- PC unit tests: the flash cache driver's range checks; fans, LEDs, safe state ----------
UNIT     := $(BUILD)/unit
UNIT_CC  := $(HOSTCC) -O1 -g -Wall -Wextra -Iport '-DOTP_BASE=((unsigned long)fake_otp)'
unit-test:
	@mkdir -p $(UNIT)/src
	$(HOSTCC) -O1 -g -Wall -Wextra -Iport/xbuddy -o $(UNIT)/flash_test tools/unit_test/flash_test.c \
	    port/xbuddy/flash_cache.c
	$(UNIT)/flash_test
	$(HOSTCC) -O1 -g -Wall -Wextra -Iport/xbuddy -o $(UNIT)/xflash_test tools/unit_test/xflash_test.c \
	    port/xbuddy/xflash.c
	$(UNIT)/xflash_test
	cp tools/unit_test/platform_test.c tools/unit_test/fake/board.h tools/unit_test/fake/touch.h \
	    port/xbuddy/fans.c port/xbuddy/fans.h port/xbuddy/otp.c port/xbuddy/otp.h port/xbuddy/safe_state.c \
	    port/xbuddy/leds.c port/xbuddy/leds.h port/xbuddy/lcd.h $(UNIT)/src/
	$(UNIT_CC) -DXB_XL=0 -Dboard_safe_state=board_safe_state_xbuddy -Dboard_describe=board_describe_xbuddy \
	    -c $(UNIT)/src/safe_state.c -o $(UNIT)/safe_xbuddy.o
	$(UNIT_CC) -DXB_XL=1 -Dboard_safe_state=board_safe_state_xl -Dboard_describe=board_describe_xl \
	    -c $(UNIT)/src/safe_state.c -o $(UNIT)/safe_xl.o
	$(UNIT_CC) -o $(UNIT)/platform_test $(UNIT)/src/platform_test.c \
	    $(UNIT)/src/fans.c $(UNIT)/src/otp.c $(UNIT)/src/leds.c $(UNIT)/safe_xbuddy.o $(UNIT)/safe_xl.o
	$(UNIT)/platform_test

# --- printer firmware -------------------------------------------------------------------
# One image for the xBuddy printers (MK4/MK4S/MK3.9, MK3.5, CORE One, CORE One L) and one for
# the XL (XLBuddy: other safe state, buzzer, fans); the game data stays on the USB stick.
# CACHE=off: no flash writer at all (flash_cache.c / flash_hal_stm32.c left out): a hardware
# test screen (display, knob, touch, beeper, USB stick speed) instead of the game.
# XFLASH=on: level data cache in a file of the official littlefs on the xBuddy's external
# flash (port/xcache.c, port/xbuddy/xflash.c; XFLASH.md); xBuddy printers only (not XL).
CACHE     ?= on
XFLASH    ?= off
TUSB      := third_party/tinyusb/src
XB_ALL    := $(if $(filter on,$(XFLASH)),$(wildcard port/xbuddy/*.c),$(filter-out port/xbuddy/xflash%,$(wildcard port/xbuddy/*.c)))
XB_SRC    := $(if $(filter off,$(CACHE)),$(filter-out port/xbuddy/flash_%,$(XB_ALL)),$(XB_ALL))
ARM_SRC   := $(ENGINE_SRC) $(PORT_SRC) $(XB_SRC) $(if $(filter on,$(XFLASH)),$(LFS_SRC)) \
             third_party/fatfs/ff.c third_party/fatfs/ffunicode.c \
             $(TUSB)/tusb.c $(TUSB)/common/tusb_fifo.c $(TUSB)/host/usbh.c $(TUSB)/host/hub.c \
             $(TUSB)/class/hid/hid_host.c $(TUSB)/class/msc/msc_host.c \
             $(TUSB)/portable/synopsys/dwc2/hcd_dwc2.c $(TUSB)/portable/synopsys/dwc2/dwc2_common.c
CPU       := -mcpu=cortex-m4 -mthumb -mfpu=fpv4-sp-d16 -mfloat-abi=hard
# The engine runs its WIN32 (PC) paths on the printer too: data through port/pcache.c.
# -fno-strict-aliasing: TinyUSB needs it (ZX Spectrum 0.1.5). -fpermissive: the engine mixes
# ints and pointers (32-bit). Renderer files -O2, the rest -Os (flash below the cache region).
ARM_FLAGS := $(CPU) -std=gnu99 -g -w -fpermissive -ffunction-sections -fdata-sections -fno-common \
             -fno-strict-aliasing -ffile-prefix-map=$(CURDIR)=. -DWIN32=1 -DSTM32F427xx -DPRUSA_QUAKE \
             -DXB_VERSION=\"$(VERSION)\" $(if $(filter off,$(CACHE)),-DQUAKE_CACHE_OFF) \
             $(if $(filter on,$(XFLASH)),-DQUAKE_XFLASH $(LFS_FLAGS) -DLFS_NO_ASSERT) \
             -Iengine -Iport -Iport/xbuddy -Ithird_party/cmsis \
             -Ithird_party/fatfs -I$(TUSB)
# -xflash: littlefs needs ~16 KB more code: the internal flash cache starts one sector later
ARM_LD    := $(CPU) -T port/xbuddy/xbuddy.ld -nostartfiles --specs=nano.specs -Wl,--gc-sections \
             -Wl,--defsym=QUAKE_CACHE_START=$(if $(filter on,$(XFLASH)),0x080E0000,0x080C0000) \
             -Wl,--no-warn-rwx-segments -Wl,--print-memory-usage
FAST      := $(wildcard engine/d_*.c engine/r_*.c)
SUFFIX    := $(if $(filter off,$(CACHE)),-cacheoff)$(if $(filter on,$(XFLASH)),-xflash)
ARMDIR    := $(BUILD)/arm$(SUFFIX)
ARM_XB    := $(patsubst %.c,$(ARMDIR)/xbuddy/%.o,$(ARM_SRC))
ARM_XL    := $(patsubst %.c,$(ARMDIR)/xl/%.o,$(ARM_SRC))

$(ARMDIR)/xbuddy/%.o: %.c
	@mkdir -p $(dir $@)
	$(CC) $(ARM_FLAGS) $(if $(filter $<,$(FAST)),-O2,-Os) -MMD -MP -c $< -o $@
$(ARMDIR)/xl/%.o: %.c
	@mkdir -p $(dir $@)
	$(CC) $(ARM_FLAGS) -DXB_XL=1 $(if $(filter $<,$(FAST)),-O2,-Os) -MMD -MP -c $< -o $@

$(BUILD)/quake-xbuddy$(SUFFIX).elf: $(ARM_XB) port/xbuddy/xbuddy.ld
	$(CC) $(ARM_LD) -Wl,-Map=$(@:.elf=.map) $(ARM_XB) -lm -o $@
	$(SIZE) $@
$(BUILD)/quake-xl$(SUFFIX).elf: $(ARM_XL) port/xbuddy/xbuddy.ld
	$(CC) $(ARM_LD) -Wl,-Map=$(@:.elf=.map) $(ARM_XL) -lm -o $@
	$(SIZE) $@
%.bin: %.elf
	$(OBJCOPY) -O binary $< $@

fw: $(BUILD)/quake-xbuddy$(SUFFIX).bin $(if $(filter on,$(XFLASH)),,$(BUILD)/quake-xl$(SUFFIX).bin)

bbf: fw
	rm -f $(BUILD)/*$(VERSION)$(SUFFIX).bbf
	$(PYTHON) tools/pack_bbf.py $(BUILD)/quake-xbuddy$(SUFFIX).bin $(BUILD) $(VERSION)$(SUFFIX) mk4 mk3.5 coreone coreonel
	$(if $(filter on,$(XFLASH)),,$(PYTHON) tools/pack_bbf.py $(BUILD)/quake-xl$(SUFFIX).bin $(BUILD) $(VERSION)$(SUFFIX) xl)

# all test builds: game, -cacheoff, -xflash
bbf-all:
	$(MAKE) bbf
	$(MAKE) bbf CACHE=off
	$(MAKE) bbf XFLASH=on

clean:
	rm -rf $(BUILD)

.PHONY: data host host-test fw bbf bbf-all unit-test clean cache-test xflash-test
-include $(HOST_OBJS:.o=.d) $(ARM_XB:.o=.d) $(ARM_XL:.o=.d)
