#!/usr/bin/env bash
# The snapshot builder's whole path, as HANDOFF.md (phase C) describes it, in one go:
#
#   make DATA=build/data/carmdemo EMU_PYTHON=<venv>/bin/python snapshot-check
#   (or: tools/emu/snapshot_check.sh DATA_DIR EMU_PYTHON [DEFS])
#
# DEFS: the game's configuration, the printer's by default (the Makefile's PRINTER_DEFS).
#
# 1. the PC test profiles the race from its start (--freeze-at-start) over the drives in $SCRIPTS
#    and the random ones in $MONKEYS (port/host_monkey.c, $MONKEY_FRAMES each; from an odd seed
#    the clock never runs out, an even one's race ends when it does) and those in $PLAYS, which make
#    sure of every power-up, of every way to win, of the water and of an opponent far out of sight:
#    written heap blocks and the rules by kind
#    (make_profile.py; the classes in $TEMP_CLASSES left out of the image), static variables never
#    written (make host-pages, write_report.py --statics-list) and functions entered (make host-cov,
#    code_report.py --list), the last two also in a run that draws every material of the race once
#    (--draw-materials);
# 2. the printer's ELF (make printer-elf) with those lists: the race's code and the library it
#    reaches in the image, the variables a race never writes in the flash data; linked twice, as a
#    first race's snapshot shows which variables and constants nothing in a race reaches
#    (pack_flash.py --unused): they stay out of the image;
# 3. for each drive: the ELF's builder half loads the race on the emulated M4 with the placement
#    profile and saves a snapshot at the race start; it loads it again with the arenas shifted,
#    which shows where the pointers into them are, and tools/emu/pack_flash.py lays the flash data
#    out again: only what the race can reach, equal blocks once. A fresh emulator restores the
#    packed snapshot with everything the printer will not have writable read-only or inaccessible
#    (run.py --protect) and plays the drive on: every "protect" line is a miss, and so is every
#    picture that is not the one of the run the snapshot was taken in; and no library member a
#    race can reach (from its code, the image's data or the snapshot's RAM) may be outside the
#    image ("libmiss" lines), nor may a function which a table in the image points to, but for those in
#    tools/printer/not_called.txt.
# Ends with the sizes of the printer's image, its RAM and the misses. $OUT/DRIVE.packed.snap and
# the ELF are what tools/printer/build_image.py makes the firmware of.
# Needs unicorn and capstone in EMU_PYTHON's packages. JOBS: how many programs at once (4).
# OUT: where everything goes (default build/snapcheck; the ELF: build/printer).
set -euo pipefail

DATA=${1:?DATA dir holding DATA/}
PY=${2:?python with unicorn}
CUT=${3:-$(make -s --no-print-directory print-printer-defs)}
SCRIPTS=${SCRIPTS:-"lomem lomem_crash"}
MONKEYS=${MONKEYS-"1 2 3 4 5 6 7 8 9 44 107"}
MONKEY_FRAMES=${MONKEY_FRAMES:-4000}
PLAYS=${PLAYS-"powerups laps peds cars water chase"}
# classes a race does not use at all: out of the printer image (the emulator-only arena). BRender's
# registry (name lookups: the game does them while loading, and in a race only for the detail
# keys, which the printer has not), object containers' list entries (walked when an object is
# made or freed, which a race does not), the headers of loaded resources (CARMA_RES_APART) and the
# strings but for the identifiers of materials and actors, which a race reads
# (port/host_probe.c's "keep" rules). TEMP_CLASSES= (empty) keeps them.
TEMP_CLASSES=${TEMP_CLASSES-BR_MEMORY_REGISTRY,BR_MEMORY_OBJECT_LIST_ENTRY,BR_MEMORY_STRING,CARMA_RES_HEADER}
JOBS=${JOBS:-4}
DATA=$(cd "$DATA" && pwd)
XL=${XL:-} # 1: for the XLBuddy board (Makefile), the PC builds shared with the xBuddy's
OUT=${OUT:-build/snapcheck${XL:+-xl}}
HOST=build/snapcheck/host
PR=build/printer${XL:+-xl}
ELF=$PR/carma.elf
SIZES=$PR/sizes/carma.elf
mkdir -p "$OUT"
T=$(pwd)/tools/host_test
export ASAN_OPTIONS=detect_leaks=0:allow_user_segv_handler=1
MK="make --no-print-directory -s XL=$XL"

# bg COMMAND...: in the background, at most $JOBS at once; join: wait for all, stop if one failed. A
# failure is a file: the shell forgets how a job ended when its process number comes round again, which
# happens within minutes where there are only 32768 of them.
rm -f "$OUT/failed"
bg() {
    while [ "$(jobs -rp | wc -l)" -ge "$JOBS" ]; do sleep 0.1; done
    { "$@" || echo "$*" >> "$OUT/failed"; } &
}
join() {
    wait
    [ ! -e "$OUT/failed" ] || { echo "snapshot check: a step failed (logs in $OUT):"; cut -c1-200 "$OUT/failed"; exit 1; }
}
step() { printf '== %s (at %d s)\n' "$1" $SECONDS; }

step "1. PC profiles ($CUT)"
# the PC test three times (sanitizers and write tracking, a page per variable, coverage) and the
# printer's objects
HALF=$(((JOBS + 1) / 2))
bg $MK -j$HALF HOST=$HOST CARMA_DEFS="$CUT" $HOST/carmahost host-pages host-cov > $OUT/build-pc.log 2>&1
bg $MK -j$HALF PRINTER_DEFS="$CUT" $SIZES > $OUT/build-printer.log 2>&1
join
profiles() { # DRIVE SCRIPT [carmahost options]: its three runs
    local d=$OUT/pc-$1 t=$2; shift 2
    rm -rf "${d:?}"; mkdir -p $d
    bg $HOST/carmahost --dir "$DATA" --script $T/$t.txt --shots $(pwd)/$d --write-track --alloc-log \
        --freeze-at-start "$@" > $d/run.log 2>&1
    bg build/host-pages/carmahost-pages --dir "$DATA" --script $T/$t.txt --shots $(pwd)/$d \
        --write-track --write-statics --freeze-at-start "$@" > $d/statics.log 2>&1
    bg build/host-cov/carmahost --dir "$DATA" --script $T/$t.txt --shots $(pwd)/$d --freeze-at-start "$@" \
        > $d/cov.log 2>&1
}
drives=""
for s in $SCRIPTS; do profiles $s $s; drives="$drives $s"; done
for m in $MONKEYS; do
    endless=""; [ $((m % 2)) = 0 ] || endless=--endless
    profiles monkey$m ${SCRIPTS%% *} --monkey $m --race-frames $MONKEY_FRAMES $endless
    drives="$drives monkey$m"
done
for w in $PLAYS; do # to the race's end; the power-ups 20 frames each, twice
    case $w in
    powerups) o="--race-frames 2300 --endless" ;;
    water) o="--race-frames 600 --endless" ;;
    chase) o="--race-frames 1500 --endless --frame-ms 70" ;;
    *) o="--race-frames 900" ;;
    esac
    profiles play-$w ${SCRIPTS%% *} --monkey 3 --play $w $o
    drives="$drives play-$w"
done
# every material of the race drawn once, for the functions and variables its kind needs (port/host_probe.c);
# not for the heap's profile: the drawing's own changes to the materials are not the game's
d=$OUT/pc-materials; rm -rf "${d:?}"; mkdir -p $d
set -- --dir "$DATA" --script $T/${SCRIPTS%% *}.txt --shots $(pwd)/$d --freeze-at-start --draw-materials \
    --monkey 1 --race-frames 900 --endless
bg build/host-cov/carmahost "$@" > $d/cov.log 2>&1
bg build/host-pages/carmahost-pages --write-track --write-statics "$@" > $d/statics.log 2>&1
join
for f in "$d/cov.log materials:.all" "$d/statics.log materials:.all" \
    ${PLAYS:+"$OUT/pc-play-powerups/run.log powerups:.all" "$OUT/pc-play-laps/run.log race.over.*reason.0$" \
    "$OUT/pc-play-peds/run.log race.over.*reason.1$" "$OUT/pc-play-cars/run.log race.over.*reason.2$" \
    "$OUT/pc-play-water/run.log water:.splashes.in.[1-9]" "$OUT/pc-play-chase/run.log chase:.[1-9]"}; do
    grep -q "^${f#* }" ${f%% *} || { echo "snapshot check: ${f%% *} did not do what it is for"; exit 1; }
done
# a prepared model drawn with something its compact form left out (world.c), a sanitizer's find
if grep -l "^\*\*\*\|runtime error\|AddressSanitizer" $OUT/pc-*/run.log; then
    echo "snapshot check: the PC test complains (logs above)"; exit 1
fi
first=$OUT/pc-${SCRIPTS%% *}
logs=""; for s in $drives; do logs="$logs $OUT/pc-$s/run.log"; done
bg python3 tools/emu/make_profile.py $logs $OUT/alloc.profile ${TEMP_CLASSES:+--temp $TEMP_CLASSES}
for s in $drives materials; do
    d=$OUT/pc-$s
    bg python3 tools/host_test/write_report.py $d/statics.log build/host-pages/carmahost-pages \
        --arm $SIZES --statics-list $d/statics_ro.txt > $d/statics_report.txt
    bg python3 tools/host_test/code_report.py $d/cov.log build/host-cov/carmahost $SIZES \
        --list $d/race.txt > $d/code_report.txt
done
join
# statics never written in any drive; functions entered in any drive
n=0; ro=""; race=""
for s in $drives materials; do
    n=$((n + 1)); ro="$ro $OUT/pc-$s/statics_ro.txt"; race="$race $OUT/pc-$s/race.txt"
done
cat $ro | sort | uniq -c | awk -v n=$n '$1 == n {print $2, $3}' > $OUT/statics_ro.new
sort -u $race > $OUT/racecode.new
for l in statics_ro racecode; do # the same list as before: no new link
    cmp -s $OUT/$l.new $OUT/$l.txt || cp $OUT/$l.new $OUT/$l.txt
done

step "2. the printer's ELF"
link() { # TARGET
    $MK PRINTER_DEFS="$CUT" PRINTER_SNAP=$OUT $1 >> $OUT/printer-elf.log || { cat $OUT/printer-elf.log; exit 1; }
}
builder() { # ELF DRIVE SNAPSHOT LOG [run.py options]: load the race (and play the drive)
    local elf=$1 s=$2 d=$OUT/emu-$2 snap=$3 log=$4; shift 4
    $PY tools/emu/run.py $elf --snapshot-at-start $snap "$@" -- --dir "$DATA" --script $T/$s.txt \
        --shots $(pwd)/$d --alloc-profile $(pwd)/$OUT/alloc.profile > $log.log 2> $log.err
}
: > $OUT/printer-elf.log
SPLIT=$PR/split/carma.elf
link $SPLIT
d=$OUT/split; mkdir -p $d
bg builder $SPLIT ${SCRIPTS%% *} $d/race.snap $d/run --stop-at-snapshot
bg builder $SPLIT ${SCRIPTS%% *} $d/shifted.snap $d/shifted --arena-shift 65536 --stop-at-snapshot
join
python3 tools/emu/pack_flash.py $SPLIT $OUT/alloc.profile $first/run.log $d/race.snap $d/shifted.snap \
    $d/packed.snap --unused $OUT/unused.new > $d/pack.log || { cat $d/pack.log; exit 1; }
cmp -s $OUT/unused.new $OUT/unused.txt || cp $OUT/unused.new $OUT/unused.txt
link printer-elf
grep "library code" $OUT/printer-elf.log || true
grep "does not reach" $d/pack.log

step "3. snapshot and protected restore per drive"
restored() { # DRIVE: its two snapshots packed, restored and played on, while the first run goes on
    local s=$1 d=$OUT/emu-$1
    local log
    for log in $d/run.err $d/shifted.err; do
        until grep -q "^emu: snapshot of" $log; do
            ! grep -q "^emu: \(exit\|stopped\)" $log || { echo "$s: no snapshot ($log)"; return 1; }
            sleep 0.2
        done
    done
    python3 tools/emu/pack_flash.py $ELF $OUT/alloc.profile $first/run.log $OUT/$s.snap \
        $OUT/$s.shifted.snap $OUT/$s.packed.snap --list $d/blocks.txt > $d/pack.log || { cat $d/pack.log; return 1; }
    $PY tools/emu/run.py $ELF --restore $OUT/$s.packed.snap --protect --stack-mark \
        --redirect "$(pwd)/$d=$(pwd)/$d-restored" -- > $d-restored/run.log 2> $d-restored/run.err || true
}
per_drive=$JOBS; JOBS=1000 # the three programs of a drive wait for one another: all at once
for s in $SCRIPTS; do
    d=$OUT/emu-$s; rm -rf "${d:?}" "${d:?}-restored"; mkdir -p $d $d-restored
    : > $d/run.err; : > $d/shifted.err
    bg builder $ELF $s $OUT/$s.snap $d/run
    bg builder $ELF $s $OUT/$s.shifted.snap $d/shifted --arena-shift 65536 --stop-at-snapshot
    bg restored $s
done
join
JOBS=$per_drive
misses=0
for s in $SCRIPTS; do
    d=$OUT/emu-$s
    m=$(grep -c "^protect" $d-restored/run.log || true)
    pictures=0; differ=0
    for f in $d/*.ppm; do
        pictures=$((pictures + 1))
        cmp -s $f $d-restored/${f##*/} || differ=$((differ + 1))
    done
    misses=$((misses + m + differ))
    echo "$s: $m misses, $differ of $pictures pictures differ; $(grep '^game race' $d-restored/run.log | cut -c1-80)"
    grep "^stack:" $d-restored/run.log || true
    grep "^protect" $d-restored/run.log | head -5 || true
    if ! grep -q "^quit" $d-restored/run.log; then
        echo "$s: the restored race stopped:"; tail -3 $d-restored/run.err
        misses=$((misses + 1))
    fi
done

# every PC drive's allocations through the printer's race heap: nothing refused, nothing that grows
size=$(sed -n 's/^mem end:.* the race.s own .*) of \([0-9]*\);.*/\1/p' $OUT/emu-${SCRIPTS%% *}-restored/run.log | tail -1)
python3 tools/host_test/race_heap.py ${size:-0} $logs > $OUT/race_heap.txt || misses=$((misses + 1))
echo "race heap of ${size:-0} B: $(grep -c "refused 0, late 0" $OUT/race_heap.txt || true) of $(echo $logs | wc -w) drives fit"
grep -v "refused 0, late 0" $OUT/race_heap.txt | cut -c1-200 || true

# library members reachable through the snapshots' RAM (function pointers set while loading)
snaps=""
for s in $SCRIPTS; do snaps="$snaps $OUT/$s.packed.snap"; done
python3 tools/emu/libreach.py $ELF ${ELF%.elf}.map $PR/racecode.txt $OUT/libcode_check.txt \
    --whole '(^|/)(platform/xbuddy/|port/xb_)' --check $snaps > $OUT/libreach_check.txt || true
m=$(grep -c "^libmiss" $OUT/libreach_check.txt || true)
misses=$((misses + m))
grep -h "^libreach check\|^libmiss" $OUT/libreach_check.txt | head -5

# functions a table in the image points to but which are not in it: each has its reason in the list
python3 tools/printer/pointers.py $ELF tools/printer/not_called.txt $snaps > $OUT/pointers.txt || misses=$((misses + 1))
cut -c1-200 $OUT/pointers.txt

step "sizes"
grep "^pack_flash: [0-9]" $OUT/emu-${SCRIPTS%% *}/pack.log || true
arm-none-eabi-size -A $ELF | grep -E "^\.(text|rodata|flashdata|data|bss|board_data|board_bss|window_colour|window_depth|ccm) "
grep -h "^mem end: loading's blocks" $OUT/emu-*-restored/run.log | sort -u || true
echo "misses in all drives: $misses"
[ "$misses" = 0 ]
