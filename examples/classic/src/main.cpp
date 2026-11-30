// Classic: a late-2000s desktop, drawn procedurally
// by Glim: an aurora wallpaper under a translucent menu bar, one Notes
// window with owned text fields (focus, undo, edit menu, clipboard, a
// secure field), and the Dock as a tilted glass shelf: icons magnify
// near a pressed pointer, stand over their mirrors, and the shelf
// reflects the window above it.

#include <iostream>

#include "Classic.h"
#include "glim/toolkit.h"
#include "glim/toolkit/host/Host.h"
#include "glim/toolkit/host/Probe.h"

using namespace glim::toolkit;

#ifndef GLIM_GOLDEN
#if defined(__ANDROID__)
extern "C" int glim_app_main(int argc, char** argv) {
#else
int main(int argc, char** argv) {
#endif
  const host::E2eFlags flags = host::parseE2e(argc, argv);
  if (flags.help) {
    std::cout << "usage: glim-classic " << host::kE2eUsage << "\n";
    return 0;
  }
  if (flags.any()) {
    host::TestApp t;
    t.w = glim::classic::kScreen.x;
    t.h = glim::classic::kScreen.y;
    t.build = [&t](const Engine& e) {
      return glim::classic::classicTree(rootScope(e), {t.w, t.h});
    };
    return host::runE2e(t, flags);
  }
  // The tree fills the window; the last frame's size lays it out.
  static glim::Vec2 screen = glim::classic::kScreen;
  return host::run(
    {
      .title = "Classic",
      .width = static_cast<int>(glim::classic::kScreen.x),
      .height = static_cast<int>(glim::classic::kScreen.y),
      .drive = flags.drive,
      .driveTrace = flags.driveTrace,
      .startup = flags.startup,
      .prepare =
        [](glim::paint::Context& ctx, Store&) { screen = ctx.size(); },
    },
    [](const Engine& e) {
      return glim::classic::classicTree(rootScope(e), screen);
    }
  );
}
#endif
