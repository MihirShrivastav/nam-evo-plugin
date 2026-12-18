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

  // Global input/output active (1 = On/Unmuted, 0 = Off/Muted), calibration, normalization, and safety limiter.
  add_bool("input_mute", "Input On", true);
  add_bool("output_mute", "Output On", true);
  add_bool("input_calib_on", "Input Calibration", true);
  add_float("interface_dbu", "Interface Input dBu", 6.0f, 24.0f, 12.5f);
  add_bool("output_norm_on", "Output Normalization", true);
  add_float("target_lufs", "Target LUFS", -24.0f, -8.0f, -18.0f);
  add_float("in_trim_db", "Input Trim", -24.0f, 24.0f, 0.0f);
  add_float("in_trim_r_db", "Input Trim R", -24.0f, 24.0f, 0.0f);
  add_bool("in_trim_link", "Input Trim Link", true);
  add_float("out_trim_db", "Output Trim", -24.0f, 24.0f, 0.0f);
  add_bool("safety_limiter", "Safety Limiter", true);
  add_float("limiter_ceiling_db", "Limiter Ceiling", -12.0f, 0.0f, -0.3f);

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

  // Stereo Input & Multi-Split / Merge.
  add_bool("stereo_input", "Stereo Input", false);
  add_choice("split_mode", "Split Mode", {"Series", "Y-Split", "Stereo L/R", "Crossover"}, 0);
  add_float("split_xover_hz", "Crossover Freq", 60.0f, 2000.0f, 250.0f, 0.4f);
  params.push_back(std::make_unique<juce::AudioParameterInt>(juce::ParameterID{"split_col", 1}, "Split Column", 0, core::SignalGraph::kMaxCols - 1, 0));
  params.push_back(std::make_unique<juce::AudioParameterInt>(juce::ParameterID{"merge_col", 1}, "Merge Column", 1, core::SignalGraph::kMaxCols, core::SignalGraph::kMaxCols));
  for (int i = 1; i <= 2; ++i)
  {
    const juce::String spfx = "split" + juce::String(i) + "_";
    add_bool(spfx + "en", "Split " + juce::String(i + 1) + " Enabled", false);
    add_choice(spfx + "mode", "Split " + juce::String(i + 1) + " Mode", {"Y-Split", "Crossover"}, 0);
    params.push_back(std::make_unique<juce::AudioParameterInt>(juce::ParameterID{spfx + "sc", 1}, "Split " + juce::String(i + 1) + " Start", 0, core::SignalGraph::kMaxCols - 1, 2 * i));
    params.push_back(std::make_unique<juce::AudioParameterInt>(juce::ParameterID{spfx + "mc", 1}, "Split " + juce::String(i + 1) + " Merge", 1, core::SignalGraph::kMaxCols, std::min(core::SignalGraph::kMaxCols, 2 * i + 1)));
  }
  for (int i = 0; i < 2; ++i)
  {
    const juce::String spfx = "st_split" + juce::String(i) + "_";
    add_bool(spfx + "en", "Stereo Split " + juce::String(i == 0 ? "L" : "R") + " Enabled", false);
    add_choice(spfx + "mode", "Stereo Split " + juce::String(i == 0 ? "L" : "R") + " Mode", {"Y-Split", "Crossover"}, 0);
    params.push_back(std::make_unique<juce::AudioParameterInt>(juce::ParameterID{spfx + "sc", 1}, "Stereo Split " + juce::String(i == 0 ? "L" : "R") + " Start", 0, core::SignalGraph::kMaxCols - 1, 1));
    params.push_back(std::make_unique<juce::AudioParameterInt>(juce::ParameterID{spfx + "mc", 1}, "Stereo Split " + juce::String(i == 0 ? "L" : "R") + " Merge", 1, core::SignalGraph::kMaxCols, 2));
  }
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

  // Stereo Output Mixer & Metering Mode.
  add_float("st_out_lvl_l", "Stereo Output L Level", -24.0f, 24.0f, 0.0f);
  add_float("st_out_lvl_r", "Stereo Output R Level", -24.0f, 24.0f, 0.0f);
  add_bool("st_out_mute_l", "Stereo Output L Mute", false);
  add_bool("st_out_mute_r", "Stereo Output R Mute", false);
  add_bool("st_out_solo_l", "Stereo Output L Solo", false);
  add_bool("st_out_solo_r", "Stereo Output R Solo", false);
  add_float("st_out_width", "Stereo Output Width", 0.0f, 1.5f, 1.0f);
  add_bool("st_out_inv_r", "Stereo Output R Invert", false);
  add_choice("meter_mode", "Meter Mode", {"LUFS", "dB"}, 0);

  // 4 Rows x 6 Slots (0: Mono/L A, 1: Mono B / R A, 2: Stereo L Split B, 3: Stereo R Split B).
  for (int p = 0; p < core::SignalGraph::kMaxRows; ++p)
  {
    for (int s = 0; s < core::SignalGraph::kMaxBlocksPerPath; ++s)
    {
      const bool def_enabled = (p == 0 && s <= 1);
      const int def_kind = (s == 1) ? 1 : 0; // slot 0 = NAM, slot 1 = IR
      const juce::String pfx = "P" + juce::String(p + 1) + " S" + juce::String(s + 1) + " ";

      add_bool(slot_param_id(p, s, "en"), pfx + "Enabled", def_enabled);
      add_choice(slot_param_id(p, s, "kind"), pfx + "Type", {"NAM", "IR", "Gate"}, def_kind);

      add_bool(slot_param_id(p, s, "nam_byp"), pfx + "NAM Power", true);
      add_float(slot_param_id(p, s, "nam_gain"), pfx + "NAM Gain", -24.0f, 24.0f, 0.0f);
      add_bool(slot_param_id(p, s, "nam_tight_on"), pfx + "NAM Tight", false);
      add_float(slot_param_id(p, s, "nam_tight_hz"), pfx + "NAM Tight Hz", 20.0f, 200.0f, 80.0f, 0.5f);
      add_choice(slot_param_id(p, s, "nam_eq_pos"), pfx + "NAM EQ Pos", {"Pre", "Post"}, 1);
      add_float(slot_param_id(p, s, "nam_bass"), pfx + "NAM Bass", -12.0f, 12.0f, 0.0f);
      add_float(slot_param_id(p, s, "nam_mid"), pfx + "NAM Mid", -12.0f, 12.0f, 0.0f);
      add_float(slot_param_id(p, s, "nam_treble"), pfx + "NAM Treble", -12.0f, 12.0f, 0.0f);
      add_float(slot_param_id(p, s, "nam_lvl"), pfx + "NAM Level", -24.0f, 24.0f, 0.0f);
      add_bool(slot_param_id(p, s, "nam_mute"), pfx + "NAM Output", true);
      add_choice(slot_param_id(p, s, "nam_os"), pfx + "NAM Oversampling", {"1x", "2x", "4x"}, 0);
      add_choice(slot_param_id(p, s, "nam_qual"), pfx + "NAM Quality", {"Full", "Lite", "Auto"}, 0);

      add_bool(slot_param_id(p, s, "ir_byp"), pfx + "IR Power", true);
      add_float(slot_param_id(p, s, "ir_hpf"), pfx + "IR Low Cut", 20.0f, 500.0f, 20.0f, 0.4f);
      add_float(slot_param_id(p, s, "ir_lpf"), pfx + "IR High Cut", 2000.0f, 20000.0f, 20000.0f, 0.4f);
      add_float(slot_param_id(p, s, "ir_lvl"), pfx + "IR Level", -24.0f, 24.0f, 0.0f);
      add_bool(slot_param_id(p, s, "ir_mute"), pfx + "IR Output", true);
      add_bool(slot_param_id(p, s, "ir_pol"), pfx + "IR Phase Invert", false);
      add_float(slot_param_id(p, s, "ir_del"), pfx + "IR Delay", 0.0f, 5.0f, 0.0f);
      add_float(slot_param_id(p, s, "ir_mix"), pfx + "IR Mix", 0.0f, 1.0f, 1.0f);

      add_bool(slot_param_id(p, s, "gate_byp"), pfx + "Gate Power", true);
      add_bool(slot_param_id(p, s, "gate_mb"), pfx + "Gate Multiband", false);
      add_choice(slot_param_id(p, s, "gate_preset"), pfx + "Gate Preset", {"Tight", "Natural", "Custom"}, 0);
      add_bool(slot_param_id(p, s, "gate_raw_key"), pfx + "Gate Raw DI Key", true);
      add_float(slot_param_id(p, s, "gate_thresh"), pfx + "Gate Threshold", -90.0f, -10.0f, -55.0f);
      add_float(slot_param_id(p, s, "gate_hyst"), pfx + "Gate Hysteresis", 0.0f, 18.0f, 3.0f);
      add_float(slot_param_id(p, s, "gate_range"), pfx + "Gate Range", -120.0f, 0.0f, -120.0f);
      add_float(slot_param_id(p, s, "gate_hold"), pfx + "Gate Hold", 0.0f, 500.0f, 15.0f);
      add_float(slot_param_id(p, s, "gate_rel"), pfx + "Gate Release", 5.0f, 1000.0f, 35.0f, 0.5f);
      add_float(slot_param_id(p, s, "gate_mb_red"), pfx + "Gate MB Reduction", -60.0f, 0.0f, -36.0f);
      add_float(slot_param_id(p, s, "gate_mb_t0"), pfx + "Gate Band 1", -85.0f, -15.0f, -60.0f);
      add_float(slot_param_id(p, s, "gate_mb_t1"), pfx + "Gate Band 2", -85.0f, -15.0f, -65.0f);
      add_float(slot_param_id(p, s, "gate_mb_t2"), pfx + "Gate Band 3", -85.0f, -15.0f, -60.0f);
      add_float(slot_param_id(p, s, "gate_mb_t3"), pfx + "Gate Band 4", -85.0f, -15.0f, -55.0f);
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

  // Load persisted local library config, T3K auth state, and ensure default preset folders on background worker.
  worker_.enqueue_task([this] {
    library_.load_config();
    t3k_.load_persisted_state();
    PresetManager::ensure_default_folders();
  });
  startTimerHz(60);
}

NamEvoAudioProcessor::~NamEvoAudioProcessor()
{
  stopTimer();
  worker_.stop();
}

void NamEvoAudioProcessor::cache_param_pointers()
{
  p_in_mute_ = apvts_.getRawParameterValue("input_mute");
  p_out_mute_ = apvts_.getRawParameterValue("output_mute");
  p_in_calib_on_ = apvts_.getRawParameterValue("input_calib_on");
  p_iface_dbu_ = apvts_.getRawParameterValue("interface_dbu");
  p_out_norm_on_ = apvts_.getRawParameterValue("output_norm_on");
  p_target_lufs_ = apvts_.getRawParameterValue("target_lufs");
  p_in_trim_ = apvts_.getRawParameterValue("in_trim_db");
  p_in_trim_r_ = apvts_.getRawParameterValue("in_trim_r_db");
  p_in_trim_link_ = apvts_.getRawParameterValue("in_trim_link");
  p_out_trim_ = apvts_.getRawParameterValue("out_trim_db");
  p_limiter_on_ = apvts_.getRawParameterValue("safety_limiter");
  p_limiter_ceil_ = apvts_.getRawParameterValue("limiter_ceiling_db");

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

  p_stereo_input_ = apvts_.getRawParameterValue("stereo_input");
  p_split_mode_ = apvts_.getRawParameterValue("split_mode");
  p_split_xover_ = apvts_.getRawParameterValue("split_xover_hz");
  p_split_col_ = apvts_.getRawParameterValue("split_col");
  p_merge_col_ = apvts_.getRawParameterValue("merge_col");
  for (int i = 0; i < 2; ++i)
  {
    const juce::String spfx = "split" + juce::String(i + 1) + "_";
    p_extra_splits_[static_cast<std::size_t>(i)].en = apvts_.getRawParameterValue(spfx + "en");
    p_extra_splits_[static_cast<std::size_t>(i)].mode = apvts_.getRawParameterValue(spfx + "mode");
    p_extra_splits_[static_cast<std::size_t>(i)].sc = apvts_.getRawParameterValue(spfx + "sc");
    p_extra_splits_[static_cast<std::size_t>(i)].mc = apvts_.getRawParameterValue(spfx + "mc");
  }
  for (int i = 0; i < 2; ++i)
  {
    const juce::String spfx = "st_split" + juce::String(i) + "_";
    p_stereo_splits_[static_cast<std::size_t>(i)].en = apvts_.getRawParameterValue(spfx + "en");
    p_stereo_splits_[static_cast<std::size_t>(i)].mode = apvts_.getRawParameterValue(spfx + "mode");
    p_stereo_splits_[static_cast<std::size_t>(i)].sc = apvts_.getRawParameterValue(spfx + "sc");
    p_stereo_splits_[static_cast<std::size_t>(i)].mc = apvts_.getRawParameterValue(spfx + "mc");
  }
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

  p_st_out_lvl_l_ = apvts_.getRawParameterValue("st_out_lvl_l");
  p_st_out_lvl_r_ = apvts_.getRawParameterValue("st_out_lvl_r");
  p_st_out_mute_l_ = apvts_.getRawParameterValue("st_out_mute_l");
  p_st_out_mute_r_ = apvts_.getRawParameterValue("st_out_mute_r");
  p_st_out_solo_l_ = apvts_.getRawParameterValue("st_out_solo_l");
  p_st_out_solo_r_ = apvts_.getRawParameterValue("st_out_solo_r");
  p_st_out_width_ = apvts_.getRawParameterValue("st_out_width");
  p_st_out_inv_r_ = apvts_.getRawParameterValue("st_out_inv_r");

  for (int p = 0; p < core::SignalGraph::kMaxRows; ++p)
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
      sp.nam_mute = apvts_.getRawParameterValue(slot_param_id(p, s, "nam_mute"));
      sp.nam_os = apvts_.getRawParameterValue(slot_param_id(p, s, "nam_os"));
      sp.nam_qual = apvts_.getRawParameterValue(slot_param_id(p, s, "nam_qual"));

      sp.ir_bypass = apvts_.getRawParameterValue(slot_param_id(p, s, "ir_byp"));
      sp.ir_hpf = apvts_.getRawParameterValue(slot_param_id(p, s, "ir_hpf"));
      sp.ir_lpf = apvts_.getRawParameterValue(slot_param_id(p, s, "ir_lpf"));
      sp.ir_level = apvts_.getRawParameterValue(slot_param_id(p, s, "ir_lvl"));
      sp.ir_mute = apvts_.getRawParameterValue(slot_param_id(p, s, "ir_mute"));
      sp.ir_pol = apvts_.getRawParameterValue(slot_param_id(p, s, "ir_pol"));
      sp.ir_delay = apvts_.getRawParameterValue(slot_param_id(p, s, "ir_del"));
      sp.ir_mix = apvts_.getRawParameterValue(slot_param_id(p, s, "ir_mix"));

      sp.gate_bypass = apvts_.getRawParameterValue(slot_param_id(p, s, "gate_byp"));
      sp.gate_mb = apvts_.getRawParameterValue(slot_param_id(p, s, "gate_mb"));
      sp.gate_preset = apvts_.getRawParameterValue(slot_param_id(p, s, "gate_preset"));
      sp.gate_raw_key = apvts_.getRawParameterValue(slot_param_id(p, s, "gate_raw_key"));
      sp.gate_thresh = apvts_.getRawParameterValue(slot_param_id(p, s, "gate_thresh"));
      sp.gate_hyst = apvts_.getRawParameterValue(slot_param_id(p, s, "gate_hyst"));
      sp.gate_range = apvts_.getRawParameterValue(slot_param_id(p, s, "gate_range"));
      sp.gate_hold = apvts_.getRawParameterValue(slot_param_id(p, s, "gate_hold"));
      sp.gate_rel = apvts_.getRawParameterValue(slot_param_id(p, s, "gate_rel"));
      sp.gate_mb_red = apvts_.getRawParameterValue(slot_param_id(p, s, "gate_mb_red"));
      sp.gate_mb_t[0] = apvts_.getRawParameterValue(slot_param_id(p, s, "gate_mb_t0"));
      sp.gate_mb_t[1] = apvts_.getRawParameterValue(slot_param_id(p, s, "gate_mb_t1"));
      sp.gate_mb_t[2] = apvts_.getRawParameterValue(slot_param_id(p, s, "gate_mb_t2"));
      sp.gate_mb_t[3] = apvts_.getRawParameterValue(slot_param_id(p, s, "gate_mb_t3"));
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
  const bool st_in = (p_stereo_input_->load(std::memory_order_relaxed) > 0.5f) ||
                     (static_cast<int>(std::lround(p_split_mode_->load(std::memory_order_relaxed))) == 2);
  cp.manual_input_trim_db = p_in_trim_->load(std::memory_order_relaxed);
  cp.manual_input_trim_r_db = p_in_trim_r_->load(std::memory_order_relaxed);
  cp.input_trim_linked = !st_in || (p_in_trim_link_->load(std::memory_order_relaxed) > 0.5f);
  cp.manual_output_trim_db = p_out_trim_->load(std::memory_order_relaxed);
  engine_.set_calibration_params(cp);

  core::StereoOutputParams so{};
  so.enabled = (p_stereo_input_->load(std::memory_order_relaxed) > 0.5f) ||
               (static_cast<int>(std::lround(p_split_mode_->load(std::memory_order_relaxed))) == 2);
  so.level_l_db = p_st_out_lvl_l_->load(std::memory_order_relaxed);
  so.level_r_db = p_st_out_lvl_r_->load(std::memory_order_relaxed);
  so.mute_l = p_st_out_mute_l_->load(std::memory_order_relaxed) > 0.5f;
  so.mute_r = p_st_out_mute_r_->load(std::memory_order_relaxed) > 0.5f;
  so.solo_l = p_st_out_solo_l_->load(std::memory_order_relaxed) > 0.5f;
  so.solo_r = p_st_out_solo_r_->load(std::memory_order_relaxed) > 0.5f;
  so.width = p_st_out_width_->load(std::memory_order_relaxed);
  so.invert_r = p_st_out_inv_r_->load(std::memory_order_relaxed) > 0.5f;
  engine_.set_stereo_output_params(so);
  engine_.safety_limiter().set_enabled(p_limiter_on_->load(std::memory_order_relaxed) > 0.5f);
  engine_.safety_limiter().set_ceiling_db(p_limiter_ceil_->load(std::memory_order_relaxed));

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

  // Stereo Input & Multi-Split / Merge
  const bool stereo_in = p_stereo_input_->load(std::memory_order_relaxed) > 0.5f;
  core::SplitParams sp{};
  sp.mode = static_cast<core::SplitMode>(static_cast<int>(std::lround(p_split_mode_->load(std::memory_order_relaxed))));
  sp.crossover_hz = p_split_xover_->load(std::memory_order_relaxed);
  sp.split_col = static_cast<int>(std::lround(p_split_col_->load(std::memory_order_relaxed)));
  sp.merge_col = static_cast<int>(std::lround(p_merge_col_->load(std::memory_order_relaxed)));
  engine_.graph().set_split_params(sp);
  engine_.graph().set_stereo_input(stereo_in || sp.mode == core::SplitMode::StereoLR);

  for (int i = 0; i < 2; ++i)
  {
    const auto& ep = p_extra_splits_[static_cast<std::size_t>(i)];
    core::SplitSegment seg{};
    seg.enabled = ep.en->load(std::memory_order_relaxed) > 0.5f;
    seg.mode = (ep.mode->load(std::memory_order_relaxed) > 0.5f) ? core::SplitMode::Crossover : core::SplitMode::Y;
    seg.split_col = static_cast<int>(std::lround(ep.sc->load(std::memory_order_relaxed)));
    seg.merge_col = static_cast<int>(std::lround(ep.mc->load(std::memory_order_relaxed)));
    seg.crossover_hz = sp.crossover_hz;
    engine_.graph().set_split_segment(i + 1, seg);
  }
  for (int i = 0; i < 2; ++i)
  {
    const auto& ep = p_stereo_splits_[static_cast<std::size_t>(i)];
    core::SplitSegment seg{};
    seg.enabled = ep.en->load(std::memory_order_relaxed) > 0.5f;
    seg.mode = (ep.mode->load(std::memory_order_relaxed) > 0.5f) ? core::SplitMode::Crossover : core::SplitMode::Y;
    seg.split_col = static_cast<int>(std::lround(ep.sc->load(std::memory_order_relaxed)));
    seg.merge_col = static_cast<int>(std::lround(ep.mc->load(std::memory_order_relaxed)));
    seg.crossover_hz = sp.crossover_hz;
    engine_.graph().set_stereo_lane_split(i, seg);
  }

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
  for (int p = 0; p < core::SignalGraph::kMaxRows; ++p)
  {
    for (int s = 0; s < core::SignalGraph::kMaxBlocksPerPath; ++s)
    {
      const auto& ptrs = slot_ptrs_[static_cast<std::size_t>(p)][static_cast<std::size_t>(s)];
      auto& slot = engine_.graph().slot(p, s);
      slot.enabled = ptrs.enabled->load(std::memory_order_relaxed) > 0.5f;
      const int kind_idx = static_cast<int>(std::lround(ptrs.kind->load(std::memory_order_relaxed)));
      slot.kind = (kind_idx == 1) ? core::BlockKind::Ir
                                  : ((kind_idx == 2) ? core::BlockKind::Gate : core::BlockKind::Nam);

      core::NamParams np{};
      np.bypass = ptrs.nam_bypass->load(std::memory_order_relaxed) < 0.5f;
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
      np.mute = ptrs.nam_mute->load(std::memory_order_relaxed) < 0.5f;
      np.oversampling = index_to_os(static_cast<int>(std::lround(ptrs.nam_os->load(std::memory_order_relaxed))));
      np.quality = static_cast<core::QualityMode>(static_cast<int>(std::lround(ptrs.nam_qual->load(std::memory_order_relaxed))));
      slot.nam.set_params(np);

      core::IrParams ip{};
      ip.bypass = ptrs.ir_bypass->load(std::memory_order_relaxed) < 0.5f;
      ip.hpf_hz = ptrs.ir_hpf->load(std::memory_order_relaxed);
      ip.lpf_hz = ptrs.ir_lpf->load(std::memory_order_relaxed);
      ip.level_db = ptrs.ir_level->load(std::memory_order_relaxed);
      ip.mute = ptrs.ir_mute->load(std::memory_order_relaxed) < 0.5f;
      ip.polarity_invert = ptrs.ir_pol->load(std::memory_order_relaxed) > 0.5f;
      ip.delay_ms = ptrs.ir_delay->load(std::memory_order_relaxed);
      ip.mix = ptrs.ir_mix->load(std::memory_order_relaxed);
      slot.ir.set_params(ip);

      core::NoiseGateParams sgp{};
      sgp.enabled = ptrs.gate_bypass->load(std::memory_order_relaxed) > 0.5f;
      sgp.advanced_multiband = ptrs.gate_mb->load(std::memory_order_relaxed) > 0.5f;
      sgp.preset = static_cast<core::GatePreset>(static_cast<int>(std::lround(ptrs.gate_preset->load(std::memory_order_relaxed))));
      sgp.threshold_db = ptrs.gate_thresh->load(std::memory_order_relaxed);
      sgp.hysteresis_db = ptrs.gate_hyst->load(std::memory_order_relaxed);
      sgp.range_db = ptrs.gate_range->load(std::memory_order_relaxed);
      sgp.hold_ms = ptrs.gate_hold->load(std::memory_order_relaxed);
      sgp.release_ms = ptrs.gate_rel->load(std::memory_order_relaxed);
      sgp.band_reduction_db = ptrs.gate_mb_red->load(std::memory_order_relaxed);
      for (int b = 0; b < 4; ++b)
        sgp.band_threshold_db[static_cast<std::size_t>(b)] = ptrs.gate_mb_t[static_cast<std::size_t>(b)]->load(std::memory_order_relaxed);
      slot.gate_raw_di_key = ptrs.gate_raw_key->load(std::memory_order_relaxed) > 0.5f;
      slot.gate.set_params(sgp);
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

void NamEvoAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages)
{
  juce::ScopedNoDenormals noDenormals;

  midi_mapper_.process_midi_audio_thread(midiMessages);

  const int numSamples = buffer.getNumSamples();
  const int numChannels = buffer.getNumChannels();
  if (numSamples <= 0 || numChannels <= 0)
    return;

  // Guarantee exact +0.0f digital silence on unconnected channels or when Input is OFF (muted).
  const bool muted = p_in_mute_->load(std::memory_order_relaxed) < 0.5f;
  const int numInputChannels = muted ? 0 : getTotalNumInputChannels();
  for (int ch = numInputChannels; ch < numChannels; ++ch)
    buffer.clear(ch, 0, numSamples);

  drain_pending_swaps();
  sync_params_to_engine();

  float* ch0 = buffer.getWritePointer(0);
  float* ch1 = numChannels > 1 ? buffer.getWritePointer(1) : nullptr;
  engine_.process(ch0, ch1, ch0, ch1, numSamples);

  if (p_out_mute_->load(std::memory_order_relaxed) < 0.5f)
  {
    for (int ch = 0; ch < numChannels; ++ch)
      buffer.clear(ch, 0, numSamples);
  }
}

void NamEvoAudioProcessor::load_nam_async(int path, int slot, const juce::String& file_path)
{
  const int p = std::clamp(path, 0, core::SignalGraph::kMaxRows - 1);
  const int s = std::clamp(slot, 0, core::SignalGraph::kMaxBlocksPerPath - 1);
  {
    std::lock_guard<std::mutex> lock(state_mutex_);
    slot_asset_paths_[static_cast<std::size_t>(p)][static_cast<std::size_t>(s)] = file_path;
  }

  if (file_path.isEmpty())
    return;

  worker_.enqueue_load_nam(p, s, file_path.toStdString(), [this, file_path](LoadedNamResult res)
  {
    if (!res.model)
    {
      std::lock_guard<std::mutex> lock(state_mutex_);
      if (slot_asset_paths_[static_cast<std::size_t>(res.path)][static_cast<std::size_t>(res.slot)] == file_path)
        slot_asset_paths_[static_cast<std::size_t>(res.path)][static_cast<std::size_t>(res.slot)].clear();
      const auto fname = juce::File(file_path).getFileNameWithoutExtension();
      if (res.unsupported_arch)
        pending_toast_ = "\"" + fname + "\" is not supported - NAM Evo supports NAM A2, Linear, and Sequential captures.";
      else if (!res.error.empty())
        pending_toast_ = "Could not load \"" + fname + "\": " + juce::String(res.error);
      return;
    }

    auto& block = engine_.graph().slot(res.path, res.slot).nam;
    const auto qual = block.desired_quality();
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
      block.set_model(res.model, block.desired_oversampling(), block.desired_quality());
    }

    // Update fallback loudness safely under audio callback lock if this is the primary NAM block on Path 0.
    if (res.path == 0)
    {
      const juce::ScopedLock sl(getCallbackLock());
      int primary_slot = -1;
      for (int i = 0; i < core::SignalGraph::kMaxBlocksPerPath; ++i)
      {
        const auto& s = engine_.graph().slot(0, i);
        if (s.enabled && s.kind == core::BlockKind::Nam && s.nam.has_model())
        {
          primary_slot = i;
          break;
        }
      }
      if (primary_slot == res.slot)
        engine_.set_fallback_loudness_lufs(res.fallback_loudness_lufs);
    }
  });
}

void NamEvoAudioProcessor::load_ir_async(int path, int slot, const juce::String& file_path)
{
  const int p = std::clamp(path, 0, core::SignalGraph::kMaxRows - 1);
  const int s = std::clamp(slot, 0, core::SignalGraph::kMaxBlocksPerPath - 1);
  {
    std::lock_guard<std::mutex> lock(state_mutex_);
    slot_asset_paths_[static_cast<std::size_t>(p)][static_cast<std::size_t>(s)] = file_path;
  }

  if (file_path.isEmpty())
    return;

  const double sr = current_sr_.load(std::memory_order_relaxed);
  worker_.enqueue_load_ir(p, s, file_path.toStdString(), sr, [this, file_path](LoadedIrResult res)
  {
    if (!res.prepared_ir)
    {
      std::lock_guard<std::mutex> lock(state_mutex_);
      if (slot_asset_paths_[static_cast<std::size_t>(res.path)][static_cast<std::size_t>(res.slot)] == file_path)
        slot_asset_paths_[static_cast<std::size_t>(res.path)][static_cast<std::size_t>(res.slot)].clear();
      return;
    }
    {
      std::lock_guard<std::mutex> lock(state_mutex_);
      slot_ir_waveforms_[static_cast<std::size_t>(res.path)][static_cast<std::size_t>(res.slot)] =
          std::move(res.resampled_samples);
    }
    ir_swap_queue_.push({res.path, res.slot, std::move(res.prepared_ir)});
  });
}

void NamEvoAudioProcessor::clear_slot_asset(int path, int slot)
{
  const int p = std::clamp(path, 0, core::SignalGraph::kMaxRows - 1);
  const int s = std::clamp(slot, 0, core::SignalGraph::kMaxBlocksPerPath - 1);
  {
    std::lock_guard<std::mutex> lock(state_mutex_);
    slot_asset_paths_[static_cast<std::size_t>(p)][static_cast<std::size_t>(s)].clear();
    slot_ir_waveforms_[static_cast<std::size_t>(p)][static_cast<std::size_t>(s)].clear();
  }
  const juce::ScopedLock sl(getCallbackLock());
  engine_.graph().slot(p, s).nam.clear_model();
  engine_.graph().slot(p, s).ir.clear_ir();
}

juce::String NamEvoAudioProcessor::slot_asset_path(int path, int slot) const
{
  const int p = std::clamp(path, 0, core::SignalGraph::kMaxRows - 1);
  const int s = std::clamp(slot, 0, core::SignalGraph::kMaxBlocksPerPath - 1);
  std::lock_guard<std::mutex> lock(state_mutex_);
  return slot_asset_paths_[static_cast<std::size_t>(p)][static_cast<std::size_t>(s)];
}

void NamEvoAudioProcessor::move_or_swap_slot(int from_row, int from_col, int to_row, int to_col)
{
  const int fr = std::clamp(from_row, 0, core::SignalGraph::kMaxRows - 1);
  const int fc = std::clamp(from_col, 0, core::SignalGraph::kMaxCols - 1);
  const int tr = std::clamp(to_row, 0, core::SignalGraph::kMaxRows - 1);
  const int tc = std::clamp(to_col, 0, core::SignalGraph::kMaxCols - 1);
  if (fr == tr && fc == tc)
    return;

  // Swap all per-slot APVTS parameters cleanly.
  constexpr const char* kSuffixes[] = {
    "en", "kind",
    "nam_byp", "nam_gain", "nam_tight_on", "nam_tight_hz", "nam_eq_pos",
    "nam_bass", "nam_mid", "nam_treble", "nam_lvl", "nam_mute", "nam_os", "nam_qual",
    "ir_byp", "ir_hpf", "ir_lpf", "ir_lvl", "ir_mute", "ir_pol", "ir_del", "ir_mix",
    "gate_byp", "gate_mb", "gate_preset", "gate_raw_key",
    "gate_thresh", "gate_hyst", "gate_range", "gate_hold", "gate_rel",
    "gate_mb_red", "gate_mb_t0", "gate_mb_t1", "gate_mb_t2", "gate_mb_t3"
  };

  for (const char* suf : kSuffixes)
  {
    auto* pa = apvts_.getParameter(slot_param_id(fr, fc, suf));
    auto* pb = apvts_.getParameter(slot_param_id(tr, tc, suf));
    if (pa && pb)
    {
      const float va = pa->getValue();
      const float vb = pb->getValue();
      pa->setValueNotifyingHost(vb);
      pb->setValueNotifyingHost(va);
    }
  }

  // Swap stored asset paths & IR waveforms and reload/clear engines cleanly.
  juce::String path_a, path_b;
  {
    std::lock_guard<std::mutex> lock(state_mutex_);
    std::swap(slot_asset_paths_[static_cast<std::size_t>(fr)][static_cast<std::size_t>(fc)],
              slot_asset_paths_[static_cast<std::size_t>(tr)][static_cast<std::size_t>(tc)]);
    std::swap(slot_ir_waveforms_[static_cast<std::size_t>(fr)][static_cast<std::size_t>(fc)],
              slot_ir_waveforms_[static_cast<std::size_t>(tr)][static_cast<std::size_t>(tc)]);
    path_a = slot_asset_paths_[static_cast<std::size_t>(fr)][static_cast<std::size_t>(fc)];
    path_b = slot_asset_paths_[static_cast<std::size_t>(tr)][static_cast<std::size_t>(tc)];
  }

  auto reload_slot = [&](int r, int c, const juce::String& fp)
  {
    const bool en = apvts_.getRawParameterValue(slot_param_id(r, c, "en"))->load() > 0.5f;
    const int k = static_cast<int>(std::lround(apvts_.getRawParameterValue(slot_param_id(r, c, "kind"))->load()));
    if (!en || fp.isEmpty() || k == 2)
    {
      clear_slot_asset(r, c);
    }
    else if (k == 1)
    {
      {
        const juce::ScopedLock sl(getCallbackLock());
        engine_.graph().slot(r, c).nam.clear_model();
      }
      load_ir_async(r, c, fp);
    }
    else
    {
      {
        const juce::ScopedLock sl(getCallbackLock());
        engine_.graph().slot(r, c).ir.clear_ir();
      }
      load_nam_async(r, c, fp);
    }
  };
  reload_slot(fr, fc, path_a);
  reload_slot(tr, tc, path_b);

  // Helix / Quad Cortex auto-split & auto-collapse behavior (Mono mode only — never hijack Stereo L/R!).
  const int cur_mode = static_cast<int>(std::lround(p_split_mode_->load(std::memory_order_relaxed)));
  const bool is_stereo = (apvts_.getRawParameterValue("stereo_input")->load() > 0.5f) || (cur_mode == 2);
  if (!is_stereo)
  {
    const int cur_sc = static_cast<int>(std::lround(p_split_col_->load(std::memory_order_relaxed)));
    const int cur_mc = static_cast<int>(std::lround(p_merge_col_->load(std::memory_order_relaxed)));

    if (tr == 1)
    {
      if (cur_mode == 0)
      {
        set_param_value(apvts_, "split_mode", 1.0f); // Y-Split
        set_param_value(apvts_, "split_col", static_cast<float>(tc));
        set_param_value(apvts_, "merge_col", static_cast<float>(std::min(core::SignalGraph::kMaxCols, tc + 1)));
      }
      else
      {
        const int new_sc = std::min(cur_sc, tc);
        const int new_mc = std::max(cur_mc, tc + 1);
        set_param_value(apvts_, "split_col", static_cast<float>(new_sc));
        set_param_value(apvts_, "merge_col", static_cast<float>(new_mc));
      }
    }
    else if (fr == 1 && cur_mode != 0)
    {
      // If Row 1 has zero enabled blocks left, collapse cleanly back to Series.
      bool any_row1 = false;
      for (int c = 0; c < core::SignalGraph::kMaxCols; ++c)
        if (apvts_.getRawParameterValue(slot_param_id(1, c, "en"))->load() > 0.5f)
          any_row1 = true;
      if (!any_row1)
        set_param_value(apvts_, "split_mode", 0.0f);
    }
  }

  sync_params_to_engine();
}

void NamEvoAudioProcessor::copy_stereo_l_to_r()
{
  constexpr const char* kSuffixes[] = {
    "en", "kind",
    "nam_byp", "nam_gain", "nam_tight_on", "nam_tight_hz", "nam_eq_pos",
    "nam_bass", "nam_mid", "nam_treble", "nam_lvl", "nam_mute", "nam_os", "nam_qual",
    "ir_byp", "ir_hpf", "ir_lpf", "ir_lvl", "ir_mute", "ir_pol", "ir_del", "ir_mix",
    "gate_byp", "gate_mb", "gate_preset", "gate_raw_key",
    "gate_thresh", "gate_hyst", "gate_range", "gate_hold", "gate_rel",
    "gate_mb_red", "gate_mb_t0", "gate_mb_t1", "gate_mb_t2", "gate_mb_t3"
  };

  for (int c = 0; c < core::SignalGraph::kMaxCols; ++c)
  {
    for (const char* suf : kSuffixes)
    {
      auto* pa = apvts_.getParameter(slot_param_id(0, c, suf));
      auto* pb = apvts_.getParameter(slot_param_id(1, c, suf));
      if (pa && pb)
        pb->setValueNotifyingHost(pa->getValue());
    }
    const auto fp = slot_asset_path(0, c);
    const bool en = apvts_.getRawParameterValue(slot_param_id(1, c, "en"))->load() > 0.5f;
    const int k = static_cast<int>(std::lround(apvts_.getRawParameterValue(slot_param_id(1, c, "kind"))->load()));
    if (!en || fp.isEmpty() || k == 2)
      clear_slot_asset(1, c);
    else if (k == 1)
      load_ir_async(1, c, fp);
    else
      load_nam_async(1, c, fp);
  }
  mark_preset_dirty();
  sync_params_to_engine();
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

juce::String NamEvoAudioProcessor::consume_pending_toast()
{
  std::lock_guard<std::mutex> lock(state_mutex_);
  juce::String out = pending_toast_;
  pending_toast_.clear();
  return out;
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
  // Dispatch lock-free MIDI events from audio thread (works even when plugin UI window is closed).
  MidiEventOut mev{};
  bool drained_any = false;
  std::vector<MidiBinding> cached_bindings;
  while (midi_mapper_.pop_event(mev))
  {
    if (mev.is_pc_preset)
    {
      load_preset_by_index(mev.pc_number);
      continue;
    }
    if (!drained_any)
    {
      cached_bindings = midi_mapper_.bindings();
      drained_any = true;
    }
    if (mev.binding_index < 0 || mev.binding_index >= static_cast<int>(cached_bindings.size()))
      continue;
    const auto& b = cached_bindings[static_cast<std::size_t>(mev.binding_index)];
    switch (b.target_kind)
    {
      case MidiTargetKind::Param:
      {
        if (auto* param = apvts_.getParameter(b.target_id))
        {
          if (b.mode == MidiMode::Continuous)
          {
            param->setValueNotifyingHost(std::clamp(mev.norm_value, 0.0f, 1.0f));
          }
          else if (b.mode == MidiMode::Toggle)
          {
            if (mev.is_rising_edge)
              param->setValueNotifyingHost(param->getValue() > 0.5f ? 0.0f : 1.0f);
          }
          else if (b.mode == MidiMode::Momentary)
          {
            param->setValueNotifyingHost(mev.is_high ? 1.0f : 0.0f);
          }
          mark_preset_dirty();
        }
        break;
      }
      case MidiTargetKind::MasterMute:
      {
        if (auto* param = apvts_.getParameter("output_mute"))
        {
          if (b.mode == MidiMode::Momentary)
            param->setValueNotifyingHost(mev.is_high ? 1.0f : 0.0f);
          else if (mev.is_rising_edge)
            param->setValueNotifyingHost(param->getValue() > 0.5f ? 0.0f : 1.0f);
        }
        break;
      }
      case MidiTargetKind::AbToggle:
        if (mev.is_rising_edge)
          toggle_ab();
        break;
      case MidiTargetKind::PresetNext:
        if (mev.is_rising_edge)
          step_preset(1);
        break;
      case MidiTargetKind::PresetPrev:
        if (mev.is_rising_edge)
          step_preset(-1);
        break;
      case MidiTargetKind::TunerToggle:
        if (mev.is_rising_edge)
          midi_tuner_toggle_pending_.store(true, std::memory_order_release);
        break;
    }
  }

  // Apply any live oversampling or quality mode changes safely off the audio thread.
  for (int p = 0; p < core::SignalGraph::kMaxRows; ++p)
  {
    for (int s = 0; s < core::SignalGraph::kMaxBlocksPerPath; ++s)
    {
      auto& nam = engine_.graph().slot(p, s).nam;
      if (nam.needs_reprepare())
      {
        const juce::ScopedLock sl(getCallbackLock());
        nam.reprepare_processor();
      }
    }
  }

  engine_.service();

  float match_delta_db = 0.0f;
  if (engine_.poll_match_lr(match_delta_db))
  {
    const float half = std::clamp(match_delta_db * 0.5f, -12.0f, 12.0f);
    set_param_value(apvts_, "st_out_lvl_l", -half);
    set_param_value(apvts_, "st_out_lvl_r", half);
    mark_preset_dirty();
  }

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
  p.input_mute = p_in_mute_->load(std::memory_order_relaxed) < 0.5f;
  p.output_mute = p_out_mute_->load(std::memory_order_relaxed) < 0.5f;
  p.safety_limiter_enabled = engine_.safety_limiter().enabled();
  p.limiter_ceiling_db = p_limiter_ceil_->load(std::memory_order_relaxed);
  p.stereo_input = engine_.graph().stereo_input();
  p.split = engine_.graph().split_params();
  for (int i = 0; i < core::SignalGraph::kMaxSplits; ++i)
    p.mono_splits[static_cast<std::size_t>(i)] = engine_.graph().split_segment(i);
  for (int i = 0; i < 2; ++i)
    p.stereo_splits[static_cast<std::size_t>(i)] = engine_.graph().stereo_lane_split(i);
  p.merge = engine_.graph().merge_params();

  for (int path = 0; path < core::SignalGraph::kMaxRows; ++path)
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
      dst.gate = s.gate.params();
      dst.gate_raw_di_key = s.gate_raw_di_key;
    }
  }
  return p;
}

void NamEvoAudioProcessor::apply_preset(const RigPreset& preset)
{
  set_param_value(apvts_, "input_mute", preset.input_mute ? 0.0f : 1.0f);
  set_param_value(apvts_, "output_mute", preset.output_mute ? 0.0f : 1.0f);
  set_param_value(apvts_, "input_calib_on", preset.calibration.input_calib_enabled ? 1.0f : 0.0f);
  set_param_value(apvts_, "interface_dbu", static_cast<float>(preset.calibration.interface_input_dbu));
  set_param_value(apvts_, "output_norm_on", preset.calibration.output_norm_enabled ? 1.0f : 0.0f);
  set_param_value(apvts_, "target_lufs", static_cast<float>(preset.calibration.target_lufs));
  set_param_value(apvts_, "in_trim_db", preset.calibration.manual_input_trim_db);
  set_param_value(apvts_, "in_trim_r_db", preset.calibration.manual_input_trim_r_db);
  set_param_value(apvts_, "in_trim_link", preset.calibration.input_trim_linked ? 1.0f : 0.0f);
  set_param_value(apvts_, "out_trim_db", preset.calibration.manual_output_trim_db);
  set_param_value(apvts_, "safety_limiter", preset.safety_limiter_enabled ? 1.0f : 0.0f);
  set_param_value(apvts_, "limiter_ceiling_db", preset.limiter_ceiling_db);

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

  const bool is_stereo = preset.stereo_input || (preset.split.mode == core::SplitMode::StereoLR);
  set_param_value(apvts_, "stereo_input", is_stereo ? 1.0f : 0.0f);
  const auto& s0 = preset.mono_splits[0];
  const auto primary_mode = s0.enabled ? s0.mode : preset.split.mode;
  set_param_value(apvts_, "split_mode", static_cast<float>(static_cast<int>(primary_mode)));
  set_param_value(apvts_, "split_xover_hz", s0.enabled ? s0.crossover_hz : preset.split.crossover_hz);
  set_param_value(apvts_, "split_col", static_cast<float>(s0.enabled ? s0.split_col : preset.split.split_col));
  set_param_value(apvts_, "merge_col", static_cast<float>(s0.enabled ? s0.merge_col : preset.split.merge_col));

  for (int i = 0; i < 2; ++i)
  {
    const auto& seg = preset.mono_splits[static_cast<std::size_t>(i + 1)];
    const juce::String spfx = "split" + juce::String(i + 1) + "_";
    set_param_value(apvts_, spfx + "en", seg.enabled ? 1.0f : 0.0f);
    set_param_value(apvts_, spfx + "mode", static_cast<float>(static_cast<int>(seg.mode)));
    set_param_value(apvts_, spfx + "sc", static_cast<float>(seg.split_col));
    set_param_value(apvts_, spfx + "mc", static_cast<float>(seg.merge_col));
  }
  for (int i = 0; i < 2; ++i)
  {
    const auto& seg = preset.stereo_splits[static_cast<std::size_t>(i)];
    const juce::String spfx = "st_split" + juce::String(i) + "_";
    set_param_value(apvts_, spfx + "en", seg.enabled ? 1.0f : 0.0f);
    set_param_value(apvts_, spfx + "mode", static_cast<float>(static_cast<int>(seg.mode)));
    set_param_value(apvts_, spfx + "sc", static_cast<float>(seg.split_col));
    set_param_value(apvts_, spfx + "mc", static_cast<float>(seg.merge_col));
  }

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

  for (int path = 0; path < core::SignalGraph::kMaxRows; ++path)
  {
    for (int s = 0; s < core::SignalGraph::kMaxBlocksPerPath; ++s)
    {
      const auto& st = preset.slots[static_cast<std::size_t>(path)][static_cast<std::size_t>(s)];
      set_param_value(apvts_, slot_param_id(path, s, "en"), st.enabled ? 1.0f : 0.0f);
      set_param_value(apvts_, slot_param_id(path, s, "kind"), static_cast<float>(static_cast<int>(st.kind)));

      set_param_value(apvts_, slot_param_id(path, s, "nam_byp"), st.nam.bypass ? 0.0f : 1.0f);
      set_param_value(apvts_, slot_param_id(path, s, "nam_gain"), st.nam.input_gain_db);
      set_param_value(apvts_, slot_param_id(path, s, "nam_tight_on"), st.nam.tight_hpf_enabled ? 1.0f : 0.0f);
      set_param_value(apvts_, slot_param_id(path, s, "nam_tight_hz"), st.nam.tight_hpf_hz);
      set_param_value(apvts_, slot_param_id(path, s, "nam_eq_pos"), (st.nam.eq_placement == core::EqPlacement::Post) ? 1.0f : 0.0f);
      set_param_value(apvts_, slot_param_id(path, s, "nam_bass"), st.nam.bass_db);
      set_param_value(apvts_, slot_param_id(path, s, "nam_mid"), st.nam.mid_db);
      set_param_value(apvts_, slot_param_id(path, s, "nam_treble"), st.nam.treble_db);
      set_param_value(apvts_, slot_param_id(path, s, "nam_lvl"), st.nam.output_level_db);
      set_param_value(apvts_, slot_param_id(path, s, "nam_mute"), st.nam.mute ? 0.0f : 1.0f);
      set_param_value(apvts_, slot_param_id(path, s, "nam_os"), static_cast<float>(os_to_index(st.nam.oversampling)));
      set_param_value(apvts_, slot_param_id(path, s, "nam_qual"), static_cast<float>(static_cast<int>(st.nam.quality)));

      set_param_value(apvts_, slot_param_id(path, s, "ir_byp"), st.ir.bypass ? 0.0f : 1.0f);
      set_param_value(apvts_, slot_param_id(path, s, "ir_hpf"), st.ir.hpf_hz);
      set_param_value(apvts_, slot_param_id(path, s, "ir_lpf"), st.ir.lpf_hz);
      set_param_value(apvts_, slot_param_id(path, s, "ir_lvl"), st.ir.level_db);
      set_param_value(apvts_, slot_param_id(path, s, "ir_mute"), st.ir.mute ? 0.0f : 1.0f);
      set_param_value(apvts_, slot_param_id(path, s, "ir_pol"), st.ir.polarity_invert ? 1.0f : 0.0f);
      set_param_value(apvts_, slot_param_id(path, s, "ir_del"), st.ir.delay_ms);
      set_param_value(apvts_, slot_param_id(path, s, "ir_mix"), st.ir.mix);

      set_param_value(apvts_, slot_param_id(path, s, "gate_byp"), st.gate.enabled ? 1.0f : 0.0f);
      set_param_value(apvts_, slot_param_id(path, s, "gate_mb"), st.gate.advanced_multiband ? 1.0f : 0.0f);
      set_param_value(apvts_, slot_param_id(path, s, "gate_preset"), static_cast<float>(static_cast<int>(st.gate.preset)));
      set_param_value(apvts_, slot_param_id(path, s, "gate_thresh"), st.gate.threshold_db);
      set_param_value(apvts_, slot_param_id(path, s, "gate_hyst"), st.gate.hysteresis_db);
      set_param_value(apvts_, slot_param_id(path, s, "gate_range"), st.gate.range_db);
      set_param_value(apvts_, slot_param_id(path, s, "gate_hold"), st.gate.hold_ms);
      set_param_value(apvts_, slot_param_id(path, s, "gate_rel"), st.gate.release_ms);
      set_param_value(apvts_, slot_param_id(path, s, "gate_mb_red"), st.gate.band_reduction_db);
      set_param_value(apvts_, slot_param_id(path, s, "gate_raw_key"), st.gate_raw_di_key ? 1.0f : 0.0f);
      for (int b = 0; b < 4; ++b)
        set_param_value(apvts_, slot_param_id(path, s, ("gate_mb_t" + std::to_string(b)).c_str()),
                        st.gate.band_threshold_db[static_cast<std::size_t>(b)]);

      if (st.enabled && st.asset_path.isNotEmpty() && st.kind != core::BlockKind::Gate)
      {
        if (st.kind == core::BlockKind::Nam)
          load_nam_async(path, s, st.asset_path);
        else if (st.kind == core::BlockKind::Ir)
          load_ir_async(path, s, st.asset_path);
      }
      else
      {
        clear_slot_asset(path, s);
      }
    }
  }

  sync_params_to_engine();
}

void NamEvoAudioProcessor::apply_template(RigTemplate tmpl)
{
  const auto p = PresetManager::make_template(tmpl);
  apply_preset(p);
  active_preset_name_ = p.name;
  active_preset_file_ = juce::File{};
  active_preset_is_user_ = false;
  preset_dirty_ = false;
}

bool NamEvoAudioProcessor::load_user_preset(const juce::File& file)
{
  RigPreset loaded{};
  if (!PresetManager::load_from_file(file, loaded, &library_))
    return false;
  apply_preset(loaded);
  active_preset_name_ = loaded.name.isNotEmpty() ? loaded.name : file.getFileNameWithoutExtension();
  active_preset_file_ = file;
  active_preset_is_user_ = true;
  preset_dirty_ = false;
  return true;
}

void NamEvoAudioProcessor::step_preset(int delta)
{
  const auto files = PresetManager::list_all_presets();
  if (!files.isEmpty())
  {
    int cur = -1;
    if (active_preset_is_user_)
    {
      for (int i = 0; i < files.size(); ++i)
      {
        if (files[i] == active_preset_file_)
        {
          cur = i;
          break;
        }
      }
    }
    const int n = files.size();
    const int next = (cur < 0) ? (delta >= 0 ? 0 : n - 1) : ((cur + delta) % n + n) % n;
    load_user_preset(files[next]);
    return;
  }

  constexpr int kNumTemplates = 4;
  int cur = 0;
  for (int i = 0; i < kNumTemplates; ++i)
  {
    if (active_preset_name_ == PresetManager::make_template(static_cast<RigTemplate>(i)).name)
    {
      cur = i;
      break;
    }
  }
  const int next = ((cur + delta) % kNumTemplates + kNumTemplates) % kNumTemplates;
  apply_template(static_cast<RigTemplate>(next));
}

void NamEvoAudioProcessor::load_preset_by_index(int index)
{
  if (index < 0)
    return;
  const auto files = PresetManager::list_all_presets();
  if (!files.isEmpty())
  {
    if (index < files.size())
      load_user_preset(files[index]);
    return;
  }
  constexpr int kNumTemplates = 4;
  if (index < kNumTemplates)
    apply_template(static_cast<RigTemplate>(index));
}

bool NamEvoAudioProcessor::save_user_preset(const juce::File& file, const juce::String& name)
{
  const auto clean_name = name.trim().isNotEmpty() ? name.trim() : file.getFileNameWithoutExtension();
  auto preset = capture_preset(clean_name);
  if (!PresetManager::save_to_file(preset, file, &library_))
    return false;
  active_preset_name_ = clean_name;
  active_preset_file_ = file;
  active_preset_is_user_ = true;
  preset_dirty_ = false;
  return true;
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
