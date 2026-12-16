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
Pick a look from the **THEME** menu under the logo. The layout stays the same and only the colours change. Your choice is remembered.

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
| **Cherry Blossom** | Navy dusk with cream text and blossom-pink accents ([palette](https://colorhunt.co/palette/f4f0ebd5b0b03b3b5e1a1d46)) |
| **Light** | Clean white panels with blue accents |

![Eight of the themes](docs/screenshots/themes.png)

### Animated themes and glass panels
Nine themes animate the window background: **Snow**, **Fire**, **Garden of Words** (rain), **God of Thunder!** (lightning), **5cm per Second** (cherry petals), **Wake me Up When September Ends** (autumn leaves), **I really want to stay at your house** (the Earth from the Moon), **The Edgerunner** (a neon city) and **Starry Night** (stars and meteors). The **PANELS** button next to the theme menu sets how the panels look:
- **Solid:** the classic look.
- **Glass:** see-through panels.
- **Frosted:** see-through with a soft blur (Gaussian-style), like frosted glass.

The **SEE-THROUGH** slider sets how much shows through (10–80 %). Glass works with every theme except THE OG THEME, which is modelled on real hardware. On the still themes, the theme's own colours glow softly through the glass. Choosing an animated theme turns on frosted panels if your panels are solid, so you can see the animation.

The animation pauses while RiffForge is minimised. It runs in the screen-drawing code, separate from the audio engine. On an older computer, if recording ever stutters, switch to a still theme to save processing power.

![Snow and Fire with glass and frosted panels](docs/screenshots/animated-themes.png)
![Garden of Words, God of Thunder!, 5cm per Second and Wake me Up When September Ends](docs/screenshots/animated-themes-2.png)
![I really want to stay at your house, The Edgerunner and Starry Night](docs/screenshots/animated-themes-3.png)

### Glow
The **GLOW** switch next to the theme menu adds a soft light to the riff bank, the VU meters, the input and output LED meters, the input key and the monitor button. The meters glow brighter as the signal gets louder. The box beside the switch sets the intensity from **1** (faint) to **10** (brightest): drag it, scroll it or click its arrows. Glow works with every theme and is remembered.

![Glow in Modern Dark](docs/screenshots/glow.png)

### Start window
Every launch opens a start window: start a **New Project**, **Open** one, or pick from your **10 most recent projects**. Each recent project has an **×** to take it off the list. If a project has been moved or deleted, it shows as *File not found*; clicking it offers to remove it from the list (or keep it, if the drive is just unplugged). New projects start clean, with an empty song, one "Untitled Riff", and three layers: Rhythm 1, Rhythm 2 and Lead.

<img src="docs/screenshots/start-window.png" width="420" alt="Start window">

## Community
Come hang out on the **[RiffForge Discord](https://discord.gg/MGCbetZPn8)**. Share your riffs and songs, get help with setup, report bugs and suggest features. You can also get there from inside the app: **SETTINGS → Community → JOIN THE DISCORD**.

## Download
Grab the latest build for your system from the **[Releases](../../releases)** page. On Linux, the **AppImage** is the easiest option: download it, make it executable (`chmod +x RiffForge-*.AppImage`, or right-click → Properties → *Allow executing*), and double-click it. The builds are unsigned, so on macOS right-click the app and choose **Open** the first time. On Windows, click **More info → Run anyway** if SmartScreen warns you.

### Updates
From version 1.4.0 on, RiffForge updates itself. When it starts, it checks GitHub for a newer release, and the button in the top corner of the welcome window shows the answer: **UP TO DATE**, or **UPDATE AVAILABLE** with the new version number. Click **UPDATE AVAILABLE** to see what's new and choose **Install Update**, **Later** or **Skip This Version**, so you can update before you start working. (If you open a song directly and the welcome window doesn't appear, a newer version is mentioned in a short message at the bottom of the window instead.) Installing downloads the right file for your system and checks it against the SHA-256 checksum GitHub lists. RiffForge then closes (asking you to save first), swaps in the new version and opens again.

Turn the launch check on or off under **SETTINGS → App updates**, or in the update window itself. **CHECK NOW** checks at any time.

<img src="docs/screenshots/update.png" width="420" alt="Software Update window">

RiffForge has to be able to write to the folder it's installed in. On macOS, keep RiffForge.app in your Applications folder; when it runs from Downloads or a disk image, macOS gives it a read-only copy. If RiffForge can't replace itself, the update window says why and offers the download page instead. On Linux, updates work for the AppImage and the zip build, and use `curl` or `wget`.

## Features
- **Riff workflow:** each riff loops over up to 16 layers. Add or delete layers, copy and paste them between riffs, a count-in of up to 4 bars, loop recording (take after take, each on its own layer), **take comping** (build one layer from the best parts of several takes), **punch-in** (re-record just a few beats), undo, and notes per riff. See [Comping and punch-in](#comping-and-punch-in).
- **Re-amping:** every take keeps your dry guitar, so you can change its tone after recording: hear the take through a new amp, capture or plugin while it loops, then print it. See [Re-amping](#re-amping).
- **Foot switch:** record, play and switch riffs hands-free with a MIDI foot switch or controller (or a keyboard's sustain pedal). Page-turner pedals that act like a keyboard work too. See [Foot switch](#foot-switch).
- **Song timeline:** drag riffs from the riff bank onto the timeline, reorder blocks, set repeats, and play from any block.
- **Your plugins:** hosts VST3 (and Audio Units on macOS) after the built-in rack. Plugin settings are saved inside the project.
- **Amp Rack:** play through **NAM and NAM2 captures** (Neural Amp Modeler, A1 and A2) and **cab impulse responses**, your own or downloaded from [TONE3000](https://www.tone3000.com) inside RiffForge, or the 4 classic amp models (4x oversampled) and 3 classic cabs. Plus a gate (4 types), compressor, chorus (5 types: chorus, ensemble, stereo, vibrato, flanger), tempo-synced delay (digital, ping-pong, tape, doubler) and reverb (room, plate, hall, chamber, spring, Cloud), 7 factory presets, your own presets, and A/B tone slots. See [Amp Rack: NAM captures, IRs and TONE3000](#amp-rack-nam-captures-irs-and-tone3000).
- **Virtual Drummer:** two real, sampled acoustic kits (**Black Pearl** and **Red Zeppelin**, from Glen MacArthur's AVL Drumkits) with five velocity layers per drum, plus the original synthesized **Classic** kit. Five bigger kits are free optional downloads: the **Muldjord Kit**, the **Salamander Drumkit**, the **DRS Kit**, and two metal kits, the **Black Freitag Kit** and the **Crocell Kit** (see [Downloadable drum kits](#downloadable-drum-kits)). Includes **over 240 drum patterns sorted by genre** (32 of them Metal) (Rock, Metal, Punk, Blues, Jazz, Country, Funk, Pop, Soul & R&B, Hip-Hop, Reggae, Latin, World and Dance), from real drummers' grooves and RiffForge's own, plus **your own MIDI drum patterns**, and an **AI Drummer** that listens to your riff and writes a part that follows it (see [AI Drummer](#ai-drummer)). Also a **ROOM** to play in (from a tight booth or a ringing garage to a studio live room, a club or an arena), an **INTENSITY** knob for how hard the drummer plays, a step editor with ghost notes and 1, 2 or 4-bar patterns (or the whole riff), swing, crash on beat one, a fill on the last bar, and a metronome. See [Drum patterns](#drum-patterns). Hits vary slightly the way a real drummer's do, and the closed hi-hat cuts off a ringing open one.
- **Virtual Bassist:** a bass player who listens to your riff and plays along. It hears the riff's notes and chords (single notes, power chords and open chords, clean or distorted) and writes a bass line in a style: **Follow the riff**, **Root eighths**, **Lock to the kick**, **Long notes** or **Groove**. It has its own lane under the drums, a note roll you can edit, and MIDI export. It plays a real sampled bass: Growlybass Lite is built in, and two bigger basses are free downloads, including a 5-string for drop-tuned metal (see [Virtual Bassist](#virtual-bassist)).
- **Low latency:** ASIO, WASAPI exclusive mode, CoreAudio and ALSA/JACK. Takes are automatically shifted to make up for driver, amp and plugin latency.
- **Export:** WAV (24/16-bit), FLAC, MP3, Opus, OGG Vorbis and AAC/M4A (AAC on Windows and macOS), for full songs or single riffs, with optional per-layer stems.
- **Sharing:** export a single riff file for a bandmate to add a part to, then import it back.
- **Coming from RiffWorks:** open your old RiffWorks songs (`.rws`) and they become RiffForge songs: riffs, layers, mix and song timeline, with the drums worked out for the Virtual Drummer. See [Coming from RiffWorks](#coming-from-riffworks).
- **Tap tempo window:** tap a pad with your mouse, trackpad or Space bar and RiffForge works out the BPM, ignoring a stray tap. Then use it or keep the current tempo.
- **Built-in updater:** checks for new versions at launch (you can turn this off), verifies the download, and installs it with one click.
- **Status lights** on the LAYERS, VIRTUAL DRUMMER, AMP RACK, PLUGINS, TUNER and SETTINGS tabs show at a glance which ones are in use.
- **Chromatic tuner**, analog-style VU meters, seventeen themes (nine of them animated), glass and frosted panels, and an adjustable glow, all drawn in code.

## Getting a build

### Easiest: let GitHub build it
Push this folder to a GitHub repository. The included workflow (`.github/workflows/build.yml`) builds and tests Windows, macOS and Linux versions on every push. Download them from the run's **Artifacts** section.

### Build it yourself
You need **CMake 3.22+** and a C++20 compiler:
- **Windows:** Visual Studio 2022 with the "Desktop development with C++" workload
- **macOS:** Xcode 15 or newer
- **Linux:** GCC 11+ or Clang 14+, plus:
  `sudo apt install libasound2-dev libjack-jackd2-dev libfreetype-dev libfontconfig1-dev libx11-dev libxrandr-dev libxinerama-dev libxcursor-dev libxcomposite-dev libxext-dev libgl-dev`

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --parallel
```

The first configure downloads JUCE 8.0.12 automatically. If you already have JUCE locally (8.0.11 or newer), add `-DJUCE_DIR=/path/to/JUCE`.

The app ends up in `build/RiffForge_artefacts/Release/` as `RiffForge.exe`, `RiffForge.app`, or `RiffForge`.

On Windows you can also open the folder directly in Visual Studio (File → Open → Folder), since it understands CMake.

### ASIO on Windows
ASIO is built in. There's nothing to download or switch on: JUCE includes the files it needs from Steinberg's ASIO SDK. Choose **ASIO** in Settings, then your interface's driver. If your interface has no ASIO driver, choose **Windows Audio (Exclusive Mode)**. That usually gets close to ASIO latency.

### macOS note
Builds you make yourself aren't code-signed. The first time, right-click the app and choose **Open**. For plugin scanning, JUCE handles both VST3 and AU.

## Using it

The window follows the classic RiffWorks layout: three hardware-style sections, plus an input/monitor strip along the bottom.

**SONG (top)**
- The transport buttons are back to start, stop, play song, and next block.
- The file keys are NEW, OPEN, SAVE, SAVE AS... and MIX DOWN (export).
- The **song timeline** shows your arrangement as a row of riff blocks on a time ruler:
  - **Drag a riff tile** from the riff bank onto the timeline to add it.
  - Drag blocks to reorder them.
  - **Right-click** a block to change its repeats, duplicate it or remove it.
  - **Double-click** a block to play from there.
- GAIN is the master volume, with twin VU meters and a limit lamp.

**RIFFS (middle)**
- The keys are IMPORT, CREATE, DELETE, EXPORT (share one riff as a file) and DUPLICATE.
- The **riff bank** shows each riff as its own coloured rectangle, with a small icon of which layers are recorded.
  - Click a riff to work on it. Double-click an empty slot to create one.
  - Right-click a riff to rename, duplicate or delete it.
  - The SCROLL knob pages through the bank when you have more than 18 riffs.

**RIFF RECORDER (main area)**
- Stop, loop-play and record buttons; the riff name; TEMPO / LENGTH / SIGNATURE readouts. Drag a readout, scroll it, or double-click to type.
- **Every riff has its own tempo, length and time signature,** so a song can go from a 4/4 verse at 120 BPM into a 3/4 bridge at 150. The drums, metronome and count-in follow each riff. A new riff starts with the settings of the riff you had selected.
- **Every riff has its own mix and tone, too.** Each layer's volume, pan, mute and solo, the drum lane's volume, mute and solo, the Virtual Drummer's pattern and the **AMP RACK** tone all belong to the riff you're looking at. So a guitar can sit on the left in the verse and on the right in the chorus. **MIX TO ALL RIFFS** (beside the layers) and **COPY TO ALL RIFFS** (on AMP RACK) copy this riff's settings to every riff when you do want them the same. While a song plays, your guitar goes through the tone of the riff that's playing. The drum kit and the PLUGINS chain are the same for the whole song. Recorded takes don't stretch, so if you change the tempo or time signature of a riff that already has takes, RiffForge reminds you.
- **LEAD IN:** no count-in, or 1 to 4 bars of clicks before recording starts.
- **ARM:** which layer records next. Click an armed layer's **R** button again (or press its number again) to disarm it, or pick **NONE**.
- **TAKES:** **SINGLE** records one pass of the riff. **LOOP** keeps the riff going and records pass after pass until you press stop. Take 1 goes on the armed layer, and each take after it gets a new layer ("Rhythm Take 2", "Rhythm Take 3"...) with the same volume and pan. With **MUTE** lit (next to TAKES), the extra layers are muted so they don't all play at once: solo one to hear it, and keep or delete whichever you like. With **MUTE** off, nothing is muted: you hear every take so far while you record the next, which is handy for stacking parts. You can flip **MUTE** any time, even mid-session: the takes recorded so far are muted or unmuted along with the ones to come (key **H**, or a foot switch).

  <img src="docs/screenshots/loop-mute.png" width="230" alt="TAKES set to LOOP, with MUTE next to it"> A pass you stop partway through is dropped, and **Undo** removes the whole session.
- **Punch-in:** drag across the tape above the layers to choose some beats (they turn red), then record: only those beats of the armed layer are replaced. Click the tape to clear it. See [Comping and punch-in](#comping-and-punch-in).
- METRONOME, and a yellow **riff notes** pad saved with each riff.
- **TAP TEMPO** opens a window: click or tap the pad (or press Space) in time with the beat, at least 4 times. It shows the tempo as you go and starts over if you pause for 2 seconds. Choose **USE** to apply it or **KEEP CURRENT** to leave the tempo as it was. Tempo is shared by the whole song.

  <img src="docs/screenshots/tap-tempo.png" width="360" alt="Tap Tempo window">
- The tape across the top shows bars and beats with the playhead.
- Tabs:
  - **LAYERS:** the recorded layers, with mute, solo, volume and pan for this riff.
  - **VIRTUAL DRUMMER:** RiffForge's built-in drums. Pick a **KIT** (Black Pearl, Red Zeppelin, Classic, or a kit you've downloaded) for the whole song, then a **PATTERN** (by genre) and the step grid for each riff. **MORE KITS...** opens the Drum Kits window, where you download, use and delete the optional kits. To play your own drum plugin instead (Kontakt, EZdrummer, Superior Drummer, Addictive Drums...), see [Drum plugins](#drum-plugins). New songs start with Black Pearl; songs made before 1.8.0 keep the Classic kit until you change it.
  - **AMP RACK:** this riff's guitar tone: a classic amp or a NAM capture, a classic cab or an IR, and effects, with presets and A/B tone slots. **BROWSE TONE3000** and **MY TONES...** open the Tones window. The **RE-AMP** strip along the bottom changes the tone of takes you've already recorded (see [Re-amping](#re-amping)).
  - **PLUGINS:** your VST3/AU chain.
  - **TUNER**
  - **SETTINGS:** audio device, guitar input, latency compensation, app updates, the **Foot switch** (see [Foot switch](#foot-switch)), and a **Diagnostic log** for troubleshooting. When it's on, RiffForge writes `RiffForge diagnostic log.txt` to your Desktop. The log contains your OS and hardware, the audio devices your computer lists, the device setup each time it changes, where any latency comes from (the driver, buffer, amp rack, each plugin and the extra offset, with likely causes flagged), your theme, panel and glow settings and window size, and when recording starts and stops. It contains no audio, songs or song names, and nothing is sent anywhere. Turning it on shows exactly what it collects first.
- Each tab has a status light, lit when that part is in use and grey when it isn't:
  - LAYERS: the riff has recordings (red while recording)
  - VIRTUAL DRUMMER: the built-in drums play in this riff
  - AMP RACK: any part of the rack is on
  - PLUGINS: at least one plugin is active (not bypassed)
  - TUNER: the input is on
  - SETTINGS: an audio device is open
- SCROLL, DELETE ALL and UNSOLO ALL are on the right.

**INPUT / MONITOR (bottom)**
- Input on/off and the input channel, with an input LED meter.
- The guitar button turns monitoring on and off.
- CLICK sets metronome volume. GAIN sets input gain.
- LEVELS shows the output meter.

**Getting started**
1. **Settings:** pick your interface and a buffer of 64–256 samples, then turn **INPUT** on (use headphones).
2. Dial in a tone on **AMP RACK** (pick a classic amp, the example NAM capture, or get captures from TONE3000), or add plugin amps on **PLUGINS**. Click **Scan for plugins...** once first.
3. Pick a drum pattern on **VIRTUAL DRUMMER** (open **PATTERN** and choose a genre).
4. Choose a layer with **ARM** (or keys 1–9) and press the red record button. Set **TAKES** to **LOOP** to keep recording takes until you press stop.
5. Drag riffs onto the song timeline and press the song play button.
6. Use **MIX DOWN** to export.

**Keyboard:** Space = play/stop · R = record · M = metronome · H = mute/hear loop takes · 1–9 = arm layer · ← → or Page Up/Down = previous/next riff · Delete = delete the armed layer · Esc = stop · Ctrl/Cmd + S / Shift+S / O / N / E = save / save as / open / new / export

**If takes sound late or early:** RiffForge already corrects for the latency your driver reports. If takes still sound a bit off against the drums, adjust **Extra offset** in Settings (positive if late, negative if early).

### Re-amping
Every take you record keeps your **dry guitar**: the signal as it came in, before the AMP RACK and PLUGINS. So a take's tone isn't final; you can change it any time, like re-amping in a studio.

On **AMP RACK**, the **RE-AMP** strip along the bottom does it:
1. Pick a layer of this riff (or all of them).
2. Press **HEAR IT**. The riff loops, and that layer plays its dry guitar through the AMP RACK and PLUGINS live, instead of its take. Change amps, captures, IRs and effects while it plays.
3. Press **PRINT TONE** to make that the take's tone. **+ PLUGINS** decides whether the PLUGINS chain is included. The riff's end runs into its start, so reverb and delay tails loop round as they do when it plays. **Undo** brings back the take before.

The dry guitar is kept with the new take, so you can re-amp it again and again. It's saved in the song (as mono FLAC, so songs grow by about half again). Takes recorded before 2.2 don't have a dry guitar, so they can't be re-amped.

### Comping and punch-in
**Take comping** builds one layer from the best parts of several takes. Record a few takes, for example with **TAKES: LOOP**. Then right-click the layer and choose **Comp takes...**. Its takes appear stacked: the layer's own, then its loop takes, then the riff's other layers.
- Click or drag across a take to use it there, snapped to **bars**, **beats** or **8ths**. The **COMP** lane at the top shows which take plays where.
- You hear the comp on the layer straight away. **PLAY** loops the riff.
- **KEEP** keeps the comp (clicking outside does too), and **CANCEL** puts the layer back. **Undo** works afterwards too.
- Where one take hands over to the next, RiffForge crossfades them over 10 ms, so there are no clicks. The dry guitars are joined the same way, so a comp can be re-amped.
- The comp remembers its pieces and the song keeps the takes they come from, so you can open **Comp takes...** again later and change it, even after deleting the extra take layers.

**Punch-in** re-records just part of a layer. Drag across the tape above the layers to mark the beats (they turn red), arm the layer and record. RiffForge plays the riff from the start (after your LEAD IN). You hear the layer's take until the red beats, then only yourself, then the take again. Only the red beats are replaced, with the same crossfades. The whole pass is kept, so **Comp takes...** can move or widen the punch afterwards. Click the tape to clear the punch-in. On an empty layer, recording takes the whole riff.

### Foot switch
Record and play hands-free. Under **SETTINGS → Foot switch**, **SET UP...** opens the foot switch window:
- **MIDI input:** the pedal or controller to listen to (all MIDI inputs at first).
- **LEARN:** press it next to an action, then press the pedal. The actions are record/stop, play/stop, stop, next riff, previous riff, arm the next layer, metronome, and mute/hear loop takes. Pedals can send CCs, notes or program changes. **X** forgets a pedal.
- **Latching pedal:** for pedals that send "on" with one press and "off" with the next, so both count.
- Out of the box, a keyboard's **sustain pedal** (CC 64) records and its **soft pedal** (CC 67) plays and stops. The window shows the last message it heard, to help with setup.

Your pedals are remembered for every song. Pedals that act like a **computer keyboard** (page turners and the like) need no setup: Space plays and stops, R records, and the arrow keys or Page Up/Down switch riffs.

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
3. Click **GET** to download a tone into your library (RiffForge picks the NAM2 standard size when there is one), then **USE AS AMP** or **USE AS CAB**. **MORE ON TONE3000...** opens TONE3000's full catalogue in your browser; pick a tone there and it's sent back to RiffForge.

Every downloaded tone keeps its creator's name, its licence and a link to its TONE3000 page, shown in the Tones window. Tones are only downloaded when you ask, and they're the creators' work under their own licences, not part of RiffForge. RiffForge only ever holds TONE3000's public app key; your sign-in stays between you and TONE3000, and **Sign out** forgets it.

### Amp Rack effects
The gate, chorus, delay and reverb on **AMP RACK** each have a **TYPE** list. The first is the one RiffForge always had, so older songs sound the same.

| Effect | Types |
|---|---|
| Gate | **Classic**; **Soft** (fades out gently); **Tight** (snaps shut between notes, for fast metal riffs); **Tone** (the highs fade before the lows, like a real amp dying away) |
| Chorus | **Classic**; **Ensemble** (several voices: rich and wide); **Stereo** (lush and smooth); **Vibrato** (the pitch wobbles, Uni-Vibe style); **Flanger** (the jet-plane swoosh) |
| Delay | **Digital**; **Ping-Pong** (echoes bounce left and right); **Tape** (warm, wobbly repeats that wear away); **Doubler** (two slightly detuned echoes, left and right) |
| Reverb | **Room**; **Plate** (bright studio plate); **Hall** (made for guitar); **Chamber** (warm echo chamber); **Spring** (the amp spring, for surf and clean tones); **Cloud** (huge, shimmering ambience for swells and pads) |

The knobs keep their jobs whichever type you pick (the delay's TIME and SYNC set the echo time, a reverb's SIZE sets how long it rings). Each riff keeps its own types. Most of the new types are [Airwindows](https://www.airwindows.com) effects by Chris Johnson, and Cloud is the [Cloud Seed](https://github.com/GhostNoteAudio/CloudSeedCore) reverb by Ghost Note Audio. Both are open source, built into RiffForge; nothing to install. The factory presets use some of them: Clean Sparkle (Ensemble, Plate), Blues Crunch (Spring), Modern Metal (Tight gate), Soaring Lead (Tape, Hall) and Ambient Swells (Stereo chorus, Ping-Pong, Cloud).

### Drum patterns
Open **PATTERN** on **VIRTUAL DRUMMER** and pick a genre: **Rock, Metal, Punk, Blues, Jazz, Country, Funk, Pop, Soul & R&B, Hip-Hop, Reggae, Latin, World** or **Dance**. Each genre lists the patterns that fit the riff's time signature, with the tempo they were played at.

- **Real drummers' grooves.** About 180 come from the [Groove MIDI Dataset](https://magenta.tensorflow.org/datasets/groove) by Google Magenta: professional drummers playing along to a click on an electronic kit. RiffForge turned each performance into a loop of its main groove (1, 2 or 4 bars), leaving out the fills, and kept the feel: accents, quiet ghost notes, and swing or shuffle where they played it.
- **RiffForge's own** patterns fill in the rest, including all 32 Metal ones, the D-beat, train beats, waltzes and the styles from earlier versions. Metal covers heavy metal and NWOBHM gallops (and reverse gallops), power metal and speed-metal double kick, thrash beats and skanks, doom and sludge (a crawl, a shuffle and a doom waltz), death and black metal blasts (blast, hammer, bomb and black-metal blasts, one with a tom fill), groove metal, nu metal, metalcore, breakdowns (chug and tom), djent (including a 3-over-4 kick pattern), tribal toms, a metal waltz in 3/4 and prog metal in 5/4 and 7/4.
- **Import your own:** **IMPORT MIDI...** (or **Import MIDI patterns...** in the PATTERN list) reads `.mid` files with General MIDI drum notes, the kind drum plugins, DAWs and MIDI groove packs export. RiffForge finds the main groove (leaving out a silent lead-in and the fills), works out the swing, and asks which genre to put it in. Your patterns are in **My Patterns** as well as their genre. Notes that aren't drums the Virtual Drummer plays (cowbell, tambourine...) are skipped, and it says how many.
- **Save this pattern to My Patterns...** keeps the riff's drum part (after your edits) for use in any song, and **Export this pattern as MIDI...** writes it as a General MIDI drum file for other apps.
- **INTENSITY** sets how hard the drummer plays the riff, without changing the pattern. In the middle it plays as written. Turn it down and the drummer plays softer and simpler: no ghost notes, 8ths instead of 16ths on the hats, closed instead of open hats, and eventually no toms. Turn it up and they play harder and busier: accents on the beat, quarter-note hats filled in to 8ths, and a crash on every bar. Each riff has its own, so a verse can sit back and the chorus can push.
- **ROOM** (above the step grid) is the room the drums are played in, for the whole song: **Dry**, **Drum Booth**, **Bedroom**, **Studio Live Room**, **Garage**, **Basement**, **Club**, **Concert Hall** or **Arena**. Drums sound as much like the room as the kit: a garage rings and flutters off the concrete, a booth is tight and close, a hall blooms. The slider sets how much of the room you hear. New songs start in the studio live room; songs made before 1.9.5 stay dry until you pick one. The rooms are made by RiffForge (no downloads), and they're in exported songs and the drum stem. A drum plugin keeps its own rooms instead.
- **Editing:** click a step for a hit, again for an accent, and again to clear it. Right-click (or Option/Alt-click) for a ghost note. Drag along a row to paint. **1 BAR / 2 BARS / 4 BARS** sets how long the pattern is before it repeats; **RESET PATTERN** puts it back as it came.
- **WHOLE RIFF** makes the part as long as the riff (up to 64 bars), so it can change anywhere: a fill in bar 8, a different groove for the last 4 bars. The step editor shows 4 bars at a time; the arrows above the drum names turn the page, and it follows the playhead while it plays. If you make the riff longer, the extra bars repeat the part's last 4; shorter cuts it. Picking a pattern goes back to a looping one.

A riff keeps its own copy of its pattern, so songs sound the same on a computer that doesn't have your imported patterns.

### AI Drummer
Record a riff, open **VIRTUAL DRUMMER** and press **AI DRUMMER...**. The drummer listens to what you played and writes a drum part that follows it: kicks with your riff's accents, a backbeat, hats or ride keeping time. It's a normal pattern afterwards, so you can edit it, save it to My Patterns or export it as MIDI.

- **LISTEN TO** picks which layer it follows (or all of them together).
- **VARIATION** goes from **STEADY** (a solid groove that sits on the riff) to **ADVENTUROUS** (busier, more surprising ideas).
- **WRITE DRUMS** writes a part; press it again (**TRY ANOTHER**) for a different idea. **Undo** brings back the one before.

It runs on your computer, with no account and nothing sent anywhere. The first time, it downloads its model (16 MB) from Google Magenta; RiffForge checks the files before installing them. How it works: RiffForge finds where your notes start (in a busy riff, the accented ones), and Magenta's **Drumify** model (GrooVAE "tap2drum", trained on the same Groove MIDI Dataset as the drum patterns) turns that rhythm into a groove. It writes several takes and keeps the one that fits your riff best. If the model leaves a bar without a backbeat or a kick (it can on very syncopated riffs), RiffForge adds them. It works with any time signature, but the model learned on 4/4, so that's where it shines. Parts are up to 4 bars; a longer riff gets a part for its first 4 bars, looped.

### Virtual Bassist
Record a riff, open **VIRTUAL BASSIST** and press **WRITE BASS LINE**. The bassist listens to what you played and writes a bass line that follows it. Press it again (**TRY ANOTHER**) for another idea, and **Undo** brings back the one before. Each riff has its own bass line, and its own **Bass** lane under the drums in **LAYERS** (with mute, solo and volume).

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
2. In RiffForge, click **OPEN** (or **Open project...** in the start window) and choose the `.rws` file. You can also drag it onto the RiffForge window.
3. Wait a moment while RiffForge reads the takes. A song with a bounce takes a few seconds more while its drums are worked out.
4. A summary shows what came across and anything that works a little differently. Click **Save now** to keep it as a RiffForge song (your RiffWorks file isn't changed), or **Later** to look around first.
5. Press play. Check each riff's **RIFF NOTES** to see where its drums came from, and the **VIRTUAL DRUMMER** tab to change them.

A progress window shows what it's doing while it works (a few seconds for a song with a bounce), and **Cancel** stops it.

**Lots of songs?** Click **IMPORT A FOLDER OF RIFFWORKS SONGS...** in the start window, or drop the folder onto the RiffForge window. Every `.rws` in it (and in its subfolders) is saved as a RiffForge song in RiffForge's projects folder, under *From RiffWorks*, with one summary at the end and one import log for them all.

**Riffs on their own.** RiffWorks could also export a single riff (`.rwr`). OPEN one to get a song with just that riff, or use **IMPORT** in the riff bank to add it to the song you have open (that works for `.rws` songs too, if you only want some of their riffs).

![The summary after importing a RiffWorks song](docs/screenshots/riffworks-import.png)

![An imported RiffWorks song: its riffs, layers and timeline, with notes saying where the drums came from](docs/screenshots/riffworks-song.png)

What comes across exactly:
- every riff, with its name, tempo, length in bars, time signature and notes (riffs at different tempos in one song too)
- every layer's take (16-bit and 32-bit), with its volume, pan, mute and solo. Layer 1 of each riff becomes RiffForge's layer 1, and so on, named from RiffWorks' layer icons ("Rhythm Guitar")
- duplicated riffs, and the song timeline (a block that plays a riff twice becomes a block with 2 repeats)

**The drums.** RiffWorks doesn't save InstantDrummer's audio in a song, only which drummer and part played and how hard. So:
- If the song has a **bounce of the whole song** (made with Mix To Riff), the drums are in it. RiffForge rebuilds the guitars from the layers, takes them out of the bounce, and transcribes what's left (kick, snare, toms, hi-hats, ride and crashes) into each riff's Virtual Drummer part, as it was played: a **WHOLE RIFF** part, every bar of it, fills included. When a riff is played several times in the song, its part is the pass most like the others. The drums play as loud, next to the guitars, as they were in the bounce.
- Otherwise each riff gets a RiffForge pattern in the same style: a metal drummer gets a metal pattern, a chorus part plays a little harder than a verse. Sessions whose style isn't in their name (Heavy Core Too, Snappy Shuffle, Lonnie Wilson's...) are matched from the genres Sonoma listed for them. InstantDrummer's volume comes across, but the drums are never more than 6 dB under the guitars. A count-in part leaves the drummer off.

Imported songs are balanced and given headroom: stacked RiffWorks takes are often recorded hot, so the whole song is turned down together (keeping the balance) until nothing clips.

Want a different fill when a riff comes round again? **DUPLICATE** the riff in the riff bank, change the fill in the copy, and put the copy in the song where you want it. Copies share their takes, so the song file doesn't grow.

Each riff's notes say which InstantDrummer part it had, so you can pick another pattern or use the AI Drummer.

![Drums transcribed from a RiffWorks bounce in the Virtual Drummer](docs/screenshots/riffworks-drums.png)

Some things work a little differently. RiffWorks' own effect settings aren't in the file, but your takes were recorded with the tone you heard, so they sound as they did. Riffs over 64 bars are split into parts, and song blocks that started partway into a riff start at its beginning. A list of anything like this appears when the import finishes.

**If something doesn't import right,** click **Save import log** in the summary when the import finishes. It puts a text file on your Desktop with everything RiffForge read from the song (settings and file names, no audio). Send it with a bug report on Discord or GitHub. With the diagnostic log on (**SETTINGS**), imports are written to it too.

RiffForge only reads what's in your song file. It doesn't use or copy InstantDrummer's library.

## Project files
`.riffforge` files are zip archives containing `project.json` plus each take as 24-bit stereo FLAC (and its dry guitar, for re-amping, as mono FLAC), so they're small and portable. A comped take's pieces are listed in `project.json`, and the takes they come from are kept in the file. Plugin settings are saved inside the project. If a project uses a plugin that isn't installed on the current computer, RiffForge tells you which one is missing and keeps going without it.

## Tests
```bash
cmake -S . -B build -DRIFFFORGE_TESTS=ON
cmake --build build --config Release --target RiffForgeTests
build/RiffForgeTests_artefacts/Release/RiffForgeTests
```
The tests are headless. They cover song and stem rendering, every one of RiffForge's own drum patterns, the pattern library, importing MIDI drum grooves (played, swung, too long, and files that can't be used), odd time signatures, every amp preset staying within full scale, and save/load (including Share Riff files and Electron-version files). They play NAM and NAM2 captures at 48 and 44.1 kHz, run the Amp Rack with a capture into an IR cab, check every path through the rack has the same latency, and read canned TONE3000 answers (sign-in links, PKCE, tone lists, model choice). They also check the live record path against a simulated audio device, to confirm latency compensation lands a note exactly on the beat, including in every take of a loop recording, that MUTE can be flipped mid-session, and that each take's dry guitar lines up with it. They check re-amping (HEAR IT live and in time, PRINT TONE lined up, with tails carried round the loop), comping (splitting and merging pieces, equal-power crossfades, saving the takes a comp uses), punch-in (the take plays on outside the punch range), foot switch presses, latching pedals and learning, and RiffWorks imports (made-up .rws songs: takes read sample for sample, mix, long riffs split, the timeline, InstantDrummer styles, levels and headroom, riffs exported on their own, and drums transcribed exactly from a bounce with guitars in it, as a whole riff and as loud as they were), and WHOLE RIFF drum parts (following the riff's length, and saving parts longer than 8 bars). They install a small SFZ drum kit to check downloadable kits (unpacking, playing, choke groups, deleting, and falling back to Black Pearl). Finally, they build a small real VST3 plugin and use it to check that RiffForge can scan, load, process audio through, bypass, and save and restore a plugin.

## Code layout
```
Source/Main.cpp           App + window
Source/MainComponent.*    SONG / RIFFS / RIFF RECORDER / INPUT-MONITOR layout, file commands, export
Source/Panels.*           Amp Rack, Plugins, Virtual Drummer, Tuner, Settings
Source/Lanes.*            Layer lanes, waveforms, playhead
Source/Comp*.*            Take comping: building a take from pieces of others, and the COMP TAKES window
Source/FootSwitch.*       MIDI foot switches: learning pedals and firing actions
Source/Diagnostics.*      The diagnostic log (SETTINGS > Troubleshooting)
Source/SongViews.*        Song timeline (drag & drop), riff bank grid, riff tape, chrome transport buttons
Source/Engine.*           Audio device callback, plugin graph, transport, recorder, offline renderer
Source/AmpRack.*          The Amp Rack processor (classic amps, NAM captures, IR cabs, effects) and presets
Source/RackEffects.*      The Amp Rack's other gate, chorus, delay and reverb types
Source/AiDrummer*.*       The AI Drummer: hearing a riff's rhythm, the Drumify model, its pop-up
Source/VirtualBassist.*   The Virtual Bassist: hearing a riff's notes and chords, writing bass lines
Source/Bass*.*            The bass sounds (built in and downloaded) and the VIRTUAL BASSIST tab
Tools/basses/             Makes the built-in Growlybass Lite from Growlybass
ThirdParty/               Airwindows effects and the Cloud Seed reverb (MIT)
Source/NamAmp.*           Plays NAM captures (A1 and A2), resampling when the device isn't at the capture's rate
Source/ToneLibrary.*      Your NAM captures and IRs, with where they came from
Source/Tone3000.*         TONE3000 sign-in (OAuth with PKCE), browsing and downloads
Source/ToneBrowser.*      The Tones window
Source/AppLinks.*         riffforge:// links (TONE3000 sends you back to RiffForge with one)
Source/Http.*             Small HTTPS client
Source/Drums.*            Sampled-kit voices and the classic synthesized kit
Source/DrumPatterns.*     The drum pattern library, and reading and writing MIDI drum files
Source/DrumRoom.*         The rooms the Virtual Drummer plays in (made impulse responses, convolution)
Tools/MakePatterns.cpp    Makes Resources/Patterns/groove.json from the Groove MIDI Dataset
Tools/kits/               Converts the two metal kits to SFZ (SoundFont and DrumGizmo to SFZ)
Source/SampleKit.*        Reads the built-in SFZ drum kits
Source/SfzKit.*           Plays downloaded drum kits through sfizz
Source/KitLibrary.*       The downloadable kit catalogue: download, unpack, check and delete
Source/KitManager.*       The Drum Kits window
Source/PluginScanner.*    Scans plugins in a separate helper process
Source/Ambient*.*         The animated theme backgrounds
Source/Project.*          Data model and .riffforge file format
Source/RiffWorks.*        Opening RiffWorks songs (.rws)
Source/DrumTranscriber.*  Drum audio to Virtual Drummer hits (for RiffWorks bounces)
Source/Widgets.h          Hardware skin: brushed panels, screws, chrome knobs, keycaps, LCDs, VU + LED meters
Tests/                    Headless engine tests + a tiny VST3 used to test hosting
```

## License
RiffForge is free software, released under the **GNU Affero General Public License v3.0 or later** (AGPL-3.0-or-later). You can use, study, share and modify it. If you distribute modified versions, they must stay open source under the same licence. See [LICENSE](LICENSE).

RiffForge is built on [JUCE](https://juce.com), which is used under its AGPLv3 open-source option. The repository downloads JUCE at build time and doesn't bundle it. Windows builds include code from Steinberg's ASIO SDK, which comes with JUCE and is used under its GPLv3 option.

**Bundled libraries:** [shine](https://github.com/toots/shine) MP3 encoder (LGPL-2.0), [libopus](https://github.com/xiph/opus) and [libopusenc](https://github.com/xiph/libopusenc) (BSD), and the [sfizz](https://github.com/sfztools/sfizz) SFZ player (BSD-2-Clause; the build makes one small change so exports wait for every sample to load, see [cmake/Sfizz.cmake](cmake/Sfizz.cmake)) with the libraries it includes (permissive licences; see its repository). All are downloaded at build time. AAC/M4A uses the encoder built into Windows (Media Foundation) and macOS (AudioToolbox).

**Effects:** the Amp Rack's Airwindows effects (SoftGate, DigitalBlack, Gatelope, ChorusEnsemble, StereoChorus, Vibrato, TapeDelay2, Doublelay, kPlateA, kGuitarHall2, Chamber2) are by Chris Johnson ([airwindows.com](https://www.airwindows.com), MIT), in the [airwin2rack](https://github.com/baconpaul/airwin2rack) form by Paul Walker and contributors (MIT). The Cloud reverb is the [Cloud Seed core](https://github.com/GhostNoteAudio/CloudSeedCore) by Ghost Note Audio (MIT); RiffForge isn't made by Ghost Note Audio. Both are in [ThirdParty](ThirdParty) with their licences.

**Amp modeling:** NAM captures are played by [NeuralAmpModelerCore](https://github.com/sdatkinson/NeuralAmpModelerCore) by Steven Atkinson (MIT), with [Eigen](https://eigen.tuxfamily.org) (MPL-2.0) and [nlohmann/json](https://github.com/nlohmann/json) (MIT). They're downloaded at build time. The example capture that comes with RiffForge is NeuralAmpModelerCore's own example model (MIT), in [Resources/Tones](Resources/Tones) with its licence.

**TONE3000:** tones from [TONE3000](https://www.tone3000.com) are downloaded only when you ask, and stay under their creators' licences. RiffForge is an independent app that uses TONE3000's API. The TONE3000 logo and T3K mark in [Resources/TONE3000](Resources/TONE3000) are TONE3000's, used to credit them as their API guidelines ask; they aren't covered by RiffForge's licence.

**Virtual Bassist:** its basses are by **Karoryfer Samples** (Karoryfer Lecolds): [Growlybass](https://github.com/sfzinstruments/karoryfer.growlybass) and [Black And Blue Basses](https://github.com/sfzinstruments/karoryfer.black-and-blue-basses), released as CC0 1.0 (public domain). Growlybass Lite, built into RiffForge, is a trimmed Growlybass made by [Tools/basses/make_growlybass_lite.py](Tools/basses/make_growlybass_lite.py), in [Resources/Basses/Growlybass-Lite](Resources/Basses/Growlybass-Lite) with its licence. RiffForge isn't made by Karoryfer Samples.

**AI Drummer:** the model is Drumify (GrooVAE tap2drum, 2 bars) by Google Magenta (Gillick et al., "Learning to Groove with Inverse Sequence Transformations", ICML 2019), released under the [Apache License 2.0](https://github.com/magenta/magenta-js/blob/master/LICENSE). It isn't shipped with RiffForge: it's downloaded from Magenta's servers the first time you use the AI Drummer. RiffForge's own code runs it ([Source/AiDrummer.cpp](Source/AiDrummer.cpp)); RiffForge isn't made by Google.

**Drum patterns:** the grooves marked "Groove MIDI Dataset" are from the [Groove MIDI Dataset](https://magenta.tensorflow.org/datasets/groove) by Google Magenta (Gillick et al., "Learning to Groove with Inverse Sequence Transformations", 2019), made available by Google LLC under [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). RiffForge changed them: it quantised each performance and cut it into a loop ([Tools/MakePatterns.cpp](Tools/MakePatterns.cpp)). They're in [Resources/Patterns](Resources/Patterns) with the licence. RiffForge's own patterns are part of RiffForge.

**Drum samples:** The Black Pearl and Red Zeppelin kits are the [AVL Drumkits](http://www.bandshed.net/avldrumkits/) by **Glen MacArthur**, licensed [CC BY-SA 3.0](https://creativecommons.org/licenses/by-sa/3.0/). They're bundled unmodified (a subset of the kit pieces) in [Resources/Kits/AVL-Drumkits](Resources/Kits/AVL-Drumkits), which also holds the licence. The samples stay under their own licence, not RiffForge's. Music you make with them is yours, and needs no credit.

The **downloadable kits** aren't part of RiffForge's source code. RiffForge downloads the first three from their authors' repositories, and the two metal kits from its own drum-kits pre-release (converted, as described in [Downloadable drum kits](#downloadable-drum-kits)); they all stay under their own licences, listed there. RiffForge changes one line of the Salamander Drumkit's kit file after downloading it, so it finds its samples folder. **If you release music made with the Black Freitag Kit or the Crocell Kit, credit them**, as their authors ask: for example "Drum samples: The Black Freitag Rock and Metal Kit by The Maledict (CC BY 4.0)" or "Drum samples: CrocellKit by DrumGizmo.org (CC BY 4.0)". The DrumGizmo kits (Muldjord, DRS and Crocell) ask for "Drum samples provided by DrumGizmo.org" in your album credits.

**Trademarks:** RiffForge is an independent project. It isn't affiliated with, endorsed by, or connected to Sonoma Wire Works. RiffWorks, InstantDrummer and RiffWorld are trademarks of their respective owners and are mentioned here only to describe this project's inspiration. VST and ASIO are trademarks of Steinberg Media Technologies GmbH. Audio Units is a trademark of Apple Inc.

## Contributing
Questions or ideas before you start? Ask on the [Discord](https://discord.gg/MGCbetZPn8).

Bug reports, ideas and pull requests are welcome. See [CONTRIBUTING.md](CONTRIBUTING.md).

## Limitations and ideas for next steps
- VST2 plugins aren't supported (Steinberg no longer distributes the VST2 SDK). Most current plugins ship as VST3.
- The PLUGINS chain is for audio effects, and is the same for the whole song. Instrument plugins can play the Virtual Drummer's drums (see [Drum plugins](#drum-plugins)).
- Takes don't time-stretch when you change tempo.
- Possible additions: per-layer plugin inserts, importing audio files onto a layer, time-stretching takes.
