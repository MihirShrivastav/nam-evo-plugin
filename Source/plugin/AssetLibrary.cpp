#include "plugin/AssetLibrary.h"

#include <algorithm>

namespace namevo::plugin
{
juce::File AssetLibrary::default_app_data_dir()
{
  return juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
      .getChildFile("Mihir Shrivastava")
      .getChildFile("NAM Evo");
}

juce::File AssetLibrary::default_config_file()
{
  return default_app_data_dir().getChildFile("library.json");
}

juce::File AssetLibrary::default_t3k_downloads_dir()
{
  return default_app_data_dir().getChildFile("Downloads").getChildFile("T3K");
}

juce::String AssetLibrary::extension_for(AssetKind kind)
{
  return (kind == AssetKind::Nam) ? ".nam" : ".wav";
}

bool AssetLibrary::add_root(AssetKind kind, const juce::File& directory)
{
  if (!directory.isDirectory())
    return false;

  std::lock_guard<std::mutex> lock(mutex_);
  auto& list = (kind == AssetKind::Nam) ? nam_roots_ : ir_roots_;
  for (const auto& existing : list)
  {
    if (existing == directory)
      return false;
  }
  list.push_back(directory);
  return true;
}

bool AssetLibrary::remove_root(AssetKind kind, const juce::File& directory)
{
  std::lock_guard<std::mutex> lock(mutex_);
  auto& list = (kind == AssetKind::Nam) ? nam_roots_ : ir_roots_;
  const auto it = std::remove(list.begin(), list.end(), directory);
  if (it == list.end())
    return false;
  list.erase(it, list.end());
  return true;
}

std::vector<juce::File> AssetLibrary::roots(AssetKind kind) const
{
  std::lock_guard<std::mutex> lock(mutex_);
  return (kind == AssetKind::Nam) ? nam_roots_ : ir_roots_;
}

FolderNode AssetLibrary::scan_dir(const juce::File& dir,
                                  const juce::File& root,
                                  const juce::String& ext,
                                  std::vector<AssetEntry>& flat_out) const
{
  FolderNode node;
  node.name = dir.getFileName();
  node.full_path = dir.getFullPathName();

  auto subdirs = dir.findChildFiles(juce::File::findDirectories, false);
  subdirs.sort();
  for (const auto& sd : subdirs)
  {
    auto child = scan_dir(sd, root, ext, flat_out);
    if (!child.files.empty() || !child.subfolders.empty())
      node.subfolders.push_back(std::move(child));
  }

  auto files = dir.findChildFiles(juce::File::findFiles, false, "*" + ext);
  files.sort();
  for (const auto& f : files)
  {
    AssetEntry e;
    e.name = f.getFileNameWithoutExtension();
    e.full_path = f.getFullPathName();
    e.relative_path = f.getRelativePathFrom(root).replaceCharacter('\\', '/');
    e.folder_rel = f.getParentDirectory().getRelativePathFrom(root).replaceCharacter('\\', '/');
    if (e.folder_rel == ".")
      e.folder_rel.clear();
    e.favorite = favorites_.count(e.full_path) > 0;
    node.files.push_back(e);
    flat_out.push_back(std::move(e));
  }

  return node;
}

void AssetLibrary::rescan(AssetKind kind)
{
  std::vector<juce::File> root_copy;
  std::set<juce::String> fav_copy;
  {
    std::lock_guard<std::mutex> lock(mutex_);
    root_copy = (kind == AssetKind::Nam) ? nam_roots_ : ir_roots_;
    fav_copy = favorites_;
  }

  const auto ext = extension_for(kind);
  std::vector<FolderNode> trees;
  std::vector<AssetEntry> flat;
  for (const auto& r : root_copy)
  {
    if (!r.isDirectory())
      continue;
    trees.push_back(scan_dir(r, r, ext, flat));
  }

  // Re-apply favorites snapshot outside lock cleanly.
  for (auto& e : flat)
    e.favorite = fav_copy.count(e.full_path) > 0;

  std::lock_guard<std::mutex> lock(mutex_);
  if (kind == AssetKind::Nam)
  {
    nam_trees_ = std::move(trees);
    nam_flat_ = std::move(flat);
  }
  else
  {
    ir_trees_ = std::move(trees);
    ir_flat_ = std::move(flat);
  }
}

void AssetLibrary::rescan_all()
{
  rescan(AssetKind::Nam);
  rescan(AssetKind::Ir);
}

std::vector<FolderNode> AssetLibrary::folder_trees(AssetKind kind) const
{
  std::lock_guard<std::mutex> lock(mutex_);
  return (kind == AssetKind::Nam) ? nam_trees_ : ir_trees_;
}

std::vector<AssetEntry> AssetLibrary::search(AssetKind kind,
                                             const juce::String& query,
                                             bool favorites_only) const
{
  std::lock_guard<std::mutex> lock(mutex_);
  const auto& flat = (kind == AssetKind::Nam) ? nam_flat_ : ir_flat_;
  const auto q = query.trim().toLowerCase();

  std::vector<AssetEntry> out;
  for (auto e : flat)
  {
    e.favorite = favorites_.count(e.full_path) > 0;
    if (favorites_only && !e.favorite)
      continue;
    if (q.isEmpty() ||
        e.name.toLowerCase().contains(q) ||
        e.relative_path.toLowerCase().contains(q))
    {
      out.push_back(std::move(e));
    }
  }
  return out;
}

juce::String AssetLibrary::step_neighbor(AssetKind kind,
                                         const juce::String& current_full_path,
                                         int delta,
                                         const juce::String& query) const
{
  const auto list = search(kind, query, false);
  if (list.empty())
    return {};

  int idx = -1;
  for (int i = 0; i < static_cast<int>(list.size()); ++i)
  {
    if (list[static_cast<std::size_t>(i)].full_path == current_full_path)
    {
      idx = i;
      break;
    }
  }

  const int n = static_cast<int>(list.size());
  int next = (idx < 0) ? 0 : ((idx + delta) % n);
  if (next < 0)
    next += n;
  return list[static_cast<std::size_t>(next)].full_path;
}

bool AssetLibrary::toggle_favorite(const juce::String& full_path)
{
  if (full_path.isEmpty())
    return false;
  std::lock_guard<std::mutex> lock(mutex_);
  if (favorites_.count(full_path) > 0)
  {
    favorites_.erase(full_path);
    return false;
  }
  favorites_.insert(full_path);
  return true;
}

bool AssetLibrary::is_favorite(const juce::String& full_path) const
{
  std::lock_guard<std::mutex> lock(mutex_);
  return favorites_.count(full_path) > 0;
}

juce::String AssetLibrary::to_portable_path(AssetKind kind, const juce::String& full_path) const
{
  if (full_path.isEmpty())
    return {};
  const juce::File f(full_path);
  std::lock_guard<std::mutex> lock(mutex_);
  const auto& list = (kind == AssetKind::Nam) ? nam_roots_ : ir_roots_;
  for (const auto& root : list)
  {
    if (f.isAChildOf(root))
      return f.getRelativePathFrom(root).replaceCharacter('\\', '/');
  }
  return full_path;
}

juce::String AssetLibrary::resolve_portable_path(AssetKind kind, const juce::String& stored_path) const
{
  if (stored_path.isEmpty())
    return {};
  if (juce::File::isAbsolutePath(stored_path))
  {
    const juce::File direct(stored_path);
    if (direct.existsAsFile())
      return direct.getFullPathName();
  }

  std::lock_guard<std::mutex> lock(mutex_);
  const auto& list = (kind == AssetKind::Nam) ? nam_roots_ : ir_roots_;
  for (const auto& root : list)
  {
    const auto candidate = root.getChildFile(stored_path);
    if (candidate.existsAsFile())
      return candidate.getFullPathName();
  }
  return stored_path;
}

bool AssetLibrary::save_config(const juce::File& file) const
{
  auto* obj = new juce::DynamicObject();
  {
    std::lock_guard<std::mutex> lock(mutex_);
    juce::Array<juce::var> nams, irs, favs;
    for (const auto& r : nam_roots_)
      nams.add(r.getFullPathName());
    for (const auto& r : ir_roots_)
      irs.add(r.getFullPathName());
    for (const auto& f : favorites_)
      favs.add(f);
    obj->setProperty("version", 1);
    obj->setProperty("nam_roots", nams);
    obj->setProperty("ir_roots", irs);
    obj->setProperty("favorites", favs);
  }

  file.getParentDirectory().createDirectory();
  return file.replaceWithText(juce::JSON::toString(juce::var(obj), false));
}

bool AssetLibrary::load_config(const juce::File& file)
{
  if (!file.existsAsFile())
    return false;
  const auto parsed = juce::JSON::parse(file.loadFileAsString());
  const auto* obj = parsed.getDynamicObject();
  if (!obj)
    return false;

  {
    std::lock_guard<std::mutex> lock(mutex_);
    nam_roots_.clear();
    ir_roots_.clear();
    favorites_.clear();

    if (const auto* arr = obj->getProperty("nam_roots").getArray())
    {
      for (const auto& v : *arr)
      {
        juce::File d(v.toString());
        if (d.isDirectory())
          nam_roots_.push_back(d);
      }
    }
    if (const auto* arr = obj->getProperty("ir_roots").getArray())
    {
      for (const auto& v : *arr)
      {
        juce::File d(v.toString());
        if (d.isDirectory())
          ir_roots_.push_back(d);
      }
    }
    if (const auto* arr = obj->getProperty("favorites").getArray())
    {
      for (const auto& v : *arr)
        favorites_.insert(v.toString());
    }
  }

  rescan_all();
  return true;
}
} // namespace namevo::plugin
