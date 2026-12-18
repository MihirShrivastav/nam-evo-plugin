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

juce::var gate_to_var(const core::NoiseGateParams& p)
{
  auto* g = new juce::DynamicObject();
  g->setProperty("enabled", p.enabled);
  g->setProperty("advanced_multiband", p.advanced_multiband);
  g->setProperty("threshold_db", p.threshold_db);
  g->setProperty("hysteresis_db", p.hysteresis_db);
  g->setProperty("range_db", p.range_db);
  g->setProperty("preset", static_cast<int>(p.preset));
  g->setProperty("hold_ms", p.hold_ms);
  g->setProperty("release_ms", p.release_ms);
  g->setProperty("band_reduction_db", p.band_reduction_db);
  juce::Array<juce::var> bt;
  for (float t : p.band_threshold_db)
    bt.add(t);
  g->setProperty("band_threshold_db", bt);
  return juce::var(g);
}

void var_to_gate(const juce::var& v, core::NoiseGateParams& p)
{
  const auto* g = v.getDynamicObject();
  if (!g)
    return;
  if (g->hasProperty("enabled")) p.enabled = static_cast<bool>(g->getProperty("enabled"));
  if (g->hasProperty("advanced_multiband")) p.advanced_multiband = static_cast<bool>(g->getProperty("advanced_multiband"));
  if (g->hasProperty("threshold_db")) p.threshold_db = static_cast<float>(g->getProperty("threshold_db"));
  if (g->hasProperty("hysteresis_db")) p.hysteresis_db = static_cast<float>(g->getProperty("hysteresis_db"));
  if (g->hasProperty("range_db")) p.range_db = static_cast<float>(g->getProperty("range_db"));
  if (g->hasProperty("preset")) p.preset = static_cast<core::GatePreset>(static_cast<int>(g->getProperty("preset")));
  if (g->hasProperty("hold_ms")) p.hold_ms = static_cast<float>(g->getProperty("hold_ms"));
  if (g->hasProperty("release_ms")) p.release_ms = static_cast<float>(g->getProperty("release_ms"));
  if (g->hasProperty("band_reduction_db")) p.band_reduction_db = static_cast<float>(g->getProperty("band_reduction_db"));
  if (const auto* bt = g->getProperty("band_threshold_db").getArray())
  {
    for (int i = 0; i < std::min(4, bt->size()); ++i)
      p.band_threshold_db[static_cast<std::size_t>(i)] = static_cast<float>((*bt)[i]);
  }
}

juce::var seg_to_var(const core::SplitSegment& s)
{
  auto* o = new juce::DynamicObject();
  o->setProperty("enabled", s.enabled);
  o->setProperty("mode", static_cast<int>(s.mode));
  o->setProperty("split_col", s.split_col);
  o->setProperty("merge_col", s.merge_col);
  o->setProperty("crossover_hz", s.crossover_hz);
  return juce::var(o);
}

void var_to_seg(const juce::var& v, core::SplitSegment& s)
{
  const auto* o = v.getDynamicObject();
  if (!o)
    return;
  if (o->hasProperty("enabled")) s.enabled = static_cast<bool>(o->getProperty("enabled"));
  if (o->hasProperty("mode")) s.mode = static_cast<core::SplitMode>(static_cast<int>(o->getProperty("mode")));
  if (o->hasProperty("split_col")) s.split_col = static_cast<int>(o->getProperty("split_col"));
  if (o->hasProperty("merge_col")) s.merge_col = static_cast<int>(o->getProperty("merge_col"));
  if (o->hasProperty("crossover_hz")) s.crossover_hz = static_cast<float>(o->getProperty("crossover_hz"));
}
} // namespace

juce::File PresetManager::default_presets_dir()
{
  return AssetLibrary::default_app_data_dir().getChildFile("Presets");
}

void PresetManager::ensure_default_folders()
{
  const auto root = default_presets_dir();
  if (!root.exists())
  {
    root.createDirectory();
    for (const char* name : {"High Gain", "Clean & Edge", "Bass", "Live"})
      root.getChildFile(name).createDirectory();
  }
}

juce::String PresetManager::sanitize_filename(const juce::String& name)
{
  auto s = juce::File::createLegalFileName(name.trim());
  while (s.endsWithChar('.'))
    s = s.dropLastCharacters(1).trim();
  return s.isEmpty() ? juce::String("Untitled") : s;
}

juce::Array<juce::File> PresetManager::list_folders(const juce::File& root)
{
  juce::Array<juce::File> dirs;
  if (!root.isDirectory())
    return dirs;
  for (const auto& f : root.findChildFiles(juce::File::findDirectories, false))
    dirs.add(f);
  std::sort(dirs.begin(), dirs.end(), [](const juce::File& a, const juce::File& b) {
    return a.getFileName().compareIgnoreCase(b.getFileName()) < 0;
  });
  return dirs;
}

juce::Array<juce::File> PresetManager::list_presets_in(const juce::File& dir)
{
  juce::Array<juce::File> files;
  if (!dir.isDirectory())
    return files;
  for (const auto& f : dir.findChildFiles(juce::File::findFiles, false, "*.namevo"))
    files.add(f);
  std::sort(files.begin(), files.end(), [](const juce::File& a, const juce::File& b) {
    return a.getFileNameWithoutExtension().compareIgnoreCase(b.getFileNameWithoutExtension()) < 0;
  });
  return files;
}

juce::Array<juce::File> PresetManager::list_all_presets(const juce::File& root)
{
  juce::Array<juce::File> files;
  if (!root.isDirectory())
    return files;
  for (const auto& f : root.findChildFiles(juce::File::findFiles, true, "*.namevo"))
    files.add(f);
  std::sort(files.begin(), files.end(), [](const juce::File& a, const juce::File& b) {
    return a.getFileNameWithoutExtension().compareIgnoreCase(b.getFileNameWithoutExtension()) < 0;
  });
  return files;
}

juce::File PresetManager::create_folder(const juce::File& root, const juce::String& name)
{
  const auto clean = sanitize_filename(name);
  auto dir = root.getChildFile(clean);
  dir.createDirectory();
  return dir;
}

juce::File PresetManager::duplicate_preset_file(const juce::File& file)
{
  if (!file.existsAsFile())
    return {};
  const auto base = file.getFileNameWithoutExtension();
  const auto parent = file.getParentDirectory();
  juce::File dst = parent.getChildFile(base + " Copy" + kExtension);
  for (int idx = 2; dst.existsAsFile() && idx < 100; ++idx)
    dst = parent.getChildFile(base + " Copy " + juce::String(idx) + kExtension);

  RigPreset loaded{};
  if (load_from_file(file, loaded, nullptr))
  {
    loaded.name = dst.getFileNameWithoutExtension();
    if (save_to_file(loaded, dst, nullptr))
      return dst;
  }
  if (file.copyFileTo(dst))
    return dst;
  return {};
}

bool PresetManager::delete_preset_file(const juce::File& file)
{
  if (!file.existsAsFile())
    return false;
  return file.deleteFile();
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
    p.mono_splits[0].enabled = true;
    p.mono_splits[0].mode = core::SplitMode::Y;
    p.mono_splits[0].split_col = 0;
    p.mono_splits[0].merge_col = 6;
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
    p.mono_splits[0].enabled = true;
    p.mono_splits[0].mode = core::SplitMode::Y;
    p.mono_splits[0].split_col = 1;
    p.mono_splits[0].merge_col = 2;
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
    p.mono_splits[0].enabled = true;
    p.mono_splits[0].mode = core::SplitMode::Crossover;
    p.mono_splits[0].crossover_hz = 250.0f;
    p.mono_splits[0].split_col = 0;
    p.mono_splits[0].merge_col = 6;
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
  root->setProperty("schema_version", 2);
  root->setProperty("name", preset.name);
  root->setProperty("input_mute", preset.input_mute);
  root->setProperty("output_mute", preset.output_mute);
  root->setProperty("safety_limiter_enabled", preset.safety_limiter_enabled);
  root->setProperty("limiter_ceiling_db", preset.limiter_ceiling_db);
  root->setProperty("stereo_input", preset.stereo_input);

  // Global Gate
  root->setProperty("gate", gate_to_var(preset.gate));

  // Calibration
  {
    auto* c = new juce::DynamicObject();
    c->setProperty("input_calib_enabled", preset.calibration.input_calib_enabled);
    c->setProperty("interface_input_dbu", preset.calibration.interface_input_dbu);
    c->setProperty("output_norm_enabled", preset.calibration.output_norm_enabled);
    c->setProperty("target_lufs", preset.calibration.target_lufs);
    c->setProperty("manual_input_trim_db", preset.calibration.manual_input_trim_db);
    c->setProperty("manual_input_trim_r_db", preset.calibration.manual_input_trim_r_db);
    c->setProperty("input_trim_linked", preset.calibration.input_trim_linked);
    c->setProperty("manual_output_trim_db", preset.calibration.manual_output_trim_db);
    root->setProperty("calibration", juce::var(c));
  }

  // Split & Merge (legacy primary split + v2 multi-splits & stereo lane splits)
  {
    auto* sp = new juce::DynamicObject();
    sp->setProperty("mode", static_cast<int>(preset.split.mode));
    sp->setProperty("crossover_hz", preset.split.crossover_hz);
    sp->setProperty("split_col", preset.split.split_col);
    sp->setProperty("merge_col", preset.split.merge_col);
    root->setProperty("split", juce::var(sp));

    juce::Array<juce::var> ms;
    for (const auto& seg : preset.mono_splits)
      ms.add(seg_to_var(seg));
    root->setProperty("mono_splits", ms);

    juce::Array<juce::var> ss;
    for (const auto& seg : preset.stereo_splits)
      ss.add(seg_to_var(seg));
    root->setProperty("stereo_splits", ss);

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

  // Paths & Slots (all 4 rows x 6 cols)
  juce::Array<juce::var> paths_arr;
  for (int path = 0; path < core::SignalGraph::kMaxRows; ++path)
  {
    juce::Array<juce::var> slots_arr;
    for (int i = 0; i < core::SignalGraph::kMaxBlocksPerPath; ++i)
    {
      const auto& s = preset.slots[static_cast<std::size_t>(path)][static_cast<std::size_t>(i)];
      auto* so = new juce::DynamicObject();
      so->setProperty("enabled", s.enabled);
      so->setProperty("kind", static_cast<int>(s.kind));
      const auto ak = (s.kind == core::BlockKind::Nam) ? AssetKind::Nam : AssetKind::Ir;
      const auto stored = (library && s.kind != core::BlockKind::Gate)
                              ? library->to_portable_path(ak, s.asset_path)
                              : s.asset_path;
      so->setProperty("asset_path", stored);
      so->setProperty("nam", nam_to_var(s.nam));
      so->setProperty("ir", ir_to_var(s.ir));
      so->setProperty("gate", gate_to_var(s.gate));
      so->setProperty("gate_raw_di_key", s.gate_raw_di_key);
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
  if (root->hasProperty("input_mute"))
    p.input_mute = static_cast<bool>(root->getProperty("input_mute"));
  if (root->hasProperty("output_mute"))
    p.output_mute = static_cast<bool>(root->getProperty("output_mute"));
  if (root->hasProperty("safety_limiter_enabled"))
    p.safety_limiter_enabled = static_cast<bool>(root->getProperty("safety_limiter_enabled"));
  if (root->hasProperty("limiter_ceiling_db"))
    p.limiter_ceiling_db = static_cast<float>(root->getProperty("limiter_ceiling_db"));
  if (root->hasProperty("stereo_input"))
    p.stereo_input = static_cast<bool>(root->getProperty("stereo_input"));

  var_to_gate(root->getProperty("gate"), p.gate);

  if (const auto* c = root->getProperty("calibration").getDynamicObject())
  {
    if (c->hasProperty("input_calib_enabled")) p.calibration.input_calib_enabled = static_cast<bool>(c->getProperty("input_calib_enabled"));
    if (c->hasProperty("interface_input_dbu")) p.calibration.interface_input_dbu = static_cast<double>(c->getProperty("interface_input_dbu"));
    if (c->hasProperty("output_norm_enabled")) p.calibration.output_norm_enabled = static_cast<bool>(c->getProperty("output_norm_enabled"));
    if (c->hasProperty("target_lufs")) p.calibration.target_lufs = static_cast<double>(c->getProperty("target_lufs"));
    p.calibration.manual_input_trim_db = static_cast<float>(c->getProperty("manual_input_trim_db"));
    p.calibration.manual_input_trim_r_db = c->hasProperty("manual_input_trim_r_db")
                                               ? static_cast<float>(c->getProperty("manual_input_trim_r_db"))
                                               : p.calibration.manual_input_trim_db;
    p.calibration.input_trim_linked = c->hasProperty("input_trim_linked")
                                          ? static_cast<bool>(c->getProperty("input_trim_linked"))
                                          : true;
    p.calibration.manual_output_trim_db = static_cast<float>(c->getProperty("manual_output_trim_db"));
  }

  if (const auto* sp = root->getProperty("split").getDynamicObject())
  {
    p.split.mode = static_cast<core::SplitMode>(static_cast<int>(sp->getProperty("mode")));
    if (sp->hasProperty("crossover_hz")) p.split.crossover_hz = static_cast<float>(sp->getProperty("crossover_hz"));
    if (sp->hasProperty("split_col")) p.split.split_col = static_cast<int>(sp->getProperty("split_col"));
    if (sp->hasProperty("merge_col")) p.split.merge_col = static_cast<int>(sp->getProperty("merge_col"));
    if (!root->hasProperty("stereo_input") && p.split.mode == core::SplitMode::StereoLR)
      p.stereo_input = true;
  }

  if (const auto* ms = root->getProperty("mono_splits").getArray())
  {
    for (int i = 0; i < std::min(core::SignalGraph::kMaxSplits, ms->size()); ++i)
      var_to_seg((*ms)[i], p.mono_splits[static_cast<std::size_t>(i)]);
  }
  else if (p.split.mode == core::SplitMode::Y || p.split.mode == core::SplitMode::Crossover)
  {
    // Backward compatibility with v1 presets.
    p.mono_splits[0].enabled = true;
    p.mono_splits[0].mode = p.split.mode;
    p.mono_splits[0].split_col = p.split.split_col;
    p.mono_splits[0].merge_col = p.split.merge_col;
    p.mono_splits[0].crossover_hz = p.split.crossover_hz;
  }

  if (const auto* ss = root->getProperty("stereo_splits").getArray())
  {
    for (int i = 0; i < std::min(2, ss->size()); ++i)
      var_to_seg((*ss)[i], p.stereo_splits[static_cast<std::size_t>(i)]);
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
    for (int path = 0; path < std::min(core::SignalGraph::kMaxRows, paths_arr->size()); ++path)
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
            s.asset_path = (library && s.kind != core::BlockKind::Gate)
                               ? library->resolve_portable_path(ak, stored)
                               : stored;
            var_to_nam(so->getProperty("nam"), s.nam);
            var_to_ir(so->getProperty("ir"), s.ir);
            var_to_gate(so->getProperty("gate"), s.gate);
            if (so->hasProperty("gate_raw_di_key"))
              s.gate_raw_di_key = static_cast<bool>(so->getProperty("gate_raw_di_key"));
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
