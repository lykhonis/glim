// Built without ARC: the test autoreleases by hand.
#import <Foundation/Foundation.h>

#include <glim/shell/RunLoop.h>

#include <chrono>
#include <cstdlib>
#include <iostream>

namespace {

bool gone = false;

}  // namespace

@interface GlimAutoreleaseProbe : NSObject
@end

@implementation GlimAutoreleaseProbe
- (void)dealloc {
  gone = true;
  [super dealloc];
}
@end

// Glim runs the macOS run loop itself, so nothing AppKit-side drains the
// autorelease pool: what a task, a display link tick or an event pump
// autoreleases must go with its iteration, or drawables and events pile
// up for the life of the app. No pool wraps main here on purpose.
int main() {
  glim::shell::RunLoop loop;
  bool checked = false;
  loop.scheduleTask([&](glim::shell::RunLoop::TaskContext&) {
    [[[GlimAutoreleaseProbe alloc] init] autorelease];
    loop.scheduleTask([&](glim::shell::RunLoop::TaskContext& next) {
      checked = true;
      next.stop();
    });
    loop.scheduleTimer(std::chrono::duration<float>(0));
  });
  loop.scheduleTimer(std::chrono::duration<float>(0));
  loop.run();
  if (!checked || !gone) {
    std::cerr << "FAIL: an object autoreleased in one iteration outlived it\n";
    return EXIT_FAILURE;
  }
  std::cout << "run_loop_macos_test ok\n";
  return EXIT_SUCCESS;
}
