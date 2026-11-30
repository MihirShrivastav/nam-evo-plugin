#include "plugin/PresetManager.h"

namespace namevo::plugin
{
namespace
{
juce::var nam_to_var(const core::NamParams& p)
{
  auto* o = new juce::DynamicObject();
  o->setProperty("bypass", p.bypass);
  o->setProperty("input_gain_db", p.input_gain_db);
  o->setProperty("tight_hpf_enabled", p.tight_hpf_enabled);
  o->setProperty("tight_hpf_hz", p.tight_hpf_hz);
  o->setProperty("eq_placement", static_cast<int>(p.eq_placement));
  o->setProperty("bass_db", p.bass_db);
  o->setProperty("mid_db", p.mid_db);
  o->setProperty("treble_db", p.treble_db);
  o->setProperty("output_level_db", p.output_level_db);
  o->setProperty("oversampling", static_cast<int>(p.oversampling));
  o->setProperty("quality", static_cast<int>(p.quality));
  return juce::var(o);
}

void var_to_nam(const juce::var& v, core::NamParams& p)
{
  const auto* o = v.getDynamicObject();
  if (!o)
    return;
  p.bypass = static_cast<bool>(o->getProperty("bypass"));
  p.input_gain_db = static_cast<float>(o->getProperty("input_gain_db"));
  p.tight_hpf_enabled = static_cast<bool>(o->getProperty("tight_hpf_enabled"));
  if (o->hasProperty("tight_hpf_hz"))
    p.tight_hpf_hz = static_cast<float>(o->getProperty("tight_hpf_hz"));
  p.eq_placement = static_cast<core::EqPlacement>(static_cast<int>(o->getProperty("eq_placement")));
  p.bass_db = static_cast<float>(o->getProperty("bass_db"));
  p.mid_db = static_cast<float>(o->getProperty("mid_db"));
  p.treble_db = static_cast<float>(o->getProperty("treble_db"));
  p.output_level_db = static_cast<float>(o->getProperty("output_level_db"));
  const int os = static_cast<int>(o->getProperty("oversampling"));
  p.oversampling = (os == 2) ? namturbo::Oversampling::X2
                             : ((os == 4) ? namturbo::Oversampling::X4 : namturbo::Oversampling::Off);
  p.quality = static_cast<core::QualityMode>(static_cast<int>(o->getProperty("quality")));
}

juce::var ir_to_var(const core::IrParams& p)
{
  auto* o = new juce::DynamicObject();
  o->setProperty("bypass", p.bypass);
  o->setProperty("hpf_hz", p.hpf_hz);
  o->setProperty("lpf_hz", p.lpf_hz);
  o->setProperty("level_db", p.level_db);
  o->setProperty("polarity_invert", p.polarity_invert);
  o->setProperty("delay_ms", p.delay_ms);
  o->setProperty("mix", p.mix);
  return juce::var(o);
}

void var_to_ir(const juce::var& v, core::IrParams& p)
{
  const auto* o = v.getDynamicObject();
  if (!o)
    return;
  p.bypass = static_cast<bool>(o->getProperty("bypass"));
  if (o->hasProperty("hpf_hz")) p.hpf_hz = static_cast<float>(o->getProperty("hpf_hz"));
  if (o->hasProperty("lpf_hz")) p.lpf_hz = static_cast<float>(o->getProperty("lpf_hz"));
  p.level_db = static_cast<float>(o->getProperty("level_db"));
  p.polarity_invert = static_cast<bool>(o->getProperty("polarity_invert"));
  p.delay_ms = static_cast<float>(o->getProperty("delay_ms"));
  if (o->hasProperty("mix")) p.mix = static_cast<float>(o->getProperty("mix"));
}
} // namespace

juce::File PresetManager::default_presets_dir()
{
  return AssetLibrary::default_app_data_dir().getChildFile("Presets");
}

RigPreset PresetManager::make_template(RigTemplate tmpl)
{
  RigPreset p{};
  p.gate.enabled = true;
  p.gate.preset = core::GatePreset::Tight;
  p.gate.threshold_db = -55.0f;
  p.calibration.input_calib_enabled = true;
  p.calibration.output_norm_enabled = true;
  p.calibration.target_lufs = -18.0;
  p.safety_limiter_enabled = true;

  if (tmpl == RigTemplate::SingleAmpCab)
  {
    p.name = "Single Amp + Cab";
    p.split.mode = core::SplitMode::Off;
    p.slots[0][0].enabled = true;
    p.slots[0][0].kind = core::BlockKind::Nam;
    p.slots[0][1].enabled = true;
    p.slots[0][1].kind = core::BlockKind::Ir;
  }
  else if (tmpl == RigTemplate::DualStereoAmp)
  {
    p.name = "Dual Stereo Amp";
    p.split.mode = core::SplitMode::Y;
    p.merge.pan_a = -0.85f;
    p.merge.pan_b = +0.85f;
    p.slots[0][0].enabled = true;
    p.slots[0][0].kind = core::BlockKind::Nam;
    p.slots[0][1].enabled = true;
    p.slots[0][1].kind = core::BlockKind::Ir;
    p.slots[1][0].enabled = true;
    p.slots[1][0].kind = core::BlockKind::Nam;
    p.slots[1][1].enabled = true;
    p.slots[1][1].kind = core::BlockKind::Ir;
  }
  else if (tmpl == RigTemplate::DualBlendedCab)
  {
    p.name = "Dual Blended Cab";
    p.split.mode = core::SplitMode::Y;
    p.split.split_col = 1;
    p.split.merge_col = 2;
    p.merge.pan_a = 0.0f;
    p.merge.pan_b = 0.0f;
    // Single NAM amp at Col 0 -> splits into two parallel IR cabinets at Col 1!
    p.slots[0][0].enabled = true;
    p.slots[0][0].kind = core::BlockKind::Nam;
    p.slots[0][1].enabled = true;
    p.slots[0][1].kind = core::BlockKind::Ir;
    p.slots[1][1].enabled = true;
    p.slots[1][1].kind = core::BlockKind::Ir;
  }
  else // BassCrossoverSplit
  {
    p.name = "Bass Crossover Split";
    p.split.mode = core::SplitMode::Crossover;
    p.split.crossover_hz = 250.0f;
    // Path A = clean low end (no NAM), Path B = driven high end.
    p.slots[1][0].enabled = true;
    p.slots[1][0].kind = core::BlockKind::Nam;
    p.slots[1][1].enabled = true;
    p.slots[1][1].kind = core::BlockKind::Ir;
  }

  return p;
}

juce::String PresetManager::to_json(const RigPreset& preset, const AssetLibrary* library)
{
  auto* root = new juce::DynamicObject();
  root->setProperty("schema_version", 1);
  root->setProperty("name", preset.name);
  root->setProperty("safety_limiter_enabled", preset.safety_limiter_enabled);

  // Gate
  {
    auto* g = new juce::DynamicObject();
    g->setProperty("enabled", preset.gate.enabled);
    g->setProperty("advanced_multiband", preset.gate.advanced_multiband);
    g->setProperty("threshold_db", preset.gate.threshold_db);
    g->setProperty("hysteresis_db", preset.gate.hysteresis_db);
    g->setProperty("range_db", preset.gate.range_db);
    g->setProperty("preset", static_cast<int>(preset.gate.preset));
    g->setProperty("hold_ms", preset.gate.hold_ms);
    g->setProperty("release_ms", preset.gate.release_ms);
    g->setProperty("band_reduction_db", preset.gate.band_reduction_db);
    juce::Array<juce::var> bt;
    for (float t : preset.gate.band_threshold_db)
      bt.add(t);
    g->setProperty("band_threshold_db", bt);
    root->setProperty("gate", juce::var(g));
  }

  // Calibration
  {
    auto* c = new juce::DynamicObject();
    c->setProperty("input_calib_enabled", preset.calibration.input_calib_enabled);
    c->setProperty("interface_input_dbu", preset.calibration.interface_input_dbu);
    c->setProperty("output_norm_enabled", preset.calibration.output_norm_enabled);
    c->setProperty("target_lufs", preset.calibration.target_lufs);
    c->setProperty("manual_input_trim_db", preset.calibration.manual_input_trim_db);
    c->setProperty("manual_output_trim_db", preset.calibration.manual_output_trim_db);
    root->setProperty("calibration", juce::var(c));
  }

  // Split & Merge
  {
    auto* sp = new juce::DynamicObject();
    sp->setProperty("mode", static_cast<int>(preset.split.mode));
    sp->setProperty("crossover_hz", preset.split.crossover_hz);
    sp->setProperty("split_col", preset.split.split_col);
    sp->setProperty("merge_col", preset.split.merge_col);
    root->setProperty("split", juce::var(sp));

    auto* m = new juce::DynamicObject();
    m->setProperty("level_a_db", preset.merge.level_a_db);
    m->setProperty("level_b_db", preset.merge.level_b_db);
    m->setProperty("pan_a", preset.merge.pan_a);
    m->setProperty("pan_b", preset.merge.pan_b);
    m->setProperty("mute_a", preset.merge.mute_a);
    m->setProperty("mute_b", preset.merge.mute_b);
    m->setProperty("solo_a", preset.merge.solo_a);
    m->setProperty("solo_b", preset.merge.solo_b);
    m->setProperty("invert_b", preset.merge.invert_b);
    m->setProperty("align_delay_a_ms", preset.merge.align_delay_a_ms);
    m->setProperty("align_delay_b_ms", preset.merge.align_delay_b_ms);
    m->setProperty("blend", preset.merge.blend);
    root->setProperty("merge", juce::var(m));
  }

  // Paths & Slots
  juce::Array<juce::var> paths_arr;
  for (int path = 0; path < 2; ++path)
  {
    juce::Array<juce::var> slots_arr;
    for (int i = 0; i < core::SignalGraph::kMaxBlocksPerPath; ++i)
    {
      const auto& s = preset.slots[static_cast<std::size_t>(path)][static_cast<std::size_t>(i)];
      auto* so = new juce::DynamicObject();
      so->setProperty("enabled", s.enabled);
      so->setProperty("kind", static_cast<int>(s.kind));
      const auto ak = (s.kind == core::BlockKind::Nam) ? AssetKind::Nam : AssetKind::Ir;
      const auto stored = library ? library->to_portable_path(ak, s.asset_path) : s.asset_path;
      so->setProperty("asset_path", stored);
      so->setProperty("nam", nam_to_var(s.nam));
      so->setProperty("ir", ir_to_var(s.ir));
      slots_arr.add(juce::var(so));
    }
    paths_arr.add(slots_arr);
  }
  root->setProperty("paths", paths_arr);

  return juce::JSON::toString(juce::var(root), false);
}

bool PresetManager::from_json(const juce::String& json_text,
                              RigPreset& out_preset,
                              const AssetLibrary* library)
{
  const auto parsed = juce::JSON::parse(json_text);
  const auto* root = parsed.getDynamicObject();
  if (!root)
    return false;

  RigPreset p{};
  if (root->hasProperty("name"))
    p.name = root->getProperty("name").toString();
  if (root->hasProperty("safety_limiter_enabled"))
    p.safety_limiter_enabled = static_cast<bool>(root->getProperty("safety_limiter_enabled"));

  if (const auto* g = root->getProperty("gate").getDynamicObject())
  {
    p.gate.enabled = static_cast<bool>(g->getProperty("enabled"));
    p.gate.advanced_multiband = static_cast<bool>(g->getProperty("advanced_multiband"));
    if (g->hasProperty("threshold_db")) p.gate.threshold_db = static_cast<float>(g->getProperty("threshold_db"));
    if (g->hasProperty("hysteresis_db")) p.gate.hysteresis_db = static_cast<float>(g->getProperty("hysteresis_db"));
    if (g->hasProperty("range_db")) p.gate.range_db = static_cast<float>(g->getProperty("range_db"));
    p.gate.preset = static_cast<core::GatePreset>(static_cast<int>(g->getProperty("preset")));
    if (g->hasProperty("hold_ms")) p.gate.hold_ms = static_cast<float>(g->getProperty("hold_ms"));
    if (g->hasProperty("release_ms")) p.gate.release_ms = static_cast<float>(g->getProperty("release_ms"));
    if (g->hasProperty("band_reduction_db")) p.gate.band_reduction_db = static_cast<float>(g->getProperty("band_reduction_db"));
    if (const auto* bt = g->getProperty("band_threshold_db").getArray())
    {
      for (int i = 0; i < std::min(4, bt->size()); ++i)
        p.gate.band_threshold_db[static_cast<std::size_t>(i)] = static_cast<float>((*bt)[i]);
    }
  }

  if (const auto* c = root->getProperty("calibration").getDynamicObject())
  {
    if (c->hasProperty("input_calib_enabled")) p.calibration.input_calib_enabled = static_cast<bool>(c->getProperty("input_calib_enabled"));
    if (c->hasProperty("interface_input_dbu")) p.calibration.interface_input_dbu = static_cast<double>(c->getProperty("interface_input_dbu"));
    if (c->hasProperty("output_norm_enabled")) p.calibration.output_norm_enabled = static_cast<bool>(c->getProperty("output_norm_enabled"));
    if (c->hasProperty("target_lufs")) p.calibration.target_lufs = static_cast<double>(c->getProperty("target_lufs"));
    p.calibration.manual_input_trim_db = static_cast<float>(c->getProperty("manual_input_trim_db"));
    p.calibration.manual_output_trim_db = static_cast<float>(c->getProperty("manual_output_trim_db"));
  }

  if (const auto* sp = root->getProperty("split").getDynamicObject())
  {
    p.split.mode = static_cast<core::SplitMode>(static_cast<int>(sp->getProperty("mode")));
    if (sp->hasProperty("crossover_hz")) p.split.crossover_hz = static_cast<float>(sp->getProperty("crossover_hz"));
    if (sp->hasProperty("split_col")) p.split.split_col = static_cast<int>(sp->getProperty("split_col"));
    if (sp->hasProperty("merge_col")) p.split.merge_col = static_cast<int>(sp->getProperty("merge_col"));
  }

  if (const auto* m = root->getProperty("merge").getDynamicObject())
  {
    p.merge.level_a_db = static_cast<float>(m->getProperty("level_a_db"));
    p.merge.level_b_db = static_cast<float>(m->getProperty("level_b_db"));
    p.merge.pan_a = static_cast<float>(m->getProperty("pan_a"));
    p.merge.pan_b = static_cast<float>(m->getProperty("pan_b"));
    p.merge.mute_a = static_cast<bool>(m->getProperty("mute_a"));
    p.merge.mute_b = static_cast<bool>(m->getProperty("mute_b"));
    p.merge.solo_a = static_cast<bool>(m->getProperty("solo_a"));
    p.merge.solo_b = static_cast<bool>(m->getProperty("solo_b"));
    p.merge.invert_b = static_cast<bool>(m->getProperty("invert_b"));
    p.merge.align_delay_a_ms = static_cast<float>(m->getProperty("align_delay_a_ms"));
    p.merge.align_delay_b_ms = static_cast<float>(m->getProperty("align_delay_b_ms"));
    if (m->hasProperty("blend")) p.merge.blend = static_cast<float>(m->getProperty("blend"));
  }

  if (const auto* paths_arr = root->getProperty("paths").getArray())
  {
    for (int path = 0; path < std::min(2, paths_arr->size()); ++path)
    {
      if (const auto* slots_arr = (*paths_arr)[path].getArray())
      {
        for (int i = 0; i < std::min(core::SignalGraph::kMaxBlocksPerPath, slots_arr->size()); ++i)
        {
          if (const auto* so = (*slots_arr)[i].getDynamicObject())
          {
            auto& s = p.slots[static_cast<std::size_t>(path)][static_cast<std::size_t>(i)];
            s.enabled = static_cast<bool>(so->getProperty("enabled"));
            s.kind = static_cast<core::BlockKind>(static_cast<int>(so->getProperty("kind")));
            const auto stored = so->getProperty("asset_path").toString();
            const auto ak = (s.kind == core::BlockKind::Nam) ? AssetKind::Nam : AssetKind::Ir;
            s.asset_path = library ? library->resolve_portable_path(ak, stored) : stored;
            var_to_nam(so->getProperty("nam"), s.nam);
            var_to_ir(so->getProperty("ir"), s.ir);
          }
        }
      }
    }
  }

  out_preset = std::move(p);
  return true;
}

bool PresetManager::save_to_file(const RigPreset& preset,
                                 const juce::File& file,
                                 const AssetLibrary* library)
{
  file.getParentDirectory().createDirectory();
  return file.replaceWithText(to_json(preset, library));
}

bool PresetManager::load_from_file(const juce::File& file,
                                   RigPreset& out_preset,
                                   const AssetLibrary* library)
{
  if (!file.existsAsFile())
    return false;
  return from_json(file.loadFileAsString(), out_preset, library);
}
} // namespace namevo::plugin
