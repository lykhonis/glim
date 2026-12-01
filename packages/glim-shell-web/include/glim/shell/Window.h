#pragma once

#ifndef GLIM_SOFTWARE
#define GLIM_SOFTWARE 0
#endif

#include <functional>
#include <string>
#include <vector>
#if GLIM_SOFTWARE
#include <cstdint>
#endif

#include <glim/math.h>
#include <glim/shell/A11y.h>
#include <glim/shell/Event.h>
#include <glim/shell/Present.h>
#include <glim/shell/Slot.h>
#include <glim/shell/TextInput.h>

#include <cstdint>
#include <unordered_map>

namespace glim::shell {

// Browser canvas + WebGPU; same API shape as the macos/wayland shells.
class Window final {
 public:
  using EventCallback = std::function<void(const Event&)>;

  Window();
  Window(const Window&) = delete;
  Window& operator=(const Window&) = delete;
  ~Window();

  void setSize(int width, int height);
  void setPixelRatio(float ratio);
  void setTitle(const std::string&);
  void center();
  // Window chrome is macOS's alone: no-ops here.
  void setCustomTitlebar(bool enabled);
  void dragWindow();
  void setWindowButtonsVisible(bool visible);
  void show();
  void hide();
  // Stops frames and reports WindowClosed; the page's loop ends with the
  // last shown window.
  void close();
  void setEventCallback(EventCallback);
  void attachToScene(void* scene);

  Vec2 size() const;
  Vec2 drawableSize() const;
  float pixelRatio() const;
  Rect safeArea() const;
  void* nativeView() const;
  void attachSlot(std::uint32_t id, SlotNative);
  void positionSlot(std::uint32_t id, Rect windowLogical);
  void positionSlot(std::uint32_t id, const SlotFrame& frame);
  void detachSlot(std::uint32_t id);
  // Shows system UI; done fires once on the main thread.
  void present(const PresentRequest&, PresentDone done);
  void dismissPresented();
  // OS accessibility tree. a11yActive turns true once the OS asks for it,
  // so hosts build the tree only while a screen reader may be listening.
  void setA11y(std::vector<A11yElement> elements);
  // The focused field for the platform's text input client; changes come back on the callback.
  void setTextInput(TextInputState state);
  void setTextInputCallback(TextInputCallback callback);
  void setA11yPerform(A11yPerform);
  bool a11yActive() const;
  // The OS's accessibility display settings, now (A11yPrefsChanged follows a change).
  A11yPrefs a11yPrefs() const;
  std::size_t slotCount() const { return slotRects_.size(); }
  template <typename Fn>
  void forEachSlot(Fn&& fn) const {
    for (const auto& e : slotRects_) {
      fn(e.first, e.second);
    }
  }
#if GLIM_SOFTWARE
  std::uint8_t* mapSoftware(int width, int height);
  void presentSoftware();
#endif

  void dispatch(const Event&);

  // Web-only: canvas selector (default "#glim"). Set before show().
  void setCanvasSelector(const std::string& selector);
  const std::string& canvasSelector() const { return canvasSelector_; }

 private:
  std::string title_ = "Glim";
  std::string canvasSelector_ = "#glim";
  int width_ = 720;
  int height_ = 480;
  float pixelRatio_ = 1.0f;
  bool shown_ = false;
  EventCallback callback_;
  SlotTable slots_{};
  std::unordered_map<std::uint32_t, Rect> slotRects_{};
};

}  // namespace glim::shell
