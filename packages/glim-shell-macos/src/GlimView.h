#pragma once

#import <AppKit/AppKit.h>

#include <glim/shell/Window.h>

#import "A11yBridge.h"
#import "SlotLayers.h"
#import "TextInputBridge.h"

@interface GlimView : NSView <NSWindowDelegate>
@property(nonatomic, strong) GlimA11yBridge* a11yBridge;
@property(nonatomic, strong) GlimTextInput* textInput;
@property(nonatomic, strong) GlimSlotLayers* slotLayers;
@property(nonatomic) BOOL holdsSecureInput;
// Observes NSWorkspace's accessibility display options for A11yPrefsChanged.
@property(nonatomic, strong) id a11yPrefsObserver;
- (void)setEventCallback:(glim::shell::Window::EventCallback)callback;
- (void)dispatchEvent:(const glim::shell::Event&)event;
@end

// Implemented in TextInput.mm.
@interface GlimView (TextInput) <NSTextInputClient>
@end

namespace glim::shell::detail {

// Secure event input is process-wide: held only while a secure field is
// focused and its window is key, and released on every other path.
void syncSecureInput(GlimView* view, bool key);

// Closes as the close button does, or outright when that is hidden or
// refused; windowWillClose: follows either way.
void closeWindow(NSWindow* window);

}  // namespace glim::shell::detail
