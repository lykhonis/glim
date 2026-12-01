#pragma once

#include "glim/toolkit.h"

// Flat when the OS asks to reduce transparency or the demo's toggle is
// on.
inline bool glassFlat(
  const glim::toolkit::Engine& e,
  const glim::toolkit::State<bool>& toggle
) {
  return *toggle || glim::toolkit::prefsOf(e).has(
                      glim::toolkit::A11yPref::ReduceTransparency
                    );
}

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
