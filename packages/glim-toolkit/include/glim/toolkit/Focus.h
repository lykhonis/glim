#pragma once

#include <optional>
#include <vector>

#include "glim/toolkit/Event.h"
#include "glim/toolkit/Layout.h"
#include "glim/toolkit/Place.h"
#include "glim/toolkit/TextEdit.h"

namespace glim {
namespace toolkit {

struct Block;
struct Engine;

// Host key input: DPAD/arrows + Tab order + activation.
enum class FocusDir { Next, Prev, Up, Down, Left, Right };

// Where a key left focus, and what its handlers did with it.
struct KeyDelivery {
  int focus = -1;
  KeyResult result = KeyResult::Pass;
};

// Routes a key: the focused element's own handle, then the onKey tags from
// it up to the root (only the root's with nothing focused), then, if all
// passed, the built-in focus move. Activate goes to the focused element only.
KeyDelivery deliverKey(
  const Block& root, const Box& box, int current, Key key, const Engine& e = Engine{}
);

// Depth-first focusables; handling Customs with children contribute themselves plus children.
// Lifetime: pointers borrow from `root`; tree must outlive the vector.
std::vector<const Block*> focusables(const Block& root, const Box& box, const Engine& e = Engine{});

// Spatial/linear focus move; returns the new index.
int moveFocus(
  const Block& root, const Box& box, int current, FocusDir dir, const Engine& e = Engine{}
);

// Box of the i-th focusable in the same walk moveFocus uses.
Box focusBox(const Block& root, const Box& box, int index, const Engine& e = Engine{});

// Hit → focus index; PointerDown stores it, pressed moves route via dispatchCaptured.
int focusAt(const Block& root, const Box& box, float x, float y, const Engine& e = Engine{});

// Captured-pointer routing to the node at focus index `index`, through its
// plane map. None when the index is stale (the caller falls back to
// dispatchPointer); otherwise whether the node handled the event. Routing
// keeps a drag's capture even when a move is ignored.
std::optional<bool> dispatchCaptured(
  const Block& root, const Box& box, int index, const Event& ev, const Engine& e = Engine{}
);

// The focused field's edit state, its box, and its caret; nullopt when the
// focused node does not edit text.
struct TextFocus {
  TextEdit edit;
  Box field;
  Box caret;
  TextRules rules;
  // Every cluster boundary of edit.text as painted, first to last.
  std::vector<TextStop> stops;
};
std::optional<TextFocus> textFocusAt(
  const Block& root, const Box& box, int index, const Engine& e = Engine{}
);
// Applies change to the index-th focusable if it edits text, in one walk.
bool deliverText(
  const Block& root, const Box& box, int index, const TextChange& change, const Engine& e = Engine{}
);

// Focus-ring overlay, painted last (on top).
// focusRingBox expands the focused box by pad (default 2px).
inline constexpr const char* kFocusRingKind = "FocusRing";
Box focusRingBox(
  const Block& root, const Box& box, int index, float pad = 2.0f, const Engine& e = Engine{}
);

}  // namespace toolkit
}  // namespace glim
