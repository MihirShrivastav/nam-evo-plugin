#pragma once

#include <namturbo/version.h>

namespace namevo::core
{
struct Version
{
  int major = 0;
  int minor = 2;
  int patch = 3;
};

inline constexpr Version kVersion = {0, 2, 3};
inline constexpr const char* kVersionString = "0.2.3";

inline const char* runtime_version_string() noexcept
{
  return namturbo::version_string();
}
} // namespace namevo::core
