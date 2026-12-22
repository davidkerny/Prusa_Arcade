# Duke Nukem 3D for Prusa printers with an xBuddy board (MK3.5, MK3.9, MK4, MK4S, CORE One,
# CORE One L) or an XLBuddy board (XL).
#
#   make GRP=path/to/DUKE3D.GRP bbf
#                     -> build/prusa_duke3d-<printer>-<version>.bbf: firmware + data pack (one
#                        level, MAP=E1L1) + the precomputed flash cache (tools/cachegen)
#   make GRP=... host-test
#                     -> the engine on a PC (ASan/UBSan) scripted through MAP: a walk, the level's
#                        end, a death, a tour of every sector, quit, knob, weapons, mouse,
#                        keyboard, double tap, colours; screenshots, contact sheets, logs in
#                        build/host
#   make unit-test    -> on a PC, no GRP needed: knob, touch, fans, LEDs and safe state (from
#                        prusa_wolf3d), the colours' byte order (B, G, R as the display takes it)
#   make GRP=... grp-report
#
# The version comes from the file VERSION: in the .bbf names and header, on the screen.

CROSS   ?= arm-none-eabi-
CC      := $(CROSS)gcc
OBJCOPY := $(CROSS)objcopy
SIZE    := $(CROSS)size
PYTHON  ?= python3
HOSTCC  ?= gcc
QEMU    ?= qemu-arm-static

BUILD   := build
GEN     := $(BUILD)/gen
VERSION := $(shell cat VERSION)
MAP     ?= E1L1

ENGINE_SRC := $(filter-out engine/buildengine/dummy_multi.c,$(wildcard engine/buildengine/*.c)) \
              $(wildcard engine/game/*.c)
PORT_SRC   := port/duke_port.c port/controls.c \
              $(addprefix third_party/zlib/,inflate.c inftrees.c inffast.c zutil.c adler32.c)
PLAT_SRC   := $(wildcard platform/xbuddy/*.c)
INC        := -Iport -Iport/nh -I$(GEN) -Iengine/buildengine -Iengine/game -Ithird_party/zlib -DZ_SOLO -DNO_GZIP
WARN       := -Wall -Wno-unused -Wno-pointer-sign -Wno-parentheses -Wno-char-subscripts \
              -Wno-misleading-indentation -Wno-dangling-else -Wno-maybe-uninitialized \
              -Wno-address-of-packed-member -Wno-format -Wno-pointer-to-int-cast \
              -Wno-int-to-pointer-cast -Wno-dangling-pointer -Wno-array-bounds -Wno-stringop-overflow \
              -Wno-stringop-overread -Wno-restrict

all: bbf

# --- generated from the user's GRP (never committed) ------------------------------------
ifneq ($(GRP),)
$(GEN)/grp-config.txt: FORCE
	@mkdir -p $(GEN)
	@echo "$(abspath $(GRP)) $(MAP)" | cmp -s - $@ || echo "$(abspath $(GRP)) $(MAP)" > $@
else
$(GEN)/grp-config.txt:
	@echo "Set GRP=<path to DUKE3D.GRP>"; exit 1
endif

$(GEN)/compilecons: tools/compilecons.c
	@mkdir -p $(GEN)
	$(HOSTCC) -O1 -w $< -o $@

$(GEN)/con_file.h $(GEN)/con_defs.h &: $(GEN)/grp-config.txt $(GEN)/compilecons tools/gen_con.py
	$(PYTHON) tools/gen_con.py $(GEN)/compilecons $(GRP) $(GEN)/con_file.h

$(GEN)/tables.h: $(GEN)/grp-config.txt tools/gen_tables.py
	$(PYTHON) tools/gen_tables.py $(GRP) $@

$(GEN)/level_defs.h: $(GEN)/grp-config.txt tools/gen_level.py
	$(PYTHON) tools/gen_level.py $(GRP) $(MAP) $@

GENERATED := $(GEN)/con_file.h $(GEN)/con_defs.h $(GEN)/tables.h $(GEN)/level_defs.h

# Pack with all tiles: the host test reads it and logs which tiles it needed.
$(GEN)/full.pack: $(GEN)/grp-config.txt tools/duke_pack.py
	$(PYTHON) tools/duke_pack.py $(GRP) $@ --maps $(MAP)

# --- PC host test --------------------------------------------------------------------------
HOST      := $(BUILD)/host
# Build's fixed-point code wraps signed ints, shifts negative values and writes words to
# unaligned pixels on purpose (all fine on x86 and Cortex-M4): those UBSan checks are off,
# -fwrapv makes the wrap defined.
SAN       := -fsanitize=address,undefined -fno-sanitize=signed-integer-overflow,shift-base,alignment -fwrapv
HOST_CC   := $(HOSTCC) -O1 -g $(SAN) -fno-omit-frame-pointer -fno-pie \
             -DXBUDDY -DXB_HOST $(INC) $(WARN)
HOST_OBJS := $(patsubst %.c,$(HOST)/obj/%.o,$(ENGINE_SRC) $(PORT_SRC) port/script.c port/host_main.c)

$(HOST)/cflags.txt: FORCE
	@mkdir -p $(HOST)
	@echo "$(HOST_CC)" | cmp -s - $@ || echo "$(HOST_CC)" > $@

$(HOST)/obj/%.o: %.c $(GENERATED) $(HOST)/cflags.txt
	@mkdir -p $(dir $@)
	$(HOST_CC) -MMD -MP -c $< -o $@

$(HOST)/duke-host: $(HOST_OBJS)
	$(HOSTCC) $(SAN) -no-pie $^ -lpthread -lm -o $@

# Scripts: e1l1 (walk, menus), eol (level end, E1L1 again), die (death, restart), tour (every
# sector, 4 views each), quit (main menu > QUIT ends the run), knob (turning, angles checked),
# weapon (next / previous weapon keys), mouse (turning, buttons, wheel, menus), keyboard, jump
# (double tap forward), colours (pixels as the display shows them). UBSan stops a test at its
# first error.
# HOST_PACK=build/xbuddy-data.work/data-nocache.pack: the tiles the printer has (after make bbf).
HOST_PACK ?= $(GEN)/full.pack
HOST_RUN  := ASAN_OPTIONS=detect_leaks=0:detect_stack_use_after_return=0 UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1 \
             $(HOST)/duke-host $(HOST_PACK)
HOST_TESTS := e1l1 eol die tour quit knob weapon mouse keyboard jump colours
host-test: $(HOST)/duke-host $(HOST_PACK) $(HOST_TESTS:%=tools/host_test/%.txt)
	rm -rf $(HOST)/shots && mkdir -p $(HOST_TESTS:%=$(HOST)/shots/%)
	@for t in $(HOST_TESTS); do \
	    echo "host-test: $$t"; \
	    $(HOST_RUN) tools/host_test/$$t.txt $(HOST)/shots/$$t > $(HOST)/$$t.log 2>&1 \
	        || { tail -30 $(HOST)/$$t.log; exit 1; }; \
	    grep "^host: end\|^host: quit\|^tour: [0-9]" $(HOST)/$$t.log; \
	    $(PYTHON) tools/host_test/contact_sheet.py $(HOST)/shots/$$t $(HOST)/$$t-sheet.png; \
	done

# --- firmware -------------------------------------------------------------------------------
CPU     := -mcpu=cortex-m4 -mthumb -mfpu=fpv4-sp-d16 -mfloat-abi=hard
CFLAGS   = $(CPU) -DXBUDDY -DSTM32F427xx -DXB_VERSION=\"$(VERSION)\" $(INC) -Iplatform/xbuddy \
           -Ithird_party/cmsis -Ithird_party/tinyusb/src $(WARN) -std=gnu11 -O2 -g -ffunction-sections \
           -fdata-sections -fno-common -fno-strict-aliasing $(CFLAGS_EXTRA)
LDFLAGS := $(CPU) -T platform/xbuddy/xbuddy.ld -nostartfiles --specs=nano.specs \
           -Wl,--gc-sections -Wl,--print-memory-usage -Wl,-u,xb_cachegen_entry
ARM_GAME   := $(patsubst %.c,$(BUILD)/arm/%.o,$(ENGINE_SRC) $(PORT_SRC) port/script.c port/xb_main.c)
ARM_XBUDDY := $(patsubst %.c,$(BUILD)/arm/%.o,$(PLAT_SRC))
ARM_XL     := $(patsubst platform/xbuddy/%.c,$(BUILD)/arm/platform-xl/%.o,$(PLAT_SRC))
# TinyUSB host for the xBuddy's USB-A port (platform/xbuddy/usb.c: mouse, keyboard). The XLBuddy
# image has none (its port's pins are not used yet).
USB_SRC    := $(addprefix third_party/tinyusb/src/,tusb.c common/tusb_fifo.c host/usbh.c host/hub.c \
              class/hid/hid_host.c portable/synopsys/dwc2/hcd_dwc2.c portable/synopsys/dwc2/dwc2_common.c)
ARM_USB    := $(patsubst %.c,$(BUILD)/arm/%.o,$(USB_SRC))

$(BUILD)/cflags.txt: FORCE
	@mkdir -p $(BUILD)
	@echo "$(CFLAGS)" | cmp -s - $@ || echo "$(CFLAGS)" > $@

# Game logic (tics, menus, game.c) at -Os: 300 KB less flash; the renderer (engine/buildengine) stays at -O2.
# TinyUSB at -Os too, and the test scripts (in the image, but never run on the printer).
OS_FILES := $(wildcard engine/game/*.c) port/script.c $(USB_SRC)
$(BUILD)/arm/%.o: %.c $(BUILD)/cflags.txt $(GENERATED)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) $(if $(filter $<,$(OS_FILES)),-Os) -MMD -MP -c $< -o $@

$(BUILD)/arm/platform-xl/%.o: platform/xbuddy/%.c $(BUILD)/cflags.txt
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -DXB_XL=1 -MMD -MP -c $< -o $@

$(BUILD)/duke-xbuddy.elf: $(ARM_GAME) $(ARM_XBUDDY) $(ARM_USB) platform/xbuddy/xbuddy.ld
	$(CC) $(LDFLAGS) -Wl,-Map=$(@:.elf=.map) $(ARM_GAME) $(ARM_XBUDDY) $(ARM_USB) -lm -o $@
	$(SIZE) $@

$(BUILD)/duke-xl.elf: $(ARM_GAME) $(ARM_XL) platform/xbuddy/xbuddy.ld
	$(CC) $(LDFLAGS) -Wl,-Map=$(@:.elf=.map) $(ARM_GAME) $(ARM_XL) -lm -o $@
	$(SIZE) $@

%.bin: %.elf
	$(OBJCOPY) -O binary $< $@

# --- data pack and .bbf ------------------------------------------------------------------
# tools/make_data.py: the pack of one image (xBuddy and XLBuddy images differ, so do their
# flash caches): tiles by tools/tiles.txt within what the image leaves of the flash, the
# flash cache recorded by that ELF under qemu-arm, then verify runs as on the printer (the
# cache script, then the level's end, a death, the sector tour, knob turning, weapons, mouse,
# keyboard, the double tap and the colours: every store must match).
VERIFY_TESTS := eol die tour knob weapon mouse keyboard jump colours
$(BUILD)/%-data.pack: $(BUILD)/duke-%.elf $(GEN)/grp-config.txt tools/make_data.py tools/duke_pack.py \
                      tools/grp_report.py tools/tiles.txt tools/cachegen.txt $(VERIFY_TESTS:%=tools/host_test/%.txt)
	$(PYTHON) tools/make_data.py --elf $< --grp $(GRP) --map $(MAP) --out $@ --qemu $(QEMU) \
	    --objcopy $(OBJCOPY) --nm $(CROSS)nm --verify $(VERIFY_TESTS:%=tools/host_test/%.txt)

$(BUILD)/%-full.bin: $(BUILD)/duke-%.bin $(BUILD)/%-data.pack tools/attach_data.py
	$(PYTHON) tools/attach_data.py $(BUILD)/duke-$*.bin $(BUILD)/$*-data.pack $@

bbf: $(BUILD)/xbuddy-full.bin $(BUILD)/xl-full.bin tools/pack_bbf.py
	$(PYTHON) tools/pack_bbf.py $(BUILD)/xbuddy-full.bin $(BUILD) $(VERSION) mk4 mk3.5 coreone coreonel
	$(PYTHON) tools/pack_bbf.py $(BUILD)/xl-full.bin $(BUILD) $(VERSION) xl
	@sha256sum $(BUILD)/*.bbf

grp-report:
	@test -n "$(GRP)" || { echo "Set GRP=<path to DUKE3D.GRP>"; exit 1; }
	$(PYTHON) tools/grp_report.py $(GRP)

# --- PC unit tests: knob, fan, LED and safe state logic (prusa_wolf3d's, unchanged); colours --
UNIT     := $(BUILD)/unit
UNIT_CC  := $(HOSTCC) -O1 -g -Wall -Wextra -Iport '-DOTP_BASE=((unsigned long)fake_otp)'
# colour_test: the engine's palette code and the display driver as they are, without a GRP
# (fake/no_grp.h); --gc-sections leaves out what the test does not call.
COLOUR_CC := $(HOSTCC) -O1 -g -fwrapv -ffunction-sections -fdata-sections -fno-pie -no-pie -Wl,--gc-sections \
             -DXBUDDY -DXB_HOST -I$(UNIT)/lcd $(subst -I$(GEN),-I$(UNIT)/no_grp,$(INC)) $(WARN)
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
	@mkdir -p $(UNIT)/no_grp $(UNIT)/lcd
	for h in level_defs con_defs tables; do cp tools/unit_test/fake/no_grp.h $(UNIT)/no_grp/$$h.h; done
	cp platform/xbuddy/lcd.c platform/xbuddy/lcd.h platform/xbuddy/font5x7.h tools/unit_test/fake_lcd/board.h $(UNIT)/lcd/
	$(COLOUR_CC) -o $(UNIT)/colour_test tools/unit_test/colour_test.c $(UNIT)/lcd/lcd.c port/duke_port.c \
	    engine/buildengine/engine.c engine/buildengine/display.c -lm
	$(UNIT)/colour_test

clean:
	rm -rf $(BUILD)

FORCE:

.SECONDARY:
.PHONY: all bbf clean grp-report host-test unit-test FORCE
-include $(HOST_OBJS:.o=.d) $(ARM_GAME:.o=.d) $(ARM_XBUDDY:.o=.d) $(ARM_XL:.o=.d) $(ARM_USB:.o=.d)
