# ZX Spectrum pro Prusa MK4

Emulátor ZX Spectra 48K/128K jako firmware pro tiskárnu Prusa MK4 (deska xBuddy).
Hry se nahrávají z USB flashky. Ovládá se knoflíkem, dotykem, USB klávesnicí, myší nebo gamepadem přes USB hub.
Na platformě vychází z projektu DOOM pro MK4.

> **TL;DR**
> 1. Na flashku nakopíruj obsah `release/usb-starter/` (složka `ZX/` s ROM) a k ní hry (`.tap .tzx .z80 .sna`) do `ZX/HRY/`.
> 2. Do kořene flashky dej `zx-mk4-0.1.6.bbf` a nahraj ho jako firmware. Tiskárna musí mít odlomený „appendix“.
> 3. Hraj. Menu otevřeš podržením knoflíku 1 s. Zpět k tisku: **Menu → Konec** a v bootloaderu nahraj oficiální `.bbf`.
>
> ✅ Verze 0.1.6 běží na tiskárně: flashka, USB hub, klávesnice i myš fungují. Viz [Stav testování](#stav-testování).

## Co to umí

| | |
|---|---|
| Modely | ZX Spectrum 48K a 128K (AY zvuk, stránkování paměti) |
| Formáty | `.tap`, `.tzx` (standardní i turbo bloky, pure tone/data, direct recording), `.z80` (v1/v2/v3, 48K i 128K), `.sna` (48K i 128K) |
| Nahrávání z pásky | okamžité (ROM trap) nebo věrné přes ROM loader s rychlým převíjením; vlastní loadery a turbo se nahrávají v reálném čase, zrychleně |
| `LOAD ""` | napíše se samo; u 128K se zvolí „Tape Loader“ |
| Obraz | 256×192 + okraj, zvětšení 1,5× na 384×288, vyhlazený nebo ostrý; barvy okraje po řádcích |
| Zvuk | beeper + AY-3-8912, 31,25 kHz PWM do repráčku tiskárny, hlasitost 0–10 |
| Ukládání | rychlé uložení a nahrání pozice (`ZX/SAVES/<hra>.sna`); nastavení ovládání pro každou hru zvlášť |
| Ovládání | knoflík, dotyk, USB klávesnice, myš (Kempston mouse nebo joystick), HID gamepady, klávesnice Spectra na displeji |
| Joystick | Kempston, Sinclair 1, Sinclair 2, Cursor, QAOP+mezera |

## Instalace

| Krok | Co udělat |
|---|---|
| 1 | Flashka FAT32 nebo exFAT. Nakopíruj na ni složku `ZX/` z `release/usb-starter/`. |
| 2 | Hry dej kamkoli do `ZX/`, například do `ZX/HRY/`. Podsložky fungují. |
| 3 | `release/zx-mk4-0.1.6.bbf` zkopíruj do **kořene** flashky. |
| 4 | Tiskárna musí mít odlomený appendix (jinak bootloader nepustí nepodepsaný firmware). Stejné jako u DOOMa. |
| 5 | Flashku zastrč do tiskárny a restartuj ji. Bootloader nabídne nahrání `.bbf`. |
| 6 | Návrat k tisku: v emulátoru **Menu → Konec** (restart do bootloaderu), na flashce měj oficiální `MK4_x.y.z.bbf`. Nastavení tiskárny zůstane. |

Další soubory `.bbf` v `release/`: `zx-mk3.5-…`, `zx-coreone-…`, `zx-coreonel-…`. Mají stejnou desku a displej jako MK4. Primární cíl je MK4.

## Flashka

| Cesta | Obsah |
|---|---|
| `ZX/ROM/48.rom` | ROM 48K (16 KB), povinná |
| `ZX/ROM/128-0.rom`, `128-1.rom` | ROM 128K (2× 16 KB), jen pro 128K hry |
| `ZX/…` | hry, libovolné podsložky; prohlížeč začíná v `ZX/` |
| `ZX/SAVES/` | uložené pozice (`.sna`) a ovládání her (`.cfg`), vzniká samo |
| `ZX/zxmk4.cfg` | globální nastavení, vzniká samo |

ROM se hledají i v `/ROM/` a v kořeni flashky. ROMky jsou ty z emulátoru Fuse. Amstrad povoluje jejich šíření s emulátory, pokud zůstane copyright a nic se za ně neprodává.

## Ovládání

### Knoflík tiskárny

| Akce | V menu / prohlížeči | Ve hře |
|---|---|---|
| Otočit | nahoru/dolů | joystick vlevo/vpravo (nebo nahoru/dolů, viz menu „Knoflík“) |
| Klik | potvrdit | fire |
| Držet 1,2 s | zpět | **menu** |

### Dotyk

| Kde | Ve hře |
|---|---|
| Levá polovina, tahat prstem | směr joysticku (relativně od místa dotyku) |
| Pravá polovina | fire |
| Roh vpravo nahoře | menu |
| Roh vlevo nahoře | klávesnice Spectra na displeji (CS a SS jsou přepínací) |

V menu: ťuknutí vybere položku. Pravá třetina řádku mění hodnotu. Pruh dole: ‹ strana | zpět | strana ›.

### USB klávesnice

| Klávesa | Funkce |
|---|---|
| písmena, čísla, Enter, mezera | klávesy Spectra |
| Shift | CAPS SHIFT (US znaky jako `"` `:` `+` se převedou na SYMBOL kombinace) |
| levý Ctrl / Alt | SYMBOL SHIFT |
| Backspace | DELETE (CAPS+0) |
| šipky + pravý Ctrl/Alt | joystick (dle nastavení), pravý Ctrl/Alt = fire; při Kempstonu šipky navíc = kurzorové klávesy Spectra (CAPS+5/6/7/8) |
| rozložení | výchozí QWERTZ (česká klávesnice: Z a Y prohozené jako na štítcích), v menu „USB klávesnice“ lze přepnout na QWERTY |
| Esc / F1 | menu |
| F2 / F3 | uložit / nahrát pozici |
| F4 | klávesnice na displeji |
| Pause | BREAK |

### Myš a gamepad

| Zařízení | Funkce |
|---|---|
| Myš | Kempston mouse (pro hry, které ji umí), nebo jako joystick (pohyb = směr, levé tlačítko = fire) |
| Gamepad (HID) | páčka/kříž = joystick, tlačítka 1–5 = fire, Select/Start = menu; až 2 pady |

Funguje vše, co se hlásí jako běžné HID. Xbox ovladače (XInput) ne.

## Menu ve hře

| Položka | Co dělá |
|---|---|
| Pokračovat | zpět do hry |
| Uložit / Nahrát pozici | `ZX/SAVES/<hra>.sna` |
| Joystick | Kempston / Sinclair 1 / Sinclair 2 / Cursor / QAOP |
| Knoflík | vlevo/vpravo nebo nahoru/dolů |
| Myš | Kempston mouse / joystick |
| Klávesnice na displeji | zapnout / vypnout |
| Hlasitost | 0–10 |
| Obraz | vyhlazený / ostrý |
| Nahrávání z pásky | rychlé (trap) / věrné (přes ROM, zrychleně) |
| Model pro pásky | auto (128K, když je „128“ v názvu) / 48K / 128K |
| Restart hry, Jiná hra, Nápověda, Konec | … |

Joystick, knoflík a myš se pamatují pro každou hru zvlášť.

## Kde vzít hry

| Zdroj | Poznámka |
|---|---|
| [Spectrum Computing](https://spectrumcomputing.co.uk) | databáze ZXDB, ke stažení u her, kde to autoři povolili |
| [World of Spectrum Classic](https://worldofspectrum.net) | archiv `.tap/.tzx/.z80` |
| itch.io, hledat „zx spectrum“ | nové homebrew hry, často zdarma |

Hledej třeba „Tetris“, „Sokoban“, „Tank“ nebo „Battle“. Stahuj jen to, co autor dovoluje šířit. Archivy `.zip` nejdřív rozbal na PC.

## Stav testování

| Co | Výsledek (0.1.6, na tiskárnách) |
|---|---|
| Start, obraz, menu | funguje |
| Flashka (při startu i zastrčená později) | funguje |
| USB hub | funguje |
| USB klávesnice | funguje (Num Lock se po připojení rozsvítí) |
| USB myš | funguje |
| Enter na klávesnici | funguje (ověřeno `PRINT 7` + Enter). Hry ho ale k potvrzení většinou nepoužívají, viz níže. |
| Gamepad, dotyk, knoflík ve hře | zatím bez zprávy |

Historie oprav USB:

| Verze | Problém | Oprava |
|---|---|---|
| 0.1.0–0.1.4 | port vidí zařízení (`p1`), ale nic se nepřipojí (`d0`), log: `Control transfer timed out` | — (diagnostika na displeji) |
| 0.1.6 | TinyUSB přeložený bez `-fno-strict-aliasing`: fronta událostí kopíruje po 4 bajtech a při `-O2` přišlo „připojeno“ s portem 0 místo 1 | `-fno-strict-aliasing`; napájení portu (PD8) až po startu hostu jako Prusa FW; pojistka: když port po 1 s hlásí připojení bez enumerace, ohlásí ho emulátor sám |
| 0.1.6 | česká klávesnice: Z/Y prohozené (USB posílá polohu klávesy) | výchozí QWERTZ, přepínatelné v menu |
| 0.1.6 | šipky jen jako Kempston joystick | při Kempstonu šipky navíc = CAPS+5/6/7/8 |

### Jak se hry ovládají (častý omyl)

Hry pro Spectrum potvrzují většinou **jinou klávesou než Enter**: číslem z menu, `0`, mezerou nebo fire na joysticku. Na obrazovce hry obvykle stojí, co zmáčknout.

| Hra | Ovládání |
|---|---|
| Knight Lore | v menu číslem vyber ovládání (Kempston = joystick, šipky, knoflík), hru spustí `0` |
| Elite | hodně kláves, dobrý test klávesnice; leták s klávesami je v návodu ke hře |
| Deathchase | výběr ovládání v menu, pak start podle nápisu na obrazovce |

Myš: tyhle tři hry myš nepodporují. V menu „Myš → joystick“ jde myší hrát jako joystickem. Kempston myš přímo podporují kreslicí programy (např. OCP Art Studio).

## Omezení

| Co | Proč / dopad |
|---|---|
| Obraz při celoobrazovkových změnách ~15 fps | SPI displej (42 MHz) víc nepřenese. Emulace i zvuk běží dál 50 Hz. Běžné hry mění jen část obrazu. |
| Bez „contended memory“ | multicolor efekty a některá dema nemusí vypadat přesně; hry ano |
| Nepodporováno | `.zip`, `.rzx`, `.dsk` (+3), +2A/+3, Timex, ULAplus, AY na 48K |
| Repráček | je to bzučák tiskárny: zvuk je tichý a plechový |
| USB hub | tiskárna dává omezený proud; víc zařízení = hub s vlastním napájením |

## Bezpečnost

Firmware nikdy nezapne topení ani motory. Nesahá na EEPROM, externí flash, interní flash ani na konfiguraci dotyku. Podrobně v [SAFETY.md](SAFETY.md).

## Sestavení

| Příkaz | Výsledek |
|---|---|
| `make` | `build/zx-mk4.elf`, `.bin` a `build/zx-<tiskárna>-<verze>.bbf` (potřebuje `arm-none-eabi-gcc`) |
| `make host` | `build/zxhost`, celý emulátor i UI na PC, screenshoty do `.ppm` |
| `make test` | 11 testů: boot 48K/128K, TAP/TZX/turbo, ROM loader, `.sna`, `.z80` v1/v3, celé UI |

Velikost: ~100 KB flash. RAM: 3 banky Spectra v CCM, 5 bank + ROM v SRAM, ~20 KB volné.

Výkon změřený v qemu (Cortex-M4, počet instrukcí): Z80 jádro ~0,45 mil. instrukcí na snímek, tedy ~20 % CPU na 168 MHz. Překreslení celé obrazovky stojí ~1,6 mil. instrukcí, ale omezuje ho SPI, ne CPU.

### Struktura

| Složka | Obsah |
|---|---|
| `src/zx/` | stroj: ULA, paměť, časování, páska, snapshoty, zvuk, video |
| `src/app/` | běh hry, vstupy, nastavení, HID parser gamepadů |
| `src/ui/` | prohlížeč her a menu |
| `platform/xbuddy/` | tiskárna: displej, knoflík, dotyk, USB host, PWM zvuk, LED, větráky |
| `platform/host/` | PC verze pro testy |
| `third_party/` | z80emu, TinyUSB, FatFs, CMSIS |

## Licence

| Část | Licence |
|---|---|
| tento projekt | GPL-3.0 (jako DOOM pro MK4) |
| z80emu (Lin Ke-Fong) | „free, do whatever you want with it“ |
| TinyUSB | MIT |
| FatFs | BSD-like (ChaN) |
| CMSIS | Apache-2.0 |
| ROM Spectra | © Amstrad, šíření s emulátory povoleno |
