#include "plugin/MidiMapper.h"

#include <algorithm>

#include "plugin/AssetLibrary.h"

namespace namevo::plugin
{
MidiMapper::MidiMapper()
{
  load_from_disk();
}

juce::File MidiMapper::mappings_file()
{
  return AssetLibrary::default_app_data_dir().getChildFile("MidiMappings.json");
}

juce::String MidiMapper::format_message(MidiMsgType type, int channel, int number)
{
  const juce::String ch = (channel <= 0) ? "All" : ("Ch " + juce::String(channel));
  switch (type)
  {
    case MidiMsgType::CC:            return "CC " + juce::String(number) + " (" + ch + ")";
    case MidiMsgType::Note:          return "Note " + juce::String(number) + " (" + ch + ")";
    case MidiMsgType::ProgramChange: return "PC " + juce::String(number) + " (" + ch + ")";
  }
  return "CC " + juce::String(number);
}

const char* MidiMapper::mode_label(MidiMode mode) noexcept
{
  switch (mode)
  {
    case MidiMode::Continuous: return "Knob";
    case MidiMode::Toggle:     return "Toggle";
    case MidiMode::Momentary:  return "Momentary";
  }
  return "Toggle";
}

void MidiMapper::load_from_disk()
{
  const auto f = mappings_file();
  if (!f.existsAsFile())
  {
    publish_rt_table();
    return;
  }

  const auto parsed = juce::JSON::parse(f.loadFileAsString());
  const auto* root = parsed.getDynamicObject();
  if (!root)
  {
    publish_rt_table();
    return;
  }

  {
    std::lock_guard<std::mutex> lock(mutex_);
    if (root->hasProperty("pc_switches_presets"))
      pc_switches_presets_.store(static_cast<bool>(root->getProperty("pc_switches_presets")), std::memory_order_release);

    bindings_.clear();
    if (const auto* arr = root->getProperty("bindings").getArray())
    {
      for (const auto& item : *arr)
      {
        if (static_cast<int>(bindings_.size()) >= kMaxBindings)
          break;
        const auto* o = item.getDynamicObject();
        if (!o)
          continue;
        MidiBinding b{};
        b.target_kind = static_cast<MidiTargetKind>(static_cast<int>(o->getProperty("target_kind")));
        b.target_id = o->getProperty("target_id").toString();
        b.display_name = o->getProperty("display_name").toString();
        b.msg_type = static_cast<MidiMsgType>(static_cast<int>(o->getProperty("msg_type")));
        b.channel = std::clamp(static_cast<int>(o->getProperty("channel")), 0, 16);
        b.number = std::clamp(static_cast<int>(o->getProperty("number")), 0, 127);
        b.mode = static_cast<MidiMode>(static_cast<int>(o->getProperty("mode")));
        if (b.target_id.isNotEmpty())
          bindings_.push_back(std::move(b));
      }
    }
  }
  publish_rt_table();
}

void MidiMapper::save_to_disk() const
{
  auto root = std::make_unique<juce::DynamicObject>();
  root->setProperty("version", 1);
  root->setProperty("pc_switches_presets", pc_switches_presets_.load(std::memory_order_acquire));

  juce::Array<juce::var> arr;
  {
    std::lock_guard<std::mutex> lock(mutex_);
    for (const auto& b : bindings_)
    {
      auto o = std::make_unique<juce::DynamicObject>();
      o->setProperty("target_kind", static_cast<int>(b.target_kind));
      o->setProperty("target_id", b.target_id);
      o->setProperty("display_name", b.display_name);
      o->setProperty("msg_type", static_cast<int>(b.msg_type));
      o->setProperty("channel", b.channel);
      o->setProperty("number", b.number);
      o->setProperty("mode", static_cast<int>(b.mode));
      arr.add(juce::var(o.release()));
    }
  }
  root->setProperty("bindings", arr);

  const auto f = mappings_file();
  f.getParentDirectory().createDirectory();
  f.replaceWithText(juce::JSON::toString(juce::var(root.release()), false));
}

void MidiMapper::publish_rt_table()
{
  std::lock_guard<std::mutex> lock(mutex_);
  const int cur = rt_active_.load(std::memory_order_relaxed);
  const int next = 1 - cur;
  const int n = std::min(static_cast<int>(bindings_.size()), kMaxBindings);
  for (int i = 0; i < n; ++i)
  {
    const auto& b = bindings_[static_cast<std::size_t>(i)];
    auto& slot = rt_tables_[static_cast<std::size_t>(next)][static_cast<std::size_t>(i)];
    slot.binding_index = i;
    slot.msg_type = b.msg_type;
    slot.channel = b.channel;
    slot.number = b.number;
    slot.mode = b.mode;
    slot.prev_high = false;
  }
  rt_counts_[static_cast<std::size_t>(next)] = n;
  rt_active_.store(next, std::memory_order_release);
}

void MidiMapper::process_midi_audio_thread(const juce::MidiBuffer& midi) noexcept
{
  if (midi.isEmpty())
    return;

  const bool learning = learn_armed_.load(std::memory_order_acquire) &&
                        !learn_captured_.load(std::memory_order_acquire);
  const bool pc_presets = pc_switches_presets_.load(std::memory_order_acquire);
  const int tbl_idx = rt_active_.load(std::memory_order_acquire);
  auto& tbl = rt_tables_[static_cast<std::size_t>(tbl_idx)];
  const int count = rt_counts_[static_cast<std::size_t>(tbl_idx)];

  for (const auto metadata : midi)
  {
    const auto msg = metadata.getMessage();
    MidiMsgType mtype = MidiMsgType::CC;
    int number = -1;
    float norm = 0.0f;
    bool high = false;
    bool valid = false;

    if (msg.isController())
    {
      mtype = MidiMsgType::CC;
      number = msg.getControllerNumber();
      const int val = msg.getControllerValue();
      norm = static_cast<float>(val) / 127.0f;
      high = (val >= 64);
      valid = true;
    }
    else if (msg.isNoteOn())
    {
      mtype = MidiMsgType::Note;
      number = msg.getNoteNumber();
      norm = msg.getFloatVelocity();
      high = (msg.getVelocity() > 0);
      valid = true;
    }
    else if (msg.isNoteOff())
    {
      mtype = MidiMsgType::Note;
      number = msg.getNoteNumber();
      norm = 0.0f;
      high = false;
      valid = true;
    }
    else if (msg.isProgramChange())
    {
      mtype = MidiMsgType::ProgramChange;
      number = msg.getProgramChangeNumber();
      norm = 1.0f;
      high = true;
      valid = true;
    }

    if (!valid || number < 0)
      continue;

    const int ch = msg.getChannel(); // 1..16

    // If MIDI Learn is armed, capture the first incoming CC / NoteOn / PC and consume it.
    if (learning)
    {
      if (mtype == MidiMsgType::Note && !high)
        continue; // ignore Note-Off during learn
      learned_type_.store(static_cast<int>(mtype), std::memory_order_relaxed);
      learned_ch_.store(ch, std::memory_order_relaxed);
      learned_num_.store(number, std::memory_order_relaxed);
      learn_captured_.store(true, std::memory_order_release);
      return;
    }

    bool matched_binding = false;
    for (int i = 0; i < count; ++i)
    {
      auto& s = tbl[static_cast<std::size_t>(i)];
      if (s.msg_type != mtype || s.number != number)
        continue;
      if (s.channel != 0 && s.channel != ch)
        continue;

      const bool rising = (mtype == MidiMsgType::ProgramChange) ? true : (high && !s.prev_high);
      s.prev_high = high;

      MidiEventOut ev{};
      ev.binding_index = s.binding_index;
      ev.is_pc_preset = false;
      ev.norm_value = norm;
      ev.is_high = high;
      ev.is_rising_edge = rising;
      event_queue_.push(ev);
      matched_binding = true;
    }

    // Standard MIDI Program Change -> switch presets directly if enabled and not explicitly bound.
    if (mtype == MidiMsgType::ProgramChange && pc_presets && !matched_binding)
    {
      MidiEventOut ev{};
      ev.is_pc_preset = true;
      ev.pc_number = number;
      ev.is_rising_edge = true;
      ev.is_high = true;
      event_queue_.push(ev);
    }
  }
}

void MidiMapper::arm_learn(const MidiLearnRequest& req)
{
  {
    std::lock_guard<std::mutex> lock(mutex_);
    learn_req_ = req;
  }
  learn_captured_.store(false, std::memory_order_release);
  learn_armed_.store(true, std::memory_order_release);
}

void MidiMapper::cancel_learn()
{
  learn_armed_.store(false, std::memory_order_release);
  learn_captured_.store(false, std::memory_order_release);
}

MidiLearnRequest MidiMapper::learn_request() const
{
  std::lock_guard<std::mutex> lock(mutex_);
  return learn_req_;
}

bool MidiMapper::poll_learn_completion(juce::String& bound_summary)
{
  if (!learn_armed_.load(std::memory_order_acquire) || !learn_captured_.load(std::memory_order_acquire))
    return false;

  const auto mtype = static_cast<MidiMsgType>(learned_type_.load(std::memory_order_relaxed));
  const int ch = learned_ch_.load(std::memory_order_relaxed);
  const int num = learned_num_.load(std::memory_order_relaxed);

  MidiLearnRequest req{};
  {
    std::lock_guard<std::mutex> lock(mutex_);
    req = learn_req_;
  }
  learn_armed_.store(false, std::memory_order_release);
  learn_captured_.store(false, std::memory_order_release);

  MidiBinding b{};
  b.target_kind = req.target_kind;
  b.target_id = req.target_id;
  b.display_name = req.display_name;
  b.msg_type = mtype;
  b.channel = ch;
  b.number = num;
  b.mode = (mtype == MidiMsgType::ProgramChange) ? MidiMode::Toggle : req.default_mode;

  set_or_replace_binding(b);
  bound_summary = "MIDI Mapped: " + b.display_name + " -> " + format_message(b.msg_type, b.channel, b.number);
  return true;
}

std::vector<MidiBinding> MidiMapper::bindings() const
{
  std::lock_guard<std::mutex> lock(mutex_);
  return bindings_;
}

int MidiMapper::find_binding_for_target(const juce::String& target_id) const
{
  std::lock_guard<std::mutex> lock(mutex_);
  for (int i = 0; i < static_cast<int>(bindings_.size()); ++i)
    if (bindings_[static_cast<std::size_t>(i)].target_id == target_id)
      return i;
  return -1;
}

juce::String MidiMapper::binding_label_for_target(const juce::String& target_id) const
{
  std::lock_guard<std::mutex> lock(mutex_);
  for (const auto& b : bindings_)
    if (b.target_id == target_id)
      return format_message(b.msg_type, b.channel, b.number);
  return {};
}

void MidiMapper::set_or_replace_binding(const MidiBinding& b)
{
  {
    std::lock_guard<std::mutex> lock(mutex_);
    bool replaced = false;
    for (auto& existing : bindings_)
    {
      if (existing.target_id == b.target_id)
      {
        existing = b;
        replaced = true;
        break;
      }
    }
    if (!replaced && static_cast<int>(bindings_.size()) < kMaxBindings)
      bindings_.push_back(b);
  }
  publish_rt_table();
  save_to_disk();
}

void MidiMapper::remove_binding_at(int index)
{
  {
    std::lock_guard<std::mutex> lock(mutex_);
    if (index < 0 || index >= static_cast<int>(bindings_.size()))
      return;
    bindings_.erase(bindings_.begin() + index);
  }
  publish_rt_table();
  save_to_disk();
}

void MidiMapper::remove_binding_for_target(const juce::String& target_id)
{
  {
    std::lock_guard<std::mutex> lock(mutex_);
    bindings_.erase(std::remove_if(bindings_.begin(), bindings_.end(),
                                   [&](const MidiBinding& b) { return b.target_id == target_id; }),
                    bindings_.end());
  }
  publish_rt_table();
  save_to_disk();
}

void MidiMapper::cycle_mode_at(int index)
{
  {
    std::lock_guard<std::mutex> lock(mutex_);
    if (index < 0 || index >= static_cast<int>(bindings_.size()))
      return;
    auto& b = bindings_[static_cast<std::size_t>(index)];
    const int next = (static_cast<int>(b.mode) + 1) % 3;
    b.mode = static_cast<MidiMode>(next);
  }
  publish_rt_table();
  save_to_disk();
}

void MidiMapper::clear_all()
{
  {
    std::lock_guard<std::mutex> lock(mutex_);
    bindings_.clear();
  }
  publish_rt_table();
  save_to_disk();
}

void MidiMapper::set_pc_switches_presets(bool enabled)
{
  pc_switches_presets_.store(enabled, std::memory_order_release);
  save_to_disk();
}
} // namespace namevo::plugin
