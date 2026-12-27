#include <glim/shell/A11y.h>
#include <glim/shell/Window.h>

#include <utility>
#include <vector>

#if defined(__EMSCRIPTEN__)
#include <emscripten/emscripten.h>
#endif

namespace glim::shell {

namespace {

// The page's published tree, and where a screen reader's commands go.
struct Mirror {
  std::vector<A11yElement> elements;
  A11yPerform perform;
};

Mirror& mirror() {
  static Mirror m;
  return m;
}

}  // namespace

}  // namespace glim::shell

#if defined(__EMSCRIPTEN__)
extern "C" {

EMSCRIPTEN_KEEPALIVE void glim_web_a11y_perform(int index, int command) {
  // A copy: the command may publish again or replace the handler.
  const glim::shell::A11yPerform perform = glim::shell::mirror().perform;
  if (perform) perform(index, static_cast<glim::shell::A11yCommand>(command));
}

// Defined in a11y.lib.js.
void glim_web_a11y_node(
  const char* selector,
  int index,
  int parent,
  int role,
  int flags,
  const char* label,
  const char* value,
  float x,
  float y,
  float w,
  float h
);
void glim_web_a11y_end(const char* selector, int count, int focused);

}  // extern "C"
#endif

namespace glim::shell {

void Window::setA11y(std::vector<A11yElement> elements) {
  Mirror& m = mirror();
  if (elements == m.elements) return;
  m.elements = std::move(elements);
#if defined(__EMSCRIPTEN__)
  const char* canvas = canvasSelector_.c_str();
  int index = 0;
  for (const A11yElement& e : m.elements) {
    const int flags = (e.checked ? 1 : 0) | (e.disabled ? 2 : 0) | (e.adjustable ? 4 : 0);
    glim_web_a11y_node(
      canvas,
      index++,
      e.parent,
      static_cast<int>(e.role),
      flags,
      e.label.c_str(),
      e.value.c_str(),
      e.frame.origin.x,
      e.frame.origin.y,
      e.frame.size.x,
      e.frame.size.y
    );
  }
  glim_web_a11y_end(canvas, index, focusedIndex(m.elements));
#endif
}

void Window::setA11yPerform(A11yPerform perform) { mirror().perform = std::move(perform); }

// A page cannot tell whether a screen reader is listening, so it always
// publishes.
bool Window::a11yActive() const {
#if defined(__EMSCRIPTEN__)
  return true;
#else
  return false;
#endif
}

}  // namespace glim::shell
