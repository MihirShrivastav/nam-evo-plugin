#include "plugin/WorkerThread.h"

#include <namturbo/error.h>

#include "core/Calibration.h"
#include "core/WavLoader.h"

namespace namevo::plugin
{
WorkerThread::WorkerThread()
{
  thread_ = std::thread([this] { run_loop(); });
}

WorkerThread::~WorkerThread()
{
  stop();
}

void WorkerThread::stop()
{
  {
    std::lock_guard<std::mutex> lock(queue_mutex_);
    if (stopping_)
      return;
    stopping_ = true;
  }
  cv_.notify_all();
  if (thread_.joinable())
    thread_.join();
}

void WorkerThread::enqueue_task(std::function<void()> fn)
{
  if (!fn)
    return;
  {
    std::lock_guard<std::mutex> lock(queue_mutex_);
    if (stopping_)
      return;
    jobs_.push_back(std::move(fn));
  }
  cv_.notify_one();
}

void WorkerThread::enqueue_load_nam(int path, int slot, std::string file_path,
                                    std::function<void(LoadedNamResult)> on_done)
{
  enqueue_task([this, path, slot, fp = std::move(file_path), cb = std::move(on_done)]() mutable
  {
    LoadedNamResult res{};
    res.path = path;
    res.slot = slot;
    res.file_path = fp;

    try
    {
      auto it = model_cache_.find(fp);
      if (it != model_cache_.end())
      {
        res.model = it->second;
      }
      else
      {
        res.model = namturbo::Model::load(fp);
        if (res.model)
          model_cache_[fp] = res.model;
      }

      if (res.model && !res.model->info().loudness_db.has_value())
      {
        auto lit = lufs_cache_.find(fp);
        if (lit != lufs_cache_.end())
        {
          res.fallback_loudness_lufs = lit->second;
        }
        else if (auto measured = core::Calibration::measure_model_loudness_lufs(res.model, namturbo::Variant::Lite))
        {
          lufs_cache_[fp] = *measured;
          res.fallback_loudness_lufs = *measured;
        }
      }
    }
    catch (const namturbo::Error& e)
    {
      res.error = e.what();
      res.unsupported_arch = (e.code() == namturbo::ErrorCode::NotA2 ||
                              e.code() == namturbo::ErrorCode::UnsupportedShape);
    }
    catch (const std::exception& e)
    {
      res.error = e.what();
    }

    if (cb)
      cb(std::move(res));
  });
}

void WorkerThread::enqueue_load_ir(int path, int slot, std::string file_path, double host_sample_rate,
                                   std::function<void(LoadedIrResult)> on_done)
{
  enqueue_task([path, slot, fp = std::move(file_path), host_sample_rate, cb = std::move(on_done)]() mutable
  {
    LoadedIrResult res{};
    res.path = path;
    res.slot = slot;
    res.file_path = fp;

    auto wav = core::load_wav_file(fp);
    if (!wav.ok())
    {
      res.error = wav.error.empty() ? "failed to load IR WAV" : wav.error;
    }
    else
    {
      res.resampled_samples = core::resample_ir(wav.left, wav.sample_rate, host_sample_rate);
      if (res.resampled_samples.empty())
        res.error = "empty resampled IR";
      else
        res.prepared_ir = core::IrConvolver::prepare_ir(res.resampled_samples.data(), res.resampled_samples.size());
    }

    if (cb)
      cb(std::move(res));
  });
}

void WorkerThread::enqueue_phase_analysis(std::vector<float> a, std::vector<float> b,
                                          double sample_rate, float max_lag_ms, bool band_limit,
                                          std::function<void(core::AlignmentResult)> on_done)
{
  enqueue_task([va = std::move(a), vb = std::move(b), sample_rate, max_lag_ms, band_limit,
                cb = std::move(on_done)]() mutable
  {
    const int n = static_cast<int>(std::min(va.size(), vb.size()));
    const auto res = core::PhaseAligner::analyze_pair(va.data(), vb.data(), n, sample_rate, max_lag_ms, band_limit);
    if (cb)
      cb(res);
  });
}

void WorkerThread::run_loop()
{
  while (true)
  {
    std::function<void()> job;
    {
      std::unique_lock<std::mutex> lock(queue_mutex_);
      cv_.wait(lock, [this] { return stopping_ || !jobs_.empty(); });
      if (stopping_ && jobs_.empty())
        return;
      job = std::move(jobs_.front());
      jobs_.pop_front();
    }
    if (job)
      job();
  }
}
} // namespace namevo::plugin
