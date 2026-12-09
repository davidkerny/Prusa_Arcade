# xBuddy external flash (xFLASH): layout, official FW/bootloader handling, game-cache assessment

Source research only. Nothing was written to any printer.

Source trees (shortcuts used below):
- **R9** = `~/Projects/prusa_arcade_work/ref/buddy_9.1.0` (tag v9.1.0, cloned --depth 1). NOTE: GitHub release 9.1.0 ships only CORE One/CORE One L **INDX** bbfs. **For MK4/MK3.9/MK3.5/CORE One/CORE One L the latest release is 8.0.3** (`gh release list`, 2026-12-09).
- **U8** = `~/Projects/Buza_MK2.7_work/upstream_8.0.3`, **U66** = `upstream_6.6.0`, **U64** = `upstream_6.4.2`.
- **BL** = bootloader binary `~/Projects/Buza_MK2.7_work/fw_8.0.3/.dependencies/bootloader-mk4-2.6.0/bootloader.bin` (sha256 `371f126fa98327e3…`). Same bytes for mk4/coreone/mk3.5 dependency dirs and identical to the `/bootloader.bin` inside the official `MK4_MK4S_MK3.9_MK3.9S_firmware_8.0.3.bbf` (TLV 11). R9 `utils/bootstrap.py:77-91` uses this same mk4-2.6.0 zip for coreone/coreonel too.
- Official 8.0.3 bbfs downloaded to `ref/official_bbf/` (MK4, CORE One, MK3.5) to measure the resources.

Tags: **[V]** = checked in source/binary. **[I]** = inferred (binary strings, Prusa help text). **[U]** = unverified / unknown.

Boards in scope: MK4/S, MK3.9/S, MK3.5/S, CORE One/+, CORE One L/+ are all `BOARD=XBUDDY` (R9 `CMakePresets.json`, presets mk4/mk3.5/coreone/coreonel_debug_boot) [V]. iX is xBuddy too but out of scope. XL = XLBUDDY (other layout, fs from block 68), MINI = BUDDY: out of scope.

---

## 1. Chip, bus, xFLASH map

### Chip detection [V]
- ID read with cmd 0x90 (Manufacturer/Device ID), not JEDEC 0x9F (0x9F is defined but unused for detection): R9 `src/common/w25x.cpp:34-36`, `check_id()` `:187-197`.
- Accepted: mfr `0xEF` (Winbond), dev `0x13` (W25Q80, 1 MB) or `0x16` (W25Q64, 8 MB): `w25x.cpp:68-70`.
- `block_count()`: 0x13 -> 256 blocks, 0x16 -> 2048 blocks, anything else -> `abort()` (`w25x.cpp:325-333`). Same in U8 `w25x.cpp:70,326-331`; U64 `w25x.cpp:375,452-454`. **16 MB parts are not supported by official FW**; an unknown ID = BSOD "failed to initialize ext flash" at boot (R9 `src/buddy/main.cpp:306-310`).
- So on xBuddy only the 8 MB W25Q64 (0xEF/0x16) is valid. 0x9F JEDEC for W25Q64JV is EF 40 17 (datasheet; not used by Prusa code) [I].

### Bus [V] (R9)
- xBuddy: `spi_handle_flash = &hspi5` (`include/device/stm32f4/device/peripherals.hpp:235`; MINI uses hspi3 `:215`).
- SPI5 master, mode 0 (CPOL low, CPHA 1st edge), 8-bit, soft NSS, prescaler /2 (`src/device/stm32f4/peripherals.cpp:716-731`). SCK = APB2/2 (45 MHz if APB2 = 90 MHz) [I, clock tree not checked].
- Pins: PF7 SCK, PF8 MISO, PF9 MOSI, AF5 (`src/device/stm32f4/hal_msp.cpp:557-573`). CS = `extFlashCs` PF2 on every xBuddy variant (`src/common/hwio_pindef.h:327,367,403`; MINI PD7 `:295`).
- DMA: TX DMA2 Stream6 ch7, RX DMA2 Stream3 ch2 (`hal_msp.cpp:577-578,593-594`). Callbacks `main.cpp:630-643`.
- Erase sizes: 4 KB sector (`block_size`), 32 KB, 64 KB (`w25x.hpp:18-20,84-94`); page program 256 B (`w25x.cpp:66`); `prog_size=1` (NOR byte program).

### Map (xBuddy, 4 KB blocks) [V]
Identical in 6.4.2 (U64 `src/common/w25x.h*:27-29`, free functions), 6.6.0 (U66 `w25x.hpp:32-34`), 8.0.3 (U8 `w25x.hpp:33-35`, file identical to R9) and 9.1.0 (R9 `w25x.hpp:30-35,46-47`):

| Blocks | Bytes | Use | Ref (R9) |
|---|---|---|---|
| 0-64 | 0x000000-0x040FFF (260 KB) | Crash dump (RAM image + header, magic 0x3DC53F) | `w25x.hpp:23,47`; `crash_dump/dump.cpp:37,107-111` |
| 65 | 0x041000-0x041FFF | Error/BSOD message + factory-reset request (magic 0xD87FA0DF) | `w25x.hpp:33`; `dump.cpp:40,239-264` |
| 66 | 0x042000-0x042FFF | Power-panic state (`pp_size` = 1 block) | `w25x.hpp:34,46`; `power_panic_storage_flash.cpp:24-25` |
| 67-2047 | 0x043000-0x7FFFFF (1981 blocks = 8,114,176 B) | littlefs "system" (6.x: mounted as `/internal`) | `w25x.hpp:35`; `filesystem_littlefs.cpp:13-18` |

- **No unused space**: lfs `block_count = chip_blocks - fs_start/4096` = 2048-67 = 1981 -> to the last byte of the chip (R9 `src/buddy/littlefs_flash_device.hpp:55`; U8 `:51`; U66 `littlefs_internal.cpp:142`; U64 `littlefs_internal.cpp:135`).
- No separate resources partition, no bootloader-update partition, no web partition: all of that is files inside the lfs (section 2). config_store is NOT in xFLASH: xBuddy EEPROM = I2C ST25DV64K, 8 KB (R9 `feature/factory_reset/factory_reset.cpp:226-234`, `peripherals.hpp` xBuddy `i2c_handle_eeprom = &hi2c2`).
- Power-panic storage on xBuddy = FLASH (option default, R9 `ProjectOptions.cmake:346`; `src/common/CMakeLists.txt:177-180`).

### littlefs config [V]
littlefs v2.8 (`LFS_VERSION 0x00020008`, `LFS_DISK_VERSION 0x00020001`, `LFS_NAME_MAX 255`) in all four trees (`lib/Middlewares/Third_Party/littlefs/lfs.h:24,31,51`).

| Field | 6.4.2 / 6.6.0 | 8.0.3 / 9.1.0 |
|---|---|---|
| read_size | 1 | 1 |
| prog_size | 1 | 1 (`W25xFlash::prog_size`) |
| block_size | 4096 | 4096 |
| block_count | chip-67 = 1981 | chip-67 = 1981 |
| block_cycles | 500 | 500 |
| cache_size | 512 (non-MINI) | max(prog_size,512)=512 (non-MINI) |
| lookahead_size | 16 | 16 |
| name_max / file_max / attr_max | 0 (=255) / 0 / 0 | 0 / 0 / 0 |
| metadata_max | 0 (=block_size) | min(4096,32768)=4096 (same on disk) |

Refs: U64 `src/buddy/littlefs_internal.cpp:34-69`; U66 `littlefs_internal.cpp:36-74`; U8 `src/buddy/littlefs_flash_device.hpp:38-62,100,108`; R9 `littlefs_flash_device.hpp:43-67,171,179`. R9 note at `filesystem_littlefs.cpp:24-26`: name_max for `/system` deliberately left at default because "lowering it would fail the mount and trigger a reformat".

### MT29F / `/internal` (NAND) [V]
`HAS_INTERNAL_STORAGE_FLASH` only for `"iX"` (R9 `ProjectOptions.cmake:567`). Separate SPI NAND on the same SPI5 bus, CS PE15 (`hwio_pindef.h:328`), lfs mounted as `/internal` (R9 `filesystem_littlefs.cpp:20-29`). Not on MK4/MK3.5/CORE One. (Caution: in 6.x the name `/internal` meant the W25X lfs — U64 paths `/internal/res/...`.)

---

## 2. Contents of the littlefs (paths inside lfs; prefix `/system` in 8.x/9.x, `/internal` in 6.x)

| lfs path | What | Recreated from | Ref |
|---|---|---|---|
| `/resources_revision` | 32 B SHA-256 of installed tarball | written after successful bootstrap | R9 `include/resources/revision.hpp:23`; `src/resources/revision.cpp:16-44` |
| `/res/qoi.data` | GUI images | bbf TLV 9 | `guiapi/src/display_ex.cpp:460` |
| `/res/lang/*.mo` | translations | bbf | `lang/translation_provider_FILE.cpp:63-98` |
| `/res/web/*` | PrusaLink web UI | bbf | `lib/WUI/link_content/static_file.cpp:22,35` |
| `/res/esp/*` | ESP8266 WiFi FW (uart_wifi.bin etc.) | bbf | `utils/gen_esp_parts.py:35-44` (md5 compiled into FW) |
| `/res/mmu/fw.bin` | MMU3 firmware | bbf | `mmu2/mmu2_bootloader.cpp:179` |
| `/res/puppies/fw-xbuddy-extension.bin`, `fw-anfc.bin` | CORE One puppies | bbf | `puppies/xbuddy_extension_bootstrap.cpp:30`, `cyphal_flash_files.cpp:32` |
| `/res/bootloader.bin` | bootloader image (only transiently, during a bootloader update; bbf TLV 11 tarball) | bbf | `bootloader/bootloader_update.cpp:256-261` |
| `/connect/connect.der` | optional custom Connect CA cert copied from `/usb/connect.der` | user's USB only | `connect/marlin_printer.cpp:440-441`, `connect/tls/tls.cpp:126` |
| `/e2ee/printer/pk.der`, `/e2ee/identities/`, `/e2ee/tmp_identities/` | printer E2EE private key + identities (MK4/MK3.5/CORE One…) | generated only on user request in menu | `common/e2ee/e2ee.hpp:35-38`; `gui/screen_menu_e2ee.cpp:38` |
| `/phase_step_{x,y}_{fwd,bck}` | phase-stepping calibration (MK4/CORE One) | only by re-running calibration | `lib/Marlin/Marlin/src/feature/phase_stepping/phase_stepping.hpp:522-532` |
| `/dump_*.dmp` | puppy crash dumps (XL dwarfs etc.) | n/a | `puppies/puppy_crash_dump.cpp:96-99` |

Same set in U8 (same line numbers for e2ee/phase_step/revision/bootstrap). In U64 the same under `/internal/...` (e.g. `/internal/resources_revision`, `/internal/res/bootloader.bin`), plus no e2ee [V by grep].

Official 8.0.3 resources tarball (TLV 9), measured from the release bbfs [V]:
- MK4/MK3.9: 1,681,433 B in 20 files (~420 lfs blocks = 1.72 MB)
- CORE One: 2,223,110 B (~554 blocks = 2.27 MB; + puppies)
- MK3.5: 1,525,095 B (~383 blocks = 1.57 MB)
- bootloader tarball (TLV 11): 131,069 B `/bootloader.bin`.
Typical lfs free space on MK4 with 8.0.3: 7.74 MiB - ~1.75 MiB res - small files ≈ **5.9 MiB** (estimate, metadata overhead not counted; [I]). CORE One ≈ 5.4 MiB.

### Resource bootstrap (the only recreation path) [V] (R9 = U8, same lines)
- Boot: `main.cpp:574` `resources_update()` -> `has_resources()` (`bootstrap.cpp:365-372`) **only compares `/resources_revision` with the digest compiled into the FW** (`revision.cpp:8-12`, section `.resources_tarball_digest`). File contents under `/res` are NOT re-checked.
- Mismatch/missing -> `bootstrap()`: scan `/usb/*.bbf` for one whose TLV 10 digest equals ours (`bootstrap.cpp:191-243`; semihosting fallback `:142-189`), delete revision file + whole `/system/res` (`:320-325`), untar TLV 9 while hashing (`:245-276`), compare hash (`:338`), write revision (`:344`).
- Failure (no bbf, lfs full, write error) -> retry forever every 1 s (`:352-363`) = "Looking for BBF"/bootstrap screen, printer unusable but undamaged. Recovery: put the matching bbf on USB / free space.
- Source is only the bbf on USB (or debugger). The FW image itself does not contain the resources.

### Boot behaviour on bad lfs [V]
- 8.0.3 / 9.1.0: `lfs_mount` error `LFS_ERR_IO` -> no format, `/system` not mounted (R9 `littlefs_flash_device.hpp:70-75`, U8 `:66-71`). **Any other error (corrupt, not lfs, config mismatch) -> `lfs_format` of the whole lfs region** then mount (R9 `:76-90`). After that: resources bootstrap from USB bbf; phase-step calibration, E2EE key, connect.der are lost.
- 6.x: format on **any** mount error, including IO (U66 `littlefs_internal.cpp:145-158`, U64 `:138-147`).
- lfs 2.8 mount rejects (-> format by Prusa FW): superblock disk minor version > 1 (`lfs.c:4380-4390`), name_max/file_max/attr_max larger than config (`:4411-4436`), block_count != 1981 (`:4443-4446`). **So a game that writes with a newer littlefs on-disk version or different block_count makes the official FW reformat.**
- lfs full: bootstrap loops (above). Other writers (Connect cert, e2ee) just fail.
- Extra unknown file/dir in lfs: nothing in official FW enumerates lfs root; bootstrap deletes only `/res` (`bootstrap.cpp:320`). Unknown files are kept forever and only cost space (until hard reset). [V by grep of all `"/system` users]
- Revision matches but `/res` files damaged: no detection. Broken images/fonts/web; ESP flashing verifies md5 after write (`buddy-esp-serial-flasher/esp_flash.cpp:125-142`) and fails visibly; MMU fw.bin is sent without content check (`mmu2_bootloader.cpp:179-200`) [V]; bootloader.bin is flashed to MCU sectors 0-4 with no content check (`bootloader_update.cpp:108-228`, `copy_bootloader_to_flash` at `:157`) — but in steady state `/res` holds the standard tarball, so a bootloader update always re-bootstraps the bootloader tarball fresh from USB with hash check (`:256-258`, revision differs) [V]. Remaining window: power loss between bootloader bootstrap and flashing.

---

## 3. Erase / reformat events

| Event | xFLASH effect | Ref |
|---|---|---|
| Normal FW update via bbf (bootloader flashes MCU, new FW boots) | New FW: revision differs -> deletes `/res`, re-extracts from USB bbf. Rest of lfs untouched. If config_store cold start (EEPROM empty) -> `dump_reset()` erases blocks 0-64 and PP reset. | R9 `main.cpp:541-547,574`; `dump.cpp:157-170` |
| Bootloader update by FW | bootstraps TLV 11 into `/res` (deletes old `/res`), flashes MCU, reset; next boot re-bootstraps standard res | `main.cpp:258-264,564-568`; `bootloader_update.cpp:252-273` |
| Factory reset presets (Ownership transfer, Fix misconfig, Keep HW, Shipping, Full) | EEPROM wiped (8 KB); xFLASH: only e2ee files (if Security reset) and phase-step files (if Calibrations reset). lfs NOT formatted. | R9 `factory_reset.cpp:173-234`; presets `gui/screen/screen_factory_reset.cpp:25-31` |
| **Hard Reset (USB with FW needed)** (last item of Settings → System → Factory Reset) | 64 KB-erases the **whole chip 0..8 MB**, wipes EEPROM, invalidates the app (`fw_invalidate`) -> bootloader reflashes bbf from USB, FW formats lfs and bootstraps res | R9 `factory_reset.cpp:237-244,262-266` (`fw_invalidate` `:264`); `screen_factory_reset.cpp:173-186`. U8 same `:237-245,264`, `:186`. 6.4.2: `w25x_chip_erase` U64 `common/feature/factory_reset/factory_reset.cpp:175-177` |
| Bootloader menu "ERASE" | String "Erasing XFLASH & EEPROM" + "This operation cannot be undone…" in BL @0x1d4f5/0x1d487, next to "FLASH"@0x1d455, "ERASE"@0x1d4ec. Same string in bootloader-mk4-2.5.0 (6.4.2 deps). BL code references SPI5 base 0x40015000 (2×) and I2C2 0x40005800 (2×). | [I] binary strings only; extent of erase (whole chip?) [U] |

Reach (MK4/CORE One): (a) running official FW: Settings → System → Factory Reset → Hard Reset (scroll to bottom), needs matching bbf on USB (Prusa help 421206 "Hard reset: wipes everything, including the firmware"). (b) No working FW: press reset, press the knob once when the logo appears -> bootloader screen with FLASH (Prusa help 725930) [I]; ERASE option presumably on the same screen [U, verify on Kerny's MK4].

Reliable full restore without ST-Link: **official FW Hard Reset + matching official bbf on USB** = whole-chip erase, then bootloader reflash, FW reformat + resources bootstrap. Loses: phase-step calibration, E2EE key, connect.der, EEPROM settings (calibration, network, stats). [V code path; not HW-tested]

---

## 4. Does the bootloader touch xFLASH?
- Closed source. Evidence it CAN: ERASE path strings (section 3) and SPI5 register base in BL [I].
- No evidence it reads the lfs: no "littlefs", "/system", "/internal", "res/", "qoi", "resources" strings in BL [V `strings`/byte search]. BL GUI assets are inside its 128 KB image. BL reads the bbf from USB (`*.bbf`, "Firmware hash/signature verification").
- FW↔BL data exchange is RAM, not xFLASH (R9 `src/common/data_exchange.hpp:10-53`: bootloader_valid, fw_update_on_restart, reflash bbf SFN, HT heat-pulse guard "in the RAM shared with the bootloader").
- Bootloader self-update goes through `/res/bootloader.bin` written and read by the **application** (section 2), not by the BL.
- Whether BL reads blocks 0-66 (e.g. shows BSOD) [U]. Impact if garbage there: unknown; keep those blocks untouched.
- Earlier skill note "only the bootloader installs resources" is wrong for 8.x: the app does it (`main.cpp:574`, `bootstrap.cpp`).

## 5. Blocks 0-66 interpretation at official boot [V]
- Crash dump: valid = magic 0x3DC53F and 0 < size <= max (`dump.cpp:107-111`); valid && not displayed -> error screen at boot (`main.cpp:368`), offered for export (`gui/MItem_tools.cpp:370`).
- Error message: magic 0xD87FA0DF (`dump.cpp:257-264`) + type != EMPTY -> BSOD/red screen at boot (`main.cpp:368`, `gui/guimain.cpp:86`, `gui/screen_error.cpp:83-88`), also reported to Connect (`connect/error_printer.cpp:21-25`). Type FACTORY_RESET triggers a factory reset with params from this block (`factory_reset.cpp:67-75`) -> **garbage with the right magic could trigger a factory reset/hard reset**.
- Power panic: 8.0.3/9.1.0 valid only if header == {0xD4F9A2B7, build id of *this* build} and `invalid` byte 0 (`power_panic_storage_flash.cpp:29-44,165-185`) -> after any reflash old PP data is ignored. 6.4.2: only `invalid == 0` (U64 `power_panic_storage_flash.cpp:19,128-129`) -> a stray 0x00 there would offer "resume print".
- All-0xFF (erased) = nothing shown. Conclusion: game must never write blocks 0-66.

---

## 6. Options for a 1.5-4 MB game cache

### (a) RECOMMENDED: one file inside the existing lfs, exact official config
- Vendor littlefs **v2.8 exactly** (copy `lib/Middlewares/Third_Party/littlefs` from U8/R9), disk version 2.1, config table above with block_count computed from ID (1981), base 0x43000, `LFS_NO_ASSERT`-style bound checks like R9 `littlefs_flash_device.hpp:198-205`.
- Path e.g. `/quake/cache.bin` (own directory -> one commit in root metadata). Never open/modify `/res`, `/resources_revision`, `/e2ee`, `/connect`, `/phase_step_*`.
- Size cap: `cache <= total_lfs - used_by_non_res - 3.5 MiB` (keep room so ANY future official FW can bootstrap ~2.3 MB+ resources after deleting old `/res`). On MK4 8.0.3 ≈ 4 MiB max; use 3 MiB default; refuse below 1.5 MiB.
- Game checks (refuse cache and fall back to USB streaming when unsure):
  1. 0x90 ID == EF/16 (and 0x9F == EF 40 17) else off.
  2. `lfs_mount` read-only path first; any error -> cache OFF, **never `lfs_format`**, never retry writes.
  3. Superblock via `lfs_fs_stat()` (exists in 2.8, `lfs.h:292,696`): disk_version 0x00020001, block_size 4096, block_count 1981, name_max 255, else off. (Mount with an explicit block_count already fails on mismatch, `lfs.c:4443-4446`.)
  4. `/resources_revision` exists (sanity that this is Prusa's fs) else off.
  5. Free space check vs cap above; never fill the fs.
  6. Write only with SPI5 at the same mode; never use 32/64 KB erase or chip erase; all erases come from lfs (4 KB).
  7. Validate the cache file itself (header: magic, game data SHA/size, version) and rebuild it if bad.
- On game exit: nothing mandatory (file persists harmlessly). Offer menu item "Delete flash cache" (lfs_remove + lfs_unmount). If the game ever saw an lfs error after writing, delete `/resources_revision` so official FW re-bootstraps `/res` from the USB bbf with hash check.
- Risks after returning to official FW: lfs metadata bug/power loss -> lfs is copy-on-write, power loss is safe [I, littlefs design]; real corruption -> official FW reformats -> needs bbf on USB (bootstrap) and loses phase-step calibration + E2EE key + connect.der (printer prints, but not "exactly as before"). Cache too big + future bigger resources -> bootstrap loop until cache deleted (flash game again → delete, or Hard Reset/BL ERASE).
- Recovery without ST-Link: 1) official bbf on USB, reflash (bootstrap repairs `/res` only if revision missing/different); 2) official Hard Reset with bbf on USB (whole chip); 3) BL ERASE [U].

### (b) Raw blocks at the end of the chip — NOT AVAILABLE
lfs owns blocks 67..2047 (block_count = chip end). littlefs allocates anywhere (wear levelling), so raw writes anywhere in 0x43000-0x7FFFFF will eventually corrupt live files/metadata -> official FW reformats (section 2). Only acceptable as "wipe-and-restore" design: game erases, user must then Hard Reset/reformat — violates "printer works exactly as before" (calibration/key loss). Reject.

### (c) Others
- Blocks 0-64 crash-dump area (260 KB): too small, and garbage + magic risk (section 5). Reject.
- Internal MCU flash cache (already in quake port `port/xbuddy/flash_cache.h`, sector 10+ of the 2 MB F427 flash): no interaction with xFLASH; size limited by app size. Still the zero-xFLASH-risk option.
- Reformatting the lfs region with the game's own layout: same consequences as (b). Reject.

---

## 7. Test plan on Kerny's MK4 (needs his OK; ST-Link board preferred first)
Preparation (official 8.0.3 MK4 bbf on USB):
1. Baseline on official 8.0.3: photo of Info → Version, Settings → Network (MAC/IP), Connect status, PrusaLink web UI in browser (index + JS loads), change language to Czech and back (lang .mo from lfs), one short print; note phase-stepping state and E2EE key presence (Settings → Network → E2EE). If ST-Link: dump xFLASH via official FW? Not possible over SWD directly — instead read lfs listing through a debug build only; otherwise skip.
2. Optionally create power-panic data: start a print, cut power mid-print, power on, confirm "resume" prompt appears, then finish/cancel (proves PP block works before test).
3. Flash game bbf, run cache fill (3 MiB), play, run cache reuse, exit; also pull power once while the cache is being written.
4. Flash official 8.0.3 bbf (same version as before → revision unchanged → no bootstrap expected; check whether "Looking for BBF"/copying screen appears and note it).
5. Verify: GUI images/fonts OK, language switch cs/de works, PrusaLink web UI loads (all assets), Connect online and can start a print, WiFi/ESP status OK, E2EE key still present, phase stepping still enabled/calibrated, settings/calibrations unchanged, Info → free/sysinfo, one short print OK.
6. Power panic: print, cut power, power on → resume prompt, resume works.
7. Crash dump path: Settings → System → "Save crash dump" item should report no dump (none created); optional: trigger a test BSOD only if a menu item exists — skip otherwise.
8. Bootloader update path: not triggerable without a newer bootloader requirement; verify indirectly by flashing a **different official version** (e.g. 8.0.2 via bootloader knob → FLASH, then back to 8.0.3): both must bootstrap resources from USB successfully with the cache file still present (proves free space suffices).
9. Cleanup check: flash game → "Delete flash cache" → official FW; optional final official Hard Reset with bbf on USB to prove the full-restore path works (only if Kerny accepts losing calibration/settings).
Pass = every item identical to step 1.

---

## Open points [U]
- BL ERASE screen access and whether it erases whole chip or only lfs/EEPROM.
- Whether BL reads blocks 0-66.
- Exact lfs free space on a real MK4 (needs on-device lfs_fs_size; estimate 5.9 MiB).
- 9.1.0 is INDX-only; future MK4 release (9.x) could change layout/lfs config — re-check `w25x.hpp`, `littlefs_flash_device.hpp`, `lfs.h` on each new release; game must refuse on any mismatch.
