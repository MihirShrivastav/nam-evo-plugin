#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

#include <namturbo/namturbo.h>

#include "core/RigEngine.h"
#include "core/Version.h"

namespace
{
int g_failures = 0;

void check(bool cond, const char* msg)
{
  if (!cond)
  {
    std::fprintf(stderr, "FAIL: %s\n", msg);
    ++g_failures;
  }
}

void test_version_and_runtime_linkage()
{
  const auto v = namturbo::version();
  check(v.major == 1 && v.minor >= 2, "namturbo runtime version is >= 1.2.0");
  check(std::strcmp(namevo::core::runtime_version_string(), namturbo::version_string()) == 0,
        "runtime_version_string matches namturbo::version_string");
}

void test_engine_passthrough()
{
  namevo::core::RigEngine engine;
  engine.prepare(48000.0, 128);
  check(engine.sample_rate() == 48000.0, "sample_rate stored");
  check(engine.max_block_size() == 128, "max_block_size stored");
  check(engine.latency_samples() == 0, "M0 pass-through has 0 latency");

  std::vector<float> in_l(128), in_r(128), out_l(128, 0.0f), out_r(128, 0.0f);
  for (int i = 0; i < 128; ++i)
  {
    in_l[static_cast<size_t>(i)] = std::sin(0.1f * static_cast<float>(i));
    in_r[static_cast<size_t>(i)] = std::cos(0.1f * static_cast<float>(i));
  }

  engine.process(in_l.data(), in_r.data(), out_l.data(), out_r.data(), 128);

  bool exact = true;
  for (int i = 0; i < 128; ++i)
  {
    const auto idx = static_cast<size_t>(i);
    if (out_l[idx] != in_l[idx] || out_r[idx] != in_r[idx])
    {
      exact = false;
      break;
    }
  }
  check(exact, "stereo pass-through preserves samples bit-for-bit");
}
} // namespace

int main()
{
  test_version_and_runtime_linkage();
  test_engine_passthrough();

  if (g_failures > 0)
  {
    std::fprintf(stderr, "%d test(s) failed\n", g_failures);
    return 1;
  }

  std::printf("nam_evo_core_tests: ALL PASSED (namturbo %s)\n",
              namevo::core::runtime_version_string());
  return 0;
}
