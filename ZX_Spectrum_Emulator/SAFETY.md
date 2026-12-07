# Bezpečnost: na co firmware sahá a na co ne

Pravidla jsou převzatá z DOOMa pro MK4. Cíl: tiskárna nic neudělá sama a oficiální firmware po návratu najde všechno tak, jak ho nechal.

## Nikdy

| Co | Kde | Proč |
|---|---|---|
| Topení trysky a podložky | PB1, PB0, PG10 | drží se trvale vypnuté, od první instrukce po reset |
| Motory | enable PB9, PB8, PD10 = neaktivní; CS driverů TMC neaktivní | osy jsou volné, nic se nehne |
| I2C2 | EEPROM ST25DV64K, FUSB302B, TCA6408A | konfigurace tiskárny zůstane netknutá |
| SPI5 | externí flash W25X | data oficiálního FW |
| Interní flash | 0x08000000+ | zapisuje jen bootloader |
| Backup SRAM | 0x40024000 | data power panic |
| Konfigurace GT911 | 0x8047–0x8100 | zápis je povolený jen do 0x814E (potvrzení dotyku) |
| DXRAM bootloaderu | 0x20000000–0xFF | výjimka: příznak „update“ při Menu → Konec, stejně jako M997 |

## Používá

| Periferie | Piny | K čemu |
|---|---|---|
| SPI6 + DMA2 Stream5 | PG12–14, PD15 (D/C), PD11 (LCD/LED), PG4 | displej ILI9488, LED pod displejem |
| I2C3 (bit-bang, jen čtení) | PA8, PC9 | dotyk GT911 |
| GPIO vstupy | PD13, PD12, PG3 | knoflík |
| TIM2 CH1 + DMA1 Stream1 | PA0 | bzučák: PWM 31,25 kHz, střída nejvýš 50 % (jako pípání Prusa FW), prázdný buffer = ticho |
| OTG_HS (interní FS PHY) | PB14, PB15 | USB host: flashka, hub, klávesnice, myš, gamepad |
| GPIO výstup | PD8 | napájení USB portu (low = zapnuto). Po startu 200 ms vypnuto, pak zapnuto, stejně jako oficiální FW |
| ADC1 kanál 10 (jen čtení) | PC0 | termistor trysky: dokud je horká, běží její větrák |
| Větráky | dle BOM id desky | větrák modelu vypnutý; větrák hotendu jen když je tryska teplejší než ~45 °C |
| IWDG | — | jen se obnovuje, pokud ho bootloader spustil |

## Start a pád

| Situace | Co se stane |
|---|---|
| Start | reset všech periferií (kromě backup domény), hned potom bezpečný stav topení a motorů |
| HardFault, assert | červená obrazovka s registry. Znovu vypne topení, ztiší zvuk, větrák hotendu na plno. Klik knoflíkem = restart do bootloaderu. |
| Vytažení flashky během hry | páska se odpojí, hra běží dál z RAM |
| Menu → Konec | ztišení, LED vypnout, restart do bootloaderu (nabídne `.bbf` z flashky) |
