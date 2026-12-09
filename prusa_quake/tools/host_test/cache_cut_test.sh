#!/bin/bash
# prusa_quake PC test: the flash cache heals itself. A "printer" (flash kept in a file) gets
# its power cut at random points of the cache build (QHOST_CUT), random garbage in the cache
# (QHOST_DIRT) and a write that does not stick (QHOST_STUCK); every next start must load the
# level. Usage (from prusa_quake/, after make host): tools/host_test/cache_cut_test.sh [runs]
cd "$(dirname "$0")/../../build/host" || exit 1
PAK=${PAK:-../PAK0SLIM.PAK}
N=${1:-8}
F=cut_flash.bin
S=cut_script.txt
printf 'cmd map e1m1\nwait 1\nexpect_map e1m1\nmem\n' > $S
export ASAN_OPTIONS=detect_leaks=0 LD_LIBRARY_PATH=${LIB32:-$HOME/Projects/prusa_arcade_work/ref/lib32}/usr/lib32
run() { env QHOST_FLASH=$F "$@" timeout 300 ./qhost $PAK cut_shots $S > cut_run.log 2>&1; echo $?; }
ok() { grep -q "^level e1m1 ok" cut_run.log; }
rm -f $F; mkdir -p cut_shots
fail=0
RANDOM=42
for i in $(seq $N); do
    cut=$(( (RANDOM * 32768 + RANDOM) % 350000 ))
    rc=$(run QHOST_CUT=$cut)
    rc2=$(run)
    if ok && [ "$rc2" = 0 ]; then r=OK; else r=FAIL; fail=1; fi
    echo "cut after $cut flash operations: rc $rc; next start rc $rc2: $r"
done
rc=$(run QHOST_DIRT=$RANDOM); ok && [ "$rc" = 0 ] && echo "garbage in the cache: OK" || { echo "garbage: FAIL rc $rc"; fail=1; }
rc=$(run QHOST_STUCK=5000); grep -q "cache heal" cut_run.log && [ "$rc" = 4 ] && echo "write did not stick: heal (rc 4)" || { echo "stuck: FAIL rc $rc"; fail=1; }
rc=$(run); ok && [ "$rc" = 0 ] && echo "start after the heal: OK" || { echo "after heal: FAIL rc $rc"; fail=1; }
[ $fail = 0 ] && echo "OK: flash cache heals itself" || echo "FAIL"
exit $fail
