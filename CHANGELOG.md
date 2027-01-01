# Changelog

All notable changes to **NAM Evo** are documented in this file.

## [0.4.0] - 2026-12-30

### Added
- **Native ARM64 / AArch64 Builds Across macOS, Linux, and Windows:**
  - **macOS Apple Silicon (ARM64 — M1/M2/M3/M4, macOS 11+):** Native **Audio Unit (`NAM Evo.component`)** for Logic Pro / GarageBand alongside **VST3**, **CLAP**, and **Standalone (`NAM Evo.app`)**, ad-hoc signed with audio-input permission prompts enabled.
  - **Linux ARM64 (AArch64):** Native **VST3**, **CLAP**, **LV2**, and **Standalone** builds for Raspberry Pi 4/5, Ubuntu 24.04 ARM, and ARM-based modellers.
  - **Windows ARM64:** Native **VST3**, **CLAP**, and **Standalone** builds for Snapdragon X / Oryon Windows 11 ARM64 systems.

### Performance
- **Upgraded to [`namturbo v1.5.0`](https://github.com/MihirShrivastav/nam-turbo-runtime/releases/tag/v1.5.0) (`nam-turbo-runtime`):**
  - Hand-tuned **AArch64 NEON + FMA** engines for A2-Full (channel-major 16-chain FMA, fused `1x1` residual, zero-reduction 32-frame head), A2-Lite (32-frame NEON tiles), Direct FIR, HalfBand 2x/4x oversampling, and vectorized Radix-4 RFFT.
  - **Apple Silicon:** **2.6x-3.0x faster** than NAM Core `v0.7.0` on A2-Full (`19.7 us` / 68x RT at buf 64) and **2.2x-2.4x faster** on A2-Lite (`3.4-3.5 us` / 381x-395x RT at buf 64); **4x oversampling** runs at `78.9 us` (16.9x RT) Full / `15.3 us` (87.4x RT) Lite.
  - **Linux ARM64 (Neoverse N2):** **2.0x-2.7x faster** on A2-Full and **2.1x-3.1x faster** on A2-Lite.
  - **Audio-thread polish:** Single `FPCR`/`MXCSR` denormal guard per callback and vectorized `memcpy` swap history ring across both x86-64 and ARM64.

## [0.3.0] - 2026-12-21

### Added
- **Native CLAP Plugin Support (`NAM Evo.clap`) on Windows & Linux:**
  - Built via `clap-juce-extensions` (CLAP 1.2.10) alongside VST3, LV2 (Linux), and Standalone with full parameter automation, MIDI Learn, and HiDPI UI support.
  - Added CLAP plugin component to the Windows x64 Installer (`C:\Program Files\Common Files\CLAP\`) and dedicated portable CLAP release archives for Windows and Linux (`~/.clap/`).

### Performance
- **Upgraded to [`namturbo v1.4.0`](https://github.com/MihirShrivastav/nam-runtime-x86-turbo/releases/tag/v1.4.0):**
  - **A2-Full:** All-in-register AVX2 accumulators (`T = 6`), fused activation/mixin epilogue, and direct ring-to-ring residual update — **3.2x–4.7x faster** than `NAM Core v0.7.0` (`-71%` to `-79%` CPU) and up to **15.5% faster** than `namturbo v1.3.0`.
  - **A2-Lite:** Direct ring-to-ring residual update, hoisted `1x1` broadcasts, and fused stereo head — **7.0x–8.4x faster** than `NAM Core v0.7.0` (`-86%` to `-88%` CPU, up to **675x realtime** on Intel Core Ultra 5 245K) and **18%–26% faster** than `namturbo v1.3.0`.
  - **Linear IR & 1s Reverb:** 256-point AVX2 Radix-4 Real-to-Complex RFFT, shared multichannel input FFT, and tiled Direct FIR — **6.7x–10.9x faster** than `NAM Core v0.7.0` (`-85%` to `-91%` CPU) and **1.6x–3.0x faster** than `namturbo v1.3.0`.
  - **Oversampling & 96/192 kHz Resampling:** Tiled AVX2 half-band oversampling and specialized `1:2` / `2:1` polyphase kernels — A2-Full at **2x OS** and A2-Lite at **4x OS** both run faster than `NAM Core v0.7.0` at **1x**.

## [0.2.6] - 2026-12-18

### Added
- **`namturbo v1.3.0` — Linear, Sequential & Native Stereo Models:**
  - **Linear Models (`.nam`):** Full support for Linear FIR and zero-latency partitioned FFT models (including cabinet IRs and 1-second reverbs), running **1.7x–3.1x faster** than `NeuralAmpModelerCore`.
  - **Sequential Composite Models:** Native playback of multi-stage `.nam` chains (e.g., A2 amp + Linear cab/reverb in a single capture), running **3.8x–4.2x faster** than `NeuralAmpModelerCore` with float32 machine-epsilon parity.
  - **True Multichannel / Stereo Inference (`1->2` & `2->2`):** Stereo `.nam` captures route in true stereo through the signal graph and Auto-LUFS calibration, running **4.4x–16.9x faster** than `NeuralAmpModelerCore` across A2-Full and A2-Lite.
- **TONE3000 `Tone2Vec` Search by Audio:**
  - **Match WAV:** Upload any `.wav` audio clip from the TONE3000 browser to search for sonically similar captures via `Tone2Vec` embeddings.
  - **Live `Rec Clip`:** Record up to 10 seconds directly from live guitar/DAW input (lock-free, zero audio-thread allocation) and match against TONE3000 in one click.
  - **Find Similar & Similarity Scores:** Click **Find Similar** on any TONE3000 tone card to discover matching captures ranked with **`XX% Match`** badges.
- **Stereo L/R Input Trim Controls:**
  - Independent **`In Trim L`** and **`In Trim R`** controls (`-24` to `+24 dB`) with a **`Link`** toggle (on by default) in Stereo mode, featuring click-free gain smoothing and backwards-compatible preset persistence.

## [0.2.5] - 2026-12-09

### Added
- **Global MIDI Learn & Footswitch Control (VST3, LV2 & Standalone):**
  - Right-click any signal-chain **block** (`MIDI Learn Bypass` / `MIDI Learn Mute`), **knob** (`MIDI Learn...`), or Top Bar button (`Preset Prev`, `Preset Next`, `A / B`, `Master Mute`, `Tuner`) to bind any MIDI CC, Note, or Program Change message.
  - New **MIDI Mappings** sheet (5-pin MIDI icon in Top Bar) with 1-click **Quick Learn** footswitch actions, clickable `Toggle / Momentary / Knob` mode pills, Re-learn/Delete controls, and a **`PC -> Presets`** toggle for direct MIDI Program Change preset switching.
  - 100% audio-thread lock-free dispatch (double-buffered RT table + SPSC queue) that stays active even when the plugin window is closed in a DAW; mappings persist globally in `MidiMappings.json`.
- **Standalone MIDI Input Selector:** Added a `MIDI Input` dropdown (`None` / `All MIDI Inputs` / individual devices) to the Standalone Audio Settings dialog and routed incoming MIDI directly to the plugin.
- **Pro Knob QoL (`Shift` Fine-Drag, Hover Scroll Wheel & Inline Type-In):**
  - Jump-free `Shift` fine-rotation (`~6.7x` slower precision) via incremental drag anchoring.
  - Hover + mouse scroll wheel adjusts any knob (`±3%` per notch, `±0.5%` with `Shift`).
  - Click directly on any knob's numeric readout (or right-click → `Type Value...`) to type exact values with smart unit parsing (`-6.5`, `+3 dB`, `12.5 dBu`, `80 Hz`, `2.5k`, `50%`, `L85`, `C`, `-inf`).
- **Clear Non-A2 Model Warning Toast:** Loading an older NAM A1 or unsupported capture now displays a clear floating warning toast (`"<name>" is not a NAM A2 model - NAM Evo only supports A2 captures.`) visible over both the main rig and open browser overlays.

### Fixed
- **TONE3000 `Top` Sort & Instant Tab Switching:** Fixed `Top` (Most Downloaded) to send the official `sort=downloads-all-time` parameter, moved thumbnail fetches onto a dedicated background thread so switching `Trending / Top / Latest / Favorites` or gear tabs is instant, and added a request generation guard so stale responses never overwrite the active tab.
- **Ableton Live Configure & Automation Alignment:** Standardized all Power and Input/Output Mute parameters to `1.0 = On / 0.0 = Off` polarity (automatically backwards-compatible with existing `.namevo` presets) and added proper VST3 `beginChangeGesture()` / `endChangeGesture()` calls across all buttons and knobs.

## [0.2.4] - 2026-12-07

### Added
- **Linux x64 Support (VST3 + LV2 + Standalone):** First official Linux x64 release built on Ubuntu 22.04 (`glibc 2.35+` for compatibility across Ubuntu 22.04/24.04, Debian 12+, Arch, Fedora, Mint, and Pop!_OS), packaged as portable `.tar.gz` archives:
  - **VST3** (`NAM Evo.vst3`) for REAPER, Bitwig, Ardour, Carla, Waveform, and other Linux DAWs
  - **LV2** (`NAM Evo.lv2`) for Ardour, Carla, Jalv, and LV2 hosts
  - **Standalone** (`NAM Evo`) with native **PipeWire-JACK / JACK** (`JUCE_JACK=1`) and **ALSA** (`JUCE_ALSA=1`) support
- **TONE3000 HTTPS on Linux:** Enabled lazy-loaded `libcurl` (`NEEDS_CURL` + `JUCE_LOAD_CURL_SYMBOLS_LAZILY=1`) so TONE3000 OAuth sign-in, browsing, and downloads work out of the box on Linux without hard-binding a specific `libcurl` SONAME.

### Improved
- **Build & Binary Optimization:** Eliminated redundant JUCE recompilation across targets, disabled unused JUCE audio codecs (`FLAC`, `Ogg`, `Opus`, `MP3`, `WindowsMedia`) for faster builds and smaller binaries, and upgraded Linux CI & Release pipelines to `Ninja` + `ccache`.

### Fixed
- **Linux GCC Compatibility:** Fixed LP64 `juce::int64` ↔ `juce::var` conversions in `T3kClient`, initialized `ContextMenuItem::right_label`, and replaced deprecated `createEditorIfNeeded()` with `createEditorAndMakeActive()` in `StandaloneApp`.

## [0.2.3] - 2026-12-04

### Added
- **Native Windows ASIO Support in Standalone (`JUCE_ASIO=1`):** Standalone builds now expose native ASIO drivers alongside Windows Audio and DirectSound, complete with an automatic ASIO `Control Panel` button when an ASIO device is active.
- **Custom Dark Standalone App & Audio Settings Dialog:** Replaced the stock JUCE standalone chrome (removing the `"Options"` bar and yellow `"Audio input is muted"` banner) with a native Windows dark title bar, top-bar Settings gear button, flat dark dropdowns (Driver, Output, Input, Sample Rate), an Ableton-style drag-and-type Buffer Size stepper, rounded-square channel toggles, and a Test tone button.
- **Drag-to-Delete Zone & Right-Click Context Menu:** Dragging any signal-chain block reveals a `Drop Here to Delete` target at the bottom of the chain; right-clicking any filled or empty `+` slot opens a custom dark context menu (`Add NAM/IR/Gate`, `Browse`, `Bypass`, `Mute`, `Delete`).
- **Scrollable Input Calibration Dropdown (21 Verified Interfaces):** Clicking the interface name in the Input panel now opens a scrollable dropdown with right-aligned Hi-Z max input levels (`+dBu`) across 21 common audio interfaces, plus a clear in-panel guide explaining how Input Calibration works.
- **Collapsible Local Browser Folder Tree:** Local folders now start collapsed with `›` / `⌄` disclosure chevrons so large capture libraries stay tidy and easy to navigate.

### Improved
- **Rock-Solid, Larger Chromatic Tuner:** Upgraded YIN detection window (`2048 -> 4096` samples) with tighter noise/clarity gating, 5-frame median filtering, smooth exponential needle glide, 3-frame note-change hysteresis, and 400 ms release hold — paired with a larger `460 x 226` sheet, `56 px` note readout, flat/sharp chevrons, tick-marked cent meter, and glowing green `±3 cent` lock zone.
- **Readable Numeric dB Readouts:** Kept the 60 Hz gradient level bars responsive while adding 600 ms peak-hold and ~6 Hz numeric throttling to top-bar and Output panel dB readouts so values are easy to read at a glance.
- **Accurate Interface Hi-Z Specs:** Corrected MOTU M2/M4/M6 (`10.0 -> 16.0 dBu`), split Focusrite Scarlett 3rd Gen (`12.5 dBu`) vs 4th Gen (`12.0 dBu`), and split Audient iD MKI (`8.0 dBu`), iD MKII (`12.0 dBu`), and EVO (`10.0 dBu`).

### Fixed
- **Aspect-Preserving Window Scaling:** Fixed oval circles on non-16:9 Standalone window resizes by switching editor rendering and hit-testing to uniform centered aspect-preserving scaling and removing the redundant inner corner resize grip in Standalone mode.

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
