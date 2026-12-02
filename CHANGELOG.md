# Changelog

All notable changes to **NAM Evo** are documented in this file.

## [0.2.2] - 2026-12-03

### Fixed
- **Oversampling & Quality Switching (`1x / 2x / 4x`, `Full / Lite / Auto`):** Fixed a critical bug (via `namturbo v1.2.1` + `NamBlock`) where switching oversampling, quality mode, or DAW buffer/sample rate after swapping NAM models silently reverted the DSP engine to the first model ever loaded in that slot — causing sudden tonal shifts (e.g., muffled/high-cut sound when reverting to an earlier Amp+Cab capture) while the UI still showed the current model.
- **Calibration & Loudness Sync After Model Swaps:** `namturbo::Processor::model_info()` now tracks the active swapped model, and fallback loudness normalization updates safely under the audio callback lock for whichever slot holds the primary NAM block on Path 0 (not just Slot 1).
- **Preset & A/B Switching:** Empty slots in a loaded preset, template, or A/B snapshot now properly clear previously loaded NAM models and IRs; per-block `nam_mute` and `ir_mute` states are now restored cleanly.
- **IR Block Mute:** Muting an IR block now uses a smooth click-free gain ramp (keeping the convolver warm and working at any Dry/Wet `Mix`), and properly mutes even when no IR is loaded.
- **Dynamic PDC & Stereo Sub-Split Latency:** PDC delay rings in `SignalGraph` stay continuously fed so toggling `1x -> 2x` in Stereo or Parallel Split mode never replays stale audio; `total_latency_samples()` now accounts for Stereo Row 2/3 sub-split latencies.
- **Host Safety:** Guarded `NamBlock::reprepare_processor()` against transient exceptions and eliminated worker-thread races when reading desired oversampling/quality during async model loads.

## [0.2.1] - 2026-12-02

### Added
- **Stereo Output Mixer (Stereo mode):** Independent `Level L` and `Level R` (`-24` to `+24 dB`) with flat stacked `M` (Mute) and `S` (Solo) buttons, 1-click 400 ms RMS **`Match L/R`** auto-leveling, **`Copy L -> R`** chain mirroring, Mid/Side **`Width`** (`0%` Mono to `150%` Wide), and **`Inv R`** right-channel polarity invert.
- **`LUFS | dB` Metering Mode Toggle:** Switch between BS.1770-4 LUFS (`Momentary` / `Short-Term` / `Integrated`) and dBFS (`Peak L` / `Peak R` / `RMS`) in the Output panel and top bar.
- **Gradient Level Bars:** Smooth **Green → Yellow → Orange → Red** horizontal gradients on the top-bar `IN` and `OUT` meters.
- **TONE3000 Favorites, Top Sort & Pack Info:** Added `Top` (Most Downloaded) sort, hover **Favorite (Heart)** (`PUT`/`DELETE`) and **Info (`i`)** buttons on tone cards, plus a 2-column **Pack Info & Captures** view with creator descriptions and **Open on T3K** link.

### Improved
- **Clean Signal-Chain `IN` / `OUT` Pills:** Removed status dots so labels stay centered; muted pills grey out cleanly, and limiter activity highlights the `OUT` label in gold.
- **Restrained Monochrome UI:** Softened card hover highlights and switched browser tags, search focus borders, and control toggles to clean light grey.

## [0.2.0] - 2026-12-02

### Added
- **TONE3000 API v1 Integration:** 1-click OAuth 2.0 + PKCE browser sign-in, full-canvas visual tone browser with cached thumbnails, multi-page search (`Trending` / `Latest` / `Favorites` + gear filters), NAM A2 & IR block-scoped loading, official T3K logo badge, cached pack title + `@creator` + gear metadata, and `<` / `>` stepping across captures within a T3K pack.
- **Unified Full-Canvas 2-Pane Local Browser:** Seamless `[Local Files | TONE3000]` header switcher with PC Monitor and T3K icons, indented folder tree on the left, blinking-cursor search bar, and spacious file list on the right.
- **Active Model / IR Card:** Single floating card on NAM & IR blocks showing source (`Local` / `TONE3000`), gear type icon, capture name, pack title, `@creator`, and compact `<` / `>` steppers.
- **Per-Block Mute:** Click-free flat Mute toggle on the `Level` card of both NAM and IR blocks.

### Improved
- **Unified Hardware Card Style & Palette:** Crisp `1 px` card borders across the Top Bar, Signal Chain, Control Panel, and inner knob cards; tighter 3-band EQ spacing; centered flat grey `Add Block` selector; crisp zero-squish typography.

### Fixed
- **Signal Chain Block Moving & Deletion:** Deleting a block now clears stored asset paths and DSP state; moving/swapping blocks cleanly swaps IR waveforms, clears inactive engines, and no longer triggers Mono Y-Split logic in Stereo L/R mode.
- **Caption Spacing:** Prevented adjacent block captions from colliding on the signal chain.

## [0.1.0] - 2026-12-01

### Added
- Initial Windows x64 VST3 and Standalone release built on `namturbo v1.2.0`.
- Modular 6-column signal chain with Mono multi-split (up to 3 parallel Y-Split / LR4 Crossover branches) and True 4-Row Stereo routing.
- NAM Block (A2-Full / A2-Lite / Auto, live `1x / 2x / 4x` oversampling, Tight HPF, Pre/Post 3-band EQ), zero-latency FFT IR Block, and DI-keyed Simple / Multiband Gate Block.
- Automatic PDC, Phase Correlation Meter, 1-click Auto Phase Align, Input Calibration, BS.1770-4 LUFS metering + Auto LUFS, Safety Limiter, Tuner, A/B compare, and folder-backed `.namevo` Preset Browser.
