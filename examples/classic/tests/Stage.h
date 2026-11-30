#pragma once

#include <optional>

#include "Classic.h"
#include "Dock.h"
#include "glim/toolkit.h"

namespace glim::classic {

// The golden's scene: a note typed in, a password held, and the
// pointer pressed on the Notes icon so the Dock shows magnification.
inline void stageGolden(toolkit::Store& store) {
  using toolkit::TextEdit;
  store.state("notes/title", TextEdit{}) =
    TextEdit{.text = "Groceries", .selection = {9, 0}};
  store.state("notes/body", TextEdit{}) =
    TextEdit{.text = "Milk, eggs and bread", .selection = {20, 0}};
  store.state("notes/password", TextEdit{}) =
    TextEdit{.text = "hunter2", .selection = {7, 0}};
  const DockLayout rest =
    dockLayout(dockApps().size(), kScreen.x / 2, std::nullopt, {});
  const DockSlot notes = rest.slots[3];
  store.state("dock/pointer", std::optional<float>{}) =
    std::optional<float>{notes.x + notes.size / 2};
}

}  // namespace glim::classic
