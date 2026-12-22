#!/usr/bin/env bash
# The snapshot builder's whole path, as HANDOFF.md (phase C) describes it, in one go:
#
#   make DATA=build/data/carmdemo-half EMU_PYTHON=<venv>/bin/python snapshot-check
#   (or: tools/emu/snapshot_check.sh DATA_DIR EMU_PYTHON [CUT_DEFS])
#
# 1. the PC test with the cuts (CUT_DEFS) profiles the race from its start (--freeze-at-start):
#    written heap blocks and the rules by kind (make_profile.py; the classes in $TEMP_CLASSES
#    left out of the image), static variables never written
#    (make host-pages, write_report.py --statics-list) and functions entered (make host-cov,
#    code_report.py --list), over the drives in $SCRIPTS;
#    the C library members race code can reach (tools/emu/libreach.py on the unsplit build);
# 2. make emu with those lists (statics and code split, the library split too) and the cuts;
# 3. for each drive: the emulated M4 loads the race with the placement profile and saves a
#    snapshot at the race start; it loads it again with the arenas shifted, which shows where the
#    pointers into them are, and tools/emu/pack_flash.py lays the flash data out again: only what
#    the race can reach, equal blocks once, without BRender's resource headers. A fresh emulator
#    restores the packed snapshot with everything the printer will not have writable read-only or
#    inaccessible (run.py --protect) and plays the drive on: every "protect" line is a miss, and
#    so is every picture that is not the one of the run the snapshot was taken in; and no library
#    member a race can reach (from its code, the image's data or the snapshot's RAM) may be
#    outside the image ("libmiss" lines).
# Ends with the sizes of the printer image, the RAM budget (tools/emu/ram_budget.py) and the misses.
# Needs unicorn and capstone in EMU_PYTHON's packages. Takes ~10 minutes. OUT: where everything
# goes (default build/snapcheck).
set -euo pipefail

DATA=${1:?DATA dir holding DATA/}
PY=${2:?python with unicorn}
CUT=${3:-"-DCARMA_SKIDS=12 -DCARMA_PED_DIVISOR=4 -DCARMA_MAX_OPPONENTS=1 -DCARMA_SCRATCH_FLUSH=1 -DCARMA_SOLID_SHADOW=1 -DCARMA_STATIC_NON_CARS=1 -DCARMA_OIL_SPILLS=4 -DCARMA_STATE_STACK=6 -DCARMA_STATE_LIGHTS=4 -DCARMA_GROUP_VERTICES=64 -DCARMA_FACE_LIST=100 -DCARMA_SHRAPNEL=8 -DCARMA_HEADUP_TEXT=64 -DCARMA_AI_COPS=1"}
SCRIPTS=${SCRIPTS:-"lomem lomem_crash"}
# classes a race does not use at all: out of the printer image (the emulator-only arena). BRender's
# registry (name lookups: the game does them while loading, and in a race only for the detail
# keys, which the printer has not), object containers' list entries (walked when an object is
# made or freed, which a race does not) and the strings but for the identifiers of materials and
# actors, which a race reads (port/host_probe.c's "keep" rules). TEMP_CLASSES= (empty) keeps them.
TEMP_CLASSES=${TEMP_CLASSES-BR_MEMORY_REGISTRY,BR_MEMORY_OBJECT_LIST_ENTRY,BR_MEMORY_STRING}
DATA=$(cd "$DATA" && pwd)
OUT=${OUT:-build/snapcheck}
HOST=$OUT/host
EMU=$OUT/emu
mkdir -p "$OUT"
T=$(pwd)/tools/host_test

echo "== 1. PC profiles ($CUT)"
make --no-print-directory HOST=$HOST CARMA_DEFS="$CUT" $HOST/carmahost >/dev/null
make --no-print-directory host-pages CARMA_DEFS="$CUT" >/dev/null
make --no-print-directory host-cov CARMA_DEFS="$CUT" >/dev/null
first=""
for s in $SCRIPTS; do
    d=$OUT/pc-$s; rm -rf $d; mkdir -p $d
    ASAN_OPTIONS=detect_leaks=0:allow_user_segv_handler=1 $HOST/carmahost --dir "$DATA" \
        --script $T/$s.txt --shots $(pwd)/$d --write-track --alloc-log --freeze-at-start > $d/run.log 2>&1
    build/host-pages/carmahost-pages --dir "$DATA" --script $T/$s.txt --shots $(pwd)/$d \
        --write-track --write-statics --freeze-at-start > $d/statics.log 2>&1
    build/host-cov/carmahost --dir "$DATA" --script $T/$s.txt --shots $(pwd)/$d --freeze-at-start \
        > $d/cov.log 2>&1
    first=${first:-$d}
done
python3 tools/emu/make_profile.py $first/run.log $OUT/alloc.profile ${TEMP_CLASSES:+--temp $TEMP_CLASSES}
# statics never written in any drive; functions entered in any drive (the emulated build's sizes
# come from a plain make emu with the cuts)
make --no-print-directory EMU=$EMU-plain CARMA_DEFS="$CUT" $EMU-plain/carma.elf >/dev/null
: > $OUT/statics_all.txt; : > $OUT/race_all.txt
n=0
for s in $SCRIPTS; do
    d=$OUT/pc-$s
    python3 tools/host_test/write_report.py $d/statics.log build/host-pages/carmahost-pages \
        --arm $EMU-plain/carma.elf --statics-list $d/statics_ro.txt > /dev/null
    python3 tools/host_test/code_report.py $d/cov.log build/host-cov/carmahost $EMU-plain/carma.elf \
        --list $d/race.txt > /dev/null
    cat $d/statics_ro.txt >> $OUT/statics_all.txt
    cat $d/race.txt >> $OUT/race_all.txt
    n=$((n + 1))
done
sort $OUT/statics_all.txt | uniq -c | awk -v n=$n '$1 == n {print $2, $3}' > $OUT/statics_ro.txt
sort -u $OUT/race_all.txt > $OUT/racecode.txt
python3 tools/emu/libreach.py $EMU-plain/carma.elf $EMU-plain/carma.map $OUT/racecode.txt $OUT/libcode.txt \
    | head -1

echo "== 2. the emulated build with the statics and code split"
rm -f $EMU/flashdata.ld $EMU/racecode.ld
make --no-print-directory EMU=$EMU CARMA_DEFS="$CUT" EMU_STATICS_RO=$OUT/statics_ro.txt \
    EMU_RACE_CODE=$OUT/racecode.txt EMU_LIB_CODE=$OUT/libcode.txt $EMU/carma.elf | grep -v "^  LD" || true

echo "== 3. snapshot and protected restore per drive"
misses=0
for s in $SCRIPTS; do
    d=$OUT/emu-$s; rm -rf $d $d-restored; mkdir -p $d $d-restored
    set -- --dir "$DATA" --script $T/$s.txt --shots $(pwd)/$d --alloc-profile $(pwd)/$OUT/alloc.profile
    $PY tools/emu/run.py $EMU/carma.elf --snapshot-at-start $OUT/$s.snap -- "$@" > $d/run.log 2> $d/err.log
    $PY tools/emu/run.py $EMU/carma.elf --arena-shift 65536 --snapshot-at-start $OUT/$s.shifted.snap \
        --stop-at-snapshot -- "$@" > $d/shifted.log 2> $d/shifted_err.log
    python3 tools/emu/pack_flash.py $EMU/carma.elf $OUT/alloc.profile $first/run.log $OUT/$s.snap \
        $OUT/$s.shifted.snap $OUT/$s.packed.snap --list $d/blocks.txt > $d/pack.log || { cat $d/pack.log; exit 1; }
    $PY tools/emu/run.py $EMU/carma.elf --restore $OUT/$s.packed.snap --protect --stack-mark \
        --redirect "$(pwd)/$d=$(pwd)/$d-restored" -- > $d-restored/run.log 2> $d-restored/err.log || true
    m=$(grep -c "^protect" $d-restored/run.log || true)
    pictures=0; differ=0
    for f in $d-restored/*.ppm; do
        pictures=$((pictures + 1))
        cmp -s $f $d/${f##*/} || differ=$((differ + 1))
    done
    misses=$((misses + m + differ))
    echo "$s: $m misses, $differ of $pictures pictures differ; $(grep '^game race' $d-restored/run.log | cut -c1-80)"
    grep "^stack:" $d-restored/run.log || true
    grep "^protect" $d-restored/run.log | head -5 || true
done

# library members reachable through the snapshots' RAM (function pointers set while loading)
snaps=""
for s in $SCRIPTS; do snaps="$snaps $OUT/$s.packed.snap"; done
python3 tools/emu/libreach.py $EMU/carma.elf $EMU/carma.map $OUT/racecode.txt $OUT/libcode_check.txt \
    --check $snaps > $OUT/libreach_check.txt || true
m=$(grep -c "^libmiss" $OUT/libreach_check.txt || true)
misses=$((misses + m))
grep -h "^libreach check\|^libmiss" $OUT/libreach_check.txt | head -5

echo "== sizes"
grep -h "^arenas at the race start" $OUT/emu-*/run.log | head -1
grep -h "^pack_flash: [0-9]" $OUT/emu-*/pack.log | head -1
arm-none-eabi-size -A $EMU/carma.elf | grep -E "^\.text|^\.rodata|^\.flashdata|^\.loadertext|^\.data|^\.bss"
python3 tools/emu/ram_budget.py $OUT || true
echo "misses in all drives: $misses"
[ "$misses" = 0 ]
