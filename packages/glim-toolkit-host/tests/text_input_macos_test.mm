#import <AppKit/AppKit.h>
#import <Carbon/Carbon.h>
#import <objc/runtime.h>

#include <glim/shell/Application.h>
#include <glim/shell/Window.h>
#include <glim/toolkit.h>
#include <glim/toolkit/host/TextInput.h>

#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>

using namespace glim::toolkit;

namespace {

// The key window, secure input and the clipboard belong to the whole Mac:
// another app in front, its password field or a copy would change this
// test's answers. It owns all three instead, and shows no window.
int secureHolds = 0;
__weak NSWindow* keyWindow = nil;

void makeKey(NSWindow* window) {
  NSWindow* was = keyWindow;
  if (was == window) return;
  keyWindow = window;
  NSNotificationCenter* center = NSNotificationCenter.defaultCenter;
  if (was) [center postNotificationName:NSWindowDidResignKeyNotification object:was];
  if (window) [center postNotificationName:NSWindowDidBecomeKeyNotification object:window];
}

void replaceMethod(Class owner, SEL selector, id block) {
  Method method = class_getInstanceMethod(owner, selector);
  method_setImplementation(method, imp_implementationWithBlock(block));
}

void ownTheDesktop() {
  replaceMethod(NSWindow.class, @selector(isKeyWindow), ^BOOL(NSWindow* window) {
    return window == keyWindow;
  });
  NSPasteboard* board = [NSPasteboard pasteboardWithUniqueName];
  replaceMethod(object_getClass(NSPasteboard.class), @selector(generalPasteboard), ^NSPasteboard*(id) {
    return board;
  });
  [NSNotificationCenter.defaultCenter addObserverForName:NSWindowWillCloseNotification
                                                  object:nil
                                                   queue:nil
                                              usingBlock:^(NSNotification* note) {
                                                if (note.object == keyWindow) makeKey(nil);
                                              }];
}

int failures = 0;

void expect(bool ok, const std::string& what) {
  if (!ok) {
    std::cerr << "FAIL: " << what << '\n';
    ++failures;
  }
}

NSEvent* key(NSString* chars, unsigned short code, NSEventModifierFlags flags = 0) {
  return [NSEvent keyEventWithType:NSEventTypeKeyDown
                          location:NSZeroPoint
                     modifierFlags:flags
                         timestamp:0
                      windowNumber:0
                           context:nil
                        characters:chars
       charactersIgnoringModifiers:chars
                         isARepeat:NO
                           keyCode:code];
}

}  // namespace

// Linked ahead of Carbon's, so the shell's calls land here.
extern "C" OSStatus EnableSecureEventInput() {
  ++secureHolds;
  return noErr;
}
extern "C" OSStatus DisableSecureEventInput() {
  --secureHolds;
  return noErr;
}

// N8 gate (macOS): the view is the NSTextInputClient for the focused owned
// field. Typing, composition, UTF-16 ranges, the candidate anchor and
// deletion all round-trip through host::run's mapping into the field.
int main() {
  @autoreleasepool {
    ownTheDesktop();
    glim::shell::Application application;
    glim::shell::Window window;
    window.setSize(480, 320);

    Store store;
    Engine e;
    e.store = store;
    State<TextEdit> value = rootScope(e).state("name", TextEdit{});
    Screen screen;
    glim::shell::TextInputState published;
    bool secure = false;
    const auto build = [&] {
      return column(pad(20), textField({.value = value, .width = 240, .rules = {.secure = secure}}));
    };
    const auto publish = [&] {
      Block tree = build();
      const Box box = e.place(tree, {0, 480, 0, 320});
      published = host::shellTextInput(screen.textFocus(tree, box, e));
      window.setTextInput(published);
    };
    window.setTextInputCallback([&](const glim::shell::TextInputChange& change) {
      Block tree = build();
      const Box box = e.place(tree, {0, 480, 0, 320});
      host::applyTextInput(screen, tree, box, change, e);
      publish();
    });
    NSView<NSTextInputClient>* view = (__bridge NSView<NSTextInputClient>*)window.nativeView();

    // Unfocused: keys and the IME find no client state.
    publish();
    expect([view selectedRange].location == NSNotFound, "no field, no selection");
    [view insertText:@"x" replacementRange:NSMakeRange(NSNotFound, 0)];
    expect(value->text.empty(), "unfocused text goes nowhere");

    {
      Block tree = build();
      const Box box = e.place(tree, {0, 480, 0, 320});
      const Box field = focusBox(tree, box, 0, e);
      screen.pointerDown(tree, box, field.x + 4, field.y + 4, 1, e);
    }
    publish();
    expect(view.inputContext != nil, "the view has an input context");

    // Plain typing through key bindings.
    [view keyDown:key(@"h", 4)];
    [view keyDown:key(@"i", 34)];
    expect(value->text == "hi", "typed keys insert");

    // Composition: marked text, UTF-16 ranges, then commit.
    [view setMarkedText:@"ni" selectedRange:NSMakeRange(2, 0) replacementRange:NSMakeRange(NSNotFound, 0)];
    expect(value->text == "hini" && value->marked, "marked text opens a composition");
    expect([view hasMarkedText], "the client reports marked text");
    expect(NSEqualRanges([view markedRange], NSMakeRange(2, 2)), "marked range in UTF-16");
    const NSRect anchor = [view firstRectForCharacterRange:[view markedRange] actualRange:nullptr];
    const NSRect frame = window.nativeView() ? ((__bridge NSView*)window.nativeView()).window.frame : NSZeroRect;
    expect(NSPointInRect(anchor.origin, NSInsetRect(frame, -1, -1)), "candidate anchor is on screen in the window");
    [view insertText:@"你好" replacementRange:NSMakeRange(NSNotFound, 0)];
    expect(value->text == "hi你好" && !value->marked, "commit replaces the marked run");
    expect(NSEqualRanges([view selectedRange], NSMakeRange(4, 0)), "selection counts UTF-16 units");
    NSString* sub = [[view attributedSubstringForProposedRange:NSMakeRange(2, 2) actualRange:nullptr] string];
    expect([sub isEqualToString:@"你好"], "substring by UTF-16 range");

    // A point on screen maps to the nearest boundary, in UTF-16 units.
    {
      const auto& stops = published.stops;
      const auto atStop = [&](std::size_t i) {
        const glim::Rect c = published.caret;
        const NSRect inView = NSMakeRect(stops[i].x + 1, c.origin.y + 1, 0, 0);
        return [view.window convertRectToScreen:[view convertRect:inView toView:nil]].origin;
      };
      expect(stops.size() == 5, "a stop per cluster boundary");
      expect([view characterIndexForPoint:atStop(0)] == 0, "the first stop is index 0");
      expect([view characterIndexForPoint:atStop(3)] == 3, "a stop after 你 is UTF-16 index 3");
      expect([view characterIndexForPoint:atStop(4)] == 4, "the last stop is the end");
    }

    // Japanese: kana composes, then commits as kanji.
    [view setMarkedText:@"にほん" selectedRange:NSMakeRange(3, 0) replacementRange:NSMakeRange(NSNotFound, 0)];
    expect(value->text == "hi你好にほん" && value->marked, "kana marks a composition");
    expect(NSEqualRanges([view markedRange], NSMakeRange(4, 3)), "kana marked range in UTF-16");
    [view insertText:@"日本" replacementRange:NSMakeRange(NSNotFound, 0)];
    expect(value->text == "hi你好日本" && ![view hasMarkedText], "kanji replace the kana");
    expect(NSEqualRanges([view selectedRange], NSMakeRange(6, 0)), "caret after the kanji");
    [view keyDown:key(@"\x7f", 51)];
    [view keyDown:key(@"\x7f", 51)];
    expect(value->text == "hi你好", "backspace removes the kanji");

    // Deletion and caret moves through key bindings.
    [view keyDown:key(@"\x7f", 51)];
    expect(value->text == "hi你", "backspace deletes a whole code point");
    [view keyDown:key([NSString stringWithFormat:@"%C", (unichar)NSLeftArrowFunctionKey], 123)];
    [view keyDown:key(@"!", 18)];
    expect(value->text == "hi!你", "left arrow then typing inserts before");

    // Cancelling a composition with an empty mark leaves the text.
    [view setMarkedText:@"k" selectedRange:NSMakeRange(1, 0) replacementRange:NSMakeRange(NSNotFound, 0)];
    [view setMarkedText:@"" selectedRange:NSMakeRange(0, 0) replacementRange:NSMakeRange(NSNotFound, 0)];
    expect(value->text == "hi!你" && ![view hasMarkedText], "empty mark cancels");

    // Standard shortcuts: the menu item a key equivalent names, sent down
    // the focused view's responder chain as AppKit does for the key window.
    const auto menuItem = [](NSString* k, NSEventModifierFlags mods) -> NSMenuItem* {
      for (NSMenuItem* top in NSApp.mainMenu.itemArray) {
        for (NSMenuItem* i in top.submenu.itemArray) {
          if ([i.keyEquivalent isEqualToString:k] && i.keyEquivalentModifierMask == mods) return i;
        }
      }
      return nil;
    };
    const auto shortcut = [&](NSString* k, unsigned short, NSEventModifierFlags extra = 0) {
      NSMenuItem* i = menuItem(k, NSEventModifierFlagCommand | extra);
      return i && [(id)view validateMenuItem:i] && [view tryToPerform:i.action with:i];
    };
    NSPasteboard* board = NSPasteboard.generalPasteboard;
    expect(shortcut(@"a", 0), "Cmd+A is a menu shortcut");
    expect(value->selection.start == 0 && value->selection.length == value->text.size(), "Cmd+A selects the field");
    expect(shortcut(@"c", 8), "Cmd+C is a menu shortcut");
    expect([[board stringForType:NSPasteboardTypeString] isEqualToString:@"hi!你"], "Cmd+C copies the selection");
    expect(shortcut(@"x", 7), "Cmd+X is a menu shortcut");
    expect(value->text.empty(), "Cmd+X cuts the selection");
    expect(shortcut(@"v", 9), "Cmd+V is a menu shortcut");
    expect(value->text == "hi!你", "Cmd+V pastes at the caret");
    // Text-system commands reach the model: word moves extend, forward
    // delete, and undo and redo through the Edit menu.
    [view doCommandBySelector:@selector(moveToBeginningOfDocument:)];
    [view doCommandBySelector:@selector(moveWordRightAndModifySelection:)];
    expect(value->selection.start == 0 && value->selection.length == 2, "word extend selects 'hi'");
    [view doCommandBySelector:@selector(deleteForward:)];
    expect(value->text == "!你", "forward delete removes the selection");
    expect(shortcut(@"z", 6), "Cmd+Z is a menu shortcut");
    expect(value->text == "hi!你", "Cmd+Z undoes");
    expect(shortcut(@"z", 6, NSEventModifierFlagShift), "Shift+Cmd+Z is a menu shortcut");
    expect(value->text == "!你", "Shift+Cmd+Z redoes");
    // A secure field neither copies nor cuts, with a live selection behind it.
    expect(shortcut(@"a", 0) && value->selection.length > 0, "select all before the secure check");
    [board clearContents];
    secure = true;
    publish();
    NSMenuItem* copyItem = menuItem(@"c", NSEventModifierFlagCommand);
    expect(![(id)view validateMenuItem:copyItem], "secure copy is disabled");
    [view tryToPerform:@selector(copy:) with:nil];
    [view tryToPerform:@selector(cut:) with:nil];
    expect([board stringForType:NSPasteboardTypeString] == nil, "secure fields never reach the clipboard");
    expect(value->text == "!你", "secure cut deletes nothing");
    // Secure input follows the key window.
    expect(secureHolds == 0, "a secure field in a window behind holds nothing");
    makeKey(view.window);
    expect(secureHolds == 1, "a focused secure field holds secure input");
    secure = false;
    publish();
    expect(secureHolds == 0, "a plain field releases secure input");
    window.setTextInput({.active = false, .secure = true});
    expect(secureHolds == 0, "an unfocused secure field holds nothing");
    window.setTextInput({.active = true, .secure = true, .text = "••", .selection = {0, 6}});
    {
      makeKey(nil);
      expect(secureHolds == 0, "secure input ends with the key window");
      makeKey(view.window);
      expect(secureHolds == 1, "secure input resumes with the key window");
    }
    {
      glim::shell::Window gone;
      NSWindow* goneWindow = ((__bridge NSView*)gone.nativeView()).window;
      makeKey(goneWindow);
      gone.setTextInput({.active = true, .secure = true, .text = "••", .selection = {0, 6}});
      expect(goneWindow.keyWindow && secureHolds == 1, "a second window's secure field holds");
    }
    expect(secureHolds == 0, "a destroyed window releases secure input");
    makeKey(view.window);
    publish();
    for (NSString* k : @[ @"h", @"m", @"w", @"q" ]) {
      expect(menuItem(k, NSEventModifierFlagCommand) != nil, std::string("menu has Cmd+") + k.UTF8String);
    }
    expect(menuItem(@"f", NSEventModifierFlagCommand | NSEventModifierFlagControl) != nil, "menu has Ctrl+Cmd+F");

    // A pointer press carries Shift from the platform event.
    {
      std::vector<bool> shifts;
      window.setEventCallback([&](const glim::shell::Event& ev) {
        if (ev.type() == glim::shell::EventType::PointerDown) shifts.push_back(ev.shift());
      });
      for (NSEventModifierFlags mods : {NSEventModifierFlags(0), NSEventModifierFlags(NSEventModifierFlagShift)}) {
        [view mouseDown:[NSEvent mouseEventWithType:NSEventTypeLeftMouseDown
                                           location:NSMakePoint(20, 20)
                                      modifierFlags:mods
                                          timestamp:0
                                       windowNumber:view.window.windowNumber
                                            context:nil
                                        eventNumber:0
                                         clickCount:1
                                           pressure:1]];
      }
      expect(shifts == std::vector<bool>{false, true}, "Shift reaches the pointer event");
    }

    // Hover: a tracking area over the whole view turns moves with no button
    // into unpressed pointer moves, and the exit into a leave.
    {
      bool tracks = false;
      for (NSTrackingArea* a in view.trackingAreas) {
        const NSTrackingAreaOptions want = NSTrackingMouseMoved | NSTrackingMouseEnteredAndExited |
                                           NSTrackingInVisibleRect;
        tracks |= a.owner == view && (a.options & want) == want;
      }
      expect(tracks, "the view tracks moves and exits over its visible rect");
      std::vector<glim::shell::Event> seen;
      window.setEventCallback([&](const glim::shell::Event& ev) { seen.push_back(ev); });
      const NSPoint inWindow = [view convertPoint:NSMakePoint(30, 40) toView:nil];
      [view mouseMoved:[NSEvent mouseEventWithType:NSEventTypeMouseMoved
                                          location:inWindow
                                     modifierFlags:0
                                         timestamp:0
                                      windowNumber:view.window.windowNumber
                                           context:nil
                                       eventNumber:0
                                        clickCount:0
                                          pressure:0]];
      [view mouseExited:[NSEvent enterExitEventWithType:NSEventTypeMouseExited
                                               location:inWindow
                                          modifierFlags:0
                                              timestamp:0
                                           windowNumber:view.window.windowNumber
                                                context:nil
                                            eventNumber:0
                                         trackingNumber:0
                                               userData:nullptr]];
      expect(seen.size() == 2, "a move and a leave");
      if (seen.size() == 2) {
        expect(seen[0].type() == glim::shell::EventType::PointerMove, "mouseMoved is a pointer move");
        expect(seen[0].button() == glim::shell::PointerButton::None, "with no button down");
        expect(seen[0].x() == 30.0f && seen[0].y() == 40.0f, "at the point in the view");
        expect(seen[1].type() == glim::shell::EventType::PointerLeave, "mouseExited is a leave");
      }
    }

    // Quit closes the windows, so the host's loop ends the way a closed
    // window ends it; the process is not torn down under the app.
    window.setTextInput({.active = true, .secure = true, .text = "••", .selection = {0, 6}});
    expect(secureHolds == 1, "secure again before quit");
    bool closed = false;
    window.setEventCallback([&](const glim::shell::Event& ev) {
      closed |= ev.type() == glim::shell::EventType::WindowClosed;
    });
    expect(
      [NSApp.mainMenu performKeyEquivalent:key(@"q", 12, NSEventModifierFlagCommand)],
      "Cmd+Q is a menu shortcut"
    );
    expect(closed, "Cmd+Q closes the window");
    expect(secureHolds == 0, "quit releases secure input");
  }
  if (failures == 0) std::cout << "text input macos: typed, composed, deleted, edited by shortcut, quit\n";
  return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
