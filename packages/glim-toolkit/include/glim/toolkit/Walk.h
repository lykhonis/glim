#pragma once

// One canonical traversal: pre-order, boxes threaded; exit pairs every entered node.
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>

#include "glim/toolkit/Block.h"
#include "glim/toolkit/Custom.h"
#include "glim/toolkit/Place.h"
#include "glim/toolkit/Tags.h"
#include "glim/toolkit/theme/Keys.h"

namespace glim {
namespace toolkit {

// Borrowed a11y id; tree must outlive pointer, entries copy it at emission.
std::optional<std::reference_wrapper<const std::string>> semanticOf(const Block& b);

A11yTraits a11yOf(const Block& b);

A11yExport a11yExportOf(const Block& b);

// Unmarked entries borrow the node's id; explicit marks are preserved.
void describeSelf(const Block& b, const Box& box, Rec& r, const Engine& e);

// True when the node has traversable children in this walk.
bool walkHasChildren(const Block& b);

// Either spelling counts: handle or handleAt.
bool canHandle(const Block& b);

// Wrapper-transparent: slot tags never break the scroll clip. A clip tag
// cuts any node the way a Roll cuts its rows.
bool clipsChildren(const Block& b);
// Draws one node, children excluded; unmarked ops borrow its id.
void paintSelf(const Block& b, const Box& box, AnySink& sink, const Engine& e);
// Whether paintSelf draws anything: entries alone draw nothing.
bool paintsItself(const Block& b);
// Tap-like builtins own their region, even spilled; Customs never claim.
bool claimsHit(const Block& b);

// Layout-only wrappers never claim, so stacked invisibles can't steal taps;
// a hover tag makes a wrapper a region of its own.
bool hitParticipates(const Block& b);

// Borrowed view; tree must outlive the walk.
ThemeScope themeScopeOf(const Block& b);

namespace detail {

// A walk's visitors, borrowed for the call, so the traversal itself
// compiles once (Walk.cpp) however many visitors there are.
struct Visitors {
  void* self;
  bool (*enter)(void* self, const Block& b, const Box& box, const Engine& e);
  void (*exit)(void* self, const Block& b, const Box& box, const Engine& e);
};

void walkNodes(const Block& b, const Box& box, const Engine& e, const Visitors& v);

}  // namespace detail

template <class Enter, class Exit>
void walk(const Block& b, const Box& box, const Engine& e, Enter&& enter, Exit&& exit) {
  auto pair = std::make_pair(std::addressof(enter), std::addressof(exit));
  using Pair = decltype(pair);
  detail::walkNodes(
    b,
    box,
    e,
    {
      .self = &pair,
      .enter = [](void* s, const Block& n, const Box& bx, const Engine& ne) -> bool {
        return (*static_cast<Pair*>(s)->first)(n, bx, ne);
      },
      .exit = [](
                void* s, const Block& n, const Box& bx, const Engine& ne
              ) { (*static_cast<Pair*>(s)->second)(n, bx, ne); },
    }
  );
}

template <class F>
void walk(const Block& b, const Box& box, const Engine& e, F&& visit) {
  walk(
    b,
    box,
    e,
    [&](const Block& n, const Box& bx, const Engine&) -> bool {
      visit(n, bx);
      return true;
    },
    [](const Block&, const Box&, const Engine&) {}
  );
}

}  // namespace toolkit
}  // namespace glim
