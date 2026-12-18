#pragma once

#include <array>
#include <atomic>
#include <memory>
#include <mutex>

#include <juce_audio_processors/juce_audio_processors.h>

#include "core/RigEngine.h"
#include "core/SpscQueue.h"
#include "plugin/AssetLibrary.h"
#include "plugin/MidiMapper.h"
#include "plugin/PresetManager.h"
#include "plugin/T3kClient.h"
#include "plugin/WorkerThread.h"

namespace namevo::plugin
{
class NamEvoAudioProcessor final : public juce::AudioProcessor,
                                   private juce::Timer
{
public:
  NamEvoAudioProcessor();
  ~NamEvoAudioProcessor() override;

  void prepareToPlay(double sampleRate, int samplesPerBlock) override;
  void releaseResources() override;
  bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
  void processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages) override;

  juce::AudioProcessorEditor* createEditor() override;
  bool hasEditor() const override { return true; }

  const juce::String getName() const override { return "NAM Evo"; }
  bool acceptsMidi() const override { return true; }
  bool producesMidi() const override { return false; }
  bool isMidiEffect() const override { return false; }
  double getTailLengthSeconds() const override { return 0.2; }

  int getNumPrograms() override { return 1; }
  int getCurrentProgram() override { return 0; }
  void setCurrentProgram(int) override {}
  const juce::String getProgramName(int) override { return {}; }
  void changeProgramName(int, const juce::String&) override {}

  void getStateInformation(juce::MemoryBlock& destData) override;
  void setStateInformation(const void* data, int sizeInBytes) override;

  // Parameter & asset control API (message/UI thread).
  juce::AudioProcessorValueTreeState& apvts() noexcept { return apvts_; }
  const juce::AudioProcessorValueTreeState& apvts() const noexcept { return apvts_; }

  AssetLibrary& library() noexcept { return library_; }
  const AssetLibrary& library() const noexcept { return library_; }

  T3kClient& t3k() noexcept { return t3k_; }
  const T3kClient& t3k() const noexcept { return t3k_; }

  MidiMapper& midi_mapper() noexcept { return midi_mapper_; }
  const MidiMapper& midi_mapper() const noexcept { return midi_mapper_; }
  void step_preset(int delta);
  void load_preset_by_index(int index);
  [[nodiscard]] bool consume_midi_tuner_toggle() noexcept
  {
    return midi_tuner_toggle_pending_.exchange(false, std::memory_order_acq_rel);
  }

  void load_nam_async(int path, int slot, const juce::String& file_path);
  void load_ir_async(int path, int slot, const juce::String& file_path);
  void clear_slot_asset(int path, int slot);
  [[nodiscard]] juce::String slot_asset_path(int path, int slot) const;

  // Direct manipulation on the 2x6 grid (swaps/moves params + loaded model/IR;
  // dragging from Row 0 -> Row 1 auto-splits; emptying Row 1 auto-collapses to Series).
  void move_or_swap_slot(int from_row, int from_col, int to_row, int to_col);
  void copy_stereo_l_to_r();

  // Instant A/B snapshot compare.
  void set_active_ab(int ab_index);
  void toggle_ab() { set_active_ab(1 - active_ab_); }
  [[nodiscard]] int active_ab() const noexcept { return active_ab_; }

  // Presets & 1-click Rig Templates.
  [[nodiscard]] RigPreset capture_preset(const juce::String& name = "Current") const;
  void apply_preset(const RigPreset& preset);
  void apply_template(RigTemplate tmpl);
  bool load_user_preset(const juce::File& file);
  bool save_user_preset(const juce::File& file, const juce::String& name);

  [[nodiscard]] juce::String active_preset_name() const { return active_preset_name_; }
  [[nodiscard]] juce::File active_preset_file() const { return active_preset_file_; }
  [[nodiscard]] bool active_preset_is_user() const noexcept { return active_preset_is_user_; }
  [[nodiscard]] bool preset_dirty() const noexcept { return preset_dirty_; }
  void mark_preset_dirty() noexcept { preset_dirty_ = true; }
  [[nodiscard]] juce::String consume_pending_toast();

  // Smart Auto Phase Align (offline IR-to-IR if both paths have IRs and no NAMs,
  // otherwise arms 300 ms live capture and runs cross-correlation on worker thread).
  void trigger_auto_phase_align(bool auto_apply = true);
  [[nodiscard]] core::AlignmentResult last_phase_result() const;

  // Read-only telemetry access for UI.
  core::RigEngine& engine() noexcept { return engine_; }
  const core::RigEngine& engine() const noexcept { return engine_; }

  static juce::String slot_param_id(int path, int slot, const char* suffix);
  static juce::AudioProcessorValueTreeState::ParameterLayout create_parameter_layout();

private:
  struct PendingIrSwap
  {
    int path = 0;
    int slot = 0;
    std::shared_ptr<const core::IrConvolver::PreparedIr> ir;
  };

  struct SlotParamPtrs
  {
    std::atomic<float>* enabled = nullptr;
    std::atomic<float>* kind = nullptr;
    // NAM
    std::atomic<float>* nam_bypass = nullptr;
    std::atomic<float>* nam_gain = nullptr;
    std::atomic<float>* nam_tight_on = nullptr;
    std::atomic<float>* nam_tight_hz = nullptr;
    std::atomic<float>* nam_eq_pos = nullptr;
    std::atomic<float>* nam_bass = nullptr;
    std::atomic<float>* nam_mid = nullptr;
    std::atomic<float>* nam_treble = nullptr;
    std::atomic<float>* nam_level = nullptr;
    std::atomic<float>* nam_mute = nullptr;
    std::atomic<float>* nam_os = nullptr;
    std::atomic<float>* nam_qual = nullptr;
    // IR
    std::atomic<float>* ir_bypass = nullptr;
    std::atomic<float>* ir_hpf = nullptr;
    std::atomic<float>* ir_lpf = nullptr;
    std::atomic<float>* ir_level = nullptr;
    std::atomic<float>* ir_mute = nullptr;
    std::atomic<float>* ir_pol = nullptr;
    std::atomic<float>* ir_delay = nullptr;
    std::atomic<float>* ir_mix = nullptr;
    // Gate
    std::atomic<float>* gate_bypass = nullptr;
    std::atomic<float>* gate_mb = nullptr;
    std::atomic<float>* gate_preset = nullptr;
    std::atomic<float>* gate_raw_key = nullptr;
    std::atomic<float>* gate_thresh = nullptr;
    std::atomic<float>* gate_hyst = nullptr;
    std::atomic<float>* gate_range = nullptr;
    std::atomic<float>* gate_hold = nullptr;
    std::atomic<float>* gate_rel = nullptr;
    std::atomic<float>* gate_mb_red = nullptr;
    std::array<std::atomic<float>*, 4> gate_mb_t{};
  };

  void cache_param_pointers();
  void sync_params_to_engine() noexcept;
  void drain_pending_swaps() noexcept;
  void timerCallback() override;
  void apply_alignment_to_apvts(const core::AlignmentResult& res);

  core::RigEngine engine_;
  juce::AudioProcessorValueTreeState apvts_;
  AssetLibrary library_;
  T3kClient t3k_;
  MidiMapper midi_mapper_;
  WorkerThread worker_;
  std::atomic<bool> midi_tuner_toggle_pending_{false};

  // Cached raw atomic parameter pointers (zero lookup overhead on audio thread).
  std::atomic<float>* p_in_mute_ = nullptr;
  std::atomic<float>* p_out_mute_ = nullptr;
  std::atomic<float>* p_in_calib_on_ = nullptr;
  std::atomic<float>* p_iface_dbu_ = nullptr;
  std::atomic<float>* p_out_norm_on_ = nullptr;
  std::atomic<float>* p_target_lufs_ = nullptr;
  std::atomic<float>* p_in_trim_ = nullptr;
  std::atomic<float>* p_in_trim_r_ = nullptr;
  std::atomic<float>* p_in_trim_link_ = nullptr;
  std::atomic<float>* p_out_trim_ = nullptr;
  std::atomic<float>* p_limiter_on_ = nullptr;
  std::atomic<float>* p_limiter_ceil_ = nullptr;

  std::atomic<float>* p_gate_on_ = nullptr;
  std::atomic<float>* p_gate_mb_ = nullptr;
  std::atomic<float>* p_gate_thresh_ = nullptr;
  std::atomic<float>* p_gate_hyst_ = nullptr;
  std::atomic<float>* p_gate_range_ = nullptr;
  std::atomic<float>* p_gate_preset_ = nullptr;
  std::atomic<float>* p_gate_hold_ = nullptr;
  std::atomic<float>* p_gate_rel_ = nullptr;
  std::atomic<float>* p_gate_mb_red_ = nullptr;
  std::array<std::atomic<float>*, 4> p_gate_mb_t_{};

  std::atomic<float>* p_stereo_input_ = nullptr;
  std::atomic<float>* p_split_mode_ = nullptr;
  std::atomic<float>* p_split_xover_ = nullptr;
  std::atomic<float>* p_split_col_ = nullptr;
  std::atomic<float>* p_merge_col_ = nullptr;
  struct ExtraSplitPtrs
  {
    std::atomic<float>* en = nullptr;
    std::atomic<float>* mode = nullptr;
    std::atomic<float>* sc = nullptr;
    std::atomic<float>* mc = nullptr;
  };
  std::array<ExtraSplitPtrs, 2> p_extra_splits_{};
  std::array<ExtraSplitPtrs, 2> p_stereo_splits_{};
  std::atomic<float>* p_merge_lvl_a_ = nullptr;
  std::atomic<float>* p_merge_lvl_b_ = nullptr;
  std::atomic<float>* p_merge_pan_a_ = nullptr;
  std::atomic<float>* p_merge_pan_b_ = nullptr;
  std::atomic<float>* p_merge_mute_a_ = nullptr;
  std::atomic<float>* p_merge_mute_b_ = nullptr;
  std::atomic<float>* p_merge_solo_a_ = nullptr;
  std::atomic<float>* p_merge_solo_b_ = nullptr;
  std::atomic<float>* p_merge_inv_b_ = nullptr;
  std::atomic<float>* p_merge_del_a_ = nullptr;
  std::atomic<float>* p_merge_del_b_ = nullptr;
  std::atomic<float>* p_merge_blend_ = nullptr;

  std::atomic<float>* p_st_out_lvl_l_ = nullptr;
  std::atomic<float>* p_st_out_lvl_r_ = nullptr;
  std::atomic<float>* p_st_out_mute_l_ = nullptr;
  std::atomic<float>* p_st_out_mute_r_ = nullptr;
  std::atomic<float>* p_st_out_solo_l_ = nullptr;
  std::atomic<float>* p_st_out_solo_r_ = nullptr;
  std::atomic<float>* p_st_out_width_ = nullptr;
  std::atomic<float>* p_st_out_inv_r_ = nullptr;

  std::array<std::array<SlotParamPtrs, core::SignalGraph::kMaxBlocksPerPath>, core::SignalGraph::kMaxRows> slot_ptrs_{};

  // Lock-free IR swap queue from worker -> audio thread.
  core::SpscQueue<PendingIrSwap, 32> ir_swap_queue_;

  // Control/message-thread state protected by state_mutex_.
  mutable std::mutex state_mutex_;
  std::array<std::array<juce::String, core::SignalGraph::kMaxBlocksPerPath>, core::SignalGraph::kMaxRows> slot_asset_paths_{};
  std::array<std::array<std::vector<float>, core::SignalGraph::kMaxBlocksPerPath>, core::SignalGraph::kMaxRows> slot_ir_waveforms_{};
  core::AlignmentResult last_phase_result_{};
  bool phase_auto_apply_ = true;
  juce::String pending_toast_;

  int active_ab_ = 0;
  std::array<RigPreset, 2> ab_snapshots_{};
  juce::String active_preset_name_ = "Single Amp + Cab";
  juce::File active_preset_file_;
  bool active_preset_is_user_ = false;
  bool preset_dirty_ = false;
  int last_reported_latency_ = 0;
  std::atomic<double> current_sr_{48000.0};

  JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(NamEvoAudioProcessor)
};
} // namespace namevo::plugin
