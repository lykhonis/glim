#pragma once

// A photograph registered with a paint context: its image id (0 when
// it is not loaded, as headless) and its pixel size.

#include <cstdint>

namespace glim::classic {

struct Photo {
  std::uint32_t id = 0;
  int width = 0;
  int height = 0;
  // The context the id belongs to.
  const void* owner = nullptr;
  bool operator==(const Photo&) const = default;
};

}  // namespace glim::classic
