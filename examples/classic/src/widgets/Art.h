#pragma once

// Procedural paint for the desktop: every surface is drawn from fills,
// gradients and glows, sized by its props. Display only.

#include <cstdint>
#include <string>
#include <utility>

#include "Dock.h"
#include "Photo.h"
#include "glim/toolkit.h"

namespace glim::classic {

using toolkit::AnySink;
using toolkit::Box;
using toolkit::Constraints;
using toolkit::Engine;
using toolkit::Rec;

// The desktop picture, scaled to cover what it is given and centered;
// a night-blue wash where the photo is not loaded.
struct Wallpaper {
  static constexpr const char* kKind = "Wallpaper";
  const char* kind() const { return kKind; }
  Photo photo;
  Box place(Constraints c, const Engine&) const;
  void record(const Box& box, Rec& rec) const { rec.push(kKind, box); }
  void paint(const Box& box, AnySink& sink, const Engine&) const;
};

// The translucent bar across the top of the screen.
struct MenuBarPlate {
  static constexpr const char* kKind = "MenuBarPlate";
  const char* kind() const { return kKind; }
  float width = 0.0f;
  Box place(Constraints c, const Engine&) const;
  void record(const Box& box, Rec& rec) const { rec.push(kKind, box); }
  void paint(const Box& box, AnySink& sink, const Engine&) const;
};

// A window's frame: brushed title bar with its title, and the body.
struct WindowFrame {
  static constexpr const char* kKind = "WindowFrame";
  const char* kind() const { return kKind; }
  float width = 0.0f;
  float height = 0.0f;
  std::string title;
  Box place(Constraints c, const Engine&) const;
  void record(const Box& box, Rec& rec) const {
    rec.push(kKind, box, title);
  }
  void paint(const Box& box, AnySink& sink, const Engine& e) const;
};

// A round gel bead of one color: title-bar buttons and the menu mark.
struct GelDot {
  static constexpr const char* kKind = "GelDot";
  const char* kind() const { return kKind; }
  float size = 13.0f;
  std::uint32_t color = 0;
  Box place(Constraints c, const Engine&) const;
  void record(const Box& box, Rec& rec) const { rec.push(kKind, box); }
  void paint(const Box& box, AnySink& sink, const Engine&) const;
};

// A pill of blue gel with its label: the window's default button.
struct GelPill {
  static constexpr const char* kKind = "GelPill";
  const char* kind() const { return kKind; }
  float width = 0.0f;
  float height = 0.0f;
  std::string label;
  Box place(Constraints c, const Engine&) const;
  void record(const Box& box, Rec& rec) const {
    rec.push(kKind, box, label);
  }
  void paint(const Box& box, AnySink& sink, const Engine& e) const;
};

// The sunken white well a text field sits in.
struct FieldWell {
  static constexpr const char* kKind = "FieldWell";
  const char* kind() const { return kKind; }
  float width = 0.0f;
  float height = 0.0f;
  Box place(Constraints c, const Engine&) const;
  void record(const Box& box, Rec& rec) const { rec.push(kKind, box); }
  void paint(const Box& box, AnySink& sink, const Engine&) const;
};

// The Dock's glass floor, drawn flat; a transform lays it down.
struct ShelfPlate {
  static constexpr const char* kKind = "Shelf";
  const char* kind() const { return kKind; }
  float width = 0.0f;
  float depth = 0.0f;
  Box place(Constraints c, const Engine&) const;
  void record(const Box& box, Rec& rec) const { rec.push(kKind, box); }
  void paint(const Box& box, AnySink& sink, const Engine&) const;
};

// The small light under an open app.
struct RunningLight {
  static constexpr const char* kKind = "RunningLight";
  static constexpr float kWidth = 14.0f;
  static constexpr float kHeight = 8.0f;
  const char* kind() const { return kKind; }
  Box place(Constraints c, const Engine&) const;
  void record(const Box& box, Rec& rec) const { rec.push(kKind, box); }
  void paint(const Box& box, AnySink& sink, const Engine&) const;
};

// One Dock icon's artwork at size px.
struct DockIcon {
  static constexpr const char* kKind = "DockIcon";
  const char* kind() const { return kKind; }
  DockArt art = DockArt::Files;
  float size = 0.0f;
  Box place(Constraints c, const Engine&) const;
  void record(const Box& box, Rec& rec) const { rec.push(kKind, box); }
  void paint(const Box& box, AnySink& sink, const Engine&) const;
};

template <class E, class... As>
toolkit::Block art(E element, As&&... as) {
  toolkit::configureTags(element, std::forward<As>(as)...);
  return toolkit::finish(std::move(element), std::forward<As>(as)...);
}

}  // namespace glim::classic
