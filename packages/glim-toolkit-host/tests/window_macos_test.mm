#import <AppKit/AppKit.h>

#include <glim/shell/Application.h>
#include <glim/shell/RunLoop.h>
#include <glim/shell/Window.h>
#include <glim/toolkit/host/Chrome.h>

#include <cstdlib>
#include <iostream>
#include <string>

namespace {

int failures = 0;

void expect(bool ok, const std::string& what) {
  if (!ok) {
    std::cerr << "FAIL: " << what << '\n';
    ++failures;
  }
}

}  // namespace

// The window chrome on a real NSWindow: WindowChrome::close closes the
// window the platform's way, and its WindowClosed ends the run as the
// host's does.
int main() {
  @autoreleasepool {
    glim::shell::Application application;
    glim::shell::Window window;
    window.setSize(320, 200);
    window.show();
    NSWindow* w = ((__bridge NSView*)window.nativeView()).window;

    int closed = 0;
    __block bool timedOut = false;
    window.setEventCallback([&](const glim::shell::Event& e) {
      if (e.type() != glim::shell::EventType::WindowClosed) return;
      ++closed;
      glim::shell::RunLoop().stop();
    });
    // A window that refuses performClose: (no close button) still closes.
    w.styleMask &= ~NSWindowStyleMaskClosable;
    const glim::toolkit::host::WindowChrome chrome = glim::toolkit::host::windowChrome(window);
    glim::shell::RunLoop().scheduleTask([&](glim::shell::RunLoop::TaskContext&) { chrome.close(); }
    );
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 5 * NSEC_PER_SEC), dispatch_get_main_queue(), ^{
      timedOut = true;
      glim::shell::RunLoop().stop();
    });
    application.run();

    expect(!timedOut, "close ends the run");
    expect(closed == 1, "one WindowClosed");
    expect(!w.visible, "the window is gone");
  }
  if (failures == 0) std::cout << "window macos: closed, run ended\n";
  return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
