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

data: $(BUILD)/pak0conv.pak

# --- PC test ----------------------------------------------------------------------------
HOST       := $(BUILD)/host
HOST_FLAGS := $(M32) -O1 -g -std=gnu99 -fpermissive -w -DWIN32=1 -DXB_HOST -DXB_VERSION=\"$(VERSION)\" \
              -Iengine -Iport -Itools/host_test -fno-strict-aliasing -fno-common \
              -fsanitize=address,undefined -fno-sanitize=shift-base,alignment
HOST_SRC   := $(ENGINE_SRC) $(PORT_SRC) tools/host_test/host.c tools/host_test/host_plat.c
HOST_OBJS  := $(patsubst %.c,$(HOST)/%.o,$(HOST_SRC))

$(HOST)/%.o: %.c
	@mkdir -p $(dir $@)
	$(HOSTCC) $(HOST_FLAGS) -MMD -MP -c $< -o $@

$(HOST)/qhost: $(HOST_OBJS)
	$(HOSTCC) $(M32) -fsanitize=address,undefined -o $@ $^ -lm

host: $(HOST)/qhost

host-test: $(HOST)/qhost $(BUILD)/pak0conv.pak
	rm -rf $(HOST)/shots && mkdir -p $(HOST)/shots
	(cd $(HOST) && ASAN_OPTIONS=detect_leaks=0 $(RUN32) ./qhost ../pak0conv.pak shots ../../tools/host_test/play.txt > run.log 2>&1); s=$$?; \
	    grep -E "^(level|snap|quit|OK|mem|\*\*\*)|runtime error|ERROR: AddressSanitizer" $(HOST)/run.log; \
	    $(PYTHON) tools/host_test/contact_sheet.py $(HOST)/shots $(HOST)/contact-sheet.png; exit $$s

clean:
	rm -rf $(BUILD)

.PHONY: data host host-test bbf unit-test clean
-include $(HOST_OBJS:.o=.d)
