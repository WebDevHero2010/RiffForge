# AI Drummer reference

`magenta.json` is what Google Magenta's own Magenta.js (`@magenta/music` 1.23.1, `@tensorflow/tfjs` 2.7.0)
writes for the rhythm in `taps.json` with the `tap2drum_2bar` model, taking its most likely groove
(no temperature): 32 steps x 27 values (9 hits, 9 velocities, 9 timing offsets).

RiffForge runs the same model in C++ (`Source/AiDrummer.cpp`). When `RF_AI_MODEL` points at the
downloaded model folder, the tests check that RiffForge's output matches this one (hits exactly,
every value within 1e-4).

To make it again: serve the model folder over http on 127.0.0.1:8765 and run
`node magenta_reference.js taps.json out.json` with those two packages installed.
`RiffForgeTests --ai-ref <model folder> taps.json out.json` writes RiffForge's side.
