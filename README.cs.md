# prusa_arcade

Hry pro 3D tiskárny Prusa. Každá hra je samostatný firmware: nahraješ ho **místo**
oficiálního, stejně jako aktualizaci. Když pak nahraješ oficiální `.bbf`, tiskárna je
zpátky i se všemi nastaveními.

Neoficiální komunitní projekt, nesouvisí s Prusa Research.

## Hry

| Složka | Hra | Tiskárny | Stav |
|---|---|---|---|
| [prusa_doomed](prusa_doomed/README.cs.md) | DOOM: Josef „Pepa“ Průša se probíjí za cívkou Prusamentu, která dává nesmrtelnost. Mapy ze shareware epizody, které se vejdou, jeho obličej ve stavovém řádku, hudba, LED efekty | MK4, MK4S, MK3.9, MK3.5, CORE One, CORE One L, XL | 0.5.0 (XL zatím nevyzkoušené na tiskárně) |

Nápady do budoucna: emulátor ZX Spectra a na něm další hry, Wolfenstein 3D nebo podobná hra.

## Pravidla pro každou hru

Co slibuje [prusa_doomed/SAFETY.md](prusa_doomed/SAFETY.md), platí pro každou hru tady:

- Nikdy nezapisovat, co si drží oficiální firmware: EEPROM s nastavením, externí flash,
  bootloader, option bytes. Po nahrání oficiálního firmwaru je všechno jako dřív.
- Hned po startu: topení vypnuté a motory odpojené, jako když oficiální firmware nic nedělá.
- Verze pod 1.0, aby bootloader vždycky bral oficiální firmware jako novější.
- V repozitáři nejsou herní data ani firmware (žádné `.wad`, ROM ani `.bbf`). Každá hra
  si je sestaví z dat, která dodáš.

## Struktura

| Cesta | Co |
|---|---|
| `prusa_doomed/` | DOOM: engine (z GBADoomu), vrstva pro desky xBuddy a XLBuddy (`platform/xbuddy`), nástroje na WAD, testy na PC |

Vrstva pro desku (displej, knoflík, dotyk, reproduktor, LED, bezpečný stav, balení do
`.bbf`) na Doomu nezávisí. S druhou hrou se přesune do společné složky nahoře, aby všechny
hry používaly stejný otestovaný kód.

## Licence

Každá složka má svou. `prusa_doomed`: GNU GPL v3 nebo novější, engine GPL v2 nebo novější
(viz [jeho README](prusa_doomed/README.md#licence)).
