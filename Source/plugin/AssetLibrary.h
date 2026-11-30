#pragma once

#include <mutex>
#include <set>
#include <vector>

#include <juce_core/juce_core.h>

namespace namevo::plugin
{
enum class AssetKind
{
  Nam = 0,
  Ir = 1
};

struct AssetEntry
{
  juce::String name;          // filename without extension
  juce::String relative_path; // path relative to its library root
  juce::String full_path;     // absolute path on disk
  juce::String folder_rel;    // parent folder relative to root
  bool favorite = false;
};

struct FolderNode
{
  juce::String name;
  juce::String full_path;
  std::vector<FolderNode> subfolders;
  std::vector<AssetEntry> files;
};

// Manages user-configured local root folders for .nam models and .wav IRs,
// supporting recursive folder trees, instant search, favorites, prev/next stepping,
// portable relative path resolution for presets, and a managed Downloads/T3K path for M7.
class AssetLibrary
{
public:
  AssetLibrary() = default;

  static juce::File default_app_data_dir();
  static juce::File default_config_file();
  static juce::File default_t3k_downloads_dir();

  // Root folder management (persisted via save_config).
  bool add_root(AssetKind kind, const juce::File& directory);
  bool remove_root(AssetKind kind, const juce::File& directory);
  [[nodiscard]] std::vector<juce::File> roots(AssetKind kind) const;

  // Scans all roots of `kind` and updates the cached tree + flat index.
  void rescan(AssetKind kind);
  void rescan_all();

  // Read cached trees & filtered entries (thread-safe copies).
  [[nodiscard]] std::vector<FolderNode> folder_trees(AssetKind kind) const;
  [[nodiscard]] std::vector<AssetEntry> search(AssetKind kind,
                                               const juce::String& query,
                                               bool favorites_only = false) const;

  // Step forward (+1) or backward (-1) through the current filtered list.
  // Returns empty string if no matching entries exist.
  [[nodiscard]] juce::String step_neighbor(AssetKind kind,
                                           const juce::String& current_full_path,
                                           int delta,
                                           const juce::String& query = {}) const;

  // Favorites.
  bool toggle_favorite(const juce::String& full_path);
  [[nodiscard]] bool is_favorite(const juce::String& full_path) const;

  // Portable preset path helpers.
  [[nodiscard]] juce::String to_portable_path(AssetKind kind, const juce::String& full_path) const;
  [[nodiscard]] juce::String resolve_portable_path(AssetKind kind, const juce::String& stored_path) const;

  // JSON config persistence.
  bool save_config(const juce::File& file = default_config_file()) const;
  bool load_config(const juce::File& file = default_config_file());

private:
  static juce::String extension_for(AssetKind kind);
  FolderNode scan_dir(const juce::File& dir,
                      const juce::File& root,
                      const juce::String& ext,
                      std::vector<AssetEntry>& flat_out) const;

  mutable std::mutex mutex_;
  std::vector<juce::File> nam_roots_;
  std::vector<juce::File> ir_roots_;
  std::vector<FolderNode> nam_trees_;
  std::vector<FolderNode> ir_trees_;
  std::vector<AssetEntry> nam_flat_;
  std::vector<AssetEntry> ir_flat_;
  std::set<juce::String> favorites_;
};
} // namespace namevo::plugin
