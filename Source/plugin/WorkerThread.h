#pragma once

#include <atomic>
#include <condition_variable>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

#include <namturbo/model.h>

#include "core/IrConvolver.h"
#include "core/PhaseAligner.h"

namespace namevo::plugin
{
struct LoadedNamResult
{
  int path = 0;
  int slot = 0;
  std::string file_path;
  std::shared_ptr<const namturbo::Model> model;
  std::optional<double> fallback_loudness_lufs;
  std::string error;
  bool unsupported_arch = false;
};

struct LoadedIrResult
{
  int path = 0;
  int slot = 0;
  std::string file_path;
  std::shared_ptr<const core::IrConvolver::PreparedIr> prepared_ir;
  std::vector<float> resampled_samples; // retained for instant offline IR-to-IR phase align
  std::string error;
};

// Dedicated background worker thread for all heavy/blocking operations:
// .nam loading, offline LUFS calibration, .wav IR loading/resampling/FFT,
// phase cross-correlation analysis, and library folder scanning.
class WorkerThread
{
public:
  WorkerThread();
  ~WorkerThread();

  WorkerThread(const WorkerThread&) = delete;
  WorkerThread& operator=(const WorkerThread&) = delete;

  void enqueue_load_nam(int path, int slot, std::string file_path,
                        std::function<void(LoadedNamResult)> on_done);

  void enqueue_load_ir(int path, int slot, std::string file_path, double host_sample_rate,
                       std::function<void(LoadedIrResult)> on_done);

  void enqueue_phase_analysis(std::vector<float> a, std::vector<float> b,
                              double sample_rate, float max_lag_ms, bool band_limit,
                              std::function<void(core::AlignmentResult)> on_done);

  void enqueue_task(std::function<void()> fn);

  void stop();

private:
  void run_loop();

  std::mutex queue_mutex_;
  std::condition_variable cv_;
  std::deque<std::function<void()>> jobs_;
  bool stopping_ = false;
  std::thread thread_;

  // Worker-thread-only caches (avoid redundant disk I/O and offline LUFS probes).
  std::map<std::string, std::shared_ptr<const namturbo::Model>> model_cache_;
  std::map<std::string, double> lufs_cache_;
};
} // namespace namevo::plugin
