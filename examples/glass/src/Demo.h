#pragma once

#include "glim/toolkit.h"

// The demo's root: Cancel (Escape) flips `flat`, the
// reduce-transparency look, from anywhere since nothing here takes
// focus.
inline glim::toolkit::Block glassRoot(glim::toolkit::State<bool> flat) {
  using glim::toolkit::KeyResult;
  return glim::toolkit::column(
    glim::toolkit::onKey([flat](const glim::toolkit::KeyPress& k) {
      if (k.key != glim::toolkit::Key::Cancel) return KeyResult::Pass;
      flat = !*flat;
      return KeyResult::Consumed;
    })
  );
}
