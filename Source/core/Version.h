#pragma once

#include <namturbo/version.h>

namespace namevo::core
{
struct Version
{
  int major = 0;
  int minor = 1;
  int patch = 0;
};

inline constexpr Version kVersion = {0, 1, 0};
inline constexpr const char* kVersionString = "0.1.0";

inline const char* runtime_version_string() noexcept
{
  return namturbo::version_string();
}
} // namespace namevo::core
