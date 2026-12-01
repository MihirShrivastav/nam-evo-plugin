#include "plugin/PluginEditor.h"
#include "plugin/PluginProcessor.h"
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

void set_param_norm(juce::AudioProcessorValueTreeState& apvts, const juce::String& id, float norm)
{
  if (auto* p = apvts.getParameter(id))
    p->setValueNotifyingHost(std::clamp(norm, 0.0f, 1.0f));
}

void set_param_plain(juce::AudioProcessorValueTreeState& apvts, const juce::String& id, float plain)
{
  if (auto* p = apvts.getParameter(id))
    p->setValueNotifyingHost(p->convertTo0to1(plain));
}

void toggle_bool_param(juce::AudioProcessorValueTreeState& apvts, const juce::String& id)
{
  const bool cur = get_param_val(apvts, id) > 0.5f;
  set_param_plain(apvts, id, cur ? 0.0f : 1.0f);
}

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
  const float sx = Layout::kWidth / std::max(1.0f, static_cast<float>(getWidth()));
  const float sy = Layout::kHeight / std::max(1.0f, static_cast<float>(getHeight()));
  return {px.x * sx, px.y * sy};
}

void NamEvoAudioProcessorEditor::set_snapshot_view(InspectorTarget target, int path, int slot,
                                                   OverlayKind overlay, const juce::String& preset_title)
{
  state_.selected_target = target;
  state_.selected_path = std::clamp(path, 0, 1);
  state_.selected_slot = std::clamp(slot, 0, core::SignalGraph::kMaxCols - 1);
  state_.open_overlay = overlay;
  if (preset_title.isNotEmpty())
    state_.preset_name = preset_title;
  refresh_state();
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
  state_.lufs = eng.lufs_snapshot();
  state_.resource = eng.resource_snapshot();
  state_.gate_tel = eng.noise_gate_telemetry();
  state_.limiter_gr_db = eng.safety_limiter().gain_reduction_db();
  state_.limiter_enabled = get_param_val(ap, "safety_limiter") > 0.5f;
  state_.input_muted = get_param_val(ap, "input_mute") > 0.5f;
  state_.output_muted = get_param_val(ap, "output_mute") > 0.5f;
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
        cv.bypassed = get_param_val(ap, NamEvoAudioProcessor::slot_param_id(p, s, "nam_byp")) > 0.5f;
        cv.title = cv.has_asset ? juce::File(path_str).getFileNameWithoutExtension() : "Load .nam model...";
        cv.subtitle = "";
      }
      else if (cv.kind == core::BlockKind::Ir)
      {
        cv.bypassed = get_param_val(ap, NamEvoAudioProcessor::slot_param_id(p, s, "ir_byp")) > 0.5f;
        cv.title = cv.has_asset ? juce::File(path_str).getFileNameWithoutExtension() : "Load .wav IR...";
        cv.subtitle = "";
      }
      else
      {
        cv.bypassed = get_param_val(ap, NamEvoAudioProcessor::slot_param_id(p, s, "gate_byp")) > 0.5f;
        cv.title = "Gate Block";
        cv.subtitle = "";
      }
    }
  }

  // Refresh hierarchical folder browser (or live search) when Library overlay is open.
  if (state_.open_overlay == OverlayKind::Library)
  {
    const auto roots = processor_.library().roots(state_.library_tab);
    state_.library_roots.clear();
    for (const auto& r : roots)
      state_.library_roots.push_back(r.getFullPathName());

    state_.library_rows.clear();
    state_.library_breadcrumbs.clear();
    const juce::String active_asset = processor_.slot_asset_path(state_.selected_path, state_.selected_slot);

    if (state_.library_search.isNotEmpty())
    {
      const auto matches = processor_.library().search(state_.library_tab, state_.library_search, false);
      state_.library_count_text = juce::String(matches.size()) + " found";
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
    }
    else
    {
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

      // Locate current directory node in trees and record breadcrumb trail.
      const FolderNode* cur_node = nullptr;
      std::vector<juce::String> trail;
      if (state_.library_current_dir.isNotEmpty())
      {
        auto find_node = [&](const auto& self, const FolderNode& n) -> const FolderNode*
        {
          if (n.full_path == state_.library_current_dir)
          {
            trail.push_back(n.name);
            return &n;
          }
          for (const auto& sub : n.subfolders)
          {
            if (const auto* hit = self(self, sub))
            {
              trail.push_back(n.name);
              return hit;
            }
          }
          return nullptr;
        };
        for (const auto& t : trees)
        {
          if ((cur_node = find_node(find_node, t)) != nullptr)
            break;
        }
        if (cur_node == nullptr)
          state_.library_current_dir = {};
      }

      state_.library_breadcrumbs.push_back("Folders");
      if (cur_node == nullptr)
      {
        // Root view: show added library root folders (with Remove button).
        for (const auto& t : trees)
        {
          LibraryRow row{};
          row.is_folder = true;
          row.is_root = true;
          row.has_active_child = has_active_under(has_active_under, t);
          row.name = t.name;
          row.full_path = t.full_path;
          row.meta = juce::String(count_files(count_files, t));
          state_.library_rows.push_back(std::move(row));
        }
        state_.library_count_text = juce::String(trees.size()) + (trees.size() == 1 ? " folder" : " folders");
      }
      else
      {
        for (auto it = trail.rbegin(); it != trail.rend(); ++it)
          state_.library_breadcrumbs.push_back(*it);

        int n_folders = 0;
        for (const auto& sub : cur_node->subfolders)
        {
          const int fc = count_files(count_files, sub);
          if (fc <= 0)
            continue;
          LibraryRow row{};
          row.is_folder = true;
          row.is_root = false;
          row.has_active_child = has_active_under(has_active_under, sub);
          row.name = sub.name;
          row.full_path = sub.full_path;
          row.meta = juce::String(fc);
          state_.library_rows.push_back(std::move(row));
          ++n_folders;
        }
        const int n_files = static_cast<int>(cur_node->files.size());
        for (const auto& f : cur_node->files)
        {
          LibraryRow row{};
          row.is_folder = false;
          row.is_active = active_asset.isNotEmpty() && (f.full_path == active_asset);
          row.name = f.name;
          row.full_path = f.full_path;
          state_.library_rows.push_back(std::move(row));
        }
        if (n_folders > 0 && n_files > 0)
          state_.library_count_text = juce::String(n_folders) + " dir / " + juce::String(n_files);
        else if (n_folders > 0)
          state_.library_count_text = juce::String(n_folders) + (n_folders == 1 ? " folder" : " folders");
        else
          state_.library_count_text = juce::String(n_files) + (n_files == 1 ? " file" : " files");
      }
    }
    const int max_scroll = std::max(0, static_cast<int>(state_.library_rows.size()) - 10);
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

  const auto hdr = Layout::inspectorHeaderRect();
  // Clean 2-row vertically-centered left zone inside hdr (w = 340, h = 136).
  const float tier1_y = hdr.y + 18.0f;
  const float tier2_y = hdr.y + 62.0f;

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
      add_pill(hdr.x,           tier2_y, 108.0f, 34.0f, "slot_add_nam",  "+ NAM Block",  false, palette::namRed, PillIcon::None, PillStyle::Normal, palette::namRed);
      add_pill(hdr.x + 116.0f,  tier2_y, 102.0f, 34.0f, "slot_add_ir",   "+ IR Block",   false, palette::irBlue, PillIcon::None, PillStyle::Normal, palette::irBlue);
      add_pill(hdr.x + 226.0f,  tier2_y, 114.0f, 34.0f, "slot_add_gate", "+ Gate Block", false, palette::green,  PillIcon::None, PillStyle::Normal, palette::green);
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
      const bool byp = get_param_val(ap, pid("nam_byp")) > 0.5f;

      // Tier 1 (exact 340 px): Title + Full chip | [1x|2x|4x] capsule + Trash + Power (flush right).
      add_pill(hdr.x + 96.0f, tier1_y + 2.0f, 44.0f, 24.0f, "nam_qual",
               qual == 1 ? "Lite" : (qual == 2 ? "Auto" : "Full"), false, palette::white);

      const float pwr_x = hdr.right() - 28.0f;
      const float trash_x = pwr_x - 34.0f;
      const RectF os_cap{trash_x - 104.0f, tier1_y, 96.0f, 28.0f};
      state_.inspector_capsules.push_back({os_cap, palette::card});
      const float seg_w = (os_cap.w - 4.0f) / 3.0f;
      add_pill(os_cap.x + 2.0f,               os_cap.y + 2.0f, seg_w, 24.0f, "nam_os_1", "1x", os == 0, palette::namRed, PillIcon::None, PillStyle::CapsuleSeg);
      add_pill(os_cap.x + 2.0f + seg_w,       os_cap.y + 2.0f, seg_w, 24.0f, "nam_os_2", "2x", os == 1, palette::namRed, PillIcon::None, PillStyle::CapsuleSeg);
      add_pill(os_cap.x + 2.0f + seg_w * 2.f, os_cap.y + 2.0f, seg_w, 24.0f, "nam_os_4", "4x", os == 2, palette::namRed, PillIcon::None, PillStyle::CapsuleSeg);

      add_pill(trash_x, tier1_y, 28.0f, 28.0f, "slot_remove", "", false, palette::namRed, PillIcon::Trash);
      add_pill(pwr_x,   tier1_y, 28.0f, 28.0f, "slot_bypass", "", !byp,  palette::namRed, PillIcon::Power);

      // Tier 2 (exact 340 px): Unified model picker (30 + 2 + 276 + 2 + 30 = 340).
      const juce::String model_lbl = card.has_asset ? card.title : "Load .nam model...";
      add_pill(hdr.x,          tier2_y, 30.0f,  34.0f, "slot_prev",   "",        false, palette::white, PillIcon::Prev);
      add_pill(hdr.x + 32.0f,  tier2_y, 276.0f, 34.0f, "slot_browse", model_lbl, false, palette::white, PillIcon::Folder);
      add_pill(hdr.x + 310.0f, tier2_y, 30.0f,  34.0f, "slot_next",   "",        false, palette::white, PillIcon::Next);

      // Right knobs: Gain | Tight (with top-right power dot) | Unified EQ card (Pre|Post) | Level.
      add_knob(0, 6, pid("nam_gain"), "Gain", KnobLogic::format_db(get_param_val(ap, pid("nam_gain"))), palette::namRed, true);

      const auto tight_r = add_knob(1, 6, pid("nam_tight_hz"), "Tight",
                                    KnobLogic::format_hz(get_param_val(ap, pid("nam_tight_hz"))),
                                    palette::namRed, false, !tight);
      add_mini_pwr(tight_r, "nam_tight", tight, palette::namRed);

      const auto eq_g = add_group(2, 4, 6, "EQ");
      const RectF pre_btn{eq_g.right() - 46.0f, eq_g.y + 4.0f, 38.0f, 18.0f};
      state_.inspector_capsules.push_back({pre_btn, palette::well});
      add_pill(pre_btn.x, pre_btn.y, pre_btn.w, pre_btn.h, "nam_eq_pos", "Pre", !post, palette::namRed, PillIcon::None, PillStyle::MiniSeg);

      add_knob(2, 6, pid("nam_bass"),   "Bass",   KnobLogic::format_db(get_param_val(ap, pid("nam_bass"))),   palette::namRed, true, false, false);
      add_knob(3, 6, pid("nam_mid"),    "Mid",    KnobLogic::format_db(get_param_val(ap, pid("nam_mid"))),    palette::namRed, true, false, false);
      add_knob(4, 6, pid("nam_treble"), "Treble", KnobLogic::format_db(get_param_val(ap, pid("nam_treble"))), palette::namRed, true, false, false);
      add_knob(5, 6, pid("nam_lvl"),    "Level",  KnobLogic::format_db(get_param_val(ap, pid("nam_lvl"))),    palette::namRed, true);
    }
    else if (card.kind == core::BlockKind::Ir)
    {
      state_.inspector_title = "IR Block";

      const auto pid = [&](const char* suf) { return NamEvoAudioProcessor::slot_param_id(p, s, suf); };
      const bool pol = get_param_val(ap, pid("ir_pol")) > 0.5f;
      const bool byp = get_param_val(ap, pid("ir_byp")) > 0.5f;

      // Tier 1: Title | Phase Inv + Trash + Power (flush right at 340 px).
      const float pwr_x = hdr.right() - 28.0f;
      const float trash_x = pwr_x - 34.0f;
      add_pill(trash_x - 76.0f, tier1_y + 2.0f, 70.0f, 24.0f, "ir_pol", "Phase Inv", pol, palette::namRed);
      add_pill(trash_x,         tier1_y,        28.0f, 28.0f, "slot_remove", "", false, palette::namRed, PillIcon::Trash);
      add_pill(pwr_x,           tier1_y,        28.0f, 28.0f, "slot_bypass", "", !byp,  palette::irBlue, PillIcon::Power);

      // Tier 2 (exact 340 px): Unified IR picker.
      const juce::String ir_lbl = card.has_asset ? card.title : "Load .wav IR...";
      add_pill(hdr.x,          tier2_y, 30.0f,  34.0f, "slot_prev",   "",     false, palette::white, PillIcon::Prev);
      add_pill(hdr.x + 32.0f,  tier2_y, 276.0f, 34.0f, "slot_browse", ir_lbl, false, palette::white, PillIcon::Folder);
      add_pill(hdr.x + 310.0f, tier2_y, 30.0f,  34.0f, "slot_next",   "",     false, palette::white, PillIcon::Next);

      // Right knobs: Unified Low/High Cut card (no tag) | Delay | Mix | Level.
      add_group(0, 1, 6);
      add_knob(0, 6, pid("ir_hpf"), "Low Cut",  KnobLogic::format_hz(get_param_val(ap, pid("ir_hpf"))),  palette::irBlue, false, false, false);
      add_knob(1, 6, pid("ir_lpf"), "High Cut", KnobLogic::format_hz(get_param_val(ap, pid("ir_lpf"))),  palette::irBlue, false, false, false);
      add_knob(2, 6, pid("ir_del"), "Delay",    KnobLogic::format_ms(get_param_val(ap, pid("ir_del"))),  palette::irBlue);
      add_knob(3, 6, pid("ir_mix"), "Mix",      KnobLogic::format_pct(get_param_val(ap, pid("ir_mix"))), palette::irBlue);
      add_knob(4, 6, pid("ir_lvl"), "Level",    KnobLogic::format_db(get_param_val(ap, pid("ir_lvl"))),  palette::irBlue, true);
    }
    else // BlockKind::Gate
    {
      state_.inspector_title = "Gate Block";

      const auto pid = [&](const char* suf) { return NamEvoAudioProcessor::slot_param_id(p, s, suf); };
      const bool byp = get_param_val(ap, pid("gate_byp")) > 0.5f;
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

    // Tier 1: Input | [Mono | Stereo] capsule toggle + Speaker/Mute button (flush right at 340 px).
    const float mute_x = hdr.right() - 28.0f;
    const RectF ch_cap{mute_x - 128.0f, tier1_y, 120.0f, 28.0f};
    state_.inspector_capsules.push_back({ch_cap, palette::card});
    add_pill(ch_cap.x + 2.0f,  ch_cap.y + 2.0f, 58.0f, 24.0f, "input_mono",   "Mono",   !stereo_in, palette::white, PillIcon::None, PillStyle::CapsuleSeg);
    add_pill(ch_cap.x + 60.0f, ch_cap.y + 2.0f, 58.0f, 24.0f, "input_stereo", "Stereo",  stereo_in, palette::white, PillIcon::None, PillStyle::CapsuleSeg);
    add_pill(mute_x, tier1_y, 28.0f, 28.0f, "input_mute", "", state_.input_muted, palette::namRed,
             state_.input_muted ? PillIcon::SpeakerMuted : PillIcon::SpeakerOn);

    // Tier 2: Interface calibration preset stepper (< Name >).
    static constexpr const char* kIfaceNames[] = {
      "Focusrite Scarlett (3rd/4th)", "Audient iD4 / iD14", "UA Apollo / Volt",
      "MOTU M2 / M4", "SSL 2 / 2+", "RME Babyface Pro", "Custom Interface"
    };
    const int idx = std::clamp(iface_preset_idx_, 0, 6);
    add_pill(hdr.x,          tier2_y, 30.0f,  34.0f, "iface_prev", "", false, palette::white, PillIcon::Prev);
    add_pill(hdr.x + 32.0f,  tier2_y, 276.0f, 34.0f, "iface_next", kIfaceNames[idx], false, palette::white);
    add_pill(hdr.x + 310.0f, tier2_y, 30.0f,  34.0f, "iface_next", "", false, palette::white, PillIcon::Next);

    // Right knobs (left-aligned right next to Input!): Input Calib (top-right power dot) + In Trim.
    char dbu_b[24];
    std::snprintf(dbu_b, sizeof(dbu_b), "%.1f dBu", static_cast<double>(get_param_val(ap, "interface_dbu")));
    const auto cal_r = add_knob(0, 6, "interface_dbu", "Input Calib", dbu_b, palette::white, false, !in_cal);
    add_mini_pwr(cal_r, "input_calib_on", in_cal, palette::white);
    add_knob(1, 6, "in_trim_db", "In Trim", KnobLogic::format_db(get_param_val(ap, "in_trim_db")), palette::white, true);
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

    // Tier 1: Output | Reset + Output Mute speaker button (LUFS tiles drawn on Tier 2 in Painter).
    add_pill(hdr.right() - 98.0f, tier1_y, 62.0f, 28.0f, "lufs_reset", "Reset", false, palette::white);
    add_pill(hdr.right() - 28.0f, tier1_y, 28.0f, 28.0f, "output_mute", "", state_.output_muted, palette::namRed,
             state_.output_muted ? PillIcon::SpeakerMuted : PillIcon::SpeakerOn);

    // Right knobs (left-aligned!): Auto LUFS | Out Trim | Limiter Ceiling knob (top-right gold power dot).
    char lufs_b[24], ceil_b[24];
    std::snprintf(lufs_b, sizeof(lufs_b), "%.1f LUFS", static_cast<double>(get_param_val(ap, "target_lufs")));
    std::snprintf(ceil_b, sizeof(ceil_b), "%.1f dB", static_cast<double>(get_param_val(ap, "limiter_ceiling_db")));
    const auto lufs_r = add_knob(0, 6, "target_lufs", "Auto LUFS", lufs_b, palette::green, false, !out_norm);
    add_mini_pwr(lufs_r, "output_norm_on", out_norm, palette::green);

    add_knob(1, 6, "out_trim_db", "Out Trim", KnobLogic::format_db(get_param_val(ap, "out_trim_db")), palette::irBlue, true);

    const auto lim_r = add_knob(2, 6, "limiter_ceiling_db", "Limiter", ceil_b, palette::gold, false, !state_.limiter_enabled);
    add_mini_pwr(lim_r, "safety_limiter", state_.limiter_enabled, palette::gold);
  }
}

void NamEvoAudioProcessorEditor::paint(juce::Graphics& g)
{
  const float sx = static_cast<float>(getWidth()) / Layout::kWidth;
  const float sy = static_cast<float>(getHeight()) / Layout::kHeight;
  g.saveState();
  g.addTransform(juce::AffineTransform::scale(sx, sy));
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
  juce::String hov;

  if (state_.open_overlay == OverlayKind::Library)
  {
    const auto r = Layout::librarySheetRect();
    const RectF srch{r.x + 16.0f, r.y + 49.0f, r.w - 32.0f, 30.0f};
    const RectF nav{r.x + 16.0f, r.y + 87.0f, r.w - 32.0f, 28.0f};

    if (RectF{r.x + 94.0f, r.y + 15.0f, 52.0f, 22.0f}.contains(pt.x, pt.y)) hov = "lib_tab_nam";
    else if (RectF{r.x + 146.0f, r.y + 15.0f, 44.0f, 22.0f}.contains(pt.x, pt.y)) hov = "lib_tab_ir";
    else if (RectF{r.right() - 196.0f, r.y + 13.0f, 68.0f, 26.0f}.contains(pt.x, pt.y)) hov = "lib_open_file";
    else if (RectF{r.right() - 122.0f, r.y + 13.0f, 74.0f, 26.0f}.contains(pt.x, pt.y)) hov = "lib_add_folder";
    else if (RectF{r.right() - 42.0f, r.y + 13.0f, 26.0f, 26.0f}.contains(pt.x, pt.y)) hov = "overlay_close";
    else if (state_.library_search.isNotEmpty() && RectF{srch.right() - 26.0f, srch.y + 3.0f, 24.0f, 24.0f}.contains(pt.x, pt.y)) hov = "lib_search_clear";
    else if (RectF{nav.x + 2.0f, nav.y + 2.0f, 24.0f, 24.0f}.contains(pt.x, pt.y)) hov = "lib_back";
    else
    {
      const float list_y = r.y + 123.0f;
      const float row_h = 34.0f;
      const int max_rows = static_cast<int>((r.bottom() - list_y - 14.0f) / row_h);
      for (int i = 0; i < max_rows; ++i)
      {
        const int idx = state_.library_scroll + i;
        if (idx >= static_cast<int>(state_.library_rows.size()))
          break;
        const RectF row{r.x + 16.0f, list_y + static_cast<float>(i) * row_h, r.w - 32.0f, row_h - 4.0f};
        if (row.contains(pt.x, pt.y))
        {
          const auto& item = state_.library_rows[static_cast<std::size_t>(idx)];
          if (item.is_folder && item.is_root && RectF{row.right() - 28.0f, row.y + 3.0f, 24.0f, 24.0f}.contains(pt.x, pt.y))
            hov = "lib_rm_" + juce::String(i);
          else
            hov = "lib_row_" + juce::String(i);
          break;
        }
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
        const float row_h = 34.0f;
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
  else
  {
    if (Layout::presetPrevRect().contains(pt.x, pt.y)) hov = "preset_prev";
    else if (Layout::presetNameRect().contains(pt.x, pt.y)) hov = "preset_name";
    else if (Layout::presetNextRect().contains(pt.x, pt.y)) hov = "preset_next";
    else if (Layout::presetSaveRect().contains(pt.x, pt.y)) hov = "preset_save";
    else if (Layout::abARect().contains(pt.x, pt.y)) hov = "ab_a";
    else if (Layout::abBRect().contains(pt.x, pt.y)) hov = "ab_b";
    else if (Layout::topMuteRect().contains(pt.x, pt.y)) hov = "top_mute";
    else if (Layout::libraryPillRect().contains(pt.x, pt.y)) hov = "top_library";
    else if (Layout::tunerPillRect().contains(pt.x, pt.y)) hov = "top_tuner";
    else if (Layout::lufsPillRect().contains(pt.x, pt.y)) hov = "top_lufs";
    else if (Layout::cpuPillRect().contains(pt.x, pt.y)) hov = "top_cpu";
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

  // 1. Handle active overlay clicks first.
  if (state_.open_overlay == OverlayKind::Library)
  {
    const auto r = Layout::librarySheetRect();
    const RectF srch{r.x + 16.0f, r.y + 49.0f, r.w - 32.0f, 30.0f};
    const RectF nav{r.x + 16.0f, r.y + 87.0f, r.w - 32.0f, 28.0f};

    if (!r.contains(pt.x, pt.y) && !Layout::libraryPillRect().contains(pt.x, pt.y))
    {
      state_.open_overlay = OverlayKind::None;
      state_.library_search_focused = false;
      refresh_state();
      repaint();
      return;
    }

    // Search bar click & clear button.
    if (srch.contains(pt.x, pt.y))
    {
      if (state_.library_search.isNotEmpty() && RectF{srch.right() - 26.0f, srch.y + 3.0f, 24.0f, 24.0f}.contains(pt.x, pt.y))
      {
        state_.library_search = {};
        state_.library_scroll = 0;
      }
      state_.library_search_focused = true;
      grabKeyboardFocus();
      refresh_state();
      repaint();
      return;
    }
    state_.library_search_focused = false;

    if (RectF{r.x + 94.0f, r.y + 15.0f, 52.0f, 22.0f}.contains(pt.x, pt.y))
    {
      state_.library_tab = AssetKind::Nam;
      state_.library_current_dir = {};
      state_.library_scroll = 0;
      refresh_state();
      repaint();
      return;
    }
    if (RectF{r.x + 146.0f, r.y + 15.0f, 44.0f, 22.0f}.contains(pt.x, pt.y))
    {
      state_.library_tab = AssetKind::Ir;
      state_.library_current_dir = {};
      state_.library_scroll = 0;
      refresh_state();
      repaint();
      return;
    }
    if (RectF{r.right() - 196.0f, r.y + 13.0f, 68.0f, 26.0f}.contains(pt.x, pt.y))
    {
      open_single_file_picker();
      return;
    }
    if (RectF{r.right() - 122.0f, r.y + 13.0f, 74.0f, 26.0f}.contains(pt.x, pt.y))
    {
      open_folder_picker();
      return;
    }
    if (RectF{r.right() - 42.0f, r.y + 13.0f, 26.0f, 26.0f}.contains(pt.x, pt.y))
    {
      state_.open_overlay = OverlayKind::None;
      refresh_state();
      repaint();
      return;
    }

    // Navigation bar: Back button or clicking breadcrumbs jumps up.
    if (nav.contains(pt.x, pt.y) && state_.library_current_dir.isNotEmpty() && state_.library_search.isEmpty())
    {
      const juce::File cur(state_.library_current_dir);
      bool at_root = false;
      for (const auto& rt : processor_.library().roots(state_.library_tab))
      {
        if (rt.getFullPathName() == state_.library_current_dir)
          at_root = true;
      }
      state_.library_current_dir = at_root ? juce::String{} : cur.getParentDirectory().getFullPathName();
      state_.library_scroll = 0;
      refresh_state();
      repaint();
      return;
    }

    // Hierarchical folder & file rows.
    const float list_y = r.y + 123.0f;
    const float row_h = 34.0f;
    const int max_rows = static_cast<int>((r.bottom() - list_y - 14.0f) / row_h);
    for (int i = 0; i < max_rows; ++i)
    {
      const int idx = state_.library_scroll + i;
      if (idx >= static_cast<int>(state_.library_rows.size()))
        break;
      const RectF row{r.x + 16.0f, list_y + static_cast<float>(i) * row_h, r.w - 32.0f, row_h - 4.0f};
      if (row.contains(pt.x, pt.y))
      {
        const auto item = state_.library_rows[static_cast<std::size_t>(idx)];
        if (item.is_folder)
        {
          if (item.is_root && RectF{row.right() - 28.0f, row.y + 3.0f, 24.0f, 24.0f}.contains(pt.x, pt.y))
          {
            processor_.library().remove_root(state_.library_tab, juce::File(item.full_path));
            processor_.library().rescan(state_.library_tab);
            processor_.library().save_config();
            state_.library_current_dir = {};
            state_.library_scroll = 0;
          }
          else
          {
            state_.library_current_dir = item.full_path;
            state_.library_scroll = 0;
          }
          refresh_state();
          repaint();
          return;
        }

        // Load selected .nam or .wav file into the active slot.
        const int p = state_.selected_path;
        const int s = state_.selected_slot;
        set_param_plain(processor_.apvts(), NamEvoAudioProcessor::slot_param_id(p, s, "en"), 1.0f);
        set_param_plain(processor_.apvts(), NamEvoAudioProcessor::slot_param_id(p, s, "kind"),
                        state_.library_tab == AssetKind::Ir ? 1.0f : 0.0f);
        if (state_.library_tab == AssetKind::Nam)
          processor_.load_nam_async(p, s, item.full_path);
        else
          processor_.load_ir_async(p, s, item.full_path);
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
    const float row_h = 34.0f;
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

  if (state_.open_overlay == OverlayKind::Tuner || state_.open_overlay == OverlayKind::CpuMonitor)
  {
    const auto r = (state_.open_overlay == OverlayKind::Tuner) ? Layout::tunerSheetRect() : Layout::cpuSheetRect();
    if (!r.contains(pt.x, pt.y) && !Layout::tunerPillRect().contains(pt.x, pt.y) && !Layout::cpuPillRect().contains(pt.x, pt.y))
    {
      state_.open_overlay = OverlayKind::None;
      refresh_state();
      repaint();
      return;
    }
  }

  // 2. Top bar actions.
  if (Layout::presetPrevRect().contains(pt.x, pt.y))
  {
    step_preset(-1);
    return;
  }
  if (Layout::presetNextRect().contains(pt.x, pt.y))
  {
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
  if (Layout::abARect().contains(pt.x, pt.y)) { processor_.set_active_ab(0); refresh_state(); repaint(); return; }
  if (Layout::abBRect().contains(pt.x, pt.y)) { processor_.set_active_ab(1); refresh_state(); repaint(); return; }
  if (Layout::topMuteRect().contains(pt.x, pt.y))
  {
    toggle_bool_param(processor_.apvts(), "output_mute");
    processor_.mark_preset_dirty();
    refresh_state();
    repaint();
    return;
  }
  if (Layout::libraryPillRect().contains(pt.x, pt.y))
  {
    state_.open_overlay = (state_.open_overlay == OverlayKind::Library) ? OverlayKind::None : OverlayKind::Library;
    refresh_state();
    repaint();
    return;
  }
  if (Layout::tunerPillRect().contains(pt.x, pt.y))
  {
    state_.open_overlay = (state_.open_overlay == OverlayKind::Tuner) ? OverlayKind::None : OverlayKind::Tuner;
    refresh_state();
    repaint();
    return;
  }
  if (Layout::topInMeterRect().contains(pt.x, pt.y))
  {
    state_.selected_target = InspectorTarget::InputGate;
    state_.open_overlay = OverlayKind::None;
    refresh_state();
    repaint();
    return;
  }
  if (Layout::topOutMeterRect().contains(pt.x, pt.y))
  {
    state_.selected_target = InspectorTarget::OutputCalib;
    state_.open_overlay = OverlayKind::None;
    refresh_state();
    repaint();
    return;
  }
  if (Layout::lufsPillRect().contains(pt.x, pt.y))
  {
    state_.selected_target = InspectorTarget::OutputCalib;
    state_.open_overlay = OverlayKind::None;
    refresh_state();
    repaint();
    return;
  }
  if (Layout::cpuPillRect().contains(pt.x, pt.y))
  {
    state_.open_overlay = (state_.open_overlay == OverlayKind::CpuMonitor) ? OverlayKind::None : OverlayKind::CpuMonitor;
    refresh_state();
    repaint();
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
        if (card.enabled)
        {
          pending_drag_row_ = row;
          pending_drag_col_ = col_i;
          drag_start_x_ = pt.x;
          drag_start_y_ = pt.y;
        }
        state_.selected_target = InspectorTarget::Slot;
        state_.selected_path = row;
        state_.selected_slot = col_i;
        refresh_state();
        repaint();
        return;
      }
    }
  }

  // 4. Inspector pills & knobs.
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

  for (const auto& knob : state_.inspector_knobs)
  {
    if (knob.rect.contains(pt.x, pt.y))
    {
      drag_mode_ = DragMode::Knob;
      dragging_param_ = knob.param_id;
      drag_start_y_ = pt.y;
      drag_start_norm_ = knob.norm;
      repaint();
      return;
    }
  }
}

void NamEvoAudioProcessorEditor::mouseDrag(const juce::MouseEvent& e)
{
  const auto pt = to_design(e.position);

  if (drag_mode_ == DragMode::Knob && dragging_param_.isNotEmpty())
  {
    const float dy = pt.y - drag_start_y_;
    const float next = KnobLogic::apply_drag(drag_start_norm_, dy, e.mods.isShiftDown());
    set_param_norm(processor_.apvts(), dragging_param_, next);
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
    repaint();
  }
}

void NamEvoAudioProcessorEditor::mouseUp(const juce::MouseEvent&)
{
  if (drag_mode_ == DragMode::Block && state_.drag_hover_row >= 0 && state_.drag_hover_col >= 0)
  {
    processor_.move_or_swap_slot(state_.drag_src_row, state_.drag_src_col,
                                 state_.drag_hover_row, state_.drag_hover_col);
    state_.selected_target = InspectorTarget::Slot;
    state_.selected_path = state_.drag_hover_row;
    state_.selected_slot = state_.drag_hover_col;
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
  if (state_.open_overlay == OverlayKind::Library)
  {
    if (Layout::librarySheetRect().contains(pt.x, pt.y))
    {
      const int max_scroll = std::max(0, static_cast<int>(state_.library_rows.size()) - 10);
      state_.library_scroll = std::clamp(state_.library_scroll - (wheel.deltaY > 0.0f ? 2 : -2), 0, max_scroll);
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
}

bool NamEvoAudioProcessorEditor::keyPressed(const juce::KeyPress& key)
{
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
    set_param_plain(ap, pid("gate_byp"), 0.0f);
  }
  else if (id == "slot_remove")
  {
    set_param_plain(ap, pid("en"), 0.0f);
  }
  else if (id == "slot_bypass")
  {
    const int k = static_cast<int>(std::lround(get_param_val(ap, pid("kind"))));
    toggle_bool_param(ap, pid(k == 1 ? "ir_byp" : (k == 2 ? "gate_byp" : "nam_byp")));
  }
  else if (id == "slot_browse")
  {
    const int k = static_cast<int>(std::lround(get_param_val(ap, pid("kind"))));
    state_.library_tab = (k == 1) ? AssetKind::Ir : AssetKind::Nam;
    state_.open_overlay = OverlayKind::Library;
  }
  else if (id == "slot_prev") { step_slot_asset(p, s, -1); }
  else if (id == "slot_next") { step_slot_asset(p, s, +1); }
  else if (id == "nam_tight") { toggle_bool_param(ap, pid("nam_tight_on")); }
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
    static constexpr float kIfaceDbu[] = {12.5f, 12.0f, 12.2f, 10.0f, 15.0f, 13.0f, 12.0f};
    iface_preset_idx_ = (iface_preset_idx_ + (id == "iface_prev" ? 6 : 1)) % 7;
    set_param_plain(ap, "interface_dbu", kIfaceDbu[iface_preset_idx_]);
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
  else if (id == "output_norm_on") { toggle_bool_param(ap, "output_norm_on"); }
  else if (id == "safety_limiter") { toggle_bool_param(ap, "safety_limiter"); }
  else if (id == "lufs_reset") { processor_.engine().lufs_meter().reset_integrated(); }
}

void NamEvoAudioProcessorEditor::step_slot_asset(int path, int slot, int delta)
{
  const int k = static_cast<int>(std::lround(get_param_val(processor_.apvts(), NamEvoAudioProcessor::slot_param_id(path, slot, "kind"))));
  if (k == 2) return;
  const bool is_ir = (k == 1);
  const auto ak = is_ir ? AssetKind::Ir : AssetKind::Nam;
  const auto cur = processor_.slot_asset_path(path, slot);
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
} // namespace namevo::plugin
