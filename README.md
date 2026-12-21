# NAM Evo

Guitar and bass amp/cabinet modeling plugin (**VST3**, **CLAP**, **LV2**, and **Standalone**) built on [namturbo](https://github.com/MihirShrivastav/nam-runtime-x86-turbo) (`v1.4.0`), an AVX2/FMA runtime for Neural Amp Modeler (NAM) A2, Linear, Sequential, and multichannel stereo models.

![NAM Evo — Dual Stereo Split Signal Chain](docs/screenshots/hero_stereo_chain.png)

## Overview

NAM Evo is the reference plugin built to exercise and showcase [namturbo](https://github.com/MihirShrivastav/nam-runtime-x86-turbo) in a real DAW and standalone guitar rig. It combines the `namturbo` A2 inference engine (A2-Full, A2-Lite, Linear, Sequential, native stereo/multichannel, adaptive switching, live 2x/4x phase-interleaved oversampling, gapless model swaps, and idle silence fast-path) with a modular signal chain, zero-latency FFT impulse response convolution, DI-sidechain noise gating, automatic delay compensation, and loudness normalization.

The DSP engine (`Source/core/`) is pure C++20 with no JUCE dependency, linking only against `namturbo::namturbo`. The audio thread performs no allocation, deallocation, locking, or file I/O.

## Screenshots

| TONE3000 Cloud Browser & `Tone2Vec` Search by Audio | Local Files Browser |
|---|---|
| ![TONE3000 Cloud Browser](docs/screenshots/t3k_browser.png) | ![Local Files Browser](docs/screenshots/local_browser.png) |

| True Stereo L/R Signal Chain & Output Mixer |
|---|
| ![True Stereo Output Mixer](docs/screenshots/stereo_mixer.png) |

## Download & Install

Prebuilt **Windows x64** and **Linux x64** binaries are published on the [Releases](https://github.com/MihirShrivastav/nam-evo-plugin/releases/latest) page:

### Windows x64 *(statically linked against MSVC runtime — no VC++ Redistributable required)*
| Package | Contents | Install |
|---|---|---|
| `NAM-Evo-vX.Y.Z-Windows-x64-Setup.exe` | VST3 + CLAP + Standalone installer | Run the installer and select VST3, CLAP, Standalone, or all three. |
| `NAM-Evo-vX.Y.Z-Windows-x64-VST3.zip` | Portable `NAM Evo.vst3` | Unzip `NAM Evo.vst3` into `C:\Program Files\Common Files\VST3\` and rescan in your DAW. |
| `NAM-Evo-vX.Y.Z-Windows-x64-CLAP.zip` | Portable `NAM Evo.clap` | Unzip `NAM Evo.clap` into `C:\Program Files\Common Files\CLAP\` and rescan in your DAW. |
| `NAM-Evo-vX.Y.Z-Windows-x64-Standalone.zip` | Portable `NAM Evo.exe` | Unzip and run `NAM Evo.exe` directly (supports ASIO, WASAPI, DirectSound). |

### Linux x64 *(Ubuntu 22.04+ / Debian 12+ / Arch / Fedora — glibc 2.35+)*
| Package | Contents | Install |
|---|---|---|
| `NAM-Evo-vX.Y.Z-Linux-x64-VST3.tar.gz` | Portable `NAM Evo.vst3` | Extract `NAM Evo.vst3` into `~/.vst3/` and rescan in your DAW. |
| `NAM-Evo-vX.Y.Z-Linux-x64-CLAP.tar.gz` | Portable `NAM Evo.clap` | Extract `NAM Evo.clap` into `~/.clap/` and rescan in REAPER, Bitwig, or Carla. |
| `NAM-Evo-vX.Y.Z-Linux-x64-LV2.tar.gz` | Portable `NAM Evo.lv2` | Extract `NAM Evo.lv2` into `~/.lv2/` and rescan in Ardour, Carla, or any LV2 host. |
| `NAM-Evo-vX.Y.Z-Linux-x64-Standalone.tar.gz` | Portable `NAM Evo` | Extract and run `./NAM Evo` (supports PipeWire-JACK, JACK, and ALSA). |

> **Ableton Live HiDPI note (Windows):** Ableton enables *Auto-Scale Plugin Window* by default on newly scanned VST3 plugins, which stretches the UI with bitmap scaling on 125%–150% laptop displays. Right-click **NAM Evo** in Ableton's plugin browser, uncheck **Auto-Scale Plugin Window**, and reopen the plugin window for native HiDPI vector rendering.

## Features

- **TONE3000 Cloud Integration & `Tone2Vec` Search by Audio.** Built-in visual browser powered by the TONE3000 API v1 with 1-click OAuth 2.0 + PKCE sign-in, cached thumbnails, multi-page search, **Trending / Top (Most Downloaded) / Latest / Favorites** sorting, gear-type filtering, hover **Favorite** & **Pack Info** (with creator descriptions), and `< >` stepping through captures inside multi-capture packs. Includes **Tone2Vec** audio similarity search: upload any `.wav` (**Match WAV**), record up to 10 seconds directly from your live input (**Rec Clip**), or click **Find Similar** on any tone card to discover sonically matching captures ranked with **`XX% Match`** badges.
- **Unified Full-Canvas Browser (`Local Files` ↔ `TONE3000`).** Every NAM and IR block features a tactile **Active Model Card** displaying source (`Local` / `TONE3000`), gear type icon, capture name, pack title, and `@creator`. Clicking the card opens a block-scoped full-canvas browser with a 2-pane **Local Files** folder tree on the left and live search + file list on the right, plus a 1-click header toggle to **TONE3000**.
- **NAM Block (`namturbo` v1.3.0).** Loads NAM **A2-Full**, **A2-Lite** (plain or slimmable), **Linear** (AVX2 FIR + zero-latency partitioned FFT), **Sequential** composite chains, and native **1->2 / 2->2 stereo** models asynchronously on a background worker thread with gapless cross-faded swaps. Supports live **1x / 2x / 4x** phase-interleaved oversampling, **Full / Lite / Auto** quality modes, pre-amp Tight HPF, a 3-band EQ (Post default, toggleable to Pre), and click-free per-block **Mute** on the Level card.
- **IR Block.** Zero-latency partitioned FFT cabinet impulse response convolver (`.wav`), with High-Pass and Low-Pass filters, Polarity Invert (`Ø`), `0–5 ms` micro-delay, Wet/Dry Mix, Level, and click-free per-block **Mute**.
- **Gate Block.** Placeable anywhere in the chain with **DI Key** sidechaining (keys off the clean pre-amp DI even when placed post-amp). Includes a 2-knob **Simple** mode (`Threshold`, `Release`, `Tight | Natural` feel) that clamps closed output to exact `+0.0f` to engage `namturbo`'s idle silence fast-path, plus a 4-band phase-compensated LR4 **Multiband** denoiser with **Learn Noise Floor**.
- **Modular Signal Chain & Stereo Output Mixer.**
  - **Mono Multi-Split:** Up to 3 sequential non-overlapping parallel splits (Y-Split or LR4 Crossover) across a 6-column chain, with draggable `S` / `M` junction handles.
  - **True 4-Row Stereo:** Independent Left and Right signal chains, each supporting its own parallel split branch, dedicated **Stereo Input Trim** (`In Trim L` / `In Trim R` with a **`Link`** toggle), and a **Stereo Output Mixer** (`Level L` / `Level R` with `M` / `S`, 1-click 400 ms RMS **`Match L/R`** auto-leveling, **`Copy L -> R`**, Mid/Side **`Width`** `0%–150%`, and **`Inv R`** polarity invert).
  - **Automatic PDC & Phase Alignment:** Every parallel branch and stereo lane is sample-accurately delay-compensated for oversampling and block latency. Includes a live Phase Correlation Meter and one-click **Auto Phase Align** (sub-millisecond cross-correlation + polarity detection).
- **Calibration, Dual-Mode Metering & Safety.** Interface input calibration (`dBu`), switchable **`LUFS | dB`** metering (BS.1770-4 Momentary / Short-Term / Integrated LUFS or Peak L / Peak R / RMS dBFS), smooth **Green → Yellow → Orange → Red** gradient level bars, optional **Auto LUFS** normalization, adjustable **Safety Limiter** ceiling (`-12.0` to `0.0 dB`), **Input Mute**, synced **Master Output Mute**, chromatic YIN **Tuner**, and instant **A / B** rig comparison.
- **Presets & Real-Time Resource Monitor.** Folder-backed `.namevo` JSON Preset Browser (`%APPDATA%\NAM Evo\Presets\`) with portable relative asset paths, inline **Save As**, **`+ Folder`**, **Import**, and 4 starting templates — plus a live Resource Monitor showing audio CPU load (p50 / p99), block execution time vs. deadline budget, total PDC latency, XRuns, and `namturbo` idle gate fast-path status.

## Architecture

| Directory | Role |
|---|---|
| `Source/core/` | Pure C++20, JUCE-free DSP engine (`SignalGraph`, `NamBlock`, `IrConvolver`, `IrBlock`, `NoiseGate`, `PhaseAligner`, `Calibration`, `Metering`, `SafetyLimiter`, `Tuner`, `ResourceMonitor`, `RigEngine`). Links only against `namturbo::namturbo`. |
| `Source/plugin/` | JUCE 9 `AudioProcessor` wrapper, APVTS parameter layout, background `WorkerThread`, `AssetLibrary`, versioned JSON `PresetManager`, and `PluginEditor`. |
| `Source/ui/` | Direct-drawn borderless vector UI (`Layout`, `Palette`, `Painter`, `KnobLogic`) using embedded SIL OFL **Chakra Petch** fonts. |
| `Tests/` | Standalone unit tests (`nam_evo_core_tests`, `nam_evo_ui_tests`, `nam_evo_plugin_smoke`) and headless PNG snapshot renderer (`nam_evo_ui_snapshot`). |
| `installer/` | Inno Setup 6 script (`NAM-Evo.iss`) used by CI to build the Windows x64 installer. |

See [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) for the full technical design.

## Building from source

```powershell
cmake -S . -B build -DNAMEVO_WERROR=ON
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
```

By default, CMake checks for sibling `../nam-runtime-x86-turbo` and `../VST Plugins/JUCE` checkouts and falls back to `FetchContent` (`namturbo v1.3.0`, `JUCE 9.0.4`) when they are not present. Override with `-DNAMTURBO_DIR=...` or `-DJUCE_DIR=...`.

Build outputs (Release):
- VST3: `build/NAMEvo_artefacts/Release/VST3/NAM Evo.vst3`
- Standalone: `build/NAMEvo_artefacts/Release/Standalone/NAM Evo.exe`

## Requirements

| | |
|---|---|
| Processor | x86-64 with AVX2 and FMA (Intel Haswell or newer, AMD Excavator / Zen or newer) |
| Operating system | Windows 10 / 11 (64-bit) for VST3 and Standalone; Linux (GCC 13+) for core engine and unit tests |
| Compiler | C++20: MSVC (Visual Studio 2022) or GCC 13+ |
| Build system | CMake 3.22 or newer |
| Models | NAM A2 models (A2-Full, A2-Lite, plain or slimmable), Linear FIR/FFT models, Sequential composite models, and native multichannel (stereo) models. Legacy A1 / WaveNet / LSTM models are not supported. |

## Limitations

- **A2, Linear, and Sequential models.** Inherits `namturbo`'s focus on modern NAM A2, Linear, and Sequential architectures; legacy A1 / WaveNet / LSTM captures are not supported.
- **x86-64 AVX2 + FMA only.** ARM and older non-AVX2 x86 CPUs are not supported.
- **Windows and Linux release binaries.** macOS bundles are not yet packaged in Releases.
- **Shared merge controls across multiple splits.** Simultaneous split segments currently share one `MergeParams` set; individual per-split merge/phase controls are planned for a future release.

## Acknowledgements

NAM Evo is powered by [namturbo](https://github.com/MihirShrivastav/nam-runtime-x86-turbo) and implements playback for the open `.nam` model format created by Steven Atkinson and the [Neural Amp Modeler](https://github.com/sdatkinson/neural-amp-modeler) community. Built with [JUCE](https://juce.com/) and the SIL OFL **Chakra Petch** typeface.

## License

See [LICENSE](LICENSE) (if present) and third-party notices in [namturbo](https://github.com/MihirShrivastav/nam-runtime-x86-turbo).
