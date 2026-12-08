#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_core/juce_core.h>

#include "core/SpscQueue.h"

namespace namevo::plugin
{
enum class MidiMsgType : int
{
  CC = 0,
  Note = 1,
  ProgramChange = 2
};

enum class MidiMode : int
{
  Continuous = 0, // CC 0..127 -> 0.0..1.0 (knobs / expression pedals)
  Toggle = 1,     // Rising edge (CC >= 64 or NoteOn) toggles on/off or triggers action
  Momentary = 2   // High (CC >= 64 / NoteOn) = on, Low = off
};

enum class MidiTargetKind : int
{
  Param = 0,
  PresetNext = 1,
  PresetPrev = 2,
  AbToggle = 3,
  TunerToggle = 4,
  MasterMute = 5
};

struct MidiBinding
{
  MidiTargetKind target_kind = MidiTargetKind::Param;
  juce::String target_id{};     // APVTS param ID or "action:..."
  juce::String display_name{};  // e.g. "Block 2A Bypass", "Preset Next"
  MidiMsgType msg_type = MidiMsgType::CC;
  int channel = 0;              // 0 = Omni (any), 1..16 = specific channel
  int number = 0;               // CC / Note / PC number (0..127)
  MidiMode mode = MidiMode::Toggle;
};

struct MidiEventOut
{
  int binding_index = -1;
  bool is_pc_preset = false;
  int pc_number = 0;
  float norm_value = 0.0f;
  bool is_high = false;
  bool is_rising_edge = false;
};

struct MidiLearnRequest
{
  MidiTargetKind target_kind = MidiTargetKind::Param;
  juce::String target_id{};
  juce::String display_name{};
  MidiMode default_mode = MidiMode::Toggle;
};

// Global lock-free MIDI mapping engine:
// - Audio thread reads a double-buffered compact RT table and pushes matched events to an SPSC queue.
// - Message thread owns the full MidiBinding vector, handles MIDI Learn completion, and persists MidiMappings.json.
class MidiMapper
{
public:
  static constexpr int kMaxBindings = 64;

  MidiMapper();

  void load_from_disk();
  void save_to_disk() const;

  // Audio-thread entry point (100% lock-free, allocation-free).
  void process_midi_audio_thread(const juce::MidiBuffer& midi) noexcept;

  // Message-thread consumer of matched MIDI events.
  bool pop_event(MidiEventOut& out) noexcept { return event_queue_.pop(out); }

  // Message-thread MIDI Learn API.
  void arm_learn(const MidiLearnRequest& req);
  void cancel_learn();
  [[nodiscard]] bool is_learning() const noexcept { return learn_armed_.load(std::memory_order_acquire); }
  [[nodiscard]] MidiLearnRequest learn_request() const;
  // Polled at 60 Hz on message thread; returns true & populates bound_summary when a message was captured.
  bool poll_learn_completion(juce::String& bound_summary);

  // Message-thread binding management.
  [[nodiscard]] std::vector<MidiBinding> bindings() const;
  [[nodiscard]] int find_binding_for_target(const juce::String& target_id) const;
  [[nodiscard]] juce::String binding_label_for_target(const juce::String& target_id) const;
  void set_or_replace_binding(const MidiBinding& b);
  void remove_binding_at(int index);
  void remove_binding_for_target(const juce::String& target_id);
  void cycle_mode_at(int index);
  void clear_all();

  void set_pc_switches_presets(bool enabled);
  [[nodiscard]] bool pc_switches_presets() const noexcept { return pc_switches_presets_.load(std::memory_order_acquire); }

  static juce::String format_message(MidiMsgType type, int channel, int number);
  static const char* mode_label(MidiMode mode) noexcept;

private:
  struct RtSlot
  {
    int binding_index = -1;
    MidiMsgType msg_type = MidiMsgType::CC;
    int channel = 0;
    int number = 0;
    MidiMode mode = MidiMode::Toggle;
    bool prev_high = false;
  };

  void publish_rt_table();
  static juce::File mappings_file();

  mutable std::mutex mutex_;
  std::vector<MidiBinding> bindings_;
  MidiLearnRequest learn_req_{};

  // Double-buffered RT table (written only on message thread under mutex_, read lock-free on audio thread).
  std::array<std::array<RtSlot, kMaxBindings>, 2> rt_tables_{};
  std::array<int, 2> rt_counts_{0, 0};
  std::atomic<int> rt_active_{0};
  std::atomic<bool> pc_switches_presets_{true};

  // Lock-free MIDI Learn handshake (message thread arms -> audio thread captures -> message thread binds).
  std::atomic<bool> learn_armed_{false};
  std::atomic<bool> learn_captured_{false};
  std::atomic<int> learned_type_{0};
  std::atomic<int> learned_ch_{0};
  std::atomic<int> learned_num_{0};

  // Audio-thread -> message-thread event queue.
  core::SpscQueue<MidiEventOut, 64> event_queue_;
};
} // namespace namevo::plugin
