# FST, Free Studio Technology (in RiffForge)

Header files that describe the VST2 plugin interface. Only `RiffForge-vsthost.exe`, the helper program that
runs VST2 plugins, and the test plugin are built with them. RiffForge itself isn't.

- Source: https://git.iem.at/zmoelnig/FST by IOhannes m zmölnig, version 0.177, commit `647af06`
- Licence: GNU General Public License, version 3 or later, see `LICENSE`
- Reverse-engineered without Steinberg's VST2 SDK; the author documents how. Not made or endorsed by Steinberg.
  VST is a trademark of Steinberg Media Technologies GmbH.

Only the three headers are copied here, in the folder JUCE looks for (`pluginterfaces/vst2.x`).
**Never add files from Steinberg's VST2 SDK**: its licence doesn't allow it.

## RiffForge's changes (2026-12-20)

FST marks what it hasn't found out yet with placeholder numbers. `fst.h` fills those in from two other
independent descriptions of the interface. Each change is marked `RiffForge:` in the file.

| What | From |
|---|---|
| Numbers of the host opcodes FST doesn't know | VeSTige |
| `effEditTop`, `effBeginSetProgram`, `effEndSetProgram` | VeSTige |
| `effSetBypass`, `effEditDraw`, `effEditMouse` | vst2sdk |
| `kVstAutomationReading` / `Writing`, the SMPTE frame rates, the order of the last fields of `VstTimeInfo` | VeSTige |
| Order and sizes in `VstMidiEvent`, `AEffect::flags` is 32 bits | VeSTige, vst2sdk |
| `VstPinProperties` is 128 bytes, and its flags | vst2sdk |

Fixed room for `VstEvents::events`, `VstSpeakerArrangement::speakers` and `MidiKeyName::keyName` (JUCE expects real
arrays), compile-time checks of the layout, and no compiler notes to FST's own developers.

- VeSTige: `vestige.h` in [Ardour](https://github.com/Ardour/ardour/blob/master/libs/ardour/ardour/vestige/vestige.h)
  and `aeffectx.h` in [LMMS](https://github.com/LMMS/lmms), by Javier Serrano Polo, GPL version 2 or later
- vst2sdk: https://github.com/Xaymar/vst2sdk by Xaymar Dirks, commit `339d4f3`, BSD 3-Clause:
  Copyright 2020 Michael Fabian 'Xaymar' Dirks <info@xaymar.com>. Only facts (numbers and sizes) are taken from it.
