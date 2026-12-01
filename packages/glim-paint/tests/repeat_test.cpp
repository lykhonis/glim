// RP8 S2: per-Group keys and the repeat gate. A frame repeats only when
// its key matches the last presented one, 3D content included; each
// Group's keys leave out its own translation, its children's content
// (self) and image pixels (self, deep).

#include <glim/paint/Context.h>
#include <glim/paint/Reuse.h>

#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <vector>

namespace {

using namespace glim;
using namespace glim::paint;

int failures = 0;

void expect(bool ok, const char* what) {
  if (!ok) {
    std::cerr << "FAIL: " << what << '\n';
    ++failures;
  }
}

struct Look {
  float perspective = 0.002f;
  std::uint32_t card = 0x8040ffffu;
};

// A wallpaper and a tilted card with a label, like classic's shelf.
void recordTilted(Context& ctx, Look look) {
  ctx.setSize({320, 240});
  ctx.beginFrame();
  ctx.setFillColor(0x204060ffu);
  ctx.fill(Rect{{0, 0}, {320, 240}});
  GroupParams p;
  Mat4 t = Mat4::identity();
  t.m[3] = look.perspective;
  t.m[12] = 120.f;
  t.m[13] = 80.f;
  p.transform = t;
  ctx.pushGroup(p);
  ctx.setFillColor(look.card);
  ctx.fillRounded(Rect{{0, 0}, {80, 60}}, Radius(6));
  ctx.setFillColor(0xffffffffu);
  ctx.text({6, 30}, "tilt", 14);
  ctx.popGroup();
  ctx.finish();
}

FrameKey keyOf(const Scene& scene) {
  SceneHashCache cache;
  return frameKeyOf(scene, 2.f, cache);
}

void repeatsWith3D() {
  Context base;
  recordTilted(base, {});
  const FrameKey key = keyOf(base.scene());
  expect(key.reusable, "a 3D scene is reusable");

  RepeatGate gate;
  gate.presented(key);
  expect(!gate.repeats(key), "the first frames always draw");
  for (int i = 0; i < 40; ++i) {
    gate.presented(key);
  }
  Context same;
  recordTilted(same, {});
  expect(gate.repeats(keyOf(same.scene())), "an unchanged 3D scene repeats");

  Context card;
  recordTilted(card, {.card = 0x8040feffu});
  expect(!gate.repeats(keyOf(card.scene())), "a changed card inside the tilt draws");
  Context tilt;
  recordTilted(tilt, {.perspective = 0.0021f});
  expect(!gate.repeats(keyOf(tilt.scene())), "a changed tilt draws");

  gate.presented(keyOf(card.scene()));
  expect(gate.repeats(keyOf(card.scene())), "the new frame then repeats");
  expect(!gate.repeats(key), "the old one no longer does");
}

void foreignNeverRepeats() {
  Context ctx;
  ctx.setSize({64, 64});
  ctx.beginFrame();
  int handle = 0;
  const std::uint32_t video = ctx.wrapNativeTexture(&handle, 16, 16);
  ctx.blit(Rect{{0, 0}, {64, 64}}, Matter::foreign(video));
  ctx.finish();
  const FrameKey key = keyOf(ctx.scene());
  expect(!key.reusable, "foreign content is not reusable");
  RepeatGate gate;
  for (int i = 0; i < 40; ++i) {
    gate.presented(key);
  }
  expect(!gate.repeats(key), "a frame with foreign content always draws");
}

struct Tree {
  Vec2 move{40.f, 30.f};
  std::uint32_t leaf = 0x00ff00ffu;
  std::uint8_t pixel = 10;
};

// root (anchor) -> mover (translated) -> leaf (an image and a fill).
void recordTree(Context& ctx, Tree t) {
  ctx.setSize({200, 200});
  ctx.beginFrame();
  ctx.setFillColor(0x000000ffu);
  ctx.fill(Rect{{0, 0}, {200, 200}});
  const std::vector<std::uint8_t> rgba(4 * 4 * 4, t.pixel);
  const std::uint32_t image = ctx.addImage(4, 4, rgba.data());
  GroupParams mover;
  mover.transform = Mat4::translate(t.move.x, t.move.y);
  ctx.pushGroup(mover);
  ctx.setFillColor(0x804020ffu);
  ctx.fill(Rect{{0, 0}, {50, 50}});
  GroupParams leaf;
  leaf.isolate = true;
  ctx.pushGroup(leaf);
  ctx.setFillColor(t.leaf);
  ctx.fill(Rect{{5, 5}, {20, 20}});
  ctx.blit(Rect{{25, 5}, {20, 20}}, image);
  ctx.popGroup();
  ctx.popGroup();
  ctx.finish();
}

std::vector<SubtreeKey> keysOf(Tree t) {
  Context ctx;
  recordTree(ctx, t);
  SceneHashCache cache;
  return hashSubtrees(ctx.scene(), cache);
}

void subtreeKeys() {
  const std::vector<SubtreeKey> base = keysOf({});
  expect(base.size() == 3, "root, mover and leaf have keys");
  if (base.size() != 3) {
    return;
  }
  const auto same = [](const SubtreeKey& a, const SubtreeKey& b) {
    return a.self == b.self && a.deep == b.deep && a.pixels == b.pixels;
  };
  expect(same(keysOf({})[1], base[1]), "keys are stable");

  const std::vector<SubtreeKey> moved = keysOf({.move = {41.f, 30.f}});
  expect(same(moved[1], base[1]), "a translated Group keeps its keys");
  expect(same(moved[2], base[2]), "and so do its children");
  expect(moved[0].self == base[0].self, "the parent's own content is unchanged");
  expect(moved[0].deep != base[0].deep, "the parent's deep key holds the translation");

  const std::vector<SubtreeKey> leaf = keysOf({.leaf = 0x00fe00ffu});
  expect(leaf[2].self != base[2].self, "a changed fill changes its Group's self");
  expect(leaf[1].self == base[1].self, "a child's change leaves its parent's self");
  expect(leaf[1].deep != base[1].deep, "and changes the parent's deep key");
  expect(leaf[0].deep != base[0].deep, "up to the root");

  const std::vector<SubtreeKey> pixels = keysOf({.pixel = 11});
  expect(
    pixels[2].self == base[2].self && pixels[2].deep == base[2].deep,
    "image content leaves geometry keys"
  );
  expect(pixels[2].pixels != base[2].pixels, "and changes the pixels key");
  expect(pixels[0].pixels != base[0].pixels, "up to the root");
}

}  // namespace

int main() {
  repeatsWith3D();
  foreignNeverRepeats();
  subtreeKeys();
  if (failures) {
    std::cerr << failures << " failure(s)\n";
    return EXIT_FAILURE;
  }
  std::cout << "repeat_test: ok\n";
  return EXIT_SUCCESS;
}
