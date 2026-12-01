// Runs the UIKit text input client on the simulator (xcrun simctl spawn):
// typing, composition, UIKit-set selections, replacement, UTF-16 ranges,
// hardware key commands, edit menu routing and secure entry.
#import "../src/TextView.h"

#include <cstdlib>
#include <iostream>
#include <vector>

using glim::shell::TextInputChange;
using glim::shell::TextInputOp;
using glim::shell::TextInputState;
using glim::shell::TextInputUnit;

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
  @autoreleasepool {
    GlimTextView* view = [[GlimTextView alloc] initWithFrame:CGRectZero];
    std::vector<TextInputChange> got;
    [view.textInput setCallback:[&](const TextInputChange& c) { got.push_back(c); }];

    // Inactive: no selection, and input goes nowhere.
    expect(view.selectedTextRange == nil && !view.canBecomeFirstResponder, "inactive client");
    [view insertText:@"x"];
    expect(got.empty(), "inactive input is dropped");

    // "a你b": 你 is 3 UTF-8 bytes and 1 UTF-16 unit.
    [view publish:{.active = true, .text = "a你b", .selection = {4, 0}, .caret = {{10, 20}, {2, 14}}}];
    expect(view.canBecomeFirstResponder && view.hasText, "active client");
    UITextRange* sel = view.selectedTextRange;
    expect([view offsetFromPosition:view.beginningOfDocument toPosition:sel.start] == 2, "caret in UTF-16");
    expect([view offsetFromPosition:view.beginningOfDocument toPosition:view.endOfDocument] == 3, "length in UTF-16");
    UITextRange* mid = [view textRangeFromPosition:[view positionFromPosition:view.beginningOfDocument offset:1]
                                        toPosition:[view positionFromPosition:view.beginningOfDocument offset:2]];
    expect([[view textInRange:mid] isEqualToString:@"你"], "text by UTF-16 range");
    expect([view positionFromPosition:view.endOfDocument offset:1] == nil, "no position past the end");
    expect(CGRectEqualToRect([view caretRectForPosition:sel.start], CGRectMake(10, 20, 2, 14)), "caret rect");

    // Typing, deleting and composing reach the field as changes.
    [view insertText:@"!"];
    [view deleteBackward];
    [view setMarkedText:@"ni" selectedRange:NSMakeRange(2, 0)];
    [view unmarkText];
    expect(got.size() == 4, "four changes");
    expect(got[0].op == TextInputOp::Insert && got[0].text == "!", "insert");
    expect(got[1].op == TextInputOp::DeleteBackward, "delete backward");
    expect(got[2].op == TextInputOp::Mark && got[2].text == "ni" && got[2].selection.start == 2, "mark");
    expect(got[3].op == TextInputOp::Unmark, "unmark");
    got.clear();
    [view insertText:@"\n"];
    expect(got.empty(), "return is not text in a single-line field");

    // UIKit sets the selection, and replaces ranges, in UTF-16; the field
    // receives bytes.
    view.selectedTextRange = mid;
    expect(got.size() == 1 && got[0].op == TextInputOp::Select, "select");
    expect(got[0].selection.start == 1 && got[0].selection.length == 3, "select in bytes");
    got.clear();
    [view replaceRange:mid withText:@"é"];
    expect(got.size() == 2 && got[0].op == TextInputOp::Select && got[1].op == TextInputOp::Insert, "replace");
    expect(got[0].selection.start == 1 && got[1].text == "é", "replace range and text");
    got.clear();

    // Marked text reports its UTF-16 range.
    [view publish:{.active = true, .text = "a你", .selection = {4, 0}, .marked = glim::shell::TextInputRange{1, 3}}];
    UITextRange* marked = view.markedTextRange;
    expect(marked && [view offsetFromPosition:view.beginningOfDocument toPosition:marked.start] == 1 &&
             [view offsetFromPosition:marked.start toPosition:marked.end] == 1,
           "marked range in UTF-16");

    // Hardware key commands go through the shared Cocoa command names.
    for (UIKeyCommand* c in view.keyCommands) {
      using Action = void (*)(id, SEL, id);
      reinterpret_cast<Action>([view methodForSelector:c.action])(view, c.action, c);
    }
    const std::vector<std::pair<TextInputOp, TextInputUnit>> want{
      {TextInputOp::Undo, TextInputUnit::Character},
      {TextInputOp::Redo, TextInputUnit::Character},
      {TextInputOp::DeleteForward, TextInputUnit::Character},
      {TextInputOp::DeleteForward, TextInputUnit::Word},
      {TextInputOp::DeleteBackward, TextInputUnit::Word},
      {TextInputOp::DeleteBackward, TextInputUnit::Line},
    };
    expect(got.size() == want.size(), "one change per key command");
    for (std::size_t i = 0; i < std::min(got.size(), want.size()); ++i) {
      expect(got[i].op == want[i].first && got[i].unit == want[i].second, "key command maps");
    }
    got.clear();

    // Edit menu. A spawned process has no pasteboard (UIPasteboard blocks),
    // so this checks enablement and routing; the copy, cut and paste logic
    // is the shared bridge's, which the macOS text input test drives
    // through a real pasteboard.
    [view publish:{.active = true, .text = "hello", .selection = {0, 5}, .copyable = "hello"}];
    expect([view canPerformAction:@selector(copy:) withSender:nil], "copy enabled");
    expect([view canPerformAction:@selector(selectAll:) withSender:nil], "select all enabled");
    [view selectAll:nil];
    expect(got.size() == 1 && got[0].op == TextInputOp::SelectAll, "select all");
    got.clear();

    // Secure: no copy or cut offered, no autocorrect, secure entry for the
    // keyboard. A cut still only asks; the toolkit takes nothing from a
    // secure field (glim-clipboard-rules-test).
    [view publish:{.active = true, .secure = true, .text = "••", .selection = {0, 6}}];
    expect(![view canPerformAction:@selector(copy:) withSender:nil], "secure copy disabled");
    expect(![view canPerformAction:@selector(cut:) withSender:nil], "secure cut disabled");
    [view cut:nil];
    expect(got.size() == 1 && got[0].op == TextInputOp::Cut, "cut only asks");
    got.clear();
    expect(view.isSecureTextEntry, "secure keyboard");
#if !TARGET_OS_TV
    expect(view.autocorrectionType == UITextAutocorrectionTypeNo, "secure keyboard has no autocorrect");
#endif

    // Geometry comes from the field's stops: carets, selection rects and
    // the position nearest a point, in UTF-16 positions ("a你b": 你 is 3
    // bytes, 1 unit).
    [view publish:{.active = true,
                   .text = "a你b",
                   .selection = {1, 3},
                   .caret = {{30, 20}, {2, 14}},
                   .stops = {{0, 10}, {1, 18}, {4, 34}, {5, 42}}}];
    UITextPosition* one = [view positionFromPosition:view.beginningOfDocument offset:1];
    UITextPosition* two = [view positionFromPosition:view.beginningOfDocument offset:2];
    const CGRect at1 = [view caretRectForPosition:one];
    expect(at1.origin.x == 18 && at1.origin.y == 20 && at1.size.height == 14, "caret at a position");
    NSArray<UITextSelectionRect*>* rects =
      [view selectionRectsForRange:[view textRangeFromPosition:one toPosition:two]];
    expect(rects.count == 1 && rects[0].rect.origin.x == 18 && rects[0].rect.size.width == 16,
           "selection rect spans the range");
    expect(rects.count == 1 && rects[0].containsStart && rects[0].containsEnd, "one rect holds both ends");
    const CGRect first = [view firstRectForRange:[view textRangeFromPosition:one toPosition:two]];
    expect(first.origin.x == 18 && first.size.width == 16, "first rect");
    expect([view offsetFromPosition:view.beginningOfDocument
                         toPosition:[view closestPositionToPoint:CGPointMake(33, 25)]] == 2,
           "nearest position to a point");
    expect([view offsetFromPosition:view.beginningOfDocument
                         toPosition:[view closestPositionToPoint:CGPointMake(-50, 25)]] == 0,
           "points before the text clamp to its start");
    UITextRange* head = [view textRangeFromPosition:view.beginningOfDocument toPosition:one];
    expect([view offsetFromPosition:view.beginningOfDocument
                         toPosition:[view closestPositionToPoint:CGPointMake(42, 25) withinRange:head]] == 1,
           "nearest within a range stays in it");

    // The view covers the focused field and is its own text input view, so
    // UIKit's gestures, handles and loupe act there only; geometry is
    // relative to it.
    [view publish:{.active = true,
                   .text = "a你b",
                   .selection = {1, 3},
                   .caret = {{30, 20}, {2, 14}},
                   .field = {{8, 16}, {200, 26}},
                   .stops = {{0, 10}, {1, 18}, {4, 34}, {5, 42}}}];
    expect(CGRectEqualToRect(view.frame, CGRectMake(8, 16, 200, 26)) && view.textInputView == view,
           "the view covers the field");
    const CGRect local = [view caretRectForPosition:one];
    expect(local.origin.x == 10 && local.origin.y == 4, "geometry is relative to the field");
    expect([view offsetFromPosition:view.beginningOfDocument
                         toPosition:[view closestPositionToPoint:CGPointMake(25, 9)]] == 2,
           "points arrive relative to the field");
    // Without stops the caret alone places the position.
    [view publish:{.active = true, .text = "ab", .caret = {{30, 20}, {2, 14}}, .field = {{8, 16}, {200, 26}}}];
    expect([view caretRectForPosition:view.beginningOfDocument].origin.x == 22, "caret fallback is relative too");
#if !TARGET_OS_TV
    BOOL interacts = NO;
    for (id<UIInteraction> i in view.interactions) interacts |= [i isKindOfClass:[UITextInteraction class]];
    expect(interacts && !view.hidden && view.userInteractionEnabled, "UIKit's text interaction is attached");
#endif

    // Losing focus drops the client.
    [view publish:{}];
    expect(!view.canBecomeFirstResponder && view.selectedTextRange == nil, "inactive again");
    expect(CGRectIsEmpty(view.frame) && view.hidden, "no field, no frame");

#if TARGET_OS_TV
    // tvOS: focus alone opens no keyboard; Select opens the system keyboard
    // on a hidden UITextField, and its edits replace the field's text.
    UIView* host = [UIView new];
    [host addSubview:view];
    [view publish:{.active = true, .text = "ab", .selection = {2, 0}}];
    expect(!view.isFirstResponder, "focus alone opens no keyboard");
    [view openKeyboard];
    UITextField* kb = view.keyboardField;
    expect(kb.superview == host && [kb.text isEqualToString:@"ab"], "the keyboard field holds the text");
    kb.text = @"abc";
    // UIControl dispatches through UIApplication, which a bare test lacks:
    // invoke the wired actions directly.
    NSArray<NSString*>* edited = [kb actionsForTarget:view forControlEvent:UIControlEventEditingChanged];
    expect(edited.count == 1, "the keyboard field reports edits");
    for (NSString* action in edited) {
      const SEL sel = NSSelectorFromString(action);
      reinterpret_cast<void (*)(id, SEL)>([view methodForSelector:sel])(view, sel);
    }
    expect(got.size() == 2 && got[0].op == TextInputOp::Select && got[0].selection.start == 0 &&
             got[0].selection.length == 2 && got[1].op == TextInputOp::Insert && got[1].text == "abc",
           "keyboard edits replace the text");
    got.clear();
    // A secure field starts the keyboard empty: its published text is bullets.
    [view publish:{.active = true, .secure = true, .text = "••", .selection = {6, 0}}];
    [view openKeyboard];
    expect(kb.secureTextEntry && kb.text.length == 0, "secure keyboard starts empty");
    [view publish:{}];
    expect(![view openKeyboard], "no keyboard without a field");
#endif
  }
  if (failures == 0) std::cout << "ios text view: typed, composed, selected, replaced, commanded, edited, secured\n";
  return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
