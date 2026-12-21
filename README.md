# NAM Evo

Ultra-efficient guitar and bass amp/cabinet modeling plugin (**VST3**, **CLAP**, **LV2**, and **Standalone**) built on [namturbo](https://github.com/MihirShrivastav/nam-runtime-x86-turbo) (`v1.4.0`). Using a hand-tuned AVX2/FMA runtime, NAM Evo uses **3x–6x less CPU** than standard NAM Core-based plugins running equivalent **A2**, **Linear (IR/Reverb)**, **Sequential**, and **multichannel stereo** models — leaving enough headroom to run **2x–4x oversampling** for less CPU than standard NAM Core at 1x.

![NAM Evo — Dual Stereo Split Signal Chain](docs/screenshots/hero_stereo_chain.png)

## Why NAM Evo?

- **3x–6x Lower CPU Usage (`namturbo v1.4.0`):** Runs NAM A2-Full at **~0.8%–1.7% single-core CPU** and A2-Lite at **~0.2%–0.3%**, with Linear FFT IRs/reverbs up to **10x faster** and stereo A2-Lite up to **21x faster** than NAM Core. Zero audio-thread allocations, locks, or file I/O.
- **Modular Mono & True Stereo Signal Chain:** Build multi-split parallel rigs or independent L/R stereo chains with built-in **NAM**, **IR**, and **DI-sidechain Gate** blocks, automatic sample-accurate PDC, and 1-click **Auto Phase Align**.
- **Built-In TONE3000 Cloud & `Tone2Vec` Audio Search:** Browse, audition, and load captures directly inside the plugin — or upload a `.wav` / record a live riff to find sonically matching tones with **`XX% Match`** scores.
- **Stage & DAW Ready:** Global **MIDI Learn** for footswitch control (blocks, knobs, presets, A/B, tuner), gapless cross-faded model swaps, live **1x / 2x / 4x** oversampling, and a chromatic tuner.

## Download & Install

Prebuilt **Windows x64** and **Linux x64** binaries are published on the [Releases](https://github.com/MihirShrivastav/nam-evo-plugin/releases/latest) page:

### Windows x64 *(statically linked — no VC++ Redistributable required)*
| Package | Contents | Install |
|---|---|---|
| `NAM-Evo-vX.Y.Z-Windows-x64-Setup.exe` | VST3 + CLAP + Standalone installer | Run the installer and pick VST3, CLAP, Standalone, or all three. |
| `NAM-Evo-vX.Y.Z-Windows-x64-VST3.zip` | Portable `NAM Evo.vst3` | Unzip into `C:\Program Files\Common Files\VST3\` and rescan. |
| `NAM-Evo-vX.Y.Z-Windows-x64-CLAP.zip` | Portable `NAM Evo.clap` | Unzip into `C:\Program Files\Common Files\CLAP\` and rescan. |
| `NAM-Evo-vX.Y.Z-Windows-x64-Standalone.zip` | Portable `NAM Evo.exe` | Unzip and run directly (supports ASIO, WASAPI, DirectSound). |

### Linux x64 *(Ubuntu 22.04+ / Debian 12+ / Arch / Fedora — glibc 2.35+)*
| Package | Contents | Install |
|---|---|---|
| `NAM-Evo-vX.Y.Z-Linux-x64-VST3.tar.gz` | Portable `NAM Evo.vst3` | Extract into `~/.vst3/` and rescan. |
| `NAM-Evo-vX.Y.Z-Linux-x64-CLAP.tar.gz` | Portable `NAM Evo.clap` | Extract into `~/.clap/` and rescan in REAPER, Bitwig, or Carla. |
| `NAM-Evo-vX.Y.Z-Linux-x64-LV2.tar.gz` | Portable `NAM Evo.lv2` | Extract into `~/.lv2/` and rescan in Ardour, Carla, or any LV2 host. |
| `NAM-Evo-vX.Y.Z-Linux-x64-Standalone.tar.gz` | Portable `NAM Evo` | Extract and run `./NAM Evo` (supports PipeWire-JACK, JACK, ALSA). |

> **Ableton Live HiDPI tip (Windows):** Right-click **NAM Evo** in Ableton's plugin browser, uncheck **Auto-Scale Plugin Window**, and reopen the window for sharp native HiDPI vector rendering.

## Screenshots

| TONE3000 Cloud Browser & `Tone2Vec` Search by Audio | Local Files Browser |
|---|---|
| ![TONE3000 Cloud Browser](docs/screenshots/t3k_browser.png) | ![Local Files Browser](docs/screenshots/local_browser.png) |

| True Stereo L/R Signal Chain & Output Mixer |
|---|
| ![True Stereo Output Mixer](docs/screenshots/stereo_mixer.png) |

## Features

- **NAM Block (`namturbo v1.4.0`):** Loads **A2-Full**, **A2-Lite** (plain or slimmable), **Linear** (AVX2 FIR / zero-latency partitioned FFT), **Sequential** chains, and native **1->2 / 2->2 stereo** models on a background thread with gapless cross-faded swaps. Includes live **1x / 2x / 4x** oversampling, **Full / Lite / Auto** quality switching, Tight HPF, Pre/Post 3-band EQ, and per-block Mute.
- **IR Block:** Zero-latency partitioned FFT cabinet IR loader (`.wav`) with HPF/LPF, Polarity Invert (`Ø`), `0–5 ms` micro-delay, Wet/Dry Mix, Level, and Mute.
- **Gate Block:** Placeable anywhere with **DI Key** sidechaining. **Simple** mode engages `namturbo`'s exact-zero idle silence fast-path when closed; **Multiband** mode offers a 4-band phase-compensated LR4 denoiser with **Learn Noise Floor**.
- **Modular Splits & Stereo Mixer:** Up to 3 parallel splits (Y-Split or LR4 Crossover) in Mono, or independent 4-row **True Stereo** chains with linked/independent **In Trim L/R**, **Match L/R** auto-leveling, **Copy L -> R**, Mid/Side **Width** (`0%–150%`), **Inv R**, live Phase Correlation Meter, and 1-click **Auto Phase Align**.
- **TONE3000 & Local Browser:** Unified full-canvas browser with OAuth 2.0 + PKCE sign-in, **Trending / Top / Latest / Favorites** sorting, gear filters, pack stepping, and **Tone2Vec** (`Match WAV`, `Rec Clip`, `Find Similar`).
- **MIDI Learn & Knob QoL:** Right-click any block, knob, or top-bar action to bind MIDI CC / Note / Program Change (`Toggle`, `Momentary`, `Knob`, or `PC -> Presets`). Knobs support `Shift` fine-drag, hover scroll wheel, and click-to-type values.
- **Calibration, Metering, Presets & Telemetry:** Interface `dBu` input calibration, switchable **LUFS / dBFS** metering, **Auto LUFS**, Safety Limiter, chromatic **Tuner**, **A / B** compare, folder-backed `.namevo` presets, and a live CPU/deadline/XRun Resource Monitor.

## Building from Source

```powershell
cmake -S . -B build -DNAMEVO_WERROR=ON
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
```

CMake automatically checks for local sibling checkouts (`../nam-runtime-x86-turbo`, `../VST Plugins/JUCE`) and otherwise fetches `namturbo v1.4.0`, `JUCE 9.0.4`, and `clap-juce-extensions` via `FetchContent`. Override with `-DNAMTURBO_DIR=...`, `-DJUCE_DIR=...`, or `-DCLAP_JUCE_EXTENSIONS_DIR=...`.

Build outputs (Release):
- **VST3:** `build/NAMEvo_artefacts/Release/VST3/NAM Evo.vst3`
- **CLAP:** `build/NAMEvo_artefacts/Release/CLAP/NAM Evo.clap`
- **Standalone:** `build/NAMEvo_artefacts/Release/Standalone/NAM Evo.exe` *(or `NAM Evo` on Linux)*
- **LV2 (Linux):** `build/NAMEvo_artefacts/Release/LV2/NAM Evo.lv2`

## Architecture

| Directory | Role |
|---|---|
| `Source/core/` | Pure C++20, JUCE-free DSP engine (`SignalGraph`, `NamBlock`, `IrConvolver`, `NoiseGate`, `PhaseAligner`, `RigEngine`, etc.). Links only against `namturbo::namturbo`. |
| `Source/plugin/` | JUCE 9 `AudioProcessor`, APVTS parameters, `WorkerThread`, `AssetLibrary`, `T3kClient`, `MidiMapper`, `PresetManager`, and `PluginEditor`. |
| `Source/ui/` | Direct-drawn borderless vector UI (`Layout`, `Palette`, `Painter`, `KnobLogic`) with embedded **Chakra Petch** fonts. |
| `Tests/` | Unit tests (`nam_evo_core_tests`, `nam_evo_ui_tests`, `nam_evo_plugin_smoke`) and headless PNG snapshot tool (`nam_evo_ui_snapshot`). |
| `installer/` | Inno Setup 6 script (`NAM-Evo.iss`) for the Windows x64 installer. |

See [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) for the full technical design.

## Requirements & Limitations

- **CPU:** x86-64 with **AVX2 and FMA** (Intel Haswell+ / AMD Excavator or Zen+). ARM and non-AVX2 CPUs are not supported.
- **OS:** Windows 10/11 (64-bit) or Linux x64 (glibc 2.35+). macOS builds are not yet packaged in Releases.
- **Models:** Supports NAM **A2** (Full/Lite, plain or slimmable), **Linear**, **Sequential**, and **multichannel stereo** models. Legacy A1 / WaveNet / LSTM captures are not supported.
- **Shared merge controls:** Simultaneous parallel splits currently share one `MergeParams` set; per-split merge controls are planned.

## Acknowledgements

Powered by [namturbo](https://github.com/MihirShrivastav/nam-runtime-x86-turbo) and built for the open `.nam` format created by Steven Atkinson and the [Neural Amp Modeler](https://github.com/sdatkinson/neural-amp-modeler) community. Built with [JUCE](https://juce.com/), [clap-juce-extensions](https://github.com/free-audio/clap-juce-extensions), and the SIL OFL **Chakra Petch** typeface.

## License

See [LICENSE](LICENSE) (if present) and third-party notices in [namturbo](https://github.com/MihirShrivastav/nam-runtime-x86-turbo).
