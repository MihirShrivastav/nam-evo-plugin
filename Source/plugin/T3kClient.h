#pragma once

#include <atomic>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

#include <juce_core/juce_core.h>
#include <juce_graphics/juce_graphics.h>

namespace namevo::plugin
{
enum class T3kSort
{
  Trending = 0,
  Latest = 1,
  Favorites = 2,
  MostDownloaded = 3
};

enum class T3kGearFilter
{
  All = 0,
  AmpCab = 1,
  AmpHead = 2,
  Cabinet = 3,
  Pedal = 4,
  Outboard = 5
};

struct T3kQuery
{
  juce::String search;
  T3kSort sort = T3kSort::Trending;
  T3kGearFilter gear = T3kGearFilter::All;
  bool ir_only = false; // false = NAM A2 (architecture=2), true = IR cabinets
  int page = 1;
  int page_size = 12;
};

struct T3kToneCard
{
  int id = 0;
  juce::String title;
  juce::String creator;
  juce::String gear_label;
  juce::String platform_label; // "NAM" or "IR"
  juce::String license;
  juce::String description;
  juce::String url;
  juce::String thumbnail_url;
  juce::String age_label;
  int downloads = 0;
  int models_count = 0;
  bool is_a2 = true;
  bool favorited = false;
  float similarity = -1.0f;         // >= 0.0 when returned by Tone2Vec similarity search
  int matched_model_id = 0;         // specific matched model ID from /api/v1/models/similar
  juce::String matched_model_name;
  juce::String matched_model_url;
};

struct T3kModelItem
{
  int id = 0;
  int tone_id = 0;
  juce::String name;
  juce::String model_url;
  juce::String file_ext; // ".nam" or ".wav"
  bool cached_locally = false;
};

struct T3kPackMeta
{
  juce::String title;
  juce::String creator;
  juce::String gear;
};

struct T3kSearchResult
{
  bool ok = false;
  juce::String error;
  int page = 1;
  int total_pages = 1;
  std::vector<T3kToneCard> tones;
};

struct T3kModelsResult
{
  bool ok = false;
  int tone_id = 0;
  juce::String error;
  std::vector<T3kModelItem> models;
};

// Thread-safe TONE3000 API v1 client:
// - OAuth 2.0 + PKCE (S256) browser sign-in via local 127.0.0.1 loopback listener
// - Async HTTPS REST queries (/api/v1/tones, /api/v1/models?architecture=2)
// - Disk-cached thumbnails (%APPDATA%/NAM Evo/T3KCache/thumbs/) & models (%APPDATA%/NAM Evo/T3KCache/)
// - Never blocks the audio thread or message thread.
class T3kClient
{
public:
  static constexpr const char* kApiBase = "https://www.tone3000.com/api/v1";
  static constexpr const char* kDefaultClientId = "t3k_pub_PNufUQF_L-ZsHGu32zs-jJ2HZFaCP6Lk";

  T3kClient();
  ~T3kClient();

  void load_persisted_state();
  void save_auth_state() const;

  // Publishable client_id (t3k_pub_...) from tone3000.com -> Settings -> API Keys.
  void set_client_id(const juce::String& client_id);
  [[nodiscard]] juce::String client_id() const;
  [[nodiscard]] bool has_client_id() const;

  // Auth status.
  [[nodiscard]] bool is_signed_in() const;
  [[nodiscard]] bool is_signing_in() const noexcept { return signing_in_.load(std::memory_order_relaxed); }
  [[nodiscard]] juce::String username() const;
  [[nodiscard]] juce::String last_status() const;

  // Starts OAuth 2.0 PKCE loopback login in the user's default browser.
  void start_oauth_login(std::function<void(bool ok, const juce::String& message)> on_done);
  void sign_out();

  // Async API operations (callbacks invoked on background thread; caller posts to message thread or sets dirty flag).
  void search_tones_async(const T3kQuery& query, std::function<void(T3kSearchResult)> on_done);
  void fetch_models_async(int tone_id, bool ir_only, std::function<void(T3kModelsResult)> on_done);
  void fetch_tone_detail_async(int tone_id, std::function<void(bool ok, const juce::String& description, const juce::String& url)> on_done);
  void toggle_favorite_async(int tone_id, bool favorite, std::function<void(bool ok, bool is_favorited, const juce::String& error)> on_done);
  void download_model_async(const T3kModelItem& model,
                            std::function<void(bool ok, const juce::File& local_file, const juce::String& error)> on_done);

  // Tone2Vec audio-similarity search (requires signed-in TONE3000 account).
  // `mono_samples` must be 2..60 seconds at `sample_rate`; automatically resampled to 48 kHz 24-bit mono WAV.
  void search_by_audio_async(std::vector<float> mono_samples,
                             double sample_rate,
                             T3kGearFilter gear,
                             int limit,
                             std::function<void(T3kSearchResult)> on_done);
  void search_similar_to_model_async(int model_id,
                                     T3kGearFilter gear,
                                     int limit,
                                     std::function<void(T3kSearchResult)> on_done);

  // Encodes mono float samples to a mono 48 kHz 24-bit PCM WAV byte buffer (clamped to <= 60 s).
  // Returns empty block if duration < 2.0 s or samples are empty.
  static juce::MemoryBlock encode_mono_48k_24bit_wav(const std::vector<float>& mono_samples, double sample_rate);

  // Async thumbnail fetcher + in-memory juce::Image cache.
  void request_thumbnail_async(int tone_id, const juce::String& url, std::function<void()> on_ready);
  [[nodiscard]] juce::Image get_cached_thumbnail(int tone_id) const;

  // Local cache helpers.
  static juce::File cache_root_dir();
  static juce::File cached_model_file(int tone_id, const juce::String& name, const juce::String& ext);
  [[nodiscard]] std::vector<T3kModelItem> cached_pack_models(int tone_id) const;
  void save_pack_meta(int tone_id, const juce::String& title, const juce::String& creator, const juce::String& gear = {});
  [[nodiscard]] T3kPackMeta cached_pack_meta(int tone_id) const;

private:
  void enqueue(std::function<void()> job);
  void enqueue_thumb(std::function<void()> job);
  void worker_loop();
  void thumb_worker_loop();
  bool refresh_token_locked();
  juce::String http_get_json(const juce::String& url, const juce::String& bearer, int& out_status) const;
  juce::String http_post_json(const juce::String& url, const juce::String& bearer, const juce::String& json_body, int& out_status) const;
  bool http_put_bytes(const juce::String& url, const juce::String& extra_headers, const juce::MemoryBlock& data, int& out_status) const;
  juce::String ensure_valid_bearer();
  static T3kSearchResult parse_similar_response(const juce::String& body);

  mutable std::mutex mutex_;
  juce::String client_id_;
  juce::String access_token_;
  juce::String refresh_token_;
  juce::String username_;
  juce::String last_status_;
  juce::int64 token_expires_at_ms_ = 0;

  std::map<int, juce::Image> thumb_cache_;
  std::map<int, bool> thumb_inflight_;
  mutable std::map<int, T3kPackMeta> pack_meta_cache_;

  std::atomic<bool> signing_in_{false};
  std::atomic<bool> stop_flag_{false};

  std::mutex queue_mutex_;
  std::condition_variable queue_cv_;
  std::vector<std::function<void()>> queue_;
  std::thread worker_;

  std::mutex thumb_queue_mutex_;
  std::condition_variable thumb_queue_cv_;
  std::vector<std::function<void()>> thumb_queue_;
  std::thread thumb_worker_;

  std::thread oauth_thread_;
};
} // namespace namevo::plugin
