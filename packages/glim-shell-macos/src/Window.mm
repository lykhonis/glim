#include <glim/shell/Window.h>

#include "WindowRegistry.h"
#import "GlimView.h"

#include <algorithm>
#include <cmath>
#include <vector>

#import <AppKit/AppKit.h>
#import <QuartzCore/CAMetalLayer.h>

using glim::shell::Event;
using glim::shell::EventType;
using glim::shell::Key;
using glim::shell::Window;

@implementation GlimView {
  Window::EventCallback eventCallback_;
}

- (void)setEventCallback:(Window::EventCallback)callback {
  eventCallback_ = std::move(callback);
}

- (void)dispatchEvent:(const Event&)event {
  if (eventCallback_) {
    eventCallback_(event);
  }
}

- (BOOL)isFlipped {
  return YES;
}

- (BOOL)isAccessibilityElement {
  return NO;
}

- (NSArray*)accessibilityChildren {
  return [self.a11yBridge roots];
}

- (id)accessibilityHitTest:(NSPoint)point {
  id hit = [self.a11yBridge hitTest:point];
  return hit ? hit : self;
}

- (BOOL)isOpaque {
  return YES;
}

- (BOOL)acceptsFirstResponder {
  return YES;
}

- (BOOL)acceptsFirstMouse:(NSEvent*)event {
  (void)event;
  return YES;
}

- (void)keyDown:(NSEvent*)event {
  // A focused field takes every key through the IME and key bindings.
  if (self.textInput.active) {
    [self interpretKeyEvents:@[ event ]];
    return;
  }
  if (event.keyCode == 53) {
    Event e(EventType::KeyDown);
    e.setKey(Key::Escape);
    if (eventCallback_) {
      eventCallback_(e);
    }
    return;
  }
  if (event.keyCode == 36) {
    Event e(EventType::KeyDown);
    e.setKey(Key::Enter);
    if (eventCallback_) {
      eventCallback_(e);
    }
    return;
  }
  [super keyDown:event];
}

- (void)mouseDown:(NSEvent*)event {
  if ([self.slotLayers route:event]) {
    return;
  }
  // A press on Glim's own content takes keys back from a native seat.
  if (self.window.firstResponder != self) {
    [self.window makeFirstResponder:self];
  }
  if (!eventCallback_) {
    return;
  }
  const NSPoint p = [self convertPoint:event.locationInWindow fromView:nil];
  Event e(EventType::PointerDown);
  e.setPoint(static_cast<float>(p.x), static_cast<float>(p.y));
  e.setButton(glim::shell::PointerButton::Left);
  e.setShift((event.modifierFlags & NSEventModifierFlagShift) != 0);
  eventCallback_(e);
}

- (void)mouseDragged:(NSEvent*)event {
  if ([self.slotLayers route:event]) {
    return;
  }
  if (!eventCallback_) {
    return;
  }
  const NSPoint p = [self convertPoint:event.locationInWindow fromView:nil];
  Event e(EventType::PointerMove);
  e.setPoint(static_cast<float>(p.x), static_cast<float>(p.y));
  e.setButton(glim::shell::PointerButton::Left);
  eventCallback_(e);
}

// Hover: moves with no button down, through the view's tracking area.
- (void)mouseMoved:(NSEvent*)event {
  if (!eventCallback_) {
    return;
  }
  const NSPoint p = [self convertPoint:event.locationInWindow fromView:nil];
  Event e(EventType::PointerMove);
  e.setPoint(static_cast<float>(p.x), static_cast<float>(p.y));
  eventCallback_(e);
}

- (void)mouseExited:(NSEvent*)event {
  (void)event;
  if (eventCallback_) {
    eventCallback_(Event(EventType::PointerLeave));
  }
}

- (void)mouseUp:(NSEvent*)event {
  if ([self.slotLayers route:event]) {
    return;
  }
  if (!eventCallback_) {
    return;
  }
  const NSPoint p = [self convertPoint:event.locationInWindow fromView:nil];
  Event e(EventType::PointerUp);
  e.setPoint(static_cast<float>(p.x), static_cast<float>(p.y));
  e.setButton(glim::shell::PointerButton::Left);
  eventCallback_(e);
}

- (void)scrollWheel:(NSEvent*)event {
  if ([self.slotLayers route:event]) {
    return;
  }
  if (!eventCallback_) {
    return;
  }
  const NSPoint p = [self convertPoint:event.locationInWindow fromView:nil];
  // AppKit deltas negated to web sign; imprecise line scrolls expand by 20px.
  const bool precise = event.hasPreciseScrollingDeltas;
  const CGFloat step = precise ? 1.0 : 20.0;
  Event e(EventType::Wheel);
  e.setPoint(static_cast<float>(p.x), static_cast<float>(p.y));
  e.setScroll(
      static_cast<float>(-event.scrollingDeltaX * step),
      static_cast<float>(-event.scrollingDeltaY * step)
  );
  eventCallback_(e);
}

- (void)viewDidMoveToWindow {
  [super viewDidMoveToWindow];
  self.postsFrameChangedNotifications = YES;
  [self syncMetalDrawableSize];
}

- (void)viewDidChangeBackingProperties {
  [super viewDidChangeBackingProperties];
  [self notifyResized];
}

- (void)setFrameSize:(NSSize)newSize {
  [super setFrameSize:newSize];
  [self notifyResized];
}

- (void)viewWillStartLiveResize {
  [super viewWillStartLiveResize];
  // Host paints inside this tracking iteration: gated present lands with same commit.
  // Tick-driven paints must NOT use this (outside an iteration the gated present skews).
  if ([self.layer isKindOfClass:[CAMetalLayer class]]) {
    ((CAMetalLayer*)self.layer).presentsWithTransaction = YES;
  }
}

- (void)viewDidEndLiveResize {
  [super viewDidEndLiveResize];
  if ([self.layer isKindOfClass:[CAMetalLayer class]]) {
    ((CAMetalLayer*)self.layer).presentsWithTransaction = NO;
  }
  [self notifyResized];
}

- (void)windowDidBecomeKey:(NSNotification*)notification {
  (void)notification;
  glim::shell::detail::syncSecureInput(self, true);
}

- (void)windowDidResignKey:(NSNotification*)notification {
  (void)notification;
  glim::shell::detail::syncSecureInput(self, false);
}

- (void)windowWillClose:(NSNotification*)notification {
  (void)notification;
  if (eventCallback_) {
    eventCallback_(Event(EventType::WindowClosed));
  }
}

- (void)syncMetalDrawableSize {
  if (![self.layer isKindOfClass:[CAMetalLayer class]]) {
    return;
  }
  CAMetalLayer* layer = (CAMetalLayer*)self.layer;
  const CGFloat scale = self.window ? self.window.backingScaleFactor : 1.0;
  const NSSize backing = [self convertSizeToBacking:self.bounds.size];
  // Join the implicit transaction, never begin/commit: explicit commit shimmers mid-drag.
  layer.contentsScale = scale;
  // 1:1, never stretched: stale frame trails composed (see Surface::attach).
  layer.contentsGravity = kCAGravityTopLeft;
  // Integral device px: fractional sizes resample every frame and crawl layout.
  layer.drawableSize = CGSizeMake(
      std::max(1.0, std::round(backing.width)), std::max(1.0, std::round(backing.height))
  );
}

- (void)notifyResized {
  [self syncMetalDrawableSize];
  if (!eventCallback_) {
    return;
  }
  const NSSize size = self.bounds.size;
  Event resized(EventType::WindowResized);
  resized.setSize(static_cast<int>(size.width), static_cast<int>(size.height));
  eventCallback_(resized);
}

@end

#if GLIM_SOFTWARE
namespace {
struct SoftwarePresent {
  std::vector<std::uint8_t> buffers[2];
  int width = 0;
  int height = 0;
  int back = 0;
};
}  // namespace
#endif

namespace glim::shell {

Window::Window() {
  NSWindow* window = [[NSWindow alloc]
      initWithContentRect:NSMakeRect(0, 0, 640, 380)
                styleMask:NSWindowStyleMaskTitled | NSWindowStyleMaskClosable |
                          NSWindowStyleMaskMiniaturizable | NSWindowStyleMaskResizable
                  backing:NSBackingStoreBuffered
                    defer:NO];
  GlimView* view = [[GlimView alloc] initWithFrame:window.contentView.frame];
  view.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
  view.postsFrameChangedNotifications = YES;
  view.wantsLayer = YES;
  view.layerContentsRedrawPolicy = NSViewLayerContentsRedrawDuringViewResize;
  [view addTrackingArea:[[NSTrackingArea alloc]
                            initWithRect:NSZeroRect
                                 options:NSTrackingMouseMoved | NSTrackingMouseEnteredAndExited |
                                         NSTrackingActiveInKeyWindow | NSTrackingInVisibleRect
                                   owner:view
                                userInfo:nil]];
  window.delegate = view;
  window.releasedWhenClosed = NO;
  window.colorSpace = [NSColorSpace sRGBColorSpace];
  [window.contentView addSubview:view];
  [window makeFirstResponder:view];
  window_ = (__bridge_retained void*)window;
  view.a11yBridge = [[GlimA11yBridge alloc] initWithView:view];
  view.textInput = [GlimTextInput new];
  view.slotLayers = [[GlimSlotLayers alloc] initWithRoot:view];
  a11y_ = (__bridge void*)view.a11yBridge;
  __weak GlimView* weakView = view;
  view.a11yPrefsObserver = [NSWorkspace.sharedWorkspace.notificationCenter
    addObserverForName:NSWorkspaceAccessibilityDisplayOptionsDidChangeNotification
                object:nil
                 queue:nil
            usingBlock:^(NSNotification*) {
              [weakView dispatchEvent:Event(EventType::A11yPrefsChanged)];
            }];
  view_ = (__bridge_retained void*)view;
}

Window::~Window() {
  dismissPresented();
  setA11yPerform(nullptr);
  setA11y({});
  detail::unregisterShownWindow(this);
  slots_.forEach([](std::uint32_t, void* view) {
    NSView* child = (__bridge NSView*)view;
    [child removeFromSuperview];
  });
  slots_.clear();
#if GLIM_SOFTWARE
  if (software_) {
    if (view_) {
      ((__bridge NSView*)view_).layer.contents = nil;
    }
    auto* s = static_cast<SoftwarePresent*>(software_);
    delete s;
    software_ = nullptr;
  }
#endif
  if (view_) {
    GlimView* view = (__bridge GlimView*)view_;
    [NSWorkspace.sharedWorkspace.notificationCenter removeObserver:view.a11yPrefsObserver];
    view.a11yPrefsObserver = nil;
    detail::syncSecureInput(view, false);
    CFRelease(view_);
    view_ = nullptr;
  }
  if (window_) {
    CFRelease(window_);
    window_ = nullptr;
  }
}

void Window::attachToScene(void*) {}

void Window::show() {
  NSWindow* window = (__bridge NSWindow*)window_;
  [window makeKeyAndOrderFront:nil];
  if (!shown_) {
    shown_ = true;
    detail::registerShownWindow(this);
  }
}

void Window::hide() {
  NSWindow* window = (__bridge NSWindow*)window_;
  [window orderOut:nil];
  shown_ = false;
  detail::unregisterShownWindow(this);
}

void detail::closeWindow(NSWindow* window) {
  [window performClose:nil];
  if (window.visible) [window close];
}

void Window::close() {
  detail::closeWindow((__bridge NSWindow*)window_);
  hide();
}

void Window::setSize(int width, int height) {
  NSWindow* window = (__bridge NSWindow*)window_;
  [window setContentSize:NSMakeSize(width, height)];
}

void Window::setTitle(const std::string& title) {
  NSWindow* window = (__bridge NSWindow*)window_;
  window.title = [NSString stringWithUTF8String:title.c_str()];
}

void Window::setCustomTitlebar(bool enabled) {
  if (!enabled) {
    return;
  }
  NSWindow* window = (__bridge NSWindow*)window_;
  window.titleVisibility = NSWindowTitleHidden;
  window.titlebarAppearsTransparent = YES;
  if (!(window.styleMask & NSWindowStyleMaskFullSizeContentView)) {
    window.styleMask |= NSWindowStyleMaskFullSizeContentView;
  }
  window.movableByWindowBackground = NO;
  // Vertically center traffic lights in a ~52pt custom header. They
  // sit in the theme frame above contentView; nudge them down so
  // they align with app-painted chrome instead of hugging the top.
  auto alignLights = ^(void) {
    NSButton* close = [window standardWindowButton:NSWindowCloseButton];
    NSButton* mini = [window standardWindowButton:NSWindowMiniaturizeButton];
    NSButton* zoom = [window standardWindowButton:NSWindowZoomButton];
    NSArray* buttons = @[ close, mini, zoom ];
    for (NSButton* b in buttons) {
      if (!b) continue;
      NSRect f = b.frame;
      // Standard center is ~ titlebar (28pt); custom header is
      // taller — drop by ~12pt to land mid-header.
      const CGFloat wantY = 18.0;
      if (std::abs(f.origin.y - wantY) > 0.5) {
        f.origin.y = wantY;
        b.frame = f;
      }
    }
  };
  alignLights();
  dispatch_async(dispatch_get_main_queue(), alignLights);
}

void Window::dragWindow() {
  NSWindow* window = (__bridge NSWindow*)window_;
  NSEvent* event = [NSApp currentEvent];
  if (window && event) {
    [window performWindowDragWithEvent:event];
  }
}

void Window::setWindowButtonsVisible(bool visible) {
  NSWindow* window = (__bridge NSWindow*)window_;
  for (NSWindowButton kind : {NSWindowCloseButton, NSWindowMiniaturizeButton, NSWindowZoomButton}) {
    [window standardWindowButton:kind].hidden = !visible;
  }
}

void Window::center() { [(__bridge NSWindow*)window_ center]; }

void Window::setEventCallback(EventCallback callback) {
  [(__bridge GlimView*)view_ setEventCallback:std::move(callback)];
}

Vec2 Window::drawableSize() const {
  NSView* view = (__bridge NSView*)view_;
  if ([view.layer isKindOfClass:[CAMetalLayer class]]) {
    const CGSize s = ((CAMetalLayer*)view.layer).drawableSize;
    return {static_cast<float>(s.width), static_cast<float>(s.height)};
  }
  const NSSize backing = [view convertSizeToBacking:view.bounds.size];
  return {static_cast<float>(backing.width), static_cast<float>(backing.height)};
}

float Window::pixelRatio() const {
  NSWindow* window = (__bridge NSWindow*)window_;
  const CGFloat scale = window ? window.backingScaleFactor : 1.0;
  return static_cast<float>(scale);
}

Vec2 Window::size() const {
  const float r = pixelRatio();
  const Vec2 drawable = drawableSize();
  if (r <= 0.f) {
    return drawable;
  }
  return {drawable.x / r, drawable.y / r};
}

Rect Window::safeArea() const { return Rect::fromSize(size()); }

void* Window::nativeView() const { return view_; }

void Window::attachSlot(std::uint32_t id, SlotNative native) {
  NSView* parent = (__bridge NSView*)view_;
  NSView* child = (__bridge NSView*)native.view;
  if (!parent || !child || id == 0) {
    return;
  }
  if (void* prev = slots_.get(id); prev && prev != native.view) {
    [(__bridge NSView*)prev removeFromSuperview];
  }
  [parent addSubview:child];
  slots_.attach(id, native.view);
}

void Window::positionSlot(std::uint32_t id, Rect windowLogical) {
  NSView* child = (__bridge NSView*)slots_.get(id);
  if (!child) {
    return;
  }
  [child setFrame:NSMakeRect(
                      windowLogical.origin.x,
                      windowLogical.origin.y,
                      windowLogical.size.x,
                      windowLogical.size.y
                  )];
}

void Window::positionSlot(std::uint32_t id, const SlotFrame& frame) {
  GlimView* view = (__bridge GlimView*)view_;
  NSView* child = (__bridge NSView*)slots_.get(id);
  if (!child) {
    return;
  }
  if (frame.layered()) {
    [view.slotLayers project:id native:child frame:frame];
    return;
  }
  [view.slotLayers flatten:id native:child];
  positionSlot(id, frame.bounds);
}

void Window::detachSlot(std::uint32_t id) {
  [((__bridge GlimView*)view_).slotLayers remove:id];
  NSView* child = (__bridge NSView*)slots_.detach(id);
  [child removeFromSuperview];
}

#if GLIM_SOFTWARE
std::uint8_t* Window::mapSoftware(int width, int height) {
  if (width <= 0 || height <= 0) {
    return nullptr;
  }
  auto* s = static_cast<SoftwarePresent*>(software_);
  if (!s) {
    s = new SoftwarePresent();
    software_ = s;
  }
  if (width != s->width || height != s->height) {
    if (view_) {
      ((__bridge NSView*)view_).layer.contents = nil;
    }
    const std::size_t n = static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4;
    s->buffers[0].assign(n, 0);
    s->buffers[1].assign(n, 0);
    s->width = width;
    s->height = height;
    s->back = 0;
  }
  return s->buffers[s->back].data();
}

void Window::presentSoftware() {
  if (!software_ || !view_) {
    return;
  }
  auto* s = static_cast<SoftwarePresent*>(software_);
  const std::vector<std::uint8_t>& buf = s->buffers[s->back];
  if (buf.empty()) {
    return;
  }
  NSView* view = (__bridge NSView*)view_;
  CGColorSpaceRef space = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
  CGDataProviderRef provider =
      CGDataProviderCreateWithData(nullptr, buf.data(), buf.size(), nullptr);
  if (!provider) {
    CGColorSpaceRelease(space);
    return;
  }
  CGImageRef image = CGImageCreate(
      static_cast<size_t>(s->width),
      static_cast<size_t>(s->height),
      8,
      32,
      static_cast<size_t>(s->width) * 4,
      space,
      static_cast<CGBitmapInfo>(kCGImageAlphaPremultipliedLast),
      provider,
      nullptr,
      false,
      kCGRenderingIntentAbsoluteColorimetric
  );
  CGDataProviderRelease(provider);
  CGColorSpaceRelease(space);
  if (!image) {
    return;
  }
  view.wantsLayer = YES;
  view.layer.opaque = YES;
  if (view.window) {
    view.layer.contentsScale = view.window.backingScaleFactor;
  }
  view.layer.contentsGravity = kCAGravityTopLeft;
  view.layer.contents = (__bridge id)image;
  CGImageRelease(image);
  s->back ^= 1;
}
#endif

void Window::dispatch(const Event& event) { [(__bridge GlimView*)view_ dispatchEvent:event]; }

}  // namespace glim::shell
