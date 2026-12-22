# Game data (while the game is developed)

Kept in the repository during development (Kerny's decision, Dec 2026; HANDOFF.md, Decisions).
The repository-wide rule in the top README (no licensed game data) is settled before the final
release.

- `carmdemo.zip`: the freeware Carmageddon demo, as downloaded from the link in Dethrace's
  README (`https://rr2000.cwaboard.co.uk/R4/PC/carmdemo.zip`); added by Kerny, Dec 2026.
  16 171 744 bytes, SHA-256 `b11f81f57fcd657f00af308e61dd5e5d601069a19b82c0262362773f389576b1`;
  1525 files, 40 MB unpacked. `make demo-data` unpacks it into `build/data/carmdemo` (the
  folder that holds `DATA/`): `make DATA=build/data/carmdemo host-test`.

That is 40 MB of 1997 violence in one zip: treat it like your uncle's box of unlabelled
video tapes, wear gloves and do not ask why they are sticky.
