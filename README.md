# NAM Evo

**NAM Evo** is a guitar and bass amp/cab plugin (**VST3** and **Standalone**) built on [namturbo](https://github.com/MihirShrivastav/nam-runtime-x86-turbo) (`v1.2.0`), featuring a Helix-style signal chain with parallel split/merge routing, automatic path delay compensation, smart phase alignment, raw-DI sidechain noise gating with multiband denoising, input calibration, smart LUFS output normalization, and a real-time resource monitor.

## Architecture

- `Source/core/` — Pure C++20, JUCE-free DSP engine linking only against `namturbo::namturbo` (fast standalone unit tests).
- `Source/plugin/` — Thin JUCE `AudioProcessor`, background worker thread, preset manager, and A/B snapshot controller.
- `Source/ui/` — Direct-drawn, dark, tablet-friendly vector UI using `Space Grotesk` and `JetBrains Mono`.

See [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) for the full design and phased milestone roadmap.

## Building

```powershell
cmake -S . -B build -DNAMEVO_WERROR=ON
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
```

By default, CMake checks for sibling `../nam-runtime-x86-turbo` and `../VST Plugins/JUCE` checkouts and falls back to `FetchContent` (`namturbo v1.2.0`, `JUCE 9.0.4`) when they are not present. Override with `-DNAMTURBO_DIR=...` or `-DJUCE_DIR=...`.
