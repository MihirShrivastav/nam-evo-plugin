#include <algorithm>
#include <cmath>
#include <cstdio>

#include <juce_audio_devices/juce_audio_devices.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include "NamEvoAssets.h"
#include "plugin/PluginEditor.h"
#include "plugin/PluginProcessor.h"

#if JUCE_WINDOWS
  #ifndef NOMINMAX
    #define NOMINMAX
  #endif
  #include <windows.h>
  #include <dwmapi.h>
#endif

namespace namevo::plugin
{
namespace
{
void apply_windows_dark_titlebar(juce::Component* comp)
{
#if JUCE_WINDOWS
  if (!comp)
    return;
  if (auto* peer = comp->getPeer())
  {
    if (auto* hwnd = static_cast<HWND>(peer->getNativeHandle()))
    {
      BOOL dark = TRUE;
      constexpr DWORD kDwmwaDarkMode = 20;
      constexpr DWORD kDwmwaDarkModeOld = 19;
      if (FAILED(DwmSetWindowAttribute(hwnd, kDwmwaDarkMode, &dark, sizeof(dark))))
        DwmSetWindowAttribute(hwnd, kDwmwaDarkModeOld, &dark, sizeof(dark));

      constexpr DWORD kDwmwaCaptionColor = 35;
      COLORREF caption = RGB(0x0A, 0x0A, 0x0A);
      DwmSetWindowAttribute(hwnd, kDwmwaCaptionColor, &caption, sizeof(caption));
    }
  }
#else
  (void)comp;
#endif
}

class DarkSettingsLookAndFeel final : public juce::LookAndFeel_V4
{
public:
  DarkSettingsLookAndFeel()
  {
    tf_reg_ = juce::Typeface::createSystemTypefaceFor(NamEvoAssets::ChakraPetchRegular_ttf, NamEvoAssets::ChakraPetchRegular_ttfSize);
    tf_med_ = juce::Typeface::createSystemTypefaceFor(NamEvoAssets::ChakraPetchMedium_ttf, NamEvoAssets::ChakraPetchMedium_ttfSize);
    tf_semi_ = juce::Typeface::createSystemTypefaceFor(NamEvoAssets::ChakraPetchSemiBold_ttf, NamEvoAssets::ChakraPetchSemiBold_ttfSize);
    if (tf_reg_)
      setDefaultSansSerifTypeface(tf_reg_);

    setColour(juce::ResizableWindow::backgroundColourId, juce::Colour(0xFF0E0E0E));
    setColour(juce::Label::textColourId, juce::Colour(0xFF9E9E9E));
    setColour(juce::ComboBox::backgroundColourId, juce::Colour(0xFF171717));
    setColour(juce::ComboBox::outlineColourId, juce::Colour(0xFF282828));
    setColour(juce::ComboBox::textColourId, juce::Colour(0xFFEDEDED));
    setColour(juce::ComboBox::arrowColourId, juce::Colour(0xFF8C8C8C));
    setColour(juce::PopupMenu::backgroundColourId, juce::Colour(0xFF141414));
    setColour(juce::PopupMenu::textColourId, juce::Colour(0xFFE6E6E6));
    setColour(juce::PopupMenu::highlightedBackgroundColourId, juce::Colour(0xFF242424));
    setColour(juce::PopupMenu::highlightedTextColourId, juce::Colour(0xFFFFFFFF));
    setColour(juce::TextButton::buttonColourId, juce::Colour(0xFF181818));
    setColour(juce::TextButton::buttonOnColourId, juce::Colour(0xFF2A2A2A));
    setColour(juce::TextButton::textColourOffId, juce::Colour(0xFFEAEAEA));
    setColour(juce::TextButton::textColourOnId, juce::Colour(0xFFFFFFFF));
    setColour(juce::ToggleButton::textColourId, juce::Colour(0xFFE2E2E2));
  }

  juce::Font make_font(float h, bool semi = false) const
  {
    auto tf = semi ? tf_semi_ : tf_med_;
    return tf ? juce::Font(juce::FontOptions(tf).withHeight(h)) : juce::Font(juce::FontOptions(h));
  }

  juce::Font getLabelFont(juce::Label&) override { return make_font(13.0f, false); }
  juce::Font getComboBoxFont(juce::ComboBox&) override { return make_font(13.5f, false); }
  juce::Font getPopupMenuFont() override { return make_font(13.5f, false); }
  juce::Font getTextButtonFont(juce::TextButton&, int) override { return make_font(13.0f, true); }

  void drawButtonBackground(juce::Graphics& g, juce::Button& button,
                            const juce::Colour&, bool isHighlighted, bool isDown) override
  {
    auto r = button.getLocalBounds().toFloat().reduced(0.5f);
    const auto bg = isDown ? juce::Colour(0xFF262626)
                           : (isHighlighted ? juce::Colour(0xFF202020) : juce::Colour(0xFF171717));
    g.setColour(bg);
    g.fillRoundedRectangle(r, 7.0f);
    g.setColour(juce::Colour(isHighlighted ? 0xFF3E3E3E : 0xFF282828));
    g.drawRoundedRectangle(r, 7.0f, 1.0f);
  }

  void drawComboBox(juce::Graphics& g, int width, int height, bool,
                    int, int, int, int, juce::ComboBox& box) override
  {
    auto r = juce::Rectangle<float>(0.0f, 0.0f, static_cast<float>(width), static_cast<float>(height)).reduced(0.5f);
    g.setColour(juce::Colour(0xFF171717));
    g.fillRoundedRectangle(r, 7.0f);
    g.setColour(juce::Colour(box.isMouseOver() ? 0xFF3E3E3E : 0xFF282828));
    g.drawRoundedRectangle(r, 7.0f, 1.0f);

    const float cx = static_cast<float>(width) - 16.0f;
    const float cy = static_cast<float>(height) * 0.5f;
    juce::Path arrow;
    arrow.startNewSubPath(cx - 4.0f, cy - 2.0f);
    arrow.lineTo(cx, cy + 2.5f);
    arrow.lineTo(cx + 4.0f, cy - 2.0f);
    g.setColour(juce::Colour(0xFF8C8C8C));
    g.strokePath(arrow, juce::PathStrokeType(1.5f, juce::PathStrokeType::mitered, juce::PathStrokeType::rounded));
  }

  // Sleek rounded-square radio indicator for active Input / Output channels.
  void drawToggleButton(juce::Graphics& g, juce::ToggleButton& btn,
                        bool shouldDrawButtonAsHighlighted, bool) override
  {
    const auto bounds = btn.getLocalBounds().toFloat();
    const float box_sz = 18.0f;
    const juce::Rectangle<float> box(bounds.getX() + 2.0f, bounds.getCentreY() - box_sz * 0.5f, box_sz, box_sz);
    const bool on = btn.getToggleState();

    g.setColour(juce::Colour(shouldDrawButtonAsHighlighted ? 0xFF222222 : 0xFF171717));
    g.fillRoundedRectangle(box, 5.0f);
    g.setColour(juce::Colour(on ? 0xFF9E9E9E : (shouldDrawButtonAsHighlighted ? 0xFF4A4A4A : 0xFF2E2E2E)));
    g.drawRoundedRectangle(box, 5.0f, 1.0f);

    if (on)
    {
      g.setColour(juce::Colour(0xFFE6E6E6));
      g.fillRoundedRectangle(box.reduced(4.5f), 2.5f);
    }

    g.setColour(juce::Colour(on ? 0xFFEDEDED : 0xFF8C8C8C));
    g.setFont(make_font(13.0f, on));
    g.drawFittedText(btn.getButtonText(),
                     bounds.withTrimmedLeft(box_sz + 8.0f).toNearestInt(),
                     juce::Justification::centredLeft, 1);
  }

  void drawPopupMenuBackground(juce::Graphics& g, int width, int height) override
  {
    g.fillAll(juce::Colour(0xFF141414));
    g.setColour(juce::Colour(0xFF2E2E2E));
    g.drawRect(0, 0, width, height, 1);
  }

  void drawPopupMenuItem(juce::Graphics& g, const juce::Rectangle<int>& area,
                         bool isSeparator, bool isActive, bool isHighlighted,
                         bool isTicked, bool,
                         const juce::String& text, const juce::String&,
                         const juce::Drawable*, const juce::Colour*) override
  {
    if (isSeparator)
    {
      g.setColour(juce::Colour(0xFF262626));
      g.fillRect(area.reduced(8, 0).withHeight(1).withCentre(area.getCentre()));
      return;
    }

    const auto r = area.toFloat().reduced(4.0f, 1.0f);
    if (isHighlighted && isActive)
    {
      g.setColour(juce::Colour(0xFF242424));
      g.fillRoundedRectangle(r, 5.0f);
    }

    if (isTicked)
    {
      g.setColour(juce::Colour(0xFFE6E6E6));
      g.fillEllipse(r.getX() + 9.0f, r.getCentreY() - 2.5f, 5.0f, 5.0f);
    }

    g.setColour(isActive ? juce::Colour(isHighlighted ? 0xFFFFFFFF : 0xFFE4E4E4) : juce::Colour(0xFF666666));
    g.setFont(getPopupMenuFont());
    g.drawFittedText(text, r.withTrimmedLeft(22.0f).withTrimmedRight(10.0f).toNearestInt(),
                     juce::Justification::centredLeft, 1);
  }

  int getPopupMenuBorderSize() override { return 3; }

private:
  juce::Typeface::Ptr tf_reg_;
  juce::Typeface::Ptr tf_med_;
  juce::Typeface::Ptr tf_semi_;
};

// Smooth Ableton-style Buffer Size control:
// - Click < / > or scroll to step
// - Drag up/down or left/right to scrub smoothly (commits on mouseUp — zero stutter)
// - Single-click center text to type a number directly (snaps to nearest supported buffer size on Enter)
class DragStepperControl final : public juce::Component
{
public:
  explicit DragStepperControl(DarkSettingsLookAndFeel& lnf) : lnf_(lnf)
  {
    setWantsKeyboardFocus(true);
  }

  void set_items(std::vector<juce::String> labels, std::vector<int> values, int selected_index)
  {
    labels_ = std::move(labels);
    values_ = std::move(values);
    index_ = labels_.empty() ? -1 : std::clamp(selected_index, 0, static_cast<int>(labels_.size()) - 1);
    committed_index_ = index_;
    editing_ = false;
    edit_text_.clear();
    repaint();
  }

  std::function<void(int)> on_commit;

  void paint(juce::Graphics& g) override
  {
    const auto r = getLocalBounds().toFloat().reduced(0.5f);
    g.setColour(juce::Colour((dragging_ || editing_) ? 0xFF202020 : 0xFF171717));
    g.fillRoundedRectangle(r, 7.0f);
    g.setColour(juce::Colour((dragging_ || editing_) ? 0xFF555555 : (hovered_ ? 0xFF3E3E3E : 0xFF282828)));
    g.drawRoundedRectangle(r, 7.0f, 1.0f);

    const float bw = 28.0f;
    auto draw_chev = [&](float cx, float cy, bool right, bool active)
    {
      juce::Path p;
      const float d = right ? 1.0f : -1.0f;
      p.startNewSubPath(cx - d * 2.5f, cy - 4.0f);
      p.lineTo(cx + d * 2.5f, cy);
      p.lineTo(cx - d * 2.5f, cy + 4.0f);
      g.setColour(juce::Colour(active ? 0xFFCCCCCC : 0xFF444444));
      g.strokePath(p, juce::PathStrokeType(1.45f, juce::PathStrokeType::mitered, juce::PathStrokeType::rounded));
    };
    const bool can_dec = index_ > 0;
    const bool can_inc = index_ >= 0 && index_ + 1 < static_cast<int>(labels_.size());
    draw_chev(r.getX() + bw * 0.5f, r.getCentreY(), false, can_dec);
    draw_chev(r.getRight() - bw * 0.5f, r.getCentreY(), true, can_inc);

    const juce::String txt = editing_
                                 ? (edit_text_ + "|")
                                 : ((index_ >= 0 && index_ < static_cast<int>(labels_.size()))
                                        ? labels_[static_cast<std::size_t>(index_)]
                                        : "--");
    g.setColour(juce::Colour((dragging_ || editing_) ? 0xFFFFFFFF : 0xFFEDEDED));
    g.setFont(lnf_.make_font(13.5f, true));
    g.drawFittedText(txt, getLocalBounds().reduced(static_cast<int>(bw) + 4, 0), juce::Justification::centred, 1);
  }

  void mouseEnter(const juce::MouseEvent&) override { hovered_ = true; repaint(); }
  void mouseExit(const juce::MouseEvent&) override { hovered_ = false; repaint(); }

  void mouseDown(const juce::MouseEvent& e) override
  {
    if (labels_.empty())
      return;
    const float bw = 28.0f;
    if (e.position.x < bw)
    {
      editing_ = false;
      step_and_commit(-1);
      return;
    }
    if (e.position.x > static_cast<float>(getWidth()) - bw)
    {
      editing_ = false;
      step_and_commit(+1);
      return;
    }
    dragging_ = false;
    pressed_center_ = true;
    drag_start_x_ = e.position.x;
    drag_start_y_ = e.position.y;
    drag_start_idx_ = index_;
    grabKeyboardFocus();
    repaint();
  }

  void mouseDrag(const juce::MouseEvent& e) override
  {
    if (!pressed_center_ || labels_.empty())
      return;
    const float dx = e.position.x - drag_start_x_;
    const float dy = drag_start_y_ - e.position.y;
    if (!dragging_ && std::hypot(dx, dy) > 4.0f)
    {
      dragging_ = true;
      editing_ = false;
    }
    if (!dragging_)
      return;

    const float combined = (std::abs(dx) > std::abs(dy)) ? dx : dy;
    const int delta = static_cast<int>(std::floor(combined / 10.0f));
    const int next = std::clamp(drag_start_idx_ + delta, 0, static_cast<int>(labels_.size()) - 1);
    if (next != index_)
    {
      index_ = next;
      repaint();
    }
  }

  void mouseUp(const juce::MouseEvent&) override
  {
    if (dragging_)
    {
      dragging_ = false;
      pressed_center_ = false;
      repaint();
      if (index_ != committed_index_ && index_ >= 0)
      {
        committed_index_ = index_;
        if (on_commit)
          on_commit(index_);
      }
      return;
    }
    if (pressed_center_)
    {
      pressed_center_ = false;
      editing_ = true;
      edit_text_ = (index_ >= 0 && index_ < static_cast<int>(values_.size()))
                       ? juce::String(values_[static_cast<std::size_t>(index_)])
                       : "";
      grabKeyboardFocus();
      repaint();
    }
  }

  void focusLost(FocusChangeType) override
  {
    if (editing_)
      commit_typed_text();
  }

  bool keyPressed(const juce::KeyPress& key) override
  {
    if (!editing_)
      return false;
    if (key == juce::KeyPress::escapeKey)
    {
      editing_ = false;
      edit_text_.clear();
      repaint();
      return true;
    }
    if (key == juce::KeyPress::returnKey)
    {
      commit_typed_text();
      return true;
    }
    if (key == juce::KeyPress::backspaceKey)
    {
      edit_text_ = edit_text_.dropLastCharacters(1);
      repaint();
      return true;
    }
    const auto ch = key.getTextCharacter();
    if (ch >= '0' && ch <= '9' && edit_text_.length() < 6)
    {
      edit_text_ += juce::String::charToString(ch);
      repaint();
      return true;
    }
    return false;
  }

  void mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails& w) override
  {
    editing_ = false;
    if (w.deltaY > 0.0f) step_and_commit(+1);
    else if (w.deltaY < 0.0f) step_and_commit(-1);
  }

private:
  void commit_typed_text()
  {
    editing_ = false;
    if (edit_text_.isNotEmpty() && !values_.empty())
    {
      const int target = edit_text_.getIntValue();
      int best_idx = 0;
      int best_diff = std::abs(values_[0] - target);
      for (int i = 1; i < static_cast<int>(values_.size()); ++i)
      {
        const int d = std::abs(values_[static_cast<std::size_t>(i)] - target);
        if (d < best_diff)
        {
          best_diff = d;
          best_idx = i;
        }
      }
      index_ = best_idx;
      if (index_ != committed_index_)
      {
        committed_index_ = index_;
        if (on_commit)
          on_commit(index_);
      }
    }
    edit_text_.clear();
    repaint();
  }

  void step_and_commit(int d)
  {
    if (labels_.empty())
      return;
    const int next = std::clamp(index_ + d, 0, static_cast<int>(labels_.size()) - 1);
    if (next != index_)
    {
      index_ = next;
      committed_index_ = next;
      repaint();
      if (on_commit)
        on_commit(index_);
    }
  }

  DarkSettingsLookAndFeel& lnf_;
  std::vector<juce::String> labels_;
  std::vector<int> values_;
  int index_ = -1;
  int committed_index_ = -1;
  bool hovered_ = false;
  bool pressed_center_ = false;
  bool dragging_ = false;
  bool editing_ = false;
  juce::String edit_text_;
  float drag_start_x_ = 0.0f;
  float drag_start_y_ = 0.0f;
  int drag_start_idx_ = 0;
};

class AudioSettingsContent final : public juce::Component,
                                   private juce::ChangeListener
{
public:
  AudioSettingsContent(juce::AudioDeviceManager& dm, DarkSettingsLookAndFeel& lnf)
      : dm_(dm), lnf_(lnf), buf_stepper_(lnf)
  {
    setLookAndFeel(&lnf_);

    auto setup_lbl = [&](juce::Label& l, const juce::String& text)
    {
      l.setText(text, juce::dontSendNotification);
      l.setJustificationType(juce::Justification::centredRight);
      addAndMakeVisible(l);
    };
    setup_lbl(lbl_driver_, "Driver");
    setup_lbl(lbl_out_,    "Output");
    setup_lbl(lbl_in_,     "Input");
    setup_lbl(lbl_sr_,     "Sample Rate");
    setup_lbl(lbl_buf_,    "Buffer Size");
    setup_lbl(lbl_outch_,  "Output Ch");
    setup_lbl(lbl_inch_,   "Input Ch");

    addAndMakeVisible(cb_driver_);
    addAndMakeVisible(cb_out_);
    addAndMakeVisible(cb_in_);
    addAndMakeVisible(cb_sr_);
    addAndMakeVisible(buf_stepper_);

    btn_test_.setButtonText("Test");
    btn_test_.onClick = [this] { dm_.playTestSound(); };
    addAndMakeVisible(btn_test_);

    btn_asio_cp_.setButtonText("Control Panel");
    btn_asio_cp_.onClick = [this]
    {
      if (auto* dev = dm_.getCurrentAudioDevice())
        dev->showControlPanel();
    };
    addAndMakeVisible(btn_asio_cp_);

    cb_driver_.onChange = [this]
    {
      if (rebuilding_) return;
      const auto tname = cb_driver_.getText();
      if (tname.isNotEmpty() && dm_.getCurrentAudioDeviceType() != tname)
        dm_.setCurrentAudioDeviceType(tname, true);
    };
    cb_out_.onChange = [this] { apply_device_selection(); };
    cb_in_.onChange  = [this] { apply_device_selection(); };
    cb_sr_.onChange  = [this]
    {
      if (rebuilding_) return;
      const int idx = cb_sr_.getSelectedItemIndex();
      if (idx >= 0 && idx < static_cast<int>(avail_rates_.size()))
      {
        auto setup = dm_.getAudioDeviceSetup();
        setup.sampleRate = avail_rates_[static_cast<std::size_t>(idx)];
        dm_.setAudioDeviceSetup(setup, true);
      }
    };
    buf_stepper_.on_commit = [this](int idx)
    {
      if (idx >= 0 && idx < static_cast<int>(avail_bufs_.size()))
      {
        auto setup = dm_.getAudioDeviceSetup();
        setup.bufferSize = avail_bufs_[static_cast<std::size_t>(idx)];
        dm_.setAudioDeviceSetup(setup, true);
      }
    };

    dm_.addChangeListener(this);
    setup_lbl(lbl_midi_, "MIDI Input");
    addAndMakeVisible(cb_midi_);
    cb_midi_.onChange = [this]
    {
      if (rebuilding_) return;
      const int id = cb_midi_.getSelectedId();
      const auto devs = juce::MidiInput::getAvailableDevices();
      if (id == 1) // None
      {
        for (const auto& d : devs)
          dm_.setMidiInputDeviceEnabled(d.identifier, false);
      }
      else if (id == 2) // All MIDI Inputs
      {
        for (const auto& d : devs)
          dm_.setMidiInputDeviceEnabled(d.identifier, true);
      }
      else if (id >= 3 && (id - 3) < devs.size())
      {
        const auto target_id = devs[id - 3].identifier;
        for (const auto& d : devs)
          dm_.setMidiInputDeviceEnabled(d.identifier, d.identifier == target_id);
      }
    };
    rebuild_from_manager();
    setSize(510, 426);
  }

  ~AudioSettingsContent() override
  {
    dm_.removeChangeListener(this);
    setLookAndFeel(nullptr);
  }

  void paint(juce::Graphics& g) override
  {
    g.fillAll(juce::Colour(0xFF0E0E0E));

    g.setColour(juce::Colour(0xFF666666));
    g.setFont(lnf_.make_font(11.5f, false));
    g.drawText("Tip: Drag or click to type on Buffer Size (Enter to apply).",
               getLocalBounds().removeFromBottom(28).reduced(20, 0), juce::Justification::centred);
  }

  void resized() override
  {
    const int pad_x = 20;
    const int lbl_w = 92;
    const int gap = 12;
    const int ctrl_x = pad_x + lbl_w + gap;
    const int ctrl_w = getWidth() - ctrl_x - pad_x;
    const int row_h = 30;
    const int row_step = 42;
    int y = 20;

    lbl_driver_.setBounds(pad_x, y, lbl_w, row_h);
    cb_driver_.setBounds(ctrl_x, y, ctrl_w, row_h);
    y += row_step;

    lbl_out_.setBounds(pad_x, y, lbl_w, row_h);
    const int test_w = 64;
    cb_out_.setBounds(ctrl_x, y, ctrl_w - test_w - 8, row_h);
    btn_test_.setBounds(ctrl_x + ctrl_w - test_w, y, test_w, row_h);
    y += row_step;

    lbl_in_.setBounds(pad_x, y, lbl_w, row_h);
    if (btn_asio_cp_.isVisible())
    {
      const int cp_w = 108;
      cb_in_.setBounds(ctrl_x, y, ctrl_w - cp_w - 8, row_h);
      btn_asio_cp_.setBounds(ctrl_x + ctrl_w - cp_w, y, cp_w, row_h);
    }
    else
    {
      cb_in_.setBounds(ctrl_x, y, ctrl_w, row_h);
    }
    y += row_step;

    lbl_sr_.setBounds(pad_x, y, lbl_w, row_h);
    cb_sr_.setBounds(ctrl_x, y, ctrl_w, row_h);
    y += row_step;

    lbl_buf_.setBounds(pad_x, y, lbl_w, row_h);
    buf_stepper_.setBounds(ctrl_x, y, ctrl_w, row_h);
    y += row_step + 4;

    lbl_outch_.setBounds(pad_x, y, lbl_w, row_h);
    layout_radios(out_ch_btns_, ctrl_x, y, ctrl_w, row_h);
    y += row_step - 4;

    lbl_inch_.setBounds(pad_x, y, lbl_w, row_h);
    layout_radios(in_ch_btns_, ctrl_x, y, ctrl_w, row_h);
    y += row_step;

    lbl_midi_.setBounds(pad_x, y, lbl_w, row_h);
    cb_midi_.setBounds(ctrl_x, y, ctrl_w, row_h);
  }

private:
  void changeListenerCallback(juce::ChangeBroadcaster*) override
  {
    rebuild_from_manager();
  }

  void layout_radios(std::vector<std::unique_ptr<juce::ToggleButton>>& btns, int x, int y, int w, int h)
  {
    const int n = static_cast<int>(btns.size());
    if (n <= 0)
      return;
    const int visible = std::min(n, 6);
    const int cw = std::min(74, w / visible);
    for (int i = 0; i < n; ++i)
    {
      if (i < visible)
      {
        btns[static_cast<std::size_t>(i)]->setVisible(true);
        btns[static_cast<std::size_t>(i)]->setBounds(x + i * cw, y, cw, h);
      }
      else
      {
        btns[static_cast<std::size_t>(i)]->setVisible(false);
      }
    }
  }

  void apply_device_selection()
  {
    if (rebuilding_)
      return;
    auto setup = dm_.getAudioDeviceSetup();
    setup.outputDeviceName = (cb_out_.getSelectedId() > 1) ? cb_out_.getText() : juce::String{};
    setup.inputDeviceName  = (cb_in_.getSelectedId() > 1)  ? cb_in_.getText()  : juce::String{};
    setup.useDefaultInputChannels = true;
    setup.useDefaultOutputChannels = true;
    dm_.setAudioDeviceSetup(setup, true);
  }

  void rebuild_from_manager()
  {
    rebuilding_ = true;

    // 1. Driver dropdown
    cb_driver_.clear(juce::dontSendNotification);
    const auto cur_type_name = dm_.getCurrentAudioDeviceType();
    int drv_sel = 1;
    const auto& types = dm_.getAvailableDeviceTypes();
    for (int i = 0; i < types.size(); ++i)
    {
      const auto tname = types[i]->getTypeName();
      cb_driver_.addItem(tname, i + 1);
      if (tname == cur_type_name)
        drv_sel = i + 1;
    }
    if (types.size() > 0)
      cb_driver_.setSelectedId(drv_sel, juce::dontSendNotification);

    // 2. Output & Input device combos
    cb_out_.clear(juce::dontSendNotification);
    cb_in_.clear(juce::dontSendNotification);
    cb_out_.addItem("None", 1);
    cb_in_.addItem("None", 1);

    const auto setup = dm_.getAudioDeviceSetup();
    if (auto* dt = dm_.getCurrentDeviceTypeObject())
    {
      dt->scanForDevices();
      const auto outs = dt->getDeviceNames(false);
      int out_sel = 1;
      for (int i = 0; i < outs.size(); ++i)
      {
        cb_out_.addItem(outs[i], i + 2);
        if (outs[i] == setup.outputDeviceName)
          out_sel = i + 2;
      }
      cb_out_.setSelectedId(out_sel, juce::dontSendNotification);

      const auto ins = dt->getDeviceNames(true);
      int in_sel = 1;
      for (int i = 0; i < ins.size(); ++i)
      {
        cb_in_.addItem(ins[i], i + 2);
        if (ins[i] == setup.inputDeviceName)
          in_sel = i + 2;
      }
      cb_in_.setSelectedId(in_sel, juce::dontSendNotification);
    }

    // 3. Sample Rate dropdown + Buffer Size smooth drag stepper
    cb_sr_.clear(juce::dontSendNotification);
    avail_rates_.clear();
    avail_bufs_.clear();
    out_ch_btns_.clear();
    in_ch_btns_.clear();

    auto* dev = dm_.getCurrentAudioDevice();
    btn_asio_cp_.setVisible(dev != nullptr && dev->hasControlPanel());

    if (dev)
    {
      const double cur_sr = dev->getCurrentSampleRate();
      const auto rates = dev->getAvailableSampleRates();
      int sr_sel = 1;
      for (int i = 0; i < rates.size(); ++i)
      {
        avail_rates_.push_back(rates[i]);
        cb_sr_.addItem(juce::String(static_cast<int>(std::llround(rates[i]))) + " Hz", i + 1);
        if (std::abs(rates[i] - cur_sr) < 1.0)
          sr_sel = i + 1;
      }
      if (!avail_rates_.empty())
        cb_sr_.setSelectedId(sr_sel, juce::dontSendNotification);

      const int cur_bs = dev->getCurrentBufferSizeSamples();
      const auto bufs = dev->getAvailableBufferSizes();
      std::vector<juce::String> bs_labels;
      int bs_idx = 0;
      for (int i = 0; i < bufs.size(); ++i)
      {
        avail_bufs_.push_back(bufs[i]);
        char btxt[48];
        const double ms = cur_sr > 0.0 ? (1000.0 * static_cast<double>(bufs[i]) / cur_sr) : 0.0;
        std::snprintf(btxt, sizeof(btxt), "%d samples  (%.1f ms)", bufs[i], ms);
        bs_labels.push_back(btxt);
        if (bufs[i] == cur_bs)
          bs_idx = i;
      }
      buf_stepper_.set_items(std::move(bs_labels), avail_bufs_, bs_idx);

      // Output channel rounded-square radio buttons
      const auto out_names = dev->getOutputChannelNames();
      const auto active_out = dev->getActiveOutputChannels();
      for (int i = 0; i < out_names.size() && i < 6; ++i)
      {
        auto b = std::make_unique<juce::ToggleButton>("Ch " + juce::String(i + 1));
        b->setToggleState(active_out[i], juce::dontSendNotification);
        b->onClick = [this, i]
        {
          auto s = dm_.getAudioDeviceSetup();
          s.useDefaultOutputChannels = false;
          s.outputChannels.setBit(i, !s.outputChannels[i]);
          dm_.setAudioDeviceSetup(s, true);
        };
        addAndMakeVisible(*b);
        out_ch_btns_.push_back(std::move(b));
      }

      // Input channel rounded-square radio buttons
      const auto in_names = dev->getInputChannelNames();
      const auto active_in = dev->getActiveInputChannels();
      for (int i = 0; i < in_names.size() && i < 6; ++i)
      {
        auto b = std::make_unique<juce::ToggleButton>("Ch " + juce::String(i + 1));
        b->setToggleState(active_in[i], juce::dontSendNotification);
        b->onClick = [this, i]
        {
          auto s = dm_.getAudioDeviceSetup();
          s.useDefaultInputChannels = false;
          s.inputChannels.setBit(i, !s.inputChannels[i]);
          dm_.setAudioDeviceSetup(s, true);
        };
        addAndMakeVisible(*b);
        in_ch_btns_.push_back(std::move(b));
      }
    }
    else
    {
      buf_stepper_.set_items({}, {}, -1);
    }

    // 4. MIDI Input dropdown (None / All MIDI Inputs / individual devices)
    cb_midi_.clear(juce::dontSendNotification);
    cb_midi_.addItem("None", 1);
    cb_midi_.addItem("All MIDI Inputs", 2);
    const auto midi_devs = juce::MidiInput::getAvailableDevices();
    int enabled_count = 0;
    int last_enabled_idx = -1;
    for (int i = 0; i < midi_devs.size(); ++i)
    {
      cb_midi_.addItem(midi_devs[i].name, i + 3);
      if (dm_.isMidiInputDeviceEnabled(midi_devs[i].identifier))
      {
        ++enabled_count;
        last_enabled_idx = i;
      }
    }
    if (enabled_count == 0)
      cb_midi_.setSelectedId(1, juce::dontSendNotification);
    else if (enabled_count > 1 && enabled_count == midi_devs.size())
      cb_midi_.setSelectedId(2, juce::dontSendNotification);
    else if (last_enabled_idx >= 0)
      cb_midi_.setSelectedId(last_enabled_idx + 3, juce::dontSendNotification);
    else
      cb_midi_.setSelectedId(2, juce::dontSendNotification);

    rebuilding_ = false;
    resized();
    repaint();
  }

  juce::AudioDeviceManager& dm_;
  DarkSettingsLookAndFeel& lnf_;
  bool rebuilding_ = false;

  juce::Label lbl_driver_, lbl_out_, lbl_in_, lbl_sr_, lbl_buf_, lbl_outch_, lbl_inch_, lbl_midi_;
  juce::ComboBox cb_driver_, cb_out_, cb_in_, cb_sr_, cb_midi_;
  juce::TextButton btn_test_, btn_asio_cp_;
  DragStepperControl buf_stepper_;
  std::vector<double> avail_rates_;
  std::vector<int> avail_bufs_;
  std::vector<std::unique_ptr<juce::ToggleButton>> out_ch_btns_, in_ch_btns_;
};

class NamEvoStandaloneWindow final : public juce::DocumentWindow
{
public:
  explicit NamEvoStandaloneWindow(juce::PropertiesFile* settings)
      : DocumentWindow("NAM Evo", juce::Colour(0xFF0A0A0A),
                       DocumentWindow::minimiseButton | DocumentWindow::closeButton),
        settings_(settings)
  {
    setUsingNativeTitleBar(true);

    processor_ = std::make_unique<NamEvoAudioProcessor>();

    if (settings_)
    {
      const auto state_str = settings_->getValue("filterState");
      if (state_str.isNotEmpty())
      {
        juce::MemoryBlock mb;
        if (mb.fromBase64Encoding(state_str))
          processor_->setStateInformation(mb.getData(), static_cast<int>(mb.getSize()));
      }
    }

    juce::String saved_audio_xml;
    if (settings_)
    {
      if (auto saved_audio = settings_->getXmlValue("audioSetup"))
        saved_audio_xml = saved_audio->toString();
    }

    if (juce::RuntimePermissions::isRequired(juce::RuntimePermissions::recordAudio)
        && !juce::RuntimePermissions::isGranted(juce::RuntimePermissions::recordAudio))
    {
      juce::Component::SafePointer<NamEvoStandaloneWindow> safe_this(this);
      juce::RuntimePermissions::request(
          juce::RuntimePermissions::recordAudio,
          [safe_this, saved_audio_xml](bool granted)
          {
            juce::MessageManager::callAsync([safe_this, saved_audio_xml, granted]
            {
              if (safe_this != nullptr)
                safe_this->init_audio_devices(granted, saved_audio_xml);
            });
          });
    }
    else
    {
      init_audio_devices(true, saved_audio_xml);
    }

    if (auto* raw_ed = processor_->createEditorAndMakeActive())
    {
      if (auto* evo_ed = dynamic_cast<NamEvoAudioProcessorEditor*>(raw_ed))
        evo_ed->set_standalone_settings_callback([this] { open_audio_settings(); });
      setContentOwned(raw_ed, true);
    }

    setResizable(true, false);
    setResizeLimits(840, 480, 2560, 1440);

    if (settings_ && settings_->containsKey("windowX") && settings_->containsKey("windowY"))
    {
      const int wx = settings_->getIntValue("windowX", 120);
      const int wy = settings_->getIntValue("windowY", 80);
      setTopLeftPosition(wx, wy);
    }
    else
    {
      centreWithSize(getWidth(), getHeight());
    }

    setVisible(true);
    apply_windows_dark_titlebar(this);
  }

  ~NamEvoStandaloneWindow() override
  {
    settings_dialog_.deleteAndZero();

    if (settings_)
    {
      settings_->setValue("windowX", getX());
      settings_->setValue("windowY", getY());
      if (auto audio_xml = device_manager_.createStateXml())
        settings_->setValue("audioSetup", audio_xml.get());
      if (processor_)
      {
        juce::MemoryBlock mb;
        processor_->getStateInformation(mb);
        settings_->setValue("filterState", mb.toBase64Encoding());
      }
    }

    device_manager_.removeMidiInputDeviceCallback({}, &player_);
    device_manager_.removeAudioCallback(&player_);
    player_.setProcessor(nullptr);
    clearContentComponent();
    processor_.reset();
  }

  void closeButtonPressed() override
  {
    juce::JUCEApplication::getInstance()->systemRequestedQuit();
  }

  void open_audio_settings()
  {
    if (settings_dialog_ != nullptr)
    {
      settings_dialog_->toFront(true);
      return;
    }

    juce::DialogWindow::LaunchOptions opts;
    opts.dialogTitle = "NAM Evo - Audio Settings";
    opts.dialogBackgroundColour = juce::Colour(0xFF0E0E0E);
    opts.content.setOwned(new AudioSettingsContent(device_manager_, settings_lnf_));
    opts.componentToCentreAround = this;
    opts.escapeKeyTriggersCloseButton = true;
    opts.useNativeTitleBar = true;
    opts.resizable = false;

    if (auto* dlg = opts.launchAsync())
    {
      settings_dialog_ = dlg;
      apply_windows_dark_titlebar(dlg);
    }
  }

private:
  void init_audio_devices(bool enable_input, const juce::String& saved_audio_xml)
  {
    const int num_ins = enable_input ? 2 : 0;
    std::unique_ptr<juce::XmlElement> saved_audio;
    if (saved_audio_xml.isNotEmpty())
      saved_audio = juce::parseXML(saved_audio_xml);

    const auto err = device_manager_.initialise(num_ins, 2, saved_audio.get(), true);
    if (err.isNotEmpty())
      device_manager_.initialiseWithDefaultDevices(num_ins, 2);

    player_.setProcessor(processor_.get());
    device_manager_.addAudioCallback(&player_);
    device_manager_.addMidiInputDeviceCallback({}, &player_);

    // Enable available MIDI inputs by default on first launch (if no saved setup existed).
    if (!saved_audio)
    {
      for (const auto& d : juce::MidiInput::getAvailableDevices())
        device_manager_.setMidiInputDeviceEnabled(d.identifier, true);
    }
  }

  juce::PropertiesFile* settings_ = nullptr;
  juce::AudioDeviceManager device_manager_;
  juce::AudioProcessorPlayer player_;
  std::unique_ptr<NamEvoAudioProcessor> processor_;
  DarkSettingsLookAndFeel settings_lnf_;
  juce::Component::SafePointer<juce::DialogWindow> settings_dialog_;

  JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(NamEvoStandaloneWindow)
};

class NamEvoStandaloneApp final : public juce::JUCEApplication
{
public:
  const juce::String getApplicationName() override { return "NAM Evo"; }
  const juce::String getApplicationVersion() override { return JucePlugin_VersionString; }
  bool moreThanOneInstanceAllowed() override { return true; }

  void initialise(const juce::String&) override
  {
    juce::PropertiesFile::Options opts;
    opts.applicationName = "NAM Evo";
    opts.filenameSuffix = ".settings";
    opts.osxLibrarySubFolder = "Application Support";
    opts.folderName = "NAM Evo";
    app_props_.setStorageParameters(opts);

    main_window_ = std::make_unique<NamEvoStandaloneWindow>(app_props_.getUserSettings());
  }

  void shutdown() override
  {
    main_window_.reset();
    app_props_.saveIfNeeded();
  }

  void systemRequestedQuit() override
  {
    quit();
  }

private:
  juce::ApplicationProperties app_props_;
  std::unique_ptr<NamEvoStandaloneWindow> main_window_;
};
} // namespace
} // namespace namevo::plugin

START_JUCE_APPLICATION(namevo::plugin::NamEvoStandaloneApp)
