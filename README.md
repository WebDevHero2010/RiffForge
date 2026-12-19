# RiffForge groove packs

This branch holds the drum pattern packs that RiffForge offers under
**VIRTUAL DRUMMER › SESSION › Get more grooves...** (from version 2.4.2).

- `catalog.json`: the list RiffForge reads. Each pack has its name, description, licence,
  credit, file and SHA-256 checksum. RiffForge installs a pack only if its checksum matches.
- `packs/`: the packs, in RiffForge's pattern format (one character per 16th note: `.` off,
  `x` hit, `X` accent, `g` ghost note).

Only material whose licence allows sharing it (CC0 or CC BY) goes here, always with its credit.

## Packs

- **GMD Fills** (`packs/gmd-fills.json`) and **GMD Phrases** (`packs/gmd-phrases.json`): from the
  **Groove MIDI Dataset** by Google Magenta (Gillick et al., "Learning to Groove with Inverse
  Sequence Transformations", ICML 2019, https://magenta.tensorflow.org/datasets/groove), made
  available by Google LLC under the Creative Commons Attribution 4.0 International License
  (CC BY 4.0, see `packs/LICENSE-GrooveMIDI.txt`). RiffForge changed them: each performance was
  quantised to 16th notes (keeping accents and ghost notes), and cut into one-bar fills (Fills)
  or four-bar phrases of three bars of groove and a fill (Phrases). To rebuild them, with the
  dataset's MIDI files (`groove/`, with `info.csv`), from the main branch:

  ```
  cmake --build build --target MakePatterns
  ./build/MakePatterns_artefacts/Release/MakePatterns --fills groove packs/gmd-fills.json
  ./build/MakePatterns_artefacts/Release/MakePatterns --phrases groove packs/gmd-phrases.json
  ```

  Then update the pattern counts, sizes and checksums in `catalog.json`.
