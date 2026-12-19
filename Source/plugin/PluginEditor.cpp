#include "plugin/PluginEditor.h"
#include "plugin/PluginProcessor.h"
#include "core/WavLoader.h"
#include "ui/KnobLogic.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace namevo::plugin
{
namespace
{
using namespace ui;

float get_param_val(juce::AudioProcessorValueTreeState& apvts, const juce::String& id) noexcept
{
  if (auto* p = apvts.getRawParameterValue(id))
    return p->load(std::memory_order_relaxed);
  return 0.0f;
}

float get_param_norm(juce::AudioProcessorValueTreeState& apvts, const juce::String& id) noexcept
{
  if (auto* p = apvts.getParameter(id))
    return p->getValue();
  return 0.0f;
}

float get_param_default_norm(juce::AudioProcessorValueTreeState& apvts, const juce::String& id) noexcept
{
  if (auto* p = apvts.getParameter(id))
    return p->getDefaultValue();
  return 0.5f;
}

void mirror_linked_in_trim(juce::AudioProcessorValueTreeState& apvts, const juce::String& id, float norm, bool with_gesture)
{
  if ((id != "in_trim_db" && id != "in_trim_r_db") || get_param_val(apvts, "in_trim_link") <= 0.5f)
    return;
  const juce::String other = (id == "in_trim_db") ? "in_trim_r_db" : "in_trim_db";
  if (auto* op = apvts.getParameter(other))
  {
    if (with_gesture) op->beginChangeGesture();
    op->setValueNotifyingHost(std::clamp(norm, 0.0f, 1.0f));
    if (with_gesture) op->endChangeGesture();
  }
}

void set_param_norm(juce::AudioProcessorValueTreeState& apvts, const juce::String& id, float norm)
{
  const float c = std::clamp(norm, 0.0f, 1.0f);
  if (auto* p = apvts.getParameter(id))
  {
    p->beginChangeGesture();
    p->setValueNotifyingHost(c);
    p->endChangeGesture();
  }
  mirror_linked_in_trim(apvts, id, c, true);
}

void set_param_norm_drag(juce::AudioProcessorValueTreeState& apvts, const juce::String& id, float norm)
{
  const float c = std::clamp(norm, 0.0f, 1.0f);
  if (auto* p = apvts.getParameter(id))
    p->setValueNotifyingHost(c);
  mirror_linked_in_trim(apvts, id, c, false);
}

void set_param_plain(juce::AudioProcessorValueTreeState& apvts, const juce::String& id, float plain)
{
  if (auto* p = apvts.getParameter(id))
  {
    const float n = p->convertTo0to1(plain);
    p->beginChangeGesture();
    p->setValueNotifyingHost(n);
    p->endChangeGesture();
    mirror_linked_in_trim(apvts, id, n, true);
  }
}

void toggle_bool_param(juce::AudioProcessorValueTreeState& apvts, const juce::String& id)
{
  const bool cur = get_param_val(apvts, id) > 0.5f;
  set_param_plain(apvts, id, cur ? 0.0f : 1.0f);
}

struct IfacePreset
{
  const char* name;
  float max_dbu;
};

// Verified manufacturer Hi-Z Instrument Input maximum input levels (dBu at minimum gain).
constexpr IfacePreset kIfacePresets[] = {
  {"Focusrite Scarlett (3rd Gen)",     12.5f},
  {"Focusrite Scarlett (4th Gen)",     12.0f},
  {"Focusrite Clarett / Clarett+",     15.0f},
  {"UA Apollo Twin / Solo / X",        12.2f},
  {"UA Volt (1/2/176/276/476)",        12.5f},
  {"Audient iD4 / iD14 / iD24 (MKII)", 12.0f},
  {"Audient iD4 / iD14 (MKI)",          8.0f},
  {"Audient EVO 4 / 8 / 16",           10.0f},
  {"MOTU M2 / M4 / M6",                16.0f},
  {"MOTU UltraLite-mk5",               15.0f},
  {"SSL 2 / 2+ (MKI & MKII)",          15.0f},
  {"RME Babyface Pro / Pro FS",        13.0f},
  {"RME Fireface UCX II / UFX",        13.0f},
  {"Steinberg UR22C / UR44C",          10.7f},
  {"PreSonus Studio 24c / 26c / 68c",  15.0f},
  {"PreSonus AudioBox USB 96",         10.0f},
  {"Arturia MiniFuse 1 / 2 / 4",       11.5f},
  {"IK Multimedia AXE I/O / Solo",     11.0f},
  {"Behringer UMC202/204/404HD (Pad)", 11.0f},
  {"NI Komplete Audio 1 / 2 / 6",      10.0f},
  {"Line 6 Helix / HX Stomp",          11.0f}
};
constexpr int kNumIfacePresets = static_cast<int>(std::size(kIfacePresets));

const char* template_name(int idx) noexcept
{
  constexpr const char* kNames[4] = {
    "Single Amp + Cab", "Dual Stereo Amp", "Dual Blended Cab", "Bass Crossover Split"
  };
  return kNames[std::clamp(idx, 0, 3)];
}
} // namespace

NamEvoAudioProcessorEditor::NamEvoAudioProcessorEditor(NamEvoAudioProcessor& processor)
    : AudioProcessorEditor(&processor), processor_(processor), fonts_(Fonts::load())
{
  setOpaque(true);
  setWantsKeyboardFocus(true);
  setResizable(true, true);
  setResizeLimits(840, 480, 2240, 1280);
  if (auto* c = getConstrainer())
    c->setFixedAspectRatio(static_cast<double>(Layout::kWidth) / static_cast<double>(Layout::kHeight));
  setSize(static_cast<int>(Layout::kWidth), static_cast<int>(Layout::kHeight));
  refresh_state();
  startTimerHz(60);
}

NamEvoAudioProcessorEditor::~NamEvoAudioProcessorEditor()
{
  stopTimer();
  processor_.engine().tuner().set_enabled(false);
}

juce::Point<float> NamEvoAudioProcessorEditor::to_design(juce::Point<float> px) const noexcept
{
  const float w = std::max(1.0f, static_cast<float>(getWidth()));
  const float h = std::max(1.0f, static_cast<float>(getHeight()));
  const float s = std::min(w / Layout::kWidth, h / Layout::kHeight);
  const float ox = (w - Layout::kWidth * s) * 0.5f;
  const float oy = (h - Layout::kHeight * s) * 0.5f;
  return {(px.x - ox) / std::max(1e-4f, s), (px.y - oy) / std::max(1e-4f, s)};
}

void NamEvoAudioProcessorEditor::set_snapshot_view(InspectorTarget target, int path, int slot,
                                                   OverlayKind overlay, const juce::String& preset_title)
{
  state_.selected_target = target;
  state_.selected_path = std::clamp(path, 0, core::SignalGraph::kMaxRows - 1);
  state_.selected_slot = std::clamp(slot, 0, core::SignalGraph::kMaxCols - 1);
  if (overlay == OverlayKind::Tone3000)
  {
    open_t3k_browser();
  }
  else
  {
    state_.open_overlay = overlay;
    refresh_state();
  }
  if (preset_title.isNotEmpty())
    state_.preset_name = preset_title;
}

void NamEvoAudioProcessorEditor::refresh_state()
{
  auto& ap = processor_.apvts();
  auto& eng = processor_.engine();

  state_.active_ab = processor_.active_ab();
  state_.preset_name = processor_.active_preset_name();
  state_.preset_dirty = processor_.preset_dirty();
  state_.preset_is_user = processor_.active_preset_is_user();
  state_.preset_active_path = processor_.active_preset_file().getFullPathName();
  if (state_.preset_toast_ticks > 0)
    --state_.preset_toast_ticks;
  if (state_.global_toast_ticks > 0)
    --state_.global_toast_ticks;
  if (const auto pending_toast = processor_.consume_pending_toast(); pending_toast.isNotEmpty())
  {
    state_.global_toast = pending_toast;
    state_.global_toast_ticks = 300; // ~5 s at 60 Hz with smooth fade-out
    state_.global_toast_warning = true;
  }

  // Poll lock-free MIDI Tuner toggle & MIDI Learn completion.
  if (processor_.consume_midi_tuner_toggle())
    state_.open_overlay = (state_.open_overlay == OverlayKind::Tuner) ? OverlayKind::None : OverlayKind::Tuner;

  juce::String midi_bound_msg;
  if (processor_.midi_mapper().poll_learn_completion(midi_bound_msg))
  {
    state_.global_toast = midi_bound_msg;
    state_.global_toast_ticks = 220;
    state_.global_toast_warning = false;
  }
  state_.midi_learning = processor_.midi_mapper().is_learning();
  state_.midi_learn_target_label = state_.midi_learning ? processor_.midi_mapper().learn_request().display_name : juce::String{};
  state_.midi_pc_switches_presets = processor_.midi_mapper().pc_switches_presets();
  if (state_.open_overlay == OverlayKind::Midi)
    state_.midi_bindings = processor_.midi_mapper().bindings();

  state_.t3k_signed_in = processor_.t3k().is_signed_in();
  state_.t3k_signing_in = processor_.t3k().is_signing_in();
  state_.t3k_has_client_id = processor_.t3k().has_client_id();
  state_.t3k_username = processor_.t3k().username();
  state_.t3k_caret_visible = (((juce::Time::getMillisecondCounter() - t3k_caret_reset_ms_) / 530u) % 2u) == 0u;
  const bool rec_now = processor_.engine().is_clip_recording();
  state_.t3k_recording = rec_now;
  state_.t3k_record_sec = processor_.engine().clip_recorded_seconds();
  if (t3k_was_recording_ && !rec_now)
  {
    // 10-second live capture cap reached automatically: submit the clip to Tone2Vec!
    t3k_was_recording_ = false;
    double sr = 48000.0;
    auto samples = processor_.engine().stop_clip_capture(sr);
    if (samples.size() >= static_cast<std::size_t>(sr * 2.0))
      run_t3k_audio_match(std::move(samples), sr, "Live Clip");
  }
  else
  {
    t3k_was_recording_ = rec_now;
  }
  state_.stereo_input = (get_param_val(ap, "stereo_input") > 0.5f) ||
                        (static_cast<int>(std::lround(get_param_val(ap, "split_mode"))) == 2);
  state_.split_mode = static_cast<core::SplitMode>(static_cast<int>(std::lround(get_param_val(ap, "split_mode"))));
  state_.split_col = static_cast<int>(std::lround(get_param_val(ap, "split_col")));
  state_.merge_col = static_cast<int>(std::lround(get_param_val(ap, "merge_col")));
  state_.selected_split_idx = selected_split_idx_;
  state_.selected_stereo_lane = selected_stereo_lane_;
  state_.split_segments[0].enabled = !state_.stereo_input && (state_.split_mode == core::SplitMode::Y || state_.split_mode == core::SplitMode::Crossover);
  state_.split_segments[0].mode = (state_.split_mode == core::SplitMode::Crossover) ? core::SplitMode::Crossover : core::SplitMode::Y;
  state_.split_segments[0].split_col = state_.split_col;
  state_.split_segments[0].merge_col = state_.merge_col;
  for (int i = 1; i < core::SignalGraph::kMaxSplits; ++i)
  {
    const juce::String spfx = "split" + juce::String(i) + "_";
    auto& seg = state_.split_segments[static_cast<std::size_t>(i)];
    seg.enabled = !state_.stereo_input && (get_param_val(ap, spfx + "en") > 0.5f);
    seg.mode = (get_param_val(ap, spfx + "mode") > 0.5f) ? core::SplitMode::Crossover : core::SplitMode::Y;
    seg.split_col = static_cast<int>(std::lround(get_param_val(ap, spfx + "sc")));
    seg.merge_col = static_cast<int>(std::lround(get_param_val(ap, spfx + "mc")));
  }
  for (int i = 0; i < 2; ++i)
  {
    const juce::String spfx = "st_split" + juce::String(i) + "_";
    auto& seg = state_.stereo_splits[static_cast<std::size_t>(i)];
    seg.enabled = state_.stereo_input && (get_param_val(ap, spfx + "en") > 0.5f);
    seg.mode = (get_param_val(ap, spfx + "mode") > 0.5f) ? core::SplitMode::Crossover : core::SplitMode::Y;
    seg.split_col = static_cast<int>(std::lround(get_param_val(ap, spfx + "sc")));
    seg.merge_col = static_cast<int>(std::lround(get_param_val(ap, spfx + "mc")));
  }
  state_.phase_correlation = eng.graph().phase_correlation();
  state_.last_phase = processor_.last_phase_result();

  state_.in_meter = eng.input_meter_snapshot();
  state_.out_meter = eng.output_meter_snapshot();

  // Calm peak-hold + ~6 Hz numeric dB readouts so digits stay readable while bars stay snappy at 60 Hz.
  auto update_peak_hold = [](float raw_db, float& hold_db, int& hold_frames)
  {
    if (raw_db >= hold_db)
    {
      hold_db = raw_db;
      hold_frames = 36; // 600 ms hold at 60 Hz
    }
    else if (hold_frames > 0)
    {
      --hold_frames;
    }
    else
    {
      hold_db = std::max(raw_db, hold_db - 0.18f); // gentle ~11 dB/s release
    }
  };

  const float raw_top_db = std::max(state_.out_meter.true_peak_l_db, state_.out_meter.true_peak_r_db);
  const float raw_rms_db = 0.5f * (state_.out_meter.rms_l_db + state_.out_meter.rms_r_db);
  const bool new_peak = (raw_top_db > hold_top_db_ + 0.2f) ||
                        (state_.out_meter.peak_l_db > hold_peak_l_db_ + 0.2f) ||
                        (state_.out_meter.peak_r_db > hold_peak_r_db_ + 0.2f);
  update_peak_hold(raw_top_db, hold_top_db_, hold_top_frames_);
  update_peak_hold(state_.out_meter.peak_l_db, hold_peak_l_db_, hold_l_frames_);
  update_peak_hold(state_.out_meter.peak_r_db, hold_peak_r_db_, hold_r_frames_);
  if (raw_rms_db <= -99.0f)
    smooth_rms_db_ = -120.0f;
  else if (smooth_rms_db_ <= -99.0f)
    smooth_rms_db_ = raw_rms_db;
  else
    smooth_rms_db_ += 0.08f * (raw_rms_db - smooth_rms_db_);

  if (++meter_text_tick_ >= 10 || new_peak) // ~6 Hz numeric refresh (every 166 ms) or instant on new peak
  {
    meter_text_tick_ = 0;
    state_.display_top_db = hold_top_db_;
    state_.display_peak_l_db = hold_peak_l_db_;
    state_.display_peak_r_db = hold_peak_r_db_;
    state_.display_rms_db = smooth_rms_db_;
  }

  state_.is_standalone = (on_open_audio_settings_ != nullptr);
  state_.lufs = eng.lufs_snapshot();
  state_.resource = eng.resource_snapshot();
  state_.gate_tel = eng.noise_gate_telemetry();
  state_.limiter_gr_db = eng.safety_limiter().gain_reduction_db();
  state_.limiter_enabled = get_param_val(ap, "safety_limiter") > 0.5f;
  state_.input_muted = get_param_val(ap, "input_mute") < 0.5f;
  state_.output_muted = get_param_val(ap, "output_mute") < 0.5f;
  state_.meter_mode_db = get_param_val(ap, "meter_mode") > 0.5f;
  state_.matching_lr = eng.is_matching_lr();
  state_.gate_enabled = get_param_val(ap, "gate_on") > 0.5f;
  state_.gate_multiband = get_param_val(ap, "gate_multiband") > 0.5f;

  const bool tuner_open = (state_.open_overlay == OverlayKind::Tuner);
  eng.tuner().set_enabled(tuner_open);
  state_.tuner = tuner_open ? eng.tuner().analyze() : core::TunerResult{};

  // Update slot card views (all 4 rows).
  for (int p = 0; p < core::SignalGraph::kMaxRows; ++p)
  {
    for (int s = 0; s < core::SignalGraph::kMaxBlocksPerPath; ++s)
    {
      auto& cv = state_.slots[static_cast<std::size_t>(p)][static_cast<std::size_t>(s)];
      cv.enabled = get_param_val(ap, NamEvoAudioProcessor::slot_param_id(p, s, "en")) > 0.5f;
      const int kind_idx = static_cast<int>(std::lround(get_param_val(ap, NamEvoAudioProcessor::slot_param_id(p, s, "kind"))));
      cv.kind = (kind_idx == 1) ? core::BlockKind::Ir
                                : ((kind_idx == 2) ? core::BlockKind::Gate : core::BlockKind::Nam);
      const auto path_str = processor_.slot_asset_path(p, s);
      cv.has_asset = (cv.kind != core::BlockKind::Gate) && path_str.isNotEmpty();

      if (cv.kind == core::BlockKind::Nam)
      {
        cv.bypassed = get_param_val(ap, NamEvoAudioProcessor::slot_param_id(p, s, "nam_byp")) < 0.5f;
        cv.title = cv.has_asset ? juce::File(path_str).getFileNameWithoutExtension() : "Load .nam model...";
        cv.subtitle = "";
      }
      else if (cv.kind == core::BlockKind::Ir)
      {
        cv.bypassed = get_param_val(ap, NamEvoAudioProcessor::slot_param_id(p, s, "ir_byp")) < 0.5f;
        cv.title = cv.has_asset ? juce::File(path_str).getFileNameWithoutExtension() : "Load .wav IR...";
        cv.subtitle = "";
      }
      else
      {
        cv.bypassed = get_param_val(ap, NamEvoAudioProcessor::slot_param_id(p, s, "gate_byp")) < 0.5f;
        cv.title = "Gate Block";
        cv.subtitle = "";
      }
    }
  }

  // Refresh 2-pane full-canvas folder tree & file list when Library overlay is open.
  if (state_.open_overlay == OverlayKind::Library)
  {
    const auto roots = processor_.library().roots(state_.library_tab);
    state_.library_roots.clear();
    for (const auto& r : roots)
      state_.library_roots.push_back(r.getFullPathName());

    state_.library_folders.clear();
    state_.library_rows.clear();
    state_.library_breadcrumbs.clear();
    const juce::String active_asset = processor_.slot_asset_path(state_.selected_path, state_.selected_slot);

    const auto trees = processor_.library().folder_trees(state_.library_tab);
    auto count_files = [](const auto& self, const FolderNode& n) -> int
    {
      int c = static_cast<int>(n.files.size());
      for (const auto& sub : n.subfolders)
        c += self(self, sub);
      return c;
    };
    auto has_active_under = [&](const auto& self, const FolderNode& n) -> bool
    {
      if (active_asset.isEmpty()) return false;
      for (const auto& f : n.files)
        if (f.full_path == active_asset) return true;
      for (const auto& sub : n.subfolders)
        if (self(self, sub)) return true;
      return false;
    };

    int total_all = 0;
    bool any_active = false;
    for (const auto& t : trees)
    {
      total_all += count_files(count_files, t);
      if (has_active_under(has_active_under, t))
        any_active = true;
    }

    {
      LibraryFolderRow all_row{};
      all_row.name = "All Files";
      all_row.full_path = {};
      all_row.depth = 0;
      all_row.file_count = total_all;
      all_row.is_root = false;
      all_row.is_selected = state_.library_current_dir.isEmpty();
      all_row.has_active_child = any_active;
      state_.library_folders.push_back(std::move(all_row));
    }

    const FolderNode* cur_node = nullptr;
    auto find_cur_node = [&](const auto& self, const FolderNode& n) -> void
    {
      if (state_.library_current_dir.isNotEmpty() && n.full_path == state_.library_current_dir)
      {
        cur_node = &n;
        return;
      }
      for (const auto& sub : n.subfolders)
      {
        self(self, sub);
        if (cur_node != nullptr) return;
      }
    };
    auto walk_folders = [&](const auto& self, const FolderNode& n, int depth) -> void
    {
      const int fc = count_files(count_files, n);
      if (depth > 0 && fc <= 0)
        return;
      bool has_kids = false;
      for (const auto& sub : n.subfolders)
      {
        if (count_files(count_files, sub) > 0)
        {
          has_kids = true;
          break;
        }
      }
      const bool is_exp = has_kids && (expanded_library_dirs_.count(n.full_path) > 0);

      LibraryFolderRow fr{};
      fr.name = n.name;
      fr.full_path = n.full_path;
      fr.depth = depth;
      fr.file_count = fc;
      fr.is_root = (depth == 0);
      fr.is_selected = (state_.library_current_dir.isNotEmpty() && n.full_path == state_.library_current_dir);
      fr.has_active_child = has_active_under(has_active_under, n);
      fr.has_children = has_kids;
      fr.expanded = is_exp;
      if (fr.is_selected)
        cur_node = &n;
      state_.library_folders.push_back(std::move(fr));
      if (is_exp)
      {
        for (const auto& sub : n.subfolders)
          self(self, sub, depth + 1);
      }
    };
    for (const auto& t : trees)
    {
      walk_folders(walk_folders, t, 0);
      if (cur_node == nullptr)
        find_cur_node(find_cur_node, t);
    }

    if (state_.library_current_dir.isNotEmpty() && cur_node == nullptr)
    {
      state_.library_current_dir = {};
      if (!state_.library_folders.empty())
        state_.library_folders[0].is_selected = true;
    }

    if (state_.library_search.trim().isNotEmpty())
    {
      const auto matches = processor_.library().search(state_.library_tab, state_.library_search.trim(), false);
      for (const auto& e : matches)
      {
        LibraryRow row{};
        row.is_folder = false;
        row.is_active = active_asset.isNotEmpty() && (e.full_path == active_asset);
        row.name = e.name;
        row.full_path = e.full_path;
        row.meta = e.folder_rel;
        state_.library_rows.push_back(std::move(row));
      }
      state_.library_breadcrumbs.push_back("Search results");
    }
    else if (cur_node == nullptr)
    {
      const auto all_files = processor_.library().search(state_.library_tab, "", false);
      for (const auto& e : all_files)
      {
        LibraryRow row{};
        row.is_folder = false;
        row.is_active = active_asset.isNotEmpty() && (e.full_path == active_asset);
        row.name = e.name;
        row.full_path = e.full_path;
        row.meta = e.folder_rel;
        state_.library_rows.push_back(std::move(row));
      }
      state_.library_breadcrumbs.push_back("All Folders");
    }
    else
    {
      auto collect_files = [&](const auto& self, const FolderNode& n, const juce::String& rel) -> void
      {
        for (const auto& f : n.files)
        {
          LibraryRow row{};
          row.is_folder = false;
          row.is_active = active_asset.isNotEmpty() && (f.full_path == active_asset);
          row.name = f.name;
          row.full_path = f.full_path;
          row.meta = rel;
          state_.library_rows.push_back(std::move(row));
        }
        for (const auto& sub : n.subfolders)
          self(self, sub, rel.isEmpty() ? sub.name : (rel + "/" + sub.name));
      };
      collect_files(collect_files, *cur_node, {});
      state_.library_breadcrumbs.push_back(cur_node->name);
    }

    const int n_files = static_cast<int>(state_.library_rows.size());
    state_.library_count_text = juce::String(n_files) + (n_files == 1 ? " file" : " files");
    const int max_fscroll = std::max(0, static_cast<int>(state_.library_folders.size()) - 12);
    state_.library_folder_scroll = std::clamp(state_.library_folder_scroll, 0, max_fscroll);
    const int max_scroll = std::max(0, n_files - 10);
    state_.library_scroll = std::clamp(state_.library_scroll, 0, max_scroll);
  }

  rebuild_inspector_controls();
}

void NamEvoAudioProcessorEditor::rebuild_inspector_controls()
{
  auto& ap = processor_.apvts();
  state_.inspector_groups.clear();
  state_.inspector_capsules.clear();
  state_.inspector_pills.clear();
  state_.inspector_knobs.clear();
  state_.inspector_subtitle = "";
  state_.inspector_asset_card_visible = false;
  state_.inspector_asset_has_file = false;
  state_.inspector_asset_is_t3k = false;
  state_.inspector_asset_is_ir = false;
  state_.inspector_asset_name = {};
  state_.inspector_asset_sub = {};
  state_.inspector_asset_creator = {};
  state_.inspector_asset_gear = {};

  const auto hdr = Layout::inspectorHeaderRect();
  // Align Tier 1 flush with the top of the right-side knob cards (hdr.y + 4.0f).
  const float tier1_y = hdr.y + 4.0f;
  const float tier2_y = hdr.y + 50.0f;

  auto add_knob = [&](int idx, int total, const juce::String& pid, const juce::String& label,
                      const juce::String& val_text, uint32_t accent, bool bipolar = false,
                      bool disabled = false, bool has_card = true) -> RectF
  {
    KnobView k{};
    k.rect = Layout::inspectorKnobRect(idx, total);
    k.param_id = pid;
    k.label = label;
    k.value_text = val_text;
    k.norm = get_param_norm(ap, pid);
    k.default_norm = get_param_default_norm(ap, pid);
    k.accent = accent;
    k.bipolar = bipolar;
    k.hovered = (state_.hovered_id == pid);
    k.dragging = (dragging_param_ == pid);
    k.disabled = disabled;
    k.has_card = has_card;
    k.editing = (editing_knob_param_ == pid);
    if (k.editing)
    {
      k.edit_text = editing_knob_text_;
      k.edit_select_all = editing_knob_select_all_;
    }
    state_.inspector_knobs.push_back(std::move(k));
    return state_.inspector_knobs.back().rect;
  };

  auto add_group = [&](int first_idx, int last_idx, int total, const juce::String& tag = "") -> RectF
  {
    const auto r0 = Layout::inspectorKnobRect(first_idx, total);
    const auto r1 = Layout::inspectorKnobRect(last_idx, total);
    const RectF g{r0.x, r0.y, r1.right() - r0.x, r0.h};
    state_.inspector_groups.push_back({g, tag});
    return g;
  };

  auto add_pill = [&](float x, float y, float w, float h, const juce::String& id,
                      const juce::String& lbl, bool active, uint32_t accent,
                      PillIcon icon = PillIcon::None, PillStyle style = PillStyle::Normal,
                      uint32_t border_col = 0)
  {
    state_.inspector_pills.push_back({{x, y, w, h}, id, lbl, active, accent,
                                      state_.hovered_id == id, icon, style, border_col});
  };

  auto add_mini_pwr = [&](const RectF& card_r, const juce::String& id, bool active, uint32_t accent)
  {
    add_pill(card_r.right() - 25.0f, card_r.y + 6.0f, 18.0f, 18.0f, id, "", active, accent,
             PillIcon::None, PillStyle::MiniPower);
  };

  if (state_.selected_target == InspectorTarget::Slot)
  {
    const int p = state_.selected_path;
    const int s = state_.selected_slot;
    const auto& card = state_.slots[static_cast<std::size_t>(p)][static_cast<std::size_t>(s)];

    if (!card.enabled)
    {
      state_.inspector_title = "Add Block";
      const auto insp = Layout::inspectorCardRect();
      const float bw = 132.0f;
      const float bh = 38.0f;
      const float gap = 12.0f;
      const float start_x = insp.cx() - (bw * 3.0f + gap * 2.0f) * 0.5f;
      const float by = insp.y + 94.0f;
      add_pill(start_x,                  by, bw, bh, "slot_add_nam",  "+ NAM Block",  false, palette::white);
      add_pill(start_x + bw + gap,       by, bw, bh, "slot_add_ir",   "+ IR Block",   false, palette::white);
      add_pill(start_x + (bw + gap) * 2, by, bw, bh, "slot_add_gate", "+ Gate Block", false, palette::white);
      return;
    }

    if (card.kind == core::BlockKind::Nam)
    {
      state_.inspector_title = "NAM Block";

      const auto pid = [&](const char* suf) { return NamEvoAudioProcessor::slot_param_id(p, s, suf); };
      const int os = static_cast<int>(std::lround(get_param_val(ap, pid("nam_os"))));
      const int qual = static_cast<int>(std::lround(get_param_val(ap, pid("nam_qual"))));
      const bool post = get_param_val(ap, pid("nam_eq_pos")) > 0.5f;
      const bool tight = get_param_val(ap, pid("nam_tight_on")) > 0.5f;
      const bool byp = get_param_val(ap, pid("nam_byp")) < 0.5f;
      const bool nam_muted = get_param_val(ap, pid("nam_mute")) < 0.5f;

      // Tier 1 (exact 340 px): Title + Full chip | [1x|2x|4x] capsule + Trash + Power (flush right).
      add_pill(hdr.x + 96.0f, tier1_y + 2.0f, 44.0f, 24.0f, "nam_qual",
               qual == 1 ? "Lite" : (qual == 2 ? "Auto" : "Full"), false, palette::white);

      const float pwr_x = hdr.right() - 28.0f;
      const float trash_x = pwr_x - 34.0f;
      const RectF os_cap{trash_x - 104.0f, tier1_y, 96.0f, 28.0f};
      state_.inspector_capsules.push_back({os_cap, palette::card});
      const float seg_w = (os_cap.w - 4.0f) / 3.0f;
      add_pill(os_cap.x + 2.0f,               os_cap.y + 2.0f, seg_w, 24.0f, "nam_os_1", "1x", os == 0, palette::text, PillIcon::None, PillStyle::CapsuleSeg);
      add_pill(os_cap.x + 2.0f + seg_w,       os_cap.y + 2.0f, seg_w, 24.0f, "nam_os_2", "2x", os == 1, palette::text, PillIcon::None, PillStyle::CapsuleSeg);
      add_pill(os_cap.x + 2.0f + seg_w * 2.f, os_cap.y + 2.0f, seg_w, 24.0f, "nam_os_4", "4x", os == 2, palette::text, PillIcon::None, PillStyle::CapsuleSeg);

      add_pill(trash_x, tier1_y, 28.0f, 28.0f, "slot_remove", "", false, palette::namRed, PillIcon::Trash);
      add_pill(pwr_x,   tier1_y, 28.0f, 28.0f, "slot_bypass", "", !byp,  palette::namRed, PillIcon::Power);

      // Active Model Card (340 x 120 px, flush bottom with right knob cards) + compact < > steppers top-right.
      const auto raw_path = processor_.slot_asset_path(p, s);
      const juce::File af(raw_path);
      const bool from_t3k = raw_path.isNotEmpty() && af.isAChildOf(T3kClient::cache_root_dir());
      state_.inspector_asset_card_visible = true;
      state_.inspector_asset_has_file = card.has_asset;
      state_.inspector_asset_is_t3k = from_t3k;
      state_.inspector_asset_is_ir = false;
      state_.inspector_asset_name = card.title;
      if (from_t3k)
      {
        const auto dn = af.getParentDirectory().getFileName();
        const int tid = dn.startsWithIgnoreCase("tone_") ? dn.substring(5).getIntValue() : 0;
        const auto meta = processor_.t3k().cached_pack_meta(tid);
        state_.inspector_asset_sub = meta.title;
        state_.inspector_asset_creator = meta.creator.isNotEmpty() ? ("@" + meta.creator) : "";
        state_.inspector_asset_gear = meta.gear.isNotEmpty() ? meta.gear : "NAM A2";
      }
      else
      {
        state_.inspector_asset_sub = raw_path.isNotEmpty() ? af.getParentDirectory().getFileName() : "";
        state_.inspector_asset_creator = {};
        state_.inspector_asset_gear = "NAM";
      }

      const float card_y = hdr.y + 44.0f;
      add_pill(hdr.right() - 62.0f, card_y + 10.0f, 24.0f, 24.0f, "slot_prev", "", false, palette::white, PillIcon::Prev);
      add_pill(hdr.right() - 34.0f, card_y + 10.0f, 24.0f, 24.0f, "slot_next", "", false, palette::white, PillIcon::Next);

      // Right knobs: Gain | Tight (with top-right power dot) | Unified EQ card (Pre|Post) | Level.
      add_knob(0, 6, pid("nam_gain"), "Gain", KnobLogic::format_db(get_param_val(ap, pid("nam_gain"))), palette::namRed, true);

      const auto tight_r = add_knob(1, 6, pid("nam_tight_hz"), "Tight",
                                    KnobLogic::format_hz(get_param_val(ap, pid("nam_tight_hz"))),
                                    palette::namRed, false, !tight);
      add_mini_pwr(tight_r, "nam_tight", tight, palette::namRed);

      const auto eq_g = add_group(2, 4, 6, "EQ");
      const RectF pre_btn{eq_g.right() - 52.0f, eq_g.y + 7.0f, 40.0f, 20.0f};
      state_.inspector_capsules.push_back({pre_btn, palette::well});
      add_pill(pre_btn.x, pre_btn.y, pre_btn.w, pre_btn.h, "nam_eq_pos", "Pre", !post, palette::text, PillIcon::None, PillStyle::MiniSeg);

      add_knob(2, 6, pid("nam_bass"),   "Bass",   KnobLogic::format_db(get_param_val(ap, pid("nam_bass"))),   palette::namRed, true, false, false);
      state_.inspector_knobs.back().rect.x += 16.0f;
      add_knob(3, 6, pid("nam_mid"),    "Mid",    KnobLogic::format_db(get_param_val(ap, pid("nam_mid"))),    palette::namRed, true, false, false);
      add_knob(4, 6, pid("nam_treble"), "Treble", KnobLogic::format_db(get_param_val(ap, pid("nam_treble"))), palette::namRed, true, false, false);
      state_.inspector_knobs.back().rect.x -= 16.0f;
      const auto lvl_r = add_knob(5, 6, pid("nam_lvl"), "Level",
                                  nam_muted ? "MUTED" : KnobLogic::format_db(get_param_val(ap, pid("nam_lvl"))),
                                  palette::namRed, true, nam_muted);
      add_pill(lvl_r.right() - 32.0f, lvl_r.y + 6.0f, 26.0f, 26.0f, "nam_mute", "",
               nam_muted, palette::namRed, nam_muted ? PillIcon::SpeakerMuted : PillIcon::SpeakerOn);
    }
    else if (card.kind == core::BlockKind::Ir)
    {
      state_.inspector_title = "IR Block";

      const auto pid = [&](const char* suf) { return NamEvoAudioProcessor::slot_param_id(p, s, suf); };
      const bool pol = get_param_val(ap, pid("ir_pol")) > 0.5f;
      const bool byp = get_param_val(ap, pid("ir_byp")) < 0.5f;
      const bool ir_muted = get_param_val(ap, pid("ir_mute")) < 0.5f;

      // Tier 1: Title | Phase Inv + Trash + Power (flush right at 340 px).
      const float pwr_x = hdr.right() - 28.0f;
      const float trash_x = pwr_x - 34.0f;
      add_pill(trash_x - 76.0f, tier1_y + 2.0f, 70.0f, 24.0f, "ir_pol", "Phase Inv", pol, palette::namRed);
      add_pill(trash_x,         tier1_y,        28.0f, 28.0f, "slot_remove", "", false, palette::namRed, PillIcon::Trash);
      add_pill(pwr_x,           tier1_y,        28.0f, 28.0f, "slot_bypass", "", !byp,  palette::irBlue, PillIcon::Power);

      // Active IR Card (340 x 120 px, flush bottom with right knob cards) + compact < > steppers top-right.
      const auto raw_path = processor_.slot_asset_path(p, s);
      const juce::File af(raw_path);
      const bool from_t3k = raw_path.isNotEmpty() && af.isAChildOf(T3kClient::cache_root_dir());
      state_.inspector_asset_card_visible = true;
      state_.inspector_asset_has_file = card.has_asset;
      state_.inspector_asset_is_t3k = from_t3k;
      state_.inspector_asset_is_ir = true;
      state_.inspector_asset_name = card.title;
      if (from_t3k)
      {
        const auto dn = af.getParentDirectory().getFileName();
        const int tid = dn.startsWithIgnoreCase("tone_") ? dn.substring(5).getIntValue() : 0;
        const auto meta = processor_.t3k().cached_pack_meta(tid);
        state_.inspector_asset_sub = meta.title;
        state_.inspector_asset_creator = meta.creator.isNotEmpty() ? ("@" + meta.creator) : "";
        state_.inspector_asset_gear = meta.gear.isNotEmpty() ? meta.gear : "IR";
      }
      else
      {
        state_.inspector_asset_sub = raw_path.isNotEmpty() ? af.getParentDirectory().getFileName() : "";
        state_.inspector_asset_creator = {};
        state_.inspector_asset_gear = "IR";
      }

      const float card_y = hdr.y + 44.0f;
      add_pill(hdr.right() - 62.0f, card_y + 10.0f, 24.0f, 24.0f, "slot_prev", "", false, palette::white, PillIcon::Prev);
      add_pill(hdr.right() - 34.0f, card_y + 10.0f, 24.0f, 24.0f, "slot_next", "", false, palette::white, PillIcon::Next);

      // Right knobs: Unified Low/High Cut card (no tag) | Delay | Mix | Level.
      add_group(0, 1, 6);
      add_knob(0, 6, pid("ir_hpf"), "Low Cut",  KnobLogic::format_hz(get_param_val(ap, pid("ir_hpf"))),  palette::irBlue, false, false, false);
      add_knob(1, 6, pid("ir_lpf"), "High Cut", KnobLogic::format_hz(get_param_val(ap, pid("ir_lpf"))),  palette::irBlue, false, false, false);
      add_knob(2, 6, pid("ir_del"), "Delay",    KnobLogic::format_ms(get_param_val(ap, pid("ir_del"))),  palette::irBlue);
      add_knob(3, 6, pid("ir_mix"), "Mix",      KnobLogic::format_pct(get_param_val(ap, pid("ir_mix"))), palette::irBlue);
      const auto lvl_r = add_knob(4, 6, pid("ir_lvl"), "Level",
                                  ir_muted ? "MUTED" : KnobLogic::format_db(get_param_val(ap, pid("ir_lvl"))),
                                  palette::irBlue, true, ir_muted);
      add_pill(lvl_r.right() - 32.0f, lvl_r.y + 6.0f, 26.0f, 26.0f, "ir_mute", "",
               ir_muted, palette::namRed, ir_muted ? PillIcon::SpeakerMuted : PillIcon::SpeakerOn);
    }
    else // BlockKind::Gate
    {
      state_.inspector_title = "Gate Block";

      const auto pid = [&](const char* suf) { return NamEvoAudioProcessor::slot_param_id(p, s, suf); };
      const bool byp = get_param_val(ap, pid("gate_byp")) < 0.5f;
      const bool mb = get_param_val(ap, pid("gate_mb")) > 0.5f;
      const int preset = static_cast<int>(std::lround(get_param_val(ap, pid("gate_preset"))));
      const bool raw_key = get_param_val(ap, pid("gate_raw_key")) > 0.5f;
      state_.gate_tel = processor_.engine().graph().slot(p, s).gate.telemetry();

      // Tier 1: Title | [Simple|Multiband] capsule + Trash + green Power (flush right at 340 px).
      const float pwr_x = hdr.right() - 28.0f;
      const float trash_x = pwr_x - 34.0f;
      const RectF mode_cap{trash_x - 146.0f, tier1_y, 138.0f, 28.0f};
      state_.inspector_capsules.push_back({mode_cap, palette::card});
      add_pill(mode_cap.x + 2.0f,  mode_cap.y + 2.0f, 60.0f, 24.0f, "slot_gate_simple", "Simple",    !mb, palette::green, PillIcon::None, PillStyle::CapsuleSeg);
      add_pill(mode_cap.x + 62.0f, mode_cap.y + 2.0f, 74.0f, 24.0f, "slot_gate_mb",     "Multiband",  mb, palette::green, PillIcon::None, PillStyle::CapsuleSeg);
      add_pill(trash_x, tier1_y, 28.0f, 28.0f, "slot_remove", "", false, palette::namRed, PillIcon::Trash);
      add_pill(pwr_x,   tier1_y, 28.0f, 28.0f, "slot_bypass", "", !byp,  palette::green,  PillIcon::Power);

      if (!mb)
      {
        const RectF pre_cap{hdr.x, tier2_y + 3.0f, 148.0f, 28.0f};
        state_.inspector_capsules.push_back({pre_cap, palette::well});
        add_pill(pre_cap.x + 2.0f,  pre_cap.y + 2.0f, 68.0f, 24.0f, "slot_gate_p0", "Tight",   preset != 1, palette::green, PillIcon::None, PillStyle::CapsuleSeg);
        add_pill(pre_cap.x + 70.0f, pre_cap.y + 2.0f, 76.0f, 24.0f, "slot_gate_p1", "Natural", preset == 1, palette::green, PillIcon::None, PillStyle::CapsuleSeg);
        add_pill(hdr.right() - 82.0f, tier2_y + 3.0f, 82.0f, 28.0f, "slot_gate_raw", "DI Key", raw_key, palette::green);

        add_knob(0, 6, pid("gate_thresh"), "Threshold", KnobLogic::format_db(get_param_val(ap, pid("gate_thresh"))), palette::green);
        add_knob(1, 6, pid("gate_rel"),    "Release",   KnobLogic::format_ms(get_param_val(ap, pid("gate_rel"))),    palette::green);
      }
      else
      {
        add_pill(hdr.x, tier2_y + 2.0f, 136.0f, 30.0f, "slot_gate_learn",
                 state_.gate_tel.learning ? "Learning..." : "Learn Noise Floor",
                 state_.gate_tel.learning, palette::green);

        add_group(0, 3, 6, "4-BAND THRESHOLDS");
        add_knob(0, 6, pid("gate_mb_t0"),  "< 120 Hz",  KnobLogic::format_db(get_param_val(ap, pid("gate_mb_t0"))),  palette::irBlue, false, false, false);
        add_knob(1, 6, pid("gate_mb_t1"),  "120-800",   KnobLogic::format_db(get_param_val(ap, pid("gate_mb_t1"))),  palette::irBlue, false, false, false);
        add_knob(2, 6, pid("gate_mb_t2"),  "800-3.5k",  KnobLogic::format_db(get_param_val(ap, pid("gate_mb_t2"))),  palette::irBlue, false, false, false);
        add_knob(3, 6, pid("gate_mb_t3"),  "> 3.5 kHz", KnobLogic::format_db(get_param_val(ap, pid("gate_mb_t3"))),  palette::irBlue, false, false, false);
        add_knob(4, 6, pid("gate_mb_red"), "Reduction", KnobLogic::format_db(get_param_val(ap, pid("gate_mb_red"))), palette::green);
        add_knob(5, 6, pid("gate_thresh"), "Main Gate", KnobLogic::format_db(get_param_val(ap, pid("gate_thresh"))), palette::green);
      }
    }
  }
  else if (state_.selected_target == InspectorTarget::InputGate)
  {
    state_.inspector_title = "Input";

    const bool stereo_in = state_.stereo_input;
    const bool in_cal = get_param_val(ap, "input_calib_on") > 0.5f;
    const bool trim_link = get_param_val(ap, "in_trim_link") > 0.5f;

    // Tier 1: Input | [Link (stereo)] [Mono | Stereo] capsule toggle + Speaker/Mute button (flush right at 340 px).
    const float mute_x = hdr.right() - 28.0f;
    const RectF ch_cap{mute_x - 128.0f, tier1_y, 120.0f, 28.0f};
    if (stereo_in)
      add_pill(ch_cap.x - 56.0f, tier1_y, 48.0f, 28.0f, "in_trim_link", "Link", trim_link, palette::white);
    state_.inspector_capsules.push_back({ch_cap, palette::card});
    add_pill(ch_cap.x + 2.0f,  ch_cap.y + 2.0f, 58.0f, 24.0f, "input_mono",   "Mono",   !stereo_in, palette::white, PillIcon::None, PillStyle::CapsuleSeg);
    add_pill(ch_cap.x + 60.0f, ch_cap.y + 2.0f, 58.0f, 24.0f, "input_stereo", "Stereo",  stereo_in, palette::white, PillIcon::None, PillStyle::CapsuleSeg);
    add_pill(mute_x, tier1_y, 28.0f, 28.0f, "input_mute", "", state_.input_muted, palette::namRed,
             state_.input_muted ? PillIcon::SpeakerMuted : PillIcon::SpeakerOn);

    // Tier 2: Interface calibration preset dropdown (< Name > — clicking name opens scrollable dropdown).
    const float cur_dbu = get_param_val(ap, "interface_dbu");
    const bool matches_preset = (iface_preset_idx_ >= 0 && iface_preset_idx_ < kNumIfacePresets &&
                                 std::abs(cur_dbu - kIfacePresets[iface_preset_idx_].max_dbu) < 0.06f);
    const juce::String iface_lbl = matches_preset ? juce::String(kIfacePresets[iface_preset_idx_].name)
                                                  : juce::String("Custom Interface");
    add_pill(hdr.x,          tier2_y, 30.0f,  34.0f, "iface_prev", "", false, palette::white, PillIcon::Prev);
    add_pill(hdr.x + 32.0f,  tier2_y, 276.0f, 34.0f, "iface_menu", iface_lbl, false, palette::white);
    add_pill(hdr.x + 310.0f, tier2_y, 30.0f,  34.0f, "iface_next", "", false, palette::white, PillIcon::Next);

    // Right knobs (left-aligned right next to Input!): Input Calib (top-right power dot) + In Trim (L/R in Stereo).
    char dbu_b[24];
    std::snprintf(dbu_b, sizeof(dbu_b), "%.1f dBu", static_cast<double>(get_param_val(ap, "interface_dbu")));
    const auto cal_r = add_knob(0, 6, "interface_dbu", "Input Calib", dbu_b, palette::white, false, !in_cal);
    add_mini_pwr(cal_r, "input_calib_on", in_cal, palette::white);
    if (stereo_in)
    {
      add_group(1, 2, 6, "");
      const float tl = get_param_val(ap, "in_trim_db");
      const float tr = trim_link ? tl : get_param_val(ap, "in_trim_r_db");
      add_knob(1, 6, "in_trim_db",   "In Trim L", KnobLogic::format_db(tl), palette::white, true, false, false);
      add_knob(2, 6, "in_trim_r_db", "In Trim R", KnobLogic::format_db(tr), palette::white, true, false, false);
    }
    else
    {
      add_knob(1, 6, "in_trim_db", "In Trim", KnobLogic::format_db(get_param_val(ap, "in_trim_db")), palette::white, true);
    }
  }
  else if (state_.selected_target == InspectorTarget::SplitMerge)
  {
    const bool is_st = state_.stereo_input && (selected_stereo_lane_ == 0 || selected_stereo_lane_ == 1);
    const int si = std::clamp(selected_split_idx_, 0, core::SignalGraph::kMaxSplits - 1);
    const auto& seg = is_st ? state_.stereo_splits[static_cast<std::size_t>(selected_stereo_lane_)]
                            : state_.split_segments[static_cast<std::size_t>(si)];
    state_.inspector_title = is_st ? (selected_stereo_lane_ == 0 ? "Split L & Phase" : "Split R & Phase")
                                   : ((si == 0) ? "Split & Phase" : ("Split " + juce::String(si + 1) + " & Phase"));

    const int sm = !seg.enabled ? 0 : (seg.mode == core::SplitMode::Crossover ? 3 : 1);
    const bool inv_b = get_param_val(ap, "merge_invert_b") > 0.5f;

    // Tier 1: Split & Phase | [Off | Y-Split | Xover] capsule toggle.
    const RectF sp_cap{hdr.right() - 184.0f, tier1_y, 184.0f, 28.0f};
    state_.inspector_capsules.push_back({sp_cap, palette::card});
    add_pill(sp_cap.x + 2.0f,   sp_cap.y + 2.0f, 52.0f, 24.0f, "split_0", "Off",     sm == 0, palette::white, PillIcon::None, PillStyle::CapsuleSeg);
    add_pill(sp_cap.x + 54.0f,  sp_cap.y + 2.0f, 68.0f, 24.0f, "split_1", "Y-Split", sm == 1, palette::white, PillIcon::None, PillStyle::CapsuleSeg);
    add_pill(sp_cap.x + 122.0f, sp_cap.y + 2.0f, 60.0f, 24.0f, "split_3", "Xover",   sm == 3, palette::white, PillIcon::None, PillStyle::CapsuleSeg);

    // Tier 2: Auto Align + inline correlation bar (drawn in Painter).
    add_pill(hdr.x, tier2_y + 2.0f, 128.0f, 30.0f, "phase_auto_align", "Auto Align", false, palette::green);

    const bool xover = (sm == 3);
    const int n_knobs = xover ? 7 : 6;
    int idx = 0;
    if (xover)
      add_knob(idx++, n_knobs, "split_xover_hz", "Xover", KnobLogic::format_hz(get_param_val(ap, "split_xover_hz")), palette::green);

    add_group(idx, idx + 1, n_knobs, "PATH A");
    add_knob(idx++, n_knobs, "merge_lvl_a", "Level", KnobLogic::format_db(get_param_val(ap, "merge_lvl_a")),  palette::namRed, true, false, false);
    add_knob(idx++, n_knobs, "merge_pan_a", "Pan",   KnobLogic::format_pan(get_param_val(ap, "merge_pan_a")), palette::namRed, true, false, false);

    add_knob(idx++, n_knobs, "merge_blend", "Blend", KnobLogic::format_pct(get_param_val(ap, "merge_blend")), palette::white, true);

    const auto pb_g = add_group(idx, idx + 1, n_knobs, "PATH B");
    const RectF inv_cap{pb_g.right() - 52.0f, pb_g.y + 6.0f, 44.0f, 18.0f};
    state_.inspector_capsules.push_back({inv_cap, palette::surface});
    add_pill(inv_cap.x + 2.0f, inv_cap.y + 2.0f, 40.0f, 14.0f, "merge_invert_b", "Inv B", inv_b, palette::namRed, PillIcon::None, PillStyle::MiniSeg);

    add_knob(idx++, n_knobs, "merge_lvl_b",      "Level", KnobLogic::format_db(get_param_val(ap, "merge_lvl_b")),  palette::irBlue, true, false, false);
    add_knob(idx++, n_knobs, "merge_pan_b",      "Pan",   KnobLogic::format_pan(get_param_val(ap, "merge_pan_b")), palette::irBlue, true, false, false);
    add_knob(idx++, n_knobs, "merge_delay_b_ms", "Align", KnobLogic::format_ms(get_param_val(ap, "merge_delay_b_ms")), palette::green);
  }
  else // OutputCalib
  {
    state_.inspector_title = "Output";

    const bool out_norm = get_param_val(ap, "output_norm_on") > 0.5f;

    // Tier 1: Output | [LUFS | dB] capsule + Reset + Output Mute speaker button.
    const RectF mm_cap{hdr.right() - 190.0f, tier1_y, 90.0f, 28.0f};
    state_.inspector_capsules.push_back({mm_cap, palette::card});
    add_pill(mm_cap.x + 2.0f,  mm_cap.y + 2.0f, 48.0f, 24.0f, "meter_lufs", "LUFS", !state_.meter_mode_db, palette::white, PillIcon::None, PillStyle::CapsuleSeg);
    add_pill(mm_cap.x + 50.0f, mm_cap.y + 2.0f, 38.0f, 24.0f, "meter_db",   "dB",   state_.meter_mode_db,  palette::white, PillIcon::None, PillStyle::CapsuleSeg);

    add_pill(hdr.right() - 94.0f, tier1_y, 58.0f, 28.0f, "lufs_reset", "Reset", false, palette::white);
    add_pill(hdr.right() - 28.0f, tier1_y, 28.0f, 28.0f, "output_mute", "", state_.output_muted, palette::namRed,
             state_.output_muted ? PillIcon::SpeakerMuted : PillIcon::SpeakerOn);

    // Tier 3 (Stereo mode only): 1-click Match L/R + Copy L -> R below the 3 metric tiles.
    if (state_.stereo_input)
    {
      const float tier3_y = hdr.y + 114.0f;
      add_pill(hdr.x,          tier3_y, 166.0f, 34.0f, "st_match_lr", state_.matching_lr ? "Matching..." : "Match L/R",
               state_.matching_lr, palette::green);
      add_pill(hdr.x + 174.0f, tier3_y, 166.0f, 34.0f, "st_copy_lr",  "Copy L -> R", false, palette::white);
    }

    // Right knobs (slots 0..2 always; slots 3..5 Stereo Output Mixer when Stereo is active).
    char lufs_b[24], ceil_b[24];
    std::snprintf(lufs_b, sizeof(lufs_b), "%.1f LUFS", static_cast<double>(get_param_val(ap, "target_lufs")));
    std::snprintf(ceil_b, sizeof(ceil_b), "%.1f dB", static_cast<double>(get_param_val(ap, "limiter_ceiling_db")));
    const auto lufs_r = add_knob(0, 6, "target_lufs", "Auto LUFS", lufs_b, palette::green, false, !out_norm);
    add_mini_pwr(lufs_r, "output_norm_on", out_norm, palette::green);

    add_knob(1, 6, "out_trim_db", "Out Trim", KnobLogic::format_db(get_param_val(ap, "out_trim_db")), palette::irBlue, true);

    const auto lim_r = add_knob(2, 6, "limiter_ceiling_db", "Limiter", ceil_b, palette::gold, false, !state_.limiter_enabled);
    add_mini_pwr(lim_r, "safety_limiter", state_.limiter_enabled, palette::gold);

    if (state_.stereo_input)
    {
      const bool ml = get_param_val(ap, "st_out_mute_l") > 0.5f;
      const bool mr = get_param_val(ap, "st_out_mute_r") > 0.5f;
      const bool sl = get_param_val(ap, "st_out_solo_l") > 0.5f;
      const bool sr = get_param_val(ap, "st_out_solo_r") > 0.5f;
      const bool inv_r = get_param_val(ap, "st_out_inv_r") > 0.5f;
      const bool any_solo = sl || sr;

      add_group(3, 4, 6, "STEREO L / R");
      add_knob(3, 6, "st_out_lvl_l", "Level L",
               ml ? "MUTED" : KnobLogic::format_db(get_param_val(ap, "st_out_lvl_l")),
               palette::namRed, true, ml || (any_solo && !sl), false);
      state_.inspector_knobs.back().rect.x -= 10.0f;
      const auto kl = state_.inspector_knobs.back().rect;

      add_knob(4, 6, "st_out_lvl_r", "Level R",
               mr ? "MUTED" : KnobLogic::format_db(get_param_val(ap, "st_out_lvl_r")),
               palette::irBlue, true, mr || (any_solo && !sr), false);
      state_.inspector_knobs.back().rect.x -= 10.0f;
      const auto kr = state_.inspector_knobs.back().rect;

      // Flat M / S buttons stacked cleanly to the right of each stereo level knob.
      add_pill(kl.cx() + 28.0f, kl.y + 44.0f, 20.0f, 20.0f, "st_mute_l", "M", ml, palette::namRed);
      add_pill(kl.cx() + 28.0f, kl.y + 68.0f, 20.0f, 20.0f, "st_solo_l", "S", sl, palette::gold);
      add_pill(kr.cx() + 28.0f, kr.y + 44.0f, 20.0f, 20.0f, "st_mute_r", "M", mr, palette::namRed);
      add_pill(kr.cx() + 28.0f, kr.y + 68.0f, 20.0f, 20.0f, "st_solo_r", "S", sr, palette::gold);

      char wb[16];
      std::snprintf(wb, sizeof(wb), "%d%%", static_cast<int>(std::lround(get_param_val(ap, "st_out_width") * 100.0f)));
      const auto wr = add_knob(5, 6, "st_out_width", "Width", wb, palette::green, false);
      const RectF inv_cap{wr.right() - 48.0f, wr.y + 6.0f, 42.0f, 18.0f};
      state_.inspector_capsules.push_back({inv_cap, palette::well});
      add_pill(inv_cap.x + 2.0f, inv_cap.y + 2.0f, 38.0f, 14.0f, "st_inv_r", "Inv R", inv_r, palette::namRed, PillIcon::None, PillStyle::MiniSeg);
    }
  }
}

void NamEvoAudioProcessorEditor::paint(juce::Graphics& g)
{
  const bool native_1x = (getWidth() == static_cast<int>(Layout::kWidth) &&
                          getHeight() == static_cast<int>(Layout::kHeight));
  if (native_1x)
  {
    Painter::paint_all(g, fonts_, state_);
    return;
  }

  const float w = std::max(1.0f, static_cast<float>(getWidth()));
  const float h = std::max(1.0f, static_cast<float>(getHeight()));
  const float s = std::min(w / Layout::kWidth, h / Layout::kHeight);
  const float ox = (w - Layout::kWidth * s) * 0.5f;
  const float oy = (h - Layout::kHeight * s) * 0.5f;

  g.fillAll(juce::Colour(palette::bg));
  g.saveState();
  g.addTransform(juce::AffineTransform::scale(s, s).translated(ox, oy));
  Painter::paint_all(g, fonts_, state_);
  g.restoreState();
}

void NamEvoAudioProcessorEditor::resized()
{
}

void NamEvoAudioProcessorEditor::timerCallback()
{
  refresh_state();
  repaint();
}

void NamEvoAudioProcessorEditor::mouseMove(const juce::MouseEvent& e)
{
  const auto pt = to_design(e.position);

  if (state_.ctx_menu_open)
  {
    int next_hov = -1;
    const auto r = state_.ctx_menu_rect;
    constexpr float kPad = 6.0f;
    constexpr float kRowH = 28.0f;
    const int total = static_cast<int>(state_.ctx_menu_items.size());
    const int visible = std::min(total, std::max(1, state_.ctx_menu_max_visible));
    const int scroll = std::clamp(state_.ctx_menu_scroll, 0, std::max(0, total - visible));
    if (r.contains(pt.x, pt.y))
    {
      const int vi = static_cast<int>((pt.y - (r.y + kPad)) / kRowH);
      if (vi >= 0 && vi < visible)
        next_hov = scroll + vi;
    }
    if (next_hov != state_.ctx_menu_hover_idx)
    {
      state_.ctx_menu_hover_idx = next_hov;
      repaint();
    }
    return;
  }

  juce::String hov;

  if (state_.open_overlay == OverlayKind::Library)
  {
    const auto r = Layout::librarySheetRect();
    const RectF left_pane{r.x + 16.0f, r.y + 54.0f, 296.0f, r.h - 70.0f};
    const float rx = left_pane.right() + 12.0f;
    const float rw = r.right() - 16.0f - rx;
    const RectF srch{rx, r.y + 54.0f, rw, 34.0f};
    const RectF src_cap{r.x + 230.0f, r.y + 14.0f, 236.0f, 28.0f};

    if (RectF{r.x + 16.0f, r.y + 14.0f, 72.0f, 28.0f}.contains(pt.x, pt.y)) hov = "lib_back_close";
    else if (RectF{src_cap.x + 2.0f, src_cap.y + 2.0f, 116.0f, 24.0f}.contains(pt.x, pt.y)) hov = "src_local";
    else if (RectF{src_cap.x + 118.0f, src_cap.y + 2.0f, 116.0f, 24.0f}.contains(pt.x, pt.y)) hov = "src_t3k";
    else if (RectF{r.right() - 242.0f, r.y + 14.0f, 96.0f, 28.0f}.contains(pt.x, pt.y)) hov = "lib_add_folder";
    else if (RectF{r.right() - 140.0f, r.y + 14.0f, 96.0f, 28.0f}.contains(pt.x, pt.y)) hov = "lib_open_file";
    else if (RectF{r.right() - 36.0f, r.y + 14.0f, 22.0f, 28.0f}.contains(pt.x, pt.y)) hov = "overlay_close";
    else if (state_.library_search.isNotEmpty() && RectF{srch.right() - 28.0f, srch.y + 4.0f, 24.0f, 26.0f}.contains(pt.x, pt.y)) hov = "lib_search_clear";
    else if (left_pane.contains(pt.x, pt.y))
    {
      const float fy = left_pane.y + 34.0f;
      const float frow_h = 34.0f;
      const int max_frows = std::max(1, static_cast<int>((left_pane.bottom() - fy - 8.0f) / frow_h));
      for (int i = 0; i < max_frows; ++i)
      {
        const int idx = state_.library_folder_scroll + i;
        if (idx >= static_cast<int>(state_.library_folders.size())) break;
        const RectF row{left_pane.x + 8.0f, fy + static_cast<float>(i) * frow_h, left_pane.w - 16.0f, frow_h - 4.0f};
        if (row.contains(pt.x, pt.y))
        {
          if (state_.library_folders[static_cast<std::size_t>(idx)].is_root &&
              RectF{row.right() - 26.0f, row.y + 3.0f, 22.0f, 24.0f}.contains(pt.x, pt.y))
            hov = "lib_frm_" + juce::String(i);
          else
            hov = "lib_frow_" + juce::String(i);
          break;
        }
      }
    }
    else
    {
      const float list_y = r.y + 124.0f;
      const float row_h = 38.0f;
      const int max_rows = std::max(1, static_cast<int>((r.bottom() - list_y - 14.0f) / row_h));
      for (int i = 0; i < max_rows; ++i)
      {
        const int idx = state_.library_scroll + i;
        if (idx >= static_cast<int>(state_.library_rows.size())) break;
        const RectF row{rx, list_y + static_cast<float>(i) * row_h, rw, row_h - 4.0f};
        if (row.contains(pt.x, pt.y))
        {
          hov = "lib_row_" + juce::String(i);
          break;
        }
      }
    }
  }
  else if (state_.open_overlay == OverlayKind::Tone3000)
  {
    const auto r = Layout::t3kSheetRect();
    const RectF src_cap{r.x + 230.0f, r.y + 14.0f, 236.0f, 28.0f};
    const float srch_w = state_.t3k_ir_only ? (r.w - 116.0f) : (r.w - 318.0f);
    const RectF srch{r.x + 16.0f, r.y + 54.0f, srch_w, 34.0f};
    const float go_w = state_.t3k_ir_only ? 76.0f : 70.0f;
    const float fy = r.y + 96.0f;
    const RectF sort_cap{r.x + 16.0f, fy, 276.0f, 28.0f};
    const float content_y = r.y + 136.0f;
    const float footer_y = r.bottom() - 36.0f;

    if (RectF{r.x + 16.0f, r.y + 14.0f, 72.0f, 28.0f}.contains(pt.x, pt.y)) hov = "t3k_back";
    else if (RectF{src_cap.x + 2.0f, src_cap.y + 2.0f, 116.0f, 24.0f}.contains(pt.x, pt.y)) hov = "src_local";
    else if (RectF{src_cap.x + 118.0f, src_cap.y + 2.0f, 116.0f, 24.0f}.contains(pt.x, pt.y)) hov = "src_t3k";
    else if (RectF{r.right() - 36.0f, r.y + 14.0f, 22.0f, 28.0f}.contains(pt.x, pt.y)) hov = "overlay_close";
    else if (state_.t3k_signed_in && RectF{r.right() - 114.0f, r.y + 14.0f, 72.0f, 28.0f}.contains(pt.x, pt.y)) hov = "t3k_signout";
    else if (!state_.t3k_signed_in && RectF{r.right() - 124.0f, r.y + 14.0f, 82.0f, 28.0f}.contains(pt.x, pt.y)) hov = "t3k_signin";
    else if (RectF{srch.right() + 8.0f, srch.y, go_w, 34.0f}.contains(pt.x, pt.y)) hov = "t3k_search_go";
    else if (!state_.t3k_ir_only && RectF{srch.right() + 8.0f + go_w + 8.0f, srch.y, 94.0f, 34.0f}.contains(pt.x, pt.y)) hov = "t3k_match_wav";
    else if (!state_.t3k_ir_only && RectF{srch.right() + 8.0f + go_w + 8.0f + 94.0f + 8.0f, srch.y, 100.0f, 34.0f}.contains(pt.x, pt.y)) hov = "t3k_match_rec";
    else if (state_.t3k_search.isNotEmpty() && RectF{srch.right() - 28.0f, srch.y + 4.0f, 24.0f, 26.0f}.contains(pt.x, pt.y)) hov = "t3k_search_clear";
    else if (RectF{sort_cap.x + 2.0f, sort_cap.y + 2.0f, 76.0f, 24.0f}.contains(pt.x, pt.y)) hov = "t3k_sort_0";
    else if (RectF{sort_cap.x + 78.0f, sort_cap.y + 2.0f, 50.0f, 24.0f}.contains(pt.x, pt.y)) hov = "t3k_sort_3";
    else if (RectF{sort_cap.x + 128.0f, sort_cap.y + 2.0f, 64.0f, 24.0f}.contains(pt.x, pt.y)) hov = "t3k_sort_1";
    else if (RectF{sort_cap.x + 192.0f, sort_cap.y + 2.0f, 82.0f, 24.0f}.contains(pt.x, pt.y)) hov = "t3k_sort_2";
    else if (state_.t3k_selected_tone_id > 0)
    {
      if (RectF{r.x + 16.0f, content_y, 118.0f, 28.0f}.contains(pt.x, pt.y)) hov = "t3k_models_back";
      else if (!state_.t3k_ir_only && !state_.t3k_models.empty() && RectF{r.right() - 334.0f, content_y, 102.0f, 28.0f}.contains(pt.x, pt.y)) hov = "t3k_detail_similar";
      else if (RectF{r.right() - 226.0f, content_y, 98.0f, 28.0f}.contains(pt.x, pt.y)) hov = "t3k_detail_fav";
      else if (RectF{r.right() - 122.0f, content_y, 106.0f, 28.0f}.contains(pt.x, pt.y)) hov = "t3k_detail_web";
      else
      {
        const float rx = r.x + 16.0f + 480.0f + 14.0f;
        const float rw = r.right() - 16.0f - rx;
        const float list_y = content_y + 36.0f + 26.0f;
        const float row_h = 40.0f;
        const int max_rows = std::max(1, static_cast<int>((footer_y - list_y - 8.0f) / row_h));
        for (int i = 0; i < max_rows; ++i)
        {
          if (state_.t3k_models_scroll + i >= static_cast<int>(state_.t3k_models.size())) break;
          if (RectF{rx, list_y + static_cast<float>(i) * row_h, rw, row_h - 4.0f}.contains(pt.x, pt.y))
          {
            hov = "t3k_model_" + juce::String(i);
            break;
          }
        }
      }
    }
    else
    {
      if (!state_.t3k_ir_only)
      {
        const RectF gear_cap{sort_cap.right() + 10.0f, fy, 434.0f, 28.0f};
        const float gws[6] = {46.0f, 86.0f, 84.0f, 72.0f, 62.0f, 80.0f};
        float gx = gear_cap.x + 2.0f;
        for (int i = 0; i < 6; ++i)
        {
          if (RectF{gx, gear_cap.y + 2.0f, gws[i], 24.0f}.contains(pt.x, pt.y)) { hov = "t3k_gear_" + juce::String(i); break; }
          gx += gws[i];
        }
      }
      if (hov.isEmpty())
      {
        const float gap = 12.0f;
        const float cw = (r.w - 32.0f - gap) * 0.5f;
        const float ch = 116.0f;
        for (int i = 0; i < std::min(6, static_cast<int>(state_.t3k_tones.size())); ++i)
        {
          const RectF card{r.x + 16.0f + static_cast<float>(i % 2) * (cw + gap),
                           content_y + static_cast<float>(i / 2) * (ch + 10.0f), cw, ch};
          if (card.contains(pt.x, pt.y))
          {
            if (RectF{card.right() - 66.0f, card.y + 10.0f, 26.0f, 26.0f}.contains(pt.x, pt.y))
              hov = "t3k_fav_" + juce::String(i);
            else if (RectF{card.right() - 36.0f, card.y + 10.0f, 26.0f, 26.0f}.contains(pt.x, pt.y))
              hov = "t3k_info_" + juce::String(i);
            else
              hov = "t3k_card_" + juce::String(i);
            break;
          }
        }
      }
      if (hov.isEmpty())
      {
        if (RectF{r.right() - 178.0f, footer_y, 28.0f, 26.0f}.contains(pt.x, pt.y)) hov = "t3k_page_prev";
        else if (RectF{r.right() - 44.0f, footer_y, 28.0f, 26.0f}.contains(pt.x, pt.y)) hov = "t3k_page_next";
      }
    }
  }
  else if (state_.open_overlay == OverlayKind::Templates)
  {
    const auto r = Layout::templateSheetRect();
    const RectF tab_cap{r.x + 84.0f, r.y + 13.0f, 126.0f, 24.0f};
    if (RectF{tab_cap.x + 2.0f, tab_cap.y + 2.0f, 52.0f, 20.0f}.contains(pt.x, pt.y)) hov = "pre_tab_user";
    else if (RectF{tab_cap.x + 54.0f, tab_cap.y + 2.0f, 70.0f, 20.0f}.contains(pt.x, pt.y)) hov = "pre_tab_tmpl";
    else if (RectF{r.right() - 210.0f, r.y + 12.0f, 58.0f, 26.0f}.contains(pt.x, pt.y)) hov = "pre_save_as";
    else if (RectF{r.right() - 146.0f, r.y + 12.0f, 60.0f, 26.0f}.contains(pt.x, pt.y)) hov = "pre_new_folder";
    else if (RectF{r.right() - 80.0f, r.y + 12.0f, 46.0f, 26.0f}.contains(pt.x, pt.y)) hov = "pre_import";
    else if (RectF{r.right() - 30.0f, r.y + 12.0f, 20.0f, 26.0f}.contains(pt.x, pt.y)) hov = "overlay_close";
    else
    {
      float cur_y = r.y + 46.0f;
      if (state_.preset_inline_mode == PresetInlineMode::SaveAs)
      {
        const RectF box{r.x + 14.0f, cur_y, r.w - 28.0f, 62.0f};
        if (RectF{box.right() - 56.0f, box.y + 5.0f, 48.0f, 20.0f}.contains(pt.x, pt.y)) hov = "pre_inline_cancel";
        else if (RectF{box.x + 214.0f, box.y + 28.0f, 124.0f, 26.0f}.contains(pt.x, pt.y)) hov = "pre_save_folder_cycle";
        else if (RectF{box.right() - 62.0f, box.y + 28.0f, 54.0f, 26.0f}.contains(pt.x, pt.y)) hov = "pre_inline_confirm";
        cur_y += 70.0f;
      }
      else if (state_.preset_inline_mode == PresetInlineMode::NewFolder)
      {
        const RectF box{r.x + 14.0f, cur_y, r.w - 28.0f, 40.0f};
        if (RectF{box.right() - 106.0f, box.y + 7.0f, 58.0f, 26.0f}.contains(pt.x, pt.y)) hov = "pre_inline_confirm";
        else if (RectF{box.right() - 42.0f, box.y + 7.0f, 34.0f, 26.0f}.contains(pt.x, pt.y)) hov = "pre_inline_cancel";
        cur_y += 48.0f;
      }

      const RectF srch{r.x + 14.0f, cur_y, r.w - 28.0f, 28.0f};
      if (hov.isEmpty() && state_.preset_search.isNotEmpty() &&
          RectF{srch.right() - 24.0f, srch.y + 2.0f, 22.0f, 24.0f}.contains(pt.x, pt.y))
        hov = "pre_search_clear";
      cur_y += 34.0f;

      if (state_.preset_tab == 0)
      {
        const RectF nav{r.x + 14.0f, cur_y, r.w - 28.0f, 24.0f};
        if (hov.isEmpty() && state_.preset_current_folder.isNotEmpty() && state_.preset_search.isEmpty() &&
            RectF{nav.x, nav.y, 24.0f, 24.0f}.contains(pt.x, pt.y))
          hov = "pre_back";
        cur_y += 28.0f;
      }

      if (hov.isEmpty())
      {
        const float bottom_pad = state_.preset_toast_ticks > 0 ? 30.0f : 12.0f;
        const float row_h = 38.0f;
        const int max_rows = std::max(1, static_cast<int>((r.bottom() - cur_y - bottom_pad) / row_h));
        for (int i = 0; i < max_rows; ++i)
        {
          const int idx = state_.preset_scroll + i;
          if (idx >= static_cast<int>(state_.preset_rows.size()))
            break;
          const RectF row{r.x + 14.0f, cur_y + static_cast<float>(i) * row_h, r.w - 28.0f, row_h - 4.0f};
          if (row.contains(pt.x, pt.y))
          {
            const auto& item = state_.preset_rows[static_cast<std::size_t>(idx)];
            if (!item.is_folder && !item.is_template)
            {
              const RectF dup_r{row.right() - (item.is_active ? 98.0f : 72.0f), row.y + 4.0f, 34.0f, 22.0f};
              const RectF del_r{dup_r.right() + 4.0f, row.y + 4.0f, 30.0f, 22.0f};
              if (dup_r.contains(pt.x, pt.y)) { hov = "pre_dup_" + juce::String(i); break; }
              if (del_r.contains(pt.x, pt.y)) { hov = "pre_del_" + juce::String(i); break; }
            }
            hov = "pre_row_" + juce::String(i);
            break;
          }
        }
      }
    }
  }
  else if (state_.open_overlay == OverlayKind::Midi)
  {
    const auto r = Layout::midiSheetRect();
    if (RectF{r.right() - 36.0f, r.y + 14.0f, 22.0f, 28.0f}.contains(pt.x, pt.y)) hov = "overlay_close";
    else if (RectF{r.right() - 294.0f, r.y + 14.0f, 168.0f, 28.0f}.contains(pt.x, pt.y)) hov = "midi_pc_toggle";
    else if (RectF{r.right() - 118.0f, r.y + 14.0f, 76.0f, 28.0f}.contains(pt.x, pt.y)) hov = "midi_clear_all";
    else
    {
      const float qy = r.y + 52.0f;
      const char* ql_ids[5] = {"midi_ql_prev", "midi_ql_next", "midi_ql_ab", "midi_ql_tuner", "midi_ql_mute"};
      float qx = r.x + 106.0f;
      const float qw = (r.right() - 16.0f - qx - 24.0f) / 5.0f;
      for (int i = 0; i < 5; ++i)
      {
        if (RectF{qx, qy, qw, 28.0f}.contains(pt.x, pt.y)) { hov = ql_ids[i]; break; }
        qx += qw + 6.0f;
      }
      if (hov.isEmpty())
      {
        const RectF list_box{r.x + 16.0f, r.y + 114.0f, r.w - 32.0f, r.bottom() - (r.y + 114.0f) - 38.0f};
        constexpr float kRowH = 38.0f;
        const int max_rows = std::max(1, static_cast<int>((list_box.h - 10.0f) / kRowH));
        for (int i = 0; i < max_rows; ++i)
        {
          const int idx = state_.midi_scroll + i;
          if (idx >= static_cast<int>(state_.midi_bindings.size())) break;
          const RectF row{list_box.x + 6.0f, list_box.y + 6.0f + static_cast<float>(i) * kRowH, list_box.w - 12.0f, kRowH - 4.0f};
          if (RectF{row.x + 382.0f, row.y + 4.0f, 88.0f, row.h - 8.0f}.contains(pt.x, pt.y)) { hov = "midi_mode_" + juce::String(idx); break; }
          if (RectF{row.right() - 104.0f, row.y + 4.0f, 64.0f, row.h - 8.0f}.contains(pt.x, pt.y)) { hov = "midi_relearn_" + juce::String(idx); break; }
          if (RectF{row.right() - 34.0f, row.y + 4.0f, 28.0f, row.h - 8.0f}.contains(pt.x, pt.y)) { hov = "midi_del_" + juce::String(idx); break; }
        }
      }
    }
  }
  else
  {
    const bool sa = state_.is_standalone;
    if (Layout::presetPrevRect().contains(pt.x, pt.y)) hov = "preset_prev";
    else if (Layout::presetNameRect().contains(pt.x, pt.y)) hov = "preset_name";
    else if (Layout::presetNextRect().contains(pt.x, pt.y)) hov = "preset_next";
    else if (Layout::presetSaveRect().contains(pt.x, pt.y)) hov = "preset_save";
    else if (Layout::abARect().contains(pt.x, pt.y)) hov = "ab_a";
    else if (Layout::abBRect().contains(pt.x, pt.y)) hov = "ab_b";
    else if (Layout::topMuteRect(sa).contains(pt.x, pt.y)) hov = "top_mute";
    else if (Layout::tunerPillRect(sa).contains(pt.x, pt.y)) hov = "top_tuner";
    else if (Layout::midiPillRect(sa).contains(pt.x, pt.y)) hov = "top_midi";
    else if (Layout::lufsPillRect(sa).contains(pt.x, pt.y)) hov = "top_lufs";
    else if (Layout::cpuPillRect(sa).contains(pt.x, pt.y)) hov = "top_cpu";
    else if (sa && Layout::settingsPillRect().contains(pt.x, pt.y)) hov = "top_settings";
    else if (state_.stereo_input)
    {
      const bool sl = state_.stereo_splits[0].enabled;
      const bool sr = state_.stereo_splits[1].enabled;
      for (int lane = 0; lane < 2 && hov.isEmpty(); ++lane)
      {
        const float ly = Layout::stereoRowCenterY(lane, sl, sr);
        const auto& seg = state_.stereo_splits[static_cast<std::size_t>(lane)];
        if (seg.enabled)
        {
          if (Layout::stereoHandleRect(seg.split_col, ly).contains(pt.x, pt.y))
            hov = "st_split_h_" + juce::String(lane);
          else if (Layout::stereoHandleRect(seg.merge_col, ly).contains(pt.x, pt.y))
            hov = "st_merge_h_" + juce::String(lane);
        }
        else
        {
          for (int b = 0; b < Layout::kGridCols; ++b)
          {
            if (Layout::stereoHandleRect(b, ly).contains(pt.x, pt.y))
            {
              hov = "st_wire_" + juce::String(lane) + "_" + juce::String(b);
              break;
            }
          }
        }
      }
    }
    else if (!state_.stereo_input)
    {
      for (int i = 0; i < core::SignalGraph::kMaxSplits && hov.isEmpty(); ++i)
      {
        const auto& seg = state_.split_segments[static_cast<std::size_t>(i)];
        if (!seg.enabled) continue;
        if (Layout::splitHandleRect(seg.split_col).contains(pt.x, pt.y))
          hov = "split_handle_" + juce::String(i);
        else if (Layout::mergeHandleRect(seg.merge_col).contains(pt.x, pt.y))
          hov = "merge_handle_" + juce::String(i);
      }
      if (hov.isEmpty())
      {
        for (int b = 0; b < Layout::kGridCols; ++b)
        {
          if (Layout::splitHandleRect(b).contains(pt.x, pt.y))
          {
            hov = "wire_split_" + juce::String(b);
            break;
          }
        }
      }
    }

    if (hov.isEmpty())
    {
      for (const auto& p : state_.inspector_pills)
        if (p.rect.contains(pt.x, pt.y)) { hov = p.id; break; }
    }
    if (hov.isEmpty() && state_.inspector_asset_card_visible)
    {
      const auto hdr = Layout::inspectorHeaderRect();
      if (RectF{hdr.x, hdr.y + 44.0f, hdr.w, 120.0f}.contains(pt.x, pt.y))
        hov = "slot_asset_card";
    }
    if (hov.isEmpty())
    {
      for (const auto& k : state_.inspector_knobs)
        if (k.rect.contains(pt.x, pt.y)) { hov = k.param_id; break; }
    }
  }

  if (hov != state_.hovered_id)
  {
    state_.hovered_id = hov;
    repaint();
  }
}

void NamEvoAudioProcessorEditor::mouseDown(const juce::MouseEvent& e)
{
  const auto pt = to_design(e.position);

  // If a knob's inline value editor is open, clicking inside it clears select-all;
  // clicking anywhere else commits the typed value before continuing.
  if (editing_knob_param_.isNotEmpty())
  {
    for (const auto& k : state_.inspector_knobs)
    {
      if (k.param_id == editing_knob_param_)
      {
        const RectF val_box{k.rect.x + 4.0f, k.rect.bottom() - 52.0f, k.rect.w - 8.0f, 24.0f};
        if (val_box.contains(pt.x, pt.y))
        {
          editing_knob_select_all_ = false;
          refresh_state();
          repaint();
          return;
        }
        break;
      }
    }
    commit_knob_edit();
  }

  // 0. Handle MIDI Learn Cancel banner click if armed.
  if (state_.midi_learning)
  {
    const juce::String msg = "MIDI Learn: Press a footswitch or move a CC pedal for [" +
                             state_.midi_learn_target_label + "]   (Esc to cancel)";
    const float tw = std::ceil(juce::GlyphArrangement::getStringWidth(fonts_.sans(13.0f, 600), msg));
    const float pw = std::clamp(tw + 110.0f, 340.0f, Layout::kWidth - 64.0f);
    const RectF br{(Layout::kWidth - pw) * 0.5f, 84.0f, pw, 36.0f};
    if (RectF{br.right() - 64.0f, br.y + 5.0f, 56.0f, 26.0f}.contains(pt.x, pt.y))
    {
      processor_.midi_mapper().cancel_learn();
      refresh_state();
      repaint();
      return;
    }
  }

  // 0. Handle custom hardware-styled right-click / dropdown menu first.
  if (state_.ctx_menu_open)
  {
    const auto r = state_.ctx_menu_rect;
    constexpr float kPad = 6.0f;
    constexpr float kRowH = 28.0f;
    const int total = static_cast<int>(state_.ctx_menu_items.size());
    const int visible = std::min(total, std::max(1, state_.ctx_menu_max_visible));
    const int scroll = std::clamp(state_.ctx_menu_scroll, 0, std::max(0, total - visible));
    if (r.contains(pt.x, pt.y))
    {
      const int vi = static_cast<int>((pt.y - (r.y + kPad)) / kRowH);
      if (vi >= 0 && vi < visible)
      {
        const int idx = scroll + vi;
        const auto item = state_.ctx_menu_items[static_cast<std::size_t>(idx)];
        state_.ctx_menu_open = false;
        state_.ctx_menu_hover_idx = -1;
        state_.ctx_menu_scroll = 0;
        if (item.enabled)
          handle_context_menu_action(item.id);
        refresh_state();
        repaint();
        return;
      }
    }
    state_.ctx_menu_open = false;
    state_.ctx_menu_hover_idx = -1;
    state_.ctx_menu_scroll = 0;
    repaint();
    if (!e.mods.isPopupMenu())
      return;
  }

  // 1. Handle active overlay clicks first.
  if (state_.open_overlay == OverlayKind::Library)
  {
    const auto r = Layout::librarySheetRect();
    const RectF left_pane{r.x + 16.0f, r.y + 54.0f, 296.0f, r.h - 70.0f};
    const float rx = left_pane.right() + 12.0f;
    const float rw = r.right() - 16.0f - rx;
    const RectF srch{rx, r.y + 54.0f, rw, 34.0f};
    const RectF src_cap{r.x + 230.0f, r.y + 14.0f, 236.0f, 28.0f};

    if (!r.contains(pt.x, pt.y))
    {
      state_.open_overlay = OverlayKind::None;
      state_.library_search_focused = false;
      refresh_state();
      repaint();
      return;
    }

    if (srch.contains(pt.x, pt.y))
    {
      if (state_.library_search.isNotEmpty() && RectF{srch.right() - 28.0f, srch.y + 4.0f, 24.0f, 26.0f}.contains(pt.x, pt.y))
      {
        state_.library_search = {};
        state_.library_scroll = 0;
      }
      state_.library_search_focused = true;
      t3k_caret_reset_ms_ = juce::Time::getMillisecondCounter();
      state_.t3k_caret_visible = true;
      grabKeyboardFocus();
      refresh_state();
      repaint();
      return;
    }
    state_.library_search_focused = false;

    // Header actions: [< Back] | [Local Files | TONE3000] | [+ Folder] [Open File] [x]
    if (RectF{r.x + 16.0f, r.y + 14.0f, 72.0f, 28.0f}.contains(pt.x, pt.y) ||
        RectF{r.right() - 36.0f, r.y + 14.0f, 22.0f, 28.0f}.contains(pt.x, pt.y))
    {
      state_.open_overlay = OverlayKind::None;
      refresh_state();
      repaint();
      return;
    }
    if (RectF{src_cap.x + 118.0f, src_cap.y + 2.0f, 116.0f, 24.0f}.contains(pt.x, pt.y))
    {
      open_t3k_browser();
      return;
    }
    if (RectF{r.right() - 242.0f, r.y + 14.0f, 96.0f, 28.0f}.contains(pt.x, pt.y))
    {
      open_folder_picker();
      return;
    }
    if (RectF{r.right() - 140.0f, r.y + 14.0f, 96.0f, 28.0f}.contains(pt.x, pt.y))
    {
      open_single_file_picker();
      return;
    }

    // Left pane folder tree selection / root folder removal
    if (left_pane.contains(pt.x, pt.y))
    {
      const float fy = left_pane.y + 34.0f;
      const float frow_h = 34.0f;
      const int max_frows = std::max(1, static_cast<int>((left_pane.bottom() - fy - 8.0f) / frow_h));
      for (int i = 0; i < max_frows; ++i)
      {
        const int idx = state_.library_folder_scroll + i;
        if (idx >= static_cast<int>(state_.library_folders.size())) break;
        const RectF row{left_pane.x + 8.0f, fy + static_cast<float>(i) * frow_h, left_pane.w - 16.0f, frow_h - 4.0f};
        if (row.contains(pt.x, pt.y))
        {
          const auto folder = state_.library_folders[static_cast<std::size_t>(idx)];
          if (folder.is_root && RectF{row.right() - 26.0f, row.y + 3.0f, 22.0f, 24.0f}.contains(pt.x, pt.y))
          {
            expanded_library_dirs_.erase(folder.full_path);
            processor_.library().remove_root(state_.library_tab, juce::File(folder.full_path));
            processor_.library().rescan(state_.library_tab);
            processor_.library().save_config();
            state_.library_current_dir = {};
            state_.library_scroll = 0;
          }
          else
          {
            const float indent = static_cast<float>(std::min(folder.depth, 4)) * 14.0f;
            const RectF chev_r{row.x + indent, row.y, 22.0f, row.h};
            const bool clicked_chev = folder.has_children && chev_r.contains(pt.x, pt.y);
            const bool already_sel = folder.is_selected;
            if (clicked_chev || (folder.has_children && already_sel))
            {
              if (expanded_library_dirs_.count(folder.full_path) > 0)
                expanded_library_dirs_.erase(folder.full_path);
              else
                expanded_library_dirs_.insert(folder.full_path);
            }
            if (!clicked_chev)
            {
              state_.library_current_dir = folder.full_path;
              state_.library_search = {};
              state_.library_scroll = 0;
            }
          }
          refresh_state();
          repaint();
          return;
        }
      }
      return;
    }

    // Right pane file list: load into the selected NAM or IR slot (strictly matching block kind).
    const float list_y = r.y + 124.0f;
    const float row_h = 38.0f;
    const int max_rows = std::max(1, static_cast<int>((r.bottom() - list_y - 14.0f) / row_h));
    for (int i = 0; i < max_rows; ++i)
    {
      const int idx = state_.library_scroll + i;
      if (idx >= static_cast<int>(state_.library_rows.size())) break;
      const RectF row{rx, list_y + static_cast<float>(i) * row_h, rw, row_h - 4.0f};
      if (row.contains(pt.x, pt.y))
      {
        const auto item = state_.library_rows[static_cast<std::size_t>(idx)];
        const int p = state_.selected_path;
        const int s = state_.selected_slot;
        set_param_plain(processor_.apvts(), NamEvoAudioProcessor::slot_param_id(p, s, "en"), 1.0f);
        set_param_plain(processor_.apvts(), NamEvoAudioProcessor::slot_param_id(p, s, "kind"),
                        state_.library_tab == AssetKind::Ir ? 1.0f : 0.0f);
        if (state_.library_tab == AssetKind::Nam)
          processor_.load_nam_async(p, s, item.full_path);
        else
          processor_.load_ir_async(p, s, item.full_path);
        processor_.mark_preset_dirty();
        state_.selected_target = InspectorTarget::Slot;
        refresh_state();
        repaint();
        return;
      }
    }
    return;
  }

  if (state_.open_overlay == OverlayKind::Templates)
  {
    const auto r = Layout::templateSheetRect();
    if (!r.contains(pt.x, pt.y) && !Layout::presetNameRect().contains(pt.x, pt.y) &&
        !Layout::presetSaveRect().contains(pt.x, pt.y))
    {
      state_.open_overlay = OverlayKind::None;
      state_.preset_inline_mode = PresetInlineMode::None;
      refresh_state();
      repaint();
      return;
    }

    const RectF tab_cap{r.x + 84.0f, r.y + 13.0f, 126.0f, 24.0f};
    if (RectF{tab_cap.x + 2.0f, tab_cap.y + 2.0f, 52.0f, 20.0f}.contains(pt.x, pt.y))
    {
      state_.preset_tab = 0;
      state_.preset_scroll = 0;
      rebuild_preset_browser();
      repaint();
      return;
    }
    if (RectF{tab_cap.x + 54.0f, tab_cap.y + 2.0f, 70.0f, 20.0f}.contains(pt.x, pt.y))
    {
      state_.preset_tab = 1;
      state_.preset_scroll = 0;
      rebuild_preset_browser();
      repaint();
      return;
    }
    if (RectF{r.right() - 210.0f, r.y + 12.0f, 58.0f, 26.0f}.contains(pt.x, pt.y))
    {
      open_preset_save_as();
      return;
    }
    if (RectF{r.right() - 146.0f, r.y + 12.0f, 60.0f, 26.0f}.contains(pt.x, pt.y))
    {
      state_.preset_inline_mode = (state_.preset_inline_mode == PresetInlineMode::NewFolder)
                                      ? PresetInlineMode::None
                                      : PresetInlineMode::NewFolder;
      state_.preset_input_text = {};
      grabKeyboardFocus();
      repaint();
      return;
    }
    if (RectF{r.right() - 80.0f, r.y + 12.0f, 46.0f, 26.0f}.contains(pt.x, pt.y))
    {
      open_preset_import_picker();
      return;
    }
    if (RectF{r.right() - 30.0f, r.y + 12.0f, 20.0f, 26.0f}.contains(pt.x, pt.y))
    {
      state_.open_overlay = OverlayKind::None;
      state_.preset_inline_mode = PresetInlineMode::None;
      refresh_state();
      repaint();
      return;
    }

    float cur_y = r.y + 46.0f;
    if (state_.preset_inline_mode == PresetInlineMode::SaveAs)
    {
      const RectF box{r.x + 14.0f, cur_y, r.w - 28.0f, 62.0f};
      if (RectF{box.right() - 56.0f, box.y + 5.0f, 48.0f, 20.0f}.contains(pt.x, pt.y))
      {
        state_.preset_inline_mode = PresetInlineMode::None;
        repaint();
        return;
      }
      if (RectF{box.x + 214.0f, box.y + 28.0f, 124.0f, 26.0f}.contains(pt.x, pt.y))
      {
        if (!state_.preset_folders.empty())
          state_.preset_save_folder_idx = (state_.preset_save_folder_idx + 1) % static_cast<int>(state_.preset_folders.size());
        repaint();
        return;
      }
      if (RectF{box.right() - 62.0f, box.y + 28.0f, 54.0f, 26.0f}.contains(pt.x, pt.y))
      {
        confirm_preset_inline();
        return;
      }
      cur_y += 70.0f;
    }
    else if (state_.preset_inline_mode == PresetInlineMode::NewFolder)
    {
      const RectF box{r.x + 14.0f, cur_y, r.w - 28.0f, 40.0f};
      if (RectF{box.right() - 106.0f, box.y + 7.0f, 58.0f, 26.0f}.contains(pt.x, pt.y))
      {
        confirm_preset_inline();
        return;
      }
      if (RectF{box.right() - 42.0f, box.y + 7.0f, 34.0f, 26.0f}.contains(pt.x, pt.y))
      {
        state_.preset_inline_mode = PresetInlineMode::None;
        repaint();
        return;
      }
      cur_y += 48.0f;
    }

    const RectF srch{r.x + 14.0f, cur_y, r.w - 28.0f, 28.0f};
    if (srch.contains(pt.x, pt.y))
    {
      if (state_.preset_search.isNotEmpty() &&
          RectF{srch.right() - 24.0f, srch.y + 2.0f, 22.0f, 24.0f}.contains(pt.x, pt.y))
      {
        state_.preset_search = {};
        state_.preset_scroll = 0;
        rebuild_preset_browser();
      }
      state_.preset_inline_mode = PresetInlineMode::None;
      grabKeyboardFocus();
      repaint();
      return;
    }
    cur_y += 34.0f;

    if (state_.preset_tab == 0)
    {
      const RectF nav{r.x + 14.0f, cur_y, r.w - 28.0f, 24.0f};
      if (nav.contains(pt.x, pt.y) && state_.preset_current_folder.isNotEmpty() && state_.preset_search.isEmpty())
      {
        state_.preset_current_folder = {};
        state_.preset_scroll = 0;
        rebuild_preset_browser();
        repaint();
        return;
      }
      cur_y += 28.0f;
    }

    const float bottom_pad = state_.preset_toast_ticks > 0 ? 30.0f : 12.0f;
    const float row_h = 38.0f;
    const int max_rows = std::max(1, static_cast<int>((r.bottom() - cur_y - bottom_pad) / row_h));
    for (int i = 0; i < max_rows; ++i)
    {
      const int idx = state_.preset_scroll + i;
      if (idx >= static_cast<int>(state_.preset_rows.size()))
        break;
      const RectF row{r.x + 14.0f, cur_y + static_cast<float>(i) * row_h, r.w - 28.0f, row_h - 4.0f};
      if (row.contains(pt.x, pt.y))
      {
        const auto item = state_.preset_rows[static_cast<std::size_t>(idx)];
        if (item.is_folder)
        {
          state_.preset_current_folder = item.name;
          state_.preset_scroll = 0;
          rebuild_preset_browser();
          repaint();
          return;
        }
        if (item.is_template)
        {
          template_idx_ = std::clamp(item.template_index, 0, 3);
          processor_.apply_template(static_cast<RigTemplate>(template_idx_));
          state_.open_overlay = OverlayKind::None;
          refresh_state();
          repaint();
          return;
        }
        // Check inline Copy / Del buttons on user preset row
        const RectF dup_r{row.right() - (item.is_active ? 98.0f : 72.0f), row.y + 4.0f, 34.0f, 22.0f};
        const RectF del_r{dup_r.right() + 4.0f, row.y + 4.0f, 30.0f, 22.0f};
        if (dup_r.contains(pt.x, pt.y))
        {
          const auto copy = PresetManager::duplicate_preset_file(juce::File(item.full_path));
          if (copy.existsAsFile())
            show_preset_toast("Duplicated as \"" + copy.getFileNameWithoutExtension() + "\"");
          rebuild_preset_browser();
          repaint();
          return;
        }
        if (del_r.contains(pt.x, pt.y))
        {
          if (PresetManager::delete_preset_file(juce::File(item.full_path)))
            show_preset_toast("Deleted \"" + item.name + "\"");
          rebuild_preset_browser();
          repaint();
          return;
        }
        // Load user preset
        if (processor_.load_user_preset(juce::File(item.full_path)))
        {
          show_preset_toast("Loaded \"" + item.name + "\"");
          refresh_state();
          rebuild_preset_browser();
          repaint();
        }
        return;
      }
    }
    return;
  }

  if (state_.open_overlay == OverlayKind::Tone3000)
  {
    const auto r = Layout::t3kSheetRect();
    const RectF srch_hit{r.x + 16.0f, r.y + 54.0f, r.w - 116.0f, 34.0f};
    if (!srch_hit.contains(pt.x, pt.y))
      state_.t3k_search_focused = false;

    if (!r.contains(pt.x, pt.y))
    {
      state_.open_overlay = OverlayKind::None;
      state_.t3k_search_focused = false;
      refresh_state();
      repaint();
      return;
    }

    // Header actions: [< Back] | [Local Files | TONE3000] | [@user / Sign In] [x]
    if (RectF{r.x + 16.0f, r.y + 14.0f, 72.0f, 28.0f}.contains(pt.x, pt.y) ||
        RectF{r.right() - 36.0f, r.y + 14.0f, 22.0f, 28.0f}.contains(pt.x, pt.y))
    {
      state_.open_overlay = OverlayKind::None;
      refresh_state();
      repaint();
      return;
    }
    const RectF src_cap{r.x + 230.0f, r.y + 14.0f, 236.0f, 28.0f};
    if (RectF{src_cap.x + 2.0f, src_cap.y + 2.0f, 116.0f, 24.0f}.contains(pt.x, pt.y))
    {
      state_.library_tab = state_.t3k_ir_only ? AssetKind::Ir : AssetKind::Nam;
      state_.library_search_focused = false;
      state_.open_overlay = OverlayKind::Library;
      refresh_state();
      repaint();
      return;
    }

    if (state_.t3k_signed_in)
    {
      if (RectF{r.right() - 114.0f, r.y + 14.0f, 72.0f, 28.0f}.contains(pt.x, pt.y))
      {
        processor_.t3k().sign_out();
        state_.t3k_status = "Signed out";
        refresh_state();
        repaint();
        return;
      }
    }
    else
    {
      if (RectF{r.right() - 124.0f, r.y + 14.0f, 82.0f, 28.0f}.contains(pt.x, pt.y))
      {
        state_.t3k_status = "Opening browser for TONE3000 Sign-In...";
        juce::Component::SafePointer<NamEvoAudioProcessorEditor> safe_this(this);
        processor_.t3k().start_oauth_login([safe_this](bool ok, const juce::String& msg)
        {
          juce::MessageManager::callAsync([safe_this, ok, msg]
          {
            if (auto* ed = safe_this.getComponent())
            {
              ed->state_.t3k_status = msg;
              if (ok)
              {
                ed->state_.t3k_show_auth_panel = false;
                ed->trigger_t3k_search(1);
              }
              ed->refresh_state();
              ed->repaint();
            }
          });
        });
        repaint();
        return;
      }
    }

    if (state_.t3k_show_auth_panel)
    {
      const RectF card{r.cx() - 250.0f, r.y + 112.0f, 500.0f, 268.0f};
      const RectF key_box{card.x + 28.0f, card.y + 104.0f, card.w - 56.0f, 34.0f};
      if (key_box.contains(pt.x, pt.y))
      {
        state_.t3k_key_editing = true;
        grabKeyboardFocus();
        repaint();
        return;
      }
      if (RectF{card.cx() - 150.0f, card.y + 158.0f, 142.0f, 34.0f}.contains(pt.x, pt.y))
      {
        processor_.t3k().set_client_id(state_.t3k_key_input);
        state_.t3k_key_editing = false;
        if (processor_.t3k().has_client_id())
        {
          state_.t3k_status = "Opening browser for TONE3000 Sign-In...";
          juce::Component::SafePointer<NamEvoAudioProcessorEditor> safe_this(this);
          processor_.t3k().start_oauth_login([safe_this](bool ok, const juce::String& msg)
          {
            juce::MessageManager::callAsync([safe_this, ok, msg]
            {
              if (auto* ed = safe_this.getComponent())
              {
                ed->state_.t3k_status = msg;
                if (ok)
                {
                  ed->state_.t3k_show_auth_panel = false;
                  ed->trigger_t3k_search(1);
                }
                ed->refresh_state();
                ed->repaint();
              }
            });
          });
        }
        else
        {
          state_.t3k_status = "Please paste a valid t3k_pub_... key.";
        }
        repaint();
        return;
      }
      if (RectF{card.cx() + 8.0f, card.y + 158.0f, 142.0f, 34.0f}.contains(pt.x, pt.y))
      {
        state_.t3k_show_auth_panel = false;
        state_.t3k_key_editing = false;
        trigger_t3k_search(1);
        return;
      }
      return;
    }

    // Search bar (+ Tone2Vec Match WAV / Rec Clip in NAM mode)
    const float srch_w = state_.t3k_ir_only ? (r.w - 116.0f) : (r.w - 318.0f);
    const RectF srch{r.x + 16.0f, r.y + 54.0f, srch_w, 34.0f};
    const float go_w = state_.t3k_ir_only ? 76.0f : 70.0f;
    if (srch.contains(pt.x, pt.y))
    {
      if (state_.t3k_search.isNotEmpty() && RectF{srch.right() - 28.0f, srch.y + 4.0f, 24.0f, 26.0f}.contains(pt.x, pt.y))
      {
        state_.t3k_search = {};
        trigger_t3k_search(1);
      }
      state_.t3k_search_focused = true;
      t3k_caret_reset_ms_ = juce::Time::getMillisecondCounter();
      state_.t3k_caret_visible = true;
      grabKeyboardFocus();
      repaint();
      return;
    }
    if (RectF{srch.right() + 8.0f, srch.y, go_w, 34.0f}.contains(pt.x, pt.y))
    {
      state_.t3k_selected_tone_id = -1;
      trigger_t3k_search(1);
      return;
    }
    if (!state_.t3k_ir_only)
    {
      const float wav_x = srch.right() + 8.0f + go_w + 8.0f;
      if (RectF{wav_x, srch.y, 94.0f, 34.0f}.contains(pt.x, pt.y))
      {
        open_t3k_audio_file_picker();
        return;
      }
      const float rec_x = wav_x + 94.0f + 8.0f;
      if (RectF{rec_x, srch.y, 100.0f, 34.0f}.contains(pt.x, pt.y))
      {
        toggle_t3k_clip_recording();
        return;
      }
    }

    // Sort & Gear filter pills
    const float fy = r.y + 96.0f;
    const RectF sort_cap{r.x + 16.0f, fy, 276.0f, 28.0f};
    if (RectF{sort_cap.x + 2.0f, sort_cap.y + 2.0f, 76.0f, 24.0f}.contains(pt.x, pt.y))
    {
      state_.t3k_sort = T3kSort::Trending; state_.t3k_selected_tone_id = -1; trigger_t3k_search(1); return;
    }
    if (RectF{sort_cap.x + 78.0f, sort_cap.y + 2.0f, 50.0f, 24.0f}.contains(pt.x, pt.y))
    {
      state_.t3k_sort = T3kSort::MostDownloaded; state_.t3k_selected_tone_id = -1; trigger_t3k_search(1); return;
    }
    if (RectF{sort_cap.x + 128.0f, sort_cap.y + 2.0f, 64.0f, 24.0f}.contains(pt.x, pt.y))
    {
      state_.t3k_sort = T3kSort::Latest; state_.t3k_selected_tone_id = -1; trigger_t3k_search(1); return;
    }
    if (RectF{sort_cap.x + 192.0f, sort_cap.y + 2.0f, 82.0f, 24.0f}.contains(pt.x, pt.y))
    {
      state_.t3k_sort = T3kSort::Favorites; state_.t3k_selected_tone_id = -1; trigger_t3k_search(1); return;
    }

    if (!state_.t3k_ir_only)
    {
      const RectF gear_cap{sort_cap.right() + 10.0f, fy, 434.0f, 28.0f};
      const float gws[6] = {46.0f, 86.0f, 84.0f, 72.0f, 62.0f, 80.0f};
      float gx = gear_cap.x + 2.0f;
      for (int i = 0; i < 6; ++i)
      {
        if (RectF{gx, gear_cap.y + 2.0f, gws[i], 24.0f}.contains(pt.x, pt.y))
        {
          const auto chosen = static_cast<T3kGearFilter>(i);
          state_.t3k_gear = (state_.t3k_gear == chosen && i != 0) ? T3kGearFilter::All : chosen;
          state_.t3k_selected_tone_id = -1;
          trigger_t3k_search(1);
          return;
        }
        gx += gws[i];
      }
    }

    const float content_y = r.y + 136.0f;
    const float footer_y = r.bottom() - 36.0f;

    if (state_.t3k_selected_tone_id > 0)
    {
      if (RectF{r.x + 16.0f, content_y, 118.0f, 28.0f}.contains(pt.x, pt.y))
      {
        state_.t3k_selected_tone_id = -1;
        state_.t3k_models.clear();
        repaint();
        return;
      }
      if (!state_.t3k_ir_only && !state_.t3k_models.empty() &&
          RectF{r.right() - 334.0f, content_y, 102.0f, 28.0f}.contains(pt.x, pt.y))
      {
        trigger_t3k_similar_model(state_.t3k_models.front().id, state_.t3k_selected_card.title);
        return;
      }
      if (RectF{r.right() - 226.0f, content_y, 98.0f, 28.0f}.contains(pt.x, pt.y))
      {
        toggle_t3k_favorite(state_.t3k_selected_card.id, !state_.t3k_selected_card.favorited);
        return;
      }
      if (RectF{r.right() - 122.0f, content_y, 106.0f, 28.0f}.contains(pt.x, pt.y))
      {
        const juce::String u = state_.t3k_selected_card.url.isNotEmpty()
                                   ? state_.t3k_selected_card.url
                                   : ("https://www.tone3000.com/tones/" + juce::String(state_.t3k_selected_tone_id));
        juce::URL(u).launchInDefaultBrowser();
        return;
      }
      const float rx = r.x + 16.0f + 480.0f + 14.0f;
      const float rw = r.right() - 16.0f - rx;
      const float list_y = content_y + 36.0f + 26.0f;
      const float row_h = 40.0f;
      const int max_rows = std::max(1, static_cast<int>((footer_y - list_y - 8.0f) / row_h));
      for (int i = 0; i < max_rows; ++i)
      {
        const int idx = state_.t3k_models_scroll + i;
        if (idx >= static_cast<int>(state_.t3k_models.size())) break;
        const RectF row{rx, list_y + static_cast<float>(i) * row_h, rw, row_h - 4.0f};
        if (row.contains(pt.x, pt.y))
        {
          load_t3k_model(state_.t3k_models[static_cast<std::size_t>(idx)]);
          return;
        }
      }
      return;
    }

    // 2-col x 3-row visual cards (check top-right Heart & Info icons before card load)
    const float gap = 12.0f;
    const float cw = (r.w - 32.0f - gap) * 0.5f;
    const float ch = 116.0f;
    for (int i = 0; i < std::min(6, static_cast<int>(state_.t3k_tones.size())); ++i)
    {
      const int col_i = i % 2;
      const int row_i = i / 2;
      const RectF card{r.x + 16.0f + static_cast<float>(col_i) * (cw + gap),
                       content_y + static_cast<float>(row_i) * (ch + 10.0f), cw, ch};
      if (card.contains(pt.x, pt.y))
      {
        const auto& t = state_.t3k_tones[static_cast<std::size_t>(i)];
        if (RectF{card.right() - 66.0f, card.y + 10.0f, 26.0f, 26.0f}.contains(pt.x, pt.y))
        {
          toggle_t3k_favorite(t.id, !t.favorited);
          return;
        }
        if (RectF{card.right() - 36.0f, card.y + 10.0f, 26.0f, 26.0f}.contains(pt.x, pt.y))
        {
          open_t3k_tone_info(t);
          return;
        }
        open_t3k_tone(t);
        return;
      }
    }

    // Pagination
    if (RectF{r.right() - 178.0f, footer_y, 28.0f, 26.0f}.contains(pt.x, pt.y) && state_.t3k_page > 1)
    {
      if (state_.t3k_similar_mode)
        apply_t3k_similar_page(state_.t3k_page - 1);
      else
        trigger_t3k_search(state_.t3k_page - 1);
      return;
    }
    if (RectF{r.right() - 44.0f, footer_y, 28.0f, 26.0f}.contains(pt.x, pt.y) && state_.t3k_page < state_.t3k_total_pages)
    {
      if (state_.t3k_similar_mode)
        apply_t3k_similar_page(state_.t3k_page + 1);
      else
        trigger_t3k_search(state_.t3k_page + 1);
      return;
    }
    return;
  }

  const bool sa = state_.is_standalone;
  if (state_.open_overlay == OverlayKind::Tuner || state_.open_overlay == OverlayKind::CpuMonitor)
  {
    const auto r = (state_.open_overlay == OverlayKind::Tuner) ? Layout::tunerSheetRect() : Layout::cpuSheetRect();
    if (!r.contains(pt.x, pt.y) && !Layout::tunerPillRect(sa).contains(pt.x, pt.y) && !Layout::cpuPillRect(sa).contains(pt.x, pt.y))
    {
      state_.open_overlay = OverlayKind::None;
      refresh_state();
      repaint();
      return;
    }
  }

  if (state_.open_overlay == OverlayKind::Midi)
  {
    const auto r = Layout::midiSheetRect();
    if (!r.contains(pt.x, pt.y) || RectF{r.right() - 36.0f, r.y + 14.0f, 22.0f, 28.0f}.contains(pt.x, pt.y))
    {
      state_.open_overlay = OverlayKind::None;
      repaint();
      return;
    }
    if (RectF{r.right() - 294.0f, r.y + 14.0f, 168.0f, 28.0f}.contains(pt.x, pt.y))
    {
      processor_.midi_mapper().set_pc_switches_presets(!processor_.midi_mapper().pc_switches_presets());
      refresh_state();
      repaint();
      return;
    }
    if (RectF{r.right() - 118.0f, r.y + 14.0f, 76.0f, 28.0f}.contains(pt.x, pt.y))
    {
      processor_.midi_mapper().clear_all();
      state_.midi_scroll = 0;
      refresh_state();
      repaint();
      return;
    }

    const float qy = r.y + 52.0f;
    float qx = r.x + 106.0f;
    const float qw = (r.right() - 16.0f - qx - 24.0f) / 5.0f;
    const std::array<MidiLearnRequest, 5> qreqs = {{
        {MidiTargetKind::PresetPrev,  "action:preset_prev", "Preset Prev", MidiMode::Toggle},
        {MidiTargetKind::PresetNext,  "action:preset_next", "Preset Next", MidiMode::Toggle},
        {MidiTargetKind::AbToggle,    "action:ab_toggle",   "A / B Toggle", MidiMode::Toggle},
        {MidiTargetKind::TunerToggle, "action:tuner",       "Tuner Toggle", MidiMode::Toggle},
        {MidiTargetKind::MasterMute,  "action:master_mute", "Master Mute", MidiMode::Toggle}
    }};
    for (int i = 0; i < 5; ++i)
    {
      if (RectF{qx, qy, qw, 28.0f}.contains(pt.x, pt.y))
      {
        start_midi_learn(qreqs[static_cast<std::size_t>(i)]);
        return;
      }
      qx += qw + 6.0f;
    }

    const RectF list_box{r.x + 16.0f, r.y + 114.0f, r.w - 32.0f, r.bottom() - (r.y + 114.0f) - 38.0f};
    constexpr float kRowH = 38.0f;
    const int max_rows = std::max(1, static_cast<int>((list_box.h - 10.0f) / kRowH));
    for (int i = 0; i < max_rows; ++i)
    {
      const int idx = state_.midi_scroll + i;
      if (idx >= static_cast<int>(state_.midi_bindings.size())) break;
      const auto b = state_.midi_bindings[static_cast<std::size_t>(idx)];
      const RectF row{list_box.x + 6.0f, list_box.y + 6.0f + static_cast<float>(i) * kRowH, list_box.w - 12.0f, kRowH - 4.0f};
      if (RectF{row.x + 382.0f, row.y + 4.0f, 88.0f, row.h - 8.0f}.contains(pt.x, pt.y))
      {
        processor_.midi_mapper().cycle_mode_at(idx);
        refresh_state();
        repaint();
        return;
      }
      if (RectF{row.right() - 104.0f, row.y + 4.0f, 64.0f, row.h - 8.0f}.contains(pt.x, pt.y))
      {
        start_midi_learn({b.target_kind, b.target_id, b.display_name, b.mode});
        return;
      }
      if (RectF{row.right() - 34.0f, row.y + 4.0f, 28.0f, row.h - 8.0f}.contains(pt.x, pt.y))
      {
        processor_.midi_mapper().remove_binding_at(idx);
        state_.midi_scroll = std::max(0, std::min(state_.midi_scroll, static_cast<int>(processor_.midi_mapper().bindings().size()) - 1));
        refresh_state();
        repaint();
        return;
      }
    }
    return;
  }

  // 2. Top bar actions.
  if (Layout::presetPrevRect().contains(pt.x, pt.y))
  {
    if (e.mods.isPopupMenu())
    {
      start_midi_learn({MidiTargetKind::PresetPrev, "action:preset_prev", "Preset Prev", MidiMode::Toggle});
      return;
    }
    step_preset(-1);
    return;
  }
  if (Layout::presetNextRect().contains(pt.x, pt.y))
  {
    if (e.mods.isPopupMenu())
    {
      start_midi_learn({MidiTargetKind::PresetNext, "action:preset_next", "Preset Next", MidiMode::Toggle});
      return;
    }
    step_preset(+1);
    return;
  }
  if (Layout::presetNameRect().contains(pt.x, pt.y))
  {
    state_.open_overlay = (state_.open_overlay == OverlayKind::Templates) ? OverlayKind::None : OverlayKind::Templates;
    state_.preset_inline_mode = PresetInlineMode::None;
    if (state_.open_overlay == OverlayKind::Templates)
    {
      rebuild_preset_browser();
      grabKeyboardFocus();
    }
    refresh_state();
    repaint();
    return;
  }
  if (Layout::presetSaveRect().contains(pt.x, pt.y))
  {
    if (processor_.active_preset_is_user() && processor_.active_preset_file().existsAsFile())
    {
      if (processor_.save_user_preset(processor_.active_preset_file(), processor_.active_preset_name()))
      {
        show_preset_toast("Saved \"" + processor_.active_preset_name() + "\"");
        refresh_state();
        if (state_.open_overlay == OverlayKind::Templates)
          rebuild_preset_browser();
        repaint();
      }
    }
    else
    {
      state_.open_overlay = OverlayKind::Templates;
      open_preset_save_as();
      show_preset_toast("Templates are read-only - choose a name & folder.");
    }
    return;
  }
  if (Layout::abARect().contains(pt.x, pt.y))
  {
    if (e.mods.isPopupMenu()) { start_midi_learn({MidiTargetKind::AbToggle, "action:ab_toggle", "A / B Toggle", MidiMode::Toggle}); return; }
    processor_.set_active_ab(0); refresh_state(); repaint(); return;
  }
  if (Layout::abBRect().contains(pt.x, pt.y))
  {
    if (e.mods.isPopupMenu()) { start_midi_learn({MidiTargetKind::AbToggle, "action:ab_toggle", "A / B Toggle", MidiMode::Toggle}); return; }
    processor_.set_active_ab(1); refresh_state(); repaint(); return;
  }
  if (Layout::topMuteRect(sa).contains(pt.x, pt.y))
  {
    if (e.mods.isPopupMenu()) { start_midi_learn({MidiTargetKind::MasterMute, "action:master_mute", "Master Mute", MidiMode::Toggle}); return; }
    toggle_bool_param(processor_.apvts(), "output_mute");
    processor_.mark_preset_dirty();
    refresh_state();
    repaint();
    return;
  }
  if (Layout::tunerPillRect(sa).contains(pt.x, pt.y))
  {
    if (e.mods.isPopupMenu()) { start_midi_learn({MidiTargetKind::TunerToggle, "action:tuner", "Tuner Toggle", MidiMode::Toggle}); return; }
    state_.open_overlay = (state_.open_overlay == OverlayKind::Tuner) ? OverlayKind::None : OverlayKind::Tuner;
    refresh_state();
    repaint();
    return;
  }
  if (Layout::midiPillRect(sa).contains(pt.x, pt.y))
  {
    state_.open_overlay = (state_.open_overlay == OverlayKind::Midi) ? OverlayKind::None : OverlayKind::Midi;
    if (state_.open_overlay == OverlayKind::Midi)
      grabKeyboardFocus();
    refresh_state();
    repaint();
    return;
  }
  if (Layout::topInMeterRect(sa).contains(pt.x, pt.y))
  {
    state_.selected_target = InspectorTarget::InputGate;
    state_.open_overlay = OverlayKind::None;
    refresh_state();
    repaint();
    return;
  }
  if (Layout::topOutMeterRect(sa).contains(pt.x, pt.y))
  {
    state_.selected_target = InspectorTarget::OutputCalib;
    state_.open_overlay = OverlayKind::None;
    refresh_state();
    repaint();
    return;
  }
  if (Layout::lufsPillRect(sa).contains(pt.x, pt.y))
  {
    state_.selected_target = InspectorTarget::OutputCalib;
    state_.open_overlay = OverlayKind::None;
    refresh_state();
    repaint();
    return;
  }
  if (Layout::cpuPillRect(sa).contains(pt.x, pt.y))
  {
    state_.open_overlay = (state_.open_overlay == OverlayKind::CpuMonitor) ? OverlayKind::None : OverlayKind::CpuMonitor;
    refresh_state();
    repaint();
    return;
  }
  if (sa && Layout::settingsPillRect().contains(pt.x, pt.y))
  {
    if (on_open_audio_settings_)
      on_open_audio_settings_();
    return;
  }

  // 3. Signal chain nodes.
  const bool st_sl = state_.stereo_input && state_.stereo_splits[0].enabled;
  const bool st_sr = state_.stereo_input && state_.stereo_splits[1].enabled;
  const float ya = state_.stereo_input ? Layout::stereoRowCenterY(0, st_sl, st_sr) : (Layout::kRowAY + Layout::kCardH * 0.5f);
  const float yb = state_.stereo_input ? Layout::stereoRowCenterY(1, st_sl, st_sr) : (Layout::kRowBY + Layout::kCardH * 0.5f);
  const RectF in_ra{40.0f, ya - 16.0f, 64.0f, 32.0f};
  const RectF out_ra{1016.0f, ya - 16.0f, 64.0f, 32.0f};
  const RectF in_rb{40.0f, yb - 16.0f, 64.0f, 32.0f};
  const RectF out_rb{1016.0f, yb - 16.0f, 64.0f, 32.0f};

  if (in_ra.contains(pt.x, pt.y) || (state_.stereo_input && in_rb.contains(pt.x, pt.y)))
  {
    state_.selected_target = InspectorTarget::InputGate;
    refresh_state();
    repaint();
    return;
  }
  if (out_ra.contains(pt.x, pt.y) || (state_.stereo_input && out_rb.contains(pt.x, pt.y)))
  {
    state_.selected_target = InspectorTarget::OutputCalib;
    refresh_state();
    repaint();
    return;
  }

  auto col_in_any_split = [&](int c) -> bool
  {
    if (state_.stereo_input) return true;
    for (const auto& seg : state_.split_segments)
      if (seg.enabled && c >= seg.split_col && c < seg.merge_col)
        return true;
    return false;
  };

  if (state_.stereo_input)
  {
    // Stereo mode: handle S / M handles and wire-split dots on both Lane L (0) and Lane R (1).
    for (int lane = 0; lane < 2; ++lane)
    {
      const float ly = (lane == 0) ? ya : yb;
      const auto& seg = state_.stereo_splits[static_cast<std::size_t>(lane)];
      if (seg.enabled)
      {
        if (Layout::stereoHandleRect(seg.split_col, ly).contains(pt.x, pt.y))
        {
          selected_stereo_lane_ = lane;
          dragging_stereo_lane_ = lane;
          state_.selected_target = InspectorTarget::SplitMerge;
          drag_mode_ = DragMode::SplitHandle;
          refresh_state();
          repaint();
          return;
        }
        if (Layout::stereoHandleRect(seg.merge_col, ly).contains(pt.x, pt.y))
        {
          selected_stereo_lane_ = lane;
          dragging_stereo_lane_ = lane;
          state_.selected_target = InspectorTarget::SplitMerge;
          drag_mode_ = DragMode::MergeHandle;
          refresh_state();
          repaint();
          return;
        }
      }
      else
      {
        for (int b = 0; b < Layout::kGridCols; ++b)
        {
          if (Layout::stereoHandleRect(b, ly).contains(pt.x, pt.y))
          {
            const juce::String spfx = "st_split" + juce::String(lane) + "_";
            set_param_plain(processor_.apvts(), spfx + "en", 1.0f);
            set_param_plain(processor_.apvts(), spfx + "mode", 0.0f);
            set_param_plain(processor_.apvts(), spfx + "sc", static_cast<float>(b));
            set_param_plain(processor_.apvts(), spfx + "mc", static_cast<float>(std::min(Layout::kGridCols, b + 1)));
            selected_stereo_lane_ = lane;
            state_.selected_target = InspectorTarget::SplitMerge;
            refresh_state();
            repaint();
            return;
          }
        }
      }
    }
  }
  else
  {
    // Check existing S / M handles across all active Mono split segments.
    for (int i = 0; i < core::SignalGraph::kMaxSplits; ++i)
    {
      const auto& seg = state_.split_segments[static_cast<std::size_t>(i)];
      if (!seg.enabled) continue;
      if (Layout::splitHandleRect(seg.split_col).contains(pt.x, pt.y))
      {
        selected_stereo_lane_ = -1;
        dragging_stereo_lane_ = -1;
        selected_split_idx_ = i;
        dragging_split_idx_ = i;
        state_.selected_target = InspectorTarget::SplitMerge;
        drag_mode_ = DragMode::SplitHandle;
        refresh_state();
        repaint();
        return;
      }
      if (Layout::mergeHandleRect(seg.merge_col).contains(pt.x, pt.y))
      {
        selected_stereo_lane_ = -1;
        dragging_stereo_lane_ = -1;
        selected_split_idx_ = i;
        dragging_split_idx_ = i;
        state_.selected_target = InspectorTarget::SplitMerge;
        drag_mode_ = DragMode::MergeHandle;
        refresh_state();
        repaint();
        return;
      }
    }

    int free_seg = -1;
    for (int i = 0; i < core::SignalGraph::kMaxSplits; ++i)
      if (!state_.split_segments[static_cast<std::size_t>(i)].enabled) { free_seg = i; break; }

    if (free_seg >= 0)
    {
      for (int b = 0; b < Layout::kGridCols; ++b)
      {
        if (col_in_any_split(b)) continue;
        if (Layout::splitHandleRect(b).contains(pt.x, pt.y))
        {
          const int mc = std::min(Layout::kGridCols, b + 1);
          if (free_seg == 0)
          {
            set_param_plain(processor_.apvts(), "split_mode", 1.0f);
            set_param_plain(processor_.apvts(), "split_col", static_cast<float>(b));
            set_param_plain(processor_.apvts(), "merge_col", static_cast<float>(mc));
          }
          else
          {
            const juce::String spfx = "split" + juce::String(free_seg) + "_";
            set_param_plain(processor_.apvts(), spfx + "en", 1.0f);
            set_param_plain(processor_.apvts(), spfx + "mode", 0.0f);
            set_param_plain(processor_.apvts(), spfx + "sc", static_cast<float>(b));
            set_param_plain(processor_.apvts(), spfx + "mc", static_cast<float>(mc));
          }
          selected_stereo_lane_ = -1;
          selected_split_idx_ = free_seg;
          state_.selected_target = InspectorTarget::SplitMerge;
          refresh_state();
          repaint();
          return;
        }
      }
    }
  }

  const int row_count = state_.stereo_input ? core::SignalGraph::kMaxRows : 2;
  for (int row = 0; row < row_count; ++row)
  {
    for (int col_i = 0; col_i < Layout::kGridCols; ++col_i)
    {
      if (!state_.stereo_input && row == 1 && !col_in_any_split(col_i))
        continue;
      if (state_.stereo_input)
      {
        if (row == 2 && !(st_sl && col_i >= state_.stereo_splits[0].split_col && col_i < state_.stereo_splits[0].merge_col))
          continue;
        if (row == 3 && !(st_sr && col_i >= state_.stereo_splits[1].split_col && col_i < state_.stereo_splits[1].merge_col))
          continue;
      }
      const auto r = state_.stereo_input ? Layout::stereoCellRect(row, col_i, st_sl, st_sr)
                                         : Layout::gridCellRect(row, col_i);
      if (r.contains(pt.x, pt.y))
      {
        const auto& card = state_.slots[static_cast<std::size_t>(row)][static_cast<std::size_t>(col_i)];
        state_.selected_target = InspectorTarget::Slot;
        state_.selected_path = row;
        state_.selected_slot = col_i;

        if (e.mods.isPopupMenu())
        {
          open_slot_context_menu(row, col_i, pt.x, pt.y);
          refresh_state();
          repaint();
          return;
        }

        if (card.enabled)
        {
          pending_drag_row_ = row;
          pending_drag_col_ = col_i;
          drag_start_x_ = pt.x;
          drag_start_y_ = pt.y;
        }
        refresh_state();
        repaint();
        return;
      }
    }
  }

  // 4. Inspector pills, Active Model Card & knobs.
  for (const auto& pill : state_.inspector_pills)
  {
    if (pill.rect.contains(pt.x, pt.y))
    {
      handle_pill_click(pill.id);
      refresh_state();
      repaint();
      return;
    }
  }

  if (state_.inspector_asset_card_visible)
  {
    const auto hdr = Layout::inspectorHeaderRect();
    if (RectF{hdr.x, hdr.y + 44.0f, hdr.w, 120.0f}.contains(pt.x, pt.y))
    {
      if (state_.inspector_asset_is_t3k)
      {
        open_t3k_browser();
      }
      else
      {
        state_.library_tab = state_.inspector_asset_is_ir ? AssetKind::Ir : AssetKind::Nam;
        state_.library_search_focused = false;
        state_.open_overlay = OverlayKind::Library;
        grabKeyboardFocus();
        refresh_state();
        repaint();
      }
      return;
    }
  }

  for (const auto& knob : state_.inspector_knobs)
  {
    if (knob.rect.contains(pt.x, pt.y))
    {
      if (e.mods.isPopupMenu())
      {
        open_knob_context_menu(knob, pt.x, pt.y);
        return;
      }
      const RectF val_box{knob.rect.x + 4.0f, knob.rect.bottom() - 52.0f, knob.rect.w - 8.0f, 24.0f};
      if (val_box.contains(pt.x, pt.y))
      {
        begin_knob_edit(knob);
        return;
      }
      if (editing_knob_param_.isNotEmpty())
        commit_knob_edit();
      drag_mode_ = DragMode::Knob;
      dragging_param_ = knob.param_id;
      drag_start_y_ = pt.y;
      drag_start_norm_ = knob.norm;
      if (auto* p = processor_.apvts().getParameter(dragging_param_))
        p->beginChangeGesture();
      repaint();
      return;
    }
  }

  if (editing_knob_param_.isNotEmpty())
    commit_knob_edit();
}

void NamEvoAudioProcessorEditor::mouseDrag(const juce::MouseEvent& e)
{
  const auto pt = to_design(e.position);

  if (drag_mode_ == DragMode::Knob && dragging_param_.isNotEmpty())
  {
    const float dy = pt.y - drag_start_y_;
    const float next = KnobLogic::apply_drag(drag_start_norm_, dy, e.mods.isShiftDown());
    drag_start_y_ = pt.y;
    drag_start_norm_ = next;
    set_param_norm_drag(processor_.apvts(), dragging_param_, next);
    processor_.mark_preset_dirty();
    refresh_state();
    repaint();
    return;
  }

  if (drag_mode_ == DragMode::SplitHandle || drag_mode_ == DragMode::MergeHandle)
  {
    if (dragging_stereo_lane_ == 0 || dragging_stereo_lane_ == 1)
    {
      const auto& seg = state_.stereo_splits[static_cast<std::size_t>(dragging_stereo_lane_)];
      const juce::String spfx = "st_split" + juce::String(dragging_stereo_lane_) + "_";
      if (drag_mode_ == DragMode::SplitHandle)
      {
        const int b = std::clamp(Layout::nearestBoundary(pt.x), 0, seg.merge_col - 1);
        if (b != seg.split_col)
        {
          set_param_plain(processor_.apvts(), spfx + "sc", static_cast<float>(b));
          refresh_state();
          repaint();
        }
      }
      else
      {
        const int b = std::clamp(Layout::nearestBoundary(pt.x), seg.split_col + 1, Layout::kGridCols);
        if (b != seg.merge_col)
        {
          set_param_plain(processor_.apvts(), spfx + "mc", static_cast<float>(b));
          refresh_state();
          repaint();
        }
      }
      return;
    }

    const int si = std::clamp(dragging_split_idx_, 0, core::SignalGraph::kMaxSplits - 1);
    const auto& seg = state_.split_segments[static_cast<std::size_t>(si)];
    int min_b = 0;
    int max_b = Layout::kGridCols;
    for (int i = 0; i < core::SignalGraph::kMaxSplits; ++i)
    {
      if (i == si || !state_.split_segments[static_cast<std::size_t>(i)].enabled) continue;
      const auto& o = state_.split_segments[static_cast<std::size_t>(i)];
      if (o.merge_col <= seg.split_col) min_b = std::max(min_b, o.merge_col);
      if (o.split_col >= seg.merge_col) max_b = std::min(max_b, o.split_col);
    }

    if (drag_mode_ == DragMode::SplitHandle)
    {
      const int b = std::clamp(Layout::nearestBoundary(pt.x), min_b, seg.merge_col - 1);
      if (b != seg.split_col)
      {
        const juce::String pname = (si == 0) ? "split_col" : ("split" + juce::String(si) + "_sc");
        set_param_plain(processor_.apvts(), pname, static_cast<float>(b));
        refresh_state();
        repaint();
      }
    }
    else
    {
      const int b = std::clamp(Layout::nearestBoundary(pt.x), seg.split_col + 1, max_b);
      if (b != seg.merge_col)
      {
        const juce::String pname = (si == 0) ? "merge_col" : ("split" + juce::String(si) + "_mc");
        set_param_plain(processor_.apvts(), pname, static_cast<float>(b));
        refresh_state();
        repaint();
      }
    }
    return;
  }

  // Promote pending block click to block drag once moved > 6 design pixels.
  if (drag_mode_ == DragMode::None && pending_drag_row_ >= 0)
  {
    const float dist = std::hypot(pt.x - drag_start_x_, pt.y - drag_start_y_);
    if (dist > 6.0f)
    {
      drag_mode_ = DragMode::Block;
      state_.dragging_block = true;
      state_.drag_src_row = pending_drag_row_;
      state_.drag_src_col = pending_drag_col_;
    }
  }

  if (drag_mode_ == DragMode::Block)
  {
    state_.drag_cursor_x = pt.x;
    state_.drag_cursor_y = pt.y;
    state_.drag_hover_row = -1;
    state_.drag_hover_col = -1;
    state_.drag_over_delete = Layout::dragDeleteZoneRect().contains(pt.x, pt.y);
    if (!state_.drag_over_delete)
    {
      const int rc = state_.stereo_input ? core::SignalGraph::kMaxRows : 2;
      const bool sl = state_.stereo_input && state_.stereo_splits[0].enabled;
      const bool sr = state_.stereo_input && state_.stereo_splits[1].enabled;
      for (int row = 0; row < rc; ++row)
      {
        for (int col_i = 0; col_i < Layout::kGridCols; ++col_i)
        {
          const auto cr = state_.stereo_input ? Layout::stereoCellRect(row, col_i, sl, sr)
                                              : Layout::gridCellRect(row, col_i);
          if (cr.contains(pt.x, pt.y))
          {
            state_.drag_hover_row = row;
            state_.drag_hover_col = col_i;
            break;
          }
        }
      }
    }
    repaint();
  }
}

void NamEvoAudioProcessorEditor::mouseUp(const juce::MouseEvent&)
{
  if (drag_mode_ == DragMode::Block && state_.drag_src_row >= 0 && state_.drag_src_col >= 0)
  {
    if (state_.drag_over_delete)
    {
      const int dr = state_.drag_src_row;
      const int dc = state_.drag_src_col;
      set_param_plain(processor_.apvts(), NamEvoAudioProcessor::slot_param_id(dr, dc, "en"), 0.0f);
      processor_.clear_slot_asset(dr, dc);
      processor_.mark_preset_dirty();
      state_.selected_target = InspectorTarget::Slot;
      state_.selected_path = dr;
      state_.selected_slot = dc;
    }
    else if (state_.drag_hover_row >= 0 && state_.drag_hover_col >= 0)
    {
      processor_.move_or_swap_slot(state_.drag_src_row, state_.drag_src_col,
                                   state_.drag_hover_row, state_.drag_hover_col);
      state_.selected_target = InspectorTarget::Slot;
      state_.selected_path = state_.drag_hover_row;
      state_.selected_slot = state_.drag_hover_col;
    }
  }

  if (drag_mode_ == DragMode::Knob && dragging_param_.isNotEmpty())
  {
    if (auto* p = processor_.apvts().getParameter(dragging_param_))
      p->endChangeGesture();
  }

  drag_mode_ = DragMode::None;
  dragging_param_.clear();
  pending_drag_row_ = -1;
  pending_drag_col_ = -1;
  state_.dragging_block = false;
  state_.drag_src_row = -1;
  state_.drag_src_col = -1;
  state_.drag_hover_row = -1;
  state_.drag_hover_col = -1;
  state_.drag_over_delete = false;
  refresh_state();
  repaint();
}

void NamEvoAudioProcessorEditor::mouseDoubleClick(const juce::MouseEvent& e)
{
  const auto pt = to_design(e.position);
  for (const auto& knob : state_.inspector_knobs)
  {
    if (knob.rect.contains(pt.x, pt.y))
    {
      const RectF val_box{knob.rect.x + 4.0f, knob.rect.bottom() - 52.0f, knob.rect.w - 8.0f, 24.0f};
      if (val_box.contains(pt.x, pt.y))
      {
        if (editing_knob_param_ == knob.param_id)
        {
          editing_knob_select_all_ = true;
          refresh_state();
          repaint();
        }
        return;
      }
      if (editing_knob_param_.isNotEmpty())
        cancel_knob_edit();
      set_param_norm(processor_.apvts(), knob.param_id, knob.default_norm);
      processor_.mark_preset_dirty();
      refresh_state();
      repaint();
      return;
    }
  }
}

void NamEvoAudioProcessorEditor::mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel)
{
  const auto pt = to_design(e.position);
  if (state_.ctx_menu_open && state_.ctx_menu_rect.contains(pt.x, pt.y))
  {
    const int total = static_cast<int>(state_.ctx_menu_items.size());
    const int visible = std::min(total, std::max(1, state_.ctx_menu_max_visible));
    const int max_s = std::max(0, total - visible);
    state_.ctx_menu_scroll = std::clamp(state_.ctx_menu_scroll - (wheel.deltaY > 0.0f ? 2 : -2), 0, max_s);
    repaint();
    return;
  }
  if (state_.open_overlay == OverlayKind::None && !state_.ctx_menu_open)
  {
    for (const auto& knob : state_.inspector_knobs)
    {
      if (knob.rect.contains(pt.x, pt.y))
      {
        if (editing_knob_param_.isNotEmpty())
          cancel_knob_edit();
        const float next = KnobLogic::apply_wheel(knob.norm, wheel.deltaY, e.mods.isShiftDown());
        set_param_norm(processor_.apvts(), knob.param_id, next);
        processor_.mark_preset_dirty();
        refresh_state();
        repaint();
        return;
      }
    }
  }
  if (state_.open_overlay == OverlayKind::Library)
  {
    const auto r = Layout::librarySheetRect();
    const RectF left_pane{r.x + 16.0f, r.y + 54.0f, 296.0f, r.h - 70.0f};
    if (left_pane.contains(pt.x, pt.y))
    {
      const int max_fscroll = std::max(0, static_cast<int>(state_.library_folders.size()) - 12);
      state_.library_folder_scroll = std::clamp(state_.library_folder_scroll - (wheel.deltaY > 0.0f ? 2 : -2), 0, max_fscroll);
      repaint();
    }
    else if (r.contains(pt.x, pt.y))
    {
      const int max_scroll = std::max(0, static_cast<int>(state_.library_rows.size()) - 10);
      state_.library_scroll = std::clamp(state_.library_scroll - (wheel.deltaY > 0.0f ? 2 : -2), 0, max_scroll);
      repaint();
    }
  }
  else if (state_.open_overlay == OverlayKind::Tone3000 && state_.t3k_selected_tone_id > 0)
  {
    if (Layout::t3kSheetRect().contains(pt.x, pt.y))
    {
      const int max_scroll = std::max(0, static_cast<int>(state_.t3k_models.size()) - 6);
      state_.t3k_models_scroll = std::clamp(state_.t3k_models_scroll - (wheel.deltaY > 0.0f ? 2 : -2), 0, max_scroll);
      repaint();
    }
  }
  else if (state_.open_overlay == OverlayKind::Templates)
  {
    if (Layout::templateSheetRect().contains(pt.x, pt.y))
    {
      const int max_scroll = std::max(0, static_cast<int>(state_.preset_rows.size()) - 8);
      state_.preset_scroll = std::clamp(state_.preset_scroll - (wheel.deltaY > 0.0f ? 2 : -2), 0, max_scroll);
      repaint();
    }
  }
  else if (state_.open_overlay == OverlayKind::Midi)
  {
    if (Layout::midiSheetRect().contains(pt.x, pt.y))
    {
      const int max_scroll = std::max(0, static_cast<int>(state_.midi_bindings.size()) - 7);
      state_.midi_scroll = std::clamp(state_.midi_scroll - (wheel.deltaY > 0.0f ? 2 : -2), 0, max_scroll);
      repaint();
    }
  }
}

bool NamEvoAudioProcessorEditor::keyPressed(const juce::KeyPress& key)
{
  if (state_.midi_learning && key == juce::KeyPress::escapeKey)
  {
    processor_.midi_mapper().cancel_learn();
    refresh_state();
    repaint();
    return true;
  }
  if (state_.open_overlay == OverlayKind::Midi && key == juce::KeyPress::escapeKey)
  {
    state_.open_overlay = OverlayKind::None;
    repaint();
    return true;
  }
  if (editing_knob_param_.isNotEmpty())
  {
    if (key == juce::KeyPress::escapeKey)
    {
      cancel_knob_edit();
      return true;
    }
    if (key == juce::KeyPress::returnKey)
    {
      commit_knob_edit();
      return true;
    }
    if (key == juce::KeyPress('a', juce::ModifierKeys::commandModifier, 0))
    {
      editing_knob_select_all_ = true;
      refresh_state();
      repaint();
      return true;
    }
    if (key == juce::KeyPress('v', juce::ModifierKeys::commandModifier, 0))
    {
      editing_knob_text_ = juce::SystemClipboard::getTextFromClipboard().trim().substring(0, 16);
      editing_knob_select_all_ = false;
      refresh_state();
      repaint();
      return true;
    }
    if (key == juce::KeyPress::backspaceKey || key == juce::KeyPress::deleteKey)
    {
      if (editing_knob_select_all_)
        editing_knob_text_.clear();
      else
        editing_knob_text_ = editing_knob_text_.dropLastCharacters(1);
      editing_knob_select_all_ = false;
      refresh_state();
      repaint();
      return true;
    }
    const auto ch = key.getTextCharacter();
    if (ch >= 32 && ch < 127)
    {
      if (editing_knob_select_all_)
      {
        editing_knob_text_ = juce::String::charToString(ch);
        editing_knob_select_all_ = false;
      }
      else if (editing_knob_text_.length() < 16)
      {
        editing_knob_text_ += juce::String::charToString(ch);
      }
      refresh_state();
      repaint();
      return true;
    }
    return true;
  }

  if (state_.ctx_menu_open && key == juce::KeyPress::escapeKey)
  {
    state_.ctx_menu_open = false;
    state_.ctx_menu_hover_idx = -1;
    repaint();
    return true;
  }

  if (state_.open_overlay == OverlayKind::Tone3000)
  {
    if (key == juce::KeyPress::escapeKey)
    {
      if (state_.t3k_show_auth_panel)
      {
        state_.t3k_show_auth_panel = false;
        state_.t3k_key_editing = false;
      }
      else if (state_.t3k_selected_tone_id > 0)
      {
        state_.t3k_selected_tone_id = -1;
        state_.t3k_models.clear();
      }
      else
      {
        state_.open_overlay = OverlayKind::None;
      }
      repaint();
      return true;
    }

    if (state_.t3k_show_auth_panel && state_.t3k_key_editing)
    {
      if (key == juce::KeyPress('v', juce::ModifierKeys::commandModifier, 0))
      {
        state_.t3k_key_input = juce::SystemClipboard::getTextFromClipboard().trim();
        repaint();
        return true;
      }
      if (key == juce::KeyPress::backspaceKey)
      {
        state_.t3k_key_input = state_.t3k_key_input.dropLastCharacters(1);
        repaint();
        return true;
      }
      if (key == juce::KeyPress::returnKey)
      {
        processor_.t3k().set_client_id(state_.t3k_key_input);
        state_.t3k_key_editing = false;
        repaint();
        return true;
      }
      const auto ch = key.getTextCharacter();
      if (ch >= 32 && ch < 127 && state_.t3k_key_input.length() < 96)
      {
        state_.t3k_key_input += juce::String::charToString(ch);
        repaint();
      }
      return true;
    }

    if (key == juce::KeyPress('v', juce::ModifierKeys::commandModifier, 0))
    {
      const auto clip = juce::SystemClipboard::getTextFromClipboard().trim();
      if (clip.isNotEmpty())
      {
        state_.t3k_search = (state_.t3k_search + clip).substring(0, 64);
        state_.t3k_search_focused = true;
        t3k_caret_reset_ms_ = juce::Time::getMillisecondCounter();
        state_.t3k_caret_visible = true;
        repaint();
      }
      return true;
    }
    if (key == juce::KeyPress::returnKey)
    {
      state_.t3k_selected_tone_id = -1;
      trigger_t3k_search(1);
      return true;
    }
    if (key == juce::KeyPress::backspaceKey)
    {
      state_.t3k_search_focused = true;
      t3k_caret_reset_ms_ = juce::Time::getMillisecondCounter();
      state_.t3k_caret_visible = true;
      if (state_.t3k_search.isNotEmpty())
      {
        state_.t3k_search = state_.t3k_search.dropLastCharacters(1);
        repaint();
      }
      return true;
    }
    const auto ch = key.getTextCharacter();
    if (ch >= 32 && ch < 127 && state_.t3k_search.length() < 64)
    {
      state_.t3k_search += juce::String::charToString(ch);
      state_.t3k_search_focused = true;
      t3k_caret_reset_ms_ = juce::Time::getMillisecondCounter();
      state_.t3k_caret_visible = true;
      repaint();
      return true;
    }
    return false;
  }

  if (state_.open_overlay == OverlayKind::Templates)
  {
    if (key == juce::KeyPress::escapeKey)
    {
      if (state_.preset_inline_mode != PresetInlineMode::None)
      {
        state_.preset_inline_mode = PresetInlineMode::None;
      }
      else if (state_.preset_search.isNotEmpty())
      {
        state_.preset_search = {};
        state_.preset_scroll = 0;
        rebuild_preset_browser();
      }
      else
      {
        state_.open_overlay = OverlayKind::None;
      }
      repaint();
      return true;
    }

    if (state_.preset_inline_mode != PresetInlineMode::None)
    {
      if (key == juce::KeyPress::returnKey)
      {
        confirm_preset_inline();
        return true;
      }
      if (key == juce::KeyPress::backspaceKey)
      {
        if (state_.preset_input_text.isNotEmpty())
          state_.preset_input_text = state_.preset_input_text.dropLastCharacters(1);
        repaint();
        return true;
      }
      const auto ch = key.getTextCharacter();
      if (ch >= 32 && ch < 127 && state_.preset_input_text.length() < 48)
      {
        state_.preset_input_text += juce::String::charToString(ch);
        repaint();
        return true;
      }
      return true;
    }

    if (key == juce::KeyPress::backspaceKey)
    {
      if (state_.preset_search.isNotEmpty())
      {
        state_.preset_search = state_.preset_search.dropLastCharacters(1);
        state_.preset_scroll = 0;
        rebuild_preset_browser();
        repaint();
      }
      return true;
    }
    const auto ch = key.getTextCharacter();
    if (ch >= 32 && ch < 127)
    {
      state_.preset_search += juce::String::charToString(ch);
      state_.preset_scroll = 0;
      rebuild_preset_browser();
      repaint();
      return true;
    }
    return false;
  }

  if (state_.open_overlay != OverlayKind::Library)
    return false;

  if (key == juce::KeyPress::escapeKey)
  {
    if (state_.library_search.isNotEmpty())
    {
      state_.library_search = {};
      state_.library_scroll = 0;
    }
    else
    {
      state_.open_overlay = OverlayKind::None;
      state_.library_search_focused = false;
    }
    refresh_state();
    repaint();
    return true;
  }

  if (!state_.library_search_focused)
    return false;

  if (key == juce::KeyPress::backspaceKey)
  {
    if (state_.library_search.isNotEmpty())
    {
      state_.library_search = state_.library_search.dropLastCharacters(1);
      state_.library_scroll = 0;
      refresh_state();
      repaint();
    }
    return true;
  }

  const auto ch = key.getTextCharacter();
  if (ch >= 32 && ch < 127)
  {
    state_.library_search += juce::String::charToString(ch);
    state_.library_scroll = 0;
    refresh_state();
    repaint();
    return true;
  }
  return false;
}

void NamEvoAudioProcessorEditor::begin_knob_edit(const ui::KnobView& knob)
{
  editing_knob_param_ = knob.param_id;
  editing_knob_is_pct_ = knob.value_text.contains("%");
  editing_knob_is_pan_ = knob.label.containsIgnoreCase("Pan");
  editing_knob_select_all_ = true;

  juce::String init = knob.value_text.trim();
  if (init.endsWithIgnoreCase(" kHz"))
    init = init.dropLastCharacters(4).trim() + "k";
  else if (init.endsWithIgnoreCase(" Hz"))
    init = init.dropLastCharacters(3).trim();
  else if (init.endsWithIgnoreCase(" dBu"))
    init = init.dropLastCharacters(4).trim();
  else if (init.endsWithIgnoreCase(" dB"))
    init = init.dropLastCharacters(3).trim();
  else if (init.endsWithIgnoreCase(" ms"))
    init = init.dropLastCharacters(3).trim();
  else if (init.endsWith("%"))
    init = init.dropLastCharacters(1).trim();
  if (init.startsWith("+"))
    init = init.substring(1);

  editing_knob_text_ = init;
  grabKeyboardFocus();
  refresh_state();
  repaint();
}

void NamEvoAudioProcessorEditor::commit_knob_edit()
{
  if (editing_knob_param_.isEmpty())
    return;

  if (auto* param = processor_.apvts().getParameter(editing_knob_param_))
  {
    const auto& range = param->getNormalisableRange();
    float plain_val = 0.0f;
    if (KnobLogic::parse_value(editing_knob_text_.toStdString(), range.start, range.end,
                               editing_knob_is_pct_, editing_knob_is_pan_, plain_val))
    {
      set_param_plain(processor_.apvts(), editing_knob_param_, plain_val);
      processor_.mark_preset_dirty();
    }
  }

  editing_knob_param_.clear();
  editing_knob_text_.clear();
  editing_knob_select_all_ = false;
  refresh_state();
  repaint();
}

void NamEvoAudioProcessorEditor::cancel_knob_edit()
{
  editing_knob_param_.clear();
  editing_knob_text_.clear();
  editing_knob_select_all_ = false;
  refresh_state();
  repaint();
}

void NamEvoAudioProcessorEditor::start_midi_learn(const MidiLearnRequest& req)
{
  processor_.midi_mapper().arm_learn(req);
  grabKeyboardFocus();
  refresh_state();
  repaint();
}

juce::String NamEvoAudioProcessorEditor::block_label_for(int row, int col) const
{
  juce::String num = juce::String(col + 1);
  if (state_.stereo_input)
    num += (row == 0 ? "L" : (row == 1 ? "R" : (row == 2 ? "La" : "Ra")));
  else if (state_.split_mode != core::SplitMode::Off)
    num += (row == 0 ? "A" : "B");
  return "Block " + num;
}

void NamEvoAudioProcessorEditor::open_knob_context_menu(const ui::KnobView& knob, float px, float py)
{
  ctx_knob_target_ = knob;
  state_.ctx_menu_items.clear();
  state_.ctx_menu_row = -1;
  state_.ctx_menu_col = -1;
  state_.ctx_menu_hover_idx = -1;

  const auto mapped = processor_.midi_mapper().binding_label_for_target(knob.param_id);
  state_.ctx_menu_items.push_back({"ctx_knob_type", "Type Value...", false, false, true, ""});
  state_.ctx_menu_items.push_back({"ctx_knob_midi_learn",
                                   mapped.isNotEmpty() ? "Re-learn MIDI..." : "MIDI Learn...",
                                   false, mapped.isNotEmpty(), true, mapped});
  if (mapped.isNotEmpty())
    state_.ctx_menu_items.push_back({"ctx_knob_midi_clear", "Clear MIDI Mapping", true, false, true, ""});
  state_.ctx_menu_items.push_back({"ctx_knob_reset", "Reset to Default", false, false, true, ""});

  constexpr float kW = 228.0f;
  constexpr float kPad = 6.0f;
  constexpr float kRowH = 28.0f;
  const float h = kPad * 2.0f + static_cast<float>(state_.ctx_menu_items.size()) * kRowH;
  const float mx = std::clamp(px, 16.0f, Layout::kWidth - kW - 16.0f);
  const float my = std::clamp(py - h, 16.0f, Layout::kHeight - h - 16.0f);
  state_.ctx_menu_rect = {mx, my, kW, h};
  state_.ctx_menu_scroll = 0;
  state_.ctx_menu_max_visible = 10;
  state_.ctx_menu_open = true;
  repaint();
}

void NamEvoAudioProcessorEditor::open_slot_context_menu(int row, int col, float px, float py)
{
  state_.ctx_menu_items.clear();
  state_.ctx_menu_row = row;
  state_.ctx_menu_col = col;
  state_.ctx_menu_hover_idx = -1;

  auto& ap = processor_.apvts();
  const auto pid = [&](const char* suf) { return NamEvoAudioProcessor::slot_param_id(row, col, suf); };
  const auto& card = state_.slots[static_cast<std::size_t>(row)][static_cast<std::size_t>(col)];

  if (!card.enabled)
  {
    state_.ctx_menu_items.push_back({"ctx_add_nam",  "+ Add NAM Block",  false, false, true, ""});
    state_.ctx_menu_items.push_back({"ctx_add_ir",   "+ Add IR Block",   false, false, true, ""});
    state_.ctx_menu_items.push_back({"ctx_add_gate", "+ Add Gate Block", false, false, true, ""});
  }
  else
  {
    const char* byp_suf = (card.kind == core::BlockKind::Nam) ? "nam_byp"
                         : ((card.kind == core::BlockKind::Ir) ? "ir_byp" : "gate_byp");
    const auto byp_midi = processor_.midi_mapper().binding_label_for_target(pid(byp_suf));
    state_.ctx_menu_items.push_back({"ctx_bypass", card.bypassed ? "Enable Block" : "Bypass Block", false, !card.bypassed, true, ""});
    state_.ctx_menu_items.push_back({"ctx_midi_learn_byp",
                                     byp_midi.isNotEmpty() ? "MIDI Bypass (Re-learn)" : "MIDI Learn Bypass...",
                                     false, byp_midi.isNotEmpty(), true, byp_midi});
    if (byp_midi.isNotEmpty())
      state_.ctx_menu_items.push_back({"ctx_midi_clear_byp", "Clear Bypass MIDI", true, false, true, ""});
    if (card.kind == core::BlockKind::Nam || card.kind == core::BlockKind::Ir)
    {
      const char* mute_suf = (card.kind == core::BlockKind::Ir) ? "ir_mute" : "nam_mute";
      const bool muted = get_param_val(ap, pid(mute_suf)) < 0.5f;
      const auto mute_midi = processor_.midi_mapper().binding_label_for_target(pid(mute_suf));
      state_.ctx_menu_items.push_back({"ctx_mute", muted ? "Unmute Block" : "Mute Block", false, muted, true, ""});
      state_.ctx_menu_items.push_back({"ctx_midi_learn_mute",
                                       mute_midi.isNotEmpty() ? "MIDI Mute (Re-learn)" : "MIDI Learn Mute...",
                                       false, mute_midi.isNotEmpty(), true, mute_midi});
      if (mute_midi.isNotEmpty())
        state_.ctx_menu_items.push_back({"ctx_midi_clear_mute", "Clear Mute MIDI", true, false, true, ""});
      state_.ctx_menu_items.push_back({"ctx_browse_local", card.kind == core::BlockKind::Ir ? "Browse Local IRs..." : "Browse Local NAMs...", false, false, true, ""});
      state_.ctx_menu_items.push_back({"ctx_browse_t3k", "Browse TONE3000...", false, false, true, ""});
      if (card.has_asset)
        state_.ctx_menu_items.push_back({"ctx_clear", card.kind == core::BlockKind::Ir ? "Unload IR" : "Unload Model", false, false, true, ""});
    }
    state_.ctx_menu_items.push_back({"ctx_delete", "Delete Block", true, false, true, ""});
  }

  constexpr float kW = 246.0f;
  constexpr float kPad = 6.0f;
  constexpr float kRowH = 28.0f;
  const float h = kPad * 2.0f + static_cast<float>(state_.ctx_menu_items.size()) * kRowH;
  const float mx = std::clamp(px, 16.0f, Layout::kWidth - kW - 16.0f);
  const float my = std::clamp(py, 16.0f, Layout::kHeight - h - 16.0f);
  state_.ctx_menu_rect = {mx, my, kW, h};
  state_.ctx_menu_scroll = 0;
  state_.ctx_menu_max_visible = 12;
  state_.ctx_menu_open = true;
}

void NamEvoAudioProcessorEditor::handle_context_menu_action(const juce::String& id)
{
  if (id.startsWith("iface_pick_"))
  {
    const int idx = id.substring(11).getIntValue();
    if (idx >= 0 && idx < kNumIfacePresets)
    {
      iface_preset_idx_ = idx;
      set_param_plain(processor_.apvts(), "interface_dbu", kIfacePresets[idx].max_dbu);
      processor_.mark_preset_dirty();
    }
    return;
  }

  if (id == "ctx_knob_type")
  {
    begin_knob_edit(ctx_knob_target_);
    return;
  }
  if (id == "ctx_knob_midi_learn")
  {
    const juce::String owner = (state_.selected_target == InspectorTarget::Slot)
                                   ? (block_label_for(state_.selected_path, state_.selected_slot) + " ")
                                   : (state_.inspector_title + " ");
    start_midi_learn({MidiTargetKind::Param, ctx_knob_target_.param_id, owner + ctx_knob_target_.label, MidiMode::Continuous});
    return;
  }
  if (id == "ctx_knob_midi_clear")
  {
    processor_.midi_mapper().remove_binding_for_target(ctx_knob_target_.param_id);
    return;
  }
  if (id == "ctx_knob_reset")
  {
    set_param_norm(processor_.apvts(), ctx_knob_target_.param_id, ctx_knob_target_.default_norm);
    processor_.mark_preset_dirty();
    return;
  }

  const int p = state_.ctx_menu_row;
  const int s = state_.ctx_menu_col;
  if (p < 0 || s < 0)
    return;
  state_.selected_target = InspectorTarget::Slot;
  state_.selected_path = p;
  state_.selected_slot = s;

  const auto pid = [&](const char* suf) { return NamEvoAudioProcessor::slot_param_id(p, s, suf); };
  const auto& card = state_.slots[static_cast<std::size_t>(p)][static_cast<std::size_t>(s)];
  const char* byp_suf = (card.kind == core::BlockKind::Nam) ? "nam_byp"
                       : ((card.kind == core::BlockKind::Ir) ? "ir_byp" : "gate_byp");
  const char* mute_suf = (card.kind == core::BlockKind::Ir) ? "ir_mute" : "nam_mute";

  if (id == "ctx_add_nam")        handle_pill_click("slot_add_nam");
  else if (id == "ctx_add_ir")    handle_pill_click("slot_add_ir");
  else if (id == "ctx_add_gate")  handle_pill_click("slot_add_gate");
  else if (id == "ctx_bypass")    handle_pill_click("slot_bypass");
  else if (id == "ctx_midi_learn_byp")
    start_midi_learn({MidiTargetKind::Param, pid(byp_suf), block_label_for(p, s) + " Bypass", MidiMode::Toggle});
  else if (id == "ctx_midi_clear_byp")
    processor_.midi_mapper().remove_binding_for_target(pid(byp_suf));
  else if (id == "ctx_midi_learn_mute")
    start_midi_learn({MidiTargetKind::Param, pid(mute_suf), block_label_for(p, s) + " Mute", MidiMode::Toggle});
  else if (id == "ctx_midi_clear_mute")
    processor_.midi_mapper().remove_binding_for_target(pid(mute_suf));
  else if (id == "ctx_mute")
    handle_pill_click(card.kind == core::BlockKind::Ir ? "ir_mute" : "nam_mute");
  else if (id == "ctx_browse_local") handle_pill_click("slot_browse_local");
  else if (id == "ctx_browse_t3k")   handle_pill_click("slot_browse_t3k");
  else if (id == "ctx_clear")
  {
    processor_.clear_slot_asset(p, s);
    processor_.mark_preset_dirty();
  }
  else if (id == "ctx_delete")    handle_pill_click("slot_remove");
}

void NamEvoAudioProcessorEditor::handle_pill_click(const juce::String& id)
{
  processor_.mark_preset_dirty();
  auto& ap = processor_.apvts();
  const int p = state_.selected_path;
  const int s = state_.selected_slot;
  const auto pid = [&](const char* suf) { return NamEvoAudioProcessor::slot_param_id(p, s, suf); };

  if (id == "slot_add_nam")
  {
    set_param_plain(ap, pid("en"), 1.0f);
    set_param_plain(ap, pid("kind"), 0.0f);
  }
  else if (id == "slot_add_ir")
  {
    set_param_plain(ap, pid("en"), 1.0f);
    set_param_plain(ap, pid("kind"), 1.0f);
  }
  else if (id == "slot_add_gate")
  {
    set_param_plain(ap, pid("en"), 1.0f);
    set_param_plain(ap, pid("kind"), 2.0f);
    set_param_plain(ap, pid("gate_byp"), 1.0f);
  }
  else if (id == "slot_remove")
  {
    set_param_plain(ap, pid("en"), 0.0f);
    processor_.clear_slot_asset(p, s);
  }
  else if (id == "slot_bypass")
  {
    const int k = static_cast<int>(std::lround(get_param_val(ap, pid("kind"))));
    toggle_bool_param(ap, pid(k == 1 ? "ir_byp" : (k == 2 ? "gate_byp" : "nam_byp")));
  }
  else if (id == "slot_browse" || id == "slot_browse_local")
  {
    const int k = static_cast<int>(std::lround(get_param_val(ap, pid("kind"))));
    state_.library_tab = (k == 1) ? AssetKind::Ir : AssetKind::Nam;
    state_.library_search_focused = false;
    state_.open_overlay = OverlayKind::Library;
    grabKeyboardFocus();
  }
  else if (id == "slot_browse_t3k")
  {
    open_t3k_browser();
  }
  else if (id == "slot_prev") { step_slot_asset(p, s, -1); }
  else if (id == "slot_next") { step_slot_asset(p, s, +1); }
  else if (id == "nam_tight") { toggle_bool_param(ap, pid("nam_tight_on")); }
  else if (id == "nam_mute") { toggle_bool_param(ap, pid("nam_mute")); }
  else if (id == "ir_mute") { toggle_bool_param(ap, pid("ir_mute")); }
  else if (id == "nam_eq_pos") { toggle_bool_param(ap, pid("nam_eq_pos")); }
  else if (id == "nam_eq_pre") { set_param_plain(ap, pid("nam_eq_pos"), 0.0f); }
  else if (id == "nam_eq_post") { set_param_plain(ap, pid("nam_eq_pos"), 1.0f); }
  else if (id == "nam_os_1") { set_param_plain(ap, pid("nam_os"), 0.0f); }
  else if (id == "nam_os_2") { set_param_plain(ap, pid("nam_os"), 1.0f); }
  else if (id == "nam_os_4") { set_param_plain(ap, pid("nam_os"), 2.0f); }
  else if (id == "nam_qual")
  {
    const int next = (static_cast<int>(std::lround(get_param_val(ap, pid("nam_qual")))) + 1) % 3;
    set_param_plain(ap, pid("nam_qual"), static_cast<float>(next));
  }
  else if (id == "ir_pol") { toggle_bool_param(ap, pid("ir_pol")); }
  else if (id == "slot_gate_simple") { set_param_plain(ap, pid("gate_mb"), 0.0f); }
  else if (id == "slot_gate_mb") { set_param_plain(ap, pid("gate_mb"), 1.0f); }
  else if (id == "slot_gate_p0")
  {
    set_param_plain(ap, pid("gate_preset"), 0.0f);
    set_param_plain(ap, pid("gate_hyst"), 3.0f);
    set_param_plain(ap, pid("gate_range"), -120.0f);
    set_param_plain(ap, pid("gate_hold"), 15.0f);
    set_param_plain(ap, pid("gate_rel"), 35.0f);
  }
  else if (id == "slot_gate_p1")
  {
    set_param_plain(ap, pid("gate_preset"), 1.0f);
    set_param_plain(ap, pid("gate_hyst"), 8.0f);
    set_param_plain(ap, pid("gate_range"), -120.0f);
    set_param_plain(ap, pid("gate_hold"), 60.0f);
    set_param_plain(ap, pid("gate_rel"), 140.0f);
  }
  else if (id == "slot_gate_raw") { toggle_bool_param(ap, pid("gate_raw_key")); }
  else if (id == "slot_gate_learn") { processor_.engine().graph().slot(p, s).gate.start_learn(); }
  else if (id == "input_mono")
  {
    set_param_plain(ap, "stereo_input", 0.0f);
    if (state_.split_mode == core::SplitMode::StereoLR)
      set_param_plain(ap, "split_mode", 0.0f);
  }
  else if (id == "input_stereo")
  {
    set_param_plain(ap, "stereo_input", 1.0f);
  }
  else if (id == "iface_prev" || id == "iface_next")
  {
    iface_preset_idx_ = (iface_preset_idx_ + (id == "iface_prev" ? (kNumIfacePresets - 1) : 1)) % kNumIfacePresets;
    set_param_plain(ap, "interface_dbu", kIfacePresets[iface_preset_idx_].max_dbu);
  }
  else if (id == "iface_menu")
  {
    state_.ctx_menu_items.clear();
    state_.ctx_menu_row = -1;
    state_.ctx_menu_col = -1;
    state_.ctx_menu_hover_idx = -1;
    const float cur_dbu = get_param_val(ap, "interface_dbu");
    for (int i = 0; i < kNumIfacePresets; ++i)
    {
      char b[24];
      std::snprintf(b, sizeof(b), "+%.1f dBu", static_cast<double>(kIfacePresets[i].max_dbu));
      const bool sel = (i == iface_preset_idx_) && (std::abs(cur_dbu - kIfacePresets[i].max_dbu) < 0.06f);
      state_.ctx_menu_items.push_back({"iface_pick_" + juce::String(i), kIfacePresets[i].name, false, sel, true, b});
    }
    constexpr int kMaxVis = 10;
    constexpr float kPad = 6.0f;
    constexpr float kRowH = 28.0f;
    const float w = 310.0f;
    const float h = kPad * 2.0f + static_cast<float>(kMaxVis) * kRowH;
    const auto hdr = Layout::inspectorHeaderRect();
    const float mx = hdr.x + 16.0f;
    const float my = std::max(16.0f, (hdr.y + 52.0f) - h - 6.0f); // Opens cleanly upward above the pill!
    state_.ctx_menu_rect = {mx, my, w, h};
    state_.ctx_menu_max_visible = kMaxVis;
    state_.ctx_menu_scroll = std::clamp(iface_preset_idx_ - 3, 0, std::max(0, kNumIfacePresets - kMaxVis));
    state_.ctx_menu_open = true;
  }
  else if (id == "split_0" || id == "split_1" || id == "split_3")
  {
    if (state_.stereo_input && (selected_stereo_lane_ == 0 || selected_stereo_lane_ == 1))
    {
      const juce::String spfx = "st_split" + juce::String(selected_stereo_lane_) + "_";
      if (id == "split_0")
        set_param_plain(ap, spfx + "en", 0.0f);
      else
      {
        set_param_plain(ap, spfx + "en", 1.0f);
        set_param_plain(ap, spfx + "mode", id == "split_3" ? 1.0f : 0.0f);
      }
      return;
    }

    const int si = std::clamp(selected_split_idx_, 0, core::SignalGraph::kMaxSplits - 1);
    if (si == 0)
    {
      set_param_plain(ap, "split_mode", id == "split_0" ? 0.0f : (id == "split_3" ? 3.0f : 1.0f));
    }
    else
    {
      const juce::String spfx = "split" + juce::String(si) + "_";
      if (id == "split_0")
        set_param_plain(ap, spfx + "en", 0.0f);
      else
      {
        set_param_plain(ap, spfx + "en", 1.0f);
        set_param_plain(ap, spfx + "mode", id == "split_3" ? 1.0f : 0.0f);
      }
    }
  }
  else if (id == "merge_invert_b") { toggle_bool_param(ap, "merge_invert_b"); }
  else if (id == "phase_auto_align") { processor_.trigger_auto_phase_align(true); }
  else if (id == "input_mute") { toggle_bool_param(ap, "input_mute"); }
  else if (id == "output_mute") { toggle_bool_param(ap, "output_mute"); }
  else if (id == "input_calib_on") { toggle_bool_param(ap, "input_calib_on"); }
  else if (id == "in_trim_link")
  {
    const bool will_link = !(get_param_val(ap, "in_trim_link") > 0.5f);
    set_param_plain(ap, "in_trim_link", will_link ? 1.0f : 0.0f);
    if (will_link)
      set_param_plain(ap, "in_trim_r_db", get_param_val(ap, "in_trim_db"));
  }
  else if (id == "output_norm_on") { toggle_bool_param(ap, "output_norm_on"); }
  else if (id == "safety_limiter") { toggle_bool_param(ap, "safety_limiter"); }
  else if (id == "lufs_reset")
  {
    processor_.engine().lufs_meter().reset_integrated();
    processor_.engine().output_meter().reset();
  }
  else if (id == "meter_lufs") { set_param_plain(ap, "meter_mode", 0.0f); }
  else if (id == "meter_db")   { set_param_plain(ap, "meter_mode", 1.0f); }
  else if (id == "st_match_lr") { processor_.engine().arm_match_lr(); }
  else if (id == "st_copy_lr")  { processor_.copy_stereo_l_to_r(); }
  else if (id == "st_mute_l")   { toggle_bool_param(ap, "st_out_mute_l"); }
  else if (id == "st_solo_l")   { toggle_bool_param(ap, "st_out_solo_l"); }
  else if (id == "st_mute_r")   { toggle_bool_param(ap, "st_out_mute_r"); }
  else if (id == "st_solo_r")   { toggle_bool_param(ap, "st_out_solo_r"); }
  else if (id == "st_inv_r")    { toggle_bool_param(ap, "st_out_inv_r"); }
}

void NamEvoAudioProcessorEditor::step_slot_asset(int path, int slot, int delta)
{
  const int k = static_cast<int>(std::lround(get_param_val(processor_.apvts(), NamEvoAudioProcessor::slot_param_id(path, slot, "kind"))));
  if (k == 2) return;
  const bool is_ir = (k == 1);
  const auto ak = is_ir ? AssetKind::Ir : AssetKind::Nam;
  const auto cur = processor_.slot_asset_path(path, slot);

  // If the currently loaded capture is from TONE3000, step through captures in that T3K pack (never jump to local!).
  if (cur.isNotEmpty())
  {
    const juce::File f(cur);
    if (f.isAChildOf(T3kClient::cache_root_dir()))
    {
      const auto dir_name = f.getParentDirectory().getFileName();
      if (dir_name.startsWithIgnoreCase("tone_"))
      {
        const int tone_id = dir_name.substring(5).getIntValue();
        const auto pack = processor_.t3k().cached_pack_models(tone_id);
        if (pack.size() > 1)
        {
          int cur_idx = 0;
          for (std::size_t i = 0; i < pack.size(); ++i)
          {
            const auto expected = T3kClient::cached_model_file(tone_id, pack[i].name, pack[i].file_ext).getFullPathName();
            if (expected.equalsIgnoreCase(cur))
            {
              cur_idx = static_cast<int>(i);
              break;
            }
          }
          const int n = static_cast<int>(pack.size());
          const int next_idx = (cur_idx + delta + n) % n;
          state_.selected_path = path;
          state_.selected_slot = slot;
          state_.t3k_ir_only = is_ir;
          load_t3k_model(pack[static_cast<std::size_t>(next_idx)]);
        }
      }
      return;
    }
  }

  auto next = processor_.library().step_neighbor(ak, cur, delta);

  // Fallback: if the loaded file is a one-off file outside synced library folders, step among siblings in its folder!
  if (next.isEmpty() && cur.isNotEmpty())
  {
    const juce::File f(cur);
    const auto dir = f.getParentDirectory();
    if (dir.isDirectory())
    {
      auto sibs = dir.findChildFiles(juce::File::findFiles, false, is_ir ? "*.wav" : "*.nam");
      sibs.sort();
      if (!sibs.isEmpty())
      {
        int cur_idx = 0;
        for (int i = 0; i < sibs.size(); ++i)
          if (sibs[i].getFullPathName() == cur) { cur_idx = i; break; }
        const int n_idx = (cur_idx + delta + sibs.size()) % sibs.size();
        next = sibs[n_idx].getFullPathName();
      }
    }
  }
  if (next.isEmpty())
    return;
  if (is_ir)
    processor_.load_ir_async(path, slot, next);
  else
    processor_.load_nam_async(path, slot, next);
}

void NamEvoAudioProcessorEditor::open_folder_picker()
{
  const auto tab = state_.library_tab;
  folder_chooser_ = std::make_unique<juce::FileChooser>(
      tab == AssetKind::Nam ? "Select NAM Models Folder" : "Select IR Cabinets Folder");
  folder_chooser_->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                               [this, tab](const juce::FileChooser& fc)
                               {
                                 const auto dir = fc.getResult();
                                 if (dir.isDirectory())
                                 {
                                   processor_.library().add_root(tab, dir);
                                   processor_.library().rescan(tab);
                                   processor_.library().save_config();
                                   refresh_state();
                                   repaint();
                                 }
                               });
}

void NamEvoAudioProcessorEditor::open_single_file_picker()
{
  const auto tab = state_.library_tab;
  const int p = state_.selected_path;
  const int s = state_.selected_slot;
  folder_chooser_ = std::make_unique<juce::FileChooser>(
      tab == AssetKind::Nam ? "Open NAM Profile (.nam)" : "Open IR File (.wav)",
      juce::File{},
      tab == AssetKind::Nam ? "*.nam" : "*.wav");
  folder_chooser_->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                               [this, tab, p, s](const juce::FileChooser& fc)
                               {
                                 const auto f = fc.getResult();
                                 if (f.existsAsFile())
                                 {
                                   set_param_plain(processor_.apvts(), NamEvoAudioProcessor::slot_param_id(p, s, "en"), 1.0f);
                                   set_param_plain(processor_.apvts(), NamEvoAudioProcessor::slot_param_id(p, s, "kind"),
                                                   tab == AssetKind::Ir ? 1.0f : 0.0f);
                                   if (tab == AssetKind::Nam)
                                     processor_.load_nam_async(p, s, f.getFullPathName());
                                   else
                                     processor_.load_ir_async(p, s, f.getFullPathName());
                                   state_.selected_target = InspectorTarget::Slot;
                                   state_.open_overlay = OverlayKind::None;
                                   refresh_state();
                                   repaint();
                                 }
                               });
}

bool NamEvoAudioProcessorEditor::isInterestedInFileDrag(const juce::StringArray& files)
{
  for (const auto& f : files)
  {
    const auto lower = f.toLowerCase();
    if (lower.endsWith(".nam") || lower.endsWith(".wav"))
      return true;
  }
  return false;
}

void NamEvoAudioProcessorEditor::fileDragMove(const juce::StringArray&, int x, int y)
{
  const auto pt = to_design({static_cast<float>(x), static_cast<float>(y)});
  state_.file_drag_hover = true;
  state_.drop_target_path = -1;
  state_.drop_target_slot = -1;

  const bool parallel = (state_.split_mode != core::SplitMode::Off);
  for (int row = 0; row < 2; ++row)
  {
    for (int col_i = 0; col_i < Layout::kGridCols; ++col_i)
    {
      const bool in_span = parallel && (col_i >= state_.split_col && col_i < state_.merge_col);
      if (row == 1 && !in_span)
        continue;
      if (Layout::gridCellRect(row, col_i).contains(pt.x, pt.y))
      {
        state_.drop_target_path = row;
        state_.drop_target_slot = col_i;
        break;
      }
    }
  }
  repaint();
}

void NamEvoAudioProcessorEditor::fileDragExit(const juce::StringArray&)
{
  state_.file_drag_hover = false;
  state_.drop_target_path = -1;
  state_.drop_target_slot = -1;
  repaint();
}

void NamEvoAudioProcessorEditor::filesDropped(const juce::StringArray& files, int x, int y)
{
  fileDragMove(files, x, y);
  const int target_p = (state_.drop_target_path >= 0) ? state_.drop_target_path : state_.selected_path;
  const int target_s = (state_.drop_target_slot >= 0) ? state_.drop_target_slot : state_.selected_slot;

  for (const auto& f : files)
  {
    const auto lower = f.toLowerCase();
    if (lower.endsWith(".nam"))
    {
      set_param_plain(processor_.apvts(), NamEvoAudioProcessor::slot_param_id(target_p, target_s, "en"), 1.0f);
      set_param_plain(processor_.apvts(), NamEvoAudioProcessor::slot_param_id(target_p, target_s, "kind"), 0.0f);
      processor_.load_nam_async(target_p, target_s, f);
      state_.selected_target = InspectorTarget::Slot;
      state_.selected_path = target_p;
      state_.selected_slot = target_s;
      break;
    }
    if (lower.endsWith(".wav"))
    {
      set_param_plain(processor_.apvts(), NamEvoAudioProcessor::slot_param_id(target_p, target_s, "en"), 1.0f);
      set_param_plain(processor_.apvts(), NamEvoAudioProcessor::slot_param_id(target_p, target_s, "kind"), 1.0f);
      processor_.load_ir_async(target_p, target_s, f);
      state_.selected_target = InspectorTarget::Slot;
      state_.selected_path = target_p;
      state_.selected_slot = target_s;
      break;
    }
  }

  state_.file_drag_hover = false;
  state_.drop_target_path = -1;
  state_.drop_target_slot = -1;
  refresh_state();
  repaint();
}

void NamEvoAudioProcessorEditor::show_preset_toast(const juce::String& msg)
{
  state_.preset_toast = msg;
  state_.preset_toast_ticks = 150; // ~2.5 s at 60 Hz
}

void NamEvoAudioProcessorEditor::rebuild_preset_browser()
{
  PresetManager::ensure_default_folders();
  const auto root = PresetManager::default_presets_dir();
  const auto dirs = PresetManager::list_folders(root);

  state_.preset_folders.clear();
  for (const auto& d : dirs)
    state_.preset_folders.push_back(d.getFileName());
  if (state_.preset_folders.empty())
    state_.preset_folders.push_back("User");
  state_.preset_save_folder_idx = std::clamp(state_.preset_save_folder_idx, 0,
                                             std::max(0, static_cast<int>(state_.preset_folders.size()) - 1));

  state_.preset_rows.clear();
  const auto q = state_.preset_search.trim().toLowerCase();

  if (state_.preset_tab == 1)
  {
    for (int i = 0; i < 4; ++i)
    {
      const juce::String nm = template_name(i);
      if (q.isNotEmpty() && !nm.toLowerCase().contains(q))
        continue;
      PresetRowView row;
      row.is_template = true;
      row.template_index = i;
      row.name = nm;
      row.is_active = (!processor_.active_preset_is_user() && processor_.active_preset_name() == nm);
      row.meta = "Template";
      state_.preset_rows.push_back(std::move(row));
    }
    return;
  }

  const auto active_path = processor_.active_preset_file().getFullPathName();

  // Global search across all preset folders.
  if (q.isNotEmpty())
  {
    for (const auto& f : PresetManager::list_all_presets(root))
    {
      const auto nm = f.getFileNameWithoutExtension();
      const auto folder = (f.getParentDirectory() == root) ? juce::String("Presets") : f.getParentDirectory().getFileName();
      if (!nm.toLowerCase().contains(q) && !folder.toLowerCase().contains(q))
        continue;
      PresetRowView row;
      row.name = nm;
      row.folder_name = folder;
      row.full_path = f.getFullPathName();
      row.is_active = (processor_.active_preset_is_user() && row.full_path == active_path);
      row.meta = folder;
      state_.preset_rows.push_back(std::move(row));
    }
    return;
  }

  // Root folder view.
  if (state_.preset_current_folder.isEmpty())
  {
    for (const auto& d : dirs)
    {
      const auto files = PresetManager::list_presets_in(d);
      PresetRowView row;
      row.is_folder = true;
      row.name = d.getFileName();
      row.full_path = d.getFullPathName();
      row.meta = juce::String(files.size());
      if (processor_.active_preset_is_user() && processor_.active_preset_file().getParentDirectory() == d)
        row.has_active_child = true;
      state_.preset_rows.push_back(std::move(row));
    }
    // Also list any loose .namevo files directly in Presets/ root.
    for (const auto& f : PresetManager::list_presets_in(root))
    {
      PresetRowView row;
      row.name = f.getFileNameWithoutExtension();
      row.full_path = f.getFullPathName();
      row.is_active = (processor_.active_preset_is_user() && row.full_path == active_path);
      state_.preset_rows.push_back(std::move(row));
    }
    return;
  }

  // Subfolder preset list.
  const auto cur_dir = root.getChildFile(state_.preset_current_folder);
  for (const auto& f : PresetManager::list_presets_in(cur_dir))
  {
    PresetRowView row;
    row.name = f.getFileNameWithoutExtension();
    row.folder_name = state_.preset_current_folder;
    row.full_path = f.getFullPathName();
    row.is_active = (processor_.active_preset_is_user() && row.full_path == active_path);
    state_.preset_rows.push_back(std::move(row));
  }
}

void NamEvoAudioProcessorEditor::open_preset_save_as()
{
  rebuild_preset_browser();
  state_.preset_inline_mode = PresetInlineMode::SaveAs;
  state_.preset_input_text = processor_.active_preset_name() +
                             (processor_.active_preset_is_user() ? " v2" : " Custom");
  if (state_.preset_current_folder.isNotEmpty())
  {
    for (int i = 0; i < static_cast<int>(state_.preset_folders.size()); ++i)
    {
      if (state_.preset_folders[static_cast<std::size_t>(i)] == state_.preset_current_folder)
      {
        state_.preset_save_folder_idx = i;
        break;
      }
    }
  }
  grabKeyboardFocus();
  repaint();
}

void NamEvoAudioProcessorEditor::confirm_preset_inline()
{
  const auto root = PresetManager::default_presets_dir();
  if (state_.preset_inline_mode == PresetInlineMode::NewFolder)
  {
    const auto nm = state_.preset_input_text.trim();
    if (nm.isNotEmpty())
    {
      const auto created = PresetManager::create_folder(root, nm);
      state_.preset_tab = 0;
      state_.preset_current_folder = created.getFileName();
      state_.preset_scroll = 0;
      show_preset_toast("Created folder \"" + created.getFileName() + "/\"");
    }
    state_.preset_inline_mode = PresetInlineMode::None;
    rebuild_preset_browser();
    repaint();
    return;
  }

  if (state_.preset_inline_mode == PresetInlineMode::SaveAs)
  {
    const auto nm = state_.preset_input_text.trim();
    if (nm.isEmpty())
      return;
    const juce::String folder = (!state_.preset_folders.empty() &&
                                 state_.preset_save_folder_idx >= 0 &&
                                 state_.preset_save_folder_idx < static_cast<int>(state_.preset_folders.size()))
                                    ? state_.preset_folders[static_cast<std::size_t>(state_.preset_save_folder_idx)]
                                    : juce::String("User");
    const auto dir = root.getChildFile(folder);
    dir.createDirectory();
    const auto dst = dir.getChildFile(PresetManager::sanitize_filename(nm) + PresetManager::kExtension);
    if (processor_.save_user_preset(dst, nm))
    {
      state_.preset_tab = 0;
      state_.preset_current_folder = folder;
      state_.preset_inline_mode = PresetInlineMode::None;
      show_preset_toast("Saved \"" + nm + "\" to " + folder + "/");
      refresh_state();
      rebuild_preset_browser();
      repaint();
    }
  }
}

void NamEvoAudioProcessorEditor::step_preset(int delta)
{
  if (processor_.active_preset_is_user() && processor_.active_preset_file().existsAsFile())
  {
    const auto dir = processor_.active_preset_file().getParentDirectory();
    const auto files = PresetManager::list_presets_in(dir);
    if (!files.isEmpty())
    {
      int idx = 0;
      for (int i = 0; i < files.size(); ++i)
      {
        if (files[i] == processor_.active_preset_file())
        {
          idx = i;
          break;
        }
      }
      const int next = (idx + delta + files.size()) % files.size();
      processor_.load_user_preset(files[next]);
      refresh_state();
      if (state_.open_overlay == OverlayKind::Templates)
        rebuild_preset_browser();
      repaint();
      return;
    }
  }
  template_idx_ = (template_idx_ + delta + 4) % 4;
  processor_.apply_template(static_cast<RigTemplate>(template_idx_));
  refresh_state();
  if (state_.open_overlay == OverlayKind::Templates)
    rebuild_preset_browser();
  repaint();
}

void NamEvoAudioProcessorEditor::open_preset_import_picker()
{
  folder_chooser_ = std::make_unique<juce::FileChooser>(
      "Import NAM Evo Preset (.namevo)",
      PresetManager::default_presets_dir(),
      "*.namevo");
  folder_chooser_->launchAsync(
      juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
      [this](const juce::FileChooser& fc)
      {
        const auto file = fc.getResult();
        if (file.existsAsFile())
        {
          if (processor_.load_user_preset(file))
          {
            show_preset_toast("Imported \"" + processor_.active_preset_name() + "\"");
            refresh_state();
            rebuild_preset_browser();
            repaint();
          }
        }
      });
}

void NamEvoAudioProcessorEditor::open_t3k_browser()
{
  state_.open_overlay = OverlayKind::Tone3000;
  state_.t3k_selected_tone_id = -1;
  state_.t3k_models.clear();
  state_.t3k_show_auth_panel = false;
  state_.t3k_key_editing = false;

  // Match the currently selected block type (NAM A2 vs IR).
  if (state_.selected_target == InspectorTarget::Slot)
  {
    const auto& card = state_.slots[static_cast<std::size_t>(state_.selected_path)][static_cast<std::size_t>(state_.selected_slot)];
    if (card.enabled && card.kind == core::BlockKind::Ir)
      state_.t3k_ir_only = true;
    else if (card.enabled && card.kind == core::BlockKind::Nam)
      state_.t3k_ir_only = false;
  }

  grabKeyboardFocus();
  refresh_state();
  if (state_.t3k_tones.empty() || state_.t3k_ir_only != t3k_last_ir_only_)
    trigger_t3k_search(1);
  else
    repaint();
}

void NamEvoAudioProcessorEditor::trigger_t3k_search(int page)
{
  const uint64_t gen = ++t3k_search_gen_;
  t3k_last_ir_only_ = state_.t3k_ir_only;
  state_.t3k_similar_mode = false;
  t3k_similar_all_.clear();
  state_.t3k_page = std::max(1, page);
  state_.t3k_loading = true;
  state_.t3k_tones.clear();
  state_.t3k_status = {};
  repaint();

  T3kQuery q;
  q.search = state_.t3k_search;
  q.sort = state_.t3k_sort;
  q.gear = state_.t3k_gear;
  q.ir_only = state_.t3k_ir_only;
  q.page = state_.t3k_page;
  q.page_size = 6;

  juce::Component::SafePointer<NamEvoAudioProcessorEditor> safe_this(this);
  processor_.t3k().search_tones_async(q, [safe_this, gen](T3kSearchResult res)
  {
    juce::MessageManager::callAsync([safe_this, gen, res = std::move(res)]() mutable
    {
      auto* ed = safe_this.getComponent();
      if (!ed || gen != ed->t3k_search_gen_) return;
      ed->state_.t3k_loading = false;
      if (!res.ok)
      {
        ed->state_.t3k_status = res.error;
        ed->repaint();
        return;
      }
      ed->state_.t3k_page = res.page;
      ed->state_.t3k_total_pages = res.total_pages;
      ed->state_.t3k_tones = std::move(res.tones);
      ed->state_.t3k_status = {};

      // Pull any cached thumbnails and asynchronously fetch missing ones.
      for (const auto& card : ed->state_.t3k_tones)
      {
        const auto cached = ed->processor_.t3k().get_cached_thumbnail(card.id);
        if (cached.isValid())
        {
          ed->state_.t3k_thumbs[card.id] = cached;
        }
        else if (card.thumbnail_url.isNotEmpty())
        {
          const int tid = card.id;
          ed->processor_.t3k().request_thumbnail_async(tid, card.thumbnail_url, [safe_this, tid]
          {
            juce::MessageManager::callAsync([safe_this, tid]
            {
              if (auto* e2 = safe_this.getComponent())
              {
                const auto img = e2->processor_.t3k().get_cached_thumbnail(tid);
                if (img.isValid())
                {
                  e2->state_.t3k_thumbs[tid] = img;
                  e2->repaint();
                }
              }
            });
          });
        }
      }
      ed->repaint();
    });
  });
}

void NamEvoAudioProcessorEditor::open_t3k_tone(const T3kToneCard& card)
{
  processor_.t3k().save_pack_meta(card.id, card.title, card.creator, card.gear_label);
  state_.t3k_selected_card = card;
  state_.t3k_loading = true;
  state_.t3k_status = "Fetching captures for \"" + card.title + "\"...";
  repaint();

  const int tid = card.id;
  const juce::String title = card.title;
  juce::Component::SafePointer<NamEvoAudioProcessorEditor> safe_this(this);
  processor_.t3k().fetch_models_async(tid, state_.t3k_ir_only, [safe_this, tid, title](T3kModelsResult res)
  {
    juce::MessageManager::callAsync([safe_this, tid, title, res = std::move(res)]() mutable
    {
      auto* ed = safe_this.getComponent();
      if (!ed) return;
      ed->state_.t3k_loading = false;
      if (!res.ok || res.models.empty())
      {
        ed->state_.t3k_status = res.error.isNotEmpty() ? res.error : "No compatible A2 captures found in this tone.";
        ed->repaint();
        return;
      }
      if (res.models.size() == 1)
      {
        ed->load_t3k_model(res.models[0]);
        return;
      }
      ed->state_.t3k_selected_tone_id = tid;
      ed->state_.t3k_selected_tone_title = title;
      ed->state_.t3k_models = std::move(res.models);
      ed->state_.t3k_models_scroll = 0;
      ed->state_.t3k_status = {};
      ed->repaint();
    });
  });
}

void NamEvoAudioProcessorEditor::open_t3k_tone_info(const T3kToneCard& card)
{
  processor_.t3k().save_pack_meta(card.id, card.title, card.creator, card.gear_label);
  state_.t3k_selected_tone_id = card.id;
  state_.t3k_selected_tone_title = card.title;
  state_.t3k_selected_card = card;
  state_.t3k_models.clear();
  state_.t3k_models_scroll = 0;
  state_.t3k_loading = true;
  state_.t3k_status = "Loading pack details...";
  repaint();

  const int tid = card.id;
  juce::Component::SafePointer<NamEvoAudioProcessorEditor> safe_this(this);
  processor_.t3k().fetch_models_async(tid, state_.t3k_ir_only, [safe_this, tid](T3kModelsResult res)
  {
    juce::MessageManager::callAsync([safe_this, tid, res = std::move(res)]() mutable
    {
      auto* ed = safe_this.getComponent();
      if (!ed || ed->state_.t3k_selected_tone_id != tid) return;
      ed->state_.t3k_loading = false;
      if (res.ok)
      {
        ed->state_.t3k_models = std::move(res.models);
        ed->state_.t3k_status = {};
      }
      else
      {
        ed->state_.t3k_status = res.error;
      }
      ed->repaint();
    });
  });

  if (card.description.isEmpty())
  {
    processor_.t3k().fetch_tone_detail_async(tid, [safe_this, tid](bool ok, const juce::String& desc, const juce::String& url)
    {
      juce::MessageManager::callAsync([safe_this, tid, ok, desc, url]
      {
        auto* ed = safe_this.getComponent();
        if (!ed || !ok || ed->state_.t3k_selected_tone_id != tid) return;
        if (desc.isNotEmpty()) ed->state_.t3k_selected_card.description = desc;
        if (url.isNotEmpty()) ed->state_.t3k_selected_card.url = url;
        ed->repaint();
      });
    });
  }
}

void NamEvoAudioProcessorEditor::toggle_t3k_favorite(int tone_id, bool want_fav)
{
  // Optimistically update local UI state.
  for (auto& t : state_.t3k_tones)
    if (t.id == tone_id) t.favorited = want_fav;
  if (state_.t3k_selected_card.id == tone_id)
    state_.t3k_selected_card.favorited = want_fav;
  repaint();

  juce::Component::SafePointer<NamEvoAudioProcessorEditor> safe_this(this);
  processor_.t3k().toggle_favorite_async(tone_id, want_fav, [safe_this, tone_id](bool ok, bool actual_fav, const juce::String& err)
  {
    juce::MessageManager::callAsync([safe_this, tone_id, ok, actual_fav, err]
    {
      auto* ed = safe_this.getComponent();
      if (!ed) return;
      for (auto& t : ed->state_.t3k_tones)
        if (t.id == tone_id) t.favorited = actual_fav;
      if (ed->state_.t3k_selected_card.id == tone_id)
        ed->state_.t3k_selected_card.favorited = actual_fav;
      if (!ok && err.isNotEmpty())
        ed->state_.t3k_status = err;
      else if (ok)
        ed->state_.t3k_status = actual_fav ? "Added to Favorites" : "Removed from Favorites";
      ed->repaint();
    });
  });
}

void NamEvoAudioProcessorEditor::load_t3k_model(const T3kModelItem& model)
{
  state_.t3k_loading = true;
  state_.t3k_status = model.cached_locally ? ("Loading \"" + model.name + "\"...") : ("Downloading \"" + model.name + "\"...");
  repaint();

  const bool is_ir = state_.t3k_ir_only || model.file_ext.equalsIgnoreCase(".wav");
  const juce::String mname = model.name;
  juce::Component::SafePointer<NamEvoAudioProcessorEditor> safe_this(this);
  processor_.t3k().download_model_async(model, [safe_this, is_ir, mname](bool ok, const juce::File& local_file, const juce::String& err)
  {
    juce::MessageManager::callAsync([safe_this, is_ir, mname, ok, local_file, err]
    {
      auto* ed = safe_this.getComponent();
      if (!ed) return;
      ed->state_.t3k_loading = false;
      if (!ok || !local_file.existsAsFile())
      {
        ed->state_.t3k_status = err.isNotEmpty() ? err : "Download failed (sign in to TONE3000 if required).";
        ed->repaint();
        return;
      }

      const int p = ed->state_.selected_path;
      const int s = ed->state_.selected_slot;
      const int slot_kind = static_cast<int>(std::lround(get_param_val(ed->processor_.apvts(), NamEvoAudioProcessor::slot_param_id(p, s, "kind"))));
      const bool file_is_wav = local_file.hasFileExtension(".wav");
      const bool file_is_nam = local_file.hasFileExtension(".nam");
      if ((slot_kind == 1 && !file_is_wav) || (slot_kind == 0 && !file_is_nam))
      {
        ed->state_.t3k_status = (slot_kind == 1) ? "Incompatible file: IR blocks only accept .wav IRs."
                                                 : "Incompatible file: NAM blocks only accept .nam models.";
        ed->repaint();
        return;
      }

      set_param_plain(ed->processor_.apvts(), NamEvoAudioProcessor::slot_param_id(p, s, "en"), 1.0f);
      if (is_ir)
        ed->processor_.load_ir_async(p, s, local_file.getFullPathName());
      else
        ed->processor_.load_nam_async(p, s, local_file.getFullPathName());

      ed->processor_.mark_preset_dirty();
      ed->state_.selected_target = InspectorTarget::Slot;
      ed->state_.t3k_status = "Loaded \"" + mname + "\"";
      for (auto& m : ed->state_.t3k_models)
        if (m.name == mname) m.cached_locally = true;
      ed->refresh_state();
      ed->repaint();
    });
  });
}

void NamEvoAudioProcessorEditor::open_t3k_audio_file_picker()
{
  if (!processor_.t3k().is_signed_in())
  {
    state_.t3k_status = "Sign in to TONE3000 to use Match WAV.";
    repaint();
    return;
  }
  folder_chooser_ = std::make_unique<juce::FileChooser>(
      "Choose a 2-60s Guitar/Bass WAV Recording for Tone2Vec Match",
      juce::File::getSpecialLocation(juce::File::userDocumentsDirectory),
      "*.wav");
  auto chooser_flags = juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles;
  juce::Component::SafePointer<NamEvoAudioProcessorEditor> safe_this(this);
  folder_chooser_->launchAsync(chooser_flags, [safe_this](const juce::FileChooser& fc)
  {
    auto* ed = safe_this.getComponent();
    if (!ed) return;
    const auto file = fc.getResult();
    if (!file.existsAsFile())
      return;
    auto wav = core::load_wav_file(file.getFullPathName().toStdString());
    if (!wav.ok() || wav.left.empty())
    {
      ed->state_.t3k_status = "Could not read WAV file.";
      ed->repaint();
      return;
    }
    std::vector<float> mono = std::move(wav.left);
    if (!wav.right.empty() && wav.right.size() == mono.size())
    {
      for (std::size_t i = 0; i < mono.size(); ++i)
        mono[i] = 0.5f * (mono[i] + wav.right[i]);
    }
    ed->run_t3k_audio_match(std::move(mono), wav.sample_rate, file.getFileName());
  });
}

void NamEvoAudioProcessorEditor::toggle_t3k_clip_recording()
{
  if (!processor_.t3k().is_signed_in())
  {
    state_.t3k_status = "Sign in to TONE3000 to use Rec Clip.";
    repaint();
    return;
  }
  if (!processor_.engine().is_clip_recording())
  {
    processor_.engine().start_clip_capture();
    t3k_was_recording_ = true;
    state_.t3k_recording = true;
    state_.t3k_record_sec = 0.0f;
    state_.t3k_status = "Recording input... play 2-10s then click Stop.";
    repaint();
    return;
  }

  t3k_was_recording_ = false;
  double sr = 48000.0;
  auto samples = processor_.engine().stop_clip_capture(sr);
  state_.t3k_recording = false;
  if (samples.size() < static_cast<std::size_t>(sr * 2.0))
  {
    state_.t3k_status = "Clip too short - record at least 2 seconds of audio.";
    repaint();
    return;
  }
  run_t3k_audio_match(std::move(samples), sr, "Live Clip");
}

void NamEvoAudioProcessorEditor::apply_t3k_similar_page(int page)
{
  constexpr int kPerPage = 6;
  const int total = static_cast<int>(t3k_similar_all_.size());
  state_.t3k_total_pages = std::max(1, (total + kPerPage - 1) / kPerPage);
  state_.t3k_page = std::clamp(page, 1, state_.t3k_total_pages);
  state_.t3k_tones.clear();
  const int start = (state_.t3k_page - 1) * kPerPage;
  const int end = std::min(total, start + kPerPage);
  for (int i = start; i < end; ++i)
    state_.t3k_tones.push_back(t3k_similar_all_[static_cast<std::size_t>(i)]);

  juce::Component::SafePointer<NamEvoAudioProcessorEditor> safe_this(this);
  for (const auto& card : state_.t3k_tones)
  {
    const auto cached = processor_.t3k().get_cached_thumbnail(card.id);
    if (cached.isValid())
    {
      state_.t3k_thumbs[card.id] = cached;
    }
    else if (card.thumbnail_url.isNotEmpty())
    {
      const int tid = card.id;
      processor_.t3k().request_thumbnail_async(tid, card.thumbnail_url, [safe_this, tid]
      {
        juce::MessageManager::callAsync([safe_this, tid]
        {
          if (auto* e2 = safe_this.getComponent())
          {
            const auto img = e2->processor_.t3k().get_cached_thumbnail(tid);
            if (img.isValid())
            {
              e2->state_.t3k_thumbs[tid] = img;
              e2->repaint();
            }
          }
        });
      });
    }
  }
  repaint();
}

void NamEvoAudioProcessorEditor::run_t3k_audio_match(std::vector<float> mono_samples,
                                                     double sample_rate,
                                                     const juce::String& label)
{
  const uint64_t gen = ++t3k_search_gen_;
  state_.t3k_selected_tone_id = -1;
  state_.t3k_models.clear();
  state_.t3k_similar_mode = true;
  t3k_similar_all_.clear();
  state_.t3k_tones.clear();
  state_.t3k_loading = true;
  state_.t3k_status = "Matching \"" + label + "\" with Tone2Vec...";
  repaint();

  juce::Component::SafePointer<NamEvoAudioProcessorEditor> safe_this(this);
  processor_.t3k().search_by_audio_async(std::move(mono_samples), sample_rate, state_.t3k_gear, 24,
                                         [safe_this, gen, label](T3kSearchResult res)
  {
    juce::MessageManager::callAsync([safe_this, gen, label, res = std::move(res)]() mutable
    {
      auto* ed = safe_this.getComponent();
      if (!ed || gen != ed->t3k_search_gen_) return;
      ed->state_.t3k_loading = false;
      if (!res.ok)
      {
        ed->state_.t3k_status = res.error;
        ed->repaint();
        return;
      }
      ed->t3k_similar_all_ = std::move(res.tones);
      ed->state_.t3k_status = "Tone2Vec: " + juce::String(static_cast<int>(ed->t3k_similar_all_.size())) +
                              " matches for \"" + label + "\"";
      ed->apply_t3k_similar_page(1);
    });
  });
}

void NamEvoAudioProcessorEditor::trigger_t3k_similar_model(int model_id, const juce::String& title)
{
  const uint64_t gen = ++t3k_search_gen_;
  state_.t3k_selected_tone_id = -1;
  state_.t3k_models.clear();
  state_.t3k_similar_mode = true;
  t3k_similar_all_.clear();
  state_.t3k_tones.clear();
  state_.t3k_loading = true;
  state_.t3k_status = "Finding tones similar to \"" + title + "\"...";
  repaint();

  juce::Component::SafePointer<NamEvoAudioProcessorEditor> safe_this(this);
  processor_.t3k().search_similar_to_model_async(model_id, state_.t3k_gear, 24,
                                                 [safe_this, gen, title](T3kSearchResult res)
  {
    juce::MessageManager::callAsync([safe_this, gen, title, res = std::move(res)]() mutable
    {
      auto* ed = safe_this.getComponent();
      if (!ed || gen != ed->t3k_search_gen_) return;
      ed->state_.t3k_loading = false;
      if (!res.ok)
      {
        ed->state_.t3k_status = res.error;
        ed->repaint();
        return;
      }
      ed->t3k_similar_all_ = std::move(res.tones);
      ed->state_.t3k_status = "Similar to \"" + title + "\" (" +
                              juce::String(static_cast<int>(ed->t3k_similar_all_.size())) + ")";
      ed->apply_t3k_similar_page(1);
    });
  });
}
} // namespace namevo::plugin
