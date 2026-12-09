#!/bin/bash
# prusa_quake PC test of the xFLASH cache (-xflash builds) on an emulated W25Q64 with an
# official-like littlefs (mkxflash): zero stick reads while playing; official files and
# blocks 0-66 unchanged; reuse; power cuts while writing; bad fs left alone (no format);
# too little free space -> off; delete.
# Usage (from prusa_quake/, after make host data): tools/host_test/xflash_test.sh
cd "$(dirname "$0")/../../build/host" || exit 1
export ASAN_OPTIONS=detect_leaks=0 LD_LIBRARY_PATH=${LIB32:-$HOME/Projects/prusa_arcade_work/ref/lib32}/usr/lib32
S=xf_script.txt
printf 'cmd map e1m1\nwait 1\nexpect_map e1m1\nmem\ncmd map e1m3\nwait 1\nexpect_map e1m3\nmem\n' > $S
run() { env QHOST_XFLASH=xf.img QHOST_REGION=0x080E0000 "$@" timeout 300 ./qhost ../PAK0XF.PAK xf_shots $S > xf_run.log 2>&1; echo $?; }
mkdir -p xf_shots
fail=0
t() { if eval "$2"; then echo "OK: $1"; else echo "FAIL: $1"; fail=1; fi; }
./mkxflash make xf.img > /dev/null
rc=$(run)
t "first run writes, no stick reads" '[ $rc = 0 ] && grep -q "level data written" xf_run.log && ! grep -E "^mem" xf_run.log | grep -vq "misses 0/0"'
t "official files unchanged" './mkxflash check xf.img > xf_check.log'
printf 'cmd map e1m3\nwait 1\nexpect_map e1m3\nmem\n' > xf_one.txt
S=xf_one.txt
rc=$(run)
t "same level again (death, restart) reuses the file" '[ $rc = 0 ] && grep -q "level data reused" xf_run.log'
S=xf_script.txt
RANDOM=7
for i in 1 2 3 4 5 6; do
    cut=$((RANDOM % 900))
    rc=$(run QHOST_XCUT=$cut)
    rc2=$(run)
    t "power cut after $cut xFLASH writes (rc $rc), next start" '[ $rc2 = 0 ] && ! grep -E "^mem" xf_run.log | grep -vq "misses 0/0" && ./mkxflash check xf.img > xf_check.log'
done
cp xf.img xf_bad.img
dd if=/dev/zero of=xf.img bs=4096 seek=67 count=2 conv=notrunc 2> /dev/null   # superblocks gone
sum=$(sha256sum < xf.img)
rc=$(run)
t "broken fs: cache off, image untouched (no format)" '[ $rc = 0 ] && grep -q "does not mount" xf_run.log && [ "$(sha256sum < xf.img)" = "$sum" ]'
./mkxflash make xf.img 6500 > /dev/null   # big resources: too little room
sum=$(sha256sum < xf.img)
rc=$(run)
t "too little free space: off, untouched" '[ $rc = 0 ] && grep -q "possible" xf_run.log && [ "$(sha256sum < xf.img)" = "$sum" ]'
./mkxflash make xf.img > /dev/null
rc=$(run QHOST_XDELETE=1)
t "delete removes /quake" '[ $rc = 0 ] && ./mkxflash check xf.img | grep -q "cache.bin absent"'
./mkxflash make xf.img > /dev/null
rc=$(run QHOST_XIOERR=300)
t "chip error while writing: cache off for good, /resources_revision removed, game goes on" '[ $rc = 0 ] && grep -q "revision removed" xf_run.log && ! grep -E "^mem" xf_run.log | tail -1 | grep -q "FATAL" && ./mkxflash check xf.img norev | grep -q "^OK"'
rm -f xf_bad.img
[ $fail = 0 ] && echo "OK: xFLASH cache" || echo "FAIL"
exit $fail
