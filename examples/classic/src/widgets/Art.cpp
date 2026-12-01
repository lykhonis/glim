#include "Art.h"

#include <algorithm>
#include <array>
#include <cmath>

#include "Look.h"

namespace glim::classic {

using toolkit::BlendMode;
using toolkit::resolveSize;

namespace {

constexpr float kPi = 3.14159265f;

std::uint32_t channel(std::uint32_t c, int shift) {
  return (c >> shift) & 0xffu;
}

// Each channel of a moved t of the way to b, alpha included.
std::uint32_t mix(std::uint32_t a, std::uint32_t b, float t) {
  std::uint32_t out = 0;
  for (int shift = 0; shift < 32; shift += 8) {
    const float ca = static_cast<float>(channel(a, shift));
    const float cb = static_cast<float>(channel(b, shift));
    const auto v =
      static_cast<std::uint32_t>(ca + (cb - ca) * t + 0.5f);
    out |= std::min(v, 0xffu) << shift;
  }
  return out;
}

// An alpha 0..1 as the low byte of a color.
std::uint32_t alphaByte(float a) {
  return static_cast<std::uint32_t>(
    std::lround(std::clamp(a, 0.0f, 1.0f) * 255.0f)
  );
}

std::uint32_t darker(std::uint32_t c, float t) {
  return mix(c, c & 0xffu, t);
}

std::uint32_t lighter(std::uint32_t c, float t) {
  return mix(c, 0xffffff00u | (c & 0xffu), t);
}

std::uint32_t clear(std::uint32_t c) { return c & 0xffffff00u; }

// A box at shares of b.
Box part(const Box& b, float x, float y, float w, float h) {
  return {b.x + b.w * x, b.y + b.h * y, b.w * w, b.h * h};
}

int round(float r) { return static_cast<int>(std::lround(r)); }

void turned(AnySink& sink, Vec2 c, float degrees) {
  sink.pushTransform(
    Mat4::translate(c.x, c.y) * Mat4::rotateZ(degrees * kPi / 180.0f) *
    Mat4::translate(-c.x, -c.y)
  );
}

// Light added over the top half: the wet sheen on gel and icons.
void sheen(AnySink& sink, const Box& b, int radius, float strength) {
  sink.pushBlend(BlendMode::Plus);
  const Box dome = part(b, 0.06f, 0.03f, 0.88f, 0.5f);
  sink.fillGradient(
    dome,
    std::max(1, radius - 1),
    toolkit::scaleAlpha(0xffffffffu, 0.55f * strength),
    0xffffff00u
  );
  sink.pop();
}

// A gel bead or pill: dark rim, color deepening toward the top, light
// pooling at the bottom, and a bright specular cap.
void paintGel(AnySink& sink, const Box& b, std::uint32_t color) {
  const int r = round(std::min(b.w, b.h) / 2);
  sink.fillRounded(b, r, darker(color, 0.55f));
  const Box body{b.x + 1, b.y + 1, b.w - 2, b.h - 2};
  sink.fillGradient(
    body,
    std::max(1, r - 1),
    darker(color, 0.25f),
    lighter(color, 0.35f)
  );
  sink.pushBlend(BlendMode::Plus);
  sink.fillRadial(
    part(body, 0.1f, 0.45f, 0.8f, 0.6f),
    0,
    toolkit::scaleAlpha(lighter(color, 0.6f), 0.7f),
    clear(color)
  );
  sink.pop();
  // The cap spans a pill's straight run, or the middle of a bead.
  const float inset = b.w > b.h * 1.5f ? b.h * 0.3f / b.w : 0.2f;
  const Box cap = part(body, inset, 0.05f, 1 - 2 * inset, 0.42f);
  sink.fillGradient(
    cap, std::max(1, round(cap.h / 2)), 0xffffffc8u, 0xffffff10u
  );
}

float textWidth(const std::string& text, float size, const Engine& e) {
  return toolkit::text::layout({.text = text}, e).bounds.w * size /
         toolkit::Tokens::kTypeLine;
}

void centeredText(
  AnySink& sink,
  const Box& b,
  const std::string& text,
  std::uint32_t ink,
  float size,
  const Engine& e
) {
  const float w = textWidth(text, size, e);
  sink.text(
    b.x + (b.w - w) / 2, b.y + (b.h - size) / 2, text, ink, size
  );
}

void radialAt(AnySink& sink, Vec2 c, Vec2 radius, std::uint32_t color) {
  sink.fillRadial(
    {c.x - radius.x, c.y - radius.y, 2 * radius.x, 2 * radius.y},
    0,
    color,
    clear(color)
  );
}

void paintFiles(AnySink& sink, const Box& b) {
  const int r = round(b.w * 0.07f);
  sink.fillGradient(
    part(b, 0.06f, 0.14f, 0.4f, 0.2f), r, 0x7fb6f2ffu, 0x4d8fdbffu
  );
  const Box body = part(b, 0.06f, 0.24f, 0.88f, 0.66f);
  sink.fillGradient(body, r, 0x9fcbf7ffu, 0x2f74d0ffu);
  sink.fill(part(b, 0.06f, 0.3f, 0.88f, 0.02f), 0xffffff70u);
  sink.fillRounded(part(b, 0.38f, 0.5f, 0.24f, 0.05f), 2, 0x1d4f97a0u);
  sheen(sink, body, r, 0.7f);
}

void paintWeb(AnySink& sink, const Box& b) {
  const Box ring = part(b, 0.06f, 0.06f, 0.88f, 0.88f);
  const int rr = round(ring.w / 2);
  sink.fillGradient(ring, rr, 0xf2f4f8ffu, 0x9aa3b1ffu);
  const Box face = part(b, 0.13f, 0.13f, 0.74f, 0.74f);
  sink.fillGradient(face, round(face.w / 2), 0x58b8ffffu, 0x1660c8ffu);
  const Vec2 c{b.x + b.w / 2, b.y + b.h / 2};
  for (int i = 0; i < 12; ++i) {
    turned(sink, c, static_cast<float>(i) * 30.0f);
    sink.fill(
      {c.x - 0.5f, face.y + 1.0f, 1.0f, b.h * 0.05f}, 0xffffffc0u
    );
    sink.pop();
  }
  turned(sink, c, 40.0f);
  const float nw = b.w * 0.12f;
  const Box needle{
    c.x - nw / 2, face.y + b.h * 0.07f, nw, face.h * 0.86f
  };
  sink.fillChamfer(needle, nw / 2, 0xf4f4f4ffu);
  sink.pushClip({needle.x, needle.y, needle.w, needle.h / 2});
  sink.fillChamfer(needle, nw / 2, 0xe8352dffu);
  sink.pop();
  sink.pop();
  sink.fillRounded(
    {c.x - b.w * 0.04f, c.y - b.w * 0.04f, b.w * 0.08f, b.w * 0.08f},
    round(b.w * 0.04f),
    0x30333aff
  );
  sheen(sink, ring, rr, 0.8f);
}

void paintMail(AnySink& sink, const Box& b) {
  const Box env = part(b, 0.08f, 0.22f, 0.84f, 0.58f);
  const int r = round(b.w * 0.05f);
  sink.fillGradient(env, r, 0xfbfbfbffu, 0xd9dde3ffu);
  sink.stroke(env, r, std::max(1.0f, b.w * 0.03f), 0x3d7fe0ffu);
  const std::array<float, 6> flap{
    env.x + 2,
    env.y + 2,
    env.x + env.w / 2,
    env.y + env.h * 0.55f,
    env.x + env.w - 2,
    env.y + 2,
  };
  sink.polyline(
    flap.data(), 3, std::max(1.0f, b.w * 0.025f), 0, 0x8a94a3ffu
  );
  sink.fillRounded(part(b, 0.68f, 0.28f, 0.14f, 0.16f), 2, 0xe0533dffu);
  sheen(sink, env, r, 0.6f);
}

void paintNotes(AnySink& sink, const Box& b) {
  const Box pad = part(b, 0.12f, 0.08f, 0.76f, 0.86f);
  const int r = round(b.w * 0.05f);
  sink.fillGradient(pad, r, 0xfff6a6ffu, 0xf1cf48ffu);
  for (int i = 0; i < 6; ++i)
    sink.fill(
      {pad.x + pad.w * 0.1f,
       pad.y + pad.h * (0.3f + 0.11f * static_cast<float>(i)),
       pad.w * 0.8f,
       std::max(1.0f, b.h * 0.012f)},
      0xb6923a90u
    );
  sink.fillGradient(
    {pad.x, pad.y, pad.w, pad.h * 0.16f}, r, 0xa14a2effu, 0x6e2c18ffu
  );
  sheen(sink, pad, r, 0.5f);
}

void paintPhotos(AnySink& sink, const Box& b) {
  const Box frame = part(b, 0.06f, 0.12f, 0.88f, 0.76f);
  const int r = round(b.w * 0.04f);
  sink.fillGradient(frame, r, 0xffffffffu, 0xdfe3e8ffu);
  const Box view = part(frame, 0.08f, 0.1f, 0.84f, 0.8f);
  sink.pushClip(view);
  sink.fillGradient(view, 0, 0x3f8fe8ffu, 0xa9d8ffffu);
  radialAt(
    sink,
    {view.x + view.w * 0.72f, view.y + view.h * 0.3f},
    {view.w * 0.22f, view.w * 0.22f},
    0xffe27affu
  );
  const float hill = view.w * 0.9f;
  sink.fillRounded(
    {view.x - view.w * 0.25f, view.y + view.h * 0.62f, hill, hill},
    round(hill / 2),
    0x3f9e3effu
  );
  sink.fillRounded(
    {view.x + view.w * 0.35f, view.y + view.h * 0.7f, hill, hill},
    round(hill / 2),
    0x2c7d2fffu
  );
  sink.pop();
  sheen(sink, frame, r, 0.6f);
}

void paintMusic(AnySink& sink, const Box& b) {
  const Box disc = part(b, 0.06f, 0.06f, 0.88f, 0.88f);
  const int dr = round(disc.w / 2);
  sink.fillGradient(disc, dr, 0xf0f2f6ffu, 0x9da4afffu);
  const Vec2 c{b.x + b.w / 2, b.y + b.h / 2};
  for (int i = 1; i < 6; ++i)
    sink.arc(
      c.x,
      c.y,
      disc.w * (0.2f + 0.055f * static_cast<float>(i)),
      std::max(0.6f, b.w * 0.006f),
      0,
      360,
      0x7c84907aU
    );
  sink.pushBlend(BlendMode::Plus);
  sink.arc(
    c.x, c.y, disc.w * 0.34f, disc.w * 0.12f, 200, 50, 0xb9e3ff70u
  );
  sink.arc(
    c.x, c.y, disc.w * 0.34f, disc.w * 0.12f, 20, 50, 0xffb7f070u
  );
  sink.pop();
  const Box label = part(b, 0.32f, 0.32f, 0.36f, 0.36f);
  sink.fillGradient(
    label, round(label.w / 2), 0xb260f0ffu, 0x5a2bc8ffu
  );
  sink.fillRounded(
    part(b, 0.46f, 0.46f, 0.08f, 0.08f), round(b.w * 0.04f), 0x1b1b22ffu
  );
  sheen(sink, disc, dr, 0.7f);
}

void paintClock(AnySink& sink, const Box& b) {
  const Box rim = part(b, 0.06f, 0.06f, 0.88f, 0.88f);
  sink.fillGradient(rim, round(rim.w / 2), 0x5a6170ffu, 0x1f232bffu);
  const Box face = part(b, 0.12f, 0.12f, 0.76f, 0.76f);
  sink.fillGradient(face, round(face.w / 2), 0xffffffffu, 0xe4e7ecffu);
  const Vec2 c{b.x + b.w / 2, b.y + b.h / 2};
  for (int i = 0; i < 12; ++i) {
    turned(sink, c, static_cast<float>(i) * 30.0f);
    const float w = i % 3 == 0 ? b.w * 0.035f : b.w * 0.02f;
    sink.fill(
      {c.x - w / 2, face.y + b.h * 0.03f, w, b.h * 0.07f}, 0x2a2e36ffu
    );
    sink.pop();
  }
  const auto hand =
    [&](float degrees, float length, float width, std::uint32_t ink) {
      const float a = (degrees - 90.0f) * kPi / 180.0f;
      const std::array<float, 4> xy{
        c.x, c.y, c.x + std::cos(a) * length, c.y + std::sin(a) * length
      };
      sink.polyline(xy.data(), 2, width, 0, ink);
    };
  hand(300.0f, face.w * 0.26f, b.w * 0.045f, 0x23262dffu);
  hand(60.0f, face.w * 0.36f, b.w * 0.03f, 0x23262dffu);
  hand(
    160.0f, face.w * 0.4f, std::max(1.0f, b.w * 0.012f), 0xe0352bffu
  );
  sheen(sink, rim, round(rim.w / 2), 0.6f);
}

void paintSettings(AnySink& sink, const Box& b) {
  const Vec2 c{b.x + b.w / 2, b.y + b.h / 2};
  const float tooth = b.w * 0.16f;
  for (int i = 0; i < 8; ++i) {
    turned(sink, c, static_cast<float>(i) * 45.0f);
    sink.fillGradient(
      {c.x - tooth / 2, b.y + b.h * 0.05f, tooth, b.h * 0.3f},
      round(tooth * 0.25f),
      0xc9ced6ffu,
      0x7d8490ffu
    );
    sink.pop();
  }
  const Box wheel = part(b, 0.16f, 0.16f, 0.68f, 0.68f);
  sink.fillGradient(
    wheel, round(wheel.w / 2), 0xd9dde3ffu, 0x6f7682ffu
  );
  const Box hub = part(b, 0.36f, 0.36f, 0.28f, 0.28f);
  sink.fillGradient(hub, round(hub.w / 2), 0x4a505cffu, 0x9aa1acffu);
  sheen(sink, wheel, round(wheel.w / 2), 0.6f);
}

void paintTrash(AnySink& sink, const Box& b) {
  const Box can = part(b, 0.2f, 0.16f, 0.6f, 0.78f);
  const int r = round(b.w * 0.06f);
  sink.fillGradient(can, r, 0xe6edf5b0u, 0xa7b3c2c8u);
  for (int i = 1; i < 6; ++i)
    sink.fill(
      {can.x + can.w * static_cast<float>(i) / 6.0f - 0.5f,
       can.y + can.h * 0.08f,
       std::max(1.0f, b.w * 0.012f),
       can.h * 0.86f},
      0x5b677890u
    );
  sink.stroke(can, r, 1.0f, 0xffffffa0u);
  const Box lip = part(b, 0.16f, 0.1f, 0.68f, 0.1f);
  sink.fillGradient(lip, round(lip.h / 2), 0xf6f9fcffu, 0x9aa6b6ffu);
  sheen(sink, can, r, 0.8f);
}

}  // namespace

Box Wallpaper::place(Constraints c, const Engine&) const {
  return resolveSize(
    toolkit::isUnbounded(c.maxW) ? 0.0f : c.maxW,
    toolkit::isUnbounded(c.maxH) ? 0.0f : c.maxH,
    c
  );
}

void Wallpaper::paint(const Box& box, AnySink& sink, const Engine&)
  const {
  if (photo.id == 0 || photo.width <= 0 || photo.height <= 0) {
    sink.fillGradient(box, 0, 0x070b24ffu, 0x1b0a2effu);
    return;
  }
  const float scale = std::max(
    box.w / static_cast<float>(photo.width),
    box.h / static_cast<float>(photo.height)
  );
  const float w = static_cast<float>(photo.width) * scale;
  const float h = static_cast<float>(photo.height) * scale;
  sink.pushClip(box);
  sink.image(
    {box.x + (box.w - w) / 2, box.y + (box.h - h) / 2, w, h},
    photo.id,
    false
  );
  sink.pop();
}

Box MenuBarPlate::place(Constraints c, const Engine&) const {
  return resolveSize(width, Look::kMenuBarH, c);
}

void MenuBarPlate::paint(const Box& box, AnySink& sink, const Engine&)
  const {
  const std::uint32_t a = alphaByte(alpha);
  sink.fillGradient(box, 0, 0xf7f7f700u | a, 0xd9d9db00u | a);
  sink.fill({box.x, box.y, box.w, 1}, 0xffffffb0u);
  sink.fill({box.x, box.y + box.h - 1, box.w, 1}, 0x00000066u);
}

namespace {

constexpr float kMenuText = 14.0f;
constexpr float kMenuTitlePad = 9.0f;
constexpr float kMenuRowInset = 18.0f;

Box menuTitleBox(
  const std::string& label, Constraints c, const Engine& e
) {
  return resolveSize(
    textWidth(label, kMenuText, e) + 2 * kMenuTitlePad,
    Look::kMenuBarH,
    c
  );
}

}  // namespace

Box MenuTitle::place(Constraints c, const Engine& e) const {
  return menuTitleBox(label, c, e);
}

Box MenuTitleRoom::place(Constraints c, const Engine& e) const {
  return menuTitleBox(label, c, e);
}

void MenuTitle::paint(const Box& box, AnySink& sink, const Engine&)
  const {
  if (open)
    sink.fillGradient(
      box, 0, Look::kMenuBlueTop, Look::kMenuBlueBottom
    );
  sink.text(
    box.x + kMenuTitlePad,
    box.y + (box.h - kMenuText) / 2,
    label,
    open ? 0xffffffffu : Look::kInk,
    kMenuText
  );
}

Box MenuPanel::place(Constraints c, const Engine&) const {
  return resolveSize(width, height, c);
}

void MenuPanel::paint(const Box& box, AnySink& sink, const Engine&)
  const {
  constexpr int kRadius = 5;
  const std::uint32_t sheet = 0xf6f6f800u | alphaByte(alpha);
  sink.fillRounded(box, kRadius, sheet);
  sink.fill({box.x, box.y, box.w, kRadius}, sheet);
  sink.stroke(box, kRadius, 1.0f, 0x00000030u);
}

Box MenuRow::place(Constraints c, const Engine&) const {
  return resolveSize(width, Look::kMenuRowH, c);
}

void MenuRow::paint(const Box& box, AnySink& sink, const Engine&)
  const {
  if (lit)
    sink.fillGradient(
      box, 0, Look::kMenuBlueTop, Look::kMenuBlueBottom
    );
  const std::uint32_t ink = !enabled ? Look::kInkOff
                            : lit    ? 0xffffffffu
                                     : Look::kInk;
  sink.text(
    box.x + kMenuRowInset,
    box.y + (box.h - kMenuText) / 2,
    label,
    ink,
    kMenuText
  );
}

Box Veil::place(Constraints c, const Engine&) const {
  return resolveSize(size.x, size.y, c);
}

Box WindowFrame::place(Constraints c, const Engine&) const {
  return resolveSize(width, height, c);
}

void WindowFrame::paint(const Box& box, AnySink& sink, const Engine& e)
  const {
  constexpr int kRadius = 6;
  const float bar = Look::kTitleBarH;
  sink.fillRounded(box, kRadius, 0xe8e8e8ffu);
  sink.fillGradient(
    {box.x, box.y, box.w, bar}, kRadius, 0xe9e9e9ffu, 0xc7c7c7ffu
  );
  sink.fillGradient(
    {box.x, box.y + bar / 2, box.w, bar / 2},
    0,
    0xd8d8d8ffu,
    0xc7c7c7ffu
  );
  sink.fill({box.x, box.y + bar, box.w, 1}, 0x00000048u);
  sink.fill({box.x, box.y + bar + 1, box.w, 1}, 0xffffff90u);
  sink.fill({box.x + 1, box.y + 1, box.w - 2, 1}, 0xffffffc0u);
  sink.stroke(box, kRadius, 1.0f, 0x0000005cu);
  constexpr std::array<std::uint32_t, 3> kLights{
    Look::kGelRed, Look::kGelAmber, Look::kGelGreen
  };
  for (std::size_t i = 0; i < kLights.size(); ++i)
    paintGel(
      sink,
      {box.x + 9 + 20 * static_cast<float>(i), box.y + 4.5f, 13, 13},
      kLights[i]
    );
  centeredText(
    sink, {box.x, box.y + 1, box.w, bar}, title, 0x2b2b2bffu, 13.0f, e
  );
}

Box GelDot::place(Constraints c, const Engine&) const {
  return resolveSize(size, size, c);
}

void GelDot::paint(const Box& box, AnySink& sink, const Engine&) const {
  paintGel(sink, box, color);
}

Box GelPill::place(Constraints c, const Engine&) const {
  return resolveSize(width, height, c);
}

void GelPill::paint(const Box& box, AnySink& sink, const Engine& e)
  const {
  paintGel(sink, box, Look::kGelBlue);
  centeredText(sink, box, label, 0x101010ffu, 13.0f, e);
}

Box FieldWell::place(Constraints c, const Engine&) const {
  return resolveSize(width, height, c);
}

void FieldWell::paint(const Box& box, AnySink& sink, const Engine&)
  const {
  sink.fillRounded(box, 3, 0xffffffffu);
  sink.fillGradient(
    {box.x + 1, box.y + 1, box.w - 2, 3}, 0, 0x00000022u, 0x00000000u
  );
  sink.stroke(box, 3, 1.0f, 0x00000059u);
}

Box ShelfPlate::place(Constraints c, const Engine&) const {
  return resolveSize(width, depth, c);
}

void ShelfPlate::paint(const Box& box, AnySink& sink, const Engine&)
  const {
  constexpr int kRadius = 5;
  sink.fillGradient(box, kRadius, 0x363c55ffu, 0x5a6380ffu);
  sink.fill({box.x + 2, box.y, box.w - 4, 2}, 0xffffffa0u);
  sink.stroke(box, kRadius, 1.0f, 0xffffff60u);
  const float lip = box.h * 0.12f;
  sink.fillGradient(
    {box.x, box.y + box.h - lip, box.w, lip},
    kRadius,
    0xffffffe8u,
    0xaab4c4e0u
  );
}

Box RunningLight::place(Constraints c, const Engine&) const {
  return resolveSize(kWidth, kHeight, c);
}

void RunningLight::paint(const Box& box, AnySink& sink, const Engine&)
  const {
  toolkit::glow(sink, box, 0, 0x8fd0ffffu, 0.95f);
  sink.fillRounded(
    {box.x + box.w / 2 - 2, box.y + box.h / 2 - 1.5f, 4, 3},
    2,
    0xffffffffu
  );
}

Box DockIcon::place(Constraints c, const Engine&) const {
  return resolveSize(size, size, c);
}

namespace {

// How far down its box each artwork reaches, as a share of the box.
float artBottom(DockArt art) {
  switch (art) {
    case DockArt::Files:
      return 0.9f;
    case DockArt::Mail:
      return 0.8f;
    case DockArt::Photos:
      return 0.88f;
    case DockArt::Settings:
      return 0.95f;
    case DockArt::Web:
    case DockArt::Notes:
    case DockArt::Music:
    case DockArt::Clock:
    case DockArt::Trash:
      return 0.94f;
  }
  return 1.0f;
}

void paintArt(DockArt art, const Box& box, AnySink& sink) {
  switch (art) {
    case DockArt::Files:
      return paintFiles(sink, box);
    case DockArt::Web:
      return paintWeb(sink, box);
    case DockArt::Mail:
      return paintMail(sink, box);
    case DockArt::Notes:
      return paintNotes(sink, box);
    case DockArt::Photos:
      return paintPhotos(sink, box);
    case DockArt::Music:
      return paintMusic(sink, box);
    case DockArt::Clock:
      return paintClock(sink, box);
    case DockArt::Settings:
      return paintSettings(sink, box);
    case DockArt::Trash:
      return paintTrash(sink, box);
  }
}

}  // namespace

// Every artwork stands on its box's bottom edge, the baseline its
// mirror flips about, so icon and mirror meet.
void DockIcon::paint(const Box& box, AnySink& sink, const Engine&)
  const {
  const float drop = (1 - artBottom(art)) * box.h;
  paintArt(art, {box.x, box.y + drop, box.w, box.h}, sink);
}

}  // namespace glim::classic
