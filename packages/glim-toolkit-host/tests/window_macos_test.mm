#import <AppKit/AppKit.h>

#include <glim/shell/Application.h>
#include <glim/shell/RunLoop.h>
#include <glim/shell/Window.h>
#include <glim/paint/Context.h>
#include <glim/toolkit/host/Chrome.h>
#include <glim/toolkit/host/A11y.h>
#include <glim/toolkit/host/Seats.h>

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

// The window chrome on a real NSWindow: the traffic lights hide and show
// together, and WindowChrome::close closes the window the platform's way,
// its WindowClosed ending the run as the host's does.
int main() {
  @autoreleasepool {
    glim::shell::Application application;
    glim::shell::Window window;
    window.setSize(320, 200);
    window.show();
    NSWindow* w = ((__bridge NSView*)window.nativeView()).window;
    const glim::toolkit::host::WindowChrome chrome = glim::toolkit::host::windowChrome(window);

    const auto shown = [&] {
      int n = 0;
      for (NSWindowButton b : {NSWindowCloseButton, NSWindowMiniaturizeButton, NSWindowZoomButton})
        n += ![w standardWindowButton:b].hidden;
      return n;
    };
    expect(shown() == 3, "the buttons show by default");
    chrome.buttonsVisible(false);
    expect(shown() == 0, "hidden, all three");
    chrome.buttonsVisible(true);
    expect(shown() == 3, "shown again");

    // The OS's display settings reach the Store: the notification AppKit
    // posts when they change re-reads them. The Store starts on their
    // opposite, so only a re-read can make it match.
    {
      using glim::toolkit::A11yPref;
      const glim::shell::A11yPrefs os = window.a11yPrefs();
      NSWorkspace* ws = NSWorkspace.sharedWorkspace;
      expect(
        os.reduceMotion == ws.accessibilityDisplayShouldReduceMotion &&
          os.highContrast == ws.accessibilityDisplayShouldIncreaseContrast &&
          os.reduceTransparency == ws.accessibilityDisplayShouldReduceTransparency,
        "a11yPrefs reads NSWorkspace"
      );
      glim::toolkit::Store store;
      store.setPrefs(glim::toolkit::host::a11yPrefs({
        .reduceMotion = !os.reduceMotion,
        .highContrast = !os.highContrast,
        .reduceTransparency = !os.reduceTransparency,
      }));
      int changes = 0;
      window.setEventCallback([&](const glim::shell::Event& e) {
        if (e.type() != glim::shell::EventType::A11yPrefsChanged) return;
        ++changes;
        store.setPrefs(glim::toolkit::host::a11yPrefs(window.a11yPrefs()));
      });
      [ws.notificationCenter
        postNotificationName:NSWorkspaceAccessibilityDisplayOptionsDidChangeNotification
                      object:ws];
      expect(changes == 1, "one change event per notification");
      expect(
        store.prefs() == glim::toolkit::host::a11yPrefs(os), "the Store holds the OS's settings"
      );
      window.setEventCallback({});
    }

    // A Seat with no view factory stays a hole: tracked, no native view.
    {
      NSView* content = (__bridge NSView*)window.nativeView();
      const NSUInteger before = content.subviews.count;
      glim::paint::Context ctx;
      ctx.setSize({320, 200});
      ctx.beginFrame();
      ctx.slot(glim::Rect{{10, 20}, {100, 40}}, 7);
      ctx.finish();
      glim::toolkit::host::EmbedFrames attached;
      glim::toolkit::host::syncSeats(window, ctx.scene(), attached);
      expect(attached.count(7) == 1, "the seat is tracked");
      expect(content.subviews.count == before, "no view is made for it");
      glim::toolkit::host::syncSeats(window, glim::paint::Scene{}, attached);
      expect(attached.empty(), "and untracked when it goes");
    }

    int closed = 0;
    __block bool timedOut = false;
    window.setEventCallback([&](const glim::shell::Event& e) {
      if (e.type() != glim::shell::EventType::WindowClosed) return;
      ++closed;
      glim::shell::RunLoop().stop();
    });
    // A window that refuses performClose: (no close button) still closes.
    w.styleMask &= ~NSWindowStyleMaskClosable;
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
  if (failures == 0) std::cout << "window macos: buttons hid and showed, closed, run ended\n";
  return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
