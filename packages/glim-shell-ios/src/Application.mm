#include <glim/shell/Application.h>
#include <glim/shell/Event.h>
#include <glim/shell/Window.h>

#include "WindowRegistry.h"

#include <glim/clock.h>

#include <chrono>

#import <QuartzCore/CADisplayLink.h>
#import <UIKit/UIKit.h>

using glim::shell::Event;
using glim::shell::EventType;
using glim::shell::Window;

@interface GlimDisplayLinkTarget : NSObject
- (void)tick:(CADisplayLink*)link;
@end

@implementation GlimDisplayLinkTarget
- (void)tick:(CADisplayLink*)link {
    Event frame(EventType::Frame);
    frame.setFrameTime(
        glim::steadyAt(link.targetTimestamp, CACurrentMediaTime(), std::chrono::steady_clock::now())
    );
    for (Window* window : glim::shell::detail::shownWindows()) {
        window->dispatch(frame);
    }
}
@end

namespace {

CADisplayLink* gDisplayLink = nil;
GlimDisplayLinkTarget* gDisplayTarget = nil;

void GlimBindWindowsToScene(UIWindowScene* scene) {
    if (!scene) {
        return;
    }
    for (Window* w : glim::shell::detail::shownWindows()) {
        w->attachToScene((__bridge void*)scene);
    }
}

void GlimEnsureDisplayLink() {
    if (gDisplayLink) {
        return;
    }
    gDisplayTarget = [GlimDisplayLinkTarget new];
    gDisplayLink = [CADisplayLink displayLinkWithTarget:gDisplayTarget selector:@selector(tick:)];
    gDisplayLink.preferredFrameRateRange = CAFrameRateRangeDefault;
    [gDisplayLink addToRunLoop:NSRunLoop.mainRunLoop forMode:NSRunLoopCommonModes];
}

void GlimPauseDisplayLink(BOOL paused) {
    gDisplayLink.paused = paused;
}

}  // namespace

@interface GlimSceneDelegate : UIResponder <UIWindowSceneDelegate>
@property(nonatomic, strong) UIWindow* window;
@end

@implementation GlimSceneDelegate
- (void)scene:(UIScene*)scene willConnectToSession:(UISceneSession*)session
      options:(UISceneConnectionOptions*)options {
    (void)session;
    (void)options;
    UIWindowScene* ws = [scene isKindOfClass:[UIWindowScene class]] ? (UIWindowScene*)scene : nil;
    if (ws && !self.window) {
        if (ws.windows.count > 0) {
            self.window = ws.windows.firstObject;
        } else {
            self.window = [[UIWindow alloc] initWithWindowScene:ws];
        }
    }
    GlimBindWindowsToScene(ws);
    const auto& shown = glim::shell::detail::shownWindows();
    if (!shown.empty()) {
        UIView* view = (__bridge UIView*)shown.front()->nativeView();
        if (view.window) {
            self.window = view.window;
        }
    }
    GlimEnsureDisplayLink();
}

- (void)sceneDidBecomeActive:(UIScene*)scene {
    if ([scene isKindOfClass:[UIWindowScene class]]) {
        GlimBindWindowsToScene((UIWindowScene*)scene);
    }
    GlimPauseDisplayLink(NO);
}

- (void)sceneWillResignActive:(UIScene*)scene {
    (void)scene;
}

- (void)sceneDidEnterBackground:(UIScene*)scene {
    (void)scene;
    GlimPauseDisplayLink(YES);
}

- (void)sceneWillEnterForeground:(UIScene*)scene {
    (void)scene;
    GlimPauseDisplayLink(NO);
}
@end

@interface GlimAppDelegate : UIResponder <UIApplicationDelegate>
@end

@implementation GlimAppDelegate

- (BOOL)application:(UIApplication*)application didFinishLaunchingWithOptions:(NSDictionary*)launchOptions {
    (void)application;
    (void)launchOptions;
#if !TARGET_OS_TV
    [UIDevice.currentDevice beginGeneratingDeviceOrientationNotifications];
#endif
    GlimEnsureDisplayLink();
    GlimPauseDisplayLink(YES);
    return YES;
}

- (UISceneConfiguration*)application:(UIApplication*)application
configurationForConnectingSceneSession:(UISceneSession*)connectingSceneSession
                             options:(UISceneConnectionOptions*)options {
    (void)application;
    (void)options;
    UISceneConfiguration* cfg =
        [[UISceneConfiguration alloc] initWithName:@"Default" sessionRole:connectingSceneSession.role];
    cfg.delegateClass = [GlimSceneDelegate class];
    cfg.sceneClass = [UIWindowScene class];
    return cfg;
}

- (void)applicationDidEnterBackground:(UIApplication*)application {
    (void)application;
    GlimPauseDisplayLink(YES);
}

- (void)applicationWillEnterForeground:(UIApplication*)application {
    (void)application;
    GlimPauseDisplayLink(NO);
}

@end

namespace glim::shell {

Application::Application() = default;

Application::~Application() = default;

void Application::run() {
    (void)[GlimSceneDelegate class];
    char name[] = "glim";
    char* argv[] = {name, nullptr};
    @autoreleasepool {
        UIApplicationMain(1, argv, nil, NSStringFromClass([GlimAppDelegate class]));
    }
}

}  // namespace glim::shell
