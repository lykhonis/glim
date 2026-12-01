#include <glim/paint/Context.h>
#include <glim/paint/FramePacket.h>

#include <cstdlib>
#include <iostream>

int main() {
  glim::paint::Context ctx;
  ctx.setSize({720, 480});
  ctx.beginFrame();
  ctx.setFillColor(0x334c4cff);
  ctx.fill(glim::Rect::fromSize({720, 480}));
  ctx.translate({100, 50});
  ctx.setFillColor(0xac6363ff);
  ctx.fill(glim::Rect::fromSize({400, 300}));
  ctx.finish();

  const glim::paint::FramePacket packet = glim::paint::encode(ctx.scene());
  if (packet.quads.size() != 2) {
    std::cerr << "expected 2 quads, got " << packet.quads.size() << '\n';
    return EXIT_FAILURE;
  }
  if (!packet.isolates.empty()) {
    std::cerr << "opaque hello should not isolate\n";
    return EXIT_FAILURE;
  }

  glim::paint::Context fade;
  fade.setSize({100, 100});
  fade.beginFrame();
  glim::paint::GroupParams g;
  g.opacity = 0.5f;
  g.isolate = true;
  g.bounds = glim::Rect::fromSize({100, 20});
  fade.pushGroup(g);
  fade.setFillColor(0xffffffff);
  fade.fill(glim::Rect::fromSize({100, 20}));
  fade.popGroup();
  fade.finish();
  const glim::paint::FramePacket iso = glim::paint::encode(fade.scene());
  if (iso.isolates.size() != 1) {
    std::cerr << "expected 1 isolate\n";
    return EXIT_FAILURE;
  }
  const glim::paint::FramePacket iso2 = glim::paint::encode(fade.scene(), 2.f);
  if (iso2.isolates.size() != 1 || iso2.isolates[0].contentW != 200 ||
      iso2.isolates[0].contentH != 40) {
    std::cerr << "isolate size should be ceil(bounds * pixelRatio)\n";
    return EXIT_FAILURE;
  }

  glim::paint::Context frost;
  frost.setSize({80, 40});
  frost.beginFrame();
  frost.setFillColor(0xff0000ff);
  frost.fill(glim::Rect::fromSize({80, 40}));
  glim::paint::GroupParams blur;
  blur.backdropBlur = 16.f;
  blur.bounds = glim::Rect{{8, 4}, {32, 16}};
  frost.pushGroup(blur);
  frost.setFillColor(0xffffff66);
  frost.fill(glim::Rect{{8, 4}, {32, 16}});
  frost.popGroup();
  frost.finish();
  const glim::paint::FramePacket frostPkt = glim::paint::encode(frost.scene(), 1.f);
  if (frostPkt.isolates.size() != 1 || frostPkt.isolates[0].backdropSigma != 16.f) {
    std::cerr << "backdrop isolate should carry snapped sigma\n";
    return EXIT_FAILURE;
  }
  if (frostPkt.stats.backdropCount != 1) {
    std::cerr << "expected one backdrop pyramid\n";
    return EXIT_FAILURE;
  }

  glim::paint::Context lens;
  lens.setSize({80, 40});
  lens.beginFrame();
  lens.setFillColor(0xff0000ff);
  lens.fill(glim::Rect::fromSize({80, 40}));
  glim::paint::GroupParams bend;
  bend.backdropBlur = 8.f;
  bend.clipRadius = glim::Radius{8.f};
  bend.bounds = glim::Rect{{8, 4}, {32, 16}};
  lens.pushGroup(bend);
  lens.popGroup();
  lens.finish();
  const glim::paint::FramePacket lensPkt = glim::paint::encode(lens.scene(), 1.f);
  if (lensPkt.isolates.size() != 1 || lensPkt.isolates[0].backdropRadius != 8.f) {
    std::cerr << "bend isolate should carry radius and bend\n";
    return EXIT_FAILURE;
  }
  const auto& li = lensPkt.isolates[0];
  if (li.backdropPills.size() != 1 || li.backdropU1 <= li.backdropU0 ||
      li.backdropV1 <= li.backdropV0) {
    std::cerr << "bend isolate should map dest UV and carry a pill\n";
    return EXIT_FAILURE;
  }

  glim::paint::Context merge;
  merge.setSize({80, 40});
  merge.beginFrame();
  merge.setFillColor(0xff0000ff);
  merge.fill(glim::Rect::fromSize({80, 40}));
  glim::paint::GroupParams blob;
  blob.backdropBlur = 8.f;
  blob.bounds = glim::Rect{{8, 8}, {56, 20}};
  merge.pushGroup(blob);
  merge.fillRounded(glim::Rect{{8, 8}, {20, 20}}, glim::Radius{10.f});
  merge.fillRounded(glim::Rect{{36, 8}, {20, 20}}, glim::Radius{10.f});
  merge.popGroup();
  merge.finish();
  const glim::paint::FramePacket mergePkt = glim::paint::encode(merge.scene(), 1.f);
  if (mergePkt.isolates.size() != 1 || mergePkt.isolates[0].backdropPills.size() != 2) {
    std::cerr << "merge isolate should keep both pills\n";
    return EXIT_FAILURE;
  }

  glim::paint::Context round;
  round.setSize({64, 64});
  round.beginFrame();
  round.setFillColor(0xff0000ff);
  round.fillRounded(glim::Rect::fromSize({40, 40}), glim::Radius{8.f});
  round.finish();
  const glim::paint::FramePacket strips = glim::paint::encode(round.scene());
  if (strips.quads.size() < 4) {
    std::cerr << "rounded fill should flatten to strips, got " << strips.quads.size() << '\n';
    return EXIT_FAILURE;
  }
  if (!strips.isolates.empty()) {
    std::cerr << "rounded fill should not isolate\n";
    return EXIT_FAILURE;
  }

  glim::paint::Context clip;
  clip.setSize({100, 40});
  clip.beginFrame();
  clip.setFillColor(0xff0000ff);
  clip.fill(glim::Rect::fromSize({100, 40}));
  glim::paint::GroupParams p;
  p.clip = glim::Rect{{10, 0}, {40, 40}};
  clip.pushGroup(p);
  clip.setFillColor(0x00ff00ff);
  clip.fill(glim::Rect{{0, 0}, {80, 40}});
  clip.popGroup();
  clip.finish();
  const glim::paint::FramePacket clipped = glim::paint::encode(clip.scene());
  if (!clipped.isolates.empty()) {
    std::cerr << "clip-only group should not isolate\n";
    return EXIT_FAILURE;
  }
  if (clipped.quads.size() < 2) {
    std::cerr << "clip encode should keep background and clipped content\n";
    return EXIT_FAILURE;
  }

  // An isolate is only as large as what its clip lets show, plus one
  // texel of margin each side, on the content's texel grid.
  glim::paint::Context cut;
  cut.setSize({100, 40});
  cut.beginFrame();
  glim::paint::GroupParams faded;
  faded.opacity = 0.5f;
  faded.clip = glim::Rect{{10.25f, 0}, {40, 30}};
  cut.pushGroup(faded);
  cut.setFillColor(0x00ff00ff);
  cut.fill(glim::Rect{{0, 0}, {200, 40}});
  cut.popGroup();
  // A clip wider than the content leaves the content's size.
  faded.clip = glim::Rect{{0, 0}, {300, 100}};
  cut.pushGroup(faded);
  cut.fill(glim::Rect{{20, 10}, {30, 20}});
  cut.popGroup();
  // A clip inside the isolate, as clip() under fade() records it.
  glim::paint::GroupParams outer;
  outer.opacity = 0.5f;
  cut.pushGroup(outer);
  glim::paint::GroupParams inner;
  inner.clip = glim::Rect{{10.25f, 0}, {40, 30}};
  cut.pushGroup(inner);
  cut.fill(glim::Rect{{0, 0}, {200, 40}});
  cut.popGroup();
  cut.popGroup();
  cut.finish();
  const glim::paint::FramePacket cutPkt = glim::paint::encode(cut.scene(), 2.f);
  if (cutPkt.isolates.size() != 3) {
    std::cerr << "expected 3 clipped isolates\n";
    return EXIT_FAILURE;
  }
  const float texel = 0.5f;
  for (const glim::paint::Isolate* narrow : {&cutPkt.isolates[0], &cutPkt.isolates[2]}) {
    if (narrow->destX > 10.25f || narrow->destX < 10.25f - 2 * texel ||
        narrow->destX + narrow->destW < 50.25f ||
        narrow->destX + narrow->destW > 50.25f + 2 * texel || narrow->destY != 0.f ||
        narrow->destH < 30.f || narrow->destH > 30.f + 2 * texel ||
        narrow->contentW != static_cast<int>(narrow->destW * 2.f) ||
        narrow->destX / texel != static_cast<float>(static_cast<int>(narrow->destX / texel))) {
      std::cerr << "a clipped isolate should be sized to its clip on the content's texel grid\n";
      return EXIT_FAILURE;
    }
  }
  const glim::paint::Isolate& wide = cutPkt.isolates[1];
  if (wide.contentW != 60 || wide.contentH != 40 || wide.destX != 20.f) {
    std::cerr << "a clip wider than its content should not grow the isolate\n";
    return EXIT_FAILURE;
  }

  glim::paint::Context slot;
  slot.setSize({40, 40});
  slot.beginFrame();
  slot.setFillColor(0xff0000ff);
  slot.fill(glim::Rect::fromSize({40, 40}));
  slot.slot(glim::Rect{{4, 4}, {8, 8}}, 1);
  slot.finish();
  const glim::paint::FramePacket hole = glim::paint::encode(slot.scene());
  if (hole.quads.size() != 1) {
    std::cerr << "SlotHole should not encode coverage, got " << hole.quads.size() << " quads\n";
    return EXIT_FAILURE;
  }
  if (!hole.isolates.empty()) {
    std::cerr << "SlotHole should not isolate\n";
    return EXIT_FAILURE;
  }

  glim::paint::Context pills;
  pills.setSize({120, 40});
  pills.beginFrame();
  pills.setFillColor(0xff0000ff);
  pills.fill(glim::Rect::fromSize({120, 40}));
  glim::paint::GroupParams plate;
  plate.backdropBlur = 8.f;
  plate.bounds = glim::Rect{{4, 4}, {112, 32}};
  pills.pushGroup(plate);
  for (int i = 0; i < 6; ++i) {
    pills.fillRounded(
      glim::Rect{{8.f + static_cast<float>(i) * 18.f, 8.f}, {16, 16}}, glim::Radius{8.f}
    );
  }
  pills.popGroup();
  pills.finish();
  const glim::paint::FramePacket pillPkt = glim::paint::encode(pills.scene(), 1.f);
  if (pillPkt.isolates.size() != 1 || pillPkt.isolates[0].backdropPills.size() != 4) {
    std::cerr << "backdrop pills cap at 4\n";
    return EXIT_FAILURE;
  }
  if (pillPkt.isolates[0].quads.empty()) {
    std::cerr << "rounded fills beyond the pill cap must survive as content\n";
    return EXIT_FAILURE;
  }

  glim::paint::Context tilt;
  tilt.setSize({120, 60});
  tilt.beginFrame();
  tilt.setFillColor(0xff0000ff);
  tilt.fill(glim::Rect::fromSize({120, 60}));
  glim::paint::GroupParams persp;
  persp.transform.m[11] = -1.f / 800.f;
  persp.bounds = glim::Rect{{10, 10}, {100, 20}};
  tilt.pushGroup(persp);
  tilt.setFillColor(0xffffffff);
  tilt.fill(glim::Rect{{10, 10}, {100, 20}});
  tilt.popGroup();
  tilt.finish();
  const glim::paint::FramePacket tiltPkt = glim::paint::encode(tilt.scene(), 2.f);
  if (tiltPkt.isolates.size() != 1) {
    std::cerr << "pure 3d group should isolate\n";
    return EXIT_FAILURE;
  }
  if (tiltPkt.isolates[0].contentW != 100 || tiltPkt.isolates[0].contentH != 20) {
    std::cerr << "pure 3d isolate should be half res, got " << tiltPkt.isolates[0].contentW << "x"
              << tiltPkt.isolates[0].contentH << '\n';
    return EXIT_FAILURE;
  }
  if (tiltPkt.stats.isolateCount != 1) {
    std::cerr << "half res must not change isolate count\n";
    return EXIT_FAILURE;
  }

  glim::paint::Context tiltBackdrop;
  tiltBackdrop.setSize({120, 60});
  tiltBackdrop.beginFrame();
  tiltBackdrop.setFillColor(0xff0000ff);
  tiltBackdrop.fill(glim::Rect::fromSize({120, 60}));
  glim::paint::GroupParams perspFrost;
  perspFrost.transform.m[11] = -1.f / 800.f;
  perspFrost.backdropBlur = 8.f;
  perspFrost.bounds = glim::Rect{{10, 10}, {100, 20}};
  tiltBackdrop.pushGroup(perspFrost);
  tiltBackdrop.setFillColor(0xffffff66);
  tiltBackdrop.fill(glim::Rect{{10, 10}, {100, 20}});
  tiltBackdrop.popGroup();
  tiltBackdrop.finish();
  const glim::paint::FramePacket tiltFrostPkt = glim::paint::encode(tiltBackdrop.scene(), 2.f);
  if (tiltFrostPkt.isolates.size() != 1 || tiltFrostPkt.isolates[0].contentW != 200 ||
      tiltFrostPkt.isolates[0].contentH != 40) {
    std::cerr << "3d plus backdrop should stay full res\n";
    return EXIT_FAILURE;
  }

  glim::paint::Context shadowCtx;
  shadowCtx.setSize({80, 40});
  shadowCtx.beginFrame();
  shadowCtx.setFillColor(0xffffffff);
  shadowCtx.fill(glim::Rect::fromSize({80, 40}));
  glim::paint::GroupParams shadowG;
  glim::paint::ShadowBlur sb;
  sb.sigma = 8.f;
  sb.offset = {4.f, 4.f};
  sb.color = glim::Color{0, 0, 0, 128};
  shadowG.shadow = sb;
  shadowG.bounds = glim::Rect{{8, 4}, {48, 24}};
  shadowCtx.pushGroup(shadowG);
  shadowCtx.setFillColor(0xff0000ff);
  shadowCtx.fillRounded(glim::Rect{{16, 8}, {24, 16}}, glim::Radius{4.f});
  shadowCtx.popGroup();
  shadowCtx.finish();
  const glim::paint::FramePacket shadowPkt = glim::paint::encode(shadowCtx.scene(), 1.f);
  if (shadowPkt.isolates.size() != 1 || !shadowPkt.isolates[0].hasShadow) {
    std::cerr << "shadow group should encode one shadow isolate\n";
    return EXIT_FAILURE;
  }
  if (shadowPkt.isolates[0].contentSigma != 0.f) {
    std::cerr << "shadow isolate should not carry content sigma\n";
    return EXIT_FAILURE;
  }
  if (shadowPkt.stats.shadowPassCount != 1) {
    std::cerr << "expected one shadow pass\n";
    return EXIT_FAILURE;
  }

  glim::paint::Context contentCtx;
  contentCtx.setSize({80, 40});
  contentCtx.beginFrame();
  contentCtx.setFillColor(0x000000ff);
  contentCtx.fill(glim::Rect::fromSize({80, 40}));
  glim::paint::GroupParams contentG;
  contentG.contentBlur = 8.f;
  contentG.bounds = glim::Rect{{8, 4}, {48, 24}};
  contentCtx.pushGroup(contentG);
  contentCtx.setFillColor(0xffffffff);
  contentCtx.fill(glim::Rect{{16, 8}, {24, 16}});
  contentCtx.popGroup();
  contentCtx.finish();
  const glim::paint::FramePacket contentPkt = glim::paint::encode(contentCtx.scene(), 1.f);
  if (contentPkt.isolates.size() != 1 || contentPkt.isolates[0].hasShadow) {
    std::cerr << "content blur group should encode without shadow\n";
    return EXIT_FAILURE;
  }
  if (contentPkt.isolates[0].contentSigma <= 0.f) {
    std::cerr << "content isolate should carry content sigma\n";
    return EXIT_FAILURE;
  }
  if (contentPkt.stats.contentBlurCount != 1) {
    std::cerr << "expected one content blur pass\n";
    return EXIT_FAILURE;
  }

  // Disjoint nested clips leave nothing to show: no shape and no isolate.
  glim::paint::Context emptyCtx;
  emptyCtx.setSize({200, 100});
  emptyCtx.beginFrame();
  glim::paint::GroupParams left;
  left.clip = glim::Rect{{0, 0}, {80, 100}};
  emptyCtx.pushGroup(left);
  emptyCtx.setFillColor(0x302060ff);
  emptyCtx.fill(glim::Rect{{10, 10}, {60, 60}});
  glim::paint::GroupParams right;
  right.clip = glim::Rect{{120, 0}, {80, 100}};
  emptyCtx.pushGroup(right);
  emptyCtx.setFillColor(0xe0604aff);
  emptyCtx.fillRounded(glim::Rect{{0, 0}, {200, 100}}, glim::Radius{12.f});
  glim::paint::GroupParams half;
  half.opacity = 0.5f;
  emptyCtx.pushGroup(half);
  emptyCtx.fill(glim::Rect{{0, 20}, {200, 20}});
  emptyCtx.popGroup();
  emptyCtx.popGroup();
  emptyCtx.popGroup();
  emptyCtx.finish();
  const glim::paint::FramePacket emptyPkt = glim::paint::encode(emptyCtx.scene(), 1.f);
  if (emptyPkt.quads.size() != 1 || !emptyPkt.isolates.empty()) {
    std::cerr << "disjoint clips should keep only the outer fill, got " << emptyPkt.quads.size()
              << " quads and " << emptyPkt.isolates.size() << " isolates\n";
    return EXIT_FAILURE;
  }

  // An isolate keeps the clips around it: at the top level in logical
  // units, and inside a clipped tilt in that isolate's surface units.
  // Each opacity group overlaps itself, so merge cannot fold it away.
  glim::paint::Context nestedCtx;
  nestedCtx.setSize({200, 100});
  nestedCtx.beginFrame();
  glim::paint::GroupParams plain;
  plain.clip = glim::Rect{{20, 20}, {60, 60}};
  plain.clipRadius = glim::Radius{6.f};
  nestedCtx.pushGroup(plain);
  nestedCtx.setFillColor(0x302060ff);
  nestedCtx.fill(glim::Rect{{30, 30}, {40, 40}});
  glim::paint::GroupParams opaque50;
  opaque50.opacity = 0.5f;
  nestedCtx.pushGroup(opaque50);
  nestedCtx.fill(glim::Rect{{0, 40}, {100, 20}});
  nestedCtx.fill(glim::Rect{{40, 30}, {20, 40}});
  nestedCtx.popGroup();
  nestedCtx.popGroup();
  glim::paint::GroupParams clippedTilt;
  clippedTilt.clip = glim::Rect{{120, 20}, {60, 60}};
  clippedTilt.transform = glim::Mat4::translate(150, 50) * glim::Mat4::perspective(300) *
                          glim::Mat4::rotateY(0.4f) * glim::Mat4::translate(-150, -50);
  nestedCtx.pushGroup(clippedTilt);
  nestedCtx.fill(glim::Rect{{120, 20}, {60, 60}});
  nestedCtx.pushGroup(opaque50);
  nestedCtx.fill(glim::Rect{{100, 40}, {100, 20}});
  nestedCtx.fill(glim::Rect{{140, 30}, {20, 40}});
  nestedCtx.popGroup();
  nestedCtx.popGroup();
  nestedCtx.finish();
  const glim::paint::FramePacket nestedPkt = glim::paint::encode(nestedCtx.scene(), 1.f);
  const auto sameRect = [](const glim::Rect& a, const glim::Rect& b) {
    return a.origin.x == b.origin.x && a.origin.y == b.origin.y && a.size.x == b.size.x &&
           a.size.y == b.size.y;
  };
  if (nestedPkt.isolates.size() != 2 ||
      !sameRect(nestedPkt.isolates[0].clip, glim::Rect{{20, 20}, {60, 60}}) ||
      nestedPkt.isolates[0].clipRadius.lt != 6.f || nestedPkt.isolates[1].isolates.size() != 1) {
    std::cerr << "an isolate under a clip should carry it\n";

    return EXIT_FAILURE;
  }
  const glim::paint::Isolate& tilted = nestedPkt.isolates[1];
  const glim::paint::Isolate& nested = tilted.isolates[0];
  if (tilted.clip.size.x != 0.f || nested.clip.size.x <= 0.f ||
      nested.clip.size.x > tilted.surface.x || nested.clip.size.y > tilted.surface.y) {
    std::cerr << "an isolate in a clipped tilt should carry the clip in surface units\n";
    return EXIT_FAILURE;
  }

  std::cout << "encode_test ok\n";
  return EXIT_SUCCESS;
}
