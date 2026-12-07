#include <cmath>
#include <cstdio>
#include <string>

#include "ui/KnobLogic.h"
#include "ui/Layout.h"

namespace
{
using namespace namevo::ui;

int g_failures = 0;

void check(bool cond, const char* msg)
{
  if (!cond)
  {
    std::fprintf(stderr, "FAIL: %s\n", msg);
    ++g_failures;
  }
}

bool overlaps(const RectF& a, const RectF& b) noexcept
{
  return a.x < b.right() && b.x < a.right() && a.y < b.bottom() && b.y < a.bottom();
}

void test_knob_logic()
{
  check(std::abs(KnobLogic::apply_drag(0.5f, -90.0f, false) - 1.0f) < 1e-4f,
        "Dragging up 90 px increases norm by 0.5");
  check(KnobLogic::apply_drag(0.1f, 500.0f, false) == 0.0f,
        "Dragging down clamps at 0.0");
  check(std::abs(KnobLogic::apply_drag(0.5f, -120.0f, true) - 0.6f) < 1e-4f,
        "Fine mode (Shift) scales drag sensitivity by ~6.7x");
  check(std::abs(KnobLogic::apply_wheel(0.5f, 0.25f, false) - 0.53f) < 1e-4f,
        "Normal mouse wheel notch increases norm by 0.03");
  check(std::abs(KnobLogic::apply_wheel(0.5f, -0.25f, true) - 0.495f) < 1e-4f,
        "Fine Shift mouse wheel notch decreases norm by 0.005");
  float parsed = 0.0f;
  check(KnobLogic::parse_value("-6.5 dB", -24.0f, 24.0f, false, false, parsed) && std::abs(parsed - (-6.5f)) < 1e-4f,
        "parse_value parses dB strings");
  check(KnobLogic::parse_value("2.5k", 20.0f, 20000.0f, false, false, parsed) && std::abs(parsed - 2500.0f) < 1e-3f,
        "parse_value scales kHz suffix");
  check(KnobLogic::parse_value("75%", 0.0f, 1.0f, true, false, parsed) && std::abs(parsed - 0.75f) < 1e-4f,
        "parse_value converts percent to 0..1");
  check(KnobLogic::parse_value("L85", -1.0f, 1.0f, false, true, parsed) && std::abs(parsed - (-0.85f)) < 1e-4f,
        "parse_value parses pan L85");
  check(KnobLogic::parse_value("C", -1.0f, 1.0f, false, true, parsed) && std::abs(parsed) < 1e-4f,
        "parse_value parses pan C");
  check(KnobLogic::format_db(-120.0f) == "-INF", "format_db(-120) -> -INF");
  check(KnobLogic::format_hz(4500.0f) == "4.50 kHz", "format_hz(4500) -> 4.50 kHz");
  check(KnobLogic::format_pan(0.0f) == "C", "format_pan(0) -> C");
  check(KnobLogic::format_pan(-0.85f) == "L85", "format_pan(-0.85) -> L85");
}

void test_layout_no_overlap()
{
  const auto in_r = Layout::inputNodeRect();
  const auto out_r = Layout::outputNodeRect();

  for (int row = 0; row < 2; ++row)
  {
    for (int col = 0; col < Layout::kGridCols; ++col)
    {
      const auto r = Layout::gridCellRect(row, col);
      check(!overlaps(r, in_r) && !overlaps(r, out_r), "Grid cell does not overlap Input/Output");
      if (col + 1 < Layout::kGridCols)
        check(!overlaps(r, Layout::gridCellRect(row, col + 1)), "Adjacent grid cells do not overlap");
      if (row == 0)
        check(!overlaps(r, Layout::gridCellRect(1, col)), "Row A and Row B cells do not overlap");
    }
  }

  // Compact bottom inspector must be <= 200 px tall and fit all 7 knobs cleanly.
  check(Layout::kInspectorH <= 200.0f, "Bottom inspector is compact (<= 200 px)");
  const auto body = Layout::inspectorBodyRect();
  for (int i = 0; i < 7; ++i)
  {
    const auto k = Layout::inspectorKnobRect(i, 7);
    check(k.x >= body.x && k.right() <= body.right() && k.y >= body.y && k.bottom() <= body.bottom(),
          "Inspector knob fits within compact inspector body");
    if (i < 6)
      check(!overlaps(k, Layout::inspectorKnobRect(i + 1, 7)), "Adjacent inspector knobs do not overlap");
  }
}
} // namespace

int main()
{
  test_knob_logic();
  test_layout_no_overlap();

  if (g_failures > 0)
  {
    std::fprintf(stderr, "%d UI logic test(s) failed\n", g_failures);
    return 1;
  }
  std::printf("nam_evo_ui_tests: ALL PASSED\n");
  return 0;
}
