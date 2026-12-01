#include <glim/shell/Window.h>

#include <optional>
#include <utility>

namespace glim::shell {

Window::Window() = default;
Window::~Window() = default;

void Window::setSize(int width, int height) {
  if (width > 0) {
    width_ = width;
  }
  if (height > 0) {
    height_ = height;
  }
}

void Window::setPixelRatio(float ratio) {
  if (ratio > 0.f) {
    pixelRatio_ = ratio;
  }
}

void Window::setTitle(const std::string& title) { title_ = title; }

void Window::center() {}

void Window::setCustomTitlebar(bool) {}

void Window::dragWindow() {}

void Window::setWindowButtonsVisible(bool) {}

void Window::show() { shown_ = true; }

void Window::hide() { shown_ = false; }

void Window::close() {
  hide();
  dispatch(Event(EventType::WindowClosed));
}

void Window::setEventCallback(EventCallback callback) { callback_ = std::move(callback); }

void Window::attachToScene(void*) {}

Vec2 Window::size() const { return Vec2{static_cast<float>(width_), static_cast<float>(height_)}; }

Vec2 Window::drawableSize() const {
  return Vec2{static_cast<float>(width_) * pixelRatio_, static_cast<float>(height_) * pixelRatio_};
}

float Window::pixelRatio() const { return pixelRatio_; }

Rect Window::safeArea() const { return Rect::fromSize(size()); }

void* Window::nativeView() const { return nullptr; }

void Window::attachSlot(std::uint32_t id, SlotNative native) { slots_.attach(id, native.view); }

void Window::positionSlot(std::uint32_t id, Rect windowLogical) {
  if (id == 0 || windowLogical.size.x <= 0.f || windowLogical.size.y <= 0.f) {
    return;
  }
  slotRects_[id] = windowLogical;
}

void Window::positionSlot(std::uint32_t id, const SlotFrame& frame) {
  positionSlot(id, frame.bounds);
}

void Window::detachSlot(std::uint32_t id) {
  slots_.detach(id);
  slotRects_.erase(id);
}

#if GLIM_SOFTWARE
std::uint8_t* Window::mapSoftware(int width, int height) {
  if (width <= 0 || height <= 0) {
    return nullptr;
  }
  const std::size_t n = static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4;
  if (width != softwareW_ || height != softwareH_) {
    software_.assign(n, 0);
    softwareW_ = width;
    softwareH_ = height;
  }
  return software_.data();
}

void Window::presentSoftware() {}
#endif

void Window::dispatch(const Event& event) {
  if (callback_) {
    callback_(event);
  }
}

void Window::injectFrame() { dispatch(Event(EventType::Frame)); }

void Window::present(const PresentRequest&, PresentDone done) {
  done({PresentStatus::Unsupported, {}});
}

void Window::dismissPresented() {}

void Window::setA11y(std::vector<A11yElement>) {}

void Window::setTextInput(TextInputState state) { textInput_ = std::move(state); }

void Window::setTextInputCallback(TextInputCallback callback) {
  textCallback_ = std::move(callback);
}

bool Window::injectText(const TextInputChange& change) {
  if (!textInput_.active || !textCallback_) return false;
  textCallback_(change);
  return true;
}

bool Window::injectKey(const TextKeyChord& chord) {
  if (!textInput_.active || !textCallback_) return false;
  const std::optional<TextInputChange> command = textKeyCommand(chord, textInput_.multiline);
  if (!command) return false;
  textCallback_(*command);
  return true;
}

void Window::setA11yPerform(A11yPerform) {}

bool Window::a11yActive() const { return false; }

// No OS setting to read: the defaults.
A11yPrefs Window::a11yPrefs() const { return {}; }

}  // namespace glim::shell
