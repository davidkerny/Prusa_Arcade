# prusa_doomed: DOOM pro tiskárny Prusa

> *Jeden muž. Jedna cívka. Jedna šance na nesmrtelnost.*
>
> Říká se, že za posledními dveřmi vojenské základny zamořené démony čeká cívka Prusamentu
> tak čistého, že kdo ji drží, nemůže zemřít. Josef „Pepa“ Průša se pro ni vydává na
> vražednou stezku, vyzbrojený pistolí, knoflíkem a neochvějnou vírou v open hardware. Mezi
> ním a cívkou stojí zombíci, impové, toxický sliz a dveře, které měly zůstat zavřené.
> Uspěje? A co ho nesmrtelnost bude stát?
>
> **Pomozte Pepovi získat cívku Prusamentu.**

*Fanouškovská pocta: příběh je vymyšlený a Josef Průša ani Prusa Research s ním nemají nic
společného.*

Součást [prusa_arcade](../README.cs.md), her pro tiskárny Prusa.

Samostatný firmware, který se nahraje **místo** oficiálního, stejně jako aktualizace od Prusy.
Návrat: nahraješ oficiální `.bbf` a všechno je jako dřív. Doom nesahá na EEPROM s nastavením,
na externí flash ani na bootloader. Kde to v kódu je a jak si to ověřit, popisuje
[SAFETY.md](SAFETY.md) (anglicky). Podrobnosti najdeš v [README.md](README.md) (anglicky).
Neoficiální komunitní projekt, nesouvisí s Prusa Research ani s id Software.

> **Stav:** starší verze běžela na skutečné tiskárně. Nové části (ventilátory, zvuky zbraní,
> jeden výstřel na klik, nová menu, druhá mapa, obličej, LED, verze pro XL, easter egg) jsou
> zatím otestované jen na PC. Verze 0.5.0, změny v [CHANGELOG.md](CHANGELOG.md).

## Tiskárny

| Tiskárna | Soubor |
|---|---|
| MK4, MK4S, MK3.9, MK3.9S | `prusa_doomed-mk4-<verze>.bbf` |
| MK3.5, MK3.5S | `prusa_doomed-mk3.5-<verze>.bbf` |
| CORE One | `prusa_doomed-coreone-<verze>.bbf` |
| CORE One L | `prusa_doomed-coreonel-<verze>.bbf` |
| XL (libovolný počet hlav) | `prusa_doomed-xl-<verze>.bbf`, zatím nevyzkoušené na XL |

## Verze

Teď je verze **0.5.0** (soubor `VERSION`). Uvidíš ji:

- v názvu souboru, např. `prusa_doomed-mk4-0.5.0.bbf`,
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

Tiskárny s deskou xBuddy jako u oficiálního firmwaru v klidu: ventilátor tisku je vypnutý
a ventilátor hotendu běží jen když je tryska horká, třeba hned po tisku (od 45 °C, dokud
nevychladne pod 40 °C): 1 s naplno a pak na 50 %. Studená tiskárna je potichu. Teplotu
trysky Doom jen čte.

Na XL jsou topení i ventilátory na hlavách a na vyhřívané podložce, které mají vlastní
řízení. Doom s nimi vůbec nekomunikuje: 30 s po poslední zprávě se samy restartují
s vypnutým topením, stejně jako při aktualizaci firmwaru. Ventilátor hotendu si každá hlava
řídí sama.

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

## Easter egg

Když dohraješ epizodu, místo stránky „order DOOM“ začne první mapa znovu jako nová hra
a pár kroků před tebou čeká cívka Prusamentu: oranžový filament, šestiúhelníkové bočnice,
otáčí se. Seber ji a dostaneš totéž co cheaty IDDQD a IDKFA: nesmrtelnost (zlaté brýle),
všechny zbraně, které jsou v datech, plnou munici, brnění 200 % a všechny klíče. Platí to,
dokud tiskárnu nevypneš (nebo nedáš QUIT GAME), nic se neukládá.
Náhled cívky: `make IWAD=doom1.wad spool-preview` → `build/spool-preview.png`.

## Nahrání

1. Na desce xBuddy (u XL na XLBuddy) musí být **ulomený „appendix“**, jinak bootloader nepodepsaný firmware
   nepřijme. **Ulomením přijdeš o záruku a nejde to vrátit.**
2. Stáhni si **oficiální `.bbf`** pro svoji tiskárnu (help.prusa3d.com), ať máš návrat
   připravený. Na USB disk zkopíruj `prusa_doomed-<tiskárna>-<verze>.bbf`.
3. Na tiskárně vyber v seznamu souborů `prusa_doomed-….bbf` a potvrď. Doom má záměrně verzi pod 1.0,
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
epizody a easter egg. Jiná dvojice se nevejde (E1M1 + E1M2 je o 156 KB větší) a celá první epizoda
potřebuje skoro dvakrát víc místa, než je. Epizody 2 a 3 („The Shores of Hell“ a „Inferno“) jsou
jen v plné verzi `doom.wad`, ne v shareware `doom1.wad`. S plnou verzí jde zkusit jejich
mapy, třeba `MAPS=E2M1` (zatím neotestované; když se nevejde, sestavení skončí chybou).
