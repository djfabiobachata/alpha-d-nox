# Alpha D-NOX

[🇮🇹 Italiano](README.md) | 🇬🇧 English

**Neural voice denoiser and restoration tool for old music recordings. VST3 (plus AU on Mac) for macOS (Apple Silicon + Intel) and Windows x64.**
Designed for FL Studio; it also works in DaVinci Resolve (Fairlight) and in any VST3 host, or any AU host on Mac.

![Alpha D-NOX - Voice](docs/screenshot.png)
![Alpha D-NOX - Music](docs/screenshot-music.png)

Alpha D-NOX separates the voice from the noise with a neural network ([DeepFilterNet3](https://github.com/Rikorose/DeepFilterNet)),
like high-end "AI" denoisers do. It removes hum, hiss, room noise, traffic, fans and air conditioning while keeping the voice
natural. A single knob, **D-NOX**, sets how much noise is removed.

**MUSIC** mode is built for old songs and recordings (vinyl, 78 rpm shellac, tape): it removes hiss, clicks and hum
**without removing the music**.

## Features

| Control | What it does |
|---|---|
| **SOURCE: VOICE / MUSIC** | *Voice*: neural network for spoken and sung voice. *Music*: restoration for old songs and recordings, which **keeps the music intact**. |
| **RESTORE: HISS / CLICK / HUM** | (Music only) removes background hiss, repairs clicks, pops and crackle, and removes 50/60 Hz mains hum (detected automatically). |
| **D-NOX** | Amount of reduction: 0% = none, 100% = maximum (the display shows the maximum reduction in dB). |
| **NATURAL / FOCUS** (Music: GENTLE / STRONG) | Character: *Natural/Gentle* is transparent; *Focus/Strong* removes more. |
| **BROADBAND / MULTIBAND** | Uniform reduction, or 5 bands (LOW, LOW-MID, MID, HI-MID, AIR) with adjustable crossovers (X1–X4). |
| **LISTEN: OUTPUT / NOISE** | Hear the result, or only the noise being removed. |
| **OUTPUT** | Output gain (-24 / +12 dB). |
| **BYPASS** | Bypass with compensated latency (no phase issues in the mix). |
| VU IN/OUT, NOISE REMOVED, SCOPE | Real-time levels, amount of reduction and voice/noise activity. |
| Presets | 13 factory presets: 8 for voice and 5 for music (Vinyl Restore, 78rpm Shellac, Old Tape Hiss, Crackle Only, Hum Remover). |

Technical details:
- 48 kHz neural engine with internal band-limited resampling: works at any sample rate (44.1–192 kHz), mono or stereo;
- fixed latency of about 40 ms, reported to the host, which compensates for it automatically;
- the reduction is applied sample-accurately, so partial D-NOX settings cause no comb filtering;
- CPU use (Voice mode) is about 4–8% of one core per channel. On mono material, even on a stereo track, the network runs only once. The interface is pre-rendered, so the meters cost very little;
- the model is embedded in the plugin: no external files, no internet connection;
- if the neural engine ever fails, the plugin passes the clean signal through instead of crashing the DAW.

## Download and installation

Download the zip for your system from the **[Releases](../../releases)** page (or, for the latest build, from **Actions → latest run → Artifacts**).

**macOS** (VST3 + Audio Unit)

The plugin is not signed with an Apple Developer certificate, so macOS shows *"Apple could not verify…"* with a *Move to Trash* button. Click **Done**, then:
1. Open Terminal, type `xattr -cr ` (with a trailing space), drag the `Alpha D-NOX` folder extracted from the zip into the window and press Return.
2. Double-click `install-macos.command` and enter your Mac password. The script installs to `/Library/Audio/Plug-Ins/VST3` and `/Library/Audio/Plug-Ins/Components`.
3. If the warning still appears, go to *System Settings → Privacy & Security* and click **Open Anyway**.
4. **FL Studio**: *Options → Manage plugins → Find more plugins*. **DaVinci Resolve**: restart it; the plugin is under *Fairlight → Effects → Audio FX*. If it is missing, check *Preferences → System → Audio Plugins*.

Removing the warning completely requires signing and notarizing the plugin with an Apple Developer account ($99/year). The build pipeline can be extended to do this automatically.

**Windows**
1. Copy the `Alpha D-NOX.vst3` folder to `C:\Program Files\Common Files\VST3`. Alternatively, right-click `install-windows.bat` and choose **Run as administrator**.
2. In FL Studio: *Options → Manage plugins → Find more plugins*.

## Stand-alone app

Alpha D-NOX also works **without a DAW**: on Mac the *Alpha D-NOX* app goes in Applications, on Windows there is `Alpha D-NOX.exe`. Below the plugin interface there is a file bar:

- **OPEN** (or drop a file onto the window): opens audio (WAV, AIFF, FLAC, MP3, OGG, M4A…) and **video** (MP4, MOV, MKV…). Video needs [ffmpeg](https://ffmpeg.org) (`brew install ffmpeg` / `winget install Gyan.FFmpeg`).
- **▶**: listen to the cleaned file; adjust the knobs while it plays and use BYPASS to compare with the original. Click the time bar to seek.
- **EXPORT**: saves the whole cleaned file with the current settings and never overwrites the original. Audio is saved as 24-bit WAV/FLAC/AIFF; a video keeps its format and the picture is copied untouched.
- **LIVE**: cleans the audio interface input in real time, for example a microphone, for streams or recordings. Use headphones to avoid feedback. Choose the device and inputs in *Options → Audio/MIDI Settings*.

![Alpha D-NOX - app](docs/screenshot-app.png)

## Command line, video and Claude Code

Besides the plugin there is **`dnox`**, the command line version with the same engine (`Alpha-D-NOX-CLI-*` zip in the releases). The zip also includes `dnox_video.py`, which cleans the audio of videos through ffmpeg without re-encoding the picture, and a **Claude Code skill**, so in an editing workflow you can just ask Claude "remove the background noise from this video".

```bash
dnox input.wav output.wav --preset "Podcast Clean"
python3 dnox_video.py interview.mp4 interview_clean.mp4 --source voice --amount 80
```

Full guide: [docs/INTEGRATION.md](docs/INTEGRATION.md#english).

## Building from source

The binaries are built automatically by GitHub Actions (`.github/workflows/build.yml`) on every push to `main`. The `vX.Y.Z` release is created or updated automatically from the version in `CMakeLists.txt`.

To build locally you need CMake ≥ 3.22, a C++17 compiler (Xcode or Visual Studio 2022) and Rust (`rustup`):

```bash
# macOS (universal)
rustup target add aarch64-apple-darwin x86_64-apple-darwin
cmake -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64"
cmake --build build --config Release

# Windows
cmake -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
```

The plugin is in `build/AlphaDNOX_artefacts/Release/VST3/` (and `AU/` on Mac). The `dnox_engine_tests` program checks latency,
alignment, absence of dropouts at every sample rate, the music restoration path and the noise reduction of the real network.

### Structure

```
native/dnox_df/     Rust wrapper (panic-safe C API) around DeepFilterNet3, model embedded
native/vendor/      tract-linalg 0.21.4 with Apple AMX kernels disabled (stability on Apple Silicon)
Source/dsp/         C++ engine: resampling, constant-latency FIFO, 5-band LR4 crossover,
                    music restoration (de-click, de-hum, STFT de-hiss)
Source/ui/          graphics (look & feel, VU, scope, LCD, terminal)
Source/             JUCE processor, parameters and presets, editor
tests/              engine tests
```

## Licenses

- Alpha D-NOX code: © Alpha Audio.
- [JUCE 8](https://juce.com) is available under the AGPLv3 or a commercial license. Personal use is fine. If you plan to **sell or distribute** the plugin as closed source, you need a suitable JUCE license (free below a revenue threshold: check the terms on juce.com).
- DeepFilterNet (code and model): MIT / Apache-2.0, © Hendrik Schröter.
- tract: MIT / Apache-2.0, © Sonos.
- Fonts: Black Ops One, Rajdhani, Share Tech Mono — SIL Open Font License (see `assets/fonts/`).
- VST is a trademark of Steinberg Media Technologies GmbH.
