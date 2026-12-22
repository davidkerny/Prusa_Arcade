# Carmageddon (Dethrace + BRender) for Prusa printers with an xBuddy board: IN DEVELOPMENT.
# See HANDOFF.md.
#
#   make DATA=dir EMU_PYTHON=venv/bin/python snapshot-check
#                                -> the race of the game's firmware, loaded and checked in an
#                                   emulated M4 (minutes); dir: build/data/carmdemo
#   make game-bbf                -> the game's firmware from it: build/prusa_carma-<printer>-<version>.bbf
#   make EMU_PYTHON=... boot-test -> that firmware booted and played on an emulated printer board
#   make bbf                     -> the render demo firmware (BRender alone on the printer):
#                                   build/prusa_carma-<printer>-<version>-renderdemo.bbf
#   make host                    -> build/host/carmahost: the game on a PC without a window,
#                                   32-bit like the MCU, ASan/UBSan, heap accounting
#   make demo-data               -> unpack data/carmdemo.zip (the freeware demo, in git while
#                                   the game is developed) into build/data/carmdemo
#   make DATA=dir host-test      -> run the test scripts (tools/host_test/*.txt) on the game in
#                                   dir (the folder that holds DATA/: the Carmageddon demo or
#                                   the full game): logs, shots, "mem" lines
#   make arm-probe               -> the whole game for Cortex-M4F with board stubs: code size,
#                                   static RAM, the biggest symbols (build/arm/report.txt)
#   make render-test             -> synthetic BRender scenes, CRC per frame (no game data)
#   make demo-test               -> the render demo's scene on the PC with the printer's heap
#   make qemu-render-test        -> the scenes as 32-bit ARM code under qemu-arm
#   make m4-render-test          -> the scenes built as the firmware, under qemu-arm (doubles)
#   make m4-count                -> instructions per frame of that build (rasteriser work)
#   make unit-test               -> script parser, BRender token table, board logic, the
#                                   printer's picture, HUD and controls (port/xb_game_io.c)
#   make game-io-arm             -> compile check of port/xb_game_io.c for the printer, sizes
#
# The version comes from the file VERSION.

PYTHON  ?= python3
HOSTCC  ?= gcc
CROSS   ?= arm-none-eabi-
BUILD   := build
VERSION := $(shell cat VERSION)

# 32-bit host build (pointer size as the MCU). Needs gcc multilib (Debian/Ubuntu: gcc-multilib)
# or LIB32=<root of extracted lib32 packages> as in prusa_quake.
LIB32   ?=
ifneq ($(LIB32),)
M32     := -m32 -isystem $(LIB32)/usr/include -B$(LIB32)/usr/lib32 -L$(LIB32)/usr/lib32 \
           -Wl,--dynamic-linker=$(LIB32)/usr/lib32/ld-linux.so.2 -Wl,-rpath-link,$(LIB32)/usr/lib32
RUN32   := LD_LIBRARY_PATH=$(LIB32)/usr/lib32
else
M32     := -m32
RUN32   :=
endif
# gcc-multilib provides the /usr/include/asm link; on Ubuntu it conflicts with the ARM Linux
# cross compiler (qemu-render-test), so without it point -m32 at the same headers.
ifeq ($(wildcard /usr/include/asm),)
ifneq ($(wildcard /usr/include/x86_64-linux-gnu/asm),)
M32     += -idirafter /usr/include/x86_64-linux-gnu
endif
endif

# --- sources --------------------------------------------------------------------------------
BR      := engine/brender
DR      := engine/dethrace

BR_CORE_DIRS := fw host std math pixelmap v1db nulldev
# quantize.c: a tool (1 MB of tables); brbhook.c: default hooks, port/*_main.c has ours
BR_SRC  := $(filter-out $(BR)/core/pixelmap/quantize.c $(BR)/core/fw/brbhook.c,$(foreach d,$(BR_CORE_DIRS),$(wildcard $(BR)/core/$(d)/*.c))) \
           $(wildcard $(BR)/drivers/softrend/*.c) \
           $(wildcard $(BR)/drivers/virtual_fb/*.c) \
           $(BR)/x86emu/x86emu.c
# pentprim: what upstream's CMakeLists compiles (the prim_*.c tables are #included by match.c)
PENTPRIM := awtm awtmz device dither driver frcp l_pi l_piz match object persp perspz plib p_pi \
            p_piz pstate rcp sbuffer work safediv sar16 decal pfpsetup fpsetup t_pia t_piza ti8_pip \
            t15_pip ti8_pizp t15_pizp ti8_pi ti8_piz fti8_pip fti8pizp zb8awtm zb8p2unl zb8p2lit \
            fti8_piz zb8 zb8p2ulb zb8p2ltb
BR_SRC  += $(addprefix $(BR)/drivers/pentprim/,$(addsuffix .c,$(PENTPRIM)))

DR_SRC  := $(wildcard $(DR)/DETHRACE/common/*.c) $(DR)/DETHRACE/pc-all/allsys.c \
           $(wildcard $(DR)/S3/*.c) \
           $(DR)/harness/harness.c $(DR)/harness/harness_trace.c $(DR)/harness/audio/null.c \
           engine/inih/ini.c
PORT_SRC := port/mem_track.c port/net_null.c port/smack_null.c port/script.c port/carma_rand.c port/printer_view.c port/comments.c
HOST_PORT_SRC := port/host_main.c port/plat_host.c port/os_host.c port/host_probe.c port/host_monkey.c port/func_trace.c

# --- flags (as upstream's CMake build: compile_commands.json of dethrace 776c14c) -------------
BR_INC  := $(addprefix -I$(BR)/core/,include inc host/include fw/include fmt/include math/include \
             pixelmap/include v1db/include host/ddi fw/ddi fmt/ddi math/ddi pixelmap/ddi v1db/ddi) \
           -I$(BR)/drivers/softrend/ddi -I$(BR)/x86emu/include
# CARMA_DEFS: extra switches, e.g. CARMA_DEFS=-DCARMA_X87_DOUBLE (upstream's long double FPU
# emulation in BRender's rasterisers, to compare; with HOST=/RENDER= other build folders)
CARMA_DEFS ?=
DEFS    := -DBASED_FIXED=0 -DBASED_FLOAT=1 -DBR_ENDIAN_BIG=0 -DBR_ENDIAN_LITTLE=1 -DPARANOID=1 \
           -DDETHRACE_FIX_BUGS -DDETHRACE_3DFX_PATCH -DPRUSA_CARMA -DNDEBUG $(CARMA_DEFS)
DR_INC  := -I$(DR)/DETHRACE -I$(DR)/DETHRACE/common -I$(DR)/DETHRACE/pd -I$(DR)/smackw32/include \
           -I$(DR)/harness -I$(DR)/harness/include -I$(DR)/S3/include -Iengine/inih -Iport
INC     := $(DR_INC) $(BR_INC)
# BRender core parts built without the v1db layer, as upstream
NOV1DB  := -D__BR_V1DB__=0
WARN    := -w
# No fused multiply-add (GNU C contracts a*b+c by default where the FPU has it, the M4F's
# does): then every build computes the same floats and draws the same pictures, PC, qemu and
# firmware (render-test, qemu-render-test and m4-render-test all check golden.txt). On the M4F
# a VFMA takes 3 cycles, a VMUL and a VADD 1 each, so nothing is lost.
FP      := -ffp-contract=off

# make does not rebuild an object when only the flags change: a stale object compiled with
# other flags draws differently (until 0.0.4 golden.txt came partly from objects built before
# -msse2 -mfpmath=sse). Each object set depends on a file holding its compile command, which
# changes when the flags do.
FORCE:
define FLAGS_RULE
$(1)/.flags: FORCE
	@mkdir -p $(1)
	@echo '$(2)' | cmp -s - $$@ || echo '$(2)' > $$@
endef

# --- PC build ------------------------------------------------------------------------------
HOST       := $(BUILD)/host
SAN        := -fsanitize=address,undefined -fno-sanitize=shift-base,alignment
# -msse2 -mfpmath=sse: float maths in single precision as on the M4F (no x87 excess precision)
HOST_FLAGS := $(M32) -msse2 -mfpmath=sse $(FP) -O1 -g -std=gnu99 $(WARN) $(DEFS) -DPRUSA_CARMA_PRIM_STATS -DCARMA_MEM_CLASSES -DCARMA_WRITE_TRACK $(INC) -fno-strict-aliasing -fno-common $(SAN)
HOST_SRC   := $(BR_SRC) $(DR_SRC) $(PORT_SRC) $(HOST_PORT_SRC)
HOST_OBJS  := $(patsubst %.c,$(HOST)/%.o,$(HOST_SRC))

$(HOST)/engine/brender/core/fw/%.o $(HOST)/engine/brender/core/math/%.o \
$(HOST)/engine/brender/core/nulldev/%.o $(HOST)/engine/brender/core/pixelmap/%.o \
$(HOST)/engine/brender/core/std/%.o: EXTRA := $(NOV1DB)
$(HOST)/engine/brender/drivers/pentprim/%.o: EXTRA := -DDEFINE_BR_ENTRY_POINT -DPARTS=0xffff
$(HOST)/engine/dethrace/DETHRACE/%.o: EXTRA := -DINSIDE_DETHRACE

$(HOST)/%.o: %.c
	@mkdir -p $(dir $@)
	@$(HOSTCC) $(HOST_FLAGS) $(EXTRA) -MMD -MP -c $< -o $@
$(eval $(call FLAGS_RULE,$(HOST),$(HOSTCC) $(HOST_FLAGS)))
$(HOST_OBJS): $(HOST)/.flags

$(HOST)/carmahost: $(HOST_OBJS)
	@echo "  LD    $@"
	@$(HOSTCC) $(M32) $(SAN) -o $@ $^ -lm

host: $(HOST)/carmahost

# The PC test with every static variable on pages of its own, no sanitizers: the write tracking
# then tells which variables a race writes (--write-statics; tools/host_test/page_align.py)
HOST_PAGES := $(BUILD)/host-pages
host-pages:
	@$(MAKE) --no-print-directory HOST=$(HOST_PAGES) SAN= CARMA_DEFS="$(CARMA_DEFS) -fdata-sections" $(HOST_PAGES)/carmahost
	@$(PYTHON) tools/host_test/page_align.py $(HOST_PAGES) $(HOST_PAGES)/carmahost-pages -- $(HOSTCC) $(M32)

# The PC test recording the functions a race enters after the script's freeze step
# (port/func_trace.c, -finstrument-functions; tools/host_test/code_report.py sizes them for the M4)
HOST_COV := $(BUILD)/host-cov
host-cov:
	@$(MAKE) --no-print-directory HOST=$(HOST_COV) SAN= CARMA_DEFS="$(CARMA_DEFS) -finstrument-functions -DCARMA_FUNC_TRACE" $(HOST_COV)/carmahost

# --- game data: the freeware demo kept in the repository while the game is developed ---------
# data/carmdemo.zip exactly as downloaded (data/README.md). make demo-data unpacks it into its
# own folder under build/ with Python's zipfile (no unzip needed; it drops absolute paths and
# ".." from the names) and prints where DATA/ is: pass its parent folder as DATA=.
DEMO_ZIP  ?= data/carmdemo.zip
DEMO_DATA := $(BUILD)/data/carmdemo
demo-data: $(DEMO_DATA)/.unpacked
$(DEMO_DATA)/.unpacked: $(DEMO_ZIP)
	@mkdir -p $(DEMO_DATA)
	$(PYTHON) -I -m zipfile -e $(DEMO_ZIP) $(DEMO_DATA)
	@echo "DATA/ found in:"; find $(DEMO_DATA) -maxdepth 4 -type d -iname data -exec dirname {} \;
	@touch $@
$(DEMO_ZIP):
	@echo "$(DEMO_ZIP) is not there yet: data/README.md says where it comes from"; exit 1
# The demo with the material textures at half size (phase C, flash budget: tools/data/)
demo-data-half: $(DEMO_DATA)-half/.done
$(DEMO_DATA)-half/.done: $(DEMO_DATA)/.unpacked tools/data/halve_textures.py tools/data/pixfile.py
	$(PYTHON) -I tools/data/halve_textures.py $(DEMO_DATA) $(DEMO_DATA)-half
	@touch $@

# --- PC test (needs DATA=<folder with DATA/>) -----------------------------------------------
SCRIPTS ?= $(filter-out view192,$(basename $(notdir $(wildcard tools/host_test/*.txt))))
host-test: $(HOST)/carmahost
	@test -n "$(DATA)" || { echo "Set DATA=<folder that holds DATA/ of the Carmageddon demo or game>"; exit 1; }
	@test -d "$(DATA)/DATA" || { echo "$(DATA)/DATA not found"; exit 1; }
	@set -e; for s in $(SCRIPTS); do \
	    rm -rf $(HOST)/$$s && mkdir -p $(HOST)/$$s; \
	    echo "== $$s"; \
	    ASAN_OPTIONS=detect_leaks=0:allow_user_segv_handler=1 UBSAN_OPTIONS=print_stacktrace=1 $(RUN32) \
	        $(HOST)/carmahost --dir "$(abspath $(DATA))" --script $(abspath tools/host_test)/$$s.txt \
	        --shots $(abspath $(HOST))/$$s --write-track \
	        > $(HOST)/$$s/run.log 2>&1 || { tail -30 $(HOST)/$$s/run.log; exit 1; }; \
	    grep -E "^(quit|mem [^ ]+: in use|mem FAIL|game |write [^ ]+: frozen|\*\*\*)|runtime error|ERROR: AddressSanitizer" $(HOST)/$$s/run.log || true; \
	    if grep -q "^wblk" $(HOST)/$$s/run.log; then \
	        $(PYTHON) tools/host_test/write_report.py $(HOST)/$$s/run.log $(HOST)/carmahost > $(HOST)/$$s/write_report.txt; \
	        echo "write report: $(HOST)/$$s/write_report.txt"; fi; \
	    $(PYTHON) tools/host_test/contact_sheet.py $(HOST)/$$s $(HOST)/$$s-sheet.png || true; \
	done

# --- ARM probe: the engine for the printer's CPU, linked with stubs ---------------------------
ARM        := $(BUILD)/arm
ARM_CFLAGS := -mcpu=cortex-m4 -mthumb -mfpu=fpv4-sp-d16 -mfloat-abi=hard $(FP) -Os -g -std=gnu99 $(WARN) \
              $(DEFS) $(INC) -fno-strict-aliasing -fno-common -ffunction-sections -fdata-sections
ARM_SRC    := $(BR_SRC) $(DR_SRC) $(PORT_SRC) port/arm_probe.c port/br_host_null.c
ARM_OBJS   := $(patsubst %.c,$(ARM)/%.o,$(ARM_SRC))

$(ARM)/engine/brender/core/fw/%.o $(ARM)/engine/brender/core/math/%.o \
$(ARM)/engine/brender/core/nulldev/%.o $(ARM)/engine/brender/core/pixelmap/%.o \
$(ARM)/engine/brender/core/std/%.o: EXTRA := $(NOV1DB)
$(ARM)/engine/brender/drivers/pentprim/%.o: EXTRA := -DDEFINE_BR_ENTRY_POINT -DPARTS=0xffff
$(ARM)/engine/dethrace/DETHRACE/%.o: EXTRA := -DINSIDE_DETHRACE

$(ARM)/%.o: %.c
	@mkdir -p $(dir $@)
	@$(CROSS)gcc $(ARM_CFLAGS) $(EXTRA) -MMD -MP -c $< -o $@
$(eval $(call FLAGS_RULE,$(ARM),$(CROSS)gcc $(ARM_CFLAGS)))
$(ARM_OBJS): $(ARM)/.flags

$(ARM)/probe.elf: $(ARM_OBJS) tools/arm_probe.ld
	@echo "  LD    $@"
	@$(CROSS)gcc $(ARM_CFLAGS) -nostartfiles -specs=nano.specs -T tools/arm_probe.ld \
	    -Wl,--gc-sections -Wl,-Map=$(ARM)/probe.map -o $@ $(ARM_OBJS) -lm

arm-probe: $(ARM)/probe.elf
	$(PYTHON) tools/static_ram.py $(ARM)/probe.elf $(CROSS)nm | tee $(ARM)/report.txt

# --- emu: the game on an emulated Cortex-M4F (Unicorn, tools/emu/run.py) ---------------------
# The whole game and the PC test's platform layer built as the firmware will be (-O2, the M4F's
# FPU), with newlib's ARM semihosting (librdimon) for files and the console and a RAM far bigger
# than the printer's. make DATA=<folder> emu-test runs the scripts as host-test does.
EMU        := $(BUILD)/emu
EMU_CFLAGS := -mcpu=cortex-m4 -mthumb -mfpu=fpv4-sp-d16 -mfloat-abi=hard $(FP) -O2 -g -std=gnu99 $(WARN) $(DEFS) -DPRUSA_CARMA_PRIM_STATS -DCARMA_MEM_CLASSES \
              -DCARMA_EMU $(INC) -fno-strict-aliasing -fno-common -ffunction-sections -fdata-sections
EMU_SRC    := $(BR_SRC) $(DR_SRC) $(PORT_SRC) $(HOST_PORT_SRC) port/br_host_null.c port/emu_posix.c
EMU_OBJS   := $(patsubst %.c,$(EMU)/%.o,$(EMU_SRC))

$(EMU)/engine/brender/core/fw/%.o $(EMU)/engine/brender/core/math/%.o \
$(EMU)/engine/brender/core/nulldev/%.o $(EMU)/engine/brender/core/pixelmap/%.o \
$(EMU)/engine/brender/core/std/%.o: EXTRA := $(NOV1DB)
$(EMU)/engine/brender/drivers/pentprim/%.o: EXTRA := -DDEFINE_BR_ENTRY_POINT -DPARTS=0xffff
# EMU_DR_OPT: the game's own code (DETHRACE/) at -Os, as the firmware will have it: ~30 KB less of
# the race's code, no more instructions a race frame (DETAILS.md, Code at -Os); EMU_DR_OPT= for -O2
EMU_DR_OPT ?= -Os
$(EMU)/engine/dethrace/DETHRACE/%.o: EXTRA := -DINSIDE_DETHRACE $(EMU_DR_OPT)

$(EMU)/%.o: %.c
	@mkdir -p $(dir $@)
	@$(CROSS)gcc $(EMU_CFLAGS) $(EXTRA) -MMD -MP -c $< -o $@
$(eval $(call FLAGS_RULE,$(EMU),$(CROSS)gcc $(EMU_CFLAGS) $(EMU_DR_OPT)))
$(EMU_OBJS): $(EMU)/.flags

# EMU_STATICS_RO: a list of static variables a race never writes (write_report.py --statics-list)
# for the flash data section; none by default
EMU_STATICS_RO ?=
$(EMU)/flashdata.ld: $(EMU_STATICS_RO) tools/emu/flashdata.py
	@mkdir -p $(EMU)
	@$(if $(EMU_STATICS_RO),$(PYTHON) tools/emu/flashdata.py $(EMU_STATICS_RO) $@,echo "/* no flash data variables */" > $@)

# EMU_RACE_CODE: the functions a race enters (code_report.py --list) for the image's code, the
# rest in the loader-only region; all code in the image by default
# EMU_LIB_CODE: with EMU_RACE_CODE, the library members a race can reach (tools/emu/libreach.py);
# without it the libraries stay whole in the image
EMU_RACE_CODE ?=
EMU_LIB_CODE ?=
$(EMU)/racecode.ld: $(EMU_RACE_CODE) $(EMU_LIB_CODE) tools/emu/racecode.py
	@mkdir -p $(EMU)
	@$(if $(EMU_RACE_CODE),$(PYTHON) tools/emu/racecode.py $(EMU_RACE_CODE) $@ $(EMU_LIB_CODE),echo "*(.text .text.*)" > $@)

$(EMU)/carma.elf: $(EMU_OBJS) tools/emu/emu.ld $(EMU)/flashdata.ld $(EMU)/racecode.ld
	@echo "  LD    $@"
	@$(CROSS)gcc $(EMU_CFLAGS) -specs=rdimon.specs -T tools/emu/emu.ld -Wl,-L,$(EMU) -Wl,--gc-sections \
	    -Wl,-Map=$(EMU)/carma.map -o $@ $(EMU_OBJS) -lm

emu: $(EMU)/carma.elf

# Needs unicorn (and capstone for EMU_COUNT) in EMU_PYTHON's packages: a venv with
# pip install unicorn capstone. EMU_COUNT=A-B counts the M4 instructions of frames A to B.
EMU_PYTHON ?= python3
EMU_SCRIPT ?= boot
EMU_COUNT  ?=
# The snapshot builder's whole path in the printer's configuration (tools/emu/snapshot_check.sh):
# PC profiles, the printer's ELF, snapshots, packed, and protected restores; 0 misses to pass
snapshot-check:
	@test -n "$(DATA)" || { echo "Set DATA=<folder that holds DATA/> (build/data/carmdemo)"; exit 1; }
	XL=$(XL) tools/emu/snapshot_check.sh "$(DATA)" "$(EMU_PYTHON)"

emu-test: $(EMU)/carma.elf
	@test -n "$(DATA)" || { echo "Set DATA=<folder that holds DATA/>"; exit 1; }
	@rm -rf $(EMU)/$(EMU_SCRIPT) && mkdir -p $(EMU)/$(EMU_SCRIPT)
	$(EMU_PYTHON) tools/emu/run.py $(EMU)/carma.elf $(if $(EMU_COUNT),--count-frames $(EMU_COUNT)) -- \
	    --dir "$(abspath $(DATA))" --script $(abspath tools/host_test)/$(EMU_SCRIPT).txt \
	    --shots $(abspath $(EMU))/$(EMU_SCRIPT) > $(EMU)/$(EMU_SCRIPT)/run.log
	@grep -E "^(quit|mem [^ ]+: in use|game |m4frames|m4func)" $(EMU)/$(EMU_SCRIPT)/run.log | head -40

# --- firmware: the render demo (no game yet) ------------------------------------------------
FW_CPU     := -mcpu=cortex-m4 -mthumb -mfpu=fpv4-sp-d16 -mfloat-abi=hard

# ---- the game's printer image (port/xb_plat.h; tools/printer/) -----------------------------
# One ELF for the snapshot builder (tools/emu/run.py) and the printer: the game in the printer's
# configuration (PRINTER_DEFS, also snapshot_check.sh's), the builder's platform (the PC test
# layer, emulator-only regions), the board layer and port/xb_*.c. The race's code and the
# never-written variables come from a snapshot-check run in the same configuration
# (PRINTER_SNAP): make printer-elf, then make game-bbf (build_image.py, pack_bbf.py).
PRINTER_DEFS := -DCARMA_SKIDS=56 -DCARMA_BLOOD=1 -DCARMA_GIBS=40 -DCARMA_GIBS_EACH=20 -DCARMA_GIB_MS=3000 -DCARMA_PED_DIVISOR=3 -DCARMA_MAX_OPPONENTS=1 -DCARMA_SCRATCH_FLUSH=1 \
                -DCARMA_SOLID_SHADOW=1 -DCARMA_STATIC_NON_CARS=1 -DCARMA_OIL_SPILLS=4 -DCARMA_STATE_STACK=6 \
                -DCARMA_STATE_LIGHTS=4 -DCARMA_GROUP_VERTICES=64 -DCARMA_FACE_LIST=100 -DCARMA_SHRAPNEL=8 -DCARMA_SPLASHES=12 \
                -DCARMA_HEADUP_TEXT=64 -DCARMA_AI_COPS=1 -DCARMA_NO_COCKPIT=1 -DCARMA_NO_SKY=1 -DCARMA_PRINTER=1
print-printer-defs:
	@echo "$(PRINTER_DEFS)"

# XL=1: the same for the XLBuddy board (snapshot-check, game-bbf, boot-test), in folders of its own:
# only platform/xbuddy differs (safe state, fans, buzzer), but every address moves with it
XL           ?=
PR           := $(BUILD)/printer$(if $(XL),-xl)
PRINTER_SNAP ?= build/snapcheck$(if $(XL),-xl)
GAME_BOARDS  := $(if $(XL),xl,mk4 mk3.5 coreone coreonel)
PR_GAME_CFLAGS := -mcpu=cortex-m4 -mthumb -mfpu=fpv4-sp-d16 -mfloat-abi=hard $(FP) -O2 -g -std=gnu99 $(WARN) \
                $(DEFS) $(PRINTER_DEFS) -DCARMA_PRINTER_IMAGE $(INC) -fno-strict-aliasing -fno-common \
                -ffunction-sections -fdata-sections
PR_BOARD_CFLAGS := $(FW_CPU) $(if $(XL),-DXB_XL=1) -DXBUDDY -DSTM32F427xx -DXB_VERSION=\"$(VERSION)\" $(DEFS) $(PRINTER_DEFS) \
                -DCARMA_PRINTER_IMAGE -Iport -Iplatform/xbuddy -Ithird_party/cmsis $(INC) $(WARN) -std=gnu11 $(FP) \
                -O2 -g -ffunction-sections -fdata-sections -fno-common -fno-strict-aliasing
PR_GAME_SRC  := $(BR_SRC) $(DR_SRC) $(filter-out port/mem_track.c,$(PORT_SRC)) port/br_host_null.c \
                port/xb_dispatch.c port/xb_heap.c port/xb_syscalls.c
PR_BUILD_SRC := $(HOST_PORT_SRC) port/emu_posix.c
PR_BOARD_SRC := $(filter-out platform/xbuddy/syscalls.c platform/xbuddy/usb.c,$(wildcard platform/xbuddy/*.c)) \
                port/xb_boot.c port/xb_log.c port/xb_game.c port/xb_game_io.c
PR_GAME      := $(patsubst %.c,$(PR)/%.o,$(PR_GAME_SRC))
PR_BUILDER   := $(patsubst %.c,$(PR)/%.o,$(PR_BUILD_SRC))
PR_BOARD     := $(patsubst %.c,$(PR)/%.o,$(PR_BOARD_SRC))
$(PR)/engine/brender/core/fw/%.o $(PR)/engine/brender/core/math/%.o \
$(PR)/engine/brender/core/nulldev/%.o $(PR)/engine/brender/core/pixelmap/%.o \
$(PR)/engine/brender/core/std/%.o: EXTRA := $(NOV1DB)
$(PR)/engine/brender/drivers/pentprim/%.o: EXTRA := -DDEFINE_BR_ENTRY_POINT -DPARTS=0xffff
$(PR)/engine/dethrace/DETHRACE/%.o: EXTRA := -DINSIDE_DETHRACE $(EMU_DR_OPT)
$(PR_GAME): $(PR)/%.o: %.c
	@mkdir -p $(dir $@)
	@$(CROSS)gcc $(PR_GAME_CFLAGS) $(EXTRA) -MMD -MP -c $< -o $@
$(PR_BUILDER): $(PR)/%.o: %.c
	@mkdir -p $(dir $@)
	@$(CROSS)gcc $(PR_GAME_CFLAGS) -DCARMA_EMU -DCARMA_BUILDER_PLAT -MMD -MP -c $< -o $@
$(PR_BOARD): $(PR)/%.o: %.c
	@mkdir -p $(dir $@)
	@$(CROSS)gcc $(PR_BOARD_CFLAGS) -MMD -MP -c $< -o $@
$(eval $(call FLAGS_RULE,$(PR),$(CROSS)gcc $(PR_GAME_CFLAGS) $(PR_BOARD_CFLAGS) $(EMU_DR_OPT)))
$(PR_GAME) $(PR_BUILDER) $(PR_BOARD): $(PR)/.flags

$(PR)/flashdata.ld: $(PRINTER_SNAP)/statics_ro.txt tools/emu/flashdata.py tools/printer/printer_ram.txt
	@mkdir -p $(PR)
	@grep -v -w -F -f tools/printer/printer_ram.txt $(PRINTER_SNAP)/statics_ro.txt > $(PR)/statics_ro.txt
	@$(PYTHON) tools/emu/flashdata.py $(PR)/statics_ro.txt $@ --min 129
# Two links: with the C library whole in the image, to find what the race and the board layer
# (every function of platform/xbuddy and port/xb_*.c) can reach of it, then with only that.
# The race's code: what the drives entered, what only the printer's half calls, and what those could
# call in a situation no drive met.
$(PR)/racecode.txt: $(PRINTER_SNAP)/racecode.txt tools/printer/printer_code.txt $(PR)/sizes/carma.elf \
                    tools/printer/callees.py tools/printer/not_in_race.txt
	@mkdir -p $(PR)/plain
	@sort -u $(PRINTER_SNAP)/racecode.txt tools/printer/printer_code.txt > $(PR)/entered.txt
	@$(PYTHON) tools/printer/callees.py $(PR)/sizes/carma.elf $(PR)/entered.txt tools/printer/not_in_race.txt \
	    > $@.new 2> $(PR)/callees.txt
	@mv $@.new $@
	@head -1 $(PR)/callees.txt
$(PR)/plain/racecode.ld: $(PR)/racecode.txt tools/emu/racecode.py
	@mkdir -p $(PR)/plain
	@$(PYTHON) tools/emu/racecode.py $(PR)/racecode.txt $@ > /dev/null
$(PR)/racecode.ld: $(PR)/racecode.txt $(PR)/plain/carma.elf tools/emu/racecode.py tools/emu/libreach.py
	@$(PYTHON) tools/emu/libreach.py $(PR)/plain/carma.elf $(PR)/plain/carma.map $(PR)/racecode.txt \
	    $(PR)/libcode.txt --whole '(^|/)(platform/xbuddy/|port/xb_)' > $(PR)/libreach.txt
	@head -1 $(PR)/libreach.txt
	@$(PYTHON) tools/emu/racecode.py $(PR)/racecode.txt $@ $(PR)/libcode.txt
# A third one (split) with that code and every variable and constant, whose snapshot tells which of
# them the race reaches (snapshot_check.sh: $(PRINTER_SNAP)/unused.txt); the image leaves the rest out.
$(PR)/emudata.ld: $(PRINTER_SNAP)/unused.txt tools/emu/unused.py
	@$(PYTHON) tools/emu/unused.py $< $(PR)/emudata.ld $(PR)/loaderdata.ld
$(PR)/plain/carma.elf: $(PR)/plain/racecode.ld
$(PR)/split/carma.elf: $(PR)/racecode.ld
$(PR)/carma.elf: $(PR)/racecode.ld $(PR)/emudata.ld
$(PR)/plain/carma.elf $(PR)/split/carma.elf $(PR)/carma.elf: $(PR_GAME) $(PR_BUILDER) $(PR_BOARD) tools/printer/printer.ld $(PR)/flashdata.ld
	@echo "  LD    $@"
	@mkdir -p $(dir $@)
	@$(if $(filter $(PR)/carma.elf,$@),,touch $(dir $@)emudata.ld $(dir $@)loaderdata.ld)
	@$(CROSS)gcc $(FW_CPU) -nostartfiles -T tools/printer/printer.ld -Wl,-L,$(dir $@) -Wl,-L,$(PR) \
	    $(if $(findstring /split/,$@),-Wl$(comma)--defsym=__spare_ram=0x8000) \
	    -Wl,--gc-sections -Wl,-Map=$(basename $@).map -o $@ $(PR_GAME) $(PR_BUILDER) $(PR_BOARD) -lm -lc -lgcc
# Everything in the image, for snapshot_check.sh's lists: which functions and variables the
# printer's build has, and their sizes
$(PR)/sizes/carma.elf: $(PR_GAME) $(PR_BUILDER) $(PR_BOARD) tools/printer/printer.ld
	@echo "  LD    $@"
	@mkdir -p $(PR)/sizes
	@touch $(PR)/sizes/emudata.ld $(PR)/sizes/loaderdata.ld
	@echo "*(.text .text.*)" > $(PR)/sizes/racecode.ld
	@echo "*(.data .data.*) *(.bss .bss.*) *(COMMON)" > $(PR)/sizes/flashdata.ld
	@$(CROSS)gcc $(FW_CPU) -nostartfiles -T tools/printer/printer.ld -Wl,-L,$(PR)/sizes -Wl,--gc-sections \
	    -Wl,-Map=$(PR)/sizes/carma.map -o $@ $(PR_GAME) $(PR_BUILDER) $(PR_BOARD) -lm -lc -lgcc
printer-elf: $(PR)/carma.elf
	@$(CROSS)size -A $< | grep -E "^\.(isr_vector|text|rodata|flashdata|data|bss|board|window|loadertext|emu)"
-include $(PR_GAME:.o=.d) $(PR_BUILDER:.o=.d) $(PR_BOARD:.o=.d)

# The game's firmware from the last snapshot-check: its ELF and the packed snapshot of the first
# drive (the race at its start, the same in every drive).
GAME_SNAP ?= $(PRINTER_SNAP)/lomem.packed.snap
.DELETE_ON_ERROR:
$(PR)/game.bin: $(PR)/carma.elf $(GAME_SNAP) tools/printer/build_image.py
	$(PYTHON) tools/printer/build_image.py $(PR)/carma.elf $(GAME_SNAP) $@
# ... booted and played on an emulated board (EMU_PYTHON as emu-test); the display in $(PR)/boot
BOOT_ARGS ?= --play tools/printer/play.txt --frames 420 --every 60
boot-test: $(PR)/game.bin
	$(EMU_PYTHON) tools/printer/boot_test.py $< $(PR)/carma.elf $(if $(XL),--xl 9) --shots $(PR)/boot $(BOOT_ARGS)
game-bbf: $(PR)/game.bin tools/pack_bbf.py
	$(PYTHON) tools/pack_bbf.py $< $(BUILD) $(VERSION) - $(GAME_BOARDS)
	@cd $(BUILD) && sha256sum $(GAME_BOARDS:%=prusa_carma-%-$(VERSION).bbf)

# BRender + port/demo_scene.c + port/xb_demo.c on platform/xbuddy (prusa_duke3d's board code,
# unchanged but the linker script) -> build/prusa_carma-<printer>-<version>-renderdemo.bbf.
# The XLBuddy image has no USB host (as prusa_duke3d). Without Dethrace's include paths: its
# DETHRACE/common/input.h would hide platform/xbuddy/input.h (to solve when the game links).
FW         := $(BUILD)/fw
FW_CFLAGS  := $(FW_CPU) -DXBUDDY -DSTM32F427xx -DXB_VERSION=\"$(VERSION)\" -DDEMO_W=256 -DDEMO_H=128 \
              $(DEFS) -Iport $(BR_INC) -Iplatform/xbuddy -Ithird_party/cmsis -Ithird_party/tinyusb/src $(WARN) \
              -std=gnu11 $(FP) -O2 -g -ffunction-sections -fdata-sections -fno-common -fno-strict-aliasing
FW_LDFLAGS := $(FW_CPU) -T platform/xbuddy/xbuddy.ld -nostartfiles --specs=nano.specs -Wl,--gc-sections
PLAT_SRC   := $(wildcard platform/xbuddy/*.c)
USB_SRC    := $(addprefix third_party/tinyusb/src/,tusb.c common/tusb_fifo.c host/usbh.c host/hub.c \
              class/hid/hid_host.c portable/synopsys/dwc2/hcd_dwc2.c portable/synopsys/dwc2/dwc2_common.c)
DEMO_SRC   := $(BR_SRC) port/mem_track.c port/demo_scene.c port/xb_demo.c port/xb_controls.c port/br_host_null.c
FW_DEMO    := $(patsubst %.c,$(FW)/%.o,$(DEMO_SRC))
FW_XBUDDY  := $(patsubst %.c,$(FW)/%.o,$(PLAT_SRC) $(USB_SRC))
FW_XL      := $(patsubst platform/xbuddy/%.c,$(FW)/platform-xl/%.o,$(PLAT_SRC))

$(FW)/engine/brender/core/fw/%.o $(FW)/engine/brender/core/math/%.o \
$(FW)/engine/brender/core/nulldev/%.o $(FW)/engine/brender/core/pixelmap/%.o \
$(FW)/engine/brender/core/std/%.o: EXTRA := $(NOV1DB)
$(FW)/engine/brender/drivers/pentprim/%.o: EXTRA := -DDEFINE_BR_ENTRY_POINT -DPARTS=0xffff

$(FW)/%.o: %.c
	@mkdir -p $(dir $@)
	@$(CROSS)gcc $(FW_CFLAGS) $(EXTRA) -MMD -MP -c $< -o $@
$(FW)/platform-xl/%.o: platform/xbuddy/%.c
	@mkdir -p $(dir $@)
	@$(CROSS)gcc $(FW_CFLAGS) -DXB_XL=1 -MMD -MP -c $< -o $@
$(eval $(call FLAGS_RULE,$(FW),$(CROSS)gcc $(FW_CFLAGS)))
$(FW_DEMO) $(FW_XBUDDY) $(FW_XL): $(FW)/.flags

$(FW)/demo-xbuddy.elf: $(FW_DEMO) $(FW_XBUDDY) platform/xbuddy/xbuddy.ld
	@echo "  LD    $@"
	@$(CROSS)gcc $(FW_LDFLAGS) -Wl,-Map=$(@:.elf=.map) -Wl,--print-memory-usage $(FW_DEMO) $(FW_XBUDDY) -lm -o $@
$(FW)/demo-xl.elf: $(FW_DEMO) $(FW_XL) platform/xbuddy/xbuddy.ld
	@echo "  LD    $@"
	@$(CROSS)gcc $(FW_LDFLAGS) -Wl,-Map=$(@:.elf=.map) -Wl,--print-memory-usage $(FW_DEMO) $(FW_XL) -lm -o $@
%.bin: %.elf
	$(CROSS)objcopy -O binary $< $@

# Two demo variants: -renderdemo (BRender's rasteriser setup on the float x87 emulation, the
# default) and -renderdemo-x87double (upstream's long double emulation: software doubles on the
# M4F), to measure the difference on a printer.
DEMO_SUFFIX ?= -renderdemo
# The XL's: `make bbf-xl`.
bbf-variant: $(FW)/demo-xbuddy.bin tools/pack_bbf.py
	$(PYTHON) tools/pack_bbf.py $(FW)/demo-xbuddy.bin $(BUILD) $(VERSION) $(DEMO_SUFFIX) mk4 mk3.5 coreone coreonel
bbf-xl: $(FW)/demo-xl.bin tools/pack_bbf.py
	$(PYTHON) tools/pack_bbf.py $(FW)/demo-xl.bin $(BUILD) $(VERSION) $(DEMO_SUFFIX) xl
bbf:
	@$(MAKE) --no-print-directory bbf-variant
	@$(MAKE) --no-print-directory bbf-variant FW=$(BUILD)/fw-x87double CARMA_DEFS=-DCARMA_X87_DOUBLE \
	    DEMO_SUFFIX=-renderdemo-x87double
	@sha256sum $(BUILD)/*.bbf

# --- unit tests -----------------------------------------------------------------------------
UNIT := $(BUILD)/unit
unit-test:
	@mkdir -p $(UNIT)
	$(HOSTCC) -O1 -g -Wall -Wextra -Iport -Iengine/dethrace/harness -o $(UNIT)/script_test \
	    tools/unit_test/script_test.c port/script.c
	$(UNIT)/script_test $(UNIT)
	$(MAKE) --no-print-directory token-test platform-test game-io-test

# The board logic and the safe state of both boards, compiled from the unchanged sources
# (prusa_duke3d's test, unchanged).
UNIT_CC := $(HOSTCC) -O1 -g -Wall -Wextra -Iport '-DOTP_BASE=((unsigned long)fake_otp)'
platform-test:
	@mkdir -p $(UNIT)/src
	@cp tools/unit_test/platform_test.c tools/unit_test/fake/board.h tools/unit_test/fake/touch.h \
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

# The printer's picture, HUD, menu box and controls (port/xb_game_io.c) on a display, a touchscreen
# and a knob made of arrays, at every scale, with whole and with interlaced pushes.
GIO_CC := $(HOSTCC) $(M32) $(SAN) -std=c99 -pedantic -O1 -g -Wall -Wextra -Werror -Iport -Itools/unit_test/fake
game-io-test:
	@mkdir -p $(UNIT)
	@set -e; for scale in 2 3 1; do for interlace in 1 0; do \
	    t=$(UNIT)/game_io_test-$$scale-$$interlace; \
	    $(GIO_CC) -DXGIO_SCALE=$$scale -DXGIO_INTERLACE=$$interlace -o $$t \
	        tools/unit_test/game_io_test.c port/xb_game_io.c; \
	    ASAN_OPTIONS=detect_leaks=0 $(RUN32) $$t; done; done

# The same module for the printer: the firmware's flags, with the game's include path in front (its
# input.h must not get in), warnings as errors. No engine header may be used, and static RAM stays
# within 3.5 KB (1 KB of it: what the display shows, so that only changes are sent). Compiled only: the game's platform layer will link it, the render demo does not.
GIO_ARM := $(CROSS)gcc $(INC) $(filter-out -w,$(FW_CFLAGS)) -Wall -Wextra -Werror
game-io-arm:
	@mkdir -p $(UNIT)
	@set -e; for scale in 2 3 1; do o=$(UNIT)/xb_game_io-$$scale.o; \
	    $(GIO_ARM) -DXGIO_SCALE=$$scale -MMD -MF $$o.d -c port/xb_game_io.c -o $$o; \
	    if grep "engine/" $$o.d; then echo "port/xb_game_io.c uses an engine header"; exit 1; fi; done
	$(CROSS)size $(UNIT)/xb_game_io-[123].o
	@$(CROSS)size $(UNIT)/xb_game_io-[123].o | awk 'NR > 1 && $$2 + $$3 > 3584 { print $$6 ": more than 3.5 KB of static RAM"; bad = 1 } END { exit bad }'

# BRender's const predefined tokens (core/fw/token.c, PRUSA_CARMA) against upstream's list:
# the same test linked with each token.c must print the same dump.
BR_CORE_HOST_OBJS := $(filter-out $(HOST)/engine/brender/core/fw/token.o,$(filter $(HOST)/engine/brender/core/%,$(HOST_OBJS)))
TOKEN_CC := $(HOSTCC) $(HOST_FLAGS) $(NOV1DB)
token-test: $(BR_CORE_HOST_OBJS) $(HOST)/port/mem_track.o
	@mkdir -p $(UNIT)
	$(TOKEN_CC) -c engine/brender/core/fw/token.c -o $(UNIT)/token_carma.o
	$(TOKEN_CC) -UPRUSA_CARMA -c engine/brender/core/fw/token.c -o $(UNIT)/token_upstream.o
	$(TOKEN_CC) -c tools/unit_test/token_test.c -o $(UNIT)/token_test.o
	@$(HOSTCC) $(M32) $(SAN) -o $(UNIT)/token_carma $(UNIT)/token_test.o $(UNIT)/token_carma.o $(BR_CORE_HOST_OBJS) $(HOST)/port/mem_track.o -lm
	@$(HOSTCC) $(M32) $(SAN) -o $(UNIT)/token_upstream $(UNIT)/token_test.o $(UNIT)/token_upstream.o $(BR_CORE_HOST_OBJS) $(HOST)/port/mem_track.o -lm
	ASAN_OPTIONS=detect_leaks=0 $(RUN32) $(UNIT)/token_carma > $(UNIT)/token_carma.txt
	ASAN_OPTIONS=detect_leaks=0 $(RUN32) $(UNIT)/token_upstream > $(UNIT)/token_upstream.txt
	cmp $(UNIT)/token_carma.txt $(UNIT)/token_upstream.txt
	@echo "token_test: OK, $$(wc -l < $(UNIT)/token_carma.txt) lines identical"

# Synthetic BRender scenes (no game data): CRC of every frame against tools/render_test/golden.txt,
# rasterisers used, shots in build/render. make render-golden rewrites golden.txt (only after
# checking the shots).
BR_HOST_OBJS := $(filter $(HOST)/engine/brender/%,$(HOST_OBJS))
RENDER := $(BUILD)/render
$(RENDER)/render_test: tools/render_test/render_test.c $(BR_HOST_OBJS) $(HOST)/port/mem_track.o
	@mkdir -p $(RENDER)
	@echo "  LD    $@"
	@$(HOSTCC) $(HOST_FLAGS) -o $@ $^ -lm
render-test: $(RENDER)/render_test
	ASAN_OPTIONS=detect_leaks=0 $(RUN32) $(RENDER)/render_test $(RENDER) > $(RENDER)/run.log
	@grep -E "^(time|prim)" $(RENDER)/run.log
	@grep "^frame" $(RENDER)/run.log > $(RENDER)/crc.txt
	@$(PYTHON) tools/host_test/contact_sheet.py $(RENDER) $(RENDER)/sheet.png > /dev/null
	@if cmp -s $(RENDER)/crc.txt tools/render_test/golden.txt; then echo "render_test: OK, $$(wc -l < $(RENDER)/crc.txt) frames identical"; \
	 else diff $(RENDER)/crc.txt tools/render_test/golden.txt | head -20; echo "render_test: frames differ (shots: $(RENDER)/sheet.png)"; exit 1; fi
# The printer's render demo scene (port/demo_scene.c) on the PC at the printer's resolution,
# with the printer's heap (DEMO_HEAP bytes, emulated): heap peak, shots in build/render/demo.
DEMO_W    ?= 320
DEMO_H    ?= 144
DEMO_HEAP ?= 0
DEMO_DEFS := -DDEMO_W=$(DEMO_W) -DDEMO_H=$(DEMO_H)
$(RENDER)/demo_host: tools/render_test/demo_host.c port/demo_scene.c port/demo_scene.h $(BR_HOST_OBJS) $(HOST)/port/mem_track.o
	@mkdir -p $(RENDER)/demo
	@echo "  LD    $@"
	@$(HOSTCC) $(HOST_FLAGS) $(DEMO_DEFS) -o $@ $(filter %.c %.o,$^) -lm
demo-test: $(RENDER)/demo_host
	ASAN_OPTIONS=detect_leaks=0 $(RUN32) $(RENDER)/demo_host $(RENDER)/demo 8 $(DEMO_HEAP) > $(RENDER)/demo.log
	@grep -E "^heap" $(RENDER)/demo.log
	@$(PYTHON) tools/host_test/contact_sheet.py $(RENDER)/demo $(RENDER)/demo-sheet.png

render-golden: $(RENDER)/render_test
	ASAN_OPTIONS=detect_leaks=0 $(RUN32) $(RENDER)/render_test $(RENDER) | grep "^frame" > tools/render_test/golden.txt

# The same scenes compiled for 32-bit ARM (Thumb-2, VFPv4 single precision like the M4F's FPU,
# unsigned char) and run under qemu-arm: same CRCs as golden.txt expected
# (tools/render_test/compare.py shows the differing pixels per shot if not).
# Needs gcc-arm-linux-gnueabihf and qemu-user (HANDOFF.md, Environment).
QEMU_ARM ?= qemu-arm
ARMLINUX ?= arm-linux-gnueabihf-
QRENDER  := $(BUILD)/qemu-render
Q_CFLAGS := -march=armv7-a -mthumb -mfpu=vfpv4-d16 -mfloat-abi=hard $(FP) -O1 -g -std=gnu99 $(WARN) $(DEFS) \
            -DPRUSA_CARMA_PRIM_STATS -DCARMA_MEM_CLASSES $(INC) -fno-strict-aliasing -fno-common $(QEXTRA)
Q_OBJS   := $(patsubst %.c,$(QRENDER)/%.o,$(BR_SRC) port/mem_track.c tools/render_test/render_test.c)
$(QRENDER)/engine/brender/core/fw/%.o $(QRENDER)/engine/brender/core/math/%.o \
$(QRENDER)/engine/brender/core/nulldev/%.o $(QRENDER)/engine/brender/core/pixelmap/%.o \
$(QRENDER)/engine/brender/core/std/%.o: EXTRA := $(NOV1DB)
$(QRENDER)/engine/brender/drivers/pentprim/%.o: EXTRA := -DDEFINE_BR_ENTRY_POINT -DPARTS=0xffff
$(QRENDER)/%.o: %.c
	@mkdir -p $(dir $@)
	@$(ARMLINUX)gcc $(Q_CFLAGS) $(EXTRA) -MMD -MP -c $< -o $@
$(eval $(call FLAGS_RULE,$(QRENDER),$(ARMLINUX)gcc $(Q_CFLAGS)))
$(Q_OBJS): $(QRENDER)/.flags
$(QRENDER)/render_test: $(Q_OBJS)
	@echo "  LD    $@"
	@$(ARMLINUX)gcc -static -o $@ $^ -lm
# The render test compiled exactly as the firmware (arm-none-eabi-gcc, Cortex-M4F, single-
# precision FPU, newlib-nano, -O2) and run under qemu-arm as a Linux process
# (tools/render_test/m4_linux.c): same CRCs as golden.txt expected, plus the number of
# software double operations (__aeabi_d*) per frame and a rough M4F cycle estimate for them.
M4RENDER := $(BUILD)/m4-render
comma    := ,
M4_WRAP  := $(addprefix -Wl$(comma)--wrap=,__aeabi_dadd __aeabi_dsub __aeabi_drsub __aeabi_dmul __aeabi_ddiv \
            __aeabi_f2d __aeabi_d2f __aeabi_i2d __aeabi_ui2d __aeabi_d2iz __aeabi_d2uiz __aeabi_dcmpeq \
            __aeabi_dcmplt __aeabi_dcmple __aeabi_dcmpge __aeabi_dcmpgt __aeabi_dcmpun)
M4_CFLAGS := $(FW_CPU) $(FP) -O2 -g -std=gnu99 $(WARN) $(DEFS) -DPRUSA_CARMA_PRIM_STATS -DCARMA_MEM_CLASSES -Iport \
             $(BR_INC) -Itools/render_test -fno-strict-aliasing -fno-common -ffunction-sections -fdata-sections
M4_OBJS  := $(patsubst %.c,$(M4RENDER)/%.o,$(BR_SRC) port/mem_track.c port/br_host_null.c \
            tools/render_test/render_test.c tools/render_test/m4_linux.c)
$(M4RENDER)/engine/brender/core/fw/%.o $(M4RENDER)/engine/brender/core/math/%.o \
$(M4RENDER)/engine/brender/core/nulldev/%.o $(M4RENDER)/engine/brender/core/pixelmap/%.o \
$(M4RENDER)/engine/brender/core/std/%.o: EXTRA := $(NOV1DB)
$(M4RENDER)/engine/brender/drivers/pentprim/%.o: EXTRA := -DDEFINE_BR_ENTRY_POINT -DPARTS=0xffff
$(M4RENDER)/%.o: %.c
	@mkdir -p $(dir $@)
	@$(CROSS)gcc $(M4_CFLAGS) $(EXTRA) -MMD -MP -c $< -o $@
$(eval $(call FLAGS_RULE,$(M4RENDER),$(CROSS)gcc $(M4_CFLAGS)))
$(M4_OBJS): $(M4RENDER)/.flags
$(M4RENDER)/render_test: $(M4_OBJS)
	@echo "  LD    $@"
	@$(CROSS)gcc $(FW_CPU) -nostartfiles -specs=nano.specs -Wl,-e,_start -Wl,--gc-sections $(M4_WRAP) -o $@ $^ -lm
m4-render-test: $(M4RENDER)/render_test $(RENDER)/render_test
	ASAN_OPTIONS=detect_leaks=0 $(RUN32) $(RENDER)/render_test $(RENDER) > $(RENDER)/run.log
	$(QEMU_ARM) $(M4RENDER)/render_test > $(M4RENDER)/run.log
	@grep -E "^doubles" $(M4RENDER)/run.log
	@$(PYTHON) tools/render_test/callers.py $(M4RENDER)/run.log $(M4RENDER)/render_test $(CROSS)addr2line
	@$(PYTHON) tools/render_test/compare.py $(RENDER) $(M4RENDER) || true
	@grep "^frame" $(M4RENDER)/run.log > $(M4RENDER)/crc.txt
	@if cmp -s $(M4RENDER)/crc.txt tools/render_test/golden.txt; then echo "m4-render-test: OK, $$(wc -l < $(M4RENDER)/crc.txt) frames = golden.txt"; \
	 else echo "m4-render-test: $$(diff $(M4RENDER)/crc.txt tools/render_test/golden.txt | grep -c '^<') of $$(wc -l < $(M4RENDER)/crc.txt) frames differ from golden.txt"; exit 1; fi
# Instructions per frame of the M4 build (qemu-arm's execution log, streamed): what to compare
# when changing the rasterisers. M4COUNT_BLOCKS=n also lists the n hottest code blocks.
M4COUNT_FRAMES ?= 2
m4-count: $(M4RENDER)/render_test
	CROSS=$(CROSS) QEMU_ARM=$(QEMU_ARM) $(PYTHON) tools/render_test/m4_count.py $(M4RENDER)/render_test $(M4COUNT_FRAMES) | tee $(M4RENDER)/count.txt

qemu-render-test: $(QRENDER)/render_test $(RENDER)/render_test
	ASAN_OPTIONS=detect_leaks=0 $(RUN32) $(RENDER)/render_test $(RENDER) > $(RENDER)/run.log
	$(QEMU_ARM) $(QRENDER)/render_test $(QRENDER) > $(QRENDER)/run.log
	$(PYTHON) tools/render_test/compare.py $(RENDER) $(QRENDER)
	@grep "^frame" $(QRENDER)/run.log > $(QRENDER)/crc.txt
	@if cmp -s $(QRENDER)/crc.txt tools/render_test/golden.txt; then echo "qemu-render-test: OK, $$(wc -l < $(QRENDER)/crc.txt) frames = golden.txt"; \
	 else echo "qemu-render-test: frames differ from golden.txt"; exit 1; fi

clean:
	rm -rf $(BUILD)

.PHONY: boot-test game-bbf printer-elf print-printer-defs host host-pages host-cov host-test emu emu-test snapshot-check demo-data demo-data-half arm-probe unit-test token-test platform-test game-io-test game-io-arm render-test render-golden demo-test qemu-render-test m4-render-test m4-count bbf bbf-variant bbf-xl clean FORCE

# header dependencies of every object set (a stale object after a header change gives
# wrong numbers: x86emu.h changes the FPU stack's layout)
-include $(HOST_OBJS:.o=.d) $(ARM_OBJS:.o=.d) $(FW_DEMO:.o=.d) $(FW_XBUDDY:.o=.d) $(FW_XL:.o=.d) \
         $(Q_OBJS:.o=.d) $(M4_OBJS:.o=.d) $(EMU_OBJS:.o=.d)
