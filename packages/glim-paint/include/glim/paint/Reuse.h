#pragma once

#include <glim/math.h>
#include <glim/paint/FramePacket.h>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <unordered_map>
#include <vector>

namespace glim::paint {

// Structural hash identity (translation normalized); foreign content is volatile.
// Single-threaded: one ReuseCache per encode stream.
class ReuseCache {
 public:
  ReuseCache();
  ~ReuseCache();
  ReuseCache(const ReuseCache&) = delete;
  ReuseCache& operator=(const ReuseCache&) = delete;

  // Hit: cached quads reused with rewritten origins; miss: full merge+encode.
  FramePacket encode(const Scene& scene, float pixelRatio = 1.0f);

  void clear();
  std::size_t size() const;

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

// Memoized per-image fingerprints; slots are append-only, validated against the live slot.
struct SceneHashCache {
  struct Entry {
    const StoredImage* ptr = nullptr;
    int w = 0;
    int h = 0;
    std::size_t bytes = 0;
    std::uint64_t fp = 0;
  };
  std::unordered_map<std::uint32_t, Entry> images;
};

// A Group's keys. self: its params (its own translation left out), its
// shapes and where its children sit in its order. deep: self, then each
// child's translation and deep key. pixels: deep plus what only pixels
// show (image content, foreign handles). Geometry keys hold image ids and
// sizes only, so a new glyph in the atlas leaves them.
struct SubtreeKey {
  std::uint64_t self = 0;
  std::uint64_t deep = 0;
  std::uint64_t pixels = 0;
};

// Every Group's keys in visit order (visitGroup), the root first.
std::vector<SubtreeKey> hashSubtrees(const Scene& scene, SceneHashCache& cache);

// Translation-normalized structural hash; out params optional.
std::uint64_t hashSceneStructure(
  const Scene& scene,
  float pixelRatio,
  Vec2* outOrigin = nullptr,
  bool* outHasForeign = nullptr,
  bool* outHas3D = nullptr
);
std::uint64_t hashSceneStructure(
  const Scene& scene,
  float pixelRatio,
  SceneHashCache& cache,
  Vec2* outOrigin = nullptr,
  bool* outHasForeign = nullptr,
  bool* outHas3D = nullptr
);

// What decides whether a frame repeats the last one presented.
struct FrameKey {
  std::uint64_t hash = 0;
  Vec2 origin{};
  Vec2 logical{};
  float prBucket = 1.f;
  // Foreign content changes without the Scene changing.
  bool reusable = false;
};

FrameKey frameKeyOf(const Scene& scene, float pixelRatio, SceneHashCache& cache);

// Whether a frame would show exactly what the last presented one shows.
// It needs only the Scene, so a present loop asks before it takes a
// drawable; a loop handed a drawable must present a full frame instead.
class RepeatGate {
 public:
  bool repeats(const FrameKey& key) const;
  // A frame with this key was encoded and presented.
  void presented(const FrameKey& key);

 private:
  // The first frames always draw: a surface may not show the first ones
  // it is given (the web's first paint).
  static constexpr unsigned kWarmupFrames = 30;
  FrameKey last_{};
  bool hasLast_ = false;
  unsigned presented_ = 0;
};

FramePacket encodeWithReuse(const Scene& scene, ReuseCache& cache, float pixelRatio = 1.0f);

}  // namespace glim::paint
