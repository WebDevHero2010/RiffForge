# Drum patterns

- `riffforge.json`: RiffForge's own patterns. Part of RiffForge (AGPL-3.0-or-later).
- `groove.json`: grooves from the **Groove MIDI Dataset** by Google Magenta (Gillick et al.,
  "Learning to Groove with Inverse Sequence Transformations", ICML 2019,
  https://magenta.tensorflow.org/datasets/groove), made available by Google LLC under the
  Creative Commons Attribution 4.0 International License (CC BY 4.0, see `LICENSE-GrooveMIDI.txt`).
  RiffForge changed them: each "beat" performance was quantised to 16th notes (keeping swing and
  dynamics as accents and ghost notes) and cut down to its main 1, 2 or 4-bar loop. Each pattern's
  `credit` names its drummer. To rebuild it from the dataset:

  ```
  cmake --build build --target MakePatterns
  ./build/MakePatterns_artefacts/Release/MakePatterns <path to groove/ with info.csv> Resources/Patterns/groove.json
  ```

Lanes hold one character per 16th note: `.` off, `x` hit, `X` accent, `g` ghost note.
