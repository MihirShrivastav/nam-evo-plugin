#pragma once

#include <array>
#include <map>
#include <string>
#include <vector>

#include <juce_gui_basics/juce_gui_basics.h>

#include "core/Metering.h"
#include "core/NoiseGate.h"
#include "core/PhaseAligner.h"
#include "core/ResourceMonitor.h"
#include "core/SignalGraph.h"
#include "core/Tuner.h"
#include "core/Types.h"
#include "plugin/AssetLibrary.h"
#include "plugin/MidiMapper.h"
#include "plugin/T3kClient.h"
#include "ui/Layout.h"
#include "ui/Palette.h"

namespace namevo::ui
{
struct Fonts
{
  juce::Typeface::Ptr sans_regular;
  juce::Typeface::Ptr sans_medium;
  juce::Typeface::Ptr sans_semibold;
  juce::Typeface::Ptr mono_regular;
  juce::Typeface::Ptr mono_medium;

  static Fonts load();
  juce::Font sans(float size, int weight = 400) const;
  juce::Font mono(float size, bool medium = false) const;
};

struct KnobView
{
  RectF rect;
  juce::String param_id;
  juce::String label;
  juce::String value_text;
  float norm = 0.5f;
  float default_norm = 0.5f;
  uint32_t accent = palette::namAmber;
  bool bipolar = false;
  bool hovered = false;
  bool dragging = false;
  bool disabled = false;
  bool has_card = true;
  bool editing = false;
  juce::String edit_text{};
  bool edit_select_all = false;
};

enum class PillIcon
{
  None = 0,
  Folder,
  Tuner,
  Power,
  Trash,
  Prev,
  Next,
  Cpu,
  SpeakerOn,
  SpeakerMuted,
  Save,
  Monitor,
  T3kLogo,
  Settings,
  Midi
};

enum class PillStyle
{
  Normal = 0,
  CapsuleSeg = 1,
  MiniPower = 2,
  MiniSeg = 3
};

struct PillView
{
  RectF rect;
  juce::String id;
  juce::String label;
  bool active = false;
  uint32_t accent = palette::white;
  bool hovered = false;
  PillIcon icon = PillIcon::None;
  PillStyle style = PillStyle::Normal;
  uint32_t border_colour = 0;
};

struct GroupBoxView
{
  RectF rect;
  juce::String tag;
};

struct CapsuleBgView
{
  RectF rect;
  uint32_t bg = palette::card;
};

struct SlotCardView
{
  bool enabled = false;
  core::BlockKind kind = core::BlockKind::Nam;
  bool bypassed = false;
  bool has_asset = false;
  juce::String title;
  juce::String subtitle;
};

struct LibraryRow
{
  bool is_folder = false;
  bool is_root = false;
  bool is_active = false;
  bool has_active_child = false;
  juce::String name;
  juce::String full_path;
  juce::String meta;
};

struct LibraryFolderRow
{
  juce::String name;
  juce::String full_path;
  int depth = 0;
  int file_count = 0;
  bool is_root = false;
  bool is_selected = false;
  bool has_active_child = false;
  bool has_children = false;
  bool expanded = false;
};

enum class PresetInlineMode
{
  None = 0,
  SaveAs = 1,
  NewFolder = 2
};

struct PresetRowView
{
  bool is_folder = false;
  bool is_template = false;
  bool is_active = false;
  bool has_active_child = false;
  int template_index = -1;
  juce::String name;
  juce::String folder_name;
  juce::String full_path;
  juce::String meta;
};

struct ContextMenuItem
{
  juce::String id;
  juce::String label;
  bool destructive = false;
  bool checked = false;
  bool enabled = true;
  juce::String right_label{};
};

struct EditorViewState
{
  juce::String preset_name = "Single Amp + Cab";
  bool preset_dirty = false;
  bool preset_is_user = false;
  juce::String preset_active_path;
  int preset_tab = 0; // 0 = User, 1 = Templates
  juce::String preset_current_folder; // empty = root folders list
  juce::String preset_search;
  PresetInlineMode preset_inline_mode = PresetInlineMode::None;
  juce::String preset_input_text;
  int preset_save_folder_idx = 0;
  std::vector<juce::String> preset_folders;
  std::vector<PresetRowView> preset_rows;
  int preset_scroll = 0;
  juce::String preset_toast;
  int preset_toast_ticks = 0;
  int active_ab = 0;
  bool stereo_input = false;
  core::SplitMode split_mode = core::SplitMode::Off;
  int split_col = 0;
  int merge_col = core::SignalGraph::kMaxCols;
  std::array<core::SplitSegment, core::SignalGraph::kMaxSplits> split_segments{};
  std::array<core::SplitSegment, 2> stereo_splits{};
  int selected_split_idx = 0;
  int selected_stereo_lane = -1; // -1 = Mono split, 0 = Stereo L split, 1 = Stereo R split
  float phase_correlation = 1.0f;
  core::AlignmentResult last_phase{};

  InspectorTarget selected_target = InspectorTarget::Slot;
  int selected_path = 0;
  int selected_slot = 0;

  OverlayKind open_overlay = OverlayKind::None;
  plugin::AssetKind library_tab = plugin::AssetKind::Nam;
  juce::String library_search;
  bool library_search_focused = false;
  juce::String library_current_dir;
  std::vector<juce::String> library_breadcrumbs;
  juce::String library_count_text;
  std::vector<juce::String> library_roots;
  std::vector<LibraryFolderRow> library_folders;
  int library_folder_scroll = 0;
  std::vector<LibraryRow> library_rows;
  int library_scroll = 0;

  // TONE3000 full-canvas visual browser state.
  bool t3k_signed_in = false;
  bool t3k_signing_in = false;
  bool t3k_has_client_id = false;
  bool t3k_show_auth_panel = false;
  bool t3k_key_editing = false;
  juce::String t3k_username;
  juce::String t3k_key_input;
  juce::String t3k_search;
  bool t3k_search_focused = false;
  bool t3k_caret_visible = true;
  bool t3k_ir_only = false;
  plugin::T3kSort t3k_sort = plugin::T3kSort::Trending;
  plugin::T3kGearFilter t3k_gear = plugin::T3kGearFilter::All;
  int t3k_page = 1;
  int t3k_total_pages = 1;
  bool t3k_loading = false;
  bool t3k_recording = false;
  float t3k_record_sec = 0.0f;
  bool t3k_similar_mode = false;
  juce::String t3k_status;
  std::vector<plugin::T3kToneCard> t3k_tones;
  std::map<int, juce::Image> t3k_thumbs;
  int t3k_selected_tone_id = -1;
  juce::String t3k_selected_tone_title;
  plugin::T3kToneCard t3k_selected_card{};
  std::vector<plugin::T3kModelItem> t3k_models;
  int t3k_models_scroll = 0;

  // Live telemetry snapshots.
  core::MeterSnapshot in_meter{};
  core::MeterSnapshot out_meter{};
  float display_top_db = -120.0f;
  float display_peak_l_db = -120.0f;
  float display_peak_r_db = -120.0f;
  float display_rms_db = -120.0f;
  core::LufsSnapshot lufs{};
  core::ResourceSnapshot resource{};
  core::NoiseGateTelemetry gate_tel{};
  core::TunerResult tuner{};
  float limiter_gr_db = 0.0f;
  bool limiter_enabled = true;
  bool input_muted = false;
  bool output_muted = false;
  bool meter_mode_db = false;
  bool matching_lr = false;
  bool gate_enabled = false;
  bool gate_multiband = false;
  bool is_standalone = false;

  std::array<std::array<SlotCardView, core::SignalGraph::kMaxCols>, core::SignalGraph::kMaxRows> slots{};

  // Current Inspector dynamic controls.
  juce::String inspector_title;
  juce::String inspector_subtitle;
  bool inspector_asset_card_visible = false;
  bool inspector_asset_has_file = false;
  bool inspector_asset_is_t3k = false;
  bool inspector_asset_is_ir = false;
  juce::String inspector_asset_name;
  juce::String inspector_asset_sub;
  juce::String inspector_asset_creator;
  juce::String inspector_asset_gear;
  std::vector<GroupBoxView> inspector_groups;
  std::vector<CapsuleBgView> inspector_capsules;
  std::vector<PillView> inspector_pills;
  std::vector<KnobView> inspector_knobs;

  // Hover, file-drop, and block-drag state.
  juce::String hovered_id;
  bool file_drag_hover = false;
  int drop_target_path = -1;
  int drop_target_slot = -1;

  bool dragging_block = false;
  int drag_src_row = -1;
  int drag_src_col = -1;
  float drag_cursor_x = 0.0f;
  float drag_cursor_y = 0.0f;
  int drag_hover_row = -1;
  int drag_hover_col = -1;
  bool drag_over_delete = false;

  // Custom hardware-styled right-click / dropdown menu.
  bool ctx_menu_open = false;
  int ctx_menu_row = -1;
  int ctx_menu_col = -1;
  RectF ctx_menu_rect{};
  std::vector<ContextMenuItem> ctx_menu_items;
  int ctx_menu_hover_idx = -1;
  int ctx_menu_scroll = 0;
  int ctx_menu_max_visible = 10;

  // Global floating toast notification (e.g., unsupported A1 NAM model warning, MIDI mapped).
  juce::String global_toast{};
  int global_toast_ticks = 0;
  bool global_toast_warning = false;

  // MIDI Learn & Mappings overlay state.
  bool midi_learning = false;
  juce::String midi_learn_target_label{};
  bool midi_pc_switches_presets = true;
  std::vector<plugin::MidiBinding> midi_bindings;
  int midi_scroll = 0;
};

class Painter
{
public:
  static juce::Rectangle<float> to_juce(const RectF& r) noexcept
  {
    return {r.x, r.y, r.w, r.h};
  }

  static void paint_all(juce::Graphics& g, const Fonts& fonts, const EditorViewState& st);

private:
  static void paint_top_bar(juce::Graphics& g, const Fonts& fonts, const EditorViewState& st);
  static void paint_signal_chain(juce::Graphics& g, const Fonts& fonts, const EditorViewState& st);
  static void paint_inspector(juce::Graphics& g, const Fonts& fonts, const EditorViewState& st);
  static void paint_overlay(juce::Graphics& g, const Fonts& fonts, const EditorViewState& st);

  static void draw_nam_icon(juce::Graphics& g, float cx, float cy, uint32_t colour, float scale = 1.0f);
  static void draw_ir_icon(juce::Graphics& g, float cx, float cy, uint32_t colour, float scale = 1.0f);
  static void draw_gate_icon(juce::Graphics& g, float cx, float cy, uint32_t colour, float scale = 1.0f);
  static void draw_glyph(juce::Graphics& g, PillIcon icon, float cx, float cy, uint32_t colour);
  static void draw_pill(juce::Graphics& g, const Fonts& fonts, const PillView& p, bool mono = false);
  static void draw_knob(juce::Graphics& g, const Fonts& fonts, const KnobView& k);
  static void draw_h_meter(juce::Graphics& g, const Fonts& fonts, const RectF& r, const char* tag, float level_db, bool clipped);
  static void draw_correlation_bar(juce::Graphics& g, const RectF& r, float corr);
};
} // namespace namevo::ui
