# Cloud Seed core in RiffForge

From https://github.com/GhostNoteAudio/CloudSeedCore (commit in `COMMIT`), MIT licensed (see `LICENSE`),
by Ghost Note Audio / Valdemar Erlingsson. RiffForge is not made by Ghost Note Audio.

Changed for building on macOS and Linux: `std::sinf`/`std::sqrtf` and friends became `std::sin`/`std::sqrt`,
and `strcpy_s` became `snprintf`. Built in `Source/RackEffects.cpp` with `BUFFER_SIZE` 256.
