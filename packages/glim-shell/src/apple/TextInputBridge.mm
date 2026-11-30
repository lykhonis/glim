#import "TextInputBridge.h"

#include <glim/shell/Clipboard.h>
#include <glim/shell/ClipboardEdits.h>
#include <glim/shell/Utf16.h>

#include <algorithm>
#include <cmath>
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

NSRange utf16(const std::string& text, TextInputRange range) {
  const std::size_t a = utf16Units(text, range.start);
  const std::size_t b = utf16Units(text, range.start + range.length);
  return NSMakeRange(a, b - a);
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
  return glim::shell::detail::utf16(state_.text, range);
}

- (NSInteger)nearest:(CGFloat)x from:(NSInteger)lo to:(NSInteger)hi {
  NSInteger best = lo;
  CGFloat gap = CGFLOAT_MAX;
  for (const auto& s : state_.stops) {
    const auto u = static_cast<NSInteger>(glim::shell::utf16Units(state_.text, s.at));
    if (u < lo || u > hi) continue;
    if (std::abs(s.x - x) < gap) {
      gap = std::abs(s.x - x);
      best = u;
    }
  }
  return best;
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
