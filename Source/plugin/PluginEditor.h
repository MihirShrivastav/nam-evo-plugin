#pragma once

#include <memory>
#include <set>

#include <juce_audio_processors/juce_audio_processors.h>

#include "ui/Layout.h"
#include "ui/Painter.h"

namespace namevo::plugin
{
class NamEvoAudioProcessor;

class NamEvoAudioProcessorEditor final : public juce::AudioProcessorEditor,
                                         public juce::FileDragAndDropTarget,
                                         private juce::Timer
{
public:
  explicit NamEvoAudioProcessorEditor(NamEvoAudioProcessor& processor);
  ~NamEvoAudioProcessorEditor() override;

  void paint(juce::Graphics& g) override;
  void resized() override;

  void mouseMove(const juce::MouseEvent& e) override;
  void mouseDown(const juce::MouseEvent& e) override;
  void mouseDrag(const juce::MouseEvent& e) override;
  void mouseUp(const juce::MouseEvent& e) override;
  void mouseDoubleClick(const juce::MouseEvent& e) override;
  void mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override;
  bool keyPressed(const juce::KeyPress& key) override;

  // Drag-and-drop .nam or .wav directly onto any slot card.
  bool isInterestedInFileDrag(const juce::StringArray& files) override;
  void fileDragMove(const juce::StringArray& files, int x, int y) override;
  void fileDragExit(const juce::StringArray& files) override;
  void filesDropped(const juce::StringArray& files, int x, int y) override;

  // Test/snapshot helpers.
  void set_snapshot_view(ui::InspectorTarget target, int path, int slot, ui::OverlayKind overlay,
                         const juce::String& preset_title = {});
  void refresh_state();
  [[nodiscard]] bool snapshot_t3k_loaded() const noexcept { return !state_.t3k_loading && !state_.t3k_tones.empty(); }
  [[nodiscard]] int snapshot_t3k_thumb_count() const noexcept { return static_cast<int>(state_.t3k_thumbs.size()); }
  [[nodiscard]] juce::String snapshot_t3k_status() const { return state_.t3k_status; }
  void set_snapshot_preset_name(const juce::String& name) { state_.preset_name = name; }

  // Optional Standalone host callback for the Top Bar Audio Settings gear icon.
  void set_standalone_settings_callback(std::function<void()> cb)
  {
    on_open_audio_settings_ = std::move(cb);
    state_.is_standalone = (on_open_audio_settings_ != nullptr);
    if (state_.is_standalone)
      setResizable(false, false); // Standalone OS window handles resizing natively (no double corner grip).
    repaint();
  }

private:
  enum class DragMode { None, Knob, Block, SplitHandle, MergeHandle };

  void timerCallback() override;
  juce::Point<float> to_design(juce::Point<float> px) const noexcept;
  void rebuild_inspector_controls();
  void rebuild_preset_browser();
  void show_preset_toast(const juce::String& msg);
  void open_preset_save_as();
  void confirm_preset_inline();
  void step_preset(int delta);
  void open_preset_import_picker();
  void open_t3k_browser();
  void trigger_t3k_search(int page = 1);
  void open_t3k_tone(const T3kToneCard& card);
  void open_t3k_tone_info(const T3kToneCard& card);
  void toggle_t3k_favorite(int tone_id, bool want_fav);
  void load_t3k_model(const T3kModelItem& model);
  void open_t3k_audio_file_picker();
  void toggle_t3k_clip_recording();
  void run_t3k_audio_match(std::vector<float> mono_samples, double sample_rate, const juce::String& label);
  void trigger_t3k_similar_model(int model_id, const juce::String& title);
  void apply_t3k_similar_page(int page);
  void handle_pill_click(const juce::String& id);
  void open_slot_context_menu(int row, int col, float px, float py);
  void open_knob_context_menu(const ui::KnobView& knob, float px, float py);
  void handle_context_menu_action(const juce::String& id);
  void start_midi_learn(const MidiLearnRequest& req);
  [[nodiscard]] juce::String block_label_for(int row, int col) const;
  void begin_knob_edit(const ui::KnobView& knob);
  void commit_knob_edit();
  void cancel_knob_edit();
  void open_folder_picker();
  void open_single_file_picker();
  void step_slot_asset(int path, int slot, int delta);

  NamEvoAudioProcessor& processor_;
  ui::Fonts fonts_;
  ui::EditorViewState state_;

  // Active mouse drag state (knob, block card, or S/M junction handle).
  DragMode drag_mode_ = DragMode::None;
  int dragging_split_idx_ = 0;
  int selected_split_idx_ = 0;
  int selected_stereo_lane_ = -1;
  int dragging_stereo_lane_ = -1;
  juce::String dragging_param_;
  float drag_start_x_ = 0.0f;
  float drag_start_y_ = 0.0f;
  float drag_start_norm_ = 0.0f;
  int pending_drag_row_ = -1;
  int pending_drag_col_ = -1;

  // Inline knob value editor state.
  juce::String editing_knob_param_;
  juce::String editing_knob_text_;
  bool editing_knob_select_all_ = false;
  bool editing_knob_is_pct_ = false;
  bool editing_knob_is_pan_ = false;
  ui::KnobView ctx_knob_target_{};

  // Active template index for < / > stepping in top bar, and interface calibration preset index.
  int template_idx_ = 0;
  int iface_preset_idx_ = 0;
  juce::uint32 t3k_caret_reset_ms_ = 0;
  uint64_t t3k_search_gen_ = 0;
  bool t3k_last_ir_only_ = false;
  bool t3k_was_recording_ = false;
  std::vector<T3kToneCard> t3k_similar_all_;

  // Smoothed / peak-hold numeric dB meter readout state (keeps bars fast at 60 Hz, numbers readable at ~6 Hz).
  float hold_top_db_ = -120.0f;
  float hold_peak_l_db_ = -120.0f;
  float hold_peak_r_db_ = -120.0f;
  float smooth_rms_db_ = -120.0f;
  int hold_top_frames_ = 0;
  int hold_l_frames_ = 0;
  int hold_r_frames_ = 0;
  int meter_text_tick_ = 0;

  std::set<juce::String> expanded_library_dirs_;
  std::function<void()> on_open_audio_settings_;

  std::unique_ptr<juce::FileChooser> folder_chooser_;

  JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(NamEvoAudioProcessorEditor)
};
} // namespace namevo::plugin
