#pragma once

#include <glim/math.h>

#include <cstdint>

namespace glim {
namespace toolkit {
namespace host {

// What the host needs to create a native view for a Seat.
struct SeatRequest {
  std::uint32_t id = 0;
  Rect bounds{};
};

// The app's native view for a Seat. Ownership: Glim never retains the
// pointer; it must stay valid from attach until the Seat disappears.
// A null factory, or a null view, leaves the Seat a hole in paint with no
// native view: the host tracks and places it, and nothing shows there.
using SeatViewFactory = void* (*)(SeatRequest);

}  // namespace host
}  // namespace toolkit
}  // namespace glim
