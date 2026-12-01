// Pills past a plate's cap are dropped, and the packet encoder counts
// them in Stats instead of dropping them silently.

#include <glim/paint/Context.h>
#include <glim/paint/FramePacket.h>

#include <cstdlib>
#include <iostream>

#include "cap_cases.h"

namespace {

int failures = 0;

void expect(bool ok, const char* what) {
  if (!ok) {
    std::cerr << "FAIL: " << what << '\n';
    ++failures;
  }
}

}  // namespace

int main() {
  {
    glim::paint::Context ctx;
    cap_cases::recordLens(ctx);
    const glim::paint::FramePacket pkt = glim::paint::encode(ctx.scene());
    expect(pkt.stats.glassPillCount == glim::paint::kMaxLensPills, "a plate keeps the cap");
    expect(pkt.stats.droppedLensPills == 1, "the lens pill past the cap is counted");
    expect(pkt.stats.droppedBackdropPills == 0, "no backdrop pill dropped");
  }
  {
    glim::paint::Context ctx;
    cap_cases::recordBackdrop(ctx);
    const glim::paint::FramePacket pkt = glim::paint::encode(ctx.scene());
    expect(pkt.stats.droppedBackdropPills == 1, "the backdrop pill past the cap is counted");
    expect(pkt.stats.droppedLensPills == 0, "no lens pill dropped");
  }
  std::cout << "caps_test: " << (failures ? "FAIL" : "ok") << '\n';
  return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
