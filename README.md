<p align="center">
  <img src="docs/icon.png" width="112" alt="RiffForge icon">
</p>

<h1 align="center">RiffForge</h1>

<p align="center"><strong>A free, open-source, riff-based guitar recorder for Windows, macOS and Linux.</strong></p>

<p align="center">
  <a href="https://discord.gg/MGCbetZPn8"><img src="https://img.shields.io/badge/Discord-Join%20the%20community-5865F2?logo=discord&logoColor=white" alt="Join the RiffForge Discord"></a>
  <a href="https://github.com/WebDevHero2010/RiffForge/releases/latest"><img src="https://img.shields.io/github/v/release/WebDevHero2010/RiffForge?label=Download" alt="Latest release"></a>
  <a href="https://webdevhero2010.github.io/RiffForge/"><img src="https://img.shields.io/badge/User%20guide-Read%20it-ffb020" alt="User guide"></a>
</p>

<p align="center"><strong>New to RiffForge? Read the <a href="https://webdevhero2010.github.io/RiffForge/">illustrated user guide</a>.</strong></p>

Plug in your guitar, play through a modeled amp, a NAM capture or your own VST3/AU plugins, record riffs over a virtual drummer playing real sampled drum kits, drag them onto a song timeline, and export the mix.

RiffForge is a love letter to the classic riff-based recording workflow of RiffWorks, rebuilt from scratch as a modern native app with [JUCE](https://juce.com).

![RiffForge - layers view](docs/screenshots/layers.png)

| Virtual Drummer | Virtual Bassist |
|---|---|
| ![Virtual Drummer](docs/screenshots/drums.png) | ![Virtual Bassist](docs/screenshots/bassist.png) |

| Amp Rack | Modern Dark theme |
|---|---|
| ![Amp Rack](docs/screenshots/effects.png) | ![Modern Dark theme](docs/screenshots/modern-dark-layers.png) |

### Themes
Click **LOOK** under the logo to pick a theme. The layout stays the same and only the colours change. Your choice is remembered. The same window sets the panels, corners and riff bank: see [LOOK](#look).

| Theme | Look |
|---|---|
| **THE OG THEME** | Hardware rack: brushed metal, chrome knobs, yellow LCDs, analog VU meters |
| **Modern Dark** | Flat charcoal with amber accents and gold amp knobs |
| **Dracula** | The [Dracula](https://draculatheme.com) palette: purple accents, pink amp knobs |
| **Neon Tide** | Deep navy with teal and aqua |
| **Neon Arcade** | Indigo with orange and yellow |
| **Night** | Midnight blue to plum with rose accents |
| **Snow** ✨ | Animated: snow falls behind the panels on a winter-night palette |
| **Fire** ✨ | Animated: flames and embers rise behind the panels in black, orange and gold |
| **Garden of Words** ✨ | Animated: rain falls over a misty jade garden, rippling the pond |
| **God of Thunder!** ✨ | Animated: a storm, with branching lightning that lights up the clouds |
| **5cm per Second** ✨ | Animated: cherry petals tumble slowly through a lavender twilight |
| **Wake me Up When September Ends** ✨ | Animated: maple and other leaves swing down through an autumn dusk |
| **I really want to stay at your house** ✨ | Animated: the Earth turns slowly above the Moon's cratered horizon, in deep blue, lilac and purple |
| **The Edgerunner** ✨ | Animated: a rainy neon city at night, with flying cars, flickering windows and buzzing signs, in teal and yellow |
| **Starry Night** ✨ | Animated: a black, starry sky over dark hills and pines, with the odd meteor and now and then a meteor shower ([palette](https://colorhunt.co/palette/0b132b1c25413a506b5bc0be)) |
| **Northern Lights** ✨ | Animated: green and violet auroras ripple over snowy pines and a frozen lake that mirrors them, with light snow (new in 2.4.5) |
| **Synthwave Sunset** ✨ | Animated: a striped retro sun sinks behind neon-edged mountains while a glowing grid rolls toward you (new in 2.4.5) |
| **Deep Blue** ✨ | Animated: under the sea, with swaying kelp, fish, glowing jellyfish, bubbles and sunbeams from the surface (new in 2.4.6) |
| **Desert Highway** ✨ | Animated: a road runs to the sunset past mesas, saguaros and telephone poles, with the odd car (new in 2.4.6) |
| **Lava Flow** ✨ | Animated: a glowing volcano, with rivers of lava flowing toward you, sparks and drifting smoke (new in 2.4.6) |
| **Rainy Street** ✨ | Animated: rain on a city street at night, with lit windows, neon signs, street lamps and their reflections on the wet road (new in 2.4.6) |
| **doom is many things...** ✨ | Animated: an iron castle on a crag under a green storm, with a turning ring of runes, green lightning, bolts of magic that streak across the sky and burst, flickering windows, ash and embers (new in 2.4.6) |
| **Minus Zero** ✨ | Animated: a night sea in the rain, where the glowing plates of something huge rise and sink just under the surface while a city burns under gold lightning and a small fishing boat rocks in front (new in 2.4.6) |
| **Cherry Blossom** | Navy dusk with cream text and blossom-pink accents ([palette](https://colorhunt.co/palette/f4f0ebd5b0b03b3b5e1a1d46)) |
| **Light** | Clean white panels with blue accents |
| **Bloom in the Window** | A soft light theme: light greys in steps instead of white, waveforms and meters made of fine bars, and a blue accent. It has its own button shapes and lettering too |

![The nine still themes](docs/screenshots/themes.png)

### Animated themes and glass panels
Seventeen themes animate the window background: **Snow**, **Fire**, **Garden of Words** (rain), **God of Thunder!** (lightning), **5cm per Second** (cherry petals), **Wake me Up When September Ends** (autumn leaves), **I really want to stay at your house** (the Earth from the Moon), **The Edgerunner** (a neon city), **Starry Night** (stars and meteors), **Northern Lights** (auroras over a frozen lake), **Synthwave Sunset** (a retro sun and neon grid), **Deep Blue** (under the sea), **Desert Highway** (a road into the sunset), **Lava Flow** (a volcano), **Rainy Street** (a city street in the rain), **doom is many things...** (a castle under a ring of runes) and **Minus Zero** (something glowing under a stormy sea). **Panels** in the LOOK window sets how the panels look:
- **Solid:** the classic look.
- **Glass:** see-through panels.
- **Frosted:** see-through with a soft blur (Gaussian-style), like frosted glass.

The **SEE-THROUGH** slider sets how much shows through (10–80 %). Glass works with every theme except THE OG THEME, which is modelled on real hardware. On the still themes, the theme's own colours glow softly through the glass. Choosing an animated theme turns on frosted panels if your panels are solid, so you can see the animation.

The animation pauses while RiffForge is minimised. It runs in the screen-drawing code, separate from the audio engine. On an older computer, if recording ever stutters, switch to a still theme to save processing power.

![Snow and Fire with glass and frosted panels](docs/screenshots/animated-themes.png)
![Garden of Words, God of Thunder!, 5cm per Second and Wake me Up When September Ends](docs/screenshots/animated-themes-2.png)
![I really want to stay at your house, The Edgerunner and Starry Night](docs/screenshots/animated-themes-3.png)
![Northern Lights and Synthwave Sunset with glass and frosted panels](docs/screenshots/animated-themes-4.png)
![Deep Blue, Desert Highway, Lava Flow and Rainy Street](docs/screenshots/animated-themes-5.png)
![doom is many things... and Minus Zero](docs/screenshots/animated-themes-6.png)

### LOOK
The **LOOK** button under the logo opens one window for how RiffForge looks:
- **Theme** and **Panels** (solid, glass or frosted).
- **Corners** on buttons, riffs and panels: **Squared**, **Soft**, **Rounded** or **Pill**.
- **Riff slots shown:** 6, 8, 12 or 18. Fewer slots means bigger riff buttons in the same space. The riff bank never runs out: when it fills, a new page opens.
- **Riff colour** (stripe, outline or full fill) and **riff label** (the name, name + bars, or name + time).
- **Riff scrolling:** the dial (smooth scroll) or arrows (page by page).
- **Levels meter:** its style and speeds (see LEVELS below).
- **FX frame:** a light around the layers while effects are on: cyan while the riff's **RIFF FX** are on, orange while **MASTER FX** are on, and with both on the two colours flow into each other. Styles: **Halo** (a soft glow, the default), **Rails** (lines along the top and bottom), **Electric** (one live wire with surges of current running round it), **Patrol** (a light circling the edge) or **Off**. You choose which of the two it shows, whether it pulses to the tempo while playing, and its strength (1 to 10, 5 by default). A small preview shows the style as you choose.

<img src="docs/screenshots/look.png" width="620" alt="The LOOK window">
<img src="docs/screenshots/fx-frame.png" width="620" alt="The Halo FX frame with RIFF FX and MASTER FX on">

### Glow
**GLOW** has an **ON/OFF** button, and under it one button that shows the scene and intensity (like "THEME · 5"). That button opens **Stage scenes**:
- **Scene:** **Theme** (the theme's own colours, the glow RiffForge always had), **Tube Amp**, **Neon Club**, **Arena** or **Midnight**.
- **What glows:** the riff bank, the VU meters, the input, the monitor button and the levels. The meters glow brighter as the signal gets louder.
- **Intensity** from **1** (faint) to **10** (brightest).

Glow works with every theme and is remembered. **Bloom in the Window** remembers its own setting and starts with glow off.

![Glow in Modern Dark](docs/screenshots/glow.png)

### Start window
Every launch opens a start window: start a **New Project**, **Open** one, **Import from RiffWorks** (a song, a riff or a whole folder of songs, see [Coming from RiffWorks](#coming-from-riffworks)), or pick from your **10 most recent projects**. Each recent project has a folder button to **show it in its folder**, and an **×** to take it off the list (the file stays where it is). If a project has been moved or deleted, it shows as *File not found*; clicking it offers to remove it from the list (or keep it, if the drive is just unplugged). New projects start clean, with an empty song and one riff, "Riff 1", with no layers yet (recording makes the first, like RiffWorks). **CREATE** adds Riff 2, Riff 3 and so on.

<img src="docs/screenshots/start-window.png" width="420" alt="Start window">

### Recent projects
Click **RECENTS** (between NEW and OPEN) any time for the **Recent Projects** window: the same list, on its own. Click a song to open it (RiffForge asks first if your current song has unsaved changes), or use the **arrow keys** and **Enter**. **Delete** takes the chosen song off the list. **CLEAR MISSING** removes every song that wasn't found in one go, **OPEN OTHER...** browses for a project, and **Esc** or **CLOSE** closes it.

<img src="docs/screenshots/recents-window.png" width="420" alt="Recent Projects window">

## Community
Come hang out on the **[RiffForge Discord](https://discord.gg/MGCbetZPn8)**. Share your riffs and songs, get help with setup, report bugs and suggest features. You can also get there from inside the app: the **?** key at the end of the file keys, or **DISCORD** on the **APP & HELP** card in SETTINGS. To send a bug report or an idea straight to the team without an account, use **Send feedback...** in the same **?** menu (2.4.5).

Share your finished songs and riffs on **[CloudForge](https://thecloudforge.io)**, RiffForge's own free website (2.4.5): see [Share to CloudForge](#share-to-cloudforge).

## System requirements
| | Windows | macOS | Linux |
|---|---|---|---|
| **System** | Windows 10 or 11, 64-bit | macOS 11 Big Sur or newer | Ubuntu 22.04 or newer, or another distribution from mid-2022 on (Debian 12, Fedora 36, Linux Mint 21...), 64-bit x86_64 |
| **Processor** | Any 64-bit Intel or AMD | Apple Silicon or Intel (one Universal app, native on both) | Any 64-bit Intel or AMD |
| **Audio** | ASIO (with your interface's ASIO driver) or Windows Audio | Core Audio | ALSA (works with PipeWire and PulseAudio) |

For all three: 4 GB of memory (8 GB or more for long songs with many layers), about 1 GB of free disk space plus room for downloaded drum kits and basses (about 100 MB to over 1 GB each), an audio interface for your guitar, and headphones. NAM captures and plugins use the most processing power; on an older computer, a classic amp or a bigger buffer keeps recording smooth. If the AppImage won't start, install FUSE 2 (`sudo apt install libfuse2t64` on Ubuntu 24.04) or run it with `--appimage-extract-and-run`.

## Download
Grab the latest build for your system from the **[Releases](../../releases)** page. On Linux, the **AppImage** is the easiest option: download it, make it executable (`chmod +x RiffForge-*.AppImage`, or right-click → Properties → *Allow executing*), and double-click it. The builds are unsigned, so on macOS right-click the app and choose **Open** the first time. On Windows, click **More info → Run anyway** if SmartScreen warns you.

> **ASIO on Windows:** the Windows download includes ASIO for the lowest latency. Your audio interface has to support ASIO, and you need its maker's ASIO driver installed: Windows doesn't include one. Some interfaces need a separate ASIO driver even though they already work in Windows; the IK Multimedia iRig HD 2, for example, only shows up under ASIO once IK Multimedia's iRig ASIO driver is installed. No ASIO driver? Use **Windows Audio (Exclusive Mode)** instead. See [ASIO on Windows](#asio-on-windows).

### Updates
From version 1.4.0 on, RiffForge updates itself. When it starts, it checks GitHub for a newer release, and the button in the top corner of the welcome window shows the answer: **UP TO DATE**, or **UPDATE AVAILABLE** with the new version number. Click **UPDATE AVAILABLE** to see what's new and choose **Install Update**, **Later** or **Skip This Version**, so you can update before you start working. (If you open a song directly and the welcome window doesn't appear, a newer version is mentioned in a short message at the bottom of the window instead.) Installing downloads the right file for your system and checks it against the SHA-256 checksum GitHub lists. RiffForge then closes (asking you to save first), swaps in the new version and opens again.

Turn the launch check on or off on the **APP & HELP** card in SETTINGS, or in the update window itself. **CHECK NOW** checks at any time.

<img src="docs/screenshots/update.png" width="420" alt="Software Update window">


RiffForge has to be able to write to the folder it's installed in. On macOS, keep RiffForge.app in your Applications folder; when it runs from Downloads or a disk image, macOS gives it a read-only copy. If RiffForge can't replace itself, the update window says why and offers the download page instead. On Linux, updates work for the AppImage and the zip build, and use `curl` or `wget`.

## Features
- **Riff workflow:** each riff has its own layers, like RiffWorks: up to 99 of them, looping together. Add or delete layers, copy and paste them between riffs, a count-in of up to 4 bars, loop recording (take after take, each on its own layer), **take comping** (build one layer from the best parts of several takes), **punch-in** (re-record just a few beats), and notes per riff. See [Comping and punch-in](#comping-and-punch-in).
- **Undo and redo** for the whole song: recordings, layers, mix, drums, bass, tone, plugins, riffs and the song timeline, up to 100 steps back. See [Undo and redo](#undo-and-redo).
- **Re-amping:** every take keeps your dry guitar, so you can change its tone after recording: hear the take through a new amp, capture or plugin while it loops, then print it. See [Re-amping](#re-amping).
- **Foot switch:** record, play and switch riffs hands-free with a MIDI foot switch or controller (or a keyboard's sustain pedal). Page-turner pedals that act like a keyboard work too. See [Foot switch](#foot-switch).
- **Reference track** (2.4.5): **REF** (at the bottom right, above UNDO) loads a finished song to compare yours with. Click to switch between them (A/B): it plays from the same place, through MASTER, turned to your song's loudness (LUFS) unless you turn that off. Right-click for more. Saved with the song as a path; never in exports.
- **Song timeline:** drag riffs from the riff bank onto the timeline, reorder blocks, set repeats, and play from any block, or drag the playhead to any point.
- **Song versions** (2.4.5): the **VERSION** key (under REF; its tooltip and menu show which version you're on) keeps other arrangements of the same riffs in one song (a radio edit, a live version...). Make one from a copy or from nothing, switch, rename, delete; export plays the one you're on, the riffs are shared, and switching can be undone.
- **Your plugins:** hosts VST3 (and Audio Units on macOS, Legacy VST (VST2) plugins on Windows) after the built-in rack. Plugin settings are saved inside the project. Each Legacy VST plugin runs in its own helper program (`RiffForge-vsthost.exe`), so one that crashes doesn't take RiffForge with it. Plugins load and close one at a time, with a card that says how far it is ("Closing plugins, 4 of 23"), so a song with big plugins never looks frozen when you open another song or quit.
- **Amp Rack:** play through **NAM and NAM2 captures** (Neural Amp Modeler, A1 and A2) and **cab impulse responses**, your own or downloaded from [TONE3000](https://www.tone3000.com) inside RiffForge, or the 4 classic amp models (4x oversampled) and 3 classic cabs. Plus a gate (5 types, including a keyed **Metal** gate), compressor, up to **4 pedals** before the amp (**8**, anywhere in the chain, in **AMP FORGE**) (built-in boost, overdrive, distortion and fuzz, or NAM pedal captures), chorus (5 types: chorus, ensemble, stereo, vibrato, flanger), tempo-synced delay (digital, ping-pong, tape, doubler) and reverb (room, plate, hall, chamber, spring, Cloud), 11 factory presets, your own presets, A/B tone slots and **Undo** for every tone edit. **AMP FORGE** lets you arrange the chain yourself: drag blocks into any order, pedals after the amp, a second amp and cab. See [Amp Rack: NAM captures, IRs and TONE3000](#amp-rack-nam-captures-irs-and-tone3000) and [AMP FORGE](#amp-forge).
- **Virtual Drummer:** two real, sampled acoustic kits (**Black Pearl** and **Red Zeppelin**, from Glen MacArthur's AVL Drumkits) with five velocity layers per drum, plus the original synthesized **Classic** kit. Five bigger kits are free optional downloads: the **Muldjord Kit**, the **Salamander Drumkit**, the **DRS Kit**, and two metal kits, the **Black Freitag Kit** and the **Crocell Kit** (see [Downloadable drum kits](#downloadable-drum-kits)). Includes **over 250 drum patterns sorted by genre** (44 of them Metal) (Rock, Metal, Punk, Blues, Jazz, Country, Funk, Pop, Soul & R&B, Hip-Hop, Reggae, Latin, World and Dance), from real drummers' grooves and RiffForge's own, plus **your own MIDI drum patterns**, and an **AI Drummer** that listens to your riff and writes a part that follows it (see [AI Drummer](#ai-drummer)). Also a **ROOM** to play in (from a tight booth or a ringing garage to a studio live room, a club or an arena), an **INTENSITY** knob for how hard the drummer plays, a step editor with ghost notes and 1, 2 or 4-bar patterns (or the whole riff), swing, crash on beat one, a fill on the last bar, and a metronome. See [Drum patterns](#drum-patterns). Hits vary slightly the way a real drummer's do, and the closed hi-hat cuts off a ringing open one.
- **Virtual Bassist:** a bass player who listens to your riff and plays along. It hears the riff's notes and chords (single notes, power chords and open chords, clean or distorted) and writes a bass line in a style: **Follow the riff**, **Root eighths**, **Lock to the kick**, **Long notes** or **Groove**. It has its own lane under the drums, a note roll you can edit, and MIDI export. It plays a real sampled bass: Growlybass Lite is built in, and two bigger basses are free downloads, including a 5-string for drop-tuned metal (see [Virtual Bassist](#virtual-bassist)).
- **Low latency:** ASIO (built into the Windows download), WASAPI exclusive mode, CoreAudio and ALSA. Takes are automatically shifted to make up for driver, amp and plugin latency.
- **Export:** WAV (16 or 24-bit, or 32-bit float), FLAC, MP3, Opus, OGG Vorbis and AAC/M4A (AAC on Windows and macOS), for full songs or single riffs. WAV and FLAC keep the sample rate the song was recorded at. **Stems** are one full-length file per layer name, lined up with the song (see [Stems](#stems)), and can include the **dry** clean guitar for re-amping elsewhere. **Loudness** (2.4.5) normalises the mix to -14 LUFS (Spotify, YouTube, CloudForge), -16 (Apple Music), -11 (loud) or -23 (broadcast), or leaves it as mixed; peaks stay under -1 dB, stems stay as mixed, and the export tells you the mix's loudness. **Ending** (2.4.5): **Exact length** (the default) stops at the end of the last bar, so the file is exactly what's in the song and a riff loops cleanly; **Let it ring out** keeps rendering past the last bar until echoes and reverb have died away (2 seconds at most), then ends up to a second after the last sound with a short fade. Stems always run and end with the mix. Share to CloudForge ends the same way as the Ending you picked.
- **Share to CloudForge** (2.4.5): put a song or a riff on [CloudForge](https://thecloudforge.io) straight from MIX DOWN, optionally with the project so others can remix it (see [Share to CloudForge](#share-to-cloudforge)).
- **Crash recovery:** while a song has unsaved changes, RiffForge keeps a copy every minute and right after each take. If it doesn't close properly, it offers to bring the work back the next time it starts.
- **Sharing:** export a single riff file for a bandmate to add a part to, then import it back.
- **Coming from RiffWorks:** open your old RiffWorks songs (`.rws`) and they become RiffForge songs: riffs, layers, mix and song timeline, with the drums worked out for the Virtual Drummer. See [Coming from RiffWorks](#coming-from-riffworks).
- **Tap tempo window:** tap a pad with your mouse, trackpad or Space bar and RiffForge works out the BPM, ignoring a stray tap. Then use it or keep the current tempo.
- **Built-in updater:** checks for new versions at launch (you can turn this off), verifies the download, and installs it with one click.
- **Status lights** on the LAYERS, VIRTUAL DRUMMER, VIRTUAL BASSIST, AMP RACK, PLUGINS, TUNER, RIFF FX and MASTER FX tabs and the SETTINGS cog show at a glance which ones are in use.
- **Chromatic tuner**, analog-style VU meters, twenty-six themes (seventeen of them animated), glass and frosted panels, corner styles, a riff bank of 6 to 18 slots, and Stage scene glow, all drawn in code.
- **Mix like RiffWorks:** seven effects on every lane (each layer, the drums and the bass), the same seven on the whole riff (RIFF FX) and on the whole song (MASTER FX), and plugins of its own for every lane. Layer faders show their level in dB, and the pan knob reads PAN C, PAN L30 or PAN R30.
- **Wrong-speed warning:** RiffForge checks that your audio device really runs at the sample rate its driver reports, and warns you (with how to fix it) before anything gets recorded out of tune. It measures twice before it warns, so a device that was just plugged in and is still settling doesn't set it off. From 2.4.5 it restarts the device once by itself before warning (some drivers start at the wrong speed now and then), and the warning has a **Restart audio device** key to try again.

## Getting a build

### Easiest: let GitHub build it
Push this folder to a GitHub repository. The included workflow (`.github/workflows/build.yml`) builds and tests Windows, macOS and Linux versions when a release is published, or when you run it by hand from the **Actions** tab. Download them from the run's **Artifacts** section.

### Build it yourself
You need **CMake 3.22+** and a C++20 compiler:
- **Windows:** Visual Studio 2022 with the "Desktop development with C++" workload
- **macOS:** Xcode 15 or newer
- **Linux:** GCC 11+ or Clang 14+, plus:
  `sudo apt install libasound2-dev libfreetype-dev libfontconfig1-dev libx11-dev libxrandr-dev libxinerama-dev libxcursor-dev libxcomposite-dev libxext-dev libgl-dev`

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --parallel
```

The first configure downloads JUCE 8.0.9 automatically. If you already have JUCE locally, add `-DJUCE_DIR=/path/to/JUCE`.

The app ends up in `build/RiffForge_artefacts/Release/` as `RiffForge.exe`, `RiffForge.app`, or `RiffForge`.

On Windows you can also open the folder directly in Visual Studio (File → Open → Folder), since it understands CMake.

### ASIO on Windows
The RiffForge download for Windows includes ASIO. In **SETTINGS**, choose **ASIO** as the driver type, then your interface's ASIO driver. **Control Panel** opens the driver's own settings.

**ASIO needs your interface's ASIO driver.** Windows doesn't include one, so an interface only shows up under ASIO once its maker's driver is installed: download it from the maker's support page (Focusrite, Steinberg/Yamaha, PreSonus, Behringer, IK Multimedia for the iRig, Boss and so on). No ASIO driver for your interface? Choose **Windows Audio (Exclusive Mode)** or **Windows Audio (Low Latency Mode)**: they work with any interface and usually get close. Generic ASIO wrappers (ASIO4ALL, FlexASIO) sit on top of Windows' own audio and are rarely better than Exclusive Mode.

To build with ASIO yourself, download the ASIO SDK from [Steinberg's developer site](https://www.steinberg.net/developers/), unzip it, then:
```bash
cmake -S . -B build -DRIFFFORGE_ASIO_SDK="C:/path/to/asiosdk"
```
The official builds do the same: the Windows build downloads the SDK from Steinberg each time (see `.github/workflows/build.yml`). Without it, RiffForge builds without ASIO.

### macOS note
Builds you make yourself aren't code-signed. The first time, right-click the app and choose **Open**. For plugin scanning, JUCE handles both VST3 and AU.

## Using it

The window follows the classic RiffWorks layout: three hardware-style sections, plus an input/monitor strip along the bottom.

**SONG (top)**
- The transport buttons are back to start, stop, play/pause, and next block. While the song plays, the play button is a pause button: press it again (or Space) and the song carries on from where it paused. **STOP** goes back to the start.
- The file keys are NEW, RECENTS (your recent songs, see [Recent projects](#recent-projects)), OPEN, SAVE, SAVE AS... and MIX DOWN (export), each with its icon. The **?** key at the end of the row opens a menu with the user guide, the [RiffForge Discord](https://discord.gg/MGCbetZPn8) and **Send feedback...** (2.4.5).
- The **song timeline** shows your arrangement as a row of riff blocks on a time ruler:
  - **Drag a riff tile** from the riff bank onto the timeline to add it.
  - Drag blocks to reorder them.
  - **Right-click** a block to change its repeats, duplicate it or remove it.
  - **Double-click** a block to play from there.
  - **Click or drag along the time ruler**, or drag the red marker, to put the playhead exactly where you want it. While the song plays, it carries on from there when you let go; while it's stopped, the song's PLAY starts there.
- GAIN is the master volume, with twin VU meters and a limit lamp.

**RIFFS (middle)**
- The keys are IMPORT, CREATE, DELETE, EXPORT (share one riff as a file), DUPLICATE and **SORT** (2.4.5): sort the bank **By name** (naturally, so Riff 2 comes before Riff 10), **By song order** (the order riffs first play in the song, the rest after), or **Close gaps only**. The riffs fill the bank from the first slot with no gaps, keep their colours, and one Undo puts them back.
- The **riff bank** shows each riff as its own coloured rectangle, with a small icon of which layers are recorded.
  - Click a riff to work on it. Double-click an empty slot to create one.
  - **Drag a riff to another slot** to move it: onto a free slot it goes there, onto a taken one the riffs after it move along to the next free slot. Its colour goes with it, as in RiffWorks. **Move left** and **Move right** in its right-click menu do the same one slot at a time. Double-clicking a free slot creates the new riff in that slot.
  - Right-click a riff to rename, duplicate or delete it.
  - The SCROLL knob (or page arrows, if you chose them in LOOK) turns to the next page when the bank fills.

**RIFF RECORDER (main area)**
- Stop, loop-play and record buttons; the riff name; TEMPO / LENGTH / SIGNATURE readouts. Drag a readout, scroll it, or double-click to type. Tempos go to 0.01 BPM: type one like 117.25, or hold Shift while you drag or scroll to move in 0.1 steps.
- **RIFF GAIN** (2.4.5): the whole riff louder or softer (-24 to +6 dB), after its RIFF FX, drums and bass included, like RiffWorks' riff gain knob. RiffWorks imports bring their riff gain across.
- **Volume envelopes** (2.4.5): in the Riff Editor, press a layer's envelope key (the line through four points; it's lit in the layer's colour when the layer has an envelope, yellow while it's shown) (or right-click it and choose **Volume envelope**) to open a line over the take (choose it again, or *Hide envelope* on the lane's right-click menu, to close it). Click to add points, drag them, double-click to delete; right-click for Silence (a beat or bar), fades and Reset. It works before the layer's FX (tails ring on), on top of the fader, per riff, in playback, mixdown and stems.
- **Editing a layer** (2.4.5): right-click a layer and choose **Edit in the Riff Editor...** (on the main screen, layers aren't edited, so a stray click never changes a take; its **CLEAR** button still works). In the editor, drag across a layer's lane to select part of it (it snaps to 16ths of a beat; hold Shift for anywhere), or double-click to select a bar. Right-click the selection to **Cut**, **Copy**, **Paste**, **Silence** it, make it louder or softer (+6 to -12 dB), or **Fade in** / **Fade out**. Ctrl+X, Ctrl+C, Ctrl+V and Delete work too (Cmd on a Mac), and Esc lets go of the selection. To paste, click where the part should go (or right-click there: *Paste ... at bar n, beat n*); it can go into another layer, another riff, or an empty layer. Pastes crossfade into the take (equal power, 10 ms; 50 or 200 ms under *Crossfade when pasting*), and cuts and silences ramp at their edges so nothing clicks. Each edit is undoable, makes a new take and keeps the old one, and is done to the dry guitar too, so re-amping matches.
- **Riff Editor** (2.4.5; called the layer editor before 2.4.6): right-click a layer and choose **Edit in the Riff Editor...** for a bigger window to edit in. The riff bank runs down the left (click a riff to edit its layers, or use the arrows at the bottom), the song is a strip along the bottom with its own play keys (back a block, play/pause, next block), a play/stop key above the layers loops the riff you're editing, and every layer of the riff is stacked in the middle (scroll if there are many). Zoom with **-** / **+**, the slider or Ctrl+mouse wheel; Shift+wheel or the scroll bar moves along; **FIT RIFF** shows it all. The toolbar has Cut, Copy, Paste, Silence, Volume, Fade in/out, the paste crossfade, snap (16ths, 8ths, beats or off) and Undo; each lane has M, S, its **FX** and **PLUGINS** (they open their drawer under the lane, as on the main screen) and the envelope key for its volume envelope, and **RIFF FX** and **MASTER FX** are at the top. There's no save button: every edit goes into the song as you make it, and Ctrl+Z undoes it. Esc or X closes it.
- **Every riff has its own layers,** like RiffWorks. A layer you add or record in the chorus exists only in the chorus, and a riff can have up to 99. A new song or riff starts with no layers, just the drums and bass, like RiffWorks: press record and your first take makes a layer (or use **+ ADD LAYER** to name one first). **DUPLICATE** copies a riff with its layers and takes. Right-click a layer > **Copy to riff** puts it on the other riff's layer with the same name, or adds one. With more layers than fit, scroll the list (or use the SCROLL knob); **↑ ↓** arm the layer above or below and scroll to it.
  - Songs from before 2.4.0 had one set of layers for the whole song. When you open one, each riff keeps the layers it has recordings on (a riff with none keeps them all). Songs saved by 2.4.0 still open in older versions.
- **Every layer has an icon,** like RiffWorks: the instrument on it. It goes by the layer's name at first ("Bass", "Vox", "Acoustic L"...). Click it to pick another of the 17, for this layer or for every layer with that name in the song.
- **Every riff has its own tempo, length and time signature** (1 to 16 beats a bar, over 4, 8 or 16 since 2.4.5; the tempo always counts quarter notes), so a song can go from a 4/4 verse at 120 BPM into a 3/4 bridge at 150. The drums, metronome and count-in follow each riff. A new riff starts with the tempo, time signature, length and tone of the riff you had selected.
- **Recordings follow the tempo** (2.4.5): change a riff's tempo and its recorded layers are time-stretched to it a moment later, without changing pitch (with their clean guitar, for re-amping). Undo keeps them as they were. Each stretch starts from the original recording, which is saved with the song, and back at the recorded tempo the layer plays the original. Best within about 25% faster or slower. Uses [Signalsmith Stretch](https://github.com/Signalsmith-Audio/signalsmith-stretch) (MIT).
- **Every riff has its own mix and tone, too.** Each layer's volume, pan, mute and solo, the drum lane's volume, mute and solo, the Virtual Drummer's pattern and the **AMP RACK** tone all belong to the riff you're looking at. So a guitar can sit on the left in the verse and on the right in the chorus. **MIX TO ALL RIFFS** (beside the layers) gives every riff's layers the mix of this riff's layer with the same name, and **COPY TO ALL RIFFS** (on AMP RACK) copies this riff's tone to every riff, when you do want them the same. While a song plays, your guitar goes through the tone of the riff that's playing. The drum kit and the PLUGINS chain are the same for the whole song. Recorded takes don't stretch, so if you change the tempo or time signature of a riff that already has takes, RiffForge reminds you.
- **LEAD IN:** no count-in, or 1 to 4 bars of clicks before recording starts.
- **ARM:** which layer records next. Click an armed layer's **REC** key again (or press its number again) to disarm it, or pick **NONE**. To record two or three layers at the same time, give the others an input of their own: click a layer's icon and choose it there. That arms the layer as well, and from then on its **REC** key takes it in or out. Each goes through an AMP RACK of its own with the riff's tone, and one pass of the riff gives each a take. A layer without an input of its own has the one **INPUT** is set to, and an input records onto one layer: **REC** on another layer with the same input moves the arming there. **TAKES: LOOP** and a punch-in record one layer.
- **TAKES:** **SINGLE** records one pass of the riff. **LOOP** keeps the riff going and records pass after pass until you press stop. Take 1 goes on the armed layer, and each take after it gets a new layer ("Rhythm Take 2", "Rhythm Take 3"...) with the same volume and pan. With **MUTE** lit (next to TAKES), the extra layers are muted so they don't all play at once: solo one to hear it, and keep or delete whichever you like. With **MUTE** off, nothing is muted: you hear every take so far while you record the next, which is handy for stacking parts. You can flip **MUTE** any time, even mid-session: the takes recorded so far are muted or unmuted along with the ones to come (key **H**, or a foot switch).

  <img src="docs/screenshots/loop-mute.png" width="230" alt="TAKES set to LOOP, with MUTE next to it"> A pass you stop partway through is dropped, and **Undo** removes the whole session.
- **Punch-in:** drag across the tape above the layers to choose some beats (they turn red), then record: only those beats of the armed layer are replaced. Click the tape to clear it. See [Comping and punch-in](#comping-and-punch-in).
- METRONOME, and a yellow **riff notes** pad saved with each riff.
- **TAP TEMPO** opens a window: click or tap the pad (or press Space) in time with the beat, at least 4 times. It shows the tempo as you go and starts over if you pause for 2 seconds. Choose **USE** to apply it (to 0.1 BPM) or **KEEP CURRENT** to leave the tempo as it was. It sets the tempo of the riff you're on.

  <img src="docs/screenshots/tap-tempo.png" width="360" alt="Tap Tempo window">
- The tape across the top shows bars and beats with the playhead.
- Tabs:
  - **LAYERS:** the recorded layers, with mute, solo, volume and pan for this riff. The Virtual Drummer and the Virtual Bassist have lanes above them while they are on in this riff, marked with a spark where layers have **REC**; click it to open their tab. Switch them on in their own tabs (VIRTUAL DRUMMER, VIRTUAL BASSIST).
  - **VIRTUAL DRUMMER:** RiffForge's built-in drums. Pick a **KIT** (Black Pearl, Red Zeppelin, Classic, or a kit you've downloaded) for the whole song, then a **SESSION** (a groove, by genre), its **PART** and the step grid for each riff. **MORE KITS...** opens the Drum Kits window, where you download, use and delete the optional kits. To play your own drum plugin instead (Kontakt, EZdrummer, Superior Drummer, Addictive Drums...), see [Drum plugins](#drum-plugins). New songs start with Black Pearl; songs made before 1.8.0 keep the Classic kit until you change it.
  - **AMP RACK:** this riff's guitar tone: a classic amp or a NAM capture, a classic cab or an IR, and effects, with presets and A/B tone slots. **BROWSE TONE3000** and **MY TONES...** open the Tones window. The **RE-AMP** strip along the bottom changes the tone of takes you've already recorded (see [Re-amping](#re-amping)).
  - **PLUGINS:** your VST3/AU chain (Legacy VST too on Windows).
  - **TUNER:** chromatic, or a tuning (Standard, Drop D, half and whole step down, Drop C#/C/B, DADGAD, Open D/G/E, 7-string, bass and 5-string bass; 2.4.5) that shows which string you're playing and measures against it. **A4 =** 430 to 450 Hz, and **STROBE** for strobe bands instead of the needle (2.4.5).
  - **SETTINGS:** audio device, guitar input, latency compensation, app updates, the **Foot switch** (see [Foot switch](#foot-switch)), **Folders**, and a **Diagnostic log** for troubleshooting.
    - **Folders:** choose where **Projects** start (save, open, share a riff, import riffs and RiffWorks imports; the default is `Documents/RiffForge`) and where **Exports** start (audio, stems and MIDI; the default is the projects folder). **Crash recovery** is where the copy of unsaved work is kept (the default is RiffForge's own folder on this computer); keep it on an internal drive, because if it's on a USB or network drive that isn't connected when RiffForge closes unexpectedly, there's no copy to bring back. **RESET** goes back to the default. If a chosen folder can't be found (a drive that's unplugged, say), RiffForge uses the default until it's back. **Recordings** (2.4.5, a scratch disk) is off by default: choose a folder, on an external drive if you like, and every take is also written there as a 24-bit WAV while you record it, with its dry guitar beside it as "(dry)", so it's on disk the moment you play it even if something crashes mid-take. Loop takes go into one file, pass after pass. The take still goes into the song as always; **OFF** stops writing the files. If the folder can't be found when you record, the take is recorded into the song only and RiffForge says so.
    - **Send feedback** (2.4.5): **FEEDBACK...** here, or **Send feedback...** in the **?** menu, sends a bug report, idea or anything else to the RiffForge team on [CloudForge](https://thecloudforge.io). No account needed. It shows exactly what goes with it before you send: RiffForge's version, your operating system, your audio settings (driver, device, sample rate, buffer, latency offset and whether it's calibrated), and your processor and memory. You can add an email address for a reply and the end of your diagnostic log.
    - **Diagnostic log:** when it's on, RiffForge writes `RiffForge diagnostic log.txt` to your Desktop. The log contains your OS and hardware, the audio devices your computer lists, the device setup each time it changes, where any latency comes from (the driver, buffer, amp rack, each plugin and the extra offset, with likely causes flagged), your theme, panel and glow settings and window size, and when recording starts and stops. It contains no audio, songs or song names, and nothing is sent anywhere. Turning it on shows exactly what it collects first.
- Each tab has a status light, lit when that part is in use and grey when it isn't:
  - LAYERS: the riff has recordings (red while recording)
  - VIRTUAL DRUMMER: the built-in drums play in this riff
  - AMP RACK: any part of the rack is on
  - PLUGINS: at least one plugin is active (not bypassed)
  - TUNER: the input is on
  - SETTINGS: an audio device is open
- SCROLL, DELETE ALL and UNSOLO ALL are on the right, with undo, redo and HISTORY at the bottom.

**INPUT / MONITOR (bottom)**
- Input on/off and the input channel, with an input LED meter.
- The guitar button turns monitoring on and off. You hear your guitar through the amp, the **PLUGINS** tab and the armed layer's own FX and plugins. With more layers armed, you hear each of their inputs through its own AMP RACK and its own layer's FX and plugins (not the **PLUGINS** tab).
- CLICK sets metronome volume. GAIN sets input gain.
- LEVELS shows the output meter. Its style is up to you in **LOOK** under **LEVELS METER**: Classic (as before), Fine, Desk, Thin, Peak + RMS or Smooth, with how fast the level falls, how long the peak mark stays and how fast it falls after that; a preview plays a test riff while you choose. (Bloom in the Window keeps its own bars.) **LOAD** shows how hard the audio is working, green to red. If it stays near the top while you play, or your audio driver reports dropouts, RiffForge suggests what helps: a bigger buffer in SETTINGS, plugging in a laptop, or turning off amps and effects you aren't using. SETTINGS also shows how much memory the song's audio uses.

**Getting started**
1. **Settings:** pick your interface and a buffer of 64–256 samples, then turn **INPUT** on (use headphones).
2. Dial in a tone on **AMP RACK** (pick a classic amp, the example NAM capture, or get captures from TONE3000), or add plugin amps on **PLUGINS**. Click **Scan for plugins...** once first.
3. Pick a drum groove on **VIRTUAL DRUMMER** (open **SESSION** and choose a genre).
4. Choose a layer with **ARM** (or keys 1–9) and press the red record button. Set **TAKES** to **LOOP** to keep recording takes until you press stop.
5. Drag riffs onto the song timeline and press the song play button.
6. Use **MIX DOWN** to export. An **Exporting** window shows how far along it is and which file it's on (the mix, then each stem), with **Cancel**; a message with **Show** says when it's done.

**Keyboard:** Space = play/stop (pause/carry on while the song plays) · R = record · M = metronome · H = mute/hear loop takes · C = comp the armed layer · 1–9 = arm layer · ↑ ↓ = arm the layer above/below · ← → or Page Up/Down = previous/next riff · Delete = delete the armed layer · Esc = stop (in the Riff Editor, when stopped: close it) · in the Riff Editor, Ctrl/Cmd + X / C / V = cut / copy / paste the selected part, Delete = remove it · Ctrl/Cmd + S / Shift+S / O / N / E = save / save as / open / new / export · Ctrl/Cmd + Z / Shift+Z (or Y) = undo / redo

**If takes sound late or early:** RiffForge already corrects for the latency your driver reports. If takes still sound a bit off against the drums, adjust **Extra offset** in Settings (positive if late, negative if early). Or press **CALIBRATE...** (2.4.5): with a cable from an output to the guitar input (or the guitar cable held to a headphone), RiffForge plays clicks, measures how long they take to come back, and sets the offset for that audio device in every song.

### Undo and redo
The two arrows at the bottom right (or **Ctrl/Cmd+Z** and **Shift+Ctrl/Cmd+Z**) take back what you did, one step at a time, and do it again. They work while the riff or the song plays, but not while you record.
- **What's a step:** recording (a whole loop session is one), clearing, pasting, importing and comping takes; adding, deleting and renaming layers; volume, pan, mute and solo; drum patterns and settings, bass lines, and the tone; tempo, length and time signature; creating, deleting and importing riffs; the song timeline; the drum kit, room and bass; and adding, removing, moving and bypassing plugins, the drum plugin too. Turning one knob is one step.
- **HISTORY** lists every step by name. Click one to go straight to it, back or forward.
- Undo shows the riff the step was made in.
- A plugin you took out is loaded again with the settings it had. Changes inside a plugin's own window aren't steps.
- The metronome, LEAD IN, TAKES, latency, the master gain and the theme aren't steps either.
- The last 100 steps are kept until you open another song or quit. Saving keeps them.
- While you type in a text field, **Ctrl/Cmd+Z** undoes the typing.

### Stems
**MIX DOWN** > *Also export stems* writes one file per **layer name**, plus the drums (and the bass, when the Virtual Bassist plays). "Guitar 2" in the verse and "Guitar 2" in the bridge go into one Guitar 2 file, at their places in the song, repeats included. Every stem runs the whole song, with silence where that layer isn't playing, so they line up when you drop them into Logic, Cubase, Reaper or any other DAW. They all end where the mix does. Name a part the same in every riff and it's one stem.

*Dry stems too* adds each layer's clean guitar as you played it (before the amp and effects), at full volume in the centre, to re-amp in another program. Takes recorded before RiffForge 2.2, and RiffWorks imports, don't have a clean guitar.

*Drums as MIDI too* adds the drums as a MIDI file. You can also export it on its own: **VIRTUAL DRUMMER > SESSION > Export the song's drums as MIDI...**. It holds the whole arrangement, repeats included, as the Virtual Drummer plays it (swing, intensity, accents and ghost notes, fills, the crash where a new riff starts), with each riff's tempo and time signature and a marker at each riff. General MIDI notes work with BFD, Superior Drummer, EZdrummer, Addictive Drums and most others; or choose your drum plugin's notes (as set under **NOTES...**). For an imported RiffWorks song, that's its transcribed InstantDrummer performance, ready for your own drum sounds.

WAV and FLAC keep the sample rate the song was recorded at, and **WAV 32-bit float** keeps every sample exactly as it was mixed.

### Share to CloudForge
New in 2.4.5. **[CloudForge](https://thecloudforge.io)** is RiffForge's free, open-source website for songs and riffs made in RiffForge.

1. **Connect once.** Make an account at thecloudforge.io (free, 16+, two-factor sign-in required). In RiffForge, **MIX DOWN** > **Share to CloudForge...** > **CONNECT TO CLOUDFORGE...** opens the site's Connect page; check the code and press Connect. Your password never goes into the app: it gets its own key, kept in the system password store (Windows Credential Manager, macOS Keychain, Linux secret service when installed), renewed automatically and expired after 90 days unused. Up to 5 computers, listed by name in the site's **Settings > Connected apps**; **DISCONNECT** removes this one.
2. **Fill in the details.** The whole song, or just the selected riff (played once, up to 60 s, in CloudForge Riffs). Title and genre are required; tunings, guitars and a description are optional. Tick **This is a remix** and pick the original (search, paste its link or pick from favorites; filled in automatically for projects downloaded from CloudForge). **Explicit** adds a badge and says what it's about. **Allow remixing** (off by default) adds the RiffForge project (up to 25 MB) for anyone to download; without it, only the mix and a small details file go up (tempo, riffs, layers, effects, kit, bass, gear, credits), never takes or plugin settings.
3. **Share.** A **Check before you share** page shows your answers and what's uploaded (BACK keeps everything; closing the window keeps what you typed for next time). After you agree, RiffForge renders the mix at -14 LUFS as OGG (160 kbps) with its waveform and uploads it; the song's page opens when it's up. Nothing is public until every file has arrived, and Cancel works at any point.

Uploads are checked file by file (exact size, file type and a SHA-256 fingerprint). A file that fails is sent again up to 3 more times; a failed or cancelled share is removed from the site at once so it doesn't use your 500 MB; and every share from RiffForge is announced in the site's bell and by email (at most hourly, can be switched off). Edit, add lyrics (timed LRC lines follow along) or delete a song from its page.

### Re-amping
Every take you record keeps your **dry guitar**: the signal as it came in, before the AMP RACK and PLUGINS. So a take's tone isn't final; you can change it any time, like re-amping in a studio.

On **AMP RACK**, the **RE-AMP** strip along the bottom does it:
1. Pick a layer of this riff (or all of them).
2. Press **HEAR IT**. The riff loops, and that layer plays its dry guitar through the AMP RACK and PLUGINS live, instead of its take. Change amps, captures, IRs and effects while it plays.
3. Press **PRINT TONE** to make that the take's tone. **+ PLUGINS** decides whether the PLUGINS chain is included. The riff's end runs into its start, so reverb and delay tails loop round as they do when it plays. **Undo** brings back the take before.

The dry guitar is kept with the new take, so you can re-amp it again and again. It's saved in the song (as mono FLAC, so songs grow by about half again). Takes recorded before 2.2 don't have a dry guitar, so they can't be re-amped.

### FX: each lane, RIFF FX and MASTER FX
Add effects to what you've recorded, for mixing. There are **FX strips** in three places, and they all work the same way:
- **FX:** the **FX** key on each lane: every layer, and the Virtual Drummer's and Bassist's lanes. It opens a drawer under the lane with that lane's FX, on its sound before its volume and pan; the same key, or **CLOSE** in the drawer, closes it again (the effects stay on). In the flat themes the drawers take the theme's colours; OG keeps its wood and metal look.
- **RIFF FX:** the **RIFF FX** tab at the top switches it on in the riff you're on (it's off in a new riff). It then has a lane of its own after the layers, with **ON**, **M** (mute it for a moment) and its **FX** key. It works on the whole riff: its layers (after their own FX) and, with **DRUMS** and **BASS** in its drawer, its drums and bass. While it has anything on, every layer's FX key has a cyan lamp.
- **MASTER FX:** at the top, after **RIFF FX**. On every riff in the song, just before the master limiter, and on the Virtual Drummer and Virtual Bassist unless you untick them. While it has anything on, every FX key has an orange ring.

(In 2.4.4, RIFF FX was called LAYER FX and MASTER FX was called FX4ALL. Before that, MASTER FX was the SONG FX button.)

**Plugins per lane:** the **PLUGINS** key beside **FX** opens a drawer with that lane's own plugins (VST3, AU on a Mac, or Legacy VST on Windows), after its FX. RIFF FX has one too, after its FX, on the whole riff. **+ ADD PLUGIN** adds one, **OPEN EDITOR** shows its own window, and each can be switched off, moved up or down, or removed. They're saved with the song, settings included, and they follow the riff's tempo and time signature, so a tempo-synced delay stays in time (2.4.6). The **PLUGINS** tab is the chain for your guitar on every layer, and is recorded into your takes.

**Copy FX from lane to lane:** right-click a lane (or its **⋯** menu) and choose **Copy FX and plugins**, then **Paste FX and plugins here** on another lane: both, the FX only, or the plugins only. The recording, volume and pan stay as they are.

Each strip has seven effects in a fixed order, with everything RiffWorks' own effects had (2.4.5): **Filter** (low-, high- or band-pass; fixed, **envelope** auto-wah, or a 4, 6 or 8-step **sequence** in time with the riff) → **Drive** (soft, hard clip, fuzz, bit crush, or **3 bands** with their own level, compression and distortion, like TripWire) → **EQ** (low and high shelves and a mid at frequencies you set, a low cut and a high cut) → **Compressor** → **Modulation** (chorus, flanger, phaser, tremolo, vibrato, auto-pan, and low-, band- and high-pass sweeps, on a sine, triangle, square, saw or random shape, free or in time with the riff, triplets included) → **Delay** (free, or in time with the riff: 1/4, 1/8, dotted 1/8, 1/16, and 1/4, 1/8 or 1/16 triplets; ping-pong; or **4 taps**, like 4x4, each with its own level and time, two of them bouncing from side to side; damping) → **Reverb** (room, hall, plate, spring, shiny). Click an effect's name to switch it on; turning a knob on one that's off switches it on too. An FX button lights up when its strip has anything on, and its tooltip says what.

- Effects are live: nothing is written into your takes, so you can change them any time, and **Undo** takes back every change.
- None of them delays the sound, so layers stay in time.
- **Echoes and reverb ring on** (2.4.6): when the song moves to the next riff, the last riff's delay, reverb and other effects (built in or plugins) die away naturally under it, for up to a minute, and so do its last drum hits and bass note when the next riff has no drums or bass. At the end of the song they ring out for up to 20 seconds more; **STOP** stops everything at once. A mixdown ends the way MIX DOWN's **Ending** menu says: pick **Let it ring out in full** for long echoes.
- **Hear them while you play:** with the monitor on, your guitar goes through the armed layer's FX and plugins (and its volume and pan) after the amp and the **PLUGINS** tab, stopped, playing or recording (and through **RIFF FX** and **MASTER FX** while the riff plays). Takes are recorded without them, so nothing is applied twice and you can still change them afterwards. A plugin that delays its sound makes you hear yourself that much later. Disarm the layer to hear just the amp and the **PLUGINS** tab.
- **COPY TO ALL LAYERS** in a layer's FX gives them to every other layer in the riff. (**MIX TO ALL RIFFS** copies volume, pan, mute and solo, not FX.)
- **ALL OFF** switches a strip's effects off and keeps their settings. In RIFF FX it switches off each layer's own FX in the riff too. **ON** on a lane's FX switches its FX as a whole, the same way.
- **PRESETS** (2.4.5) in every FX strip: twelve built in (Slapback, Dotted-eighth echo, Dub echo, Big room, Ambient swell, Wide chorus, Jet flanger, Tremolo, Tight comp, Telephone, Lo-fi, Bright and present), plus your own, saved by name in RiffForge's settings for every song.
- **MIX DOWN** includes all of them. **Stems** include FX and RIFF FX, but not MASTER FX.
- They're saved with the song. Older versions of RiffForge ignore them.

### Bouncing layers
**Bounce layers** (2.4.5): right-click a layer, choose **Bounce layers to a new layer...**, tick the layers to mix, and they become one new **Bounce** layer as they sound now (volume, pan, volume envelope, FX and plugins; tails from the end come round into the start). The originals are muted (an option) and kept; RIFF FX, RIFF GAIN and MASTER FX still play on top. Undo takes it back.

### Importing audio and REX loops
Right-click a layer and choose **Import audio...**, or drop a file anywhere on RiffForge, to put audio into a layer of the riff you're on (a dropped file goes into the first empty layer, or a new one). **Undo** puts the layer back.
- **WAV, AIFF, FLAC, OGG and MP3** come in as they are, from bar 1, cut to the riff's length.
- **REX loops** (`.rx2`, `.rex` and ReCycle's `.rcy`) play at the riff's tempo, whatever tempo they were made at, and repeat to fill the riff. A REX loop is cut into slices (each drum hit or note), so at another tempo each slice just starts in its new place: nothing is stretched, and transients stay sharp. Slices muted in ReCycle stay silent.
- **Drums from audio** reads REX loops too, and uses the loop's own tempo, so there's nothing to guess.

REX loops are read with [VelociLoops](https://github.com/kunitoki/VelociLoops), an open, independent reader of the format (see [Licence](#license)).

### Comping and punch-in
**Take comping** builds one layer from the best parts of several takes: say bar 1 from your second try, bar 2 from your fourth.

1. **Record the takes.** Set **TAKES** to **LOOP** with **MUTE** lit, arm a layer, record, and play the riff four to six times without stopping. Stop. Take 1 stays on the layer; the others go on new muted layers next to it (*Rhythm Take 2*, *Take 3*...).
2. **Open COMP.** Click **COMP** in the message that appears, the **COMP** button on the layer, or arm the layer and press **C** (right-click the layer > **Comp takes...** works too). The takes appear stacked, each in its own colour, with the **COMP** row on top showing which take plays where.
3. **Listen to each take.** Click the play button next to a take to loop the riff with just that take, so you can hear which parts are best. Click the play button next to **COMP** (or press **Space**) to hear the comp again.
4. **Pick the best parts.** Click a bar (or beat, or 8th: **SNAP**) on the take you want there, or drag across several. You hear the comp on the layer straight away; **PLAY** (or **Space**) loops the riff.
   - Or use the keys: **← →** move the cursor, **Shift + ← →** stretch it, **↑ ↓** or **1–9** pick the take there, **Shift + 1–9** plays one take on its own, **S** changes the snap.
5. **Keep it.** **KEEP** (or **Enter**, or click outside) keeps the comp; **CANCEL** (or **Esc**) puts the layer back. **Undo** works afterwards too.

<img src="docs/screenshots/comp.png" width="640" alt="The COMP TAKES window">

<img src="docs/screenshots/comp-listen.png" width="640" alt="COMP TAKES playing Rhythm Take 2 on its own">

*Listening to Take 2 on its own: its play button is lit. COMP's play button goes back to the comp.*

Good to know:
- Where one take hands over to the next, RiffForge crossfades them over 10 ms, so there are no clicks. The dry guitars are joined the same way, so a comp can be re-amped.
- The comp remembers its pieces and the song keeps the takes they come from, so you can open **Comp takes...** again later and change it, even after deleting the extra take layers.

**Punch-in** re-records just part of a layer. Drag across the tape above the layers to mark the beats (they turn red), arm the layer and record. RiffForge plays the riff from the start (after your LEAD IN). You hear the layer's take until the red beats, then only yourself, then the take again. Only the red beats are replaced, with the same crossfades. The whole pass is kept, so **Comp takes...** can move or widen the punch afterwards. Click the tape to clear the punch-in. On an empty layer, recording takes the whole riff.

### Foot switch
Record and play hands-free. Under **SETTINGS → Foot switch**, **SET UP...** opens the foot switch window:
- **MIDI input:** the pedal or controller to listen to (all MIDI inputs at first).
- **LEARN:** press it next to an action, then press the pedal. The actions are record/stop, play/stop, stop, next riff, previous riff, arm the next layer, metronome, mute/hear loop takes, undo and redo (a take went wrong: undo, and record again). Pedals can send CCs, notes or program changes. **X** forgets a pedal.
- **Latching pedal:** for pedals that send "on" with one press and "off" with the next, so both count.
- Out of the box, a keyboard's **sustain pedal** (CC 64) records and its **soft pedal** (CC 67) plays and stops. The window shows the last message it heard, to help with setup.

Your pedals are remembered for every song. Pedals that act like a **computer keyboard** (page turners and the like) need no setup: Space plays and stops, R records, and the arrow keys or Page Up/Down switch riffs.

**MIDI learn (knobs and faders):** right-click **MASTER**, the metronome's **CLICK**, a layer's volume or pan fader, or the drum or bass lane's volume, and choose **MIDI learn**. Then turn a knob or move a fader on your controller: it now moves that control, end to end. It listens on the same MIDI input as the foot switch. One controller knob moves one control (learning it for another control moves it over), and **Forget its MIDI control** on the same menu lets it go. Layer faders are learned by layer number, so "layer 2 volume" follows layer 2 in every riff. What you learn is remembered for every song.

### Amp Rack: NAM captures, IRs and TONE3000
The **AMP RACK** tab plays your guitar through a **NAM capture** ([Neural Amp Modeler](https://www.neuralampmodeler.com)): a trained model of a real amp, pedal or full rig. Both kinds play: **NAM** (A1, the original) and **NAM2** (A2, newer and lighter on your computer). The cab can be a **cab impulse response** (IR, a .wav). You don't need plugins for a great tone.

<img src="docs/screenshots/tones.png" width="560" alt="Tones window">

- **In the amp's list**, pick a classic amp (Clean, Crunch, Lead, Hi-Gain) or any capture in your tones. With a capture, **GAIN** drives its input, **BASS / MID / TREBLE / PRESENCE** shape its output, and **MASTER** sets the level. Captures are evened out to the same loudness, so switching doesn't jump in volume.
- **In the cab's list**, pick a classic cab (4x12, 2x12, 1x12) or any IR in your tones. Turn the cab off for full-rig captures that already include one.
- **Bring your own:** choose **Add a .nam file...** or **Add a .wav IR...** in those lists, or **ADD FILES...** in the Tones window (**MY TONES...**). Files are copied into your tone library, so the originals can move.
- **Comes with:** the NAM2 example capture from NeuralAmpModelerCore, the 4 classic amps and the 3 classic cabs, so you can play straight away. **GET STARTER TONES** in the Tones window downloads a few of TONE3000's trending captures and cab IRs in one click.
- Each riff keeps its own amp and cab. A song remembers which capture and IR each riff uses, by name. If you open it on a computer that doesn't have them, the classic amp or cab plays instead and RiffForge tells you which ones are missing.
- Captures trained at 48 kHz (almost all of them) are resampled when your interface runs at another rate, so they sound the same at 44.1 or 96 kHz. The few milliseconds this adds are taken off your takes along with the rest of the latency.
- Your tones are kept in a `Tones` folder next to RiffForge's settings (**OPEN FOLDER** shows it).

<a href="https://www.tone3000.com"><img src="Resources/TONE3000/tone3000_logo.png" height="28" alt="TONE3000"></a>

**TONE3000.** [TONE3000](https://www.tone3000.com) is a free community library of NAM captures and IRs, made by players and creators, so you can find the tone of almost any amp, pedal or cab without buying the gear. **BROWSE TONE3000** opens the Tones window, where you can:
1. Sign in with your (free) TONE3000 account. Your browser opens TONE3000; approve RiffForge there and you come straight back. If your browser doesn't send you back, use **Sign in with a code** instead.
2. Browse **Trending** and **Latest**, and see your own **favorites**, **downloads** and **uploads**. Browsing by genre (Rock, Metal, Punk, Blues, Jazz, Country, Clean, Pop...) is coming once TONE3000 switches it on for RiffForge.
3. **Search** TONE3000: type in the search box at the top and press Enter (amps, pedals and cabs, best match first).
4. Pick a tone, then download it into your library and use it in one go: **GET AND USE AS AMP**, **GET AND USE AS CAB** or **GET AND ADD AS PEDAL** (RiffForge picks the NAM2 standard size when there is one). **GET ONLY** just downloads it, and double-clicking a tone does the first. **MORE ON TONE3000...** opens TONE3000's full catalogue in your browser; pick a tone there and it's sent back to RiffForge.

**The Tones window.** Tones are listed on the left, and the one you pick is shown on the right: its picture, its creator (a link to their page), what it is, its licence, and **Used in this song** (which riffs play it, and where). **LIST** and **GRID** switch between rows and bigger picture cards; RiffForge remembers which you like. A **PLAYING** tag marks the tones the current riff uses.
- **MY TONES:** **All my tones**, **Amps**, **Pedals**, **Cabs (IR)** and **In this riff**, each with a count. The search box filters them as you type. The arrow keys move through the list and Enter uses the picked tone.
- For your own tones the buttons are **USE AS AMP** (or **USE AS CAB**, or **ADD AS PEDAL**), **SHOW FILE** and **REMOVE...**, which tells you first if any riffs still use the tone.

Every downloaded tone keeps its creator's name, its licence and a link to its TONE3000 page, shown in the Tones window. Tones are only downloaded when you ask, and they're the creators' work under their own licences, not part of RiffForge. RiffForge only ever holds TONE3000's public app key; your sign-in stays between you and TONE3000, and **Sign out** forgets it.

### Pedals
Each riff's **AMP RACK** can have up to **four pedals** between COMP and the AMP, in the order you put them, like a pedalboard into your amp.
- **+ PEDAL** on the pedalboard adds one (AMP FORGE takes up to eight, and can put them after the amp). In its list, pick a built-in **Boost** (clean, up to +20 dB, to push the amp), **Overdrive** (a mid-hump overdrive in the style of the classic green pedals), **Distortion** or **Fuzz**, or any **NAM capture** in your tones: pedal captures (TONE3000 says which captures are pedals) are listed first.
- Each pedal has **DRIVE** (how hard it's hit, or the level into a capture), **TONE** and **LEVEL**, and a footswitch. **◀ ▶** on top move it earlier or later in the chain, and **×** takes it out.
- **Pedals from TONE3000:** the Tones window has a **Pedals** tab under TONE3000 (the most downloaded pedal captures) and one under MY TONES for the ones you have; **ADD AS PEDAL** puts one at the end of the chain, just before the amp. **Browse TONE3000 pedals...** in a pedal's list opens it.
- Pedals are part of the riff's tone, so presets, **COPY TO ALL RIFFS**, re-amping and **PRINT TONE** include them. The factory presets **Pushed Crunch** (an overdrive pushing a crunchy amp) and **Fuzz Lead** (a boost into a fuzz into a clean amp) show them off.
- A capture plays in one place at a time: a pedal that uses the amp's own capture is skipped. Capture pedals are resampled at rates other than 48 kHz like capture amps, and the delay that adds is taken off your takes too.

### AMP FORGE
**AMP RACK** shows every block at once, in a fixed order: gate, compressor, pedals, amp, cab, chorus, delay, reverb. For more control, click **AMP FORGE** (top right of the tab) and build the chain yourself. Both views edit the same tone, so a preset or a riff's tone made in one shows up in the other.
- The riff's chain runs left to right between an **IN** and an **OUT** meter, each block drawn as what it is: a stompbox, an amp, a cab or a rack unit. **Click** a block to show its knobs underneath.
- **Drag** a block left or right to move it: a pedal after the amp (an effects loop), the compressor after the drive, delay before chorus. **Drag it down** (or click **×**) to take it out, and its power button switches it on and off.
- **+** adds a block, from the built-in gear and your own (your TONE3000 downloads and the captures and IRs you added): a pedal (up to **eight**), the gate, compressor, amp, cab, chorus, delay or reverb if you took one out, or a **second amp** and **second cab** (two amps in a row, or two cabs for a bigger sound). Right-click a block to add one before or after it.
- Chorus, delay and reverb make your guitar stereo, so they stay at the end of the chain (in any order among themselves). A dotted **STEREO** line shows where that starts.
- Each riff keeps its own chain, and songs switch between them as they play, like any tone. Recording latency follows the chain: a second amp adds its own small delay, which is taken off your takes too.
- **Swap for** (right-click a pedal, amp or cab) puts another one in its place, keeping its spot in the chain, its switch and its knobs.
- **Duplicate** (right-click a block, or Ctrl/Cmd+D) copies a pedal with its settings right after it, or the amp or cab as the second amp or cab.
- **Keys**, once you've clicked a block: **Left / Right** move it, **Space** switches it on or off, **Delete** takes it out.
- **Undo** every edit, here and in AMP RACK: the **UNDO** and **REDO** buttons are the song's own (see [Undo and redo](#undo-and-redo)), next to the tone. Turning one knob is one step, and moving, adding or taking out a block shows what it did with an Undo button.
- Two factory presets show it off: **Loop Boost** (an overdrive into the amp, and a clean boost in its effects loop for solos) and **Amp Stack** (a clean amp turned up into a lead amp, with the reverb feeding the delay).
- **AMP RACK** shows the standard order only. When a riff's chain has a second amp or cab, more than four pedals, or its own order, AMP RACK says what it is (a second amp, say, or "Boost after Amp"), with **OPEN AMP FORGE** and **BACK TO THE STANDARD ORDER** (which takes the extras out, with Undo).

![AMP FORGE: a boost and an overdrive into the amp, a fuzz after it, two cabs, then delay and reverb](docs/screenshots/amp-forge.png)

### The AMP RACK view: your rig
AMP RACK draws the tone as a guitar rig, in the order your guitar goes through it:
- **PEDALBOARD:** the gate, the compressor and your pedals as stompboxes. Click a **footswitch** to switch one on or off (its LED shows which), pick a pedal's type or capture from the menu on it, and use **◀ ▶ ×** on top to move it or take it out. **+ PEDAL** adds one (up to four).
- **AMP & CAB:** the amp head, with its model or capture and six knobs (click the lamp to switch it), and the cab beside it.
- **EFFECTS RACK:** chorus, delay and reverb as rack units, each with its type, knobs and an LED to switch it.

The bar along the top holds the preset (**SAVE**, **PREVIOUS**), **A** and **B** (**STORE** puts the tone in one), **COPY TO ALL**, **UNDO** / **REDO**, **TONE3000**, **MY TONES** and the AMP RACK | AMP FORGE switch. A switched-off block is dimmed.

### Amp Rack effects
The gate, chorus, delay and reverb on **AMP RACK** each have a **TYPE** list. The first is the one RiffForge always had, so older songs sound the same.

| Effect | Types |
|---|---|
| Gate | **Classic**; **Soft** (fades out gently); **Tight** (snaps shut between notes, for fast metal riffs); **Tone** (the highs fade before the lows, like a real amp dying away); **Metal** (a keyed gate for tight high-gain metal: it listens to your clean guitar before the distortion, snaps shut between chugs, and cleans up the amp's hiss after it too) |
| Chorus | **Classic**; **Ensemble** (several voices: rich and wide); **Stereo** (lush and smooth); **Vibrato** (the pitch wobbles, Uni-Vibe style); **Flanger** (the jet-plane swoosh) |
| Delay | **Digital**; **Ping-Pong** (echoes bounce left and right); **Tape** (warm, wobbly repeats that wear away); **Doubler** (two slightly detuned echoes, left and right) |
| Reverb | **Room**; **Plate** (bright studio plate); **Hall** (made for guitar); **Chamber** (warm echo chamber); **Spring** (the amp spring, for surf and clean tones); **Cloud** (huge, shimmering ambience for swells and pads) |

The knobs keep their jobs whichever type you pick (the delay's TIME and SYNC set the echo time, a reverb's SIZE sets how long it rings). Each riff keeps its own types. Most of the new types are [Airwindows](https://www.airwindows.com) effects by Chris Johnson, and Cloud is the [Cloud Seed](https://github.com/GhostNoteAudio/CloudSeedCore) reverb by Ghost Note Audio. Both are open source, built into RiffForge; nothing to install. The factory presets use some of them: Clean Sparkle (Ensemble, Plate), Blues Crunch (Spring), Modern Metal (Tight gate), Soaring Lead (Tape, Hall) and Ambient Swells (Stereo chorus, Ping-Pong, Cloud).

### Drum patterns
Open **SESSION** on **VIRTUAL DRUMMER** and pick a genre: **Rock, Metal, Punk, Blues, Jazz, Country, Funk, Pop, Soul & R&B, Hip-Hop, Reggae, Latin, World** or **Dance**. Each genre lists the patterns that fit the riff's time signature, with the tempo they were played at.

**Sessions and parts**, in the spirit of RiffWorks' InstantDrummer: each pattern is a **SESSION**, a drummer playing a style, and **PART** picks which part of the song they play, all made from the session's groove so they go together:
- **Intro:** sparse, the time on quarter notes and the kick on 1, with a pickup into the next riff
- **Verse:** the groove as it is (where every session starts)
- **Chorus:** bigger, the time moves to the ride, with a crash on 1 and the backbeat accented
- **Bridge:** half time, the backbeat on 3
- **Breakdown:** heavy half time, the groove's kick under the snare on 3 and crashes on every beat
- **Fill:** one bar, the groove then snare and toms into the next riff
- **Ending:** one last hit

**VARIATION** (next to INTENSITY) makes each pass of the riff a little different, like a real drummer: an extra kick, ghost notes by the backbeat, an open hat at the end of a bar, now and then a little fill into the next pass. The first pass always plays as written, and each pass varies the same way every time, so playback, exports, stems and MIDI all match. **FEEL** (16th swing or 8th shuffle) is under the crash and fill switches; it shapes **SWING**, so picking one turns SWING up if it's off.

- **Real drummers' grooves.** About 180 come from the [Groove MIDI Dataset](https://magenta.tensorflow.org/datasets/groove) by Google Magenta: professional drummers playing along to a click on an electronic kit. RiffForge turned each performance into a loop of its main groove (1, 2 or 4 bars), leaving out the fills, and kept the feel: accents, quiet ghost notes, and swing or shuffle where they played it.
- **RiffForge's own** patterns fill in the rest, including all 44 Metal ones, the D-beat, train beats, waltzes and the styles from earlier versions. Metal covers heavy metal and NWOBHM gallops (and reverse gallops), power metal and speed-metal double kick, thrash beats and skanks, doom and sludge (a crawl, a shuffle and a doom waltz), death and black metal blasts (blast, hammer, bomb and black-metal blasts, one with a tom fill), groove metal, nu metal, metalcore, breakdowns (chug and tom), djent (including a 3-over-4 kick pattern), tribal toms, a metal waltz in 3/4 and prog metal in 5/4 and 7/4. And grooves on the **ride**: Ride, Ride & Double Kick, Ride Bell Gallop, Thrash Ride (a skank on the ride), Half-Time Ride, 16th Ride Drive, Groove Metal Ride, Ride Blast, Ride Shuffle, Offbeat Ride Bell, Mosh Ride, and Ride, Double Kick & Fill.
- **Import your own:** **IMPORT MIDI...** (or **Import MIDI patterns...** in the SESSION list) reads `.mid` files with General MIDI drum notes, the kind drum plugins, DAWs and MIDI groove packs export. RiffForge finds the main groove (leaving out a silent lead-in and the fills), works out the swing, and asks which genre to put it in. Your patterns are in **My Patterns** as well as their genre. Notes that aren't drums the Virtual Drummer plays (cowbell, tambourine...) are skipped, and it says how many.
- **Get more grooves...** (in the SESSION list) opens a window of free **groove packs** to download, each with what's in it, its licence and who made it. Downloaded packs get a menu of their own under SESSION, their patterns by genre. The first two come from the Groove MIDI Dataset: **GMD Fills** (222 one-bar fills by real drummers) and **GMD Phrases** (135 four-bar phrases: three bars of groove, then the drummer's own fill). New packs can arrive without an update: the list comes from RiffForge's GitHub, and each download is checked before it's installed. Packs are kept in a `Packs` folder next to My Patterns.
- **Save this pattern to My Patterns...** keeps the riff's drum part (after your edits) for use in any song, and **Export this pattern as MIDI...** writes it as a General MIDI drum file for other apps.
- **INTENSITY** sets how hard the drummer plays the riff, without changing the pattern. In the middle it plays as written. Turn it down and the drummer plays softer and simpler: no ghost notes, 8ths instead of 16ths on the hats, closed instead of open hats, and eventually no toms. Turn it up and they play harder and busier: accents on the beat, quarter-note hats filled in to 8ths, and a crash on every bar. Each riff has its own, so a verse can sit back and the chorus can push.
- **ROOM** (above the step grid) is the room the drums are played in, for the whole song: **Dry**, **Drum Booth**, **Bedroom**, **Studio Live Room**, **Garage**, **Basement**, **Club**, **Concert Hall** or **Arena**. Drums sound as much like the room as the kit: a garage rings and flutters off the concrete, a booth is tight and close, a hall blooms. The slider sets how much of the room you hear. New songs start in the studio live room; songs made before 1.9.5 stay dry until you pick one. The rooms are made by RiffForge (no downloads), and they're in exported songs and the drum stem. A drum plugin keeps its own rooms instead.
- **Editing:** click a step for a hit, again for an accent, and again to clear it. Right-click (or Option/Alt-click) for a ghost note. Right-click a snare hit to play it as a **sidestick** or a **rimshot** (2.4.6). A sidestick shows as an X and goes out to MIDI on note 37; a rimshot (the rim and the head struck together, for a loud crack) shows as a slash and goes out on note 40. If a kit has no rimshot recordings, RiffForge makes one from its snare with the crack of the rim on top. Drag along a row to paint. **1 BAR / 2 BARS / 4 BARS** sets how long the pattern is before it repeats; **RESET PATTERN** puts it back as it came.
- **WHOLE RIFF** makes the part as long as the riff (up to 64 bars), so it can change anywhere: a fill in bar 8, a different groove for the last 4 bars. The step editor shows 4 bars at a time; the arrows above the drum names turn the page, and it follows the playhead while it plays. If you make the riff longer, the extra bars repeat the part's last 4; shorter cuts it. Picking a pattern goes back to a looping one.

A riff keeps its own copy of its pattern, so songs sound the same on a computer that doesn't have your imported patterns.

### AI Drummer
Record a riff, open **VIRTUAL DRUMMER** and press **AI DRUMMER...**. The drummer listens to what you played and writes a drum part that follows it: kicks with your riff's accents, a backbeat, hats or ride keeping time. It's a normal pattern afterwards, so you can edit it, save it to My Patterns or export it as MIDI.

- **LISTEN TO** picks which layer it follows (or all of them together).
- **VARIATION** goes from **STEADY** (a solid groove that sits on the riff) to **ADVENTUROUS** (busier, more surprising ideas).
- **WRITE DRUMS** writes a part; press it again (**TRY ANOTHER**) for a different idea. **Undo** brings back the one before.

It runs on your computer, with no account and nothing sent anywhere. The first time, it downloads its model (16 MB) from Google Magenta; RiffForge checks the files before installing them. How it works: RiffForge finds where your notes start (in a busy riff, the accented ones), and Magenta's **Drumify** model (GrooVAE "tap2drum", trained on the same Groove MIDI Dataset as the drum patterns) turns that rhythm into a groove. It writes several takes and keeps the one that fits your riff best. If the model leaves a bar without a backbeat or a kick (it can on very syncopated riffs), RiffForge adds them. It works with any time signature, but the model learned on 4/4, so that's where it shines. Parts are up to 4 bars; a longer riff gets a part for its first 4 bars, looped.

### Virtual Bassist
Record a riff, open **VIRTUAL BASSIST** and press **WRITE BASS LINE**. The bassist listens to what you played and writes a bass line that follows it. Press it again (**TRY ANOTHER**) for another idea, and **Undo** brings back the one before. Each riff has its own bass line, and its own **Bass** lane under the drums in **LAYERS** (with mute, solo and volume) while the bassist is on in that riff.

<img src="docs/screenshots/bassist.png" width="720" alt="Virtual Bassist">

| Style | What the bassist plays |
|---|---|
| **Follow the riff** | Your riff's notes an octave down, on its rhythm: the classic rock and metal bass |
| **Root eighths** | Driving 8th notes on each chord's root: punk, hard rock, pop-punk |
| **Lock to the kick** | The root with every kick drum of the riff's drum part, so bass and drums hit as one |
| **Long notes** | One held note per chord: ballads, slow and spacious parts |
| **Groove** | Roots with octaves, fifths and passing notes into the next chord: funk, disco, blues |

- **LISTEN TO** picks which layer it follows, or all of them together. "All layers" leaves out a layer whose name has "bass" in it, so a bass you recorded yourself doesn't confuse it.
- **OCTAVE** moves the line down (to a 5-string's low B) or up. **VARIATION** goes from plain to busier: more octave jumps and passing notes.
- **The roll** shows the line: click to add a note or remove one, and right-click a note to change its length. **EXPORT MIDI...** saves the line for your DAW.
- **How it hears:** it finds where your notes start (the AI Drummer's onset detection). For each note, it measures the lowest pitch by summing its harmonics, then checks for a root sounding under it (a power chord's root under its fifth, a chord's root under its third). Notes it isn't sure about, often a slide or the last chord still ringing, take the pitch of the clear note they lead to. On RiffForge's test riffs it hears every single note exactly, and 94 to 100% of chord roots, with or without distortion.
- **The sound:** **Growlybass Lite** is built in: Karoryfer Samples' Growlybass, a Squier Jazz bass played with fingers, with every note in four velocity layers and the string noise when a note is let go (8.7 MB). Two free downloads under **MORE BASSES**: the whole **Growlybass** (about 165 MB, longer sustains and four round robins), and **Black And Blue Basses** (about 1 GB), whose 5-string has a low B for drop-tuned metal. All three are [CC0](https://creativecommons.org/publicdomain/zero/1.0/): free for anything, no credit needed.
- Everything runs on your computer. Songs from before 2.0 open without a bass part.

### Downloadable drum kits
The Virtual Drummer can download five larger multi-sampled acoustic kits. They're free, and nothing extra is bundled with RiffForge. The first three come straight from their authors' GitHub repositories (pinned to a tested version). The two metal kits weren't in a format RiffForge plays, so RiffForge converted them (see below) and keeps the result on this repository's [drum-kits](https://github.com/WebDevHero2010/RiffForge/releases/tag/drum-kits) pre-release; RiffForge checks each download's SHA-256 before installing it.

| Kit | What it is | Download | By | Licence |
|---|---|---|---|---|
| **Muldjord Kit** | Tama Superstar rock and metal kit, 16 microphones mixed to stereo | about 346 MB | Lars Muldjord and the [DrumGizmo](https://drumgizmo.org) team; SFZ mapping by kinwie ([source](https://github.com/sfzinstruments/DrumGizmo.MuldjordKit)) | [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/) |
| **Salamander Drumkit** | Natural-sounding kit with Paiste and Stagg cymbals and random hit variations | about 270 MB | Alexander Holm; SFZ mapping by kinwie ([source](https://github.com/studiorack/salamander-drumkit)) | [CC BY-SA 3.0](https://creativecommons.org/licenses/by-sa/3.0/) |
| **DRS Kit** | Handcrafted DRSDrums studio kit with Paiste cymbals, 13 microphones mixed to stereo | about 755 MB | Lars Muldjord, Bent Bisballe Nyeng and the [DrumGizmo](https://drumgizmo.org) team, with Jes Eiler of DRSDrums; SFZ mapping by kinwie ([source](https://github.com/sfzinstruments/DrumGizmo.DRSKit)) | [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/) |
| **Black Freitag Kit** | Pre-mixed rock and metal kit: Pearl Forum drums, Zildjian cymbals and a china, 10 to 32 velocity layers | about 52 MB | [The Maledict](https://themaledict.bandcamp.com) (performed by Karl Freitag, engineered by Joel Taylor at Three Phase Studios, mixed by Ian McLean) ([source](https://musical-artifacts.com/artifacts/7379)); SFZ version by RiffForge | [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/) |
| **Crocell Kit** | Danish metal band Crocell's kit from their album *Relics*: double kick, two chinas, splashes; 15 microphones mixed to stereo | about 89 MB | Lars Muldjord and the [DrumGizmo](https://drumgizmo.org) team; kit by Crocell, microphones by JBOSound ([source](https://www.drumgizmo.org/wiki/doku.php?id=kits:crocellkit)); stereo mix by RiffForge | [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/) |

<img src="docs/screenshots/drum-kits.png" width="480" alt="Drum Kits window">

- Open **VIRTUAL DRUMMER > MORE KITS...** (or choose **Get more kits...** in the KIT list). Click **DOWNLOAD** next to a kit. You can keep working while it downloads, and **CANCEL** stops it.
- Installed kits appear in the KIT list. **DELETE** removes a kit's files to free the space; you can download it again any time.
- Kits are stored in a `Kits` folder next to RiffForge's settings (**OPEN FOLDER** shows it): `%APPDATA%\RiffForge\Kits` on Windows, `~/Library/Application Support/RiffForge/Kits` on macOS, and `~/RiffForge/Kits` on Linux.
- A song remembers its kit. If you open it on a computer that doesn't have that kit, it plays Black Pearl and tells you which kit to download.
- These kits are played by [sfizz](https://sfz.tools/sfizz/), which streams the samples from disk, so they don't use much memory.
- **The two metal kits, converted:** the Black Freitag Kit was a SoundFont (.sf2); [Tools/kits/sf2_to_sfz.py](Tools/kits/sf2_to_sfz.py) turned it into SFZ with the same samples, mapping, tuning, panning and hi-hat choke. The Crocell Kit is a 5.5 GB, 15-microphone DrumGizmo kit; [Tools/kits/drumgizmo_to_sfz.py](Tools/kits/drumgizmo_to_sfz.py) mixed every hit down to stereo (drummer's perspective, bleed from other drums turned down, the snare-bottom microphone's polarity flipped), balanced like the Black Freitag Kit's own mix, with neighbouring hits picked at random so repeated hits don't sound identical. Neither kit's sounds were otherwise edited. Each download includes the original README and licence and a note of these changes.

### Drums from audio
**VIRTUAL DRUMMER > SESSION > Drums from audio...** turns a recording of drums into this riff's drum part: a drum loop (a REX loop too: `.rx2`, `.rex` or `.rcy`, at its own tempo), a drum track, or a groove you recorded in RiffWorks with InstantDrummer (export the riff, or Mix To Riff, to get it as a WAV). RiffForge works out its tempo (check it: half or double is a common mix-up) and where bar 1 starts, then transcribes the kick, snare, toms, hats, ride and crashes onto the 16th grid. With at least as many bars as the riff, you get the riff as it was played; with fewer, its main groove loops. Because the part is on the grid, it plays at any tempo, and **Save this pattern to My Patterns...** keeps it for other songs. Drums on their own work best: anything else in the recording is heard as drums too. WAV, AIFF, FLAC, OGG and MP3 all work.

### Drum plugins
The Virtual Drummer can play an instrument plugin over MIDI instead of its own kits, so you can use Kontakt (with libraries like Get Good Drums), EZdrummer, Superior Drummer, Addictive Drums, or any other drum plugin.

1. Scan for plugins once (**PLUGINS > Scan for plugins...**; on a Mac, include AudioUnit). Scanning runs in a separate helper process, so a plugin that crashes while it's being checked only gets marked as failed and the scan carries on.
2. In **VIRTUAL DRUMMER**, open the **KIT** list and choose **Drum plugin (Kontakt, EZdrummer...)**, then pick the plugin. Its window opens: load your kit there (in Kontakt, load the library).
3. **OPEN** shows the plugin's window again. **TEST SOUND** plays a kick, snare and hi-hat through it straight away, and the drum machine's display counts the notes RiffForge has sent. **NOTES...** sets the MIDI note each drum sends, and the MIDI channel (1 by default; it has to match the plugin's, and Kontakt's "omni" hears every channel). RiffForge sends General MIDI drum notes by default (kick 36, snare 38, closed hi-hat 42, open hi-hat 46, ride 51, crashes 49 and 57, toms 48, 45 and 41). In libraries with their own mapping, choose the library's General MIDI map, or type its notes in.

The plugin and its settings are saved with the song, and exports include it. If a song's drum plugin isn't installed on the computer you open it on, Black Pearl plays instead.

## Coming from RiffWorks
RiffWorks (by Sonoma Wire Works) stopped being sold in 2022. RiffForge opens RiffWorks songs, so your old riffs aren't stuck in software that's no longer supported.

**How to import a song:**
1. Find your RiffWorks song. It's a `.rws` file, wherever RiffWorks saved your songs.
2. In RiffForge's start window, click **IMPORT FROM RIFFWORKS...**, choose **A song or riff...** and pick the `.rws` file. **OPEN** works too, and so does dragging the file onto the RiffForge window.
3. Wait a moment while RiffForge reads the takes. A song with a bounce takes a few seconds more while its drums are worked out.
4. A summary shows what came across and anything that works a little differently. Click **Save now** to keep it as a RiffForge song (your RiffWorks file isn't changed), **Save later** to look around first, or **Cancel import** to let it go.
5. Press play. Check each riff's **RIFF NOTES** to see where its drums came from, and the **VIRTUAL DRUMMER** tab to change them.

A progress window shows what it's doing while it works (a few seconds for a song with a bounce), and **Cancel** stops it.

**Lots of songs?** In the start window, click **IMPORT FROM RIFFWORKS...** and choose **A folder of songs...**, or drop the folder onto the RiffForge window. Every `.rws` in it (and in its subfolders) is saved as a RiffForge song in RiffForge's projects folder, under *From RiffWorks*, with one summary at the end and one import log for them all.

**AI parts for every riff.** Under the summary, tick **AI Drummer: write drums for every riff** and/or **Virtual Bassist: write a bass line for every riff**, and RiffForge listens to each riff and writes them in the background (one Undo puts them all back). Riffs whose real InstantDrummer drums came from the song's export keep them, and riffs with a bass layer of their own get no bass line. Your choice is remembered, so the next imports do the same. (The AI Drummer needs its one-time download first: **VIRTUAL DRUMMER > AI DRUMMER...**.)

**Moving a whole archive to a DAW?** Import the songs, then **MIX DOWN** with stems: layers with the same name across the riffs become one full-length file each, lined up with the song (see [Stems](#stems)).

**Riffs on their own.** RiffWorks could also export a single riff (`.rwr`). OPEN one to get a song with just that riff, or use **IMPORT** in the riff bank to add it to the song you have open (that works for `.rws` songs too, if you only want some of their riffs).

**A pile of riffs?** Pick several `.rwr` files at once in **A song or riff...** (or drop them, or a folder of them, onto the window) and RiffForge asks how they should come in:
- **One song**: all the riffs in one song, in file name order, each keeping its own tempo, layers and drums. Riffs picked or dropped on their own open straight away, with the import summary; in a folder, the riffs in each folder make one song named after it.
- **A song for each riff**: each is saved as its own song under *From RiffWorks*.

Any `.rws` songs alongside them are saved as songs of their own either way, and a window at the end shows each song that was made.

![The summary after importing a RiffWorks song](docs/screenshots/riffworks-import.png)

![An imported RiffWorks song: its riffs, layers and timeline, with notes saying where the drums came from](docs/screenshots/riffworks-song.png)

What comes across exactly:
- every riff, with its name, exact tempo (fractional tempos like 117.5 BPM too, so riffs loop just as they did), length in bars, time signature and notes (riffs at different tempos in one song too)
- every riff's own layers, as in RiffWorks: each take (16-bit and 32-bit) with its volume, pan, mute and solo, named from RiffWorks' layer icons ("Rhythm Guitar"), and with the icon closest to the one it had
- duplicated riffs, and the song timeline (a block that plays a riff twice becomes a block with 2 repeats)
- every time signature: x/4 riffs as they are (1 to 16 beats a bar); others become x/4 riffs exactly as long, because RiffWorks counts its tempo in quarter notes (64 bars of 4/16 become 16 bars of 4/4; 6/8 becomes 3/4), noted in the riff's notes. Since 2.4.5, signatures like 7/8, 9/8 or 7/16 come across as they are, at RiffWorks' tempo

**The drums.** RiffWorks doesn't save InstantDrummer's audio in a song, only which drummer and part played and how hard. So:
- If the song has a **bounce of the whole song** (made with Mix To Riff), the drums are in it. RiffForge rebuilds the guitars from the layers, takes them out of the bounce, and transcribes what's left (kick, snare, toms, hi-hats, ride and crashes) into each riff's Virtual Drummer part, as it was played: a **WHOLE RIFF** part, every bar of it, fills included. When a riff is played several times in the song, its part is the pass most like the others. The drums play as loud, next to the guitars, as they were in the bounce.
- **Exported the song's layers from RiffWorks?** Its `Layers` folder (next to the song) has each riff's drums on their own (`drums_120bpm_riff1.wav`). Those are the best thing to transcribe from, with no guitars to take away, so RiffForge uses them first.
- **No bounce, but you still have the song exported from RiffWorks** (WAV, MP3, AIFF or FLAC)? The export works the same way. Put it next to the song file (any name; RiffForge looks for an audio file as long as the song) or, after importing, choose **Use the song's export...** in the summary. RiffForge checks the export really is this song (your guitars have to line up with it) before using it.
- Otherwise each riff gets a RiffForge pattern in the same style: a metal drummer gets a metal pattern, a chorus part plays a little harder than a verse. Sessions whose style isn't in their name (Heavy Core Too, Snappy Shuffle, Lonnie Wilson's...) are matched from the genres Sonoma listed for them. InstantDrummer's volume comes across, but the drums are never more than 6 dB under the guitars. A count-in part leaves the drummer off.

Imported songs are balanced to about the level RiffWorks' own exports had: the whole song is turned up or down together, keeping the balance, so the loudest riff averages about -14 dB, and the occasional loud drum hit is caught by the safety limiter instead of clipping.

Want a different fill when a riff comes round again? **DUPLICATE** the riff in the riff bank, change the fill in the copy, and put the copy in the song where you want it. Copies share their takes, so the song file doesn't grow.

Each riff's notes say which InstantDrummer part it had, so you can pick another pattern or use the AI Drummer.

![Drums transcribed from RiffWorks' drum stem in the Virtual Drummer](docs/screenshots/riffworks-drums.png)

Some things work a little differently. RiffWorks' riff and layer effects (2.4.5) come across as RIFF FX and the layers' FX, with their settings; the import log says anything that came across differently. Your takes were recorded with the tone you heard (the amp and input effects), so they sound as they did. Riffs over 64 bars are split into parts, and song blocks that started partway into a riff start at its beginning. A list of anything like this appears when the import finishes.

**The import summary** shows what came across at a glance: the number of riffs, layers and song blocks and the song's length; a **song map** of the arrangement (hover a block for its riff, tempo and length); the song's **tempos and time signatures** (ones RiffWorks had in another meter, like 7/8, are marked); and the **drums**, as a ring of where each riff's drums came from: transcribed from RiffWorks' drum stems, the song's export or its bounce (what InstantDrummer really played), or a RiffForge pattern standing in. Then every riff in a table, with its tempo, time signature, bars, layers and a drums badge.

It also gives the import a **grade** (A+ to F) from its takes (35%), drums (35%: InstantDrummer's real drums count fully, a stand-in pattern half), timing (15%) and, from 2.4.5, effects (15%: the riff and layer effects that were on, brought across with their settings), and says which of the drum stems, a bounce in the song and the song's export it found. **Cancel import** lets the import go and returns to the start window; **Save later** keeps it open, unsaved, to look around first.

From 2.4.5, the song also keeps its import summary (the grade, each riff's tempo, time signature, layers, drums and effects, and the notes) and remembers that it came from RiffWorks. Songs imported with an earlier version don't have this: import them again in 2.4.5 or later to get it.

**For the best import**, bring a recording of the song so RiffForge can hear InstantDrummer's real drums (the [user guide's checklist](https://webdevhero2010.github.io/RiffForge/#riffworks-best-import) has the details):
1. Export each song's layers from RiffWorks and keep the `Layers` folder next to the song (each riff's drums on their own: the cleanest source).
2. Or export the whole song as audio (WAV or MP3), from the very start, untrimmed and unmastered, in the same folder as the `.rws` and named like it.
3. Or keep a Mix To Riff bounce of the whole song in the song, left out of its timeline.
4. Keep the `.rws`, its export and its `Layers` folder together when you move them.
5. Found the export later? **Use the song's export...** in the summary imports the song again with the real drums.

**If something doesn't import right,** click **Save import log** in the summary when the import finishes. It puts a text file on your Desktop with everything RiffForge read from the song (settings and file names, no audio). Send it with a bug report on Discord or GitHub. With the diagnostic log on (**SETTINGS**), imports are written to it too.

RiffForge only reads what's in your song file. It doesn't use or copy InstantDrummer's library.

## Project files
`.riffforge` files are zip archives containing `project.json` (format 3 since 2.4.0: each riff lists its own layers, and a song-wide view is kept for older versions) plus each take as 24-bit stereo FLAC (and its dry guitar, for re-amping, as mono FLAC), so they're small and portable. A comped take's pieces are listed in `project.json`, and the takes they come from are kept in the file. Plugin settings are saved inside the project. If a project uses a plugin that isn't installed on the current computer, RiffForge tells you which one is missing and keeps going without it.

## Tests
```bash
cmake -S . -B build -DRIFFFORGE_TESTS=ON
cmake --build build --config Release --target RiffForgeTests
build/RiffForgeTests_artefacts/Release/RiffForgeTests
```
The tests are headless. They cover song and stem rendering, every one of RiffForge's own drum patterns, the pattern library, importing MIDI drum grooves (played, swung, too long, and files that can't be used), odd time signatures, every amp preset staying within full scale, and save/load (including Share Riff files and Electron-version files). They play NAM and NAM2 captures at 48 and 44.1 kHz, run the Amp Rack with a capture into an IR cab, check every path through the rack has the same latency, and read canned TONE3000 answers (sign-in links, PKCE, tone lists, model choice). They also check the live record path against a simulated audio device, to confirm latency compensation lands a note exactly on the beat, including in every take of a loop recording, that MUTE can be flipped mid-session, and that each take's dry guitar lines up with it. They check re-amping (HEAR IT live and in time, PRINT TONE lined up, with tails carried round the loop), comping (splitting and merging pieces, equal-power crossfades, saving the takes a comp uses), punch-in (the take plays on outside the punch range), foot switch presses, latching pedals and learning, MIDI learn (binding, moving a fader end to end, saving, handing over from the foot switch), and RiffWorks imports (made-up .rws songs: takes read sample for sample, mix, long riffs split, the timeline, InstantDrummer styles, levels and headroom, riffs exported on their own, and drums transcribed exactly from a bounce with guitars in it, as a whole riff and as loud as they were), and WHOLE RIFF drum parts (following the riff's length, and saving parts longer than 8 bars). They install a small SFZ drum kit to check downloadable kits (unpacking, playing, choke groups, deleting, and falling back to Black Pearl). Finally, they build a small real VST3 plugin and use it to check that RiffForge can scan, load, process audio through, bypass, and save and restore a plugin.

## Code layout
```
Source/Main.cpp           App + window
Source/MainComponent.*    SONG / RIFFS / RIFF RECORDER / INPUT-MONITOR layout, file commands, export
Source/Panels.*           Amp Rack, Plugins, Virtual Drummer, Tuner, Settings
Source/Lanes.*            Layer lanes, waveforms, playhead
Source/LayerIcons.*       The instrument on each layer: the drawings, the guess from its name, the picker
Source/Comp*.*            Take comping: building a take from pieces of others, and the COMP TAKES window
Source/FootSwitch.*       MIDI foot switches: learning pedals and firing actions
Source/Diagnostics.*      The diagnostic log (SETTINGS > APP & HELP)
Source/SongViews.*        Song timeline (drag & drop), riff bank grid, riff tape, chrome transport buttons
Source/Engine.*           Audio device callback, plugin graph, transport, recorder, offline renderer
Source/AmpRack.*          The Amp Rack processor (classic amps, NAM captures, IR cabs, effects) and presets
Source/RackEffects.*      The Amp Rack's other gate, chorus, delay and reverb types
Source/Pedals.*           Pedals before the amp: the built-in boost, overdrive, distortion and fuzz, and capture pedals
Source/AiDrummer*.*       The AI Drummer: hearing a riff's rhythm, the Drumify model, its pop-up
Source/VirtualBassist.*   The Virtual Bassist: hearing a riff's notes and chords, writing bass lines
Source/Bass*.*            The bass sounds (built in and downloaded) and the VIRTUAL BASSIST tab
Tools/basses/             Makes the built-in Growlybass Lite from Growlybass
ThirdParty/               Airwindows effects and the Cloud Seed reverb (MIT), WavPack decoding (BSD), VelociLoops REX reader (Unlicense), Signalsmith Stretch and Linear (MIT), FST plugin headers (GPLv3+)
Source/NamAmp.*           Plays NAM captures (A1 and A2), resampling when the device isn't at the capture's rate
Source/ToneLibrary.*      Your NAM captures and IRs, with where they came from
Source/Tone3000.*         TONE3000 sign-in (OAuth with PKCE), browsing and downloads
Source/ToneBrowser.*      The Tones window
Source/AppLinks.*         riffforge:// links (TONE3000 sends you back to RiffForge with one)
Source/Http.*             Small HTTPS client
Source/Drums.*            Sampled-kit voices and the classic synthesized kit
Source/DrumPatterns.*     The drum pattern library (with downloaded packs), and reading and writing MIDI drum files
Source/GroovePacks.*      Get more grooves: the pack catalogue, checked downloads, the More grooves window
Source/DrumRoom.*         The rooms the Virtual Drummer plays in (made impulse responses, convolution)
Tools/MakePatterns.cpp    Makes Resources/Patterns/groove.json from the Groove MIDI Dataset (and the GMD Fills and Phrases packs)
Tools/kits/               Converts the two metal kits to SFZ (SoundFont and DrumGizmo to SFZ)
Source/SampleKit.*        Reads the built-in SFZ drum kits
Source/SfzKit.*           Plays downloaded drum kits through sfizz
Source/KitLibrary.*       The downloadable kit catalogue: download, unpack, check and delete
Source/KitManager.*       The Drum Kits window
Source/PluginScanner.*    Scans plugins in a separate helper process
Source/VstFormat.*        Legacy VST (VST2) plugins on Windows: starts a helper program for each and talks to it
Source/VstHostApp.cpp     That helper program, RiffForge-vsthost.exe
Source/VstBridge.h        What the two say to each other
Source/Ambient*.*         The animated theme backgrounds
Source/Project.*          Data model and .riffforge file format
Source/History.*          Undo and redo: the song's states, what changed between them, and which plugins to bring back
Source/RiffWorks.*        Opening RiffWorks songs (.rws)
Source/DrumTranscriber.*  Drum audio to Virtual Drummer hits (for RiffWorks bounces)
Source/Widgets.h          Hardware skin: brushed panels, screws, chrome knobs, keycaps, LCDs, VU + LED meters
Tests/                    Headless engine tests + a tiny VST3 and Legacy VST used to test hosting
```

## License
RiffForge is free software, released under the **GNU Affero General Public License v3.0 or later** (AGPL-3.0-or-later). You can use, study, share and modify it. If you distribute modified versions, they must stay open source under the same licence. See [LICENSE](LICENSE).

RiffForge is built on [JUCE](https://juce.com), which is used under its AGPLv3 open-source option. The repository downloads JUCE at build time and doesn't bundle it.

**ASIO:** the Windows download includes code from Steinberg's ASIO SDK, used under its GPLv3 option. It isn't part of this repository: the Windows build downloads it from Steinberg. The SDK's licence (`ASIO-SDK-LICENSE.txt`) and the GPLv3 text (`GPL-3.0.txt`) come with RiffForge.exe.

**Bundled libraries:** [shine](https://github.com/toots/shine) MP3 encoder (LGPL-2.0), [libopus](https://github.com/xiph/opus) and [libopusenc](https://github.com/xiph/libopusenc) (BSD), and the [sfizz](https://github.com/sfztools/sfizz) SFZ player (BSD-2-Clause; the build makes one small change so exports wait for every sample to load, see [cmake/Sfizz.cmake](cmake/Sfizz.cmake)) with the libraries it includes (permissive licences; see its repository). All are downloaded at build time. AAC/M4A uses the encoder built into Windows (Media Foundation) and macOS (AudioToolbox).

**Effects:** the Amp Rack's Airwindows effects (SoftGate, DigitalBlack, Gatelope, ChorusEnsemble, StereoChorus, Vibrato, TapeDelay2, Doublelay, kPlateA, kGuitarHall2, Chamber2) are by Chris Johnson ([airwindows.com](https://www.airwindows.com), MIT), in the [airwin2rack](https://github.com/baconpaul/airwin2rack) form by Paul Walker and contributors (MIT). The Cloud reverb is the [Cloud Seed core](https://github.com/GhostNoteAudio/CloudSeedCore) by Ghost Note Audio (MIT); RiffForge isn't made by Ghost Note Audio. Both are in [ThirdParty](ThirdParty) with their licences.

**Lyrics:** Transcribe lyrics uses [whisper.cpp](https://github.com/ggml-org/whisper.cpp) and ggml by the ggml authors (MIT; the licence is in [packaging/licenses](packaging/licenses) and next to the program). It runs on your computer. Its models (OpenAI's Whisper, MIT, converted by whisper.cpp) are optional downloads from whisper.cpp's Hugging Face page, checked against their published checksums, and aren't included.

**Time-stretching:** [Signalsmith Stretch](https://github.com/Signalsmith-Audio/signalsmith-stretch) and [Signalsmith Linear](https://github.com/Signalsmith-Audio/linear) by Geraint Luff / Signalsmith Audio Ltd (MIT), in [ThirdParty](ThirdParty) with their licences.

**Lettering:** "THE RIFFFORGE PROJECT" above the transport keys uses letter outlines from the [Syncopate](https://fonts.google.com/specimen/Syncopate) typeface by Brian J. Bonislawsky, Astigmatic (Apache License 2.0), converted to vector paths; see [ThirdParty/syncopate](ThirdParty/syncopate) for its licence and the changes. No font file is included.

**REX loops:** `.rx2`, `.rex` and `.rcy` files are read with [VelociLoops](https://github.com/kunitoki/VelociLoops) by kunitoki (the Unlicense: public domain), a clean-room implementation of the format; it isn't made or endorsed by Reason Studios. It includes Takuya Ooura's FFT package (free for any use). It's in [ThirdParty/velociloops](ThirdParty/velociloops) with its licence and the one change RiffForge makes (a lower length limit, so a damaged file can't use gigabytes of memory). REX, REX2 and ReCycle are trademarks of their owner.

**Legacy VST (VST2) plugins:** `RiffForge-vsthost.exe` is built with the headers of [FST](https://git.iem.at/zmoelnig/FST) by IOhannes m zmölnig (GNU GPL version 3 or later), a description of the plugin interface made without Steinberg's SDK. RiffForge doesn't contain or use the VST2 SDK. They're in [ThirdParty/fst](ThirdParty/fst) with the licence and RiffForge's changes.

**WavPack:** RiffWorks takes saved as WavPack (`.wv`) are read with the decoding part of [WavPack](https://www.wavpack.com) by David Bryant (Copyright (c) 1998–2024 David Bryant, BSD 3-Clause licence), in [ThirdParty/wavpack](ThirdParty/wavpack) with its licence.

**Amp modeling:** NAM captures are played by [NeuralAmpModelerCore](https://github.com/sdatkinson/NeuralAmpModelerCore) by Steven Atkinson (MIT), with [Eigen](https://eigen.tuxfamily.org) (MPL-2.0) and [nlohmann/json](https://github.com/nlohmann/json) (MIT). They're downloaded at build time. The example capture that comes with RiffForge is NeuralAmpModelerCore's own example model (MIT), in [Resources/Tones](Resources/Tones) with its licence.

**TONE3000:** tones from [TONE3000](https://www.tone3000.com) are downloaded only when you ask, and stay under their creators' licences. RiffForge is an independent app that uses TONE3000's API. The TONE3000 logo and T3K mark in [Resources/TONE3000](Resources/TONE3000) are TONE3000's, used to credit them as their API guidelines ask; they aren't covered by RiffForge's licence.

**Virtual Bassist:** its basses are by **Karoryfer Samples** (Karoryfer Lecolds): [Growlybass](https://github.com/sfzinstruments/karoryfer.growlybass) and [Black And Blue Basses](https://github.com/sfzinstruments/karoryfer.black-and-blue-basses), released as CC0 1.0 (public domain). Growlybass Lite, built into RiffForge, is a trimmed Growlybass made by [Tools/basses/make_growlybass_lite.py](Tools/basses/make_growlybass_lite.py), in [Resources/Basses/Growlybass-Lite](Resources/Basses/Growlybass-Lite) with its licence. RiffForge isn't made by Karoryfer Samples.

**AI Drummer:** the model is Drumify (GrooVAE tap2drum, 2 bars) by Google Magenta (Gillick et al., "Learning to Groove with Inverse Sequence Transformations", ICML 2019), released under the [Apache License 2.0](https://github.com/magenta/magenta-js/blob/master/LICENSE). It isn't shipped with RiffForge: it's downloaded from Magenta's servers the first time you use the AI Drummer. RiffForge's own code runs it ([Source/AiDrummer.cpp](Source/AiDrummer.cpp)); RiffForge isn't made by Google.

**Drum patterns:** the grooves marked "Groove MIDI Dataset" are from the [Groove MIDI Dataset](https://magenta.tensorflow.org/datasets/groove) by Google Magenta (Gillick et al., "Learning to Groove with Inverse Sequence Transformations", 2019), made available by Google LLC under [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). RiffForge changed them: it quantised each performance and cut it into a loop ([Tools/MakePatterns.cpp](Tools/MakePatterns.cpp)). They're in [Resources/Patterns](Resources/Patterns) with the licence. The downloadable packs **GMD Fills** and **GMD Phrases** are from the same dataset under the same licence, changed the same way (cut into one-bar fills and four-bar phrases); they're on the [grooves branch](https://github.com/WebDevHero2010/RiffForge/tree/grooves) with the licence. RiffForge's own patterns are part of RiffForge.

**Drum samples:** The Black Pearl and Red Zeppelin kits are the [AVL Drumkits](http://www.bandshed.net/avldrumkits/) by **Glen MacArthur**, licensed [CC BY-SA 3.0](https://creativecommons.org/licenses/by-sa/3.0/). They're bundled unmodified (a subset of the kit pieces) in [Resources/Kits/AVL-Drumkits](Resources/Kits/AVL-Drumkits), which also holds the licence. The samples stay under their own licence, not RiffForge's. Music you make with them is yours, and needs no credit.

The **downloadable kits** aren't part of RiffForge's source code. RiffForge downloads the first three from their authors' repositories, and the two metal kits from its own drum-kits pre-release (converted, as described in [Downloadable drum kits](#downloadable-drum-kits)); they all stay under their own licences, listed there. RiffForge changes one line of the Salamander Drumkit's kit file after downloading it, so it finds its samples folder. **If you release music made with the Black Freitag Kit or the Crocell Kit, credit them**, as their authors ask: for example "Drum samples: The Black Freitag Rock and Metal Kit by The Maledict (CC BY 4.0)" or "Drum samples: CrocellKit by DrumGizmo.org (CC BY 4.0)". The DrumGizmo kits (Muldjord, DRS and Crocell) ask for "Drum samples provided by DrumGizmo.org" in your album credits.

**Trademarks:** RiffForge is an independent project. It isn't affiliated with, endorsed by, or connected to Sonoma Wire Works. RiffWorks, InstantDrummer and RiffWorld are trademarks of their respective owners and are mentioned here only to describe this project's inspiration. VST is a trademark of Steinberg Media Technologies GmbH. ASIO is a registered trademark of Steinberg Media Technologies GmbH. Audio Units is a trademark of Apple Inc.

## Contributing
Questions or ideas before you start? Ask on the [Discord](https://discord.gg/MGCbetZPn8).

Bug reports, ideas and pull requests are welcome. See [CONTRIBUTING.md](CONTRIBUTING.md).

## Limitations and ideas for next steps
- Legacy VST (VST2) plugins work on Windows only. 32-bit ones also need `RiffForge-vsthost32.exe` next to RiffForge, which a 32-bit build of the `RiffForgeVstHost` target makes.
- The PLUGINS chain is for audio effects, and is the same for the whole song. Instrument plugins can play the Virtual Drummer's drums (see [Drum plugins](#drum-plugins)).
- A lane's plugins aren't latency-compensated: one that delays its sound plays that much late.
