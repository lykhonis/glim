#import "TextInputBridge.h"

#include <glim/shell/Clipboard.h>
#include <glim/shell/ClipboardEdits.h>
#include <glim/shell/Utf16.h>

#include <algorithm>
#include <utility>

using glim::shell::TextInputChange;
using glim::shell::TextInputRange;
using glim::shell::TextInputState;

namespace glim::shell::detail {

std::string utf8(id string) {
  NSString* s = [string isKindOfClass:[NSAttributedString class]]
                  ? ((NSAttributedString*)string).string
                  : (NSString*)string;
  const char* c = s.UTF8String;
  return c ? std::string(c) : std::string();
}

TextInputRange bytes(const std::string& text, NSRange r) {
  return utf16Bytes(text, r.location, r.length);
}

}  // namespace glim::shell::detail

@implementation GlimTextInput {
  TextInputState state_;
  glim::shell::TextInputCallback callback_;
}

- (BOOL)active {
  return state_.active;
}

- (const TextInputState&)state {
  return state_;
}

- (BOOL)publish:(TextInputState)state {
  const glim::Rect before = state_.caret;
  state_ = std::move(state);
  return before.origin.x != state_.caret.origin.x || before.origin.y != state_.caret.origin.y;
}

- (void)setCallback:(glim::shell::TextInputCallback)callback {
  callback_ = std::move(callback);
}

- (void)send:(TextInputChange)change {
  if (callback_ && state_.active) callback_(change);
}

- (NSRange)utf16:(TextInputRange)range {
  const std::size_t a = glim::shell::utf16Units(state_.text, range.start);
  const std::size_t b = glim::shell::utf16Units(state_.text, range.start + range.length);
  return NSMakeRange(a, b - a);
}

- (BOOL)canCopy {
  return glim::shell::selectionToCopy(state_).has_value();
}

- (BOOL)canPaste {
  return state_.active && glim::shell::readClipboard().status == glim::shell::ClipboardStatus::Ok;
}

- (void)copySelection {
  glim::shell::copySelection(state_);
}

- (void)cutSelection {
  for (const TextInputChange& c : glim::shell::cutSelection(state_)) [self send:c];
}

- (void)paste {
  for (const TextInputChange& c : glim::shell::pasteClipboard()) [self send:c];
}

@end
