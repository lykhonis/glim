#include <glim/shell/Application.h>
#include <glim/shell/Event.h>
#include <glim/shell/RunLoop.h>
#include <glim/shell/Window.h>

#import "GlimView.h"
#include "WindowRegistry.h"

#import <AppKit/AppKit.h>
#import <CoreVideo/CoreVideo.h>
#import <QuartzCore/CADisplayLink.h>

#include <atomic>
#include <chrono>

#include <glim/clock.h>

using glim::shell::Event;
using glim::shell::EventType;
using glim::shell::Window;

namespace {

id gDisplayLink = nil;
CVDisplayLinkRef gCVLink = nullptr;
std::atomic_bool gCVFramePosted{false};

// `due`: when the frame is due on screen, on the CACurrentMediaTime clock;
// zero when unknown.
void GlimDispatchFrame(double due = 0) {
  Event frame(EventType::Frame);
  if (due > 0) {
    frame.setFrameTime(glim::steadyAt(due, CACurrentMediaTime(), std::chrono::steady_clock::now()));
  }
  for (Window* window : glim::shell::detail::shownWindows()) {
    window->dispatch(frame);
  }
}

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
CVReturn GlimCVLinkCallback(
    CVDisplayLinkRef, const CVTimeStamp*, const CVTimeStamp* output, CVOptionFlags, CVOptionFlags*, void*
) {
  bool expected = false;
  if (!gCVFramePosted.compare_exchange_strong(expected, true)) {
    return kCVReturnSuccess;
  }
  // Host time ticks mach_absolute_time, the clock CACurrentMediaTime reads.
  const double due = static_cast<double>(output->hostTime) / CVGetHostClockFrequency();
  dispatch_async(dispatch_get_main_queue(), ^{
    gCVFramePosted.store(false);
    @autoreleasepool {
      GlimDispatchFrame(due);
    }
  });
  return kCVReturnSuccess;
}
#pragma clang diagnostic pop

}  // namespace

@interface GlimDisplayLinkTarget : NSObject
- (void)tick:(id)link;
@end

@implementation GlimDisplayLinkTarget
- (void)tick:(id)link {
  // Ticks come between the run loop iteration's pools.
  @autoreleasepool {
    if (@available(macOS 14.0, *)) {
      GlimDispatchFrame(((CADisplayLink*)link).targetTimestamp);
    }
  }
}
@end

namespace {

GlimDisplayLinkTarget* gDisplayTarget = nil;

void GlimSetDisplayLinkPaused(BOOL paused);

bool GlimShouldPauseDisplayLink() {
  if (NSApp.hidden) {
    return true;
  }
  for (Window* w : glim::shell::detail::shownWindows()) {
    NSView* view = (__bridge NSView*)w->nativeView();
    NSWindow* window = view ? view.window : nil;
    if (window && window.isVisible && !window.miniaturized) {
      return false;
    }
  }
  return true;
}

void GlimSyncDisplayLinkPaused() {
  GlimSetDisplayLinkPaused(GlimShouldPauseDisplayLink() ? YES : NO);
}

void GlimEnsureDisplayLink() {
  if (gDisplayLink || gCVLink) {
    return;
  }
  if (@available(macOS 14.0, *)) {
    gDisplayTarget = [GlimDisplayLinkTarget new];
    if (NSScreen.mainScreen) {
      gDisplayLink = [NSScreen.mainScreen displayLinkWithTarget:gDisplayTarget
                                                       selector:@selector(tick:)];
    }
    if (gDisplayLink) {
      CADisplayLink* link = gDisplayLink;
      link.preferredFrameRateRange = CAFrameRateRangeDefault;
      [link addToRunLoop:NSRunLoop.mainRunLoop forMode:NSRunLoopCommonModes];
      return;
    }
  }
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
  if (CVDisplayLinkCreateWithActiveCGDisplays(&gCVLink) != kCVReturnSuccess) {
    gCVLink = nullptr;
    return;
  }
  CVDisplayLinkSetOutputCallback(gCVLink, &GlimCVLinkCallback, nullptr);
  CVDisplayLinkStart(gCVLink);
#pragma clang diagnostic pop
}

void GlimSetDisplayLinkPaused(BOOL paused) {
  if (@available(macOS 14.0, *)) {
    CADisplayLink* link = gDisplayLink;
    link.paused = paused;
  }
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
  if (gCVLink) {
    if (paused) {
      CVDisplayLinkStop(gCVLink);
    } else {
      CVDisplayLinkStart(gCVLink);
    }
  }
#pragma clang diagnostic pop
}

void GlimStopDisplayLink() {
  if (@available(macOS 14.0, *)) {
    CADisplayLink* link = gDisplayLink;
    [link invalidate];
    gDisplayLink = nil;
    gDisplayTarget = nil;
  }
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
  if (gCVLink) {
    CVDisplayLinkStop(gCVLink);
    CVDisplayLinkRelease(gCVLink);
    gCVLink = nullptr;
  }
#pragma clang diagnostic pop
}

}  // namespace

@interface GlimApplicationDelegate : NSObject <NSApplicationDelegate>
@end

@implementation GlimApplicationDelegate
- (void)applicationDidFinishLaunching:(NSNotification*)notification {
  (void)notification;
  [NSApp activateIgnoringOtherApps:YES];
  NSNotificationCenter* center = NSNotificationCenter.defaultCenter;
  [center addObserver:self
             selector:@selector(glimSyncDisplayLink:)
                 name:NSWindowDidMiniaturizeNotification
               object:nil];
  [center addObserver:self
             selector:@selector(glimSyncDisplayLink:)
                 name:NSWindowDidDeminiaturizeNotification
               object:nil];
}

- (void)glimSyncDisplayLink:(NSNotification*)notification {
  (void)notification;
  GlimSyncDisplayLinkPaused();
}

- (void)applicationDidBecomeActive:(NSNotification*)notification {
  (void)notification;
  GlimSyncDisplayLinkPaused();
}

// Glim pumps events itself, so terminate: would exit() under the app. Quit
// closes the windows instead, and the host ends its loop as on a close.
- (NSApplicationTerminateReply)applicationShouldTerminate:(NSApplication*)sender {
  for (NSWindow* window in [sender.windows copy]) glim::shell::detail::closeWindow(window);
  return NSTerminateCancel;
}

- (void)applicationDidResignActive:(NSNotification*)notification {
  (void)notification;
}

- (void)applicationDidUnhide:(NSNotification*)notification {
  (void)notification;
  GlimSyncDisplayLinkPaused();
}

- (void)applicationDidHide:(NSNotification*)notification {
  (void)notification;
  GlimSetDisplayLinkPaused(YES);
}
@end

namespace glim::shell {
namespace {

NSMenuItem* item(NSString* title, SEL action, NSString* key, NSEventModifierFlags mods = NSEventModifierFlagCommand) {
  NSMenuItem* i = [[NSMenuItem alloc] initWithTitle:title action:action keyEquivalent:key];
  i.keyEquivalentModifierMask = mods;
  return i;
}

NSMenuItem* submenu(NSString* title, NSArray<NSMenuItem*>* items) {
  NSMenuItem* top = [NSMenuItem new];
  NSMenu* menu = [[NSMenu alloc] initWithTitle:title];
  for (NSMenuItem* i in items) [menu addItem:i];
  top.submenu = menu;
  return top;
}

// The standard macOS menus: their shortcuts reach the first responder, so
// a focused Glim field or a native seat (WebKit) handles Cut, Copy, Paste
// and Select All itself.
NSMenu* makeMenu() {
  NSString* name = NSProcessInfo.processInfo.processName;
  NSMenu* menubar = [NSMenu new];
  [menubar addItem:submenu(name, @[
    item([@"Hide " stringByAppendingString:name], @selector(hide:), @"h"),
    item(@"Hide Others", @selector(hideOtherApplications:), @"h",
         NSEventModifierFlagCommand | NSEventModifierFlagOption),
    item(@"Show All", @selector(unhideAllApplications:), @"", 0),
    [NSMenuItem separatorItem],
    item([@"Quit " stringByAppendingString:name], @selector(terminate:), @"q"),
  ])];
  [menubar addItem:submenu(@"Edit", @[
    item(@"Undo", @selector(undo:), @"z"),
    item(@"Redo", @selector(redo:), @"z", NSEventModifierFlagCommand | NSEventModifierFlagShift),
    [NSMenuItem separatorItem],
    item(@"Cut", @selector(cut:), @"x"),
    item(@"Copy", @selector(copy:), @"c"),
    item(@"Paste", @selector(paste:), @"v"),
    item(@"Select All", @selector(selectAll:), @"a"),
  ])];
  NSMenuItem* window = submenu(@"Window", @[
    item(@"Minimize", @selector(performMiniaturize:), @"m"),
    item(@"Zoom", @selector(performZoom:), @"", 0),
    item(@"Enter Full Screen", @selector(toggleFullScreen:), @"f",
         NSEventModifierFlagCommand | NSEventModifierFlagControl),
    [NSMenuItem separatorItem],
    item(@"Close", @selector(performClose:), @"w"),
  ]);
  [menubar addItem:window];
  NSApp.windowsMenu = window.submenu;
  return menubar;
}

}  // namespace

Application::Application() {
  NSApplication* app = NSApplication.sharedApplication;
  GlimApplicationDelegate* delegate = [GlimApplicationDelegate new];
  app.delegate = delegate;
  app.activationPolicy = NSApplicationActivationPolicyRegular;
  app.mainMenu = makeMenu();
  application_ = (__bridge void*)app;
  delegate_ = (__bridge_retained void*)delegate;
}

Application::~Application() {
  GlimStopDisplayLink();
  if (delegate_) {
    CFRelease(delegate_);
    delegate_ = nullptr;
  }
}

void Application::run() {
  NSApplication* application = (__bridge NSApplication*)application_;
  [application finishLaunching];
  GlimEnsureDisplayLink();
  GlimDispatchFrame();

  RunLoop runLoop;
  runLoop.scheduleRepeatedTask([application](RunLoop::TaskContext&) {
    while (NSEvent* event = [application nextEventMatchingMask:NSEventMaskAny
                                                     untilDate:NSDate.distantPast
                                                        inMode:NSDefaultRunLoopMode
                                                       dequeue:YES]) {
      [application sendEvent:event];
    }
  });
  runLoop.run();
  GlimStopDisplayLink();
}

}  // namespace glim::shell
