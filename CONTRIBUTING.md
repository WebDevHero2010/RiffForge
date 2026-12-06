# Contributing to RiffForge

Thanks for helping out! This is a small hobby project, so keep things friendly and simple.

Chat with other players and the developer on the [RiffForge Discord](https://discord.gg/MGCbetZPn8).

## Reporting bugs
Open an issue and include:
- your OS, and your audio interface and driver (ASIO / WASAPI / CoreAudio / ALSA)
- what you did, what you expected, and what happened
- the plugin name and version, if a plugin is involved

## Building
See the README. Run the engine tests before sending a pull request:
```bash
cmake -S . -B build -DRIFFFORGE_TESTS=ON
cmake --build build --config Release
build/RiffForgeTests_artefacts/Release/RiffForgeTests
```

## Code style
- C++20, JUCE style (4-space indent, a space before the parentheses in calls)
- Nothing on the audio thread may allocate memory or wait on a lock held for long. Follow the existing snapshot/transport pattern in `Engine.cpp`.
- All drawing is done in code (see `Widgets.h`). Please don't add images, fonts or assets you don't have the rights to.

## License
By contributing, you agree that your contributions are licensed under AGPL-3.0-or-later, the same as the rest of the project.
