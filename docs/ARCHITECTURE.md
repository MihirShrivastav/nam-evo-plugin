# NAM Evo — Architecture & Milestone Plan

## Product Identity
- **Product Name:** `NAM Evo`
- **Company:** `Mihir Shrivastava`
- **Bundle ID:** `com.mihirshrivastava.namevo`
- **Manufacturer / Plugin Codes:** `Mshr` / `NmEv`
- **Formats:** VST3 + Standalone (CMake + JUCE 9.0.4 + `namturbo v1.2.0`)
- **Typography:** `Space Grotesk` (headings/labels) + `JetBrains Mono` (numeric readouts/meters/telemetry), SIL OFL

## Layering & Thread Model
1. **`Source/core/` (100% JUCE-free C++20):** Every DSP block, IR convolver, routing graph, automatic PDC, phase alignment, noise gate/multiband denoiser, calibration, LUFS metering, safety limiter, YIN tuner, and resource monitor. Links only against `namturbo::namturbo` (and a tiny MIT FFT).
2. **`Source/plugin/` (Thin JUCE Shell):** `AudioProcessor` + `APVTS`, dedicated background worker thread (model load + `prepare_swap`, IR load/FFT, offline LUFS calibration, offline phase alignment), JSON presets, and A/B snapshot compare.
3. **`Source/ui/` (Direct-Drawn Vector UI):** Design-space (`1120 x 640`) dark tablet-friendly vector renderer (`Palette`, `Layout`, `Painter`, `KnobLogic`, `Icons`) with JUCE-free layout tests, offscreen PNG snapshots, and synthetic mouse interaction tests.

## Real-Time Guarantees
- Zero heap allocations, zero locks, zero file I/O on the audio thread.
- Gapless model swaps via `namturbo::Processor::prepare_swap()` (worker thread) + `commit_swap()` (audio thread).
- Click-free 128-sample crossfade on IR swaps.
- Noise gate outputs exact `+0.0f` when closed to engage `namturbo v1.2.0`'s idle-silence fast path (70x–300x CPU drop).

## Milestones
- **M0 — Scaffolding:** CMakeLists.txt, CI workflow, `nam_evo_core` + `NAMEvo` (VST3 + Standalone) smoke targets.
- **M1 — Core DSP Engine:** `NamBlock` (gain, tight HPF, Pre/Post 3-band EQ, level, 1x/2x/4x OS, Full/Lite/Auto, live swap) + `IrBlock` (pure C++ zero-latency partitioned overlap-save FFT convolver, HPF/LPF, polarity, 0–5 ms alignment delay, mix, live swap).
- **M2 — Parallel Routing, Automatic PDC & Smart Phase Alignment:** `SignalGraph` (`Y-Split`, `Stereo L/R`, `LR4 Crossover`), automatic latency compensation at Merge, live correlation meter, offline IR-to-IR auto align, and live-capture low-mid-weighted cross-correlation phase aligner.
- **M3 — Calibration, Smart Normalization, Metering, Limiter & Tuner:** Interface dBu calibration, metadata + offline-fallback LUFS normalization, ITU-R BS.1770-4 LUFS & True Peak meters, `-0.3 dBTP` safety limiter, YIN tuner, and real-time `ResourceMonitor`.
- **M4 — Smart Noise Gate & Multiband Denoiser:** Raw-DI sidechain simple gate (`+0.0f` clamp) + 4-band LR4 multiband expander/denoiser with 1-second "Learn Noise Floor".
- **M5 — JUCE Plugin Shell, Worker Thread, AssetLibrary, Presets & A/B Snapshots:** Full `APVTS` wiring, background worker, local folder library (`AssetLibrary` with tree scan, search, favorites, prev/next stepping, portable relative paths), JSON presets, 4 one-click rig templates, A/B compare, and `nam_evo_plugin_smoke` test.
- **M6 — Direct-Drawn Dark Tablet-Style Vector UI:** Signal-chain canvas, context-sensitive bottom inspector, top bar (presets, A/B, tuner, calibration, resource monitor), native folder/library browser, drag-and-drop, and automated UI snapshot/interaction tests.
- **M7 — Tone3000 (`T3K`) Cloud Integration (Post-Core Release):** Direct search and download of community `.nam` models and IRs into `AssetLibrary`'s managed `Downloads/T3K` folder.
