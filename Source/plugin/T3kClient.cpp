#include "plugin/T3kClient.h"

#include "plugin/AssetLibrary.h"
#include "plugin/PresetManager.h"
#include "core/WavLoader.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>

namespace namevo::plugin
{
namespace
{
// Minimal pure-C++20 SHA-256 for OAuth 2.0 PKCE S256 code_challenge (zero external crypto deps).
std::array<uint8_t, 32> sha256_bytes(const std::string& input)
{
  static constexpr uint32_t k[64] = {
      0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
      0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
      0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
      0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
      0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
      0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
      0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
      0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};

  auto rotr = [](uint32_t x, uint32_t n) noexcept { return (x >> n) | (x << (32u - n)); };

  uint32_t h[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a,
                   0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};

  std::vector<uint8_t> msg(input.begin(), input.end());
  const uint64_t bit_len = static_cast<uint64_t>(msg.size()) * 8ULL;
  msg.push_back(0x80);
  while ((msg.size() % 64) != 56)
    msg.push_back(0x00);
  for (int i = 7; i >= 0; --i)
    msg.push_back(static_cast<uint8_t>((bit_len >> (i * 8)) & 0xFFu));

  for (std::size_t chunk = 0; chunk < msg.size(); chunk += 64)
  {
    uint32_t w[64]{};
    for (int i = 0; i < 16; ++i)
    {
      w[i] = (static_cast<uint32_t>(msg[chunk + static_cast<std::size_t>(i * 4)]) << 24) |
             (static_cast<uint32_t>(msg[chunk + static_cast<std::size_t>(i * 4 + 1)]) << 16) |
             (static_cast<uint32_t>(msg[chunk + static_cast<std::size_t>(i * 4 + 2)]) << 8) |
             static_cast<uint32_t>(msg[chunk + static_cast<std::size_t>(i * 4 + 3)]);
    }
    for (int i = 16; i < 64; ++i)
    {
      const uint32_t s0 = rotr(w[i - 15], 7) ^ rotr(w[i - 15], 18) ^ (w[i - 15] >> 3);
      const uint32_t s1 = rotr(w[i - 2], 17) ^ rotr(w[i - 2], 19) ^ (w[i - 2] >> 10);
      w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }

    uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4], f = h[5], g = h[6], hh = h[7];
    for (int i = 0; i < 64; ++i)
    {
      const uint32_t S1 = rotr(e, 6) ^ rotr(e, 11) ^ rotr(e, 25);
      const uint32_t ch = (e & f) ^ ((~e) & g);
      const uint32_t t1 = hh + S1 + ch + k[i] + w[i];
      const uint32_t S0 = rotr(a, 2) ^ rotr(a, 13) ^ rotr(a, 22);
      const uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
      const uint32_t t2 = S0 + maj;
      hh = g; g = f; f = e; e = d + t1; d = c; c = b; b = a; a = t1 + t2;
    }
    h[0] += a; h[1] += b; h[2] += c; h[3] += d;
    h[4] += e; h[5] += f; h[6] += g; h[7] += hh;
  }

  std::array<uint8_t, 32> out{};
  for (int i = 0; i < 8; ++i)
  {
    out[static_cast<std::size_t>(i * 4)]     = static_cast<uint8_t>((h[i] >> 24) & 0xFFu);
    out[static_cast<std::size_t>(i * 4 + 1)] = static_cast<uint8_t>((h[i] >> 16) & 0xFFu);
    out[static_cast<std::size_t>(i * 4 + 2)] = static_cast<uint8_t>((h[i] >> 8) & 0xFFu);
    out[static_cast<std::size_t>(i * 4 + 3)] = static_cast<uint8_t>(h[i] & 0xFFu);
  }
  return out;
}

juce::String base64url_encode(const uint8_t* data, std::size_t len)
{
  static constexpr char kTbl[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
  juce::String out;
  for (std::size_t i = 0; i < len; i += 3)
  {
    const uint32_t b0 = data[i];
    const uint32_t b1 = (i + 1 < len) ? data[i + 1] : 0u;
    const uint32_t b2 = (i + 2 < len) ? data[i + 2] : 0u;
    const uint32_t triple = (b0 << 16) | (b1 << 8) | b2;
    out += kTbl[(triple >> 18) & 0x3Fu];
    out += kTbl[(triple >> 12) & 0x3Fu];
    if (i + 1 < len) out += kTbl[(triple >> 6) & 0x3Fu];
    if (i + 2 < len) out += kTbl[triple & 0x3Fu];
  }
  return out;
}

juce::String random_pkce_verifier()
{
  std::array<uint8_t, 32> buf{};
  juce::Random rng;
  for (auto& b : buf)
    b = static_cast<uint8_t>(rng.nextInt(256));
  return base64url_encode(buf.data(), buf.size());
}

juce::String gear_param_for(T3kGearFilter g)
{
  switch (g)
  {
    case T3kGearFilter::AmpCab:   return "amp-cab";
    case T3kGearFilter::AmpHead:  return "amp";
    case T3kGearFilter::Cabinet:  return "cab";
    case T3kGearFilter::Pedal:    return "pedal";
    case T3kGearFilter::Outboard: return "outboard";
    default:                      return {};
  }
}

juce::String pretty_gear(const juce::String& raw)
{
  const auto l = raw.toLowerCase();
  if (l.contains("rig") || l.contains("full") || l.contains("amp-cab")) return "Amp + Cab";
  if (l.contains("amp")) return "Amp Head";
  if (l.contains("ir") || l.contains("cab")) return "Cabinet";
  if (l.contains("pedal")) return "Pedal";
  if (l.contains("outboard")) return "Outboard";
  if (l.contains("space")) return "Spaces";
  if (l.contains("exp")) return "Experimental";
  return raw.isNotEmpty() ? raw : "Amp";
}

juce::File auth_file()
{
  return AssetLibrary::default_app_data_dir().getChildFile("t3k_auth.json");
}

juce::String parse_query_param(const juce::String& req_line, const juce::String& key)
{
  const int q = req_line.indexOfChar('?');
  if (q < 0)
    return {};
  auto qs = req_line.substring(q + 1);
  const int sp = qs.indexOfChar(' ');
  if (sp >= 0)
    qs = qs.substring(0, sp);
  const auto parts = juce::StringArray::fromTokens(qs, "&", "");
  for (const auto& p : parts)
  {
    const int eq = p.indexOfChar('=');
    if (eq > 0 && p.substring(0, eq) == key)
      return juce::URL::removeEscapeChars(p.substring(eq + 1));
  }
  return {};
}
} // namespace

T3kClient::T3kClient()
    : client_id_(kDefaultClientId)
{
  worker_ = std::thread([this] { worker_loop(); });
  thumb_worker_ = std::thread([this] { thumb_worker_loop(); });
}

T3kClient::~T3kClient()
{
  stop_flag_.store(true, std::memory_order_release);
  queue_cv_.notify_all();
  thumb_queue_cv_.notify_all();
  if (worker_.joinable())
    worker_.join();
  if (thumb_worker_.joinable())
    thumb_worker_.join();
  if (oauth_thread_.joinable())
    oauth_thread_.join();
}

juce::File T3kClient::cache_root_dir()
{
  return AssetLibrary::default_app_data_dir().getChildFile("T3KCache");
}

juce::File T3kClient::cached_model_file(int tone_id, const juce::String& name, const juce::String& ext)
{
  const auto clean = PresetManager::sanitize_filename(name);
  const auto suffix = ext.startsWithChar('.') ? ext : ("." + ext);
  const auto fname = clean.endsWithIgnoreCase(suffix) ? clean : (clean + suffix);
  return cache_root_dir().getChildFile("tone_" + juce::String(tone_id)).getChildFile(fname);
}

void T3kClient::load_persisted_state()
{
  std::lock_guard<std::mutex> lock(mutex_);
  client_id_ = kDefaultClientId;
  if (const auto env_key = juce::SystemStats::getEnvironmentVariable("NAMEVO_T3K_CLIENT_ID", ""); env_key.isNotEmpty())
    client_id_ = env_key.trim();

  const auto f = auth_file();
  if (!f.existsAsFile())
    return;
  const auto parsed = juce::JSON::parse(f.loadFileAsString());
  if (const auto* o = parsed.getDynamicObject())
  {
    if (o->hasProperty("access_token"))
      access_token_ = o->getProperty("access_token").toString();
    if (o->hasProperty("refresh_token"))
      refresh_token_ = o->getProperty("refresh_token").toString();
    if (o->hasProperty("username"))
      username_ = o->getProperty("username").toString();
    if (o->hasProperty("expires_at_ms"))
      token_expires_at_ms_ = static_cast<juce::int64>(o->getProperty("expires_at_ms"));
  }
}

void T3kClient::save_auth_state() const
{
  juce::String json;
  {
    std::lock_guard<std::mutex> lock(mutex_);
    auto* o = new juce::DynamicObject();
    o->setProperty("client_id", client_id_);
    o->setProperty("access_token", access_token_);
    o->setProperty("refresh_token", refresh_token_);
    o->setProperty("username", username_);
    o->setProperty("expires_at_ms", token_expires_at_ms_);
    json = juce::JSON::toString(juce::var(o), false);
  }
  const auto f = auth_file();
  f.getParentDirectory().createDirectory();
  f.replaceWithText(json);
}

void T3kClient::set_client_id(const juce::String& cid)
{
  {
    std::lock_guard<std::mutex> lock(mutex_);
    client_id_ = cid.trim();
  }
  save_auth_state();
}

juce::String T3kClient::client_id() const
{
  std::lock_guard<std::mutex> lock(mutex_);
  return client_id_;
}

bool T3kClient::has_client_id() const
{
  std::lock_guard<std::mutex> lock(mutex_);
  return client_id_.isNotEmpty();
}

bool T3kClient::is_signed_in() const
{
  std::lock_guard<std::mutex> lock(mutex_);
  return access_token_.isNotEmpty();
}

juce::String T3kClient::username() const
{
  std::lock_guard<std::mutex> lock(mutex_);
  return username_.isNotEmpty() ? username_ : juce::String("T3K User");
}

juce::String T3kClient::last_status() const
{
  std::lock_guard<std::mutex> lock(mutex_);
  return last_status_;
}

void T3kClient::sign_out()
{
  {
    std::lock_guard<std::mutex> lock(mutex_);
    access_token_.clear();
    refresh_token_.clear();
    username_.clear();
    token_expires_at_ms_ = 0;
    last_status_ = "Signed out";
  }
  save_auth_state();
}

void T3kClient::enqueue(std::function<void()> job)
{
  {
    std::lock_guard<std::mutex> lock(queue_mutex_);
    queue_.push_back(std::move(job));
  }
  queue_cv_.notify_one();
}

void T3kClient::enqueue_thumb(std::function<void()> job)
{
  {
    std::lock_guard<std::mutex> lock(thumb_queue_mutex_);
    thumb_queue_.push_back(std::move(job));
  }
  thumb_queue_cv_.notify_one();
}

void T3kClient::worker_loop()
{
  while (!stop_flag_.load(std::memory_order_acquire))
  {
    std::function<void()> job;
    {
      std::unique_lock<std::mutex> lock(queue_mutex_);
      queue_cv_.wait(lock, [this] { return stop_flag_.load(std::memory_order_acquire) || !queue_.empty(); });
      if (stop_flag_.load(std::memory_order_acquire))
        break;
      job = std::move(queue_.front());
      queue_.erase(queue_.begin());
    }
    if (job)
      job();
  }
}

void T3kClient::thumb_worker_loop()
{
  while (!stop_flag_.load(std::memory_order_acquire))
  {
    std::function<void()> job;
    {
      std::unique_lock<std::mutex> lock(thumb_queue_mutex_);
      thumb_queue_cv_.wait(lock, [this] { return stop_flag_.load(std::memory_order_acquire) || !thumb_queue_.empty(); });
      if (stop_flag_.load(std::memory_order_acquire))
        break;
      job = std::move(thumb_queue_.front());
      thumb_queue_.erase(thumb_queue_.begin());
    }
    if (job)
      job();
  }
}

juce::String T3kClient::http_get_json(const juce::String& url_str, const juce::String& bearer, int& out_status) const
{
  out_status = 0;
  juce::String headers = "Accept: application/json\r\nUser-Agent: NAMEvo/0.2\r\n";
  if (bearer.isNotEmpty())
    headers += "Authorization: Bearer " + bearer + "\r\n";

  const juce::URL url(url_str);
  auto opts = juce::URL::InputStreamOptions(juce::URL::ParameterHandling::inAddress)
                  .withExtraHeaders(headers)
                  .withConnectionTimeoutMs(10000)
                  .withStatusCode(&out_status);
  if (auto stream = url.createInputStream(opts))
    return stream->readEntireStreamAsString();
  return {};
}

juce::String T3kClient::http_post_json(const juce::String& url_str,
                                       const juce::String& bearer,
                                       const juce::String& json_body,
                                       int& out_status) const
{
  out_status = 0;
  juce::String headers = "Accept: application/json\r\nContent-Type: application/json\r\nUser-Agent: NAMEvo/0.2\r\n";
  if (bearer.isNotEmpty())
    headers += "Authorization: Bearer " + bearer + "\r\n";

  const juce::URL url = juce::URL(url_str).withPOSTData(json_body);
  auto opts = juce::URL::InputStreamOptions(juce::URL::ParameterHandling::inPostData)
                  .withHttpRequestCmd("POST")
                  .withExtraHeaders(headers)
                  .withConnectionTimeoutMs(30000)
                  .withStatusCode(&out_status);
  if (auto stream = url.createInputStream(opts))
    return stream->readEntireStreamAsString();
  return {};
}

bool T3kClient::http_put_bytes(const juce::String& url_str,
                               const juce::String& extra_headers,
                               const juce::MemoryBlock& data,
                               int& out_status) const
{
  out_status = 0;
  // Use ParameterHandling::inAddress so JUCE preserves pre-signed query parameters (?X-Amz-Signature=...)
  // in the URL instead of moving them into the PUT body, and send only the exact signed headers.
  const juce::URL url = juce::URL(url_str).withPOSTData(data);
  auto opts = juce::URL::InputStreamOptions(juce::URL::ParameterHandling::inAddress)
                  .withHttpRequestCmd("PUT")
                  .withExtraHeaders(extra_headers)
                  .withConnectionTimeoutMs(30000)
                  .withStatusCode(&out_status);
  if (auto stream = url.createInputStream(opts))
  {
    (void)stream->readEntireStreamAsString();
    return out_status >= 200 && out_status < 300;
  }
  return false;
}

juce::String T3kClient::ensure_valid_bearer()
{
  std::lock_guard<std::mutex> lock(mutex_);
  if (access_token_.isEmpty())
    return {};
  const auto now = juce::Time::currentTimeMillis();
  if (token_expires_at_ms_ > 0 && now + 60000 > token_expires_at_ms_)
  {
    if (refresh_token_locked())
      save_auth_state();
  }
  return access_token_;
}

juce::MemoryBlock T3kClient::encode_mono_48k_24bit_wav(const std::vector<float>& mono_samples, double sample_rate)
{
  if (mono_samples.empty() || sample_rate <= 0.0)
    return {};

  // Resample to 48 kHz if needed (TONE3000 Tone2Vec requires mono, 48 kHz, 24-bit WAV, 2..60 seconds).
  std::vector<float> pcm48;
  if (std::abs(sample_rate - 48000.0) > 1.0)
    pcm48 = core::resample_ir(mono_samples, sample_rate, 48000.0);
  else
    pcm48 = mono_samples;

  constexpr std::size_t kMinSamples = 48000u * 2u;  // 2 seconds
  constexpr std::size_t kMaxSamples = 48000u * 60u; // 60 seconds
  if (pcm48.size() < kMinSamples)
    return {};
  if (pcm48.size() > kMaxSamples)
    pcm48.resize(kMaxSamples);

  const uint32_t num_samples = static_cast<uint32_t>(pcm48.size());
  const uint32_t data_bytes = num_samples * 3u;
  const uint32_t riff_size = 36u + data_bytes;

  juce::MemoryBlock out;
  out.setSize(44u + data_bytes, false);
  auto* dst = static_cast<uint8_t*>(out.getData());

  auto write_u16 = [](uint8_t* p, uint16_t v) {
    p[0] = static_cast<uint8_t>(v & 0xFFu);
    p[1] = static_cast<uint8_t>((v >> 8) & 0xFFu);
  };
  auto write_u32 = [](uint8_t* p, uint32_t v) {
    p[0] = static_cast<uint8_t>(v & 0xFFu);
    p[1] = static_cast<uint8_t>((v >> 8) & 0xFFu);
    p[2] = static_cast<uint8_t>((v >> 16) & 0xFFu);
    p[3] = static_cast<uint8_t>((v >> 24) & 0xFFu);
  };

  std::memcpy(dst + 0, "RIFF", 4);
  write_u32(dst + 4, riff_size);
  std::memcpy(dst + 8, "WAVE", 4);
  std::memcpy(dst + 12, "fmt ", 4);
  write_u32(dst + 16, 16u);          // PCM fmt chunk size
  write_u16(dst + 20, 1u);           // PCM format
  write_u16(dst + 22, 1u);           // mono
  write_u32(dst + 24, 48000u);       // 48 kHz
  write_u32(dst + 28, 48000u * 3u);  // byte rate
  write_u16(dst + 32, 3u);           // block align
  write_u16(dst + 34, 24u);          // 24 bits per sample
  std::memcpy(dst + 36, "data", 4);
  write_u32(dst + 40, data_bytes);

  uint8_t* p = dst + 44;
  for (uint32_t i = 0; i < num_samples; ++i)
  {
    const float clamped = std::clamp(pcm48[i], -1.0f, 1.0f);
    const int32_t q = static_cast<int32_t>(std::llround(static_cast<double>(clamped) * 8388607.0));
    const uint32_t u = static_cast<uint32_t>(q);
    p[0] = static_cast<uint8_t>(u & 0xFFu);
    p[1] = static_cast<uint8_t>((u >> 8) & 0xFFu);
    p[2] = static_cast<uint8_t>((u >> 16) & 0xFFu);
    p += 3;
  }
  return out;
}

T3kSearchResult T3kClient::parse_similar_response(const juce::String& body)
{
  T3kSearchResult res;
  res.page = 1;
  res.total_pages = 1;
  const auto parsed = juce::JSON::parse(body);
  const juce::Array<juce::var>* arr = nullptr;
  if (const auto* root = parsed.getDynamicObject(); root && root->hasProperty("data"))
    arr = root->getProperty("data").getArray();
  else
    arr = parsed.getArray();

  if (arr)
  {
    for (const auto& item : *arr)
    {
      const auto* entry = item.getDynamicObject();
      if (!entry)
        continue;
      const auto* tone = entry->getProperty("tone").getDynamicObject();
      const auto* model = entry->getProperty("model").getDynamicObject();
      if (!tone)
        continue;

      T3kToneCard card;
      card.id = static_cast<int>(tone->getProperty("id"));
      card.title = tone->getProperty("title").toString();
      if (card.title.isEmpty())
        card.title = tone->getProperty("name").toString();
      if (const auto* u = tone->getProperty("user").getDynamicObject())
        card.creator = u->getProperty("username").toString();
      card.gear_label = pretty_gear(tone->getProperty("gear").toString());
      card.platform_label = "NAM";
      card.is_a2 = true;
      card.license = tone->hasProperty("license") ? tone->getProperty("license").toString() : "T3K";
      card.description = tone->hasProperty("description") ? tone->getProperty("description").toString().trim() : "";
      card.url = tone->hasProperty("url") ? tone->getProperty("url").toString()
                                          : ("https://www.tone3000.com/tones/" + juce::String(card.id));
      card.favorited = (tone->hasProperty("is_favorite") && static_cast<bool>(tone->getProperty("is_favorite"))) ||
                       (tone->hasProperty("is_favorited") && static_cast<bool>(tone->getProperty("is_favorited")));
      card.downloads = static_cast<int>(tone->getProperty("downloads_count"));
      card.models_count = std::max(1, static_cast<int>(tone->getProperty("models_count")));
      if (tone->hasProperty("images"))
      {
        if (const auto* imgs = tone->getProperty("images").getArray(); imgs && !imgs->isEmpty())
          card.thumbnail_url = (*imgs)[0].toString();
      }
      if (entry->hasProperty("similarity"))
        card.similarity = static_cast<float>(static_cast<double>(entry->getProperty("similarity")));
      if (model)
      {
        card.matched_model_id = static_cast<int>(model->getProperty("id"));
        card.matched_model_name = model->getProperty("name").toString();
        card.matched_model_url = model->getProperty("model_url").toString();
      }
      res.tones.push_back(std::move(card));
    }
  }
  res.ok = true;
  return res;
}

void T3kClient::search_by_audio_async(std::vector<float> mono_samples,
                                      double sample_rate,
                                      T3kGearFilter gear,
                                      int limit,
                                      std::function<void(T3kSearchResult)> on_done)
{
  enqueue([this, samples = std::move(mono_samples), sample_rate, gear, limit, cb = std::move(on_done)]() mutable
  {
    T3kSearchResult res;
    const auto bearer = ensure_valid_bearer();
    if (bearer.isEmpty())
    {
      res.error = "Sign in to TONE3000 to use Search by Audio.";
      if (cb) cb(std::move(res));
      return;
    }

    const auto wav = encode_mono_48k_24bit_wav(samples, sample_rate);
    if (wav.getSize() == 0)
    {
      res.error = "Audio clip must be between 2 and 60 seconds long.";
      if (cb) cb(std::move(res));
      return;
    }

    // Step 1: Request pre-signed upload URL.
    auto* up_req = new juce::DynamicObject();
    up_req->setProperty("kind", "audio");
    up_req->setProperty("filename", "riff.wav");
    up_req->setProperty("size_bytes", static_cast<juce::int64>(wav.getSize()));
    int status = 0;
    const auto up_body = http_post_json(juce::String(kApiBase) + "/uploads",
                                        bearer,
                                        juce::JSON::toString(juce::var(up_req), false),
                                        status);
    if (up_body.isEmpty() || status >= 400)
    {
      res.error = "TONE3000 upload request failed (HTTP " + juce::String(status) + ").";
      if (cb) cb(std::move(res));
      return;
    }

    const auto up_json = juce::JSON::parse(up_body);
    const auto* up_obj = up_json.getDynamicObject();
    const juce::String upload_id = up_obj ? up_obj->getProperty("upload_id").toString() : juce::String();
    const juce::String upload_url = up_obj ? up_obj->getProperty("url").toString() : juce::String();
    if (upload_id.isEmpty() || upload_url.isEmpty())
    {
      res.error = "Invalid upload response from TONE3000.";
      if (cb) cb(std::move(res));
      return;
    }

    juce::String put_headers;
    if (const auto* hdrs = up_obj->getProperty("headers").getDynamicObject())
    {
      for (const auto& kv : hdrs->getProperties())
        put_headers += kv.name.toString() + ": " + kv.value.toString() + "\r\n";
    }

    // Step 2: PUT the 48 kHz 24-bit mono WAV bytes to the pre-signed URL.
    int put_status = 0;
    if (!http_put_bytes(upload_url, put_headers, wav, put_status))
    {
      res.error = "Audio upload failed (HTTP " + juce::String(put_status) + ").";
      if (cb) cb(std::move(res));
      return;
    }

    // Step 3: Embed audio with Tone2Vec.
    auto* audio_obj = new juce::DynamicObject();
    audio_obj->setProperty("upload_id", upload_id);
    auto* emb_req = new juce::DynamicObject();
    emb_req->setProperty("audio", juce::var(audio_obj));
    int emb_status = 0;
    const auto emb_body = http_post_json(juce::String(kApiBase) + "/embeddings",
                                         bearer,
                                         juce::JSON::toString(juce::var(emb_req), false),
                                         emb_status);
    if (emb_status == 422)
    {
      res.error = "Audio clip was too quiet or silent - record a louder guitar signal.";
      if (cb) cb(std::move(res));
      return;
    }
    if (emb_status == 503)
    {
      res.error = "TONE3000 Tone2Vec service is busy - please try again in a moment.";
      if (cb) cb(std::move(res));
      return;
    }
    if (emb_body.isEmpty() || emb_status >= 400)
    {
      res.error = "Tone2Vec embedding failed (HTTP " + juce::String(emb_status) + ").";
      if (cb) cb(std::move(res));
      return;
    }

    const auto emb_json = juce::JSON::parse(emb_body);
    const auto* emb_obj = emb_json.getDynamicObject();
    const juce::var vec = emb_obj ? emb_obj->getProperty("embedding") : juce::var();
    if (!vec.isArray() || vec.getArray()->isEmpty())
    {
      res.error = "Tone2Vec returned an empty embedding vector.";
      if (cb) cb(std::move(res));
      return;
    }

    // Step 4: Find similar NAM A2 models.
    auto* sim_req = new juce::DynamicObject();
    sim_req->setProperty("embedding", vec);
    sim_req->setProperty("limit", std::clamp(limit, 1, 25));
    const auto g = gear_param_for(gear);
    if (g.isNotEmpty())
    {
      juce::Array<juce::var> g_arr;
      g_arr.add(g);
      sim_req->setProperty("gear", juce::var(g_arr));
    }

    int sim_status = 0;
    const auto sim_body = http_post_json(juce::String(kApiBase) + "/models/similar",
                                         bearer,
                                         juce::JSON::toString(juce::var(sim_req), false),
                                         sim_status);
    if (sim_body.isEmpty() || sim_status >= 400)
    {
      res.error = "Similarity search failed (HTTP " + juce::String(sim_status) + ").";
      if (cb) cb(std::move(res));
      return;
    }

    res = parse_similar_response(sim_body);
    if (cb) cb(std::move(res));
  });
}

void T3kClient::search_similar_to_model_async(int model_id,
                                              T3kGearFilter gear,
                                              int limit,
                                              std::function<void(T3kSearchResult)> on_done)
{
  enqueue([this, model_id, gear, limit, cb = std::move(on_done)]() mutable
  {
    T3kSearchResult res;
    if (model_id <= 0)
    {
      res.error = "Invalid model ID for similarity search.";
      if (cb) cb(std::move(res));
      return;
    }
    const auto bearer = ensure_valid_bearer();
    if (bearer.isEmpty())
    {
      res.error = "Sign in to TONE3000 to find similar tones.";
      if (cb) cb(std::move(res));
      return;
    }

    auto* sim_req = new juce::DynamicObject();
    sim_req->setProperty("model_id", model_id);
    sim_req->setProperty("limit", std::clamp(limit, 1, 25));
    const auto g = gear_param_for(gear);
    if (g.isNotEmpty())
    {
      juce::Array<juce::var> g_arr;
      g_arr.add(g);
      sim_req->setProperty("gear", juce::var(g_arr));
    }

    int status = 0;
    const auto body = http_post_json(juce::String(kApiBase) + "/models/similar",
                                     bearer,
                                     juce::JSON::toString(juce::var(sim_req), false),
                                     status);
    if (status == 404)
    {
      res.error = "This model does not have a Tone2Vec embedding yet.";
      if (cb) cb(std::move(res));
      return;
    }
    if (body.isEmpty() || status >= 400)
    {
      res.error = "Similar tones query failed (HTTP " + juce::String(status) + ").";
      if (cb) cb(std::move(res));
      return;
    }

    res = parse_similar_response(body);
    if (cb) cb(std::move(res));
  });
}

bool T3kClient::refresh_token_locked()
{
  if (refresh_token_.isEmpty() || client_id_.isEmpty())
    return false;

  juce::URL token_url(juce::String(kApiBase) + "/oauth/token");
  token_url = token_url.withParameter("grant_type", "refresh_token")
                       .withParameter("client_id", client_id_)
                       .withParameter("refresh_token", refresh_token_);
  int status = 0;
  auto opts = juce::URL::InputStreamOptions(juce::URL::ParameterHandling::inPostData)
                  .withExtraHeaders("Accept: application/json\r\n")
                  .withConnectionTimeoutMs(10000)
                  .withStatusCode(&status);
  if (auto stream = token_url.createInputStream(opts))
  {
    const auto parsed = juce::JSON::parse(stream->readEntireStreamAsString());
    if (const auto* o = parsed.getDynamicObject(); o && o->hasProperty("access_token"))
    {
      access_token_ = o->getProperty("access_token").toString();
      if (o->hasProperty("refresh_token"))
        refresh_token_ = o->getProperty("refresh_token").toString();
      const juce::int64 exp_sec = o->hasProperty("expires_in") ? static_cast<juce::int64>(o->getProperty("expires_in")) : 3600;
      token_expires_at_ms_ = juce::Time::currentTimeMillis() + exp_sec * 1000;
      return true;
    }
  }
  return false;
}

void T3kClient::start_oauth_login(std::function<void(bool, const juce::String&)> on_done)
{
  const auto cid = client_id();
  if (cid.isEmpty())
  {
    if (on_done)
      on_done(false, "Enter your TONE3000 Publishable API Key (t3k_pub_...) first.");
    return;
  }
  if (signing_in_.exchange(true))
    return;

  if (oauth_thread_.joinable())
    oauth_thread_.join();

  oauth_thread_ = std::thread([this, cid, cb = std::move(on_done)]()
  {
    auto finish = [&](bool ok, const juce::String& msg)
    {
      {
        std::lock_guard<std::mutex> lock(mutex_);
        last_status_ = msg;
      }
      signing_in_.store(false);
      if (cb)
        cb(ok, msg);
    };

    // 1. Bind local 127.0.0.1 loopback HTTP listener.
    juce::StreamingSocket server;
    int port = 48321;
    bool bound = false;
    for (int p = 48321; p < 48340; ++p)
    {
      if (server.createListener(p, "127.0.0.1"))
      {
        port = p;
        bound = true;
        break;
      }
    }
    if (!bound)
    {
      finish(false, "Could not bind local OAuth callback port.");
      return;
    }

    const juce::String redirect_uri = "http://127.0.0.1:" + juce::String(port) + "/callback";
    const juce::String verifier = random_pkce_verifier();
    const auto digest = sha256_bytes(verifier.toStdString());
    const juce::String challenge = base64url_encode(digest.data(), digest.size());
    const juce::String state = random_pkce_verifier().substring(0, 16);

    const juce::String auth_url =
        juce::String(kApiBase) + "/oauth/authorize"
        "?client_id=" + juce::URL::addEscapeChars(cid, true) +
        "&redirect_uri=" + juce::URL::addEscapeChars(redirect_uri, true) +
        "&response_type=code"
        "&code_challenge=" + juce::URL::addEscapeChars(challenge, true) +
        "&code_challenge_method=S256"
        "&state=" + juce::URL::addEscapeChars(state, true);

    juce::URL(auth_url).launchInDefaultBrowser();

    // 2. Keep accepting connections up to 180s until we receive the real /callback?code=...
    //    (ignores Chrome speculative preconnects and /favicon.ico requests).
    juce::String code;
    juce::String ret_state;
    for (int ticks = 0; ticks < 720 && !stop_flag_.load(std::memory_order_acquire); ++ticks)
    {
      if (server.waitUntilReady(true, 250) != 1)
        continue;

      std::unique_ptr<juce::StreamingSocket> client(server.waitForNextConnection());
      if (!client)
        continue;

      if (client->waitUntilReady(true, 2000) != 1)
      {
        client->close();
        continue;
      }

      char buf[4096]{};
      const int n = client->read(buf, sizeof(buf) - 1, false);
      const juce::String req = (n > 0) ? juce::String::fromUTF8(buf, n) : juce::String{};
      const juce::String first_line = req.upToFirstOccurrenceOf("\r\n", false, false);
      const juce::String c = parse_query_param(first_line, "code");
      const juce::String st = parse_query_param(first_line, "state");

      if (c.isEmpty())
      {
        const char* no_content = "HTTP/1.1 204 No Content\r\nConnection: close\r\n\r\n";
        client->write(no_content, static_cast<int>(std::strlen(no_content)));
        client->close();
        continue;
      }

      code = c;
      ret_state = st;
      const char* html_ok =
          "HTTP/1.1 200 OK\r\nContent-Type: text/html; charset=utf-8\r\nConnection: close\r\n\r\n"
          "<html><body style='background:#0a0a0a;color:#f2f2f2;font-family:sans-serif;text-align:center;padding:60px'>"
          "<h2>Connected to NAM Evo</h2><p>You can close this tab and return to NAM Evo.</p></body></html>";
      client->write(html_ok, static_cast<int>(std::strlen(html_ok)));
      juce::Thread::sleep(50);
      client->close();
      break;
    }
    server.close();

    if (code.isEmpty() || ret_state != state)
    {
      finish(false, code.isEmpty() ? "Sign-in timed out or was cancelled." : "Invalid OAuth state mismatch.");
      return;
    }

    // 3. Exchange authorization code + PKCE verifier for access token.
    juce::URL token_url(juce::String(kApiBase) + "/oauth/token");
    token_url = token_url.withParameter("grant_type", "authorization_code")
                         .withParameter("client_id", cid)
                         .withParameter("code", code)
                         .withParameter("redirect_uri", redirect_uri)
                         .withParameter("code_verifier", verifier);
    int status = 0;
    auto opts = juce::URL::InputStreamOptions(juce::URL::ParameterHandling::inPostData)
                    .withExtraHeaders("Accept: application/json\r\n")
                    .withConnectionTimeoutMs(10000)
                    .withStatusCode(&status);
    auto stream = token_url.createInputStream(opts);
    if (!stream)
    {
      finish(false, "Token exchange failed (network error).");
      return;
    }
    const auto parsed = juce::JSON::parse(stream->readEntireStreamAsString());
    const auto* o = parsed.getDynamicObject();
    if (!o || !o->hasProperty("access_token"))
    {
      finish(false, "TONE3000 rejected token exchange (HTTP " + juce::String(status) + ").");
      return;
    }

    juce::String new_token;
    bool need_user_fetch = false;
    {
      std::lock_guard<std::mutex> lock(mutex_);
      access_token_ = o->getProperty("access_token").toString();
      new_token = access_token_;
      if (o->hasProperty("refresh_token"))
        refresh_token_ = o->getProperty("refresh_token").toString();
      if (o->hasProperty("user"))
      {
        if (const auto* u = o->getProperty("user").getDynamicObject())
          username_ = u->getProperty("username").toString();
      }
      need_user_fetch = username_.isEmpty();
      const juce::int64 exp_sec = o->hasProperty("expires_in") ? static_cast<juce::int64>(o->getProperty("expires_in")) : 3600;
      token_expires_at_ms_ = juce::Time::currentTimeMillis() + exp_sec * 1000;
    }

    if (need_user_fetch && new_token.isNotEmpty())
    {
      int u_status = 0;
      const auto u_body = http_get_json(juce::String(kApiBase) + "/user", new_token, u_status);
      if (u_status >= 200 && u_status < 300 && u_body.isNotEmpty())
      {
        const auto u_parsed = juce::JSON::parse(u_body);
        if (const auto* uo = u_parsed.getDynamicObject())
        {
          juce::String uname = uo->getProperty("username").toString();
          if (uname.isEmpty() && uo->hasProperty("data"))
          {
            if (const auto* du = uo->getProperty("data").getDynamicObject())
              uname = du->getProperty("username").toString();
          }
          if (uname.isNotEmpty())
          {
            std::lock_guard<std::mutex> lock(mutex_);
            username_ = uname;
          }
        }
      }
    }
    save_auth_state();
    finish(true, "Signed in to TONE3000");
  });
}

void T3kClient::search_tones_async(const T3kQuery& query, std::function<void(T3kSearchResult)> on_done)
{
  enqueue([this, query, cb = std::move(on_done)]()
  {
    T3kSearchResult res;
    res.page = std::max(1, query.page);

    juce::String bearer;
    bool need_user_fetch = false;
    {
      std::lock_guard<std::mutex> lock(mutex_);
      if (token_expires_at_ms_ > 0 && juce::Time::currentTimeMillis() > token_expires_at_ms_ - 30000)
        refresh_token_locked();
      bearer = access_token_;
      need_user_fetch = bearer.isNotEmpty() && username_.isEmpty();
    }

    if (need_user_fetch)
    {
      int u_status = 0;
      const auto u_body = http_get_json(juce::String(kApiBase) + "/user", bearer, u_status);
      if (u_status >= 200 && u_status < 300 && u_body.isNotEmpty())
      {
        const auto u_parsed = juce::JSON::parse(u_body);
        if (const auto* uo = u_parsed.getDynamicObject())
        {
          juce::String uname = uo->getProperty("username").toString();
          if (uname.isEmpty() && uo->hasProperty("data"))
          {
            if (const auto* du = uo->getProperty("data").getDynamicObject())
              uname = du->getProperty("username").toString();
          }
          if (uname.isNotEmpty())
          {
            {
              std::lock_guard<std::mutex> lock(mutex_);
              username_ = uname;
            }
            save_auth_state();
          }
        }
      }
    }

    const bool has_search = query.search.trim().isNotEmpty();
    const int page_size = std::clamp(query.page_size, 4, 24);

    juce::String url = juce::String(kApiBase);
    if (query.sort == T3kSort::Favorites)
    {
      url += "/tones/favorited?page=" + juce::String(res.page) +
             "&page_size=" + juce::String(page_size);
      if (query.ir_only)
        url += "&format=ir&formats=ir&platform=ir";
      else
        url += "&format=nam&formats=nam&architecture=2";
      if (has_search)
        url += "&query=" + juce::URL::addEscapeChars(query.search.trim(), true);
    }
    else
    {
      // Always use /tones/search so Trending, Latest, IR, Gear, and Search all support true multi-page pagination.
      url += "/tones/search?page=" + juce::String(res.page) +
             "&page_size=" + juce::String(page_size);
      if (query.ir_only)
        url += "&format=ir&formats=ir&platform=ir";
      else
        url += "&format=nam&formats=nam&architecture=2";

      if (has_search)
        url += "&query=" + juce::URL::addEscapeChars(query.search.trim(), true);

      if (query.sort == T3kSort::Latest)
        url += "&sort=newest";
      else if (query.sort == T3kSort::MostDownloaded)
        url += "&sort=downloads-all-time";
      else if (has_search)
        url += "&sort=best-match";
      else
        url += "&sort=trending";
    }

    const auto gp = gear_param_for(query.gear);
    if (gp.isNotEmpty() && !query.ir_only)
      url += "&gears=" + gp;
    else if (query.ir_only && !has_search && query.sort != T3kSort::Favorites)
      url += "&gears=cab,spaces";

    int status = 0;
    const auto body = http_get_json(url, bearer, status);
    if (body.isEmpty() || status >= 400)
    {
      res.ok = false;
      res.error = (status == 401) ? "Session expired - please sign in again."
                                  : ("TONE3000 request failed (HTTP " + juce::String(status) + ")");
      if (cb) cb(std::move(res));
      return;
    }

    const auto parsed = juce::JSON::parse(body);
    const juce::Array<juce::var>* arr = nullptr;
    bool parsed_total_pages = false;
    auto read_pagination = [&](const juce::DynamicObject* obj)
    {
      if (!obj) return;
      for (const char* k : {"total_pages", "totalPages", "last_page", "pages"})
      {
        if (obj->hasProperty(k))
        {
          const int tp = static_cast<int>(obj->getProperty(k));
          if (tp > 0) { res.total_pages = tp; parsed_total_pages = true; return; }
        }
      }
      for (const char* k : {"total", "total_count", "totalCount", "count"})
      {
        if (obj->hasProperty(k))
        {
          const int tot = static_cast<int>(obj->getProperty(k));
          if (tot > 0)
          {
            res.total_pages = std::max(1, (tot + page_size - 1) / page_size);
            parsed_total_pages = true;
            return;
          }
        }
      }
      if ((obj->hasProperty("has_more") && static_cast<bool>(obj->getProperty("has_more"))) ||
          (obj->hasProperty("hasMore") && static_cast<bool>(obj->getProperty("hasMore"))) ||
          (obj->hasProperty("next_page") && !obj->getProperty("next_page").isVoid()))
      {
        res.total_pages = std::max(res.total_pages, res.page + 1);
        parsed_total_pages = true;
      }
    };

    if (const auto* root = parsed.getDynamicObject())
    {
      if (root->hasProperty("data")) arr = root->getProperty("data").getArray();
      else if (root->hasProperty("tones")) arr = root->getProperty("tones").getArray();
      read_pagination(root);
      if (!parsed_total_pages && root->hasProperty("pagination"))
        read_pagination(root->getProperty("pagination").getDynamicObject());
      if (!parsed_total_pages && root->hasProperty("meta"))
        read_pagination(root->getProperty("meta").getDynamicObject());
    }
    else
    {
      arr = parsed.getArray();
    }

    if (arr && !parsed_total_pages && arr->size() >= page_size)
      res.total_pages = std::max(res.total_pages, res.page + 1);
    res.total_pages = std::max(res.total_pages, res.page);

    if (arr)
    {
      for (const auto& item : *arr)
      {
        const auto* o = item.getDynamicObject();
        if (!o) continue;
        T3kToneCard card;
        card.id = static_cast<int>(o->getProperty("id"));
        card.title = o->getProperty("title").toString();
        if (card.title.isEmpty()) card.title = o->getProperty("name").toString();
        if (const auto* u = o->getProperty("user").getDynamicObject())
          card.creator = u->getProperty("username").toString();
        else if (o->hasProperty("username"))
          card.creator = o->getProperty("username").toString();
        card.gear_label = pretty_gear(o->getProperty("gear").toString());
        juce::String raw_fmt = o->getProperty("format").toString().toLowerCase();
        if (raw_fmt.isEmpty())
          raw_fmt = o->getProperty("platform").toString().toLowerCase();
        const bool item_is_ir = raw_fmt.contains("ir") ||
                                o->getProperty("gear").toString().equalsIgnoreCase("ir");
        card.platform_label = item_is_ir ? "IR" : (raw_fmt.isNotEmpty() ? raw_fmt.toUpperCase() : (query.ir_only ? "IR" : "NAM"));
        card.is_a2 = !item_is_ir;
        if (o->hasProperty("architecture"))
          card.is_a2 = (static_cast<int>(o->getProperty("architecture")) == 2);
        // Never leak NAM tones into IR browser or IR tones into NAM browser if the API returns mixed items.
        if (raw_fmt.isNotEmpty())
        {
          if (query.ir_only && !item_is_ir)
            continue;
          if (!query.ir_only && item_is_ir)
            continue;
        }
        card.license = o->hasProperty("license") ? o->getProperty("license").toString() : "T3K";
        card.description = o->hasProperty("description") ? o->getProperty("description").toString().trim() : "";
        card.url = o->hasProperty("url") ? o->getProperty("url").toString() : ("https://www.tone3000.com/tones/" + juce::String(card.id));
        card.favorited = (query.sort == T3kSort::Favorites) ||
                         (o->hasProperty("is_favorited") && static_cast<bool>(o->getProperty("is_favorited"))) ||
                         (o->hasProperty("favorited") && static_cast<bool>(o->getProperty("favorited")));
        card.downloads = static_cast<int>(o->getProperty("downloads_count"));
        if (card.downloads == 0) card.downloads = static_cast<int>(o->getProperty("downloads"));
        card.models_count = static_cast<int>(o->getProperty("models_count"));
        if (card.models_count <= 0) card.models_count = 1;
        if (o->hasProperty("images"))
        {
          if (const auto* imgs = o->getProperty("images").getArray(); imgs && !imgs->isEmpty())
            card.thumbnail_url = (*imgs)[0].toString();
        }
        if (card.thumbnail_url.isEmpty() && o->hasProperty("image_url"))
          card.thumbnail_url = o->getProperty("image_url").toString();
        if (card.thumbnail_url.isEmpty() && o->hasProperty("thumbnail_url"))
          card.thumbnail_url = o->getProperty("thumbnail_url").toString();
        res.tones.push_back(std::move(card));
      }
    }

    res.ok = true;
    if (cb) cb(std::move(res));
  });
}

void T3kClient::fetch_models_async(int tone_id, bool ir_only, std::function<void(T3kModelsResult)> on_done)
{
  enqueue([this, tone_id, ir_only, cb = std::move(on_done)]()
  {
    T3kModelsResult res;
    res.tone_id = tone_id;

    juce::String bearer;
    {
      std::lock_guard<std::mutex> lock(mutex_);
      bearer = access_token_;
    }

    juce::String url = juce::String(kApiBase) + "/models?tone_id=" + juce::String(tone_id) + "&page_size=50";
    if (!ir_only)
      url += "&architecture=2";

    int status = 0;
    const auto body = http_get_json(url, bearer, status);
    if (body.isEmpty() || status >= 400)
    {
      res.ok = false;
      res.error = "Failed to fetch models (HTTP " + juce::String(status) + ")";
      if (cb) cb(std::move(res));
      return;
    }

    const auto parsed = juce::JSON::parse(body);
    const juce::Array<juce::var>* arr = nullptr;
    if (const auto* root = parsed.getDynamicObject(); root && root->hasProperty("data"))
      arr = root->getProperty("data").getArray();
    else
      arr = parsed.getArray();

    if (arr)
    {
      for (const auto& item : *arr)
      {
        const auto* o = item.getDynamicObject();
        if (!o) continue;
        T3kModelItem m;
        m.id = static_cast<int>(o->getProperty("id"));
        m.tone_id = tone_id;
        m.name = o->getProperty("name").toString();
        if (m.name.isEmpty()) m.name = "Capture_" + juce::String(m.id);
        m.model_url = o->getProperty("model_url").toString();
        const bool url_is_wav = m.model_url.containsIgnoreCase(".wav");
        const bool url_is_nam = m.model_url.containsIgnoreCase(".nam");
        // Strictly enforce block-kind compatibility: never load .nam into IR or .wav into NAM.
        if (ir_only && url_is_nam)
          continue;
        if (!ir_only && url_is_wav)
          continue;
        m.file_ext = (url_is_wav || ir_only) ? ".wav" : ".nam";
        m.cached_locally = cached_model_file(tone_id, m.name, m.file_ext).existsAsFile();
        if (m.model_url.isNotEmpty())
          res.models.push_back(std::move(m));
      }
    }

    if (!res.models.empty())
    {
      juce::Array<juce::var> pack_arr;
      for (const auto& m : res.models)
      {
        auto* mo = new juce::DynamicObject();
        mo->setProperty("id", m.id);
        mo->setProperty("name", m.name);
        mo->setProperty("model_url", m.model_url);
        mo->setProperty("file_ext", m.file_ext);
        pack_arr.add(juce::var(mo));
      }
      const auto pack_file = cache_root_dir().getChildFile("tone_" + juce::String(tone_id)).getChildFile("pack.json");
      pack_file.getParentDirectory().createDirectory();
      pack_file.replaceWithText(juce::JSON::toString(juce::var(pack_arr), false));
    }

    res.ok = true;
    if (cb) cb(std::move(res));
  });
}

std::vector<T3kModelItem> T3kClient::cached_pack_models(int tone_id) const
{
  std::vector<T3kModelItem> out;
  if (tone_id <= 0)
    return out;
  const auto pack_file = cache_root_dir().getChildFile("tone_" + juce::String(tone_id)).getChildFile("pack.json");
  if (!pack_file.existsAsFile())
    return out;
  const auto parsed = juce::JSON::parse(pack_file.loadFileAsString());
  if (const auto* arr = parsed.getArray())
  {
    for (const auto& item : *arr)
    {
      if (const auto* o = item.getDynamicObject())
      {
        T3kModelItem m;
        m.id = static_cast<int>(o->getProperty("id"));
        m.tone_id = tone_id;
        m.name = o->getProperty("name").toString();
        m.model_url = o->getProperty("model_url").toString();
        m.file_ext = o->getProperty("file_ext").toString();
        if (m.file_ext.isEmpty()) m.file_ext = ".nam";
        m.cached_locally = cached_model_file(tone_id, m.name, m.file_ext).existsAsFile();
        if (m.model_url.isNotEmpty())
          out.push_back(std::move(m));
      }
    }
  }
  return out;
}

void T3kClient::save_pack_meta(int tone_id, const juce::String& title, const juce::String& creator, const juce::String& gear)
{
  if (tone_id <= 0)
    return;
  {
    std::lock_guard<std::mutex> lock(mutex_);
    pack_meta_cache_[tone_id] = {title, creator, gear};
  }
  auto* o = new juce::DynamicObject();
  o->setProperty("title", title);
  o->setProperty("creator", creator);
  o->setProperty("gear", gear);
  const auto f = cache_root_dir().getChildFile("tone_" + juce::String(tone_id)).getChildFile("meta.json");
  f.getParentDirectory().createDirectory();
  f.replaceWithText(juce::JSON::toString(juce::var(o), false));
}

T3kPackMeta T3kClient::cached_pack_meta(int tone_id) const
{
  if (tone_id <= 0)
    return {};
  {
    std::lock_guard<std::mutex> lock(mutex_);
    if (const auto it = pack_meta_cache_.find(tone_id); it != pack_meta_cache_.end())
      return it->second;
  }
  T3kPackMeta meta{};
  const auto f = cache_root_dir().getChildFile("tone_" + juce::String(tone_id)).getChildFile("meta.json");
  if (f.existsAsFile())
  {
    const auto parsed = juce::JSON::parse(f.loadFileAsString());
    if (const auto* o = parsed.getDynamicObject())
    {
      meta.title = o->getProperty("title").toString();
      meta.creator = o->getProperty("creator").toString();
      meta.gear = o->getProperty("gear").toString();
    }
  }
  {
    std::lock_guard<std::mutex> lock(mutex_);
    pack_meta_cache_[tone_id] = meta;
  }
  return meta;
}

void T3kClient::fetch_tone_detail_async(
    int tone_id,
    std::function<void(bool, const juce::String&, const juce::String&)> on_done)
{
  enqueue([this, tone_id, cb = std::move(on_done)]()
  {
    juce::String bearer;
    {
      std::lock_guard<std::mutex> lock(mutex_);
      bearer = access_token_;
    }
    int status = 0;
    const auto body = http_get_json(juce::String(kApiBase) + "/tones/" + juce::String(tone_id), bearer, status);
    if (body.isEmpty() || status >= 400)
    {
      if (cb) cb(false, {}, {});
      return;
    }
    const auto parsed = juce::JSON::parse(body);
    const auto* o = parsed.getDynamicObject();
    if (o && o->hasProperty("data") && o->getProperty("data").getDynamicObject())
      o = o->getProperty("data").getDynamicObject();
    juce::String desc = o ? o->getProperty("description").toString().trim() : "";
    juce::String url = (o && o->hasProperty("url")) ? o->getProperty("url").toString()
                                                    : ("https://www.tone3000.com/tones/" + juce::String(tone_id));
    if (cb) cb(true, desc, url);
  });
}

void T3kClient::toggle_favorite_async(
    int tone_id,
    bool favorite,
    std::function<void(bool, bool, const juce::String&)> on_done)
{
  enqueue([this, tone_id, favorite, cb = std::move(on_done)]()
  {
    juce::String bearer;
    {
      std::lock_guard<std::mutex> lock(mutex_);
      if (token_expires_at_ms_ > 0 && juce::Time::currentTimeMillis() > token_expires_at_ms_ - 30000)
        refresh_token_locked();
      bearer = access_token_;
    }
    if (bearer.isEmpty())
    {
      if (cb) cb(false, !favorite, "Sign in to TONE3000 to favorite tones.");
      return;
    }

    const juce::String url_str = juce::String(kApiBase) + "/tones/" + juce::String(tone_id) + "/favorite";
    const juce::String headers = "Accept: application/json\r\nUser-Agent: NAMEvo/0.2\r\nAuthorization: Bearer " + bearer + "\r\n";
    int status = 0;
    juce::URL url(url_str);
    auto opts = juce::URL::InputStreamOptions(juce::URL::ParameterHandling::inAddress)
                    .withExtraHeaders(headers)
                    .withHttpRequestCmd(favorite ? "PUT" : "DELETE")
                    .withConnectionTimeoutMs(10000)
                    .withStatusCode(&status);
    auto stream = url.createInputStream(opts);
    const bool ok = (status >= 200 && status < 300) || (stream != nullptr && status == 0);
    if (cb)
      cb(ok, ok ? favorite : !favorite, ok ? juce::String{} : ("Favorite failed (HTTP " + juce::String(status) + ")"));
  });
}

void T3kClient::download_model_async(
    const T3kModelItem& model,
    std::function<void(bool, const juce::File&, const juce::String&)> on_done)
{
  enqueue([this, model, cb = std::move(on_done)]()
  {
    const auto dst = cached_model_file(model.tone_id, model.name, model.file_ext);
    if (dst.existsAsFile() && dst.getSize() > 64)
    {
      if (cb) cb(true, dst, {});
      return;
    }

    juce::String bearer;
    {
      std::lock_guard<std::mutex> lock(mutex_);
      bearer = access_token_;
    }

    juce::String headers = "User-Agent: NAMEvo/0.2\r\n";
    if (bearer.isNotEmpty())
      headers += "Authorization: Bearer " + bearer + "\r\n";

    int status = 0;
    auto opts = juce::URL::InputStreamOptions(juce::URL::ParameterHandling::inAddress)
                    .withExtraHeaders(headers)
                    .withConnectionTimeoutMs(15000)
                    .withStatusCode(&status);
    auto stream = juce::URL(model.model_url).createInputStream(opts);
    if (!stream || status >= 400)
    {
      if (cb) cb(false, {}, "Download failed (HTTP " + juce::String(status) + ")");
      return;
    }

    juce::MemoryBlock mb;
    stream->readIntoMemoryBlock(mb);
    if (mb.getSize() < 32)
    {
      if (cb) cb(false, {}, "Downloaded file was empty.");
      return;
    }

    dst.getParentDirectory().createDirectory();
    if (!dst.replaceWithData(mb.getData(), mb.getSize()))
    {
      if (cb) cb(false, {}, "Failed to write file to T3KCache.");
      return;
    }
    if (cb) cb(true, dst, {});
  });
}

void T3kClient::request_thumbnail_async(int tone_id, const juce::String& url, std::function<void()> on_ready)
{
  if (tone_id <= 0 || url.isEmpty())
    return;

  {
    std::lock_guard<std::mutex> lock(mutex_);
    if (thumb_cache_.count(tone_id) > 0 || thumb_inflight_[tone_id])
      return;
    thumb_inflight_[tone_id] = true;
  }

  enqueue_thumb([this, tone_id, url, cb = std::move(on_ready)]()
  {
    const auto thumb_file = cache_root_dir().getChildFile("thumbs").getChildFile(juce::String(tone_id) + ".img");
    juce::Image img;
    if (thumb_file.existsAsFile())
    {
      img = juce::ImageFileFormat::loadFrom(thumb_file);
    }
    else
    {
      auto opts = juce::URL::InputStreamOptions(juce::URL::ParameterHandling::inAddress)
                      .withConnectionTimeoutMs(8000);
      if (auto stream = juce::URL(url).createInputStream(opts))
      {
        juce::MemoryBlock mb;
        stream->readIntoMemoryBlock(mb);
        if (mb.getSize() > 32)
        {
          img = juce::ImageFileFormat::loadFrom(mb.getData(), mb.getSize());
          if (img.isValid())
          {
            thumb_file.getParentDirectory().createDirectory();
            thumb_file.replaceWithData(mb.getData(), mb.getSize());
          }
        }
      }
    }

    {
      std::lock_guard<std::mutex> lock(mutex_);
      thumb_inflight_.erase(tone_id);
      if (img.isValid())
        thumb_cache_[tone_id] = img;
    }
    if (img.isValid() && cb)
      cb();
  });
}

juce::Image T3kClient::get_cached_thumbnail(int tone_id) const
{
  std::lock_guard<std::mutex> lock(mutex_);
  const auto it = thumb_cache_.find(tone_id);
  return (it != thumb_cache_.end()) ? it->second : juce::Image{};
}
} // namespace namevo::plugin
