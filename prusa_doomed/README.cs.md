# prusa_doomed: DOOM pro tiskárny Prusa

Součást [prusa_arcade](../README.cs.md), her pro tiskárny Prusa.

Samostatný firmware, který se nahraje **místo** oficiálního, stejně jako aktualizace od Prusy.
Návrat: nahraješ oficiální `.bbf` a všechno je jako dřív. Doom nesahá na EEPROM s nastavením,
na externí flash ani na bootloader. Kde to v kódu je a jak si to ověřit, popisuje
[SAFETY.md](SAFETY.md) (anglicky). Podrobnosti najdeš v [README.md](README.md) (anglicky).
Neoficiální komunitní projekt, nesouvisí s Prusa Research ani s id Software.

> **Stav:** starší verze běžela na skutečné tiskárně. Nové části (ventilátory, zvuky zbraní,
> jeden výstřel na klik, nová menu, druhá mapa, obličej, LED) jsou zatím otestované jen na PC.
> Verze 0.4.0, změny v [CHANGELOG.md](CHANGELOG.md).

## Tiskárny

| Tiskárna | Soubor |
|---|---|
| MK4, MK4S, MK3.9, MK3.9S | `prusa_doomed-mk4-<verze>.bbf` |
| MK3.5, MK3.5S | `prusa_doomed-mk3.5-<verze>.bbf` |
| CORE One | `prusa_doomed-coreone-<verze>.bbf` |
| CORE One L | `prusa_doomed-coreonel-<verze>.bbf` |

## Verze

Teď je verze **0.4.0** (soubor `VERSION`). Uvidíš ji:

- v názvu souboru, např. `prusa_doomed-mk4-0.4.0.bbf`,
- v pravém horním rohu hlavního menu,
- dole na stránce READ THIS!,
- na chybové obrazovce.

Co se v které verzi změnilo, je v [CHANGELOG.md](CHANGELOG.md) (anglicky). Starší buildy
číslo nemají, v hlavičce `.bbf` mají 0.0.1.

## Ovládání

Stejný seznam je ve hře: **hlavní menu > READ THIS!**

| Akce | Ovládání |
|---|---|
| otočení | knoflík (rychlé točení otáčí až 3× víc) |
| střelba | klik: jeden klik = jeden výstřel, držení nestřílí |
| dveře, spínač | klik, když jsou zavřené dveře nebo spínač přímo před tebou |
| chůze vpřed / vzad | levá půlka displeje: držet nahoře / dole |
| další zbraň | ťuknout na pravou půlku displeje |
| menu | podržet knoflík 1 s (na úvodní obrazovce stačí klik) |
| v menu | otočit = výběr, klik = potvrdit, podržet 1 s = zpět |
| konec | hlavní menu > QUIT GAME, nebo podržet knoflík 10 s; klik = ano, podržet = ne |

Bez dotyku přepíná dvojklik chůzi vpřed.

## Ventilátory

Jako u oficiálního firmwaru v klidu: ventilátor tisku je vypnutý a ventilátor hotendu běží
jen když je tryska horká, třeba hned po tisku (od 45 °C, dokud nevychladne pod 40 °C):
1 s naplno a pak na 50 %. Studená tiskárna je potichu. Teplotu trysky Doom jen čte.

## Obličej ve stavovém řádku

Obličej ve stavovém řádku je pocta Josefu Průšovi: šedá kšiltovka, brýle a zastřižené vousy
(tmavá linka podél čelisti, knírek, malá bradka, holé tváře).
`tools/prusa_face.py` mění jen barvy původních 42 obrázků, takže styl i všechny animace
zůstávají z Doomu:

| Obličej | Brýle |
|---|---|
| rozhlíží se, otáčí se k útočníkovi | bílá skla, zorničky sledují pohled |
| zdraví pod 60 % | růžové, podlité krví |
| velký zásah („ouch“) | vytřeštěné oči |
| dlouhá střelba | naštvané oči |
| god mód | zlaté |
| mrtvý | zavřené oči |

- Náhled všech obličejů před a po: `make IWAD=doom1.wad face-preview` → `build/face-preview.png`.
- Původní mariňák: `make IWAD=doom1.wad FACE=doomguy bbf`.
- Fanouškovská pocta, nesouvisí s Josefem Průšou ani s Prusa Research.

## LED pod displejem

| Kdy | Co dělají tři LED pod displejem |
|---|---|
| zásah od nepřítele | všechny tři červeně, čím větší zásah, tím jasněji |
| po zásahu | svítí naplno aspoň 0,5 s, a dokud je obrazovka červená; pak 1,5 s pozvolna zhasínají |
| střelba ze zbraně | prostřední žlutě, dokud svítí záblesk z hlavně (pěst a motorovka ne) |
| mimo hru, po QUIT GAME | zhasnuté |

Žlutá je stejná, jakou oficiální firmware používá pro varování (255, 255, 0).
Podsvícení displeje je na stejném řetězci a zůstává na 100 %, stejně jako u oficiálního
firmwaru. Barvy se nikam neukládají: po vypnutí nebo s oficiálním firmwarem je všechno jako
dřív. Zatím neotestované na tiskárně; verze bez LED: `make IWAD=doom1.wad CFLAGS_EXTRA=-DLEDS=0 bbf`.

## Nahrání

1. Na desce xBuddy musí být **ulomený „appendix“**, jinak bootloader nepodepsaný firmware
   nepřijme. **Ulomením přijdeš o záruku a nejde to vrátit.**
2. Stáhni si **oficiální `.bbf`** pro svoji tiskárnu (help.prusa3d.com), ať máš návrat
   připravený. Na USB disk zkopíruj `prusa_doomed-<tiskárna>-<verze>.bbf`.
3. Na tiskárně vyber v seznamu souborů `doom-….bbf` a potvrď. Doom má záměrně verzi pod 1.0,
   takže se bootloader může zeptat na nahrání starší verze. To potvrď.

## Návrat na oficiální firmware

1. Na USB disku nech **jen oficiální `.bbf`**.
2. **Hlavní menu > QUIT GAME** a klik (nebo podržet knoflík 10 s a pak klik). Tiskárna se
   restartuje do bootloaderu a nahraje oficiální firmware.
3. Když displej nic neukazuje: zapnout, počkat 30 s, podržet knoflík 10 s, pustit, kliknout.

Nastavení, kalibrace, Wi-Fi a Prusa Connect zůstanou, protože jsou v EEPROM a tam Doom nesahá.

## Sestavení

Data hry nejsou součástí repozitáře, použij vlastní `doom1.wad`.

```bash
make IWAD=doom1.wad bbf
```

Výsledek je v `build/`. Testy na PC: `make unit-test`, `make IWAD=doom1.wad host-test`,
`make IWAD=doom1.wad audio-preview`. Hotové `.bbf` nezveřejňuj, protože obsahují upravená
data shareware Doomu.

## Proč jen dvě mapy

Do flash se vedle enginu vejdou dvě mapy: **E1M1** a **E1M9** („Military Base“, tajná mapa
první epizody, přidat ji stojí nejmíň místa). Hrají se za sebou a po E1M9 přijde konec
epizody. Jiná dvojice se nevejde (E1M1 + E1M2 je o 176 KB větší) a celá první epizoda
potřebuje dvakrát víc místa, než je. Epizody 2 a 3 („The Shores of Hell“ a „Inferno“) jsou
jen v plné verzi `doom.wad`, ne v shareware `doom1.wad`. S plnou verzí jde zkusit jejich
mapy, třeba `MAPS=E2M1` (zatím neotestované; když se nevejde, sestavení skončí chybou).
