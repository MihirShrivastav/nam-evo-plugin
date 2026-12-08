#pragma once

#include <algorithm>
#include <array>
#include <cmath>

namespace namevo::ui
{
struct RectF
{
  float x = 0.0f;
  float y = 0.0f;
  float w = 0.0f;
  float h = 0.0f;

  [[nodiscard]] float right() const noexcept { return x + w; }
  [[nodiscard]] float bottom() const noexcept { return y + h; }
  [[nodiscard]] float cx() const noexcept { return x + w * 0.5f; }
  [[nodiscard]] float cy() const noexcept { return y + h * 0.5f; }

  [[nodiscard]] bool contains(float px, float py) const noexcept
  {
    return px >= x && px <= right() && py >= y && py <= bottom();
  }

  [[nodiscard]] RectF reduced(float dx, float dy) const noexcept
  {
    return {x + dx, y + dy, std::max(0.0f, w - 2.0f * dx), std::max(0.0f, h - 2.0f * dy)};
  }
};

enum class InspectorTarget
{
  InputGate = 0,
  Slot = 1,
  SplitMerge = 2,
  OutputCalib = 3
};

enum class OverlayKind
{
  None = 0,
  Library = 1,
  Tuner = 2,
  CpuMonitor = 3,
  Templates = 4,
  Tone3000 = 5,
  Midi = 6
};

// Deterministic design-space geometry (1120 x 640).
// Pass 4: 3 borderless floating tonal cards (#141414 on #0A0A0A), zero separator lines,
// horizontal IN/OUT meters in top bar, compact IN/OUT pills on the signal chain,
// flat zero-glow 72x72 circular/rounded icon nodes, and 166 px floating knob dock.
struct Layout
{
  static constexpr float kWidth = 1120.0f;
  static constexpr float kHeight = 640.0f;
  static constexpr float kMargin = 14.0f;
  static constexpr float kGap = 12.0f;

  // 3 floating borderless panel cards.
  static constexpr RectF topCardRect() noexcept       { return {14.0f, 12.0f, 1092.0f, 52.0f}; }
  static constexpr RectF chainCardRect() noexcept     { return {14.0f, 76.0f, 1092.0f, 344.0f}; }
  static constexpr RectF inspectorCardRect() noexcept { return {14.0f, 432.0f, 1092.0f, 196.0f}; }

  static constexpr float kTopBarH = 64.0f;
  static constexpr float kInspectorY = 432.0f;
  static constexpr float kInspectorH = 196.0f;

  static constexpr int kGridCols = 6;
  static constexpr float kCardW = 64.0f;
  static constexpr float kCardH = 64.0f;
  static constexpr float kColGap = 70.0f;
  static constexpr float kGridStartX = 192.0f;
  static constexpr float kRowAY = 148.0f;
  static constexpr float kRowBY = 280.0f;

  // Top floating bar controls (inside topCardRect: y = 12..64).
  static constexpr RectF brandRect() noexcept      { return {32.0f, 22.0f, 106.0f, 32.0f}; }
  static constexpr RectF presetPrevRect() noexcept { return {146.0f, 24.0f, 24.0f, 28.0f}; }
  static constexpr RectF presetNameRect() noexcept { return {172.0f, 24.0f, 146.0f, 28.0f}; }
  static constexpr RectF presetNextRect() noexcept { return {320.0f, 24.0f, 24.0f, 28.0f}; }
  static constexpr RectF presetSaveRect() noexcept { return {348.0f, 24.0f, 34.0f, 28.0f}; }
  static constexpr RectF abARect() noexcept        { return {394.0f, 24.0f, 32.0f, 28.0f}; }
  static constexpr RectF abBRect() noexcept        { return {426.0f, 24.0f, 32.0f, 28.0f}; }

  // Center horizontal IN / OUT meter strip in top bar + Single Master Mute right after meters.
  static constexpr RectF topInMeterRect(bool standalone = false) noexcept  { return {482.0f, 22.0f, standalone ? 236.0f : 276.0f, 14.0f}; }
  static constexpr RectF topOutMeterRect(bool standalone = false) noexcept { return {482.0f, 40.0f, standalone ? 236.0f : 276.0f, 14.0f}; }
  static constexpr RectF topMuteRect(bool standalone = false) noexcept     { return {standalone ? 730.0f : 770.0f, 22.0f, 34.0f, 32.0f}; }

  // Right utility buttons (Tuner + MIDI + optional Standalone Audio Settings) + compact telemetry readouts.
  static constexpr RectF tunerPillRect(bool standalone = false) noexcept   { return {standalone ? 774.0f : 814.0f, 22.0f, 34.0f, 32.0f}; }
  static constexpr RectF midiPillRect(bool standalone = false) noexcept    { return {standalone ? 814.0f : 854.0f, 22.0f, 34.0f, 32.0f}; }
  static constexpr RectF lufsPillRect(bool standalone = false) noexcept    { return {standalone ? 856.0f : 896.0f, 22.0f, 100.0f, 32.0f}; }
  static constexpr RectF cpuPillRect(bool standalone = false) noexcept     { return {standalone ? 964.0f : 1004.0f, 22.0f, 84.0f, 32.0f}; }
  static constexpr RectF settingsPillRect() noexcept                       { return {1056.0f, 22.0f, 34.0f, 32.0f}; }

  // Drag-and-drop delete target zone shown at bottom of signal chain while dragging a block.
  static constexpr RectF dragDeleteZoneRect() noexcept                     { return {450.0f, 376.0f, 220.0f, 34.0f}; }

  // Compact IN / OUT chain pills (centered on Row A wire, plus Row B pills in true Stereo mode).
  static constexpr RectF inputNodeRect() noexcept   { return {40.0f, kRowAY + 16.0f, 64.0f, 32.0f}; }
  static constexpr RectF outputNodeRect() noexcept  { return {1016.0f, kRowAY + 16.0f, 64.0f, 32.0f}; }
  static constexpr RectF inputNodeRectB() noexcept  { return {40.0f, kRowBY + 16.0f, 64.0f, 32.0f}; }
  static constexpr RectF outputNodeRectB() noexcept { return {1016.0f, kRowBY + 16.0f, 64.0f, 32.0f}; }

  // 2-row x 6-column node grid.
  static RectF gridCellRect(int row, int col) noexcept
  {
    const int r = std::clamp(row, 0, 1);
    const int c = std::clamp(col, 0, kGridCols - 1);
    const float x = kGridStartX + static_cast<float>(c) * (kCardW + kColGap);
    const float y = (r == 0) ? kRowAY : kRowBY;
    return {x, y, kCardW, kCardH};
  }

  // Adaptive Stereo 4-row layout (rows 0=L main, 1=R main, 2=L split, 3=R split).
  // Uses 64 px circles when unsplit (2 rows) and smoothly scales to 52 px when 3-4 rows are active.
  static float stereoRowCenterY(int row, bool splitL, bool splitR) noexcept
  {
    if (!splitL && !splitR)
      return (row == 0 || row == 2) ? (kRowAY + kCardH * 0.5f) : (kRowBY + kCardH * 0.5f);
    if (splitL && !splitR)
    {
      constexpr float ys[4] = {136.0f, 340.0f, 218.0f, 340.0f};
      return ys[std::clamp(row, 0, 3)];
    }
    if (!splitL && splitR)
    {
      constexpr float ys[4] = {148.0f, 266.0f, 148.0f, 348.0f};
      return ys[std::clamp(row, 0, 3)];
    }
    constexpr float ys[4] = {126.0f, 286.0f, 200.0f, 360.0f};
    return ys[std::clamp(row, 0, 3)];
  }

  static RectF stereoCellRect(int row, int col, bool splitL, bool splitR) noexcept
  {
    const int c = std::clamp(col, 0, kGridCols - 1);
    const float d = (splitL || splitR) ? 52.0f : kCardW;
    const float cx = kGridStartX + static_cast<float>(c) * (kCardW + kColGap) + kCardW * 0.5f;
    const float cy = stereoRowCenterY(row, splitL, splitR);
    return {cx - d * 0.5f, cy - d * 0.5f, d, d};
  }

  static RectF stereoHandleRect(int col_boundary, float cy) noexcept
  {
    const float x = boundaryX(col_boundary);
    return {x - 11.0f, cy - 11.0f, 22.0f, 22.0f};
  }

  static float boundaryX(int col_boundary) noexcept
  {
    const int b = std::clamp(col_boundary, 0, kGridCols);
    if (b == 0)
      return kGridStartX - kColGap * 0.5f;
    if (b == kGridCols)
      return kGridStartX + static_cast<float>(kGridCols - 1) * (kCardW + kColGap) + kCardW + kColGap * 0.5f;
    return kGridStartX + static_cast<float>(b) * (kCardW + kColGap) - kColGap * 0.5f;
  }

  static RectF splitHandleRect(int split_col) noexcept
  {
    const float x = boundaryX(split_col);
    const float y = kRowAY + kCardH * 0.5f;
    return {x - 11.0f, y - 11.0f, 22.0f, 22.0f};
  }

  static RectF mergeHandleRect(int merge_col) noexcept
  {
    const float x = boundaryX(merge_col);
    const float y = kRowAY + kCardH * 0.5f;
    return {x - 11.0f, y - 11.0f, 22.0f, 22.0f};
  }

  static RectF slotBypassRect(const RectF& card) noexcept
  {
    return {card.right() - 18.0f, card.y + 2.0f, 16.0f, 16.0f};
  }

  static int nearestBoundary(float px) noexcept
  {
    int best = 0;
    float best_d = 1e9f;
    for (int b = 0; b <= kGridCols; ++b)
    {
      const float d = std::abs(px - boundaryX(b));
      if (d < best_d)
      {
        best_d = d;
        best = b;
      }
    }
    return best;
  }

  // Bottom floating inspector card layout (196 px tall for generous header & knob breathing room).
  static constexpr RectF inspectorHeaderRect() noexcept { return {32.0f, 446.0f, 340.0f, 168.0f}; }
  static constexpr RectF inspectorBodyRect() noexcept   { return {382.0f, 446.0f, 706.0f, 168.0f}; }

  // Left-aligned borderless tonal knob sub-cards right next to the control column (zero chasm!).
  static RectF inspectorKnobRect(int index, int total) noexcept
  {
    const auto body = inspectorBodyRect();
    const int n = std::max(1, total);
    const float gap = 8.0f;
    const float total_gaps = gap * static_cast<float>(n - 1);
    const float w = std::min(111.0f, (body.w - total_gaps) / static_cast<float>(n));
    return {body.x + static_cast<float>(index) * (w + gap), body.y + 4.0f, w, body.h - 8.0f};
  }

  // Floating overlay sheet bounds.
  static constexpr RectF librarySheetRect() noexcept  { return {14.0f, 76.0f, 1092.0f, 552.0f}; }
  static constexpr RectF tunerSheetRect() noexcept    { return {646.0f, 76.0f, 460.0f, 226.0f}; }
  static constexpr RectF cpuSheetRect() noexcept      { return {760.0f, 76.0f, 346.0f, 224.0f}; }
  static constexpr RectF templateSheetRect() noexcept { return {146.0f, 76.0f, 438.0f, 476.0f}; }
  static constexpr RectF t3kSheetRect() noexcept      { return {14.0f, 76.0f, 1092.0f, 552.0f}; }
  static constexpr RectF midiSheetRect() noexcept     { return {230.0f, 84.0f, 660.0f, 464.0f}; }
};
} // namespace namevo::ui
