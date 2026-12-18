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

// Crisp single-line text without JUCE's 0.7x horizontal glyph squishing.
void draw_crisp_text(juce::Graphics& g, const juce::String& text,
                     juce::Rectangle<float> r, juce::Justification just)
{
  g.drawFittedText(text, r.toNearestInt(), just, 1, 1.0f);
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
  const float scale = s * 0.96f;
  const float r = 3.1f * scale;
  const float line_w = 1.65f * std::max(0.82f, s);
  const float ring_w = 1.85f * std::max(0.82f, s);

  struct Node { float x; float y; };
  const Node nodes[6] = {
    { cx - 13.5f * scale, cy - 7.8f * scale },  // 0: L top
    { cx - 13.5f * scale, cy + 7.8f * scale },  // 1: L bot
    { cx,                 cy - 13.0f * scale }, // 2: M top
    { cx,                 cy },                 // 3: M mid
    { cx,                 cy + 13.0f * scale }, // 4: M bot
    { cx + 13.5f * scale, cy },                 // 5: R mid
  };
  constexpr int edges[9][2] = {
    { 0, 2 }, { 0, 3 }, { 0, 4 },
    { 1, 2 }, { 1, 4 },
    { 3, 4 },
    { 2, 5 }, { 3, 5 }, { 4, 5 },
  };

  for (const auto& e : edges)
  {
    const auto& a = nodes[e[0]];
    const auto& b = nodes[e[1]];
    const float dx = b.x - a.x;
    const float dy = b.y - a.y;
    const float dist = std::hypot(dx, dy);
    if (dist <= r * 2.0f + 0.1f)
      continue;
    const float ux = dx / dist;
    const float uy = dy / dist;
    g.drawLine(a.x + ux * r, a.y + uy * r, b.x - ux * r, b.y - uy * r, line_w);
  }
  for (const auto& n : nodes)
    g.drawEllipse(n.x - r, n.y - r, r * 2.0f, r * 2.0f, ring_w);
}

void Painter::draw_ir_icon(juce::Graphics& g, float cx, float cy, uint32_t colour, float s)
{
  g.setColour(col(colour));
  const float scale = s * 0.96f;
  juce::Path p;
  p.startNewSubPath(cx - 16.0f * scale, cy);
  p.lineTo(cx - 11.5f * scale, cy);
  p.lineTo(cx - 8.5f * scale, cy - 14.5f * scale);
  p.lineTo(cx - 4.5f * scale, cy + 11.5f * scale);
  p.lineTo(cx - 0.5f * scale, cy - 8.5f * scale);
  p.lineTo(cx + 3.5f * scale, cy + 5.5f * scale);
  p.lineTo(cx + 7.5f * scale, cy - 3.5f * scale);
  p.lineTo(cx + 11.0f * scale, cy + 1.5f * scale);
  p.lineTo(cx + 14.0f * scale, cy);
  p.lineTo(cx + 16.0f * scale, cy);
  g.strokePath(p, juce::PathStrokeType(2.1f * std::max(0.85f, s),
                                       juce::PathStrokeType::curved,
                                       juce::PathStrokeType::rounded));
}

void Painter::draw_gate_icon(juce::Graphics& g, float cx, float cy, uint32_t colour, float s)
{
  g.setColour(col(colour));
  const float scale = s * 0.96f;
  const float stroke_w = 2.2f * std::max(0.85f, s);
  const juce::PathStrokeType stroke(stroke_w, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);

  // Center acoustic barrier line.
  juce::Path bar;
  bar.startNewSubPath(cx, cy - 15.0f * scale);
  bar.lineTo(cx, cy + 15.0f * scale);
  g.strokePath(bar, stroke);

  // Symmetric 2-arc sound waves on each side facing the barrier.
  auto draw_arc = [&](float sign, float end_x, float end_y, float ctrl_x) {
    juce::Path arc;
    arc.startNewSubPath(cx + sign * end_x * scale, cy - end_y * scale);
    arc.quadraticTo(cx + sign * ctrl_x * scale, cy, cx + sign * end_x * scale, cy + end_y * scale);
    g.strokePath(arc, stroke);
  };
  draw_arc(-1.0f, 9.2f, 10.8f, 3.6f);
  draw_arc(-1.0f, 14.2f, 6.5f, 10.0f);
  draw_arc(1.0f, 9.2f, 10.8f, 3.6f);
  draw_arc(1.0f, 14.2f, 6.5f, 10.0f);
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
  else if (icon == PillIcon::Save)
  {
    juce::Path body;
    body.startNewSubPath(cx - 5.5f, cy - 5.5f);
    body.lineTo(cx + 3.2f, cy - 5.5f);
    body.lineTo(cx + 5.5f, cy - 3.2f);
    body.lineTo(cx + 5.5f, cy + 5.5f);
    body.lineTo(cx - 5.5f, cy + 5.5f);
    body.closeSubPath();
    g.strokePath(body, juce::PathStrokeType(1.45f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.drawRect(cx - 3.0f, cy - 5.5f, 5.5f, 3.6f, 1.25f);
    g.drawRect(cx - 3.2f, cy + 1.0f, 6.4f, 4.5f, 1.25f);
  }
  else if (icon == PillIcon::Monitor)
  {
    // Crisp PC Monitor icon: screen + neck + stand base.
    g.drawRoundedRectangle(cx - 6.8f, cy - 5.6f, 13.6f, 8.8f, 1.6f, 1.45f);
    g.drawLine(cx, cy + 3.2f, cx, cy + 5.8f, 1.5f);
    g.drawLine(cx - 3.6f, cy + 5.8f, cx + 3.6f, cy + 5.8f, 1.5f);
  }
  else if (icon == PillIcon::T3kLogo)
  {
    static const juce::Image t3k_img =
        juce::ImageCache::getFromMemory(NamEvoAssets::t3k_logo_png, NamEvoAssets::t3k_logo_pngSize);
    if (t3k_img.isValid())
    {
      g.setImageResamplingQuality(juce::Graphics::highResamplingQuality);
      const float w = 24.0f;
      const float h = w * (static_cast<float>(t3k_img.getHeight()) / std::max(1.0f, static_cast<float>(t3k_img.getWidth())));
      g.drawImage(t3k_img, juce::Rectangle<float>(cx - w * 0.5f, cy - h * 0.5f, w, h),
                  juce::RectanglePlacement::centred);
    }
  }
  else if (icon == PillIcon::Settings)
  {
    // Crisp 8-tooth vector gear icon.
    g.drawEllipse(cx - 2.6f, cy - 2.6f, 5.2f, 5.2f, 1.45f);
    g.drawEllipse(cx - 5.2f, cy - 5.2f, 10.4f, 10.4f, 1.35f);
    constexpr float kTwoPi = 6.28318530718f;
    for (int i = 0; i < 8; ++i)
    {
      const float a = static_cast<float>(i) * (kTwoPi / 8.0f);
      const float ca = std::cos(a);
      const float sa = std::sin(a);
      g.drawLine(cx + ca * 5.1f, cy + sa * 5.1f, cx + ca * 7.2f, cy + sa * 7.2f, 1.7f);
    }
  }
  else if (icon == PillIcon::Midi)
  {
    // Crisp 5-pin DIN MIDI connector icon.
    g.drawEllipse(cx - 6.8f, cy - 6.8f, 13.6f, 13.6f, 1.35f);
    constexpr float kAngles[5] = { 3.14159f, 2.35619f, 1.57080f, 0.78540f, 0.0f };
    for (float a : kAngles)
    {
      const float px = cx + std::cos(a) * 3.8f;
      const float py = cy - std::sin(a) * 3.8f + 0.8f;
      g.fillEllipse(px - 1.05f, py - 1.05f, 2.1f, 2.1f);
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

  // MIDI Learn armed banner (top-center, always on top so user sees what's listening).
  if (st.midi_learning)
  {
    const juce::String msg = "MIDI Learn: Press a footswitch or move a CC pedal for [" +
                             st.midi_learn_target_label + "]   (Esc to cancel)";
    const auto f = fonts.sans(13.0f, 600);
    const float tw = std::ceil(juce::GlyphArrangement::getStringWidth(f, msg));
    const float pw = std::clamp(tw + 110.0f, 340.0f, Layout::kWidth - 64.0f);
    const RectF br{(Layout::kWidth - pw) * 0.5f, 84.0f, pw, 36.0f};

    g.setColour(juce::Colours::black.withAlpha(0.6f));
    g.fillRoundedRectangle(br.x + 2.0f, br.y + 4.0f, br.w, br.h, 10.0f);
    g.setColour(col(0xFF141B24));
    g.fillRoundedRectangle(to_juce(br), 10.0f);
    g.setColour(col(palette::irBlue));
    g.drawRoundedRectangle(to_juce(br), 10.0f, 1.4f);

    g.setColour(col(palette::irBlue));
    g.fillEllipse(br.x + 14.0f, br.cy() - 4.0f, 8.0f, 8.0f);

    g.setColour(col(palette::text));
    g.setFont(f);
    draw_crisp_text(g, msg, {br.x + 28.0f, br.y, br.w - 96.0f, br.h}, juce::Justification::centredLeft);

    draw_pill(g, fonts, {{br.right() - 64.0f, br.y + 5.0f, 56.0f, 26.0f}, "midi_learn_cancel", "Cancel",
                         false, palette::white, st.hovered_id == "midi_learn_cancel"});
  }
  // Global floating toast pill (visible over both main canvas and browser overlays).
  else if (st.global_toast_ticks > 0 && st.global_toast.isNotEmpty())
  {
    const float alpha = std::clamp(static_cast<float>(st.global_toast_ticks) / 35.0f, 0.0f, 1.0f);
    const auto f = fonts.sans(13.0f, 600);
    const float tw = std::ceil(juce::GlyphArrangement::getStringWidth(f, st.global_toast));
    const float pw = std::clamp(tw + 52.0f, 220.0f, Layout::kWidth - 64.0f);
    const float ph = 36.0f;
    const RectF tr{(Layout::kWidth - pw) * 0.5f, 84.0f, pw, ph};

    g.setColour(juce::Colours::black.withAlpha(0.55f * alpha));
    g.fillRoundedRectangle(tr.x + 2.0f, tr.y + 4.0f, tr.w, tr.h, 10.0f);

    g.setColour(col(st.global_toast_warning ? 0xFF1A1612 : 0xFF161616).withAlpha(0.97f * alpha));
    g.fillRoundedRectangle(to_juce(tr), 10.0f);

    const uint32_t accent = st.global_toast_warning ? palette::gold : palette::green;
    g.setColour(col(accent).withAlpha(0.85f * alpha));
    g.drawRoundedRectangle(to_juce(tr), 10.0f, 1.2f);

    // Crisp warning / info badge circle + "!" mark.
    const float ix = tr.x + 19.0f;
    const float iy = tr.cy();
    g.setColour(col(accent).withAlpha(0.18f * alpha));
    g.fillEllipse(ix - 8.5f, iy - 8.5f, 17.0f, 17.0f);
    g.setColour(col(accent).withAlpha(alpha));
    g.setFont(fonts.sans(12.0f, 600));
    draw_crisp_text(g, st.global_toast_warning ? "!" : "i", {ix - 8.0f, iy - 8.0f, 16.0f, 16.0f}, juce::Justification::centred);

    g.setColour(col(palette::text).withAlpha(alpha));
    g.setFont(f);
    draw_crisp_text(g, st.global_toast, {tr.x + 34.0f, tr.y, tr.w - 46.0f, tr.h}, juce::Justification::centredLeft);
  }

  // Custom hardware-styled right-click / dropdown menu on top of everything.
  if (st.ctx_menu_open && !st.ctx_menu_items.empty())
  {
    const auto r = st.ctx_menu_rect;
    g.setColour(juce::Colours::black.withAlpha(0.55f));
    g.fillRoundedRectangle(r.x + 2.0f, r.y + 4.0f, r.w, r.h, 10.0f);

    g.setColour(col(0xFF141414));
    g.fillRoundedRectangle(to_juce(r), 10.0f);
    g.setColour(col(0xFF2E2E2E));
    g.drawRoundedRectangle(to_juce(r), 10.0f, 1.0f);

    constexpr float kPad = 6.0f;
    constexpr float kRowH = 28.0f;
    const int total = static_cast<int>(st.ctx_menu_items.size());
    const int visible = std::min(total, std::max(1, st.ctx_menu_max_visible));
    const int scroll = std::clamp(st.ctx_menu_scroll, 0, std::max(0, total - visible));

    for (int vi = 0; vi < visible; ++vi)
    {
      const int idx = scroll + vi;
      const auto& item = st.ctx_menu_items[static_cast<std::size_t>(idx)];
      const RectF row{r.x + kPad, r.y + kPad + static_cast<float>(vi) * kRowH, r.w - kPad * 2.0f, kRowH};
      const bool hov = (idx == st.ctx_menu_hover_idx) && item.enabled;
      if (hov)
      {
        g.setColour(item.destructive ? col(palette::namRed).withAlpha(0.18f) : col(0xFF232323));
        g.fillRoundedRectangle(to_juce(row), 6.0f);
      }
      const uint32_t tc = !item.enabled ? palette::textDim
                                        : (item.destructive ? palette::namRed : palette::text);
      const bool has_right = item.right_label.isNotEmpty();
      const float left_inset = item.checked ? 20.0f : 10.0f;
      const float right_reserve = has_right ? 72.0f : 24.0f;

      if (item.checked)
      {
        g.setColour(col(palette::green));
        g.fillEllipse(row.x + 8.0f, row.cy() - 2.8f, 5.6f, 5.6f);
      }

      g.setColour(col(tc));
      g.setFont(fonts.sans(palette::type::caption, (item.destructive || item.checked) ? 600 : 500));
      draw_crisp_text(g, item.label, {row.x + left_inset, row.y, std::max(40.0f, row.w - left_inset - right_reserve), row.h},
                      juce::Justification::centredLeft);

      if (has_right)
      {
        g.setColour(col(palette::textSub));
        g.setFont(fonts.mono(11.0f, false));
        draw_crisp_text(g, item.right_label, {row.right() - 68.0f, row.y, 60.0f, row.h}, juce::Justification::centredRight);
      }
    }

    // Subtle scroll indicator bar on right edge when menu is scrollable.
    if (total > visible)
    {
      const float track_h = r.h - kPad * 2.0f;
      const float thumb_h = std::max(18.0f, track_h * (static_cast<float>(visible) / static_cast<float>(total)));
      const float max_s = static_cast<float>(std::max(1, total - visible));
      const float thumb_y = r.y + kPad + (track_h - thumb_h) * (static_cast<float>(scroll) / max_s);
      g.setColour(col(0xFF3E3E3E));
      g.fillRoundedRectangle(r.right() - 4.0f, thumb_y, 2.5f, thumb_h, 1.25f);
    }
  }
}

void Painter::draw_pill(juce::Graphics& g, const Fonts& fonts, const PillView& p, bool mono)
{
  const auto r = to_juce(p.rect);
  const bool is_power_btn = (p.icon == PillIcon::Power && p.label.isEmpty());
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

  // Style C (Borderless Dark Cap + Accent Ink) for all segmented toggles.
  if (p.style == PillStyle::CapsuleSeg || p.style == PillStyle::MiniSeg)
  {
    const float rad = r.getHeight() * 0.5f;
    if (p.active)
    {
      g.setColour(col(palette::capActive));
      g.fillRoundedRectangle(r, rad);
    }
    const uint32_t ink = p.active ? p.accent : (p.hovered ? palette::text : palette::textSub);
    const float fsz = (p.style == PillStyle::MiniSeg) ? palette::type::caption : palette::type::control;
    const auto fnt = fonts.sans(fsz, 600);
    g.setFont(fnt);
    if (p.icon != PillIcon::None)
    {
      const float icon_w = (p.icon == PillIcon::T3kLogo) ? 24.0f : 14.0f;
      const float gap = 6.0f;
      const float lbl_w = juce::GlyphArrangement::getStringWidth(fnt, p.label);
      const float total_w = icon_w + gap + lbl_w;
      const float start_x = r.getCentreX() - total_w * 0.5f;
      draw_glyph(g, p.icon, start_x + icon_w * 0.5f, r.getCentreY(), ink);
      g.setColour(col(ink));
      draw_crisp_text(g, p.label, {start_x + icon_w + gap, r.getY(), lbl_w + 4.0f, r.getHeight()}, juce::Justification::centredLeft);
    }
    else
    {
      g.setColour(col(ink));
      draw_crisp_text(g, p.label, r, juce::Justification::centred);
    }
    return;
  }

  // Block Power buttons keep vivid solid fill so ON/OFF is unmistakable; all other pills use Style C dark cap + accent ink.
  const bool on_card_btn = (p.id == "nam_mute" || p.id == "ir_mute" ||
                            p.id == "st_mute_l" || p.id == "st_solo_l" ||
                            p.id == "st_mute_r" || p.id == "st_solo_r");
  const uint32_t idle_bg = on_card_btn ? 0xFF252525 : palette::card;
  const uint32_t bg = is_power_btn
                          ? (p.active ? p.accent : (p.hovered ? palette::cardHover : palette::card))
                          : (p.active ? (p.hovered ? palette::cardHover : palette::capActive)
                                      : (p.hovered ? palette::cardHover : idle_bg));
  g.setColour(col(bg));
  g.fillRoundedRectangle(r, 8.0f);
  if (p.border_colour != 0)
  {
    g.setColour(col(p.border_colour));
    g.drawRoundedRectangle(r, 8.0f, 1.4f);
  }

  const uint32_t ink = is_power_btn
                           ? (light_fill ? 0xFF0A0A0A : (p.active ? palette::text : (p.hovered ? palette::text : palette::textSub)))
                           : (p.active ? p.accent : (p.hovered ? palette::text : palette::textSub));

  if (p.icon != PillIcon::None && p.label.isEmpty())
  {
    draw_glyph(g, p.icon, p.rect.cx(), p.rect.cy(), ink);
    return;
  }

  if (p.icon != PillIcon::None)
  {
    draw_glyph(g, p.icon, p.rect.x + 15.0f, p.rect.cy(), ink);
    g.setColour(col(ink));
    g.setFont(mono ? fonts.mono(palette::type::control, true) : fonts.sans(palette::type::control, p.active ? 600 : 500));
    draw_crisp_text(g, p.label, {p.rect.x + 28.0f, p.rect.y, p.rect.w - 32.0f, p.rect.h}, juce::Justification::centredLeft);
    return;
  }

  g.setColour(col(ink));
  g.setFont(mono ? fonts.mono(palette::type::control, true) : fonts.sans(palette::type::control, p.active ? 600 : 500));
  draw_crisp_text(g, p.label, r, juce::Justification::centred);
}

void Painter::draw_knob(juce::Graphics& g, const Fonts& fonts, const KnobView& k)
{
  const auto& r = k.rect;
  if (k.has_card)
  {
    g.setColour(col(palette::card));
    g.fillRoundedRectangle(to_juce(r), 12.0f);
    g.setColour(col(0xFF242424));
    g.drawRoundedRectangle(to_juce(r), 12.0f, 1.0f);
  }

  const float alpha = k.disabled ? 0.30f : 1.0f;
  const float cx = r.cx();
  const float cy = r.y + 66.0f;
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
  const float px0 = cx + std::sin(val_angle) * 6.0f;
  const float py0 = cy - std::cos(val_angle) * 6.0f;
  const float px1 = cx + std::sin(val_angle) * (radius - 5.0f);
  const float py1 = cy - std::cos(val_angle) * (radius - 5.0f);
  g.setColour(col(palette::text).withAlpha(alpha));
  g.drawLine(px0, py0, px1, py1, 1.8f);

  // Hierarchical 5-step typography: Value (16.0 px SemiBold) + Label (14.5 px Medium).
  const RectF val_r{r.x + 2.0f, r.bottom() - 50.0f, r.w - 4.0f, 20.0f};
  if (k.editing)
  {
    const RectF box{r.x + 6.0f, r.bottom() - 52.0f, r.w - 12.0f, 22.0f};
    g.setColour(col(0xFF0E0E0E));
    g.fillRoundedRectangle(to_juce(box), 5.0f);
    g.setColour(col(k.accent != 0 ? k.accent : 0xFF888888).withAlpha(0.85f));
    g.drawRoundedRectangle(to_juce(box), 5.0f, 1.2f);

    const auto f = fonts.sans(14.0f, 600);
    g.setFont(f);
    const float tw = juce::GlyphArrangement::getStringWidth(f, k.edit_text);
    if (k.edit_select_all && k.edit_text.isNotEmpty())
    {
      const float hw = std::min(box.w - 8.0f, tw + 6.0f);
      g.setColour(col(0xFF3A3A3A));
      g.fillRoundedRectangle(box.cx() - hw * 0.5f, box.y + 3.0f, hw, box.h - 6.0f, 3.0f);
    }
    g.setColour(col(palette::text));
    draw_crisp_text(g, k.edit_text, {box.x + 3.0f, box.y, box.w - 6.0f, box.h}, juce::Justification::centred);

    if (!k.edit_select_all)
    {
      const float cx_caret = std::min(box.right() - 5.0f, box.cx() + tw * 0.5f + 1.5f);
      g.setColour(col(palette::text));
      g.fillRect(cx_caret, box.y + 4.0f, 1.4f, box.h - 8.0f);
    }
  }
  else
  {
    g.setColour(col(palette::text).withAlpha(alpha));
    g.setFont(fonts.sans(palette::type::value, 600));
    draw_crisp_text(g, k.value_text, to_juce(val_r), juce::Justification::centred);
  }

  g.setColour(col(palette::textSub).withAlpha(alpha));
  g.setFont(fonts.sans(palette::type::control, 500));
  draw_crisp_text(g, k.label, {r.x + 2.0f, r.bottom() - 26.0f, r.w - 4.0f, 18.0f}, juce::Justification::centred);
}

void Painter::draw_h_meter(juce::Graphics& g, const Fonts& fonts, const RectF& r,
                           const char* tag, float level_db, bool clipped)
{
  g.setColour(col(palette::textSub));
  g.setFont(fonts.mono(palette::type::caption, true));
  g.drawText(tag, juce::Rectangle<float>(r.x, r.y, 28.0f, r.h).toNearestInt(), juce::Justification::centredLeft);

  const RectF bar{r.x + 30.0f, r.y + 3.5f, r.w - 30.0f, r.h - 7.0f};
  g.setColour(col(palette::trackBg));
  g.fillRoundedRectangle(to_juce(bar), 3.5f);

  const float fill = db_to_meter01(level_db);
  if (fill > 0.005f)
  {
    const float fw = bar.w * fill;
    juce::ColourGradient grad(col(palette::green), bar.x, bar.y, col(palette::namRed), bar.right(), bar.y, false);
    grad.addColour(0.55, col(palette::green));
    grad.addColour(0.75, col(0xFFFFD426)); // yellow
    grad.addColour(0.88, col(0xFFFF8A2B)); // orange
    grad.addColour(0.97, col(palette::namRed));
    g.saveState();
    juce::Path clip;
    clip.addRoundedRectangle(bar.x, bar.y, fw, bar.h, 3.5f);
    g.reduceClipRegion(clip);
    g.setGradientFill(grad);
    g.fillRect(to_juce(bar));
    g.restoreState();
    if (clipped)
    {
      g.setColour(col(palette::namRed));
      g.fillRoundedRectangle(bar.right() - 4.0f, bar.y, 4.0f, bar.h, 2.0f);
    }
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
  // Floating top card matching browser card style.
  const auto top_r = Layout::topCardRect();
  g.setColour(col(palette::overlayBg));
  g.fillRoundedRectangle(to_juce(top_r), 14.0f);
  g.setColour(col(0xFF262626));
  g.drawRoundedRectangle(to_juce(top_r), 14.0f, 1.0f);

  // Brand wordmark.
  const auto br = Layout::brandRect();
  g.setColour(col(palette::text));
  g.setFont(fonts.sans(palette::type::display, 600));
  g.drawText("NAM EVO", to_juce(br).toNearestInt(), juce::Justification::centredLeft);

  // Preset stepper (< | Name • | > | Save).
  draw_pill(g, fonts, {Layout::presetPrevRect(), "preset_prev", "", false, palette::white, st.hovered_id == "preset_prev", PillIcon::Prev});
  {
    const auto pnr = Layout::presetNameRect();
    const bool open = (st.open_overlay == OverlayKind::Templates);
    draw_pill(g, fonts, {pnr, "preset_name", st.preset_name, open, palette::white, st.hovered_id == "preset_name"});
    if (st.preset_dirty)
    {
      g.setColour(col(palette::text));
      g.fillEllipse(pnr.right() - 12.0f, pnr.cy() - 3.0f, 6.0f, 6.0f);
    }
  }
  draw_pill(g, fonts, {Layout::presetNextRect(), "preset_next", "", false, palette::white, st.hovered_id == "preset_next", PillIcon::Next});
  draw_pill(g, fonts, {Layout::presetSaveRect(), "preset_save", "", st.preset_dirty && st.preset_is_user, palette::green,
                       st.hovered_id == "preset_save", PillIcon::Save});

  // Style C recessed well + dark cap A / B toggle.
  {
    const auto ra = Layout::abARect();
    const auto rb = Layout::abBRect();
    const juce::Rectangle<float> capsule(ra.x, ra.y, rb.right() - ra.x, ra.h);
    g.setColour(col(palette::well));
    g.fillRoundedRectangle(capsule, capsule.getHeight() * 0.5f);

    const auto active_r = (st.active_ab == 0) ? ra : rb;
    const juce::Rectangle<float> thumb(active_r.x + 2.0f, active_r.y + 2.0f, active_r.w - 4.0f, active_r.h - 4.0f);
    g.setColour(col(palette::capActive));
    g.fillRoundedRectangle(thumb, thumb.getHeight() * 0.5f);

    g.setFont(fonts.sans(palette::type::value, 600));
    g.setColour(col(st.active_ab == 0 ? palette::text : (st.hovered_id == "ab_a" ? palette::text : palette::textSub)));
    g.drawText("A", to_juce(ra).toNearestInt(), juce::Justification::centred);
    g.setColour(col(st.active_ab == 1 ? palette::text : (st.hovered_id == "ab_b" ? palette::text : palette::textSub)));
    g.drawText("B", to_juce(rb).toNearestInt(), juce::Justification::centred);
  }

  // Center slim horizontal IN / OUT stereo meters + Single Master Mute right after meters.
  const bool sa = st.is_standalone;
  const float in_pk = std::max(st.in_meter.peak_l_db, st.in_meter.peak_r_db);
  const float out_pk = st.output_muted ? -120.0f : std::max(st.out_meter.true_peak_l_db, st.out_meter.true_peak_r_db);
  draw_h_meter(g, fonts, Layout::topInMeterRect(sa),  "IN",  in_pk,  st.in_meter.clipped);
  draw_h_meter(g, fonts, Layout::topOutMeterRect(sa), "OUT", out_pk, !st.output_muted && st.out_meter.clipped);
  draw_pill(g, fonts, {Layout::topMuteRect(sa), "top_mute", "", st.output_muted, palette::namRed,
                       st.hovered_id == "top_mute", st.output_muted ? PillIcon::SpeakerMuted : PillIcon::SpeakerOn});

  // Right Tuner button + compact LUFS/dB & CPU pills (+ Standalone Audio Settings gear).
  draw_pill(g, fonts, {Layout::tunerPillRect(sa), "top_tuner", "",
                       st.open_overlay == OverlayKind::Tuner, palette::white, st.hovered_id == "top_tuner", PillIcon::Tuner});
  draw_pill(g, fonts, {Layout::midiPillRect(sa), "top_midi", "",
                       st.open_overlay == OverlayKind::Midi || st.midi_learning,
                       st.midi_learning ? palette::irBlue : palette::white,
                       st.hovered_id == "top_midi", PillIcon::Midi});

  char lufs_buf[32];
  if (st.meter_mode_db)
  {
    const float tp = st.output_muted ? -120.0f : st.display_top_db;
    if (tp > -99.0f)
      std::snprintf(lufs_buf, sizeof(lufs_buf), "%.1f dB", static_cast<double>(tp));
    else
      std::snprintf(lufs_buf, sizeof(lufs_buf), "-- dB");
  }
  else
  {
    if (st.lufs.momentary_lufs > -99.0f)
      std::snprintf(lufs_buf, sizeof(lufs_buf), "%.1f LUFS", static_cast<double>(st.lufs.momentary_lufs));
    else
      std::snprintf(lufs_buf, sizeof(lufs_buf), "-- LUFS");
  }
  draw_pill(g, fonts, {Layout::lufsPillRect(sa), "top_lufs", lufs_buf,
                       st.selected_target == InspectorTarget::OutputCalib, palette::white, st.hovered_id == "top_lufs"}, true);

  char cpu_buf[32];
  std::snprintf(cpu_buf, sizeof(cpu_buf), "%.1f%%", st.resource.cpu_pct_p50);
  draw_pill(g, fonts, {Layout::cpuPillRect(sa), "top_cpu", cpu_buf,
                       st.open_overlay == OverlayKind::CpuMonitor, palette::white, st.hovered_id == "top_cpu", PillIcon::Cpu}, true);

  if (sa)
  {
    draw_pill(g, fonts, {Layout::settingsPillRect(), "top_settings", "",
                         false, palette::white, st.hovered_id == "top_settings", PillIcon::Settings});
  }
}

void Painter::paint_signal_chain(juce::Graphics& g, const Fonts& fonts, const EditorViewState& st)
{
  // Floating center signal-chain card matching browser card style.
  const auto chain_r = Layout::chainCardRect();
  g.setColour(col(palette::overlayBg));
  g.fillRoundedRectangle(to_juce(chain_r), 14.0f);
  g.setColour(col(0xFF262626));
  g.drawRoundedRectangle(to_juce(chain_r), 14.0f, 1.0f);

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

  // 3. Crisp outlined rounded IN / OUT chain chips (zero dots: greyed out when muted, yellow text on limiter hit).
  auto draw_io_pill = [&](const RectF& r, const char* lbl, bool sel, bool muted, bool lim_hit)
  {
    const uint32_t fill_c = muted ? (sel ? 0xFF3A3A3A : 0xFF141414)
                                  : (sel ? palette::white : 0xFF181818);
    const uint32_t border_c = muted ? (sel ? 0xFF666666 : 0xFF2E2E2E)
                                    : (sel ? palette::white : (lim_hit ? palette::gold : 0xFF525252));
    const uint32_t text_c = muted ? (sel ? 0xFF9A9A9A : 0xFF5A5A5A)
                                  : (lim_hit ? (sel ? 0xFFB87600 : palette::gold)
                                             : (sel ? 0xFF0A0A0A : palette::text));

    g.setColour(col(fill_c));
    g.fillRoundedRectangle(to_juce(r), r.h * 0.5f);
    g.setColour(col(border_c));
    g.drawRoundedRectangle(to_juce(r), r.h * 0.5f, 1.5f);

    g.setColour(col(text_c));
    g.setFont(fonts.sans(13.0f, 600));
    g.drawText(lbl, to_juce(r).toNearestInt(), juce::Justification::centred);
  };
  const bool lim_hit = !st.output_muted && (st.limiter_gr_db < -0.5f);
  if (stereo_in)
  {
    draw_io_pill(in_r,   "IN L",  st.selected_target == InspectorTarget::InputGate,   st.input_muted,  false);
    draw_io_pill(in_rb,  "IN R",  st.selected_target == InspectorTarget::InputGate,   st.input_muted,  false);
    draw_io_pill(out_r,  "OUT L", st.selected_target == InspectorTarget::OutputCalib, st.output_muted, lim_hit);
    draw_io_pill(out_rb, "OUT R", st.selected_target == InspectorTarget::OutputCalib, st.output_muted, lim_hit);
  }
  else
  {
    draw_io_pill(in_r,  "IN",  st.selected_target == InspectorTarget::InputGate,   st.input_muted,  false);
    draw_io_pill(out_r, "OUT", st.selected_target == InspectorTarget::OutputCalib, st.output_muted, lim_hit);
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
        g.setFont(fonts.sans(14.0f, 500));
        draw_crisp_text(g, card.title, {r.cx() - 58.0f, r.bottom() + 8.0f, 116.0f, 20.0f}, juce::Justification::centred);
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

  // 6. Drag-to-delete drop zone + floating drag ghost.
  if (st.dragging_block && st.drag_src_row >= 0 && st.drag_src_col >= 0)
  {
    const auto dz = Layout::dragDeleteZoneRect();
    const bool over_del = st.drag_over_delete;
    g.setColour(over_del ? col(palette::namRed).withAlpha(0.20f) : col(palette::card));
    g.fillRoundedRectangle(to_juce(dz), 10.0f);
    g.setColour(over_del ? col(palette::namRed) : col(0xFF333333));
    g.drawRoundedRectangle(to_juce(dz), 10.0f, over_del ? 1.5f : 1.0f);
    const uint32_t del_col = over_del ? palette::namRed : palette::textSub;
    draw_glyph(g, PillIcon::Trash, dz.x + 28.0f, dz.cy(), del_col);
    g.setColour(col(del_col));
    g.setFont(fonts.sans(palette::type::caption, 600));
    draw_crisp_text(g, over_del ? "Release to Delete Block" : "Drop Here to Delete",
                    {dz.x + 42.0f, dz.y, dz.w - 50.0f, dz.h}, juce::Justification::centredLeft);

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
  // Floating bottom control panel card matching browser card style.
  const auto insp_r = Layout::inspectorCardRect();
  g.setColour(col(palette::overlayBg));
  g.fillRoundedRectangle(to_juce(insp_r), 14.0f);
  g.setColour(col(0xFF262626));
  g.drawRoundedRectangle(to_juce(insp_r), 14.0f, 1.0f);

  const auto hdr = Layout::inspectorHeaderRect();
  g.setColour(col(palette::text));
  g.setFont(fonts.sans(palette::type::title, 600));
  if (st.inspector_title == "Add Block")
  {
    g.drawText(st.inspector_title,
               juce::Rectangle<float>(insp_r.x, insp_r.y + 52.0f, insp_r.w, 28.0f).toNearestInt(),
               juce::Justification::centred, true);
  }
  else
  {
    g.drawText(st.inspector_title,
               juce::Rectangle<float>(hdr.x, hdr.y + 4.0f, 160.0f, 28.0f).toNearestInt(),
               juce::Justification::centredLeft, true);
  }

  // Unified group cards behind grouped knobs (Bass/Mid/Treble, Low/High Cut, Path A/B, 4-Band).
  for (const auto& gb : st.inspector_groups)
  {
    g.setColour(col(palette::card));
    g.fillRoundedRectangle(to_juce(gb.rect), 12.0f);
    g.setColour(col(0xFF242424));
    g.drawRoundedRectangle(to_juce(gb.rect), 12.0f, 1.0f);
    if (gb.tag.isNotEmpty())
    {
      g.setColour(col(palette::textSub));
      g.setFont(fonts.sans(palette::type::caption, 600));
      g.drawText(gb.tag, juce::Rectangle<float>(gb.rect.x + 14.0f, gb.rect.y + 8.0f, 200.0f, 18.0f).toNearestInt(),
                 juce::Justification::centredLeft);
    }
  }

  // Borderless tonal knob sub-cards on the right.
  for (const auto& k : st.inspector_knobs)
    draw_knob(g, fonts, k);

  // Tactile Active Model / IR Card on the left panel (flush bottom with right knob cards).
  if (st.inspector_asset_card_visible)
  {
    const RectF card{hdr.x, hdr.y + 44.0f, hdr.w, 120.0f};
    const bool hov = (st.hovered_id == "slot_asset_card");
    g.setColour(col(hov ? 0xFF202020 : palette::card));
    g.fillRoundedRectangle(to_juce(card), 12.0f);
    g.setColour(col(hov ? 0xFF3E3E3E : 0xFF242424));
    g.drawRoundedRectangle(to_juce(card), 12.0f, 1.0f);

    // Top-left source badge (PC Monitor icon + Local, or T3K logo + TONE3000) + Model Type icon & text.
    const float badge_y = card.y + 12.0f;
    if (st.inspector_asset_has_file)
    {
      const bool is_t3k = st.inspector_asset_is_t3k;
      const juce::String src_txt = is_t3k ? "TONE3000" : "Local";
      const RectF bdg{card.x + 12.0f, badge_y, is_t3k ? 108.0f : 68.0f, 22.0f};
      g.setColour(col(palette::well));
      g.fillRoundedRectangle(to_juce(bdg), 6.0f);
      draw_glyph(g, is_t3k ? PillIcon::T3kLogo : PillIcon::Monitor, bdg.x + (is_t3k ? 18.0f : 13.0f), bdg.cy(),
                 is_t3k ? palette::white : palette::textSub);
      g.setColour(col(is_t3k ? palette::text : palette::textSub));
      g.setFont(fonts.sans(12.0f, 600));
      draw_crisp_text(g, src_txt, {bdg.x + (is_t3k ? 34.0f : 25.0f), bdg.y, bdg.w - (is_t3k ? 38.0f : 28.0f), bdg.h},
                      juce::Justification::centredLeft);

      // Model / gear type icon + label right after the Local / TONE3000 badge.
      if (st.inspector_asset_gear.isNotEmpty())
      {
        const float gx = bdg.right() + 7.0f;
        const float max_gw = std::max(0.0f, (card.right() - 68.0f) - gx);
        if (max_gw >= 42.0f)
        {
          const auto gfont = fonts.sans(11.5f, 600);
          const float txt_w = std::min(max_gw - 24.0f, std::ceil(juce::GlyphArrangement::getStringWidth(gfont, st.inspector_asset_gear)) + 2.0f);
          const RectF gbdg{gx, badge_y, txt_w + 24.0f, 22.0f};
          g.setColour(col(palette::well));
          g.fillRoundedRectangle(to_juce(gbdg), 6.0f);

          // Crisp mini vector gear/model type icon (monochrome light grey)
          const float icx = gbdg.x + 10.5f;
          const float icy = gbdg.cy();
          const auto gl = st.inspector_asset_gear.toLowerCase();
          g.setColour(col(palette::textSub));
          if (gl.contains("ir") || st.inspector_asset_is_ir)
          {
            draw_ir_icon(g, icx, icy, palette::textSub, 0.36f);
          }
          else if (gl.contains("pedal"))
          {
            // Mini stompbox pedal outline + 2 knobs + footswitch
            g.drawRoundedRectangle(icx - 4.2f, icy - 5.5f, 8.4f, 11.0f, 1.4f, 1.25f);
            g.fillEllipse(icx - 2.4f, icy - 3.6f, 1.8f, 1.8f);
            g.fillEllipse(icx + 0.6f, icy - 3.6f, 1.8f, 1.8f);
            g.fillEllipse(icx - 1.2f, icy + 1.4f, 2.4f, 2.4f);
          }
          else if (gl.contains("cab") && !gl.contains("amp"))
          {
            // Mini 2x2 speaker cabinet
            g.drawRoundedRectangle(icx - 5.2f, icy - 5.0f, 10.4f, 10.0f, 1.4f, 1.25f);
            g.fillEllipse(icx - 3.0f, icy - 2.8f, 2.2f, 2.2f);
            g.fillEllipse(icx + 0.8f, icy - 2.8f, 2.2f, 2.2f);
            g.fillEllipse(icx - 3.0f, icy + 0.6f, 2.2f, 2.2f);
            g.fillEllipse(icx + 0.8f, icy + 0.6f, 2.2f, 2.2f);
          }
          else if (gl.contains("amp"))
          {
            // Mini amp head / stack
            g.drawRoundedRectangle(icx - 5.4f, icy - 4.8f, 10.8f, 9.6f, 1.4f, 1.25f);
            g.drawLine(icx - 5.0f, icy - 1.2f, icx + 5.0f, icy - 1.2f, 1.1f);
            g.fillEllipse(icx - 3.2f, icy - 3.5f, 1.6f, 1.6f);
            g.fillEllipse(icx - 0.8f, icy - 3.5f, 1.6f, 1.6f);
            g.fillEllipse(icx + 1.6f, icy - 3.5f, 1.6f, 1.6f);
          }
          else if (gl.contains("outboard"))
          {
            // Mini rack unit
            g.drawRoundedRectangle(icx - 5.6f, icy - 3.6f, 11.2f, 7.2f, 1.3f, 1.25f);
            g.fillEllipse(icx - 3.2f, icy - 1.0f, 2.0f, 2.0f);
            g.fillEllipse(icx + 1.2f, icy - 1.0f, 2.0f, 2.0f);
          }
          else
          {
            draw_nam_icon(g, icx, icy, palette::textSub, 0.34f);
          }

          g.setColour(col(palette::textSub));
          g.setFont(gfont);
          draw_crisp_text(g, st.inspector_asset_gear, {gbdg.x + 20.0f, gbdg.y, txt_w, gbdg.h}, juce::Justification::centredLeft);
        }
      }
    }
    else
    {
      g.setColour(col(palette::textDim));
      g.setFont(fonts.sans(12.0f, 600));
      draw_crisp_text(g, st.inspector_asset_is_ir ? "NO IR LOADED" : "NO MODEL LOADED",
                      {card.x + 14.0f, badge_y, 160.0f, 22.0f}, juce::Justification::centredLeft);
    }

    // Middle: Bold model/IR name + pack/folder & creator details.
    if (st.inspector_asset_has_file)
    {
      const bool has_creator = st.inspector_asset_creator.isNotEmpty();
      g.setColour(col(palette::text));
      g.setFont(fonts.sans(palette::type::value, 600));
      if (has_creator)
      {
        draw_crisp_text(g, st.inspector_asset_name,
                        {card.x + 14.0f, card.y + 42.0f, card.w - 28.0f, 22.0f}, juce::Justification::centredLeft);
        if (st.inspector_asset_sub.isNotEmpty())
        {
          g.setColour(col(palette::textSub));
          g.setFont(fonts.sans(palette::type::caption, 500));
          draw_crisp_text(g, st.inspector_asset_sub,
                          {card.x + 14.0f, card.bottom() - 44.0f, card.w - 28.0f, 18.0f}, juce::Justification::centredLeft);
        }
        g.setColour(col(palette::textDim));
        g.setFont(fonts.sans(palette::type::caption, 500));
        draw_crisp_text(g, st.inspector_asset_creator,
                        {card.x + 14.0f, card.bottom() - 24.0f, card.w - 28.0f, 18.0f}, juce::Justification::centredLeft);
      }
      else
      {
        g.drawFittedText(st.inspector_asset_name,
                         juce::Rectangle<float>(card.x + 14.0f, card.y + 42.0f, card.w - 28.0f, 44.0f).toNearestInt(),
                         juce::Justification::topLeft, 2, 1.0f);
        if (st.inspector_asset_sub.isNotEmpty())
        {
          g.setColour(col(palette::textDim));
          g.setFont(fonts.sans(palette::type::caption, 500));
          draw_crisp_text(g, st.inspector_asset_sub, {card.x + 14.0f, card.bottom() - 26.0f, card.w - 28.0f, 18.0f},
                          juce::Justification::centredLeft);
        }
      }
    }
    else
    {
      g.setColour(col(palette::textSub));
      g.setFont(fonts.sans(palette::type::control, 500));
      draw_crisp_text(g, "Click to browse Local Files or TONE3000...",
                      {card.x + 14.0f, card.y + 52.0f, card.w - 28.0f, 22.0f}, juce::Justification::centredLeft);
    }
  }

  // Recessed well tracks for rounded segmented toggles.
  for (const auto& cap : st.inspector_capsules)
  {
    g.setColour(col(palette::well));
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
  else if (st.selected_target == InspectorTarget::InputGate)
  {
    const float info_y = hdr.y + 96.0f;
    g.setColour(col(palette::textSub));
    g.setFont(fonts.sans(11.5f, 600));
    draw_crisp_text(g, "Input Calibration (Hi-Z)",
                    {hdr.x + 2.0f, info_y, hdr.w - 4.0f, 16.0f}, juce::Justification::centredLeft);

    juce::AttributedString desc;
    desc.setWordWrap(juce::AttributedString::byWord);
    desc.setLineSpacing(2.0f);
    desc.append("Matches your audio interface to each NAM capture's reference level so amps hit with authentic gain. "
                "Pick your interface above (or dial its max dBu) and keep your Hi-Z input gain knob at 0.",
                fonts.sans(11.0f, 500), col(palette::textDim));
    juce::TextLayout tl;
    tl.createLayout(desc, hdr.w - 4.0f);
    tl.draw(g, juce::Rectangle<float>(hdr.x + 2.0f, info_y + 18.0f, hdr.w - 4.0f, hdr.bottom() - (info_y + 18.0f)));
  }
  else if (st.selected_target == InspectorTarget::OutputCalib)
  {
    // 3 crisp metric tiles on Tier 2: LUFS (Momentary / Short-Term / Integrated) or dB (Peak L / Peak R / RMS).
    const float tile_w = (hdr.w - 16.0f) / 3.0f;
    const float tile_y = hdr.y + 50.0f;
    const std::array<float, 3> vals = st.meter_mode_db
                                          ? std::array<float, 3>{st.display_peak_l_db, st.display_peak_r_db, st.display_rms_db}
                                          : std::array<float, 3>{st.lufs.momentary_lufs, st.lufs.short_term_lufs, st.lufs.integrated_lufs};
    const std::array<const char*, 3> caps = st.meter_mode_db
                                                ? std::array<const char*, 3>{"Peak L", "Peak R", "RMS"}
                                                : std::array<const char*, 3>{"Momentary", "Short-Term", "Integrated"};
    for (int i = 0; i < 3; ++i)
    {
      const RectF tr{hdr.x + static_cast<float>(i) * (tile_w + 8.0f), tile_y, tile_w, 50.0f};
      g.setColour(col(palette::card));
      g.fillRoundedRectangle(to_juce(tr), 10.0f);
      g.setColour(col(0xFF242424));
      g.drawRoundedRectangle(to_juce(tr), 10.0f, 1.0f);

      char nb[24];
      if (!st.output_muted && vals[i] > -99.0f)
        std::snprintf(nb, sizeof(nb), "%.1f", static_cast<double>(vals[i]));
      else
        std::snprintf(nb, sizeof(nb), "--");

      g.setColour(col(palette::text));
      g.setFont(fonts.sans(palette::type::value, 600));
      draw_crisp_text(g, nb, {tr.x, tr.y + 6.0f, tr.w, 20.0f}, juce::Justification::centred);

      g.setColour(col(palette::textSub));
      g.setFont(fonts.sans(palette::type::caption, 500));
      draw_crisp_text(g, caps[i], {tr.x, tr.y + 27.0f, tr.w, 17.0f}, juce::Justification::centred);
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
    g.setColour(col(0xFF262626));
    g.drawRoundedRectangle(to_juce(r), 14.0f, 1.0f);

    const bool is_ir = (st.library_tab == plugin::AssetKind::Ir);
    const uint32_t accent = is_ir ? palette::irBlue : palette::namRed;

    // Unified Header: [< Back] | NAM/IR Browser | [Local Files | TONE3000] | [+ Folder] [Open File] [x]
    draw_pill(g, fonts, {{r.x + 16.0f, r.y + 14.0f, 72.0f, 28.0f}, "lib_back_close", "Back",
                         false, palette::white, st.hovered_id == "lib_back_close", PillIcon::Prev});

    g.setColour(col(palette::text));
    g.setFont(fonts.sans(palette::type::title, 600));
    g.drawText(is_ir ? "IR Browser" : "NAM Browser",
               juce::Rectangle<float>(r.x + 100.0f, r.y + 14.0f, 126.0f, 28.0f).toNearestInt(),
               juce::Justification::centredLeft);

    const RectF src_cap{r.x + 230.0f, r.y + 14.0f, 236.0f, 28.0f};
    g.setColour(col(palette::well));
    g.fillRoundedRectangle(to_juce(src_cap), 14.0f);
    draw_pill(g, fonts, {{src_cap.x + 2.0f, src_cap.y + 2.0f, 116.0f, 24.0f}, "src_local", "Local Files",
                         true, palette::text, st.hovered_id == "src_local", PillIcon::Monitor, PillStyle::CapsuleSeg});
    draw_pill(g, fonts, {{src_cap.x + 118.0f, src_cap.y + 2.0f, 116.0f, 24.0f}, "src_t3k", "TONE3000",
                         false, palette::text, st.hovered_id == "src_t3k", PillIcon::T3kLogo, PillStyle::CapsuleSeg});

    draw_pill(g, fonts, {{r.right() - 242.0f, r.y + 14.0f, 96.0f, 28.0f}, "lib_add_folder", "+ Folder",
                         false, palette::white, st.hovered_id == "lib_add_folder"});
    draw_pill(g, fonts, {{r.right() - 140.0f, r.y + 14.0f, 96.0f, 28.0f}, "lib_open_file", "Open File",
                         false, palette::white, st.hovered_id == "lib_open_file"});
    draw_pill(g, fonts, {{r.right() - 36.0f, r.y + 14.0f, 22.0f, 28.0f}, "overlay_close", "x",
                         false, palette::white, st.hovered_id == "overlay_close"});

    // Left Pane: Full Folder Structure Tree (296 px wide)
    const RectF left_pane{r.x + 16.0f, r.y + 54.0f, 296.0f, r.h - 70.0f};
    g.setColour(col(0xFF111111));
    g.fillRoundedRectangle(to_juce(left_pane), 12.0f);

    g.setColour(col(palette::textDim));
    g.setFont(fonts.sans(palette::type::caption, 600));
    g.drawText("FOLDERS", juce::Rectangle<float>(left_pane.x + 14.0f, left_pane.y + 8.0f, 120.0f, 20.0f).toNearestInt(),
               juce::Justification::centredLeft);

    const float fy = left_pane.y + 34.0f;
    const float frow_h = 34.0f;
    const int max_frows = std::max(1, static_cast<int>((left_pane.bottom() - fy - 8.0f) / frow_h));
    if (st.library_folders.size() <= 1 && st.library_roots.empty())
    {
      g.setColour(col(palette::textDim));
      g.setFont(fonts.sans(palette::type::caption, 500));
      g.drawFittedText("Click + Folder to sync your local NAM / IR directories",
                       juce::Rectangle<float>(left_pane.x + 16.0f, fy + 24.0f, left_pane.w - 32.0f, 44.0f).toNearestInt(),
                       juce::Justification::centred, 2, 1.0f);
    }
    else
    {
      for (int i = 0; i < max_frows; ++i)
      {
        const int idx = st.library_folder_scroll + i;
        if (idx >= static_cast<int>(st.library_folders.size())) break;
        const auto& f = st.library_folders[static_cast<std::size_t>(idx)];
        const RectF row{left_pane.x + 8.0f, fy + static_cast<float>(i) * frow_h, left_pane.w - 16.0f, frow_h - 4.0f};
        const bool hov = (st.hovered_id == "lib_frow_" + juce::String(i));
        const bool hov_rm = (st.hovered_id == "lib_frm_" + juce::String(i));
        if (f.is_selected || hov || hov_rm)
        {
          g.setColour(col(f.is_selected ? palette::cardSel : palette::cardHover));
          g.fillRoundedRectangle(to_juce(row), 8.0f);
        }

        const float indent = static_cast<float>(std::min(f.depth, 4)) * 14.0f;
        if (f.has_children)
        {
          const float cx = row.x + 11.0f + indent;
          const float cy = row.cy();
          juce::Path chev;
          if (f.expanded)
          {
            chev.startNewSubPath(cx - 3.5f, cy - 1.8f);
            chev.lineTo(cx, cy + 2.2f);
            chev.lineTo(cx + 3.5f, cy - 1.8f);
          }
          else
          {
            chev.startNewSubPath(cx - 1.8f, cy - 3.5f);
            chev.lineTo(cx + 2.2f, cy);
            chev.lineTo(cx - 1.8f, cy + 3.5f);
          }
          g.setColour(col(f.is_selected ? palette::text : palette::textDim));
          g.strokePath(chev, juce::PathStrokeType(1.4f, juce::PathStrokeType::mitered, juce::PathStrokeType::rounded));
        }

        draw_glyph(g, PillIcon::Folder, row.x + 27.0f + indent, row.cy(),
                   f.is_selected ? palette::text : palette::textSub);

        const float right_reserve = f.is_root ? 58.0f : 38.0f;
        g.setColour(col(f.is_selected ? palette::text : palette::textSub));
        g.setFont(fonts.sans(palette::type::control, f.is_selected ? 600 : 500));
        draw_crisp_text(g, f.name, {row.x + 42.0f + indent, row.y, std::max(40.0f, row.w - 42.0f - indent - right_reserve), row.h},
                        juce::Justification::centredLeft);

        g.setColour(col(palette::textDim));
        g.setFont(fonts.sans(palette::type::caption, 500));
        draw_crisp_text(g, juce::String(f.file_count),
                        {row.right() - (f.is_root ? 56.0f : 36.0f), row.y, 28.0f, row.h},
                        juce::Justification::centredRight);

        if (f.is_root && (hov || hov_rm || f.is_selected))
        {
          const RectF rm_r{row.right() - 26.0f, row.y + 3.0f, 22.0f, 24.0f};
          if (hov_rm)
          {
            g.setColour(col(0xFF2D1818));
            g.fillRoundedRectangle(to_juce(rm_r), 6.0f);
          }
          draw_glyph(g, PillIcon::Trash, rm_r.cx(), rm_r.cy(), hov_rm ? palette::namRed : palette::textDim);
        }
      }
    }

    // Right Pane: Search Bar + Breadcrumb + File List
    const float rx = left_pane.right() + 12.0f;
    const float rw = r.right() - 16.0f - rx;
    const RectF srch{rx, r.y + 54.0f, rw, 34.0f};
    g.setColour(col(palette::card));
    g.fillRoundedRectangle(to_juce(srch), 9.0f);
    if (st.library_search_focused)
    {
      g.setColour(col(0xFF4A4A4A));
      g.drawRoundedRectangle(to_juce(srch), 9.0f, 1.2f);
    }

    const bool has_q = st.library_search.isNotEmpty();
    const auto srch_font = fonts.sans(palette::type::control, 500);
    g.setFont(srch_font);
    g.setColour(col(has_q ? palette::text : palette::textDim));
    draw_crisp_text(g, has_q ? st.library_search : (is_ir ? "Search local .wav impulse responses..." : "Search local .nam captures..."),
                    {srch.x + 12.0f, srch.y, srch.w - 40.0f, srch.h}, juce::Justification::centredLeft);
    if (st.library_search_focused && st.t3k_caret_visible)
    {
      const float txt_w = has_q ? juce::GlyphArrangement::getStringWidth(srch_font, st.library_search) : 0.0f;
      const float caret_x = std::min(srch.x + 12.0f + txt_w + (has_q ? 1.5f : 0.0f), srch.right() - 34.0f);
      g.setColour(col(palette::white));
      g.fillRect(caret_x, srch.y + 8.0f, 1.6f, srch.h - 16.0f);
    }
    if (has_q)
    {
      draw_pill(g, fonts, {{srch.right() - 28.0f, srch.y + 4.0f, 24.0f, 26.0f}, "lib_search_clear", "x",
                           false, palette::white, st.hovered_id == "lib_search_clear"});
    }

    // Folder heading + count line
    const juce::String crumb_str = st.library_breadcrumbs.empty() ? "All Folders" : st.library_breadcrumbs.back();
    g.setColour(col(palette::textSub));
    g.setFont(fonts.sans(palette::type::caption, 600));
    draw_crisp_text(g, crumb_str, {rx + 4.0f, r.y + 94.0f, rw - 110.0f, 24.0f}, juce::Justification::centredLeft);
    g.setColour(col(palette::textDim));
    g.setFont(fonts.sans(palette::type::caption, 500));
    draw_crisp_text(g, st.library_count_text, {rx + rw - 104.0f, r.y + 94.0f, 100.0f, 24.0f}, juce::Justification::centredRight);

    // Scrollable File List
    const float list_y = r.y + 124.0f;
    const float row_h = 38.0f;
    const int max_rows = std::max(1, static_cast<int>((r.bottom() - list_y - 14.0f) / row_h));
    if (st.library_rows.empty())
    {
      g.setColour(col(palette::textDim));
      g.setFont(fonts.sans(palette::type::value, 500));
      const juce::String empty_msg = has_q ? "No matching files found"
                                           : (is_ir ? "No .wav IR files in this folder - click + Folder or Open File"
                                                    : "No .nam models in this folder - click + Folder or Open File");
      g.drawText(empty_msg,
                 juce::Rectangle<float>(rx + 20.0f, list_y + 110.0f, rw - 40.0f, 40.0f).toNearestInt(),
                 juce::Justification::centred);
    }
    else
    {
      for (int i = 0; i < max_rows; ++i)
      {
        const int idx = st.library_scroll + i;
        if (idx >= static_cast<int>(st.library_rows.size())) break;
        const auto& e = st.library_rows[static_cast<std::size_t>(idx)];
        const RectF row{rx, list_y + static_cast<float>(i) * row_h, rw, row_h - 4.0f};
        const bool hov = (st.hovered_id == "lib_row_" + juce::String(i));
        g.setColour(col((e.is_active || hov) ? 0xFF202020 : palette::card));
        g.fillRoundedRectangle(to_juce(row), 8.0f);
        if (e.is_active)
        {
          g.setColour(col(0xFF484848));
          g.drawRoundedRectangle(to_juce(row), 8.0f, 1.2f);
        }

        g.setColour(col(accent));
        g.fillEllipse(row.x + 12.0f, row.cy() - 3.5f, 7.0f, 7.0f);

        g.setColour(col(palette::text));
        g.setFont(fonts.sans(palette::type::value, e.is_active ? 600 : 500));
        const float right_pad = e.is_active ? 38.0f : (e.meta.isNotEmpty() ? 180.0f : 14.0f);
        draw_crisp_text(g, e.name, {row.x + 28.0f, row.y, row.w - 28.0f - right_pad, row.h}, juce::Justification::centredLeft);

        if (e.is_active)
        {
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
          g.setFont(fonts.sans(palette::type::caption, 500));
          draw_crisp_text(g, e.meta, {row.right() - 174.0f, row.y, 162.0f, row.h}, juce::Justification::centredRight);
        }
      }
    }
  }
  else if (st.open_overlay == OverlayKind::Tuner)
  {
    const auto r = Layout::tunerSheetRect();
    g.setColour(col(palette::overlayBg));
    g.fillRoundedRectangle(to_juce(r), 14.0f);
    g.setColour(col(0xFF282828));
    g.drawRoundedRectangle(to_juce(r), 14.0f, 1.0f);

    g.setColour(col(palette::textSub));
    g.setFont(fonts.sans(12.0f, 600));
    g.drawText("TUNER", juce::Rectangle<float>(r.x + 20.0f, r.y + 14.0f, 120.0f, 20.0f).toNearestInt(),
               juce::Justification::centredLeft);
    g.setColour(col(palette::textDim));
    g.setFont(fonts.mono(11.0f, false));
    g.drawText("A4 = 440 Hz", juce::Rectangle<float>(r.right() - 120.0f, r.y + 14.0f, 100.0f, 20.0f).toNearestInt(),
               juce::Justification::centredRight);

    const bool valid = st.tuner.valid;
    const bool in_tune = valid && std::abs(st.tuner.cents) <= 3.0f;
    const bool is_flat = valid && st.tuner.cents < -3.0f;
    const bool is_sharp = valid && st.tuner.cents > 3.0f;

    // Large center note readout with crisp directional flat/sharp chevrons.
    const float note_cy = r.y + 76.0f;
    g.setFont(fonts.sans(56.0f, 600));
    g.setColour(col(in_tune ? palette::green : palette::text));
    const juce::String note_str = valid ? (juce::String(st.tuner.note_name) + juce::String(st.tuner.octave)) : "--";
    g.drawText(note_str, juce::Rectangle<float>(r.cx() - 80.0f, note_cy - 34.0f, 160.0f, 68.0f).toNearestInt(),
               juce::Justification::centred);

    // Left (flat -> tune up) & Right (sharp -> tune down) target chevrons.
    auto draw_chevron = [&](float x, float y, bool point_right, uint32_t c)
    {
      juce::Path p;
      const float dir = point_right ? 1.0f : -1.0f;
      p.startNewSubPath(x - dir * 5.0f, y - 9.0f);
      p.lineTo(x + dir * 5.0f, y);
      p.lineTo(x - dir * 5.0f, y + 9.0f);
      g.setColour(col(c));
      g.strokePath(p, juce::PathStrokeType(2.4f, juce::PathStrokeType::mitered, juce::PathStrokeType::rounded));
    };
    draw_chevron(r.cx() - 96.0f, note_cy, true,  in_tune ? palette::green : (is_flat  ? palette::namRed : 0xFF2B2B2B));
    draw_chevron(r.cx() + 96.0f, note_cy, false, in_tune ? palette::green : (is_sharp ? palette::namRed : 0xFF2B2B2B));

    // Wide cent meter with highlighted green center lock zone (+/- 3 cents) and scale ticks.
    const RectF bar{r.x + 28.0f, r.y + 136.0f, r.w - 56.0f, 14.0f};
    g.setColour(col(palette::trackBg));
    g.fillRoundedRectangle(to_juce(bar), 7.0f);

    // Center lock zone (+/- 3 cents = 6% of bar width).
    const float lock_w = bar.w * 0.06f;
    const RectF lock_r{bar.cx() - lock_w * 0.5f, bar.y, lock_w, bar.h};
    g.setColour(col(palette::green).withAlpha(in_tune ? 0.35f : 0.14f));
    g.fillRoundedRectangle(to_juce(lock_r), 3.0f);

    // Scale tick marks (-50, -25, -10, 0, +10, +25, +50).
    constexpr float kTicks[] = {-50.0f, -25.0f, -10.0f, 0.0f, 10.0f, 25.0f, 50.0f};
    for (float ct : kTicks)
    {
      const float tx = bar.x + ((ct + 50.0f) / 100.0f) * bar.w;
      const bool is_zero = (ct == 0.0f);
      g.setColour(col(is_zero ? (in_tune ? palette::green : palette::text) : 0xFF3E3E3E));
      g.fillRect(tx - (is_zero ? 1.25f : 0.5f), bar.y - (is_zero ? 5.0f : 3.0f),
                 is_zero ? 2.5f : 1.0f, bar.h + (is_zero ? 10.0f : 6.0f));
    }

    if (valid)
    {
      const float norm = std::clamp((st.tuner.cents + 50.0f) / 100.0f, 0.0f, 1.0f);
      const float px = bar.x + norm * bar.w;
      const uint32_t ind_col = in_tune ? palette::green : (std::abs(st.tuner.cents) <= 10.0f ? palette::gold : palette::namRed);

      // Directional fill from center to current pitch.
      const float fx = std::min(bar.cx(), px);
      const float fw = std::abs(px - bar.cx());
      if (fw > 1.0f)
      {
        g.setColour(col(ind_col).withAlpha(0.32f));
        g.fillRoundedRectangle(fx, bar.y + 2.0f, fw, bar.h - 4.0f, 3.0f);
      }

      // Crisp indicator pill + subtle glow when locked in tune.
      if (in_tune)
      {
        g.setColour(col(palette::green).withAlpha(0.28f));
        g.fillRoundedRectangle(px - 10.0f, bar.y - 5.0f, 20.0f, bar.h + 10.0f, 6.0f);
      }
      g.setColour(col(ind_col));
      g.fillRoundedRectangle(px - 4.0f, bar.y - 3.0f, 8.0f, bar.h + 6.0f, 4.0f);
    }

    // Scale labels (-50 / 0 / +50) and live Hz + cents status.
    g.setColour(col(palette::textDim));
    g.setFont(fonts.mono(10.0f, false));
    g.drawText("-50", juce::Rectangle<float>(bar.x, bar.bottom() + 4.0f, 36.0f, 14.0f).toNearestInt(), juce::Justification::centredLeft);
    g.drawText("+50", juce::Rectangle<float>(bar.right() - 36.0f, bar.bottom() + 4.0f, 36.0f, 14.0f).toNearestInt(), juce::Justification::centredRight);

    char hz_buf[64];
    if (valid)
      std::snprintf(hz_buf, sizeof(hz_buf), "%.2f Hz   |   %+.1f cents%s",
                    static_cast<double>(st.tuner.freq_hz), static_cast<double>(st.tuner.cents),
                    in_tune ? "   |   IN TUNE" : "");
    else
      std::snprintf(hz_buf, sizeof(hz_buf), "Play a single note...");
    g.setColour(col(in_tune ? palette::green : palette::textSub));
    g.setFont(fonts.mono(12.0f, in_tune));
    g.drawText(hz_buf, juce::Rectangle<float>(r.x + 16.0f, r.bottom() - 34.0f, r.w - 32.0f, 22.0f).toNearestInt(),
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
    g.fillRoundedRectangle(to_juce(r), 14.0f);
    g.setColour(col(0xFF262626));
    g.drawRoundedRectangle(to_juce(r), 14.0f, 1.0f);

    // Header row: Presets | [User | Templates] | [Save As] [+ Folder] [Import] [X]
    g.setColour(col(palette::text));
    g.setFont(fonts.sans(palette::type::title, 600));
    g.drawText("Presets", juce::Rectangle<float>(r.x + 16.0f, r.y + 12.0f, 70.0f, 26.0f).toNearestInt(),
               juce::Justification::centredLeft);

    const RectF tab_cap{r.x + 84.0f, r.y + 13.0f, 126.0f, 24.0f};
    g.setColour(col(palette::well));
    g.fillRoundedRectangle(to_juce(tab_cap), 12.0f);
    draw_pill(g, fonts, {{tab_cap.x + 2.0f, tab_cap.y + 2.0f, 52.0f, 20.0f}, "pre_tab_user", "User",
                         st.preset_tab == 0, palette::white, st.hovered_id == "pre_tab_user", PillIcon::None, PillStyle::MiniSeg});
    draw_pill(g, fonts, {{tab_cap.x + 54.0f, tab_cap.y + 2.0f, 70.0f, 20.0f}, "pre_tab_tmpl", "Templates",
                         st.preset_tab == 1, palette::white, st.hovered_id == "pre_tab_tmpl", PillIcon::None, PillStyle::MiniSeg});

    draw_pill(g, fonts, {{r.right() - 210.0f, r.y + 12.0f, 58.0f, 26.0f}, "pre_save_as", "Save As",
                         true, palette::white, st.hovered_id == "pre_save_as"});
    draw_pill(g, fonts, {{r.right() - 146.0f, r.y + 12.0f, 60.0f, 26.0f}, "pre_new_folder", "+ Folder",
                         st.preset_inline_mode == PresetInlineMode::NewFolder, palette::white, st.hovered_id == "pre_new_folder"});
    draw_pill(g, fonts, {{r.right() - 80.0f, r.y + 12.0f, 46.0f, 26.0f}, "pre_import", "Import",
                         false, palette::white, st.hovered_id == "pre_import"});
    draw_pill(g, fonts, {{r.right() - 30.0f, r.y + 12.0f, 20.0f, 26.0f}, "overlay_close", "x",
                         false, palette::white, st.hovered_id == "overlay_close"});

    float cur_y = r.y + 46.0f;

    // Optional inline Save As or + New Folder sheet
    if (st.preset_inline_mode == PresetInlineMode::SaveAs)
    {
      const RectF box{r.x + 14.0f, cur_y, r.w - 28.0f, 62.0f};
      g.setColour(col(palette::card));
      g.fillRoundedRectangle(to_juce(box), 10.0f);
      g.setColour(col(0xFF343434));
      g.drawRoundedRectangle(to_juce(box), 10.0f, 1.0f);

      g.setColour(col(palette::text));
      g.setFont(fonts.sans(11.5f, 600));
      g.drawText("Save Preset As", juce::Rectangle<float>(box.x + 10.0f, box.y + 6.0f, 120.0f, 18.0f).toNearestInt(),
                 juce::Justification::centredLeft);

      draw_pill(g, fonts, {{box.right() - 56.0f, box.y + 5.0f, 48.0f, 20.0f}, "pre_inline_cancel", "Cancel",
                           false, palette::white, st.hovered_id == "pre_inline_cancel"});

      const RectF inp{box.x + 10.0f, box.y + 28.0f, 198.0f, 26.0f};
      g.setColour(col(0xFF101010));
      g.fillRoundedRectangle(to_juce(inp), 6.0f);
      g.setColour(col(palette::white));
      g.drawRoundedRectangle(to_juce(inp), 6.0f, 1.2f);
      g.setColour(col(palette::text));
      g.setFont(fonts.sans(12.0f, 500));
      g.drawText(st.preset_input_text + "|",
                 juce::Rectangle<float>(inp.x + 8.0f, inp.y, inp.w - 14.0f, inp.h).toNearestInt(),
                 juce::Justification::centredLeft, true);

      const juce::String folder_lbl = (!st.preset_folders.empty() &&
                                       st.preset_save_folder_idx >= 0 &&
                                       st.preset_save_folder_idx < static_cast<int>(st.preset_folders.size()))
                                          ? st.preset_folders[static_cast<std::size_t>(st.preset_save_folder_idx)]
                                          : "Presets";
      draw_pill(g, fonts, {{box.x + 214.0f, box.y + 28.0f, 124.0f, 26.0f}, "pre_save_folder_cycle", folder_lbl,
                           false, palette::white, st.hovered_id == "pre_save_folder_cycle", PillIcon::Folder});
      draw_pill(g, fonts, {{box.right() - 62.0f, box.y + 28.0f, 54.0f, 26.0f}, "pre_inline_confirm", "Save",
                           true, palette::white, st.hovered_id == "pre_inline_confirm"});
      cur_y += 70.0f;
    }
    else if (st.preset_inline_mode == PresetInlineMode::NewFolder)
    {
      const RectF box{r.x + 14.0f, cur_y, r.w - 28.0f, 40.0f};
      g.setColour(col(palette::card));
      g.fillRoundedRectangle(to_juce(box), 10.0f);
      g.setColour(col(0xFF343434));
      g.drawRoundedRectangle(to_juce(box), 10.0f, 1.0f);

      const RectF inp{box.x + 8.0f, box.y + 7.0f, box.w - 122.0f, 26.0f};
      g.setColour(col(0xFF101010));
      g.fillRoundedRectangle(to_juce(inp), 6.0f);
      g.setColour(col(palette::white));
      g.drawRoundedRectangle(to_juce(inp), 6.0f, 1.2f);
      g.setColour(col(st.preset_input_text.isEmpty() ? palette::textDim : palette::text));
      g.setFont(fonts.sans(12.0f, 500));
      g.drawText(st.preset_input_text.isEmpty() ? "Folder name..." : (st.preset_input_text + "|"),
                 juce::Rectangle<float>(inp.x + 8.0f, inp.y, inp.w - 14.0f, inp.h).toNearestInt(),
                 juce::Justification::centredLeft, true);

      draw_pill(g, fonts, {{box.right() - 106.0f, box.y + 7.0f, 58.0f, 26.0f}, "pre_inline_confirm", "Create",
                           true, palette::white, st.hovered_id == "pre_inline_confirm"});
      draw_pill(g, fonts, {{box.right() - 42.0f, box.y + 7.0f, 34.0f, 26.0f}, "pre_inline_cancel", "x",
                           false, palette::white, st.hovered_id == "pre_inline_cancel"});
      cur_y += 48.0f;
    }

    // Search bar
    const RectF srch{r.x + 14.0f, cur_y, r.w - 28.0f, 28.0f};
    g.setColour(col(palette::card));
    g.fillRoundedRectangle(to_juce(srch), 8.0f);
    const bool has_q = st.preset_search.isNotEmpty();
    g.setColour(col(has_q ? palette::text : palette::textDim));
    g.setFont(fonts.sans(palette::type::control, 500));
    draw_crisp_text(g, has_q ? st.preset_search : "Type to search presets...",
                    {srch.x + 10.0f, srch.y, srch.w - 34.0f, srch.h}, juce::Justification::centredLeft);
    if (has_q)
      draw_pill(g, fonts, {{srch.right() - 24.0f, srch.y + 2.0f, 22.0f, 24.0f}, "pre_search_clear", "x",
                           false, palette::white, st.hovered_id == "pre_search_clear"});
    cur_y += 34.0f;

    // Breadcrumb row (User tab)
    if (st.preset_tab == 0)
    {
      const RectF nav{r.x + 14.0f, cur_y, r.w - 28.0f, 24.0f};
      const bool in_sub = st.preset_current_folder.isNotEmpty() && !has_q;
      if (in_sub)
        draw_pill(g, fonts, {{nav.x, nav.y, 24.0f, 24.0f}, "pre_back", "", false, palette::white,
                             st.hovered_id == "pre_back", PillIcon::Prev});

      const juce::String crumb = has_q ? "Search results"
                                       : (in_sub ? ("Presets  >  " + st.preset_current_folder) : "Presets");
      g.setColour(col(palette::text));
      g.setFont(fonts.sans(palette::type::caption, 600));
      draw_crisp_text(g, crumb, {nav.x + (in_sub ? 30.0f : 4.0f), nav.y, nav.w - 110.0f, nav.h}, juce::Justification::centredLeft);

      const juce::String cnt = juce::String(static_cast<int>(st.preset_rows.size())) +
                               (in_sub || has_q ? " presets" : " folders");
      g.setColour(col(palette::textDim));
      g.setFont(fonts.sans(palette::type::caption, 500));
      draw_crisp_text(g, cnt, {nav.right() - 80.0f, nav.y, 76.0f, nav.h}, juce::Justification::centredRight);
      cur_y += 28.0f;
    }

    // Scrollable folder / preset list
    const float bottom_pad = st.preset_toast_ticks > 0 ? 30.0f : 12.0f;
    const float row_h = 38.0f;
    const int max_rows = std::max(1, static_cast<int>((r.bottom() - cur_y - bottom_pad) / row_h));

    if (st.preset_rows.empty())
    {
      g.setColour(col(palette::textDim));
      g.setFont(fonts.sans(palette::type::control, 500));
      const juce::String msg = has_q ? "No matching presets" : "Empty folder - click Save As to save a preset here";
      g.drawText(msg, juce::Rectangle<float>(r.x + 20.0f, cur_y + 28.0f, r.w - 40.0f, 36.0f).toNearestInt(),
                 juce::Justification::centred);
    }
    else
    {
      for (int i = 0; i < max_rows; ++i)
      {
        const int idx = st.preset_scroll + i;
        if (idx >= static_cast<int>(st.preset_rows.size()))
          break;
        const auto& e = st.preset_rows[static_cast<std::size_t>(idx)];
        const RectF row{r.x + 14.0f, cur_y + static_cast<float>(i) * row_h, r.w - 28.0f, row_h - 4.0f};
        const bool hov = (st.hovered_id == "pre_row_" + juce::String(i));
        const bool hov_dup = (st.hovered_id == "pre_dup_" + juce::String(i));
        const bool hov_del = (st.hovered_id == "pre_del_" + juce::String(i));

        g.setColour(col((e.is_active || hov || hov_dup || hov_del) ? palette::cardHover : palette::card));
        g.fillRoundedRectangle(to_juce(row), 8.0f);
        if (e.is_active)
        {
          g.setColour(col(palette::white));
          g.drawRoundedRectangle(to_juce(row), 8.0f, 1.5f);
        }

        if (e.is_folder)
        {
          draw_glyph(g, PillIcon::Folder, row.x + 17.0f, row.cy(), palette::gold);
          g.setColour(col(palette::text));
          g.setFont(fonts.sans(palette::type::value, 600));
          draw_crisp_text(g, e.name, {row.x + 34.0f, row.y, row.w - 110.0f, row.h}, juce::Justification::centredLeft);

          if (e.has_active_child)
          {
            g.setColour(col(palette::white));
            g.fillEllipse(row.right() - 62.0f, row.cy() - 3.0f, 6.0f, 6.0f);
          }
          g.setColour(col(palette::textDim));
          g.setFont(fonts.sans(palette::type::caption, 500));
          draw_crisp_text(g, e.meta, {row.right() - 52.0f, row.y, 26.0f, row.h}, juce::Justification::centredRight);
          draw_glyph(g, PillIcon::Next, row.right() - 14.0f, row.cy(), palette::textDim);
        }
        else
        {
          g.setColour(col(palette::text));
          g.setFont(fonts.sans(palette::type::value, e.is_active ? 600 : 500));
          const float right_reserve = e.is_template ? 78.0f : 104.0f;
          draw_crisp_text(g, e.name, {row.x + 12.0f, row.y, row.w - 12.0f - right_reserve, row.h}, juce::Justification::centredLeft);

          if (!e.is_template && (hov || hov_dup || hov_del))
          {
            const RectF dup_r{row.right() - (e.is_active ? 98.0f : 72.0f), row.y + 4.0f, 34.0f, 22.0f};
            const RectF del_r{dup_r.right() + 4.0f, row.y + 4.0f, 30.0f, 22.0f};
            g.setColour(col(hov_dup ? 0xFF333333 : 0xFF242424));
            g.fillRoundedRectangle(to_juce(dup_r), 5.0f);
            g.setColour(col(hov_dup ? palette::white : palette::textSub));
            g.setFont(fonts.sans(palette::type::caption, 600));
            draw_crisp_text(g, "Copy", to_juce(dup_r), juce::Justification::centred);

            g.setColour(col(hov_del ? 0xFF331818 : 0xFF242424));
            g.fillRoundedRectangle(to_juce(del_r), 5.0f);
            g.setColour(col(hov_del ? palette::namRed : palette::textSub));
            draw_crisp_text(g, "Del", to_juce(del_r), juce::Justification::centred);
          }
          else if (e.meta.isNotEmpty() && !e.is_active)
          {
            g.setColour(col(palette::textDim));
            g.setFont(fonts.sans(palette::type::caption, 500));
            draw_crisp_text(g, e.meta, {row.right() - 96.0f, row.y, 86.0f, row.h}, juce::Justification::centredRight);
          }

          if (e.is_active)
          {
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
        }
      }
    }

    if (st.preset_toast_ticks > 0 && st.preset_toast.isNotEmpty())
    {
      g.setColour(col(palette::green));
      g.setFont(fonts.sans(palette::type::caption, 600));
      draw_crisp_text(g, st.preset_toast, {r.x + 16.0f, r.bottom() - 24.0f, r.w - 32.0f, 18.0f}, juce::Justification::centredLeft);
    }
  }
  else if (st.open_overlay == OverlayKind::Tone3000)
  {
    const auto r = Layout::t3kSheetRect();
    g.setColour(col(palette::overlayBg));
    g.fillRoundedRectangle(to_juce(r), 14.0f);
    g.setColour(col(0xFF262626));
    g.drawRoundedRectangle(to_juce(r), 14.0f, 1.0f);

    const uint32_t accent = st.t3k_ir_only ? palette::irBlue : palette::namRed;

    // Unified Header: [< Back] | NAM/IR Browser | [Local Files | TONE3000] | Right: [@user / Sign In] [x]
    draw_pill(g, fonts, {{r.x + 16.0f, r.y + 14.0f, 72.0f, 28.0f}, "t3k_back", "Back",
                         false, palette::white, st.hovered_id == "t3k_back", PillIcon::Prev});

    g.setColour(col(palette::text));
    g.setFont(fonts.sans(palette::type::title, 600));
    g.drawText(st.t3k_ir_only ? "IR Browser" : "NAM Browser",
               juce::Rectangle<float>(r.x + 100.0f, r.y + 14.0f, 126.0f, 28.0f).toNearestInt(),
               juce::Justification::centredLeft);

    const RectF src_cap{r.x + 230.0f, r.y + 14.0f, 236.0f, 28.0f};
    g.setColour(col(palette::well));
    g.fillRoundedRectangle(to_juce(src_cap), 14.0f);
    draw_pill(g, fonts, {{src_cap.x + 2.0f, src_cap.y + 2.0f, 116.0f, 24.0f}, "src_local", "Local Files",
                         false, palette::text, st.hovered_id == "src_local", PillIcon::Monitor, PillStyle::CapsuleSeg});
    draw_pill(g, fonts, {{src_cap.x + 118.0f, src_cap.y + 2.0f, 116.0f, 24.0f}, "src_t3k", "TONE3000",
                         true, palette::text, st.hovered_id == "src_t3k", PillIcon::T3kLogo, PillStyle::CapsuleSeg});

    if (st.t3k_signed_in)
    {
      g.setColour(col(palette::textSub));
      g.setFont(fonts.sans(palette::type::caption, 600));
      draw_crisp_text(g, "@" + st.t3k_username, {r.right() - 252.0f, r.y + 14.0f, 132.0f, 28.0f}, juce::Justification::centredRight);
      draw_pill(g, fonts, {{r.right() - 114.0f, r.y + 14.0f, 72.0f, 28.0f}, "t3k_signout", "Sign Out",
                           false, palette::white, st.hovered_id == "t3k_signout"});
    }
    else
    {
      draw_pill(g, fonts, {{r.right() - 124.0f, r.y + 14.0f, 82.0f, 28.0f}, "t3k_signin",
                           st.t3k_signing_in ? "Opening..." : "Sign In",
                           true, palette::namRed, st.hovered_id == "t3k_signin"});
    }
    draw_pill(g, fonts, {{r.right() - 36.0f, r.y + 14.0f, 22.0f, 28.0f}, "overlay_close", "x",
                         false, palette::white, st.hovered_id == "overlay_close"});

    // Centered Sign-In / API Key setup panel when explicitly toggled or signing in with no key.
    if (st.t3k_show_auth_panel)
    {
      const RectF card{r.cx() - 250.0f, r.y + 112.0f, 500.0f, 268.0f};
      g.setColour(col(palette::card));
      g.fillRoundedRectangle(to_juce(card), 14.0f);

      g.setColour(col(palette::text));
      g.setFont(fonts.sans(palette::type::title, 600));
      g.drawText("Connect TONE3000", juce::Rectangle<float>(card.x + 24.0f, card.y + 22.0f, card.w - 48.0f, 26.0f).toNearestInt(),
                 juce::Justification::centred);

      g.setColour(col(palette::textSub));
      g.setFont(fonts.sans(palette::type::caption, 500));
      g.drawText("Paste your Publishable API Key (t3k_pub_...) from tone3000.com -> Settings -> API Keys",
                 juce::Rectangle<float>(card.x + 24.0f, card.y + 56.0f, card.w - 48.0f, 34.0f).toNearestInt(),
                 juce::Justification::centred);

      const RectF key_box{card.x + 28.0f, card.y + 104.0f, card.w - 56.0f, 34.0f};
      g.setColour(col(palette::well));
      g.fillRoundedRectangle(to_juce(key_box), 8.0f);
      g.setColour(col(st.t3k_key_editing ? palette::white : 0xFF343434));
      g.drawRoundedRectangle(to_juce(key_box), 8.0f, 1.2f);
      g.setColour(col(st.t3k_key_input.isEmpty() ? palette::textDim : palette::text));
      g.setFont(fonts.sans(palette::type::control, 500));
      const juce::String ktxt = st.t3k_key_input.isEmpty()
                                    ? "Click & press Ctrl+V to paste t3k_pub_..."
                                    : (st.t3k_key_editing ? (st.t3k_key_input + "|") : st.t3k_key_input);
      draw_crisp_text(g, ktxt, {key_box.x + 10.0f, key_box.y, key_box.w - 20.0f, key_box.h}, juce::Justification::centredLeft);

      draw_pill(g, fonts, {{card.cx() - 150.0f, card.y + 158.0f, 142.0f, 34.0f}, "t3k_save_key", "Save Key & Sign In",
                           true, palette::namRed, st.hovered_id == "t3k_save_key"});
      draw_pill(g, fonts, {{card.cx() + 8.0f, card.y + 158.0f, 142.0f, 34.0f}, "t3k_browse_guest", "Browse Public",
                           false, palette::white, st.hovered_id == "t3k_browse_guest"});

      if (st.t3k_status.isNotEmpty())
      {
        g.setColour(col(palette::gold));
        g.setFont(fonts.sans(palette::type::caption, 500));
        draw_crisp_text(g, st.t3k_status, {card.x + 24.0f, card.y + 210.0f, card.w - 48.0f, 22.0f}, juce::Justification::centred);
      }
      return;
    }

    // Search bar (y = r.y + 54; in NAM mode includes Tone2Vec Match WAV + Rec Clip buttons)
    const float srch_w = st.t3k_ir_only ? (r.w - 116.0f) : (r.w - 318.0f);
    const RectF srch{r.x + 16.0f, r.y + 54.0f, srch_w, 34.0f};
    g.setColour(col(palette::card));
    g.fillRoundedRectangle(to_juce(srch), 9.0f);
    if (st.t3k_search_focused)
    {
      g.setColour(col(0xFF4A4A4A));
      g.drawRoundedRectangle(to_juce(srch), 9.0f, 1.2f);
    }
    const bool has_q = st.t3k_search.isNotEmpty();
    const auto srch_font = fonts.sans(palette::type::control, 500);
    g.setFont(srch_font);
    g.setColour(col(has_q ? palette::text : palette::textDim));
    draw_crisp_text(g, has_q ? st.t3k_search : "Search amps, pedals, makers, tags... (press Enter)",
                    {srch.x + 12.0f, srch.y, srch.w - 40.0f, srch.h}, juce::Justification::centredLeft);
    if (st.t3k_search_focused && st.t3k_caret_visible)
    {
      const float txt_w = has_q ? juce::GlyphArrangement::getStringWidth(srch_font, st.t3k_search) : 0.0f;
      const float caret_x = std::min(srch.x + 12.0f + txt_w + (has_q ? 1.5f : 0.0f), srch.right() - 34.0f);
      g.setColour(col(palette::white));
      g.fillRect(caret_x, srch.y + 8.0f, 1.6f, srch.h - 16.0f);
    }
    if (has_q)
      draw_pill(g, fonts, {{srch.right() - 28.0f, srch.y + 4.0f, 24.0f, 26.0f}, "t3k_search_clear", "x",
                           false, palette::white, st.hovered_id == "t3k_search_clear"});
    const float go_w = st.t3k_ir_only ? 76.0f : 70.0f;
    draw_pill(g, fonts, {{srch.right() + 8.0f, srch.y, go_w, 34.0f}, "t3k_search_go", "Search",
                         true, palette::text, st.hovered_id == "t3k_search_go"});
    if (!st.t3k_ir_only)
    {
      const float wav_x = srch.right() + 8.0f + go_w + 8.0f;
      draw_pill(g, fonts, {{wav_x, srch.y, 94.0f, 34.0f}, "t3k_match_wav", "Match WAV",
                           false, palette::text, st.hovered_id == "t3k_match_wav"});
      const float rec_x = wav_x + 94.0f + 8.0f;
      const juce::String rec_lbl = st.t3k_recording
                                       ? ("Stop " + juce::String(st.t3k_record_sec, 1) + "s")
                                       : "Rec Clip";
      draw_pill(g, fonts, {{rec_x, srch.y, 100.0f, 34.0f}, "t3k_match_rec", rec_lbl,
                           st.t3k_recording, st.t3k_recording ? palette::namRed : palette::text,
                           st.hovered_id == "t3k_match_rec"});
    }

    // Filter bar (y = r.y + 96): Sort well (Trending | Top | Latest | Favorites) + Gear well + status readout
    const float fy = r.y + 96.0f;
    const RectF sort_cap{r.x + 16.0f, fy, 276.0f, 28.0f};
    g.setColour(col(palette::well));
    g.fillRoundedRectangle(to_juce(sort_cap), 14.0f);
    draw_pill(g, fonts, {{sort_cap.x + 2.0f,   sort_cap.y + 2.0f, 76.0f, 24.0f}, "t3k_sort_0", "Trending",
                         st.t3k_sort == plugin::T3kSort::Trending, palette::white, st.hovered_id == "t3k_sort_0", PillIcon::None, PillStyle::CapsuleSeg});
    draw_pill(g, fonts, {{sort_cap.x + 78.0f,  sort_cap.y + 2.0f, 50.0f, 24.0f}, "t3k_sort_3", "Top",
                         st.t3k_sort == plugin::T3kSort::MostDownloaded, palette::white, st.hovered_id == "t3k_sort_3", PillIcon::None, PillStyle::CapsuleSeg});
    draw_pill(g, fonts, {{sort_cap.x + 128.0f, sort_cap.y + 2.0f, 64.0f, 24.0f}, "t3k_sort_1", "Latest",
                         st.t3k_sort == plugin::T3kSort::Latest, palette::white, st.hovered_id == "t3k_sort_1", PillIcon::None, PillStyle::CapsuleSeg});
    draw_pill(g, fonts, {{sort_cap.x + 192.0f, sort_cap.y + 2.0f, 82.0f, 24.0f}, "t3k_sort_2", "Favorites",
                         st.t3k_sort == plugin::T3kSort::Favorites, palette::white, st.hovered_id == "t3k_sort_2", PillIcon::None, PillStyle::CapsuleSeg});

    if (!st.t3k_ir_only)
    {
      const RectF gear_cap{sort_cap.right() + 10.0f, fy, 434.0f, 28.0f};
      g.setColour(col(palette::well));
      g.fillRoundedRectangle(to_juce(gear_cap), 14.0f);
      const char* glbls[6] = {"All", "Amp + Cab", "Amp Head", "Cabinet", "Pedal", "Outboard"};
      const float gws[6] = {46.0f, 86.0f, 84.0f, 72.0f, 62.0f, 80.0f};
      float gx = gear_cap.x + 2.0f;
      for (int i = 0; i < 6; ++i)
      {
        const auto id = "t3k_gear_" + juce::String(i);
        draw_pill(g, fonts, {{gx, gear_cap.y + 2.0f, gws[i], 24.0f}, id, glbls[i],
                             static_cast<int>(st.t3k_gear) == i, palette::text, st.hovered_id == id, PillIcon::None, PillStyle::CapsuleSeg});
        gx += gws[i];
      }
    }

    if (st.t3k_loading || st.t3k_status.isNotEmpty())
    {
      const bool is_err = !st.t3k_loading &&
                          (st.t3k_status.containsIgnoreCase("failed") ||
                           st.t3k_status.containsIgnoreCase("error") ||
                           st.t3k_status.containsIgnoreCase("expired"));
      g.setColour(col(st.t3k_loading ? palette::gold : (is_err ? palette::namRed : palette::green)));
      g.setFont(fonts.sans(palette::type::caption, 600));
      draw_crisp_text(g, st.t3k_loading ? "Loading from TONE3000..." : st.t3k_status,
                      {r.right() - 360.0f, fy, 344.0f, 28.0f}, juce::Justification::centredRight);
    }

    const float content_y = r.y + 136.0f;
    const float footer_y = r.bottom() - 36.0f;

    // Helper for crisp classic Lucide-style vector Heart and Info icons on T3K cards & detail view.
    auto draw_heart_icon = [&](float cx, float cy, bool filled, uint32_t colour)
    {
      juce::Path h;
      h.startNewSubPath(cx, cy + 5.6f);
      h.cubicTo(cx - 1.2f, cy + 4.4f, cx - 6.4f, cy + 1.0f, cx - 6.4f, cy - 2.1f);
      h.cubicTo(cx - 6.4f, cy - 4.7f, cx - 4.3f, cy - 6.0f, cx - 2.4f, cy - 6.0f);
      h.cubicTo(cx - 1.0f, cy - 6.0f, cx - 0.3f, cy - 5.1f, cx, cy - 3.9f);
      h.cubicTo(cx + 0.3f, cy - 5.1f, cx + 1.0f, cy - 6.0f, cx + 2.4f, cy - 6.0f);
      h.cubicTo(cx + 4.3f, cy - 6.0f, cx + 6.4f, cy - 4.7f, cx + 6.4f, cy - 2.1f);
      h.cubicTo(cx + 6.4f, cy + 1.0f, cx + 1.2f, cy + 4.4f, cx, cy + 5.6f);
      h.closeSubPath();
      g.setColour(col(colour));
      if (filled)
        g.fillPath(h);
      else
        g.strokePath(h, juce::PathStrokeType(1.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    };
    auto draw_info_icon = [&](float cx, float cy, uint32_t colour)
    {
      g.setColour(col(colour));
      g.drawEllipse(cx - 6.0f, cy - 6.0f, 12.0f, 12.0f, 1.35f);
      g.fillEllipse(cx - 0.9f, cy - 3.6f, 1.8f, 1.8f);
      g.drawLine(cx, cy - 0.6f, cx, cy + 3.4f, 1.45f);
    };

    // Pack Info + Multi-capture Detail View OR 2-column horizontal visual card grid.
    if (st.t3k_selected_tone_id > 0)
    {
      const auto& sc = st.t3k_selected_card;
      draw_pill(g, fonts, {{r.x + 16.0f, content_y, 118.0f, 28.0f}, "t3k_models_back", "All Tones",
                           false, palette::white, st.hovered_id == "t3k_models_back", PillIcon::Prev});

      if (!st.t3k_ir_only && !st.t3k_models.empty())
        draw_pill(g, fonts, {{r.right() - 334.0f, content_y, 102.0f, 28.0f}, "t3k_detail_similar", "Find Similar",
                             false, palette::green, st.hovered_id == "t3k_detail_similar"});
      draw_pill(g, fonts, {{r.right() - 226.0f, content_y, 98.0f, 28.0f}, "t3k_detail_fav",
                           sc.favorited ? "Favorited" : "Favorite",
                           sc.favorited, sc.favorited ? palette::namRed : palette::text, st.hovered_id == "t3k_detail_fav"});
      draw_pill(g, fonts, {{r.right() - 122.0f, content_y, 106.0f, 28.0f}, "t3k_detail_web", "Open on T3K",
                           false, palette::text, st.hovered_id == "t3k_detail_web"});

      // 2-Column Pack Info Layout: Left = Pack Metadata + Clipped Description | Right = Captures List
      const float pane_y = content_y + 36.0f;
      const float pane_h = footer_y - pane_y - 10.0f;
      const RectF info_card{r.x + 16.0f, pane_y, 480.0f, pane_h};
      g.setColour(col(palette::card));
      g.fillRoundedRectangle(to_juce(info_card), 12.0f);
      g.setColour(col(0xFF242424));
      g.drawRoundedRectangle(to_juce(info_card), 12.0f, 1.0f);

      const RectF tr{info_card.x + 14.0f, info_card.y + 14.0f, 80.0f, 80.0f};
      g.saveState();
      juce::Path clip;
      clip.addRoundedRectangle(to_juce(tr), 8.0f);
      g.reduceClipRegion(clip);
      g.setColour(col(palette::well));
      g.fillRect(to_juce(tr));
      if (const auto it = st.t3k_thumbs.find(sc.id); it != st.t3k_thumbs.end() && it->second.isValid())
        g.drawImage(it->second, to_juce(tr), juce::RectanglePlacement::fillDestination);
      else if (st.t3k_ir_only)
        draw_ir_icon(g, tr.cx(), tr.cy(), palette::textSub, 1.0f);
      else
        draw_nam_icon(g, tr.cx(), tr.cy(), palette::textSub, 1.0f);
      g.restoreState();

      const float ix = tr.right() + 14.0f;
      const float iw = info_card.right() - ix - 14.0f;
      g.setColour(col(palette::text));
      g.setFont(fonts.sans(palette::type::title, 600));
      g.drawFittedText(sc.title.isNotEmpty() ? sc.title : st.t3k_selected_tone_title,
                       juce::Rectangle<float>(ix, info_card.y + 14.0f, iw, 44.0f).toNearestInt(),
                       juce::Justification::topLeft, 2, 1.0f);

      const juce::String meta_sub = (sc.creator.isNotEmpty() ? ("@" + sc.creator + "   ") : "") + sc.gear_label;
      g.setColour(col(palette::textSub));
      g.setFont(fonts.sans(palette::type::caption, 500));
      draw_crisp_text(g, meta_sub, {ix, info_card.y + 66.0f, iw, 20.0f}, juce::Justification::centredLeft);

      // Clipped scrollable-style description area (never overflows outside info_card!)
      const RectF desc_r{info_card.x + 14.0f, tr.bottom() + 14.0f, info_card.w - 28.0f, info_card.bottom() - (tr.bottom() + 26.0f)};
      const juce::String desc = sc.description.isNotEmpty() ? sc.description : "No description provided by creator.";
      g.saveState();
      g.reduceClipRegion(to_juce(desc_r).toNearestInt());
      juce::AttributedString attr;
      attr.append(desc, fonts.sans(palette::type::caption, 400), col(palette::textSub));
      attr.setLineSpacing(3.0f);
      juce::TextLayout tl;
      tl.createLayout(attr, desc_r.w);
      tl.draw(g, to_juce(desc_r));
      g.restoreState();

      // Right Column: Captures List
      const float rx = info_card.right() + 14.0f;
      const float rw = r.right() - 16.0f - rx;
      g.setColour(col(palette::textDim));
      g.setFont(fonts.sans(palette::type::caption, 600));
      draw_crisp_text(g, "CAPTURES (" + juce::String(static_cast<int>(st.t3k_models.size())) + ")",
                      {rx + 2.0f, pane_y + 2.0f, rw, 20.0f}, juce::Justification::centredLeft);

      const float list_y = pane_y + 26.0f;
      const float row_h = 40.0f;
      const int max_rows = std::max(1, static_cast<int>((footer_y - list_y - 8.0f) / row_h));
      for (int i = 0; i < max_rows; ++i)
      {
        const int idx = st.t3k_models_scroll + i;
        if (idx >= static_cast<int>(st.t3k_models.size())) break;
        const auto& m = st.t3k_models[static_cast<std::size_t>(idx)];
        const RectF row{rx, list_y + static_cast<float>(i) * row_h, rw, row_h - 4.0f};
        const bool hov = (st.hovered_id == "t3k_model_" + juce::String(i));
        g.setColour(col(hov ? 0xFF202020 : palette::card));
        g.fillRoundedRectangle(to_juce(row), 9.0f);
        g.setColour(col(hov ? 0xFF3E3E3E : 0xFF242424));
        g.drawRoundedRectangle(to_juce(row), 9.0f, 1.0f);

        g.setColour(col(palette::textSub));
        g.fillEllipse(row.x + 14.0f, row.cy() - 3.5f, 7.0f, 7.0f);

        g.setColour(col(palette::text));
        g.setFont(fonts.sans(palette::type::value, 500));
        draw_crisp_text(g, m.name, {row.x + 30.0f, row.y, row.w - 156.0f, row.h}, juce::Justification::centredLeft);

        g.setColour(col(m.cached_locally ? palette::green : palette::textSub));
        g.setFont(fonts.sans(palette::type::caption, 600));
        draw_crisp_text(g, m.cached_locally ? "Load (Cached)" : "Download & Load",
                        {row.right() - 122.0f, row.y, 110.0f, row.h}, juce::Justification::centredRight);
      }
    }
    else if (st.t3k_tones.empty())
    {
      g.setColour(col(palette::textDim));
      g.setFont(fonts.sans(palette::type::value, 500));
      const juce::String msg = st.t3k_loading ? "Fetching NAM A2 tones from TONE3000..."
                                              : (st.t3k_status.isNotEmpty() ? st.t3k_status : "No tones found - try another search or filter.");
      g.drawText(msg, juce::Rectangle<float>(r.x + 40.0f, content_y + 120.0f, r.w - 80.0f, 40.0f).toNearestInt(),
                 juce::Justification::centred);
    }
    else
    {
      // 2-Column x 3-Row horizontal visual cards (6 per page, square thumbnail left + crisp metadata right).
      const float gap = 12.0f;
      const float cw = (r.w - 32.0f - gap) * 0.5f;
      const float ch = 116.0f;
      for (int i = 0; i < std::min(6, static_cast<int>(st.t3k_tones.size())); ++i)
      {
        const auto& t = st.t3k_tones[static_cast<std::size_t>(i)];
        const int col_i = i % 2;
        const int row_i = i / 2;
        const RectF card{r.x + 16.0f + static_cast<float>(col_i) * (cw + gap),
                         content_y + static_cast<float>(row_i) * (ch + 10.0f), cw, ch};
        const bool hov_fav = (st.hovered_id == "t3k_fav_" + juce::String(i));
        const bool hov_info = (st.hovered_id == "t3k_info_" + juce::String(i));
        const bool hov = (st.hovered_id == "t3k_card_" + juce::String(i)) || hov_fav || hov_info;
        g.setColour(col(hov ? 0xFF202020 : palette::card));
        g.fillRoundedRectangle(to_juce(card), 12.0f);
        g.setColour(col(hov ? 0xFF3E3E3E : 0xFF242424));
        g.drawRoundedRectangle(to_juce(card), 12.0f, 1.0f);

        // Left 92x92 rounded thumbnail
        const RectF tr{card.x + 12.0f, card.y + 12.0f, 92.0f, 92.0f};
        g.saveState();
        juce::Path clip;
        clip.addRoundedRectangle(to_juce(tr), 8.0f);
        g.reduceClipRegion(clip);
        g.setColour(col(palette::well));
        g.fillRect(to_juce(tr));
        if (const auto it = st.t3k_thumbs.find(t.id); it != st.t3k_thumbs.end() && it->second.isValid())
        {
          g.drawImage(it->second, to_juce(tr), juce::RectanglePlacement::fillDestination);
        }
        else
        {
          if (st.t3k_ir_only) draw_ir_icon(g, tr.cx(), tr.cy(), accent, 1.1f);
          else draw_nam_icon(g, tr.cx(), tr.cy(), accent, 1.1f);
        }
        g.restoreState();

        // Right metadata column (leave space on top-right when hover icons / favorite heart are visible)
        const float tx = tr.right() + 14.0f;
        const float tw = card.right() - tx - 14.0f;
        const float title_w = (hov || t.favorited) ? (tw - 64.0f) : tw;

        g.setColour(col(palette::text));
        g.setFont(fonts.sans(palette::type::value, 600));
        g.drawFittedText(t.title, juce::Rectangle<float>(tx, card.y + 12.0f, title_w, 38.0f).toNearestInt(),
                         juce::Justification::topLeft, 2, 1.0f);

        // Top-right hover action buttons: Favorite (Heart) + Info (i)
        if (hov || t.favorited)
        {
          const RectF fav_r{card.right() - 66.0f, card.y + 10.0f, 26.0f, 26.0f};
          g.setColour(col(hov_fav ? 0xFF2F2F2F : 0xFF252525));
          g.fillRoundedRectangle(to_juce(fav_r), 7.0f);
          draw_heart_icon(fav_r.cx(), fav_r.cy(), t.favorited,
                          t.favorited ? palette::namRed : (hov_fav ? palette::text : palette::textSub));
        }
        if (hov)
        {
          const RectF info_r{card.right() - 36.0f, card.y + 10.0f, 26.0f, 26.0f};
          g.setColour(col(hov_info ? 0xFF2F2F2F : 0xFF252525));
          g.fillRoundedRectangle(to_juce(info_r), 7.0f);
          draw_info_icon(info_r.cx(), info_r.cy(), hov_info ? palette::text : palette::textSub);
        }

        // Row 2: Gear label + compact NAM A2 / IR badge pill (no dot separators)
        const float row2_y = card.y + 54.0f;
        const auto meta_font = fonts.sans(palette::type::caption, 500);
        g.setFont(meta_font);
        g.setColour(col(palette::textSub));
        const float gear_w = std::min(tw - 74.0f, std::ceil(juce::GlyphArrangement::getStringWidth(meta_font, t.gear_label)) + 2.0f);
        draw_crisp_text(g, t.gear_label, {tx, row2_y, gear_w, 20.0f}, juce::Justification::centredLeft);

        const bool badge_is_ir = t.platform_label.equalsIgnoreCase("IR");
        const juce::String badge_txt = badge_is_ir ? "IR" : (t.is_a2 ? "NAM A2" : t.platform_label);
        const auto badge_font = fonts.sans(11.5f, 600);
        const float badge_w = std::ceil(juce::GlyphArrangement::getStringWidth(badge_font, badge_txt)) + 14.0f;
        const RectF badge_r{tx + gear_w + 8.0f, row2_y + 1.0f, badge_w, 18.0f};
        g.setColour(col(0xFF222222));
        g.fillRoundedRectangle(to_juce(badge_r), 5.0f);
        g.setColour(col(0xFF343434));
        g.drawRoundedRectangle(to_juce(badge_r), 5.0f, 1.0f);
        g.setColour(col(palette::textSub));
        g.setFont(badge_font);
        draw_crisp_text(g, badge_txt, to_juce(badge_r), juce::Justification::centred);

        if (t.similarity >= 0.0f)
        {
          const int pct = std::clamp(static_cast<int>(std::lround(t.similarity * 100.0f)), 0, 100);
          const juce::String sim_txt = juce::String(pct) + "% Match";
          const float sim_w = std::ceil(juce::GlyphArrangement::getStringWidth(badge_font, sim_txt)) + 14.0f;
          const RectF sim_r{badge_r.right() + 6.0f, row2_y + 1.0f, sim_w, 18.0f};
          const uint32_t sim_col = (pct >= 80) ? palette::green : palette::gold;
          g.setColour(col(sim_col).withAlpha(0.14f));
          g.fillRoundedRectangle(to_juce(sim_r), 5.0f);
          g.setColour(col(sim_col).withAlpha(0.45f));
          g.drawRoundedRectangle(to_juce(sim_r), 5.0f, 1.0f);
          g.setColour(col(sim_col));
          g.setFont(badge_font);
          draw_crisp_text(g, sim_txt, to_juce(sim_r), juce::Justification::centred);
        }

        // Row 3: @creator + vector Download icon + vector Files icon (no dot separators)
        const float row3_y = card.y + 82.0f;
        const float row3_cy = row3_y + 10.0f;
        const auto sub_font = fonts.sans(palette::type::caption, 500);
        g.setFont(sub_font);
        float cx = tx;

        if (t.creator.isNotEmpty())
        {
          const juce::String handle = "@" + t.creator;
          const float handle_w = std::min(tw - 120.0f, std::ceil(juce::GlyphArrangement::getStringWidth(sub_font, handle)) + 2.0f);
          g.setColour(col(palette::textDim));
          draw_crisp_text(g, handle, {cx, row3_y, handle_w, 20.0f}, juce::Justification::centredLeft);
          cx += handle_w + 14.0f;
        }

        // Download icon (down-arrow into tray)
        {
          juce::Path dl;
          dl.startNewSubPath(cx + 5.5f, row3_cy - 5.0f);
          dl.lineTo(cx + 5.5f, row3_cy + 1.5f);
          dl.startNewSubPath(cx + 2.8f, row3_cy - 1.0f);
          dl.lineTo(cx + 5.5f, row3_cy + 1.8f);
          dl.lineTo(cx + 8.2f, row3_cy - 1.0f);
          dl.startNewSubPath(cx + 1.2f, row3_cy + 2.6f);
          dl.lineTo(cx + 1.2f, row3_cy + 4.8f);
          dl.lineTo(cx + 9.8f, row3_cy + 4.8f);
          dl.lineTo(cx + 9.8f, row3_cy + 2.6f);
          g.setColour(col(palette::textSub));
          g.strokePath(dl, juce::PathStrokeType(1.3f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
          cx += 15.0f;

          char dl_buf[32];
          if (t.downloads >= 1000)
            std::snprintf(dl_buf, sizeof(dl_buf), "%.1fK", static_cast<double>(t.downloads) * 0.001);
          else
            std::snprintf(dl_buf, sizeof(dl_buf), "%d", t.downloads);
          const juce::String dl_str(dl_buf);
          const float dl_w = std::ceil(juce::GlyphArrangement::getStringWidth(sub_font, dl_str)) + 2.0f;
          g.setColour(col(palette::textDim));
          draw_crisp_text(g, dl_str, {cx, row3_y, dl_w, 20.0f}, juce::Justification::centredLeft);
          cx += dl_w + 13.0f;
        }

        // Files / captures icon (crisp mini folder outline)
        {
          juce::Path fl;
          fl.startNewSubPath(cx + 1.0f, row3_cy - 4.0f);
          fl.lineTo(cx + 4.4f, row3_cy - 4.0f);
          fl.lineTo(cx + 5.6f, row3_cy - 2.4f);
          fl.lineTo(cx + 10.6f, row3_cy - 2.4f);
          fl.lineTo(cx + 10.6f, row3_cy + 4.4f);
          fl.lineTo(cx + 1.0f, row3_cy + 4.4f);
          fl.closeSubPath();
          g.setColour(col(palette::textSub));
          g.strokePath(fl, juce::PathStrokeType(1.3f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
          cx += 15.5f;

          const juce::String cnt_str(t.models_count);
          const float cnt_w = std::ceil(juce::GlyphArrangement::getStringWidth(sub_font, cnt_str)) + 4.0f;
          g.setColour(col(palette::textDim));
          draw_crisp_text(g, cnt_str, {cx, row3_y, cnt_w, 20.0f}, juce::Justification::centredLeft);
        }
      }
    }

    // Footer: Powered by TONE3000 + Pagination (< Page X / Y >)
    g.setColour(col(palette::textDim));
    g.setFont(fonts.sans(palette::type::caption, 500));
    g.drawText("Powered by TONE3000", juce::Rectangle<float>(r.x + 16.0f, footer_y, 200.0f, 26.0f).toNearestInt(),
               juce::Justification::centredLeft);

    if (st.t3k_selected_tone_id <= 0)
    {
      draw_pill(g, fonts, {{r.right() - 178.0f, footer_y, 28.0f, 26.0f}, "t3k_page_prev", "",
                           false, palette::white, st.hovered_id == "t3k_page_prev", PillIcon::Prev});
      g.setColour(col(palette::textSub));
      g.setFont(fonts.sans(palette::type::caption, 600));
      draw_crisp_text(g, "Page " + juce::String(st.t3k_page) + " / " + juce::String(std::max(1, st.t3k_total_pages)),
                      {r.right() - 146.0f, footer_y, 98.0f, 26.0f}, juce::Justification::centred);
      draw_pill(g, fonts, {{r.right() - 44.0f, footer_y, 28.0f, 26.0f}, "t3k_page_next", "",
                           false, palette::white, st.hovered_id == "t3k_page_next", PillIcon::Next});
    }
  }
  else if (st.open_overlay == OverlayKind::Midi)
  {
    const auto r = Layout::midiSheetRect();
    g.setColour(col(palette::overlayBg));
    g.fillRoundedRectangle(to_juce(r), 14.0f);
    g.setColour(col(0xFF262626));
    g.drawRoundedRectangle(to_juce(r), 14.0f, 1.0f);
    g.setColour(col(palette::text));
    g.setFont(fonts.sans(palette::type::title, 600));
    g.drawText("MIDI Mappings", juce::Rectangle<float>(r.x + 18.0f, r.y + 14.0f, 200.0f, 28.0f).toNearestInt(),
               juce::Justification::centredLeft);
    draw_pill(g, fonts, {{r.right() - 36.0f, r.y + 14.0f, 22.0f, 28.0f}, "overlay_close", "x",
                         false, palette::white, st.hovered_id == "overlay_close"});

    // Top-right header controls: [PC -> Presets: ON/OFF] + [Clear All]
    draw_pill(g, fonts, {{r.right() - 294.0f, r.y + 14.0f, 168.0f, 28.0f}, "midi_pc_toggle",
                         st.midi_pc_switches_presets ? "PC -> Presets: ON" : "PC -> Presets: OFF",
                         st.midi_pc_switches_presets, palette::white, st.hovered_id == "midi_pc_toggle"});
    draw_pill(g, fonts, {{r.right() - 118.0f, r.y + 14.0f, 76.0f, 28.0f}, "midi_clear_all", "Clear All",
                         false, palette::namRed, st.hovered_id == "midi_clear_all"});

    // Quick-Learn Footswitch Actions bar
    const float qy = r.y + 52.0f;
    g.setColour(col(palette::textDim));
    g.setFont(fonts.sans(palette::type::caption, 600));
    draw_crisp_text(g, "QUICK LEARN:", {r.x + 16.0f, qy, 88.0f, 28.0f}, juce::Justification::centredLeft);

    const std::array<std::pair<const char*, const char*>, 5> quick_actions = {{
        {"midi_ql_prev",  "Preset Prev"},
        {"midi_ql_next",  "Preset Next"},
        {"midi_ql_ab",    "A / B"},
        {"midi_ql_tuner", "Tuner"},
        {"midi_ql_mute",  "Master Mute"}
    }};
    float qx = r.x + 106.0f;
    const float qw = (r.right() - 16.0f - qx - 24.0f) / 5.0f;
    for (const auto& qa : quick_actions)
    {
      draw_pill(g, fonts, {{qx, qy, qw, 28.0f}, qa.first, qa.second,
                           false, palette::white, st.hovered_id == qa.first});
      qx += qw + 6.0f;
    }

    // Table header
    const float th_y = r.y + 92.0f;
    g.setColour(col(palette::textDim));
    g.setFont(fonts.sans(11.0f, 600));
    draw_crisp_text(g, "TARGET",  {r.x + 24.0f, th_y, 220.0f, 18.0f}, juce::Justification::centredLeft);
    draw_crisp_text(g, "MESSAGE", {r.x + 250.0f, th_y, 140.0f, 18.0f}, juce::Justification::centredLeft);
    draw_crisp_text(g, "MODE",    {r.x + 402.0f, th_y, 92.0f, 18.0f}, juce::Justification::centred);
    draw_crisp_text(g, "ACTIONS", {r.right() - 134.0f, th_y, 110.0f, 18.0f}, juce::Justification::centredRight);

    const float list_y = th_y + 22.0f;
    const float list_h = r.bottom() - list_y - 38.0f;
    const RectF list_box{r.x + 16.0f, list_y, r.w - 32.0f, list_h};
    g.setColour(col(palette::well));
    g.fillRoundedRectangle(to_juce(list_box), 10.0f);
    g.setColour(col(0xFF222222));
    g.drawRoundedRectangle(to_juce(list_box), 10.0f, 1.0f);

    if (st.midi_bindings.empty())
    {
      g.setColour(col(palette::textDim));
      g.setFont(fonts.sans(palette::type::control, 500));
      draw_crisp_text(g, "No MIDI mappings yet. Click a Quick Learn button above or right-click any block/knob.",
                      to_juce(list_box), juce::Justification::centred);
    }
    else
    {
      constexpr float kRowH = 38.0f;
      const int max_rows = std::max(1, static_cast<int>((list_box.h - 10.0f) / kRowH));
      for (int i = 0; i < max_rows; ++i)
      {
        const int idx = st.midi_scroll + i;
        if (idx >= static_cast<int>(st.midi_bindings.size()))
          break;
        const auto& b = st.midi_bindings[static_cast<std::size_t>(idx)];
        const RectF row{list_box.x + 6.0f, list_box.y + 6.0f + static_cast<float>(i) * kRowH, list_box.w - 12.0f, kRowH - 4.0f};
        g.setColour(col(palette::card));
        g.fillRoundedRectangle(to_juce(row), 8.0f);
        g.setColour(col(0xFF242424));
        g.drawRoundedRectangle(to_juce(row), 8.0f, 1.0f);

        g.setColour(col(palette::text));
        g.setFont(fonts.sans(palette::type::control, 600));
        draw_crisp_text(g, b.display_name, {row.x + 10.0f, row.y, 224.0f, row.h}, juce::Justification::centredLeft);

        g.setColour(col(palette::textSub));
        g.setFont(fonts.mono(12.0f, true));
        draw_crisp_text(g, plugin::MidiMapper::format_message(b.msg_type, b.channel, b.number),
                        {row.x + 236.0f, row.y, 142.0f, row.h}, juce::Justification::centredLeft);

        const juce::String mode_id = "midi_mode_" + juce::String(idx);
        draw_pill(g, fonts, {{row.x + 382.0f, row.y + 4.0f, 88.0f, row.h - 8.0f}, mode_id,
                             plugin::MidiMapper::mode_label(b.mode), false, palette::white, st.hovered_id == mode_id});

        const juce::String learn_id = "midi_relearn_" + juce::String(idx);
        draw_pill(g, fonts, {{row.right() - 104.0f, row.y + 4.0f, 64.0f, row.h - 8.0f}, learn_id,
                             "Learn", false, palette::irBlue, st.hovered_id == learn_id});

        const juce::String del_id = "midi_del_" + juce::String(idx);
        draw_pill(g, fonts, {{row.right() - 34.0f, row.y + 4.0f, 28.0f, row.h - 8.0f}, del_id,
                             "", false, palette::namRed, st.hovered_id == del_id, PillIcon::Trash});
      }
    }

    // Footer tip
    g.setColour(col(palette::textDim));
    g.setFont(fonts.sans(11.5f, 500));
    draw_crisp_text(g, "Tip: Right-click any block, knob, or top-bar button anywhere to MIDI Learn.",
                    {r.x + 16.0f, r.bottom() - 30.0f, r.w - 32.0f, 22.0f}, juce::Justification::centredLeft);
  }
}
} // namespace namevo::ui
