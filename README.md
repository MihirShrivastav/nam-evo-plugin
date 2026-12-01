# NAM Evo

Guitar and bass amp/cabinet modeling plugin (**VST3** and **Standalone**) built on [namturbo](https://github.com/MihirShrivastav/nam-runtime-x86-turbo) (`v1.2.0`), an AVX2/FMA runtime for Neural Amp Modeler (NAM) A2 models.

## Overview

NAM Evo is the reference plugin built to exercise and showcase [namturbo](https://github.com/MihirShrivastav/nam-runtime-x86-turbo) in a real DAW and standalone guitar rig. It combines the `namturbo` A2 inference engine (A2-Full, A2-Lite, adaptive switching, live 2x/4x phase-interleaved oversampling, gapless model swaps, and idle silence fast-path) with a modular signal chain, zero-latency FFT impulse response convolution, DI-sidechain noise gating, automatic delay compensation, and loudness normalization.

The DSP engine (`Source/core/`) is pure C++20 with no JUCE dependency, linking only against `namturbo::namturbo`. The audio thread performs no allocation, deallocation, locking, or file I/O.

## Download & Install

Prebuilt Windows x64 binaries are published on the [Releases](https://github.com/MihirShrivastav/nam-turbo-plugin/releases/latest) page (statically linked against the MSVC runtime — no Visual C++ Redistributable required):

| Package | Contents | Install |
|---|---|---|
| `NAM-Evo-vX.Y.Z-Windows-x64-Setup.exe` | VST3 + Standalone installer | Run the installer and select VST3, Standalone, or both. |
| `NAM-Evo-vX.Y.Z-Windows-x64-VST3.zip` | Portable `NAM Evo.vst3` | Unzip `NAM Evo.vst3` into `C:\Program Files\Common Files\VST3\` and rescan in your DAW. |
| `NAM-Evo-vX.Y.Z-Windows-x64-Standalone.zip` | Portable `NAM Evo.exe` | Unzip and run `NAM Evo.exe` directly. |

> **Ableton Live HiDPI note (Windows):** Ableton enables *Auto-Scale Plugin Window* by default on newly scanned VST3 plugins, which stretches the UI with bitmap scaling on 125%–150% laptop displays. Right-click **NAM Evo** in Ableton's plugin browser, uncheck **Auto-Scale Plugin Window**, and reopen the plugin window for native HiDPI vector rendering.

## Features

- **NAM Block (`namturbo` v1.2.0).** Loads NAM A2 models (A2-Full and A2-Lite, plain or slimmable) asynchronously on a background worker thread with gapless cross-faded swaps. Supports live **1x / 2x / 4x** phase-interleaved oversampling, **Full / Lite / Auto** quality modes, pre-amp Tight HPF, and a 3-band EQ (Post default, toggleable to Pre).
- **IR Block.** Zero-latency partitioned FFT cabinet impulse response convolver (`.wav`), with High-Pass and Low-Pass filters, Polarity Invert (`Ø`), `0–5 ms` micro-delay, Wet/Dry Mix, and Level.
- **Gate Block.** Placeable anywhere in the chain with **DI Key** sidechaining (keys off the clean pre-amp DI even when placed post-amp). Includes a 2-knob **Simple** mode (`Threshold`, `Release`, `Tight | Natural` feel) that clamps closed output to exact `+0.0f` to engage `namturbo`'s idle silence fast-path, plus a 4-band phase-compensated LR4 **Multiband** denoiser with **Learn Noise Floor**.
- **Modular Signal Chain & Routing.**
  - **Mono Multi-Split:** Up to 3 sequential non-overlapping parallel splits (Y-Split or LR4 Crossover) across a 6-column chain, with draggable `S` / `M` junction handles.
  - **True 4-Row Stereo:** Independent Left and Right signal chains, each supporting its own parallel split branch (`72 px` nodes unsplit, adaptive `56 px` nodes when split).
  - **Automatic PDC & Phase Alignment:** Every parallel branch and stereo lane is sample-accurately delay-compensated for oversampling and block latency. Includes a live Phase Correlation Meter and one-click **Auto Phase Align** (sub-millisecond cross-correlation + polarity detection).
- **Calibration, Metering & Safety.** Interface input calibration (`dBu`), BS.1770-4 Momentary / Short-Term / Integrated LUFS metering with optional **Auto LUFS** output normalization, adjustable **Safety Limiter** ceiling (`-12.0` to `0.0 dB`), **Input Mute**, synced **Master Output Mute**, chromatic YIN **Tuner**, and instant **A / B** rig comparison.
- **Presets & Library Browser.** Hierarchical folder-based NAM and IR library browser with live search and single-file loading (`Open File` + sibling `< >` stepping), plus a folder-backed `.namevo` JSON Preset Browser (`%APPDATA%\NAM Evo\Presets\`) with portable relative asset paths, inline **Save As**, **`+ Folder`**, **Import**, and 4 starting templates.
- **Real-Time Resource Monitor.** Displays live audio CPU load (p50 / p99), block execution time vs. audio deadline budget, total PDC latency in samples and ms, deadline XRuns, and `namturbo` idle gate fast-path status.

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

By default, CMake checks for sibling `../nam-runtime-x86-turbo` and `../VST Plugins/JUCE` checkouts and falls back to `FetchContent` (`namturbo v1.2.0`, `JUCE 9.0.4`) when they are not present. Override with `-DNAMTURBO_DIR=...` or `-DJUCE_DIR=...`.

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
| Models | NAM A2 models (A2-Full, A2-Lite), plain or slimmable. Non-A2 NAM architectures are not supported. |

## Limitations

- **A2 models only.** Inherits `namturbo`'s focus on NAM A2 architectures.
- **x86-64 AVX2 + FMA only.** ARM and older non-AVX2 x86 CPUs are not supported.
- **Windows release binaries only (for now).** macOS and Linux plugin bundles are not yet packaged in Releases.
- **Shared merge controls across multiple splits.** Simultaneous split segments currently share one `MergeParams` set; individual per-split merge/phase controls are planned for a future release.

## Acknowledgements

NAM Evo is powered by [namturbo](https://github.com/MihirShrivastav/nam-runtime-x86-turbo) and implements playback for the open `.nam` model format created by Steven Atkinson and the [Neural Amp Modeler](https://github.com/sdatkinson/neural-amp-modeler) community. Built with [JUCE](https://juce.com/) and the SIL OFL **Chakra Petch** typeface.

## License

See [LICENSE](LICENSE) (if present) and third-party notices in [namturbo](https://github.com/MihirShrivastav/nam-runtime-x86-turbo).
