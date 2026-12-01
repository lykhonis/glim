#pragma once

#include <optional>

#include "Classic.h"
#include "Desk.h"
#include "Desktop.h"
#include "Dock.h"
#include "Menus.h"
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

// The golden's scene with the File menu open and Save lit.
inline void stageMenu(toolkit::Store& store) {
  stageGolden(store);
  store.state("menus", MenuState{}) = MenuState{.open = 1, .lit = 1};
}

// The golden's scene with the window's bottom edge gap px above the
// shelf's back edge (negative: over the shelf), left of center.
inline void stageWindowAbove(toolkit::Store& store, float gap) {
  stageGolden(store);
  const float back = shelfFrame(Shelf{}, kScreen.y).back;
  Desk desk = startDesk(kNotesSize);
  desk.windows[0].placed = Vec2{
    (kScreen.x - kNotesSize.x) / 2 - 160, back - gap - kNotesSize.y
  };
  store.state("desk", startDesk(kNotesSize)) = desk;
}

}  // namespace glim::classic
