#include "plugin/PluginProcessor.h"
#include "plugin/PluginEditor.h"

#include <algorithm>
#include <cmath>

namespace namevo::plugin
{
namespace
{
void set_param_value(juce::AudioProcessorValueTreeState& apvts, const juce::String& id, float value)
{
  if (auto* p = apvts.getParameter(id))
    p->setValueNotifyingHost(p->convertTo0to1(value));
}

namturbo::Oversampling index_to_os(int idx) noexcept
{
  if (idx == 1) return namturbo::Oversampling::X2;
  if (idx == 2) return namturbo::Oversampling::X4;
  return namturbo::Oversampling::Off;
}

int os_to_index(namturbo::Oversampling os) noexcept
{
  if (os == namturbo::Oversampling::X2) return 1;
  if (os == namturbo::Oversampling::X4) return 2;
  return 0;
}
} // namespace

juce::String NamEvoAudioProcessor::slot_param_id(int path, int slot, const char* suffix)
{
  return "p" + juce::String(path) + "_s" + juce::String(slot) + "_" + suffix;
}

juce::AudioProcessorValueTreeState::ParameterLayout NamEvoAudioProcessor::create_parameter_layout()
{
  std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;

  auto add_float = [&](const juce::String& id, const juce::String& name,
                       float lo, float hi, float def, float skew = 1.0f)
  {
    juce::NormalisableRange<float> r(lo, hi, 0.0f, skew);
    params.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{id, 1}, name, r, def));
  };
  auto add_bool = [&](const juce::String& id, const juce::String& name, bool def)
  {
    params.push_back(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{id, 1}, name, def));
  };
  auto add_choice = [&](const juce::String& id, const juce::String& name,
                        const juce::StringArray& choices, int def)
  {
    params.push_back(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID{id, 1}, name, choices, def));
  };

  // Global calibration, normalization, and safety limiter.
  add_bool("input_calib_on", "Input Calibration", true);
  add_float("interface_dbu", "Interface Input dBu", 6.0f, 24.0f, 12.5f);
  add_bool("output_norm_on", "Output Normalization", true);
  add_float("target_lufs", "Target LUFS", -24.0f, -8.0f, -18.0f);
  add_float("in_trim_db", "Input Trim", -24.0f, 24.0f, 0.0f);
  add_float("out_trim_db", "Output Trim", -24.0f, 24.0f, 0.0f);
  add_bool("safety_limiter", "Safety Limiter", true);

  // Noise Gate & 4-band Multiband Denoiser.
  add_bool("gate_on", "Gate Enabled", false);
  add_bool("gate_multiband", "Gate Multiband", false);
  add_float("gate_thresh_db", "Gate Threshold", -90.0f, -10.0f, -55.0f);
  add_float("gate_hyst_db", "Gate Hysteresis", 0.0f, 18.0f, 6.0f);
  add_float("gate_range_db", "Gate Range", -120.0f, 0.0f, -120.0f);
  add_choice("gate_preset", "Gate Preset", {"Tight", "Natural", "Custom"}, 0);
  add_float("gate_hold_ms", "Gate Hold", 0.0f, 500.0f, 20.0f);
  add_float("gate_release_ms", "Gate Release", 5.0f, 1000.0f, 50.0f, 0.5f);
  add_float("gate_mb_red_db", "Multiband Reduction", -60.0f, 0.0f, -36.0f);
  add_float("gate_mb_t0", "Gate Band 1 Thresh", -85.0f, -15.0f, -60.0f);
  add_float("gate_mb_t1", "Gate Band 2 Thresh", -85.0f, -15.0f, -65.0f);
  add_float("gate_mb_t2", "Gate Band 3 Thresh", -85.0f, -15.0f, -60.0f);
  add_float("gate_mb_t3", "Gate Band 4 Thresh", -85.0f, -15.0f, -55.0f);

  // Split & Merge.
  add_choice("split_mode", "Split Mode", {"Series", "Y-Split", "Stereo L/R", "Crossover"}, 0);
  add_float("split_xover_hz", "Crossover Freq", 60.0f, 2000.0f, 250.0f, 0.4f);
  add_float("merge_lvl_a", "Path A Level", -24.0f, 24.0f, 0.0f);
  add_float("merge_lvl_b", "Path B Level", -24.0f, 24.0f, 0.0f);
  add_float("merge_pan_a", "Path A Pan", -1.0f, 1.0f, 0.0f);
  add_float("merge_pan_b", "Path B Pan", -1.0f, 1.0f, 0.0f);
  add_bool("merge_mute_a", "Path A Mute", false);
  add_bool("merge_mute_b", "Path B Mute", false);
  add_bool("merge_solo_a", "Path A Solo", false);
  add_bool("merge_solo_b", "Path B Solo", false);
  add_bool("merge_invert_b", "Path B Polarity Invert", false);
  add_float("merge_delay_a_ms", "Path A Align Delay", 0.0f, 5.0f, 0.0f);
  add_float("merge_delay_b_ms", "Path B Align Delay", 0.0f, 5.0f, 0.0f);
  add_float("merge_blend", "A/B Blend", 0.0f, 1.0f, 0.5f);

  // 2 Paths x 4 Slots.
  for (int p = 0; p < 2; ++p)
  {
    for (int s = 0; s < core::SignalGraph::kMaxBlocksPerPath; ++s)
    {
      const bool def_enabled = (p == 0 && s <= 1);
      const int def_kind = (s == 1) ? 1 : 0; // slot 0 = NAM, slot 1 = IR
      const juce::String pfx = "P" + juce::String(p + 1) + " S" + juce::String(s + 1) + " ";

      add_bool(slot_param_id(p, s, "en"), pfx + "Enabled", def_enabled);
      add_choice(slot_param_id(p, s, "kind"), pfx + "Type", {"NAM", "IR"}, def_kind);

      add_bool(slot_param_id(p, s, "nam_byp"), pfx + "NAM Bypass", false);
      add_float(slot_param_id(p, s, "nam_gain"), pfx + "NAM Gain", -24.0f, 24.0f, 0.0f);
      add_bool(slot_param_id(p, s, "nam_tight_on"), pfx + "NAM Tight", false);
      add_float(slot_param_id(p, s, "nam_tight_hz"), pfx + "NAM Tight Hz", 20.0f, 200.0f, 80.0f, 0.5f);
      add_choice(slot_param_id(p, s, "nam_eq_pos"), pfx + "NAM EQ Pos", {"Pre", "Post"}, 1);
      add_float(slot_param_id(p, s, "nam_bass"), pfx + "NAM Bass", -12.0f, 12.0f, 0.0f);
      add_float(slot_param_id(p, s, "nam_mid"), pfx + "NAM Mid", -12.0f, 12.0f, 0.0f);
      add_float(slot_param_id(p, s, "nam_treble"), pfx + "NAM Treble", -12.0f, 12.0f, 0.0f);
      add_float(slot_param_id(p, s, "nam_lvl"), pfx + "NAM Level", -24.0f, 24.0f, 0.0f);
      add_choice(slot_param_id(p, s, "nam_os"), pfx + "NAM Oversampling", {"1x", "2x", "4x"}, 0);
      add_choice(slot_param_id(p, s, "nam_qual"), pfx + "NAM Quality", {"Full", "Lite", "Auto"}, 0);

      add_bool(slot_param_id(p, s, "ir_byp"), pfx + "IR Bypass", false);
      add_float(slot_param_id(p, s, "ir_hpf"), pfx + "IR Low Cut", 20.0f, 500.0f, 20.0f, 0.4f);
      add_float(slot_param_id(p, s, "ir_lpf"), pfx + "IR High Cut", 2000.0f, 20000.0f, 20000.0f, 0.4f);
      add_float(slot_param_id(p, s, "ir_lvl"), pfx + "IR Level", -24.0f, 24.0f, 0.0f);
      add_bool(slot_param_id(p, s, "ir_pol"), pfx + "IR Phase Invert", false);
      add_float(slot_param_id(p, s, "ir_del"), pfx + "IR Delay", 0.0f, 5.0f, 0.0f);
      add_float(slot_param_id(p, s, "ir_mix"), pfx + "IR Mix", 0.0f, 1.0f, 1.0f);
    }
  }

  return {params.begin(), params.end()};
}

NamEvoAudioProcessor::NamEvoAudioProcessor()
    : AudioProcessor(BusesProperties()
                         .withInput("Input", juce::AudioChannelSet::stereo(), true)
                         .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts_(*this, nullptr, "NAMEVO_STATE", create_parameter_layout())
{
  cache_param_pointers();
  ab_snapshots_[0] = PresetManager::make_template(RigTemplate::SingleAmpCab);
  ab_snapshots_[1] = PresetManager::make_template(RigTemplate::SingleAmpCab);

  // Load persisted local library config on background worker so startup stays instant.
  worker_.enqueue_task([this] { library_.load_config(); });
  startTimerHz(30);
}

NamEvoAudioProcessor::~NamEvoAudioProcessor()
{
  stopTimer();
  worker_.stop();
}

void NamEvoAudioProcessor::cache_param_pointers()
{
  p_in_calib_on_ = apvts_.getRawParameterValue("input_calib_on");
  p_iface_dbu_ = apvts_.getRawParameterValue("interface_dbu");
  p_out_norm_on_ = apvts_.getRawParameterValue("output_norm_on");
  p_target_lufs_ = apvts_.getRawParameterValue("target_lufs");
  p_in_trim_ = apvts_.getRawParameterValue("in_trim_db");
  p_out_trim_ = apvts_.getRawParameterValue("out_trim_db");
  p_limiter_on_ = apvts_.getRawParameterValue("safety_limiter");

  p_gate_on_ = apvts_.getRawParameterValue("gate_on");
  p_gate_mb_ = apvts_.getRawParameterValue("gate_multiband");
  p_gate_thresh_ = apvts_.getRawParameterValue("gate_thresh_db");
  p_gate_hyst_ = apvts_.getRawParameterValue("gate_hyst_db");
  p_gate_range_ = apvts_.getRawParameterValue("gate_range_db");
  p_gate_preset_ = apvts_.getRawParameterValue("gate_preset");
  p_gate_hold_ = apvts_.getRawParameterValue("gate_hold_ms");
  p_gate_rel_ = apvts_.getRawParameterValue("gate_release_ms");
  p_gate_mb_red_ = apvts_.getRawParameterValue("gate_mb_red_db");
  p_gate_mb_t_[0] = apvts_.getRawParameterValue("gate_mb_t0");
  p_gate_mb_t_[1] = apvts_.getRawParameterValue("gate_mb_t1");
  p_gate_mb_t_[2] = apvts_.getRawParameterValue("gate_mb_t2");
  p_gate_mb_t_[3] = apvts_.getRawParameterValue("gate_mb_t3");

  p_split_mode_ = apvts_.getRawParameterValue("split_mode");
  p_split_xover_ = apvts_.getRawParameterValue("split_xover_hz");
  p_merge_lvl_a_ = apvts_.getRawParameterValue("merge_lvl_a");
  p_merge_lvl_b_ = apvts_.getRawParameterValue("merge_lvl_b");
  p_merge_pan_a_ = apvts_.getRawParameterValue("merge_pan_a");
  p_merge_pan_b_ = apvts_.getRawParameterValue("merge_pan_b");
  p_merge_mute_a_ = apvts_.getRawParameterValue("merge_mute_a");
  p_merge_mute_b_ = apvts_.getRawParameterValue("merge_mute_b");
  p_merge_solo_a_ = apvts_.getRawParameterValue("merge_solo_a");
  p_merge_solo_b_ = apvts_.getRawParameterValue("merge_solo_b");
  p_merge_inv_b_ = apvts_.getRawParameterValue("merge_invert_b");
  p_merge_del_a_ = apvts_.getRawParameterValue("merge_delay_a_ms");
  p_merge_del_b_ = apvts_.getRawParameterValue("merge_delay_b_ms");
  p_merge_blend_ = apvts_.getRawParameterValue("merge_blend");

  for (int p = 0; p < 2; ++p)
  {
    for (int s = 0; s < core::SignalGraph::kMaxBlocksPerPath; ++s)
    {
      auto& sp = slot_ptrs_[static_cast<std::size_t>(p)][static_cast<std::size_t>(s)];
      sp.enabled = apvts_.getRawParameterValue(slot_param_id(p, s, "en"));
      sp.kind = apvts_.getRawParameterValue(slot_param_id(p, s, "kind"));
      sp.nam_bypass = apvts_.getRawParameterValue(slot_param_id(p, s, "nam_byp"));
      sp.nam_gain = apvts_.getRawParameterValue(slot_param_id(p, s, "nam_gain"));
      sp.nam_tight_on = apvts_.getRawParameterValue(slot_param_id(p, s, "nam_tight_on"));
      sp.nam_tight_hz = apvts_.getRawParameterValue(slot_param_id(p, s, "nam_tight_hz"));
      sp.nam_eq_pos = apvts_.getRawParameterValue(slot_param_id(p, s, "nam_eq_pos"));
      sp.nam_bass = apvts_.getRawParameterValue(slot_param_id(p, s, "nam_bass"));
      sp.nam_mid = apvts_.getRawParameterValue(slot_param_id(p, s, "nam_mid"));
      sp.nam_treble = apvts_.getRawParameterValue(slot_param_id(p, s, "nam_treble"));
      sp.nam_level = apvts_.getRawParameterValue(slot_param_id(p, s, "nam_lvl"));
      sp.nam_os = apvts_.getRawParameterValue(slot_param_id(p, s, "nam_os"));
      sp.nam_qual = apvts_.getRawParameterValue(slot_param_id(p, s, "nam_qual"));

      sp.ir_bypass = apvts_.getRawParameterValue(slot_param_id(p, s, "ir_byp"));
      sp.ir_hpf = apvts_.getRawParameterValue(slot_param_id(p, s, "ir_hpf"));
      sp.ir_lpf = apvts_.getRawParameterValue(slot_param_id(p, s, "ir_lpf"));
      sp.ir_level = apvts_.getRawParameterValue(slot_param_id(p, s, "ir_lvl"));
      sp.ir_pol = apvts_.getRawParameterValue(slot_param_id(p, s, "ir_pol"));
      sp.ir_delay = apvts_.getRawParameterValue(slot_param_id(p, s, "ir_del"));
      sp.ir_mix = apvts_.getRawParameterValue(slot_param_id(p, s, "ir_mix"));
    }
  }
}

void NamEvoAudioProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
  current_sr_.store(sampleRate > 0.0 ? sampleRate : 48000.0, std::memory_order_relaxed);
  engine_.prepare(sampleRate, samplesPerBlock);
  sync_params_to_engine();
  last_reported_latency_ = engine_.latency_samples();
  setLatencySamples(last_reported_latency_);
}

void NamEvoAudioProcessor::releaseResources()
{
  engine_.reset();
}

bool NamEvoAudioProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
  const auto out = layouts.getMainOutputChannelSet();
  if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
    return false;
  const auto in = layouts.getMainInputChannelSet();
  if (in != juce::AudioChannelSet::mono() && in != juce::AudioChannelSet::stereo())
    return false;
  return true;
}

void NamEvoAudioProcessor::sync_params_to_engine() noexcept
{
  // Calibration & Safety Limiter
  core::CalibrationParams cp{};
  cp.input_calib_enabled = p_in_calib_on_->load(std::memory_order_relaxed) > 0.5f;
  cp.interface_input_dbu = static_cast<double>(p_iface_dbu_->load(std::memory_order_relaxed));
  cp.output_norm_enabled = p_out_norm_on_->load(std::memory_order_relaxed) > 0.5f;
  cp.target_lufs = static_cast<double>(p_target_lufs_->load(std::memory_order_relaxed));
  cp.manual_input_trim_db = p_in_trim_->load(std::memory_order_relaxed);
  cp.manual_output_trim_db = p_out_trim_->load(std::memory_order_relaxed);
  engine_.set_calibration_params(cp);
  engine_.safety_limiter().set_enabled(p_limiter_on_->load(std::memory_order_relaxed) > 0.5f);

  // Noise Gate
  core::NoiseGateParams gp{};
  gp.enabled = p_gate_on_->load(std::memory_order_relaxed) > 0.5f;
  gp.advanced_multiband = p_gate_mb_->load(std::memory_order_relaxed) > 0.5f;
  gp.threshold_db = p_gate_thresh_->load(std::memory_order_relaxed);
  gp.hysteresis_db = p_gate_hyst_->load(std::memory_order_relaxed);
  gp.range_db = p_gate_range_->load(std::memory_order_relaxed);
  gp.preset = static_cast<core::GatePreset>(static_cast<int>(std::lround(p_gate_preset_->load(std::memory_order_relaxed))));
  gp.hold_ms = p_gate_hold_->load(std::memory_order_relaxed);
  gp.release_ms = p_gate_rel_->load(std::memory_order_relaxed);
  gp.band_reduction_db = p_gate_mb_red_->load(std::memory_order_relaxed);
  for (int b = 0; b < 4; ++b)
    gp.band_threshold_db[static_cast<std::size_t>(b)] = p_gate_mb_t_[static_cast<std::size_t>(b)]->load(std::memory_order_relaxed);
  engine_.noise_gate().set_params(gp);

  // Split & Merge
  core::SplitParams sp{};
  sp.mode = static_cast<core::SplitMode>(static_cast<int>(std::lround(p_split_mode_->load(std::memory_order_relaxed))));
  sp.crossover_hz = p_split_xover_->load(std::memory_order_relaxed);
  engine_.graph().set_split_params(sp);

  core::MergeParams mp{};
  mp.level_a_db = p_merge_lvl_a_->load(std::memory_order_relaxed);
  mp.level_b_db = p_merge_lvl_b_->load(std::memory_order_relaxed);
  mp.pan_a = p_merge_pan_a_->load(std::memory_order_relaxed);
  mp.pan_b = p_merge_pan_b_->load(std::memory_order_relaxed);
  mp.mute_a = p_merge_mute_a_->load(std::memory_order_relaxed) > 0.5f;
  mp.mute_b = p_merge_mute_b_->load(std::memory_order_relaxed) > 0.5f;
  mp.solo_a = p_merge_solo_a_->load(std::memory_order_relaxed) > 0.5f;
  mp.solo_b = p_merge_solo_b_->load(std::memory_order_relaxed) > 0.5f;
  mp.invert_b = p_merge_inv_b_->load(std::memory_order_relaxed) > 0.5f;
  mp.align_delay_a_ms = p_merge_del_a_->load(std::memory_order_relaxed);
  mp.align_delay_b_ms = p_merge_del_b_->load(std::memory_order_relaxed);
  mp.blend = p_merge_blend_->load(std::memory_order_relaxed);
  engine_.graph().set_merge_params(mp);

  // Slots
  for (int p = 0; p < 2; ++p)
  {
    for (int s = 0; s < core::SignalGraph::kMaxBlocksPerPath; ++s)
    {
      const auto& ptrs = slot_ptrs_[static_cast<std::size_t>(p)][static_cast<std::size_t>(s)];
      auto& slot = engine_.graph().slot(p, s);
      slot.enabled = ptrs.enabled->load(std::memory_order_relaxed) > 0.5f;
      slot.kind = (ptrs.kind->load(std::memory_order_relaxed) > 0.5f) ? core::BlockKind::Ir : core::BlockKind::Nam;

      core::NamParams np{};
      np.bypass = ptrs.nam_bypass->load(std::memory_order_relaxed) > 0.5f;
      np.input_gain_db = ptrs.nam_gain->load(std::memory_order_relaxed);
      np.tight_hpf_enabled = ptrs.nam_tight_on->load(std::memory_order_relaxed) > 0.5f;
      np.tight_hpf_hz = ptrs.nam_tight_hz->load(std::memory_order_relaxed);
      np.eq_placement = (ptrs.nam_eq_pos->load(std::memory_order_relaxed) > 0.5f)
                            ? core::EqPlacement::Post
                            : core::EqPlacement::Pre;
      np.bass_db = ptrs.nam_bass->load(std::memory_order_relaxed);
      np.mid_db = ptrs.nam_mid->load(std::memory_order_relaxed);
      np.treble_db = ptrs.nam_treble->load(std::memory_order_relaxed);
      np.output_level_db = ptrs.nam_level->load(std::memory_order_relaxed);
      np.oversampling = index_to_os(static_cast<int>(std::lround(ptrs.nam_os->load(std::memory_order_relaxed))));
      np.quality = static_cast<core::QualityMode>(static_cast<int>(std::lround(ptrs.nam_qual->load(std::memory_order_relaxed))));
      slot.nam.set_params(np);

      core::IrParams ip{};
      ip.bypass = ptrs.ir_bypass->load(std::memory_order_relaxed) > 0.5f;
      ip.hpf_hz = ptrs.ir_hpf->load(std::memory_order_relaxed);
      ip.lpf_hz = ptrs.ir_lpf->load(std::memory_order_relaxed);
      ip.level_db = ptrs.ir_level->load(std::memory_order_relaxed);
      ip.polarity_invert = ptrs.ir_pol->load(std::memory_order_relaxed) > 0.5f;
      ip.delay_ms = ptrs.ir_delay->load(std::memory_order_relaxed);
      ip.mix = ptrs.ir_mix->load(std::memory_order_relaxed);
      slot.ir.set_params(ip);
    }
  }
}

void NamEvoAudioProcessor::drain_pending_swaps() noexcept
{
  PendingIrSwap ir_swap;
  while (ir_swap_queue_.pop(ir_swap))
  {
    engine_.graph().slot(ir_swap.path, ir_swap.slot).ir.set_ir(std::move(ir_swap.ir), true);
  }
}

void NamEvoAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
  juce::ScopedNoDenormals noDenormals;

  const int numSamples = buffer.getNumSamples();
  const int numChannels = buffer.getNumChannels();
  if (numSamples <= 0 || numChannels <= 0)
    return;

  drain_pending_swaps();
  sync_params_to_engine();

  float* ch0 = buffer.getWritePointer(0);
  float* ch1 = numChannels > 1 ? buffer.getWritePointer(1) : nullptr;
  engine_.process(ch0, ch1, ch0, ch1, numSamples);
}

void NamEvoAudioProcessor::load_nam_async(int path, int slot, const juce::String& file_path)
{
  const int p = std::clamp(path, 0, 1);
  const int s = std::clamp(slot, 0, core::SignalGraph::kMaxBlocksPerPath - 1);
  {
    std::lock_guard<std::mutex> lock(state_mutex_);
    slot_asset_paths_[static_cast<std::size_t>(p)][static_cast<std::size_t>(s)] = file_path;
  }

  if (file_path.isEmpty())
    return;

  worker_.enqueue_load_nam(p, s, file_path.toStdString(), [this](LoadedNamResult res)
  {
    if (!res.model)
      return;

    auto& block = engine_.graph().slot(res.path, res.slot).nam;
    const auto os = block.params().oversampling;
    const auto qual = block.params().quality;
    const auto variant = (qual == core::QualityMode::Lite) ? namturbo::Variant::Lite : namturbo::Variant::Full;

    // Try lock-free live swap if a compatible processor is already running;
    // otherwise suspend briefly to initialize the first processor safely.
    bool swapped = false;
    if (block.has_model())
    {
      try
      {
        auto ticket = block.prepare_model_swap(res.model, variant);
        if (ticket)
          swapped = block.commit_model_swap(std::move(ticket));
      }
      catch (...)
      {
        swapped = false;
      }
    }

    if (!swapped)
    {
      const juce::ScopedLock sl(getCallbackLock());
      block.set_model(res.model, os, qual);
    }

    if (res.path == 0 && res.slot == 0)
      engine_.set_fallback_loudness_lufs(res.fallback_loudness_lufs);
  });
}

void NamEvoAudioProcessor::load_ir_async(int path, int slot, const juce::String& file_path)
{
  const int p = std::clamp(path, 0, 1);
  const int s = std::clamp(slot, 0, core::SignalGraph::kMaxBlocksPerPath - 1);
  {
    std::lock_guard<std::mutex> lock(state_mutex_);
    slot_asset_paths_[static_cast<std::size_t>(p)][static_cast<std::size_t>(s)] = file_path;
  }

  if (file_path.isEmpty())
    return;

  const double sr = current_sr_.load(std::memory_order_relaxed);
  worker_.enqueue_load_ir(p, s, file_path.toStdString(), sr, [this](LoadedIrResult res)
  {
    if (!res.prepared_ir)
      return;
    {
      std::lock_guard<std::mutex> lock(state_mutex_);
      slot_ir_waveforms_[static_cast<std::size_t>(res.path)][static_cast<std::size_t>(res.slot)] =
          std::move(res.resampled_samples);
    }
    ir_swap_queue_.push({res.path, res.slot, std::move(res.prepared_ir)});
  });
}

juce::String NamEvoAudioProcessor::slot_asset_path(int path, int slot) const
{
  const int p = std::clamp(path, 0, 1);
  const int s = std::clamp(slot, 0, core::SignalGraph::kMaxBlocksPerPath - 1);
  std::lock_guard<std::mutex> lock(state_mutex_);
  return slot_asset_paths_[static_cast<std::size_t>(p)][static_cast<std::size_t>(s)];
}

void NamEvoAudioProcessor::trigger_auto_phase_align(bool auto_apply)
{
  {
    std::lock_guard<std::mutex> lock(state_mutex_);
    phase_auto_apply_ = auto_apply;
  }
  engine_.graph().phase_capture().arm();
}

core::AlignmentResult NamEvoAudioProcessor::last_phase_result() const
{
  std::lock_guard<std::mutex> lock(state_mutex_);
  return last_phase_result_;
}

void NamEvoAudioProcessor::apply_alignment_to_apvts(const core::AlignmentResult& res)
{
  if (!res.valid)
    return;
  set_param_value(apvts_, "merge_invert_b", res.invert_polarity ? 1.0f : 0.0f);
  set_param_value(apvts_, "merge_delay_a_ms", res.delay_on_b ? 0.0f : res.delay_ms);
  set_param_value(apvts_, "merge_delay_b_ms", res.delay_on_b ? res.delay_ms : 0.0f);
}

void NamEvoAudioProcessor::timerCallback()
{
  engine_.service();

  const int lat = engine_.latency_samples();
  if (lat != last_reported_latency_)
  {
    last_reported_latency_ = lat;
    setLatencySamples(lat);
  }

  // Poll lock-free PhaseCaptureBuffer: when Ready, dispatch cross-correlation to worker thread.
  auto& cap = engine_.graph().phase_capture();
  if (cap.state() == core::PhaseCaptureBuffer::State::Ready)
  {
    std::vector<float> a(cap.buffer_a().begin(), cap.buffer_a().begin() + cap.captured_samples());
    std::vector<float> b(cap.buffer_b().begin(), cap.buffer_b().begin() + cap.captured_samples());
    const double sr = cap.sample_rate();
    cap.reset_to_idle();

    worker_.enqueue_phase_analysis(std::move(a), std::move(b), sr, 5.0f, true, [this](core::AlignmentResult res)
    {
      bool should_apply = false;
      {
        std::lock_guard<std::mutex> lock(state_mutex_);
        last_phase_result_ = res;
        should_apply = phase_auto_apply_;
      }
      if (should_apply && res.valid)
      {
        juce::MessageManager::callAsync([this, res] { apply_alignment_to_apvts(res); });
      }
    });
  }
}

RigPreset NamEvoAudioProcessor::capture_preset(const juce::String& name) const
{
  RigPreset p{};
  p.name = name;
  p.calibration = engine_.calibration_params();
  p.gate = engine_.noise_gate().params();
  p.safety_limiter_enabled = engine_.safety_limiter().enabled();
  p.split = engine_.graph().split_params();
  p.merge = engine_.graph().merge_params();

  for (int path = 0; path < 2; ++path)
  {
    for (int i = 0; i < core::SignalGraph::kMaxBlocksPerPath; ++i)
    {
      const auto& s = engine_.graph().slot(path, i);
      auto& dst = p.slots[static_cast<std::size_t>(path)][static_cast<std::size_t>(i)];
      dst.enabled = s.enabled;
      dst.kind = s.kind;
      dst.asset_path = slot_asset_path(path, i);
      dst.nam = s.nam.params();
      dst.ir = s.ir.params();
    }
  }
  return p;
}

void NamEvoAudioProcessor::apply_preset(const RigPreset& preset)
{
  set_param_value(apvts_, "input_calib_on", preset.calibration.input_calib_enabled ? 1.0f : 0.0f);
  set_param_value(apvts_, "interface_dbu", static_cast<float>(preset.calibration.interface_input_dbu));
  set_param_value(apvts_, "output_norm_on", preset.calibration.output_norm_enabled ? 1.0f : 0.0f);
  set_param_value(apvts_, "target_lufs", static_cast<float>(preset.calibration.target_lufs));
  set_param_value(apvts_, "in_trim_db", preset.calibration.manual_input_trim_db);
  set_param_value(apvts_, "out_trim_db", preset.calibration.manual_output_trim_db);
  set_param_value(apvts_, "safety_limiter", preset.safety_limiter_enabled ? 1.0f : 0.0f);

  set_param_value(apvts_, "gate_on", preset.gate.enabled ? 1.0f : 0.0f);
  set_param_value(apvts_, "gate_multiband", preset.gate.advanced_multiband ? 1.0f : 0.0f);
  set_param_value(apvts_, "gate_thresh_db", preset.gate.threshold_db);
  set_param_value(apvts_, "gate_hyst_db", preset.gate.hysteresis_db);
  set_param_value(apvts_, "gate_range_db", preset.gate.range_db);
  set_param_value(apvts_, "gate_preset", static_cast<float>(static_cast<int>(preset.gate.preset)));
  set_param_value(apvts_, "gate_hold_ms", preset.gate.hold_ms);
  set_param_value(apvts_, "gate_release_ms", preset.gate.release_ms);
  set_param_value(apvts_, "gate_mb_red_db", preset.gate.band_reduction_db);
  for (int b = 0; b < 4; ++b)
    set_param_value(apvts_, "gate_mb_t" + juce::String(b), preset.gate.band_threshold_db[static_cast<std::size_t>(b)]);

  set_param_value(apvts_, "split_mode", static_cast<float>(static_cast<int>(preset.split.mode)));
  set_param_value(apvts_, "split_xover_hz", preset.split.crossover_hz);
  set_param_value(apvts_, "merge_lvl_a", preset.merge.level_a_db);
  set_param_value(apvts_, "merge_lvl_b", preset.merge.level_b_db);
  set_param_value(apvts_, "merge_pan_a", preset.merge.pan_a);
  set_param_value(apvts_, "merge_pan_b", preset.merge.pan_b);
  set_param_value(apvts_, "merge_mute_a", preset.merge.mute_a ? 1.0f : 0.0f);
  set_param_value(apvts_, "merge_mute_b", preset.merge.mute_b ? 1.0f : 0.0f);
  set_param_value(apvts_, "merge_solo_a", preset.merge.solo_a ? 1.0f : 0.0f);
  set_param_value(apvts_, "merge_solo_b", preset.merge.solo_b ? 1.0f : 0.0f);
  set_param_value(apvts_, "merge_invert_b", preset.merge.invert_b ? 1.0f : 0.0f);
  set_param_value(apvts_, "merge_delay_a_ms", preset.merge.align_delay_a_ms);
  set_param_value(apvts_, "merge_delay_b_ms", preset.merge.align_delay_b_ms);
  set_param_value(apvts_, "merge_blend", preset.merge.blend);

  for (int path = 0; path < 2; ++path)
  {
    for (int s = 0; s < core::SignalGraph::kMaxBlocksPerPath; ++s)
    {
      const auto& st = preset.slots[static_cast<std::size_t>(path)][static_cast<std::size_t>(s)];
      set_param_value(apvts_, slot_param_id(path, s, "en"), st.enabled ? 1.0f : 0.0f);
      set_param_value(apvts_, slot_param_id(path, s, "kind"), (st.kind == core::BlockKind::Ir) ? 1.0f : 0.0f);

      set_param_value(apvts_, slot_param_id(path, s, "nam_byp"), st.nam.bypass ? 1.0f : 0.0f);
      set_param_value(apvts_, slot_param_id(path, s, "nam_gain"), st.nam.input_gain_db);
      set_param_value(apvts_, slot_param_id(path, s, "nam_tight_on"), st.nam.tight_hpf_enabled ? 1.0f : 0.0f);
      set_param_value(apvts_, slot_param_id(path, s, "nam_tight_hz"), st.nam.tight_hpf_hz);
      set_param_value(apvts_, slot_param_id(path, s, "nam_eq_pos"), (st.nam.eq_placement == core::EqPlacement::Post) ? 1.0f : 0.0f);
      set_param_value(apvts_, slot_param_id(path, s, "nam_bass"), st.nam.bass_db);
      set_param_value(apvts_, slot_param_id(path, s, "nam_mid"), st.nam.mid_db);
      set_param_value(apvts_, slot_param_id(path, s, "nam_treble"), st.nam.treble_db);
      set_param_value(apvts_, slot_param_id(path, s, "nam_lvl"), st.nam.output_level_db);
      set_param_value(apvts_, slot_param_id(path, s, "nam_os"), static_cast<float>(os_to_index(st.nam.oversampling)));
      set_param_value(apvts_, slot_param_id(path, s, "nam_qual"), static_cast<float>(static_cast<int>(st.nam.quality)));

      set_param_value(apvts_, slot_param_id(path, s, "ir_byp"), st.ir.bypass ? 1.0f : 0.0f);
      set_param_value(apvts_, slot_param_id(path, s, "ir_hpf"), st.ir.hpf_hz);
      set_param_value(apvts_, slot_param_id(path, s, "ir_lpf"), st.ir.lpf_hz);
      set_param_value(apvts_, slot_param_id(path, s, "ir_lvl"), st.ir.level_db);
      set_param_value(apvts_, slot_param_id(path, s, "ir_pol"), st.ir.polarity_invert ? 1.0f : 0.0f);
      set_param_value(apvts_, slot_param_id(path, s, "ir_del"), st.ir.delay_ms);
      set_param_value(apvts_, slot_param_id(path, s, "ir_mix"), st.ir.mix);

      if (st.asset_path.isNotEmpty())
      {
        if (st.kind == core::BlockKind::Nam)
          load_nam_async(path, s, st.asset_path);
        else
          load_ir_async(path, s, st.asset_path);
      }
    }
  }

  sync_params_to_engine();
}

void NamEvoAudioProcessor::apply_template(RigTemplate tmpl)
{
  apply_preset(PresetManager::make_template(tmpl));
}

void NamEvoAudioProcessor::set_active_ab(int ab_index)
{
  const int next = std::clamp(ab_index, 0, 1);
  if (next == active_ab_)
    return;
  ab_snapshots_[static_cast<std::size_t>(active_ab_)] = capture_preset(active_ab_ == 0 ? "A" : "B");
  active_ab_ = next;
  apply_preset(ab_snapshots_[static_cast<std::size_t>(active_ab_)]);
}

juce::AudioProcessorEditor* NamEvoAudioProcessor::createEditor()
{
  return new NamEvoAudioProcessorEditor(*this);
}

void NamEvoAudioProcessor::getStateInformation(juce::MemoryBlock& destData)
{
  const auto preset = capture_preset("DAW State");
  const auto json = PresetManager::to_json(preset, &library_);
  const auto utf8 = json.toRawUTF8();
  destData.replaceAll(utf8, std::strlen(utf8));
}

void NamEvoAudioProcessor::setStateInformation(const void* data, int sizeInBytes)
{
  if (!data || sizeInBytes <= 0)
    return;
  const juce::String json(static_cast<const char*>(data), static_cast<std::size_t>(sizeInBytes));
  RigPreset loaded;
  if (PresetManager::from_json(json, loaded, &library_))
    apply_preset(loaded);
}
} // namespace namevo::plugin

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
  return new namevo::plugin::NamEvoAudioProcessor();
}
