# Game data (while the game is developed)

Kept in the repository during development (Kerny's decision, Dec 2026; HANDOFF.md, Decisions).
The repository-wide rule in the top README (no licensed game data) is settled before the final
release.

- `carmdemo.zip`: the freeware Carmageddon demo, exactly as downloaded
  (`https://rr2000.cwaboard.co.uk/R4/PC/carmdemo.zip`, linked from Dethrace's README). Not here
  yet: GitHub's "Add file", "Upload files" puts it in. `make demo-data` unpacks it into
  `build/data/carmdemo` and prints the folder to pass as `make DATA=... host-test`.
