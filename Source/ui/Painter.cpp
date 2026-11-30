#include "ui/Painter.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "NamEvoAssets.h"

namespace namevo::ui
{
namespace
{
juce::Colour col(uint32_t argb) noexcept { return juce::Colour(argb); }

float db_to_meter01(float db) noexcept
{
  return std::clamp((db + 60.0f) / 60.0f, 0.0f, 1.0f);
}
} // namespace

Fonts Fonts::load()
{
  Fonts f;
  f.sans_regular = juce::Typeface::createSystemTypefaceFor(
      NamEvoAssets::ChakraPetchRegular_ttf, NamEvoAssets::ChakraPetchRegular_ttfSize);
  f.sans_medium = juce::Typeface::createSystemTypefaceFor(
      NamEvoAssets::ChakraPetchMedium_ttf, NamEvoAssets::ChakraPetchMedium_ttfSize);
  f.sans_semibold = juce::Typeface::createSystemTypefaceFor(
      NamEvoAssets::ChakraPetchSemiBold_ttf, NamEvoAssets::ChakraPetchSemiBold_ttfSize);
  f.mono_regular = f.sans_medium;
  f.mono_medium = f.sans_semibold;
  return f;
}

juce::Font Fonts::sans(float size, int weight) const
{
  auto tf = (weight >= 600) ? sans_semibold : ((weight >= 500) ? sans_medium : sans_regular);
  return juce::Font(juce::FontOptions(tf).withHeight(size));
}

juce::Font Fonts::mono(float size, bool medium) const
{
  // Use Inter Tight exclusively throughout the app (including all numeric readouts).
  auto tf = medium ? sans_semibold : sans_medium;
  return juce::Font(juce::FontOptions(tf).withHeight(size + 0.5f));
}

void Painter::draw_nam_icon(juce::Graphics& g, float cx, float cy, uint32_t colour, float s)
{
  g.setColour(col(colour));
  const juce::Rectangle<float> box(cx - 20.0f * s, cy - 13.0f * s, 40.0f * s, 26.0f * s);
  g.drawRoundedRectangle(box, 4.0f * s, 2.1f * std::max(0.85f, s));
  g.drawLine(box.getX() + 4.0f * s, cy - 1.5f * s, box.getRight() - 4.0f * s, cy - 1.5f * s, 1.7f * std::max(0.85f, s));
  for (int i = -1; i <= 1; ++i)
    g.fillEllipse(cx + static_cast<float>(i) * 9.5f * s - 2.1f * s, cy + 3.5f * s, 4.2f * s, 4.2f * s);
}

void Painter::draw_ir_icon(juce::Graphics& g, float cx, float cy, uint32_t colour, float s)
{
  g.setColour(col(colour));
  const juce::Rectangle<float> box(cx - 17.0f * s, cy - 17.0f * s, 34.0f * s, 34.0f * s);
  g.drawRoundedRectangle(box, 4.0f * s, 2.1f * std::max(0.85f, s));
  const float off = 7.0f * s;
  const float r = 4.2f * s;
  g.fillEllipse(cx - off - r, cy - off - r, r * 2.0f, r * 2.0f);
  g.fillEllipse(cx + off - r, cy - off - r, r * 2.0f, r * 2.0f);
  g.fillEllipse(cx - off - r, cy + off - r, r * 2.0f, r * 2.0f);
  g.fillEllipse(cx + off - r, cy + off - r, r * 2.0f, r * 2.0f);
}

void Painter::draw_gate_icon(juce::Graphics& g, float cx, float cy, uint32_t colour, float s)
{
  g.setColour(col(colour));
  const juce::Rectangle<float> box(cx - 17.0f * s, cy - 13.0f * s, 34.0f * s, 26.0f * s);
  g.drawRoundedRectangle(box, 4.0f * s, 2.1f * std::max(0.85f, s));
  for (float x = -11.0f; x <= 7.0f; x += 6.0f)
    g.drawLine(cx + x * s, cy, cx + (x + 3.2f) * s, cy, 1.4f);
  juce::Path p;
  p.startNewSubPath(cx - 12.0f * s, cy + 7.0f * s);
  p.lineTo(cx - 5.0f * s, cy + 7.0f * s);
  p.lineTo(cx, cy - 7.5f * s);
  p.lineTo(cx + 5.0f * s, cy + 7.0f * s);
  p.lineTo(cx + 12.0f * s, cy + 7.0f * s);
  g.strokePath(p, juce::PathStrokeType(1.9f * std::max(0.85f, s), juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

void Painter::draw_glyph(juce::Graphics& g, PillIcon icon, float cx, float cy, uint32_t colour)
{
  g.setColour(col(colour));
  if (icon == PillIcon::Folder)
  {
    juce::Path p;
    p.startNewSubPath(cx - 8.0f, cy - 5.5f);
    p.lineTo(cx - 2.0f, cy - 5.5f);
    p.lineTo(cx, cy - 3.5f);
    p.lineTo(cx + 8.0f, cy - 3.5f);
    p.lineTo(cx + 8.0f, cy + 5.5f);
    p.lineTo(cx - 8.0f, cy + 5.5f);
    p.closeSubPath();
    g.strokePath(p, juce::PathStrokeType(1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
  }
  else if (icon == PillIcon::Tuner)
  {
    // Minimalist tuning fork icon.
    juce::Path p;
    p.startNewSubPath(cx - 4.0f, cy - 7.5f);
    p.lineTo(cx - 4.0f, cy - 1.0f);
    p.quadraticTo(cx - 4.0f, cy + 3.0f, cx, cy + 3.0f);
    p.quadraticTo(cx + 4.0f, cy + 3.0f, cx + 4.0f, cy - 1.0f);
    p.lineTo(cx + 4.0f, cy - 7.5f);
    g.strokePath(p, juce::PathStrokeType(1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.drawLine(cx, cy + 3.0f, cx, cy + 8.0f, 1.5f);
  }
  else if (icon == PillIcon::Power)
  {
    juce::Path arc;
    arc.addCentredArc(cx, cy + 0.5f, 6.0f, 6.0f, 0.0f, 0.65f, 5.63f, true);
    g.strokePath(arc, juce::PathStrokeType(1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.drawLine(cx, cy - 7.0f, cx, cy - 1.0f, 1.6f);
  }
  else if (icon == PillIcon::Trash)
  {
    g.drawLine(cx - 6.0f, cy - 4.5f, cx + 6.0f, cy - 4.5f, 1.4f);
    g.drawLine(cx - 2.5f, cy - 7.0f, cx + 2.5f, cy - 7.0f, 1.4f);
    g.drawRoundedRectangle(cx - 4.5f, cy - 4.5f, 9.0f, 11.0f, 1.5f, 1.4f);
  }
  else if (icon == PillIcon::Prev)
  {
    juce::Path p;
    p.startNewSubPath(cx + 2.5f, cy - 4.5f);
    p.lineTo(cx - 2.5f, cy);
    p.lineTo(cx + 2.5f, cy + 4.5f);
    g.strokePath(p, juce::PathStrokeType(1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
  }
  else if (icon == PillIcon::Next)
  {
    juce::Path p;
    p.startNewSubPath(cx - 2.5f, cy - 4.5f);
    p.lineTo(cx + 2.5f, cy);
    p.lineTo(cx - 2.5f, cy + 4.5f);
    g.strokePath(p, juce::PathStrokeType(1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
  }
  else if (icon == PillIcon::Cpu)
  {
    juce::Path arc;
    arc.addCentredArc(cx, cy + 2.0f, 7.0f, 7.0f, 0.0f, -2.2f, 2.2f, true);
    g.strokePath(arc, juce::PathStrokeType(1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.drawLine(cx, cy + 2.0f, cx + 4.0f, cy - 2.5f, 1.5f);
  }
  else if (icon == PillIcon::SpeakerOn || icon == PillIcon::SpeakerMuted)
  {
    juce::Path cone;
    cone.startNewSubPath(cx - 6.5f, cy - 2.5f);
    cone.lineTo(cx - 3.5f, cy - 2.5f);
    cone.lineTo(cx + 0.5f, cy - 6.0f);
    cone.lineTo(cx + 0.5f, cy + 6.0f);
    cone.lineTo(cx - 3.5f, cy + 2.5f);
    cone.lineTo(cx - 6.5f, cy + 2.5f);
    cone.closeSubPath();
    g.strokePath(cone, juce::PathStrokeType(1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    if (icon == PillIcon::SpeakerOn)
    {
      juce::Path w1, w2;
      w1.addCentredArc(cx + 1.5f, cy, 3.0f, 3.0f, 0.0f, 0.8f, 2.34f, true);
      w2.addCentredArc(cx + 1.5f, cy, 5.8f, 5.8f, 0.0f, 0.75f, 2.39f, true);
      g.strokePath(w1, juce::PathStrokeType(1.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
      g.strokePath(w2, juce::PathStrokeType(1.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
    else
    {
      g.drawLine(cx + 3.0f, cy - 2.5f, cx + 7.5f, cy + 2.5f, 1.6f);
      g.drawLine(cx + 7.5f, cy - 2.5f, cx + 3.0f, cy + 2.5f, 1.6f);
    }
  }
}

void Painter::paint_all(juce::Graphics& g, const Fonts& fonts, const EditorViewState& st)
{
  // Pure matte studio black outer canvas.
  g.setColour(col(palette::bg));
  g.fillRect(0.0f, 0.0f, Layout::kWidth, Layout::kHeight);

  paint_top_bar(g, fonts, st);
  paint_signal_chain(g, fonts, st);
  paint_inspector(g, fonts, st);

  if (st.open_overlay != OverlayKind::None)
    paint_overlay(g, fonts, st);
}

void Painter::draw_pill(juce::Graphics& g, const Fonts& fonts, const PillView& p, bool mono)
{
  const auto r = to_juce(p.rect);
  const bool light_fill = p.active && (p.accent == palette::white || p.accent == palette::gold || p.accent == palette::green);

  if (p.style == PillStyle::MiniPower)
  {
    const uint32_t bg = p.active ? p.accent : (p.hovered ? 0xFF333333 : 0xFF282828);
    g.setColour(col(bg));
    g.fillEllipse(r);
    const uint32_t ink = light_fill ? 0xFF0A0A0A : (p.active ? palette::text : 0xFF787878);
    g.setColour(col(ink));
    juce::Path arc;
    arc.addCentredArc(p.rect.cx(), p.rect.cy() + 0.4f, 4.0f, 4.0f, 0.0f, 0.7f, 5.58f, true);
    g.strokePath(arc, juce::PathStrokeType(1.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.drawLine(p.rect.cx(), p.rect.cy() - 4.8f, p.rect.cx(), p.rect.cy() - 0.6f, 1.4f);
    return;
  }

  if (p.style == PillStyle::CapsuleSeg || p.style == PillStyle::MiniSeg)
  {
    const float rad = r.getHeight() * 0.5f;
    if (p.active)
    {
      g.setColour(col(p.accent));
      g.fillRoundedRectangle(r, rad);
    }
    const uint32_t ink = light_fill ? 0xFF0A0A0A : (p.active ? palette::text : (p.hovered ? palette::text : palette::textSub));
    g.setColour(col(ink));
    const float fsz = (p.style == PillStyle::MiniSeg) ? 10.5f : 12.0f;
    g.setFont(fonts.sans(fsz, 600));
    g.drawText(p.label, r.toNearestInt(), juce::Justification::centred, true);
    return;
  }

  // Borderless tonal pill (with optional accent border for Add Block buttons).
  const uint32_t bg = p.active ? p.accent : (p.hovered ? palette::cardHover : palette::card);
  g.setColour(col(bg));
  g.fillRoundedRectangle(r, 8.0f);
  if (p.border_colour != 0)
  {
    g.setColour(col(p.border_colour));
    g.drawRoundedRectangle(r, 8.0f, 1.4f);
  }

  const uint32_t ink = light_fill ? 0xFF0A0A0A : (p.active ? palette::text : (p.hovered ? palette::text : palette::textSub));

  if (p.icon != PillIcon::None && p.label.isEmpty())
  {
    draw_glyph(g, p.icon, p.rect.cx(), p.rect.cy(), ink);
    return;
  }

  if (p.icon != PillIcon::None)
  {
    draw_glyph(g, p.icon, p.rect.x + 15.0f, p.rect.cy(), ink);
    g.setColour(col(ink));
    g.setFont(mono ? fonts.mono(11.5f, true) : fonts.sans(12.5f, 500));
    g.drawText(p.label, juce::Rectangle<float>(p.rect.x + 28.0f, p.rect.y, p.rect.w - 32.0f, p.rect.h).toNearestInt(),
               juce::Justification::centredLeft, true);
    return;
  }

  g.setColour(col(ink));
  g.setFont(mono ? fonts.mono(12.0f, true) : fonts.sans(12.5f, p.active ? 600 : 500));
  g.drawText(p.label, r.toNearestInt(), juce::Justification::centred, true);
}

void Painter::draw_knob(juce::Graphics& g, const Fonts& fonts, const KnobView& k)
{
  const auto& r = k.rect;
  if (k.has_card)
  {
    g.setColour(col(palette::card));
    g.fillRoundedRectangle(to_juce(r), 12.0f);
  }

  const float alpha = k.disabled ? 0.30f : 1.0f;
  const float cx = r.cx();
  const float cy = r.y + 54.0f;
  const float radius = 22.0f;

  constexpr float kStartAngle = -2.3561945f;
  constexpr float kEndAngle   =  2.3561945f;
  const float val_angle = kStartAngle + std::clamp(k.norm, 0.0f, 1.0f) * (kEndAngle - kStartAngle);

  // Subtle recessed inner dial.
  g.setColour(col(0xFF131313).withAlpha(alpha));
  g.fillEllipse(cx - radius + 4.0f, cy - radius + 4.0f, (radius - 4.0f) * 2.0f, (radius - 4.0f) * 2.0f);

  // Flat track arc.
  juce::Path track;
  track.addCentredArc(cx, cy, radius, radius, 0.0f, kStartAngle, kEndAngle, true);
  g.setColour(col(palette::trackBg).withAlpha(alpha));
  g.strokePath(track, juce::PathStrokeType(2.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

  // Flat value arc.
  const float arc_from = k.bipolar ? 0.0f : kStartAngle;
  if (std::abs(val_angle - arc_from) > 0.01f)
  {
    juce::Path val_arc;
    val_arc.addCentredArc(cx, cy, radius, radius, 0.0f,
                          std::min(arc_from, val_angle),
                          std::max(arc_from, val_angle), true);
    g.setColour(col(k.accent).withAlpha(alpha));
    g.strokePath(val_arc, juce::PathStrokeType(2.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
  }

  // Crisp pointer tick.
  const float px0 = cx + std::sin(val_angle) * 6.5f;
  const float py0 = cy - std::cos(val_angle) * 6.5f;
  const float px1 = cx + std::sin(val_angle) * (radius - 5.0f);
  const float py1 = cy - std::cos(val_angle) * (radius - 5.0f);
  g.setColour(col(palette::text).withAlpha(alpha));
  g.drawLine(px0, py0, px1, py1, 1.8f);

  // Value readout + label (Inter Tight exclusively).
  g.setColour(col(palette::text).withAlpha(alpha));
  g.setFont(fonts.sans(12.0f, 600));
  g.drawText(k.value_text,
             juce::Rectangle<float>(r.x + 4.0f, r.bottom() - 40.0f, r.w - 8.0f, 16.0f).toNearestInt(),
             juce::Justification::centred, true);

  g.setColour(col(palette::textSub).withAlpha(alpha));
  g.setFont(fonts.sans(11.5f, 500));
  g.drawText(k.label,
             juce::Rectangle<float>(r.x + 4.0f, r.bottom() - 22.0f, r.w - 8.0f, 15.0f).toNearestInt(),
             juce::Justification::centred, true);
}

void Painter::draw_h_meter(juce::Graphics& g, const Fonts& fonts, const RectF& r,
                           const char* tag, float level_db, bool clipped)
{
  g.setColour(col(palette::textSub));
  g.setFont(fonts.mono(9.5f, true));
  g.drawText(tag, juce::Rectangle<float>(r.x, r.y, 26.0f, r.h).toNearestInt(), juce::Justification::centredLeft);

  const RectF bar{r.x + 30.0f, r.y + 3.5f, r.w - 30.0f, r.h - 7.0f};
  g.setColour(col(palette::trackBg));
  g.fillRoundedRectangle(to_juce(bar), 3.5f);

  const float fill = db_to_meter01(level_db);
  if (fill > 0.005f)
  {
    const uint32_t c = clipped ? palette::namRed
                               : (level_db > -6.0f ? palette::gold : palette::green);
    g.setColour(col(c));
    g.fillRoundedRectangle(bar.x, bar.y, bar.w * fill, bar.h, 3.5f);
  }
}

void Painter::draw_correlation_bar(juce::Graphics& g, const RectF& r, float corr)
{
  g.setColour(col(palette::trackBg));
  g.fillRoundedRectangle(to_juce(r), 3.0f);

  const float mid = r.cx();
  const float clamped = std::clamp(corr, -1.0f, 1.0f);
  const float w = std::abs(clamped) * (r.w * 0.5f);
  const uint32_t c = (clamped >= 0.4f) ? palette::green
                                       : ((clamped >= 0.0f) ? palette::gold : palette::namRed);
  g.setColour(col(c));
  if (clamped >= 0.0f)
    g.fillRoundedRectangle(mid, r.y, w, r.h, 2.5f);
  else
    g.fillRoundedRectangle(mid - w, r.y, w, r.h, 2.5f);

  g.setColour(col(palette::textSub));
  g.fillRect(mid - 0.5f, r.y - 1.0f, 1.0f, r.h + 2.0f);
}

void Painter::paint_top_bar(juce::Graphics& g, const Fonts& fonts, const EditorViewState& st)
{
  // Floating borderless top card.
  g.setColour(col(palette::surface));
  g.fillRoundedRectangle(to_juce(Layout::topCardRect()), 14.0f);

  // Brand wordmark.
  const auto br = Layout::brandRect();
  g.setColour(col(palette::text));
  g.setFont(fonts.sans(18.5f, 600));
  g.drawText("NAM EVO", to_juce(br).toNearestInt(), juce::Justification::centredLeft);

  // Preset stepper (< | Name | >).
  draw_pill(g, fonts, {Layout::presetPrevRect(), "preset_prev", "", false, palette::white, st.hovered_id == "preset_prev", PillIcon::Prev});
  draw_pill(g, fonts, {Layout::presetNameRect(), "preset_name", st.preset_name,
                       st.open_overlay == OverlayKind::Templates, palette::white, st.hovered_id == "preset_name"});
  draw_pill(g, fonts, {Layout::presetNextRect(), "preset_next", "", false, palette::white, st.hovered_id == "preset_next", PillIcon::Next});

  // High-contrast monochrome rounded pill A / B toggle.
  {
    const auto ra = Layout::abARect();
    const auto rb = Layout::abBRect();
    const juce::Rectangle<float> capsule(ra.x, ra.y, rb.right() - ra.x, ra.h);
    g.setColour(col(palette::card));
    g.fillRoundedRectangle(capsule, capsule.getHeight() * 0.5f);

    const auto active_r = (st.active_ab == 0) ? ra : rb;
    const juce::Rectangle<float> thumb(active_r.x + 2.0f, active_r.y + 2.0f, active_r.w - 4.0f, active_r.h - 4.0f);
    g.setColour(col(palette::white));
    g.fillRoundedRectangle(thumb, thumb.getHeight() * 0.5f);

    g.setFont(fonts.sans(14.5f, 600));
    g.setColour(col(st.active_ab == 0 ? 0xFF0A0A0A : (st.hovered_id == "ab_a" ? palette::text : palette::textSub)));
    g.drawText("A", to_juce(ra).toNearestInt(), juce::Justification::centred);
    g.setColour(col(st.active_ab == 1 ? 0xFF0A0A0A : (st.hovered_id == "ab_b" ? palette::text : palette::textSub)));
    g.drawText("B", to_juce(rb).toNearestInt(), juce::Justification::centred);
  }

  // Center slim horizontal IN / OUT stereo meters (cleanly separated from signal chain!).
  const float in_pk = std::max(st.in_meter.peak_l_db, st.in_meter.peak_r_db);
  const float out_pk = std::max(st.out_meter.true_peak_l_db, st.out_meter.true_peak_r_db);
  draw_h_meter(g, fonts, Layout::topInMeterRect(),  "IN",  in_pk,  st.in_meter.clipped);
  draw_h_meter(g, fonts, Layout::topOutMeterRect(), "OUT", out_pk, st.out_meter.clipped);

  // Right icon-only Library & Tuner buttons + compact LUFS & CPU pills.
  draw_pill(g, fonts, {Layout::libraryPillRect(), "top_library", "",
                       st.open_overlay == OverlayKind::Library, palette::white, st.hovered_id == "top_library", PillIcon::Folder});
  draw_pill(g, fonts, {Layout::tunerPillRect(), "top_tuner", "",
                       st.open_overlay == OverlayKind::Tuner, palette::white, st.hovered_id == "top_tuner", PillIcon::Tuner});

  char lufs_buf[32];
  if (st.lufs.momentary_lufs > -99.0f)
    std::snprintf(lufs_buf, sizeof(lufs_buf), "%.1f LUFS", static_cast<double>(st.lufs.momentary_lufs));
  else
    std::snprintf(lufs_buf, sizeof(lufs_buf), "-- LUFS");
  draw_pill(g, fonts, {Layout::lufsPillRect(), "top_lufs", lufs_buf,
                       st.selected_target == InspectorTarget::OutputCalib, palette::white, st.hovered_id == "top_lufs"}, true);

  char cpu_buf[32];
  std::snprintf(cpu_buf, sizeof(cpu_buf), "%.1f%%", st.resource.cpu_pct_p50);
  draw_pill(g, fonts, {Layout::cpuPillRect(), "top_cpu", cpu_buf,
                       st.open_overlay == OverlayKind::CpuMonitor, palette::white, st.hovered_id == "top_cpu", PillIcon::Cpu}, true);
}

void Painter::paint_signal_chain(juce::Graphics& g, const Fonts& fonts, const EditorViewState& st)
{
  // Floating borderless center signal-chain card.
  g.setColour(col(palette::surface));
  g.fillRoundedRectangle(to_juce(Layout::chainCardRect()), 14.0f);

  const bool stereo_in = st.stereo_input;
  const bool st_split_l = stereo_in && st.stereo_splits[0].enabled;
  const bool st_split_r = stereo_in && st.stereo_splits[1].enabled;
  const bool compact = st_split_l || st_split_r;
  const float icon_scale = compact ? 0.78f : 1.0f;

  const float ya = stereo_in ? Layout::stereoRowCenterY(0, st_split_l, st_split_r) : (Layout::kRowAY + Layout::kCardH * 0.5f);
  const float yb = stereo_in ? Layout::stereoRowCenterY(1, st_split_l, st_split_r) : (Layout::kRowBY + Layout::kCardH * 0.5f);
  const RectF in_r{40.0f, ya - 16.0f, 64.0f, 32.0f};
  const RectF out_r{1016.0f, ya - 16.0f, 64.0f, 32.0f};
  const RectF in_rb{40.0f, yb - 16.0f, 64.0f, 32.0f};
  const RectF out_rb{1016.0f, yb - 16.0f, 64.0f, 32.0f};

  auto col_in_any_split = [&](int c) -> bool
  {
    if (stereo_in) return true;
    for (const auto& seg : st.split_segments)
      if (seg.enabled && c >= seg.split_col && c < seg.merge_col)
        return true;
    return false;
  };

  auto draw_branch = [&](int sc, int mc, float y_top, float y_bot)
  {
    const float sx = Layout::boundaryX(sc);
    const float mx = Layout::boundaryX(mc);
    const float rad = compact ? 14.0f : 18.0f;
    juce::Path branch;
    branch.startNewSubPath(sx, y_top);
    branch.lineTo(sx, y_bot - rad);
    branch.quadraticTo(sx, y_bot, sx + rad, y_bot);
    branch.lineTo(mx - rad, y_bot);
    branch.quadraticTo(mx, y_bot, mx, y_bot - rad);
    branch.lineTo(mx, y_top);
    g.setColour(col(palette::wireActive));
    g.strokePath(branch, juce::PathStrokeType(1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
  };

  // 1. Horizontal cable(s) & split branches.
  g.setColour(col(palette::wireActive));
  g.drawLine(in_r.right(), ya, out_r.x, ya, 1.8f);
  if (stereo_in)
  {
    g.drawLine(in_rb.right(), yb, out_rb.x, yb, 1.8f);
    if (st_split_l)
      draw_branch(st.stereo_splits[0].split_col, st.stereo_splits[0].merge_col, ya,
                  Layout::stereoRowCenterY(2, st_split_l, st_split_r));
    if (st_split_r)
      draw_branch(st.stereo_splits[1].split_col, st.stereo_splits[1].merge_col, yb,
                  Layout::stereoRowCenterY(3, st_split_l, st_split_r));
  }
  else
  {
    for (const auto& seg : st.split_segments)
      if (seg.enabled && seg.merge_col > seg.split_col)
        draw_branch(seg.split_col, seg.merge_col, ya, yb);
  }

  // 3. Crisp outlined rounded IN / OUT chain chips.
  auto draw_io_pill = [&](const RectF& r, const char* lbl, bool sel, uint32_t dot_col)
  {
    g.setColour(col(sel ? palette::white : 0xFF181818));
    g.fillRoundedRectangle(to_juce(r), r.h * 0.5f);
    g.setColour(col(sel ? palette::white : 0xFF525252));
    g.drawRoundedRectangle(to_juce(r), r.h * 0.5f, 1.5f);

    g.setColour(col(sel ? 0xFF0A0A0A : palette::text));
    g.setFont(fonts.sans(13.0f, 600));
    const float text_x = (dot_col != 0) ? (r.x + 8.0f) : r.x;
    const float text_w = (dot_col != 0) ? (r.w - 8.0f) : r.w;
    g.drawText(lbl, juce::Rectangle<float>(text_x, r.y, text_w, r.h).toNearestInt(), juce::Justification::centred);
    if (dot_col != 0)
    {
      g.setColour(col(dot_col));
      g.fillEllipse(r.x + 9.0f, r.cy() - 3.0f, 6.0f, 6.0f);
    }
  };
  const uint32_t mute_dot = st.input_muted ? palette::namRed : 0;
  const uint32_t lim_dot = (st.limiter_gr_db < -0.5f) ? palette::gold : 0;
  if (stereo_in)
  {
    draw_io_pill(in_r,   "IN L",  st.selected_target == InspectorTarget::InputGate, mute_dot);
    draw_io_pill(in_rb,  "IN R",  st.selected_target == InspectorTarget::InputGate, mute_dot);
    draw_io_pill(out_r,  "OUT L", st.selected_target == InspectorTarget::OutputCalib, lim_dot);
    draw_io_pill(out_rb, "OUT R", st.selected_target == InspectorTarget::OutputCalib, lim_dot);
  }
  else
  {
    draw_io_pill(in_r,  "IN",  st.selected_target == InspectorTarget::InputGate, mute_dot);
    draw_io_pill(out_r, "OUT", st.selected_target == InspectorTarget::OutputCalib, lim_dot);
  }

  // 4. Flat, Zero-Glow Circular Nodes (72 px in 1-2 row mode, 56 px in 3-4 row Stereo split mode).
  const int row_count = stereo_in ? core::SignalGraph::kMaxRows : 2;
  for (int row = 0; row < row_count; ++row)
  {
    for (int col_i = 0; col_i < Layout::kGridCols; ++col_i)
    {
      bool row_visible = true;
      if (!stereo_in)
      {
        const bool in_parallel_span = col_in_any_split(col_i);
        if (row == 1 && !in_parallel_span && !st.dragging_block)
          row_visible = false;
      }
      else
      {
        if (row == 2 && !(st_split_l && col_i >= st.stereo_splits[0].split_col && col_i < st.stereo_splits[0].merge_col))
          row_visible = false;
        if (row == 3 && !(st_split_r && col_i >= st.stereo_splits[1].split_col && col_i < st.stereo_splits[1].merge_col))
          row_visible = false;
      }
      if (!row_visible)
        continue;

      const auto r = stereo_in ? Layout::stereoCellRect(row, col_i, st_split_l, st_split_r)
                               : Layout::gridCellRect(row, col_i);
      const auto& card = st.slots[static_cast<std::size_t>(row)][static_cast<std::size_t>(col_i)];
      const bool sel = (st.selected_target == InspectorTarget::Slot &&
                        st.selected_path == row && st.selected_slot == col_i);
      const bool is_file_drop = (st.file_drag_hover && st.drop_target_path == row && st.drop_target_slot == col_i);
      const bool is_block_drop = (st.dragging_block && st.drag_hover_row == row && st.drag_hover_col == col_i &&
                                  !(st.drag_src_row == row && st.drag_src_col == col_i));
      const bool is_drag_src = (st.dragging_block && st.drag_src_row == row && st.drag_src_col == col_i);

      if (!card.enabled)
      {
        const float base_d = compact ? 36.0f : 44.0f;
        const float d = is_block_drop ? (base_d + 8.0f) : base_d;
        const RectF cr{r.cx() - d * 0.5f, r.cy() - d * 0.5f, d, d};
        g.setColour(col(is_block_drop ? palette::cardHover : palette::surface));
        g.fillEllipse(to_juce(cr));

        const uint32_t ring_c = is_file_drop ? palette::irBlue
                                             : ((is_block_drop || sel) ? palette::white : 0xFF454545);
        g.setColour(col(ring_c));
        g.drawEllipse(to_juce(cr), (is_file_drop || is_block_drop || sel) ? 1.8f : 1.5f);

        if (!stereo_in && is_block_drop && row == 1 && !col_in_any_split(col_i))
        {
          g.setColour(col(palette::white));
          g.setFont(fonts.sans(10.5f, 600));
          g.drawText("SPLIT", to_juce(cr).toNearestInt(), juce::Justification::centred);
        }
        else
        {
          const uint32_t plus_c = (is_block_drop || sel) ? palette::white : 0xFF808080;
          const float arm = compact ? 5.5f : 7.0f;
          juce::Path plus;
          plus.startNewSubPath(cr.cx() - arm, cr.cy());
          plus.lineTo(cr.cx() + arm, cr.cy());
          plus.startNewSubPath(cr.cx(), cr.cy() - arm);
          plus.lineTo(cr.cx(), cr.cy() + arm);
          g.setColour(col(plus_c));
          g.strokePath(plus, juce::PathStrokeType(1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
        continue;
      }

      const uint32_t accent = (card.kind == core::BlockKind::Nam)
                                  ? palette::namRed
                                  : ((card.kind == core::BlockKind::Ir) ? palette::irBlue : palette::green);
      const uint32_t eff_accent = card.bypassed ? palette::lineStrong : accent;

      g.setColour(col(sel ? palette::cardSel : palette::surface).withAlpha(is_drag_src ? 0.35f : 1.0f));
      g.fillEllipse(to_juce(r));

      const uint32_t border_c = (is_file_drop || is_block_drop) ? palette::white : eff_accent;
      const float border_w = (sel || is_file_drop || is_block_drop) ? 2.6f : 1.9f;
      g.setColour(col(border_c).withAlpha(is_drag_src ? 0.45f : 1.0f));
      g.drawEllipse(to_juce(r), border_w);

      if (card.kind == core::BlockKind::Nam)
        draw_nam_icon(g, r.cx(), r.cy(), eff_accent, icon_scale);
      else if (card.kind == core::BlockKind::Ir)
        draw_ir_icon(g, r.cx(), r.cy(), eff_accent, icon_scale);
      else
        draw_gate_icon(g, r.cx(), r.cy(), eff_accent, icon_scale);

      if (card.has_asset && !compact)
      {
        g.setColour(col(sel ? palette::text : palette::textSub));
        g.setFont(fonts.sans(11.0f, 500));
        g.drawText(card.title,
                   juce::Rectangle<float>(r.x - 20.0f, r.bottom() + 7.0f, r.w + 40.0f, 15.0f).toNearestInt(),
                   juce::Justification::centred, true);
      }
    }
  }

  // 5. Wire Junction Dots & Draggable S/M Handles (works in BOTH Mono and Stereo modes!).
  auto draw_junction = [&](const RectF& jr, const char* glyph, bool lit)
  {
    g.setColour(col(lit ? palette::white : palette::card));
    g.fillEllipse(to_juce(jr));
    g.setColour(col(lit ? palette::white : 0xFF525252));
    g.drawEllipse(to_juce(jr), 1.5f);
    g.setColour(col(lit ? 0xFF0A0A0A : palette::text));
    g.setFont(fonts.sans(11.0f, 600));
    g.drawText(glyph, to_juce(jr).toNearestInt(), juce::Justification::centred);
  };

  if (stereo_in)
  {
    for (int lane = 0; lane < 2; ++lane)
    {
      const float ly = (lane == 0) ? ya : yb;
      const auto& seg = st.stereo_splits[static_cast<std::size_t>(lane)];
      if (seg.enabled)
      {
        const bool seg_sel = (st.selected_target == InspectorTarget::SplitMerge && st.selected_stereo_lane == lane);
        const auto sr = Layout::stereoHandleRect(seg.split_col, ly);
        const auto mr = Layout::stereoHandleRect(seg.merge_col, ly);
        draw_junction(sr, "S", seg_sel || st.hovered_id == "st_split_h_" + juce::String(lane));
        draw_junction(mr, "M", seg_sel || st.hovered_id == "st_merge_h_" + juce::String(lane));
      }
      else
      {
        for (int b = 0; b < Layout::kGridCols; ++b)
        {
          const auto jr = Layout::stereoHandleRect(b, ly);
          const bool hov = (st.hovered_id == "st_wire_" + juce::String(lane) + "_" + juce::String(b));
          if (hov)
            draw_junction(jr, "S", true);
          else
          {
            g.setColour(col(palette::wireActive));
            g.fillEllipse(jr.cx() - 3.0f, jr.cy() - 3.0f, 6.0f, 6.0f);
          }
        }
      }
    }
  }
  else
  {
    int active_count = 0;
    int last_active = -1;
    for (int i = 0; i < core::SignalGraph::kMaxSplits; ++i)
    {
      if (st.split_segments[static_cast<std::size_t>(i)].enabled)
      {
        ++active_count;
        last_active = i;
      }
    }

    if (active_count < core::SignalGraph::kMaxSplits)
    {
      for (int b = 0; b < Layout::kGridCols; ++b)
      {
        if (col_in_any_split(b))
          continue;
        bool is_handle = false;
        for (const auto& seg : st.split_segments)
          if (seg.enabled && (seg.split_col == b || seg.merge_col == b))
            is_handle = true;
        if (is_handle)
          continue;

        const auto jr = Layout::splitHandleRect(b);
        const bool hov = (st.hovered_id == "wire_split_" + juce::String(b));
        if (hov)
          draw_junction(jr, "S", true);
        else
        {
          g.setColour(col(palette::wireActive));
          g.fillEllipse(jr.cx() - 3.0f, jr.cy() - 3.0f, 6.0f, 6.0f);
        }
      }
    }

    for (int i = 0; i < core::SignalGraph::kMaxSplits; ++i)
    {
      const auto& seg = st.split_segments[static_cast<std::size_t>(i)];
      if (!seg.enabled)
        continue;
      const bool seg_sel = (st.selected_target == InspectorTarget::SplitMerge && st.selected_stereo_lane < 0 && st.selected_split_idx == i);
      const auto sr = Layout::splitHandleRect(seg.split_col);
      const auto mr = Layout::mergeHandleRect(seg.merge_col);
      draw_junction(sr, "S", seg_sel || st.hovered_id == "split_handle_" + juce::String(i));
      draw_junction(mr, "M", seg_sel || st.hovered_id == "merge_handle_" + juce::String(i));

      if (i == last_active)
      {
        char cb[16];
        std::snprintf(cb, sizeof(cb), "%+.2f", static_cast<double>(st.phase_correlation));
        const uint32_t cc = (st.phase_correlation >= 0.4f) ? palette::green
                                                           : ((st.phase_correlation >= 0.0f) ? palette::gold : palette::namRed);
        g.setColour(col(cc));
        g.setFont(fonts.sans(10.5f, 600));
        g.drawText(cb, juce::Rectangle<float>(mr.cx() - 22.0f, mr.y - 20.0f, 44.0f, 15.0f).toNearestInt(),
                   juce::Justification::centred);
      }
    }
  }

  // 6. Floating drag ghost.
  if (st.dragging_block && st.drag_src_row >= 0 && st.drag_src_col >= 0)
  {
    const auto& card = st.slots[static_cast<std::size_t>(st.drag_src_row)][static_cast<std::size_t>(st.drag_src_col)];
    const uint32_t accent = (card.kind == core::BlockKind::Nam)
                                ? palette::namRed
                                : ((card.kind == core::BlockKind::Ir) ? palette::irBlue : palette::green);
    const RectF ghost{st.drag_cursor_x - Layout::kCardW * 0.5f, st.drag_cursor_y - Layout::kCardH * 0.5f,
                      Layout::kCardW, Layout::kCardH};
    g.setColour(col(palette::cardSel).withAlpha(0.92f));
    g.fillEllipse(to_juce(ghost));
    g.setColour(col(accent));
    g.drawEllipse(to_juce(ghost), 2.4f);
    if (card.kind == core::BlockKind::Nam)
      draw_nam_icon(g, ghost.cx(), ghost.cy(), accent);
    else if (card.kind == core::BlockKind::Ir)
      draw_ir_icon(g, ghost.cx(), ghost.cy(), accent);
    else
      draw_gate_icon(g, ghost.cx(), ghost.cy(), accent);
  }
}

void Painter::paint_inspector(juce::Graphics& g, const Fonts& fonts, const EditorViewState& st)
{
  // Floating borderless bottom inspector card (zero separator lines!).
  g.setColour(col(palette::surface));
  g.fillRoundedRectangle(to_juce(Layout::inspectorCardRect()), 14.0f);

  const auto hdr = Layout::inspectorHeaderRect();
  g.setColour(col(palette::text));
  g.setFont(fonts.sans(17.5f, 600));
  g.drawText(st.inspector_title,
             juce::Rectangle<float>(hdr.x, hdr.y + 18.0f, 160.0f, 28.0f).toNearestInt(),
             juce::Justification::centredLeft, true);

  // Unified group cards behind grouped knobs (Bass/Mid/Treble, Low/High Cut, Path A/B, 4-Band).
  for (const auto& gb : st.inspector_groups)
  {
    g.setColour(col(palette::card));
    g.fillRoundedRectangle(to_juce(gb.rect), 12.0f);
    if (gb.tag.isNotEmpty())
    {
      g.setColour(col(0xFF5E5E5E));
      g.setFont(fonts.sans(10.0f, 600));
      g.drawText(gb.tag, juce::Rectangle<float>(gb.rect.x + 12.0f, gb.rect.y + 6.0f, 120.0f, 14.0f).toNearestInt(),
                 juce::Justification::centredLeft);
    }
  }

  // Borderless tonal knob sub-cards on the right.
  for (const auto& k : st.inspector_knobs)
    draw_knob(g, fonts, k);

  // Capsule track backgrounds for rounded segmented toggles.
  for (const auto& cap : st.inspector_capsules)
  {
    g.setColour(col(cap.bg));
    g.fillRoundedRectangle(to_juce(cap.rect), cap.rect.h * 0.5f);
  }

  // Action icon buttons, segmented pills, and top-right card micro-controls (drawn over cards).
  for (const auto& p : st.inspector_pills)
    draw_pill(g, fonts, p);

  if (st.selected_target == InspectorTarget::SplitMerge && st.split_mode != core::SplitMode::Off)
  {
    const RectF corr_r{hdr.x + 148.0f, hdr.y + 79.0f, 126.0f, 6.0f};
    draw_correlation_bar(g, corr_r, st.phase_correlation);
    char info[32];
    std::snprintf(info, sizeof(info), "%+.2f", static_cast<double>(st.phase_correlation));
    g.setColour(col(st.phase_correlation >= 0.0f ? palette::green : palette::namRed));
    g.setFont(fonts.sans(12.0f, 600));
    g.drawText(info, juce::Rectangle<float>(corr_r.right() + 8.0f, hdr.y + 73.0f, 56.0f, 18.0f).toNearestInt(),
               juce::Justification::centredLeft);
  }
  else if (st.selected_target == InspectorTarget::Slot &&
           st.slots[static_cast<std::size_t>(st.selected_path)][static_cast<std::size_t>(st.selected_slot)].enabled &&
           st.slots[static_cast<std::size_t>(st.selected_path)][static_cast<std::size_t>(st.selected_slot)].kind == core::BlockKind::Gate &&
           st.gate_tel.learning)
  {
    const RectF prog{hdr.x + 150.0f, hdr.y + 79.0f, 184.0f, 6.0f};
    g.setColour(col(palette::trackBg));
    g.fillRoundedRectangle(to_juce(prog), 3.0f);
    g.setColour(col(palette::green));
    g.fillRoundedRectangle(prog.x, prog.y, prog.w * st.gate_tel.learn_progress, prog.h, 3.0f);
  }
  else if (st.selected_target == InspectorTarget::OutputCalib)
  {
    // 3 crisp LUFS metric tiles (Momentary, Short-Term, Integrated) on Tier 2.
    const float tile_w = (hdr.w - 16.0f) / 3.0f;
    const float tile_y = hdr.y + 62.0f;
    const float vals[3] = {st.lufs.momentary_lufs, st.lufs.short_term_lufs, st.lufs.integrated_lufs};
    const char* caps[3] = {"Momentary", "Short-Term", "Integrated"};
    for (int i = 0; i < 3; ++i)
    {
      const RectF tr{hdr.x + static_cast<float>(i) * (tile_w + 8.0f), tile_y, tile_w, 50.0f};
      g.setColour(col(palette::card));
      g.fillRoundedRectangle(to_juce(tr), 10.0f);

      char nb[24];
      if (vals[i] > -99.0f)
        std::snprintf(nb, sizeof(nb), "%.1f", static_cast<double>(vals[i]));
      else
        std::snprintf(nb, sizeof(nb), "--");

      g.setColour(col(palette::text));
      g.setFont(fonts.sans(14.5f, 600));
      g.drawText(nb, juce::Rectangle<float>(tr.x, tr.y + 8.0f, tr.w, 18.0f).toNearestInt(), juce::Justification::centred);

      g.setColour(col(palette::textSub));
      g.setFont(fonts.sans(10.5f, 500));
      g.drawText(caps[i], juce::Rectangle<float>(tr.x, tr.y + 28.0f, tr.w, 15.0f).toNearestInt(), juce::Justification::centred);
    }
  }
}

void Painter::paint_overlay(juce::Graphics& g, const Fonts& fonts, const EditorViewState& st)
{
  g.setColour(col(palette::scrim));
  g.fillRect(0.0f, Layout::kTopBarH, Layout::kWidth, Layout::kHeight - Layout::kTopBarH);

  if (st.open_overlay == OverlayKind::Library)
  {
    const auto r = Layout::librarySheetRect();
    g.setColour(col(palette::overlayBg));
    g.fillRoundedRectangle(to_juce(r), 14.0f);

    // Header: Library + [NAM | IR] capsule + [+ Folder] + [x]
    g.setColour(col(palette::text));
    g.setFont(fonts.sans(16.5f, 600));
    g.drawText("Library", juce::Rectangle<float>(r.x + 16.0f, r.y + 13.0f, 74.0f, 26.0f).toNearestInt(),
               juce::Justification::centredLeft);

    const RectF tab_cap{r.x + 92.0f, r.y + 13.0f, 100.0f, 26.0f};
    g.setColour(col(palette::card));
    g.fillRoundedRectangle(to_juce(tab_cap), 13.0f);
    draw_pill(g, fonts, {{tab_cap.x + 2.0f, tab_cap.y + 2.0f, 52.0f, 22.0f}, "lib_tab_nam", "NAM",
                         st.library_tab == plugin::AssetKind::Nam, palette::namRed,
                         st.hovered_id == "lib_tab_nam", PillIcon::None, PillStyle::CapsuleSeg});
    draw_pill(g, fonts, {{tab_cap.x + 54.0f, tab_cap.y + 2.0f, 44.0f, 22.0f}, "lib_tab_ir", "IR",
                         st.library_tab == plugin::AssetKind::Ir, palette::irBlue,
                         st.hovered_id == "lib_tab_ir", PillIcon::None, PillStyle::CapsuleSeg});

    draw_pill(g, fonts, {{r.right() - 196.0f, r.y + 13.0f, 68.0f, 26.0f}, "lib_open_file", "Open File",
                         false, palette::white, st.hovered_id == "lib_open_file"});
    draw_pill(g, fonts, {{r.right() - 122.0f, r.y + 13.0f, 74.0f, 26.0f}, "lib_add_folder", "+ Folder",
                         false, palette::white, st.hovered_id == "lib_add_folder"});
    draw_pill(g, fonts, {{r.right() - 42.0f, r.y + 13.0f, 26.0f, 26.0f}, "overlay_close", "x",
                         false, palette::namRed, st.hovered_id == "overlay_close"});

    // Search bar (y = r.y + 49, h = 30)
    const RectF srch{r.x + 16.0f, r.y + 49.0f, r.w - 32.0f, 30.0f};
    g.setColour(col(palette::card));
    g.fillRoundedRectangle(to_juce(srch), 8.0f);
    if (st.library_search_focused)
    {
      g.setColour(col(0xFF4A4A4A));
      g.drawRoundedRectangle(to_juce(srch), 8.0f, 1.2f);
    }
    g.setColour(col(0xFF707070));
    g.drawEllipse(srch.x + 10.0f, srch.cy() - 5.5f, 9.0f, 9.0f, 1.4f);
    g.drawLine(srch.x + 17.5f, srch.cy() + 2.0f, srch.x + 21.5f, srch.cy() + 6.0f, 1.4f);

    const bool has_q = st.library_search.isNotEmpty();
    g.setColour(col(has_q ? palette::text : palette::textDim));
    g.setFont(fonts.sans(12.5f, 500));
    const juce::String search_disp = has_q ? (st.library_search + (st.library_search_focused ? "|" : ""))
                                           : (st.library_search_focused ? "|" : "Search models & folders...");
    g.drawText(search_disp,
               juce::Rectangle<float>(srch.x + 28.0f, srch.y, srch.w - 56.0f, srch.h).toNearestInt(),
               juce::Justification::centredLeft, true);
    if (has_q)
    {
      const RectF clr{srch.right() - 26.0f, srch.y + 3.0f, 24.0f, 24.0f};
      g.setColour(col(st.hovered_id == "lib_search_clear" ? palette::text : palette::textSub));
      g.setFont(fonts.sans(13.0f, 600));
      g.drawText("x", to_juce(clr).toNearestInt(), juce::Justification::centred);
    }

    // Navigation & breadcrumb bar (y = r.y + 87, h = 28)
    const RectF nav{r.x + 16.0f, r.y + 87.0f, r.w - 32.0f, 28.0f};
    g.setColour(col(palette::card));
    g.fillRoundedRectangle(to_juce(nav), 8.0f);

    const bool can_back = st.library_current_dir.isNotEmpty() && !has_q;
    const RectF back_r{nav.x + 2.0f, nav.y + 2.0f, 24.0f, 24.0f};
    if (can_back && st.hovered_id == "lib_back")
    {
      g.setColour(col(palette::cardHover));
      g.fillRoundedRectangle(to_juce(back_r), 6.0f);
    }
    draw_glyph(g, PillIcon::Prev, back_r.cx(), back_r.cy(), can_back ? palette::text : 0xFF3E3E3E);

    juce::String crumb_str;
    if (has_q)
    {
      crumb_str = "Search results";
    }
    else
    {
      for (std::size_t i = 0; i < st.library_breadcrumbs.size(); ++i)
      {
        if (i > 0) crumb_str += "  >  ";
        crumb_str += st.library_breadcrumbs[i];
      }
      if (crumb_str.isEmpty()) crumb_str = "Folders";
    }
    g.setColour(col(palette::text));
    g.setFont(fonts.sans(12.0f, 600));
    g.drawText(crumb_str,
               juce::Rectangle<float>(nav.x + 30.0f, nav.y, nav.w - 122.0f, nav.h).toNearestInt(),
               juce::Justification::centredLeft, true);

    g.setColour(col(palette::textDim));
    g.setFont(fonts.sans(11.0f, 500));
    g.drawText(st.library_count_text,
               juce::Rectangle<float>(nav.right() - 92.0f, nav.y, 84.0f, nav.h).toNearestInt(),
               juce::Justification::centredRight, true);

    // Scrollable hierarchical folder & file list (y = r.y + 123)
    const float list_y = r.y + 123.0f;
    const float row_h = 34.0f;
    const int max_rows = static_cast<int>((r.bottom() - list_y - 14.0f) / row_h);
    if (st.library_rows.empty())
    {
      g.setColour(col(palette::textDim));
      g.setFont(fonts.sans(13.0f, 500));
      const juce::String empty_msg = has_q ? "No matching files found"
                                           : "Click + Folder to add your NAM or IR folders";
      g.drawText(empty_msg,
                 juce::Rectangle<float>(r.x + 24.0f, list_y + 40.0f, r.w - 48.0f, 40.0f).toNearestInt(),
                 juce::Justification::centred);
    }
    else
    {
      const uint32_t dot_col = (st.library_tab == plugin::AssetKind::Nam) ? palette::namRed : palette::irBlue;
      for (int i = 0; i < max_rows; ++i)
      {
        const int idx = st.library_scroll + i;
        if (idx >= static_cast<int>(st.library_rows.size()))
          break;
        const auto& e = st.library_rows[static_cast<std::size_t>(idx)];
        const RectF row{r.x + 16.0f, list_y + static_cast<float>(i) * row_h, r.w - 32.0f, row_h - 4.0f};
        const bool hov = (st.hovered_id == "lib_row_" + juce::String(i));
        const bool hov_rm = (st.hovered_id == "lib_rm_" + juce::String(i));
        g.setColour(col((e.is_active || hov || hov_rm) ? palette::cardHover : palette::card));
        g.fillRoundedRectangle(to_juce(row), 8.0f);
        if (e.is_active)
        {
          g.setColour(col(palette::white));
          g.drawRoundedRectangle(to_juce(row), 8.0f, 1.5f);
        }

        if (e.is_folder)
        {
          draw_glyph(g, PillIcon::Folder, row.x + 17.0f, row.cy(), palette::textSub);
          g.setColour(col(palette::text));
          g.setFont(fonts.sans(12.5f, 600));
          g.drawText(e.name, juce::Rectangle<float>(row.x + 34.0f, row.y, row.w - 124.0f, row.h).toNearestInt(),
                     juce::Justification::centredLeft, true);

          if (e.has_active_child)
          {
            g.setColour(col(dot_col));
            g.fillEllipse(row.right() - 86.0f, row.cy() - 3.5f, 7.0f, 7.0f);
          }

          g.setColour(col(palette::textDim));
          g.setFont(fonts.sans(11.5f, 500));
          g.drawText(e.meta, juce::Rectangle<float>(row.right() - 76.0f, row.y, 42.0f, row.h).toNearestInt(),
                     juce::Justification::centredRight, true);

          if (e.is_root)
          {
            const RectF rm_r{row.right() - 28.0f, row.y + 3.0f, 24.0f, 24.0f};
            if (hov_rm)
            {
              g.setColour(col(0xFF2D1818));
              g.fillRoundedRectangle(to_juce(rm_r), 6.0f);
            }
            draw_glyph(g, PillIcon::Trash, rm_r.cx(), rm_r.cy(), hov_rm ? palette::namRed : palette::textDim);
          }
          else
          {
            draw_glyph(g, PillIcon::Next, row.right() - 15.0f, row.cy(), palette::textDim);
          }
        }
        else
        {
          g.setColour(col(dot_col));
          g.fillEllipse(row.x + 12.0f, row.cy() - 3.5f, 7.0f, 7.0f);

          g.setColour(col(palette::text));
          g.setFont(fonts.sans(12.5f, e.is_active ? 600 : 500));
          const float right_pad = e.is_active ? 36.0f : (e.meta.isNotEmpty() ? 124.0f : 12.0f);
          g.drawText(e.name, juce::Rectangle<float>(row.x + 28.0f, row.y, row.w - 28.0f - right_pad, row.h).toNearestInt(),
                     juce::Justification::centredLeft, true);

          if (e.is_active)
          {
            // Small crisp 16x16 white circular tick icon.
            const float cx = row.right() - 18.0f;
            const float cy = row.cy();
            g.setColour(col(palette::white));
            g.fillEllipse(cx - 8.0f, cy - 8.0f, 16.0f, 16.0f);
            juce::Path tick;
            tick.startNewSubPath(cx - 3.8f, cy + 0.2f);
            tick.lineTo(cx - 1.0f, cy + 3.0f);
            tick.lineTo(cx + 4.0f, cy - 2.6f);
            g.setColour(col(0xFF0A0A0A));
            g.strokePath(tick, juce::PathStrokeType(1.7f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
          }
          else if (e.meta.isNotEmpty())
          {
            g.setColour(col(palette::textDim));
            g.setFont(fonts.sans(11.0f, 500));
            g.drawText(e.meta, juce::Rectangle<float>(row.right() - 118.0f, row.y, 108.0f, row.h).toNearestInt(),
                       juce::Justification::centredRight, true);
          }
        }
      }
    }
  }
  else if (st.open_overlay == OverlayKind::Tuner)
  {
    const auto r = Layout::tunerSheetRect();
    g.setColour(col(palette::overlayBg));
    g.fillRoundedRectangle(to_juce(r), 14.0f);

    g.setColour(col(palette::textSub));
    g.setFont(fonts.sans(12.0f, 600));
    g.drawText("TUNER  (A4 = 440 Hz)", juce::Rectangle<float>(r.x + 18.0f, r.y + 14.0f, 200.0f, 20.0f).toNearestInt(),
               juce::Justification::centredLeft);

    const bool in_tune = st.tuner.valid && std::abs(st.tuner.cents) <= 3.0f;
    g.setColour(col(in_tune ? palette::green : palette::text));
    g.setFont(fonts.sans(42.0f, 600));
    const juce::String note_str = st.tuner.valid ? (juce::String(st.tuner.note_name) + juce::String(st.tuner.octave)) : "--";
    g.drawText(note_str, juce::Rectangle<float>(r.x, r.y + 38.0f, r.w, 50.0f).toNearestInt(),
               juce::Justification::centred);

    const RectF bar{r.x + 26.0f, r.y + 106.0f, r.w - 52.0f, 8.0f};
    g.setColour(col(palette::trackBg));
    g.fillRoundedRectangle(to_juce(bar), 4.0f);
    g.setColour(col(palette::textSub));
    g.fillRect(bar.cx() - 1.0f, bar.y - 3.0f, 2.0f, bar.h + 6.0f);
    if (st.tuner.valid)
    {
      const float norm = std::clamp((st.tuner.cents + 50.0f) / 100.0f, 0.0f, 1.0f);
      const float px = bar.x + norm * bar.w;
      g.setColour(col(in_tune ? palette::green : palette::namRed));
      g.fillEllipse(px - 5.5f, bar.cy() - 5.5f, 11.0f, 11.0f);
    }

    char hz_buf[48];
    if (st.tuner.valid)
      std::snprintf(hz_buf, sizeof(hz_buf), "%.2f Hz  |  %+.1f cents",
                    static_cast<double>(st.tuner.freq_hz), static_cast<double>(st.tuner.cents));
    else
      std::snprintf(hz_buf, sizeof(hz_buf), "Play a note...");
    g.setColour(col(palette::textSub));
    g.setFont(fonts.mono(11.0f, false));
    g.drawText(hz_buf, juce::Rectangle<float>(r.x, r.y + 132.0f, r.w, 22.0f).toNearestInt(),
               juce::Justification::centred);
  }
  else if (st.open_overlay == OverlayKind::CpuMonitor)
  {
    const auto r = Layout::cpuSheetRect();
    g.setColour(col(palette::overlayBg));
    g.fillRoundedRectangle(to_juce(r), 14.0f);

    g.setColour(col(palette::text));
    g.setFont(fonts.sans(14.0f, 600));
    g.drawText("RESOURCE MONITOR", juce::Rectangle<float>(r.x + 18.0f, r.y + 14.0f, 220.0f, 22.0f).toNearestInt(),
               juce::Justification::centredLeft);

    auto draw_stat = [&](int row, const char* key, const juce::String& val, uint32_t vc = palette::text)
    {
      const float y = r.y + 48.0f + static_cast<float>(row) * 26.0f;
      g.setColour(col(palette::textSub));
      g.setFont(fonts.sans(12.5f, 400));
      g.drawText(key, juce::Rectangle<float>(r.x + 18.0f, y, 140.0f, 20.0f).toNearestInt(),
                 juce::Justification::centredLeft);
      g.setColour(col(vc));
      g.setFont(fonts.mono(12.0f, true));
      g.drawText(val, juce::Rectangle<float>(r.x + 160.0f, y, r.w - 178.0f, 20.0f).toNearestInt(),
                 juce::Justification::centredRight);
    };

    char b1[48], b2[48], b3[48], b4[48];
    std::snprintf(b1, sizeof(b1), "%.2f%%  (p99 %.2f%%)", st.resource.cpu_pct_p50, st.resource.cpu_pct_p99);
    std::snprintf(b2, sizeof(b2), "%.1f us / %.0f us", st.resource.last_us, st.resource.budget_us);
    std::snprintf(b3, sizeof(b3), "%d smp  (%.2f ms)", st.resource.latency_samples, st.resource.latency_ms);
    std::snprintf(b4, sizeof(b4), "%.1f kHz  /  %d smp", st.resource.sample_rate * 0.001, st.resource.block_size);

    draw_stat(0, "Audio CPU Load", b1, st.resource.cpu_pct_p50 > 50.0 ? palette::gold : palette::green);
    draw_stat(1, "Block Time", b2);
    draw_stat(2, "Total Latency (PDC)", b3);
    draw_stat(3, "Audio Engine", b4);
    draw_stat(4, "Deadline XRuns", juce::String(static_cast<int64_t>(st.resource.xruns)),
              st.resource.xruns > 0 ? palette::namRed : palette::green);
    draw_stat(5, "Idle Gate Fast-Path", st.gate_tel.gate_closed ? "ACTIVE (0.04 us)" : "STANDBY",
              st.gate_tel.gate_closed ? palette::green : palette::textSub);
  }
  else if (st.open_overlay == OverlayKind::Templates)
  {
    const auto r = Layout::templateSheetRect();
    g.setColour(col(palette::overlayBg));
    g.fillRoundedRectangle(to_juce(r), 12.0f);

    const char* names[4] = {"Single Amp + Cab", "Dual Stereo Amp", "Dual Blended Cab", "Bass Crossover Split"};
    for (int i = 0; i < 4; ++i)
    {
      const RectF row{r.x + 8.0f, r.y + 8.0f + static_cast<float>(i) * 38.0f, r.w - 16.0f, 32.0f};
      draw_pill(g, fonts, {row, "tmpl_" + juce::String(i), names[i],
                           st.preset_name == names[i], palette::white, st.hovered_id == "tmpl_" + juce::String(i)});
    }
  }
}
} // namespace namevo::ui
